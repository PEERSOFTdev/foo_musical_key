#include "stdafx.h"
#include "preferences.h"
#include "guids.h"
#include "key_detection_thread.h"
#include "manual_key_dialog.h"
#include "core/custom_codes.h"
#include <algorithm>
#include <cstdio>
#include <iterator>
#include <string>
#include <vector>

// Test hooks for scripts\fb2k-settings-test.ps1, run against throwaway
// portable foobar2000 installs (HANDOFF.md 3.9, 6.6). Modelled on
// foo_codepage_fixer's src/self_test.cpp. When no FMK_SELFTEST_* environment
// variable is set, which is always the case for normal users, this does
// nothing.
//
// - FMK_SELFTEST_REPORT=<file>, where <file> lies in the folder of the running
//   foobar2000.exe (otherwise ignored): once foobar2000 has finished starting, write
//   foobar2000's version, the architecture and every setting of this
//   component to <file> (UTF-8, key=value lines, ending "report_complete=1"),
//   then quit foobar2000 normally, so settings are saved.
// - FMK_SELFTEST_SET_SETTINGS=1, together with the report: first store the
//   fixed non-default values below, so a later run (possibly with another
//   build) can check they survived.
// - FMK_SELFTEST_DETECT_DIR=<folder>, together with the report: load the
//   *.wav files in <folder> into foobar2000's database, run the context menu
//   command "Detect key" on them by its GUID, exactly as a user would, wait
//   until every file has the key tag (or a watchdog expires), and add one
//   "detect=<file name>|<tag value as hex>" line per file plus
//   "detect_complete=1|0" to the report (scripts\fb2k-detect-test.ps1).
// - FMK_SELFTEST_OPEN_MANUAL_FILE=<audio file>, together with the report:
//   open the manual (piano) dialog for that file exactly as the context menu
//   does, and finish the report only when the dialog is closed
//   ("manual_dialog_closed=1"). scripts\fb2k-focus-test.ps1 meanwhile moves
//   the foreground window around, checks where the focus lands, and closes
//   the dialog with WM_CLOSE (= Escape, nothing written).

