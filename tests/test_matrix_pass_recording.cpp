#include "gui/matrix/pass_recording.hpp"
#include "gui/matrix/controller.hpp"
#include "gui/matrix/ic7100_hardware.hpp"
#include "gui/matrix/screen.hpp"
#include "gui/application.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {
using namespace datapump;
namespace mu=datapump::gui::matrix_ui;
using F=datapump::gui::ui::Field;

void require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
std::string read(const std::filesystem::path& file) {
    std::ifstream input(file,std::ios::binary);
    return {std::istreambuf_iterator<char>(input),{}};
}
struct Scratch {
    std::filesystem::path directory;
    Scratch() {
        const auto stamp=std::chrono::steady_clock::now().time_since_epoch().count();
        for(unsigned i=0;i<100;++i) {
            directory=std::filesystem::temp_directory_path()/("matrix-record-test-"+std::to_string(stamp)+"-"+std::to_string(i));
            if(std::filesystem::create_directory(directory))return;
        }
        throw std::runtime_error("Cannot reserve recording test directory");
    }
    ~Scratch() {std::error_code error;std::filesystem::remove_all(directory,error);}
};

void writer_contract() {
    Scratch scratch;
    matrix::Profile profile;
    profile.coded_mfsk=true;profile.mfsk_looks=80;profile.copies=7;
    profile.address_mode=matrix::AddressMode::utc;
    profile.satellite_channel=matrix::SatelliteChannel::scheduled(39444);
    profile.epoch=123456789012345678ULL;
    matrix::Search search;search.quiet_slots=5;
    search.first_ordinal=17;search.ordinal_count=3;
    search.configured_start=true;search.configured_utc_opening=12345678901234567ULL;
    search.acquisition_window_samples=9876;
    search.energy_cutoff=7.25f;search.coherent_cutoff=19.5f;search.acquisition_energy_cutoff=8.75f;
    search.clock_tolerance_ppm=64;search.mfsk_offset_windows=true;search.suppress_interference=false;
    search.clock_sync=matrix::ClockSync{clock_sync::Policy{.125,.25,.5},.0625};
    mu::RecordingConfiguration configuration;
    auto alternative=profile;alternative.epoch=7654321;
    matrix::Search alternative_search;alternative_search.energy_cutoff=6.5f;
    configuration.alternatives.push_back({alternative,alternative_search});
    const auto path=scratch.directory/"pass";
    mu::PassRecording recording(profile,search,path,configuration);
#if defined(__linux__)
    require((std::filesystem::status(path).permissions()&std::filesystem::perms::all)==
        std::filesystem::perms::owner_all,"Recording directory was not private to its owner");
#endif
    bool rejected=false;
    try {mu::PassRecording same(profile,search,path);}catch(const std::exception&) {rejected=true;}
    require(rejected,"A second recording overwrote an existing directory");
    std::array<float,5> first{0.f,-0.f,.25f,-.5f,1.f};
    audio::TuningSegment tuning{.offset_hz=2345.5,.rate_hz_s=-2.25,.until_utc=1800000010.,
        .generation=23,.capture_correction_ms=-125,.satellite_if=true,
        .if_band={-5800,5800,-4300,1000,false},.if_lsb=true,.satellite_pass_end_utc=1800000099.};
    recording.audio({.pcm=first,.first_frame=0,.utc_seconds=1800000000.,
        .utc_source=matrix::CaptureUtcSource::provider_timestamp,.uncertainty_seconds=.001,.tuning=tuning,
        .applied_audio_center_hz=14345.5});
    recording.audio({.first_frame=5,.discontinuity=true});
    std::array<float,2> invalid{std::numeric_limits<float>::quiet_NaN(),0.f};
    recording.audio({.pcm=invalid,.first_frame=0});
    std::array<float,3> second{.125f,-.125f,.75f};
    recording.audio({.pcm=second,.first_frame=0,.utc_seconds=1800000015.,
        .utc_source=matrix::CaptureUtcSource::ingress_estimate});
    recording.audio({.first_frame=3,.ended=true});
    matrix::SessionUpdate update;
    matrix::Receipt receipt;
    receipt.decision=matrix::Decision::data;receipt.payload=1004;receipt.ordinal=878279066;
    receipt.first_sample=16;receipt.word_end_sample=100;receipt.scored_through=100;
    receipt.missing_suffix_samples=12;receipt.score=10.6f;receipt.cutoff=9.8f;
    update.receipts.push_back(receipt);update.capture_tuning_generation=23;
    matrix::Receipt pass_end;
    pass_end.decision=matrix::Decision::complete;pass_end.satellite_pass_end=true;
    pass_end.satellite_pass_no_room=true;pass_end.ordinal=878279206;
    update.receipts.push_back(pass_end);
    update.processing.input_gaps=1;
    update.processing.carrier_acquisition=matrix::CarrierAcquisition{1000.,2417.1875,true};
    update.processing.interrupted_search=matrix::InterruptedSearch{5700,0,9.46,9.83,71064,false};
    recording.update(update);
    update.receipts.clear();
    recording.update(update); // Unchanged diagnostics never flood the event queue.
    recording.request_finish();
    const auto status=recording.finish();
    require(status.find("saved")!=std::string::npos&&status.find("2 samples")!=std::string::npos,
        "Dropped audio was not explicit in saved status");
    require(recording.finish()==status,"Finishing twice changed the recording receipt");
    auto bytes=read(path/"capture.f32le");
    std::vector<float> expected(first.begin(),first.end());expected.insert(expected.end(),second.begin(),second.end());
    require(bytes.size()==expected.size()*4,"Recording inserted or lost PCM samples");
    for(std::size_t i=0;i<expected.size();++i) {
        std::uint32_t bits=0;
        for(unsigned j=0;j<4;++j)bits|=std::uint32_t(static_cast<unsigned char>(bytes[4*i+j]))<<(8*j);
        require(bits==std::bit_cast<std::uint32_t>(expected[i]),"PCM bits or endianness changed");
    }
    const auto map=read(path/"capture.tsv");
    require(map.find("2345.5\t-2.25\t1800000010\t-125\t1\t1\t-5800\t5800\t-4300\t1000\t0\t1800000099")!=std::string::npos,
        "Recorded IF/tuning provenance was incomplete");
    require(map.find("applied_audio_center_hz\n")!=std::string::npos&&
        map.find("\t14345.5\n")!=std::string::npos,
        "The actual first-mixer audio center was absent from the capture record");
    require(std::count(map.begin(),map.end(),'\n')==5,"Gap, lost-block boundary or EOF map row missing");
    require(map.find("\t1\t0\t5\t3\t")!=std::string::npos,
        "An invalid block did not mark the next audio as discontinuous");
    const auto log=read(path/"events.tsv");
    require(log.find("decision=0")!=std::string::npos&&log.find("ordinal=878279066")!=std::string::npos,
        "The receiver outcome lost its public time coordinate");
    require(log.find("1004")==std::string::npos&&log.find("payload")==std::string::npos,
        "The recording event log exposed received content");
    require(log.find("carrier_offset_hz=2417.1875")!=std::string::npos&&
        log.find("interrupted_candidates=5700")!=std::string::npos&&
        log.find("missing_blocks=1 missing_samples=2")!=std::string::npos,
        "Recorded search/drop diagnostics were lost");
    require(log.find("pass_end=1 pass_end_no_room=1")!=std::string::npos&&
        std::count(log.begin(),log.end(),'\n')==7,
        "Boundary completion reason was lost from recorded diagnostics");
    const auto manifest=read(path/"session.txt");
    require(manifest.find("maximum_samples=86400000\n")!=std::string::npos,
        "Pass recording cap no longer covers the full guarded RS-44 pass");
    require(manifest.find("key_material=excluded")!=std::string::npos&&
        manifest.find("receiver_payloads=excluded")!=std::string::npos,
        "Recording did not declare its content boundary");
    for(const auto expected:{"calendar_count=2","epoch=123456789012345678","epoch=7654321",
        "calendar_search=0 first_ordinal=17 ordinal_count=3 configured_start=1",
        "configured_utc_opening=12345678901234567 acquisition_window_samples=9876",
        "energy_cutoff=7.25 coherent_cutoff=19.5 acquisition_energy_cutoff=8.75",
        "clock_tolerance_ppm=64","suppress_interference=0","mfsk_offset_windows=1",
        "calendar_search=1 first_ordinal=0 ordinal_count=8 configured_start=0",
        "configured_utc_opening=- acquisition_window_samples=- energy_cutoff=6.5",
        "calendar_clock=0 guidance=1 arrival_no_provider_earliest_ns=125000000 arrival_no_provider_latest_ns=1000000000",
        "accuracy_seconds=0.125 region_seconds=0.25 offset_seconds=0.5 audio_error_seconds=0.0625",
        "calendar_clock=1 guidance=0 arrival_no_provider_earliest_ns=-6000000000 arrival_no_provider_latest_ns=6000000000"})
        require(manifest.find(expected)!=std::string::npos,
            "Calendar epoch, receiver search settings or clock guidance were not preserved");
    bool unavailable=false;
    try {mu::PassRecording missing(profile,search,scratch.directory/"absent"/"run");}
    catch(const std::exception&) {unavailable=true;}
    require(unavailable,"An unavailable storage directory did not fail explicitly");
}

