#pragma once

#include "datapump/satellite/fitting.hpp"
#include "datapump/satellite/frequency_reference.hpp"
#include "datapump/satellite/recovery.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <optional>
#include <vector>

namespace datapump::tunnel {

// Per monitored packet service. Nothing here is a station identity or a
// prediction. Only motion-confirmed measurements enter Recovery and disk.
struct PacketHistory {
    using Point = std::pair<double,double>;
    using Pair = std::array<Point,2>;
    struct Hit {
        double utc, rf, residual;
        std::optional<double> audio;
    };
    std::deque<Pair> pairs;
    std::vector<Point> staged;
    double last_attempt = 0., last_motion = 0.;

    // On a steep pass even a few seconds of phase error can bend the
    // observed arc outside the narrow constant-offset motion test. Search
    // the *shape* of five distinct bursts, without substituting model RF
    // or learning an oscillator bias from their apparent displacement.
    static bool moving_arc(const std::deque<Hit>& hits, const satellite::Orbit& orbit,
                           satellite::Site site, double ref) {
        if (hits.size()!=5 || hits.back().utc-hits.front().utc<35. ||
            hits.front().rf-hits.back().rf<200.) return false;
        double low=hits.front().residual, high=low;
        for (std::size_t i=0;i<hits.size();++i) {
            const auto& h=hits[i];
            if (!h.audio || (i && (h.utc-hits[i-1].utc<4. || hits[i-1].rf-h.rf<16.))) return false;
            for (std::size_t j=0;j<i;++j)
                if (std::abs(*h.audio-*hits[j].audio)<16.) return false;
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

} // namespace datapump::tunnel
