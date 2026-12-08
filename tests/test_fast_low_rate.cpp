#include "resource_test_margin.hpp"
#include "../src/fast/cable_loopback.hpp"
#include "../src/fast/single_carrier_waveform.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/preset.hpp"
#include "datapump/fast/simulation.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string_view>
#include <utility>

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

void bulk_compact_marker_gap() {
    constexpr std::size_t intervals=3;
    const ChannelAssumptions assumptions;
    const auto tested=resolve_snr_preset(Channel::acoustic,25.,assumptions);
    const auto p=resolve_generous_snr_preset(tested,-10.,40,assumptions).profile;
    require(p.channel==Channel::acoustic&&uses_short_acoustic_waveform(p)&&!p.acoustic_ofdm&&
        p.modulation==ModulationFamily::qam&&p.symbol_rate==31.25,
        "Bulk Generous -10 dB did not select its compact 4-QAM receiver");

    std::array<std::array<std::uint8_t,physical_interval_bits>,intervals> sent;
    std::mt19937 random(61802);
    for(auto& interval:sent)for(auto& bit:interval)bit=static_cast<std::uint8_t>(random()&1);
    std::size_t written=0;
    Transmitter tx(p,[&](std::span<std::uint8_t> out) {
        if(written==sent.size())return false;
        std::ranges::copy(sent[written++],out.begin());
        return true;
    },{},waveform);

    std::array<std::size_t,intervals> erased{};
    std::size_t received=0;
    Receiver rx(p,[&](std::span<const float> soft) {
        require(received<sent.size()&&soft.size()==physical_interval_bits,
            "Bulk compact recovery invented an interval or changed its geometry");
        for(std::size_t bit=0;bit<soft.size();++bit) {
            if(soft[bit]==0.F)++erased[received];
            else require((soft[bit]>0.F)==bool(sent[received][bit]),
                "Bulk compact recovery changed a usable DATA bit");
        }
        ++received;
    },{},{},{},ReceiverInputModel::unknown,WaveformSettings{std::nullopt,61802});

    const auto samples_per_symbol=static_cast<std::size_t>(p.sample_rate/p.symbol_rate);
    const auto gap_first=(preamble_symbols(p)+total_interval_symbols(p,1)+pulse_tail_symbols(p)/2)*
        samples_per_symbol+p.sample_rate/8;
    const auto gap_past=gap_first+3*p.sample_rate;
    std::array<float,4093> block{};
    constexpr std::size_t preroll=137;
    rx.push(std::span(block).first(preroll));
    std::size_t at=0;
    while(!tx.finished()) {
        const auto count=tx.read(block);
        const auto first=std::max(at,gap_first),past=std::min(at+count,gap_past);
        if(first<past)std::ranges::fill(std::span(block).subspan(first-at,past-first),0.F);
        rx.push(std::span(block).first(count));
        at+=count;
        if(at<=gap_past)require(!rx.progress().physical_complete,
            "The three-second compact marker gap completed reception");
    }
    require(at==transmission_samples(p,intervals)&&at>gap_past,
        "Bulk compact fixture lost the complete public transmit calendar");
    rx.push(std::vector<float>(p.sample_rate));
    rx.finish();
    const auto terminal=rx.physical_completion_input_tick();
    require(rx.progress().acquired&&terminal&&*terminal>=preroll+at-p.sample_rate&&
        received==intervals&&erased[0]==0&&erased[2]==0,
        "Bulk compact receiver lost the pre-gap or post-gap calendar or the terminal");
    require(erased[1]>0&&erased[1]<physical_interval_bits/4,
        "Bulk compact receiver failed to recover DATA in the interval with the missed marker");
    std::cout<<"bulk compact gap_samples="<<gap_past-gap_first<<" erased_bits="<<erased[1]
        <<" received_intervals="<<received<<" terminal="<<*terminal<<'\n';
}

enum class OpeningEvidence { matching, foreign_preamble, foreign_nonce };

