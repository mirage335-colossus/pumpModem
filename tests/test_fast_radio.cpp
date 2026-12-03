#include "fast_test_key.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/ldpc.hpp"
#include "datapump/fast/modem.hpp"
#include "fast/single_carrier_waveform.hpp"
#include "fast/sync_keystream.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <numbers>
#include <random>
#include <stdexcept>

using namespace datapump;
using namespace datapump::fast;
namespace {
void require(bool ok,const char* message) {if(!ok)throw std::runtime_error(message);}
Bytes source_bytes() {
    Bytes bytes(751);std::mt19937 rng(710021);
    for(auto& value:bytes)value=static_cast<std::uint8_t>(rng());
    bytes.front()=0;bytes.back()=0;return bytes;
}
void defaults_and_codec() {
    for(const auto channel:{Channel::ssb,Channel::fm}) {
        const auto p=profile(channel);validate(p);
        const bool ssb=channel==Channel::ssb;
        require(p.capacity_mode&&!p.acoustic_ofdm&&!p.robust,"radio must use single-carrier capacity codec");
        require(p.constellation==(ssb?4U:64U) && p.code_rate==(ssb?CodeRate::half:CodeRate::three_quarters) &&
                p.interleave_depth==(ssb?1U:4U) && p.ldpc_frame_bits==(ssb?16200U:64800U),
            "radio constellation/LDPC defaults changed");
        require(std::abs(occupied_lower_hz(p)-300)<1e-9&&std::abs(occupied_upper_hz(p)-2700)<1e-9,
            "radio must occupy its audio passband rather than the FM IF bandwidth");
        require(p.marker_spacing_intervals==(ssb?1U:4U)&&p.pilot_spacing_symbols==(ssb?16U:64U),"radio tracking cadence changed");
        const fast::detail::SingleCarrierSchedule schedule(p);
        const fast::detail::WaveformContext context(p,{},7100);
        const auto marker=sync_symbols;
        require(schedule.training_count==2048 && schedule.marker_symbols(0)==marker &&
                schedule.marker_symbols(1)==(ssb?marker:0) && schedule.marker_symbols(4)==marker,
                "radio preamble or marker geometry changed");
        require(schedule.pilot_count==capacity_pilot_symbols,"radio profile lost its common capacity pilot word");
        for(std::size_t j=0;j<schedule.pilot_count;++j) {
            const auto position=marker+schedule.pilot_stride+j;
            const auto pilot=schedule.position(0,position,&context);
            const auto label=context.label(fast::detail::WaveformDomain::timing,0,position,schedule.bits_per_symbol);
            require(pilot.kind==fast::detail::SingleCarrierSchedule::Kind::pilot &&
                    pilot.known_value==fast::detail::square_qam_point(p.constellation,label),
                    "radio pilot sequence differs from its wire definition");
        }
        const auto id=profile_id(p);
        const std::string_view domain(reinterpret_cast<const char*>(id.data()),16);
        auto unique=p;unique.frame_marker=FrameMarker::unique;
        require(domain==(ssb?"datapump/fast/v7":"datapump/fast/v8") && profile_id(unique)!=id &&
                fast::detail::SingleCarrierSchedule(unique).marker_symbols(0)==ssb_capacity_marker_symbols,
                "radio wire identity omitted its selected marker geometry");
        const auto parity=2*capacity_parity_symbols(p);
        const auto data=capacity_information_bytes(p)-parity;
        require(double(parity)/data>=.003&&double(parity)/data<(ssb?.0045:.0033),
                "radio RS parity exceeds compact budget");
        auto qpsk=capacity_profile(channel);qpsk.constellation=4;
        const auto packing_ratio=static_cast<double>(fast::detail::SingleCarrierSchedule(qpsk).total_interval_symbols(p.marker_spacing_intervals)) /
            fast::detail::SingleCarrierSchedule(p).total_interval_symbols(p.marker_spacing_intervals);
        for(const bool encrypted:{false,true}) {
            const auto next=estimate_transmission(p,encrypted,50000000);
            const auto lower_order=estimate_transmission(qpsk,encrypted,50000000);
            if(ssb) {
                // Independently derive the source area from the LDPC and RS
                // widths. Private areas reserve one 16-byte IV and one
                // 16-byte ciphertext check, then round the CBC body down to
                // a whole block. The steady estimate uses ten intervals per
                // cycle with the fixed dense pilots and framed marker.
                const auto systematic_bytes=(capacity_information_bytes(p)&~std::size_t{1})-
                    2*capacity_parity_symbols(p);
                const auto area_bytes=encrypted?
                    ((systematic_bytes-16-16)/16)*16:systematic_bytes-32;
                const auto source_slots=area_bytes-1;
                const auto expected=8.*static_cast<double>(source_slots)*p.symbol_rate/(10.*(1024+1024+64));
                require(std::abs(next.source_bps-expected)<2.,"Short dense-pilot SSB bulk estimate changed");
            }
            else require(next.source_bps>lower_order.source_bps*packing_ratio*.95,
                         "FM 64-QAM throughput fell below its marker/pilot-adjusted packing estimate");
            std::cout<<channel_name(channel)<<" encrypted="<<encrypted<<" qpsk_bps="<<lower_order.source_bps
                <<" selected_bps="<<next.source_bps<<" packing_ratio="<<packing_ratio<<'\n';
            std::optional<Crypto> crypto;
            if(encrypted)crypto.emplace(fast_test::key(Bytes(32,0x71)));
            const auto source=source_bytes();StreamEncoder tx(p,crypto,byte_source(source));
            StreamDecoder rx(p,crypto);std::array<std::uint8_t,physical_interval_bits> bits{};
            std::array<float,physical_interval_bits> soft{};
            while(tx.next_interval(bits)) {
                std::transform(bits.begin(),bits.end(),soft.begin(),[](auto bit){return bit?24.F:-24.F;});
                rx.push_interval(soft);
            }
            require(!rx.result()&&!rx.snapshot().complete,"radio source exposed before physical end");
            require(rx.snapshot().ldpc_frames==2*p.interleave_depth,"default radio cycles did not use all LDPC frames");
            rx.finish(true);
            require(rx.result()&&rx.snapshot().complete&&std::equal(source.begin(),source.end(),rx.result()->bytes().begin(),rx.result()->bytes().end()),
                "default radio codec changed exact bytes");
        }
    }
    require(profile_id(profile(Channel::ssb))!=profile_id(profile(Channel::fm)),"radio channel domains must remain distinct");
}
void rejects_radio_spread() {
    const auto p=profile(Channel::ssb);
    ChannelAssumptions assumptions;
    assumptions.delay_ms=1000.*24/p.sample_rate;
    bool rejected=false;
    try { validate_waveform_assumptions(p,assumptions); }
    catch(const Error& error) {
        rejected=std::string_view(error.what()).find("diffuse channel")!=std::string_view::npos;
    }
    require(rejected,"Radio QAM accepted a delayed-path test before waveform generation");
}
void sampled_radio(Channel channel,double snr_db,double common_offset_hz=0) {
    auto p=profile(channel);
    if(channel==Channel::ssb)p.ldpc_frame_bits=64800;
    // One frame instead of four keeps this sampled regression bounded; the
    // default four-frame interleaver and complete source path are tested above.
    p.interleave_depth=1;
    const auto source=source_bytes();const auto crypto=fast_test::key(Bytes(32,0x36));
    auto encoder=fast::testing::deterministic_encoder(p,crypto,byte_source(source),7100);
    WaveformSettings waveform{crypto,7100};
    // Reproduce the on-air constellation independently of the channel noise.
    std::mt19937 nonce_random(0);
    std::array<std::uint8_t,16> nonce{};
    for(auto& byte:nonce)byte=static_cast<std::uint8_t>(nonce_random());
    waveform.nonce=nonce;
    Transmitter tx(p,[&](std::span<std::uint8_t> bits){return encoder.next_interval(bits);},{},waveform);
    std::vector<float> pcm;
    std::array<float,1024> block{};
    std::array<std::complex<float>,1024> analytic{};
    const auto shift=2*std::numbers::pi*common_offset_hz/p.sample_rate;
    while(const auto count=tx.read_analytic(analytic))for(std::size_t k=0;k<count;++k) {
        const auto received=std::complex<double>(analytic[k])*std::polar(1.,shift*pcm.size());
        pcm.push_back(static_cast<float>(received.real()));
    }
    require(tx.samples_generated()==transmission_samples(p,encoder.intervals_emitted()),"radio sample estimate differs from waveform");
    double power=0;for(const auto sample:pcm) {require(std::abs(sample)<1,"radio PCM clipped");power+=sample*sample;}
    power/=pcm.size();
    // Real white PCM noise has the fraction 2B/Fs of its total power in a
    // positive-frequency passband of width B. This test specifies input SNR
    // over 300..2700 Hz, not over the entire PCM Nyquist band or per symbol.
    const auto sigma=std::sqrt(power*p.sample_rate/(2*occupied_bandwidth_hz(p)*std::pow(10.,snr_db/10)));
    std::mt19937 rng(710097);std::normal_distribution<float> noise(0,static_cast<float>(sigma));
    for(auto& sample:pcm)sample+=noise(rng);
    pcm.insert(pcm.begin(),137,0);
    StreamDecoder decoder(p,crypto);Receiver rx(p,[&](std::span<const float> soft){decoder.push_interval(soft);},
        {},{},{},ReceiverInputModel::unknown,waveform);
    for(std::size_t at=0;at<pcm.size();at+=block.size())
        rx.push(std::span<const float>(pcm).subspan(at,std::min(block.size(),pcm.size()-at)));
    require(!decoder.result(),"radio DATA exposed a source before the physical completion result");
    block.fill(0);
    for(std::size_t left=p.sample_rate;left&&!rx.progress().physical_complete;) {
        const auto count=std::min(left,block.size());
        rx.push(std::span<const float>(block).first(count));
        left-=count;
    }
    const auto terminal=rx.physical_completion_input_tick();
    require(terminal&&*terminal<=pcm.size()+p.sample_rate,"radio terminal did not complete within receive filter lookahead");
    rx.finish();decoder.finish(rx.progress().physical_complete);
    const auto state=decoder.snapshot();
    std::cout<<channel_name(channel)<<" input_snr_db="<<snr_db<<" common_offset_hz="<<common_offset_hz<<" complete="<<state.complete
        <<" intervals="<<state.intervals<<" ldpc_failed="<<state.ldpc_failed_frames
        <<" evm="<<rx.progress().evm<<" status="<<state.status<<'\n';
    require(state.complete&&state.authenticated&&decoder.result(),"radio capacity waveform failed with in-band AWGN");
    require(std::equal(source.begin(),source.end(),decoder.result()->bytes().begin(),decoder.result()->bytes().end()),
        "radio sampled source differs from transmitted bytes");
}
}
int main() {try {
    defaults_and_codec();
    rejects_radio_spread();
    sampled_radio(Channel::ssb,20,.3);
    sampled_radio(Channel::fm,20);
    std::cout<<"Fast radio capacity tests passed\n";
}catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}}
