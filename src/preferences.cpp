#include "stdafx.h"
#include "preferences.h"
#include "guids.h"
#include "resource.h"
#include "key_notations.h"
#include <SDK/cfg_var.h>
#include <SDK/coreDarkMode.h>
#include <thread>
#include <algorithm>

namespace foo_musical_key {
    cfg_var_modern::cfg_string cfg_tag_name(guid_cfg_tag_name,           kDefaultTagName);
    cfg_var_modern::cfg_int    cfg_notation(guid_cfg_notation,            0);
    cfg_var_modern::cfg_int    cfg_skip_existing(guid_cfg_skip_existing,  0);
    cfg_var_modern::cfg_int    cfg_auto_write(guid_cfg_auto_write,        0);
    cfg_var_modern::cfg_int    cfg_analysis_threads(guid_cfg_analysis_threads, 0);
    cfg_var_modern::cfg_string cfg_custom_codes(guid_cfg_custom_codes,    "");

    // Migration sentinel — stored as int (0 = not yet migrated, 1 = done)
    static cfg_var_modern::cfg_int cfg_notation_migrated(guid_cfg_notation_migrated, 0);

    int compute_thread_count() {
        int64_t stored = cfg_analysis_threads.get();
        if (stored <= 0) {
            // Auto: cap at 8 — each worker holds a full track in memory,
            // so hardware_concurrency() can easily exhaust RAM for large files.
            int hw = static_cast<int>(std::thread::hardware_concurrency());
            int auto_cap = (hw > 0 ? hw : 1);
            return auto_cap < 8 ? auto_cap : 8;
        }
        return static_cast<int>(std::min<int64_t>(stored, 64));
    }

    void get_custom_codes(pfc::string8 out[25]) {
        pfc::string8 raw = cfg_custom_codes.get();
        const char* p    = raw.get_ptr();
        int idx = 0;
        while (idx < 25) {
            const char* tab = strchr(p, '\t');
            if (!tab) {
                out[idx++] = pfc::string8(p);
                break;
            }
            out[idx++] = pfc::string8(p, static_cast<t_size>(tab - p));
            p = tab + 1;
        }
        while (idx < 25) out[idx++] = pfc::string8();
    }
}

using namespace foo_musical_key;

// ---------------------------------------------------------------------------
// One-time notation index migration (v1.2.0)
// Old values: 0=Standard, 1=Camelot, 2=OpenKey
// New values: 0=Standard(flats), 1=Standard(sharps), 2=Camelot, 3=OpenKey, 4=Custom
// Must run at component init so detection paths see the correct value regardless
// of whether the Preferences page has ever been opened.
// ---------------------------------------------------------------------------
class notation_migration_t : public initquit {
public:
    void on_init() override {
        if (cfg_notation_migrated.get() == 0) {
            int64_t n = cfg_notation.get();
            if (n == 1) cfg_notation = 2;
            else if (n == 2) cfg_notation = 3;
            cfg_notation_migrated = 1;
        }
    }
    void on_quit() override {}
};
static service_factory_single_t<notation_migration_t> g_notation_migration;

// ---------------------------------------------------------------------------
// Grid slot <-> key_t mapping
// Slots 0-11:  major keys  key_t 0,2,4,6,8,10,12,14,16,18,20,22
// Slots 12-23: minor keys  key_t 1,3,5,7,9,11,13,15,17,19,21,23
// Slot 24:     silence
// ---------------------------------------------------------------------------
static int grid_slot_to_key_t(int slot) {
    if (slot < 12)  return slot * 2;
    if (slot < 24)  return (slot - 12) * 2 + 1;
    return 24; // silence sentinel
}

// Canonical label for each grid slot (shown as static text left of each edit)
static const char* const kSlotLabels[25] = {
    "A","Bb","B","C","Db","D","Eb","E","F","Gb","G","Ab",
    "Am","Bbm","Bm","Cm","Dbm","Dm","Ebm","Em","Fm","Gbm","Gm","Abm",
    "(silence)"
};

// ---------------------------------------------------------------------------
// Helper: UTF-8 <-> WCHAR for dialog items
// ---------------------------------------------------------------------------
static void SetItemUtf8(HWND wnd, int id, const char* text) {
    pfc::stringcvt::string_wide_from_utf8 w(text);
    SetDlgItemTextW(wnd, id, w);
}

static pfc::string8 GetItemUtf8(HWND wnd, int id) {
    wchar_t buf[256] = {};
    GetDlgItemTextW(wnd, id, buf, 256);
    pfc::stringcvt::string_utf8_from_wide u(buf);
    return pfc::string8(u.get_ptr());
}

