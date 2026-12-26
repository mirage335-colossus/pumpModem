#pragma once

#include "datapump/satellite/frequency_reference.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <deque>
#include <iterator>
#include <optional>
#include <utility>

namespace datapump::satellite {

// Local comparison against orbital motion, stationary RF and stationary audio.
// Supply the *absolute* received RF and the geometric Doppler prediction,
// before any dial-centering bias. Use one tracker per mode and receiver.
// Neither a moving peak nor a stable offset establishes spacecraft identity.
class BeaconTrack {
public:
    enum class Motion { provisional, stationary, moving };

    BeaconTrack()=default;
    BeaconTrack(int norad,double frequency_hz):norad_(norad),frequency_hz_(frequency_hz) {}
    void reset() { *this = BeaconTrack{norad_,frequency_hz_}; }
    // Bind the catalog identity before measuring a carrier. A frequency or
    // spacecraft change retires all prior evidence, including local centers.
    void reference(int norad,double frequency_hz) {
        if(norad!=norad_||frequency_hz!=frequency_hz_)
            *this=BeaconTrack{norad,frequency_hz};
    }
    bool matches_reference(int norad,double frequency_hz) const {
        return norad==norad_ && frequency_hz==frequency_hz_;
    }

    // Receiver reacquisition only. This combines all local frequency errors,
    // including oscillator, station position, spacecraft and prediction error.
    // Never subtract it from measurements supplied to the orbit fit.
    std::optional<double> bias(double utc) const {
        if (!bias_ || !(utc >= bias_utc_ && utc < bias_utc_ + 86400.)) return {};
        return bias_;
    }

    // Narrowing requires independent passes. Each pass contributes one
    // center regardless of the number of FFT peaks in that pass. These are
    // local receive residuals, and include receiver and orbit errors.
    std::optional<double> stable_bias(double utc) const {
        const auto estimate=stable_estimate(utc);
        return estimate?std::optional{estimate->first}:std::nullopt;
    }
    std::optional<double> stable_radius_hz(double utc) const {
        const auto estimate=stable_estimate(utc);
        return estimate?std::optional{estimate->second}:std::nullopt;
    }

    // A later arc checks the old center before updating it. This is a
    // frequency innovation in Hz, not an independent orbit measurement.
    std::optional<double> previous_error(double utc) const {
        if(!innovation_||utc<checked_utc_||utc>=checked_utc_+86400.)return {};
        return innovation_;
    }
    bool disputed(double utc) const {return utc<ambiguous_until_;}
    bool recent(double utc) const {return bias(utc)&&utc-bias_utc_<window;}
    // Same-pass receiver centering needs more support than the normal local
    // tracking lock. This accessor is populated only by a sustained moving
    // line, with distinct epochs, long Doppler span and tightly clustered
    // residuals. A restored or earlier-pass bias has no such support stamp.
    std::optional<double> current_pass_bias(double utc) const {
        if(!current_pass_bias_||!std::isfinite(utc)||disputed(utc)||utc<current_pass_utc_||
           utc-current_pass_utc_>=window)return {};
        return current_pass_bias_;
    }

    // Saved samples still inform the multi-pass fit. Start the stricter
    // live-only test with the first genuinely new observation.
    void finish_restore() {
        current_pass_bias_.reset();
        if(!history_.empty())restored_through_=history_.back().utc;
    }

    // First measured peak of the newly confirmed arc. Preserve
    // short-pass coverage without accepting an isolated early detection.
    std::optional<std::pair<double,double>> onset() const {return onset_;}

