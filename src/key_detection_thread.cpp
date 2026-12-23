#include "stdafx.h"
#include "key_detection_thread.h"
#include "key_detector.h"
#include "core/cue_path.h"
#include "file_info_filter_key.h"
#include "preferences.h"
#include "core/key_notations.h"
#include "core/custom_codes.h"
#include "core/work_pool.h"
#include <string>
#include <vector>
#include <algorithm>

key_detection_thread::key_detection_thread(metadb_handle_list_cref tracks)
    : m_tracks(tracks)
{
    for (t_size i = 0; i < m_tracks.get_count(); ++i)
        m_key_strings.add_item("");
}

void key_detection_thread::start(HWND parent) {
    // Main thread: take the settings snapshot run() works with (see header).
    m_notation_snapshot      = static_cast<KeyNotation>(static_cast<int>(foo_musical_key::cfg_notation.get()));
    m_skip_existing_snapshot = (foo_musical_key::cfg_skip_existing.get() != 0);
    m_auto_write_snapshot    = (foo_musical_key::cfg_auto_write.get() != 0);
    m_threads_snapshot       = foo_musical_key::cfg_analysis_threads.get();
    m_tag_name_snapshot      = foo_musical_key::cfg_tag_name.get();
    if (m_tag_name_snapshot.is_empty()) m_tag_name_snapshot = foo_musical_key::kDefaultTagName;
    if (m_notation_snapshot == KeyNotation::Custom)
        m_custom_codes_snapshot = foo_musical_key::get_custom_codes();

    const unsigned flags =
        threaded_process::flag_show_abort |
        threaded_process::flag_show_progress_dual |
        threaded_process::flag_show_item;

    threaded_process::g_run_modeless(
        this, flags, parent,
        "Detecting musical keys\xE2\x80\xA6");
}

// ---------------------------------------------------------------------------
// run() — analysis, several tracks at once
// ---------------------------------------------------------------------------
void key_detection_thread::run(threaded_process_status& status, abort_callback& abort) {
    const t_size total      = m_tracks.get_count();
    // Settings come only from the snapshot taken in start() on the main thread.
    const KeyNotation notation  = m_notation_snapshot;
    const bool        skip_exist = m_skip_existing_snapshot;
    const foo_musical_key::core::CustomCodes& custom_codes = m_custom_codes_snapshot;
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

    // ---- Analysis ----
    // Several tracks at once (detect_keys, HANDOFF.md 3.16): foobar2000 allows
    // decoding from our own threads (6.1), and each streaming analyser holds
    // only one chunk, so the work is CPU bound. The results are handled here,
    // on this thread only, in the batch's order.
    std::vector<metadb_handle_ptr> to_analyse;
    std::vector<t_size>            index;   // position of each in m_tracks
    for (t_size i = 0; i < total; ++i) {
        if (skip_flags[i]) continue;
        to_analyse.push_back(m_tracks[i]);
        index.push_back(i);
    }
    bool slow_reads = false;
    const unsigned workers = default_workers(to_analyse, m_threads_snapshot, &slow_reads);
    // A slow drive overrides the user's "Tracks analysed at once": say so in
    // the dialog now and in the summary afterwards, since a batch that is
    // suddenly many times slower without a reason would look like a fault.
    m_one_at_a_time_slow = slow_reads && to_analyse.size() > 1 &&
        foo_musical_key::core::resolve_worker_count(m_threads_snapshot,
            pfc::getOptimalWorkerThreadCount()) > 1;
    if (m_one_at_a_time_slow)
        status.set_title("Detecting musical keys one track at a time (a drive is slow to read in parallel)\xE2\x80\xA6");
    const std::vector<TrackKey> keys = detect_keys(to_analyse, workers, status, abort);

    for (size_t n = 0; n < keys.size(); ++n) {
        if (keys[n].out_of_memory) { ++m_memory_count; continue; }
        if (keys[n].failed) { ++m_error_count; continue; }
        if (keys[n].key == KeyFinder::SILENCE) { ++m_silence_count; continue; }

        const std::string key_str =
            foo_musical_key::core::resolve_key_string(keys[n].key, notation, custom_codes);
        m_key_strings.set_item(index[n], key_str.c_str());
        ++m_detected;

        const metadb_handle_ptr& track = to_analyse[n];
        file_info_impl info;
        if (track->get_info(info)) {
            // Counted only here: the message says the database has the key.
            if (m_auto_write_snapshot && foo_musical_key::core::is_external_cue_path(track->get_path()))
                ++m_cue_unwritten;
            info.meta_set(tag_name, key_str.c_str());
            m_hint_list->add_hint_forced(track, info, track->get_filestats(), true);
        } else if (!m_auto_write_snapshot
                   || foo_musical_key::core::is_external_cue_path(track->get_path())) {
            // No database entry to update and no file write to follow, so
            // the key would be lost without a word.
            ++m_not_stored;
        }
    }
}

// ---------------------------------------------------------------------------
// on_done() — commit hints, show summary, auto-write
// ---------------------------------------------------------------------------
static unsigned g_finished_batches = 0;

unsigned key_detection_thread::finished_batches() { return g_finished_batches; }

void key_detection_thread::on_done(HWND /*wnd*/, bool was_aborted) {
    // Counted on every way out of on_done, after the hints are committed.
    struct count_on_exit { ~count_on_exit() { ++g_finished_batches; } } counter;

    // Summary popup
    if (!was_aborted && (m_silence_count > 0 || m_error_count > 0 || m_memory_count > 0 ||
                         m_skipped_count > 0 || m_one_at_a_time_slow || m_cue_unwritten > 0
                         || m_not_stored > 0)) {
        pfc::string8 msg;
        const size_t failed = m_silence_count + m_error_count + m_memory_count;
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
            if (m_memory_count > 0)
                msg << "\n- " << pfc::format_uint(m_memory_count)
                    << (m_memory_count == 1 ? " track" : " tracks")
                    << ": out of memory; choose fewer \"Tracks analysed at once\" in Preferences";
        }
        if (m_skipped_count > 0) {
            if (!msg.is_empty()) msg += "\n";
            msg << pfc::format_uint(m_skipped_count)
                << (m_skipped_count == 1
                    ? " track skipped: key tag already present"
                    : " tracks skipped: key tag already present");
        }
        if (m_cue_unwritten > 0) {
            if (!msg.is_empty()) msg += "\n";
            msg << pfc::format_uint(m_cue_unwritten)
                << (m_cue_unwritten == 1 ? " track" : " tracks")
                << " from a .cue sheet: the key is in foobar2000's database only, not written to a file.";
        }
        if (m_not_stored > 0) {
            if (!msg.is_empty()) msg += "\n";
            msg << pfc::format_uint(m_not_stored)
                << (m_not_stored == 1 ? " track" : " tracks")
                << ": the key was detected but not stored, because foobar2000 has not read the "
                   "track's information yet; try again.";
        }
        if (m_one_at_a_time_slow) {
            if (!msg.is_empty()) msg += "\n";
            msg << "Tracks were analysed one at a time, not as set in Preferences: "
                   "a selected track is on a drive that is slow to read in parallel (a CD, for example).";
        }
        popup_message::g_show(msg.get_ptr(), "Musical Key Analyser",
                              m_error_count > 0 || m_memory_count > 0 || m_not_stored > 0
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
        if (ks && *ks && !foo_musical_key::core::is_external_cue_path(m_tracks[i]->get_path())) {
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
