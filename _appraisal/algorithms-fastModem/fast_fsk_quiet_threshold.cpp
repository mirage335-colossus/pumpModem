#include "fast/fsk_quiet_threshold.hpp"
#include "datapump/fast/profile.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <vector>

// Pure finite quadratic-form theory. No waveform, PCM or receiver invocation.
using namespace datapump::fast::detail;
namespace {
std::size_t assertions=0;
void require(bool value,const char* reason) {
    if(!value)throw std::runtime_error(reason);
    ++assertions;
}
FskQuietGram repeated(unsigned rank,unsigned distinct_tones) {
    FskQuietGram gram;
    const auto dimension=distinct_tones*(rank/2);
    const auto multiplicity=8./distinct_tones;
    for(auto& block:gram.blocks) {
        block.dimension=dimension;block.values.assign(dimension*dimension,0);
        for(std::size_t i=0;i<dimension;++i)block.values[i*dimension+i]=multiplicity;
    }
    return gram;
}

// Independent even-df F survival function: the regularized incomplete beta is
// a finite binomial polynomial. This neither calls nor copies the helper's
// weighted-chi-square generating-function recurrence or eigenvalue solver.
// References: https://www.itl.nist.gov/div898/handbook/eda/section3/eda3665.htm
// and https://dlmf.nist.gov/8.17.E5 (verified 2026-11-29).
long double f_survival(unsigned numerator_df,unsigned denominator_df,long double q) {
    const auto a=denominator_df/2,b=numerator_df/2,n=a+b-1;
    const auto z=static_cast<long double>(denominator_df)/
        (denominator_df+numerator_df*q);
    long double choose=1,sum=0;
    for(unsigned k=0;k<=n;++k) {
        if(k>=a)sum+=choose*std::pow(z,k)*std::pow(1-z,n-k);
        if(k<n)choose*=static_cast<long double>(n-k)/(k+1);
    }
    return sum;
}
void equal_spectrum_cases() {
    for(const unsigned rank:{2U,6U,10U,14U,18U})for(const unsigned distinct:{8U,4U,1U}) {
        const auto gram=repeated(rank,distinct);
        const auto threshold=fsk_quiet_threshold(gram,rank);
        require(threshold.bounded,"diagonal projector reference was not bounded");
        require(threshold.white_tail_upper<=.01,"cutoff exceeded the declared white tail");
        const auto numerator_df=16*rank,denominator_df=8*distinct*rank;
        const auto oracle=f_survival(numerator_df,denominator_df,threshold.ratio_cutoff);
        require(oracle<=.01L+2e-13L,"cutoff underestimated independent F survival");
        require(f_survival(numerator_df,denominator_df,threshold.ratio_cutoff*(1-1e-5))>.01L,
            "cutoff lost material sensitivity against the independent F quantile");
        std::vector<double> exact(distinct*rank,8./distinct);
        double previous=1;
        for(const double q:{.5,1.,2.,4.,8.}) {
            const auto tail=fsk_quiet_white_tail_upper(exact,rank,q);
            const auto expected=f_survival(numerator_df,denominator_df,q);
            require(tail.bounded&&tail.upper<=previous,"white reference tail is not monotone");
            require(tail.upper+2e-13L>=expected&&tail.upper<=expected+2e-11L,
                "positive recurrence disagrees with independent F survival");
            previous=tail.upper;
        }
        std::cout<<"rank="<<rank<<" distinct_sync_tones="<<distinct
            <<" cutoff="<<threshold.ratio_cutoff<<" tail_upper="<<threshold.white_tail_upper
            <<" independent_F_tail="<<static_cast<double>(oracle)
            <<" eigen_error="<<threshold.eigenvalue_error_bound
            <<" tail_evaluations="<<threshold.tail_evaluations<<'\n';
    }
}
void numerical_controls() {
    FskQuietGram diagonal;
    for(auto& block:diagonal.blocks) {block.dimension=2;block.values={6,0,0,2};}
    auto rotated=diagonal;
    for(auto& block:rotated.blocks)block.values={4,2,2,4};
    const auto base=fsk_quiet_threshold(diagonal,2),mixed=fsk_quiet_threshold(rotated,2);
    require(base.bounded&&mixed.bounded,"rotated finite Gram failed");
    require(mixed.jacobi_rotations>0,"rotated Gram did not exercise eigensolver");
    require(std::abs(base.ratio_cutoff-mixed.ratio_cutoff)<1e-8,
        "orthogonal basis rotation changed the white threshold");
    require(mixed.eigenvalue_error_bound>0&&mixed.eigenvalue_error_bound<1e-8,
        "rotation residual certificate was absent or ineffective");
    const std::array exact{2.,6.,2.,6.};
    for(std::size_t i=0;i<exact.size();++i)
        require(mixed.denominator_eigenvalues_lower[i]<=exact[i]&&
                mixed.denominator_eigenvalues_lower[i]>exact[i]-1e-8,
                "eigenvalue lower interval missed known rotated spectrum");

    auto uncertain=rotated;
    for(auto& block:uncertain.blocks)block.operator_error_bound=1e-5;
    const auto enlarged=fsk_quiet_threshold(uncertain,2);
    require(enlarged.bounded&&enlarged.ratio_cutoff>mixed.ratio_cutoff,
        "input operator uncertainty did not conservatively increase cutoff");
    auto scaled=rotated;scaled.numerator_norm_upper=1.1;
    const auto numerator=fsk_quiet_threshold(scaled,2);
    require(numerator.bounded&&std::abs(numerator.ratio_cutoff/mixed.ratio_cutoff-1.1)<1e-10,
        "numerator operator upper bound was not charged");
    scaled=rotated;scaled.denominator_scale_lower=.9;
    const auto denominator=fsk_quiet_threshold(scaled,2);
    require(denominator.bounded&&std::abs(denominator.ratio_cutoff/mixed.ratio_cutoff-1/.9)<1e-10,
        "denominator operator lower bound was not charged");
    const std::array twice{4.,12.,4.,12.};
    const auto tail=fsk_quiet_white_tail_upper(exact,2,2.);
    const auto transformed=fsk_quiet_white_tail_upper(twice,2,1.);
    require(tail.bounded&&transformed.bounded&&std::abs(tail.upper-transformed.upper)<1e-13,
        "eigenvalue and cutoff scaling changed the quadratic-form probability");

    auto singular=diagonal;
    const auto tiny=std::ldexp(1.,-40);
    for(auto& block:singular.blocks)block.values={8-tiny,0,0,tiny};
    const auto near=fsk_quiet_threshold(singular,2);
    require(near.bounded&&near.white_tail_upper<=.01,"near-zero eigenvalues broke conservative tail");
    require(!fsk_quiet_threshold(rotated,2,{0}).bounded,"exhausted Jacobi budget was accepted");
    require(!fsk_quiet_threshold(diagonal,2,{65}).bounded,"unbounded Jacobi request was accepted");
    auto invalid=rotated;invalid.blocks[0].values[1]+=1e-6;
    require(!fsk_quiet_threshold(invalid,2).bounded,"asymmetric matrix was accepted");
    invalid=rotated;invalid.blocks[0].values[0]=std::numeric_limits<double>::quiet_NaN();
    require(!fsk_quiet_threshold(invalid,2).bounded,"nonfinite matrix was accepted");
    invalid=diagonal;invalid.blocks[0].operator_error_bound=-1;
    require(!fsk_quiet_threshold(invalid,2).bounded,"negative error bound was accepted");
    invalid=diagonal;invalid.blocks[0].values={10,0,0,-2};
    require(!fsk_quiet_threshold(invalid,2).bounded,"indefinite matrix was accepted");
    invalid=diagonal;invalid.blocks[0].values={12,0,0,4};
    require(!fsk_quiet_threshold(invalid,2).bounded,"mismatched trace was accepted");
    invalid=diagonal;invalid.denominator_scale_lower=0;
    require(!fsk_quiet_threshold(invalid,2).bounded,"zero denominator scale was accepted");
    require(!fsk_quiet_threshold(diagonal,4).bounded,"unsupported bucket rank was accepted");
    const std::array zero{0.,0.};
    require(!fsk_quiet_white_tail_upper(zero,2,1.).bounded,
        "zero denominator manufactured a probability bound");
}

// With m equal nonzero eigenvalues, X/Y is F_(m,8m). The optimized squared
// Chernoff bound has the separate closed form [q*(9/(q+8))^9]^m on either
// side of one. These controls do not reuse the helper's interval MGF product
// or its approximate derivative search.
long double equal_alarm_log_bound(unsigned m,long double q) {
    return m*(std::log(q)+9*std::log(9/(q+8)));
}
void alarm_reference_cases() {
    constexpr std::size_t checks=901,raw_core=7680;
    for(const unsigned rank:{2U,10U,18U})for(const unsigned distinct:{1U,4U,8U}) {
        const auto gram=repeated(rank,distinct);
        const auto alarm=fsk_reference_alarm_bounds(gram,checks,raw_core);
        require(alarm.bounded,"stationary-white OFF reference alarm was not bounded");
        require(alarm.lower_ratio>0&&alarm.lower_ratio<1&&alarm.upper_ratio>1,
            "OFF reference alarm ratios do not bracket one");
        const auto alpha=static_cast<long double>(alarm.per_tail_budget);
        require(4*checks*alpha<=.001L,"OFF reference alarm exceeded its hourly union budget");
        const auto square=alpha*alpha;
        require(alarm.lower_tail_squared_upper<=square&&alarm.upper_tail_squared_upper<=square&&
                alarm.raw_lower_tail_squared_upper<=square&&alarm.raw_upper_tail_squared_upper<=square,
                "a spectral or raw alarm tail exceeded its allocated squared budget");
        const auto m=distinct*rank;
        require(f_survival(m,8*m,alarm.upper_ratio)<=alpha+2e-13L,
            "upper OFF alarm failed the independent F probability bound");
        require(f_survival(8*m,m,1.L/alarm.lower_ratio)<=alpha+2e-13L,
            "lower OFF alarm failed the independent reciprocal-F probability bound");
        const auto log_target=2*std::log(alpha);
        require(equal_alarm_log_bound(m,alarm.lower_ratio)<=log_target+1e-9L&&
                equal_alarm_log_bound(m,alarm.upper_ratio)<=log_target+1e-9L,
                "OFF alarm disagrees with the independent closed-form Chernoff bound");
        require(equal_alarm_log_bound(m,alarm.lower_ratio*(1+1e-5))>log_target&&
                equal_alarm_log_bound(m,alarm.upper_ratio*(1-1e-5))>log_target,
                "OFF alarm search lost material precision against the analytic optimum");
        require(alarm.maximum_checks_per_nominal_public_hour==checks&&alarm.raw_core_count==raw_core&&
                alarm.reference_dimension==m&&alarm.chernoff_evaluations>0&&alarm.workspace_bytes_upper>0,
                "OFF alarm lost calendar, geometry or work provenance");
        std::cout<<"alarm_rank="<<rank<<" distinct_sync_tones="<<distinct
            <<" nominal_hour_checks="<<checks<<" per_tail_budget="<<alarm.per_tail_budget
            <<" lower="<<alarm.lower_ratio<<" upper="<<alarm.upper_ratio
            <<" lower_tail_squared_upper="<<alarm.lower_tail_squared_upper
            <<" upper_tail_squared_upper="<<alarm.upper_tail_squared_upper
            <<" chernoff_evaluations="<<alarm.chernoff_evaluations<<'\n';
    }

    const auto gram=repeated(2,4);
    const auto base=fsk_reference_alarm_bounds(gram,checks,raw_core);
    const auto shorter=fsk_reference_alarm_bounds(gram,1501,raw_core);
    require(shorter.bounded&&shorter.lower_ratio<base.lower_ratio&&shorter.upper_ratio>base.upper_ratio,
        "more frequent public groups did not reduce the per-check alarm probability");
    auto uncertain=gram;
    for(auto& block:uncertain.blocks)block.operator_error_bound=1e-5;
    const auto wider=fsk_reference_alarm_bounds(uncertain,checks,raw_core);
    require(wider.bounded&&wider.lower_ratio<base.lower_ratio&&wider.upper_ratio>base.upper_ratio,
        "eigenvalue uncertainty did not conservatively widen OFF alarm limits");
    auto scaled=gram;
    for(auto& block:scaled.blocks)for(auto& value:block.values)value*=3;
    const auto invariant=fsk_reference_alarm_bounds(scaled,checks,raw_core);
    require(invariant.bounded&&std::abs(invariant.lower_ratio-base.lower_ratio)<1e-9&&
            std::abs(invariant.upper_ratio-base.upper_ratio)<1e-9,
            "common quadratic-form scaling changed the OFF reference ratio law");
    FskQuietGram diagonal,rotated;
    for(auto& block:diagonal.blocks) {block.dimension=2;block.values={6,0,0,2};}
    for(auto& block:rotated.blocks) {block.dimension=2;block.values={4,2,2,4};}
    const auto a=fsk_reference_alarm_bounds(diagonal,checks,raw_core);
    const auto b=fsk_reference_alarm_bounds(rotated,checks,raw_core);
    require(a.bounded&&b.bounded&&std::abs(a.lower_ratio-b.lower_ratio)<1e-9&&
            std::abs(a.upper_ratio-b.upper_ratio)<1e-9,
            "orthogonal basis rotation changed the OFF alarm bounds");
    require(!fsk_reference_alarm_bounds(gram,0,raw_core).bounded,"zero alarm calendar was accepted");
    require(!fsk_reference_alarm_bounds(gram,checks,0).bounded,"zero raw noise core was accepted");
    require(!fsk_reference_alarm_bounds(gram,checks,16).bounded,
        "insufficient raw noise core bypassed the unchanged raw alarm probability gate");
    require(!fsk_reference_alarm_bounds(rotated,checks,raw_core,{0}).bounded,
        "OFF alarm accepted an exhausted eigensolver budget");
    auto invalid=gram;invalid.blocks[0].values[0]=std::numeric_limits<double>::infinity();
    require(!fsk_reference_alarm_bounds(invalid,checks,raw_core).bounded,
        "OFF alarm accepted a nonfinite actual Gram");
}

void four_off_calendar_cases() {
    constexpr std::size_t raw_core=7680;
    struct Calendar {std::size_t checks,previous;unsigned distinct;};
    // The four-OFF calendar has minimum group lengths 28 and 18 symbols.
    // Four checks per group give 4*(1+ceil(22500/g_min)) = 3220 or 5004.
    // Keep the earlier one-OFF counts as independent historical controls.
    for(const auto calendar:{Calendar{3220,901,4},Calendar{5004,1501,8}}) {
        for(const unsigned rank:{2U,6U,10U,14U,18U}) {
            const auto gram=repeated(rank,calendar.distinct);
            const auto before=fsk_reference_alarm_bounds(gram,calendar.previous,raw_core);
            const auto current=fsk_reference_alarm_bounds(gram,calendar.checks,raw_core);
            require(before.bounded&&current.bounded,"four-OFF calendar alarm was not bounded");
            require(current.per_tail_budget<before.per_tail_budget&&
                    current.lower_ratio<before.lower_ratio&&current.upper_ratio>before.upper_ratio,
                    "four-OFF comparison count did not conservatively widen certified limits");
            const auto alpha=static_cast<long double>(current.per_tail_budget);
            require(4*calendar.checks*alpha<=.001L,
                "four-OFF calendar exceeded the four-tail nominal-hour budget");
            const auto square=alpha*alpha;
            require(current.lower_tail_squared_upper<=square&&current.upper_tail_squared_upper<=square&&
                    current.raw_lower_tail_squared_upper<=square&&current.raw_upper_tail_squared_upper<=square,
                    "four-OFF spectral/raw reference tail exceeded its allocated budget");
            const auto m=calendar.distinct*rank;
            require(f_survival(m,8*m,current.upper_ratio)<=alpha+2e-13L&&
                    f_survival(8*m,m,1.L/current.lower_ratio)<=alpha+2e-13L,
                    "four-OFF limits failed the independent F-tail controls");
            std::cout<<"four_off_checks="<<calendar.checks<<" rank="<<rank
                <<" per_tail_budget="<<current.per_tail_budget
                <<" lower="<<current.lower_ratio<<" upper="<<current.upper_ratio<<'\n';
        }
        // The raw fixed thresholds have an independent identical-eigenvalue
        // closed form. Locate the smallest integer core satisfying both tails
        // and check each side of that boundary through the native certificate.
        const auto gram=repeated(2,calendar.distinct);
        const auto reference=fsk_reference_alarm_bounds(gram,calendar.checks,raw_core);
        const auto target=2*std::log(static_cast<long double>(reference.per_tail_budget));
        const auto required=static_cast<std::size_t>(std::ceil(std::max(
            target/equal_alarm_log_bound(1,.5L),target/equal_alarm_log_bound(1,2.L))));
        require(required>1&&required<=200,"four-OFF raw core requirement exceeded the admission proof margin");
        const auto enough=fsk_reference_alarm_bounds(gram,calendar.checks,required);
        const auto short_core=fsk_reference_alarm_bounds(gram,calendar.checks,required-1);
        require(enough.bounded,"analytic sufficient raw core failed the native interval certificate");
        require(!short_core.bounded,"analytic insufficient raw core bypassed the fixed raw gate");
        std::cout<<"four_off_checks="<<calendar.checks<<" minimum_raw_core="<<required<<'\n';
    }

    // Source-derived admission implication, not a waveform trial: every
    // supported Fs is >=44100 Hz and every catalog spacing is <=62.5 Hz.
    // For N<=200 the centered phase arc between adjacent central tones has
    // half-width theta<=pi*62.5*199/44100. Its mean phasor magnitude is at least
    // cos(theta), hence the neighboring projection energy exceeds 1/3.
    // Every nested bucket contains its central tone. Every implemented moment
    // dual includes the zero-offset curve constraint and cannot fall below
    // that competing energy; its correct-energy lower bound is <=1. Thus
    // correct>=3*competing rejects N<=200 before acquisition. Input-filter,
    // phase and numerical allowances only make this admission stricter.
    auto profile=datapump::fast::profile(datapump::fast::Channel::wire);
    datapump::fast::apply_fsk_mode(profile,datapump::fast::fsk_modes()[0].id);
    profile.sample_rate=44100;datapump::fast::validate(profile);
    bool rejected=false;
    profile.sample_rate=44099;
    try {datapump::fast::validate(profile);}catch(const datapump::Error&) {rejected=true;}
    require(rejected,"supported FSK minimum sample rate changed; rederive raw-core safety");
    double maximum_spacing=0;
    for(const auto& mode:datapump::fast::fsk_modes())maximum_spacing=std::max(maximum_spacing,mode.spacing_hz);
    const auto theta=std::numbers::pi_v<long double>*maximum_spacing*199/44100;
    require(theta<std::numbers::pi_v<long double>/2&&std::pow(std::cos(theta),2)>1.L/3,
        "catalog tone overlap no longer excludes cores of 200 samples or fewer");
    const auto worst=fsk_reference_alarm_bounds(repeated(2,8),5004,200);
    require(worst.bounded,"raw noise gate exceeds the universal admitted-core lower bound");
    std::cout<<"admission_core_count_minimum=201 adjacent_projection_lower="
        <<static_cast<double>(std::pow(std::cos(theta),2))<<" raw_core_200_sufficient=1\n";
}
} // namespace

int main() try {
    const auto start=std::chrono::steady_clock::now();
    std::cout<<std::setprecision(17)<<"quiet_reference=pure_quadratic_forms"
        <<" prior_OFF_cores=8 sync_per_group=8 groups=2 target_white_tail=0.01 PCM_calls=0\n";
    equal_spectrum_cases();numerical_controls();alarm_reference_cases();four_off_calendar_cases();
    std::cout<<"passed_assertions="<<assertions<<" elapsed_seconds="
        <<std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()<<'\n';
    return 0;
} catch(const std::exception& error) {
    std::cerr<<"failed_after_assertions="<<assertions<<" error="<<error.what()<<'\n';return 1;
}
