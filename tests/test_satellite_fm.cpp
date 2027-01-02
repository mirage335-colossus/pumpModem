#include "../src/gui/matrix/satellite_transfer.hpp"
#include "datapump/crypto.hpp"
#include "datapump/matrix/fm.hpp"
#include "datapump/satellite/simulation.hpp"
#include "../src/matrix/fm_relay.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <iostream>
#include <numbers>
#include <random>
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
    unsigned completed=0,quiet=0;
    bool premature=false,wrong_address=false;
};

matrix::LinkPlan plan(int norad,bool compact=true,matrix::Interruption interruption={}) {
    const auto mode=std::ranges::find(satellite::catalog(),norad,&satellite::Mode::norad);
    check(mode!=satellite::catalog().end(),"Missing FM relay");
    auto result=shared_satellite_plan(matrix::SatelliteChannel::scheduled(mode->norad),
                                      mode->uplink_hz,55.,13.,interruption,satellite_page_depth,compact);
    std::cout<<"Calendar "<<result.profile.position_count()<<" x "<<result.profile.tone_spacing_hz()
             <<" Hz, "<<result.profile.mfsk_looks<<" looks, "<<result.profile.copies<<" copies, "
             <<result.word_seconds*page.size()<<" s, search ±"<<result.search.carrier_radius_hz
             <<" Hz, work "<<result.estimated_receiver_work<<", "<<result.limit<<std::endl;
    check(result.profile.fm_compact==compact,"FM-D planning lost the requested geometry");
    check(result.fits,"No supported five-word satellite waveform");
    check(result.profile.coded_mfsk&&result.profile.mfsk_interleave_depth()>=satellite_page_depth,
          "Satellite page lost its automatic 50-bit interleave capacity");
    return result;
}

Replay decode(const matrix::LinkPlan& link,const matrix::Simulation& sim,
              std::span<const std::uint16_t> words=page) {
    const auto& profile=link.profile;
    auto search=link.search;
    search.compute=matrix::Compute::cpu;
    search.workers=2;
    search.quiet_slots=matrix::satellite_quiet_slots;
    search.keep_detector=false;
    const auto start=sim.scheduled_data_utc?
        std::optional{matrix::utc_data_start_at_or_after(*sim.scheduled_data_utc,profile)}:std::nullopt;

    Replay result;
    std::size_t tx_end=0;
    matrix::Observe scope;
    if(sim.relay_cycle || sim.fm_relay->loss_db>0.)
        scope=[&](const auto& row){tx_end=row.first_sample+row.sample_count;};
    const auto processing=matrix::simulate(profile,Crypto::amateur(),search,words,sim,
        [&](matrix::SessionUpdate update) {
            for(const auto& receipt:update.receipts) {
                if(receipt.decision==matrix::Decision::data) {
                    if(result.completed) result.premature=true;
                    if(start&&receipt.ordinal!=matrix::utc_transmit_word_address(
                           profile,*start,result.decoded.size()))result.wrong_address=true;
                    result.decoded.push_back(receipt.payload.value());
                } else if(receipt.decision==matrix::Decision::quiet||receipt.decision==matrix::Decision::complete) {
                    ++result.quiet;
                    if(receipt.decision==matrix::Decision::complete) {
                        if(result.decoded.size()!=words.size()) result.premature=true;
                        ++result.completed;
                    }
                }
            }
        },{},scope);
    if(scope)check(tx_end==profile.word_offset(0,words.size()),"TX scope incorrectly includes relay hang");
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
              double error=100.,double scale=1.,double voice_low_hz=300.,
              double voice_high_hz=2750.,bool asymmetric=true,
              std::uint64_t seed=0x534f313331ULL,std::span<const std::uint16_t,5> words=page,
              double ssb_half_width_hz=matrix::fm::ssb_half_width_hz,double downlink_offset_hz=0.,
              double drift_hz_s=0.) {
    check(link.fits,"FM replay has no usable waveform");
    const auto& profile=link.profile;
    auto sim=flat_path();
    sim.seed=seed;
    sim.carrier_hz=downlink_offset_hz;
    sim.drift_hz_per_second=drift_hz_s;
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
        .asymmetric=asymmetric,
        .voice_low_hz=voice_low_hz,
        .voice_high_hz=voice_high_hz,
        .ssb_half_width_hz=ssb_half_width_hz
    };
    if(faded_opening) {
        // A brief, severe obstruction at the start of the scheduled pass.
        // Keep it to a small fraction of this 50-bit train so the regression
        // exercises cross-word recovery rather than testing an impossible
        // full-message blackout.
        const double seconds=std::max(.05,.10*link.word_seconds*page.size());
        sim.path_gains={{{0.,seconds},-24.}};
    }

    return decode(link,sim,words);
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

