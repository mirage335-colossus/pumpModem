#include "fast/fsk_active_quaternary_transition.hpp"
#include "fast/fsk_active_terminal_probe.hpp"
#include "fast/fsk_noise_tail_match.hpp"
#include "fast/fsk_schedule.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>
#include <random>
#include <stdexcept>

namespace fsk=datapump::fast::fsk;
namespace active=fsk::active;
namespace cal=active::calibration;

namespace {

constexpr auto slots=active::quaternary_closing_pilot_slots;
constexpr unsigned memory=active::quaternary_transition_memory;
constexpr long double period=4.L/125;
constexpr auto tau=2*std::numbers::pi_v<long double>;
constexpr std::array signed_product{1,-1,-1,1};
constexpr long double amplitude=.40L;

void check(bool pass,const char* reason) {
    if(!pass)throw std::runtime_error(reason);
}

long double distance(std::span<const float> a,std::span<const float> b) {
    long double square=0.L;
    for(std::size_t n=0;n<a.size();++n) {
        const auto difference=static_cast<long double>(a[n])-b[n];
        square+=difference*difference;
    }
    return std::sqrt(square);
}

void long_causal_path(unsigned rate,long double ppm,unsigned seed) {
    constexpr long double direct_epoch=7461.375L;
    constexpr std::array delay_seconds{0.L,.01527L,.12340L,.22426L};
    constexpr std::array gain{.9L,.08L,.12L,.022L};
    const auto samples_per_slot=rate*period/(1.L+ppm*1.e-6L);
    const auto phase_epoch=direct_epoch-.02135L*rate;
    const auto at=[&](long double slot) {
        return static_cast<std::uint64_t>(std::llround(direct_epoch+slot*samples_per_slot));
    };
    const auto alternate=[](std::int64_t slot){return slot%2?-1.L:1.L;};
    const auto source=[&](long double native_tick,bool continuing,int forced_sign) {
        const auto s=(native_tick-direct_epoch)/samples_per_slot;
        const auto group_slot=static_cast<std::int64_t>(std::floor(s));
        const auto cycles=alternate(group_slot);
        const auto seconds=period*(s-group_slot);
        const auto tone=[&](unsigned j) {
            // Independent real generator with exact half-cycle closure.
            return std::cos(tau*(3953.125L+31.25L*j)*seconds);
        };
        if(group_slot<0)return amplitude*cycles*tone(static_cast<unsigned>(group_slot)&3U);
        if(group_slot<static_cast<std::int64_t>(active::public_word.size()))
            return amplitude*cycles*tone(active::public_word[group_slot]);
        if(group_slot<slots)
            return amplitude*cycles*tone(active::quaternary_closing_word[group_slot-active::public_word.size()]);
        if(continuing)
            return amplitude*cycles*tone(active::public_word[(group_slot-slots)%active::public_word.size()]);
        const auto sign=forced_sign?forced_sign:active::terminal_probe_sign(group_slot-slots,4);
        long double product=0.L;
        for(unsigned j=0;j<4;++j)product+=signed_product[j]*tone(j);
        return amplitude*active::terminal_probe_gain(4)*cycles*product*sign;
    };
    const auto received=[&](std::uint64_t tick,bool continuing=false,int forced_sign=0) {
        long double sample=0.L;
        for(unsigned j=0;j<gain.size();++j)
            sample+=gain[j]*source(tick-delay_seconds[j]*rate,continuing,forced_sign);
        return static_cast<float>(sample);
    };
    // Evaluate the actual first stable sign change after the opening
    // doublets and washout. No marker PCM participates in training.
    const auto first_sign=active::terminal_probe_sign(active::terminal_probe_coded_symbols,4);
    auto reversal=static_cast<unsigned>(active::terminal_probe_coded_symbols+1);
    while(reversal<fsk::active_terminal_symbol_count&&
          active::terminal_probe_sign(reversal,4)==first_sign)++reversal;
    check(reversal>=memory&&reversal<fsk::active_group_symbols,"Unexpected first sustained sign reversal");
    std::vector<float> recorded(at(slots+reversal+memory+3));
    std::mt19937 noise_source(seed);
    std::normal_distribution<float> noise(0.,.0035);
    for(std::size_t i=0;i<recorded.size();++i)recorded[i]=received(i)+noise(noise_source);

    const cal::BinaryCalibrationGrid grid{phase_epoch,samples_per_slot,rate};
    const auto fit=cal::fit_quaternary_transition(recorded,0,grid);
    check(fit.has_value()&&fit->fitted_slots==45,"Expected full rank with three independent holdouts");
    check(fit->normal_inverse_defect_upper<1.e-10&&fit->fit_prediction_roundoff_l2_upper<1.e-4&&
          fit->signed_prediction_factor<1.4&&fit->legal_prediction_factor<.904,
          "Quaternary transition or legal-row conditioning exceeded the expected geometry");
    const auto training_rms=fit->training_residual_l2/std::sqrt(fit->fitted_slots*fit->samples_per_slot);
    const auto holdout_rms=*std::ranges::max_element(fit->holdout_residual_l2)/std::sqrt(fit->samples_per_slot);
    check(training_rms<.006&&holdout_rms<.009,"Long ring could not predict the actual independent legal holdouts");

    auto altered=recorded;
    std::ranges::fill(std::span(altered).subspan(at(slots-1.7L),fit->samples_per_slot/4),.75F);
    const auto corrupted=cal::fit_quaternary_transition(altered,0,grid);
    check(corrupted.has_value()&&corrupted->coefficients==fit->coefficients&&
          *std::ranges::max_element(corrupted->holdout_residual_l2)>15.*holdout_rms*std::sqrt(fit->samples_per_slot),
          "A changed holdout entered the training fit or escaped detection");

    fsk::TerminalNoiseMatcher filter(rate);
    const auto halo=filter.fsk_filter_padding();
    const auto first=at(slots+reversal-.7L),past=at(slots+reversal+memory);
    const auto width=past-first;
    std::vector<float> predicted(width+2*halo),steady(predicted.size()),y(width),p(width),s(width);
    for(std::size_t i=0;i<predicted.size();++i) {
        const auto native=first-halo+i;
        const auto actual_slot=static_cast<std::int64_t>(std::floor((native-direct_epoch)/samples_per_slot))-slots;
        steady[i]=received(native,false,active::terminal_probe_sign(actual_slot,4));
    }
    check(cal::predict_quaternary_marker(*fit,predicted,first-halo,slots),
          "Complete raw halo unavailable for the calibrated terminal");
    check(filter.filter_signed_tones(predicted,p)&&filter.filter_signed_tones(steady,s)&&
          filter.filter_signed_tones(std::span(recorded).subspan(first-halo,predicted.size()),y),
          "Failed matched native signed filter");
    const auto unmodeled=distance(y,s),conditioned=distance(y,p);
    check(unmodeled>4.*conditioned,"Calibrated marker could not explain the long causal transient");

    // The ordinary legal continuation uses the original word, not the
    // appended closure extension. Its prediction is independently checked.
    constexpr auto guard_slot=slots;
    const auto guard_first=at(guard_slot+10.),guard_past=at(guard_slot+11.25);
    std::vector<float> legal(guard_past-guard_first),expected(legal.size());
    check(cal::predict_quaternary_guard(*fit,legal,guard_first,guard_slot),
          "Ordinary continuing waveform was outside the declared causal mesh");
    for(std::size_t i=0;i<expected.size();++i)expected[i]=received(guard_first+i,true);
    check(distance(legal,expected)<.025*std::sqrt(legal.size()),
          "Ordinary legal prediction did not follow the actual continuing waveform");
    std::stop_source canceled;
    canceled.request_stop();
    check(!cal::fit_quaternary_transition(recorded,0,grid,canceled.get_token())&&
          !cal::predict_quaternary_marker(*fit,predicted,first-halo,slots,canceled.get_token()),
          "Canceled calibration returned a model or usable waveform");
    std::cout<<"rate="<<rate<<" ppm="<<ppm<<" sign_factor="<<fit->signed_prediction_factor
        <<" legal_factor="<<fit->legal_prediction_factor<<" holdout_rms="<<holdout_rms
        <<" stationary_fit_improvement="<<unmodeled/conditioned<<'\n';
}

}

int main() try {
    long_causal_path(44100,-360.,189205);
    long_causal_path(48000,360.,439453);
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
