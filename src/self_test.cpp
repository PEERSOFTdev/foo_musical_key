#include "stdafx.h"
#include "preferences.h"
#include "guids.h"
#include "key_detection_thread.h"
#include "key_detector.h"
#include "manual_key_dialog.h"
#include "core/cue_path.h"
#include "core/custom_codes.h"
#include <algorithm>
#include <chrono>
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
//   *.wav, *.mp3, *.flac and *.m4a files and the tracks of *.cue sheets (an
//   audio file named like a sheet is left to the sheet) in <folder> into foobar2000's database, run the context menu
//   command "Detect key" on them by its GUID, exactly as a user would, wait
//   until every file has the key tag (or a watchdog expires), and add one
//   "detect=<file name>|<tag value as hex>" line per track (a CUE track is
//   named "<sheet name>:<n>") plus
//   "detect_complete=1|0" to the report (scripts\fb2k-detect-test.ps1).
//   With FMK_SELFTEST_DETECT_AUTO_WRITE=1, first turn on "Automatically
//   write key tag to file after detection", and once the database has every
//   key, also read each file's tag back from the file on disk (not from the
//   database, which has the key whether or not the file write worked) until
//   it matches the database or the watchdog expires: one
//   "detect_file=<file name>|<tag value in the file as hex>" line per file
//   plus "detect_file_complete=1|0". Tracks of a .cue sheet are never written,
//   so they are not waited for; after a few seconds more, "detect_after=<name>|
//   <tag value as hex>" gives what the database holds then. "detect_path=
//   <name>|<path as hex>" gives the path of each sheet track.
// - FMK_SELFTEST_COMPARE_DIR=<folder>, together with the report: decode every
//   file below <folder> that foobar2000 can play (first subsong only) and
//   analyse it both whole-track and in chunks, reading the files only (no
//   tags). First "compare_unreadable=<folder hex>|<GetLastError>" for each
//   folder that could not be listed, then one line per file,
//   "compare=<relative path as hex>|<whole key, -1 if longer than the cap,
//   -2 if the channel count changed>|<chunked key>|<whole margin>|<chunked
//   margin>|<chroma distance>|<seconds>" or "compare_error=<path hex>|
//   <message hex>", then counts (files not audio, cloud-only files and links
//   left out) and "compare_complete=1|0". Optional: FMK_SELFTEST_COMPARE_MAX_MINUTES
//   (whole-track cap in minutes of 44.1 kHz stereo, counted as samples;
//   default 10 on x64, 5 on x86) and FMK_SELFTEST_COMPARE_LIMIT (stop after
//   that many files).
//   scripts\fb2k-compare-test.ps1, HANDOFF.md 6.2.
// - FMK_SELFTEST_TIME_DIR=<folder>, together with the report: run the
//   detection code of "Detect key" (detect_keys) on every playable file below
//   <folder>, first subsong only, without tagging, and time the analysis.
//   FMK_SELFTEST_TIME_WORKERS=<n> sets the number of tracks analysed at once
//   (default: what "Detect key" would use). Lines "time_key=<relative path
//   hex>|<key, -1 if it failed>|<seconds for that track>",
//   "time_error=<path hex>|<message hex>" for
//   files that could not be opened, then time_workers, time_cores,
//   time_tracks, time_failed, time_unopened, time_unreadable_folders,
//   time_seconds and "time_complete=1|0". scripts\fb2k-parallel-test.ps1,
//   HANDOFF.md 3.16.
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
constexpr int64_t kSeedAnalysisThreads = 3;              // "Tracks analysed at once"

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
    bool                     verify_files = false; // FMK_SELFTEST_DETECT_AUTO_WRITE=1
    std::string              detect_lines;         // database phase result, once over
    std::vector<std::string> db_values;            // tag values in the database, parallel to tracks
    t_int32                  auto_write_before = 0; // restored after the file phase
};
DetectCheck* g_detect = nullptr;

// Generous: a 12 s test file takes well under a second; the watchdog only
// guarantees a report (detect_complete=0) instead of a hang.
constexpr ULONGLONG kDetectWatchdogMs = 120000;

