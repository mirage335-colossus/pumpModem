#include "datapump/satellite/recovery.hpp"
#include "datapump/satellite/downlink.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <numeric>
#include <utility>
#include <vector>

namespace datapump::satellite {
namespace {
constexpr double c_km_s = 299792.458;
constexpr double sidereal_deg_s = 360.98564736629 / 86400.0;
constexpr double max_rate = 0.003;
constexpr double invalid_score = 1e12;
// Even a single above-5° RS-44 pass can last over 21 minutes. Require a
// gap in measurements long enough to separate visits on these catalog LEOs.
double pass_gap_seconds(const Orbit& orbit) {
    return std::max(1800.,.4*orbit.period_seconds());
}
constexpr double training_rms_limit = 12, holdout_rms_limit = 15;

double wrap_longitude(double x) {
    return std::remainder(x, 360.0);
}

// Shift the orbital phase while retaining the station's inertial direction
// at the actual observation time. Earth rotation is approximated by GMST's
// mean rate. The satellite's reported subpoint is rotated back to actual UTC.
std::optional<Position> phase_position(const Orbit& orbit, double utc, Site site,
                                       double shift) {
    site.longitude_deg = wrap_longitude(site.longitude_deg - sidereal_deg_s * shift);
    auto p = orbit.at(utc + shift, site);
    if (p) p->longitude_deg = wrap_longitude(p->longitude_deg + sidereal_deg_s * shift);
    return p;
}

bool finite_site(Site s) {
    return std::isfinite(s.latitude_deg) && std::abs(s.latitude_deg) <= 90 &&
           std::isfinite(s.longitude_deg) && std::abs(s.longitude_deg) <= 180 &&
           std::isfinite(s.altitude_m);
}

struct Sample {
    double utc;
    double rf;
};
struct Pass {
    std::vector<Sample> samples;
    double middle() const {
        return (samples.front().utc + samples.back().utc) * 0.5;
    }
    bool ready() const {
        return samples.size() >= 3 && samples.back().utc - samples.front().utc >= 15;
    }
};
struct Score {
    double loss = invalid_score;
    double rms = invalid_score;
    double bias = 0;
};

// Fit one constant frequency bias on the training data. A holdout must use
// that same bias. The horizon test excludes geometrically impossible arcs.
Score score(const Orbit& orbit, Site site, double frequency,
            const std::vector<Pass>& passes, std::size_t count, Adjustment a,
            std::optional<double> fixed_bias = {}) {
    std::vector<double> residuals;
    residuals.reserve(count * 16);
    for (std::size_t i = 0; i < count; ++i) {
        for (auto s : passes[i].samples) {
            const auto p = adjusted_position(orbit, s.utc, site, a);
            if (!p || !std::isfinite(p->range_rate_km_s) ||
                p->elevation_deg < -3) return {};
            residuals.push_back(s.rf - frequency * (1 - p->range_rate_km_s / c_km_s));
        }
    }
    if (residuals.empty()) return {};
    double bias = 0;
    for (double r : residuals) bias += r / residuals.size();
    if (fixed_bias) bias = *fixed_bias;
    if (!beacon_bias_in_window(orbit.norad(),frequency,bias,1000.)) return {};
    double sq = 0, loss = 0;
    for (double r : residuals) {
        r -= bias;
        sq += r * r;
        // Huber loss limits isolated frequency-estimator errors during search.
        const double x = std::abs(r);
        loss += x <= 10 ? x * x : 20 * x - 100;
    }
    return {loss / residuals.size(), std::sqrt(sq / residuals.size()), bias};
}

struct Seed {
    Adjustment a;
    double loss;
};

// Find several distinct phase candidates on one observed pass. The absolute
// frequency offset is nuisance information at this stage.
std::vector<double> phase_seeds(const Orbit& orbit, Site site, double frequency,
                                const Pass& pass, double period) {
    std::vector<Pass> only{pass};
    const double middle = pass.middle();
    const auto evaluate = [&](double shift) {
        return score(orbit, site, frequency, only, 1, {shift, 0, middle}).loss;
    };
    std::vector<Seed> candidates;
    const int steps = std::max(32, static_cast<int>(std::ceil(period / 20)));
    for (int j = 0; j < steps; ++j) {
        const double shift = -period / 2 + period * j / steps;
        const double loss = evaluate(shift);
        if (loss < invalid_score) candidates.push_back({{shift, 0, middle}, loss});
    }
    std::sort(candidates.begin(), candidates.end(),
              [](const Seed& a, const Seed& b) { return a.loss < b.loss; });
    std::vector<double> selected;
    for (auto candidate : candidates) {
        double shift = candidate.a.shift_seconds;
        bool near = false;
        for (double x : selected)
            if (std::abs(std::remainder(shift - x, period)) < 120) near = true;
        if (near) continue;
        double best = candidate.loss;
        for (double step = period / steps / 2; step >= 0.04; step /= 2) {
            for (double direction : {-1.0, 1.0}) {
                double trial = shift + direction * step;
                double value = evaluate(trial);
                if (value < best) { best = value; shift = trial; }
            }
        }
        selected.push_back(shift);
        if (selected.size() == 6) break;
    }
    return selected;
}

Adjustment refine(const Orbit& orbit, Site site, double frequency,
                  const std::vector<Pass>& passes, std::size_t count,
                  Adjustment a, double span) {
    auto best = score(orbit, site, frequency, passes, count, a).loss;
    // The two coordinates are phase at the first pass and phase change
    // across the training span. Keeping both in seconds scales the search.
    for (double step = 16; step >= 0.03; step /= 2) {
        for (int repeat = 0; repeat < 3; ++repeat) {
            bool improved = false;
            for (int coordinate = 0; coordinate < 2; ++coordinate) {
                for (double sign : {-1.0, 1.0}) {
                    auto trial = a;
                    if (coordinate == 0) trial.shift_seconds += sign * step;
                    else trial.rate += sign * step / span;
                    if (std::abs(trial.rate) > max_rate) continue;
                    const double value = score(orbit, site, frequency, passes, count, trial).loss;
                    if (value < best) { a = trial; best = value; improved = true; }
                }
            }
            if (!improved) break;
        }
    }
    return a;
}

std::optional<Adjustment> train_candidate(const Orbit& orbit, Site site, double frequency,
                                           const std::vector<Pass>& passes, std::size_t training) {
    const double period = orbit.period_seconds();
    if (!std::isfinite(period) || period < 300 || period > 100000) return {};
    const double first = passes.front().middle();
    const double second = passes[1].middle();
    const double span = passes[training - 1].middle() - first;
    const double dt = second - first;
    const double gap = pass_gap_seconds(orbit);
    if (dt < gap || span < 2 * gap || dt > 60 * 86400) return {};
    const auto p1 = phase_seeds(orbit, site, frequency, passes[0], period);
    const auto p2 = phase_seeds(orbit, site, frequency, passes[1], period);
    std::vector<Seed> seeds;
    const int wraps = std::min(8, static_cast<int>(std::ceil(max_rate * dt / period)) + 1);
    for (double x : p1) for (double y : p2) for (int k = -wraps; k <= wraps; ++k) {
        const double rate = (y + k * period - x) / dt;
        if (std::abs(rate) > max_rate) continue;
        Adjustment a{x, rate, first};
        const auto s = score(orbit, site, frequency, passes, training, a);
        if (s.loss < invalid_score) seeds.push_back({a, s.loss});
    }
    std::sort(seeds.begin(), seeds.end(),
              [](const Seed& a, const Seed& b) { return a.loss < b.loss; });
    std::vector<Seed> distinct;
    for (auto seed : seeds) {
        bool near = false;
        for (const auto& prior : distinct) {
            if (std::abs(std::remainder(seed.a.shift_seconds - prior.a.shift_seconds, period)) < 30 &&
                std::abs(seed.a.rate - prior.a.rate) * span < 30) near = true;
        }
        if (!near) distinct.push_back(seed);
        if (distinct.size() == 12) break;
    }
    if (distinct.empty()) return {};
    for (auto& seed : distinct) {
        seed.a = refine(orbit, site, frequency, passes, training, seed.a, span);
        seed.loss = score(orbit, site, frequency, passes, training, seed.a).loss;
    }
    std::sort(distinct.begin(), distinct.end(),
              [](const Seed& a, const Seed& b) { return a.loss < b.loss; });
    const auto best = distinct.front().a;
    const auto train = score(orbit, site, frequency, passes, training, best);
    if (train.rms > training_rms_limit) return {};
    for (std::size_t i = 1; i < distinct.size(); ++i) {
        const auto other = distinct[i].a;
        if (std::abs(std::remainder(other.shift_seconds - best.shift_seconds, period)) < 20 &&
            std::abs(other.rate - best.rate) * span < 20) continue;
        if (std::sqrt(distinct[i].loss) < std::max(15.0, 2 * std::sqrt(train.loss))) return {};
    }
    return best;
}

std::optional<Adjustment> solve(const Orbit& orbit, Site site, double frequency,
                                const std::vector<Pass>& passes, std::optional<Adjustment> incumbent,
                                unsigned holdouts) {
    if (holdouts < 1 || holdouts > 2 || passes.size() < 3 + holdouts) return {};
    const std::size_t training = passes.size() - holdouts;
    for (const auto& p : passes) if (!p.ready()) return {};
    const auto candidate = train_candidate(orbit, site, frequency, passes, training);
    // Fit one nuisance bias per trajectory on identical training samples.
    // Freeze both trajectory and bias across all validation groups.
    // A good pass must not average away a failure on another pass.
    using Errors = std::array<double, 2>;
    const auto error = [&](Adjustment a, bool correction) {
        Errors result{invalid_score,invalid_score};
        const auto train = score(orbit, site, frequency, passes, training, a);
        if (train.loss >= invalid_score || (correction && train.rms > training_rms_limit))
            return result;
        for (unsigned i = 0; i < holdouts; ++i)
            result[i] = score(orbit, site, frequency, {passes[training+i]}, 1, a, train.bias).rms;
        return result;
    };
    auto target = error({}, false);
    const auto qualifies = [&](const Errors& measured, bool allow_tie) {
        for (unsigned i = 0; i < holdouts; ++i) {
            const bool improves = allow_tie ? measured[i] <= target[i] : measured[i] < target[i];
            if (!improves || !(measured[i] <= holdout_rms_limit)) return false;
        }
        return true;
    };
    if (incumbent) {
        const auto current = error(*incumbent, true);
        if (qualifies(current, true)) target = current;
        else incumbent.reset();
    }
    // An ambiguous search alone does not refute a working correction.
    // Keeping its original reference UTC prevents silently extending it.
    if (!candidate) return incumbent;
    const auto measured=error(*candidate,true);
    if (!qualifies(measured, true)) return incumbent;
    if (!qualifies(measured, false)) {
        if(!incumbent||holdouts<2)return incumbent;
        // A re-anchored correction must still describe the same trajectory
        // after removing the one constant transmitter/receiver offset. The
        // newly identified candidate is independently fit on earlier passes
        // and checked on both later passes above. Its predicted rate curve
        // must also agree with the incumbent across each held-out pass.
        std::vector<double> differences;
        for(std::size_t i=0;i<training;++i)for(const auto& sample:passes[i].samples) {
            const auto old=adjusted_position(orbit,sample.utc,site,*incumbent);
            const auto fresh=adjusted_position(orbit,sample.utc,site,*candidate);
            if(!old||!fresh)return incumbent;
            differences.push_back(-frequency*(fresh->range_rate_km_s-old->range_rate_km_s)/c_km_s);
        }
        if(differences.empty())return incumbent;
        const double intercept=std::accumulate(differences.begin(),differences.end(),0.)/differences.size();
        for(unsigned i=0;i<holdouts;++i) {
            double square=0;
            for(const auto& sample:passes[training+i].samples) {
                const auto old=adjusted_position(orbit,sample.utc,site,*incumbent);
                const auto fresh=adjusted_position(orbit,sample.utc,site,*candidate);
                if(!old||!fresh)return incumbent;
                const double residual=-frequency*(fresh->range_rate_km_s-old->range_rate_km_s)/c_km_s-intercept;
                square+=residual*residual;
            }
            if(std::sqrt(square/passes[training+i].samples.size())>holdout_rms_limit)
                return incumbent;
        }
        // Re-anchor the exact incumbent affine trajectory. Only the clock
        // for its existing seven-day validity advances; no rate is learned
        // from an unchanged incumbent or an ambiguous result.
        auto renewed=*incumbent;
        const double latest=passes.back().samples.back().utc;
        renewed.shift_seconds+=renewed.rate*(latest-renewed.reference_utc);
        renewed.reference_utc=latest;
        if(std::abs(renewed.shift_seconds)>86400)return incumbent;
        return renewed;
    }
    // Express the same affine time shift at the latest held-out observation.
    // The freshness interval starts at validation rather than the first pass.
    auto anchored = *candidate;
    anchored.reference_utc = passes.back().samples.back().utc;
    anchored.shift_seconds += anchored.rate * (anchored.reference_utc - candidate->reference_utc);
    if (std::abs(anchored.shift_seconds) > 86400) return incumbent;
    return anchored;
}
}

std::optional<Position> adjusted_position(const Orbit& orbit, double utc, Site site,
                                         Adjustment a) {
    if (!std::isfinite(utc) || !finite_site(site) || !std::isfinite(a.shift_seconds) ||
        !std::isfinite(a.rate) || !std::isfinite(a.reference_utc) ||
        std::abs(a.rate) > max_rate) return {};
    const double shift = a.shift_seconds + a.rate * (utc - a.reference_utc);
    if (!std::isfinite(shift) || std::abs(shift) > 86400) return {};
    auto p = phase_position(orbit, utc, site, shift);
    if (!p || a.rate == 0) return p;
    // Include the derivative of the time warp in the measured range rate.
    constexpr double h = 0.5;
    const auto before = phase_position(orbit, utc - h, site, shift - a.rate * h);
    const auto after = phase_position(orbit, utc + h, site, shift + a.rate * h);
    if (!before || !after) return {};
    p->range_rate_km_s = (after->range_km - before->range_km) / (2 * h);
    // This finite difference includes the rate of the empirical correction.
    // Do not use the unadjusted instantaneous speed for a regional bound.
    p->fixed_speed_km_s = -1;
    p->fixed_up_km_s = std::numeric_limits<double>::quiet_NaN();
    return p;
}

double scan_center_hz(const Mode& mode, double utc) {
    if(mode.fm_only) {
        // FM has a channelized carrier, not a linear passband. Sweep its
        // possible Doppler interval with the same narrow SSB receiver.
        if(!std::isfinite(utc)||utc<0||!std::isfinite(mode.downlink_hz)||
           mode.downlink_hz<1000000||mode.downlink_hz>100000000000.)return 0;
        const auto span=blind_downlink(mode);
        const double width=span.high-span.low;
        const int tiles=static_cast<int>(std::ceil(width/1800));
        const double slot=std::floor(utc/40);
        const double alternate=alternate_fm_shift_hz(mode);
        const int count=tiles+(alternate?2:1);
        const int index=static_cast<int>(std::fmod(slot+std::floor(slot/count),count));
        if(!index)return mode.downlink_hz;
        if(alternate&&index==1)return mode.downlink_hz+alternate;
        return span.low+(index-(alternate?1.5:.5))*width/tiles;
    }
    if (!std::isfinite(utc) || !std::isfinite(mode.downlink_hz) ||
        !std::isfinite(mode.bandwidth_hz) || mode.downlink_hz < 1000000 ||
        mode.downlink_hz > 100000000000.0 || mode.bandwidth_hz <= 0 ||
        mode.bandwidth_hz > 100000000.0) return 0;
    // Expand the passband to cover roughly 9 km/s line-of-sight speeds.
    const auto [low,high]=blind_downlink(mode);
    const bool beacon = std::isfinite(mode.beacon_hz) && mode.beacon_hz >= 1000000 &&
                        mode.beacon_hz <= 100000000000.0;
    // The separate beacon has its own acquisition interval.
    const bool displaced = rs44_beacon(mode.norad,mode.beacon_hz);
    const double beacon_low = beacon ? mode.beacon_hz * (1 - 30e-6) +
        (displaced?beacon_search_low_hz(mode.norad,mode.beacon_hz):0.) : low;
    const double beacon_high = beacon ? mode.beacon_hz * (1 + 30e-6) + (displaced?500.:0.) : high;
    // Merge overlapping intervals. A beacon outside the transponder can
    // require its own full Doppler sweep, including at acquisition.
    const bool separate = beacon && (beacon_high < low || beacon_low > high);
    const double a = separate ? low : std::min(low, beacon_low);
    const double b = separate ? high : std::max(high, beacon_high);
    const auto tile_count = [](double extent) {
        return static_cast<int>(std::clamp(std::ceil(extent / 1800), 1.0, 4096.0));
    };
    const int tiles = tile_count(b - a);
    const int extra = separate ? tile_count(beacon_high - beacon_low) : 0;
    // Include an early visit to the nominal beacon frequency as well.
    const int count = tiles + extra + (beacon ? 1 : 0);
    // Shift the channel order each sweep so a periodic transmission cannot
    // remain locked to the same missed slot on every sweep.
    const double slot = std::floor(utc / 40);
    const double cycle = std::floor(slot / count);
    int index = static_cast<int>(std::fmod(std::fmod(slot, count) +
                                         std::fmod(cycle, count) + 2 * count, count));
    if (beacon && index == 0) return mode.beacon_hz;
    if (beacon) --index;
    if (index < tiles) return a + (index + 0.5) * (b - a) / tiles;
    index -= tiles;
    return beacon_low + (index + 0.5) * (beacon_high - beacon_low) / extra;
}

double follow_beacon_hz(const Mode& mode,double utc) {
    if(!mode.beacon_hz)return mode.selected_beacon_hz();
    return mode.auxiliary_beacon_hz>0&&std::fmod(std::floor(utc/30.),2.)!=0?
        mode.auxiliary_beacon_hz:mode.beacon_hz;
}
double nearest_beacon_hz(const Mode& mode,double rf) {
    if(!mode.beacon_hz)return mode.selected_beacon_hz();
    return mode.auxiliary_beacon_hz>0&&std::abs(rf-mode.auxiliary_beacon_hz)<std::abs(rf-mode.beacon_hz)?
        mode.auxiliary_beacon_hz:mode.beacon_hz;
}
double scan_beacon_hz(const Mode& mode, double utc) {
    if(!mode.beacon_hz)return 0;
    if(mode.auxiliary_beacon_hz>0&&std::isfinite(utc)) {
        Mode one=mode;
        // The two carriers need independent scan indices. Advancing both
        // on every visit would permanently skip half of an even-sized scan.
        if(std::fmod(std::floor(utc/40.),2.)!=0)one.beacon_hz=mode.auxiliary_beacon_hz;
        one.auxiliary_beacon_hz=0;
        return scan_beacon_hz(one,40.*std::floor(utc/80.));
    }
    if (!std::isfinite(utc) || !std::isfinite(mode.beacon_hz) ||
        mode.beacon_hz < 1000000 || mode.beacon_hz > 100000000000.0) return 0;
    const double low=mode.beacon_hz*(1-30e-6)+beacon_search_low_hz(mode.norad,mode.beacon_hz);
    const double high=mode.beacon_hz*(1+30e-6)+500.;
    const int tiles = static_cast<int>(std::clamp(std::ceil((high-low) / 1800), 1.0, 4096.0));
    // Include a nominal-frequency visit. Rotate the order at every sweep to
    // avoid permanent alignment with periodic bursts.
    const int count = tiles + 1;
    const double slot = std::floor(utc / 40);
    const double cycle = std::floor(slot / count);
    const int index = static_cast<int>(std::fmod(std::fmod(slot, count) +
                                  std::fmod(cycle, count) + 2 * count, count));
    if (index == 0) return mode.beacon_hz;
    return low + (index - 0.5) * (high-low) / tiles;
}

struct Recovery::Impl {
    GeneralPerturbations parent{};
    double frequency = 0;
    Site site{};
    std::vector<Pass> passes;
    double last_attempt = -1;

