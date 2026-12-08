#include <windows.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "build_profiles.h"
#include "inline_hook.h"
#include "sprint_config.h"

namespace {

int g_failures = 0;

void Check(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "[FAIL] " << msg << '\n';
        ++g_failures;
    } else {
        std::cout << "[PASS] " << msg << '\n';
    }
}

using DummySpeedFn = std::int32_t (*)(void*, float*, std::int16_t*, float, void*);
using DummyViewFn = std::int32_t (*)(void*);

DummySpeedFn g_trampoline_speed = nullptr;
DummyViewFn g_trampoline_view = nullptr;

volatile std::uint64_t g_dummy_sink = 0;

__declspec(noinline) std::int32_t DummyPlayerSpeed(void* player,
                                                  float* out_speed,
                                                  std::int16_t* out_yaw,
                                                  float speed_mode,
                                                  void* play) {
    volatile std::uintptr_t p1 = reinterpret_cast<std::uintptr_t>(player);
    volatile std::uintptr_t p2 = reinterpret_cast<std::uintptr_t>(play);
    volatile float sm = speed_mode;
    g_dummy_sink ^= (p1 + p2);
    if (out_speed) {
        *out_speed = 5.5f + sm;
    }
    if (out_yaw) {
        *out_yaw = 1234;
    }
    return 1;
}

__declspec(noinline) std::int32_t DetourPlayerSpeed(void* player,
                                                   float* out_speed,
                                                   std::int16_t* out_yaw,
                                                   float speed_mode,
                                                   void* play) {
    const std::int32_t ret = g_trampoline_speed(player, out_speed, out_yaw, speed_mode, play);
    if (ret != 0 && out_speed) {
        *out_speed *= 1.5f;
    }
    return ret;
}

struct DummyView {
    std::uint8_t pad[0x20]{};
    float fovy = 60.0f;
};

__declspec(noinline) std::int32_t DummyViewApply(void* view_ptr) {
    volatile std::uintptr_t vp = reinterpret_cast<std::uintptr_t>(view_ptr);
    volatile std::uintptr_t a = vp ^ 0x12345678u;
    volatile std::uintptr_t b = (a ^ 0x12345678u);
    auto* view = reinterpret_cast<DummyView*>(b);
    volatile float f1 = view->fovy;
    g_dummy_sink += static_cast<std::uint64_t>(f1);
    return static_cast<std::int32_t>(std::lround(f1));
}

__declspec(noinline) std::int32_t DetourViewApply(void* view_ptr) {
    auto* view = static_cast<DummyView*>(view_ptr);
    const float orig = view->fovy;
    view->fovy = orig + 15.0f;
    const std::int32_t res = g_trampoline_view(view_ptr);
    view->fovy = orig;
    return res;
}

bool RvaToFileOffset(const std::vector<std::uint8_t>& file_bytes,
                     std::uint32_t rva,
                     std::size_t* out_offset) {
    if (file_bytes.size() < sizeof(IMAGE_DOS_HEADER)) {
        return false;
    }
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(file_bytes.data());
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) {
        return false;
    }
    const std::size_t nt_off = static_cast<std::size_t>(dos->e_lfanew);
    if (nt_off + sizeof(IMAGE_NT_HEADERS64) > file_bytes.size()) {
        return false;
    }
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(file_bytes.data() + nt_off);
    if (nt->Signature != IMAGE_NT_SIGNATURE) {
        return false;
    }
    const auto* sections = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        const auto& sec = sections[i];
        const std::uint32_t sec_end = sec.VirtualAddress + std::max(sec.Misc.VirtualSize, sec.SizeOfRawData);
        if (rva >= sec.VirtualAddress && rva < sec_end) {
            const std::size_t off = static_cast<std::size_t>(sec.PointerToRawData) + (rva - sec.VirtualAddress);
            if (off < file_bytes.size()) {
                *out_offset = off;
                return true;
            }
        }
    }
    return false;
}

