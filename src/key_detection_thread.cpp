#include "stdafx.h"
#include <algorithm>
#include "key_detection_thread.h"
#include "key_detector.h"
#include "file_info_filter_key.h"
#include "preferences.h"
#include "key_notations.h"

key_detection_thread::key_detection_thread(
    metadb_handle_list_cref tracks,
    bool write_to_file)
    : m_tracks(tracks)
    , m_write_to_file(write_to_file)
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
        this,
        flags,
        parent,
        "Detecting musical keys\u2026");
}

void key_detection_thread::run(threaded_process_status& status, abort_callback& abort) {
    const t_size total = m_tracks.get_count();
    const KeyNotation notation =
        static_cast<KeyNotation>((int)foo_musical_key::cfg_notation.get());

    // For DB-only mode, build a hint list in the worker thread (allowed by the API).
    if (!m_write_to_file) {
        m_hint_list = metadb_hint_list_v3::create();
    }

    for (t_size i = 0; i < total; ++i) {
        abort.check();

        metadb_handle_ptr track = m_tracks[i];

        // Primary bar: which track we're on; secondary: decode progress within it.
        status.set_item_path(track->get_path());
        status.set_progress(i, total);
        status.set_progress_secondary(0, 1);  // reset secondary before decode

        KeyFinder::key_t key = KeyFinder::SILENCE;
        try {
            key = detect_key(track, status, abort);
        }
        catch (const foobar2000_io::exception_aborted&) {
            throw;  // re-throw abort so the threaded process can stop cleanly
        }
        catch (const std::exception&) {
            ++m_error_count;
            status.set_progress(i + 1, total);
            continue;
        }

        status.set_progress(i + 1, total);

        if (key == KeyFinder::SILENCE) {
            ++m_silence_count;
            continue;
        }

        const char* key_str = key_to_string(key, notation);
        m_key_strings.set_item(i, key_str);
        ++m_detected;

        if (!m_write_to_file && m_hint_list.is_valid()) {
            // Build a file_info with the key tag inserted and push it as a
            // forced hint (bypasses last-modified check, always applied).
            file_info_impl info;
            if (track->get_info(info)) {
                pfc::string8 tag_name = foo_musical_key::cfg_tag_name.get();
                if (tag_name.is_empty()) tag_name = "Initial Key";
                info.meta_set(tag_name, key_str);
                m_hint_list->add_hint_forced(track, info, track->get_filestats(), true);
            }
        }
    }
}

void key_detection_thread::on_done(HWND /*wnd*/, bool was_aborted) {
    if (!was_aborted && (m_silence_count > 0 || m_error_count > 0)) {
        const size_t failed = m_silence_count + m_error_count;
        pfc::string8 msg;
        msg << pfc::format_uint(failed)
            << (failed == 1 ? " track could not be analysed:" : " tracks could not be analysed:");
        if (m_silence_count > 0)
            msg << "\n- " << pfc::format_uint(m_silence_count)
                << (m_silence_count == 1 ? " track: no tonal content (silence)" : " tracks: no tonal content (silence)");
        if (m_error_count > 0)
            msg << "\n- " << pfc::format_uint(m_error_count)
                << (m_error_count == 1 ? " track: decode or I/O error" : " tracks: decode or I/O error");
        popup_message::g_show(msg.get_ptr(), "Musical Key Analyser", popup_message::icon_error);
    }

    if (was_aborted || m_detected == 0)
        return;

    if (!m_write_to_file) {
        // Commit the hints to the metadata DB (no file I/O).
        if (m_hint_list.is_valid()) {
            m_hint_list->on_done();
            m_hint_list.release();
        }
        return;
    }

    // Write-to-file path: sort handles (required by update_info_async / our filter).
    const t_size count = m_tracks.get_count();
    pfc::array_t<t_size> order;
    order.set_size(count);
    for (t_size i = 0; i < count; ++i) order[i] = i;

    std::sort(order.get_ptr(), order.get_ptr() + count,
        [this](t_size a, t_size b) {
            return m_tracks[a] < m_tracks[b];
        });

    metadb_handle_list sorted_tracks;
    pfc::string_list_impl sorted_keys;
    for (t_size i = 0; i < count; ++i) {
        sorted_tracks.add_item(m_tracks[order[i]]);
        sorted_keys.add_item(m_key_strings[order[i]]);
    }

    service_ptr_t<file_info_filter> filter =
        fb2k::service_new<file_info_filter_key>(sorted_tracks, sorted_keys);

    metadb_io_v2::get()->update_info_async(
        sorted_tracks,
        filter,
        core_api::get_main_window(),
        metadb_io_v2::op_flag_delay_ui,
        nullptr);
}
