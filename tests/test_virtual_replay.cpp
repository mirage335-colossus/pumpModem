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
double preset_gain(float indexed_rms,int indexed_bandwidth) {
    return reference_noise_rms*std::sqrt(indexed_bandwidth/(sample_rate/2.))/indexed_rms;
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
        pcm[i]=static_cast<std::int16_t>(std::lround(.36*32767.*std::cos(2.*std::numbers::pi*14000.*t)));
    }
    archive.append(Clip{{14074000,14074000,14074000},1700000025.,12000,-4000,3000,
                        .004f,sample_rate},pcm);
    // Missing metadata in one take must not disable the conversion for
    // the entire playlist or change the gain on otherwise identical PCM.
    archive.append(Clip{{14074000,14074000,14074000},1700000050.,12000,-4000,3000,
                        0.f,sample_rate},pcm);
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
    // RMS values below the documented one-count/250 ms floor retain their
    // recorded scale. These use an otherwise unclassified 30 MHz range.
    for(const auto& [dial,floor]:{std::pair{30000000,0.f},
                                   std::pair{30010000,1e-7f}}) {
        for(std::size_t i=0;i<noise_pcm.size();++i) {
            const double t=static_cast<double>(i)/sample_rate;
            noise_pcm[i]=static_cast<std::int16_t>(std::lround(
                .12*std::cos(2.*std::numbers::pi*12800.*t)*32767.));
        }
        archive.append(Clip{{dial,dial-2500,dial+2500},1700000000.,12000,-2500,2500,
                            floor,sample_rate},noise_pcm);
    }
    // No trustworthy spectrum estimate: preserve this exact preset's
    // original captured component rather than inventing a gain from zero.
    for(std::size_t i=0;i<noise_pcm.size();++i) {
        const double t=static_cast<double>(i)/sample_rate;
        noise_pcm[i]=static_cast<std::int16_t>(std::lround(
            .12*std::cos(2.*std::numbers::pi*14500.*t)*32767.));
    }
    archive.append(Clip{{32000000,32000000,32000000},1700000000.,12000,-6000,6000,
                        0.f,sample_rate},noise_pcm);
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
        const auto gain=preset_gain(.001f,12000);
        // AM removes the carrier and divides by the 0.45 modulation
        // depth. FM discriminator output is deviation / 2500 Hz.
        const double expected=mode==Mode::am?.18*gain/.45:1.25*800./2500.;
        require(out.source==Source::recording&&std::abs(amplitude(out.samples,800.)-expected)<.02,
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
    const auto expected=4.*40*20*reference_noise_rms*reference_noise_rms/block_size;
    require(covered>.9*expected&&covered<1.1*expected&&filled>.75*covered&&filled<1.25*covered,
            "adjacent equal-width noise bands do not have matching spectral density");
}
void range_background_calibration() {
    Replay replay;
    Input in;
    in.radio.rx_mode=Mode::if12;
    in.radio.bandwidth_hz=12000;
    in.radio.rx_hz=145825000.;
    Output adjusted;
    // Independent expected value from the fixture's indexed RMS and width.
    const float expected_rms=reference_noise_rms;
    const float recorded_rms=.03f*std::sqrt(float(sample_rate/2)/2400.f);
    const float fixed_gain=expected_rms/recorded_rms;
    auto level=replay.render(in,1700000000.2,adjusted);
    require(adjusted.source==Source::noise&&std::abs(level-expected_rms)<1e-9,
            "ordinary virtual radio range noise was not calibrated");
    const auto ordinary=adjusted.samples;
    in.radio.norad=43803;
    in.id=1;
    level=replay.render(in,1700000000.2,adjusted);
    require(adjusted.source==Source::noise&&std::abs(level-expected_rms)<1e-9,
            "Matrix satellite range noise used recorder units");
    for(std::size_t i=0;i<block_size;++i)
        require(std::abs(adjusted.samples[i]-ordinary[i])<1e-8,
                "Matrix and ordinary station replay diverged");
    in.radio.norad=59112;
    in.radio.tunnel_norad=59112;
    in.id=2;
    level=replay.render(in,1700000000.2,adjusted);
    require(std::abs(level-expected_rms)<1e-9,"Tunnel range noise changed its reference");
    for(std::size_t i=0;i<block_size;++i)
        require(std::abs(adjusted.samples[i]-ordinary[i])<1e-8,
                "Tunnel and ordinary station replay diverged");
    const auto tone=amplitude(adjusted.samples,12600.);
    // The finite passband tapers near the edge. Allow for that and
    // the small amount of flat fill leaking into this bin.
    const auto expected_tone=(4800./32768.)*fixed_gain;
    require(std::abs(tone/expected_tone-1)<.12,
            "recorded interference did not use the independently expected gain");
    in.radio.norad=in.radio.tunnel_norad=0;
    for(const auto mode:{Mode::am,Mode::fm}) {
        in.radio.rx_mode=mode;
        std::array<std::complex<float>,block_size> rf{};
        level=replay.render(in,1700000000.2,adjusted,rf);
        require(adjusted.source==Source::noise&&std::abs(level-expected_rms)<1e-9,
                "AM/FM replay reference changed");
        for(std::size_t i=0;i<block_size;++i)
            require(std::abs(std::abs(rf[i])-2*std::abs(ordinary[i]))<1e-8,
                    "range noise was not converted before AM/FM downconversion");
    }
    in.radio.rx_mode=Mode::if12;
    double filled_power=0.;
    for(int n=0;n<12;++n) {
        replay.render(in,1700000000.2+.02*n,adjusted);
        for(int k=0;k<80;++k)filled_power+=std::pow(amplitude(adjusted.samples,15000+50*k),2);
    }
    const double expected_power=4.*80*12*expected_rms*expected_rms/block_size;
    require(filled_power>.75*expected_power&&filled_power<1.25*expected_power,
            "uncovered spectrum lost its calibrated noise density");
    in.id=1;
    in.radio.norad=43803;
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
    const auto fm_gain=preset_gain(.001f,12000);
    require(adjusted.source==Source::recording&&
            std::abs(level-reference_noise_rms)<1e-9&&
            std::abs(amplitude(adjusted.samples,12000.)-.5*std::cyl_bessel_j(0.,1.25)*fm_gain)<.005,
            "exact FM preset did not receive its fixed density conversion");
    in.radio.rx_hz=30000000.;
    in.radio.tunnel_norad=0;
    in.radio.norad=0;
    level=replay.render(in,1700000000.2,adjusted);
    require(adjusted.source==Source::noise&&std::abs(level-reference_noise_rms)<1e-9&&
            amplitude(adjusted.samples,12800.)>.11,
            "zero RMS estimate did not preserve its fallback scale");
    in.radio.rx_hz=30010000.;
    level=replay.render(in,1700000000.2,adjusted);
    const float sub_pcm=1e-7f*std::sqrt(float(sample_rate/2)/5000.f);
    require(adjusted.source==Source::noise&&std::abs(level-sub_pcm)<1e-9&&
            amplitude(adjusted.samples,12800.)>.11,
            "sub-PCM RMS estimate was amplified");
    in.radio.rx_hz=32000000.;
    level=replay.render(in,1700000000.2,adjusted);
    require(adjusted.source==Source::recording&&std::abs(level-reference_noise_rms)<1e-9&&
            amplitude(adjusted.samples,14500.)>.11,
            "missing preset RMS estimate forced sample gain or lost the reference fallback");
}
void no_library_noise_baseline() {
    Replay replay(false);
    Input input;
    input.radio.rx_hz=145825000.;
    Output out;
    const auto rms=replay.render(input,1700000000.,out);
    require(out.source==Source::quiet&&std::abs(rms-reference_noise_rms)<1e-9,
            "no-library reference noise baseline changed");
}
void archive_replay() {
    Replay replay;
    Input input;
    input.radio.rx_hz=14074000.;
    Output out;
    replay.render(input,1700000000.,out);
    require(out.source==Source::recording,"read-only installed archive selected");
    const auto gain=preset_gain(.001f,7000);
    require(std::abs(amplitude(out.samples,1500.)-.18*gain)<.0007,
            "recorded +1500 Hz signal did not get one fixed preset gain");
    require(amplitude(out.samples,4000.)<.002,"component beyond indexed coverage rejected");

    input.radio.rx_hz=14075000.;
    replay.render(input,1700000000.,out);
    require(out.source==Source::recording,"one-kilohertz retune keeps archive signal");
    const auto moved=amplitude(out.samples,500.);
    require(moved>.15*gain&&moved<.19*gain,"absolute RF moves from 1500 Hz to 500 Hz");
    require(amplitude(out.samples,3000.)<.002,"out-of-coverage carrier remains rejected");

    input.radio.rx_hz=14074000.;
    replay.render(input,1700000000.,out);
    require(std::abs(amplitude(out.samples,1500.)-.18*gain)<.0007,
            "retuning back restores the same calibrated recording");
    Samples returned=out.samples;
    replay.render(input,1700000000.,out);
    require(out.samples==returned,"same-time retune reuses identical background samples");
    const auto louder=replay.render(input,1700000001.5,out);
    require(std::abs(amplitude(out.samples,2000.)-.36*gain)<.0007&&
            std::abs(louder-4*reference_noise_rms)<1e-9,
            "duplicate playlist's louder captured interval did not retain fixed gain");
    const auto missing=replay.render(input,1700000002.5,out);
    require(std::abs(amplitude(out.samples,2000.)-.36*gain)<.0007&&
            missing==reference_noise_rms,"missing estimate changed playlist gain or flat-fill fallback");
    input.radio.rx_hz=14075000.;
    replay.render(input,1700000001.5,out);
    require(std::abs(amplitude(out.samples,1000.)-.36*gain)<.0007,
            "retune restarted or renormalized the capture playlist");
    input.radio.rx_hz=14074000.5;
    replay.render(input,1700000000.99,out);
    require(std::abs(amplitude(out.samples,1499.5)-.18*gain)<.0007,
            "fractional RF translation lost fixed gain or phase across UTC second");
    input.radio.rx_hz=14082000.;
    input.radio.rx_mode=Mode::lsb;
    replay.render(input,1700000000.5,out);
    // This slice overlaps the 14.076 MHz playlist's +4 kHz carrier.
    require(out.source==Source::recording&&
            std::abs(amplitude(out.samples,2000.)-.45*preset_gain(.001f,10000))<.001,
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
    const double gain=reference_noise_rms*std::sqrt(5000./(sample_rate/2))/.001;
    const auto lsb=amplitude(out.samples,2700.);
    require(lsb>.08*gain&&lsb<.13*gain,"noise recording translates to the tuned RF");
    input.radio.rx_hz=7200000.;
    input.radio.rx_mode=Mode::usb;
    replay.render(input,1700000000.,out);
    const auto usb=amplitude(out.samples,800.);
    require(out.source==Source::noise&&usb>.08*gain&&usb<.13*gain,
            "disjoint same-band frequency must reuse representative background");
    input.radio.rx_hz=100000000.;
    replay.render(input,1700000000.,out);
    require(out.source==Source::quiet,
            "distant tune does not select an unrelated preset recording");
    require(amplitude(out.samples,2700.)<.01,"distant preset content is rejected");
}
// Project on the actual encoded waveform, since most of the 24 kHz
// background is outside the 2.5 kHz S/N reference and the other station
// can be stronger than the caller under test.
double generated_snr(double slot_start,bool second=false,double shift=0.) {
    Replay replay(false);
    Input input;
    input.radio.rx_hz=14074000.+shift;
    input.radio.rx_mode=Mode::usb;
    const auto reference=datapump::legacy::ftx_baseband(datapump::legacy::Mode::ft8,
        second?"W9XYZ K1ABC -10":"K1ABC W9XYZ EN50");
    const double hz=(second?2500.:1500.)-shift;
    Output out;
    double xy=0.,xx=0.;
    for(unsigned block=0;block<100;++block) {
        replay.render(input,slot_start+2.+double(block)*block_size/sample_rate,out);
        require(out.source==Source::generated,"generated FT practice missing during active slot");
        for(std::size_t i=0;i<block_size;++i) {
            const auto n=block*block_size+i;
            const auto z=reference[12000+n/6]; // 2 s into a slot with a 0.5 s lead
            const auto phase=2.*std::numbers::pi*hz*n/sample_rate;
            const double x=z.real()*std::cos(phase)-z.imag()*std::sin(phase);
            xy+=x*out.samples[i];
            xx+=x*x;
        }
    }
    const double rms=xy/xx/std::numbers::sqrt2;
    return 20.*std::log10(rms/(reference_noise_rms*std::sqrt(2500./24000.)));
}
double slot_with_index(unsigned index,double period) {
    const double cycle=16*period;
    return std::floor(1700000000./cycle)*cycle+index*period;
}
using FtMode=datapump::legacy::Mode;
bool generated_slot_decodes(FtMode mode,double slot_start) {
    Replay replay(false);
    Input input;
    input.radio.rx_hz=mode==FtMode::ft8?14074000.:14080000.;
    input.radio.rx_mode=Mode::if12;
    input.radio.bandwidth_hz=3000;
    Output out;
    bool decoded=false;
    datapump::legacy::FtxBrowser browser(false,[&](datapump::legacy::Config config,
                                                    std::string_view message) {
        if(config.mode==mode&&message=="K1ABC W9XYZ EN50")decoded=true;
    });
    const std::size_t blocks=static_cast<std::size_t>(
        std::ceil((mode==FtMode::ft8?15.:7.5)*sample_rate/block_size));
    const std::array<int,1> offsets{0};
    datapump::audio::IfProjector<6> projector(offsets,0.,0.);
    for(std::size_t block=0;block<blocks&&!decoded;++block) {
        replay.render(input,slot_start+double(block)*block_size/sample_rate,out);
        projector.process(out.samples,0.,0.);
        browser.push(projector.audio(0));
    }
    return decoded;
}
void ordinary_and_weak_generated_levels_reach_the_native_ft_decoder() {
    const auto start=slot_with_index(0,15.);
    const auto ordinary=generated_snr(start),strong=generated_snr(slot_with_index(8,15.));
    const auto other=generated_snr(start,true),retuned=generated_snr(start,false,1000.);
    std::cout<<"FT8 projected dB/2500 Hz "<<ordinary<<", "<<strong
             <<", second "<<other<<", retuned "<<retuned<<'\n';
    require(std::abs(ordinary+5.)<1.5&&std::abs(strong-20.)<.5&&
            std::abs(other-8.)<1.&&std::abs(retuned+5.)<1.5,
            "generated FT8 levels do not follow caller, UTC and tuning");
    require(generated_slot_decodes(FtMode::ft8,start),
            "native FT8 receiver did not decode the representative ordinary generated slot");
    require(generated_slot_decodes(FtMode::ft4,slot_with_index(0,7.5)),
            "native FT4 receiver did not decode the representative ordinary generated slot");
    require(!generated_slot_decodes(FtMode::ft8,slot_with_index(12,15.)),
            "native FT8 receiver accepted the deliberately weak -30 dB slot");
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
        range_background_calibration();
        no_library_noise_baseline();
        analog_replay();
        archived_ft8_decode();
        same_band_noise_relocation();
        ordinary_and_weak_generated_levels_reach_the_native_ft_decoder();
        std::cout<<"virtual replay checks passed\n";
    } catch(const std::exception& e) {
        std::cerr<<"virtual replay: "<<e.what()<<'\n';
        return 1;
    }
}
