#include "datapump/satellite/passes.hpp"
#include "datapump/satellite/region.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace datapump::satellite {
namespace {
bool valid_site(Site s) {
    return std::isfinite(s.latitude_deg)&&std::abs(s.latitude_deg)<=90&&
        std::isfinite(s.longitude_deg)&&std::abs(s.longitude_deg)<=180&&
        std::isfinite(s.altitude_m)&&std::abs(s.altitude_m)<=1e7;
}

struct Sample {
    double t, elevation;
};

template<class Elevation>
Sample peak(Elevation&& elevation,double a,double b) {
    // A local maximum is bracketed by adjacent coarse samples. For a common
    // pass the lower envelope can have a corner, so use ternary search.
    for(int i=0;i<36;++i) {
        const double x=a+(b-a)/3,y=b-(b-a)/3;
        if(elevation(x)<elevation(y))a=x;
        else b=y;
    }
    const double t=(a+b)*.5;
    return {t,elevation(t)};
}

template<class Elevation>
double crossing(Elevation&& elevation,double a,double b,double threshold,bool rising) {
    for(int i=0;i<40&&b-a>.01;++i) {
        const double mid=(a+b)*.5;
        if((elevation(mid)>=threshold)==rising)b=mid;
        else a=mid;
    }
    return (a+b)*.5;
}

std::vector<Pass> segment(const Orbit& orbit,Site tx,std::optional<Site> rx,
                          double from,double horizon,Adjustment adjustment,double minimum,
                          unsigned reception_radius,
                          bool clip_start=false,bool clip_end=false) {
    std::vector<Pass> result;
    if(!valid_site(tx)||(rx&&!valid_site(*rx))||!std::isfinite(from)||
       !std::isfinite(horizon)||horizon<=0||!std::isfinite(minimum)||
       minimum<-90||minimum>90)return result;
    horizon=std::min(horizon,pass_forecast_seconds);
    const double end=from+horizon;
    if(!std::isfinite(end)||end<=from)return result;
    auto elevation=[&](double t) {
        const auto a=adjusted_position(orbit,t,tx,adjustment);
        if(!a)return -std::numeric_limits<double>::infinity();
        if(!rx)return a->elevation_deg;
        const auto b=adjusted_position(orbit,t,*rx,adjustment);
        const auto bound=b?reception_bound(*b,*rx,reception_radius):std::nullopt;
        return bound?std::min(a->elevation_deg,bound->elevation_deg):
                 -std::numeric_limits<double>::infinity();
    };

    // Include a bounded margin so an ongoing LEO pass keeps its actual
    // rise and peak. A persistent GEO window is clipped at the horizon.
    const double period=orbit.period_seconds();
    if(!std::isfinite(period)||period<=0)return result;
    const double margin=std::min(period,7200.);
    const double begin=clip_start?from:from-margin,finish=clip_end?end:end+margin;
    const double step=std::clamp(period/100.,15.,300.);
    const auto count=static_cast<std::size_t>(std::ceil((finish-begin)/step));
    std::vector<Sample> coarse;
    coarse.reserve(count+1);
    for(std::size_t i=0;i<=count;++i) {
        const double t=std::min(finish,begin+i*step);
        coarse.push_back({t,elevation(t)});
    }
    // A short grazing window can fall between consecutive below-threshold
    // samples. Include refined local maxima as well as the original samples.
    std::vector<Sample> samples=coarse;
    for(std::size_t i=1;i+1<coarse.size();++i) {
        const auto& p=coarse[i];
        if(std::isfinite(p.elevation)&&p.elevation>coarse[i-1].elevation&&
           p.elevation>=coarse[i+1].elevation&&
           p.elevation>=minimum-10)
            samples.push_back(peak(elevation,coarse[i-1].t,coarse[i+1].t));
    }
    std::sort(samples.begin(),samples.end(),[](auto a,auto b){return a.t<b.t;});
    std::optional<Pass> current;
    if(samples.front().elevation>=minimum)
        current=Pass{begin,finish,begin,samples.front().elevation,true};
    for(std::size_t i=1;i<samples.size();++i) {
        const auto a=samples[i-1],b=samples[i];
        const bool was=a.elevation>=minimum,is=b.elevation>=minimum;
        if(!was&&is) {
            const double rise=crossing(elevation,a.t,b.t,minimum,true);
            current=Pass{rise,finish,b.t,b.elevation,false};
        } else if(was&&!is&&current) {
            current->end_utc=crossing(elevation,a.t,b.t,minimum,false);
            current->continuous=false;
            if(current->end_utc>=from&&current->start_utc<=end)
                result.push_back(*current);
            current.reset();
        }
        if(current&&is&&b.elevation>current->peak_elevation_deg) {
            current->peak_utc=b.t;
            current->peak_elevation_deg=b.elevation;
        }
    }
    if(current&&current->end_utc>=from&&current->start_utc<=end) {
        // The entire padded interval was above the threshold.
        if(current->continuous) {
            current->start_utc=from;
            current->end_utc=end;
            if(clip_start||clip_end)current->continuous=false;
        } else current->end_utc=end;
        result.push_back(*current);
    }
    return result;
}

std::vector<Pass> forecast(const Orbit& orbit,Site tx,std::optional<Site> rx,
                           double from,double horizon,Adjustment a,double minimum,
                           unsigned reception_radius) {
    if(!std::isfinite(horizon)||horizon<=0)return {};
    if((a.shift_seconds==0&&a.rate==0)||!a.current(from))
        return segment(orbit,tx,rx,from,horizon,{},minimum,reception_radius);
    // A train must stay on a single forecast. Never interpolate a crossing
    // or estimate a peak across the change back to the parent ephemeris.
    const double expiry=a.reference_utc+Adjustment::lifetime;
    const double end=from+std::min(horizon,pass_forecast_seconds);
    const bool clip=expiry<=end+7200;
    const double last=std::min(end,std::nextafter(expiry,from));
    auto result=segment(orbit,tx,rx,from,last-from,a,minimum,reception_radius,false,clip);
    if(end>expiry) {
        auto later=segment(orbit,tx,rx,expiry,end-expiry,{},minimum,reception_radius,true,false);
        result.insert(result.end(),later.begin(),later.end());
    }
    return result;
}
}

std::vector<Pass> predict_passes(const Orbit& orbit,Site site,double from,double horizon,
                                 Adjustment adjustment,double minimum) {
    return forecast(orbit,site,{},from,horizon,adjustment,minimum,0);
}
std::vector<Pass> predict_common_passes(const Orbit& orbit,Site tx,Site rx,double from,
                                        double horizon,Adjustment adjustment,double minimum,
                                        unsigned reception_radius) {
    return forecast(orbit,tx,rx,from,horizon,adjustment,minimum,reception_radius);
}
std::optional<Pass> next_excellent_pass(std::span<const Pass> passes,double now,double minimum) {
    if(!std::isfinite(now)||!std::isfinite(minimum))return {};
    for(const auto& p:passes)
        if(p.peak_elevation_deg>=minimum&&p.end_utc>=now&&(p.continuous||p.peak_utc>=now))
            return p;
    return {};
}
}
