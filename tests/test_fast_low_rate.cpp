#include "resource_test_margin.hpp"
#include "datapump/fast/modem.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <random>
#include <stdexcept>

using namespace datapump::fast;
namespace {
void require(bool condition,const char* message) {if(!condition)throw std::runtime_error(message);}
const WaveformSettings waveform{std::nullopt,61802,{},std::array<std::uint8_t,16>{0x61,0x80,0x02}};

// Stream one fixed interval and its terminal using irregular PCM chunks.
void sampled(Profile p, unsigned drain_divisor=2) {
    std::mt19937 random(61802);
    std::array<std::uint8_t,physical_interval_bits> sent;
    for(auto& bit:sent)bit=static_cast<std::uint8_t>(random()&1);
    std::size_t source_at=0;
    Transmitter tx(p,[&](std::span<std::uint8_t> out) {
        require(out.size()==physical_interval_bits,"low-rate transmitter changed interval geometry");
        if(source_at==sent.size())return false;
        std::copy_n(sent.begin()+static_cast<std::ptrdiff_t>(source_at),out.size(),out.begin());
        source_at+=out.size();return true;
    },{},waveform);
    std::size_t intervals=0,errors=0,erasures=0,observations=0;
    bool finite_observations=true;
    std::vector<float> received;
    Receiver rx(p,[&](std::span<const float> soft) {
        require(soft.size()==physical_interval_bits,"low-rate receiver changed interval geometry");
        require(received.size()+soft.size()<=sent.size(),"low-rate receiver inserted an interval");
        for(std::size_t i=0;i<soft.size();++i) {
            errors+=(soft[i]>0)!=sent[received.size()+i];erasures+=soft[i]==0;
        }
        received.insert(received.end(),soft.begin(),soft.end());++intervals;
    },{},[&](std::complex<float> value) {
        finite_observations&=std::isfinite(value.real())&&std::isfinite(value.imag());
        ++observations;
    },{},ReceiverInputModel::unknown,waveform);
    const auto tx_workspace=tx.workspace_bytes(),rx_workspace=rx.workspace_bytes();
    require(rx_workspace<9*1024*1024,"low-rate RX allocated device-rate long filters");
    std::array<float,4093> block{};
    rx.push(std::span<const float>(block).first(137));
    const auto started=std::chrono::steady_clock::now();
    while(!tx.finished()) {
        const auto count=tx.read(block);
        rx.push(std::span<const float>(block).first(count));
    }
    require(tx.samples_generated()==transmission_samples(p,sent.size()/physical_interval_bits),"low-rate waveform sample estimate differs");
    require(rx.progress().acquired,"low-rate preamble/marker acquisition failed");
    std::vector<float> drain(p.sample_rate/drain_divisor);
    rx.push(drain);
    require(rx.physical_completion_input_tick()&&*rx.physical_completion_input_tick()<=
        137+tx.samples_generated()+drain.size(),
        "Low-rate terminal receipt exceeds the observed input PCM");
    const auto completed_workspace=rx.workspace_bytes();
    rx.finish();
    const auto wall=std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count();
    std::cout<<"baud="<<p.symbol_rate<<" qam="<<p.constellation
        <<" intervals="<<intervals<<" errors="<<errors<<" erasures="<<erasures
        <<" complete="<<rx.progress().physical_complete<<" evm="<<rx.progress().evm
        <<" rx_workspace="<<rx.workspace_bytes()<<" waveform_seconds="<<double(tx.samples_generated())/p.sample_rate
        <<" wall_seconds="<<wall<<'\n';
    require(rx.progress().physical_complete,"low-rate terminal failed to complete");
    require(received.size()==sent.size()&&erasures==0,"low-rate physical interval was lost or erased");
    require(errors==0,"clean low-rate sampled interval changed bits");
    require(observations>2*preamble_symbols(p),"low-rate input observer stopped following physical symbols");
    require(finite_observations,"nonfinite low-rate display I/Q");
    require(completed_workspace>=rx_workspace&&rx.workspace_bytes()==completed_workspace&&
        tx.workspace_bytes()==tx_workspace,"low-rate workspace accounting changed at EOF");
}

void minimum_baud_bounds() {
    auto p=capacity_profile(Channel::ssb);
    p.ldpc_frame_bits=64800;
    p.symbol_rate=64;p.sample_rate=192000;p.rolloff=.02;p.constellation=4;
    p.pilot_spacing_symbols=1024;validate(p);
    Transmitter tx(p,[](std::span<std::uint8_t>){return false;},{},waveform);
    Receiver rx(p,[](std::span<const float>){throw std::runtime_error("quiet input emitted an interval");});
    // Extremely sparse pilots must not turn the matched-filter history
    // into a device-rate buffer.
    require(datapump::testing::benchmark_below(rx.workspace_bytes(),std::size_t{9*1024*1024},"test_fast_low_rate.rx_workspace_bytes","workspace_bytes"),"64-baud sparse-pilot receiver memory is not bounded");
    auto extended=p;
    extended.extended_training=true;
    Receiver extended_rx(extended,[](std::span<const float>){});
    require(extended_rx.workspace_bytes()==rx.workspace_bytes(),"Extra public training grew the coherent receive workspace");
    require(datapump::testing::benchmark_below(tx.workspace_bytes(),std::size_t{6*1024*1024},"test_fast_low_rate.tx_workspace_bytes","workspace_bytes"),"64-baud transmitter memory is not bounded");
    require(end_silence_samples(p)>static_cast<std::uint64_t>(p.sample_rate)*16,
        "64-baud playback reserve unexpectedly shrank");
    std::array<float,8191> block{};require(tx.read(block)==block.size(),"64-baud streaming TX failed");
    block.fill(0);rx.push(block);rx.finish();
    require(!rx.progress().physical_complete,"64-baud EOF fabricated absence");
    bool rejected=false;try {rx.push(block);}catch(const std::logic_error&){rejected=true;}
    require(rejected,"low-rate receiver accepted PCM after EOF");
}
}
int main() {try {
    minimum_baud_bounds();
    Profile p;
    // Both the historical 100-baud boundary and manually selected 500
    // baud must remain practical to stream with sparse pilots.
    p=capacity_profile(Channel::wire);p.constellation=4;p.rolloff=.5;
    p.symbol_rate=100;p.pilot_spacing_symbols=256;p.marker_spacing_intervals=16;
    require(end_silence_samples(p)>p.sample_rate*8,"100-baud sparse-pilot playback reserve unexpectedly shrank");
    sampled(p);
    p.symbol_rate=500;sampled(p);
    // The narrow-baseband interpolation must also retain the precision of
    // the dense cable constellation when it is manually slowed down.
    // A short terminal must be verified before the receiver would have
    // enough samples for the scheduled 256-symbol DATA frame marker.
    p=capacity_profile(Channel::wire);p.symbol_rate=500;
    p.frame_marker=FrameMarker::unique;p.marker_spacing_intervals=1;
    sampled(p,10);
    std::cout<<"Fast low-rate sampled tests passed\n";
}catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}}
