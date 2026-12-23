#pragma once
// Makes libkeyfinder safe for several analysers at once. Two things in it are
// not:
// - It creates its FFTW plans under its own mutex but destroys them without
//   it, and FFTW guarantees only fftw_execute() to be thread-safe, so one
//   worker finishing a track while another starts one could corrupt FFTW's
//   planner. fftw_make_planner_thread_safe() (FFTW 3.3.5+, vcpkg feature
//   fftw3[threads]) serialises planning and fftw_destroy_plan() process-wide
//   (HANDOFF.md 3.16).
// - toneProfileMajor() and toneProfileMinor() fill a static vector on first
//   use without a lock, so workers finishing their first track together
//   crashed foobar2000. Filling both here, on one thread, leaves only reads
//   (HANDOFF.md 3.18).

#include <fftw3.h>
#include <keyfinder/constants.h>
#include <mutex>

namespace foo_musical_key::core {

// Call before any second analyser can run at the same time. Idempotent.
inline void make_keyfinder_thread_safe() {
    static std::once_flag once;
    std::call_once(once, [] {
        fftw_make_planner_thread_safe();
        KeyFinder::toneProfileMajor();
        KeyFinder::toneProfileMinor();
    });
}

} // namespace foo_musical_key::core