void TestConfig() {
    Check(link_sprint::ParseVirtualKeyName("Shift", 0) == VK_SHIFT, "ParseVirtualKeyName(Shift)");
    Check(link_sprint::ParseVirtualKeyName("LShift", 0) == VK_LSHIFT, "ParseVirtualKeyName(LShift)");
    Check(link_sprint::ParseVirtualKeyName("Ctrl", 0) == VK_CONTROL, "ParseVirtualKeyName(Ctrl)");
    Check(link_sprint::ParseVirtualKeyName("Mouse4", 0) == VK_XBUTTON1, "ParseVirtualKeyName(Mouse4)");
    Check(link_sprint::ParseVirtualKeyName("F5", 0) == VK_F5, "ParseVirtualKeyName(F5)");
    Check(link_sprint::ParseVirtualKeyName("z", 0) == 'Z', "ParseVirtualKeyName(z)");
    Check(link_sprint::ParseVirtualKeyName("0x10", 0) == 0x10, "ParseVirtualKeyName(0x10)");
    Check(link_sprint::FormatVirtualKeyName(VK_SHIFT) == "Shift", "FormatVirtualKeyName(VK_SHIFT)");
    Check(link_sprint::FormatVirtualKeyName(VK_XBUTTON1) == "Mouse4", "FormatVirtualKeyName(VK_XBUTTON1)");
    Check(link_sprint::FormatVirtualKeyName(VK_F5) == "F5", "FormatVirtualKeyName(VK_F5)");
    Check(link_sprint::FormatVirtualKeyName('E') == "E", "FormatVirtualKeyName('E')");
    Check(link_sprint::ParseGamepadButtonName("X", link_sprint::GamepadButton::None) ==
              link_sprint::GamepadButton::X,
          "ParseGamepadButtonName(X)");
    Check(link_sprint::ParseGamepadButtonName("lb", link_sprint::GamepadButton::None) ==
              link_sprint::GamepadButton::LB,
          "ParseGamepadButtonName(lb)");
    Check(link_sprint::FormatGamepadButtonName(link_sprint::GamepadButton::X) == "X",
          "FormatGamepadButtonName(X)");
    Check(link_sprint::FormatGamepadButtonName(link_sprint::GamepadButton::RT) == "RT",
          "FormatGamepadButtonName(RT)");

    const std::filesystem::path tmp_ini = std::filesystem::temp_directory_path() / "LinkSprint_test.ini";
    std::filesystem::remove(tmp_ini);

    Check(link_sprint::WriteDefaultConfigIfMissing(tmp_ini.wstring()), "WriteDefaultConfigIfMissing");
    link_sprint::SprintConfig cfg{};
    Check(link_sprint::LoadConfigFromFile(tmp_ini.wstring(), cfg), "LoadConfigFromFile default");
    Check(cfg.enabled && cfg.sprint_vk == VK_SHIFT && !cfg.toggle_mode, "Default sprint_vk=VK_SHIFT hold");
    Check(cfg.gamepad_sprint_enabled && cfg.gamepad_sprint_button == link_sprint::GamepadButton::X &&
              cfg.roll_then_sprint,
          "Default gamepad X + roll_then_sprint=true");
    Check(std::fabs(cfg.speed_multiplier - 1.20f) < 0.001f, "Default speed_multiplier=1.20");
    Check(cfg.fov_enabled && cfg.disable_fov_in_prerendered && std::fabs(cfg.fov_boost - 15.0f) < 0.001f,
          "Default fov_boost=15.0 and disable_fov_in_prerendered=true");
    Check(!cfg.log_to_file, "Default log_to_file=false");
    Check(cfg.epona_fov_enabled && std::fabs(cfg.epona_fov_boost - 15.0f) < 0.001f,
          "Default Epona FOV settings");

    {
        std::ofstream out(tmp_ini, std::ios::trunc);
        out << "[LinkSprint]\n"
            << "enabled = true\n"
            << "sprint_key = LShift\n"
            << "gamepad_sprint_enabled = false\n"
            << "gamepad_sprint_button = LB\n"
            << "roll_then_sprint = false\n"
            << "sprint_mode = toggle\n"
            << "speed_multiplier = 99.0\n"
            << "fov_boost = 22.5\n"
            << "disable_fov_in_prerendered = false\n"
            << "epona_fov_enabled = false\n"
            << "epona_fov_boost = 20.0\n"
            << "fov_max = 110.0\n";
    }
    Check(link_sprint::LoadConfigFromFile(tmp_ini.wstring(), cfg), "LoadConfigFromFile custom");
    Check(cfg.sprint_vk == VK_LSHIFT, "Custom sprint_key=LShift");
    Check(!cfg.gamepad_sprint_enabled && cfg.gamepad_sprint_button == link_sprint::GamepadButton::LB &&
              !cfg.roll_then_sprint,
          "Custom gamepad + roll_then_sprint settings");
    Check(cfg.toggle_mode, "Custom sprint_mode=toggle");
    Check(std::fabs(cfg.speed_multiplier - 5.00f) < 0.001f, "Clamped speed_multiplier=5.00");
    Check(std::fabs(cfg.fov_boost - 22.5f) < 0.001f, "Custom fov_boost=22.5");
    Check(!cfg.disable_fov_in_prerendered, "Custom disable_fov_in_prerendered=false");
    Check(!cfg.epona_fov_enabled && std::fabs(cfg.epona_fov_boost - 20.0f) < 0.001f,
          "Custom Epona FOV settings");
    Check(std::fabs(cfg.fov_max - 110.0f) < 0.001f, "Custom fov_max=110.0");

    cfg.speed_multiplier = 1.75f;
    cfg.sprint_vk = VK_XBUTTON2;
    cfg.log_to_file = true;
    cfg.epona_fov_enabled = true;
    cfg.epona_fov_boost = 25.0f;
    cfg.gamepad_sprint_enabled = true;
    cfg.gamepad_sprint_button = link_sprint::GamepadButton::RB;
    cfg.roll_then_sprint = true;
    Check(link_sprint::SaveConfigToFile(tmp_ini.wstring(), cfg), "SaveConfigToFile");
    link_sprint::SprintConfig roundtrip{};
    Check(link_sprint::LoadConfigFromFile(tmp_ini.wstring(), roundtrip), "LoadConfigFromFile after Save");
    Check(roundtrip.sprint_vk == VK_XBUTTON2 && std::fabs(roundtrip.speed_multiplier - 1.75f) < 0.001f &&
              roundtrip.log_to_file && roundtrip.epona_fov_enabled &&
              std::fabs(roundtrip.epona_fov_boost - 25.0f) < 0.001f &&
              roundtrip.gamepad_sprint_enabled &&
              roundtrip.gamepad_sprint_button == link_sprint::GamepadButton::RB &&
              roundtrip.roll_then_sprint,
          "SaveConfigToFile round-trip preserves settings");

    std::filesystem::remove(tmp_ini);
}

