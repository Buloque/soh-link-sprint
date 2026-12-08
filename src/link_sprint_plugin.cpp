#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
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

struct ImVec2 {
    float x;
    float y;
};

using PlayerGetMovementSpeedAndYawFn =
    std::int32_t (*)(void* player, float* out_speed_target, std::int16_t* out_yaw_target, float speed_mode, void* play);
using PlayerUpdateCommonFn = void (*)(void* player, void* play, void* input);
using ViewApplyPerspectiveFn = std::int32_t (*)(void* view);
using MenuDrawItem3Fn = void (*)(void* menu, void* widget, std::int32_t color);
using MenuDrawItem4Fn = void (*)(void* menu, void* widget, std::uint32_t width, std::int32_t color);
using DrawButtonLineFn =
    void (*)(void* editor, const char* button_name, std::uint8_t port, std::uint32_t bitmask, const void* color);

using ImGuiCheckboxFn = bool (*)(const char* label, bool* v);
using ImGuiSliderScalarFn = bool (*)(const char* label,
                                     int data_type,
                                     void* p_data,
                                     const void* p_min,
                                     const void* p_max,
                                     const char* format,
                                     int flags);
using ImGuiBeginComboFn = bool (*)(const char* label, const char* preview_value, int flags);
using ImGuiEndComboFn = void (*)();
using ImGuiSelectableFn = bool (*)(const char* label, bool selected, int flags, const ImVec2& size);
using ImGuiSeparatorTextFn = void (*)(const char* label);
using ImGuiSpacingFn = void (*)();
using ImGuiButtonFn = bool (*)(const char* label, const ImVec2& size);

struct ImGuiApi {
    ImGuiCheckboxFn checkbox = nullptr;
    ImGuiSliderScalarFn slider_scalar = nullptr;
    ImGuiBeginComboFn begin_combo = nullptr;
    ImGuiEndComboFn end_combo = nullptr;
    ImGuiSelectableFn selectable = nullptr;
    ImGuiSeparatorTextFn separator_text = nullptr;
    ImGuiSpacingFn spacing = nullptr;
    ImGuiButtonFn button = nullptr;
    bool ready = false;
};

link_sprint::SprintConfig g_config{};
link_sprint::ConfigHotReloadState g_reload_state{};
const link_sprint::BuildProfile* g_active_profile = nullptr;

link_sprint::InlineHookHandle g_speed_hook{};
link_sprint::InlineHookHandle g_view_hook{};
link_sprint::InlineHookHandle g_menu_hook{};
link_sprint::InlineHookHandle g_player_update_hook{};
link_sprint::InlineHookHandle g_draw_button_line_hook{};
PlayerGetMovementSpeedAndYawFn g_orig_player_speed = nullptr;
PlayerUpdateCommonFn g_orig_player_update_common = nullptr;
ViewApplyPerspectiveFn g_orig_view_apply = nullptr;
MenuDrawItem3Fn g_orig_menu_draw_item_3 = nullptr;
MenuDrawItem4Fn g_orig_menu_draw_item_4 = nullptr;
DrawButtonLineFn g_orig_draw_button_line = nullptr;
ImGuiApi g_imgui{};

std::uintptr_t g_image_base = 0;
std::uint64_t g_qpc_freq = 1;
std::uint64_t g_last_player_tick_qpc = 0;
std::uint64_t g_last_view_tick_qpc = 0;

bool g_sprinting_now = false;
bool g_epona_running_now = false;
bool g_in_prerendered_room = false;
bool g_was_rolling = false;
bool g_roll_sprint_active = false;
bool g_toggle_latched = false;
bool g_prev_key_down = false;
float g_current_fov_offset = 0.0f;

struct RawXInputGamepad {
    std::uint16_t buttons;
    std::uint8_t left_trigger;
    std::uint8_t right_trigger;
    std::int16_t thumb_lx;
    std::int16_t thumb_ly;
    std::int16_t thumb_rx;
    std::int16_t thumb_ry;
};

struct RawXInputState {
    std::uint32_t packet_number;
    RawXInputGamepad gamepad;
};

using XInputGetStateFn = std::uint32_t(WINAPI*)(std::uint32_t dwUserIndex, RawXInputState* pState);
XInputGetStateFn g_xinput_get_state = nullptr;
HMODULE g_xinput_module = nullptr;

