#include "stdafx.h"
#include "preferences.h"
#include "guids.h"
#include "resource.h"
#include "core/key_notations.h"
#include "core/custom_codes.h"
#include "core/key_mapping.h"
#include <SDK/cfg_var.h>
#include <SDK/configStore.h>
#include <SDK/coreDarkMode.h>
#include <algorithm>
#include <climits>
#include <string>

// Defined in the SDK library (cfg_var.cpp) but declared in no SDK header; the
// SDK's own cfg_var_legacy.cpp declares it the same way. It gives the name
// cfg_var_modern stores a variable under: "cfg_var." + the GUID.
namespace fb2k { pfc::string8 formatCfgVarName(const GUID&); }

namespace foo_musical_key {
    // Plain cfg_string/cfg_int: the SDK maps them to cfg_var_legacy at
    // FOOBAR2000_TARGET_VERSION 80, which foobar2000 1.5/1.6 can store.
    // v1.2.0 used cfg_var_modern here, which needs foobar2000 2.0's
    // configStore and crashed 1.6 (HANDOFF.md 3.10). The GUIDs stay the same,
    // so import_v120_settings() finds what v1.2.0 stored.
    cfg_string cfg_tag_name(guid_cfg_tag_name,           kDefaultTagName);
    cfg_int    cfg_notation(guid_cfg_notation,            0);
    cfg_int    cfg_skip_existing(guid_cfg_skip_existing,  0);
    cfg_int    cfg_auto_write(guid_cfg_auto_write,        0);
    cfg_string cfg_custom_codes(guid_cfg_custom_codes,    "");
    cfg_int    cfg_analysis_threads(guid_cfg_analysis_threads, 0);

    // Migration sentinel — stored as int (0 = not yet migrated, 1 = done)
    static cfg_int cfg_notation_migrated(guid_cfg_notation_migrated, 0);

    // 1 once the v1.2.0 settings have been copied (import_v120_settings()).
    static cfg_int cfg_v120_imported(guid_cfg_v120_imported, 0);

    core::CustomCodes get_custom_codes() {
        const pfc::string8 raw = cfg_custom_codes.get();
        return core::parse_custom_codes(std::string_view(raw.get_ptr(), raw.get_length()));
    }

    // Copies the settings v1.2.0 stored with cfg_var_modern in foobar2000
    // 2.x's configStore into the cfg_var_legacy settings, once.
    //
    // Deliberately not the SDK's cfg_var_reader::downgrade_main(): that deletes
    // the configStore entries at once, while the legacy copies reach disk only
    // at foobar2000's next settings save, so a crash in between would lose the
    // user's settings. Here nothing is deleted: if foobar2000 dies before the
    // copies (and cfg_v120_imported) are saved, the next start simply imports
    // again from the untouched source. Going back to v1.2.0 also keeps them.
    static void import_v120_settings() {
        if (cfg_v120_imported.get() != 0) return;
        // foobar2000 1.x has no configStore, and so no v1.2.0 settings there.
        auto store = fb2k::configStore::tryGet();
        if (store.is_valid()) {
            auto import_int = [&store](cfg_int& var, const GUID& id) {
                const pfc::string8 name = fb2k::formatCfgVarName(id);
                // Two reads with different defaults tell "absent" from a
                // stored value equal to either default (as the SDK does).
                int64_t v = store->getConfigInt(name, INT64_MAX);
                if (v == INT64_MAX) {
                    v = store->getConfigInt(name, INT64_MIN);
                    if (v == INT64_MIN) return;
                }
                var = static_cast<t_int32>(v);
            };
            auto import_string = [&store](cfg_string& var, const GUID& id) {
                auto v = store->getConfigString(fb2k::formatCfgVarName(id), nullptr);
                if (v.is_valid()) var = v->c_str();
            };
            import_string(cfg_tag_name,          guid_cfg_tag_name);
            import_int   (cfg_notation,          guid_cfg_notation);
            import_int   (cfg_skip_existing,     guid_cfg_skip_existing);
            import_int   (cfg_auto_write,        guid_cfg_auto_write);
            import_string(cfg_custom_codes,      guid_cfg_custom_codes);
            import_int   (cfg_notation_migrated, guid_cfg_notation_migrated);
        }
        cfg_v120_imported = 1;
    }
}

using namespace foo_musical_key;
using core::grid_slot_to_key_t;

// ---------------------------------------------------------------------------
// One-time notation index migration (v1.2.0), mapping in core::migrate_notation_index().
// Must run at component init so detection paths see the correct value regardless
// of whether the Preferences page has ever been opened.
// ---------------------------------------------------------------------------
class notation_migration_t : public initquit {
public:
    void on_init() override {
        // First take over what v1.2.0 stored; the migration below must see
        // those values, not the defaults.
        import_v120_settings();
        if (cfg_notation_migrated.get() == 0) {
            cfg_notation = static_cast<t_int32>(core::migrate_notation_index(cfg_notation.get()));
            cfg_notation_migrated = 1;
        }
    }
    void on_quit() override {}
};
static service_factory_single_t<notation_migration_t> g_notation_migration;

// Grid slot <-> key_t mapping: see core::grid_slot_to_key_t().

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

