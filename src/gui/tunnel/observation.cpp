#include "observation.hpp"

#include "datapump/satellite/beacon_acquisition.hpp"
#include "datapump/satellite/detector.hpp"
#include "datapump/if_projector.hpp"
#include "datapump/tunnel/mission.hpp"
#include "packet_carrier.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <utility>

namespace datapump::gui::tunnel_ui {
namespace {
constexpr int sample_rate = 48000;
constexpr double visit_seconds = 24.;
// DP0SNX may only key its callsign once per 30 s. Use the low
// elevations outside the 5-degree data window to join adjacent bursts.
constexpr double cw_floor = .5;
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
        std::isfinite(a.look.elevation_deg) && a.look.elevation_deg >=
            (a.target.id=="sonate-cw" ? cw_floor : 5.);
}

bool eligible_packet(const tunnel::Acquisition& a) {
    if (a.target.direct_reference || !a.outside_pass_center ||
        !std::isfinite(a.predicted_hz) || a.predicted_hz < 1e6 || a.predicted_hz > 1e11 ||
        !std::isfinite(a.look.elevation_deg) || a.look.elevation_deg < 5.) return false;
    const auto* r = tunnel::relay(a.target.id);
    return r && r->format == tunnel::RelayFormat::ax25_afsk1200_fm;
}

bool eligible_auxiliary_fm(const tunnel::Acquisition& a) {
    return !a.target.direct_reference && a.outside_pass_center &&
        (a.target.id == "iss-voice" || a.target.id == "iss-sstv") &&
        std::isfinite(a.predicted_hz) && a.predicted_hz >= 1e6 && a.predicted_hz <= 1e11 &&
        std::isfinite(a.look.elevation_deg) && a.look.elevation_deg >= 5.;
}
} // namespace

struct Observation::Impl {
    struct Visit {
        tunnel::AcquisitionTarget target;
        tunnel::Elements parent;
        double since = 0, dial = 0, slope = 0, tuning_bias = 0;
        bool wide = false;
    };
    bool wide=false,inverted=false;
    satellite::Detector detector;
    std::optional<audio::IfProjector<1>> projector;
    PacketCarrier packet;
    const tunnel::Mission* mission = nullptr;
    satellite::Site site{};
    std::uint64_t receiver = 0;
    std::optional<Visit> visit;
    std::map<std::string, double, std::less<>> last_visit;
    std::optional<double> next_audio;

