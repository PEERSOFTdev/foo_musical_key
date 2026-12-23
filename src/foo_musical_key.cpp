#include "stdafx.h"

DECLARE_COMPONENT_VERSION(
    "Musical Key Analyser",
    "1.3.0",
    "Detects the musical key of selected tracks using libkeyfinder\n"
    "and writes the result to the foobar2000 metadata database.\n\n"
    "v1.3: Parallel analysis (\"Tracks analysed at once\"); much lower memory use;\n"
    "      .cue sheet tracks are never written to.\n"
    "v1.2: Standard (sharps) notation preset; Custom key codes; skip-existing-tag\n"
    "      preference; auto-write to file after detection.\n"
    "v1.1: Manual key detection via MIDI keyboard piano dialog.\n"
    "v1.1.1: Louder chords (octave 4+5), NVDA live announce, 1.4-octave rows.\n"
    "v1.1.2: Fix NVDA accessibility: proactive announcement via EVENT_SYSTEM_ALERT.\n"
    "v1.1.3: 3-item context menu (Detect / Detect manually / Write to file);\n"
    "        PEERSOFT branding; get_help_url(); K-S algorithm doc comments;\n"
    "        default tag name constant consolidated.\n\n"
    "UX reference: is_KeyFinder by ibsh (https://github.com/ibsh/is_KeyFinder)\n"
    "Notation reference: Camelot Wheel by regorxxx\n"
    "  (https://github.com/regorxxx/Camelot-Wheel-Notation)\n\n"
    "Uses libkeyfinder (https://github.com/mixxxdj/libkeyfinder)\n"
    "Copyright (C) 2011-2024 The Mixxx Project\n"
    "Licensed under the GNU General Public License v3.\n\n"
    "Component build: " __DATE__
);

VALIDATE_COMPONENT_FILENAME("foo_musical_key.dll");
