#pragma once
#include <keyfinder/constants.h>
#include <cmath>
#include <limits>

// Krumhansl-Schmuckler key-finding algorithm
// ===========================================
// This algorithm assigns a musical key to a piece by correlating its
// pitch-class histogram against empirically-derived "key profiles".
//
// Step 1 – pitch-class histogram
//   Build a 12-element vector x[0..11] (C=0, C#=1, ..., B=11) where each
//   bin accumulates the duration or count of notes at that pitch class.
//   (The manual dialog uses note-press counts; key_detector.cpp uses a PCM
//   chromagram produced by libkeyfinder.)
//
// Step 2 – key profiles
//   Krumhansl & Kessler (1982) measured how well each of the 12 pitch
//   classes "fit" a given key context via listener probing experiments.
//   The resulting 12-element reference vectors are stored below starting
//   from C (index 0 = tonic, 1 = minor-second, ..., 11 = major-seventh).
//
// Step 3 – Pearson correlation
//   For each of the 24 keys (12 roots x major/minor), rotate the profile
//   to the target root and compute the Pearson correlation coefficient r
//   with the histogram:
//
//     r = sum((x_i - x_mean)(p_i - p_mean))
//         / sqrt( sum((x_i - x_mean)^2) * sum((p_i - p_mean)^2) )
//
//   r ranges from -1 (anticorrelated) to +1 (identical distribution).
//   The key yielding the highest r is the best match.
//
// Reference: Carol L. Krumhansl, "Cognitive Foundations of Musical Pitch",
//            Oxford University Press, 1990. Chapters 4-5.
// See also:  https://rnhart.net/articles/key-finding/
//            A clear visual walk-through with interactive profile plots.
static constexpr float kKsMajor[12] = {
    6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f,
    2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f
};
static constexpr float kKsMinor[12] = {
    6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f,
    2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f
};

// Compute Pearson correlation between a histogram and a K-S profile
// rotated by `root` semitones.  Both arrays have 12 bins.
static float ks_correlation(const float hist[12], const float profile[12], int root) {
    float h_sum = 0.f, p_sum = 0.f;
    for (int i = 0; i < 12; ++i) {
        h_sum += hist[i];
        p_sum += profile[i];
    }
    const float h_mean = h_sum / 12.f;
    const float p_mean = p_sum / 12.f;

    float num = 0.f, h_sq = 0.f, p_sq = 0.f;
    for (int i = 0; i < 12; ++i) {
        const float h = hist[i] - h_mean;
        const float p = profile[(i - root + 12) % 12] - p_mean;
        num  += h * p;
        h_sq += h * h;
        p_sq += p * p;
    }
    const float denom = std::sqrt(h_sq * p_sq);
    return (denom < 1e-9f) ? -1.f : num / denom;
}

// Given a 12-bin pitch-class histogram (index 0 = C, 11 = B),
// return the best-matching KeyFinder::key_t (0..23) using K-S correlation.
// Returns KeyFinder::SILENCE if the histogram is all zeros.
//
// key_t ordering (from key_notations.h):
//   0=A maj, 1=A min, 2=Bb maj, 3=Bb min, ..., 22=Ab maj, 23=Ab min
// For root r (0..11, C=0..B=11):
//   major key_t = 2 * ((r - 9 + 12) % 12)
//   minor key_t = major key_t + 1
inline KeyFinder::key_t best_key_from_histogram(const float hist[12]) {
    float total = 0.f;
    for (int i = 0; i < 12; ++i) total += hist[i];
    if (total < 1e-9f)
        return KeyFinder::SILENCE;

    float   best_corr = -std::numeric_limits<float>::infinity();
    int     best_root = 0;
    bool    best_minor = false;

    for (int root = 0; root < 12; ++root) {
        const float maj = ks_correlation(hist, kKsMajor, root);
        const float min = ks_correlation(hist, kKsMinor, root);
        if (maj > best_corr) { best_corr = maj; best_root = root; best_minor = false; }
        if (min > best_corr) { best_corr = min; best_root = root; best_minor = true;  }
    }

    const int seq = (best_root - 9 + 12) % 12;  // A=0, Bb=1, ..., Ab=11
    const int key_int = 2 * seq + (best_minor ? 1 : 0);
    return static_cast<KeyFinder::key_t>(key_int);
}
