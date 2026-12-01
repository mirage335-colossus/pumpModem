#include "fast/fsk_active_binary_transition.hpp"

#include "fast/fsk_active_terminal_probe.hpp"
#include "fast/fsk_active_word.hpp"
#include "fast/fsk_noise_tail_match.hpp"
#include "fast/fsk_schedule.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <numbers>
#include <random>
#include <stdexcept>

namespace fsk=datapump::fast::fsk;
namespace active=fsk::active;
namespace cal=active::calibration;

namespace {

constexpr auto word=active::public_word_for(2);
constexpr auto tau=2*std::numbers::pi_v<long double>;
constexpr long double amplitude=.4L;
constexpr auto probe=amplitude*active::terminal_probe_gain(2);

void check(bool value,const char* reason) {
    if(!value)throw std::runtime_error(reason);
}

long double l2(std::span<const float> a,std::span<const float> b) {
    long double energy=0.;
    for(unsigned i=0;i<a.size();++i) {
        const auto difference=static_cast<long double>(a[i])-b[i];
        energy+=difference*difference;
    }
    return std::sqrt(energy);
}

void simulate(std::uint32_t rate,double clock,unsigned memory,unsigned seed) {
    constexpr long double epoch=4857.375L;
    constexpr double gain[]{.53,.18,.09,.035,.029,-.015,.012,.010,.009,.005};
    constexpr long double delay_ms[]{0.,14.7,29.92,61.25,96.432,124.95,156.213,182.511,209.86,232.65};
    auto slots=static_cast<long double>(rate)*fsk::symbol_period/(1.+clock*1.e-6L);
    const auto width=std::llround(slots);
    const auto long_tail=memory==7?9U:10U;
    auto tick=[&](long double at) {return static_cast<std::uint64_t>(std::llround(epoch+at*slots));};
    auto emit=[&](long double seconds,bool steady,int forced_sign) {
        const auto number=static_cast<int>(std::floor(seconds/fsk::symbol_period));
        const auto offset=seconds-number*fsk::symbol_period;
        const auto a=std::cos(tau*3968.75L*offset),b=std::cos(tau*4031.25L*offset);
        if(steady)return probe*forced_sign*(a-b);
        if(number<0)return amplitude*((number&1)?a:b);
        if(number<28)return amplitude*(word[number]?b:a);
        return probe*active::terminal_probe_sign(number-28,2)*(a-b);
    };
    std::mt19937 rng(seed);
    std::normal_distribution<double> noise(0.,.001);
    const auto evaluate=[&](std::uint64_t n,bool steady=false,int forced_sign=0) {
        long double value=0.;
        for(unsigned i=0;i<long_tail;++i) {
            const auto seconds=(n-epoch-delay_ms[i]*1.e-3L*rate)/slots*fsk::symbol_period;
            value+=gain[i]*emit(seconds,steady,forced_sign);
        }
        return value;
    };
    std::vector<float> recording(tick(28+89));
    for(unsigned n=0;n<recording.size();++n)recording[n]=static_cast<float>(evaluate(n)+noise(rng));

    // Deliberately lead the first path by 13.6 ms, within causal support.
    // No postamble observations contribute to the fit.
    const auto receiver_grid=cal::BinaryCalibrationGrid{epoch-13.6e-3L*rate,slots,rate};
    const auto started=std::chrono::steady_clock::now();
    const auto fit=cal::fit_binary_transition(recording,0,receiver_grid,memory);
    check(fit.has_value(),"Causal pilot fit or holdout geometry unavailable");
    const auto train_rms=fit->training_residual_l2/std::sqrt(fit->fitted_slots*fit->samples_per_slot);
    const auto max_holdout=*std::ranges::max_element(fit->holdout_residual_l2)/std::sqrt(fit->samples_per_slot);
    check(train_rms<.0025&&max_holdout<.0025,"Legal holdout does not support the long stationary fit");
    auto corrupt=recording;
    for(auto& sample:std::span(corrupt).subspan(tick(26.1L),width/2))sample+=.25F;
    const auto negative=cal::fit_binary_transition(corrupt,0,receiver_grid,memory);
    check(negative.has_value()&&negative->coefficients==fit->coefficients&&
        (*std::ranges::max_element(negative->holdout_residual_l2))>25.*max_holdout*std::sqrt(fit->samples_per_slot),
        "Unexpected holdout perturbation changed the fit or escaped measured disparity");

    fsk::TerminalNoiseMatcher matcher(rate);
    const auto halo=matcher.fsk_filter_padding();
    // The actual sign edge lies inside this DATA-veto observation.
    const auto first=tick(28+43.85L),past=tick(28+44+7.5L);
    std::vector<float> raw_prediction(past-first+2*halo),raw_truth(raw_prediction.size()),raw_steady(raw_prediction.size());
    check(cal::predict_binary_marker(*fit,raw_prediction,first-halo,word.size()),
          "Prediction had incomplete causal support");
    for(unsigned n=0;n<raw_truth.size();++n) {
        const auto at=first-halo+n;
        raw_truth[n]=static_cast<float>(evaluate(at));
        raw_steady[n]=static_cast<float>(evaluate(at,true,
            active::terminal_probe_sign(static_cast<std::uint64_t>(std::floor((at-epoch)/slots-28)),2)));
    }
    std::vector<float> predicted(past-first),truth(past-first),steady(past-first);
    check(matcher.filter_signed_tones(raw_prediction,predicted)&&matcher.filter_signed_tones(raw_truth,truth)&&
          matcher.filter_signed_tones(raw_steady,steady),"Native signed filter didn't accept the same raw halo");
    const auto full_error=l2(truth,predicted),old_error=l2(truth,steady);
    check(old_error>4.*full_error,"Actual signed transition failed fourfold relative separation from stale steady state");
    const auto elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count();
    std::cout<<"rate="<<rate<<" clock="<<clock<<" memory="<<memory<<" ring_delay_ms="<<delay_ms[long_tail-1]
        <<" train_rms="<<train_rms<<" max_holdout_rms="<<max_holdout
        <<" native_signed_filter_l2_error="<<full_error<<" steady_model_error="<<old_error
        <<" improvement="<<old_error/full_error<<" signed_factor="<<fit->signed_prediction_factor
        <<" elapsed_s="<<elapsed<<'\n';
}

}

int main() try {
    simulate(44100,-360.,7,45361);
    simulate(48000,360.,8,79141);
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
