#include "stdafx.h"
#include "key_detector.h"
#include <helpers/input_helpers.h>
#include "core/chunked_analyser.h"
#include "core/key_comparison.h"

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

KeyFinder::key_t detect_key(
    metadb_handle_ptr        track,
    threaded_process_status& status,
    abort_callback&          abort)
{
    return decode_and_analyse(track, &status, abort);
}

KeyFinder::key_t detect_key_noui(
    metadb_handle_ptr track,
    abort_callback&   abort)
{
    return decode_and_analyse(track, nullptr, abort);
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
