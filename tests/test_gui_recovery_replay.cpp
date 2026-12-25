#include "legacy_recordings.hpp"
#include "datapump/legacy/ft4_recovery.hpp"
#include "datapump/modem.hpp"
#include "datapump/resampler.hpp"
#include "datapump/satellite/catalog.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
void check(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}
std::vector<float> radio_slot(const char* file) {
    const auto root=std::filesystem::path(__FILE__).parent_path().parent_path();
    std::ifstream input(root/"_ref/satellite/Astra-6.3/measurements"/file,std::ios::binary);
    const auto wav=datapump::modem::read_wav(input,1024*1024);
    check(wav.sample_rate==12000&&wav.samples.size()==90000,"missing IC-7100 slot");
    datapump::audio::Resampler converter(wav.sample_rate,8000);
    std::span<const float> source(wav.samples);
    std::array<float,4096> block;
    std::vector<float> pcm;
    while(!converter.finished()) {
        const auto n=converter.process(source,block,true);
        check(n.consumed||n.produced||converter.finished(),"stalled replay resampler");
        source=source.subspan(n.consumed);
        pcm.insert(pcm.end(),block.begin(),block.begin()+n.produced);
    }
    return pcm;
}
unsigned target(int norad) {
    const auto modes=datapump::satellite::catalog();
    for(unsigned i=0;i<modes.size();++i)if(modes[i].norad==norad)return i;
    throw std::runtime_error("Missing replay target");
}
using datapump::legacy::Ft4Evidence;
using datapump::legacy::Ft4Recovery;
std::vector<Ft4Evidence> replay(Ft4Recovery& receiver,int norad,double utc,double dial,
                                std::span<const float> pcm) {
    check(pcm.size()==60000,"expected a single 7.5 s slot");
    auto hits=receiver.analyze(pcm,utc,dial,target(norad));
    std::erase_if(hits,[](const auto& hit){return hit.message.empty();});
    for(const auto& h:hits)
        std::cout<<"NORAD "<<norad<<" start "<<h.utc-utc<<" s audio "<<h.rf_hz-dial<<" Hz slope "
                 <<h.drift_hz_s<<" Hz/s DATA "<<h.symbols<<" "<<h.message<<'\n';
    return hits;
}
void blind_slot(int norad,const char* file,double utc,double dial,std::string_view expected,
                double midpoint,double tone,double drift) {
    // Each raw slot starts cold. No dechirp, tone hint, added samples or
    // sender identity reaches the receiver. Score against the field notes
    // only afterwards, at the midpoint of the 105-symbol waveform.
    Ft4Recovery receiver;
    const auto hits=replay(receiver,norad,utc,dial,radio_slot(file));
    check(hits.size()==1&&hits.front().message==expected,"missing, duplicate or wrong IC-7100 decode");
    const auto& hit=hits.front();
    constexpr double half=105*.048/2;
    check(hit.observations==1&&std::abs(hit.utc-utc+half-midpoint)<.15&&
          std::abs(hit.rf_hz-dial+half*hit.drift_hz_s-tone)<10&&
          std::abs(hit.drift_hz_s-drift)<3,"incorrect blind FT4 timing, frequency or slope");
}
void highland() {
    // Unlike the raw Texas slots, these SDR files already have a downlink
    // correction. Supply their virtual dial (rs44-highland-reception.md).
    // Preserve receiver history across the 7.5 s gap between recordings.
    Ft4Recovery receiver;
    constexpr double dial=435609300.;
    const auto first=replay(receiver,44909,1798036132.5,dial,
                           legacy_test::fixture("ft4-highland-261223_142852.s16le",32768.));
    const auto later=replay(receiver,44909,1798036147.5,dial,
                           legacy_test::fixture("ft4-highland-261223_142907.s16le",32768.));
    constexpr auto cq="CQ KD2YIB FN22";
    check(first.size()==2&&std::ranges::count(first,cq,&Ft4Evidence::message)==1&&
          std::ranges::count(first,"WB0WQS NF3R +15",&Ft4Evidence::message)==1,
          "overlapping Highland callers lost or duplicated");
    // The signoff can fall below this blind search's sensitivity. A
    // stronger implementation may recover it, but must never replay +15.
    check(std::ranges::count(later,cq,&Ft4Evidence::message)==1&&later.size()<=2&&
          std::ranges::all_of(later,[&](const auto& h) {
              return h.message==cq||h.message=="WB0WQS NF3R RR73";
          }),"missing Highland CQ or spurious repeated text");
}
}

int main() {
    // Fixed physical USB dials and UTC from rs44-live-reception.md and
    // jo97-live-reception.md. Both retained IC-7100 recordings are raw.
    blind_slot(44909,"261221_044800.wav",1797828480.,435609227.,"CQ WM6Y DM13",2.984,1024,-15.);
    blind_slot(43803,"261221_032322.wav",1797823402.5,145852297.,"CQ AI4LL EM97",3.831,2117,-10.7);
    highland();
}
