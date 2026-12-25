#include "ft_motion.hpp"
#include "ft_bearing.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace datapump::gui::legacy_ui {
namespace {
using namespace std::chrono;
constexpr double c=299792458.,max_speed=70.;
constexpr auto lifetime=minutes(5);
constexpr auto freshness=seconds(45);
double elapsed(auto a,auto b) {return duration<double>(a-b).count();}
std::string tenths(double value) {
    auto text=std::to_string(value);
    return text.substr(0,text.find('.')+2);
}
}

void FtMotion::begin(Time now,ScanStation site,double shift_ppm,double baseband_ppm) {
    clear();
    if(!std::isfinite(shift_ppm)||shift_ppm<0||!std::isfinite(baseband_ppm)||baseband_ppm<0)return;
    began_=now;site_=site;state_=State::parked;
    shift_ppm_=shift_ppm;baseband_ppm_=baseband_ppm;
}

bool FtMotion::hold(std::uint64_t dial,Time now) const {
    if(!active()||dial!=dial_||now<began_)return false;
    if(!recording())return now<locked_+lifetime;
    // Retain a promising slot for the repeats, without camping on one
    // isolated CQ or bridging USB gaps to complete a short baseline.
    return now<began_+maximum&&now<hold_until_;
}

bool FtMotion::capture_changed(std::uint64_t segment) {
    if(!active()||!dial_||segment==segment_)return false;
    if(!recording())end(State::changed);
    else {
        size_=0;dial_=0;slot_=0;hold_until_={};dirty_=false;
    }
    return true;
}

bool FtMotion::observe(const legacy::FtxCalibration& f,std::uint64_t dial,bool ft4,
        std::int64_t slot,Time measured,Time now,std::uint64_t segment,double shift_hz,double sample_ppm,
        bool catalog_matched) {
    if(!active())return false;
    if(now<began_||(recording()?now>began_+maximum:now>=locked_+lifetime))return advance(now);
    if(!std::isfinite(shift_hz)||!std::isfinite(sample_ppm)||!segment)return false;
    if(dial_&&(dial!=dial_||ft4!=ft4_||segment!=segment_||shift_hz!=shift_hz_||sample_ppm!=sample_ppm_)) {
        if(!recording()) {end(State::changed);return true;}
        capture_changed(0); // Keep the original three-minute deadline.
    }
    if(dial<144000000||dial>=1000000000||!f.station_id||f.station_id>=(1u<<28)||
       measured>now||measured<(recording()?began_:locked_)||now-measured>=freshness||
       slot<=0||slot<slot_||!std::isfinite(f.carrier_hz)||f.carrier_hz<50||f.carrier_hz>3850||
       !std::isfinite(f.carrier_error_hz)||f.carrier_error_hz<=0||f.carrier_error_hz>.5||
       !std::isfinite(f.drift_hz_s)||std::abs(f.drift_hz_s)>1.)return false;
    const double hz=f.carrier_hz;
    const double excursion=std::abs(f.drift_hz_s)*(ft4?5.04:12.64);
    auto end_it=sources_.begin()+size_;
    auto it=std::find_if(sources_.begin(),end_it,[&](const auto& s){return s.id==f.station_id;});
    if(it==end_it) {
        if(!recording()||!ft_bearing(site_,f.grid4,0))return false;
        if(size_==capacity) {
            // The bounded pool is traffic-neutral. A catalog flag must not
            // evict a valid ordinary caller or reserve capacity in advance.
            it=std::min_element(sources_.begin(),end_it,[](const auto& a,const auto& b) {
                return a.measured<b.measured;
            });
        } else ++size_;
        *it=Source{};
        it->id=f.station_id;it->grid=f.grid4;it->first=measured;it->initial=it->low=it->high=hz;
    }
    auto& s=*it;
    if((f.grid4&&f.grid4!=s.grid)||s.slot>=slot||(s.count&&measured<=s.measured))return false;
    // Membership is frozen at parked acquisition. A location learned later
    // cannot retroactively qualify the calibration baseline.
    if(recording()&&catalog_matched&&f.grid4)s.catalog_matched=true;
    if(!dial_) {dial_=dial;segment_=segment;ft4_=ft4;shift_hz_=shift_hz;sample_ppm_=sample_ppm;}
    if(recording()) {
        s.low=std::min(s.low,hz-.5*excursion);s.high=std::max(s.high,hz+.5*excursion);
        s.excursion=s.high-s.low;
        s.reference=hz;s.reference_error=f.carrier_error_hz;s.reference_at=measured;
    }
    s.measured=measured;s.slot=slot;++s.count;
    s.carrier=hz;s.error=f.carrier_error_hz+.5*excursion;
    slot_=slot;dirty_=true;
    if(recording()&&std::count_if(sources_.begin(),sources_.begin()+size_,
         [&](const auto& r){return r.slot==slot_;})>=5)
        hold_until_=now+seconds(ft4?20:40);
    return true;
}

