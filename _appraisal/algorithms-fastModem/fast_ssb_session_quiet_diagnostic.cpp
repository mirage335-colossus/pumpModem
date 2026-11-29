// Temporary bounded diagnosis of the existing encrypted SSB Session settings.
// Uses the same canonical assembly; a fresh encryption nonce means this is
// not a byte-matched replay of the original Session failure.
#include "datapump/fast/codec.hpp"
#include "datapump/fast/compression.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/simulation.hpp"
#include "fast/ssb_receiver.hpp"
#include "fast_test_key.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <stop_token>
#include <string>
#include <thread>

using namespace datapump;
using namespace datapump::fast;

int main() try {
    const auto p=profile(Channel::ssb);
    const auto key=fast_test::key(Bytes(32,0x64));
    const std::string text="Encrypted Fast simulation\nExact bytes";
    SimulationSettings settings;settings.seed=702;
    const auto declared=channel_assumptions(settings);
    auto prepared=prepare_xz_source(byte_source(Bytes(text.begin(),text.end())));
    StreamEncoder encoder(p,key,byte_source(std::move(prepared.encoded)),SourceEncoding::xz);
    Transmitter tx(p,[&](std::span<std::uint8_t> bits){return encoder.next_interval(bits);});
    StreamDecoder decoder(p,key,256ULL*1024*1024,SourceEncoding::xz);
    std::stop_source cancel;
    std::jthread watchdog([&](std::stop_token stop) {
        const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(60);
        while(!stop.stop_requested()&&std::chrono::steady_clock::now()<until)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        if(!stop.stop_requested())cancel.request_stop();
    });
    Receiver rx(p,[&](std::span<const float> bits,bool feedback){return decoder.push_interval(bits,feedback);},
        {},{},cancel.get_token(),declared);
    SimulationChannel channel(p,settings,[&](std::span<std::complex<float>> out){return tx.read_analytic(out);});
    const auto report=[&](const char* stage) {
        const auto* ssb=detail::ReceiverDiagnostics::ssb(rx);
        const auto& state=rx.progress();
        std::cout<<"stage="<<stage<<" backend="<<rx.backend_name()<<" acquired="<<state.acquired
            <<" physical_complete="<<state.physical_complete<<" source="<<channel.report().source_samples
            <<" output="<<channel.report().output_samples<<" quiet_start="
            <<channel.report().quiet_start_sample.value_or(0)<<" tail_budget="<<end_silence_samples(p)
            <<" stop="<<cancel.stop_requested();
        if(ssb) {
            const auto& q=ssb->quiet_progress();const auto& m=ssb->model_progress();
            std::cout<<" consumed="<<ssb->consumed_input_samples()<<" quiet_longest="<<q.longest_quiet_ticks
                <<" absent="<<q.absent.units<<" present="<<q.present.units
                <<" nodetection="<<q.no_detection.units<<" unscored="<<q.unscored.units
                <<" timing_tests="<<q.public_timing_tests<<" timing_updates="<<q.public_timing_updates
                <<" family_tests="<<q.timing_family_tests<<" family_blocks="<<q.timing_family_blocks
                <<" family_unscored="<<q.timing_family_unscored<<" marker_tests="<<q.joint_marker_tests
                <<" marker_nulls="<<q.joint_marker_nulls<<" eligible="<<q.quiet_eligible_after_tick.value_or(0)
                <<" local_eligible="<<m.local_eligible<<" local_tested="<<m.local_tested
                <<" local_selected="<<(m.selected==detail::SsbReceiverModel::local_fir);
            if(q.current_quiet_run)std::cout<<" quiet_first="<<q.current_quiet_run->first
                <<" quiet_past="<<q.current_quiet_run->past_last;
            if(q.pending_observation)std::cout<<" pending_first="<<q.pending_observation->first
                <<" pending_past="<<q.pending_observation->past_last;
        }
        std::cout<<std::endl;
    };
    std::array<float,1024> block{};bool quiet_reported=false,audio_limit=false;
    while(!cancel.stop_requested()&&!rx.progress().physical_complete) {
        const auto remaining=60ULL*p.sample_rate-channel.report().output_samples;
        if(!remaining) {audio_limit=true;break;}
        const auto count=channel.read(std::span<float>(block).first(std::min<std::uint64_t>(block.size(),remaining)));
        if(!count)break;
        (void)rx.consume(std::span<const float>(block).first(count));
        if(channel.report().quiet_start_sample&&!quiet_reported) {report("quiet_start");quiet_reported=true;}
    }
    report(audio_limit?"audio_limit":"end");watchdog.request_stop();watchdog.join();
    rx.finish();decoder.finish(rx.progress().physical_complete&&!cancel.stop_requested());
    const auto state=decoder.snapshot();
    std::cout<<"codec_complete="<<state.complete<<" authenticated="<<state.authenticated
        <<" intervals="<<state.intervals<<" failed_cycles="<<state.failed_cycles
        <<" status="<<state.status<<std::endl;
    return state.complete&&state.authenticated?0:2;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
