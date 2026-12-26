#pragma once

#include "datapump/satellite/frequency_reference.hpp"
#include "datapump/satellite/observed.hpp"
#include "datapump/satellite/prediction_review.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <mutex>
#include <vector>

namespace datapump::satellite {

// One instance per application. Only the checked numerical result crosses
// modem boundaries. Raw detections, trials, messages and device names never
// enter the exchange. A persisted result is owned by the file watcher again.
class ObservationExchange {
public:
    struct Receiver {
        Site site;
        unsigned radius;
        std::uint64_t tag;
        bool operator==(const Receiver&) const = default;
    };
    using Imports = std::shared_ptr<const std::map<int, Elements>>;
private:
    Imports imports_;
    bool simulation_=false;
    std::optional<Receiver> last_receiver_;
    using Models=std::map<int,ObservedOrbit>;
    struct Entry {
        int id;
        Site site;
        unsigned radius;
        std::uint64_t receiver;
        Elements elements;
        std::optional<ObservedOrbit> model;
        double rejected=0,persisted=0,withdrawal=0;
        std::optional<Adjustment> phase{};
        double phase_rejected=0,phase_saved=0;
        bool matches(const Predictions& data,int norad) const {
            if(id!=norad||data.receiver_tag!=receiver||data.site!=site||
               data.radius_miles!=radius||!data.elements.contains(id))return false;
            const auto& current=data.elements.at(id);
            if(current==elements)return true;
            if(current.precise&&elements.precise)return *current.precise==*elements.precise;
            return Orbit(current).gp()==Orbit(elements).gp();
        }
    };
    mutable std::mutex mutex_;
    std::vector<Entry> entries_;
    Entry& find_or_add(const Predictions& data,int id) {
        for(auto& e:entries_)if(e.matches(data,id))return e;
        // Bound old station, receiver and parent combinations independently
        // of the number of updates received during a long-running session.
        if(entries_.size()>=128)entries_.erase(entries_.begin());
        return entries_.emplace_back(Entry{id,*data.site,data.radius_miles,data.receiver_tag,
                                           data.elements.at(id),{}});
    }
    static bool eligible(const Predictions& data,int id,double verified) {
        return observed_scope(data)&&data.elements.contains(id)&&verified>0&&verified<253402300800.;
    }
public:
    // The local file editor owns the pending publication. Share only its
    // validated, changed catalog records, independently of any receiver fit.
    // Readers keep an immutable snapshot while a new import is prepared.
    void publish_imports(const Predictions& current, const Predictions& baseline) {
        std::map<int, Elements> pending;
        for (const auto& [id, unused] : builtin_elements()) {
            const auto selected = current.elements.find(id), saved = baseline.elements.find(id);
            if (selected != current.elements.end() &&
                (saved == baseline.elements.end() || selected->second != saved->second))
                pending.insert(*selected);
        }
        std::lock_guard lock(mutex_);
        if (pending.empty()) imports_.reset();
        else if (!imports_ || *imports_ != pending)
            imports_ = std::make_shared<const std::map<int, Elements>>(std::move(pending));
    }
    // Simulation may use the same chosen orbital elements but must never
    // consume live receiver evidence or publish observations to a live modem.
    std::shared_ptr<ObservationExchange> imports_only() const {
        auto snapshot=std::make_shared<ObservationExchange>();
        snapshot->imports_=pending_imports();
        snapshot->simulation_=true;
        return snapshot;
    }
    bool simulation() const {return simulation_;}
    void clear_imports() {
        std::lock_guard lock(mutex_);
        imports_.reset();
    }
    Imports pending_imports() const {
        std::lock_guard lock(mutex_);
        return imports_;
    }

