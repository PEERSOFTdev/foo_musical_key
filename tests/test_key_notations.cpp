#include <doctest/doctest.h>
#include <string>
#include "key_notations.h"

// Smoke test that proves the harness compiles against the shipping header and
// libkeyfinder's key_t enum; the full notation suite follows in test step 2.
TEST_CASE("C major is written as C, 8B and 1d") {
    CHECK(std::string(key_to_string(KeyFinder::C_MAJOR, KeyNotation::StandardFlats)) == "C");
    CHECK(std::string(key_to_string(KeyFinder::C_MAJOR, KeyNotation::Camelot)) == "8B");
    CHECK(std::string(key_to_string(KeyFinder::C_MAJOR, KeyNotation::OpenKey)) == "1d");
}
