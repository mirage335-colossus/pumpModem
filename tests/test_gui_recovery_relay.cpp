#include "../src/gui/recovery/relay.hpp"
#include "../src/gui/recovery/outlook.hpp"
#include "datapump/modem.hpp"
#include "datapump/resampler.hpp"
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using namespace datapump::satellite;
using datapump::gui::recovery_ui::Relay;
using datapump::gui::recovery_ui::prediction_learning_changed;
using datapump::gui::recovery_ui::session_learning_changed;
using datapump::legacy::Ft4Evidence;
void check(bool value,const char* why) {
    if(!value)throw std::runtime_error(why);
}
unsigned target(int norad) {
    for(unsigned i=0;i<catalog().size();++i)if(catalog()[i].norad==norad)return i;
    throw std::runtime_error("Missing recovery relay");
}
auto key(unsigned i) {
    return std::pair<int,std::int64_t>{catalog()[i].norad,std::llround(catalog()[i].downlink_hz)};
}
std::vector<float> slot(const char* name) {
    const auto root=std::filesystem::path(__FILE__).parent_path().parent_path();
    std::ifstream input(root/"_ref/satellite/Astra-6.3/measurements"/name,std::ios::binary);
    const auto wav=datapump::modem::read_wav(input,1024*1024);
    check(wav.sample_rate==12000&&wav.samples.size()==90000,"missing raw FT4 slot");
    datapump::audio::Resampler convert(wav.sample_rate,8000);
    std::vector<float> pcm(60001);
    const auto count=convert.process(wav.samples,pcm,true);
    check(count.consumed==wav.samples.size()&&count.produced==60000&&convert.finished(),
          "incomplete resampling of FT4 slot");
    pcm.resize(count.produced);
    return pcm;
}
void recordings() {
    // The radio dials and slot UTCs come from the December 21 IC-7100
    // reception notes. Only PCM and geometry reach the initial search.
    const auto rs=target(44909),jo=target(43803);
    constexpr double t=1797828480.,dial=435609227.;
    Predictions seed;
    seed.elements=builtin_elements();
    seed.site=Site{30.503322,-97.801092,275};
    seed.receiver_tag=551;
    const auto pcm=slot("261221_044800.wav");
    Relay r(seed,t);
    std::vector<Ft4Evidence> hits;
    std::stop_source cancelled;
    cancelled.request_stop();
    r.observe(rs,pcm,t,dial,hits,cancelled.get_token());
    check(hits.empty()&&r.data().relay_observations.empty(),"cancelled capture escaped");
    r.observe(rs,pcm,t,dial,hits,{});
    check(hits.size()==1&&hits.front().message=="CQ WM6Y DM13"&&
          std::abs(hits.front().utc-t-.464)<.03&&hits.front().observations==1&&
          std::abs(hits.front().rf_hz-dial-1060.)<4.,"RS-44 hit missing or not at frame start");
    const auto& records=r.data().relay_observations.at(key(rs));
    check(session_learning_changed(r.data(),seed)&&!prediction_learning_changed(r.data(),seed),
          "a relay-only change must reach the session without enabling Save predictions");
    auto mixed=r.data();
    mixed.observations[catalog()[rs].norad].push_back({435605000.,t,435605001.,seed.receiver_tag});
    check(prediction_learning_changed(mixed,r.data())&&session_learning_changed(mixed,r.data()),
          "a direct beacon observation must enable Save predictions even with relay evidence");
    auto corrected=mixed;
    corrected.adjustments[catalog()[rs].norad]={5.,0.,t};
    check(prediction_learning_changed(mixed,corrected)&&session_learning_changed(mixed,corrected),
          "retiring a validated fit must remain saveable");
    check(records.size()==1&&records[0].caller&&records[0].uncertainty_hz_s<=.20&&
          std::abs(records[0].rf_drift_hz_s+14.8)<.15&&records[0].rf_hz&&
          std::abs(*records[0].rf_hz-dial-1023.)<4.&&std::abs(records[0].utc-t-2.984)<.03&&
          records[0].qth&&records[0].qth->longitude_deg==-117.,
          "missing RS-44 physical midpoint, slope, sender or reported grid");
    check(!r.correction(rs,t+15.)&&r.data().adjustments.empty()&&
          r.data().elements==seed.elements&&r.data().receiver_tag==seed.receiver_tag,
          "one burst changed the parent or asserted a correction");
    // A repeat of the same capture cannot generate another slope vote or
    // an extra decode beside the caller's original independent result.
    r.observe(rs,pcm,t,dial,hits,{});
    check(hits.size()==1&&r.data().relay_observations.at(key(rs)).size()==1,
          "duplicate detector pass counted again");
    Relay resumed(r.data(),t+60.);
    check(resumed.data().relay_observations==r.data().relay_observations,
          "resuming the same session lost current, site-bound samples");
    resumed.advance(t+4000.);
    check(resumed.data().relay_observations.empty()&&!resumed.correction(rs,t+4000.),
          "a single-caller pass entered later training");

    // JO-97 was independently decodable but the data-aided fit did not
    // qualify. A supplied fragment or joined message cannot promote it.
    constexpr double tj=1797823402.5;
    Relay j(seed,tj);
    hits={{tj+.5,145854450.,-10.7,24,1,{}},
          {tj+1.31,145854440.,-10.7,81,3,"CQ AI4LL EM97"}};
    j.observe(jo,slot("261221_032322.wav"),tj,145852297.,hits,{});
    check(j.data().relay_observations.empty()&&!j.correction(jo,tj+4000.),
          "an unqualified JO-97 decode supplied training measurements");
}

