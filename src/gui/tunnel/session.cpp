#include "session.hpp"
#include "radio.hpp"
#include "observation.hpp"
#include "datapump/execution.hpp"
#include "datapump/satellite/beacon_history.hpp"
#include "datapump/satellite/storage.hpp"
#include "datapump/tunnel/transmit.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <iomanip>
#include <sstream>

namespace datapump::gui::tunnel_ui {
namespace {
using namespace std::chrono_literals;
using namespace tunnel;
constexpr double forecast_seconds=86400;
double clock_now() {
    return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
}
void pause(std::stop_token stop,double seconds) {
    const auto until=execution::Clock::now()+std::chrono::duration<double>(seconds);
    while(!stop.stop_requested()&&execution::Clock::now()<until)execution::sleep_for(20ms);
}
void validate_call(std::string_view call) {
    const auto base=call.substr(0,call.find('-'));
    if(base=="NOCALL"||!std::ranges::any_of(base,[](char x){return x>='0'&&x<='9';})||
       !std::ranges::any_of(base,[](char x){return x>='A'&&x<='Z';}))
        throw Error("Enter your station callsign for live transmission.");
}
}
std::string time_label(double utc) {
    const auto when=static_cast<std::time_t>(utc);
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm,&when);
#else
    gmtime_r(&when,&tm);
#endif
    std::ostringstream out;
    out<<std::put_time(&tm,"%m-%d %H:%M:%S UTC");
    return out.str();
}
bool exchange_fits(const Window& plan,double utc,double duration) {
    return plan.repetitions>0&&utc>=plan.open&&duration>0&&utc+duration<=plan.close;
}
Window window(const satellite::Pass& pass,double now,unsigned percent,double train) {
    if(!std::isfinite(train)||train<.001||train>7*86400||!std::isfinite(now)||percent>100||
       !(pass.end_utc>pass.start_utc)||now>=pass.end_utc)return {};
    // Choose complete extra sweeps, never a partial last record.
    const double duration=pass.end_utc-pass.start_utc;
    if(train>duration||train>pass.end_utc-now)return {};
    const double budget=tunnel::pass_budget(tunnel::pass_use(percent),duration,train).usable_seconds;
    const double start=std::max(now,std::clamp(pass.peak_utc-budget/2,pass.start_utc,pass.end_utc-budget));
    const auto count=std::size_t(std::min(1024.,std::floor((std::min(budget,pass.end_utc-start)+1e-6)/train)));
    return {start,std::min(pass.end_utc,start+budget),count};
}
tunnel::DownlinkConfig budget(const Settings& s,const tunnel::Relay& r) {
    auto result=s.downlink;
    // Explicit scenario values, independent of local TX power and RF path.
    tunnel::configure_relay_channel(result,r.id);
    return result;
}
unsigned rate(const Settings& s,const tunnel::Relay& r) {
    return s.divider?s.divider:tunnel::automatic_divider(budget(s,r),r.rate_division_supported).value_or(0);
}
const tunnel::Relay* choose(const tunnel::Mission& mission,const Settings& s,double utc) {
    if(s.target!="auto")return tunnel::relay(s.target);
    const tunnel::Relay* selected=nullptr;
    double best=1e30;
    for(const auto& r:tunnel::relays()) {
        if(!tunnel::available(r,rate(s,r)))continue;
        const auto f=mission.forecast(r.id,utc,5,forecast_seconds);
        const double score=f.current?-f.current->peak_elevation_deg:f.next?f.next->start_utc-utc:1e20;
        if(score<best){selected=&r;best=score;}
    }
    return selected;
}

