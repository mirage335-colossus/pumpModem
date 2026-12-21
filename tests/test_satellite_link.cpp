#include "../src/gui/matrix/satellite_link.hpp"
#include "datapump/matrix/message.hpp"
#include "datapump/satellite/uplink.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using namespace datapump;
using namespace datapump::gui::matrix_ui;
void check(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}
const satellite::Mode& mode(int id) {
    const auto modes=satellite::catalog();
    const auto it=std::ranges::find(modes,id,&satellite::Mode::norad);
    if(it==modes.end())throw std::runtime_error("Missing mode");
    return *it;
}
satellite::Position path(double range,double elevation) {
    return {0,0,0,0,elevation,range,0};
}
void budget() {
    const auto& rs=mode(44909);
    const auto reference=path(1000,45),distant=path(2000,45),horizon=path(2000,0);
    const auto x=satellite_cn0(rs,reference,reference,{});
    check(std::abs(x-37.86386)<.0001,"LEO thermal budget or RF units changed");
    const auto uncapped=satellite_cn0(rs,reference,reference,{1});
    for(auto level:{matrix::AveragePower::tenth,matrix::AveragePower::voice,
                    matrix::AveragePower::half,matrix::AveragePower::full}) {
        SatelliteSettings cfg{1,0,3};
        cfg.courtesy=level;
        const auto reduced=satellite_link(rs,reference,reference,cfg);
        const double fraction=matrix::average_fraction(level);
        check(reduced.effective_watts==1&&reduced.mean_watts()==fraction&&
              reduced.inputs.transmit_dbm==30&&std::abs(reduced.cn0_db_hz-uncapped-10*std::log10(fraction))<1e-7,
              "mean-power loss charged twice or compensated by higher drive");
        cfg.watts=40;
        const auto capped=satellite_link(rs,reference,reference,cfg);
        check(std::abs(capped.cn0_db_hz-satellite_cn0(rs,reference,reference,{40*fraction}))<1e-8,
              "courtesy applied after the carrier cap");
    }
    const auto weak=satellite_cn0(rs,distant,reference,{1});
    check(std::abs((uncapped-weak)-6.0206)<.001,"unsaturated uplink failed to track inverse-square power");
    check(std::abs(satellite_cn0(rs,reference,reference,{.25})-weak)<1.e-9,
          "a fourfold power reduction should match doubling the unsaturated uplink range");
    check(std::abs(x-satellite_cn0(rs,reference,distant,{})-6.0206)<.001,
          "downlink range not charged");
    const auto strong=satellite_cn0(rs,path(500,45),reference,{});
    check(strong>x&&strong-x<.01,"output cap or forwarded uplink noise missing");
    check(satellite_cn0(rs,reference,reference,{40,3})>x+2.99,"antenna gain missing");
    check(satellite_cn0(rs,reference,path(1000,5),{})<x-4,"low angle allowance missing");
    check(satellite_cn0(rs,horizon,reference,{})< -1.e6&&
          satellite_cn0(rs,reference,horizon,{})< -1.e6,"path through the Earth");
    const auto unavailable=satellite_link(rs,reference,horizon,{});
    check(!unavailable.plan.fits&&!unavailable.ten_seconds,"unavailable path quoted as usable");
    const auto geo=path(38000,30);
    check(std::abs(satellite_cn0(mode(43700),geo,geo,{})+5.27852)<.03,"microwave transfer reference");
}
void thermal() {
    using namespace satellite;
    check(std::abs(receiver_noise_kelvin(0,3)-(std::pow(10.,.3)-1)*290)<1e-9,
          "passive feeder emission has the wrong reference plane");
    check(std::abs(receiver_noise_kelvin(3,0)-(std::pow(10.,.3)-1)*290)<1e-9,
          "noise figure to temperature conversion");
    check(std::abs(combine_cn0_db_hz(40,40)-(40-10*std::log10(2.)))<1e-10,
          "independent equal relay noises were not combined in linear units");
    const auto& rs=mode(44909);
    const auto quiet=noise_budget(rs,45,1300,NoiseEnvironment::quiet);
    const auto normal=noise_budget(rs,45,1300,NoiseEnvironment::typical);
    const auto noisy=noise_budget(rs,45,1300,NoiseEnvironment::noisy);
    check(std::abs(normal.ground_system_kelvin-890.03953)<.001&&
          std::abs(normal.spacecraft_system_kelvin-833.49394)<.001,
          "documented receiver/spacecraft thermal reference changed");
    check(normal.ground_system_kelvin==normal.ground_antenna_kelvin+normal.ground_receiver_kelvin&&
          quiet.ground_system_kelvin<normal.ground_system_kelvin&&
          normal.ground_system_kelvin<noisy.ground_system_kelvin,
          "environment noise or reference plane missing");
    check(quiet.spacecraft_system_kelvin==noisy.spacecraft_system_kelvin,
          "listener environment changed the spacecraft footprint noise");
    const auto vhf=noise_budget(mode(43803),45,600);
    const auto hf=noise_budget(mode(7530),45,1450);
    check(hf.ground_system_kelvin>10*vhf.ground_system_kelvin&&
          vhf.ground_system_kelvin>normal.ground_system_kelvin,
          "HF/VHF/UHF antenna temperatures collapsed to one value");
    check(noise_budget(rs,45,600).spacecraft_system_kelvin>
          noise_budget(rs,45,2000).spacecraft_system_kelvin,
          "spacecraft Earth filling omitted altitude");
    const auto p=path(1000,45);
    const RelaySignal signal{10*std::log10(40.),transponder(rs)};
    const auto a=relay_budget(rs,p,p,signal,0,NoiseEnvironment::quiet);
    const auto b=relay_budget(rs,p,p,signal,0,NoiseEnvironment::noisy);
    check(a.cn0_db_hz>b.cn0_db_hz&&a.carrier_eirp_dbw==b.carrier_eirp_dbw&&
          a.uplink_cn0_db_hz==b.uplink_cn0_db_hz,
          "ground noise changed transfer gain or uplink noise");
    const auto high=relay_budget(rs,p,p,signal,100,NoiseEnvironment::quiet);
    check(std::abs(a.with_rx_improvement(100)-high.cn0_db_hz)<1e-9&&
          high.with_rx_improvement(20)-high.cn0_db_hz<.001&&
          a.with_rx_improvement(3)-a.cn0_db_hz>2.99,"RX credit bypassed the uplink noise floor");
    check(high.cn0_db_hz<=high.uplink_cn0_db_hz&&
          high.uplink_cn0_db_hz-high.cn0_db_hz<.001,
          "receive gain escaped forwarded spacecraft noise");
    auto overdriven=signal;
    overdriven.uplink_eirp_dbw+=40;
    const auto close=relay_budget(rs,path(100,90),p,overdriven);
    check(close.carrier_eirp_dbw==signal.payload.carrier_eirp_dbw&&
          close.uplink_cn0_db_hz>high.uplink_cn0_db_hz,
          "strong/close uplink escaped its assumed per-carrier EIRP cap");
    check(!std::isfinite(relay_budget(rs,path(INFINITY,45),p,signal).cn0_db_hz),
          "nonfinite range produced a usable thermal link");
}
void amplification() {
    using namespace satellite;
    const auto& rs=catalog()[0];
    const auto p=path(1300,65);
    const auto link=satellite_link(rs,p,p,{1});
    const auto& r=link.relay;
    const auto payload=transponder(rs);
    for(const int id:{62391,27607,25544}) {
        auto beacon=mode(id);
        for(bool nominal_uplink:{false,true}) {
            if(nominal_uplink)beacon.uplink_hz=rs.uplink_hz;
            const auto unavailable=transponder(beacon);
            check(unavailable.shared_watts==0&&!std::isfinite(unavailable.gain_db())&&
                  !std::isfinite(unavailable.target_eirp_dbw(beacon,p.range_km))&&
                  !std::isfinite(payload.target_eirp_dbw(beacon,p.range_km))&&
                  uplink_watts(beacon,p,40,0)==0,"receive-only helper fabricated a transmit path");
            check(!std::isfinite(relay_budget(beacon,p,p,{0,payload}).cn0_db_hz),
                  "receive-only helper fabricated a relay budget");
        }
    }
    auto no_uplink=rs;
    no_uplink.uplink_hz=0;
    check(!std::isfinite(transponder(no_uplink).gain_db())&&uplink_watts(no_uplink,p,40,0)==0,
          "missing uplink fabricated a transmit path");
    check(std::abs(r.spacecraft_input_dbm-(30-r.uplink_loss_db))<1e-9&&
          std::abs(r.ground_input_dbm-(30-r.uplink_loss_db+payload.gain_db()-r.downlink_loss_db))<1e-9&&
          std::abs(r.carrier_eirp_dbw+30-r.spacecraft_input_dbm-payload.gain_db())<1e-9,
          "lost spacecraft gain or charged a path twice");
    check(r.uplink_cn0_db_hz>55&&r.downlink_cn0_db_hz<r.uplink_cn0_db_hz&&
          std::abs(payload.gain_db()-122.9897)<.001,"RS-44 terminal references");
    const auto limit=satellite_link(rs,p,p,{40});
    check(std::abs(limit.relay.carrier_eirp_dbw-10*std::log10(.05))<1e-9,
          "full transponder power assigned to one signal");
    auto lower=payload;
    lower.input_dbm+=10;
    const auto changed=relay_budget(rs,p,p,{0,lower});
    check(std::abs(changed.carrier_eirp_dbw-r.carrier_eirp_dbw+10)<1e-9&&
          changed.uplink_cn0_db_hz==r.uplink_cn0_db_hz,"amplifier gain changed input noise or carrier");
    for(auto i:{3,4}) {
        const auto ao=transponder(catalog()[i]);
        const auto scale=std::pow(10.,ao.target_eirp_dbw(catalog()[i],3218.688)/10.);
        check(std::abs(scale-(i==3?18.:50./15))<1e-8,"AO-7 reference EIRP lost its polarization plane");
        if(i==3)check(std::abs(ao.gain_db()-130.)<1e-8,"AO-7 A terminal gain");
    }
    const auto geo=transponder(catalog()[2]);
    check(geo.receive_dbi==24&&std::abs(geo.gain_db()-157.3)<1.e-8&&
          std::abs(geo.carrier_eirp_dbw-3.85)<1e-8,"QO-100 beam gains");
}
void planning() {
    const auto& rs=mode(44909);
    const auto high=path(1300,75),low=path(2100,10);
    const auto quote=satellite_link(rs,high,high,{});
    check(quote.inputs.path_loss_db==quote.path_loss_db&&quote.inputs.reserve_db==13&&
          quote.inputs.shift_oscillator=="ic-7100"&&quote.inputs.spread=="hf-best","satellite declarations");
    check(quote.plan.fits&&quote.plan.margin_db>=13&&quote.plan.cn0_db_hz<=quote.cn0_db_hz&&
          quote.cn0_db_hz-quote.plan.cn0_db_hz<1,"conservative equivalent C/N0");
    const auto strong=satellite_link(rs,high,high,{40,16},500);
    check(strong.plan.fits&&strong.plan.profile.fsk_rate_hz()>quote.plan.profile.fsk_rate_hz()&&
          strong.ten_seconds<quote.ten_seconds,"Auto did not respond to the improved satellite path");
    check(strong.plan.profile.absolute_carrier_hz==rs.uplink_hz+500,"offset omitted from profile");
    const auto shifted=satellite_link(rs,high,high,{},500);
    check(shifted.plan.profile.absolute_carrier_hz==rs.uplink_hz+500,"cache lost RF carrier");
    const auto weak=satellite_link(rs,low,low,{.1});
    check(!weak.plan.fits&&!weak.ten_seconds,"inadequate energy quoted as a usable duration");
    const auto better=detail::sensitivity_quote(weak,3.25);
    check(std::abs(better.cn0_db_hz-weak.relay.with_rx_improvement(3.25))<1.e-10&&
          better.inputs.reserve_db==weak.inputs.reserve_db&&
          better.inputs.transmit_dbm==weak.inputs.transmit_dbm&&
          better.effective_watts==weak.effective_watts,
          "sensitivity diagnostic changed actual transmit power or requested reserve");
    const auto controlled=satellite_link(rs,high,high,{40,0,13,satellite::NoiseEnvironment::typical,true});
    const auto limited=satellite_link(rs,high,high,{4,0,13,satellite::NoiseEnvironment::typical,true});
    check(controlled.effective_watts>0&&controlled.effective_watts<=4&&
          controlled.cn0_db_hz==limited.cn0_db_hz&&
          controlled.inputs.transmit_dbm==limited.inputs.transmit_dbm,
          "automatic satellite quote retained a power declaration above 4 W");
    const auto unachievable=satellite_link(rs,high,high,
        {40,36,13,satellite::NoiseEnvironment::typical,true});
    check(!unachievable.effective_watts&&!unachievable.plan.fits&&!std::isfinite(unachievable.cn0_db_hz),
          "sub-percent automatic power produced a fictitious usable link");
    const auto relaxed=satellite_link(rs,high,high,{40,0,3});
    check(relaxed.plan.fits&&relaxed.ten_seconds<quote.ten_seconds,"requested margin ignored");
    const auto& p=quote.plan.profile;
    const auto raw=matrix::encode_message(matrix::MessageKind::raw_bits,std::array<std::uint8_t,10>{});
    check(raw.size()==1&&quote.ten_seconds==p.word_offset(0,2)/double(p.iq_rate_hz()),"raw word or closure duration");
    const auto train=matrix::acquisition_train(raw,2,2);
    check(satellite_airtime(p,raw.size(),2,2,137)==satellite_airtime(p,train.size(),0,2,137)&&
          satellite_airtime(p,train.size(),0,2,137)==p.word_offset(137,train.size()+2)/double(p.iq_rate_hz()),
          "acquisition and quiet slots must be counted exactly once");
}
void receive_only_targets() {
    const auto overhead=path(800,65);
    for(const int id:{62391,27607,25544}) {
        const auto& beacon=mode(id);
        check(beacon.receive_only(),"target must be receive-only");
        const auto noise=noise_budget(beacon,65.);
        check(std::isfinite(noise.ground_system_kelvin)&&noise.ground_system_kelvin>0&&
              std::isnan(noise.spacecraft_system_kelvin),"receive-only target has only a downlink noise budget");
        for(const double offset:{0.,145900000.,-290000000.}) {
            const auto quote=satellite_link(beacon,overhead,overhead,
                {40,20,0,satellite::NoiseEnvironment::quiet,true},offset);
            check(!quote.plan.fits&&!quote.ten_seconds&&!quote.effective_watts&&
                  !std::isfinite(quote.cn0_db_hz)&&!quote.inputs.carrier_hz,
                  "receive-only mode produced a transmit link");
            check(!std::isfinite(satellite_cn0(beacon,overhead,overhead,{})),
                  "receive-only mode produced a two-hop budget");
        }
    }
}
void waveform_tradeoff() {
    const auto& rs=mode(44909);
    const auto el=satellite::builtin_elements().at(rs.norad);
    const satellite::Orbit orbit(el.line1,el.line2);
    const auto tx=*orbit.at(1797778980.,{30.5129,-97.8187,0});
    const auto rx=*orbit.at(1797778980.,{27.5129,-97.8187,0});
    // Match the prior spacing decision bins under the updated amplifier
    // model. A stronger downlink needs a larger reserve for the slow bin.
    const auto link=satellite_link(rs,tx,rx,{40,0,22});
    const auto& p=link.plan.profile;
    check(link.plan.fits&&p.coded_mfsk&&p.position_count()==64&&p.tone_spacing_hz()==31.25&&
          p.fsk_rate_hz()==3.125&&std::abs(link.ten_seconds-266.24)<.001&&
          std::abs(link.cn0_db_hz-35.86345)<.001&&link.plan.margin_db>=22,
          "RS-44 Auto quote lost its denser qualified profile");
    const auto stronger=satellite_link(rs,tx,rx,{40,3,20});
    const auto& fast=stronger.plan.profile;
    check(stronger.plan.fits&&stronger.plan.margin_db>=20&&fast.coded_mfsk&&
          fast.position_count()==64&&fast.tone_spacing_hz()==31.25&&fast.fsk_rate_hz()==6.25&&
          std::abs(stronger.ten_seconds-40.96)<.001,"lost faster five-look RS-44 forecast");
    const auto wider=satellite_link(rs,tx,rx,{40,6,20});
    check(wider.plan.fits&&wider.plan.margin_db>=20&&wider.plan.profile.position_count()==32&&
          wider.plan.profile.tone_spacing_hz()==62.5&&wider.plan.profile.fsk_rate_hz()==15.625&&
          std::abs(wider.ten_seconds-16.384)<.001,"forced narrower spacing on a faster wide path");
    const auto alternate=satellite_15hz_seconds(link);
    check(alternate&&std::abs(*alternate-786.432)<.001&&
          satellite_link(rs,tx,rx,{40,0,22}).ten_seconds==link.ten_seconds,"comparison polluted Auto cache");
    check(!satellite_15hz_seconds(satellite_link(rs,tx,path(1000,0),{})),
          "alternative advertised without a shared path");
}
}
int main() {
    try {
        budget();
        thermal();
        amplification();
        planning();
        receive_only_targets();
        waveform_tradeoff();
        std::cout<<"Satellite link checks passed\n";
        return 0;
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
