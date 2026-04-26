#include "stdafx.h"

DECLARE_COMPONENT_VERSION(
    "Musical Key Analyser",
    "1.0.0",
    "Detects the musical key of selected tracks using libkeyfinder\n"
    "and writes the result to the foobar2000 metadata database.\n"
    "Optionally writes the key tag directly into the audio file.\n\n"
    "Uses libkeyfinder (https://github.com/mixxxdj/libkeyfinder)\n"
    "Copyright (C) 2011-2024 The Mixxx Project\n"
    "Licensed under the GNU General Public License v3.\n\n"
    "Component build: " __DATE__
);

VALIDATE_COMPONENT_FILENAME("foo_musical_key.dll");
