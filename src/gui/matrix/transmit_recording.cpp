#include "transmit_recording.hpp"

#include "pass_recording.hpp"

#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <span>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace datapump::gui::matrix_ui {
namespace {

void number(std::ostream& out,double value) {
    if(std::isfinite(value))out<<std::setprecision(std::numeric_limits<double>::max_digits10)<<value;
    else out<<'-';
}
void optional_number(std::ostream& out,const std::optional<double>& value) {
    if(value&&std::isfinite(*value))number(out,*value);else out<<'-';
}
void optional_unsigned(std::ostream& out,const std::optional<unsigned>& value) {
    if(value)out<<*value;else out<<'-';
}
void optional_bool(std::ostream& out,const std::optional<bool>& value) {
    if(value)out<<*value;else out<<'-';
}
void optional_long(std::ostream& out,const std::optional<long>& value) {
    if(value)out<<*value;else out<<'-';
}
std::int64_t utc_ns(matrix::UtcTime value) {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(value.time_since_epoch()).count();
}
void utc(std::ostream& out,matrix::UtcTime value) {out<<utc_ns(value);}
void optional_utc(std::ostream& out,const std::optional<matrix::UtcTime>& value) {
    if(value)utc(out,*value);else out<<'-';
}
void relative(std::ostream& out,double value,double origin) {
    if(std::isfinite(value)&&std::isfinite(origin))number(out,value-origin);else out<<'-';
}
void optional_relative(std::ostream& out,const std::optional<double>& value,double origin) {
    if(value)relative(out,*value,origin);else out<<'-';
}
void optional_utc_relative(std::ostream& out,const std::optional<matrix::UtcTime>& value,
                           matrix::UtcTime origin) {
    if(value)number(out,std::chrono::duration<double>(*value-origin).count());else out<<'-';
}
std::string_view stop_reason_name(TxStopReason reason) noexcept {
    switch(reason) {
        case TxStopReason::none:return "none";
        case TxStopReason::operator_cancel:return "operator_cancel";
        case TxStopReason::station_changed:return "station_changed";
        case TxStopReason::clock_changed:return "clock_changed";
        case TxStopReason::pair_timeout:return "pair_timeout";
        case TxStopReason::missed_opening:return "missed_opening";
        case TxStopReason::launch_expired:return "launch_expired";
        case TxStopReason::tracking_changed:return "tracking_changed";
        case TxStopReason::link_blocked:return "link_blocked";
        case TxStopReason::predictions_changed:return "predictions_changed";
        case TxStopReason::preflight_failed:return "preflight_failed";
        case TxStopReason::closed:return "closed";
    }
    return "unknown";
}
void fail_stream(std::ofstream& out) {
    out.flush();
    if(!out)throw std::runtime_error("write_failed");
    out.close();
    if(!out)throw std::runtime_error("close_failed");
}

} // namespace

std::string_view tx_wait_label(TxWait wait) noexcept {
    switch(wait) {
        case TxWait::none:return "-";
        case TxWait::pairing:return "IC-7100 USB pairing";
        case TxWait::quiet:return "quiet interval";
        case TxWait::receiver_shutdown:return "receiver shutdown";
        case TxWait::duplex_capture:return "duplex capture";
        case TxWait::pep:return "radio PEP confirmation";
        case TxWait::channel_power:return "Matrix channel and power";
        case TxWait::split_drive:return "IC-7100 split, RF power and USB MOD";
        case TxWait::capture_shutdown:return "capture shutdown";
        case TxWait::preparation:return "radio or audio preparation";
    }
    return "-";
}

