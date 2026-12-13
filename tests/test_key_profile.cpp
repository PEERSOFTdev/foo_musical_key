// Krumhansl-Schmuckler matching used by the manual (by-ear) dialog.
#include <doctest/doctest.h>
#include "core/key_profile.h"
#include "core/key_mapping.h"

using foo_musical_key::core::key_is_minor;
using foo_musical_key::core::key_tonic_pitch_class;

namespace {

// Note-press counts for a scale, tonic triad weighted higher, as a listener
// playing along with a song tends to do. Index 0 = the scale's tonic.
// Major:          1  .  2  .  3  4  .  5  .  6  .  7
constexpr float kMajorScale[12] = { 3, 0, 1, 0, 2, 1, 0, 2, 0, 1, 0, 1 };
// Harmonic minor: 1  .  2  b3 .  4  .  5  b6 .  .  7
constexpr float kMinorScale[12] = { 3, 0, 1, 2, 0, 1, 0, 2, 1, 0, 0, 1 };

// The histogram (index 0 = C) of `scale` played from `tonic`.
void transpose(const float scale[12], int tonic, float out[12]) {
    for (int i = 0; i < 12; ++i) out[(i + tonic) % 12] = scale[i];
}

} // namespace

TEST_CASE("an empty histogram gives silence") {
    const float empty[12] = {};
    CHECK(best_key_from_histogram(empty) == KeyFinder::SILENCE);
}

TEST_CASE("a C major scale gives C major") {
    float hist[12];
    transpose(kMajorScale, 0, hist);
    CHECK(best_key_from_histogram(hist) == KeyFinder::C_MAJOR);
}

TEST_CASE("an A harmonic minor scale gives A minor") {
    float hist[12];
    transpose(kMinorScale, 9, hist);
    CHECK(best_key_from_histogram(hist) == KeyFinder::A_MINOR);
}

// Covers the root-to-key_t arithmetic at the end of best_key_from_histogram()
// for all 24 keys, not just C and A.
TEST_CASE("the detected key follows the scale to every tonic, major and minor") {
    for (int tonic = 0; tonic < 12; ++tonic) {
        for (int minor = 0; minor < 2; ++minor) {
            CAPTURE(tonic);
            CAPTURE(minor);
            float hist[12];
            transpose(minor ? kMinorScale : kMajorScale, tonic, hist);
            const KeyFinder::key_t key = best_key_from_histogram(hist);
            REQUIRE(key != KeyFinder::SILENCE);
            CHECK(key_tonic_pitch_class(key) == tonic);
            CHECK(key_is_minor(key) == (minor == 1));
        }
    }
}
