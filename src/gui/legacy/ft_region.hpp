#pragma once

#include "datapump/satellite/orbit.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>

namespace datapump::gui::legacy_ui {

// A deliberately coarse listening-site prior from standard FT grid fields.
// The locator is the transmitting station's claim. HF propagation cannot
// turn a heard-station centroid into the receiver's location, so HF results
// are advisory only. Closely clustered terrestrial VHF/UHF reports can
// support a broad local search region, still with a large uncertainty radius.
class FtRegion {
    using Time=std::chrono::steady_clock::time_point;
    static constexpr std::size_t capacity=64;
    static constexpr auto lifetime=std::chrono::minutes(15);
    struct Row {
        std::uint32_t station=0;
        std::uint16_t grid=0;
        std::uint64_t dial=0;
        std::int64_t slot=0;
        Time measured{};
        struct Slot {std::int64_t id;Time measured;};
        std::array<Slot,5> slots{};
        unsigned nslots=0;
    };
    // Never reserve room for listed callers in the ordinary population.
    // Keep a separate bounded VHF/UHF comparison even on crowded bands.
    struct History {
        std::array<Row,capacity> rows{};
        unsigned size=0;
    };
    History all_,matched_;

public:
    static std::optional<satellite::Site> center(std::uint16_t grid) noexcept {
        if(grid<1||grid>32400)return {};
        unsigned n=grid-1;
        const unsigned sq_lat=n%10;n/=10;
        const unsigned sq_lon=n%10;n/=10;
        const unsigned field_lat=n%18;n/=18;
        const unsigned field_lon=n%18;
        return satellite::Site{-90.+field_lat*10.+sq_lat+.5,
            -180.+field_lon*20.+sq_lon*2.+1.,0};
    }
    static double distance_km(satellite::Site a,satellite::Site b) noexcept {
        constexpr double earth=6371.0088,rad=std::numbers::pi/180.;
        const double p1=a.latitude_deg*rad,p2=b.latitude_deg*rad;
        const double dp=(b.latitude_deg-a.latitude_deg)*rad;
        double dl=(b.longitude_deg-a.longitude_deg)*rad;
        if(dl>std::numbers::pi)dl-=2*std::numbers::pi;
        if(dl< -std::numbers::pi)dl+=2*std::numbers::pi;
        const double h=std::sin(dp/2)*std::sin(dp/2)+
            std::cos(p1)*std::cos(p2)*std::sin(dl/2)*std::sin(dl/2);
        return 2*earth*std::asin(std::sqrt(std::clamp(h,0.,1.)));
    }
private:
    static void expire(History& history,Time now) noexcept {
        auto& [rows_,size_]=history;
        for(unsigned i=0;i<size_;) {
            if(now<rows_[i].measured||now-rows_[i].measured>=lifetime) {
                std::move(rows_.begin()+i+1,rows_.begin()+size_,rows_.begin()+i);--size_;
            } else ++i;
        }
    }
public:
    struct Estimate {
        satellite::Site site;
        unsigned radius_miles=0;
        bool local=false;
        unsigned senders=0;
        bool corroborated=false;
        Time oldest{},newest{};
        bool catalog_supported=false;
        bool repeated=false;
    };
    void clear() noexcept {all_.size=matched_.size=0;}
    void exclude(std::uint32_t station) noexcept {
        remove(all_,station);remove(matched_,station);
    }
private:
    static void remove(History& history,std::uint32_t station) noexcept {
        auto& [rows_,size_]=history;
        for(unsigned i=0;i<size_;++i)if(rows_[i].station==station) {
            std::move(rows_.begin()+i+1,rows_.begin()+size_,rows_.begin()+i);--size_;return;
        }
    }
public:
    void observe(std::uint32_t station,std::uint16_t grid4,std::uint64_t dial_hz,
                 std::int64_t slot_ms,Time now,bool matched=false) noexcept {
        if(!station||station>=(1u<<28)||!center(grid4)||slot_ms<=0||now==Time{})return;
        const bool vhf=dial_hz>=144000000ULL&&dial_hz<1000000000ULL;
        const bool hf=dial_hz>=1800000ULL&&dial_hz<30000000ULL;
        if(!vhf&&!hf)return;
        add(all_,station,grid4,dial_hz,slot_ms,now,vhf);
        if(matched&&vhf)add(matched_,station,grid4,dial_hz,slot_ms,now,true);
        else if(!matched) {
            // A later live relocation retires that older local comparison
            // vote. It does not silence the operator or veto other reports.
            for(unsigned i=0;i<matched_.size;++i) {
                const auto& r=matched_.rows[i];
                if(r.station==station&&slot_ms>r.slot&&grid4!=r.grid) {
                    remove(matched_,station);break;
                }
            }
        }
    }
private:
    static void add(History& history,std::uint32_t station,std::uint16_t grid4,
                    std::uint64_t dial_hz,std::int64_t slot_ms,Time now,bool vhf) noexcept {
        auto& [rows_,size_]=history;
        // Independent senders in one slot can arrive out of timestamp
        // order. Do not evict a newer grid on a slightly earlier decode.
        auto latest=now;
        for(unsigned i=0;i<size_;++i)latest=std::max(latest,rows_[i].measured);
        if(latest-now>=lifetime)return;
        expire(history,latest);
        auto end=rows_.begin()+size_;
        auto it=std::find_if(rows_.begin(),end,[&](const auto& r){return r.station==station;});
        if(it==end) {
            if(size_==capacity) {
                // One crowded HF slot must not erase the local evidence
                // between 2 m and 70 cm visits. Share the fixed pool when
                // both populations are present, oldest first within a class.
                const auto local=[](const Row& r){return r.dial>=144000000ULL;};
                const auto n=std::count_if(rows_.begin(),end,local);
                const bool evict_local=n>capacity/2||(n==capacity/2&&vhf);
                it=std::min_element(rows_.begin(),end,[&](const auto& a,const auto& b) {
                    return local(a)!=local(b)?local(a)==evict_local:a.measured<b.measured;
                });
            } else it=rows_.begin()+size_++;
            *it=Row{};it->station=station;
        }
        auto& row=*it;
        if(row.nslots&&slot_ms<=row.slot)return;
        if(row.nslots&&((row.grid!=grid4)||
           ((row.dial>=144000000ULL)!=(dial_hz>=144000000ULL)))) {
            row.nslots=0;
        }
        row.grid=grid4;row.dial=dial_hz;row.slot=slot_ms;row.measured=now;
        if(row.nslots==row.slots.size()) {
            std::move(row.slots.begin()+1,row.slots.end(),row.slots.begin());--row.nslots;
        }
        row.slots[row.nslots++]={slot_ms,now};
    }
public:
    std::optional<Estimate> estimate(Time now,bool* conflict=nullptr) const noexcept {
        if(conflict)*conflict=false;
        if(now==Time{})return {};
        const auto& [rows_,size_]=all_;
        std::array<const Row*,capacity> vhf{},hf{};
        unsigned nv=0,nh=0;
        for(unsigned i=0;i<size_;++i) {
            const auto& r=rows_[i];
            if(now<r.measured||now-r.measured>=lifetime||r.nslots<1)continue;
            if(r.dial>=144000000ULL&&r.dial<1000000000ULL)vhf[nv++]=&r;
            else if(r.dial>=1800000ULL&&r.dial<30000000ULL)hf[nh++]=&r;
        }
        auto cluster=[&](const auto& candidates,unsigned count,double reach,unsigned min_senders,
                         unsigned min_grids,unsigned min_slots,bool local)->std::optional<Estimate> {
            if(count<min_senders)return {};
            unsigned best=0;
            std::optional<satellite::Site> best_origin;
            double best_spread=std::numeric_limits<double>::infinity();
            bool ambiguous=false;
            for(unsigned i=0;i<count;++i) {
                unsigned n=0;
                const auto origin=*center(candidates[i]->grid);
                double spread=0;
                for(unsigned j=0;j<count;++j)
                    if(const double distance=distance_km(origin,*center(candidates[j]->grid));distance<=reach) {
                        ++n;spread+=distance;
                    }
                if(n>best||(n==best&&spread<best_spread)) {
                    if(n>best)ambiguous=false;
                    else if(best_origin&&distance_km(origin,*best_origin)>reach)ambiguous=true;
                    best=n;best_origin=origin;best_spread=spread;
                } else if(n==best&&best_origin&&distance_km(origin,*best_origin)>reach)ambiguous=true;
            }
            if(best<min_senders||best*2<=count||!best_origin||ambiguous)return {};
            std::array<const Row*,capacity> core{};unsigned n=0;
            for(unsigned i=0;i<count;++i)
                if(distance_km(*best_origin,*center(candidates[i]->grid))<=reach)
                    core[n++]=candidates[i];
            std::array<std::uint16_t,capacity> grids{};unsigned ng=0;
            std::array<std::int64_t,capacity*5> slots{};unsigned ns=0;
            std::array<unsigned,capacity*5> votes{};
            std::array<unsigned,10> bands{};
            double x=0,y=0,z=0,max_km=0;
            for(unsigned i=0;i<n;++i) {
                const auto p=*center(core[i]->grid);constexpr double rad=std::numbers::pi/180.;
                const auto lat=p.latitude_deg*rad,lon=p.longitude_deg*rad;
                x+=std::cos(lat)*std::cos(lon);y+=std::cos(lat)*std::sin(lon);z+=std::sin(lat);
                if(std::find(grids.begin(),grids.begin()+ng,core[i]->grid)==grids.begin()+ng)grids[ng++]=core[i]->grid;
                const auto mhz=core[i]->dial/1000000;
                const unsigned band=local?(mhz<200?0:mhz<300?1:2):
                    mhz<2?0:mhz<4?1:mhz<6?2:mhz<9?3:mhz<13?4:mhz<16?5:
                    mhz<20?6:mhz<23?7:mhz<27?8:9;
                ++bands[band];
                for(unsigned j=0;j<core[i]->nslots;++j) {
                    const auto& slot=core[i]->slots[j];
                    if(now<slot.measured||now-slot.measured>=lifetime)continue;
                    const auto pos=std::find(slots.begin(),slots.begin()+ns,slot.id);
                    if(pos==slots.begin()+ns)slots[ns++]=slot.id;
                    ++votes[pos-slots.begin()];
                }
            }
            if(ng<min_grids||ns<min_slots)return {};
            // Only bands heard *inside* this cluster count. A remote DX
            // opening cannot corroborate a concentration on another band.
            if(!local&&std::count_if(bands.begin(),bands.end(),[](unsigned k){return k>0;})<3)return {};
            satellite::Site site{std::atan2(z,std::hypot(x,y))*180/std::numbers::pi,
                std::atan2(y,x)*180/std::numbers::pi,0};
            for(unsigned i=0;i<n;++i)max_km=std::max(max_km,distance_km(site,*center(core[i]->grid)));
            // Grid centers represent boxes approximately 110 km across in
            // mid-latitudes. Include that extent, propagation reach and a
            // deliberately coarse minimum radius.
            const auto miles=std::ceil((max_km+80.)/1.609344);
            const unsigned radius=static_cast<unsigned>(std::clamp(miles,local?200.:1000.,5000.));
            const bool corroborated=local&&n>=8&&ns>=3&&n*4>=count*3&&
                std::count_if(bands.begin(),bands.end(),[](unsigned k){return k>=3;})>=2;
            Time oldest=now,newest=Time::min();
            for(unsigned i=0;i<n;++i) {
                newest=std::max(newest,core[i]->measured);
                for(unsigned j=0;j<core[i]->nslots;++j) {
                    const auto ts=core[i]->slots[j].measured;
                    if(now>=ts&&now-ts<lifetime)oldest=std::min(oldest,ts);
                }
            }
            const bool repeated=std::count_if(votes.begin(),votes.begin()+ns,[](unsigned k){return k>=2;})>=2;
            return Estimate{site,radius,local,n,corroborated,oldest,newest,false,repeated};
        };
        const auto ordinary=cluster(vhf,nv,250.,5,3,2,true);
        // Search the same geometry independently on explicit grid matches.
        // Test for competing local quorums before the majority rule, so
        // extra invented stations cannot resolve a geographic contradiction.
        std::array<const Row*,capacity> known{};
        unsigned nk=0;
        for(unsigned i=0;i<matched_.size;++i) {
            const auto& r=matched_.rows[i];
            if(now>=r.measured&&now-r.measured<lifetime)known[nk++]=&r;
        }
        if(nk>=10) {
            std::array<satellite::Site,capacity> candidates{};unsigned nc=0;
            for(unsigned i=0;i<nk;++i) {
                const auto origin=*center(known[i]->grid);
                unsigned count=0,grids=0;
                std::array<std::uint16_t,capacity> squares{};
                bool diverse=false;
                for(unsigned j=0;j<nk;++j) {
                    const auto& r=*known[j];
                    if(distance_km(origin,*center(r.grid))>250.)continue;
                    ++count;
                    if(std::find(squares.begin(),squares.begin()+grids,r.grid)==squares.begin()+grids)
                        squares[grids++]=r.grid;
                    for(unsigned k=0;k<r.nslots;++k)
                        if(now>=r.slots[k].measured&&now-r.slots[k].measured<lifetime&&
                           r.slots[k].id!=known[i]->slot)diverse=true;
                }
                if(count<5||grids<3||!diverse)continue;
                for(unsigned j=0;j<nc;++j)if(distance_km(candidates[j],origin)>500.) {
                    if(ordinary)return ordinary;
                    if(conflict)*conflict=true;
                    return cluster(hf,nh,1800.,12,6,3,false);
                }
                candidates[nc++]=origin;
            }
        }
        if(auto v=cluster(known,nk,250.,5,3,2,true)) {
            if(ordinary) {
                // Require an uncovered gap beyond BOTH coarse radii.
                // A tighter, corroborated live region deserves priority.
                const double gap=distance_km(v->site,ordinary->site)-
                    (v->radius_miles+ordinary->radius_miles)*1.609344;
                if(v->senders<6||!v->repeated||v->radius_miles>ordinary->radius_miles||
                   (ordinary->corroborated&&!v->corroborated)||
                   gap<=std::max(250.,.5*v->radius_miles*1.609344))return ordinary;
            }
            v->catalog_supported=true;return v;
        }
        if(ordinary)return ordinary;
        // HF geography is only a propagation-shaped advisory, never a
        // receiver position against which to disqualify other solutions.
        return cluster(hf,nh,1800.,12,6,3,false);
    }
};

} // namespace datapump::gui::legacy_ui
