#include "raggedy/mods/mrpack_index.hpp"

#include "raggedy/core/paths.hpp"
#include "raggedy/mods/safety.hpp"

#include <algorithm>
#include <cctype>
#include <set>
#include <utility>

namespace raggedy::mods
{
    namespace
    {
        std::string field(const core::JsonValue& obj, std::string_view key)
        {
            const auto* v = obj.get(key);
            return v && v->type == core::JsonType::string ? v->string : std::string{};
        }

        bool is_hash(std::string_view value, std::size_t n)
        {
            return value.size() == n && std::all_of(value.begin(), value.end(), [](unsigned char c)
            {
                return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
            });
        }

        std::string lower(std::string_view value)
        {
            std::string result(value);
            std::transform(result.begin(), result.end(), result.begin(), [](unsigned char c)
            {
                return static_cast<char>(std::tolower(c));
            });
            return result;
        }
    }

    bool valid_mrpack_path(std::string_view path)
    {
        if (path.empty() || path.size() > 1024 || path.front() == '/' || path.find('\\') != std::string_view::npos) return false;
        std::size_t start = 0;
        while (start <= path.size())
        {
            const auto end = path.find('/', start);
            const auto part = path.substr(start, end == std::string_view::npos ? end : end - start);
            if (!core::valid_file_name(part) || part.back() == '.' || part.back() == ' ') return false;
            auto base = lower(part.substr(0, part.find('.')));
            if (base == "con" || base == "prn" || base == "aux" || base == "nul"
                || (base.size() == 4 && (base.substr(0, 3) == "com" || base.substr(0, 3) == "lpt")
                    && base[3] >= '1' && base[3] <= '9')) return false;
            if (end == std::string_view::npos) break;
            start = end + 1;
        }
        return true;
    }

    bool parse_mrpack_index(const core::JsonValue& json, MrpackIndex& out, std::string& error)
    {
        out = {};
        error.clear();
        const auto* format = json.get("formatVersion");
        const auto* dependencies = json.get("dependencies");
        const auto* files = json.get("files");
        if (json.type != core::JsonType::object || !format || format->type != core::JsonType::number || format->number != 1
            || field(json, "game") != "minecraft" || !dependencies || dependencies->type != core::JsonType::object
            || !files || files->type != core::JsonType::array || files->array.size() > 10000)
        {
            error = "Invalid or unsupported Modrinth modpack index.";
            return false;
        }
        MrpackIndex result;
        result.name = field(json, "name");
        result.version_id = field(json, "versionId");
        result.minecraft_version = field(*dependencies, "minecraft");
        result.fabric_loader_version = field(*dependencies, "fabric-loader");
        if (result.name.empty() || result.version_id.empty() || result.minecraft_version.empty() || result.fabric_loader_version.empty())
        {
            error = "Modpack requires a Minecraft version and Fabric loader.";
            return false;
        }
        std::set<std::string> paths;
        for (const auto& file : files->array)
        {
            if (file.type != core::JsonType::object) { error = "Invalid modpack file."; return false; }
            std::string client = "required";
            const auto* env = file.get("env");
            if (env && env->type != core::JsonType::object) { error = "Invalid modpack environment."; return false; }
            if (env && env->get("client")) client = field(*env, "client");
            if (client == "unsupported") continue;
            if (client != "required" && client != "optional") { error = "Invalid client environment."; return false; }
            MrpackFile item;
            item.path = field(file, "path");
            item.optional = client == "optional";
            const auto* hashes = file.get("hashes");
            const auto* downloads = file.get("downloads");
            if (!valid_mrpack_path(item.path) || !paths.insert(lower(item.path)).second || !hashes
                || hashes->type != core::JsonType::object || !is_hash(field(*hashes, "sha1"), 40)
                || !is_hash(field(*hashes, "sha512"), 128) || !downloads || downloads->type != core::JsonType::array)
            {
                error = "Invalid modpack file path or hashes.";
                return false;
            }
            item.sha512 = field(*hashes, "sha512");
            for (const auto& url : downloads->array)
            {
                if (url.type == core::JsonType::string && https_url(url.string)) { item.url = url.string; break; }
            }
            if (item.url.empty()) { error = "A modpack file has no HTTPS download."; return false; }
            result.client_files.push_back(std::move(item));
        }
        out = std::move(result);
        return true;
    }

    bool make_mrpack_downloads(const MrpackIndex& index, std::string_view profile_root,
                               bool include_optional, std::vector<download::DownloadRequest>& out,
                               std::string& error)
    {
        out.clear();
        error.clear();
        if (!valid_mrpack_path(profile_root))
        {
            error = "Invalid profile directory.";
            return false;
        }
        std::vector<download::DownloadRequest> result;
        std::set<std::string> paths;
        for (const auto& file : index.client_files)
        {
            if (file.optional && !include_optional) continue;
            if (!valid_mrpack_path(file.path) || !paths.insert(lower(file.path)).second
                || !is_hash(file.sha512, 128) || !https_url(file.url))
            {
                error = "Invalid modpack download.";
                return false;
            }
            result.push_back({file.url, std::string(profile_root) + "/" + file.path, {}, file.sha512});
        }
        out = std::move(result);
        return true;
    }
}
