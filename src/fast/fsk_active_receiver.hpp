#pragma once

#include "fsk_active_stream.hpp"

namespace datapump::fast::fsk::active {

ChannelBounds active_receiver_bounds(const Profile&,const ChannelAssumptions&);
bool uses_extended_binary_envelope(const Profile&,const ChannelAssumptions&) noexcept;

struct AcousticReceiveProgress {
    std::uint64_t input_ticks{},pilot_attempts{},positive_pilots{},erased_data_groups{};
    std::uint64_t terminal_ticks{};
    long double terminal_margin{};
    std::optional<detail::FskTimingInterval> first_public_timing,last_public_timing;
    std::uint64_t timing_publications{};
    long double timing_relative_lower_max{},timing_relative_upper_min{},timing_width_min{},timing_width_max{};
};

class AcousticReceiver {
public:
    AcousticReceiver(Profile,std::uint32_t sample_rate,bool native_pcm,ChannelAssumptions,IntervalSink,
        SymbolObserver,SymbolObserver,std::stop_token,WaveformSettings waveform={},SymbolObserver preamble_observer={},
        SymbolObserver fsk_scatter={});
    ~AcousticReceiver();
    AcousticReceiver(AcousticReceiver&&) noexcept;
    AcousticReceiver& operator=(AcousticReceiver&&) noexcept;

    std::size_t consume(std::span<const float>);
    void finish();
    const ModemProgress& progress() const noexcept;
    const AcousticReceiveProgress& observations() const noexcept;
    std::uint32_t input_sample_rate() const noexcept;
    std::optional<std::uint64_t> completion() const noexcept;
    std::size_t workspace_bytes() const noexcept;
    unsigned worker_budget() const noexcept;
    unsigned started_helpers() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
