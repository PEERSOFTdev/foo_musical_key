#include "stdafx.h"
#include "key_detection_thread.h"
#include "key_detector.h"
#include "file_info_filter_key.h"
#include "preferences.h"
#include "key_notations.h"
#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#include <algorithm>

key_detection_thread::key_detection_thread(metadb_handle_list_cref tracks)
    : m_tracks(tracks)
{
    for (t_size i = 0; i < m_tracks.get_count(); ++i)
        m_key_strings.add_item("");
}

void key_detection_thread::start(HWND parent) {
    const unsigned flags =
        threaded_process::flag_show_abort |
        threaded_process::flag_show_progress_dual |
        threaded_process::flag_show_item;

    threaded_process::g_run_modeless(
        this, flags, parent,
        "Detecting musical keys\u2026");
}

// ---------------------------------------------------------------------------
// Resolve custom codes for the current cfg, producing a raw-ptr array.
// ---------------------------------------------------------------------------
struct CustomCodeCache {
    pfc::string8        storage[25];
    const char*         ptrs[25];

    explicit CustomCodeCache(KeyNotation notation) {
        if (notation == KeyNotation::Custom) {
            foo_musical_key::get_custom_codes(storage);
            for (int i = 0; i < 25; ++i) ptrs[i] = storage[i].get_ptr();
        } else {
            for (int i = 0; i < 25; ++i) ptrs[i] = nullptr;
        }
    }
};

static const char* resolve_key_str(KeyFinder::key_t key, KeyNotation notation,
                                   const CustomCodeCache& cache) {
    if (notation == KeyNotation::Custom)
        return key_to_string(key, notation, cache.ptrs);
    return key_to_string(key, notation);
}

