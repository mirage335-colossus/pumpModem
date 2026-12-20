#include "datapump/satellite/detector.hpp"
#include "datapump/legacy/ftx.hpp"
#include <ft8/decode.h>
#include <ft8/encode.h>
#include <ft8/message.h>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <filesystem>
#include <fstream>
#include <numbers>
#include <random>
#include <stdexcept>
#include <vector>

using namespace datapump;
namespace {
void check(bool ok,const char* message) {if(!ok)throw std::runtime_error(message);}

void sync_tile_boundary() {
    // Only the first FT8 sync symbol is visible. Offset 640 occupies the
    // last legal eight-tone window, in a separate one-bin search tile.
    std::uint8_t mag[648]{};
    ftx_waterfall_t wf{1,1,648,1,1,mag,648,FTX_PROTOCOL_FT8};
    ftx_candidate_t peaks[2]{};
    mag[3]=200;mag[643]=255;
    check(ftx_find_candidates_range(&wf,2,peaks,200,0,1)==2&&
          peaks[0].freq_offset==640&&peaks[0].score==255&&
          peaks[1].freq_offset==0&&peaks[1].score==200,"partial sync group or last tile dropped");
    mag[643]=200;
    check(ftx_find_candidates_range(&wf,1,peaks,200,0,1)==1&&peaks[0].freq_offset==0,
          "sync search tie order changed between tiles");
}

// Independent continuous-phase FSK stimulus, with a known linear Doppler
// ramp. The encoder supplies the actual CRC and FEC symbols. Rectangular
// symbol frequency pulses make this a DSP test, not a channel qualification.
std::vector<float> signal(bool ft4,int fs,double slope,const char* message="CQ K1ABC FN42",bool free_text=false) {
    ftx_message_t msg{};
    check((free_text?ftx_message_encode_free(&msg,message):ftx_message_encode(&msg,nullptr,message))==FTX_MESSAGE_RC_OK,"encode");
    std::vector<std::uint8_t> tones(ft4?105:79);
    if(ft4)ft4_encode(msg.payload,tones.data());else ft8_encode(msg.payload,tones.data());
    const int period=ft4?fs*48/1000:fs*160/1000;
    const int start=fs, duration=period*static_cast<int>(tones.size());
    std::vector<float> pcm(static_cast<std::size_t>(start+duration+3*fs));
    std::mt19937 rng(183);std::normal_distribution<float> noise(0,.015f);
    for(auto& v:pcm)v=noise(rng);
    double phase=.4;
    for(int n=0;n<duration;++n) {
        const double t=double(start+n)/fs;
        const double f=1200+slope*t+tones[static_cast<std::size_t>(n/period)]*(ft4?20.8333333333:6.25);
        pcm[static_cast<std::size_t>(start+n)]+=.5f*static_cast<float>(std::sin(phase));
        phase=std::remainder(phase+2*std::numbers::pi*f/fs,2*std::numbers::pi);
    }
    return pcm;
}
void decode(bool ft4,int fs,double slope,const char* message="CQ K1ABC FN42",bool free_text=false,bool expect_grid=true) {
    const auto pcm=signal(ft4,fs,slope,message,free_text);
    satellite::Detector detector;
    std::vector<satellite::Detection> events;
    constexpr double epoch=1800000000.;
    for(std::size_t i=0;i<pcm.size();) {
        auto count=std::min<std::size_t>(997,pcm.size()-i);
        auto next=detector.push(std::span<const float>(pcm).subspan(i,count),fs,epoch+double(i)/fs,slope);
        events.insert(events.end(),next.begin(),next.end());i+=count;
    }
    const auto kind=ft4?satellite::Detection::ft4:satellite::Detection::ft8;
    auto it=std::find_if(events.begin(),events.end(),[&](auto e){return e.kind==kind;});
    check(it!=events.end(),"FT decode missing");
    double midpoint=1+(ft4?5.04:12.64)/2;
    check(std::abs(it->utc-(epoch+midpoint))<.35,"FT timestamp is not waveform midpoint");
    check(std::abs(it->audio_hz-(1200+slope*midpoint))<15,"FT audio frequency not restored");
    check(std::isnan(it->snr_db),"FT SNR must remain unknown");
    check(it->qth.has_value()==expect_grid,"incorrect FT grid presence");
    if(expect_grid)check(std::abs(it->qth->latitude_deg-42.5)<1e-9 &&
                         std::abs(it->qth->longitude_deg+71)<1e-9,"incorrect FT grid center");
}
void virtual_dial() {
    const auto pcm=signal(true,48000,2);
    satellite::Detector detector;
    constexpr double epoch=1800000000.;
    std::vector<satellite::Detection> events;
    for(std::size_t i=0;i<pcm.size();) {
        auto count=std::min<std::size_t>(733,pcm.size()-i);
        double elapsed=double(i)/48000;
        auto next=detector.push(std::span<const float>(pcm).subspan(i,count),48000,epoch+elapsed,
                                12,150+10*elapsed,10);
        events.insert(events.end(),next.begin(),next.end());i+=count;
    }
    auto it=std::find_if(events.begin(),events.end(),[](auto e){return e.kind==satellite::Detection::ft4;});
    check(it!=events.end(),"affine virtual dial FT4 decode missing");
    check(std::abs(it->audio_hz-(1350+12*(1+5.04/2)))<15,"virtual audio frequency incorrect");
}
void power_and_reset() {
    satellite::Detector detector;
    constexpr int fs=48000;constexpr double epoch=1800000000.;
    std::vector<float> pcm(fs);
    std::mt19937 rng(15);std::normal_distribution<float> noise(0,.03f);
    for(int n=0;n<fs;++n)pcm[n]=noise(rng)+.2f*static_cast<float>(std::sin(2*std::numbers::pi*1000*n/fs));
    auto out=detector.push(pcm,fs,epoch,0);
    auto it=std::find_if(out.begin(),out.end(),[](auto e){return e.kind==satellite::Detection::power&&std::abs(e.audio_hz-1000)<10;});
    check(it!=out.end(),"persistent spectral peak missing");
    check(it->snr_db>10&&it->utc>epoch&&it->utc<epoch+1&&!it->qth,"power evidence metadata");
    std::fill(pcm.begin(),pcm.end(),0);
    out=detector.push(pcm,fs,epoch+5,0);
    check(out.empty(),"silence after discontinuity produced evidence");
    check(detector.push(pcm,1000,epoch+6,0).empty(),"invalid sample rate accepted");
}
void spectrum_history() {
    satellite::Detector detector;
    constexpr int fs=8000;
    constexpr double epoch=1800000000.;
    std::vector<float> pcm(14*fs);
    std::mt19937 rng(25);
    std::normal_distribution<float> noise(0,.02f);
    for(std::size_t i=0;i<pcm.size();++i) {
        const double f=i<pcm.size()/2?1000.:2000.;
        pcm[i]=noise(rng)+.3f*static_cast<float>(std::sin(2*std::numbers::pi*f*i/fs));
    }
    detector.push(pcm,fs,epoch,0);
    auto rows=detector.take_spectrum();
    check(rows.size()==satellite::spectrum_history_rows,"spectrum history not bounded");
    auto peak=[](const auto& row) {
        return double(std::max_element(row.begin(),row.end())-row.begin()+39)*fs/1024;
    };
    check(std::abs(peak(rows.front())-1000)<10&&std::abs(peak(rows.back())-2000)<10,
          "spectrum row frequency or time order");
    check(*std::max_element(rows.back().begin(),rows.back().end())>180,"spectrum scale");
    check(detector.take_spectrum().empty(),"spectrum drain");
    detector.push(std::span<const float>(pcm).first(fs),fs,epoch+20,0);
    detector.reset();
    check(detector.take_spectrum().empty(),"spectrum reset");
    detector.push(std::span<const float>(pcm).first(fs),fs,epoch+30,0);
    std::fill(pcm.begin(),pcm.end(),0);
    detector.push(std::span<const float>(pcm).first(fs),fs,epoch+40,0);
    rows=detector.take_spectrum();
    check(!rows.empty()&&rows.size()<10&&rows.back()==satellite::SpectrumRow{},"spectrum gap reset");
}
void independent_capture(bool ft4) {
    const auto name=ft4?"ft4-wsjtx-000000_000002.s16le":"ft8-wsjtx-210703_133430.s16le";
    std::ifstream input(std::filesystem::path(__FILE__).parent_path()/"fixtures"/"legacy"/name,std::ios::binary);
    check(bool(input),"independent capture unavailable");
    std::vector<float> pcm;
    char pair[2];
    while(input.read(pair,2)) {
        auto value=static_cast<std::uint16_t>(static_cast<unsigned char>(pair[0]))|
                   static_cast<std::uint16_t>(static_cast<unsigned char>(pair[1])<<8);
        pcm.push_back(static_cast<std::int16_t>(value)/32768.f);
    }
    pcm.resize(pcm.size()+3*8000);
    satellite::Detector detector;
    int hits=0;
    for(std::size_t i=0;i<pcm.size();) {
        auto n=std::min<std::size_t>(1021,pcm.size()-i);
        for(auto event:detector.push(std::span<const float>(pcm).subspan(i,n),8000,1800000000.+double(i)/8000,0))
            if(event.kind==(ft4?satellite::Detection::ft4:satellite::Detection::ft8))++hits;
        i+=n;
    }
    check(hits>=3,"independent WSJT-X capture lost FT decodes");
}
void bank_rollover() {
    auto burst=signal(true,8000,0);
    std::vector<float> pcm(29*8000);
    pcm.insert(pcm.end(),burst.begin(),burst.end());
    satellite::Detector detector;
    int hits=0;
    for(std::size_t i=0;i<pcm.size();) {
        auto n=std::min<std::size_t>(1277,pcm.size()-i);
        for(auto event:detector.push(std::span<const float>(pcm).subspan(i,n),8000,1800000000.+double(i)/8000,0))
            if(event.kind==satellite::Detection::ft4) {
                check(std::abs(event.utc-(1800000000.+29+1+5.04/2))<.35,"rollover timestamp");
                ++hits;
            }
        i+=n;
    }
    check(hits==1,"bank rollover missed or duplicated a burst");
}
void timed_api() {
    const auto pcm=signal(true,8000,0);
    int count=0;
    legacy::FtxBrowser browser(false,[&](legacy::Config config,std::string_view text,std::int64_t start) {
        if(config.mode!=legacy::Mode::ft4||text!="CQ K1ABC FN42")return;
        check(std::abs(start-8000)<384,"timed API start is not waveform start");
        ++count;
    });
    browser.push(pcm);
    check(count==1,"timed API did not report exactly one burst");
    browser.reset();browser.push(pcm);
    check(count==2,"timed API reset did not restart sample clock");
}
}
int main() {
    try {
        sync_tile_boundary();power_and_reset();spectrum_history();timed_api();decode(true,48000,-12);decode(false,8000,8);
        decode(true,8000,0,"CQ K1ABC FN42",true,false); // Free text can resemble a standard grid.
        decode(false,8000,0,"K1ABC W9XYZ RR73",false,false);
        decode(true,8000,0,"K1ABC W9XYZ -12",false,false);
        virtual_dial();independent_capture(true);independent_capture(false);bank_rollover();
        std::cout<<"satellite detector checks passed\n";
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
