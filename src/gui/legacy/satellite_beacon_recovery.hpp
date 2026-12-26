#pragma once

#include "datapump/satellite/beacon_history.hpp"
#include "datapump/satellite/passive.hpp"
#include <chrono>
#include <future>
#include <map>
#include <utility>

namespace datapump::gui::legacy_ui {

// One instance belongs to one checked station, receiver and set of elements.
// Reset on a context change. An outstanding job retains its own inputs and its
// result is ignored after reset; reset never waits on the worker.
class BeaconRecovery {
public:
    void reset() {
        ++revision_;
        tracks_.clear();
    }
    std::size_t ready_passes(const satellite::Mode& mode) const {
        const auto it=tracks_.find({mode.norad,mode.beacon_hz});
        return it==tracks_.end()?0:it->second.ready_passes();
    }

    // Call only for a screened moving primary direct carrier, using the
    // current receiver's absolute RF and the snapshot's exact site/elements.
    void observe(satellite::Predictions& predictions,const satellite::Orbit& orbit,
                 satellite::Site site,const satellite::Mode& mode,
                 const satellite::BeaconTrack& track,double utc,double rf,
                 std::uint64_t receiver) {
        using namespace satellite;
        if(!receiver||receiver!=predictions.receiver_tag||!direct_carrier(mode)||
           mode.norad!=orbit.norad()||!std::isfinite(utc)||
           !std::isfinite(rf))return;
        const auto key=std::pair{mode.norad,mode.beacon_hz};
        auto [it,inserted]=tracks_.try_emplace(key);
        auto& recovery=it->second;
        if(inserted) {
            const auto history=predictions.observations.find(mode.norad);
            if(history!=predictions.observations.end())
                for(const auto& sample:history->second)
                    if(sample.beacon_hz==mode.beacon_hz&&sample.utc<utc&&
                       (!sample.receiver_tag||sample.receiver_tag==receiver))
                        recovery.seed(orbit,site,mode.beacon_hz,sample.utc,sample.received_rf_hz);
        }
#if !defined(__EMSCRIPTEN__) && !defined(DATAPUMP_EXECUTION_FIBERS)
        auto fit=submit_beacon_measurement(recovery,predictions,orbit,site,mode,track,
                                          utc,rf,receiver,false,!job_.valid());
        if(fit) {
            job_revision_=revision_;
            job_norad_=mode.norad;
            job_=std::async(std::launch::async,std::move(fit));
        }
#else
        submit_beacon_measurement(recovery,predictions,orbit,site,mode,track,
                                  utc,rf,receiver,false,false);
#endif
    }

    // Poll on the UI thread. A stale job cannot modify a newer context.
    bool collect(satellite::Predictions& predictions,satellite::PassiveSurvey* survey=nullptr) {
#if !defined(__EMSCRIPTEN__) && !defined(DATAPUMP_EXECUTION_FIBERS)
        using namespace std::chrono_literals;
        if(!job_.valid()||job_.wait_for(0s)!=std::future_status::ready)return false;
        const auto result=job_.get();
        if(job_revision_!=revision_)return false;
        const auto old=predictions.adjustments.find(job_norad_);
        if(result&&old!=predictions.adjustments.end()&&old->second==*result)return false;
        if(survey)survey->phase_result(predictions,job_norad_,result);
        if(!predictions.finish_validation(job_norad_,result))return false;
        if(auto history=predictions.observations.find(job_norad_);history!=predictions.observations.end())
            for(auto& sample:history->second)sample.receiver_tag=0;
        return true;
#else
        (void)predictions;(void)survey;
        return false;
#endif
    }
private:
    std::map<std::pair<int,double>,satellite::Recovery> tracks_;
    std::uint64_t revision_=0;
#if !defined(__EMSCRIPTEN__) && !defined(DATAPUMP_EXECUTION_FIBERS)
    std::future<std::optional<satellite::Adjustment>> job_;
    std::uint64_t job_revision_=0;
    int job_norad_=0;
#endif
};
}
