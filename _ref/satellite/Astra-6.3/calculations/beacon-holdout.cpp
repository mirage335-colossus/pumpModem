// Chronological tuning experiment on the two retained LASARsat audio excerpts.
// Build against the production satellite library. No radio or network access.
// The independent measurement stream is extracted once using the unshifted
// prediction. Neither holdout samples nor their scores enter BeaconTrack.
// The gate and strongest-per-second selection are conditional on the original
// prediction. They are not independent spacecraft identification or truth.
/* Build from the repository root with the same native libraries as
   test_satellite_detector, for example
   c++ -std=c++20 -O2 -Wall -Wextra -Werror -Iinclude \
     _ref/satellite/Astra-6.3/calculations/beacon-holdout.cpp -Lbuild/dev \
     -Wl,--start-group -ldatapump_satellite -ldatapump_legacy \
     -ldatapump_legacy_ftx -ldatapump_legacy_sqi -ldatapump \
     -ldatapump_background_noise -ldatapump_local_access -ldatapump_sqisign_i \
     build/dev/third_party/xz/liblzma.a -Wl,--end-group -lcrypto \
     -o /tmp/beacon-holdout
   /tmp/beacon-holdout _ref/satellite/Astra-6.3/measurements/261221_042424.wav \
     _ref/satellite/Astra-6.3/measurements/261221_060243.wav
*/
#include "datapump/satellite/beacon_history.hpp"
#include "datapump/satellite/detector.hpp"
#include "datapump/satellite/orbit.hpp"
#include "datapump/satellite/recovery.hpp"
#include "datapump/satellite/places.hpp"
#include "lasarsat-dials.hpp"
#include "age-stress.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

