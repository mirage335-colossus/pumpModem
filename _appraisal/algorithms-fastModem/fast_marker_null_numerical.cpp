#include "datapump/fast/profile.hpp"
#include "fast/ssb_frontend.hpp"
#include "fast/ssb_local_fir.hpp"
#include "fast/ssb_equalizer.hpp"
#include "fast/ssb_acquisition_workers.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>

using namespace datapump::fast;
using namespace datapump::fast::detail;
namespace {
using C=std::complex<double>;
void require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
enum class Input {zero,nan,infinity,underflow,overflow,noise};
void short_marker_preserves_legacy_scoring() {
    auto profile=capacity_profile(Channel::ssb);profile.channel=Channel::acoustic;profile.ldpc_frame_bits=64800;
    validate(profile);
    const auto frontend=make_ssb_frontend_geometry(profile.sample_rate,profile.carrier_hz);
    SsbAcquisitionLock lock{frontend.radius(),-double(frontend.radius()),0.,{{0.,0.,{1.,0.}}},{}};
    lock.diagnostics.public_holdout_nmse=.001;
    SsbLocalFir model(profile,frontend,lock);
    require(!model.supports_joint_markers(),"A64-symbol marker advertised an unsupported joint bank");
    const auto group=model.quiet_groups(1).front();
    std::vector<C> samples((group.past_last-frontend.radius())/frontend.decimation+1);
    require(bool(model.score_group({frontend.radius(),frontend.decimation,samples},1,0)),
        "An unsupported joint geometry blocked its existing complete public-word scorer");
}
void decision_priority() {
    SsbMarkerNullEvidence evidence{};evidence.observable=true;
    evidence.joint_fraction=.85;evidence.noise_reference_fraction=.95;
    evidence.normalized_excess=(.85-.95)/(1.-.85);
    require(ssb_marker_null_decision(evidence)==SsbPublicPresence::present,
        "Normalized absence overrode an independent strong marker veto");
    evidence.joint_fraction=.392;evidence.noise_reference_fraction=.095;
    evidence.normalized_excess=(.392-.095)/(1.-.392);
    require(ssb_marker_null_decision(evidence)==SsbPublicPresence::no_detection,
        "Ambiguous continuing marker was counted absent");
    evidence.joint_fraction=.1;evidence.normalized_excess=(.1-.095)/.9;
    require(ssb_marker_null_decision(evidence)==SsbPublicPresence::absent,
        "Finite supported noise marker lost its normalized null");
    evidence.observable=false;
    require(ssb_marker_null_decision(evidence)==SsbPublicPresence::no_detection,
        "Unobservable marker licensed physical absence");
    evidence.observable=true;evidence.joint_fraction=std::numeric_limits<double>::quiet_NaN();
    require(ssb_marker_null_decision(evidence)==SsbPublicPresence::no_detection,
        "Nonfinite marker licensed physical absence");
}
void check(Input input) {
    const auto profile=capacity_profile(Channel::ssb);
    const auto frontend=make_ssb_frontend_geometry(profile.sample_rate,profile.carrier_hz);
    SsbAcquisitionLock lock{frontend.radius(),-double(frontend.radius()),0.,{{0.,0.,{1.,0.}}},{}};
    lock.diagnostics.public_holdout_nmse=.001;
    SsbLocalFir model(profile,frontend,lock,{},.0027*profile.sample_rate,true);
    const auto ranges=model.quiet_groups(1);
    const auto range=ranges.front();
    std::vector<C> samples((ranges.back().past_last-frontend.radius())/frontend.decimation+1);
    const auto first=(range.first-frontend.radius())/frontend.decimation;
    const auto count=(range.past_last-range.first)/frontend.decimation;
    auto marker=std::span(samples).subspan(first,count);
    switch(input) {
    case Input::zero:break;
    case Input::nan:marker[count/2]={std::numeric_limits<double>::quiet_NaN(),0.};break;
    case Input::infinity:marker[count/2]={0.,std::numeric_limits<double>::infinity()};break;
    case Input::underflow:std::ranges::fill(marker,C{1e-200,-1e-200});break;
    case Input::overflow:std::ranges::fill(marker,C{1e300,-1e300});break;
    case Input::noise: {
        std::mt19937 random(773);std::normal_distribution<double> noise;
        for(auto& value:samples)value={noise(random),noise(random)};
        break;
    }}
    const auto evidence=model.marker_null_evidence({frontend.radius(),frontend.decimation,samples},1);
    require(bool(evidence),"Complete numerical marker fixture was not evaluated");
    require(model.shared_workspace_bound()>=evidence->workspace_bytes,
        "Shared workspace reservation omitted the native marker peak");
    if(input==Input::zero) {
        require(evidence->observable&&evidence->joint_fraction==0.&&evidence->normalized_excess==0.,
            "Literal zero marker did not preserve physical absence");
    } else if(input==Input::noise) {
        SsbEqualizer sparse(profile,frontend,lock);
        const auto sparse_bound=sparse.serial_workspace_bound();
        require(sparse_bound>sparse.workspace_bytes()&&
                sparse_bound>2*3072*SsbChannelModel::maximum_row_symbols*sizeof(C),
            "Sparse serial reservation omitted retained state or its maximum inverse bands");
        require(evidence->observable&&std::isfinite(evidence->joint_fraction)&&
                evidence->joint_fraction>=0.&&evidence->joint_fraction<=1.&&
                std::isfinite(evidence->noise_reference_fraction)&&evidence->noise_reference_fraction>0.&&
                evidence->noise_reference_fraction<1.&&evidence->retained_noise_fraction>0.&&
                std::isfinite(evidence->normalized_excess),
            "Ordinary finite marker lost its reliable covariance reference");
        auto pool=std::make_shared<SsbWorkPool>(4);
        SsbLocalFir parallel(profile,frontend,lock,{},.0027*profile.sample_rate,true);
        parallel.set_work_pool(pool);
        const auto paired=parallel.marker_null_evidence({frontend.radius(),frontend.decimation,samples},1);
        require(paired&&paired->observable&&paired->joint_fraction==evidence->joint_fraction&&
                paired->minimum_retained_fraction==evidence->minimum_retained_fraction&&
                paired->noise_reference_fraction==evidence->noise_reference_fraction&&
                paired->retained_noise_fraction==evidence->retained_noise_fraction&&
                paired->normalized_excess==evidence->normalized_excess&&
                paired->nuisance_rank==evidence->nuisance_rank&&paired->channel_rank==evidence->channel_rank&&
                pool->started_helpers()>0&&pool->started_helpers()<pool->worker_budget(),
            "Parallel marker work changed the serial numerical decision or did not execute");
        require(ssb_marker_null_decision(*paired)==ssb_marker_null_decision(*evidence),
            "Parallel marker work changed a physical presence decision");
        SsbQuietUnitDiagnostics serial_body,parallel_body;
        const SsbAcquisitionView view{frontend.radius(),frontend.decimation,samples};
        const auto before=model.score_group(view,1,1,{}, {},&serial_body);
        const auto after=parallel.score_group(view,1,1,{}, {},&parallel_body);
        require(before&&after&&before==after&&serial_body.count==parallel_body.count&&
            serial_body.observable==parallel_body.observable,
            "Parallel singleton scans changed a complete public-unit decision");
        for(std::size_t i=0;i<serial_body.count;++i) {
            const auto& a=serial_body.groups[i];const auto& b=parallel_body.groups[i];
            require(a.centers==b.centers&&a.raw_template_energy==b.raw_template_energy&&
                a.projected_template_energy==b.projected_template_energy&&a.projected_input_energy==b.projected_input_energy&&
                a.cross_squared==b.cross_squared&&a.squared_coherence==b.squared_coherence&&a.amplitude==b.amplitude&&
                a.informative==b.informative&&a.strong==b.strong,
                "Parallel singleton scans changed a serial coherence or amplitude veto");
        }
        require(!model.marker_null_evidence({frontend.radius(),frontend.decimation,
            std::span(samples).first(first+count-1)},1),
            "Cached marker bypassed its complete observed-support precondition");
    } else require(!evidence->observable,"Invalid or underflowed marker licensed a physical null");
}
}
int main()try {
    decision_priority();
    short_marker_preserves_legacy_scoring();
    for(const auto input:{Input::zero,Input::nan,Input::infinity,Input::underflow,Input::overflow,Input::noise})check(input);
    std::cout<<"Marker numerical fail-closed contract passed\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
