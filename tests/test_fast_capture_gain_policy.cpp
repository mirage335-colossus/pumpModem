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
    unconfirmed.lag_correlation=.30;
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
    check(policy.trial_status()=="No clear symbol-error improvement","Measured rejection lost its result");
    hold(policy,baseline,10.,45);
    hold(policy,{4800,0,0,.01},10.,20);
    hold(policy,baseline,10.,2);
    check(policy.observe(baseline,10.)==10.75,"A new signal received no gain trial after a quiet gap");
    policy.applied(10.,10.);
    hold(policy,baseline,10.,45);
    check(policy.trial_status()=="Gain held at hardware limit","A hardware no-op was reported as measured EVM");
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
        check(policy.trial_status()==(lost?"Insufficient comparable symbol-error samples":
            "Gain trial ended after reception degraded"),"Inconclusive trial was reported as a measured rejection");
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
            check(policy.preamble_trial_status()=="No clear symbol-error improvement",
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
    check(no_quality.preamble_trial_status()=="Insufficient comparable symbol-error samples",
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
    high_start_weak_opening();
    accepted_trial();
    quality_regression();
    baseline_outlier();
    stale_baseline();
    trial_vetoes();
    distortion_trial();
    preamble_trials();
    clipping_during_attenuation();
    attenuated_clipping_rails();
    backlog_veto();
    preamble_feedback();
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
