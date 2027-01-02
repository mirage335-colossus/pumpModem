#include "datapump/satellite/observed.hpp"
#include "datapump/satellite/observation_exchange.hpp"
#include "datapump/satellite/passive_references.hpp"
#include "datapump/satellite/orbital_files.hpp"
#include "datapump/satellite/orbit_error.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <set>
#include <sstream>
#include <stdexcept>

namespace datapump::satellite {
namespace {
namespace fs=std::filesystem;
const double longest_seed=seed_horizon(7530);
constexpr std::size_t max_bytes=32*1024,max_events=2048;

[[noreturn]] void invalid() {throw std::invalid_argument("Invalid local satellite observation");}
} // namespace

bool observed_scope(const Predictions& data) {
    return data.receiver_tag&&data.site&&(data.radius_miles==0||data.radius_miles==5)&&
        std::abs(data.site->latitude_deg)<=90.&&std::abs(data.site->longitude_deg)<=180.&&
        data.site->altitude_m>=-1000.&&data.site->altitude_m<=100000.;
}
bool observed_reference(int id,double hz) {
    return hz>0&&std::ranges::any_of(catalog(),[&](const Mode& mode) {
        if(mode.geostationary()||id!=mode.norad)return false;
        bool found=false;
        visit_references(mode,[&](PassiveSource,double f){found|=f==hz;});
        return found;
    });
}
bool reference_overlap(const Orbit& rival,Site site,double utc,double hz,double rf,Adjustment phase,bool contradicted) {
    const auto p=adjusted_position(rival,utc,site,phase);
    if(!p)return true;
    if(p->elevation_deg<0.)return false;
    // Match the Tunnel co-channel guard. A stale publication can move
    // a rival well outside the normal 1 kHz intercept allowance.
    double radius=contradicted?4000.:1000.;
    if(rival.published()&&phase==Adjustment{}) {
        const double age=std::abs(utc-rival.epoch_utc()),days=age/86400.;
        const double km=std::max(forecast_displacement(rival,age).km,
                                 1.+drift_curvature(rival.norad())*days*days);
        if(km>=50.||spatial_rate_error_km_s(rival,*p,{km,false,true})*hz/299792.458>700.)
            radius=4000.;
    }
    return std::abs(rf-hz*(1.-p->range_rate_km_s/299792.458))<=radius;
}
namespace {
std::string stamp(double utc) {
    using namespace std::chrono;
    if(!(utc>=0&&utc<253402300800.))invalid();
    const sys_seconds t{seconds{static_cast<long long>(utc)}};
    const auto start=floor<days>(t);
    const year_month_day date{start};
    const hh_mm_ss time{t-start};
    std::ostringstream s;
    s.imbue(std::locale::classic());
    s<<std::setfill('0')<<std::setw(4)<<int(date.year())<<'-'<<std::setw(2)<<unsigned(date.month())
     <<'-'<<std::setw(2)<<unsigned(date.day())<<'-'<<std::setw(2)<<time.hours().count()
     <<'_'<<std::setw(2)<<time.minutes().count();
    return s.str();
}

// The same numerical record is regenerated on read. Unknown fields, changed
// companion data (even sub-TLE changes) and changes of parent all fail closed.
std::string record(const Predictions& data,int id,double verified,const ObservedOrbit* model) {
    if(!data.elements.contains(id))invalid();
    std::ostringstream s;
    s.imbue(std::locale::classic());
    s<<std::setprecision(std::numeric_limits<double>::max_digits10);
    s<<id<<' '<<verified<<' '<<(model?model->reference_hz:0.)<<' '<<(model?model->bias_hz:0.)
     <<' '<<data.site->latitude_deg<<' '<<data.site->longitude_deg<<' '<<data.site->altitude_m
     <<' '<<data.radius_miles<<' '<<data.receiver_tag;
    const auto append=[&](const GeneralPerturbations& gp) {
        if(gp.norad!=id)invalid();
        s<<' '<<gp.epoch_utc<<' '<<gp.inclination_deg<<' '<<gp.node_deg<<' '<<gp.eccentricity
         <<' '<<gp.perigee_deg<<' '<<gp.mean_anomaly_deg<<' '<<gp.revs_per_day<<' '<<gp.bstar
         <<' '<<gp.half_ndot<<' '<<gp.sixth_nddot;
    };
    append(Orbit(data.elements.at(id)).gp());
    if(model) {
        append(model->orbit.gp());
        // Preserve the original context for a fit without later checks.
        // Evidence is local to this exact model and never alters TLE/OMM.
        if(model->tested_span_seconds>0.)
            s<<' '<<model->tested_span_seconds<<' '<<model->tested_error_hz;
    }
    return s.str();
}
OrbitalFiles companions(const std::map<int,ObservedOrbit>& checked) {
    std::map<int,Elements> models;
    for(const auto& [id,fit]:checked) {
        if(fit.orbit.published()||fit.orbit.norad()!=id||!observed_reference(id,fit.reference_hz)||
           !beacon_bias_in_window(id,fit.reference_hz,fit.bias_hz,1000.))invalid();
        auto el=fit.orbit.tle(id);
        el.precise=fit.orbit.gp();
        models.emplace(id,std::move(el));
    }
    return orbital_files(models,false);
}

void write_file(const fs::path& path,const std::string& text) {
    if(text.empty()||text.size()>max_bytes)invalid();
    std::ofstream out(path,std::ios::binary);
    out<<text;
    out.close();
    if(!out)throw std::runtime_error("Could not write local orbit files");
}
std::string read_file(const fs::path& path) {
    if(!fs::is_regular_file(fs::symlink_status(path)))invalid();
    const auto size=fs::file_size(path);
    if(!size||size>max_bytes)invalid();
    std::string text(size,'\0');
    std::ifstream in(path,std::ios::binary);
    if(!in.read(text.data(),static_cast<std::streamsize>(size))||
       in.peek()!=std::char_traits<char>::eof())invalid();
    return text;
}

// A single directory rename commits both exchange formats and their context.
// Exclusive temporary directories also separate simultaneous local writers.
fs::path publish(const fs::path& dir,double utc,const std::string& context,const OrbitalFiles& pair) try {
    if(!local_path(dir))invalid();
    const auto root=dir/"observed";
    const auto base=stamp(utc);
    if(fs::is_symlink(fs::symlink_status(dir))||fs::is_symlink(fs::symlink_status(root)))invalid();
    fs::create_directories(root);
    // The standard local loader accepts a minute stamp and suffix 001–999.
    // Keep the directory and companion stems identical for manual exchange.
    for(unsigned n=1;n<1000;++n) {
        const auto name=base+"-"+std::to_string(1000+n).substr(1);
        const auto final=root/name,stage=root/(".staging-"+name);
        if(fs::exists(fs::symlink_status(final))||!fs::create_directory(stage))continue;
        const auto suffix=pair.tle.empty()?"-reject.txt":"-context.txt";
        try {
#ifndef _WIN32
            fs::permissions(stage,fs::perms::owner_all,fs::perm_options::replace);
#endif
            if(fs::exists(fs::symlink_status(final))) {
                fs::remove(stage);
                continue;
            }
            write_file(stage/(name+suffix),context);
            if(!pair.tle.empty()) {
                write_file(stage/(name+"-TLE.tle"),pair.tle);
                write_file(stage/(name+"-OMM.kvn"),pair.kvn);
            }
            fs::rename(stage,final);
        } catch(...) {
            std::error_code ec;
            fs::remove_all(stage,ec);
            throw;
        }
        return final/(name+(pair.tle.empty()?suffix:"-TLE.tle"));
    }
    throw std::runtime_error("Too many local orbit events in one minute");
} catch(const fs::filesystem_error&) {
    throw std::runtime_error("Could not publish local orbit files");
}

void restore(const fs::path& dir,const std::string& name,const Predictions& data,double utc,double& revisit,
             std::map<int,ObservedOrbit>& accepted,std::map<int,double>& rejected) {
    const auto path=[&](const char* suffix){return dir/(name+suffix);};
    if(!fs::is_directory(fs::symlink_status(dir)))return;
    const bool rejection=fs::exists(fs::symlink_status(path("-reject.txt")));
    const auto text=read_file(path(rejection?"-reject.txt":"-context.txt"));
    if(!text.ends_with('\n')||text.find_first_not_of("0123456789.e+- \n")!=text.npos)invalid();
    std::istringstream rows(text);
    rows.imbue(std::locale::classic());
    std::string line;
    std::set<int> seen;
    std::map<int,ObservedOrbit> checked;
    std::optional<std::pair<int,double>> retired;
    // Consume strictly bounded numeric scope records only. The scope holds
    // the exact unrounded fit, so a stale or missing companion cannot win.
    while(std::getline(rows,line)) {
        std::istringstream in(line);
        in.imbue(std::locale::classic());
        int id;
        double verified,hz,bias;
        if(!(in>>id>>verified>>hz>>bias)||!seen.insert(id).second||seen.size()>catalog().size())invalid();
        if(verified>utc&&verified<revisit)revisit=verified;
        if(rejection) {
            if(seen.size()!=1||!observed_seed_current(id,verified,utc)||record(data,id,verified,nullptr)!=line)invalid();
            retired={{id,verified}};
            continue;
        }
        Site site;
        unsigned radius;
        std::uint64_t tag;
        GeneralPerturbations parent;
        double epoch,bstar,ndot,nddot;
        MeanElements m;
        if(!(in>>site.latitude_deg>>site.longitude_deg>>site.altitude_m>>radius>>tag
             >>parent.epoch_utc>>parent.inclination_deg>>parent.node_deg>>parent.eccentricity
             >>parent.perigee_deg>>parent.mean_anomaly_deg>>parent.revs_per_day>>parent.bstar
             >>parent.half_ndot>>parent.sixth_nddot>>epoch>>m.inclination_deg>>m.node_deg
             >>m.eccentricity>>m.perigee_deg>>m.mean_anomaly_deg>>m.revs_per_day>>bstar>>ndot>>nddot)
           ||ndot!=0||nddot!=0)invalid();
        double span=0.,error=0.;
        if(!in.eof()&&(!(in>>span>>error)||!in.eof()))invalid();
        std::optional<Orbit> fixed_drag;
        if (bstar > Orbit::max_observed_bstar && data.elements.contains(id))
            fixed_drag.emplace(data.elements.at(id));
        const auto local = fixed_drag && bstar != fixed_drag->gp().bstar
            ? Orbit::from_published_drag(*fixed_drag,epoch,m,bstar)
            : Orbit::from_observed_elements(id,epoch,m,bstar,fixed_drag ? &*fixed_drag : nullptr);
        const ObservedOrbit fit{local,verified,hz,bias,span,error};
        if(!observed_evidence_valid(fit))invalid();
        checked.emplace(id,fit);
        if(!observed_seed_current(id,verified,utc)||!data.elements.contains(id)||record(data,id,verified,&fit)!=line)
            checked.at(id).verified=0; // Incompatible parent. Still validate both companions as a unit.
    }
    if(retired) {
        const auto [id,verified]=*retired;
        rejected[id]=std::max(rejected[id],verified);
        return;
    }
    const auto pair=companions(checked);
    if(read_file(path("-TLE.tle"))!=pair.tle||read_file(path("-OMM.kvn"))!=pair.kvn)invalid();
    for(const auto& [id,fit]:checked)if(fit.verified>0) {
        const auto it=accepted.find(id);
        if(it==accepted.end()||it->second.verified<fit.verified)accepted.insert_or_assign(id,fit);
    }
}
} // namespace

bool observed_seed_current(int id,double verified,double utc) {
    return id>0&&id<=339999&&verified>0&&utc>=verified&&utc<253402300800.&&utc<=verified+seed_horizon(id);
}

std::map<int,ObservedOrbit> ObservedStore::read(const fs::path& dir,const Predictions& data,double utc,
                                                 bool force,Clock::time_point now) {
    const auto clear=[&] {
        seeds_.clear();rejected_.clear();files_.clear();revisit_=0;
    };
    if(!observed_scope(data)||!local_path(dir)||!(utc>0&&utc<253402300800.)) {
        clear();poll_={};
        return {};
    }
    // Filter each operational view, even when no files need rereading.
    // Only a caller explicitly asking for seeds() can see an expired fit.
    const auto current=[&] {
        std::map<int,ObservedOrbit> active;
        for(const auto& [id,fit]:seeds_)
            if(observed_usable(id,fit,utc))active.emplace(id,fit);
        return active;
    };
    const auto root=dir/"observed";
    const bool changed=root_!=root||parents_!=data.elements||site_!=data.site||
        receiver_!=data.receiver_tag||radius_!=data.radius_miles||utc<loaded_;
    // A clock correction can make an on-disk event temporarily future.
    // Reconsider it when UTC catches up, without requiring another write.
    if(revisit_>0&&utc>=revisit_)force=true;
    std::erase_if(seeds_,[&](const auto& item){return !observed_seed_current(item.first,item.second.verified,utc);});
    std::erase_if(rejected_,[&](const auto& item){return !observed_seed_current(item.first,item.second,utc);});
    loaded_=utc;
    if(!changed&&!force&&now<poll_)return current();
    poll_=now+std::chrono::seconds(2);
    if(changed) {
        clear();
        root_=root;parents_=data.elements;site_=data.site;
        radius_=data.radius_miles;receiver_=data.receiver_tag;
    }
    try {
        if(fs::is_symlink(fs::symlink_status(dir))||!fs::is_directory(fs::symlink_status(root))) {
            clear();
            return {};
        }
        std::map<int,ObservedOrbit> next;
        std::set<std::string> events;
        double revisit=std::numeric_limits<double>::infinity();
        const auto first=stamp(std::max(0.,utc-longest_seed)),last=stamp(utc)+"-999";
        for(const auto& entry:fs::directory_iterator(root)) {
            const auto name=entry.path().filename().string();
            if(name.size()!=20||name<first||name[4]!='-'||name[7]!='-'||
               name[10]!='-'||name[13]!='_'||name[16]!='-'||name.ends_with("-000")||
               name.find_first_not_of("0123456789-_")!=name.npos)continue;
            if(name>last) {
                revisit=60.*(std::floor(utc/60.)+1.);
                continue;
            }
            events.insert(name);
            if(events.size()>max_events)events.erase(events.begin());
        }
        // Editing or withdrawing a companion inside a published event
        // leaves the root directory timestamp unchanged. Poll only the
        // bounded candidate set, without following links or parsing an
        // unchanged archive again on each receive refresh.
        std::map<fs::path,Stamp> files;
        for(const auto& name:events)try {
            const auto dir=root/name;
            if(!fs::is_directory(fs::symlink_status(dir)))continue;
            for(const auto* suffix:{"-context.txt","-TLE.tle","-OMM.kvn","-reject.txt"}) {
                const auto path=dir/(name+suffix);
                const auto status=fs::symlink_status(path);
                if(fs::is_regular_file(status))
                    files.emplace(path,Stamp{fs::last_write_time(path),fs::file_size(path)});
                else if(fs::exists(status))files.emplace(path,Stamp{{},std::uintmax_t(-1)});
            }
        } catch(const fs::filesystem_error&) {
            // A concurrently removed or inaccessible event is rechecked below.
            force=true;
        }
        if(!changed&&!force&&!files.empty()&&files_==files) {
            if(revisit_==0||revisit<revisit_)revisit_=revisit;
            return current();
        }
        std::map<int,double> rejected;
        for(const auto& name:events)try {
            restore(root/name,name,data,utc,revisit,next,rejected);
        } catch(const std::invalid_argument&) {
            // A malformed local event cannot invalidate unrelated satellites.
        } catch(const fs::filesystem_error&) {
            // The operator can remove an event at any time.
        }
        std::erase_if(next,[&](const auto& item) {
            const auto it=rejected.find(item.first);
            return it!=rejected.end()&&item.second.verified<=it->second;
        });
        // An unchanged propagator must not invalidate an armed plan just
        // because a second application confirmed the same trajectory.
        for(auto& [id,fit]:next)if(auto old=seeds_.find(id);
            old!=seeds_.end()&&old->second.orbit.gp()==fit.orbit.gp())
            fit.orbit=old->second.orbit;
        seeds_=std::move(next);
        rejected_=std::move(rejected);
        files_=std::move(files);revisit_=revisit;
    } catch(const fs::filesystem_error&) {
        clear();
    }
    return current();
}

fs::path ObservedStore::save(const fs::path& dir,const Predictions& data,
        const std::map<int,ObservedOrbit>& checked,double utc) {
    if(checked.empty())return {};
    if(!observed_scope(data)||checked.size()>catalog().size())invalid();
    std::string context;
    for(const auto& [id,fit]:checked) {
        if(!observed_evidence_valid(fit)||!observed_usable(id,fit,utc))invalid();
        context+=record(data,id,fit.verified,&fit)+'\n';
    }
    const auto path=publish(dir,utc,context,companions(checked));
    // Re-read before the next scheduling decision, even on filesystems
    // with coarse timestamp resolution. Preserve unchanged propagators.
    poll_={};files_.clear();
    return path;
}
void ObservedStore::reject(const fs::path& dir,const Predictions& data,int id,double verified,double utc) {
    if(!observed_scope(data)||!observed_seed_current(id,verified,utc))invalid();
    publish(dir,utc,record(data,id,verified,nullptr)+'\n',{});
    poll_={};files_.clear();
}

PredictionReview ObservationExchange::checked_predictions(const fs::path& root,
        const Predictions& accepted,double utc,bool save) {
    PredictionReview review;
    if(simulation_||!(utc>0&&utc<253402300800.)||accepted.elements.empty())return review;

    // Review a private snapshot. Explicit save serializes the check and
    // handoff so a replacement or retirement cannot race a stale export.
    std::unique_lock lock(mutex_);
    std::vector<Entry> snapshot;
    if(!save) {
        snapshot=entries_;
        lock.unlock();
    }
    auto& entries=save?entries_:snapshot;
    std::vector<Receiver> receivers;
    if(observed_scope(accepted))
        receivers.push_back({*accepted.site,accepted.radius_miles,accepted.receiver_tag});
    for(const auto& e:entries) {
        if(!accepted.elements.contains(e.id)||(!e.model&&!e.rejected&&!e.persisted))continue;
        const Receiver source{e.site,e.radius,e.receiver};
        if(std::ranges::find(receivers,source)==receivers.end())receivers.push_back(source);
    }
    Predictions scope;
    scope.elements=accepted.elements;
    for(const auto& source:receivers) {
        scope.site=source.site;
        scope.radius_miles=source.radius;
        scope.receiver_tag=source.tag;
        if(!observed_scope(scope))continue;
        ObservedStore store;
        auto active=store.read(root,scope,utc,true);
        for(auto& e:entries) {
            const int id=e.id;
            if(!e.matches(scope,id))continue;
            // Include expired acquisition seeds in the supersession check,
            // never in the list of usable validations. Tunnel may already
            // have written a newer fit or withdrawal during this same Save.
            const auto disk=store.seeds().find(id);
            if(disk!=store.seeds().end())
                e.persisted=std::max(e.persisted,disk->second.verified);
            if(auto r=store.rejected().find(id);r!=store.rejected().end()) {
                e.rejected=std::max(e.rejected,r->second);
                if(e.withdrawal<=r->second)e.withdrawal=0;
            }
            if(e.model&&e.model->verified<=std::max(e.persisted,e.rejected))e.model.reset();
            if(disk!=store.seeds().end()&&disk->second.verified<=e.rejected)active.erase(id);
            if(disk!=store.seeds().end()&&disk->second.verified<=e.withdrawal&&
               observed_seed_current(id,e.withdrawal,utc)) {
                if(save) {
                    store.reject(root,scope,id,e.withdrawal,utc);
                    e.withdrawal=0;
                }
                review[id].pending_withdrawal=true;
            }
            if(!e.model||!observed_usable(id,*e.model,utc))continue;
            active.insert_or_assign(id,*e.model);
            // Independent events allow a single satellite to be removed,
            // and leave only unwritten revisions pending after an I/O error.
            if(save) {
                store.save(root,scope,{{id,*e.model}},utc);
                e.persisted=e.model->verified;
                e.model.reset();
            }
            review[id].pending_orbit=true;
        }
        for(const auto& [id,fit]:active)
            review[id].validated_utc=std::max(review[id].validated_utc,fit.verified);
    }
    return review;
}

} // namespace datapump::satellite
