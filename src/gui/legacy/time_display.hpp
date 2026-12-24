#pragma once

#include "datapump/legacy/time_observation.hpp"
#include <chrono>
#include <cstdio>
#include <optional>
#include <string>
#include <variant>

namespace datapump::gui::legacy_ui {
// Format only closed, locally defined observations. The radio supplies no
// strings, format strings or lengths to this presentation boundary.
inline std::string time_notice_text(const legacy::TimeNotice& notice,bool compact=false) {
    using namespace legacy;
    const bool located=notice.hz>=50&&notice.hz<=3950;
    if(const auto* indicator=std::get_if<TimeIndicator>(&notice.evidence)) {
        switch(*indicator) {
        case TimeIndicator::searching:
            return located||notice.hz==0?"searching for code or markers":std::string{};
        case TimeIndicator::silent:
            return located||notice.hz==0?"silent input · check source and squelch":std::string{};
        case TimeIndicator::wwvb_pending:
            return located||notice.hz==0?"WWVB PM · 1/2 frames":std::string{};
        case TimeIndicator::code_markers:
            if(located&&(notice.hz==100||notice.hz==900||notice.hz==1100))
                return std::to_string(notice.hz)+" Hz code markers · calendar unconfirmed";
            return {};
        case TimeIndicator::ambiguous_wwv:
            return located&&notice.hz==100?"100 Hz code - UTC source ambiguous":std::string{};
        case TimeIndicator::ambiguous_dcf:
            return located&&notice.hz==1000?"DCF-like code - select MIKES to confirm UTC":std::string{};
        }
        return {};
    }
    if(const auto* lf=std::get_if<LfProgress>(&notice.evidence)) {
        if(!located&&notice.hz!=0)return {};
        using State=LfProgress::State;
        switch(lf->state) {
        case State::searching:return "searching for LF beat";
        case State::no_beat:return "no steady LF beat · check antenna or filter";
        case State::steady:
        case State::no_contrast:
        case State::pulses:break;
        default:return {};
        }
        if(lf->beat_hz<50||lf->beat_hz>3950||lf->pulses>60||lf->frames>2)return {};
        auto result="LF beat "+std::to_string(lf->beat_hz)+" Hz";
        if(lf->state==State::steady||lf->state==State::no_contrast)
            return result+" · no pulse contrast";
        result+=" · "+std::to_string(lf->pulses)+" pulses";
        if(lf->frames) {
            switch(lf->source) {
            case TimeSource::wwvb_am:case TimeSource::dcf_am:case TimeSource::msf:
            case TimeSource::jjy:case TimeSource::mikes:
                result+=" · "+std::string(time_source_name(lf->source))+
                    (lf->frames==2?" 2/2 frames":" 1/2 frames");
                break;
            default:return {};
            }
        }
        return result;
    }
    if(!located)return {};
    if(const auto* tick=std::get_if<TickObservation>(&notice.evidence)) {
        if(tick->hz!=notice.hz)return {};
        auto label=tick_description(*tick);
        return label=="Invalid tick observation"?std::string{}:label;
    }
    if(const auto* wwvb=std::get_if<WwvbExtendedObservation>(&notice.evidence)) {
        if(notice.hz!=1000)return {};
        return wwvb_extended_description(*wwvb);
    }
    if(const auto* bpl=std::get_if<BplObservation>(&notice.evidence)) {
        if(notice.hz!=1000)return {};
        using Kind=BplObservation::Kind;
        if(bpl->kind!=Kind::group) {
            if((bpl->kind!=Kind::type_i&&bpl->kind!=Kind::type_ii)||bpl->hour>23||
               bpl->minute>59||bpl->second>60||bpl->status>3)return {};
            if(bpl->kind==Kind::type_i) {
                using namespace std::chrono;
                if(bpl->year<2000||bpl->year>2063||bpl->tai_utc>127||
                   bpl->deviation< -255||bpl->deviation>255||
                   !year_month_day{year{int(bpl->year)},month{bpl->month},day{bpl->day}}.ok())return {};
            } else if(bpl->millisecond>999||bpl->microsecond>999||
                      bpl->ten_nanoseconds>99||bpl->logo>15)return {};
        }
        return bpl_description(*bpl,compact);
    }
    if(const auto* hla=std::get_if<HlaObservation>(&notice.evidence)) {
        if(notice.hz!=100||!hla->day||hla->day>366||hla->hour>23||hla->minute>59)return {};
        char text[64];
        std::snprintf(text,sizeof text,"IRIG-H candidate · day %03u %02u:%02u · year unknown",
            unsigned(hla->day),unsigned(hla->hour),unsigned(hla->minute));
        return text;
    }
    if(const auto* time=std::get_if<TimeOfDay>(&notice.evidence)) {
        const auto name=time_source_name(time->source);
        const auto expected_hz=time->source==TimeSource::wwv?100:1000;
        if(notice.hz!=expected_hz||name.empty()||time->seconds>=86400)return {};
        const auto seconds=time->seconds;
        char text[32];
        std::snprintf(text,sizeof text," %02uh%02um%02us UTC",
            unsigned(seconds/3600),unsigned(seconds/60%60),unsigned(seconds%60));
        return std::string(name)+text;
    }
    return {};
}
inline std::string carrier_text(const legacy::detail::CarrierReading& c,int coarse_hz=0) {
    if(!c.seconds||c.seconds>60||c.offset_microhz < -25000000||c.offset_microhz>25000000||
       c.phase_centideg < -18000||c.phase_centideg>18000||coarse_hz< -505||coarse_hz>505)return {};
    char text[94];
    std::snprintf(text,sizeof text,"Audio offset %+.4f Hz · phase %+.1f° · %u s fit",
                  coarse_hz+c.offset_microhz*1e-6,c.phase_centideg*.01,unsigned(c.seconds));
    return text;
}
inline std::string time_progress_text(const std::optional<legacy::TimeProgress>& progress) {
    if(!progress)return {};
    const auto label=time_notice_text(progress->notice,true);
    if(label.empty())return {};
    return std::to_string(progress->seconds)+" s audio · "+label;
}
}