// ---------------------------------------------------------------------------
// Preferences page instance
// ---------------------------------------------------------------------------
class CKeyPreferences : public preferences_page_instance {
public:
    explicit CKeyPreferences(HWND parent, preferences_page_callback::ptr callback)
        : m_callback(callback), m_wnd(nullptr) {
        m_wnd = CreateDialogParamW(
            core_api::get_my_instance(),
            MAKEINTRESOURCEW(IDD_PREFERENCES),
            parent,
            DlgProc,
            reinterpret_cast<LPARAM>(this));
        PFC_ASSERT(m_wnd != nullptr);
    }

    HWND     get_wnd()   override { return m_wnd; }
    t_uint32 get_state() override;
    void     apply()     override;
    void     reset()     override;

private:
    bool HasChanged();  // reads dialog state via HWND, not logically mutating
    void OnChanged() { m_callback->on_state_changed(); }
    void UpdateCustomGridEnabled();
    void LoadPresetIntoGrid(int preset_idx);
    void ReadCustomCodesFromGrid(pfc::string8 codes[25]);

    static INT_PTR CALLBACK DlgProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp);

    preferences_page_callback::ptr m_callback;
    HWND                           m_wnd;
    fb2k::CCoreDarkModeHooks       m_dark;
};

void CKeyPreferences::UpdateCustomGridEnabled() {
    int sel = static_cast<int>(SendDlgItemMessageW(m_wnd, IDC_NOTATION, CB_GETCURSEL, 0, 0));
    bool custom = (sel == static_cast<int>(KeyNotation::Custom));
    // Hide the whole custom-key-code section unless Custom notation is chosen,
    // so neither sighted users nor screen readers see unusable controls.
    int show = custom ? SW_SHOW : SW_HIDE;
    ShowWindow(GetDlgItem(m_wnd, IDC_CUSTOM_GROUPBOX), show);
    ShowWindow(GetDlgItem(m_wnd, IDC_LOAD_PRESET_CAP), show);
    ShowWindow(GetDlgItem(m_wnd, IDC_LOAD_PRESET),     show);
    ShowWindow(GetDlgItem(m_wnd, IDC_LOAD_PRESET_BTN), show);
    for (int i = 0; i <= 24; ++i) {
        ShowWindow(GetDlgItem(m_wnd, IDC_KEY_LABEL_0 + i), show);
        ShowWindow(GetDlgItem(m_wnd, IDC_KEY_CODE_0  + i), show);
    }
}

void CKeyPreferences::LoadPresetIntoGrid(int preset_idx) {
    const char* const* table = nullptr;
    switch (preset_idx) {
        case 0: table = kKeyNamesStandardFlats;  break;
        case 1: table = kKeyNamesStandardSharps; break;
        case 2: table = kKeyNamesCamelot;        break;
        case 3: table = kKeyNamesOpenKey;        break;
        default: return;
    }
    for (int slot = 0; slot < 24; ++slot) {
        int kt = grid_slot_to_key_t(slot);
        SetItemUtf8(m_wnd, IDC_KEY_CODE_0 + slot, table[kt]);
    }
    SetItemUtf8(m_wnd, IDC_KEY_CODE_24, ""); // silence always blank for presets
    OnChanged();
}

void CKeyPreferences::ReadCustomCodesFromGrid(pfc::string8 codes[25]) {
    for (int slot = 0; slot < 24; ++slot) {
        int kt = grid_slot_to_key_t(slot);
        codes[kt] = GetItemUtf8(m_wnd, IDC_KEY_CODE_0 + slot);
    }
    codes[24] = GetItemUtf8(m_wnd, IDC_KEY_CODE_24); // silence
}

