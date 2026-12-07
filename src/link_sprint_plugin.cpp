#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <string>

#include "build_profiles.h"
#include "inline_hook.h"
#include "soh_plugin_api.h"
#include "sprint_config.h"

namespace {

using PlayerGetMovementSpeedAndYawFn =
    std::int32_t (*)(void* player, float* out_speed_target, std::int16_t* out_yaw_target, float speed_mode, void* play);
using ViewApplyPerspectiveFn = std::int32_t (*)(void* view);

link_sprint::SprintConfig g_config{};
link_sprint::ConfigHotReloadState g_reload_state{};
const link_sprint::BuildProfile* g_active_profile = nullptr;

link_sprint::InlineHookHandle g_speed_hook{};
link_sprint::InlineHookHandle g_view_hook{};
PlayerGetMovementSpeedAndYawFn g_orig_player_speed = nullptr;
ViewApplyPerspectiveFn g_orig_view_apply = nullptr;

std::uint64_t g_qpc_freq = 1;
std::uint64_t g_last_player_tick_qpc = 0;
std::uint64_t g_last_view_tick_qpc = 0;

bool g_sprinting_now = false;
bool g_in_prerendered_room = false;
bool g_toggle_latched = false;
bool g_prev_key_down = false;
float g_current_fov_offset = 0.0f;

std::wstring g_log_path;
std::mutex g_log_mutex;

void LogLine(void (*loader_log)(const wchar_t*), const std::wstring& message) {
    const std::wstring prefixed = L"[LinkSprint] " + message;
    if (loader_log) {
        loader_log(prefixed.c_str());
    }
    if (!g_config.log_to_file || g_log_path.empty()) {
        return;
    }
    std::lock_guard<std::mutex> lock(g_log_mutex);
    std::ofstream out(std::filesystem::path(g_log_path), std::ios::app);
    if (out.is_open()) {
        int needed = WideCharToMultiByte(CP_UTF8, 0, prefixed.c_str(), -1, nullptr, 0, nullptr, nullptr);
        if (needed > 1) {
            std::string utf8(static_cast<std::size_t>(needed - 1), '\0');
            WideCharToMultiByte(CP_UTF8, 0, prefixed.c_str(), -1, utf8.data(), needed, nullptr, nullptr);
            out << utf8 << '\n';
        }
    }
}

bool IsGameWindowFocused() {
    HWND fg = GetForegroundWindow();
    if (!fg) {
        return false;
    }
    DWORD fg_pid = 0;
    GetWindowThreadProcessId(fg, &fg_pid);
    return fg_pid == GetCurrentProcessId();
}

std::uint64_t NowQpc() {
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return static_cast<std::uint64_t>(now.QuadPart);
}

void RegisterLoadedModName(const wchar_t* mod_name) {
    if (!mod_name || mod_name[0] == L'\0') {
        return;
    }
    const DWORD needed = GetEnvironmentVariableW(L"SOH_MODLOADER_MODS", nullptr, 0);
    std::wstring nomes;
    if (needed > 1) {
        nomes.resize(needed - 1);
        const DWORD written = GetEnvironmentVariableW(L"SOH_MODLOADER_MODS", nomes.data(), needed);
        nomes.resize(written);
    }
    if (!nomes.empty()) {
        nomes += L";";
    }
    nomes += mod_name;
    SetEnvironmentVariableW(L"SOH_MODLOADER_MODS", nomes.c_str());
}

bool IsPrerenderedRoom(const void* play) {
    if (!play || !g_active_profile) {
        return false;
    }
    const auto* mesh_header = *reinterpret_cast<const std::uint8_t* const*>(
        reinterpret_cast<const std::uint8_t*>(play) + g_active_profile->play_cur_room_mesh_header_offset);
    if (!mesh_header) {
        return false;
    }
    return *mesh_header == 1;
}

std::int32_t Hook_Player_GetMovementSpeedAndYaw(void* player,
                                                  float* out_speed_target,
                                                  std::int16_t* out_yaw_target,
                                                  float speed_mode,
                                                  void* play) {
    const std::uint64_t now = NowQpc();
    g_last_player_tick_qpc = now;
    g_in_prerendered_room = IsPrerenderedRoom(play);

    if (link_sprint::MaybeHotReloadConfig(g_reload_state, g_config, g_qpc_freq)) {
        LogLine(nullptr, L"Configuracao recarregada de LinkSprint.ini");
    }

    const std::int32_t ret = g_orig_player_speed(player, out_speed_target, out_yaw_target, speed_mode, play);

    const bool focused = IsGameWindowFocused();
    const bool key_down = focused && ((GetAsyncKeyState(g_config.sprint_vk) & 0x8000) != 0);

    if (g_config.toggle_mode) {
        if (key_down && !g_prev_key_down) {
            g_toggle_latched = !g_toggle_latched;
        }
    } else {
        g_toggle_latched = key_down;
    }
    g_prev_key_down = key_down;

    const bool can_sprint = g_config.enabled && (ret != 0) && (out_speed_target != nullptr) &&
                            (*out_speed_target > g_config.min_move_speed);

    if (!can_sprint && g_config.toggle_mode && (ret == 0 || !out_speed_target || *out_speed_target <= 0.05f)) {
        g_toggle_latched = false;
    }

    if (can_sprint && g_toggle_latched) {
        *out_speed_target *= g_config.speed_multiplier;
        g_sprinting_now = true;
    } else {
        g_sprinting_now = false;
    }

    return ret;
}

std::int32_t Hook_View_ApplyPerspective(void* view) {
    const std::uint64_t now = NowQpc();
    float dt = 0.0f;
    if (g_last_view_tick_qpc != 0 && g_qpc_freq > 0) {
        dt = static_cast<float>(static_cast<double>(now - g_last_view_tick_qpc) /
                                static_cast<double>(g_qpc_freq));
        dt = std::clamp(dt, 0.0f, 0.1f);
    }
    g_last_view_tick_qpc = now;

    const bool player_recently_active =
        (g_last_player_tick_qpc != 0) && ((now - g_last_player_tick_qpc) < (g_qpc_freq / 6));

    const bool blocked_by_prerendered = g_config.disable_fov_in_prerendered && g_in_prerendered_room;
    if (blocked_by_prerendered) {
        g_current_fov_offset = 0.0f;
        return g_orig_view_apply(view);
    }

    const bool want_fov = g_config.enabled && g_config.fov_enabled && player_recently_active && g_sprinting_now;
    const float target_offset = want_fov ? g_config.fov_boost : 0.0f;
    const float rate = want_fov ? g_config.fov_enter_speed : g_config.fov_exit_speed;

    if (dt > 0.0f) {
        const float alpha = 1.0f - std::exp(-rate * dt);
        g_current_fov_offset += (target_offset - g_current_fov_offset) * alpha;
        if (std::fabs(target_offset - g_current_fov_offset) < 0.005f) {
            g_current_fov_offset = target_offset;
        }
    }

    if (!view || !g_active_profile) {
        return g_orig_view_apply(view);
    }

    auto* fovy_ptr = reinterpret_cast<float*>(
        reinterpret_cast<std::uint8_t*>(view) + g_active_profile->view_fovy_offset);
    const float orig_fovy = *fovy_ptr;
    bool modified = false;

    if (orig_fovy >= 15.0f && orig_fovy <= 120.0f && std::fabs(g_current_fov_offset) > 0.001f) {
        const float max_fov = std::max(orig_fovy, g_config.fov_max);
        *fovy_ptr = std::clamp(orig_fovy + g_current_fov_offset, 15.0f, max_fov);
        modified = true;
    }

    const std::int32_t result = g_orig_view_apply(view);
    if (modified) {
        *fovy_ptr = orig_fovy;
    }
    return result;
}

} // namespace

