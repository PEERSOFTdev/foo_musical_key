#include "stdafx.h"
#include "manual_key_dialog.h"
#include "core/key_profile.h"
#include "core/key_notations.h"
#include "core/custom_codes.h"
#include "core/key_mapping.h"
#include "midi_output.h"
#include "preferences.h"
#include "resource.h"
#include <SDK/coreDarkMode.h>
#include <commctrl.h>
// SetWindowSubclass / RemoveWindowSubclass / DefSubclassProc (watch_owner).
#pragma comment(lib, "comctl32.lib")

// ---------------------------------------------------------------------------
// QWERTY → MIDI note mapping (two octaves, home row = octave 4, top = octave 5)
// ---------------------------------------------------------------------------
static int vk_to_midi(UINT vk) {
    // clang-format off
    static const struct { UINT vk; int note; } kMap[] = {
        // Home row white keys: Z X C V B N M , . /  = C4..E5
        { 'Z', 60 }, { 'X', 62 }, { 'C', 64 }, { 'V', 65 },
        { 'B', 67 }, { 'N', 69 }, { 'M', 71 },
        { VK_OEM_COMMA,  72 }, { VK_OEM_PERIOD, 74 }, { VK_OEM_2, 76 },
        // Home row black keys: S D G H J L ;  = C#4 D#4 F#4 G#4 A#4 C#5 D#5
        { 'S', 61 }, { 'D', 63 }, { 'G', 66 }, { 'H', 68 }, { 'J', 70 },
        { 'L', 73 }, { VK_OEM_1, 75 },
        // Top row white keys: Q W E R T Y U I O P  = C5..E6
        { 'Q', 72 }, { 'W', 74 }, { 'E', 76 }, { 'R', 77 },
        { 'T', 79 }, { 'Y', 81 }, { 'U', 83 },
        { 'I', 84 }, { 'O', 86 }, { 'P', 88 },
        // Top row black keys: 2 3 5 6 7 9 0  = C#5 D#5 F#5 G#5 A#5 C#6 D#6
        { '2', 73 }, { '3', 75 }, { '5', 78 }, { '6', 80 }, { '7', 82 },
        { '9', 85 }, { '0', 87 },
    };
    // clang-format on
    for (auto& e : kMap)
        if (e.vk == vk) return e.note;
    return -1;
}

// ---------------------------------------------------------------------------
// Dialog state
// ---------------------------------------------------------------------------
struct DlgState {
    metadb_handle_ptr track;
    MidiOutput        midi;
    float             histogram[12] = {};
    int               manual_key    = -1;   // -1 = use K-S inference; 0..23 = manual
    bool              key_pressed[128] = {};
    bool              running   = true;
    bool              confirmed = false;
    // Local notation override for Up/Down cycling — does not modify preferences.
    // Initialised to cfg_notation in WM_INITDIALOG.
    int               notation_local = 0;
};

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

// Resolves the key to text in the given notation index. Custom codes are read
// from the preferences only when Custom is selected.
static std::string key_text(KeyFinder::key_t key, int notation_index) {
    const auto notation = static_cast<KeyNotation>(notation_index);
    const foo_musical_key::core::CustomCodes codes =
        (notation == KeyNotation::Custom) ? foo_musical_key::get_custom_codes()
                                          : foo_musical_key::core::CustomCodes{};
    return foo_musical_key::core::resolve_key_string(key, notation, codes);
}