void live_attachment_contract() {
    Scratch scratch;
    matrix::Profile profile;profile.satellite_channel=matrix::SatelliteChannel::scheduled(39444);
    matrix::Search search;
    mu::ReceiveRecording session(profile,search,scratch.directory);
    std::array<float,2> pcm{.125f,-.25f};
    session.audio({.pcm=pcm});
    require(std::filesystem::is_empty(scratch.directory),"A receiver wrote audio without recording consent");
    const auto wait_active=[&](std::string_view part) {
        const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(2);
        do {
            const auto status=session.status();
            if(status.find("active")!=std::string::npos&&status.find(part)!=std::string::npos)return;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }while(std::chrono::steady_clock::now()<until);
        throw std::runtime_error("Recording did not attach to the current receive session");
    };
    require(session.request(true),"Public receive session rejected recording consent");
    wait_active("part-1");
    session.audio({.pcm=pcm,.first_frame=100,.utc_seconds=1800000000.});
    // Both requests may precede the worker's wake. The next arm must close
    // the first generation and attach a fresh writer without receiver reset.
    session.request(false);session.request(true);
    wait_active("part-2");
    session.audio({.pcm=pcm,.first_frame=102,.utc_seconds=1800000000.+2./48000});
    session.ending(mu::ReceiveEndReason::cancelled,matrix::ReceiveStage::scoring);
    session.request(false);
    (void)session.finish();
    require(!session.request(true),"A finished receive session inherited a fresh recording request");
    require(read(scratch.directory/"part-1"/"capture.f32le").size()==pcm.size()*4&&
        read(scratch.directory/"part-2"/"capture.f32le").size()==pcm.size()*4,
        "Rapid record toggle lost the old or newly attached recording");
    require(read(scratch.directory/"part-2"/"capture.tsv").find("\t102\t")!=std::string::npos,
        "Starting recording reset the live receiver's source frame coordinate");
    const auto events=read(scratch.directory/"part-2"/"events.tsv");
    require(events.find("session_end reason=cancelled")!=std::string::npos&&
        events.find("stage=scoring")!=std::string::npos&&
        events.find("session_end_reason=cancelled")!=std::string::npos&&
        events.find("session_end_stage=scoring")!=std::string::npos,
        "The final receiver stop reason was not preserved after the writer closed");
    require(session.status().find("receiver cancelled")!=std::string::npos,
        "The final receiver status did not retain the stop reason");
    require(session.status().find("receive stage scoring")!=std::string::npos,
        "The final receiver status lost the end stage through its wrapper");
}

