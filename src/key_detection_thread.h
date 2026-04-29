#pragma once

// threaded_process_callback that detects musical keys for a list of tracks,
// then commits the results into the foobar2000 metadata DB.
// Set write_to_file=true to also write the key tag into the audio file on disk.
class key_detection_thread : public threaded_process_callback {
public:
    key_detection_thread(metadb_handle_list_cref tracks, bool write_to_file);

    // Kicks off the threaded process dialog. Call from the main thread.
    void start(HWND parent);

    void run(threaded_process_status& status, abort_callback& abort) override;
    void on_done(HWND wnd, bool was_aborted) override;

private:
    const metadb_handle_list      m_tracks;
    const bool                    m_write_to_file;

    // Results from run(), consumed in on_done()
    pfc::string_list_impl         m_key_strings;   // parallel to m_tracks
    size_t                        m_detected      = 0;
    size_t                        m_silence_count = 0;  // decoded OK, no tonal content
    size_t                        m_error_count   = 0;  // decode/open exception

    // For DB-only mode: hint list built in run(), committed in on_done()
    metadb_hint_list_v3::ptr      m_hint_list;
};
