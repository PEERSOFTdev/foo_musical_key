// core::is_external_cue_path, which keeps CUE sheet tracks out of tag writes.
#include <doctest/doctest.h>
#include "core/cue_path.h"

using foo_musical_key::core::is_external_cue_path;

TEST_CASE("is_external_cue_path matches only a path ending in .cue, in any case") {
    CHECK(is_external_cue_path("file://C:\\Music\\album.cue"));
    CHECK(is_external_cue_path("file-relative://..\\music\\Album.CUE"));
    CHECK_FALSE(is_external_cue_path("file://C:\\Music\\album.flac"));   // embedded sheet
    CHECK_FALSE(is_external_cue_path("file://C:\\Music\\album.cue.flac"));
    CHECK_FALSE(is_external_cue_path("file://C:\\Music\\cue"));
    CHECK_FALSE(is_external_cue_path(""));
}
