#include "datapump/fast/modem.hpp"
#include "datapump/fast/preset.hpp"
#include "datapump/fast/simulation.hpp"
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
    // This 1000-baud profile supplies fresh, independently checked pilot
    // evidence immediately after the short disturbance.
    const double pulse_delay=std::ceil(6.4/p.rolloff);
    const auto pilot=preamble_symbols(p)+sync_symbols+p.pilot_spacing_symbols;
    const auto midpoint=(pilot+capacity_pilot_symbols*.5+pulse_delay)*p.sample_rate/p.symbol_rate;
    const auto half_width=5*p.sample_rate/p.symbol_rate;
    require(2*half_width/p.sample_rate<1,"pilot fixture disturbance exceeded one second");
    const auto terminal_start=simulation_source_data_end_sample(p,count);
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
        if(at<=terminal_start)
            require(!rx.progress().physical_complete,"short pilot disturbance ended a continuing signal");
    }
    require(rx.progress().acquired,"pilot fixture never acquired initial marker");
    require(eof_checked,"acquired-stream EOF control was not exercised");
    // Feed a short drain for the matched filter. With noise enabled it is
    // 13 dB below the signal in the actual occupied audio band.
    const auto power=p.amplitude*p.amplitude*gain*gain/2;
    const auto sigma=noisy_tail?std::sqrt(power*p.sample_rate/
        (2*occupied_bandwidth_hz(p)*std::pow(10.,13./10))):0;
    std::normal_distribution<float> noise(0,static_cast<float>(sigma));
    for(auto drain=std::uint64_t{p.sample_rate};drain&&!rx.progress().physical_complete;) {
        const auto n=std::min<std::uint64_t>(drain,block.size());
        for(std::size_t j=0;j<n;++j)block[j]=noisy_tail?noise(random):0;
        rx.push(std::span<const float>(block).first(n));drain-=n;
    }
    require(rx.progress().physical_complete,"pilot recovery did not verify its terminal");
    require(received.size()==source.size(),"bad pilot changed fixed interval positions");
    std::size_t erased_first=0,later_errors=0,later_erasures=0;
    for(std::size_t j=0;j<physical_interval_bits;++j)erased_first+=received[j]==0;
    for(std::size_t j=physical_interval_bits;j<source.size();++j) {
        later_errors+=(received[j]>0)!=bool(source[j]);later_erasures+=received[j]==0;
    }
    require(erased_first>0,"damaged pilot did not leave explicit timed erasures");
    require(later_errors==0&&later_erasures==0,"later good pilot groups did not resume exact decoding before another marker");
    rx.finish();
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

Profile dense_cable_profile() {
    auto p=profile(Channel::wire);
    p.constellation=4096;
    p.code_rate=CodeRate::eight_ninths;
    p.interleave_depth=16;
    p.extended_line_blocks=true;
    p.generous_preamble=true;
    p.amplitude=.126;
    return p;
}

void dense_cable_pilot_absence() {
    const auto p=dense_cable_profile();
    require(interval_symbols(p,1)==(physical_interval_bits+11)/12+8,
        "Dense cable fixture did not use eight DATA pilots");
    noise_only(p);

    const auto waveform=fixture_waveform();
    std::mt19937 random(71731);
    const auto count=p.marker_spacing_intervals;
    unsigned next=0;
    Transmitter tx(p,[&](std::span<std::uint8_t> output) {
        if(next++==2*count)return false;
        for(auto& bit:output)bit=static_cast<std::uint8_t>(random()&1);
        return true;
    },{},waveform);
    // Cut at the next marker's pulse center, before later DATA can arrive.
    const auto marker=(preamble_symbols(p)+total_interval_symbols(p,count)+std::ceil(6.4/p.rolloff))*
        p.sample_rate/p.symbol_rate;
    const auto cutoff=static_cast<std::uint64_t>(marker);
    std::vector<float> prefix(cutoff);
    require(tx.read(prefix)==prefix.size(),"Dense cable absence fixture could not render the DATA cutoff");
    Receiver rx(p,[](std::span<const float>){},{},{},{},ReceiverInputModel::unknown,waveform);
    rx.push(prefix);

    std::normal_distribution<float> noise(0,.015F);
    std::array<float,4093> block{};
    const auto feed_noise=[&](unsigned seconds) {
        auto left=static_cast<std::uint64_t>(seconds)*p.sample_rate;
        while(left&&!rx.progress().physical_complete) {
            const auto n=std::min<std::uint64_t>(left,block.size());
            for(std::size_t j=0;j<n;++j)block[j]=noise(random);
            rx.push(std::span<const float>(block).first(n));
            left-=n;
        }
    };
    feed_noise(6);
    require(rx.progress().acquired&&rx.progress().intervals==count&&!rx.progress().physical_complete,
        "Dense cable noise tail manufactured a DATA interval or premature completion");
    feed_noise(43);
    const auto completion=rx.physical_completion_input_tick();
    require(rx.progress().intervals==count&&completion&&*completion>cutoff+44ULL*p.sample_rate&&
        *completion<cutoff+46ULL*p.sample_rate,"Dense cable did not preserve observed lock-loss timing");
}

