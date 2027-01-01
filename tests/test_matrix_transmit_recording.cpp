#include "gui/matrix/transmit_recording.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
namespace mu=datapump::gui::matrix_ui;
void require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
std::string read(const std::filesystem::path& path) {
    std::ifstream input(path,std::ios::binary);
    return {std::istreambuf_iterator<char>(input),{}};
}
struct Scratch {
    std::filesystem::path directory;
    Scratch() {
        const auto stamp=std::chrono::steady_clock::now().time_since_epoch().count();
        for(unsigned i=0;i<100;++i) {
            directory=std::filesystem::temp_directory_path()/
                ("matrix-tx-record-test-"+std::to_string(stamp)+"-"+std::to_string(i));
            if(std::filesystem::create_directory(directory))return;
        }
        throw std::runtime_error("Cannot reserve TX recording test directory");
    }
    ~Scratch() {std::error_code error;std::filesystem::remove_all(directory,error);}
};

void positive_contract() {
    Scratch scratch;
    mu::TransmitRecording record;
    record.norad=25544;
    record.opening=datapump::matrix::UtcTime{std::chrono::seconds{1'800'000'000}};
    record.queued_utc=1'800'000'001.25;
    record.prepared_utc=1'800'000'002.5;
    record.authorized_utc=1'800'000'003.;
    record.data_start=record.opening+std::chrono::seconds{5};
    record.data_ordinal=0;
    record.planned_end_utc=1'800'000'060.;
    record.latest_end_utc=1'800'000'065.;
    record.waveform_complete=true;
    record.stop_reason=mu::TxStopReason::operator_cancel;
    record.frames=48'000;
    record.observation.keyed=true;
    record.observation.keyed_utc=1'800'000'004.;
    record.observation.opening_watts=19.5;
    record.observation.rf_power=180;
    record.observation.usb_mod=42;
    record.observation.playback=mu::ic7100_pcm_description(0,128,1,-12800,100,{120,119},{1,1});
    record.playback_gain=.75;
    record.grid_seconds=60.;
    record.courtesy_percent=0;
    record.automatic_courtesy=false;
    record.automatic_power=true;
    record.meters->append({.utc=1'800'000'004.25,.tx_dial_hz=435'500'000.,.tx_power_watts=19.25,
        .rf_power=180,.usb_mod=42,.meters={.forward=102,.alc=0,.swr=13,.vd=210}});
    const auto path=scratch.directory/"positive";
    const auto status=mu::save_transmit_recording(record,path);
    require(status.find("TX recording saved")!=std::string::npos,"A complete TX journal did not save");
    const auto tx=read(path/"tx.tsv"),meters=read(path/"meters.tsv");
    require(tx.find("datapump_matrix_tx_v1")!=std::string::npos&&
        tx.find("opening_utc_ns")!=std::string::npos&&
        tx.find("courtesy_percent_preflight\tautomatic_courtesy\tautomatic_power")!=std::string::npos&&
        tx.find("playback_l_raw\tplayback_l_max\tplayback_l_gain_db\tplayback_l_enabled")!=std::string::npos&&
        tx.find("meter_samples\tmeter_dropped\tmeter_complete")!=std::string::npos,
        "The TX summary lacks its explicit numeric schema");
    require(tx.find("1800000001.25")!=std::string::npos&&tx.find("1800000004")!=std::string::npos&&
        tx.find("1800000060")!=std::string::npos&&tx.find("5000000000")!=std::string::npos&&
        tx.find("operator_cancel")!=std::string::npos,
        "TX evidence lost UTC timing precision or the planned timing window");
    require(tx.find("\t0\t1\t0\t0\t0\toperator_cancel\t48000\t1\t19.5\t180\t42\t0.75\t60\t0\t0\t1")!=std::string::npos&&
        tx.find("\t120\t128\t-8\t1\t119\t128\t-9\t1\t1\t0\t1")!=std::string::npos,
        "TX evidence lost zero-valued ordinal/meter distinctions or completion state");
    require(meters.find("datapump_matrix_meters_v1 rows=1 dropped=0 complete=1")!=std::string::npos&&
        meters.find("1800000004.25")!=std::string::npos&&meters.find("435500000")!=std::string::npos&&
        meters.find("\t102\t0\t13\t210")!=std::string::npos,
        "Sparse meter values were not preserved in the numeric meter journal");
}

void missing_and_preflight_contract() {
    Scratch scratch;
    mu::TransmitRecording record;
    record.norad=123;
    record.opening=datapump::matrix::UtcTime{std::chrono::seconds{1'700'000'000}};
    record.cancelled=true;
    record.playback_error=true;
    record.station_fault=true;
    record.observation.keyed=false;
    record.observation.station="secret station label";
    record.observation.reference="secret reference detail";
    record.observation.meters="secret meter text";
    record.observation.playback.description="secret codec description";
    record.stop_reason=mu::TxStopReason::operator_cancel;
    const auto path=scratch.directory/"preflight";
    const auto status=mu::save_transmit_recording(record,path);
    require(status.find("saved")!=std::string::npos,"A preflight cancellation did not save its evidence");
    const auto tx=read(path/"tx.tsv"),meters=read(path/"meters.tsv");
    require(tx.find("\t-\t-\t-\t-\t-\t-\t-\t-\t")!=std::string::npos&&
        tx.find("\toperator_cancel\t0\t0\t-\t-\t-")!=std::string::npos,
        "Missing preflight/keyed fields were not distinguished from numeric zero");
    require(meters.find("rows=0 dropped=0 complete=0")!=std::string::npos&&
        meters.find("utc_s\tfrom_opening_s\ttx_dial_hz")!=std::string::npos,
        "An empty preflight meter journal was incorrectly called complete");
    record.stop_reason=mu::TxStopReason::launch_expired;
    record.waiting_at_stop=mu::TxWait::split_drive;
    const auto expiry=scratch.directory/"expired";
    require(mu::save_transmit_recording(record,expiry).find("saved")!=std::string::npos&&
        read(expiry/"tx.tsv").find("launch_expired")!=std::string::npos&&
        read(expiry/"tx.tsv").ends_with("\tIC-7100 split, RF power and USB MOD\n"),
        "An expired launch lost its last observed readiness stage");
    record.stop_reason=mu::TxStopReason::operator_cancel;
    record.waiting_at_stop=mu::TxWait::none;
    record.prepared_utc=1'699'999'999.;
    record.authorized_utc=1'700'000'000.;
    const auto manual=scratch.directory/"manual";
    require(mu::save_transmit_recording(record,manual).find("saved")!=std::string::npos&&
        read(manual/"tx.tsv").find("\toperator_cancel\t0\t0\t-\t-\t-")!=std::string::npos,
        "Audio authorization invented a zero-watt IC-7100 observation");
    for(const auto* secret:{"secret station label","secret reference detail","secret meter text","secret codec description"})
        require(tx.find(secret)==std::string::npos&&meters.find(secret)==std::string::npos,
            "TX recording leaked snapshot display strings");
}

void dropped_meter_contract() {
    Scratch scratch;
    mu::TransmitRecording record;
    for(std::size_t i=0;i<datapump::satellite::TransmitMeterLog::capacity+3;++i)
        record.meters->append({.utc=double(i),.tx_dial_hz=435'000'000.});
    const auto path=scratch.directory/"overflow";
    const auto status=mu::save_transmit_recording(record,path);
    require(status.find("saved")!=std::string::npos,"A bounded meter log with drops did not save");
    const auto tx=read(path/"tx.tsv"),meters=read(path/"meters.tsv");
    require(tx.find("\t1024\t3\t0")!=std::string::npos&&
        meters.find("rows=1024 dropped=3 complete=0")!=std::string::npos,
        "Meter-log truncation was not disclosed as incomplete evidence");
}

void failed_write_contract() {
    Scratch scratch;
    const auto blocker=scratch.directory/"file";
    {std::ofstream out(blocker);out<<"block";}
    const auto attempted=blocker/"recording";
    const auto status=mu::save_transmit_recording(mu::TransmitRecording{},attempted);
    require(status.find("TX recording failed")!=std::string::npos&&
        status.find("directory unavailable")!=std::string::npos&&status.find(attempted.string())!=std::string::npos,
        "A failed directory/write reservation did not return an actionable bounded status");
}
}

int main()try {
    positive_contract();missing_and_preflight_contract();dropped_meter_contract();failed_write_contract();
    std::cout<<"Matrix numeric TX recording checks passed\n";
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
