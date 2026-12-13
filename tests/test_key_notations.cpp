// Notation tables, checked against music theory rather than against a copy of
// the tables: a typo copied into both the table and the test would pass.
#include <doctest/doctest.h>
#include <set>
#include <string>
#include "core/key_notations.h"
#include "core/key_mapping.h"

using foo_musical_key::core::key_is_minor;
using foo_musical_key::core::key_tonic_pitch_class;

namespace {

constexpr KeyNotation kPresets[] = {
    KeyNotation::StandardFlats, KeyNotation::StandardSharps,
    KeyNotation::Camelot, KeyNotation::OpenKey,
};

KeyFinder::key_t key_at(int index) { return static_cast<KeyFinder::key_t>(index); }

std::string text(int key_index, KeyNotation notation) {
    return key_to_string(key_at(key_index), notation);
}

// Steps clockwise round the circle of fifths from C (C=0, G=1, ..., F=11).
int fifths_from_c(int pitch_class) { return (pitch_class * 7) % 12; }

// A minor key shares its wheel number with its relative major, 3 semitones up.
int wheel_major_pitch_class(int key_index) {
    const int tonic = key_tonic_pitch_class(key_index);
    return key_is_minor(key_index) ? (tonic + 3) % 12 : tonic;
}

// Camelot puts C major at 8 and counts up by fifths, wrapping 12 -> 1.
std::string expected_camelot(int key_index) {
    const int number = (fifths_from_c(wheel_major_pitch_class(key_index)) + 7) % 12 + 1;
    return std::to_string(number) + (key_is_minor(key_index) ? "A" : "B");
}

// Open Key puts C major at 1 and counts up by fifths.
std::string expected_open_key(int key_index) {
    const int number = fifths_from_c(wheel_major_pitch_class(key_index)) + 1;
    return std::to_string(number) + (key_is_minor(key_index) ? "m" : "d");
}

std::string expected_standard(int key_index, bool sharps) {
    static const char* const kFlats[12]  = { "C","Db","D","Eb","E","F","Gb","G","Ab","A","Bb","B" };
    static const char* const kSharps[12] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
    const int tonic = key_tonic_pitch_class(key_index);
    return std::string(sharps ? kSharps[tonic] : kFlats[tonic]) + (key_is_minor(key_index) ? "m" : "");
}

} // namespace

TEST_CASE("Standard (flats) names every key by its tonic and mode") {
    for (int k = 0; k < 24; ++k) {
        CAPTURE(k);
        CHECK(text(k, KeyNotation::StandardFlats) == expected_standard(k, false));
    }
}

TEST_CASE("Standard (sharps) names every key by its tonic and mode") {
    for (int k = 0; k < 24; ++k) {
        CAPTURE(k);
        CHECK(text(k, KeyNotation::StandardSharps) == expected_standard(k, true));
    }
}

TEST_CASE("Camelot codes follow the circle of fifths for every key") {
    for (int k = 0; k < 24; ++k) {
        CAPTURE(k);
        CHECK(text(k, KeyNotation::Camelot) == expected_camelot(k));
    }
}

TEST_CASE("Open Key codes follow the circle of fifths for every key") {
    for (int k = 0; k < 24; ++k) {
        CAPTURE(k);
        CHECK(text(k, KeyNotation::OpenKey) == expected_open_key(k));
    }
}

// Guards the rule above: fixed points read off the published wheels.
TEST_CASE("Camelot and Open Key anchors match the published wheels") {
    CHECK(text(KeyFinder::C_MAJOR,  KeyNotation::Camelot) == "8B");
    CHECK(text(KeyFinder::A_MINOR,  KeyNotation::Camelot) == "8A");
    CHECK(text(KeyFinder::B_MAJOR,  KeyNotation::Camelot) == "1B");
    CHECK(text(KeyFinder::A_FLAT_MINOR, KeyNotation::Camelot) == "1A");
    CHECK(text(KeyFinder::E_MAJOR,  KeyNotation::Camelot) == "12B");
    CHECK(text(KeyFinder::C_MAJOR,  KeyNotation::OpenKey) == "1d");
    CHECK(text(KeyFinder::A_MINOR,  KeyNotation::OpenKey) == "1m");
    CHECK(text(KeyFinder::G_MAJOR,  KeyNotation::OpenKey) == "2d");
    CHECK(text(KeyFinder::F_MAJOR,  KeyNotation::OpenKey) == "12d");
    CHECK(text(KeyFinder::C_MAJOR,  KeyNotation::StandardFlats) == "C");
}

TEST_CASE("every preset notation gives 24 distinct codes") {
    for (KeyNotation notation : kPresets) {
        CAPTURE(static_cast<int>(notation));
        std::set<std::string> seen;
        for (int k = 0; k < 24; ++k) seen.insert(text(k, notation));
        CHECK(seen.size() == 24u);
        CHECK(seen.count("") == 0u);
    }
}

TEST_CASE("silence and out-of-range keys give empty text in every preset") {
    for (KeyNotation notation : kPresets) {
        CAPTURE(static_cast<int>(notation));
        CHECK(text(KeyFinder::SILENCE, notation).empty());
        CHECK(text(25, notation).empty());
        CHECK(text(31, notation).empty());
    }
}

TEST_CASE("the notation names list one entry per notation, in enum order") {
    REQUIRE(kNotationCount == static_cast<int>(KeyNotation::Custom) + 1);
    CHECK(std::string(kNotationNames[static_cast<int>(KeyNotation::StandardFlats)])  == "Standard (flats)");
    CHECK(std::string(kNotationNames[static_cast<int>(KeyNotation::StandardSharps)]) == "Standard (sharps)");
    CHECK(std::string(kNotationNames[static_cast<int>(KeyNotation::Camelot)])        == "Camelot");
    CHECK(std::string(kNotationNames[static_cast<int>(KeyNotation::OpenKey)])        == "Open Key");
    CHECK(std::string(kNotationNames[static_cast<int>(KeyNotation::Custom)])         == "Custom");
}