namespace {

// Values a user would never have by accident; the script compares against
// the same values. The custom codes include non-ASCII text and an empty slot.
constexpr char kSeedTagName[] = "Selftest Key \xC3\xA9";  // "Selftest Key é"
constexpr int64_t kSeedNotation = 4;                     // Custom
constexpr int64_t kSeedSkipExisting = 1;
constexpr int64_t kSeedAutoWrite = 1;

foo_musical_key::core::CustomCodes seed_custom_codes() {
    foo_musical_key::core::CustomCodes codes;
    for (int i = 0; i < foo_musical_key::core::kCustomCodeSlots; ++i)
        codes[i] = "k" + std::to_string(i);
    codes[3] = "";                                        // empty slot stays empty
    codes[foo_musical_key::core::kSilenceSlot] = "\xE2\x80\x94";  // em dash
    return codes;
}

std::wstring environment_value(const wchar_t* name) {
    const DWORD needed = GetEnvironmentVariableW(name, nullptr, 0);
    if (needed == 0) return {};
    std::wstring value(needed, L'\0');
    const DWORD written = GetEnvironmentVariableW(name, value.data(), needed);
    value.resize(written);
    return value;
}

// Codes are reported in hex so tabs, empty slots and UTF-8 survive any
// console or file encoding on the way to the script.
std::string hex(const std::string& bytes) {
    static const char digits[] = "0123456789abcdef";
    std::string out;
    for (unsigned char c : bytes) {
        out += digits[c >> 4];
        out += digits[c & 0x0F];
    }
    return out;
}

// Writes the report (always ending "report_complete=1") and quits foobar2000
// normally, so changed settings are saved.
void finish(const std::wstring& report_path, std::string report) {
    report += "report_complete=1\n";
    FILE* file = nullptr;
    if (_wfopen_s(&file, report_path.c_str(), L"wb") == 0 && file) {
        fwrite(report.data(), 1, report.size(), file);
        fclose(file);
    }
    standard_commands::main_exit();
}

// The tag field detection writes to, as key_detection_thread resolves it.
pfc::string8 effective_tag_name() {
    pfc::string8 name = foo_musical_key::cfg_tag_name.get();
    if (name.is_empty()) name = foo_musical_key::kDefaultTagName;
    return name;
}

// State of a running detection check; only touched on the main thread.
struct DetectCheck {
    std::wstring             report_path;
    std::string              report;      // the settings part, written first
    metadb_handle_list       tracks;
    std::vector<std::string> names;       // file names, parallel to tracks
    ULONGLONG                deadline = 0;
    unsigned                 batches_before = 0;  // key_detection_thread::finished_batches() at start
};
DetectCheck* g_detect = nullptr;

// Generous: a 12 s test file takes well under a second; the watchdog only
// guarantees a report (detect_complete=0) instead of a hang.
constexpr ULONGLONG kDetectWatchdogMs = 120000;

// Main-thread timer: finishes once every file has the key tag or the
// watchdog expires.
void CALLBACK poll_detection(HWND, UINT, UINT_PTR timer, DWORD) {
    DetectCheck& check = *g_detect;
    const pfc::string8 tag = effective_tag_name();
    bool all = true;
    std::string lines;
    for (t_size i = 0; i < check.tracks.get_count(); ++i) {
        file_info_impl info;
        const char* value = check.tracks[i]->get_info(info) ? info.meta_get(tag, 0) : nullptr;
        if (value == nullptr) all = false;
        lines += "detect=" + check.names[i] + "|" + (value ? hex(value) : std::string()) + "\n";
    }
    // Done when every file has its tag, when the batch has finished anyway
    // (some file got no key), or when the watchdog expires.
    const bool batch_over = key_detection_thread::finished_batches() > check.batches_before;
    if (!all && !batch_over && GetTickCount64() < check.deadline) return;
    KillTimer(nullptr, timer);
    std::string report = check.report;
    report += std::string("detect_complete=") + (all ? "1" : "0") + "\n" + lines;
    const std::wstring path = check.report_path;
    delete g_detect;
    g_detect = nullptr;
    finish(path, report);
}

// Starts the detection check; the report is finished later by poll_detection.
void start_detect_check(const std::wstring& report_path, std::string report,
                        const std::wstring& folder) {
    std::vector<std::wstring> files;
    WIN32_FIND_DATAW found = {};
    const HANDLE search = FindFirstFileW((folder + L"\\*.wav").c_str(), &found);
    if (search != INVALID_HANDLE_VALUE) {
        do {
            if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) files.push_back(found.cFileName);
        } while (FindNextFileW(search, &found));
        FindClose(search);
    }
    std::sort(files.begin(), files.end());
    if (files.empty()) {
        finish(report_path, report + "detect_complete=0\ndetect_error=no .wav files in the folder\n");
        return;
    }

    auto check = new DetectCheck;
    check->report_path = report_path;
    check->report = std::move(report);
    for (const std::wstring& name : files) {
        pfc::string8 canonical;
        filesystem::g_get_canonical_path(pfc::stringcvt::string_utf8_from_wide((folder + L"\\" + name).c_str()), canonical);
        metadb_handle_ptr handle;
        metadb::get()->handle_create(handle, make_playable_location(canonical, 0));
        check->tracks.add_item(handle);
        check->names.push_back(pfc::stringcvt::string_utf8_from_wide(name.c_str()).get_ptr());
    }
    g_detect = check;

    // The detection thread writes its result only for tracks whose info
    // foobar2000 has loaded, as it always has for tracks in a playlist; files
    // known only by path must be loaded first.
    metadb_io_v2::get()->load_info_async(
        check->tracks, metadb_io::load_info_default, core_api::get_main_window(),
        metadb_io_v2::op_flag_no_errors | metadb_io_v2::op_flag_delay_ui,
        fb2k::makeCompletionNotify([](unsigned) {
            g_detect->batches_before = key_detection_thread::finished_batches();
            if (!menu_helpers::run_command_context(guid_menu_detect_key, pfc::guid_null, g_detect->tracks)) {
                // Report at once why nothing happened, instead of waiting out
                // the watchdog with only empty tags to show.
                std::string report = g_detect->report + "detect_complete=0\ndetect_error=context menu command \"Detect key\" could not be run\n";
                const std::wstring path = g_detect->report_path;
                delete g_detect;
                g_detect = nullptr;
                finish(path, report);
                return;
            }
            g_detect->deadline = GetTickCount64() + kDetectWatchdogMs;
            SetTimer(nullptr, 0, 250, poll_detection);
        }));
}

