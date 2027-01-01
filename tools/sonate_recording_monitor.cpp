// Linux field check for the archived 2027-01-01 Round Rock pass.
// See _ref/satellites/SONATE-2/20270101-1105/replay/README.md for the link
// command. Substitute only sound-card input and the test process's UTC.
#include "gui/tunnel/session.hpp"
#include "datapump/audio.hpp"
#include "../tests/tunnel_sonate_recording_input.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <charconv>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <thread>

namespace {
using namespace datapump;
namespace fs=std::filesystem;
using Steady=std::chrono::steady_clock;
using System=std::chrono::system_clock;
constexpr unsigned rate=sonate_capture::rate,chunk=960;
constexpr std::size_t length=sonate_capture::pass_samples;
constexpr std::size_t continued_length=length+8*rate;
constexpr double opening=sonate_capture::opening;
constexpr double pre_origin=1798801092.819916487;
constexpr double full_origin=sonate_capture::nm_origin;
constexpr auto device="Alamogordo offline headset";
static_assert(std::endian::native==std::endian::little&&sizeof(float)==4);

float soundcard(float x) {
    return std::clamp(std::round(x*8192.f),-32768.f,32767.f)/32768.f;
}

template<class T>
T number(std::string_view text) {
    if(text.starts_with('+'))text.remove_prefix(1);
    T value{};
    const auto end=text.data()+text.size();
    const auto result=std::from_chars(text.data(),end,value);
    if(result.ec!=std::errc{}||result.ptr!=end||!std::isfinite(value))
        throw std::runtime_error("expected numeric noise dB and unsigned seed");
    return value;
}

// Keep sample order, first UTC and block boundaries from each experiment.
// The external projector supplies only FM discriminator samples, never bits.
void prepare(const fs::path& src,const fs::path& folder,std::string_view kind,
             double noise_db=14.,unsigned seed=7112) {
    const bool weak=kind=="weak-if";
    const bool fm=kind=="fm"||kind=="pre-fm",full_if=kind=="if"||weak;
    if(!fm&&!full_if&&kind!="pre-if")throw std::runtime_error("unknown conversion");
    std::ifstream pcm;
    std::vector<std::int16_t> input;
    std::vector<float> impaired;
    const double origin=full_if?full_origin:pre_origin;
    const auto first=weak?std::size_t(std::llround((opening-origin)*rate)):
                          std::size_t(std::ceil((opening-origin)*rate));
    const auto size=weak?continued_length:fm||full_if?length:length-1;
    if(fm) {
        if(fs::file_size(src)!=length/4*sizeof(float))throw std::runtime_error("expected 384 s at 12 kHz");
        pcm.open(src,std::ios::binary);
    } else {
        input=matrix_field::read_adpcm(src);
        if(input.size()!=42110900||first+size>input.size())throw std::runtime_error("wrong recording length");
        if(weak) {
            const auto raw=std::span(input).subspan(first,size);
            impaired=sonate_capture::prepare(raw.first(length),noise_db,seed,false,false,0.,false,
                                             raw.subspan(length));
            float peak=0.f;
            for(float& x:impaired) {
                x*=1.f/16.f;
                peak=std::max(peak,std::abs(x));
            }
            if(peak>1.f)throw std::runtime_error("weak IF exceeds full scale at fixed 1/16 gain");
            std::cout<<"weak-if first_sample="<<first<<" pass_samples="<<length
                     <<" continuation_samples="<<size-length<<" added_noise_db="<<noise_db
                     <<" seed="<<seed<<" gain=0.0625 peak="<<peak<<'\n';
        }
    }
    if(!fs::create_directory(folder))throw std::runtime_error("use a fresh output directory");
    std::ofstream raw(folder/"capture.f32le",std::ios::binary),map(folder/"capture.tsv");
    map<<"seq\tutc\tdial_hz\tmode\tdiscontinuity\tsample_offset\tsamples";
    if(full_if)map<<"\tstart_hz\tend_hz\tview_utc\tview_samples\tview_offset_hz\tview_start_hz\tview_end_hz";
    map<<'\n';
    std::array<float,rate> out;
    const auto step=full_if&&!weak?rate:chunk;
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
        } else if(weak) {
            std::copy_n(impaired.data()+i,n,out.data());
        } else {
            for(std::size_t j=0;j<n;++j)out[j]=input[first+i+j]/32768.f;
        }
        raw.write(reinterpret_cast<const char*>(out.data()),std::streamsize(n*sizeof(float)));
        const auto utc=fm||weak?opening+double(i)/rate:origin+double(first+i)/rate;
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
std::atomic<std::size_t> queue_peak{};
std::atomic<std::size_t> continuation_peak{};
std::stop_source halt;
struct Expected {
    bool message=false;
    double utc=0.;
    bool authenticated=false;
    std::array<std::uint8_t,5> bytes{};
};
std::optional<Expected> expected;
std::atomic<unsigned> deliveries{};
std::atomic<bool> matched_delivery{};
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
        const auto backlog=at-consumed.load();
        peak=std::max(peak,backlog);
        queue_peak.store(peak);
        if(at>length)continuation_peak.store(std::max(continuation_peak.load(),backlog));
        if(!submit(std::span<const float>(block.data(),n)))return;
    }
    std::cout<<"input complete, queue high water (incl. callback)="<<peak<<" samples, clipped="<<clipped
             <<" max_pacing_lateness_s="<<late<<std::endl;
    while(!stop.stop_requested())std::this_thread::sleep_for(std::chrono::milliseconds(5));
}