// ---------------------------------------------------------------------------
// run() — sequential or parallel analysis
// ---------------------------------------------------------------------------
void key_detection_thread::run(threaded_process_status& status, abort_callback& abort) {
    const t_size total      = m_tracks.get_count();
    const auto   notation   = static_cast<KeyNotation>((int)foo_musical_key::cfg_notation.get());
    const bool   skip_exist = (foo_musical_key::cfg_skip_existing.get() != 0);
    const int    nthreads   = foo_musical_key::compute_thread_count();

    // Snapshot config so on_done() uses the same tag name and auto-write setting
    m_tag_name_snapshot = foo_musical_key::cfg_tag_name.get();
    if (m_tag_name_snapshot.is_empty()) m_tag_name_snapshot = foo_musical_key::kDefaultTagName;
    m_auto_write_snapshot = (foo_musical_key::cfg_auto_write.get() != 0);

    CustomCodeCache cache(notation);
    m_hint_list = metadb_hint_list_v3::create();

    pfc::string8 tag_name = m_tag_name_snapshot;

    // ---- Skip-existing pre-pass (always sequential, cheap) ----
    std::vector<bool> skip_flags(total, false);
    if (skip_exist) {
        for (t_size i = 0; i < total; ++i) {
            abort.check();
            file_info_impl info;
            if (m_tracks[i]->get_info(info)) {
                const char* existing = info.meta_get(tag_name, 0);
                if (existing && *existing) {
                    skip_flags[i] = true;
                    ++m_skipped_count;
                }
            }
            status.set_progress(i + 1, total);
        }
    }

    if (nthreads <= 1) {
        // ---- Sequential path ----
        for (t_size i = 0; i < total; ++i) {
            abort.check();
            if (skip_flags[i]) { status.set_progress(i + 1, total); continue; }

            metadb_handle_ptr track = m_tracks[i];
            status.set_item_path(track->get_path());
            status.set_progress(i, total);
            status.set_progress_secondary(0, 1);

            KeyFinder::key_t key = KeyFinder::SILENCE;
            try {
                key = detect_key(track, status, abort);
            }
            catch (const foobar2000_io::exception_aborted&) { throw; }
            catch (const std::exception&) { ++m_error_count; status.set_progress(i + 1, total); continue; }

            status.set_progress(i + 1, total);
            if (key == KeyFinder::SILENCE) { ++m_silence_count; continue; }

            const char* key_str = resolve_key_str(key, notation, cache);
            m_key_strings.set_item(i, key_str);
            ++m_detected;

            file_info_impl info;
            if (track->get_info(info)) {
                info.meta_set(tag_name, key_str);
                m_hint_list->add_hint_forced(track, info, track->get_filestats(), true);
            }
        }
    } else {
        // ---- Parallel path ----
        //
        // Two-phase design, processed in fixed-size batches to bound memory:
        //
        // Phase 1 — Decode (this thread, sequential, up to num_kf tracks at once):
        //   Audio decoding goes through foobar2000's I/O subsystem which is not
        //   safe to call from raw std::threads.  Decoding on the threaded_process
        //   thread avoids all I/O serialisation issues.
        //
        // Phase 2 — Analyse (worker threads, per batch):
        //   Workers only call kf.keyOfAudio() — pure CPU work with no foobar2000
        //   calls.  FFTW plan *execution* with separate plan instances is thread-safe.
        //   A fresh Workspace (and therefore FFTW plan) is created per keyOfAudio()
        //   call; with FFTW_ESTIMATE the mutex hold time is on the order of
        //   microseconds — negligible vs. the hundreds-of-milliseconds analysis.
        //
        // Batch size = num_kf: at most num_kf decoded AudioData objects are in
        // memory simultaneously.

        struct DecodedItem {
            t_size               track_idx;
            KeyFinder::AudioData audio;
        };
        struct AnalResult {
            t_size           track_idx;
            KeyFinder::key_t key;
            bool             error;
        };

        // Pre-create KeyFinder instances once (their internal factories are
        // non-trivial; creating them sequentially avoids any construction races).
        const int num_kf = std::min<int>(nthreads, static_cast<int>(total));
        std::vector<std::unique_ptr<KeyFinder::KeyFinder>> kf_pool;
        kf_pool.reserve(num_kf);
        for (int k = 0; k < num_kf; ++k)
            kf_pool.emplace_back(std::make_unique<KeyFinder::KeyFinder>());

        t_size track_i = 0;

        while (track_i < total) {

            // --- Decode phase: fill one batch ---
            std::vector<DecodedItem> batch;
            batch.reserve(static_cast<size_t>(num_kf));

            while (track_i < total && static_cast<int>(batch.size()) < num_kf) {
                abort.check();
                if (skip_flags[track_i]) {
                    status.set_progress(track_i + 1, total);
                    ++track_i;
                    continue;
                }
                metadb_handle_ptr track = m_tracks[track_i];
                status.set_item_path(track->get_path());
                status.set_progress(track_i, total);
                status.set_progress_secondary(0, 1);
                try {
                    DecodedItem item;
                    item.track_idx = track_i;
                    if (decode_audio(track, item.audio, &status, abort))
                        batch.push_back(std::move(item));
                    else
                        ++m_silence_count;
                }
                catch (const foobar2000_io::exception_aborted&) { throw; }
                catch (const std::exception&) { ++m_error_count; }
                status.set_progress(track_i + 1, total);
                ++track_i;
            }

            if (batch.empty()) continue;

            // --- Analyse phase: run this batch in parallel ---
            const size_t batch_sz = batch.size();
            const int    this_kf  = num_kf < static_cast<int>(batch_sz) ? num_kf : static_cast<int>(batch_sz);

            std::atomic<size_t> next_di(0);
            std::atomic<bool>   abort_flag(false);
            std::atomic<size_t> done_count(0);
            // Pre-sized vector: each worker writes to its own slot, no mutex needed.
            std::vector<AnalResult> results(batch_sz);

            auto batch_worker = [&](int kf_idx) {
                KeyFinder::KeyFinder& kf = *kf_pool[kf_idx];
                while (true) {
                    if (abort_flag.load()) return;
                    size_t di = next_di.fetch_add(1);
                    if (di >= batch_sz) return;
                    KeyFinder::key_t key = KeyFinder::SILENCE;
                    bool error = false;
                    try { key = kf.keyOfAudio(batch[di].audio); }
                    catch (...) { error = true; }
                    results[di] = {batch[di].track_idx, key, error};
                    ++done_count;
                }
            };

            std::vector<std::thread> batch_workers;
            batch_workers.reserve(this_kf);
            for (int k = 0; k < this_kf; ++k)
                batch_workers.emplace_back(batch_worker, k);

            status.set_item_path("Analysing (parallel)\u2026");
            status.set_progress_secondary(0, 1);
            while (done_count.load() < batch_sz && !abort_flag.load()) {
                try { abort.check(); } catch (...) { abort_flag = true; break; }
                Sleep(50);
            }
            for (auto& w : batch_workers) if (w.joinable()) w.join();

            if (abort_flag.load()) throw foobar2000_io::exception_aborted();

            // Apply batch results; audio memory freed when batch goes out of scope.
            for (auto& r : results) {
                if (r.error)                       { ++m_error_count;   continue; }
                if (r.key == KeyFinder::SILENCE)   { ++m_silence_count; continue; }
                const char* key_str = resolve_key_str(r.key, notation, cache);
                m_key_strings.set_item(r.track_idx, key_str);
                ++m_detected;
                file_info_impl info;
                if (m_tracks[r.track_idx]->get_info(info)) {
                    info.meta_set(tag_name, key_str);
                    m_hint_list->add_hint_forced(
                        m_tracks[r.track_idx], info,
                        m_tracks[r.track_idx]->get_filestats(), true);
                }
            }
            // batch and results go out of scope here; audio memory is freed.
        }
    }
}

