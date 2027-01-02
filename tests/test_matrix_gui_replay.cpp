#include "gui/matrix/controller.hpp"
#include "gui/matrix/ic7100_hardware.hpp"
#include "gui/matrix/pass_recording.hpp"
#include "gui/matrix/saved_pass.hpp"
#include "gui/matrix/screen.hpp"
#include "matrix_recording_fixture.hpp"
#include "matrix_so50_if.hpp"

#include <array>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <ranges>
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
void show_compact_text(mu::Controller& controller) {
    // Ordinary quiet completion opens the bits and UTC addresses first.
    require(controller.enabled(C::matrix_toggle_signal_text)&&
            controller.command_label(C::matrix_toggle_signal_text)=="Text",
            "Scored SO-50 word offered no text view");
    controller.activate(C::matrix_toggle_signal_text);
}
void so50_normal_gui() {
    using namespace std::chrono;
    Scratch scratch;
    const auto modes=satellite::catalog();
    const auto mode=std::ranges::find(modes,27607,&satellite::Mode::norad);
    require(mode!=modes.end(),"Missing SO-50 public GUI profile");
    mu::SatelliteSettings settings;
    settings.fill_pass=true;
    settings.watts=0.;
    settings.automatic_power=true;
    auto bank=mu::pass_receive_plans(*mode,mode->uplink_hz,settings);
    require(bank.size()==4&&std::abs(bank.front().word_seconds-24.576)<1e-6&&
            bank.front().profile.mfsk_sparse_utc&&bank.front().profile.fm_compact,
            "The normal GUI did not build the current four-calendar SO-50 Auto bank");
    for(auto& entry:bank) {
        entry.profile.fec_channel=matrix::FecChannel::parse("0");
        entry.search.compute=matrix::Compute::cpu;
        entry.search.workers=2;
        entry.search.keep_detector=false;
        entry.search.quiet_slots=matrix::satellite_quiet_slots;
    }
    std::vector<matrix::ReceiveAlternative> alternatives;
    for(std::size_t i=1;i<bank.size();++i)
        alternatives.push_back({bank[i].profile,bank[i].search});
    const auto start=matrix::utc_data_start_at_or_after(matrix::UtcTime{seconds{1'798'568'050}},
                                                         bank.front().profile);
    test::So50SyntheticIf source(bank.front().profile,start,30.66,-3187.5,true,true);
    const auto path=scratch.root/"so50-current-auto";
    mu::PassRecording recording(bank.front().profile,bank.front().search,path,
                                {.alternatives=alternatives});
    test::FixtureAudioWriter writer(recording);
    constexpr std::size_t chunk=test::So50SyntheticIf::rate/5;
    std::vector<float> block(chunk);
    for(std::size_t first=0;first<source.frames();first+=chunk) {
        const auto size=std::min(chunk,source.frames()-first);
        auto pcm=std::span<float>(block).first(size);
        source.fill(pcm,first);
        const double utc=duration<double>(source.origin().time_since_epoch()).count()+
                         double(first)/test::So50SyntheticIf::rate;
        writer.audio({.pcm=pcm,.first_frame=first,.utc_seconds=utc,
            .utc_source=matrix::CaptureUtcSource::provider_timestamp,.uncertainty_seconds=.01,
            .tuning=source.tuning(utc),.applied_audio_center_hz=bank.front().profile.receive_audio_center_hz()});
    }
    recording.audio({.first_frame=source.frames(),.ended=true});
    recording.ending(mu::ReceiveEndReason::completed);
    const auto recording_result=recording.finish();
    require(recording_result.starts_with("Pass recording saved")&&
            recording_result.find("blocks missing")==std::string::npos,
            "The new SO-50 multi-calendar recording was not saved completely");
    const auto saved=mu::saved_public_pass(path);
    require(saved.calendars.size()==4&&
            std::ranges::equal(saved.calendars,bank,[](const auto& a,const auto& b) {
                return a.profile.satellite_channel==b.profile.satellite_channel&&
                       a.profile.waveform==b.profile.waveform&&a.profile.fm_compact==b.profile.fm_compact&&
                       a.profile.mfsk_sparse_utc==b.profile.mfsk_sparse_utc&&
                       a.profile.copies==b.profile.copies&&a.profile.mfsk_looks==b.profile.mfsk_looks&&
                       a.profile.mfsk_blind_limit==b.profile.mfsk_blind_limit&&
                       std::abs(a.profile.mean_word_seconds()-b.word_seconds)<1e-8;
            }),"Saved SO-50 replay did not restore the complete public calendar bank");

    unsigned acquisitions=0,discoveries=0;
    mu::Controller controller([&]{++acquisitions;return false;},[]{return std::optional{Crypto::amateur()};},
        false,{}, {},hardware(discoveries));
    controller.toggle(F::matrix_gpu,false);
    prepare(controller);
    const auto selected=request(controller);
    controller.complete_service({selected.id,false,(path/"capture.tsv").string(),{},true});
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(120);
    while(std::chrono::steady_clock::now()<deadline) {
        controller.poll();
        const auto& status=controller.field(F::matrix_status).text;
        if(status.starts_with("Recorded pass ended")||status.starts_with("Message complete at recorded pass end")||
           status.starts_with("Recorded pass replay failed"))break;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    show_compact_text(controller);
    const auto& signals=controller.field(F::matrix_signals);
    const auto& detail=controller.field(F::matrix_signal_detail);
    require(controller.field(F::matrix_status).text==
                "Recorded pass ended after scored message completion · replay only"&&
            detail.display_text=="Possible text"&&detail.text=="ab3pi"&&
            signals.records.size()==1&&!signals.records.front().cells.empty()&&
            signals.records.front().cells.front().text==std::to_string(
                matrix::utc_transmit_word_address(bank.front().profile,start,0))&&
            signals.records.front().cells.back().text.starts_with("Possible text · ab3pi")&&
            signals.records.front().activatable&&
            controller.clipboard_text(signals.selected)=="ab3pi",
            "Ordinary GUI failed the new SO-50 Auto WideIF word or its recorded UTC address");
    require(!controller.processing().input_gaps&&
            controller.processing().received+16'000>=source.frames()/6&&
            !controller.using_device()&&!controller.radio_audio()&&!controller.clock_change_safe()&&
            !acquisitions&&!discoveries&&!controller.enabled(C::matrix_transmit),
            "SO-50 replay touched live hardware, lost its continuous capture or enabled TX");
    std::cout<<controller.field(F::matrix_status).text<<'\n'<<detail.text<<'\n';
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
struct RecordedCase {
    std::string_view option;
    unsigned norad, calendars;
    std::string_view address;
    std::size_t minimum_samples;
};
constexpr RecordedCase archived[]={
    {"--recorded",44909,5,"878304252",6'000'000},
    {"--ao73",39444,5,"878279066",2'300'000},
    {"--ao73-cut",39444,5,"878279066",2'300'000},
    {"--jo97",43803,6,"878350546",2'500'000},
    {"--jo97-miss",43803,6,{},2'500'000},
    {"--so50-recorded",27607,4,"878207044",1'100'000},
    {"--so50-recorded-miss",27607,4,{},470'000}
};
void recorded_contract(const std::filesystem::path& capture,const RecordedCase& expected) {
    const auto trial=expected.option;
    const bool cut=trial.ends_with("-cut");
    const bool miss=trial.ends_with("-miss");
    const bool quiet=expected.norad==27607;
    const auto manifest=mu::saved_public_pass(capture.parent_path());
    const auto calendars=manifest.calendars.size();
    require((calendars==expected.calendars||(trial=="--recorded"&&calendars==1))&&
        std::ranges::all_of(manifest.calendars,[&](const auto& cal) {
            return cal.profile.satellite_channel==matrix::SatelliteChannel::scheduled(expected.norad);
        }),"Unexpected satellite or public calendar bank");
    if(quiet) require(std::abs(manifest.calendars.front().profile.mean_word_seconds()-20.48)<1e-6,
                      "Historical SO-50 DATA was replaced with the new transmit profile");
    unsigned acquisitions=0,discoveries=0;
    mu::Controller controller([&]{++acquisitions;return false;},[]{return std::optional{Crypto::amateur()};},
        false,{}, {},hardware(discoveries));
    controller.toggle(F::matrix_gpu,false);
    prepare(controller);const auto selected=request(controller);
    controller.complete_service({selected.id,false,capture.string(),{},true});
    // Preserve the original single-calendar bound. Allow the full Auto
    // bank up to the duration of the 870 s fixed-dial recording.
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(calendars==1?120:870);
    while(std::chrono::steady_clock::now()<deadline) {
        controller.poll();
        const auto& status=controller.field(F::matrix_status).text;
        if(status.starts_with("Recorded pass ended")||status.starts_with("Message complete at recorded pass end")||
           status.starts_with("Recorded pass replay failed"))break;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    if(quiet&&!miss)show_compact_text(controller);
    const auto& status=controller.field(F::matrix_status).text;
    const auto& signals=controller.field(F::matrix_signals);
    const auto& detail=controller.field(F::matrix_signal_detail);
    std::cout<<status<<'\n'<<detail.display_text<<'\n'<<detail.text<<'\n';
    std::cout<<"received="<<controller.processing().received<<" input_gaps="<<controller.processing().input_gaps
             <<" rows="<<signals.records.size()<<" calendars="<<calendars<<'\n';
    // Only the oracle knows which message was sent. Never provide the
    // receiver with its first address, calendar index, bits or end time.
    if(miss) {
        require(status=="Recorded pass ended without scored message completion · replay only"&&signals.records.empty(),
                "Negative control emitted DATA or failed to run");
    } else {
        require(status==(quiet?"Recorded pass ended after scored message completion · replay only":
                         cut?"Recorded pass ended with possibly partial DATA · replay only":
                             "Message complete at recorded pass end · replay only"),
                "Archived GUI replay misclassified the end of DATA");
        require(signals.records.size()==1&&!signals.records.front().cells.empty()&&
            signals.records.front().cells.front().text==expected.address&&
            detail.text=="ab3pi"&&detail.display_text==(quiet?"Possible text":
                cut?"Interrupted · possibly partial text":"Pass ended · message complete")&&
            signals.records.front().activatable==!cut&&controller.clipboard_text(signals.selected)==(cut?"":"ab3pi"),
            "Archived GUI replay lost the text, address or export restriction");
    }
    require(controller.processing().received>expected.minimum_samples,
        "Archived GUI replay stopped before its expected DATA extent");
    require(acquisitions==0&&discoveries==0&&!controller.using_device()&&!controller.clock_change_safe(),
        "Archived GUI replay changed live equipment or clock ownership");
    Scratch next_pass;
    const auto empty=fixture(next_pass);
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
    if(argc==2&&std::string_view(argv[1])=="--so50") {
        so50_normal_gui();
        return 0;
    }
    const std::string_view trial=argc>1?argv[1]:"";
    const auto expected=std::ranges::find(archived,trial,&RecordedCase::option);
    if(argc==3&&expected!=std::end(archived)) {
        recorded_contract(argv[2],*expected);
        std::cout<<"Archived ordinary GUI replay passed ("<<trial<<")\n";
        return 0;
    }
    require(argc==1,"Usage: test_matrix_gui_replay [--so50 | --recorded|--jo97[-miss]|--ao73[-cut]|--so50-recorded[-miss] CAPTURE.tsv]");
    profile_contract();ordinary_gui_contract();opening_failure_contract();cancellation_contract();
    std::cout<<"Matrix GUI saved pass replay passed\n";
    return 0;
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
