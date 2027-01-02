#pragma once

#include "datapump/satellite/fitting.hpp"
#include "datapump/satellite/beacon_track.hpp"
#include "datapump/satellite/observed.hpp"
#include "datapump/satellite/orbit_error.hpp"
#include "datapump/satellite/frequency_reference.hpp"
#include "datapump/satellite/recovery.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <optional>
#include <vector>

namespace datapump::satellite {

// A search window is not a confidence level or permission to change an
// incumbent. Only the inner window can independently check its frozen bias.
enum class PacketMatch { reject, acquisition, horizon, compatible };
inline constexpr double packet_check_limit_hz=30.;
inline double sonate_displacement_km(const Orbit& orbit,double utc,double anchor,
                                     const ObservedOrbit* checked) {
    const double days=std::abs(utc-anchor)/86400.;
    const double drift=checked?checked_curvature(59112,*checked):drift_curvature(59112);
    return 1.+std::max(drift*days*days,orbit.disagreement_km_day()*days);
}
inline PacketMatch sonate_match(const Orbit& orbit,const Position& p,double utc,double rf,
                                unsigned radius,const ObservedOrbit* checked,Adjustment phase={}) {
    constexpr double hz=145825000.,per_km_s=hz/299792.458;
    if(!plausible_beacon_sample(59112,hz,rf))return PacketMatch::reject;
    const double anchor=checked?checked->verified:phase!=Adjustment{}?phase.reference_utc:orbit.epoch_utc();
    const double km=sonate_displacement_km(orbit,utc,anchor,checked);
    const double geometry=per_km_s*(spatial_rate_error_km_s(orbit,p,{km,false,true})+
                                   rx_region_bounds(p,radius).rate_error_km_s);
    if(!std::isfinite(geometry))return PacketMatch::reject;
    const bool calibrated=checked&&checked->reference_hz==hz;
    const double error=std::abs(rf-(hz-per_km_s*p.range_rate_km_s)-(calibrated?checked->bias_hz:0.));
    // An uncalibrated receiver needs the normal oscillator search. With a
    // checked packet intercept use the motion tolerance and measured arc
    // error. Never turn a broad geometry allowance into a retirement vote.
    const double receiver=calibrated?12.+checked->tested_error_hz:beacon_search_radius_hz;
    const double reach=std::min(4000.,receiver+geometry);
    if(error>reach)return PacketMatch::reject;
    // A blind survey can encounter a pass just outside the published
    // rise/set. Require a visible, age-bounded trial below before use.
    if(p.elevation_deg<0.)return !checked&&orbit.published()&&phase==Adjustment{}&&km>8.?
        PacketMatch::horizon:PacketMatch::reject;
    if(calibrated&&error>packet_check_limit_hz)return PacketMatch::acquisition;
    return PacketMatch::compatible;
}

// A single crossing of two wide search bands cannot identify a packet.
// Veto comparable Doppler tracks, keeping a distinct target trajectory
// available for screening against the measured burst sequence.
inline bool packet_overlap(const Orbit& target,Adjustment target_phase,const Orbit& other,
                           Adjustment other_phase,Site site,double utc,double rf) {
    constexpr double hz=145825000.,scale=hz/299792.458;
    const auto a=adjusted_position(target,utc,site,target_phase);
    const auto b=adjusted_position(other,utc,site,other_phase);
    if(!a||!b||b->elevation_deg<0.)return false;
    const double now=(a->range_rate_km_s-b->range_rate_km_s)*scale;
    const bool rival=std::abs(rf-hz+b->range_rate_km_s*scale)<=beacon_search_radius_hz;
    // A wide, stale-target search must not acquire a rival's normal track.
    if(rival&&std::abs(rf-hz+a->range_rate_km_s*scale)>beacon_search_radius_hz)return true;
    if(!rival&&std::abs(now)>24.)return false;
    for(const double dt:{-30.,30.}) {
        const auto t=utc+dt;
        const auto a=adjusted_position(target,t,site,target_phase);
        const auto b=adjusted_position(other,t,site,other_phase);
        if(!a||!b||b->elevation_deg<0.)continue;
        const double separation=(a->range_rate_km_s-b->range_rate_km_s)*scale;
        if(std::abs(separation-now)>24.)return false;
    }
    return true;
}

// A wide capture alone cannot associate a burst with an old orbit. For an
// off-center FM hit, try one local phase displacement at the *first* hit,
// then hold it fixed while the physical RF and audio must demonstrate
// motion. Re-solving on every burst would fit stationary interference too.
// This search cue is never exported, applied to a dial or passed to the fit.
struct AcquisitionArc {
    std::optional<double> shift;
    double since = 0.;
    bool horizon = false;
    struct Prediction { double hz; bool restart; };
    std::optional<Prediction> predict(const Orbit& orbit, Site site, double utc,
                                      double frequency, double rf, double nominal, bool stale,
                                      PacketMatch match=PacketMatch::compatible) {
        const double window=sonate_packet(orbit.norad(),frequency)?BeaconTrack::packet_window:90.;
        const bool restart = !shift || utc < since || utc - since > window;
        const bool outside = match==PacketMatch::horizon;
        if (!stale || (!outside && (restart || !horizon) && std::abs(rf - nominal) <= beacon_search_radius_hz)) {
            if(outside)return {};
            const bool recenter = shift.has_value();
            shift.reset();
            horizon=false;
            return Prediction{nominal, recenter};
        }
        const auto displaced = [&](double seconds) {
            return adjusted_position(orbit, utc, site, {seconds, 0., utc});
        };
        const auto hz = [&](const Position& p) {
            return frequency * (1. - p.range_rate_km_s / 299792.458);
        };
        double trial = shift.value_or(0.);
        if (outside) {
            // Do not extrapolate a whole revolution to find a convenient
            // carrier. Limit the along-track trial to the same displacement
            // scenario as the frequency screen, then freeze it across hits.
            const double limit=std::min(packet_phase_limit_s,
                sonate_displacement_km(orbit,utc,orbit.epoch_utc(),nullptr)/7.5);
            if(!restart&&std::abs(trial)>limit)return {};
            double best=beacon_search_radius_hz;
            const auto test=[&](double seconds) {
                if(std::abs(seconds)>limit)return;
                const auto point=displaced(seconds);
                if(!point||point->elevation_deg<0.)return;
                const double error=std::abs(hz(*point)-rf);
                if(error<=best) {best=error;trial=seconds;}
            };
            if(restart) {
                trial=0.;
                for(int i=-8;i<=8;++i)test(limit*i/8.);
                if(!trial)return {};
                for(double step=limit/16.;step>.01;step*=.5) {
                    const double center=trial;
                    test(center-step);
                    test(center+step);
                }
            }
        } else if (restart) {
            // Downlink Doppler falls through a LEO pass. Limit the trial
            // to three minutes of phase in either direction.
            double lo = -packet_phase_limit_s, hi = packet_phase_limit_s;
            for (int n = 0; n < 14; ++n) {
                trial = .5 * (lo + hi);
                const auto p = displaced(trial);
                if (!p) return {};
                if (hz(*p) > rf) lo = trial;
                else hi = trial;
            }
        }
        const auto p = displaced(trial);
        if (!p || p->elevation_deg < 0 ||
            std::abs(hz(*p) - rf) > beacon_search_radius_hz) return {};
        if (restart) {
            shift = trial;
            since = utc;
            horizon = false;
        }
        horizon |= outside;
        return Prediction{hz(*p), restart};
    }
};

// Per monitored packet service. Nothing here is a station identity or a
// prediction. Only motion-confirmed measurements enter Recovery and disk.
struct PacketHistory {
    enum class Source { live, saved_rf };
    using Point = std::pair<double,double>;
    using Pair = std::array<Point,2>;
    struct Hit {
        double utc, rf, residual;
        std::optional<double> audio;
    };
    std::deque<Pair> pairs;
    std::vector<Point> staged;
    double last_attempt = 0., last_motion = 0.;
    std::deque<Hit> pending, displaced;
    std::optional<Orbit> reference;
    Adjustment phase{};
    AcquisitionArc arc;

