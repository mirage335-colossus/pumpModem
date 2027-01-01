#pragma once

#include "datapump/receive_tuning.hpp"
#include "datapump/satellite/if_acquisition.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <optional>

namespace datapump::satellite::detail {
// All access is under the monitor lock. Model epochs and physical CI-V
// acknowledgements are separate clocks. A radio step is never interpolated.
class MatrixTuningHistory {
    // The zoom and prior belong to a capture epoch. Either may change
    // without a new CI-V write, even while older PCM is still queued.
    struct Model {
        double utc, hz, rate;
        audio::IfBand band;
        std::optional<double> target_dial;
    };
    struct Dial { double utc; std::optional<double> hz; };
    struct PendingDial { double utc, hz; std::uint64_t generation; };
    std::deque<Model> models_;
    std::deque<Dial> dials_;
    std::optional<Model> last_ack_model_;
    std::optional<double> last_ack_hz_;
    std::optional<PendingDial> pending_;
    double since_=0, clock_=0;
    std::uint64_t generation_=1;
    static constexpr double freshness=1.5, retention=180.;
    template<class T> static void trim(std::deque<T>& q,double now) {
        // An unchanged prediction can leave the dial without a new ACK.
        // Retain the predecessor of the oldest supported sample as its anchor.
        while(q.size()>4096||(q.size()>1&&q[1].utc<=now-retention))q.pop_front();
    }
    static double predict(const Model& m,double utc) {return m.hz+(utc-m.utc)*m.rate;}
    std::optional<Model> model_at(double utc) const {
        auto it=std::upper_bound(models_.begin(),models_.end(),utc,
            [](double t,const Model& m){return t<m.utc;});
        if(it==models_.begin())return {};
        return *std::prev(it);
    }
    static bool valid_model(double utc,double hz,double rate,double now) {
        return std::isfinite(utc)&&std::isfinite(hz)&&std::isfinite(rate)&&std::isfinite(now)&&
            hz>0&&hz<=1e11&&std::abs(rate)<=2000&&utc>0&&utc<=now+.25&&utc>=now-freshness;
    }
public:
    void reset() {
        models_.clear();dials_.clear();last_ack_model_.reset();last_ack_hz_.reset();pending_.reset();
        since_=0;++generation_;
    }
    // Check the wall clock under the same lock as history updates.
    bool clock(double now) {
        if(!std::isfinite(now)) {reset();clock_=0;return false;}
        const bool ok=!clock_||now>=clock_;
        if(!ok)reset();
        clock_=now;
        return ok;
    }
    // Only the owned Matrix IF caller supplies the planned physical dial. Its
    // RF trajectory and physical dial follow the same predicted Doppler.
    bool continuous_tracking(double utc,double hz,double rate,double now,
                              const audio::IfBand& band,double dial) const {
        if(!valid_model(utc,hz,rate,now)||now<clock_||models_.empty()||!has_dial()||
           !IfAcquisition::covers(band,hz-dial))return false;
        const auto& old=models_.back();
        if(!old.target_dial||utc<old.utc||utc>old.utc+freshness||
           std::abs(hz-predict(old,utc))>100.)return false;
        // A constant search envelope keeps a constant IF offset, apart
        // from the two whole-Hz dial roundings. Do not preserve an epoch
        // for a residual-driven sweep or an unrelated in-band retune.
        const bool same_band=band.low==old.band.low&&band.high==old.band.high&&
            band.half_span==old.band.half_span;
        return !same_band||std::abs((hz-dial)-(old.hz-*old.target_dial))<=1.;
    }
    void model(double utc,double hz,double rate,double now,audio::IfBand band={},
               std::optional<double> target_dial={}) {
        if(!clock(now)||!valid_model(utc,hz,rate,now)||
           (target_dial&&(!std::isfinite(*target_dial)||!IfAcquisition::covers(band,hz-*target_dial)))) {
            reset();return;
        }
        if(!models_.empty()) {
            const auto& old=models_.back();
            if(utc<old.utc) {reset();return;}
            // A changed channel, trim or deliberate model jump starts a new
            // capture generation even if the physical dial has yet to move.
            if(std::abs(hz-predict(old,utc))>100.) {
                models_.clear();dials_.clear();last_ack_model_.reset();last_ack_hz_.reset();pending_.reset();
                since_=utc;++generation_;
            } else if(utc==old.utc) {
                models_.back()={utc,hz,rate,band,target_dial};return;
            }
        }
        models_.push_back({utc,hz,rate,band,target_dial});trim(models_,now);
    }
    // Small Doppler writes retain the last acknowledged dial until the
    // next ACK. CI-V cannot timestamp the physical step more precisely.
    // Large unexplained writes have an unusable interval instead.
    void changing(double utc,double target) {
        if(!std::isfinite(utc)||!std::isfinite(target)||models_.empty())return;
        if(!dials_.empty()&&utc<dials_.back().utc) {reset();return;}
        const auto m=model_at(utc);
        pending_.reset();
        if(m&&m->target_dial&&utc<m->utc+freshness&&target==*m->target_dial&&
           IfAcquisition::covers(m->band,predict(*m,utc)-target)) {
            pending_=PendingDial{utc,target,generation_};
            return;
        }
        const double motion=m&&last_ack_model_?predict(*m,utc)-last_ack_model_->hz:0.;
        if(!last_ack_hz_||std::abs(target-*last_ack_hz_-motion)>100.) {
            if(dials_.empty()||dials_.back().hz) {
                dials_.push_back({utc,{}});trim(dials_,utc);
            }
        }
    }
    bool planned_tracking(double utc,double hz) const {
        if(!pending_||pending_->generation!=generation_||hz!=pending_->hz||
           utc<pending_->utc||utc>=pending_->utc+freshness)return false;
        const auto m=model_at(utc);
        return m&&utc<m->utc+freshness&&IfAcquisition::covers(m->band,predict(*m,utc)-hz);
    }
    void acknowledged(double utc,double hz) {
        if(models_.empty()||!std::isfinite(utc)||!std::isfinite(hz)||hz<=0)return;
        if(!dials_.empty()&&utc<dials_.back().utc) {reset();return;}
        const auto m=model_at(utc);
        // Ordinary Doppler steps remain in the same generation. A large
        // unexplained step (including an acquisition tile change) cannot be
        // joined phase-continuously to the earlier capture.
        if(last_ack_hz_&&last_ack_model_&&m&&!planned_tracking(utc,hz)) {
            const double expected=predict(*m,utc)-predict(*last_ack_model_,last_ack_model_->utc);
            // last_ack_model_ is stored at the actual acknowledgement epoch.
            if(std::abs((hz-*last_ack_hz_)-expected)>100.) {
                const auto latest=models_.back();
                models_.clear();models_.push_back(latest);
                dials_.clear();since_=utc;++generation_;
            }
        }
        if(!dials_.empty()&&dials_.back().utc==utc)dials_.back().hz=hz;
        else if(dials_.empty()||!dials_.back().hz||*dials_.back().hz!=hz)
            dials_.push_back({utc,hz});
        last_ack_hz_=hz;
        last_ack_model_=m?std::optional<Model>{{utc,predict(*m,utc),m->rate,m->band,m->target_dial}}:std::nullopt;
        pending_.reset();
        trim(dials_,utc);
    }
    bool has_dial() const {return !dials_.empty()&&dials_.back().hz.has_value();}
    std::optional<audio::TuningSegment> segment(double utc,double* physical_hz=nullptr) const {
        if(!std::isfinite(utc)||utc<since_||models_.empty()||dials_.empty())return {};
        auto m=std::upper_bound(models_.begin(),models_.end(),utc,
            [](double t,const Model& v){return t<v.utc;});
        auto d=std::upper_bound(dials_.begin(),dials_.end(),utc,
            [](double t,const Dial& v){return t<v.utc;});
        if(m==models_.begin()||d==dials_.begin())return {};
        const auto& model=*std::prev(m);
        const auto& dial=*std::prev(d);
        const double until=std::min({model.utc+freshness,
            m==models_.end()?model.utc+freshness:m->utc,
            d==dials_.end()?model.utc+freshness:d->utc});
        if(!dial.hz||utc>=until)return {};
        const double offset=predict(model,utc)-*dial.hz;
        if(!std::isfinite(offset))return {};
        if(physical_hz)*physical_hz=*dial.hz;
        return audio::TuningSegment{offset,model.rate,until,generation_,0,false,model.band};
    }
};
}
