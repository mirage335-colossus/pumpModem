// Offline SO-50 sensitivity estimate. Reuse the exact native FM receiver fixture.
#include "datapump/satellite/gp.hpp"
#include <fstream>
#include <iomanip>
#define main satellite_fm_test_main
#include "test_satellite_fm.cpp"
#undef main

int main() {
    using namespace datapump::satellite;
    std::ifstream file("_ref/satellites/SO-50/20261229-1807/SO-50.kvn");
    const std::string kvn{std::istreambuf_iterator<char>(file),{}};
    Orbit orbit(parse_gp_kvn(kvn).at(27607));
    const auto& modes=catalog();
    const auto mode=std::ranges::find(modes,27607,&Mode::norad);
    check(mode!=modes.end(),"missing SO-50");
    const auto index=std::size_t(mode-modes.begin());
    const Site cp{30.5052,-97.8203,240}, ar{34.81,-92.21,166};
    constexpr double a=1798568026.112, origin=1798502400.;
    auto week=predict_common_passes(orbit,cp,ar,origin,7*86400.);
    auto pass=std::ranges::find_if(week,[&](auto& p){return p.start_utc<a&&p.end_utc>a;});
    check(pass!=week.end(),"missing pass A");
    SatelliteOpportunity op{index,*pass,0,{}};
    op.launch_slack_seconds=so50_launch_slack_seconds;
    SatelliteSettings settings;
    settings.watts=0.;
    settings.automatic_power=true;
    settings.margin_db=13.;
    std::cout<<std::fixed<<std::setprecision(4);
    auto forecast=[&](SatelliteOpportunity o,SatelliteSettings cfg,int words=1) {
        return plan_transfer(orbit,o,cp,ar,cfg,origin,words,matrix::satellite_quiet_slots,
                             {},SatelliteSchedule::conditional);
    };
    auto compare=[&](SatelliteSettings cfg,const matrix::LinkPlan& plan,int words) {
        check(plan.fits,"invalid public calendar");
        const double duration=words*plan.word_seconds;
        double low=1e6,high=-1e6,up=1e6;
        for(int j=0;j<=100;++j) {
            const double utc=a+duration*j/100;
            auto leg=satellite_budget(*mode,orbit.at(utc,cp).value(),orbit.at(utc,ar).value(),cfg);
            low=std::min(low,leg.cn0_db_hz);
            high=std::max(high,leg.cn0_db_hz);
            up=std::min(up,leg.fm_capture_margin_db);
        }
        const auto x=satellite_link(*mode,orbit.at(a,cp).value(),orbit.at(a,ar).value(),cfg);
        const double threshold=plan.cn0_db_hz-plan.margin_db;
        const auto assessment=assess_transfer(orbit,op,cp,ar,cfg,origin,words,
            matrix::satellite_quiet_slots,{},SatelliteSchedule::conditional);
        std::cout<<"A "<<words<<" x "<<plan.word_seconds<<" s, tone_ms "<<plan.profile.tone_samples()/8.
                 <<", up_reserve "<<up<<", FM_loss "<<x.relay.fm_loss_db<<", useful "<<low<<".."<<high
                 <<", floor "<<threshold<<", margin "<<low-threshold<<", opening_quote "<<x.plan.margin_db
                 <<", pass_deficit "<<assessment.sensitivity_deficit_db.value_or(-1)<<'\n';
    };
    auto bank=settings;
    bank.fill_pass=true;
    const auto options=pass_word_options(*mode,mode->uplink_hz,bank);
    const auto plans=pass_receive_plans(*mode,mode->uplink_hz,bank);
    check(plans.size()==2 && plans[0].word_seconds==20.48 && plans[1].word_seconds==5.12,
          "unexpected automatic profiles");
    for(unsigned i:{0,1}) {
        auto cfg=bank;
        cfg.minimum_word_seconds=options.at(i);
        compare(cfg,plans[i],i==0?1:5);
    }
    for(int seconds:{45,60,90,120}) {
        auto cfg=settings;
        cfg.minimum_word_seconds=seconds;
        auto gap=matrix_interruption(*mode,cfg.gap_seconds);
        gap.minimum_word_seconds=seconds;
        compare(cfg,pass_word_plan(matrix::SatelliteChannel::scheduled(27607),mode->uplink_hz,
                                   gap,1,true),1);
    }
    for(int reference:{0,32}) {
        for(bool fill:{false,true}) {
            if(!reference&&!fill)continue;
            auto cfg=settings;
            if(reference)cfg.shared_cn0_db_hz=reference;
            cfg.fill_pass=fill;
            int count=0;
            for(auto w:week) {
                auto o=op;
                o.window=w;
                auto fit=forecast(o,cfg);
                if(!fit)continue;
                bool ok=live_path_fits(orbit,*fit,{},cp,ar,0,cfg,fit->start_utc);
                if(ok)++count;
                if(w.start_utc<a && w.end_utc>a) {
                    auto& p=fit->link.plan.profile;
                    std::cout<<"32 dB-Hz fill "<<fill<<" launch_check "<<ok<<" at A+"
                             <<fit->start_utc-a<<" s, duration "<<fit->end_utc-fit->start_utc
                             <<" s, worst_margin "<<fit->min_margin_db<<", useful "<<fit->link.cn0_db_hz
                             <<", quoted_margin "<<fit->link.plan.margin_db<<", tone_ms "<<p.tone_samples()/8.
                             <<", copies "<<p.copies<<", depth "<<p.mfsk_interleave_depth()<<'\n';
                }
            }
            std::cout<<"Week reference "<<reference<<" fill "<<fill<<" accepted "
                     <<count<<"/"<<week.size()<<'\n';
        }
    }
    settings.shared_cn0_db_hz=32.;
    auto tx=forecast(op,settings);
    check(tx && live_path_fits(orbit,*tx,{},cp,ar,0,settings,tx->start_utc),"launch check failed");
    check(!forecast(op,settings,5),"unexpected five-word fit");
    settings.orbit_scenario=OrbitScenario::exact;
    op.prefer_current=true;
    auto replay=plan_transfer(orbit,op,cp,ar,settings,tx->start_utc-.01,1,matrix::satellite_quiet_slots,
                              {},SatelliteSchedule::simulated);
    check(replay && replay->opening==tx->opening && replay->end_utc==tx->end_utc,"inconsistent replay");
    const std::array<std::uint16_t,1> words{1004};
    for(unsigned seed:{0,27607,27608,27609}) {
        auto path=*replay;
        if(seed) {
            auto variable=settings;
            variable.scenario=SpacecraftScenario::typical;
            path.gains.clear(); // Replace flat gain history with the two-leg sampled model.
            path.fm_path=so50_path(orbit,*mode,cp,ar,variable,path.start_utc,path.end_utc-path.start_utc,
                path.link.cn0_db_hz+path.link.relay.fm_loss_db,So50Conditions::rotating(path.start_utc,false,seed));
        }
        for(double db:{13.,0.}) {
            auto sim=flat_path();
            apply_transfer(sim,path);
            sim.block_en0_db-=db; // Increase only the noise on the downlink.
            auto got=decode(path.link.plan,sim,words);
            std::cout<<"Attitude "<<seed<<" loss "<<db<<" dB match "<<std::ranges::equal(got.decoded,words)
                     <<" wrong_address "<<got.wrong_address<<" quiet "<<got.quiet
                     <<" complete "<<got.completed<<" premature "<<got.premature<<std::endl;
        }
    }
}