    bool store(const Orbit& orbit, Site s, double f, double utc, double rf, bool live) {
        if (!finite_site(s) || !std::isfinite(f) || f < 1000000 ||
            !std::isfinite(utc) || !std::isfinite(rf) ||
            !plausible_beacon_sample(orbit.norad(),f,rf)) return false;
        if (parent != orbit.gp() ||
            frequency != f || site.latitude_deg != s.latitude_deg ||
            site.longitude_deg != s.longitude_deg || site.altitude_m != s.altitude_m) {
            *this = Impl{};
            parent = orbit.gp(); frequency = f; site = s;
        }
        std::vector<Sample> all;
        for (const auto& pass : passes)
            all.insert(all.end(), pass.samples.begin(), pass.samples.end());
        if (live && !all.empty() && utc <= all.back().utc) return false;
        auto it = std::lower_bound(all.begin(), all.end(), utc,
                                   [](Sample a, double t) { return a.utc < t; });
        if ((it != all.end() && it->utc - utc < 4) ||
            (it != all.begin() && utc - (it - 1)->utc < 4)) return false;
        all.insert(it, {utc, rf});
        passes.clear();
        const double separation = pass_gap_seconds(orbit);
        for (auto sample : all) {
            if (passes.empty() || sample.utc - passes.back().samples.back().utc > separation)
                passes.emplace_back();
            passes.back().samples.push_back(sample);
            auto& p = passes.back().samples;
            if (p.size() > 16) {
                std::size_t remove = 1;
                double smallest = std::numeric_limits<double>::infinity();
                for (std::size_t i = 1; i + 1 < p.size(); ++i) {
                    const double gap = p[i + 1].utc - p[i - 1].utc;
                    if (gap < smallest) { smallest = gap; remove = i; }
                }
                p.erase(p.begin() + remove);
            }
        }
        // A fleeting detection during an overlap or a fade must not keep
        // evicting entire training passes. Preserve the open pass so it can
        // still mature. Never discard a complete but disagreeing holdout
        // in preference to another complete pass.
        while (passes.size() > 6) {
            const auto open=std::prev(passes.end());
            auto partial=std::find_if(passes.begin(),open,[](const Pass& p){return !p.ready();});
            passes.erase(partial==open?passes.begin():partial);
        }
        return true;
    }
};
Recovery::Recovery() : impl_(std::make_unique<Impl>()) {}
Recovery::~Recovery() = default;
Recovery::Recovery(Recovery&&) noexcept = default;
Recovery& Recovery::operator=(Recovery&&) noexcept = default;
void Recovery::reset() { *impl_ = Impl{}; }

void Recovery::seed(const Orbit& orbit, Site site, double frequency, double utc, double rf) {
    if (!impl_->store(orbit, site, frequency, utc, rf, false)) return;
    // Snapshots contain measured frequencies, not a record of rejected
    // trials. A complete restored holdout may already have been tested.
    // Never give it another vote after a restart or gain change. A partial
    // fourth group can still become eligible on a later live sample.
    const auto& latest = impl_->passes.back();
    if (latest.ready() && ready_passes() >= 4)
        impl_->last_attempt = latest.samples.back().utc;
}

std::vector<std::pair<double, double>> Recovery::samples(History selection) const {
    std::vector<std::pair<double, double>> out;
    for (const auto& pass : impl_->passes) {
        if (selection==History::complete&&!pass.ready()) continue;
        for (auto s : pass.samples) out.emplace_back(s.utc, s.rf);
    }
    return out;
}

std::size_t Recovery::ready_passes() const {
    return static_cast<std::size_t>(std::ranges::count_if(impl_->passes, &Pass::ready));
}

std::optional<double> Recovery::search_phase(const Orbit& orbit,double since) const {
    const auto& d=*impl_;
    if(d.parent!=orbit.gp()||d.passes.empty()||!std::isfinite(since))return {};
    const auto& samples=d.passes.back().samples;
    Pass arc;
    for(auto s:samples)if(s.utc>=since)arc.samples.push_back(s);
    const auto period=orbit.period_seconds();
    if(!(period>=3000.&&period<=9000.)||!arc.ready()||
       arc.samples.front().rf-arc.samples.back().rf<100.)return {};
    // Search only after a material miss. The spacecraft and receiver
    // contribute an unknown common bias, just as for a multi-pass fit.
    const std::vector<Pass> one{arc};
    if(score(orbit,d.site,d.frequency,one,1,{}).rms<30.)return {};
    std::optional<double> unique;
    for(double x:phase_seeds(orbit,d.site,d.frequency,arc,period)) {
        const auto result=score(orbit,d.site,d.frequency,one,1,{x,0.,arc.middle()});
        if(result.rms>15.)continue;
        if(unique)return {};
        unique=x;
    }
    return unique;
}

std::optional<Recovery::Spread> Recovery::spread(const Orbit& orbit,Adjustment a,unsigned radius) const {
    const auto& d=*impl_;
    if(a==Adjustment{}||orbit.gp()!=d.parent)return {};
    std::vector<Pass> groups;
    // A retained incumbent keeps its original validation time even after
    // all its training passes roll out of the six-pass history. Recheck
    // the same trajectory on the available window without renewing it.
    for(const auto& pass:d.passes)if(pass.ready())groups.push_back(pass);
    if(groups.size()<required_passes(radius)||groups.back().samples.back().utc<a.reference_utc)return {};
    const auto training=groups.size()-(required_passes(radius)-3);
    const auto train=score(orbit,d.site,d.frequency,groups,training,a);
    const auto raw=score(orbit,d.site,d.frequency,groups,training,{});
    if(!(train.rms<=training_rms_limit))return {};
    // The 7.8125 Hz beacon bins warrant a half-bin floor even for an
    // exact synthetic trajectory. Freeze the training intercept on every
    // independent validation pass, just as in solve().
    double error=std::max(7.8125/2,train.rms);
    for(std::size_t i=training;i<groups.size();++i) {
        const double rms=score(orbit,d.site,d.frequency,{groups[i]},1,a,train.bias).rms;
        if(!(rms<=holdout_rms_limit)||(raw.loss<invalid_score&&
           rms>score(orbit,d.site,d.frequency,{groups[i]},1,{},raw.bias).rms))return {};
        error=std::max(error,rms);
    }
    // Linearize RF in two comparable coordinates: phase at validation,
    // and phase accumulated over the observation span. Centering both
    // columns eliminates the unknown oscillator offset. Use RMS, not the
    // standard error of many correlated FFT samples from the same pass.
    const double span=groups.back().samples.back().utc-groups.front().samples.front().utc;
    if(!(span>0))return {};
    double xx=0,xy=0,yy=0,mx=0,my=0,n=0;
    for(const auto& group:groups)for(auto s:group.samples) {
        const auto slope=[&](double shift,double rate) {
            auto l=a,r=a;
            l.shift_seconds-=shift;r.shift_seconds+=shift;
            l.rate-=rate;r.rate+=rate;
            const auto p=adjusted_position(orbit,s.utc,d.site,l);
            const auto q=adjusted_position(orbit,s.utc,d.site,r);
            if(!p||!q)return invalid_score;
            return (p->range_rate_km_s-q->range_rate_km_s)*d.frequency/c_km_s;
        };
        const double x=slope(.5,0),y=slope(0,.5/span);
        if(x==invalid_score||y==invalid_score)return {};
        ++n;
        const double dx=x-mx,dy=y-my;
        mx+=dx/n;my+=dy/n;
        xx+=dx*(x-mx);xy+=dx*(y-my);yy+=dy*(y-my);
    }
    // Project the RMS residual ellipse onto each coordinate separately.
    // Decline to narrow a locally unobservable phase/rate combination.
    const double det=xx*yy-xy*xy;
    if(!(det>1e-8*xx*yy))return {};
    return Spread{error*std::sqrt(n*yy/det),error*std::sqrt(n*xx/det)/span};
}

Recovery::Fit Recovery::prepare(const Orbit& orbit, Site site, double frequency,
                                double utc, double rf, std::optional<Adjustment> incumbent,
                                unsigned radius_miles) {
    if (!impl_->store(orbit, site, frequency, utc, rf, true)) return {};
    auto& d = *impl_;
    const auto required = required_passes(radius_miles);
    if (d.passes.size() < required || !d.passes.back().ready() ||
        d.passes.back().samples.front().utc <= d.last_attempt) return {};
    if (incumbent) {
        if (!incumbent->current(utc)) incumbent.reset();
        else if (d.passes.back().samples.front().utc - incumbent->reference_utc <= pass_gap_seconds(orbit))
            return {}; // Still collecting the pass that validated this correction.
    }
    std::vector<Pass> ready;
    for (const auto& pass : d.passes) if (pass.ready()) ready.push_back(pass);
    if (ready.size() < required) return {};
    unsigned holdouts=required-3;
    if(incumbent) {
        const auto later=std::ranges::count_if(ready,[&](const Pass& pass) {
            return pass.samples.front().utc>incumbent->reference_utc;
        });
        // Point estimates require two fully new later passes to renew. Area
        // fits already use two independent holdouts by construction.
        if(later>=2)holdouts=2;
        if(ready.size()<3+holdouts)return {};
    }
    d.last_attempt = utc;
    return [orbit, site, frequency, passes = std::move(ready), incumbent, holdouts] {
        return solve(orbit, site, frequency, passes, incumbent, holdouts);
    };
}

std::optional<Adjustment> Recovery::observe(const Orbit& orbit, Site site, double frequency,
                                             double utc, double rf) {
    auto fit = prepare(orbit, site, frequency, utc, rf);
    return fit ? fit() : std::nullopt;
}
}