// "Tracks analysed at once": item 0 is "All processor threads" (stored as 0,
// the default), item n is n tracks, up to
// the machine's logical processors (the ceiling core::resolve_worker_count
// applies too). A stored count above that shows as the highest item.
static unsigned LogicalProcessors() {
    return (std::max)(1u, pfc::getOptimalWorkerThreadCount());
}
static int ThreadsSettingToItem(long long setting) {
    if (setting <= 0) return 0;
    return static_cast<int>((std::min)(setting, static_cast<long long>(LogicalProcessors())));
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
    core::CustomCodes ReadCustomCodesFromGrid();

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

core::CustomCodes CKeyPreferences::ReadCustomCodesFromGrid() {
    core::CustomCodes codes;
    for (int slot = 0; slot < 24; ++slot) {
        int kt = grid_slot_to_key_t(slot);
        codes[kt] = GetItemUtf8(m_wnd, IDC_KEY_CODE_0 + slot).get_ptr();
    }
    codes[core::kSilenceSlot] = GetItemUtf8(m_wnd, IDC_KEY_CODE_24).get_ptr();
    return codes;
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

        // Tracks analysed at once: a list rather than a number field, so no
        // invalid count can be entered and a screen reader reads each choice.
        {
            const unsigned logical = LogicalProcessors();
            // Item 0, the default, stored as 0: the maximum, named for what it
            // is. No smarter "automatic" rule was justified (speed grew up to
            // the last logical processor, HANDOFF.md 3.16); stored as 0 it
            // follows the machine when the profile moves to another one.
            const std::wstring all = L"All processor threads (" + std::to_wstring(logical) + L")";
            SendDlgItemMessageW(wnd, IDC_THREADS, CB_ADDSTRING, 0,
                reinterpret_cast<LPARAM>(all.c_str()));
            for (unsigned n = 1; n <= logical; ++n) {
                const std::wstring item = std::to_wstring(n);
                SendDlgItemMessageW(wnd, IDC_THREADS, CB_ADDSTRING, 0,
                    reinterpret_cast<LPARAM>(item.c_str()));
            }
            SendDlgItemMessageW(wnd, IDC_THREADS, CB_SETCURSEL,
                static_cast<WPARAM>(ThreadsSettingToItem(cfg_analysis_threads.get())), 0);
        }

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
        const core::CustomCodes codes = get_custom_codes();
        for (int slot = 0; slot < 24; ++slot) {
            int kt = grid_slot_to_key_t(slot);
            SetItemUtf8(wnd, IDC_KEY_CODE_0 + slot, codes[kt].c_str());
        }
        SetItemUtf8(wnd, IDC_KEY_CODE_24, codes[core::kSilenceSlot].c_str());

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
            if ((ctrl == IDC_THREADS       && notif == CBN_SELCHANGE) ||
                (ctrl == IDC_TAG_NAME      && notif == EN_CHANGE) ||
                (ctrl == IDC_SKIP_EXISTING && notif == BN_CLICKED) ||
                (ctrl == IDC_AUTO_WRITE    && notif == BN_CLICKED))
                self->OnChanged();
            if (ctrl >= IDC_KEY_CODE_0 && ctrl <= IDC_KEY_CODE_24 && notif == EN_CHANGE)
                self->OnChanged();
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
    cfg_notation = static_cast<t_int32>(sel);

    cfg_skip_existing = IsDlgButtonChecked(m_wnd, IDC_SKIP_EXISTING) ? 1 : 0;
    cfg_auto_write    = IsDlgButtonChecked(m_wnd, IDC_AUTO_WRITE)    ? 1 : 0;

    int threads = static_cast<int>(SendDlgItemMessageW(m_wnd, IDC_THREADS, CB_GETCURSEL, 0, 0));
    if (threads == CB_ERR) threads = 0;
    // Unchanged choices keep the stored value, so a count above this
    // machine's (from a bigger one) is not lowered just by pressing Apply.
    if (threads != ThreadsSettingToItem(cfg_analysis_threads.get()))
        cfg_analysis_threads = static_cast<t_int32>(threads);

    cfg_custom_codes = core::serialize_custom_codes(ReadCustomCodesFromGrid()).c_str();

    OnChanged();
}

void CKeyPreferences::reset() {
    SetItemUtf8(m_wnd, IDC_TAG_NAME, kDefaultTagName);
    SendDlgItemMessageW(m_wnd, IDC_NOTATION, CB_SETCURSEL, 0, 0);
    CheckDlgButton(m_wnd, IDC_SKIP_EXISTING, BST_UNCHECKED);
    CheckDlgButton(m_wnd, IDC_AUTO_WRITE,    BST_UNCHECKED);
    SendDlgItemMessageW(m_wnd, IDC_THREADS, CB_SETCURSEL, 0, 0);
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

    int threads = static_cast<int>(SendDlgItemMessageW(m_wnd, IDC_THREADS, CB_GETCURSEL, 0, 0));
    if (threads == CB_ERR) threads = 0;
    if (threads != ThreadsSettingToItem(cfg_analysis_threads.get())) return true;

    // Compare custom codes by parsed entries (avoids false positive from
    // "" stored vs. tab-separated serialization of 25 empty fields)
    if (ReadCustomCodesFromGrid() != get_custom_codes()) return true;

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

