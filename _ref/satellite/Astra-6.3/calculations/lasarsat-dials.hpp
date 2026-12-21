#pragma once

#include <array>

// Pinned elements and recorded dial commands from the two LASARsat excerpts.
// Command timestamps may differ from actual receiver settling times.
namespace lasarsat_replay {
inline constexpr double first=1797827064.001339, second=1797832942.999841;
inline constexpr double c=299792.458, fc=436925000.;
inline constexpr auto line1="1 62391U 24247Q   26354.52184953  .00029583  00000-0  33963-3 0  9991";
inline constexpr auto line2="2 62391  44.9688 284.6956 0008027 123.5467 236.6196 15.61534853112285";
struct Dial {double utc,hz;};
inline constexpr std::array early{
    Dial{first,436931206.},Dial{1797827070.270,436930483.},
    Dial{1797827085.276,436929500.}
};
inline constexpr std::array later{
    Dial{second,436922162.},Dial{1797832944.322,436921980.},
    Dial{1797832947.336,436921798.},Dial{1797832950.352,436921618.},
    Dial{1797832953.372,436921440.},Dial{1797832956.328,436921264.},
    Dial{1797832959.342,436921089.},Dial{1797832962.360,436920917.},
    Dial{1797832965.314,436920747.}
};
}
