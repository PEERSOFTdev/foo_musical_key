#include "stdafx.h"
#include "contextmenu.h"
#include "guids.h"
#include "key_detection_thread.h"
#include "manual_key_dialog.h"

// ---------------------------------------------------------------------------
// Context menu group: "Musical Key Analyser"
// ---------------------------------------------------------------------------
static contextmenu_group_popup_factory g_ctx_group(
    guid_context_menu_group,
    contextmenu_groups::root,
    "Musical Key Analyser",
    0);

// ---------------------------------------------------------------------------
// Helper: shared implementation for both menu items
// ---------------------------------------------------------------------------
class key_context_item : public contextmenu_item_simple {
public:
    explicit key_context_item(bool write_to_file) : m_write(write_to_file) {}

    GUID get_parent() override { return guid_context_menu_group; }

    void context_command(
        unsigned            idx,
        metadb_handle_list_cref tracks,
        const GUID&         /*caller*/) override
    {
        if (idx != 0) return;
        auto thread = fb2k::service_new<key_detection_thread>(tracks, m_write);
        thread->start(core_api::get_main_window());
    }

    bool get_item_description(unsigned /*idx*/, pfc::string_base& out) override {
        out = "Detect the musical key of selected tracks using libkeyfinder.";
        return true;
    }

private:
    const bool m_write;
};

// ---------------------------------------------------------------------------
// Item 0: "Detect key"  – writes to foobar2000 DB only
// ---------------------------------------------------------------------------
class key_context_detect : public key_context_item {
public:
    key_context_detect() : key_context_item(false) {}

    GUID get_item_guid(unsigned idx) override {
        if (idx == 0) return guid_menu_detect_key;
        return pfc::guid_null;
    }
    unsigned get_num_items() override { return 1; }
    void get_item_name(unsigned /*idx*/, pfc::string_base& out) override {
        out = "Detect key";
    }
    double get_sort_priority() override { return 0; }
};

// ---------------------------------------------------------------------------
// Item 1: "Detect key and write tag to file"  – writes to DB + in-file tag
// ---------------------------------------------------------------------------
class key_context_detect_write : public key_context_item {
public:
    key_context_detect_write() : key_context_item(true) {}

    GUID get_item_guid(unsigned idx) override {
        if (idx == 0) return guid_menu_detect_write;
        return pfc::guid_null;
    }
    unsigned get_num_items() override { return 1; }
    void get_item_name(unsigned /*idx*/, pfc::string_base& out) override {
        out = "Detect key and write tag to file";
    }
    double get_sort_priority() override { return 1; }
};

static contextmenu_item_factory_t<key_context_detect>       g_item_detect;
static contextmenu_item_factory_t<key_context_detect_write> g_item_detect_write;

// ---------------------------------------------------------------------------
// Item 2: "Detect key manually…" — single-track MIDI-assisted dialog
// ---------------------------------------------------------------------------
class key_context_manual : public contextmenu_item_simple {
public:
    GUID get_parent() override { return guid_context_menu_group; }

    unsigned get_num_items() override { return 1; }

    GUID get_item_guid(unsigned idx) override {
        if (idx == 0) return guid_menu_detect_manual;
        return pfc::guid_null;
    }

    void get_item_name(unsigned /*idx*/, pfc::string_base& out) override {
        out = "Detect key manually\u2026";
    }

    bool get_item_description(unsigned /*idx*/, pfc::string_base& out) override {
        out = "Play notes on your keyboard to detect the key of the selected track by ear.";
        return true;
    }

    double get_sort_priority() override { return 2; }

    void context_command(
        unsigned            idx,
        metadb_handle_list_cref tracks,
        const GUID&         /*caller*/) override
    {
        if (idx != 0) return;
        if (tracks.get_count() != 1) return;  // single track only
        ShowManualKeyDialog(core_api::get_main_window(), tracks[0]);
    }
};

static contextmenu_item_factory_t<key_context_manual> g_item_manual;
