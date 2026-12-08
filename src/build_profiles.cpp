#include "build_profiles.h"

#include <iterator>

namespace link_sprint {
namespace {

constexpr BuildProfile kBuildProfiles[] = {
    {
        L"SoH-Dewey-Charlie-Win64",
        0x6B160C01u,
        0x07E7D000u,
        {
            0x00CC68E0u,
            {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x80, 0xB9, 0x39, 0x08, 0x00, 0x00, 0x00, 0x4D, 0x8B, 0xD0},
            16,
        },
        {
            0x009D6AA0u,
            {0x48, 0x8B, 0xC4, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57},
            15,
        },
        {
            0x00852600u,
            {0x48, 0x8B, 0xC4, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57},
            14,
        },
        {
            0x00CDA170u,
            {0x48, 0x8B, 0xC4, 0x55, 0x56, 0x57, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0xA8, 0x28, 0xFF, 0xFF, 0xFF},
            19,
        },
        {
            0x00173D70u,
            {0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0x6C, 0x24, 0xE9},
            18,
        },
        0x20,
        0x20E58,
        0x20,
        0x510,
        0x268,
        0x7E0,
        0x00CD4C30u,
        false,
        {
            0x00FFE540u,
            0x0100D7A0u,
            0x00FFC990u,
            0x01004100u,
            0x0100C180u,
            0x0100CB50u,
            0x0100DCE0u,
            0x00FFDAF0u,
        },
    },
    {
        L"OcarinaStoryCoop-v1.0.5-windows",
        0x6AE85AC8u,
        0x02CC5000u,
        {
            0x014B16B0u,
            {0xF3, 0x0F, 0x11, 0x5C, 0x24, 0x20, 0x4C, 0x89, 0x44, 0x24, 0x18, 0x48, 0x89, 0x54, 0x24, 0x10},
            16,
        },
        {
            0x01137B10u,
            {0x48, 0x89, 0x4C, 0x24, 0x08, 0x56, 0x57, 0x48, 0x81, 0xEC, 0xB8, 0x02, 0x00, 0x00},
            14,
        },
        {
            0x00EE9EB0u,
            {0x44, 0x89, 0x4C, 0x24, 0x20, 0x44, 0x89, 0x44, 0x24, 0x18, 0x48, 0x89, 0x54, 0x24, 0x10},
            15,
        },
        {
            0x014CB0A0u,
            {0x4C, 0x89, 0x44, 0x24, 0x18, 0x48, 0x89, 0x54, 0x24, 0x10, 0x48, 0x89, 0x4C, 0x24, 0x08},
            15,
        },
        {
            0x00600710u,
            {0x44, 0x89, 0x4C, 0x24, 0x20, 0x44, 0x88, 0x44, 0x24, 0x18, 0x48, 0x89, 0x54, 0x24, 0x10},
            15,
        },
        0x20,
        0x20E58,
        0x20,
        0x520,
        0x268,
        0x7F0,
        0x014C47C0u,
        true,
        {
            0x017D5260u,
            0x017E4500u,
            0x017D3340u,
            0x017DAF10u,
            0x017E2E80u,
            0x017E3860u,
            0x017E4A50u,
            0x017D4810u,
        },
    },
};

} // namespace

ModulePeInfo ReadModulePeInfo(HMODULE module) {
    ModulePeInfo info{};
    if (!module) {
        return info;
    }

    const auto* base = reinterpret_cast<const std::uint8_t*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) {
        return info;
    }

    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        return info;
    }

    info.image_base = reinterpret_cast<std::uintptr_t>(module);
    info.time_date_stamp = nt->FileHeader.TimeDateStamp;
    info.size_of_image = nt->OptionalHeader.SizeOfImage;
    info.valid = true;
    return info;
}

const BuildProfile* FindMatchingProfile(std::uint32_t time_date_stamp, std::uint32_t size_of_image) {
    for (const auto& profile : kBuildProfiles) {
        if (profile.time_date_stamp == time_date_stamp &&
            profile.size_of_image == size_of_image) {
            return &profile;
        }
    }
    return nullptr;
}

const BuildProfile* GetAllBuildProfiles(std::size_t* out_count) {
    if (out_count) {
        *out_count = std::size(kBuildProfiles);
    }
    return kBuildProfiles;
}

} // namespace link_sprint
