#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace raggedy::mods
{
    struct MrpackOverride
    {
        std::string path;
        std::vector<std::byte> bytes;
        bool client_specific = false;
    };

    struct MrpackArchive
    {
        std::string index_json;
        std::vector<MrpackOverride> overrides;
    };

    // Reads only the index and client overrides. It never writes files.
    bool read_mrpack_archive(const std::vector<std::byte>& bytes, MrpackArchive& out, std::string& error);
}
