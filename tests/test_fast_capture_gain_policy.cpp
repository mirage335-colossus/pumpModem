#include "../src/fast/capture_gain.hpp"

#include <iostream>
#include <stdexcept>

using datapump::fast::detail::CaptureGainObservation;
using datapump::fast::detail::CaptureGainPolicy;

namespace {
void check(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
}

CaptureGainObservation signal(double peak,double evm) {
    return {4800,0,0,peak,true,evm};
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

void accepted_trial() {
    CaptureGainPolicy policy;
    const auto baseline=signal(.48,.026);
    hold(policy,baseline,10.,2);
    check(policy.observe(baseline,10.)==10.75,"Stable verified weak signal did not start a small trial");
    policy.applied(10.,10.75);
    hold(policy,signal(.52,.15),10.75,3);
    hold(policy,signal(.52,.0246),10.75,3);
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
    hold(policy,baseline,10.,45);
    hold(policy,{4800,0,0,.01},10.,20);
    hold(policy,baseline,10.,2);
    check(policy.observe(baseline,10.)==10.75,"A new signal received no gain trial after a quiet gap");
    policy.applied(10.,10.);
    hold(policy,baseline,10.,45);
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
} // namespace

int main() try {
    overload();
    coarse_gain_steps();
    headroom();
    prelock_recovery();
    accepted_trial();
    quality_regression();
    baseline_outlier();
    stale_baseline();
    trial_vetoes();
    distortion_trial();
    clipping_during_attenuation();
    attenuated_clipping_rails();
    backlog_veto();
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
