#pragma once

#include <windows.h>

#include <cstdint>
#include <string>

namespace link_sprint {

struct SprintConfig {
    bool enabled = true;
    int sprint_vk = VK_SHIFT;
    bool toggle_mode = false;
    float speed_multiplier = 1.20f;
    bool fov_enabled = true;
    bool disable_fov_in_prerendered = true;
    float fov_boost = 15.0f;
    float fov_max = 120.0f;
    float fov_enter_speed = 10.0f;
    float fov_exit_speed = 8.0f;
    float min_move_speed = 0.5f;
    bool epona_fov_enabled = true;
    float epona_fov_boost = 15.0f;
    float epona_min_speed = 5.0f;
    bool hot_reload = true;
    bool log_to_file = false;
};

struct ConfigHotReloadState {
    std::wstring path;
    FILETIME last_write_time{};
    bool has_timestamp = false;
    std::uint64_t last_check_qpc = 0;
};

int ParseVirtualKeyName(const std::string& text, int fallback_vk);
std::string FormatVirtualKeyName(int vk);
bool WriteDefaultConfigIfMissing(const std::wstring& path);
bool LoadConfigFromFile(const std::wstring& path, SprintConfig& out_config);
bool SaveConfigToFile(const std::wstring& path, const SprintConfig& config);
bool MaybeHotReloadConfig(ConfigHotReloadState& state, SprintConfig& config, std::uint64_t qpc_freq);

} // namespace link_sprint
