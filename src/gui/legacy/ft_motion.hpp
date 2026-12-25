#pragma once

#include "../scan_station.hpp"
#include "datapump/legacy/modem.hpp"
#include <array>
#include <optional>
#include <string>

namespace datapump::gui::legacy_ui {

// Relative to a short, operator-declared stationary interval. Never infer
// transmitter RF from the preset dial or treat an FT audio tone as a beacon.
class FtMotion {
public:
    using Time=std::chrono::steady_clock::time_point;
    struct Result {
        double east_m_s,north_m_s,speed_m_s,course_deg_true,uncertainty_m_s;
        double parked_drift_m_s,parked_span_s,drift_gate_m_s;
        unsigned senders;
        Time measured,expires;
        bool catalog_supported=false;
        bool operator==(const Result&) const =default;
    };
    static constexpr auto minimum=std::chrono::seconds(30),maximum=std::chrono::seconds(180);
    static constexpr double drift_factor=2.25;
    // A catalog-backed vector may replace a valid all-traffic vector only
    // when it is independently better constrained and grossly different.
    static bool catalog_can_override(const Result& ordinary,const Result& catalog);
    void begin(Time now,ScanStation site,double shift_ppm=.5,double baseband_ppm=50);
    void clear() {*this=FtMotion{};}
    bool recording() const {return state_==State::parked;}
    bool active() const {return recording()||state_==State::tracking;}
    bool advance(Time now);
    bool capture_changed(std::uint64_t segment);
    bool hold(std::uint64_t dial,Time now) const;
    bool observe(const legacy::FtxCalibration&,std::uint64_t dial,bool ft4,
                 std::int64_t slot_ms,Time measured,Time now,std::uint64_t segment=1,
                 double shift_hz=0,double sample_ppm=0,bool catalog_matched=false);
    // Withdraw one caller after a contradictory same-slot identity/grid collision.
    void exclude(std::uint32_t station);
    std::optional<Result> estimate(Time now) const;
    std::string status(Time now) const;
private:
    enum class State {idle,parked,tracking,timeout,expired,changed};
    State state_=State::idle;
    ScanStation site_{};
    Time began_{},locked_{},hold_until_{};
    double shift_ppm_=0,baseband_ppm_=0,shift_hz_=0,sample_ppm_=0;
    std::uint64_t dial_=0,segment_=0;
    bool ft4_=false,dirty_=false;
    std::int64_t slot_=0;
    struct Source {
        std::uint32_t id=0;
        std::uint16_t grid=0;
        unsigned count=0;
        Time first{},measured{},reference_at{};
        std::int64_t slot=0;
        double low=0,high=0,excursion=0,reference=0,reference_error=0,initial=0;
        double carrier=0,error=0;
        bool catalog_matched=false;
    };
    static constexpr unsigned capacity=32;
    std::array<Source,capacity> sources_{};
    unsigned size_=0;
    double parked_drift_=0,span_=0;
    struct FitTrack {
        std::optional<Result> previous,current;
        std::int64_t current_slot=0;
    };
    FitTrack ordinary_,catalog_;
    bool ordinary_baseline_valid_=false,catalog_baseline_valid_=false;
    double catalog_parked_drift_=0,catalog_span_=0;
    std::optional<Result> confirmation(const FitTrack&) const;
    bool qualified(const Source&,Time now) const;
    std::optional<Result> fit(Time now,bool baseline,bool catalog_only=false) const;
    void end(State state) {clear();state_=state;}
};

}