int main(int argc,char** argv) try {
    if(argc==7&&std::string_view(argv[1])=="prepare"&&std::string_view(argv[2])=="weak-if") {
        prepare(argv[3],argv[4],argv[2],number<double>(argv[5]),number<unsigned>(argv[6]));
        return 0;
    }
    if(argc==5&&std::string_view(argv[1])=="prepare") {
        prepare(argv[3],argv[4],argv[2]);
        return 0;
    }
    const bool weak=argc>1&&std::string_view(argv[1])=="weak-if";
    if((argc!=3&&argc!=4&&argc!=7)||
       (!weak&&std::string_view(argv[1])!="fm"&&std::string_view(argv[1])!="pre-if"))
        throw std::runtime_error("prepare fm|pre-fm|if|pre-if INPUT NEW_DIR, prepare weak-if INPUT NEW_DIR [DB SEED], "
                                 "or fm|pre-if|weak-if capture.f32le [--expect-none | --expect UTC AUTH HEX]");
    if(argc>3) {
        const std::string_view flag=argv[3];
        if(flag=="--expect-none"&&argc==4)expected=Expected{};
        else if(flag=="--expect"&&argc==7) {
            Expected wanted;
            wanted.message=true;
            wanted.utc=std::stod(argv[4]);
            const std::string_view auth=argv[5],hex=argv[6];
            if(!std::isfinite(wanted.utc)||auth!="0"||hex.size()!=10)
                throw std::runtime_error("expected unsigned 5-byte fixture message");
            for(unsigned i=0;i<wanted.bytes.size();++i) {
                const auto nibble=[](char c)->unsigned {
                    if(c>='0'&&c<='9')return unsigned(c-'0');
                    if(c>='a'&&c<='f')return unsigned(c-'a'+10);
                    throw std::runtime_error("expected lowercase hexadecimal bytes");
                };
                wanted.bytes[i]=std::uint8_t((nibble(hex[2*i])<<4)|nibble(hex[2*i+1]));
            }
            expected=wanted;
        } else throw std::runtime_error("use --expect-none or --expect UTC AUTH HEX");
    }
    fm_input=std::string_view(argv[1])=="fm";
    audio_path=argv[2];
    samples=weak?continued_length:fm_input?length:length-1;
    if(fs::file_size(audio_path)!=samples*sizeof(float))throw std::runtime_error("wrong PCM length");
    if(!fm_input&&!weak)epoch=pre_origin+std::ceil((opening-pre_origin)*rate)/rate;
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
        ++deliveries;
        bool matches=false;
        if(expected&&expected->message)
            matches=message.utc==expected->utc&&message.authenticated==expected->authenticated&&
                    std::ranges::equal(message.bytes,expected->bytes);
        matched_delivery.store(matches);
        std::cout<<"DELIVERY wall="<<elapsed()<<" audio="<<double(consumed.load())/rate<<" utc="<<message.utc
                 <<" authenticated="<<message.authenticated<<" bytes=";
        for(auto c:message.bytes)std::cout<<unsigned(c)<<',';
        std::cout<<" expected_match="<<matches<<std::endl;
    };
    tunnel_ui::run(job,memory,hw,e,halt.get_token());
    const auto read=submitted.load(),used=consumed.load();
    const auto count=deliveries.load();
    std::cout<<"elapsed="<<elapsed()<<" samples_read="<<read<<" samples_consumed="<<used
             <<" deliveries="<<count<<" queue_high_water_samples="<<queue_peak.load();
    if(weak)std::cout<<" continuation_queue_high_water_samples="<<continuation_peak.load();
    if(expected)std::cout<<" expected="<<(expected->message?"one matching message":"no message")
                         <<" accepted="<<(expected->message?(count==1&&matched_delivery.load()):(count==0))
                         <<" queue_below_4s="<<(queue_peak.load()<4*rate);
    std::cout<<std::endl;
    if(used!=samples||read!=samples)return 3;
    if(expected&&queue_peak.load()>=4*rate)return 5;
    if(expected&&(expected->message?(count!=1||!matched_delivery.load()):(count!=0)))return 4;
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 2;
}