void InitXInput() {
    if (g_xinput_get_state) {
        return;
    }
    g_xinput_module = LoadLibraryW(L"xinput1_4.dll");
    if (!g_xinput_module) {
        g_xinput_module = LoadLibraryW(L"xinput9_1_0.dll");
    }
    if (g_xinput_module) {
        g_xinput_get_state = reinterpret_cast<XInputGetStateFn>(
            GetProcAddress(g_xinput_module, "XInputGetState"));
    }
}

bool IsGamepadButtonPressed(link_sprint::GamepadButton button) {
    if (!g_xinput_get_state || button == link_sprint::GamepadButton::None) {
        return false;
    }
    for (std::uint32_t user = 0; user < 4; ++user) {
        RawXInputState state{};
        if (g_xinput_get_state(user, &state) != ERROR_SUCCESS) {
            continue;
        }
        const std::uint16_t btns = state.gamepad.buttons;
        switch (button) {
            case link_sprint::GamepadButton::X: if (btns & 0x4000u) return true; break;
            case link_sprint::GamepadButton::Y: if (btns & 0x8000u) return true; break;
            case link_sprint::GamepadButton::A: if (btns & 0x1000u) return true; break;
            case link_sprint::GamepadButton::B: if (btns & 0x2000u) return true; break;
            case link_sprint::GamepadButton::LB: if (btns & 0x0100u) return true; break;
            case link_sprint::GamepadButton::RB: if (btns & 0x0200u) return true; break;
            case link_sprint::GamepadButton::LT: if (state.gamepad.left_trigger > 80) return true; break;
            case link_sprint::GamepadButton::RT: if (state.gamepad.right_trigger > 80) return true; break;
            case link_sprint::GamepadButton::L3: if (btns & 0x0040u) return true; break;
            case link_sprint::GamepadButton::R3: if (btns & 0x0080u) return true; break;
            case link_sprint::GamepadButton::Back: if (btns & 0x0020u) return true; break;
            case link_sprint::GamepadButton::Start: if (btns & 0x0010u) return true; break;
            case link_sprint::GamepadButton::DPadUp: if (btns & 0x0001u) return true; break;
            case link_sprint::GamepadButton::DPadDown: if (btns & 0x0002u) return true; break;
            case link_sprint::GamepadButton::DPadLeft: if (btns & 0x0004u) return true; break;
            case link_sprint::GamepadButton::DPadRight: if (btns & 0x0008u) return true; break;
            default: break;
        }
    }
    return false;
}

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

