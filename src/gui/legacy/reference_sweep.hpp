#pragma once

#include "datapump/legacy/frequencies.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <optional>

namespace datapump::gui::legacy_ui {

// One physical RF source, even though it was observed at five USB settings.
// Work entirely in original (uncorrected) capture coordinates.
struct ReferenceSweep {
    using Time=std::chrono::steady_clock::time_point;
    static constexpr unsigned rf=10'000'000;
    static constexpr std::array<unsigned,5> beats{1500,500,2500,500,1500};
    struct Point {
        double offset_hz, error_hz, middle_s;
    };
    struct Scale {double ppm,error;};
    struct Estimate {
        double shift,shift_error;
        std::optional<Scale> audio;
    };
    struct Measurement {
        Time measured;
        double center,center_error;
        std::optional<Scale> audio;
        unsigned seconds;
        // The paired lower and center beats can check independently
        // measured spacing even if the top of the passband was filtered.
        Scale check;
        bool high_observed;

        // A direct WWV modulation scale can rescue a filtered band edge
        // or tighten a noisy differential estimate. Never let HF path
        // Doppler on a broadcast carrier pull the local RF reference.
        std::optional<Estimate> solve(std::optional<Scale> spacing={}) const {
            if(!std::isfinite(center)||std::abs(center)>5.2||!std::isfinite(center_error)||center_error<=0||
               !std::isfinite(check.ppm)||!std::isfinite(check.error)||check.error<=0||
               (audio&&(!std::isfinite(audio->ppm)||std::abs(audio->ppm)>50||
                         !std::isfinite(audio->error)||audio->error<=0||audio->error>5)))return {};
            auto sample=audio;
            if(spacing) {
                if(!std::isfinite(spacing->ppm)||std::abs(spacing->ppm)>50||
                   !std::isfinite(spacing->error)||spacing->error<=0||spacing->error>10)return {};
                const auto comparison=sample.value_or(check);
                if(std::abs(comparison.ppm-spacing->ppm)>comparison.error+spacing->error)return {};
                if(!sample||spacing->error<sample->error)sample=spacing;
            }
            // observed*(1+b) = nominal - dial*r. Even without an
            // independent audio scale we can bound r across ±50 ppm.
            const double m=1500+center,dial=rf-1500;
            const double shift=(-center*1e6-m*(sample?sample->ppm:0.))/dial;
            const double error=(center_error*1.00005e6+m*(sample?sample->error:50.))/dial;
            if(!std::isfinite(shift)||std::abs(shift)>.5||!std::isfinite(error)||error<=0||error>.025)return {};
            return Estimate{shift,error,sample};
        }
    };
    std::array<std::optional<Point>,beats.size()> points{};
    unsigned position=0,seconds=0;
    Time first{};
    bool finished() const {return position==beats.size();}
    legacy::Frequency station() const {
        const auto hz=beats[position];
        return {"Time","10 MHz local reference",rf-hz,"USB",int(hz),{},"",
                legacy::TimePreset::automatic,0,true};
    }
    void advance(std::optional<Point> p,unsigned duration=0) {
        if(finished())return;
        if(p&&std::isfinite(p->error_hz)&&p->error_hz>0&&p->error_hz<=.01) {
            // A resolved line outside the model contradicts this sweep.
            // It is not equivalent to a high beat removed by the filter.
            if(duration<4||duration>30||!std::isfinite(p->middle_s)||
               !std::isfinite(p->offset_hz)||std::abs(p->offset_hz)>5.2) {
                position=beats.size();return;
            }
            points[position]=p;
            seconds+=duration;
        }
        // Both repeated beats are required. Only the high beat can
        // be absent, so skip any visits that cannot rescue this fit.
        if(position!=2&&!points[position])position=beats.size();
        else ++position;
    }

    std::optional<Measurement> result() const {
        if(!finished()||!points[0]||!points[4]||!points[1]||!points[3])return {};
        const auto& a=*points[0];const auto& b=*points[1];
        const auto& d=*points[3];const auto& e=*points[4];
        const auto time=points[2]?points[2]->middle_s:(b.middle_s+d.middle_s)/2;
        if(!(a.middle_s<b.middle_s&&b.middle_s<time&&time<d.middle_s&&d.middle_s<e.middle_s)||
           e.middle_s-a.middle_s>120)return {};
        // Evaluate each repeated beat at the middle visit. Unequal CAT
        // settling and dwell times must not leak a linear warm-up into b.
        const auto interpolate=[&](const Point& l,const Point& r) {
            const auto w=(time-l.middle_s)/(r.middle_s-l.middle_s);
            return Point{std::lerp(l.offset_hz,r.offset_hz,w),std::lerp(l.error_hz,r.error_hz,w),time};
        };
        const auto mid=interpolate(a,e),lo=interpolate(b,d);
        const double change=e.offset_hz-a.offset_hz;
        const double mismatch=std::abs((d.offset_hz-b.offset_hz)-
            change*(d.middle_s-b.middle_s)/(e.middle_s-a.middle_s));
        if(std::abs(change)>.04||mismatch>.001+a.error_hz+b.error_hz+d.error_hz+e.error_hz)return {};
        // Bounds are engineering screens, not an absolute GPSDO uncertainty.
        // Retain the observed drift even on a noiseless least-squares fit.
        const double err=.001+mid.error_hz+std::abs(change)+mismatch;
        const double check_q=(mid.offset_hz-lo.offset_hz)/1000;
        const double check_g=(1500*check_q-mid.offset_hz)/rf;
        const Scale check{1e6*(check_g-check_q)/(1-check_g+check_q),
                          1.+1000*(mid.error_hz+lo.error_hz+mismatch)};
        Measurement m{first,mid.offset_hz,err,{},seconds,check,points[2].has_value()};
        if(!points[2]) {
            // A narrow filter may remove the high beat. Both remaining
            // positions were checked in both directions. Use their shorter
            // lever arm with the larger bound and no curvature claim.
            if(std::abs(check.ppm)>50)return {};
            if(check.error<=5)m.audio=check;
            return m;
        }
        const auto& hi=*points[2];
        const double curvature=std::abs((hi.offset_hz+lo.offset_hz)/2-mid.offset_hz);
        if(curvature>.001+mid.error_hz+(hi.error_hz+lo.error_hz+mismatch)/2)return {};
        // Let a be nominal audio, and q the slope of (measured-a)
        // against a. Then q=(r-b)/(1+b) and g=r/(1+b).
        const double q=(hi.offset_hz-lo.offset_hz)/2000;
        const double g=(1500*q-mid.offset_hz)/rf;
        const double ppm=1e6*(g-q)/(1-g+q);
        const double error=.25+500*(hi.error_hz+lo.error_hz+mismatch+2*curvature);
        if(!std::isfinite(ppm)||std::abs(ppm)>50)return {};
        if(error<=5)m.audio=Scale{ppm,error};
        return m;
    }
};
}
