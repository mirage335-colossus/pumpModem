#pragma once
#include "../oscillator_access.hpp"
#include "ft_catalog.hpp"
#include "ft_region.hpp"
#include "ft_motion.hpp"
#include "ft_footprints.hpp"
#include "../ui_contract.hpp"
#include "datapump/legacy/ftx.hpp"
#include "datapump/legacy/monitor.hpp"
#include "datapump/legacy/session.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>

namespace datapump::gui::legacy_ui {

// One vote per sender, regardless of the number of decodes, bands or
// retransmissions. A packed standard callsign is only a diversity hint.
// Never retain message bytes or interpret received text as a clock value.
class FtSurvey {
    using Time=OscillatorAccess::Time;
    using Anchor=legacy::TimeCorrection;
    static constexpr auto lifetime=std::chrono::minutes(15);
    static constexpr unsigned capacity=16;
    // Only a gross same-slot timing collision can trigger this hold.
    // A historical locator is never grounds for quarantining a sender.
    struct Dispute {std::uint32_t station=0;Time at{};};
    std::array<Dispute,128> disputes_{};
    struct Frame {
        Anchor anchor;
        Time measured;
        std::int64_t slot;
        std::uint64_t dial;
        unsigned relay;
        bool ft4=false;
        double value,error;
        bool matched=false;
        std::uint16_t grid=0;
    };
    struct Row {
        std::uint32_t station=0;
        std::uint64_t id=0;
        std::array<Frame,5> frames{};
        unsigned n=0;
        bool selected=false;
        std::optional<bool> manual;
        const Frame& last() const {return frames[n-1];}
        Frame median() const {
            auto sorted=frames;
            for(unsigned i=1;i<n;++i)
                for(unsigned j=i;j&&sorted[j].value<sorted[j-1].value;--j)
                    std::swap(sorted[j],sorted[j-1]);
            auto m=sorted[n/2];
            m.matched=std::all_of(frames.begin(),frames.begin()+n,[](const auto& f){return f.matched;});
            if(n%2==0)m.value=(m.value+sorted[n/2-1].value)*.5;
            // Repeating one sender never averages down its oscillator error.
            m.error=std::max(m.error,(sorted[n-1].value-sorted[0].value)*.5);
            return m;
        }
    };
    static std::string number(double x) {
        char buf[40];std::snprintf(buf,sizeof(buf),"%+.2f",x);return buf;
    }
public:
    static constexpr double max_phase_error_ms=250.;
    struct Result {
        double value=0,error=0;
        Time oldest=Time::max();
        unsigned count=0;
        bool diverse=false;
        Time newest=Time::min();
        bool catalog_supported=false;
        bool usable_phase() const {
            return count>=3&&diverse&&std::isfinite(value)&&std::abs(value)<=1000&&
                   std::isfinite(error)&&error<=max_phase_error_ms;
        }
        bool operator==(const Result&) const =default;
    };
private:
    class Pool {
        std::array<Row,capacity> rows_{};
        unsigned size_=0;
        std::uint64_t serial_=0;
        const bool audio_;
        const bool catalog_;
        // Compare station medians. A strict majority must occupy one
        // compact interval, without choosing between disjoint tied groups.
        void suggest() {
            std::array<double,capacity> values{},errors{};
            for(unsigned i=0;i<size_;++i) {
                const auto m=rows_[i].median();
                values[i]=m.value;errors[i]=m.error;
            }
            // Downlink correction cannot remove the unknown uplink
            // velocity. A satellite pass must not swamp better local
            // sample-scale evidence from terrestrial callers.
            const auto terrestrial=std::count_if(rows_.begin(),rows_.begin()+size_,
                [](const auto& r){return !r.last().relay;});
            const auto eligible=[&](unsigned i) {
                return !audio_||terrestrial<3||!rows_[i].last().relay;
            };
            std::array<double,capacity> sorted{};
            unsigned count=0;
            for(unsigned i=0;i<size_;++i)if(eligible(i))sorted[count++]=values[i];
            std::sort(sorted.begin(),sorted.begin()+count);
            const double span=audio_?16.:200.; // ppm or ms, peak to peak
            // Two separated, independently qualifying catalog groups can
            // include copied identities. Neither gets a tie-break by volume.
            bool conflict=false;
            std::optional<double> first_high;
            unsigned best=0;
            double low=0,high=0;
            for(unsigned i=0;i<count;++i) {
                unsigned j=i+1;
                while(j<count&&sorted[j]-sorted[i]<=span)++j;
                if(catalog_&&j-i>=3) {
                    std::int64_t first=0;
                    bool diverse=false;
                    for(unsigned k=0;k<size_;++k)if(eligible(k)&&values[k]>=sorted[i]&&values[k]<=sorted[j-1]) {
                        for(unsigned m=0;m<rows_[k].n;++m) {
                            const auto slot=rows_[k].frames[m].slot;
                            if(first&&first!=slot)diverse=true;
                            first=slot;
                        }
                    }
                    if(diverse) {
                        if(first_high&&sorted[i]-*first_high>span)conflict=true;
                        if(!first_high)first_high=sorted[j-1];
                    }
                }
                if(j-i>best) {
                    best=j-i;low=sorted[i];high=sorted[j-1];
                } else if(j-i==best) {
                    // Adjacent timing bins can tie on the two fringes of
                    // an otherwise clear majority. Keep only their common
                    // core. Disjoint alternatives have no such core.
                    low=std::max(low,sorted[i]);high=std::min(high,sorted[j-1]);
                }
            }
            // A coarse symbol-time estimate can be inside the majority
            // interval yet too uncertain at its edge. Remove all such
            // fringes symmetrically, then recheck the original denominator,
            // slot diversity and the new mean. No alternate cluster search.
            std::array<bool,capacity> core{};
            for(unsigned i=0;i<size_;++i)core[i]=eligible(i)&&values[i]>=low&&values[i]<=high;
            if(!audio_)for(unsigned pass=0;pass<size_;++pass) {
                double sum=0;unsigned n=0;
                for(unsigned i=0;i<size_;++i)if(core[i]) {sum+=values[i];++n;}
                if(n<3||n*2<=count)break;
                const double mean=sum/n;
                bool changed=false;
                for(unsigned i=0;i<size_;++i)if(core[i]&&errors[i]+std::abs(values[i]-mean)>max_phase_error_ms) {
                    core[i]=false;changed=true;
                }
                if(!changed)break;
            }
            std::int64_t first=0;
            bool multiple=false;
            unsigned agreement=0;
            for(unsigned i=0;i<size_;++i)if(core[i]) {
                ++agreement;
                for(unsigned j=0;j<rows_[i].n;++j) {
                    const auto slot=rows_[i].frames[j].slot;
                    if(first&&first!=slot)multiple=true;
                    first=slot;
                }
            }
            const bool consensus=!conflict&&agreement>=3&&agreement*2>count&&multiple;
            for(unsigned i=0;i<size_;++i) {
                auto& row=rows_[i];
                row.selected=row.manual.value_or(consensus&&core[i]);
            }
        }
    public:
        Pool(bool audio,bool catalog):audio_(audio),catalog_(catalog) {}
        bool manual() const {
            return std::any_of(rows_.begin(),rows_.begin()+size_,[](const Row& r){return r.manual.has_value();});
        }
        unsigned terrestrial() const {
            return std::count_if(rows_.begin(),rows_.begin()+size_,[](const Row& r){return !r.last().relay;});
        }
        // The ordinary quorum is sufficient for a fallback. Overriding
        // a usable majority requires additional independent evidence.
        bool strong() const {
            std::array<std::uint16_t,capacity> grids{};
            std::array<std::int64_t,capacity*5> slots{};
            std::array<unsigned,capacity*5> votes{};
            unsigned ng=0,ns=0,n=0;
            for(unsigned i=0;i<size_;++i)if(rows_[i].selected) {
                const auto& r=rows_[i];++n;
                const auto grid=r.last().grid;
                if(grid&&std::find(grids.begin(),grids.begin()+ng,grid)==grids.begin()+ng)grids[ng++]=grid;
                for(unsigned j=0;j<r.n;++j) {
                    const auto slot=r.frames[j].slot;
                    auto pos=std::find(slots.begin(),slots.begin()+ns,slot);
                    if(pos==slots.begin()+ns)slots[ns++]=slot;
                    ++votes[pos-slots.begin()];
                }
            }
            return n>=5&&ng>=3&&std::count_if(votes.begin(),votes.begin()+ns,[](unsigned k){return k>=2;})>=2;
        }
        std::string id(const Row& r) const {
            return (catalog_?"ft-grid-":"ft-")+std::to_string(r.id);
        }
        void clear() {size_=0;}
        void exclude(std::uint32_t station) {
            for(unsigned i=0;i<size_;++i)if(rows_[i].station==station) {
                std::move(rows_.begin()+i+1,rows_.begin()+size_,rows_.begin()+i);
                --size_;suggest();return;
            }
        }
        void retire_old_grid(std::uint32_t station,const Frame& f) {
            for(unsigned i=0;i<size_;++i)if(rows_[i].station==station) {
                const auto& last=rows_[i].last();
                if(last.slot<f.slot&&last.grid!=f.grid)exclude(station);
                return;
            }
        }
        unsigned count() const {return size_;}
        bool add(std::uint32_t station,const Frame& f) {
            auto end=rows_.begin()+size_;
            auto it=std::find_if(rows_.begin(),end,[&](auto& r){return r.station==station;});
            if(it==end) {
                if(size_==capacity) {
                    it=std::min_element(rows_.begin(),end,[](auto& a,auto& b) {
                        if(bool(a.manual)!=bool(b.manual))return !a.manual;
                        return a.last().measured<b.last().measured;
                    });
                    if(it->manual||it->last().slot>=f.slot)return false;
                    // A single crowded slot must not evict every station
                    // from the previous slot and destroy time diversity.
                    if(std::count_if(rows_.begin(),end,[&](const auto& r) {
                           return r.last().slot==f.slot;
                       })>=capacity/2)return false;
                } else ++size_;
                *it=Row{};it->station=station;it->id=++serial_;
            }
            auto& r=*it;
            if(r.n&&(r.manual||r.last().slot>f.slot))return false;
            if(audio_&&r.n&&bool(r.last().relay)!=bool(f.relay)) {
                if(f.relay)return false;
                r.n=0;
            }
            if(r.n&&r.last().slot==f.slot)return false;
            if(r.n==r.frames.size()) {
                std::move(r.frames.begin()+1,r.frames.end(),r.frames.begin());--r.n;
            }
            r.frames[r.n++]=f;
            suggest();return true;
        }
        bool expire(Time now,Anchor pair) {
            bool changed=false;
            for(unsigned i=0;i<size_;) {
                auto& r=rows_[i];
                auto end=std::remove_if(r.frames.begin(),r.frames.begin()+r.n,[&](const Frame& f) {
                    return now<f.measured||now-f.measured>=lifetime||
                        (!audio_&&pair.wall_us>=0&&std::abs(f.anchor.offset_at(pair)-f.anchor.delta_us)>50000);
                });
                if(end!=r.frames.begin()+r.n)changed=true;
                r.n=static_cast<unsigned>(end-r.frames.begin());
                if(r.n)++i;
                else {std::move(rows_.begin()+i+1,rows_.begin()+size_,rows_.begin()+i);--size_;}
            }
            if(changed)suggest();
            return changed;
        }
        bool toggle(std::string_view id) {
            for(unsigned i=0;i<size_;++i)if(id==this->id(rows_[i])) {
                auto& r=rows_[i];r.selected=!r.selected;r.manual=r.selected;return true;
            }
            return false;
        }
        bool conflicting_phase(std::uint32_t station,const Frame& f) const {
            for(unsigned i=0;i<size_;++i)if(rows_[i].station==station) {
                const auto& r=rows_[i];
                for(unsigned j=0;j<r.n;++j) {
                    const auto& g=r.frames[j];
                    if(g.slot==f.slot&&g.ft4==f.ft4&&g.dial==f.dial&&g.relay==f.relay&&
                       std::abs(g.value-f.value)>std::max(500.,1.5*(g.error+f.error)))return true;
                }
            }
            return false;
        }
        Result result() const {
            Result out;
            std::int64_t first=0;
            for(unsigned i=0;i<size_;++i)if(rows_[i].selected) {
                const auto& r=rows_[i];const auto m=r.median();
                out.value+=m.value;++out.count;
                out.oldest=std::min(out.oldest,r.frames[0].measured);
                out.newest=std::max(out.newest,r.last().measured);
                for(unsigned j=0;j<r.n;++j) {
                    if(first&&first!=r.frames[j].slot)out.diverse=true;
                    first=r.frames[j].slot;
                }
            }
            if(!out.count)return out;
            out.value/=out.count;
            out.catalog_supported=catalog_;
            for(unsigned i=0;i<size_;++i)if(rows_[i].selected) {
                const auto m=rows_[i].median();
                out.error=std::max(out.error,m.error+std::abs(m.value-out.value));
            }
            return out;
        }
        void automatic() {
            for(unsigned i=0;i<size_;++i)rows_[i].manual.reset();
            suggest();
        }
        std::span<const Anchor> selection(std::array<Anchor,capacity>& dst) const {
            unsigned n=0;
            if(!audio_)for(unsigned i=0;i<size_;++i)if(rows_[i].selected) {
                const auto m=rows_[i].median();
                auto a=m.anchor;
                a.delta_us=std::llround(1000*m.value);
                dst[n++]=a;
            }
            return {dst.data(),n};
        }
        void publish(ui::FieldState& field) const {
            field.records.clear();field.selected.clear();
            for(unsigned i=0;i<size_;++i) {
                const auto& r=rows_[i];const auto m=r.median();
                ui::Record row;row.id=id(r);
                row.cells.push_back({std::string(r.selected?"[x] ":"[ ] ")+(m.ft4?"FT4":"FT8")+" · "+
                    number(m.value)+(audio_?" ppm":" ms")+" · #"+std::to_string(r.station),5,0,-5,17,12,
                    r.selected?ui::TextTone::positive:ui::TextTone::normal});
                row.cells.push_back({(m.relay?"NORAD "+std::to_string(m.relay):std::to_string(m.dial)+" Hz")+
                    " · "+std::to_string(r.n)+(r.n==1?" slot · ±":" slots · ±")+number(m.error).substr(1)+(audio_?" ppm":" ms")+
                    (m.matched?" · grid match":""),
                    5,17,-5,16,11,ui::TextTone::muted});
                field.records.push_back(std::move(row));
            }
        }
        std::string preview() const {
            const auto r=result();
            std::string text=audio_?"FT baseband estimate · RF unchanged":"FT slot phase · nearest cycle only";
            if(!size_)return text+(audio_?"\nWaiting for resolved waveform spacing.":"\nWaiting for live FT slot measurements.");
            if(!r.count)return text+"\nNo selection · need agreement from\n3 senders across 2 or more slots.";
            return text+"\n"+number(r.value)+(audio_?" ppm":" ms")+" · "+std::to_string(r.count)+
                " selected\n"+(audio_?"Estimated ±"+number(r.error).substr(1)+" ppm":"Includes station and path delay.");
        }
    };
public:
    class List {
        // Both pools have the ordinary per-sender, slot and time limits.
        // A crowded band cannot erase the comparison sample or reserve
        // seats in the ordinary population merely by copying listed calls.
        Pool all_,matched_;
        const bool audio_;
        bool use_catalog() const {
            if(all_.manual())return false;
            if(matched_.manual())return true;
            const auto broad=all_.result(),reference=matched_.result();
            const auto usable=[&](const Result& x) {
                if(!audio_)return x.usable_phase();
                return x.count>=3&&x.diverse&&std::isfinite(x.value)&&std::isfinite(x.error)&&x.error<50;
            };
            if(!usable(reference))return false;
            if(audio_&&all_.terrestrial()>=3&&matched_.terrestrial()<3)return false;
            if(!usable(broad))return true;
            // Historical QTH cannot establish a sender clock. Allow for
            // scheduling, channel delay and the uncertainty of both fits.
            const double limit=std::max(audio_?32.:500.,1.5*(broad.error+reference.error));
            return std::abs(broad.value-reference.value)>limit&&reference.error<=broad.error&&
                   matched_.strong();
        }
        const Pool& active() const {return use_catalog()?matched_:all_;}
    public:
        explicit List(bool audio):all_(audio,false),matched_(audio,true),audio_(audio) {}
        void clear() {all_.clear();matched_.clear();}
        void exclude(std::uint32_t id) {all_.exclude(id);matched_.exclude(id);}
        unsigned count() const {return active().count();}
        bool add(std::uint32_t id,const Frame& f) {
            const bool ordinary=all_.add(id,f);
            if(f.grid&&!f.matched)matched_.retire_old_grid(id,f);
            return (f.matched&&matched_.add(id,f))||ordinary;
        }
        bool expire(Time now,Anchor pair) {
            const bool ordinary=all_.expire(now,pair);
            return matched_.expire(now,pair)||ordinary;
        }
        bool conflicting_phase(std::uint32_t id,const Frame& f) const {
            return all_.conflicting_phase(id,f)||matched_.conflicting_phase(id,f);
        }
        bool toggle(std::string_view id) {return (use_catalog()?matched_:all_).toggle(id);}
        Result result() const {return active().result();}
        Result consensus(Time now,Anchor pair) const {
            auto copy=*this;
            copy.expire(now,pair);
            copy.all_.automatic();copy.matched_.automatic();
            return copy.result();
        }
        std::span<const Anchor> selection(std::array<Anchor,capacity>& dst) const {
            return active().selection(dst);
        }
        void publish(ui::FieldState& field) const {active().publish(field);}
        std::string preview() const {
            return active().preview()+(use_catalog()?"\nCatalog comparison used.":"");
        }
    };
    List time{false},frequency{true};
    std::string source;
    FtRegion region;
    FtFootprints footprints;
    FtMotion motion;
    void clear_observations() {
        time.clear();frequency.clear();region.clear();footprints.clear();source.clear();disputes_={};
    }
    unsigned disputes(Time now) const {
        return std::count_if(disputes_.begin(),disputes_.end(),[&](const auto& r) {
            return r.station&&now>=r.at&&now-r.at<lifetime;
        });
    }
    void clear() {clear_observations();motion.clear();}
    bool expire(Time now,Anchor pair) {
        const bool t=time.expire(now,pair);
        return frequency.expire(now,pair)||t;
    }
    bool observe(const legacy::Detection& d,const legacy::Frequency& row,std::string_view serial,
                 double applied_ppm,Time now,Anchor pair,std::optional<double> downlink_km_s={},
                 std::optional<satellite::Position> relay={},std::uint64_t segment=0,double shift_hz=0) {
        using namespace std::chrono;
        const bool sat=row.satellite_norad!=0;
        if(!row.profile||(*row.profile!=legacy::Mode::ft4&&*row.profile!=legacy::Mode::ft8)||
           (sat&&*row.profile!=legacy::Mode::ft4))return false;
        const auto mode=*row.profile;
        if(serial.empty()||d.observation||d.config.historical_search||d.config.mode!=mode||
           !d.ft_calibration||!d.ft_start_utc||pair.wall_us<=0||
           (sat&&(!downlink_km_s||!std::isfinite(*downlink_km_s)||std::abs(*downlink_km_s)>9)))return false;
        const auto& fit=*d.ft_calibration;
        const double symbol=mode==legacy::Mode::ft4?384.:1280.;
        const auto duration=legacy::ftx_waveform_samples(mode);
        if(!fit.station_id||fit.station_id>=(1u<<28)||!std::isfinite(fit.timing_error_samples)||
           fit.timing_error_samples<=0||fit.timing_error_samples>symbol||d.sample_end<duration||
           !std::isfinite(fit.start_samples)||fit.start_samples<0||fit.grid4>32400)return false;
        const double fine=fit.start_samples-double(d.sample_end-duration);
        if(std::abs(fine)>symbol)return false;
        const auto start=*d.ft_start_utc+microseconds(std::llround(fine*125.));
        const auto age=microseconds(pair.wall_us)-duration_cast<microseconds>(start.time_since_epoch());
        // The channel may decode a valid frame before its final symbols.
        if(age<milliseconds(mode==legacy::Mode::ft4?4000:11000)||age>seconds(45))return false;
        const auto estimate=start-legacy::FtSlot::offset(mode);
        const auto boundary=legacy::FtSlot::boundary_at(mode,estimate+legacy::FtSlot::period(mode)/2);
        const auto delta=round<microseconds>(boundary-estimate).count();
        if(std::abs(delta)>1000000)return false;
        if(serial!=source) {
            // A new parked request can precede discovery of a changed
            // radio. Keep its deadline, never the previous radio's data.
            if(!source.empty()) {clear_observations();motion.capture_changed(0);}
            source=serial;
        }
        Frame f{{delta,pair.observed-age,pair.wall_us-age.count()},now-age,
                duration_cast<milliseconds>(boundary.time_since_epoch()).count(),row.dial_hz,
                unsigned(row.satellite_norad),mode==legacy::Mode::ft4,delta*.001,
                std::max(sat?50.:25.,fit.timing_error_samples/8.)};
        const auto agreement=ft_agreement(fit.station_id,fit.grid4,f.slot,fit.catalog_ineligible);
        f.grid=fit.grid4;
        f.matched=agreement==FtAgreement::match;
        // Relayed frames cannot strengthen the comparison unless the
        // claimed sender could plausibly see the satellite at this slot.
        // A bad orbit or grid still leaves ordinary timing available.
        if(sat&&f.matched&&(!relay||!FtFootprints::reachable(*relay,*FtRegion::center(fit.grid4))))
            f.matched=false;
        const auto id=fit.station_id;
        auto dispute=std::find_if(disputes_.begin(),disputes_.end(),[&](const auto& r){
            return r.station==id;
        });
        if(time.conflicting_phase(id,f)) {
            if(dispute==disputes_.end())dispute=std::min_element(disputes_.begin(),disputes_.end(),
                [](const auto& a,const auto& b){return a.at<b.at;});
            *dispute={id,now};
            time.exclude(id);frequency.exclude(id);region.exclude(id);
            footprints.exclude(id);motion.exclude(id);
            return true;
        }
        if(dispute!=disputes_.end()&&now>=dispute->at&&now-dispute->at<lifetime)return false;
        if(!sat&&fit.grid4)region.observe(id,fit.grid4,row.dial_hz,f.slot,f.measured,f.matched);
        bool added=time.add(fit.station_id,f);
        // The parked reference compares local pitch on one fixed dial. A
        // side channel at that pitch may be many kHz away. Its timestamp
        // and sample spacing are still useful on the shared capture clock.
        if(motion.active()&&!sat&&!d.ft_corrected&&!d.if_offset_hz&&row.radio_mode=="USB"&&!fit.catalog_ineligible)
            added=motion.observe(fit,f.dial,f.ft4,f.slot,f.measured,now,segment,shift_hz,applied_ppm,f.matched)||added;
        if(sat&&relay)
            added=footprints.observe(f.relay,fit.station_id,f.slot,*relay,f.measured,f.matched)||added;
        // The RX resampler has already removed the applied calibration. Undo
        // that transform exactly once. Relay Doppler translation moves the
        // carrier but leaves the duration stretch in the sampled waveform.
        if(std::isfinite(fit.sample_error_ppm)&&fit.sample_error_ppm>0&&fit.sample_error_ppm<=20&&
           std::isfinite(applied_ppm)&&std::abs(applied_ppm)<=50&&std::isfinite(fit.sample_ppm)) {
            const double stretch=1+(sat?*downlink_km_s/299792.458:0.);
            f.value=((1+fit.sample_ppm*1e-6)*(1+applied_ppm*1e-6)/stretch-1)*1e6;
            // An unknown LEO uplink velocity can contribute ~27 ppm.
            // Do not divide common path and sender error by station count.
            f.error=fit.sample_error_ppm+(sat?33.:4.);
            if(std::isfinite(f.value)&&std::abs(f.value)<=50)
                added=frequency.add(fit.station_id,f)||added;
        }
        return added;
    }
};
}