extern "C" __declspec(dllexport) bool SohPluginInitialize(const SohPluginContext* context) {
    if (!context || context->api_version != SOH_PLUGIN_API_VERSION || !context->game_directory) {
        return false;
    }

    LARGE_INTEGER freq{};
    QueryPerformanceFrequency(&freq);
    g_qpc_freq = freq.QuadPart > 0 ? static_cast<std::uint64_t>(freq.QuadPart) : 1;

    const std::wstring game_dir(context->game_directory);
    const std::wstring ini_path = (std::filesystem::path(game_dir) / L"LinkSprint.ini").wstring();
    g_log_path = (std::filesystem::path(game_dir) / L"LinkSprint.log").wstring();

    link_sprint::WriteDefaultConfigIfMissing(ini_path);
    link_sprint::LoadConfigFromFile(ini_path, g_config);

    g_reload_state.path = ini_path;
    WIN32_FILE_ATTRIBUTE_DATA attrs{};
    if (GetFileAttributesExW(ini_path.c_str(), GetFileExInfoStandard, &attrs)) {
        g_reload_state.last_write_time = attrs.ftLastWriteTime;
        g_reload_state.has_timestamp = true;
    }

    if (g_config.log_to_file) {
        std::ofstream clear_log(std::filesystem::path(g_log_path), std::ios::trunc);
    }

    HMODULE exe_mod = GetModuleHandleW(nullptr);
    const link_sprint::ModulePeInfo pe = link_sprint::ReadModulePeInfo(exe_mod);
    if (!pe.valid) {
        LogLine(context->log, L"Falha ao ler cabecalho PE de soh.exe.");
        return false;
    }

    g_active_profile = link_sprint::FindMatchingProfile(pe.time_date_stamp, pe.size_of_image);
    if (!g_active_profile) {
        std::wostringstream msg;
        msg << L"Versao de soh.exe nao suportada (TimeDateStamp=0x" << std::hex << pe.time_date_stamp
            << L", SizeOfImage=0x" << pe.size_of_image << L").";
        LogLine(context->log, msg.str());
        return false;
    }

    auto* speed_target = reinterpret_cast<void*>(
        pe.image_base + g_active_profile->player_get_movement_speed_and_yaw.rva);
    auto* view_target = reinterpret_cast<void*>(
        pe.image_base + g_active_profile->view_apply_perspective.rva);

    void* speed_trampoline = nullptr;
    if (!link_sprint::InstallInlineHook(
            speed_target,
            g_active_profile->player_get_movement_speed_and_yaw.prologue,
            g_active_profile->player_get_movement_speed_and_yaw.prologue_len,
            reinterpret_cast<void*>(&Hook_Player_GetMovementSpeedAndYaw),
            &speed_trampoline,
            &g_speed_hook)) {
        LogLine(context->log, L"Falha ao instalar hook em Player_GetMovementSpeedAndYaw.");
        return false;
    }
    g_orig_player_speed = reinterpret_cast<PlayerGetMovementSpeedAndYawFn>(speed_trampoline);

    void* view_trampoline = nullptr;
    if (!link_sprint::InstallInlineHook(
            view_target,
            g_active_profile->view_apply_perspective.prologue,
            g_active_profile->view_apply_perspective.prologue_len,
            reinterpret_cast<void*>(&Hook_View_ApplyPerspective),
            &view_trampoline,
            &g_view_hook)) {
        link_sprint::RemoveInlineHook(g_speed_hook);
        g_orig_player_speed = nullptr;
        LogLine(context->log, L"Falha ao instalar hook em View_ApplyPerspective.");
        return false;
    }
    g_orig_view_apply = reinterpret_cast<ViewApplyPerspectiveFn>(view_trampoline);

    RegisterLoadedModName(L"LinkSprint");

    std::wostringstream ok_msg;
    ok_msg << L"Carregado para " << g_active_profile->name
           << L" | speed_multiplier=" << std::fixed << std::setprecision(2) << g_config.speed_multiplier
           << L" | fov_boost=" << std::setprecision(1) << g_config.fov_boost
           << L" | vk=0x" << std::hex << g_config.sprint_vk;
    LogLine(context->log, ok_msg.str());
    return true;
}

extern "C" __declspec(dllexport) void SohPluginShutdown() {
    link_sprint::RemoveInlineHook(g_view_hook);
    link_sprint::RemoveInlineHook(g_speed_hook);
    g_orig_view_apply = nullptr;
    g_orig_player_speed = nullptr;
    g_active_profile = nullptr;
}
