// Controlled receiver-input experiment. The modem owns the transmitted
// waveform, UTC addressing, demodulation, decoding and physical closure.
#include "matrix/satellite_link.hpp"
#include "matrix/satellite_energy.hpp"
#include "datapump/matrix/session.hpp"
#include "datapump/matrix/message.hpp"
#include "../../../src/matrix/tone_observation.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <random>
#include <span>
#include <stdexcept>
#include <vector>

using namespace datapump;
using namespace datapump::matrix;
using namespace datapump::gui::matrix_ui;

int main() {
    using namespace std::chrono_literals;
    const auto modes=satellite::catalog();
    const auto mode=std::ranges::find(modes,39444,&satellite::Mode::norad);
    if(mode==modes.end())throw std::runtime_error("Missing AO-73");
    SatelliteSettings settings;
    settings.fill_pass=true;
    auto plans=pass_receive_plans(*mode,435142000.,settings);
    auto plan=std::ranges::find_if(plans,[](const auto& entry) {
        return entry.fits&&std::abs(entry.word_seconds-3.072)<1.e-6;
    });
    if(plan==plans.end())throw std::runtime_error("Missing AO-73 public calendar");
    auto& p=plan->profile;
    p.fec_channel=FecChannel::parse("0");
    p.validate();
    if(p.iq_rate()!=8000||p.tone_count()!=96||p.tone_samples()!=256||
       p.copies!=3||p.mfsk_interleave_depth()!=5)throw std::runtime_error("Changed field calendar");
    auto& search=plan->search;
    search.compute=Compute::cpu;
    search.workers=2;
    search.keep_detector=false;
    search.quiet_slots=satellite_quiet_slots;
    search.satellite_carrier_tracking=true;
    search.track_helper=false;
    search.clock_sync=ClockSync{};

    const auto key=Crypto::amateur();
    const UtcTime opening{1798452609024ms};
    const auto address=utc_transmit_word_address(p,opening,0);
    const auto words=encode_message(MessageKind::text,Bytes{'a','b','3','p','i'});
    if(address!=585433792||words.size()!=1||words[0]!=1004)throw std::runtime_error("Changed field word");
    matrix::detail::TransmissionWordContext source(p,key,address,utc_opening_address(opening,p),words);
    const auto word=source.prepare(0);
    const auto iq=modulate(p,word.schedule,word.payload,1.f,word.adjacent);
    if(iq.size()!=96*256)throw std::runtime_error("Changed placement lengths");
    double full=0.;
    for(auto sample:iq)full+=std::norm(sample);

    // Unit expected complex noise power, identical samples including the
    // prefix, blackouts and all post-DATA quiet observations in every run.
    constexpr std::size_t prefix=39552;
    std::mt19937 rng(39444);
    std::normal_distribution<float> normal(0.f,std::sqrt(.5f));
    std::vector<Sample> background(239530);
    for(auto& s:background)s={normal(rng),normal(rng)};
    struct Mask {
        const char* label;
        unsigned first,stride,count;
        bool keep_gain=false; // Vary total energy only in the additional controls.
        double extra_db_at_48=0.;
    };
    constexpr std::array masks{
        Mask{"flat",0,1,96},Mask{"middle48",24,1,48},Mask{"alternating",0,2,48},
        Mask{"middle24",36,1,24},Mask{"every4",0,4,24},
        Mask{"middle12",42,1,12},Mask{"every8",0,8,12}};
    // Preserve the original input levels referenced to Auto's one-second
    // interruption. Here the mask describes ALL losses. Use the exact same
    // calendar's uninterrupted quote and remove its statistical outage.
    const auto gap=matrix_interruption(*mode);
    if(gap.gap_seconds!=1.||!plan->uninterrupted_margin_db||!(plan->mfsk_minimum_tones>0.)||
       !(plan->modeled_outage_fraction>0.&&plan->modeled_outage_fraction<1.))
        throw std::runtime_error("Missing AO-73 gap or saturation quote");
    const double required=plan->cn0_db_hz-plan->margin_db;
    const double uninterrupted=plan->cn0_db_hz-*plan->uninterrupted_margin_db;
    const auto survivors=std::lround(p.tone_count()*(1.-plan->modeled_outage_fraction));
    if(survivors!=62)throw std::runtime_error("Changed AO-73 interruption allowance");
    auto explicit_loss=*plan;
    explicit_loss.modeled_outage_fraction=0.;
    explicit_loss.margin_db=*plan->uninterrupted_margin_db;
    std::cout<<"reserve_db,mask,kept,required_dbhz,mean_cn0_dbhz,energy,boost_db,data,quiet,complete,gaps,"
               "auto_gap_s,auto_outage_fraction,auto_survivors,uninterrupted_dbhz,mfsk_minimum_tones,"
               "raw_effective_tones,usable_dbhz,usable_margin_db,clears_threshold,clears_reserve,"
               "extra_db_at_48,auto_gap_margin_db\n"
             <<std::fixed<<std::setprecision(6);
    const auto run=[&](double reserve,Mask mask) {
        auto x=background;
        // Integrate the actual emitted IQ, including edge ramps. No power
        // from the noise realization enters the energy normalization.
        const auto each=[&](auto visit) {
            for(unsigned j=0;j<mask.count;++j) {
                const auto start=((mask.first+j*mask.stride)%p.tone_count())*p.tone_samples();
                for(std::size_t i=start;i<start+p.tone_samples();++i)visit(i);
            }
        };
        double raw=0.,energy=0.;
        each([&](auto i){raw+=std::norm(iq[i]);});
        const double target=double(iq.size())/p.iq_rate_hz()*std::pow(10.,(required+reserve)/10.);
        const float gain=mask.count?float(std::sqrt(target/(mask.keep_gain?full:raw))):0.f;
        const float peak=float(std::pow(10.,mask.extra_db_at_48/20.));
        std::array<double,96> placement{};
        each([&](auto i){
            const auto signal=iq[i]*gain*(i/p.tone_samples()==48?peak:1.f);
            energy+=std::norm(signal);
            placement[i/p.tone_samples()]+=std::norm(signal);
            x[prefix+i]+=signal;
        });
        if(mask.count&&!mask.keep_gain&&std::abs(energy/target-1.)>1.e-6)
            throw std::runtime_error("Energy mismatch");
        // Convert each placement's normalized energy to linear C/N0.
        // Keep zero-power intervals in the time average and use the
        // production concentration rule, including the native edge ramps.
        datapump::gui::matrix_ui::detail::WordEnergy level;
        for(double e:placement)level.add(e*p.iq_rate_hz()/p.tone_samples());
        const double effective=level.squares>0.?level.sum*level.sum/level.squares:0.;
        const double usable=level.usable(explicit_loss);
        Receiver rx(p,key,search);
        rx.set_capture_utc(opening-std::chrono::nanoseconds(prefix*p.iq_sample_period_ns()));
        unsigned data=0,quiet=0,complete=0;
        for(std::size_t at=0;at<x.size();at+=16000) {
            const auto block=std::span(x).subspan(at,std::min<std::size_t>(16000,x.size()-at));
            for(const auto& r:rx.push(block)) {
                if(r.scored_through>at+block.size())throw std::runtime_error("Scored missing samples");
                if(r.decision==Decision::data) {
                    if(data||r.ordinal!=address||r.payload!=words[0])throw std::runtime_error("Unexpected DATA");
                    ++data;
                } else if(r.decision==Decision::quiet||r.decision==Decision::complete) {
                    if(!data||complete||r.ordinal!=address+quiet+1)throw std::runtime_error("Unexpected quiet");
                    ++quiet;
                    if(r.decision==Decision::complete) {
                        if(quiet!=satellite_quiet_slots)throw std::runtime_error("Wrong completion");
                        ++complete;
                    }
                }
            }
        }
        const auto gaps=rx.processing().input_gaps;
        if(gaps)throw std::runtime_error("Receiver reported an input gap");
        if(!mask.count&&data)throw std::runtime_error("Noise-only DATA");
        // Only the unmodified full word is the positive control. A strong
        // individual tone can change acquisition despite an intact input.
        if(mask.count==p.tone_count()&&!mask.keep_gain&&!complete)
            throw std::runtime_error("Flat positive control failed");
        if(mask.count)std::cout<<reserve;
        std::cout<<','<<mask.label<<','<<mask.count<<','<<required<<',';
        if(mask.count)std::cout<<10.*std::log10(energy*p.iq_rate_hz()/iq.size());
        std::cout<<','<<energy<<',';
        if(mask.count)std::cout<<(mask.keep_gain?0.:10.*std::log10(full/raw));
        std::cout<<','<<data<<','<<quiet<<','<<complete<<','<<gaps<<','
                 <<gap.gap_seconds<<','<<plan->modeled_outage_fraction<<','<<survivors<<','
                 <<uninterrupted<<','<<plan->mfsk_minimum_tones<<','<<effective<<',';
        if(usable>0.) {
            const double db_hz=10.*std::log10(usable),margin=db_hz-uninterrupted;
            std::cout<<db_hz<<','<<margin<<','<<(margin>=0.)<<','<<(margin>=reserve);
        } else std::cout<<",,0,0";
        // Forecast a separate worst-case Auto gap only from a signal
        // that has no blackouts. Never debit an explicitly masked input twice.
        std::cout<<','<<mask.extra_db_at_48<<',';
        if(mask.count==p.tone_count())std::cout<<10.*std::log10(level.usable(*plan))-required;
        std::cout<<std::endl;
        return complete;
    };
    for(double reserve:{6.,13.}) {
        bool missed=false;
        for(auto mask:masks)if(!run(reserve,mask))missed=true;
        if(!missed)throw std::runtime_error("No equal-energy counterexample at this reserve");
    }
    run(0.,Mask{"noise",0,1,0});
    // Preserve the baseline signal on every unaffected interval. The
    // last mask keeps 65..95 and 0..30, dropping the central 34 tones.
    run(6.,Mask{"bright10",0,1,96,true,10.});
    for(double reserve:{6.,13.})run(reserve,Mask{"bright20",0,1,96,true,20.});
    run(6.,Mask{"center_gap",65,1,62,true});
}
