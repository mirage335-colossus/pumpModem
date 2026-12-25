#include "orbit_export.hpp"
#include "datapump/satellite/gp.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace datapump::gui::recovery_ui {
namespace {
bool checked(const ColdTrack& fit,unsigned target) {
    const auto& p=fit.progress();
    return fit.best()&&p.checked&&p.checks&&p.verified_utc>0&&!p.conflicts&&
           (p.checked_mask&fit.mask(target));
}
bool catalog_number(int id) {
    return std::ranges::find(satellite::catalog(),id,&satellite::Mode::norad)!=satellite::catalog().end();
}
}

void append_checked(std::vector<CheckedOrbit>& out,const Acquisition& a,std::span<const unsigned> targets) {
    const auto& joint=a.preferred();
    const auto relation=a.relation();
    bool emitted_joint=false;
    for(auto target:targets) {
        if(!joint.mask(target))continue;
        const auto* single=a.independent(target);
        // Do not collapse separate A/B tracks into one catalog object.
        // Use the shared fit once when it is the only checked solution
        // or the independent cross-checks support a common orbit.
        const ColdTrack* track=nullptr;
        if(single&&relation!=Relation::compatible&&checked(*single,target))track=single;
        else if(relation!=Relation::different&&checked(joint,target)&&!emitted_joint)track=&joint;
        if(!track)continue;
        emitted_joint|=track==&joint;
        const auto& p=track->progress();
        out.push_back({target,track->best()->orbit,p.verified_utc,p.training_rms,p.worst_hz,
                       p.checks,track==single});
        if(p.next&&p.next->peak_utc>=p.verified_utc) {
            if(const auto hz=track->aim(target,p.next->peak_utc)) {
                out.back().peak_utc=p.next->peak_utc;
                out.back().peak_hz=*hz;
            }
        }
    }
}

bool CheckedOrbit::current(double utc) const {
    return target<satellite::catalog().size()&&checks&&verified_utc>0&&
           utc>=verified_utc&&utc-verified_utc<=28.*86400.;
}

bool local_number_available(int number,std::span<const ExportChoice> choices,std::string_view key) {
    return number>0&&number<=99999&&!catalog_number(number)&&
        std::ranges::none_of(choices,[&](const auto& c){return c.key!=key&&c.suggested_number==number;});
}

std::vector<ExportChoice> export_choices(std::span<const DiscoveryOrbit> found,
        std::span<const CheckedOrbit> tracks,bool simulation,double utc) {
    std::vector<ExportChoice> result;
    // Separate the usual simulation, discovery and named-search slots.
    // No range is guaranteed free in someone else's catalog.
    const int base=simulation?95000:90000;
    auto add=[&](ExportChoice c) {
        for(int n=0;n<5000;++n) {
            if(local_number_available(c.suggested_number,result,c.key)) {
                result.push_back(std::move(c));return;
            }
            c.suggested_number=base+(c.suggested_number-base+1)%5000;
        }
    };
    for(const auto& f:found)if(verified_discovery(f,utc)) {
        const auto id=std::to_string(f.id);
        add({"unknown-"+id,"UNKNOWN "+id+(f.ft8?" FT8":" FT4"),f.orbit,
             f.verified_utc,f.rms_hz,f.worst_hz,f.reference_hz,f.checks,base+f.id%4000,false});
    }
    for(const auto& t:tracks) {
        if(!t.current(utc))continue;
        const auto& m=satellite::catalog()[t.target];
        const auto key=t.separate?"mode-"+std::to_string(t.target):"fit-"+std::to_string(m.norad);
        add({key,std::string(m.name),t.orbit,t.verified_utc,t.rms_hz,t.worst_hz,m.downlink_hz,
             t.checks,base+4000+int(t.target),t.separate});
    }
    return result;
}

TleFile::TleFile(const satellite::Orbit& orbit,int number,bool simulation,std::string_view label)
    :number_(number),simulation_(simulation) {
    if(catalog_number(number)||label.empty()||label.size()>18||
       label.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 -/")!=label.npos)
        throw std::invalid_argument("Invalid local TLE identifier");
    const auto lines=orbit.tle(number);
    text_=simulation?"SIM ":"LOCAL ";
    text_+=label;
    text_+='\n'+lines.line1+'\n'+lines.line2+'\n';
    auto gp=orbit.gp();
    gp.norad=number;
    precise_text_=satellite::gp_kvn(gp);
}
}
