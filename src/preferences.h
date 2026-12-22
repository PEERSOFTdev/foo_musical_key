#pragma once
#include <SDK/cfg_var.h>
#include "core/key_notations.h"
#include "core/custom_codes.h"

// Persistent configuration settings (exported for use by other translation units)
namespace foo_musical_key {
    // Default tag name. Defined here so all TUs share one definition.
    inline constexpr char kDefaultTagName[] = "Initial Key";

    extern cfg_string cfg_tag_name;
    extern cfg_int    cfg_notation;
    extern cfg_int    cfg_skip_existing;
    extern cfg_int    cfg_auto_write;
    extern cfg_string cfg_custom_codes;
    // Tracks analysed at once: 0 = all processor threads, the default (core::resolve_worker_count).
    extern cfg_int    cfg_analysis_threads;

    // Reads cfg_custom_codes through core::parse_custom_codes().
    // Missing or empty entries stay empty (callers fall back to Standard flats).
    core::CustomCodes get_custom_codes();
}