void compact_opening_word_loss(Channel channel,OpeningEvidence evidence,bool fade_recent_preamble=false) {
    ChannelAssumptions assumptions;
    assumptions.doppler_hz=1.;
    assumptions.delay_ms=2.;
    const auto tested=resolve_snr_preset(Channel::acoustic,25.,assumptions);
    auto p=resolve_generous_snr_preset(tested,10.,20,assumptions).profile;
    if(channel==Channel::acoustic_short) {
        p.channel=channel;
        p.short_acoustic_waveform=false;
        p.interleave_depth=1;
    }
    require(p.channel==channel&&uses_short_acoustic_waveform(p)&&!p.acoustic_ofdm&&
        p.modulation==ModulationFamily::qam&&p.constellation==4&&p.symbol_rate==125.&&p.pilot_spacing_symbols==16,
        "Acoustic opening fixture needs the tracked 125-baud receiver");

    std::array<std::uint8_t,physical_interval_bits> sent;
    std::mt19937 random(27413);
    for(auto& bit:sent)bit=static_cast<std::uint8_t>(random()&1);
    bool sent_data=false;
    Transmitter tx(p,[&](std::span<std::uint8_t> out) {
        if(std::exchange(sent_data,true))return false;
        std::ranges::copy(sent,out.begin());
        return true;
    },{},waveform);
    std::size_t delivered=0;
    Receiver rx(p,[&](std::span<const float> soft) {
        ++delivered;
        require(soft.size()==sent.size(),"Opening recovery changed the fixed interval width");
        for(std::size_t k=0;k<soft.size();++k)
            require(soft[k]!=0.F&&(soft[k]>0.F)==bool(sent[k]),"Opening recovery changed a DATA symbol");
    },{},{},{},ReceiverInputModel::unknown,WaveformSettings{std::nullopt,61802});

    const auto marker=static_cast<std::size_t>(
        std::ceil(minimum_preamble_seconds(p)*p.symbol_rate/sync_symbols))*sync_symbols;
    const auto samples_per_symbol=static_cast<std::size_t>(p.sample_rate/p.symbol_rate);
    const auto centered=(marker+pulse_tail_symbols(p)/2)*samples_per_symbol-samples_per_symbol/2;
    // One fitting word and one held word remain. The independent preamble
    // enables the tentative opening, then the addressed nonce must verify.
    const auto erase_first=centered+capacity_pilot_symbols*samples_per_symbol;
    const auto erase_past=centered+3*capacity_pilot_symbols*samples_per_symbol;
    const auto preamble_first=centered-12*capacity_pilot_symbols*samples_per_symbol;
    const auto recent_preamble_first=centered-6*capacity_pilot_symbols*samples_per_symbol;
    const auto nonce_first=centered+sync_symbols*samples_per_symbol;
    const auto nonce_past=centered+(preamble_symbols(p)-marker)*samples_per_symbol;
    const auto foreign_range=evidence==OpeningEvidence::foreign_preamble?
        std::pair{preamble_first,centered}:std::pair{nonce_first,nonce_past};
    auto foreign_waveform=waveform;
    foreign_waveform.epoch=61803;
    Transmitter foreign(p,[](std::span<std::uint8_t>){return false;},{},foreign_waveform);
    std::array<float,4093> foreign_pcm{};
    std::array<float,4093> block{};
    rx.push(std::span(block).first(137));
    std::size_t at=0;
    while(!tx.finished()) {
        const auto count=tx.read(block);
        if(evidence!=OpeningEvidence::matching&&at<foreign_range.second) {
            const auto available=foreign.read(foreign_pcm);
            const auto first=std::max(at,foreign_range.first),past=std::min(at+count,foreign_range.second);
            if(first<past) {
                require(past-at<=available,"Foreign opening fixture ran out of PCM");
                std::ranges::copy(std::span(foreign_pcm).subspan(first-at,past-first),block.begin()+(first-at));
            }
        }
        const auto first=std::max(at,erase_first),past=std::min(at+count,erase_past);
        if(first<past)std::ranges::fill(std::span(block).subspan(first-at,past-first),0.F);
        if(fade_recent_preamble) {
            const auto fade_first=std::max(at,recent_preamble_first),fade_past=std::min(at+count,centered);
            if(fade_first<fade_past)std::ranges::fill(std::span(block).subspan(fade_first-at,fade_past-fade_first),0.F);
        }
        rx.push(std::span(block).first(count));
        at+=count;
    }
    rx.push(std::vector<float>(p.sample_rate));
    if(evidence==OpeningEvidence::matching) {
        require(delivered==1&&rx.physical_completion_input_tick(),
            "The receiver failed to verify the nonce and terminal after losing two opening words");
    } else {
        require(!delivered&&!rx.progress().acquired&&!rx.physical_completion_input_tick(),
            "The acoustic receiver accepted foreign preamble or nonce evidence");
    }
}

