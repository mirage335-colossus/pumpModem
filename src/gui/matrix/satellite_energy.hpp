#pragma once

#include "datapump/matrix/link_plan.hpp"
#include "datapump/matrix/message.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace datapump::gui::matrix_ui::detail {

// Mean received power counts every placement. A few unusually bright
// placements also raise the variance of the native energy statistic. Use
// its existing saturation limit with the effective number of placements.
// The baseline interruption debit has already been charged by plan_link.
struct WordEnergy {
    std::vector<double> tones;
    double sum=0.,squares=0.,peak=0.;
    void clear() {
        tones.clear();
        sum=squares=peak=0.;
    }
    void add(double linear) {
        tones.push_back(linear);
        sum+=linear;
        squares+=linear*linear;
        peak=std::max(peak,linear);
    }
    double usable(const matrix::LinkPlan& plan) {
        const double retained=1.-plan.modeled_outage_fraction;
        if(tones.size()!=plan.profile.tone_count()||!(retained>0.&&retained<=1.))return 0.;
        const auto count=std::size_t(std::round(retained*tones.size()));
        const double n=count,floor=plan.mfsk_minimum_tones;
        if(!(sum>0&&squares>0&&std::isfinite(squares)&&floor>=0&&n>floor))return 0.;
        // The link quote has already priced a flat signal surviving this
        // many placements. Use the weakest such subset to bound any gap
        // phase. Normalize to the survivors to avoid charging that gap twice.
        double s=sum,q=squares,high=peak;
        const auto end=tones.begin()+count;
        if(count<tones.size()) {
            std::nth_element(tones.begin(),end,tones.end());
            s=q=high=0.;
            for(std::size_t i=0;i<count;++i) {
                const double level=tones[i];
                s+=level;
                q+=level*level;
                high=std::max(high,level);
            }
        }
        // The receiver normalizes each base look. Do not let a brighter
        // tone make a sufficient path fail, or invalidate a lower power
        // bound for an RX disk. Price at most the observed power on each
        // tone. The maximum of S² - floor*Q (sum S, sum of squares Q)
        // under those bounds caps the brightest tones at S/floor.
        // This monotone envelope is a forecast, not a demodulator.
        if(high*floor>s) {
            std::sort(tones.begin(),end);
            s=q=0.;
            for(std::size_t i=0;i<count;++i) {
                const double k=n-i,level=tones[i];
                if(k<floor&&s<=(floor-k)*level) {
                    const double cap=s/(floor-k);
                    s+=k*cap;
                    q+=k*cap*cap;
                    break;
                }
                s+=level;
                q+=level*level;
            }
        }
        return std::sqrt(std::max(0.,(s*s-floor*q)/(n*(n-floor))));
    }
};

// Piecewise linear *power* at the orbit sample times. Integrate over
// physical tones, then assign them to the same lanes as the transmitter.
// Setup time is an uncertainty in the opening, never extra DATA energy.
class PassEnergy {
    std::vector<double> power;
public:
    void add(double db_hz) {power.push_back(std::pow(10.,db_hz/10.));}

    double level(const matrix::LinkPlan& plan,std::size_t words,double slack) const {
        const auto& p=plan.profile;
        constexpr double invalid=-std::numeric_limits<double>::infinity();
        const double tone=double(p.tone_samples())/p.iq_rate_hz();
        const double cadence=std::chrono::duration<double>(p.utc_opening_period()).count();
        const auto n=p.tone_count();
        const double span=double(words)*n*tone+slack;
        if(power.size()<2||!words||words>matrix::private_train_limit||!n||
           !(tone>0.&&slack>=0.&&span<=7200.&&cadence>=.5))
            return invalid;
        const auto cells=power.size()-1;
        const double scale=cells/span,step=tone*scale;
        // A tone normally lies in a single cell. Split the few that
        // straddle a knot, including long holds spanning several knots.
        const auto mean=[&](double left) {
            const double end=left+step;
            double integral=0.;
            while(left<end) {
                const auto i=std::min(std::size_t(left),cells-1);
                const double right=i+1==cells?end:std::min(end,double(i+1));
                integral+=(right-left)*(power[i]+(.5*(left+right)-i)*(power[i+1]-power[i]));
                left=right;
            }
            return integral/step;
        };
        double least=std::numeric_limits<double>::infinity();
        // The transmitter can only move by whole public UTC periods.
        const auto shifts=std::size_t(std::floor((slack+1.e-7)/cadence));
        WordEnergy energy;
        energy.tones.reserve(n);
        for(std::size_t word=0;word<words;++word) {
            const auto group=p.mfsk_group(words,word);
            for(std::size_t shift=0;shift<=shifts;++shift) {
                const double start=shift*cadence*scale+group.first*n*step;
                energy.clear();
                for(std::size_t k=0;k<n;++k) {
                    const auto slot=p.mfsk_interleaved_tone(word-group.first,k,group.depth);
                    energy.add(mean(start+slot*step));
                }
                least=std::min(least,energy.usable(plan));
                if(!(least>0.))return invalid;
            }
        }
        return 10.*std::log10(least);
    }
};

} // namespace datapump::gui::matrix_ui::detail
