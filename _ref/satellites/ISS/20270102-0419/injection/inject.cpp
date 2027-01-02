// Offline controlled ISS FM injection into an already tracked web background.
#include "gui/matrix/saved_pass.hpp"
#include "datapump/matrix/message.hpp"
#include "matrix/fm_relay.hpp"
#include "search_fft.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <sstream>
namespace fs = std::filesystem;
#include "response.inc"
using namespace datapump;
using namespace datapump::matrix;
static void check(bool ok,const char* what) { if (!ok) throw std::runtime_error(what); }
int main(int argc,char** argv) try {
    check(argc==6 || argc==7,"inject TRACKED_0_FIXTURE NEW_DIRECTORY UTC_ORDINAL OFFSET_HZ RELATIVE_DB [LINEAR_PAD]");
    const fs::path input=argv[1], output=argv[2];
    check(!fs::exists(output),"output already exists");
    const auto ordinal=std::stoull(argv[3]);
    const auto shift=std::stod(argv[4]), level=std::stod(argv[5]);
    const auto attenuation=argc==7?std::stod(argv[6]):1.;
    check(attenuation>0 && attenuation<=1.,"attenuation must be in (0,1]");
    check(ordinal>878350000 && ordinal<878353000 && std::abs(shift)<=4000. && level>=-80 && level<=30,
          "invalid injection parameters");
    auto pass=gui::matrix_ui::saved_public_pass(input);
    const auto& p=pass.calendars.front().profile;
    check(p.fm_compact && p.satellite_channel==SatelliteChannel::scheduled(25544) &&
          p.rf_shift_hz==145988350 && p.fec_channel.text()=="0" && p.mfsk_looks==2 &&
          std::abs(p.mean_word_seconds()-20.48)<1.e-6,"unexpected ISS profile");
    const UtcTime start{p.utc_opening_period()*std::int64_t(ordinal)};
    const auto utc=std::chrono::duration<double>(start.time_since_epoch()).count();
    check(utc_transmit_word_address(p,start,0)==ordinal,"ordinal is not the expected opening");
    const auto key=Crypto::amateur();
    const std::string message="ab3pi";
    const auto words=encode_message(MessageKind::text,std::vector<std::uint8_t>(message.begin(),message.end()));
    check(words.size()==1 && words[0]==1004,"unexpected transmitted word");
    matrix::detail::TransmissionWordContext context(p,key,ordinal,utc_opening_address(start,p),words);
    const auto word=context.prepare(0);
    AudioWaveform wave(p,word.schedule,word.payload,1.f,0,word.adjacent);
    constexpr std::size_t n=983040, size=1<<20, pad=(size-n)/2;
    check(wave.size_samples()==n,"unexpected DATA length");
    std::vector<float> playback(n);
    matrix::detail::FmExciter exciter(true,true);
    check(exciter.render(wave,playback,0,fm::playback_amplitude)==n,"incomplete FM render");
    // Set the optional projection FIR to Nyquist to retain the full complex
    // output of the actual relay before modeling the measured Wide IF.
    FmRelay config;
    config.ssb_half_width_hz=24000.;
    matrix::detail::FmRepeater radio(config,p,25544);
    constexpr std::size_t delay=216;
    constexpr double tau=2*std::numbers::pi, rate=48000.;
    std::vector<std::complex<float>> signal(size);
    for(std::size_t at=0;at<n+delay;++at) {
        radio.push(at<n?playback[at]:0.);
        if(at>=delay) {
            auto sample=radio.sample();
            check(std::abs(std::abs(sample)-1.)<1.e-5f,"relay all-pass check");
            signal[pad+at-delay]=sample;
        }
    }
    std::vector<float> pcm;
    std::int64_t first=-1;
    double phase=0., origin=0., end=0.;
    std::size_t covered=0;
    pass.source.read([&](const RecordedCapture& block) {
        if(block.ended)return;
        check(block.tuning && block.utc_seconds && block.tuning->satellite_if && !block.tuning->if_lsb &&
              std::abs(block.tuning->offset_hz)<1.1 && !block.discontinuity,"expected nominal continuous tracked IF");
        if(pcm.empty()) {
            origin=*block.utc_seconds;
            first=std::llround((utc-origin)*rate);
            check(first>std::int64_t(pad),"insufficient background before signal");
            end=block.tuning->satellite_pass_end_utc.value_or(0.);
            check(end>=utc+20.48,"DATA crosses pass boundary");
        }
        check(std::abs((*block.utc_seconds-origin)*rate-pcm.size())<1.,"noncontiguous clock");
        const auto base=std::int64_t(pcm.size())-first;
        for(std::size_t i=0;i<block.pcm.size();++i) {
            const auto k=base+std::int64_t(i);
            if(k<0 || k>=std::int64_t(n))continue;
            signal[pad+k]*=std::complex<float>(std::polar(1.,phase));
            phase+=(tau/rate)*(shift+block.tuning->offset_hz+block.tuning->rate_hz_s*(i+.5)/rate);
            ++covered;
        }
        pcm.insert(pcm.end(),block.pcm.begin(),block.pcm.end());
    },{});
    check(covered==n && pcm.size()>=std::size_t(first)+n+pad,"insufficient signal context");
    const MeasuredResponse response("_ref/interference_distortion-matrixModem/measurements/cedar-park-hf-20261229/if/IF-response.csv");
    namespace fft=datapump::modem::detail::search_fft;
    fft::FloatPlan plan(size);
    fft::fft(signal,false,plan);
    for(std::size_t j=0;j<size;++j) {
        const auto f=(j<=size/2?double(j):double(j)-size)*rate/size;
        signal[j]*=float(response.voltage(f));
    }
    fft::fft(signal,true,plan);
    double bg=0, add=0, peak=0.;
    for(std::size_t i=0;i<n;++i)bg+=double(pcm[first+i])*pcm[first+i];
    const double rms=std::sqrt(bg/n), gain=std::sqrt(2.)*rms*std::pow(10.,level/20.);
    check(std::isfinite(rms) && rms>0,"silent or invalid background");
    for(std::size_t j=0;j<size;++j) {
        const auto value=signal[j];
        const double x=gain*(j%4==0 ? value.real():j%4==1 ? -value.imag():j%4==2 ? -value.real():value.imag());
        if(j>=pad && j<pad+n)add+=x*x;
        pcm[first-pad+j]+=float(x);
    }
    // A fixed common pad reserves headroom. It cannot change the ratio
    // between injected signal and captured background. Never clip samples.
    for(auto& y:pcm) {
        y*=float(attenuation);
        check(std::isfinite(y),"nonfinite sample");
        peak=std::max(peak,std::abs(double(y)));
    }
    check(peak<=1.,"would clip the web background");
    static_assert(std::endian::native==std::endian::little && sizeof(float)==4);
    check(fs::create_directory(output),"cannot create output");
    for(const auto file:{"capture.tsv","session.txt"})fs::copy_file(input/file,output/file);
    std::ofstream audio(output/"capture.f32le",std::ios::binary);
    audio.write(reinterpret_cast<const char*>(pcm.data()),pcm.size()*sizeof(float));
    audio.close();check(bool(audio),"audio write failed");
    std::ostringstream summary;
    summary<<std::setprecision(16)<<"SYNTHETIC_INJECTION_ONLY source="<<input<<" ordinal="<<ordinal
           <<" payload="<<words[0]<<" start_utc="<<utc<<" first_sample="<<first
           <<" duration_s=20.48 pass_end_utc="<<end<<" offset_hz="<<shift
           <<" uplink_cn0_db_hz="<<config.uplink_cn0_db_hz<<" seed=25544"
           <<" requested_db="<<level<<" linear_pad="<<attenuation
           <<" bg_rms="<<attenuation*rms<<" injected_rms="<<attenuation*std::sqrt(add/n)
           <<" realized_db="<<10*std::log10(add/bg)<<" peak="<<peak<<'\n';
    std::ofstream label(output/"SYNTHETIC.txt");
    label<<summary.str();label.close();check(bool(label),"label write failed");
    std::cout<<summary.str();
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n';return 1; }
