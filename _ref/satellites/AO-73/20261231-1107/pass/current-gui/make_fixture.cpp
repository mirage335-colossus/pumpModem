#include "gui/matrix/pass_recording.hpp"
#include "gui/matrix/satellite_link.hpp"
#include "gui/matrix/saved_pass.hpp"
#include "matrix_recording_fixture.hpp"
#include "datapump/satellite/catalog.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace datapump;
namespace mu = datapump::gui::matrix_ui;

int main(int argc,char** argv) try {
    if(argc!=4)throw std::runtime_error("make_fixture receiver.s16 OUTPUT_DIR full|truncated");
    const auto modes=satellite::catalog();
    const auto found=std::ranges::find(modes,39444,&satellite::Mode::norad);
    if(found==modes.end())throw std::runtime_error("AO-73 is absent from the satellite catalog");
    mu::SatelliteSettings settings;
    settings.fill_pass=true;
    const auto plans=mu::pass_receive_plans(*found,found->uplink_hz,settings);
    const auto primary=std::ranges::find_if(plans,[](const auto& p) {
        return std::abs(p.word_seconds-286.72)<.001;
    });
    if(primary==plans.end()||plans.size()!=5)
        throw std::runtime_error("The current public AO-73 Auto bank differs from the recorded five-calendar bank");
    for(const auto& p:plans) {
        if(p.profile.satellite_channel!=matrix::SatelliteChannel::scheduled(found->norad)||
           p.profile.receive_audio_center_hz()!=primary->profile.receive_audio_center_hz())
            throw std::runtime_error("AO-73 public calendars do not share the saved-pass channel and audio center");
    }
    mu::RecordingConfiguration configuration;
    for(auto i=plans.begin();i!=plans.end();++i)if(i!=primary)
        configuration.alternatives.push_back({i->profile,i->search});
    std::ifstream input(argv[1],std::ios::binary|std::ios::ate);
    if(!input)throw std::runtime_error("cannot open derived full Fort Worth PCM input");
    const auto end=input.tellg();
    if(end<=0||end%2)throw std::runtime_error("invalid PCM16 input length");
    input.seekg(0);
    const auto sample_count=static_cast<std::uint64_t>(end/2);
    if(sample_count>25'000'000)throw std::runtime_error("PCM input exceeds the archived 8-minute sample bound");
    constexpr double utc0=1798715515.;
    constexpr double pass_end=1798715992.780067;
    constexpr std::size_t frames_per_block=48000;
    const auto boundary_frame=static_cast<std::uint64_t>(std::ceil((pass_end-utc0)*48000.));
    const auto full=std::string_view(argv[3])=="full";
    if(!full&&std::string_view(argv[3])!="truncated")throw std::runtime_error("fixture must be full or truncated");
    const auto selected_samples=full?sample_count:std::min(sample_count,boundary_frame-1'000'000);
    if(full&&sample_count<=boundary_frame)throw std::runtime_error("source ends before the physical boundary");
    const auto path=std::filesystem::path(argv[2]);
    mu::PassRecording recording(primary->profile,primary->search,path,std::move(configuration));
    test::FixtureAudioWriter writer(recording);
    std::vector<std::int16_t> pcm(frames_per_block);
    std::vector<float> block(frames_per_block);
    for(std::uint64_t first=0;first<selected_samples;) {
        const auto count=static_cast<std::size_t>(std::min<std::uint64_t>(frames_per_block,selected_samples-first));
        input.read(reinterpret_cast<char*>(pcm.data()),static_cast<std::streamsize>(2*count));
        if(static_cast<std::size_t>(input.gcount())!=2*count)throw std::runtime_error("truncated PCM input");
        for(std::size_t i=0;i<count;++i)block[i]=static_cast<float>(pcm[i])/32768.f;
        const auto utc=utc0+static_cast<double>(first)/48000.;
        audio::TuningSegment tuning{.offset_hz=0.,.rate_hz_s=0.,.until_utc=utc0+double(sample_count)/48000.+1.,
                                    .generation=1,.capture_correction_ms=0,.satellite_if=false,
                                    .if_band={},.if_lsb=false,.satellite_pass_end_utc=pass_end};
        writer.audio({.pcm=std::span<const float>(block).first(count),.first_frame=first,.utc_seconds=utc,
                         .seconds_per_frame=1./48000.,.utc_source=matrix::CaptureUtcSource::provider_timestamp,
                         .uncertainty_seconds=.350,.tuning=tuning,
                         .applied_audio_center_hz=primary->profile.receive_audio_center_hz()});
        first+=count;
    }
    const auto status=recording.finish();
    const auto saved=mu::saved_public_pass(path);
    if(saved.calendars.size()!=plans.size()||
       std::filesystem::file_size(path/"capture.f32le")!=selected_samples*sizeof(float))
        throw std::runtime_error("Saved AO-73 GUI fixture did not reconstruct every public calendar and sample");
    for(std::size_t i=0;i<plans.size();++i) {
        const auto& expected=plans[i].profile;
        const auto& restored=saved.calendars[i].profile;
        if(restored.satellite_channel!=expected.satellite_channel||restored.waveform!=expected.waveform||
           restored.copies!=expected.copies||restored.mfsk_looks!=expected.mfsk_looks||
           std::abs(restored.mean_word_seconds()-expected.mean_word_seconds())>.001||
           restored.receive_audio_center_hz()!=expected.receive_audio_center_hz())
            throw std::runtime_error("Saved AO-73 GUI fixture changed a public calendar or receive audio center");
    }
    std::cout<<std::setprecision(17)<<status<<"\ncalendars="<<plans.size()<<" samples="<<selected_samples
             <<" start_utc="<<utc0<<" physical_pass_end_utc="<<pass_end<<" full="<<full<<'\n';
    return 0;
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';return 1;
}