    // physical_audio is measured against the actual receiver dial at the
    // peak time. A virtually dechirped tone cannot serve as this witness.
    // A regenerated packet service can emit isolated greetings 120 s
    // apart. Keep enough same-pass history for three, even with one loss.
    static constexpr double packet_window=365.;
    Motion observe(double utc, double rf, double predicted, bool wide_scan=false,
                   std::optional<double> physical_audio={},std::optional<double> peak_db={},
                   bool packet_service=false) {
        onset_.reset();
        if (!std::isfinite(utc) || utc<0 || !valid_rf(rf) || !valid_rf(predicted))
            return Motion::provisional;
        if ((!history_.empty() && utc<history_.back().utc) || (bias_ && utc<bias_utc_)) reset();
        if (wide_scan != scanning_) {
            history_.clear();
            scanning_=wide_scan;
        }
        const double span=packet_service&&!wide_scan?packet_window:window;
        while (!history_.empty() && utc-history_.front().utc>span)
            history_.pop_front();

        if (wide_scan || (physical_audio&&!std::isfinite(*physical_audio))) physical_audio.reset();
        if (wide_scan || (peak_db&&!std::isfinite(*peak_db))) peak_db.reset();
        Sample now{utc,rf,predicted,physical_audio,peak_db};
        // A local audio spur rides every dial step in reconstructed RF.
        // Use all independent hits at this audio frequency, including
        // those between steps that disagree with the moving RF hypothesis.
        double last_audio=utc,low=now.expected_audio(),high=low;
        std::size_t audio_votes=1,incumbent_votes=0;
        double last_incumbent=utc;
        const bool challenge=peak_db && bias_ && utc-bias_utc_<=window &&
            std::abs(now.residual()-*bias_)>tolerance;
        Support fixed(now), moving(now);
        // At most one vote per epoch, independent of the number of FFT
        // peaks, duplicates, or repeated events for a single tone.
        for (auto it=history_.rbegin();it!=history_.rend();++it) {
            if (physical_audio && it->audio && last_audio-it->utc>=.9 &&
                std::abs(*it->audio-*physical_audio)<=tolerance) {
                ++audio_votes;
                last_audio=it->utc;
                low=std::min(low,it->expected_audio());
                high=std::max(high,it->expected_audio());
            }
            if (std::abs(it->rf-rf)<=tolerance) fixed.add(*it);
            if (!it->candidate) continue;
            if (std::abs(it->residual()-now.residual())<=tolerance) moving.add(*it);
            if (challenge && last_incumbent-it->utc>=.9 && std::abs(it->residual()-*bias_)<=tolerance) {
                ++incumbent_votes;
                last_incumbent=it->utc;
            }
        }
        Motion result=Motion::provisional;
        const bool stationary_audio=audio_votes>=3 && high-low>=excursion;
        if (stationary_audio || (fixed.count>=3 && (fixed.expected_span>=excursion ||
                              (wide_scan && fixed.seconds>=15)))) {
            // Suppress ambiguous crossings of an already persistent carrier.
            result=Motion::stationary;
            now.stationary=true;
            if (peak_db) now.candidate=false;
        } else if (prefer_peak(now) && moving.count>=3 && moving.count>=incumbent_votes &&
                   moving.expected_span>=excursion &&
                   moving.rf_span>=excursion && moving.interior()) {
            result=Motion::moving;
            if(utc-last_moving_>window && (wide_scan||allowed_bias(now.residual())))
                onset_={{moving.earliest.utc,moving.earliest.rf}};
            last_moving_=utc;
            if (!wide_scan && moving.count>=4 && allowed_bias(now.residual())) {
                const auto center=moving.median();
                learn(utc,center);
                if (rs44_beacon(norad_,frequency_hz_) && !disputed(utc) &&
                    moving.last>restored_through_ && moving.count>=6 &&
                    moving.seconds>=15. && moving.scatter(center)<=tolerance) {
                    current_pass_bias_=center;
                    current_pass_utc_=utc;
                }
            }
        } else if (wide_scan) {
            if (auto first=falling_arc(now)) {
                result=Motion::moving;
                if (utc-last_moving_>window) onset_={{first->utc,first->rf}};
                last_moving_=utc;
            }
        }
        if (history_.size()>=max_samples) history_.pop_front();
        history_.push_back(now);
        return result;
    }

