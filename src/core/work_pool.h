#pragma once
// A minimal pool for "Detect key": runs task(i) once for every index on a few
// threads while the calling thread keeps the progress dialog up to date.
// Pure C++, so the unit tests cover it (tests/test_work_pool.cpp).

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <exception>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace foo_musical_key::core {

// The number of tracks to analyse at once from the user's setting
// ("Tracks analysed at once": 0 = all processor threads, the default) and
// the machine's logical processors. 0 means one per logical processor; it is
// stored as 0 rather than as a number so it follows the machine when the
// profile moves. A stored count above the logical processors (settings from
// a bigger machine) is lowered to them. The user chose the maximum as the
// default, since no smarter "automatic" rule was justified, and the logical
// processors as the only ceiling, so everyone can try as many as their
// machine has (HANDOFF.md 3.16). No build needs a lower one: with chunks of
// a fixed frame count a worker takes about 7 MB at any sample rate, so even
// 64 workers fit 32-bit foobar2000's address space.
inline unsigned resolve_worker_count(long long setting, unsigned logical_processors) {
    const unsigned logical = (std::max)(1u, logical_processors);
    if (setting <= 0) return logical;
    return static_cast<unsigned>((std::min)(setting, static_cast<long long>(logical)));
}

// Runs task(i) for every i in [0, count) exactly once, on `workers` threads
// (at least 1, at most count), in index order of start. The calling thread
// waits and calls tick() about every `tick_interval` and once at the end;
// tick() may throw (an abort, for example), and then no further index is
// started, the running ones finish, all threads are joined and the exception
// is rethrown. If a task throws, the same happens with its exception: tasks
// are expected to catch their own per-item failures. thread_init() runs at
// the start of every worker thread and thread_exit() at its end (thread
// priority, COM).
template <typename Task, typename Tick>
void run_pool(std::size_t count, unsigned workers, Task&& task, Tick&& tick,
              std::function<void()> thread_init = {},
              std::function<void()> thread_exit = {},
              std::chrono::milliseconds tick_interval = std::chrono::milliseconds(100)) {
    if (count == 0) { tick(); return; }
    const std::size_t threads = (std::max)(std::size_t{1}, (std::min)(std::size_t{workers}, count));

    std::atomic<std::size_t> next{0};
    std::atomic<bool>        stop{false};
    std::mutex               mutex;
    std::condition_variable  wake;
    std::size_t              running = threads;
    std::exception_ptr       failure;

    auto worker = [&] {
        if (thread_init) thread_init();
        for (;;) {
            if (stop.load()) break;
            const std::size_t i = next.fetch_add(1);
            if (i >= count) break;
            try {
                task(i);
            } catch (...) {
                std::lock_guard<std::mutex> lock(mutex);
                if (!failure) failure = std::current_exception();
                stop = true;
                break;
            }
        }
        if (thread_exit) thread_exit();
        std::lock_guard<std::mutex> lock(mutex);
        --running;
        wake.notify_all();
    };

    std::vector<std::thread> pool;
    pool.reserve(threads);
    try {
        for (std::size_t t = 0; t < threads; ++t) pool.emplace_back(worker);
        std::unique_lock<std::mutex> lock(mutex);
        while (running > 0) {
            wake.wait_for(lock, tick_interval, [&] { return running == 0; });
            lock.unlock();
            tick();
            lock.lock();
        }
    } catch (...) {
        // tick() threw, or a thread could not start: let the running tasks
        // finish, never leave a thread behind, then report the first cause.
        stop = true;
        for (std::thread& t : pool) if (t.joinable()) t.join();
        throw;
    }
    for (std::thread& t : pool) t.join();
    if (failure) std::rethrow_exception(failure);
}

} // namespace foo_musical_key::core