void check_compact_opening_word_loss() {
    for(const auto channel:{Channel::acoustic,Channel::acoustic_short}) {
        compact_opening_word_loss(channel,OpeningEvidence::matching);
        compact_opening_word_loss(channel,OpeningEvidence::matching,true);
        compact_opening_word_loss(channel,OpeningEvidence::foreign_preamble);
        compact_opening_word_loss(channel,OpeningEvidence::foreign_nonce);
    }
}

void cable_compact_sensitivity(double declared_snr,double baud,std::uint64_t seed,bool foreign_nonce=false,
                               bool marker_gap=false) {
    SimulationSettings model;
    model.baseband_ppm=100.;
    model.baseband_phase_rad_sqrt_s=.5*std::numbers::pi/180.;
    model.seed=seed;
    const auto assumptions=channel_assumptions(model);
    const auto tested=resolve_snr_preset(Channel::wire,default_expected_snr(Channel::wire),assumptions);
    const auto generous=resolve_generous_snr_preset(tested,declared_snr,1,assumptions);
    const auto& p=generous.profile;
    require(uses_compact_cabled_qam(p)&&p.symbol_rate==baud&&generous.generous&&
        generous.generous->bandwidth_loss_percent==1,
        "Low-SNR cable Expected did not select its compact geometry and loss budget");
    // Single-carrier applies the common loss allowance as a power penalty.
    // This is a stationary AWGN check at the calculated C/N0.
    model.noise_dbm_hz=30.+10.*std::log10(model.transmit_watts)-model.path_loss_db-
        generous.expected_snr_db-10.*std::log10(generous.reference_bandwidth_hz);
    std::array<std::uint8_t,64> serpent{},aes{};
    serpent.fill(0x4e);
    aes.fill(0x9c);
    const std::optional key{datapump::Crypto::from_independent_roots(serpent,aes)};
    const datapump::Bytes source{0x66,0x6f,0x78};
    auto fixture=waveform;
    fixture.key=key;
    auto encoder=testing::deterministic_encoder(p,key,byte_source(source),seed,SourceEncoding::raw);
    Transmitter tx(p,[&](std::span<std::uint8_t> bits){return encoder.next_interval(bits);},{},fixture);
    std::optional<Transmitter> foreign;
    std::vector<std::complex<float>> foreign_samples;
    std::uint64_t source_at=0,nonce_first=0,nonce_past=0;
    if(foreign_nonce) {
        require(baud==31.25||detail::uses_slowest_compact_qam(p),
            "The foreign nonce fixture requires a fixed compact opening");
        auto other=fixture;
        other.epoch=*fixture.epoch+1;
        foreign.emplace(p,[](std::span<std::uint8_t>){return false;},SymbolObserver{},other);
        const auto samples_per_symbol=static_cast<std::uint64_t>(p.sample_rate/baud);
        const auto filter_center=pulse_tail_symbols(p)/2;
        const auto training=detail::uses_slowest_compact_qam(p)?detail::slowest_compact_qam_training_symbols:1024;
        nonce_first=(training+sync_symbols+filter_center)*samples_per_symbol;
        nonce_past=(preamble_symbols(p)+filter_center)*samples_per_symbol;
    }
    StreamDecoder decoder(p,key);
    Receiver rx(p,[&](std::span<const float> soft,bool feedback){return decoder.push_interval(soft,feedback);},
        {},{},{},assumptions,{},ReceiverInputModel::unknown,fixture);
    const auto intervals=estimate_transmission(p,true,source.size()).intervals;
    // Cover the held part of the marker after the first physical interval.
    // The adjacent pilots after the gap must restore the existing DATA fit.
    const auto held_symbol=preamble_symbols(p)+total_interval_symbols(p,1)+pulse_tail_symbols(p)/2+
        sync_symbols-capacity_pilot_symbols;
    const auto first_missing=marker_gap?
        static_cast<std::uint64_t>(std::llround(held_symbol*p.sample_rate/p.symbol_rate))-2ULL*p.sample_rate:0;
    const auto past_missing=marker_gap?first_missing+3ULL*p.sample_rate:0;
    std::uint64_t muted=0;
    SimulationChannel channel(p,model,[&](std::span<std::complex<float>> samples){
        const auto count=tx.read_analytic(samples);
        const auto first_mute=std::max<std::uint64_t>(first_missing,source_at);
        const auto past_mute=std::min<std::uint64_t>(past_missing,source_at+count);
        if(first_mute<past_mute) {
            auto gap=samples.subspan(first_mute-source_at,past_mute-first_mute);
            std::ranges::fill(gap,std::complex<float>{});
            muted+=gap.size();
        }
        if(foreign&&source_at<nonce_past) {
            foreign_samples.resize(count);
            const auto available=foreign->read_analytic(foreign_samples);
            const auto first=std::max(source_at,nonce_first);
            const auto past=std::min(source_at+count,nonce_past);
            if(first<past) {
                require(past-source_at<=available,"The foreign nonce waveform ended before its fixed aperture");
                std::ranges::copy(std::span(foreign_samples).subspan(first-source_at,past-first),
                    samples.begin()+(first-source_at));
            }
        }
        source_at+=count;
        return count;
    },ChannelPurpose::receiver_simulation,simulation_source_data_end_sample(p,intervals));
    channel.reserve_quiet_observation(detail::cable_completion_grace_samples(p));
    std::array<float,4093> pcm{};
    while(!rx.progress().physical_complete) {
        const auto count=channel.read(pcm);
        if(!count)break;
        rx.push(std::span(pcm).first(count));
    }
    const auto terminal=rx.physical_completion_input_tick();
    const auto data_end=simulation_completion_guard_sample(p,channel.report());
    require(muted==past_missing-first_missing,"Compact cable fixture must apply the entire timed gap");
    if(foreign_nonce) {
        decoder.finish(false);
        require(!rx.progress().acquired&&!terminal&&rx.progress().intervals==0&&!decoder.result(),
            "Compact cable receiver admitted foreign nonce observations after the matching opening");
        return;
    }
    if(!rx.progress().acquired||!terminal||!data_end||*terminal<*data_end||rx.progress().intervals!=intervals) {
        std::cerr<<"Cable "<<declared_snr<<" dB: acquired="<<rx.progress().acquired
            <<" completion="<<terminal.value_or(0)<<" data_end="<<data_end.value_or(0)
            <<" intervals="<<rx.progress().intervals<<'/'<<intervals<<'\n';
        throw std::runtime_error("Low-SNR cable transmission did not preserve the timed DATA and terminal");
    }
    decoder.finish(true);
    const auto received=decoder.result();
    require(received&&received->authenticated()&&std::ranges::equal(received->bytes(),source),
        "Low-SNR cable transmission did not deliver exact authenticated bytes");
}

