#include "stdafx.h"
#include "key_detection_thread.h"
#include "key_detector.h"
#include "file_info_filter_key.h"
#include "preferences.h"
#include "key_notations.h"
#include <atomic>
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
        std::atomic<t_size>  next_idx(0);
        std::atomic<bool>    abort_flag(false);

        struct Result {
            t_size       idx;
            KeyFinder::key_t key;
            bool         error;
        };
        std::vector<Result>  results;
        results.reserve(total);  // pre-allocate so push_back won't throw bad_alloc in workers
        std::mutex           results_mutex;

        // Progress tracking
        std::atomic<t_size> done_count(0);

        auto worker = [&]() {
            while (true) {
                if (abort_flag.load()) return;
                t_size i = next_idx.fetch_add(1);
                if (i >= total) return;
                if (skip_flags[i]) { ++done_count; continue; }

                KeyFinder::key_t key = KeyFinder::SILENCE;
                bool error = false;
                try {
                    key = detect_key_noui(m_tracks[i], abort);
                }
                catch (const foobar2000_io::exception_aborted&) { abort_flag = true; return; }
                catch (const std::exception&) { error = true; }

                {
                    std::lock_guard<std::mutex> lock(results_mutex);
                    results.push_back({ i, key, error });
                }
                ++done_count;
            }
        };

        int num_workers = std::min<int>(nthreads, static_cast<int>(total));
        std::vector<std::thread> workers;
        workers.reserve(num_workers);
        for (int t = 0; t < num_workers; ++t)
            workers.emplace_back(worker);

        // Main thread: update progress and check abort
        status.set_item_path("(parallel analysis)");
        status.set_progress_secondary(0, 1);
        while (done_count.load() < total && !abort_flag.load()) {
            try { abort.check(); } catch (...) { abort_flag = true; break; }
            status.set_progress(static_cast<t_size>(done_count.load()), total);
            Sleep(100);
        }
        for (auto& w : workers) if (w.joinable()) w.join();

        if (abort_flag.load()) throw foobar2000_io::exception_aborted();

        // Apply results in order
        std::sort(results.begin(), results.end(),
            [](const Result& a, const Result& b) { return a.idx < b.idx; });

        for (auto& r : results) {
            if (r.error) { ++m_error_count; continue; }
            if (r.key == KeyFinder::SILENCE) { ++m_silence_count; continue; }
            const char* key_str = resolve_key_str(r.key, notation, cache);
            m_key_strings.set_item(r.idx, key_str);
            ++m_detected;

            file_info_impl info;
            if (m_tracks[r.idx]->get_info(info)) {
                info.meta_set(tag_name, key_str);
                m_hint_list->add_hint_forced(
                    m_tracks[r.idx], info, m_tracks[r.idx]->get_filestats(), true);
            }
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
