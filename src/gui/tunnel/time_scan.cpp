#include "time_scan.hpp"

#include "datapump/legacy/frequencies.hpp"
#include "datapump/legacy/time_admission.hpp"
#include "datapump/legacy/time_geography.hpp"

#include <algorithm>
#include <cmath>
#include <chrono>
#include <limits>
#include <sstream>
#include <tuple>
#include <vector>

namespace datapump::gui::tunnel_ui {
namespace {
using namespace std::chrono;
using namespace datapump::legacy;
constexpr unsigned input_rate=48000;
constexpr double quiet_screen_s=7.0;

unsigned service_id(TimeSource source) {
    switch(source) {
    case TimeSource::wwv:return 1;
    case TimeSource::wwvb_am:case TimeSource::wwvb_pm:return 2;
    case TimeSource::dcf_am:case TimeSource::dcf_pm:return 3;
    case TimeSource::msf:return 4;
    case TimeSource::jjy:return 5;
    case TimeSource::mikes:return 6;
    case TimeSource::bpc:return 7;
    case TimeSource::als:return 8;
    case TimeSource::rbu:return 9;
    case TimeSource::pcsk:return 10;
    case TimeSource::unknown:break;
    }
    return 0;
}

bool dated(TimePreset p) {
    using P=TimePreset;
    switch(p) {
    case P::wwv:case P::wwv_usb:case P::hla:case P::mikes:case P::lf60:
    case P::jjy:case P::dcf:case P::bpc:case P::als:case P::pcsk:case P::rbu:
        return true;
    default:return false;
    }
}

// A full UTC minute normally needs two edges for LF services. WWV's calendar
// decoder can publish the minute after one 60 s code interval.
double dwell(TimePreset p) {
    return p==TimePreset::wwv||p==TimePreset::wwv_usb||p==TimePreset::hla?160.0:190.0;
}
}

struct TimeScan::Impl {
    struct Candidate {
        const Frequency* row=nullptr;
        double km=21000;
        unsigned service=0;
        double seconds=0;
    };
    legacy::Monitor monitor;
    legacy::Monitor::CaptureObserver input;
    std::vector<Candidate> candidates;
    std::size_t cursor=0;
    std::optional<std::size_t> current;
    bool paused=false,activity=false,dated_fix=false;
    double visit_audio=0;
    unsigned visit_hz=0,converter_hz=0;
    double radio_dial=0,segment_host=0;
    std::chrono::steady_clock::time_point segment_start{};
    bool segment_host_known=false;
    std::uint64_t last_vlf_sample=0;
    unsigned vlf_consistent=0;
    bool vlf_anchored=false;
    int vlf_previous_phase=0;
    std::optional<VlfTick> pending_vlf;
    std::string message="No terrestrial time scan selected";
    std::optional<satellite::Site> last_site;

    Impl():input(monitor.capture_observer()) {
        monitor.configure(true,2,false,legacy::Monitor::Scope::time_only);
    }

