#include "raggedy/mods/modrinth_pack.hpp"

#include "raggedy/core/paths.hpp"
#include "raggedy/mods/safety.hpp"

#include <algorithm>
#include <utility>

namespace raggedy::mods
{
    namespace
    {
        std::string field(const core::JsonValue& object, std::string_view key)
        {
            const auto* value = object.get(key);
            return value && value->type == core::JsonType::string ? value->string : std::string{};
        }

        bool contains(const core::JsonValue* array, std::string_view wanted)
        {
            if (!array || array->type != core::JsonType::array) return false;
            return std::any_of(array->array.begin(), array->array.end(), [wanted](const auto& value)
            {
                return value.type == core::JsonType::string && value.string == wanted;
            });
        }

        bool valid_sha512(std::string_view hash)
        {
            return hash.size() == 128 && std::all_of(hash.begin(), hash.end(), [](unsigned char c)
            {
                return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
            });
        }
    }

    bool select_modrinth_pack_release(const core::JsonValue& versions,
                                      std::string_view game_version,
                                      std::string_view loader,
                                      ModrinthPackRelease& out,
                                      std::string& error)
    {
        out = {};
        error.clear();
        if (versions.type != core::JsonType::array || game_version.empty() || loader.empty())
        {
            error = "Invalid modpack version response or selection.";
            return false;
        }
        for (const auto& version : versions.array)
        {
            if (version.type != core::JsonType::object || field(version, "version_type") != "release"
                || !contains(version.get("game_versions"), game_version) || !contains(version.get("loaders"), loader)) continue;
            const auto* files = version.get("files");
            if (!files || files->type != core::JsonType::array) continue;
            const bool has_primary = std::any_of(files->array.begin(), files->array.end(), [](const auto& file)
            {
                const auto* primary = file.type == core::JsonType::object ? file.get("primary") : nullptr;
                return primary && primary->type == core::JsonType::boolean && primary->boolean;
            });
            std::size_t index = 0;
            for (const auto& file : files->array)
            {
                const bool first_file = index++ == 0;
                if (file.type != core::JsonType::object) continue;
                const auto* primary = file.get("primary");
                const bool is_primary = primary && primary->type == core::JsonType::boolean && primary->boolean;
                if (!is_primary && (has_primary || !first_file)) continue;
                const auto* hashes = file.get("hashes");
                if (!hashes || hashes->type != core::JsonType::object) continue;
                ModrinthPackRelease candidate{field(version, "id"), field(version, "version_number"),
                    field(file, "url"), field(file, "filename"), field(*hashes, "sha512")};
                if (candidate.id.empty() || candidate.version_number.empty() || !https_url(candidate.url)
                    || !core::valid_file_name(candidate.filename) || !valid_sha512(candidate.sha512)) continue;
                if (candidate.filename.size() < 7 || candidate.filename.substr(candidate.filename.size() - 7) != ".mrpack") continue;
                out = std::move(candidate);
                return true;
            }
        }
        error = "No compatible published modpack release was found.";
        return false;
    }
}
