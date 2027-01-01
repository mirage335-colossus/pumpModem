#include "controller.hpp"
#include "coverage.hpp"
#include "datapump/tunnel/sonate_projection.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "plots.hpp"
#include "../satellite_power.hpp"
#include "../satellite_locations.hpp"
#include "../matrix/satellite_map.hpp"
#include "datapump/satellite/terrain.hpp"
#include "datapump/satellite/geoid.hpp"
#include "session.hpp"
#include "pass_replay.hpp"
#include "../satellite_clock.hpp"
#include "../satellite_timeline.hpp"
#include "screen.hpp"
#include "../satellite_views.hpp"
#include "../matrix/pointing.hpp"
#include "../matrix/satellite_globe.hpp"
#include "../audio_controls.hpp"
#include "../text_policy.hpp"
#include "datapump/audio_entropy.hpp"
#include "datapump/tunnel/symbols.hpp"
#include "datapump/tunnel/tracking.hpp"
#include "datapump/execution.hpp"
#include "datapump/received_text.hpp"
#include "datapump/runtime.hpp"
#include "datapump/satellite/beacon_history.hpp"
#include "datapump/satellite/storage.hpp"
#include "datapump/satellite/station_time.hpp"
#include "datapump/satellite/observation_exchange.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cmath>
#include <deque>
#include <fstream>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <utility>