void cabled_qam_foreign_data(double expected_snr,double baud,Channel channel=Channel::wire) {
    SimulationSettings model;
    model.baseband_ppm=100.;
    model.baseband_phase_rad_sqrt_s=.5*std::numbers::pi/180.;
    model.seed=12467;
    const auto assumptions=channel_assumptions(model);
    const auto policy=channel==Channel::ssb?OfdmPolicy::disabled:OfdmPolicy::automatic;
    const auto tested=resolve_snr_preset(channel,default_expected_snr(channel),assumptions,policy);
    const auto selected=expected_snr==tested.expected_snr_db?tested:
        resolve_generous_snr_preset(tested,expected_snr,1,assumptions);
    const auto& p=selected.profile;
    require(detail::uses_cabled_qam_eye(p)&&p.symbol_rate==baud,
        "Unexpected cable sensitivity geometry");
    model.noise_dbm_hz=30.+10.*std::log10(model.transmit_watts)-model.path_loss_db-
        selected.expected_snr_db-10.*std::log10(selected.reference_bandwidth_hz);
    std::array<std::uint8_t,64> serpent{},aes{};
    serpent.fill(0x4e);
    aes.fill(0x9c);
    const std::optional key{datapump::Crypto::from_independent_roots(serpent,aes)};
    serpent.fill(0x85);
    aes.fill(0x6a);
    const std::optional other_key{datapump::Crypto::from_independent_roots(serpent,aes)};
    const datapump::Bytes text_first{0x66,0x6f,0x78},text_second{0x63,0x61,0x74};
    auto first=waveform,second=waveform;
    first.key=key;
    second.key=other_key;
    second.epoch=*first.epoch+1;
    second.nonce=std::array<std::uint8_t,16>{0xc,0xa,0x7};
    auto first_encoder=testing::deterministic_encoder(p,key,byte_source(text_first),12467,SourceEncoding::raw);
    auto second_encoder=testing::deterministic_encoder(p,other_key,byte_source(text_second),7558,SourceEncoding::raw);
    Transmitter first_tx(p,[&](std::span<std::uint8_t> out){return first_encoder.next_interval(out);},{},first);
    std::size_t second_transmitted_intervals=0;
    Transmitter second_tx(p,[&](std::span<std::uint8_t> out){
        if(!second_encoder.next_interval(out))return false;
        ++second_transmitted_intervals;
        return true;
    },{},second);
    StreamDecoder first_decoder(p,key),second_decoder(p,other_key);
    Receiver first_rx(p,[&](std::span<const float> soft,bool feedback){return first_decoder.push_interval(soft,feedback);},
        {},{},{},assumptions,{},ReceiverInputModel::unknown,first);
    Receiver second_rx(p,[&](std::span<const float> soft,bool feedback){return second_decoder.push_interval(soft,feedback);},
        {},{},{},assumptions,{},ReceiverInputModel::unknown,second);
    const auto intervals=estimate_transmission(p,true,text_first.size()).intervals;
    const auto data_tail=simulation_source_data_end_sample(p,intervals);
    SimulationChannel first_channel(p,model,[&](std::span<std::complex<float>> out){
        return first_tx.read_analytic(out);
    },ChannelPurpose::receiver_simulation,data_tail);
    auto next_model=model;
    next_model.seed=7558;
    SimulationChannel second_channel(p,next_model,[&](std::span<std::complex<float>> out){
        return second_tx.read_analytic(out);
    },ChannelPurpose::receiver_simulation,data_tail);
    const auto completion_grace=detail::cable_completion_grace_samples(p);
    second_channel.reserve_quiet_observation(completion_grace);
    std::array<float,4093> pcm{};
    // Stop the original during DATA so its terminal is definitely absent.
    const auto cut=(preamble_symbols(p)+total_interval_symbols(p,1)+pulse_tail_symbols(p)/2)*
        p.sample_rate/p.symbol_rate;
    auto prefix=static_cast<std::uint64_t>(cut/(1.+first_channel.report().sample_clock_error_ppm*1.e-6));
    std::vector<float> original;
    original.reserve(prefix);
    while(prefix&&!first_rx.progress().physical_complete) {
        const auto pumped=first_channel.read(std::span(pcm).first(std::min<std::uint64_t>(pcm.size(),prefix)));
        if(!pumped)break;
        first_rx.push(std::span(pcm).first(pumped));
        original.insert(original.end(),pcm.begin(),pcm.begin()+pumped);
        prefix-=pumped;
    }
    require(!prefix&&first_rx.progress().acquired&&!first_rx.progress().physical_complete,
        "Original stream did not remain open through the cut before its terminal");
    std::uint64_t received=0,first_completion=0;
    // The independent receiver witnesses the same foreign PCM with its key.
    while(const auto pumped=second_channel.read(pcm)) {
        received+=pumped;
        const auto block=std::span(pcm).first(pumped);
        if(!second_rx.progress().physical_complete)second_rx.push(block);
        if(!first_rx.progress().physical_complete) {
            first_rx.push(block);
            if(first_rx.progress().physical_complete)first_completion=received;
        }
        if(first_completion&&second_rx.progress().physical_complete)break;
    }
    const auto second_active_end=simulation_completion_guard_sample(p,second_channel.report());
    require(second_active_end.has_value()&&second_transmitted_intervals==intervals,
        "Foreign transmitter diverged from the independently known source DATA extent");
    second_decoder.finish(second_rx.progress().physical_complete);
    const auto decoded=second_decoder.result();
    std::cout<<"foreign active_end="<<double(*second_active_end)/p.sample_rate
        <<" original_completion="<<double(first_completion)/p.sample_rate
        <<" independent_intervals="<<second_rx.progress().intervals<<'\n';
    require(decoded&&decoded->authenticated()&&std::ranges::equal(decoded->bytes(),text_second),
        "Independent receiver failed to lock and deliver exact foreign source bytes");
    enum class Background { silence, colored_noise, tone_pair };
    for(const auto background:{Background::silence,Background::colored_noise,Background::tone_pair}) {
        Receiver rx(p,[](std::span<const float>,bool)->std::optional<ValidatedCapacityCycle>{return {};},
            {},{},{},assumptions,{},ReceiverInputModel::unknown,first);
        rx.push(original);
        std::mt19937_64 rng(391601);
        std::normal_distribution<double> gaussian;
        std::complex<double> filtered{};
        const auto narrow=std::exp(-std::numbers::pi*p.symbol_rate/p.sample_rate);
        const auto noise_gain=std::sqrt(1.-narrow*narrow)*p.amplitude;
        const auto omega=2*std::numbers::pi*p.carrier_hz/p.sample_rate;
        const auto beat=std::numbers::pi*p.symbol_rate/p.sample_rate;
        std::size_t seen=0;
        while(!rx.progress().physical_complete&&seen<completion_grace) {
            for(std::size_t i=0;i<pcm.size();++i) {
                const auto t=static_cast<double>(seen+i);
                if(background==Background::silence)pcm[i]=0.;
                else if(background==Background::colored_noise) {
                    filtered=narrow*filtered+noise_gain*std::complex<double>{gaussian(rng),gaussian(rng)};
                    pcm[i]=static_cast<float>(std::real(filtered*std::polar(1.,omega*t)));
                } else pcm[i]=static_cast<float>(p.amplitude*(std::cos((omega-beat)*t)+std::cos((omega+beat)*t)));
            }
            seen+=rx.consume(pcm);
        }
        const auto seconds=double(seen)/p.sample_rate;
        std::cout<<"compact cable "<<baud<<" baud background="<<static_cast<int>(background)
            <<" complete="<<rx.progress().physical_complete<<" seconds="<<seconds<<'\n';
        if(background==Background::silence)require(rx.progress().physical_complete&&seconds>=45.&&seconds<=52.,
            "Zero-input control failed the observed 45 second timeout");
        else require(rx.progress().physical_complete&&seconds>=65.&&seen<=completion_grace,
            "Stationary non-lockable control failed the observed 90 second timeout");
    }
    require(first_completion>=*second_active_end,
        "Original receiver failed to hold through independently lockable foreign DATA and then complete");
}