void run_self_test(const std::wstring& report_path) {
    using namespace foo_musical_key;
    if (environment_value(L"FMK_SELFTEST_SET_SETTINGS") == L"1") {
        cfg_tag_name = kSeedTagName;
        cfg_notation = static_cast<t_int32>(kSeedNotation);
        cfg_skip_existing = static_cast<t_int32>(kSeedSkipExisting);
        cfg_auto_write = static_cast<t_int32>(kSeedAutoWrite);
        cfg_custom_codes = core::serialize_custom_codes(seed_custom_codes()).c_str();
    }

    std::string report;
    report += "fb2k_version=" + std::string(core_version_info::g_get_version_string()) + "\n";
    report += std::string("arch=") + (sizeof(void*) == 8 ? "x64" : "x86") + "\n";
    report += "tag_name_hex=" + hex(cfg_tag_name.get().get_ptr()) + "\n";
    report += "notation=" + std::to_string(cfg_notation.get()) + "\n";
    report += "skip_existing=" + std::to_string(cfg_skip_existing.get()) + "\n";
    report += "auto_write=" + std::to_string(cfg_auto_write.get()) + "\n";
    report += "custom_codes_hex=" + hex(cfg_custom_codes.get().get_ptr()) + "\n";

    const std::wstring detect_dir = environment_value(L"FMK_SELFTEST_DETECT_DIR");
    if (!detect_dir.empty()) {
        start_detect_check(report_path, std::move(report), detect_dir);
        return;
    }

    const std::wstring manual_file = environment_value(L"FMK_SELFTEST_OPEN_MANUAL_FILE");
    if (!manual_file.empty()) {
        // An exception must end up in the report, not crash foobar2000 from
        // inside this main-thread callback.
        try {
            pfc::string8 canonical;
            filesystem::g_get_canonical_path(pfc::stringcvt::string_utf8_from_wide(manual_file.c_str()), canonical);
            metadb_handle_ptr handle;
            metadb::get()->handle_create(handle, make_playable_location(canonical, 0));
            // Blocks in the dialog's own message loop until the dialog closes,
            // like the context menu command "Detect key manually".
            ShowManualKeyDialog(core_api::get_main_window(), handle);
            report += "manual_dialog_closed=1\n";
        } catch (const std::exception& e) {
            report += std::string("manual_dialog_error=") + e.what() + "\n";
        }
    }
    finish(report_path, report);
}

// The folder part of a path, without the trailing separator.
std::wstring parent_folder(const std::wstring& path) {
    const size_t cut = path.find_last_of(L"\\/");
    return cut == std::wstring::npos ? std::wstring() : path.substr(0, cut);
}

// Guard for the release DLL, which users install too: the hooks act only when
// the report goes next to the running foobar2000.exe, as in the scripts'
// throwaway installs. A stray FMK_SELFTEST_REPORT in a user's environment then
// cannot make their foobar2000 quit or overwrite their settings.
bool report_path_allowed(const std::wstring& report_path) {
    wchar_t exe[MAX_PATH * 4] = {};
    const DWORD length = GetModuleFileNameW(nullptr, exe, static_cast<DWORD>(std::size(exe)));
    if (length == 0 || length >= std::size(exe)) return false;
    return _wcsicmp(parent_folder(exe).c_str(), parent_folder(report_path).c_str()) == 0;
}

class self_test_initquit : public initquit {
public:
    void on_init() override {
        const std::wstring report_path = environment_value(L"FMK_SELFTEST_REPORT");
        if (report_path.empty() || !report_path_allowed(report_path)) return;
        // Deferred to the main thread's message loop, so every component's
        // on_init (the notation migration included) has run first.
        fb2k::inMainThread([report_path] { run_self_test(report_path); });
    }
    void on_quit() override {}
};

FB2K_SERVICE_FACTORY(self_test_initquit);

} // namespace
