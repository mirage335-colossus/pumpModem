#include "observation.hpp"

#include "datapump/satellite/beacon_acquisition.hpp"
#include "datapump/satellite/detector.hpp"
#include "datapump/tunnel/mission.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <utility>

namespace datapump::gui::tunnel_ui {
namespace {
constexpr int sample_rate = 48000;
constexpr double visit_seconds = 24.;
constexpr double audio_center_hz = 1500.;
constexpr double light_km_s = 299792.458;

bool valid_site(satellite::Site site) {
    return std::isfinite(site.latitude_deg) && std::abs(site.latitude_deg) <= 90. &&
        std::isfinite(site.longitude_deg) && std::abs(site.longitude_deg) <= 180. &&
        std::isfinite(site.altitude_m);
}

bool eligible(const tunnel::Acquisition& a) {
    return a.target.direct_reference && a.outside_pass_center &&
        std::isfinite(a.predicted_hz) && a.predicted_hz >= 1e6 && a.predicted_hz <= 1e11 &&
        std::isfinite(a.look.elevation_deg) && a.look.elevation_deg >= 5.;
}
} // namespace

struct Observation::Impl {
    struct Visit {
        tunnel::AcquisitionTarget target;
        tunnel::Elements parent;
        double since = 0, dial = 0, slope = 0, tuning_bias = 0;
    };
    satellite::Detector detector;
    const tunnel::Mission* mission = nullptr;
    satellite::Site site{};
    std::uint64_t receiver = 0;
    std::optional<Visit> visit;
    std::map<std::string, double, std::less<>> last_visit;
    std::optional<double> next_audio;

