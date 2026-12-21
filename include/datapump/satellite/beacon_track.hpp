#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <deque>
#include <optional>
#include <utility>

namespace datapump::satellite {

// Short, local comparison of a narrow peak with two competing trajectories.
// Supply the *absolute* received RF and the geometric Doppler prediction,
// before any dial-centering bias. Use one tracker per mode and receiver.
// Neither a moving peak nor a stable offset establishes spacecraft identity.
class BeaconTrack {
public:
    enum class Motion { provisional, stationary, moving };

    void reset() { *this = BeaconTrack{}; }

    // Receiver reacquisition only. This combines all local frequency errors,
    // including oscillator, station position, spacecraft and prediction error.
    // Never subtract it from measurements supplied to the orbit fit.
    std::optional<double> bias(double utc) const {
        if (!bias_ || !(utc >= bias_utc_ && utc < bias_utc_ + 86400.)) return {};
        return bias_;
    }

    // A later arc checks the old center before updating it. This is a
    // frequency innovation in Hz, not an independent orbit measurement.
    std::optional<double> previous_error(double utc) const {
        if(!innovation_||utc<checked_utc_||utc>=checked_utc_+86400.)return {};
        return innovation_;
    }
    bool disputed(double utc) const {return utc<ambiguous_until_;}

    // First measured peak of the newly confirmed narrow arc. Preserve
    // short-pass coverage without accepting an isolated early detection.
    std::optional<std::pair<double,double>> onset() const {return onset_;}

    Motion observe(double utc, double rf, double predicted, bool wide_scan=false) {
        onset_.reset();
        if (!std::isfinite(utc) || utc<0 || !valid_rf(rf) || !valid_rf(predicted))
            return Motion::provisional;
        if (!history_.empty() && utc<history_.back().utc) reset();
        if (wide_scan != scanning_) {
            history_.clear();
            scanning_=wide_scan;
        }
        while (!history_.empty() && utc-history_.front().utc>window)
            history_.pop_front();

        const Sample now{utc,rf,predicted};
        Support fixed(now), moving(now);
        // At most one vote per epoch, independent of the number of FFT
        // peaks, duplicates, or repeated events for a single tone.
        for (auto it=history_.rbegin();it!=history_.rend();++it) {
            if (std::abs(it->rf-rf)<=tolerance) fixed.add(*it);
            if (std::abs(it->residual()-now.residual())<=tolerance) moving.add(*it);
        }
        Motion result=Motion::provisional;
        if (fixed.count>=3 && (fixed.expected_span>=excursion ||
                              (wide_scan && fixed.seconds>=15))) {
            // Suppress ambiguous crossings of an already persistent carrier.
            result=Motion::stationary;
        } else if (moving.count>=3 && moving.expected_span>=excursion &&
                   moving.rf_span>=excursion && moving.interior()) {
            result=Motion::moving;
            if(!wide_scan && utc-last_moving_>window && std::abs(now.residual())<=500.)
                onset_={{moving.earliest.utc,moving.earliest.rf}};
            last_moving_=utc;
            if (!wide_scan && moving.count>=4 && std::abs(now.residual())<=500.)
                learn(utc,moving.median());
        } else if (wide_scan && falling_arc(now)) {
            result=Motion::moving;
        }
        if (history_.size()>=max_samples) history_.pop_front();
        history_.push_back(now);
        return result;
    }

private:
    // Screening tolerances in Hz, against 7.8125 Hz FFT bins. Require motion
    // beyond both sides of the matching window before choosing a trajectory.
    static constexpr double tolerance=12., excursion=32., window=90.;
    static constexpr std::size_t max_samples=192;
    struct Sample {
        double utc,rf,predicted;
        double residual() const { return rf-predicted; }
    };
    struct Support {
        Sample current,earliest;
        std::array<double,max_samples+1> residuals;
        std::size_t count=1;
        double last,seconds=0,rf_span=0,expected_span=0,near_span=0;
        explicit Support(Sample now):current(now),earliest(now),last(now.utc) { residuals[0]=now.residual(); }
        void add(Sample prior) {
            if (last-prior.utc<.9) return;
            last=prior.utc;
            if(current.utc-prior.utc<=10.)earliest=prior;
            seconds=current.utc-last;
            const double step=std::abs(current.rf-prior.rf);
            rf_span=std::max(rf_span,step);
            if (step>tolerance && (!near_span || step<near_span)) near_span=step;
            expected_span=std::max(expected_span,std::abs(current.predicted-prior.predicted));
            residuals[count++]=prior.residual();
        }
        // Two adjacent fixed carriers can exchange dominance while staying
        // inside the Doppler fit tolerance. Require a third resolved level.
        bool interior() const { return near_span>0 && rf_span-near_span>tolerance; }
        double median() {
            std::sort(residuals.begin(),residuals.begin()+count);
            return .5*(residuals[(count-1)/2]+residuals[count/2]);
        }
    };
    static bool valid_rf(double hz) {
        return std::isfinite(hz) && hz>=1e6 && hz<=1e11;
    }
    void learn(double utc, double center) {
        if (std::abs(center)>500.) return;
        const double gap=utc-bias_utc_;
        if (bias_ && gap>=1800 && gap<86400.) {
            innovation_=center-*bias_;
            checked_utc_=utc;
        }
        if (bias_ && gap<86400. && std::abs(center-*bias_)>2*tolerance) {
            // Simultaneous moving candidates or a later arc incompatible
            // with the old center. Return to the geometric dial first.
            bias_.reset();
            ambiguous_until_=utc+window;
        } else if (utc>=ambiguous_until_) {
            bias_=center;
            bias_utc_=utc;
        }
    }
    bool falling_arc(Sample now) const {
        // A stale prediction can put the pass on the wrong part of the
        // Doppler curve. During wide search also accept a short falling RF
        // arc with two independent interior hits. Do not learn an offset.
        for (auto first=history_.rbegin();first!=history_.rend();++first) {
            const double span=now.utc-first->utc, drop=first->rf-now.rf;
            if (span>20.) break;
            if (span<3. || drop<excursion || drop/span>500.) continue;
            double last=now.utc;
            unsigned interior=0;
            bool resolved=false;
            for (auto it=history_.rbegin();it!=first;++it) {
                if (last-it->utc<.9 || it->utc-first->utc<.9) continue;
                const double expected=now.rf+drop*(now.utc-it->utc)/span;
                if (std::abs(it->rf-expected)>tolerance) continue;
                last=it->utc;
                if (it->rf-now.rf>tolerance && first->rf-it->rf>tolerance) resolved=true;
                if (++interior>=2 && resolved) return true;
            }
        }
        return false;
    }

    std::deque<Sample> history_;
    std::optional<double> bias_,innovation_;
    double checked_utc_=0,last_moving_=-window;
    std::optional<std::pair<double,double>> onset_;
    double bias_utc_=0, ambiguous_until_=0;
    bool scanning_=false;
};
}
