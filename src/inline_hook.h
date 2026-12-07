#pragma once

#include <cstddef>
#include <cstdint>

namespace link_sprint {

struct InlineHookHandle {
    void* target = nullptr;
    void* trampoline = nullptr;
    std::uint8_t original_bytes[32]{};
    std::size_t stolen_len = 0;
    bool installed = false;
};

bool InstallInlineHook(void* target,
                       const std::uint8_t* expected_prologue,
                       std::size_t stolen_len,
                       void* detour,
                       void** out_trampoline,
                       InlineHookHandle* out_handle);

bool RemoveInlineHook(InlineHookHandle& handle);

} // namespace link_sprint