    // Only a completed fit of a direct spacecraft reference may enter
    // this path. No relative FT track or receive-only search hint.
    void publish_phase(const Predictions& data,int id,const Adjustment& fit) {
        if(!eligible(data,id,fit.reference_utc)||!(std::abs(fit.shift_seconds)<=86400.)||
           !(std::abs(fit.rate)<=.003)||!std::ranges::any_of(catalog(),[&](const auto& m){
               return m.norad==id&&direct_carrier(m);
           }))return;
        std::lock_guard lock(mutex_);
        auto& e=find_or_add(data,id);
        if(fit.reference_utc<=std::max(e.phase_rejected,e.phase_saved)||
           (e.phase&&fit.reference_utc<=e.phase->reference_utc))return;
        e.phase=fit;
        last_receiver_=Receiver{*data.site,data.radius_miles,data.receiver_tag};
    }
    // An operator reset/reload discards only this editor's unstored phase.
    // It is not a negative validation of a disk fit or another receiver.
    void discard_phases(const Predictions& data) {
        std::lock_guard lock(mutex_);
        for(auto& e:entries_) {
            const auto it=data.validations.find(e.id);
            if(it!=data.validations.end()&&it->second.fit==e.phase&&e.matches(data,e.id)&&
               it->second.station==e.site&&it->second.radius_miles==e.radius&&
               it->second.receiver_tag==e.receiver)e.phase.reset();
        }
    }
    void reject_phase(const Predictions& data,int id,double verified) {
        if(!eligible(data,id,verified))return;
        std::lock_guard lock(mutex_);
        auto& e=find_or_add(data,id);
        e.phase_rejected=std::max(e.phase_rejected,verified);
        if(e.phase&&e.phase->reference_utc<=verified)e.phase.reset();
    }
    void persisted_phase(const Predictions& data,int id,double verified) {
        if(!eligible(data,id,verified))return;
        std::lock_guard lock(mutex_);
        auto& e=find_or_add(data,id);
        e.phase_saved=std::max(e.phase_saved,verified);
        if(e.phase&&e.phase->reference_utc<=verified)e.phase.reset();
    }
    // A producer can retain an unsaved phase locally while the exchange
    // has already retired it or handed it to the disk watcher.
    bool phase_superseded(const Predictions& data,int id,const Adjustment& local) const {
        std::lock_guard lock(mutex_);
        return std::ranges::any_of(entries_,[&](const Entry& e) {
            return e.matches(data,id)&&
                (local.reference_utc<=std::max(e.phase_rejected,e.phase_saved)||
                 (e.phase&&e.phase->reference_utc>=local.reference_utc&&*e.phase!=local));
        });
    }
    void overlay_phases(const Predictions& data,double utc,std::map<int,Adjustment>& active) const {
        if(!observed_scope(data)||!(utc>0&&utc<253402300800.))return;
        std::lock_guard lock(mutex_);
        for(const auto& e:entries_) {
            if(!e.matches(data,e.id))continue;
            auto prev=active.find(e.id);
            if(prev!=active.end()&&prev->second.reference_utc<=e.phase_rejected) {
                active.erase(prev);
                prev=active.end();
            }
            if(e.phase&&e.phase->current(utc)&&
               (prev==active.end()||prev->second.reference_utc<e.phase->reference_utc))
                active.insert_or_assign(e.id,*e.phase);
        }
    }
    void publish(const Predictions& data,int id,const ObservedOrbit& fit) {
        if(!eligible(data,id,fit.verified)||!observed_evidence_valid(fit)||
           fit.orbit.norad()!=id||fit.orbit.published()||
           fit.orbit.receive_only()||!observed_reference(id,fit.reference_hz)||
           !beacon_bias_in_window(id,fit.reference_hz,fit.bias_hz,1000.))return;
        std::lock_guard lock(mutex_);
        auto& entry=find_or_add(data,id);
        if(fit.verified<=std::max(entry.rejected,entry.persisted)||
           (entry.model&&fit.verified<=entry.model->verified))return;
        entry.model=fit;
        last_receiver_=Receiver{*data.site,data.radius_miles,data.receiver_tag};
    }
    // The read-only viewer can explicitly display the last producer's
    // station. It never discovers a device or infers a receiver from RF.
    std::optional<Receiver> last_receiver() const {
        std::lock_guard lock(mutex_);
        return last_receiver_;
    }
    // A receiver clock discontinuity can invalidate an unsaved estimate
    // without providing evidence against a checked fit on disk.
    void reject(const Predictions& data,int id,double verified,bool withdraw=true) {
        if(!eligible(data,id,verified))return;
        std::lock_guard lock(mutex_);
        auto& entry=find_or_add(data,id);
        entry.rejected=std::max(entry.rejected,verified);
        if(withdraw)entry.withdrawal=std::max(entry.withdrawal,verified);
        if(entry.model&&entry.model->verified<=verified)entry.model.reset();
    }
    // Review or explicitly save the checked orbits of stopped receivers.
    // The catalog chooses the parent. Each stored event keeps its producer's
    // exact scope, independent of which panel opened the predictions page.
    // Flags describe pending events on review and committed events on save.
    PredictionReview checked_predictions(const std::filesystem::path& root,
                                          const Predictions& accepted,double utc,bool save);
    void persisted(const Predictions& data,int id,double verified) {
        if(!eligible(data,id,verified))return;
        std::lock_guard lock(mutex_);
        auto& entry=find_or_add(data,id);
        entry.persisted=std::max(entry.persisted,verified);
        if(entry.model&&entry.model->verified<=verified)entry.model.reset();
    }
    // An independently written disk confirmation can supersede a local
    // fit as well. Never let removing it uncover an older unsaved shadow.
    void superseded(const Predictions& data,const Models& disk) {
        if(disk.empty())return;
        std::lock_guard lock(mutex_);
        for(auto& entry:entries_) {
            const auto it=disk.find(entry.id);
            if(it==disk.end()||!entry.matches(data,entry.id))continue;
            entry.persisted=std::max(entry.persisted,it->second.verified);
            if(entry.model&&entry.model->verified<=entry.persisted)entry.model.reset();
        }
    }
    bool owns(const Predictions& data,int id,double verified) const {
        std::lock_guard lock(mutex_);
        return std::ranges::any_of(entries_,[&](const Entry& entry) {
            return entry.model&&entry.model->verified==verified&&entry.matches(data,id);
        });
    }
    void overlay(const Predictions& data,double utc,Models& active,Models& seeds,
                 std::map<int,double>* rejected=nullptr) const {
        if(!observed_scope(data)||!(utc>0&&utc<253402300800.))return;
        std::lock_guard lock(mutex_);
        for(const auto& entry:entries_) {
            const int id=entry.id;
            if(!entry.matches(data,id))continue;
            if(rejected&&observed_seed_current(id,entry.rejected,utc))
                (*rejected)[id]=std::max((*rejected)[id],entry.rejected);
            auto merge=[&](Models& models,auto current) {
                auto prior=models.find(id);
                if(prior!=models.end()&&prior->second.verified<=entry.rejected) {
                    models.erase(prior);
                    prior=models.end();
                }
                const auto& fit=entry.model;
                if(fit&&current(id,*fit,utc)&&
                   (prior==models.end()||prior->second.verified<fit->verified))
                    models.insert_or_assign(id,*fit);
            };
            merge(active,observed_usable);
            merge(seeds,[](int norad,const ObservedOrbit& fit,double time) {
                return observed_seed_current(norad,fit.verified,time);
            });
        }
    }
};

} // namespace datapump::satellite
