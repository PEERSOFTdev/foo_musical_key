// Index mappings: preferences grid, notation migration, key_t to tonic.
#include <doctest/doctest.h>
#include <set>
#include "core/key_mapping.h"
#include "core/custom_codes.h"
#include <keyfinder/constants.h>

using namespace foo_musical_key::core;

TEST_CASE("key_t runs A, Bb, B, C ... in major/minor pairs") {
    CHECK(key_tonic_pitch_class(KeyFinder::A_MAJOR) == 9);
    CHECK_FALSE(key_is_minor(KeyFinder::A_MAJOR));
    CHECK(key_tonic_pitch_class(KeyFinder::A_MINOR) == 9);
    CHECK(key_is_minor(KeyFinder::A_MINOR));
    CHECK(key_tonic_pitch_class(KeyFinder::C_MAJOR) == 0);
    CHECK(key_tonic_pitch_class(KeyFinder::G_FLAT_MAJOR) == 6);
    CHECK(key_tonic_pitch_class(KeyFinder::A_FLAT_MINOR) == 8);
    CHECK(key_is_minor(KeyFinder::A_FLAT_MINOR));
}

TEST_CASE("grid slots 0-11 are the major keys from A up by semitones") {
    for (int slot = 0; slot < 12; ++slot) {
        CAPTURE(slot);
        const int key = grid_slot_to_key_t(slot);
        CHECK_FALSE(key_is_minor(key));
        CHECK(key_tonic_pitch_class(key) == (9 + slot) % 12);
    }
}

TEST_CASE("grid slots 12-23 are the minor keys from A up by semitones") {
    for (int slot = 12; slot < 24; ++slot) {
        CAPTURE(slot);
        const int key = grid_slot_to_key_t(slot);
        CHECK(key_is_minor(key));
        CHECK(key_tonic_pitch_class(key) == (9 + slot - 12) % 12);
    }
}

TEST_CASE("the 25 grid slots cover every custom code slot exactly once") {
    std::set<int> seen;
    for (int slot = 0; slot < kCustomCodeSlots; ++slot) seen.insert(grid_slot_to_key_t(slot));
    CHECK(seen.size() == static_cast<size_t>(kCustomCodeSlots));
    CHECK(*seen.begin() == 0);
    CHECK(*seen.rbegin() == kSilenceSlot);
    CHECK(grid_slot_to_key_t(24) == kSilenceSlot);
}

TEST_CASE("notation migration moves old Camelot and Open Key to their new indexes") {
    // Old: 0=Standard, 1=Camelot, 2=OpenKey.
    CHECK(migrate_notation_index(0) == static_cast<int>(KeyNotation::StandardFlats));
    CHECK(migrate_notation_index(1) == static_cast<int>(KeyNotation::Camelot));
    CHECK(migrate_notation_index(2) == static_cast<int>(KeyNotation::OpenKey));
}
