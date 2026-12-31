#include "gui/tunnel/session.hpp"
#include "gui/tunnel/controller.hpp"
#include "gui/tunnel/coverage.hpp"
#include "gui/virtual_pass.hpp"

#include <algorithm>

#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/storage.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "datapump/virtual_radio/station.hpp"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <mutex>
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

// Both endpoints use only the ordinary public catalog. The first rise
// after day nine is chosen without inspecting the private flight path.
datapump::satellite::Pass test_pass() {
    datapump::tunnel::Mission mission;
    mission.station(practice_site);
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
    settings.if_capacity = settings.wide_if;
    settings.sonate_fm = !settings.wide_if;
    return settings;
}

int receiver_guest() {
    try {
        vr::start_guest();
        vr::configure(station_radio());
        auto station = vr::endpoint();
        check(station && station->guest(), "Tunnel receiver guest did not attach to its host");

        auto settings = base_settings();
        settings.live = true;
        std::stop_source stop;
        std::atomic_bool delivered = false;
        tunnel_ui::Memory memory;
        const double finish=adverse()?test_pass().end_utc+3.:0.;
        unsigned strong=0;
        bool unexpected=false;
        tunnel_ui::Events events;
        events.status = [&](std::string status) {
            std::cout << status << std::endl;
            if(!finish)return;
            if(memory.sonate_rx)strong=std::max(strong,memory.sonate_rx->strong());
            if(station->utc()>=finish)stop.request_stop();
        };
        events.received = [&](datapump::tunnel::Message message) {
            if(finish)unexpected=true;
            if (message.bytes == std::vector<std::uint8_t>(message_text.begin(), message_text.end()) &&
                !message.file && !message.save_allowed()) delivered = true;
            stop.request_stop();
        };
        tunnel_ui::run({settings, tunnel_ui::Action::monitor, {}, false}, memory, {}, events,
                       stop.get_token());
        if(finish) {
            check(!unexpected&&stop.stop_requested()&&station->utc()>=finish,
                  "Adverse virtual run decoded a page or stopped before set");
            check(strong>0&&strong<datapump::tunnel::sonate::dimensions.front(),
                  "Adverse flight did not produce partial reception below the smallest page");
            std::cerr<<"Aged virtual guest received "<<strong<<" strong positions without a page\n";
            vr::stop();
            return 0;
        }
        check(delivered, "Satellite Tunnel virtual guest did not decode the host's public page");
        if(settings.wide_if) {
            const auto received=memory.model(settings).observation_count("sonate-2");
            check(received>0&&!memory.mission.observation_count("sonate-2"),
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
    auto rise=start+120.;
    if(partial) {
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
    vr::set_speed(60);
    check(vr::skip_to(rise),"Controller skip to rise failed");
    wait([&](const auto& text){
        return panel.passive()&&text.starts_with(partial?"Partial page sent":"Transmission complete");
    });
    check(panel.field(F::tunnel_message).enabled&&panel.enabled(C::tunnel_cancel)==partial&&
          panel.field(F::tunnel_channel).enabled!=partial&&
          (panel.field(F::tunnel_status).text.find("resume")!=std::string::npos)==partial,
          "Local page outcome left the wrong draft or continuation state");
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
    // Both stations must reject an insufficient one-pass window. Even
    // partial work is impossible if either radio leg cannot be covered.
    const auto rejects=[&](tunnel_ui::Settings settings) {
        const auto later=orbit->epoch_utc()+14*86400.;
        settings.sweep_policy=tunnel_ui::SweepPolicy::page;
        check(!tunnel_ui::offer_pass(planning.mission,settings,later,5,false),
              "A short aged arc was promoted to a complete page");
        settings.sweep_policy=tunnel_ui::SweepPolicy::automatic;
        const auto partial=tunnel_ui::offer_pass(planning.mission,settings,later,5,false);
        check(!partial||(partial->plan.partial&&partial->plan.exchanges()<partial->plan.sonate_required),
              "An incomplete automatic offer lost its partial status");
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
    check(tunnel_ui::offer_pass(planning.mission,practice,aged,5,false).has_value(),
          "An otherwise usable virtual pass was limited by the old catalog reference");
    auto& simulation=planning.model(practice);
    simulation.receiver(6522);
    check(simulation.receiver()!=planning.mission.receiver()&&
          planning.model(practice).receiver()==6522,"Virtual and hardware prediction histories are not isolated");
    planning.sonate_rx=std::make_unique<datapump::tunnel::sonate::PageReceiver>(practice.keys,practice.channel);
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
    } catch(const std::exception&) {aborted=true;}
    check(keyed&&skipped&&aborted&&!keyed_station->keyed()&&keyed_station->utc()>=after,
          "A keyed clock jump did not terminate the approved transmission");
    vr::stop();

    const auto pass=test_pass();
    if(!adverse()&&!std::getenv("DATAPUMP_TEST_TUNNEL_IF")) {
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
    settings.live = true;
    settings.approved = true;
    check(planning.model(settings).receiver()==0,"A replacement virtual endpoint inherited an old fit");
    const auto now = host->utc();
    const auto approval = tunnel_ui::offer_pass(planning.mission, settings, now,
        tunnel_ui::planning_bytes(settings, payload, false), false);
    check(approval.has_value(), "no supported SONATE-2 pass is available in the local orbit catalog");
    check(approval->plan.sonate_required && approval->plan.exchanges(),
          "pass planner did not produce a scheduled SONATE-2 page");
    if(adverse()) {
        const auto& plan=approval->plan;
        const auto limit=tunnel_ui::coverage(settings,planning.mission,*datapump::tunnel::relay("sonate-2"),
                                             plan.divider,true,plan.window.open,approval->end());
        check(limit.fits()&&limit.phase_s>0&&!plan.partial&&plan.exchanges()>=plan.sonate_required&&
              plan.window.open>=pass.start_utc&&approval->end()<=pass.end_utc,
              "Expected a complete admitted page on the aged pass");
        std::cout<<"Aged plan "<<plan.exchanges()<<" positions, "<<plan.sonate_required
                 <<" required, timing allowance "<<limit.phase_s<<" s"<<std::endl;
    }

    vr::launch_guest();
    const auto guest_deadline = std::chrono::steady_clock::now() + 5s;
    while (vr::guests() != 1 && std::chrono::steady_clock::now() < guest_deadline)
        std::this_thread::sleep_for(2ms);
    check(vr::guests() == 1, "virtual Tunnel receiver guest did not join");
    // Let the guest complete its local receive startup before the planned TX.
    std::this_thread::sleep_for(250ms);

    std::atomic_bool armed = false, sender_done = false;
    std::mutex error_lock;
    std::string send_error;
    std::jthread sender([&](std::stop_token stop) {
        try {
            tunnel_ui::Events events;
            events.status = [&](std::string text) {
                if (text.find("armed ") != std::string::npos) armed = true;
                std::cout << text << std::endl;
            };
            tunnel_ui::Memory memory;
            tunnel_ui::run({settings, tunnel_ui::Action::send, payload, false, approval},
                           memory, {}, events, stop);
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

    // Exercise a skip while the scheduled send is armed, then accelerate the
    // same pass through its absolute SONATE key. Both stations share this clock.
    const datapump::gui::PassTarget target{59112,*orbit,practice_site,{},5.,true};
    const auto rise=datapump::gui::next_enabled_pass_start(std::span(&target,1),now);
    check(rise&&std::abs(*rise-pass.start_utc)<.1,"Skip did not select the intended rise");
    const double skip_time=*rise;
    check(skip_time > host->utc() + .05, "approved SONATE key is too close for an armed skip fixture");
    vr::set_speed(60);
    check(vr::skip_to(skip_time), "host rejected the armed skip to the approved pass");
    const auto jump_deadline = std::chrono::steady_clock::now() + 2s;
    while ((host->utc() < skip_time || host->speed() != 60) && std::chrono::steady_clock::now() < jump_deadline)
        std::this_thread::sleep_for(2ms);
    check(host->utc() >= skip_time && host->speed() == 60,
          "virtual host did not reach the accelerated pass after skip");

    const auto send_deadline = std::chrono::steady_clock::now() + (settings.wide_if?420s:100s);
    while (!sender_done && std::chrono::steady_clock::now() < send_deadline && !vr::disconnected()) {
        std::this_thread::sleep_for(10ms);
        if (host->utc() > approval->end() + 5.) break;
    }
    if (!sender_done) sender.request_stop();
    if (sender.joinable()) sender.join();
    {
        std::lock_guard lock(error_lock);
        check(send_error.empty(), send_error.empty() ? "Tunnel send did not complete" : send_error.c_str());
    }
    const auto reap_deadline = std::chrono::steady_clock::now() + (adverse()?12s:3s);
    while (vr::guests() && std::chrono::steady_clock::now() < reap_deadline)
        std::this_thread::sleep_for(2ms);
    check(vr::guests() == 0, "Tunnel receiver guest did not finish");
    vr::stop();
}
}

int main(int argc, char** argv) try {
    if (argc == 2 && std::string_view(argv[1]) == "--virtual-guest") return receiver_guest();
    check(argc == 1, "usage: test_virtual_tunnel [--virtual-guest]");
    run_host_case();
    std::cout << (adverse()?"virtual Satellite Tunnel adverse pass finished\n":
                            "virtual Satellite Tunnel send and receive passed\n");
    return 0;
} catch (const std::exception& error) {
    vr::stop();
    std::cerr << "virtual Satellite Tunnel test failed: " << error.what() << '\n';
    return 1;
}
