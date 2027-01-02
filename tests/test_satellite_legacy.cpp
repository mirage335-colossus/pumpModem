#include "../src/gui/legacy/satellite_panel.hpp"
#include "../src/gui/prediction_manager.hpp"
#include "../src/gui/tunnel/controller.hpp"
#include "../src/gui/legacy/ft_region.hpp"
#include "../src/gui/satellite_ft_activity.hpp"
#include "../src/gui/satellite_power.hpp"
#include "../src/gui/legacy/ft_scan.hpp"
#include "../src/gui/satellite_clock_evidence.hpp"
#include "../src/gui/matrix/satellite_panel.hpp"
#include "fixture_satellite_radio.hpp"
#include "datapump/satellite/beacon_history.hpp"
#include "datapump/satellite/geoid.hpp"
#include "datapump/satellite/illumination.hpp"
#include "datapump/satellite/ao73.hpp"
#include "datapump/satellite/observed.hpp"
#include "datapump/satellite/qo100_bandplan.hpp"
#include "datapump/satellite/station_time.hpp"
#include "datapump/satellite/terrain.hpp"
#include "datapump/satellite/uplink.hpp"
#include "datapump/virtual_radio/station.hpp"
#include "datapump/tunnel/mission.hpp"
#include "datapump/legacy/ftx.hpp"
#include "datapump/modem.hpp"
#include "datapump/resampler.hpp"
#include "../src/satellite/analytic.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <limits>
#include <numbers>
#include <random>
#include <ranges>
#include <set>
#include <stdexcept>
#include <thread>
using namespace datapump;
using namespace datapump::satellite;
using namespace datapump::gui;
using namespace std::chrono_literals;
using F=ui::Field;
namespace {
void check(bool ok,std::string msg) {if(!ok)throw std::runtime_error(msg);}
std::size_t index_of(int id) {
    auto rows=catalog();
    const auto it=std::ranges::find(rows,id,&Mode::norad);
    check(it!=rows.end(),"missing catalog row");
    return it-rows.begin();
}
const Mode& mode(int id){return catalog()[index_of(id)];}

// Reconstruct the received audio from the actual real transmitter samples.
// The uplink and downlink each receive the Doppler factor independently.
// A .25 s held dial models the old GUI polling strategy for comparison.
bool decode_jo97(const Orbit& orbit,Site site,double start,double up,double dial,
                 const legacy::Config& config,std::span<const double> knots,int hold_ms,
                 const std::string& message,const std::filesystem::path& output,int latency_ms=0) {
    constexpr double c=299792.458, tau=2*std::numbers::pi, fs=8000.;
    const auto q_at=[&](double t) {
        const auto p=orbit.at(start+t+.001*latency_ms,site);
        check(p.has_value(),"JO-97 replay geometry");
        return 1-p->range_rate_km_s/c;
    };
    legacy::Transmitter tx(config,message,{},knots);
    std::vector<float> source(40320);
    std::size_t count=0;
    while(count<source.size()) {
        const auto n=tx.read(std::span(source).subspan(count,std::min<std::size_t>(113,source.size()-count)));
        check(n>0,"short FT4 replay");count+=n;
    }
    // Compute geometry independently on a 50 ms grid, interpolating only
    // the slowly varying range rate. The RF relation below uses both legs.
    std::vector<double> q;
    for(int i=0;i<=102;++i)q.push_back(q_at(i*.05));
    std::vector<float> pcm(8*8000);
    std::mt19937 rng(1907);
    std::normal_distribution<float> noise(0,.1f);
    for(auto& x:pcm)x=noise(rng);
    satellite::detail::Analytic analytic;
    std::complex<float> z;
    double phase=0, held_dial=0;
    for(std::size_t n=0;n<source.size()+62;++n) {
        const float x=n>=31&&n<source.size()+31?source[n-31]:0.f;
        if(!analytic.push(x,z))continue;
        const auto k=static_cast<std::ptrdiff_t>(n)-62;
        if(k<0||k>=static_cast<std::ptrdiff_t>(source.size()))continue;
        const double t=k/fs, grid=t/.05;
        const auto i=static_cast<std::size_t>(grid);
        const double factor=q[i]+(q[i+1]-q[i])*(grid-i);
        if(hold_ms&&k%(8*hold_ms)==0)held_dial=up/q_at(t)+config.carrier_hz;
        const double actual_dial=hold_ms?std::round(held_dial):dial;
        // LSB subtracts the audio from the dial. The inverting relay
        // subtracts its input from the frequency sum. After the downlink
        // factor, center the receiver on the desired 1500 Hz audio.
        // The q^2 factor on audio differs from unity by < 0.0001 here.
        const double shift=1500+up*factor-actual_dial*factor*factor+
                           config.carrier_hz*(factor*factor-1);
        const std::size_t slot_start=3616+8*latency_ms;
        pcm[slot_start+static_cast<std::size_t>(k)]+=.04f*std::imag(z*std::polar(1.f,float(phase)));
        phase=std::remainder(phase+tau*shift/fs,tau);
    }
    bool found=false;
    legacy::FtxBrowser rx(true,[&](legacy::Config,std::string_view text) {
        if(text==message)found=true;
    });
    rx.push(pcm);
    if(!output.empty()) {
        const auto dir=output/(hold_ms==250?"stepped":hold_ms?"half-second":latency_ms?"delayed":"continuous");
        std::filesystem::create_directories(dir);
        std::ofstream out(dir/(start<1797950000.?"261222_041800.wav":"261222_154500.wav"),std::ios::binary);
        audio::Resampler convert(8000,12000);
        std::vector<float> wave(90000);
        const auto progress=convert.process(std::span(pcm).first(60000),wave,true);
        check(progress.consumed==60000&&progress.produced==wave.size(),"FT replay conversion");
        modem::write_wav(out,wave,12000);
        check(bool(out),"FT replay write");
    }
    return found;
}

void test_ft_uplink_trajectory(const std::filesystem::path& output={}) {
    constexpr double c=299792.458;
    const Site site{30.503322,-97.801092,250.901206772376};
    const auto& jo=mode(43803);
    const Orbit historical("1 43803U 18099AX  26354.41881063  .00007959  00000-0  20451-3 0  9991",
                          "2 43803  97.3908  58.4078 0004220 336.2762  23.8289 15.39557772442222");
    const Orbit current("1 43803U 18099AX  26355.91370681  .00007535  00000-0  19361-3 0  9994",
                        "2 43803  97.3906  59.9165 0004109 329.7900  30.3108 15.39579880442452");
    // Recorded low-elevation 15:45 attempt and earlier high pass near 04:18.
    for(const auto& [orbit,slot]:{std::pair{&current,1797954300.},std::pair{&historical,1797913080.}}) {
        for(const auto profile:{legacy::Mode::ft4,legacy::Mode::ft8}) {
            const bool high=orbit==&historical;
            const legacy::Config config{profile,high?1480.:1552.};
            auto p=orbit->at(slot,site);
            check(p.has_value(),"JO-97 trajectory fixture");
            p->range_rate_km_s=0;
            const auto nominal=legacy_ui::radio_plan(jo, *p, profile==legacy::Mode::ft4?"ft4":"ft8", config, high?std::optional(0.):std::nullopt, satellite::TxPower{});
            check(nominal&&nominal->tx_lsb&&!nominal->receive_only,"JO-97 nominal split");
            const double begin=slot+(profile==legacy::Mode::ft4?.452:.5);
            const double duration=profile==legacy::Mode::ft4?5.04:12.64;
            const auto flight=legacy_ui::ft_uplink(*orbit,site,{},*nominal,config,begin);
            if(!flight) {
                check(profile==legacy::Mode::ft8&&orbit==&historical,"missing usable JO-97 trajectory");
                continue;
            }
            check(flight->dial_hz==std::round(flight->dial_hz)&&flight->tone_hz.size()>=2&&
                  flight->tone_hz.size()<=513,"invalid frozen LSB dial or trajectory");
            const double uplink=nominal->tx_dial_hz-config.carrier_hz;
            check(std::abs(uplink-(high?435116520.:435117648.))<.001,"JO-97 recorded uplink mismatch");
            const auto& tone=flight->tone_hz;
            for(int n=0;n<=100;++n) {
                const double fraction=n/100.;
                const auto sample=orbit->at(begin+duration*fraction,site);
                check(sample.has_value(),"missing trajectory sample");
                const double q=1-sample->range_rate_km_s/c;
                const double x=fraction*(tone.size()-1);
                const auto i=std::min(static_cast<std::size_t>(x),tone.size()-2);
                const double audio=tone[i]+(tone[i+1]-tone[i])*(x-i);
                const double received_up=(flight->dial_hz-audio)*q;
                const double received_down=(jo.uplink_hz+jo.downlink_hz-received_up);
                check(audio>=400&&audio+(profile==legacy::Mode::ft4?84.:50.)<=2600.&&
                      std::abs(received_up-uplink)<.01&&
                      std::abs(received_down-(high?145858480.:145857352.))<.01,
                      "JO-97 inversion or continuous uplink error");
            }
            if(profile==legacy::Mode::ft4) {
                const std::string text=high?"CQ AB3PI EM10":"WV8T AB3PI EM10";
                check(decode_jo97(*orbit,site,begin,uplink,flight->dial_hz,config,tone,0,text,output),
                      "native decoder lost continuously corrected JO-97 FT4");
                // Shift both the burst and actual geometry relative to the
                // reserved time. These are stress cases, not measured delays.
                check(decode_jo97(*orbit,site,begin,uplink,flight->dial_hz,config,tone,0,text,output,100),
                      "native decoder lost JO-97 FT4 with 100 ms output latency");
                const auto stepped=[&](int ms){
                    return decode_jo97(*orbit,site,begin,uplink,flight->dial_hz,config,{},ms,text,output);
                };
                std::cout<<(high?"04:18":"15:45")<<" LSB "<<std::llround(flight->dial_hz)<<" Hz, "
                         <<tone.front()<<" to "<<tone.back()<<" Hz, continuous 1, delayed 1, "
                         <<"250 ms "<<stepped(250)<<", 500 ms "<<stepped(500)<<'\n';
            }
        }
    }
    // The RS-44 calibrated sum remains part of the nominal split.
    const auto elements=builtin_elements().at(44909);
    const Orbit rs(elements.line1,elements.line2);
    auto p=rs.at(1797954300.,site);
    check(p.has_value(),"RS-44 trajectory fixture");p->range_rate_km_s=0;
    const legacy::Config config{legacy::Mode::ft4,1500};
    const auto nominal=legacy_ui::radio_plan(mode(44909), *p, "ft4", config, {}, satellite::TxPower{});
    check(nominal.has_value(),"RS-44 nominal split");
    const auto trajectory=legacy_ui::ft_uplink(rs,site,{},*nominal,config,1797954300.452);
    check(trajectory.has_value(),"RS-44 trajectory");
    const double q=1-rs.at(1797954300.452,site)->range_rate_km_s/c;
    check(std::abs((trajectory->dial_hz-trajectory->tone_hz.front())*q-145990600.)<.001,
          "RS-44 calibrated sum lost before Doppler compensation");
    const auto expired=Adjustment{2.,0.,1797954302.-Adjustment::lifetime};
    check(!legacy_ui::ft_uplink(rs,site,expired,*nominal,config,1797954300.452),
          "a trajectory crossed an expiring local correction");
    // A near-zenith JO-97 FT8 sweep can be wider than the available
    // voice filter. Do not truncate it or precompensate only part of it.
    const auto zenith=historical.at(1797913080.,site);
    const Site overhead{zenith->latitude_deg,zenith->longitude_deg};
    const legacy::Config ft8{legacy::Mode::ft8,1500};
    const auto split=legacy_ui::radio_plan(jo, *p, "ft8", ft8, {}, satellite::TxPower{});
    check(split&&!legacy_ui::ft_uplink(historical,overhead,{},*split,ft8,1797913073.),
          "a too-wide FT8 sweep would be clipped");
}
void test_fm_power() {
    const legacy::Config cw{legacy::Mode::morse,700};
    using legacy_ui::radio_plan;
    Position p{0,0,600,0,20,700,0};
    for(int id:{25544,27607}) {
        const auto& m=mode(id);
        auto watts=[&](double range,double gain,double limit,std::string_view op="fm") {
            p.range_km=range;
            const auto selected=limit==40.?satellite::TxPower{}:satellite::TxPower{limit};
            auto plan=radio_plan(m,p,op,cw,{},selected,gain);
            check(plan&&plan->profile==RigProfile::fm_voice&&plan->tx_power_watts,
                  "missing FM power plan");
            return *plan->tx_power_watts;
        };
        for(double range:{300.,700.,840.,1000.,1500.})for(double gain:{-10.,0.,10.,40.})
            check(std::abs(watts(range,gain,40)-50)<1e-8,"FM Auto must use flat 50 W PEP");
        check(std::abs(watts(700,40,0.5)-0.5)<1e-8,"FM manual low power");
        check(std::abs(watts(1000,0,4)-4)<1e-8&&
              std::abs(watts(1000,0,0.5)-0.5)<1e-8&&
              std::abs(watts(1000,0,0.002)-0.002)<1e-8,"FM operator ceilings");
        if(id==27607)
            check(std::abs(watts(840,0,40,"so50-tone")-watts(840,0,40))<1e-8,
                  "SO-50 activation tone power differs from voice");
        const auto maintenance=radio_plan(m, p, "maintain", cw, {}, satellite::TxPower{});
        check(maintenance&&maintenance->receive_only&&!maintenance->tx_power_watts&&
              maintenance->tx_dial_hz==0,
              "FM satellite prediction maintenance produced an uplink");
        p.range_km=0;
        check(radio_plan(m, p, "fm", cw, {}, satellite::TxPower{}, 0).has_value(),"FM power must not depend on modeled range");
        p.range_km=700;
        check(radio_plan(m, p, "fm", cw, {}, satellite::TxPower{}, std::numeric_limits<double>::quiet_NaN()).has_value(),
              "antenna gain must not restrict automatic power");
    }
    const auto& so131=mode(101101);
    const auto monitor=radio_plan(so131, p, "fm", cw, {}, satellite::TxPower{});
    const auto maintenance=radio_plan(so131, p, "maintain", cw, {}, satellite::TxPower{});
    check(so131.fm_only&&so131.receive_only()&&so131.uplink_hz>0&&monitor&&
          monitor->receive_only&&!monitor->tx_power_watts&&monitor->tx_dial_hz==0&&
          monitor->profile==RigProfile::fm_voice&&maintenance&&maintenance->receive_only&&
          !maintenance->tx_power_watts&&maintenance->tx_dial_hz==0,
          "SO-131 catalog uplink accidentally enabled a Legacy transmit plan");
    check(!radio_plan(so131, p, "data", cw, {}, satellite::TxPower{})&&!radio_plan(so131, p, "ssb", cw, {}, satellite::TxPower{}),
          "SO-131 Matrix-specific modes leaked into Legacy operation");
}

void test_dials() {
    legacy::Config ft{legacy::Mode::ft8,1500},cw{legacy::Mode::morse,700};
    using legacy_ui::radio_plan;
    for(double rate:{-6.,0.,5.}) {
        const Position p{0,0,600,0,20,2200,rate};
        const double q=1-rate/299792.458;
        for(int id:{44909,43803,39444,44881}) {
            const auto& m=mode(id);
            const auto* preset=legacy::satellite_frequency(id,ft.mode);
            auto plan=radio_plan(m, p, "ft8", ft, 125, satellite::TxPower{1});
            check(preset&&plan&&plan->tx_lsb&&plan->tx_power_watts&&*plan->tx_power_watts<=1,"FT8 plan");
            const double rf=preset->dial_hz+1500+125;
            check(std::abs((plan->rx_dial_hz+1500)/q-rf)<0.001,"corrected USB receiver dial");
            check(std::abs((plan->tx_dial_hz-1500)*q-(m.uplink_hz+m.downlink_hz-rf))<0.001,"inverted uplink");
            check(plan->profile==RigProfile::data&&plan->wide_rx,"FT8 needs wide USB data reception");
        }
        for(const auto& m:catalog())if(m.norad==7530||m.norad==24278) {
            for(const auto profile:{legacy::Mode::ft4,legacy::Mode::ft8}) {
                const auto op=profile==legacy::Mode::ft4?"ft4":"ft8";
                const auto plan=radio_plan(m, p, op, {profile,1500}, 0, satellite::TxPower{});
                check(plan&&plan->receive_only&&plan->wide_rx&&!plan->tx_power_watts&&plan->tx_dial_hz==0&&
                      std::abs((plan->rx_dial_hz+1500)/q-m.downlink_hz+500)<.001,
                      "proposed receive-only search window or Doppler dial "+std::string(m.name));
            }
        }
        const auto& rs=mode(44909);
        for(const auto profile:{legacy::Mode::ft4,legacy::Mode::ft8}) {
            const auto op=profile==legacy::Mode::ft4?"ft4":"ft8";
            const auto fallback=radio_plan(rs, p, op, {profile,1500}, {}, satellite::TxPower{}, 0, {{},50000.});
            check(fallback&&fallback->receive_only&&fallback->wide_rx&&
                  !fallback->tx_power_watts&&fallback->tx_dial_hz==0,
                  "FT receive fallback must retain wide RX without arming TX");
        }
        const auto voice_plan=radio_plan(rs, p, "ssb", cw, 0, satellite::TxPower{1});
        const auto data_plan=radio_plan(rs, p, "data", cw, 0, satellite::TxPower{1});
        check(voice_plan&&!voice_plan->wide_rx&&data_plan&&!data_plan->wide_rx,
              "FT filter selection must not change voice or Morse");
        for(const auto operation:{"voice","ssb","ft8"}) {
            const auto standard=radio_plan(rs, p, operation, ft, 500., satellite::TxPower{1});
            const auto borrowed=radio_plan(rs, p, operation, ft, 500., satellite::TxPower{1}, 0, {}, {}, {}, true);
            check(standard&&borrowed&&borrowed->profile==RigProfile::data&&!borrowed->receive_only&&
                  borrowed->tx_dial_hz==standard->tx_dial_hz&&borrowed->rx_dial_hz==standard->rx_dial_hz&&
                  borrowed->tx_power_watts==standard->tx_power_watts,
                  "Borrowing a Legacy voice/FT split changed its frequency or missed DATA mode");
        }
        const auto borrowed_fo=radio_plan(mode(24278), p, "voice", cw, {}, satellite::TxPower{1}, 0, {}, {}, {}, true);
        const auto borrowed_fm=radio_plan(mode(27607), p, "so50-tone", cw, {}, satellite::TxPower{1}, 0, {}, {}, {}, true);
        check(borrowed_fo&&borrowed_fo->receive_only&&borrowed_fm&&
              borrowed_fm->profile==RigProfile::fm_voice&&borrowed_fm->tone_tenths_hz==670,
              "Borrowed audio inherited a Morse exemption or converted an FM repeater to data");
        for(auto profile:{legacy::Mode::ft4,legacy::Mode::ft8}) {
            const auto op=profile==legacy::Mode::ft4?"ft4":"ft8";
            // The measured 145.991310 MHz uplink should now arrive close to
            // the same audio cursor, with no offset entering Doppler twice.
            for(double audio:{790.,1500.,1690.}) {
                const legacy::Config c{profile,audio};
                const auto automatic=radio_plan(rs, p, op, c, std::nullopt, satellite::TxPower{1});
                const auto manual=radio_plan(rs, p, op, c, -1700, satellite::TxPower{1});
                const auto nominal=radio_plan(rs, p, op, c, 0, satellite::TxPower{1});
                check(automatic&&manual&&nominal&&automatic->wide_rx&&manual->wide_rx&&nominal->wide_rx&&
                      automatic->tx_lsb&&!automatic->receive_only&&
                      std::abs((automatic->rx_dial_hz+audio)/q-(435610300+audio))<.001&&
                      std::abs((automatic->tx_dial_hz-audio)*q-(145992100-audio))<.001&&
                      automatic->rx_dial_hz==manual->rx_dial_hz&&
                      std::abs((manual->tx_dial_hz-audio)*q-(145994700-audio))<.001&&
                      std::abs((nominal->tx_dial_hz-audio)*q-(145993000-audio))<.001,
                      "RS-44 automatic translation or manual FT pairing");
                const auto jo=radio_plan(mode(43803), p, op, c, std::nullopt, satellite::TxPower{1});
                check(jo&&std::abs((jo->rx_dial_hz+audio)/q-(145855800+audio))<.001&&
                      std::abs((jo->tx_dial_hz-audio)*q-(435119200-audio))<.001,
                      "RS-44 offset leaked into JO-97");
                const auto measured=radio_plan(mode(43803), p, op, c, {}, satellite::TxPower{1}, 0, {{},250});
                const auto other=radio_plan(rs, p, op, c, {}, satellite::TxPower{1});
                const auto outside=radio_plan(mode(43803), p, op, c, {}, satellite::TxPower{1}, 0, {{},5000});
                check(measured&&measured->rx_dial_hz==jo->rx_dial_hz&&
                      std::abs((measured->tx_dial_hz-jo->tx_dial_hz)*q-250)<.001&&
                      other&&other->tx_dial_hz==automatic->tx_dial_hz&&
                      outside&&outside->receive_only&&outside->rx_dial_hz==jo->rx_dial_hz,
                      "JO-97 TX trim changed RX, another relay or crossed the transponder edge");
            }
        }
        const auto rs_beacon=radio_plan(rs, p, "beacon", cw, std::nullopt, satellite::TxPower{0});
        const auto nominal_beacon=radio_plan(rs, p, "beacon", cw, 0, satellite::TxPower{0});
        check(rs_beacon&&nominal_beacon&&rs_beacon->receive_only&&rs_beacon->tx_dial_hz==0&&
              std::abs((rs_beacon->rx_dial_hz+700)/q-435602400)<.001&&
              std::abs((nominal_beacon->rx_dial_hz+700)/q-435605000)<.001,
              "RS-44 beacon correction or manual zero");
        const auto& to=mode(44881);
        const auto primary=radio_plan(to, p, "beacon", cw, {}, satellite::TxPower{0}, 0, {}, 3000.);
        const auto auxiliary=radio_plan(to, p, "beacon", cw, {}, satellite::TxPower{0}, 0, {}, 3030.);
        const auto telemetry=radio_plan(to, p, "beacon", cw, -20000, satellite::TxPower{0}, 0, {}, 3000.);
        const auto fixed=radio_plan(to, p, "beacon", cw, 123, satellite::TxPower{0}, 0, {}, 3030.);
        check(primary&&auxiliary&&fixed&&primary->receive_only&&auxiliary->receive_only&&
              primary->tx_dial_hz==0&&auxiliary->tx_dial_hz==0&&
              std::abs((primary->rx_dial_hz+700)/q-to.beacon_hz)<.001&&
              std::abs((auxiliary->rx_dial_hz+1550)/q-to.auxiliary_beacon_hz)<.001&&
              !primary->wide_rx&&auxiliary->wide_rx&&telemetry&&telemetry->wide_rx&&
              telemetry->rx_dial_hz==auxiliary->rx_dial_hz&&
              std::abs((fixed->rx_dial_hz+700)/q-to.beacon_hz-123)<.001&&
              !direct_carrier(to),"TO-108 alternating telemetry or manual primary search");
        check(!radio_plan(rs, p, "ft4", {legacy::Mode::ft4,58000}, std::nullopt, satellite::TxPower{1}),
              "translated uplink outside the catalog passband");
        const auto full=radio_plan(rs, p, "ft8", ft, 0, satellite::TxPower{});
        const auto limit=radio_plan(rs, p, "ft8", ft, 0, satellite::TxPower{4});
        const auto beam=radio_plan(rs, p, "ft8", ft, 0, satellite::TxPower{}, 15);
        const auto capped=radio_plan(rs, p, "ft8", ft, 0, satellite::TxPower{1}, 15);
        check(beam&&beam->tx_power_watts&&full&&beam->tx_power_watts==full->tx_power_watts&&
              capped&&capped->tx_power_watts==1&&full&&full->tx_dial_hz==beam->tx_dial_hz&&
              full->rx_dial_hz==beam->rx_dial_hz,"antenna gain must not adjust station drive");
        check(full&&full->tx_power_watts==30&&limit&&limit->tx_power_watts==4&&
              full->rx_dial_hz==limit->rx_dial_hz&&full->tx_dial_hz==limit->tx_dial_hz,
              "Auto elevation PEP or the 4 W option changed the RS-44 split");
        const auto original=radio_plan(rs, p, "data", cw, 0, satellite::TxPower{1});
        const auto moved=radio_plan(rs, p, "data", {legacy::Mode::morse,1200}, 0, satellite::TxPower{1});
        check(original&&moved&&std::abs(moved->rx_dial_hz-original->rx_dial_hz)<.02&&
              std::abs((moved->tx_dial_hz-1200)*q-rs.uplink_hz+500)<.001,
              "waterfall click must select the received CW signal without shifting it away");
        Position close=p;close.range_km=100;
        const auto floor=radio_plan(rs, close, "ft8", ft, 0, satellite::TxPower{});
        check(floor&&floor->tx_power_watts==30,"VHF Auto power follows the 15°–30° region");
        check(radio_plan(rs, close, "ssb", cw, 0, satellite::TxPower{1}).has_value(),
              "operator-selected low PEP was rejected by a modeled power floor");
        const auto low=radio_plan(rs,close,"ft8",ft,0,satellite::TxPower{.5});
        check(low&&low->tx_power_watts==.5&&!low->receive_only,"fixed 500 mW option was not applied directly");
        const auto a=radio_plan(mode(7530), p, "ssb", ft, -300, satellite::TxPower{1});
        check(a&&!a->tx_lsb&&a->profile==RigProfile::ssb_voice&&
              std::abs((a->tx_dial_hz+1500)*q-145899700)<.001,"non-inverting AO-7 A");
        const auto split_a=radio_plan(mode(7530),p,"ssb",ft,-300,satellite::TxPower{1},0,
            {},{},{},true,false,145900250.);
        check(split_a&&!split_a->receive_only&&!split_a->tx_lsb&&split_a->profile==RigProfile::data&&
              split_a->rx_dial_hz==a->rx_dial_hz&&std::abs((split_a->tx_dial_hz+1500)*q-145900250)<.001,
              "borrowed AO-7 A audio lost independent, non-inverting tuning");
        for(int id:{27607,25544}) {
            const auto fm=radio_plan(mode(id), p, "voice", cw, 0, satellite::TxPower{1});
            const auto arm=radio_plan(mode(id), p, "so50-tone", cw, 0, satellite::TxPower{1});
            if(id==27607)
                check(arm&&fm&&arm->tone_tenths_hz==744&&arm->profile==RigProfile::fm_voice&&
                      arm->tx_dial_hz==fm->tx_dial_hz&&arm->rx_dial_hz==fm->rx_dial_hz,
                      "SO-50 manual timer tone or dial");
            else check(!arm,"SO-50 timer inherited by ISS");
            check(fm&&fm->profile==RigProfile::fm_voice&&fm->tone_tenths_hz==670&&
                std::abs(fm->rx_dial_hz/q-mode(id).downlink_hz)<.001&&
                std::abs(fm->tx_dial_hz*q-(id==27607?145850000:145990000))<.001,"FM voice Doppler");
            check(!radio_plan(mode(id), p, "data", cw, 0, satellite::TxPower{1})&&mode(id).receive_only(),"no FM data or Matrix change");
        }
        check(!radio_plan(mode(43700), p, "ft8", ft, 0, satellite::TxPower{1}),"no direct microwave tuning");
        check(!radio_plan(mode(43803), p, "ft8", ft, -5000, satellite::TxPower{1}),"outside transponder");
        // The 1% choice evaluates to zero on an RX-only catalog row.
        const auto beacon=radio_plan(mode(62391), p, "beacon", cw, 290, satellite::TxPower{0});
        check(beacon&&beacon->receive_only&&std::abs((beacon->rx_dial_hz+700)/q-436925290)<.001,"beacon adjustment");
        for(const auto id:{43803,39444}) {
            const auto& relay=mode(id);
            const auto t=radio_plan(relay, p, "beacon", cw, {}, satellite::TxPower{0}, 0, {}, 3030.);
            check(t&&t->receive_only&&!t->tx_power_watts&&!direct_carrier(relay)&&
                  std::abs((t->rx_dial_hz+1550)/q-(id==43803?145840000.:145935000.))<.001,
                  "telemetry center, direct reference or split");
        }
        const auto fo=radio_plan(mode(24278), p, "data", cw, 0, satellite::TxPower{1});
        check(fo&&!fo->receive_only&&radio_plan(mode(24278), p, "data", ft, 0, satellite::TxPower{1})->receive_only,"FO-29 CW");
    }
}
void test_frequency_trims() {
    using legacy_ui::radio_plan;
    const Position p{0,0,600,0,20,2200,-4.};
    const double q=1-p.range_rate_km_s/299792.458;
    const legacy::Config psk{legacy::Mode::bpsk31,1500};
    const auto& ao73=mode(39444);
    const auto cold=radio_plan(ao73, p, "data", psk, {}, satellite::TxPower{}, 0, {{},15000.});
    const auto wrong=radio_plan(ao73, p, "data", psk, {}, satellite::TxPower{}, 0, {{},-15000.});
    check(cold&&!cold->receive_only&&wrong&&wrong->receive_only&&
          std::abs((cold->tx_dial_hz-1500.)*q-ao73.uplink_hz-15000.)<.001&&
          cold->rx_dial_hz==wrong->rx_dial_hz,"cold AO-73 input correction or sign");
    for(const auto& m:catalog()) {
        if(m.geostationary()||m.receive_only())continue;
        for(const auto op:{"ssb","data"})for(const auto cfg:{psk,legacy::Config{legacy::Mode::morse,700}}) {
            if(m.norad==24278&&std::string_view(op)=="data"&&cfg.mode!=legacy::Mode::morse)continue;
            const auto base=radio_plan(m, p, op, cfg, {}, satellite::TxPower{});
            const auto rx=radio_plan(m, p, op, cfg, {}, satellite::TxPower{}, 0, {350.,0});
            const auto tx=radio_plan(m, p, op, cfg, {}, satellite::TxPower{}, 0, {{},-250.});
            check(base&&rx&&tx&&!base->receive_only&&!rx->receive_only&&!tx->receive_only,
                  "linear mode lost its split");
            const double reference=m.norad==44909?-2600.:0.;
            check(std::abs((rx->rx_dial_hz-base->rx_dial_hz)/q-(350.-reference))<.001&&
                  std::abs(rx->tx_dial_hz-base->tx_dial_hz)<.001&&
                  std::abs(tx->rx_dial_hz-base->rx_dial_hz)<.001&&
                  std::abs((tx->tx_dial_hz-base->tx_dial_hz)*q+250.)<.001,
                  "RX/TX trim coupled or incorrect sideband");
        }
    }
    for(const auto profile:{legacy::Mode::ft4,legacy::Mode::ft8}) {
        const auto op=profile==legacy::Mode::ft4?"ft4":"ft8";
        const auto& rs=mode(44909);
        const legacy::Config cfg{profile,1500};
        const auto base=radio_plan(rs, p, op, cfg, {}, satellite::TxPower{});
        const auto trim=radio_plan(rs, p, op, cfg, {}, satellite::TxPower{}, 0, {-1900.,125.});
        const auto manual=radio_plan(rs, p, op, cfg, 0., satellite::TxPower{});
        const auto manual_trim=radio_plan(rs, p, op, cfg, 0., satellite::TxPower{}, 0, {-1900.,125.});
        check(base&&trim&&manual&&manual_trim&&
              std::abs((trim->rx_dial_hz-base->rx_dial_hz)/q-700.)<.001&&
              std::abs((trim->tx_dial_hz-base->tx_dial_hz)*q-125.)<.001&&
              std::abs((manual_trim->rx_dial_hz-manual->rx_dial_hz)/q+1900.)<.001&&
              std::abs((manual_trim->tx_dial_hz-manual->tx_dial_hz)*q-125.)<.001,
              "FT reference or manual trim applied twice");
    }
    FrequencyTrims trims;
    const auto modes=catalog();
    const auto a=std::ranges::find_if(modes,[](const auto& m){return m.norad==7530&&!m.inverting;});
    const auto b=std::ranges::find_if(modes,[](const auto& m){return m.norad==7530&&m.inverting;});
    check(a!=modes.end()&&b!=modes.end(),"AO-7 modes missing");
    trims.set(*a,{-1900.,125.});
    check(trims.get(*b)==FrequencyTrim{}&&trims.get(*a)==FrequencyTrim{-1900.,125.},
          "AO-7 mode calibration leaked");
    trims.set(*a,{});
    check(trims.get(*a)==FrequencyTrim{},"clearing calibration failed");
    check(!radio_plan(mode(43803), p, "ssb", psk, {}, satellite::TxPower{}, 0, {{},std::numeric_limits<double>::quiet_NaN()}),
          "nonfinite trim accepted");
}
void test_converted_station() {
    using legacy_ui::radio_plan;
    using M=legacy::Mode;
    const auto& m=mode(43700);
    const auto elements=builtin_elements().at(m.norad);
    const Orbit orbit(elements.line1,elements.line2);
    const Site site{51.50,-.12};
    const double start=orbit.epoch_utc();
    const auto at=orbit.at(start,site);
    check(at&&at->elevation_deg>10&&!direct_carrier(m),"QO-100 visible London fixture or ground-fed beacon");
    const legacy_ui::GeoConverters chain{10050e6,2256e6,10.,true};
    const legacy::Config ft{M::ft4,1500};
    for(const double rate:{-.5,0.,.25}) {
        Position p=*at;p.range_rate_km_s=rate;
        const auto q=1-rate/299792.458;
        for(auto config:{ft,legacy::Config{M::ft8,1500},legacy::Config{M::morse,700},
                         legacy::Config{M::bpsk31,1500},legacy::Config{M::morse,1500}}) {
            const bool voice=config.mode==M::morse&&config.carrier_hz==1500;
            const auto op=voice?"ssb":config.mode==M::ft4?"ft4":config.mode==M::ft8?"ft8":"data";
            const double down=voice?10489700000.:legacy::is_ft(config.mode)?10489541500.:
                config.mode==M::morse?10489520000.:10489600000.;
            const auto split=radio_plan(m, p, op, config, 0, satellite::TxPower{1}, 42, {{75.},-125.}, start, chain);
            check(split&&split->receive_only&&!split->tx_dial_hz&&!split->tx_power_watts&&
                  split->profile==(voice?RigProfile::ssb_voice:RigProfile::data)&&
                  std::abs((split->rx_dial_hz+chain.rx_lo_hz+config.carrier_hz)/q-down-75.)<.001,
                  "QO-100 must remain receive-only on the IC-7100 path");
        }
        for(const auto& incomplete:{legacy_ui::GeoConverters{chain.rx_lo_hz,0.,{},true},
                                   legacy_ui::GeoConverters{chain.rx_lo_hz,chain.tx_lo_hz,{},true},
                                   legacy_ui::GeoConverters{chain.rx_lo_hz,chain.tx_lo_hz,10.,false}}) {
            const auto rx=radio_plan(m, p, "ft4", ft, {}, satellite::TxPower{1}, 0, {}, start, incomplete);
            check(rx&&rx->receive_only&&!rx->tx_dial_hz&&!rx->tx_power_watts,"incomplete GEO chain armed");
        }
        const auto beacon=radio_plan(m, p, "beacon", ft, {}, satellite::TxPower{1}, 0, {}, start, chain);
        check(beacon&&beacon->receive_only&&
              std::abs((beacon->rx_dial_hz+700+chain.rx_lo_hz)/q-m.beacon_hz)<.001,"converted beacon");
    }
    check(qo100_window(2400249900.,2400250100.,Qo100Emission::voice)==Qo100Window::outside&&
          qo100_window(2400149900.,2400150100.,Qo100Emission::digital)==Qo100Window::outside&&
          qo100_window(2400041000.,2400041100.,Qo100Emission::digital)==Qo100Window::narrow&&
          qo100_window(2400019800.,2400020200.,Qo100Emission::cw)==Qo100Window::cw,
          "QO-100 reserved and adjacent segments");

    auto radio=std::make_shared<fixture::FakeRadio>();
    const auto saved=radio->frequency;
    auto monitor=std::make_shared<Monitor>([radio]{return std::make_unique<fixture::LocalRadio>(radio);});
    auto usb=matrix_ui::Ic7100Usb{"/dev/ttyUSB2","hw:CARD=RIG,DEV=0","paired","1",{}};
    matrix_ui::SatelliteHardware hw{monitor,[&](auto,auto){return usb;},
        [](auto const&){return matrix_ui::Ic7100Playback{"fixture",false};}};
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields;
    auto field=[&](F f)->auto& {return fields[static_cast<std::size_t>(f)];};
    legacy_ui::SatellitePanel panel(fields,hw);
    panel.show(true);panel.show_tab(ui::Command::legacy_sat_setup);
    const auto* preset=legacy::satellite_frequency(m.norad,ft.mode);
    check(preset&&!panel.scan_available(*preset,start)&&!panel.scan_prepare(*preset)&&
          !field(F::legacy_sat_qo_rx_lo).visible,"GEO leaked into local scan");
    panel.preset(*preset);
    check(field(F::legacy_sat_qo_rx_lo).visible&&field(F::legacy_sat_gain).selected=="0"&&
          field(F::legacy_sat_qo_monitor).selected=="rx","missing explicit QO-100 setup");
    check(field(F::legacy_sat_power).selected==ui::satellite_geo_power_id&&
          field(F::legacy_sat_power).options.size()==22&&
          std::ranges::none_of(field(F::legacy_sat_power).options,[](const auto& item) {
              return item.id.starts_with("auto");
          }),"GEO power menu must omit automatic options and default to 100 mW");
    panel.edit(F::legacy_sat_latitude,"51.50");panel.edit(F::legacy_sat_longitude,"-0.12");
    panel.edit(F::legacy_sat_qo_rx_lo,"10050");panel.apply();
    double t=start;
    auto wait=[&](auto predicate) {
        for(int k=0;k<150;++k) {
            panel.poll(t,ft,false);t+=.26;
            if(predicate())return;
            std::this_thread::sleep_for(5ms);
        }
        throw std::runtime_error("GEO fixture timeout: "+field(F::legacy_sat_status).text);
    };
    wait([&]{return monitor->tuned(index_of(43700));});
    check(!panel.can_send()&&!radio->key_entered,"QO-100 receive-only plan armed TX");
    panel.edit(F::legacy_sat_qo_tx_lo,"2256");
    panel.select(F::legacy_sat_gain,"6");
    panel.select(F::legacy_sat_qo_monitor,"duplex");panel.apply();
    wait([&]{return monitor->tuned(index_of(43700));});
    check(!panel.can_send()&&!radio->key_entered,
          "QO-100 transmit converter setup enabled IC-7100 TX");
    panel.edit(F::legacy_sat_qo_gain,"10");panel.apply();
    wait([&]{return monitor->tuned(index_of(43700));});
    check(!panel.can_send()&&!radio->key_entered,"QO-100 full-duplex preference enabled TX");
    legacy::Settings prepared;prepared.config=ft;
    const auto slot=std::chrono::system_clock::time_point{std::chrono::seconds(static_cast<long long>(t)+3)};
    prepared.ft_slot=legacy::FtSlot{slot,std::chrono::steady_clock::now()+2s};
    check(!panel.configure(prepared,true)&&!radio->key_entered,
          "QO-100 FT4 playback prepared an IC-7100 uplink");
    panel.edit(F::legacy_sat_qo_tx_lo,"invalid");panel.apply();
    check(!panel.can_send()&&!prepared.playback_ready&&!radio->key_entered,
          "stale GEO send after converter edit");
    if(prepared.playback_finish)prepared.playback_finish();
    panel.show(false);
    check(radio->frequency==saved&&!radio->key_entered&&field(F::legacy_sat_qo_monitor).selected=="rx",
          "GEO release retained split or TX permission");
}
void test_shared_power() {
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    matrix_ui::SatellitePanel matrix_panel(fields);
    legacy_ui::SatellitePanel legacy_panel(fields);
    legacy_panel.show(true);
    check(legacy_panel.select(F::legacy_sat_power,"1500"),"could not select a fixed LEO power");
    check(legacy_panel.select(F::legacy_sat_target,std::to_string(index_of(43700)))&&
          fields[static_cast<std::size_t>(F::legacy_sat_power)].selected==ui::satellite_geo_power_id,
          "GEO did not use its independent 100 mW default");
    check(legacy_panel.select(F::legacy_sat_target,std::to_string(index_of(44909)))&&
          fields[static_cast<std::size_t>(F::legacy_sat_power)].selected=="1500",
          "returning from GEO did not restore the LEO power selection");
    legacy_panel.select(F::legacy_sat_power,"0.1");
    legacy_panel.select(F::legacy_sat_target,std::to_string(index_of(43700)));
    check(fields[static_cast<std::size_t>(F::legacy_sat_power)].selected==ui::satellite_geo_power_id&&
          legacy_panel.select(F::legacy_sat_target,std::to_string(index_of(44909)))&&
          fields[static_cast<std::size_t>(F::legacy_sat_power)].selected=="0.1",
          "100 mW LEO selection did not survive a GEO visit");
    legacy_panel.select(F::legacy_sat_target,"auto");
    legacy_panel.select(F::legacy_sat_power,ui::satellite_auto_power_id);
    legacy_panel.show(false);
    const auto& legacy_power=fields[static_cast<std::size_t>(F::legacy_sat_power)];
    const auto& matrix_power=fields[static_cast<std::size_t>(F::satellite_power)];
    check(legacy_power.selected==matrix_power.selected&&legacy_power.options.size()==29&&
          std::ranges::equal(legacy_power.options,matrix_power.options,[](const auto& a,const auto& b) {
              return a.enabled&&b.enabled&&a.id==b.id&&a.label==b.label;
          }),"Legacy TX menu differs from Matrix USB menu");
    constexpr std::array<std::string_view,29> menu_ids={"auto","auto400","auto200","auto150","auto125",
        "auto75","auto50","1500","150","50","40","35","30","25","20","15","10","4","1",
        "0.5","0.35","0.1","0.05","0.01","0.004","0.002","0.001","0.00003","0.000001"};
    check(std::ranges::equal(legacy_power.options,menu_ids,{},&ui::Option::id),
          "shared satellite power menu order changed");
    // Legacy uses the common direct PEP profile and applies no Matrix
    // courtesy, link rescue or antenna-gain reduction.
    const legacy::Config cw{legacy::Mode::morse,700};
    for(const int norad:{39444,44909}) {
        const auto& m=mode(norad);
        const double rated=norad==39444?35.:50.;
        for(const double elevation:{7.,12.3,20.,32.1,48.,57.3,70.}) {
            const Position p{0,0,600,0,elevation,900,-3};
            for(const double scale:{.5,1.,1.25,2.}) {
                const TxPower selection{0,scale};
                const auto target=std::min(rated,power_watts(selection,m.uplink_hz,elevation,PowerRamp::legacy));
                const auto plan=legacy_ui::radio_plan(m,p,"data",cw,0,selection);
                check(plan&&plan->track_tx_power&&plan->tx_power_watts&&*plan->tx_power_watts>=target&&
                      *plan->tx_power_watts<target+rated/100.&&*plan->tx_power_watts<=rated,
                      "Legacy Auto power missed the elevation target or exceeded the next RF step");
            }
            const auto fixed=legacy_ui::radio_plan(m,p,"data",cw,0,TxPower{19.9});
            check(fixed&&!fixed->track_tx_power&&fixed->tx_power_watts&&*fixed->tx_power_watts<=19.9,
                  "Legacy fixed PEP rounded up");
        }
    }
    for(const auto& m:catalog())if(!m.receive_only()&&!m.geostationary()) {
        for(double gain:{0.,10.,20.})for(double range:{700.,2200.}) {
            const Position p{0,0,600,0,20,range,-3};
            for(const auto& option:legacy_power.options) {
                const auto selected=ui::satellite_power_selection(option.id);
                check(selected.has_value(),"shared menu option has no power mapping");
                const auto requested=satellite::power_watts(*selected,m.uplink_hz,p.elevation_deg,
                    m.fm_only?satellite::PowerRamp::flat50:satellite::PowerRamp::legacy);
                const auto expected=satellite::ic7100_planned_watts(m.uplink_hz,requested,*selected);
                const auto plan=legacy_ui::radio_plan(m,p,"data",cw,0,*selected,gain);
                check(plan&&plan->tx_power_watts.value_or(0)==expected&&plan->receive_only==(expected==0)&&
                      plan->track_tx_power==(selected->automatic()&&!m.fm_only),
                      "Legacy did not apply shared PEP option on "+std::string(m.name)+" "+option.label);
            }
        }
    }
}
void test_tuning_scale() {
    unsigned discoveries=0;
    matrix_ui::SatelliteHardware hw;
    hw.discover=[&](auto,auto){++discoveries;return matrix_ui::Ic7100Usb{{},{},{},{},"Offline fixture"};};
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields;
    const auto field=[&](F f)->auto& {return fields[static_cast<std::size_t>(f)];};
    legacy_ui::SatellitePanel panel(fields,hw);
    const auto pin=[&](int id){panel.select(F::legacy_sat_target,std::to_string(index_of(id)));};
    const auto& operation=field(F::legacy_sat_operation).selected;
    const auto& offset=field(F::legacy_sat_offset).text;
    const auto e=builtin_elements().at(44909);
    const Orbit orbit(e.line1,e.line2);
    const double utc=orbit.epoch_utc();
    const legacy::Config ft{legacy::Mode::ft4,1500};
    constexpr ScalePoint rs_ft{435614400,145990600,ScaleMark::ft};
    panel.show(true,true);
    pin(44909);panel.poll(utc,ft,false);
    check(!discoveries&&!panel.tracking()&&!panel.can_send()&&!panel.scan_ready()&&
          !panel.tune_scale(rs_ft)&&panel.radio_audio(true).empty()&&panel.radio_dial().empty()&&panel.map_revision(),
          "Matrix observer must show geometry without acquiring, tuning or sharing a Legacy device");
    panel.show(true);
    check(panel.tracking()&&panel.scale_index()==index_of(44909)&&panel.scale_hz()==435640000,
          "Legacy handoff lost the pinned target or tracking preference");
    panel.refresh(false);
    check(!panel.tune_scale(rs_ft)&&operation=="voice","locked satellite controls accepted a scale click");
    panel.refresh(true);
    check(panel.tune_scale(rs_ft)&&operation=="ft4"&&panel.requested_profile()==legacy::Mode::ft4&&
          panel.scale_hz()==rs_ft.downlink_hz&&offset.empty()&&
          panel.scale_ft_dial_hz()==435612900.&&panel.scale_uplink_hz()==rs_ft.uplink_hz,
          "RS-44 FT marker selected the wrong channel");
    panel.poll(utc+1,ft,false);
    const auto step=satellite_scale_step(mode(44909),panel.scale_hz(),1);
    check(step.has_value(),"missing RS-44 wheel position");
    auto down=*step;
    down.path=ScalePath::downlink;
    auto up=rs_ft;
    up.path=ScalePath::uplink;
    check(panel.tune_scale(down)&&panel.scale_hz()==435614500&&panel.scale_uplink_hz()==rs_ft.uplink_hz&&
          panel.scale_ft_dial_hz()==435613000.&&operation=="ft4","upper wheel moved the RS-44 transmitter");
    check(panel.tune_scale({435636000,145969000,ScaleMark::matrix,false,ScalePath::uplink})&&
          panel.scale_hz()==435614500&&panel.scale_uplink_hz()==145969000.&&offset=="1000"&&
          operation=="ft4","lower Matrix snap recalled a different mode or moved the receiver");
    check(panel.tune_scale(up)&&panel.scale_hz()==435614500&&panel.scale_uplink_hz()==rs_ft.uplink_hz&&
          offset=="1000","lower FT snap reset the receive offset");
    down=rs_ft;down.path=ScalePath::downlink;
    check(panel.tune_scale(down)&&offset=="900","upper FT snap recalled the preset");
    panel.poll(utc+1.3,{legacy::Mode::ft4,1650},false);
    check(panel.scale_hz()==rs_ft.downlink_hz+150&&panel.scale_uplink_hz()==rs_ft.uplink_hz-150,
          "coincident independent snaps did not restore the cursor's reciprocal tuning");
    panel.poll(utc+1.6,ft,false);
    up=*step;up.path=ScalePath::uplink;
    check(panel.tune_scale(up)&&panel.scale_hz()==rs_ft.downlink_hz&&
          panel.scale_uplink_hz()==rs_ft.uplink_hz-100&&
          panel.tune_scale({.path=ScalePath::reset})&&panel.scale_hz()==rs_ft.downlink_hz&&
          panel.scale_uplink_hz()==rs_ft.uplink_hz&&offset.empty()&&operation=="ft4",
          "double click did not restore automatic RS-44 FT tuning");
    check(discoveries&&step&&panel.tune_scale(*step)&&operation=="ft4"&&offset=="1000"&&
          panel.scale_hz()==435614500&&panel.scale_ft_dial_hz()==435613000.,
          "scrolling changed FT operation or lost channel spacing");
    panel.poll(utc+2,ft,false);
    Site site{30.503322,-97.801092};
    site.altitude_m=terrain_height_m(site.latitude_deg,site.longitude_deg)+geoid_undulation_m(site);
    const double q=1-orbit.at(utc+2,site)->range_rate_km_s/299792.458;
    const auto& row=field(F::legacy_sat_list).records.at(index_of(44909));
    check(std::abs(std::stod(row.cells.at(2).text)*1.e6-((435614500.-2600.)*q-1500.))<.51,
          "A dial step lost RS-44 RX calibration or applied Doppler twice");
    if(virtual_radio::supported()) {
        virtual_radio::start_host();
        const auto automatic=legacy_ui::radio_plan(mode(44909),{},"ft4",ft,{},TxPower{1});
        const auto explicit_trim=legacy_ui::radio_plan(mode(44909),{},"ft4",ft,{},TxPower{1},0,{-2600.,0});
        panel.poll(utc+2.5,ft,false);
        virtual_radio::stop();
        const auto& simulated=field(F::legacy_sat_list).records.at(index_of(44909));
        const double factor=1-orbit.at(utc+2.5,site)->range_rate_km_s/299792.458;
        check(automatic&&explicit_trim&&automatic->rx_dial_hz==435612900.&&
              explicit_trim->rx_dial_hz==435610300.&&automatic->tx_dial_hz==explicit_trim->tx_dial_hz&&
              std::abs(std::stod(simulated.cells.at(2).text)*1.e6-(435614500.*factor-1500.))<.51,
              "virtual RS-44 kept its physical receiver bias or discarded an explicit RX trim");
    }
    panel.poll(utc+3,{legacy::Mode::ft4,1650},false);
    check(panel.scale_hz()==435614650&&panel.scale_ft_dial_hz()==435613000.,
          "scale needle ignored a waterfall carrier change");
    // Recall must restore automatic placement even after a manual offset.
    panel.select(F::legacy_sat_operation,"ft8");
    panel.poll(utc+3.5,{legacy::Mode::ft8,1600},false);
    const auto on_marker=satellite_scale_step(mode(44909),panel.scale_hz(),-1,4000);
    check(on_marker&&panel.tune_scale(*on_marker)&&panel.scale_hz()==rs_ft.downlink_hz&&
          operation=="ft8"&&offset=="800"&&panel.scale_ft_dial_hz()==435612800.,
          "scrolling to FT reset the FT8 audio cursor or recalled Auto");
    panel.poll(utc+4,{legacy::Mode::ft8,1500},false);
    panel.edit(F::legacy_sat_offset,"1234");panel.apply();
    check(offset=="1234"&&panel.scale_hz()==435614734,"manual FT offset changed unexpectedly");
    // A numeric Offset (Hz) bypasses the automatic RS-44 RX reference.
    // A relative move must not turn that 2600 Hz correction back on.
    for(int n=1;n<=2;++n) {
        const auto nudge=satellite_scale_step(mode(44909),panel.scale_hz(),-1);
        check(nudge&&panel.tune_scale(*nudge),"manual FT nudge failed");
        const double t=utc+4+.25*n;
        panel.poll(t,{legacy::Mode::ft8,1500},false);
        const double factor=1-orbit.at(t,site)->range_rate_km_s/299792.458;
        const auto& current=field(F::legacy_sat_list).records.at(index_of(44909));
        const double expected=435614734.-100*n;
        check(panel.scale_hz()==expected&&std::abs(std::stod(current.cells.at(2).text)*1.e6-
              (expected*factor-1500.))<.51,"manual FT wheel changed the RX calibration");
    }
    check(panel.tune_scale(rs_ft)&&operation=="ft8"&&offset.empty()&&
          panel.scale_hz()==rs_ft.downlink_hz&&panel.scale_ft_dial_hz()==435612900.,
          "FT marker did not recall automatic FT8 search");
    panel.edit(F::legacy_sat_offset,"1234");panel.apply();
    panel.select(F::legacy_sat_operation,"ft8");
    check(offset.empty()&&panel.scale_hz()==rs_ft.downlink_hz,
          "reselecting FT8 did not recall the same channel as its marker");
    pin(43803);
    constexpr ScalePoint jo_ft{145857300,435117700,ScaleMark::ft};
    panel.select(F::legacy_sat_operation,"ft4");
    panel.poll(utc+5,ft,false);
    check(panel.scale_hz()==jo_ft.downlink_hz&&panel.scale_ft_dial_hz()==145855800.,
          "JO-97 operation did not select its automatic search channel");
    panel.edit(F::legacy_sat_offset,"1234");panel.apply();
    check(panel.tune_scale(jo_ft)&&offset.empty()&&panel.scale_hz()==jo_ft.downlink_hz&&
          panel.scale_ft_dial_hz()==145855800.,"JO-97 FT marker did not match search");
    auto together=satellite_scale_step(mode(43803),panel.scale_hz(),1);
    check(together.has_value(),"no coordinated Legacy tuning step");
    together->path=ScalePath::together;
    check(panel.tune_scale(*together)&&operation=="ft4"&&
          panel.scale_hz()==jo_ft.downlink_hz+100.&&panel.scale_uplink_hz()==jo_ft.uplink_hz-100.,
          "center tuning lost the inverted Legacy FT pair");
    check(panel.tune_scale(jo_ft)&&operation=="ft4"&&panel.scale_uplink_hz()==jo_ft.uplink_hz,
          "Legacy named FT snap did not restore its paired frequency");
    constexpr ScaleWindows wide{.wide_if=true};
    const auto jo_edge=satellite_scale_at(mode(43803),145854763.,wide);
    check(jo_edge.has_value(),"JO-97 IF edge missing");
    auto split=*jo_edge;split.path=ScalePath::downlink;
    check(panel.tune_scale(split)&&panel.scale_hz()==145854763.&&panel.scale_uplink_hz()==jo_ft.uplink_hz&&
          operation=="ft4","an RX correction discarded the valid independent JO-97 uplink");
    const Position p{0,0,600,0,20,1000,3};
    const double factor=1-p.range_rate_km_s/299792.458;
    const auto plan=legacy_ui::radio_plan(mode(43803),p,operation,ft,std::stod(offset),TxPower{1},
        0,{-125.,63.},{},{},false,true,panel.scale_uplink_hz());
    check(plan&&!plan->receive_only&&plan->tx_lsb&&plan->wide_rx&&
          std::abs(plan->rx_dial_hz-((split.downlink_hz-125.)*factor-1500.))<1e-6&&
          std::abs(plan->tx_dial_hz-((jo_ft.uplink_hz+63.)/factor+1500.))<1e-6,
          "split IF tuning lost separate calibration, inversion or Doppler");
    split.path=ScalePath::uplink;
    check(!panel.tune_scale(split)&&!panel.tune_scale({145854763.,435120237.,ScaleMark::tuning,false,ScalePath::uplink})&&
          panel.scale_uplink_hz()==jo_ft.uplink_hz,"the IF shoulder enlarged the uplink passband");
    check(jo_edge&&jo_edge->mark==ScaleMark::receive&&panel.tune_scale(*jo_edge)&&
          operation=="ft4"&&panel.scale_hz()==145854763.&&panel.scale_ft_dial_hz()==145853263.&&
          !panel.scale_uplink_hz()&&!panel.can_send(),"Legacy clipped an exact lower acquisition shoulder or lost the FT cursor");
    auto jo_up=jo_ft;jo_up.path=ScalePath::uplink;
    check(panel.tune_scale(jo_up)&&panel.scale_uplink_hz()==jo_ft.uplink_hz&&panel.scale_hz()==jo_edge->downlink_hz&&
          panel.tune_scale(*jo_edge)&&!panel.scale_uplink_hz(),
          "an unpaired shoulder could not acquire a separate valid uplink");
    check(!panel.tune_scale({145800000.,0,ScaleMark::receive})&&
          !panel.tune_scale({145854763.,435120237.,ScaleMark::tuning})&&
          panel.scale_hz()==145854763.,"Legacy accepted an unbounded shoulder or fabricated an uplink");
    panel.external_operator(true);
    check(panel.scale_hz()==145854763.&&panel.tune_scale(*jo_edge)&&
          !panel.can_send()&&!panel.operator_audio_tx()&&!panel.external_if_tuning()&&
          !panel.tune_scale({145800000.,0,ScaleMark::receive}),
          "Borrowed AF lost a receive-only frequency, enabled TX or escaped the tuner limits");
    panel.external_operator(false);
    check(panel.tune_scale(*jo_edge),"Legacy did not regain the IF shoulder after external AF");
    panel.external_operator(true,true);
    check(panel.scale_hz()==145854763.&&panel.tune_scale(*jo_edge),
          "Matrix satellite observation did not retain Legacy's WideIF acquisition shoulder");
    panel.external_operator(false);
    check(panel.scale_hz()==145854763.,
          "Returning to Legacy changed its selected satellite channel");
    const auto back=satellite_scale_step(mode(43803),panel.scale_hz(),3,512,wide);
    check(back.has_value(),"no JO-97 tuning point inside the passband");
    auto listen=*back;listen.path=ScalePath::together;
    check(panel.tune_scale(listen)&&panel.scale_hz()==listen.downlink_hz&&
          !panel.scale_uplink_hz()&&!panel.can_send()&&panel.tune_scale(*jo_edge),
          "moving a receive-only needle across the band edge invented a Legacy uplink");
    check(back&&back->mark==ScaleMark::tuning&&panel.tune_scale(*back)&&
          panel.scale_hz()==145855063.&&operation=="ft4"&&panel.tune_scale(jo_ft)&&offset.empty(),
          "Returning from a shoulder snapped to a preset or failed to restore ordinary tuning");
    pin(44909);
    check(panel.tune_scale({435605000,0,ScaleMark::beacon})&&operation=="beacon"&&
          offset.empty()&&panel.scale_hz()==435605000,"Direct CW click disabled automatic beacon acquisition");
    pin(44881);
    check(panel.tune_scale({145890000,0,ScaleMark::auxiliary})&&offset=="-20000"&&panel.scale_hz()==145890000,
          "TO-108 alternate telemetry was not held");
    check(panel.tune_scale({145910000,0,ScaleMark::beacon})&&offset=="0"&&panel.scale_hz()==145910000,
          "TO-108 primary reverted to alternating telemetry");
    pin(27607);
    panel.select(F::legacy_sat_operation,"so50-tone");
    check(offset.empty()&&!panel.tune_scale({436800000,145850000,ScaleMark::fm,false,ScalePath::uplink})&&
          panel.tune_scale({436800000,145850000,ScaleMark::fm})&&operation=="fm"&&
          offset=="5000"&&panel.scale_hz()==436800000,"SO-50 step reused the timer tone or changed the target");
    const auto so_edge=satellite_scale_at(mode(27607),436787700.,wide);
    check(so_edge&&panel.tune_scale(*so_edge)&&offset=="-7300"&&operation=="fm"&&
          panel.scale_hz()==436787700.,"SO-50 IF search was clipped to the voice offset limit");
    const auto so_plan=legacy_ui::radio_plan(mode(27607),{},"fm",ft,-7300.,{},0,{}, {}, {},false,true);
    check(so_plan&&so_plan->receive_only&&so_plan->profile==RigProfile::data&&
          so_plan->rx_dial_hz==436787700.-1500.&&!so_plan->tx_dial_hz&&!so_plan->tone_tenths_hz&&
          !so_plan->tx_power_watts&&!so_plan->track_tx_power,
          "An FM shoulder did not use the receiver-only USB IF path");
    pin(25544);
    check(offset.empty()&&panel.scale_hz()==437800000&&!panel.tune_scale({436800000,145850000,ScaleMark::fm}),
          "SO-50 step leaked onto ISS");
    pin(43700);
    check(panel.tune_scale({10490000000.,0,ScaleMark::beacon})&&operation=="beacon"&&
          panel.scale_hz()==10490000000.&&offset=="500000","QO-100 upper beacon selected a paired channel");
    pin(62391);
    check(offset.empty()&&!panel.tune_scale(rs_ft)&&operation=="beacon","A linear tuning action reached a CW-only target");
    const auto cw_side=satellite_scale_at(mode(62391),436925300.,wide);
    check(cw_side&&panel.tune_scale(*cw_side)&&operation=="beacon"&&panel.scale_hz()==436925300.,
          "Legacy could not listen beside a beacon-only target");
    pin(44909);
    panel.edit(F::legacy_sat_offset,"-125");
    check(!panel.tune_scale(rs_ft)&&!panel.tune_scale({.path=ScalePath::reset})&&offset=="-125",
          "scale click discarded a pending manual edit");
    panel.apply();pin(43803);
    check(offset=="-125","typed offsets must remain portable across satellites");
    panel.toggle_tracking();panel.show(true,true);panel.show(true);
    check(!panel.tracking(),"Matrix handoff re-enabled stopped Legacy tracking");
    panel.show(false);
}
void test_search_windows() {
    const auto elements=builtin_elements();
    const auto make_orbit=[&](int id) {
        const auto& e=elements.at(id);
        return Orbit(e.line1,e.line2);
    };
    const auto fo=make_orbit(24278),ao7=make_orbit(7530),ao73=make_orbit(39444);
    for(int norad:{44909,43803,39444,27607}) {
        const auto orbit=make_orbit(norad);
        auto utc=orbit.epoch_utc();
        auto p=orbit.at(utc,{});
        // Use an isolated overhead pass for the Auto comparison. Exercise
        // the converse at a fixed, simultaneous RS-44 and FO-29 pass below.
        if(norad==44909||norad==43803) {
            for(int n=0;n<120&&p;++n) {
                const Site under{p->latitude_deg,p->longitude_deg};
                if(norad==44909?(fo.at(utc,under)->elevation_deg< -10&&ao7.at(utc,under)->elevation_deg< -10):
                                ao73.at(utc,under)->elevation_deg< -10)break;
                utc+=60;p=orbit.at(utc,{});
            }
        }
        check(p.has_value(),"test window orbit");
        matrix_ui::SatelliteHardware hw;
        hw.discover=[](auto,auto){return matrix_ui::Ic7100Usb{{},{},{},{},"Offline fixture"};};
        std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields;
        auto field=[&](F f)->auto& {return fields[static_cast<std::size_t>(f)];};
        legacy_ui::SatellitePanel panel(fields,hw);
        panel.show(true);
        const auto& power=field(F::legacy_sat_power);
        check(power.selected==ui::satellite_auto_power_id&&field(F::legacy_sat_gain).selected=="0",
              "Legacy default power or net gain");
        panel.edit(F::legacy_sat_latitude,std::to_string(p->latitude_deg));
        panel.edit(F::legacy_sat_longitude,std::to_string(p->longitude_deg));
        panel.apply();
        const bool fm=mode(norad).fm_only;
        panel.select(F::legacy_sat_operation,fm?"fm":"ft4");
        panel.select(F::legacy_sat_target,std::to_string(index_of(norad)));
        legacy::Config ft{legacy::Mode::ft4,1500};
        panel.poll(utc,ft,false);
        const auto& status=field(F::legacy_sat_status).text;
        const auto& detail=field(F::legacy_sat_detail).text;
        auto target_watts=[&] {
            const auto marker=status.find(" W target");
            check(marker!=status.npos,"missing RF target in "+status);
            return std::stod(status.substr(status.rfind(' ',marker-1)+1));
        };
        Site station{std::stod(field(F::legacy_sat_latitude).text),std::stod(field(F::legacy_sat_longitude).text)};
        station.altitude_m=terrain_height_m(station.latitude_deg,station.longitude_deg)+geoid_undulation_m(station);
        if(fm) {
            const auto expected=legacy_ui::radio_plan(mode(norad), *orbit.at(utc,station), "fm", ft, {}, satellite::TxPower{}, 0);
            check(expected&&expected->tx_power_watts&&
                  std::abs(target_watts()-*expected->tx_power_watts)<.0051&&
                  target_watts()==50&&detail.find("relay demand")==detail.npos,
                  "FM Auto did not use its flat 50 W profile");
            panel.select(F::legacy_sat_power,"0.5");
            panel.poll(utc+1,ft,false);
            check(status.find("0.50 W target")!=status.npos,"FM minimum RF");
        } else if(norad==39444) {
            double expected=50.;
            for(int n=0;n<=103;++n)
                expected=std::min(expected,satellite::ic7100_planned_watts(mode(norad).uplink_hz,
                    satellite::power_watts({},mode(norad).uplink_hz,orbit.at(utc+n*.25,station)->elevation_deg,
                                           satellite::PowerRamp::legacy),{}));
            check(expected>0&&std::abs(target_watts()-expected)<.0051&&
                  detail.find("relay demand")==detail.npos,
                  "AO-73 Auto does not follow the Legacy direct elevation profile in "+status);
            panel.select(F::legacy_sat_operation,"ssb");
            panel.edit(F::legacy_sat_offset,"9500");panel.apply();
            panel.poll(utc+2,ft,false);
            check(status.find("Check TX edge")!=status.npos,"AO-73 voice edge ignored the occupied signal");
        } else {
            const auto trim=norad==44909?"-1700":"-1200";
            check(field(F::legacy_sat_offset).text.empty()&&
                  status.find(std::string("Auto ")+trim+" Hz")!=status.npos,"missing automatic FT window");
            check((status.find("-900 Hz TX")!=status.npos)==(norad==44909),
                  "automatic RS-44 transmit trim visibility");
            check(detail.find("relay demand")==detail.npos,"Legacy exposed an automatic modeled-demand restriction");
            panel.edit(F::legacy_sat_offset,"0");panel.apply();
            panel.poll(utc+1,ft,false);
            check(field(F::legacy_sat_detail).text.find("FT offset 0 Hz")!=status.npos&&
                  field(F::legacy_sat_offset).text=="0"&&field(F::legacy_sat_offset).transient_text.empty(),
                  "explicit zero must recover the preset");
            panel.edit(F::legacy_sat_offset,norad==44909?"Auto":"");panel.apply();panel.poll(utc+2,ft,false);
            check(status.find(std::string("Auto ")+trim+" Hz")!=status.npos&&
                  field(F::legacy_sat_offset).text.empty()&&field(F::legacy_sat_offset).transient_text=="Auto",
                  "automatic offset did not restore the satellite search window");
            if(norad==43803) {
                panel.show_tab(ui::Command::legacy_sat_setup);
                panel.select(F::legacy_sat_gain,"6");
                panel.select(F::legacy_sat_operation,"ft8");
                // Power follows the current elevation directly. The FT
                // reservation must not replace it with a future closest-range estimate.
                for(double lead:{70.,24.}) {
                    const auto when=utc-lead;
                    panel.poll(when,{legacy::Mode::ft8,1500},false);
                    const auto& m=mode(norad);
                    const auto p=orbit.at(when,station);
                    const double expected=p?satellite::ic7100_planned_watts(m.uplink_hz,
                        satellite::power_watts({},m.uplink_hz,p->elevation_deg,satellite::PowerRamp::legacy),{}):0.;
                    check(expected>0&&std::abs(target_watts()-expected)<.0051,
                          "FT8 power did not follow instantaneous elevation");
                }
            }
            if(norad==44909) {
                check(status.find("50.00 W target · RF 100%")!=status.npos,"RS-44 Auto did not reach its elevation power");
                panel.show_tab(ui::Command::legacy_sat_setup);
                check(panel.select(F::legacy_sat_gain,"10"),"net TX gain selector");
                panel.select(F::legacy_sat_operation,"ft8");
                panel.poll(utc+3,{legacy::Mode::ft8,1500},false);
                check(status.find("50.00 W target")!=status.npos&&status.find("TX gain 10 dBi")!=status.npos&&
                      detail.find("relay demand")==detail.npos,"antenna gain restricted FT8 power");
                panel.select(F::legacy_sat_operation,"ssb");
                panel.poll(utc+4,ft,false);
                check(status.find(" W target")!=status.npos&&detail.find("relay demand")==detail.npos&&
                      status.find("TX gain 10 dBi")!=status.npos,"Auto did not apply to voice");
                // A fixed power is applied directly, without gain compensation.
                panel.select(F::legacy_sat_gain,"20");
                panel.select(F::legacy_sat_power,"4");
                panel.poll(utc+5,ft,false);
                check(std::abs(target_watts()-4.)<.0051,
                      "4 W option did not map to the IC-7100 PEP step");
                panel.select(F::legacy_sat_power,ui::satellite_auto_power_id);
                panel.select(F::legacy_sat_gain,"0");
                panel.select(F::legacy_sat_operation,"ft4");
                panel.edit(F::legacy_sat_latitude,"30.5129");
                panel.edit(F::legacy_sat_longitude,"-97.8187");
                panel.edit(F::legacy_sat_offset,"11500"); // 145.980 MHz uplink
                panel.apply();
                constexpr double overlap=1797902710.;
                Site overlap_site{30.5129,-97.8187};
                overlap_site.altitude_m=terrain_height_m(overlap_site.latitude_deg,overlap_site.longitude_deg)+
                                        geoid_undulation_m(overlap_site);
                const auto expected_auto=[&](double when) {
                    const auto position=orbit.at(when,overlap_site);
                    return position?satellite::ic7100_planned_watts(mode(norad).uplink_hz,
                        satellite::power_watts({},mode(norad).uplink_hz,position->elevation_deg,
                                               satellite::PowerRamp::legacy),{}):0.;
                };
                panel.poll(overlap,ft,false);
                check(std::abs(target_watts()-expected_auto(overlap))<.0051&&detail.find("relay demand")==detail.npos&&
                      detail.find("1 W max")==detail.npos,"Legacy applied a separate FT overlap cap");
                for(const auto op:{"ssb","data"}) {
                    panel.select(F::legacy_sat_operation,op);
                    const double when=overlap+(op==std::string_view("ssb")?2:3);
                    panel.poll(when,{legacy::Mode::bpsk31,1500},false);
                    check(std::abs(target_watts()-expected_auto(when))<.0051&&detail.find("relay demand")==detail.npos&&
                          detail.find("1 W max")==detail.npos,"Legacy applied a separate voice or PSK overlap cap");
                }
                panel.select(F::legacy_sat_operation,"ft4");
                panel.select(F::legacy_sat_power,"1");
                panel.poll(overlap+4,ft,false);
                check(status.find("1.00 W target")!=status.npos&&detail.find("relay demand")==detail.npos,
                      "operator ceiling unavailable in overlapping pass");
                panel.select(F::legacy_sat_power,"0.002");
                panel.poll(overlap+5,ft,false);
                check(status.find("2 mW declared")!=status.npos&&status.find("RF 1%")!=status.npos&&
                      detail.find("relay demand")==detail.npos,
                      "sub-step station limit unavailable");
            }
        }
    }
}
void test_ao7_auto_modes() {
    const auto elements=builtin_elements().at(7530);
    const Orbit orbit(elements.line1,elements.line2);
    double utc=orbit.epoch_utc();
    Site site{};
    bool found=false;
    for(int i=0;i<1440&&!found;++i,utc+=60) {
        const auto sub=orbit.at(utc,{});
        if(!sub||sunlight_fraction(*sub,utc)<.99)continue;
        site={sub->latitude_deg,sub->longitude_deg};
        found=true;
        for(double dt:{120.,245.,400.}) {
            const auto p=orbit.at(utc+dt,site);
            if(!p||p->elevation_deg<10||sunlight_fraction(*p,utc+dt)<.99)found=false;
        }
    }
    utc-=60;
    check(found,"AO-7 illuminated multi-minute fixture");
    matrix_ui::SatelliteHardware hw;
    hw.discover=[](auto,auto){return matrix_ui::Ic7100Usb{{},{},{},{},"Fixture USB is disconnected"};};
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields;
    auto field=[&](F f)->auto& {return fields[static_cast<std::size_t>(f)];};
    legacy_ui::SatellitePanel panel(fields,hw);
    panel.show(true);panel.show_tab(ui::Command::legacy_sat_setup);
    panel.edit(F::legacy_sat_latitude,std::to_string(site.latitude_deg));
    panel.edit(F::legacy_sat_longitude,std::to_string(site.longitude_deg));
    panel.apply();panel.show_tab(ui::Command::legacy_sat_satellites);panel.select(F::legacy_sat_operation,"data");
    const legacy::Config cw{legacy::Mode::morse,700};
    const auto& status=field(F::legacy_sat_status).text;
    panel.poll(utc,cw,false);
    check(status.starts_with("AO-7 A"),"initial AO-7 mode");
    panel.poll(utc+119,cw,false);
    check(status.starts_with("AO-7 A"),"AO-7 dwell was skipped");
    panel.poll(utc+121,cw,true);
    check(status.starts_with("AO-7 A"),"AO-7 switched during a send");
    panel.poll(utc+122,cw,false);
    check(status.starts_with("AO-7 B"),"AO-7 Auto never probes B");
    panel.poll(utc+241,cw,false);
    check(status.starts_with("AO-7 B"),"AO-7 switched before the next dwell");
    panel.poll(utc+243,cw,false);
    check(status.starts_with("AO-7 A"),"AO-7 Auto did not return to A");
    panel.select(F::legacy_sat_target,std::to_string(index_of(7530)));
    panel.poll(utc+400,cw,false);
    check(status.starts_with("AO-7 A"),"pinned AO-7 mode changed");
    panel.show(false);
}
void test_screensaver() {
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto field=[&](F f)->auto& {return fields[static_cast<std::size_t>(f)];};
    const auto elements=builtin_elements().at(44909);
    double utc=Orbit(elements.line1,elements.line2).epoch_utc();
    int accesses=0;
    matrix_ui::SatelliteHardware hw;
    hw.satellite_clock=[&]{return utc;};
    hw.discover=[&](auto,auto)->matrix_ui::Ic7100Usb {++accesses;return {};};
    hw.playback=[&](const auto&)->matrix_ui::Ic7100Playback {++accesses;return {};};
    legacy_ui::SatellitePanel panel(fields,hw);
    panel.show_screensaver(true);
    check(panel.visible()&&!panel.tracking()&&panel.map_revision()>0&&field(F::satellite_orbit).selected=="leo"&&
          field(F::legacy_sat_passes).visible&&field(F::legacy_sat_passes).records.size()>10,
          "Screensaver did not show local passes without tracking");
    check(!field(F::legacy_sat_pass_scope).visible&&!panel.select(F::legacy_sat_pass_scope,"radio"),
          "Screensaver exposed a radio-specific pass filter");
    const auto pass=std::ranges::find_if(field(F::legacy_sat_passes).records,
        [](const auto& row){return row.enabled&&row.cells[4].text!="Now";});
    check(pass!=field(F::legacy_sat_passes).records.end(),"No future pass to preview");
    const auto pass_id=pass->id;
    check(panel.select(F::legacy_sat_passes,pass_id)&&panel.map_caption().starts_with("Preview "),
          "Screensaver pass did not preview");
    const auto before=panel.map_revision();
    check(panel.select(F::satellite_orbit,"geo")&&panel.map_revision()>before&&
          field(F::legacy_sat_passes).selected.empty()&&panel.map_caption().starts_with("Live ")&&
          !panel.select(F::legacy_sat_passes,pass_id)&&!panel.select(F::satellite_orbit,"bad"),
          "Orbit switch retained a stale pass, preview, or map");
    for(const auto& row:field(F::legacy_sat_passes).records)
        check(!row.enabled||row.cells.front().text.starts_with("QO-100"),"LEO pass shown in GEO");
    bool geo_pin=false;unsigned selected_x=0,selected_y=0;
    for(unsigned y=5;y<220&&!geo_pin;y+=5)
        for(unsigned x=5;x<400&&!geo_pin;x+=5)
            if(panel.map_click(x,y,400,220,panel.map_revision(),false,true)) {
                geo_pin=true;selected_x=x;selected_y=y;
            }
    check(geo_pin&&panel.map_caption().find("QO-100")!=std::string::npos,"Missing geostationary map pin");
    check(panel.map_click(selected_x,selected_y,400,220,panel.map_revision(),false,true)&&
          panel.map_caption().find("QO-100")==std::string::npos,
          "Clicking the selected Screensaver satellite did not clear its highlight");
    check(panel.select(F::satellite_orbit,"leo")&&field(F::legacy_sat_list).selected.empty()&&
          panel.select(F::legacy_sat_passes,pass_id),"LEO passes did not return after switching orbits");
    check(panel.select(F::satellite_orbit,"leo-tunnel"),"Could not select Tunnel orbits");
    std::set<int> expected_leo_ids;
    for(const auto& mode:catalog())if(!mode.geostationary())expected_leo_ids.insert(mode.norad);
    for(const auto& relay:tunnel::relays())expected_leo_ids.insert(relay.norad);
    for(const int norad:expected_leo_ids) {
        const auto& rows=field(F::legacy_sat_passes).records;
        const auto prefix="pass-"+std::to_string(norad)+"-";
        const auto pass_row=std::ranges::find_if(rows,[&](const auto& row){
            return row.enabled&&row.id.starts_with(prefix);
        });
        check(pass_row!=rows.end(),"LEO Tunnel omitted physical spacecraft NORAD "+std::to_string(norad));
    }
    {
        const auto& rows=field(F::legacy_sat_passes).records;
        const auto prefix="pass-59112-";
        std::set<std::string> seen;
        unsigned passes=0;
        for(const auto& row:rows)if(row.enabled&&row.id.starts_with(prefix)) {
            ++passes;
            check(seen.insert(row.id).second,
                  "LEO Tunnel duplicated the same SONATE-2 pass after adding it to Legacy");
        }
        check(passes>0,"LEO Tunnel omitted SONATE-2 passes after adding it to Legacy");
    }
    for(const auto name:{"ISS ARISS","SONATE-2","RS-44 V/u","JO-97 U/v","SO-50 FM"}) {
        const auto& rows=field(F::legacy_sat_passes).records;
        const auto relay=std::ranges::find_if(rows,[&](const auto& row){
            return row.enabled&&row.cells.front().text.starts_with(name);
        });
        check(relay!=rows.end(),std::string("Tunnel orbit missing from Screensaver forecast for ")+name);
        check(panel.select(F::legacy_sat_passes,relay->id)&&panel.map_caption().find(name)!=std::string::npos,
              std::string("Tunnel orbit missing from Screensaver preview for ")+name);
    }
    check(panel.select(F::satellite_orbit,"leo"),"Could not return to the LEO catalog view");
    panel.seek_map(0,false);
    for(const auto projection:{"flat","globe"}) {
        panel.select(F::legacy_sat_projection,projection);
        check(field(F::legacy_sat_projection).selected==projection,"Screensaver projection did not switch");
        const auto old_caption=panel.map_caption();
        bool selected=false;
        for(unsigned y=5;y<220&&!selected;y+=5)
            for(unsigned x=5;x<400&&!selected;x+=5)
                if(panel.map_click(x,y,400,220,panel.map_revision(),false,true)) {
                    selected=true;selected_x=x;selected_y=y;
                }
        check(selected&&!field(F::legacy_sat_list).selected.empty()&&panel.map_caption().starts_with("Live ")&&
              (std::string_view(projection)=="globe"||panel.map_caption()!=old_caption),
              "Screensaver map or globe did not select a visual target");
        check(panel.map_click(selected_x,selected_y,400,220,panel.map_revision(),false,true)&&
              field(F::legacy_sat_list).selected.empty(),"Screensaver did not toggle off the selected pin");
    }
    check(!panel.select(F::legacy_sat_operation,"data")&&!panel.edit(F::legacy_sat_latitude,"0"),
          "Screensaver accepted operating controls");
    const auto rev=panel.map_revision();
    utc+=5;panel.poll_screensaver();
    check(panel.map_revision()>rev&&!panel.tracking()&&accesses==0,"Screensaver refresh claimed hardware");
    panel.toggle_tracking();panel.apply();
    panel.poll(utc,{legacy::Mode::morse,700},false);
    check(!panel.tracking()&&!panel.can_send()&&accesses==0,"Screensaver entered radio operation");
    panel.show_screensaver(false);
    check(!panel.visible(),"Screensaver did not hide");
}
void test_gnss_station_application() {
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto field=[&](F f)->auto& {return fields[static_cast<std::size_t>(f)];};
    int radio_access=0;
    matrix_ui::SatelliteHardware hw;
    hw.discover=[&](auto,auto)->matrix_ui::Ic7100Usb {++radio_access;return {};};
    hw.playback=[&](const auto&)->matrix_ui::Ic7100Playback {++radio_access;return {};};
    legacy_ui::SatellitePanel panel(fields,hw);
    const auto chosen=std::chrono::steady_clock::now();
    panel.use_gnss_site(ScanStation{{35.123456,-105.654321,1600},26,chosen});
    check(panel.applied_site()&&std::abs(panel.applied_site()->latitude_deg-35.123456)<1e-9&&
          std::abs(panel.applied_site()->longitude_deg+105.654321)<1e-9&&radio_access==0,
          "GNSS application did not update the legacy map station without radio access");
    panel.begin_ft_scan({});
    check(panel.ft_station_label().ends_with("±50 mi"),
          "GNSS uncertainty radius was rounded downward");
    panel.end_ft_scan();
    panel.show(true);
    check(panel.select(F::legacy_sat_radius,"25")&&!panel.select(F::legacy_sat_radius,"12"),
          "Legacy station radius did not validate its options");
    panel.show(false);panel.show(true);
    check(field(F::legacy_sat_radius).selected=="25"&&panel.prediction_station({}).radius_miles==25,
          "Legacy lost the chosen radius on reload");
    panel.edit(F::legacy_sat_latitude,"40");
    check(!panel.can_use_gnss_site(),"GNSS application ignored a pending station edit");
    panel.show(false);
    check(radio_access==0,"GNSS station application claimed a radio endpoint");
}

void test_pass_list() {
    using datapump::gui::public_ft_activity;
    check(public_ft_activity(44909).contacts_per_run=="13"&&public_ft_activity(43803).contacts_per_run=="1.5"&&
          public_ft_activity(43700).contacts_per_run=="197"&&public_ft_activity(43803).rating=="FT Med"&&
          public_ft_activity(44881).rating=="FT V Low"&&public_ft_activity(44881).contacts_per_run.empty()&&
          public_ft_activity(39444).rating=="FT Rare"&&public_ft_activity(24278).rating=="FT N/A"&&
          public_ft_activity(101101).rating=="FT N/A"&&
          public_ft_activity(999999).rating=="FT ?","Public activity must distinguish reports, limits and missing evidence");
    for(const auto& m:catalog())check(public_ft_activity(m.norad).rating!="FT ?","Missing FT guidance");
    for(const auto& r:tunnel::relays())check(public_ft_activity(r.norad).rating=="FT N/A","Packet relay FT rating");
    using C=ui::Command;
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto field=[&](F f)->auto& {return fields[static_cast<std::size_t>(f)];};
    matrix_ui::SatelliteHardware hw;
    hw.discover=[](auto,auto)->matrix_ui::Ic7100Usb {throw std::runtime_error("Forecast opened a radio");};
    legacy_ui::SatellitePanel panel(fields,hw);
    panel.show(true);panel.toggle_tracking();
    const auto e=builtin_elements().at(44909);
    const Orbit orbit(e.line1,e.line2);
    const auto start=orbit.epoch_utc();
    const legacy::Config cw{legacy::Mode::morse,700};
    panel.poll(start,cw,false);
    panel.show_tab(C::legacy_sat_passes);
    auto& list=field(F::legacy_sat_passes);
    auto& bar=field(F::legacy_sat_history).scroll;
    const auto has=[&](std::string_view id) {return std::ranges::find(list.records,id,&ui::Record::id)!=list.records.end();};
    check(list.visible&&list.records.size()>10&&!panel.tracking(),"Missing day of predictions with tracking stopped");
    // Compare the same UTC, station and elevation cutoff in the two panels.
    // The compact and wide lists have different cells, but the physical
    // passes (including repeat visits of one spacecraft) must agree.
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> viewer_fields{};
    hw.satellite_clock=[&]{return start;};
    legacy_ui::SatellitePanel viewer(viewer_fields,hw);
    viewer.show_screensaver(true,panel.applied_site());
    const auto pass_ids=[](const auto& state) {
        std::vector<std::string> ids;
        for(const auto& row:state.records)if(row.enabled)ids.push_back(row.id);
        return ids;
    };
    const auto& forecast=viewer_fields[static_cast<std::size_t>(F::legacy_sat_passes)];
    const auto all=pass_ids(forecast);
    const auto check_ratings=[](const auto& passes,bool wide) {
        const auto head=std::ranges::find(passes.records,"head",&ui::Record::id);
        check(head!=passes.records.end()&&head->cells.at(5).text==(wide?"FT rating":"Rating"),
              "Pass list lacks a rating heading");
        for(const auto& row:passes.records)if(row.enabled) {
            const auto& rating=row.cells.at(5);
            check(rating.text.starts_with("FT ")&&rating.tone==ui::TextTone::data&&rating.bold&&
                  rating.x>=row.cells[0].x+row.cells[0].w&&rating.x+rating.w<=row.cells[1].x&&
                  rating.w>=int(rating.text.size())*(wide?8:7)&&
                  (wide||row.cells[4].x+row.cells[4].w<=400),
                  "Scrolled pass lost its rating label or clipped the forecast");
            if(row.id.starts_with("pass-44909-"))
                check(rating.text=="FT High"&&row.cells.at(6).text==(wide?"13":"13/run"),
                      "RS-44 lost its rating or measured contacts per run");
            if(row.id.starts_with("pass-62391-"))
                check(rating.text=="FT N/A","Beacon was assigned an FT popularity score");
        }
    };
    check_ratings(list,false);
    check_ratings(forecast,true);
    for(auto projection:{"globe","sky","flat"}) {
        viewer.select(F::legacy_sat_projection,projection);
        check_ratings(forecast,std::string_view(projection)=="flat");
    }
    const auto visible=pass_ids(list);
    check(visible==all,"Legacy shows "+std::to_string(visible.size())+" passes but Screensaver shows "+
          std::to_string(all.size())+" for the same station and day");
    const auto beacon=std::ranges::find_if(all,[](const auto& id){return id.starts_with("pass-62391-");});
    check(beacon!=all.end()&&field(F::legacy_sat_pass_scope).selected=="all"&&
          !panel.select(F::legacy_sat_pass_scope,"bad"),"Missing beacon-only pass or invalid filter accepted");
    const auto initial_status=field(F::legacy_sat_status).text;
    check(panel.select(F::legacy_sat_passes,*beacon)&&panel.map_caption().find("LASARsat")!=std::string::npos&&
          field(F::legacy_sat_operation).selected=="voice"&&field(F::legacy_sat_target).selected=="auto"&&
          field(F::legacy_sat_status).text==initial_status,"Preview of a beacon changed live voice settings");
    check(panel.select(F::legacy_sat_pass_scope,"radio")&&!has(*beacon)&&
          !panel.select(F::legacy_sat_passes,*beacon)&&list.selected.empty()&&bar.position==0&&
          panel.map_caption().starts_with("Live ")&&field(F::legacy_sat_status).text==initial_status,
          "Changing filter did not clear the excluded preview immediately");
    check(panel.select(F::legacy_sat_pass_scope,"all")&&pass_ids(list)==all,
          "Returning to all passes lost forecast rows");
    const auto ao=std::ranges::find_if(list.records,[](const auto& row){return row.id.starts_with("pass-7530-");});
    const auto& modes=field(F::legacy_sat_list).records;
    const auto a=index_of(7530);
    check(ao!=list.records.end()&&modes[a+1].cells.front().text=="AO-7 B"&&
          modes[a].cells.back().text!=modes[a+1].cells.back().text&&
          ao->cells.back().text==modes[a+1].cells.back().text,
          "Combined AO-7 forecast understated the higher-frequency Doppler allowance");
    const auto ao_id=ao->id;
    std::set<std::string> seen;
    long long last=0;
    for(const auto& row:list.records)if(row.enabled) {
        check(row.id.starts_with("pass-")&&seen.insert(row.id).second,"Duplicate or malformed pass");
        const auto rise=std::stoll(row.id.substr(row.id.rfind('-')+1));
        check(rise>=last&&rise<=start+86401&&
              row.cells[1].text.ends_with(satellite::station_clock({30.503322,-97.801092},rise).abbreviation),
              "Auto pass order, day boundary or station zone");
        last=rise;
    }
    check(!panel.select(F::legacy_sat_passes,"head")&&!panel.select(F::legacy_sat_passes,"pass-invalid"),
          "Header or invalid pass selected");
    // Select a different future spacecraft from the live Auto target.
    // Repainting the same instant with the slider must remove the emphasis
    // without changing the live choice or the radio status.
    const auto live=field(F::legacy_sat_status).text;
    const auto next=std::ranges::find_if(list.records,[&](const auto& r) {
        return r.enabled&&r.cells[4].text!="Now"&&
               (r.id.starts_with("pass-44909-")||r.id.starts_with("pass-43803-"))&&
               !live.starts_with(r.cells.front().text);
    });
    check(next!=list.records.end(),"Missing second satellite for preview");
    const auto id=next->id,name=next->cells.front().text;
    const auto snapshot=[&] {
        constexpr unsigned w=802,h=441;
        BitmapImage image(w,h,PixelFormat::rgb24);
        panel.map_bitmap(true).paint({w,h,{0,0,w,h},1,false,true},
            [&](unsigned x,unsigned y,PixelBlock b){image.blit(x,y,b);});
        return image;
    };
    for(const auto projection:{"flat","globe"}) {
        panel.select(F::legacy_sat_projection,projection);
        check(panel.select(F::legacy_sat_passes,id)&&bar.position>0&&
              panel.map_caption().starts_with("Preview "+name)&&list.selected==id,
              "Pass preview did not identify the selected satellite");
        const auto highlighted=snapshot();
        panel.seek_map(bar.position,false);
        check(list.selected.empty()&&!std::ranges::equal(highlighted.pixels(),snapshot().pixels())&&
              field(F::legacy_sat_target).selected=="auto"&&field(F::legacy_sat_status).text==live,
              "Preview emphasis missed the selected spacecraft or changed live tracking");
        panel.seek_map(0,false);
    }
    const auto pin=[&](int id){panel.select(F::legacy_sat_target,std::to_string(index_of(id)));};
    pin(7530);panel.poll(start,cw,false);
    const auto ao_row=[&] {return std::ranges::find(list.records,ao_id,&ui::Record::id);};
    check(pass_ids(list)==all&&ao_row()!=list.records.end()&&
          ao_row()->cells.back().text==modes[a+1].cells.back().text&&
          panel.select(F::legacy_sat_passes,ao_id)&&panel.map_caption().find("AO-7 ·")!=std::string::npos,
          "Pinning AO-7 A changed the combined pass or its Doppler allowance");
    check(panel.select(F::legacy_sat_pass_scope,"radio")&&list.selected==ao_id&&
          ao_row()!=list.records.end()&&ao_row()->cells.back().text==modes[a].cells.back().text&&
          panel.map_caption().find("AO-7 A")!=std::string::npos,
          "Matching the pinned AO-7 mode lost the pass or kept the combined allowance");
    panel.select(F::legacy_sat_pass_scope,"all");
    pin(44909);panel.poll(start+1,cw,false);
    check(pass_ids(list)==all&&panel.select(F::legacy_sat_passes,*beacon)&&
          field(F::legacy_sat_target).selected==std::to_string(index_of(44909)),
          "A radio pin changed the full forecast or a preview changed the pin");
    check(panel.select(F::legacy_sat_pass_scope,"radio")&&list.selected.empty()&&!has(*beacon),
          "Pinned radio filter retained an unrelated pass");
    auto site=Site{30.503322,-97.801092};
    site.altitude_m=terrain_height_m(site.latitude_deg,site.longitude_deg)+geoid_undulation_m(site);
    const auto expected=predict_passes(orbit,site,start+1,86400.,{},5.);
    check(!expected.empty()&&std::ranges::count(list.records,true,&ui::Record::enabled)==
          static_cast<std::ptrdiff_t>(expected.size()),"Match radio must show only the pinned target's passes");
    const auto& pass=expected.back();
    const auto row=list.records.back();
    check(row.cells[0].text==mode(44909).name&&
          row.cells[1].text.starts_with(station_time(site,pass.start_utc).substr(5,14))&&
          row.cells[2].text==std::to_string(std::lround(pass.peak_elevation_deg))+"°"&&
          row.cells[3].text.ends_with("s")&&row.cells[4].text.ends_with("m"),
          "Local start, peak, duration or countdown differs from propagation");
    const auto first_pass=std::ranges::find_if(list.records,[](const auto& r){return r.enabled;});
    const auto& satellites=field(F::legacy_sat_list).records;
    const auto satellite=std::ranges::find(satellites,std::to_string(index_of(44909)),&ui::Record::id);
    check(first_pass!=list.records.end()&&satellite!=satellites.end()&&
          first_pass->cells.size()==8&&row.cells.size()==8&&satellite->cells.size()==6,
          "Missing uncertainty or public activity line in the pass list");
    check(row.cells[5].text=="FT High"&&satellite->cells[4].text==row.cells[5].text,
          "Legacy Satellites and Passes disagree on public FT activity");
    const auto uncertainty=first_pass->cells.back().text;
    check(uncertainty.starts_with("Start ±")&&uncertainty.find("s")!=std::string::npos&&
          uncertainty.find("Doppler ±")!=std::string::npos&&uncertainty.find("Hz")!=std::string::npos&&
          uncertainty.find("orbit ")!=std::string::npos&&uncertainty.find("site ")!=std::string::npos&&
          uncertainty.ends_with("TLE")&&satellite->cells.back().text==uncertainty,
          "Satellite and next-pass uncertainty must describe the same prediction");
    const auto status=field(F::legacy_sat_status).text;
    check(panel.select(F::legacy_sat_passes,row.id)&&
          std::abs(bar.position-std::min(86400.,pass.peak_utc-start-1))<1&&
          panel.map_caption().starts_with("Preview")&&status==field(F::legacy_sat_status).text&&!panel.tracking(),
          "Pass selection must only move the preview");
    const auto preview=bar.position;
    check(panel.select(F::legacy_sat_pass_scope,"all")&&list.selected==row.id&&bar.position==preview&&
          panel.select(F::legacy_sat_pass_scope,"radio")&&list.selected==row.id&&bar.position==preview,
          "A still-visible pass lost its preview when the filter changed");
    panel.poll(pass.peak_utc,cw,false);
    check(has(row.id)&&std::ranges::find(list.records,row.id,&ui::Record::id)->cells[4].text=="Now",
          "Ongoing pass vanished at culmination");
    panel.poll(pass.end_utc+2,cw,false);
    check(!has(row.id)&&!panel.select(F::legacy_sat_passes,row.id),"Expired pass remained selectable");
    // The pass forecast follows the same lower receive cutoff as live
    // tracking, including the otherwise-hidden geometric tail below 0°.
    panel.select(F::legacy_sat_target,std::to_string(index_of(44909)));
    panel.select(F::legacy_sat_operation,"data");
    check(panel.select(F::legacy_sat_minimum,"-5"),"Legacy pass forecast omitted -5° receive selection");
    panel.poll(start+2,cw,false);
    const auto low_passes=predict_passes(orbit,panel.applied_site().value(),start+2,86400.,{},-5.);
    const auto listed_low=std::ranges::count_if(list.records,[](const auto& r) {
        return r.enabled&&r.id.starts_with("pass-44909-");
    });
    check(!low_passes.empty()&&listed_low==static_cast<std::ptrdiff_t>(low_passes.size()),
          "Legacy pass list did not include the complete -5° receive forecast");
    panel.select(F::legacy_sat_target,"auto");panel.select(F::legacy_sat_operation,"fm");
    panel.select(F::legacy_sat_minimum,"45");
    panel.poll(start+2,cw,false);
    for(const auto& r:list.records)if(r.enabled)
        check((r.id.starts_with("pass-27607-")||r.id.starts_with("pass-25544-")||
               r.id.starts_with("pass-101101-"))&&
              std::stoi(r.cells[2].text)>=45,"Mode or elevation change left stale passes");
    pin(43700);panel.poll(start+3,cw,false);
    check(has("no-pass"),"GEO below the horizon should have no pass");
    panel.show_tab(C::legacy_sat_setup);
    panel.edit(F::legacy_sat_latitude,"0");panel.edit(F::legacy_sat_longitude,"26");panel.apply();
    panel.show_tab(C::legacy_sat_passes);panel.poll(start+4,cw,false);
    check(has("pass-43700-continuous")&&list.records.back().cells[1].text=="Continuous"&&
          list.records.back().cells.back().text.starts_with("Start —")&&
          list.records.back().cells.back().text.find("Doppler ±")!=std::string::npos&&
          panel.select(F::legacy_sat_passes,"pass-43700-continuous")&&bar.position==0,
          "Site change failed to replace GEO forecast with continuous visibility");
    panel.poll(start+15*86400,cw,false);
    check(has("old-elements"),"Old predictions need a warning");
    panel.show(false);
}
void test_pass_list_expiring_adjustment() {
    // The corrected rise is about 617 s before this overhead crossing.
    constexpr double expiry=1800000600., now=expiry-1200.;
    Predictions saved;
    saved.elements=builtin_elements();
    const auto& e=saved.elements.at(44909);
    const Orbit orbit(e.line1,e.line2);
    const auto overhead=orbit.at(expiry,{});
    check(overhead.has_value(),"Missing expiry fixture position");
    const Site site{overhead->latitude_deg,overhead->longitude_deg,0};
    const Adjustment adjustment{100.,0.,expiry-Adjustment::lifetime};
    saved.site=site;
    saved.adjustments.emplace(44909,adjustment);
    save_predictions(prediction_directory(),saved,now);
    const auto loaded=load_latest(prediction_directory());
    check(loaded.adjustments.contains(44909)&&loaded.adjustments.at(44909)==adjustment,
          "Expiry fixture did not load its correction");

    const auto split=predict_passes(orbit,site,now,7200.,adjustment,5.);
    const auto plain=predict_passes(orbit,site,now,7200.,{},5.);
    check(split.size()>=2&&!plain.empty()&&split[0].start_utc>now&&
          std::abs(split[0].end_utc-expiry)<0.1&&
          std::abs(split[1].start_utc-expiry)<0.1&&
          !split[0].continuous&&!split[1].continuous&&
          std::abs(split[0].start_utc-plain[0].start_utc)>1.,
          "Shared prediction must split at expiry and use the saved phase correction");
    const auto corrected=adjusted_position(orbit,expiry,site,adjustment);
    const auto uncorrected=adjusted_position(orbit,expiry,site,{});
    check(corrected&&uncorrected&&corrected->elevation_deg>5&&uncorrected->elevation_deg>5,
          "Both geometries must remain visible at expiry");

    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    matrix_ui::SatelliteHardware hw;
    hw.discover=[](auto,auto)->matrix_ui::Ic7100Usb {throw std::runtime_error("Forecast opened a radio");};
    legacy_ui::SatellitePanel panel(fields,hw);
    panel.show(true);panel.toggle_tracking();
    panel.select(F::legacy_sat_target,std::to_string(index_of(44909)));
    panel.poll(now,legacy::Config{legacy::Mode::morse,700},false);
    panel.show_tab(ui::Command::legacy_sat_passes);
    const auto& rows=fields[static_cast<std::size_t>(F::legacy_sat_passes)].records;
    const auto id=[](double t){return "pass-44909-"+std::to_string(std::llround(t));};
    const auto first=std::ranges::find(rows,id(split[0].start_utc),&ui::Record::id);
    check(first!=rows.end()&&first->enabled&&first->cells[2].text=="90°"&&first->cells[3].text=="18m38s",
          "Display did not keep the corrected rise, combined duration and higher peak");
    check(std::ranges::find(rows,id(split[1].start_utc),&ui::Record::id)==rows.end(),
          "One visible window was displayed as two at correction expiry");
    panel.show(false);
}
void test_sky() {
    using legacy_ui::visibility_radius;
    check(legacy_ui::receive_elevation_allowed(-5.,-5.)&&
          legacy_ui::receive_elevation_allowed(0.,-5.)&&
          !legacy_ui::receive_elevation_allowed(-5.01,-5.)&&
          !legacy_ui::receive_elevation_allowed(-4.,0.)&&
          legacy_ui::transmit_elevation_allowed(0.)&&
          !legacy_ui::transmit_elevation_allowed(-.01),
          "Legacy receive may extend to −5° while transmit stays above the horizon");
    const double horizon=visibility_radius(600,0),high=visibility_radius(600,20);
    check(std::abs(horizon-std::acos(6371./6971))<1e-9&&high<horizon&&high>0&&
          visibility_radius(-1,0)==0&&visibility_radius(600,90)==0,"Legacy visibility footprint limits");
    const auto elevation=std::atan2(6971*std::cos(high)-6371,6971*std::sin(high));
    check(std::abs(elevation*180/std::numbers::pi-20)<1e-8,"minimum elevation on footprint");

    for(int norad:{24278,7530}) {
        const auto e=builtin_elements().at(norad);
        const Orbit orbit(e.line1,e.line2);
        // Map snapshots advance on UTC second boundaries. Anchor the
        // +0.4 s CAT poll inside the same second for every element epoch.
        auto utc=std::floor(orbit.epoch_utc());
        auto subpoint=orbit.at(utc,{});
        for(int n=0;n<120&&subpoint&&sunlight_fraction(*subpoint,utc)<.99;++n) {
            utc+=60;subpoint=orbit.at(utc,{});
        }
        check(subpoint&&sunlight_fraction(*subpoint,utc)>=.99,"illuminated fixture pass");
        matrix_ui::SatelliteHardware hw;
        hw.discover=[](auto,auto){return matrix_ui::Ic7100Usb{{},{},{},{},"Fixture USB is disconnected"};};
        std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields;
        auto field=[&](F f)->auto& {return fields[static_cast<std::size_t>(f)];};
        legacy_ui::SatellitePanel panel(fields,hw);
        panel.show(true);
        check(std::ranges::find(field(F::legacy_sat_minimum).options,"-5",&ui::Option::id)!=
              field(F::legacy_sat_minimum).options.end(),
              "Legacy elevation selection omitted −5° reception");
        check(panel.tab()==ui::Command::legacy_sat_satellites&&field(F::legacy_sat_list).visible&&!field(F::legacy_sat_detail).visible,
              "live pass list must be primary");
        panel.show_tab(ui::Command::legacy_sat_setup);
        check(panel.tab()==ui::Command::legacy_sat_setup&&!field(F::legacy_sat_list).visible&&field(F::legacy_sat_detail).visible&&
              field(F::legacy_sat_minimum).visible,"station details behind setup");
        panel.edit(F::legacy_sat_latitude,std::to_string(subpoint->latitude_deg));
        panel.edit(F::legacy_sat_longitude,std::to_string(subpoint->longitude_deg));
        panel.apply();panel.show_tab(ui::Command::legacy_sat_satellites);
        legacy::Config cw{legacy::Mode::morse,700};
        panel.select(F::legacy_sat_operation,"data");
        panel.poll(utc,cw,false);
        const auto& status=field(F::legacy_sat_status).text;
        check(field(F::legacy_sat_target).selected=="auto"&&status.starts_with(mode(norad).name)&&
              status.find("Fixture USB is disconnected")!=std::string::npos&&
              std::ranges::count(status,'\n')<=2,"CW Auto must include illuminated "+std::string(mode(norad).name));
        const auto automatic_norad=panel.satellite_norad();
        check(automatic_norad&&catalog()[*panel.scale_index()].norad==*automatic_norad,
              "Auto did not expose its effective tracked satellite identity");
        constexpr unsigned w=720,h=400;
        const auto r=legacy_ui::map_viewport(w,h);
        const unsigned x=std::lround(r.x+(subpoint->longitude_deg+180)*(r.width-1)/360.);
        const unsigned y=std::lround(r.y+(90-subpoint->latitude_deg)*(r.height-1)/180.);
        auto revision=panel.map_revision();
        check(revision&&panel.map_caption().find("5°")!=std::string::npos,"live map while radio is absent");
        panel.poll(utc+.4,cw,false);
        check(panel.map_revision()==revision,"do not invalidate a map click at every CAT poll");
        panel.refresh(false);
        check(!panel.map_click(x,y,w,h,revision)&&!panel.map_click(x,y,w,h,revision,true),
              "no retuning or site edits from map while sending");
        panel.refresh(true);
        check(panel.map_click(x,y,w,h,revision)&&field(F::legacy_sat_target).selected==std::to_string(index_of(norad)),
              "satellite marker did not pin corresponding target");
        check(panel.satellite_norad()==norad,
              "Pinned satellite identity was lost while the radio was disconnected");
        check(!panel.map_click(x,y,w,h,revision,true),"new selection invalidates previous snapshot");
        panel.poll(utc+1,cw,false);
        check(!panel.map_click(x,y,w,h,revision)&&!panel.map_click(x,0,w,h,panel.map_revision(),true),
              "stale or letterboxed map click accepted");
        const std::array<legacy_ui::MapPoint,1> reports{{{0,0}}};
        check(panel.map_reports(reports,1)&&!panel.map_reports(reports,1)&&
              panel.map_caption().find("1 Legacy report")!=std::string::npos,"visible Legacy reports overlay");
        const auto snapshot=panel.map_bitmap();
        check(panel.map_reports({},2)&&panel.map_caption().find("0 Legacy reports")!=std::string::npos,
              "clearing stations removes reports");
        BitmapImage image(w,h,PixelFormat::rgb24);
        snapshot.paint({w,h,{0,0,w,h},1,false,true},[&](unsigned px,unsigned py,PixelBlock b){image.blit(px,py,b);});
        const auto& rgb=image.pixels();
        const auto center=((h/2)*w+w/2)*3;
        check(rgb[center+1]>200&&rgb[center]<100&&rgb[center+2]<160,"immutable map must draw a green QTH dot");
        check(panel.map_click(w/2,h/2,w,h,panel.map_revision(),true)&&
              std::abs(std::stod(field(F::legacy_sat_latitude).text))<1&&
              std::abs(std::stod(field(F::legacy_sat_longitude).text))<1,"right click updates observer");
        panel.show(false);
    }

    // Legacy remains selectable in a deep-cold interval found dynamically
    // from the actual built-in AO-73 orbit, independent of the Matrix policy.
    {
        using namespace datapump::satellite;
        const Orbit orbit(builtin_elements().at(39444));
        double cold_utc=0.;
        for(double t=orbit.epoch_utc();t<orbit.epoch_utc()+3*86400.;t+=30.)
            if(!ao73_thermal_eligible(orbit,t)&&sunlight_fraction(orbit.at(t,{}).value(),t)==0.) {
                cold_utc=t;break;
            }
        check(cold_utc>0.,"built-in AO-73 orbit lacks a simulated deep-cold interval");
        const auto subpoint=orbit.at(cold_utc,{});
        check(subpoint&&sunlight_fraction(*subpoint,cold_utc)==0.&&
              !ao73_thermal_eligible(orbit,cold_utc),"AO-73 cold fixture is not thermally excluded for Matrix");
        const auto radio=std::make_shared<fixture::FakeRadio>();
        matrix_ui::SatelliteHardware hw;
        hw.monitor=std::make_shared<Monitor>([radio]{return std::make_unique<fixture::LocalRadio>(radio);});
        hw.discover=[](auto,auto){return matrix_ui::Ic7100Usb{"/dev/ttyUSB2","hw:CARD=RIG,DEV=0","paired","1",{}};};
        hw.playback=[](auto const&){return matrix_ui::Ic7100Playback{"fake PCM",false};};
        std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
        auto field=[&](F f)->auto& {return fields[static_cast<std::size_t>(f)];};
        legacy_ui::SatellitePanel panel(fields,hw);
        panel.show(true);
        panel.edit(F::legacy_sat_latitude,std::to_string(subpoint->latitude_deg));
        panel.edit(F::legacy_sat_longitude,std::to_string(subpoint->longitude_deg));
        panel.apply();
        check(panel.select(F::legacy_sat_target,std::to_string(index_of(39444)))&&
              panel.select(F::legacy_sat_operation,"data"),"Legacy could not select cold AO-73");
        legacy::Settings rx;
        rx.config={legacy::Mode::morse,700};
        for(int i=0;i<100&&!rx.satellite_if;++i) {
            panel.poll(cold_utc+.05*i,rx.config,false);
            if(!panel.configure(rx,false))std::this_thread::sleep_for(10ms);
        }
        check(rx.satellite_if&&std::ranges::find(rx.if_offsets,12000)!=rx.if_offsets.end()&&
              !radio->key_entered,"Cold Legacy AO-73 did not acquire the positive IF search extension");
        check(field(F::legacy_sat_status).text.starts_with("AO-73")&&
              field(F::legacy_sat_status).text.find("Eclipse")==std::string::npos&&
              field(F::legacy_sat_status).text.find("\nRX ")!=std::string::npos,
              "Legacy applied Matrix's cold AO-73 scheduling exclusion");
        const auto extended=panel.scale_if_search_hz();
        check(extended&&.5*(extended->first+extended->second)==145965300.,
              "Legacy IF overlay lost the AO-73 thermal extension");
        const auto shoulder=satellite_scale_at(mode(39444),145975123.,{.wide_if=true});
        check(shoulder&&panel.tune_scale(*shoulder)&&!panel.can_send()&&!panel.scale_if_search_hz(),
              "AO-73 shoulder refused or stale split and search remained valid");
        rx.satellite_if={};
        for(int i=0;i<100&&!rx.satellite_if;++i) {
            panel.poll(cold_utc+6.+.05*i,rx.config,false);
            if(!panel.configure(rx,false))std::this_thread::sleep_for(10ms);
        }
        const auto centered=panel.scale_if_search_hz();
        check(rx.satellite_if&&centered&&.5*(centered->first+centered->second)==145975123.&&
              panel.scale_hz()==145975123.&&!panel.can_send()&&!panel.configure(rx,true)&&
              !radio->split&&!radio->key_entered&&
              field(F::legacy_sat_status).text.find("RX only · acquisition edge")!=std::string::npos,
              "AO-73 applied its thermal displacement twice or retained an uplink on the IF shoulder");
        panel.show(false);
    }
}
void test_globe_scan() {
    const auto* rs=legacy::satellite_frequency(44909,legacy::Mode::ft4);
    const auto* ft8=legacy::satellite_frequency(44909,legacy::Mode::ft8);
    check(rs&&ft8,"Missing RS-44 scan presets");
    const auto e=builtin_elements().at(44909);
    const Orbit orbit(e.line1,e.line2);
    const auto now=orbit.epoch_utc();
    const auto overhead=orbit.at(now,{});
    check(overhead.has_value(),"RS-44 scan orbit");
    const auto radio=std::make_shared<fixture::FakeRadio>();
    const auto monitor=std::make_shared<Monitor>([radio]{return std::make_unique<fixture::LocalRadio>(radio);});
    unsigned probes=0;
    matrix_ui::SatelliteHardware hw{monitor,[&](auto,auto serial) {
        ++probes;check(serial=="station","scanner lost pinned station");
        return matrix_ui::Ic7100Usb{"/dev/ttyUSB7","hw:CARD=SCAN,DEV=0","station","1",{}};
    },[](auto const&){return matrix_ui::Ic7100Playback{"fixture",false};}};
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields;
    auto field=[&](F f)->auto& {return fields[static_cast<std::size_t>(f)];};
    legacy_ui::SatellitePanel panel(fields,hw);
    (void)panel.scan_available(*rs,now);
    check(!probes&&panel.scan_pin("station")&&!panel.scan_pin("replacement")&&panel.scan_serial()=="station",
          "scan lookahead must stay offline and preserve device identity");
    panel.show(true);
    panel.edit(F::legacy_sat_latitude,std::to_string(overhead->latitude_deg));
    panel.edit(F::legacy_sat_longitude,std::to_string(overhead->longitude_deg));
    panel.edit(F::legacy_sat_offset,"123");
    check(!panel.scan_ready()&&!panel.scan_prepare(*rs),"scanner ignored pending station edits");
    panel.apply();
    check(panel.scan_available(*rs,now)&&!panel.scan_available(*rs,now+orbit.period_seconds()/2),
          "scanner selected a satellite below the horizon or skipped an overhead pass");
    const auto rate=panel.ft_position(*rs,now);
    const auto midpoint=orbit.at(now+2.52,{overhead->latitude_deg,overhead->longitude_deg,0});
    check(rate&&midpoint&&std::abs(rate->range_rate_km_s-midpoint->range_rate_km_s)<.005&&
          !panel.ft_calibration_available(*ft8,now)&&
          !panel.ft_position(*rs,now+orbit.period_seconds()/2)&&!probes,
          "FT4 survey lost fresh RS-44 predictions, accepted a hidden relay or touched the radio");
    check(panel.scan_prepare(*rs)&&!panel.scan_tuned(*rs)&&field(F::legacy_sat_offset).text.empty()&&
          field(F::legacy_sat_offset).transient_text=="Auto",
          "failed to prepare automatic satellite scan dial");
    const auto index=std::to_string(index_of(44909));
    legacy::Config config{legacy::Mode::ft4,1500};
    const auto power=radio->power;
    const auto other=radio->frequency[1];
    for(int i=0;i<100&&!panel.scan_tuned(*rs);++i) {
        panel.poll(now+i*.26,config,false);
        std::this_thread::sleep_for(10ms);
    }
    legacy::Settings rx;
    check(panel.scan_tuned(*rs)&&panel.scan_prepare(*rs)&&panel.scan_tuned(*rs)&&!panel.scan_ptt()&&
          !panel.scan_tuned(*ft8)&&!panel.can_send()&&!panel.configure(rx,true)&&
          panel.configure(rx,false)&&rx.device=="hw:CARD=SCAN,DEV=0"&&field(F::legacy_sat_target).selected==index&&
          field(F::legacy_sat_status).text.find("Auto -1700 Hz")!=std::string::npos,
          "wrong scan mode, device, receive-only discipline or Doppler window");
    {
        std::lock_guard lock(radio->mutex);
        check(radio->if_output&&radio->mode[0]==fixture::FakeRadio::Bytes{5,0,1}&&
              rx.satellite_if&&rx.if_offsets.size()>=3&&!radio->split&&!radio->key_entered&&
              radio->power==power&&radio->frequency[1]==other,
              "receive scan lost wide FT reception, changed the TX VFO, armed split, set RF power or keyed");
    }
    const auto rev=panel.map_revision();
    panel.refresh(false);
    check(panel.select(F::legacy_sat_projection,"globe")&&panel.map_revision()>rev&&
          field(F::legacy_sat_rotation).enabled&&
          !panel.select(F::legacy_sat_rotation,"invalid"),"globe controls while live controls locked");
    constexpr unsigned w=801,h=441;
    const auto snapshot=[&] {
        BitmapImage image(w,h,PixelFormat::rgb24);
        panel.map_bitmap(true).paint({w,h,{0,0,w,h},1,false,true},
            [&](unsigned x,unsigned y,PixelBlock b){image.blit(x,y,b);});
        return image;
    };
    const auto live=snapshot();
    const auto live_status=field(F::legacy_sat_status).text;
    const auto live_target=field(F::legacy_sat_target).selected;
    check(field(F::legacy_sat_history).enabled&&field(F::legacy_sat_history).scroll.maximum==86400,
          "Legacy map needs a 24-hour preview even without simulation");
    panel.seek_map(21600,false);
    const auto future=snapshot();
    check(field(F::legacy_sat_history).scroll.position==21600&&
          panel.map_caption().find(" · left edge for live")!=std::string::npos&&
          !std::ranges::equal(live.pixels(),future.pixels())&&
          field(F::legacy_sat_status).text==live_status&&field(F::legacy_sat_target).selected==live_target&&
          panel.scan_tuned(*rs)&&!panel.map_click(400,220,w,h,panel.map_revision(),true,true),
          "Preview must change the map without changing the live radio or station");
    panel.seek_map(0,false);
    check(field(F::legacy_sat_history).scroll.position==0&&panel.map_caption().starts_with("Live")&&
          std::ranges::equal(live.pixels(),snapshot().pixels())&&panel.scan_tuned(*rs),
          "Returning to live failed to restore the map or interrupted tracking");
    check(panel.select(F::legacy_sat_orbit,"geo")&&panel.scan_tuned(*rs)&&
          !std::ranges::equal(live.pixels(),snapshot().pixels())&&field(F::legacy_sat_target).selected==live_target,
          "GEO did not immediately replace the display while keeping the LEO radio target");
    check(panel.select(F::legacy_sat_orbit,"leo")&&std::ranges::equal(live.pixels(),snapshot().pixels())&&
          panel.scan_tuned(*rs),"Returning to LEO changed live tracking or left stale GEO pins");
    const auto unrotated=snapshot();
    const auto press=panel.map_revision();
    check(!panel.map_drag(400,220,w,h,press,false,true)&&panel.map_drag(500,230,w,h,press,true,true)&&
          panel.map_revision()>press&&panel.scan_tuned(*rs),"drag failed or interrupted a tuned scan");
    const auto rotated=snapshot();
    check(!std::ranges::equal(unrotated.pixels(),rotated.pixels()),"rotation did not move the Earth");
    panel.refresh(true);
    check(!panel.map_click(500,230,w,h,panel.map_revision(),false,true),"globe drag retargeted the radio");
    check(panel.select(F::legacy_sat_rotation,"home")&&panel.map_caption().find("altitude")==std::string::npos&&
          panel.scan_tuned(*rs),
          "display changes must leave the real pass untouched");
    panel.scan_finish();
    check(!panel.scan_tuned(*rs)&&field(F::legacy_sat_target).selected=="auto"&&
          field(F::legacy_sat_operation).selected=="voice"&&field(F::legacy_sat_offset).text=="123"&&
          field(F::legacy_sat_offset).transient_text.empty(),
          "scan failed to restore the original operation and offset");
    panel.toggle_tracking();
    check(!panel.scan_ready()&&!panel.scan_prepare(*rs),"scan restarted explicitly stopped tracking");
    panel.poll(now,config,false);
    const auto pick=panel.map_revision();
    check(!panel.map_click(1,1,w,h,pick,true,true)&&!panel.map_click(w/2,h/2,w,h,press,true,true),
          "globe accepted a pick in space or on a stale frame");
    check(!panel.map_drag(w/2,h/2,w,h,pick,false,true)&&panel.map_click(w/2,h/2,w,h,pick,false,true)&&
          field(F::legacy_sat_target).selected==index,"expanded globe subpoint did not pin RS-44");
    panel.poll(now+1,config,false);
    check(panel.map_click(w/2,h/2,w,h,panel.map_revision(),false,true)&&
          field(F::legacy_sat_target).selected=="auto","clicking the pinned Legacy satellite did not unpin it");
    panel.poll(now+2,config,false);
    check(panel.map_click(w/2,h/2,w,h,panel.map_revision(),false,true)&&
          field(F::legacy_sat_target).selected==index,"clicking the unpinned Legacy satellite did not select it again");
    panel.poll(now+3,config,false);
    check(panel.select(F::legacy_sat_rotation,"east")&&panel.select(F::legacy_sat_rotation,"east")&&
          panel.map_click(w/2,h/2,w,h,panel.map_revision(),true,true)&&
          std::abs(std::remainder(std::stod(field(F::legacy_sat_longitude).text)-overhead->longitude_deg-60.,360.))<.01,
          "repeated camera controls or inverse globe projection failed");
    check(panel.select(F::legacy_sat_projection,"flat")&&
          !field(F::legacy_sat_rotation).enabled,"2D mode left globe settings active");
    for(const auto& entry:legacy::frequencies())if(entry.satellite_norad==7530) {
        panel.preset(entry);
        const auto& selected=catalog()[std::stoul(field(F::legacy_sat_target).selected)];
        check(selected.norad==7530&&std::abs(double(entry.dial_hz)+2000-selected.downlink_hz)<.001&&
              panel.requested_profile()==entry.profile,"AO-7 A and B presets alias each other");
    }
    panel.show(false);
}
void test_ft_scan_context() {
    const auto* rs=legacy::satellite_frequency(44909,legacy::Mode::ft4);
    check(rs,"Missing RS-44 FT4 scan preset");
    const auto e=builtin_elements().at(44909);
    const Orbit orbit(e.line1,e.line2);
    const auto utc=orbit.epoch_utc();
    const auto p=orbit.at(utc,{});
    check(p.has_value(),"RS-44 scan context orbit");
    auto radio=std::make_shared<fixture::FakeRadio>();
    auto monitor=std::make_shared<Monitor>([radio]{return std::make_unique<fixture::LocalRadio>(radio);});
    matrix_ui::SatelliteHardware hw{monitor,[](auto,auto) {
        return matrix_ui::Ic7100Usb{"/dev/ttyUSB8","hw:CARD=SCAN,DEV=0","paired","1",{}};
    },[](auto const&){return matrix_ui::Ic7100Playback{"fixture",false};}};
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields;
    auto field=[&](F f)->auto& {return fields[static_cast<std::size_t>(f)];};
    legacy_ui::SatellitePanel panel(fields,hw);
    panel.show(true);
    panel.toggle_tracking();
    panel.edit(F::legacy_sat_offset,"345");
    panel.show(false);
    check(!panel.tracking()&&!panel.scan_ready(),"Expected a stopped tracker with a pending offset");
    const auto original_operation=field(F::legacy_sat_operation).selected;
    const auto original_target=field(F::legacy_sat_target).selected;
    const auto original_offset=field(F::legacy_sat_offset).text;
    const auto chosen=std::chrono::steady_clock::now();
    const ScanStation station{{p->latitude_deg,p->longitude_deg,0},5,chosen};
    legacy_ui::SatellitePanel::FtMap view;
    panel.update_ft_map(view,utc,station,{},nullptr,chosen);
    check(view.targets==6&&view.receiver.site==station.site&&view.caption.find("RS-44")!=std::string::npos&&
          !panel.visible()&&!panel.scan_ready()&&!panel.tracking()&&panel.ft_station_label().empty(),
          "Preview must use direct FT4 spacecraft once each and leave stopped tracking alone");
    const auto verify_pins=[&](double time) {
        constexpr unsigned w=3600,h=1824;
        const auto rect=legacy_ui::map_viewport(w,h);
        // Test actual projected positions, including a below-horizon
        // spacecraft. A full catalog or two AO-7 pins cannot fit this set.
        for(int id:{44909,43803,39444,44881,7530,24278}) {
            const auto tle=builtin_elements().at(id);
            const auto pos=Orbit(tle.line1,tle.line2).at(time,station.site);
            check(pos.has_value(),"Missing test orbit");
            const auto x=std::lround(rect.x+(rect.width-1)*(pos->longitude_deg+180)/360.);
            const auto y=std::lround(rect.y+(rect.height-1)*(90-pos->latitude_deg)/180.);
            const auto hit=view.sky.target(x,y,w,h);
            check(hit&&catalog()[*hit].norad==id,"Misplaced or missing FT4 map pin "+std::to_string(id));
        }
    };
    verify_pins(utc);
    const auto x=legacy::frequencies();
    const auto rs_index=std::size_t(std::ranges::find_if(x,[](const auto& r){
        return r.satellite_norad==44909&&r.profile==legacy::Mode::ft4;
    })-x.begin());
    check(rs_index<x.size(),"Missing RS-44 FT4 survey index");
    legacy_ui::FtScan search(true);
    search.finish(rs_index,chosen,0,true);
    panel.update_ft_map(view,utc+1,station,{},&search,chosen+1s);
    check(view.targets==6&&view.caption.find("RS-44")==std::string::npos,
          "Map advertised a timing attempt during a failed tune cooldown");
    panel.update_ft_map(view,utc+32,station,{},&search,chosen+32s);
    check(view.caption.find("RS-44")!=std::string::npos,"Expired cooldown hid a usable target");
    verify_pins(utc+32);
    panel.begin_ft_scan(station);
    check(panel.scan_ready()&&panel.ft_station_label().starts_with("Matrix ")&&
          panel.ft_station_label().find("±5 mi")!=std::string::npos,
          "One-click FT scan did not accept the selected Matrix station");
    panel.ft_region(ScanStation{{-30,120,0},200,chosen+std::chrono::seconds(1)});
    check(panel.ft_station_label().starts_with("Matrix ")&&
          panel.ft_station_label().find("±5 mi")!=std::string::npos,
          "Uncorroborated reports replaced an explicitly selected Matrix site");
    panel.ft_region(ScanStation{{p->latitude_deg,p->longitude_deg,0},200},true);
    check(panel.ft_station_label().starts_with("Matrix "),
          "A compatible but much broader estimate displaced a precise site");
    panel.show(true);
    check(panel.ft_calibration_available(*rs,utc)&&panel.scan_prepare(*rs),
          "FT scan could not borrow receive tracking with normal tracking stopped");
    legacy::Config config{legacy::Mode::ft4,1500};
    for(int i=0;i<100&&!panel.scan_tuned(*rs);++i) {
        panel.poll(utc+i*.26,config,false);
        std::this_thread::sleep_for(10ms);
    }
    check(panel.scan_tuned(*rs)&&!panel.scan_ptt()&&!panel.can_send(),
          "FT scan failed to tune the selected satellite in receive-only mode");
    panel.ft_region(ScanStation{{-30,120,0},200},true);
    check(panel.ft_station_label().starts_with("Matrix ")&&panel.scan_tuned(*rs),
          "A location change interrupted an active satellite capture");
    {
        std::lock_guard lock(radio->mutex);
        check(!radio->split&&!radio->key_entered&&!radio->frequency[0].empty(),
              "FT scan keyed or split the radio");
    }
    panel.show(false);
    check(!panel.scan_tuned(*rs)&&field(F::legacy_sat_operation).selected==original_operation&&
          field(F::legacy_sat_target).selected==original_target&&
          field(F::legacy_sat_offset).text==original_offset,
          "Leaving the FT scan failed to restore the operator satellite configuration");
    panel.end_ft_scan();
    check(!panel.tracking()&&!panel.scan_ready(),"FT scan re-enabled ordinary satellite tracking");
    // Same receiver directly beneath the predicted path each time. A
    // usable two-week forecast must reach both the map and the scanner.
    for(int age:{14,18}) {
        const auto at=utc+age*86400.;
        const auto sub=orbit.at(at,{}).value();
        const ScanStation under{{sub.latitude_deg,sub.longitude_deg,0},5,chosen};
        panel.begin_ft_scan(under);
        panel.update_ft_map(view,at,under,{},nullptr,chosen);
        check(panel.ft_calibration_available(*rs,at)==(age==14)&&
              (view.caption.find("RS-44")!=std::string::npos)==(age==14),
              "FT4 scanner and map disagreed with the RS-44 listening horizon");
        panel.end_ft_scan();
    }
    panel.begin_ft_scan(ScanStation{{30,-97,0},500,chosen});
    panel.ft_region(ScanStation{{30,-97,0},200});
    check(panel.ft_station_label().starts_with("Matrix "),"Single-band estimate displaced configured area");
    panel.ft_region(ScanStation{{31,-97,0},200},true);
    check(panel.ft_station_label().starts_with("VHF estimate refines Matrix "),"Corroborated local evidence did not narrow a wide area");
    panel.ft_region(ScanStation{{36,-97,0},200},true);
    check(panel.ft_station_label().starts_with("VHF estimate refines Matrix 36.00,"),
          "A partially overlapping but narrower area had to fit completely inside the declaration");
    panel.ft_region(ScanStation{{0,10,0},200},true);
    check(panel.ft_station_label().starts_with("VHF estimate overrides Matrix 0.00,10.00"),
          "Disjoint corroborated location left the inaccurate site active");
    panel.ft_region({});
    check(panel.ft_station_label().ends_with("±500 mi"),"Old estimates survived region expiry");
    panel.end_ft_scan();

    // A wrong, nominally precise station on the other side of the Earth.
    // Use real grid clustering, actual SGP4 geometry and the 250 Hz gate.
    const auto saved=panel.applied_site();
    const ScanStation wrong{{-31,82.5,0},5,chosen};
    panel.begin_ft_scan(wrong);
    const double window=utc+43755;
    check(!panel.scan_available(*rs,window),"The wrong station could already see RS-44");
    panel.update_ft_map(view,window,station,{},nullptr,chosen);
    check(view.receiver.site==wrong.site&&view.caption.find("RS-44")==std::string::npos,
          "Active scan preview ignored the chosen out-of-range station");
    legacy_ui::FtRegion area;
    for(unsigned i=0;i<8;++i) {
        // EM00, EM01, EM10 and EM11, centered near 31 N, 97.5 W.
        const unsigned grid=(4*18+12)*100+(i<2?0:10)+i%2+1;
        const unsigned slot=1+(i>=3)+(i>=5);
        area.observe(200+i,grid,i<5?144174000:432174000,15000*slot,chosen+15s*slot);
    }
    const auto estimate=area.estimate(chosen+46s);
    check(estimate&&estimate->corroborated&&estimate->radius_miles==200,
          "Multi-band grid evidence did not qualify");
    panel.ft_region(ScanStation{estimate->site,estimate->radius_miles},estimate->corroborated);
    check(panel.ft_station_label().starts_with("VHF estimate overrides Matrix ")&&
          panel.ft_station_label().ends_with("±200 mi")&&panel.ft_calibration_available(*rs,window),
          "Wrong five-mile declaration or full-speed bound blocked the estimated RS-44 pass");
    panel.update_ft_map(view,window,wrong,{},nullptr,chosen+46s);
    check(view.receiver.site==estimate->site&&view.receiver.radius_miles==200&&
          view.caption.find("RS-44")!=std::string::npos,
          "World map disagreed with the effective receive site or the FT4 pass gate");
    const auto rate=panel.ft_position(*rs,window);
    const auto midpoint=orbit.at(window+2.52,estimate->site);
    check(rate&&midpoint&&std::abs(rate->range_rate_km_s-midpoint->range_rate_km_s)<1.e-8,
          "The FT frequency correction used a different station from pass selection");
    check(!panel.ft_calibration_available(*rs,window-500),
          "A broad received region bypassed the Doppler uncertainty screen near culmination");
    panel.update_ft_map(view,window-500,wrong,{},nullptr,chosen+47s);
    check(view.caption.find("RS-44")==std::string::npos,"Map ignored the Doppler uncertainty gate");
    panel.ft_region({});
    check(!panel.scan_available(*rs,window)&&panel.ft_station_label().starts_with("Matrix "),
          "Expiring the evidence did not restore the original scan location");
    panel.end_ft_scan();
    check(panel.applied_site()==saved,"Received geography changed the ordinary station");
}
void test_ft_radio_hold(bool split) {
    auto radio=std::make_shared<fixture::FakeRadio>();
    auto monitor=std::make_shared<Monitor>([radio]{return std::make_unique<fixture::LocalRadio>(radio);});
    auto usb=matrix_ui::Ic7100Usb{"/dev/ttyUSB3","hw:CARD=RIG,DEV=0","paired","1",{}};
    matrix_ui::SatelliteHardware hw{monitor,[&](auto,auto){return usb;},
        [](auto const&){return matrix_ui::Ic7100Playback{"fake PCM",false};}};
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields;
    legacy_ui::SatellitePanel panel(fields,hw);
    panel.show(true);
    const auto e=builtin_elements().at(43803);
    const Orbit orbit(e.line1,e.line2);
    const auto epoch=static_cast<long long>(orbit.epoch_utc()/15)*15;
    const auto p=orbit.at(epoch+3.,{});
    const auto jo_index=std::to_string(index_of(43803));
    const auto rs_index=std::to_string(index_of(44909));
    check(fields[static_cast<std::size_t>(F::legacy_sat_trim_target)].selected==jo_index,
          "default trim target");
    panel.edit(F::legacy_sat_tx_trim,"+125");
    check(!panel.select(F::legacy_sat_trim_target,rs_index),"discarded pending calibration");
    panel.apply();
    check(panel.select(F::legacy_sat_trim_target,rs_index),"select RS-44 trim");
    panel.edit(F::legacy_sat_rx_trim,"-1900");
    panel.apply();
    check(panel.select(F::legacy_sat_trim_target,jo_index)&&
          fields[static_cast<std::size_t>(F::legacy_sat_tx_trim)].text=="125.0"&&
          fields[static_cast<std::size_t>(F::legacy_sat_rx_trim)].text=="Auto",
          "per-mode calibration did not survive switching");
    check(panel.select(F::legacy_sat_trim_target,rs_index)&&
          fields[static_cast<std::size_t>(F::legacy_sat_rx_trim)].text=="-1900.0"&&
          panel.select(F::legacy_sat_trim_target,jo_index),"lost RS-44 calibration");
    panel.edit(F::legacy_sat_latitude,std::to_string(p->latitude_deg));
    panel.edit(F::legacy_sat_longitude,std::to_string(p->longitude_deg));
    panel.apply();
    panel.select(F::legacy_sat_target,std::to_string(index_of(43803)));
    panel.select(F::legacy_sat_operation,"ft4");
    panel.select(F::legacy_sat_power,"4");
    legacy::Settings tx;tx.config={legacy::Mode::ft4,1552};
    const auto slot=std::chrono::system_clock::time_point{std::chrono::seconds(epoch)}+452ms;
    tx.ft_slot=legacy::FtSlot{slot,std::chrono::steady_clock::now()+2s};
    double utc=epoch-2.;
    for(int i=0;i<20&&!panel.can_send();++i) {
        panel.poll(utc,tx.config,false);
        std::this_thread::sleep_for(10ms);
        utc+=.26;
    }
    check(panel.live_ft4_preset()&&panel.live_ft4_preset()->satellite_norad==43803,
          "A tuned Legacy satellite FT4 search supplied no live observation context");
    {
        SatelliteClockEvidence clock;
        panel.set_satellite_clock(&clock);
        const auto* row=panel.live_ft4_preset();
        const auto capture=[&](unsigned caller,int slot,bool replay) {
            legacy::Detection hit{};
            hit.config=tx.config;hit.config.historical_search=replay;
            hit.sample_end=legacy::ftx_waveform_samples(legacy::Mode::ft4)+1000;
            hit.ft_start_utc=std::chrono::system_clock::time_point{std::chrono::seconds(epoch)}+
                slot*7500ms+legacy::FtSlot::offset(legacy::Mode::ft4)+350ms;
            hit.ft_calibration.emplace();
            hit.ft_calibration->start_samples=1000;
            hit.ft_calibration->timing_error_samples=8;
            hit.ft_calibration->satellite_caller=caller;
            panel.observe_ft_clock(*row,hit,epoch+15.);
        };
        capture(1,0,false);capture(2,1,false);capture(3,1,true);
        check(!clock.proposal(epoch+15.),"A historical Legacy FT decode counted as live timing");
        capture(3,1,false);
        const auto correction=clock.proposal(epoch+15.);
        check(correction&&std::abs(*correction+350)<12,"Live FT timing did not reach the shared clock");
        panel.set_satellite_clock(nullptr);
    }
    if(split) {
        check(panel.tune_scale({145854763.,0,ScaleMark::receive,false,ScalePath::downlink})&&
              panel.tune_scale({145857100.,435117900.,ScaleMark::tuning,false,ScalePath::uplink}),
              "could not tune JO-97's two paths ahead of an FT slot");
        for(int i=0;i<20&&!panel.can_send();++i) {
            panel.poll(utc,tx.config,false);
            std::this_thread::sleep_for(10ms);
            utc+=.26;
        }
        check(panel.can_send()&&!radio->key_entered,"acquisition shoulder disabled the valid JO-97 uplink or keyed it");
    }
    check(panel.configure(tx,true)&&tx.ft_tone_hz.size()==127&&!radio->key_entered,
          "JO-97 audio handoff failed or keyed before playback");
    check(!panel.tune_scale({.path=ScalePath::reset}),"reset changed a reserved FT split");
    check(tx.playback_ready({}),"JO-97 fixed split preflight");
    const auto dial=[&] {
        std::lock_guard lock(radio->mutex);
        unsigned long long hz=0;
        for(const auto digit:radio->frequency[1]|std::views::reverse)
            hz=hz*100+10*(digit>>4)+(digit&15);
        return hz;
    };
    const auto held=dial();
    const Site site{p->latitude_deg,p->longitude_deg,0};
    const auto q=1-orbit.at(epoch+.452,site)->range_rate_km_s/299792.458;
    check(std::abs((held-tx.ft_tone_hz.front())*q-(split?435118025.:435117773.))<5.,
          "JO-97 fixed dial lost the operator's uplink or applied TX-only trim");
    for(int i=0;i<20;++i,utc+=.26) {
        panel.poll(utc,tx.config,true);
        std::this_thread::sleep_for(2ms);
        check(held==dial()&&tx.playback_heartbeat(),"TX dial stepped during audio correction");
    }
    tx.playback_finish();
    for(int i=0;i<30&&held==dial();++i,utc+=.26) {
        panel.poll(utc,tx.config,false);
        std::this_thread::sleep_for(5ms);
    }
    check(held!=dial()&&panel.can_send(),"normal Doppler tracking did not resume");
    const auto& detail=fields[static_cast<std::size_t>(F::legacy_sat_detail)].text;
    check(detail.find(split?"up 435.118025 · down 145.854763 MHz":"up 435.117773 · down 145.857352 MHz")!=detail.npos,
          "missing JO-97 calibrated tone targets after release");
    {std::lock_guard lock(radio->mutex);check(!radio->keyed,"JO-97 replay left PTT asserted");}
    panel.show(false);
}
void test_explicit_prediction_save() {
    // The test executable sets XDG_DATA_HOME / LOCALAPPDATA / HOME to a
    // fresh private directory before this test. No operator files are used.
    const auto dir=prediction_directory();
    check(!std::filesystem::exists(dir),"Prediction save fixture is not isolated");
    const auto count=[&] {
        if(!std::filesystem::exists(dir))return std::size_t{0};
        return static_cast<std::size_t>(std::distance(
            std::filesystem::directory_iterator(dir),std::filesystem::directory_iterator{}));
    };
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    matrix_ui::SatelliteHardware hw;
    hw.discover=[](auto,auto)->matrix_ui::Ic7100Usb {throw std::runtime_error("Save opened a radio");};
    legacy_ui::SatellitePanel panel(fields,hw);
    panel.show(true);
    panel.show_tab(ui::Command::legacy_sat_setup);
    check(panel.edit(F::legacy_sat_latitude,"30.6"),"Could not edit fixture site");
    auto disk=load_latest(dir),matrix=disk;
    auto exchange=std::make_shared<ObservationExchange>();
    panel.exchange(exchange);
    tunnel_ui::Controller packet;
    packet.exchange(exchange);
    check(!packet.prediction_draft(),"Hidden Tunnel exposed a free-running receiver");
    packet.show(true,{}, {},false,5,{},true);
    const auto save=[&] {
        return manage_predictions({&matrix,&disk},panel.prediction_draft(),packet.prediction_draft(),*exchange,1700000000.,true);
    };
    check(!panel.prediction_draft().current,"Pending edits must not be saved");
    save();
    check(count()==0,"Pending edits wrote predictions");
    panel.apply();
    check(count()==0&&panel.prediction_draft().current,"Apply wrote predictions or prevented explicit save");
    panel.show(false);
    const auto report=save();
    check(panel.prediction_draft().current&&report.receipt.find("Saved predictions")!=std::string::npos,
          "Leaving Legacy made the applied station unavailable in Satellite Predictions · "+report.receipt);
    const auto loaded=load_latest(dir);
    check(count()==1&&loaded.site&&std::abs(loaded.site->latitude_deg-30.6)<1e-6,
          "Explicit save did not persist the applied station");
    check(save().receipt.find("No new")!=std::string::npos&&count()==1,"Unchanged predictions created another file");
    panel.show(false);
    panel.show(true,true);
    check(!panel.prediction_draft().current,"Observer must not save predictions");
    save();
    check(count()==1,"Observer wrote predictions");
    panel.show(false);
    panel.show_screensaver(true);
    check(!panel.prediction_draft().current,"Screensaver must not save predictions");
    save();
    check(count()==1,"Screensaver wrote predictions");
    panel.show_screensaver(false);
    // One press publishes a staged parent for another satellite, a union
    // of Legacy and Matrix evidence, and the independent Tunnel history.
    panel.show(true);
    panel.show(false);
    auto* legacy=panel.prediction_draft().current;
    auto* mission=packet.prediction_draft();
    check(legacy&&mission,"Missing stopped receiver drafts");
    matrix=disk=loaded;
    const int rs=44909;
    const auto orbit=loaded.tracking_orbit(rs);
    const auto passes=predict_passes(orbit,*loaded.site,orbit.epoch_utc(),86400.,{},5);
    check(!passes.empty(),"Missing RS-44 test pass");
    const double start=passes.front().peak_utc-65.;
    mission->station(*loaded.site);
    mission->receiver(123);
    mission->radius_miles(loaded.radius_miles);
    for(int n=0;n<26;++n) {
        const auto utc=start+5.*n;
        const auto pos=orbit.at(utc,*loaded.site);
        if(pos&&pos->elevation_deg>0)
            mission->observe({"rs-44-cw",utc,435605000.*(1.-pos->range_rate_km_s/299792.458)+42.,{},{}});
    }
    matrix.receiver_tag=legacy->receiver_tag=123;
    matrix.observations[rs]={{435605000,start,435605010,123}};
    legacy->observations[rs]={{435605000,start+5,435605012,123}};
    matrix.apply_imports({{43803,{
        "1 43803U 18099AX  26354.41881063  .00007959  00000-0  20451-3 0  9991",
        "2 43803  97.3908  58.4078 0004220 336.2762  23.8289 15.39557772442222"}}});
    exchange->publish_imports(matrix,disk);
    const auto run=[&](bool write) {
        return manage_predictions({&matrix,&disk},panel.prediction_draft(),mission,*exchange,start+200.,write);
    };
    const auto preview=run(false);
    check(count()==1&&preview.table.find("beacons, Tunnel RX")!=std::string::npos&&
          preview.table.find("import")!=std::string::npos,"Shared dry review lost a receiver · "+preview.status);
    const auto saved=run(true);
    const auto combined=load_latest(dir);
    check(combined.observations.at(rs).size()==2&&combined.elements.at(43803)==matrix.elements.at(43803)&&
          !mission->learning_changed()&&saved.status.find("No pending")!=std::string::npos,
          "Single action failed to save all three live drafts · "+saved.receipt);
    const auto total=count();
    check(total>1&&run(true).receipt.find("No new")!=std::string::npos&&count()==total,
          "Shared action duplicated a previous event");
    std::filesystem::remove_all(dir);
    // A second panel can publish its first station while Legacy is open.
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> other{};
    legacy_ui::SatellitePanel reader(other,hw);
    reader.show(true);
    auto base=load_latest(dir);
    save_prediction_changes(dir,loaded,base,1700000000.);
    reader.apply();
    check(reader.applied_site()==loaded.site,"Apply did not pick up the newly saved station");
    reader.show(false);
    std::filesystem::remove_all(dir);
}
void test_saved_reference() {
    const auto id=index_of(44909);
    const auto& m=catalog()[id];
    Predictions saved;
    saved.site=Site{30.503322,-97.801092,265};
    saved.elements=builtin_elements();
    const auto& e=saved.elements.at(m.norad);
    const Orbit orbit(e.line1,e.line2);
    // Independent synthetic RF arcs at the two Cedar Park observation times.
    // Exercise the disk reader and the real Legacy selection path.
    for(double start:{1797948122.,1797954904.})for(int k=0;k<6;++k) {
        const double t=start+4*k;
        const auto p=orbit.at(t,*saved.site);
        check(p&&p->elevation_deg>0,"unavailable replay geometry");
        const double rf=m.beacon_hz*(1-p->range_rate_km_s/299792.458);
        saved.observations[m.norad].push_back({m.beacon_hz,t,rf-(start<1797950000.?2603.:2651.),
                                               beacon_receiver_tag("paired")});
    }
    auto empty=saved;
    empty.observations.clear();
    save_predictions(prediction_directory(),empty,1797954800.);
    for(const std::string serial:{"paired","another"}) {
        auto radio=std::make_shared<fixture::FakeRadio>();
        auto monitor=std::make_shared<Monitor>([radio]{return std::make_unique<fixture::LocalRadio>(radio);});
        auto usb=matrix_ui::Ic7100Usb{"/dev/ttyUSB2","hw:CARD=RIG,DEV=0",serial,"1",{}};
        matrix_ui::SatelliteHardware hw{monitor,[&](auto,auto){return usb;},
            [](auto const&){return matrix_ui::Ic7100Playback{"fake PCM",false};}};
        std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields;
        legacy_ui::SatellitePanel panel(fields,hw);
        panel.show(true);
        panel.select(F::legacy_sat_target,std::to_string(id));
        panel.select(F::legacy_sat_operation,"data");
        legacy::Settings rx;rx.config={legacy::Mode::morse,700};
        double utc=1797954926.;
        panel.poll(utc,rx.config,false);
        const auto& status=fields[static_cast<std::size_t>(F::legacy_sat_status)].text;
        if(serial=="paired") {
            check(status.find("Multi-pass RX")==status.npos,"empty snapshot supplied a calibration");
            panel.show(false);
            // Same receiver, station, TLE and fit. Only the saved arcs
            // changed while the operator visited Matrix Satellite.
            save_predictions(prediction_directory(),saved,1797954925.);
            panel.show(true);
            panel.poll(utc+=.26,rx.config,false);
            check(status.find("Multi-pass RX -2627")!=status.npos,"missed same-parent snapshot update: "+status);
            panel.apply();
            panel.poll(utc+=.26,rx.config,false);
        }
        check((status.find("Multi-pass RX -2627")!=status.npos)==(serial=="paired"),
              "Legacy did not scope the learned relay correction to this receiver: "+status);
        panel.select(F::legacy_sat_operation,"beacon");
        bool forwarded=false;
        rx.if_observer=[&](auto samples,auto slices,auto,auto){
            check(!slices.empty()&&std::ranges::all_of(slices,[&](const auto& slice) {
                return slice.offset_hz%3000==0&&slice.pcm.size()==samples.size();
            }),"Beacon sent intermediate probe channels to the text browser");
            forwarded=true;
        };
        bool ready=false;
        for(int i=0;i<100&&!ready;++i) {
            panel.poll(utc+=.26,rx.config,false);
            ready=panel.configure(rx,false);
            if(!ready)std::this_thread::sleep_for(10ms);
        }
        check(ready&&!panel.can_send()&&rx.if_observer&&rx.satellite_if&&
              std::ranges::find(rx.if_offsets,1500)!=rx.if_offsets.end()&&
              std::ranges::find(rx.if_offsets,-1500)!=rx.if_offsets.end()&&
              (status.find("multi-pass -2627")!=status.npos)==(serial=="paired"),
              "Legacy beacon acquisition lost context or opened an uplink: "+status);
        std::array<float,160> quiet{};
        std::vector<audio::IfSlice> adjacent;
        for(int hz:rx.if_offsets)if(hz)adjacent.push_back({hz,quiet});
        rx.if_observer(quiet,adjacent,std::chrono::steady_clock::now(),{});
        check(forwarded&&!radio->key_entered,"beacon capture displaced the Legacy monitor or keyed radio");
        panel.show(false);
    }
}
void test_passive_forecast() {
#if !defined(__EMSCRIPTEN__) && !defined(DATAPUMP_EXECUTION_FIBERS)
    Predictions data;
    data.site=Site{30.503322,-97.801092,265};
    data.elements=builtin_elements();
    data.bind_receiver(beacon_receiver_tag("paired"));
    const auto& m=mode(44909);
    const auto& el=data.elements.at(m.norad);
    const Orbit orbit(el.line1,el.line2);
    const double start=orbit.epoch_utc()+40*86400.;
    const auto passes=predict_passes(orbit,*data.site,start,3*86400.,{},15.);
    check(passes.size()>=8,"Missing RS-44 validation arcs");
    const double now=passes[4].end_utc+600;
    const auto show=[&](const Predictions& snapshot,double stamp) {
        save_predictions(prediction_directory(),snapshot,stamp);
        std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
        matrix_ui::SatelliteHardware hw;
        hw.discover=[](auto,auto)->matrix_ui::Ic7100Usb {throw std::runtime_error("Forecast opened a radio");};
        legacy_ui::SatellitePanel panel(fields,hw);
        panel.show(true);panel.toggle_tracking();
        panel.select(F::legacy_sat_target,std::to_string(index_of(m.norad)));
        panel.poll(now,{legacy::Mode::morse,700},false);
        const auto& list=fields[static_cast<std::size_t>(F::legacy_sat_list)];
        const auto text=list.records[index_of(m.norad)].cells.back().text;
        panel.show_tab(ui::Command::legacy_sat_passes);
        const auto& windows=fields[static_cast<std::size_t>(F::legacy_sat_passes)].records;
        const auto prefix="pass-"+std::to_string(m.norad)+"-";
        const auto next=std::ranges::find_if(windows,[&](const auto& row) {
            return row.enabled&&row.id.starts_with(prefix);
        });
        check(next!=windows.end()&&next->cells.back().text==text,"Corrected forecasts disagree");
        panel.show(false);
        return text;
    };
    const auto before=show(data,now-180);
    legacy_ui::BeaconRecovery recovery;
    BeaconTrack track(m.norad,m.beacon_hz);
    const Adjustment actual{2.,.000001,start};
    for(int i=0;i<5;++i) {
        for(int dt=-100;dt<=100;dt+=2) {
            const double t=passes[i].peak_utc+dt;
            const auto predicted=orbit.at(t,*data.site);
            const auto p=adjusted_position(orbit,t,*data.site,actual);
            check(p&&predicted,"Missing beacon sample");
            const double rf=m.beacon_hz*(1-p->range_rate_km_s/299792.458)-2600.;
            const double expected=m.beacon_hz*(1-predicted->range_rate_km_s/299792.458);
            const auto motion=track.observe(t,rf,expected,false,1400.+dt,16.);
            if(motion==BeaconTrack::Motion::moving&&!track.disputed(t))
                recovery.observe(data,orbit,*data.site,m,track,t,rf,data.receiver_tag);
        }
        if(i<4)check(!recovery.collect(data)&&data.adjustments.empty(),
                     "A regional fit used too few independent passes");
    }
    for(int wait=0;wait<500&&!recovery.collect(data);++wait)std::this_thread::sleep_for(5ms);
    check(data.adjustments.contains(m.norad),"Legacy did not validate five moving beacon arcs");
    const auto fit=data.adjustments.at(m.norad);
    check(std::abs(fit.shift_seconds-actual.shift_seconds-actual.rate*(fit.reference_utc-start))<.3,
          "Station oscillator bias became an orbital correction");
    const auto after=show(data,now-120);
    std::cout<<"Synthetic RS-44 before and after five beacon passes\n"<<before<<'\n'<<after<<'\n';
    const auto read=[](const std::string& s,std::string_view label) {
        const auto k=s.find(label);
        return k==s.npos?0.:std::stod(s.substr(k+label.size()));
    };
    check(before.ends_with("TLE")&&after.ends_with("Fit")&&
          read(after,"Start ±")>0&&read(after,"Start ±")<read(before,"Start ±")&&
          read(after,"Doppler ±")>0&&read(after,"Doppler ±")<read(before,"Doppler ±"),
          "Independent observations did not narrow both estimates: "+before+" -> "+after);
    // Verify improvement against an independent future orbit, not simply
    // two smaller printed values. The synthetic truth is not an input to
    // either the reconstruction or the error model.
    const auto next=[&](Adjustment a) {
        const auto p=predict_passes(orbit,*data.site,now,86400.,a);
        check(!p.empty(),"Missing independent future pass");
        return p.front();
    };
    const auto forecast=next(fit),truth=next(actual),raw=next({});
    const auto error=[&](Adjustment a) {
        const auto p=adjusted_position(orbit,forecast.peak_utc,*data.site,a);
        const auto q=adjusted_position(orbit,forecast.peak_utc,*data.site,actual);
        check(p&&q,"Missing independent Doppler comparison");
        return std::abs(p->range_rate_km_s-q->range_rate_km_s)*m.downlink_hz/299792.458;
    };
    check(std::abs(forecast.start_utc-truth.start_utc)<std::abs(raw.start_utc-truth.start_utc)&&
          error(fit)<error({}),"Learned trajectory failed to improve the next synthetic pass");
    // A retained correction ages from its original validation even if
    // new evidence displaces its first training passes from the ring.
    Recovery rolling;
    for(const auto& s:data.observations.at(m.norad))
        rolling.seed(orbit,*data.site,m.beacon_hz,s.utc,s.received_rf_hz);
    for(int i=5;i<8;++i)for(int dt=-100;dt<=100;dt+=20) {
        const double t=passes[i].peak_utc+dt;
        const auto p=adjusted_position(orbit,t,*data.site,fit);
        check(p.has_value(),"Missing later beacon sample");
        rolling.seed(orbit,*data.site,m.beacon_hz,t,m.beacon_hz*(1-p->range_rate_km_s/299792.458)-2600.);
    }
    check(rolling.ready_passes()==6&&rolling.spread(orbit,fit,data.radius_miles),
          "Rolling observations lost support for a still-valid incumbent");
    data.observations.clear();
    check(show(data,now-60).ends_with("Fit (age)"),"Missing measurements granted false precision");
#endif
}
void test_station() {
    auto radio=std::make_shared<fixture::FakeRadio>();
    auto monitor=std::make_shared<Monitor>([radio]{return std::make_unique<fixture::LocalRadio>(radio);});
    auto usb=matrix_ui::Ic7100Usb{"/dev/ttyUSB2","hw:CARD=RIG,DEV=0","paired","1",{}};
    bool muted=false;
    std::string mixer="fake PCM";
    std::string last_serial;
    matrix_ui::SatelliteHardware hw{monitor,[&](auto,auto serial){last_serial=serial;return usb;},
        [&](auto const&){return matrix_ui::Ic7100Playback{mixer,muted};}};
    // Exercise the native policy with injected endpoints. This fixture
    // has no adjustable ALSA scale and never hands out a real mixer.
    hw.native_mixer=true;
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields;
    auto field=[&](F f)->auto& {return fields[static_cast<std::size_t>(f)];};
    legacy_ui::SatellitePanel panel(fields,hw);
    panel.show(true);
    check(field(F::legacy_sat_operation).selected=="voice"&&panel.tracking(),"passive Auto voice default");
    const auto id=index_of(44909);
    auto e=builtin_elements().at(44909);
    Orbit orbit(e.line1,e.line2);
    const Site site{30.503322,-97.801092,300};
    double utc=orbit.epoch_utc();
    auto seek=[&](auto predicate) {
        for(int i=0;i<14400;++i,utc+=30) {
            auto p=orbit.at(utc,site);
            if(p&&predicate(p->elevation_deg))return;
        }
        throw std::runtime_error("fixture lacks pass");
    };
    legacy::Config cw{legacy::Mode::morse,700};
    auto advance=[&](auto good,bool sending=false) {
        for(int i=0;i<100;++i) {
            panel.poll(utc,cw,sending);utc+=.26;
            if(good())return;
            std::this_thread::sleep_for(10ms);
        }
        throw std::runtime_error("radio transition timed out: "+field(F::legacy_sat_status).text);
    };
    panel.select(F::legacy_sat_target,std::to_string(id));
    seek([](double el){return el< -10;});
    advance([&]{return monitor->tuned(catalog().size())&&panel.radio_mode()=="FM";});
    check(panel.radio_dial()=="440000000"&&panel.radio_audio().empty(),"Parked station exposed audio or lost quiet FM");
    legacy::Settings rx;rx.config=cw;
    check(!panel.configure(rx,false)&&!panel.can_send()&&!radio->key_entered,"parked without playing or capturing");
    seek([](double el){return el>10&&el<25;});
    advance([&]{return monitor->tuned(id)&&panel.configure(rx,false);});
    check(!panel.can_send()&&!panel.borrowed_auto_linear()&&rx.device==usb.pcm&&rx.exclusive&&!rx.playback_ready&&
          panel.radio_mode()=="USB"&&panel.radio_audio()==usb.pcm,"mic voice with matched capture");
    panel.external_operator(true);
    advance([&]{return panel.operator_audio_tx();});
    const auto borrowed=panel.borrowed_auto_linear();
    check(borrowed&&borrowed->device==usb&&borrowed->playback.description==mixer&&borrowed->usb_mod==128,
          "Borrowed Auto DATA lost the paired USB drive snapshot");
    panel.select(F::legacy_sat_power,"4");
    advance([&]{return panel.operator_audio_tx();});
    check(!panel.borrowed_auto_linear(),"Fixed PEP inherited borrowed Auto drive");
    panel.select(F::legacy_sat_power,"auto75");
    advance([&]{return panel.borrowed_auto_linear().has_value();});
    muted=true;
    advance([&]{return !panel.operator_audio_tx()&&!panel.borrowed_auto_linear()&&panel.radio_audio(true)==usb.pcm;});
    muted=false;
    panel.select(F::legacy_sat_power,"auto");
    advance([&]{return panel.borrowed_auto_linear().has_value();});
    check(panel.radio_audio(true)==usb.pcm&&panel.radio_mode()=="USB-D"&&!panel.can_send()&&
          panel.external_if_dial()==0&&!panel.external_if_tuning()&&
          field(F::legacy_sat_operation).selected=="voice"&&!radio->key_entered,
          "Borrowed voice split lost paired DATA, keyed, or changed the user's selection");
    panel.external_operator(true,true);
    advance([&]{return panel.external_if_dial()&&panel.radio_audio(true)==usb.pcm;});
    check(panel.external_if_tuning()&&field(F::legacy_sat_operation).selected=="voice"&&!radio->key_entered,
          "Matrix Console inherited the old voice AF path instead of tracked DATA");
    panel.external_operator(false);
    advance([&]{return panel.radio_mode()=="USB";});
    check(!panel.operator_audio_tx()&&!panel.borrowed_auto_linear()&&!radio->key_entered,
          "Legacy voice handoff left a software playback path");
    panel.select(F::legacy_sat_operation,"data");
    advance([&]{return panel.can_send();});
    panel.external_operator(true,true);
    advance([&]{return panel.external_if_dial()!=0;});
    check(panel.external_if_tuning()&&panel.radio_audio(true)==usb.pcm&&!panel.can_send(),
          "Matrix Console did not receive Legacy satellite WideIF under the shared Console preference");
    advance([&]{return panel.operator_audio_tx()&&panel.radio_audio(true)==usb.pcm;});
    check(panel.external_if_dial()&&panel.external_if_tuning()&&!radio->key_entered,
          "A manual PTT split lost tracked IF or keyed the radio while listening");
    panel.external_operator(false);
    advance([&]{return panel.can_send();});
    const auto& detail=field(F::legacy_sat_detail).text;
    const auto& status=field(F::legacy_sat_status).text;
    panel.show_tab(ui::Command::legacy_sat_setup);
    advance([&]{return detail.find("USB MOD 128/255")!=std::string::npos;});
    check(detail.find("fake PCM")!=std::string::npos&&detail.find("Raw peaks")==std::string::npos&&
          status.find("W target")!=std::string::npos,"paired playback, raw MOD and planned watts before first TX");
    // Wait between GUI polls for the serial worker's readback. A fresh
    // Doppler request can briefly invalidate the last RF observation.
    const auto verify_power=[&](const char* choice,const char* label) {
        panel.select(F::legacy_sat_power,choice);
        advance([&]{return panel.can_send()&&status.find(label)!=status.npos;});
        const auto selected=ui::satellite_power_selection(choice);
        const auto position=orbit.at(utc-.26,site);
        check(selected&&position,"missing live power selection or geometry");
        const auto requested=satellite::power_watts(*selected,mode(44909).uplink_hz,
            position->elevation_deg,satellite::PowerRamp::legacy);
        const auto delivered=satellite::ic7100_planned_watts(mode(44909).uplink_hz,requested,*selected);
        const auto percent=satellite::ic7100_power_percent(mode(44909).uplink_hz,delivered);
        const auto expected=static_cast<unsigned>((percent*255+50)/100);
        for(int i=0;i<100&&monitor->rf_power_level()!=expected;++i)std::this_thread::sleep_for(5ms);
        check(monitor->rf_power_level()==expected&&!radio->key_entered,
              "wrong elevation-driven transmit VFO power or premature PTT");
    };
    verify_power(ui::satellite_auto_power_id,"Auto elevation tracking");
    check(detail.find("relay demand")==detail.npos,"Auto exposed obsolete relay-demand limiting");
    const auto prepared_gain=[&](legacy::Mode mode,double volume) {
        legacy::Settings settings;settings.config={mode,1500};settings.transmit_gain=volume;
        check(panel.configure(settings,true)&&!radio->key_entered,"Legacy Auto audio preparation");
        settings.playback_finish();
        return settings.transmit_gain;
    };
    for(auto mode:{legacy::Mode::olivia4_2000,legacy::Mode::olivia16_1000,
                   legacy::Mode::contestia4_125,legacy::Mode::contestia64_2000}) {
        const auto gain=prepared_gain(mode,1.);
        check(prepared_gain(mode,.5)==.5*gain&&prepared_gain(mode,1.25)==1.25,
              "Legacy Auto applied volume twice or boosted an explicit gain");
        legacy::Transmitter source({mode,1500},"TEST");
        std::array<float,4096> samples{};
        const auto n=source.read(samples);
        double peak=0;
        for(auto sample:std::span(samples).first(n))peak=std::max(peak,std::abs(sample*gain));
        check(n&&peak>.79&&peak<=.80001,"Legacy Auto MFSK failed to reach its .8 peak bound");
    }
    for(auto mode:{legacy::Mode::morse,legacy::Mode::bpsk31,legacy::Mode::ft4,legacy::Mode::ft8})
        check(prepared_gain(mode,1.)==1.,"Legacy Auto changed an existing .8 waveform");
    verify_power("0.5","0.50 W target");
    check(prepared_gain(legacy::Mode::olivia8_250,1.)==1.,"Fixed PEP inherited Auto MFSK normalization");
    check(detail.find("relay demand")==detail.npos,"manual maximum inherited Auto demand");
    verify_power("1","1.00 W target");
    verify_power("0.002","2 mW declared");
    panel.show_tab(ui::Command::legacy_sat_satellites);
    legacy::Settings tx;tx.config=cw;
    check(panel.configure(tx,true)&&tx.exclusive&&tx.device==usb.pcm,"data station owns playback");
    check(!panel.tune_scale({435605000,0,ScaleMark::beacon}),"scale retuned a reserved TX split");
    muted=true;
    bool rejected=false;
    try {tx.playback_ready({});}catch(const std::runtime_error&){rejected=true;}
    tx.playback_finish();
    check(rejected&&!radio->key_entered,"muted PCM cannot key");
    muted=false;
    check(panel.configure(tx,true),"arm after mixer recovery");
    usb.generation="2";
    check(!tx.playback_ready({})&&!radio->key_entered,"replaced USB rejected before PTT");
    tx.playback_finish();
    utc+=2;
    advance([&]{return panel.can_send();});
    check(panel.configure(tx,true)&&tx.playback_ready({})&&radio->key_entered,"explicit data send");
    panel.poll(utc,cw,true);utc+=.3;
    check(tx.playback_heartbeat(),"Doppler during playback");
    auto finish_after_meters=[&] {
        for(int i=0;i<200&&!monitor->meter_peaks().alc;++i) {
            check(tx.playback_heartbeat(),"meter test lost PTT");
            std::this_thread::sleep_for(10ms);
        }
        check(monitor->meter_peaks().alc==38,"meter poll timed out");
        tx.playback_finish();
        advance([&]{return panel.can_send();});
    };
    finish_after_meters();
    {std::lock_guard lock(radio->mutex);check(!radio->keyed,"PTT removed after drain");}
    check(status.find("last TX PO 0/255")!=std::string::npos&&std::ranges::count(status,'\n')<=2,
          "report sampled PO zero concisely after TX");
    mixer="restored PCM";
    panel.show_tab(ui::Command::legacy_sat_setup);
    advance([&]{return detail.find("restored PCM")!=std::string::npos;});
    check(detail.find("2 mW declared · RF 1%")!=std::string::npos&&
          detail.find("PO 0/255 · ALC 38/255 · uncalibrated")!=std::string::npos&&
          detail.find("TX USB MOD 128/255 · fake PCM")!=std::string::npos,
          "retain the paired TX levels separately from the restored mixer");
    {
        std::lock_guard lock(radio->mutex);
        radio->unsupported_po=true;
    }
    check(panel.configure(tx,true)&&tx.playback_ready({}),"second explicit send");
    finish_after_meters();
    check(status.find("PO 0/255")==std::string::npos&&detail.find("PO unavailable · ALC 38/255")!=std::string::npos,
          "unavailable PO cannot inherit a zero or imply zero watts");
    panel.show_tab(ui::Command::legacy_sat_satellites);
    check(panel.edit(F::legacy_sat_offset,"+123")&&!panel.can_send(),"pending edits inhibit software send");
    panel.poll(utc,cw,false);utc+=.3;
    check(status.find("click Apply")!=std::string::npos,"pending edits must name the visible Apply button");
    panel.apply();
    advance([&]{return panel.can_send();});
    check(panel.configure(tx,true),"queue UTC slot");
    seek([](double el){return el< -5;});
    advance([&]{return monitor->tuned(catalog().size());},true);
    check(!tx.playback_ready({})&&!panel.can_send(),"no delayed key after loss");
    tx.playback_finish();
    usb={};utc+=2;
    panel.poll(utc,cw,false);
    check(!panel.configure(rx,false)&&!panel.configure(tx,true),"no microphone fallback");
    check(status.find("settings not restored")!=std::string::npos,"USB loss must not imply a successful restore");
    check(detail.find("PO unavailable · ALC 38/255")!=std::string::npos,"preserve last TX after USB disconnect");
    usb={"/dev/ttyUSB9","hw:CARD=OTHER,DEV=0","another","3",{}};
    seek([](double el){return el>10&&el<25;});
    panel.poll(utc,cw,false);
    check(last_serial=="paired"&&!panel.configure(rx,false)&&!panel.can_send(),"do not adopt another station");
    usb={"/dev/ttyUSB8","hw:CARD=REPLUGGED,DEV=0","paired","4",{}};
    utc+=2;
    advance([&]{return panel.configure(rx,false);});
    check(last_serial=="paired"&&rx.device==usb.pcm&&!tx.playback_ready({}),
          "re-pair by serial after device renumbering, never resume old TX");
    check(panel.configure(tx,true),"explicit send on reconnected device");
    const auto plan=legacy_ui::radio_plan(mode(44909), *orbit.at(utc-.26,site), "data", cw, 123, satellite::TxPower{1});
    check(plan&&plan->tx_power_watts,"reconnected station still has an uplink");
    radio->key_entered=false;
    monitor->stop(false);
    monitor->tune(id,*plan,0,true,0,usb.port);
    for(int i=0;i<100&&!monitor->tuned(id);++i)std::this_thread::sleep_for(10ms);
    check(monitor->tuned(id)&&!tx.playback_ready({})&&!radio->key_entered,
          "same-port outage between GUI polls must retire a waiting FT slot");
    tx.playback_finish();
    check(!panel.configure(rx,false)&&panel.poll(utc+.6,cw,false),
          "a reconnected station requires new receive timing and Doppler history");
    panel.toggle_tracking();
    panel.poll(utc+1.2,cw,false);
    const auto stopped=field(F::legacy_sat_status).text;
    check(stopped.find("Tracking stopped")!=std::string::npos&&
          stopped.find("Radio settings restored")!=std::string::npos,
          "successful stop must report the completed restore");
    panel.poll(utc+1.8,cw,false);
    check(field(F::legacy_sat_status).text.find("Radio settings restored")!=std::string::npos,
          "refresh must retain the restore outcome");
    panel.toggle_tracking();utc+=3;
    advance([&]{return panel.can_send();});
    // can_send accepts the same receive window while the newest Doppler
    // write is still in flight. Change the knob only after that write.
    for(int i=0;i<100&&!monitor->power_ready(id,1.);++i)std::this_thread::sleep_for(5ms);
    check(monitor->power_ready(id,1.),"final split not acknowledged before dial change");
    // A physical operator change must survive release. The previous success
    // must not be reused for this session.
    const fixture::FakeRadio::Bytes moved{0,0,0,0x35,4};
    {std::lock_guard lock(radio->mutex);radio->frequency[0]=moved;}
    panel.toggle_tracking();
    panel.poll(utc+1,cw,false);
    panel.poll(utc+2,cw,false);
    check(status.find("Radio state unknown")!=std::string::npos&&
          status.find("Radio settings restored")==std::string::npos,"lost restore warning after manual change");
    {std::lock_guard lock(radio->mutex);check(radio->frequency[0]==moved,"restore overrode a manual change");}
    panel.show(false);
}
void test_live_prediction_refresh() {
    const auto dir=prediction_directory();
    const auto index=index_of(44909);
    const auto& m=catalog()[index];
    const Orbit parent(builtin_elements().at(m.norad));
    double utc=parent.epoch_utc()+1200.;
    const auto overhead=parent.at(utc,{});
    check(bool(overhead),"Missing live refresh geometry");
    Predictions p;
    p.elements.emplace(m.norad,parent.tle(m.norad));
    p.site=Site{overhead->latitude_deg,overhead->longitude_deg,0.};
    p.receiver_tag=beacon_receiver_tag("paired");
    p.adjustments.emplace(m.norad,Adjustment{55.,0.,utc-100.});
    save_predictions(dir,p,utc-90.);
    p=load_latest(dir);
    auto elements=parent.mean_elements();
    elements.mean_anomaly_deg=std::fmod(elements.mean_anomaly_deg+2.,360.);
    const Orbit fitted=Orbit::from_observed_elements(m.norad,parent.epoch_utc(),elements,0.);
    ObservedStore store;
    store.save(dir,p,{{m.norad,{fitted,utc-60.,m.beacon_hz,-2600.}}},utc-30.);
    auto radio=std::make_shared<fixture::FakeRadio>();
    auto monitor=std::make_shared<Monitor>([radio]{return std::make_unique<fixture::LocalRadio>(radio);});
    auto usb=matrix_ui::Ic7100Usb{"/dev/ttyUSB2","hw:CARD=RIG,DEV=0","paired","1",{}};
    unsigned reads=0;
    matrix_ui::SatelliteHardware hw{monitor,[&](auto,auto){return usb;},
        [&](auto const&){return matrix_ui::Ic7100Playback{++reads==1?"fake PCM":"operator edit",false};}};
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    legacy_ui::SatellitePanel panel(fields,hw);
    panel.show(true);
    panel.select(F::legacy_sat_target,std::to_string(index));
    panel.select(F::legacy_sat_operation,"data");
    legacy::Settings tx;tx.config={legacy::Mode::morse,700};
    const auto expect=[&](const Orbit& orbit) {
        for(int i=0;i<100;++i) {
            utc+=.26;
            panel.poll(utc,tx.config,false);
            if(panel.can_send())break;
            std::this_thread::sleep_for(10ms);
        }
        const auto pos=orbit.at(utc,*p.site);
        check(panel.can_send()&&pos,"Missing test radio or pass");
        const auto plan=legacy_ui::radio_plan(m, *pos, "data", tx.config, {}, satellite::TxPower{});
        check(plan&&panel.radio_dial()==std::to_string(std::llround(plan->rx_dial_hz)),
              "Legacy tuned an obsolete orbit or reapplied the parent phase to a full fit");
    };
    expect(fitted);
    // Replace the GP without changing epoch while the radio is ready. No
    // GUI tick, station edit or switch of tabs occurs before preflight.
    auto gp=parent.gp();
    gp.mean_anomaly_deg=std::fmod(gp.mean_anomaly_deg+357.,360.);
    const Orbit replacement(gp);
    auto changed=replacement.tle(m.norad);
    changed.precise=gp;
    Predictions update;
    update.elements.emplace(m.norad,changed);
    save_predictions(dir,update,utc);
    check(!panel.configure(tx,true)&&!tx.playback_ready&&!radio->key_entered,
          "A newly superseded prediction allowed the stale split to be armed");
    expect(replacement);
    check(panel.configure(tx,true)&&!radio->key_entered,"The retuned prediction did not restore TX readiness");
    reads=0;
    check(!tx.playback_ready({})&&reads>=2&&!radio->key_entered,
          "An operator mixer change between preflight and keying was ignored");
    try {tx.playback_finish();}
    catch(const std::runtime_error& e) {
        check(std::string_view(e.what()).find("cancelled before PTT")!=std::string_view::npos,
              "Unexpected failure after the playback interlock");
    }
    panel.show(false);
}
void test_maintain_receive_only() {
    auto radio=std::make_shared<fixture::FakeRadio>();
    auto monitor=std::make_shared<Monitor>([radio]{return std::make_unique<fixture::LocalRadio>(radio);});
    auto usb=matrix_ui::Ic7100Usb{"/dev/ttyUSB2","hw:CARD=RIG,DEV=0","paired","1",{}};
    std::string mixer="fake PCM";
    matrix_ui::SatelliteHardware hw{monitor,[&](auto,auto){return usb;},
        [&](auto const&){return matrix_ui::Ic7100Playback{mixer,false};}};
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields;
    auto field=[&](F f)->auto& {return fields[static_cast<std::size_t>(f)];};
    legacy_ui::SatellitePanel panel(fields,hw);
    panel.show(true);
    const auto choice=std::ranges::find(field(F::legacy_sat_operation).options,"maintain",&ui::Option::id);
    check(choice!=field(F::legacy_sat_operation).options.end()&&
          choice->label=="Maintain predictions · RX only","missing Legacy maintenance operation");
    const auto id=index_of(44909);
    const auto elements=builtin_elements().at(44909);
    Orbit orbit(elements.line1,elements.line2);
    const Site site{30.503322,-97.801092,300};
    double utc=orbit.epoch_utc();
    bool found=false;
    for(int i=0;i<14400;++i,utc+=30) {
        const auto p=orbit.at(utc,site);
        if(p&&p->elevation_deg>20){found=true;break;}
    }
    check(found,"fixture lacks elevated RS-44 pass");
    panel.select(F::legacy_sat_minimum,"-5");
    panel.select(F::legacy_sat_operation,"maintain");
    panel.select(F::legacy_sat_target,std::to_string(id));
    legacy::Settings rx,tx;rx.config=tx.config={legacy::Mode::morse,700};
    bool ready=false;
    for(int i=0;i<100&&!ready;++i) {
        panel.poll(utc,{legacy::Mode::morse,700},false);utc+=.26;
        ready=monitor->tuned(id)&&panel.configure(rx,false);
        if(!ready)std::this_thread::sleep_for(10ms);
    }
    check(ready&&panel.radio_audio()==usb.pcm&&panel.radio_mode()=="USB-D",
          "maintenance did not tune and capture the selected LEO pass: "+
          field(F::legacy_sat_status).text+" · monitor "+monitor->status());
    check(!panel.can_send()&&!panel.configure(tx,true)&&!radio->key_entered&&
          field(F::legacy_sat_status).text.find("Maintain predictions · RX only")!=std::string::npos,
          "maintenance exposed a transmit path");
    // The monitor epoch changes on a new frequency. Rotation must survive
    // those deliberate retunes rather than restarting on the first beacon.
    bool beacon=false,traffic=false,tapped=false;
    for(int i=0;i<80;++i) {
        panel.poll(utc,{legacy::Mode::morse,700},false);utc+=1.;
        const auto& current=field(F::legacy_sat_status).text;
        beacon|=current.find("CW beacon")!=std::string::npos;
        traffic|=current.find("FT4 / FT8")!=std::string::npos;
        if(!tapped&&current.find("FT4 / FT8")!=std::string::npos) {
            // The synthetic pass clock is deliberately independent of
            // wall UTC. Test the zero-beacon search tile, for which the
            // monitor needs no absolute-time CW carrier extrapolation.
            legacy::Settings capture;
            unsigned forwarded=0;
            capture.timed_observer=[&](auto,auto,auto){++forwarded;};
            if(!panel.configure(capture,false)) {
                std::this_thread::sleep_for(10ms);
                continue;
            }
            std::array<float,1024> tone{};
            for(std::size_t n=0;n<tone.size();++n)
                tone[n]=.2f*std::sin(2*std::numbers::pi*1000*n/8000.);
            for(int n=0;n<4;++n) {
                std::this_thread::sleep_for(128ms);
                capture.timed_observer(tone,8000,std::chrono::steady_clock::now());
            }
            for(int n=0;n<100&&monitor->spectrum().empty();++n)std::this_thread::sleep_for(5ms);
            check(forwarded==4&&!monitor->spectrum().empty(),
                  "Maintain failed to feed both the passive detector and the waterfall");
            tapped=true;
        }
    }
    check(beacon&&traffic&&tapped&&!radio->key_entered,"maintenance lost the target rotation on a retune");
    panel.external_operator(true,true);
    for(int i=0;i<100&&!panel.external_if_dial();++i) {
        panel.poll(utc,{legacy::Mode::morse,700},false);utc+=.1;
        std::this_thread::sleep_for(10ms);
    }
    check(panel.external_if_dial()&&panel.external_if_tuning()&&panel.radio_audio(true)==usb.pcm&&
          !panel.operator_audio_tx()&&!panel.can_send()&&!radio->key_entered,
          "Matrix Console lost the IF or gained TX when following maintenance");
    panel.toggle_tracking();
    panel.poll(utc,{legacy::Mode::morse,700},false);
    check(!panel.configure(rx,false)&&panel.radio_audio().empty()&&!radio->key_entered,
          "stopped maintenance kept using radio capture or audio");
    panel.show(false);
}
void test_sonate_maintain_receive_only() {
    // Preview every eligible target before the scheduler chooses a dwell.
    // An arbitrary previous operating pitch cannot create a split or make
    // a zero-bandwidth beacon disappear.
    for(const auto& mode:catalog()) {
        const auto plan=legacy_ui::radio_plan(mode,{}, "maintain",
            {legacy::Mode::morse,900}, {},satellite::TxPower{});
        if(mode.geostationary())check(!plan,"unexpected automatic GEO plan");
        else check(plan&&plan->receive_only&&plan->wide_rx&&plan->profile==RigProfile::data&&
                   !plan->tx_dial_hz&&!plan->tx_power_watts,"invalid LEO maintenance preview");
    }
    auto radio=std::make_shared<fixture::FakeRadio>();
    auto monitor=std::make_shared<Monitor>([radio]{return std::make_unique<fixture::LocalRadio>(radio);});
    auto usb=matrix_ui::Ic7100Usb{"/dev/ttyUSB2","hw:CARD=RIG,DEV=0","paired","1",{}};
    std::string mixer="fake PCM";
    matrix_ui::SatelliteHardware hw{monitor,[&](auto,auto){return usb;},
        [&](auto const&){return matrix_ui::Ic7100Playback{mixer,false};}};
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields;
    auto field=[&](F f)->auto& {return fields[static_cast<std::size_t>(f)];};
    legacy_ui::SatellitePanel panel(fields,hw);
    panel.show(true);
    const auto id=index_of(59112);
    const auto element=builtin_elements().at(59112);
    const Orbit orbit(element.line1,element.line2);
    const Site site{30.503322,-97.801092,300};
    double utc=orbit.epoch_utc();
    bool found=false;
    for(int i=0;i<14400;++i,utc+=30) {
        const auto p=orbit.at(utc,site);
        if(p&&p->elevation_deg>20){found=true;break;}
    }
    check(found,"fixture lacks elevated SONATE-2 pass");
    panel.select(F::legacy_sat_minimum,"-5");
    panel.select(F::legacy_sat_operation,"maintain");
    check(panel.select(F::legacy_sat_target,std::to_string(id)),"could not pin SONATE-2 for maintenance");
    legacy::Settings rx,tx;
    rx.config=tx.config={legacy::Mode::morse,700};
    bool ready=false;
    for(int i=0;i<100&&!ready;++i) {
        panel.poll(utc,{legacy::Mode::morse,700},false);utc+=.26;
        ready=monitor->tuned(id)&&panel.configure(rx,false);
        if(!ready)std::this_thread::sleep_for(10ms);
    }
    check(ready&&panel.radio_audio()==usb.pcm&&panel.radio_mode()=="USB-D"&&
          !panel.can_send()&&!panel.configure(tx,true)&&!radio->key_entered,
          "SONATE-2 maintenance failed to tune safely as a receive-only target: "+
          field(F::legacy_sat_status).text);
    bool cw=false,fm=false;
    for(int i=0;i<160&&!(cw&&fm);++i) {
        panel.poll(utc,{legacy::Mode::morse,700},false);utc+=1.;
        const auto& status=field(F::legacy_sat_status).text;
        cw|=status.find("SONATE-2 · CW beacon")!=std::string::npos;
        fm|=status.find("SONATE-2 · FM center")!=std::string::npos;
    }
    check(cw&&fm&&!radio->key_entered,
          "SONATE-2 maintenance did not rotate across its independent CW and packet references");
    // Auto must retain the wider-maintenance behavior when the extra satellite
    // is enabled. Choose a deterministic interval where only SONATE exceeds
    // the configured elevation cutoff so the shared receiver has one candidate.
    panel.select(F::legacy_sat_minimum,"20");
    panel.select(F::legacy_sat_target,"auto");
    const auto elements=builtin_elements();
    std::map<int,Orbit> candidates;
    for(const auto& entry:catalog())if(!entry.geostationary())
        candidates.try_emplace(entry.norad,elements.at(entry.norad));
    bool isolated=false;
    for(double test_utc=orbit.epoch_utc();test_utc<orbit.epoch_utc()+5*86400.;test_utc+=30.) {
        const auto own=candidates.at(59112).at(test_utc,site);
        if(!own||own->elevation_deg<20)continue;
        bool rival=false;
        for(const auto& [norad,other]:candidates)if(norad!=59112) {
            const auto position=other.at(test_utc,site);
            rival|=position&&position->elevation_deg>=20;
        }
        if(!rival){utc=test_utc;isolated=true;break;}
    }
    check(isolated,"fixture lacks a SONATE-2-only Auto maintenance interval");
    bool automatic=false;
    for(int i=0;i<100&&!automatic;++i) {
        panel.poll(utc,{legacy::Mode::morse,700},false);utc+=.1;
        automatic=monitor->tuned(id)&&
            field(F::legacy_sat_status).text.find("SONATE-2 · ")!=std::string::npos;
        if(!automatic)std::this_thread::sleep_for(10ms);
    }
    check(automatic&&!panel.can_send()&&!radio->key_entered,
          "Auto maintenance did not survey SONATE-2 on an isolated eligible pass");
    panel.select(F::legacy_sat_target,std::to_string(id));
    panel.select(F::legacy_sat_operation,"beacon");
    bool listening=false;
    for(int i=0;i<100&&!listening;++i) {
        panel.poll(utc,{legacy::Mode::morse,700},false);utc+=.1;
        listening=monitor->tuned(id)&&panel.configure(rx,false);
        if(!listening)std::this_thread::sleep_for(10ms);
    }
    check(listening&&!panel.can_send()&&!panel.configure(tx,true)&&!radio->key_entered,
          "ordinary Legacy Beacon operation gained a SONATE-2 transmit path");
    panel.show(false);
}
void test_legacy_receive_below_horizon() {
    // Exercise the actual Legacy radio path at a geometrically negative
    // elevation, not just the pure elevation helper. Forecast a real RS-44
    // pass at the -5 degree receive limit, then follow it through rise with
    // a memory-only CI-V radio.
    const auto id=index_of(44909);
    const auto element=builtin_elements().at(44909);
    const Orbit orbit(element.line1,element.line2);
    const Site site{30.503322,-97.801092,300.};
    Predictions pinned;
    pinned.elements.emplace(44909,element);
    pinned.site=site;
    save_predictions(prediction_directory(),pinned,orbit.epoch_utc());
    const auto passes=predict_passes(orbit,site,orbit.epoch_utc(),2*86400.,{},-5.);
    check(!passes.empty(),"RS-44 fixture has no pass at the -5 degree receive limit");
    double below_utc=0.,above_utc=0.;
    for(const auto& pass:passes) {
        double candidate_below=0.;
        for(double t=pass.start_utc;t<=pass.end_utc;t+=1.) {
            const auto p=orbit.at(t,site);
            if(p&&p->elevation_deg<=-2.5&&p->elevation_deg>=-3.5)candidate_below=t;
            if(p&&p->elevation_deg>=1.&&candidate_below>0.) {
                below_utc=candidate_below;above_utc=t;break;
            }
        }
        if(above_utc>below_utc)break;
    }
    const auto below=orbit.at(below_utc,site);
    const auto above=orbit.at(above_utc,site);
    check(below_utc>0.&&below&&below->elevation_deg<0.&&below->elevation_deg>=-5.&&
          above_utc>below_utc&&above&&above->elevation_deg>=1.,
          "Pinned RS-44 pass lacks below-horizon receive and rising-horizon samples");

    auto radio=std::make_shared<fixture::FakeRadio>();
    auto monitor=std::make_shared<Monitor>([radio]{return std::make_unique<fixture::LocalRadio>(radio);});
    const auto usb=matrix_ui::Ic7100Usb{"/dev/ttyUSB2","hw:CARD=RIG,DEV=0","paired","1",{}};
    matrix_ui::SatelliteHardware hw{monitor,[&](auto,auto){return usb;},
        [](auto const&){return matrix_ui::Ic7100Playback{"fake PCM",false};}};
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto field=[&](F f)->auto& {return fields[static_cast<std::size_t>(f)];};
    legacy_ui::SatellitePanel panel(fields,hw);
    panel.show(true);
    panel.edit(F::legacy_sat_latitude,std::to_string(site.latitude_deg));
    panel.edit(F::legacy_sat_longitude,std::to_string(site.longitude_deg));
    panel.apply();
    check(panel.select(F::legacy_sat_minimum,"-5")&&
          panel.select(F::legacy_sat_target,std::to_string(id))&&
          panel.select(F::legacy_sat_operation,"data"),
          "Could not configure the pinned Legacy low-elevation receive pass");

    legacy::Settings rx,tx;
    rx.config=tx.config={legacy::Mode::morse,700};
    bool receiving=false;
    for(int i=0;i<100&&!receiving;++i) {
        panel.poll(below_utc+i*.05,rx.config,false);
        receiving=monitor->tuned(id)&&panel.configure(rx,false);
        if(!receiving)std::this_thread::sleep_for(10ms);
    }
    check(receiving&&rx.satellite_if&&rx.if_offsets.size()>=3&&
          !panel.can_send()&&!panel.configure(tx,true)&&!radio->key_entered&&
          field(F::legacy_sat_status).text.find("RX only below horizon")!=std::string::npos&&
          !panel.radio_dial().empty(),
          "Legacy did not listen below 0 degrees or exposed transmit below the horizon: "+
          field(F::legacy_sat_status).text);

    // At the same pinned pass after rise, receiver tracking continues and
    // the below-horizon indication clears. Do not arm TX: this is a receive
    // threshold regression, not a transmit permission.
    bool above_tracking=false;
    for(int i=0;i<100&&!above_tracking;++i) {
        panel.poll(above_utc+i*.05,rx.config,false);
        above_tracking=monitor->tuned(id)&&panel.configure(rx,false);
        if(!above_tracking)std::this_thread::sleep_for(10ms);
    }
    check(above_tracking&&field(F::legacy_sat_status).text.find("RX only below horizon")==std::string::npos&&
          !radio->key_entered,
          "Legacy receive tracking did not continue across the horizon without keying TX");
    panel.show(false);
}
}
int main(int argc,char** argv) {
    try {
        if(argc==3&&std::string_view(argv[1])=="--jo97-wav") {
            test_ft_uplink_trajectory(argv[2]);return 0;
        }
        const auto root=std::filesystem::temp_directory_path()/("dp-legacy-orbit-"+std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
#ifdef _WIN32
        check(!_wputenv_s(L"LOCALAPPDATA",root.c_str()),"fixture home");
#elif defined(__APPLE__)
        check(!setenv("HOME",root.c_str(),1),"fixture home");
#else
        check(!setenv("XDG_DATA_HOME",root.c_str(),1),"fixture home");
#endif
        test_explicit_prediction_save();
        test_fm_power();test_dials();test_shared_power();test_frequency_trims();test_ft_uplink_trajectory();test_converted_station();
        test_tuning_scale();test_search_windows();test_ao7_auto_modes();test_screensaver();test_gnss_station_application();test_pass_list();test_sky();test_globe_scan();test_ft_scan_context();
        test_ft_radio_hold(false);test_ft_radio_hold(true);test_station();test_maintain_receive_only();test_sonate_maintain_receive_only();test_legacy_receive_below_horizon();test_saved_reference();
        test_pass_list_expiring_adjustment();test_passive_forecast();
        std::filesystem::remove_all(root);
        test_live_prediction_refresh();
        std::filesystem::remove_all(root);
        std::cout<<"Legacy satellite tracking checks passed\n";
    }catch(const std::exception& ex) {std::cerr<<ex.what()<<'\n';return 1;}
}