void expect_holdout(std::string_view label,const matrix::LinkPlan& link,double scale,
                    double voice_low_hz,double voice_high_hz,bool faded_opening) {
    // These deliberately move both sides of the FM relay away from its nominal
    // calibration. They still use the ordinary keyed-phase Matrix receiver.
    const auto got=replay(link,matrix::FmPath::audio,68.,55.,true,faded_opening,
                          100.,scale,voice_low_hz,voice_high_hz);
    if(got.premature||got.completed!=1||!std::ranges::equal(got.decoded,page)) {
        std::cerr<<label<<": decoded";
        for(auto word:got.decoded) std::cerr<<' '<<word;
        std::cerr<<", complete="<<got.completed<<", premature="<<got.premature<<'\n';
        throw std::runtime_error("Off-design FM relay failed the exact five-word page holdout");
    }
}

bool parse_integer(std::string_view text,int& value) {
    const auto [end,error]=std::from_chars(text.data(),text.data()+text.size(),value);
    return error==std::errc{}&&end==text.data()+text.size();
}

// Hold payload, cadence, airtime, blind widths and the local-window count
// constant. The denser grid has a longer FFT look and finer frequency bins.
matrix::LinkPlan compact_grid(matrix::LinkPlan plan,bool half_khz) {
    constexpr double carrier=145'990'000.;
    auto& p=plan.profile;
    p.waveform=half_khz?matrix::Waveform::mid_15_31:matrix::Waveform::mid_15_62;
    p.fm_compact=true;
    p.mfsk_looks=half_khz?1:2;
    p.copies=5;
    p.mfsk_blind_limit=5;
    p.validate();
    matrix::LinkInputs in;
    in.carrier_hz=carrier;
    in.shift_hz=carrier-satellite_audio_hz(carrier);
    in.nominal_rf_shift_hz=in.shift_hz;
    in.shift_oscillator="ic-7100";
    in.spread="hf-best";
    in.allow_dense_mfsk=in.fm_compact=true;
    in.interruption={1.,0.,0.,5.};
    apply_satellite_rf_reference(in);
    plan.word_seconds=p.mean_word_seconds();
    plan.search=matrix::plan_search_for_profile(in,p);
    plan.search.mfsk_offset_windows=true;
    check(p.position_count()==16&&p.mfsk_interleave_depth()==5&&
          plan.search.carrier_radius_hz>=290.&&plan.search.mfsk_windows()==6&&
          (!half_khz||plan.search.spread_bins==19),"Missing compact FM-D coverage");
    return plan;
}

