#pragma once
// Makes FFTW safe for several libkeyfinder analysers at once (HANDOFF.md 3.16).
// libkeyfinder creates its FFTW plans under its own mutex but destroys them
// without it, and FFTW guarantees only fftw_execute() to be thread-safe, so
// one worker finishing a track while another starts one could corrupt FFTW's
// planner. fftw_make_planner_thread_safe() (FFTW 3.3.5+, vcpkg feature
// fftw3[threads]) serialises planning and fftw_destroy_plan() process-wide.

#include <fftw3.h>
#include <mutex>

namespace foo_musical_key::core {

// Call before any second analyser can run at the same time. Idempotent.
inline void make_fftw_thread_safe() {
    static std::once_flag once;
    std::call_once(once, [] { fftw_make_planner_thread_safe(); });
}

} // namespace foo_musical_key::core