void dense_cable_origin_step(bool insert=false) {
    auto p=dense_cable_profile();
    if(insert)p.marker_spacing_intervals=dense_cable_marker_spacing;
    const auto waveform=fixture_waveform();
    const auto cadence=p.marker_spacing_intervals;
    const auto count=3*cadence;
    std::mt19937 random(71931);
    std::vector<std::uint8_t> source(count*physical_interval_bits);
    for(auto& bit:source)bit=static_cast<std::uint8_t>(random()&1);
    std::size_t next=0;
    Transmitter tx(p,[&](std::span<std::uint8_t> output) {
        if(next==source.size())return false;
        std::copy_n(source.begin()+static_cast<std::ptrdiff_t>(next),output.size(),output.begin());
        next+=output.size();
        return true;
    },{},waveform);
    std::vector<float> pcm(transmission_samples(p,count));
    require(tx.read(pcm)==pcm.size(),"Dense cable origin step could not render its waveform");
    const auto step=(preamble_symbols(p)+total_interval_symbols(p,cadence/2)+std::ceil(6.4/p.rolloff))*
        p.sample_rate/p.symbol_rate;
    const auto first=static_cast<std::size_t>(step);
    // The grouped case reproduces a 64 ms insertion measured in a cable
    // capture. The legacy case retains the forward-clock deletion control.
    const std::size_t dropped=insert?0:1024;
    const std::size_t inserted=insert?3072:0;
    require(first+dropped<pcm.size(),"Dense cable origin step fell outside the waveform");

    std::vector<float> received;
    Receiver rx(p,[&](std::span<const float> soft) {
        require(received.size()+soft.size()<=source.size(),"Dense cable origin step invented an interval");
        received.insert(received.end(),soft.begin(),soft.end());
    },{},{},{},ReceiverInputModel::unknown,waveform);
    rx.push(std::span(pcm).first(first));
    require(rx.progress().acquired&&!rx.progress().physical_complete,"Dense cable did not acquire before the origin step");
    if(inserted)rx.push(std::vector<float>(inserted));
    rx.push(std::span(pcm).subspan(first+dropped));
    if(!rx.progress().physical_complete)rx.push(std::vector<float>(p.sample_rate/4));
    const auto completed=rx.physical_completion_input_tick();
    require(completed&&*completed<=pcm.size()-dropped+inserted+p.sample_rate/4&&received.size()==source.size(),
        "Dense cable origin step did not recover its fixed ordinals and terminal");
    for(std::size_t j=cadence*physical_interval_bits;j<source.size();++j)
        require(received[j]!=0&&(received[j]>0)==bool(source[j]),
            "Dense cable did not recover the addressed DATA after the origin step");
    require(std::abs(rx.progress().clock_error_ppm)<10.,"Dense cable treated an input origin step as clock drift");
}