void session_end_stage_contract() {
    Scratch scratch;
    matrix::Profile profile;
    matrix::Search search;
    const std::vector<std::pair<matrix::ReceiveStage,std::string_view>> cases{
        {matrix::ReceiveStage::unknown,"unknown"},
        {matrix::ReceiveStage::setup,"setup"},
        {matrix::ReceiveStage::input,"input"},
        {matrix::ReceiveStage::conversion,"conversion"},
        {matrix::ReceiveStage::scoring,"scoring"},
        {matrix::ReceiveStage::stopped,"stopped"},
        {matrix::ReceiveStage::finished,"finished"}
    };
    for(std::size_t i=0;i<cases.size();++i) {
        const auto path=scratch.directory/("stage-"+std::to_string(i));
        mu::PassRecording recording(profile,search,path);
        recording.ending(mu::ReceiveEndReason::receive_error,cases[i].first);
        recording.ending(mu::ReceiveEndReason::completed,matrix::ReceiveStage::finished);
        const auto status=recording.finish();
        const auto log=read(path/"events.tsv");
        const auto reason="session_end reason=receive_error stage="+std::string(cases[i].second);
        const auto footer="session_end_reason=receive_error session_end_stage="+std::string(cases[i].second);
        require(log.find(reason)!=std::string::npos&&log.find(footer)!=std::string::npos,
            "The receive stage was not retained independently with the first stop reason");
        if(cases[i].first==matrix::ReceiveStage::unknown)
            require(status.find("receive stage ")==std::string::npos,
                "Unknown receive stage was shown as a user-visible diagnosis");
        else require(status.find("receive stage "+std::string(cases[i].second))!=std::string::npos,
            "A known receive stage was absent from final user-visible status");
        require(log.find("session_end reason=completed")==std::string::npos,
            "A later end callback replaced the first reason or stage");
    }
}

