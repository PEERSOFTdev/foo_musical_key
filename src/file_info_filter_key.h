#pragma once

// file_info_filter that injects the detected key into the metadata of each track.
// If write_to_file is true the tag is also written into the audio file itself
// (handled implicitly by metadb_io_v2::update_info_async when the filter sets the tag).
class file_info_filter_key : public file_info_filter {
public:
    // tracks must be sorted (same order as the m_handles list passed to update_info_async).
    file_info_filter_key(
        metadb_handle_list_cref  tracks,
        const pfc::string_list_impl& key_strings);

    bool apply_filter(metadb_handle_ptr location, t_filestats stats, file_info& info) override;

private:
    metadb_handle_list          m_tracks;
    pfc::string_list_impl       m_keys;
    pfc::string8                m_tag_name;
};