Train train_for(const Settings& s,unsigned divider,std::size_t bytes,bool file) {
    using namespace tunnel;
    const bool compact=!file&&!s.keys.signing&&bytes<=page_source_bytes;
    const bool page=s.sweep_policy==SweepPolicy::page||
        (s.sweep_policy==SweepPolicy::automatic&&divider>=5&&compact);
    if(page&&!compact)throw Error("Page requires unsigned text up to 16 bytes. Choose Auto or a bulk sweep policy.");
    const auto cell=source_cell_size(divider);
    const auto records=page?1:(std::max<std::size_t>(1,bytes)+(s.keys.signing?200:0)+cell-1)/cell;
    unsigned sweeps=0;
    switch(s.sweep_policy) {
    case SweepPolicy::page:
    case SweepPolicy::automatic:
        if(page)sweeps=divider==100?1:divider<=5?3:2;
        else sweeps=divider==1||divider>=25?1:2;
        break;
    case SweepPolicy::twice:sweeps=2;break;
    case SweepPolicy::three_times:sweeps=3;break;
    case SweepPolicy::pass_budget:break;
    }
    return {records*stripes_per_record(divider,page),sweeps,exchange_seconds(divider,.35,page),page,
        page&&divider==100?minimum_slow_page_exchanges:0};
}

Window complete_window(std::span<const satellite::Pass> passes,double now,unsigned percent,const Train& t) {
    for(const auto& pass:passes) {
        if(t.minimum_stripes) {
            // The last quarter is additional initialization and repair data.
            // Select by geometry alone, independent of all received content.
            for(auto count=t.stripes;count>=t.minimum_stripes;--count) {
                auto plan=window(pass,now,0,t.exchange*count);
                if(plan.repetitions) {plan.repetitions=1;plan.page_exchanges=count;return plan;}
            }
            continue;
        }
        // Keep every page in the first usable pass. Spend spare time on
        // whole additional sweeps, never sacrifice a complete first sweep.
        for(unsigned n=std::max(1u,t.sweeps);n>0;--n) {
            auto plan=window(pass,now,percent,t.seconds(n));
            if(plan.repetitions) {
                if(t.sweeps)plan.repetitions=n;
                return plan;
            }
            if(!t.page)break;
        }
    }
    return {};
}

Window partial_window(const satellite::Pass& pass,double now,unsigned percent,
                      double exchange,std::size_t remaining) {
    if(!remaining||!(exchange>=.001)||!std::isfinite(exchange)||!std::isfinite(now)||
       !std::isfinite(pass.end_utc)||!std::isfinite(pass.start_utc)||!std::isfinite(pass.peak_utc)||
       !(pass.end_utc>pass.start_utc)||percent>100)return {};
    const auto span=pass.end_utc-pass.start_utc;
    // Long trains use one explicitly approved pass at a time. Center the
    // work, leaving both edges free for acquisition. Never stretch a pass.
    const double budget=std::min({span,std::max(exchange,span*(percent?percent:75)*.01),remaining*exchange});
    const double opening=std::max(now,std::clamp(pass.peak_utc-budget*.5,pass.start_utc,pass.end_utc-budget));
    const double close=std::min(pass.end_utc,opening+budget);
    return close-opening+1e-6>=exchange?Window{opening,close,1}:Window{};
}
std::size_t Outgoing::total() const {
    if(records.empty())return 0;
    if(page&&page_exchanges)return page_exchanges;
    return records.size()*tunnel::stripes_per_record(divider,page)*repetitions;
}
Bytes Outgoing::payload() const {
    if(!pending())throw Error("No pending Tunnel payload.");
    // Four public slots allow neighboring source cells to alternate. Finish
    // every sweep of a group before recycling those slots for a larger file.
    const auto per=tunnel::stripes_per_record(divider,page)*repetitions;
    const auto base=4*(next/(4*per));
    const auto active=std::min<std::size_t>(4,records.size()-base);
    const auto index=next-base*per;
    const unsigned slot=static_cast<unsigned>(index%active);
    return tunnel::Sender(records[base+slot],divider,repetitions,slot,page).payload_at(index/active);
}
tunnel::Receiver& Memory::listen_to(const Settings& s,const tunnel::Relay& relay,unsigned d,bool page) {
    auto& rx=listeners[std::string(relay.id)+"/"+std::to_string(d)+(page?"/page":"/bulk")];
    if(!rx)rx=std::make_unique<tunnel::Receiver>(s.keys,s.channel,d,tunnel::Search{.page=page});
    rx->discontinuity();
    return *rx;
}

