#include "gui/tunnel/session.hpp"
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
        tunnel_ui::Events events;
        events.status = [](std::string status) { std::cout << status << std::endl; };
        events.received = [&](datapump::tunnel::Message message) {
            if (message.bytes == std::vector<std::uint8_t>(message_text.begin(), message_text.end()) &&
                !message.file && !message.save_allowed()) delivered = true;
            stop.request_stop();
        };
        tunnel_ui::Memory memory;
        tunnel_ui::run({settings, tunnel_ui::Action::monitor, {}, false}, memory, {}, events,
                       stop.get_token());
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

void run_host_case() {
    check(vr::supported(), "virtual Tunnel test requires the native Linux pipe transport");
    tunnel_ui::Memory planning;
    planning.mission.station(practice_site);
    const auto orbit=planning.mission.orbit(59112);
    check(orbit.has_value(),"missing built-in SONATE-2 orbit");
    // Both kinds of station must reject an expired prediction, and a
    // valid approval must never survive a change of station identity.
    const auto later=orbit->epoch_utc()+14*86400.;
    auto physical=base_settings();
    physical.live=true;
    check(!tunnel_ui::offer_pass(planning.mission,physical,later,5,false),
          "Expired physical prediction admitted a Tunnel page");
    vr::start_host(orbit->epoch_utc());
    auto practice=base_settings();
    practice.live=true;
    check(!tunnel_ui::offer_pass(planning.mission,practice,later,5,false),
          "Expired prediction admitted a virtual Tunnel page");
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

    // Prefer duration alone, before any RF observations. A marginal pass
    // can quite legitimately yield too few positions for page recovery.
    const auto forecast=planning.mission.forecast("sonate-2",orbit->epoch_utc(),5.,48.*3600.);
    check(!forecast.passes.empty(),"No scheduled passes in the dated fixture");
    const auto& pass=*std::ranges::max_element(forecast.passes,{},[](const auto& p) {
        return p.end_utc-p.start_utc;
    });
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
    const auto reap_deadline = std::chrono::steady_clock::now() + 3s;
    while (vr::guests() && std::chrono::steady_clock::now() < reap_deadline)
        std::this_thread::sleep_for(2ms);
    check(vr::guests() == 0, "Tunnel receiver guest did not finish after its decoded page");
    vr::stop();
}
}

int main(int argc, char** argv) try {
    if (argc == 2 && std::string_view(argv[1]) == "--virtual-guest") return receiver_guest();
    check(argc == 1, "usage: test_virtual_tunnel [--virtual-guest]");
    run_host_case();
    std::cout << "virtual Satellite Tunnel send and receive passed\n";
    return 0;
} catch (const std::exception& error) {
    vr::stop();
    std::cerr << "virtual Satellite Tunnel test failed: " << error.what() << '\n';
    return 1;
}
