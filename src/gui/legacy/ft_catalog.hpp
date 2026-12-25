#pragma once

#include <chrono>
#include <cstdint>
#include <span>

namespace datapump::gui::legacy_ui {

// Historical, coarse sender claims only. Never substitute a catalog grid
// for a missing live locator or use a callsign as proof of time or identity.
struct FtQth {
    std::uint32_t station;
    std::uint16_t grid,day; // one-based FT grid and UTC days since 1970
};
std::span<const FtQth> ft_catalog() noexcept;
enum class FtAgreement {neutral, match, conflict};
FtAgreement ft_agreement(std::uint32_t station,std::uint16_t grid,
                         std::int64_t slot_ms,bool ineligible) noexcept;

}
