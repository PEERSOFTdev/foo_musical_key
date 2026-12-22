#pragma once
// Whole-track against chunked analysis of the same decoded audio, for the
// self-test's comparison mode (HANDOFF.md 6.2). Pure C++ plus libkeyfinder,
// so the unit tests drive it too.
#include <cmath>
#include <optional>
#include <vector>
#include <keyfinder/constants.h>
#include <keyfinder/keyfinder.h>
#include <keyfinder/toneprofiles.h>
#include <keyfinder/workspace.h>
#include "chunked_analyser.h"
#include "pcm_collector.h"

namespace foo_musical_key::core {

// libkeyfinder's key decision with its margin: the same cosine similarities
// KeyClassifier::classify() computes, so `best` is its key, plus how far the
// runner-up is behind. A small margin marks a near-tie, where a small change
// in the chroma vector may change the key.
struct KeyScore {
    KeyFinder::key_t best   = KeyFinder::SILENCE;
    double           margin = 0.0;   // best score minus second-best; 0 for silence
};

inline KeyScore score_key(const std::vector<double>& chroma) {
    if (chroma.size() != BANDS) return {};
    const KeyFinder::ToneProfile major(KeyFinder::toneProfileMajor());
    const KeyFinder::ToneProfile minor(KeyFinder::toneProfileMinor());
    double scores[24];
    for (int i = 0; i < 12; ++i) {
        scores[i * 2]     = major.cosineSimilarity(chroma, i);
        scores[i * 2 + 1] = minor.cosineSimilarity(chroma, i);
    }
    // As classify(): silence scores 0 and wins unless a key scores higher;
    // the first of equal scores wins.
    KeyScore result;
    double best = 0.0, second = 0.0;
    for (int i = 0; i < 24; ++i) {
        if (scores[i] > best) {
            second      = best;
            best        = scores[i];
            result.best = static_cast<KeyFinder::key_t>(i);
        } else if (scores[i] > second) {
            second = scores[i];
        }
    }
    result.margin = best - second;
    if (result.best == KeyFinder::SILENCE) result.margin = 0.0;
    return result;
}

// Euclidean distance between two chroma vectors relative to the length of
// `reference`; 0 when both are empty or the reference is all zeros.
inline double relative_chroma_distance(const std::vector<double>& reference,
                                       const std::vector<double>& other) {
    if (reference.size() != other.size()) return reference.empty() && other.empty() ? 0.0 : 1.0;
    double diff = 0.0, norm = 0.0;
    for (size_t i = 0; i < reference.size(); ++i) {
        diff += (reference[i] - other[i]) * (reference[i] - other[i]);
        norm += reference[i] * reference[i];
    }
    return norm > 0.0 ? std::sqrt(diff / norm) : 0.0;
}

// Why the whole-track side did not run, if it did not.
enum class WholeSkip { none, too_long, channels_changed };

struct ComparisonResult {
    WholeSkip whole_skipped = WholeSkip::none;
    KeyScore whole;
    KeyScore chunked;
    double   distance = 0.0;          // relative_chroma_distance(whole, chunked); 0 if skipped
    double   seconds  = 0.0;          // audio length analysed
};

// Feeds every block to both analysers. The whole-track side holds the track
// in memory as v1.2.1 did, which peaked at about 5.5 times its samples as
// double (2.3 GB for 10 minutes of 44.1 kHz stereo, HANDOFF.md 3.5). The cap
// therefore counts samples (frames x channels), not time, so a hi-res or
// multichannel track is capped as early as its memory needs; past it the
// whole side is dropped and only the chunked side finishes.
// The whole side is also dropped when the channel count changes mid-track:
// PcmCollector, like v1.2.1, reads every block with the first block's count,
// so it would misread the rest and report a difference that chunked analysis
// did not cause.
class KeyComparison {
public:
    explicit KeyComparison(unsigned long long max_whole_samples) : m_max_whole_samples(max_whole_samples) {}

    template <typename Sample>
    void add_interleaved(const Sample* data, unsigned int frames,
                         unsigned int channels, unsigned int frame_rate) {
        m_chunked.add_interleaved(data, frames, channels, frame_rate);
        // An empty block carries no samples, so its channel count must not
        // count as a change.
        if (frames == 0) return;
        if (m_frame_rate == 0) m_frame_rate = frame_rate;
        if (m_channels == 0) m_channels = channels;
        m_frames  += frames;
        m_samples += static_cast<unsigned long long>(frames) * channels;
        if (!m_whole) return;
        if (channels != m_channels) {
            m_whole.reset();
            m_skip = WholeSkip::channels_changed;
        } else if (m_samples > m_max_whole_samples) {
            m_whole.reset();
            m_skip = WholeSkip::too_long;
        } else {
            m_whole->add_interleaved(data, frames, channels, frame_rate);
        }
    }

    // Call once, after the last block.
    ComparisonResult finish() {
        ComparisonResult r;
        r.seconds = m_frame_rate ? static_cast<double>(m_frames) / m_frame_rate : 0.0;
        m_chunked.finish();
        r.chunked = score_key(m_chunked.chroma());
        if (!m_whole) {
            r.whole_skipped = m_skip;
            return r;
        }
        std::vector<double> whole_chroma;
        if (!m_whole->empty()) {
            // The same steps keyOfAudio() runs (test_streaming.cpp checks it),
            // with the chroma vector kept.
            KeyFinder::KeyFinder kf;
            KeyFinder::Workspace ws;
            kf.progressiveChromagram(m_whole->release_audio(), ws);
            kf.finalChromagram(ws);
            whole_chroma = ws.chromagram->collapseToOneHop();
        }
        m_whole.reset();
        r.whole    = score_key(whole_chroma);
        r.distance = relative_chroma_distance(whole_chroma, m_chunked.chroma());
        return r;
    }

private:
    ChunkedKeyAnalyser          m_chunked;
    std::optional<PcmCollector> m_whole = PcmCollector();
    unsigned long long          m_max_whole_samples;
    WholeSkip                   m_skip       = WholeSkip::none;
    unsigned int                m_frame_rate = 0;
    unsigned int                m_channels   = 0;
    unsigned long long          m_frames     = 0;
    unsigned long long          m_samples    = 0;
};

} // namespace foo_musical_key::core
