#include "fast_test_key.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/simulation.hpp"
#include "datapump/resampler.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string_view>

using namespace datapump;
using namespace datapump::fast;
namespace {
constexpr std::uint64_t fixture_epoch=0x7472616e73666572ULL;
void require(bool condition,const char* message) {if(!condition)throw std::runtime_error(message);}
Crypto key(unsigned offset=0) {return fast_test::sequence_key(offset);}
Bytes fixture(std::size_t count) {
    Bytes source(count);std::mt19937 rng(7194);
    for(auto& byte:source)byte=static_cast<std::uint8_t>(rng());
    if(!source.empty())source.back()=0;
    return source;
}
std::vector<float> waveform(const Profile& p,const Bytes& source,std::size_t chunk=319) {
    std::size_t offset=0;
    auto encoder=fast::testing::deterministic_encoder(p,key(),[&](std::span<std::uint8_t> out) {
        const auto count=std::min({out.size(),source.size()-offset,std::size_t{37}});
        std::copy_n(source.begin()+static_cast<std::ptrdiff_t>(offset),count,out.begin());offset+=count;return count;
    },5731);
    Transmitter tx(p,[&](std::span<std::uint8_t> out){return encoder.next_interval(out);},{},{key(),fixture_epoch});
    std::vector<float> output,block(chunk);
    while(!tx.finished()) {
        const auto count=tx.read(block);output.insert(output.end(),block.begin(),block.begin()+static_cast<std::ptrdiff_t>(count));
    }
    require(encoder.source_bytes()==source.size(),"fragmented source reader changed source size");
    return output;
}
std::vector<float> convert(std::span<const float> pcm,unsigned from,unsigned to) {
    audio::Resampler converter(from,to);std::vector<float> result;std::array<float,977> buffer{};std::size_t offset=0;
    while(!converter.finished()) {
        const auto count=std::min<std::size_t>(613,pcm.size()-offset);
        const auto progress=converter.process(pcm.subspan(offset,count),buffer,offset+count==pcm.size());
        offset+=progress.consumed;
        result.insert(result.end(),buffer.begin(),buffer.begin()+static_cast<std::ptrdiff_t>(progress.produced));
    }
    return result;
}
struct Result {DecodeSnapshot codec;ModemProgress modem;Bytes bytes;};
Result receive(Profile p,std::span<const float> pcm,double tail=1,unsigned key_offset=0) {
    StreamDecoder decoder(p,key(key_offset),16*1024*1024);
    Receiver rx(p,[&](std::span<const float> soft){decoder.push_interval(soft);},{},{},{},
        ReceiverInputModel::unknown,{key(key_offset),fixture_epoch});
    std::array<float,197> leading{};rx.push(std::span<const float>(leading).first(73));
    for(std::size_t at=0;at<pcm.size();at+=197)rx.push(pcm.subspan(at,std::min(std::size_t{197},pcm.size()-at)));
    require(!decoder.snapshot().complete && !decoder.result(),"authenticated groups exposed file before physical end");
    std::size_t silence=static_cast<std::size_t>(p.sample_rate*tail);
    while(silence) {const auto n=std::min(silence,leading.size());rx.push(std::span<const float>(leading).first(n));silence-=n;}
    rx.finish();decoder.finish(rx.progress().physical_complete);
    return {decoder.snapshot(),rx.progress(),decoder.result()?Bytes(decoder.result()->bytes().begin(),decoder.result()->bytes().end()):Bytes{}};
}
}
int main() {try {
    const auto source=fixture(733);
    auto profile=capacity_profile(Channel::wire);
    profile.interleave_depth=1;
    const auto pcm=waveform(profile,source);
    const auto estimate=estimate_transmission(profile,true,source.size());
    require(pcm.size()+end_silence_samples(profile)==estimate.samples,
        "capacity waveform length differs from its local airtime estimate");
    const auto received=receive(profile,pcm);
    require(received.modem.physical_complete&&received.codec.complete&&received.bytes==source,
        "current capacity profile failed sampled file roundtrip");
    const auto terminal_start=simulation_source_data_end_sample(profile,estimate.intervals);
    require(terminal_start<pcm.size(),"sampled file fixture unexpectedly has no terminal");
    const auto pending=receive(profile,std::span(pcm).first(terminal_start),0);
    require(pending.modem.acquired&&!pending.modem.physical_complete&&!pending.codec.complete&&pending.bytes.empty(),
        "transport EOF without a terminal completed a capacity transfer");
    const auto wrong_key=receive(profile,pcm,1,1);
    require(!wrong_key.modem.acquired&&!wrong_key.modem.physical_complete&&!wrong_key.codec.complete&&wrong_key.bytes.empty(),
        "wrong key exposed capacity source bytes");
    std::cout<<"Fast sampled capacity-file regression passed\n";return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}}