// The tag as stored in the file itself: a fresh info reader opens the file,
// bypassing foobar2000's database. The read lock is what foobar2000's own tag
// writing respects, so this check cannot make the write it is checking fail
// with a sharing violation. Worker thread only: waiting for the lock on the
// main thread could deadlock against the writer.
bool read_tag_from_file(const metadb_handle_ptr& track, const char* tag,
                        std::string& value, std::string& error) {
    try {
        abort_callback_dummy abort;
        const file_lock_ptr lock = file_lock_manager::get()->acquire_read(track->get_path(), abort);
        service_ptr_t<input_info_reader> reader;
        input_entry::g_open_for_info_read(reader, nullptr, track->get_path(), abort);
        file_info_impl info;
        reader->get_info(track->get_subsong_index(), info, abort);
        const char* found = info.meta_get(tag, 0);
        value = found ? found : "";
        return true;
    } catch (const std::exception& e) {
        error = e.what();
        return false;
    }
}

void finish_detect_check(std::string tail) {
    std::string report = g_detect->report + g_detect->detect_lines + tail;
    const std::wstring path = g_detect->report_path;
    // Leave the test profile as it was found: foobar2000 saves the setting on
    // exit, and a later manual "Detect key" there must not write files.
    if (g_detect->verify_files) foo_musical_key::cfg_auto_write = g_detect->auto_write_before;
    delete g_detect;
    g_detect = nullptr;
    finish(path, report);
}

// File phase: on a worker thread, reads every file until each carries the key
// the database has, or the watchdog expires, then finishes on the main thread.
void start_file_check() {
    const DetectCheck& check = *g_detect;
    fb2k::splitTask([tracks = check.tracks, names = check.names, expected = check.db_values,
                     tag = effective_tag_name(), deadline = check.deadline] {
        bool all = false;
        std::string lines;
        for (;;) {
            all = true;
            lines.clear();
            for (t_size i = 0; i < tracks.get_count(); ++i) {
                std::string value, error;
                const bool read = read_tag_from_file(tracks[i], tag, value, error);
                // Sheet tracks are never written; detect_after covers them.
                if (!foo_musical_key::core::is_external_cue_path(tracks[i]->get_path())
                    && (!read || value != expected[i])) all = false;
                lines += "detect_file=" + names[i] + "|" + hex(value) + "\n";
                if (!read) lines += "detect_file_error=" + names[i] + ": " + error + "\n";
            }
            if (all || GetTickCount64() >= deadline) break;
            Sleep(250);
        }
        // The sheet tracks are not waited for above, so give a write that
        // should not have been started time to take their keys away.
        Sleep(3000);
        fb2k::inMainThread([tail = std::string("detect_file_complete=") + (all ? "1" : "0") + "\n" + lines] {
            // The database again, after the writing: a failed write must not
            // have cost a track its key there.
            std::string after;
            const pfc::string8 tag_name = effective_tag_name();
            for (t_size i = 0; i < g_detect->tracks.get_count(); ++i) {
                file_info_impl info;
                const char* value = g_detect->tracks[i]->get_info(info) ? info.meta_get(tag_name, 0) : nullptr;
                after += "detect_after=" + g_detect->names[i] + "|" + (value ? hex(value) : std::string()) + "\n";
            }
            finish_detect_check(tail + after);
        });
    });
}

// Main-thread timer: finishes once every file has the key tag or the
// watchdog expires.
void CALLBACK poll_detection(HWND, UINT, UINT_PTR timer, DWORD) {
    DetectCheck& check = *g_detect;
    const pfc::string8 tag = effective_tag_name();
    bool all = true;
    std::string lines;
    std::vector<std::string> values;
    for (t_size i = 0; i < check.tracks.get_count(); ++i) {
        file_info_impl info;
        const char* value = check.tracks[i]->get_info(info) ? info.meta_get(tag, 0) : nullptr;
        if (value == nullptr) all = false;
        values.push_back(value ? value : "");
        lines += "detect=" + check.names[i] + "|" + (value ? hex(value) : std::string()) + "\n";
    }
    // Done when every file has its tag, when the batch has finished anyway
    // (some file got no key), or when the watchdog expires.
    const bool batch_over = key_detection_thread::finished_batches() > check.batches_before;
    const bool waiting = GetTickCount64() < check.deadline;
    // Auto-write starts only when the batch ends (key_detection_thread::
    // on_done), so the file phase waits for that even with every key in.
    if (!batch_over && waiting && (!all || check.verify_files)) return;
    KillTimer(nullptr, timer);
    check.detect_lines = std::string("detect_complete=") + (all ? "1" : "0") + "\n" + lines;
    if (!check.verify_files) {
        finish_detect_check("");
        return;
    }
    if (!all || !batch_over) {
        finish_detect_check(std::string("detect_file_complete=0\ndetect_file_error=no file was read: ")
                            + (batch_over ? "some file got no key" : "the batch did not finish in time") + "\n");
        return;
    }
    check.db_values = std::move(values);
    // A fresh watchdog for the writing, which runs after detection.
    check.deadline = GetTickCount64() + kDetectWatchdogMs;
    start_file_check();
}

