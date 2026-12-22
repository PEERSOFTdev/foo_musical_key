// Chunked (streaming) analysis against whole-track analysis, HANDOFF.md 6.2.
// libkeyfinder restarts its low-pass filter at every chunk (HANDOFF.md 3.14), so
// the chroma vectors differ slightly; these tests measure how much and check
// that the detected key does not change.
#include <doctest/doctest.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>
#include <keyfinder/keyfinder.h>
#include <keyfinder/workspace.h>
#include "core/chunked_analyser.h"
#include "core/key_comparison.h"
#include "core/pcm_collector.h"
#include "synth.h"

using foo_musical_key::core::kKeyFinderSampleScale;
using foo_musical_key::core::relative_chroma_distance;

namespace {

constexpr unsigned int kRate = 44100;

struct Analysis {
    KeyFinder::key_t    key;
    std::vector<double> chroma;   // the averaged chroma vector the key is classified from
};

KeyFinder::AudioData to_audio(const float* data, unsigned int frames, unsigned int channels,
                              unsigned int rate = kRate) {
    KeyFinder::AudioData a;
    a.setChannels(channels);
    a.setFrameRate(rate);
    a.addToSampleCount(frames * channels);
    a.resetIterators();
    for (unsigned int i = 0; i < frames * channels; ++i) {
        a.setSampleAtWriteIterator(static_cast<double>(data[i]) * kKeyFinderSampleScale);
        a.advanceWriteIterator();
    }
    return a;
}

// Feeds `samples` to libkeyfinder's progressive API in chunks of `chunk_frames`;
// one chunk covering the whole track is exactly what keyOfAudio() does.
Analysis analyse(const std::vector<float>& samples, unsigned int channels, unsigned int chunk_frames,
                 unsigned int rate = kRate) {
    KeyFinder::KeyFinder kf;
    KeyFinder::Workspace ws;
    const auto total_frames = static_cast<unsigned int>(samples.size() / channels);
    for (unsigned int f = 0; f < total_frames; f += chunk_frames) {
        const unsigned int n = std::min(chunk_frames, total_frames - f);
        kf.progressiveChromagram(to_audio(samples.data() + static_cast<size_t>(f) * channels, n, channels, rate), ws);
    }
    kf.finalChromagram(ws);
    return { kf.keyOfChromagram(ws), ws.chromagram->collapseToOneHop() };
}


struct KeyCase { int tonic; bool minor; };
// The keys of the whole-track baseline in test_pcm_collector.cpp.
constexpr KeyCase kKeys[] = {
    {0, false}, {7, false}, {3, false}, {11, false},
    {9, true},  {6, true},  {0, true},  {5, true},
};

// 30 s per track: several chunks even at the largest chunk size.
std::vector<float> track(const KeyCase& k, unsigned int channels) {
    return test_synth::cadence(k.tonic, k.minor, kRate, channels, 1.5, 5);
}

} // namespace

TEST_CASE("the whole-track reference through the progressive API matches keyOfAudio") {
    const std::vector<float> s = track(kKeys[0], 1);
    const Analysis whole = analyse(s, 1, static_cast<unsigned int>(s.size()));
    KeyFinder::KeyFinder kf;
    CHECK(whole.key == kf.keyOfAudio(to_audio(s.data(), static_cast<unsigned int>(s.size()), 1)));
}

