#pragma once
#include <SDK/metadb_handle.h>

// Show the manual key detection dialog.
// Blocks until the user confirms (OK) or dismisses (Cancel / Escape / X).
// On OK the detected/chosen key is written to the foobar2000 metadata DB.
// Must be called from the main (UI) thread.
void ShowManualKeyDialog(HWND parent, metadb_handle_ptr track);
