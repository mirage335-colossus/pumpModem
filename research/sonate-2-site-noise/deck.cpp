// Conditional downlink experiment, no radio I/O. See README for scope and build.
#include "datapump/satellite/gp.hpp"
#include "datapump/satellite/observation_exchange.hpp"
#include "datapump/satellite/path_loss.hpp"
#include "datapump/satellite/station_loss.hpp"
#include "datapump/tunnel/simulation.hpp"
#include "datapump/tunnel/sonate_receiver.hpp"
#include "gui/tunnel/field_search.hpp"
#include "tunnel_regenerated_field.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <numbers>
#include <set>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace datapump;
using namespace datapump::tunnel;
namespace sn = tunnel::sonate;
namespace ui = gui::tunnel_ui;
using regenerated_test::detail::require;
using Path = std::filesystem::path;
constexpr int rate = 48000;
constexpr int first = 1798801514;
constexpr double s9 = -97.1; // dBm, approximate VHF preamp-on signal reference

// Build the original transmitted codeword solely on the source side.
auto original(const Path& root) {
    std::ifstream rows(root/"replay/positions.tsv");
    std::string line;
    std::getline(rows, line);
    sn::Observations analog;
    for (unsigned i=0; i<sn::coordinates; ++i) {
        unsigned pos;
        std::string v;
        require(bool(std::getline(rows, line)) && bool(std::istringstream(line)>>pos>>v)
                && pos==i, "invalid position table");
        if (v!="-") analog.at[i]=std::uint8_t(std::stoul(v));
    }
    auto page=sn::recover(analog, Keys{}, "0", sn::source_count);
    require(page && page->message.utc==1798801510, "archived page missing");
    return sn::encode(page->record);
}

// The list of fields treated as returned is known only on the source side.
auto returns(const Path& root) {
    std::ifstream rows(root/"receiver/fields.tsv");
    std::string line;
    std::set<int> found;
    while (std::getline(rows,line)) {
        std::string name, positions, values;
        int number, utc, correct;
        if (std::istringstream(line)>>name>>number>>utc>>positions>>values>>correct
            && name=="unit-1070" && correct>=3) {
            require(utc==first+4*(number-1) && positions!="quiet","inconsistent schedule");
            found.insert(utc);
        }
    }
    require(found.size()==38,"unexpected reply set");
    return found;
}

// Restrict each capture to the archived RX interval. A quiet key can continue
// a long uninterrupted window. Keep available delayed control audio as well.
struct Window { int begin=3*rate, end=0, dial=0; };
auto windows(const Path& root) {
    std::array<Window,96> result;
    std::ifstream rows(root/"station/pass-1798801510807815-0/capture.tsv");
    std::string line;
    std::getline(rows,line);
    while (std::getline(rows,line)) {
        int seq, dial, gap, offset, n;
        std::string mode;
        double t;
        require(bool(std::istringstream(line)>>seq>>t>>dial>>mode>>gap>>offset>>n)
                && mode=="FM-D", "invalid IC-7100 index");
        const int slot=int((t-first)/4);
        auto& w=result.at(slot);
        const int i=int(std::lround((t-first-4*slot-1)*rate));
        if (i+n>0 && i<3*rate) {
            require(w.end==0 || (!gap && i<=w.end+rate/100), "broken receive interval");
            if (!w.dial) w.dial=dial;
            w.begin=std::min(w.begin,std::max(0,i));
            w.end=std::max(w.end,std::min(3*rate,i+n));
        }
    }
    for (int k=0;k<96;++k) {
        const auto w=result[k];
        const bool active=sn::field_plan(sn::slot_at(first+4*k),sn::Profile::rapid).active;
        require(w.begin<rate*.33 && w.end>=rate*(active?1.56:1.50),"short window");
    }
    return result;
}