namespace datapump::gui::tunnel_ui {
using F=ui::Field;
using C=ui::Command;
namespace {
bool has_capture_result(std::string_view status) {
    return status.find("Pass recording saved")!=status.npos||
           status.find("Pass recording failed")!=status.npos||
           status.find("Recording incomplete")!=status.npos||
           status.find("Recording unavailable")!=status.npos;
}
std::span<const std::uint8_t> draft_bytes(std::string_view text) {
    return {reinterpret_cast<const std::uint8_t*>(text.data()),text.size()};
}
using Clock=execution::Clock;
double utc_now() {
    return virtual_radio::utc_now();
}
std::filesystem::path path(const std::string& utf8) {
    return std::filesystem::path(std::u8string(utf8.begin(),utf8.end()));
}
// Preserve the exact receiver site used by other satellite modems. A
// rounded six-decimal display value cannot reopen its checked models.
std::string coordinate_text(double value) {
    std::array<char,48> buffer{};
    const auto out=std::to_chars(buffer.data(),buffer.data()+buffer.size(),value);
    return {buffer.data(),out.ptr};
}
double coordinate(const std::string& text,double limit) {
    double value=0;
    const auto end=text.data()+text.size();
    const auto result=std::from_chars(text.data(),end,value);
    if(result.ec!=std::errc{}||result.ptr!=end||!std::isfinite(value)||std::abs(value)>limit)
        throw Error("Check the station latitude and longitude.");
    return value;
}
// A rejected local offer has no remote quote, even when Other is set.
std::string path_label(const Settings& s,const Schedule& plan) {
    if(!plan.rf)return {};
    const bool remote=plan.rf->fits()?s.destination.has_value():plan.receiver_excluded;
    std::ostringstream label;
    label<<(remote?"Self → Other":"Self return")<<" · ";
    if(s.antenna==Antenna::automatic)label<<"Auto vertical";
    else label<<s.downlink.antenna_gain_db<<" dBi "<<
        (s.vertical_antenna()?"vertical":s.antenna==Antenna::directional?"directional":"reference");
    label<<" · "<<broadcast_budget_label(plan);
    return label.str();
}
void scalar_reference(std::ostream& line,const Settings& s,const tunnel::Relay& relay,const Schedule& plan) {
    if(!plan.sonate_required||(!s.live&&!s.simulation_seconds))return;
    const auto link=tunnel::link_budget(budget(s,relay));
    line<<" · scalar reference "<<sonate_budget_label(link,plan.sonate_profile);
    if(link.planning_cn0_db_hz<tunnel::sonate::planning_threshold(plan.sonate_profile))
        line<<" · below profile reserve";
}
// The map can show passes that never enter the operating mask. Describe
// their geometry separately, without feeding a horizon-only pass to TX.
std::string pass_outlook(const tunnel::Mission& mission,const Settings& s,double now,
        std::size_t size,bool file,const Outgoing* resume,const std::optional<ApprovedPass>& offer,
        std::string& blocked) {
    std::vector<std::pair<double,std::string>> rows;
    std::optional<double> first_peak;
    for(const auto& relay:tunnel::relays()) {
        if(!s.schedules(relay.id)||(resume&&!resume->relay_id.empty()&&resume->relay_id!=relay.id))continue;
        const auto horizon=mission.forecast(relay.id,now,0,86400);
        const auto operating=mission.forecast(relay.id,now,5,86400);
        std::span<const satellite::Pass> horizon_pieces=horizon.passes;
        while(!horizon_pieces.empty()) {
            const auto pass=take_local_pass(horizon_pieces).extent;
            if(pass.end_utc<=now)continue;
            std::ostringstream line;
            line<<relay.name<<" · peak "<<satellite::station_time(s.site,pass.peak_utc)
                <<" · "<<std::fixed<<std::setprecision(1)<<pass.peak_elevation_deg<<"° · ";
            const auto detail=line.view().size();
            // Retain the earlier part of an active pass in the Auto floor.
            // The scheduler still checks each dated trajectory separately.
            const auto first=std::ranges::find_if(operating.passes,[&](const auto& p) {
                return p.end_utc>pass.start_utc&&p.start_utc<pass.end_utc;
            });
            const auto after=std::find_if(first,operating.passes.end(),[&](const auto& p) {
                return p.start_utc>=pass.end_utc;
            });
            const std::span<const satellite::Pass> windows{first,after};
            const auto window=std::ranges::find_if(windows,[&](const auto& p){return p.end_utc>now;});
            if(pass.peak_elevation_deg<5)line<<"below 5° minimum";
            else if(window==windows.end())line<<"outside usable window";
            else if(offer&&offer->relay_id==relay.id&&offer->plan.window.open>=pass.start_utc&&
                    offer->plan.window.open<pass.end_utc) {
                line<<"TX preview";
                if(offer->plan.rf)line<<" · "<<path_label(s,offer->plan);
            }
            else if(offer&&window->start_utc>offer->plan.window.open)line<<"later pass";
            else try {
                // Use the actual draft and optional receiver check to explain a skipped
                // earlier pass. Never treat the diagnostic as an approval.
                const auto plan=schedule(s,relay,windows,now+preparation_seconds(s,relay),
                                         size,file,resume,false,&mission);
                if(!plan.window.repetitions) {
                    if(plan.rf&&!plan.rf->fits())line<<path_label(s,plan)<<" · pass skipped";
                    else if(plan.receiver_excluded)
                        line<<"Other outside broadcast coverage or RX allowance · pass skipped";
                    else if(plan.practice_positions)
                        line<<"Virtual Auto · "<<*plan.practice_positions<<" usable positions estimated · "
                            <<plan.sonate_required+practice_repair_reserve<<" needed with repair reserve";
                    else if(!mission.displacement_km(relay.norad,window->start_utc,window->start_utc))
                        line<<"prediction unavailable";
                    else {
                        const auto limit=coverage(s,mission,relay,plan.divider,plan.sonate_required!=0,
                                                  window->peak_utc,window->peak_utc);
                        if(!limit.available)line<<"trajectory unavailable";
                        else if(limit.uplink_hz>tunnel::packet_capture_hz)
                            line<<"uplink uncertainty exceeds capture near peak (±"<<std::ceil(limit.uplink_hz)
                                <<" Hz vs ±"<<tunnel::packet_capture_hz<<" Hz) · refresh Satellite Predictions";
                        else if(limit.downlink_hz>limit.receiver_hz)
                            line<<"downlink uncertainty exceeds RX search near peak (±"<<std::ceil(limit.downlink_hz)
                                <<" Hz vs ±"<<limit.receiver_hz<<" Hz) · refresh Satellite Predictions";
                        else if(limit.fixed_if_hz>tunnel::sonate::if_half_band_hz)
                            line<<"Doppler plus uncertainty exceeds the fixed IF passband ("
                                <<std::ceil(limit.fixed_if_hz)<<" Hz)";
                        else line<<"too little guarded visibility";
                    }
                    scalar_reference(line,s,relay,plan);
                    if(plan.minimum_span_seconds>0.)
                        line<<" · Auto needs ≥"<<std::ceil(plan.minimum_span_seconds)<<" s (50% of local pass)";
                } else if(plan.partial)line<<"partial · "<<plan.exchanges()<<" fields";
                else if(!mission.displacement_km(relay.norad,plan.window.open,
                        std::min(plan.window.close,plan.window.open+plan.exchanges()*plan.train.exchange)))
                    line<<"prediction expires";
                else line<<"alternate pass";
            } catch(const Error& e) {line<<e.what();}
            // Report the nearest operating pass, even when an earlier
            // below-mask pass is the first row on the map. Diagnostics
            // never substitute for an approved TX window.
            if(!offer&&window!=windows.end()&&(!first_peak||pass.peak_utc<*first_peak)) {
                first_peak=pass.peak_utc;
                blocked="Next "+std::string(relay.name)+" pass · "+line.str().substr(detail);
            }
            rows.emplace_back(pass.peak_utc,line.str());
        }
    }
    std::ranges::sort(rows);
    std::string text;
    for(const auto& row:rows) {
        if(text.size()+row.second.size()+1>8192)break;
        if(!text.empty())text+='\n';
        text+=row.second;
    }
    return text.empty()?"No enabled pass above the horizon in the next 24 h.":text;
}
Bytes read_attachment(const std::string& text) {
    const auto file=path(text);
    std::error_code ec;
    if(!std::filesystem::is_regular_file(file,ec))throw Error("Select a regular file.");
    const auto size=std::filesystem::file_size(file,ec);
    if(ec||size==0||size>tunnel::max_message_bytes)throw Error("Choose a file of 1–65,536 bytes.");
    std::ifstream input(file,std::ios::binary);
    Bytes data(size);
    if(!input.read(reinterpret_cast<char*>(data.data()),size)||input.peek()!=std::char_traits<char>::eof())
        throw Error("Cannot read the selected attachment or it changed size.");
    return data;
}
bool suite(C c) {return c>=C::tunnel_suite_sonate2&&c<=C::tunnel_suite_all;}
void choices(ui::FieldState& f,std::string initial,std::vector<ui::Option> options) {
    f.selected=std::move(initial);f.options=std::move(options);
}
std::vector<ui::Option> numbers(std::initializer_list<unsigned> values,std::string suffix) {
    std::vector<ui::Option> choices;
    for(auto v:values)choices.push_back({std::to_string(v),std::to_string(v)+suffix});
    return choices;
}
}
struct Controller::Impl {
    using Message=tunnel::Message;
    matrix_ui::SatelliteHardware hardware;
    bool allow_radio=false,visible=false,managing=false,station=false,save_predictions=false;
    std::vector<ui::FieldState> fields=std::vector<ui::FieldState>(std::size_t(F::count));
    ui::FieldState& f(F id){return fields.at(std::size_t(id));}
    const ui::FieldState& f(F id) const {return fields.at(std::size_t(id));}
    std::uint64_t revision=0,next_id=0,draft_revision=0;
    Memory memory;
    std::shared_ptr<satellite::ObservationExchange> exchange,simulation_imports;
    unsigned radius_miles=5;
    Clock::time_point site_chosen{};
    StationDestination destination;
    bool callsign_edited=false;
    bool probing=false,worker_failed=false,check_release=false,manual=false,playback_succeeded=false;
    std::string input_device="default",input_channels="left";
    std::uint64_t shift_hz=0;
    double shift_ppm=.5;
    Clock::time_point retry{};
    std::string last_outcome;
    tunnel::Keys keys;
    std::vector<tunnel::KeyChoice> loaded;
    std::optional<tunnel::Mission> mission;
    // The live worker owns its operational mission. It passes move-only
    // snapshots through the bounded mailbox; the UI never reads worker state.
    std::optional<tunnel::Mission> operational_mission;
    std::shared_ptr<virtual_radio::Endpoint> operational_station;
    bool auto_sonate=false,scan_chosen=false;
    RelaySelection auto_relays=Settings{}.auto_relays;
    std::optional<ApprovedPass> tx_offer,noise_offer;
    std::string armed_relay,blocked_pass;
    void invalidate_offers() {tx_offer.reset();noise_offer.reset();blocked_pass.clear();}
    double altitude=0;
    Clock::time_point redraw{},reload{},map_redraw{};
    SatelliteTimeline timeline;
    std::string map_target;
    std::uint64_t map_revision=0,waterfall_revision=0,tuner_revision=0;
    std::uint64_t preview_epoch=0;
    int preview_noise_db=-60;
    BitmapSource sky,expanded_sky,scale;
    // Shared with immutable bitmap snapshots, which may outlive this controller.
    // Compact-map paints never replace the full-map camera's viewport.
    std::shared_ptr<std::atomic<std::uint64_t>> map_viewport=
        std::make_shared<std::atomic<std::uint64_t>>((std::uint64_t{600}<<32)|400);
    matrix_ui::MapView map_view;
    std::vector<matrix_ui::MapSatellite> map_pins;
    bool map_globe_oriented=false;
    struct MapDrag {
        unsigned x=0,y=0,width=0,height=0;
        matrix_ui::MapView start;
        double degrees_per_pixel=0;
    };
    std::optional<MapDrag> map_drag;
    C picking=C::none;
    Profile preview_radio;
    std::optional<Profile> active_radio;
    std::string map_label;
    Waterfall waterfall;
    bool waterfall_transmitting=false;
    struct Item {std::string id;Message message;};
    std::deque<Item> inbox;
    // A simulated peer never displaces a live message. Re-render the last
    // result on demand without replaying audio or generating another send.
    std::optional<Item> simulated;
    ui::Record simulated_row;
    std::string selected;
    Bytes attachment;
    std::vector<ui::ServiceRequest> services;
    std::vector<ui::ServiceCompletion> completions;
    struct Pending {C command;std::uint64_t id;std::string item;};
    std::optional<Pending> pending;
    // One worker owns the session and all the DSP state. Only snapshots
    // cross this bounded mailbox, never rig or signal-processing objects.
    struct KeyResult {std::vector<tunnel::KeyChoice> groups;std::string path,error,warning;std::uint64_t completion=0;bool generated=false;};
    struct PlotSamples {std::vector<float> pcm;bool intensive=false,transmit=false,gap=false;};
    bool new_segment=true;
    struct Updates {
        std::string status,report;
        std::optional<std::uint64_t> completed_draft;
        std::optional<Profile> radio;
        std::optional<KeyResult> key;
        std::optional<ui::ServiceCompletion> replay_completion;
        std::optional<tunnel::Mission> prediction;
        std::shared_ptr<virtual_radio::Endpoint> prediction_station;
        std::deque<Message> messages;
        std::deque<PlotSamples> samples;
        std::size_t sample_count=0;
    } updates;
    // Mailboxes are independent of message delivery and never hold any
    // strings from a broadcast decoder. A fix takes minutes to acquire.
    std::optional<TimeFix> time_fix;
    std::mutex mutex;
    void plot_samples(std::span<const float> input,bool intensive,bool transmit) {
        std::lock_guard lock(mutex);
        constexpr std::size_t limit=4*tunnel::sample_rate;
        if(input.size()>limit)input=input.last(limit);
        if(input.empty())return;
        if(!new_segment&&!updates.samples.empty()&&updates.samples.back().intensive==intensive&&
           updates.samples.back().transmit==transmit) {
            auto& last=updates.samples.back().pcm;
            last.insert(last.end(),input.begin(),input.end());
        } else updates.samples.push_back({std::vector<float>(input.begin(),input.end()),intensive,transmit,new_segment});
        new_segment=false;
        updates.sample_count+=input.size();
        while(updates.sample_count>limit&&!updates.samples.empty()) {
            auto& first=updates.samples.front().pcm;
            const auto remove=std::min(updates.sample_count-limit,first.size());
            first.erase(first.begin(),first.begin()+static_cast<std::ptrdiff_t>(remove));
            updates.sample_count-=remove;
            if(first.empty())updates.samples.pop_front();
            if(!updates.samples.empty())updates.samples.front().gap=true;
        }
    }
    void reset_clock_scan() {
        ++memory.clock.generation;
        memory.clock.receive_ms=0;
        std::lock_guard lock(mutex);
        time_fix.reset();
    }
    C operation=C::none;
    std::atomic_bool done=false;
    execution::Task worker;
    explicit Impl(matrix_ui::SatelliteHardware hw,bool allow):hardware(std::move(hw)),allow_radio(allow) {
        map_view.projection("flat");
        auto& map_projection=f(F::tunnel_map_projection);
        map_projection.options=ui::satellite_projections();map_projection.selected="flat";
        ui::satellite_rotation_choices(f(F::tunnel_map_rotation),"flat");
        if(allow_radio)hardware.use_local_defaults(); // discovery is sysfs-only; no rig/audio is claimed here
        auto& channel=f(F::tunnel_channel);
        choices(channel,"0",numbers({0,1,2,3,4,5,6,7,8,9,10},""));
        channel.text="0";channel.options[0].label="0 (default)";
        channel.options.push_back({"suggest","Suggest"});
        choices(f(F::tunnel_key),"public",{{"public","AMATEUR zeros"},{"key","Keyfile",false}});
        // All three views share one source. The session capability gates radio
        // operations independently of the operator's choice of source.
        choices(f(F::tunnel_source),"live",{{"live","Live audio",allow},{"simulation","Simulation"}});
        choices(f(F::tunnel_acquisition),"if",{{"if","IF 12 kHz"},{"usb","USB-D"},{"inv","IF inverted"},{"sonate-fm","SONATE-2 FM-D"}});
        initialize_place_areas(f(F::tunnel_area));
        f(F::tunnel_place).selected="custom";
        f(F::tunnel_peer).selected="nearby";
        initialize_site_radius(f(F::tunnel_radius));
        places(F::tunnel_area);
        f(F::tunnel_clock_status).text="Live listening only";
        choices(f(F::tunnel_target),"auto",{{"auto","Auto · Tunnel LEO"}});
        for(const auto& r:tunnel::relays())f(F::tunnel_target).options.push_back(
            {std::string(r.id),std::string(r.name)+(tunnel::available(r,5)?"":" · track only"),tunnel::available(r,5)});
        choices(f(F::tunnel_divider),"auto",{{"auto","Auto"}});
        for(auto divider:tunnel::rate_dividers)f(F::tunnel_divider).options.push_back(
            {std::to_string(divider),std::to_string(divider)+"×"});
        auto& duration=f(F::tunnel_sim_pass);
        choices(duration,"0",numbers({240,270,300,360,400,415,450,510,600}," s"));
        duration.options.insert(duration.options.begin(),{"0","Predicted pass"});
        duration.options.insert(duration.options.begin()+1,{
            {"clear","Clear horizon · 5°"},
            {"sonate-tumble","Tumble · 10° mask",false},
            {"sonate-clear","Tumble · 5° mask",false}});
        choices(f(F::tunnel_blocked_edges),"0",numbers({0,5,10,15,20,25},"%"));
        f(F::tunnel_power).options=ui::satellite_power_options();
        f(F::tunnel_power).selected=ui::satellite_auto_power_id;
        auto& loss=f(F::tunnel_downlink_loss);
        choices(loss,std::to_string(tunnel::DownlinkConfig::typical_loss_db),
                numbers({100,110,115,120,125,130,135,140,145,150,155,160,170,180,190,200}," dB"));
        for(auto& option:loss.options)if(option.id==loss.selected)option.label+=" (typical expectation)";
        auto gain=ui::satellite_gain_options();
        gain.insert(gain.begin(),{"auto","Auto"});
        choices(f(F::tunnel_gain),"auto",std::move(gain));
        choices(f(F::tunnel_margin),std::to_string(tunnel::DownlinkConfig::default_margin_db),
                numbers({0,3,6,10,13,15,20,23,30}," dB"));
        choices(f(F::tunnel_indoor),"0",numbers({0,10,13,20,23}," dB"));
        choices(f(F::tunnel_pass_use),"auto",numbers({0,10,25,50,75},"%"));
        f(F::tunnel_pass_use).options.front().label="Shortest";
        auto& use=f(F::tunnel_pass_use).options;
        use.insert(use.begin()+1,{{"double","2 sweeps"},{"triple","3 sweeps"}});
        use.insert(use.begin(),{{"auto","Auto · ≥50% of pass"},{"page","Page · one pass"}});
        choices(f(F::tunnel_sonate_profile),"auto",{
            {"auto","Auto · best supported rate"},
            {"sensitive","Sensitive · 8 bit"},
            {"balanced","Balanced · 16 bit"},
            {"extended","Extended quiet · 16 bit"},
            {"alternating","Alternating · 16 bit"},
            {"rapid","Rapid · 32 bit"}});
        choices(f(F::tunnel_reply_yield),"50",numbers({10,25,30,35,40,45,50,60,75,100},"%"));
        f(F::tunnel_multipass).checked=false;
        f(F::tunnel_record_pass).checked=false;
        choices(f(F::tunnel_spread),"hf",{{"hf","HF Best"},{"none","None"}});
        choices(f(F::tunnel_volume),"100",audio_controls::volume_options());
        f(F::tunnel_latitude).text="30.5052";f(F::tunnel_longitude).text="-97.8203";
        f(F::tunnel_suite_results).text="Simulations assume an accepted FM uplink. At 5× and slower, the receiver searches a modeled USB-D capture of the regenerated FM downlink.";
    }
    void places(F changed=F::count) {
        update_place_choices({f(F::tunnel_area),f(F::tunnel_country),f(F::tunnel_region),
            f(F::tunnel_place_filter),f(F::tunnel_matches),f(F::tunnel_place),f(F::tunnel_peer)},
            changed==F::tunnel_area,changed==F::tunnel_country,"Map / coordinates");
    }
    void station_site(satellite::Site site,unsigned miles,Clock::time_point chosen) {
        f(F::tunnel_latitude).text=coordinate_text(site.latitude_deg);
        f(F::tunnel_longitude).text=coordinate_text(site.longitude_deg);
        altitude=site.altitude_m;
        radius_miles=miles;
        f(F::tunnel_radius).selected=std::to_string(miles);
        site_chosen=chosen;
        auto& name=f(F::tunnel_place).selected;
        name="custom";
        for(const auto& city:satellite::satellite_places)
            if(std::abs(city.site.latitude_deg-site.latitude_deg)<1e-6&&
               std::abs(city.site.longitude_deg-site.longitude_deg)<1e-6) {name=city.name;break;}
        operational_mission.reset();redraw={};reload={};invalidate_offers();
        places();
    }
    bool busy() const {return operation!=C::none;}
    bool listening() const {return operation==C::tunnel_listen;}
    bool passive() const {return listening()&&!probing;}
    bool configurable() const {return !busy()||passive();}
    bool paused() const {return (!busy()||listening())&&memory.tx.pending();}
    bool live() const {return f(F::tunnel_source).selected=="live";}
    unsigned divider() const {
        const auto& selected=f(F::tunnel_divider).selected;
        return selected=="auto"?0:unsigned(std::stoul(selected));
    }
    double utc() const {return hardware.satellite_clock?hardware.satellite_clock():utc_now();}
    satellite::Site self_site() const {
        return {coordinate(f(F::tunnel_latitude).text,90),coordinate(f(F::tunnel_longitude).text,180),altitude};
    }
    std::optional<satellite::Site> other_site() const {
        const auto& lat=f(F::tunnel_rx_latitude).text;
        const auto& lon=f(F::tunnel_rx_longitude).text;
        if(lat.empty()&&lon.empty())return {};
        satellite::Site rx{coordinate(lat,90),coordinate(lon,180)};
        rx.altitude_m=satellite::terrain_height_m(rx.latitude_deg,rx.longitude_deg)+satellite::geoid_undulation_m(rx);
        return rx;
    }
    Settings receive_settings() const {
        Settings s;
        s.keys=keys;s.channel=f(F::tunnel_channel).text;
        const auto& sonate_profile=f(F::tunnel_sonate_profile).selected;
        s.sonate_auto=sonate_profile=="auto";
        s.sonate_profile=sonate_profile=="balanced"?tunnel::sonate::Profile::balanced:
            sonate_profile=="extended"?tunnel::sonate::Profile::extended:
            sonate_profile=="alternating"?tunnel::sonate::Profile::alternating:
            sonate_profile=="rapid"?tunnel::sonate::Profile::rapid:
            tunnel::sonate::Profile::sensitive;
        return s;
    }
    Settings settings(bool receiving=false) const {
        auto s=receive_settings();
        const auto value=[&](F id){return unsigned(std::stoul(f(id).selected));};
        s.radius_miles=radius_miles;
        if(!receiving||!manual)s.site=self_site();
        if(!receiving)s.destination=other_site();
        s.destination_radius_miles=destination.radius_miles;
        s.shift_ppm=shift_ppm;
        s.target=f(F::tunnel_target).selected;s.callsign=f(F::tunnel_callsign).text;
        s.auto_relays=auto_relays;
        s.usable_reply_percent=unsigned(std::stoul(f(F::tunnel_reply_yield).selected));
        const bool profile_applies=s.target=="sonate-2"||
            (s.target=="auto"&&s.auto_relays.contains("sonate-2"));
        s.multipass=profile_applies&&f(F::tunnel_pass_use).selected=="auto"&&
            f(F::tunnel_multipass).checked;
        s.divider=divider();
        s.live=live();s.manual=s.live&&manual;
        s.record_pass=profile_applies&&s.live&&f(F::tunnel_record_pass).checked;
        if(s.live&&!s.manual)s.virtual_station=virtual_radio::endpoint();
        if(s.virtual_station)s.practice_noise_db=s.virtual_station->noise_db();
        s.input_device=input_device;s.input_channels=input_channels;s.shift_hz=shift_hz;
        s.tx_power=ui::satellite_power_selection(f(F::tunnel_power).selected).value();
        if(!s.live||s.virtual_station)s.simulation_imports=simulation_imports;
        s.if_capacity=s.virtual_station||memory.if_capacity.load();
        const auto& policy=f(F::tunnel_pass_use).selected;
        if(policy=="auto")s.sweep_policy=SweepPolicy::automatic;
        else if(policy=="page")s.sweep_policy=SweepPolicy::page;
        else if(policy=="double")s.sweep_policy=SweepPolicy::twice;
        else if(policy=="triple")s.sweep_policy=SweepPolicy::three_times;
        else {s.sweep_policy=SweepPolicy::pass_budget;s.pass_percent=value(F::tunnel_pass_use);}
        const auto simulated_pass=f(F::tunnel_sim_pass).selected;
        s.simulation_sonate_tumble=!s.live&&simulated_pass.starts_with("sonate-");
        s.simulation_clear_horizon=!s.live&&(simulated_pass=="clear"||simulated_pass=="sonate-clear");
        s.simulation_seconds=s.live||s.simulation_sonate_tumble||s.simulation_clear_horizon?0:value(F::tunnel_sim_pass);
        s.blocked_percent=s.live?0:value(F::tunnel_blocked_edges);
        s.save_predictions=save_predictions;
        s.probes=f(F::tunnel_probes).checked;
        s.prior_quiet=f(F::tunnel_prior_quiet).checked;
        s.sonate_fm=f(F::tunnel_acquisition).selected=="sonate-fm";
        s.wide_if=f(F::tunnel_acquisition).selected=="if"||f(F::tunnel_acquisition).selected=="inv";
        s.if_inverted=f(F::tunnel_acquisition).selected=="inv";
        s.echo=s.live&&f(F::tunnel_monitor_echo).checked;
        s.volume=audio_controls::volume_gain(f(F::tunnel_volume).selected);
        auto& d=s.downlink;
        d.loss_db=value(F::tunnel_downlink_loss);
        const auto& gain=f(F::tunnel_gain).selected;
        if(gain=="auto")s.select_gain(std::nullopt);
        else s.select_gain(std::stoi(gain));
        d.margin_db=value(F::tunnel_margin);d.indoor_loss_db=value(F::tunnel_indoor);
        d.spread=s.live||f(F::tunnel_spread).selected=="hf"?tunnel::Spread::hf_best:tunnel::Spread::none;
        return s;
    }
    void status(std::string value) {f(F::tunnel_status).text=std::move(value);++revision;}
    std::string_view probe_requirement() const {
        if(!allow_radio)return "Live audio unavailable in this session. Probes disabled.";
        if(!live())return "Choose Live audio to configure active probes.";
        if(manual)return "Manual receives continuously. Select IC-7100 in Satellite Tunnel to use probes.";
        if(check_release)return "Check radio release and restart reception before enabling probes.";
        if(!station)return "Waiting for the previous radio operation to stop.";
        if(f(F::tunnel_target).selected=="auto")return "Choose a specific active relay to allow probes.";
        if(!valid_station_callsign(f(F::tunnel_callsign).text))return "Enter a valid station callsign for APRS probes.";
        if(f(F::tunnel_acquisition).selected=="sonate-fm")return "Choose USB-D or an IF scan for APRS probes. SONATE-2 FM-D is receive only.";
        if(divider()&&divider()<5)return "Choose Auto or 5× or slower for sideband monitoring.";
        return {};
    }
    void update_loss_control() {
        const auto& target=f(F::tunnel_target).selected;
        const auto& simulated=f(F::tunnel_sim_pass).selected;
        const bool geometry=!live()&&(target=="sonate-2"||(target=="auto"&&auto_sonate))&&
            (simulated=="0"||simulated=="clear"||simulated.starts_with("sonate-"));
        auto& loss=f(F::tunnel_downlink_loss);
        loss.enabled=configurable()&&!pending&&!paused()&&!geometry;
        loss.disabled_text=geometry?"Predicted SONATE-2 uses geometric loss on both RF legs":"";
    }
    void relay_rows() {
        auto& list=f(F::tunnel_relays);
        list.records.clear();
        for(const auto& r:tunnel::relays()) {
            if(!tunnel::available(r,5))continue;
            const bool on=auto_relays.contains(r.id);
            list.records.push_back({std::string(r.id),{
                {on?"ON":"OFF",5,0,36,25,12,on?ui::TextTone::positive:ui::TextTone::muted,true},
                {std::string(r.name),45,0,-4,25,12}}});
        }
    }
    void refresh() {
        for(const auto& c:screen())if(c.field!=F::count&&!c.read_only&&c.kind!=ui::Kind::list)
            f(c.field).enabled=configurable()&&!pending&&!paused();
        // Map navigation is presentation-only and stays available while a
        // scheduled transmission owns the station. Map picking still passes
        // through the ordinary enabled-action checks in map_click().
        f(F::tunnel_map).enabled=true;
        f(F::tunnel_history).enabled=true;
        f(F::tunnel_map_projection).enabled=true;
        f(F::tunnel_map_rotation).enabled=map_view.rotatable();
        const bool idle=configurable()&&!pending&&!paused();
        for(auto id:{F::tunnel_area,F::tunnel_place_filter,F::tunnel_place,F::tunnel_peer,
                     F::tunnel_latitude,F::tunnel_longitude,F::tunnel_rx_latitude,F::tunnel_rx_longitude})
            f(id).enabled=idle;
        f(F::tunnel_radius).enabled=idle;
        f(F::tunnel_country).enabled=idle&&f(F::tunnel_area).selected!="quick";
        f(F::tunnel_region).enabled=idle&&f(F::tunnel_region).options.size()>1;
        auto& probes=f(F::tunnel_probes);
        const auto requirement=probe_requirement();
        const bool may_probe=requirement.empty();
        if(!may_probe&&!probing)probes.checked=false;
        probes.enabled=may_probe&&(idle||(listening()&&probes.checked));
        auto& relays=f(F::tunnel_relays);
        if(relays.records.empty())relay_rows();
        relays.enabled=idle&&!probes.checked;
        f(F::tunnel_message).enabled=configurable()&&!pending&&attachment.empty()&&!probes.checked;
        if(paused()&&!busy())f(F::tunnel_power).enabled=true;
        auto& prior=f(F::tunnel_prior_quiet);
        prior.enabled=idle&&probes.checked;
        if(!probes.checked)prior.checked=false;
        f(F::tunnel_acquisition).enabled=allow_radio&&idle;
        const bool sonate_available=f(F::tunnel_target).selected=="sonate-2"||
            (f(F::tunnel_target).selected=="auto"&&auto_relays.contains("sonate-2"));
        for(auto id:{F::tunnel_sonate_profile,F::tunnel_reply_yield,F::tunnel_record_pass}) {
            f(id).visible=sonate_available;
            f(id).enabled=sonate_available&&idle;
        }
        const bool multipass_available=sonate_available&&f(F::tunnel_pass_use).selected=="auto";
        f(F::tunnel_multipass).visible=multipass_available;
        f(F::tunnel_multipass).enabled=multipass_available&&idle;
        const bool physical_auto_yield=sonate_available&&allow_radio&&live()&&!manual&&
            !virtual_radio::endpoint()&&f(F::tunnel_pass_use).selected=="auto";
        f(F::tunnel_reply_yield).enabled=physical_auto_yield&&idle;
        f(F::tunnel_reply_yield).disabled_text=physical_auto_yield?"":"Physical Auto only";
        f(F::tunnel_record_pass).enabled=sonate_available&&allow_radio&&live()&&idle;
        f(F::tunnel_record_pass).disabled_text=live()?"":"Live audio recording only";
        f(F::tunnel_monitor_echo).enabled=allow_radio&&live()&&!manual&&idle;
        f(F::tunnel_clock_status).visible=live()&&!manual;
        f(F::tunnel_outlook).visible=live()&&!manual&&allow_radio;
        if(managing) {
            if(!idle)status("Finish the pending Tunnel operation before changing probe settings.");
            else if(!may_probe)status(std::string(requirement));
            else if(!probes.checked)status("Passive reception. Verify relay authorization and TX power before enabling probes.");
            else status(std::string(prior.checked?"Three quiet passes confirmed for the next Listen.":
                "Three quiet monitored passes required.")+" Choose Start probes in Satellite Tunnel to transmit.");
        }
        for(auto id:{F::tunnel_sim_pass,F::tunnel_blocked_edges,F::tunnel_spread,F::tunnel_simulated_rx}) {
            f(id).visible=!live();
            f(id).enabled=!live()&&idle;
        }
        auto& volume=f(F::tunnel_volume);
        volume.enabled=idle&&live();
        volume.disabled_text=live()?"":"Simulation assumes nominal AFSK deviation";
        auto& sim_pass=f(F::tunnel_sim_pass);
        const bool sonate_selected=f(F::tunnel_target).selected=="sonate-2";
        for(auto& option:sim_pass.options)
            if(option.id.starts_with("sonate-"))option.enabled=!live()&&sonate_selected;
        if(!sonate_selected&&sim_pass.selected.starts_with("sonate-"))
            sim_pass.selected=sim_pass.selected=="sonate-clear"?"clear":"0";
        update_loss_control();
        if(!live()&&operation==C::tunnel_transmit)
            f(F::tunnel_simulated_rx).enabled=true;
        f(F::tunnel_monitor_echo).visible=live()&&!manual;
        f(F::tunnel_gain).enabled=idle;
        ++revision;
    }
    void preview(bool draw=true) {
        if(!mission||managing)return;
        if(draw){scale={};++tuner_revision;}
        auto& outlook=f(F::tunnel_outlook).text;
        if(armed_relay.empty())outlook.clear();
        preview_radio.mode.clear();preview_radio.dial.clear();
        invalidate_offers();
        std::string modes;
        try {
            const auto s=settings();
            preview_noise_db=s.practice_noise_db;
            if(operational_station!=s.virtual_station) {
                operational_mission.reset();
                operational_station=s.virtual_station;
                reload={};invalidate_offers();
            }
            if(s.site!=mission->station())mission->station(s.site);
            if(mission->radius_miles()!=s.radius_miles)mission->radius_miles(s.radius_miles);
            // A receive-only clock correction cannot move a transmit key.
            const auto now=utc();
            // The live worker publishes the model it actually uses. Avoid a
            // second reader/reloader while it is active.
            if(!busy()&&Clock::now()>=reload) {
                const bool force=reload==Clock::time_point{};
                reload=Clock::now()+std::chrono::seconds(3);
                auto* idle_model=mission.operator->();
                // A fresh GUI can use offline checked data without first
                // opening Monitor. Discovery reads identity only; the worker
                // remains the only owner allowed to claim the radio.
                if(s.live&&!s.manual&&allow_radio&&hardware.discover) {
                    const auto usb=hardware.discover({},{});
                    preview_radio.device=usb?usb.pcm:std::string{};
                    const auto tag=usb&&!usb.serial.empty()?satellite::beacon_receiver_tag(usb.serial):0;
                    // Re-entering Live should not require writing a checked
                    // model to disk or having to restart Monitor first.
                    auto& owner=memory.model(s);
                    if(!operational_mission&&tag&&owner.receiver()==tag&&
                       owner.station()==s.site&&owner.radius_miles()==s.radius_miles)
                        operational_mission=owner.snapshot();
                    // Never attach a live receiver or checked session fits
                    // to the independent simulation preview.
                    if(!operational_mission)operational_mission.emplace();
                    idle_model=&*operational_mission;
                    idle_model->exchange(s.virtual_station?memory.practice_imports:exchange);
                    idle_model->station(s.site);
                    idle_model->radius_miles(s.radius_miles);
                    idle_model->receiver(tag);
                }
                idle_model->reload(satellite::prediction_directory(),now,force);
            }
            const tunnel::Mission* view=mission.operator->();
            if(s.live&&operational_mission&&operational_mission->station()==s.site&&
               operational_mission->radius_miles()==s.radius_miles)
                view=&*operational_mission;
            const auto size=attachment.empty()?planning_bytes(s,draft_bytes(f(F::tunnel_message).text),false):attachment.size();
            const auto* resume=paused()?&memory.tx:nullptr;
            if(s.live&&!s.manual&&armed_relay.empty()&&allow_radio) {
                if(!resume&&s.target!="auto") {
                    try {noise_offer=offer_pass(*view,s,now,0,false,nullptr,true);}
                    catch(const Error&) {noise_offer.reset();}
                }
                try {tx_offer=offer_pass(*view,s,now,size,!attachment.empty(),resume);}
                catch(const Error& e) {outlook=blocked_pass=e.what();throw;}
                outlook=pass_outlook(*view,s,now,size,!attachment.empty(),resume,tx_offer,blocked_pass);
            }
            const bool no_auto_offer=s.live&&!s.manual&&allow_radio&&s.target=="auto"&&!tx_offer;
            const auto* target=!armed_relay.empty()?tunnel::relay(armed_relay):
                tx_offer?tunnel::relay(tx_offer->relay_id):
                no_auto_offer?nullptr:
                choose(*view,s,now,size,!attachment.empty(),operation==C::tunnel_transmit_noise);
            auto_sonate=target&&target->id=="sonate-2";
            map_target=target?target->id:"";
            update_loss_control();
            if(draw) {
                draw_map(*view,s,now);
            }
            map_label=s.destination&&(s.live||!s.simulation_seconds)?
                "Local pass · Other screens coverage":"Planning for local coverage";
            const auto fc=target?view->forecast(target->id,now,5,86400):tunnel::Forecast{};
            if(target) {
                if(draw){scale=tuner(*target,fc);++tuner_revision;}
                const bool ssb=!(target->id=="sonate-2"&&s.sonate_fm&&!s.divider)&&(!s.divider||tunnel::sideband_reception(s.divider));
                const bool wide=s.live&&ssb&&s.wide_if;
                const auto center=fc.tuning?fc.tuning->downlink_hz:target->downlink_hz;
                const auto dial=ssb&&!wide?tunnel::sideband_dial(center,center,0):std::round(center/100.)*100.;
                preview_radio.mode=wide?"IF 12 kHz":ssb?"USB-D":"FM-D";
                preview_radio.dial=std::to_string(std::llround(dial));
            }
            if(operation==C::tunnel_transmit||operation==C::tunnel_transmit_noise) {
                redraw=Clock::now()+std::chrono::seconds(5);++revision;return;
            }
            auto& label=f(F::tunnel_rate).text;
            if(s.manual) {
                label="Manual · continuous RX · ";
                label+=!s.divider&&s.sonate_fm&&(s.target=="auto"||s.target=="sonate-2")?"SONATE-2 scheduled FM audio":
                    (!s.divider||tunnel::sideband_reception(s.divider))?(s.wide_if?"12 kHz IF":"USB audio"):"FM audio";
                label+=" · operator tunes the radio";
            } else if(!target)label=no_auto_offer?"Auto · no eligible scheduled pass in 24 h":"No compatible Tunnel relay";
            else {
                const auto tx=tx_offer?tx_offer->plan:schedule(s,*target,fc.passes,now+preparation_seconds(s,*target),
                                       size,!attachment.empty(),resume,false,view);
                const auto& plan=tx.window;
                const auto seconds=tx.train.exchange*tx.exchanges();
                std::ostringstream line;
                if(tx.rf&&!tx.rf->fits())line<<path_label(s,tx)<<" · pass skipped · ";
                else if(tx.receiver_excluded)line<<"Other outside broadcast coverage or RX allowance · pass skipped · ";
                if(tx_offer)line<<"TX "<<target->name<<" · "
                    <<schedule_window_label(s.site,plan.open,tx_offer->end())<<" · ";
                if(tx.sonate_required) {
                    if(!tx_offer)line<<target->name<<" · ";
                    const auto count=plan.repetitions?tx.exchanges():0;
                    line<<(s.sonate_auto?"Auto → ":"")<<tunnel::sonate::profile_name(tx.sonate_profile)
                        <<" · "<<tx.sonate_required<<" correct positions needed";
                    const auto per_reply=tunnel::sonate::bytes_per_field(tx.sonate_profile);
                    const auto clean_needed=(tx.sonate_required+per_reply-1)/per_reply;
                    line<<" · ≥"<<clean_needed<<" clean, nonoverlapping replies";
                    if(s.sonate_auto&&resume)line<<" · pending profile retained";
                    const bool show_reply_yield=s.live&&!s.virtual_station&&
                        s.sweep_policy==SweepPolicy::automatic;
                    if(show_reply_yield) {
                        line<<" · "<<tx.expected_positions<<" expected distinct positions at "
                            <<s.usable_reply_percent<<"% usable replies";
                        if(tx.reply_risk)line<<" · low usable replies";
                        line<<" · 14 / 23 lost slots leave "
                            <<tx.expected_after_14<<" / "<<tx.expected_after_23<<" expected";
                    }
                    line<<" · "<<count<<" calendar slots · "<<tx.active_fields<<" active / "
                        <<count-tx.active_fields<<" quiet · "
                        <<tx.available_positions<<" distinct positions";
                    if(tx.practice_positions)
                        line<<" · Virtual Auto estimates "<<*tx.practice_positions<<" usable · "
                            <<practice_repair_reserve<<" reserved for repair";
                    if(!resume&&tx.available_positions>=tx.sonate_required)
                        line<<" · up to "<<tx.available_positions-tx.sonate_required<<" erasures";
                    if(resume)line<<" · "<<tx.fresh_positions<<" fresh positions";
                    if(tx.partial)line<<" · partial page";
                    if(paused())line<<" · press Transmit for fresh continuation approval";
                    else if(s.multipass)line<<" · later pass continuation enabled";
                    else if(!tx.partial)line<<" · one pass";
                    line<<" · ";
                }
                if(tx_offer)line<<prediction_label(fc,now,tx_offer)<<" · ";
                if(tx.rf&&tx.rf->fits())line<<path_label(s,tx)<<" · ";
                if(tx.sonate_required)line<<"scheduled analog · 96-character fields · "
                    <<(12.5*tunnel::sonate::bytes_per_field(tx.sonate_profile))
                    <<" bit/s during active fields";
                else {
                    if(!tx_offer)line<<target->name<<" · ";
                    line<<tx.divider<<"× · "<<1200/tx.divider<<" Hz · ";
                }
                if(!tx.sonate_required&&paused())line<<tx.train.stripes<<" remaining";
                else if(!tx.sonate_required&&tx.train.minimum_stripes)line<<"Page · "<<tx.exchanges()<<(plan.page_exchanges?" frames":" min frames");
                else if(!tx.sonate_required) {
                    const auto sweeps=plan.repetitions?plan.repetitions:std::max(1u,tx.train.sweeps);
                    line<<(tx.train.page?"Page":"Bulk")<<" · "<<sweeps<<(sweeps==1?" sweep":" sweeps");
                }
                line<<" · "<<std::fixed<<std::setprecision(1)<<seconds<<" s";
                if(tx.minimum_span_seconds>0.) {
                    line<<(plan.repetitions?" scheduled":" required by format")
                        <<" · Auto minimum "<<tx.minimum_span_seconds<<" s (50% of local pass)";
                    if(!plan.repetitions&&tx.sonate_required&&
                       tx.minimum_span_seconds>tunnel::sonate::max_pass_slots*tunnel::sonate::spacing)
                        line<<" · exceeds 96-slot calendar";
                }
                if(!tx.sonate_required&&tx.train.page&&size&&size<=tunnel::short_page_source_bytes)
                    line<<" · compact · extra parity"<<(size<=2?" (10-bit)":size<tunnel::tiny_page_source_bytes?" (26-bit)":
                        size==tunnel::tiny_page_source_bytes?" (34-bit)":" (50-bit)");
                if(!tx.sonate_required&&tunnel::coded_page(tx.divider,tx.train.page))line<<" · 12-bit code";
                if(!tx.sonate_required&&target->id=="sonate-2")
                    line<<" · standard field · relay may shorten long packets";
                if(tx.extra_repair)line<<(tx.sonate_required?" · extra repair for fades":" · Auto chose extra repair for fades");
                if(tx.limited_repair)line<<" · limited interruption reserve";
                scalar_reference(line,s,*target,tx);
                if(s.live) {
                    if(!plan.repetitions)line<<(tx.sonate_required?" · no scheduled field window in 24 h":" · no schedulable window in 24 h");
                    else if(!tx_offer)line<<" · "<<schedule_time_label(s.site,plan.open);
                    if(plan.repetitions&&plan.close-plan.open+.001<seconds)line<<" · partial";
                    const double planned_end=tx.end();
                    const auto limit=coverage(s,*view,*target,tx.divider,tx.sonate_required!=0,
                                              plan.open,planned_end);
                    if(!tx_offer)line<<" · "<<prediction_label(fc,now,tx_offer);
                    if(fc.historical_guard)line<<" · widened RX search";
                    if(plan.repetitions&&limit.phase_s>0.)
                        line<<(target->norad==25544?" · ISS maneuver may exceed ±":" · aging orbit · actual drift may exceed ±")
                            <<std::ceil(limit.phase_s)<<" s";
                    if(!plan.repetitions)line<<" · no complete window";
                    else if(!limit.fits())line<<" · outside visibility or Doppler allowance";
                    else line<<" · modeled TX ±"<<std::ceil(limit.uplink_hz)<<"/"<<tunnel::packet_capture_hz
                             <<" Hz · RX ±"<<std::ceil(limit.downlink_hz)<<"/"<<limit.receiver_hz<<" Hz";
                } else {
                    if(s.simulation_seconds)
                        line<<(plan.repetitions?" · fits ":" · exceeds ")<<s.simulation_seconds<<" s";
                    else {
                        const auto mask=s.simulation_clear_horizon?5:10;
                        if(!plan.repetitions)line<<" · no fit above "<<mask<<"° in 24 h";
                        else line<<" · "<<tx.predicted_overlap_seconds<<" s above "<<mask<<"° · "
                                 <<tx.edge_obstructed_seconds<<" s masked · "<<schedule_time_label(s.site,tx.predicted_pass_start_utc)
                                 <<" · peak "<<tx.predicted_peak_deg<<"°";
                    }
                    if(target->id=="sonate-2"&&!s.simulation_seconds)
                        line<<" · predicted only · conditional on activation · 500 mW conducted · "
                            <<(s.simulation_sonate_tumble?"5°/s tumble stress":"steady attitude")
                            <<" · geometric uplink/downlink";
                    else if(!tx.sonate_required&&tunnel::planning_margin_db(budget(s,*target),tx.divider)<0)
                        line<<" · below reserve";
                }
                label=line.str();
                if(tx.sonate_required&&!s.live)modes=s.sonate_fm?" · simulated FM receiver":" · simulated USB-D receiver";
                else if(tx.sonate_required&&s.live) {
                    modes=s.sonate_fm?" · Listen FM-D":
                          s.if_inverted?" · Listen IF inverted":
                          s.wide_if?" · Listen IF 12 kHz":" · Listen USB-D";
                    modes+=s.echo?
                        (s.if_inverted?" · TX FM-D · echo decode IF inverted · fixed RX":
                                       " · TX FM-D · echo decode IF 12 kHz · fixed RX"):
                        " · TX FM-D · echo decode off";
                }
                else if(!tunnel::sideband_reception(tx.divider))modes=" · RX/TX FM-D";
                else if(s.live&&s.wide_if)
                    modes=s.if_inverted?" · Listen IF inverted · TX FM-D":" · Listen IF 12 kHz · TX FM-D";
                else modes=" · RX USB-D · TX FM-D";
            }
        } catch(const std::exception& e) {
            tx_offer.reset();
            f(F::tunnel_rate).text=e.what();
            map_label=e.what();
        }
        auto& label=f(F::tunnel_rate).text;
        if(f(F::tunnel_probes).checked)
            label=probing?"Active probes · Stop probes to return to passive RX":
                "Passive RX · Start probes permits APRS transmission";
        label+="\n";
        const bool private_key=keys.encryption.has_private_confidentiality();
        if(!keys.signing)label+=private_key?"Private · unsigned · read only":
            "PUBLIC · NO PRIVACY OR SIGNATURE · anyone can send · read only";
        else {
            label+=private_key?"Private":"Public · no privacy";
            label+=keys.signing->can_sign()?" · SQIsign-I":" · verify only";
        }
        label+=modes;
        if(configurable()&&!managing) {
            const auto reason=transmit_requirement(false);
            if(!reason.empty())label="TX · "+std::string(reason)+"\n"+label;
        }
        redraw=draw?Clock::now()+std::chrono::seconds(busy()?5:3):Clock::time_point{};
        ++revision;
    }
    void draw_map(const tunnel::Mission& view,const Settings& s,double now) {
        timeline.update(now,now,Clock::now(),virtual_radio::active());
        const auto displayed=timeline.utc();
        sky=map(view,map_target,displayed,s.destination,false,destination.radius_miles);
        auto expanded=map(view,map_target,displayed,s.destination,true,destination.radius_miles,map_view,&map_pins);
        const auto sampling=expanded.sampling();
        const auto extent=expanded.minimum_extent();
        expanded_sky=BitmapSource([source=std::move(expanded),viewport=map_viewport]
                (const BitmapRequest& request,const BitmapSink& sink,bool color) {
            bool recorded=false;
            source.paint(request,[&](unsigned x,unsigned y,PixelBlock block) {
                if(!recorded&&request.width&&request.height&&request.width<=16384&&request.height<=16384&&
                   block.width&&block.height) {
                    viewport->store((std::uint64_t{request.width}<<32)|request.height,std::memory_order_relaxed);
                    recorded=true;
                }
                sink(x,y,block);
            },color);
        },sampling,extent);
        f(F::tunnel_history).scroll=timeline.scroll();
        map_redraw=Clock::now()+std::chrono::milliseconds(500);
        ++map_revision;
    }
    void repaint_map() {
        if(!mission||managing)return;
        try {
            const auto s=settings();
            const tunnel::Mission* view=mission.operator->();
            if(s.live&&operational_station==s.virtual_station&&operational_mission&&
               operational_mission->station()==s.site&&operational_mission->radius_miles()==s.radius_miles)
                view=&*operational_mission;
            const auto now=utc();
            draw_map(*view,s,now);
            if(const auto* relay=tunnel::relay(map_target)) {
                // Tuning remains on the actual radio clock while geometry
                // previews are free to visit another time.
                scale=tuner(*relay,view->forecast(map_target,now,5,86400));
                ++tuner_revision;
            }
            ++revision;
        } catch(const std::exception&) {
            map_redraw=Clock::now()+std::chrono::milliseconds(500);
        }
    }
    static bool copyable(const Message& message) {
        return message.save_allowed()&&!message.file&&!message.bytes.empty();
    }
    const Item* find_item(std::string_view id) const {
        if(simulated&&simulated->id==id&&show_simulated())return &*simulated;
        for(const auto& item:inbox)if(item.id==id)return &item;
        return nullptr;
    }
    const Item* current() const {return find_item(selected);}
    bool show_simulated() const {return !live()&&f(F::tunnel_simulated_rx).checked;}
    void display_simulated(bool discard=false) {
        if(!simulated)return;
        auto& list=f(simulated->message.file?F::tunnel_files:F::tunnel_received);
        std::erase_if(list.records,[&](const auto& row){return row.id==simulated->id;});
        if(!discard&&show_simulated())list.records.push_back(simulated_row);
        else if(selected==simulated->id) {selected.clear();list.selected.clear();}
        if(discard){simulated.reset();simulated_row={};}
        ++revision;
    }
    std::string simulation_caption() const {
        if(!simulated)return "Show simulated RX · waiting for a successful decode.";
        return "Simulated RX · "+simulated_row.cells.back().text;
    }
    void clear_replay() {
        auto& list=f(F::tunnel_received);
        std::erase_if(list.records,[](const auto& row){return row.id.starts_with("replay-");});
        if(selected.starts_with("replay-")){selected.clear();list.selected.clear();}
        ++revision;
    }
    void add_replay(const Message& message) {
        // A scheduled page is read-only. Keep only its filtered text in
        // the view. It cannot become a live, simulated, or exportable item.
        if(message.file)return;
        const auto head="REPLAY · unsigned · "+time_label(double(message.utc));
        f(F::tunnel_received).records.push_back({"replay-"+std::to_string(++next_id),{
            {head,4,0,-8,16,12,ui::TextTone::caution},
            {received_row_text(message.bytes),4,16,-8,18,13,ui::TextTone::data}},true,false});
        ++revision;
    }
    void add(Message message) {
        if(!live())display_simulated(true);
        if(live()&&inbox.size()==64) {
            auto& list=f(inbox.front().message.file?F::tunnel_files:F::tunnel_received);
            if(!list.records.empty())list.records.erase(list.records.begin());
            if(list.selected==inbox.front().id)list.selected.clear();
            inbox.pop_front();
        }
        auto& list=f(message.file?F::tunnel_files:F::tunnel_received);
        const auto id=std::to_string(++next_id);
        const auto head=(message.authenticated?"SQIsign-I · ":keys.encryption.has_private_confidentiality()?
            "Private · unsigned · ":"PUBLIC · UNSIGNED · ")+
            std::to_string(message.bytes.size())+" B · "+time_label(double(message.utc));
        const auto body=message.file?"Attachment":received_row_text(std::span(message.bytes).first(std::min<std::size_t>(message.bytes.size(),160)));
        ui::Record row{id,{{(live()?"":"SIM · ")+head,4,0,-8,16,12,message.authenticated?ui::TextTone::positive:ui::TextTone::caution},
                            {body,4,16,-8,18,13,ui::TextTone::data}},true,copyable(message)};
        if(!live()) {
            simulated.emplace(Item{id,std::move(message)});
            simulated_row=std::move(row);
            display_simulated();
            return;
        }
        list.records.push_back(std::move(row));
        inbox.push_back({id,std::move(message)});++revision;
    }
    std::string_view transmit_requirement(bool noise) const {
        if(live()&&!allow_radio)return "Live audio unavailable here. Choose Simulation.";
        if(live()&&manual)return "Manual is receive only. Select IC-7100 to schedule.";
        if(live()&&check_release)return "Check radio release and choose Retry RX.";
        if(memory.clock.applying)return "Waiting for the system clock adjustment.";
        if(!valid_station_callsign(f(F::tunnel_callsign).text))
            return "Enter your Packet callsign separately from the message.";
        if(!tunnel::valid_channel(f(F::tunnel_channel).text))
            return "Use 1–5 lowercase letters or 1–5 digits for Channel.";
        if(live()&&f(F::tunnel_probes).checked)return "Turn off Active probes to schedule a message.";
        if(f(F::tunnel_target).selected=="auto"&&auto_relays.empty())
            return "Enable a relay in Auto schedule or select a specific target.";
        if(noise) {
            if(live()&&f(F::tunnel_target).selected=="auto")return "Select a specific relay for a noise test.";
            if(live()&&!noise_offer)return "No valid test window in the next 24 h.";
            return {};
        }
        if(keys.signing&&!keys.signing->can_sign())return "Select a signing key or an unsigned group.";
        if(f(F::tunnel_pass_use).selected=="page"&&
           (keys.signing||!attachment.empty()||
            tunnel::text_layout(draft_bytes(f(F::tunnel_message).text)).bytes>tunnel::page_source_bytes))
            return "Page requires short unsigned text. Choose Auto for other messages.";
        if(!attachment.empty()&&!keys.signing)return "Select a signing key to send a file.";
        if(attachment.empty()&&f(F::tunnel_message).text.empty())return "Enter a message or attach a signed file.";
        if(live()&&!tx_offer) {
            if(!blocked_pass.empty())return blocked_pass;
            return "No eligible pass for this draft. Check the pass outlook and Satellite Predictions.";
        }
        return {};
    }
    std::optional<std::string_view> transmit_blocker(C c) const {
        // The receiver button becomes Start probes when the operator arms APRS.
        const bool listen=c==C::tunnel_listen;
        if(!listen&&c!=C::tunnel_transmit&&c!=C::tunnel_transmit_noise)return std::nullopt;
        if(!visible||managing)return "Return to Satellite Tunnel before transmitting.";
        if(listen&&probing)return "";
        if(pending)return "Finish the open dialog first.";
        if(!configurable()) {
            if(probing)return "Stop the active probes before transmitting.";
            if(suite(operation))return "Wait for the test suite to finish or stop it.";
            return "Finish or cancel the current Tunnel operation.";
        }
        if(listen) {
            if(!live()||!allow_radio)return "Live audio is required for this operation.";
            if(!station)return "Waiting for the previous radio operation to stop.";
            if(memory.clock.applying)return "Waiting for the system clock adjustment.";
            if(!tunnel::valid_channel(f(F::tunnel_channel).text))
                return "Use 1–5 lowercase letters or 1–5 digits for Channel.";
            return "";
        }
        const bool noise=c==C::tunnel_transmit_noise;
        if(noise&&paused())return "Resume or cancel the paused transmission before sending noise.";
        return transmit_requirement(noise);
    }
    bool enabled(C c) const {
        if(const auto reason=transmit_blocker(c))return reason->empty();
        if(!visible||managing||!owns(c))return false;
        if(c==C::tunnel_full_map)return true;
        if(map_view.sky&&(c==C::tunnel_pick_up||c==C::tunnel_pick_down))return false;
        if(c==C::tunnel_cancel)return !configurable()||paused();
        if(c==C::tunnel_suite_stop)return suite(operation);
        if(c==C::tunnel_clear_received)return simulated||!inbox.empty()||!f(F::tunnel_status).text.empty();
        if(pending||!configurable())return false;
        if(paused()&&c!=C::tunnel_save)return false;
        if(c==C::tunnel_replay_pass)return !live()&&tunnel::valid_channel(f(F::tunnel_channel).text);
        if(c==C::tunnel_clear_down)return !f(F::tunnel_rx_latitude).text.empty()||!f(F::tunnel_rx_longitude).text.empty();
        if(c==C::tunnel_save)return current()&&current()->message.save_allowed();
        if(c==C::tunnel_use_text)return !attachment.empty();
        return true;
    }
    void notify(std::string text) {std::lock_guard lock(mutex);updates.status=std::move(text);}
    // Every failure is a complete single-line record. Keep the newest
    // whole records even after a long unattended simulation fills the log.
    static void append_failures(std::string& log,std::string_view rows) {
        constexpr auto limit=ui::fast_suite_log_byte_limit;
        if(log.size()+rows.size()>limit) {
            const auto end=log.find('\n',log.size()+rows.size()-limit-1);
            log.erase(0,end==std::string::npos?log.size():end+1);
        }
        if(rows.size()<=limit)log.append(rows);
    }
    void report(std::string text) {
        std::lock_guard lock(mutex);
        if(updates.report.size()+text.size()<ui::fast_suite_log_byte_limit)updates.report+=text;
    }
    void launch(C command,std::function<void(std::stop_token)> fn) {
        if(busy())return;
        done=false;worker_failed=false;playback_succeeded=false;operation=command;
        refresh();
        try {
            worker=execution::Task([this,fn=std::move(fn)](std::stop_token token) {
                try {fn(token);}
                catch(const std::exception& e){worker_failed=true;notify(e.what());}
                done.store(true,std::memory_order_release);
            });
        }catch(...){operation=C::none;armed_relay.clear();probing=false;refresh();throw;}
    }
    void drain() {
        const bool finished=done.load(std::memory_order_acquire);
        if(finished&&worker.joinable())worker.join();
        Updates ready;
        {std::lock_guard lock(mutex);std::swap(ready,updates);}
        if(ready.completed_draft==draft_revision) {
            playback_succeeded=true;
            f(F::tunnel_message).text.clear();
            ++f(F::tunnel_message).text_history_revision;
            ++f(F::tunnel_message).text_cursor_end_revision;
            ++draft_revision;
            invalidate_offers();
            redraw={};
            ++revision;
        }
        if(!ready.status.empty()) {
            // Automatic RX may publish its first report before the user has
            // seen the send outcome or the stopped test's failure totals.
            if(passive()&&!last_outcome.empty())status(last_outcome+"\n"+ready.status);
            else status(std::move(ready.status));
        }
        if(ready.radio){active_radio=std::move(ready.radio);++revision;}
        if(ready.prediction) {
            try {
                if(ready.prediction_station==virtual_radio::endpoint()&&ready.prediction->station()==settings(true).site&&
                   ready.prediction->radius_miles()==radius_miles) {
                    operational_station=ready.prediction_station;
                    operational_mission=std::move(ready.prediction);
                    redraw={};
                } else {
                    operational_mission.reset();
                    invalidate_offers();
                    status("Station changed · waiting for a matching satellite prediction snapshot.");
                }
            } catch(...) {
                operational_mission.reset();
                invalidate_offers();
            }
        }
        if(ready.replay_completion)completions.push_back(std::move(*ready.replay_completion));
        for(auto& item:ready.messages) {
            if(operation==C::tunnel_replay_pass)add_replay(item);
            else add(std::move(item));
        }
        if(!ready.samples.empty()) {
            for(const auto& part:ready.samples) {
                if(part.gap||waterfall_transmitting!=part.transmit) {
                    waterfall.discontinuity();
                    waterfall_transmitting=part.transmit;
                }
                waterfall.append(part.pcm,part.intensive);
            }
            ++waterfall_revision;
            ++revision;
        }
        if(!ready.report.empty()) {
            auto& log=f(F::tunnel_suite_results).text;
            if(f(F::tunnel_test_to_fail).checked)append_failures(log,ready.report);
            else if(log.size()+ready.report.size()<=ui::fast_suite_log_byte_limit)log+=ready.report;
            ++revision;
        }
        if(ready.key) {
            auto& r=*ready.key;
            if(!r.groups.empty()) {
                memory.clear_listeners();
                loaded=std::move(r.groups);
                keys=loaded.front().keys;
                auto& entry=f(F::tunnel_key);
                entry.options.resize(1);
                if(keys.encryption.has_private_confidentiality()&&keys.signing)
                    loaded.push_back({"",{Crypto::amateur(),keys.signing}});
                // A private signing bundle also offers an explicit read-only
                // choice. Loading it never silently disables signatures.
                const auto groups=loaded.size();
                for(std::size_t i=0;i<groups;++i)if(loaded[i].keys.encryption.has_private_confidentiality()&&loaded[i].keys.signing)
                    loaded.push_back({loaded[i].name,{loaded[i].keys.encryption,{}}});
                for(const auto& group:loaded) {
                    const auto label=group.keys.encryption.has_private_confidentiality()?
                        (group.keys.signing?"Private · ":"Unsigned · ")+group.name:group.keys.signing&&group.keys.signing->can_sign()?
                        "AMATEUR signing":"Verify only";
                    entry.options.push_back({"key"+std::to_string(entry.options.size()),label});
                }
                entry.selected=entry.options[1].id;redraw={};
                f(F::tunnel_key_path).text=r.path;
                status(r.warning.empty()?"Keyfile loaded. Check the selected key before sending.":r.warning);
            } else status(r.error);
            if(r.completion)completions.push_back({r.completion,r.error,r.generated?
                ui::ServiceOutput::fast_key_pair:ui::ServiceOutput::standard});
        }
        if(finished) {
            // The DSP owner has joined. A PTT release failure must retain
            // its warning without retaining successfully played source.
            if(operation==C::tunnel_transmit&&playback_succeeded)memory.tx={};
            if(operation==C::tunnel_transmit&&!live()&&simulated)
                status(f(F::tunnel_status).text+(show_simulated()?"\n"+simulation_caption():" · Show simulated RX to view"));
            active_radio.reset();
            memory.probes.disarm();
            if(live()&&(suite(operation)||operation==C::tunnel_transmit||operation==C::tunnel_transmit_noise))
                last_outcome=f(F::tunnel_status).text;
            if(worker_failed&&live()&&!manual) {
                const auto& why=f(F::tunnel_status).text;
                if(why.find("release unconfirmed")!=std::string::npos||
                   why.find("restoration unconfirmed")!=std::string::npos)check_release=true;
            }
            if(!passive()||check_release)f(F::tunnel_probes).checked=false;
            retry=worker_failed&&listening()?Clock::now()+std::chrono::seconds(3):Clock::time_point{};
            if(!armed_relay.empty()||ready.key)invalidate_offers();
            armed_relay.clear();
            done=false;operation=C::none;probing=false;refresh();redraw={};
            if(memory.tx.pending()&&f(F::tunnel_status).text.find("resume")==std::string::npos)
                status(f(F::tunnel_status).text+" · Press Transmit to resume or Cancel to discard.");
        }
    }
    void interrupt_rx() {
        if(!passive())return;
        worker.request_stop();
        if(worker.joinable())worker.join();
        drain();
        retry={};
    }
    void start_replay(const ui::ServiceResult& file) {
        if(!enabled(C::tunnel_replay_pass))throw Error("Select Simulation and a valid Tunnel channel to replay.");
        auto s=receive_settings();
        clear_replay();
        status("Reading SONATE-2 pass recording…");
        launch(C::tunnel_replay_pass,[this,s=std::move(s),index=path(file.value),
                completion=file.track_completion?file.id:0](std::stop_token stop) {
            std::deque<Message> pages;
            Events events;
            events.status=[this](std::string value){notify(std::move(value));};
            // replay_pass already enforces the per-recording message limit.
            events.received=[&](Message page){pages.push_back(std::move(page));};
            std::string summary,error;
            try {summary=replay_pass(index,s,events,stop);}
            catch(const std::exception& e) {error="Pass replay failed · "+std::string(e.what());}
            if(stop.stop_requested())error="Pass replay cancelled.";
            std::lock_guard lock(mutex);
            updates.status=error.empty()?std::move(summary):error;
            if(error.empty())updates.messages=std::move(pages);
            if(completion)updates.replay_completion=ui::ServiceCompletion{completion,std::move(error)};
        });
    }
    void start(C c,bool automatic=false) {
        auto s=settings(c==C::tunnel_listen);
        if(!automatic)last_outcome.clear();
        // The receive loop can never promote a stored preference into a TX
        // approval. Only the explicit Start probes gesture consumes it.
        if(automatic) {
            if(c!=C::tunnel_listen)return;
            s.probes=s.prior_quiet=false;
        }
        picking=C::none;
        if(suite(c)) {
            std::shared_ptr<const tunnel::Mission> pass_predictions;
            if(mission)pass_predictions=std::make_shared<const tunnel::Mission>(mission->snapshot());
            const double pass_anchor_utc=utc();
            auto& log=f(F::tunnel_suite_results).text;
            log="Accepted uplink assumed · CPU · one measured stripe per trial ID\n"
                "5× and slower · modeled USB-D RF capture · 1–3× · post-FM audio\n";
            const bool repeat=f(F::tunnel_test_to_fail).checked;
            if(repeat)log.clear();
            const auto output_budget=ui::fast_suite_log_byte_limit-log.size();
            launch(c,[this,c,s,repeat,pass_predictions=std::move(pass_predictions),pass_anchor_utc,output_budget](std::stop_token stop) {
                std::size_t output_bytes=0,passed=0,failed=0,stopped=0,unavailable=0,skipped=0;
                bool output_truncated=false,cancelled=false;
                const auto append_log=[&](std::string text) {
                    constexpr std::string_view marker="[Further rows omitted at the 1 MiB log limit. See status for totals.]\n";
                    const auto reserve=marker.size();
                    if(repeat||output_truncated)return;
                    if(text.size()<=output_budget-output_bytes&&output_bytes+text.size()+reserve<=output_budget) {
                        output_bytes+=text.size();report(std::move(text));return;
                    }
                    if(output_budget-output_bytes>=reserve) {
                        report(std::string(marker));output_bytes+=reserve;
                    }
                    output_truncated=true;
                };
                std::vector<tunnel::SuiteOptions> profiles;
                for(const auto& r:tunnel::relays()) {
                    if(stop.stop_requested()) {cancelled=true;break;}
                    if(c==C::tunnel_suite_iss&&r.norad!=25544)continue;
                    if(c==C::tunnel_suite_sonate2&&r.norad!=59112)continue;
                    auto relay_settings=s;
                    if(relay_settings.simulation_seconds==0) {
                        if(!pass_predictions) {
                            ++skipped;
                            append_log("Skipped "+std::string(r.id)+" · no checked orbit prediction available for predicted-pass simulation.\n");
                            continue;
                        }
                        const auto mask=relay_settings.simulation_clear_horizon?5:10;
                        const auto geometry=pass_geometry(relay_settings,*pass_predictions,r,pass_anchor_utc,86400,mask);
                        // The suite uses a whole local pass as its fixture. A
                        // destination can veto it, never shorten the fixture.
                        std::span<const satellite::Pass> pieces=geometry;
                        const satellite::Pass* selected=nullptr;
                        while(!pieces.empty()) {
                            const auto local=take_local_pass(pieces);
                            // A one-trajectory fixture cannot bridge an expiry
                            // or substitute just one side of a split parent.
                            if(local.pieces.size()!=1)continue;
                            const auto& pass=local.pieces.front();
                            if(!simulated_receiver_covers(relay_settings,*pass_predictions,r,
                                                          pass.start_utc,pass.end_utc))continue;
                            selected=&pass;
                            break;
                        }
                        if(!selected) {
                            ++skipped;
                            append_log("Skipped "+std::string(r.id)+(geometry.empty()?
                                " · no local pass in the current forecast.\n":
                                " · no whole local pass meets the prediction and receiver checks.\n"));
                            continue;
                        }
                        const auto& pass=*selected;
                        const double duration=pass.end_utc-pass.start_utc;
                        const auto baseline=pass_geometry(relay_settings,*pass_predictions,r,
                            pass_anchor_utc,86400,5);
                        const double natural_loss=masked_seconds(pass,baseline);
                        relay_settings.simulation_seconds=static_cast<unsigned>(std::clamp(
                            std::lround(duration),1L,7200L));
                        append_log("Predicted geometry · "+std::string(r.id)+" · "+
                            std::to_string(relay_settings.simulation_seconds)+
                            " s at "+std::to_string(mask)+"° mask · "+std::to_string(natural_loss)+
                            " s lost versus 5° mask\n");
                    }
                    if(r.id=="sonate-2")
                        append_log("SONATE-2 standard divider grid assumes uplink success. To test scheduled 96-character fields and both RF paths, use Simulation, SONATE-2, Auto and a predicted pass.\n");
                    tunnel::SuiteOptions opt;
                    opt.relay_id=r.id;opt.channel=relay_settings.downlink;
                    opt.spreads={relay_settings.downlink.spread};opt.pass_seconds=relay_settings.simulation_seconds;
                    opt.blocked_percent=relay_settings.blocked_percent;
                    opt.ssb_slow=true;
                    opt.page=relay_settings.sweep_policy==SweepPolicy::page;
                    if(!repeat||std::ranges::any_of(tunnel::rate_dividers,[&](auto d){return tunnel::available(r,d);}))
                        profiles.push_back(std::move(opt));
                    else ++skipped;
                }
                std::uint64_t round=0;
                std::size_t log_bytes=0;
                const auto failure_summary=[&] {
                    return std::to_string(failed)+" failed"+(output_truncated?" · newest 1 MiB shown":"");
                };
                do {
                    for(auto& opt:profiles) {
                        if(stop.stop_requested()){cancelled=true;break;}
                        opt.round=round;
                        append_log("Pass assumptions · "+*opt.relay_id+" · "+std::to_string(opt.pass_seconds)+
                            " s · "+std::to_string(opt.blocked_percent)+"% blocked at each end\n");
                        const auto progress=[&](const auto& trial,auto n,auto total) {
                            if(repeat) {
                                if(trial.outcome==tunnel::TrialOutcome::not_received) {
                                    ++failed;
                                    auto line="Round "+std::to_string(round+1)+" · "+tunnel::format_trial(trial)+"\n";
                                    if(log_bytes+line.size()>ui::fast_suite_log_byte_limit)output_truncated=true;
                                    else log_bytes+=line.size();
                                    std::lock_guard lock(mutex);
                                    append_failures(updates.report,line);
                                }
                                notify("Round "+std::to_string(round+1)+" · "+trial.relay_id+" · "+
                                       std::to_string(n)+"/"+std::to_string(total)+" · "+failure_summary());
                                return;
                            }
                            append_log(tunnel::format_trial(trial)+"\n");
                            notify(trial.relay_id+" · "+std::to_string(n)+"/"+std::to_string(total)+" trials");
                        };
                        tunnel::SuiteReport results;
                        try {results=tunnel::run_suite(opt,stop,progress);}
                        catch(const std::exception&) {
                            // Native DSP can throw when cancellation interrupts
                            // an FFT. Preserve the suite's accumulated failure
                            // count and finish through its stopped summary.
                            if(!stop.stop_requested())throw;
                            cancelled=true;
                            break;
                        }
                        if(results.cancelled){cancelled=true;}
                        if(repeat) {
                            if(cancelled)break;
                            continue;
                        }
                        for(const auto& trial:results.trials) {
                            passed+=trial.outcome==tunnel::TrialOutcome::received;
                            failed+=trial.outcome==tunnel::TrialOutcome::not_received;
                            stopped+=trial.outcome==tunnel::TrialOutcome::cancelled;
                        }
                        unavailable+=std::ranges::count(results.cases,tunnel::TrialOutcome::unavailable,&tunnel::SuiteCase::outcome);
                        append_log(tunnel::summarize_suite(results)+"\n");
                        for(const auto& row:results.cases)append_log(tunnel::format_case(row)+"\n");
                        if(cancelled)break;
                    }
                    if(cancelled||stop.stop_requested())break;
                    if(repeat&&profiles.empty()) {
                        notify("No eligible simulated passes or supported dividers · Stop tests to reconfigure.");
                        execution::Mutex idle;
                        execution::StopCondition wait;
                        std::unique_lock lock(idle);
                        wait.wait_for(lock,stop,std::chrono::seconds(1),[]{return false;});
                    } else ++round;
                    execution::checkpoint();
                } while(repeat&&!stop.stop_requested());
                if(repeat) {
                    notify("Tests stopped · "+std::to_string(round)+" rounds complete · "+failure_summary()+
                        (skipped?" · "+std::to_string(skipped)+" relays skipped":""));
                    return;
                }
                cancelled=cancelled||stop.stop_requested();
                const auto total=passed+failed+stopped;
                const bool incomplete=skipped>0||total==0;
                const auto ending=cancelled?"Tests stopped":incomplete?"Tests incomplete":"Tests complete";
                const auto detail=std::string(ending)+" · "+std::to_string(total)+" trials, "+
                    std::to_string(passed)+" received, "+std::to_string(failed)+" failed, "+
                    std::to_string(stopped)+" stopped · "+std::to_string(unavailable)+
                    " unavailable pass-use rows · "+std::to_string(skipped)+" relays skipped"+
                    (output_truncated?" · log reached 1 MiB · totals include omitted rows":"");
                append_log(detail+"\n");
                notify(detail);
            });
            return;
        }
        // The explicit local command is single-use consent. Only a Listen
        // started with Active probes checked can authorize probe playback.
        s.approved=s.live&&(c==C::tunnel_transmit||c==C::tunnel_transmit_noise||
                            (c==C::tunnel_listen&&s.probes));
        Job job{s,c==C::tunnel_listen?Action::monitor:c==C::tunnel_transmit?Action::send:Action::noise,{},false};
        if(job.action==Action::send) {
            if(!attachment.empty()){job.data=attachment;job.file=true;}
            else {
                const auto& text=f(F::tunnel_message).text;
                job.data.assign(text.begin(),text.end());
            }
        }
        if(s.live&&job.action!=Action::monitor) {
            job.pass=job.action==Action::noise?noise_offer:tx_offer;
            if(!job.pass||(job.pass->plan.practice_positions&&s.practice_noise_db!=preview_noise_db))
                throw Error("Review the updated pass before scheduling.");
            job.settings.target=job.pass->relay_id;
            armed_relay=job.pass->relay_id;
            memory.station_available=station;
            invalidate_offers();
        }
        if(!s.live)display_simulated(true);
        if(armed_relay.empty())preview();
        if(!automatic)status(s.live?"Checking station and predictions…":"Preparing regenerated downlink…");
        probing=c==C::tunnel_listen&&s.probes;
        const auto submitted_draft=draft_revision;
        const bool text_send=job.action==Action::send&&!job.file;
        launch(c,[this,job=std::move(job),submitted_draft,text_send](std::stop_token stop) mutable {
            Events events;
            if(text_send)events.playback_complete=[this,submitted_draft] {
                std::lock_guard lock(mutex);
                updates.completed_draft=submitted_draft;
            };
            events.tuning=[this](std::string_view mode,double hz,std::string_view pcm) {
                std::lock_guard lock(mutex);
                updates.radio=Profile{std::string(mode),std::to_string(std::llround(hz)),std::string(pcm)};
            };
            events.status=[this](std::string line){notify(std::move(line));};
            events.time_fix=[this](TimeFix fix,unsigned generation) {
                std::lock_guard lock(mutex);
                if(generation==memory.clock.generation)time_fix=fix;
            };
            events.prediction=[this,source=job.settings.virtual_station](tunnel::Mission snapshot) {
                std::lock_guard lock(mutex);
                updates.prediction_station=source;
                updates.prediction=std::move(snapshot);
            };
            events.samples=[this](std::span<const float> pcm,bool intensive) {
                plot_samples(pcm,intensive,false);
            };
            events.transmit_samples=[this](std::span<const float> pcm,bool intensive) {
                plot_samples(pcm,intensive,true);
            };
            events.plot_gap=[this] {
                std::lock_guard lock(mutex);
                new_segment=true;
            };
            events.plot_gap();
            events.received=[this](Message message) {
                std::lock_guard lock(mutex);
                if(memory.clear_rx.load())return;
                if(updates.messages.size()==16)updates.messages.pop_front();
                updates.messages.push_back(std::move(message));
            };
            run(std::move(job),memory,hardware,events,stop);
        });
        if(c==C::tunnel_listen&&s.prior_quiet) {
            // The worker owns its immutable copy. Consume the UI attestation
            // after starting this one monitoring run so a later run requires
            // a fresh operator confirmation.
            f(F::tunnel_prior_quiet).checked=false;
            refresh();
        }
    }
};

Controller::Controller(matrix_ui::SatelliteHardware hw,bool allow)
    :impl_(std::make_unique<Impl>(std::move(hw),allow)){}
Controller::~Controller(){stop();}
void Controller::exchange(std::shared_ptr<satellite::ObservationExchange> models) {
    impl_->exchange=models;
    impl_->memory.mission.exchange(std::move(models));
}
void Controller::show(bool visible,std::optional<satellite::Site> site,std::string call,bool save,
                      unsigned miles,Clock::time_point chosen,bool managing) {
    auto& p=*impl_;
    if(!visible) {
        p.map_drag.reset();p.map_view.finish_rotation();
        stop();p.last_outcome.clear();p.picking=C::none;p.memory.tx={};p.memory.clear_listeners();p.reload={};p.visible=false;p.station=false;p.pending.reset();p.services.clear();
        p.operational_mission.reset();p.invalidate_offers();
        {std::lock_guard lock(p.mutex);p.updates.prediction.reset();}
        p.f(F::tunnel_probes).checked=p.f(F::tunnel_monitor_echo).checked=false;
        p.f(F::tunnel_record_pass).checked=false;
        p.reset_clock_scan();p.memory.clock.enabled=false;
        p.save_predictions=false;return;
    }
    // A management visit shares the settings, but it never needs a radio
    // or an independent model preview. Re-read the latest files on return.
    if(managing)p.interrupt_rx();
    if(p.managing&&!managing)p.reload={};
    p.retry={};
    p.visible=true;p.managing=managing;p.save_predictions=save;
    if(!p.mission)p.mission.emplace();
    if(!p.callsign_edited&&p.configurable()&&!p.paused())
        p.f(F::tunnel_callsign).text=valid_station_callsign(call)?std::move(call):std::string{};
    if(!managing&&p.exchange) {
        p.simulation_imports=p.exchange->imports_only();
        p.mission->exchange(p.simulation_imports);
    }
    // The latest explicit station choice wins, including a community fix
    // accepted on the Legacy GNSS page. Never replace the destination.
    if(site&&(p.site_chosen==Clock::time_point{}||chosen>p.site_chosen))
        p.station_site(*site,miles,chosen);
    p.status(std::string(p.live()&&!p.allow_radio?"Live audio unavailable in this session. Choose Simulation for an offline test. ":
        p.f(F::tunnel_probes).checked?"Passive RX · Start probes permits APRS transmission. ":
        p.live()?(p.manual?"Manual · continuous RX only. ":"IC-7100 · automatic RX. "):"Local simulation · no radio. ")+
        (p.keys.encryption.has_private_confidentiality()?"Private key selected. Check authorization before TX.":
            "AMATEUR zeros provide no privacy."));
    p.refresh();p.preview();
}
void Controller::station_callsign(std::string_view call) {
    auto& p=*impl_;
    // The Legacy identity can arrive asynchronously after entering Tunnel.
    // An explicit packet edit (including clearing the box) owns the draft.
    if(p.callsign_edited||!p.configurable()||p.paused()||p.pending||p.f(F::tunnel_probes).checked)return;
    if(!valid_station_callsign(call))call={};
    auto& current=p.f(F::tunnel_callsign).text;
    if(current==call)return;
    current=call;
    p.refresh();p.preview(false);++p.revision;
}
std::optional<satellite::Site> Controller::radio_site() const {
    try {
        const auto site=impl_->self_site();
        if(valid_map_site(site))return site;
        return {};
    }
    catch(const Error&) {return {};} // Incomplete coordinate edits stay local.
}
std::optional<ScanStation> Controller::scan_station() const {
    // The timestamp ranks explicit edits across modems. It is not an RF
    // eligibility condition for the displayed Self location.
    const auto& p=*impl_;
    if(p.site_chosen==Clock::time_point{})return {};
    if(auto site=radio_site())return ScanStation{*site,p.radius_miles,p.site_chosen};
    return {};
}
std::vector<PassTarget> Controller::virtual_pass_targets() const {
    const auto& p=*impl_;
    const tunnel::Mission* mission=p.operational_mission&&p.operational_station==virtual_radio::endpoint()?&*p.operational_mission:
                                    p.mission?&*p.mission:nullptr;
    const auto site=radio_site();
    if(!mission||!site)return {};
    const auto selected=p.f(F::tunnel_target).selected;
    std::vector<std::string_view> enabled;
    if(selected!="auto")enabled.push_back(selected);
    else for(const auto& id:p.auto_relays)enabled.push_back(id);
    const double now=virtual_radio::utc_now();
    std::vector<PassTarget> out;
    for(const auto id:enabled) {
        const auto* relay=datapump::tunnel::relay(id);
        if(!relay||!datapump::tunnel::available(*relay,5))continue;
        const auto orbit=mission->tracking_orbit(relay->norad,now);
        if(!orbit)continue;
        out.push_back({relay->norad,*orbit,*site,mission->correction(relay->norad,now).value_or(satellite::Adjustment{}),5.,true});
    }
    return out;
}
StationDestination Controller::station_destination() const {
    const auto& p=*impl_;
    if(p.destination.chosen==Clock::time_point{})return {};
    // A partially edited coordinate pair must not export a transient point
    // assembled from the new latitude and the previous longitude.
    try { (void)p.other_site(); }
    catch(const Error&) {return {};}
    return p.destination;
}
void Controller::adopt_destination(const StationDestination& other) {
    auto& p=*impl_;
    if(!other.applied()||other.chosen<=p.destination.chosen||!p.configurable()||p.paused()||p.pending)return;
    p.destination=other;
    p.f(F::tunnel_rx_latitude).text=other.site?coordinate_text(other.site->latitude_deg):"";
    p.f(F::tunnel_rx_longitude).text=other.site?coordinate_text(other.site->longitude_deg):"";
    p.f(F::tunnel_peer).selected=other.site?"map":"nearby";
    if(other.site)for(const auto& city:satellite::satellite_places)
        if(std::abs(city.site.latitude_deg-other.site->latitude_deg)<1e-6&&
           std::abs(city.site.longitude_deg-other.site->longitude_deg)<1e-6) {
            p.f(F::tunnel_peer).selected=city.name;break;
        }
    p.places();p.invalidate_offers();p.redraw={};++p.revision;
}
void Controller::poll(bool available) {
    auto& p=*impl_;
    if(!p.visible)return;
    p.memory.station_available=available;
    if(p.station!=available){p.station=available;p.reload={};p.redraw={};p.refresh();}
    if(p.busy())p.drain();
    if(!available)p.interrupt_rx();
    if(p.operational_station&&p.preview_noise_db!=p.operational_station->noise_db())p.redraw={};
    if(const auto station=virtual_radio::endpoint();station&&p.preview_epoch!=station->epoch()) {
        p.preview_epoch=station->epoch();
        p.redraw={};
        p.timeline.follow();p.map_redraw={};
    }
    if(!p.managing&&Clock::now()>=p.redraw)p.preview();
    else if(!p.managing&&Clock::now()>=p.map_redraw)p.repaint_map();
    if(!p.managing&&available&&p.allow_radio&&p.live()&&!p.busy()&&!p.pending&&
       !p.memory.clock.applying&&!p.check_release&&Clock::now()>=p.retry&&
       tunnel::valid_channel(p.f(F::tunnel_channel).text)) {
        try {p.start(C::tunnel_listen,true);}
        catch(const std::exception& e) {
            p.retry=Clock::now()+std::chrono::seconds(3);
            p.status(e.what());
        }
    }
}
bool Controller::passive() const {return impl_->passive();}
const char* Controller::listen_label() const {
    if(impl_->probing)return "Stop probes";
    if(impl_->f(F::tunnel_probes).checked)return "Start probes";
    return impl_->check_release?"Retry RX":"Restart RX";
}
void Controller::radio_input(bool manual,std::string device,std::string channels,std::uint64_t shift_hz,double shift_ppm) {
    auto& p=*impl_;
    if(!p.configurable()||p.paused()||p.pending)return;
    if(p.manual==manual&&p.shift_ppm==shift_ppm&&(!manual||(device==p.input_device&&channels==p.input_channels&&shift_hz==p.shift_hz)))return;
    p.interrupt_rx();
    if(!p.scan_chosen)p.f(F::tunnel_acquisition).selected=manual?"usb":"if";
    p.shift_ppm=shift_ppm;
    p.manual=manual;p.input_device=std::move(device);p.input_channels=std::move(channels);p.shift_hz=shift_hz;
    p.memory.clear_listeners();p.reset_clock_scan();p.active_radio.reset();p.operational_mission.reset();
    p.f(F::tunnel_monitor_echo).checked=p.f(F::tunnel_probes).checked=false;
    p.retry=p.reload=p.redraw={};
    p.refresh();
    if(p.visible)p.preview();
}
void Controller::service_clock(SatelliteClock& clock,bool armed,bool visible,double host) {
    auto& p=*impl_;
    auto& link=p.memory.clock;
    const bool active=!virtual_radio::active()&&p.allow_radio&&p.visible&&p.live()&&!p.manual&&p.listening();
    if(virtual_radio::active()&&clock.applying())clock.cancel();
    const bool enabled=active&&armed;
    std::lock_guard handoff(link.handoff);
    const auto tick=std::chrono::steady_clock::now();
    // The in-flight step owns the discontinuity until its worker finishes.
    // Ignore pre-step decoder results and publish the final offset together
    // with releasing the capture worker.
    const bool stepping=clock.applying();
    const bool jump=enabled&&!stepping&&clock.discontinuity(tick,host);
    if(jump||(!enabled&&link.enabled))p.reset_clock_scan();
    link.enabled=enabled;
    if(stepping) {
        std::lock_guard lock(p.mutex);
        p.time_fix.reset();
    } else if(enabled&&!jump) {
        std::lock_guard lock(p.mutex);
        if(auto& fix=p.time_fix;fix) {
            clock.evidence.observe_broadcast(fix->source,fix->frequency_hz,fix->ms,fix->utc,host);
            fix.reset();
        }
    }
    if(enabled||(!virtual_radio::active()&&clock.applying())) {
        std::filesystem::path root;
        try {root=satellite::prediction_directory();}catch(const std::exception&){}
        clock.tick(tick,host,enabled&&visible,link.idle,armed,root,fast_ui::system_clock_control());
    }
    if(!clock.applying())link.receive_ms=enabled?clock.evidence.receive_ms(host).value_or(0):0;
    link.applying=clock.applying();
    auto message=!armed?std::string("Enable Auto clock on Screensaver"):
        !active?std::string("Live listening only"):clock.status();
    if(enabled&&message=="Waiting for FT4/FT8 agreement")
        message=clock.evidence.has_broadcast()?"Checking independent UTC codes":"Waiting for broadcast UTC between passes";
    auto& readout=p.f(F::tunnel_clock_status);
    if(readout.text!=message){readout.text=std::move(message);++p.revision;}
}
void Controller::stop() {
    auto& p=*impl_;
    p.retry={};
    if(p.worker.joinable()) {
        const bool testing=suite(p.operation);
        const bool replay=p.operation==C::tunnel_replay_pass;
        p.worker.request_stop();p.worker.join();
        p.drain();
        if(!testing&&!replay&&p.f(F::tunnel_status).text.find("unconfirmed")==std::string::npos) {
            const auto& result=p.f(F::tunnel_status).text;
            if(has_capture_result(result)) {
                p.last_outcome="Stopped · transmission disarmed. "+result;
                p.status(p.last_outcome);
            } else {
                p.last_outcome.clear();
                p.status("Stopped · transmission disarmed.");
            }
        }
    }
    p.memory.probes.disarm();
    p.f(F::tunnel_probes).checked=false;
    p.refresh();
}
bool Controller::running() const {return impl_->busy();}
tunnel::Mission* Controller::prediction_draft() {
    auto& p=*impl_;
    if(!p.visible||!p.managing||p.busy())return nullptr;
    // Simulations and map previews have separate, non-publishing missions.
    return &p.memory.mission;
}
const ui::FieldState& Controller::field(F id) const {return impl_->f(id);}
std::string Controller::clipboard_text(std::string_view id) const {
    const auto* item=impl_->find_item(id);
    if(!item||!Impl::copyable(item->message))return {};
    return received_text(item->message.bytes);
}
void Controller::report_error(std::string message) {impl_->status(std::move(message));}
void Controller::edit(F id,std::string text) {
    auto& p=*impl_;
    if(!p.visible||!owns(id)||!p.f(id).enabled)return;
    if(id==F::tunnel_place_filter) {
        if(!ui::edit_error(text,false,128).empty())return;
        p.f(id).text=std::move(text);p.places();++p.revision;return;
    }
    if(id!=F::tunnel_message&&id!=F::tunnel_channel&&id!=F::tunnel_callsign&&
       id!=F::tunnel_latitude&&id!=F::tunnel_longitude&&id!=F::tunnel_rx_latitude&&id!=F::tunnel_rx_longitude)return;
    if(!ui::edit_error(text,id==F::tunnel_message,id==F::tunnel_message?tunnel::max_message_bytes:32).empty())return;
    if(id==F::tunnel_message&&p.paused()&&text!=p.f(id).text) {
        // Editing starts a new local message. Never submit the old sealed
        // continuation or carry its approval over to the new text.
        p.memory.tx={};
        p.invalidate_offers();
        p.last_outcome.clear();
        p.status("New draft · previous partial transmission discarded.");
    }
    if(id==F::tunnel_channel||(!p.manual&&(id==F::tunnel_latitude||id==F::tunnel_longitude))) {
        p.interrupt_rx();
        p.retry={};
    }
    auto& state=p.f(id);
    if(id==F::tunnel_message&&state.text!=text)++p.draft_revision;
    state.text=std::move(text);
    if(id==F::tunnel_channel) {
        p.memory.clear_listeners();
        state.selected=state.text;
        p.status(tunnel::valid_channel(state.text)?"Group channel selected.":"Use 1–5 lowercase letters or 1–5 digits.");
    }
    if(id==F::tunnel_message)p.redraw={};
    if(id==F::tunnel_callsign) {
        p.callsign_edited=true;
        p.status(valid_station_callsign(state.text)?"AX.25 source address set.":
            "Enter a station callsign with letters and digits, optionally followed by -0 to -15.");
    }
    if(id==F::tunnel_rx_latitude||id==F::tunnel_rx_longitude) {
        try {
            const auto site=p.other_site();
            p.destination={site,site?p.destination.radius_miles:0,Clock::now()};
        } catch(const Error&) { /* Share only a complete destination or an explicit clear. */ }
        p.f(F::tunnel_peer).selected=p.f(F::tunnel_rx_latitude).text.empty()&&p.f(F::tunnel_rx_longitude).text.empty()?"nearby":"map";
        p.places();
        p.redraw={};p.invalidate_offers();
    }
    if(id==F::tunnel_latitude||id==F::tunnel_longitude) {
        p.site_chosen=Clock::now();p.altitude=0;
        p.f(F::tunnel_place).selected="custom";
        p.places();
        try {
            satellite::Site station{coordinate(p.f(F::tunnel_latitude).text,90),coordinate(p.f(F::tunnel_longitude).text,180)};
            p.altitude=satellite::terrain_height_m(station.latitude_deg,station.longitude_deg)+satellite::geoid_undulation_m(station);
        } catch(const Error&) { /* Draft is incomplete. settings() rejects it until corrected. */ }
        p.redraw={};p.reload={};p.operational_mission.reset();p.invalidate_offers();
        {std::lock_guard lock(p.mutex);p.updates.prediction.reset();}
    }
    p.f(F::tunnel_probes).checked=false;
    p.refresh();
    if(!p.managing&&p.configurable())p.preview(false);
    ++p.revision;
}
void Controller::select(F id,std::string value) {
    auto& p=*impl_;
    if(!p.visible||!owns(id)||!p.f(id).enabled)return;
    auto& state=p.f(id);
    if(id==F::tunnel_relays) {
        if(std::ranges::find(state.records,value,&ui::Record::id)==state.records.end())return;
        if(!p.auto_relays.erase(value))p.auto_relays.insert(value);
        p.relay_rows();
        p.preview();
        return;
    }
    if(id==F::tunnel_received||id==F::tunnel_files) {
        const auto row=std::ranges::find(state.records,value,&ui::Record::id);
        if(row==state.records.end())return;
        state.selected=p.selected=value;
        p.f(id==F::tunnel_received?F::tunnel_files:F::tunnel_received).selected.clear();
        if(value.starts_with("replay-")&&p.configurable())p.status(row->cells.front().text+"\n"+row->cells.back().text);
        if(const auto* item=p.current();item&&p.configurable())
            p.status(item->message.file?(item->message.save_allowed()?"SQIsign-I verified · choose Save selected.":"Unauthenticated attachment · save blocked."):
                received_text(item->message.bytes));
        ++p.revision;return;
    }
    const auto found=std::ranges::find(state.options,value,&ui::Option::id);
    if(found==state.options.end()||!found->enabled)return;
    if(id==F::tunnel_map_projection) {
        state.selected=value;
        p.map_view.projection(value);
        if(p.map_view.sky)p.picking=C::none;
        try {
            p.map_view.observer=p.self_site();
            if(value=="globe"&&!p.map_globe_oriented) {
                p.map_view.latitude_deg=p.map_view.observer.latitude_deg;
                p.map_view.longitude_deg=p.map_view.observer.longitude_deg;
                p.map_globe_oriented=true;
            }
        } catch(const Error&) {}
        ui::satellite_rotation_choices(p.f(F::tunnel_map_rotation),value);
        p.map_drag={};p.refresh();p.repaint_map();
        return;
    }
    if(id==F::tunnel_map_rotation) {
        state.selected=value;
        if(value=="rotate")return;
        satellite::Site home{};
        try {home=p.self_site();} catch(const Error&) {}
        if(p.map_view.sky) {
            p.map_view.observer=home;
            const auto viewport=p.map_viewport->load(std::memory_order_relaxed);
            p.map_view=matrix_ui::Pointing::facing(p.map_view,p.map_pins,
                static_cast<unsigned>(viewport>>32),static_cast<unsigned>(viewport&0xffffffff));
            p.map_view.rotate_sky(value);
        } else if(p.map_view.globe) {
            if(value=="home") {p.map_view.latitude_deg=home.latitude_deg;p.map_view.longitude_deg=home.longitude_deg;}
            else if(value=="east")p.map_view.longitude_deg=std::remainder(p.map_view.longitude_deg+30.,360.);
            else if(value=="west")p.map_view.longitude_deg=std::remainder(p.map_view.longitude_deg-30.,360.);
            else if(value=="north")p.map_view.latitude_deg=std::min(90.,p.map_view.latitude_deg+20.);
            else if(value=="south")p.map_view.latitude_deg=std::max(-90.,p.map_view.latitude_deg-20.);
            else if(value=="opposite") {
                p.map_view.longitude_deg=std::remainder(p.map_view.longitude_deg+180.,360.);
                p.map_view.latitude_deg=-p.map_view.latitude_deg;
            }
            p.map_view.latitude_deg=std::clamp(p.map_view.latitude_deg,-90.,90.);
        }
        p.map_drag={};p.repaint_map();
        return;
    }
    if(id==F::tunnel_channel) {
        if(value=="suggest")activate(C::tunnel_suggest_channel);
        else edit(id,std::move(value));
        return;
    }
    if(id==F::tunnel_area||id==F::tunnel_country||id==F::tunnel_region) {
        state.selected=std::move(value);p.places(id);p.refresh();return;
    }
    if(id==F::tunnel_radius) {
        // The enabled option above is one of the shared numeric site radii.
        const auto miles=static_cast<unsigned>(std::stoul(found->id));
        if(p.radius_miles!=miles) {
            p.interrupt_rx();
            p.retry={};
            p.radius_miles=miles;
            p.site_chosen=Clock::now();
            p.operational_mission.reset();
            p.reload={};
            if(p.mission)p.mission->radius_miles(miles);
            {std::lock_guard lock(p.mutex);p.updates.prediction.reset();}
            p.invalidate_offers();
        }
        state.selected=std::move(value);
        p.refresh();p.preview();
        return;
    }
    if(id==F::tunnel_place||id==F::tunnel_peer) {
        if(id==F::tunnel_peer&&value=="nearby"){activate(C::tunnel_clear_down);return;}
        const auto city=std::ranges::find(satellite::satellite_places,value,&satellite::SatellitePlace::name);
        if(city==std::end(satellite::satellite_places))return;
        const auto& site=city->site;
        const bool up=id==F::tunnel_place;
        edit(up?F::tunnel_latitude:F::tunnel_rx_latitude,coordinate_text(site.latitude_deg));
        edit(up?F::tunnel_longitude:F::tunnel_rx_longitude,coordinate_text(site.longitude_deg));
        state.selected=std::move(value);
        p.picking=C::none;p.places();p.preview();return;
    }
    if(id==F::tunnel_key||id==F::tunnel_divider||id==F::tunnel_source||id==F::tunnel_target||
       id==F::tunnel_gain||id==F::tunnel_margin||id==F::tunnel_downlink_loss||id==F::tunnel_indoor||
       id==F::tunnel_acquisition||id==F::tunnel_sonate_profile) {
        p.interrupt_rx();
        p.retry={};
    }
    if(id==F::tunnel_acquisition)p.scan_chosen=true;
    if((id==F::tunnel_divider||id==F::tunnel_acquisition)&&state.selected!=value) {
        p.waterfall.clear();++p.waterfall_revision;
    }
    state.selected=std::move(value);
    if(id==F::tunnel_key||id==F::tunnel_divider||id==F::tunnel_source||id==F::tunnel_target||
       id==F::tunnel_gain||id==F::tunnel_margin||id==F::tunnel_downlink_loss||id==F::tunnel_indoor||
       id==F::tunnel_acquisition||id==F::tunnel_sonate_profile)
        p.memory.clear_listeners();
    if(id==F::tunnel_key) {
        auto index=static_cast<std::size_t>(found-state.options.begin());
        p.keys=index?p.loaded.at(index-1).keys:tunnel::Keys{};
        p.status(p.keys.encryption.has_private_confidentiality()?"Private key · check authorization for encrypted traffic.":
            p.keys.signing?"AMATEUR zeros · no privacy · SQIsign-I verification.":"AMATEUR zeros · no privacy or signer.");
    }
    if(id==F::tunnel_source||id==F::tunnel_target) {
        p.f(F::tunnel_prior_quiet).checked=false;
        p.f(F::tunnel_record_pass).checked=false;
        p.f(F::tunnel_multipass).checked=false;
        if(id==F::tunnel_source) {
            p.last_outcome.clear();
            p.display_simulated(true);
            p.clear_replay();
            p.f(F::tunnel_monitor_echo).checked=false;
            p.f(F::tunnel_simulated_rx).checked=false;
            p.reload={};
            if(state.selected!="live")p.operational_mission.reset();
        }
        const auto* r=tunnel::relay(p.f(F::tunnel_target).selected);
        p.status(p.live()?(r?std::string(r->advisory)+" Confirm activation and authorization before TX.":
            "Auto offers one relay and pass. Check activation before scheduling."):"Local simulation · no radio.");
    }
    if(id==F::tunnel_pass_use&&state.selected!="auto")p.f(F::tunnel_multipass).checked=false;
    if(id!=F::tunnel_acquisition)p.f(F::tunnel_probes).checked=false;
    p.refresh();p.preview();
}
void Controller::toggle(F id,bool value) {
    auto& p=*impl_;
    if(id!=F::tunnel_test_to_fail&&id!=F::tunnel_simulated_rx&&id!=F::tunnel_monitor_echo&&
       id!=F::tunnel_probes&&id!=F::tunnel_prior_quiet&&id!=F::tunnel_multipass&&
       id!=F::tunnel_record_pass)return;
    if(!p.visible||(!p.f(id).enabled&&value))return;
    if(id==F::tunnel_simulated_rx) {
        if(p.live()||!p.f(id).enabled)return;
        p.f(id).checked=value;
        p.display_simulated();
        if(!p.busy())p.status(value?p.simulation_caption():"Simulated RX hidden.");
        p.refresh();return;
    }
    if(!value&&p.f(id).checked&&p.busy()&&!p.listening()&&id!=F::tunnel_test_to_fail)stop();
    if(!value&&p.probing&&id==F::tunnel_probes&&p.f(id).checked)stop();
    const bool restart_receive=id==F::tunnel_record_pass&&p.passive()&&p.f(id).checked!=value;
    if(restart_receive) {
        p.interrupt_rx();
        p.memory.clear_listeners();
    }
    p.f(id).checked=value;
    p.refresh();
    if((id==F::tunnel_probes||id==F::tunnel_monitor_echo)&&p.configurable())p.preview();
    if(id==F::tunnel_multipass||id==F::tunnel_record_pass) {
        p.status(id==F::tunnel_record_pass?
            (value?"Bounded pass recording enabled for the next live SONATE-2 receive session.":
                   "Pass recording disabled for the next live SONATE-2 receive session."):
            (value?"Multi-pass continuation enabled. Each pass requires a fresh approval.":
                   "Multi-pass continuation disabled."));
        if(p.configurable())p.preview(false);
    }
}
bool Controller::enabled(C c) const {return impl_->enabled(c);}
std::string Controller::transmit_disabled_reason(C c) const {
    return std::string(impl_->transmit_blocker(c).value_or(""));
}
void Controller::activate(C command) {
    auto& p=*impl_;
    if(!enabled(command))return;
    try {
        if(command==C::tunnel_cancel||command==C::tunnel_suite_stop||
           (command==C::tunnel_listen&&p.probing)) {
            stop();
            if(command==C::tunnel_cancel&&p.memory.tx.pending()) {
                p.memory.tx={};
                if(!p.check_release) {
                    const auto& result=p.f(F::tunnel_status).text;
                    p.last_outcome=has_capture_result(result)?result+" · Pending ciphertext discarded.":"";
                    p.status(p.last_outcome.empty()?"Cancelled · pending ciphertext discarded.":p.last_outcome);
                }
                p.refresh();
            }
            return;
        }
        if(command==C::tunnel_pick_up||command==C::tunnel_pick_down) {
            p.picking=p.picking==command?C::none:command;
            ++p.revision;return;
        }
        if(command==C::tunnel_clear_down) {
            p.picking=C::none;
            edit(F::tunnel_rx_latitude,"");edit(F::tunnel_rx_longitude,"");
            p.preview();return;
        }
        if(command==C::tunnel_clear_received) {
            if(p.operation==C::tunnel_replay_pass)stop();
            p.last_outcome.clear();
            p.reset_clock_scan();
            if(p.pending&&(p.pending->command==C::tunnel_save||p.pending->command==C::tunnel_replay_pass)) {
                p.pending.reset();p.services.clear();
            }
            for(auto f:{F::tunnel_files,F::tunnel_received}){p.f(f).records.clear();p.f(f).selected.clear();}
            if(!p.busy()||!p.live()||suite(p.operation))p.memory.clear_listeners();
            p.memory.clear_rx=true;
            p.display_simulated(true);p.inbox.clear();p.selected.clear();p.waterfall.clear();p.waterfall_transmitting=false;++p.waterfall_revision;
            {std::lock_guard lock(p.mutex);p.updates.messages.clear();p.updates.samples.clear();p.updates.sample_count=0;}
            p.status("Received history cleared.");p.refresh();return;
        }
        if(command==C::tunnel_suggest_channel){edit(F::tunnel_channel,tunnel::suggest_channel());return;}
        if(command==C::tunnel_use_text) {
            p.attachment.clear();p.f(F::tunnel_attachment).text.clear();p.refresh();p.preview();return;
        }
        const bool generate=command==C::tunnel_generate_key;
        const bool save=command==C::tunnel_save;
        const bool replay=command==C::tunnel_replay_pass;
        if(command==C::tunnel_open_key||command==C::tunnel_attach_file||generate||save||replay) {
            if(command==C::tunnel_open_key||generate)p.interrupt_rx();
            const auto id=++p.next_id;
            p.pending=Impl::Pending{command,id,p.selected};
            p.services.push_back({id,save||generate?ui::ServiceKind::save_file:ui::ServiceKind::open_file,
                save?"Save verified Tunnel content":generate?"Generate Fast-compatible keyfile":
                    command==C::tunnel_open_key?"Open keyfile":replay?"Replay SONATE-2 pass · choose capture.tsv":"Choose attachment",
                save?"received.bin":generate?"tunnel.key":""});
            p.f(F::tunnel_probes).checked=false;p.refresh();return;
        }
        const bool retry=command==C::tunnel_listen&&p.check_release;
        p.interrupt_rx();
        if(retry)p.check_release=false;
        if(p.check_release&&p.live()&&!suite(command))throw Error("Check radio release before restarting RX.");
        p.start(command);
    }catch(const std::exception& e){p.status(e.what());}
}
std::vector<ui::ServiceRequest> Controller::take_services(){return std::exchange(impl_->services,{});}
std::vector<ui::ServiceCompletion> Controller::take_service_completions(){return std::exchange(impl_->completions,{});}
void Controller::complete_service(ui::ServiceResult result) {
    auto& p=*impl_;
    if(!p.pending||result.id!=p.pending->id||!p.visible) {
        if(result.track_completion)p.completions.push_back({result.id,"Tunnel request expired."});
        return;
    }
    const auto request=*p.pending;p.pending.reset();p.refresh();
    if(result.cancelled)return;
    std::string error;
    try {
        if(!result.error.empty())throw Error(result.error);
        if(result.value.empty()||!ui::edit_error(result.value,false,32768).empty())throw Error("Invalid local path.");
        if(request.command==C::tunnel_replay_pass) {
            p.start_replay(result);
            return;
        } else if(request.command==C::tunnel_attach_file) {
            p.attachment=read_attachment(result.value);p.redraw={};p.invalidate_offers();
            p.f(F::tunnel_attachment).text=std::move(result.value);
            p.status(p.keys.signing?"Attachment ready.":"Select a signing keyfile before sending a file.");
        } else if(request.command==C::tunnel_save) {
            const auto* item=p.current();
            if(!item||item->id!=request.item||!item->message.save_allowed())throw Error("Selected content changed or unverified.");
            write_new_file(result.value,item->message.bytes);
            p.status("Verified content saved.");
        } else {
            const bool generate=request.command==C::tunnel_generate_key;
            p.status(generate?"Generating a Fast-compatible signing keyring…":"Checking keyfile…");
            p.launch(request.command,[&p,result=std::move(result),generate](std::stop_token stop) {
                Impl::KeyResult r;
                r.path=result.value;r.generated=generate;r.completion=result.track_completion?result.id:0;
                try {
                    if(generate) {
                        KeyfileGenerationOptions options;
                        if(p.allow_radio)options.audio=audio::keyfile_audio_source("default",false);
                        options.allow_audio_fallback=true;options.stop=stop;
                        r.warning=tunnel::create_keys(path(r.path),{"Tunnel"},{},options).warning;
                    }
                    if(stop.stop_requested())throw Error("Key selection cancelled.");
                    r.groups=tunnel::load_groups(path(r.path));
                }catch(const std::exception& e){r.error=e.what();}
                std::lock_guard lock(p.mutex);p.updates.key=std::move(r);
            });
            return;
        }
    } catch(const std::exception& e) {error=e.what();p.status(error);}
    if(result.track_completion)p.completions.push_back({result.id,error});
    p.refresh();
    if(request.command==C::tunnel_attach_file)p.preview();
}
std::uint64_t Controller::revision() const {return impl_->revision;}
std::uint64_t Controller::bitmap_revision(ui::Bitmap id) const {
    if(id==ui::Bitmap::tunnel_map)return impl_->map_revision;
    if(id==ui::Bitmap::tunnel_waterfall)return impl_->waterfall_revision;
    if(id==ui::Bitmap::satellite_tuning_bar)return impl_->tuner_revision;
    return impl_->revision;
}
bool Controller::seek(int position,bool dragging) {
    auto& p=*impl_;
    if(!p.visible||p.managing)return false;
    p.timeline.seek(position,dragging);
    p.repaint_map();
    return true;
}
Controller::Profile Controller::profile() const {
    if(impl_->active_radio)return *impl_->active_radio;
    auto result=impl_->preview_radio;
    if(!impl_->live())result.device="Simulation";
    else if(!impl_->allow_radio)result.device="Unavailable";
    return result;
}
void Controller::dismiss_map() {
    impl_->map_drag.reset();
    finish_rotation();
    impl_->picking=C::none;
    ++impl_->revision;
}
void Controller::map_click(unsigned x,unsigned y,unsigned width,unsigned height,
                           std::uint64_t revision,bool expanded,bool right) {
    auto& p=*impl_;
    p.map_drag.reset();
    const auto action=right?C::tunnel_pick_up:p.picking;
    if(action==C::none||!enabled(action)||p.map_revision!=revision||!width||!height||
       width>16384||height>16384||x>=width||y>=height)return;
    auto view=p.map_view;
    try {view.observer=p.self_site();} catch(const Error&) {}
    const auto site=matrix_ui::satellite_site(x,y,width,height,expanded,view,p.map_pins);
    if(!site)return;
    const bool up=action==C::tunnel_pick_up;
    edit(up?F::tunnel_latitude:F::tunnel_rx_latitude,coordinate_text(site->latitude_deg));
    edit(up?F::tunnel_longitude:F::tunnel_rx_longitude,coordinate_text(site->longitude_deg));
    p.picking=C::none;
    p.preview();
}
bool Controller::map_drag(unsigned x,unsigned y,unsigned width,unsigned height,bool motion) {
    auto& p=*impl_;
    // Each press replaces the previous anchor, even after a drag for
    // which the frontend did not need to send a release.
    if(!motion)p.map_drag.reset();
    if(!p.map_view.rotatable()||x>=width||y>=height||width>16384||height>16384)return false;
    if(!motion) {
        auto start=p.map_view;
        try {start.observer=p.self_site();} catch(const Error&) {}
        const double step=start.sky?matrix_ui::Pointing::drag_step(width,height):
            90./std::max(1.,matrix_ui::SatelliteGlobe(width,height,start,p.map_pins).surface.radius);
        p.map_drag=Impl::MapDrag{x,y,width,height,
            matrix_ui::Pointing::facing(start,p.map_pins,width,height),step};
        return false;
    }
    if(!p.map_drag||p.map_drag->width!=width||p.map_drag->height!=height) {
        p.map_drag.reset();
        return false;
    }
    // Repaints may advance the orbit during a drag. Keep the same
    // camera and origin for every motion in this gesture.
    const auto& anchor=*p.map_drag;
    p.map_view.drag_from(anchor.start,double(x)-anchor.x,double(y)-anchor.y,anchor.degrees_per_pixel);
    p.repaint_map();
    return true;
}
bool Controller::finish_rotation() {
    if(!impl_->map_view.finish_rotation())return false;
    impl_->repaint_map();
    return true;
}
BitmapSource Controller::bitmap(ui::Bitmap id,bool expanded) const {
    if(id==ui::Bitmap::satellite_tuning_bar)return impl_->scale;
    if(id==ui::Bitmap::tunnel_map)return expanded?impl_->expanded_sky:impl_->sky;
    return impl_->waterfall.bitmap();
}
std::string Controller::caption(ui::Bitmap id) const {
    if(id==ui::Bitmap::tunnel_map) {
        if(impl_->picking==C::tunnel_pick_up)return "Click the map to place the uplink site";
        if(impl_->picking==C::tunnel_pick_down)return "Click the map to place the downlink site";
        return impl_->map_label;
    }
    if(impl_->waterfall_transmitting)return "TX audio · FM-D · Bell 202 · 1200 / 2200 Hz";
    const auto& mode=impl_->active_radio?impl_->active_radio->mode:impl_->preview_radio.mode;
    return waterfall_caption(mode=="FM-D"?1:impl_->divider(),mode=="IF 12 kHz");
}
}