void Hook_Player_UpdateCommon(void* player, void* play, void* input) {
    g_orig_player_update_common(player, play, input);

    const std::uint64_t now = NowQpc();
    g_last_player_tick_qpc = now;
    g_in_prerendered_room = IsPrerenderedRoom(play);

    if (link_sprint::MaybeHotReloadConfig(g_reload_state, g_config, g_qpc_freq)) {
        LogLine(nullptr, L"Configuracao recarregada de LinkSprint.ini");
    }

    bool epona_running = false;
    bool riding_horse = false;
    if (player && g_active_profile) {
        const auto* ride_actor = *reinterpret_cast<const std::uint8_t* const*>(
            reinterpret_cast<const std::uint8_t*>(player) + g_active_profile->player_ride_actor_offset);
        if (ride_actor) {
            constexpr std::int16_t kActorEnHorseId = 0x0014;
            const std::int16_t actor_id = *reinterpret_cast<const std::int16_t*>(ride_actor);
            if (actor_id == kActorEnHorseId) {
                riding_horse = true;
                constexpr std::uint32_t kEnHorseBoostFlag = 0x1u;
                const std::uint32_t horse_flags = *reinterpret_cast<const std::uint32_t*>(
                    ride_actor + g_active_profile->enhorse_state_flags_offset);
                epona_running = (horse_flags & kEnHorseBoostFlag) != 0;
                g_sprinting_now = false;
            }
        }
        if (riding_horse) {
            g_was_rolling = false;
            g_roll_sprint_active = false;
        } else if (g_active_profile->player_action_roll_rva != 0 && g_image_base != 0) {
            constexpr std::uint32_t kBtnA = 0x8000u;
            const bool roll_btn_held =
                (input != nullptr) && ((*reinterpret_cast<const std::uint32_t*>(input) & kBtnA) != 0);
            const std::uintptr_t action_fn = *reinterpret_cast<const std::uintptr_t*>(
                reinterpret_cast<const std::uint8_t*>(player) + g_active_profile->player_action_func_offset);
            const bool is_rolling = (action_fn == g_image_base + g_active_profile->player_action_roll_rva);
            if (is_rolling) {
                g_was_rolling = true;
            } else {
                if (g_was_rolling) {
                    g_was_rolling = false;
                    if (g_config.roll_then_sprint) {
                        g_roll_sprint_active = g_config.toggle_mode ? true : roll_btn_held;
                    }
                }
                if (g_roll_sprint_active && !g_config.toggle_mode && !roll_btn_held) {
                    g_roll_sprint_active = false;
                }
            }
        }
    }
    g_epona_running_now = epona_running;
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
    const bool kb_down = focused && ((GetAsyncKeyState(g_config.sprint_vk) & 0x8000) != 0);
    const bool pad_down =
        focused && g_config.gamepad_sprint_enabled && IsGamepadButtonPressed(g_config.gamepad_sprint_button);
    const bool key_down = kb_down || pad_down;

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

    if (!can_sprint) {
        g_roll_sprint_active = false;
        if (g_config.toggle_mode && (ret == 0 || !out_speed_target || *out_speed_target <= 0.05f)) {
            g_toggle_latched = false;
        }
    } else if (!g_config.roll_then_sprint) {
        g_roll_sprint_active = false;
    }

    if (can_sprint && (g_toggle_latched || g_roll_sprint_active)) {
        *out_speed_target *= g_config.speed_multiplier;
        g_sprinting_now = true;
    } else {
        g_sprinting_now = false;
    }

    return ret;
}

void SyncReloadTimestamp() {
    if (g_reload_state.path.empty()) {
        return;
    }
    WIN32_FILE_ATTRIBUTE_DATA attrs{};
    if (GetFileAttributesExW(g_reload_state.path.c_str(), GetFileExInfoStandard, &attrs)) {
        g_reload_state.last_write_time = attrs.ftLastWriteTime;
        g_reload_state.has_timestamp = true;
    }
}

bool DrawGamepadControlsWidgets() {
    if (!g_imgui.ready) {
        return false;
    }
    bool changed = false;

    changed |= g_imgui.checkbox("Correr no Controle##ls", &g_config.gamepad_sprint_enabled);

    struct GamepadPreset {
        const char* label;
        link_sprint::GamepadButton btn;
    };
    static constexpr GamepadPreset kGamepadPresets[] = {
        {"None", link_sprint::GamepadButton::None},         {"X", link_sprint::GamepadButton::X},
        {"Y", link_sprint::GamepadButton::Y},               {"A", link_sprint::GamepadButton::A},
        {"B", link_sprint::GamepadButton::B},               {"LB", link_sprint::GamepadButton::LB},
        {"RB", link_sprint::GamepadButton::RB},             {"LT", link_sprint::GamepadButton::LT},
        {"RT", link_sprint::GamepadButton::RT},             {"L3", link_sprint::GamepadButton::L3},
        {"R3", link_sprint::GamepadButton::R3},             {"Back", link_sprint::GamepadButton::Back},
        {"Start", link_sprint::GamepadButton::Start},       {"DPadUp", link_sprint::GamepadButton::DPadUp},
        {"DPadDown", link_sprint::GamepadButton::DPadDown}, {"DPadLeft", link_sprint::GamepadButton::DPadLeft},
        {"DPadRight", link_sprint::GamepadButton::DPadRight},
    };

    const std::string cur_pad = link_sprint::FormatGamepadButtonName(g_config.gamepad_sprint_button);
    if (g_imgui.begin_combo("Botao de Corrida (Controle)##ls", cur_pad.c_str(), 0)) {
        for (const auto& preset : kGamepadPresets) {
            const bool is_sel = (g_config.gamepad_sprint_button == preset.btn);
            if (g_imgui.selectable(preset.label, is_sel, 0, ImVec2{0.0f, 0.0f})) {
                g_config.gamepad_sprint_button = preset.btn;
                changed = true;
            }
        }
        g_imgui.end_combo();
    }

    changed |= g_imgui.checkbox("Rolar entao correr##ls", &g_config.roll_then_sprint);
    return changed;
}

