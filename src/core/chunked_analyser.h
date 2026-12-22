#pragma once
// Key detection that analyses a track in fixed-length chunks as it is decoded,
// so memory stays flat instead of growing with the track (HANDOFF.md 3.5).
// Pure C++ plus libkeyfinder (no foobar2000 SDK), so the unit tests drive the
// same code as key_detector.cpp.
//
// libkeyfinder restarts its low-pass filter at every chunk, so the result is
// close to, not identical with, whole-track analysis (HANDOFF.md 3.14). The
// chunks are cut at fixed frame counts, independent of the decoder's block
// size, so a track always gives the same result.
#include <algorithm>
#include <utility>
#include <vector>
#include <keyfinder/audiodata.h>
#include <keyfinder/constants.h>
#include <keyfinder/keyfinder.h>
#include <keyfinder/workspace.h>
#include "pcm_collector.h"

namespace foo_musical_key::core {

// A chunk is a fixed number of frames, 10 s at 44.1 kHz: chroma within 0.1 %
// of whole-track analysis on the generated cadences (HANDOFF.md 3.14), at
// about 3.5 MB (mono, as double) instead of the whole track. A count of
// frames, not of seconds, so memory per track does not grow with the sample
// rate: 10 s chunks needed about 54 MB per worker at 384 kHz, and past 8
// workers hi-res detection got slower again from memory bandwidth
// (HANDOFF.md 3.16). Hi-res chunks are shorter in time instead (2.3 s at
// 192 kHz, 1.15 s at 384 kHz).
inline constexpr unsigned int kChunkFrames = 441000;

class ChunkedKeyAnalyser {
public:
    explicit ChunkedKeyAnalyser(unsigned int chunk_frames = kChunkFrames)
        : m_chunk_frames((std::max)(1u, chunk_frames)) {}  // 0 would never fill a chunk

    // KeyFinder::Workspace owns raw pointers and has no safe copy.
    ChunkedKeyAnalyser(const ChunkedKeyAnalyser&)            = delete;
    ChunkedKeyAnalyser& operator=(const ChunkedKeyAnalyser&) = delete;

    // Appends one block of interleaved samples (frames * channels values).
    // The block is mixed down to mono on arrival, with the same arithmetic as
    // libkeyfinder's own first step (AudioData::reduceToMono), so the result
    // is unchanged, a chunk takes half the memory for stereo, and a block
    // whose channel count differs from the first is still read within its
    // bounds. The first block's frame rate is used for the whole track, as
    // PcmCollector does.
    template <typename Sample>
    void add_interleaved(const Sample* data, unsigned int frames,
                         unsigned int channels, unsigned int frame_rate) {
        // A block without channels means a broken decoder: fail the track, as
        // PcmCollector did (libkeyfinder refuses 0 channels), rather than
        // report it as silence.
        if (channels == 0 && frames > 0)
            throw KeyFinder::Exception("Decoded block has no channels");
        if (!m_initialized) {
            m_frame_rate   = frame_rate;
            m_initialized  = true;
            start_chunk();
        }
        unsigned int done = 0;
        while (done < frames) {
            const unsigned int n = (std::min)(frames - done, m_chunk_frames - m_chunk_fill);
            const unsigned int old_count = m_chunk.getSampleCount();
            m_chunk.addToSampleCount(n);
            m_chunk.resetIterators();
            m_chunk.advanceWriteIterator(old_count);
            const Sample* src = data + static_cast<size_t>(done) * channels;
            for (unsigned int f = 0; f < n; ++f) {
                double sum = 0.0;
                for (unsigned int c = 0; c < channels; ++c)
                    sum += static_cast<double>(*src++) * kKeyFinderSampleScale;
                m_chunk.setSampleAtWriteIterator(sum / channels);
                m_chunk.advanceWriteIterator();
            }
            m_chunk_fill += n;
            done += n;
            if (m_chunk_fill == m_chunk_frames) feed_chunk();
        }
    }

    // True until the first block arrives (a track that decoded to nothing).
    bool empty() const { return !m_initialized; }

    // Analyses what is left and returns the key; SILENCE when no samples
    // arrived. Call once, after the last block. libkeyfinder errors propagate
    // as KeyFinder::Exception (a std::runtime_error).
    KeyFinder::key_t finish() {
        if (m_chunk_fill > 0) feed_chunk();
        if (!m_fed) return KeyFinder::SILENCE;
        m_kf.finalChromagram(m_ws);
        m_chroma = m_ws.chromagram->collapseToOneHop();
        return m_kf.keyOfChromagram(m_ws);
    }

    // The averaged chroma vector the key was classified from; empty before
    // finish() or when no samples arrived. For comparisons (HANDOFF.md 6.2).
    const std::vector<double>& chroma() const { return m_chroma; }

private:
    void start_chunk() {
        m_chunk = KeyFinder::AudioData();
        m_chunk.setChannels(1);
        m_chunk.setFrameRate(m_frame_rate);
        m_chunk_fill = 0;
    }

    void feed_chunk() {
        // progressiveChromagram() takes its argument by value; moving avoids a
        // second copy of the chunk.
        m_kf.progressiveChromagram(std::move(m_chunk), m_ws);
        m_fed = true;
        start_chunk();
    }

    KeyFinder::KeyFinder  m_kf;
    KeyFinder::Workspace  m_ws;
    KeyFinder::AudioData  m_chunk;
    std::vector<double>   m_chroma;
    unsigned int          m_chunk_frames;
    unsigned int          m_chunk_fill   = 0;
    unsigned int          m_frame_rate   = 0;
    bool                  m_initialized  = false;
    bool                  m_fed          = false;
};

} // namespace foo_musical_key::core
