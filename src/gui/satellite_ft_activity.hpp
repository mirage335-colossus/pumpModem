#pragma once
#include <string_view>

namespace datapump::gui {

// Completed FT4 contacts per reported run, rounded to tenths. Qualitative
// labels cover sparse/irregular service. Never infer zero from missing data.
// Samples and limits: _ref/satellite/Astra-6.3/ft-pass-popularity.md
inline constexpr std::string_view public_ft_activity(int norad) {
    switch(norad) {
    case 44909:return "13";   // RS-44, 402 / 31
    case 43803:return "1.5";  // JO-97, 22 / 15
    case 43700:return "197";  // QO-100, 788 / 4 (GEO)
    case 7530:return "Low";   // AO-7 A/B
    case 39444:return "Rare"; // AO-73
    case 44881:return "V low"; // TO-108, interrupted operation
    case 24278: // FO-29 SSB/CW
    case 62391: // LASARsat CW
    case 27607: // SO-50 FM
    case 25544: // ISS voice/packet
    case 59112: // SONATE-2 APRS
    case 101098:return "—"; // AO-129 CCSDS
    default:return "?";
    }
}
}
