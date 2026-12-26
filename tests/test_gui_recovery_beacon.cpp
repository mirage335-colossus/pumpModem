#include "../src/gui/recovery/beacon.hpp"
#include "../src/gui/recovery/outlook.hpp"
#include "datapump/satellite/observation_exchange.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace {
using namespace datapump::satellite;
using datapump::gui::recovery_ui::Beacon;
constexpr Site site{40,-78,0};
constexpr double reference=435605000.;
constexpr int rate=8000;
void require(bool ok,const char* what) {if(!ok)throw std::runtime_error(what);}
std::vector<float> tone(auto frequency) {
    std::vector<float> audio(15*rate);
    unsigned seed=902;
    double phase=0;
    // Integrate a sequence of short linear sweeps derived from a second
    // orbital trajectory. Add a small deterministic receiver noise floor.
    constexpr int chunk=rate/10;
    for(std::size_t i=0;i<audio.size();i+=chunk) {
        const double start=frequency(double(i)/rate),end=frequency(double(i+chunk)/rate);
        for(int j=0;j<chunk;++j) {
            seed=1664525*seed+1013904223;
            audio[i+j]=float(.1*std::sin(phase)+.004*(double(seed)/4294967296.-.5));
            phase+=2*std::numbers::pi*(start+(end-start)*(j+.5)/chunk)/rate;
        }
    }
    return audio;
}
void exercise() {
    const auto modes=catalog();
    const auto rs=unsigned(std::ranges::find(modes,44909,&Mode::norad)-modes.begin());
    const auto jo=unsigned(std::ranges::find(modes,43803,&Mode::norad)-modes.begin());
    require(rs<modes.size()&&jo<modes.size(),"missing reference modes");
    Predictions seed;
    seed.elements[44909]={"1 44909U 19096E   20121.19801016  .00000010  00000-0  00000+0 0  9993",
                           "2 44909  82.5240  27.3787 0217431 339.6534  19.6000 12.79706684 16018"};
    seed.site=site;
    seed.radius_miles=5;
    const Orbit orbit(seed.elements.at(44909).line1,seed.elements.at(44909).line2);
    const double epoch=orbit.epoch_utc();
    Beacon anonymous(seed,epoch);
    seed.receiver_tag=873;
    Beacon live(seed,epoch);
    require(!live.dial(jo,epoch),"FT relay without primary carrier selected");
    {
        // The stored orbit places the spacecraft out of sight. Accept
        // falling motion only outside the plausible relay envelope.
        double outside=epoch;
        while(outside<epoch+86400.&&orbit.at(outside,site)->elevation_deg>-10.)outside+=60.;
        Beacon blind(seed,epoch);
        require(!blind.dial(rs,outside),"predicted a below-horizon beacon");
        const auto falling=tone([](double dt){return 1500.-8.*dt;});
        blind.observe(rs,falling,outside,reference-6500.);
        require(blind.data().observations.empty(),"blind relay energy trained the direct beacon");
        blind.observe(rs,falling,outside+15.,reference-14000.);
        require(blind.data().observations.contains(44909)&&blind.data().adjustments.empty(),
                "missed blind falling arc or promoted a single pass");
        for(const auto& sample:blind.data().observations.at(44909))
            require(!sample.receiver_tag,"blind acquisition trained a local oscillator offset");
    }
    const Adjustment actual{4.,.00001,epoch};
    auto rf=[&](double t) {
        const auto pos=adjusted_position(orbit,t,site,actual);
        require(pos.has_value(),"fixture geometry");
        return reference*(1.-pos->range_rate_km_s/299792.458)-2300.;
    };
    // Verify the ordinary Matrix/Legacy loader can resume a Recovery fit.
    // Use a private test directory and a separate element publication so
    // the learning event cannot silently replace any other satellite.
    namespace fs=std::filesystem;
    const auto tmp=fs::temp_directory_path()/("datapump-recovery-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    require(fs::create_directory(tmp),"prediction temporary directory");
    struct Cleanup {
        fs::path path;
        ~Cleanup() {std::error_code ignored;fs::remove_all(path,ignored);}
    } cleanup{tmp};
    save_predictions(tmp,seed,epoch);
    auto baseline=load_latest(tmp),learning=baseline;
    const auto original=baseline.elements;
    unsigned passes=0;
    for(double t=epoch;t<epoch+12*86400.&&passes<5;t+=60.) {
        const auto position=orbit.at(t,site);
        if(!position||position->elevation_deg<18)continue;
        // Place the first two visits in the field-biased acquisition window.
        t=std::ceil(t/120.)*120.;
        if(orbit.at(t+60,site)->elevation_deg<10)continue;
        for(int j=0;j<4;++j) {
            const double when=t+15*j;
            const auto dial=live.dial(rs,when);
            require(dial.has_value(),"missed eligible beacon");
            auto pcm=tone([&](double dt){return rf(when+dt)-*dial;});
            if(passes==0&&j==0) {
                Beacon negative(seed,epoch);
                auto spur=tone([](double){return 1500.;});
                negative.observe(rs,spur,when,*dial);
                negative.observe(jo,pcm,when,*dial);
                negative.observe(rs,std::span(pcm).first(8000),when+30,*dial);
                negative.observe(rs,pcm,when+60,*dial+1e6);
                anonymous.observe(rs,pcm,when,*dial);
                require(negative.data().observations.empty()&&anonymous.data().observations.empty(),
                        "fixed audio, short PCM, wrong target, missing receiver or wrong dial admitted");
            }
            live.observe(rs,pcm,when,*dial);
            const auto seen=live.data().observations;
            live.observe(rs,pcm,when,*dial);
            require(seen==live.data().observations,"duplicate visit added observations");
        }
        ++passes;
        std::cout<<live.summary(rs,t+60)<<'\n';
        if(passes<5)require(live.data().adjustments.empty(),"fit before two area holdouts");
        if(passes==3) {
            learning.observations=live.data().observations;
            learning.receiver_tag=seed.receiver_tag;
            require(!save_prediction_changes(tmp,learning,baseline,t+60.).empty(),"partial progress not saved");
            auto checkpoint=load_latest(tmp);
            require(checkpoint.elements==original&&checkpoint.adjustments.empty()&&
                    checkpoint.observations==learning.observations&&checkpoint.receiver_tag==seed.receiver_tag,
                    "partial checkpoint lost samples or promoted an early fit");
            live=Beacon(std::move(checkpoint),t+60.);
        }
        t+=2400.;
    }
    require(passes==5&&live.data().adjustments.contains(44909),"missing validated phase correction");
    const auto fit=live.data().adjustments.at(44909);
    require(live.data().elements==original&&original.at(44909)==seed.elements.at(44909)&&
            live.data().receiver_tag==seed.receiver_tag,
            "fit changed receiver or elements");
    const double next=fit.reference_utc+3600;
    const auto p=adjusted_position(orbit,next,site,fit);
    const double error=reference*(1.-p->range_rate_km_s/299792.458)-2300.-rf(next);
    std::cout<<"Future residual "<<error<<" Hz\n";
    require(std::abs(error)<20.,"poor future prediction");
    learning.observations=live.data().observations;
    learning.receiver_tag=seed.receiver_tag;
    learning.adjustments=live.data().adjustments;
    require(!save_prediction_changes(tmp,learning,baseline,next).empty(),"no learning event");
    auto restored=load_latest(tmp);
    require(restored.elements==original&&restored.adjustments==learning.adjustments&&
            restored.observations==learning.observations&&restored.receiver_tag==seed.receiver_tag,
            "saved fit did not round trip");
    using namespace datapump::gui::recovery_ui;
    const Sky sky{site,{{44909,orbit}},restored.adjustments};
    const std::array<unsigned,1> targets{unsigned(rs)};
    require(outlook(sky,targets,5,next).find("beacon phase")!=std::string::npos&&
            outlook(sky,targets,5,next+Adjustment::lifetime).find("beacon phase")==std::string::npos,
            "prediction view retained expired correction");
    auto elements=orbit.mean_elements();
    elements.revs_per_day+=.000123456789;
    const ObservedOrbit checked{Orbit::from_observed_elements(44909,epoch,elements,1.230015e-5),
                                next,reference,-2600.};
    ObservationExchange exchange;
    exchange.publish(restored,44909,checked);
    CatalogView view;
    const auto refresh=[&](std::uint64_t tag,double utc,bool force=true) {
        return view.refresh(tmp,restored,restored,tag,utc,&exchange,force);
    };
    require(refresh(0,next)&&view.expires.empty()&&view.sky.adjustments.empty(),
            "a saved receiver tag was used before hardware identification");
    require(refresh(873,next)&&view.expires.contains(44909)&&
            view.sky.orbits.at(44909).gp()==checked.orbit.gp()&&view.sky.adjustments.empty(),
            "checked session geometry lost precision or applied a second correction");
    require(outlook(view.sky,targets,5,next,view.expires).find("checked local orbit")!=std::string::npos&&
            restored.elements==original&&restored.adjustments==learning.adjustments,
            "display changed the raw learning parent or hid local provenance");
    require(refresh(943,next)&&view.expires.empty()&&view.sky.adjustments.empty(),
            "checked geometry survived a different device");
    ObservedStore writer;
    writer.save(tmp,restored,{{44909,checked}},next);
    exchange.persisted(restored,44909,next);
    require(refresh(873,next)&&view.sky.orbits.at(44909).gp()==checked.orbit.gp(),
            "full-precision persisted orbit unavailable to Recovery");
    auto moved=restored;
    moved.site->altitude_m+=.01;
    require(view.refresh(tmp,moved,restored,873,next,&exchange,true)&&view.expires.empty(),
            "a different site inherited the checked orbit");
    require(refresh(873,next)&&view.expires.contains(44909),"original site lost its checked orbit");
    require(refresh(873,next+observed_lifetime(44909),false)&&view.expires.empty()&&
            view.sky.orbits.at(44909).published(),"expired fit used for a live forecast");
    require(refresh(873,next+2.)&&view.expires.contains(44909),"fresh observation missing after clock rollback");
    writer.reject(tmp,restored,44909,next,next+3.);
    require(refresh(873,next+3.)&&view.expires.empty()&&view.sky.adjustments==restored.adjustments,
            "withdrawn geometry did not fall back to the parent correction");
    auto revised=checked;
    revised.verified=next+4.;
    exchange.publish(restored,44909,revised);
    require(refresh(873,next+4.,false)&&view.expires.contains(44909),"newer session validation ignored");
    // Another instance saves a newer check without notifying this exchange.
    // Only Recovery reads the event before its companion is withdrawn.
    auto external=revised;
    external.verified=next+5.;
    const auto tle=writer.save(tmp,restored,{{44909,external}},external.verified);
    require(refresh(873,next+5.)&&view.expires.at(44909)==external.verified+observed_lifetime(44909)&&
            !exchange.owns(restored,44909,revised.verified),"external validation left an older session fit");
    require(fs::remove(tle)&&refresh(873,next+6.)&&view.expires.empty()&&
            view.sky.adjustments==restored.adjustments,"withdrawal uncovered an older session orbit");
    const Adjustment local_phase{2.5,0.,next+7.};
    exchange.publish_phase(restored,44909,local_phase);
    auto pending=restored;
    pending.adjustments.at(44909)=local_phase;
    require(view.refresh(tmp,pending,restored,873,next+7.,&exchange,true)&&
            refresh(873,next+7.)&&view.sky.adjustments.at(44909)==local_phase,
            "unsaved working phase mistaken for a disk confirmation");
    auto saved=restored,other_baseline=restored;
    saved.adjustments.at(44909)={3.5,0.,next+8.};
    const auto phase_file=save_prediction_changes(tmp,saved,other_baseline,next+8.);
    require(refresh(873,next+8.)&&view.sky.adjustments==saved.adjustments,
            "newer saved phase did not supersede a session phase");
    require(fs::remove(phase_file)&&refresh(873,next+9.)&&view.sky.adjustments==restored.adjustments,
            "withdrawal uncovered an older session phase");
    revised.verified=next+10.;
    exchange.publish(restored,44909,revised);
    require(refresh(873,next+10.)&&view.expires.contains(44909),"newer fit blocked after withdrawal");
    Predictions publication;
    auto precise=orbit.gp();
    precise.node_deg=std::nextafter(precise.node_deg,360.);
    publication.elements=seed.elements;
    publication.elements.at(44909).precise=precise;
    save_predictions(tmp,publication,next+60.);
    require(refresh(873,next+60.)&&view.expires.empty()&&view.sky.adjustments.empty()&&
            view.sky.orbits.at(44909).gp()==precise&&restored.elements==original,
            "a sub-TLE parent update reused a checked fit or altered the running search");
    Predictions packets;
    packets.elements=builtin_elements();
    packets.site=site;
    packets.receiver_tag=873;
    constexpr int iss=25544;
    const auto parent=packets.tracking_orbit(iss);
    const ObservedOrbit stable{Orbit::from_observed_elements(iss,parent.epoch_utc(),parent.mean_elements(),0.),
                               parent.epoch_utc()+8.*86400.,437800000.,0.,8.*86400.,2.};
    exchange.publish(packets,iss,stable);
    const auto later=stable.verified+observed_lifetime(iss)+1.;
    const auto expiry=observed_expiry(iss,stable);
    require(view.refresh({},packets,packets,873,later,&exchange,true)&&view.expires.at(iss)==expiry&&
            !view.sky.orbits.at(iss).published(),"Recovery dropped a stable packet orbit too early");
    require(view.refresh({},packets,packets,873,expiry,&exchange,false)&&view.expires.empty()&&
            view.sky.orbits.at(iss).published(),"Recovery kept the packet orbit after its derived expiry");
    require(restored.bind_receiver(943)&&restored.adjustments.empty(),"fit survived changing receiver");
}
}
int main() {
    try {exercise();}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
