#pragma once
// MidiOutput — thin RAII wrapper around the Windows winmm MIDI output API.
// Include <mmsystem.h> before this header (or let this header do it).
#ifndef _MMSYSTEM_
#define WIN32_LEAN_AND_MEAN
#include <mmsystem.h>
#endif

class MidiOutput {
public:
    MidiOutput() = default;
    ~MidiOutput() { Close(); }

    // Non-copyable / non-movable (raw handle ownership)
    MidiOutput(const MidiOutput&)            = delete;
    MidiOutput& operator=(const MidiOutput&) = delete;

    // Open the default MIDI output device (MIDI_MAPPER).
    // Returns true on success.
    bool Open();

    // Send a Note On / Note Off message on channel 0.
    void NoteOn(int note, int velocity = 80);
    void NoteOff(int note);

    // Send All Notes Off (CC 123) and silence all sounding notes.
    void AllNotesOff();

    // Reset + close the device.  Safe to call multiple times.
    void Close();

    bool IsOpen() const { return m_hMidi != nullptr; }

private:
    HMIDIOUT m_hMidi = nullptr;
};
