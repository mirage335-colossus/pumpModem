#include "diagnostics.hpp"
#include "datapump/virtual_radio/device.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>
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
void timestamp(std::ostream& out,double utc) {
    if(!(utc>0&&utc<1e12)) {out<<"unknown";return;}
    const auto time=static_cast<std::time_t>(utc);
    std::tm date{};
#ifdef _WIN32
    gmtime_s(&date,&time);
#else
    gmtime_r(&time,&date);
#endif
    out<<std::put_time(&date,"%Y-%m-%dT%H:%M:%SZ");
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
    if(!e.utc)e.utc=utc;
    e.bits=e.bits/10+(e.bits%10!=0);
    if(e.backend==Backend::unknown&&(e.modem==Modem::tunnel||e.modem==Modem::relay))
        e.backend=Backend::cpu;
    std::lock_guard guard(lock);
    if(closed)return;
    const auto cpu=execution::process_cpu_seconds();
    const double elapsed=cpu_start&&cpu&&*cpu>=*cpu_start?*cpu-*cpu_start:-1.;
    recent[written++%capacity]={e,epoch,rate,std::chrono::duration<double>(Clock::now()-start).count(),elapsed};
}

void DiagnosticLog::clear() {
    std::lock_guard guard(lock);
    closed=true;
    recent={};
    written=0;
}

std::string DiagnosticLog::report(bool guest,double utc,std::uint64_t epoch,unsigned rate,
                                  const Radio& radio,double sample_ppm,double rf_ppm) {
    // Copy the bounded records under the lock. Formatting never holds up
    // the station clock or any receiver worker.
    std::vector<Entry> snapshot;
    snapshot.reserve(capacity);
    std::uint64_t dropped=0;
    {
        std::lock_guard guard(lock);
        if(closed)return {};
        if(written>capacity)dropped=written-capacity;
        for(auto i=dropped;i<written;++i)snapshot.push_back(recent[i%capacity]);
    }
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out<<"Data Pump " DATAPUMP_VERSION " | Virtual "<<(guest?"guest":"host")<<" | local metadata v1\n";
    timestamp(out,utc);
    out<<" epoch="<<epoch<<" requested="<<rate<<"x"
       <<" RX="<<name(radio.rx_mode)<<" TX="<<name(radio.tx_mode)
       <<" noise_dB="<<radio.noise_db<<" spread="<<radio.spread
       <<" sample_ppm="<<std::fixed<<std::setprecision(3)<<sample_ppm<<" RF_ppm="<<rf_ppm
       <<" gain_dBi="<<radio.antenna_gain_dbi<<" indoor_dB="<<radio.indoor_loss_db
       <<" path_dB="<<radio.downlink_loss_db<<" auto_sensitivity_margin_dB="<<radio.margin_db
       <<" power_W="<<radio.power_w<<"\n";
    out<<"events="<<snapshot.size()<<" older_discarded="<<dropped
       <<" | UTC, wall seconds since attach, epoch, requested rate, process CPU seconds since attach\n"
         "n10 = length rounded up in 10-bit units. p = public SONATE-2 coordinate (0-149).\n"
         "Strong/weak are confidence only. Correct/wrong compare decisions to a verified page.\n"
         "Matrix RX-closed marks episode closure before any deferred attachment checks.\n"
         "TX playback and relay emission do not confirm delivery.\n";
    for(const auto& row:snapshot) {
        const auto& e=row.event;
        timestamp(out,e.utc);
        const bool closure=(e.modem==Modem::matrix||e.modem==Modem::matrix_satellite)&&e.outcome==Outcome::received;
        out<<" +"<<row.wall<<" e"<<row.epoch<<' '<<row.rate<<"x "<<name(e.modem)<<' '
           <<(closure?"RX-closed":name(e.outcome));
        if(e.modem!=Modem::station)out<<' '<<name(e.backend);
        if(e.bits)out<<" n10="<<e.bits;
        if(e.cpu_jobs||e.gpu_jobs)out<<" CPU_jobs="<<e.cpu_jobs<<" GPU_jobs="<<e.gpu_jobs;
        if(e.workers)out<<" workers="<<e.workers<<" backlog_samples="<<e.backlog_samples
                        <<" peak_backlog_samples="<<e.peak_backlog_samples;
        if(e.norad)out<<" sat="<<e.norad;
        if(e.fields)out<<" fields="<<e.fields;
        if(e.required)out<<" K="<<e.required;
        if(e.position>=0)out<<" p="<<e.position;
        if(e.error_hz)out<<" offset_Hz="<<std::round(e.error_hz);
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