void session_end_contract() {
    Scratch scratch;
    matrix::Profile profile;
    matrix::Search search;
    const std::vector<std::pair<mu::ReceiveEndReason,std::string_view>> cases{
        {mu::ReceiveEndReason::completed,"completed"},
        {mu::ReceiveEndReason::cancelled,"cancelled"},
        {mu::ReceiveEndReason::receive_error,"receive_error"},
        {mu::ReceiveEndReason::capture_overflow,"capture_overflow"},
        {mu::ReceiveEndReason::cancelled_with_receive_error,"cancelled_with_receive_error"},
        {mu::ReceiveEndReason::cancelled_with_capture_overflow,"cancelled_with_capture_overflow"}
    };
    for(std::size_t i=0;i<cases.size();++i) {
        const auto path=scratch.directory/("end-"+std::to_string(i));
        mu::PassRecording recording(profile,search,path);
        recording.ending(cases[i].first);
        recording.ending(mu::ReceiveEndReason::completed);
        const auto status=recording.finish();
        const auto log=read(path/"events.tsv");
        require(log.find("session_end reason="+std::string(cases[i].second))!=std::string::npos,
            "The bounded receiver stop reason was absent from the event log");
        require(log.find("session_end_reason="+std::string(cases[i].second))!=std::string::npos,
            "The final writer summary did not repeat the receiver stop reason");
        require(status.find("receiver "+std::string(cases[i].second))!=std::string::npos,
            "The final UI status did not retain the receiver stop reason");
        const auto first=log.find("session_end reason=");
        require(first==log.rfind("session_end reason="),"A repeated end callback changed the recorded reason");
        for(const auto forbidden:{"device path","payload","secret","key="})
            require(log.find(forbidden)==std::string::npos,
                "A receiver termination diagnostic included content or an unbounded provider detail");
    }
}

void directory_reservation_contract() {
    Scratch scratch;
    const auto receives=mu::reserve_recording_directory(scratch.directory/"receives");
    const auto transmits=mu::reserve_recording_directory(scratch.directory/"transmits",true);
    require(receives==scratch.directory/"receives"&&transmits==scratch.directory/"transmits",
        "An explicit recording destination was rewritten");
    require(std::filesystem::is_directory(receives)&&std::filesystem::is_directory(transmits),
        "The common TX/RX directory reservation did not create its destination");
}

void consent_contract() {
    auto station=std::make_shared<mu::SatelliteHardware>();
    station->discover=[](auto,auto) {return mu::Ic7100Usb{{},{},{},{},"No test radio"};};
    station->playback=[](const auto&) {return mu::Ic7100Playback{};};
    bool private_key=false;
    auto secret=Crypto::temporary();
    mu::Controller controller([]{return false;},[&] {
        return std::optional{private_key?secret:Crypto::amateur()};
    },false,{}, {},station);
    require(mu::owns(F::matrix_record_pass)&&mu::owns(F::matrix_record_tx)&&mu::owns(F::matrix_recording_status),
        "Shared GUI did not route the Matrix recording controls");
    require(!controller.field(F::matrix_record_pass).checked,"A new instance inherited recording consent");
    controller.toggle(F::matrix_record_pass,true);
    require(!controller.field(F::matrix_record_pass).checked,"Console armed Satellite recording");
    controller.toggle(F::matrix_record_tx,true);
    require(!controller.field(F::matrix_record_tx).checked,"Console armed TX logging");
    controller.satellite_page(true);
    controller.toggle(F::matrix_record_tx,true);
    require(controller.field(F::matrix_record_tx).checked&&!controller.field(F::matrix_record_pass).checked,
            "TX log consent missing or coupled to RX recording");
    controller.toggle(F::matrix_record_pass,true);
    require(controller.field(F::matrix_record_pass).checked,"Public Satellite recording could not be requested");
    controller.toggle(F::matrix_record_pass,false);
    require(!controller.field(F::matrix_record_pass).checked,"Recording request could not be cleared in place");
    controller.toggle(F::matrix_record_pass,true);
    controller.select(F::matrix_source,"simulation");
    require(!controller.field(F::matrix_record_pass).checked,"Recording consent crossed a source change");
    controller.toggle(F::matrix_record_tx,true);
    require(!controller.field(F::matrix_record_tx).checked,"Simulation retained or armed TX logging");
    controller.toggle(F::matrix_record_pass,true);
    require(!controller.field(F::matrix_record_pass).checked,"Simulation armed a live recording");
    controller.select(F::matrix_source,"live");
    controller.toggle(F::matrix_record_tx,true);
    controller.toggle(F::matrix_record_pass,true);
    controller.satellite_page(false);
    require(!controller.field(F::matrix_record_tx).checked,"TX logging survived leaving Satellite");
    require(!controller.field(F::matrix_record_pass).checked,"Recording consent survived leaving Satellite");
    controller.satellite_page(true);
    controller.toggle(F::matrix_record_pass,true);
    controller.toggle(F::matrix_record_tx,true);
    private_key=true;controller.key_changed(false);
    controller.toggle(F::matrix_record_tx,true);
    require(!controller.field(F::matrix_record_tx).checked,"Private mode retained or armed TX logging");
    require(!controller.field(F::matrix_record_pass).checked,"Recording consent crossed a key boundary");
    controller.toggle(F::matrix_record_pass,true);
    require(!controller.field(F::matrix_record_pass).checked,"Private reception armed a recording");
}

