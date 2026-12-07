#include "inline_hook.h"

#include <windows.h>

#include <cstring>

namespace link_sprint {
namespace {

constexpr std::size_t kAbsJumpSize = 14;

void WriteAbsJump64(std::uint8_t* dst, std::uintptr_t address) {
    // ff 25 00 00 00 00 <8-byte little-endian target>
    dst[0] = 0xFF;
    dst[1] = 0x25;
    dst[2] = 0x00;
    dst[3] = 0x00;
    dst[4] = 0x00;
    dst[5] = 0x00;
    std::memcpy(dst + 6, &address, sizeof(address));
}

} // namespace

bool InstallInlineHook(void* target,
                       const std::uint8_t* expected_prologue,
                       std::size_t stolen_len,
                       void* detour,
                       void** out_trampoline,
                       InlineHookHandle* out_handle) {
    if (!target || !expected_prologue || !detour || !out_trampoline || !out_handle) {
        return false;
    }
    if (stolen_len < kAbsJumpSize || stolen_len > sizeof(out_handle->original_bytes)) {
        return false;
    }

    if (std::memcmp(target, expected_prologue, stolen_len) != 0) {
        return false;
    }

    const std::size_t trampoline_size = stolen_len + kAbsJumpSize;
    auto* trampoline = static_cast<std::uint8_t*>(
        VirtualAlloc(nullptr, trampoline_size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!trampoline) {
        return false;
    }

    std::memcpy(trampoline, target, stolen_len);
    const std::uintptr_t resume_addr = reinterpret_cast<std::uintptr_t>(target) + stolen_len;
    WriteAbsJump64(trampoline + stolen_len, resume_addr);

    DWORD old_protect = 0;
    if (!VirtualProtect(target, stolen_len, PAGE_EXECUTE_READWRITE, &old_protect)) {
        VirtualFree(trampoline, 0, MEM_RELEASE);
        return false;
    }

    InlineHookHandle handle{};
    handle.target = target;
    handle.trampoline = trampoline;
    handle.stolen_len = stolen_len;
    std::memcpy(handle.original_bytes, target, stolen_len);

    auto* target_bytes = static_cast<std::uint8_t*>(target);
    WriteAbsJump64(target_bytes, reinterpret_cast<std::uintptr_t>(detour));
    for (std::size_t i = kAbsJumpSize; i < stolen_len; ++i) {
        target_bytes[i] = 0x90;
    }

    DWORD dummy_protect = 0;
    VirtualProtect(target, stolen_len, old_protect, &dummy_protect);
    FlushInstructionCache(GetCurrentProcess(), target, stolen_len);
    FlushInstructionCache(GetCurrentProcess(), trampoline, trampoline_size);

    handle.installed = true;
    *out_trampoline = trampoline;
    *out_handle = handle;
    return true;
}

bool RemoveInlineHook(InlineHookHandle& handle) {
    if (!handle.installed || !handle.target || handle.stolen_len == 0) {
        return false;
    }

    DWORD old_protect = 0;
    if (!VirtualProtect(handle.target, handle.stolen_len, PAGE_EXECUTE_READWRITE, &old_protect)) {
        return false;
    }

    std::memcpy(handle.target, handle.original_bytes, handle.stolen_len);

    DWORD dummy_protect = 0;
    VirtualProtect(handle.target, handle.stolen_len, old_protect, &dummy_protect);
    FlushInstructionCache(GetCurrentProcess(), handle.target, handle.stolen_len);

    if (handle.trampoline) {
        VirtualFree(handle.trampoline, 0, MEM_RELEASE);
        handle.trampoline = nullptr;
    }

    handle.installed = false;
    return true;
}

} // namespace link_sprint