std::vector<std::wstring> list_files(const std::wstring& folder, const wchar_t* pattern) {
    std::vector<std::wstring> names;
    WIN32_FIND_DATAW found = {};
    const HANDLE search = FindFirstFileW((folder + pattern).c_str(), &found);
    if (search == INVALID_HANDLE_VALUE) return names;
    do {
        if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) names.push_back(found.cFileName);
    } while (FindNextFileW(search, &found));
    FindClose(search);
    return names;
}

// Starts the detection check; the report is finished later by poll_detection.
void start_detect_check(const std::wstring& report_path, std::string report,
                        const std::wstring& folder, t_int32 auto_write_before) {
    std::vector<std::wstring> files;
    // Several formats, because each has its own tag writer.
    for (const wchar_t* pattern : { L"\\*.wav", L"\\*.mp3", L"\\*.flac", L"\\*.m4a", L"\\*.cue" }) {
        for (const std::wstring& name : list_files(folder, pattern)) files.push_back(name);
    }
    std::sort(files.begin(), files.end());
    if (files.empty()) {
        finish(report_path, report + "detect_complete=0\ndetect_error=no audio files in the folder\n");
        return;
    }

    auto check = new DetectCheck;
    check->report_path = report_path;
    check->report = std::move(report);
    const std::vector<std::wstring> sheets = list_files(folder, L"\\*.cue");
    for (const std::wstring& name : files) {
        const std::wstring stem = name.substr(0, name.rfind(L'.'));
        const bool is_sheet = std::find(sheets.begin(), sheets.end(), name) != sheets.end();
        // The image of a CUE sheet is tested through the sheet's tracks.
        if (!is_sheet && std::find(sheets.begin(), sheets.end(), stem + L".cue") != sheets.end()) continue;
        pfc::string8 canonical;
        filesystem::g_get_canonical_path(pfc::stringcvt::string_utf8_from_wide((folder + L"\\" + name).c_str()), canonical);
        const std::string utf8_name = pfc::stringcvt::string_utf8_from_wide(name.c_str()).get_ptr();
        if (!is_sheet) {
            metadb_handle_ptr handle;
            metadb::get()->handle_create(handle, make_playable_location(canonical, 0));
            check->tracks.add_item(handle);
            check->names.push_back(utf8_name);
            continue;
        }
        // A sheet is added as foobar2000 adds dropped files, so that its tracks
        // are what a user's playlist would hold. The path of each is reported.
        metadb_handle_list sheet_tracks;
        const char* url = canonical.get_ptr();
        playlist_incoming_item_filter::get()->process_locations(
            pfc::list_single_ref_t<const char*>(url), sheet_tracks, false, nullptr, nullptr,
            core_api::get_main_window());
        for (t_size t = 0; t < sheet_tracks.get_count(); ++t) {
            const std::string track_name = utf8_name + ":" + std::to_string(sheet_tracks[t]->get_subsong_index());
            check->report += "detect_path=" + track_name + "|" + hex(sheet_tracks[t]->get_path()) + "\n";
            check->tracks.add_item(sheet_tracks[t]);
            check->names.push_back(track_name);
        }
    }
    // run_self_test has turned on auto-write already for this case.
    check->verify_files = environment_value(L"FMK_SELFTEST_DETECT_AUTO_WRITE") == L"1";
    check->auto_write_before = auto_write_before;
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

// ---- Whole-track against chunked analysis (FMK_SELFTEST_COMPARE_DIR) ----

// The whole-track side holds the track in memory as v1.2.1 did, peaking at
// about 5.5 times its samples as double (HANDOFF.md 3.5). Default caps, in
// samples (frames x channels): 10 minutes of 44.1 kHz stereo on x64 (about
// 2.3 GB peak), 5 on x86 (about 0.8 GB of its address space). Tracks with
// more samples get only the chunked side.
constexpr unsigned long long kCompareMaxWholeSamples =
    (sizeof(void*) == 8 ? 10ull : 5ull) * 60 * 44100 * 2;

void append_report(const std::wstring& report_path, const std::string& text) {
    FILE* file = nullptr;
    if (_wfopen_s(&file, report_path.c_str(), L"ab") == 0 && file) {
        fwrite(text.data(), 1, text.size(), file);
        fclose(file);
    }
}

std::string utf8(const std::wstring& text) {
    return pfc::stringcvt::string_utf8_from_wide(text.c_str()).get_ptr();
}

struct FileWalk {
    std::vector<std::wstring> files;   // full paths
    size_t links      = 0;             // symbolic links and junctions, not followed
    size_t cloud_only = 0;             // OneDrive and similar: not on the disk
    // Folders that could not be listed (no access, or a path too long for
    // the API), with GetLastError(): reported, so a run cannot quietly
    // leave out part of the folder.
    std::vector<std::pair<std::wstring, DWORD>> unreadable;
};

// Every file below `folder`, recursively. Symbolic links and junctions are
// not followed, so a loop cannot trap the walk. Other reparse points are
// walked: OneDrive marks every file and folder as one, even those kept on
// the device. Files whose data is only in the cloud are counted and left
// out, because reading them would download them.
void list_files(const std::wstring& folder, FileWalk& walk) {
    WIN32_FIND_DATAW found = {};
    const HANDLE search = FindFirstFileW((folder + L"\\*").c_str(), &found);
    if (search == INVALID_HANDLE_VALUE) {
        walk.unreadable.emplace_back(folder, GetLastError());
        return;
    }
    do {
        const std::wstring name = found.cFileName;
        if (name == L"." || name == L"..") continue;
        const DWORD attributes = found.dwFileAttributes;
        if ((attributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
            (found.dwReserved0 == IO_REPARSE_TAG_SYMLINK || found.dwReserved0 == IO_REPARSE_TAG_MOUNT_POINT)) {
            ++walk.links;
            continue;
        }
        const std::wstring path = folder + L"\\" + name;
        if (attributes & FILE_ATTRIBUTE_DIRECTORY) {
            list_files(path, walk);
        } else if (attributes & (FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS | FILE_ATTRIBUTE_RECALL_ON_OPEN | FILE_ATTRIBUTE_OFFLINE)) {
            ++walk.cloud_only;
        } else {
            walk.files.push_back(path);
        }
    } while (FindNextFileW(search, &found));
    FindClose(search);
}

// The whole-track key, or why there is none: -1 over the memory cap, -2 the
// channel count changed mid-track (the script names both).
std::string whole_field(const foo_musical_key::core::ComparisonResult& r) {
    using foo_musical_key::core::WholeSkip;
    switch (r.whole_skipped) {
    case WholeSkip::too_long:         return "-1";
    case WholeSkip::channels_changed: return "-2";
    case WholeSkip::none:             break;
    }
    return std::to_string(r.whole.best);
}

std::string number(double value) {
    char text[32];
    snprintf(text, sizeof(text), "%.6g", value);
    return text;
}

// Decodes each file once on a threaded_process worker, as "Detect key" does
// (whether our own threads may decode is open, HANDOFF.md 6.1), and reports
// both keys. Reads files only: nothing goes through key_detection_thread,
// which would write tags. One report line per file, appended as it finishes,
// so a crash or a timeout keeps the results so far.
class compare_run : public threaded_process_callback {
public:
    compare_run(std::wstring report_path, std::wstring folder, unsigned long long max_whole_samples, size_t limit)
        : m_report_path(std::move(report_path)), m_folder(std::move(folder)),
          m_max_whole_samples(max_whole_samples), m_limit(limit) {}

    void run(threaded_process_status& status, abort_callback& abort) override {
        try {
            FileWalk walk;
            list_files(m_folder, walk);
            for (const auto& [path, error] : walk.unreadable)
                append_report(m_report_path, "compare_unreadable=" + hex(utf8(path)) + "|" + std::to_string(error) + "\n");
            std::vector<std::wstring>& files = walk.files;
            std::sort(files.begin(), files.end());
            size_t analysed = 0, errors = 0, unsupported = 0;
            for (size_t i = 0; i < files.size(); ++i) {
                abort.check();
                if (m_limit != 0 && analysed + errors >= m_limit) break;
                pfc::string8 canonical;
                filesystem::g_get_canonical_path(utf8(files[i]).c_str(), canonical);
                // Cover art, playlists and the like: not audio to foobar2000.
                if (!input_entry::g_is_supported_path(canonical)) { ++unsupported; continue; }
                status.set_item_path(canonical);
                status.set_progress(i, files.size());
                const std::string relative = utf8(files[i].substr(m_folder.size() + 1));
                std::string line;
                try {
                    // First subsong only: the first track of a cue sheet or
                    // other multi-track file.
                    const foo_musical_key::core::ComparisonResult r =
                        compare_whole_and_chunked(canonical, m_max_whole_samples, abort);
                    line = "compare=" + hex(relative)
                         + "|" + whole_field(r)
                         + "|" + std::to_string(r.chunked.best)
                         + "|" + number(r.whole.margin)
                         + "|" + number(r.chunked.margin)
                         + "|" + number(r.distance)
                         + "|" + number(r.seconds) + "\n";
                    ++analysed;
                } catch (const foobar2000_io::exception_aborted&) {
                    throw;
                } catch (const std::exception& e) {
                    line = "compare_error=" + hex(relative) + "|" + hex(e.what()) + "\n";
                    ++errors;
                }
                append_report(m_report_path, line);
            }
            m_summary = "compare_analysed=" + std::to_string(analysed) + "\n"
                      + "compare_errors=" + std::to_string(errors) + "\n"
                      + "compare_unsupported=" + std::to_string(unsupported) + "\n"
                      + "compare_cloud_only=" + std::to_string(walk.cloud_only) + "\n"
                      + "compare_links=" + std::to_string(walk.links) + "\n"
                      + "compare_complete=1\n";
        } catch (const foobar2000_io::exception_aborted&) {
            m_summary = "compare_complete=0\ncompare_failure=" + hex("aborted") + "\n";
        } catch (const std::exception& e) {
            m_summary = "compare_complete=0\ncompare_failure=" + hex(e.what()) + "\n";
        }
    }

    void on_done(HWND, bool) override {
        append_report(m_report_path, m_summary + "report_complete=1\n");
        standard_commands::main_exit();
    }

private:
    const std::wstring m_report_path;
    const std::wstring m_folder;
    const unsigned long long m_max_whole_samples;
    const size_t       m_limit;
    std::string        m_summary = "compare_complete=0\ncompare_failure=" + hex("no result") + "\n";
};

void start_compare(const std::wstring& report_path, const std::string& report, std::wstring folder) {
    while (!folder.empty() && (folder.back() == L'\\' || folder.back() == L'/')) folder.pop_back();
    const DWORD attributes = GetFileAttributesW(folder.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY)) {
        finish(report_path, report + "compare_complete=0\ncompare_failure=" + hex("folder not found") + "\n");
        return;
    }
    // Override in minutes of 44.1 kHz stereo, converted to the same sample count.
    unsigned long long max_samples = kCompareMaxWholeSamples;
    const std::wstring max_text = environment_value(L"FMK_SELFTEST_COMPARE_MAX_MINUTES");
    if (!max_text.empty()) max_samples = static_cast<unsigned long long>(_wtof(max_text.c_str()) * 60 * 44100 * 2);
    const std::wstring limit_text = environment_value(L"FMK_SELFTEST_COMPARE_LIMIT");
    const size_t limit = limit_text.empty() ? 0 : static_cast<size_t>(_wtoi64(limit_text.c_str()));

    // The settings part first; compare_run appends the rest.
    FILE* file = nullptr;
    if (_wfopen_s(&file, report_path.c_str(), L"wb") == 0 && file) {
        fwrite(report.data(), 1, report.size(), file);
        fclose(file);
    }
    threaded_process::g_run_modeless(
        fb2k::service_new<compare_run>(report_path, std::move(folder), max_samples, limit),
        threaded_process::flag_show_abort | threaded_process::flag_show_progress | threaded_process::flag_show_item,
        core_api::get_main_window(), "Comparing whole-track and chunked key detection\xE2\x80\xA6");
}

// Times detect_keys(), the code "Detect key" runs, on every playable file
// below a folder with a given number of workers (HANDOFF.md 3.16). Keys stay
// in this report: nothing is tagged, nothing goes into the database. Only
// the analysis is timed, not the walk and the opening of the files before it.
class time_run : public threaded_process_callback {
public:
    time_run(std::wstring report_path, std::wstring folder, unsigned workers)
        : m_report_path(std::move(report_path)), m_folder(std::move(folder)), m_workers(workers) {}

    void run(threaded_process_status& status, abort_callback& abort) override {
        try {
            // Which COM apartment foobar2000 gives its threaded_process
            // thread, where decoders ran before parallel analysis: the
            // workers should match it (HANDOFF.md 3.16).
            APTTYPE apartment = APTTYPE_CURRENT;
            APTTYPEQUALIFIER qualifier = APTTYPEQUALIFIER_NONE;
            const HRESULT apartment_hr = CoGetApartmentType(&apartment, &qualifier);
            append_report(m_report_path, "time_thread_apartment=" + std::to_string(static_cast<int>(apartment))
                + "|" + std::to_string(static_cast<int>(qualifier)) + "|" + std::to_string(static_cast<long>(apartment_hr)) + "\n");

            FileWalk walk;
            list_files(m_folder, walk);
            std::sort(walk.files.begin(), walk.files.end());
            std::vector<metadb_handle_ptr> tracks;
            std::vector<std::string>       names;
            std::string lines;
            size_t unopened = 0;
            for (const std::wstring& file : walk.files) {
                abort.check();
                pfc::string8 canonical;
                filesystem::g_get_canonical_path(utf8(file).c_str(), canonical);
                if (!input_entry::g_is_supported_path(canonical)) continue;
                const std::string relative = utf8(file.substr(m_folder.size() + 1));
                try {
                    // The first subsong as the input numbers it (cue sheets
                    // count from 1), as in the comparison mode.
                    service_ptr_t<input_info_reader> reader;
                    input_entry::g_open_for_info_read(reader, nullptr, canonical, abort);
                    if (reader->get_subsong_count() == 0) throw pfc::exception("no subsongs");
                    metadb_handle_ptr handle;
                    metadb::get()->handle_create(handle, make_playable_location(canonical, reader->get_subsong(0)));
                    tracks.push_back(handle);
                    names.push_back(relative);
                } catch (const foobar2000_io::exception_aborted&) {
                    throw;
                } catch (const std::exception& e) {
                    lines += "time_error=" + hex(relative) + "|" + hex(e.what()) + "\n";
                    ++unopened;
                }
            }
            // Default: what "Detect key" does with the default setting (all threads)
            // (settings may not be read from this thread).
            const unsigned workers = m_workers != 0 ? m_workers : default_workers(tracks, 0);
            const auto start = std::chrono::steady_clock::now();
            const std::vector<TrackKey> keys = detect_keys(tracks, workers, status, abort);
            const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
            size_t failed = 0;
            for (size_t i = 0; i < keys.size(); ++i) {
                if (keys[i].failed) ++failed;
                lines += "time_key=" + hex(names[i]) + "|" + (keys[i].failed ? std::string("-1") : std::to_string(keys[i].key))
                       + "|" + number(keys[i].seconds) + "\n";
            }
            m_summary = lines
                      + "time_workers=" + std::to_string(workers) + "\n"
                      + "time_cores=" + std::to_string(pfc::getOptimalWorkerThreadCount()) + "\n"
                      + "time_tracks=" + std::to_string(keys.size()) + "\n"
                      + "time_failed=" + std::to_string(failed) + "\n"
                      + "time_unopened=" + std::to_string(unopened) + "\n"
                      + "time_unreadable_folders=" + std::to_string(walk.unreadable.size()) + "\n"
                      + "time_seconds=" + number(seconds) + "\n"
                      + "time_complete=1\n";
        } catch (const foobar2000_io::exception_aborted&) {
            m_summary = "time_complete=0\ntime_failure=" + hex("aborted") + "\n";
        } catch (const std::exception& e) {
            m_summary = "time_complete=0\ntime_failure=" + hex(e.what()) + "\n";
        }
    }

    void on_done(HWND, bool) override {
        append_report(m_report_path, m_summary + "report_complete=1\n");
        standard_commands::main_exit();
    }

private:
    const std::wstring m_report_path;
    const std::wstring m_folder;
    const unsigned     m_workers;
    std::string        m_summary = "time_complete=0\ntime_failure=" + hex("no result") + "\n";
};

void start_time(const std::wstring& report_path, const std::string& report, std::wstring folder) {
    while (!folder.empty() && (folder.back() == L'\\' || folder.back() == L'/')) folder.pop_back();
    const DWORD attributes = GetFileAttributesW(folder.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY)) {
        finish(report_path, report + "time_complete=0\ntime_failure=" + hex("folder not found") + "\n");
        return;
    }
    const std::wstring workers_text = environment_value(L"FMK_SELFTEST_TIME_WORKERS");
    const unsigned workers = workers_text.empty() ? 0u : static_cast<unsigned>(_wtoi(workers_text.c_str()));
    FILE* file = nullptr;
    if (_wfopen_s(&file, report_path.c_str(), L"wb") == 0 && file) {
        fwrite(report.data(), 1, report.size(), file);
        fclose(file);
    }
    threaded_process::g_run_modeless(
        fb2k::service_new<time_run>(report_path, std::move(folder), workers),
        threaded_process::flag_show_abort | threaded_process::flag_show_progress_dual | threaded_process::flag_show_item,
        core_api::get_main_window(), "Timing key detection\xE2\x80\xA6");
}

