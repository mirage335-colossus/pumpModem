#include "datapump/tunnel/simulation.hpp"
#include "datapump/tunnel/sonate.hpp"
#include "datapump/tunnel/mission.hpp"
#include "datapump/tunnel/symbols.hpp"
#include "datapump/tunnel/stream.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <vector>

using namespace datapump::tunnel;
namespace {
void check(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
}
template<class F> void rejected(F&& action,const char* message) {
    try {action();}catch(const std::invalid_argument&) {return;}
    throw std::runtime_error(message);
}
std::vector<float> tone() {
    std::vector<float> result(4800);
    for(std::size_t i=0;i<result.size();++i)
        result[i]=static_cast<float>(.7*std::cos(2*std::numbers::pi*1200*i/sample_rate));
    return result;
}
void exact_and_delayed() {
    const auto input=tone();
    DownlinkConfig config;
    config.spread=Spread::none;config.add_noise=false;config.reply_delay_seconds=0;
    const auto clean=simulate_downlink(input,config);
    check(clean.samples==input,"None channel changed an exact bypass");
    check(clean.telemetry.propagation_tail_samples==0&&clean.telemetry.noise_variance==0,
          "None channel reported nonexistent effects");
    config.reply_delay_seconds=.125;
    const auto delayed=simulate_downlink(input,config);
    check(delayed.samples.size()==input.size()+6000&&
          delayed.telemetry.reply_delay_samples==6000,"simplex reply delay lost samples");
    check(std::ranges::all_of(std::span(delayed.samples).first(6000),
                            [](float x){return x==0;})&&
          std::equal(input.begin(),input.end(),delayed.samples.begin()+6000),
          "delayed simplex reply changed its waveform");
    check(delayed.telemetry.source_samples==input.size()&&
          delayed.telemetry.output_samples==delayed.samples.size(),"channel sample telemetry");
}
void link_budget_and_noise() {
    const auto input=tone();
    DownlinkConfig config;
    config.loss_db=140; // Keep this 54 dB-Hz noise calibration independent of the operating default.
    config.spread=Spread::none;config.reply_delay_seconds=0;
    const auto a=simulate_downlink(input,config);
    const auto again=simulate_downlink(input,config);
    check(a.samples==again.samples,"seeded simulation was not repeatable");
    const auto budget=link_budget(config);
    check(budget.received_power_dbm==-110&&budget.cn0_db_hz==54&&
          config.margin_db==6&&budget.planning_cn0_db_hz==48,"downlink budget or planning reserve was wrong");
    const double expected=.245*24000*std::pow(10.,-5.4);
    check(std::abs(a.telemetry.noise_variance/expected-1)<1e-6,
          "real PCM noise variance used the wrong reference bandwidth");
    config.loss_db+=10;
    const auto weaker=simulate_downlink(input,config);
    check(std::abs(weaker.telemetry.noise_variance/a.telemetry.noise_variance-10)<1e-12,
          "10 dB loss did not multiply receiver-noise ratio by ten");
    config.loss_db-=10;config.margin_db=50;
    check(simulate_downlink(input,config).samples==a.samples,
          "planning margin incorrectly attenuated physical samples");
    config.margin_db=13;config.loss_db=157;
    check(planning_margin_db(config,100)>0&&planning_margin_db(config,50)<0,
          "planning reserve did not distinguish the slow profiles");
    check(std::abs(planning_margin_db(config,100)-planning_margin_db(config,50)-10*std::log10(2.))<1e-9,
          "nominal halving of the rate changed the wrong allowance");
    config.loss_db=200;
    check(planning_margin_db(config,100)<0,"weak link incorrectly met the Auto reserve");
    rejected([&]{planning_margin_db(config,0);},"unknown rate used in link budget");
}
void rf_front_ends() {
    std::vector<float> input(sample_rate/2);
    for(std::size_t n=0;n<input.size();++n)
        input[n]=static_cast<float>(.7*std::sin(2*std::numbers::pi*1200*n/sample_rate));
    DownlinkConfig config;
    config.front_end=FrontEnd::usb;config.spread=Spread::none;
    config.add_noise=false;config.reply_delay_seconds=0;
    const auto usb=simulate_downlink(input,config);
    check(usb.samples.size()==input.size()+510&&usb.samples==simulate_downlink(input,config).samples,
          "USB RF path lost filter tail or deterministic phase");
    double power=0;for(auto x:usb.samples)power+=double(x)*x;
    check(power/usb.samples.size()>.05&&usb.telemetry.rf_start_offset_hz==550&&
          usb.telemetry.rf_end_offset_hz==550&&usb.telemetry.noise_variance==0,
          "USB passband did not preserve the modeled carrier and sideband");
    config.add_noise=true;
    const auto noisy=simulate_downlink(input,config);
    const auto expected=sample_rate*std::pow(10.,-link_budget(config).cn0_db_hz/10.);
    check(std::abs(noisy.telemetry.rf_noise_variance/expected-1)<1e-12&&
          noisy.telemetry.noise_variance==noisy.telemetry.rf_noise_variance,
          "complex RF noise did not use unit-carrier C/N0");
    // A constant RF carrier in the USB slice must have unity
    // complex passband gain before the real SSB projection (factor of two).
    std::vector<float> silence(sample_rate/2,0);
    config.add_noise=false;config.rf_offset_hz=550;config.rf_drift_hz_s=0;
    const auto carrier=simulate_downlink(silence,config);
    double carrier_power=0;
    for(std::size_t n=128;n+128<carrier.samples.size();++n)
        carrier_power+=double(carrier.samples[n])*carrier.samples[n];
    carrier_power/=carrier.samples.size()-256;
    check(carrier_power>1.85&&carrier_power<2.15,
          "USB RF passband did not preserve unity carrier gain");

    // Fading/outage removes only the wanted RF signal. Receiver thermal noise
    // is added after the fading path and must remain at the USB output.
    config.add_noise=true;config.outage_period_seconds=1;config.outage_fraction=1;
    const auto noise_only=simulate_downlink(silence,config);
    double noise_power=0;
    for(const auto sample:noise_only.samples)noise_power+=double(sample)*sample;
    noise_power/=noise_only.samples.size();
    const double expected_usb_noise=noise_only.telemetry.rf_noise_variance*
        2*(3450-200)/sample_rate;
    check(noise_only.telemetry.outage_samples==silence.size()&&
          noise_power>expected_usb_noise*.65&&noise_power<expected_usb_noise*1.35,
          "RF thermal noise disappeared during a complete satellite outage");
    config.outage_period_seconds=0;config.outage_fraction=0;
    config.add_noise=false;config.rf_offset_hz=900;config.rf_drift_hz_s=-100;
    const auto drift=simulate_downlink(input,config);
    check(drift.telemetry.rf_start_offset_hz==900&&
          std::abs(drift.telemetry.rf_end_offset_hz-(900-100*(input.size()-1.)/sample_rate))<1e-9,
          "RF frequency offset or drift telemetry");
    config.front_end=FrontEnd::fm;config.rf_offset_hz=0;config.rf_drift_hz_s=0;
    const auto fm=simulate_downlink(input,config);
    power=0;for(auto x:fm.samples)power+=double(x)*x;
    check(fm.samples.size()==input.size()+507&&power/fm.samples.size()>.05,
          "Matched FM control did not pass the discriminator audio");
    config.front_end=FrontEnd::usb;config.spread=Spread::hf_best;
    const auto multipath=simulate_downlink(input,config);
    check(multipath.samples.size()==input.size()+24+510&&
          multipath.telemetry.propagation_tail_samples==24,
          "USB RF multipath dropped propagation or filter tails");
    config.rf_offset_hz=1501;
    rejected([&]{simulate_downlink(input,config);},"RF model accepted an out-of-range carrier offset");
    config.front_end=FrontEnd::if12;
    config.rf_offset_hz=6001;
    rejected([&]{simulate_downlink(input,config);},"IF model accepted a carrier beyond the filter edge");
    config.rf_offset_hz=550;config.rf_drift_hz_s=201;
    rejected([&]{simulate_downlink(input,config);},"RF model accepted an out-of-range drift");
    config.rf_drift_hz_s=0;config.front_end=static_cast<FrontEnd>(99);
    rejected([&]{simulate_downlink(input,config);},"RF model accepted an unknown receiver front end");
}
void gaussian_channel_and_limits() {
    const auto input=tone();
    DownlinkConfig config;
    config.add_noise=false;config.reply_delay_seconds=0;
    const auto faded=simulate_downlink(input,config);
    check(faded.samples.size()==input.size()+86&&
          faded.telemetry.propagation_tail_samples==86,
          "HF Best lost analytic-filter or delayed-ray tails");
    check(faded.telemetry.delay_spread_ms==.5&&faded.telemetry.doppler_width_hz==.1,
          "HF Best did not report its actual configured law");
    check(faded.samples!=input&&faded.samples==simulate_downlink(input,config).samples,
          "HF Best was bypassed or reset its seed");
    config.seed=2;
    check(faded.samples!=simulate_downlink(input,config).samples,
          "HF Best ignored its independent realization seed");
    const std::vector<float> impulse{1};
    const auto tail=simulate_downlink(impulse,config);
    check(tail.samples.size()==87&&tail.samples.back()!=0,
          "HF Best discarded its final nonzero delayed filter response");
    config.loss_db=std::numeric_limits<double>::quiet_NaN();
    rejected([&]{simulate_downlink(input,config);},"channel accepted nonfinite loss");
    config=DownlinkConfig{};
    auto nonfinite=input;nonfinite[13]=std::numeric_limits<float>::infinity();
    rejected([&]{simulate_downlink(nonfinite,config);},"channel accepted nonfinite audio");
    config.spread=static_cast<Spread>(99);
    rejected([&]{simulate_downlink(input,config);},"channel accepted an unknown spread");
    std::stop_source stop;
    stop.request_stop();
    config=DownlinkConfig{};
    const auto cancelled=simulate_downlink(input,config,stop.get_token());
    check(cancelled.telemetry.cancelled&&cancelled.samples.empty(),
          "channel ignored cancellation");
}
void continuous_scenarios() {
    const auto input=tone();
    auto whole=input;whole.insert(whole.end(),input.begin(),input.end());
    DownlinkConfig config;
    config.add_noise=false;config.reply_delay_seconds=0;
    config.fade_period_seconds=7;config.fade_min_power=.1;
    const auto uninterrupted=simulate_downlink(whole,config);
    config.scenario_time_seconds=input.size()/double(sample_rate);
    const auto continuation=simulate_downlink(input,config);
    // Skip the independent analytic-filter boundary. The physical fading
    // trajectory must agree on the identical interior waveform and clock.
    for(std::size_t i=87;i<input.size();++i)
        check(std::abs(continuation.samples[i]-uninterrupted.samples[input.size()+i])<1e-6,
              "Gaussian/attitude fading restarted between sequential replies");
    config=DownlinkConfig{};
    config.spread=Spread::none;config.add_noise=false;config.reply_delay_seconds=0;
    config.outage_period_seconds=1;config.outage_fraction=.25;
    const auto blocked=simulate_downlink(input,config);
    check(blocked.telemetry.outage_samples==input.size()&&
          std::ranges::all_of(blocked.samples,[](float value){return value==0;}),
          "declared synthetic outage left a wanted signal present");
    config.scenario_time_seconds=.5;
    check(simulate_downlink(input,config).samples==input,
          "synthetic outage failed to reopen at the continuing pass clock");
    config.outage_period_seconds=0;config.add_noise=true;config.scenario_time_seconds=0;
    const auto first=simulate_downlink(input,config);
    config.scenario_time_seconds=.1;
    check(first.samples!=simulate_downlink(input,config).samples,
          "successive replies reused the same receiver-noise draws");
    configure_relay_channel(config,"sonate-2");
    check(std::abs(config.relay_power_dbm-sonate_output_dbm)<1e-9&&
          config.fade_period_seconds==0&&config.outage_period_seconds==120&&
          std::abs(config.outage_fraction-1./120)<1e-12,
          "SONATE generic fixture modeled an unsupported rotation or lost its greeting interval");
    configure_relay_channel(config,"iss-vhf");
    check(config.relay_power_dbm==30&&config.fade_period_seconds==90,
          "ISS scenario silently used the SONATE stress");
}
void sonate_physical_exchange() {
    const datapump::satellite::Site cedar{30.5052,-97.8203,240};
    Mission mission;
    mission.station(cedar);
    const auto orbit=mission.orbit(59112);
    check(orbit.has_value(),"Bundled SONATE-2 orbit missing from Tunnel mission");
    const auto forecast=mission.forecast("sonate-2",orbit->epoch_utc(),10,86400);
    check(!forecast.passes.empty(),"Bundled SONATE-2 orbit had no forecast pass at its epoch");
    const auto& pass=forecast.passes.front();
    const auto geometry=sonate_geometry(*orbit,{},cedar,cedar,pass.peak_utc);
    check(std::ranges::all_of(geometry.up,[](const auto& p){return p.elevation_deg>=10;})&&
          std::ranges::all_of(geometry.down,[](const auto& p){return p.elevation_deg>=10;}),
          "SONATE geometry did not sample the predicted usable pass");

    DownlinkConfig link;
    link.front_end=FrontEnd::usb;
    link.spread=Spread::none;
    link.add_noise=false;
    SonateScenario scenario;
    scenario.uplink_midpoint_dbm=-160;
    scenario.spin_deg_s=0;
    scenario.vertical_tecu=0;
    scenario.greeting_seconds=0;
    scenario.busy_fraction=0;
    // Select a clear attitude for the isolated loss checks. Epochs change
    // with the embedded elements, so do not require a particular pose.
    for(;scenario.seed<64;++scenario.seed) {
        const auto probe=sonate_exchange(geometry,scenario,link);
        if(probe.status==SonateStatus::repeated&&probe.uplink_dbm>-120&&
           std::abs(probe.eirp_dbm-sonate_output_dbm)<3)break;
    }
    check(scenario.seed<64,"No usable SONATE orientation");
    const auto first=sonate_exchange(geometry,scenario,link);
    const auto second=sonate_exchange(geometry,scenario,link);
    check(first.status==SonateStatus::repeated&&first.channel.front_end==FrontEnd::usb&&
          first.channel.spread==Spread::none&&first.channel.scenario_time_seconds==geometry.start_utc+geometry.up_seconds&&
          first.eirp_dbm==second.eirp_dbm&&first.cn0_db_hz==second.cn0_db_hz&&
          first.uplink_dbm==second.uplink_dbm,
          "Seeded SONATE exchange was not repeatable or discarded receiver configuration");
    check(std::abs(first.eirp_dbm-sonate_output_dbm)<=3.0,
          "SONATE conducted output was confused with an unsupported high-gain EIRP");

    auto inactive=scenario;
    inactive.active=false;
    check(sonate_exchange(geometry,inactive,link).status==SonateStatus::inactive,
          "Inactive SONATE amateur payload repeated an uplink");
    auto busy=scenario;
    busy.busy_fraction=1;
    check(sonate_exchange(geometry,busy,link).status==SonateStatus::busy,
          "Fully occupied SONATE digipeater unexpectedly repeated a packet");

    // At equal packet acceptance, ground TX power must not set the spacecraft
    // output. The two wattages differ by exactly 10 dB.
    auto accepted=scenario;
    accepted.uplink_midpoint_dbm=-160;
    accepted.tx_watts=50;
    const auto fifty=sonate_exchange(geometry,accepted,link);
    accepted.tx_watts=5;
    const auto five=sonate_exchange(geometry,accepted,link);
    check(fifty.status==SonateStatus::repeated&&five.status==SonateStatus::repeated&&
          std::abs((fifty.uplink_dbm-five.uplink_dbm)-10)<1e-8&&
          fifty.eirp_dbm==five.eirp_dbm&&fifty.cn0_db_hz==five.cn0_db_hz,
          "Ground transmit power incorrectly altered SONATE's fixed-power downlink");
    // The acceptance curve is probabilistic. Compare the same draw for
    // each power, and require a strict gain somewhere in the ensemble.
    bool gained=false;
    accepted.uplink_midpoint_dbm=-107;
    for(accepted.seed=1;accepted.seed<=128;++accepted.seed) {
        accepted.tx_watts=50;
        const bool strong=sonate_exchange(geometry,accepted,link).status==SonateStatus::repeated;
        accepted.tx_watts=5;
        const bool weak=sonate_exchange(geometry,accepted,link).status==SonateStatus::repeated;
        check(!weak||strong,"Higher power reduced SONATE packet acceptance");
        gained|=strong&&!weak;
    }
    check(gained,"SONATE uplink ignored its configured packet threshold");

    auto indoor=link;
    indoor.indoor_loss_db=12;
    const auto obstructed=sonate_exchange(geometry,scenario,indoor);
    check(obstructed.status==SonateStatus::repeated&&
          std::abs(obstructed.cn0_db_hz-first.cn0_db_hz+12)<1e-8&&
          obstructed.eirp_dbm==first.eirp_dbm,
          "Ground indoor attenuation did not affect only the return link");
    const auto pattern=[](double elevation) {
        return -20.*std::log10(std::cos(elevation*std::numbers::pi/180.));
    };
    auto gain=link;
    gain.antenna_gain_db=5;
    const auto vertical=sonate_exchange(geometry,scenario,gain);
    gain.antenna_gain_db=6;
    const auto directional=sonate_exchange(geometry,scenario,gain);
    check(directional.status==SonateStatus::repeated&&directional.uplink_dbm==first.uplink_dbm&&
          directional.eirp_dbm==first.eirp_dbm&&std::abs(vertical.cn0_db_hz-first.cn0_db_hz-5)<1e-8&&
          std::abs(directional.cn0_db_hz-vertical.cn0_db_hz-4-pattern(geometry.down[1].elevation_deg))<1e-8,
          "SONATE RX did not replace exactly one installed vertical with a tracked antenna");
    // Hold the uplink elevation fixed to compare the weakest of all three
    // samples across antennas. A shadow does not reclassify the beam.
    auto fixed=geometry;
    fixed.up.fill(geometry.up[1]);
    auto tx=scenario;
    tx.tx_gain_dbi=5;
    const auto tx_vertical=sonate_exchange(fixed,tx,link);
    tx.tx_gain_dbi=6;
    const auto tx_beam=sonate_exchange(fixed,tx,link);
    tx.tx_obstruction_db=7;
    double level=0.;
    (void)sonate_capture(fixed,tx,level);
    check(tx_beam.cn0_db_hz==first.cn0_db_hz&&tx_vertical.cn0_db_hz==first.cn0_db_hz&&
          std::abs(tx_beam.uplink_dbm-tx_vertical.uplink_dbm-4-pattern(fixed.up[1].elevation_deg))<1e-8&&
          std::abs(level-tx_beam.uplink_dbm+7)<1e-8,
          "SONATE capture mixed antenna type, obstruction or regenerated reply power");
    auto study=scenario;
    study.net_vertical_reference=true;
    const auto reference=sonate_exchange(geometry,study,link);
    const auto corrected=sonate_exchange(geometry,study,gain);
    check(std::abs(reference.cn0_db_hz-first.cn0_db_hz-3)<1.e-8&&
          std::abs(reference.uplink_dbm-first.uplink_dbm-3)<1.e-8&&
          std::abs(corrected.cn0_db_hz-reference.cn0_db_hz-6)<1.e-8,
          "SONATE net vertical study changed its fixed antenna or counted feed loss twice");

    // Isolate the receiving ground vertical's elevation pattern while
    // retaining the propagated orbit and range. Search a small bounded seed
    // set so the comparison cannot accidentally select a spacecraft null at
    // the broadside reference elevation.
    auto overhead=geometry;
    auto broadside=geometry;
    for(auto& p:overhead.down)p.elevation_deg=90;
    for(auto& p:broadside.down)p.elevation_deg=0;
    SonateExchange zenith, low_angle;
    bool isolated_null=false;
    for(std::uint64_t seed=1;seed<=64&&!isolated_null;++seed) {
        auto orientation=scenario;
        orientation.seed=seed;
        orientation.uplink_midpoint_dbm=-160;
        zenith=sonate_exchange(overhead,orientation,link);
        low_angle=sonate_exchange(broadside,orientation,link);
        isolated_null=zenith.status==SonateStatus::repeated&&
                      low_angle.status==SonateStatus::repeated&&
                      zenith.cn0_db_hz<low_angle.cn0_db_hz-80;
    }
    check(isolated_null,
          "Ground vertical antenna zenith null was not represented");

    // The signed field is not an energy-only fade: a coherent receiver must
    // retain the phase reversal. Use a geometry with effectively constant
    // pose through the packet and find two deterministic attitudes on either
    // side of the pattern. A clean audio projection must reverse polarity.
    const auto short_geometry=sonate_geometry(*orbit,{},cedar,cedar,pass.peak_utc,
                                               .001,.001,.001);
    SonateExchange positive,negative;
    bool have_signed_pair=false;
    for(std::uint64_t seed=1;seed<=128&&!have_signed_pair;++seed) {
        auto orientation=scenario;
        orientation.seed=seed;
        orientation.uplink_midpoint_dbm=-160;
        const auto candidate=sonate_exchange(short_geometry,orientation,link);
        const bool all_positive=std::ranges::all_of(candidate.channel.reply_field,
                                                     [](double v){return v>1e-6;});
        const bool all_negative=std::ranges::all_of(candidate.channel.reply_field,
                                                     [](double v){return v<-1e-6;});
        if(all_positive)positive=candidate;
        if(all_negative)negative=candidate;
        have_signed_pair=positive.status==SonateStatus::repeated&&
                         negative.status==SonateStatus::repeated&&
                         std::ranges::all_of(positive.channel.reply_field,
                                             [](double v){return v>1e-6;})&&
                         std::ranges::all_of(negative.channel.reply_field,
                                             [](double v){return v<-1e-6;});
    }
    check(have_signed_pair,"Could not produce deterministic signed SONATE field cases");
    auto positive_link=positive.channel;
    auto negative_link=negative.channel;
    positive_link.add_noise=negative_link.add_noise=false;
    positive_link.spread=negative_link.spread=Spread::none;
    positive_link.front_end=negative_link.front_end=FrontEnd::audio;
    const auto positive_audio=simulate_downlink(tone(),positive_link);
    const auto negative_audio=simulate_downlink(tone(),negative_link);
    double signed_correlation=0,positive_energy=0,negative_energy=0;
    for(std::size_t i=0;i<std::min(positive_audio.samples.size(),negative_audio.samples.size());++i) {
        signed_correlation+=positive_audio.samples[i]*negative_audio.samples[i];
        positive_energy+=positive_audio.samples[i]*positive_audio.samples[i];
        negative_energy+=negative_audio.samples[i]*negative_audio.samples[i];
    }
    check(signed_correlation<0&&positive_energy>0&&negative_energy>0,
          "Clean no-noise downlink discarded signed field phase reversal");

    auto spin=scenario;
    spin.spin_deg_s=5;
    const auto tumbling=sonate_exchange(geometry,spin,link);
    check(std::abs(tumbling.cn0_db_hz-first.cn0_db_hz)>.01,
          "Separate post-launch spin scenario did not vary the measured field");

    auto below=geometry;
    below.down[1].elevation_deg=-1;
    check(sonate_exchange(below,scenario,link).status==SonateStatus::horizon,
          "Below-horizon SONATE return path was accepted");
    auto invalid=scenario;
    invalid.tx_watts=0;
    rejected([&]{sonate_exchange(geometry,invalid,link);},
             "SONATE model accepted a nonpositive ground transmitter power");
    rejected([&]{sonate_geometry(*orbit,{},cedar,cedar,pass.peak_utc,0,1,.35);},
             "SONATE geometry accepted a zero-duration packet");
}
void budgets_and_unavailable_grid() {
    constexpr std::array<std::size_t,8> page_widths{80,40,40,20,10,8,4,2};
    for(std::size_t i=0;i<rate_dividers.size();++i)
        check(stripe_bytes(rate_dividers[i],true)==page_widths[i],
              "compact page stripe width did not match its fixed profile");
    check(stripe_bytes(1)==150&&parity_symbols(1)==16&&stripe_bytes(100)==1&&stripe_bytes(100,true)==2,
          "fast bulk profile or slow default geometry changed");
    check(exchange_seconds(1,.35,true)<exchange_seconds(1,.35,false),
          "compact page did not charge its smaller packet geometry");
    check(pass_budget(PassUse::shortest,600,5).complete_exchanges==1&&
          pass_budget(PassUse::percent10,600,5).complete_exchanges==12&&
          pass_budget(PassUse::percent25,600,5).complete_exchanges==30&&
          pass_budget(PassUse::percent50,600,5).complete_exchanges==60&&
          pass_budget(PassUse::percent75,600,5).complete_exchanges==90,
          "pass-use settings did not preserve their distinct exchange budgets");
    check(pass_budget(PassUse::shortest,2,5).complete_exchanges==0,
          "short pass admitted an incomplete delayed exchange");
    const auto minimum_train=pass_budget(pass_use(10),100,4,10);
    check(minimum_train.usable_seconds==40&&minimum_train.complete_exchanges==10&&
          minimum_train.complete_trains==1,
          "preferred percentage failed to reserve one complete train");
    const auto too_short=pass_budget(pass_use(75),20,4,10);
    check(too_short.usable_seconds==20&&too_short.complete_trains==0,
          "pass budget spent time beyond the actual window to finish a train");
    rejected([]{pass_use(11);},"pass-use helper accepted an unsupported percentage");
    SuiteOptions options;
    // No unsupported spacecraft remain in the catalog. A short pass on
    // a supported relay still needs one unavailable row per pass budget.
    options.relay_id="iss-vhf";
    options.pass_seconds=.01;
    std::stop_source stop;
    const auto unavailable=run_suite(options,stop.get_token(),
        [&](const auto&,auto,auto){stop.request_stop();});
    check(unavailable.trials.size()==1&&unavailable.cases.size()==5,
          "short pass lost budget rows or fabricated trials");
    check(std::ranges::all_of(unavailable.cases,[&](const auto& row) {
        return row.outcome==TrialOutcome::unavailable&&row.trial_id==unavailable.trials.front().id&&
               row.pass.complete_exchanges==0&&!row.detail.empty();
    }),"short pass claimed a complete exchange");
    check(summarize_suite(unavailable).find("1 actual native downlink trials")!=std::string::npos,
          "suite summary counted unavailable rows as receive trials");
    options.losses_db.pop_back();
    rejected([&]{run_suite(options);},"suite accepted fewer than ten loss levels");
    options=SuiteOptions{};options.relay_id="unknown";
    rejected([&]{run_suite(options);},"suite accepted a foreign catalog target");
}
void accumulated_erasure_projections() {
    // Every supported prefix, including the shortest 100x transmission
    // and the partial second 50x sweep. Test unequal local horizons too.
    unsigned slow_masks=0;
    for(unsigned d:{50u,100u})for(unsigned n=d==50?40:60;n<=80;++n) {
        for(unsigned rise=0;rise<=n/10;++rise)for(unsigned set=0;set<=n/10;++set) {
            std::vector<std::uint8_t> intervals(n,1);
            std::fill_n(intervals.begin(),rise,0);
            std::fill_n(intervals.rbegin(),set,0);
            const auto delivered=project_record_erasures(d,intervals,true);
            check(delivered.feasible&&delivered.exchanges_considered==n&&
                  delivered.available_exchanges==n-rise-set,"blocked page edges lost projected coverage");
        }
    }
    // Erasure geometry only. For every supported prefix, find the first
    // burst length that fails at ANY position, including both endpoints.
    // Feasibility is monotonic under additional erasures.
    for(unsigned d:{50u,100u})for(unsigned n=d==50?40:60;n<=80;++n) {
        std::vector<std::uint8_t> visible(n);
        const auto guaranteed=[&](unsigned outage,bool RecordErasureProjection::*fits) {
            for(unsigned start=0;start+outage<=n;++start) {
                std::ranges::fill(visible,1);
                std::fill_n(visible.begin()+start,outage,0);
                const auto result=project_record_erasures(d,visible,true);
                if(!(result.*fits))return false;
            }
            return true;
        };
        const auto limit=[&](bool RecordErasureProjection::*fits) {
            unsigned lo=0,hi=n;
            while(lo+1<hi) {
                const auto burst=(lo+hi)/2;
                if(guaranteed(burst,fits))lo=burst;
                else hi=burst;
            }
            return lo;
        };
        const auto lo=limit(&RecordErasureProjection::feasible);
        const auto small=limit(&RecordErasureProjection::compact_page_feasible);
        const auto tiny=limit(&RecordErasureProjection::tiny_page_feasible);
        const auto micro=limit(&RecordErasureProjection::micro_page_feasible);
        const auto nano=limit(&RecordErasureProjection::nano_page_feasible);
        check(nano>=micro&&micro>=tiny&&tiny>=small&&small>=lo,"compact page lost single-burst protection");
        if(n==40||n==60||n==68||n==76||n==80)
            std::cout<<d<<"x, "<<n<<" exchanges: guaranteed single burst "<<lo<<" / 50-bit "<<small
                     <<" / 34-bit "<<tiny<<" / 26-bit "<<micro<<" / 10-bit "<<nano<<'\n';
        check(lo>=n-(d==50?21:39),"partial sweep lost single-burst protection");
        if(d==50) {
            if(n==80)check(small>=64,"50x second sweep lost burst protection");
            // Every phase of a periodic fade during the visible 80% of a
            // pass. Twelve rows leave room for two unknown errors per lane.
            for(unsigned lost:{1u,2u})for(unsigned period=4*lost;period<=12;++period)
                for(unsigned phase=0;phase<period;++phase) {
                    for(unsigned i=0;i<n;++i)
                        visible[i]=i>=n/10&&i<n-n/10&&(i+phase)%period>=lost;
                    const auto result=project_record_erasures(d,visible,true);
                    check(result.feasible&&result.observed_initialization_symbols>=12,
                          "paired page lost its periodic fade reserve");
                }
        }
        if(d==100&&n==60) {
            check(lo>=22&&small>=27,"regressed at the shortest 100x prefix");
            for(unsigned phase=0;phase<6;++phase) {
                for(unsigned i=0;i<n;++i)
                    visible[i]=i>=n/10&&i<n-n/10&&(i+phase)%6!=0;
                const auto result=project_record_erasures(d,visible,true);
                check(result.feasible&&result.observed_initialization_symbols==10,
                      "a one-in-six fade left no repair margin for the initialization");
            }
        }
        if(d==100) {
            // All 2,562 masks in the ordering study, not only the
            // one-in-six and two-in-nine design cases. In particular,
            // 60 exchanges with phase 2 of 4 used to leave only 7 rows.
            for(unsigned lost:{1u,2u})for(unsigned period=4*lost;period<=12;++period)
                for(unsigned phase=0;phase<period;++phase) {
                    for(unsigned i=0;i<n;++i)
                        visible[i]=i>=n/10&&i<n-n/10&&(i+phase)%period>=lost;
                    const auto result=project_record_erasures(d,visible,true);
                    check(result.compact_page_feasible&&result.tiny_page_feasible&&
                          result.micro_page_feasible&&result.nano_page_feasible,
                          "100x edge and periodic loss left a hole in a 10–50 bit page");
                    ++slow_masks;
                }
        }
        if(d==100)for(unsigned phase=0;phase<9;++phase) {
            for(unsigned i=0;i<n;++i)
                visible[i]=i>=n/10&&i<n-n/10&&(i+phase)%9>=2;
            check(project_record_erasures(d,visible,true).feasible,
                  "periodic loss aligned with indispensable data at both blocked horizons");
        }
    }
    check(slow_masks==2562,"incomplete 100x periodic outage coverage");
    std::vector<std::uint8_t> rise_loss(48,1);
    std::fill_n(rise_loss.begin(),8,0);
    check(project_record_erasures(50,rise_loss,true).observed_record_bytes==page_record_bytes,
          "partial second sweep did not add distinct repair symbols");
    check(pass_edge_blocked(400,39,10)&&!pass_edge_blocked(400,40,10)&&
          !pass_edge_blocked(400,359,10)&&pass_edge_blocked(400,360,10),
          "obstruction did not follow the two pass edges");
    std::vector<std::uint8_t> exchanges(50,1);
    for(std::size_t i=0;i<exchanges.size();++i) {
        const auto ordinal=transmission_stripe(5,i).ordinal;
        if((i<25&&ordinal<7)||(i>=25&&ordinal>=7&&ordinal<14))exchanges[i]=0;
    }
    const auto first=project_record_erasures(5,std::span(exchanges).first(25));
    check(!first.feasible&&first.erased_inner_symbols>record_parity_symbols,"single incomplete sweep invented RS capacity");
    const auto both=project_record_erasures(5,exchanges);
    check(both.feasible&&both.complete_repeats==2&&both.observed_record_bytes==600&&
          both.missing_initialization_coordinates==0&&both.erased_inner_symbols==0,
          "complementary interrupted repeats did not retain their record bytes");
    const auto partial=project_record_erasures(5,std::span(exchanges).first(49));
    check(!partial.feasible&&partial.complete_repeats==1&&partial.exchanges_considered==25&&
          partial.ignored_partial_exchanges==24&&partial.observed_record_bytes==first.observed_record_bytes,
          "incomplete final repeat received planning credit");

    std::vector<std::uint8_t> slow(600,1);std::array<std::size_t,600> position{};
    for(std::size_t i=0;i<slow.size();++i)position[transmission_stripe(100,i).ordinal]=i;
    for(unsigned copy=0;copy<4;++copy)slow[position[16*copy]]=0;
    const auto missing_opening=project_record_erasures(100,slow);
    check(!missing_opening.feasible&&missing_opening.observed_record_bytes==596&&
          missing_opening.missing_initialization_coordinates==1&&missing_opening.erased_inner_symbols==0,
          "projection replaced a missing initialization coordinate with inner parity");
    std::fill(slow.begin(),slow.end(),1);
    for(unsigned symbol=0;symbol<=record_parity_symbols;++symbol)for(unsigned byte=0;byte<2;++byte)
        slow[position[64+2*symbol+byte]]=0;
    check(!project_record_erasures(100,slow).feasible&&
          project_record_erasures(100,slow).erased_inner_symbols==record_parity_symbols+1,
          "projection exceeded the 64-symbol RS erasure budget");
    slow[position[64+2*record_parity_symbols]]=slow[position[65+2*record_parity_symbols]]=1;
    const auto boundary=project_record_erasures(100,slow);
    check(boundary.feasible&&boundary.erased_inner_symbols==record_parity_symbols,"projection rejected exact RS erasure boundary");
    std::vector<std::uint8_t> empty(25,0);
    const auto absent=project_record_erasures(5,empty);
    check(!absent.feasible&&absent.observed_record_bytes==0&&
          absent.missing_initialization_coordinates==16&&absent.erased_inner_symbols==268,
          "empty pass acquired record evidence");
    empty[0]=2;
    rejected([&]{project_record_erasures(5,empty);},"projection accepted nonbinary exchange availability");
    std::vector<std::uint8_t> excessive(maximum_projected_exchanges+1,1);
    rejected([&]{project_record_erasures(5,excessive);},"projection accepted unbounded exchange work");

    // Check every phase of a contiguous 20% blackout, including a
    // wrapped loss, in the weakest legal single-pass schedule.
    std::vector<std::uint8_t> short_pass(minimum_slow_page_exchanges,1);
    for(std::size_t start=0;start<short_pass.size();++start) {
        std::ranges::fill(short_pass,1);
        for(unsigned j=0;j<12;++j)short_pass[(start+j)%short_pass.size()]=0;
        const auto fit=project_record_erasures(100,short_pass,true);
        check(fit.feasible&&fit.available_exchanges==48,"100x lost an entire burst phase");
    }
    std::vector<std::uint8_t> compact(stripes_per_record(100,true),1);
    const auto intact_page=project_record_erasures(100,compact,true);
    check(intact_page.feasible&&intact_page.record_bytes==page_record_bytes&&
          intact_page.observed_record_bytes==page_record_bytes&&intact_page.erased_inner_symbols==0,
          "compact page projection did not use its actual 160-byte profile");
    std::vector<std::uint8_t> page_exchanges(stripes_per_record(100,true),1);
    std::array<std::size_t,page_body_symbols> page_symbol_position{};
    auto scarce_init=page_exchanges;
    for(std::size_t i=0;i<page_exchanges.size();++i) {
        const auto shape=transmission_stripe(100,i,true);
        const auto first=record_byte_offset(100,shape.ordinal,0,true);
        if(first>=page_initialization_bytes)page_symbol_position[(first-page_initialization_bytes)/2]=i;
        else if(first>=14)scarce_init[i]=0; // Seven surviving initialization rows, all inner symbols.
    }
    const auto missing_init=project_record_erasures(100,scarce_init,true);
    check(missing_init.observed_initialization_symbols==7&&missing_init.erased_inner_symbols==0&&
          !missing_init.feasible&&!missing_init.compact_page_feasible&&!missing_init.tiny_page_feasible&&
          !missing_init.micro_page_feasible&&!missing_init.nano_page_feasible,
          "short page spent body parity on missing initialization");
    for(unsigned symbol=0;symbol<=page_parity_symbols;++symbol)
        page_exchanges[page_symbol_position[symbol]]=0;
    const auto page_over=project_record_erasures(100,page_exchanges,true);
    check(!page_over.feasible&&page_over.compact_page_feasible&&page_over.erased_inner_symbols==page_parity_symbols+1&&
          page_over.record_bytes==page_record_bytes,
          "compact page projection exceeded its 32-symbol RS erasure bound");
    page_exchanges[page_symbol_position[page_parity_symbols]]=1;
    const auto page_boundary=project_record_erasures(100,page_exchanges,true);
    check(page_boundary.feasible&&page_boundary.erased_inner_symbols==page_parity_symbols,
          "compact page projection rejected its exact RS erasure boundary");
    for(unsigned i=page_parity_symbols;i<=nano_page_parity_symbols;++i) {
        page_exchanges[page_symbol_position[i]]=0;
        const auto projected=project_record_erasures(100,page_exchanges,true);
        check(!projected.feasible&&projected.compact_page_feasible==(i<short_page_parity_symbols)&&
              projected.tiny_page_feasible==(i<tiny_page_parity_symbols)&&
              projected.micro_page_feasible==(i<micro_page_parity_symbols)&&
              projected.nano_page_feasible==(i<nano_page_parity_symbols),
              "10/26/34/50-bit interruption projection disagrees with actual parity");
    }
}
void interrupted_repeat_pass_case() {
    SuiteOptions options;options.relay_id="iss-vhf";options.spreads={Spread::none};
    options.synthetic_relay_scenarios=false;options.channel.add_noise=false;
    const double exchange=exchange_seconds(1,options.channel.reply_delay_seconds);
    options.pass_seconds=8*exchange/.75;
    options.channel.scenario_time_seconds=9.;
    options.channel.outage_period_seconds=4*exchange;options.channel.outage_fraction=.17;
    std::stop_source stop;
    const auto report=run_suite(options,stop.get_token(),[&](const auto&,auto,auto){stop.request_stop();});
    check(report.trials.size()==1&&report.cases.size()==5,"interrupted projection fabricated receive trials");
    const auto& row=report.cases.back();
    check(row.pass.complete_trains==2&&row.pass.feasible_trains==0&&
          row.pass.accumulated_record&&row.pass.accumulated_record->feasible&&
          row.pass.accumulated_record->observed_record_bytes==600,
          "pass planner required an uninterrupted train instead of accumulated repeat coverage");
    check(row.outcome==TrialOutcome::received&&row.trial_id==report.trials.front().id,
          "feasible erasure projection lost the separate shared-stripe observation");
    check(format_case(row).find("combined erasure-only record feasible")!=std::string::npos&&
          row.detail.find("not full-record decoding")!=std::string::npos,
          "pass projection overstated physical full-record reception");
}
void compact_page_native_trial() {
    SuiteOptions options;
    options.relay_id="iss-vhf";options.spreads={Spread::none};options.page=true;
    options.channel.add_noise=false;options.pass_seconds=600;options.synthetic_relay_scenarios=false;
    std::stop_source stop;
    const auto report=run_suite(options,stop.get_token(),
        [&](const DownlinkTrial&,std::size_t, std::size_t){stop.request_stop();});
    check(report.trials.size()==1&&report.trials.front().outcome==TrialOutcome::received&&
          report.trials.front().decoded_bytes==stripe_bytes(1,true),
          "compact-page native stripe trial did not use page geometry");
    check(report.cases.size()==5&&report.cases.front().record_bytes==page_record_bytes&&
          report.cases.front().pass.stripes_per_train==2&&
          report.cases.front().pass.accumulated_record&&
          report.cases.front().pass.accumulated_record->record_bytes==page_record_bytes,
          "compact-page pass projection lost actual geometry");
    check(std::ranges::all_of(report.cases,[](const auto& row) {
        return row.outcome==TrialOutcome::received&&row.trial_id&&row.detail.find("no complete-page receiver trial")!=std::string::npos;
    }),"compact-page projection was presented as complete message reception");
    const auto formatted=format_case(report.cases.back());
    check(formatted.find("160 bytes")!=std::string::npos&&formatted.find("26-bit page feasible")!=std::string::npos&&
          formatted.find("10-bit page feasible")!=std::string::npos,
          "compact-page formatting omitted its actual size or shortest page projection");
}
void round_realizations_and_cancellation() {
    SuiteOptions options;
    options.relay_id="iss-vhf";options.spreads={Spread::none};
    options.synthetic_relay_scenarios=false;
    options.losses_db={90,91,92,93,94,95,96,97,98,99};
    options.channel.add_noise=false;
    const auto capture_prefix=[&](std::uint64_t round) {
        options.round=round;
        std::stop_source stop;
        std::vector<std::uint64_t> seeds;
        const auto report=run_suite(options,stop.get_token(),[&](const auto& measured,auto done,auto planned) {
            check(measured.divider==1&&measured.id==done&&done<=planned,
                  "suite round progress lost its measured trial identity");
            seeds.push_back(measured.channel.configuration.seed);
            if(done==2)stop.request_stop();
        });
        check(report.cancelled&&report.trials.size()==2&&report.measured_trials()==2&&
              report.cases.size()==10&&seeds.size()==2,
              "suite round ignored cooperative cancellation or retained unmeasured rows");
        return seeds;
    };
    const auto round_zero=capture_prefix(0);
    const auto repeated_zero=capture_prefix(0);
    const auto round_seven=capture_prefix(7);
    check(round_zero==repeated_zero,
          "round zero did not preserve its reproducible channel realization");
    check(round_zero[0]==round_zero[1]&&round_seven[0]==round_seven[1],
          "loss points in one suite round did not share their paired realization");
    check(round_zero[0]!=round_seven[0],
          "a nonzero suite round did not select a distinct channel realization");
}
void actual_native_trial_and_interrupt() {
    SuiteOptions options;
    options.relay_id="iss-vhf";options.spreads={Spread::none};
    std::stop_source stop;
    std::size_t calls=0;
    const auto report=run_suite(options,stop.get_token(),
        [&](const DownlinkTrial& trial,std::size_t completed,std::size_t planned) {
            ++calls;
            check(completed==1&&planned==rate_dividers.size()*10&&trial.id==1,
                  "suite progress did not describe actual trial coverage");
            stop.request_stop();
        });
    check(calls==1&&report.cancelled&&report.trials.size()==1&&report.cases.size()==5,
          "suite cancellation continued executing or fabricated unmeasured cases");
    const auto& measured=report.trials.front();
    check(measured.outcome==TrialOutcome::received&&measured.decoded_bytes==stripe_bytes(1),
          "regenerated-frame native receiver did not recover the strong-link stripe");
    check(measured.conditional_digital_uplink&&measured.uplink_samples>0&&
          measured.downlink_samples>0&&measured.channel.output_samples>0&&
          measured.wall_seconds>0&&measured.peak_owned_bytes>0,
          "native trial omitted actual waveform or computational telemetry");
    for(const auto& row:report.cases)
        check(row.trial_id==measured.id&&row.outcome==TrialOutcome::received,
              "pass-use row did not retain its shared measured waveform provenance");
    check(report.cases.front().pass.complete_trains==1&&
          report.cases.front().pass.stripes_per_train==4&&
          report.cases.front().pass.complete_exchanges==4&&
          report.cases.back().pass.complete_exchanges>1,
          "shared waveform erased the pass-use budget distinction");
    check(format_case(report.cases.back()).find("Pass use 75%")!=std::string::npos&&
          format_case(report.cases.back()).find("shared measured trial #1")!=std::string::npos,
          "pass-use formatting lost the budget or measured-trial provenance");
    check(format_trial(measured).find("conditional digital uplink")!=std::string::npos&&
          summarize_suite(report).find("single-stripe")!=std::string::npos,
          "results overstated uplink or complete-pass qualification");
    std::stop_source already_stopped;
    already_stopped.request_stop();
    const auto none=run_suite(options,already_stopped.get_token());
    check(none.cancelled&&none.trials.empty()&&none.cases.empty(),
          "pre-cancelled suite executed receiver work");
}
} // namespace
int main() {
    try {
        exact_and_delayed();
        link_budget_and_noise();
        rf_front_ends();
        gaussian_channel_and_limits();
        continuous_scenarios();
        sonate_physical_exchange();
        budgets_and_unavailable_grid();
        accumulated_erasure_projections();
        interrupted_repeat_pass_case();
        round_realizations_and_cancellation();
        actual_native_trial_and_interrupt();
        compact_page_native_trial();
        std::cout<<"Tunnel simulation checks passed\n";
    }catch(const std::exception& error) {
        std::cerr<<"Tunnel simulation: "<<error.what()<<'\n';return 1;
    }
    return 0;
}