    // A rolling fit must not replace a checked trajectory by reusing one
    // of its validation passes alongside a single new, displaced visit.
    // The fitter reserves the newest two complete passes as holdouts.
    static double sample_time(const Point& p) {return p.first;}
    static double sample_time(const fitting::Reading& p) {return p.utc;}
    static bool fresh_holdouts(const auto& samples,double verified,double gap) {
        double previous=verified;
        unsigned passes=0;
        for(const auto& sample:samples) {
            const double utc=sample_time(sample);
            if(utc<=verified)continue;
            if(utc-previous>gap&&++passes==2)return true;
            previous=utc;
        }
        return false;
    }

    // Never combine provisional RF residuals measured in different frames.
    // Confirmed absolute measurements in Recovery remain valid.
    void use_reference(BeaconTrack& track,const Orbit& orbit,Adjustment adjustment) {
        if(reference&&reference->same_propagator(orbit)&&phase==adjustment)return;
        if(reference) {
            track.reset();
            *this={};
        }
        reference=orbit;
        phase=adjustment;
    }

    // Return only earlier, motion-confirmed contributors. The caller
    // supplies the current sample once, after any retained onsets.
    std::vector<Point> contributors(BeaconTrack& track,BeaconTrack::Motion& motion,Hit hit,
            const Orbit& orbit,Site site,double hz,bool packet,bool eligible,bool curve,
            PacketMatch match=PacketMatch::compatible,const ObservedOrbit* checked=nullptr,
            Source source=Source::live) {
        using Motion=BeaconTrack::Motion;
        const auto gap=std::max(1800.,.4*orbit.period_seconds());
        const bool search=match==PacketMatch::acquisition;
        auto& hits=search?displaced:pending;
        const double window=packet?BeaconTrack::packet_window:90.;
        while(!hits.empty()&&(hit.utc-hits.front().utc>window||hits.size()>=192))hits.pop_front();
        // One onset per four seconds even across overlapping audio windows.
        if(motion==Motion::provisional&&(!packet||hits.empty()||hit.utc-hits.back().utc>=4.))
            hits.push_back(hit);
        if(packet&&hits.size()>5)hits.pop_front();
        if(packet&&eligible&&!search) {
            if(motion==Motion::provisional&&!track.disputed(hit.utc)&&!arc.shift&&hits.size()==2)
                provisional(hits,gap);
            else disqualify(hit.utc,gap);
        }
        if(!eligible||track.disputed(hit.utc))return {};
        // A displaced candidate has no vote on the incumbent. Require the
        // five-burst shape test even when the other carrier is itself moving.
        const bool curved=packet&&motion==Motion::provisional&&
            (search||(curve&&!arc.shift&&!track.recent(hit.utc)))&&
            !hits.empty()&&hits.back().utc==hit.utc&&moving_arc(hits,orbit,site,hz,search?checked:nullptr,source);
        if(curved)motion=Motion::moving;
        std::vector<Point> result;
        if(motion==Motion::moving) {
            if(curved||track.onset())for(const auto& h:hits)
                if(hit.utc-h.utc>=4.&&(curved||std::abs(h.residual-hit.residual)<=12.))
                    result.emplace_back(h.utc,h.rf);
            hits.clear();
        }
        return result;
    }