int main(int argc,char** argv) try {
    if (argc!=6 && !(argc==7 && std::string_view(argv[6])=="--trace"))
        throw std::runtime_error("usage: deck ARCHIVE if|fm NOISE_DB_RELATIVE_TO_S9 SEED held|ideal|echo [--trace]");
    const Path root=argv[1];
    const bool wide=std::string_view(argv[2])=="if";
    require(wide || std::string_view(argv[2])=="fm","unknown front end");
    const double noise=std::stod(argv[3]);
    const auto seed=std::stoull(argv[4]);
    const bool echo=std::string_view(argv[5])=="echo";
    require(!echo || wide,"echo projection requires IF");
    const bool held=echo || std::string_view(argv[5])=="held";
    require(held || std::string_view(argv[5])=="ideal","unknown tracking model");
    const auto code=original(root);
    const auto mask=returns(root);
    const auto rx_times=windows(root);
    std::ifstream orbit_file(root/"orbit/59112.amsat.kvn");
    const std::string kvn((std::istreambuf_iterator<char>(orbit_file)),{});
    const satellite::Orbit orbit(satellite::parse_gp_kvn(kvn).at(59112));
    const satellite::Site deck{30.510399,-97.677470,0.};
    Mission mission;
    ui::PacketCarrier carrier;
    ui::FieldSearch search;
    const auto* transmitter=relay("sonate-2");
    int requested=0, projected=0;
    if (echo) {
        satellite::Predictions predictions;
        predictions.elements=satellite::parse_gp_kvn(kvn);
        auto exchange=std::make_shared<satellite::ObservationExchange>();
        exchange->publish_imports(predictions,{});
        mission.station(deck);
        mission.receiver(1);
        mission.exchange(exchange);
        mission.reload("absent-tunnel-replay-directory",first-600.);
        require(transmitter && mission.orbit(transmitter->norad),"missing echo orbit");
    }
    sn::PageReceiver rx(Keys{},"0",{},false,{},sn::Profile::rapid);
    // The observer only records candidate decisions. Score their identities
    // against source truth after the receiver has finished all verification.
    struct Pick { sn::Slot slot; std::string stage; unsigned lane, value; bool strong; };
    std::vector<Pick> picks;
    if (argc==7) rx.trace([&picks](sn::Slot s,std::string_view stage,unsigned lane,const sn::Decision& d) {
        if (lane<4 && (d.strong() || stage=="adaptive-character" ||
                       stage=="match-character" || stage=="long-character"))
            picks.push_back({s,std::string(stage),lane,d.value,d.strong()});
    });
    int verified=0, active=0;
    const auto accept=[&](const std::optional<sn::Reception>& r) {
        if (!r || !r->message) return;
        const auto& m=*r->message;
        require(m.utc==1798801510 && std::string(m.bytes.begin(),m.bytes.end())=="ab3pi"
                && !m.authenticated && !m.save_allowed() && !verified,"bad delivery");
        ++verified;
    };
    double low=1e9, high=-1e9;
    double max_slew=0;
    int above=0;
    for (int k=0;k<96;++k) {
        const int key=first+4*k;
        const auto slot=sn::slot_at(key);
        const auto plan=sn::field_plan(slot,sn::Profile::rapid);
        const auto p=orbit.at(key+1.8,deck).value();
        DownlinkConfig c;
        c.front_end=wide?FrontEnd::if12:FrontEnd::fm;
        c.spread=Spread::none;
        c.reply_delay_seconds=0;
        c.seed=seed;
        c.relay_power_dbm=10*std::log10(500.);
        c.noise_density_dbm_hz=s9+noise-10*std::log10(15000.);
        c.loss_db=satellite::path_loss_db(145825000.,p.range_km,p.elevation_deg)
                 +satellite::installed_loss_db(p.elevation_deg);
        c.rf_offset_hz=1070.+2.*k;
        c.rf_drift_hz_s=-2.;
        c.deviation_hz=std::array{1250.,1650.,1875.}[active%3];
        std::vector<float> rf_input(3*rate);
        int on=0;
        c.outage_period_seconds=4;
        c.outage_fraction=1;
        c.scenario_time_seconds=4*k+1;
        if (mask.contains(key)) {
            require(plan.active && plan.count==4,"bad field");
            if (held) {
                // Approximate Doppler by a tangent at the field center.
                // The renderer starts at key +1 s, not at the center.
                const auto hz=[&](double t) {
                    auto look=orbit.at(key+t,deck).value();
                    return -145825000.*look.range_rate_km_s/299792.458;
                };
                const double slope=hz(2.3)-hz(1.3);
                c.rf_offset_hz+=145825000.-rx_times[k].dial+hz(1.8)-.8*slope;
                c.rf_drift_hz_s+=slope;
                max_slew=std::max(max_slew,std::abs(slope));
            }
            std::array<unsigned,4> values{};
            for (int j=0;j<4;++j) values[j]=code[plan.positions[j]];
            const auto bytes=sn::rapid_field(slot.pilot,values);
            const auto frame=regenerated_test::regenerate(bytes,"AB3PI","DP0SNX",
                std::fmod(.137+2.39*active,2*std::numbers::pi));
            // Put payload start near key +1.50 s. The 4 s outage gate turns
            // off RF before and after the regenerated frame, never the noise.
            const int start=rate/2+3200-int(frame.data_sample);
            on=int(frame.audio.size());
            require(start>=0 && start+on<=int(rf_input.size()),"frame outside window");
            std::copy(frame.audio.begin(),frame.audio.end(),rf_input.begin()+start);
            c.outage_fraction=1.-double(on)/(4*rate);
            c.scenario_time_seconds=4*k+4.-(start+on-.5)/rate;
            const double cn=link_budget(c).cn0_db_hz;
            low=std::min(low,cn);
            high=std::max(high,cn);
            above+=cn>=27;
        }
        active+=plan.active;
        auto out=simulate_downlink(rf_input,c);
        require(out.telemetry.outage_samples==rf_input.size()-on,"wrong RF gate");
        // The renderer normalizes the desired carrier. Undo that scaling so
        // the ADC sees a fixed noise level through the pass. Apply headroom.
        const double gain=wide ? .003*std::pow(10.,(out.telemetry.budget.cn0_db_hz-27)/20) : .02;
        const auto w=rx_times[k];
        for (int i=w.begin;i<w.end;++i) {
            out.samples[i]*=gain;
            require(std::abs(out.samples[i])<1,"ADC overflow");
        }
        sn::PageReceiver::AlternateProjection alternate;
        if (echo) alternate=[&](double t,std::size_t n) {
            ++requested;
            auto result=search.project(t,n,false,[&](double at) {
                return doppler_tuning(*transmitter,orbit.at(at,deck).value().range_rate_km_s).downlink_hz;
            });
            projected+=!result.empty();
            return result;
        };
        for (int i=w.begin;i<w.end;i+=960) {
            const double t=key+1.+double(i)/rate;
            const auto pcm=std::span(out.samples).subspan(i,std::min(960,w.end-i));
            if (echo) {
                carrier.consume_if(mission,*transmitter,t,w.dial,pcm,i==w.begin,false,
                                   ui::PacketCarrierPurpose::echo);
                search.capture(t,w.dial,pcm,carrier.last_measurement());
            }
            accept(rx.consume(t,pcm,i==w.begin,wide?sn::Input::if12:sn::Input::fm,alternate));
        }
    }
    accept(rx.finish_pass());
    require(active==64,"wrong active count");
    for (const auto& pick:picks) {
        const auto plan=sn::field_plan(pick.slot,sn::Profile::rapid);
        if (!plan.active) continue;
        const auto pos=plan.positions.at(pick.lane);
        std::cerr<<pick.stage<<' '<<1+(int(pick.slot.utc)-first)/4<<' '<<pos<<' '
                 <<pick.strong<<' '<<mask.contains(int(pick.slot.utc))<<' '
                 <<(pick.value==code[pos])<<'\n';
    }
    std::cout<<argv[5]<<' '<<argv[2]<<' '<<noise<<' '<<seed<<" slew "<<max_slew
             <<" projections "<<projected<<'/'<<requested
             <<" cn0 "<<low<<' '<<high<<" above27 "<<above
             <<" strong "<<rx.last_pass_strong()<<" verified "<<verified<<'\n';
} catch (const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
