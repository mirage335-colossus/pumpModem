#include "../src/gui/matrix/satellite_transfer.hpp"
#include "datapump/crypto.hpp"
#include "datapump/matrix/fm.hpp"
#include "datapump/satellite/simulation.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
using namespace datapump;
using namespace datapump::gui::matrix_ui;

constexpr std::array<std::uint16_t,5> page{173,841,39,388,415};
constexpr auto scheduled_utc=matrix::UtcTime{std::chrono::seconds{1'800'000'000}};

void check(bool condition,const char* message) {
    if(!condition) throw std::runtime_error(message);
}

struct Replay {
    std::vector<std::uint16_t> decoded;
    unsigned completed=0;
    bool premature=false;
};

matrix::LinkPlan plan(double carrier) {
    auto result=shared_satellite_plan(carrier,55.,13.,{},satellite_page_depth);
    check(result.fits,"No supported five-word satellite waveform");
    check(result.profile.coded_mfsk&&result.profile.mfsk_interleave_depth()>=satellite_page_depth,
          "Satellite page lost its automatic 50-bit interleave capacity");
    return result;
}

Replay decode(const matrix::LinkPlan& link,const matrix::Simulation& sim) {
    const auto& profile=link.profile;
    auto search=link.search;
    search.compute=matrix::Compute::cpu;
    search.workers=2;
    search.quiet_slots=matrix::satellite_quiet_slots;
    search.keep_detector=false;

    Replay result;
    std::size_t tx_end=0;
    matrix::Observe scope;
    if(sim.relay_cycle || sim.fm_relay->loss_db>0.)
        scope=[&](const auto& row){tx_end=row.first_sample+row.sample_count;};
    const auto processing=matrix::simulate(profile,Crypto::amateur(),search,page,sim,
        [&](matrix::SessionUpdate update) {
            for(const auto& receipt:update.receipts) {
                if(receipt.decision==matrix::Decision::data) {
                    if(result.completed) result.premature=true;
                    result.decoded.push_back(receipt.payload.value());
                } else if(receipt.decision==matrix::Decision::complete) {
                    if(result.decoded.size()!=page.size()) result.premature=true;
                    ++result.completed;
                }
            }
        },{},scope);
    if(scope)check(tx_end==profile.word_offset(0,page.size()),"TX scope incorrectly includes relay hang");
    check(processing.simulation_work&&processing.simulation_work->render_status.find("CPU chronological FM")!=std::string::npos,
          "FM relay renderer was not identified");
    check(processing.input_gaps==0&&processing.gpu_assignments()==0,
          "FM replay lost capture or used an accelerator");
    return result;
}

matrix::Simulation flat_path() {
    matrix::Simulation sim;
    sim.channel=matrix::Channel::flat;
    sim.seed=0x534f313331ULL;
    sim.carrier_hz=0.;
    sim.drift_hz_per_second=0.;
    sim.clock_ppm=0.;
    sim.arrival_seconds=0.;
    sim.delay_ms=0.;
    sim.spread_hz=0.;
    return sim;
}

Replay replay(const matrix::LinkPlan& link,matrix::FmPath path,double uplink_cn0,
              double downlink_cn0,bool access=true,bool faded_opening=false,
              double error=100.,double scale=1.) {
    check(link.fits,"FM replay has no usable waveform");
    const auto& profile=link.profile;
    auto sim=flat_path();
    sim.scheduled_data_utc=scheduled_utc;
    sim.path_gains_from_data=true;
    sim.block_en0_db=downlink_cn0+
        10.*std::log10(double(profile.data_energy_samples())/profile.iq_rate_hz());
    sim.fm_relay=matrix::FmRelay{
        .path=path,
        .uplink_cn0_db_hz=uplink_cn0,
        .loss_db=0.,
        .uplink_error_hz=path==matrix::FmPath::audio?error:0.,
        .deviation_scale=scale,
        .access=access,
        .asymmetric=true
    };
    if(faded_opening) {
        // A brief, severe obstruction at the start of the scheduled pass.
        // Keep it to a small fraction of this 50-bit train so the regression
        // exercises cross-word recovery rather than testing an impossible
        // full-message blackout.
        const double seconds=std::max(.05,.10*link.word_seconds*page.size());
        sim.path_gains={{{0.,seconds},-24.}};
    }

    return decode(link,sim);
}

void expect_complete(std::string_view label,const matrix::LinkPlan& link,matrix::FmPath path,
                     double uplink_cn0,double downlink_cn0,bool faded=false) {
    const auto got=replay(link,path,uplink_cn0,downlink_cn0,true,faded);
    if(got.premature||got.completed!=1||!std::ranges::equal(got.decoded,page)) {
        std::cerr<<label<<": decoded";
        for(auto word:got.decoded) std::cerr<<' '<<word;
        std::cerr<<", complete="<<got.completed<<", premature="<<got.premature<<'\n';
        throw std::runtime_error("Satellite FM path did not decode the full page and close after quiet slots");
    }
}

void expect_silent(std::string_view label,const matrix::LinkPlan& link,matrix::FmPath path,
                   double uplink_cn0,bool access) {
    const auto got=replay(link,path,uplink_cn0,55.,access,false);
    if(!got.decoded.empty()||got.completed||got.premature) {
        std::cerr<<label<<": unexpected DATA/closure, decoded="<<got.decoded.size()
                 <<", complete="<<got.completed<<'\n';
        throw std::runtime_error("Ineligible FM relay produced a Matrix message");
    }
}

void pass_replay() {
    using namespace satellite;
    const auto elements=builtin_elements();
    for(const int id:{25544,27607,101101}) {
        const auto found=std::ranges::find(catalog(),id,&Mode::norad);
        check(found!=catalog().end(),"Missing FM mode");
        const auto& tle=elements.at(id);
        const Orbit orbit(tle.line1,tle.line2);
        const double now=1797724800.+18000.;
        const auto position=orbit.at(now,{});
        check(position.has_value(),"Missing subpoint");
        const Site site{position->latitude_deg,position->longitude_deg,0};
        const auto passes=predict_common_passes(orbit,site,site,now-420.,1500.);
        const auto pass=next_excellent_pass(passes,now-420.,25);
        check(pass.has_value(),"Missing overhead pass");
        SatelliteOpportunity op{static_cast<std::size_t>(found-catalog().begin()),*pass,0.,{}};
        op.prefer_current=true;
        SatelliteSettings settings;
        // The weaker SO-50 downlink needs RX gain to preserve the full
        // 13 dB reserve for a short page. Keep the uplink omnidirectional.
        if(id==27607)settings.peer_gain_db=6.;
        settings.automatic_power=true;
        settings.fill_pass=true;
        settings.orbit_scenario=OrbitScenario::exact;
        std::cout<<found->name<<std::flush;
        const auto t=plan_transfer(orbit,op,site,site,settings,now,page.size(),
            matrix::satellite_quiet_slots,{},SatelliteSchedule::simulated);
        check(t&&t->link.effective_watts==50.&&t->link.plan.profile.mfsk_interleave_depth()>=page.size(),
              "No five-word FM simulation plan at the station ceiling");
        auto sim=flat_path();
        apply_transfer(sim,*t);
        if(id==101101) {
            check(sim.relay_cycle.has_value(),"Missing SO-131 squelch renewal");
            // Exercise the adverse timing case, with the whole renewal at the opening.
            sim.relay_cycle->phase_seconds=58.;
        }
        std::cout<<" · "<<t->end_utc-t->start_utc<<" s · "<<t->link.cn0_db_hz<<" dB-Hz"<<std::endl;
        const auto got=decode(t->link.plan,sim);
        check(!got.premature&&got.completed==1&&std::ranges::equal(got.decoded,page),
              "Scheduled RF replay did not recover five words with physical completion");
        if(id==25544) {
            // A complete ten-second collision can erase almost two whole
            // word times. Price the remaining samples at the weakest
            // quoted geometry without any gain credit for the zenith.
            sim.path_gains={{{7.,10.},std::nullopt}};
            const auto blocked=decode(t->link.plan,sim);
            check(!blocked.premature&&blocked.completed==1&&std::ranges::equal(blocked.decoded,page),
                  "FM-D page failed through an interior ten-second relay interruption");
        }
    }
}

void fm_paths() {
    // V/u FM repeaters (e.g. ISS/SO-50) return conventional audio FM. Their
    // asymmetric audio excitation must survive the limiter/discriminator and
    // be decoded by the ordinary keyed-phase SSB Matrix receiver.
    const auto audio=plan(145'990'000.);
    const auto& profile=audio.profile;
    check(matrix::fm::source_workspace_bytes(profile,page.size(),matrix::FmPath::audio)>
        matrix::simulation_source_workspace_bytes(profile,page.size())+
        page.size()*profile.max_word_samples()*sizeof(matrix::Sample),
        "FM source quote omitted buffered samples or relay scratch");
    expect_complete("FM audio relay",audio,matrix::FmPath::audio,68.,52.);
    expect_complete("FM audio with opening fade",audio,matrix::FmPath::audio,68.,52.,true);

    const double threshold=audio.cn0_db_hz-audio.margin_db+13.;
    expect_complete("FM capture boundary",audio,matrix::FmPath::audio,
                    matrix::fm::capture_cn0_db_hz,threshold+matrix::fm::sideband_loss_db);

    // SO-131 is modeled as an experimental phase-preserving limiting path;
    // it remains a separate, explicitly selected relay assumption.
    const auto limiter=plan(145'925'000.);
    expect_complete("SO-131 limiter",limiter,matrix::FmPath::limiter,68.,52.);
    expect_complete("SO-131 limiter with opening fade",limiter,matrix::FmPath::limiter,68.,52.,true);

    // Cold squelch / missing access tone and failure to capture the uplink
    // must not leak DATA or fabricate physical message completion.
    expect_silent("FM access gate",audio,matrix::FmPath::audio,68.,false);
    expect_silent("FM uplink below capture",audio,matrix::FmPath::audio,52.9,true);
    for(const auto& got:{replay(audio,matrix::FmPath::audio,68.,55.,true,false,3501.),
                         replay(audio,matrix::FmPath::audio,68.,55.,true,false,100.,0.)})
        check(got.decoded.empty()&&!got.completed,"Absent or mistuned FM modulation decoded");
}
} // namespace

int main() {
    try {
        fm_paths();
        pass_replay();
        std::cout<<"Satellite FM replay and closure checks passed\n";
        return 0;
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
