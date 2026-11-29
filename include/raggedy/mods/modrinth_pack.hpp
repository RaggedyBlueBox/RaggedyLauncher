#pragma once

#include "raggedy/core/json.hpp"

#include <string>
#include <string_view>

namespace raggedy::mods
{
    struct ModrinthPackRelease
    {
        std::string id;
        std::string version_number;
        std::string url;
        std::string filename;
        std::string sha512;
    };

    // Resolve only published release files matching both the requested game
    // version and loader. The caller fetches project versions when Play starts.
    bool select_modrinth_pack_release(const core::JsonValue& versions,
                                      std::string_view game_version,
                                      std::string_view loader,
                                      ModrinthPackRelease& out,
                                      std::string& error);
}
