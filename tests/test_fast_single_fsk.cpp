#include "datapump/fast/modem.hpp"
#include "fast/fsk_parallel.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <numbers>
#include <random>
#include <vector>

namespace {
using namespace datapump;
using namespace datapump::fast;
namespace bank=datapump::fast::fsk::parallel;

void require(bool condition,const char* reason) {
    if(!condition)throw Error(reason);
}
}

int main() try {
    auto selected=profile(Channel::acoustic_short);
    apply_fsk_mode(selected,bank::constellation_id);
    auto parallel=selected;
    apply_fsk_mode(parallel,bank::mode_id);
    require(selected.fsk_groups==1&&parallel.fsk_groups==32&&
        selected.fsk_tones==parallel.fsk_tones&&selected.symbol_rate==parallel.symbol_rate&&
        selected.fsk_spacing_hz==parallel.fsk_spacing_hz&&profile_id(selected)!=profile_id(parallel),
        "FSK carrier grouping changed the requested alphabet or failed to bind wire geometry");
    require(gross_bitrate(selected)==15.625&&occupied_bandwidth_hz(selected)==125.,
        "Single-group rate or passband counted extra carriers");
    require(fsk_modes(selected.channel).back().id==bank::constellation_id&&
        fsk_modes(selected.channel).back().groups==1,"Constellation catalog includes carrier multiplication");

    std::array<std::uint8_t,physical_interval_bits> bits{};
    for(unsigned i=0;i<bits.size();++i)bits[i]=((i/7U)+i)&1U;
    WaveformSettings settings;
    settings.epoch=71743825;
    settings.nonce.emplace();
    auto other_settings=settings;
    for(std::size_t i=0;i<other_settings.nonce->size();++i)
        (*other_settings.nonce)[i]=static_cast<std::uint8_t>(17*i+41);
    const bank::Schedule schedule(selected);
    const auto flat_start=schedule.first_data()+schedule.interval_size()+schedule.marker_size();
    const auto opening=detail::transmit_waveform(selected,other_settings);
    const auto other_stream=opening.with_nonce(opening.transmit_nonce());
    auto other_bits=bits;
    for(unsigned i=0;i<bank::single_data_cells;++i)
        other_bits[i]=other_stream.label(detail::WaveformDomain::data,flat_start+i,0,1);
    unsigned reads=0,extended_reads=0,other_reads=0,weak_reads=0;
    unsigned verified=0,other_verified=0,weak_verified=0;
    const auto fill_interval=[&](std::span<std::uint8_t> interval) {
        require(interval.size()==bits.size(),"Transmitter requested variable FSK geometry");
        std::ranges::copy(bits,interval.begin());
    };
    Transmitter tx(selected,[&](std::span<std::uint8_t> interval) {
        if(reads++)return false;
        fill_interval(interval);
        return true;
    },{},settings);
    Transmitter extended_tx(selected,[&](std::span<std::uint8_t> interval) {
        if(extended_reads++==2)return false;
        fill_interval(interval);
        return true;
    },{},settings);
    Transmitter other_tx(selected,[&](std::span<std::uint8_t> interval) {
        if(other_reads==2)return false;
        std::ranges::copy(other_reads++==0?bits:other_bits,interval.begin());
        return true;
    },{},other_settings);
    Transmitter weak_tx(selected,[&](std::span<std::uint8_t> interval) {
        if(weak_reads++==2)return false;
        fill_interval(interval);
        return true;
    },{},other_settings);
    const auto check_bits=[&](std::span<const float> soft) {
        require(soft.size()==bits.size(),"Receiver requested variable FSK geometry");
        for(unsigned i=0;i<soft.size();++i)
            require(soft[i]!=0.F&&unsigned(soft[i]>0.F)==bits[i],"Single-group FSK lost a DATA bit");
    };
    const auto verify=[&](std::span<const float> soft) {check_bits(soft);++verified;};
    Receiver rx(selected,IntervalSink(verify),{},{},{},ReceiverInputModel::unknown,settings);
    Receiver no_terminal(selected,IntervalSink(verify),{},{},{},ReceiverInputModel::unknown,settings);
    Receiver background(selected,IntervalSink(verify),{},{},{},ReceiverInputModel::unknown,settings);
    Receiver flat_other(selected,IntervalSink(verify),{},{},{},ReceiverInputModel::unknown,settings);
    Receiver interrupted(selected,IntervalSink(verify),{},{},{},ReceiverInputModel::unknown,settings);
    Receiver continuing(selected,IntervalSink(verify),{},{},{},ReceiverInputModel::unknown,settings);
    Receiver resuming(selected,IntervalSink(verify),{},{},{},ReceiverInputModel::unknown,settings);
    Receiver inconclusive(selected,IntervalSink(verify),{},{},{},ReceiverInputModel::unknown,settings);
    unsigned gap_intervals=0;
    Receiver missed_marker(selected,IntervalSink([&](std::span<const float> soft) {
        require(soft.size()==bits.size(),"Recovered cadence changed interval geometry");
        for(unsigned i=0;i<soft.size();++i) {
            const auto correct=i<bank::single_data_cells?soft[i]==0.F:
                soft[i]!=0.F&&unsigned(soft[i]>0.F)==bits[i];
            require(correct,"The missed marker displaced a later DATA group");
        }
        ++gap_intervals;
    }),{},{},{},ReceiverInputModel::unknown,settings);
    Receiver other_present(selected,IntervalSink(verify),{},{},{},ReceiverInputModel::unknown,settings);
    Receiver other_rx(selected,IntervalSink([&](std::span<const float> soft) {
        const auto& expected=other_verified++==0?bits:other_bits;
        require(soft.size()==expected.size(),"Independent receiver changed interval geometry");
        for(unsigned i=0;i<soft.size();++i)
            require(soft[i]!=0.F&&unsigned(soft[i]>0.F)==expected[i],"Independent receiver lost a DATA bit");
    }),{},{},{},ReceiverInputModel::unknown,other_settings);
    Receiver weak_present(selected,IntervalSink(verify),{},{},{},ReceiverInputModel::unknown,settings);
    Receiver weak_rx(selected,IntervalSink([&](std::span<const float> soft) {
        check_bits(soft);
        ++weak_verified;
    }),{},{},{},ReceiverInputModel::unknown,other_settings);
    std::array<float,7019> chunk{},extended_chunk{},partial_marker{},other_chunk{},weak_chunk{};
    std::mt19937 noise(31871);
    std::mt19937 selected_noise_engine(12247),weak_noise_engine(12247+556003);
    std::normal_distribution<float> selected_noise(0.F,.01F),weak_noise(0.F,.01F);
    const auto with_background=[&](std::span<const float> source) {
        auto samples=std::span(partial_marker).first(source.size());
        for(unsigned i=0;i<samples.size();++i)
            samples[i]=source[i]+static_cast<float>(.03*(double(noise())/noise.max()-.5));
        return samples;
    };
    const auto with_selected_noise=[&](std::span<const float> source) {
        auto samples=std::span(partial_marker).first(source.size());
        for(unsigned i=0;i<samples.size();++i)samples[i]=source[i]+selected_noise(selected_noise_engine);
        return samples;
    };
    const auto weaken=[&](std::span<float> samples) {
        for(auto& sample:samples)sample=.012F*sample+weak_noise(weak_noise_engine);
    };
    constexpr unsigned preroll=7*bank::observation_samples+131;
    unsigned supplied=0;
    while(supplied<preroll) {
        const auto count=std::min(chunk.size(),std::size_t{preroll-supplied});
        for(auto* observer:{&rx,&no_terminal,&flat_other,&interrupted,&continuing,&resuming,&inconclusive,
                            &missed_marker,&other_present,&other_rx})
            require(observer->consume(std::span(chunk).first(count))==count,"Dropped preroll samples");
        require(background.consume(with_background(std::span(chunk).first(count)))==count,
            "Dropped the nonzero background reference");
        auto weak_input=std::span(weak_chunk).first(count);
        std::ranges::fill(weak_input,0.F);
        weaken(weak_input);
        require(weak_rx.consume(weak_input)==count&&weak_present.consume(with_selected_noise(std::span(chunk).first(count)))==count,
            "Dropped a weak-continuation background reference");
        supplied+=count;
    }
    const auto emitted=transmission_samples(selected,1);
    const auto terminal_start=emitted-bank::single_marker_cells*bank::cell_samples;
    const auto lost_marker_start=terminal_start-schedule.interval_size()*bank::cell_samples;
    const auto lost_marker_end=lost_marker_start+bank::single_marker_cells*bank::cell_samples;
    // Delay the foreign signal by 12 seconds so the entire held marker
    // aperture lies inside its first DATA group, where all tones match.
    std::vector<float> flat_prefix(12U*bank::audio_rate);
    const auto flat_prefix_first=emitted-flat_prefix.size();
    std::uint64_t sent=0;
    while(const auto count=tx.read(chunk)) {
        auto input=std::span(chunk).first(count);
        auto extended_input=std::span(extended_chunk).first(count);
        auto other_input=std::span(other_chunk).first(count);
        auto weak_input=std::span(weak_chunk).first(count);
        require(extended_tx.read(extended_input)==count,"The two-interval source ended before the decoy splice");
        require(other_tx.read(other_input)==count&&other_rx.consume(other_input)==count,
            "Lost the independent source prefix before the splice");
        require(weak_tx.read(weak_input)==count,"Lost the weak source prefix before the splice");
        weaken(weak_input);
        require(weak_rx.consume(weak_input)==count&&weak_present.consume(with_selected_noise(input))==count,
            "Dropped a weak-continuation prefix before the splice");
        if(sent+count>flat_prefix_first) {
            const auto first=std::max(sent,flat_prefix_first);
            std::ranges::copy(other_input.subspan(first-sent),flat_prefix.begin()+(first-flat_prefix_first));
        }
        if(sent<terminal_start) {
            const auto prefix=std::min<std::uint64_t>(count,terminal_start-sent);
            require(std::ranges::equal(input.first(prefix),extended_input.first(prefix)),
                "The two sources did not share the same addressed opening and first interval");
        }
        require(rx.consume(input)==count&&flat_other.consume(input)==count&&interrupted.consume(input)==count&&
            background.consume(with_background(input))==count,
            "Dropped single-group FSK source samples");
        require(continuing.consume(input)==count&&resuming.consume(input)==count&&inconclusive.consume(input)==count&&
            other_present.consume(input)==count,
            "Dropped the shared prefix and its valid terminal");
        if(sent<lost_marker_end&&sent+count>lost_marker_start) {
            std::ranges::copy(input,partial_marker.begin());
            const auto first=std::max(sent,lost_marker_start)-sent;
            const auto last=std::min(sent+count,lost_marker_end)-sent;
            std::ranges::fill(std::span(partial_marker).subspan(first,last-first),0.F);
            require(missed_marker.consume(std::span(partial_marker).first(count))==count,
                "Capture stopped during the erased marker");
        } else {
            require(missed_marker.consume(input)==count,"Capture stopped after the erased marker");
        }
        if(sent+count>terminal_start) {
            const auto prefix=sent<terminal_start?terminal_start-sent:0;
            std::ranges::fill(input.subspan(prefix),0.F);
        }
        require(no_terminal.consume(input)==count,"Stopped before scoring the missing terminal");
        sent+=count;
    }
    require(tx.finished()&&sent==emitted&&verified==10&&other_verified==1&&weak_verified==1&&rx.progress().acquired&&
        !rx.progress().physical_complete,"Source accounting or completion before observed quiet");
    require(gap_intervals==1&&missed_marker.progress().failure.empty()&&missed_marker.progress().last_present_signal&&
        missed_marker.progress().last_present_signal->first>lost_marker_end,
        "The receiver did not reacquire DATA after a missed cadence marker");

    // The short burst's terminal replaced the longer burst's same-slot
    // timing word. The next 256 cells contain real DATA before a new marker.
    constexpr auto following_data=bank::single_data_cells*bank::cell_samples;
    constexpr auto next_marker_end=following_data+bank::single_marker_cells*bank::cell_samples;
    const auto quiet_start=preroll+emitted;
    constexpr auto continuation_window=7U*bank::audio_rate;
    static_assert(continuation_window>=6U*bank::audio_rate&&continuation_window<following_data,
        "Continuing DATA must cover six seconds and end before the next marker at 16.384 seconds");
    for(unsigned observed=0;observed<continuation_window;) {
        const auto count=std::min(extended_chunk.size(),std::size_t{continuation_window-observed});
        auto data=std::span(extended_chunk).first(count);
        require(extended_tx.read(data)==count&&continuing.consume(data)==count&&resuming.consume(data)==count&&
            inconclusive.consume(data)==count&&
            !continuing.progress().physical_complete&&!resuming.progress().physical_complete,
            "Single-group FSK completed within addressed DATA before the next marker");
        observed+=count;
    }
    require(extended_reads==2&&continuing.progress().acquired&&continuing.progress().intervals==1&&
        continuing.progress().failure.empty()&&!continuing.physical_completion_input_tick(),
        "The decoy terminal did not leave an incomplete observed burst before the next marker");
    continuing.finish();
    require(!continuing.progress().physical_complete&&!continuing.physical_completion_input_tick(),
        "EOF within the continued DATA completed single-group FSK");

    // Let the second receiver observe the true next timing word and enough
    // DATA for its decoded cadence to prove that the receiver resumed.
    constexpr auto resumed_window=next_marker_end+following_data+bank::cell_samples;
    for(unsigned observed=continuation_window;observed<resumed_window;) {
        const auto count=std::min(extended_chunk.size(),std::size_t{resumed_window-observed});
        auto data=std::span(extended_chunk).first(count);
        require(extended_tx.read(data)==count&&resuming.consume(data)==count&&!resuming.progress().physical_complete,
            "Single-group FSK completed while the genuine next marker and DATA arrived");
        if(inconclusive.progress().failure.empty()) {
            // Twelve erased timing symbols defeat the first positive fold,
            // while the remaining addressed observations still support lock.
            constexpr auto erased_end=following_data+12U*bank::cell_samples;
            for(unsigned i=0;i<count;++i) {
                const auto at=observed+i;
                partial_marker[i]=at>=following_data&&at<erased_end?0.F:data[i];
            }
            (void)inconclusive.consume(std::span(partial_marker).first(count));
            require(!inconclusive.progress().physical_complete,
                "A failed positive marker test was counted as statistical absence");
        }
        observed+=count;
    }
    const auto resumed_data=resuming.progress().last_present_signal;
    require(resuming.progress().failure.empty()&&resuming.progress().intervals==1&&
        resumed_data&&resumed_data->first>=quiet_start+next_marker_end-bank::observation_samples,
        "The verified next marker did not resume reception of the following DATA");
    resuming.finish();
    require(!resuming.physical_completion_input_tick(),"EOF after resumed DATA credited physical completion");
    inconclusive.finish();
    require(inconclusive.progress().failure=="Fast single-group FSK continuation confidence is inconclusive"&&
        !inconclusive.physical_completion_input_tick(),"Partially verified continuation did not remain incomplete");

    chunk.fill(0.F);
    std::size_t quiet=0;
    const auto linger=end_silence_samples(selected);
    require(linger==26U*bank::audio_rate,"The transmitted tail does not cover the next full marker");

    // A separately addressed stream at the same physical timing can fail
    // the selected stream's marker check while its own receiver stays locked.
    require(flat_other.consume(flat_prefix)==flat_prefix.size(),"Dropped the shifted foreign waveform before its DATA");
    std::uint64_t other_samples=0;
    while(const auto count=other_tx.read(other_chunk)) {
        const auto data=std::span(other_chunk).first(count);
        require(other_rx.consume(data)==count,"The independent receiver stopped during native DATA");
        auto weak_data=std::span(weak_chunk).first(count);
        require(weak_tx.read(weak_data)==count,"The weak source ended within the independent DATA");
        weaken(weak_data);
        require(weak_rx.consume(weak_data)==count,"The weak independent receiver stopped during native DATA");
        if(other_samples<linger&&other_present.progress().failure.empty()) {
            const auto offered=std::min<std::uint64_t>(count,linger-other_samples);
            (void)other_present.consume(data.first(offered));
            require(!other_present.progress().physical_complete,
                "Single-group FSK completed while a different-nonce stream was still lockable");
        }
        // The same noisy 0.012-gain samples must demonstrate independent
        // lock and also keep the selected receiver from crediting absence.
        if(other_samples<linger&&weak_present.progress().failure.empty()) {
            const auto offered=std::min<std::uint64_t>(count,linger-other_samples);
            (void)weak_present.consume(weak_data.first(offered));
            require(!weak_present.progress().physical_complete,
                "Single-group FSK completed while below-veto different-nonce DATA was still lockable");
        }
        const auto flat_offered=linger-flat_prefix.size();
        if(other_samples<flat_offered&&flat_other.progress().failure.empty()) {
            const auto offered=std::min<std::uint64_t>(count,flat_offered-other_samples);
            (void)flat_other.consume(data.first(offered));
            require(!flat_other.progress().physical_complete,
                "Single-group FSK completed inside a constant-tone DATA group");
        }
        other_samples+=count;
    }
    require(other_verified==2&&weak_verified==2&&other_samples>=linger&&other_rx.progress().last_present_signal&&
        other_rx.progress().last_present_signal->first>quiet_start+next_marker_end,
        "The independent native receiver did not demonstrate continuing lock");
    other_present.finish();
    require(other_present.progress().intervals==1&&!other_present.physical_completion_input_tick()&&
        other_present.progress().failure=="Fast single-group FSK continuing activity remains unclassified",
        "The independent transmission was counted as physical absence after its addressed marker missed");
    weak_present.finish();
    require(weak_present.progress().intervals==1&&!weak_present.physical_completion_input_tick()&&
        weak_present.progress().failure=="Fast single-group FSK continuing activity remains unclassified",
        "The weak independent transmission was counted as physical absence after its addressed marker missed");
    flat_other.finish();
    require(flat_other.progress().intervals==1&&!flat_other.physical_completion_input_tick()&&
        flat_other.progress().failure=="Fast single-group FSK continuing activity remains unclassified",
        "A locally stationary DATA group was counted as physical absence after its addressed marker missed");

    constexpr auto interference_start=4U*bank::audio_rate;
    constexpr auto interference_end=interference_start+bank::audio_rate/10;
    const auto ambient_omega=2.*std::numbers::pi*occupied_lower_hz(selected)/bank::audio_rate;
    while(quiet<linger) {
        const auto count=std::min<std::uint64_t>(chunk.size(),linger-quiet);
        const auto silence=std::span(chunk).first(count);
        std::ranges::fill(silence,0.F);
        if(!rx.progress().physical_complete)(void)rx.consume(silence);
        (void)no_terminal.consume(silence);
        if(!background.progress().physical_complete)(void)background.consume(with_background(silence));
        for(unsigned i=0;i<count;++i)
            if(quiet+i>=interference_start&&quiet+i<interference_end)
                silence[i]=static_cast<float>(selected.amplitude*std::sin(ambient_omega*(quiet+i)));
        if(!interrupted.progress().physical_complete)(void)interrupted.consume(silence);
        quiet+=count;
        if(quiet<next_marker_end-bank::observation_samples)
            require(!rx.progress().physical_complete&&!background.progress().physical_complete&&
                !interrupted.progress().physical_complete,"Incomplete next marker completed single-group FSK");
    }
    for(auto* observer:{&rx,&no_terminal,&background,&interrupted})observer->finish();
    const auto end=rx.physical_completion_input_tick();
    require(end&&*end>=quiet_start+next_marker_end-bank::observation_samples&&rx.progress().physical_complete,
        "Single-group FSK failed to complete after scoring the next marker");
    require(!no_terminal.progress().physical_complete&&!no_terminal.physical_completion_input_tick()&&
        no_terminal.progress().failure.empty(),"Missing terminal did not leave reception pending");
    require(background.progress().physical_complete&&background.physical_completion_input_tick()&&
        *background.physical_completion_input_tick()>=quiet_start+next_marker_end-bank::observation_samples,
        "A calibrated nonzero background prevented physical completion");
    require(interrupted.progress().physical_complete&&interrupted.physical_completion_input_tick()==end,
        "A brief tone without the addressed timing word changed the completion endpoint");
    std::cout<<"Fast single-group binary FSK passed fixed geometry, exact DATA, and lock observation controls\n";
    return 0;
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
