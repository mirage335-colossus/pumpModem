#include "single_carrier_waveform.hpp"
#include "sync_keystream.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <vector>

using namespace datapump::fast;
using namespace datapump::fast::detail;

namespace {
void require(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
}
void reference_addressing() {
    constexpr std::uint64_t epoch=160771;
    for(unsigned width=2;width<=22;width+=2) {
        auto p=profile(Channel::wire);
        p.constellation=1u<<width;
        p.pilot_spacing_symbols=16;
        const SingleCarrierSchedule schedule(p);
        const WaveformContext wave(p,{},epoch),next_epoch(p,{},epoch+1);
        unsigned epoch_changes=0,frame_changes=0,pilot_changes=0,endpoint_changes=0,opening_changes=0;
        const auto first_pilot=schedule.marker_symbols(0)+schedule.pilot_stride;
        const auto second_pilot=first_pilot+schedule.pilot_count+schedule.pilot_stride;
        const auto axis_bits=width/2;
        const auto side=1u<<axis_bits;
        const auto scale=std::sqrt(2.*(p.constellation-1)/3.);
        for(std::size_t k=0;k<sync_symbols;++k) {
            const auto opening=schedule.training_symbol(k,wave);
            const auto frame=schedule.position(0,k,&wave).known_value;
            const auto shifted_frame=schedule.position(0,k,&next_epoch).known_value;
            const auto later_frame=schedule.position(p.marker_spacing_intervals,k,&wave).known_value;
            const auto endpoint=square_qam_point(p.constellation,wave.label(WaveformDomain::terminal,0,k,width));
            require(frame==square_qam_point(p.constellation,wave.label(WaveformDomain::frame,0,k,width)),
                    "frame word disagrees with its physical keystream address");
            for(const auto point:{opening,frame,shifted_frame,later_frame,endpoint}) {
                const auto i=(point.real()*scale+side-1)/2;
                const auto q=(point.imag()*scale+side-1)/2;
                require(i>=-1e-9&&q>=-1e-9&&i<=side-1.+1e-9&&q<=side-1.+1e-9&&
                        std::abs(i-std::round(i))<1e-9&&std::abs(q-std::round(q))<1e-9,
                        "reference symbol is outside the full selected QAM grid");
            }
            epoch_changes+=frame!=shifted_frame;
            frame_changes+=frame!=later_frame;
            endpoint_changes+=frame!=endpoint;
            opening_changes+=opening!=schedule.training_symbol(k+sync_symbols,wave);
            if(k<schedule.pilot_count) {
                const auto first=schedule.position(0,first_pilot+k,&wave);
                const auto second=schedule.position(0,second_pilot+k,&wave);
                require(first.kind==SingleCarrierSchedule::Kind::pilot&&second.kind==first.kind,
                        "pilot position fell outside the fixed schedule");
                pilot_changes+=first.known_value!=second.known_value;
            }
        }
        require(epoch_changes&&frame_changes&&pilot_changes&&endpoint_changes&&opening_changes,
                "an epoch, opening, marker, timing or terminal word was reused");
    }
}

void emitted_ciphertext() {
    auto p=profile(Channel::acoustic_short);
    p.acoustic_ofdm=false;
    p.ofdm_training_blocks=16;
    p.ldpc_frame_bits=64800;
    p.constellation=64;
    p.symbol_rate=1000.;
    p.carrier_hz=4000.;
    p.rolloff=.35;
    constexpr std::uint64_t epoch=8283;
    constexpr WireNonce nonce{0x83,0xcc,0x64};
    const WaveformSettings waveform{std::nullopt,epoch,{},nonce};
    const SingleCarrierSchedule schedule(p);
    const auto context=WaveformContext(p,waveform,epoch).with_nonce(nonce);
    unsigned intervals=0;
    std::vector<std::complex<float>> transmitted;
    Transmitter tx(p,[&](std::span<std::uint8_t> bits) {
        if(intervals++==2)return false;
        // All-zero logical labels expose any accidental raw or copied labels.
        std::ranges::fill(bits,0);return true;
    },[&](auto point){transmitted.push_back(point);},waveform);
    std::array<std::complex<float>,4096> block{};
    std::vector<std::complex<float>> pcm;
    while(const auto n=tx.read_analytic(block))pcm.insert(pcm.end(),block.begin(),block.begin()+n);
    require(transmitted.size()==2*schedule.data_symbols,"DATA observer lost a fixed symbol");
    for(std::size_t ordinal=0;ordinal<2;++ordinal)
        for(std::size_t label=0;label<schedule.data_symbols;++label) {
            const auto expected=square_qam_point(p.constellation,context.label(WaveformDomain::data,
                ordinal,label,schedule.bits_per_symbol));
            require(transmitted[ordinal*schedule.data_symbols+label]==std::complex<float>(expected),
                    "transmitter did not mask the entire physical label including padding");
        }
    require(pcm.size()==transmission_samples(p,2),"test waveform length differs from fixed geometry");
    const auto sps=p.sample_rate/p.symbol_rate;
    const auto radius=single_carrier_pulse_radius(p);
    const auto terminal_start=preamble_symbols(p)+schedule.total_interval_symbols(2);
    const auto tick=static_cast<std::size_t>(std::llround((terminal_start+radius+32)*sps));
    std::complex<double> reference{};
    for(std::size_t k=0;k<sync_symbols;++k) {
        const auto coordinate=double(tick)/sps-terminal_start-radius-k;
        if(std::abs(coordinate)>radius)continue;
        const auto label=context.label(WaveformDomain::terminal,2,k,schedule.bits_per_symbol);
        reference+=square_qam_point(p.constellation,label)*root_raised_cosine(coordinate,p.rolloff);
    }
    reference*=p.amplitude*std::polar(1.,2*std::numbers::pi*p.carrier_hz*tick/p.sample_rate);
    require(std::abs(std::complex<double>(pcm[tick])-reference)<2e-6,
            "terminal waveform disagrees with its independent keyed symbols");
}
}

int main() try {
    reference_addressing();
    emitted_ciphertext();
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
