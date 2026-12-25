#pragma once
#include "initial.hpp"
#include "datapump/legacy/ft4_recovery.hpp"
#include "datapump/satellite/passes.hpp"
#include <string>
#include <map>

namespace datapump::gui::recovery_ui {
struct ColdProgress {
    unsigned passes=0,measurements=0,training=0,checked=0,checks=0,rejected=0;
    unsigned conflicts=0;
    unsigned training_mask=0,checked_mask=0,updates=0,declined=0,restored=0;
    double frozen_utc=0,verified_utc=0,training_rms=0,worst_hz=0;
    double longest_gap=0,pending_utc=0,last_slot_utc=0,checked_slot_utc=0;
    bool aged=false;
    std::optional<satellite::Pass> next;
};

// One station-local estimate per spacecraft, independent of parent
// elements, published Doppler, TX controls and transmitter identity.
class ColdTrack {
public:
    ColdTrack(unsigned target,satellite::Site station,bool fixed_uplink=false,bool maintain=false,bool mixed=false);
    void observe(unsigned target,std::span<const legacy::Ft4Evidence> hits,bool forecast_dial);
    void advance(double now,std::stop_token stop={});
    std::optional<double> aim(unsigned target,double utc) const;
    std::string summary(unsigned target,double now) const;
    void resume() {
        maintain_=true;
        latest_.clear();validation_.clear();
    }
    unsigned mask(unsigned target) const {
        for(unsigned i=0;i<targets_.size();++i)if(targets_[i]==target)return 1u<<i;
        return 0;
    }
    const InitialOrbit* best() const {return fits_.empty()?nullptr:&fits_.front();}
    const ColdProgress& progress() const {return progress_;}
private:
    friend class Acquisition;
    int id_;
    satellite::Site station_;
    BandsHz centers_{},refs_{};
    std::array<bool,2> invert_{};
    std::vector<unsigned> targets_;
    bool fixed_,maintain_,mixed_;
    Arc latest_,validation_,held_;
    std::vector<Arc> arcs_;
    std::map<double,std::vector<Arc>> alternatives_;
    double conflict_utc_=0;
    std::vector<InitialOrbit> fits_,pending_;
    struct Backup {
        std::vector<InitialOrbit> fits;
        double frozen,verified;
        unsigned training;
    };
    // One previously checked orbit can wait for a blind reacquisition
    // after competing traffic. It has no steering or validation rights.
    std::optional<Backup> dormant_;
    unsigned dormant_mask_=0;
    std::vector<Backup> backups_;
    ColdProgress progress_;
    double last_fit_=0,last_window_=0;
    unsigned pending_count_=0;
    void freeze(double now,std::stop_token stop);
    void retire();
    void select_update(const Arc& held,double now);
    void close_arc(double now);
    void prune(double now);
    void install(std::vector<InitialOrbit> fits,double utc,unsigned count);
};

enum class Relation { uncertain, compatible, different };

// One group fits all modes and one per-mode group challenges the
// association. Never assume the remote operators compensate alike.
class Acquisition {
public:
    Acquisition(unsigned target,satellite::Site station,bool maintain=false);
    void observe(unsigned target,std::span<const legacy::Ft4Evidence> hits,bool forecast_dial,
                 double forecast_utc=0);
    void advance(double now,std::stop_token stop={});
    void resume();
    const ColdTrack& preferred() const;
    const ColdTrack* independent(unsigned target) const;
    std::optional<double> aim(unsigned target,double utc) const;
    const ColdTrack* steering(unsigned target,double utc) const;
    std::string summary(unsigned target,double now) const;
    Relation relation() const;
private:
    using Group=std::vector<ColdTrack>;
    Group joint_;
    std::map<unsigned,Group> single_;
    struct Checks {
        unsigned agree=0,disagree=0;
        double last=0;
    };
    std::map<unsigned,Checks> checks_;
    static const ColdTrack& choose(const Group&);
    static std::optional<double> forecast(const Group&,unsigned target,double utc);
    void compare(unsigned target,const ColdTrack& owner,const Group& other);
};
}