// ---------------------------------------------------------------------------
// on_done() — commit hints, show summary, auto-write
// ---------------------------------------------------------------------------
void key_detection_thread::on_done(HWND /*wnd*/, bool was_aborted) {
    // Summary popup
    if (!was_aborted && (m_silence_count > 0 || m_error_count > 0 || m_skipped_count > 0)) {
        pfc::string8 msg;
        const size_t failed = m_silence_count + m_error_count;
        if (failed > 0) {
            msg << pfc::format_uint(failed)
                << (failed == 1 ? " track could not be analysed:" : " tracks could not be analysed:");
            if (m_silence_count > 0)
                msg << "\n- " << pfc::format_uint(m_silence_count)
                    << (m_silence_count == 1
                        ? " track: no tonal content (silence)"
                        : " tracks: no tonal content (silence)");
            if (m_error_count > 0)
                msg << "\n- " << pfc::format_uint(m_error_count)
                    << (m_error_count == 1
                        ? " track: decode or I/O error"
                        : " tracks: decode or I/O error");
        }
        if (m_skipped_count > 0) {
            if (!msg.is_empty()) msg += "\n";
            msg << pfc::format_uint(m_skipped_count)
                << (m_skipped_count == 1
                    ? " track skipped: key tag already present"
                    : " tracks skipped: key tag already present");
        }
        popup_message::g_show(msg.get_ptr(), "Musical Key Analyser",
                              m_error_count > 0
                                  ? popup_message::icon_error
                                  : popup_message::icon_information);
    }

    if (was_aborted || m_detected == 0) return;

    // Commit hints to DB
    if (m_hint_list.is_valid()) {
        m_hint_list->on_done();
        m_hint_list.release();
    }

    // Auto-write to file if enabled (use snapshotted setting from run() time)
    if (!m_auto_write_snapshot) return;

    const t_size count = m_tracks.get_count();
    metadb_handle_list with_key;
    pfc::string_list_impl key_strings;
    for (t_size i = 0; i < count; ++i) {
        const char* ks = m_key_strings[i];
        if (ks && *ks) {
            with_key.add_item(m_tracks[i]);
            key_strings.add_item(ks);
        }
    }
    if (with_key.get_count() == 0) return;

    const t_size wc = with_key.get_count();
    pfc::array_t<t_size> order;
    order.set_size(wc);
    for (t_size i = 0; i < wc; ++i) order[i] = i;
    std::sort(order.get_ptr(), order.get_ptr() + wc,
        [&with_key](t_size a, t_size b) { return with_key[a] < with_key[b]; });

    metadb_handle_list sorted_tracks;
    pfc::string_list_impl sorted_keys;
    for (t_size i = 0; i < wc; ++i) {
        sorted_tracks.add_item(with_key[order[i]]);
        sorted_keys.add_item(key_strings[order[i]]);
    }

    service_ptr_t<file_info_filter> filter =
        fb2k::service_new<file_info_filter_key>(sorted_tracks, sorted_keys,
                                                m_tag_name_snapshot.get_ptr());
    metadb_io_v2::get()->update_info_async(
        sorted_tracks, filter,
        core_api::get_main_window(),
        metadb_io_v2::op_flag_delay_ui,
        nullptr);
}
