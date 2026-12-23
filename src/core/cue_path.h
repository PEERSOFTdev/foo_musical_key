#pragma once
// Tracks of an external CUE sheet have the sheet as their path. foobar2000
// does not write their tags: the sheet stays as it was and the key that was
// in the database is lost with the attempt (HANDOFF.md 3.19). Such tracks
// are therefore never handed to a tag write. Tracks of a cue sheet embedded
// in an audio file have the audio file's path and are not matched.

#include <string_view>

namespace foo_musical_key::core {

inline bool is_external_cue_path(std::string_view path) {
    constexpr std::string_view kExtension = ".cue";
    if (path.size() < kExtension.size()) return false;
    const std::string_view tail = path.substr(path.size() - kExtension.size());
    for (size_t i = 0; i < kExtension.size(); ++i) {
        const char c = tail[i] >= 'A' && tail[i] <= 'Z' ? static_cast<char>(tail[i] - 'A' + 'a') : tail[i];
        if (c != kExtension[i]) return false;
    }
    return true;
}

} // namespace foo_musical_key::core
