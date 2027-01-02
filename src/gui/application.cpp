#include "application.hpp"
#include "prediction_manager.hpp"
#include "transceiver.hpp"
#include "virtual_recording.hpp"
#include "virtual_settings.hpp"
#include "virtual_pass.hpp"
#include "datapump/virtual_radio/station.hpp"
#include "datapump/virtual_radio/diagnostics.hpp"
#include "satellite_scale.hpp"
#include "satellite_clock.hpp"
#include "satellite_views.hpp"
#include "datapump/satellite/observation_exchange.hpp"
#include "datapump/satellite/passive.hpp"
#include "local_access.hpp"
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
#include "matrix/ic7100_usb.hpp"
#include "datapump/satellite/rig.hpp"
#include <unistd.h>
#endif
#include "controller.hpp"
#include "fast/clock_command.hpp"
#include "fast/clock_control.hpp"
#include "fast/controller.hpp"
#include "fast/screen.hpp"
#include "legacy/controller.hpp"
#include "legacy/plots.hpp"
#include "legacy/satellite_panel.hpp"
#include "legacy/screen.hpp"
#include "matrix/controller.hpp"
#include "matrix/activity_window.hpp"
#include "matrix/screen.hpp"
#include "tunnel/controller.hpp"
#include "tunnel/screen.hpp"
#include "recovery/controller.hpp"
#include "plot_render.hpp"
#include "gui_smoke.hpp"
#include "../audio_trace.hpp"
#include "audio_diagnostic.hpp"
#include <condition_variable>
#include <future>
#include <thread>
#include <cstdio>
#include <cstdlib>
#include "text_policy.hpp"
#include "screen_overlay.hpp"
#include "datapump/satellite/storage.hpp"
#include "datapump/satellite/orbit_update.hpp"
#include "datapump/tuning.hpp"
#include "datapump/offline.hpp"
#include <algorithm>
#include <chrono>
#include <charconv>
#include <limits>
#include <cmath>
#include <iostream>
#include <map>
#include <stdexcept>

