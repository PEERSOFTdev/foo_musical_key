#include "stdafx.h"
#include "key_detector.h"
#include <helpers/input_helpers.h>
#include <keyfinder/keyfinder.h>
#include <keyfinder/audiodata.h>

KeyFinder::key_t detect_key(
    metadb_handle_ptr            track,
    threaded_process_status&     status,
    abort_callback&              abort)
{
    try {
        input_helper decoder;
        decoder.open(nullptr, track, input_flag_simpledecode, abort);

        KeyFinder::AudioData audio;
        audio_chunk_impl_temporary chunk;
        bool initialized = false;

        while (decoder.run(chunk, abort)) {
            if (!initialized) {
                audio.setChannels(chunk.get_channels());
                audio.setFrameRate(chunk.get_srate());
                initialized = true;
            }

            const audio_sample* data        = chunk.get_data();
            const t_uint32      frames      = chunk.get_sample_count();
            const t_uint32      channels    = chunk.get_channels();
            const unsigned int  new_samples = frames * channels;

            const unsigned int old_count = audio.getSampleCount();
            audio.addToSampleCount(new_samples);
            audio.resetIterators();
            audio.advanceWriteIterator(old_count);

            for (unsigned int i = 0; i < new_samples; ++i) {
                // Scale to match int16 range that libkeyfinder was designed for;
                // the library normalises internally so exact scale doesn't matter,
                // but matching keyfinder-cli avoids potential edge cases.
                audio.setSampleAtWriteIterator(static_cast<double>(data[i]) * 32768.0);
                audio.advanceWriteIterator();
            }
        }

        if (!initialized) {
            // Empty / unreadable track
            return KeyFinder::SILENCE;
        }

        KeyFinder::KeyFinder kf;
        return kf.keyOfAudio(audio);
    }
    catch (const std::exception&) {
        return KeyFinder::SILENCE;
    }
}