    // On a steep pass even a few seconds of phase error can bend the
    // observed arc outside the narrow constant-offset motion test. Search
    // the *shape* of five distinct bursts, without substituting model RF
    // or learning an oscillator bias from their apparent displacement.
    static bool moving_arc(const std::deque<Hit>& hits, const satellite::Orbit& orbit,
                           satellite::Site site, double ref,const ObservedOrbit* checked,Source source=Source::live) {
        if (hits.size()!=5 || hits.back().utc-hits.front().utc<35. ||
            hits.front().rf-hits.back().rf<200.) return false;
        double low=hits.front().residual, high=low;
        for (std::size_t i=0;i<hits.size();++i) {
            const auto& h=hits[i];
            if (i && (h.utc-hits[i-1].utc<4. || hits[i-1].rf-h.rf<16.))return false;
            // Numeric files contain no physical audio. Recheck RF shape
            // only for seeding, never to renew a model or learn a trim.
            if(source==Source::live) {
                if(!h.audio)return false;
                for(std::size_t j=0;j<i;++j)
                    if(std::abs(*h.audio-*hits[j].audio)<16.)return false;
            }
            low=std::min(low,h.residual);
            high=std::max(high,h.residual);
        }
        if (high-low<24.) return false;
        double best=1.e12, shift=0.;
        const auto compare=[&](double seconds) {
            double mean=0., sum=0.;
            unsigned n=0;
            for (const auto& h:hits) {
                auto p=satellite::adjusted_position(orbit,h.utc,site,{seconds,0.,hits.front().utc});
                if (!p || p->elevation_deg<0.) return;
                const double delta=h.rf-ref*(1.-p->range_rate_km_s/299792.458)-mean;
                mean+=delta/(++n);
                sum+=delta*delta*(n-1)/n;
            }
            // The candidate must explain the shift with orbital motion
            // while retaining the already calibrated packet intercept.
            if (checked&&std::abs(mean-checked->bias_hz)>packet_check_limit_hz)return;
            if (std::abs(mean)<=satellite::beacon_search_radius_hz && sum<best) {
                best=sum;
                shift=seconds;
            }
        };
        for (int s=-15;s<=15;++s) compare(s);
        for (double step=.5;step>=.03125;step*=.5) {
            const double center=shift;
            if (center-step>=-15.) compare(center-step);
            if (center+step<=15.) compare(center+step);
        }
        return best<5.*4.*4.;
    }