    void build(satellite::Site site) {
        candidates.clear();cursor=0;current.reset();last_site=site;
        for(const auto& f:legacy::frequencies()) {
            const bool vlf=f.time_preset==TimePreset::vlf;
            if(f.group!="Time"||(vlf?converter_hz==0:!dated(f.time_preset)))continue;
            if(f.radio_mode!="USB")continue; // The input is USB-D audio, never AM demodulation.
            if(!vlf&&f.dial_hz<30000)continue;
            const auto shifted=f.dial_hz+(vlf?converter_hz:0U);
            if(shifted<30000||shifted>std::numeric_limits<unsigned>::max())continue;
            const auto km=legacy::detail::time_distance_km(f.time_preset,TimeSource::unknown,
                         site.latitude_deg,site.longitude_deg,f.dial_hz).value_or(21000.0);
            auto duplicate=std::find_if(candidates.begin(),candidates.end(),[&](const auto& c) {
                return c.row->dial_hz==f.dial_hz&&c.row->radio_mode==f.radio_mode&&
                       (c.row->time_preset==TimePreset::vlf)==vlf;
            });
            if(duplicate==candidates.end())
                candidates.push_back({&f,km,service_id_for_preset(f.time_preset),
                                      vlf?105.0:dwell(f.time_preset)});
            else if(km<duplicate->km) {
                duplicate->row=&f;duplicate->km=km;
                duplicate->service=service_id_for_preset(f.time_preset);
                duplicate->seconds=vlf?105.0:dwell(f.time_preset);
            }
        }
        std::stable_sort(candidates.begin(),candidates.end(),[](const auto& a,const auto& b) {
            if(a.km!=b.km)return a.km<b.km;
            if(a.service!=b.service)return a.service<b.service;
            return a.row->dial_hz<b.row->dial_hz;
        });
        // One nearby observation from each service comes before repeated
        // frequencies of the same service. Subsequent cycles still revisit
        // every frequency, so a weak or quiet band cannot starve others.
        std::vector<Candidate> fair;
        fair.reserve(candidates.size());
        std::vector<unsigned> services;
        for(const auto& c:candidates)
            if(std::find(services.begin(),services.end(),c.service)==services.end())services.push_back(c.service);
        for(std::size_t round=0;fair.size()<candidates.size();++round) {
            for(const auto service:services) {
                std::size_t ordinal=0;
                for(const auto& c:candidates)if(c.service==service) {
                    if(ordinal++==round){fair.push_back(c);break;}
                }
            }
        }
        candidates=std::move(fair);
        if(candidates.empty())message="No supported full-UTC time dials above 30 kHz";
        else message="Inter-pass time scan ready · geographically prioritized";
    }

    static unsigned service_id_for_preset(TimePreset p) {
        switch(p) {
        case TimePreset::wwv:case TimePreset::wwv_usb:case TimePreset::hla:return 1;
        case TimePreset::lf60:return 2;
        case TimePreset::dcf:return 3;
        case TimePreset::jjy:return 5;
        case TimePreset::mikes:return 6;
        case TimePreset::bpc:return 7;
        case TimePreset::als:return 8;
        case TimePreset::rbu:return 9;
        case TimePreset::pcsk:return 10;
        default:return 0;
        }
    }

    void tune(std::size_t i) {
        cursor=i;
        current=i;visit_audio=0;activity=false;dated_fix=false;
        visit_hz=static_cast<unsigned>(std::min<std::uint64_t>(candidates[i].row->dial_hz,
                                                               std::numeric_limits<unsigned>::max()));
        if(candidates[i].row->radio_mode=="USB")visit_hz+=static_cast<unsigned>(candidates[i].row->audio_hz);
        radio_dial=static_cast<double>(candidates[i].row->dial_hz)+
                   (candidates[i].row->time_preset==TimePreset::vlf?converter_hz:0U);
        segment_host_known=false;last_vlf_sample=0;vlf_consistent=0;vlf_anchored=false;pending_vlf.reset();
        monitor.discard_detections();
        monitor.retune(candidates[i].row->time_preset);
        paused=false;
        std::ostringstream out;
        out<<"Listening · "<<candidates[i].row->label<<" · "<<std::llround(candidates[i].km)<<" km";
        message=out.str();
    }

    void advance() {
        if(!candidates.empty())cursor=(current.value_or(cursor)+1)%candidates.size();
        current.reset();visit_audio=0;activity=false;
        monitor.retune(TimePreset::automatic);
    }

