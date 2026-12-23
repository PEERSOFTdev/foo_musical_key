#include "stdafx.h"
#include "key_detector.h"
#include <helpers/input_helpers.h>
#include "core/chunked_analyser.h"
#include "core/key_comparison.h"
#include "core/keyfinder_threads.h"
#include "core/work_pool.h"
#include <atomic>
#include <chrono>
#include <mutex>
#include <new>

namespace {
// libkeyfinder is made thread-safe at start-up, before any analyser can
// exist: doing it while another thread is already analysing (a one-track
// batch next to a parallel one) would be the very race it prevents, both
// for FFTW's planner (HANDOFF.md 3.16) and the tone profiles (3.18).
class keyfinder_thread_safety : public initquit {
public:
    void on_init() override { foo_musical_key::core::make_keyfinder_thread_safe(); }
    void on_quit() override {}
};
FB2K_SERVICE_FACTORY(keyfinder_thread_safety);
} // namespace

// Decodes `location` block by block and hands every block to `analyser`.
// Shared by detection and the self-test's comparison, so both see exactly the
// same decoded samples. Decode errors propagate as exceptions. Pass status !=
// nullptr and the track length to report secondary (per-sample) progress.
template <typename Analyser>
static void decode_into(const playable_location&  location,
                        double                    track_length,
                        threaded_process_status*  status,
                        abort_callback&           abort,
                        Analyser&                 analyser)
{
    input_helper decoder;
    decoder.open(nullptr, location, input_flag_simpledecode, abort);

    audio_chunk_impl_temporary chunk;
    unsigned int total_samples   = 0;
    unsigned int samples_decoded = 0;
    bool         first           = true;

    while (decoder.run(chunk, abort)) {
        const t_uint32 frames   = static_cast<t_uint32>(chunk.get_sample_count());
        const t_uint32 channels = static_cast<t_uint32>(chunk.get_channels());
        const t_uint32 rate     = static_cast<t_uint32>(chunk.get_srate());

        if (first) {
            total_samples = static_cast<unsigned int>(track_length * rate * channels);
            first = false;
        }

        analyser.add_interleaved(chunk.get_data(), frames, channels, rate);

        samples_decoded += frames * channels;
        if (status && total_samples > 0)
            status->set_progress_secondary(samples_decoded, total_samples);
    }
}

// Analyses the track in chunks as it is decoded (core::ChunkedKeyAnalyser, so
// memory does not grow with the track). Returns KeyFinder::SILENCE if the
// track yields no data; decode and libkeyfinder errors propagate as exceptions.
static KeyFinder::key_t decode_and_analyse(
    metadb_handle_ptr        track,
    threaded_process_status* status,
    abort_callback&          abort)
{
    file_info_impl info;
    track->get_info(info);

    foo_musical_key::core::ChunkedKeyAnalyser analyser;
    decode_into(track->get_location(), info.get_length(), status, abort, analyser);
    return analyser.finish();
}

unsigned default_workers(const std::vector<metadb_handle_ptr>& tracks, long long setting,
                         bool* slow_reads) {
    if (slow_reads) *slow_reads = false;
    for (const metadb_handle_ptr& track : tracks)
        if (input_entry::g_are_parallel_reads_slow(track->get_path())) {
            if (slow_reads) *slow_reads = true;
            return 1;
        }
    return foo_musical_key::core::resolve_worker_count(setting, pfc::getOptimalWorkerThreadCount());
}

std::vector<TrackKey> detect_keys(
    const std::vector<metadb_handle_ptr>& tracks,
    unsigned                              workers,
    threaded_process_status&              status,
    abort_callback&                       abort)
{
    const size_t total = tracks.size();
    std::vector<TrackKey> results(total);

    auto analyse_one = [&](size_t i, threaded_process_status* progress) {
        const auto start = std::chrono::steady_clock::now();
        try {
            results[i].key = decode_and_analyse(tracks[i], progress, abort);
        }
        catch (const foobar2000_io::exception_aborted&) { throw; }
        // Told apart, because its remedy is fewer tracks at once, not other
        // files (unlikely at about 7 MB per worker, HANDOFF.md 3.16, but a
        // 32-bit foobar2000 with other memory-hungry components can get
        // there).
        catch (const std::bad_alloc&) { results[i].failed = results[i].out_of_memory = true; }
        // Any other exception, of whatever type a decoder throws, fails this
        // track only; otherwise it would end the whole parallel batch.
        catch (...) { results[i].failed = true; }
        results[i].seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    };

    if (workers <= 1 || total <= 1) {
        for (size_t i = 0; i < total; ++i) {
            abort.check();
            status.set_item_path(tracks[i]->get_path());
            status.set_progress(i, total);
            status.set_progress_secondary(0, 1);
            analyse_one(i, &status);
            status.set_progress(i + 1, total);
        }
        return results;
    }

    std::atomic<size_t> done{0};
    std::mutex          current_mutex;
    pfc::string8        current;      // path of the track last started
    pfc::string8        shown;

    foo_musical_key::core::run_pool(
        total, workers,
        [&](size_t i) {
            {
                std::lock_guard<std::mutex> lock(current_mutex);
                current = tracks[i]->get_path();
            }
            analyse_one(i, nullptr);
            ++done;
        },
        [&] {
            // Only this thread touches the dialog; it also notices an abort
            // here, and run_pool then stops handing out tracks.
            {
                std::lock_guard<std::mutex> lock(current_mutex);
                if (strcmp(current, shown) != 0) {
                    shown = current;
                    status.set_item_path(shown);
                }
            }
            status.set_progress(done.load(), total);
            abort.check();
        },
        [] {
            // Below normal, so a batch on every core leaves foobar2000's
            // playback and the user's other programs responsive.
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
            // No CoInitializeEx: foobar2000 does not initialise COM on its
            // threaded_process thread either, which sits in the implicit
            // multithreaded apartment (measured, HANDOFF.md 3.16); a bare
            // thread lands in the same one, so decoders see what they saw
            // before.
        });

    // An abort that came while the last tracks finished.
    abort.check();
    return results;
}

foo_musical_key::core::ComparisonResult compare_whole_and_chunked(
    const char*        path,
    unsigned long long max_whole_samples,
    abort_callback&    abort)
{
    // The first subsong as the input numbers it: cue sheets and embedded
    // cuesheets count from 1, so subsong 0 would not exist there.
    service_ptr_t<input_info_reader> reader;
    input_entry::g_open_for_info_read(reader, nullptr, path, abort);
    if (reader->get_subsong_count() == 0) throw pfc::exception("no subsongs");
    const t_uint32 subsong = reader->get_subsong(0);
    reader.release();

    foo_musical_key::core::KeyComparison comparison(max_whole_samples);
    decode_into(make_playable_location(path, subsong), 0.0, nullptr, abort, comparison);
    return comparison.finish();
}