    // Only for the last arc of previously screened sparse measurements.
    // The final sample may sit near one edge of a coherent cluster. Test
    // the whole arc against its median, with no point selection or new
    // timestamp. Never override a prior lock or a disputed solution.
    void recheck_saved_arc() {
        if (scanning_ || history_.size()<4 || (bias_ && history_.back().utc-bias_utc_<=window)) return;
        const auto& last=history_.back();
        if (disputed(last.utc)) return;
        Support arc(last);
        for (auto it=std::next(history_.rbegin());it!=history_.rend();++it)
            arc.add(*it);
        if (arc.count!=history_.size() || arc.rf_span<excursion ||
            arc.expected_span<excursion || !arc.interior()) return;
        const double center=arc.median();
        for (const auto& s:history_) {
            if (s.peak_db || s.audio || s.stationary || !allowed_bias(s.residual()) ||
                std::abs(s.residual()-center)>tolerance) return;
        }
        learn(last.utc,center);
    }

private:
    // Screening tolerances in Hz, against 7.8125 Hz FFT bins. Require motion
    // beyond both sides of the matching window before choosing a trajectory.
    static constexpr double tolerance=12., excursion=32., window=90.;
    static constexpr std::size_t max_samples=192;
    struct Sample {
        double utc,rf,predicted;
        std::optional<double> audio,peak_db;
        bool candidate=true,stationary=false;
        double expected_audio() const { return audio.value_or(0.)-residual(); }
        double residual() const { return rf-predicted; }
    };
    // Strong keyed signals produce many weaker, short-lived spectral peaks.
    // Compare peaks within a UTC second. Keep contenders within 3 dB of
    // the strongest so that two comparable moving lines can still dispute
    // the lock. Preserve every hit for the competing RF/AF tests.
    // Sparse restored measurements already passed the live selection.
    bool prefer_peak(Sample& now) {
        if (!now.peak_db) return true;
        for(auto it=history_.rbegin();it!=history_.rend()&&it->utc>=std::floor(now.utc);++it) {
            if(!it->candidate||!it->peak_db) continue;
            if(*it->peak_db>*now.peak_db+3.) now.candidate=false;
            if(*now.peak_db>*it->peak_db+3.) it->candidate=false;
        }
        return now.candidate;
    }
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
        double scatter(double center) const {
            double result=0;
            for(std::size_t i=0;i<count;++i)result=std::max(result,std::abs(residuals[i]-center));
            return result;
        }
    };
    static bool valid_rf(double hz) {
        return std::isfinite(hz) && hz>=1e6 && hz<=1e11;
    }
    struct PassCenter {double last,updated; std::deque<double> centers;};
    static double median(std::deque<double> values) {
        std::sort(values.begin(),values.end());
        return .5*(values[(values.size()-1)/2]+values[values.size()/2]);
    }
    // Two Cedar Park visits to this specific RS-44 carrier differed by
    // 37–52 Hz. Allow modest motion *between* passes, never between
    // simultaneous candidates. No comparable evidence for other beacons.
    double pass_limit(double center) const {
        return rs44_beacon(norad_,frequency_hz_)&&center<=-1400.?64.:2*tolerance;
    }
    std::optional<std::pair<double,double>> stable_estimate(double utc) const {
        if(!std::isfinite(utc)||disputed(utc)||!bias(utc))return {};
        std::deque<double> centers;
        for(const auto& p:passes_)
            if(utc>=p.last&&utc-p.last<86400.)centers.push_back(median(p.centers));
        if(centers.size()<2)return {};
        const double center=median(centers);
        std::deque<double> errors;
        double max_error=0;
        for(double x:centers) {
            const double error=std::abs(x-center);
            errors.push_back(error);
            max_error=std::max(max_error,error);
        }
        // A disputed or drifting set should remain broad. This radius is a
        // screening allowance, not a calibrated confidence interval.
        if(max_error>pass_limit(center))return {};
        return std::pair{center,tolerance+std::max(max_error,1.4826*median(errors))};
    }
    void record_pass(double utc,double center) {
        while(!passes_.empty()&&utc-passes_.front().last>=86400.)passes_.pop_front();
        if(passes_.empty()||utc-passes_.back().last>=1800.) {
            if(passes_.size()>=8)passes_.pop_front();
            passes_.push_back({utc,utc,{center}});
        } else {
            auto& pass=passes_.back();
            pass.last=utc;
            // Avoid overweighting densely sampled passes. Retain at most
            // eight observations separated by ten seconds within a pass.
            if(utc-pass.updated>=10.) {
                if(pass.centers.size()>=8)pass.centers.pop_front();
                pass.centers.push_back(center);
                pass.updated=utc;
            } else if(pass.centers.size()==1)pass.centers.back()=center;
        }
    }
    bool allowed_bias(double hz) const {return beacon_bias_in_window(norad_,frequency_hz_,hz,500.);}
    void learn(double utc, double center) {
        if (!allowed_bias(center)) return;
        const double gap=utc-bias_utc_;
        if (bias_ && gap>=1800 && gap<86400.) {
            innovation_=center-*bias_;
            checked_utc_=utc;
        }
        const double limit=gap>=1800.?pass_limit(center):2*tolerance;
        if (bias_ && gap<86400. && std::abs(center-*bias_)>limit) {
            // Simultaneous moving candidates or a later arc incompatible
            // with the old center. Return to the geometric dial first.
            bias_.reset();
            passes_.clear();
            current_pass_bias_.reset();
            ambiguous_until_=utc+window;
        } else if (utc>=ambiguous_until_) {
            bias_=center;
            bias_utc_=utc;
            record_pass(utc,center);
        }
    }
    const Sample* falling_arc(Sample now) const {
        // A stale prediction can put the pass on the wrong part of the
        // Doppler curve. During wide search also accept a short falling RF
        // arc with two independent interior hits. Do not learn an offset.
        for (auto first=history_.rbegin();first!=history_.rend();++first) {
            const double span=now.utc-first->utc, drop=first->rf-now.rf;
            // Four independent hits from a two-on, five-off reference can
            // span 21 s, or 28 s with one missed cycle. Keep the same
            // absolute line-fit tolerance and resolved interior requirement.
            if (span>30.) break;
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
                if (++interior>=2 && resolved) return &*first;
            }
        }
        return nullptr;
    }

    int norad_=0;
    double frequency_hz_=0;
    std::deque<Sample> history_;
    std::deque<PassCenter> passes_;
    std::optional<double> bias_,innovation_;
    std::optional<double> current_pass_bias_;
    double current_pass_utc_=0,restored_through_=-1;
    double checked_utc_=0,last_moving_=-window;
    std::optional<std::pair<double,double>> onset_;
    double bias_utc_=0, ambiguous_until_=0;
    bool scanning_=false;
};
}