    void clear_audio() {
        detector.reset();
        next_audio.reset();
    }
    void clear_visit() {
        clear_audio();
        visit.reset();
    }
    bool context(const tunnel::Mission& m) const {
        if(mission != &m || !receiver || receiver != m.receiver() || site != m.station())return false;
        if(!visit)return true;
        const auto p = m.elements().find(visit->target.norad);
        return p != m.elements().end() && p->second == visit->parent;
    }
};

Observation::Observation() : impl_(std::make_unique<Impl>()) {}
Observation::~Observation() = default;

void Observation::reset() {
    impl_->clear_visit();
    impl_->mission = nullptr;
    impl_->receiver = 0;
    impl_->last_visit.clear();
}

std::optional<double> Observation::dial(tunnel::Mission& mission, double utc) {
    auto& s = *impl_;
    if(!std::isfinite(utc) || utc < 0. || utc >= 253402300800. ||
       !mission.receiver() || !valid_site(mission.station())) {
        reset();
        return {};
    }
    if(!s.context(mission)) {
        reset();
        s.mission = &mission;
        s.site = mission.station();
        s.receiver = mission.receiver();
    }

    const auto candidates = mission.acquisition(utc);
    if(s.visit) {
        const auto& v = *s.visit;
        const auto current = std::ranges::find_if(candidates, [&](const auto& a) {
            return eligible(a) && a.target.id == v.target.id &&
                a.target.norad == v.target.norad && a.target.frequency_hz == v.target.frequency_hz;
        });
        // Retain the actual physical dial throughout the visit. Following
        // every prediction update could turn a fixed audio spur into Doppler.
        if(utc >= v.since && utc < v.since + visit_seconds && current != candidates.end() &&
           current->predicted_hz + v.tuning_bias - v.dial >= 350. &&
           current->predicted_hz + v.tuning_bias - v.dial <= 2650.)
            return v.dial;
        s.clear_visit();
    }

    const tunnel::Acquisition* chosen = nullptr;
    double oldest = std::numeric_limits<double>::infinity();
    for(const auto& a : candidates) {
        if(!eligible(a) || !mission.elements().contains(a.target.norad))continue;
        const auto seen = s.last_visit.find(a.target.id);
        const double prior = seen == s.last_visit.end() ? -std::numeric_limits<double>::infinity() : seen->second;
        if(!chosen || prior < oldest || (prior == oldest && a.look.elevation_deg > chosen->look.elevation_deg)) {
            chosen = &a;
            oldest = prior;
        }
    }
    if(!chosen)return {};

    // Reuse the native displaced-beacon acquisition policy. This is a
    // receive-only search cue and is never subtracted from observed RF.
    const satellite::BeaconTrack cold(chosen->target.norad, chosen->target.frequency_hz);
    const double bias = satellite::beacon_tuning_bias(cold, chosen->target.norad,
                                                     chosen->target.frequency_hz, utc);
    const double dial_hz = std::round(chosen->predicted_hz + bias - audio_center_hz);
    double slope = 0.;
    if(const auto orbit = mission.orbit(chosen->target.norad)) {
        const auto correction = mission.correction(chosen->target.norad, utc + 1.).value_or(satellite::Adjustment{});
        if(const auto next = satellite::adjusted_position(*orbit, utc + 1., s.site, correction))
            slope = chosen->target.frequency_hz * (chosen->look.range_rate_km_s - next->range_rate_km_s) / light_km_s;
    }
    if(!std::isfinite(dial_hz) || dial_hz <= 0. || !std::isfinite(slope) || std::abs(slope) > 1000.)return {};
    s.visit = Impl::Visit{chosen->target, mission.elements().at(chosen->target.norad), utc, dial_hz, slope, bias};
    s.last_visit[std::string(chosen->target.id)] = utc;
    return dial_hz;
}

void Observation::consume(tunnel::Mission& mission, double start_utc,
                          std::span<const float> samples, bool discontinuity) {
    auto& s = *impl_;
    if(!s.visit || !s.context(mission)) {
        s.clear_visit();
        return;
    }
    if(discontinuity)s.clear_audio();
    const auto v = *s.visit;
    if(!std::isfinite(start_utc) || start_utc < v.since ||
       start_utc >= v.since + visit_seconds || samples.empty() ||
       samples.size() > 5 * sample_rate ||
       std::ranges::any_of(samples, [](float x) { return !std::isfinite(x) || std::abs(x) > 16.f; })) {
        s.clear_audio();
        return;
    }
    if(s.next_audio) {
        if(start_utc < *s.next_audio - .001)return;
        if(std::abs(start_utc - *s.next_audio) > .001)s.clear_audio();
    }
    // A block can straddle the end of a visit. Never process its unprotected
    // tail, even when the GUI has not requested the next dial yet.
    const auto remaining = static_cast<std::size_t>(std::max(0.,
        std::floor((v.since + visit_seconds - start_utc) * sample_rate)));
    samples = samples.first(std::min(samples.size(), remaining));
    if(samples.empty())return;
    s.next_audio = start_utc + double(samples.size()) / sample_rate;
    // Nonzero beacon mode bypasses every FT decoder. No virtual mixing is
    // applied: physical audio remains a witness against stationary artifacts.
    const auto hits = s.detector.push(samples, sample_rate, start_utc, v.slope,
                                     0., 0., audio_center_hz);
    for(const auto& d : hits) {
        if(d.kind != satellite::Detection::power || !std::isfinite(d.utc) ||
           d.utc < v.since || d.utc >= v.since + visit_seconds ||
           !std::isfinite(d.audio_hz) || d.audio_hz < 300. || d.audio_hz > 2700. ||
           !std::isfinite(d.snr_db))continue;
        mission.observe({v.target.id, d.utc, v.dial + d.audio_hz, d.audio_hz, d.snr_db});
    }
}

std::string_view Observation::target_id() const {
    return impl_->visit ? impl_->visit->target.id : std::string_view{};
}

std::string Observation::status() const {
    return impl_->visit ? "Passive direct reference · " + std::string(impl_->visit->target.name)
                        : "Waiting for a direct reference outside the protected pass center";
}

} // namespace datapump::gui::tunnel_ui
