#include "stdafx.h"
#include "preferences.h"
#include "core/custom_codes.h"
#include <cstdio>
#include <iterator>
#include <string>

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
    report += "report_complete=1\n";

    FILE* file = nullptr;
    if (_wfopen_s(&file, report_path.c_str(), L"wb") == 0 && file) {
        fwrite(report.data(), 1, report.size(), file);
        fclose(file);
    }
    // A normal exit, so foobar2000 saves the settings changed above.
    standard_commands::main_exit();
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
