#include "datapump/fast/modem.hpp"
#include "datapump/fast/preset.hpp"
#include "fast_test_key.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <optional>
#include <random>
#include <stdexcept>
#include <vector>

using namespace datapump::fast;
namespace {
void require(bool ok,const char* message) {if(!ok)throw std::runtime_error(message);}

WaveformSettings fixture_waveform() {
    WaveformSettings settings;
    settings.key=fast_test::sequence_key(17);
    settings.epoch=1'700'000'000;
    settings.nonce=std::array<std::uint8_t,16>{71,73,19};
    return settings;
}

void interrupted_pilot(Profile p,bool noisy_tail,bool phase_step=false) {
    constexpr std::size_t count=4;
    const auto waveform=fixture_waveform();
    std::mt19937 random(71731);
    std::vector<std::uint8_t> source(count*physical_interval_bits);
    for(auto& bit:source)bit=static_cast<std::uint8_t>(random()&1);
    std::size_t next=0;
    Transmitter tx(p,[&](std::span<std::uint8_t> output) {
        if(next==source.size())return false;
        std::copy_n(source.begin()+static_cast<std::ptrdiff_t>(next),output.size(),output.begin());
        next+=output.size();return true;
    },{},waveform);
    std::vector<float> received;
    Receiver rx(p,[&](std::span<const float> soft) {
        require(received.size()+soft.size()<=source.size(),"pilot recovery invented a physical interval");
        received.insert(received.end(),soft.begin(),soft.end());
    },{},{},{},ReceiverInputModel::unknown,waveform);
    std::optional<Receiver> eof_probe;
    if(noisy_tail)eof_probe.emplace(p,[](std::span<const float>){},SymbolObserver{},SymbolObserver{},
        std::nullopt,ReceiverInputModel::unknown,waveform);
    bool eof_checked=!noisy_tail;
    // Mute only the short waveform section centered on the first pilot word.
    // The preceding payload symbols and all subsequent groups remain live.
    // This admitted 1000-baud profile keeps the short disturbance well below
    // the six-second physical-absence threshold while its following groups
    // provide fresh, independently checked pilot evidence.
    const double pulse_delay=std::ceil(6.4/p.rolloff);
    const auto pilot=preamble_symbols(p)+sync_symbols+p.pilot_spacing_symbols;
    const auto midpoint=(pilot+capacity_pilot_symbols*.5+pulse_delay)*p.sample_rate/p.symbol_rate;
    const auto half_width=5*p.sample_rate/p.symbol_rate;
    require(2*half_width/p.sample_rate<6,"pilot fixture disturbance exceeded physical-end threshold");
    std::array<float,4093> block{};std::uint64_t at=0;
    const double gain=noisy_tail?.05:1;
    while(!tx.finished()) {
        const auto n=tx.read(block);
        for(std::size_t j=0;j<n;++j) {
            block[j]=static_cast<float>(gain*block[j]);
            if(phase_step) {
                if(double(at+j)>=midpoint-half_width)block[j]=-block[j];
            } else if(std::abs(double(at+j)-midpoint)<half_width)block[j]=0;
        }
        rx.push(std::span<const float>(block).first(n));at+=n;
        if(eof_probe) {
            eof_probe->push(std::span<const float>(block).first(n));
            if(eof_probe->progress().acquired&&double(at)/p.sample_rate>
                (pilot+2*(p.pilot_spacing_symbols+capacity_pilot_symbols))/p.symbol_rate) {
                eof_probe->finish();
                require(!eof_probe->progress().physical_complete,"input EOF manufactured pilot-stream completion");
                eof_probe.reset();eof_checked=true;
            }
        }
        if(rx.progress().physical_complete)
            std::cerr<<"premature pilot end: baud="<<p.symbol_rate<<" seconds="<<double(at)/p.sample_rate<<'\n';
        require(!rx.progress().physical_complete,"short pilot disturbance ended a continuing signal");
    }
    require(rx.progress().acquired,"pilot fixture never acquired initial marker");
    require(eof_checked,"acquired-stream EOF control was not exercised");
    // A realistic noise floor after the last transmitted symbol must still
    // reach physical end. Its power is 13 dB below the signal in the actual
    // occupied audio band; it is not silently replaced by zero PCM.
    const auto power=p.amplitude*p.amplitude*gain*gain/2;
    const auto sigma=noisy_tail?std::sqrt(power*p.sample_rate/
        (2*occupied_bandwidth_hz(p)*std::pow(10.,13./10))):0;
    std::normal_distribution<float> noise(0,static_cast<float>(sigma));
    const auto feed=[&](std::uint64_t samples,float noise_factor=1) {
        while(samples) {
            const auto n=std::min<std::uint64_t>(samples,block.size());
            for(std::size_t j=0;j<n;++j)block[j]=noisy_tail?noise_factor*noise(random):0;
            rx.push(std::span<const float>(block).first(n));samples-=n;
        }
    };
    if(noisy_tail) {
        // Broadband interference at 7 dB above signal must leave the verified
        // endpoint pending. The later 13 dB quieter floor can then score.
        feed(7ULL*p.sample_rate,10);
        require(!rx.progress().physical_complete,"sustained high noise manufactured scored physical completion");
    }
    const auto partial=static_cast<std::uint64_t>(p.sample_rate*5.5);
    feed(partial);
    require(!rx.progress().physical_complete,"pilot presence counted fewer than six absent seconds");
    require(received.size()==source.size(),"bad pilot changed fixed interval positions");
    std::size_t erased_first=0,later_errors=0,later_erasures=0;
    for(std::size_t j=0;j<physical_interval_bits;++j)erased_first+=received[j]==0;
    for(std::size_t j=physical_interval_bits;j<source.size();++j) {
        later_errors+=(received[j]>0)!=bool(source[j]);later_erasures+=received[j]==0;
    }
    require(erased_first>0,"damaged pilot did not leave explicit timed erasures");
    require(later_errors==0&&later_erasures==0,"later good pilot groups did not resume exact decoding before another marker");
    feed(end_silence_samples(p)-partial);
    rx.finish();
    require(rx.progress().physical_complete,"trailing silence/noise did not finish pilot recovery fixture");
    std::cout<<"pilot recovery baud="<<p.symbol_rate<<" erased_first="<<erased_first
        <<" exact_later_intervals="<<count-1<<" noisy_tail="<<noisy_tail<<" phase_step="<<phase_step<<'\n';
}

void noise_only(Profile p) {
    std::mt19937 random(88216);std::normal_distribution<float> noise(0,.015F);
    std::size_t intervals=0;
    Receiver rx(p,[&](std::span<const float>){++intervals;},{},{},{},ReceiverInputModel::unknown,fixture_waveform());
    std::array<float,4093> block{};
    auto left=static_cast<std::uint64_t>(minimum_preamble_seconds(p)+1)*p.sample_rate;
    while(left) {
        const auto n=std::min<std::uint64_t>(left,block.size());
        for(std::size_t j=0;j<n;++j)block[j]=noise(random);
        rx.push(std::span<const float>(block).first(n));left-=n;
    }
    rx.finish();
    require(!rx.progress().acquired&&!rx.progress().physical_complete&&intervals==0,
        "noise-only input manufactured acquisition or a completed reception");
}

void interrupted_marker(Profile p) {
    constexpr std::size_t count=12;
    const auto waveform=fixture_waveform();
    require(p.channel==Channel::fm&&p.marker_spacing_intervals==4,
        "marker phase fixture must cover the supported recurring FM marker schedule");
    std::mt19937 random(57931);
    std::vector<std::uint8_t> source(count*physical_interval_bits);
    for(auto& bit:source)bit=static_cast<std::uint8_t>(random()&1);
    std::size_t next=0;
    Transmitter tx(p,[&](std::span<std::uint8_t> output) {
        if(next==source.size())return false;
        std::copy_n(source.begin()+static_cast<std::ptrdiff_t>(next),output.size(),output.begin());
        next+=output.size();return true;
    },{},waveform);
    std::vector<float> received;
    Receiver rx(p,[&](std::span<const float> soft) {
        require(received.size()+soft.size()<=source.size(),"marker recovery invented a physical interval");
        received.insert(received.end(),soft.begin(),soft.end());
    },{},{},{},ReceiverInputModel::unknown,waveform);
    // The negative controls share a valid acquired prefix, then lose the
    // transmitter at this same scheduled marker. Noise/energy alone must not
    // satisfy the extra presence test intended for a coherent phase step.
    Receiver silence_probe(p,[](std::span<const float>){},{},{},{},ReceiverInputModel::unknown,waveform);
    Receiver noise_probe(p,[](std::span<const float>){},{},{},{},ReceiverInputModel::unknown,waveform);
    const auto marker_start=(preamble_symbols(p)+total_interval_symbols(p,4)+
        std::ceil(6.4/p.rolloff))*p.sample_rate/p.symbol_rate;
    const auto midpoint=marker_start+sync_symbols*.5*p.sample_rate/p.symbol_rate;
    constexpr double gain=.05;
    const auto power=p.amplitude*p.amplitude*gain*gain/2;
    const auto sigma=std::sqrt(power*p.sample_rate/
        (2*occupied_bandwidth_hz(p)*std::pow(10.,13./10)));
    std::normal_distribution<float> noise(0,static_cast<float>(sigma));
    std::array<float,4093> block{},silent{},noisy{};
    std::uint64_t at=0;
    while(!tx.finished()) {
        const auto n=tx.read(block);
        for(std::size_t j=0;j<n;++j) {
            block[j]=static_cast<float>(gain*block[j]);
            const bool lost=double(at+j)>=marker_start;
            silent[j]=lost?0:block[j];noisy[j]=lost?noise(random):block[j];
            if(double(at+j)>=midpoint)block[j]=-block[j];
        }
        rx.push(std::span<const float>(block).first(n));
        silence_probe.push(std::span<const float>(silent).first(n));
        noise_probe.push(std::span<const float>(noisy).first(n));
        at+=n;
        if(rx.progress().physical_complete)
            std::cerr<<"premature marker end: baud="<<p.symbol_rate<<" seconds="<<double(at)/p.sample_rate<<'\n';
        require(!rx.progress().physical_complete,"mid-marker phase step ended a continuing signal");
    }
    // Faster supported profiles may finish their remaining fixed intervals
    // before six seconds of absence have elapsed, so explicitly provide the
    // complete scored physical tail to both loss controls.
    auto tail=end_silence_samples(p);
    while(tail) {
        const auto n=static_cast<std::size_t>(std::min<std::uint64_t>(tail,block.size()));
        std::fill_n(silent.begin(),n,0.F);
        for(std::size_t j=0;j<n;++j)noisy[j]=noise(random);
        silence_probe.push(std::span<const float>(silent).first(n));
        noise_probe.push(std::span<const float>(noisy).first(n));
        tail-=n;
    }
    require(silence_probe.progress().acquired&&noise_probe.progress().acquired,
        "missing-terminal controls did not acquire their shared valid prefix");
    require(silence_probe.progress().intervals==4&&noise_probe.progress().intervals==4,
        "scheduled marker silence/noise manufactured a continuing interval");
    silence_probe.finish();
    noise_probe.finish();
    require(!silence_probe.progress().physical_complete&&!noise_probe.progress().physical_complete,
        "scheduled marker silence/noise completed the transfer without a verified terminal");
    // Leave the final pulse and equalizer lookahead enough time to drain, but
    // do not let an EOF substitute for the physical absence observation.
    const auto partial=static_cast<std::uint64_t>(p.sample_rate*5.5);
    const auto feed_noise=[&](std::uint64_t samples) {
        while(samples) {
            const auto n=std::min<std::uint64_t>(samples,block.size());
            for(std::size_t j=0;j<n;++j)block[j]=noise(random);
            rx.push(std::span<const float>(block).first(n));samples-=n;
        }
    };
    feed_noise(partial);
    require(!rx.progress().physical_complete,"marker phase fixture counted fewer than six absent seconds");
    require(received.size()==source.size(),"failed full marker changed fixed interval positions");
    for(std::size_t j=0;j<source.size();++j) {
        if(j>=4*physical_interval_bits&&j<8*physical_interval_bits)
            require(received[j]==0,"failed full marker admitted payload instead of timed erasures");
        else require(received[j]!=0&&(received[j]>0)==bool(source[j]),
            "next valid full marker did not resume exact payload at its original position");
    }
    feed_noise(end_silence_samples(p)-partial);
    rx.finish();
    require(rx.progress().physical_complete,"noise tail did not finish marker phase fixture");
    std::cout<<"marker phase recovery baud="<<p.symbol_rate
        <<" erased_intervals=4 exact_intervals=8 acquired_silence_noise_controls=2\n";
}

void continuation_after_terminal(Profile p) {
    constexpr std::size_t early_end=4,count=12;
    const auto waveform=fixture_waveform();
    std::mt19937 random(120531);
    std::vector<std::uint8_t> source(count*physical_interval_bits);
    for(auto& bit:source)bit=static_cast<std::uint8_t>(random()&1);
    const auto render=[&](std::size_t intervals,std::size_t limit) {
        std::size_t next=0;
        Transmitter tx(p,[&](std::span<std::uint8_t> output) {
            if(next==intervals*physical_interval_bits)return false;
            std::copy_n(source.begin()+static_cast<std::ptrdiff_t>(next),output.size(),output.begin());
            next+=output.size();return true;
        },{},waveform);
        std::vector<float> pcm(limit);
        require(tx.read(pcm)==limit,"continuation fixture could not render its fixed waveform span");
        return pcm;
    };
    const auto short_size=transmission_samples(p,early_end);
    const auto body_end=static_cast<std::size_t>((preamble_symbols(p)+total_interval_symbols(p,count))*
        p.sample_rate/p.symbol_rate);
    const auto short_pcm=render(early_end,short_size);
    const auto long_pcm=render(count,body_end);
    std::vector<float> received;
    Receiver rx(p,[&](std::span<const float> soft) {
        require(received.size()+soft.size()<=source.size(),"terminal continuation invented a physical interval");
        received.insert(received.end(),soft.begin(),soft.end());
    },{},{},{},ReceiverInputModel::unknown,waveform);
    rx.push(short_pcm);
    require(rx.progress().acquired&&!rx.progress().physical_complete,"coherent test did not acquire before the terminal splice");
    // The first source ends with a real terminal. The second resumes at its
    // own original sample positions and supplies no later terminal.
    rx.push(std::span(long_pcm).subspan(short_size));
    require(received.size()>9*physical_interval_bits,"continued DATA did not return at its original ordinal");
    for(std::size_t j=8*physical_interval_bits;j<9*physical_interval_bits;++j)
        require(received[j]!=0&&(received[j]>0)==bool(source[j]),"continued DATA changed an independently verified interval");
    std::vector<float> quiet(end_silence_samples(p));
    rx.push(quiet);rx.finish();
    require(!rx.progress().physical_complete,"withdrawn terminal authorized source completion after continuing DATA");
}
}
int main() {try {
    auto p=capacity_profile(Channel::acoustic);
    p.acoustic_ofdm=false;
    p.constellation=16;
    p.symbol_rate=1000;
    validate_fast_expected_snr(p,13.);
    require(!p.acoustic_ofdm&&p.symbol_rate==1000&&p.marker_spacing_intervals==1,
        "acoustic pilot regression no longer covers the admitted single-carrier profile");
    interrupted_pilot(p,true);
    interrupted_pilot(p,false,true);
    noise_only(p);
    interrupted_marker(capacity_profile(Channel::fm));
    continuation_after_terminal(capacity_profile(Channel::fm));
    std::cout<<"Fast pilot presence tests passed\n";
}catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}}
