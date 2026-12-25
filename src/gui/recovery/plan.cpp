#include "plan.hpp"
#include "../satellite_ft.hpp"
#include "datapump/satellite/frequency_reference.hpp"
#include "datapump/satellite/uplink.hpp"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>

namespace datapump::gui::recovery_ui {
namespace {
const satellite::Mode& mode(unsigned i) {
    if(i>=satellite::catalog().size())throw std::invalid_argument("Unknown recovery target.");
    return satellite::catalog()[i];
}
bool inside(double hz,Bands bands) {
    if(!std::isfinite(hz)||hz<=0)return false;
    if(bands==Bands::amateur)return satellite::amateur_rf_hz(hz);
    return bands==Bands::microwave||(bands==Bands::extended&&hz<1e9);
}
}
bool eligible(unsigned target,Bands bands) {
    if(target>=satellite::catalog().size())return false;
    const auto& m=mode(target);
    return !m.receive_only()&&m.bandwidth_hz>=400&&inside(m.downlink_hz,bands)&&
           inside(m.uplink_hz-.5*m.bandwidth_hz,bands)&&inside(m.uplink_hz+.5*m.bandwidth_hz,bands);
}
bool probe_allowed(unsigned target,Bands bands) {
    // FO-29 is SSB/CW only. QO-100 requires separate simultaneous
    // monitoring and deliberate operation, outside this simplex procedure.
    return eligible(target,bands)&&mode(target).norad!=24278&&!mode(target).geostationary();
}
std::optional<Window> discovery_window(double center,double width,Bands bands) {
    if(!std::isfinite(center)||!std::isfinite(width)||width<1000.||width>2000000.)return {};
    const auto low=center-width/2.,high=center+width/2.;
    if(!inside(low,bands)||!inside(high,bands)||!satellite::civ_dial_hz(low-1500.)||
       !satellite::civ_dial_hz(high))return {};
    // The amateur ranges can be much narrower than the requested span.
    // Reject windows straddling a gap even if both endpoints qualify.
    if(bands==Bands::amateur)
        for(double hz=low;hz<high;hz+=10000.)if(!inside(hz,bands))return {};
    return Window{low,high,static_cast<unsigned>(std::ceil(width/1600.))};
}
std::optional<Window> probe_window(ProbeWindow request) {
    auto result=discovery_window(request.center_hz,request.width_hz,request.bands);
    if(!result)return {};
    // Probe RF is an independent operator-selected window. If HF is excluded,
    // reject any interval that includes frequencies below the VHF boundary.
    if(request.exclude_hf&&result->low_hz<30000000.)return {};
    // Keep the complete FT4 signal, including modulation skirts, within the
    // requested TX interval and leave the 1500 Hz USB-D carrier inside range.
    constexpr double edge_guard_hz=150.;
    result->low_hz=std::ceil(result->low_hz+edge_guard_hz);
    result->high_hz=std::floor(result->high_hz-edge_guard_hz);
    if(result->high_hz<result->low_hz||!satellite::civ_dial_hz(result->low_hz-1500.)||
       !satellite::civ_dial_hz(result->high_hz-1500.))return {};
    if(request.bands==Bands::amateur&&
       (!inside(result->low_hz,request.bands)||!inside(result->high_hz,request.bands)))return {};
    return result;
}
DiscoveryProbes::DiscoveryProbes(ProbeWindow request,std::uint32_t seed):random_(seed) {
    const auto bounded=probe_window(request);
    if(!bounded)throw std::invalid_argument("Invalid unknown-transponder probe window.");
    low_=std::ceil(bounded->low_hz);
    high_=std::floor(bounded->high_hz);
    if(high_<low_)throw std::invalid_argument("Unknown-transponder probe window has no guarded tones.");
}
double DiscoveryProbes::take() {
    std::uniform_int_distribution<std::uint64_t> pick(static_cast<std::uint64_t>(low_),
                                                       static_cast<std::uint64_t>(high_));
    double result=static_cast<double>(pick(random_));
    if(result==last_&&high_>low_)result=result>=high_?low_:result+1.;
    last_=result;
    return result;
}
double ft_center(unsigned target) {
    const auto& m=mode(target);
    const auto* ft=satellite_ft_preset(m);
    const double reference=ft?satellite_ft_marker_hz(m,*ft):m.downlink_hz;
    return reference+(m.norad==44909?satellite::rs44_reference_rx_trim_hz:0.);
}
Window window(unsigned target,Bands bands,double speed) {
    if(!eligible(target,bands)||!std::isfinite(speed)||speed<8||speed>100)
        throw std::invalid_argument("Invalid recovery search range.");
    const auto& m=mode(target);
    // Search both signs across the entire translated band, including
    // uncorrected uplink motion, frequency-reference and thermal offsets.
    const auto half=m.bandwidth_hz/2+(m.uplink_hz+m.downlink_hz)*speed/299792.458+
                    satellite::cold_uplink_shift_hz(m.norad)+5000.;
    double low=m.downlink_hz-half,high=m.downlink_hz+half;
    // Clip to the contiguous band around the assigned downlink. Here the
    // interval describes tone-zero hypotheses, not the USB VFO dial.
    auto clip=[&](double edge) {
        if(inside(edge,bands))return edge;
        double a=m.downlink_hz,b=edge;
        for(int j=0;j<40;++j) {
            const auto mid=(a+b)/2;
            if(inside(mid,bands))a=mid;else b=mid;
        }
        return a;
    };
    low=std::ceil(clip(low));high=std::floor(clip(high)-100.);
    // 1.6 kHz tile inside the nominal 300–2700 Hz filter. Reserve room
    // for the four tones, Doppler during reception and filter roll-off.
    return {low,high,static_cast<unsigned>(std::ceil((high-low)/1600.))};
}
Search::Search(std::vector<unsigned> targets,Bands bands,double speed,std::uint32_t seed)
    :random_(seed) {
    for(unsigned i:targets) {
        if(std::ranges::any_of(states_,[&](const State& s){return s.id==i;}))continue;
        auto rf=window(i,bands,speed);
        State s{i,rf,std::vector<unsigned>(rf.tiles)};
        std::iota(s.order.begin(),s.order.end(),0u);
        std::shuffle(s.order.begin(),s.order.end(),random_);
        states_.push_back(std::move(s));
    }
    if(states_.empty())throw std::invalid_argument("Select a linear relay.");
}
unsigned Search::target() const {return states_[current_].id;}
Visit Search::next(double speed,std::optional<double> follow) const {
    const auto& s=states_[current_];
    const double nominal=ft_center(s.id);
    const auto visit=[&](double center,VisitKind kind) {
        return Visit{s.id,std::round(std::clamp(center,s.rf.low_hz,s.rf.high_hz))-1500.,kind};
    };
    // Half of ordinary visits remain committed to the blind sweep.
    // A single extra dwell after a hit cannot monopolize the receiver.
    if((revisit_||s.step%2==0)&&follow&&std::isfinite(*follow)&&
       *follow>=s.rf.low_hz&&*follow<=s.rf.high_hz)return visit(*follow,VisitKind::follow);
    if(s.step%2==0||revisit_) {
        if(s.step%4==2&&std::isfinite(speed)&&std::abs(speed)<100.)
            return visit(nominal*(1.-speed/299792.458),VisitKind::predicted);
        return visit(nominal,VisitKind::nominal);
    }
    const auto width=(s.rf.high_hz-s.rf.low_hz)/s.rf.tiles;
    return visit(s.rf.low_hz+(s.order[s.tile]+.5)*width,VisitKind::sweep);
}
void Search::complete(const Visit& v,bool candidate) {
    auto& s=states_[current_];
    if(v.target!=s.id)throw std::logic_error("Recovery visit target changed.");
    if(v.kind==VisitKind::sweep&&++s.tile==s.rf.tiles) {
        ++s.cycles;s.tile=0;
        std::shuffle(s.order.begin(),s.order.end(),random_);
    }
    if(!revisit_) {
        ++s.step;
        if(candidate) {revisit_=true;return;}
    }
    revisit_=false;
    current_=(current_+1)%states_.size();
}
Coverage Search::coverage(unsigned id) const {
    for(const auto& s:states_)if(s.id==id)return {s.tile,s.rf.tiles,s.cycles};
    return {};
}
Probes::Probes(std::vector<unsigned> targets,Bands bands,std::uint32_t seed):random_(seed) {
    for(auto i:targets)if(probe_allowed(i,bands)&&std::ranges::find(indices_,i)==indices_.end())
        indices_.push_back(i);
    previous_.resize(indices_.size());
}
std::optional<Probe> Probes::take() {
    if(indices_.empty())return {};
    const auto slot=current_;current_=(current_+1)%indices_.size();
    const auto id=indices_[slot];
    const auto& m=mode(id);
    // Tone zero can lie at either end of an inverted frame. Keep 150 Hz
    // inside both edges. Never drive the exciter from a received frequency.
    const int range=static_cast<int>(m.bandwidth_hz/2)-150;
    int offset=std::uniform_int_distribution<int>(-range,range)(random_);
    if(m.uplink_hz+offset==previous_[slot])offset=offset==range?-range:offset+1;
    previous_[slot]=m.uplink_hz+offset;
    return Probe{id,previous_[slot]};
}
double Budget::remaining(double now) const {return std::max(0.,next-now);}
void Budget::charge(double ended,double keyed,double duty) {
    if(!(std::isfinite(ended)&&std::isfinite(keyed)&&keyed>=0&&duty>=.1&&duty<=5))
        throw std::invalid_argument("Invalid recovery probe airtime.");
    next=std::max(next,ended+keyed*(100./duty-1.));
}
}