// Returns the display name of the current local notation (for the key display label).
static const char* notation_name(int notation_local) {
    if (notation_local >= 0 && notation_local < kNotationCount)
        return kNotationNames[notation_local];
    return "";
}
static void update_display(HWND hDlg, DlgState* s) {
    // Determine the current key to show
    KeyFinder::key_t key;
    if (s->manual_key >= 0)
        key = static_cast<KeyFinder::key_t>(s->manual_key);
    else
        key = best_key_from_histogram(s->histogram);

    // Build display: "[NotationName] KeyName"
    pfc::string8 display;
    display += "[";
    display += notation_name(s->notation_local);
    display += "]  ";
    if (key == KeyFinder::SILENCE) {
        display += "(none)";
    } else {
        const std::string ks = key_text(key, s->notation_local);
        display += ks.empty() ? "(none)" : ks.c_str();
    }

    pfc::stringcvt::string_wide_from_utf8 label_w(display);
    SetDlgItemTextW(hDlg, IDC_KEY_DISPLAY, label_w);
    // EVENT_SYSTEM_ALERT announces to screen readers (e.g. NVDA) regardless
    // of focus. Using a STATIC (LTEXT) control means the accessible name IS
    // the window text, so the reader speaks the full string — no text-diff.
    NotifyWinEvent(EVENT_SYSTEM_ALERT,
                   GetDlgItem(hDlg, IDC_KEY_DISPLAY),
                   OBJID_CLIENT, CHILDID_SELF);

    // Notes played histogram summary
    static const char* const kNoteNames[12] = {
        "C","C#","D","D#","E","F","F#","G","G#","A","A#","B"
    };
    pfc::string8 notes;
    for (int i = 0; i < 12; ++i) {
        if (s->histogram[i] > 0.f) {
            if (!notes.is_empty()) notes += "  ";
            notes += kNoteNames[i];
        }
    }
    if (notes.is_empty()) notes = "(none yet)";
    pfc::stringcvt::string_wide_from_utf8 notes_w(notes);
    SetDlgItemTextW(hDlg, IDC_NOTES_PLAYED, notes_w);
}

// Play the tonic triad for the given key_t (0..23) using the MIDI output.
// Played in octave 4 and doubled in octave 5 for audibility over loud music.
// Closes the dialog. The owner (foobar2000's main window) is enabled again
// first: if the dialog is destroyed while its owner is still disabled, the
// app has no window that can take the focus, and Windows activates some
// other program instead, another focus jump for screen readers.
// --- Keeping the focus in the dialog (bead fmk-vj0, HANDOFF.md 3.12) -------
// While the dialog is open the main window is disabled, but Windows still
// lets it be activated (taskbar click, SwitchToThisWindow, some screen
// reader actions). Nothing then passes the activation on to the dialog, the
// main window becomes the app's last active window, and from then on every
// Alt+Tab lands on the disabled main window: screen readers say
// "unavailable". So the main window is subclassed while the dialog is open
// and hands any activation straight back to the dialog.
constexpr UINT     WM_FMK_REACTIVATE = WM_APP + 1;
constexpr UINT_PTR kOwnerSubclassId  = 0x464D4B31;  // "FMK1"

static LRESULT CALLBACK owner_subclass_proc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp,
                                            UINT_PTR, DWORD_PTR ref) {
    const HWND dialog = reinterpret_cast<HWND>(ref);
    if ((msg == WM_ACTIVATE && LOWORD(wp) != WA_INACTIVE) || msg == WM_SETFOCUS) {
        // Posted, not done here: changing the active window from inside
        // WM_ACTIVATE processing is unreliable.
        if (IsWindow(dialog)) PostMessageW(dialog, WM_FMK_REACTIVATE, 0, 0);
    }
    return DefSubclassProc(wnd, msg, wp, lp);
}

static void watch_owner(HWND hDlg) {
    SetWindowSubclass(GetWindow(hDlg, GW_OWNER), owner_subclass_proc, kOwnerSubclassId,
                      reinterpret_cast<DWORD_PTR>(hDlg));
}

static void unwatch_owner(HWND hDlg) {
    // Safe to call more than once.
    RemoveWindowSubclass(GetWindow(hDlg, GW_OWNER), owner_subclass_proc, kOwnerSubclassId);
}

static void close_dialog(HWND hDlg) {
    unwatch_owner(hDlg);
    EnableWindow(GetWindow(hDlg, GW_OWNER), TRUE);
    DestroyWindow(hDlg);
}

static void play_triad(DlgState* s, int key_t) {
    s->midi.AllNotesOff();
    const int pitch_class = foo_musical_key::core::key_tonic_pitch_class(key_t);
    const int root4 = 60 + pitch_class;              // octave 4
    const int root5 = 72 + pitch_class;              // octave 5 (doubling)
    const bool minor = foo_musical_key::core::key_is_minor(key_t);
    const int third = minor ? 3 : 4;
    // Octave 4
    s->midi.NoteOn(root4,         100);
    s->midi.NoteOn(root4 + third,  85);
    s->midi.NoteOn(root4 + 7,      85);
    // Octave 5 doubling
    s->midi.NoteOn(root5,          85);
    s->midi.NoteOn(root5 + third,  70);
    s->midi.NoteOn(root5 + 7,      70);
}