INT_PTR CALLBACK CKeyPreferences::DlgProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp) {
    CKeyPreferences* self = reinterpret_cast<CKeyPreferences*>(
        GetWindowLongPtrW(wnd, DWLP_USER));

    switch (msg) {
    case WM_INITDIALOG: {
        SetWindowLongPtrW(wnd, DWLP_USER, lp);
        self = reinterpret_cast<CKeyPreferences*>(lp);
        // Set m_wnd early so helper methods (UpdateCustomGridEnabled, etc.)
        // that reference m_wnd work correctly even during WM_INITDIALOG,
        // before CreateDialogParamW returns and assigns m_wnd in the constructor.
        self->m_wnd = wnd;
        self->m_dark.AddDialogWithControls(wnd);

        // Tag name
        SetItemUtf8(wnd, IDC_TAG_NAME, cfg_tag_name.get());

        // Notation combo
        for (int i = 0; i < kNotationCount; ++i) {
            pfc::stringcvt::string_wide_from_utf8 w(kNotationNames[i]);
            SendDlgItemMessageW(wnd, IDC_NOTATION, CB_ADDSTRING, 0,
                reinterpret_cast<LPARAM>(w.get_ptr()));
        }
        SendDlgItemMessageW(wnd, IDC_NOTATION, CB_SETCURSEL,
            static_cast<WPARAM>(cfg_notation.get()), 0);

        // Checkboxes
        CheckDlgButton(wnd, IDC_SKIP_EXISTING,
            cfg_skip_existing.get() ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(wnd, IDC_AUTO_WRITE,
            cfg_auto_write.get() ? BST_CHECKED : BST_UNCHECKED);

        // Thread count spin / edit — associate as buddies so Up/Down arrow keys
        // in the edit control change the spin value (accessibility + usability).
        {
            HWND hEdit = GetDlgItem(wnd, IDC_THREADS_EDIT);
            HWND hSpin = GetDlgItem(wnd, IDC_THREADS_SPIN);
            SendMessageW(hSpin, UDM_SETBUDDY,   (WPARAM)hEdit, 0);
            SendMessageW(hSpin, UDM_SETRANGE32,  0, 64);
            SendMessageW(hSpin, UDM_SETPOS32,    0,
                         (LPARAM)(int)cfg_analysis_threads.get());
        }
        // Also set the edit text explicitly (UDM_SETPOS32 doesn't update the buddy).
        SetDlgItemInt(wnd, IDC_THREADS_EDIT,
            static_cast<UINT>(cfg_analysis_threads.get()), FALSE);

        // Load-preset combo
        const char* presets[] = {
            "Standard (flats)", "Standard (sharps)", "Camelot", "Open Key"
        };
        for (int i = 0; i < 4; ++i) {
            pfc::stringcvt::string_wide_from_utf8 w(presets[i]);
            SendDlgItemMessageW(wnd, IDC_LOAD_PRESET, CB_ADDSTRING, 0,
                reinterpret_cast<LPARAM>(w.get_ptr()));
        }
        SendDlgItemMessageW(wnd, IDC_LOAD_PRESET, CB_SETCURSEL, 0, 0);

        // Custom key code grid from cfg
        pfc::string8 codes[25];
        get_custom_codes(codes);
        for (int slot = 0; slot < 24; ++slot) {
            int kt = grid_slot_to_key_t(slot);
            SetItemUtf8(wnd, IDC_KEY_CODE_0 + slot, codes[kt].get_ptr());
        }
        SetItemUtf8(wnd, IDC_KEY_CODE_24, codes[24].get_ptr());

        self->UpdateCustomGridEnabled();
        return TRUE;
    }
    case WM_COMMAND:
        if (self) {
            UINT ctrl  = LOWORD(wp);
            UINT notif = HIWORD(wp);

            if (ctrl == IDC_LOAD_PRESET_BTN && notif == BN_CLICKED) {
                int preset = static_cast<int>(
                    SendDlgItemMessageW(wnd, IDC_LOAD_PRESET, CB_GETCURSEL, 0, 0));
                self->LoadPresetIntoGrid(preset);
                return TRUE;
            }
            if (ctrl == IDC_NOTATION && notif == CBN_SELCHANGE) {
                self->UpdateCustomGridEnabled();
                self->OnChanged();
                return TRUE;
            }
            if ((ctrl == IDC_TAG_NAME      && notif == EN_CHANGE) ||
                (ctrl == IDC_SKIP_EXISTING && notif == BN_CLICKED) ||
                (ctrl == IDC_AUTO_WRITE    && notif == BN_CLICKED) ||
                (ctrl == IDC_THREADS_EDIT  && notif == EN_CHANGE))
                self->OnChanged();
            if (ctrl >= IDC_KEY_CODE_0 && ctrl <= IDC_KEY_CODE_24 && notif == EN_CHANGE)
                self->OnChanged();
        }
        break;
    case WM_NOTIFY:
        if (self) {
            NMHDR* hdr = reinterpret_cast<NMHDR*>(lp);
            if (hdr->idFrom == IDC_THREADS_SPIN && hdr->code == UDN_DELTAPOS) {
                // Update the edit box immediately so HasChanged() sees the new
                // value in the same message pump cycle.
                NMUPDOWN* pud = reinterpret_cast<NMUPDOWN*>(lp);
                int newval = pud->iPos + pud->iDelta;
                if (newval < 0)  newval = 0;
                if (newval > 64) newval = 64;
                SetDlgItemInt(wnd, IDC_THREADS_EDIT, static_cast<UINT>(newval), FALSE);
                self->OnChanged();
            }
        }
        break;
    case WM_NCDESTROY:
        if (self) self->m_wnd = nullptr;
        break;
    }
    return FALSE;
}

t_uint32 CKeyPreferences::get_state() {
    t_uint32 state = preferences_state::resettable | preferences_state::dark_mode_supported;
    if (HasChanged()) state |= preferences_state::changed;
    return state;
}

void CKeyPreferences::apply() {
    pfc::string8 tag = GetItemUtf8(m_wnd, IDC_TAG_NAME);
    cfg_tag_name = (*tag.get_ptr() == '\0') ? kDefaultTagName : tag.get_ptr();

    int sel = static_cast<int>(
        SendDlgItemMessageW(m_wnd, IDC_NOTATION, CB_GETCURSEL, 0, 0));
    if (sel == CB_ERR) sel = 0;
    cfg_notation = static_cast<int64_t>(sel);

    cfg_skip_existing = IsDlgButtonChecked(m_wnd, IDC_SKIP_EXISTING) ? 1 : 0;
    cfg_auto_write    = IsDlgButtonChecked(m_wnd, IDC_AUTO_WRITE)    ? 1 : 0;

    BOOL ok = FALSE;
    int threads = static_cast<int>(GetDlgItemInt(m_wnd, IDC_THREADS_EDIT, &ok, FALSE));
    if (!ok || threads < 0) threads = 0;
    if (threads > 64)       threads = 64;
    cfg_analysis_threads = static_cast<int64_t>(threads);

    pfc::string8 codes[25];
    ReadCustomCodesFromGrid(codes);
    pfc::string8 serialized;
    for (int i = 0; i < 25; ++i) {
        if (i > 0) serialized += "\t";
        serialized += codes[i];
    }
    cfg_custom_codes = serialized.get_ptr();

    OnChanged();
}

void CKeyPreferences::reset() {
    SetItemUtf8(m_wnd, IDC_TAG_NAME, kDefaultTagName);
    SendDlgItemMessageW(m_wnd, IDC_NOTATION, CB_SETCURSEL, 0, 0);
    CheckDlgButton(m_wnd, IDC_SKIP_EXISTING, BST_UNCHECKED);
    CheckDlgButton(m_wnd, IDC_AUTO_WRITE,    BST_UNCHECKED);
    SetDlgItemInt(m_wnd, IDC_THREADS_EDIT, 0, FALSE);
    for (int i = 0; i <= 24; ++i)
        SetItemUtf8(m_wnd, IDC_KEY_CODE_0 + i, "");
    cfg_notation_migrated = 1; // don't re-run migration after manual reset
    UpdateCustomGridEnabled();
    OnChanged();
}

bool CKeyPreferences::HasChanged() {
    pfc::string8 tag = GetItemUtf8(m_wnd, IDC_TAG_NAME);
    const char* finalTag = (*tag.get_ptr() == '\0') ? kDefaultTagName : tag.get_ptr();
    if (pfc::string8(finalTag) != cfg_tag_name.get()) return true;

    int sel = static_cast<int>(
        SendDlgItemMessageW(m_wnd, IDC_NOTATION, CB_GETCURSEL, 0, 0));
    if (sel == CB_ERR) sel = 0;
    if (sel != static_cast<int>(cfg_notation.get())) return true;

    bool skip = IsDlgButtonChecked(m_wnd, IDC_SKIP_EXISTING) != BST_UNCHECKED;
    bool aw   = IsDlgButtonChecked(m_wnd, IDC_AUTO_WRITE)    != BST_UNCHECKED;
    if (skip != (cfg_skip_existing.get() != 0)) return true;
    if (aw   != (cfg_auto_write.get()    != 0)) return true;

    BOOL ok = FALSE;
    int threads = static_cast<int>(GetDlgItemInt(m_wnd, IDC_THREADS_EDIT, &ok, FALSE));
    if (!ok || threads < 0) threads = 0;
    if (threads > 64)       threads = 64;
    if (static_cast<int64_t>(threads) != cfg_analysis_threads.get()) return true;

    // Compare custom codes by parsed entries (avoids false positive from
    // "" stored vs. tab-separated serialization of 25 empty fields)
    pfc::string8 grid_codes[25];
    ReadCustomCodesFromGrid(grid_codes);
    pfc::string8 stored_codes[25];
    get_custom_codes(stored_codes);
    for (int i = 0; i < 25; ++i) {
        if (grid_codes[i] != stored_codes[i]) return true;
    }

    return false;
}

// ---------------------------------------------------------------------------
// preferences_page_v3 factory
// ---------------------------------------------------------------------------
class preferences_page_key_impl : public preferences_page_v3 {
public:
    const char* get_name() override { return "Musical Key Analyser"; }
    GUID get_guid()        override { return guid_preferences_page; }
    GUID get_parent_guid() override { return guid_tools; }
    bool get_help_url(pfc::string_base& out) override {
        out = "https://github.com/PEERSOFTdev/foo_musical_key";
        return true;
    }
    preferences_page_instance::ptr instantiate(
        HWND parent, preferences_page_callback::ptr callback) override {
        return fb2k::service_new<CKeyPreferences>(parent, callback);
    }
};

static service_factory_single_t<preferences_page_key_impl> g_prefs_factory;

