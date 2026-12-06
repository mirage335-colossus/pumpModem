#include "receive_pcm_queue.hpp"
#include "datapump/fast/ldpc.hpp"
#include "fsk_schedule.hpp"
#include <algorithm>
#include <mutex>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace datapump::fast::detail {

bool expected_audio_cancellation(const std::exception& error,std::stop_token stop) noexcept {
    // The audio API reports cooperative stop with this Error. A concurrent
    // stop does not turn a previously thrown device fault into cancellation.
    return stop.stop_requested() && std::string_view(error.what())=="audio operation cancelled";
}

std::size_t receive_pcm_capacity(const Profile& profile) {
    const auto rate=static_cast<std::size_t>(profile.sample_rate);
    if(fsk::uses_active_training(profile)) {
        // Capture continues while active terminal scoring compares paired
        // groups. Reserve two comparison windows plus normal one-second
        // ingress at the native capture rate. This buffers finite bursts.
        constexpr auto comparison_symbols=2*fsk::active_group_symbols;
        const auto reserve=fsk::symbol_tick(profile.sample_rate,2*comparison_symbols);
        return rate+static_cast<std::size_t>(reserve);
    }
    // Coherent quiet scoring can prepare a new bounded workspace while live
    // PCM keeps arriving. Keep the existing reserve on these SC routes.
    if(ssb_capacity_framing(profile)||compact_acoustic_framing(profile))return 8*rate;
    if(profile.extended_line_blocks) {
        // Two partly erased bulk rows can arrive before the consumer has
        // caught up from LDPC decoding the first. Keep one second per local
        // frame, plus an ingress second, for this bounded burst. Capture
        // stays within the same native stream and holds no search history.
        const auto frames=profile.interleave_depth;
        if(!frames||frames>16)
            throw std::invalid_argument("Fast bulk cable capture requires 1..16 local LDPC frames");
        return rate*(1+frames);
    }
    if(profile.acoustic_ofdm) {
        // A full LDPC cycle is decoded synchronously while capture continues.
        // Use the same bounded per-frame burst allowance as the wire path,
        // keeping the existing four-second minimum for shorter cycles.
        if(profile.capacity_mode && !profile.compact_convolutional &&
           profile.ldpc_frame_bits==ldpc::coded_bits) {
            const auto frames=profile.interleave_depth;
            if(!frames || frames>16)
                throw std::invalid_argument("Fast acoustic capture requires 1..16 local LDPC frames");
            return std::max(4*rate,rate+(rate*frames+1)/2);
        }
        return 4*rate;
    }
    if(profile.channel==Channel::wire && profile.capacity_mode &&
       !profile.compact_convolutional && profile.ldpc_frame_bits==ldpc::coded_bits) {
        const auto frames=profile.interleave_depth;
        if(!frames || frames>16)
            throw std::invalid_argument("Fast wire capture requires 1..16 local LDPC frames");
        // A failed four-frame cycle blocked the capture consumer for nearly
        // two seconds in a physical cable test. Allow half a second per
        // full-size frame on top of the existing one-second ingress reserve.
        // This absorbs a bounded burst, without assuming sustained capacity.
        return rate+(rate*frames+1)/2;
    }
    return rate;
}

ReceivePcmQueue::ReceivePcmQueue(std::size_t capacity):samples_(capacity) {
    if(samples_.empty())throw std::invalid_argument("Fast capture queue requires a positive capacity");
}

bool ReceivePcmQueue::push(std::span<const float> input) {
    const std::lock_guard lock(mutex_);
    if(closed_)return false;
    if(input.size()>samples_.size()-size_) {
        overflow_=true;
        closed_=true;
        ready_.notify_all();
        space_.notify_all();
        return false;
    }
    const auto write=(head_+size_)%samples_.size();
    const auto first=std::min(input.size(),samples_.size()-write);
    std::ranges::copy(input.first(first),samples_.begin()+static_cast<std::ptrdiff_t>(write));
    std::ranges::copy(input.subspan(first),samples_.begin());
    size_+=input.size();
    peak_=std::max(peak_,size_);
    ready_.notify_one();
    return true;
}

bool ReceivePcmQueue::push_wait(std::span<const float> input,std::stop_token stop) {
    std::unique_lock lock(mutex_);
    if(closed_||stop.stop_requested())return false;
    if(input.size()>samples_.size()) {
        overflow_=true;closed_=true;
        ready_.notify_all();space_.notify_all();
        return false;
    }
    space_.wait(lock,stop,[&]{return closed_||input.size()<=samples_.size()-size_;});
    if(closed_||stop.stop_requested())return false;
    const auto write=(head_+size_)%samples_.size();
    const auto first=std::min(input.size(),samples_.size()-write);
    std::ranges::copy(input.first(first),samples_.begin()+static_cast<std::ptrdiff_t>(write));
    std::ranges::copy(input.subspan(first),samples_.begin());
    size_+=input.size();
    peak_=std::max(peak_,size_);
    ready_.notify_one();
    return true;
}

std::size_t ReceivePcmQueue::pop(std::span<float> output,std::stop_token stop,Clock::time_point deadline) {
    std::unique_lock lock(mutex_);
    const auto available=[&]{return size_ || closed_;};
    if(deadline==Clock::time_point::max())ready_.wait(lock,stop,available);
    else ready_.wait_until(lock,stop,deadline,available);
    if(stop.stop_requested() || overflow_ || !error_.empty())return 0;
    const auto count=std::min(size_,output.size());
    const auto first=std::min(count,samples_.size()-head_);
    const auto readable=std::span<const float>(samples_);
    std::ranges::copy(readable.subspan(head_,first),output.begin());
    std::ranges::copy(readable.first(count-first),output.begin()+static_cast<std::ptrdiff_t>(first));
    head_=(head_+count)%samples_.size();
    size_-=count;
    space_.notify_all();
    return count;
}

void ReceivePcmQueue::close(std::string error) {
    const std::lock_guard lock(mutex_);
    if(error_.empty())error_=std::move(error);
    closed_=true;
    ready_.notify_all();space_.notify_all();
}

ReceivePcmQueue::Status ReceivePcmQueue::status() const {
    const std::lock_guard lock(mutex_);
    return {size_,peak_,closed_,overflow_,error_};
}

} // namespace datapump::fast::detail