TEST_CASE("chunked analysis detects the same key as whole-track analysis") {
    // 4096 frames is a typical decoder block (many boundaries); it is not a
    // multiple of the downsampling factor (about 10 at 44.1 kHz), so the
    // remainder carried between chunks is exercised too. Stereo only: the
    // first thing libkeyfinder does is mix down to mono, and mono measured
    // identically (HANDOFF.md 3.14). Smaller chunks and mono made this test
    // take 22 s.
    const unsigned int chunk_sizes[] = { 4096, kRate, 10 * kRate };
    for (unsigned int channels : { 2u }) {
        for (unsigned int chunk : chunk_sizes) {
            double worst = 0.0;
            for (const KeyCase& k : kKeys) {
                CAPTURE(channels);
                CAPTURE(chunk);
                CAPTURE(k.tonic);
                CAPTURE(k.minor);
                const std::vector<float> s = track(k, channels);
                const Analysis whole   = analyse(s, channels, static_cast<unsigned int>(s.size() / channels));
                const Analysis chunked = analyse(s, channels, chunk);
                CHECK(chunked.key == whole.key);
                REQUIRE(chunked.chroma.size() == whole.chroma.size());
                const double distance = relative_chroma_distance(whole.chroma, chunked.chroma);
                // Measured 2026-12-22: 0.0049 at 1 s chunks, 0.00074 at 10 s,
                // falling with chunk size as boundaries get fewer. The bound
                // catches a change in libkeyfinder or in how chunks are fed.
                if (chunk >= kRate) CHECK(distance < 0.01);
                worst = std::max(worst, distance);
            }
            // Reported so the measured difference is on record (HANDOFF.md 6.2).
            std::printf("streaming: %u channel(s), chunk %u frames: worst chroma distance %.3g\n",
                        channels, chunk, worst);
        }
    }
}

// --- core::ChunkedKeyAnalyser, the analyser key_detector.cpp uses ----------

namespace {

using foo_musical_key::core::ChunkedKeyAnalyser;

// Feeds `samples` in decoder-sized blocks of `block_frames` and finishes.
KeyFinder::key_t run_analyser(ChunkedKeyAnalyser& a, const std::vector<float>& samples,
                              unsigned int channels, unsigned int block_frames) {
    const auto total_frames = static_cast<unsigned int>(samples.size() / channels);
    for (unsigned int f = 0; f < total_frames; f += block_frames) {
        const unsigned int n = std::min(block_frames, total_frames - f);
        a.add_interleaved(samples.data() + static_cast<size_t>(f) * channels, n, channels, kRate);
    }
    return a.finish();
}

} // namespace

TEST_CASE("the chunked analyser gives silence when nothing or only silence arrives") {
    ChunkedKeyAnalyser nothing;
    CHECK(nothing.empty());
    CHECK(nothing.finish() == KeyFinder::SILENCE);
    CHECK(nothing.chroma().empty());

    ChunkedKeyAnalyser zeros;
    const std::vector<float> s(static_cast<size_t>(kRate) * 5 * 2, 0.0f);
    CHECK(run_analyser(zeros, s, 2, 4096) == KeyFinder::SILENCE);
    CHECK_FALSE(zeros.empty());
}

TEST_CASE("the chunked analyser cuts 441000-frame chunks whatever the decoder's block size") {
    // 30 s of stereo at 44.1 kHz: three full chunks of 10 s. The analyser must
    // equal feeding libkeyfinder such chunks directly, bit for bit, for any block size,
    // including blocks that straddle a chunk boundary.
    const std::vector<float> s = track(kKeys[4], 2);   // A minor
    const Analysis reference = analyse(s, 2, 10 * kRate);
    for (unsigned int block : { 777u, 4096u, 10 * kRate, 25 * kRate }) {
        CAPTURE(block);
        ChunkedKeyAnalyser a;
        CHECK(run_analyser(a, s, 2, block) == reference.key);
        CHECK(a.chroma() == reference.chroma);
    }
    CHECK(reference.key == KeyFinder::A_MINOR);
}

