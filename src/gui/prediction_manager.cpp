#include "prediction_manager.hpp"
#include "datapump/satellite/observation_exchange.hpp"
#include "datapump/satellite/orbit_error.hpp"
#include "datapump/tunnel/mission.hpp"
#include <iomanip>
#include <sstream>

namespace datapump::gui {
namespace {
using namespace satellite;

std::string stamp(double utc) {
    using namespace std::chrono;
    if(!(utc>0&&utc<253402300800.))return "-";
    const sys_seconds t{seconds{static_cast<long long>(utc)}};
    const auto day=floor<days>(t);
    const year_month_day date{day};
    const hh_mm_ss clock{t-day};
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out<<std::setfill('0')<<int(date.year())<<'-'<<std::setw(2)<<unsigned(date.month())
       <<'-'<<std::setw(2)<<unsigned(date.day())<<' '<<std::setw(2)<<clock.hours().count()
       <<':'<<std::setw(2)<<clock.minutes().count();
    return out.str();
}

double parent_error(const Orbit& orbit,double utc) {
    const auto age=utc-orbit.epoch_utc();
    // Apply the conservative short-lived fallback to ISS and the packet /
    // FM repeater spacecraft. Do not attribute a publication's uncertainty
    // to a locally fitted orbit.
    const int id=orbit.norad();
    if(id==25544||id==59112||id==101098||id==101101) {
        const double days=std::abs(age)/86400.;
        return 1.+std::max(drift_curvature(id)*days*days,orbit.disagreement_km_day()*days);
    }
    return forecast_displacement(orbit,age).km;
}

void describe(PredictionReport& report,const Predictions& disk,const PredictionPlan& plan,
              PredictionReview tunnel,PredictionReview checked,double utc) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out<<"NORAD   Satellite       Epoch UTC         Elements   Source    Est km   Beacons   Tunnel    Validated UTC     Unsaved";
    static const auto published=builtin_elements();
    const auto modes=catalog();
    unsigned pending=0;
    for(const auto& [id,e]:plan.accepted.elements) {
        // Never display imported free text or receiver identifiers.
        const auto mode=std::ranges::find(modes,id,&Mode::norad);
        const auto name=id==59112?"SONATE-2":id==101098?"AO-129":id==7530?"AO-7 A/B":
                        id==25544?"ISS":mode!=modes.end()?mode->name:std::string_view{};
        const auto orbit=plan.accepted.tracking_orbit(id);
        const bool changed=!disk.elements.contains(id)||disk.elements.at(id)!=e;
        const auto initial=published.find(id);
        const auto source=changed?"Unsaved":initial!=published.end()&&e==initial->second?"Built-in":"Saved";
        const auto& d=plan.direct.at(id);
        const auto& t=tunnel[id];
        const auto& c=checked[id];
        const auto validated=std::max({d.validated_utc,t.validated_utc,c.validated_utc});
        std::string edits;
        const auto add=[&](const char* kind) {if(!edits.empty())edits+=", ";edits+=kind;};
        if(changed)add("import");
        if(d.pending_samples)add(d.samples?"beacons":"reset");
        if(t.pending_samples)add("Tunnel RX");
        if(d.pending_phase||t.pending_phase)add("phase");
        if(c.pending_orbit||t.pending_orbit)add("orbit");
        if(d.pending_withdrawal||t.pending_withdrawal||c.pending_withdrawal)add("retire");
        if(!edits.empty())++pending;
        const auto count=[](const PredictionEvidence& r) {
            return std::to_string(r.samples)+"/"+std::to_string(r.passes);
        };
        // Keep distinct measurement histories separate when both exist.
        out<<'\n'<<std::left<<std::setw(8)<<id<<std::setw(16)<<name<<stamp(orbit.epoch_utc())
           <<(e.precise?"  GP + TLE   ":"  TLE        ")<<std::setw(9)<<source
           <<std::right<<std::setw(7)<<std::fixed<<std::setprecision(1)<<parent_error(orbit,utc)
           <<"   "<<std::left<<std::setw(10)<<count(d)<<std::setw(10)<<count(t)<<std::setw(18)<<stamp(validated)
           <<(edits.empty()?"-":edits);
    }
    report.table=out.str();
    report.status="Matrix · Legacy · Tunnel    ";
    if(pending) {
        report.status+="Unsaved changes for "+std::to_string(pending)+(pending==1?" satellite":" satellites");
        if(plan.station)report.status+=" · station changed";
    } else if(plan.station)report.status+="Unsaved station change";
    else if(plan.deferred)report.status+="Some edits are not eligible for saving.";
    else report.status+="No pending changes for this station.";
    if(plan.deferred)report.status+="\nCheck unapplied Legacy edits and the original station, receiver and orbit.";
}
} // namespace

PredictionReport manage_predictions(PredictionDraft editor, PredictionDraft legacy, tunnel::Mission* packet,
                                    ObservationExchange& exchange,double utc,bool save) {
    PredictionReport report;
    if(!packet) {
        report.status=report.receipt="Waiting for Satellite Tunnel to release its receiver.";
        return report;
    }
    bool wrote=false;
    try {
        const auto root=prediction_directory();
        auto disk=load_latest(root);
        auto plan=plan_predictions(disk,editor,legacy,exchange,utc);
        if(save) {
            // Install publications first. A failed publication must not
            // authorize any of its dependent observations.
            wrote=commit_predictions(root,plan,disk,editor,legacy,exchange,utc);
            std::string problems;
            try {
                wrote=packet->save_predictions(root,utc,plan.accepted)||wrote;
            } catch(const std::exception& e) {problems=std::string("Tunnel · ")+e.what();}
            try {
                const auto saved=exchange.checked_predictions(root,plan.accepted,utc,true);
                for(const auto& [id,row]:saved)wrote|=row.pending_orbit||row.pending_withdrawal;
            } catch(const std::exception& e) {
                if(!problems.empty())problems+='\n';
                problems+=std::string("Checked orbits · ")+e.what();
            }
            report.receipt=problems.empty()?(wrote?"Saved predictions.":"No new predictions to save."):
                "Save incomplete · "+problems;
            if(problems.empty()&&plan.deferred)
                report.receipt=wrote?"Saved eligible changes. Other edits deferred.":"No eligible changes. Check deferred edits.";
            disk=load_latest(root);
            plan=plan_predictions(disk,editor,legacy,exchange,utc);
        }
        describe(report,disk,plan,packet->prediction_review(utc,&plan.accepted),exchange.checked_predictions(root,plan.accepted,utc,false),utc);
    } catch(const std::exception& e) {
        report.status=std::string(save?"Save incomplete · ":"Review unavailable · ")+e.what();
        if(save)report.receipt=report.status;
    }
    return report;
}
} // namespace datapump::gui
