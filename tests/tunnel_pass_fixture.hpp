#pragma once

#include "gui/tunnel/pass_recording.hpp"
#include "datapump/tunnel/sonate_page.hpp"
#include "datapump/tunnel/simulation.hpp"
#include "datapump/tunnel/transmit.hpp"

#include <filesystem>
#include <stdexcept>

// A fresh public minimum page. Expose only the capture time and 48 kHz
// audio to the recording fixture, never transmitted lanes or decisions.
template<class Record>
void generate_balanced_replies(datapump::tunnel::DownlinkConfig cfg,Record record) {
    using namespace datapump;
    namespace sn=datapump::tunnel::sonate;
    constexpr double first=1798714094.;
    const Bytes text{'a','b','3','p','i'};
    const auto code=sn::encode(tunnel::seal_page({},"0",text,std::int64_t(first)),54);
    cfg.spread=tunnel::Spread::none;
    cfg.reply_delay_seconds=.2;
    cfg.add_noise=false;
    unsigned active=0;
    for(unsigned key=0;key<sn::slots&&active<27;++key) {
        const auto slot=sn::slot_at(first+key*sn::spacing);
        const auto field=sn::field_plan(slot,sn::Profile::balanced);
        if(!field.active)continue;
        const auto chars=sn::paired_field(slot.pilot,code[field.positions[0]],code[field.positions[1]]);
        const auto frame=tunnel::transmit("AB3PI","DP0SNX",chars,{true,18,4});
        auto pcm=tunnel::simulate_downlink(frame,cfg).samples;
        pcm.resize(76800);
        record(slot.utc+1.,std::span<const float>(pcm));
        ++active;
    }
    if(active!=27)throw std::runtime_error("Generated Balanced page incomplete");
}

inline void write_balanced_pass(const std::filesystem::path& dir,double timestamp_jitter=0.) {
    using namespace datapump;
    gui::tunnel_ui::PassRecording recording(dir);
    tunnel::DownlinkConfig cfg;
    cfg.front_end=tunnel::FrontEnd::fm;
    unsigned active=0;
    generate_balanced_replies(cfg,[&](double utc,std::span<const float> pcm) {
        // The PCM stays contiguous while the estimated timestamp of
        // the second block can jitter in either direction.
        recording.audio(utc,145825000.,"FM-D",true,pcm.first(38400));
        recording.event("unrelated activity");
        const double jitter=active++%2?timestamp_jitter:-timestamp_jitter;
        recording.audio(utc+.8+jitter,145825100.,"FM-D",false,pcm.subspan(38400));
    });
    const auto status=recording.finish();
    if(status.find("saved")==status.npos||status.find("missing")!=status.npos)
        throw std::runtime_error("Generated FM capture incomplete");
}
