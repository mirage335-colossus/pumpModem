#include "controller.hpp"
#include "plots.hpp"
#include "../satellite_power.hpp"
#include "../matrix/satellite_map.hpp"
#include "datapump/satellite/terrain.hpp"
#include "datapump/satellite/geoid.hpp"
#include "session.hpp"
#include "../satellite_clock.hpp"
#include "screen.hpp"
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
using Clock=execution::Clock;
double utc_now() {
    return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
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
    bool allow_radio=false,visible=false,station=false,save_predictions=false;
    std::vector<ui::FieldState> fields=std::vector<ui::FieldState>(std::size_t(F::count));
    ui::FieldState& f(F id){return fields.at(std::size_t(id));}
    const ui::FieldState& f(F id) const {return fields.at(std::size_t(id));}
    std::uint64_t revision=0,next_id=0;
    Memory memory;
    std::shared_ptr<satellite::ObservationExchange> exchange;
    unsigned radius_miles=5;
    bool local_station=false;
    bool resume_listening=false,worker_failed=false;
    tunnel::Keys keys;
    std::vector<tunnel::KeyChoice> loaded;
    std::optional<tunnel::Mission> mission;
    // The live worker owns its operational mission. It passes move-only
    // snapshots through the bounded mailbox; the UI never reads worker state.
    std::optional<tunnel::Mission> operational_mission;
    bool live_preview_valid=false, noise_preview_valid=false;
    double altitude=0;
    Clock::time_point redraw{},reload{};
    BitmapSource sky,expanded_sky,scale;
    C picking=C::none;
    Profile preview_radio;
    std::optional<Profile> active_radio;
    std::string map_label;
    Waterfall waterfall;
    struct Item {std::string id;Message message;};
    std::deque<Item> inbox;
    std::string selected;
    Bytes attachment;
    std::vector<ui::ServiceRequest> services;
    std::vector<ui::ServiceCompletion> completions;
    struct Pending {C command;std::uint64_t id;std::string item;};
    std::optional<Pending> pending;
    // One worker owns the session and all the DSP state. Only snapshots
    // cross this bounded mailbox, never rig or signal-processing objects.
    struct KeyResult {std::vector<tunnel::KeyChoice> groups;std::string path,error,warning;std::uint64_t completion=0;bool generated=false;};
    struct Updates {
        std::string status,report;
        std::optional<Profile> radio;
        std::optional<KeyResult> key;
        std::optional<tunnel::Mission> prediction;
        std::deque<Message> messages;
        std::vector<float> samples;
        bool intensive=false;
    } updates;
    // Mailboxes are independent of message delivery and never hold any
    // strings from a broadcast decoder. A fix takes minutes to acquire.
    std::optional<TimeFix> time_fix;
    std::optional<VlfTick> vlf_tick;
    std::mutex mutex;
    void reset_clock_scan() {
        ++memory.clock.generation;
        memory.clock.receive_ms=0;
        std::lock_guard lock(mutex);
        time_fix.reset();vlf_tick.reset();
    }
    C operation=C::none;
    std::atomic_bool done=false;
    execution::Task worker;
    explicit Impl(matrix_ui::SatelliteHardware hw,bool allow):hardware(std::move(hw)),allow_radio(allow) {
        if(allow_radio)hardware.use_local_defaults(); // discovery is sysfs-only; no rig/audio is claimed here
        auto& channel=f(F::tunnel_channel);
        choices(channel,"0",numbers({0,1,2,3,4,5,6,7,8,9,10},""));
        channel.text="0";channel.options[0].label="0 (default)";
        channel.options.push_back({"suggest","Suggest"});
        choices(f(F::tunnel_key),"public",{{"public","AMATEUR zeros"},{"key","Keyfile",false}});
        choices(f(F::tunnel_source),"simulation",{{"simulation","Simulation"},{"live","IC-7100 USB",allow}});
        choices(f(F::tunnel_acquisition),"usb",{{"usb","USB-D"},{"if","IF 12 kHz"},{"inv","IF inverted"}});
        choices(f(F::tunnel_vlf),"0",{{"0","Off"},{"10000000","+10 MHz"},{"125000000","+125 MHz"}});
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
        choices(f(F::tunnel_blocked_edges),"0",numbers({0,5,10,15,20,25},"%"));
        choices(f(F::tunnel_power),"100",numbers({100,75,50,25,10,5,2,1},"%"));
        f(F::tunnel_power).options.front().label="Max";
        choices(f(F::tunnel_downlink_loss),"135",numbers({100,110,115,120,125,130,135,140,145,150,155,160,170,180,190,200}," dB"));
        choices(f(F::tunnel_gain),"0",ui::satellite_gain_options());
        choices(f(F::tunnel_margin),"13",numbers({0,3,6,10,13,15,20,23,30}," dB"));
        choices(f(F::tunnel_indoor),"0",numbers({0,10,13,20,23}," dB"));
        choices(f(F::tunnel_pass_use),"auto",numbers({0,10,25,50,75},"%"));
        f(F::tunnel_pass_use).options.front().label="Shortest";
        auto& use=f(F::tunnel_pass_use).options;
        use.insert(use.begin()+1,{{"double","2 sweeps"},{"triple","3 sweeps"}});
        use.insert(use.begin(),{{"auto","Auto"},{"page","Page · one pass"}});
        choices(f(F::tunnel_spread),"hf",{{"hf","HF Best"},{"none","None"}});
        choices(f(F::tunnel_volume),"100",audio_controls::volume_options());
        f(F::tunnel_latitude).text="30.5052";f(F::tunnel_longitude).text="-97.8203";
        f(F::tunnel_suite_results).text="Simulations assume an accepted FM uplink. At 5× and slower, the receiver searches a modeled USB-D capture of the regenerated FM downlink.";
    }
    bool busy() const {return operation!=C::none;}
    bool listening() const {return operation==C::tunnel_listen;}
    bool paused() const {return (!busy()||listening())&&memory.tx.pending();}
    bool live() const {return f(F::tunnel_source).selected=="live";}
    unsigned divider() const {
        const auto& selected=f(F::tunnel_divider).selected;
        return selected=="auto"?0:unsigned(std::stoul(selected));
    }
    double utc() const {return hardware.satellite_clock?hardware.satellite_clock():utc_now();}
    Settings settings() const {
        Settings s;
        const auto value=[&](F id){return unsigned(std::stoul(f(id).selected));};
        s.keys=keys;s.channel=f(F::tunnel_channel).text;s.radius_miles=radius_miles;
        s.site={coordinate(f(F::tunnel_latitude).text,90),coordinate(f(F::tunnel_longitude).text,180),altitude};
        if(!f(F::tunnel_rx_latitude).text.empty()||!f(F::tunnel_rx_longitude).text.empty()) {
            auto& rx=s.destination.emplace();
            rx.latitude_deg=coordinate(f(F::tunnel_rx_latitude).text,90);
            rx.longitude_deg=coordinate(f(F::tunnel_rx_longitude).text,180);
            rx.altitude_m=satellite::terrain_height_m(rx.latitude_deg,rx.longitude_deg)+satellite::geoid_undulation_m(rx);
        }
        s.target=f(F::tunnel_target).selected;s.callsign=f(F::tunnel_callsign).text;
        s.divider=divider();
        s.live=live();s.power_percent=value(F::tunnel_power);
        const auto& policy=f(F::tunnel_pass_use).selected;
        if(policy=="auto")s.sweep_policy=SweepPolicy::automatic;
        else if(policy=="page")s.sweep_policy=SweepPolicy::page;
        else if(policy=="double")s.sweep_policy=SweepPolicy::twice;
        else if(policy=="triple")s.sweep_policy=SweepPolicy::three_times;
        else {s.sweep_policy=SweepPolicy::pass_budget;s.pass_percent=value(F::tunnel_pass_use);}
        s.simulation_seconds=s.live?0:value(F::tunnel_sim_pass);
        s.blocked_percent=s.live?0:value(F::tunnel_blocked_edges);
        s.save_predictions=save_predictions;
        s.probes=f(F::tunnel_probes).checked;
        s.prior_quiet=f(F::tunnel_prior_quiet).checked;
        s.wide_if=f(F::tunnel_acquisition).selected!="usb";
        s.if_inverted=f(F::tunnel_acquisition).selected=="inv";
        s.vlf_converter_hz=value(F::tunnel_vlf);
        s.echo=f(s.live?F::tunnel_monitor_echo:F::tunnel_simulated_rx).checked;
        s.volume=audio_controls::volume_gain(f(F::tunnel_volume).selected);
        auto& d=s.downlink;
        d.loss_db=value(F::tunnel_downlink_loss);d.antenna_gain_db=std::stoi(f(F::tunnel_gain).selected);
        d.margin_db=value(F::tunnel_margin);d.indoor_loss_db=value(F::tunnel_indoor);
        d.spread=s.live||f(F::tunnel_spread).selected=="hf"?tunnel::Spread::hf_best:tunnel::Spread::none;
        return s;
    }
    void status(std::string value) {f(F::tunnel_status).text=std::move(value);++revision;}
    void refresh() {
        for(const auto& c:screen())if(c.field!=F::count&&!c.read_only&&c.kind!=ui::Kind::list)
            f(c.field).enabled=!busy()&&!pending&&!paused();
        const bool idle=!busy()&&!pending&&!paused();
        auto& probes=f(F::tunnel_probes);
        const bool may_probe=allow_radio&&live()&&station&&f(F::tunnel_target).selected!="auto"&&
            valid_station_callsign(f(F::tunnel_callsign).text)&&(!divider()||divider()>=5);
        if(!may_probe&&!listening())probes.checked=false;
        probes.enabled=may_probe&&(idle||(listening()&&probes.checked));
        f(F::tunnel_message).enabled=(!busy()||listening())&&!paused()&&!pending&&attachment.empty()&&!probes.checked;
        if(paused()&&!busy())f(F::tunnel_power).enabled=true;
        auto& prior=f(F::tunnel_prior_quiet);
        prior.enabled=idle&&probes.checked;
        if(!probes.checked)prior.checked=false;
        for(auto id:{F::tunnel_vlf,F::tunnel_acquisition,F::tunnel_monitor_echo})
            f(id).enabled=live()&&idle;
        for(auto id:{F::tunnel_sim_pass,F::tunnel_blocked_edges,F::tunnel_spread,F::tunnel_simulated_rx}) {
            f(id).visible=!live();
            f(id).enabled=!live()&&idle;
        }
        f(F::tunnel_monitor_echo).visible=live();
        f(F::tunnel_gain).enabled=idle;
        ++revision;
    }
    void preview() {
        if(!mission)return;
        scale={};
        preview_radio.mode.clear();preview_radio.dial.clear();
        live_preview_valid=noise_preview_valid=false;
        std::string_view modes;
        try {
            const auto s=settings();
            if(s.site!=mission->station())mission->station(s.site);
            const auto now=utc()+(listening()?.001*memory.clock.receive_ms.load():0.);
            // The live worker publishes the model it actually uses. Avoid a
            // second reader/reloader while it is active.
            if(!busy()&&Clock::now()>=reload) {
                const bool force=reload==Clock::time_point{};
                reload=Clock::now()+std::chrono::seconds(3);
                auto* idle_model=mission.operator->();
                // A fresh GUI can use offline checked data without first
                // opening Monitor. Discovery reads identity only; the worker
                // remains the only owner allowed to claim the radio.
                if(s.live&&allow_radio&&hardware.discover) {
                    const auto usb=hardware.discover({},{});
                    preview_radio.device=usb?usb.pcm:std::string{};
                    const auto tag=usb&&!usb.serial.empty()?satellite::beacon_receiver_tag(usb.serial):0;
                    // Re-entering Live should not require writing a checked
                    // model to disk or having to restart Monitor first.
                    if(!operational_mission&&tag&&memory.mission.receiver()==tag&&
                       memory.mission.station()==s.site&&memory.mission.radius_miles()==s.radius_miles)
                        operational_mission=memory.mission.snapshot();
                    // Never attach a live receiver or checked session fits
                    // to the independent simulation preview.
                    if(!operational_mission)operational_mission.emplace();
                    idle_model=&*operational_mission;
                    idle_model->exchange(exchange);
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
            const auto size=attachment.empty()?f(F::tunnel_message).text.size():attachment.size();
            const auto* target=choose(*view,s,now,size,!attachment.empty(),operation==C::tunnel_transmit_noise);
            sky=map(*view,target?target->id:"",now,s.destination);
            expanded_sky=map(*view,target?target->id:"",now,s.destination,true);
            const auto site_label=[](const satellite::Site& site) {
                std::ostringstream out;
                out<<std::fixed<<std::setprecision(3)<<site.latitude_deg<<", "<<site.longitude_deg;
                return out.str();
            };
            map_label="TX "+site_label(s.site)+(s.destination?" · RX "+site_label(*s.destination):" · local coverage");
            const auto fc=target?view->forecast(target->id,now,5,86400):tunnel::Forecast{};
            if(target) {
                scale=tuner(*target,fc);
                const bool ssb=!s.divider||tunnel::sideband_reception(s.divider);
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
            if(!target)label="No compatible Tunnel relay";
            else {
                if(s.live) {
                    // A single test exchange is independent of the draft.
                    const auto noise=schedule(s,*target,fc.passes,now+3,0,false,nullptr,true,view);
                    noise_preview_valid=noise.window.repetitions&&view->prediction_valid(target->norad,
                        noise.window.open,noise.window.open+noise.train.exchange);
                }
                const auto tx=schedule(s,*target,fc.passes,now+3,size,!attachment.empty(),paused()?&memory.tx:nullptr,false,view);
                const auto& plan=tx.window;
                const auto seconds=tx.train.exchange*tx.exchanges();
                std::ostringstream line;
                line<<target->name<<" · "<<tx.divider<<"× · "<<1200/tx.divider<<" Hz · ";
                if(paused())line<<tx.train.stripes<<" remaining";
                else if(tx.train.minimum_stripes)line<<"Page · "<<tx.exchanges()<<(plan.page_exchanges?" frames":" min frames");
                else {
                    const auto sweeps=plan.repetitions?plan.repetitions:std::max(1u,tx.train.sweeps);
                    line<<(tx.train.page?"Page ≤16 B":"Bulk")<<" · "<<sweeps<<(sweeps==1?" sweep":" sweeps");
                }
                line<<" · "<<std::fixed<<std::setprecision(1)<<seconds<<" s";
                if(s.live) {
                    if(!plan.repetitions)line<<" · no schedulable window in 24 h";
                    else line<<" · "<<time_label(plan.open)<<(plan.close-plan.open+.001<seconds?" · partial":"");
                    const double planned_end=std::min(plan.close,plan.open+seconds);
                    const bool valid=plan.repetitions&&view->prediction_valid(target->norad,
                        plan.open,planned_end);
                    live_preview_valid=valid;
                    if(fc.receive_hint)line<<" · RX-only orbit hint · TX uses publication";
                    else if(!fc.corrected)line<<" · published orbit only · no validated local fit";
                    else if(fc.observed)line<<" · checked orbital fit";
                    else line<<" · checked phase correction";
                    if(fc.historical_guard)line<<" · widened RX search";
                    if(!plan.repetitions)line<<" · no complete window";
                    else if(!valid)line<<" · prediction not valid through planned window; TX unavailable";
                    else line<<" · model valid through "<<time_label(fc.valid_until_utc);
                } else {
                    if(s.simulation_seconds)
                        line<<(plan.repetitions?" · fits ":" · exceeds ")<<s.simulation_seconds<<" s";
                    else if(!plan.repetitions)line<<" · no fit above 10° in 24 h";
                    else line<<" · "<<tx.predicted_overlap_seconds<<" s above 10° · "
                             <<tx.edge_obstructed_seconds<<" s masked · "<<time_label(tx.predicted_pass_start_utc);
                    if(tunnel::planning_margin_db(budget(s,*target),tx.divider)<0)line<<" · below reserve";
                }
                label=line.str();
                if(!tunnel::sideband_reception(tx.divider))modes=" · RX/TX FM-D";
                else if(s.live&&s.wide_if)
                    modes=s.if_inverted?" · Listen IF inverted · TX FM-D":" · Listen IF 12 kHz · TX FM-D";
                else modes=" · RX USB-D · TX FM-D";
            }
        } catch(const std::exception& e) {f(F::tunnel_rate).text=e.what();}
        auto& label=f(F::tunnel_rate).text;
        label+="\n";
        const bool private_key=keys.encryption.has_private_confidentiality();
        if(!keys.signing)label+=private_key?"Private · unsigned · read only":
            "PUBLIC · NO PRIVACY OR SIGNATURE · anyone can send · read only";
        else {
            label+=private_key?"Private":"Public · no privacy";
            label+=keys.signing->can_sign()?" · SQIsign-I":" · verify only";
        }
        label+=modes;
        redraw=Clock::now()+std::chrono::seconds(busy()?5:3);++revision;
    }
    const Item* current() const {
        for(const auto& item:inbox)if(item.id==selected)return &item;
        return nullptr;
    }
    void add(Message message) {
        if(inbox.size()==64) {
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
        list.records.push_back({id,{{head,4,0,-8,16,12,message.authenticated?ui::TextTone::positive:ui::TextTone::caution},
                                    {body,4,16,-8,18,13,ui::TextTone::data}}});
        inbox.push_back({id,std::move(message)});++revision;
    }
    bool enabled(C c) const {
        if(!visible||!owns(c))return false;
        if(c==C::tunnel_full_map)return true;
        if(c==C::tunnel_cancel)return busy()||paused();
        if(c==C::tunnel_suite_stop)return suite(operation);
        if(c==C::tunnel_clear_received)return !inbox.empty()||!f(F::tunnel_status).text.empty();
        if(c==C::tunnel_listen&&operation==c)return true;
        const bool tx=c==C::tunnel_transmit||c==C::tunnel_transmit_noise;
        if(memory.clock.applying&&(tx||c==C::tunnel_listen))return false;
        if(pending||(busy()&&!(listening()&&tx)))return false;
        if(paused()&&c!=C::tunnel_listen&&c!=C::tunnel_transmit&&c!=C::tunnel_save)return false;
        if(c==C::tunnel_clear_down)return !f(F::tunnel_rx_latitude).text.empty()||!f(F::tunnel_rx_longitude).text.empty();
        if(c==C::tunnel_save)return current()&&current()->message.save_allowed();
        if(c==C::tunnel_use_text)return !attachment.empty();
        if(c==C::tunnel_listen)return live()&&station&&allow_radio&&tunnel::valid_channel(f(F::tunnel_channel).text);
        if(c==C::tunnel_transmit||c==C::tunnel_transmit_noise) {
            if(!valid_station_callsign(f(F::tunnel_callsign).text))return false;
            if(live()&&(f(F::tunnel_probes).checked||!allow_radio||!station||
               f(F::tunnel_target).selected=="auto"))return false;
            if(!tunnel::valid_channel(f(F::tunnel_channel).text))return false;
            if(c==C::tunnel_transmit_noise)return !live()||noise_preview_valid;
            if(live()&&!live_preview_valid)return false;
            if(keys.signing&&!keys.signing->can_sign())return false;
            if(f(F::tunnel_pass_use).selected=="page"&&
               (keys.signing||!attachment.empty()||f(F::tunnel_message).text.size()>tunnel::page_source_bytes))return false;
            if(!attachment.empty())return keys.signing.has_value();
            return !f(F::tunnel_message).text.empty();
        }
        return true;
    }
    void notify(std::string text) {std::lock_guard lock(mutex);updates.status=std::move(text);}
    void report(std::string text) {
        std::lock_guard lock(mutex);
        if(updates.report.size()+text.size()<ui::fast_suite_log_byte_limit)updates.report+=text;
    }
    void launch(C command,std::function<void(std::stop_token)> fn) {
        if(busy())return;
        done=false;worker_failed=false;operation=command;
        refresh();
        try {
            worker=execution::Task([this,fn=std::move(fn)](std::stop_token token) {
                try {fn(token);}
                catch(const std::exception& e){worker_failed=true;notify(e.what());}
                done.store(true,std::memory_order_release);
            });
        }catch(...){operation=C::none;refresh();throw;}
    }
    void drain() {
        const bool finished=done.load(std::memory_order_acquire);
        if(finished&&worker.joinable())worker.join();
        Updates ready;
        {std::lock_guard lock(mutex);std::swap(ready,updates);}
        if(!ready.status.empty())status(std::move(ready.status));
        if(ready.radio){active_radio=std::move(ready.radio);++revision;}
        if(ready.prediction) {
            try {
                if(ready.prediction->station()==settings().site&&
                   ready.prediction->radius_miles()==radius_miles) {
                    operational_mission=std::move(ready.prediction);
                    redraw={};
                } else {
                    operational_mission.reset();
                    live_preview_valid=noise_preview_valid=false;
                    status("Station changed · waiting for a matching satellite prediction snapshot.");
                }
            } catch(...) {
                operational_mission.reset();
                live_preview_valid=noise_preview_valid=false;
            }
        }
        for(auto& item:ready.messages)add(std::move(item));
        if(!ready.samples.empty()){waterfall.append(ready.samples,ready.intensive);++revision;}
        if(!ready.report.empty()) {
            auto& log=f(F::tunnel_suite_results).text;
            if(log.size()+ready.report.size()<=ui::fast_suite_log_byte_limit)log+=ready.report;
            ++revision;
        }
        if(ready.key) {
            auto& r=*ready.key;
            if(!r.groups.empty()) {
                memory.listeners.clear();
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
            active_radio.reset();
            memory.probes.disarm();
            done=false;operation=C::none;f(F::tunnel_probes).checked=false;refresh();redraw={};
            if(memory.tx.pending()&&f(F::tunnel_status).text.find("resume")==std::string::npos)
                status(f(F::tunnel_status).text+" · Press Transmit to resume or Cancel to discard.");
            if(worker_failed)resume_listening=false;
            if(resume_listening) {
                resume_listening=false;
                const auto outcome=f(F::tunnel_status).text;
                start(C::tunnel_listen);
                status(outcome+" · Returning to RX.");
            }
        }
    }
    void start(C c) {
        auto s=settings();
        picking=C::none;
        if(suite(c)) {
            std::shared_ptr<const tunnel::Mission> pass_predictions;
            if(mission)pass_predictions=std::make_shared<const tunnel::Mission>(mission->snapshot());
            const double pass_anchor_utc=utc();
            auto& log=f(F::tunnel_suite_results).text;
            log="Accepted uplink assumed · CPU · one measured stripe per trial ID\n"
                "5× and slower · modeled USB-D RF capture · 1–3× · post-FM audio\n";
            const bool extend=f(F::tunnel_test_to_fail).checked;
            const auto output_budget=ui::fast_suite_log_byte_limit-log.size();
            launch(c,[this,c,s,extend,pass_predictions=std::move(pass_predictions),pass_anchor_utc,output_budget](std::stop_token stop) {
                std::size_t output_bytes=0,passed=0,failed=0,stopped=0,unavailable=0,skipped=0;
                bool output_truncated=false,cancelled=false;
                const auto append_log=[&](std::string text) {
                    constexpr std::string_view marker="[Further rows omitted at the 1 MiB log limit. See status for totals.]\n";
                    const auto reserve=marker.size();
                    if(output_truncated)return;
                    if(text.size()<=output_budget-output_bytes&&output_bytes+text.size()+reserve<=output_budget) {
                        output_bytes+=text.size();report(std::move(text));return;
                    }
                    if(output_budget-output_bytes>=reserve) {
                        report(std::string(marker));output_bytes+=reserve;
                    }
                    output_truncated=true;
                };
                for(const auto& r:tunnel::relays()) {
                    if(stop.stop_requested()) {cancelled=true;break;}
                    if(c==C::tunnel_suite_iss&&r.norad!=25544)continue;
                    if(c==C::tunnel_suite_sonate2&&r.norad!=59112)continue;
                    if(c==C::tunnel_suite_ao129&&r.norad!=101098)continue;
                    auto relay_settings=s;
                    if(relay_settings.simulation_seconds==0) {
                        if(!pass_predictions) {
                            ++skipped;
                            append_log("Skipped "+std::string(r.id)+" · no checked orbit prediction available for predicted-pass simulation.\n");
                            continue;
                        }
                        const auto geometry=pass_geometry(relay_settings,*pass_predictions,r,pass_anchor_utc);
                        if(geometry.empty()) {
                            ++skipped;
                            append_log("Skipped "+std::string(r.id)+" · no predicted common pass in the current forecast.\n");
                            continue;
                        }
                        const auto& pass=geometry.front();
                        const double duration=pass.end_utc-pass.start_utc;
                        const auto baseline=pass_geometry(relay_settings,*pass_predictions,r,
                            pass_anchor_utc,86400,5);
                        const double natural_loss=masked_seconds(pass,baseline);
                        relay_settings.simulation_seconds=static_cast<unsigned>(std::clamp(
                            std::lround(duration),1L,7200L));
                        append_log("Predicted geometry · "+std::string(r.id)+" · "+
                            std::to_string(relay_settings.simulation_seconds)+
                            " s at 10° mask · "+std::to_string(natural_loss)+
                            " s lost versus 5° mask\n");
                    }
                    tunnel::SuiteOptions opt;
                    opt.relay_id=r.id;opt.channel=relay_settings.downlink;opt.test_to_fail=extend;
                    opt.spreads={relay_settings.downlink.spread};opt.pass_seconds=relay_settings.simulation_seconds;
                    opt.blocked_percent=relay_settings.blocked_percent;
                    opt.ssb_slow=true;
                    opt.page=relay_settings.sweep_policy==SweepPolicy::page;
                    append_log("Pass assumptions · "+std::string(r.id)+" · "+std::to_string(opt.pass_seconds)+
                        " s · "+std::to_string(opt.blocked_percent)+"% blocked at each end\n");
                    const auto progress=[&](const auto& trial,auto n,auto total) {
                        append_log(tunnel::format_trial(trial)+"\n");
                        notify(trial.relay_id+" · "+std::to_string(n)+"/"+std::to_string(total)+" trials");
                    };
                    const auto results=tunnel::run_suite(opt,stop,progress);
                    passed+=results.repeated_successes;
                    for(const auto& trial:results.trials) {
                        passed+=trial.outcome==tunnel::TrialOutcome::received;
                        failed+=trial.outcome==tunnel::TrialOutcome::not_received;
                        stopped+=trial.outcome==tunnel::TrialOutcome::cancelled;
                    }
                    unavailable+=std::ranges::count(results.cases,tunnel::TrialOutcome::unavailable,&tunnel::SuiteCase::outcome);
                    append_log(tunnel::summarize_suite(results)+"\n");
                    for(const auto& row:results.cases)append_log(tunnel::format_case(row)+"\n");
                    if(results.cancelled) {cancelled=true;break;}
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
        preview();
        status(s.live?"Checking station and predictions…":"Preparing regenerated downlink…");
        launch(c,[this,job=std::move(job)](std::stop_token stop) mutable {
            Events events;
            events.tuning=[this](std::string_view mode,double hz,std::string_view pcm) {
                std::lock_guard lock(mutex);
                updates.radio=Profile{std::string(mode),std::to_string(std::llround(hz)),std::string(pcm)};
            };
            events.status=[this](std::string line){notify(std::move(line));};
            events.time_fix=[this](TimeFix fix,unsigned generation) {
                std::lock_guard lock(mutex);
                if(generation==memory.clock.generation)time_fix=fix;
            };
            events.vlf_tick=[this](VlfTick tick,unsigned generation) {
                std::lock_guard lock(mutex);
                if(generation==memory.clock.generation)vlf_tick=tick;
            };
            events.prediction=[this](tunnel::Mission snapshot) {
                std::lock_guard lock(mutex);
                updates.prediction=std::move(snapshot);
            };
            events.samples=[this](std::span<const float> pcm,bool intensive) {
                std::lock_guard lock(mutex);
                constexpr std::size_t limit=4*tunnel::sample_rate;
                if(pcm.size()>limit)pcm=pcm.last(limit);
                if(updates.samples.size()+pcm.size()>limit)
                    updates.samples.erase(updates.samples.begin(),updates.samples.begin()+
                        static_cast<std::ptrdiff_t>(updates.samples.size()+pcm.size()-limit));
                updates.samples.insert(updates.samples.end(),pcm.begin(),pcm.end());updates.intensive=intensive;
            };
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
                      unsigned miles) {
    auto& p=*impl_;
    if(!visible) {
        stop();p.picking=C::none;p.memory.tx={};p.memory.listeners.clear();p.reload={};p.visible=false;p.station=false;p.pending.reset();p.services.clear();
        p.operational_mission.reset();p.live_preview_valid=p.noise_preview_valid=false;
        {std::lock_guard lock(p.mutex);p.updates.prediction.reset();}
        p.f(F::tunnel_probes).checked=p.f(F::tunnel_monitor_echo).checked=false;
        p.reset_clock_scan();p.memory.clock.enabled=false;
        p.save_predictions=false;return;
    }
    p.visible=true;p.save_predictions=save;
    if(!p.mission) {
        p.mission.emplace();
        if(!call.empty())p.f(F::tunnel_callsign).text=std::move(call);
    }
    if(site&&!p.local_station) {
        p.f(F::tunnel_latitude).text=coordinate_text(site->latitude_deg);
        p.f(F::tunnel_longitude).text=coordinate_text(site->longitude_deg);
        p.altitude=site->altitude_m;
        p.radius_miles=miles;
    }
    p.status(std::string(p.live()?"IC-7100 · TX disarmed. ":"Local simulation · no radio. ")+
        (p.keys.encryption.has_private_confidentiality()?"Private key selected. Check authorization before TX.":
            "AMATEUR zeros provide no privacy."));
    p.refresh();p.preview();
}
void Controller::poll(bool available) {
    auto& p=*impl_;
    if(!p.visible)return;
    if(p.station!=available){p.station=available;p.reload={};p.redraw={};p.refresh();}
    if(p.busy())p.drain();
    if(Clock::now()>=p.redraw)p.preview();
}
void Controller::service_clock(SatelliteClock& clock,bool armed,bool visible,double host) {
    auto& p=*impl_;
    auto& link=p.memory.clock;
    const bool active=p.allow_radio&&p.visible&&p.live()&&p.listening();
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
        p.time_fix.reset();p.vlf_tick.reset();
    } else if(enabled&&!jump) {
        std::lock_guard lock(p.mutex);
        if(auto& fix=p.time_fix;fix) {
            clock.evidence.observe_broadcast(fix->source,fix->frequency_hz,fix->ms,fix->utc,host);
            fix.reset();
        }
        if(auto& t=p.vlf_tick;t) {
            if(host>=t->host_utc-.1&&host-t->host_utc<10)
                clock.evidence.observe_vlf_tick(t->converter_id,t->frequency_hz,t->phase_ms,t->host_utc);
            t.reset();
        }
    }
    if(enabled||clock.applying()) {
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
    p.resume_listening=false;
    if(p.worker.joinable()) {
        const bool testing=suite(p.operation);
        p.worker.request_stop();p.worker.join();
        p.drain();
        if(!testing&&p.f(F::tunnel_status).text.find("unconfirmed")==std::string::npos)
            p.status("Stopped · transmission disarmed.");
    }
    p.memory.probes.disarm();
    p.f(F::tunnel_probes).checked=false;
    p.refresh();
}
bool Controller::running() const {return impl_->busy();}
const ui::FieldState& Controller::field(F id) const {return impl_->f(id);}
void Controller::edit(F id,std::string text) {
    auto& p=*impl_;
    if(!p.visible||!owns(id)||!p.f(id).enabled)return;
    if(id!=F::tunnel_message&&id!=F::tunnel_channel&&id!=F::tunnel_callsign&&
       id!=F::tunnel_latitude&&id!=F::tunnel_longitude&&id!=F::tunnel_rx_latitude&&id!=F::tunnel_rx_longitude)return;
    if(!ui::edit_error(text,id==F::tunnel_message,id==F::tunnel_message?tunnel::max_message_bytes:32).empty())return;
    auto& state=p.f(id);
    state.text=std::move(text);
    if(id==F::tunnel_channel) {
        p.memory.listeners.clear();
        state.selected=state.text;
        p.status(tunnel::valid_channel(state.text)?"Group channel selected.":"Use 1–5 lowercase letters or 1–5 digits.");
    }
    if(id==F::tunnel_message)p.redraw={};
    if(id==F::tunnel_callsign)
        p.status(valid_station_callsign(state.text)?"AX.25 source address set.":
            "Enter a station callsign with letters and digits, optionally followed by -0 to -15.");
    if(id==F::tunnel_rx_latitude||id==F::tunnel_rx_longitude) {
        p.redraw={};p.live_preview_valid=p.noise_preview_valid=false;
    }
    if(id==F::tunnel_latitude||id==F::tunnel_longitude) {
        p.local_station=true;p.radius_miles=5;p.altitude=0;p.redraw={};p.reload={};p.operational_mission.reset();p.live_preview_valid=p.noise_preview_valid=false;
        {std::lock_guard lock(p.mutex);p.updates.prediction.reset();}
    }
    p.f(F::tunnel_probes).checked=false;
    p.refresh();
    ++p.revision;
}
void Controller::select(F id,std::string value) {
    auto& p=*impl_;
    if(!p.visible||!owns(id)||!p.f(id).enabled)return;
    auto& state=p.f(id);
    if(id==F::tunnel_received||id==F::tunnel_files) {
        if(std::ranges::find(state.records,value,&ui::Record::id)==state.records.end())return;
        state.selected=p.selected=value;
        p.f(id==F::tunnel_received?F::tunnel_files:F::tunnel_received).selected.clear();
        if(const auto* item=p.current();item&&!p.busy())
            p.status(item->message.file?(item->message.save_allowed()?"SQIsign-I verified · choose Save selected.":"Unauthenticated attachment · save blocked."):
                received_text(item->message.bytes));
        ++p.revision;return;
    }
    const auto found=std::ranges::find(state.options,value,&ui::Option::id);
    if(found==state.options.end()||!found->enabled)return;
    if(id==F::tunnel_channel) {
        if(value=="suggest")activate(C::tunnel_suggest_channel);
        else edit(id,std::move(value));
        return;
    }
    if(id==F::tunnel_divider&&state.selected!=value)p.waterfall.clear();
    state.selected=std::move(value);
    if(id==F::tunnel_key||id==F::tunnel_divider||id==F::tunnel_source||
       id==F::tunnel_gain||id==F::tunnel_margin||id==F::tunnel_downlink_loss||id==F::tunnel_indoor)
        p.memory.listeners.clear();
    if(id==F::tunnel_key) {
        auto index=static_cast<std::size_t>(found-state.options.begin());
        p.keys=index?p.loaded.at(index-1).keys:tunnel::Keys{};
        p.status(p.keys.encryption.has_private_confidentiality()?"Private key · check authorization for encrypted traffic.":
            p.keys.signing?"AMATEUR zeros · no privacy · SQIsign-I verification.":"AMATEUR zeros · no privacy or signer.");
    }
    if(id==F::tunnel_source||id==F::tunnel_target) {
        p.f(F::tunnel_prior_quiet).checked=false;
        if(id==F::tunnel_source) {
            p.f(F::tunnel_monitor_echo).checked=false;
            p.f(F::tunnel_simulated_rx).checked=false;
            p.reload={};
            if(state.selected!="live")p.operational_mission.reset();
        }
        const auto* r=tunnel::relay(p.f(F::tunnel_target).selected);
        p.status(p.live()?(r?std::string(r->advisory)+" Confirm activation and authorization before TX.":
            "Auto is receive only. For TX, select a confirmed active service."):"Local simulation · no radio.");
    }
    p.f(F::tunnel_probes).checked=false;
    p.refresh();p.preview();
}
void Controller::toggle(F id,bool value) {
    auto& p=*impl_;
    if(id!=F::tunnel_test_to_fail&&id!=F::tunnel_simulated_rx&&id!=F::tunnel_monitor_echo&&
       id!=F::tunnel_probes&&id!=F::tunnel_prior_quiet)return;
    if(!p.visible||(!p.f(id).enabled&&value))return;
    if(!value&&p.f(id).checked&&p.busy()&&!p.listening()&&id!=F::tunnel_test_to_fail)stop();
    if(!value&&p.listening()&&id==F::tunnel_probes&&p.f(id).checked)stop();
    p.f(id).checked=value;
    p.refresh();
}
bool Controller::enabled(C c) const {return impl_->enabled(c);}
void Controller::activate(C command) {
    auto& p=*impl_;
    if(!enabled(command))return;
    try {
        if(command==C::tunnel_cancel||command==C::tunnel_suite_stop||
           (command==C::tunnel_listen&&p.busy())) {
            stop();
            if(command==C::tunnel_cancel&&p.memory.tx.pending()) {
                p.memory.tx={};p.status("Cancelled · pending ciphertext discarded.");p.refresh();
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
            p.reset_clock_scan();
            if(p.pending&&p.pending->command==C::tunnel_save) {
                p.pending.reset();p.services.clear();
            }
            for(auto f:{F::tunnel_files,F::tunnel_received}){p.f(f).records.clear();p.f(f).selected.clear();}
            if(!p.busy()||!p.live()||suite(p.operation))p.memory.listeners.clear();
            p.memory.clear_rx=true;
            p.inbox.clear();p.selected.clear();p.waterfall.clear();
            {std::lock_guard lock(p.mutex);p.updates.messages.clear();p.updates.samples.clear();}
            p.status("Received history cleared.");p.refresh();return;
        }
        if(command==C::tunnel_suggest_channel){edit(F::tunnel_channel,tunnel::suggest_channel());return;}
        if(command==C::tunnel_use_text) {
            p.attachment.clear();p.f(F::tunnel_attachment).text.clear();p.refresh();p.preview();return;
        }
        const bool generate=command==C::tunnel_generate_key;
        const bool save=command==C::tunnel_save;
        if(command==C::tunnel_open_key||command==C::tunnel_attach_file||generate||save) {
            const auto id=++p.next_id;
            p.pending=Impl::Pending{command,id,p.selected};
            p.services.push_back({id,save||generate?ui::ServiceKind::save_file:ui::ServiceKind::open_file,
                save?"Save verified Tunnel content":generate?"Generate Fast-compatible keyfile":
                    command==C::tunnel_open_key?"Open keyfile":"Choose attachment",
                save?"received.bin":generate?"tunnel.key":""});
            p.f(F::tunnel_probes).checked=false;p.refresh();return;
        }
        if(p.listening()&&(command==C::tunnel_transmit||command==C::tunnel_transmit_noise)) {
            stop();
            if(p.f(F::tunnel_status).text.find("unconfirmed")!=std::string::npos)
                throw Error("Check radio release before re-arming TX.");
            p.resume_listening=true;
        }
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
        if(request.command==C::tunnel_attach_file) {
            p.attachment=read_attachment(result.value);p.redraw={};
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
}
std::uint64_t Controller::revision() const {return impl_->revision;}
Controller::Profile Controller::profile() const {
    if(impl_->active_radio)return *impl_->active_radio;
    auto result=impl_->preview_radio;
    if(!impl_->live())result.device="Simulation";
    return result;
}
void Controller::map_click(unsigned x,unsigned y,unsigned width,unsigned height,
                           std::uint64_t revision,bool expanded,bool right) {
    auto& p=*impl_;
    const auto action=right?C::tunnel_pick_up:p.picking;
    if(action==C::none||!enabled(action)||p.revision!=revision||!width||!height||
       width>16384||height>16384)return;
    const auto site=matrix_ui::satellite_site(x,y,width,height,expanded);
    if(!site)return;
    const bool up=action==C::tunnel_pick_up;
    edit(up?F::tunnel_latitude:F::tunnel_rx_latitude,coordinate_text(site->latitude_deg));
    edit(up?F::tunnel_longitude:F::tunnel_rx_longitude,coordinate_text(site->longitude_deg));
    if(up)p.altitude=satellite::terrain_height_m(site->latitude_deg,site->longitude_deg)+satellite::geoid_undulation_m(*site);
    p.picking=C::none;
    p.preview();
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
    return waterfall_caption(impl_->divider());
}
}
