#include "../src/fast/capture_gain.hpp"

#include <functional>
#include <iostream>
#include <stdexcept>
#include <vector>

using datapump::fast::detail::CaptureGainObservation;
using datapump::fast::detail::CaptureGainPolicy;

namespace {
void check(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
}

CaptureGainObservation signal(double peak,double evm) {
    return {4800,0,0,peak,true,evm};
}

CaptureGainObservation training(double peak,double evm,double remaining=1.65) {
    return {.samples=4800,.peak=peak,.preamble_seconds_remaining=remaining,.preamble_evm=evm};
}

void hold(CaptureGainPolicy& policy,const CaptureGainObservation& observation,double gain,unsigned slices) {
    for(unsigned slice=0;slice<slices;++slice)
        check(!policy.observe(observation,gain),"Unexpected capture gain adjustment");
}

void overload() {
    CaptureGainPolicy policy;
    hold(policy,{4800,0,0,.005,false,.015},10.,60);
    hold(policy,{4800,0,1,.999},10.,3);
    check(policy.observe({4800,80,9,.999},10.)==7.,"Overload did not promptly lower capture gain");
    check(policy.reducing_clipping(),"Actual clipping did not request upstream overload reduction");
    policy.applied(10.,7.);
    hold(policy,{4800,80,9,.999},7.,3);
    check(policy.observe({4800,800,330,.999},7.)==1.,"Sustained clipping did not request more attenuation");
    policy.applied(7.,7.);
    hold(policy,{4800,800,330,.999},7.,20);
}

void coarse_gain_steps() {
    CaptureGainPolicy policy;
    const CaptureGainObservation clip{4800,80,9,.999};
    check(policy.observe(clip,12.)==9.,"Mild clipping did not request the smaller gain reduction");
    policy.applied(12.,12.);
    hold(policy,clip,12.,5);
    check(policy.observe({4800,800,330,.999},12.)==6.,"A rounded mild request blocked an available severe backoff");
    policy.applied(12.,6.);
}

void headroom() {
    CaptureGainPolicy policy;
    const CaptureGainObservation high{4800,55,0,.85};
    hold(policy,high,10.,1);
    hold(policy,{4800,0,0,.51},10.,1);
    hold(policy,high,10.,1);
    check(policy.observe(high,10.)==8.5,"Persistently low headroom did not reduce gain");
    check(!policy.reducing_clipping(),"Clean peak headroom unnecessarily selected upstream overload reduction");
    policy.applied(10.,8.5);
    hold(policy,{4800,0,0,.72,true},8.5,40);
}

void prelock_recovery() {
    const auto noise=CaptureGainObservation{.samples=4800,.peak=.004,.rms=.001,.lag_correlation=.02};
    const auto signal=CaptureGainObservation{.samples=4800,.peak=.06,.rms=.018,.lag_correlation=.30};
    CaptureGainPolicy policy;
    hold(policy,noise,-16.5,20);
    auto fitting=signal;
    fitting.fitting_opening=true;
    hold(policy,fitting,-16.5,5);
    hold(policy,signal,-16.5,1);
    check(policy.observe(signal,-16.5)==-4.5&&!policy.fine_adjustment(),"Weak opening needed lock before recovery");
    policy.applied(-16.5,-4.5);
    hold(policy,signal,-4.5,3);
    auto acquired=signal;
    acquired.acquired=true;
    hold(policy,acquired,-4.5,1);
    hold(policy,signal,-4.5,40);

    CaptureGainPolicy calibrated;
    auto quiet=noise;
    quiet.unity_db=0.;
    hold(calibrated,quiet,-16.5,1);
    check(calibrated.observe(quiet,-16.5)==-4.5,"Attenuated startup did not move toward calibrated unity");
    calibrated.applied(-16.5,-4.5);
    hold(calibrated,quiet,-4.5,4);
    check(calibrated.observe(quiet,-4.5)==0.,"Idle startup went past calibrated unity");
    calibrated.applied(-4.5,0.);
    hold(calibrated,quiet,0.,30);

    for(const bool scales:{false,true}) {
        CaptureGainPolicy cold;
        auto continuous=signal;
        continuous.peak=.003;
        continuous.rms=.0008;
        continuous.unity_db=0.;
        hold(cold,continuous,0.,1);
        check(cold.observe(continuous,0.)==12.,"Cold, structured input did not get a level trial");
        cold.applied(0.,12.);
        if(scales) {
            continuous.peak*=4.;
            continuous.rms*=4.;
        }
        hold(cold,continuous,12.,4);
        check(cold.observe(continuous,12.)==(scales?24.:18.),
            "Only input matching the applied gain should extend cold acquisition");
    }

    CaptureGainPolicy after_transient;
    const auto clipped=CaptureGainObservation{.samples=4800,.near_peak_samples=480,.clipped_samples=260,.peak=1.};
    check(after_transient.observe(clipped,-10.)==-16.,"Pre-lock clipping did not back off");
    after_transient.applied(-10.,-16.);
    hold(after_transient,quiet,-16.,10);
    hold(after_transient,signal,-16.,1);
    check(after_transient.observe(signal,-16.)==-4.,"Earlier clipping permanently suppressed a new weak opening");
}

void high_start_background() {
    const auto quiet=[](double measured_dbfs) {
        const auto rms=std::pow(10.,measured_dbfs/20.);
        return CaptureGainObservation{.samples=4800,.peak=4.*rms,.rms=rms,.lag_correlation=.01,.unity_db=0.};
    };
    CaptureGainPolicy policy(false,-54.);
    policy.enable_high_start();
    auto current=30.;
    for(const double target:{24.,18.,16.}) {
        const auto observation=quiet(-70.+current);
        hold(policy,observation,current,5);
        const auto adjustment=policy.observe(observation,current);
        check(adjustment&&std::abs(*adjustment-target)<.001&&!policy.reducing_clipping(),
            "Stable idle RMS failed to approach the channel target from above");
        policy.applied(current,target);
        current=target;
        hold(policy,quiet(-70.+current),current,3);
    }
    check(policy.startup_status()=="Lowered idle gain","High-start ambient trim lost its diagnostic");
    hold(policy,quiet(-54.),current,20);

    CaptureGainPolicy relative(true);
    const auto low=quiet(-65.);
    hold(relative,low,32.,5);
    check(relative.observe(low,32.)==26.,"Idle gain exceeded the relative 26 dB allowance");
    relative.applied(32.,32.);
    hold(relative,low,32.,20);

    CaptureGainPolicy interrupted(true,-54.);
    hold(interrupted,quiet(-41.),30.,5);
    hold(interrupted,{},30.,3);
    hold(interrupted,quiet(-41.),30.,5);
    auto interruption=quiet(-41.);
    interruption.fitting_opening=true;
    hold(interrupted,interruption,30.,3);
    hold(interrupted,quiet(-41.),30.,5);
    check(interrupted.observe(quiet(-41.),30.)==24.,"Input or fit gap did not restart quiet calibration");
    interrupted.applied(30.,24.);

    CaptureGainPolicy converter_floor(true,-54.);
    const auto fixed=quiet(-45.);
    hold(converter_floor,fixed,30.,5);
    check(converter_floor.observe(fixed,30.)==24.,"Converter floor fixture did not start ambient trim");
    converter_floor.applied(30.,24.);
    hold(converter_floor,fixed,24.,8);
    check(converter_floor.observe(fixed,24.)==18.,"Converter floor fixture did not reach the ambiguous level");
    converter_floor.applied(24.,18.);
    hold(converter_floor,fixed,18.,30);

    CaptureGainPolicy low_frequency(true,-54.);
    auto bias=quiet(-42.);
    bias.lag_correlation=.99;
    bias.band_motion=.10;
    hold(low_frequency,bias,30.,5);
    check(low_frequency.observe(bias,30.)==24.&&!low_frequency.acquisition_limit_db(),
        "Correlated out-of-band input attempted weak-signal boost instead of idle trim");
    low_frequency.applied(30.,24.);
    hold(low_frequency,bias,24.,3);
    bias.peak=.25;
    hold(low_frequency,bias,24.,10);

    CaptureGainPolicy attenuation_only(true,-54.);
    const auto excessive=quiet(-46.);
    hold(attenuation_only,excessive,0.,5);
    check(attenuation_only.observe(excessive,0.)==-6.,"Excessive idle noise at unity did not receive a small backoff");
    attenuation_only.applied(0.,-6.);
    hold(attenuation_only,quiet(-52.),-6.,20);
    CaptureGainPolicy preserve_unity(true,-54.);
    hold(preserve_unity,quiet(-49.),0.,20);

    CaptureGainPolicy protected_opening(true,-54.);
    auto ambiguous=quiet(-42.);
    ambiguous.lag_correlation=.07;
    hold(protected_opening,ambiguous,30.,20);
    auto fitting=quiet(-42.);
    fitting.fitting_opening=true;
    hold(protected_opening,fitting,30.,20);
    fitting.fitting_opening=false;
    fitting.preamble_seconds_remaining=1.;
    hold(protected_opening,fitting,30.,20);
    fitting.preamble_seconds_remaining.reset();
    hold(protected_opening,fitting,30.,20);
    fitting.acquired=true;
    hold(protected_opening,fitting,30.,20);
}

void colored_idle_cap() {
    const CaptureGainObservation quiet{.samples=4800,.peak=.0043,.rms=.00107,.lag_correlation=.33,
        .unity_db=0.,.band_motion=20.};
    CaptureGainPolicy policy(true,-34.);
    hold(policy,quiet,30.,5);
    check(policy.observe(quiet,30.)==26.,"Stable colored room noise did not allow the idle gain cap");
    policy.applied(30.,26.);
    // The calibrated relative control applies on radio even without an
    // absolute ambient target. A quiet in-band tone stays outside the trim.
    CaptureGainPolicy radio(true);
    hold(radio,quiet,30.,5);
    check(radio.observe(quiet,30.)==26.,"Colored ADC noise left radio idle gain at maximum");
    radio.applied(30.,26.25);
    hold(radio,quiet,26.25,10);
    auto radio_signal=quiet;
    radio_signal.rms*=2.5;
    radio_signal.peak*=2.5;
    radio_signal.lag_correlation=.94;
    hold(radio,radio_signal,26.25,1);
    check(radio.observe(radio_signal,26.25).has_value(),"Radio idle trim blocked a weak structured onset");
    auto quieter=quiet;
    quieter.peak*=.63;
    quieter.rms*=.63;
    hold(policy,quiet,26.,12);
    check(policy.startup_status()=="Lowered idle gain","Colored idle trim lost its diagnostic");

    CaptureGainPolicy quieted_room(true,-34.);
    hold(quieted_room,quiet,30.,5);
    check(quieted_room.observe(quiet,30.)==26.,"Room fixture did not reach the idle gain cap");
    quieted_room.applied(30.,26.);
    auto new_background=quiet;
    new_background.rms*=.1;
    new_background.peak*=.1;
    hold(quieted_room,new_background,26.,10);
    auto quiet_opening=quiet;
    quiet_opening.rms=.0007;
    quiet_opening.peak=.0028;
    quiet_opening.lag_correlation=.65;
    hold(quieted_room,quiet_opening,26.,1);
    check(quieted_room.observe(quiet_opening,26.)==38.,
        "Stale idle level blocked a weak opening after the room quieted");
    quieted_room.applied(26.,30.);

    CaptureGainPolicy brief_transient(true,-34.);
    auto transient=quiet;
    transient.peak=.02;
    hold(brief_transient,quiet,30.,3);
    hold(brief_transient,transient,30.,1);
    hold(brief_transient,quiet,30.,2);
    hold(brief_transient,transient,30.,1);
    check(brief_transient.observe(quiet,30.)==26.,
        "Two isolated crests blocked the initial idle cap");
    brief_transient.applied(30.,26.);

    // An ADC floor downstream of volume changes by 0 dB when capture
    // gain falls. Its gain-normalized level is nevertheless 4 dB higher.
    // Distinct idle coloration cannot spend that difference on a gain hike.
    auto adc_floor=quiet;
    adc_floor.lag_correlation=.58;
    adc_floor.band_motion_rms=.001;
    hold(policy,adc_floor,26.,8);
    adc_floor.peak*=1.65;
    adc_floor.rms*=1.65;
    hold(policy,adc_floor,26.,8);
    auto packet=adc_floor;
    packet.peak*=1.5;
    packet.rms*=1.5;
    packet.band_motion_rms=.002;
    hold(policy,packet,26.,1);
    hold(policy,quieter,26.,1);
    hold(policy,packet,26.,1);
    check(policy.observe(packet,26.)==38.,"A sustained weak onset could not wake gain after the idle cap");
    policy.applied(26.,30.);

    const auto clipped=CaptureGainObservation{.samples=4800,.near_peak_samples=480,.clipped_samples=260,.peak=1.};
    hold(brief_transient,adc_floor,26.,3);
    check(brief_transient.observe(clipped,26.)==20.&&brief_transient.reducing_clipping(),
        "An idle hold suppressed overload protection");
    brief_transient.applied(26.,20.);
    hold(brief_transient,adc_floor,20.,9);
    hold(brief_transient,packet,20.,1);
    check(brief_transient.observe(packet,20.)==32.,"A held idle floor could not rearm gain after clipping");
    brief_transient.applied(20.,30.);

    CaptureGainPolicy unstable(true,-34.);
    auto varying=quiet;
    varying.peak*=.67;
    varying.rms*=.67;
    for(unsigned i=0;i<20;++i) {
        hold(unstable,varying,30.,1);
        hold(unstable,quiet,30.,1);
    }

    CaptureGainPolicy onset(true,-34.);
    auto low=quiet;
    low.peak*=.4;
    low.rms*=.4;
    hold(onset,low,30.,5);
    hold(onset,quiet,30.,1);
    check(onset.observe(quiet,30.)==42.,"A weak level rise was mistaken for stationary colored noise");
    onset.applied(30.,30.);

    CaptureGainPolicy attenuated(true,-34.);
    hold(attenuated,quiet,12.,1);
    check(attenuated.observe(quiet,12.)==24.,"The idle cap prevented an attenuated weak-input recovery");
    attenuated.applied(12.,24.);

    // A tone's larger absolute first or second autocorrelation is at least
    // one half. An opening fit independently inhibits all idle trimming.
    for(bool fitting:{false,true}) {
        CaptureGainPolicy protected_input(true,-34.);
        auto signal=quiet;
        signal.fitting_opening=fitting;
        signal.lag_correlation=fitting?.33:.55;
        if(!fitting) {
            hold(protected_input,signal,30.,1);
            check(protected_input.observe(signal,30.)==42.,"Stationary tone entered the idle trim path");
            protected_input.applied(30.,30.);
        }
        hold(protected_input,signal,30.,15);
    }
}

void high_start_weak_opening() {
    CaptureGainPolicy policy(true,-54.);
    const auto signal=CaptureGainObservation{.samples=4800,.peak=.12,.rms=.03,.lag_correlation=.30,.unity_db=0.,
        .band_motion=12.,.band_motion_rms=.020};
    hold(policy,signal,30.,1);
    const auto target=policy.observe(signal,30.);
    check(target&&*target>40.&&policy.acquisition_limit_db()>40.,
        "An already-present weak opening at ordinary maximum could not request protected upstream boost");
    policy.applied(30.,40.);
    const CaptureGainObservation clipped{.samples=4800,.near_peak_samples=480,.clipped_samples=260,.peak=1.};
    hold(policy,clipped,40.,3);
    check(policy.observe(clipped,40.)==34.&&policy.reducing_clipping(),
        "High-start recovery suppressed severe clipping protection");
    policy.applied(40.,34.);

    CaptureGainPolicy resumed(true,-54.);
    hold(resumed,signal,30.,1);
    auto flat=signal;
    flat.lag_correlation=.01;
    hold(resumed,flat,30.,1);
    hold(resumed,signal,30.,1);
    check(resumed.observe(signal,30.).has_value(),"Unstructured interruption did not restart the weak-signal check");

    CaptureGainPolicy weak_motion(true,-54.);
    auto bias=signal;
    bias.band_motion_rms=.001;
    hold(weak_motion,bias,30.,1);
    check(weak_motion.observe(bias,30.).has_value()&&!weak_motion.acquisition_limit_db(),
        "Relative motion without enough absolute motion authorized upstream boost");
    weak_motion.applied(30.,30.);
    hold(weak_motion,bias,30.,20);
    hold(weak_motion,signal,30.,1);
    check(weak_motion.observe(signal,30.).has_value()&&weak_motion.acquisition_limit_db(),
        "A real opening could not replace weak motion at the ordinary maximum");

    CaptureGainPolicy unconfirmed_motion(true,-54.);
    auto low_bias=bias;
    low_bias.peak=.008;
    low_bias.rms=.002;
    hold(unconfirmed_motion,low_bias,30.,1);
    check(unconfirmed_motion.observe(low_bias,30.).has_value()&&!unconfirmed_motion.acquisition_limit_db(),
        "Unconfirmed low motion did not test the ordinary gain stage");
    unconfirmed_motion.applied(30.,30.);
    hold(unconfirmed_motion,signal,30.,1);
    check(unconfirmed_motion.observe(signal,30.).has_value()&&unconfirmed_motion.acquisition_limit_db(),
        "An ordinary no-op before background confirmation blocked a subsequent real opening");

    CaptureGainPolicy rise(true,-54.);
    const CaptureGainObservation quiet{.samples=4800,.peak=.004,.rms=.001,.lag_correlation=.01,.unity_db=0.,
        .band_motion=2.,.band_motion_rms=.001};
    hold(rise,quiet,30.,2);
    auto rising=signal;
    rising.band_motion_rms=.003;
    hold(rise,rising,30.,1);
    check(rise.observe(rising,30.).has_value()&&rise.acquisition_limit_db(),
        "A verified ambient rise did not use the lower absolute motion threshold");

    CaptureGainPolicy radio(true);
    hold(radio,quiet,26.,12);
    auto unconfirmed=quiet;
    unconfirmed.lag_correlation=.56;
    hold(radio,unconfirmed,26.,1);
    check(radio.observe(unconfirmed,26.).has_value()&&!radio.acquisition_limit_db(),
        "Radio high-start did not test ordinary gain on a level-ambiguous candidate");
    radio.applied(26.,26.);
    hold(radio,unconfirmed,26.,12);
    hold(radio,signal,26.,1);
    check(radio.observe(signal,26.).has_value()&&radio.acquisition_limit_db(),
        "Radio high-start did not recover from an ordinary no-op after a corroborated opening");
}

void accepted_trial() {
    CaptureGainPolicy policy;
    const auto baseline=signal(.48,.026);
    hold(policy,baseline,10.,2);
    check(policy.observe(baseline,10.)==10.75,"Stable verified weak signal did not start a small trial");
    policy.applied(10.,10.75);
    hold(policy,signal(.52,.15),10.75,3);
    hold(policy,signal(.52,.0246),10.75,3);
    check(policy.trial_status()=="Gain step reduced symbol error","Accepted trial lost its measured result");
    hold(policy,signal(.52,.0246),10.75,25);
}

void quality_regression() {
    CaptureGainPolicy policy;
    const auto baseline=signal(.36,.020);
    hold(policy,baseline,10.,2);
    check(policy.observe(baseline,10.)==10.75,"Quality regression fixture did not start a trial");
    policy.applied(10.,10.75);
    hold(policy,baseline,10.75,3);
    hold(policy,signal(.42,.034),10.75,2);
    check(policy.observe(signal(.42,.002),10.75)==10.,"An isolated good measurement retained a worse trial");
    policy.applied(10.75,10.);
    check(policy.trial_status()=="Previous gain restored (no clear symbol-error improvement)","Measured rejection lost its result");
    check(policy.review().severity==datapump::fast::CaptureGainSeverity::none,
        "An ordinary rollback with no improvement was classified as a gain issue");
    hold(policy,baseline,10.,45);
    hold(policy,{4800,0,0,.01},10.,20);
    hold(policy,baseline,10.,2);
    check(policy.observe(baseline,10.)==10.75,"A new signal received no gain trial after a quiet gap");
    policy.applied(10.,10.);
    hold(policy,baseline,10.,45);
    check(policy.trial_status()=="Gain held at hardware limit","A hardware no-op was reported as measured EVM");
    check(policy.review().severity==datapump::fast::CaptureGainSeverity::inconclusive,
        "A hardware limit was not retained as an inconclusive comparison");
    hold(policy,{4800,0,0,.01},10.,20);
    check(policy.trial_status()=="Gain held at hardware limit","The receive tail obscured the hardware limit");
}

void baseline_outlier() {
    CaptureGainPolicy policy;
    const auto clean=signal(.33,.02);
    hold(policy,clean,10.,1);
    hold(policy,signal(.34,.08),10.,1);
    check(policy.observe(clean,10.)==10.75,"Baseline outlier fixture did not start a trial");
    policy.applied(10.,10.75);
    hold(policy,clean,10.75,3);
    const auto worse=signal(.40,.024);
    hold(policy,worse,10.75,2);
    check(policy.observe(worse,10.75)==10.,"A poor baseline outlier made a gain regression look better");
    policy.applied(10.75,10.);
}

void matched_level_trial() {
    const auto matched=[](double peak,double evm,double rms) {
        auto observation=signal(peak,evm);
        observation.quality_rms=rms;
        return observation;
    };
    const auto clean=matched(.35,.026,.08);
    CaptureGainPolicy policy;
    // Do not let the old peak proxy enter a baseline once support-aligned
    // evidence arrives. A crest and RMS outlier cannot move the DATA median.
    hold(policy,signal(.46,.026),10.,2);
    hold(policy,clean,10.,1);
    hold(policy,matched(.47,.026,.126),10.,1);
    check(policy.observe(clean,10.)==10.75,"Comparable matched DATA did not arm a gain trial");
    policy.applied(10.,10.75);
    hold(policy,clean,10.75,3);
    hold(policy,signal(.35,.018),10.75,3);
    hold(policy,matched(.35,.018,.04),10.75,3);
    check(policy.trial_status().empty(),"Missing or faded matched levels voted on a gain trial");
    hold(policy,matched(.29,.024,.08*std::pow(10.,.75/20.)),10.75,3);
    check(policy.trial_status()=="Gain step reduced symbol error",
        "Raw crest variation vetoed an improvement at the same gain-normalized RMS");
}

void stale_baseline() {
    CaptureGainPolicy policy;
    const auto clean=signal(.33,.02);
    hold(policy,clean,10.,2);
    hold(policy,{4800,0,0,.33,true},10.,15);
    hold(policy,clean,10.,2);
    check(policy.observe(clean,10.)==10.75,"Quality did not form a fresh baseline after sparse observations");
    policy.applied(10.,10.75);
}

void trial_vetoes() {
    const auto baseline=signal(.33,.040);
    for(bool lost:{true,false}) {
        CaptureGainPolicy policy;
        hold(policy,baseline,10.,2);
        check(policy.observe(baseline,10.)==10.75,"Trial veto fixture did not start a trial");
        policy.applied(10.,10.75);
        hold(policy,{},10.75,3);
        auto observation=signal(.39,.023);
        if(lost) {
            // A fade is incomparable even when a newly verified interval has
            // a deceptively better EVM. The comparison still times out.
            observation.peak=.1;
            hold(policy,observation,10.75,24);
        } else observation.failed_frames=1;
        check(policy.observe(observation,10.75)==10.,"Incomparable or failed receive evidence did not veto gain");
        policy.applied(10.75,10.);
        check(policy.trial_status()==(lost?"Previous gain restored (too few comparable symbol-error samples)":
            "Previous gain restored (reception degraded during gain trial)"),"Inconclusive trial was reported as a measured rejection");
        check(policy.review().severity==datapump::fast::CaptureGainSeverity::inconclusive&&
            policy.review().reason==policy.trial_status(),"The gain trial lost its inconclusive summary");
    }
}

void distortion_trial() {
    CaptureGainPolicy policy;
    const auto baseline=signal(.62,.03);
    hold(policy,baseline,4.,2);
    check(policy.observe(baseline,4.)==3.25,"A strong verified signal did not test lower gain for distortion");
    policy.applied(4.,3.25);
    hold(policy,signal(.52,.022),3.25,6);
    hold(policy,signal(.52,.022),3.25,20);
}

void preamble_trials() {
    for(bool improve:{false,true}) {
        CaptureGainPolicy policy;
        const auto before=training(.48,.026);
        hold(policy,before,10.,2);
        check(policy.observe(before,10.)==10.75&&policy.preamble_adjustment(),
            "Verified training did not start its adjacent gain trial");
        policy.applied(10.,10.75);
        hold(policy,training(.52,.15),10.75,3);
        const auto scored=training(.52,improve?.024:.034,.70);
        hold(policy,scored,10.75,2);
        if(improve) {
            hold(policy,scored,10.75,1);
            check(policy.preamble_trial_status()=="Gain step reduced symbol error",
                "Improved training result was not retained");
        } else {
            check(policy.observe(scored,10.75)==10.&&policy.preamble_adjustment(),
                "In-window preamble trial could not reverse a worse result");
            policy.applied(10.75,10.);
            check(policy.preamble_trial_status()=="Previous gain restored (no clear symbol-error improvement)",
                "Measured training rejection was not recorded");
        }
        hold(policy,before,improve?10.75:10.,12);
        check(policy.trial_status().empty(),"Training modified DATA gain diagnostics");
    }

    CaptureGainPolicy late;
    hold(late,training(.40,.02,1.0),10.,10);
    check(late.preamble_trial_status().empty(),"Late training began a hardware gain trial");

    CaptureGainPolicy no_quality;
    const auto strong=training(.62,.025);
    hold(no_quality,strong,10.,2);
    check(no_quality.observe(strong,10.)==9.25&&no_quality.preamble_adjustment(),
        "Strong training did not test an adjacent decrease");
    no_quality.applied(10.,9.25);
    auto unscored=training(.57,.02,.80);
    unscored.preamble_evm.reset();
    hold(no_quality,unscored,9.25,3);
    unscored.preamble_comparison_timed_out=true;
    check(no_quality.observe(unscored,9.25)==10.&&no_quality.preamble_adjustment(),
        "Inconclusive training was not reversed while the window remained open");
    no_quality.applied(9.25,10.);
    check(no_quality.preamble_trial_status()=="Previous gain restored (too few comparable symbol-error samples)",
        "Timed out training was reported as a completed comparison");

    CaptureGainPolicy variable_fit;
    hold(variable_fit,training(.40,.025),10.,1);
    hold(variable_fit,training(.40,.040),10.,1);
    check(variable_fit.observe(training(.40,.045),10.)==10.75,
        "Variable-training fixture did not start its comparison");
    variable_fit.applied(10.,10.75);
    hold(variable_fit,training(.44,.030),10.75,5);
    check(variable_fit.observe(training(.44,.030),10.75)==10.,
        "Improvement within observed training-fit variation changed gain");
    variable_fit.applied(10.75,10.);

    for(bool final_fit:{false,true}) {
        CaptureGainPolicy policy;
        const auto before=training(.40,.025);
        hold(policy,before,10.,2);
        check(policy.observe(before,10.)==10.75,"Preamble cutoff fixture did not arm");
        policy.applied(10.,10.75);
        hold(policy,training(.44,.030),10.75,3);
        auto too_late=training(.44,.030,final_fit?1.5:.30);
        too_late.fitting_opening=final_fit;
        too_late.preamble_comparison_timed_out=true;
        hold(policy,too_late,10.75,1);
        check(policy.preamble_trial_status()=="Gain held for final preamble fit",
            "An expired preamble trial attempted a late reversal");
        const auto data=signal(.44,.025);
        hold(policy,data,10.75,2);
        check(policy.observe(data,10.75)==11.50&&!policy.preamble_adjustment(),
            "Preamble evidence armed a coarse DATA trial");
    }
}

void clipping_during_attenuation() {
    CaptureGainPolicy policy;
    const auto baseline=signal(.62,.03);
    hold(policy,baseline,4.,2);
    check(policy.observe(baseline,4.)==3.25,"Attenuation fixture did not start a trial");
    policy.applied(4.,3.25);
    CaptureGainObservation overload{4800,800,330,.999};
    overload.erased_intervals=1;
    hold(policy,overload,3.25,1);
    hold(policy,signal(.52,.04),3.25,6);
    check(policy.observe(overload,3.25)==-2.75,"Clipping must keep or increase attenuation");
}

void attenuated_clipping_rails() {
    struct Gain final : datapump::audio::CaptureGain {
        double db=24.;
        unsigned boost_steps=0;
        std::optional<double> gain_db() override {return db;}
        std::optional<double> set_gain_db(double target) override {return db=target;}
        std::optional<double> attenuated_clip_level() override {return std::pow(10.,-6./20.);}
        std::optional<double> reduce_overload_db(double target) override {++boost_steps;return db=target;}
    };
    const auto verify=[](std::span<const float> pcm,double expected,unsigned steps) {
        auto gain=std::make_shared<Gain>();
        datapump::fast::detail::CaptureGainFeedback feedback(gain,48000,true);
        feedback.record_input(pcm);
        check(feedback.check()==expected&&gain->boost_steps==steps,"Attenuated clipping rail evidence misclassified");
    };
    std::vector<float> pcm(4800,.1F);
    for(int i=0;i<480;++i)pcm[i]=i%2?.500F:-.500F;
    verify(pcm,18.,1);
    pcm.back()=.63F;
    verify(pcm,24.,0);

    std::ranges::fill(pcm,.1F);
    std::fill_n(pcm.begin(),4,-.500F);
    pcm.back()=.451F;
    verify(pcm,24.,0);
    std::fill_n(pcm.begin(),32,-.500F);
    verify(pcm,21.,1);
    pcm.back()=.1F;
    verify(pcm,24.,0);
}

void safe_start_peak_projection() {
    struct Gain final : datapump::audio::CaptureGain {
        double db;
        unsigned reads=0,writes=0;
        explicit Gain(double start):db(start) {}
        std::optional<double> gain_db() override {return db;}
        std::optional<double> capture_maximum_gain_db() override {++reads;return 30.;}
        std::optional<double> set_gain_db(double target) override {++writes;return db=target;}
    };
    const auto verify=[](double start,float peak,double expected,bool maximum) {
        auto gain=std::make_shared<Gain>(start);
        datapump::fast::detail::CaptureGainFeedback feedback(gain,48000,false);
        check(feedback.check()==start&&!gain->reads&&!gain->writes,"Empty capture authorized a startup gain write");
        std::vector<float> pcm(4800,peak);
        feedback.record_input(pcm);
        const auto result=feedback.check();
        check(result&&std::abs(*result-expected)<.001&&gain->reads==1&&gain->writes==1,
            "Initial gain did not respect the projected capture peak");
        check((feedback.startup_status()=="Started at maximum capture volume")==maximum,
            "Startup status did not reflect the applied gain");
    };
    verify(0.,.02F,20.*std::log10(.60/.02),false);
    verify(0.,.002F,30.,true);
    verify(30.,.02F,30.,true);
}

void matched_level_feedback(std::size_t lookahead=0,bool stale=false,
                            std::optional<double> gain_buffer_seconds=0.) {
    using namespace datapump::fast;
    struct Gain final : datapump::audio::CaptureGain {
        double db=10.;
        std::optional<double> gain_db() override {return db;}
        std::optional<double> set_gain_db(double target) override {return db=target;}
        std::optional<double> step_fine_gain_db(int direction,double) override {return db+=.75*direction;}
    };
    auto control=std::make_shared<Gain>();
    detail::CaptureGainFeedback feedback(control,48000,true,.75,{},gain_buffer_seconds);
    constexpr std::size_t slice=4800;
    std::vector<float> logical(slice+lookahead),raw(slice);
    std::uint64_t processed=0,revision=0;
    const auto feed=[&](float peak,float supported_level,double evm) {
        std::ranges::fill(raw,peak);
        // The addressed support covers the middle half. Disjoint PCM is
        // louder after the step and must not distort the EVM level match.
        for(std::size_t i=0;i<slice;++i) {
            const auto level=i>=slice/4&&i<3*slice/4?supported_level:peak;
            logical[i]=i%2?level:-level;
        }
        feedback.record_input(raw);
        feedback.record_queued(logical.size());
        ModemProgress dsp;
        dsp.last_present_signal=ReceivedSignalRange{processed+slice/4,processed+3*slice/4};
        dsp.evm=evm;
        dsp.evm_revision=++revision;
        feedback.record_receiver(logical.size(),dsp,{},logical);
        processed+=logical.size();
        if(stale) {
            // The observation was once fresh, but the receiver has consumed
            // another quarter second by the time the monitor sees it.
            feedback.record_queued(lookahead);
            feedback.record_receiver(lookahead,dsp,{});
            processed+=lookahead;
        }
        feedback.check();
    };
    feed(.33F,.08F,.026);
    feed(.48F,.08F,.026);
    feed(.31F,.08F,.026);
    if(stale||!gain_buffer_seconds) {
        check(control->db==10.,"Unqualified DATA observations started a gain trial");
        return;
    }
    check(control->db==10.75,"Matched DATA feedback did not take a gain trial");
    for(int i=0;i<3;++i)feed(.20F,.08F,.09);
    const auto increased=static_cast<float>(.08*std::pow(10.,.75/20.));
    for(int i=0;i<3;++i)feed(.20F,increased,.024);
    check(control->db==10.75&&feedback.trial_status()=="Gain step reduced symbol error",
        "Matched EVM support was replaced with the raw monitor interval");
}

enum class GainRestoreResult { restored, unchanged, partial, unavailable, exception };

void held_ofdm_gain_feedback(GainRestoreResult restore_result,std::string_view expected_status) {
    using namespace datapump::fast;
    struct Gain final : datapump::audio::CaptureGain {
        double db=10.;
        GainRestoreResult restore_result=GainRestoreResult::restored;
        std::optional<double> gain_db() override {return db;}
        std::optional<double> set_gain_db(double target) override {return db=target;}
        std::optional<double> step_fine_gain_db(int direction,double) override {
            if(direction<0) {
                switch(restore_result) {
                case GainRestoreResult::restored: break;
                case GainRestoreResult::unchanged: return db;
                case GainRestoreResult::partial: return db-=.5;
                case GainRestoreResult::unavailable: return {};
                case GainRestoreResult::exception: throw std::runtime_error("Input control revoked");
                }
            }
            return db+=.75*direction;
        }
    };
    auto control=std::make_shared<Gain>();
    control->restore_result=restore_result;
    detail::CaptureGainFeedback feedback(control,48000,true,.75,{},0.,true);
    constexpr std::size_t slice=4800;
    std::vector<float> pcm(slice);
    std::uint64_t processed=0,revision=0;
    const auto feed=[&](double display,float level,std::optional<double> held={},
                        std::optional<std::uint64_t> first={}) {
        for(std::size_t i=0;i<pcm.size();++i)pcm[i]=i%2?level:-level;
        ModemProgress dsp;
        dsp.acquired=true;
        dsp.evm=display;
        dsp.evm_revision=++revision;
        dsp.last_present_signal=ReceivedSignalRange{processed+slice/2,processed+slice};
        if(held)dsp.data_gain=DataGainEvidence{{first.value_or(processed),processed+slice},*held};
        feedback.record_input(pcm);
        feedback.record_queued(pcm.size());
        feedback.record_receiver(pcm.size(),dsp,{},pcm);
        processed+=pcm.size();
        feedback.check();
    };
    for(int i=0;i<3;++i)feed(.03,.08F);
    check(control->db==10.,"Display EVM substituted for missing held OFDM evidence");
    for(int i=0;i<3;++i)feed(8.,.08F,.026);
    check(control->db==10.75,"A deep null in display EVM vetoed held OFDM gain evidence");

    const auto old_support=processed+2*slice;
    const auto new_level=static_cast<float>(.08*std::pow(10.,.75/20.));
    for(int i=0;i<3;++i)feed(8.,new_level);
    // These display intervals start after settling. Their actual measurement
    // aperture includes samples from before the hardware settled.
    for(int i=0;i<3;++i)feed(8.,new_level,.010,old_support);
    check(control->db==10.75&&feedback.trial_status().empty(),
        "A mixed-gain OFDM aperture voted using only the display interval");
    for(int i=0;i<3;++i)feed(8.,new_level,.05);
    check((control->db==10.)==(restore_result==GainRestoreResult::restored)&&
        feedback.trial_status()==expected_status,"Trial status did not reflect the OFDM gain restoration readback");
    if(restore_result!=GainRestoreResult::restored)
        check(feedback.review().severity==CaptureGainSeverity::failure&&feedback.review().reason==expected_status,
            "Unconfirmed restoration was not retained as a gain failure");
    if(restore_result==GainRestoreResult::unavailable||restore_result==GainRestoreResult::exception)
        check(!feedback.check()&&feedback.trial_status()==expected_status,
            "An unavailable input control resumed or lost its restoration status");
}

void capture_buffer_settling() {
    using namespace datapump::fast;
    struct Gain final : datapump::audio::CaptureGain {
        double db=10.;
        std::optional<double> gain_db() override {return db;}
        std::optional<double> set_gain_db(double target) override {return db=target;}
        std::optional<double> step_fine_gain_db(int direction,double) override {return db+=.75*direction;}
    };
    auto control=std::make_shared<Gain>();
    constexpr std::uint32_t rate=48000;
    detail::CaptureGainFeedback feedback(control,rate,true,.75,std::nullopt,.50);
    constexpr std::size_t slice=3200;
    constexpr float baseline_level=.08F;
    std::uint64_t processed=0,revision=0;
    const auto feed=[&](std::size_t count,float level,std::optional<double> evm={}) {
        std::vector<float> pcm(count);
        for(std::size_t i=0;i<count;++i)pcm[i]=i%2?level:-level;
        ModemProgress dsp;
        dsp.acquired=true;
        if(evm) {
            dsp.last_present_signal=ReceivedSignalRange{processed,processed+count};
            dsp.evm=*evm;
            ++revision;
        }
        dsp.evm_revision=revision;
        feedback.record_input(pcm);
        feedback.record_queued(count);
        feedback.record_receiver(count,dsp,{},pcm);
        processed+=count;
    };
    for(int i=0;i<3;++i) {feed(slice,baseline_level,.026);feedback.check();}
    check(control->db==10.75,"Buffered capture fixture did not start a fine gain trial");
    for(int i=0;i<3;++i)feedback.check();

    // A delayed endpoint can deliver PCM recorded before the write after
    // these monitor polls. All three ranges start more than .25 s beyond
    // the application frontier, yet end before the .50 s endpoint bound.
    feed(12800,baseline_level);
    for(int i=0;i<3;++i) {feed(slice,baseline_level,.018);feedback.check();}
    check(control->db==10.75&&feedback.trial_status().empty(),
        "Buffered pre-write symbol errors were scored at the new gain");

    feed(1600,baseline_level);
    const auto new_level=static_cast<float>(baseline_level*std::pow(10.,.75/20.));
    for(int i=0;i<3;++i) {feed(slice,new_level,.030);feedback.check();}
    check(control->db==10.&&feedback.trial_status()=="Previous gain restored (no clear symbol-error improvement)",
        "Fresh post-write measurements did not decide the trial");
}

void backlog_veto() {
    using namespace datapump::fast;
    struct Gain final : datapump::audio::CaptureGain {
        double db=10.;
        std::optional<double> gain_db() override {return db;}
        std::optional<double> set_gain_db(double target) override {return db=target;}
        std::optional<double> step_fine_gain_db(int direction,double) override {return db+=.75*direction;}
    };
    auto control=std::make_shared<Gain>();
    detail::CaptureGainFeedback feedback(control,48000,true);
    constexpr std::size_t slice=4800;
    std::vector<float> pcm(slice,.38F);
    std::uint64_t processed=0,revision=0;
    DecodeSnapshot coding;
    const auto input=[&] {
        feedback.record_input(pcm);
        feedback.record_queued(slice);
    };
    const auto receive=[&](double evm) {
        ModemProgress dsp;
        dsp.last_present_signal=ReceivedSignalRange{processed,processed+slice};
        dsp.evm=evm;
        dsp.evm_revision=++revision;
        processed+=slice;
        feedback.record_receiver(slice,dsp,coding);
    };
    for(int i=0;i<3;++i) {input();receive(.026);feedback.check();}
    check(control->db==10.75,"Fresh EVM did not start an input gain trial");
    input();input();input();input();
    ++coding.ldpc_failed_frames;
    receive(.019);
    // The decoder produced an error during settling, with 300 ms of PCM
    // still queued. A later low EVM cannot hide that error.
    for(int i=0;i<3;++i)feedback.check();
    for(int i=0;i<3;++i)receive(.019);
    check(feedback.check()==10.,"Backlogged decoder error did not roll back the trial");
}

void preamble_feedback() {
    using namespace datapump::fast;
    struct Gain final : datapump::audio::CaptureGain {
        double db=10.;
        std::vector<double> attempted_limits;
        std::function<void()> during_unity;
        std::optional<double> gain_db() override {return db;}
        std::optional<double> set_gain_db(double target) override {return db=target;}
        std::optional<double> capture_unity_gain_db() override {
            if(during_unity)during_unity();
            return {};
        }
        std::optional<double> step_fine_gain_db(int direction,double maximum) override {
            attempted_limits.push_back(maximum);
            return maximum>=.75?db+=.75*direction:db;
        }
    };
    constexpr std::uint64_t deadline=120000;
    constexpr std::size_t slice=4800;
    const auto run=[&](bool delay_write) {
        auto control=std::make_shared<Gain>();
        detail::CaptureGainFeedback feedback(control,48000,true,.40);
        std::vector<float> pcm(slice,.38F);
        std::uint64_t processed=0,revision=0;
        const auto feed=[&](double evm,bool data=false,bool overlap=false) {
            feedback.record_input(pcm);
            feedback.record_queued(slice);
            ModemProgress dsp;
            const ReceivedSignalRange range{processed-(overlap?slice:0),processed+slice};
            if(data) {
                dsp.acquired=true;
                dsp.last_present_signal=range;
                dsp.evm=evm;
                dsp.evm_revision=++revision;
            } else dsp.preamble_gain=PreambleGainEvidence{range,deadline,evm};
            processed+=slice;
            feedback.record_receiver(slice,dsp,{});
            feedback.check();
        };
        feed(.026);
        feed(.026,false,true);
        feed(.026);
        check(control->attempted_limits.empty(),"Overlapping training observations armed the gain trial");
        if(delay_write) {
            // Actual queued input advanced while the monitor queried unity.
            // Even a previously eligible observation cannot permit the write.
            control->during_unity=[&] {feedback.record_queued(deadline);};
            feed(.026);
            check(control->attempted_limits.empty()&&control->db==10.,
                "An earlier preamble decision authorized a backlogged hardware write");
            check(feedback.preamble_trial_status()=="Gain held for final preamble fit",
                "A late hardware write veto lost its outcome");
            return;
        }
        feed(.026);
        check(control->attempted_limits==std::vector{.75}&&control->db==10.75,
            "Verified preamble observations did not authorize a .75 dB step");
        // These readings were buffered around the earlier gain. They would
        // reject the trial if mistaken for settled observations.
        for(int i=0;i<5;++i)feed(.1);
        for(int i=0;i<3;++i)feed(.024);
        check(control->attempted_limits==std::vector{.75}&&control->db==10.75&&
              feedback.preamble_trial_status()=="Gain step reduced symbol error",
            "Buffered preamble EVM contaminated the comparison");
        for(int i=0;i<3;++i)feed(.024,true);
        check(control->attempted_limits==std::vector{.75,.40}&&
              feedback.trial_status()=="Gain held at hardware limit",
            "Verified DATA received the larger preamble hardware allowance");
    };
    run(false);
    run(true);
}
} // namespace

int main() try {
    overload();
    coarse_gain_steps();
    headroom();
    prelock_recovery();
    high_start_background();
    colored_idle_cap();
    high_start_weak_opening();
    accepted_trial();
    quality_regression();
    baseline_outlier();
    matched_level_trial();
    stale_baseline();
    trial_vetoes();
    distortion_trial();
    preamble_trials();
    clipping_during_attenuation();
    attenuated_clipping_rails();
    safe_start_peak_projection();
    matched_level_feedback();
    matched_level_feedback(12500);
    matched_level_feedback(12500,true);
    matched_level_feedback(0,false,std::nullopt);
    held_ofdm_gain_feedback(GainRestoreResult::restored,"Previous gain restored (no clear symbol-error improvement)");
    held_ofdm_gain_feedback(GainRestoreResult::unchanged,"Could not restore previous input gain");
    held_ofdm_gain_feedback(GainRestoreResult::partial,"Could not restore previous input gain");
    held_ofdm_gain_feedback(GainRestoreResult::unavailable,"Previous input gain could not be verified");
    held_ofdm_gain_feedback(GainRestoreResult::exception,"Previous input gain could not be verified");
    capture_buffer_settling();
    backlog_veto();
    preamble_feedback();
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