bool FtMotion::qualified(const Source& s,Time now) const {
    return s.slot==slot_&&s.count>=3&&s.measured-s.first>=minimum&&now-s.measured<freshness&&
           s.excursion<=(double(dial_)+s.reference)*shift_ppm_*1e-6;
}

// Fit radial speed = east * sin(bearing) + north * cos(bearing) + common.
// Centering eliminates a common fractional receiver offset even when it is
// larger than the road speed. Require angular diversity after centering.
std::optional<FtMotion::Result> FtMotion::fit(Time now,bool baseline,bool catalog_only) const {
    struct Row {FtBearing direction;double speed,error;std::uint16_t grid;};
    std::array<Row,capacity> rows{};
    unsigned n=0,grids=0;
    Time measured=now;
    double x=0,y=0,z=0,drift=0,span=double(maximum.count()),projected=0;
    const double travel=baseline?0.:elapsed(now,locked_)*max_speed/1000.;
    for(unsigned i=0;i<size_;++i) {
        const auto& s=sources_[i];
        if(s.slot!=slot_||now-s.measured>=freshness)continue;
        const double rf=double(dial_)+s.reference;
        if(baseline&&!qualified(s,now))continue;
        if(catalog_only&&!s.catalog_matched)continue;
        const auto bearing=ft_bearing(site_,s.grid,travel);
        if(!bearing)continue;
        if(std::none_of(rows.begin(),rows.begin()+n,[&](auto& r){return r.grid==s.grid;}))++grids;
        const double radial=(s.carrier-s.reference)*c/rf;
        const double error=(s.reference_error+s.error+2*baseband_ppm_*1e-6*s.reference)*c/rf;
        rows[n++]={*bearing,radial,error,s.grid};
        x+=bearing->east;y+=bearing->north;z+=radial;
        measured=std::min(measured,s.measured);
        drift=std::max(drift,s.excursion*c/rf);
        const double seconds_parked=elapsed(s.reference_at,s.first);
        span=std::min(span,seconds_parked);
        // A persistent differential slope can eventually mimic a coherent
        // vector even at rest. Allow each caller's measured endpoint drift
        // to continue over its own baseline-to-observation interval.
        const double slope=std::abs(s.reference-s.initial)/seconds_parked;
        projected=std::max(projected,slope*elapsed(s.measured,s.reference_at)*c/rf);
    }
    if(n<5||grids<4)return {};
    x/=n;y/=n;z/=n;
    double xx=0,xy=0,yy=0,xz=0,yz=0;
    for(unsigned i=0;i<n;++i) {
        const auto& r=rows[i];
        const double dx=r.direction.east-x,dy=r.direction.north-y,dz=r.speed-z;
        xx+=dx*dx;xy+=dx*dy;yy+=dy*dy;xz+=dx*dz;yz+=dy*dz;
    }
    const double weakest=.5*(xx+yy-std::hypot(xx-yy,2*xy));
    if(weakest<.12*n)return {};
    if(baseline)return Result{0,0,0,0,0,drift,span,0,n,measured,now,catalog_only};
    const double det=xx*yy-xy*xy;
    const double east=(xz*yy-yz*xy)/det,north=(yz*xx-xz*xy)/det;
    const double speed=std::hypot(east,north),common=z-east*x-north*y;
    if(speed>max_speed||std::abs(common)>2*c*shift_ppm_*1e-6)return {};
    double squared=0;
    for(unsigned i=0;i<n;++i) {
        const auto& r=rows[i];
        const double residual=std::abs(r.speed-common-east*r.direction.east-north*r.direction.north);
        const double allowance=r.error+speed*2*std::sin(.5*r.direction.uncertainty_rad);
        if(residual>allowance)return {}; // retuned or inconsistent sender
        squared+=allowance*allowance;
    }
    const double error=std::sqrt(squared/weakest);
    const double baseline_drift=catalog_only?catalog_parked_drift_:parked_drift_;
    const double baseline_span=catalog_only?catalog_span_:span_;
    const double gate=drift_factor*std::max(baseline_drift,projected);
    if(error>=.75*speed||speed-error<=gate)return {};
    double course=std::atan2(east,north)*180./std::numbers::pi;
    if(course<0)course+=360.;
    return Result{east,north,speed,course,error,baseline_drift,baseline_span,gate,n,measured,
                  std::min(measured+freshness,locked_+lifetime),catalog_only};
}

