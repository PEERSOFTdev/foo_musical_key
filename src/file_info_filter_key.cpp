#include "stdafx.h"
#include "file_info_filter_key.h"
#include "preferences.h"

file_info_filter_key::file_info_filter_key(
    metadb_handle_list_cref     tracks,
    const pfc::string_list_impl& key_strings)
    : m_keys(key_strings)
{
    m_tracks.add_items(tracks);
    m_tag_name = foo_musical_key::cfg_tag_name.get();
    if (m_tag_name.is_empty())
        m_tag_name = foo_musical_key::kDefaultTagName;
}

file_info_filter_key::file_info_filter_key(
    metadb_handle_list_cref      tracks,
    const pfc::string_list_impl& key_strings,
    const char*                  tag_name)
    : m_keys(key_strings)
{
    m_tracks.add_items(tracks);
    m_tag_name = (tag_name && *tag_name) ? tag_name : foo_musical_key::kDefaultTagName;
}

bool file_info_filter_key::apply_filter(
    metadb_handle_ptr location,
    t_filestats        /*stats*/,
    file_info&         info)
{
    // Binary search for this handle in our sorted list.
    const t_size count = m_tracks.get_count();
    t_size lo = 0, hi = count;
    while (lo < hi) {
        const t_size mid = lo + (hi - lo) / 2;
        if (m_tracks[mid] == location) {
            const char* key_str = m_keys[mid];
            if (key_str && *key_str) {
                info.meta_set(m_tag_name, key_str);
                return true;
            }
            return false;
        }
        else if (m_tracks[mid] < location) {
            lo = mid + 1;
        }
        else {
            hi = mid;
        }
    }
    return false; // track not in our list
}
