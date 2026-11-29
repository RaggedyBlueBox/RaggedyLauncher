#pragma once

#include "raggedy/core/json.hpp"

#include <string>

namespace raggedy::storage
{
    // Public identifier for Raggedy Launcher's own Microsoft app registration.
    // Minecraft services approval is managed separately by Microsoft/Mojang.
    inline constexpr char default_microsoft_client_id[] = "75f78138-8e2c-4ab2-8a19-bda1a8e2a03e";
    struct Settings
    {
        int schema_version = 1;
        std::string theme = "night-sky";
        std::string microsoft_client_id = default_microsoft_client_id;
        std::string process_bridge_url;
        std::string selected_profile_id;
        bool telemetry_enabled = false;
        bool remote_files_enabled = false;
        bool performance_overwrite = true;
        int ui_fps_cap = 30;
        bool controller_prompts = true;
    };

    Settings default_settings();
    bool valid_settings(const Settings& settings);
    Settings settings_from_json(const core::JsonValue& value);
    core::JsonValue settings_to_json(const Settings& settings);
}
