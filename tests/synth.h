#pragma once
// Generated test audio: cadence progressions with a clear, known key, so the
// libkeyfinder tests need no recorded (copyrighted) music.
#include <cmath>
#include <vector>

namespace test_synth {

inline double midi_to_hz(int note) { return 440.0 * std::pow(2.0, (note - 69) / 12.0); }

// Renders I-IV-V-I in the major key on `tonic` (pitch class, C=0), or
// i-iv-V-i in the minor key (harmonic minor: the dominant is major, which
// gives the leading tone that marks the key as minor rather than its relative
// major). Each chord is a close triad around middle C plus the chord root one
// octave lower, every note with 6 harmonics at 1/n amplitude (a soft
// sawtooth), so libkeyfinder sees a realistic spread over its octaves.
// Returns interleaved samples in [-1, 1], identical in every channel.
inline std::vector<float> cadence(int tonic, bool minor, unsigned int frame_rate,
                                  unsigned int channels, double seconds_per_chord = 1.5,
                                  int repeats = 2) {
    struct Chord { int root; bool minor_triad; };
    const Chord major_chords[4] = { {0, false}, {5, false}, {7, false}, {0, false} };
    const Chord minor_chords[4] = { {0, true},  {5, true},  {7, false}, {0, true}  };
    const Chord* chords = minor ? minor_chords : major_chords;

    const auto chord_frames = static_cast<unsigned int>(seconds_per_chord * frame_rate);
    const unsigned int fade_frames = frame_rate / 100; // 10 ms, against clicks
    const double two_pi = 6.283185307179586;

    std::vector<float> out;
    out.reserve(static_cast<size_t>(chord_frames) * 4 * repeats * channels);
    for (int r = 0; r < repeats; ++r) {
        for (int c = 0; c < 4; ++c) {
            const int root_pc = (tonic + chords[c].root) % 12;
            const int third   = chords[c].minor_triad ? 3 : 4;
            const int notes[4] = { 48 + root_pc,             // bass root, octave 3
                                   60 + root_pc,             // triad from octave 4
                                   60 + root_pc + third,
                                   60 + root_pc + 7 };
            for (unsigned int f = 0; f < chord_frames; ++f) {
                const double t = static_cast<double>(f) / frame_rate;
                double v = 0.0;
                for (int note : notes) {
                    const double hz = midi_to_hz(note);
                    for (int h = 1; h <= 6; ++h)
                        v += std::sin(two_pi * hz * h * t) / h;
                }
                double env = 1.0;
                if (f < fade_frames) env = static_cast<double>(f) / fade_frames;
                else if (f >= chord_frames - fade_frames) env = static_cast<double>(chord_frames - f) / fade_frames;
                // 4 notes x sum(1/n, n=1..6) ~ 9.8 peak; 0.08 keeps it below 1.
                const auto sample = static_cast<float>(v * env * 0.08);
                for (unsigned int ch = 0; ch < channels; ++ch) out.push_back(sample);
            }
        }
    }
    return out;
}

} // namespace test_synth