void check_cable_compact_sensitivity() {
    cable_compact_sensitivity(-10.,125.,7558);
    cable_compact_sensitivity(-17.,31.25,12467);
    cable_compact_sensitivity(-17.,31.25,12467,true);
    cabled_qam_foreign_data(-10.,125.);
}

void check_cable_slowest_sensitivity() {
    const auto baud=detail::slowest_compact_qam_baud;
    cable_compact_sensitivity(-20.,baud,12467);
    cable_compact_sensitivity(-20.,baud,7558);
    cable_compact_sensitivity(-20.,baud,12467,true);
    cable_compact_sensitivity(-20.,baud,7558,false,true);
    cabled_qam_foreign_data(-20.,baud);
}

void ssb_marker_time_step(const Profile& p,bool drop_samples) {
    constexpr std::size_t intervals=12;
    using Interval=std::array<std::uint8_t,physical_interval_bits>;
    std::array<Interval,intervals> sent;
    std::mt19937 random(12467);
    for(auto& interval:sent)
        std::ranges::generate(interval,[&]{return static_cast<std::uint8_t>(random()&1);});
    std::size_t emitted=0,received=0;
    Transmitter tx(p,[&](std::span<std::uint8_t> out) {
        if(emitted==sent.size())return false;
        std::ranges::copy(sent[emitted++],out.begin());
        return true;
    },{},waveform);
    Receiver rx(p,[&](std::span<const float> soft) {
        require(received<sent.size(),"SSB time step inserted a coding interval");
        if(received>=4&&received!=6)for(std::size_t i=0;i<soft.size();++i)
            require(sent[received][i]?soft[i]>0:soft[i]<0,
                "SSB did not resume exact addressed DATA after the time step");
        ++received;
    },{},{},{},ReceiverInputModel::unknown,waveform);
    std::array<float,4093> pcm{};
    const std::array<float,2116> inserted{};
    for(const auto [interval,samples]:{std::pair{2U,1024U},std::pair{6U,2116U}}) {
        const auto change=static_cast<std::uint64_t>((preamble_symbols(p)+total_interval_symbols(p,interval)+100)*
            p.sample_rate/p.symbol_rate);
        while(tx.samples_generated()<change) {
            const auto count=tx.read(std::span(pcm).first(std::min<std::uint64_t>(pcm.size(),change-tx.samples_generated())));
            require(count>0,"SSB time step must occur in DATA");
            rx.push(std::span(pcm).first(count));
        }
        if(interval==6&&drop_samples) {
            require(tx.read(std::span(pcm).first(samples))==samples,
                "SSB capture time step must drop samples during DATA");
        } else rx.push(std::span(inserted).first(samples));
    }
    while(!tx.finished()) {
        const auto count=tx.read(pcm);
        rx.push(std::span(pcm).first(count));
    }
    pcm.fill(0.F);
    rx.push(pcm);
    require(rx.progress().physical_complete&&received==intervals,
        "SSB time step lost its exact coding cadence or verified terminal");
}

