#include "ssb_carrier.hpp"
#include "sync_keystream.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>

namespace datapump::fast::detail::ssb_carrier {
namespace {
std::size_t search_samples(const Profile& profile,std::uint32_t rate) {
    if(profile.modulation==ModulationFamily::fsk)return fsk_search_samples(profile,rate);
    if(profile.acoustic_ofdm)return ofdm_search_samples(profile,rate);
    return qam_search_samples(profile,rate);
}

std::optional<Proposal> search(const Search& query) {
    if(query.profile.modulation==ModulationFamily::fsk)return find_fsk(query);
    if(query.profile.acoustic_ofdm)return find_ofdm(query);
    return find_qam(query);
}
}

Acquisition::Acquisition(const Profile& p,std::uint32_t rate,ChannelAssumptions assumptions,
                         WaveformSettings waveform,std::stop_token stop,double if_radius_hz)
    :profile_(p),rate_(rate),assumptions_(assumptions),waveform_(std::move(waveform)),stop_(stop),if_radius_hz_(if_radius_hz),
     region_(rate/5),horizon_(search_samples(profile_,rate_)),retention_(rate/2) {
    if(!horizon_||horizon_>12ULL*rate_)throw Error("Fast SSB acquire window exceeds its local processing bound");
    pcm_.reserve(horizon_+3*region_+retention_);
}

std::size_t Acquisition::consume(std::span<const float> samples,std::uint64_t batch_end) {
    std::size_t used=0;
    while(!samples.empty()&&!proposal_&&!stop_.stop_requested()) {
        const auto target=first_origin_+region_-1+horizon_;
        const auto count=std::min(samples.size(),target-pcm_.size());
        const auto block=samples.first(count);
        if(!std::ranges::all_of(block,[](float v){return std::isfinite(v);}))
            throw Error("Fast SSB carrier acquisition received nonfinite audio");
        pcm_.insert(pcm_.end(),block.begin(),block.end());
        samples=samples.subspan(count);
        used+=count;
        if(pcm_.size()!=target)break;

        const auto center=front_+first_origin_+region_/2;
        const auto past=batch_end>center?batch_end-center:0;
        const auto references=receive_waveforms(profile_,waveform_,double(past)/rate_);
        std::array<std::uint64_t,3> epochs{};
        std::ranges::transform(references,epochs.begin(),[](const auto& reference){return reference.epoch();});
        const auto band=occupied_upper_hz(profile_)*assumptions_.baseband_ppm*assumptions_.margin*1e-6;
        const auto bound=if_radius_hz_>0.?if_radius_hz_:assumptions_.ssb_capture_offset_hz+band;
        proposal_=search({profile_,rate_,pcm_,first_origin_,first_origin_+region_-1,
            std::span(epochs).first(references.size()),waveform_,assumptions_,bound,stop_,if_radius_hz_>0.?satellite_if_shift_hz:0.});
        if(proposal_&&(!std::isfinite(proposal_->offset_hz)||std::abs(proposal_->offset_hz)>bound+.5||
           proposal_->origin<first_origin_||proposal_->origin>=first_origin_+region_))proposal_.reset();
        if(!proposal_)advance();
    }
    return used;
}

std::uint64_t Acquisition::opening_tick() const noexcept {return front_+proposal_->origin;}

void Acquisition::advance() {
    proposal_.reset();
    first_origin_+=region_;
    if(first_origin_>retention_+2*region_) {
        const auto discard=first_origin_-retention_;
        pcm_.erase(pcm_.begin(),pcm_.begin()+static_cast<std::ptrdiff_t>(discard));
        first_origin_-=discard;
        front_+=discard;
    }
}

void Acquisition::release(){std::vector<float>{}.swap(pcm_);}
std::size_t Acquisition::workspace_bytes() const noexcept {return pcm_.capacity()*sizeof(float);}

Translation::Translation(std::uint32_t rate,double frequency,bool satellite_if)
    :radius_((static_cast<std::size_t>(rate)*6/1000)|1U),center_(radius_),
     step_(std::polar(1.,-2.*std::numbers::pi*frequency/rate)) {
    if(satellite_if) {
        // Select one analytic sideband before returning to real audio. A
        // plain real translation would fold signals below the virtual dial
        // on top of the desired training and DATA.
        constexpr std::array offsets{0};
        filter_.emplace(offsets,0.,0.);
        if_dial_=satellite_if_shift_hz+frequency-12000.;
        warmup_=radius_=audio::IfProjector<1>::delay_frames;
        return;
    }
    pcm_.reserve(2*radius_+maximum_block+1);
    pcm_.resize(radius_);
    output_.reserve(maximum_block);
    kernel_.reserve(radius_/2+1);
    for(std::size_t lag=1;lag<=radius_;lag+=2) {
        const auto angle=std::numbers::pi*lag/(radius_+1);
        const auto taper=.42+.5*std::cos(angle)+.08*std::cos(2.*angle);
        kernel_.push_back(2.*taper/(std::numbers::pi*lag));
    }
}

std::span<const float> Translation::push(std::span<const float> samples) {
    if(samples.size()>maximum_block)throw Error("Fast SSB audio translation block exceeds its fixed bound");
    if(filter_) {
        filter_->process(samples,if_dial_,0.);
        const auto output=filter_->audio(0);
        const auto skip=std::min(warmup_,output.size());
        warmup_-=skip;
        return output.subspan(skip);
    }
    pcm_.insert(pcm_.end(),samples.begin(),samples.end());
    output_.clear();
    for(;center_+radius_<pcm_.size();++center_) {
        double quadrature=0.;
        for(std::size_t i=0;i<kernel_.size();++i) {
            const auto lag=2*i+1;
            quadrature+=kernel_[i]*(pcm_[center_-lag]-pcm_[center_+lag]);
        }
        output_.push_back(static_cast<float>(pcm_[center_]*rotation_.real()-quadrature*rotation_.imag()));
        rotation_*=step_;
        if(++rotation_count_==4096) {
            rotation_/=std::abs(rotation_);
            rotation_count_=0;
        }
    }
    const auto discard=center_-radius_;
    pcm_.erase(pcm_.begin(),pcm_.begin()+static_cast<std::ptrdiff_t>(discard));
    center_=radius_;
    return output_;
}

std::size_t Translation::workspace_bytes() const noexcept {
    if(filter_)return filter_->workspace_bytes();
    return kernel_.capacity()*sizeof(double)+(pcm_.capacity()+output_.capacity())*sizeof(float);
}

}
