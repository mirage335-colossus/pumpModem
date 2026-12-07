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
#include <vector>

namespace datapump::fast::detail {

inline bool needs_playback_buffer(const Profile& profile) noexcept {
    // Keep full coding-row refills off the audio callback, including
    // dense cable's interleaved LDPC and outer repair rows.
    return profile.channel==Channel::acoustic||profile.channel==Channel::ssb||
        uses_dense_cable_qam(profile);
}

inline constexpr std::size_t default_playback_buffer_blocks=8;
inline constexpr std::size_t dense_cable_playback_buffer_blocks=128;
inline std::size_t playback_buffer_block_count(const Profile& profile) noexcept {
    // Dense cable row generation can be delayed by shared CPU contention.
    // Allow up to 307,200 PCM samples, or 6.4 seconds at 48 kHz.
    return uses_dense_cable_qam(profile)?dense_cable_playback_buffer_blocks:default_playback_buffer_blocks;
}

// A producer owns modulation, encoding and generation telemetry. The audio
// callback consumes their fixed PCM blocks and accounts for posted samples.
template<class Produced> class PlaybackBuffer {
public:
    struct Read {
        std::size_t samples=0;
        std::optional<Produced> delivered;
    };

    explicit PlaybackBuffer(std::stop_token stop,std::function<Produced(std::span<float>)> produce,
                            std::size_t block_count=default_playback_buffer_blocks)
        :stop_(stop),produce_(std::move(produce)),blocks_(checked_block_count(block_count)) {}

    std::size_t workspace_bytes() const noexcept {
        return sizeof(*this)+blocks_.capacity()*sizeof(Block);
    }

    Read read(std::span<float> output) {
        if(stop_.stop_requested()||output.empty())return {};
        const auto first=!producer_.joinable();
        if(first)producer_=execution::Task([this](std::stop_token stop){produce(stop);});
        std::unique_lock lock(mutex_);
        // Keep initial priming short because the first PCM read chooses
        // the waveform epoch. A larger queue fills during transmission.
        if(first)ready_.wait(lock,stop_,[&]{
            return queued_>=std::min(default_playback_buffer_blocks,blocks_.size())||ended_;
        });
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
    static std::size_t checked_block_count(std::size_t count) {
        if(!count||count>dense_cable_playback_buffer_blocks)throw Error("Invalid Fast playback reserve");
        return count;
    }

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
    std::vector<Block> blocks_;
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
