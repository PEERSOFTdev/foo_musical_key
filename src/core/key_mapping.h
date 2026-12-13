#pragma once
// Small index mappings shared by the preferences page and the manual dialog.
// Pure C++ (no foobar2000 SDK) so the unit tests can link it.
#include <cstdint>

namespace foo_musical_key::core {

// Preferences grid slot <-> KeyFinder::key_t.
// The grid lists the 12 major keys first (slots 0-11 = key_t 0,2,...,22), then
// the 12 minor keys (slots 12-23 = key_t 1,3,...,23); slot 24 is silence and
// maps to the silence code slot 24.
inline constexpr int grid_slot_to_key_t(int slot) {
    if (slot < 12) return slot * 2;
    if (slot < 24) return (slot - 12) * 2 + 1;
    return 24;
}

// One-time migration of the stored notation index (v1.2.0).
// Old values: 0=Standard, 1=Camelot, 2=OpenKey.
// New values: 0=Standard(flats), 1=Standard(sharps), 2=Camelot, 3=OpenKey, 4=Custom.
inline constexpr std::int64_t migrate_notation_index(std::int64_t old_index) {
    if (old_index == 1) return 2;
    if (old_index == 2) return 3;
    return old_index;
}

// Tonic pitch class (C=0 ... B=11) of a KeyFinder::key_t 0..23.
// key_t runs A, Bb, B, C, ... in pairs (major, minor), and A is pitch class 9.
inline constexpr int key_tonic_pitch_class(int key_t) {
    return (key_t / 2 + 9) % 12;
}

inline constexpr bool key_is_minor(int key_t) {
    return (key_t % 2) == 1;
}

} // namespace foo_musical_key::core
