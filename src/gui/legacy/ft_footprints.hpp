#pragma once

#include "datapump/satellite/orbit.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>

namespace datapump::gui::legacy_ui {

// A deliberately broad receiver-region bound from repeated, accepted direct
// satellite FT4 receptions. Each observation says only that the receiver was
// somewhere beneath the satellite's radio horizon. It is not a GNSS fix.
class FtFootprints {
public:
    using Time=std::chrono::steady_clock::time_point;
    struct Estimate {
        satellite::Site site;
        unsigned radius_miles=0;
        unsigned senders=0;
        Time oldest{};
        Time newest{};
        bool catalog_supported=false;
    };

private:
    static constexpr std::size_t capacity=64;
    static constexpr auto lifetime=std::chrono::minutes(15);
    static constexpr double earth_km=6371.0088;
    static constexpr double radians=std::numbers::pi/180.;
    static constexpr double pad_miles=50.;
    struct Vec {double x=0,y=0,z=0;};
    struct Cap {
        unsigned norad=0;
        std::uint32_t station=0;
        std::int64_t slot=0;
        Time measured{};
        Vec center{};
        double cosine=0;
        double angle=0;
        bool matched=false;
    };
    std::array<Cap,capacity> rows_{};
    unsigned size_=0;
    mutable Time computed_{},valid_until_{};
    mutable std::optional<Estimate> cached_;
    mutable bool incompatible_=false;

    static Vec add(Vec a,Vec b) noexcept {return {a.x+b.x,a.y+b.y,a.z+b.z};}
    static Vec mul(Vec a,double v) noexcept {return {a.x*v,a.y*v,a.z*v};}
    static double dot(Vec a,Vec b) noexcept {return a.x*b.x+a.y*b.y+a.z*b.z;}
    static Vec cross(Vec a,Vec b) noexcept {
        return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
    }
    static double norm(Vec a) noexcept {return std::sqrt(dot(a,a));}
    static std::optional<Vec> unit(Vec a) noexcept {
        const auto n=norm(a);
        if(!std::isfinite(n)||n<1e-12)return {};
        return mul(a,1./n);
    }
    static Vec to_vec(double lat,double lon) noexcept {
        lat*=radians;lon*=radians;
        const auto c=std::cos(lat);
        return {c*std::cos(lon),c*std::sin(lon),std::sin(lat)};
    }
    static satellite::Site to_site(Vec p) noexcept {
        return {std::atan2(p.z,std::hypot(p.x,p.y))/radians,
                std::atan2(p.y,p.x)/radians,0};
    }
    static double angle(Vec a,Vec b) noexcept {
        return std::acos(std::clamp(dot(a,b),-1.,1.));
    }
    static double miles(double angle_rad) noexcept {return angle_rad*earth_km/1.609344;}
    static bool valid(const satellite::Position& p) noexcept {
        return std::isfinite(p.latitude_deg)&&std::isfinite(p.longitude_deg)&&
            std::isfinite(p.altitude_km)&&p.latitude_deg>=-90&&p.latitude_deg<=90&&
            p.longitude_deg>=-180&&p.longitude_deg<=180&&p.altitude_km>=100&&
            p.altitude_km<=2500;
    }
    void expire(Time now) noexcept {
        for(unsigned i=0;i<size_;) {
            if(now<rows_[i].measured||now-rows_[i].measured>=lifetime) {
                std::move(rows_.begin()+i+1,rows_.begin()+size_,rows_.begin()+i);
                --size_;
            } else ++i;
        }
    }
public:
    static bool reachable(const satellite::Position& p,satellite::Site site) noexcept {
        // Include the half diagonal of a four-character locator plus
        // allowance for orbit, time and horizon errors. No range fix.
        return valid(p)&&angle(to_vec(p.latitude_deg,p.longitude_deg),
            to_vec(site.latitude_deg,site.longitude_deg))<=
            std::acos(earth_km/(earth_km+p.altitude_km))+250./earth_km;
    }
    void clear() noexcept {size_=0;valid_until_={};}
    void exclude(std::uint32_t station) noexcept {
        auto end=rows_.begin()+size_;
        auto last=std::remove_if(rows_.begin(),end,[&](const auto& r){return r.station==station;});
        if(last!=end){size_=static_cast<unsigned>(last-rows_.begin());valid_until_={};}
    }
    bool observe(unsigned norad,std::uint32_t station,std::int64_t slot_ms,
                 const satellite::Position& position,Time measured,bool matched=false) noexcept {
        if(!norad||norad>999999||!station||station>=(1u<<28)||slot_ms<=0||
           measured==Time{}||!valid(position))return false;
        Time newest=measured;
        for(unsigned i=0;i<size_;++i)newest=std::max(newest,rows_[i].measured);
        if(newest-measured>=lifetime)return false;
        valid_until_={};
        expire(newest);
        for(unsigned i=0;i<size_;++i)
            if(rows_[i].norad==norad&&rows_[i].station==station&&rows_[i].slot==slot_ms) {
                if(!matched||rows_[i].matched)return false;
                rows_[i].matched=true;return true;
            }
        if(size_==capacity) {
            const auto oldest=std::min_element(rows_.begin(),rows_.end(),
                [](const auto& a,const auto& b){return a.measured<b.measured;});
            std::move(oldest+1,rows_.begin()+size_,oldest);
            --size_;
        }
        const auto h=position.altitude_km/earth_km;
        // Geometric horizon on a sphere. The padding is a heuristic and
        // cannot bound orbit error, refraction or a misidentified relay.
        const auto radius=std::acos(1./(1.+h));
        auto& row=rows_[size_++];
        row={norad,station,slot_ms,measured,to_vec(position.latitude_deg,
            position.longitude_deg),std::cos(radius),radius,matched};
        return true;
    }

