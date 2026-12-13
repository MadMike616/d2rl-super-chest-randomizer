#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace Native {

// Independently reviewed read-only D2R 3.4.95032 / Loader 1.4.1 capture.
// The build name is documentation, not a runtime version gate. Every contract
// below is checked against the loaded image before mutations are staged.
struct Witness {
    const char* name;
    std::uintptr_t rva;
    std::size_t size;
    std::uint64_t hash;
};

inline constexpr std::array Witnesses{
    Witness{"ChestOperation", 0x58E2F0, 1431, 0xC99228D99C52E8EDULL},
    Witness{"ChestDropHelper", 0x5930B0, 699, 0xA496DE90CD4DCD48ULL},
    Witness{"ChestFlagsGetter", 0x4903D0, 59, 0x4ABEEAFF0C0A8F31ULL},
    Witness{"UnitModeGetter", 0x34AB60, 43, 0xBCDE6EC19007BD7AULL},
    Witness{"UnitGameGetter", 0x48FF00, 59, 0x37223442A5A76DCDULL},
    Witness{"UnitIdentityReads", 0x34B7B2, 20, 0x30F8FC1EF028FAB6ULL},
    Witness{"GameModeReader", 0x425202, 24, 0x6855608583D390CEULL},
    Witness{"DispatchPrimary", 0x59386A, 45, 0xD8632E80A5493A54ULL},
    Witness{"DispatchAlternate", 0x592C54, 47, 0xB7F03FB6C3AFD303ULL},
    Witness{"TreasureQualityBranch", 0x440F77, 106, 0xF2372D0D40A17DB3ULL},
    Witness{"QualitySelector", 0x4421B0, 1219, 0x9F6D3D8A4D685E3EULL},
    Witness{"TreasureItemCall", 0x4410B0, 28, 0xAC35EAD53168E24EULL},
    Witness{"ItemLevelForDrop", 0x43E8A0, 187, 0x74C57F46B4EF8AC5ULL},
    Witness{"ItemCreationLevel", 0x444790, 123, 0x62B96A13DAA4AD24ULL},
    Witness{"PlayerForwarding", 0x44051F, 69, 0x14F1A7C81D28DDCBULL},
};

inline constexpr std::uintptr_t QualityCallRva = 0x440FD9;
inline constexpr std::uintptr_t QualityReturnRva = 0x440FDE;
inline constexpr std::uintptr_t QualitySelectorRva = 0x4421B0;
inline constexpr std::uintptr_t ItemLevelForDropRva = 0x43E8A0;
inline constexpr std::array<std::uint8_t, 5> QualityCall{0xE8, 0xD2, 0x11, 0x00, 0x00};

inline constexpr std::uintptr_t ChestOperationRva = 0x58E2F0;
inline constexpr std::uintptr_t ChestSlotRva = 0x23A51E0;
inline constexpr std::uintptr_t ChestDropHelperRva = 0x5930B0;
inline constexpr std::uintptr_t InitialPassReturnRva = 0x58E78E;
inline constexpr std::uintptr_t RetryPassReturnRva = 0x58E7BE;
inline constexpr std::array<std::uint8_t, 18> ChestDropEntry{
    0x40, 0x55, 0x56, 0x57, 0x41, 0x56, 0x48, 0x8D, 0x6C,
    0x24, 0xC1, 0x48, 0x81, 0xEC, 0xD8, 0x00, 0x00, 0x00,
};

inline constexpr std::size_t UnitTypeOffset = 0;
inline constexpr std::size_t UnitClassOffset = 4;
inline constexpr std::size_t UnitModeOffset = 0xC;
inline constexpr std::size_t ChestFlagsOffset = 0xC8;
inline constexpr std::size_t UnitGameOffset = 0xD8;
inline constexpr std::size_t GameModeOffset = 0x101;
inline constexpr std::uint8_t OfflineGameMode = 3;
inline constexpr std::uint32_t SparklyChestClass = 397;

} // namespace Native