    void provisional(const std::deque<Hit>& hits, double gap) {
        if (hits.size()!=2) return;
        const auto& first=hits.front();
        const auto& last=hits.back();
        const auto span=last.utc-first.utc;
        if (span<20. || span>90. || first.utc-last_motion<=gap ||
            first.rf-last.rf<80. || std::abs(first.residual-last.residual)>8. ||
            !first.audio || !last.audio || std::abs(*first.audio-*last.audio)<32. ||
            (!pairs.empty() && first.utc-pairs.back()[1].first<=gap)) return;
        if (pairs.size()>=satellite::fitting::maximum_arcs) pairs.pop_front();
        pairs.push_back({Point{first.utc,first.rf},Point{last.utc,last.rf}});
    }

    void disqualify(double utc, double gap) {
        if (!pairs.empty() && utc-pairs.back()[1].first<=gap) pairs.pop_back();
    }

    // Supplemental renewal evidence must agree with a frozen, verified
    // orbit and its original transmitter offset. Check both endpoints
    // independently, never the local search hint, and exclude this pass.
    unsigned corroborating_pairs(const satellite::Orbit& orbit, satellite::Site site, double ref,
                                 double bias, double verified, double utc, double gap) const {
        unsigned count=0;
        for (const auto& pair:pairs) {
            if (pair.front().first<=verified+gap || pair.back().first>=utc-gap) continue;
            for (const auto& [time,hz]:pair) {
                auto p=orbit.at(time,site);
                if (!p||p->elevation_deg<0.||
                    std::abs(hz-ref*(1.-p->range_rate_km_s/299792.458)-bias)>6.) return 0;
            }
            ++count;
        }
        return count;
    }

    // A quiet spacecraft can take more than 42 days to fill the rolling
    // history. Exclude only whole, time-expired visits before partitioning.
    static std::size_t recent(std::vector<Point>& complete, double utc, double gap) {
        std::size_t count=0, expired=0;
        for (std::size_t i=0;i<complete.size();++i) {
            if (i && complete[i].first-complete[i-1].first<=gap) continue;
            if (utc-complete[i].first>satellite::fitting::arc_history_seconds) continue;
            if (count++==0) expired=i;
        }
        if (!count) complete.clear();
        else if (expired) complete.erase(complete.begin(),complete.begin()+expired);
        return count;
    }

    std::vector<Point> training(const std::vector<Point>& complete, std::size_t count,
                                double utc, double gap) {
        if (count<3 || count>=5 || complete.empty() || complete.back().first!=utc ||
            utc-last_attempt<=gap) return {};
        // Partition by physical pass *before* selecting pairs. Both most
        // recent complete visits are reserved, including every measurement.
        double cutoff=complete.back().first;
        unsigned visits=1;
        for (auto it=complete.rbegin()+1;it!=complete.rend();++it) {
            if (cutoff-it->first>gap && ++visits>2) break;
            cutoff=it->first;
        }
        auto result=complete;
        for (auto it=pairs.rbegin();it!=pairs.rend();++it) {
            if (utc-(*it)[0].first>satellite::fitting::arc_history_seconds) break;
            if (cutoff-(*it)[1].first<=gap) continue;
            result.insert(result.end(),it->begin(),it->end());
            if (count+(result.size()-complete.size())/2>=satellite::fitting::maximum_arcs) break;
        }
        const auto included_pairs=(result.size()-complete.size())/2;
        if (count+included_pairs/2<5) return {};
        last_attempt=utc;
        std::ranges::sort(result);
        return result;
    }

    // An isolated three-burst return still rechecks a frozen orbit. Avoid
    // ejecting a full passive pass to make room for it in a rich history.
    // Stop protecting old data if traffic has become persistently sparse.
    bool defer(const std::vector<Point>& saved, double utc, double rf, double gap) {
        last_motion=utc;
        if (!staged.empty() && utc-staged.back().first>gap) staged.clear();
        if (staged.empty()) {
            if (saved.size()<36 || utc-saved.back().first<=gap ||
                utc-saved.back().first>7.*86400. ||
                utc-saved.front().first>satellite::fitting::arc_history_seconds) return false;
            std::size_t passes=0, first=0;
            for (std::size_t j=1;j<=saved.size();++j) {
                if (j<saved.size() && saved[j].first-saved[j-1].first<=gap) continue;
                if (j-first<6 || saved[j-1].first-saved[first].first<40.) return false;
                first=j;
                ++passes;
            }
            if (passes<6) return false;
        }
        if (!staged.empty() && utc-staged.back().first<4.) return true;
        // A close sequence is the beginning of a dense arc. Release
        // promptly at the normal three-point threshold. Keep the wider
        // sparse recheck cadence separate until it, too, becomes dense.
        if (staged.size()==5 || (staged.size()==2 && utc-staged.front().first<70.)) return false;
        staged.emplace_back(utc,rf);
        return true;
    }
};

} // namespace datapump::satellite
