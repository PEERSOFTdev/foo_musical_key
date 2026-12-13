// The only translation unit that defines doctest's main(); every other test
// file includes doctest.h without the implement macro.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