void application_checkbox_contract() {
    namespace ui=datapump::gui::ui;
    mu::SatelliteHardware station;
    station.discover=[](auto,auto) {return mu::Ic7100Usb{{},{},{},{},"No test radio"};};
    station.playback=[](const auto&) {return mu::Ic7100Playback{};};
    datapump::gui::Launch options;
    options.page=ui::Page::matrix_satellite;
    options.native_stations=false;
    datapump::gui::Application app(options,std::move(station));
    // Start establishes the normal Transceiver ownership/page context. No
    // tick or capture action is issued, so this fixture never opens audio.
    app.start();
    app.activate(ui::Command::load_amateur);
    require(app.page()==ui::Page::matrix_satellite&&
        app.field(F::matrix_source).selected=="live"&&
        app.field(F::matrix_security).selected=="amateur"&&
        !app.field(F::matrix_key).selected.empty(),
        "Application did not establish public live Satellite reception");
    const auto& declarations=ui::matrix_screen();
    const auto it=std::find_if(declarations.begin(),declarations.end(),[](const auto& control) {
        return control.page==ui::Page::matrix_satellite&&control.field==F::matrix_record_pass;
    });
    require(it!=declarations.end()&&it->kind==ui::Kind::toggle,
        "The normal Application has no Satellite record checkbox declaration");
    const auto& checkbox=*it;
    const auto shown=app.control(checkbox);
    require(shown.visible&&shown.enabled&&shown.label=="Record pass",
        "The public Satellite record checkbox was hidden or disabled");
    const auto sizing=app.window_sizing();
    const auto bounds=app.page_bounds(sizing.min_width,sizing.min_height);
    const auto layout=app.control_layout(checkbox,sizing.min_width,sizing.min_height,declarations);
    require(layout.widget.w>=20&&layout.widget.h>=20&&layout.widget.x>=bounds.x&&
        layout.widget.y>=bounds.y&&layout.widget.x+layout.widget.w<=bounds.x+bounds.w&&
        layout.widget.y+layout.widget.h<=bounds.y+bounds.h,
        "The record checkbox is clipped in the minimum-height normal GUI");
    app.toggle(checkbox,true);
    require(app.field(F::matrix_record_pass).checked,
        "Application toggle(control) did not route accepted input to Matrix recording");
    app.set_service_active(true);
    app.toggle(checkbox,false);
    require(app.field(F::matrix_record_pass).checked,
        "The recording checkbox bypassed the active service input boundary");
    app.set_service_active(false);
    app.toggle(checkbox,false);
    require(!app.field(F::matrix_record_pass).checked,
        "The Application could not clear recording consent in place");
    app.toggle(checkbox,true);
    app.activate(ui::Command::load_amateur);
    require(!app.field(F::matrix_record_pass).checked,
        "Applying a waveform key preserved earlier Application recording consent");
    app.select_page(ui::Page::console);
    app.toggle(checkbox,true);
    require(!app.field(F::matrix_record_pass).checked,
        "An off-page record checkbox bypassed Application input acceptance");
    app.select_page(ui::Page::matrix_satellite);
    app.toggle(checkbox,true);
    require(app.field(F::matrix_record_pass).checked,
        "Returning to Satellite left its recording checkbox inert");
    app.select(F::matrix_source,"simulation");
    app.toggle(checkbox,true);
    require(!app.field(F::matrix_record_pass).checked,
        "Application armed a physical recording while Simulation was selected");
    app.close();
}
}

int main()try {
    writer_contract();live_attachment_contract();session_end_contract();session_end_stage_contract();directory_reservation_contract();
    consent_contract();application_checkbox_contract();
    std::cout<<"Matrix recording PCM, provenance, loss and consent checks passed\n";
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