static void cycle_key(HWND hDlg, DlgState* s, int delta) {
    if (s->manual_key < 0) {
        // Seed manual from inference result, or 0 if no notes yet
        KeyFinder::key_t inf = best_key_from_histogram(s->histogram);
        s->manual_key = (inf == KeyFinder::SILENCE) ? 0 : static_cast<int>(inf);
    }
    s->manual_key = (s->manual_key + 24 + delta) % 24;
    play_triad(s, s->manual_key);
    update_display(hDlg, s);
}

static void clear_notes(HWND hDlg, DlgState* s) {
    memset(s->histogram, 0, sizeof(s->histogram));
    memset(s->key_pressed, 0, sizeof(s->key_pressed));
    s->manual_key = -1;
    s->midi.AllNotesOff();
    update_display(hDlg, s);
}

// ---------------------------------------------------------------------------
// Dialog procedure
// ---------------------------------------------------------------------------
static INT_PTR CALLBACK DlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam) {
    DlgState* s = reinterpret_cast<DlgState*>(GetWindowLongPtrW(hDlg, DWLP_USER));

    switch (msg) {
    case WM_INITDIALOG: {
        SetWindowLongPtrW(hDlg, DWLP_USER, lParam);
        s = reinterpret_cast<DlgState*>(lParam);

        // Apply dark mode if foobar2000 is in dark mode
        fb2k::CCoreDarkModeHooks darkMode;
        darkMode.AddDialogWithControls(hDlg);

        if (!s->midi.Open()) {
            SetDlgItemTextW(hDlg, IDC_KEY_DISPLAY, L"(no MIDI)");
        }
        // Initialise local notation from preferences (Up/Down cycles without changing prefs)
        s->notation_local = static_cast<int>(foo_musical_key::cfg_notation.get());
        update_display(hDlg, s);
        return TRUE;
    }

    case WM_KEYDOWN: {
        if (!s) break;
        // Ignore auto-repeat (allow repeat for all four arrow keys — convenient for cycling)
        if ((lParam >> 30) & 1) {
            if (wParam != VK_LEFT && wParam != VK_RIGHT &&
                wParam != VK_UP  && wParam != VK_DOWN)
                return TRUE;
        }

        switch (wParam) {
        case VK_RETURN:
            SendMessage(hDlg, WM_COMMAND, IDOK, 0);
            return TRUE;
        case VK_ESCAPE:
            SendMessage(hDlg, WM_COMMAND, IDCANCEL, 0);
            return TRUE;
        case VK_LEFT:
            cycle_key(hDlg, s, -1);
            return TRUE;
        case VK_RIGHT:
            cycle_key(hDlg, s, +1);
            return TRUE;
        case VK_UP:
            s->notation_local = (s->notation_local + kNotationCount - 1) % kNotationCount;
            update_display(hDlg, s);
            return TRUE;
        case VK_DOWN:
            s->notation_local = (s->notation_local + 1) % kNotationCount;
            update_display(hDlg, s);
            return TRUE;
        case VK_DELETE:
        case VK_BACK:
            clear_notes(hDlg, s);
            return TRUE;
        default: {
            // Piano key — only on first press (suppress repeat)
            if ((lParam >> 30) & 1) return TRUE;
            const int note = vk_to_midi(static_cast<UINT>(wParam));
            if (note >= 0 && !s->key_pressed[note]) {
                s->key_pressed[note] = true;
                s->midi.NoteOn(note);
                s->histogram[note % 12] += 1.0f;
                if (s->manual_key < 0)  // auto-update inference only when not locked
                    update_display(hDlg, s);
            }
            return TRUE;
        }
        }
    }

    case WM_KEYUP: {
        if (!s) break;
        const int note = vk_to_midi(static_cast<UINT>(wParam));
        if (note >= 0 && s->key_pressed[note]) {
            s->key_pressed[note] = false;
            s->midi.NoteOff(note);
        }
        return TRUE;
    }

    case WM_COMMAND: {
        if (!s) break;
        switch (LOWORD(wParam)) {
        case IDOK: {
            // Determine the final key value
            KeyFinder::key_t key;
            if (s->manual_key >= 0)
                key = static_cast<KeyFinder::key_t>(s->manual_key);
            else
                key = best_key_from_histogram(s->histogram);

            if (key != KeyFinder::SILENCE) {
                // Use the configured (Preferences) notation for the stored value,
                // NOT notation_local — Up/Down cycling is display-only.
                const int cfg_n = static_cast<int>(foo_musical_key::cfg_notation.get());
                const std::string key_str = key_text(key, cfg_n);
                if (!key_str.empty()) {
                    file_info_impl info;
                    if (s->track->get_info(info)) {
                        pfc::string8 tag_name = foo_musical_key::cfg_tag_name.get();
                        if (tag_name.is_empty()) tag_name = foo_musical_key::kDefaultTagName;
                        info.meta_set(tag_name, key_str.c_str());
                        metadb_hint_list_v3::ptr hints = metadb_hint_list_v3::create();
                        hints->add_hint_forced(s->track, info,
                                               s->track->get_filestats(), true);
                        hints->on_done();
                    }
                    s->confirmed = true;
                }
            }
            s->running = false;
            close_dialog(hDlg);
            return TRUE;
        }
        case IDCANCEL:
            s->running = false;
            close_dialog(hDlg);
            return TRUE;
        case IDC_CLEAR_NOTES:
            clear_notes(hDlg, s);
            return TRUE;
        }
        break;
    }

    case WM_CLOSE:
        SendMessage(hDlg, WM_COMMAND, IDCANCEL, 0);
        return TRUE;

    case WM_FMK_REACTIVATE:
        // The main window was activated while this dialog is open: take the
        // activation back; the dialog manager restores the focused control.
        // With its own taskbar button the dialog can be minimised on its own,
        // and a minimised window cannot usefully take the focus.
        if (IsIconic(hDlg)) ShowWindow(hDlg, SW_RESTORE);
        SetForegroundWindow(hDlg);
        return TRUE;

    case WM_DESTROY:
        unwatch_owner(hDlg);
        if (s) {
            s->midi.Close();
            s->running = false;
        }
        return TRUE;
    }
    return FALSE;
}

