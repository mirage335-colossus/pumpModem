// Linux field check for the archived 2027-01-01 Round Rock pass.
// See _ref/satellites/SONATE-2/20270101-1105/replay/README.md for the link
// command. Substitute only sound-card input and the test process's UTC.
#include "gui/tunnel/session.hpp"
#include "datapump/audio.hpp"
#include "../tests/matrix_field_capture.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace {
using namespace datapump;
namespace fs=std::filesystem;
using Steady=std::chrono::steady_clock;
using System=std::chrono::system_clock;
constexpr unsigned rate=48000,chunk=960;
constexpr std::size_t length=384*rate;
constexpr double opening=1798801514.;
constexpr double pre_origin=1798801092.819916487;
constexpr double full_origin=1798801092.835583448;
constexpr auto device="Alamogordo offline headset";
static_assert(std::endian::native==std::endian::little&&sizeof(float)==4);

float soundcard(float x) {
    return std::clamp(std::round(x*8192.f),-32768.f,32767.f)/32768.f;
}

// Keep sample order, first UTC and block boundaries from each experiment.
// The external projector supplies only FM discriminator samples, never bits.
void prepare(const fs::path& src,const fs::path& folder,std::string_view kind) {
    const bool fm=kind=="fm"||kind=="pre-fm",full_if=kind=="if";
    if(!fm&&!full_if&&kind!="pre-if")throw std::runtime_error("unknown conversion");
    std::ifstream pcm;
    std::vector<std::int16_t> input;
    const double origin=full_if?full_origin:pre_origin;
    const auto first=std::size_t(std::ceil((opening-origin)*rate));
    const auto size=fm||full_if?length:length-1;
    if(fm) {
        if(fs::file_size(src)!=length/4*sizeof(float))throw std::runtime_error("expected 384 s at 12 kHz");
        pcm.open(src,std::ios::binary);
    } else {
        input=matrix_field::read_adpcm(src);
        if(input.size()!=42110900||first+size>input.size())throw std::runtime_error("wrong recording length");
    }
    if(!fs::create_directory(folder))throw std::runtime_error("use a fresh output directory");
    std::ofstream raw(folder/"capture.f32le",std::ios::binary),map(folder/"capture.tsv");
    map<<"seq\tutc\tdial_hz\tmode\tdiscontinuity\tsample_offset\tsamples";
    if(full_if)map<<"\tstart_hz\tend_hz\tview_utc\tview_samples\tview_offset_hz\tview_start_hz\tview_end_hz";
    map<<'\n';
    std::array<float,rate> out;
    const auto step=full_if?rate:chunk;
    for(std::size_t i=0;i<size;i+=step) {
        const auto n=std::min<std::size_t>(step,size-i);
        if(fm) {
            std::array<float,chunk/4> block;
            if(!pcm.read(reinterpret_cast<char*>(block.data()),sizeof(block)))throw std::runtime_error("short FM input");
            for(unsigned j=0;j<chunk;++j) {
                const auto x=block[j/4];
                if(!std::isfinite(x))throw std::runtime_error("nonfinite FM input");
                out[j]=kind=="pre-fm"?soundcard(x):x;
            }
        } else {
            for(std::size_t j=0;j<n;++j)out[j]=input[first+i+j]/32768.f;
        }
        raw.write(reinterpret_cast<const char*>(out.data()),std::streamsize(n*sizeof(float)));
        const auto utc=fm?opening+double(i)/rate:origin+double(first+i)/rate;
        map<<std::setprecision(17)<<i/step+full_if<<'\t'<<utc<<'\t';
        if(full_if)map<<std::fixed<<"145815200.000\tIF";
        else map<<(fm?"145825000\tFM-D":"0\tIF");
        map<<'\t'<<(i==0)<<'\t'<<i<<'\t'<<n;
        if(full_if)map<<"\t-\t-\t-\t-\t-\t-\t-";
        map<<'\n';
    }
    raw.close();map.close();
    if(!raw||!map)throw std::runtime_error("capture output failed");
}

Steady::time_point start;
double epoch=opening;
bool fm_input;
fs::path audio_path;
std::size_t samples;
std::atomic<std::size_t> submitted{},consumed{};
std::stop_source halt;
} // namespace

extern "C" System::time_point __wrap__ZNSt6chrono3_V212system_clock3nowEv() {
    return System::time_point(std::chrono::duration_cast<System::duration>(std::chrono::duration<double>(epoch)))+
           std::chrono::duration_cast<System::duration>(Steady::now()-start);
}

// The link command takes the exact audio::capture symbol from radio.cpp.
extern "C" void recorded(unsigned,const std::string&,const audio::CaptureCallback&,std::stop_token,
                         audio::StreamFormatCallback,audio::Options) asm("__wrap_" CAPTURE_SYMBOL);
