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
    std::uint8_t prologue[16]{};
    std::size_t prologue_len = 0;
};

struct BuildProfile {
    const wchar_t* name = nullptr;
    std::uint32_t time_date_stamp = 0;
    std::uint32_t size_of_image = 0;
    HookTargetSpec player_get_movement_speed_and_yaw{};
    HookTargetSpec view_apply_perspective{};
    std::size_t view_fovy_offset = 0x20;
    std::size_t play_cur_room_mesh_header_offset = 0x20E58;
};

ModulePeInfo ReadModulePeInfo(HMODULE module);
const BuildProfile* FindMatchingProfile(std::uint32_t time_date_stamp, std::uint32_t size_of_image);
const BuildProfile* GetAllBuildProfiles(std::size_t* out_count);

} // namespace link_sprint
