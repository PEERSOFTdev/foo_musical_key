#include "stdafx.h"
#include "preferences.h"
#include "guids.h"
#include "resource.h"
#include "key_notations.h"
#include <SDK/cfg_var.h>
#include <SDK/coreDarkMode.h>

namespace foo_musical_key {
    cfg_var_modern::cfg_string cfg_tag_name(guid_cfg_tag_name, kDefaultTagName);
    cfg_var_modern::cfg_int    cfg_notation(guid_cfg_notation, 0);
}
using namespace foo_musical_key;

static constexpr int64_t kDefaultNotation  = 0;

// ---------------------------------------------------------------------------
// Preferences page instance — ATL-free, raw Win32 dialog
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

    ~CKeyPreferences() = default;

    // preferences_page_instance
    HWND     get_wnd()      override { return m_wnd; }
    t_uint32 get_state()    override;
    void     apply()        override;
    void     reset()        override;

private:
    bool HasChanged() const;
    void OnChanged() { m_callback->on_state_changed(); }

    static INT_PTR CALLBACK DlgProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp);

    preferences_page_callback::ptr  m_callback;
    HWND                            m_wnd;
    fb2k::CCoreDarkModeHooks        m_dark;
};

INT_PTR CALLBACK CKeyPreferences::DlgProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp) {
    CKeyPreferences* self = reinterpret_cast<CKeyPreferences*>(
        GetWindowLongPtrW(wnd, DWLP_USER));

    switch (msg) {
    case WM_INITDIALOG: {
        SetWindowLongPtrW(wnd, DWLP_USER, lp);
        self = reinterpret_cast<CKeyPreferences*>(lp);
        self->m_dark.AddDialogWithControls(wnd);

        // Tag name
        pfc::stringcvt::string_wide_from_utf8 tagW(cfg_tag_name.get());
        SetDlgItemTextW(wnd, IDC_TAG_NAME, tagW);

        // Notation combo box
        for (int i = 0; i < kNotationCount; ++i) {
            pfc::stringcvt::string_wide_from_utf8 nameW(kNotationNames[i]);
            SendDlgItemMessageW(wnd, IDC_NOTATION, CB_ADDSTRING, 0,
                reinterpret_cast<LPARAM>(nameW.get_ptr()));
        }
        SendDlgItemMessageW(wnd, IDC_NOTATION, CB_SETCURSEL,
            static_cast<WPARAM>(cfg_notation.get()), 0);
        return TRUE;
    }
    case WM_COMMAND:
        if (self) {
            UINT ctrl = LOWORD(wp);
            UINT notif = HIWORD(wp);
            if ((ctrl == IDC_TAG_NAME  && notif == EN_CHANGE) ||
                (ctrl == IDC_NOTATION  && notif == CBN_SELCHANGE))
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

void CKeyPreferences::reset() {
    pfc::stringcvt::string_wide_from_utf8 tagW(kDefaultTagName);
    SetDlgItemTextW(m_wnd, IDC_TAG_NAME, tagW);
    SendDlgItemMessageW(m_wnd, IDC_NOTATION, CB_SETCURSEL,
        static_cast<WPARAM>(kDefaultNotation), 0);
    OnChanged();
}

void CKeyPreferences::apply() {
    wchar_t buf[256] = {};
    GetDlgItemTextW(m_wnd, IDC_TAG_NAME, buf, 256);
    pfc::stringcvt::string_utf8_from_wide tag(buf);
    const char* final_tag = (*tag.get_ptr() == '\0') ? kDefaultTagName : tag.get_ptr();
    cfg_tag_name = final_tag;

    int sel = static_cast<int>(
        SendDlgItemMessageW(m_wnd, IDC_NOTATION, CB_GETCURSEL, 0, 0));
    if (sel == CB_ERR) sel = 0;
    cfg_notation = (int64_t)sel;

    OnChanged();
}

bool CKeyPreferences::HasChanged() const {
    wchar_t buf[256] = {};
    GetDlgItemTextW(m_wnd, IDC_TAG_NAME, buf, 256);
    pfc::stringcvt::string_utf8_from_wide tag(buf);
    if (pfc::string8(tag.get_ptr()) != cfg_tag_name.get()) return true;

    int sel = static_cast<int>(
        SendDlgItemMessageW(m_wnd, IDC_NOTATION, CB_GETCURSEL, 0, 0));
    if (sel == CB_ERR) sel = 0;
    return sel != static_cast<int>(cfg_notation.get());
}

// ---------------------------------------------------------------------------
// preferences_page_v3 factory (no ATL template needed)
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