void DrawLinkSprintEscMenuSection() {
    if (!g_imgui.ready) {
        return;
    }

    constexpr int kImGuiDataTypeFloat = 8;
    bool changed = false;

    g_imgui.spacing();
    g_imgui.separator_text("LinkSprint");

    changed |= g_imgui.checkbox("Ativar LinkSprint##ls", &g_config.enabled);

    struct KeyPreset {
        const char* label;
        int vk;
    };
    static constexpr KeyPreset kKeyPresets[] = {
        {"Shift", VK_SHIFT},       {"LShift", VK_LSHIFT},     {"RShift", VK_RSHIFT},
        {"Ctrl", VK_CONTROL},      {"LCtrl", VK_LCONTROL},    {"RCtrl", VK_RCONTROL},
        {"Alt", VK_MENU},          {"Space", VK_SPACE},       {"Tab", VK_TAB},
        {"CapsLock", VK_CAPITAL},  {"Mouse4", VK_XBUTTON1},   {"Mouse5", VK_XBUTTON2},
        {"E", 'E'},                {"Q", 'Q'},                {"F", 'F'},
        {"C", 'C'},                {"V", 'V'},                {"R", 'R'},
    };

    const std::string cur_key = link_sprint::FormatVirtualKeyName(g_config.sprint_vk);
    if (g_imgui.begin_combo("Tecla de Corrida##ls", cur_key.c_str(), 0)) {
        for (const auto& preset : kKeyPresets) {
            const bool is_sel = (g_config.sprint_vk == preset.vk);
            if (g_imgui.selectable(preset.label, is_sel, 0, ImVec2{0.0f, 0.0f})) {
                g_config.sprint_vk = preset.vk;
                changed = true;
            }
        }
        g_imgui.end_combo();
    }

    changed |= DrawGamepadControlsWidgets();

    const char* mode_preview = g_config.toggle_mode ? "Toggle (Alternar)" : "Hold (Segurar)";
    if (g_imgui.begin_combo("Modo de Corrida##ls", mode_preview, 0)) {
        if (g_imgui.selectable("Hold (Segurar)", !g_config.toggle_mode, 0, ImVec2{0.0f, 0.0f})) {
            g_config.toggle_mode = false;
            changed = true;
        }
        if (g_imgui.selectable("Toggle (Alternar)", g_config.toggle_mode, 0, ImVec2{0.0f, 0.0f})) {
            g_config.toggle_mode = true;
            changed = true;
        }
        g_imgui.end_combo();
    }

    {
        const float min_v = 0.50f;
        const float max_v = 5.00f;
        changed |= g_imgui.slider_scalar("Multiplicador de Velocidade##ls", kImGuiDataTypeFloat,
                                         &g_config.speed_multiplier, &min_v, &max_v, "%.2fx", 0);
    }

    changed |= g_imgui.checkbox("FOV Dinamico##ls", &g_config.fov_enabled);
    changed |= g_imgui.checkbox("Desativar FOV em Cenas Pre-renderizadas##ls",
                                &g_config.disable_fov_in_prerendered);

    {
        const float min_v = -30.0f;
        const float max_v = 60.0f;
        changed |= g_imgui.slider_scalar("Aumento de FOV##ls", kImGuiDataTypeFloat,
                                         &g_config.fov_boost, &min_v, &max_v, "%.1f deg", 0);
    }
    {
        const float min_v = 60.0f;
        const float max_v = 150.0f;
        changed |= g_imgui.slider_scalar("FOV Maximo##ls", kImGuiDataTypeFloat,
                                         &g_config.fov_max, &min_v, &max_v, "%.0f deg", 0);
    }
    {
        const float min_v = 0.5f;
        const float max_v = 60.0f;
        changed |= g_imgui.slider_scalar("Velocidade Entrada FOV##ls", kImGuiDataTypeFloat,
                                         &g_config.fov_enter_speed, &min_v, &max_v, "%.1f", 0);
    }
    {
        const float min_v = 0.5f;
        const float max_v = 60.0f;
        changed |= g_imgui.slider_scalar("Velocidade Saida FOV##ls", kImGuiDataTypeFloat,
                                         &g_config.fov_exit_speed, &min_v, &max_v, "%.1f", 0);
    }
    {
        const float min_v = 0.0f;
        const float max_v = 10.0f;
        changed |= g_imgui.slider_scalar("Velocidade Minima##ls", kImGuiDataTypeFloat,
                                         &g_config.min_move_speed, &min_v, &max_v, "%.2f", 0);
    }

    changed |= g_imgui.checkbox("FOV no Dash da Epona##ls", &g_config.epona_fov_enabled);
    {
        const float min_v = -30.0f;
        const float max_v = 60.0f;
        changed |= g_imgui.slider_scalar("Aumento de FOV (Dash Epona)##ls", kImGuiDataTypeFloat,
                                         &g_config.epona_fov_boost, &min_v, &max_v, "%.1f deg", 0);
    }

    changed |= g_imgui.checkbox("Recarregar INI Automatico##ls", &g_config.hot_reload);
    changed |= g_imgui.checkbox("Gravar Log em Arquivo##ls", &g_config.log_to_file);

    if (g_imgui.button && g_imgui.button("Restaurar Padroes##ls", ImVec2{0.0f, 0.0f})) {
        g_config = link_sprint::SprintConfig{};
        changed = true;
    }

    if (changed) {
        link_sprint::SaveConfigToFile(g_reload_state.path, g_config);
        SyncReloadTimestamp();
    }
}