void grouped_cable_terminal() {
    auto p=dense_cable_profile();
    p.marker_spacing_intervals=dense_cable_marker_spacing;
    p.generous_preamble=false;
    const auto labels=(physical_interval_bits+11)/12;
    require(interval_symbols(p,0)==labels+sync_symbols&&interval_symbols(p,1)==labels&&
        interval_symbols(p,3)==labels+8&&interval_symbols(p,63)==labels+8&&
        interval_symbols(p,64)==labels+sync_symbols,
        "Dense cable pilot grouping changed the addressed frame boundaries");
    require(total_interval_symbols(p,65)==65*labels+16*8+2*sync_symbols,
        "Dense cable summed interval geometry does not match the schedule");

    // Ending one interval short of a whole pilot group exercises the
    // independently masked final timing word and the separate terminal.
    constexpr std::size_t count=7;
    std::mt19937 random(73285);
    std::vector<std::uint8_t> source(count*physical_interval_bits);
    for(auto& bit:source)bit=static_cast<std::uint8_t>(random()&1);
    const auto waveform=fixture_waveform();
    std::size_t next=0;
    Transmitter tx(p,[&](std::span<std::uint8_t> output) {
        if(next==source.size())return false;
        std::copy_n(source.begin()+static_cast<std::ptrdiff_t>(next),output.size(),output.begin());
        next+=output.size();
        return true;
    },{},waveform);
    const auto predicted=transmission_samples(p,count);
    std::vector<float> pcm(predicted+1);
    require(tx.read(pcm)==predicted&&tx.finished(),"Dense cable airtime missed the final timing word");
    const auto terminal=(preamble_symbols(p)+total_interval_symbols(p,count)+capacity_pilot_symbols+
        pulse_tail_symbols(p)/2)*p.sample_rate/p.symbol_rate;
    const auto cutoff=static_cast<std::size_t>(terminal+24*p.sample_rate/p.symbol_rate);
    require(cutoff<predicted,"Dense cable missing-terminal cutoff fell outside the waveform");
    for(const bool missing:{false,true}) {
        std::vector<float> received;
        Receiver rx(p,[&](std::span<const float> soft) {
            received.insert(received.end(),soft.begin(),soft.end());
        },{},{},{},ReceiverInputModel::unknown,waveform);
        rx.push(std::span(pcm).first(missing?cutoff:predicted));
        rx.push(std::vector<float>(p.sample_rate/4));
        require(rx.progress().acquired&&received.size()==source.size(),
            "Dense cable failed to deliver the last independently verified partial group");
        for(std::size_t k=0;k<source.size();++k)
            require(received[k]!=0&&(received[k]>0)==bool(source[k]),
                "Dense cable recovered the wrong DATA before its terminal");
        require(rx.progress().physical_complete!=missing,
            "Dense cable used its final timing word as a substitute for the verified terminal");
    }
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
    const auto terminal_start=simulation_source_data_end_sample(p,count);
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
        if(at<=terminal_start)
            require(!rx.progress().physical_complete,"mid-marker phase step ended a continuing signal");
    }
    // The loss controls receive actual PCM after losing the marker, but EOF
    // must leave them pending when their observation is shorter than 45 s.
    auto tail=6ULL*p.sample_rate;
    require(at+tail-marker_start<45.*p.sample_rate,"missing-terminal fixture exceeds the short fallback");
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
        "scheduled marker silence/noise completed before the missing-terminal fallback");
    for(auto drain=std::uint64_t{p.sample_rate};drain&&!rx.progress().physical_complete;) {
        const auto n=std::min<std::uint64_t>(drain,block.size());
        for(std::size_t j=0;j<n;++j)block[j]=noise(random);
        rx.push(std::span<const float>(block).first(n));drain-=n;
    }
    require(rx.progress().physical_complete,"marker phase recovery did not verify its terminal");
    require(received.size()==source.size(),"failed full marker changed fixed interval positions");
    for(std::size_t j=0;j<source.size();++j) {
        if(j>=4*physical_interval_bits&&j<8*physical_interval_bits)
            require(received[j]==0,"failed full marker admitted payload instead of timed erasures");
        else require(received[j]!=0&&(received[j]>0)==bool(source[j]),
            "next valid full marker did not resume exact payload at its original position");
    }
    rx.finish();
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
    // The first source ends with a verified terminal. Allow the receiver
    // filter lookahead to drain and then supply later DATA at its original
    // timeline position.
    const auto drain=rx.progress().physical_complete?0U:p.sample_rate/4;
    rx.push(std::vector<float>(drain));
    const auto completion=rx.physical_completion_input_tick();
    require(rx.progress().acquired&&completion&&*completion<=short_size+drain&&
        received.size()==early_end*physical_interval_bits,"valid terminal did not complete at its own boundary");
    for(std::size_t j=0;j<received.size();++j)
        require(received[j]!=0&&(received[j]>0)==bool(source[j]),"completed DATA changed an independently verified interval");
    require(rx.consume(std::span(long_pcm).subspan(short_size+drain))==0,
        "Later DATA entered an already completed transfer");
    rx.finish();
    require(rx.physical_completion_input_tick()==completion&&received.size()==early_end*physical_interval_bits,
        "Later data or EOF changed the verified endpoint");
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
    dense_cable_pilot_absence();
    dense_cable_origin_step();
    dense_cable_origin_step(true);
    grouped_cable_terminal();
    interrupted_marker(capacity_profile(Channel::fm));
    continuation_after_terminal(capacity_profile(Channel::fm));
    std::cout<<"Fast pilot presence tests passed\n";
}catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}}