using namespace datapump::satellite;
using namespace lasarsat_replay;
namespace {
// Earlier public element sets used only for retrospective predictions.
// The original radio recording and its dial commands remain unchanged.
struct Elements {const char* epoch;const char* line1;const char* line2;};
constexpr std::array historical{
    Elements{"26353.17844063",
        "1 62391U 24247Q   26353.17844063  .00034249  00000-0  39351-3 0  9998",
        "2 62391  44.9696 292.4179 0007946 113.4857 246.6874 15.61446649112074"},
    Elements{"26350.23543742",
        "1 62391U 24247Q   26350.23543742  .00050874  00000-0  58631-3 0  9996",
        "2 62391  44.9702 309.3338 0007739  91.5795 268.5987 15.61206588111617"},
    Elements{"26345.05182377",
        "1 62391U 24247Q   26345.05182377  .00061147  00000-0  71847-3 0  9992",
        "2 62391  44.9710 339.1078 0007958  50.1803 309.9792 15.60630457110801"},
    Elements{"26343.06743024",
        "1 62391U 24247Q   26343.06743024  .00065137  00000-0  77211-3 0  9997",
        "2 62391  44.9709 350.4994 0008226  34.6591 325.4839 15.60374420110497"},
    Elements{"26334.22957153",
        "1 62391U 24247Q   26334.22957153  .00045126  00000-0  56055-3 0  9994",
        "2 62391  44.9704  41.1746 0009524 334.2045  25.8374 15.59275621109119"},
    Elements{"26330.25717157",
        "1 62391U 24247Q   26330.25717157  .00036221  00000-0  45761-3 0  9999",
        "2 62391  44.9705  63.9290 0009694 309.6550  50.3489 15.58918589108497"}
};
void require(bool ok,const char* why) {if(!ok)throw std::runtime_error(why);}
std::uint32_t little(const unsigned char* p,int n) {
    std::uint32_t x=0;
    for(int i=0;i<n;++i)x|=std::uint32_t(p[i])<<(8*i);
    return x;
}
double dial_at(std::span<const Dial> d,double t) {
    double value=d.front().hz;
    for(auto step:d)if(t>=step.utc)value=step.hz;
    return value;
}
double prediction(const Orbit& orbit,Site site,double t,double shift) {
    const auto p=adjusted_position(orbit,t,site,{shift,0,t});
    require(bool(p),"propagation failed");
    return fc*(1-p->range_rate_km_s/c);
}
struct Peak {double utc,rf,db;};
std::vector<Peak> measure(const char* path,std::span<const Dial> dials,
                          const Orbit& orbit,Site site,double shift) {
    std::ifstream in(path,std::ios::binary);
    std::array<unsigned char,44> h{};
    require(bool(in.read(reinterpret_cast<char*>(h.data()),h.size())),"short WAV");
    require(std::string(reinterpret_cast<char*>(h.data()),4)=="RIFF"&&
            std::string(reinterpret_cast<char*>(h.data()+8),8)=="WAVEfmt "&&
            little(h.data()+16,4)==16&&little(h.data()+20,2)==1&&
            little(h.data()+22,2)==1&&little(h.data()+24,4)==8000&&
            little(h.data()+34,2)==16&&
            std::string(reinterpret_cast<char*>(h.data()+36),4)=="data"&&
            little(h.data()+40,4)==400000,"unexpected WAV layout");
    std::vector<unsigned char> bytes(400000);
    require(bool(in.read(reinterpret_cast<char*>(bytes.data()),bytes.size())),"short samples");
    Detector detector;
    // One strongest in-window peak per UTC second. A separate acquisition
    // run uses each candidate's prediction for both slope and search gate.
    std::array<std::optional<Peak>,25> best{};
    for(int n=0;n<250;++n) {
        const double t=dials.front().utc+n*.1;
        const double dial=dial_at(dials,t);
        // Exclude a block straddling a radio step and the filter settling
        // neighborhood. Reset at steps, as in the production receiver.
        if(dial_at(dials,t-.20)!=dial || dial_at(dials,t+.1)!=dial) {
            detector.reset();continue;
        }
        std::array<float,800> audio{};
        for(int j=0;j<800;++j)
            audio[j]=static_cast<std::int16_t>(little(bytes.data()+2*(n*800+j),2))/32768.f;
        const double slope=prediction(orbit,site,t+.5,shift)-prediction(orbit,site,t-.5,shift);
        for(const auto& e:detector.push(audio,8000,t,slope)) {
            if(e.kind!=Detection::power || dial_at(dials,e.utc)!=dial)continue;
            const double rf=dial+e.audio_hz;
            const double predicted=prediction(orbit,site,e.utc,shift);
            if(std::abs(rf-predicted)>500)continue;
            const int second=static_cast<int>(std::floor(e.utc-dials.front().utc));
            if(second<0||second>=25)continue;
            auto& p=best[second];
            if(!p||e.snr_db>p->db)p=Peak{e.utc,rf,e.snr_db};
        }
    }
    std::vector<Peak> result;
    for(auto p:best)if(p)result.push_back(*p);
    return result;
}
std::optional<double> train_bias(const std::vector<Peak>& train,
                                  const Orbit& orbit,Site site,double shift) {
    BeaconTrack track;
    for(const auto& p:train)
        track.observe(p.utc,p.rf,prediction(orbit,site,p.utc,shift));
    return track.bias(train.empty()?0:train.back().utc);
}
// Reproduce sparse storage and restart on the same receiver. Nonzero
// artificial phase probes do not have a corresponding stored TLE.
std::vector<BeaconSample> archive(const std::vector<Peak>& train,const Orbit& orbit,Site site) {
    BeaconTrack track;
    Recovery history;
    for(const auto& p:train) {
        if(track.observe(p.utc,p.rf,prediction(orbit,site,p.utc,0))!=BeaconTrack::Motion::moving)continue;
        if(auto first=track.onset())history.seed(orbit,site,fc,first->first,first->second);
        history.seed(orbit,site,fc,p.utc,p.rf);
    }
    std::vector<BeaconSample> out;
    for(auto [t,rf]:history.samples())out.push_back({fc,t,rf,1});
    return out;
}
double rms(const std::vector<Peak>& test,const Orbit& orbit,Site site,
           double shift,double bias=0) {
    double squared=0;
    for(const auto& p:test) {
        const double error=p.rf-prediction(orbit,site,p.utc,shift)-bias;
        squared+=error*error;
    }
    return test.empty()?std::numeric_limits<double>::quiet_NaN():std::sqrt(squared/test.size());
}
unsigned common_peaks(const std::vector<Peak>& reference,const std::vector<Peak>& candidate,
                      double start) {
    unsigned count=0;
    for(const auto& r:reference) {
        for(const auto& p:candidate) {
            if(std::floor(r.utc-start)==std::floor(p.utc-start)&&std::abs(r.rf-p.rf)<=12.) {
                ++count;break;
            }
        }
    }
    return count;
}
struct Geometry {double midpoint_elevation;unsigned in_band=0,visible_in_band=0;};
Geometry geometry(const std::vector<Peak>& peaks,const Orbit& orbit,Site site,
                  double shift,double midpoint) {
    const auto position=[&](double utc) {
        const auto p=adjusted_position(orbit,utc,site,{shift,0,utc});
        require(bool(p),"geometry propagation failed");
        return *p;
    };
    Geometry result{position(midpoint).elevation_deg};
    for(const auto& peak:peaks) {
        const auto p=position(peak.utc);
        // A geometric USB dial puts the predicted carrier at 1550 Hz.
        const double audio=peak.rf-(fc*(1-p.range_rate_km_s/c)-1550.);
        if(audio>=300&&audio<=2700) {
            ++result.in_band;
            if(p.elevation_deg>0)++result.visible_in_band;
        }
    }
    return result;
}
void run(const char* early_wav,const char* later_wav,
         const std::vector<Peak>& train,const std::vector<Peak>& test,
         const Orbit& orbit,Site site,double shift,const char* epoch) {
    const auto acquired_train=measure(early_wav,early,orbit,site,shift);
    const auto acquired_test=measure(later_wav,later,orbit,site,shift);
    const auto offline_bias=train_bias(train,orbit,site,shift);
    const auto acquired_bias=train_bias(acquired_train,orbit,site,shift);
    // Both biases are scored on the SAME later reference peaks. Later
    // acquired peaks measure support only and never enter either fit.
    const auto number=[](std::optional<double> v) {
        if(v)std::cout<<*v;else std::cout<<"NA";
    };
    const auto score=[&](std::optional<double> b)->std::optional<double> {
        if(!b||test.empty())return {};
        return rms(test,orbit,site,shift,*b);
    };
    const auto eg=geometry(train,orbit,site,shift,first+12.5);
    const auto lg=geometry(test,orbit,site,shift,second+12.5);
    std::cout<<epoch<<','<<(first-orbit.epoch_utc())/86400.<<','<<shift<<','
        <<eg.midpoint_elevation<<','<<lg.midpoint_elevation<<','
        <<eg.in_band<<','<<lg.in_band<<','<<eg.visible_in_band<<','<<lg.visible_in_band<<','
        <<train.size()<<','<<test.size()<<',';
    number(offline_bias);std::cout<<',';
    number(rms(test,orbit,site,shift));std::cout<<',';
    number(score(offline_bias));std::cout<<','
        <<acquired_train.size()<<','<<acquired_test.size()<<','
        <<common_peaks(test,acquired_test,second)<<',';
    number(acquired_bias);std::cout<<',';
    number(score(acquired_bias));
    if(shift!=0.)std::cout<<",NA,NA,NA";
    else {
        const auto& mode=*std::ranges::find(catalog(),62391,&Mode::norad);
        const auto saved=archive(acquired_train,orbit,site);
        const auto replay=restore_beacon_track(orbit,site,mode,5,saved,1,{},second);
        std::cout<<','<<saved.size()<<',';
        number(replay.bias(second));std::cout<<',';
        number(score(replay.bias(second)));
    }
    if(shift==0.)report_stress(std::cout,orbit,Orbit(line1,line2),second+12.5,site,fc);
    else std::cout<<",NA,NA,NA,NA,NA,NA,NA";
    std::cout<<'\n';
}
}
int main(int argc,char** argv) try {
    require(argc==3||argc==5,"usage: beacon-holdout early.wav later.wav [latitude longitude]");
    Site site{};
    bool found=false;
    for(const auto& place:satellite_places)if(place.name=="Cedar Park TX") {
        site=place.site;found=true;break;
    }
    require(found,"public Cedar Park preset missing");
    if(argc==5) {
        site={std::stod(argv[3]),std::stod(argv[4]),0};
        require(std::isfinite(site.latitude_deg)&&std::isfinite(site.longitude_deg)&&
                std::abs(site.latitude_deg)<=90&&std::abs(site.longitude_deg)<=180,"invalid site");
    }
    const Orbit orbit(line1,line2);
    const auto train=measure(argv[1],early,orbit,site,0);
    const auto test=measure(argv[2],later,orbit,site,0);
    require(!train.empty()&&!test.empty(),"no gated peaks");
    std::cout<<std::fixed<<std::setprecision(2)
             <<"element_epoch,age_at_first_days,phase_shift_s,early_mid_el_deg,later_mid_el_deg,"
               "early_ref_in_band,later_ref_in_band,early_ref_visible_in_band,later_ref_visible_in_band,"
               "reference_early_peaks,reference_later_peaks,offline_bias_hz,"
               "later_raw_rms_hz,offline_corrected_rms_hz,acquired_early_peaks,"
               "acquired_later_peaks,later_common_peaks,acquired_bias_hz,acquired_corrected_rms_hz,"
               "stored_peaks,restored_bias_hz,restored_rms_hz"<<stress_columns<<'\n';
    for(double shift:{-10.,-2.,0.,2.,10.})
        run(argv[1],argv[2],train,test,orbit,site,shift,"26354.52184953");
    for(const auto& el:historical) {
        const Orbit old(el.line1,el.line2);
        run(argv[1],argv[2],train,test,old,site,0,el.epoch);
    }
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';return 1;
}