void check_ssb_marker_time_steps() {
    const auto snr=default_expected_snr(Channel::ssb);
    const auto dense=resolve_snr_preset(Channel::ssb,snr,{},OfdmPolicy::disabled).profile;
    ChannelAssumptions diffuse;
    diffuse.delay_ms=.5;
    diffuse.doppler_hz=6.;
    const auto tracked=resolve_snr_preset(Channel::ssb,snr,diffuse,OfdmPolicy::disabled).profile;
    require(detail::uses_fast_radio_qam_tracking(tracked),"Missing tracked QAM time-step fixture");
    for(const auto& p:{dense,tracked}) {
        ssb_marker_time_step(p,false);
        ssb_marker_time_step(p,true);
    }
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
int main(int argc,char** argv) {try {
    if(argc==2&&std::string_view(argv[1])=="--bulk-marker-gap") {
        bulk_compact_marker_gap();
        return 0;
    }
    if(argc==2&&std::string_view(argv[1])=="--compact-opening-word-loss") {
        check_compact_opening_word_loss();
        return 0;
    }
    if(argc==2&&std::string_view(argv[1])=="--cable-compact-sensitivity") {
        check_cable_compact_sensitivity();
        return 0;
    }
    if(argc==2&&std::string_view(argv[1])=="--cable-slowest-sensitivity") {
        check_cable_slowest_sensitivity();
        return 0;
    }
    if(argc==2&&std::string_view(argv[1])=="--ssb-foreign-data") {
        cabled_qam_foreign_data(default_expected_snr(Channel::ssb),1900.,Channel::ssb);
        return 0;
    }
    if(argc==2&&std::string_view(argv[1])=="--ssb-time-step") {
        check_ssb_marker_time_steps();
        return 0;
    }
    require(argc==1,"Unknown low-rate Fast fixture");
    minimum_baud_bounds();
    check_ssb_marker_time_steps();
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
    // The fixed short frame marker remains in use at the manual rate.
    p=capacity_profile(Channel::wire);p.symbol_rate=500;
    p.marker_spacing_intervals=1;
    sampled(p,10);
    bulk_compact_marker_gap();
    check_compact_opening_word_loss();
    check_cable_compact_sensitivity();
    std::cout<<"Fast low-rate sampled tests passed\n";
}catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}}
