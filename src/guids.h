#pragma once

// Context menu group: "Musical Key Analyser"
static constexpr GUID guid_context_menu_group =
    { 0xaa840f36, 0x8236, 0x4a7f, { 0x9d, 0x27, 0x4d, 0x0e, 0x76, 0xca, 0xec, 0x75 } };

// Context menu item: "Detect key" (write to DB only)
static constexpr GUID guid_menu_detect_key =
    { 0xefb0d751, 0x1a4e, 0x4ea3, { 0x9d, 0x22, 0x68, 0x25, 0x64, 0xe7, 0xad, 0xca } };

// Context menu item: "Detect key and write tag to file"
static constexpr GUID guid_menu_detect_write =
    { 0xe61ecd1b, 0x5090, 0x4c19, { 0x81, 0x1e, 0xeb, 0x29, 0x03, 0x6a, 0x1d, 0xe8 } };

// Preferences page
static constexpr GUID guid_preferences_page =
    { 0x1c6f5396, 0xffff, 0x4b6a, { 0xbb, 0x28, 0xad, 0x55, 0x25, 0x75, 0x71, 0x78 } };

// cfg_var: tag name (string)
static constexpr GUID guid_cfg_tag_name =
    { 0x129ca82f, 0xcca3, 0x42d9, { 0xb6, 0x45, 0xac, 0xab, 0x6f, 0x78, 0x78, 0xb5 } };

// cfg_var: key notation (int, 0=Standard flats 1=Standard sharps 2=Camelot 3=OpenKey 4=Custom)
// NOTE: values shifted in v1.2.0 (old 1=Camelot->2, old 2=OpenKey->3); migration via guid_cfg_notation_migrated
static constexpr GUID guid_cfg_notation =
    { 0x70a12eb6, 0x89c7, 0x42d1, { 0xaf, 0x85, 0x09, 0x64, 0x90, 0xbb, 0x4d, 0xe1 } };

// cfg_var: migration sentinel — set to 1 after v1.2.0 notation index migration has been applied
static constexpr GUID guid_cfg_notation_migrated =
    { 0xd4f87c12, 0x3ae5, 0x4b91, { 0x8c, 0x60, 0x17, 0xfa, 0x2e, 0x84, 0x5d, 0x39 } };

// cfg_var: set to 1 once settings that v1.2.0 stored in foobar2000 2.x's
// configStore (cfg_var_modern) have been copied into the cfg_var_legacy
// settings (HANDOFF.md 3.10)
static constexpr GUID guid_cfg_v120_imported =
    { 0x061b179e, 0x1979, 0x4847, { 0xb9, 0xa6, 0x17, 0xbd, 0x50, 0x1c, 0xca, 0x06 } };

// Context menu item: "Detect key manually"
static constexpr GUID guid_menu_detect_manual =
    { 0xb7f4c2d3, 0x9a1e, 0x4b56, { 0xaa, 0x5f, 0x12, 0x78, 0x3c, 0x4e, 0x9d, 0x01 } };

// Context menu item: "Write key tag to file"
static constexpr GUID guid_menu_write_key_to_file =
    { 0xc3a2e8f1, 0x6b04, 0x4d79, { 0x93, 0x7e, 0x25, 0x81, 0x4f, 0x0b, 0xd6, 0x22 } };

// cfg_var: skip tracks whose configured tag field is already non-empty (bool stored as int)
static constexpr GUID guid_cfg_skip_existing =
    { 0xa1b2c3d4, 0xe5f6, 0x4789, { 0xab, 0xcd, 0x01, 0x23, 0x45, 0x67, 0x89, 0xab } };

// cfg_var: automatically write tag to file after detection (bool stored as int)
static constexpr GUID guid_cfg_auto_write =
    { 0xf1e2d3c4, 0xb5a6, 0x4978, { 0x87, 0x65, 0x43, 0x21, 0xfe, 0xdc, 0xba, 0x98 } };

// cfg_var: tracks analysed at once (int; 0 = automatic). A new GUID: the
// "Analysis threads" setting of the v1.2.0 development builds was removed
// before v1.2.0 was released (commit d181b7a), so no release stored one,
// and its values meant whole tracks in memory per thread.
static constexpr GUID guid_cfg_analysis_threads =
    { 0xd69b9ac9, 0xbfd6, 0x4009, { 0xa6, 0x25, 0x8c, 0x59, 0x66, 0xe7, 0x16, 0xc2 } };

// cfg_var: custom key codes — tab-delimited string of 25 entries (key_t 0..23 + silence=index 24)
static constexpr GUID guid_cfg_custom_codes =
    { 0x3d4e5f60, 0x7182, 0x4930, { 0xa8, 0xb7, 0xc6, 0xd5, 0xe4, 0xf3, 0x02, 0x11 } };