TEST_CASE("the chunked analyser cuts chunks by frames, so hi-res needs no more memory per chunk") {
    // 192 kHz, 24 s mono: chunks of kChunkFrames (2.3 s here, not 10 s), bit
    // for bit as feeding libkeyfinder 441000-frame chunks directly, and the
    // key of whole-track analysis at that rate (HANDOFF.md 3.16).
    constexpr unsigned int kHiRes = 192000;
    const std::vector<float> s = test_synth::cadence(9, true, kHiRes, 1, 1.5, 4);   // A minor
    const Analysis reference = analyse(s, 1, foo_musical_key::core::kChunkFrames, kHiRes);
    const Analysis whole = analyse(s, 1, static_cast<unsigned int>(s.size()), kHiRes);
    ChunkedKeyAnalyser a;
    for (size_t f = 0; f < s.size(); f += 4096)
        a.add_interleaved(s.data() + f, static_cast<unsigned int>((std::min)(size_t{4096}, s.size() - f)), 1, kHiRes);
    CHECK(a.finish() == reference.key);
    CHECK(a.chroma() == reference.chroma);
    CHECK(reference.key == whole.key);
    CHECK(reference.key == KeyFinder::A_MINOR);
    const double distance = relative_chroma_distance(whole.chroma, reference.chroma);
    std::printf("streaming: 192 kHz, chunk %u frames: chroma distance %.3g\n",
                foo_musical_key::core::kChunkFrames, distance);
    CHECK(distance < 0.01);
}

TEST_CASE("the chunked analyser handles a track shorter than one chunk and a partial last chunk") {
    // 12 s: one full chunk plus 2 s; and 6 s: one partial chunk, which is
    // exactly whole-track analysis.
    const std::vector<float> twelve = test_synth::cadence(7, false, kRate, 2);       // G major, 12 s
    ChunkedKeyAnalyser a;
    CHECK(run_analyser(a, twelve, 2, 4096) == KeyFinder::G_MAJOR);

    const std::vector<float> six = test_synth::cadence(7, false, kRate, 2, 1.5, 1);  // 6 s
    ChunkedKeyAnalyser b;
    const KeyFinder::key_t key = run_analyser(b, six, 2, 4096);
    const Analysis whole = analyse(six, 2, static_cast<unsigned int>(six.size() / 2));
    CHECK(key == whole.key);
    CHECK(b.chroma() == whole.chroma);
}

TEST_CASE("the chunked analyser fails a track with no channels or no frame rate") {
    // The batch worker counts an exception as a failed track; silence would
    // be written to the tag instead (HANDOFF.md 3.5).
    const std::vector<float> s(4096 * 2, 0.0f);
    ChunkedKeyAnalyser no_channels;
    CHECK_THROWS_AS(no_channels.add_interleaved(s.data(), 4096, 0, kRate), KeyFinder::Exception);
    ChunkedKeyAnalyser no_rate;
    CHECK_THROWS_AS(no_rate.add_interleaved(s.data(), 4096, 2, 0), KeyFinder::Exception);
}

TEST_CASE("the chunked analyser reads a block with another channel count within its bounds") {
    // Starts stereo, continues mono. Both channels carry the same signal, so
    // the mono mix of a stereo frame equals the mono sample exactly and the
    // result must equal an all-stereo run bit for bit. Indexing the mono
    // blocks by the first block's two channels would read past their end.
    const std::vector<float> stereo = track(kKeys[1], 2);   // G major, 30 s
    ChunkedKeyAnalyser all_stereo;
    const KeyFinder::key_t reference = run_analyser(all_stereo, stereo, 2, 4096);

    ChunkedKeyAnalyser mixed;
    const auto total_frames = static_cast<unsigned int>(stereo.size() / 2);
    mixed.add_interleaved(stereo.data(), 4096, 2, kRate);
    std::vector<float> mono;
    for (unsigned int f = 4096; f < total_frames; ++f) mono.push_back(stereo[static_cast<size_t>(f) * 2]);
    for (size_t f = 0; f < mono.size(); f += 4096) {
        const auto n = static_cast<unsigned int>((std::min)(size_t{4096}, mono.size() - f));
        mixed.add_interleaved(mono.data() + f, n, 1, kRate);
    }
    CHECK(mixed.finish() == reference);
    CHECK(mixed.chroma() == all_stereo.chroma());
    CHECK(reference == KeyFinder::G_MAJOR);
}

// --- core::score_key and core::KeyComparison, for the self-test's comparison

using foo_musical_key::core::KeyComparison;
using foo_musical_key::core::score_key;

