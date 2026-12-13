#pragma once
// Custom key codes: storage format and key-to-text resolution.
// Pure C++ (no foobar2000 SDK) so the unit tests can link it.
#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include "key_notations.h"

namespace foo_musical_key::core {

// Slots 0..23 hold the codes for KeyFinder::key_t 0..23; slot 24 holds SILENCE.
inline constexpr int kCustomCodeSlots = 25;
inline constexpr int kSilenceSlot     = 24;
using CustomCodes = std::array<std::string, kCustomCodeSlots>;

// Splits the stored form (cfg_custom_codes): the codes joined by tabs.
// Missing trailing entries stay empty (callers fall back to Standard flats);
// anything after the 25th entry is ignored. Same result as the pfc-based parser
// it replaces, so settings saved by earlier versions read back unchanged.
inline CustomCodes parse_custom_codes(std::string_view raw) {
    CustomCodes out;
    std::size_t pos = 0;
    for (int idx = 0; idx < kCustomCodeSlots; ++idx) {
        const std::size_t tab = raw.find('\t', pos);
        if (tab == std::string_view::npos) {
            out[idx] = std::string(raw.substr(pos));
            break;
        }
        out[idx] = std::string(raw.substr(pos, tab - pos));
        pos = tab + 1;
    }
    return out;
}

// Inverse of parse_custom_codes(): always writes all 25 entries.
inline std::string serialize_custom_codes(const CustomCodes& codes) {
    std::string out;
    for (int i = 0; i < kCustomCodeSlots; ++i) {
        if (i > 0) out += '\t';
        out += codes[i];
    }
    return out;
}

// The text written to the tag for `key`. Preset notations use the built-in
// tables; Custom uses `codes`, falling back as key_to_string() describes.
// Returns a copy so callers never hold a pointer into a temporary.
inline std::string resolve_key_string(KeyFinder::key_t key, KeyNotation notation,
                                      const CustomCodes& codes) {
    if (notation != KeyNotation::Custom)
        return key_to_string(key, notation);
    const char* ptrs[kCustomCodeSlots];
    for (int i = 0; i < kCustomCodeSlots; ++i) ptrs[i] = codes[i].c_str();
    return key_to_string(key, notation, ptrs);
}

} // namespace foo_musical_key::core
