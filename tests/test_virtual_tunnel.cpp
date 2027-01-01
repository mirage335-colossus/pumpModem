#include "gui/tunnel/session.hpp"
#include "gui/tunnel/pass_replay.hpp"
#include "gui/tunnel/controller.hpp"
#include "gui/tunnel/coverage.hpp"
#include "gui/virtual_pass.hpp"

#include <algorithm>

#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/storage.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "datapump/virtual_radio/station.hpp"
#include "datapump/virtual_radio/diagnostics.hpp"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <vector>

using namespace std::chrono_literals;
namespace vr = datapump::virtual_radio;
namespace tunnel_ui = datapump::gui::tunnel_ui;

namespace {
void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

constexpr datapump::tunnel::Site practice_site{30.503322, -97.801092, 0.};
constexpr std::string_view message_text = "ab3pi";

bool adverse() { return std::getenv("DATAPUMP_TEST_TUNNEL_AGED")!=nullptr; }
bool dated() { return std::getenv("DATAPUMP_TEST_TUNNEL_DATED")!=nullptr; }
bool paired() { return std::getenv("DATAPUMP_TEST_TUNNEL_PAIRED")!=nullptr; }
std::string_view echo_mode() {
    const auto* value=std::getenv("DATAPUMP_TEST_TUNNEL_ECHO");
    return value?value:"";
}
bool echo_if() {return echo_mode()=="1"||echo_mode()=="1x";}

std::size_t occurrences(std::string_view report,std::string_view label) {
    std::size_t count=0;
    for(auto at=report.find(label);at!=report.npos;at=report.find(label,at+label.size()))++count;
    return count;
}

// Check the ordinary session writer at both stations. Read only the
// directory reported by this test run, never an existing user capture.
void check_capture(std::string_view status,bool host) {
    namespace fs=std::filesystem;
    constexpr std::string_view saved="Pass recording saved · ";
    const auto at=status.find(saved);
    check(at!=status.npos&&status.find(" missing")==status.npos&&
          status.find("Interrupted session")==status.npos,
          "Session did not save a complete virtual pass recording");
    status.remove_prefix(at+saved.size());
    const auto dir=fs::path(status.substr(0,status.find(" · ")));
    check(dir.parent_path()==datapump::satellite::prediction_directory().parent_path()/"tunnel-passes"&&
          dir.filename().string().starts_with("pass-"),"Unexpected session capture directory");
    const auto bytes=fs::file_size(dir/"capture.f32le");
    check(bytes&&bytes%4==0&&bytes<=900ull*48000*4&&fs::file_size(dir/"capture.tsv")>100,
          "Recorded PCM or UTC index missing");
    std::ifstream events(dir/"events.log");
    const std::string journal{std::istreambuf_iterator<char>(events),{}};
    check(journal.find("capture_summary")==journal.npos&&journal.find("virtual")!=journal.npos,
          "Incomplete virtual pass journal");
    datapump::tunnel::Mission prediction;
    prediction.station(practice_site);
    const auto expected_rx=[&](double utc) {
        const auto orbit=prediction.tracking_orbit(59112,utc);
        check(bool(orbit),"Missing predicted orbit for the Wide IF dial");
        const auto look=orbit->at(utc,practice_site);
        check(bool(look),"Missing position for the Wide IF dial");
        return 145825000.*(1.-look->range_rate_km_s/299792.458);
    };
    std::vector<std::pair<double,double>> prepared;
    if(host) {
        const auto played=occurrences(journal,"\tplayed\\t");
        // A calendar row has four fields after "quiet". The individual
        // receive controls share its label and carry many more columns.
        std::size_t quiet_keys=0;
        std::istringstream rows(journal);
        for(std::string line;std::getline(rows,line);)
            if(line.find("\tquiet\\t")!=line.npos&&occurrences(line,"\\t")==4)++quiet_keys;
        check(played>0&&played+occurrences(journal,"\tmissed_key\\t")==64&&
              quiet_keys==32&&journal.find("\tpass_end\\t")!=journal.npos,
              "Session recording lost a transmission, quiet key or pass summary");
        if(echo_if()) {
            const auto* relay=datapump::tunnel::relay("sonate-2");
            check(relay&&played==64&&occurrences(journal,"\techo_if\\t")==played,
                  "Wide IF echo processing missed a scheduled key or its journal row");
            check(occurrences(journal,"\techo_center\\t")>=2&&occurrences(journal,"\techo_carrier\\t")>=2,
                  "No independent carrier confirmation in the played echo train");
            std::istringstream log(journal);
            std::string row;
            while(std::getline(log,row)) {
                const auto pos=row.find("\techo_if\\t");
                if(pos==row.npos)continue;
                auto detail=row.substr(pos+1);
                for(auto i=detail.find("\\t");i!=row.npos;i=detail.find("\\t",i+1))detail.replace(i,2," ");
                std::istringstream fields(detail);
                std::string event,profile,policy;
                double key,dial,bias;
                check((fields>>event>>key>>dial>>bias>>profile>>policy)&&key>0.&&profile=="Rapid"&&
                      std::abs(dial-expected_rx(key+2.))<10.&&dial==std::round(dial)&&
                      bias==0.&&policy=="doppler",
                      "Echo journal lost the UTC key, Doppler-tuned IF center, correction or Rapid profile");
                prepared.emplace_back(key,dial);
            }
        }
    }
    if(echo_if()) {
        std::ifstream map(dir/"capture.tsv");
        std::string row;
        check(bool(std::getline(map,row)),"Missing raw Wide IF index");
        unsigned gaps=0;
        double prior=0.,last_dial=0.,lo=1e30,hi=0.;
        std::size_t next=0;
        while(std::getline(map,row)) {
            std::istringstream fields(row);
            unsigned seq,count,offset;
            double utc,dial;
            std::string mode;
            bool gap;
            check((fields>>seq>>utc>>dial>>mode>>gap>>offset>>count)&&mode=="IF"&&
                  utc>prior&&count&&count<=48000&&dial==std::round(dial),
                  "Invalid Wide IF samples or tuning metadata");
            // A held center need not equal the instantaneous prediction.
            // Every actual frequency step must break the sample history.
            if(last_dial!=dial) {
                check(gap&&std::abs(dial-expected_rx(utc))<=500.,
                      "IF step lacked a capture gap or left the Doppler curve");
                last_dial=dial;
            }
            if(next<prepared.size()&&utc>=prepared[next].first+1.) {
                check(utc<=prepared[next].first+2.56&&dial==prepared[next].second&&gap,
                      "First post-PTT IF samples did not retain their prepared RX dial");
                ++next;
            }
            if(next&&utc<prepared[next-1].first+2.56)
                check(dial==prepared[next-1].second,"IF changed dial during a scheduled reply");
            lo=std::min(lo,dial);
            hi=std::max(hi,dial);
            prior=utc;
            gaps+=gap;
        }
        check(next==prepared.size()&&gaps>=prepared.size()&&hi-lo>100.,
              "Missing echo gaps or Doppler dial motion");
    }
    if(!host||echo_if()) {
        check(journal.find("\tverified\\t")!=journal.npos&&
              occurrences(journal,"\tscheduled\\t")>=54,
              "Receive journal lacks scheduled decisions or verified delivery");
        if(echo_if())check(journal.find("profile\\tRapid")!=journal.npos,
                           "Echo guest recording did not retain its Rapid receive profile");
        // Reopen only the receiver's real capture with an empty listener.
        // No live observations or sender data enter replay.
        tunnel_ui::Settings replay;
        replay.sonate_auto=true;
        tunnel_ui::Events sink;
        unsigned pages=0;
        sink.received=[&](const datapump::tunnel::Message& page) {
            check(!page.file&&!page.authenticated&&!page.save_allowed()&&
                  std::ranges::equal(page.bytes,message_text),"Wrong virtual recording delivery");
            ++pages;
        };
        const auto result=tunnel_ui::replay_pass(dir/"capture.tsv",replay,sink,{});
        std::cout<<(host?"Host ":"Guest ")<<result<<std::endl;
        check(pages==1&&result.find(echo_if()?"Rapid ":"Balanced ")!=result.npos,
              "Fresh Auto replay did not recover the recorded page exactly once");
    }
    events.close();
    for(const char* file:{"capture.f32le","capture.tsv","events.log"})fs::remove(dir/file);
    fs::remove(dir);
}

// Both endpoints use only the ordinary public catalog. The first rise
// after day nine is chosen without inspecting the private flight path.
datapump::satellite::Pass test_pass() {
    datapump::tunnel::Mission mission;
    mission.station(practice_site);
    if(dated()) {
        // Approximate the reported pass at the public test site. Never give
        // either radio an orbit fit, received symbols or private simulator data.
        constexpr double peak=1798714297.; // 2026-12-31 10:51:37 UTC
        const auto forecast=mission.forecast("sonate-2",peak-600.,5.,1200.);
        for(const auto& pass:forecast.passes)
            if(pass.start_utc<peak&&peak<pass.end_utc)return pass;
        throw std::runtime_error("Reported pass is absent from this orbit catalog");
    }
    const auto epoch=mission.orbit(59112).value().epoch_utc();
    const auto forecast=mission.forecast("sonate-2",epoch+(adverse()?9.:0.)*86400.,5.,48.*3600.);
    check(!forecast.passes.empty(),"No scheduled passes in the dated fixture");
    if(adverse())return forecast.passes.front();
    return *std::ranges::max_element(forecast.passes,{},[](const auto& p) {
        return p.end_utc-p.start_utc;
    });
}

vr::Radio station_radio() {
    const auto offsets=vr::oscillator_errors();
    std::cout<<"Station offsets in ppm, sample "<<offsets.sample_ppm<<" RF "<<offsets.rf_ppm<<std::endl;
    vr::Radio radio;
    // Auto obtains the active packet service through the session's rig plan.
    radio.norad = 0;
    radio.power_w = 50.;
    radio.site_valid = radio.tx_site_valid = 1;
    radio.latitude = radio.tx_latitude = practice_site.latitude_deg;
    radio.longitude = radio.tx_longitude = practice_site.longitude_deg;
    radio.altitude_m = radio.tx_altitude_m = practice_site.altitude_m;
    radio.noise_db = -60;
    return radio;
}

tunnel_ui::Settings base_settings() {
    tunnel_ui::Settings settings;
    settings.site = practice_site;
    settings.virtual_station=vr::endpoint();
    settings.target = "sonate-2";
    settings.callsign = "AB3PI";
    settings.wide_if = std::getenv("DATAPUMP_TEST_TUNNEL_IF")!=nullptr;
    if(echo_if())settings.wide_if=true;
    settings.if_capacity = settings.wide_if;
    settings.sonate_fm = !settings.wide_if;
    if(echo_if()) {
        settings.sonate_profile=datapump::tunnel::sonate::Profile::rapid;
        settings.echo=true;
        settings.record_pass=true;
    }
    return settings;
}

int receiver_guest() {
    try {
        vr::start_guest();
        vr::configure(station_radio());
        auto station = vr::endpoint();
        check(station && station->guest(), "Tunnel receiver guest did not attach to its host");

        auto settings = base_settings();
        if(paired()) {
            settings.sonate_profile=datapump::tunnel::sonate::Profile::balanced;
            settings.record_pass=true;
        }
        if(dated())settings.target="auto";
        settings.live = true;
        std::stop_source stop;
        std::atomic_bool delivered = false;
        tunnel_ui::Memory memory;
        const double finish=(adverse()||dated())?test_pass().end_utc+3.:0.;
        unsigned strong=0;
        bool unexpected=false;
        tunnel_ui::Events events;
        std::string saved;
        events.status = [&](std::string status) {
            if(status.find("Pass recording saved")!=status.npos)saved=status;
            std::cout << status << std::endl;
            // At high requested speeds the producer normally fills the
            // bounded practice queue. The scene can wait for the guest.
            if(memory.sonate_rx&&!stop.stop_requested()) {
                for(unsigned i=0;i<memory.sonate_rx->size();++i) {
                    const auto& branch=memory.sonate_rx->at(i);
                    check(!branch.pass().refinement_limited&&!branch.last_pass().refinement_limited,
                          "Virtual backpressure discarded scheduled receiver analysis");
                }
            }
            if(!finish)return;
            if(memory.sonate_rx)strong=std::max(strong,memory.sonate_rx->strong());
            if(station->utc()>=finish)stop.request_stop();
        };
        events.received = [&](datapump::tunnel::Message message) {
            if(adverse())unexpected=true;
            if (message.bytes == std::vector<std::uint8_t>(message_text.begin(), message_text.end()) &&
                !message.file && !message.save_allowed()) delivered = true;
            stop.request_stop();
        };
        tunnel_ui::run({settings, tunnel_ui::Action::monitor, {}, false}, memory, {}, events,
                       stop.get_token());
        if(paired()||echo_if())check_capture(saved,false);
        const auto report=vr::bug_report();
        const auto decision=report.find(" Tunnel strong CPU ");
        check(decision!=report.npos,"No strong guest decision in the local report");
        const auto line=std::string_view(report).substr(decision,report.find('\n',decision)-decision);
        check(report.find("Virtual guest")!=std::string::npos&&
              line.find(" sat=59112 p=")!=line.npos&&
              line.find(" vote=")!=line.npos&&line.find(" ratio=")!=line.npos&&
              line.find(" tracked=")!=line.npos&&line.find(" peak_backlog_samples=")!=line.npos&&
              line.find(" stream_breaks=")!=line.npos&&report.find(" RF-window ")==report.npos&&
              report.find(message_text)==std::string::npos&&report.find("AB3PI")==std::string::npos&&
              report.find(" relayed ")==std::string::npos,
              "Virtual receiver report lacks observations or exposed payload/identity/host state");
        std::cerr<<"Local guest decisions "<<occurrences(report," Tunnel strong ")
                 <<" strong, "<<occurrences(report," Tunnel weak ")<<" weak, "
                 <<occurrences(report," Tunnel erasure ")<<" erasures\n";
        if(dated())std::cerr<<report<<std::flush;
        if(adverse()||(dated()&&!delivered)) {
            check(report.find(" correct=")==std::string::npos,
                  "A failed reception claimed verified FSK coordinates");
            check(!unexpected&&stop.stop_requested()&&station->utc()>=finish,
                  "Adverse virtual run decoded a page or stopped before set");
            check(dated()||(strong>0&&strong<datapump::tunnel::sonate::dimensions.front()),
                  "Adverse flight did not produce partial reception below the smallest page");
            std::cerr<<(adverse()?"Aged virtual":"Dated virtual")<<" guest received "
                     <<strong<<" strong positions without a page\n";
            vr::stop();
            return 0;
        }
        check(delivered, "Satellite Tunnel virtual guest did not decode the host's public page");
        check(report.find(" correct=")!=std::string::npos&&report.find(" correct=none")==std::string::npos,
              "Delivered page lacked verified position evidence");
        if(settings.wide_if) {
            const auto received=memory.model(settings).observation_count("sonate-2");
            // The dedicated passive IF test also requires a private fit.
            // The Rapid guest stops at page delivery, which can precede
            // the first independent motion-qualified RF observation.
            check((echo_if()||received>0)&&!memory.mission.observation_count("sonate-2"),
                  "Expected private RF measurements only in the listening guest's practice history");
            std::cout<<"Guest private carrier observations "<<received<<std::endl;
        }
        std::cerr << "virtual Tunnel guest decoded the scheduled page\n";
        vr::stop();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "virtual Tunnel guest failed: " << error.what() << '\n';
        vr::stop();
        return 2;
    }
}

// A sender with no listening guest must finish on its own. Exercise the
// controller and the automatic return to RX, including an operator edit
// immediately after playback, without using any receiver event as an ACK.
void check_sender_controls(double start,bool partial) {
    using F=datapump::gui::ui::Field;
    using C=datapump::gui::ui::Command;
    vr::start_host(start);
    vr::configure(station_radio());
    tunnel_ui::Controller panel({},true);
    panel.show(true,practice_site,"AB3PI");
    const bool retain=paired()&&!partial;
    if(retain) {
        panel.select(F::tunnel_sonate_profile,"balanced");
        panel.toggle(F::tunnel_multipass,true);
    }
    auto rise=start+120.;
    if(partial) {
        panel.select(F::tunnel_sonate_profile,"sensitive");
        panel.select(F::tunnel_pass_use,"10");
        // The percentage planner may prefer a later pass with more slack.
        // Locate that pass with the public planner, independent of RF truth.
        datapump::tunnel::Mission catalog;
        catalog.station(practice_site);
        auto settings=base_settings();
        settings.live=settings.wide_if=settings.if_capacity=true;
        settings.sonate_fm=false;
        settings.sweep_policy=tunnel_ui::SweepPolicy::pass_budget;
        settings.pass_percent=10;
        const auto offer=tunnel_ui::offer_pass(catalog,settings,start,2,false);
        check(offer&&offer->plan.partial,"Missing partial controller fixture");
        for(const auto& p:catalog.forecast("sonate-2",start,5.,86400.).passes)
            if(p.start_utc<=offer->plan.window.open&&p.end_utc>=offer->end())rise=p.start_utc;
    }
    panel.edit(F::tunnel_message,std::string(message_text));
    panel.poll(true);
    check(panel.enabled(C::tunnel_transmit),"Missing virtual controller pass");
    const auto& preview=panel.field(F::tunnel_rate).text;
    check(preview.find("54 correct positions needed")!=std::string::npos&&
          (preview.find("erasures")!=std::string::npos)!=partial,
          "Missing or misleading scheduled page budget");
    panel.activate(C::tunnel_transmit);
    const auto wait=[&](auto condition) {
        const auto until=std::chrono::steady_clock::now()+35s;
        while(std::chrono::steady_clock::now()<until) {
            panel.poll(true);
            if(condition(panel.field(F::tunnel_status).text))return;
            if(panel.passive())break;
            std::this_thread::sleep_for(20ms);
        }
        throw std::runtime_error("Controller did not reach expected state: "+panel.field(F::tunnel_status).text);
    };
    wait([](const auto& text){return text.find("armed ")!=std::string::npos;});
    check(!panel.field(F::tunnel_message).enabled&&panel.field(F::tunnel_map_projection).enabled,
          "Armed send allowed editing or blocked map navigation");
    using B=datapump::gui::ui::Bitmap;
    panel.select(F::tunnel_map_projection,"sky");
    auto map=panel.bitmap_revision(B::tunnel_map);
    auto waterfall=panel.bitmap_revision(B::tunnel_waterfall);
    auto last_map=std::chrono::steady_clock::now();
    double longest=0.;
    unsigned maps=0,independent=0;
    vr::set_speed(60);
    check(vr::skip_to(rise),"Controller skip to rise failed");
    wait([&](const auto& text){
        const auto sky=panel.bitmap_revision(B::tunnel_map);
        const auto spectrum=panel.bitmap_revision(B::tunnel_waterfall);
        const auto now=std::chrono::steady_clock::now();
        longest=std::max(longest,std::chrono::duration<double>(now-last_map).count());
        if(sky!=map) {
            ++maps;
            last_map=now;
        } else if(spectrum!=waterfall)++independent;
        map=sky;
        waterfall=spectrum;
        return panel.passive()&&text.starts_with(partial?"Partial page sent":"Transmission complete");
    });
    if(!partial) {
        std::cerr<<"Host display during scheduled playback: "<<maps<<" sky updates, "
                 <<independent<<" independent waterfall updates, maximum observed map interval "
                 <<longest<<" s\n";
        check(panel.field(F::tunnel_map_projection).selected=="sky"&&maps>=2&&independent,
              "Scheduled playback stalled the sky view or tied map refresh to every audio update");
    }
    const bool pending=partial||retain;
    check(panel.field(F::tunnel_message).enabled&&panel.enabled(C::tunnel_cancel)==pending&&
          panel.field(F::tunnel_channel).enabled!=pending&&
          (panel.field(F::tunnel_status).text.find("resume")!=std::string::npos)==pending,
          "Local page outcome left the wrong draft or continuation state");
    check(panel.field(F::tunnel_message).text==(pending?message_text:std::string_view{}),
          "Completed local playback retained its draft or partial playback erased it");
    panel.edit(F::tunnel_message,"QSL?");
    check(panel.field(F::tunnel_message).text=="QSL?"&&panel.field(F::tunnel_channel).enabled&&
          panel.enabled(C::tunnel_transmit)&&!panel.enabled(C::tunnel_cancel)&&!vr::endpoint()->keyed(),
          "New message retained a prior continuation or approval");
    panel.show(false);
    vr::stop();
}

void run_host_case() {
    check(vr::supported(), "virtual Tunnel test requires the native Linux pipe transport");
    tunnel_ui::Memory planning;
    planning.mission.station(practice_site);
    const auto orbit=planning.mission.orbit(59112);
    check(orbit.has_value(),"missing built-in SONATE-2 orbit");
    // Both stations must reject an insufficient one-pass window.
    const auto rejects=[&](tunnel_ui::Settings settings) {
        const auto later=orbit->epoch_utc()+14*86400.;
        settings.sweep_policy=tunnel_ui::SweepPolicy::page;
        check(!tunnel_ui::offer_pass(planning.mission,settings,later,5,false),
              "A short aged arc was promoted to a complete page");
        settings.sweep_policy=tunnel_ui::SweepPolicy::automatic;
        check(!tunnel_ui::offer_pass(planning.mission,settings,later,5,false),
              "Automatic scheduling offered an incomplete page");
        check(!tunnel_ui::offer_pass(planning.mission,settings,later+7*86400.,5,false),
              "Excessive timing uncertainty still admitted a packet");
        settings.shift_ppm=12.;
        check(!tunnel_ui::offer_pass(planning.mission,settings,later,5,false),
              "An out-of-band uplink admitted a partial offer");
    };
    auto physical=base_settings();
    physical.live=true;
    rejects(physical);
    vr::start_host(orbit->epoch_utc());
    auto practice=base_settings();
    practice.live=true;
    rejects(practice);
    const auto aged=orbit->epoch_utc()+6.*86400.;
    auto explicit_page=practice;
    explicit_page.sweep_policy=tunnel_ui::SweepPolicy::page;
    check(tunnel_ui::offer_pass(planning.mission,explicit_page,aged,5,false).has_value(),
          "An otherwise usable virtual pass was limited by the old catalog reference");
    const auto earlier=tunnel_ui::offer_pass(planning.mission,practice,orbit->epoch_utc()+3.*86400.,5,false);
    check(earlier&&earlier->plan.practice_positions&&
          *earlier->plan.practice_positions>=earlier->plan.sonate_required+4,
          "Virtual Auto lost the usable older orbit or omitted the repair reserve");
    auto weak=practice;
    weak.tx_power.watts=.1;
    check(!tunnel_ui::offer_pass(planning.mission,weak,orbit->epoch_utc(),2,false),
          "Virtual Auto approved an inadequate uplink");
    for(double volume:{.1,.5,1.5,1.75}) {
        auto bad_drive=practice;
        bad_drive.volume=volume;
        check(!tunnel_ui::offer_pass(planning.mission,bad_drive,orbit->epoch_utc(),2,false),
              "Virtual Auto approved an underdriven or clipped packet");
    }
    auto noisy=practice;
    noisy.practice_noise_db=30;
    check(!tunnel_ui::offer_pass(planning.mission,noisy,orbit->epoch_utc(),2,false),
          "Virtual Auto ignored the selected noise floor");
    auto& simulation=planning.model(practice);
    simulation.receiver(6522);
    check(simulation.receiver()!=planning.mission.receiver()&&
          planning.model(practice).receiver()==6522,"Virtual and hardware prediction histories are not isolated");
    planning.sonate_rx=std::make_unique<datapump::tunnel::sonate::ProfileReceiver>(
        practice.keys,practice.channel,false,practice.sonate_profile,true);
    planning.watch.try_emplace(59112);
    planning.if_capacity=true;
    planning.model(physical);
    check(!planning.sonate_rx&&planning.watch.empty()&&!planning.if_capacity,
          "Practice page, probe history or IF capacity leaked to a physical receiver");
    check(planning.model(practice).receiver()==6522,"Switching away discarded the private practice fit");
    bool refused=false;
    try {simulation.save_learning(datapump::satellite::prediction_directory(),aged);}
    catch(const std::logic_error&) {refused=true;}
    check(refused,"Virtual measurements could be saved as physical observations");
    auto old=tunnel_ui::offer_pass(planning.mission,practice,orbit->epoch_utc(),5,false);
    check(old.has_value(),"Missing valid virtual pass approval");
    // A skip while a packet is actually being played may interrupt that
    // packet. It must release PTT and cannot transfer consent to a later pass.
    practice.approved=true;
    vr::configure(station_radio());
    const auto keyed_station=vr::endpoint();
    const auto after=old->end()+10;
    check(vr::skip_to(old->plan.window.open-6.),"Could not prepare a keyed skip");
    vr::set_speed(6);
    const auto deadline=std::chrono::steady_clock::now()+2s;
    while(keyed_station->utc()<old->plan.window.open-6.&&std::chrono::steady_clock::now()<deadline)
        std::this_thread::sleep_for(1ms);
    check(keyed_station->utc()>=old->plan.window.open-6.,"Keyed skip fixture did not advance");
    bool keyed=false,skipped=false,aborted=false;
    tunnel_ui::Events interrupt;
    interrupt.status=[](auto) {};
    interrupt.transmit_samples=[&](auto,bool) {
        if(!keyed) {
            keyed=keyed_station->keyed();
            vr::set_speed(60);
        } else if(!skipped&&keyed_station->speed()==60) {
            skipped=vr::skip_to(after);
        }
    };
    const std::vector<std::uint8_t> payload(message_text.begin(),message_text.end());
    tunnel_ui::Memory interrupted;
    try {
        tunnel_ui::run({practice,tunnel_ui::Action::send,payload,false,old},interrupted,{},interrupt,{});
    } catch(const std::exception& e) {
        if(!keyed||!skipped)std::cerr<<"Unexpected pre-skip failure: "<<e.what()<<'\n';
        aborted=true;
    }
    check(keyed&&skipped&&aborted&&!keyed_station->keyed()&&keyed_station->utc()>=after,
          "A keyed clock jump did not terminate the approved transmission");
    vr::stop();

    const auto pass=test_pass();
    if(!echo_if()&&!adverse()&&!dated()&&!std::getenv("DATAPUMP_TEST_TUNNEL_IF")) {
        check_sender_controls(pass.start_utc-120.,false);
        check_sender_controls(pass.start_utc-120.,true);
    }
    vr::start_host(pass.start_utc-120.);
    bool discovered=false;
    datapump::gui::matrix_ui::SatelliteHardware changed;
    changed.discover=[&](auto,auto) {
        discovered=true;
        return datapump::gui::matrix_ui::virtual_ic7100_usb();
    };
    bool rejected=false;
    try {(void)tunnel_ui::await_station(*old,changed,planning,{},{});}
    catch(const std::exception&) {rejected=true;}
    check(rejected&&!discovered,"A virtual approval transferred to a replacement station");
    auto host = vr::endpoint();
    check(host && !host->guest(), "virtual Tunnel test has no host endpoint");
    vr::configure(station_radio());

    auto settings = base_settings();
    if(echo_if()) {
        // Keep the host's passive preset on FM-D. Echo reception must select
        // Wide IF from the scheduled echo path itself.
        settings.wide_if=false;
        settings.if_capacity=false;
        settings.sonate_fm=true;
    }
    if(paired()) {
        settings.sonate_profile=datapump::tunnel::sonate::Profile::balanced;
        settings.record_pass=true;
    }
    if(dated())settings.target="auto";
    settings.live = true;
    settings.approved = true;
    check(planning.model(settings).receiver()==0,"A replacement virtual endpoint inherited an old fit");
    const auto now = host->utc();
    if(adverse()) {
        // The horizon and ordinary pointing checks allow this particular
        // pass. Auto must move on. Exercise the same adverse receiver on
        // the operator's explicit one-page setting, with all RF gates intact.
        const auto auto_offer=tunnel_ui::offer_pass(planning.mission,settings,now,2,false);
        check(!auto_offer||auto_offer->plan.window.open>=pass.end_utc,
              "Virtual Auto approved the known adverse pass");
        settings.sweep_policy=tunnel_ui::SweepPolicy::page;
    }
    const auto approval = tunnel_ui::offer_pass(planning.mission, settings, now,
        tunnel_ui::planning_bytes(settings, payload, false), false);
    check(approval.has_value(), "no supported SONATE-2 pass is available in the local orbit catalog");
    check(approval->plan.sonate_required && approval->plan.exchanges(),
          "pass planner did not produce a scheduled SONATE-2 page");
    if(paired()) {
        check(approval->plan.sonate_profile==datapump::tunnel::sonate::Profile::balanced&&
              approval->plan.active_fields*2>=approval->plan.sonate_required&&
              approval->plan.expected_positions>=approval->plan.sonate_required&&
              approval->plan.exchanges()==96&&approval->plan.active_fields==64,
              "paired host/guest integration did not approve the 64-field balanced calendar");
    }
    // As in Controller::activate, freeze the Auto choice at approval.
    settings.target=approval->relay_id;
    if(adverse()||dated()) {
        const auto& plan=approval->plan;
        const auto limit=tunnel_ui::coverage(settings,planning.mission,*datapump::tunnel::relay("sonate-2"),
                                             plan.divider,true,plan.window.open,approval->end());
        std::cout<<"Dated plan "<<plan.exchanges()<<" positions, "<<plan.sonate_required
                 <<" required, timing allowance "<<limit.phase_s<<" s, fits="<<limit.fits()
                 <<", relative start "<<plan.window.open-pass.start_utc
                 <<" s, end "<<approval->end()-pass.end_utc<<" s"<<std::endl;
        check(limit.fits()&&(!adverse()||limit.phase_s>0)&&!plan.partial&&plan.exchanges()>=plan.sonate_required&&
              plan.window.open>=pass.start_utc&&approval->end()<=pass.end_utc,
              "Expected a complete admitted page on the selected pass");
    }

    vr::launch_guest();
    const auto guest_deadline = std::chrono::steady_clock::now() + 5s;
    while (vr::guests() != 1 && std::chrono::steady_clock::now() < guest_deadline)
        std::this_thread::sleep_for(2ms);
    check(vr::guests() == 1, "virtual Tunnel receiver guest did not join");
    // Let the guest complete its local receive startup before the planned TX.
    std::this_thread::sleep_for(250ms);

    std::atomic_bool armed = false, sender_done = false;
    std::atomic_bool local_echo_delivered = false;
    std::mutex error_lock;
    std::string send_error;
    std::jthread sender([&](std::stop_token stop) {
        try {
            tunnel_ui::Events events;
            std::string saved;
            events.status = [&](std::string text) {
                if(text.find("Pass recording saved")!=text.npos)saved=text;
                if (text.find("armed ") != std::string::npos) armed = true;
                std::cout << text << std::endl;
            };
            events.received = [&](const datapump::tunnel::Message& message) {
                check(message.bytes==std::vector<std::uint8_t>(message_text.begin(),message_text.end())&&
                      !message.file&&!message.authenticated&&!message.save_allowed(),
                      "Wide IF echo decoder exposed a nonmatching or trusted message");
                local_echo_delivered=true;
            };
            tunnel_ui::Memory memory;
            tunnel_ui::run({settings, tunnel_ui::Action::send, payload, false, approval},
                           memory, {}, events, stop);
            if(paired()||echo_if())check_capture(saved,true);
            if(echo_if()) {
                check(local_echo_delivered,
                      "Scheduled FM-D transmission was not independently decoded from its Wide IF echo");
                check(!memory.model(settings).observation_count("sonate-2")&&
                      !memory.mission.observation_count("sonate-2"),
                      "Local echoes trained the orbit of the virtual or physical station");
            }
            check(!memory.tx.pending()&&memory.tx.records.empty(),
                  "Completed local playback locked the next message behind a retry");
        } catch (const std::exception& error) {
            std::lock_guard lock(error_lock);
            send_error = error.what();
        }
        sender_done = true;
    });

    const auto armed_deadline = std::chrono::steady_clock::now() + 5s;
    while (!armed && std::chrono::steady_clock::now() < armed_deadline)
        std::this_thread::sleep_for(2ms);
    if(!armed) {
        std::lock_guard lock(error_lock);
        throw std::runtime_error("Tunnel sender did not arm the approved page. "+send_error);
    }

    // Skip while the scheduled send is armed. Both stations share this clock.
    const datapump::gui::PassTarget target{59112,*orbit,practice_site,{},5.,true};
    const auto rise=datapump::gui::next_enabled_pass_start(std::span(&target,1),now);
    check(rise&&std::abs(*rise-pass.start_utc)<.1,"Skip did not select the intended rise");
    const double skip_time=*rise;
    check(skip_time > host->utc() + .05, "approved SONATE key is too close for an armed skip fixture");
    const auto speed=echo_mode()=="1x"?1u:60u;
    vr::set_speed(speed);
    check(vr::skip_to(skip_time), "host rejected the armed skip to the approved pass");
    const auto jump_deadline = std::chrono::steady_clock::now() + 2s;
    while ((host->utc() < skip_time || host->speed() != speed) && std::chrono::steady_clock::now() < jump_deadline)
        std::this_thread::sleep_for(2ms);
    check(host->utc() >= skip_time && host->speed() == speed,
          "virtual host did not reach the requested pass speed after skip");

    const auto send_deadline = std::chrono::steady_clock::now() +
        (speed==1?650s:(settings.wide_if||echo_if())?420s:100s);
    while (!sender_done && std::chrono::steady_clock::now() < send_deadline && !vr::disconnected()) {
        std::this_thread::sleep_for(10ms);
        // The approved UTC window still controls every playback in the
        // session. At 60x the post-stop echo search can easily outlast
        // five simulated seconds. Bound that work by wall time above.
        if (!echo_if()&&host->utc() > approval->end() + 5.) break;
    }
    if (!sender_done) sender.request_stop();
    if (sender.joinable()) sender.join();
    {
        std::lock_guard lock(error_lock);
        check(send_error.empty(), send_error.empty() ? "Tunnel send did not complete" : send_error.c_str());
    }
    // The opt-in recording cases run a second full receiver on disk
    // after closing capture. Keep the live playback deadline unchanged.
    const auto reap_deadline = std::chrono::steady_clock::now() +
        ((paired()||echo_if())?120s:dated()?90s:adverse()?12s:3s);
    while (vr::guests() && std::chrono::steady_clock::now() < reap_deadline)
        std::this_thread::sleep_for(2ms);
    check(vr::guests() == 0, "Tunnel receiver guest did not finish");
    // Local playback finishes before the last RF observation window closes.
    const auto settled=std::chrono::steady_clock::now()+4s;
    while(host->utc()<approval->end()+.05&&std::chrono::steady_clock::now()<settled)
        std::this_thread::sleep_for(2ms);
    const auto report=vr::bug_report();
    if(dated())std::cout<<report<<std::flush;
    const auto windows=occurrences(report," relay RF-window ");
    const auto missed=occurrences(report," Tunnel missed-key ");
    check(windows+missed==approval->plan.active_fields&&occurrences(report,"x relay ")==2*windows,
          "Host did not account for every scheduled key, relay outcome and RF window");
    // Only the echo option permits local votes during the simplex train.
    const auto first_relay=report.find("x relay ");
    if(echo_if()) {
        const auto decision=report.find(" Tunnel strong CPU ");
        check(decision!=report.npos,"No strong echo decision in the sender report");
        const auto line=std::string_view(report).substr(decision,report.find('\n',decision)-decision);
        check(line.find(" sat=59112 p=")!=line.npos&&line.find(" profile=Rapid")!=line.npos&&
              line.find(" vote=")!=line.npos&&line.find(" peak_backlog_samples=")!=line.npos,
              "Sender echo report lost field, vote or backlog information");
    }
    check(report.find("Tunnel TX-played CPU n10=4")!=std::string::npos&&
          report.find("relay relayed CPU sat=59112")!=std::string::npos&&
          report.find(" uplink_dBm=")!=report.npos&&report.find(" drive_pct=100")!=report.npos&&
          report.find(" RF-window CPU sat=59112 p=")!=report.npos&&
          report.find(" modeled_CN0_dBHz~")!=report.npos&&first_relay!=report.npos&&
          (echo_if()||report.find(" vote=",first_relay)==report.npos)&&
          report.find(message_text)==std::string::npos&&report.find("AB3PI")==std::string::npos&&
          (echo_if()||report.find(" correct=")==std::string::npos),
          "Sender report lost local transmission or included remote, personal or payload data");
    std::cout<<"Local relay emissions "<<occurrences(report," relay relayed ")<<'\n';
    vr::stop();
}
}

int main(int argc, char** argv) try {
    if (argc == 2 && std::string_view(argv[1]) == "--virtual-guest") return receiver_guest();
    check(argc == 1, "usage: test_virtual_tunnel [--virtual-guest]");
    check(!echo_if()||(!paired()&&!adverse()&&!dated()),"Select only one virtual Tunnel fixture");
    run_host_case();
    std::cout << (dated()?"virtual Satellite Tunnel dated measurement finished\n":
                  adverse()?"virtual Satellite Tunnel adverse pass finished\n":
                            "virtual Satellite Tunnel send and receive passed\n");
    return 0;
} catch (const std::exception& error) {
    vr::stop();
    std::cerr << "virtual Satellite Tunnel test failed: " << error.what() << '\n';
    return 1;
}
