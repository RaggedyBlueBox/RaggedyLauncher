#include "raggedy/mods/mrpack_archive.hpp"

#include "raggedy/mods/mrpack_index.hpp"
#include "miniz.h"

#include <algorithm>
#include <cctype>
#include <set>
#include <string_view>
#include <utility>

namespace raggedy::mods
{
    namespace
    {
        constexpr std::size_t max_archive = 128U * 1024U * 1024U;
        constexpr mz_uint64 max_entry = 64U * 1024U * 1024U;
        constexpr mz_uint64 max_total = 256U * 1024U * 1024U;
        constexpr mz_uint max_files = 10000;

        std::string folded(std::string s)
        {
            std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return s;
        }

        struct ZipGuard
        {
            mz_zip_archive archive{};
            bool opened = false;
            ~ZipGuard() { if (opened) mz_zip_reader_end(&archive); }
        };
    }

    bool read_mrpack_archive(const std::vector<std::byte>& bytes, MrpackArchive& out, std::string& error)
    {
        out = {};
        error.clear();
        if (bytes.empty() || bytes.size() > max_archive) { error = "Modpack archive size is invalid."; return false; }
        ZipGuard zip;
        if (!mz_zip_reader_init_mem(&zip.archive, bytes.data(), bytes.size(), 0))
        {
            error = "Modpack archive is not a supported ZIP.";
            return false;
        }
        zip.opened = true;
        const mz_uint count = mz_zip_reader_get_num_files(&zip.archive);
        if (count > max_files) { error = "Modpack archive contains too many files."; return false; }
        MrpackArchive result;
        mz_uint64 total = 0;
        std::set<std::string> layer_paths;
        bool have_index = false;
        for (mz_uint i = 0; i < count; ++i)
        {
            mz_zip_archive_file_stat stat{};
            if (!mz_zip_reader_file_stat(&zip.archive, i, &stat)) { error = "Invalid ZIP entry."; return false; }
            const mz_uint name_length = mz_zip_reader_get_filename(&zip.archive, i, nullptr, 0);
            if (name_length == 0 || name_length > sizeof(stat.m_filename)) { error = "ZIP entry name is too long."; return false; }
            const std::string name(stat.m_filename);
            if (stat.m_is_directory) continue;
            const bool index = name == "modrinth.index.json";
            const bool common = name.rfind("overrides/", 0) == 0;
            const bool client = name.rfind("client-overrides/", 0) == 0;
            if (!index && !common && !client) continue;
            const std::string path = index ? name : name.substr(common ? 10 : 17);
            // Reject symlinks and paths that are not portable to Windows.
            const auto unix_type = (stat.m_external_attr >> 16) & 0170000U;
            if (stat.m_is_encrypted || !stat.m_is_supported || unix_type == 0120000U || !valid_mrpack_path(path)
                || stat.m_uncomp_size > max_entry || stat.m_uncomp_size > max_total - total)
            {
                error = "Unsafe or unsupported modpack archive entry.";
                return false;
            }
            if (index && (have_index || stat.m_uncomp_size > 8U * 1024U * 1024U))
            {
                error = "Modpack index is duplicated or too large.";
                return false;
            }
            if (!index && !layer_paths.insert(std::string(client ? "client/" : "common/") + folded(path)).second)
            {
                error = "Modpack archive contains conflicting override paths.";
                return false;
            }
            total += stat.m_uncomp_size;
            std::vector<std::byte> data(static_cast<std::size_t>(stat.m_uncomp_size));
            if (!mz_zip_reader_extract_to_mem(&zip.archive, i, data.data(), data.size(), 0))
            {
                error = "Modpack archive entry could not be verified or decompressed.";
                return false;
            }
            if (index)
            {
                have_index = true;
                result.index_json.assign(reinterpret_cast<const char*>(data.data()), data.size());
            }
            else result.overrides.push_back({path, std::move(data), client});
        }
        if (!have_index) { error = "Modpack archive has no index."; return false; }
        std::stable_sort(result.overrides.begin(), result.overrides.end(), [](const auto& a, const auto& b)
        {
            return a.client_specific < b.client_specific;
        });
        out = std::move(result);
        return true;
    }
}