// ---------------------------------------------------------------------------
// Public entry point
// ---------------------------------------------------------------------------
void ShowManualKeyDialog(HWND parent, metadb_handle_ptr track) {
    DlgState state;
    state.track = track;

    HWND hDlg = CreateDialogParamW(
        core_api::get_my_instance(),
        MAKEINTRESOURCEW(IDD_MANUAL_KEY),
        parent,
        DlgProc,
        reinterpret_cast<LPARAM>(&state));

    if (!hDlg) {
        popup_message::g_show("Failed to create Manual Key dialog.",
                              "Musical Key Analyser", popup_message::icon_error);
        return;
    }

    // Own Alt+Tab and taskbar entry: the dialog is owned by the main window,
    // so without this Alt+Tab offers only the main window, which is disabled
    // while the dialog is open; Windows then sometimes leaves the focus on
    // it, and screen readers announce "unavailable" (bead fmk-vj0).
    SetWindowLongPtrW(hDlg, GWL_EXSTYLE,
                      GetWindowLongPtrW(hDlg, GWL_EXSTYLE) | WS_EX_APPWINDOW);
    // Tells foobar2000 which modal dialog is open, so it can bring it to the
    // front instead of starting other modal operations.
    modal_dialog_scope modal_scope(hDlg);

    ShowWindow(hDlg, SW_SHOW);
    EnableWindow(parent, FALSE);
    watch_owner(hDlg);
    SetForegroundWindow(hDlg);

    // Custom message loop: redirect WM_KEYDOWN/WM_KEYUP to the dialog window
    // before IsDialogMessage gets a chance to swallow them.
    MSG msg;
    while (state.running) {
        if (!GetMessage(&msg, nullptr, 0, 0)) {
            // WM_QUIT — re-post and bail out. Close the dialog properly first:
            // its WM_DESTROY needs `state`, which ends with this function, and
            // the main window must not stay subclassed.
            if (IsWindow(hDlg)) close_dialog(hDlg);
            PostQuitMessage(static_cast<int>(msg.wParam));
            break;
        }

        // Redirect keyboard messages originating from the dialog or its children
        if ((msg.message == WM_KEYDOWN || msg.message == WM_KEYUP) &&
            (msg.hwnd == hDlg || IsChild(hDlg, msg.hwnd)))
        {
            msg.hwnd = hDlg;
            DispatchMessage(&msg);
            continue;
        }

        // Default dialog message processing for everything else
        if (!IsDialogMessage(hDlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
    }

    EnableWindow(parent, TRUE);
    SetForegroundWindow(parent);
}