std::optional<FtMotion::Result> FtMotion::confirmation(const FitTrack& track) const {
    if(!track.current)return {};
    if(track.previous) {
        const auto& a=*track.previous;const auto& b=*track.current;
        const auto dt=b.measured-a.measured;
        if(dt>=seconds(5)&&dt<=seconds(40)&&
           std::hypot(a.east_m_s-b.east_m_s,a.north_m_s-b.north_m_s)<=std::max(1.5,.25*b.speed_m_s))
            return b;
    }
    return {};
}

bool FtMotion::catalog_can_override(const Result& ordinary,const Result& catalog) {
    const auto separation=std::hypot(ordinary.east_m_s-catalog.east_m_s,
                                    ordinary.north_m_s-catalog.north_m_s);
    // These are engineering allowances, not calibrated probabilities. A
    // historical grid may replace the broader fit only for a large vector
    // separation that exceeds both fits' uncertainty and parked drift.
    const auto allowance=std::max(10.,1.5*(ordinary.uncertainty_m_s+
        catalog.uncertainty_m_s+ordinary.drift_gate_m_s+catalog.drift_gate_m_s));
    return catalog.senders>=5&&catalog.uncertainty_m_s<=ordinary.uncertainty_m_s&&
        separation>allowance;
}

bool FtMotion::advance(Time now) {
    if(!active())return false;
    if(now<began_) {end(State::changed);return true;}
    if(recording()) {
        if(dirty_&&now<=began_+maximum&&now>=began_+minimum) {
            dirty_=false;
            // All stable callers share the parked baseline. Catalog
            // membership never shrinks the usable reference population.
            auto base=fit(now,true,false);
            auto catalog_base=fit(now,true,true);
            if(base||catalog_base) {
                const auto last=std::remove_if(sources_.begin(),sources_.begin()+size_,
                    [&](const Source& s){return !qualified(s,now);});
                size_=static_cast<unsigned>(last-sources_.begin());
                ordinary_baseline_valid_=base.has_value();
                catalog_baseline_valid_=catalog_base.has_value();
                if(base) {
                    parked_drift_=base->parked_drift_m_s;span_=base->parked_span_s;
                }
                if(catalog_base) {
                    catalog_parked_drift_=catalog_base->parked_drift_m_s;
                    catalog_span_=catalog_base->parked_span_s;
                }
                locked_=now;state_=State::tracking;return true;
            }
        }
        if(now>=began_+maximum) {end(State::timeout);return true;}
        return false;
    }
    if(now<locked_||now>=locked_+lifetime) {end(State::expired);return true;}
    bool expiry_event=false;
    auto retire_expired=[&](FitTrack& track) {
        const auto result=confirmation(track);
        if(result&&now>=result->expires) {track={};expiry_event=true;}
    };
    retire_expired(ordinary_);retire_expired(catalog_);
    if(!dirty_)return expiry_event;
    const auto old=estimate(now);
    dirty_=false;
    auto update=[&](FitTrack& track,bool catalog_only) {
        // Sparse opposite-parity slots provide no test. A full but
        // inconsistent slot withdraws only this population's vector.
        const auto count=std::count_if(sources_.begin(),sources_.begin()+size_,[&](const Source& s) {
            return s.slot==slot_&&now-s.measured<freshness&&(!catalog_only||s.catalog_matched);
        });
        if(count<5)return;
        const auto next=fit(now,false,catalog_only);
        if(!next) {track={};return;}
        if(track.current&&track.current_slot!=slot_)track.previous=track.current;
        track.current=next;
        track.current_slot=slot_;
    };
    if(ordinary_baseline_valid_)update(ordinary_,false);
    if(catalog_baseline_valid_)update(catalog_,true);
    return expiry_event||old!=estimate(now);
}

