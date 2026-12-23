#pragma once
#include "core/custom_codes.h"
#include "core/key_notations.h"

// threaded_process_callback that detects musical keys for a list of tracks,
// then commits the results into the foobar2000 metadata DB.
class key_detection_thread : public threaded_process_callback {
public:
    explicit key_detection_thread(metadb_handle_list_cref tracks);

    // Kicks off the threaded process dialog. Call from the main thread.
    void start(HWND parent);

    void run(threaded_process_status& status, abort_callback& abort) override;
    void on_done(HWND wnd, bool was_aborted) override;

    // How many batches have finished (on_done returned) since foobar2000
    // started. Main thread only. Lets the self-test (src/self_test.cpp) stop
    // waiting as soon as a batch is over, even when some track got no key.
    static unsigned finished_batches();

private:
    const metadb_handle_list      m_tracks;

    // Results from run(), consumed in on_done()
    size_t                        m_detected      = 0;
    size_t                        m_skipped_count = 0;  // skip_existing: tag already present
    size_t                        m_silence_count = 0;  // decoded OK, no tonal content
    size_t                        m_error_count   = 0;  // decode/open exception
    size_t                        m_memory_count  = 0;  // ran out of memory (too many at once)
    bool                          m_one_at_a_time_slow = false;  // a slow drive overrode the setting
    size_t                        m_cue_unwritten = 0;  // auto-write on: CUE sheet tracks left out of it
    size_t                        m_not_stored = 0;     // key detected, but nowhere to put it

    // Hint list built in run(), committed in on_done()
    metadb_hint_list_v3::ptr      m_hint_list;

    // Detected key strings parallel to m_tracks (empty = not detected); used for auto-write
    pfc::string_list_impl         m_key_strings;

    // Settings snapshot, taken in start() on the main thread: the settings are
    // cfg_var_legacy objects, whose strings must not be read from the worker
    // thread while the preferences page may write them. run() and on_done()
    // then use one consistent configuration for the whole batch.
    pfc::string8                       m_tag_name_snapshot;
    bool                               m_auto_write_snapshot    = false;
    bool                               m_skip_existing_snapshot = false;
    long long                          m_threads_snapshot       = 0;   // 0 = all processor threads
    KeyNotation                       m_notation_snapshot      = KeyNotation::StandardFlats;
    foo_musical_key::core::CustomCodes m_custom_codes_snapshot;
};
