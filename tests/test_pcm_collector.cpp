// The PCM path from decoded blocks into libkeyfinder, end to end.
// These results are also the baseline for streaming analysis (HANDOFF.md 6.2).
#include <doctest/doctest.h>
#include <algorithm>
#include <vector>
#include "core/pcm_collector.h"
#include "core/key_mapping.h"
#include "synth.h"

using foo_musical_key::core::PcmCollector;
using foo_musical_key::core::kKeyFinderSampleScale;
using foo_musical_key::core::key_is_minor;
using foo_musical_key::core::key_tonic_pitch_class;

namespace {

constexpr unsigned int kRate = 44100;

// Feeds `samples` in blocks of `block_frames` frames, as foobar2000's decoder does.
template <typename Sample>
PcmCollector collect(const std::vector<Sample>& samples, unsigned int channels,
                     unsigned int block_frames) {
    PcmCollector c;
    const auto total_frames = static_cast<unsigned int>(samples.size() / channels);
    for (unsigned int f = 0; f < total_frames; f += block_frames) {
        const unsigned int n = std::min(block_frames, total_frames - f);
        c.add_interleaved(samples.data() + static_cast<size_t>(f) * channels, n, channels, kRate);
    }
    return c;
}

} // namespace

TEST_CASE("an empty collector gives silence") {
    PcmCollector c;
    CHECK(c.empty());
    CHECK(c.key() == KeyFinder::SILENCE);
}

TEST_CASE("blocks are appended in order, scaled to the 16-bit range, with the first block's format") {
    const std::vector<float> first  = { 0.5f, -0.5f, 0.25f, -0.25f };   // 2 stereo frames
    const std::vector<float> second = { 1.0f, -1.0f };                  // 1 stereo frame
    PcmCollector c;
    c.add_interleaved(first.data(), 2, 2, 48000);
    c.add_interleaved(second.data(), 1, 2, 48000);
    const KeyFinder::AudioData& a = c.audio();
    CHECK_FALSE(c.empty());
    CHECK(a.getChannels() == 2u);
    CHECK(a.getFrameRate() == 48000u);
    REQUIRE(a.getSampleCount() == 6u);
    const float expected[6] = { 0.5f, -0.5f, 0.25f, -0.25f, 1.0f, -1.0f };
    for (unsigned int i = 0; i < 6; ++i) {
        CAPTURE(i);
        CHECK(a.getSample(i) == doctest::Approx(expected[i] * kKeyFinderSampleScale));
    }
}

TEST_CASE("float and double samples are collected identically") {
    const std::vector<float>  f = { 0.1f, -0.2f, 0.3f };
    const std::vector<double> d = { 0.1f, -0.2f, 0.3f };  // same values, widened
    const PcmCollector cf = collect(f, 1, 2);
    const PcmCollector cd = collect(d, 1, 2);
    REQUIRE(cf.audio().getSampleCount() == cd.audio().getSampleCount());
    for (unsigned int i = 0; i < 3; ++i) CHECK(cf.audio().getSample(i) == cd.audio().getSample(i));
}

TEST_CASE("digital silence is detected as silence") {
    const std::vector<float> zeros(static_cast<size_t>(kRate) * 5, 0.0f);
    CHECK(collect(zeros, 1, 4096).key() == KeyFinder::SILENCE);
}

TEST_CASE("generated cadences are detected in their key") {
    struct Case { int tonic; bool minor; };
    // Major and minor keys spread over the circle of fifths, flats and sharps.
    const Case cases[] = {
        {0, false}, {7, false}, {3, false}, {11, false},   // C, G, Eb, B major
        {9, true},  {6, true},  {0, true},  {5, true},     // A, F#, C, F minor
    };
    for (const Case& k : cases) {
        CAPTURE(k.tonic);
        CAPTURE(k.minor);
        const KeyFinder::key_t key = collect(test_synth::cadence(k.tonic, k.minor, kRate, 1), 1, 4096).key();
        REQUIRE(key != KeyFinder::SILENCE);
        CHECK(key_tonic_pitch_class(key) == k.tonic);
        CHECK(key_is_minor(key) == k.minor);
    }
}

TEST_CASE("block size and channel count do not change the detected key") {
    const std::vector<float> mono   = test_synth::cadence(2, false, kRate, 1);   // D major
    const std::vector<float> stereo = test_synth::cadence(2, false, kRate, 2);
    const KeyFinder::key_t reference = collect(mono, 1, static_cast<unsigned int>(mono.size())).key();
    CHECK(reference == KeyFinder::D_MAJOR);
    CHECK(collect(mono, 1, 4096).key() == reference);
    CHECK(collect(mono, 1, 777).key() == reference);     // odd block size
    CHECK(collect(stereo, 2, 4096).key() == reference);
}
