#pragma once

#include "single_carrier_waveform.hpp"
#include "datapump/execution.hpp"
#include "datapump/fast/profile.hpp"
#include "datapump/types.hpp"
#include <algorithm>
#include <array>
#include <exception>
#include <functional>
#include <mutex>
#include <optional>
#include <span>
#include <stop_token>
#include <utility>

namespace datapump::fast::detail {

inline bool needs_playback_buffer(const Profile& profile) noexcept {
    // Keep full coding-row refills off the audio callback, including
    // dense cable's interleaved LDPC and outer repair rows.
    return profile.channel==Channel::acoustic||profile.channel==Channel::ssb||
        uses_dense_cable_qam(profile);
}

// A producer owns modulation, encoding and generation telemetry. The audio
// callback consumes their fixed PCM blocks and accounts for posted samples.
template<class Produced> class PlaybackBuffer {
public:
    struct Read {
        std::size_t samples=0;
        std::optional<Produced> delivered;
    };

    explicit PlaybackBuffer(std::stop_token stop,std::function<Produced(std::span<float>)> produce)
        :stop_(stop),produce_(std::move(produce)) {}

    Read read(std::span<float> output) {
        if(stop_.stop_requested()||output.empty())return {};
        const auto first=!producer_.joinable();
        if(first)producer_=execution::Task([this](std::stop_token stop){produce(stop);});
        std::unique_lock lock(mutex_);
        // The first request precedes device submission. Keep epoch selection
        // there and prime 19,200 samples (400 ms at the preset rate of 48 kHz)
        // to absorb coding-cycle refill bursts.
        if(first)ready_.wait(lock,stop_,[&]{return queued_==blocks_.size()||ended_;});
        if(stop_.stop_requested())return {};
        if(failure_)std::rethrow_exception(failure_);
        if(!queued_) {
            if(ended_)return {0,std::exchange(end_metadata_,std::nullopt)};
            throw Error("Fast playback buffer exhausted before the waveform ended");
        }
        auto& block=blocks_[head_];
        Read read;
        read.samples=std::min(output.size(),block.produced.samples-offset_);
        std::ranges::copy(std::span(block.pcm).subspan(offset_,read.samples),output.begin());
        offset_+=read.samples;
        if(offset_==block.produced.samples) {
            read.delivered.emplace(std::move(block.produced));
            offset_=0;
            head_=(head_+1)%blocks_.size();
            --queued_;
            space_.notify_one();
        }
        return read;
    }

private:
    struct Block {
        std::array<float,2400> pcm;
        Produced produced;
    };

    void produce(std::stop_token worker_stop) {
        try {
            while(!worker_stop.stop_requested()&&!stop_.stop_requested()) {
                std::unique_lock lock(mutex_);
                if(!space_.wait(lock,worker_stop,[&]{return queued_<blocks_.size();}))return;
                auto& block=blocks_[(head_+queued_)%blocks_.size()];
                lock.unlock();
                // This slot is invisible to the consumer until published.
                auto produced=produce_(block.pcm);
                if(worker_stop.stop_requested()||stop_.stop_requested())return;
                if(produced.samples>block.pcm.size())throw Error("Fast playback source exceeded its PCM block");
                lock.lock();
                if(!produced.samples) {
                    end_metadata_.emplace(std::move(produced));
                    ended_=true;
                    ready_.notify_one();
                    return;
                }
                block.produced=std::move(produced);
                ++queued_;
                ready_.notify_one();
            }
        } catch(...) {
            const std::lock_guard lock(mutex_);
            failure_=std::current_exception();
            ended_=true;
            ready_.notify_one();
        }
    }

    std::stop_token stop_;
    std::function<Produced(std::span<float>)> produce_;
    std::array<Block,8> blocks_;
    execution::Mutex mutex_;
    execution::StopCondition ready_,space_;
    std::size_t head_=0,queued_=0,offset_=0;
    bool ended_=false;
    std::optional<Produced> end_metadata_;
    std::exception_ptr failure_;
    // Stop and join before destroying the buffers or any synchronization state.
    execution::Task producer_;
};

} // namespace datapump::fast::detail
