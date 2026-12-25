#pragma once

#include "cold_track.hpp"
#include "discovery_store.hpp"
#include <string>

namespace datapump::gui::recovery_ui {

// Only a later-checked, full six-element solution can supply an export.
// The target is a search hypothesis. It does not establish identity.
struct CheckedOrbit {
    unsigned target;
    satellite::Orbit orbit;
    double verified_utc,rms_hz,worst_hz;
    unsigned checks;
    bool separate;
    // Only the specific peak at which the surviving tracks agreed. The
    // nominal catalog downlink alone cannot recreate an observed FT tone.
    double peak_utc=0,peak_hz=0;
    bool current(double utc) const;
};
void append_checked(std::vector<CheckedOrbit>&,const Acquisition&,std::span<const unsigned> targets);

// Only locally generated ASCII names and numerical orbital fields enter
// the paired standard TLE and full precision GP KVN files. Keep station
// positions, RF observations and fit quality local.
class TleFile {
public:
    TleFile(const satellite::Orbit&,int number,bool simulation,std::string_view label);
    const std::string& text() const {return text_;}
    const std::string& precise_text() const {return precise_text_;}
    // Saves both formats at a shared timestamp/sequence. Returns the TLE path.
    std::filesystem::path save(const std::filesystem::path& root,double now) const;
private:
    int number_;
    bool simulation_;
    std::string text_,precise_text_;
};
struct ExportChoice {
    std::string key,label;
    satellite::Orbit orbit;
    double verified_utc,rms_hz,worst_hz,reference_hz;
    unsigned checks;
    int suggested_number;
    bool separate;
};
std::vector<ExportChoice> export_choices(std::span<const DiscoveryOrbit>,
    std::span<const CheckedOrbit>,bool simulation,double utc);
bool local_number_available(int number,std::span<const ExportChoice> choices,std::string_view key);
}
