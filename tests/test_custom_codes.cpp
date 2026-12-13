// Stored form of the custom key codes and how keys resolve to text.
#include <doctest/doctest.h>
#include <algorithm>
#include <string>
#include "core/custom_codes.h"

using namespace foo_musical_key::core;

namespace {

// "c0\tc1\t...\tc<n-1>"
std::string numbered_fields(int count) {
    std::string out;
    for (int i = 0; i < count; ++i) {
        if (i > 0) out += '\t';
        out += "c" + std::to_string(i);
    }
    return out;
}

CustomCodes all_empty() { return CustomCodes{}; }

} // namespace

TEST_CASE("parse: an empty setting gives 25 empty codes") {
    CHECK(parse_custom_codes("") == all_empty());
}

TEST_CASE("parse: 25 tab-separated codes fill every slot in order") {
    const CustomCodes codes = parse_custom_codes(numbered_fields(25));
    for (int i = 0; i < kCustomCodeSlots; ++i) {
        CAPTURE(i);
        CHECK(codes[i] == "c" + std::to_string(i));
    }
}

TEST_CASE("parse: fewer entries leave the remaining slots empty") {
    const CustomCodes codes = parse_custom_codes(numbered_fields(3));
    CHECK(codes[0] == "c0");
    CHECK(codes[2] == "c2");
    for (int i = 3; i < kCustomCodeSlots; ++i) {
        CAPTURE(i);
        CHECK(codes[i].empty());
    }
}

TEST_CASE("parse: entries after the 25th are ignored") {
    const CustomCodes codes = parse_custom_codes(numbered_fields(30));
    CHECK(codes[kSilenceSlot] == "c24");
}

TEST_CASE("parse: empty fields between tabs stay empty") {
    const CustomCodes codes = parse_custom_codes("a\t\tc");
    CHECK(codes[0] == "a");
    CHECK(codes[1].empty());
    CHECK(codes[2] == "c");
}

TEST_CASE("serialize writes all 25 entries and parse reads them back, UTF-8 included") {
    CustomCodes codes;
    codes[0]  = "A dur";
    codes[1]  = "a moll";
    codes[7]  = "c\xC3\xA9";          // "cé" in UTF-8
    codes[kSilenceSlot] = "\xE2\x80\x94"; // em dash
    const std::string stored = serialize_custom_codes(codes);
    CHECK(std::count(stored.begin(), stored.end(), '\t') == kCustomCodeSlots - 1);
    CHECK(parse_custom_codes(stored) == codes);
}

TEST_CASE("serialize of empty codes reads back as empty codes") {
    CHECK(parse_custom_codes(serialize_custom_codes(all_empty())) == all_empty());
}

TEST_CASE("resolve: Custom uses the code stored for the key") {
    CustomCodes codes;
    codes[KeyFinder::C_MAJOR] = "Do";
    codes[KeyFinder::A_MINOR] = "la";
    CHECK(resolve_key_string(KeyFinder::C_MAJOR, KeyNotation::Custom, codes) == "Do");
    CHECK(resolve_key_string(KeyFinder::A_MINOR, KeyNotation::Custom, codes) == "la");
}

TEST_CASE("resolve: Custom falls back to Standard (flats) for an empty code") {
    const CustomCodes codes = all_empty();
    CHECK(resolve_key_string(KeyFinder::E_FLAT_MINOR, KeyNotation::Custom, codes) == "Ebm");
    CHECK(resolve_key_string(KeyFinder::C_MAJOR, KeyNotation::Custom, codes) == "C");
}

TEST_CASE("resolve: Custom silence uses the silence slot, or stays empty") {
    CustomCodes codes;
    CHECK(resolve_key_string(KeyFinder::SILENCE, KeyNotation::Custom, codes).empty());
    codes[kSilenceSlot] = "none";
    CHECK(resolve_key_string(KeyFinder::SILENCE, KeyNotation::Custom, codes) == "none");
}

TEST_CASE("resolve: preset notations ignore the custom codes") {
    CustomCodes codes;
    codes[KeyFinder::C_MAJOR] = "Do";
    codes[kSilenceSlot] = "none";
    CHECK(resolve_key_string(KeyFinder::C_MAJOR, KeyNotation::Camelot, codes) == "8B");
    CHECK(resolve_key_string(KeyFinder::C_MAJOR, KeyNotation::StandardSharps, codes) == "C");
    CHECK(resolve_key_string(KeyFinder::SILENCE, KeyNotation::OpenKey, codes).empty());
}
