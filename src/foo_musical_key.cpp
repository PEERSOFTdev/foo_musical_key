#include "stdafx.h"

DECLARE_COMPONENT_VERSION(
    "Musical Key Analyser",
    "1.1.2",
    "Detects the musical key of selected tracks using libkeyfinder\n"
    "and writes the result to the foobar2000 metadata database.\n"
    "Optionally writes the key tag directly into the audio file.\n\n"
    "v1.1: Manual key detection via MIDI keyboard piano dialog.\n"
    "v1.1.1: Louder chords (octave 4+5), NVDA live announce, 1.4-octave rows.\n"
    "v1.1.2: Fix NVDA accessibility: proactive announcement via EVENT_SYSTEM_ALERT.\n\n"
    "Uses libkeyfinder (https://github.com/mixxxdj/libkeyfinder)\n"
    "Copyright (C) 2011-2024 The Mixxx Project\n"
    "Licensed under the GNU General Public License v3.\n\n"
    "Component build: " __DATE__
);

VALIDATE_COMPONENT_FILENAME("foo_musical_key.dll");