void FtMotion::exclude(std::uint32_t station) {
    if(!station)return;
    for(unsigned i=0;i<size_;++i)if(sources_[i].id==station) {
        std::move(sources_.begin()+i+1,sources_.begin()+size_,sources_.begin()+i);
        --size_;
        ordinary_={};catalog_={};
        dirty_=state_==State::tracking;
        return;
    }
}

std::optional<FtMotion::Result> FtMotion::estimate(Time now) const {
    const auto live=[&](const FitTrack& track) {
        auto v=confirmation(track);
        if(v&&(now<v->measured||now>=v->expires))v.reset();
        return v;
    };
    const auto ordinary=live(ordinary_),catalog=live(catalog_);
    if(!ordinary)return catalog;
    // A different epoch may reflect a real turn or acceleration.
    if(catalog&&ordinary_.current_slot==catalog_.current_slot&&
       catalog_can_override(*ordinary,*catalog))return catalog;
    return ordinary;
}
std::string FtMotion::status(Time now) const {
    switch(state_) {
    case State::idle:return {};
    case State::changed:return "Motion reset · receiver or tuning changed.";
    case State::timeout:return "Parked reference timed out after 180 s.\nToo few stable, separated bearings.";
    case State::expired:return "Reference expired · record again when parked.";
    case State::parked: {
        const auto usable=std::count_if(sources_.begin(),sources_.begin()+size_,
            [&](const auto& s){return s.slot==slot_;});
        const auto ready=std::count_if(sources_.begin(),sources_.begin()+size_,
            [&](const auto& s){return qualified(s,now);});
        return "Stay parked · "+std::to_string(std::max(0,int(std::ceil(elapsed(began_+maximum,now)))))+
            " s left · "+std::to_string(usable)+" local callers\n"+std::to_string(ready)+
            " spanning ≥30 s · need 5 across bearings.";
    }
    case State::tracking: {
        const auto vector=estimate(now);
        const bool comparison=vector?vector->catalog_supported:!ordinary_baseline_valid_;
        const auto span=comparison?catalog_span_:span_;
        const auto drift=comparison?catalog_parked_drift_:parked_drift_;
        const auto count=comparison?std::count_if(sources_.begin(),sources_.begin()+size_,
            [](const Source& s){return s.catalog_matched;}):size_;
        return "Parked reference ready · "+tenths(span)+" s · "+std::to_string(count)+
            " callers\nDrift floor ×2.25 ≈ "+tenths(drift*drift_factor)+" m/s"+
            (vector?"":"\nNeed consistent motion in 2 later slots.");
    }
    }
    return {};
}
}