TEST_CASE("score_key picks libkeyfinder's key and a positive margin") {
    for (const KeyCase& k : kKeys) {
        CAPTURE(k.tonic);
        CAPTURE(k.minor);
        const std::vector<float> s = test_synth::cadence(k.tonic, k.minor, kRate, 1);
        const Analysis whole = analyse(s, 1, static_cast<unsigned int>(s.size()));
        const foo_musical_key::core::KeyScore score = score_key(whole.chroma);
        CHECK(score.best == whole.key);
        CHECK(score.margin > 0.0);
    }
}

TEST_CASE("score_key gives silence with no margin for empty or all-zero chroma") {
    CHECK(score_key({}).best == KeyFinder::SILENCE);
    const foo_musical_key::core::KeyScore zeros = score_key(std::vector<double>(BANDS, 0.0));
    CHECK(zeros.best == KeyFinder::SILENCE);
    CHECK(zeros.margin == 0.0);
}

TEST_CASE("KeyComparison reports both analyses of one decode, and skips the whole side past its cap") {
    // 30 s stereo, fed in decoder-sized blocks: the whole side must equal
    // whole-track analysis and the chunked side the detector's analyser.
    const std::vector<float> s = track(kKeys[5], 2);   // F# minor
    const Analysis whole = analyse(s, 2, static_cast<unsigned int>(s.size() / 2));
    ChunkedKeyAnalyser detector;
    const KeyFinder::key_t detected = run_analyser(detector, s, 2, 4096);

    KeyComparison both(60ull * kRate * 2);   // samples: 60 s of stereo
    for (size_t f = 0; f < s.size() / 2; f += 4096) {
        const auto n = static_cast<unsigned int>((std::min)(size_t{4096}, s.size() / 2 - f));
        both.add_interleaved(s.data() + f * 2, n, 2, kRate);
    }
    const foo_musical_key::core::ComparisonResult r = both.finish();
    CHECK(r.whole_skipped == foo_musical_key::core::WholeSkip::none);
    CHECK(r.whole.best == whole.key);
    CHECK(r.chunked.best == detected);
    CHECK(r.distance == relative_chroma_distance(whole.chroma, detector.chroma()));
    CHECK(r.seconds == doctest::Approx(30.0));

    // Over the cap: only the chunked side, with the same key. The cap counts
    // samples, so 30 s of stereo (60 s worth of mono samples) exceeds a cap
    // of 40 s of mono, as a hi-res or multichannel track would.
    KeyComparison capped(40ull * kRate);
    for (size_t f = 0; f < s.size() / 2; f += 4096) {
        const auto n = static_cast<unsigned int>((std::min)(size_t{4096}, s.size() / 2 - f));
        capped.add_interleaved(s.data() + f * 2, n, 2, kRate);
    }
    const foo_musical_key::core::ComparisonResult c = capped.finish();
    CHECK(c.whole_skipped == foo_musical_key::core::WholeSkip::too_long);
    CHECK(c.chunked.best == detected);
    CHECK(c.distance == 0.0);
}

TEST_CASE("KeyComparison skips the whole side when the channel count changes mid-track") {
    // The first 10 s mono, the rest stereo. The whole side would misread the
    // stereo part with the mono count, so it must not run; the chunked side
    // reads each block with its own count and still finds the key.
    const std::vector<float> mono = track(kKeys[0], 1);
    const std::vector<float> stereo = track(kKeys[0], 2);
    const size_t split = 10 * kRate;
    KeyComparison c(60ull * kRate * 2);
    c.add_interleaved(mono.data(), static_cast<unsigned int>(split), 1, kRate);
    // An empty block with another count is not a change.
    c.add_interleaved(stereo.data(), 0, 6, kRate);
    c.add_interleaved(stereo.data() + split * 2,
                      static_cast<unsigned int>(stereo.size() / 2 - split), 2, kRate);
    const foo_musical_key::core::ComparisonResult r = c.finish();
    CHECK(r.whole_skipped == foo_musical_key::core::WholeSkip::channels_changed);
    // Both halves are the same cadence, so the key is that of the mono track.
    CHECK(r.chunked.best == analyse(mono, 1, static_cast<unsigned int>(mono.size())).key);
    CHECK(r.distance == 0.0);
}