void TestInlineHook() {
    auto* speed_target = reinterpret_cast<void*>(&DummyPlayerSpeed);
    std::uint8_t speed_orig[16]{};
    std::memcpy(speed_orig, speed_target, sizeof(speed_orig));

    std::uint8_t wrong_prologue[16]{};
    std::memcpy(wrong_prologue, speed_orig, sizeof(wrong_prologue));
    wrong_prologue[0] ^= 0xFF;

    link_sprint::InlineHookHandle bad_handle{};
    void* bad_trampoline = nullptr;
    Check(!link_sprint::InstallInlineHook(speed_target, wrong_prologue, 16,
                                          reinterpret_cast<void*>(&DetourPlayerSpeed),
                                          &bad_trampoline, &bad_handle),
          "InstallInlineHook rejects mismatched prologue");

    link_sprint::InlineHookHandle speed_handle{};
    void* speed_trampoline = nullptr;
    Check(link_sprint::InstallInlineHook(speed_target, speed_orig, 16,
                                         reinterpret_cast<void*>(&DetourPlayerSpeed),
                                         &speed_trampoline, &speed_handle),
          "InstallInlineHook succeeds on 5-arg function");
    g_trampoline_speed = reinterpret_cast<DummySpeedFn>(speed_trampoline);

    float speed = 0.0f;
    std::int16_t yaw = 0;
    const std::int32_t ret = DummyPlayerSpeed(reinterpret_cast<void*>(0x1111),
                                              &speed, &yaw, 2.5f,
                                              reinterpret_cast<void*>(0x2222));
    Check(ret == 1 && yaw == 1234 && std::fabs(speed - 12.0f) < 0.001f,
          "5-arg detour preserves xmm3/5th stack arg and multiplies speed");

    Check(link_sprint::RemoveInlineHook(speed_handle), "RemoveInlineHook restores 5-arg function");
    speed = 0.0f;
    DummyPlayerSpeed(reinterpret_cast<void*>(0x1111), &speed, &yaw, 2.5f, reinterpret_cast<void*>(0x2222));
    Check(std::fabs(speed - 8.0f) < 0.001f, "Original 5-arg behavior restored after unhook");

    // Deterministic 1-arg view stub: 16 NOPs (exact stolen boundary) + movss xmm0,[rcx+20h]; cvttss2si eax,xmm0; ret
    const std::uint8_t view_stub_code[] = {
        0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90,
        0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90,
        0xF3, 0x0F, 0x10, 0x41, 0x20,
        0xF3, 0x0F, 0x2C, 0xC0,
        0xC3,
    };
    auto* view_target = static_cast<std::uint8_t*>(
        VirtualAlloc(nullptr, sizeof(view_stub_code), MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    Check(view_target != nullptr, "Allocate deterministic view stub");
    std::memcpy(view_target, view_stub_code, sizeof(view_stub_code));
    FlushInstructionCache(GetCurrentProcess(), view_target, sizeof(view_stub_code));

    link_sprint::InlineHookHandle view_handle{};
    void* view_trampoline = nullptr;
    Check(link_sprint::InstallInlineHook(view_target, view_stub_code, 16,
                                         reinterpret_cast<void*>(&DetourViewApply),
                                         &view_trampoline, &view_handle),
          "InstallInlineHook succeeds on 1-arg view function");
    g_trampoline_view = reinterpret_cast<DummyViewFn>(view_trampoline);

    DummyView view{};
    view.fovy = 60.0f;
    const auto view_fn = reinterpret_cast<DummyViewFn>(view_target);
    const std::int32_t fov_seen = view_fn(&view);
    Check(fov_seen == 75 && std::fabs(view.fovy - 60.0f) < 0.001f,
          "View detour applies temporary FOV boost and restores fovy");
    Check(link_sprint::RemoveInlineHook(view_handle), "RemoveInlineHook restores view function");
    Check(view_fn(&view) == 60, "Original view stub behavior restored after unhook");
    VirtualFree(view_target, 0, MEM_RELEASE);
}

void TestReferenceBinary(const std::wstring& exe_path, const wchar_t* expected_name) {
    std::ifstream in(std::filesystem::path(exe_path), std::ios::binary | std::ios::ate);
    if (!in.is_open()) {
        std::wcerr << L"[FAIL] Could not open reference exe: " << exe_path << L'\n';
        ++g_failures;
        return;
    }
    const auto sz = static_cast<std::size_t>(in.tellg());
    in.seekg(0);
    std::vector<std::uint8_t> bytes(sz);
    in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(sz));

    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(bytes.data());
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(bytes.data() + dos->e_lfanew);
    const std::uint32_t ts = nt->FileHeader.TimeDateStamp;
    const std::uint32_t img_sz = nt->OptionalHeader.SizeOfImage;

    const auto* profile = link_sprint::FindMatchingProfile(ts, img_sz);
    Check(profile != nullptr && std::wcscmp(profile->name, expected_name) == 0,
          "FindMatchingProfile matches reference exe");
    if (!profile) {
        return;
    }

    std::size_t speed_off = 0;
    Check(RvaToFileOffset(bytes, profile->player_get_movement_speed_and_yaw.rva, &speed_off),
          "Resolve Player_GetMovementSpeedAndYaw RVA");
    Check(speed_off + profile->player_get_movement_speed_and_yaw.prologue_len <= bytes.size() &&
              std::memcmp(bytes.data() + speed_off,
                          profile->player_get_movement_speed_and_yaw.prologue,
                          profile->player_get_movement_speed_and_yaw.prologue_len) == 0,
          "Player_GetMovementSpeedAndYaw prologue matches byte-for-byte");

    std::size_t view_off = 0;
    Check(RvaToFileOffset(bytes, profile->view_apply_perspective.rva, &view_off),
          "Resolve View_ApplyPerspective RVA");
    Check(view_off + profile->view_apply_perspective.prologue_len <= bytes.size() &&
              std::memcmp(bytes.data() + view_off,
                          profile->view_apply_perspective.prologue,
                          profile->view_apply_perspective.prologue_len) == 0,
          "View_ApplyPerspective prologue matches byte-for-byte");

    std::size_t menu_off = 0;
    Check(RvaToFileOffset(bytes, profile->menu_draw_item.rva, &menu_off),
          "Resolve MenuDrawItem RVA");
    Check(menu_off + profile->menu_draw_item.prologue_len <= bytes.size() &&
              std::memcmp(bytes.data() + menu_off,
                          profile->menu_draw_item.prologue,
                          profile->menu_draw_item.prologue_len) == 0,
          "MenuDrawItem prologue matches byte-for-byte");

    std::size_t upd_off = 0;
    Check(RvaToFileOffset(bytes, profile->player_update_common.rva, &upd_off),
          "Resolve Player_UpdateCommon RVA");
    Check(upd_off + profile->player_update_common.prologue_len <= bytes.size() &&
              std::memcmp(bytes.data() + upd_off,
                          profile->player_update_common.prologue,
                          profile->player_update_common.prologue_len) == 0,
          "Player_UpdateCommon prologue matches byte-for-byte");

    std::size_t btn_off = 0;
    Check(RvaToFileOffset(bytes, profile->draw_button_line.rva, &btn_off),
          "Resolve DrawButtonLine RVA");
    Check(btn_off + profile->draw_button_line.prologue_len <= bytes.size() &&
              std::memcmp(bytes.data() + btn_off,
                          profile->draw_button_line.prologue,
                          profile->draw_button_line.prologue_len) == 0,
          "DrawButtonLine prologue matches byte-for-byte");
}

} // namespace

int main() {
    std::cout << std::unitbuf;
    std::cerr << std::unitbuf;
    TestConfig();
    TestInlineHook();
    TestReferenceBinary(
        LR"(C:\Users\Buloque\Desktop\teste definitivo\sohOrig\soh.exe)",
        L"SoH-Dewey-Charlie-Win64");
    TestReferenceBinary(
        LR"(C:\Users\Buloque\Desktop\teste definitivo\COOP\OcarinaStoryCoop-v1.0.5-windows\soh.exe)",
        L"OcarinaStoryCoop-v1.0.5-windows");

    if (g_failures > 0) {
        std::cerr << "FAILED: " << g_failures << " check(s) failed.\n";
        return 1;
    }
    std::cout << "ALL CHECKS PASSED.\n";
    return 0;
}