void OnAfterMenuDrawItem(void* widget) {
    if (!widget || !g_active_profile || !g_imgui.ready) {
        return;
    }

    const char* cvar = *reinterpret_cast<const char* const*>(
        reinterpret_cast<const std::uint8_t*>(widget) + g_active_profile->widget_cvar_offset);
    if (cvar && std::strcmp(cvar, "gSettings.ImGuiScale") == 0) {
        DrawLinkSprintEscMenuSection();
    }
}

void Hook_MenuDrawItem3(void* menu, void* widget, std::int32_t color) {
    g_orig_menu_draw_item_3(menu, widget, color);
    OnAfterMenuDrawItem(widget);
}

void Hook_MenuDrawItem4(void* menu, void* widget, std::uint32_t width, std::int32_t color) {
    g_orig_menu_draw_item_4(menu, widget, width, color);
    OnAfterMenuDrawItem(widget);
}

void Hook_DrawButtonLine(void* editor,
                         const char* button_name,
                         std::uint8_t port,
                         std::uint32_t bitmask,
                         const void* color) {
    g_orig_draw_button_line(editor, button_name, port, bitmask, color);

    // BTN_CRIGHT == 0x0001 is the last button ("C ->") in Controls > Buttons (Port 1 == 0).
    if (port == 0 && bitmask == 0x0001u && g_imgui.ready) {
        g_imgui.spacing();
        g_imgui.separator_text("LinkSprint (Corrida)");
        if (DrawGamepadControlsWidgets()) {
            link_sprint::SaveConfigToFile(g_reload_state.path, g_config);
            SyncReloadTimestamp();
        }
    }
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

    bool want_fov = false;
    float target_offset = 0.0f;
    if (g_config.enabled && player_recently_active) {
        if (g_config.epona_fov_enabled && g_epona_running_now) {
            want_fov = true;
            target_offset = g_config.epona_fov_boost;
        } else if (g_config.fov_enabled && g_sprinting_now) {
            want_fov = true;
            target_offset = g_config.fov_boost;
        }
    }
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
    g_image_base = pe.image_base;
    InitXInput();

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

    if (g_active_profile->player_update_common.rva != 0) {
        auto* update_target = reinterpret_cast<void*>(
            pe.image_base + g_active_profile->player_update_common.rva);
        void* update_trampoline = nullptr;
        if (link_sprint::InstallInlineHook(
                update_target,
                g_active_profile->player_update_common.prologue,
                g_active_profile->player_update_common.prologue_len,
                reinterpret_cast<void*>(&Hook_Player_UpdateCommon),
                &update_trampoline,
                &g_player_update_hook)) {
            g_orig_player_update_common = reinterpret_cast<PlayerUpdateCommonFn>(update_trampoline);
        } else {
            LogLine(context->log, L"Aviso: hook de Epona (Player_UpdateCommon) indisponivel.");
        }
    }

    if (g_active_profile->menu_draw_item.rva != 0 && g_active_profile->imgui.checkbox != 0) {
        g_imgui.checkbox = reinterpret_cast<ImGuiCheckboxFn>(pe.image_base + g_active_profile->imgui.checkbox);
        g_imgui.slider_scalar =
            reinterpret_cast<ImGuiSliderScalarFn>(pe.image_base + g_active_profile->imgui.slider_scalar);
        g_imgui.begin_combo =
            reinterpret_cast<ImGuiBeginComboFn>(pe.image_base + g_active_profile->imgui.begin_combo);
        g_imgui.end_combo = reinterpret_cast<ImGuiEndComboFn>(pe.image_base + g_active_profile->imgui.end_combo);
        g_imgui.selectable =
            reinterpret_cast<ImGuiSelectableFn>(pe.image_base + g_active_profile->imgui.selectable);
        g_imgui.separator_text =
            reinterpret_cast<ImGuiSeparatorTextFn>(pe.image_base + g_active_profile->imgui.separator_text);
        g_imgui.spacing = reinterpret_cast<ImGuiSpacingFn>(pe.image_base + g_active_profile->imgui.spacing);
        g_imgui.button = reinterpret_cast<ImGuiButtonFn>(pe.image_base + g_active_profile->imgui.button);
        g_imgui.ready = true;

        auto* menu_target = reinterpret_cast<void*>(
            pe.image_base + g_active_profile->menu_draw_item.rva);
        void* menu_detour = g_active_profile->menu_draw_item_has_width
                                ? reinterpret_cast<void*>(&Hook_MenuDrawItem4)
                                : reinterpret_cast<void*>(&Hook_MenuDrawItem3);
        void* menu_trampoline = nullptr;
        if (link_sprint::InstallInlineHook(
                menu_target,
                g_active_profile->menu_draw_item.prologue,
                g_active_profile->menu_draw_item.prologue_len,
                menu_detour,
                &menu_trampoline,
                &g_menu_hook)) {
            if (g_active_profile->menu_draw_item_has_width) {
                g_orig_menu_draw_item_4 = reinterpret_cast<MenuDrawItem4Fn>(menu_trampoline);
            } else {
                g_orig_menu_draw_item_3 = reinterpret_cast<MenuDrawItem3Fn>(menu_trampoline);
            }
        } else {
            g_imgui.ready = false;
            LogLine(context->log, L"Aviso: hook de menu Esc indisponivel; usando apenas LinkSprint.ini.");
        }
    }

    if (g_active_profile->draw_button_line.rva != 0 && g_imgui.ready) {
        auto* btn_target = reinterpret_cast<void*>(
            pe.image_base + g_active_profile->draw_button_line.rva);
        void* btn_trampoline = nullptr;
        if (link_sprint::InstallInlineHook(
                btn_target,
                g_active_profile->draw_button_line.prologue,
                g_active_profile->draw_button_line.prologue_len,
                reinterpret_cast<void*>(&Hook_DrawButtonLine),
                &btn_trampoline,
                &g_draw_button_line_hook)) {
            g_orig_draw_button_line = reinterpret_cast<DrawButtonLineFn>(btn_trampoline);
        } else {
            LogLine(context->log, L"Aviso: hook de Controls > Buttons indisponivel.");
        }
    }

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
    link_sprint::RemoveInlineHook(g_draw_button_line_hook);
    link_sprint::RemoveInlineHook(g_menu_hook);
    link_sprint::RemoveInlineHook(g_player_update_hook);
    link_sprint::RemoveInlineHook(g_view_hook);
    link_sprint::RemoveInlineHook(g_speed_hook);
    g_orig_draw_button_line = nullptr;
    g_orig_menu_draw_item_3 = nullptr;
    g_orig_menu_draw_item_4 = nullptr;
    g_orig_player_update_common = nullptr;
    g_orig_view_apply = nullptr;
    g_orig_player_speed = nullptr;
    g_imgui = {};
    g_active_profile = nullptr;
    g_image_base = 0;
    if (g_xinput_module) {
        FreeLibrary(g_xinput_module);
        g_xinput_module = nullptr;
        g_xinput_get_state = nullptr;
    }
}
