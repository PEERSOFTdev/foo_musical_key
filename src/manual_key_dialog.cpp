#include "stdafx.h"
#include "manual_key_dialog.h"
#include "key_profile.h"
#include "key_notations.h"
#include "midi_output.h"
#include "preferences.h"
#include "resource.h"
#include <SDK/coreDarkMode.h>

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

// Resolves the key to a string using the dialog's local notation.
// For Custom notation, loads cfg_custom_codes into out_storage (caller keeps it alive).
static const char* key_to_string_local(KeyFinder::key_t key, int notation_local,
                                        pfc::string8& out_storage) {
    const auto notation = static_cast<KeyNotation>(notation_local);
    if (notation != KeyNotation::Custom)
        return key_to_string(key, notation);
    pfc::string8 codes[25];
    foo_musical_key::get_custom_codes(codes);
    const char* ptrs[25];
    for (int i = 0; i < 25; ++i) ptrs[i] = codes[i].get_ptr();
    out_storage = key_to_string(key, notation, ptrs);
    return out_storage.get_ptr();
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
    pfc::string8 label_storage;
    pfc::string8 display;
    display += "[";
    display += notation_name(s->notation_local);
    display += "]  ";
    if (key == KeyFinder::SILENCE) {
        display += "(none)";
    } else {
        const char* ks = key_to_string_local(key, s->notation_local, label_storage);
        display += (ks && *ks) ? ks : "(none)";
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
static void play_triad(DlgState* s, int key_t) {
    s->midi.AllNotesOff();
    const int pitch_class = (key_t / 2 + 9) % 12;  // A=9 is key_t 0
    const int root4 = 60 + pitch_class;              // octave 4
    const int root5 = 72 + pitch_class;              // octave 5 (doubling)
    const bool minor = (key_t % 2) == 1;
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
                pfc::string8 key_str_storage;
                const int cfg_n = static_cast<int>(foo_musical_key::cfg_notation.get());
                const char* key_str = key_to_string_local(key, cfg_n, key_str_storage);
                if (key_str && *key_str) {
                    file_info_impl info;
                    if (s->track->get_info(info)) {
                        pfc::string8 tag_name = foo_musical_key::cfg_tag_name.get();
                        if (tag_name.is_empty()) tag_name = foo_musical_key::kDefaultTagName;
                        info.meta_set(tag_name, key_str);
                        metadb_hint_list_v3::ptr hints = metadb_hint_list_v3::create();
                        hints->add_hint_forced(s->track, info,
                                               s->track->get_filestats(), true);
                        hints->on_done();
                    }
                    s->confirmed = true;
                }
            }
            s->running = false;
            DestroyWindow(hDlg);
            return TRUE;
        }
        case IDCANCEL:
            s->running = false;
            DestroyWindow(hDlg);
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

    case WM_DESTROY:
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

    ShowWindow(hDlg, SW_SHOW);
    EnableWindow(parent, FALSE);

    // Custom message loop: redirect WM_KEYDOWN/WM_KEYUP to the dialog window
    // before IsDialogMessage gets a chance to swallow them.
    MSG msg;
    while (state.running) {
        if (!GetMessage(&msg, nullptr, 0, 0)) {
            // WM_QUIT — re-post and bail out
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