void held_out() {
    // Replay controlled numeric measurements on the dated JO-97 geometry.
    // This tests in-memory reuse independently of RF reception.
    const auto jo=target(43803);
    const auto& mode=catalog()[jo];
    Predictions seed;
    seed.elements=builtin_elements();
    seed.site=Site{30.5129,-97.8187,0};
    const auto& tle=seed.elements.at(mode.norad);
    const Orbit orbit(tle.line1,tle.line2);
    constexpr std::array peaks{1800031720.,1800074765.,1800115950.,1800159000.,1800205740.};
    unsigned caller=0;
    for(double peak:peaks)for(int k=-4;k<=4;++k) {
        const double t=peak+20.*k;
        const Adjustment known{5.,0.,t};
        const auto a=adjusted_position(orbit,t-2.,*seed.site,known);
        const auto b=adjusted_position(orbit,t+2.,*seed.site,known);
        check(a&&b,"missing JO-97 geometry");
        const double slope=-mode.downlink_hz*(b->range_rate_km_s-a->range_rate_km_s)/(4.*299792.458);
        seed.relay_observations[key(jo)].push_back({t,slope,.06,++caller,Detection::ft4});
    }
    const double now=peaks.back()+3000.;
    Relay r(seed,peaks.back()+120.);
    check(!r.correction(jo,peaks.back()+120.),"open holdout advanced its own fit");
    r.advance(now);
    const auto fit=r.correction(jo,now);
    check(fit&&fit->shift_seconds==5.&&r.data().adjustments.empty()&&
          !r.correction(target(44909),now),"RX phase missing, shared or persisted as a beacon fit");
    Relay resumed(r.data(),now);
    check(resumed.correction(jo,now)==fit,"session evidence failed to reproduce the later correction");
    resumed.advance(now+86400.);
    check(!resumed.correction(jo,now+86400.),"expired receive phase survived");
    seed.radius_miles=25;
    check(!Relay(seed,now).correction(jo,now),"large site uncertainty was silently dropped");
    seed.radius_miles=5;
    seed.site.reset();
    check(!Relay(seed,now).correction(jo,now),"unbound records trained a receive correction");
}
}

int main() {
    try {recordings();held_out();}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
    std::cout<<"Recovery relay replay and later-pass checks passed\n";
}