std::string save_transmit_recording(const TransmitRecording& record,std::filesystem::path directory) {
    std::filesystem::path reserved=directory;
    try {
        reserved=reserve_recording_directory(std::move(directory),true);
    } catch(...) {
        return "TX recording failed · directory unavailable"+
            (reserved.empty()?std::string{}:" · "+reserved.string());
    }
    try {
        const auto log=record.meters;
        const auto samples=log?log->values():std::span<const satellite::TransmitMeterSample>{};
        const auto dropped=log?log->dropped():0;
        const auto opening_s=std::chrono::duration<double>(record.opening.time_since_epoch()).count();
        const bool meter_complete=log&&!samples.empty()&&dropped==0;
        {
            std::ofstream out(reserved/"tx.tsv",std::ios::binary|std::ios::trunc);
            out.imbue(std::locale::classic());
            if(!out)return "TX recording failed · file open failed · "+reserved.string();
            out<<"# datapump_matrix_tx_v1 time_unit=unix_seconds delta_unit=seconds precision=double_roundtrip"
                 " meter_completeness=no_drops_in_nonempty_sparse_sample_log; sparse_samples_only;"
                 " power_fields_are_settings_not_rf_measurements\n"
               <<"norad\tqueued_utc_s\tqueued_from_opening_s\topening_utc_ns\tprepared_utc_s\tprepared_from_opening_s"
                 "\tauthorized_utc_s\tauthorized_from_opening_s\tdata_start_utc_ns\tdata_start_from_opening_s"
                 "\tkeyed_utc_s\tkeyed_from_opening_s\tplanned_end_utc_s\tplanned_end_from_opening_s"
                 "\tlatest_end_utc_s\tlatest_end_from_opening_s\tdata_ordinal\twaveform_complete\tcancelled"
                 "\tplayback_error\tstation_fault\tstop_reason\tframes\tkeyed\topening_watts\trf_power\tusb_mod"
                 "\tplayback_gain\tgrid_seconds\tcourtesy_percent_preflight\tautomatic_courtesy\tautomatic_power"
                 "\tplayback_l_raw\tplayback_l_max\tplayback_l_gain_db\tplayback_l_enabled"
                 "\tplayback_r_raw\tplayback_r_max\tplayback_r_gain_db\tplayback_r_enabled"
                 "\tmeter_samples\tmeter_dropped\tmeter_complete\twaiting_at_stop\n";
            out<<record.norad<<'\t';number(out,record.queued_utc);out<<'\t';relative(out,record.queued_utc,opening_s);
            out<<'\t';utc(out,record.opening);out<<'\t';
            optional_number(out,record.prepared_utc);out<<'\t';optional_relative(out,record.prepared_utc,
                opening_s);out<<'\t';
            optional_number(out,record.authorized_utc);out<<'\t';optional_relative(out,record.authorized_utc,
                opening_s);out<<'\t';
            optional_utc(out,record.data_start);out<<'\t';optional_utc_relative(out,record.data_start,record.opening);out<<'\t';
            optional_number(out,record.observation.keyed_utc);out<<'\t';optional_relative(out,record.observation.keyed_utc,opening_s);
            out<<'\t';number(out,record.planned_end_utc);out<<'\t';relative(out,record.planned_end_utc,opening_s);out<<'\t';
            number(out,record.latest_end_utc);out<<'\t';relative(out,record.latest_end_utc,opening_s);out<<'\t';
            if(record.data_ordinal)out<<*record.data_ordinal;else out<<'-';
            out<<'\t'<<record.waveform_complete<<'\t'<<record.cancelled<<'\t'<<record.playback_error<<'\t'
               <<record.station_fault<<'\t'<<stop_reason_name(record.stop_reason)<<'\t'<<record.frames<<'\t'
               <<record.observation.keyed<<'\t';
            // Audio preparation alone gives no evidence of a radio setting.
            if(record.observation.opening_watts>0)number(out,record.observation.opening_watts);else out<<'-';
            out<<'\t';optional_unsigned(out,record.observation.rf_power);
            out<<'\t';optional_unsigned(out,record.observation.usb_mod);out<<'\t';optional_number(out,record.playback_gain);
            out<<'\t';optional_number(out,record.grid_seconds);out<<'\t';optional_unsigned(out,record.courtesy_percent);
            out<<'\t';optional_bool(out,record.automatic_courtesy);out<<'\t';optional_bool(out,record.automatic_power);
            for(const auto& channel:record.observation.playback.channels) {
                out<<'\t';optional_long(out,channel.raw);out<<'\t';optional_long(out,channel.maximum);
                out<<'\t';optional_number(out,channel.gain_db);out<<'\t';optional_bool(out,channel.enabled);
            }
            out<<'\t'<<samples.size()<<'\t'<<dropped
               <<'\t'<<meter_complete<<'\t'<<tx_wait_label(record.waiting_at_stop)<<'\n';
            fail_stream(out);
        }
        {
            std::ofstream out(reserved/"meters.tsv",std::ios::binary|std::ios::trunc);
            out.imbue(std::locale::classic());
            if(!out)return "TX recording failed · file open failed · "+reserved.string();
            out<<"# datapump_matrix_meters_v1 rows="<<samples.size()<<" dropped="<<dropped
               <<" complete="<<meter_complete<<" completeness=no_drops_in_nonempty_sparse_sample_log"
                 " sparse_samples_only power_fields_are_settings_not_rf_measurements"
                 " time_unit=unix_seconds precision=double_roundtrip\n"
               <<"utc_s\tfrom_opening_s\ttx_dial_hz\ttx_power_watts\trf_power\tusb_mod\tforward\talc\tswr\tvd\n";
            for(const auto& sample:samples) {
                number(out,sample.utc);out<<'\t';relative(out,sample.utc,opening_s);out<<'\t';number(out,sample.tx_dial_hz);
                out<<'\t';optional_number(out,sample.tx_power_watts);out<<'\t';optional_unsigned(out,sample.rf_power);
                out<<'\t';optional_unsigned(out,sample.usb_mod);out<<'\t';optional_unsigned(out,sample.meters.forward);
                out<<'\t';optional_unsigned(out,sample.meters.alc);out<<'\t';optional_unsigned(out,sample.meters.swr);
                out<<'\t';optional_unsigned(out,sample.meters.vd);out<<'\n';
            }
            fail_stream(out);
        }
        return "TX recording saved · "+reserved.string();
    } catch(const std::exception& error) {
        const std::string category=std::string_view(error.what())=="write_failed"?"write failed":
            std::string_view(error.what())=="close_failed"?"close failed":"serialization failed";
        return "TX recording failed · "+category+" · "+reserved.string();
    } catch(...) {
        return "TX recording failed · serialization unavailable · "+reserved.string();
    }
}

} // namespace datapump::gui::matrix_ui