void run_self_test(const std::wstring& report_path) {
    using namespace foo_musical_key;
    if (environment_value(L"FMK_SELFTEST_SET_SETTINGS") == L"1") {
        cfg_tag_name = kSeedTagName;
        cfg_notation = static_cast<t_int32>(kSeedNotation);
        cfg_skip_existing = static_cast<t_int32>(kSeedSkipExisting);
        cfg_auto_write = static_cast<t_int32>(kSeedAutoWrite);
        cfg_analysis_threads = static_cast<t_int32>(kSeedAnalysisThreads);
        cfg_custom_codes = core::serialize_custom_codes(seed_custom_codes()).c_str();
    }
    // Before the report, so that it shows auto_write=1; the detection thread
    // snapshots the setting when "Detect key" starts. Only for runs with
    // FMK_SELFTEST_DETECT_DIR (the detection and memory tests); a variable
    // left over in a shell would therefore reach fb2k-memory-test.ps1 too.
    const t_int32 auto_write_before = static_cast<t_int32>(cfg_auto_write.get());
    if (!environment_value(L"FMK_SELFTEST_DETECT_DIR").empty()
        && environment_value(L"FMK_SELFTEST_DETECT_AUTO_WRITE") == L"1")
        cfg_auto_write = 1;

    std::string report;
    report += "fb2k_version=" + std::string(core_version_info::g_get_version_string()) + "\n";
    report += std::string("arch=") + (sizeof(void*) == 8 ? "x64" : "x86") + "\n";
    report += "tag_name_hex=" + hex(cfg_tag_name.get().get_ptr()) + "\n";
    report += "notation=" + std::to_string(cfg_notation.get()) + "\n";
    report += "skip_existing=" + std::to_string(cfg_skip_existing.get()) + "\n";
    report += "auto_write=" + std::to_string(cfg_auto_write.get()) + "\n";
    report += "analysis_threads=" + std::to_string(cfg_analysis_threads.get()) + "\n";
    report += "custom_codes_hex=" + hex(cfg_custom_codes.get().get_ptr()) + "\n";

    const std::wstring time_dir = environment_value(L"FMK_SELFTEST_TIME_DIR");
    if (!time_dir.empty()) {
        start_time(report_path, report, time_dir);
        return;
    }

    const std::wstring compare_dir = environment_value(L"FMK_SELFTEST_COMPARE_DIR");
    if (!compare_dir.empty()) {
        start_compare(report_path, report, compare_dir);
        return;
    }

    const std::wstring detect_dir = environment_value(L"FMK_SELFTEST_DETECT_DIR");
    if (!detect_dir.empty()) {
        start_detect_check(report_path, std::move(report), detect_dir, auto_write_before);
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
