#include "gui/matrix/controller.hpp"
#include "gui/matrix/ic7100_hardware.hpp"
#include "gui/matrix/pass_recording.hpp"
#include "gui/matrix/saved_pass.hpp"
#include "gui/matrix/screen.hpp"

#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace {
using namespace datapump;
namespace mu=gui::matrix_ui;
using F=gui::ui::Field;
using C=gui::ui::Command;
void require(bool good,const char* text) {if(!good)throw std::runtime_error(text);}
struct Scratch {
    std::filesystem::path root;
    Scratch() {
        const auto tick=std::chrono::steady_clock::now().time_since_epoch().count();
        for(unsigned n=0;n<100;++n) {
            root=std::filesystem::temp_directory_path()/("matrix-gui-replay-"+std::to_string(tick)+"-"+std::to_string(n));
            if(std::filesystem::create_directory(root))return;
        }
        throw std::runtime_error("Cannot create GUI replay fixture");
    }
    ~Scratch() {std::error_code error;std::filesystem::remove_all(root,error);}
};
std::string contents(const std::filesystem::path& path) {
    std::ifstream file(path,std::ios::binary);
    return {std::istreambuf_iterator<char>(file),{}};
}
void replace(const std::filesystem::path& path,std::string_view from,std::string_view to) {
    auto text=contents(path);
    const auto found=text.find(from);
    require(found!=std::string::npos,"Fixture field missing");
    text.replace(found,from.size(),to);
    std::ofstream(path,std::ios::binary)<<text;
}
std::filesystem::path fixture(Scratch& scratch,std::string_view name="pass",unsigned copies=1,unsigned looks=1) {
    matrix::Profile p{.copies=1,.address_mode=matrix::AddressMode::utc,.waveform=matrix::Waveform::mid_15_62,
        .audio_carrier_hz=1650.,.rf_shift_hz=145967350.,.coded_mfsk=true,.mfsk_looks=1};
    p.satellite_channel=matrix::SatelliteChannel::scheduled(44909);
    p.copies=copies;p.mfsk_looks=looks;
    p.mfsk_blind_limit=7;
    p.validate();
    matrix::Search search;search.reserve_satellite_calendars();search.quiet_slots=5;
    const auto path=scratch.root/name;
    mu::PassRecording record(p,search,path);
    std::array<float,2400> noise{};
    record.audio({.pcm=noise,.first_frame=0,.utc_seconds=1798767100.,
        .utc_source=matrix::CaptureUtcSource::provider_timestamp,.uncertainty_seconds=.01,
        .applied_audio_center_hz=1650.});
    record.audio({.first_frame=noise.size(),.ended=true});
    record.ending(mu::ReceiveEndReason::completed);
    require(record.finish().starts_with("Pass recording saved"),"Fixture recording failed");
    return path;
}
std::shared_ptr<mu::SatelliteHardware> hardware(unsigned& discoveries) {
    auto value=std::make_shared<mu::SatelliteHardware>();
    value->discover=[&discoveries](auto,auto) {
        ++discoveries;return mu::Ic7100Usb{{},{},{},{},"No test radio"};
    };
    value->playback=[](const auto&) {return mu::Ic7100Playback{};};
    return value;
}
void prepare(mu::Controller& controller) {
    controller.satellite_page(true);
    controller.selected(true);
    require(controller.enabled(C::matrix_replay_pass),"Saved pass action unavailable before reception");
    controller.activate(C::matrix_replay_pass);
}
gui::ui::ServiceRequest request(mu::Controller& controller) {
    auto requests=controller.take_services();
    require(requests.size()==1&&requests.front().kind==gui::ui::ServiceKind::open_file,
        "Replay did not use the ordinary file selector");
    return requests.front();
}
void profile_contract() {
    Scratch scratch;const auto path=fixture(scratch);
    const auto archived_shape=fixture(scratch,"recorded-shape",6,160);
    const auto archival=mu::saved_public_pass(archived_shape);
    require(std::abs(archival.calendars.front().search.energy_cutoff_for(archival.calendars.front().profile,true)-
            8.8509349822998047f)<1e-6f,
        "The fixed replay calendar omitted the public family's acquisition charge");
    const auto first=mu::saved_public_pass(path);
    require(first.calendars.size()==1&&first.calendars.front().profile.copies==1&&
        first.calendars.front().profile.satellite_channel==matrix::SatelliteChannel::scheduled(44909),
        "Replay did not restore canonical public geometry");
    const auto original=first.calendars.front().search;
    require(original.acquisition_energy_cutoff.has_value(),
        "Replay search did not restore admission policy");
    replace(path/"session.txt","energy_cutoff=6.6999998092651367","energy_cutoff=0");
    // Saved thresholds, address hints and resource budgets never configure replay.
    replace(path/"session.txt","configured_start=0","configured_start=1");
    replace(path/"session.txt","workspace_bytes=-","workspace_bytes=18446744073709551615");
    const auto changed=mu::saved_public_pass(path);
    require(changed.calendars.front().search.energy_cutoff_for(first.calendars.front().profile,true)==
            original.energy_cutoff_for(first.calendars.front().profile,true)&&
        !changed.calendars.front().search.configured_start&&
        !changed.calendars.front().search.workspace_bytes,
        "Replay trusted a recorded search or resource setting");
    replace(path/"session.txt","sample_correction_ppm=0","sample_correction_ppm=12.5");
    replace(path/"session.txt","frequency_correction_hz=0","frequency_correction_hz=-75");
    const auto calibrated=mu::saved_public_pass(path);
    require(calibrated.calibration.sample_ppm==12.5&&calibrated.calibration.shift_hz==-75,
        "Replay omitted the pre-conversion capture calibration");
    replace(path/"session.txt","calendar_count=1","calendar_count=2");
    bool rejected=false;try {(void)mu::saved_public_pass(path);}catch(const std::exception&) {rejected=true;}
    require(rejected,"Replay accepted a truncated multi-calendar manifest");
    replace(path/"session.txt","calendar_count=2","calendar_count=1");
    replace(path/"session.txt","coded_mfsk=1 copies=1","coded_mfsk=1 copies=9999999");
    rejected=false;try {(void)mu::saved_public_pass(path);}catch(const std::exception&) {rejected=true;}
    require(rejected,"Replay admitted unbounded saved geometry");
}
void ordinary_gui_contract() {
    Scratch scratch;const auto path=fixture(scratch);
    unsigned acquisitions=0,discoveries=0;
    mu::Controller controller([&]{++acquisitions;return false;},[]{return std::optional{Crypto::amateur()};},
        false,{}, {},hardware(discoveries));
    prepare(controller);
    const auto selected=request(controller);
    controller.complete_service({selected.id,false,(path/"capture.tsv").string(),{},true});
    require(!controller.enabled(C::matrix_transmit)&&!controller.enabled(C::satellite_schedule),
        "Recorded audio enabled a live transmission");
    require(!controller.clock_change_safe(),"Recorded replay permitted a live system clock correction");
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(15);
    while(std::chrono::steady_clock::now()<deadline) {
        controller.poll();
        if(controller.field(F::matrix_status).text.starts_with("Recorded pass ended"))break;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    require(controller.field(F::matrix_status).text=="Recorded pass ended without scored message completion · replay only",
        "Ordinary GUI did not complete the saved-audio receiver path");
    require(controller.field(F::matrix_header_status).text=="Matrix offline replay",
        "Header mislabeled the offline receiver as a live idle station");
    require(controller.processing().received>0,"Replay supplied no samples to the production receiver");
    require(controller.field(F::satellite_status).text.starts_with("Offline replay · ")&&
        controller.field(F::satellite_status).text.find("TX disabled")!=std::string::npos&&
        controller.bitmap_caption(gui::ui::Bitmap::matrix_waterfall).find("Live capture")==std::string::npos,
        "Replay retained live radio or capture labels");
    require(controller.field(F::matrix_signals).records.empty(),"Short zero input produced a received word");
    require(!controller.using_device()&&!controller.radio_audio()&&acquisitions==0&&discoveries==0,
        "Offline replay accessed live audio or radio discovery");
    require(controller.command_label(C::matrix_replay_pass)=="Live receive",
        "Replay did not retain an explicit return to the station");
    controller.toggle(F::matrix_record_pass,true);
    require(!controller.field(F::matrix_record_pass).checked,"Replay armed live pass recording");
    controller.activate(C::matrix_replay_pass);
    require(controller.field(F::satellite_operation).selected=="track",
        "Leaving replay did not restore satellite receive routing");
    require(controller.field(F::matrix_signals).records.empty(),"Replay history crossed into live reception");
    controller.close();
}
void opening_failure_contract() {
    Scratch scratch;const auto path=fixture(scratch);
    replace(path/"session.txt","calendar_count=1","calendar_count=2");
    unsigned acquisitions=0,discoveries=0;
    mu::Controller controller([&]{++acquisitions;return false;},[]{return std::optional{Crypto::amateur()};},
        false,{}, {},hardware(discoveries));
    prepare(controller);const auto selected=request(controller);
    controller.complete_service({selected.id,false,(path/"capture.tsv").string()});
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    const auto& status=controller.field(F::matrix_status).text;
    while(std::chrono::steady_clock::now()<deadline&&!status.starts_with("Recorded pass replay failed")) {
        controller.poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    if(status!="Recorded pass replay failed · Matrix pass settings are incomplete")
        throw std::runtime_error("Replay preparation hid the manifest error. Status was "+status);
    require(!controller.enabled(C::matrix_transmit)&&!controller.using_device()&&!acquisitions&&!discoveries,
            "A failed replay opened the live station");
    controller.close();
}
void cancellation_contract() {
    Scratch scratch;const auto path=fixture(scratch);
    unsigned acquisitions=0,discoveries=0;
    mu::Controller controller([&]{++acquisitions;return false;},[]{return std::optional{Crypto::amateur()};},
        false,{}, {},hardware(discoveries));
    prepare(controller);auto first=request(controller);
    controller.complete_service({first.id,true});
    require(controller.enabled(C::matrix_replay_pass),"Cancelled selector stranded the file service");
    controller.activate(C::matrix_replay_pass);auto second=request(controller);
    controller.complete_service({second.id,false,(path/"capture.tsv").string()});
    controller.poll(); // Starts metadata preparation.
    controller.activate(C::matrix_cancel);
    for(unsigned n=0;n<30;++n) {controller.poll();std::this_thread::sleep_for(std::chrono::milliseconds(2));}
    require(controller.processing().received==0&&controller.command_label(C::matrix_replay_pass)=="Live receive",
        "Cancelled metadata preparation still launched the receiver");
    require(acquisitions==0&&discoveries==0,"Cancelling replay touched the station");
    controller.close();
}
void recorded_rs44_contract(const std::filesystem::path& capture) {
    const auto calendars=mu::saved_public_pass(capture.parent_path()).calendars.size();
    require(calendars==1||calendars==5,"Expected the recorded or full Auto RS-44 calendar set");
    unsigned acquisitions=0,discoveries=0;
    mu::Controller controller([&]{++acquisitions;return false;},[]{return std::optional{Crypto::amateur()};},
        false,{}, {},hardware(discoveries));
    controller.toggle(F::matrix_gpu,false);
    prepare(controller);const auto selected=request(controller);
    controller.complete_service({selected.id,false,capture.string(),{},true});
    // Preserve the original single-calendar bound. Allow the full Auto
    // bank up to the duration of the 870 s fixed-dial recording.
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(calendars==5?870:120);
    while(std::chrono::steady_clock::now()<deadline) {
        controller.poll();
        const auto& status=controller.field(F::matrix_status).text;
        if(status.starts_with("Recorded pass ended")||status.starts_with("Message complete at recorded pass end")||
           status.starts_with("Recorded pass replay failed"))break;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    const auto& status=controller.field(F::matrix_status).text;
    const auto& signals=controller.field(F::matrix_signals);
    const auto& detail=controller.field(F::matrix_signal_detail);
    std::cout<<status<<'\n'<<detail.display_text<<'\n'<<detail.text<<'\n';
    require(status=="Message complete at recorded pass end · replay only",
        "Archived RS-44 GUI replay did not apply the no-room boundary rule");
    require(signals.records.size()==1&&!signals.records.front().cells.empty()&&
        signals.records.front().cells.front().text=="878304252"&&detail.text=="ab3pi"&&
        detail.display_text=="Pass ended · message complete"&&signals.records.front().activatable&&
        controller.clipboard_text(signals.selected)=="ab3pi",
        "Archived RS-44 GUI replay did not publish its boundary-complete message");
    require(controller.processing().received>6'000'000,"Archived RS-44 GUI replay stopped before its expected DATA extent");
    require(acquisitions==0&&discoveries==0&&!controller.using_device()&&!controller.clock_change_safe(),
        "Archived GUI replay changed live equipment or clock ownership");
    Scratch quiet;
    const auto empty=fixture(quiet);
    controller.activate(C::matrix_replay_pass); // Leave the first replay.
    controller.activate(C::matrix_replay_pass); // Choose the next recording.
    const auto next=request(controller);
    controller.complete_service({next.id,false,(empty/"capture.tsv").string(),{},true});
    const auto empty_deadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);
    while(std::chrono::steady_clock::now()<empty_deadline) {
        controller.poll();
        const auto& next_status=controller.field(F::matrix_status).text;
        if(next_status.starts_with("Recorded pass ended")||next_status.starts_with("Recorded pass replay failed"))break;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    require(controller.field(F::matrix_status).text==
                "Recorded pass ended without scored message completion · replay only",
            "A second empty replay inherited the prior pass-end completion");
    controller.close();
}
}
int main(int argc,char** argv) try {
    if(argc==3&&std::string_view(argv[1])=="--recorded") {
        recorded_rs44_contract(argv[2]);
        std::cout<<"Archived RS-44 ordinary GUI replay passed\n";
        return 0;
    }
    require(argc==1,"Usage: test_matrix_gui_replay [--recorded CAPTURE.tsv]");
    profile_contract();ordinary_gui_contract();opening_failure_contract();cancellation_contract();
    std::cout<<"Matrix GUI saved pass replay passed\n";
    return 0;
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
