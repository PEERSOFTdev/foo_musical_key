#pragma once
// Collects decoded PCM into a KeyFinder::AudioData for whole-track analysis,
// the detector's path up to v1.2.1. Kept as the reference that chunked
// analysis (chunked_analyser.h) is compared against (key_comparison.h).
// Pure C++ plus libkeyfinder (no foobar2000 SDK), so the unit tests can feed
// it generated audio.
#include <utility>
#include <keyfinder/audiodata.h>
#include <keyfinder/constants.h>
#include <keyfinder/keyfinder.h>

namespace foo_musical_key::core {

// foobar2000 delivers samples as floats in [-1, 1]; they are scaled to the
// 16-bit integer range exactly as the original decoder path did, so detected
// keys do not change.
inline constexpr double kKeyFinderSampleScale = 32768.0;

class PcmCollector {
public:
    // Appends one block of interleaved samples (frames * channels values).
    // The first block fixes the channel count and frame rate; later blocks are
    // assumed to match, as foobar2000 decodes a track at one format.
    template <typename Sample>
    void add_interleaved(const Sample* data, unsigned int frames,
                         unsigned int channels, unsigned int frame_rate) {
        if (!m_initialized) {
            m_audio.setChannels(channels);
            m_audio.setFrameRate(frame_rate);
            m_initialized = true;
        }
        const unsigned int new_samples = frames * channels;
        const unsigned int old_count   = m_audio.getSampleCount();
        m_audio.addToSampleCount(new_samples);
        m_audio.resetIterators();
        m_audio.advanceWriteIterator(old_count);
        for (unsigned int i = 0; i < new_samples; ++i) {
            m_audio.setSampleAtWriteIterator(static_cast<double>(data[i]) * kKeyFinderSampleScale);
            m_audio.advanceWriteIterator();
        }
    }

    // True until the first block arrives (a track that decoded to nothing).
    bool empty() const { return !m_initialized; }

    const KeyFinder::AudioData& audio() const { return m_audio; }

    // Hands the collected audio over (the collector is empty-handed after),
    // so libkeyfinder can take it without a second copy.
    KeyFinder::AudioData release_audio() { return std::move(m_audio); }

    // Whole-track key; SILENCE when nothing was collected. libkeyfinder errors
    // propagate as KeyFinder::Exception (a std::runtime_error).
    KeyFinder::key_t key() const {
        if (empty()) return KeyFinder::SILENCE;
        KeyFinder::KeyFinder kf;
        return kf.keyOfAudio(m_audio);
    }

private:
    KeyFinder::AudioData m_audio;
    bool                 m_initialized = false;
};

} // namespace foo_musical_key::core
