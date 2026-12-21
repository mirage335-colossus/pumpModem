// Retrospective FT4 replay with dated public orbital elements.
// Run from the repository root after building the native libraries.
/*
c++ -std=c++20 -O2 -Wall -Wextra -Werror -Iinclude \
  _ref/satellite/Astra-6.3/calculations/ft-epoch-replay.cpp -Lbuild/dev \
  -Wl,--start-group -ldatapump_satellite -ldatapump_legacy \
  -ldatapump_legacy_ftx -ldatapump_legacy_sqi -ldatapump \
  -ldatapump_background_noise -ldatapump_local_access -ldatapump_sqisign_i \
  build/dev/third_party/xz/liblzma.a -Wl,--end-group -lcrypto \
  -o /tmp/ft-epoch-replay
/tmp/ft-epoch-replay _ref/satellite/Astra-6.3/measurements/261221_044800.wav \
  _ref/satellite/Astra-6.3/measurements/261221_032322.wav > /tmp/ft-epoch-replay.csv
*/
//
// The recordings remain at their original dial settings. Decode columns
// replay the original audio with each predicted slope. The USB columns
// separately estimate whether the original signal would have remained in
// the passband if the dial had shifted by the old minus reference prediction.
// This is a geometric counterfactual, not a re-filtered RF recording.
// No absolute receiver calibration was available. To avoid publishing a home location,
// the public Cedar Park preset at sea level is used for every row.
#include "datapump/satellite/detector.hpp"
#include "age-stress.hpp"
#include "datapump/satellite/orbit.hpp"
#include "datapump/satellite/places.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace datapump::satellite;
namespace {
constexpr double c=299792.458;
struct Elements {const char* name; const char* epoch; const char* source; const char* l1; const char* l2;};
// Public TLE snapshots. Live source pages can change. The reference
// elements are those used by the original recording reports.
constexpr std::array rs_elements{
    Elements{"reference","26354.85551647","https://www.amsat.org/tle/current/nasabare.txt",
        "1 44909U 19096E   26354.85551647  .00000034  00000-0  82694-4 0  9992","2 44909  82.5202 215.6597 0218417  68.0069 294.4082 12.79750881326226"},
    Elements{"satnogs_350","26350.16475411","https://db.satnogs.org/satellite/44909/",
        "1 44909U 19096E   26350.16475411  .00000017  00000-0  14595-4 0  9992","2 44909  82.5208 218.7758 0218467  78.9258 283.6326 12.79750808325623"},
    Elements{"satcat_337","26337.10869384","https://www.satcat.com/sats/44909",
        "1 44909U 19096E   26337.10869384  .00000010  00000-0 -12529-4 0  9996","2 44909  82.5220 227.4481 0218420 109.3137 253.1725 12.79750360323953"},
    Elements{"satnogs_322","26322.25431494","https://db.satnogs.org/satellite/UFYD-5782-6372-2920-6054/",
        "1 44909U 19096E   26322.25431494  .00000011  00000-0 -63713-5 0  9996","2 44909  82.5224 237.3147 0218052 143.9044 217.7005 12.79749986322057"},
};
constexpr std::array jo_elements{
    Elements{"reference","26354.41881063","https://www.amsat.org/tle/current/nasabare.txt",
        "1 43803U 18099AX  26354.41881063  .00007959  00000-0  20451-3 0  9991","2 43803  97.3908  58.4078 0004220 336.2762  23.8289 15.39557772442222"},
    Elements{"satnogs_351","26351.62394442","https://db.satnogs.org/satellite/43803/",
        "1 43803U 18099AX  26351.62394442  .00010113  00000-0  25960-3 0  9997","2 43803  97.3904  55.5864 0004563 347.8511  12.2624 15.39509084441798"},
    Elements{"watchsat_352","26352.14392634","https://www.watchsat.live/sat/43803",
        "1 43803U 18099AX  26352.14392634  .00009063  00000+0  23282-3 0  9992","2 43803  97.3906  56.1111 0004518 345.9128  14.1991 15.39519233441879"},
    Elements{"satcat_319","26319.95900291","https://www.satcat.com/sats/43803",
        "1 43803U 18099AX  26319.95900291  .00020436  00000-0  54021-3 0  9991","2 43803  97.3941  23.6525 0006576  87.7427 272.4571 15.38427785436927"},
};
void require(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}
std::uint32_t le(const unsigned char* p,int n) {
    std::uint32_t v=0;
    for(int i=0;i<n;++i)v|=std::uint32_t(p[i])<<(8*i);
    return v;
}
void checksum(std::string_view line) {
    require(line.size()==69&&line[68]>='0'&&line[68]<='9',"invalid TLE size");
    int sum=0;
    for(char ch:line.substr(0,68)) {
        if(ch=='-')++sum;
        else if(ch>='0'&&ch<='9')sum+=ch-'0';
    }
    require(sum%10==line[68]-'0',"invalid TLE checksum");
}
std::vector<float> read_wav(const char* path) {
    std::ifstream in(path,std::ios::binary);
    std::array<unsigned char,44> h{};
    require(bool(in.read(reinterpret_cast<char*>(h.data()),h.size())),"short WAV header");
    require(std::string(reinterpret_cast<char*>(h.data()),4)=="RIFF"&&
            std::string(reinterpret_cast<char*>(h.data()+8),8)=="WAVEfmt "&&
            le(h.data()+16,4)==16&&le(h.data()+20,2)==1&&
            le(h.data()+22,2)==1&&le(h.data()+24,4)==12000&&
            le(h.data()+34,2)==16&&std::string(reinterpret_cast<char*>(h.data()+36),4)=="data"&&
            le(h.data()+40,4)==180000,"unexpected WAV format");
    std::vector<unsigned char> b(180000);
    require(bool(in.read(reinterpret_cast<char*>(b.data()),b.size())),"short WAV");
    std::vector<float> out(90000);
    for(std::size_t i=0;i<out.size();++i)
        out[i]=static_cast<std::int16_t>(le(b.data()+2*i,2))/32768.f;
    return out;
}
Position position(const Orbit& o,double utc,Site site) {
    const auto p=o.at(utc,site);
    require(bool(p),"propagation failed");
    return *p;
}
double rate(const Orbit& o,double utc,Site site,double hz) {
    // Centered 4-second difference matches the approximate FT4 tracking span.
    return -hz*(position(o,utc+2,site).range_rate_km_s-
                position(o,utc-2,site).range_rate_km_s)/(4*c);
}
struct Fixture {
    const char* name;
    double start,dial,lowest,down;
    int norad;
    std::span<const Elements> sets;
};
// The dial and approximate lowest tone are the retained reports' midpoint
// values. RS-44's audio was close to the filter edge in its first slot.
const std::array fixtures{
    Fixture{"RS-44",1797828480.,435609227.,1024.,435611509.,44909,rs_elements},
    Fixture{"JO-97",1797823402.5,145852297.,2116.029,145856560.,43803,jo_elements}
};
struct Result {
    unsigned count=0,tracked=0;
    std::string text;
    double tone=0,drift=0;
};
Result decode(const std::vector<float>& audio,double start,double slope) {
    Detector d;
    Result result;
    for(std::size_t i=0;i<audio.size();i+=6000) {
        const auto block=std::span<const float>(audio).subspan(i,6000);
        for(const auto& e:d.push(block,12000,start+double(i)/12000.,slope)) {
            if(e.kind!=Detection::ft4)continue;
            ++result.count;
            if(e.track)++result.tracked;
            result.text=e.text;result.tone=e.audio_hz;
            result.drift=e.track?e.track->drift_hz_s:0;
        }
    }
    return result;
}
void run(const Fixture& f,const char* path,Site site) {
    const auto audio=read_wav(path);
    for(const auto& e:f.sets) {
        checksum(e.l1);checksum(e.l2);
    }
    const Orbit reference(f.sets.front().l1,f.sets.front().l2);
    require(reference.norad()==f.norad,"reference ID mismatch");
    const double mid=f.start+3.75;
    const auto p=position(reference,mid,site);
    const double reference_rate=rate(reference,mid,site,f.down);
    const auto raw=decode(audio,f.start,0);
    const auto row=[&](const Elements& e,bool uncorrected) {
        const Orbit o(e.l1,e.l2);
        require(o.norad()==f.norad,"historical ID mismatch");
        require(o.epoch_utc()<mid,"future TLE");
        const auto q=position(o,mid,site);
        const double slope=uncorrected?0:rate(o,mid,site,f.down);
        const double dial_delta=uncorrected?0:-f.down*(q.range_rate_km_s-p.range_rate_km_s)/c;
        // Shift the reported reference audio frequency by the difference in
        // predicted Doppler. Include the full FT4 tone span and the reference
        // predicted drift over the slot as a conservative approximate envelope.
        const double tone=f.lowest-dial_delta;
        const double drift_span=3.75*std::abs(reference_rate);
        const double low=tone-drift_span,high=tone+62.5+drift_span;
        const bool fits=low>=300&&high<=2700;
        const auto decoded=uncorrected?raw:decode(audio,f.start,slope);
        require(decoded.count<=1,"multiple FT4 messages in one fixture");
        if(uncorrected) {
            require(decoded.count==(f.norad==44909?0u:1u),"uncorrected fixture changed");
            if(decoded.count)require(decoded.text=="CQ AI4LL EM97","uncorrected text changed");
        } else if(&e==&f.sets.front()) {
            require(decoded.count==1&&decoded.text==(f.norad==44909?"CQ WM6Y DM13":"CQ AI4LL EM97"),
                    "reference fixture changed");
        }
        require(decoded.text.find(',')==std::string::npos,"unexpected CSV text");
        std::cout<<f.name<<','<<(uncorrected?"uncompensated":e.name)<<','
                 <<(uncorrected?"NA":e.epoch)<<','
                 <<(uncorrected?0:(mid-o.epoch_utc())/86400.)<<','
                 <<q.elevation_deg<<','<<slope<<','<<dial_delta<<','
                 <<low<<','<<high<<','<<(fits?1:0)<<','<<decoded.count<<','
                 <<decoded.tracked<<','<<(decoded.text.empty()?"NA":decoded.text)<<',';
        if(decoded.count)std::cout<<decoded.tone;else std::cout<<"NA";
        std::cout<<',';
        if(decoded.tracked)std::cout<<decoded.drift;else std::cout<<"NA";
        if(uncorrected)std::cout<<",NA,NA,NA,NA,NA,NA,NA";
        else report_stress(std::cout,o,reference,mid,site,f.down);
        std::cout<<'\n';
    };
    row(f.sets.front(),true);
    for(const auto& e:f.sets)row(e,false);
}
}
int main(int argc,char** argv) try {
    require(argc==3,"usage: ft-epoch-replay rs44.wav jo97.wav");
    Site site{};
    bool found=false;
    for(const auto& p:satellite_places)if(p.name=="Cedar Park TX"){site=p.site;found=true;}
    require(found,"public preset not found");
    std::cout<<std::fixed<<std::setprecision(3)
        <<"satellite,model,tle_epoch,age_days,elevation_deg,slope_hz_s,dial_delta_hz,"
          "audio_low_hz,audio_high_hz,usb_envelope_fits,ft4_count,track_count,text,"
          "decoded_audio_hz,decoded_drift_hz_s"<<stress_columns<<'\n';
    run(fixtures[0],argv[1],site);
    run(fixtures[1],argv[2],site);
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