    std::optional<Estimate> estimate(Time now,bool* conflict=nullptr) const noexcept {
        if(conflict)*conflict=false;
        if(now==Time{}||size_<3)return {};
        if(now>=computed_&&now<valid_until_) {
            if(conflict)*conflict=incompatible_;
            return cached_;
        }
        computed_=now;
        valid_until_=Time::max();
        for(unsigned i=0;i<size_;++i) {
            const auto t=rows_[i].measured;
            if(now<t)valid_until_=std::min(valid_until_,t);
            else if(now-t<lifetime)valid_until_=std::min(valid_until_,t+lifetime);
        }
        // Keep the all-traffic candidate whenever its existing geometry and
        // diversity checks pass. The catalog is a fallback for a population
        // whose combined caps cannot produce a usable result.
        incompatible_=false;
        cached_=intersection(now,false);
        if(!cached_)cached_=intersection(now,true);
        if(conflict)*conflict=incompatible_;
        return cached_;
    }
private:
    std::optional<Estimate> intersection(Time now,bool catalog_only) const noexcept {
        std::array<const Cap*,capacity> valid_rows{};
        unsigned count=0,sender_count=0,slot_count=0;
        std::array<std::uint32_t,capacity> senders{};
        std::array<std::int64_t,capacity> slots{};
        Time oldest=Time::max(),newest{};
        for(unsigned i=0;i<size_;++i) {
            const auto& r=rows_[i];
            if(catalog_only&&!r.matched)continue;
            if(now<r.measured||now-r.measured>=lifetime)continue;
            valid_rows[count++]=&r;
            oldest=std::min(oldest,r.measured);newest=std::max(newest,r.measured);
            if(std::find(senders.begin(),senders.begin()+sender_count,r.station)==senders.begin()+sender_count)
                senders[sender_count++]=r.station;
            if(std::find(slots.begin(),slots.begin()+slot_count,r.slot)==slots.begin()+slot_count)
                slots[slot_count++]=r.slot;
        }
        if(count<3||sender_count<2||slot_count<3||newest-oldest<std::chrono::seconds(60))return {};

        std::array<Cap,capacity> caps{};unsigned n=0;
        for(unsigned i=0;i<count;++i) {
            const auto& r=*valid_rows[i];
            bool duplicate=false;
            for(unsigned j=0;j<n;++j)
                if(angle(caps[j].center,r.center)<1e-7&&std::abs(caps[j].cosine-r.cosine)<1e-8)
                    {duplicate=true;break;}
            if(!duplicate)caps[n++]=r;
        }
        if(n<2)return {};
        double diversity=0;
        for(unsigned i=0;i<n;++i)for(unsigned j=i+1;j<n;++j)
            diversity=std::max(diversity,angle(caps[i].center,caps[j].center));
        if(miles(diversity)<180.)return {};

        // Visit all feasible boundary candidates twice. This avoids a large
        // temporary array on the GUI thread's stack.
        auto visit_candidates=[&](auto&& visitor) noexcept {
          auto add_candidate=[&](Vec p) noexcept {
            const auto q=unit(p);if(!q)return;
            for(unsigned i=0;i<n;++i)if(dot(caps[i].center,*q)+1e-10<caps[i].cosine)return;
            visitor(*q);
          };
          for(unsigned i=0;i<n;++i)add_candidate(caps[i].center);
          for(unsigned i=0;i<n;++i)for(unsigned j=i+1;j<n;++j) {
            const auto d=dot(caps[i].center,caps[j].center);
            const auto den=1.-d*d;
            if(den<1e-12)continue;
            const auto a=(caps[i].cosine-d*caps[j].cosine)/den;
            const auto b=(caps[j].cosine-d*caps[i].cosine)/den;
            const auto base=add(mul(caps[i].center,a),mul(caps[j].center,b));
            const auto rem=1.-dot(base,base);
            if(rem< -1e-10)continue;
            const auto normal=unit(cross(caps[i].center,caps[j].center));
            if(!normal)continue;
            const auto height=std::sqrt(std::max(0.,rem));
            add_candidate(add(base,mul(*normal,height)));
            if(height>1e-9)add_candidate(add(base,mul(*normal,-height)));
          }
        };
        Vec sum{};unsigned nc=0;
        visit_candidates([&](Vec p){sum=add(sum,p);++nc;});
        if(nc==0){incompatible_=catalog_only;return {};}
        const auto center=unit(sum);if(!center)return {};
        double extent=0;
        visit_candidates([&](Vec p){extent=std::max(extent,angle(*center,p));});
        // For a chosen center, the farthest point on each entire cap circle
        // is an extremum unless another cap clips it. Clipped extrema occur
        // at a pairwise boundary intersection already included above.
        for(unsigned i=0;i<n;++i) {
            const auto projection=add(*center,mul(caps[i].center,-dot(*center,caps[i].center)));
            auto direction=unit(mul(projection,-1.));
            if(!direction) {
                // If the chosen center coincides with this cap's center,
                // every point on the cap boundary is equally distant.
                Vec axis=std::abs(caps[i].center.x)<.8?Vec{1,0,0}:Vec{0,1,0};
                direction=unit(add(axis,mul(caps[i].center,-dot(axis,caps[i].center))));
            }
            if(direction) {
                const auto p=unit(add(mul(caps[i].center,caps[i].cosine),
                                      mul(*direction,std::sin(caps[i].angle))));
                if(p) {
                    bool inside=true;
                    for(unsigned j=0;j<n;++j)if(dot(caps[j].center,*p)+1e-10<caps[j].cosine)
                        {inside=false;break;}
                    if(inside)extent=std::max(extent,angle(*center,*p));
                }
            }
        }
        const auto radius_miles=std::ceil(miles(extent)+pad_miles);
        if(!std::isfinite(radius_miles)||radius_miles>100000)return {};
        return Estimate{to_site(*center),static_cast<unsigned>(radius_miles),sender_count,oldest,newest,catalog_only};
    }
};

} // namespace datapump::gui::legacy_ui
