#pragma once
#include <SDK/cfg_var.h>
#include "key_notations.h"

// Persistent configuration settings (exported for use by other translation units)
namespace foo_musical_key {
    // Default tag name. Defined here so all TUs share one definition.
    inline constexpr char kDefaultTagName[] = "Initial Key";

    extern cfg_var_modern::cfg_string cfg_tag_name;
    extern cfg_var_modern::cfg_int    cfg_notation;
    extern cfg_var_modern::cfg_int    cfg_skip_existing;
    extern cfg_var_modern::cfg_int    cfg_auto_write;
    extern cfg_var_modern::cfg_string cfg_custom_codes;

    // Parses cfg_custom_codes (tab-delimited, 25 entries) into out[25].
    // Missing or empty entries stay as empty pfc::string8 (caller falls back to StandardFlats).
    void get_custom_codes(pfc::string8 out[25]);
}