void run(Job job,Memory& memory,matrix_ui::SatelliteHardware hw,const Events& events,std::stop_token stop) {
    using namespace tunnel;
    const auto& s=job.settings;
    const bool sending=job.action!=Action::monitor;
    const bool noise=job.action==Action::noise;
    auto now=hw.satellite_clock?hw.satellite_clock:std::function<double()>(clock_now);
    if(s.live&&sending) {
        if(!s.approved||s.target=="auto")throw Error("Choose the confirmed active relay and approve this transmission.");
        validate_call(s.callsign);
    }
    Mission mission;
    mission.station(s.site);
    std::filesystem::path folder;
    std::optional<Radio> radio;
    if(s.live) {
        folder=satellite::prediction_directory();
        hw.use_local_defaults();
        const auto usb=hw.discover({},{});
        if(!usb||usb.serial.empty())throw Error(usb.error.empty()?"IC-7100 USB is unavailable.":usb.error);
        mission.receiver(satellite::beacon_receiver_tag(usb.serial));
        mission.reload(folder);
        mission.load_learning_directory(folder,now());
        radio.emplace(hw);
    }
    auto relay=choose(mission,s,now());
    if(!relay)throw Error("No relay meets the downlink reserve. Check loss, gain or the rate divider.");
    auto divider=rate(s,*relay);
    if(!available(*relay,divider))throw Error(std::string(unavailable_reason(*relay,divider)));
    auto channel=budget(s,*relay);
    const bool continuing=s.live&&sending&&!noise&&memory.tx.pending();
    if(continuing&&memory.tx.divider!=divider)throw Error("Divider changed. Discard the pending send first.");
    Memory local;
    auto& state=s.live?memory:local;
    Train train;
    if(continuing)train={memory.tx.total()-memory.tx.next,1,exchange_seconds(divider,.35,memory.tx.page),memory.tx.page};
    else if(sending&&!noise)train=train_for(s,divider,job.data.size(),job.file);
    else train={1,1,exchange_seconds(divider),false};
    const auto exchange=train.exchange;
    const auto remaining=train.stripes*std::max(1u,train.sweeps);
    auto* monitor=&state.listen_to(s,*relay,divider,train.page);
    // The listener needs no foreknowledge of message size or of the
    // sender's signing policy. Both fixed sync searches use the same PCM.
    auto* alternate=s.live?&state.listen_to(s,*relay,divider,!train.page):nullptr;
    auto gap=[&]{monitor->discontinuity();if(alternate)alternate->discontinuity();};
    auto receive=[&](std::span<const float> pcm,bool decode) {
        events.samples(pcm,divider>=5);
        if(!decode)return;
        if(memory.clear_rx.exchange(false))for(auto& [id,rx]:state.listeners)rx->reset();
        for(auto* rx:{monitor,alternate})if(rx) {
            rx->consume(pcm);
            for(auto& message:rx->take_messages())events.received(std::move(message));
        }
    };
    auto tune=[&](double ahead=0.) {
        const double utc=now()+ahead;
        auto orbit=mission.orbit(relay->norad);
        if(!orbit)throw Error("No elements for this relay.");
        auto look=satellite::adjusted_position(*orbit,utc,s.site,mission.correction(relay->norad,utc).value_or(satellite::Adjustment{}));
        if(!look||(ahead>0&&look->elevation_deg<5))throw Error("Relay left the usable pass. TX disarmed.");
        const auto t=doppler_tuning(*relay,look->range_rate_km_s);
        return RadioTuning{t.downlink_hz,t.uplink_hz};
    };
    auto radio_rx=[&](bool decode) {
        // The FM discriminator follows the audio tones. Avoid a CI-V
        // transaction for every tiny change during a capture callback.
        const auto rx=std::round(tune().rx_hz/100.)*100.;
        auto block=radio->receive(rx,12000,stop);
        if(block.discontinuity)gap();
        if(!block.pcm.empty())receive(block.pcm,decode);
    };
    if(!s.live&&!sending)throw Error("Choose IC-7100 for listening or Transmit to run a local simulation.");
    Window plan{0,0,1};
    if(s.live&&sending) {
        const auto start=now();
        const auto forecasts=mission.forecast(relay->id,start,5,forecast_seconds);
        if(std::abs(forecasts.element_age_days)>7&&!forecasts.corrected)
            throw Error("Update this relay’s predictions before live TX. Listening remains available.");
        const unsigned percent=noise||continuing?0:s.pass_percent;
        plan=complete_window(forecasts.passes,start+3,percent,train);
        const bool single_pass=train.page||(s.sweep_policy==SweepPolicy::automatic&&divider>=25);
        if(!plan.repetitions&&single_pass)
            throw Error("No complete fit in 24 h. Try a faster divider, a short unsigned page or explicit multi-pass sweeps.");
        if(!plan.repetitions&&!noise)for(const auto& pass:forecasts.passes) {
            plan=partial_window(pass,start+3,s.pass_percent,exchange,remaining);
            if(plan.repetitions){plan.repetitions=std::max(1u,train.sweeps);break;}
        }
        if(!plan.repetitions)throw Error("No usable window in 24 h.");
        events.status(std::string(relay->name)+" · armed "+time_label(plan.open)+" to "+time_label(plan.close)+
            " · "+std::to_string(plan.page_exchanges?plan.page_exchanges:train.stripes*plan.repetitions)+" exchanges remaining · Cancel disarms");
    } else if(sending&&!noise) {
        plan.repetitions=train.sweeps?train.sweeps:
            std::max<std::size_t>(1,window({0,600,300,90},0,s.pass_percent,train.seconds(1)).repetitions);
    }

    if(s.live) {
        Observation observe;
        double next_report=0,next_reload=now()+60,next_save=now()+60;
        const auto save=[&] {
            if(s.save_predictions&&mission.learning_changed())mission.save_learning(folder,now());
        };
        bool on_beacon=false;
        while(!stop.stop_requested()&&(!sending||now()<plan.open)) {
            const double utc=now();
            if(utc>=next_save){save();next_save=utc+60;}
            if(utc>=next_reload) {
                const int changed=mission.reload(folder);
                if(changed&&sending)throw Error("New elements arrived. Recheck and re-arm the updated pass.");
                next_reload=utc+60;
            }
            if(!sending&&s.target=="auto") {
                auto selected=choose(mission,s,utc);
                if(selected&&selected!=relay) {
                    relay=selected;divider=rate(s,*relay);
                    monitor=&state.listen_to(s,*relay,divider);
                    alternate=&state.listen_to(s,*relay,divider,true);
                }
            }
            const auto f=mission.forecast(relay->id,utc,5,forecast_seconds);
            const bool prepare=sending&&utc>=plan.open-7;
            const bool center=f.current.has_value();
            if(!prepare&&!center) {
                if(auto dial=observe.dial(mission,utc)) {
                    auto block=radio->receive_usb(*dial,12000,stop);
                    observe.consume(mission,block.start_utc,block.pcm,block.discontinuity);
                    if(!on_beacon)gap();
                    on_beacon=true;
                    if(!sending&&utc>=next_report) {
                        events.status("Passive observation · "+std::string(observe.status()));next_report=utc+3;
                    }
                    continue;
                }
            }
            if(on_beacon) {observe.reset();on_beacon=false;gap();}
            if(!sending&&utc>=next_report) {
                events.status(std::string(relay->name)+(f.current?" · listening":" · awaiting pass")+
                    " · "+std::to_string(monitor->stripes_received()+(alternate?alternate->stripes_received():0))+" stripes"+
                    (f.next?" · next "+time_label(f.next->start_utc):""));
                next_report=utc+3;
            }
            if(f.current||prepare)radio_rx(true);
            else {radio->pause_receive();gap();pause(stop,.5);}
        }
        if(stop.stop_requested()||!sending){radio->stop();save();return;}
        save();
    }
    if(stop.stop_requested())return;
    const std::string call=s.callsign.empty()?"N0CALL":s.callsign;
    // Pages never leave a resumable cursor after an exception, cancellation
    // or a slow PTT turnaround. A later attempt starts with fresh randomness.
    Outgoing page_tx;
    auto& tx=train.page?page_tx:state.tx;
    if(!noise&&!continuing) {
        const auto sealed_at=static_cast<std::int64_t>(now());
        auto records=train.page?std::vector<Record>{seal_page(s.keys,s.channel,job.data,sealed_at)}:
            seal_message(s.keys,s.channel,job.data,job.file,sealed_at,divider);
        tx={std::move(records),divider,plan.repetitions,0,train.page,plan.page_exchanges};
    }
    job.data.clear();
    const auto total=noise?1:tx.total();
    std::size_t sent=noise?0:tx.next;
    while(!stop.stop_requested()&&sent<total) {
        const auto payload=noise?noise_payload(divider):tx.payload();
        auto up=transmit(call,relay->digipeater_path,payload);
        for(auto& sample:up)sample=float(std::clamp(sample*s.volume,-1.,1.));
        events.status(std::string(s.live?"Live":"Simulation")+" · "+std::string(relay->name)+
            " · "+std::to_string(sent+1)+"/"+std::to_string(total)+" · "+
            std::to_string(divider)+"× · simplex");
        // Neither decoder can join the ends of audio separated by our PTT.
        gap();
        if(s.live) {
            if(now()<plan.open)throw Error("Clock moved outside the armed pass. TX disarmed.");
            if(!exchange_fits(plan,now(),exchange-1.))break;
            const double midpoint=up.size()/96000.;
            const auto t=tune(midpoint);
            radio->transmit(t,s.power_percent,up,s.approved,stop,[&]{return tune(midpoint);},[&] {
                // Radio preparation can span seconds. Recheck with the
                // actual clock after VFO and power verification, at PTT.
                const auto key_time=now();
                return exchange_fits(plan,key_time,exchange-1.);
            });
            // Fixed turnaround, never an acknowledgement or an input to
            // retransmission. No outgoing-content cache for echo matching.
            const auto until=execution::Clock::now()+std::chrono::duration<double>(up.size()/48000.+1.2);
            if(!noise)++tx.next;
            while(!stop.stop_requested()&&execution::Clock::now()<until)
                radio_rx(s.echo);
        } else {
            // The relay regenerates the waveform. No packet parser, even
            // for simulation. Alter path bit and flag padding on the return.
            auto down=transmit(call,relay->digipeater_path,payload,{true,18,4});
            // Start inside the visibility interval. Every synthetic
            // outage starts at phase zero, including at initial epoch.
            channel.scenario_time_seconds=17.+sent*exchange+up.size()/48000.;
            auto output=simulate_downlink(down,channel,stop);
            if(stop.stop_requested())break;
            receive(output.samples,true);
            const std::array<float,12000> tail{};
            receive(tail,true);
            if(!noise)++tx.next;
        }
        ++sent;
    }
    if(radio)radio->stop();
    if(stop.stop_requested())return;
    if(s.live&&sent<total) {
        if(noise)throw Error("Pass window closed before the noise transmission.");
        if(train.page)throw Error("Page window closed early. Delivery unconfirmed. No follow-up armed.");
        events.status("Paused · "+std::to_string(sent)+"/"+std::to_string(total)+
            " exchanges sent. Reapprove and Transmit to resume, or Cancel to discard.");
        return;
    }
    if(!noise)tx={};
    events.status(std::string(s.live?"TX playback complete · delivery unconfirmed":
        "Simulation complete")+" · "+std::to_string(sent)+" exchanges · "+
        std::to_string(monitor->stripes_received())+" stripes observed");
}
}
