#pragma once

#include <windows.h>

#include <cstddef>
#include <cstdint>

namespace link_sprint {

struct ModulePeInfo {
    std::uintptr_t image_base = 0;
    std::uint32_t time_date_stamp = 0;
    std::uint32_t size_of_image = 0;
    bool valid = false;
};

struct HookTargetSpec {
    std::uint32_t rva = 0;
    std::uint8_t prologue[24]{};
    std::size_t prologue_len = 0;
};

struct ImGuiAddresses {
    std::uint32_t checkbox = 0;
    std::uint32_t slider_scalar = 0;
    std::uint32_t begin_combo = 0;
    std::uint32_t end_combo = 0;
    std::uint32_t selectable = 0;
    std::uint32_t separator_text = 0;
    std::uint32_t spacing = 0;
    std::uint32_t button = 0;
};

struct BuildProfile {
    const wchar_t* name = nullptr;
    std::uint32_t time_date_stamp = 0;
    std::uint32_t size_of_image = 0;
    HookTargetSpec player_get_movement_speed_and_yaw{};
    HookTargetSpec view_apply_perspective{};
    HookTargetSpec menu_draw_item{};
    HookTargetSpec player_update_common{};
    HookTargetSpec draw_button_line{};
    std::size_t view_fovy_offset = 0x20;
    std::size_t play_cur_room_mesh_header_offset = 0x20E58;
    std::size_t widget_cvar_offset = 0x20;
    std::size_t player_ride_actor_offset = 0x510;
    std::size_t enhorse_state_flags_offset = 0x268;
    std::size_t player_action_func_offset = 0x7E0;
    std::uint32_t player_action_roll_rva = 0;
    bool menu_draw_item_has_width = false;
    ImGuiAddresses imgui{};
};

ModulePeInfo ReadModulePeInfo(HMODULE module);
const BuildProfile* FindMatchingProfile(std::uint32_t time_date_stamp, std::uint32_t size_of_image);
const BuildProfile* GetAllBuildProfiles(std::size_t* out_count);

} // namespace link_sprint
