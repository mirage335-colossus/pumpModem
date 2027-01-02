#include "diagnostics.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "datapump/tunnel/sonate_page.hpp"
#include "datapump/virtual_build_revision.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <vector>

namespace datapump::virtual_radio {
void record(Diagnostic event) noexcept {
    if(auto s=endpoint())s->log(event);
}
void record(const std::shared_ptr<Endpoint>& expected,Diagnostic event) noexcept {
    if(expected&&expected==endpoint())expected->log(event);
}

namespace {
const char* name(Modem value) {
    switch(value) {
    case Modem::station:return "clock";
    case Modem::fast:return "Fast";
    case Modem::matrix:return "Matrix";
    case Modem::matrix_satellite:return "Matrix-sat";
    case Modem::tunnel:return "Tunnel";
    case Modem::relay:return "relay";
    case Modem::legacy:return "Legacy";
    }
    return "?";
}
const char* name(Outcome value) {
    switch(value) {
    case Outcome::clock:return "timeline";
    case Outcome::scheduled:return "scheduled";
    case Outcome::played:return "TX-played";
    case Outcome::tx_failed:return "TX-failed";
    case Outcome::cancelled:return "cancelled";
    case Outcome::partial:return "TX-partial";
    case Outcome::received:return "RX-message";
    case Outcome::incomplete:return "RX-incomplete";
    case Outcome::rx_failed:return "RX-failed";
    case Outcome::pass_end:return "pass-end";
    case Outcome::strong:return "strong";
    case Outcome::weak:return "weak";
    case Outcome::erasure:return "erasure";
    case Outcome::verified:return "verified";
    case Outcome::refined:return "refined";
    case Outcome::relayed:return "relayed";
    case Outcome::outside_capture:return "outside-capture";
    case Outcome::below_horizon:return "below-horizon";
    case Outcome::busy:return "busy";
    case Outcome::greeting:return "greeting";
    case Outcome::weak_uplink:return "weak-uplink";
    case Outcome::invalid_uplink:return "invalid-uplink";
    case Outcome::interrupted:return "interrupted";
    case Outcome::collision:return "collision";
    case Outcome::missed_key:return "missed-key";
    case Outcome::overload:return "overload";
    case Outcome::observation:return "RX-observation";
    case Outcome::rf_window:return "RF-window";
    }
    return "?";
}
const char* name(Backend value) {
    switch(value) {
    case Backend::cpu:return "CPU";
    case Backend::gpu:return "GPU";
    case Backend::mixed:return "CPU+GPU";
    default:return "unmeasured";
    }
}
const char* name(Mode mode) {
    switch(mode) {
    case Mode::usb:return "USB";
    case Mode::lsb:return "LSB";
    case Mode::am:return "AM";
    case Mode::fm:return "FM";
    case Mode::if12:return "IF12";
    }
    return "?";
}
const char* name(Missing value) {
    switch(value) {
    case Missing::discontinuity:return "discontinuity";
    case Missing::short_capture:return "short-capture";
    case Missing::retune:return "retune";
    case Missing::timeline:return "timeline";
    case Missing::outside_search:return "outside-search";
    case Missing::empty_capture:return "empty-capture";
    default:return "unknown";
    }
}
const char* name(Reason value) {
    switch(value) {
    case Reason::site_unset:return "site-unset";
    case Reason::orbit_unavailable:return "orbit-unavailable";
    case Reason::setting_changed:return "setting-changed";
    case Reason::discontinuity:return "discontinuity";
    case Reason::framing:return "framing";
    case Reason::clipped:return "clipped";
    case Reason::tone_mismatch:return "tone-mismatch";
    case Reason::absent_source:return "absent-source";
    case Reason::incomplete:return "incomplete";
    default:return "unknown";
    }
}
double coarse(double v,double step,double limit) {
    return std::isfinite(v)?step*std::round(std::clamp(v,-limit,limit)/step):unmeasured;
}
void positions(std::ostream& out,const std::bitset<150>& set) {
    bool first=true;
    for(unsigned i=0;i<set.size();++i)if(set[i]) {
        if(!first)out<<',';
        first=false;
        out<<i;
        unsigned last=i;
        while(last+1<set.size()&&set[last+1])++last;
        if(last!=i)out<<'-'<<last;
        i=last;
    }
    if(first)out<<"none";
}
}

void DiagnosticLog::append(Diagnostic e,double utc,std::uint64_t epoch,unsigned rate) {
    e.bits=e.bits/10+(e.bits%10!=0);
    if(e.backend==Backend::unknown&&(e.modem==Modem::tunnel||e.modem==Modem::relay))
        e.backend=Backend::cpu;
    std::lock_guard guard(lock);
    if(closed)return;
    // Never retain an absolute activity timeline in the history. Compare
    // independent reports by epoch and public position, not by date/site.
    if(!written||origin_epoch!=epoch){origin_epoch=epoch;origin_utc=utc;}
    if(!(std::abs(e.utc-utc)<600.))e.utc=utc;
    e.utc=std::round(e.utc-origin_utc);
    e.elevation_deg=coarse(e.elevation_deg,15.,90.);
    e.age_days=coarse(e.age_days,1.,365.);
    e.uplink_dbm=coarse(e.uplink_dbm,3.,300.);
    e.modeled_signal_dbfs=coarse(e.modeled_signal_dbfs,3.,300.);
    e.modeled_background_dbfs=coarse(e.modeled_background_dbfs,3.,300.);
    e.modeled_offset_hz=coarse(e.modeled_offset_hz,25.,50000.);
    e.error_hz=coarse(e.error_hz,e.modem==Modem::relay?25.:1.,50000.);
    e.vote=coarse(e.vote,1.,10000.);
    e.ratio=coarse(e.ratio,.01,100.);
    e.timing_s=coarse(e.timing_s,.01,10.);
    e.processing_s=coarse(e.processing_s,.01,600.);
    e.profiles_s=coarse(e.profiles_s,.01,600.);
    e.marker_ratio=coarse(e.marker_ratio,.01,100.);
    const auto cpu=execution::process_cpu_seconds();
    const double elapsed=cpu_start&&cpu&&*cpu>=*cpu_start?*cpu-*cpu_start:-1.;
    recent[written++%capacity]={e,epoch,rate,std::chrono::duration<double>(Clock::now()-start).count(),elapsed};
}

void DiagnosticLog::clear() {
    std::lock_guard guard(lock);
    closed=true;
    recent={};
    written=origin_epoch=0;
    origin_utc=0;
}

std::string DiagnosticLog::report(bool guest,double utc,std::uint64_t epoch,unsigned rate,
                                  const Radio& radio,double sample_ppm,double rf_ppm,
                                  std::optional<Speaker::Stats> monitor,bool monitor_failed) {
    // Copy the bounded records under the lock. Formatting never holds up
    // the station clock or any receiver worker.
    std::vector<Entry> snapshot;
    snapshot.reserve(capacity);
    std::uint64_t dropped=0;
    {
        std::lock_guard guard(lock);
        if(closed)return {};
        utc=written&&epoch==origin_epoch?std::round(utc-origin_utc):0.;
        if(written>capacity)dropped=written-capacity;
        for(auto i=dropped;i<written;++i)snapshot.push_back(recent[i%capacity]);
    }
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out<<"Data Pump " DATAPUMP_VERSION " | Virtual "<<(guest?"guest":"host")
       <<" | local metadata v3 | build revision " DATAPUMP_BUILD_REVISION "\n";
    out<<"sim_s="<<std::fixed<<std::setprecision(0)<<utc<<" epoch="<<epoch<<" requested="<<rate<<"x"
       <<" RX="<<name(radio.rx_mode)<<" TX="<<name(radio.tx_mode)
       <<" RX_site="<<(radio.site_valid?"set":"unset")
       <<" TX_site="<<(radio.tx_site_valid?"set":"unset")
       <<" tunnel_sat="<<radio.tunnel_norad
       <<" noise_dB="<<radio.noise_db<<" spread="<<radio.spread
       <<" sample_ppm="<<std::round(sample_ppm)<<" RF_ppm="<<std::setprecision(1)<<rf_ppm
       <<" gain_dBi="<<radio.antenna_gain_dbi<<" indoor_dB="<<radio.indoor_loss_db
       <<" path_dB="<<radio.downlink_loss_db<<" margin_dB="<<radio.margin_db
       <<" power_W="<<radio.power_w<<"\n";
    out<<"speaker="<<(monitor_failed?"failed":!monitor?"off":rate>6?"muted":monitor->started?"started":"waiting");
    if(monitor)out<<" queued_blocks="<<monitor->queued<<" underruns="<<monitor->underruns
                  <<" dropped_blocks="<<monitor->dropped<<" (current monitor, epoch and rate)";
    out<<"\nevents="<<snapshot.size()<<" older_discarded="<<dropped
       <<" | sim_s relative to first event in epoch (key can precede it), +wall and CPU_s since attach\n"
         "n10 = length rounded up in 10-bit units. p = public SONATE-2 coordinate (0-149).\n"
         "Strong/weak are confidence only. Correct/wrong compare decisions to a verified page.\n"
         "SONATE-2 profiles are independent. Candidates include strong. Minimum page = "
       <<tunnel::sonate::source_count<<" distinct positions.\n"
         "search_s is one chosen view. profiles_s covers all scheduled profiles on this block.\n"
         "Matrix RX-closed marks episode closure before any deferred attachment checks.\n"
         "TX playback and relay emission do not confirm delivery.\n";
    const Entry* previous_decision=nullptr;
    for(const auto& row:snapshot) {
        const auto& e=row.event;
        out<<"sim_s="<<std::setprecision(0)<<e.utc<<std::setprecision(1);
        const bool closure=(e.modem==Modem::matrix||e.modem==Modem::matrix_satellite)&&e.outcome==Outcome::received;
        out<<" +"<<row.wall<<" e"<<row.epoch<<' '<<row.rate<<"x "<<name(e.modem)<<' '
           <<(closure?"RX-closed":name(e.outcome));
        if(e.modem!=Modem::station)out<<' '<<name(e.backend);
        if(e.bits)out<<" n10="<<e.bits;
        if(e.cpu_jobs||e.gpu_jobs)out<<" CPU_jobs="<<e.cpu_jobs<<" GPU_jobs="<<e.gpu_jobs;
        if(e.workers)out<<" workers="<<e.workers;
        if(e.workers||e.backlog_samples||e.peak_backlog_samples||e.tracking>=0)
            out<<" backlog_samples="<<e.backlog_samples<<" peak_backlog_samples="<<e.peak_backlog_samples;
        if(e.norad)out<<" sat="<<e.norad;
        if(e.fields)out<<" fields="<<e.fields;
        if(e.required)out<<" K="<<e.required;
        if(e.position>=0)out<<" p="<<e.position;
        if(e.field_profile)out<<" profile="<<tunnel::sonate::profile_name(*e.field_profile);
        if(e.modem==Modem::tunnel&&e.norad==59112) {
            // An absent decision is different from an explicit erasure.
            // Infer only interior holes on the known public calendar.
            if(e.outcome==Outcome::pass_end||e.outcome==Outcome::incomplete||
               (e.outcome==Outcome::interrupted&&e.position<0))previous_decision=nullptr;
            // Only the Sensitive calendar advances one position per key.
            // Paired keys carry two coordinates and intentional quiet slots.
            if(e.field_profile.value_or(tunnel::sonate::Profile::sensitive)==tunnel::sonate::Profile::sensitive&&
               e.position>=0&&(e.outcome==Outcome::strong||e.outcome==Outcome::weak||e.outcome==Outcome::erasure)) {
                if(previous_decision&&row.epoch==previous_decision->epoch) {
                    const auto& prior=previous_decision->event;
                    const int steps=(e.position-prior.position+150)%150;
                    if(steps>1&&steps<=96&&e.utc-prior.utc==steps*4.) {
                        std::bitset<150> holes;
                        for(int j=1;j<steps;++j)holes.set((prior.position+j)%150);
                        out<<" no_decision=";positions(out,holes);
                    }
                }
                previous_decision=&row;
            }
        }
        if(std::isfinite(e.error_hz))out<<(e.modem==Modem::relay?" uplink_residual_Hz=":" offset_Hz=")<<int(e.error_hz);
        if(e.screened)out<<" screened="<<e.screened;
        if(std::isfinite(e.reserve_db))out<<" headroom_dB="<<std::round(e.reserve_db);
        if(std::isfinite(e.elevation_deg))out<<" peak_deg~"<<int(e.elevation_deg);
        if(std::isfinite(e.age_days))out<<" orbit_days~"<<int(e.age_days);
        if(std::isfinite(e.planned_watts))out<<" planned_W="<<e.planned_watts;
        if(e.drive_percent>=0)out<<" drive_pct="<<e.drive_percent;
        if(e.reason!=Reason::none)out<<" reason="<<name(e.reason);
        if(std::isfinite(e.uplink_dbm))out<<" uplink_dBm="<<int(e.uplink_dbm);
        if(e.outcome==Outcome::rf_window) {
            out<<" RF="<<(!e.rf_blocks?"no-listener":
                e.rf_no_carrier_blocks+e.rf_missing_site_blocks<e.rf_blocks?"present":"absent");
            if(e.rf_missing_site_blocks)out<<" missing-site";
            if(e.rf_flat_blocks)out<<" flat";
            if(e.rf_archive_blocks)out<<" range-noise";
            if(e.rf_preset_blocks)out<<" preset";
            if(e.rf_generated_blocks)out<<" generated";
            if(e.rf_invalid_blocks)out<<" invalid";
            if(std::isfinite(e.modeled_offset_hz))out<<" downlink_residual_Hz="<<int(e.modeled_offset_hz);
            if(std::isfinite(e.modeled_signal_dbfs))out<<" signal_dBFS="<<int(e.modeled_signal_dbfs);
            if(std::isfinite(e.modeled_background_dbfs))out<<" floor_dBFS="<<int(e.modeled_background_dbfs);
            if(std::isfinite(e.modeled_signal_dbfs)&&std::isfinite(e.modeled_background_dbfs))
                out<<" modeled_CN0_dBHz~"<<std::lround(e.modeled_signal_dbfs-e.modeled_background_dbfs+
                    10*std::log10(sample_rate/2.));
        }
        if(e.missing!=Missing::none)out<<" missing="<<name(e.missing);
        if(e.samples)out<<" samples="<<e.samples;
        if((e.modem==Modem::matrix||e.modem==Modem::matrix_satellite)&&(e.samples||e.stream_breaks))
            out<<" input_gaps="<<e.stream_breaks;
        if(e.tracking>=0)out<<" vote="<<e.vote<<" ratio="<<std::setprecision(2)<<e.ratio
           <<" delay_s="<<e.timing_s<<" search_s="<<e.processing_s<<" tracked="<<e.tracking
           <<" cleared_blocks="<<e.cleared_blocks<<" stream_breaks="<<e.stream_breaks<<std::setprecision(1);
        if(std::isfinite(e.marker_ratio))
            out<<" marker_ratio="<<std::setprecision(2)<<e.marker_ratio<<std::setprecision(1)
               <<" marker="<<(e.marker_accepted?"pass":"reject");
        if(e.strong_positions>=0)out<<" strong_positions="<<e.strong_positions;
        if(e.candidate_positions>=0)out<<" candidates="<<e.candidate_positions;
        if(std::isfinite(e.profiles_s))
            out<<" profiles_s="<<std::setprecision(2)<<e.profiles_s<<std::setprecision(1)
               <<" after_profiles_samples="<<e.after_profiles_samples;
        if(e.correct.any()||e.wrong.any()) {
            out<<" correct=";positions(out,e.correct);
            out<<" wrong=";positions(out,e.wrong);
        }
        if(row.cpu>=0)out<<" CPU_s="<<row.cpu;
        out<<'\n';
    }
    return out.str();
}
}
