// core::run_pool, the worker pool of "Detect key", and libkeyfinder analysers
// running on several threads at once (HANDOFF.md 3.16).
#include <doctest/doctest.h>
#include <atomic>
#include <chrono>
#include <stdexcept>
#include <thread>
#include <vector>
#include "core/chunked_analyser.h"
#include "core/keyfinder_threads.h"
#include "core/work_pool.h"
#include "synth.h"

using foo_musical_key::core::run_pool;
using namespace std::chrono_literals;

TEST_CASE("resolve_worker_count: the default is every logical processor, a count is capped there") {
    using foo_musical_key::core::resolve_worker_count;
    CHECK(resolve_worker_count(0, 24) == 24);
    CHECK(resolve_worker_count(-5, 24) == 24);   // a damaged setting counts as the default
    CHECK(resolve_worker_count(1, 24) == 1);
    CHECK(resolve_worker_count(8, 24) == 8);
    CHECK(resolve_worker_count(24, 24) == 24);
    CHECK(resolve_worker_count(64, 24) == 24);   // moved from a bigger machine
    CHECK(resolve_worker_count(0, 0) == 1);      // hardware_concurrency() may report 0
    CHECK(resolve_worker_count(3, 0) == 1);
}

TEST_CASE("run_pool runs every index exactly once, whatever the worker count") {
    for (unsigned workers : {0u, 1u, 3u, 8u, 100u}) {
        CAPTURE(workers);
        std::vector<std::atomic<int>> runs(37);
        int ticks = 0;
        run_pool(runs.size(), workers, [&](size_t i) { ++runs[i]; }, [&] { ++ticks; });
        for (auto& r : runs) CHECK(r.load() == 1);
        CHECK(ticks >= 1);   // at least the final one
    }
}

TEST_CASE("run_pool with no work still ticks once and starts no thread") {
    int ticks = 0, inits = 0;
    run_pool(0, 4, [](size_t) { FAIL("no task expected"); }, [&] { ++ticks; },
             [&] { ++inits; });
    CHECK(ticks == 1);
    CHECK(inits == 0);
}

TEST_CASE("run_pool uses up to the requested number of threads, with init and exit on each") {
    std::atomic<int> inits{0}, exits{0}, inside{0}, most{0};
    run_pool(16, 4,
             [&](size_t) {
                 const int now = ++inside;
                 int seen = most.load();
                 while (now > seen && !most.compare_exchange_weak(seen, now)) {}
                 std::this_thread::sleep_for(20ms);
                 --inside;
             },
             [] {}, [&] { ++inits; }, [&] { ++exits; });
    CHECK(inits.load() == 4);
    CHECK(exits.load() == 4);
    CHECK(most.load() >= 2);   // really concurrent
    CHECK(most.load() <= 4);
}

TEST_CASE("run_pool stops handing out work when tick throws, joins, and rethrows") {
    std::atomic<int> started{0};
    std::atomic<bool> finished_after_throw{false};
    CHECK_THROWS_AS(
        run_pool(1000, 2,
                 [&](size_t) { ++started; std::this_thread::sleep_for(5ms); },
                 [&] { if (started.load() > 0) throw std::runtime_error("aborted"); },
                 {}, [&] { finished_after_throw = true; }, 1ms),
        std::runtime_error);
    // Every worker had ended (thread_exit ran) before run_pool returned.
    CHECK(finished_after_throw.load());
    CHECK(started.load() < 1000);
}

TEST_CASE("run_pool rethrows a task's exception after every worker has stopped") {
    std::atomic<int> exits{0};
    CHECK_THROWS_WITH(
        run_pool(50, 3,
                 [](size_t i) { if (i == 7) throw std::runtime_error("track 7"); },
                 [] {}, {}, [&] { ++exits; }),
        "track 7");
    CHECK(exits.load() == 3);
}

TEST_CASE("libkeyfinder analysers on eight threads at once give the sequential keys") {
    // Two rounds of eight cadences, so analysers are created and destroyed
    // (FFTW plans made and freed) while others run: the case that needs
    // fftw_make_planner_thread_safe(), HANDOFF.md 3.16. It does not show the
    // tone profile race (3.18): the sequential pass fills the profiles first.
    foo_musical_key::core::make_keyfinder_thread_safe();
    struct Case { int tonic; bool minor; };
    const Case cases[] = { {0, false}, {7, false}, {3, false}, {11, false},
                           {9, true},  {6, true},  {0, true},  {5, true} };
    std::vector<std::vector<float>> tracks;
    for (int round = 0; round < 2; ++round)
        for (const Case& c : cases) tracks.push_back(test_synth::cadence(c.tonic, c.minor, 44100, 1, 1.5, 3));

    auto analyse = [&](size_t i) {
        foo_musical_key::core::ChunkedKeyAnalyser a(44100);   // 1 s chunks: many per track
        const std::vector<float>& s = tracks[i];
        for (size_t f = 0; f < s.size(); f += 4096)
            a.add_interleaved(s.data() + f, static_cast<unsigned>((std::min)(size_t{4096}, s.size() - f)), 1, 44100);
        return a.finish();
    };
    std::vector<KeyFinder::key_t> sequential(tracks.size()), parallel(tracks.size());
    for (size_t i = 0; i < tracks.size(); ++i) sequential[i] = analyse(i);
    run_pool(tracks.size(), 8, [&](size_t i) { parallel[i] = analyse(i); }, [] {});
    for (size_t i = 0; i < tracks.size(); ++i) {
        CAPTURE(i);
        CHECK(parallel[i] == sequential[i]);
        CHECK(parallel[i] != KeyFinder::SILENCE);
    }
}