namespace datapump::gui {
using Clock=std::chrono::steady_clock;
namespace {
double host_utc() {
    return virtual_radio::utc_now();
}
matrix_ui::SatelliteHardware station_hardware(matrix_ui::SatelliteHardware hardware) {
    const auto original=hardware.satellite_clock;
    hardware.satellite_clock=[original] {
        return original&&!virtual_radio::active()?original():host_utc();
    };
    return hardware;
}
bool is_matrix_page(ui::Page page) {
    return page==ui::Page::matrix_satellite||page==ui::Page::matrix_setup||page==ui::Page::matrix_simulation||
           page==ui::Page::matrix_processing||page==ui::Page::matrix_transmission||
           page==ui::Page::matrix_fhss||page==ui::Page::matrix_test_suite;
}
bool starts_in_matrix(const Launch& launch) {
    if(launch.page==ui::Page::fast_modem||launch.page==ui::Page::fast_simulation||
       launch.page==ui::Page::tunnel_satellite||launch.page==ui::Page::tunnel_live)return false;
    return launch.matrix_link||is_matrix_page(launch.page)||launch.simulation||launch.simulation_only||launch.smoke;
}
constexpr WindowSizing matrix_window_sizing{
    .width=ui::default_width,.height=ui::matrix_default_height,
    .min_width=ui::min_width,.min_height=ui::matrix_min_height,.fit_display_height=true};
constexpr WindowSizing map_window_sizing{ui::default_width,ui::fast_default_height,
    ui::legacy_min_width,ui::legacy_min_height,true};
bool starts_in_screensaver(const Launch& launch) {
    return !starts_in_matrix(launch)&&launch.page!=ui::Page::fast_modem&&launch.page!=ui::Page::fast_simulation&&
           launch.page!=ui::Page::tunnel_satellite&&launch.page!=ui::Page::tunnel_live;
}
bool starts_in_tunnel(const Launch& launch) {
    return launch.page==ui::Page::tunnel_satellite||launch.page==ui::Page::tunnel_live;
}
bool viewer_field(ui::Field id) {
    return legacy_ui::SatellitePanel::view_control(id)||id==ui::Field::legacy_sat_passes||
           id==ui::Field::legacy_sat_history||id==ui::Field::satellite_orbit||id==ui::Field::screensaver_terrain;
}
bool recovery_field(ui::Field id) {
    return id>=ui::Field::recovery_warning&&id<=ui::Field::recovery_width;
}
bool recovery_tab(ui::Command command) {
    return command>=ui::Command::recovery_overview&&command<=ui::Command::recovery_show_tle;
}
bool recovery_command(ui::Command command) {
    return command==ui::Command::recovery_start||command==ui::Command::recovery_clear||
           command==ui::Command::recovery_save||command==ui::Command::recovery_discard||
           command==ui::Command::recovery_export_tle||recovery_tab(command);
}
bool tunnel_suite_command(ui::Command command) {
    return command>=ui::Command::tunnel_suite_sonate2&&command<=ui::Command::tunnel_suite_stop;
}
bool prediction_page(ui::Page page) {
    return page==ui::Page::predictions_files||page==ui::Page::predictions_matrix||
           page==ui::Page::predictions_tunnel;
}
bool tunnel_live_field(ui::Field field) {
    return field==ui::Field::tunnel_test_to_fail;
}
bool recovery_visible(const ui::Control& c,ui::Command tab,bool discovery) {
    using F=ui::Field;
    if(c.field==F::recovery_prediction_view)return tab==ui::Command::recovery_show_predictions;
    if(c.field==F::recovery_tle_target||c.field==F::recovery_tle_number||
       c.field==F::recovery_tle_text||c.field==F::recovery_tle_status||
       c.command==ui::Command::recovery_export_tle)
        return tab==ui::Command::recovery_show_tle;
    if(c.field==F::recovery_center||c.field==F::recovery_width||
       c.field==F::recovery_tx_center||c.field==F::recovery_tx_width||c.field==F::recovery_no_hf)
        return discovery;
    if(discovery) {
        if(c.command==ui::Command::recovery_discard)return false;
        if(c.command==ui::Command::recovery_save)return tab==ui::Command::recovery_show_predictions;
        if(c.field==F::recovery_scenario||c.field==F::recovery_antenna||
           c.field==F::recovery_maintain||c.field==F::recovery_span)return false;
        if(c.bitmap==ui::Bitmap::legacy_sat_map||c.field==F::recovery_targets||c.field==F::recovery_status)
            return tab==ui::Command::recovery_overview;
        if(c.field==F::recovery_projection)return tab==ui::Command::recovery_overview;
        if(c.field==F::recovery_survey)return tab==ui::Command::recovery_show_survey;
        if(c.field==F::recovery_predictions)return tab==ui::Command::recovery_show_predictions;
        if(c.field==F::recovery_results)
            return tab==ui::Command::recovery_overview||tab==ui::Command::recovery_show_evidence;
    }
    if(c.bitmap==ui::Bitmap::legacy_sat_map||c.field==F::recovery_targets||c.field==F::recovery_status||
       c.field==F::recovery_maintain)
        return tab==ui::Command::recovery_overview;
    if(c.bitmap==ui::Bitmap::recovery_scan||c.field==F::recovery_survey)
        return tab==ui::Command::recovery_show_survey;
    if(c.field==F::recovery_predictions||c.command==ui::Command::recovery_save||c.command==ui::Command::recovery_discard)
        return tab==ui::Command::recovery_show_predictions;
    if(c.field==F::recovery_results)
        return tab==ui::Command::recovery_overview||tab==ui::Command::recovery_show_evidence;
    return true;
}
ui::Rect recovery_rect(const ui::Control& c,ui::Rect page,ui::Command tab,bool discovery,bool review) {
    using F=ui::Field;
    const int x=page.x,y=page.y,w=page.w,h=page.h-8;
    // At minimum width the two rows have 808 usable pixels plus five gutters.
    const auto cell=[&](int top,int column,int left,int right) {
        const int a=left*(w-40)/808,b=right*(w-40)/808;
        return ui::Rect{x+a+8*column,y+top,b-a,28};
    };
    switch(c.field) {
    case F::recovery_warning:return {x,y,w,46};
    case F::recovery_source:return discovery?cell(65,0,0,280):cell(65,0,0,140);
    case F::recovery_center:return discovery?cell(65,1,280,440):cell(65,2,487,660);
    case F::recovery_width:return discovery?cell(65,2,440,588):cell(65,3,660,808);
    case F::recovery_tx_center:return cell(114,0,0,152);
    case F::recovery_tx_width:return cell(114,1,152,280);
    case F::recovery_no_hf:return cell(114,2,280,450);
    case F::recovery_range:return discovery?cell(65,3,588,808):cell(65,1,140,327);
    case F::recovery_span:return cell(65,2,327,452);
    case F::recovery_power:return discovery?cell(114,3,450,570):cell(65,3,452,577);
    case F::recovery_duty:return discovery?cell(114,4,570,690):cell(65,4,577,702);
    case F::recovery_projection:return discovery?cell(114,5,690,808):cell(65,5,702,808);
    case F::recovery_scenario:return cell(114,0,0,158);
    case F::recovery_antenna:return cell(114,1,158,290);
    case F::recovery_cq:return discovery?cell(163,0,0,236):cell(114,2,290,460);
    case F::recovery_probe:return discovery?cell(163,1,236,385):cell(114,3,460,566);
    case F::recovery_maintain:return {x+w-224,y+93,224,19};
    default:break;
    }
    if(c.command==ui::Command::recovery_start)return discovery?cell(163,2,385,585):cell(114,4,566,686);
    if(c.command==ui::Command::recovery_clear)return discovery?cell(163,3,585,808):cell(114,5,686,808);
    if(c.command==ui::Command::recovery_save)return {x+w-176,y+(discovery?202:149),176,26};
    if(c.command==ui::Command::recovery_discard)return {x+w-352,y+149,168,26};
    if(recovery_tab(c.command)) {
        const int i=int(c.command)-int(ui::Command::recovery_overview);
        const int width=std::min(110,std::max(82,(w-372)/5));
        return {x+i*(width+4),y+(discovery?202:149),width,26};
    }
    const int body=discovery?235:182;
    if(c.command==ui::Command::recovery_export_tle)return {x+w-156,y+body+18,156,28};
    const int plot=(h-body)*2/5;
    if(c.bitmap==ui::Bitmap::recovery_scan)return {x,y+body,w,plot};
    if(c.field==F::recovery_survey)return {x,y+body+plot+23,w,h-body-plot-23};
    if(c.field==F::recovery_prediction_view)return {x,y+body+18,w,28};
    if(c.field==F::recovery_predictions&&review)return {x,y+body+68,w,h-body-68};
    if(c.field==F::recovery_predictions||(c.field==F::recovery_results&&tab==ui::Command::recovery_show_evidence))
        return {x,y+body+18,w,h-body-18};
    if(c.field==F::recovery_tle_target)return {x,y+body+18,w-292,28};
    if(c.field==F::recovery_tle_number)return {x+w-284,y+body+18,120,28};
    if(c.field==F::recovery_tle_text)return {x,y+body+68,w,80};
    if(c.field==F::recovery_tle_status)return {x,y+body+170,w,h-body-170};
    const int bottom=std::clamp(h/5,124,184);
    const int list=std::clamp(w/3,310,446);
    if(c.field==F::recovery_targets)return {x+w-list,y+body+23,list,h-bottom-body-46};
    if(c.bitmap==ui::Bitmap::legacy_sat_map)return {x,y+body,w-list-10,h-bottom-body-23};
    if(c.field==F::recovery_status)return {x,y+h-bottom,w/2-5,bottom};
    return {x+w/2+5,y+h-bottom,w-w/2-5,bottom};
}
ui::Rect viewer_rect(const ui::Control& c,ui::Rect page,std::string_view projection) {
    // Give a round globe the full height when there is room to put
    // the forecast beside it. A flat world map benefits from full width.
    const int x=page.x,y=page.y,w=std::max(0,page.w),h=std::max(0,page.h-8);
    const bool beside=projection!="flat"&&w>=960;
    const int width=beside?w-430:w;
    const int height=beside?std::max(0,h-20):std::max(0,(h-44)*2/3);
    if(c.bitmap==ui::Bitmap::legacy_sat_map)return {x,y,width,height};
    if(c.field==ui::Field::legacy_sat_history)return {x,y+height+2,width,18};
    if(c.field==ui::Field::legacy_sat_passes) {
        if(beside)return {x+width+10,y+18,420,h-18};
        return {x,y+height+44,w,std::max(0,h-height-44)};
    }
    const int column=c.field==ui::Field::satellite_orbit?0:
                     c.field==ui::Field::legacy_sat_projection?1:
                     c.field==ui::Field::legacy_sat_rotation?2:3;
    const int count=projection=="globe"?4:3;
    const int choice=std::clamp((w-(w<1100?320:480))/count-8,104,152);
    return {x+w-(count-column)*(choice+8)+8,12,choice,28};
}
}
struct Application::Impl {
    Impl(const Launch& launch,matrix_ui::SatelliteHardware hardware):controller(!launch.smoke),
        fast_controller([this] {
            return legacy_controller.release_audio()&&!matrix_controller.active()&&controller.can_start_audio();
        },launch.simulation_only),legacy_controller([this] {
            return !fast_controller.using_device()&&!matrix_controller.using_device()&&controller.can_start_audio();
        },fast_ui::system_clock_control().set,hardware,hardware.elapsed_clock),matrix_controller([this] {
            return !fast_controller.active()&&legacy_controller.release_audio()&&controller.can_start_audio();
        },[this] {return controller.selected_matrix_key();},launch.simulation_only,[this] {return resources.history();},
           hardware.satellite_clock,std::make_shared<const matrix_ui::SatelliteHardware>(hardware)),
        tunnel_controller(hardware,!launch.smoke&&!launch.simulation_only),
        station(fast_controller,legacy_controller,matrix_controller,launch.simulation_only||launch.smoke,
                launch.native_stations,launch.separate_windows,launch.virtual_speaker),
        recorder(hardware),viewer(viewer_fields,{.satellite_clock=hardware.satellite_clock}),
        recovery(std::move(hardware),!launch.smoke&&!launch.simulation_only) {
        models=std::make_shared<satellite::ObservationExchange>();
        matrix_controller.exchange(models);
        legacy_controller.exchange(models);
        viewer.exchange(models);
        tunnel_controller.exchange(models);
        if(!launch.smoke&&!launch.simulation_only)recovery.exchange(models);
        fast_controller.set_capture_observer(legacy_controller.observer());
        matrix_controller.set_capture_observer(legacy_controller.observer());
        if(launch.simulation||launch.smoke)matrix_controller.select(ui::Field::matrix_source,"simulation");
        if(launch.matrix_link) {
            matrix_controller.load_link_settings(*launch.matrix_link);
            station.matrix_preset();
        }
        if(controller.matrix_key_ready())matrix_key_selection={controller.field(ui::Field::key).selected,
            controller.field(ui::Field::key_path).text};
        matrix_key_revision=controller.matrix_key_revision();
        matrix_private=matrix_controller.private_ready();
    }
    // Outlives every controller/audio worker, so its footer follows their joins.
    std::unique_ptr<audio::trace::Scope> trace;
    SatelliteClock satellite_clock;
    std::shared_ptr<satellite::ObservationExchange> models;
    ui::FieldState auto_clock{.checked=true},clock_status{.text="Waiting for FT4/FT8 agreement"};
    bool clock_armed=false;
    Controller controller;
    fast_ui::Controller fast_controller;
    legacy_ui::Controller legacy_controller;
    ResourceMonitor resources;
    matrix_ui::Controller matrix_controller;
    tunnel_ui::Controller tunnel_controller;
    // Only applied choices cross map boundaries. Each endpoint has its own
    // timestamp so an older panel can never resurrect a cleared destination.
    std::optional<ScanStation> shared_self;
    StationDestination shared_other;
    void share_positions() {
        for(const auto& station:{legacy_controller.scan_station(),matrix_controller.scan_station(),
                                tunnel_controller.scan_station(),recovery.scan_station()})
            if(station&&station->applied()&&(!shared_self||station->chosen>shared_self->chosen))shared_self=station;
        for(const auto& other:{matrix_controller.station_destination(),tunnel_controller.station_destination()})
            if(other.applied()&&other.chosen>shared_other.chosen)shared_other=other;
        if(shared_self) {
            legacy_controller.adopt_station(*shared_self);
            matrix_controller.adopt_station(*shared_self);
        }
        if(shared_other.chosen!=Clock::time_point{}) {
            matrix_controller.adopt_destination(shared_other);
            tunnel_controller.adopt_destination(shared_other);
            legacy_controller.adopt_destination(shared_other);
            viewer.adopt_destination(shared_other);
            recovery.adopt_destination(shared_other);
        }
    }
    ScanStation station_location() {
        if(shared_self)return *shared_self;
        return legacy_controller.prediction_station(matrix_controller.scan_station());
    }
    void tunnel_identity() {
        legacy_controller.poll_station_identity();
        tunnel_controller.station_callsign(legacy_controller.field(ui::Field::legacy_callsign).text);
    }
    Transceiver station;
    VirtualRecording recorder;
    void sync_virtual_monitor() {
        // The virtual clock and pipes outlive a modem. The local speaker
        // belongs to the operating view, including the separate Tunnel owner.
        station.enable_monitor(started_session&&!controller.closing()&&
                               !map_mode()&&!predictions()&&!recording());
    }
    std::future<std::optional<double>> pass_search;
    std::weak_ptr<virtual_radio::Endpoint> searching_station;
    unsigned pending_skips=0;
    double last_skip=0;
    void cancel_skip() {
        searching_station.reset();
        pending_skips=0;
        last_skip=0;
        station.pass_message({});
    }
    void poll_skip() {
        // Keep prediction off the GUI and sample threads. The worker owns
        // immutable copies of the selected orbits, never the controllers.
        if(pass_search.valid()) {
            if(pass_search.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
            std::optional<double> rise;
            try {rise=pass_search.get();} catch(const std::exception&) {}
            if(auto owner=searching_station.lock();owner&&owner==virtual_radio::endpoint()) {
                if(!rise) {
                    cancel_skip();
                    station.pass_message("None","No next pass");
                } else if(virtual_radio::skip_to(*rise)) {
                    last_skip=*rise;
                    station.pass_message({});
                } else if(*rise<=owner->utc()) {
                    // A high acceleration may have crossed this rise while
                    // the prediction was running. Find the next future one.
                    ++pending_skips;
                }
                ++presentation_revision;
            }
        }
        if(!pending_skips)return;
        --pending_skips;
        const auto owner=virtual_radio::endpoint();
        if(!owner||owner->guest()) {cancel_skip();return;}
        try {
            auto targets=virtual_pass_targets(legacy_controller,matrix_controller,tunnel_controller,
                fast_mode.selected,station.satellite(),station.matrix_satellite());
            if(targets.empty()) {
                cancel_skip();
                station.pass_message("None","No enabled pass");
                return;
            }
            station.pass_message("Wait…","Finding pass…");
            searching_station=owner;
            const double start=std::max(owner->utc(),last_skip);
            pass_search=std::async(std::launch::async,[targets=std::move(targets),start] {
                return next_enabled_pass_start(targets,start);
            });
        } catch(const std::exception&) {
            cancel_skip();
            station.pass_message("Error","Prediction unavailable");
        }
    }
    std::optional<std::string> radio_change;
    // Drain with the old station and its clock still installed. Only then
    // publish the new source and let the ordinary receiver reacquire it.
    static bool legacy_live(ui::Page p) {
        return p==ui::Page::console||p==ui::Page::legacy_satellite||p==ui::Page::legacy_templates;
    }
    void restore_subpage(ui::Page target) {
        if(legacy_selected()) {
            if(target==ui::Page::legacy_map)
                legacy_controller.set_scan_station(matrix_controller.scan_station());
            legacy_controller.radio_page(target==ui::Page::legacy_radio,target==ui::Page::legacy_map);
            legacy_controller.console_page(legacy_live(target));
        }
        if(target!=ui::Page::legacy_suites)legacy_controller.suite_page(false);
        legacy_controller.practice_page(target==ui::Page::legacy_practice);
        if(target==ui::Page::legacy_suites)legacy_controller.suite_page(true);
    }
    void switch_radio() {
        if(!radio_change || draining())return;
        const auto choice=std::move(*radio_change);
        radio_change.reset();
        const bool operating=!tunnel_selected()&&!recording();
        if(operating) {
            controller.resume();
            legacy_controller.resume();
            fast_controller.resume();
            matrix_controller.resume();
        }
        station.select(ui::Field::transceiver_radio,choice);
        sync_virtual_monitor();
        if(operating) {
            station.view(fast_mode.selected,page,started_session);
            // Suspension hides the satellite panel. Apply the user's radio
            // selection once the owner is visible, before its next poll.
            if(station.satellite()&&!station.matrix_satellite())
                legacy_controller.set_satellite_tracking(choice=="usb"||virtual_radio::active());
            if(legacy_selected())restore_subpage(page);
            if(fast_selected()&&started_session)fast_controller.set_selected(true);
        } else if(tunnel_selected())show_tunnel(false);
        else recording_view();
        next=next_presentation={};
        ++presentation_revision;
    }
    void request_radio(std::string choice) {
        if(radio_change)return;
        const auto& state=station.field(ui::Field::transceiver_radio);
        if(!state.enabled||!std::ranges::any_of(state.options,[&](const auto& item) {
            return item.id==choice&&item.enabled;
        }))return;
        radio_change=std::move(choice);
        cancel_bug();
        cancel_skip();
        satellite_clock.cancel();
        clock_armed=false;
        legacy_controller.set_satellite_clock(nullptr);
        matrix_controller.set_satellite_clock(nullptr);
        allow_automatic_saving(false);
        if(recording())recorder.view(false,false);
        if(tunnel_selected()) {
            tunnel_controller.stop();
            tunnel_controller.show(false);
        }
        controller.suspend();
        legacy_controller.suspend();
        fast_controller.suspend();
        matrix_controller.suspend();
        switch_radio();
    }
    bool recording() const {return fast_mode.selected=="virtual-recording";}
    void recording_view() {
        const auto radio=station.field(ui::Field::transceiver_radio).selected;
        recorder.view(developer_mode.checked && recording() && page==ui::Page::virtual_recording,
            started_session && radio=="usb" && !virtual_radio::active() && !draining() && !tunnel_controller.running());
    }
    // Keep display positions, previews and clicks independent of both live
    // controllers. Share the applied sites and elevation criterion.
    std::vector<ui::FieldState> viewer_fields=std::vector<ui::FieldState>(std::size_t(ui::Field::count));
    legacy_ui::SatellitePanel viewer;
    recovery_ui::Controller recovery;
    ui::Command recovery_view=ui::Command::recovery_overview;
    Clock::time_point next_map{};
    bool screensaver() const {return fast_mode.selected=="screensaver";}
    bool predictions() const {return fast_mode.selected=="predictions";}
    bool can_manage() const {
        return !matrix_controller.station_armed()&&(!tunnel_controller.running()||tunnel_controller.passive())&&
               !legacy_controller.transmitting()&&!recovery.running();
    }
    ui::FieldState prediction_sources{.selected="all",.options={
        {"all","All signals"},{"direct","Spacecraft references"},{"traffic","Relay traffic"}}};
    ui::FieldState prediction_summary,prediction_save_status;
    bool review_after_stop=false;
    void refresh_manager(bool save=false) {
        review_after_stop=draining()||tunnel_controller.running();
        const auto report=manage_predictions(matrix_controller.prediction_draft(),legacy_controller.prediction_draft(),
                                             tunnel_controller.prediction_draft(),*models,host_utc(),save);
        prediction_summary.text=report.table;
        prediction_save_status.text=report.status;
        if(save)matrix_controller.prediction_receipt(report.receipt);
        ++presentation_revision;
    }
    bool recovering() const {return fast_mode.selected=="recovery";}
    bool map_mode() const {return screensaver()||recovering();}
    std::vector<ui::Option> modem_options;
    bool offer_recorder=false;
    void update_modem_options() {
        fast_mode.options=modem_options;
        if(simple_mode.checked)
            std::erase_if(fast_mode.options,[](const auto& option) {
                return option.id=="satellite"||option.id=="tunnel"||option.id=="predictions";
            });
        else if(developer_mode.checked) {
            if(offer_recorder) {
                const auto predictions=std::ranges::find(fast_mode.options,"predictions",&ui::Option::id);
                fast_mode.options.insert(predictions,{"virtual-recording","Virtual Transceiver Recording",
                                                       !virtual_radio::guest(),ui::TextTone::normal,false});
            }
            fast_mode.options.push_back({"recovery","Satellite Recovery",true,ui::TextTone::normal,false});
        }
        fast_mode.enabled=std::ranges::count_if(fast_mode.options,&ui::Option::enabled)>1;
        monitor_choice=fast_mode;
        monitor_choice.selected="legacy-monitor";
    }
    bool draining() const {
        return controller.suspending()||fast_controller.suspending()||
               legacy_controller.suspending()||matrix_controller.suspending();
    }
    void sync_tunnel_input() {
        const auto& shift=station.field(ui::Field::transceiver_shift).selected;
        const auto& base=station.field(ui::Field::transceiver_baseband).selected;
        const auto ppm=OscillatorAccess::local_ppm(shift=="baseband-clock"?base:shift);
        tunnel_controller.radio_input(station.tunnel_manual(),station.tunnel_input(),
                                      station.tunnel_channels(),station.tunnel_shift(),ppm);
    }
    void sync_tunnel_row() {
        auto profile=tunnel_controller.profile();
        station.tunnel_profile(std::move(profile.mode),std::move(profile.dial),std::move(profile.device),
                               !tunnel_controller.field(ui::Field::tunnel_gain).enabled,
                               tunnel_controller.field(ui::Field::tunnel_source).selected=="live");
    }
    void show_tunnel(bool permit_saves,bool managing=false) {
        const auto location=station_location();
        sync_tunnel_input();
        tunnel_controller.show(true,location.site,legacy_controller.field(ui::Field::legacy_callsign).text,
                               automatic_saving_armed&&permit_saves,location.radius_miles,location.chosen,managing);
        const auto gain=station.field(ui::Field::transceiver_gain).selected;
        if(tunnel_controller.field(ui::Field::tunnel_gain).selected!=gain)
            tunnel_controller.select(ui::Field::tunnel_gain,gain);
        if(!managing)sync_tunnel_row();
    }
    void show_map() {
        constexpr auto minimum=ui::Field::legacy_sat_minimum;
        viewer_fields[std::size_t(minimum)].selected=legacy_controller.field(minimum).selected;
        const auto matrix=matrix_controller.scan_station();
        const auto recent=models?models->last_receiver():std::nullopt;
        if(shared_self||matrix||legacy_controller.satellite_site()) {
            const auto location=station_location();
            const bool matches=recent&&recent->site==location.site&&recent->radius==location.radius_miles;
            viewer.show_screensaver(true,location.site,location.radius_miles,matches?recent->tag:0);
        } else if(recent) {
            viewer.show_screensaver(true,recent->site,recent->radius,recent->tag);
        } else viewer.show_screensaver(true);
        next_map=Clock::now()+map_interval();
    }
    std::chrono::milliseconds map_interval() const {
        return std::chrono::milliseconds(500);
    }
    std::vector<audio::Device> previous_devices,tunnel_devices;
    // Bind gestures to the displayed relay and controller. A different view
    // of the same satellite must also reject delayed input.
    using ScaleFrame=Transceiver::ScaleFrame;
    mutable ScaleFrame shown_scale;
    mutable std::uint64_t scale_revision=0;
    struct ScalePosition {
        unsigned x,y,width,height;
        std::uint64_t revision;
        ScalePath path() const {return satellite_scale_path(y,height);}
        bool near(const ScalePosition& other,int radius=4) const {
            return width==other.width&&height==other.height&&
                std::abs(int(x)-int(other.x))<radius&&std::abs(int(y)-int(other.y))<radius;
        }
    };
    // A platform can recognize a double-click after our single-click
    // timer has recalled a preset. Remember only the selections that
    // recall can change. Never roll back a subsequent operator edit.
    struct ScaleSelection {
        std::string target,operation,profile,carrier;
        bool operator==(const ScaleSelection&) const=default;
    };
    ScaleSelection selection(bool matrix) const {
        using F=ui::Field;
        if(matrix)return {matrix_controller.field(F::satellite_target).selected,
                          matrix_controller.field(F::satellite_operation).selected,{},{}};
        return {legacy_controller.field(F::legacy_sat_target).selected,
                legacy_controller.field(F::legacy_sat_operation).selected,
                legacy_controller.field(F::legacy_profile).selected,
                legacy_controller.field(F::legacy_carrier).text};
    }
    struct ScaleRecall {
        ScalePosition at;
        ScaleSelection before,after;
        Clock::time_point until;
    };
    // These intervals belong to the operator's hand, never accelerated UTC.
    struct ScaleGesture {
        std::optional<ScalePosition> press,drag,click,hover,reset;
        std::optional<ScaleRecall> recall;
        bool caption_visible=false;
        Clock::time_point click_due{},caption_due{},wheel_until{},reset_until{};
        ScalePath wheel_path=ScalePath::downlink;
        bool advisory(Clock::time_point now) const {
            return hover&&caption_due!=Clock::time_point{}&&now>=caption_due&&
                   now<caption_due+std::chrono::seconds(2);
        }
    };
    mutable ScaleGesture gesture;
    const ScaleFrame& scale() const {
        const auto next=station.scale();
        if(next!=shown_scale||!scale_revision) {
            if(static_cast<const Transceiver::ScaleTarget&>(next)!=shown_scale)gesture={};
            shown_scale=next;
            ++scale_revision;
        }
        return shown_scale;
    }
    bool tune_scale(const ScalePosition& position,ScalePath path) {
        const auto& frame=scale();
        const auto modes=satellite::catalog();
        if(!frame.index||*frame.index>=modes.size()||frame.locked)return false;
        const auto& mode=modes[*frame.index];
        auto point=satellite_scale_pick(mode,position.x,position.width,frame.windows);
        if(path==ScalePath::reset)point=ScalePoint{mode.downlink_hz,mode.uplink_hz,ScaleMark::tuning,false,path};
        if(!point)return false;
        if(path!=ScalePath::paired&&!mode.receive_only()&&!mode.fm_only) {
            // A sweep through a separate reference must not recall a beacon
            // or switch a working relay to a different operating mode.
            if(point->mark==ScaleMark::beacon||point->mark==ScaleMark::auxiliary||
               (path==ScalePath::uplink&&!point->uplink_hz))return false;
            point->path=path;
        }
        if(!station.tune(*point))return false;
        next_presentation={};
        return true;
    }
    void reset_scale(const ScalePosition& at,Clock::time_point now) {
        using F=ui::Field;
        if(gesture.reset&&gesture.reset->near(at)&&now<gesture.reset_until)return;
        const auto recall=std::move(gesture.recall);
        gesture={};
        const bool matrix=shown_scale.matrix;
        const bool restore=recall&&now<recall->until&&at.near(recall->at,12)&&
            selection(matrix)==recall->after;
        if(!tune_scale(at,ScalePath::reset))return;
        // A browser also sends dblclick immediately after the second release.
        gesture.reset=at;gesture.reset_until=now+std::chrono::milliseconds(320);
        if(!restore)return;
        const auto& old=recall->before;
        if(matrix) {
            if(old.operation!=recall->after.operation)matrix_controller.select(F::satellite_operation,old.operation);
            if(old.target!=recall->after.target)matrix_controller.select(F::satellite_target,old.target);
        } else {
            if(old.profile!=recall->after.profile)legacy_controller.select(F::legacy_profile,old.profile);
            // Profile selection can change the operation label on its own.
            // Reselect FT explicitly to restore the preset's dial and audio
            // reference before the next radio poll.
            if(old.operation=="ft4"||old.operation=="ft8"||
               old.operation!=legacy_controller.field(F::legacy_sat_operation).selected)
                legacy_controller.select(F::legacy_sat_operation,old.operation);
            if(old.target!=recall->after.target)legacy_controller.select(F::legacy_sat_target,old.target);
            if(old.carrier!=legacy_controller.field(F::legacy_carrier).text)
                legacy_controller.edit(F::legacy_carrier,old.carrier);
            station.route_audio();
        }
    }
    void settle_scale(Clock::time_point now) {
        if(gesture.recall&&now>=gesture.recall->until)gesture.recall.reset();
        if(!gesture.click&&!gesture.hover&&!gesture.press)return;
        if(!station.satellite()||tunnel_selected()||radio_change||service_active||overlay) {
            gesture={};
            return;
        }
        if(gesture.click&&now>=gesture.click_due) {
            const auto click=*gesture.click;
            gesture.click.reset();
            const auto target=static_cast<Transceiver::ScaleTarget>(scale());
            if(click.revision==scale_revision) {
                const auto before=selection(target.matrix);
                if(tune_scale(click,ScalePath::paired)&&target==scale()) {
                    const auto after=selection(target.matrix);
                    if(before!=after)gesture.recall=ScaleRecall{click,before,after,now+std::chrono::seconds(2)};
                }
            }
        }
        const bool show=gesture.advisory(now);
        if(show!=gesture.caption_visible) {
            gesture.caption_visible=show;
            if(!show&&gesture.caption_due!=Clock::time_point{})gesture.hover.reset();
            ++presentation_revision;next_presentation={};
        }
    }
    Clock::time_point next=Clock::now(),next_presentation=next,started=next,completed=next;
    // Hosts send absolute drag samples but may suppress the release after
    // motion. Coalesce samples into the next presentation, then repaint the
    // detailed globe once the pointer rests, even while the button is down.
    Clock::time_point rotation_due{};
    void rotated(bool moved) {
        if(!moved)return;
        rotation_due=Clock::now()+std::chrono::milliseconds(140);
        if(screensaver())++presentation_revision;
        next_presentation={};
    }
    void settle_rotation(Clock::time_point now) {
        if(rotation_due==Clock::time_point{}||now<rotation_due)return;
        rotation_due={};
        // A page change may have hidden the rotated map in the meantime.
        bool changed=viewer.finish_rotation();
        if(changed)++presentation_revision;
        changed|=matrix_controller.finish_rotation();
        changed|=legacy_controller.finish_rotation();
        changed|=recovery.finish_rotation();
        changed|=tunnel_controller.finish_rotation();
        if(changed)next_presentation={};
    }
    bool started_session=false,passed=false;
    std::string traced_error;
    Clock::time_point next_trace=Clock::now();
    std::uint64_t poll_count=0,presentation_revision=0;
    std::shared_ptr<const ui::OverlayDefinition> overlay;
    bool practice_guide=false;
    std::uint64_t overlay_generation=0;
    bool service_active=false;
    ui::FieldState simple_mode,developer_mode,shellcode_mode,fast_mode;
    // An action in the selector can acknowledge opening a second window
    // without transferring page, draft or audio ownership.
    ui::FieldState monitor_choice;
    Clock::time_point monitor_confirmation{};
    std::uint64_t monitor_request=0;
    // This one-shot clipboard action never selects an audio device or
    // borrows a modem's received-content export path.
    ui::FieldState bug_choice;
    Clock::time_point bug_until{};
    std::weak_ptr<virtual_radio::Endpoint> bug_origin;
    std::shared_ptr<bool> bug_valid;
    std::optional<ui::ServiceRequest> bug_copy;
    std::uint64_t bug_id=0;
    void cancel_bug() {
        if(bug_valid)*bug_valid=false;
        bug_valid.reset();bug_origin.reset();bug_copy.reset();bug_id=0;
        bug_until={};
    }
    void bug_notice(std::string text) {
        bug_choice=station.field(ui::Field::transceiver_device);
        bug_choice.display_text=std::move(text);
        bug_until=Clock::now()+std::chrono::seconds(1);
        ++presentation_revision;
        next_presentation={};
    }
    void copy_bug() {
        auto origin=virtual_radio::endpoint();
        if(!origin||!station.field(ui::Field::transceiver_device).enabled)return;
        cancel_bug();
        auto report=virtual_radio::bug_report();
        if(report.empty()||origin!=virtual_radio::endpoint())return;
        bug_origin=origin;
        bug_id=++next_service;
        bug_valid=std::make_shared<bool>(true);
        const auto size=report.size();
        bug_copy=ui::ServiceRequest{bug_id,ui::ServiceKind::clipboard,
            "Virtual radio bug report",std::move(report),size,bug_valid};
        bug_notice("Bug");
    }
    // One explicit row activation owns one clipboard write. Keep the row
    // identity through dispatch, even if the plots select another message.
    struct MessageCopy {
        ui::Field field;
        std::string row;
        std::uint64_t request;
        std::string text;
        std::shared_ptr<bool> valid=std::make_shared<bool>(true);
    };
    std::optional<MessageCopy> message_copy;
    void cancel_message_copy() {
        if(message_copy)*message_copy->valid=false;
        message_copy.reset();
    }
    std::uint64_t copy_message(ui::Field field,const std::string& row) {
        std::string text;
        if(field==ui::Field::matrix_signals&&matrix_selected())
            text=matrix_controller.clipboard_text(row);
        else if(field==ui::Field::tunnel_received&&tunnel_selected())
            text=tunnel_controller.clipboard_text(row);
        if(text.empty())return 0;
        cancel_message_copy();
        message_copy.emplace(MessageCopy{field,row,++next_service,std::move(text)});
        return message_copy->request;
    }
    // Invalidate copies already handed to an adapter before it dispatches
    // them. Cancelling only the eventual reply would be too late.
    void revoke_clipboard() {
        cancel_bug();
        cancel_message_copy();
        for(auto it=service_routes.begin();it!=service_routes.end();) {
            const auto& route=it->second;
            if(!route.valid) {++it;continue;}
            *route.valid=false;
            ui::ServiceResult cancelled{route.original,true,{},{}};
            if(route.source==ui::ScreenScope::fast)fast_controller.complete_service(std::move(cancelled));
            else if(route.source==ui::ScreenScope::matrix)matrix_controller.complete_service(std::move(cancelled));
            else if(route.source==ui::ScreenScope::legacy)legacy_controller.complete_service(std::move(cancelled));
            else if(route.source==ui::ScreenScope::shared)tunnel_controller.complete_service(std::move(cancelled));
            else controller.complete_service(std::move(cancelled));
            it=service_routes.erase(it);
        }
    }
    void set_shellcode(bool value) {
        if(value&&(!developer_mode.checked||(matrix_selected()&&!matrix_controller.private_ready())))return;
        if(shellcode_mode.checked==value)return;
        shellcode_mode.checked=value;
        if(!value)revoke_clipboard();
        fast_controller.set_shellcode_mode(value&&!matrix_selected());
        legacy_controller.set_shellcode_mode(value&&!matrix_selected());
        matrix_controller.set_shellcode_mode(value&&matrix_selected());
        ++presentation_revision;
    }
    bool fast_selected() const {return fast_mode.selected=="fast";}
    bool tunnel_selected() const {return fast_mode.selected=="tunnel";}
    bool legacy_selected() const {return fast_mode.selected=="legacy";}
    bool matrix_selected() const {return fast_mode.selected=="matrix";}
    void update_shellcode_availability() {
        shellcode_mode.enabled=developer_mode.checked&&(!matrix_selected()||matrix_controller.private_ready());
    }
    struct Modem {
        const char* id;
        const char* label;
        ui::SimulationStartup (*simulation_startup)(const Impl&);
    };
    static const Modem modems[];
    bool auxiliary_active() const {return fast_controller.active()||legacy_controller.using_device()||matrix_controller.active();}
    bool matrix_key_controls_available() const {
        return matrix_selected()&&!fast_controller.active()&&!legacy_controller.active()&&
            !matrix_controller.satellite_owns(ui::Field::matrix_key)&&
            !matrix_controller.transmitting()&&(!matrix_controller.active()||matrix_controller.listening());
    }
    ui::FieldState matrix_security{.options={{"amateur","Public Amateur"},{"private","Private keyfile"}}};
    ui::FieldState matrix_key_status;
    ui::FieldState matrix_observer_ratio;
    ui::FieldState empty_header_status;
    std::pair<std::string,std::string> matrix_key_selection;
    std::uint64_t matrix_key_revision=0;
    bool matrix_private=false;
    void sync_matrix_key() {
        const auto selection=controller.matrix_key_ready()?
            std::pair{controller.field(ui::Field::key).selected,controller.field(ui::Field::key_path).text}:
            std::pair<std::string,std::string>{};
        const auto revision=controller.matrix_key_revision();
        if(matrix_key_selection==selection&&matrix_key_revision==revision) {
            update_shellcode_availability();return;
        }
        matrix_key_selection=selection;matrix_key_revision=revision;
        if(matrix_selected()) {
            cancel_message_copy();
            set_shellcode(false);
        }
        matrix_controller.key_changed(matrix_private);
        matrix_private=matrix_controller.private_ready();
        update_shellcode_availability();
    }
    std::uint64_t mode_generation=0,next_service=0;
    struct ServiceRoute {
        std::uint64_t original,generation;
        ui::ScreenScope source;
        std::shared_ptr<bool> valid;
        ui::ServiceKind kind;
        bool satellite_file;
    };
    bool service_completions_enabled=false;
    std::map<std::pair<ui::ScreenScope,std::uint64_t>,std::uint64_t> service_completion_routes;
    std::map<std::uint64_t,ServiceRoute> service_routes;
    ui::Page page=ui::Page::console;
    // The checkbox is a preference. The controllers start read-only, even
    // for a launch that goes directly to a modem and bypasses Screensaver.
    ui::FieldState automatic_file_saving;
    bool automatic_saving_armed=false;
    void allow_automatic_saving(bool enabled) {
        enabled=enabled&&!virtual_radio::active();
        automatic_saving_armed=enabled;
        legacy_controller.set_automatic_file_saving(enabled);
        matrix_controller.set_automatic_file_saving(enabled);
    }
};
const Application::Impl::Modem Application::Impl::modems[]={
    {"fast","Fast Modem",[](const Impl& app){return app.fast_controller.simulation_startup();}},
    {"matrix","Matrix Modem",[](const Impl& app){return app.matrix_controller.simulation_startup();}},
    {"legacy","Legacy Modem",nullptr}
};
Application::Application(Launch options):Application(std::move(options),{}) {}
Application::Application(Launch options,matrix_ui::SatelliteHardware hardware)
    :launch(std::move(options)),impl_(std::make_unique<Impl>(launch,station_hardware(std::move(hardware)))) {
    // Smoke runs exercise every page; ordinary launches start with the simpler view.
    impl_->developer_mode.checked=launch.smoke;
    impl_->automatic_file_saving.checked=true;
    impl_->fast_controller.set_developer_mode(launch.smoke);
    impl_->legacy_controller.set_developer_mode(launch.smoke);
    impl_->shellcode_mode.visible=launch.smoke;
    // MFD next/previous cycles only operating modes. Entering the viewer
    // releases the station, so require a deliberate choice.
    impl_->fast_mode.options.push_back({"screensaver","Screensaver",true,ui::TextTone::normal,false});
    for(const auto& modem:Impl::modems) {
        std::string label=modem.label;
        const bool supports_mode=!launch.simulation_only||modem.simulation_startup;
        if(!supports_mode)label+=" · live audio only";
        impl_->fast_mode.options.push_back({modem.id,std::move(label),supports_mode});
        if(std::string_view(modem.id)=="fast")
            impl_->fast_mode.options.push_back({"tunnel","Satellite Tunnel",true});
        if(std::string_view(modem.id)=="matrix")
            impl_->fast_mode.options.push_back({"satellite","Satellite Matrix",supports_mode,ui::TextTone::normal,false});
        if(std::string_view(modem.id)=="legacy")
            impl_->fast_mode.options.push_back({"legacy-satellite","Satellite Radiotellegraphy",
                                                supports_mode&&!launch.smoke,ui::TextTone::normal,false});
    }
    impl_->fast_mode.selected=starts_in_matrix(launch)?"matrix":starts_in_tunnel(launch)?"tunnel":
        starts_in_screensaver(launch)?"screensaver":"fast";
    impl_->fast_mode.options.push_back({"legacy-monitor",launch.simulation_only?
        "Legacy Monitor · live audio only":"Legacy Monitor",!launch.simulation_only});
    impl_->fast_mode.options.push_back({"predictions","Satellite Predictions",true,ui::TextTone::normal,false});
    impl_->offer_recorder=launch.native_stations&&virtual_radio::supported()&&!launch.smoke&&!launch.simulation_only;
    impl_->modem_options=std::move(impl_->fast_mode.options);
    impl_->update_modem_options();
    impl_->update_shellcode_availability();
    if(impl_->screensaver()) {
        impl_->page=ui::Page::screensaver;
        impl_->show_map();
    } else if(impl_->tunnel_selected()) impl_->page=launch.page;
    impl_->station.view(impl_->fast_mode.selected,impl_->page,false);
    if(prediction_page(launch.page))select(ui::Field::fast_mode,"predictions");
    if(!impl_->screensaver())select_page(launch.page);
}
Application::~Application() {
    impl_.reset();
    if(virtual_radio::active())virtual_radio::stop();
}
ui::SimulationStartup Application::simulation_startup() const {
    if(!impl_->started_session)return {};
    const auto mode=std::ranges::find(Impl::modems,impl_->fast_mode.selected,&Impl::Modem::id);
    if(mode==std::end(Impl::modems)||!mode->simulation_startup)
        return {false,"The selected modem has no simulation controller."};
    return mode->simulation_startup(*impl_);
}
WindowSizing initial_window_sizing(const Launch& options) {
    if(starts_in_matrix(options))return matrix_window_sizing;
    if(starts_in_screensaver(options))return map_window_sizing;
    return {ui::default_width,ui::fast_default_height,ui::min_width,ui::fast_min_height};
}
WindowSizing Application::window_sizing() const {
    if(impl_->map_mode())return map_window_sizing;
    if(impl_->fast_selected())return {ui::default_width,ui::fast_default_height,ui::min_width,ui::fast_min_height};
    if(impl_->legacy_selected())return {ui::legacy_default_width,ui::legacy_default_height,ui::legacy_min_width,ui::legacy_min_height};
    if(impl_->matrix_selected())return matrix_window_sizing;
    return {ui::default_width,ui::default_height,ui::min_width,ui::min_height};
}
void Application::start() {
    if(impl_->started_session)return;
    if(launch.verbose) {
        impl_->trace=std::make_unique<audio::trace::Scope>(launch.verbose_file);
        std::cerr<<"Verbose timing trace: "<<impl_->trace->path()<<'\n';
        audio::trace::record("gui_start",[&](auto& f){f.add("version",DATAPUMP_VERSION);
            f.add("simulation",launch.simulation);});
    }
    impl_->started_session=true;
    impl_->sync_virtual_monitor();
    impl_->next=impl_->next_presentation=impl_->started=Clock::now();
    if(impl_->map_mode()||impl_->predictions()||impl_->recording())return;
    if(impl_->tunnel_selected()) {
        impl_->show_tunnel(!launch.smoke);
        impl_->resources.start();
        return;
    }
    impl_->controller.start();
    if(impl_->matrix_selected())impl_->resources.start();
    impl_->station.view(impl_->fast_mode.selected,page(),!launch.smoke);
    if(impl_->fast_selected()&&!launch.simulation&&!launch.smoke)impl_->fast_controller.set_selected(true);
}
bool Application::idle_view() const {
    return impl_->screensaver()&&!closing()&&!impl_->draining();
}
bool Application::audio_allowed() const {
    return !impl_->recording()&&!impl_->map_mode()&&!impl_->tunnel_selected()&&!impl_->predictions()&&!closing()&&!launch.smoke&&!launch.simulation_only;
}
bool Application::tick() {
    const auto now=Clock::now();
    if(virtual_radio::guest()&&virtual_radio::disconnected()&&!closing())close();
    // Tunnel and the other dedicated views can return before the common
    // modem polling path. The one-shot selector belongs to the whole station.
    if(impl_->bug_id&&(!virtual_radio::active()||impl_->bug_origin.lock()!=virtual_radio::endpoint()))
        impl_->cancel_bug();
    if(impl_->bug_until!=Clock::time_point{}&&now>=impl_->bug_until) {
        impl_->bug_until={};++impl_->presentation_revision;
        impl_->next_presentation=now;
    }
    if(impl_->radio_change&&!closing()) {
        impl_->controller.poll(false,{});
        impl_->legacy_controller.poll();
        impl_->fast_controller.poll();
        impl_->matrix_controller.poll(false);
        impl_->switch_radio();
        return true;
    }
    if(!closing()&&(impl_->pass_search.valid()||impl_->pending_skips))impl_->poll_skip();
    if(virtual_radio::active()&&!closing()&&now>=impl_->next)
        impl_->station.configure_virtual(virtual_settings(impl_->legacy_controller,impl_->matrix_controller,
            impl_->fast_controller,impl_->tunnel_controller,impl_->fast_mode.selected,
            impl_->station.satellite(),impl_->station.matrix_satellite()));
    impl_->settle_rotation(now);
    if(!closing())impl_->settle_scale(now);
    if(impl_->recording()&&!closing()&&!impl_->draining()&&!impl_->tunnel_controller.running()) {
        if(now<impl_->next_presentation)return false;
        impl_->recording_view();
        impl_->recorder.tick();
        impl_->next_presentation=now+std::chrono::milliseconds(80);
        return true;
    }
    if(impl_->recovering()&&!closing()) {
        if(now<impl_->next) {
            if(impl_->next_presentation!=Clock::time_point{})return false;
            impl_->next_presentation=now+std::chrono::milliseconds(100);
            return true;
        }
        const bool available=!impl_->draining();
        impl_->recovery.poll(available&&impl_->started_session);
        // Former owners need ordinary polling until their cancellation has
        // drained. Once released, only Recovery may touch the station.
        if(available) {
            impl_->next=now+std::chrono::milliseconds(40);
            if(impl_->next_presentation>now)return false;
            impl_->next_presentation=now+std::chrono::milliseconds(100);
            return true;
        }
    }
    if(impl_->screensaver()&&!closing()) {
        if(now>=impl_->next_map) {
            impl_->viewer.poll_screensaver();
            impl_->next_map=now+impl_->map_interval();
            ++impl_->presentation_revision;
            impl_->next_presentation={};
        }
        // After releasing a former operator, service only the map. In
        // particular, never dispatch discovery on an ordinary fresh launch.
        if(!impl_->draining()) {
            if(now<impl_->next_presentation)return false;
            impl_->next_presentation=impl_->next_map;
            return true;
        }
    }
    if(impl_->predictions()&&!closing()&&!impl_->draining()) {
        if(now<impl_->next_presentation)return false;
        if(!launch.smoke&&!launch.simulation_only)impl_->tunnel_identity();
        impl_->tunnel_controller.poll(impl_->started_session&&!impl_->station.radio_audio());
        if(impl_->review_after_stop&&!impl_->tunnel_controller.running())impl_->refresh_manager();
        impl_->next_presentation=now+std::chrono::milliseconds(200);
        return true;
    }
    if(impl_->tunnel_selected()&&!closing()) {
        if(now>=impl_->next) {
            const auto before=impl_->tunnel_controller.revision();
            if(!impl_->draining()&&!launch.smoke&&!launch.simulation_only)impl_->tunnel_identity();
            // Manual uses ordinary input devices. The shared discovery worker
            // only lists choices here. Tunnel alone acquires the input stream.
            if(impl_->started_session&&impl_->station.tunnel_manual()&&!launch.smoke&&!launch.simulation_only&&
               impl_->tunnel_controller.field(ui::Field::tunnel_source).selected=="live") {
                impl_->controller.resume();
                impl_->controller.start();
                impl_->controller.poll(false,{});
                const auto& devices=impl_->controller.audio_devices();
                if(!devices.empty()&&!std::ranges::equal(impl_->tunnel_devices,devices,[](const auto& a,const auto& b){
                    return a.id==b.id&&a.description==b.description;
                })) {
                    impl_->tunnel_devices=devices;
                    impl_->station.set_tunnel_devices(devices);
                    impl_->sync_tunnel_input();
                    ++impl_->presentation_revision;
                }
            }
            impl_->tunnel_controller.service_clock(impl_->satellite_clock,
                !virtual_radio::active()&&impl_->auto_clock.checked&&impl_->clock_armed&&!launch.smoke&&!launch.simulation_only,
                !impl_->overlay&&!impl_->draining(),host_utc());
            impl_->tunnel_controller.poll(impl_->started_session&&!impl_->draining()&&
                                          !impl_->station.radio_audio());
            if(before!=impl_->tunnel_controller.revision())++impl_->presentation_revision;
            impl_->sync_tunnel_row();
            if(!impl_->draining())impl_->next=now+std::chrono::milliseconds(40);
        }
        if((!impl_->tunnel_controller.running()||impl_->tunnel_controller.passive())&&
           page()!=ui::Page::tunnel_live&&page()!=ui::Page::tunnel_satellite&&
           impl_->tunnel_controller.field(ui::Field::tunnel_monitor_echo).checked)
            impl_->tunnel_controller.toggle(ui::Field::tunnel_monitor_echo,false);
        // Let the former modem owners finish their cancellation through the
        // ordinary poll path before Tunnel takes its independent receiver.
        if(!impl_->draining()) {
            if(now<impl_->next_presentation)return false;
            impl_->next_presentation=now+std::chrono::milliseconds(40);
            return true;
        }
    }
    if(impl_->monitor_confirmation!=Clock::time_point{}&&now>=impl_->monitor_confirmation) {
        impl_->monitor_confirmation={};++impl_->presentation_revision;
        impl_->next_presentation=now;
    }
    bool present_replay=false,present_map=false;
    if(now>=impl_->next) {
        impl_->next=now+std::chrono::milliseconds(40);
        if(impl_->started_session&&impl_->matrix_selected()&&!closing())impl_->resources.start();
        // A detached monitor consumes the radio's existing capture. Yield
        // any older background input even when USB discovery has failed and
        // no Matrix worker can get as far as acquiring audio.
        const auto radio=impl_->station.radio_audio();
        if((radio||!impl_->controller.can_start_audio())&&!impl_->legacy_selected())
            impl_->legacy_controller.release_audio();
        impl_->controller.poll(!impl_->auxiliary_active(),radio);
        const auto& devices=impl_->controller.audio_devices();
        if(!std::ranges::equal(impl_->previous_devices,devices,[](const auto& a,const auto& b){
                return a.id==b.id&&a.description==b.description;
            })) {
            impl_->fast_controller.set_devices(devices);impl_->legacy_controller.set_devices(devices);
            impl_->matrix_controller.set_devices(devices);
            impl_->previous_devices=devices;
        }
        impl_->sync_matrix_key();
        const bool clock_page=!virtual_radio::active()&&audio_allowed()&&!impl_->overlay&&impl_->started_session&&
            (page()==ui::Page::legacy_satellite||
             (page()==ui::Page::matrix_satellite&&field(ui::Field::matrix_source).selected!="simulation"));
        const bool gathering=clock_page&&impl_->auto_clock.checked&&impl_->clock_armed;
        // The asynchronous setter may have stepped the OS clock since
        // the preceding tick. Never add that correction a second time
        // while polling the modems before tick() retires the old votes.
        const bool stepped=gathering&&impl_->satellite_clock.discontinuity(Clock::now(),host_utc());
        auto* const timing=gathering&&!stepped?&impl_->satellite_clock.evidence:nullptr;
        impl_->matrix_controller.set_satellite_clock(timing);
        impl_->legacy_controller.set_satellite_clock(timing);
        const bool was_replaying=impl_->legacy_controller.replaying();
        impl_->legacy_controller.poll();
        impl_->station.route_audio();
        impl_->fast_controller.poll();
        const bool satellite=impl_->station.matrix_satellite();
        const auto map=ui::Bitmap::matrix_satellite_map;
        const auto before=satellite?impl_->matrix_controller.bitmap_revision(map):0;
        impl_->matrix_controller.poll(satellite);
        if(impl_->auto_clock.checked) {
            const bool safe=impl_->matrix_controller.clock_change_safe()&&
                !impl_->legacy_controller.transmitting()&&!impl_->fast_controller.active();
            const auto stamp=Clock::now();
            const double utc=host_utc();
            std::filesystem::path root;
            if(gathering)try {
                root=datapump::satellite::prediction_directory();
            } catch(const std::exception&) {}
            impl_->satellite_clock.tick(stamp,utc,clock_page,safe,impl_->clock_armed,
                                        root,fast_ui::system_clock_control());
            auto text=clock_page?impl_->satellite_clock.status():"Live satellite reception only";
            if(text!=impl_->clock_status.text) {
                impl_->clock_status.text=std::move(text);
                ++impl_->presentation_revision;
            }
        }
        // During accelerated playback a new map can arrive between ordinary
        // presentations. Present it on that poll so a click on the visible
        // frame does not spend most of the next interval looking stale.
        present_map=satellite&&before!=impl_->matrix_controller.bitmap_revision(map);
        present_replay=was_replaying||impl_->legacy_controller.replaying();
        ++impl_->poll_count;
        if(launch.smoke&&impl_->started_session&&!closing()) {
            if(!impl_->passed) {
                check_smoke_controls(*this);
                impl_->passed=true;impl_->completed=now;select_page(launch.page);
                std::cout<<"Shared GUI smoke passed: editor controls, dropdowns and modem selection.\n";
            }
            if(std::chrono::duration<double>(now-impl_->completed).count()>=launch.hold)close();
        }
    }
    // Present every 40 ms poll during replay, including the return to Live.
    if(!present_replay&&!present_map&&now<impl_->next_presentation)return false;
    impl_->next_presentation=now+std::chrono::milliseconds(100);
    return true;
}
bool Application::finished() const { return impl_->controller.ready_to_close()&&impl_->fast_controller.ready_to_close()&&impl_->legacy_controller.ready_to_close()&&impl_->matrix_controller.ready_to_close()&&!impl_->tunnel_controller.running(); }
int Application::result() const { return launch.smoke&&!impl_->passed?1:0; }
void Application::close() {
    impl_->radio_change.reset();
    impl_->station.enable_monitor(false);
    impl_->recorder.view(false,false);
    impl_->satellite_clock.cancel();
    if(impl_->recovering())impl_->recovery.stop();
    dismiss_overlay();
    impl_->revoke_clipboard();
    impl_->resources.stop();
    impl_->tunnel_controller.stop();
    impl_->controller.close();impl_->fast_controller.close();impl_->legacy_controller.close();impl_->matrix_controller.close();
    impl_->service_routes.clear();impl_->service_completion_routes.clear();
}
bool Application::closing() const { return impl_->controller.closing(); }
void Application::edit(ui::Field field,std::string text) {
    impl_->gesture.recall.reset();
    impl_->gesture.click.reset();
    if(impl_->recording()) {
        if(!closing()&&field==ui::Field::virtual_recording_csv)
            impl_->recorder.select(field,std::move(text));
        return;
    }
    if(closing()||field==ui::Field::count||!this->field(field).visible)return;
    if(impl_->predictions()) {
        if(!this->field(field).enabled)return;
        if(page()==ui::Page::predictions_files&&field==ui::Field::satellite_import)
            impl_->matrix_controller.edit(field,std::move(text));
        if(page()==ui::Page::predictions_tunnel&&field==ui::Field::tunnel_callsign)
            impl_->tunnel_controller.edit(field,std::move(text));
        return;
    }
    if(impl_->recovering()&&recovery_field(field)) {
        if(field==ui::Field::recovery_tle_number&&impl_->recovery_view!=ui::Command::recovery_show_tle)return;
        if(this->field(field).enabled)
            impl_->recovery.edit(field,std::move(text));
        return;
    }
    if(impl_->map_mode())return;
    if(Transceiver::owns(field)) {
        impl_->station.edit(field,text);
        if(impl_->tunnel_selected())impl_->sync_tunnel_input();
        ++impl_->presentation_revision;return;
    }
    if(legacy_ui::owns(field)) {
        if(impl_->legacy_selected()) {impl_->legacy_controller.edit(field,std::move(text));sync_legacy_overlay();}
    }
    else if(fast_ui::owns(field)) {if(impl_->fast_selected()&&!impl_->legacy_controller.active())impl_->fast_controller.edit(field,std::move(text));}
    else if(matrix_ui::owns(field)) {if(impl_->matrix_selected())impl_->matrix_controller.edit(field,std::move(text));}
    else if(tunnel_ui::owns(field)) {if(impl_->tunnel_selected())impl_->tunnel_controller.edit(field,std::move(text));}
}
void Application::edit(const ui::Control& declaration,std::string text) {
    if(declaration.field==ui::Field::count||declaration.read_only||!accepts_input(declaration))return;
    if(const auto problem=ui::edit_error(declaration,text);!problem.empty()) {report_error(problem);return;}
    edit(declaration.field,std::move(text));
}
void Application::preset(const ui::Control& declaration,const std::string& id) {
    if(declaration.kind!=ui::Kind::text||declaration.read_only||!accepts_input(declaration))return;
    const auto& options=control(declaration).state.options;
    const auto found=std::find_if(options.begin(),options.end(),[&](const auto& option){return option.id==id&&option.enabled;});
    if(found==options.end())return;
    if(declaration.field==ui::Field::transceiver_tuning||declaration.field==ui::Field::tunnel_channel) {
        select(declaration.field,id);
        return;
    }
    if(declaration.field==ui::Field::matrix_fec_channel&&id=="suggest") {
        impl_->matrix_controller.suggest_fec_channel();
        return;
    }
    if(declaration.field==ui::Field::matrix_radio_fsk) {
        if(const auto problem=ui::edit_error(declaration,found->id);!problem.empty()) {report_error(problem);return;}
        impl_->matrix_controller.preset_transmit_power(found->id);
        return;
    }
    if(declaration.field==ui::Field::matrix_link_rf_shift||
       (declaration.field==ui::Field::transceiver_rf_shift&&impl_->matrix_selected())) {
        edit(declaration,launch_command::format_matrix_rf_shift(launch_command::parse_matrix_rf_shift(found->id)));
        return;
    }
    edit(declaration,found->id);
}
void Application::select(ui::Field field,std::string id) {
    impl_->gesture.recall.reset();
    impl_->gesture.click.reset();
    if(field==ui::Field::legacy_oscillator_prior&&(!impl_->developer_mode.checked||page()!=ui::Page::legacy_map))return;
    if(field==ui::Field::fast_sim_baseband_oscillator||field==ui::Field::matrix_link_baseband||
       field==ui::Field::fast_sim_shift_oscillator||field==ui::Field::matrix_link_shift_oscillator) {
        const auto base=field==ui::Field::fast_sim_baseband_oscillator||field==ui::Field::matrix_link_baseband;
        const auto& options=this->field(base?ui::Field::transceiver_baseband:ui::Field::transceiver_shift).options;
        if(!std::ranges::any_of(options,[&](const auto& opt){return opt.enabled&&opt.id==id;}))return;
    }
    if(field==ui::Field::satellite_gain||field==ui::Field::legacy_sat_gain||field==ui::Field::tunnel_gain)field=ui::Field::transceiver_gain;
    if(closing()||field==ui::Field::count||!this->field(field).visible)return;
    if(impl_->overlay&&impl_->tunnel_selected()&&
       (field==ui::Field::tunnel_map_projection||field==ui::Field::tunnel_map_rotation)) {
        impl_->tunnel_controller.select(field,std::move(id));
        ++impl_->presentation_revision;return;
    }
    if(impl_->predictions()&&field!=ui::Field::fast_mode) {
        using F=ui::Field;
        if(!this->field(field).enabled)return;
        if(page()==ui::Page::predictions_matrix&&field==F::prediction_sources) {
            if(id!="direct"&&id!="traffic"&&id!="all")return;
            using Sources=satellite::SurveySources;
            const auto sources=id=="direct"?Sources::direct:id=="traffic"?Sources::traffic:Sources::all;
            impl_->matrix_controller.survey_sources(sources);
            impl_->legacy_controller.survey_sources(sources);
            impl_->prediction_sources.selected=std::move(id);
            ++impl_->presentation_revision;
        } else if(page()==ui::Page::predictions_tunnel&&
                  (field==F::tunnel_acquisition||field==F::tunnel_target||field==F::tunnel_power||
                   field==F::tunnel_source||field==F::tunnel_divider))
            impl_->tunnel_controller.select(field,std::move(id));
        return;
    }
    if(impl_->recovering()&&field!=ui::Field::fast_mode) {
        if(field==ui::Field::recovery_targets&&impl_->recovery_view!=ui::Command::recovery_overview)return;
        if(field==ui::Field::recovery_tle_target&&impl_->recovery_view!=ui::Command::recovery_show_tle)return;
        if(field==ui::Field::recovery_prediction_view&&impl_->recovery_view!=ui::Command::recovery_show_predictions)return;
        if(recovery_field(field)&&this->field(field).enabled) {
            impl_->recovery.select(field,std::move(id));
            if(field==ui::Field::recovery_source)impl_->recovery_view=ui::Command::recovery_overview;
            impl_->next_presentation={};
        }
        return;
    }
    if(impl_->screensaver()&&field!=ui::Field::fast_mode) {
        if(viewer_field(field)&&impl_->viewer.select(field,id)) {
            impl_->next_map=std::min(impl_->next_map,Clock::now()+impl_->map_interval());
            ++impl_->presentation_revision;
            impl_->next_presentation={};
        }
        return;
    }
    if(impl_->radio_change)return;
    if(impl_->recording()&&field!=ui::Field::fast_mode&&field!=ui::Field::transceiver_radio)return;
    if(field==ui::Field::transceiver_radio&&id!="virtual-guest"&&
       ((id=="virtual-host")!=virtual_radio::active())) {
        impl_->request_radio(std::move(id));
        return;
    }
    if(Transceiver::owns(field)) {
        if(field==ui::Field::transceiver_device&&virtual_radio::active()) {
            if(id=="bug") {impl_->copy_bug();return;}
            impl_->bug_until={};
        }
        if(impl_->recording())impl_->recorder.view(false,false);
        if(impl_->tunnel_selected())impl_->sync_tunnel_row();
        if(field==ui::Field::transceiver_time_acceleration&&id=="skip") {
            if(impl_->station.field(field).enabled) {
                ++impl_->pending_skips;
                impl_->poll_skip();
            }
        } else {
            if(field==ui::Field::transceiver_time_acceleration)impl_->cancel_skip();
            impl_->station.select(field,id);
        }
        if(impl_->recording())impl_->recording_view();
        if(impl_->tunnel_selected())impl_->sync_tunnel_input();
        if(impl_->tunnel_selected()&&field==ui::Field::transceiver_gain&&
           impl_->station.field(field).selected==id)impl_->tunnel_controller.select(ui::Field::tunnel_gain,id);
        if(!page_visible(page()))select_page(ui::Page::console);
        ++impl_->presentation_revision;return;
    }
    if(field==ui::Field::fast_mode) {
        const auto& mode=impl_->fast_mode;
        const auto option=std::ranges::find(mode.options,id,&ui::Option::id);
        if(!mode.enabled||option==mode.options.end()||!option->enabled)return;
        auto destination=ui::Page::console;
        if(id=="virtual-recording")destination=ui::Page::virtual_recording;
        else if(id=="satellite") {id="matrix";destination=ui::Page::matrix_satellite;}
        else if(id=="tunnel")destination=ui::Page::tunnel_satellite;
        else if(id=="legacy-satellite") {id="legacy";destination=ui::Page::legacy_satellite;}
        else if(id=="screensaver")destination=ui::Page::screensaver;
        else if(id=="predictions") {
            if(!impl_->can_manage())return;
            destination=ui::Page::predictions_files;
        }
        else if(id=="recovery") {
            if(!impl_->developer_mode.checked)return;
            destination=ui::Page::recovery;
        }
        if(id=="legacy-monitor") {
            // A detached monitor needs an operating owner. Never leave a
            // device open behind a page that promises map-only operation.
            if(impl_->map_mode()||impl_->predictions()||impl_->recording())select(field,"legacy");
            impl_->legacy_controller.open_monitor();
            ++impl_->monitor_request;
            impl_->monitor_confirmation=Clock::now()+std::chrono::seconds(1);
            ++impl_->presentation_revision;
            return;
        }
        if(impl_->monitor_confirmation!=Clock::time_point{}) {
            impl_->monitor_confirmation={};++impl_->presentation_revision;
        }
        if(mode.selected==id) {
            if(id=="matrix"||id=="legacy"||id=="tunnel")select_page(destination);
            return;
        }
        impl_->gesture={};
        dismiss_overlay();++impl_->mode_generation;
        impl_->share_positions();
        impl_->revoke_clipboard();
        const bool leaving_screensaver=impl_->screensaver();
        if(impl_->recording())impl_->recorder.view(false,false);
        if(id=="screensaver") {
            impl_->allow_automatic_saving(false);
            impl_->clock_armed=false;
        }
        // A received-content exception must be explicitly enabled in Matrix.
        const bool leave_station=id=="virtual-recording"||id=="screensaver"||id=="recovery"||id=="tunnel"||id=="predictions";
        if(leave_station||impl_->tunnel_selected())impl_->satellite_clock.cancel();
        if(impl_->predictions())impl_->matrix_controller.predictions_page(false);
        // A direct round-trip is how the operator configures the next Listen.
        // Leaving both views revokes all probe consent.
        if((impl_->tunnel_selected()||impl_->predictions())&&id!="predictions"&&id!="tunnel") {
            impl_->tunnel_controller.stop();
            impl_->tunnel_controller.show(false);
            impl_->resources.stop();
        }
        if(impl_->matrix_selected()||id=="matrix"||leave_station)impl_->set_shellcode(false);
        if(impl_->legacy_selected())impl_->legacy_controller.selected(false);
        if(impl_->fast_selected())impl_->fast_controller.set_selected(false);
        if(impl_->recovering()) {
            impl_->recovery.stop();
            impl_->recovery.show(false);
        }
        if(impl_->screensaver())impl_->viewer.show_screensaver(false);
        if((impl_->map_mode()||impl_->tunnel_selected()||impl_->predictions()||impl_->recording())&&!leave_station) {
            impl_->controller.resume();
            impl_->fast_controller.resume();
            impl_->legacy_controller.resume();
            impl_->matrix_controller.resume();
            if(impl_->started_session)impl_->controller.start();
        }
        impl_->page=destination;
        impl_->fast_mode.selected=std::move(id);
        impl_->sync_virtual_monitor();
        // Only an accepted selector change can activate the two writers.
        // Enabling them also saves eligible work accumulated in memory.
        if(leaving_screensaver&&!launch.smoke&&!impl_->recording()&&!virtual_radio::active()) {
            if(impl_->automatic_file_saving.checked)impl_->allow_automatic_saving(true);
            impl_->clock_armed=impl_->auto_clock.checked;
        }
        impl_->next=impl_->next_presentation={};
        impl_->sync_matrix_key();
        // Both standalone maps relinquish the shared tuner, including any
        // forced Legacy tracking or pending Matrix transmission.
        impl_->station.view(leave_station&&!impl_->tunnel_selected()?"screensaver":impl_->fast_mode.selected,
                            page(),!leave_station&&impl_->started_session&&!launch.smoke);
        if(leave_station) {
            impl_->resources.stop();
            impl_->controller.suspend();
            impl_->legacy_controller.suspend();
            impl_->fast_controller.suspend();
            impl_->matrix_controller.suspend();
            if(impl_->recording())impl_->recording_view();
            if(impl_->recovering()) {
                impl_->recovery_view=ui::Command::recovery_overview;
                impl_->recovery.set_cq(impl_->legacy_controller.field(ui::Field::legacy_template_cq).text,
                                       impl_->legacy_controller.field(ui::Field::legacy_sat_qo_rx_lo).text);
                const auto location=impl_->station_location();
                impl_->recovery.show(true,location.site,location.radius_miles);
            } else if(impl_->screensaver()) impl_->show_map();
        }
        if(impl_->predictions()) {
            impl_->matrix_controller.predictions_page(true);
            impl_->show_tunnel(false,true);
            impl_->refresh_manager();
        }
        if(impl_->tunnel_selected()) {
            impl_->show_tunnel(!launch.smoke);
            impl_->resources.start();
        }
        if(impl_->fast_selected()&&impl_->started_session&&(launch.simulation_only||(!launch.simulation&&!launch.smoke)))
            impl_->fast_controller.set_selected(true);
        ++impl_->presentation_revision;
    } else if(field==ui::Field::matrix_key) {
        if(impl_->matrix_key_controls_available()) {
            impl_->controller.select(ui::Field::key,std::move(id));impl_->sync_matrix_key();
        }
    } else if(field==ui::Field::matrix_security) {
        if(!impl_->matrix_key_controls_available()||id==impl_->controller.matrix_key_security())return;
        if(id=="amateur")activate(ui::Command::load_amateur);
        else if(id=="private")activate(ui::Command::open_keyfile);
    } else if(legacy_ui::owns(field)) {
        if(impl_->legacy_selected()) {
            impl_->legacy_controller.select(field,std::move(id));
            if(field==ui::Field::legacy_oscillator_prior||field==ui::Field::legacy_rig)impl_->station.check_oscillators();
            if(field==ui::Field::legacy_frequencies||field==ui::Field::legacy_shift_oscillator||
               field==ui::Field::legacy_time_preset)
                impl_->station.legacy_preset();
            sync_legacy_overlay();
        }
    }
    else if(fast_ui::owns(field)) {if(impl_->fast_selected()&&!impl_->legacy_controller.active())impl_->fast_controller.select(field,std::move(id));}
    else if(matrix_ui::owns(field)) {
        if(!impl_->matrix_selected())return;
        const bool virtual_source=field==ui::Field::matrix_source&&virtual_radio::active();
        const auto previous_shift=virtual_source?
            impl_->matrix_controller.field(ui::Field::matrix_link_rf_shift).text:std::string{};
        impl_->matrix_controller.select(field,std::move(id));
        if(field==ui::Field::matrix_link_preset||
           (virtual_source&&previous_shift!=impl_->matrix_controller.field(ui::Field::matrix_link_rf_shift).text))
            impl_->station.matrix_preset();
        if(!page_visible(page()))select_page(ui::Page::console);
    } else if(tunnel_ui::owns(field)) {
        if(field==ui::Field::tunnel_acquisition)return;
        if(impl_->tunnel_selected()&&(!tunnel_live_field(field)||
           (impl_->developer_mode.checked&&page()==ui::Page::tunnel_live)))
            impl_->tunnel_controller.select(field,std::move(id));
        if(impl_->tunnel_selected())impl_->sync_tunnel_row();
    }

}
void Application::select(const ui::Control& declaration,std::string id) {
    if((declaration.kind==ui::Kind::choice||declaration.kind==ui::Kind::list)&&accepts_input(declaration))
        select(declaration.field,std::move(id));
}
void Application::toggle(ui::Field field,bool value) {
    if(impl_->recording()&&field!=ui::Field::developer_mode) {
        if(!closing()&&field==ui::Field::virtual_recording_consent) {
            impl_->recording_view();
            impl_->recorder.select(field,value?"on":"off");
        }
        return;
    }
    if(closing()||field==ui::Field::count||!this->field(field).visible)return;
    if(field==ui::Field::simple_mode) {
        // Change operating modes only from the passive viewer. Entry into
        // Screensaver has already disarmed any scheduled work.
        if(!impl_->screensaver()||impl_->simple_mode.checked==value)return;
        if(value)toggle(ui::Field::developer_mode,false);
        impl_->simple_mode.checked=value;
        impl_->developer_mode.visible=!value;
        impl_->matrix_controller.set_simple_mode(value);
        impl_->station.set_simple_mode(value);
        impl_->update_modem_options();
        impl_->next_presentation={};
        ++impl_->presentation_revision;
        return;
    }
    if(field==ui::Field::tunnel_probes||field==ui::Field::tunnel_prior_quiet) {
        if(impl_->predictions()&&page()==ui::Page::predictions_tunnel)
            impl_->tunnel_controller.toggle(field,value);
        return;
    }
    if(impl_->predictions()&&field!=ui::Field::developer_mode&&field!=ui::Field::satellite_ft_intensive)return;
    if(impl_->map_mode()&&field!=ui::Field::developer_mode) {
        if(field==ui::Field::satellite_auto_clock&&impl_->screensaver()) {
            if(impl_->auto_clock.checked!=value) {
                impl_->auto_clock.checked=value;
                impl_->satellite_clock.cancel();
                impl_->clock_status.text=value?"Waiting for FT4/FT8 agreement":"Off · enable on Screensaver";
                ++impl_->presentation_revision;
            }
            return;
        }
        if(field==ui::Field::automatic_file_saving&&impl_->screensaver()) {
            if(impl_->automatic_file_saving.checked!=value) {
                impl_->automatic_file_saving.checked=value;
                ++impl_->presentation_revision;
            }
            return;
        }
        if(impl_->recovering()&&(field==ui::Field::recovery_probe||field==ui::Field::recovery_maintain||
           field==ui::Field::recovery_no_hf)&&this->field(field).enabled)
            impl_->recovery.toggle(field,value);
        return;
    }
    // The modem selector only accepts choice IDs; obsolete toggle callbacks are inert.
    if(field==ui::Field::fast_mode)return;
    if(field==ui::Field::legacy_historical_search||field==ui::Field::satellite_ft_intensive) {
        if(!this->field(field).enabled||impl_->legacy_controller.sos_alert())return;
        if(field==ui::Field::legacy_historical_search?!impl_->legacy_selected():
           (!impl_->matrix_selected()||page()!=ui::Page::matrix_satellite)&&page()!=ui::Page::predictions_matrix)return;
        impl_->legacy_controller.set_ft_intensive(value);
        impl_->matrix_controller.set_ft_intensive(value);
        return;
    }
    if(legacy_ui::owns(field)) {
        if(impl_->legacy_selected()) {impl_->legacy_controller.toggle(field,value);sync_legacy_overlay();}
    } else if(fast_ui::owns(field)) {
        if(impl_->fast_selected()&&!impl_->legacy_controller.active())impl_->fast_controller.toggle(field,value);
    } else if(matrix_ui::owns(field)) {
        if(impl_->matrix_selected())impl_->matrix_controller.toggle(field,value);
    } else if(tunnel_ui::owns(field)) {
        if(field==ui::Field::tunnel_monitor_echo&&value&&page()!=ui::Page::tunnel_satellite&&
           !(impl_->developer_mode.checked&&page()==ui::Page::tunnel_live))return;
        if(impl_->tunnel_selected()&&(!tunnel_live_field(field)||
           (impl_->developer_mode.checked&&page()==ui::Page::tunnel_live)))
            impl_->tunnel_controller.toggle(field,value);
    } else if(field==ui::Field::developer_mode) {
        if(impl_->developer_mode.checked==value)return;
        if(!value&&impl_->tunnel_selected()) {
            impl_->tunnel_controller.toggle(ui::Field::tunnel_test_to_fail,false);
            impl_->tunnel_controller.toggle(ui::Field::tunnel_probes,false);
            impl_->tunnel_controller.activate(ui::Command::tunnel_cancel);
            impl_->tunnel_controller.activate(ui::Command::tunnel_suite_stop);
            if(!impl_->tunnel_controller.running())
                impl_->tunnel_controller.toggle(ui::Field::tunnel_monitor_echo,false);
        }
        if(!value&&(impl_->recovering()||impl_->recording())) {
            // Leaving the recorder revokes consent. A pending radio change
            // must not block the switch or restart a device on Screensaver.
            if(impl_->recording())impl_->radio_change.reset();
            select(ui::Field::fast_mode,"screensaver");
        }
        impl_->developer_mode.checked=value;
        impl_->update_modem_options();
        impl_->fast_controller.set_developer_mode(value);
        impl_->legacy_controller.set_developer_mode(value);
        if(!value)impl_->matrix_controller.dismiss_satellite_tools();
        impl_->shellcode_mode.visible=value;
        if(!value)impl_->set_shellcode(false);
        impl_->update_shellcode_availability();
        if(!page_visible(page()))select_page(impl_->tunnel_selected()?ui::Page::tunnel_satellite:ui::Page::console);
        // Expose changed modem choices before the next periodic map refresh.
        impl_->next_presentation={};
        ++impl_->presentation_revision;
    } else if(field==ui::Field::shellcode_mode) {
        if(impl_->developer_mode.checked&&(!value||!impl_->matrix_selected()||impl_->matrix_controller.private_ready()))
            impl_->set_shellcode(value);
    }
}
void Application::toggle(const ui::Control& declaration,bool value) {
    if(declaration.kind==ui::Kind::toggle&&accepts_input(declaration))toggle(declaration.field,value);
}
void Application::scroll(const ui::Control& declaration,int position,bool dragging) {
    if(declaration.kind!=ui::Kind::scrollbar||!accepts_input(declaration))return;
    if(declaration.field==ui::Field::matrix_history_scroll)impl_->matrix_controller.scroll_history(position,dragging);
    else if(declaration.field==ui::Field::satellite_history) {
        impl_->matrix_controller.satellite_history(position,dragging);
        impl_->next_presentation={};
    }
    else if(declaration.field==ui::Field::tunnel_history) {
        impl_->tunnel_controller.seek(position,dragging);
        impl_->next_presentation={};
    }
    else if(declaration.field==ui::Field::legacy_sat_history) {
        if(impl_->screensaver()) {
            impl_->viewer.seek_map(position,dragging);
            if(!dragging)impl_->next_map=Clock::now()+impl_->map_interval();
            ++impl_->presentation_revision;
        } else impl_->legacy_controller.satellite_seek(position,dragging);
        impl_->next_presentation={};
    }
    else if(declaration.field==ui::Field::legacy_history_scroll)impl_->legacy_controller.seek_history(position,dragging);
    else if(declaration.field==ui::Field::legacy_practice_scroll)impl_->legacy_controller.seek_practice(position,dragging);
}
void Application::activate(ui::Command command) {
    if(impl_->recording()) {
        if(command==ui::Command::virtual_recording_stop)impl_->recorder.select(ui::Field::virtual_recording_stop,"stop");
        return;
    }
    if(impl_->radio_change||(virtual_radio::active()&&command==ui::Command::satellite_save))return;
    if(closing()||impl_->screensaver())return;
    if(impl_->predictions()) {
        if(!enabled(command))return;
        if(command!=ui::Command::satellite_save)impl_->matrix_controller.activate(command);
        if(command==ui::Command::satellite_reload&&!impl_->models->pending_imports()) {
            impl_->legacy_controller.reload_predictions();
            impl_->share_positions();
            impl_->show_tunnel(false,true);
        }
        impl_->refresh_manager(command==ui::Command::satellite_save);
        return;
    }
    if(impl_->recovering()||recovery_command(command)) {
        if(!enabled(command))return;
        if(recovery_tab(command)) {
            impl_->recovery_view=command;
            ++impl_->presentation_revision;
        } else impl_->recovery.activate(command);
        impl_->next=impl_->next_presentation={};
        return;
    }
    if(command==ui::Command::matrix_run_operation||command==ui::Command::matrix_start)impl_->station.check_oscillators();
    // Map observations and satellite timing are shared across this instance.
    // Keep each modem's other receive history local to its own action.
    if(command==ui::Command::matrix_clear_received||command==ui::Command::legacy_clear_received||
       command==ui::Command::fast_clear_received||command==ui::Command::tunnel_clear_received) {
        if(!enabled(command))return;
        if(impl_->auto_clock.checked&&impl_->clock_armed) {
            const bool had_timing=impl_->satellite_clock.can_clear();
            impl_->satellite_clock.reject(host_utc());
            impl_->matrix_controller.set_satellite_clock(nullptr);
            if(had_timing&&command!=ui::Command::matrix_clear_received)
                impl_->matrix_controller.reset_satellite_capture();
            impl_->clock_status.text=impl_->satellite_clock.status();
            ++impl_->presentation_revision;
            impl_->next=impl_->next_presentation={};
        }
        if(command==ui::Command::matrix_clear_received)impl_->cancel_message_copy();
        else impl_->revoke_clipboard();
        if(command!=ui::Command::matrix_clear_received)impl_->matrix_controller.clear_map_spots();
        if(command!=ui::Command::legacy_clear_received)impl_->legacy_controller.clear_map_spots();
    }
    if(command==ui::Command::matrix_cancel&&impl_->station.observing_tx()) {
        impl_->matrix_controller.activate(command);return;
    }
    if(command==ui::Command::legacy_practice_guide) {
        if(!accepts_surface(0)||page()!=ui::Page::legacy_practice||!enabled(command)||impl_->overlay||
           impl_->legacy_controller.reviewing_distress())return;
        release_keys();
        install_overlay(legacy_ui::practice_guide(field(ui::Field::legacy_practice_reverse).checked));
        impl_->practice_guide=true;
        return;
    }
    if(command==ui::Command::legacy_gnss_apply) {
        if(enabled(command))
            if(auto site=impl_->legacy_controller.apply_gnss_site()) {
                impl_->matrix_controller.use_gnss_site(*site);
                impl_->share_positions();
            }
        return;
    }
    if(legacy_ui::owns(command)) {
        if((command==ui::Command::legacy_scan_start||command==ui::Command::legacy_ft_cal_scan||
           command==ui::Command::legacy_gnss_park||
           command==ui::Command::legacy_time_scan||command==ui::Command::legacy_use_cq||
            command==ui::Command::legacy_use_73)&&!enabled(command))return;
        if(command==ui::Command::legacy_gnss_park)
            impl_->legacy_controller.set_motion_oscillators(field(ui::Field::matrix_link_shift_oscillator).selected,
                                                            field(ui::Field::matrix_link_baseband).selected);
        if(impl_->legacy_selected()) {impl_->legacy_controller.activate(command);sync_legacy_overlay();}
        if(command==ui::Command::legacy_apply_calibration||command==ui::Command::legacy_reset_calibration||
           command==ui::Command::legacy_sat_listen)impl_->station.check_oscillators();
        return;
    }
    if(command==ui::Command::dismiss_overlay) {dismiss_overlay();return;}
    if(command==ui::Command::legacy_sat_full_map) {
        if(enabled(command))install_overlay(ui::legacy_satellite_map_overlay_definition());
        return;
    }
    if(command==ui::Command::satellite_full_map) {
        if(enabled(command))show_overlay(ui::satellite_map_overlay_definition());
        return;
    }
    if(command==ui::Command::fast_toggle_qr_expanded||command==ui::Command::toggle_qr_expanded) {
        if(enabled(command)) {
            if(impl_->overlay)dismiss_overlay();
            else if(command==ui::Command::fast_toggle_qr_expanded)
                show_overlay(ui::qr_overlay_definition(ui::Bitmap::fast_qr,ui::ScreenScope::fast));
            else if(impl_->matrix_selected())
                show_overlay(ui::qr_overlay_definition(ui::Bitmap::matrix_qr,ui::ScreenScope::matrix));
        }
        return;
    }
    if(impl_->matrix_selected()&&(command==ui::Command::open_keyfile||command==ui::Command::generate_keyfile||
       command==ui::Command::load_amateur||command==ui::Command::show_key_folder||
       command==ui::Command::acknowledge_key_failure)) {
        if(!enabled(command))return;
        impl_->controller.activate(command);impl_->sync_matrix_key();return;
    }
    if(fast_ui::owns(command)) {
        if(impl_->fast_selected()&&!impl_->legacy_controller.active())impl_->fast_controller.activate(command);
        return;
    }
    if(matrix_ui::owns(command)) {
        if(!impl_->matrix_selected())return;
        if(command==ui::Command::matrix_delete_signal&&impl_->message_copy&&
           impl_->message_copy->row==field(ui::Field::matrix_signals).selected)
            impl_->cancel_message_copy();
        if((matrix_ui::satellite_developer_action(command)||command==ui::Command::matrix_load_link_command||
            command==ui::Command::matrix_run_operation)&&
           !enabled(command))return;
        impl_->matrix_controller.activate(command);
        if(command==ui::Command::matrix_load_link_command)impl_->station.matrix_preset();
        if(!page_visible(page()))select_page(ui::Page::console);
        return;
    }
    if(tunnel_ui::owns(command)) {
        if(impl_->tunnel_selected()&&enabled(command)) {
            if(command==ui::Command::tunnel_full_map)show_overlay(ui::tunnel_map_overlay_definition());
            else impl_->tunnel_controller.activate(command);
            impl_->sync_tunnel_row();
        }
        return;
    }
}
void Application::activate(const ui::Control& declaration) {
    if(!accepts_input(declaration))return;
    activate(declaration.command);
    if(declaration.release!=ui::Command::none)activate(declaration.release);
}
void Application::press(const ui::Control& declaration,bool down) {
    if(declaration.release==ui::Command::none||declaration.kind!=ui::Kind::action)return;
    if(down) {
        if(accepts_input(declaration))activate(declaration.command);
    } else activate(declaration.release);
}
bool Application::key_edges_active() const {
    return page()==ui::Page::legacy_practice&&impl_->legacy_selected()&&accepts_surface(0)&&
           impl_->legacy_controller.enabled(ui::Command::legacy_practice_key);
}
bool Application::key_edge(ui::KeyStroke stroke,bool down,bool repeat) {
    if(!key_edges_active())return false;
    return impl_->legacy_controller.practice_key(stroke,down,repeat);
}
void Application::release_keys() {
    impl_->legacy_controller.release_practice_keys();
}
void Application::scroll_detached_monitor(int wheel) {
    // Adapters report positive wheel motion for up. The newest row is
    // at the top, so a downward wheel step goes into older audio.
    if(wheel&&accepts_surface(0)&&impl_->legacy_controller.monitor_open())
        impl_->legacy_controller.scroll_history_rows(-std::clamp(wheel,-4,4)*legacy_ui::Waterfall::wheel_rows);
}
void Application::seek_detached_monitor(int position,bool dragging) {
    if(accepts_surface(0)&&impl_->legacy_controller.monitor_open())impl_->legacy_controller.seek_history(position,dragging);
}
void Application::gesture(const ui::Control& declaration,ui::Command command) {
    if(command==ui::Command::none)return;
    if(command!=declaration.click&&command!=declaration.right_click&&command!=declaration.double_click&&
       command!=declaration.wheel_up&&command!=declaration.wheel_down&&
       command!=declaration.ctrl_wheel_up&&command!=declaration.ctrl_wheel_down)return;
    if(accepts_input(declaration)&&enabled(command))activate(command);
}
void Application::set_local_key_files_available(bool available) {
    impl_->legacy_controller.set_local_key_files_available(available);
}
void Application::bitmap_pointer(const ui::Control& control,unsigned x,unsigned y,unsigned width,unsigned height,
        bool click,std::uint64_t revision,bool detached,bool dragging,bool right,BitmapPhase phase) {
    if(control.bitmap==ui::Bitmap::tunnel_map) {
        if(!control.surface||!impl_->tunnel_selected()||detached||!accepts_input(control))return;
        // Pannable maps share Screensaver's BitmapGesture protocol. During
        // a pan, click distinguishes motion from a fresh press. The adapter
        // sends a separate click only if the pointer stayed put.
        if(dragging&&!right)
            impl_->rotated(impl_->tunnel_controller.map_drag(x,y,width,height,click));
        else if(click&&!dragging)
            impl_->tunnel_controller.map_click(x,y,width,height,revision,true,right);
        return;
    }
    if(control.bitmap==ui::Bitmap::satellite_tuning_bar) {
        if(impl_->tunnel_selected()||detached||right||!accepts_input(control))return;
        auto& gesture=impl_->gesture;
        if(phase==BitmapPhase::cancel) {
            gesture={};++impl_->presentation_revision;
            return;
        }
        if(!width||!height||width>16384||height>16384)return;
        const auto& frame=impl_->scale();
        if(!frame.index||*frame.index>=satellite::catalog().size())return;
        const auto now=Clock::now();
        const bool release=phase==BitmapPhase::release;
        const bool inside=x<width&&y<height;
        if(!inside) {
            if(release)gesture.press.reset();
            if(!gesture.press&&gesture.hover&&gesture.caption_due==Clock::time_point{}) {
                gesture.caption_due=now+std::chrono::milliseconds(400);
                gesture.wheel_until={};
            }
            return;
        }
        // Moves can arrive faster than the next frame is painted. Accept
        // the image that started this sweep or the last one it used, but
        // only while scale() still recognizes the same unlocked target.
        const bool captured=(dragging||release)&&gesture.press&&
            (revision==gesture.press->revision||(gesture.drag&&revision==gesture.drag->revision));
        if(revision!=impl_->scale_revision&&!captured)return;
        const Impl::ScalePosition at{x,y,width,height,revision};
        gesture.hover=at;gesture.caption_due={};
        if(gesture.caption_visible) {
            gesture.caption_visible=false;
            ++impl_->presentation_revision;impl_->next_presentation={};
        }
        if(phase==BitmapPhase::reset||(phase==BitmapPhase::press&&gesture.click&&
           now<gesture.click_due&&gesture.click->revision==revision&&at.near(*gesture.click))) {
            impl_->reset_scale(at,now);
        } else if(phase==BitmapPhase::press) {
            gesture.click.reset();gesture.press=at;
            gesture.reset.reset();
            gesture.drag.reset();gesture.wheel_until={};
            if(at.path()==ScalePath::together) {
                // A split pair follows the agreed downlink, even before
                // the first motion event. Keep the press revision captured
                // so dragging can continue on the still-displayed frame.
                const auto& mode=satellite::catalog()[*frame.index];
                const double up=satellite_uplink_coordinate(mode,frame.windows.uplink_hz.value_or(0.));
                if(up>0.&&!mode.fm_only&&std::abs(up-frame.frequency)>=.5)
                    impl_->tune_scale(at,ScalePath::together);
            }
        } else if(dragging||release) {
            if(!gesture.press)return;
            const auto start=*gesture.press;
            if(width!=start.width||height!=start.height) {gesture.press.reset();return;}
            if(release)gesture.press.reset();
            if(gesture.drag||start.x!=x||!start.near(at)) {
                if(gesture.drag&&gesture.drag->x==x)return;
                gesture.recall.reset();
                gesture.drag=at;
                impl_->tune_scale(at,start.path());
            } else if(release) {
                // Wait for a possible second click before recalling a preset.
                gesture.click=at;
                // A split center press may already have moved the needles
                // before the frontend received a new frame for the release.
                if(start.path()==ScalePath::together)gesture.click->revision=impl_->scale_revision;
                gesture.click_due=now+std::chrono::milliseconds(320);
            }
        } else if(click) {
            // An already resolved single click, e.g. a keyboard selection.
            gesture.click.reset();gesture.recall.reset();gesture.reset.reset();
            impl_->tune_scale(at,ScalePath::paired);
        }
        return;
    }
    if(control.bitmap==ui::Bitmap::matrix_satellite_map) {
        if(right&&!control.surface)return;
        if(!detached&&(click||dragging)&&accepts_input(control)&&width&&height&&width<=16384&&height<=16384&&
           x<width&&y<height) {
            if(dragging&&!right)
                impl_->rotated(impl_->matrix_controller.satellite_drag(x,y,width,height,revision,click,control.surface!=0));
            else if(!dragging)
                impl_->matrix_controller.satellite_click(x,y,width,height,revision,right,control.surface!=0);
            if(!dragging)impl_->next_presentation={};
        }
        return;
    }
    if(control.bitmap==ui::Bitmap::legacy_sat_map) {
        if(!detached&&(click||dragging)&&accepts_input(control)&&width&&height&&width<=16384&&height<=16384&&
           x<width&&y<height) {
            if(impl_->recovering()) {
                if(dragging&&!right)impl_->rotated(impl_->recovery.map_drag(x,y,width,height,revision,click));
                else if(!dragging)impl_->recovery.map_click(x,y,width,height,revision,right);
            } else if(impl_->screensaver()) {
                if(dragging&&!right)impl_->rotated(impl_->viewer.map_drag(x,y,width,height,revision,click,true));
                else if(!dragging)impl_->viewer.map_click(x,y,width,height,revision,right,true);
            } else if(dragging&&!right)
                impl_->rotated(impl_->legacy_controller.satellite_drag(x,y,width,height,revision,click,control.surface!=0));
            else if(!dragging)
                impl_->legacy_controller.satellite_click(x,y,width,height,revision,right,control.surface!=0);
            if(!dragging)impl_->next_presentation={};
        }
        return;
    }
    if(right)return;
    if(control.bitmap==ui::Bitmap::legacy_map) {
        if(detached||!click||dragging||!accepts_input(control)||!width||!height||width>16384||height>16384||
           x>=width||y>=height||revision!=impl_->legacy_controller.map_revision())return;
        impl_->legacy_controller.map_click(x,y,width,height,revision);
        if(control.surface)dismiss_overlay();
        else install_overlay(ui::world_map_overlay_definition());
        return;
    }
    if(!accepts_surface(0))return;
    if(control.bitmap!=ui::Bitmap::legacy_waterfall)return;
    if(detached?!impl_->legacy_controller.monitor_open():!accepts_input(control))return;
    impl_->legacy_controller.pointer(x,y,width,height,click,revision,dragging);
}
void Application::bitmap_wheel(const ui::Control& control,int steps,std::uint64_t revision,unsigned width,
        unsigned y,unsigned height) {
    if(impl_->tunnel_selected()||!steps||!width||width>16384||!height||height>16384||y>=height||
       !control.bitmap_wheel||control.bitmap!=ui::Bitmap::satellite_tuning_bar||!accepts_input(control))return;
    const auto& frame=impl_->scale();
    const auto catalog=satellite::catalog();
    if(!frame.index||*frame.index>=catalog.size()||revision!=impl_->scale_revision||frame.locked)return;
    const auto& mode=catalog[*frame.index];
    auto& gesture=impl_->gesture;
    const auto now=Clock::now();
    gesture.click.reset();gesture.recall.reset();gesture.reset.reset();
    if(now>=gesture.wheel_until)
        gesture.wheel_path=satellite_scale_path(y,height);
    gesture.wheel_until=now+std::chrono::milliseconds(180);
    const auto path=mode.receive_only()||mode.fm_only?ScalePath::paired:gesture.wheel_path;
    const double start=path==ScalePath::uplink?
        satellite_uplink_coordinate(mode,frame.windows.uplink_hz.value_or(0)):frame.frequency;
    if(path==ScalePath::uplink&&start<=0)return;
    auto point=satellite_scale_step(mode,start,std::clamp(steps,-64,64),width,frame.windows);
    if(!point||(path==ScalePath::uplink&&!point->uplink_hz))return;
    point->path=path;
    if(impl_->station.tune(*point))impl_->next_presentation={};
}
void Application::text_hover(const ui::Control& control,std::size_t offset,std::uint64_t revision) {
    if((control.field==ui::Field::legacy_transcript||control.field==ui::Field::legacy_labels)&&accepts_input(control))
        impl_->legacy_controller.text_hover(offset,revision,control.field);
}
std::optional<DetachedMonitorPresentation> Application::detached_monitor() const {
    if(closing()||!impl_->legacy_controller.monitor_open())return {};
    for(const auto& plot:legacy_ui::screen())if(plot.bitmap==ui::Bitmap::legacy_waterfall) {
        return DetachedMonitorPresentation{plot,ui::Field::legacy_hovered_key,
            "Legacy monitor · "+impl_->legacy_controller.bitmap_title(),"Last hovered public key",
            impl_->legacy_controller.command_label(ui::Command::legacy_quarantine_key).empty()?"Quarantine Public Key":
                impl_->legacy_controller.command_label(ui::Command::legacy_quarantine_key),
            accepts_surface(0)&&impl_->legacy_controller.enabled(ui::Command::legacy_quarantine_key),
            impl_->legacy_controller.field(ui::Field::legacy_history_scroll).scroll,impl_->monitor_request};
    }
    return {};
}
void Application::close_detached_monitor() {
    impl_->monitor_confirmation={};
    impl_->legacy_controller.close_monitor();
}
void Application::detached_monitor_quarantine() {
    if(accepts_surface(0)&&impl_->legacy_controller.monitor_open())
        impl_->legacy_controller.activate(ui::Command::legacy_quarantine_key);
}
std::shared_ptr<const ui::OverlayDefinition> Application::overlay() const {return impl_->overlay;}
void Application::sync_legacy_overlay() {
    if(impl_->overlay&&std::ranges::any_of(impl_->overlay->controls,[](const auto& c) {
        return c.bitmap==ui::Bitmap::legacy_sat_map;
    }))return;
    // A changed draft or setting also invalidates a pending review. Native
    // callbacks from the old surface cannot confirm a later one.
    if(impl_->legacy_controller.reviewing_distress()) {
        if(impl_->practice_guide)dismiss_overlay();
        if(!impl_->overlay)show_overlay(legacy_ui::distress_overlay(field(ui::Field::legacy_profile).selected=="morse"));
    } else if(impl_->overlay&&!impl_->practice_guide)dismiss_overlay();
}
void Application::show_overlay(ui::OverlayDefinition definition) {
    if(closing()||(impl_->legacy_selected()&&(!impl_->legacy_controller.reviewing_distress()||impl_->overlay)))return;
    install_overlay(std::move(definition));
}
void Application::install_overlay(ui::OverlayDefinition definition) {
    if(impl_->matrix_selected())impl_->matrix_controller.end_history_drag();
    for(const auto& binding:definition.policy.keys)
        if(binding.stroke.key==ui::Key::other)throw std::invalid_argument("Overlay key bindings require a named key");
    impl_->gesture={};
    definition.generation=++impl_->overlay_generation;
    for(auto& control:definition.controls)control.surface=definition.generation;
    impl_->overlay=std::make_shared<const ui::OverlayDefinition>(std::move(definition));
    ++impl_->presentation_revision;
}
void Application::dismiss_overlay() {
    if(impl_->overlay) {
        if(impl_->legacy_selected()&&!impl_->practice_guide)impl_->legacy_controller.dismiss_distress();
        if(impl_->tunnel_selected())impl_->tunnel_controller.dismiss_map();
        if(impl_->matrix_selected()&&page()==ui::Page::matrix_satellite)
            impl_->matrix_controller.dismiss_satellite_map();
        impl_->share_positions();
        impl_->practice_guide=false;
        impl_->overlay.reset();++impl_->presentation_revision;
    }
}
bool Application::overlay_key(ui::KeyStroke key,bool service_active,bool popup_active) {
    if(closing())return false;
    const auto action=ui::overlay_key_action(impl_->overlay.get(),key,service_active||impl_->service_active,popup_active);
    if(action.consumed&&action.command!=ui::Command::none&&enabled(action.command))activate(action.command);
    return action.consumed;
}
ui::OverlayLayers Application::overlay_layers(bool service_active) const {
    return ui::overlay_layers(impl_->overlay.get(),service_active||impl_->service_active);
}
void Application::set_service_active(bool active) {
    if(active&&!impl_->service_active) {impl_->gesture={};release_keys();}
    impl_->service_active=active;
}
bool Application::accepts_surface(std::uint64_t surface) const {
    if(closing()||impl_->service_active)return false;
    if(surface)return impl_->overlay&&impl_->overlay->generation==surface;
    const auto layers=overlay_layers();return layers.enable_background;
}
void Application::dispatch(ui::Command command,std::uint64_t surface) {
    if(accepts_surface(surface)&&enabled(command))activate(command);
}
void Application::navigate(ui::Page page) {if(accepts_surface(0))select_page(page);}
ui::ControlLayout Application::control_layout(const ui::Control& declaration,int width,int height,
        std::span<const ui::Control> declarations) const {
    if(prediction_page(declaration.page)) {
        const auto page=page_bounds(width,height),cell=declaration.page_cell;
        const auto left=cell.x*page.w/1200;
        const auto right=(cell.x+cell.w)*page.w/1200;
        const auto h=declaration.field==ui::Field::prediction_summary?page.h-cell.y-10:cell.h;
        return ui::control_content_layout(declaration,control(declaration).state,
            {page.x+left,page.y+cell.y,right-left,std::max(1,h)});
    }
    if(declaration.page==ui::Page::tunnel_satellite||declaration.page==ui::Page::tunnel_live)
        return ui::control_content_layout(declaration,control(declaration).state,
            tunnel_ui::bounds(declaration,page_bounds(width,height)));
    if((impl_->map_mode()||impl_->predictions())&&(declaration.field==ui::Field::developer_mode||
       declaration.field==ui::Field::fast_mode||declaration.field==ui::Field::simple_mode||
       declaration.field==ui::Field::automatic_file_saving||
       declaration.field==ui::Field::satellite_auto_clock)) {
        const int left=width<1131?ui::margin:169;
        const bool wrap=impl_->screensaver()&&width<2000;
        const int mode_width=impl_->predictions()?226:175;
        const int simple=left+mode_width+6;
        const int toggles=wrap?ui::margin:simple+(impl_->screensaver()?134:0);
        const int y=wrap?48:12;
        const auto frame=declaration.field==ui::Field::fast_mode?ui::Rect{left,12,mode_width,28}:
            declaration.field==ui::Field::simple_mode?ui::Rect{simple,12,128,24}:
            declaration.field==ui::Field::developer_mode?ui::Rect{toggles,y,150,24}:
            declaration.field==ui::Field::satellite_auto_clock?ui::Rect{toggles+692,y,150,24}:
            ui::Rect{toggles+156,y,530,24};
        return ui::control_content_layout(declaration,control(declaration).state,frame);
    }
    if(declaration.page==ui::Page::recovery)
        return ui::control_content_layout(declaration,control(declaration).state,
            recovery_rect(declaration,page_bounds(width,height),impl_->recovery_view,
                impl_->recovery.field(ui::Field::recovery_source).selected.starts_with("discover_"),
                impl_->recovery.field(ui::Field::recovery_prediction_view).visible));
    if(declaration.page==ui::Page::screensaver) {
        const auto frame=viewer_rect(declaration,page_bounds(width,height),
                                     field(ui::Field::legacy_sat_projection).selected);
        return ui::control_content_layout(declaration,control(declaration).state,frame);
    }
    if(!impl_->developer_mode.checked&&declaration.page==ui::Page::matrix_satellite&&
       declaration.command==ui::Command::satellite_show_pass) {
        auto tab=declaration;
        tab.page_cell=matrix_ui::satellite_tab_cell(tab.command,false);
        return ui::control_layout(tab,control(declaration).state,width,height,declarations,false,false,page_bounds(width,height));
    }
    if(declaration.field==ui::Field::matrix_header_status&&!impl_->legacy_controller.sos_alert()&&
       (impl_->legacy_selected()||(impl_->matrix_selected()&&page()==ui::Page::matrix_satellite))) {
        const ui::DesktopLayout layout(width,height);
        auto frame=layout[ui::Slot::matrix_header_status];
        frame.w=std::max(0,layout[ui::Slot::ft_intensive].x-frame.x-5);
        return ui::control_content_layout(declaration,control(declaration).state,frame);
    }
    return ui::control_layout(declaration,control(declaration).state,width,height,declarations,
                              false,false,
                              page_bounds(width,height),impl_->matrix_selected()&&impl_->developer_mode.checked,
                              impl_->station.satellite(),impl_->developer_mode.checked,impl_->simple_mode.checked,
                              impl_->station.receive_path_visible(),impl_->station.virtual_controls());
}
ui::Rect Application::page_bounds(int width,int height) const {
    if(impl_->predictions())return {ui::margin,86,width-2*ui::margin,height-86};
    if(impl_->map_mode()) {
        const int top=impl_->screensaver()&&width<2000?78:54;
        return {ui::margin,top,width-2*ui::margin,height-top};
    }
    if(impl_->legacy_selected()||impl_->recording())return {ui::margin,ui::fast_page_top,width-2*ui::margin,height-ui::fast_page_top};
    if(impl_->fast_selected())return ui::fast_page_rect(width,height);
    if(impl_->matrix_selected())return ui::matrix_page_rect(width,height);
    if(impl_->tunnel_selected())return {ui::margin,ui::fast_page_top,width-2*ui::margin,height-ui::fast_page_top};
    return ui::page_rect(width,height);
}
ui::Rect Application::tabs_bounds(int width,int height) const {
    if(impl_->predictions())return {ui::margin,51,width-2*ui::margin,28};
    if(impl_->map_mode())return {};
    if(impl_->fast_selected()||impl_->matrix_selected()||impl_->legacy_selected()||impl_->tunnel_selected())
        return {ui::margin,ui::fast_page_top-28,width-2*ui::margin,28};
    return ui::tabs_rect(width,height);
}
std::vector<ui::TabLayout> Application::tab_layout(int width,int height) const {
    auto result=ui::tab_layout(width,height,ui::pages());
    const bool matrix=impl_->matrix_selected();
    for(auto& tab:result)tab.visible=!impl_->map_mode()&&page_visible(tab.page);
    if(matrix) {
        const auto suite=std::ranges::find(result,ui::Page::matrix_test_suite,&ui::TabLayout::page);
        if(suite!=result.end())std::rotate(suite,suite+1,result.end());
    }
    const auto bounds=tabs_bounds(width,height);
    if(impl_->fast_selected()||matrix||impl_->legacy_selected()||impl_->tunnel_selected()||impl_->predictions()) {
        int total_width=0;
        for(const auto& tab:result)if(tab.visible)total_width+=tab.frame.w;
        int available=total_width;
        if(matrix) {
            const bool developer=impl_->developer_mode.checked;
            const auto controls=ui::DesktopLayout(width,height,true,false,developer);
            const auto& choice=controls[developer?ui::Slot::matrix_link_preset:ui::Slot::matrix_qr_brightness];
            available=std::clamp(choice.x-bounds.x-8,0,total_width);
        }
        int used=0;
        int x=bounds.x;
        for(auto& tab:result) {
            tab.frame.x=x;
            tab.frame.y=bounds.y;
            if(!tab.visible)continue;
            used+=tab.frame.w;
            const int end=bounds.x+used*available/total_width;
            tab.frame.w=end-x;
            x=end;
        }
    }
    return result;
}
bool Application::page_visible(ui::Page page) const {
    if(impl_->recording())return impl_->developer_mode.checked&&page==ui::Page::virtual_recording;
    if(impl_->simple_mode.checked&&(page==ui::Page::matrix_satellite||page==ui::Page::tunnel_satellite||
       page==ui::Page::tunnel_live||prediction_page(page)||page==ui::Page::recovery))return false;
    if(impl_->predictions())return prediction_page(page);
    if(impl_->tunnel_selected())
        return (page==ui::Page::tunnel_satellite||page==ui::Page::tunnel_live)&&
            (page!=ui::Page::tunnel_live||impl_->developer_mode.checked);
    if(impl_->recovering())return page==ui::Page::recovery&&impl_->developer_mode.checked;
    if(impl_->screensaver())return page==ui::Page::screensaver;
    const bool fast_page=page==ui::Page::fast_modem||page==ui::Page::fast_simulation;
    const bool matrix_page=is_matrix_page(page);
    if(impl_->fast_selected()) {
        if(page!=ui::Page::console&&!fast_page)return false;
    } else if(impl_->matrix_selected()) {
        if(page!=ui::Page::console&&!matrix_page)return false;
        if(launch.simulation_only&&page==ui::Page::matrix_transmission)return false;
        if(page==ui::Page::matrix_fhss)return !impl_->station.satellite()&&field(ui::Field::matrix_fhss).selected=="fake-list";
    } else if(impl_->legacy_selected()) {
        if(page!=ui::Page::console&&page!=ui::Page::legacy_trust&&page!=ui::Page::legacy_map&&
           (page!=ui::Page::legacy_satellite||launch.simulation_only||launch.smoke)&&
           page!=ui::Page::legacy_templates&&page!=ui::Page::legacy_radio&&
           page!=ui::Page::legacy_practice&&page!=ui::Page::legacy_suites)return false;
    } else return false;
    const auto& definitions=ui::pages();
    const auto found=std::find_if(definitions.begin(),definitions.end(),[&](const auto& item){return item.id==page;});
    return found!=definitions.end()&&(!found->developer_only||impl_->developer_mode.checked);
}
bool Application::accepts_input(const ui::Control& declaration) const {
    if(!accepts_surface(declaration.surface)||(!declaration.surface&&!declaration.persistent&&declaration.page!=page()))return false;
    const auto view=control(declaration);
    return view.enabled&&view.visible;
}
ControlPresentation Application::control(const ui::Control& declaration) const {
    static const ui::FieldState empty;
    if(impl_->recording()&&declaration.page!=ui::Page::virtual_recording&&
       declaration.slot!=ui::Slot::header&&declaration.field!=ui::Field::fast_mode&&
       declaration.field!=ui::Field::developer_mode&&declaration.field!=ui::Field::transceiver_radio)
        return {empty,{},false,false};
    if(impl_->predictions()&&!prediction_page(declaration.page)&&declaration.slot!=ui::Slot::header&&
       declaration.field!=ui::Field::fast_mode&&declaration.field!=ui::Field::developer_mode)
        return {empty,{},false,false};
    if((declaration.page==ui::Page::screensaver&&!impl_->screensaver())||
       (declaration.page==ui::Page::recovery&&(!impl_->recovering()||
        !recovery_visible(declaration,impl_->recovery_view,
          impl_->recovery.field(ui::Field::recovery_source).selected.starts_with("discover_"))))||
       (impl_->map_mode()&&declaration.slot!=ui::Slot::header&&declaration.page!=page()&&
       declaration.field!=ui::Field::fast_mode&&declaration.field!=ui::Field::developer_mode&&
       declaration.field!=ui::Field::simple_mode&&declaration.field!=ui::Field::automatic_file_saving&&
       declaration.field!=ui::Field::satellite_auto_clock))
        return {empty,{},false,false};
    const auto& state=declaration.field==ui::Field::count?empty:field(declaration.field);
    ControlPresentation view{state,declaration.label,state.enabled,state.visible};
    view.copy_on_activate=declaration.activate_record==ui::Command::copy_received_text;
    if(declaration.field==ui::Field::transceiver_radio&&!state.display_text.empty())
        view.contextual_help=state.display_text+"\n"+declaration.help;
    if(declaration.field==ui::Field::transceiver_time_acceleration&&!state.text.empty())
        view.contextual_help=state.text+"\n"+declaration.help;
    if(declaration.field==ui::Field::transceiver_receive_path&&impl_->fast_selected())
        view.label="Satellite RX";
    if(declaration.page==ui::Page::predictions_matrix&&declaration.field==ui::Field::satellite_feedback)
        view.label=impl_->matrix_controller.field(ui::Field::matrix_source).selected=="simulation"?
            "Matrix learning · reset applies to simulation only":"Matrix learning · reset applies to live observations";
    if(declaration.field==ui::Field::satellite_clock_status)view.label=state.text;
    if(declaration.field==ui::Field::automatic_file_saving||declaration.field==ui::Field::satellite_auto_clock)
        view.visible=view.enabled=impl_->screensaver();
    if(declaration.bitmap==ui::Bitmap::satellite_tuning_bar)
        view.visible=view.enabled=impl_->station.satellite();
    const bool station_cancel=declaration.scope==ui::ScreenScope::shared&&declaration.command==ui::Command::matrix_cancel;
    if(declaration.slot==ui::Slot::clear&&station_cancel!=impl_->station.observing_tx())
        view.visible=view.enabled=false;
    if(declaration.command==ui::Command::matrix_cancel&&impl_->tunnel_selected())view.visible=view.enabled=false;
    if(declaration.command==ui::Command::tunnel_clear_received)
        view.visible=view.enabled=impl_->tunnel_selected();
    if(impl_->station.satellite()&&(declaration.field==ui::Field::matrix_fhss||
       declaration.field==ui::Field::matrix_fhss_dwell))view.enabled=false;
    if(declaration.developer_only&&!impl_->developer_mode.checked)view.visible=view.enabled=false;
    if(impl_->simple_mode.checked&&matrix_ui::advanced_link_control(declaration.field))
        view.visible=view.enabled=false;
    if(declaration.page==ui::Page::legacy_map&&!impl_->legacy_controller.map_slot_visible(declaration.slot))
        view.visible=false;
    if(declaration.command==ui::Command::satellite_reset_calibration)
        view.visible=view.visible&&field(ui::Field::satellite_trim_target).visible;
    if(impl_->matrix_selected()&&impl_->matrix_controller.satellite_owns(declaration.field))view.enabled=false;
    if(declaration.page==ui::Page::matrix_satellite&&declaration.field==ui::Field::matrix_message_text&&
       field(ui::Field::satellite_queued_message).visible)view.visible=false;
    if(declaration.command==ui::Command::matrix_previous_text_page||declaration.command==ui::Command::matrix_next_text_page)
        view.visible=view.visible&&(impl_->matrix_controller.enabled(ui::Command::matrix_previous_text_page)||
                                    impl_->matrix_controller.enabled(ui::Command::matrix_next_text_page));
    if(impl_->developer_mode.checked&&
       (declaration.field==ui::Field::matrix_qr_brightness||declaration.bitmap==ui::Bitmap::matrix_qr))
        view.visible=false;
    // These controls sit in the tab bar, outside the Console page's widget
    // container, but their contents belong only to the Console.
    if((declaration.field==ui::Field::matrix_qr_brightness||declaration.field==ui::Field::matrix_link_preset)&&
       page()!=ui::Page::console)
        view.visible=false;
    if(!declaration.surface&&!declaration.persistent&&!page_visible(declaration.page))view.visible=false;
    if(declaration.surface) {
        view.visible=view.visible&&impl_->overlay&&impl_->overlay->generation==declaration.surface;
    }
    const bool interactive=accepts_surface(declaration.surface);
    view.enabled=view.enabled&&interactive;
    if(declaration.field==ui::Field::gpu) {
        if(impl_->auxiliary_active())view.enabled=false;
        if(impl_->matrix_selected()||impl_->legacy_selected())view.visible=false;
    }
    if(declaration.field==ui::Field::satellite_ft_intensive&&page()!=ui::Page::matrix_satellite&&
       page()!=ui::Page::predictions_matrix)view.visible=false;
    if(declaration.slot==ui::Slot::ft_intensive&&impl_->legacy_controller.sos_alert())view.visible=false;
    if(declaration.page==ui::Page::legacy_radio&&declaration.field==ui::Field::legacy_transcript)
        view.visible=view.visible&&!field(ui::Field::legacy_rf_detail).visible;
    if(declaration.kind==ui::Kind::label&&declaration.field!=ui::Field::count) {
        view.label=state.text;
        if(declaration.page==ui::Page::matrix_satellite&&declaration.field==ui::Field::matrix_operation_status&&
           view.label.starts_with("Enter message text or transmit bits"))
            view.label="Text or private file";
        // Fast airtime shares the header area with the latched Legacy alert.
        if(declaration.field==ui::Field::fast_airtime&&impl_->legacy_controller.sos_alert())
            view.visible=false;
        if(declaration.field==ui::Field::fast_status) {
            const auto& key_notice=field(ui::Field::fast_key_path).text;
            if(key_notice.starts_with("WARNING: OS-only entropy") && !view.label.starts_with("WARNING: OS-only entropy"))
                view.label="WARNING: OS-only entropy · "+view.label;
            else if(key_notice.starts_with("WARNING - Amateur") && view.label.find("Public amateur key")==std::string::npos)
                view.label="WARNING: Amateur key is public · "+view.label;
        }
    }
    if(declaration.kind==ui::Kind::text&&!state.display_text.empty()) {
        if(declaration.field==ui::Field::matrix_signal_detail)view.label=state.display_text;
        else if(declaration.field==ui::Field::matrix_message_bits||declaration.field==ui::Field::legacy_frequency_review)
            view.label+=" · "+state.display_text;
    }
    if(declaration.kind==ui::Kind::text&&
       (declaration.field==ui::Field::matrix_message_text||declaration.field==ui::Field::matrix_message_bits)) {
        const auto& mode=field(ui::Field::matrix_editor_mode).selected;
        const bool text=declaration.field==ui::Field::matrix_message_text;
        if(text&&mode=="file")view.label="File → "+impl_->matrix_controller.attachment_label();
        else if(text&&mode=="bits"&&declaration.page==ui::Page::matrix_satellite)
            view.label="Select text or attach a file to send here";
        else if((text&&mode=="text")||(!text&&mode=="bits"))view.label+=" →";
    }
    if(declaration.scope==ui::ScreenScope::matrix&&
       (declaration.bitmap==ui::Bitmap::matrix_scope||declaration.bitmap==ui::Bitmap::matrix_waterfall))
        view.label=impl_->matrix_controller.bitmap_title(declaration.bitmap);
    if(declaration.kind==ui::Kind::action) {
        const auto current=matrix_ui::owns(declaration.command)?
            impl_->matrix_controller.command_label(declaration.command):
            fast_ui::owns(declaration.command)?
                impl_->fast_controller.command_label(declaration.command,view.visible&&declaration.page==page()):
                command_label(declaration.command);
        if(!current.empty()&&!station_cancel)view.label=current;
        if(declaration.command==ui::Command::tunnel_listen)view.label=impl_->tunnel_controller.listen_label();
        const bool available=enabled(declaration.command);
        view.enabled=view.enabled&&available;
        if(declaration.command==ui::Command::acknowledge_key_failure||declaration.command==ui::Command::matrix_toggle_signal_text)
            view.visible=view.visible&&available;
        if(declaration.command==ui::Command::matrix_file_draft)
            view.visible=view.visible&&impl_->matrix_controller.has_attachment();
    }
    if(declaration.scope==ui::ScreenScope::regular) {
        view.visible=view.enabled=false;
    } else if(declaration.scope==ui::ScreenScope::fast) {
        view.visible=view.visible&&impl_->fast_selected();
        view.enabled=view.enabled&&!impl_->legacy_controller.active();
    } else if(declaration.scope==ui::ScreenScope::matrix) {
        view.visible=view.visible&&impl_->matrix_selected();
        view.enabled=view.enabled&&!impl_->fast_controller.active()&&!impl_->legacy_controller.active();
        if(declaration.field==ui::Field::matrix_key)view.enabled=view.enabled&&impl_->matrix_key_controls_available();
        if(declaration.field==ui::Field::matrix_observer_ratio&&enabled(ui::Command::acknowledge_key_failure))
            view.visible=false;
        if(declaration.command==ui::Command::acknowledge_key_failure)view.label=declaration.label;
    } else if(declaration.scope==ui::ScreenScope::legacy)view.visible=view.visible&&impl_->legacy_selected();
    if(view.visible&&!view.enabled&&declaration.kind==ui::Kind::action) {
        const auto command=declaration.command;
        auto& reason=view.contextual_help;
        if(!interactive)reason=closing()?"Data Pump is closing.":"Finish the open dialog first.";
        else if(impl_->radio_change)reason="Wait for the transceiver change to finish.";
        else if((declaration.scope==ui::ScreenScope::fast||declaration.scope==ui::ScreenScope::matrix)&&
                impl_->legacy_controller.active())reason="Stop the active Legacy operation first.";
        else if(declaration.scope==ui::ScreenScope::matrix&&impl_->fast_controller.active())
            reason="Stop the active Fast operation first.";
        else if(command==ui::Command::matrix_run_operation&&page()==ui::Page::matrix_satellite&&
                field(ui::Field::matrix_editor_mode).selected=="bits")
            reason="Select text or attach a file. Satellite Matrix cannot send raw bits.";
        else if(legacy_ui::owns(command))reason=impl_->legacy_controller.transmit_disabled_reason(command);
        else if(fast_ui::owns(command))reason=impl_->fast_controller.transmit_disabled_reason(command);
        else if(matrix_ui::owns(command))reason=impl_->matrix_controller.transmit_disabled_reason(command);
        else if(tunnel_ui::owns(command))reason=impl_->tunnel_controller.transmit_disabled_reason(command);
        if(!reason.empty()&&*declaration.help)reason.append("\n").append(declaration.help);
    }
    return view;
}
MenuPresentation Application::menu(std::span<const ui::Control* const> items) const {
    MenuPresentation view;
    for(std::size_t i=0;i<items.size();++i) {
        const auto item=control(*items[i]);
        if(!item.visible)continue;
        view.visible=true;view.enabled=view.enabled||item.enabled;
        view.options.push_back({std::to_string(i),item.label,item.enabled});
    }
    return view;
}
void Application::select_menu(std::span<const ui::Control* const> items,const std::string& id) {
    for(std::size_t i=0;i<items.size();++i)if(id==std::to_string(i)) {activate(*items[i]);return;}
}
const ui::FieldState& Application::field(ui::Field field) const {
    if(field>=ui::Field::virtual_recording_csv&&field<=ui::Field::virtual_recording_stop)
        return impl_->recorder.state(field);
    if(recovery_field(field)) {
        static const ui::FieldState inactive{.enabled=false,.visible=false};
        return impl_->recovering()?impl_->recovery.field(field):inactive;
    }
    if(field==ui::Field::satellite_auto_clock||field==ui::Field::satellite_clock_status) {
        auto& state=field==ui::Field::satellite_auto_clock?impl_->auto_clock:impl_->clock_status;
        state.visible=field==ui::Field::satellite_auto_clock?impl_->screensaver():
            !impl_->map_mode()&&(page()==ui::Page::matrix_satellite||page()==ui::Page::legacy_satellite);
        return state;
    }
    if(field==ui::Field::automatic_file_saving) {
        impl_->automatic_file_saving.visible=impl_->screensaver();
        impl_->automatic_file_saving.enabled=impl_->screensaver();
        return impl_->automatic_file_saving;
    }
    if(impl_->screensaver()&&viewer_field(field))return impl_->viewer_fields[std::size_t(field)];
    if(impl_->overlay&&impl_->tunnel_selected()&&
       (field==ui::Field::tunnel_map_projection||field==ui::Field::tunnel_map_rotation))
        return impl_->tunnel_controller.field(field);
    if(field==ui::Field::transceiver_device&&impl_->bug_until!=Clock::time_point{}&&
       virtual_radio::active()&&impl_->station.field(field).enabled)return impl_->bug_choice;
    if(Transceiver::owns(field))return impl_->station.field(field);
    if(field==ui::Field::prediction_sources)return impl_->prediction_sources;
    if(field==ui::Field::prediction_summary)return impl_->prediction_summary;
    if(field==ui::Field::prediction_save_status)return impl_->prediction_save_status;
    if(field==ui::Field::fast_mode) {
        auto& mode=impl_->monitor_confirmation==Clock::time_point{}?impl_->fast_mode:impl_->monitor_choice;
        if(auto i=std::ranges::find(mode.options,"predictions",&ui::Option::id);i!=mode.options.end())
            i->enabled=impl_->can_manage();
        return mode;
    }
    if(field==ui::Field::shellcode_mode)return impl_->shellcode_mode;
    if(field==ui::Field::matrix_header_status) {
        static const ui::FieldState distress{.text="Legacy SOS Distress Received",
            .text_tone=ui::TextTone::alert,.text_bold=true};
        if(impl_->legacy_controller.sos_alert())return distress;
        if(impl_->station.observing_tx())return impl_->matrix_controller.field(ui::Field::satellite_tx_plan);
        if(impl_->matrix_selected())return impl_->matrix_controller.field(field);
        return impl_->empty_header_status;
    }
    if(field==ui::Field::matrix_key)return impl_->controller.field(ui::Field::key);
    if(field==ui::Field::matrix_security) {
        auto& state=impl_->matrix_security;
        state.selected=impl_->controller.matrix_key_security();
        state.options[0].enabled=enabled(ui::Command::load_amateur);
        state.options[1].enabled=enabled(ui::Command::open_keyfile);
        state.enabled=state.options[0].enabled||state.options[1].enabled;
        return state;
    }
    if(field==ui::Field::matrix_key_status) {
        impl_->matrix_key_status.text=impl_->controller.matrix_key_status();
        return impl_->matrix_key_status;
    }
    if(field==ui::Field::matrix_observer_ratio) {
        auto& state=impl_->matrix_observer_ratio;
        state.text="Observer/RX —";
        const auto ratio=impl_->matrix_controller.observer_time_ratio();
        if(!ratio||!impl_->controller.matrix_key_ready())return state;
        char buffer[32];
        const auto number=std::to_chars(buffer,buffer+sizeof(buffer),*ratio,std::chars_format::general,
                                        matrix_ui::observer_ratio_digits);
        if(number.ec==std::errc{})state.text="Observer/RX ≈"+std::string(buffer,number.ptr)+"×";
        return state;
    }
    if(matrix_ui::owns(field))return impl_->matrix_controller.field(field);
    if(tunnel_ui::owns(field))return impl_->tunnel_controller.field(field);
    if(field==ui::Field::gpu) {
        static const ui::FieldState unavailable{.enabled=false};
        return unavailable;
    }
    if(legacy_ui::owns(field))return impl_->legacy_controller.field(field);
    if(fast_ui::owns(field))return impl_->fast_controller.field(field);
    if(field==ui::Field::simple_mode) {
        impl_->simple_mode.visible=impl_->simple_mode.enabled=impl_->screensaver();
        return impl_->simple_mode;
    }
    if(field==ui::Field::developer_mode)return impl_->developer_mode;
    static const ui::FieldState unbound{.enabled=false,.visible=false};
    return unbound;
}
bool Application::enabled(ui::Command command) const {
    if(impl_->recording())return !closing()&&command==ui::Command::virtual_recording_stop&&impl_->recorder.running();
    if(impl_->radio_change||(virtual_radio::active()&&command==ui::Command::satellite_save))return false;
    using C=ui::Command;
    if(impl_->predictions()) {
        if(closing()||impl_->draining())return false;
        if(page()==ui::Page::predictions_matrix)
            return command==C::satellite_reset_learning&&impl_->matrix_controller.enabled(command);
        if(page()!=ui::Page::predictions_files)return false;
        if(command==C::satellite_save&&impl_->tunnel_controller.running())return false;
        return (command==C::satellite_open||command==C::satellite_load||command==C::satellite_reload||
                command==C::satellite_save)&&impl_->matrix_controller.enabled(command);
    }
    if(command>=C::satellite_open&&command<=C::satellite_save)return false;
    if((command==ui::Command::recovery_save||command==ui::Command::recovery_discard)&&
       impl_->recovery_view!=ui::Command::recovery_show_predictions)
        return false;
    if(command==ui::Command::recovery_export_tle&&
       impl_->recovery_view!=ui::Command::recovery_show_tle)
        return false;
    if(recovery_tab(command))
        return impl_->recovering()&&impl_->developer_mode.checked&&!closing()&&impl_->recovery_view!=command;
    if(impl_->recovering()||recovery_command(command))
        return impl_->recovering()&&recovery_command(command)&&impl_->developer_mode.checked&&
               impl_->started_session&&!closing()&&!impl_->draining()&&impl_->recovery.enabled(command);
    if(impl_->screensaver())return false;
    if(command==ui::Command::matrix_clear_received&&impl_->matrix_selected()&&
       (impl_->legacy_controller.has_map_spots()||impl_->satellite_clock.can_clear()))return !closing();
    if(command==ui::Command::matrix_cancel&&impl_->station.observing_tx())
        return !closing()&&impl_->matrix_controller.enabled(command);
    if(command==ui::Command::dismiss_overlay)return !closing()&&bool(impl_->overlay);
    if(command==ui::Command::matrix_run_operation&&page()==ui::Page::matrix_satellite&&
       field(ui::Field::matrix_editor_mode).selected=="bits")return false;
    if(command==ui::Command::legacy_sat_full_map)
        return !closing()&&impl_->legacy_selected()&&page()==ui::Page::legacy_satellite&&!impl_->overlay;
    if((command==ui::Command::legacy_scan_start||command==ui::Command::legacy_ft_cal_scan||
           command==ui::Command::legacy_gnss_park||
           command==ui::Command::legacy_time_scan)&&
       (launch.simulation_only||launch.smoke))return false;
    if((command==ui::Command::legacy_use_cq||command==ui::Command::legacy_use_73)&&
       page()!=ui::Page::legacy_templates)return false;
    if(command==ui::Command::satellite_full_map)
        return !closing()&&impl_->matrix_selected()&&page()==ui::Page::matrix_satellite&&!impl_->overlay;
    if(command==ui::Command::fast_toggle_qr_expanded)return !closing()&&impl_->fast_selected()&&page()==ui::Page::console;
    if(command==ui::Command::toggle_qr_expanded&&impl_->matrix_selected())
        return !closing()&&page()==ui::Page::console&&!impl_->developer_mode.checked&&
            impl_->matrix_controller.qr_available();
    if((command==ui::Command::matrix_load_link_command||matrix_ui::satellite_developer_action(command))&&
       !impl_->developer_mode.checked)return false;
    if(impl_->matrix_selected()&&(command==ui::Command::open_keyfile||command==ui::Command::generate_keyfile||
       command==ui::Command::load_amateur||command==ui::Command::show_key_folder||
       command==ui::Command::acknowledge_key_failure))
        return !closing()&&impl_->matrix_key_controls_available()&&impl_->controller.enabled(command);
    if(command==ui::Command::legacy_gnss_park&&(closing()||impl_->overlay||page()!=ui::Page::legacy_map))return false;
    if(command==ui::Command::legacy_gnss_apply&&
       (closing()||impl_->overlay||page()!=ui::Page::legacy_map||!impl_->matrix_controller.can_use_gnss_site()))
        return false;
    if(command==ui::Command::tunnel_full_map)
        return !closing()&&impl_->tunnel_selected()&&page()==ui::Page::tunnel_satellite&&!impl_->overlay;
    if(tunnel_suite_command(command))
        return impl_->tunnel_selected()&&impl_->developer_mode.checked&&page()==ui::Page::tunnel_live&&
            impl_->started_session&&!closing()&&!impl_->draining()&&impl_->tunnel_controller.enabled(command);
    if(tunnel_ui::owns(command))return impl_->tunnel_selected()&&impl_->tunnel_controller.enabled(command);
    if(legacy_ui::owns(command))return impl_->legacy_selected()&&impl_->legacy_controller.enabled(command);
    if(fast_ui::owns(command))return impl_->fast_selected()&&!impl_->legacy_controller.active()&&impl_->fast_controller.enabled(command);
    if(matrix_ui::owns(command))return impl_->matrix_selected()&&impl_->matrix_controller.enabled(command);
    return false;
}
std::string Application::command_label(ui::Command command) const {
    if(recovery_tab(command))return {};
    if(recovery_command(command))return impl_->recovery.command_label(command);
    if(legacy_ui::owns(command))return impl_->legacy_controller.command_label(command);
    if(matrix_ui::owns(command))return impl_->matrix_controller.command_label(command);
    return fast_ui::owns(command)?impl_->fast_controller.command_label(command):impl_->controller.command_label(command);
}
void Application::complete_service(ui::ServiceResult result) {
    if(impl_->message_copy&&impl_->message_copy->request==result.id) {
        impl_->message_copy.reset();
        if(!result.cancelled&&!result.error.empty())report_error("Could not copy the received message.");
        return;
    }
    if(impl_->bug_id&&result.id==impl_->bug_id) {
        const bool same=virtual_radio::active()&&impl_->bug_origin.lock()==virtual_radio::endpoint();
        impl_->cancel_bug();
        if(same)impl_->bug_notice(result.cancelled||!result.error.empty()?"Copy failed":"Copied");
        return;
    }
    const auto found=impl_->service_routes.find(result.id);
    if(found==impl_->service_routes.end())return;
    const auto global=result.id;
    const auto route=found->second;impl_->service_routes.erase(found);result.id=route.original;
    const bool active_mode=route.source==ui::ScreenScope::fast?impl_->fast_selected():
        route.source==ui::ScreenScope::legacy?impl_->legacy_selected():
        route.source==ui::ScreenScope::shared?impl_->tunnel_selected():
        impl_->matrix_selected()||(route.source==ui::ScreenScope::matrix&&impl_->predictions()&&
                                  page()==ui::Page::predictions_files);
    if(route.generation!=impl_->mode_generation||!active_mode)result.cancelled=true;
    // Include the shared key and attachment pickers. Preserve the page of
    // the request even if the operator switches tabs before the reply.
    if(route.satellite_file&&!result.cancelled&&result.error.empty()) {
        bool local=false;
        try {
            local=satellite::local_path(std::filesystem::path(
                std::u8string(result.value.begin(),result.value.end())));
        } catch(const std::filesystem::filesystem_error&) {}
        if(!local) {
            result.value.clear();
            result.error="Select a local file on this computer";
        }
    }
    result.track_completion=result.track_completion&&impl_->service_completions_enabled&&
        route.kind==ui::ServiceKind::save_file&&!result.cancelled;
    if(result.track_completion)impl_->service_completion_routes[{route.source,route.original}]=global;
    if(route.source==ui::ScreenScope::fast)impl_->fast_controller.complete_service(std::move(result));
    else if(route.source==ui::ScreenScope::legacy)impl_->legacy_controller.complete_service(std::move(result));
    else if(route.source==ui::ScreenScope::shared)impl_->tunnel_controller.complete_service(std::move(result));
    else if(route.source==ui::ScreenScope::matrix) {
        impl_->matrix_controller.complete_service(std::move(result));
        if(impl_->predictions())impl_->refresh_manager();
    }
    else {impl_->controller.complete_service(std::move(result));impl_->sync_matrix_key();}
}
void Application::enable_service_completions(bool enabled) {
    impl_->service_completions_enabled=enabled;
    if(!enabled) {impl_->service_completion_routes.clear();take_service_completions();}
}
std::vector<ui::ServiceCompletion> Application::take_service_completions() {
    std::vector<ui::ServiceCompletion> result;
    const auto collect=[&](std::vector<ui::ServiceCompletion> incoming,ui::ScreenScope source) {
        for(auto& completion:incoming) {
            const auto found=impl_->service_completion_routes.find({source,completion.id});
            if(found==impl_->service_completion_routes.end())continue;
            completion.id=found->second;impl_->service_completion_routes.erase(found);
            if(impl_->service_completions_enabled)result.push_back(std::move(completion));
        }
    };
    collect(impl_->controller.take_service_completions(),ui::ScreenScope::regular);
    collect(impl_->fast_controller.take_service_completions(),ui::ScreenScope::fast);
    collect(impl_->matrix_controller.take_service_completions(),ui::ScreenScope::matrix);
    collect(impl_->legacy_controller.take_service_completions(),ui::ScreenScope::legacy);
    collect(impl_->tunnel_controller.take_service_completions(),ui::ScreenScope::shared);
    return result;
}
std::vector<ui::ServiceRequest> Application::take_services() {
    if(!impl_->service_completions_enabled)take_service_completions();
    std::vector<ui::ServiceRequest> result;
    if(auto& copy=impl_->message_copy) {
        // A receive reset, eviction or hidden simulation can remove a row
        // while a native service is queued. Never substitute its successor.
        const auto& list=field(copy->field);
        const auto row=std::ranges::find(list.records,copy->row,&ui::Record::id);
        if(row==list.records.end()||!row->enabled||!row->activatable)
            impl_->cancel_message_copy();
        else if(!copy->text.empty()) {
            const auto size=copy->text.size();
            result.push_back({copy->request,ui::ServiceKind::clipboard,"Copy received text",
                std::exchange(copy->text,{}),size,copy->valid});
        }
    }
    if(impl_->bug_copy) {
        if(virtual_radio::active()&&impl_->bug_origin.lock()==virtual_radio::endpoint()) {
            result.push_back(std::move(*impl_->bug_copy));
            impl_->bug_copy.reset();
        } else impl_->cancel_bug();
    }
    const auto collect=[&](std::vector<ui::ServiceRequest> incoming,ui::ScreenScope source) {
        for(auto& request:incoming) {
            const bool fast=source==ui::ScreenScope::fast,matrix_owned=source==ui::ScreenScope::matrix;
            const bool legacy=source==ui::ScreenScope::legacy,tunnel=source==ui::ScreenScope::shared;
            const bool importing=matrix_owned&&impl_->predictions()&&page()==ui::Page::predictions_files&&
                request.kind==ui::ServiceKind::open_file;
            if(!importing&&!(fast?impl_->fast_selected():legacy?impl_->legacy_selected():tunnel?impl_->tunnel_selected():impl_->matrix_selected())) {
                ui::ServiceResult cancelled{request.id,true,{},{}};
                if(fast)impl_->fast_controller.complete_service(std::move(cancelled));
                else if(legacy)impl_->legacy_controller.complete_service(std::move(cancelled));
                else if(tunnel)impl_->tunnel_controller.complete_service(std::move(cancelled));
                else if(matrix_owned)impl_->matrix_controller.complete_service(std::move(cancelled));
                else impl_->controller.complete_service(std::move(cancelled));
                continue;
            }
            const auto id=++impl_->next_service;
            auto valid=request.kind==ui::ServiceKind::clipboard?std::make_shared<bool>(true):nullptr;
            request.valid=valid;
            const bool satellite_file=(importing||impl_->page==ui::Page::matrix_satellite||impl_->tunnel_selected())&&
                (request.kind==ui::ServiceKind::open_file||request.kind==ui::ServiceKind::save_file);
            impl_->service_routes.emplace(id,Impl::ServiceRoute{request.id,impl_->mode_generation,source,
                std::move(valid),request.kind,satellite_file});
            request.id=id;result.push_back(std::move(request));
        }
    };
    collect(impl_->controller.take_services(),ui::ScreenScope::regular);collect(impl_->fast_controller.take_services(),ui::ScreenScope::fast);
    collect(impl_->matrix_controller.take_services(),ui::ScreenScope::matrix);
    collect(impl_->legacy_controller.take_services(),ui::ScreenScope::legacy);
    collect(impl_->tunnel_controller.take_services(),ui::ScreenScope::shared);
    return result;
}
void Application::report_error(std::string message) {
    if(impl_->legacy_selected())impl_->legacy_controller.report_error(std::move(message));
    else if(impl_->fast_selected())impl_->fast_controller.report_error(std::move(message));
    else if(impl_->matrix_selected())impl_->matrix_controller.report_error(std::move(message));
    else if(impl_->tunnel_selected())impl_->tunnel_controller.report_error(std::move(message));
}
std::uint64_t Application::revision() const { return impl_->controller.revision()+impl_->fast_controller.revision()+impl_->legacy_controller.revision()+impl_->matrix_controller.revision()+impl_->tunnel_controller.revision()+impl_->recovery.revision()+impl_->presentation_revision; }
std::uint64_t Application::poll_count() const { return impl_->poll_count; }
void Application::select_page(ui::Page page) {
    if(impl_->predictions()) {
        if(page_visible(page)&&impl_->page!=page) {
            impl_->page=page;
            impl_->refresh_manager();
            ++impl_->mode_generation;
            ++impl_->presentation_revision;
            impl_->next_presentation={};
        }
        return;
    }
    if(impl_->map_mode())return;
    if(page_visible(page)) {
        if(impl_->legacy_selected()&&Impl::legacy_live(impl_->page)&&page!=impl_->page)
            impl_->legacy_controller.end_history_drag();
        const bool leaving_tunnel_monitor_page=impl_->tunnel_selected()&&
            (impl_->page==ui::Page::tunnel_live||impl_->page==ui::Page::tunnel_satellite)&&
            page!=impl_->page;
        if(impl_->page!=page) {
            impl_->gesture={};
            impl_->share_positions();
            if(impl_->legacy_selected()&&impl_->page==ui::Page::legacy_map)impl_->revoke_clipboard();
            impl_->restore_subpage(page);
        }
        if(impl_->matrix_selected()&&page!=impl_->page) {
            impl_->matrix_controller.end_history_drag();
        }
        if(impl_->page!=page&&impl_->overlay&&impl_->overlay->policy.dismiss_on_page_change)dismiss_overlay();
        impl_->page=page;
        if(impl_->tunnel_selected()&&(!impl_->tunnel_controller.running()||impl_->tunnel_controller.passive())) {
            if(leaving_tunnel_monitor_page)
                impl_->tunnel_controller.toggle(ui::Field::tunnel_monitor_echo,false);
        }
        impl_->station.view(impl_->fast_mode.selected,page,
                            !impl_->tunnel_selected()&&impl_->started_session&&!launch.smoke);
    }
}
ui::Page Application::page() const { return impl_->page; }
bool Application::smoke_passed() const { return impl_->passed; }
bool Application::submit_gesture(const ui::Control& control,bool ctrl,bool shift) const {
    if(control.read_only)return false;
    if(control.field==ui::Field::transceiver_tuning)return control.kind==ui::Kind::text&&!ctrl&&!shift;
    if(control.submit==ui::Command::none||shift)return false;
    if(control.field==ui::Field::legacy_text&&control.submit==ui::Command::legacy_transmit)return ctrl;
    const bool wants_ctrl=(control.field==ui::Field::fast_text&&control.submit==ui::Command::fast_transmit)||
        (control.submit_mode!=ui::Field::count&&field(control.submit_mode).selected=="ctrl-enter");
    return ctrl==wants_ctrl;
}
bool Application::submit(const ui::Control& control,bool ctrl,bool shift) {
    if(!submit_gesture(control,ctrl,shift))return false;
    if(control.field==ui::Field::transceiver_tuning) {
        if(accepts_input(control)) {
            if(auto error=impl_->station.commit_offset();!error.empty())report_error(std::move(error));
            ++impl_->presentation_revision;
            impl_->next_presentation={};
        }
        return true;
    }
    if(control.field==ui::Field::legacy_text&&control.submit==ui::Command::legacy_transmit) {
        if(accepts_input(control)&&impl_->legacy_selected()) {
            impl_->legacy_controller.transmit();
            sync_legacy_overlay();
        }
        return true;
    }
    if(accepts_input(control)&&enabled(control.submit))activate(control.submit);
    return true; // Consume the declared submit gesture even when unavailable.
}
std::uint64_t Application::activate_record(const ui::Control& control,const std::string& id) {
    if(control.activate_record==ui::Command::none||control.field==ui::Field::count||!accepts_input(control))return 0;
    const auto& state=field(control.field);
    const auto found=std::find_if(state.records.begin(),state.records.end(),[&](const auto& record){return record.id==id;});
    if(!state.enabled||!state.visible||found==state.records.end()||!found->enabled||!found->activatable)return 0;
    if(control.activate_record==ui::Command::copy_received_text) {
        if(impl_->radio_change||control.kind!=ui::Kind::list)return 0;
        const auto row=found->id;
        if(state.selected!=row)select(control.field,row);
        return field(control.field).selected==row?impl_->copy_message(control.field,row):0;
    }
    select(control.field,id);
    if(field(control.field).selected==id&&enabled(control.activate_record))activate(control.activate_record);
    return 0;
}
BitmapPresentation Application::bitmap(const ui::Control& control,unsigned width,unsigned height,bool detached) const {
    if(control.page==ui::Page::recovery&&control.bitmap==ui::Bitmap::recovery_scan&&impl_->recovering()) {
        BitmapPresentation view;
        view.source=impl_->recovery.survey_plot();
        view.revision=impl_->recovery.revision();
        view.title=control.label;
        view.caption=impl_->recovery.survey_caption();
        return view;
    }
    if(control.page==ui::Page::recovery&&control.bitmap==ui::Bitmap::legacy_sat_map&&impl_->recovering()) {
        BitmapPresentation view;
        view.source=impl_->recovery.bitmap();
        view.revision=impl_->recovery.map_revision();
        view.pannable=field(ui::Field::recovery_projection).selected=="globe";
        view.title=control.label;
        view.caption=impl_->recovery.caption();
        return view;
    }
    if(control.page==ui::Page::screensaver&&control.bitmap==ui::Bitmap::legacy_sat_map&&impl_->screensaver()) {
        BitmapPresentation view;
        view.source=impl_->viewer.map_bitmap(true);
        view.revision=impl_->viewer.map_revision();
        view.pannable=ui::rotatable_map(field(ui::Field::legacy_sat_projection).selected);
        view.title=control.label;
        view.caption=impl_->viewer.map_caption();
        return view;
    }
    if(control.bitmap==ui::Bitmap::satellite_tuning_bar&&impl_->tunnel_selected()) {
        BitmapPresentation view;
        view.source=impl_->tunnel_controller.bitmap(control.bitmap);
        view.title="Tunnel · fixed relay channels";
        view.revision=impl_->tunnel_controller.bitmap_revision(control.bitmap);
        return view;
    }
    if(control.bitmap==ui::Bitmap::satellite_tuning_bar) {
        const auto& frame=impl_->scale();
        BitmapPresentation view;view.title=control.label;view.revision=impl_->scale_revision;
        const auto catalog=satellite::catalog();
        if(frame.index&&*frame.index<catalog.size()) {
            const auto& mode=catalog[*frame.index];
            view.source=satellite_scale(mode,frame.frequency,frame.windows);
            if(impl_->gesture.advisory(Clock::now())) {
                const auto& hover=*impl_->gesture.hover;
                view.caption=satellite_scale_hover(mode,hover.x,hover.width,hover.width<680,frame.windows,frame.frequency);
            }
        }
        return view;
    }
    const bool suite_activity=control.bitmap==ui::Bitmap::matrix_suite_cpu_activity ||
        control.bitmap==ui::Bitmap::matrix_suite_gpu_activity;
    if(suite_activity || control.bitmap==ui::Bitmap::matrix_cpu_activity || control.bitmap==ui::Bitmap::matrix_gpu_activity) {
        const auto history=impl_->resources.history();
        const auto& processing=impl_->matrix_controller.processing();
        const auto& counts=suite_activity?impl_->matrix_controller.recent_suite_work():
            impl_->matrix_controller.recent_processing_work();
        const bool cpu=control.bitmap==ui::Bitmap::matrix_cpu_activity || control.bitmap==ui::Bitmap::matrix_suite_cpu_activity;
        const auto active_gpu=cpu||suite_activity?std::nullopt:
            matrix_ui::processing_gpu(processing,history.get());
        const auto plot=plots::PlotSnapshot::resource_activity(cpu?ResourceMetric::cpu:ResourceMetric::gpu,
            history,active_gpu,counts[cpu?0:1],!suite_activity&&processing.rolling_projection&&!processing.simulation_work,suite_activity);
        BitmapPresentation view;view.source=plot;view.title=control.label;
        view.revision=(history?history->revision:0)+(suite_activity?impl_->matrix_controller.suite_activity_revision():
            impl_->matrix_controller.activity_revision());
        return view;
    }
    const auto metric=[&]() -> std::optional<ResourceMetric> {
        switch(control.bitmap) {
        case ui::Bitmap::cpu_utilization:return ResourceMetric::cpu;
        case ui::Bitmap::ram_usage:return ResourceMetric::ram;
        case ui::Bitmap::gpu_utilization:return ResourceMetric::gpu;
        case ui::Bitmap::vram_usage:return ResourceMetric::vram;
        default:return {};
        }
    }();
    if(metric) {
        const auto history=impl_->resources.history();
        const auto& matrix=impl_->matrix_controller.processing();
        const auto plot=plots::PlotSnapshot::resource_history(*metric,history,matrix.device_uuid,matrix.workers);
        BitmapPresentation view;
        view.source=plot;
        view.title=control.label;
#ifdef DATAPUMP_EXECUTION_FIBERS
        view.caption="Compute-host telemetry unavailable in browser-only execution";
#else
        view.caption=plot.caption(width);
#endif
        if(history)view.revision=history->revision;
        return view;
    }
    if(control.bitmap==ui::Bitmap::tunnel_cpu||control.bitmap==ui::Bitmap::tunnel_gpu) {
        const auto history=impl_->resources.history();
        const bool cpu=control.bitmap==ui::Bitmap::tunnel_cpu;
        const auto plot=plots::PlotSnapshot::resource_activity(cpu?ResourceMetric::cpu:ResourceMetric::gpu,
            history,std::nullopt,0,false,false);
        BitmapPresentation view;view.source=plot;view.title=control.label;
        view.revision=history?history->revision:0;
        return view;
    }
    if(control.bitmap==ui::Bitmap::tunnel_map||control.bitmap==ui::Bitmap::tunnel_waterfall) {
        BitmapPresentation view;
        view.source=impl_->tunnel_controller.bitmap(control.bitmap,control.surface!=0);
        view.revision=impl_->tunnel_controller.bitmap_revision(control.bitmap);
        view.title=control.label;
        view.caption=impl_->tunnel_controller.caption(control.bitmap);
        view.pannable=control.bitmap==ui::Bitmap::tunnel_map&&
            ui::rotatable_map(impl_->tunnel_controller.field(ui::Field::tunnel_map_projection).selected);
        return view;
    }
    if(control.scope==ui::ScreenScope::matrix) {
        BitmapPresentation view;
        view.source=impl_->matrix_controller.bitmap(control.bitmap,control.surface!=0);
        view.revision=impl_->matrix_controller.bitmap_revision(control.bitmap);
        view.title=impl_->matrix_controller.bitmap_title(control.bitmap);
        if(view.title.empty())view.title=control.label;
        view.caption=impl_->matrix_controller.bitmap_caption(control.bitmap,width);
        view.pannable=control.bitmap==ui::Bitmap::matrix_satellite_map&&
            ui::rotatable_map(impl_->matrix_controller.field(ui::Field::satellite_projection).selected);
        if(control.bitmap==ui::Bitmap::matrix_qr)
            view.caption_tone=impl_->matrix_controller.field(ui::Field::matrix_qr_brightness).selected=="normal"?
                ui::TextTone::inverse:ui::TextTone::muted;
        return view;
    }
    if(control.scope==ui::ScreenScope::legacy) {
        if(control.bitmap==ui::Bitmap::legacy_practice_waterfall) {
            BitmapPresentation view;view.source=impl_->legacy_controller.practice_bitmap(height);
            view.revision=impl_->legacy_controller.practice_revision();
            view.title=control.label;view.caption=impl_->legacy_controller.practice_caption();return view;
        }
        if(control.bitmap==ui::Bitmap::legacy_sat_map) {
            BitmapPresentation view;view.source=impl_->legacy_controller.satellite_map(control.surface!=0);
            view.pannable=ui::rotatable_map(field(ui::Field::legacy_sat_projection).selected);
            view.revision=impl_->legacy_controller.satellite_map_revision();
            view.title=control.label;view.caption=impl_->legacy_controller.satellite_map_caption();
            return view;
        }
        if(control.bitmap==ui::Bitmap::legacy_map) {
            BitmapPresentation view;view.source=impl_->legacy_controller.map_bitmap();
            view.revision=impl_->legacy_controller.map_revision();
            const bool ft=field(ui::Field::legacy_ft_satellites).checked;
            view.title=ft?"FT4 satellites and received QTH locations":control.label;
            if(!control.surface||ft)view.caption=impl_->legacy_controller.map_caption();
            return view;
        }
        BitmapPresentation view;view.source=impl_->legacy_controller.bitmap(height,detached);view.revision=impl_->legacy_controller.bitmap_revision();
        view.title=impl_->legacy_controller.bitmap_title();view.caption=impl_->legacy_controller.bitmap_caption();return view;
    }
    if(control.scope==ui::ScreenScope::fast) {
        BitmapPresentation view;
        view.source=impl_->fast_controller.bitmap(control.bitmap);
        view.revision=impl_->fast_controller.bitmap_revision(control.bitmap);
        view.title=impl_->fast_controller.bitmap_title(control.bitmap);
        if(view.title.empty())view.title=control.label;
        view.caption=impl_->fast_controller.bitmap_caption(control.bitmap,width);
        if(control.bitmap==ui::Bitmap::fast_qr)
            view.caption_tone=impl_->fast_controller.field(ui::Field::fast_qr_brightness).selected=="normal"?ui::TextTone::inverse:ui::TextTone::muted;
        return view;
    }
    return {};
}
std::shared_ptr<const ui::DocumentNode> Application::document(ui::Page,int) {
    // The supported modem pages consist of directly bound controls.
    return {};
}
void gui_self_check() {
    Application app({.simulation=true,.smoke=true});
    check_smoke_controls(app);
    const std::string text="Data Pump shared GUI self-check";
    BitmapImage bitmap(137,101);const auto plot=plots::PlotSnapshot::qr(encode_qr(text),plots::QrBrightness::normal);
    plot.paint(full_bitmap_request(137,101,false,true),[&](unsigned x,unsigned y,PixelBlock block){bitmap.blit(x,y,block);});
    std::cout<<"Data Pump shared GUI self-check passed; no display required.\n";
}
int gui_main(int argc,char** argv,const char* backend,const std::function<int(Launch)>& run,const char* program_name) {
    // The updater uses only stdin and private staging files. No display,
    // station, audio subsystem or permission broker is needed.
    const bool updating=argc>1&&std::string_view(argv[1])=="--orbit-update";
    if(!updating)local_access::start();
    struct LocalAccessCleanup {~LocalAccessCleanup(){local_access::shutdown();}} local_access_cleanup;
    try {offline::enforce();}
    catch(const std::exception& error) {std::cerr<<"Data Pump offline startup: "<<error.what()<<'\n';return 1;}
    if(updating)return satellite::orbit_update_main(argc-1,argv+1);
#if defined(_WIN32) || (defined(__linux__) && !defined(__EMSCRIPTEN__))
    if(const auto status=fast_ui::handle_clock_command(argc,argv))return *status;
#endif
    bool self_check_requested=false;
    try {
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
        if(argc>1&&std::string_view(argv[1])=="--check-ic7100") {
            if(argc>3||(argc==3&&local_access::detail::usb_index(argv[2])<0))
                throw Error("Usage: --check-ic7100 [/dev/ttyUSBn]");
            const auto usb=matrix_ui::ic7100_usb(argc==3?argv[2]:"");
            if(!usb)throw Error(usb.error);
            const auto companion=local_access::radio_companion(usb.port);
            const auto report=[&](const char* stage) {
                for(const auto& port:{usb.port,companion})if(!port.empty())
                    std::cout<<stage<<" "<<port<<" · "<<(::access(port.c_str(),R_OK|W_OK)==0?
                               "read/write":"no read/write access")<<std::endl;
            };
            std::cout<<usb.serial<<" · checking CI-V receive status on "<<usb.port<<'\n';
            report("Before");
            const auto error=satellite::Rig(usb.port).check_receive();
            report("After");
            if(!error.empty())throw Error(error);
            if(matrix_ui::ic7100_usb(usb.port)!=usb)throw Error("IC-7100 changed during connection check");
            std::cout<<"IC-7100 confirmed RX over CI-V. Port closed.\n";
            return 0;
        }
#endif
        Launch launch;bool audio_device_option=false;
        launch.separate_windows=std::string_view(program_name)!="datapump-tui";
        if((argc==2||(argc==3&&std::string_view(argv[2])=="--default-monitor"))&&
           std::string_view(argv[1])=="--virtual-guest") {
            virtual_radio::start_guest();
            struct ReleaseGuest {~ReleaseGuest(){virtual_radio::stop();}} cleanup;
            if(argc==3)launch.virtual_speaker="default";
            return run(launch);
        }
        const auto frontend_label=std::string_view(program_name)=="datapump-gui"?"GUI backend: ":"Frontend: ";
        std::vector<std::string> settings_arguments;
        for(int i=1;i<argc;++i) {
            const std::string arg=argv[i];
            if(arg=="--help") {
                std::cout<<"Data Pump console\n"<<frontend_label<<backend<<" (selected at build time)\nUsage: "<<program_name
                    <<" [--color|--monochrome] [--self-check] [--smoke-test]\n"
                    <<"Screensaver starts with the satellite map and passes. Choose a modem to start operating.\n"
                    <<"--simulation starts Matrix Modem in simulation mode.\n"
                    <<"Matrix Console: --modem matrix [--simulation]\n"
                    <<"  Default link: --tx-power 2mW --path-loss-db 130 --noise-dbm-hz -137 --extra-margin-db 10\n"
                    <<"  --oscillator crystal --rf-oscillator ic-7100 --spread-preset ft8-disturbed\n"
                    <<"  --waveform auto --shift 14000000 --carrier auto --oscillator-environment auto\n"
                    <<"  --helper-power WATTS --helper-ratio-limit 10|20|40|60|80|90 --helper-callsign TEXT\n"
                    <<"  --aux-only Off|+3dB|-3dB|-20dB|40W|4W|100mW|2mW selects auxiliary-only carrier power.\n"
                    <<"  --carrier auto|FREQUENCY selects the absolute carrier including RF shift.\n"
                    <<"  --fec-channel LABEL selects the shared Matrix FEC channel (1–5 lowercase ASCII letters or 1–5 digits, default 0).\n"
                    <<"  --fhss off|fake-fcc|fake-eu|fake-list selects the Matrix hopping profile.\n"
                    <<"  --fhss-dwell auto|0.4|1|2|4|10|20|40 sets dwell in seconds.\n"
                    <<"  --fhss-list 'FREQUENCY,FREQUENCY,...' supplies 2 to 512 Shift frequencies (16 KiB maximum).\n"
                    <<"  --fhss-lower OFFSET --fhss-upper OFFSET|Auto set offsets in Hz from RF Shift (K/M/G allowed).\n"
                    <<"  --clock-sync default|GPS_10ms-10ms_region-0ms_offset guides Matrix UTC arrival search.\n"
                    <<"  --audio-error default|DURATION sets the per-station audio lag allowance (default 70ms).\n"
                    <<"  --doppler VELOCITY gives a fixed external RF shift adjustment, e.g. \"100 knots\".\n"
                    <<"  --oscillator-environment auto|steady-room|indoor-hvac|rapid-thermal|verified-lock|offset-only (default auto).\n"
                    <<"  --baseband-oscillator-environment ID and --rf-oscillator-environment ID override the common preset for each reference.\n"
                    <<"  --carrier-slew-hz-per-second 0.005 supplies a measured override in Hz/s.\n"
                    <<"  --experimental-daily-carrier opts into conditional daily-motion planning.\n"
                    <<"Developer trace: --verbose [--verbose-file NEW-PATH]\n"
                    <<"  --virtual-speaker DEVICE  Set a virtual host's initial local monitor output.\n"
                    <<"Physical audio instrument: --audio-timing-test 5..300 [--audio-test-device DEVICE]\n"
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
                    <<"Radio: --check-ic7100 [/dev/ttyUSBn]  Check USB access and query RX without tuning.\n"
#endif
                    <<"Smoke controls: --smoke-hold SECONDS --smoke-view NAME --smoke-scroll 0..1\n";
                return 0;
            }
            if(arg=="--version") {std::cout<<"Data Pump "<<DATAPUMP_VERSION<<' '<<frontend_label<<backend<<'\n';return 0;}
            if(arg=="--self-check") {self_check_requested=true;continue;}
            if(arg=="--color")launch.color=true;
            else if(arg=="--monochrome")launch.color=false;
            else if(arg=="--simulation")launch.simulation=true;
            else if(arg=="--modem"||arg.starts_with("--modem=")) {
                const std::string_view value=arg=="--modem"?
                    (i+1<argc?std::string_view(argv[++i]):std::string_view{}):std::string_view(arg).substr(8);
                if(value!="matrix")throw Error("--modem currently accepts matrix");
                launch.matrix_link.emplace();
            }
            else if(arg=="--smoke-test")launch.smoke=true;
            else if(arg=="--verbose")launch.verbose=true;
            else if(arg=="--verbose-file"&&i+1<argc){launch.verbose=true;launch.verbose_file=std::filesystem::u8path(argv[++i]);}
            else if(arg=="--virtual-speaker"&&i+1<argc)launch.virtual_speaker=argv[++i];
            else if(arg=="--audio-test-device"&&i+1<argc){audio_device_option=true;launch.audio_test_device=argv[++i];}
            else if(arg=="--audio-timing-test"&&i+1<argc) {
                const std::string value=argv[++i];std::size_t used=0;launch.audio_test_seconds=std::stod(value,&used);
                if(used!=value.size()||!std::isfinite(launch.audio_test_seconds)||launch.audio_test_seconds<5||launch.audio_test_seconds>300)
                    throw Error("Audio timing test must be 5..300 seconds");
            }
            else if(arg=="--smoke-dir"&&i+1<argc)launch.smoke_directory=std::filesystem::u8path(argv[++i]);
            else if((arg=="--smoke-hold"||arg=="--smoke-timeout"||arg=="--smoke-scroll")&&i+1<argc) {
                const std::string value=argv[++i];std::size_t used=0;const double number=std::stod(value,&used);
                if(used!=value.size()||!std::isfinite(number)||number<0)throw Error("Invalid smoke argument");
                if(arg=="--smoke-hold"&&number<=60)launch.hold=number;
                else if(arg=="--smoke-timeout"&&number>=10&&number<=1200)launch.timeout=number;
                else if(arg=="--smoke-scroll"&&number<=1)launch.scroll=number;
                else throw Error("Smoke argument out of range");
            } else if(arg=="--smoke-view"&&i+1<argc) {
                const std::string name=argv[++i];
                const auto page=std::find_if(ui::pages().begin(),ui::pages().end(),[&](const auto& p){return name==p.name;});
                if(page==ui::pages().end())throw Error("Unknown smoke view");
                launch.page=page->id;
            } else {
                if(!arg.starts_with("--"))throw Error("Unknown or incomplete option: "+arg);
                settings_arguments.push_back(arg);
                if(arg!="--experimental-daily-carrier"&&arg.find('=')==std::string::npos&&i+1<argc)
                    settings_arguments.emplace_back(argv[++i]);
            }
        }
        if(launch.matrix_link) {
            if(launch.smoke)throw Error("--modem matrix cannot combine with --smoke-test");
            if(!settings_arguments.empty())launch.matrix_link=launch_command::parse_matrix_link_arguments(settings_arguments);
        } else if(!settings_arguments.empty())throw Error("Unknown GUI option or missing --modem matrix: "+settings_arguments.front());
        if(audio_device_option&&!launch.audio_test_seconds)throw Error("--audio-test-device requires --audio-timing-test");
        if(launch.audio_test_seconds) {
            if(launch.smoke||launch.simulation||self_check_requested||launch.matrix_link)
                throw Error("Audio timing test cannot combine with modem settings, Simulation, smoke or self-check");
            std::unique_ptr<audio::trace::Scope> trace;
            if(launch.verbose) {trace=std::make_unique<audio::trace::Scope>(launch.verbose_file);std::cerr<<"Verbose timing trace: "<<trace->path()<<'\n';}
            // Device/driver teardown is not guaranteed to honor a stop token.
            // A stuck diagnostic exits124 rather than hanging or reporting success.
            std::mutex mutex;std::condition_variable changed;bool finished=false;
            std::jthread watchdog([&]{std::unique_lock lock(mutex);
                if(!changed.wait_for(lock,std::chrono::duration<double>(launch.audio_test_seconds+30),[&]{return finished;}))std::_Exit(124);});
            const auto finish=[&]{{std::lock_guard lock(mutex);finished=true;}changed.notify_one();};
            try {const auto result=audio_diagnostic::run_audio_timing_test(launch.audio_test_seconds,launch.audio_test_device,std::cout);finish();return result;}
            catch(...){finish();throw;}
        }
        if(self_check_requested) {gui_self_check();return 0;}
        return run(launch);
    }catch(const std::exception& error){std::cerr<<"Data Pump "<<backend<<": "<<error.what()<<'\n';return 1;}
}
}