    void clear_audio() {
        detector.reset();
        packet.reset();
        projector.reset();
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

void Observation::wide_if(bool enabled,bool inverted) {
    if(impl_->wide!=enabled || impl_->inverted!=inverted)pause();
    impl_->wide=enabled;
    impl_->inverted=inverted;
}
bool Observation::using_if() const {return impl_->visit&&impl_->visit->wide;}

void Observation::reset() {
    impl_->clear_visit();
    impl_->mission = nullptr;
    impl_->receiver = 0;
    impl_->last_visit.clear();
}

void Observation::pause() {
    // Clear detector history because the receiver may have been retuned, but
    // preserve last_visit so frequent protected data windows do not starve
    // other spacecraft references.
    impl_->clear_visit();
}

std::optional<double> Observation::dial(tunnel::Mission& mission, double utc, int preferred_norad,
                                        std::string_view already_listening) {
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

    const auto candidates = mission.acquisition(utc,cw_floor);
    if(s.visit) {
        const auto& v = *s.visit;
        const auto current = std::ranges::find_if(candidates, [&](const auto& a) {
            return (eligible(a) || eligible_packet(a) || eligible_auxiliary_fm(a)) &&
                a.target.id == v.target.id && a.target.id != already_listening &&
                (!preferred_norad || a.target.norad == preferred_norad) &&
                a.target.norad == v.target.norad && a.target.frequency_hz == v.target.frequency_hz;
        });
        // Retain the actual physical dial throughout the visit. Following
        // every prediction update could turn a fixed audio spur into Doppler.
        if(utc >= v.since && utc < v.since + visit_seconds && current != candidates.end()) {
            // Only packet acquisition searches multiple IF slices. The other
            // references use the fixed 1500 Hz projection into the detector.
            const double offset=current->predicted_hz+v.tuning_bias-v.dial;
            const double center=v.wide?0.:audio_center_hz;
            const double half_width=v.wide&&eligible_packet(*current)?2650.:1150.;
            if(std::abs(offset-center)<=half_width)return v.dial;
        }
        s.clear_visit();
    }

    const tunnel::Acquisition* chosen = nullptr;
    double oldest = std::numeric_limits<double>::infinity();
    for(const auto& a : candidates) {
        if(a.target.id == already_listening ||
           (!eligible(a) && !eligible_packet(a) && !eligible_auxiliary_fm(a)) ||
           (preferred_norad && a.target.norad != preferred_norad) ||
           !mission.elements().contains(a.target.norad))continue;
        const auto seen = s.last_visit.find(a.target.id);
        const double prior = seen == s.last_visit.end() ? -std::numeric_limits<double>::infinity() : seen->second;
        const bool a_direct = a.target.direct_reference;
        const bool chosen_direct = chosen && chosen->target.direct_reference;
        if(!chosen || prior < oldest ||
           (prior == oldest && a_direct != chosen_direct && a_direct) ||
           (prior == oldest && a_direct == chosen_direct && a.look.elevation_deg > chosen->look.elevation_deg)) {
            chosen = &a;
            oldest = prior;
        }
    }
    if(!chosen)return {};

    // Reuse the native displaced-beacon acquisition policy. This is a
    // receive-only search cue and is never subtracted from observed RF.
    const satellite::BeaconTrack cold(chosen->target.norad, chosen->target.frequency_hz);
    const double measured = mission.search_bias(chosen->target.id, utc);
    const double bias = measured != 0 ? measured : satellite::beacon_tuning_bias(
        cold, chosen->target.norad, chosen->target.frequency_hz, utc);
    const bool wide=s.wide;
    const double center_hz = wide ? 0. : eligible_packet(*chosen) ? 550. : audio_center_hz;
    const double dial_hz = std::round(chosen->predicted_hz + bias - center_hz);
    double slope = 0.;
    if(const auto orbit = mission.search_orbit(chosen->target.norad, utc)) {
        const auto correction = mission.correction(chosen->target.norad, utc + 1.).value_or(satellite::Adjustment{});
        const auto here = satellite::adjusted_position(*orbit, utc, s.site, correction);
        if(const auto next = satellite::adjusted_position(*orbit, utc + 1., s.site, correction);
           here && next)
            slope = chosen->target.frequency_hz * (here->range_rate_km_s - next->range_rate_km_s) / light_km_s;
    }
    if(!std::isfinite(dial_hz) || dial_hz <= 0. || !std::isfinite(slope) || std::abs(slope) > 1000.)return {};
    s.visit = Impl::Visit{chosen->target, mission.elements().at(chosen->target.norad),
                          utc, dial_hz, slope, bias, wide};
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
    if (const auto* r = tunnel::relay(v.target.id);
        !v.target.direct_reference && r && r->format == tunnel::RelayFormat::ax25_afsk1200_fm) {
        if(v.wide)s.packet.consume_if(mission,*r,start_utc,v.dial,samples,false,s.inverted);
        else s.packet.consume(mission, *r, start_utc, v.dial, samples, false);
        return;
    }
    // A fixed IF slice preserves the measured motion. Following the predicted
    // slope in this mixer would erase the very Doppler we need to observe.
    if(v.wide) {
        if(!s.projector) {
            constexpr std::array offsets{0};
            s.projector.emplace(offsets,0.,audio_center_hz,s.inverted);
        }
        s.projector->process(samples,0.,0.);
        samples=s.projector->audio(0);
        if(samples.empty())return;
        // IfProjector is a symmetric 481-tap FIR. Its delay changes sample
        // provenance and the pass boundary by the same 5 ms.
        start_utc-=double(audio::IfProjector<1>::delay_frames)/sample_rate;
    }
    const auto probe = v.target.direct_reference ? satellite::CenterProbe::off : satellite::CenterProbe::fm;
    const auto hits = s.detector.push(samples, sample_rate, start_utc, v.slope, 0., 0., audio_center_hz, probe);
    for(const auto& d : hits) {
        if(d.kind != satellite::Detection::power || d.center_probe != probe || !std::isfinite(d.utc) ||
           d.utc < v.since || d.utc >= v.since + visit_seconds ||
           !std::isfinite(d.audio_hz) || d.audio_hz < 300. || d.audio_hz > 2700. ||
           !std::isfinite(d.snr_db))continue;
        const auto delta=v.wide?d.audio_hz-audio_center_hz:d.audio_hz;
        const auto physical=v.wide?12000.+(s.inverted?-delta:delta):d.audio_hz;
        mission.observe({v.target.id, d.utc, v.dial+delta, physical, d.snr_db});
    }
}

std::string_view Observation::target_id() const {
    return impl_->visit ? impl_->visit->target.id : std::string_view{};
}

std::string Observation::status() const {
    if (!impl_->visit) return "Waiting for a reference outside the protected pass center";
    const auto& target = impl_->visit->target;
    const bool packet = tunnel::relay(target.id) != nullptr;
    return (target.direct_reference ? "Passive direct reference · " :
            packet ? "Passive packet carrier · " : "Passive FM center · ") +
            std::string(target.name);
}

} // namespace datapump::gui::tunnel_ui