    std::optional<TimeFix> collect(double first_host,double chunk_seconds,
                                   std::chrono::steady_clock::time_point end) {
        auto snapshot=monitor.poll();
        if(snapshot.loss)message="Receiver gap · "+snapshot.status;
        else if(snapshot.status!="Legacy monitor disabled"&&snapshot.sample_end)
            message="Listening · "+std::to_string(visit_hz)+" Hz · "+
                std::to_string(snapshot.sample_end/legacy::sample_rate)+" s · "+snapshot.status;
        if(snapshot.time_status&&snapshot.time_status->activity.value_or(false))activity=true;
        if(current&&candidates[*current].row->time_preset==TimePreset::vlf&&converter_hz&&segment_host_known) {
            for(const auto& notice:snapshot.time_log.entries()) {
                const auto* tick=std::get_if<TickObservation>(&notice.evidence);
                if(!tick||tick->hz!=1000||
                   (tick->kind!=TickObservation::Kind::seconds_short&&
                    tick->kind!=TickObservation::Kind::seconds_100ms)||
                   tick->sample_index<=last_vlf_sample)continue;
                if(tick->marker_ms)vlf_anchored=true;
                activity=true;
                const std::uint64_t sample=tick->sample_index;
                if(last_vlf_sample&&sample-last_vlf_sample>45ULL*legacy::sample_rate)vlf_consistent=0;
                const double edge_utc=segment_host+static_cast<double>(sample)/legacy::sample_rate;
                if(!std::isfinite(edge_utc))continue;
                int phase=static_cast<int>(std::llround((std::round(edge_utc)-edge_utc)*1000.0));
                if(phase>500)phase-=1000;
                if(phase< -500)phase+=1000;
                const int difference=std::abs(phase-vlf_previous_phase);
                const int circular=std::min(difference,1000-difference);
                if(vlf_consistent&&circular>20)vlf_consistent=0;
                ++vlf_consistent;vlf_previous_phase=phase;last_vlf_sample=sample;
                if(vlf_anchored&&vlf_consistent>=2) {
                    pending_vlf=VlfTick{converter_hz==10000000U?1U:2U,visit_hz,phase,edge_utc};
                    vlf_consistent=2;
                }
            }
        }
        if(snapshot.time&&current&&candidates[*current].row->time_preset!=TimePreset::vlf) {
            const auto& fix=*snapshot.time;
            const auto& row=*candidates[*current].row;
            const bool source_ok=legacy::detail::source_allowed(row.time_preset,fix.source);
            const bool frame_ok=legacy::valid_radio_frame(fix.source,fix.utc_ms);
            if(fix.live&&source_ok&&frame_ok) {
                const double sample_host=first_host+chunk_seconds+
                    duration<double>(fix.observed-end).count();
                const double age=first_host+chunk_seconds-sample_host;
                if(!std::isfinite(age)||age<-.1||age>90.)return {};
                const double utc=static_cast<double>(fix.utc_ms)/1000.0;
                const double raw_ms=(utc-sample_host)*1000.0;
                if(std::isfinite(raw_ms)&&std::abs(raw_ms)<=4320.) {
                    TimeFix result{utc,static_cast<int>(std::llround(raw_ms)),service_id(fix.source),visit_hz};
                    if(result.source) {
                        // One calendar is one independent observation. Give
                        // the rest of the gap to the next service instead
                        // of replaying a cached minute on each audio block.
                        dated_fix=true;
                        std::ostringstream out;
                        out<<"Decoded full UTC · source "<<result.source<<" · "<<visit_hz<<" Hz";
                        message=out.str();
                        return result;
                    }
                }
            }
        }
        return {};
    }
};

TimeScan::TimeScan():impl_(std::make_unique<Impl>()) {}
TimeScan::~TimeScan()=default;

std::optional<double> TimeScan::dial(double host_utc,double idle_seconds,satellite::Site station) {
    auto& p=*impl_;
    if(!std::isfinite(host_utc)||!std::isfinite(idle_seconds)||idle_seconds<0) {
        p.message="Waiting · invalid time or idle interval";return {};
    }
    if(!p.last_site||*p.last_site!=station)p.build(station);
    if(p.candidates.empty())return {};
    if(p.current) {
        const auto& c=p.candidates[*p.current];
        // Only admitted PCM counts toward a decode dwell. Wall time between
        // callbacks must never make a quiet or disconnected receiver complete.
        const double used=p.visit_audio;
        const double full_remaining=std::max(0.0,c.seconds-used);
        if(p.dated_fix||used>=c.seconds||(used>=(c.row->time_preset==TimePreset::vlf?12.:quiet_screen_s)&&!p.activity)) {
            p.advance();
        } else if(idle_seconds+0.01<full_remaining) {
            p.message="Yield · protected satellite window before full UTC dwell";return {};
        } else {
            p.paused=false;
            return p.radio_dial;
        }
    }
    if(!p.current) {
        // Skip a candidate that cannot receive its complete calendar interval
        // in this gap, but leave cursor unchanged so it is not forgotten.
        for(std::size_t n=0;n<p.candidates.size();++n) {
            const auto i=(p.cursor+n)%p.candidates.size();
            if(idle_seconds+0.01<p.candidates[i].seconds)continue;
            p.tune(i);
            return p.radio_dial;
        }
        p.message="Yield · no full time-code dwell fits before next protected window";
        return {};
    }
    return {};
}

std::optional<TimeFix> TimeScan::consume(double first_host_utc,std::span<const float> pcm,
                                         bool discontinuity) {
    auto& p=*impl_;
    if(p.paused||!p.current||p.dated_fix||!std::isfinite(first_host_utc)||pcm.empty()||pcm.size()>input_rate)return {};
    if(first_host_utc<=0.||first_host_utc>=253402300800.)return {};
    if(discontinuity||(p.segment_host_known&&
           std::abs(first_host_utc-(p.segment_host+p.visit_audio))>.1)) {
        p.input({},input_rate,std::chrono::steady_clock::now(),{legacy::CaptureTiming::Source::uncertain});
        p.visit_audio=0;p.activity=false;
        p.pending_vlf.reset();p.last_vlf_sample=0;p.vlf_consistent=0;p.vlf_anchored=false;
        p.segment_host_known=false;
    }
    // Keep elapsed capture time in a bounded monotonic segment. The UTC
    // offset itself comes only from the original sample date and decoder.
    if(!p.segment_host_known) {
        p.segment_host=first_host_utc;p.segment_start=steady_clock::now();p.segment_host_known=true;
    }
    const double elapsed=first_host_utc-p.segment_host+static_cast<double>(pcm.size())/input_rate;
    const auto end=p.segment_start+duration_cast<steady_clock::duration>(duration<double>(elapsed));
    p.input(pcm,input_rate,end,{legacy::CaptureTiming::Source::provider,0});
    p.visit_audio+=static_cast<double>(pcm.size())/input_rate;
    return p.collect(first_host_utc,static_cast<double>(pcm.size())/input_rate,end);
}

void TimeScan::pause() {
    auto& p=*impl_;
    if(p.current&&!p.candidates.empty())p.cursor=(*p.current+1)%p.candidates.size();
    p.pending_vlf.reset();p.paused=true;p.current.reset();p.visit_audio=0;p.activity=false;p.segment_host_known=false;
    p.monitor.discard_detections();p.monitor.retune(legacy::TimePreset::automatic);
    p.message="Paused · satellite window has priority";
}

void TimeScan::reset() {
    auto& p=*impl_;p.candidates.clear();p.current.reset();p.cursor=0;p.visit_audio=0;
    p.paused=false;p.activity=false;p.last_site.reset();
    p.pending_vlf.reset();p.segment_host_known=false;p.vlf_anchored=false;p.vlf_consistent=0;
    p.monitor.discard_detections();p.monitor.retune(legacy::TimePreset::automatic);
    p.message="Time scan reset";
}

void TimeScan::vlf_converter(unsigned offset_hz) {
    auto& p=*impl_;
    if(offset_hz!=0&&offset_hz!=10000000U&&offset_hz!=125000000U)offset_hz=0;
    if(p.converter_hz==offset_hz)return;
    p.converter_hz=offset_hz;p.last_site.reset();p.candidates.clear();p.current.reset();p.cursor=0;
    p.pending_vlf.reset();p.last_vlf_sample=0;p.vlf_consistent=0;p.vlf_anchored=false;p.segment_host_known=false;
    p.monitor.discard_detections();p.monitor.retune(legacy::TimePreset::automatic);
    p.message=offset_hz?"VLF scan enabled · waiting for next dial plan":"VLF scan disabled";
}

std::optional<VlfTick> TimeScan::take_vlf_tick() {
    auto& p=*impl_;auto result=std::move(p.pending_vlf);p.pending_vlf.reset();return result;
}

double TimeScan::processed_seconds() const {
    return double(impl_->monitor.position().sample_end)/legacy::sample_rate;
}

std::string TimeScan::status() const {return impl_->message;}
} // namespace datapump::gui::tunnel_ui
