#include "legacy_pcsk_fixture.hpp"
#include "datapump/legacy/pcsk.hpp"
#include <iostream>

using datapump::legacy::PcskDecoder;
namespace {
using namespace pcsk_fixture;
struct Result {std::int64_t utc;std::uint64_t sample;};
std::vector<Result> decode(std::span<const float> pcm,double carrier=1000) {
    std::vector<Result> result;
    PcskDecoder decoder([&](double hz,datapump::legacy::TimeSource source,std::int64_t utc,std::uint64_t sample) {
        require(hz==carrier&&source==datapump::legacy::TimeSource::pcsk,"Wrong PCSK source");result.push_back({utc,sample});
    },carrier);
    for(std::size_t at=0;at<pcm.size();) {
        const auto n=std::min<std::size_t>(317+(at%91),pcm.size()-at);
        decoder.push(pcm.subspan(at,n));at+=n;
    }
    return result;
}
void positives() {
    for(const auto offset:{-17.3,-2.3,0.,3.7,16.7})for(const bool reverse:{false,true}) {
        const auto pcm=signal(1000+offset,1.871,reverse?std::numbers::pi/4:std::numbers::pi/5,reverse);
        const auto out=decode(pcm);
        require(out.size()==2,"PCSK did not confirm three consecutive frames");
        for(unsigned i=0;i<out.size();++i) {
            require(out[i].utc==epoch+3000*(i+1),"PCSK UTC changed or used TZ offset");
            const auto anchor=2713+(i+1)*24000+16*160+4000;
            require(std::abs(static_cast<std::int64_t>(out[i].sample)-anchor)<=48,"PCSK marker sample anchor differs by more than 6 ms");
        }
    }
    auto pcm=signal(1000,.4,std::numbers::pi/4);
    const auto joined=decode(std::span(pcm).subspan(9000));
    require(joined.size()==1&&joined.front().utc==epoch+6000,"PCSK late acquisition failed");
    const auto sparse=decode(signal(1000,2.1,std::numbers::pi/5,false,false,false,false,2,60));
    require(sparse.size()==1&&sparse.front().utc==epoch+60000,"PCSK minute-slot calendar confirmation failed");
}
void negatives() {
    require(decode(signal(1000,.7,std::numbers::pi/4,false,true)).empty(),"Bad CRC accepted");
    require(decode(signal(1000,.7,std::numbers::pi/4,false,false,true)).empty(),"Bad parity accepted");
    require(decode(signal(1000,.7,std::numbers::pi/4,false,false,false,true,2)).empty(),"Inconsistent calendar accepted");
    require(decode(signal(1000,.7,std::numbers::pi/4,false,false,false,false,1)).empty(),"Single frame accepted");
    require(decode(signal(1000,.7,std::numbers::pi/4,false,false,false,false,3,3,0x70)).empty(),"Non-time packet accepted");
    const auto single=signal(1000,.7,std::numbers::pi/4,false,false,false,false,1);
    std::vector<float> repeated;
    for(unsigned i=0;i<3;++i)repeated.insert(repeated.end(),single.begin(),single.begin()+24000);
    require(decode(repeated).empty(),"Repeated timestamp accepted as advancing time");
    std::vector<float> tone(8000*9);
    std::mt19937 rng(9013);std::normal_distribution<float> noise(0,.15);
    for(unsigned i=0;i<tone.size();++i)tone[i]=.5f*std::cos(2*std::numbers::pi*1000*i/8000.);
    require(decode(tone).empty(),"Unmodulated carrier accepted");
    for(auto& v:tone)v=noise(rng);
    require(decode(tone).empty(),"Noise accepted");
    auto interrupted=signal(1000,.7,std::numbers::pi/4,false,false,false,false,2);
    interrupted[24500]=std::numeric_limits<float>::quiet_NaN();
    require(decode(interrupted).empty(),"Time accepted across discontinuity");
    bool threw=false;try {PcskDecoder invalid({},10);}catch(const std::invalid_argument&){threw=true;}
    require(threw,"Invalid beat accepted");
}
}
int main() {try {positives();negatives();std::cout<<"PCSK225 phase, CRC, parity, UTC and sample-anchor checks passed\n";}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
