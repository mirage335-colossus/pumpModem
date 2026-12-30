#include "virtual_recording.hpp"
#include "datapump/audio.hpp"
#include "datapump/satellite/uplink.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "datapump/virtual_radio/flac.hpp"
#include "recovery/plan.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <ranges>
#include <stdexcept>

namespace datapump::gui {
using namespace std::chrono;
using namespace satellite;
namespace {
using F=ui::Field;
constexpr std::size_t row_samples=30u*48000u;
constexpr std::size_t max_csv_bytes=8192;
constexpr std::size_t max_rows=32;
auto recording_rows(std::string_view csv) {
    auto entries=virtual_radio::parse_csv(csv);
    if(entries.empty()||entries.size()>max_rows)throw std::runtime_error("CSV needs 1–32 recording rows");
    for(const auto& row:entries)if(!civ_dial_hz(row.frequency_hz))
        throw std::runtime_error("Recording frequency is outside the IC-7100 dial format.");
    return entries;
}
constexpr std::string_view default_csv=
    "frequency_hz,low_hz,high_hz\n"
    "14074000,14074000,14074000\n"
    "14200000,14000000,14350000\n";
}

VirtualRecording::VirtualRecording(matrix_ui::SatelliteHardware hardware,Hooks hooks):
    hardware_(std::move(hardware)),hooks_(std::move(hooks)),csv_(default_csv) {
    hardware_.use_local_defaults();
    if(!hardware_.monitor)hardware_.monitor=std::make_shared<Monitor>();
    f(F::virtual_recording_csv).text=csv_;
    f(F::virtual_recording_consent).checked=false;
    f(F::virtual_recording_consent).enabled=false;
    f(F::virtual_recording_status).text="Select a physical IC-7100 and this page before recording.";
    f(F::virtual_recording_stop).enabled=false;
}
VirtualRecording::~VirtualRecording(){stop();}
ui::FieldState& VirtualRecording::f(F id) {
    const auto n=static_cast<std::size_t>(id);
    if(n<first||n>=first+fields_.size())throw std::out_of_range("virtual recording field");
    return fields_[n-first];
}
const ui::FieldState& VirtualRecording::f(F id) const {
    const auto n=static_cast<std::size_t>(id);
    if(n<first||n>=first+fields_.size())throw std::out_of_range("virtual recording field");
    return fields_[n-first];
}
const ui::FieldState& VirtualRecording::state(F field) const {return f(field);}
void VirtualRecording::publish(std::string value,ui::TextTone tone) {
    std::lock_guard lock(mutex_);status_=std::move(value);status_tone_=tone;
}
void VirtualRecording::view(bool selected,bool physical) {
    selected_=selected;physical_=physical;
    if(!selected||!physical) {
        consent_=false;
        f(F::virtual_recording_consent).checked=false;
        stop();
        publish(selected?(virtual_radio::active()?"Recording is unavailable during virtual radio operation.":
                          "Recording requires an explicitly selected physical IC-7100 USB radio."):
                        "Recording is stopped when this page is left.",selected?ui::TextTone::alert:ui::TextTone::normal);
    }
    f(F::virtual_recording_consent).enabled=selected&&physical&&!virtual_radio::active()&&!running();
    f(F::virtual_recording_stop).enabled=running();
}
void VirtualRecording::select(F field,std::string value) {
    if(field==F::virtual_recording_csv) {
        if(running())stop();
        if(value.size()>max_csv_bytes) {
            csv_.clear();
            f(field).text.clear();
            f(field).text_tone=ui::TextTone::alert;
            publish("CSV exceeds the 8 KiB input limit.",ui::TextTone::alert);
            return;
        }
        csv_=std::move(value);f(field).text=csv_;f(field).text_tone=ui::TextTone::normal;
        try {
            const auto entries=recording_rows(csv_);
            publish(std::to_string(entries.size())+" rows validated. Each selected row records up to 30 seconds.");
        } catch(const std::exception& error) {publish(error.what(),ui::TextTone::alert);}
    } else if(field==F::virtual_recording_consent) {
        const bool consent=value=="on"||value=="true"||value=="1";
        f(field).checked=consent;
        if(!consent){consent_=false;stop();publish("Recording stopped.");return;}
        if(!selected_||!physical_||virtual_radio::active()) {
            f(field).checked=false;
            publish("Select this page and a physical IC-7100 before consenting.",ui::TextTone::alert);
            return;
        }
        consent_=true;
        start();
    } else if(field==F::virtual_recording_stop) {
        f(field).checked=false;
        consent_=false;f(F::virtual_recording_consent).checked=false;stop();publish("Recording stopped.");
    }
    f(F::virtual_recording_consent).enabled=selected_&&physical_&&!virtual_radio::active()&&!running();
    f(F::virtual_recording_stop).enabled=running();
}
void VirtualRecording::start() {
    if(running())return;
    if(worker_.joinable())worker_.join();
    try {
        if(virtual_radio::active())throw std::runtime_error("Recording is unavailable during virtual radio operation.");
        (void)recording_rows(csv_);
        if(!hooks_.append&&!virtual_radio::flac_available())
            throw std::runtime_error("Recording requires the lossless FLAC library.");
    } catch(const std::exception& error) {
        consent_=false;f(F::virtual_recording_consent).checked=false;
        publish(error.what(),ui::TextTone::alert);return;
    }
    publish("Opening the selected IC-7100 receive path…");
    active_.store(true);
    try {worker_=std::jthread([this](std::stop_token stop){capture(stop);active_.store(false);});}
    catch(const std::exception& error) {
        active_=false;
        stop();
        publish(error.what(),ui::TextTone::alert);
    }
}
void VirtualRecording::stop() noexcept {
    consent_=false;
    if(worker_.joinable()) {
        worker_.request_stop();
        worker_.join();
        active_.store(false);
    }
    f(F::virtual_recording_consent).checked=false;
    f(F::virtual_recording_consent).enabled=selected_&&physical_&&!virtual_radio::active();
    f(F::virtual_recording_stop).enabled=false;
}
bool VirtualRecording::running() const noexcept {return active_.load();}
void VirtualRecording::tick() {
    {
        std::lock_guard lock(mutex_);
        if(!status_.empty()) {
            f(F::virtual_recording_status).text=status_;
            f(F::virtual_recording_status).text_tone=status_tone_;
            status_.clear();
        }
    }
    if(worker_.joinable()&&!active_.load()) {
        worker_.join();
        consent_=false;
        f(F::virtual_recording_consent).checked=false;
    }
    f(F::virtual_recording_consent).enabled=selected_&&physical_&&!virtual_radio::active()&&!running();
    f(F::virtual_recording_stop).enabled=running();
}

void VirtualRecording::capture(std::stop_token stop) {
    try {
        if(virtual_radio::active())throw std::runtime_error("Recording is unavailable during virtual radio operation.");
        const auto rows=recording_rows(csv_);
        std::unique_ptr<virtual_radio::Archive> archive;
        if(!hooks_.append)archive=std::make_unique<virtual_radio::Archive>();
        auto save=[&](const virtual_radio::Entry& entry,std::vector<std::int16_t>& samples,double utc,
                      std::size_t index,std::size_t total) {
            if(samples.size()!=row_samples)throw std::runtime_error("Incomplete 30-second clip. Nothing was appended.");
            std::vector<float> window_rms;
            constexpr std::size_t window_samples=12000;
            for(std::size_t begin=0;begin<samples.size();begin+=window_samples) {
                const auto end=std::min(samples.size(),begin+window_samples);
                double power=0;
                for(auto i=begin;i<end;++i) {
                    const auto sample=static_cast<double>(samples[i])/32768.;
                    power+=sample*sample;
                }
                window_rms.push_back(static_cast<float>(std::sqrt(power/static_cast<double>(end-begin))));
            }
            std::ranges::sort(window_rms);
            const auto rms=window_rms[(window_rms.size()-1)/10];
            const virtual_radio::Clip clip{entry,utc,12000,-10000,10000,rms,samples.size()};
            if(stop.stop_requested())return false;
            if(hooks_.append)hooks_.append(clip,samples);
            else archive->append(clip,samples,stop);
            publish("Saved row "+std::to_string(index+1)+" of "+std::to_string(total)+
                    " · 30 seconds · exact s16 FLAC level 3.");
            return true;
        };
        if(hooks_.capture_samples) {
            for(std::size_t index=0;index<rows.size()&&!stop.stop_requested();++index) {
                auto samples=hooks_.capture_samples(rows[index],stop);
                if(stop.stop_requested())break;
                const auto utc=duration<double>(system_clock::now().time_since_epoch()).count();
                if(!save(rows[index],samples,utc,index,rows.size()))break;
            }
            publish(stop.stop_requested()?"Recording stopped. Completed clips remain in the library.":
                    "Recording complete. Completed clips appended to datapump.dpvtr.");
            return;
        }
        auto usb=hardware_.discover({},{});
        if(!usb||usb.serial.empty()||usb.pcm.empty())throw std::runtime_error(
            usb.error.empty()?"Paired IC-7100 USB audio unavailable":usb.error);
        auto& radio=*hardware_.monitor;
        if(radio.physical_ptt())throw std::runtime_error("IC-7100 is transmitting. Recording requires receive mode.");
        for(std::size_t index=0;index<rows.size()&&!stop.stop_requested();++index) {
            const auto& entry=rows[index];
            if(hardware_.discover(usb.port,usb.serial)!=usb)throw std::runtime_error("IC-7100 USB identity changed.");
            RigPlan plan;plan.rx_dial_hz=static_cast<double>(entry.frequency_hz);
            plan.receive_only=true;plan.profile=RigProfile::tunnel_if;
            radio.tune(recovery_ui::discovery_target,plan,0,true,0,usb.port);
            const auto deadline=steady_clock::now()+seconds(7);
            while(!radio.tuned_exactly(recovery_ui::discovery_target,plan)) {
                if(stop.stop_requested())break;
                if(steady_clock::now()>=deadline)throw std::runtime_error("IC-7100 did not acknowledge receive tuning: "+radio.status());
                std::this_thread::sleep_for(milliseconds(10));
            }
            if(stop.stop_requested())break;
            if(radio.physical_ptt())throw std::runtime_error("IC-7100 PTT became active; recording stopped.");
            const auto epoch=radio.connection_epoch();
            const auto stable=[&] {
                return radio.tuned_exactly(recovery_ui::discovery_target,plan)&&
                    radio.connection_epoch()==epoch&&!virtual_radio::active();
            };
            std::vector<std::int16_t> captured;
            captured.reserve(row_samples);
            audio::Options options;options.exclusive=true;
            options.capture_rate_mode=audio::CaptureRateMode::native;
            options.minimum_hardware_rate=48000;options.maximum_hardware_rate=48000;
            options.capture_channels=audio::ChannelMode::left_mono;
            options.request_capture_timing=true;
            std::optional<double> first_sample_utc;
            options.capture_timing=[&](const audio::TimePrediction& prediction) {
                if(!first_sample_utc&&prediction.quality!=audio::TimingQuality::unavailable)
                    first_sample_utc=static_cast<double>(prediction.utc_seconds);
            };
            options.capture_discontinuity=[&]{throw std::runtime_error("Audio capture gap. The partial clip was discarded.");};
            options.capture_monitor_s16=[&](std::span<const std::int16_t> samples,std::uint32_t rate) {
                if(rate!=48000)throw std::runtime_error("Recording requires native 48 kHz USB audio.");
                const auto available=row_samples-captured.size();
                const auto n=std::min(available,samples.size());
                captured.insert(captured.end(),samples.begin(),samples.begin()+static_cast<std::ptrdiff_t>(n));
            };
            const auto capture_started_utc=duration<double>(system_clock::now().time_since_epoch()).count();
            unsigned identity_poll=0;
            audio::capture(48000,usb.pcm,[&](std::span<const float>) {
                const bool identity_ok=(++identity_poll%20)!=0||hardware_.discover(usb.port,usb.serial)==usb;
                return captured.size()<row_samples&&!stop.stop_requested()&&identity_ok&&stable();
            },stop,[&](const audio::StreamFormat& format) {
                if(format.logical_rate!=48000||format.hardware_rate!=48000||format.capture_callback_may_block)
                    throw std::runtime_error("Recording requires direct, native 48 kHz IC-7100 PCM.");
            },std::move(options));
            if(stop.stop_requested())break;
            if(hardware_.discover(usb.port,usb.serial)!=usb||!stable())
                throw std::runtime_error("Radio identity or receive state changed. Clip discarded.");
            if(!save(entry,captured,first_sample_utc.value_or(capture_started_utc),index,rows.size()))break;
        }
        if(hardware_.monitor)hardware_.monitor->stop(true);
        publish(stop.stop_requested()?"Recording stopped. Completed clips remain in the library.":
                "Recording complete. Completed clips appended to datapump.dpvtr.");
    } catch(const std::exception& error) {
        try {if(hardware_.monitor)hardware_.monitor->stop(true);} catch(...) {}
        publish(std::string("Recording stopped · ")+error.what(),ui::TextTone::alert);
    } catch(...) {
        try {if(hardware_.monitor)hardware_.monitor->stop(true);} catch(...) {}
        publish("Recording stopped after an unknown error.",ui::TextTone::alert);
    }
}

}
