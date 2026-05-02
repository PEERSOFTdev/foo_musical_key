#include "stdafx.h"
#include "midi_output.h"

bool MidiOutput::Open() {
    if (m_hMidi) return true;
    return midiOutOpen(&m_hMidi, MIDI_MAPPER, 0, 0, CALLBACK_NULL) == MMSYSERR_NOERROR;
}

void MidiOutput::NoteOn(int note, int velocity) {
    if (!m_hMidi || note < 0 || note > 127) return;
    midiOutShortMsg(m_hMidi,
        static_cast<DWORD>(0x90 | ((note & 0x7F) << 8) | ((velocity & 0x7F) << 16)));
}

void MidiOutput::NoteOff(int note) {
    if (!m_hMidi || note < 0 || note > 127) return;
    midiOutShortMsg(m_hMidi,
        static_cast<DWORD>(0x80 | ((note & 0x7F) << 8)));
}

void MidiOutput::AllNotesOff() {
    if (!m_hMidi) return;
    // CC 123 = All Notes Off on channel 0
    midiOutShortMsg(m_hMidi, static_cast<DWORD>(0x90 | (0x7B << 8) | (0x00 << 16)));
    // Also midiOutReset for safety (clears running status)
    midiOutReset(m_hMidi);
}

void MidiOutput::Close() {
    if (!m_hMidi) return;
    midiOutReset(m_hMidi);
    midiOutClose(m_hMidi);
    m_hMidi = nullptr;
}
