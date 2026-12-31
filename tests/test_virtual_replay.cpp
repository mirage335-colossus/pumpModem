#include "datapump/if_projector.hpp"
#include "datapump/legacy/ftx.hpp"
#include "datapump/virtual_radio/archive.hpp"
#include "datapump/virtual_radio/flac.hpp"
#include "datapump/virtual_radio/replay.hpp"
#include "datapump/virtual_radio/scene.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <numbers>
#include <string>
#include <vector>

using namespace datapump::virtual_radio;
namespace {
void require(bool value,const char* why) {
    if(!value)throw std::runtime_error(why);
}
std::filesystem::path executable_directory() {
#if defined(__linux__)
    return std::filesystem::read_symlink("/proc/self/exe").parent_path();
#else
    return std::filesystem::current_path();
#endif
}
double amplitude(const Samples& samples,double hz) {
    std::complex<double> sum{};
    for(std::size_t i=0;i<samples.size();++i) {
        const double phase=2.*std::numbers::pi*hz*i/sample_rate;
        sum+=static_cast<double>(samples[i])*std::complex<double>(std::cos(phase),-std::sin(phase));
    }
    return 2.*std::abs(sum)/samples.size();
}
void install_fixture_without_touching_existing(bool& created) {
    const auto path=executable_directory()/"datapump.dpvtr";
    require(!std::filesystem::exists(path),"refusing to modify an existing test-directory archive");
    Archive archive;
    std::vector<std::int16_t> pcm(sample_rate);
    for(std::size_t i=0;i<pcm.size();++i) {
        const double t=static_cast<double>(i)/sample_rate;
        const double x=.18*std::cos(2.*std::numbers::pi*13500.*t)+
                       .45*std::cos(2.*std::numbers::pi*16000.*t);
        pcm[i]=static_cast<std::int16_t>(std::lround(x*32767.));
    }
    archive.append(Clip{{14074000,14074000,14074000},1700000000.,12000,-4000,3000,
                        .001f,sample_rate},pcm);
    created=true;
    for(std::size_t i=sample_rate/10;i<9*sample_rate/10;++i) {
        const double t=static_cast<double>(i)/sample_rate;
        pcm[i]=static_cast<std::int16_t>(std::lround(.18*32767.*std::cos(2.*std::numbers::pi*14000.*t)));
    }
    archive.append(Clip{{14074000,14074000,14074000},1700000025.,12000,-4000,3000,
                        .001f,sample_rate},pcm);
    const auto baseband=datapump::legacy::ftx_baseband(datapump::legacy::Mode::ft8,
                                                       "K1ABC W9XYZ EN50");
    std::vector<std::int16_t> ft_pcm(15u*sample_rate);
    for(std::size_t i=0;i<ft_pcm.size();++i) {
        const double t=static_cast<double>(i)/sample_rate;
        const auto wave=static_cast<std::int64_t>(std::llround((t-.5)*8000.));
        double signal=0.;
        if(wave>=0&&static_cast<std::size_t>(wave)<baseband.size()) {
            const auto z=baseband[static_cast<std::size_t>(wave)];
            const double phase=2.*std::numbers::pi*12500.*t;
            signal=.13*(z.real()*std::cos(phase)-z.imag()*std::sin(phase));
        }
        signal+=.45*std::cos(2.*std::numbers::pi*16000.*t);
        ft_pcm[i]=static_cast<std::int16_t>(std::lround(std::clamp(signal,-.999,.999)*32767.));
    }
    archive.append(Clip{{14076000,14076000,14076000},1700000000.,12000,-5000,5000,
                        .001f,ft_pcm.size()},ft_pcm);
    std::vector<std::int16_t> noise_pcm(sample_rate);
    for(std::size_t i=0;i<noise_pcm.size();++i) {
        const double t=static_cast<double>(i)/sample_rate;
        noise_pcm[i]=static_cast<std::int16_t>(std::lround(
            .12*std::cos(2.*std::numbers::pi*12800.*t)*32767.));
    }
    archive.append(Clip{{7102500,7100000,7105000},1700000000.,12000,-2500,2500,
                        .001f,sample_rate},noise_pcm);
    // Same 2.4 kHz background at two recorder gains. The first timeline
    // also contains a second, louder interval with the same capture gain.
    for(const auto& [dial,gain]:{std::pair{145966000,1},std::pair{145966000,2},std::pair{144500000,2}}) {
        for(std::size_t i=0;i<noise_pcm.size();++i) {
            const double t=double(i)/sample_rate;
            noise_pcm[i]=std::int16_t(gain*std::lround(4800*std::cos(2*std::numbers::pi*12600.*t)));
        }
        archive.append(Clip{{dial,dial-10000,dial+10000},1700000000.,12000,-1200,1200,
                            gain*.03f,sample_rate},noise_pcm);
    }
    for(const auto mode:{Mode::am,Mode::fm}) {
        const std::int64_t dial=mode==Mode::am?5000000:146520000;
        for(std::size_t i=0;i<pcm.size();++i) {
            const double t=static_cast<double>(i)/sample_rate;
            const double carrier=2*std::numbers::pi*12000*t;
            const double audio=std::cos(2*std::numbers::pi*800*t);
            const double v=mode==Mode::am?(.5+.18*audio)*std::cos(carrier):
                                          .5*std::cos(carrier+1.25*audio);
            pcm[i]=static_cast<std::int16_t>(std::lround(v*32767));
        }
        archive.append(Clip{{dial,dial,dial},1700000000.,12000,-6000,6000,.001f,sample_rate},pcm);
    }
    // Equal power in 60 orthogonal bins across the captured 3 kHz.
    for(std::size_t i=0;i<pcm.size();++i) {
        double v=0;
        for(int k=0;k<60;++k)
            v+=.002*std::cos(2*std::numbers::pi*((12000.+k*50)*i/sample_rate+k*k/120.));
        pcm[i]=static_cast<std::int16_t>(std::lround(v*32767));
    }
    archive.append(Clip{{18100000,18100000,18100000},1700000000.,12000,0,3000,
                        .002f*std::sqrt(30.f),sample_rate},pcm);
    std::filesystem::permissions(path,std::filesystem::perms::owner_read|
        std::filesystem::perms::group_read|std::filesystem::perms::others_read,
        std::filesystem::perm_options::replace);
}
void analog_replay() {
    Scene scene;
    Input input;
    input.listening=1;
    Output out;
    for(const auto mode:{Mode::am,Mode::fm}) {
        input.radio.rx_mode=mode;
        input.radio.rx_hz=mode==Mode::am?5000000:146520000;
        input.radio.bandwidth_hz=mode==Mode::am?6000:12000;
        for(unsigned n=0;n<5;++n)scene.mix({&input,1},{&out,1},1700000000.+.02*n);
        require(out.source==Source::recording&&amplitude(out.samples,800.)>.25,
                "recorded IF did not reach the common AM/FM detector");
    }
}
void matching_noise_density() {
    Replay replay;
    Input input;
    input.radio.rx_hz=18100000.;
    input.radio.rx_mode=Mode::if12;
    input.radio.bandwidth_hz=12000;
    Output out;
    double covered=0,filled=0;
    for(unsigned n=0;n<40;++n) {
        replay.render(input,1700000000.+.02*n,out);
        require(out.source==Source::recording,"missing noise-density fixture");
        for(int k=0;k<20;++k) {
            covered+=std::pow(amplitude(out.samples,13000+50*k),2);
            filled+=std::pow(amplitude(out.samples,16000+50*k),2);
        }
    }
    require(covered>.001&&filled>.75*covered&&filled<1.25*covered,
            "adjacent equal-width noise bands do not have matching spectral density");
}
void packet_background_units() {
    Replay replay;
    Input in;
    in.radio.rx_mode=Mode::if12;
    in.radio.bandwidth_hz=12000;
    in.radio.rx_hz=145825000.;
    Output raw,adjusted;
    const auto floor=replay.render(in,1700000000.2,raw);
    require(raw.source==Source::noise&&floor>.09,"expected a loud surrogate background");
    in.radio.tunnel_norad=59112;
    auto level=replay.render(in,1700000000.2,adjusted);
    require(std::abs(level-reference_noise_rms)<1e-9,"packet reference is in recorder units");
    for(std::size_t i=0;i<block_size;++i)
        require(std::abs(adjusted.samples[i]-raw.samples[i]*level/floor)<1e-8,
                "the recording and missing spectrum used different scales");
    const auto tone=amplitude(adjusted.samples,12600.);
    require(tone>.00055,"packet conversion suppressed an in-band interferer");
    in.radio.rx_hz+=2500.;
    level=replay.render(in,1700000001.2,adjusted);
    require(std::abs(level/reference_noise_rms-2)<1e-5&&
            std::abs(amplitude(adjusted.samples,12600.)/tone-2)<.1,
            "retune or clip boundary normalized away the louder interval");
    in.radio.rx_hz=144500000.;
    level=replay.render(in,1700000000.2,adjusted);
    require(std::abs(level-reference_noise_rms)<1e-9&&
            std::abs(amplitude(adjusted.samples,12600.)/tone-1)<.05,
            "changing recorder gain changed the modeled interference ratio");
    in.radio.rx_hz=146520000.;
    level=replay.render(in,1700000000.2,adjusted);
    require(adjusted.source==Source::recording&&level>.001&&amplitude(adjusted.samples,12000.)>.1,
            "packet reference conversion reached an exact-frequency preset");
}
void archive_replay() {
    Replay replay;
    Input input;
    input.radio.rx_hz=14074000.;
    Output out;
    replay.render(input,1700000000.,out);
    require(out.source==Source::recording,"read-only installed archive selected");
    require(amplitude(out.samples,1500.)>.12,"recorded +1500 Hz signal preserved");
    require(amplitude(out.samples,4000.)<.002,"component beyond indexed coverage rejected");

    input.radio.rx_hz=14075000.;
    replay.render(input,1700000000.,out);
    require(out.source==Source::recording,"one-kilohertz retune keeps archive signal");
    const auto moved=amplitude(out.samples,500.);
    require(moved>.12,"absolute RF moves from 1500 Hz to 500 Hz");
    require(amplitude(out.samples,3000.)<.002,"out-of-coverage carrier remains rejected");

    input.radio.rx_hz=14074000.;
    replay.render(input,1700000000.,out);
    require(amplitude(out.samples,1500.)>.12,"retuning back restores recorded spectrum");
    Samples returned=out.samples;
    replay.render(input,1700000000.,out);
    require(out.samples==returned,"same-time retune reuses identical background samples");
    replay.render(input,1700000001.5,out);
    require(amplitude(out.samples,2000.)>.14,"duplicate preset capture became unreachable");
    input.radio.rx_hz=14075000.;
    replay.render(input,1700000001.5,out);
    require(amplitude(out.samples,1000.)>.14,"retune restarted the capture playlist");
    input.radio.rx_hz=14074000.5;
    replay.render(input,1700000000.99,out);
    require(amplitude(out.samples,1499.5)>.14,"fractional RF translation lost phase across UTC second");
    input.radio.rx_hz=14082000.;
    input.radio.rx_mode=Mode::lsb;
    replay.render(input,1700000000.5,out);
    require(out.source==Source::recording&&amplitude(out.samples,2000.)>.12,
            "an LSB passband overlapping a recording was missed when the dial lay outside it");
}
void archived_ft8_decode() {
    Replay replay;
    Input input;
    input.radio.rx_hz=14076000.;
    input.radio.rx_mode=Mode::if12;
    Output out;
    constexpr double start_utc=1700000000.;
    replay.render(input,start_utc,out);
    bool decoded=false;
    datapump::legacy::FtxBrowser browser(false,[&](datapump::legacy::Config,
                                                    std::string_view message) {
        if(message=="K1ABC W9XYZ EN50")decoded=true;
    });
    const std::array<int,1> offsets{0};
    datapump::audio::IfProjector<6> projector(offsets,0.,0.);
    for(std::size_t block=0;block<760&&!decoded;++block) {
        const double utc=start_utc+static_cast<double>(block)*block_size/sample_rate;
        replay.render(input,utc,out);
        projector.process(out.samples,0.,0.);
        browser.push(projector.audio(0));
    }
    require(decoded,"native FT8 receiver decodes archived waveform");
}
void same_band_noise_relocation() {
    Replay replay;
    Input input;
    input.radio.rx_hz=7106000.;
    input.radio.rx_mode=Mode::lsb;
    input.radio.bandwidth_hz=3000;
    Output out;
    replay.render(input,1700000000.,out);
    require(out.source==Source::noise,"off-preset tune selects same-band noise");
    require(amplitude(out.samples,2700.)>.08,"noise recording translates to the tuned RF");
    input.radio.rx_hz=7200000.;
    input.radio.rx_mode=Mode::usb;
    replay.render(input,1700000000.,out);
    require(out.source==Source::noise&&amplitude(out.samples,800.)>.08,
            "disjoint same-band frequency must reuse representative background");
    input.radio.rx_hz=100000000.;
    replay.render(input,1700000000.,out);
    require(out.source==Source::quiet,
            "distant tune does not select an unrelated preset recording");
    require(amplitude(out.samples,2700.)<.01,"distant preset content is rejected");
}
void native_generated_decode() {
    Replay replay(false);
    Input input;
    input.radio.rx_hz=14074000.;
    input.radio.rx_mode=Mode::if12;
    input.radio.bandwidth_hz=3000;
    Output out;
    constexpr double start_utc=std::floor(1700000000./15.)*15.;
    replay.render(input,start_utc,out);
    bool decoded=false;
    datapump::legacy::FtxBrowser browser(false,[&](datapump::legacy::Config,
                                                    std::string_view message) {
        if(message=="K1ABC W9XYZ EN50")decoded=true;
    });
    const std::array<int,1> offsets{0};
    datapump::audio::IfProjector<6> projector(offsets,0.,0.);
    constexpr std::size_t blocks=760;
    for(std::size_t block=0;block<blocks&&!decoded;++block) {
        const double utc=start_utc+static_cast<double>(block)*block_size/sample_rate;
        replay.render(input,utc,out);
        projector.process(out.samples,0.,0.);
        browser.push(projector.audio(0));
    }
    require(decoded,"native FT8 receiver decodes generated scheduled waveform");
}
}

int main(int argc,char** argv) {
    (void)argc;(void)argv;
    if(!flac_available())return 77;
    const auto path=executable_directory()/"datapump.dpvtr";
    struct Cleanup {
        std::filesystem::path path;
        bool created;
        ~Cleanup() {
            if(!created)return;
            std::error_code ec;
            std::filesystem::permissions(path,std::filesystem::perms::owner_write,
                                         std::filesystem::perm_options::add,ec);
            std::filesystem::remove(path,ec);
        }
    } cleanup{path,false};
    try {
        install_fixture_without_touching_existing(cleanup.created);
        archive_replay();
        matching_noise_density();
        packet_background_units();
        analog_replay();
        archived_ft8_decode();
        same_band_noise_relocation();
        native_generated_decode();
        std::cout<<"virtual replay checks passed\n";
    } catch(const std::exception& e) {
        std::cerr<<"virtual replay: "<<e.what()<<'\n';
        return 1;
    }
}
