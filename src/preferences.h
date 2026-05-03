#pragma once
#include <SDK/cfg_var.h>
#include "key_notations.h"

// Persistent configuration settings (exported for use by other translation units)
namespace foo_musical_key {
    // Default tag name. Defined here so all TUs share one definition.
    inline constexpr char kDefaultTagName[] = "Initial Key";

    extern cfg_var_modern::cfg_string cfg_tag_name;
    extern cfg_var_modern::cfg_int    cfg_notation;
}
