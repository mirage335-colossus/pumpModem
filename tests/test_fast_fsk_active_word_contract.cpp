#include "fast/fsk_active_word.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>
#include <random>
#include <stdexcept>
#include <tuple>

using namespace datapump::fast::fsk::active;

namespace {

inline constexpr std::array<unsigned,28> fixture_word{
    0, 0, 0, 2, 2, 2, 0,
    1, 2, 2, 1, 2, 3, 0,
    0, 1, 1, 1, 2, 3, 3,
    1, 3, 1, 2, 3, 3, 3,
};
inline constexpr std::array<unsigned,28> binary_fixture_word{
    0, 0, 1, 1, 1, 0, 0,
    1, 0, 1, 1, 0, 1, 1,
    1, 0, 0, 0, 0, 0, 1,
    0, 1, 1, 1, 1, 0, 0,
};
inline constexpr auto fixture_word_for(unsigned tone_count) {
    return tone_count==2?binary_fixture_word:fixture_word;
}
constexpr std::size_t samples=64;
constexpr std::array<double,4> baseband{-46.875,-15.625,15.625,46.875};
constexpr std::array<double,2> binary_baseband{-31.25,31.25};

void check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

// Construct measured sample vectors independently using complete causal
// convolution. The 48 kHz signal has the same exact nominal phase closure
// as these normalized 2 kHz complex observations.
std::vector<Sample> observe(std::span<const unsigned> word,std::span<const Sample> taps,unsigned tone_count=4) {
    std::vector<Sample> sent,received;
    for (std::size_t q=0; q<word.size(); ++q) {
        const auto frequency=tone_count==2?binary_baseband[word[q]]:baseband[word[q]];
        const auto amplitude=tone_count==4&&(q&1)?-.4:.4;
        for (std::size_t n=0; n<samples; ++n)
            sent.push_back(amplitude*std::polar(1.,2.*std::numbers::pi*frequency*(n+.5)/2000.));
    }
    for (std::size_t n=0; n<sent.size(); ++n) {
        Sample value{};
        for (std::size_t d=0; d<taps.size()&&d<=n; ++d) value+=sent[n-d]*taps[d];
        received.push_back(tone_count==4&&((n/samples)&1)?-value:value);
    }
    return received;
}

double difference(std::span<const Sample> a,std::span<const Sample> b) {
    double value=0.;
    for (std::size_t i=0; i<a.size(); ++i) value+=std::norm(a[i]-b[i]);
    return std::sqrt(value);
}

void dense_fit(unsigned memory,unsigned tone_count) {
    constexpr std::array expected_leverage{
        std::array{6063u,11210u},std::array{246087u,295171u},std::array{6521725u,4383474u},
        std::array{12725079u,3360706u},
    };
    constexpr std::array binary_leverage{
        std::array{10u,71u},std::array{68u,355u},std::array{27u,110u},std::array{13u,40u},
    };
    const auto& leverage=tone_count==2?binary_leverage:expected_leverage;
    auto word=fixture_word_for(tone_count);
    const auto geometry=make_geometry(word,memory,word_holdouts,tone_count);
    const auto exact=std::sqrt(static_cast<double>(leverage[memory-1][0])/leverage[memory-1][1]);
    const auto bound=*std::ranges::max_element(geometry.amplification);
    check(bound>=exact&&bound<exact*1.000001,
          "Active FSK fresh-word numerical amplification did not cover the exact fixture");

    std::mt19937_64 rng(325075);
    std::uniform_real_distribution<> noise(-1.,1.);
    std::vector<Sample> taps(memory*samples+1);
    for (auto& tap:taps) tap=.025*Sample(noise(rng),noise(rng));
    taps.front()+=.5;
    taps.back()+=Sample(.8,.7);
    auto captured=observe(word,taps,tone_count);
    constexpr auto component_error=1.e-5;
    for (auto& sample:std::span(captured).subspan(memory*samples))
        sample+=component_error*Sample(noise(rng),noise(rng));
    const auto train_error=component_error*std::sqrt(2.*samples*geometry.training_slots);
    const auto slot_error=component_error*std::sqrt(2.*samples);
    const auto baseline=fit_word(geometry,captured,samples);

    std::ranges::fill(std::span(captured).first(memory*samples),Sample(100.,-100.));
    const auto fit=fit_word(geometry,captured,samples);
    check(fit.templates==baseline.templates&&fit.roundoff_l2==baseline.roundoff_l2&&
          fit.train_residual_l2==baseline.train_residual_l2,
          "Previous unknown DATA entered the active pilot fit");
    const auto witness=certify_word(geometry,fit,train_error,slot_error,slot_error,0.);
    check(witness.training_consistent&&witness.holdouts_consistent&&
          witness.minimum_all_histories_ratio>required_multiple&&witness.all_histories_separated,
          "Active FSK did not prove the tested full dense-channel distance");
    for (unsigned context=0; context<geometry.branch_count; ++context) {
        std::vector<unsigned> tones(memory+1);
        auto history=context;
        for (unsigned lag=0; lag<=memory; ++lag) {
            tones[memory-lag]=history%tone_count;
            history/=tone_count;
        }
        const auto exact=observe(tones,taps,tone_count);
        check(difference(branch(fit,context),std::span(exact).last(samples))<=witness.radius_l2[context],
              "Active FSK complete branch error exceeded its certified budget");
    }

    captured.back()+=.5;
    const auto bad_holdout=fit_word(geometry,captured,samples);
    const auto withheld=certify_word(geometry,bad_holdout,train_error,slot_error,slot_error,0.);
    check(!withheld.holdouts_consistent&&!withheld.all_histories_separated&&fit.templates==bad_holdout.templates,
          "Active FSK corrupted holdout authorized or entered the fit");
    std::ranges::fill(captured,Sample{});
    const auto dead=fit_word(geometry,captured,samples);
    const auto null=certify_word(geometry,dead,train_error,slot_error,slot_error,0.);
    check(!null.same_history_separated&&!null.all_histories_separated,"Active FSK complete null fabricated DATA evidence");
}

void four_times_disturbance() {
    const auto geometry=make_geometry(fixture_word,1);
    const std::array taps{Sample(1.)};
    const auto captured=observe(fixture_word,taps);
    const auto fit=fit_word(geometry,captured,samples);
    // Independent ideal one-tone pair distance = .4*sqrt(2*64) > 4*1.1,
    // and less than 4*1.15. Both controls have the same clean training word.
    const auto qualified=certify_word(geometry,fit,1.e-9,1.e-9,1.1,0.);
    const auto ambiguous=certify_word(geometry,fit,1.e-9,1.e-9,1.15,0.);
    check(qualified.training_consistent&&qualified.holdouts_consistent&&qualified.all_histories_separated&&
          ambiguous.training_consistent&&ambiguous.holdouts_consistent&&!ambiguous.all_histories_separated,
          "Active FSK accepted less than four times the full disturbance");

    auto invalid=captured;
    invalid[geometry.memory*samples]+=1.;
    const auto inconsistent=fit_word(geometry,invalid,samples);
    check(!certify_word(geometry,inconsistent,1.e-9,1.,.01,0.).training_consistent,
          "Active FSK authorized an incompatible training observation");
}

void rank_deficient_word_rejected() {
    const std::array<unsigned,pilot_word_size> constant{};
    bool rejected=false;
    try {(void)make_geometry(constant,1);}
    catch(const std::invalid_argument&) {rejected=true;}
    check(rejected,"Undifferentiated pilot supplied a causal channel estimate");
}

} // namespace

int main() try {
    rank_deficient_word_rejected();
    for (const auto tone_count:{2u,4u})
        for (unsigned memory=1;memory<=maximum_word_memory;++memory) dense_fit(memory,tone_count);
    four_times_disturbance();
    std::cout<<"Fast active word exact fit and four-times-disturbance contract passed\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
