#include "datapump/satellite/observation_exchange.hpp"
#include "datapump/satellite/passive.hpp"
#include "datapump/satellite/passes.hpp"
#include "datapump/satellite/gp.hpp"
#include "datapump/tunnel/mission.hpp"

#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <stdexcept>

using namespace datapump;
using namespace datapump::satellite;
namespace {
namespace fs=std::filesystem;
void check(bool condition,const char* error) {if(!condition)throw std::runtime_error(error);}
struct Temp {
    fs::path root=fs::temp_directory_path()/("datapump-exchange-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Temp(){check(fs::create_directory(root),"Fixture directory unavailable");}
    ~Temp(){std::error_code ec;fs::remove_all(root,ec);}
};
using Models=std::map<int,ObservedOrbit>;
constexpr int iss=25544;
constexpr double day=86400.,light=299792.458;
Predictions station() {
    Predictions data;
    data.elements=builtin_elements();
    data.site=Site{30.5,-97.8,275.};
    data.receiver_tag=45;
    return data;
}
std::size_t events(const fs::path& root) {
    return static_cast<std::size_t>(std::distance(fs::directory_iterator(root/"observed"),fs::directory_iterator{}));
}
void checked_predictions() {
    Temp temp;
    const auto data=station();
    auto second=data;
    second.receiver_tag++;
    second.radius_miles=0;
    second.site->altitude_m+=5.;
    const auto parent=data.tracking_orbit(iss);
    const double now=parent.epoch_utc()+day;
    const ObservedOrbit fit{Orbit::from_observed_elements(iss,parent.epoch_utc(),parent.mean_elements(),0.),
                            now,437825000.,35.};
    auto later=fit;
    later.verified+=1.;
    ObservationExchange session;
    session.publish(data,iss,fit);
    session.publish(second,iss,later);
    Predictions catalog_only;
    catalog_only.elements=data.elements;
    auto changed=catalog_only;
    auto gp=parent.gp();
    gp.mean_anomaly_deg+=1.e-9;
    changed.elements.at(iss).precise=gp;
    check(session.checked_predictions(temp.root,changed,now+2.,true).empty()&&
          session.checked_predictions(temp.root,data,now-1.,true).empty()&&
          session.checked_predictions(temp.root,data,now+3.*day,true).empty(),
          "Changed parent, future fit or expired seed reached the manager");
    const auto preview=session.checked_predictions(temp.root,catalog_only,now+2.,false).at(iss);
    check(preview.pending_orbit&&preview.validated_utc==later.verified&&
          session.owns(data,iss,fit.verified)&&session.owns(second,iss,later.verified)&&fs::is_empty(temp.root),
          "Review wrote observations, lost an independent scope or retired a pending fit");
    const auto blocked=temp.root/"file";
    std::ofstream(blocked)<<"not a directory";
    bool failed=false;
    try {session.checked_predictions(blocked,catalog_only,now+2.,true);}
    catch(const std::exception&){failed=true;}
    check(failed&&session.owns(data,iss,fit.verified)&&session.owns(second,iss,later.verified),
          "Failed publication lost a pending revision");
    const auto saved=session.checked_predictions(temp.root,catalog_only,now+2.,true).at(iss);
    check(saved.pending_orbit&&saved.validated_utc==later.verified&&events(temp.root)==2&&
          !session.owns(data,iss,fit.verified)&&!session.owns(second,iss,later.verified),
          "Checked predictions were not committed once per receiver");
    ObservedStore store;
    auto wrong=second;
    wrong.receiver_tag=data.receiver_tag;
    check(store.read(temp.root,data,now+2.,true).at(iss).verified==now&&
          store.read(temp.root,second,now+2.,true).at(iss).verified==later.verified&&
          store.read(temp.root,wrong,now+2.,true).empty()&&
          store.read(temp.root,catalog_only,now+2.,true).empty(),"Export changed receiver binding");
    ObservationExchange fresh;
    const auto on_disk=fresh.checked_predictions(temp.root,data,now+2.,false).at(iss);
    check(on_disk.validated_utc==now&&!on_disk.pending_orbit&&
          fresh.checked_predictions(temp.root,catalog_only,now+2.,false).empty(),
          "Review failed to read the accepted scope or guessed a receiver");
    auto simulation=session.imports_only();
    simulation->publish(data,iss,later);
    check(simulation->checked_predictions(temp.root,data,now+2.,true).empty()&&
          !session.checked_predictions(temp.root,data,now+2.,true).at(iss).pending_orbit&&events(temp.root)==2,
          "Simulation or a second save wrote another orbit");
    session.reject(data,iss,now);
    const auto pending=session.checked_predictions(temp.root,data,now+2.,false).at(iss);
    check(pending.pending_withdrawal&&pending.validated_utc==later.verified&&events(temp.root)==2,
          "Retirement preview altered disk or hid the other receiver's fit");
    check(session.checked_predictions(temp.root,data,now+2.,true).at(iss).pending_withdrawal&&
          !session.checked_predictions(temp.root,data,now+2.,true).at(iss).pending_withdrawal&&
          events(temp.root)==3&&store.read(temp.root,data,now+2.,true).empty()&&
          store.read(temp.root,second,now+2.,true).contains(iss),"Withdrawal leaked or was committed twice");
}
void checked_disk_precedence() {
    Temp temp;
    const auto data=station();
    const auto parent=data.tracking_orbit(iss);
    const double now=parent.epoch_utc()+day;
    ObservedOrbit fit{Orbit::from_observed_elements(iss,parent.epoch_utc(),parent.mean_elements(),0.),
                      now,437825000.,35.};
    ObservationExchange session;
    ObservedStore store;
    session.publish(data,iss,fit);
    fit.verified=now+1.;
    store.save(temp.root,data,{{iss,fit}},now+1.);
    const auto before=session.checked_predictions(temp.root,data,now+2.,false).at(iss);
    check(!before.pending_orbit&&before.validated_utc==fit.verified&&session.owns(data,iss,now),
          "Review modified a live entry or offered to roll back a newer disk fit");
    const auto after=session.checked_predictions(temp.root,data,now+2.,true).at(iss);
    check(!after.pending_orbit&&!session.owns(data,iss,now)&&events(temp.root)==1,
          "Save duplicated a newer confirmation or left a stale local shadow");
    fit.verified=now+3.;
    session.publish(data,iss,fit);
    session.reject(data,iss,fit.verified,false);
    check(session.checked_predictions(temp.root,data,now+4.,true).empty()&&events(temp.root)==1,
          "A local clock reset was written as an orbit withdrawal");
    fit.verified=now+5.;
    session.publish(data,iss,fit);
    store.reject(temp.root,data,iss,fit.verified,now+5.);
    check(session.checked_predictions(temp.root,data,now+6.,true).empty()&&events(temp.root)==2&&
          !session.owns(data,iss,fit.verified),"A disk rejection was ignored or duplicated");
    fit.verified=now+7.;
    session.publish(data,iss,fit);
    check(session.checked_predictions(temp.root,data,now+8.,true).at(iss).pending_orbit&&
          store.read(temp.root,data,now+8.,true).at(iss).verified==fit.verified&&events(temp.root)==3,
          "An obsolete rejection blocked an independently checked revision");
}
void scope_and_expiry() {
    const auto data=station();
    const auto parent=data.tracking_orbit(iss);
    const double now=parent.epoch_utc()+day;
    const auto fit=ObservedOrbit{Orbit::from_observed_elements(iss,parent.epoch_utc(),
        parent.mean_elements(),0.),now,437825000.,35.};
    ObservationExchange session;
    const auto read=[&](const Predictions& p,double utc) {
        Models models,seeds;
        session.overlay(p,utc,models,seeds);
        return std::pair{models.contains(iss),seeds.contains(iss)};
    };
    session.publish(data,iss,{parent,now,fit.reference_hz,fit.bias_hz});
    session.publish(data,iss,{fit.orbit,now,123.,fit.bias_hz});
    session.publish(data,iss,{fit.orbit,now,fit.reference_hz,1.e7});
    check(!session.last_receiver()&&read(data,now)==std::pair{false,false},"Ineligible publication");
    session.publish(data,iss,fit);
    const auto viewer=session.last_receiver();
    check(viewer&&viewer->site==data.site&&viewer->radius==data.radius_miles&&viewer->tag==data.receiver_tag,
          "Viewer binding lost producer identity");
    check(read(data,now)==std::pair{true,true},"Missing verified model");
    check(read(data,now-1.)==std::pair{false,false},"Future fit");
    check(read(data,now+2*day)==std::pair{false,true},"Expired fit promoted or seed discarded");
    check(read(data,now+seed_horizon(iss)+1.)==std::pair{false,false},"Stale acquisition hint");
    for(int i=0;i<4;++i) {
        auto changed=data;
        if(i==0)++changed.receiver_tag;
        if(i==1)changed.site->latitude_deg+=1.e-9;
        if(i==2)changed.radius_miles=0;
        if(i==3) {
            auto gp=parent.gp();gp.mean_anomaly_deg+=1.e-9;
            changed.elements.at(iss).precise=gp;
        }
        check(read(changed,now)==std::pair{false,false},"Mismatched fit scope");
    }
    session.reject(data,iss,now);
    session.publish(data,iss,fit);
    check(read(data,now)==std::pair{false,false},"Rejected orbit returned");
    auto newer=fit;
    newer.verified=now+1.;
    session.publish(data,iss,newer);
    session.persisted(data,iss,now);
    check(read(data,now+1.)==std::pair{true,true},"Old save erased a newer orbit");
    session.persisted(data,iss,now+1.);
    check(read(data,now+1.)==std::pair{false,false},"Saved orbit masked disk withdrawal");
    newer.verified=now+2.;
    session.publish(data,iss,newer);
    newer.verified=now+3.;
    session.superseded(data,{{iss,newer}});
    check(read(data,now+3.)==std::pair{false,false},"New disk observation left an older session shadow");
}
void shared_confidence() {
    Temp temp;
    const auto data=station();
    const auto parent=data.tracking_orbit(iss);
    const auto epoch=parent.epoch_utc();
    const ObservedOrbit fit{Orbit::from_observed_elements(iss,epoch,parent.mean_elements(),0.),
                            epoch+8*day,437800000.,0.,8*day,2.};
    const auto after=fit.verified+observed_lifetime(iss)+1.;
    const auto expiry=observed_expiry(iss,fit);
    check(expiry>after,"Stable independent checks did not extend the active orbit");
    auto session=std::make_shared<ObservationExchange>();
    session->publish(data,iss,fit);
    PassiveSurvey survey;
    survey.exchange(session);
    const std::map<int,Orbit> parents{{iss,parent}};
    auto active=parents;
    survey.schedule(temp.root,data,parents,active,after,false,true);
    check(!active.at(iss).published()&&survey.receive_orbit(iss,after)&&fs::is_empty(temp.root),
          "Passive survey lost a still-usable shared orbit or saved without consent");
    // Legacy releases the radio and drops the current dwell on the way
    // to Files. Explicit export must recover the checked session fit.
    survey.reset();
    survey.schedule(temp.root,data,parents,active,after,false,true);
    check(fs::is_empty(temp.root)&&!survey.export_checked(temp.root,data,after).empty(),
          "Could not export shared checks after leaving the operating view");
    ObservedStore store;
    const auto saved=store.read(temp.root,data,after,true);
    check(saved.contains(iss)&&saved.at(iss).tested_span_seconds==fit.tested_span_seconds&&
          saved.at(iss).tested_error_hz==fit.tested_error_hz&&observed_expiry(iss,saved.at(iss))==expiry,
          "Survey export changed the shared orbit confidence");
    survey.schedule(temp.root,data,parents,active,expiry,false,true);
    check(active.at(iss).published()&&!survey.receive_orbit(iss,expiry),
          "Passive survey retained a shared orbit beyond its derived expiry");
}
void direct_phases() {
    constexpr int id=44909;
    auto data=station();
    const auto parent=data.tracking_orbit(id);
    const std::map<int,Orbit> parents{{id,parent}};
    auto active=parents;
    auto session=std::make_shared<ObservationExchange>();
    PassiveSurvey first,second;
    first.exchange(session);
    second.exchange(session);
    const double now=parent.epoch_utc()+day;
    const Adjustment phase{2.5,.0000004,now};
    session->publish_phase(data,iss,phase);
    std::map<int,Adjustment> view;
    session->overlay_phases(data,now,view);
    check(view.empty(),"Auxiliary signal promoted to direct beacon correction");
    first.phase_result(data,id,phase);
    auto owner=data;
    owner.finish_validation(id,phase);
    session->discard_phases(owner);
    session->overlay_phases(data,now,view);
    check(view.empty(),"Reset of an unsaved direct phase resurrected it from the exchange");
    first.phase_result(data,id,phase);
    Temp temp;
    tunnel::Mission receiver;
    receiver.station(*data.site);
    receiver.receiver(data.receiver_tag);
    receiver.exchange(session);
    receiver.reload(temp.root,now);
    check(receiver.correction(id,now)==phase && fs::is_empty(temp.root),
          "Tunnel missed in-memory beacon phase or wrote to disk");
    second.schedule({},data,parents,active,now,false);
    check(second.phases(data).at(id)==phase&&second.reception(data,parent,now).second==phase&&
          data.adjustments.empty()&&data.validations.empty(),"Shared phase absent or copied into local training");
    auto other=data;
    ++other.receiver_tag;
    second.schedule({},other,parents,active,now,false);
    check(second.phases(other).empty(),"Phase leaked to different receiver");
    second.schedule({},data,parents,active,now+Adjustment::lifetime,false);
    check(second.phases(data).empty(),"Expired phase used for scheduling");
    second.schedule({},data,parents,active,now,false);
    second.phase_result(data,id,std::nullopt);
    first.schedule({},data,parents,active,now,false);
    receiver.reload(temp.root,now+1.,false);
    check(first.phases(data).empty() && !receiver.correction(id,now+1.),
          "Rejected shared phase remained in memory");
    const Adjustment renewed{2.4,phase.rate,now+1.};
    first.phase_result(data,id,renewed);
    auto saved=data;
    saved.adjustments[id]=renewed;
    first.persisted_phases(saved);
    second.schedule({},saved,parents,active,now+1.,false);
    check(second.phases(saved).at(id)==renewed,"Confirmed disk phase was hidden");
    second.schedule({},data,parents,active,now+1.,false);
    check(second.phases(data).empty(),"Withdrawn disk phase masked by session");
}
void tunnel_phase_retirement() {
    constexpr int id=44909;
    auto data=station();
    data.radius_miles=0;
    const auto parent=data.tracking_orbit(id);
    const double initial=parent.epoch_utc()+day;
    const Adjustment truth{6.,0.,initial};
    const auto passes=predict_passes(parent,*data.site,initial,4.*day,{},12.);
    for(bool written:{false,true}) {
        Temp temp;
        auto session=std::make_shared<ObservationExchange>();
        tunnel::Mission producer;
        producer.exchange(session);
        producer.station(*data.site);
        producer.radius_miles(data.radius_miles);
        producer.receiver(data.receiver_tag);
        producer.reload(temp.root,initial);
        // At an exact site four passes can validate timing before there
        // are enough independent passes to fit new elements.
        check(passes.size()>=4,"Insufficient CW passes");
        for(const auto& pass:std::span(passes).first(4)) {
            for(int j=-25;j<=20;++j) {
                const double t=pass.peak_utc+j*5.;
                const auto p=adjusted_position(parent,t,*data.site,truth);
                check(p&&p->elevation_deg>0.,"Missing synthetic CW arc");
                const double rf=435605000.*(1.-p->range_rate_km_s/light)+42.;
                producer.observe({"rs-44-cw",t,rf,{},{}});
            }
            producer.finish_learning();
        }
        const double now=passes[3].end_utc+1.;
        const auto fit=producer.correction(id,now);
        check(fit&&producer.tracking_orbit(id,now)->published(),"Tunnel phase fixture did not converge");
        PassiveSurvey survey;
        survey.exchange(session);
        const std::map<int,Orbit> parents{{id,parent}};
        auto active=parents;
        survey.schedule({},data,parents,active,now,false);
        check(survey.phases(data).at(id)==fit,"Tunnel phase was not shared");
        if(written) {
            auto saved=data;
            saved.adjustments[id]=*fit;
            survey.persisted_phases(saved);
        } else survey.phase_result(data,id,{});
        producer.reload(temp.root,now+1.,false);
        check(!producer.correction(id,now+1.),"Tunnel retained a withdrawn local phase");
        producer.save_learning(temp.root,now+2.);
        check(!load_latest(temp.root).adjustments.contains(id),"Stale phase was re-saved");
    }
}
void from_survey_to_tunnel() {
    Temp temp;
    auto data=station();
    const auto parent=data.tracking_orbit(iss);
    const double epoch=parent.epoch_utc();
    const auto modes=catalog();
    const auto found=std::ranges::find(modes,iss,&Mode::norad);
    check(found!=modes.end(),"Missing ISS survey mode");
    const std::array allowed{std::size_t(found-modes.begin())};
    const std::map<int,Orbit> parents{{iss,parent}};
    auto operating=parents;
    auto session=std::make_shared<ObservationExchange>();
    PassiveSurvey survey;
    survey.exchange(session);
    // Revalidate a prior numerical fit against independent passing FM
    // centers without receiving any packet or importing packet content.
    const auto checked=Orbit::from_observed_elements(iss,epoch,parent.mean_elements(),0.);
    constexpr double reference=437800000.;
    session->publish(data,iss,{checked,epoch,reference,0.});
    survey.schedule(temp.root,data,parents,operating,epoch,false,true);
    check(!operating.at(iss).published(),"Session fit was not used for survey");
    double validated=0.;
    for(const auto& pass:predict_passes(checked,*data.site,epoch+3600.,day*1.85,{},5.)) {
        if(pass.peak_elevation_deg<10.)continue;
        for(double t=pass.start_utc;t<=pass.end_utc;t+=1.) {
            const auto w=survey.step(data,parents,*data.site,allowed,t,5.,data.receiver_tag);
            if(!w||w->reference_hz!=reference||w->probe!=CenterProbe::fm)continue;
            const auto rf=reference*(1.-checked.at(t,*data.site)->range_rate_km_s/light);
            Detection hit{Detection::power,t,rf-w->plan.rx_dial_hz,25.};
            hit.center_probe=CenterProbe::fm;
            survey.observe({w->index,w->plan.rx_dial_hz,hit,{}},t);
        }
        survey.finish(data);
        Models active,seeds;
        session->overlay(data,pass.end_utc,active,seeds);
        if(active.contains(iss)&&active.at(iss).verified>epoch) {
            validated=active.at(iss).verified;
            break;
        }
    }
    check(validated>epoch,"Independent passive survey confirmation did not renew a shared model");
    // At this instant the original fit is too old to authorize a pass.
    const double after=epoch+observed_lifetime(iss)+1.;
    tunnel::Mission reader;
    reader.exchange(session);
    reader.station(*data.site);
    reader.receiver(data.receiver_tag);
    reader.reload(temp.root,after,true);
    check(!reader.tracking_orbit(iss,after)->published()&&reader.forecast("iss-vhf",after).observed,
          "Passive renewal did not reach Tunnel");
    session->reject(data,iss,validated);
    reader.reload(temp.root,after,true);
    check(reader.tracking_orbit(iss,after)->published()&&fs::is_empty(temp.root),
          "Rejected renewal remained operational or left an automatic file");
}
void from_tunnel_to_survey() {
    Temp temp;
    const auto data=station();
    const auto parent=data.tracking_orbit(iss);
    auto actual=parent.gp();
    actual.mean_anomaly_deg=std::fmod(actual.mean_anomaly_deg+4.*actual.revs_per_day*360./day,360.);
    const Orbit truth(actual);
    auto session=std::make_shared<ObservationExchange>();
    tunnel::Mission mission;
    mission.exchange(session);
    mission.station(*data.site);
    mission.receiver(data.receiver_tag);
    const auto initial=parent.epoch_utc()+35.*day;
    mission.reload(temp.root,initial,true);
    check(mission.orbit(iss)->gp()==parent.gp(),"Different published parents");
    PassiveSurvey survey;
    survey.exchange(session);
    const std::map<int,Orbit> parents{{iss,parent}};
    auto operating=parents;
    unsigned count=0;
    double now=initial,last_peak=0.;
    for(unsigned d=0;d<12&&operating.at(iss).published();++d) {
        for(const auto& pass:predict_passes(parent,*data.site,initial+d*day,day,{},5.)) {
            if(pass.peak_elevation_deg<12.||pass.peak_utc-last_peak<.7*parent.period_seconds())continue;
            last_peak=pass.peak_utc;
            ++count;
            double dial=0;
            const double end=std::min(pass.end_utc-20.,pass.peak_utc+110.);
            for(double t=std::max(pass.start_utc+20.,pass.peak_utc-110.);t<=end;t+=5.) {
                const double rf=437825000.*(1.-truth.at(t,*data.site)->range_rate_km_s/light)+35.;
                if(rf-dial<400.||rf-dial>2600.)dial=std::round(rf-1700.);
                mission.observe({"iss-uhf",t,rf,rf-dial,-12.});
                mission.poll_learning();
            }
            mission.finish_learning();
            now=pass.end_utc+1.;
            survey.schedule(temp.root,data,parents,operating,now,false,true);
            if(count<5)check(operating.at(iss).published(),"Training-only result crossed modem boundary");
            if(!operating.at(iss).published())break;
        }
    }
    const auto checked=*mission.tracking_orbit(iss,now);
    check(!checked.published()&&checked.gp()==operating.at(iss).gp(),"Tunnel did not share checked full-precision ISS orbit");
    check(fs::is_empty(temp.root),"Session sharing wrote files without consent");
    const auto check_scope_changes=[&] {
        for(int i=0;i<5;++i) {
            auto other=data;
            if(i==0)other.receiver_tag=0;
            if(i==1)++other.receiver_tag;
            if(i==2)other.site->altitude_m+=.01;
            if(i==3)other.radius_miles=10;
            if(i==4) {
                auto gp=parent.gp();
                gp.mean_anomaly_deg+=.001;
                other.elements.at(iss)=parse_gp_kvn(gp_kvn(gp)).at(iss);
            }
            std::map<int,Orbit> current{{iss,other.tracking_orbit(iss)}};
            survey.schedule(temp.root,other,current,operating,now,false,true);
            check(operating.at(iss).published()&&!survey.receive_orbit(iss,now),
                  "A changed binding retained another station's local fit");
            survey.schedule(temp.root,data,parents,operating,now,false,true);
            check(!operating.at(iss).published()&&operating.at(iss).gp()==checked.gp(),
                  "Returning to the original scope lost its checked result");
        }
    };
    check_scope_changes();

    // A second modem can explicitly save this result. Once committed even
    // the original producer must follow the files on removal or rollback.
    check(!survey.export_checked(temp.root,data,now).empty(),"Survey could not save a shared observation");
    check_scope_changes();
    tunnel::Mission fresh;
    fresh.station(*data.site);
    fresh.receiver(data.receiver_tag);
    fresh.reload(temp.root,now+1.,true);
    check(fresh.tracking_orbit(iss,now+1.)->gp()==checked.gp(),"Tunnel failed to reload survey export");
    fs::remove_all(temp.root/"observed");
    mission.reload(temp.root,now+2.,true);
    survey.schedule(temp.root,data,parents,operating,now+2.,false,true);
    check(mission.tracking_orbit(iss,now+2.)->published()&&operating.at(iss).published(),
          "Observation withdrawal was masked by session state");
}
void renew_sonate_packets() {
    constexpr int id=59112;
    constexpr double reference=145825000.,bias=35.;
    auto data=station();
    data.elements.erase(iss);
    const auto parent=data.tracking_orbit(id);
    const double epoch=parent.epoch_utc();
    const auto checked=Orbit::from_observed_elements(id,epoch,parent.mean_elements(),0.);
    const auto modes=catalog();
    const std::array allowed{std::size_t(std::ranges::find(modes,id,&Mode::norad)-modes.begin())};
    const std::map<int,Orbit> parents{{id,parent}};
    auto operating=parents;
    auto session=std::make_shared<ObservationExchange>();
    PassiveSurvey survey;
    survey.exchange(session);
    session->publish(data,id,{checked,epoch,reference,bias,6.*day,2.});
    survey.schedule({},data,parents,operating,epoch,false,true);
    check(!operating.at(id).published(),"Packet renewal fixture did not import its checked orbit");
    // One strong foreign pass, followed by four genuinely sparse passes.
    // There is no ISS record and every sample uses the actual survey dial.
    unsigned complete=0;
    for(unsigned d=0;d<5;++d) {
        for(const auto& pass:predict_passes(checked,*data.site,epoch+3600.+d*day,day,{},5.)) {
            if(pass.end_utc-pass.start_utc<270.)continue;
            unsigned bursts=0;
            double last=0.;
            bool tuned=false;
            for(double t=pass.start_utc;t<=pass.end_utc;t+=1.) {
                const auto w=survey.step(data,parents,*data.site,allowed,t,5.,data.receiver_tag);
                const bool ready=tuned;
                tuned=w&&w->reference_hz==reference&&w->probe==CenterProbe::fm;
                if(!ready||!tuned||t-last<(complete?60.:5.)||(complete&&bursts==3))continue;
                const double rf=reference*(1.-checked.at(t,*data.site)->range_rate_km_s/light)+
                                bias+(complete?0.:90.);
                const double audio=rf-w->plan.rx_dial_hz;
                if(audio<180.||audio>3150.)continue;
                Detection hit{Detection::power,t,audio,25.};
                hit.center_probe=CenterProbe::fm;
                survey.observe({w->index,w->plan.rx_dial_hz,hit,{}},t);
                ++bursts;
                last=t;
            }
            survey.finish(data);
            Models active,seeds;
            session->overlay(data,pass.end_utc,active,seeds);
            check(active.contains(id)&&active.at(id).orbit.gp()==checked.gp()&&
                  active.at(id).bias_hz==bias,"Packet evidence withdrew or displaced the frozen orbit");
            if(!complete)check(bursts>=6,"Foreign packet control too short");
            if(bursts>=3)++complete;
            if(complete<5)check(active.at(id).verified==epoch,"A foreign or incomplete pass renewed SONATE");
            else {
                check(active.at(id).verified>epoch,"Four sparse packet arcs did not renew SONATE");
                return;
            }
        }
    }
    check(false,"Insufficient independent packet passes for renewal");
}
void from_sonate_survey_to_tunnel(PassiveSource source,bool sparse=false) {
    constexpr int sonate=59112;
    constexpr double beacon=145840000.;
    const bool cw=source==PassiveSource::cw;
    const double reference=cw?beacon:145825000.,bias=cw?35.:-55.;
    Temp temp;
    auto data=station();
    const auto parent=data.tracking_orbit(sonate);
    const double epoch=parent.epoch_utc();
    const auto modes=catalog();
    const auto found=std::ranges::find(modes,sonate,&Mode::norad);
    check(found!=modes.end()&&found->beacon_hz==beacon&&found->beacon_only&&
          follow_beacon_hz(*found,30.)==beacon,"Missing dedicated SONATE-2 CW beacon");
    check(observed_reference(sonate,beacon)&&observed_reference(sonate,145825000.),
          "Tunnel and Legacy do not recognize separate SONATE-2 references");
    const std::array allowed{std::size_t(found-modes.begin())};
    std::map<int,Orbit> parents{{sonate,parent},{43803,data.tracking_orbit(43803)}};
    if(sparse)data.elements.erase(iss);
    else parents.emplace(iss,data.tracking_orbit(iss));
    auto operating=parents;
    auto session=std::make_shared<ObservationExchange>();
    PassiveSurvey survey;
    survey.exchange(session);
    auto actual=parent.gp();
    actual.mean_anomaly_deg=std::fmod(actual.mean_anomaly_deg+
        (sparse?1.5:4.)*actual.revs_per_day*360./day,360.);
    const Orbit truth(actual);
    const double initial=epoch+3600.;
    double now=initial,last_peak=0.;
    unsigned count=0;
    std::set<double> visited;
    for(unsigned d=0;d<12&&operating.at(sonate).published();++d) {
        for(const auto& pass:predict_passes(parent,*data.site,initial+d*day,day,{},5.)) {
            if(pass.peak_elevation_deg<12.||
               pass.peak_utc-last_peak<.7*parent.period_seconds())continue;
            last_peak=pass.peak_utc;
            ++count;
            double last_packet=0.;
            bool tuned=false;
            for(double t=std::max(pass.start_utc+20.,pass.peak_utc-110.);
                t<=std::min(pass.end_utc-20.,pass.peak_utc+110.);t+=1.) {
                const auto window=survey.step(data,parents,*data.site,allowed,t,5.,data.receiver_tag);
                if(!window)continue;
                visited.insert(window->reference_hz);
                const bool ready=tuned;
                tuned=window->source==source&&window->reference_hz==reference;
                if(!tuned||(sparse&&(!ready||t-last_packet<35.)))continue;
                const auto position=truth.at(t,*data.site);
                if(!position)continue;
                const double rf=reference*(1.-position->range_rate_km_s/light)+bias;
                Detection hit{Detection::power,t,rf-window->plan.rx_dial_hz,25.};
                if(!cw)hit.center_probe=CenterProbe::fm;
                last_packet=t;
                survey.observe({window->index,window->plan.rx_dial_hz,hit,{}},t);
            }
            survey.finish(data);
            now=pass.end_utc+1.;
            survey.schedule(temp.root,data,parents,operating,now,false,true);
            if(!operating.at(sonate).published())break;
        }
    }
    const auto checked=operating.at(sonate);
    check(count>=5&&!checked.published()&&checked.gp()!=parent.gp(),
          "Legacy survey did not independently check a SONATE-2 orbit");
    check(visited.contains(beacon)&&visited.contains(145825000.),
          "Legacy survey did not keep SONATE-2 CW and packet references separate");
    check(fs::is_empty(temp.root),"Session sharing wrote files without user consent");
    tunnel::Mission reader;
    reader.exchange(session);
    reader.station(*data.site);
    reader.receiver(data.receiver_tag);
    reader.reload(temp.root,now,true);
    const auto active=reader.tracking_orbit(sonate,now);
    check(active&&!active->published()&&active->gp()==checked.gp(),
          "Tunnel did not use Legacy's checked SONATE-2 orbit");
    check(std::abs(reader.receive_bias(cw?"sonate-cw":"sonate-2",now)-bias)<10.&&
          reader.receive_bias(cw?"sonate-2":"sonate-cw",now)==0.,
          "A receiver offset crossed SONATE-2 frequencies");
    // Score Doppler on a future pass that supplied no observations. A
    // changed file or a good fit to the training arcs alone is insufficient.
    double raw_error=0.,checked_error=0.;
    for(const auto& pass:predict_passes(truth,*data.site,now+1800.,day,{},5.)) {
        if(pass.peak_elevation_deg<12.)continue;
        for(double t=pass.peak_utc-60.;t<=pass.peak_utc+60.;t+=5.) {
            const double rate=truth.at(t,*data.site).value().range_rate_km_s;
            raw_error+=std::abs(parent.at(t,*data.site).value().range_rate_km_s-rate);
            checked_error+=std::abs(active->at(t,*data.site).value().range_rate_km_s-rate);
        }
        break;
    }
    check(checked_error<raw_error,"SONATE-2 validation did not improve next-pass Doppler");
    check(!survey.export_checked(temp.root,data,now).empty(),
          "Legacy could not save the checked SONATE-2 orbit");
    tunnel::Mission fresh;
    fresh.station(*data.site);
    fresh.receiver(data.receiver_tag);
    fresh.reload(temp.root,now+1.,true);
    const auto on_disk=fresh.tracking_orbit(sonate,now+1.);
    check(on_disk&&!on_disk->published()&&on_disk->gp()==checked.gp(),
          "Tunnel failed to reload Legacy's checked SONATE-2 orbit");
    const auto observations=data.observations.find(sonate);
    check(cw?(observations!=data.observations.end()&&!observations->second.empty()&&
             std::ranges::all_of(observations->second,[&](const BeaconSample& s){return s.beacon_hz==beacon;})):
             observations==data.observations.end(),"Incorrect SONATE-2 direct CW fit history");
}
}
int main() {
    scope_and_expiry();checked_predictions();checked_disk_precedence();shared_confidence();
    direct_phases();tunnel_phase_retirement();from_tunnel_to_survey();from_survey_to_tunnel();
    from_sonate_survey_to_tunnel(PassiveSource::cw);
    from_sonate_survey_to_tunnel(PassiveSource::fm);
    from_sonate_survey_to_tunnel(PassiveSource::fm,true);
    renew_sonate_packets();
}