extern "C" void recorded(unsigned hz,const std::string& id,const audio::CaptureCallback& submit,
                         std::stop_token stop,audio::StreamFormatCallback format,audio::Options options) {
    if(hz!=rate||id!=device||!options.request_capture_timing||options.exclusive)
        throw std::runtime_error("unexpected capture request");
    std::ifstream in(audio_path,std::ios::binary);
    format({rate,rate,20000.,4096});
    std::array<float,chunk> block;
    std::size_t peak=0,clipped=0;
    double late=0;
    for(std::size_t at=0;at<samples&&!stop.stop_requested();) {
        const auto n=std::min(block.size(),samples-at);
        if(!in.read(reinterpret_cast<char*>(block.data()),std::streamsize(n*sizeof(float))))
            throw std::runtime_error("short capture");
        for(std::size_t i=0;i<n;++i) {
            if(!std::isfinite(block[i])||std::abs(block[i])>4.f)throw std::runtime_error("invalid sample");
            if(fm_input) {
                clipped+=std::abs(std::round(block[i]*8192.f))>32767.;
                block[i]=soundcard(block[i]);
            }
        }
        const auto due=start+std::chrono::duration_cast<Steady::duration>(std::chrono::duration<double>(double(at+n)/rate));
        std::this_thread::sleep_until(due);
        late=std::max(late,std::chrono::duration<double>(Steady::now()-due).count());
        audio::TimePrediction stamp;
        stamp.utc_seconds=epoch+double(at)/rate;
        stamp.quality=audio::TimingQuality::estimated;
        options.capture_timing(stamp);
        at+=n;
        submitted=at;
        peak=std::max(peak,at-consumed.load());
        if(!submit(std::span<const float>(block.data(),n)))return;
    }
    std::cout<<"input complete, queue high water (incl. callback)="<<peak<<" samples, clipped="<<clipped
             <<" max_pacing_lateness_s="<<late<<std::endl;
    while(!stop.stop_requested())std::this_thread::sleep_for(std::chrono::milliseconds(5));
}

int main(int argc,char** argv) try {
    if(argc==5&&std::string_view(argv[1])=="prepare") {
        prepare(argv[3],argv[4],argv[2]);
        return 0;
    }
    if(argc!=3||(std::string_view(argv[1])!="fm"&&std::string_view(argv[1])!="pre-if"))
        throw std::runtime_error("prepare fm|pre-fm|if|pre-if INPUT NEW_DIR, or fm|pre-if capture.f32le");
    fm_input=std::string_view(argv[1])=="fm";
    audio_path=argv[2];
    samples=fm_input?length:length-1;
    if(fs::file_size(audio_path)!=samples*sizeof(float))throw std::runtime_error("wrong PCM length");
    if(!fm_input)epoch=pre_origin+std::ceil((opening-pre_origin)*rate)/rate;
    using namespace gui;
    tunnel_ui::Memory memory;
    tunnel_ui::Job job;
    job.action=tunnel_ui::Action::monitor;
    auto& s=job.settings;
    s.target="sonate-2";
    s.live=s.manual=s.sonate_auto=true;
    s.wide_if=!fm_input;
    s.sonate_fm=fm_input;
    s.input_device=device;
    s.input_channels="left";
    matrix_ui::SatelliteHardware hw;
    hw.discover=[](auto,auto)->matrix_ui::Ic7100Usb {throw std::runtime_error("no hardware permitted");};
    tunnel_ui::Events e;
    start=Steady::now();
    const auto elapsed=[] {return std::chrono::duration<double>(Steady::now()-start).count();};
    std::cout<<std::setprecision(15)<<"origin="<<epoch<<" count="<<samples<<" channel="<<s.channel<<" profile=Auto"<<std::endl;
    e.status=[&](std::string status){std::cout<<elapsed()<<" s "<<status<<std::endl;};
    e.samples=[](auto block,bool sideband) {
        if(sideband==fm_input)throw std::runtime_error("mode mismatch");
        consumed+=block.size();
        if(consumed==samples)halt.request_stop();
    };
    e.received=[&](auto message) {
        std::cout<<"DELIVERY wall="<<elapsed()<<" audio="<<double(consumed.load())/rate<<" utc="<<message.utc
                 <<" authenticated="<<message.authenticated<<" bytes=";
        for(auto c:message.bytes)std::cout<<unsigned(c)<<',';
        std::cout<<std::endl;
    };
    tunnel_ui::run(job,memory,hw,e,halt.get_token());
    std::cout<<"elapsed="<<elapsed()<<" samples_read="<<submitted<<" samples_consumed="<<consumed<<std::endl;
    return consumed==samples?0:3; // Delivery is a separate observation.
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 2;
}
