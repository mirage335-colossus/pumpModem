#pragma once

#include "datapump/legacy/frequencies.hpp"
#include "datapump/legacy/ftx.hpp"
#include "datapump/legacy/session.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <optional>
#include <vector>

namespace datapump::gui::legacy_ui {

// Local preset indices are the only possible tuning destinations. Decodes
// can change visit priority, never supply a dial or an operation.
class FtScan {
    using Mode=legacy::Mode;
    using Time=std::chrono::steady_clock::time_point;
    struct Activity {
        double strength=0;
        Time heard{},retry{},surveyed{};
        bool energy=false;
        unsigned visit=0;
        // A quiet single-slot visit leaves one parity still to check.
        std::optional<bool> missing_odd;
    };
    std::vector<Activity> activity_{legacy::frequencies().size()};
    std::vector<std::size_t> land_,space_;
    std::size_t next_=0;
    unsigned count_=0;
    bool revisit_=false,prefer_hint_=false;
    std::optional<std::size_t> previous_;
    // A quick look can influence later visits but cannot consume the
    // reserved full-slot visit. Keep the return bounded even on a slow rig.
    struct Gap {
        std::size_t home;
        Time began;
        double utc,deadline;
        unsigned probes=0;
    };
    std::optional<Gap> gap_;
    std::size_t survey_=0,motion_index_=0;
    static constexpr std::array<unsigned,3> local{144174000,432174000,144170000};
    bool returning_=false;
    double tune_seconds_=1.25;
    static constexpr double return_guard=.9,look_seconds=.7;
    static double elapsed(Time now,Time before) {
        return std::chrono::duration<double>(now-before).count();
    }
    static double phase(Mode mode,double utc) {
        const double period=legacy::FtSlot::period(mode).count()*.001;
        const double t=utc-legacy::FtSlot::offset(mode).count()*.001;
        return t-std::floor(t/period)*period;
    }
    static double first_slot(Mode mode,double utc) {
        const double period=legacy::FtSlot::period(mode).count()*.001;
        const double offset=legacy::FtSlot::offset(mode).count()*.001;
        return std::ceil((utc+.1-offset)/period);
    }
    static bool odd(Mode mode,double utc) {
        return std::fmod(first_slot(mode,utc),2.)!=0;
    }
    double spare(Time now,double utc) const {
        if(!gap_||std::abs(elapsed(now,gap_->began)-(utc-gap_->utc))>.5)return 0;
        return gap_->deadline-utc-tune_seconds_-return_guard;
    }
    double score(std::size_t i,Time now) const {
        const auto& a=activity_[i];
        const double age=elapsed(now,a.heard),sample=elapsed(now,a.surveyed);
        const double decoded=age>=0&&age<600?a.strength*(1-age/600.):0.;
        const double hint=a.energy&&sample>=0&&sample<120?.5*(1-sample/120.):0.;
        return std::max(decoded,hint)*std::min(4u,count_-a.visit+1);
    }
public:
    // The World map previews exactly the same direct receive presets.
    static bool satellite_preset(const legacy::Frequency& row) {
        return row.satellite_norad&&row.satellite_norad!=43700&&row.profile==Mode::ft4;
    }
    bool available(std::size_t index,Time now) const {return now>=activity_[index].retry;}
    explicit FtScan(bool satellites,bool local_priority=false) {
        const auto rows=legacy::frequencies();
        for(std::size_t i=0;i<rows.size();++i) {
            const auto& r=rows[i];
            if(!r.profile||!legacy::is_ft(*r.profile))continue;
            if(!r.satellite_norad)land_.push_back(i);
            else if(satellites&&satellite_preset(r))space_.push_back(i);
        }
        // Pair common FT8 and FT4 dials early. Later rounds still cover
        // regional, contest and seldom-used presets even on a very busy band.
        constexpr std::array<unsigned,20> first{14074000,14080000,7074000,7047500,
            21074000,21140000,10136000,10140000,28074000,28180000,3573000,3575000,
            18100000,18104000,24915000,24919000,144174000,144170000,50313000,50318000};
        const auto rank=[&](auto i)->std::size_t {
            const auto hz=rows[i].dial_hz;
            const std::size_t n=std::ranges::find(first,hz)-first.begin();
            // Check both local bands together while their grid reports
            // are fresh, even if one HF frequency is very busy.
            if((!satellites&&!local_priority)||n<2)return n;
            const auto pos=std::ranges::find(local,hz);
            return pos==local.end()?n+local.size():2+(pos-local.begin());
        };
        std::stable_sort(land_.begin(),land_.end(),[&](auto a,auto b){return rank(a)<rank(b);});
    }
    bool satellites() const {return !space_.empty();}
    std::size_t size() const {return land_.size()+space_.size();}
    bool probing() const {return gap_.has_value();}
    void interrupt() {gap_.reset();returning_=false;}
    // Measured from the start of tuning to the first verified USB samples.
    // Increase the allowance immediately, release it slowly after fast tunes.
    void tuned(double seconds) {
        tune_seconds_=std::max({1.,.9*tune_seconds_,seconds+.25});
    }
    bool reserve(std::size_t i,Time now,double utc,double audio_seconds) {
        if(gap_||returning_||!std::isfinite(utc))return false;
        const auto mode=*legacy::frequencies()[i].profile;
        const double since=phase(mode,utc),period=legacy::FtSlot::period(mode).count()*.001;
        // Protect every potentially complete burst, including late senders
        // within the survey's one-second timing acceptance interval.
        if(since<=audio_seconds+1.||period-since<2*tune_seconds_+look_seconds+return_guard)return false;
        gap_=Gap{i,now,utc,utc+period-since};
        return true;
    }
    bool return_due(Time now,double utc) const {return gap_&&spare(now,utc)<=0;}
    void sampled(std::size_t i,Time now,bool energy) {
        auto& a=activity_[i];a.surveyed=now;a.energy=energy;
    }
    // During a parked survey, reserve uninterrupted local slots. Preserve
    // the normal rotation so that it can resume after timeout or reset.
    std::optional<std::size_t> motion_dial(Time now) {
        const auto rows=legacy::frequencies();
        for(std::size_t n=0;n<local.size();++n) {
            const auto hz=local[motion_index_++%local.size()];
            for(auto i:land_)if(rows[i].dial_hz==hz&&available(i,now))return i;
        }
        return {};
    }
    std::optional<std::size_t> next_dial(Time now,double utc) {
        returning_=false;
        if(!gap_)return terrestrial(now);
        const auto home=gap_->home;
        if(gap_->probes<6&&spare(now,utc)>=tune_seconds_+look_seconds) {
            const auto rows=legacy::frequencies();
            for(std::size_t n=0;n<land_.size();++n) {
                const auto i=land_[survey_];
                survey_=(survey_+1)%land_.size();
                const auto& a=activity_[i];
                if(rows[i].dial_hz==rows[home].dial_hz||i==land_[next_]||now<a.retry||
                   (a.surveyed!=Time{}&&elapsed(now,a.surveyed)<45)||score(i,now)>0)continue;
                // A sample in the mode's scheduled silence tells us little.
                const auto mode=*rows[i].profile;
                const double burst=double(legacy::ftx_waveform_samples(mode))/legacy::sample_rate;
                if(phase(mode,utc+tune_seconds_)+look_seconds>burst)continue;
                ++gap_->probes;
                return i;
            }
        }
        gap_.reset();returning_=true;
        return home;
    }
    // Once the verified audio segment starts, allow one complete UTC burst,
    // a decoder hop (1.28 / 0.768 s) and a delivery allowance. A productive
    // dial gets the opposite parity too. Retune time never counts as audio.
    static double dwell(Mode mode,double utc,bool active) {
        const double period=legacy::FtSlot::period(mode).count()*.001;
        const double offset=legacy::FtSlot::offset(mode).count()*.001;
        const double first=first_slot(mode,utc)*period+offset;
        const double burst=double(legacy::ftx_waveform_samples(mode))/legacy::sample_rate;
        return first-utc+burst+(mode==Mode::ft4?1.4:2.)+(active?period:0.);
    }
    // Under stable retune delays an entire rotation can repeatedly land
    // on the same parity. Cover both sides in each pair of quiet visits.
    double listen_seconds(std::size_t i,double utc,bool active) const {
        const auto mode=*legacy::frequencies()[i].profile;
        const auto missing=activity_[i].missing_odd;
        return dwell(mode,utc,active||(missing&&*missing!=odd(mode,utc)));
    }
    void completed(std::size_t i,Time now,double utc,unsigned hits) {
        if(probing())return;
        const auto& row=legacy::frequencies()[i];
        if(!row.satellite_norad) {
            auto& missing=activity_[i].missing_odd;
            if(hits||missing)missing.reset();
            else missing=!odd(*row.profile,utc);
        }
        finish(i,now,hits);
    }
    template<class Eligible>
    std::optional<std::size_t> satellite(Time now,Eligible eligible) const {
        // Rotate simultaneous passes, including AO-7's two search dials.
        // Keep a lone eligible satellite continuously without an audio gap.
        std::optional<std::size_t> best;
        for(auto i:space_)if(available(i,now)&&eligible(i)&&
            (!best||activity_[i].visit<activity_[*best].visit))best=i;
        return best;
    }
    std::optional<std::size_t> terrestrial(Time now) {
        // Reserve at least every other visit for discovery. Interleave
        // successful dials by recent activity, favoring actual decodes.
        if(revisit_) {
            revisit_=false;
            double highest=0;
            std::optional<std::size_t> best,hint;
            for(auto i:land_)if(i!=previous_&&now>=activity_[i].retry) {
                const auto value=score(i,now);
                if(value>highest) {highest=value;best=i;}
                const auto& a=activity_[i];
                if(a.energy&&now>=a.surveyed&&elapsed(now,a.surveyed)<120&&
                   (!hint||a.surveyed<activity_[*hint].surveyed))hint=i;
            }
            // Give new energy a chance even if a single busy dial has
            // been decoding continuously. Never replace a discovery turn.
            if(prefer_hint_&&hint)best=hint;
            if(best&&*best!=land_[next_]) {
                prefer_hint_=!activity_[*best].energy;
                return best;
            }
        }
        for(std::size_t n=0;n<land_.size();++n) {
            const auto i=land_[next_];
            next_=(next_+1)%land_.size();
            if(now>=activity_[i].retry&&i!=previous_) {revisit_=true;return i;}
        }
        return {};
    }
    void finish(std::size_t i,Time now,unsigned hits,bool failed=false) {
        auto& a=activity_[i];
        if(failed)a.retry=now+std::chrono::seconds(30);
        if(probing())return;
        a.visit=++count_;
        a.energy=false;
        if(hits) {a.heard=now;a.strength=std::min(hits,8u);}
        else a.strength*=.25;
        previous_=i;
    }
};
}
