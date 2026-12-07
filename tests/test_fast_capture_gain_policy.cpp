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

void accepted_trial() {
    CaptureGainPolicy policy;
    const auto baseline=signal(.38,.026);
    hold(policy,baseline,10.,2);
    check(policy.observe(baseline,10.)==11.5,"Stable verified weak signal did not start a small trial");
    policy.applied(10.,12.);
    hold(policy,signal(.46,.15),12.,3);
    hold(policy,signal(.48,.019),12.,3);
    hold(policy,signal(.48,.019),12.,25);
}

void quality_regression() {
    CaptureGainPolicy policy;
    const auto baseline=signal(.36,.020);
    hold(policy,baseline,10.,2);
    check(policy.observe(baseline,10.)==11.5,"Quality regression fixture did not start a trial");
    policy.applied(10.,11.5);
    hold(policy,baseline,11.5,3);
    hold(policy,signal(.42,.034),11.5,2);
    check(policy.observe(signal(.42,.002),11.5)==10.,"An isolated good measurement retained a worse trial");
    policy.applied(11.5,10.);
    hold(policy,baseline,10.,45);
    hold(policy,{4800,0,0,.01},10.,20);
    hold(policy,baseline,10.,2);
    check(policy.observe(baseline,10.)==11.5,"A new signal received no gain trial after a quiet gap");
    policy.applied(10.,10.);
    hold(policy,baseline,10.,45);
}

void baseline_outlier() {
    CaptureGainPolicy policy;
    const auto clean=signal(.33,.02);
    hold(policy,clean,10.,1);
    hold(policy,signal(.34,.08),10.,1);
    check(policy.observe(clean,10.)==11.5,"Baseline outlier fixture did not start a trial");
    policy.applied(10.,11.5);
    hold(policy,clean,11.5,3);
    const auto worse=signal(.40,.024);
    hold(policy,worse,11.5,2);
    check(policy.observe(worse,11.5)==10.,"A poor baseline outlier made a gain regression look better");
    policy.applied(11.5,10.);
}

void stale_baseline() {
    CaptureGainPolicy policy;
    const auto clean=signal(.33,.02);
    hold(policy,clean,10.,2);
    hold(policy,{4800,0,0,.33,true},10.,15);
    hold(policy,clean,10.,2);
    check(policy.observe(clean,10.)==11.5,"Quality did not form a fresh baseline after sparse observations");
    policy.applied(10.,11.5);
}

void trial_vetoes() {
    const auto baseline=signal(.33,.040);
    for(bool lost:{true,false}) {
        CaptureGainPolicy policy;
        hold(policy,baseline,10.,2);
        check(policy.observe(baseline,10.)==11.5,"Trial veto fixture did not start a trial");
        policy.applied(10.,11.5);
        hold(policy,{},11.5,3);
        auto observation=signal(.39,.023);
        if(lost) {
            // A fade is incomparable even when a newly verified interval has
            // a deceptively better EVM. The comparison still times out.
            observation.peak=.1;
            hold(policy,observation,11.5,24);
        } else observation.failed_frames=1;
        check(policy.observe(observation,11.5)==10.,"Incomparable or failed receive evidence did not veto gain");
        policy.applied(11.5,10.);
    }
}

void distortion_trial() {
    CaptureGainPolicy policy;
    const auto baseline=signal(.62,.03);
    hold(policy,baseline,4.,2);
    check(policy.observe(baseline,4.)==2.5,"A strong verified signal did not test lower gain for distortion");
    policy.applied(4.,2.5);
    hold(policy,signal(.52,.022),2.5,6);
    hold(policy,signal(.52,.022),2.5,20);
}

void clipping_during_attenuation() {
    CaptureGainPolicy policy;
    const auto baseline=signal(.62,.03);
    hold(policy,baseline,4.,2);
    check(policy.observe(baseline,4.)==2.5,"Attenuation fixture did not start a trial");
    policy.applied(4.,2.5);
    CaptureGainObservation overload{4800,800,330,.999};
    overload.erased_intervals=1;
    hold(policy,overload,2.5,1);
    hold(policy,signal(.52,.04),2.5,6);
    check(policy.observe(overload,2.5)==-3.5,"Clipping must keep or increase attenuation");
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
    check(control->db==11.5,"Fresh EVM did not start an input gain trial");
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
