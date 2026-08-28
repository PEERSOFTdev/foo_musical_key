#pragma once
#include <keyfinder/constants.h>

// Key notation styles
enum class KeyNotation {
    StandardFlats  = 0,  // C, Am, Db, etc.  (default, flats for enharmonics)
    StandardSharps = 1,  // C, Am, C#, etc.  (sharps for enharmonics)
    Camelot        = 2,  // 8B, 5A, etc.
    OpenKey        = 3,  // 1d, 6m, etc.
    Custom         = 4   // user-defined strings from cfg_custom_codes
};

// String names for the notation enum (used in preferences combo box)
static const char* const kNotationNames[] = {
    "Standard (flats)",
    "Standard (sharps)",
    "Camelot",
    "Open Key",
    "Custom"
};
static constexpr int kNotationCount = 5;

// Maps KeyFinder::key_t (0-23) to notation strings.
// Index order: A_MAJOR=0, A_MINOR=1, Bb_MAJOR=2, Bb_MINOR=3, B_MAJOR=4, B_MINOR=5,
//              C_MAJOR=6, C_MINOR=7, Db_MAJOR=8, Db_MINOR=9, D_MAJOR=10, D_MINOR=11,
//              Eb_MAJOR=12, Eb_MINOR=13, E_MAJOR=14, E_MINOR=15, F_MAJOR=16, F_MINOR=17,
//              Gb_MAJOR=18, Gb_MINOR=19, G_MAJOR=20, G_MINOR=21, Ab_MAJOR=22, Ab_MINOR=23

// Standard notation using flats for enharmonic equivalents (Bb, Db, Eb, Gb, Ab).
static const char* const kKeyNamesStandardFlats[24] = {
    "A",  "Am",
    "Bb", "Bbm",
    "B",  "Bm",
    "C",  "Cm",
    "Db", "Dbm",
    "D",  "Dm",
    "Eb", "Ebm",
    "E",  "Em",
    "F",  "Fm",
    "Gb", "Gbm",
    "G",  "Gm",
    "Ab", "Abm"
};

// Standard notation using sharps for enharmonic equivalents (A#, C#, D#, F#, G#).
// Some tools (e.g. Essentia) report sharps; this preset matches that convention.
static const char* const kKeyNamesStandardSharps[24] = {
    "A",  "Am",
    "A#", "A#m",
    "B",  "Bm",
    "C",  "Cm",
    "C#", "C#m",
    "D",  "Dm",
    "D#", "D#m",
    "E",  "Em",
    "F",  "Fm",
    "F#", "F#m",
    "G",  "Gm",
    "G#", "G#m"
};

static const char* const kKeyNamesCamelot[24] = {
    "11B", "8A",
    "6B",  "3A",
    "1B",  "10A",
    "8B",  "5A",
    "3B",  "12A",
    "10B", "7A",
    "5B",  "2A",
    "12B", "9A",
    "7B",  "4A",
    "2B",  "11A",
    "9B",  "6A",
    "4B",  "1A"
};

static const char* const kKeyNamesOpenKey[24] = {
    "4d",  "1m",
    "11d", "8m",
    "6d",  "3m",
    "1d",  "10m",
    "8d",  "5m",
    "3d",  "12m",
    "10d", "7m",
    "5d",  "2m",
    "12d", "9m",
    "7d",  "4m",
    "2d",  "11m",
    "9d",  "6m"
};

// Returns the string representation of the given key using a preset notation.
// Returns empty string for SILENCE or out-of-range keys.
// For KeyNotation::Custom, use the overload that takes a custom_codes array.
inline const char* key_to_string(KeyFinder::key_t key, KeyNotation notation) {
    const int idx = static_cast<int>(key);
    if (idx < 0 || idx >= 24)
        return "";
    switch (notation) {
        case KeyNotation::StandardSharps: return kKeyNamesStandardSharps[idx];
        case KeyNotation::Camelot:        return kKeyNamesCamelot[idx];
        case KeyNotation::OpenKey:        return kKeyNamesOpenKey[idx];
        default:                          return kKeyNamesStandardFlats[idx];
    }
}

// Overload for Custom notation: custom_codes[0..23] map key_t 0..23;
// custom_codes[24] maps SILENCE.  Falls back to StandardFlats for empty entries.
inline const char* key_to_string(KeyFinder::key_t key, KeyNotation notation,
                                  const char* const custom_codes[25]) {
    if (notation != KeyNotation::Custom || custom_codes == nullptr)
        return key_to_string(key, notation);
    const int idx = static_cast<int>(key);
    if (idx < 0 || idx >= 24)
        return (custom_codes[24] && custom_codes[24][0]) ? custom_codes[24] : "";
    return (custom_codes[idx] && custom_codes[idx][0])
        ? custom_codes[idx]
        : kKeyNamesStandardFlats[idx];
}
