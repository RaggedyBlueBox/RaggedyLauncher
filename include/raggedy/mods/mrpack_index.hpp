#pragma once

#include "raggedy/core/json.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace raggedy::mods
{
    struct MrpackFile
    {
        std::string path;
        std::string url;
        std::string sha512;
        bool optional = false;
    };

    struct MrpackIndex
    {
        std::string name;
        std::string version_id;
        std::string minecraft_version;
        std::string fabric_loader_version;
        std::vector<MrpackFile> client_files;
    };

    bool valid_mrpack_path(std::string_view path);
    bool parse_mrpack_index(const core::JsonValue& json, MrpackIndex& out, std::string& error);
}
