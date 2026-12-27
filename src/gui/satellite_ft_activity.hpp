#pragma once
#include <string_view>

namespace datapump::gui {

// Keep a self-labelled rating even when the list heading scrolls away.
// The survey only counted reported runs. Missing counts are not zeroes.
// Samples and limits: _ref/satellite/Astra-6.3/ft-pass-popularity.md
struct FtActivity {
    std::string_view rating;
    std::string_view contacts_per_run{};
};
inline constexpr FtActivity public_ft_activity(int norad) {
    switch(norad) {
    case 44909:return {"FT High","13"}; // RS-44, 402 / 31
    case 43803:return {"FT Med","1.5"}; // JO-97, 22 / 15
    case 43700:return {"FT High","197"}; // QO-100, 788 / 4 (GEO)
    case 7530:return {"FT Low"};   // AO-7 A/B
    case 39444:return {"FT Rare"}; // AO-73
    case 44881:return {"FT V Low"}; // TO-108, interrupted operation
    case 24278: // FO-29 SSB/CW
    case 62391: // LASARsat CW
    case 27607: // SO-50 FM
    case 25544: // ISS voice/packet
    case 101101: // SO-131 / UNNE-1B FM/FSK repeater
    case 59112: // SONATE-2 APRS
    case 101098:return {"FT N/A"}; // AO-129 CCSDS
    default:return {"FT ?"};
    }
}
}