void sensitivity_comparison(int first_cn0,int last_cn0,int trials,int half_width,
                            bool matched_only,bool half_only) {
    check(half_width>=1100&&half_width<=1650,"SSB half width must be 1100..1650 Hz");
    check(first_cn0>=20&&last_cn0<=80&&last_cn0>=first_cn0&&
          last_cn0-first_cn0<=24&&trials>=1&&trials<=10,
          "Sensitivity request must be 20..80 dB-Hz, span at most 24 dB, and use 1..10 trials");
    // The 5 s public word floor gives a 25.6 s page with exactly the
    // same visit timing for both alphabets. Use each native RX search.
    const matrix::Interruption interruption{1.,0.,0.,5.};
    const auto link=compact_grid(plan(25544,true,interruption),false);
    const auto narrow=compact_grid(link,true);
    const auto full=plan(25544,false,interruption);
    check(narrow.profile.tone_samples()==link.profile.tone_samples()&&
          full.profile.tone_samples()==link.profile.tone_samples()&&
          full.profile.copies==link.profile.copies&&full.word_seconds==link.word_seconds,
          "Expected a common airtime and cadence for the full and compact controls");
    // One additional control separates tone placement from the planner's
    // choice of local frequency windows and blind interleave widths.
    auto matched=link;
    matched.profile.fm_compact=false;
    matched.profile.validate();
    struct Totals {
        unsigned exact=0,receipts=0,closures=0,premature=0;
        double seconds=0.;
    };
    const auto run=[&](const matrix::LinkPlan& geometry,bool use_asymmetry,int cn0,int trial,Totals& totals) {
        const auto start=std::chrono::steady_clock::now();
        // The paired seed fixes the words and sampled relay uplink noise.
        // Matrix background noise at the receiving station is fresh per run.
        const auto seed=0x464d504147450000ULL+cn0*32U+trial;
        std::mt19937_64 bits(seed ^ 0x4d46534bULL);
        auto words=page;
        for (auto& value:words) value=static_cast<std::uint16_t>(bits()&1023);
        const auto got=replay(geometry,matrix::FmPath::audio,68.,cn0,true,false,
                              100.,1.,300.,2750.,use_asymmetry,seed,words,half_width);
        totals.seconds+=std::chrono::duration<double>(
            std::chrono::steady_clock::now()-start).count();
        totals.receipts+=static_cast<unsigned>(got.decoded.size());
        totals.closures+=got.completed;
        totals.premature+=got.premature?1U:0U;
        const bool exact=!got.premature&&got.completed==1&&std::ranges::equal(got.decoded,words);
        totals.exact+=exact;
    };

    std::cout<<"FM-D ±"<<half_width<<" Hz · matched pages and uplink noise · fresh downlink noise\n"
             <<(half_only?"C/N0 | 500 Hz asymmetric":matched_only?"C/N0 | full asymmetric with compact search":
                              "C/N0 | full asymmetric | compact sine | compact asymmetric")
             <<" (each exact/"<<trials<<" receipts closure premature elapsed_s)\n";
    for(int cn0=first_cn0;cn0<=last_cn0;++cn0) {
        std::array<Totals,3> results{};
        for(int trial=0;trial<trials;++trial) {
            if (matched_only||half_only) {
                run(half_only?narrow:matched,true,cn0,trial,results[0]);
                continue;
            }
            run(full,true,cn0,trial,results[0]);
            run(link,false,cn0,trial,results[1]);
            run(link,true,cn0,trial,results[2]);
        }
        std::cout<<cn0;
        for (const auto& result:std::span(results).first(matched_only||half_only?1:results.size()))
            std::cout<<" | "<<result.exact<<'/'<<trials<<' '<<result.receipts<<' '
                     <<result.closures<<' '<<result.premature<<' '<<result.seconds;
        std::cout<<std::endl;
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
        const auto passes=predict_passes(orbit,site,now-420.,1500.);
        const auto pass=next_excellent_pass(passes,now-420.,25);
        check(pass.has_value(),"Missing overhead pass");
        SatelliteOpportunity op{static_cast<std::size_t>(found-catalog().begin()),*pass,0.,{}};
        op.prefer_current=true;
        SatelliteSettings settings;
        // Cross-check SO-50 at both 0 and 6 dBi receive gain. Keep the
        // uplink omnidirectional and price the full 13 dB reserve.
        settings.margin_db=13.;
        settings.watts=0.;
        settings.automatic_power=true;
        settings.fill_pass=true;
        settings.orbit_scenario=OrbitScenario::exact;
        std::cout<<found->name<<std::flush;
        if(id==27607) {
            // At 13 dB Auto reaches twice the area with two openings per
            // word. Keep the one-opening reference on its original path.
            for(const double floor:{0.,12.288}) {
                auto budget=settings;
                budget.minimum_word_seconds=floor;
                const auto omni=plan_transfer(orbit,op,site,site,budget,now,page.size(),
                    matrix::satellite_quiet_slots,{},SatelliteSchedule::simulated);
                const double duration=floor?61.44:122.88;
                check(omni&&omni->coverage_fraction==(floor?.125:.25)&&omni->payload_words==page.size()&&
                      omni->link.plan.profile.fm_half_khz()&&omni->link.plan.profile.mfsk_sparse_utc&&
                      std::abs(omni->end_utc-omni->start_utc-duration)<1.e-5&&
                      omni->link.relay.fm_loss_db==matrix::fm::half_khz_loss_db&&
                      omni->link.plan.margin_db>=budget.margin_db&&omni->min_margin_db>=budget.margin_db&&
                      omni->receiver_margin_db&&*omni->receiver_margin_db>=budget.margin_db,
                      "SO-50 overhead 0 dBi RX lost the full page or its requested reserve");
                std::cout<<" · 0 dBi RX "<<omni->link.cn0_db_hz<<" dB-Hz · "<<duration<<" s"<<std::flush;
                auto weak=flat_path();
                apply_transfer(weak,*omni);
                const auto received=decode(omni->link.plan,weak);
                check(!received.premature&&!received.wrong_address&&received.completed==1&&
                      std::ranges::equal(received.decoded,page),
                      "Admitted SO-50 omnidirectional page did not decode");
            }
            std::cout<<" · testing +6 dBi";
            settings.peer_gain_db=6.;
        }
        const auto t=plan_transfer(orbit,op,site,site,settings,now,page.size(),
            matrix::satellite_quiet_slots,{},SatelliteSchedule::simulated);
        // The full page may span multiple interleaving groups. SO-50's
        // additional RX gain buys a wider footprint with shorter words.
        const auto depth=id==25544?5u:id==27607?1u:2u;
        const double duration=id==25544?25.6:id==27607?61.44:102.4;
        check(t&&t->broadcast&&t->coverage_fraction==(id==101101?.25:.5)&&
              t->link.effective_watts==50.&&t->payload_words==page.size()&&
              t->min_margin_db>=settings.margin_db&&t->receiver_margin_db&&
              *t->receiver_margin_db>=settings.margin_db&&
              t->link.plan.profile.mfsk_interleave_depth()==depth&&
              std::abs(t->end_utc-t->start_utc-duration)<1.e-5,
              "Lost the complete five-word broadcast, reserve or interleaving calendar");
        auto sim=flat_path();
        apply_transfer(sim,*t);
        check(sim.fm_relay&&t->link.plan.profile.fm_compact==found->matrix_fm_audio()&&
              (!found->matrix_fm_audio()||(t->link.plan.profile.fm_half_khz()&&
               sim.fm_relay->ssb_half_width_hz==1100.&&sim.fm_relay->loss_db==matrix::fm::half_khz_loss_db)),
              "Scheduled replay did not use the expected SSB geometry");
        if(id==101101) {
            check(sim.relay_cycle.has_value(),"Missing SO-131 squelch renewal");
            check(t->link.plan.profile.so131_narrow && sim.fm_relay->path==matrix::FmPath::limiter &&
                  sim.fm_relay->so131_compensation &&
                  sim.fm_relay->discriminator_highpass_hz==satellite::so131_fitted_highpass_hz &&
                  sim.fm_relay->deviation_scale==satellite::so131_fitted_gain,
                  "SO-131 replay omitted slow relaxation or its transmitter inverse");
            // Exercise the adverse timing case, with the whole renewal at the opening.
            sim.relay_cycle->phase_seconds=58.;
        } else check(!t->link.plan.profile.so131_narrow && !sim.fm_relay->so131_compensation &&
                     !sim.fm_relay->discriminator_highpass_hz && sim.fm_relay->deviation_scale==1.,
                     "SO-131 compensation leaked into a conventional FM relay");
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

void expect_edge(const matrix::LinkPlan& link, double offset) {
    const auto got=replay(link,matrix::FmPath::audio,68.,52.,true,false,
                          100.,1.,300.,2750.,true,0x534f313331ULL,page,
                          matrix::fm::ssb_half_width_hz,offset,
                          link.profile.fm_half_khz()?std::copysign(1.15,-offset):0.);
    check(!got.premature&&got.completed==1&&std::ranges::equal(got.decoded,page),
          "Compact FM-D page at the edge of the declared carrier search did not close correctly");
}

void dense_replay(const matrix::LinkPlan& link) {
    const auto dense=compact_grid(link,true);
    for(double hz:{-290.,62.5,-179.6875,290.})expect_edge(dense,hz);
}

// Acquisition near threshold is stochastic. Report complete pages without
// making a small-sample success rate a pass/fail condition for the suite.
void motion_comparison(bool obstructed) {
    const auto link=plan(25544,true,{1.,0.,0.,5.});
    std::cout<<(obstructed?"25 dB-Hz, reduced drive, narrower voice path and 24 dB opening fade":
                           "24 dB-Hz, nominal drive and voice path")<<'\n';
    for(const bool narrow:{true,false}) {
        const auto candidate=compact_grid(link,narrow);
        for(const double offset:{62.5,-62.5,179.6875,-179.6875,290.,-290.,14.8,-14.8}) {
            const auto got=replay(candidate,matrix::FmPath::audio,68.,obstructed?25.:24.,true,obstructed,
                100.,obstructed?.8:1.,obstructed?350.:300.,obstructed?2400.:2750.,
                true,0x534f313331ULL,page,matrix::fm::ssb_half_width_hz,
                offset,std::copysign(1.15,-offset));
            std::cout<<(narrow?500:1000)<<" Hz · offset "<<offset<<" Hz · "<<got.decoded.size()
                     <<" words · premature "<<got.premature<<" · exact "
                     <<(!got.premature&&got.completed==1&&std::ranges::equal(got.decoded,page))<<std::endl;
        }
    }
}

void sampled_limiter_path() {
    const auto link=plan(101101,false);
    auto sim=flat_path();
    auto relay=matrix::FmRelay{.path=matrix::FmPath::limiter};
    relay.sample_seconds=.1;
    relay.samples={{160.,1.},{160.,1.},{160.,1.},{53.,1.},{53.,1.},{53.,1.},
                   {160.,-1.},{160.,-1.},{160.,0.},{160.,0.},{52.,1.},{52.,1.}};
    sim.fm_relay=relay;
    std::vector<matrix::Sample> iq(9600,matrix::Sample{1.f,0.f});
    matrix::detail::render_fm_relay(iq,link.profile,Crypto::amateur(),0,std::nullopt,page,sim,{});
    const auto coherence=[&](std::size_t first,std::size_t last) {
        double sum=0.;
        for(auto i=first;i<last;++i)sum+=iq[i].real();
        return sum/double(last-first);
    };
    check(coherence(0,1600)>coherence(2400,4000)+.002,
          "Sampled limiter did not increase uplink noise during the low-C/N0 interval");
    check(iq[0].real()>.99f,"Sampled limiter lost its initial downlink amplitude");
    check(iq[4800].real()<-.99f,"Sampled limiter lost a signed downlink field reversal");
    check(iq[6400]==matrix::Sample{},"Sampled limiter did not preserve a zero downlink interval");
    check(iq[8000]==matrix::Sample{},"Sampled limiter did not gate an uplink below capture");

    auto ac=flat_path();
    ac.fm_relay=matrix::FmRelay{.path=matrix::FmPath::limiter,.discriminator_highpass_hz=300.};
    std::vector<matrix::Sample> tone(3800);
    for(std::size_t i=0;i<tone.size();++i)
        tone[i]=std::polar(1.f,static_cast<float>(2.*std::numbers::pi*20.*i/link.profile.iq_rate_hz()));
    matrix::detail::render_fm_relay(tone,link.profile,Crypto::amateur(),0,std::nullopt,page,ac,{});
    check(std::abs(std::arg(tone.back()))<.2,
          "Optional discriminator AC coupling did not suppress a steady low-frequency offset");
}

void so131_relaxation() {
    using namespace matrix;
    // Field tone duration and spacing, independent address and payload.
    // Score the entire sequence, including holds that run out of TX room.
    const Profile p{.copies=4,.waveform=Waveform::mid_15_62,.coded_mfsk=true,.mfsk_looks=10};
    const auto key=Crypto::amateur();
    const auto schedule=make_schedule(p,key,0);
    const auto iq=modulate(p,schedule,379);
    const auto hz=[&](const auto& v,std::size_t i) {
        return std::arg(v[i]*std::conj(v[i-1]))*p.iq_rate_hz()/(2*std::numbers::pi);
    };
    auto drive=iq;
    auto inverse=matrix::detail::so131_precompensation(p,false);
    for(auto& z:drive) z*=Sample(std::polar(1.,inverse.correction(z)));
    for(std::size_t i=1;i<iq.size();++i) {
        const auto f=hz(drive,i);
        check(f>=-1000.01&&f<=937.51&&std::abs(std::abs(drive[i])-std::abs(iq[i]))<1.e-6,
              "Direct precompensation exceeded the original tone limits or changed the envelope");
    }
    for(auto [gain,tau]:{std::pair{satellite::so131_gain,satellite::so131_tau_seconds},
                         std::pair{1.30,.45},std::pair{1.46,.59}}) {
        unsigned previous=0;
        double drift_before=0.;
        for(bool compensate:{false,true}) {
            auto sim=flat_path();
            sim.fm_relay=FmRelay{.path=FmPath::limiter,.uplink_cn0_db_hz=160.,.deviation_scale=gain,
                .discriminator_highpass_hz=1./(2*std::numbers::pi*tau),.so131_compensation=compensate};
            auto got=iq;
            matrix::detail::render_fm_relay(got,p,key,0,std::nullopt,{},sim,{});
            unsigned in=0;
            double drift=0.;
            const auto hold=p.tone_samples();
            for(std::size_t i=0;i<iq.size();i+=hold) {
                const auto mid=i+hold/2;
                drift+=std::abs(hz(got,i+hold/5)-hz(got,i+4*hold/5));
                in+=std::abs(hz(got,mid)-hz(iq,mid))<p.tone_spacing_hz()/2.;
            }
            std::cout<<"SO-131 synthetic gain="<<gain<<" tau="<<tau<<" precomp="<<compensate
                     <<" on_grid="<<in<<"/"<<p.tone_count()<<" mean_drift_hz="<<drift/p.tone_count()<<'\n';
            if(!compensate){previous=in;drift_before=drift;}
            else {
                check(in>2*previous&&drift<drift_before/3,
                      "SO-131 inverse failed to improve a slow discriminator response");
                if(gain==satellite::so131_gain)
                    check(5*in>4*p.tone_count(),"Matched SO-131 inverse lost too many holds");
            }
        }
    }

    // Real playback uses 48 kHz instead of 8 kHz analytic IQ. Verify
    // phase continuity across arbitrary callback and tuning boundaries.
    const AudioWaveform waveform(p,schedule,379,.7f);
    auto render=[&](std::size_t chunk,double hz,double phase=0.) {
        auto state=matrix::detail::so131_precompensation(p,true);
        std::vector<float> pcm(waveform.size_samples());
        std::array<double,1024> tuning{};
        for(std::size_t i=0;i<pcm.size();) {
            const auto n=std::min(chunk,pcm.size()-i);
            for(std::size_t j=0;j<n;++j)tuning[j]=phase+2.*std::numbers::pi*hz*(i+j)/audio_rate;
            const auto written=matrix::detail::render_so131(state,waveform,
                std::span(pcm).subspan(i,n),i,std::span(tuning).first(n));
            check(written==n,"SO-131 PCM render dropped samples");
            i+=n;
        }
        return pcm;
    };
    const auto pcm=render(1024,41.), split=render(227,41.);
    const auto real=render(227,0.), imaginary=render(227,0.,-std::numbers::pi/2.);
    double energy=0.;
    for(std::size_t i=0;i<pcm.size();++i) {
        const double angle=2.*std::numbers::pi*41.*i/audio_rate;
        const double expected=real[i]*std::cos(angle)-imaginary[i]*std::sin(angle);
        // AudioWaveform re-seeds its phase oscillator at callback starts.
        check(std::abs(pcm[i]-split[i])<2.e-7&&std::abs(pcm[i])<.70001f,
              "SO-131 PCM or level depended on callback boundaries");
        check(std::abs(expected-pcm[i])<3.e-7,"SO-131 inverse also corrected ground Doppler");
        energy+=pcm[i]*pcm[i];
    }
    check(std::abs(energy/pcm.size()-.7*.7/2.)<.001,"SO-131 compensation lost drive");
}

// Use a different payload on each side of the passband. Request a
// sequence with its mean on the opposite side from the RF error so the
// section bias adds to the receiver offset. The receiver gets neither.
void so131_edge_replay(const matrix::LinkPlan& link,std::size_t count,std::initializer_list<double> offsets) {
    using namespace matrix;
    const auto& p=link.profile;
    const auto start=utc_data_start_at_or_after(scheduled_utc,p);
    const auto first=utc_transmit_word_address(p,start,0);
    const auto key=Crypto::amateur();
    for(const double hz:offsets) {
        std::vector<std::uint16_t> words(count);
        double mean=0.;
        for(unsigned i=0;i<words.size();++i) {
            const auto s=matrix::detail::transmission_word_schedule(p,key,first,i,utc_opening_address(start,p));
            double best=0.;
            for(unsigned word=0;word<1024;++word) {
                double sum=0.;
                for(const auto& tone:s.tones)sum+=p.position_hz(tone.position[word^s.word_mask]);
                if(sum*hz<best*hz) {best=sum;words[i]=word;}
            }
            mean+=best/s.tones.size();
        }
        mean/=words.size();
        check(mean*hz<0. && std::abs(mean)>15.,"SO-131 edge case lost its signed frequency stress");
        auto sim=flat_path();
        sim.scheduled_data_utc=start;
        sim.carrier_hz=hz;
        sim.drift_hz_per_second=std::copysign(1.15,-hz);
        sim.block_en0_db=40.+10.*std::log10(double(p.data_energy_samples())/p.iq_rate_hz());
        sim.fm_relay=FmRelay{.path=FmPath::limiter,.uplink_cn0_db_hz=68.,
            .deviation_scale=1.20631,.ssb_half_width_hz=1600.,
            .discriminator_highpass_hz=1./(2.*std::numbers::pi*.545),.so131_compensation=true};
        const auto got=decode(link,sim,words);
        std::cout<<"SO-131 spacing "<<p.tone_spacing_hz()<<" Hz, offset "<<hz<<" Hz, target mean "
                 <<mean<<" Hz, decoded "<<got.decoded.size()<<" words, quiet "<<got.quiet
                 <<", completion "<<got.completed<<std::endl;
        check(!got.premature&&!got.wrong_address&&got.completed==1&&got.quiet==satellite_quiet_slots&&
              std::ranges::equal(got.decoded,words),
              "SO-131 edge replay with late gain and relaxation lost the complete page");
    }
}

void so131_edges() {
    const auto mode=std::ranges::find(satellite::catalog(),101101,&satellite::Mode::norad);
    check(mode!=satellite::catalog().end(),"Missing SO-131");
    const auto dense=pass_word_plan(matrix::SatelliteChannel::scheduled(101101),mode->uplink_hz,
                                    {2.,0.,0.,25.},satellite_page_depth);
    check(dense.fits&&dense.profile.so131_narrow&&dense.profile.tone_spacing_hz()==31.25&&
          dense.profile.mfsk_interleave_depth()==2,"Missing dense SO-131 calendar");
    so131_edge_replay(dense,2,{290.});
    so131_edge_replay(plan(101101,false,{2.,0.,0.,5.}),page.size(),{-290.,290.});
}

void fm_paths() {
    // V/u FM repeaters (e.g. ISS/SO-50) return conventional audio FM. Their
    // asymmetric audio excitation must survive the limiter/discriminator and
    // be decoded by the ordinary keyed-phase SSB Matrix receiver.
    const auto audio=plan(25544);
    const auto& profile=audio.profile;
    expect_edge(audio,290.);
    dense_replay(audio);
    check(matrix::fm::source_workspace_bytes(profile,page.size(),matrix::FmPath::audio)>
        matrix::simulation_source_workspace_bytes(profile,page.size())+
        page.size()*profile.max_word_samples()*sizeof(matrix::Sample),
        "FM source quote omitted buffered samples or relay scratch");
    expect_complete("FM audio relay",audio,matrix::FmPath::audio,68.,52.);
    expect_complete("FM audio with opening fade",audio,matrix::FmPath::audio,68.,52.,true);
    expect_holdout("FM lower deviation / narrower voice path with opening fade",
                   audio,.80,350.,2400.,true);
    expect_holdout("FM higher deviation / wider voice path",
                   audio,1.10,250.,3050.,false);

    const double threshold=audio.cn0_db_hz-audio.margin_db+13.;
    expect_complete("FM capture boundary",audio,matrix::FmPath::audio,
                    matrix::fm::capture_cn0_db_hz,threshold+matrix::fm::sideband_loss_db);

    // SO-131 is modeled as an experimental phase-preserving limiting path;
    // it remains a separate, explicitly selected relay assumption.
    const auto limiter=plan(101101,false);
    expect_complete("SO-131 limiter",limiter,matrix::FmPath::limiter,68.,52.);
    expect_complete("SO-131 limiter with opening fade",limiter,matrix::FmPath::limiter,68.,52.,true);
    sampled_limiter_path();
    so131_relaxation();

    // Cold squelch / missing access tone and failure to capture the uplink
    // must not leak DATA or fabricate physical message completion.
    expect_silent("FM access gate",audio,matrix::FmPath::audio,68.,false);
    expect_silent("FM uplink below capture",audio,matrix::FmPath::audio,52.9,true);
    for(const auto& got:{replay(audio,matrix::FmPath::audio,68.,55.,true,false,3501.),
                         replay(audio,matrix::FmPath::audio,68.,55.,true,false,100.,0.)})
        check(got.decoded.empty()&&!got.completed,"Absent or mistuned FM modulation decoded");
}
} // namespace

int main(int argc,char** argv) {
    try {
        if(argc==2&&(std::string_view(argv[1])=="--motion"||std::string_view(argv[1])=="--obstructed")) {
            motion_comparison(std::string_view(argv[1])=="--obstructed");
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--so131-edges") {
            so131_edges();
            return 0;
        }
        constexpr auto usage="Usage: test_satellite_fm [--so131-edges | --motion | --obstructed | {--sensitivity|--matched-search|--half-khz} FIRST_CN0_DBHZ LAST_CN0_DBHZ TRIALS [USB_HALF_WIDTH_HZ]]";
        const bool matched=argc>=2&&std::string_view(argv[1])=="--matched-search";
        const bool half=argc>=2&&std::string_view(argv[1])=="--half-khz";
        if((argc==5||argc==6)&&(matched||half||std::string_view(argv[1])=="--sensitivity")) {
            int first=0,last=0,trials=0,half_width=1100;
            check(parse_integer(argv[2],first)&&parse_integer(argv[3],last)&&
                  parse_integer(argv[4],trials)&&(argc==5||parse_integer(argv[5],half_width)),
                  usage);
            sensitivity_comparison(first,last,trials,half_width,matched,half);
            return 0;
        }
        check(argc==1,usage);
        fm_paths();
        pass_replay();
        std::cout<<"Satellite FM replay and closure checks passed\n";
        return 0;
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
