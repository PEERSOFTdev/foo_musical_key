#include "stdafx.h"
#include "contextmenu.h"
#include "guids.h"
#include "key_detection_thread.h"
#include "manual_key_dialog.h"
#include "file_info_filter_key.h"
#include "preferences.h"
#include "core/cue_path.h"
#include <algorithm>

// ---------------------------------------------------------------------------
// Context menu group: "Musical Key Analyser"
// ---------------------------------------------------------------------------
static contextmenu_group_popup_factory g_ctx_group(
    guid_context_menu_group,
    contextmenu_groups::root,
    "Musical Key Analyser",
    0);

// ---------------------------------------------------------------------------
// Item 0: "Detect key"  – auto-detect, writes to foobar2000 DB only
// ---------------------------------------------------------------------------
class key_context_detect : public contextmenu_item_simple {
public:
    GUID get_parent() override { return guid_context_menu_group; }
    unsigned get_num_items() override { return 1; }

    GUID get_item_guid(unsigned idx) override {
        if (idx == 0) return guid_menu_detect_key;
        return pfc::guid_null;
    }

    void get_item_name(unsigned /*idx*/, pfc::string_base& out) override {
        out = "Detect key";
    }

    bool get_item_description(unsigned /*idx*/, pfc::string_base& out) override {
        out = "Detect the musical key of selected tracks using libkeyfinder.";
        return true;
    }

    double get_sort_priority() override { return 0; }

    void context_command(
        unsigned            idx,
        metadb_handle_list_cref tracks,
        const GUID&         /*caller*/) override
    {
        if (idx != 0) return;
        auto thread = fb2k::service_new<key_detection_thread>(tracks);
        thread->start(core_api::get_main_window());
    }
};

// ---------------------------------------------------------------------------
// Item 1: "Detect key manually…" — single-track MIDI-assisted dialog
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
        out = "Detect key manually\xE2\x80\xA6";
    }

    bool get_item_description(unsigned /*idx*/, pfc::string_base& out) override {
        out = "Play notes on your keyboard to detect the key of the selected track by ear.";
        return true;
    }

    double get_sort_priority() override { return 1; }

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

// ---------------------------------------------------------------------------
// Item 2: "Write key tag to file"
//   Reads the key already in the foobar2000 metadata DB for each selected
//   track and writes it into the audio file on disk.  Useful after either
//   automatic or manual detection.
// ---------------------------------------------------------------------------
class key_context_write_to_file : public contextmenu_item_simple {
public:
    GUID get_parent() override { return guid_context_menu_group; }
    unsigned get_num_items() override { return 1; }

    GUID get_item_guid(unsigned idx) override {
        if (idx == 0) return guid_menu_write_key_to_file;
        return pfc::guid_null;
    }

    void get_item_name(unsigned /*idx*/, pfc::string_base& out) override {
        out = "Write key tag to file";
    }

    bool get_item_description(unsigned /*idx*/, pfc::string_base& out) override {
        out = "Write the key tag already in the foobar2000 database into the audio file on disk.";
        return true;
    }

    double get_sort_priority() override { return 2; }

    void context_command(
        unsigned            idx,
        metadb_handle_list_cref tracks,
        const GUID&         /*caller*/) override
    {
        if (idx != 0) return;

        pfc::string8 tag_name = foo_musical_key::cfg_tag_name.get();
        if (tag_name.is_empty()) tag_name = foo_musical_key::kDefaultTagName;

        // Collect tracks that already have a key value in the metadata DB.
        metadb_handle_list with_key;
        pfc::string_list_impl key_strings;
        t_size cue_tracks = 0;   // with a key, but from a .cue sheet: never written
        for (t_size i = 0; i < tracks.get_count(); ++i) {
            file_info_impl info;
            if (tracks[i]->get_info(info)) {
                const char* val = info.meta_get(tag_name, 0);
                if (val && *val) {
                    if (foo_musical_key::core::is_external_cue_path(tracks[i]->get_path())) {
                        ++cue_tracks;
                        continue;
                    }
                    with_key.add_item(tracks[i]);
                    key_strings.add_item(val);
                }
            }
        }

        if (cue_tracks > 0) {
            pfc::string8 msg;
            msg << pfc::format_uint(cue_tracks)
                << (cue_tracks == 1 ? " track" : " tracks")
                << " from a .cue sheet not written: foobar2000 cannot store the key in the sheet. "
                   "The key stays in the database.";
            popup_message::g_show(msg.get_ptr(), "Musical Key Analyser", popup_message::icon_information);
            if (with_key.get_count() == 0) return;
        }

        if (with_key.get_count() == 0) {
            popup_message::g_show(
                "No key tag found in the database for the selected track(s).\n"
                "Use \"Detect key\" or \"Detect key manually...\" first.",
                "Musical Key Analyser", popup_message::icon_information);
            return;
        }

        // Sort by handle pointer (required by metadb_io_v2 and file_info_filter_key).
        const t_size count = with_key.get_count();
        pfc::array_t<t_size> order;
        order.set_size(count);
        for (t_size i = 0; i < count; ++i) order[i] = i;
        std::sort(order.get_ptr(), order.get_ptr() + count,
            [&with_key](t_size a, t_size b) { return with_key[a] < with_key[b]; });

        metadb_handle_list sorted_tracks;
        pfc::string_list_impl sorted_keys;
        for (t_size i = 0; i < count; ++i) {
            sorted_tracks.add_item(with_key[order[i]]);
            sorted_keys.add_item(key_strings[order[i]]);
        }

        service_ptr_t<file_info_filter> filter =
            fb2k::service_new<file_info_filter_key>(sorted_tracks, sorted_keys);

        metadb_io_v2::get()->update_info_async(
            sorted_tracks,
            filter,
            core_api::get_main_window(),
            metadb_io_v2::op_flag_delay_ui,
            nullptr);
    }
};

static contextmenu_item_factory_t<key_context_detect>         g_item_detect;
static contextmenu_item_factory_t<key_context_manual>         g_item_manual;
static contextmenu_item_factory_t<key_context_write_to_file>  g_item_write_to_file;
