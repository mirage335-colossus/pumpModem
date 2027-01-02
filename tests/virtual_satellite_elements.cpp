// Fixed 30 December 2026 AMSAT GP records for the virtual radio's dated
// two-site pass, mismatched target and aged relay checks. See docs/validation.md.
// The planner and simulated spacecraft must start from the same publication.
#include "datapump/satellite/catalog.hpp"

namespace datapump::satellite {
std::map<int, Elements> builtin_elements() {
    std::map<int, Elements> dated{
        {25544, {"1 25544U 98067A   26364.53800415  .00009054  00000-0  16600-3 0  9991",
            "2 25544  51.6326  48.2203 0006412 184.6044 175.4887 15.50065009602193",
            GeneralPerturbations{25544, 1.79863528355856e+09, 51.6326, 48.2203, 0.00064118,
                184.6044, 175.4887, 15.50065009, 0.00016599818, 9.054e-05, 0}}},
        {43803, {"1 43803U 18099AX  26364.42755032  .00019058  00000-0  48247-3 0  9995",
            "2 43803  97.3883  68.5077 0003588 289.9536  70.1323 15.39785512443763",
            GeneralPerturbations{43803, 1.798625740347648e+09, 97.3883, 68.5077, 0.00035879,
                289.9536, 70.1323, 15.39785512, 0.00048247425, 0.00019058, 0}}},
        {44909, {"1 44909U 19096E   26364.54970216  .00000008  00000-0 -15266-4 0  9999",
            "2 44909  82.5194 209.2194 0218200  45.4275 316.4409 12.79751158327469",
            GeneralPerturbations{44909, 1.798636294266624e+09, 82.5194, 209.2194, 0.02181996,
                45.4275, 316.4409, 12.79751158, -1.5265536e-05, 8e-08, 0}}},
        {59112, {"1 59112U 24043Q   26364.43484535  .00125261  00000-0  61618-3 0  9990",
            "2 59112  97.5595 170.0011 0003480 192.6177 167.5005 15.81817391158640",
            GeneralPerturbations{59112, 1.79862637063824e+09, 97.5595, 170.0011, 0.00034798,
                192.6177, 167.5005, 15.81817391, 0.00061617846, 0.00125261, 0}}},
    };
    // The GUI initializes every catalog entry, including unrelated modes.
    // Keep the dated orbits above even when the packaged predictions change.
    dated.merge(std::map<int, Elements>{
#include "../src/satellite/elements.inc"
    });
    return dated;
}
} // namespace datapump::satellite
