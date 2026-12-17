#include "../frequency_parse.hpp"
#include "fhss_profile.hpp"
#include "datapump/attachment.hpp"
#include "datapump/execution.hpp"
#include "datapump/compression.hpp"
#include "controller.hpp"
#include "audio_controls.hpp"
#include "datapump/received_text.hpp"
#include "record_presentations.hpp"
#include "transmit_scope.hpp"
#include "text_policy.hpp"
#include "binary_editor.hpp"
#include "datapump/audio_entropy.hpp"
#include "datapump/runtime.hpp"
#include "datapump/robust_profile.hpp"
#include "datapump/tuning.hpp"
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <map>
#include <mutex>
#include <random>
#include <sstream>
#include <utility>
namespace datapump::gui {
namespace {
using UiField=ui::Field; using ui::Command;
using Clock=std::chrono::steady_clock;
// These roots are deliberately public and provide no confidentiality. They
// enter the same key derivation and modem paths as file-backed keys.
KeyEntry amateur_key() {
    return {"WARNING-Amateur",Crypto::amateur()};
}
constexpr const char* planner_unavailable="Robust Link Planner estimate is unavailable for these settings.";
std::string bit_text(std::span<const std::uint8_t> bits) {
    std::string result;result.reserve(bits.size());
    for(const auto bit:bits)result+=bit?'1':'0';
    return result;
}
std::string modeled_duration(double seconds) {
    double unit_seconds=1;
    const char* unit="s";
    if(seconds>=86400) {unit_seconds=86400;unit="d";}
    else if(seconds>=3600) {unit_seconds=3600;unit="h";}
    else if(seconds>=60) {unit_seconds=60;unit="min";}
    std::ostringstream out;
    out<<std::setprecision(3)<<seconds/unit_seconds<<' '<<unit;
    return out.str();
}
std::string modeled_duration_range(double first,double last) {
    auto lower=modeled_duration(first);
    const auto upper=modeled_duration(last);
    if(lower!=upper)lower+="–"+upper;
    return lower;
}
std::string compression_reference() {
    std::string result="Fixed dictionary (up to "+std::to_string(transfer::short_message_bytes)+" source bytes)\n";
    for(const auto group:{" etao","in","shrd","luc","mfwy","pbg"}) {
        const auto first=static_cast<std::uint8_t>(group[0]);
        result+=std::to_string(compression::encode_short_bits(Bytes{first}).size())+" bits:  ";
        for(const char* byte=group;*byte;++byte) {
            if(byte!=group)result+="   ";
            result+=*byte==' '?"space":std::string(1,*byte);
            result+=' ';result+=bit_text(compression::encode_short_bits(Bytes{static_cast<std::uint8_t>(*byte)}));
        }
        result+='\n';
    }
    result+="Other bytes: 11111 followed by 8 literal bits (13 total).\n"
        "Raw bits add no markers, padding, checksum or FEC.\n"
        "Reception completes only after two fully scored quiet public slots.";
    return result;
}

std::string path_text(const std::filesystem::path& path) { const auto s=path.u8string(); return {s.begin(),s.end()}; }
std::filesystem::path path_from_text(std::string_view s) { return std::filesystem::path(std::u8string(s.begin(),s.end())); }
double number(const std::string& text,const char* name) {
    std::size_t used=0; double value;
    try { value=std::stod(text,&used); } catch (...) { throw Error(std::string(name)+" must be a number"); }
    if(used!=text.size() || !std::isfinite(value)) throw Error(std::string(name)+" must be a finite number");
    return value;
}
std::uint64_t integer(const std::string& text,const char* name) {
    std::uint64_t value=0;
    const auto parsed=std::from_chars(text.data(),text.data()+text.size(),value);
    if(text.empty()||parsed.ec!=std::errc{}||parsed.ptr!=text.data()+text.size())
        throw Error(std::string(name)+" must be an unsigned integer");
    return value;
}

double frequency(std::string value,const char* name) {
    const auto parsed=frequency_input::parse(value);
    if(!parsed)throw Error(std::string(name)+" must be a finite frequency in Hz, kHz, MHz, GHz or THz");
    return *parsed;
}
std::string compact_units(std::string value) {
    std::erase_if(value,[](unsigned char c){return std::isspace(c)!=0;});
    return value;
}
double power_dbm(std::string value) {
    value=compact_units(std::move(value));
    if(value.ends_with("dBm")) {value.resize(value.size()-3);return number(value,"Transmit power");}
    double milliwatts=0;
    if(value.ends_with("µW") || value.ends_with("μW")) {value.resize(value.size()-3);milliwatts=.001;}
    else if(value.ends_with("uW")) {value.resize(value.size()-2);milliwatts=.001;}
    else if(value.ends_with("mW")) {value.resize(value.size()-2);milliwatts=1;}
    else if(value.ends_with("kW")) {value.resize(value.size()-2);milliwatts=1000000;}
    else if(value.ends_with("W")) {value.pop_back();milliwatts=1000;}
    if(!milliwatts)return number(value,"Transmit power (dBm)");
    const auto amount=number(value,"Transmit power");
    if(amount<=0)throw Error("Transmit power must be positive in watts");
    return 10*(std::log10(amount)+std::log10(milliwatts));
}
double helper_power_w(std::string value) {
    value=compact_units(std::move(value));
    if(value=="0"||value=="0W")return 0;
    if(!value.ends_with("W")&&!value.ends_with("dBm"))value+="W";
    const auto watts=std::pow(10.,(power_dbm(value)-30)/10);
    if(!std::isfinite(watts)||watts<=0)throw Error("Helper power must be finite nonnegative watts");
    return watts;
}
void validate_helper_callsign(std::string_view value) {
    if(value.size()>16||std::any_of(value.begin(),value.end(),[](unsigned char ch){return ch<32||ch>126;}))
        throw Error("Helper carrier callsign must contain at most 16 printable ASCII characters");
}
double level(std::string value,std::string_view suffix,const char* name) {
    value=compact_units(std::move(value));
    if(value.ends_with(suffix))value.resize(value.size()-suffix.size());
    return number(value,name);
}
std::string power_text(double dbm) {
    const auto milliwatts=std::pow(10.,dbm/10);
    const auto scale=milliwatts>=1000000?1000000.:milliwatts>=1000?1000.:milliwatts>=1?1.:.001;
    std::ostringstream text;text<<std::setprecision(3)<<milliwatts/scale;
    return text.str()+(scale==1000000?" kW":scale==1000?" W":scale==1?" mW":" µW");
}
std::string frequency_text(double hz) {
    const double scale=hz>=1e12?1e12:hz>=1e9?1e9:hz>=1e6?1e6:hz>=1e3?1e3:1;
    std::ostringstream text;text<<std::setprecision(12)<<hz/scale;
    return text.str()+(scale==1e12?" THz":scale==1e9?" GHz":scale==1e6?" MHz":scale==1e3?" kHz":" Hz");
}
std::string exact_frequency_text(double hz) {
    auto text=frequency_text(hz);
    if(frequency(text,"Frequency")==hz)return text;
    const double scale=hz>=1e12?1e12:hz>=1e9?1e9:hz>=1e6?1e6:hz>=1e3?1e3:1;
    const auto unit=scale==1e12?" THz":scale==1e9?" GHz":scale==1e6?" MHz":scale==1e3?" kHz":" Hz";
    std::ostringstream exact;exact<<std::setprecision(std::numeric_limits<double>::max_digits10)<<hz/scale<<unit;
    text=exact.str();
    if(frequency(text,"Frequency")==hz)return text;
    exact.str({});exact.clear();exact<<std::setprecision(std::numeric_limits<double>::max_digits10)<<hz<<" Hz";
    return exact.str();
}

// Dated/resampled audio can report this flat fraction even when logical and
// hardware rates match. An actual endpoint's narrower band is checked on open.
constexpr double nominal_converter_flat_fraction = .42;

bool carrier_fits(const live::detail::CarrierBand& band, double baseband_hz,
                  std::optional<double> audio_upper_limit = std::nullopt) {
    try {
        band.validate(baseband_hz, audio_upper_limit);
        return true;
    } catch (const Error&) {
        return false;
    }
}

struct CarrierRecommendations {
    std::vector<double> frequencies;
    std::optional<double> preferred;
};

CarrierRecommendations carrier_recommendations(const live::detail::CarrierBand& band,
                                                double rate_hz, double shift_hz,
                                                std::optional<double> audio_upper_limit = std::nullopt) {
    CarrierRecommendations result;
    const double floor_hz = band.helper_enabled ? 1400 : 375;
    const auto representable = [shift_hz](double hz) { return shift_hz + hz > shift_hz; };
    const auto recommended = [&](double hz) {
        return representable(hz) && carrier_fits(band, hz, audio_upper_limit) && band.data_passband(hz).lower_hz >= floor_hz;
    };
    const auto append = [&](double hz) {
        if (std::find(result.frequencies.begin(), result.frequencies.end(), hz) == result.frequencies.end())
            result.frequencies.push_back(hz);
    };
    const auto half_rate = rate_hz / 2;
    if (representable(half_rate) && carrier_fits(band, half_rate, audio_upper_limit)) append(half_rate);
    if (recommended(1725)) {
        result.preferred = 1725;
    } else if (band.helper_enabled && recommended(1775)) {
        result.preferred = 1775;
    } else {
        const auto minimum = std::max(1725., band.minimum_carrier_hz(floor_hz));
        // Start one grid point at or below the bound and check the actual edge
        // so a rounding error on an exact multiple of 5 cannot skip it. The
        // upper band can exclude 1775 while leaving a lower point usable.
        const auto upper = audio_upper_limit.value_or(band.sample_rate / 2.);
        for (double hz = 5 * std::floor(minimum / 5); hz < upper; hz += 5) {
            if (band.data_passband(hz).upper_hz > upper) break;
            if (recommended(hz)) {
                result.preferred = hz;
                break;
            }
        }
    }
    if (result.preferred) append(*result.preferred);
    if (band.helper_enabled)
        for (const double hz : {1525., 1575., 1775.})
            if (recommended(hz)) append(hz);
    if (!result.preferred && !result.frequencies.empty()) result.preferred = result.frequencies.front();
    return result;
}

std::uint32_t automatic_audio_rate(live::Settings preview, double doppler_ratio, double shift_hz,
                                   std::optional<double> baseband_hz, bool require_carrier) {
    constexpr std::array<std::uint32_t,10> rates{6000,8000,12000,16000,24000,32000,48000,64000,96000,192000};
    // Use the planner's conservative Helper phase for both Simulation and
    // live. The choice depends on shared geometry and survives mode changes.
    preview.simulation=true;
    std::optional<std::uint32_t> fallback;
    for (const auto rate : rates) {
        preview.transfer.modem.sample_rate=rate;
        const auto upper=nominal_converter_flat_fraction*rate;
        if (require_carrier && baseband_hz && *baseband_hz>=upper) continue;
        try {
            const auto band=live::detail::plan_carrier_band(preview,doppler_ratio);
            if (baseband_hz && shift_hz+*baseband_hz>shift_hz && carrier_fits(band,*baseband_hz,upper))
                return rate;
            if (!require_carrier && !fallback && carrier_recommendations(band,preview.transfer.modem.bandwidth_hz,shift_hz,upper).preferred) {
                if (!baseband_hz) return rate;
                fallback=rate;
            }
        } catch (const triad::v3::InsufficientSampleRate&) {
            continue;
        }
    }
    if (fallback) return *fallback;
    throw Error("Auto audio sample rate cannot fit this Robust waveform. Check Rate, Carrier, Shift and Helper, or choose a compatible explicit sample rate.");
}

}
std::string gpu_search_diagnostics(const live::Snapshot& snapshot) {
    const bool cuda = snapshot.gpu_backend.starts_with("cuda:");
    std::string text;
    if (cuda) {
        if (snapshot.gpu_score_rows)
            text = "GPU search · " + std::to_string(snapshot.gpu_score_rows) + " rows";
        else text = "GPU ready";
        if (snapshot.gpu_statistics_blocks)
            text += " · GPU fine statistics " + std::to_string(snapshot.gpu_statistics_blocks);
        if (snapshot.gpu_cuda_fp16_calls)
            text += " · FP16 matrix " + std::to_string(snapshot.gpu_cuda_fp16_calls) + " calls";
        if (snapshot.gpu_cuda_int8_calls)
            text += " · INT8 matrix " + std::to_string(snapshot.gpu_cuda_int8_calls) + " calls";
        if (snapshot.gpu_cuda_nvfp4_fine_modes)
            text += " · NVFP4 fine projection " + std::to_string(snapshot.gpu_cuda_nvfp4_fine_modes) + " modes";
        if (snapshot.gpu_cuda_cufft_fine_modes)
            text += " · cuFFT fine projection " + std::to_string(snapshot.gpu_cuda_cufft_fine_modes) + " modes";
        if (snapshot.gpu_cuda_half_fft_score_rows)
            text += " · FP16 FFT " + std::to_string(snapshot.gpu_cuda_half_fft_score_rows) + " score rows";
        if (!snapshot.gpu_cuda_half_fft_fallback_summary.empty())
            text += " · FP16 FFT skipped " + snapshot.gpu_cuda_half_fft_fallback_summary;
        if (snapshot.gpu_cuda_native_fine_sessions) {
            text += " · native fine fallback " + std::to_string(snapshot.gpu_cuda_native_fine_sessions) + " sessions";
            if (!snapshot.gpu_cuda_native_fine_fallback_reason.empty())
                text += " (" + snapshot.gpu_cuda_native_fine_fallback_reason + ")";
        }
    } else {
        if (snapshot.gpu_opencl_nvfp4_fine_modes) {
            if (snapshot.gpu_score_rows)
                text = "Vulkan GPU search · " + std::to_string(snapshot.gpu_score_rows) + " rows · ";
            text += "OpenCL NVFP4 fine projection " + std::to_string(snapshot.gpu_opencl_nvfp4_fine_modes) + " modes";
        } else {
            text = snapshot.gpu_score_rows
                ? "Vulkan GPU search + CPU tracking · " + std::to_string(snapshot.gpu_score_rows) + " rows"
                : "Vulkan ready · CPU tracking";
        }
        if (snapshot.gpu_fp32_score_rows)
            text += " · FP32 " + std::to_string(snapshot.gpu_fp32_score_rows) + " rows";
        if (snapshot.gpu_fp16_storage_score_rows)
            text += " · FP16 storage " + std::to_string(snapshot.gpu_fp16_storage_score_rows) + " rows";
        if (snapshot.gpu_packed_fp16_score_rows)
            text += " · packed FP16 " + std::to_string(snapshot.gpu_packed_fp16_score_rows) + " rows";
        if (snapshot.gpu_vulkan_timed_submissions) {
            std::ostringstream elapsed;
            const auto seconds = snapshot.gpu_vulkan_device_command_seconds;
            elapsed << std::fixed;
            if (seconds < .001) elapsed << std::setprecision(1) << seconds * 1e6 << " µs";
            else if (seconds < 1.) elapsed << std::setprecision(1) << seconds * 1e3 << " ms";
            else elapsed << std::setprecision(3) << seconds << " s";
            text += " · GPU commands " + elapsed.str() + " across " +
                std::to_string(snapshot.gpu_vulkan_timed_submissions) + " submissions";
        }
        if (snapshot.gpu_native_coarse_precision_sessions)
            text += " · native FP64 tight-clock search selected";
        if (snapshot.gpu_host_scored_rows)
            text += " · native precision scoring " + std::to_string(snapshot.gpu_host_scored_rows) + " rows";
        if (snapshot.gpu_vulkan_shared_workspace_limit_bytes) {
            constexpr std::size_t mib = 1024U * 1024U;
            const auto mibs = [=](std::size_t bytes) { return bytes / mib + (bytes % mib != 0); };
            text += " · Vulkan workspace leases " + std::to_string(mibs(snapshot.gpu_vulkan_leased_bytes)) + "/" +
                std::to_string(mibs(snapshot.gpu_vulkan_shared_workspace_limit_bytes)) + " MiB";
            text += " (peak " + std::to_string(mibs(snapshot.gpu_vulkan_peak_leased_bytes)) +
                ", owner " + std::to_string(mibs(snapshot.gpu_vulkan_peak_owner_lease_bytes)) +
                ", waiting " + std::to_string(snapshot.gpu_vulkan_waiting_sessions) + ")";
        }
        if (snapshot.gpu_native_coarse_workspace_sessions)
            text += " · native coarse workspace fallback " +
                std::to_string(snapshot.gpu_native_coarse_workspace_sessions) +
                " (native-vulkan-workspace)";
    }
    if(snapshot.gpu_native_coarse_lag_sessions) text += " · native lag search selected";
    if(!snapshot.gpu_selection_reason.empty()) text += " · " + snapshot.gpu_selection_reason;
    return text + " · " + snapshot.gpu_device;
}

struct Controller::Impl {
    Options options;
    std::array<ui::FieldState,static_cast<std::size_t>(UiField::count)> fields;
    live::Session session;
    live::Settings settings;
    live::Snapshot snapshot;
    std::optional<bool> gpu_preference;
    Inbox inbox;
    Signals signals;
    std::size_t hidden_signals=0,hidden_files=0;
    std::size_t signal_page=0,file_page=0,visible_signals=0,visible_files=0;
    bool signals_follow_tail=true,files_follow_tail=true;
    std::string admission_filter_status;
    PlotUpdate plot_update;
    bool started=false,session_started=false,active_requested=false,closing=false;
    bool preparing=false,key_loading=false,key_failed=false,file_loading=false;
    std::vector<audio::Device> audio_devices;
    bool need_devices=true,settings_valid=true;
    bool attachment_image=false;
    bool shellcode_mode=false,composer_received=false,previous_received=false;
    BinaryEditor composer;
    std::optional<BinaryEditor> previous_message;
    std::string seeded_message,repeatable_prefix,previous_repeatable_prefix,last_repeatable_prefix;
    bool pending_repeatable_removal=false;
    std::mt19937_64 repeatable_random{static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::system_clock::now().time_since_epoch()).count())};
    static constexpr std::string_view repeatable_alphabet="bcdfghjklmnpqrstvwxzBCDFGHJKLMNPQRSTVWXZ0123456789";
    static constexpr std::size_t repeatable_prefix_size=20;
    static constexpr std::size_t repeatable_limit=256;
    std::size_t pattern_first=0,page_size=16;
    unsigned dsp_workspace_percent=0;
    double zoom=1;
    bool planner_target_valid=true;
    std::string draft_error,tuning_explanation,estimate_error,ordinary_airtime,settings_error;
    std::vector<KeyEntry> keys;
    enum class KeyOrigin { none, amateur, file };
    KeyOrigin key_origin=KeyOrigin::none;
    std::string key_error;
    std::uint64_t matrix_key_revision=0;
    std::shared_ptr<const Bytes> attachment;
    std::filesystem::path attachment_path,key_path;
    std::optional<std::string> attached_message_draft;
    std::optional<std::filesystem::path> pending_key,pending_file;
    std::optional<launch_command::Patch> pending_key_settings;
    bool pending_key_simulation_off=true;
    std::vector<std::string> pending_names;
    std::uint64_t pending_key_completion=0;
    std::optional<transfer::Estimate> estimate;
    std::shared_ptr<const Inspection> inspection;
    planner::Inputs planner_inputs;
    std::array<bool,3> invalid_link_inputs{};
    mutable std::shared_ptr<const planner::Model> planner_model;
    bool planner_details=false,planner_draft=false;
    struct PlannerResult {
        std::uint64_t request_id=0;
        bool sample=false;
        std::optional<planner::SampleResult> sample_result;
        double sample_geometry_bit_seconds=0;
        planner::Model model;
    };
    struct CachedPlannerSample {
        double geometry_bit_seconds=0;
        unsigned workers=0;
        std::string backend_id;
        std::optional<std::array<std::uint8_t,16>> gpu_device_uuid;
        std::optional<std::size_t> explicit_memory_limit;
        planner::SampleResult result;
    };
    std::vector<CachedPlannerSample> planner_samples;
    execution::Task planner_worker;
    execution::Mutex planner_mutex;
    std::optional<PlannerResult> planner_result;
    struct PlannerSampleUpdate {
        std::uint64_t request_id;
        planner::SampleProgress progress;
        Clock::time_point observed_at;
    };
    std::optional<PlannerSampleUpdate> planner_sample_progress;
    Clock::time_point next_planner_sample_update{};
    std::optional<std::pair<std::uint64_t,planner::Inputs>> pending_planner;
    struct PendingPlannerSample {
        std::uint64_t request_id;
        planner::Model model;
    };
    std::optional<PendingPlannerSample> pending_planner_sample;
    std::uint64_t planner_request_id=0;
    bool planner_requested=false,planner_fit_requested=false,planner_attempted=false,planner_sampling=false,planner_sample_active=false;
    bool planner_sample_requested=false,planner_target_edited=false;
    std::string generated_launch_command;
    std::uint64_t revision=0,service_id=0,attachment_revision=0;
    Clock::time_point notice_until{};
    enum class PrepKind { keys,file,devices };
    PrepKind active_kind=PrepKind::devices;
    struct Prepared {
        PrepKind kind=PrepKind::devices;
        std::uint64_t revision=0;
        bool cancelled=false;
        std::uint64_t completion_id=0;
        std::vector<KeyEntry> keys;
        std::optional<launch_command::Patch> key_settings;
        bool key_simulation_off=true;
        std::vector<std::string> names;
        std::vector<audio::Device> devices;
        std::shared_ptr<const Bytes> file;
        std::filesystem::path path;
        bool image=false,generate=false,created=false;
        std::string error, key_warning;
    };
    std::string key_warning;
    execution::Task worker;
    execution::Mutex mutex;
    std::optional<Prepared> prepared,prepared_preview;
    std::optional<std::string> key_progress;
    enum class Purpose { open_key,generate_names,generate_path,attach,save,clipboard,folder,
        planner_target,planner_power,planner_loss,planner_noise };
    struct Pending { Purpose purpose; std::shared_ptr<const Bytes> bytes; std::vector<std::string> names; std::uint64_t attachment_revision=0; };
    std::map<std::uint64_t,Pending> pending_services;
    std::vector<ui::ServiceRequest> services;
    std::vector<ui::ServiceCompletion> service_completions;

    ui::FieldState& f(UiField id) { return fields.at(static_cast<std::size_t>(id)); }
    const ui::FieldState& f(UiField id) const { return fields.at(static_cast<std::size_t>(id)); }
    explicit Impl(Options value):options(value),session(value.require_gpu ?
        live::Session::GpuPolicy::explicit_selection : live::Session::GpuPolicy::interactive) {
        f(UiField::transmit_scope).records=transmit_scope_records({});
        f(UiField::transmit_scope_caption).text=transmit_scope_caption({});
        f(UiField::transmit_scope_format).options={{"none","None"},{"hex-auto-hide","Hex, auto-hide"},{"hex","Hex"},{"bits","Bits"}};
        f(UiField::transmit_scope_format).selected="hex-auto-hide";
        f(UiField::device).text="default"; f(UiField::device).options={{"default","default"}};
        f(UiField::volume).options=audio_controls::volume_options();
        f(UiField::volume).selected="100";
        f(UiField::mono).checked=true;
        f(UiField::mono).options={{"left","Left mono"},{"right","Right mono"},{"stereo","Stereo"}};
        f(UiField::mono).selected="left";
        f(UiField::bandwidth).text="10 Hz";
        for(const auto* s:{"0.001 Hz","0.01 Hz","0.1 Hz","1 Hz","3.6 Hz","10 Hz","36 Hz","100 Hz","360 Hz","1.2 kHz","2.4 kHz","3.6 kHz","12 kHz","18 kHz","24 kHz","1 MHz","30 MHz"}) f(UiField::bandwidth).options.push_back({s,s});
        f(UiField::audio_sample_rate).text="auto";
        f(UiField::audio_sample_rate).options={{"auto","Auto"}};
        for(const auto* rate:{"6 kHz","8 kHz","12 kHz","24 kHz","48 kHz"})
            f(UiField::audio_sample_rate).options.push_back({rate,rate});
        f(UiField::doppler).text="0.000000c";
        f(UiField::snr).text="32"; f(UiField::planner_target).text="32";
        for(const auto id:{UiField::snr,UiField::planner_target})
            for(const auto* s:{"140","120","100","80","60","55","40","32","20","6","-6","-10","-16","-20","-23","-26","-30","-60"}) f(id).options.push_back({s,s});
        f(UiField::simulation).options={{"no","No"},{"yes","Yes"}};
        f(UiField::simulation).selected=options.simulation||options.smoke||options.simulation_only?"yes":"no";
        // The sampled native smoke retains its established strong test link.
        // Ordinary planning and simulation start from the shared 120 dB loss.
        if(options.smoke)planner_inputs.path_loss_db=60;
        for(const auto* value:{"100 W","4 W","1 W","100 mW","2 mW","1 mW","30 µW","1 µW"})
            f(UiField::link_power).options.push_back({value,value});
        for(const auto* value:{"6 dB","60 dB","90 dB","120 dB","150 dB","170 dB","180 dB","200 dB","220 dB","250 dB","270 dB"})
            f(UiField::link_loss).options.push_back({value,value});
        for(const auto* value:{"-174 dBm/Hz","-170 dBm/Hz","-164 dBm/Hz","-150 dBm/Hz","-130 dBm/Hz"})
            f(UiField::link_noise).options.push_back({value,value});
        sync_link_fields();
        f(UiField::helper_power).options={{"0","0 (disabled)"}};
        for(const auto* value:{"15 kW","10 kW","1.5 kW","100 W","40 W","4 W","1 W","100 mW","2 mW","1 mW","30 µW","1 µW"})
            f(UiField::helper_power).options.push_back({value,value});
        f(UiField::helper_power).selected=f(UiField::helper_power).text="0";
        for(const auto* value:{"10","20","40","60","80","90"})
            f(UiField::helper_ratio_limit).options.push_back({value,std::string(value)+" dB"});
        f(UiField::helper_ratio_limit).selected="90";
        for(const auto field:{UiField::clock_accuracy,UiField::clock_region,UiField::clock_offset,UiField::audio_error}) {
            f(field).text="Default";f(field).options={{"Default","Default"}};
        }
        for(const auto* value:{"0.1ms","1ms","10ms"})f(UiField::clock_accuracy).options.push_back({value,value});
        for(const auto* value:{"1ms","10ms","20ms","75ms","150ms","400ms"})f(UiField::clock_region).options.push_back({value,value});
        for(const auto* value:{"0ms","1ms","2ms","3ms","4ms","5ms","2564ms"})f(UiField::clock_offset).options.push_back({value,value});
        for(const auto* value:{"0ms","1ms","3ms","10ms","20ms","30ms","50ms","70ms","100ms","200ms","500ms"})
            f(UiField::audio_error).options.push_back({value,value});
        f(UiField::dsss_factor).options={{"10","10x"},{"100","100x"},{"1000","1000x"}};
        f(UiField::dsss_factor).selected="10";
        f(UiField::minimum_carrier_spacing).options={{"0","0 Hz"},{"3.5","3.5 Hz"},
            {"6.25","6.25 Hz"},{"18.75","18.75 Hz"},{"31.25","31.25 Hz"},{"62.5","62.50 Hz"},
            {"125","125 Hz"},{"265","265 Hz"}};
        f(UiField::minimum_carrier_spacing).selected="31.25";
        f(UiField::dsss_version).options={{"off","Off"},{"interleave","Interleave"}};
        f(UiField::dsss_version).selected="interleave";
        f(UiField::search_arithmetic).options={{"default","Default (fastest)"},
            {"fp32-min","FP32 minimum"},{"fp64-force","FP64 force"}};
        f(UiField::search_arithmetic).selected="default";
        for(const auto policy:triad::v3::wrong_key_admission_policies)
            f(UiField::wrong_key_admission).options.push_back({triad::v3::wrong_key_admission_name(policy),admission_filter_label(policy)});
        f(UiField::wrong_key_admission).selected="current";
        f(UiField::receiver_strategy).options={{"auto","Automatic"},{"existing","Existing only"},
            {"complex","Complex only"},{"amplitude","Amplitude only"}};
        f(UiField::receiver_strategy).selected="auto";
        f(UiField::receiver_cpu_budget).text="0.6";
        for(const auto* value:{"0.25","0.4","0.6","0.8","1","2"})
            f(UiField::receiver_cpu_budget).options.push_back({value,std::string(value)+" s / 1 s"});
        f(UiField::fhss).options={{"off","Off"},{"fake-fcc","Fake: FCC"},{"fake-eu","Fake: EU"}};
        f(UiField::fhss).selected="off";
        f(UiField::symbol_burst).options={{"off","Off"},{"1","1 symbol"},{"2","2 symbols"},
            {"3","3 symbols"},{"5","5 symbols"},{"10","10 symbols"}};
        f(UiField::symbol_burst).selected="off";
        f(UiField::symbol_burst_random).options={{"0","0"},{"1","1"},{"2","2"},{"3","3"}};
        f(UiField::symbol_burst_random).selected="0";
        f(UiField::data_cadence).options={{"scheduled","Scheduled"},{"scheduled-fill","Scheduled + gap fill"},
            {"scheduled-bridge","Scheduled + short transitions"},
            {"continuous","Continuous DATA"}};
        f(UiField::data_cadence).selected="scheduled-bridge";
        f(UiField::rf_oscillator).options.push_back({"baseband-clock","Baseband clock"});
        for(const auto& preset:tuning::oscillator_presets()) {
            if(preset.baseband_supported)f(UiField::simulation_oscillator).options.push_back({std::string(preset.id),std::string(preset.name)});
            f(UiField::rf_oscillator).options.push_back({std::string(preset.id),std::string(preset.name)});
        }
        f(UiField::simulation_oscillator).selected="crystal";
        f(UiField::rf_oscillator).selected="crystal";
        for(const auto& preset:tuning::spread_presets())
            f(UiField::spread_preset).options.push_back({std::string(preset.id),std::string(preset.name)});
        f(UiField::spread_preset).selected="none";
        f(UiField::selective_perturbation).options.push_back({"off","Off"});
        for(const auto* kind:{"slow","fast","each"}) for(const auto depth:{1,5,10,25,65}) {
            const std::string name=kind;
            const auto label=(name=="slow"?"Slow":name=="fast"?"Fast":"Each")+std::string(" — ")+std::to_string(depth)+"%";
            f(UiField::selective_perturbation).options.push_back({name+"-"+std::to_string(depth),label});
        }
        f(UiField::selective_perturbation).selected="off";
        for(const auto* value:{"0.000000c","100 knots","-100 knots","100 mph","-100 mph","100 kph","-100 kph"})
            f(UiField::doppler).options.push_back({value,value});
        f(UiField::rf_shift).text="0 Hz";
        for(const auto hz:{0.,1000000.,3500000.,7000000.,10000000.,14000000.,30000000.})
            f(UiField::rf_shift).options.push_back({frequency_text(hz),frequency_text(hz)});
        f(UiField::search_margin).text="3x";
        f(UiField::search_margin).options={{"1x","1x"},{"2x","2x"},{"3x","3x"}};
        // Retain this field ID only for old API consumers. The visible Shift
        // oscillator choice now determines whether the clocks are shared.
        f(UiField::oscillator_reference).selected="independent";
        f(UiField::oscillator_reference).visible=false;
        f(UiField::oscillator_reference).enabled=false;
        // A launch with an explicit file starts empty until that file is
        // validated; it must never temporarily receive with the public key.
        if(options.launch_settings)launch_command::validate_key_selection(*options.launch_settings);
        if(!options.launch_settings||!options.launch_settings->keyfile) {
            keys.push_back(amateur_key());key_origin=KeyOrigin::amateur;
            key_fields("key:"+keys.front().name);
        } else key_fields({});
        f(UiField::qr_brightness).options={{"normal","Normal"},{"dim","Dim"},{"dark","Dark"},{"off","Off"}}; f(UiField::qr_brightness).selected="dark";
        f(UiField::send_key).options={{"enter","on Enter"},{"ctrl-enter","on Ctrl+Enter"}}; f(UiField::send_key).selected="enter";
        f(UiField::fec).options={{"off","Off"},{"rs20","Reed-Solomon 20%"},{"rs60","Reed-Solomon 60%"}}; f(UiField::fec).selected="off";
        f(UiField::dsp_workspace).options={{"auto","Automatic headroom"},{"ram-25","25% available RAM"},{"ram-50","50% available RAM"},{"ram-75","75% available RAM"}};
        f(UiField::dsp_workspace).selected="auto";
        f(UiField::calendar_epoch).text=options.finite_duplex?"none":"auto";
        f(UiField::calendar_epoch).options=options.finite_duplex?
            std::vector<ui::Option>{{"none","Unconfigured"}}:std::vector<ui::Option>{{"auto","Auto"}};
        f(UiField::calendar_ordinal).text="0";
        f(UiField::live_noise_dbfs_hz).text=options.finite_duplex?"unspecified":"auto";
        f(UiField::live_noise_dbfs_hz).options={{"auto","Auto (measure at startup)"},{"unspecified","Unspecified"}};
        f(UiField::message_label).text="Message"; f(UiField::binary_label).text="Binary / first 16 bytes";
        if(options.launch_settings)gpu_preference=options.launch_settings->gpu;
        f(UiField::compression_codes).text=compression_reference();
        f(UiField::mode).text=keys.empty()?"Robust waiting for a key":"Starting continuous reception";
        if(options.launch_settings&&(options.launch_settings->keyfile||options.launch_settings->keyset||options.launch_settings->fhss_list_file)) {
            configure();apply_launch(*options.launch_settings,false);
        } else configure(false,options.launch_settings?&*options.launch_settings:nullptr,false);
        dirty(); controls();
        need_devices=!options.smoke;
    }
    ~Impl() {
        worker.request_stop();planner_worker.request_stop();session.stop();
        if(worker.joinable())worker.join();
        if(planner_worker.joinable())planner_worker.join();
    }
    bool key_ready() const {return settings.transfer.key.has_value()&&!key_loading&&!key_failed;}
    void start_or_resume_session() {
        if(!started||!settings.transfer.key||planner_sample_active)return;
        const bool active=active_requested&&key_ready();
        if(!session_started) {
            session.start(settings,active);
            session_started=true;
            accept_snapshot(session.snapshot());
        } else if(active) session.resume_capture();
    }
    const KeyEntry* selected_key() const {
        for(const auto& key:keys) if("key:"+key.name==f(UiField::key).selected) return &key;
        return nullptr;
    }
    std::string key_path_text() const {
        if(key_origin==KeyOrigin::amateur)return "WARNING - Amateur (public)";
        return key_path.empty()?"No key loaded":path_text(key_path.filename());
    }
    void key_fields(std::string selected) {
        auto& state=f(UiField::key);state.options.clear();
        std::vector<std::string> names;for(const auto& key:keys)names.push_back(key.name);
        const auto labels=key_choice_labels(names);
        for(std::size_t i=0;i<keys.size();++i)
            state.options.push_back({"key:"+keys[i].name,key_origin==KeyOrigin::amateur?keys[i].name:labels[i]});
        state.selected=std::move(selected);
        f(UiField::key_path).text=key_path_text();
        if(!key_warning.empty()) f(UiField::key_path).text="WARNING: OS-only entropy — "+f(UiField::key_path).text;
    }
    Message message() const {
        Message value;
        if(attachment) { value.data=*attachment; value.kind=attachment_image?MessageKind::screenshot:MessageKind::file; value.filename=path_text(attachment_path.filename()); }
        else value.data=composer.bytes();
        return value;
    }
    void notice(std::string text,double seconds=4) { f(UiField::status).text=std::move(text); notice_until=Clock::now()+std::chrono::milliseconds(static_cast<long long>(seconds*1000)); }
    bool empty_draft() const {return !attachment&&(composer.raw_bits()?composer.raw_bits()->empty():composer.bytes().empty());}
    void cancel_advisory() {}
    void dirty() {
        ++revision; estimate.reset(); inspection.reset(); pattern_first=0;
        refresh_airtime();
        f(UiField::inspection).text="Canonical three-carrier native receiver. Completion requires two scored quiet public slots.";
        lpi_estimate_status("Unavailable");
        f(UiField::flow_detail).text.clear();f(UiField::transmission_detail).text.clear();
        f(UiField::payload_alphabet).visible=false;f(UiField::reference_alphabet).visible=false;
    }
    void invalidate_planner() {
        planner_model.reset();
        ++planner_request_id;
        pending_planner.reset();
        pending_planner_sample.reset();
        planner_sampling=false;
        planner_attempted=false;
        if(planner_worker.joinable())planner_worker.request_stop();
    }
    static bool sample_route_known(const planner::Inputs& input) {
        return input.settings&&(!input.settings->gpu||
            (!input.backend_id.empty()&&input.gpu_device_uuid.has_value()));
    }
    void apply_cached_samples(planner::Model& model) const {
        if(!sample_route_known(model.inputs)||!model.workers)return;
        for(const auto& cached:planner_samples) {
            if(cached.workers!=model.workers||cached.backend_id!=model.inputs.backend_id||
               cached.gpu_device_uuid!=model.inputs.gpu_device_uuid||
               cached.explicit_memory_limit!=model.inputs.settings->receiver_memory_limit)continue;
            planner::add_sample(model,cached.geometry_bit_seconds,cached.result);
        }
    }
    void remember_sample(const PlannerResult& result) {
        if(!result.sample_result||!result.sample_geometry_bit_seconds||!sample_route_known(result.model.inputs))return;
        const auto& input=result.model.inputs;
        if(!result.sample_result->workers) {
            std::erase_if(planner_samples,[&](const auto& old) {
                return old.geometry_bit_seconds==result.sample_geometry_bit_seconds&&
                    old.backend_id==input.backend_id&&old.gpu_device_uuid==input.gpu_device_uuid;
            });
            return;
        }
        CachedPlannerSample cached;
        cached.geometry_bit_seconds=result.sample_geometry_bit_seconds;
        cached.workers=result.sample_result->workers;
        cached.backend_id=input.backend_id;
        cached.gpu_device_uuid=input.gpu_device_uuid;
        cached.explicit_memory_limit=input.settings->receiver_memory_limit;
        cached.result=*result.sample_result;
        const auto same=std::find_if(planner_samples.begin(),planner_samples.end(),[&](const auto& old) {
            return old.geometry_bit_seconds==cached.geometry_bit_seconds&&old.workers==cached.workers&&
                old.backend_id==cached.backend_id&&old.gpu_device_uuid==cached.gpu_device_uuid&&
                old.explicit_memory_limit==cached.explicit_memory_limit;
        });
        if(same!=planner_samples.end())planner_samples.erase(same);
        planner_samples.push_back(std::move(cached));
        if(planner_samples.size()>8)planner_samples.erase(planner_samples.begin());
    }
    bool supported_draft() const {
        return !attachment&&!file_loading&&draft_error.empty()&&!empty_draft()&&
            (composer.raw_bits()?composer.raw_bits()->size()<=transfer::short_message_bits:
                composer.bytes().size()<=std::min(BinaryEditor::payload_limit,settings.transfer.content_limit));
    }
    void refresh_airtime() {
        const auto show_count=[this](std::size_t count,std::string_view prefix={}) {
            ordinary_airtime=std::string(prefix)+std::to_string(count)+" DATA + 2 scored quiet slots";
            if(settings_valid&&snapshot.slot_stride_range_seconds) {
                const auto [shortest,longest]=*snapshot.slot_stride_range_seconds;
                ordinary_airtime+=" (~"+modeled_duration_range((count+2)*shortest,(count+2)*longest)+" from first slot)";
            }
        };
        // The accepted TX owns this count, even if the user edits the next
        // draft. Long compression and interval encoding stay off the UI thread.
        if(snapshot.transmitting&&snapshot.transmit_trace.active) {
            if(snapshot.transmit_trace.total_wire_bits)show_count(snapshot.transmit_trace.total_wire_bits,"TX: ");
            else ordinary_airtime="TX preparation · exact length pending";
            return;
        }
        if(attachment) {ordinary_airtime="Robust supports text or exact bits; attachments are unavailable.";return;}
        if(!draft_error.empty()) {ordinary_airtime=draft_error;return;}
        if(empty_draft()) {ordinary_airtime="Enter text (up to 1 MiB) or 1–208 exact bits.";return;}
        if(!supported_draft()) {ordinary_airtime="Robust text exceeds its local byte limit, or exact bits exceed 208.";return;}
        if(!composer.raw_bits()&&composer.bytes().size()>transfer::short_message_bytes) {
            const auto fec=settings.transfer.fec==FecMode::off?"Off":settings.transfer.fec==FecMode::rs20?"RS20":"RS60";
            ordinary_airtime="Long text · "+std::to_string(composer.bytes().size())+" bytes · FEC "+fec+" · length prepared on Transmit";
            return;
        }
        auto count=composer.raw_bits()?composer.raw_bits()->size():compression::encode_short_bits(composer.bytes()).size();
        if(!composer.raw_bits()&&settings.transfer.fec!=FecMode::off) {
            const auto bytes=1+(count+7)/8+4;
            const auto parity=settings.transfer.fec==FecMode::rs20?(bytes+4)/5:(3*bytes+4)/5;
            count=8*(bytes+parity);
        }
        show_count(count);
    }
    void lpi_estimate_status(const std::string& state) {
        f(UiField::lpi_estimate).text="Observer / receiver time: "+state;
        f(UiField::lpi_estimate).text_tone=state=="Calculating..."?ui::TextTone::normal:ui::TextTone::negative;
    }
    static std::size_t link_input_index(UiField field) {
        return field==UiField::link_power?0:field==UiField::link_loss?1:2;
    }
    bool link_inputs_valid() const {
        return std::none_of(invalid_link_inputs.begin(),invalid_link_inputs.end(),[](bool value){return value;});
    }
    void sync_link_fields(std::optional<UiField> editing={}) {
        if(editing!=UiField::link_power)f(UiField::link_power).text=power_text(planner_inputs.tx_dbm);
        if(editing!=UiField::link_loss)f(UiField::link_loss).text=planner_number(planner_inputs.path_loss_db)+" dB";
        if(editing!=UiField::link_noise)f(UiField::link_noise).text=planner_number(planner_inputs.noise_density_dbm_hz)+" dBm/Hz";
        for(const auto field:{UiField::link_power,UiField::link_loss,UiField::link_noise})
            if(editing!=field)invalid_link_inputs[link_input_index(field)]=false;
    }

    static void validate_link_value(UiField field,double value) {
        if(!std::isfinite(value))throw Error("Link budget values must be finite");
        if(field==UiField::link_power) {
            if(value< -200||value>100)throw Error("Transmit power must be -200 to 100 dBm");
        } else if(field==UiField::link_loss) {
            if(value<0||value>500)throw Error("Path loss must be 0 to 500 dB");
        } else {
            if(value< -250||value>0)throw Error("Noise density must be -250 to 0 dBm/Hz");
        }
    }
    void set_link_budget(UiField field,double value,std::optional<UiField> editing={}) {
        if(snapshot.transmitting)throw Error("Wait until transmission finishes to change the link budget");
        validate_link_value(field,value);
        if(field==UiField::link_power)planner_inputs.tx_dbm=value;
        else if(field==UiField::link_loss)planner_inputs.path_loss_db=value;
        else planner_inputs.noise_density_dbm_hz=value;
        invalid_link_inputs[link_input_index(field)]=false;
        sync_link_fields(editing);configure();
    }
    void edit_link_budget(UiField field,const std::string& text,bool editing=false) {
        if(editing)f(field).text=text;
        double value;
        try {
            value=field==UiField::link_power?power_dbm(text):
                field==UiField::link_loss?level(text,"dB","Path loss"):level(text,"dBm/Hz","Noise density");
            validate_link_value(field,value);
        } catch(const Error&) {
            // Native text callbacks run after each keystroke. Empty/sign/unit
            // prefixes keep their edit buffer and the last accepted budget.
            // Explicit dialogs still report invalid completed input.
            if(editing) {
                invalid_link_inputs[link_input_index(field)]=true;
                invalidate_planner();
                return;
            }
            throw;
        }
        set_link_budget(field,value,editing?std::optional(field):std::nullopt);
    }
    void set_target_text(std::string text) {
        f(UiField::snr).text=text;
        f(UiField::planner_target).text=std::move(text);
    }
    std::optional<clock_sync::Policy> clock_policy() const {
        if(clock_sync::is_default(f(UiField::clock_accuracy).text))return std::nullopt;
        clock_sync::Policy result{clock_sync::duration(f(UiField::clock_accuracy).text),
            clock_sync::duration(f(UiField::clock_region).text),clock_sync::duration(f(UiField::clock_offset).text)};
        clock_sync::validate(result);return result;
    }
    void clock_fields(const std::optional<clock_sync::Policy>& policy) {
        f(UiField::clock_accuracy).text=policy?clock_sync::duration_text(policy->accuracy_seconds):"Default";
        f(UiField::clock_region).text=policy?clock_sync::duration_text(policy->region_seconds):"Default";
        f(UiField::clock_offset).text=policy?clock_sync::duration_text(policy->offset_seconds):"Default";
    }
    bool developer_mode=false;
    std::vector<double> fhss_list;
    std::string fhss_list_error;
    std::optional<double> selected_baseband_hz;

    void configure(bool edit_carrier=false,const launch_command::Patch* load=nullptr,bool simulation_off=true,
                   const std::vector<KeyEntry>* loaded_keys=nullptr,
                   const std::filesystem::path* loaded_path=nullptr,
                   KeyOrigin loaded_origin=KeyOrigin::file,bool target_only=false) {
        const auto previous_fields=fields;const auto previous_settings=settings;
        const auto previous_keys=keys;const auto previous_key_origin=key_origin;
        const auto previous_key_path=key_path;const auto previous_fhss_list=fhss_list;
        const auto previous_planner=planner_inputs;const auto previous_target_valid=planner_target_valid;
        const auto previous_workspace_percent=dsp_workspace_percent;
        const auto previous_valid=settings_valid;
        const auto previous_gpu_preference=gpu_preference;
        std::vector<ui::Option> carrier_presets;
        try {
        if(loaded_keys) {
            keys=*loaded_keys;key_origin=loaded_origin;if(loaded_path)key_path=*loaded_path;
            if(keys.empty())throw Error("The keyfile has no key entries");
            key_fields("key:"+keys.front().name);
        }
        if(load) {
            const auto text=[&](UiField id,const auto& value){if(value)f(id).text=planner_number(*value);};
            const auto choice=[&](UiField id,const auto& value){if(value)f(id).selected=*value;};
            if(load->rate_hz)f(UiField::bandwidth).text=exact_frequency_text(*load->rate_hz);
            if(load->audio_sample_rate_hz)f(UiField::audio_sample_rate).text=*load->audio_sample_rate_hz?
                exact_frequency_text(*load->audio_sample_rate_hz):"auto";
            text(UiField::carrier,load->carrier_hz);
            text(UiField::rf_shift,load->rf_shift_hz);text(UiField::search_margin,load->search_margin);
            text(UiField::receiver_cpu_budget,load->receiver_cpu_budget);
            choice(UiField::simulation_oscillator,load->oscillator);
            choice(UiField::rf_oscillator,load->rf_oscillator);choice(UiField::spread_preset,load->spread_preset);
            choice(UiField::selective_perturbation,load->selective_perturbation);
            choice(UiField::fhss,load->fhss);choice(UiField::search_arithmetic,load->search_arithmetic);
            choice(UiField::wrong_key_admission,load->wrong_key_admission);
            choice(UiField::receiver_strategy,load->receiver_strategy);
            if(load->reference) {
                if(*load->reference=="shared-radio")f(UiField::rf_oscillator).selected="baseband-clock";
                else if(f(UiField::rf_oscillator).selected=="baseband-clock")f(UiField::rf_oscillator).selected=f(UiField::simulation_oscillator).selected;
            }
            if(load->doppler)f(UiField::doppler).text=*load->doppler;
            if(load->dsss_mode)f(UiField::dsss_version).selected=*load->dsss_mode;
            if(load->dsss_factor==1)f(UiField::dsss_version).selected="off";
            else if(load->dsss_factor)f(UiField::dsss_factor).selected=std::to_string(*load->dsss_factor);
            if(load->minimum_carrier_spacing_hz) {
                const auto spacing=*load->minimum_carrier_spacing_hz;
                if(!tuning::valid_robust_minimum_carrier_spacing(spacing))
                    throw Error("Minimum carrier spacing must be 0, 3.5, 6.25, 18.75, 31.25, 62.50, 125, or 265 Hz");
                f(UiField::minimum_carrier_spacing).selected=planner_number(std::abs(spacing));
            }
            if(load->symbol_burst)f(UiField::symbol_burst).selected=*load->symbol_burst?std::to_string(*load->symbol_burst):"off";
            if(load->symbol_burst_random)f(UiField::symbol_burst_random).selected=std::to_string(*load->symbol_burst_random);
            if(load->data_cadence)
                f(UiField::data_cadence).selected=*load->data_cadence=="default"?"scheduled-bridge":*load->data_cadence;
            if(load->helper_power_w)f(UiField::helper_power).selected=f(UiField::helper_power).text=planner_number(*load->helper_power_w);
            if(load->helper_ratio_limit_db)f(UiField::helper_ratio_limit).selected=planner_number(*load->helper_ratio_limit_db);
            if(load->helper_callsign)f(UiField::helper_callsign).text=*load->helper_callsign;
            if(load->tx_dbm)planner_inputs.tx_dbm=*load->tx_dbm;
            if(load->path_loss_db)planner_inputs.path_loss_db=*load->path_loss_db;
            if(load->noise_dbm_hz)planner_inputs.noise_density_dbm_hz=*load->noise_dbm_hz;
            if(load->target_db_hz) {
                if(!std::isfinite(*load->target_db_hz)||*load->target_db_hz< -200||*load->target_db_hz>200)
                    throw Error("Target SNR must be -200 to 200 dB-Hz");
                planner_inputs.target_db_hz=*load->target_db_hz;
                set_target_text(planner_number(*load->target_db_hz));
                planner_target_valid=true;
            }
            if(load->clock_sync)clock_fields(clock_sync::parse(*load->clock_sync));
            if(load->audio_timing_default)f(UiField::audio_error).text="Default";
            else if(load->audio_timing_error_seconds)f(UiField::audio_error).text=clock_sync::duration_text(*load->audio_timing_error_seconds);
            if(load->auto_calendar||load->calendar_epoch) {
                auto& anchor=f(UiField::calendar_epoch).text;
                if(load->calendar_epoch.value_or(0))anchor=std::to_string(*load->calendar_epoch);
                else anchor=options.finite_duplex?"none":"auto";
            }
            if(load->calendar_ordinal)f(UiField::calendar_ordinal).text=std::to_string(*load->calendar_ordinal);
            if(load->clear_live_noise)f(UiField::live_noise_dbfs_hz).text="unspecified";
            if(load->live_noise_dbfs_hz)f(UiField::live_noise_dbfs_hz).text=planner_number(*load->live_noise_dbfs_hz);
            else if(load->auto_live_noise&&!load->clear_live_noise)f(UiField::live_noise_dbfs_hz).text="auto";
            if(load->fec)f(UiField::fec).selected=*load->fec;
            if(load->full_duplex)f(UiField::live_duplex).checked=*load->full_duplex;
            if(load->gpu)gpu_preference=load->gpu;
            if(load->workspace_percent) {dsp_workspace_percent=*load->workspace_percent;f(UiField::dsp_workspace).selected=*load->workspace_percent?"ram-"+std::to_string(*load->workspace_percent):"auto";}
            if(load->fhss_list){fhss_list=fhss::parse_list(*load->fhss_list);f(UiField::fhss_list).text=fhss::list_text(fhss_list,'\n');}
            if(load->key_name){const auto id="key:"+*load->key_name;if(std::none_of(keys.begin(),keys.end(),[&](const auto& k){return k.name==*load->key_name;}))throw Error("Unknown key name");f(UiField::key).selected=id;}
            if(simulation_off&&!options.simulation_only)f(UiField::simulation).selected="no";
            sync_link_fields();
        }
        if(options.simulation_only) {
            f(UiField::simulation).selected="yes";
            f(UiField::live_duplex).checked=false;
        } else if(options.finite_duplex) {
            f(UiField::simulation).selected="no";
            f(UiField::live_duplex).checked=true;
        }
        settings.device=f(UiField::device).text;settings.simulation=f(UiField::simulation).selected=="yes";
        settings.full_duplex=f(UiField::live_duplex).checked;settings.exclusive=f(UiField::exclusive).checked;
        settings.finite_duplex=options.finite_duplex;
        settings.tx_dbm=planner_inputs.tx_dbm;settings.path_loss_db=planner_inputs.path_loss_db;
        settings.noise_dbm_hz=planner_inputs.noise_density_dbm_hz;settings.target_cn0_db_hz=planner_inputs.target_db_hz;
        auto& modem=settings.transfer.modem;
        modem.bandwidth_hz=frequency(f(UiField::bandwidth).text,"Rate");
        const auto requested_sample_rate=launch_command::parse_audio_sample_rate(f(UiField::audio_sample_rate).text);
        const auto shift=frequency(f(UiField::rf_shift).text,"Shift");
        const auto doppler=tuning::parse_doppler(f(UiField::doppler).text);
        settings.spread_preset=f(UiField::spread_preset).selected;
        settings.selective_perturbation=f(UiField::selective_perturbation).selected;
        settings.added_interleave=f(UiField::dsss_version).selected=="interleave";
        settings.added_symbols=settings.added_interleave?static_cast<unsigned>(number(f(UiField::dsss_factor).selected,"Spreading")):1;
        settings.minimum_carrier_spacing_hz=number(
            f(UiField::minimum_carrier_spacing).selected,"Minimum carrier spacing");
        settings.symbol_burst_wait=modem::parse_symbol_burst_wait(f(UiField::symbol_burst).selected);
        settings.symbol_burst_random=modem::parse_symbol_burst_random(f(UiField::symbol_burst_random).selected);
        const auto& cadence=f(UiField::data_cadence).selected;
        if(cadence=="scheduled")settings.data_cadence=live::DataCadence::scheduled;
        else if(cadence=="scheduled-fill")settings.data_cadence=live::DataCadence::scheduled_fill;
        else if(cadence=="scheduled-bridge")settings.data_cadence=live::DataCadence::scheduled_bridge;
        else if(cadence=="continuous")settings.data_cadence=live::DataCadence::continuous;
        else throw Error("Select an available DATA cadence");
        settings.fhss_profile=f(UiField::fhss).selected;settings.fhss_frequencies_hz=fhss_list;
        const auto& anchor=f(UiField::calendar_epoch).text;
        settings.auto_calendar=anchor=="auto";
        const auto epoch=settings.auto_calendar?0:launch_command::parse_calendar_epoch(anchor);
        settings.calendar=epoch?std::optional<live::Calendar>{{epoch,
            integer(f(UiField::calendar_ordinal).text,"Calendar ordinal")}}:std::nullopt;
        const auto noise=f(UiField::live_noise_dbfs_hz).text;
        settings.auto_live_noise=noise=="auto";
        settings.live_noise_dbfs_hz.reset();
        if(!noise.empty()&&noise!="unspecified"&&noise!="auto") {
            const auto density=number(noise,"Live noise density");
            if(density< -250||density>0)throw Error("Live noise density must be -250 to 0 dBFS/Hz");
            settings.live_noise_dbfs_hz=density;
            settings.auto_live_noise=false;
        }
        settings.transfer.modem.oscillator_search.emplace();
        auto& oscillator=*settings.transfer.modem.oscillator_search;
        oscillator.rf_shift_hz=shift;
        oscillator.margin=level(f(UiField::search_margin).text,"x","Search margin");
        if(oscillator.margin<1)throw Error("Search margin must be at least one");
        oscillator.lf=tuning::oscillator_model(tuning::parse_oscillator_preset(f(UiField::simulation_oscillator).selected));
        const bool shared=f(UiField::rf_oscillator).selected=="baseband-clock";
        oscillator.rf=tuning::oscillator_model(tuning::parse_oscillator_preset(shared?f(UiField::simulation_oscillator).selected:f(UiField::rf_oscillator).selected));
        oscillator.reference=shared?modem::OscillatorReference::shared_radio:modem::OscillatorReference::independent_audio;
        f(UiField::oscillator_reference).selected=shared?"shared-radio":"independent";
        settings.transfer.modem.receiver_cpu_budget=number(f(UiField::receiver_cpu_budget).text,"Receiver budget");
        settings.transfer.modem.receiver_strategy=tuning::parse_receiver_strategy(f(UiField::receiver_strategy).selected);
        settings.transfer.modem.search_arithmetic=tuning::parse_search_arithmetic(f(UiField::search_arithmetic).selected);
        // A GPU-capable build can request a device, but the Session manager
        // must initialize it before the checkbox shows it as selected.
        settings.gpu=options.require_gpu||(live::gpu_receiver_available()&&snapshot.gpu_unavailable_reason.empty()&&
            gpu_preference.value_or(modem.search_arithmetic!=modem::SearchArithmetic::fp64));
        settings.wrong_key_admission=f(UiField::wrong_key_admission).selected;
        const auto* key=selected_key();
        if(!key&&(!keys.empty()||session_started))throw Error("Select a Robust Modem key");
        settings.transfer.key=key?std::optional<Crypto>(key->key):std::nullopt;
        settings.transfer.clock_sync=clock_policy();
        settings.transfer.audio_timing_error_seconds=clock_sync::is_default(f(UiField::audio_error).text)?
            clock_sync::default_audio_error_seconds:clock_sync::duration(f(UiField::audio_error).text);
        clock_sync::validate_audio_error(settings.transfer.audio_timing_error_seconds);
        const auto workspace=f(UiField::dsp_workspace).selected;
        if(workspace=="auto")dsp_workspace_percent=0;
        else if(workspace=="ram-25")dsp_workspace_percent=25;
        else if(workspace=="ram-50")dsp_workspace_percent=50;
        else if(workspace=="ram-75")dsp_workspace_percent=75;
        else throw Error("Select an available workspace setting");
        settings.receiver_memory_limit=dsp_workspace_percent?std::optional<std::size_t>{runtime::dsp_workspace_budget(dsp_workspace_percent)}:std::nullopt;
        if(settings.receiver_memory_limit)settings.transfer.dsp_workspace_bytes=*settings.receiver_memory_limit;
        settings.transfer.fec=f(UiField::fec).selected=="off"?FecMode::off:f(UiField::fec).selected=="rs20"?FecMode::rs20:FecMode::rs60;
        settings.transfer.content_limit=BinaryEditor::payload_limit;
        settings.helper.power_w=helper_power_w(f(UiField::helper_power).text);
        settings.helper.ratio_limit_db=number(f(UiField::helper_ratio_limit).selected,"Helper ratio");
        settings.helper.callsign=f(UiField::helper_callsign).text;validate_helper_callsign(settings.helper.callsign);

        auto& carrier=f(UiField::carrier);
        const bool explicit_carrier=edit_carrier||(load&&load->carrier_hz);
        const auto baseband=explicit_carrier?std::optional<double>{frequency(carrier.text,"Carrier")-shift}:
            selected_baseband_hz;
        modem.sample_rate=requested_sample_rate?requested_sample_rate:
            automatic_audio_rate(settings,doppler.frequency_ratio,shift,baseband,explicit_carrier);
        const auto converter_upper=requested_sample_rate?std::nullopt:
            std::optional<double>{nominal_converter_flat_fraction*modem.sample_rate};
        const auto band=live::detail::plan_carrier_band(settings,doppler.frequency_ratio);
        const auto recommendations=carrier_recommendations(band,modem.bandwidth_hz,shift,converter_upper);
        std::optional<double> preset_baseband;
        for (const auto baseband : recommendations.frequencies) {
            const auto absolute=exact_frequency_text(shift+baseband);
            auto label=absolute;
            if (shift>0) label+=" ("+frequency_text(baseband)+" baseband)";
            if (std::none_of(carrier_presets.begin(),carrier_presets.end(),[&](const auto& p){return p.id==absolute;}))
                carrier_presets.push_back({absolute,std::move(label)});
            if (!preset_baseband && carrier.text==absolute) preset_baseband=baseband;
        }
        if (band.helper_enabled && carrier_presets.empty())
            carrier_presets.push_back({"unavailable","No compatible Carrier preset",false});
        if (explicit_carrier) {
            modem.carrier_hz=preset_baseband.value_or(*baseband);
        } else if (selected_baseband_hz && ((requested_sample_rate && modem.sample_rate != previous_settings.transfer.modem.sample_rate) ||
                   (shift+*selected_baseband_hz>shift && carrier_fits(band,*selected_baseband_hz,converter_upper)))) {
            if(shift+*selected_baseband_hz<=shift)throw Error("Shift cannot represent the current baseband Carrier");
            modem.carrier_hz=*selected_baseband_hz;
        } else if (recommendations.preferred) {
            modem.carrier_hz=*recommendations.preferred;
        } else {
            if (band.helper_enabled)
                throw Error("No Carrier preset fits the "+frequency_text(band.sample_rate)+
                            " sampled band with these settings. Try lowering Helper Carrier Power, "
                            "the Helper Carrier Ratio Limit, Rate, or Minimum carrier spacing.");
            throw Error("No Carrier recommendation fits the current Rate, Shift, Helper and sampled band. "
                        "Adjust the settings or enter a valid custom Carrier.");
        }
        band.validate(modem.carrier_hz,converter_upper);
        const auto absolute=modem.carrier_hz+shift;
        if (!edit_carrier && !(load && load->carrier_hz) && frequency_input::parse(carrier.text)!=absolute)
            carrier.text=exact_frequency_text(absolute);
        settings.doppler_shift_hz=absolute*(doppler.frequency_ratio-1);
        const auto data_passband=band.data_passband(modem.carrier_hz);
        live::validate_settings(settings);
        if(session_started) {
            // A sampler started in Simulation can still own the receiver when Live is selected.
            if(planner_sample_active&&previous_settings.simulation&&!settings.simulation)
                (void)session.try_suspend_capture();
            session.configure(settings);
        }
        carrier.options=std::move(carrier_presets);
        f(UiField::audio_sample_rate).display_text=requested_sample_rate?std::string{}:frequency_text(modem.sample_rate);
        selected_baseband_hz=modem.carrier_hz;
        planner_inputs.data_passband=data_passband;
        planner_inputs.waveform_bandwidth_hz=band.waveform_bandwidth_hz;
        settings_valid=true;settings_error.clear();
        snapshot.bit_seconds.reset();snapshot.slot_stride_seconds.reset();
        snapshot.slot_stride_range_seconds.reset();
        planner_inputs.settings=settings;
        if(session_started)accept_snapshot(session.snapshot());
        if(!target_only) {
            planner_samples.clear();
            planner_sample_requested=false;
            planner_target_edited=false;
        }
        invalidate_planner();dirty();sync_launch_command();refresh_files();refresh_signals();
        if(loaded_keys)++matrix_key_revision;
        } catch(const std::exception& error) {
            fields=previous_fields;settings=previous_settings;keys=previous_keys;key_origin=previous_key_origin;
            key_path=previous_key_path;fhss_list=previous_fhss_list;planner_inputs=previous_planner;
            planner_target_valid=previous_target_valid;dsp_workspace_percent=previous_workspace_percent;
            gpu_preference=previous_gpu_preference;
            settings_valid=load?previous_valid:false;settings_error=error.what();
            if(!load) {
                f(UiField::carrier).options=std::move(carrier_presets);
                planner_inputs.data_passband.reset();
                planner_inputs.waveform_bandwidth_hz.reset();
                invalidate_planner();
            }
            throw;
        }
    }
    const std::shared_ptr<const planner::Model>& link_plan() const {
        if(!planner_model)planner_model=std::make_shared<const planner::Model>(planner::budget_preview(planner_inputs));
        return planner_model;
    }
    void request_link_plan() {
        if(planner_attempted)return;
        planner_attempted=true;
        auto input=planner_inputs;
        if(settings_valid) {
            input.settings=settings;
            if(input.settings->gpu&&!snapshot.gpu_unavailable_reason.empty())input.settings->gpu=false;
        }
        input.backend=session.planning_backend();
        if(input.settings&&input.settings->gpu&&!input.backend.expired()) {
            input.backend_id=snapshot.gpu_backend;
            input.gpu_device_uuid=snapshot.gpu_device_uuid;
        } else {
            input.awaiting_gpu=input.settings&&input.settings->gpu;
            if(input.awaiting_gpu)input.settings->gpu=false;
            input.backend_id="native-cpu";
            input.gpu_device_uuid.reset();
        }
        auto model=planner::budget_preview(input);
        model.calculating=settings_valid&&link_inputs_valid()&&planner_target_valid;
        if(!model.calculating&&model.error.empty())model.error=!settings_valid?settings_error:
            !link_inputs_valid()?"Check the link-budget inputs.":"Check Target SNR.";
        planner_model=std::make_shared<const planner::Model>(std::move(model));
        if(planner_model->calculating)
            pending_planner=std::pair{planner_request_id,std::move(input)};
    }
    void dispatch_planner() {
        if(planner_worker.joinable()||closing)return;
        if(pending_planner_sample) {
            auto [id,model]=std::move(*pending_planner_sample);
            pending_planner_sample.reset();
            const auto failed_model=model;
            auto backend=model.inputs.settings->gpu ? model.inputs.backend.lock() : nullptr;
            const bool pause_capture=session_started&&active_requested&&!settings.simulation;
            planner_sample_active=true;
            try {
                planner_worker=execution::Task([this,id,model=std::move(model),backend=std::move(backend),
                    pause_capture](std::stop_token stop) mutable {
                    PlannerResult result;result.request_id=id;result.sample=true;result.model=std::move(model);
                    try {
                        // A full-W sample and live capture must not own receivers at the same time.
                        bool capture_released=!pause_capture;
                        const auto release_deadline=Clock::now()+std::chrono::seconds(5);
                        execution::Mutex wait_mutex;
                        execution::StopCondition wait;
                        std::unique_lock lock(wait_mutex);
                        while(!capture_released&&!stop.stop_requested()&&Clock::now()<release_deadline) {
                            capture_released=session.try_suspend_capture();
                            if(capture_released)break;
                            wait.wait_for(lock,stop,std::chrono::milliseconds(20),[]{return false;});
                        }
                        lock.unlock();
                        if(!capture_released)result.model.sample_status="Live capture did not release its receiver for the simulation.";
                        else if(!stop.stop_requested()) {
                            auto sampled=planner::sample(result.model.inputs,stop,[this,id](const auto& progress) {
                                std::lock_guard lock(planner_mutex);
                                planner_sample_progress=PlannerSampleUpdate{id,progress,Clock::now()};
                            });
                            result.sample_result=sampled;
                            if(result.model.selected&&result.model.selected->bit_seconds)
                                result.sample_geometry_bit_seconds=*result.model.selected->bit_seconds;
                            if(!stop.stop_requested()&&result.sample_geometry_bit_seconds)
                                planner::add_sample(result.model,result.sample_geometry_bit_seconds,sampled);
                        }
                    } catch(const std::exception& error) { result.model.sample_status=error.what(); }
                    backend.reset();
                    result.model.sampling=false;
                    std::lock_guard lock(planner_mutex);
                    planner_result=std::move(result);
                });
            } catch(const std::exception& error) {
                auto failed=failed_model;failed.sampling=false;failed.sample_status=error.what();
                planner_model=std::make_shared<const planner::Model>(std::move(failed));
                planner_sampling=false;planner_sample_active=false;++revision;
            }
            return;
        }
        if(!pending_planner)return;
        auto [id,input]=std::move(*pending_planner);
        pending_planner.reset();
        const auto failed_input=input;
        try {
            planner_worker=execution::Task([this,id,input=std::move(input)](std::stop_token stop) mutable {
                PlannerResult result;result.request_id=id;
                try {result.model=planner::build(input,stop);}
                catch(const std::exception& error) {
                    result.model=planner::budget_preview(input);
                    result.model.error=error.what();
                }
                std::lock_guard lock(planner_mutex);
                planner_result=std::move(result);
            });
        } catch(const std::exception& error) {
            auto failed=planner::budget_preview(failed_input);
            failed.error=error.what();
            planner_model=std::make_shared<const planner::Model>(std::move(failed));
            ++revision;
        }
    }
    void accept_planner_result() {
        std::optional<PlannerResult> ready;
        std::optional<PlannerSampleUpdate> progress;
        const auto now=Clock::now();
        {
            std::lock_guard lock(planner_mutex);
            ready.swap(planner_result);
            if(ready)planner_sample_progress.reset();
            else if(now>=next_planner_sample_update)progress=planner_sample_progress;
        }
        if(!ready) {
            if(progress&&progress->request_id==planner_request_id&&planner_sampling&&planner_model&&!closing) {
                auto model=*planner_model;
                // The sampler can be waiting for a native slot while the GUI keeps time.
                progress->progress.elapsed_seconds+=std::chrono::duration<double>(Clock::now()-progress->observed_at).count();
                model.sample_status=planner::sample_progress_text(progress->progress);
                if(session_started&&active_requested&&!settings.simulation)
                    model.sample_status+=" · Live capture resumes when the simulation ends.";
                planner_model=std::make_shared<const planner::Model>(std::move(model));
                next_planner_sample_update=now+std::chrono::milliseconds(500);
                ++revision;
            }
            return;
        }
        if(planner_worker.joinable())planner_worker.join();
        if(ready->sample) {
            planner_sample_active=false;
            if(!closing)start_or_resume_session();
            ++revision;
        }
        if(ready->request_id!=planner_request_id||closing)return;
        planner_sampling=false;
        const auto unsampled_status=ready->sample&&!ready->sample_result?ready->model.sample_status:std::string{};
        if(ready->sample)remember_sample(*ready);
        apply_cached_samples(ready->model);
        if(!unsampled_status.empty())ready->model.sample_status=unsampled_status;
        const auto& input=ready->model.inputs;
        const bool gpu_initializing=ready->model.workers&&(input.awaiting_gpu||
            (input.settings&&input.settings->gpu&&input.backend.expired()&&!ready->sample));
        if(!ready->model.error.empty())planner_fit_requested=false;
        if(ready->model.error.empty()&&planner_fit_requested&&!gpu_initializing) {
            if(snapshot.transmitting) {
                planner_fit_requested=false;
                notice("Target fitting is unavailable while transmitting.");
            } else {
                const auto fitted=ready->model.fitted_target;
                planner_fit_requested=false;
                if(fitted&&std::abs(*fitted-planner_inputs.target_db_hz)>1e-9) {
                    const auto previous=planner_inputs.target_db_hz;
                    planner_inputs.target_db_hz=*fitted;
                    planner_model.reset();
                    set_target_text(planner_number(*fitted));
                    configure(false,nullptr,true,nullptr,nullptr,KeyOrigin::file,true);
                    sync_launch_command(true);
                    notice("Target adjusted from "+planner_number(previous)+" to "+planner_number(*fitted)+
                        " dB-Hz to fit receiver workspace.");
                    return;
                }
                if(!fitted)target_fit_unavailable(ready->model);
            }
        }
        planner_model=std::make_shared<const planner::Model>(std::move(ready->model));
        ++revision;
    }
    void planner_target(double value,bool sample_after=false) {
        if(!std::isfinite(value)||value< -200||value>200)throw Error("Planner target must be -200 to 200 dB in 1 Hz");
        if(sample_after&&value!=planner_inputs.target_db_hz)planner_sample_requested=true;
        planner_target_edited=false;
        planner_fit_requested=false;
        planner_inputs.target_db_hz=value;planner_target_valid=true;invalidate_planner();
        set_target_text(planner_number(value));configure(false,nullptr,true,nullptr,nullptr,KeyOrigin::file,true);
    }
    void target_fit_unavailable(const planner::Model& model) {
        notice(model.workers?"No checked target fits the configured receiver workspace.":
            "Target fitting is unavailable. "+model.workspace_status);
    }
    void request_target_fit() {
        planner_fit_requested=true;
        if(planner_model&&planner_model->calculating)return;
        if(planner_model&&planner_model->available) {
            if(!planner_model->workers) {
                planner_fit_requested=false;
                target_fit_unavailable(*planner_model);
                return;
            }
            if(planner_model->inputs.awaiting_gpu)return;
            planner_fit_requested=false;
            if(planner_model->fitted_target&&
               std::abs(*planner_model->fitted_target-planner_inputs.target_db_hz)>1e-9) {
                const auto requested=planner_inputs.target_db_hz;
                planner_target(*planner_model->fitted_target);
                notice("Target adjusted from "+planner_number(requested)+" to "+
                    planner_number(planner_inputs.target_db_hz)+" dB-Hz to fit receiver workspace.");
            } else if(!planner_model->fitted_target) {
                const auto& input=planner_model->inputs;
                if(input.awaiting_gpu||(input.settings&&input.settings->gpu&&input.backend.expired())) {
                    planner_fit_requested=true;
                    return;
                }
                target_fit_unavailable(*planner_model);
            }
            return;
        }
        planner_model.reset();planner_attempted=false;
        request_link_plan();
    }
    bool can_start_planner_sample(const planner::Model& model) const {
        return !settings.finite_duplex&&!planner_sampling&&!planner_sample_active&&!snapshot.transmitting&&!snapshot.simulation_replay&&
            model.available&&!model.calculating&&model.selected&&model.selected->workspace_fits&&
            model.inputs.settings&&!model.inputs.awaiting_gpu&&
            (!model.inputs.settings->gpu||!session.planning_backend().expired());
    }
    void request_planner_sample() {
        const auto current=link_plan();
        if(!can_start_planner_sample(*current))return;
        planner_sample_requested=false;
        auto sampled=*current;
        sampled.inputs.backend=session.planning_backend();
        sampled.sampling=true;
        sampled.sample_status="Measuring two one-bit trials…";
        if(snapshot.running&&!settings.simulation)
            sampled.sample_status+=" Live capture resumes when the simulation ends.";
        planner_sampling=true;
        next_planner_sample_update={};
        pending_planner_sample=PendingPlannerSample{planner_request_id,std::move(sampled)};
        planner_model=std::make_shared<const planner::Model>(pending_planner_sample->model);
        ++revision;
    }
    void cancel_planner_sample() {
        planner_sample_requested=false;
        if(!planner_sampling)return;
        const auto cancelled_id=planner_request_id++;
        pending_planner_sample.reset();
        if(planner_sample_active)planner_worker.request_stop();
        planner_sampling=false;
        auto model=*link_plan();
        model.sampling=false;
        model.sample_status="Simulation cancelled.";
        std::optional<PlannerSampleUpdate> progress;
        {
            std::lock_guard lock(planner_mutex);
            if(planner_sample_progress&&planner_sample_progress->request_id==cancelled_id)
                progress=planner_sample_progress;
        }
        if(progress) {
            progress->progress.elapsed_seconds+=std::chrono::duration<double>(Clock::now()-progress->observed_at).count();
            model.sample_status+=" "+planner::sample_progress_text(progress->progress)+".";
        }
        planner_model=std::make_shared<const planner::Model>(std::move(model));
        ++revision;
    }
    static std::string planner_number(double value) {
        std::ostringstream out;out<<std::setprecision(std::numeric_limits<double>::max_digits10)<<value;return out.str();
    }
    void sync_launch_command(bool force=false) {
        const auto* key=selected_key();
        if(!key||!settings_valid||!link_inputs_valid()||!planner_target_valid)return;
        launch_command::Patch values;
        values.helper_power_w=settings.helper.power_w;
        values.helper_ratio_limit_db=settings.helper.ratio_limit_db;
        values.helper_callsign=settings.helper.callsign;
        values.tx_dbm=planner_inputs.tx_dbm;values.path_loss_db=planner_inputs.path_loss_db;
        values.noise_dbm_hz=planner_inputs.noise_density_dbm_hz;
        values.oscillator=f(UiField::simulation_oscillator).selected;
        const auto& policy=*settings.transfer.modem.oscillator_search;
        values.rf_shift_hz=policy.rf_shift_hz;
        if(policy.rf_shift_hz>0)values.rf_oscillator=f(UiField::rf_oscillator).selected=="baseband-clock"?
            f(UiField::simulation_oscillator).selected:f(UiField::rf_oscillator).selected;
        values.search_margin=policy.margin;
        values.spread_preset=f(UiField::spread_preset).selected;
        values.selective_perturbation=f(UiField::selective_perturbation).selected;
        values.reference=policy.reference==modem::OscillatorReference::shared_radio?"shared-radio":"independent";
        values.target_db_hz=planner_inputs.target_db_hz;
        values.rate_hz=settings.transfer.modem.bandwidth_hz;
        values.audio_sample_rate_hz=f(UiField::audio_sample_rate).text=="auto"?0:settings.transfer.modem.sample_rate;
        values.carrier_hz=frequency(f(UiField::carrier).text,"Carrier");
        values.doppler=tuning::parse_doppler(f(UiField::doppler).text).canonical;
        values.workspace_percent=dsp_workspace_percent;
        values.auto_calendar=settings.auto_calendar;
        if(!values.auto_calendar)values.calendar_epoch=settings.calendar?settings.calendar->epoch:0;
        if(settings.calendar)values.calendar_ordinal=settings.calendar->initial_ordinal;
        values.live_noise_dbfs_hz=settings.live_noise_dbfs_hz;
        values.auto_live_noise=settings.auto_live_noise;
        values.clear_live_noise=!values.auto_live_noise&&!values.live_noise_dbfs_hz;
        values.fec=f(UiField::fec).selected;
        values.clock_sync=clock_sync::format(settings.transfer.clock_sync);
        values.audio_timing_default=clock_sync::is_default(f(UiField::audio_error).text);
        values.audio_timing_error_seconds=settings.transfer.audio_timing_error_seconds;
        values.dsss_factor=static_cast<unsigned>(number(f(UiField::dsss_factor).selected,"DSSS factor"));
        values.minimum_carrier_spacing_hz=settings.minimum_carrier_spacing_hz;
        if(f(UiField::dsss_version).selected!="legacy")values.dsss_mode=f(UiField::dsss_version).selected;
        values.dsss_version=f(UiField::dsss_version).selected=="legacy"?"legacy":"interleave";
        values.search_arithmetic=f(UiField::search_arithmetic).selected;
        values.wrong_key_admission=settings.wrong_key_admission;
        values.receiver_strategy=tuning::receiver_strategy_id(settings.transfer.modem.receiver_strategy);
        values.receiver_cpu_budget=settings.transfer.modem.receiver_cpu_budget;
        values.full_duplex=settings.full_duplex;
        if(options.require_gpu||gpu_preference)values.gpu=settings.gpu;
        values.fhss=f(UiField::fhss).selected;
        values.symbol_burst=modem::parse_symbol_burst_wait(f(UiField::symbol_burst).selected);
        values.symbol_burst_random=modem::parse_symbol_burst_random(f(UiField::symbol_burst_random).selected);
        values.data_cadence=f(UiField::data_cadence).selected;
        if(!fhss_list.empty())values.fhss_list=fhss::list_text(fhss_list);
        if(!key_path.empty())values.keyfile=path_text(std::filesystem::absolute(key_path).lexically_normal());
        else if(key_origin==KeyOrigin::amateur)values.keyset="amateur";
        values.tx_key="named";
        values.key_name=key->name;
        auto command=launch_command::format(values);
        // A poll, draft edit or document repaint must not erase pasted input.
        // Only a new accepted launch setting (or successful Load) replaces it.
        if(force||command!=generated_launch_command) {
            generated_launch_command=std::move(command);
            f(UiField::planner_command).text=generated_launch_command;
        }
    }
    void helper_callsign_changed(std::string text) {
        validate_helper_callsign(text);f(UiField::helper_callsign).text=text;
        settings.helper.callsign=std::move(text);if(session_started)session.set_helper_callsign(settings.helper.callsign);
        planner_samples.clear();invalidate_planner();dirty();sync_launch_command();
    }
    void message_label() {
        if(!attachment) f(UiField::message_label).text=composer.raw_bits()?
            (composer.escaped()?"Message / escaped byte view (raw bits selected)":"Message / text view (raw bits selected)"):
            composer.escaped()?"Message / escaped bytes (\\xNN)":"Message";
    }
    void binary_label() {
        f(UiField::binary_label).text=composer.raw_bits()?"Raw bits / "+std::to_string(composer.raw_bits()->size())+" bits":"Binary / first 16 bytes";
    }
    void reset_received_edit_history() {
        for(auto field:{UiField::message,UiField::binary,UiField::short_bits})++f(field).text_history_revision;
    }
    void filter_received_editor(BinaryEditor& editor) const {
        const auto bits=editor.raw_bits();
        const auto text=received_text(editor.bytes(),shellcode_mode);
        editor=BinaryEditor(Bytes(text.begin(),text.end()));
        if(bits)editor.select_raw_bits(*bits,BinaryEditor::payload_limit);
    }
    void sync_composer() {
        if(!attachment)f(UiField::message).text=composer.text();
        f(UiField::binary).text=composer.binary();
        draft_error.clear(); binary_label();
        message_label();
        sync_short_bits();
    }
    void sync_short_bits() {
        auto& text=f(UiField::short_bits).text;text.clear();
        if(composer.raw_bits()) {
            if(composer.raw_bits()->size()<=transfer::short_message_bits)text=bit_text(*composer.raw_bits());
        } else if(!composer.bytes().empty()&&composer.bytes().size()<=transfer::short_message_bytes) {
            text=bit_text(compression::encode_short_bits(composer.bytes(),transfer::short_message_bits));
        }
    }

    void short_bits_changed() {
        const auto input=f(UiField::short_bits).text;
        if(compact_units(input).empty()) {message_changed("");return;}
        try {
            const auto bits=parse_binary_bits(input);
            if(bits.size()>transfer::short_message_bits)throw Error("Enter 1-"+std::to_string(transfer::short_message_bits)+" exact bits.");
            Bytes decoded;
            try { decoded=compression::decode_short_bits(bits,transfer::short_message_bytes); }
            catch(const Error&) {} // An incomplete dictionary code remains a valid raw draft.
            if(composer_received) {
                const auto safe=received_text(decoded,shellcode_mode);
                decoded.assign(safe.begin(),safe.end());
            }
            BinaryEditor next(std::move(decoded));next.select_raw_bits(bits,transfer::short_message_bits);
            composer=std::move(next);
            repeatable_prefix.clear();pending_repeatable_removal=false;f(UiField::repeatable).checked=false;
            seeded_message.clear();sync_composer();f(UiField::short_bits).text=input;
        } catch(const std::exception& e) {
            draft_error=e.what();
        }
        dirty();
    }
    void short_bits_status() {
        auto& detail=f(UiField::short_bits_detail).text;
        if(attachment||file_loading)detail="Attachment selected. Choose Use text\nto enter a short raw pattern.";
        else if(!draft_error.empty())detail=draft_error;
        else if(!composer.raw_bits()&&composer.bytes().size()>transfer::short_message_bytes)
            detail="Long text uses periodic markers and the selected FEC.\nTransmit from Console; this short raw editor does not contain a message prefix.";
        else if(f(UiField::short_bits).text.empty())detail="Enter 1 to "+std::to_string(transfer::short_message_bits)+" exact bits, or type a short Message.\nLeading zeros and incomplete codes are preserved.";
        else {
            const auto bits=parse_binary_bits(f(UiField::short_bits).text);
            detail=std::to_string(bits.size())+" payload bits. Sent exactly as entered.\n";
            try {
                const auto decoded=compression::decode_short_bits(bits,transfer::short_message_bits/3);
                if(decoded.size()>transfer::short_message_bytes)
                    detail+="Complete codes exceed the "+std::to_string(transfer::short_message_bytes)+"-byte short-text limit; received as raw bits.";
                else detail+="Expected text: "+(decoded==Bytes{' '}?std::string("space"):"'"+(composer_received?received_row_text(decoded,shellcode_mode):BinaryEditor(decoded).text())+"'");
            } catch(const Error&) { detail+="Incomplete dictionary code; received as raw bits."; }
        }
        auto& received=f(UiField::received_raw_bits).text;
        const auto index=selected_signal();
        const auto bits=index?signals.copy_raw_bits(*index):std::nullopt;
        if(!bits)received="Select a completed pattern reception to inspect its exact payload bits.";
        else received="Received raw bits ("+std::to_string(bits->size())+"): "+bits->substr(0,64)+
            (bits->size()>64?"...\nFirst 64 shown; Copy raw bits copies all.":"");
    }
    bool has_repeatable_prefix() const {
        const auto& bytes=composer.bytes();
        return !composer.raw_bits()&&!repeatable_prefix.empty()&&bytes.size()>=repeatable_prefix.size()&&
            std::equal(repeatable_prefix.begin(),repeatable_prefix.end(),bytes.begin());
    }
    std::string new_repeatable_prefix() {
        std::uniform_int_distribution<std::size_t> pick(0,repeatable_alphabet.size()-1);
        std::string result;
        do {
            result="REPEATABLE-";
            for(unsigned i=0;i<8;++i)result+=repeatable_alphabet[pick(repeatable_random)];
            result+=' ';
        } while(result==repeatable_prefix||result==last_repeatable_prefix);
        last_repeatable_prefix=result;
        return result;
    }
    void renew_repeatable_prefix() {
        auto bytes=composer.bytes();
        if(has_repeatable_prefix())bytes.erase(bytes.begin(),bytes.begin()+static_cast<std::ptrdiff_t>(repeatable_prefix.size()));
        repeatable_prefix=new_repeatable_prefix();
        bytes.insert(bytes.begin(),repeatable_prefix.begin(),repeatable_prefix.end());
        composer=BinaryEditor(std::move(bytes));
    }
    std::string repeatable_message_edit(std::string_view text) {
        if(pending_repeatable_removal||(!f(UiField::repeatable).checked&&repeatable_prefix.empty()))return std::string(text);
        std::size_t prefix_end=0;
        // Native editors can deliver several keystrokes before the next paint,
        // still carrying an earlier generated ID. Replace that complete marker.
        // Incomplete or otherwise edited marker text is ordinary body text;
        // guessing which fragment to remove can discard a user's replacement.
        if(text.size()>=repeatable_prefix_size&&text.starts_with("REPEATABLE-")&&text[19]==' '&&
           std::all_of(text.begin()+11,text.begin()+19,[](char c){return repeatable_alphabet.find(c)!=std::string_view::npos;}))prefix_end=repeatable_prefix_size;
        if(!composer.escaped()&&repeatable_prefix_size+text.size()-prefix_end>BinaryEditor::payload_limit)
            throw Error("Message exceeds the 1 MiB byte limit");
        // Renew committed bytes too: an incomplete escaped edit retains its
        // last valid body, but still receives a new in-band identity.
        renew_repeatable_prefix();
        return repeatable_prefix+std::string(text.substr(prefix_end));
    }
    void set_repeatable(bool checked) {
        f(UiField::repeatable).checked=checked;
        if(!draft_error.empty()) {
            // Defer removal until the partial edit is committed. Moving the
            // byte prefix now would change the suffix that Binary retains.
            pending_repeatable_removal=!checked; dirty(); return;
        }
        const bool untouched=draft_error.empty()&&f(UiField::message).text==seeded_message;
        auto bytes=composer.bytes();
        if(has_repeatable_prefix())bytes.erase(bytes.begin(),bytes.begin()+static_cast<std::ptrdiff_t>(repeatable_prefix.size()));
        repeatable_prefix=checked?new_repeatable_prefix():std::string{};
        if(checked)bytes.insert(bytes.begin(),repeatable_prefix.begin(),repeatable_prefix.end());
        pending_repeatable_removal=false;
        if(bytes!=composer.bytes()) {
            composer=BinaryEditor(std::move(bytes));
            sync_composer();
            if(checked)++f(UiField::message).text_cursor_end_revision;
        }
        if(untouched)seeded_message=f(UiField::message).text;
        dirty();
    }
    void seed_composer() {
        if(composer_received)reset_received_edit_history();
        composer_received=false;
        std::string greeting;
        const auto& callsign=f(UiField::callsign).text;
        const auto& grid=f(UiField::grid).text;
        if(!callsign.empty()||!grid.empty()) {
            greeting="CQ CQ CQ";
            if(!callsign.empty())greeting+=" DE "+callsign;
            if(!grid.empty())greeting+=" GRID "+grid;
            greeting+=". Please reply. ";
        }
        auto& repeatable=f(UiField::repeatable).checked;
        if(attachment||file_loading||greeting.size()+repeatable_prefix_size>repeatable_limit)repeatable=false;
        repeatable_prefix=repeatable?new_repeatable_prefix():std::string{};
        pending_repeatable_removal=false;
        if(repeatable)greeting.insert(0,repeatable_prefix);
        composer=BinaryEditor(Bytes(greeting.begin(),greeting.end()));
        sync_composer(); ++f(UiField::message).text_cursor_end_revision;
        seeded_message=composer.text(); dirty();
    }
    void message_changed(std::string_view text) {
        if(text.empty()) {
            if(composer_received)reset_received_edit_history();
            composer_received=false;composer=BinaryEditor{};repeatable_prefix.clear();seeded_message.clear();
            pending_repeatable_removal=false;f(UiField::repeatable).checked=false;
            sync_composer();dirty();return;
        }
        const auto edited=repeatable_message_edit(composer_received?received_text(text,shellcode_mode):std::string(text));
        try { composer.edit_text(edited); }
        catch(const std::exception& e) {
            if(!composer.escaped())throw;
            // An escape is temporarily incomplete while typing or deleting.
            f(UiField::message).text=edited; f(UiField::binary).text=composer.binary(); draft_error=e.what(); dirty(); return;
        }
        if(!has_repeatable_prefix())repeatable_prefix.clear();
        sync_composer();
        if(pending_repeatable_removal)set_repeatable(false);
        else dirty();
    }
    void binary_changed() {
        try {
            composer.edit_binary(f(UiField::binary).text,composer_received?std::optional<bool>(shellcode_mode):std::nullopt);
            if(!composer.raw_bits()&&composer.bytes().empty()) { message_changed("");return; }
            if(composer.raw_bits()) {
                repeatable_prefix.clear(); pending_repeatable_removal=false; f(UiField::repeatable).checked=false;
            } else if(has_repeatable_prefix()) {
                if(!pending_repeatable_removal)renew_repeatable_prefix();
            } else if(!repeatable_prefix.empty()) {
                repeatable_prefix.clear(); f(UiField::repeatable).checked=false;
            }
            f(UiField::message).text=composer.text();
            const auto normalized=composer.binary();
            const auto compact=[](std::string_view text) {
                std::string bits; for(char c:text)if(c=='0'||c=='1')bits+=c; return bits;
            };
            // A shorter replacement can bring the retained suffix into view.
            if(compact(normalized)!=compact(f(UiField::binary).text))f(UiField::binary).text=normalized;
            draft_error.clear(); binary_label();
            message_label();sync_short_bits();
            if(pending_repeatable_removal)set_repeatable(false);
        } catch(const std::exception& e) {
            draft_error=e.what(); f(UiField::binary_label).text="Binary / incomplete or invalid";
        }
        dirty();
    }
    WrongKeyAdmission admission_policy() const {
        return triad::v3::parse_wrong_key_admission(f(UiField::wrong_key_admission).selected);
    }
    const StreamContent* selected_file() const {
        for(const auto& stream:inbox.items())
            if(id_label(stream.message)==f(UiField::files).selected&&file_visible(inbox,stream.message,admission_policy()))return &stream;
        return nullptr;
    }
    static bool external_content_allowed(const StreamContent& stream) {
        return stream.authenticated ||
            (stream.message.kind==MessageKind::text && stream.message.data.size()<=unauthenticated_export_limit);
    }
    const StreamContent* signal_content(std::size_t index) const {
        if(index>=signals.lines().size())return nullptr;
        const auto& reception_id=signals.lines()[index].reception_id;
        if(reception_id.empty())return nullptr;
        for(const auto& stream:inbox.items())
            if(id_label(stream.message)==reception_id)return &stream;
        return nullptr;
    }
    bool signal_external_content_allowed(std::size_t index) const {
        if(index<signals.lines().size()&&signals.lines()[index].helper_carrier) {
            const auto text=signals.copy_text(index,shellcode_mode);
            return text&&text->size()<=unauthenticated_export_limit;
        }
        const auto* stream=signal_content(index);
        if(stream&&stream->authenticated)return true;
        if(stream&&!external_content_allowed(*stream))return false;
        if(const auto bit_message=signals.copy_bits(index))return bit_message->size()<=unauthenticated_export_limit;
        if(const auto bytes=signals.copy_bytes(index))return bytes->size()<=unauthenticated_export_limit;
        if(stream)return true;
        const auto bits=signals.copy_raw_bits(index);
        return bits && bits->size()<=unauthenticated_export_limit;
    }
    bool raw_signal_external_content_allowed(std::size_t index) const {
        const auto bits=signals.copy_raw_bits(index);
        if(!bits)return false;
        if(const auto* stream=signal_content(index)) {
            return stream->authenticated ||
                (stream->message.kind==MessageKind::text && stream->message.data.size()<=unauthenticated_export_limit &&
                 bits->size()<=unauthenticated_export_limit);
        }
        return bits->size()<=unauthenticated_export_limit;
    }
    std::optional<std::size_t> selected_signal() const {
        for(std::size_t i=0;i<signals.lines().size();++i)
            if(std::to_string(signals.lines()[i].id)==f(UiField::signals).selected&&
               signal_visible(signals.lines()[i],admission_policy()))return i;
        return std::nullopt;
    }
    bool enabled(Command command) const {
        if(closing) return false;
        const bool busy=snapshot.transmitting;
        const bool fitting_target=planner_fit_requested;
        switch(command) {
        case Command::fhss_apply: return developer_mode&&!busy&&!key_loading&&!key_failed;
        case Command::planner_load_command: return !busy&&!key_loading&&!key_failed;
        case Command::planner_power: case Command::planner_loss: case Command::planner_noise:
        case Command::planner_power_100w: case Command::planner_power_4w: case Command::planner_power_1w:
        case Command::planner_power_100mw: case Command::planner_power_2mw: case Command::planner_power_1mw:
        case Command::planner_power_30uw: case Command::planner_power_1uw: return !busy;
        case Command::planner_fast: return false;
        case Command::planner_day: return false;
        case Command::planner_clock: return false;
        case Command::new_calendar_anchor: return !settings.simulation&&!busy;
        case Command::recalibrate_live_noise:
            return !busy&&settings_valid&&!settings.simulation&&(settings.auto_calendar||settings.calendar)&&settings.auto_live_noise;
        case Command::planner_stronger: return !busy&&link_plan()->available&&link_plan()->stronger_fit_target.has_value();
        case Command::planner_weaker: return !busy&&link_plan()->available&&link_plan()->weaker_fit_target.has_value();
        case Command::transmit_short_bits: return !attachment&&!file_loading&&draft_error.empty()&&
            !f(UiField::short_bits).text.empty()&&enabled(Command::transmit);
        case Command::transmit: return !fitting_target&&!planner_sampling&&!planner_sample_active&&session_started&&active_requested&&!busy&&key_ready()&&settings_valid&&
            link_inputs_valid()&&planner_target_valid&&!snapshot.transmit_unavailable&&supported_draft();
        case Command::force_transmit: return !fitting_target&&!planner_sampling&&!planner_sample_active&&session_started&&active_requested&&!busy&&key_ready()&&settings_valid&&
            link_inputs_valid()&&planner_target_valid&&snapshot.force_transmit_available&&supported_draft();
        case Command::transmit_noise: return !fitting_target&&!planner_sampling&&!planner_sample_active&&session_started&&active_requested&&!busy&&key_ready()&&settings_valid&&
            link_inputs_valid()&&planner_target_valid&&!snapshot.noise_transmit_unavailable;
        case Command::transmit_helper: return !fitting_target&&!planner_sampling&&!planner_sample_active&&session_started&&active_requested&&!busy&&key_ready()&&settings_valid&&
            link_inputs_valid()&&planner_target_valid&&settings.helper.power_w>0&&!snapshot.transmit_unavailable;
        case Command::planner_sample: return planner_sampling||can_start_planner_sample(*link_plan());
        case Command::cancel: return planner_sampling||busy||snapshot.simulation_replay;
        case Command::replay_simulation: return !planner_sampling&&!planner_sample_active&&snapshot.simulation_replay_available;
        case Command::open_keyfile: case Command::generate_keyfile:
        case Command::load_amateur: return !busy&&!key_loading;
        case Command::show_key_folder: return !busy&&!key_loading&&!key_path.empty();
        case Command::acknowledge_key_failure: return !busy&&!key_loading&&key_failed&&settings.transfer.key.has_value();
        case Command::attach_file: return false;
        case Command::use_text: return attachment||file_loading;
        case Command::paste_previous: return previous_message.has_value()&&!attachment&&!file_loading;
        case Command::save_file: { const auto* file=selected_file(); return file&&file->authenticated; }
        case Command::copy_signal: { const auto index=selected_signal(); return index && signal_external_content_allowed(*index) && (signals.copy_id(*index)||signals.copy_bits(*index)||signals.copy_text(*index)); }
        case Command::copy_raw_signal: { const auto index=selected_signal();return index&&raw_signal_external_content_allowed(*index); }
        case Command::resume_recovery: case Command::cancel_recovery: {
            const auto index=selected_signal();if(!index)return false;
            const auto state=signals.lines()[*index].recovery_progress.state;
            return command==Command::resume_recovery?
                state==transfer::RecoveryState::incomplete || state==transfer::RecoveryState::cancelled:
                state==transfer::RecoveryState::ready || state==transfer::RecoveryState::running;
        }
        case Command::paste_raw_signal: {
            const auto index=selected_signal();const auto bits=index?signals.copy_raw_bits(*index):std::nullopt;
            return !attachment&&!file_loading&&bits&&bits->size()<=transfer::short_message_bits&&
                index&&raw_signal_external_content_allowed(*index);
        }
        case Command::paste_signal: {
            if(closing||attachment||file_loading)return false;
            const auto index=selected_signal();
            if(!index||!signal_external_content_allowed(*index))return false;
            if(signals.copy_bytes(*index))return true;
            const auto id=signals.copy_id(*index);
            return id && std::any_of(inbox.items().begin(),inbox.items().end(),[&](const auto& stream) {
                return id_label(stream.message)==*id && stream.message.data.size()<=BinaryEditor::payload_limit;
            });
        }
        case Command::pattern_first: case Command::pattern_previous: return pattern_first>0;
        case Command::pattern_next: case Command::pattern_last: return pattern_first<last_pattern_page();
        default: return true;
        }
    }
    void controls() {
        for(auto& field:fields)field.enabled=!closing;
        const bool emitting=snapshot.transmitting&&snapshot.transmit_trace.emitting;
        const auto& scope_format=f(UiField::transmit_scope_format).selected;
        f(UiField::transmit_scope).visible=scope_format!="none"&&
            (scope_format!="hex-auto-hide"||emitting);
        f(UiField::transmit_scope_caption).visible=f(UiField::transmit_scope).visible;
        const auto budget_target=link_inputs_valid()?link_plan()->budget_target_db_hz:std::nullopt;
        f(UiField::snr).display_text=budget_target?planner_number(*budget_target):std::string{};
        f(UiField::planner_target).display_text=f(UiField::snr).display_text;
        const bool busy=snapshot.transmitting;
        for(const auto id:{UiField::device,UiField::exclusive,UiField::mono,UiField::live_duplex,
            UiField::simulation,UiField::link_power,UiField::link_loss,UiField::link_noise,
            UiField::clock_accuracy,UiField::clock_region,UiField::clock_offset,UiField::audio_error,
            UiField::calendar_epoch,UiField::calendar_ordinal,UiField::live_noise_dbfs_hz,
            UiField::minimum_carrier_spacing,UiField::data_cadence,UiField::audio_sample_rate,
            UiField::simulation_oscillator,UiField::rf_oscillator,UiField::rf_shift,UiField::carrier,
            UiField::bandwidth,UiField::doppler,UiField::spread_preset,UiField::selective_perturbation,
            UiField::search_margin,UiField::dsss_factor,UiField::dsss_version,UiField::fhss,
            UiField::symbol_burst,UiField::symbol_burst_random,UiField::helper_power,UiField::helper_ratio_limit,
            UiField::fec,UiField::dsp_workspace,UiField::snr,UiField::planner_target,
            UiField::search_arithmetic,UiField::receiver_strategy,UiField::receiver_cpu_budget})
            f(id).enabled=!closing&&!busy;
        f(UiField::calendar_ordinal).enabled=!closing&&!busy&&settings.calendar.has_value();
        f(UiField::gpu).enabled=!closing&&!busy&&!options.require_gpu&&snapshot.gpu_available;
        f(UiField::gpu).checked=settings.gpu&&(options.require_gpu||snapshot.gpu_available);
        if(options.finite_duplex||options.simulation_only) {
            f(UiField::simulation).enabled=false;
            f(UiField::live_duplex).enabled=false;
        }
        for(const auto id:{UiField::callsign,UiField::grid})f(id).enabled=!closing;
        f(UiField::oscillator_reference).visible=false;f(UiField::oscillator_reference).enabled=false;
        f(UiField::message).enabled=f(UiField::binary).enabled=f(UiField::short_bits).enabled=!attachment&&!closing;
        const auto body_size=composer.bytes().size()-(has_repeatable_prefix()?repeatable_prefix.size():0);
        const bool repeatable_available=!attachment&&!file_loading&&!composer.raw_bits()&&
            body_size<=repeatable_limit-repeatable_prefix_size;
        // A file still being loaded may fail; keep the existing draft and
        // selection until an attachment actually succeeds.
        if(!repeatable_available&&!file_loading&&f(UiField::repeatable).checked)set_repeatable(false);
        f(UiField::repeatable).enabled=!closing&&repeatable_available;
        f(UiField::key).enabled=!closing&&!key_loading&&!busy&&!keys.empty();
        f(UiField::fhss_list).enabled=developer_mode&&!closing&&!busy;
        f(UiField::helper_callsign).enabled=f(UiField::helper_ratio_limit).enabled=!closing&&!busy&&settings.helper.power_w>0;
        f(UiField::fec).display_text=composer.raw_bits()?"Off (exact raw bits)":"";
        f(UiField::force_transmit).visible=snapshot.force_transmit_available;
        f(UiField::airtime).text=ordinary_airtime;
        auto& timing=f(UiField::calendar_timing).text;
        if(settings_valid&&snapshot.bit_seconds&&snapshot.slot_stride_range_seconds) {
            const auto [shortest,longest]=*snapshot.slot_stride_range_seconds;
            timing="Modeled DATA bit "+modeled_duration(*snapshot.bit_seconds)+
                " · Slot spacing "+modeled_duration_range(shortest,longest);
        } else if(!settings.simulation&&!settings.auto_calendar&&!settings.calendar) {
            timing="Set a shared UTC anchor or use Simulation to preview slot spacing.";
        } else timing="Slot spacing is calculated from the waveform and burst waits.";
        if(settings.simulation)timing+="\nSimulation uses modeled channel noise.";
        else if(settings.auto_calendar)timing+="\nAuto uses the shared UTC calendar.";
        if(!settings.simulation&&settings.auto_live_noise) {
            if(snapshot.live_noise_baseline_dbfs_hz) {
                std::ostringstream baseline;
                baseline<<"\nMeasured idle input "<<std::fixed<<std::setprecision(1)
                        <<*snapshot.live_noise_baseline_dbfs_hz<<" dBFS/Hz.";
                timing+=baseline.str();
            } else timing+="\nAuto measures idle input and retries if needed.";
        } else if(!settings.simulation)timing+=settings.live_noise_dbfs_hz?"\nLive reception uses the entered noise density.":
            "\nChoose Auto or enter a measured noise density for live reception.";
        f(UiField::fhss_list_status).text=fhss_list_error.empty()?"Configured synthetic hopping list; physical audio/radio tuning stays fixed.":fhss_list_error;
        short_bits_status();
    }
    void refresh_files(bool locate_selection=false) {
        auto& state=f(UiField::files);
        const auto files=inbox.file_items();visible_files=0;
        std::optional<std::size_t> selected_index;
        for(const auto* item:files)if(file_visible(inbox,item->message,admission_policy())) {
            if(id_label(item->message)==state.selected)selected_index=visible_files;
            ++visible_files;
        }
        if(locate_selection) {
            files_follow_tail=!selected_index;
            if(selected_index)file_page=*selected_index/reception_page_size;
        }
        const auto last=visible_files?(visible_files-1)/reception_page_size:0;
        file_page=files_follow_tail?last:std::min(file_page,last);
        state.records=file_records(inbox,admission_policy(),file_page);
        hidden_files=files.size()-visible_files;
        if(std::none_of(state.records.begin(),state.records.end(),[&](const auto& row){return row.id==state.selected;})) {
            state.selected.clear();
            if(!locate_selection)for(auto row=state.records.rbegin();row!=state.records.rend();++row)
                if(row->id!=files_older_id&&row->id!=files_newer_id) {state.selected=row->id;break;}
        }
        refresh_admission_status();
    }
    void refresh_signals(bool locate_selection=false) {
        auto& state=f(UiField::signals);
        visible_signals=0;std::optional<std::size_t> selected_index;
        for(const auto& line:signals.lines())if(signal_visible(line,admission_policy())) {
            if(std::to_string(line.id)==state.selected)selected_index=visible_signals;
            ++visible_signals;
        }
        if(locate_selection) {
            signals_follow_tail=!selected_index;
            if(selected_index)signal_page=*selected_index/reception_page_size;
        }
        const auto last=visible_signals?(visible_signals-1)/reception_page_size:0;
        signal_page=signals_follow_tail?last:std::min(signal_page,last);
        state.records=signal_records(signals,shellcode_mode,admission_policy(),signal_page);
        hidden_signals=signals.lines().size()-visible_signals;
        if(std::none_of(state.records.begin(),state.records.end(),[&](const auto& row){return row.id==state.selected;}))state.selected.clear();
        refresh_admission_status();
    }
    void refresh_admission_status() {
        admission_filter_status=admission_policy()==WrongKeyAdmission::current?std::string{}:
            "Wrong Key Admission "+admission_filter_label(admission_policy())+": "+std::to_string(hidden_signals)+
            " signals / "+std::to_string(hidden_files)+" files hidden; Unfiltered restores retained records.";
    }
    void start_worker(std::function<void(Prepared&,std::stop_token)> work,Prepared result) {
        preparing=true;active_kind=result.kind;
        const auto kind=result.kind;
        const auto completion_id=result.completion_id;
        try { worker=execution::Task([this,work=std::move(work),result=std::move(result)](std::stop_token stop) mutable {
            try { work(result,stop); if(stop.stop_requested())throw Error("Operation cancelled"); } catch(const std::exception& e) { result.error=e.what(); }
            result.cancelled=stop.stop_requested();
            std::lock_guard lock(mutex); prepared=std::move(result);
        }); } catch(...) {
            if(completion_id)service_completions.push_back({completion_id,"Could not start file operation"});
            preparing=false;
            if(kind==PrepKind::keys) { key_loading=false; key_failed=true; }
            if(kind==PrepKind::file) file_loading=false;
            throw;
        }
    }
    void dispatch(bool keyfile_audio_idle) {
        if(preparing||closing) return;
        Prepared result;
        if(pending_key) {
            // Never run keyfile audio capture beside a modem capture, or
            // temporarily start an explicit keyfile launch with an empty key.
            if(!keyfile_audio_idle||(session_started&&!session.try_suspend_capture()))return;
            result.kind=PrepKind::keys; result.path=*pending_key; pending_key.reset(); result.names=std::move(pending_names); pending_names.clear(); result.generate=!result.names.empty();
            result.completion_id=std::exchange(pending_key_completion,0);
            result.key_settings=std::exchange(pending_key_settings,std::nullopt);
            result.key_simulation_off=pending_key_simulation_off;
            // Capture the selected physical input before entering the worker;
            // changes to later GUI settings cannot redirect this key operation.
            const auto input_device=f(UiField::device).text.empty()?std::string("default"):f(UiField::device).text;
            const bool exclusive=f(UiField::exclusive).checked;
            start_worker([this,input_device,exclusive](Prepared& value,std::stop_token stop) {
                if(stop.stop_requested()) throw Error("Operation cancelled");
                if(value.generate) {
                    KeyfileGenerationOptions generation;
                    generation.audio=audio::keyfile_audio_source(input_device,exclusive);
                    generation.stop=stop;
                    generation.allow_audio_fallback=true;
                    generation.progress=[this](std::string_view stage) {
                        std::lock_guard lock(mutex);key_progress=std::string(stage);
                    };
                    value.key_warning=create_keyring(value.path,value.names,std::nullopt,generation).warning;
                    value.created=true;
                }
                if(stop.stop_requested()) throw Error("Operation cancelled");
                value.keys=load_keyring(value.path);
            },std::move(result));
        } else if(pending_file) {
            result.kind=PrepKind::file; result.path=*pending_file; result.revision=attachment_revision; pending_file.reset();
            start_worker([](Prepared& value,std::stop_token) {
                (void)attachment::marker(path_text(value.path.filename()));
                std::ifstream input(value.path,std::ios::binary); if(!input) throw Error("Cannot read attached file"); value.file=std::make_shared<const Bytes>(read_bounded(input,default_memory_limit));
                auto extension=path_text(value.path.extension()); std::transform(extension.begin(),extension.end(),extension.begin(),[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                value.image=extension==".png"||extension==".jpg"||extension==".jpeg"||extension==".bmp"||extension==".webp"||extension==".gif";
            },std::move(result));
        } else if(need_devices) {
            need_devices=false; result.kind=PrepKind::devices; start_worker([](Prepared& value,std::stop_token) { value.devices=audio::devices(); },std::move(result));
        }
    }
    void accept(Prepared result,bool=true) {
        if(worker.joinable())worker.join();
        preparing=false;
        if(result.kind==PrepKind::keys)key_loading=pending_key.has_value();
        if(result.kind==PrepKind::file)file_loading=pending_file.has_value();
        if(result.kind==PrepKind::file&&result.revision!=attachment_revision)return;
        if(result.cancelled&&result.error.empty())result.error="Operation cancelled";
        if(!result.error.empty()) {
            if(result.kind==PrepKind::keys){key_failed=true;key_error=result.error;key_fields(f(UiField::key).selected);}
            if(result.completion_id)service_completions.push_back({result.completion_id,result.error});
            notice(result.error,10);return;
        }
        if(result.kind==PrepKind::keys&&!pending_key) {
            try {
                launch_command::Patch patch=result.key_settings.value_or(launch_command::Patch{});
                configure(false,&patch,result.key_simulation_off,&result.keys,&result.path);
                key_failed=false;key_error.clear();key_warning=std::move(result.key_warning);key_fields(f(UiField::key).selected);
                start_or_resume_session();
                if(result.completion_id)service_completions.push_back({result.completion_id,{}});
                notice(key_warning.empty()?"Keyfile loaded; one selected key is active.":"WARNING: "+key_warning,10);
            } catch(const std::exception& error) {
                key_failed=true;key_fields(f(UiField::key).selected);
                const auto failure=std::string(result.created?"Keyfile saved but not loaded: ":"Keyfile not loaded: ")+error.what();
                key_error=failure;
                if(result.completion_id)service_completions.push_back({result.completion_id,failure});
                notice(failure,10);
            }
        } else if(result.kind==PrepKind::file&&!pending_file) {
            attachment=std::move(result.file);attachment_path=result.path;attachment_image=result.image;
            set_repeatable(false);if(!attached_message_draft)attached_message_draft=f(UiField::message).text;
            f(UiField::message).text=attachment::marker(path_text(attachment_path.filename()));
            f(UiField::message_label).text="Attached: "+display_label(path_text(attachment_path.filename()));dirty();
        } else if(result.kind==PrepKind::devices) {
            audio_devices=result.devices;auto& state=f(UiField::device);state.options={{"default","default"}};
            for(const auto& device:result.devices)if(device.id!="default")state.options.push_back({device.id,device.id});
        }
    }
    void accept_snapshot(live::Snapshot value) {
        const bool planner_route_changed=value.gpu_backend!=snapshot.gpu_backend||
            value.gpu_device_uuid!=snapshot.gpu_device_uuid||
            value.gpu_unavailable_reason!=snapshot.gpu_unavailable_reason;
        const bool planner_gpu_ready=planner_model&&planner_model->inputs.awaiting_gpu&&
            !session.planning_backend().expired();
        if(settings.gpu&&(planner_route_changed||planner_gpu_ready))invalidate_planner();
        const bool spectrum_changed=value.spectrum_revision!=snapshot.spectrum_revision||
            value.spectrum_segment!=snapshot.spectrum_segment;
        const bool modeled_waterfall_changed=value.simulation_waterfall!=snapshot.simulation_waterfall;
        const bool simulation_detail_changed=value.simulation_detail!=snapshot.simulation_detail;
        const bool reception_changed=!value.signals.empty()||!value.received.empty();
        const bool pattern_changed=value.pattern_steps.size()!=snapshot.pattern_steps.size()||
            (!value.pattern_steps.empty()&&!snapshot.pattern_steps.empty()&&
                value.pattern_steps.back().index!=snapshot.pattern_steps.back().index);
        const bool progress_changed=value.simulation_progress.has_value()!=snapshot.simulation_progress.has_value()||
            (value.simulation_progress&&snapshot.simulation_progress&&
                (value.simulation_progress->input_samples!=snapshot.simulation_progress->input_samples||
                 std::round(10*value.simulation_progress->elapsed_seconds)!=
                    std::round(10*snapshot.simulation_progress->elapsed_seconds)));
        const bool state_changed=value.status!=snapshot.status||value.error!=snapshot.error||
            value.receiver_error!=snapshot.receiver_error||value.transmitting!=snapshot.transmitting||
            value.live_noise_baseline_dbfs_hz!=snapshot.live_noise_baseline_dbfs_hz||
            value.simulation_replay!=snapshot.simulation_replay||
            value.simulation_replay_available!=snapshot.simulation_replay_available||
            value.simulation_pattern_replay_steps!=snapshot.simulation_pattern_replay_steps||
            value.simulation_pattern_replay_active!=snapshot.simulation_pattern_replay_active||
            value.simulation_pattern_replay_visible_steps!=snapshot.simulation_pattern_replay_visible_steps||
            value.running!=snapshot.running||value.bit_seconds!=snapshot.bit_seconds||
            value.slot_stride_range_seconds!=snapshot.slot_stride_range_seconds||
            value.gpu_device!=snapshot.gpu_device||value.gpu_score_rows!=snapshot.gpu_score_rows||
            value.gpu_backend!=snapshot.gpu_backend||value.gpu_precision!=snapshot.gpu_precision||
            value.gpu_statistics_blocks!=snapshot.gpu_statistics_blocks||
            value.gpu_cuda_fp16_calls!=snapshot.gpu_cuda_fp16_calls||
            value.gpu_cuda_int8_calls!=snapshot.gpu_cuda_int8_calls||
            value.gpu_cuda_nvfp4_fine_modes!=snapshot.gpu_cuda_nvfp4_fine_modes||
            value.gpu_cuda_cufft_fine_modes!=snapshot.gpu_cuda_cufft_fine_modes||
            value.gpu_opencl_nvfp4_fine_modes!=snapshot.gpu_opencl_nvfp4_fine_modes||
            value.gpu_cuda_native_fine_sessions!=snapshot.gpu_cuda_native_fine_sessions||
            value.gpu_cuda_native_fine_fallback_reason!=snapshot.gpu_cuda_native_fine_fallback_reason||
            value.gpu_cuda_half_fft_score_rows!=snapshot.gpu_cuda_half_fft_score_rows||
            value.gpu_cuda_half_fft_fallback_summary!=snapshot.gpu_cuda_half_fft_fallback_summary||
            value.gpu_vulkan_shared_workspace_limit_bytes!=snapshot.gpu_vulkan_shared_workspace_limit_bytes||
            value.gpu_vulkan_leased_bytes!=snapshot.gpu_vulkan_leased_bytes||
            value.gpu_vulkan_peak_leased_bytes!=snapshot.gpu_vulkan_peak_leased_bytes||
            value.gpu_vulkan_peak_owner_lease_bytes!=snapshot.gpu_vulkan_peak_owner_lease_bytes||
            value.gpu_vulkan_waiting_sessions!=snapshot.gpu_vulkan_waiting_sessions||
            value.gpu_vulkan_timed_submissions!=snapshot.gpu_vulkan_timed_submissions||
            value.gpu_native_coarse_workspace_sessions!=snapshot.gpu_native_coarse_workspace_sessions||
            value.gpu_native_coarse_precision_sessions!=snapshot.gpu_native_coarse_precision_sessions||
            value.gpu_host_scored_rows!=snapshot.gpu_host_scored_rows||
            value.gpu_selection_reason!=snapshot.gpu_selection_reason||
            value.gpu_available!=snapshot.gpu_available||value.gpu_unavailable_reason!=snapshot.gpu_unavailable_reason||
            value.gpu_native_coarse_lag_sessions!=snapshot.gpu_native_coarse_lag_sessions||
            value.transmit_trace.revision!=snapshot.transmit_trace.revision;
        snapshot=std::move(value);
        if(settings.gpu&&!snapshot.gpu_unavailable_reason.empty()) {
            settings.gpu=false;
            sync_launch_command();
        }
        apply_receptions(inbox,signals,snapshot);
        if(reception_changed) {refresh_files();refresh_signals();}
        plot_update.append_waterfall=plot_update.append_waterfall||spectrum_changed;
        plot_update.update_plots=plot_update.update_plots||spectrum_changed||pattern_changed||state_changed;
        f(UiField::mode).text=planner_sampling?"Link Planner simulation":
            snapshot.transmitting?(snapshot.simulation?"Robust simulation":"Robust transmitting"):
            snapshot.running?"Robust receiving":"Robust idle";
        f(UiField::mode).text_tone=snapshot.receiver_error.empty()?ui::TextTone::normal:ui::TextTone::negative;
        f(UiField::diagnostics).text=snapshot.receiver_error;
        if(f(UiField::diagnostics).text.empty()) {
            const auto* calendar=settings.simulation?" · simulation calendar":
                settings.auto_calendar?" · Auto UTC calendar":" · custom UTC calendar";
            if(settings.gpu&&!snapshot.gpu_device.empty()) {
                f(UiField::diagnostics).text=gpu_search_diagnostics(snapshot);
                if(snapshot.bit_seconds)
                    f(UiField::diagnostics).text+=" · modeled DATA duration "+planner_number(*snapshot.bit_seconds)+" s"+calendar;
            } else if(snapshot.bit_seconds) {
                const auto arithmetic=settings.transfer.modem.search_arithmetic;
                const auto* policy=arithmetic==modem::SearchArithmetic::fp64?"Native FP64 force":
                    arithmetic==modem::SearchArithmetic::fp32?"Native FP32 minimum":"Native automatic precision";
                f(UiField::diagnostics).text=std::string(policy)+" · modeled DATA duration "+
                    planner_number(*snapshot.bit_seconds)+" s"+calendar;
            }
        }
        if(!snapshot.gpu_unavailable_reason.empty()) {
            auto& diagnostics=f(UiField::diagnostics).text;
            if(!diagnostics.empty())diagnostics+=" · ";
            diagnostics+="GPU control disabled · "+snapshot.gpu_unavailable_reason+" · using CPU";
        }
        const auto& trace=snapshot.transmit_trace;
        std::string active_fhss;
        if(snapshot.transmitting&&trace.emitting&&trace.fhss_available&&trace.fhss_channels&&
            trace.fhss_channel<trace.fhss_channels) {
            active_fhss="Synthetic FHSS channel "+std::to_string(trace.fhss_channel+1)+"/"+
                std::to_string(trace.fhss_channels)+" · Shift "+planner_number(trace.fhss_shift_hz)+" Hz · hardware tuning fixed";
            if(!f(UiField::diagnostics).text.empty())f(UiField::diagnostics).text+=" | ";
            f(UiField::diagnostics).text+=active_fhss;
        }
        if(snapshot.transmitting||Clock::now()>=notice_until) {
            auto& status=f(UiField::status).text;
            status=planner_sampling?"Running Link Planner simulation…":!snapshot.error.empty()?snapshot.error:
                !settings_error.empty()?settings_error:!snapshot.receiver_error.empty()?snapshot.receiver_error:
                !snapshot.transmitting&&snapshot.transmit_unavailable?*snapshot.transmit_unavailable:snapshot.status;
            if(status==snapshot.status && snapshot.simulation_progress && snapshot.simulation_progress->sample_rate) {
                const auto& progress=*snapshot.simulation_progress;
                const auto rate=static_cast<double>(progress.sample_rate);
                std::ostringstream timing;
                timing << std::fixed << std::setprecision(1) << " · " << progress.elapsed_seconds
                       << " s compute · " << progress.input_samples/rate;
                if(!progress.complete) timing << '/' << progress.total_samples/rate;
                timing << " s modeled RX";
                status+=timing.str();
            }
            if(!admission_filter_status.empty())status+=(status.empty()?"":" · ")+admission_filter_status;
        }
        f(UiField::transmit_scope).records=transmit_scope_records(snapshot.transmit_trace,
            f(UiField::transmit_scope_format).selected=="bits");
        f(UiField::transmit_scope_caption).text=transmit_scope_caption(snapshot.transmit_trace);
        if(!active_fhss.empty())f(UiField::transmit_scope_caption).text+=" | "+active_fhss;
        if(pattern_changed) {
            pattern_first=std::min(pattern_first,last_pattern_page());
            refresh_pattern_steps();
        }
        refresh_airtime();
        if(reception_changed||spectrum_changed||pattern_changed||state_changed||progress_changed||
            modeled_waterfall_changed||simulation_detail_changed)++revision;
    }
    void refresh_pattern_steps() {
        auto& records=f(UiField::profile_reference).records;records.clear();
        const auto end=std::min(snapshot.pattern_steps.size(),pattern_first+page_size);
        for(auto i=pattern_first;i<end;++i) {
            const auto& step=snapshot.pattern_steps[i];
            std::ostringstream text;
            text<<"Slot "<<step.index<<" · epoch "<<step.epoch<<" / ordinal "<<step.ordinal<<" · "
                <<(step.decision==live::PatternDecision::data?"DATA":step.decision==live::PatternDecision::quiet?"QUIET":"AMBIGUOUS");
            if(step.bit)text<<" "<<unsigned(*step.bit);
            const auto policy=admission_policy();
            text<<" · Browser filter "<<admission_filter_label(policy);
            if(step.decision==live::PatternDecision::data && policy!=WrongKeyAdmission::current) {
                const auto browser_pass=pattern_browser_pass(step,policy);
                text<<(browser_pass?(*browser_pass?" · DATA passes":" · DATA rejected"):" · DATA unrated");
            }
            text<<" / acquired "<<step.wrong_key_admission
                <<" · required log gap "<<step.wrong_key_required_log_separation;
            if(step.wrong_key_rejected)text<<" · admission withheld (evidence below selected margin)";
            if(!step.evidence_complete) {
                text<<" · incomplete evidence";
                if(!step.reason.empty())text<<" · "<<step.reason;
                records.push_back({std::to_string(step.index),{{text.str(),7,0,1900,17,10,ui::TextTone::muted,false}},true,false});
                continue;
            }
            text<<std::setprecision(4)<<" · bit evidence ["<<step.operational_bit_evidence[0]<<", "<<step.operational_bit_evidence[1]
                <<"] · evidence "<<step.operational_log_e<<" / "<<step.operational_threshold
                <<" · bit separation "<<step.operational_bit_log_separation<<" / "<<step.operational_minimum_bit_log_separation
                <<" · quiet "<<step.quiet_energy<<" / "<<step.quiet_threshold<<" ("<<step.quiet_modes<<" modes)"
                <<" · Helper"<<(step.helper_overlapped?" (within coarse)":"")<<"/coarse/fine "
                <<step.helper_seconds<<" / "<<step.coarse_seconds<<" / "<<step.fine_seconds
                <<" s · "<<step.fine_candidates<<" candidates / "<<step.workers<<" workers"
                <<" · affine diagnostic ["<<step.bit_evidence[0]<<", "<<step.bit_evidence[1]<<"]";
            if(step.coarse_frequency_points)
                text<<" · coarse grid "<<step.coarse_frequency_points<<" frequencies × "
                    <<step.coarse_arrival_points<<" arrivals × "<<step.coarse_workspaces
                    <<" workspaces at "<<step.coarse_projected_rate_hz<<" projected Hz";
            if(step.adaptive_diagnostics)
                text<<" · adaptive diagnostic ["<<step.adaptive_bit_evidence[0]<<", "<<step.adaptive_bit_evidence[1]
                    <<"] · combined diagnostic ["<<step.combined_bit_evidence[0]<<", "<<step.combined_bit_evidence[1]<<"]";
            if(!step.helper_status.empty())text<<" · "<<step.helper_status;
            if(!step.varying_status.empty())text<<" · "<<step.varying_status;
            if(!step.drift_status.empty())text<<" · "<<step.drift_status;
            if(!step.reason.empty())text<<" · "<<step.reason;
            records.push_back({std::to_string(step.index),{{text.str(),7,0,1900,17,10,
                step.decision==live::PatternDecision::data?ui::TextTone::data:ui::TextTone::normal,false}},true,false});
        }
    }
    void request(Purpose purpose,ui::ServiceKind kind,std::string title,std::string value={},std::shared_ptr<const Bytes> bytes={},std::vector<std::string> names={}) {
        const auto id=++service_id; pending_services.emplace(id,Pending{purpose,std::move(bytes),std::move(names),attachment_revision}); services.push_back({id,kind,std::move(title),std::move(value)});
    }
    void begin_key(std::filesystem::path path,std::vector<std::string> names={},std::uint64_t completion_id=0) {
        if(key_loading) throw Error("Wait for the current keyfile operation");
        if(!names.empty()&&(std::filesystem::exists(path)||std::filesystem::is_symlink(path))) throw Error("Choose a new filename; existing keyfiles are never overwritten");
        key_error.clear();
        pending_key=std::move(path); pending_names=std::move(names); key_loading=true; key_failed=false;
        ++matrix_key_revision;
        pending_key_completion=completion_id;
        dirty(); notice(pending_names.empty()?"Loading key entries...":"Collecting microphone input and generating keyfile...",10);
    }
    void apply_launch(launch_command::Patch values,bool simulation_off=true) {
        if(values.fhss_list_file) {
            const auto path=std::filesystem::u8path(*values.fhss_list_file);
            if(!std::filesystem::is_regular_file(path)||std::filesystem::file_size(path)>fhss::list_byte_limit)
                throw Error("FHSS list file must be a regular file of at most 8192 bytes");
            std::ifstream file(path,std::ios::binary);std::string contents(fhss::list_byte_limit+1,'\0');
            if(!file)throw Error("Cannot open FHSS list file");
            file.read(contents.data(),static_cast<std::streamsize>(contents.size()));
            contents.resize(static_cast<std::size_t>(file.gcount()));
            if(file.bad())throw Error("Cannot read FHSS list file");
            values.fhss_list=fhss::list_text(fhss::parse_list(contents));values.fhss_list_file.reset();
        }
        if(values.keyfile) {
            begin_key(std::filesystem::absolute(std::filesystem::u8path(*values.keyfile)).lexically_normal());
            pending_key_settings=values;pending_key_simulation_off=simulation_off;
        } else if(values.keyset) {
            const std::vector<KeyEntry> next_keys{amateur_key()};
            const std::filesystem::path empty_path;
            configure(false,&values,simulation_off,&next_keys,&empty_path,KeyOrigin::amateur);
            key_failed=false;key_error.clear();key_warning.clear();key_fields(f(UiField::key).selected);sync_launch_command(true);notice(settings.simulation?"Settings loaded · Simulation Yes":"Settings loaded · Simulation No");
        } else {
            configure(false,&values,simulation_off);
            sync_launch_command(true);notice(settings.simulation?"Settings loaded · Simulation Yes":"Settings loaded · Simulation No");
        }
        start_or_resume_session();
    }
    std::size_t last_pattern_page() const {return snapshot.pattern_steps.empty()?0:
        ((snapshot.pattern_steps.size()-1)/page_size)*page_size;}
    void action(Command command) {
        if(!enabled(command)) throw Error("This action is currently unavailable");
        switch(command) {
        case Command::recalibrate_live_noise:
            configure();
            break;
        case Command::fhss_apply: {
            try {
                auto next=fhss::parse_list(f(UiField::fhss_list).text);
                const auto canonical=fhss::list_text(next,'\n');
                fhss_list=std::move(next);f(UiField::fhss_list).text=canonical;
                configure();sync_launch_command(true);
                fhss_list_error.clear();notice("FHSS list applied");
            } catch(const std::exception& e) {fhss_list_error=e.what();throw;}
            break;
        }
        case Command::planner_load_command: {
            const auto values=launch_command::parse(f(UiField::planner_command).text);
            apply_launch(values);break;
        }
        case Command::new_calendar_anchor: {
            using namespace std::chrono;
            const auto now=floor<seconds>(system_clock::now()).time_since_epoch().count();
            const auto target=now+120;
            const auto aligned=((target+29)/30)*30;
            const auto epoch=aligned<=4294967289LL?aligned:target;
            if(epoch<6||epoch>4294967289LL)
                throw Error("Cannot choose a future shared UTC anchor within the supported calendar range.");
            launch_command::Patch anchor;
            anchor.calendar_epoch=static_cast<std::uint64_t>(epoch);
            anchor.calendar_ordinal=0;
            configure(false,&anchor,false);
            sync_launch_command(true);
            notice("Shared UTC anchor configured. Copy the Link Planner command to the other peer.");
            break;
        }
        case Command::planner_target:
            request(Purpose::planner_target,ui::ServiceKind::prompt,"Plan for signal level (dB in 1 Hz)",planner_number(planner_inputs.target_db_hz));break;
        case Command::planner_stronger: planner_target(*link_plan()->stronger_fit_target,true);request_target_fit();break;
        case Command::planner_weaker: planner_target(*link_plan()->weaker_fit_target,true);request_target_fit();break;
        case Command::planner_example_short: planner_target(-8,true);request_target_fit();break;
        case Command::planner_example_lpi: planner_target(23,true);request_target_fit();break;
        case Command::planner_fast: notice(planner_unavailable);break;
        case Command::planner_day: notice(planner_unavailable);break;
        case Command::planner_clock: notice(planner_unavailable);break;
        case Command::planner_toggle_details: planner_details=!planner_details;break;
        case Command::planner_toggle_draft: planner_draft=!planner_draft;planner_model.reset();cancel_advisory();break;
        case Command::planner_sample:
            if(planner_sampling)cancel_planner_sample();
            else request_planner_sample();
            break;
        case Command::planner_power:
            request(Purpose::planner_power,ui::ServiceKind::prompt,"Average transmit power (W, mW, µW or dBm)",planner_number(planner_inputs.tx_dbm)+" dBm");break;
        case Command::planner_loss:
            request(Purpose::planner_loss,ui::ServiceKind::prompt,"Path loss (positive dB)",planner_number(planner_inputs.path_loss_db));break;
        case Command::planner_noise:
            request(Purpose::planner_noise,ui::ServiceKind::prompt,"Receiver noise density (dBm/Hz)",planner_number(planner_inputs.noise_density_dbm_hz));break;
        case Command::planner_power_100w: set_link_budget(UiField::link_power,50);break;
        case Command::planner_power_4w: set_link_budget(UiField::link_power,10*std::log10(4000.));break;
        case Command::planner_power_1w: set_link_budget(UiField::link_power,30);break;
        case Command::planner_power_100mw: set_link_budget(UiField::link_power,20);break;
        case Command::planner_power_2mw: set_link_budget(UiField::link_power,10*std::log10(2.));break;
        case Command::planner_power_1mw: set_link_budget(UiField::link_power,0);break;
        case Command::planner_power_30uw: set_link_budget(UiField::link_power,10*std::log10(.03));break;
        case Command::planner_power_1uw: set_link_budget(UiField::link_power,-30);break;
        case Command::transmit_short_bits:case Command::force_transmit:case Command::transmit: {
            const bool force=command==Command::force_transmit;
            if(command==Command::transmit_short_bits)
                session.transmit_bits(parse_binary_bits(f(UiField::short_bits).text),force);
            else if(composer.raw_bits())session.transmit_bits(*composer.raw_bits(),force);
            else session.transmit(message(),force);
            previous_message=composer;previous_received=composer_received;previous_repeatable_prefix=repeatable_prefix;
            if(settings.simulation)notice_until={};
            accept_snapshot(session.snapshot());
            if(!settings.simulation)notice(force?"Transmission requested with the one-shot reuse override.":"Transmission requested.");
            break;
        }
        case Command::transmit_helper:
            session.transmit_helper();
            if(settings.simulation)notice_until={};
            accept_snapshot(session.snapshot());
            if(!settings.simulation)notice("Helper-only transmission requested.");
            break;
        case Command::transmit_noise:session.transmit_noise();accept_snapshot(session.snapshot());notice("Temporary-key noise transmission requested.");break;
        case Command::paste_previous:
            if(composer_received&&!previous_received)reset_received_edit_history();
            composer_received=previous_received;composer=*previous_message; repeatable_prefix=previous_repeatable_prefix; pending_repeatable_removal=false; f(UiField::repeatable).checked=false;
            seeded_message.clear(); sync_composer(); ++f(UiField::message).text_cursor_end_revision; dirty(); break;
        case Command::cancel:
            if(planner_sampling) {
                cancel_planner_sample();
                notice("Cancelling Link Planner simulation.");
                break;
            }
            if(snapshot.simulation_replay)notice("Stopping simulation replay.");
            else notice("Cancelling transmission; cancellation does not complete reception.");
            session.cancel_transmit();
            accept_snapshot(session.snapshot());
            break;
        case Command::clear_received: session.clear_received();inbox.clear();signals.clear();refresh_files();refresh_signals();notice("Received content cleared; public calendar remains unchanged.");break;
        case Command::attach_file:
            ++attachment_revision; pending_file.reset(); file_loading=false;
            request(Purpose::attach,ui::ServiceKind::open_file,"Choose an attachment"); break;
        case Command::use_text:
            ++attachment_revision; pending_file.reset(); file_loading=false;
            attachment.reset(); attachment_path.clear();
            if(attached_message_draft){f(UiField::message).text=std::move(*attached_message_draft);attached_message_draft.reset();}
            message_label();dirty();break;
        case Command::open_keyfile: request(Purpose::open_key,ui::ServiceKind::open_file,"Choose encryption keyfile"); break;
        case Command::generate_keyfile: request(Purpose::generate_names,ui::ServiceKind::prompt,"Key entry names, separated by commas","Default"); break;
        case Command::load_amateur: {
            const std::vector<KeyEntry> next_keys{amateur_key()};
            const std::filesystem::path empty_path;
            launch_command::Patch patch;
            // Validate the complete replacement before committing the bank,
            // its origin, and the corresponding live receiver settings.
            configure(false,&patch,false,&next_keys,&empty_path,KeyOrigin::amateur);
            key_failed=false;key_error.clear();key_warning.clear();key_fields(f(UiField::key).selected);
            start_or_resume_session();
            notice("WARNING: Public amateur key loaded; it provides no confidentiality.",10);break;
        }
        case Command::show_key_folder: { const auto folder=std::filesystem::absolute(key_path).parent_path(); if(!std::filesystem::is_directory(folder)) throw Error("The keyfile folder is no longer available"); request(Purpose::folder,ui::ServiceKind::open_folder,"Show keyfile folder",folder_uri(folder)); break; }
        case Command::acknowledge_key_failure: key_failed=false;key_error.clear();key_fields(f(UiField::key).selected);
            start_or_resume_session();notice("Resuming with the current key.");break;
        case Command::save_file: { const auto* file=selected_file(); if(!file||!file->authenticated)throw Error("This received file needs verified cryptographic protection before saving");request(Purpose::save,ui::ServiceKind::save_file,"Save decoded source",file->message.filename.empty()?"received.bin":received_text(file->message.filename),std::make_shared<const Bytes>(file->message.data)); break; }
        case Command::copy_signal: {
            const auto index=*selected_signal(); if(!signal_external_content_allowed(index))throw Error("This received message exceeds the unauthenticated copy limit");if(const auto raw=signals.copy_bits(index)) request(Purpose::clipboard,ui::ServiceKind::clipboard,"Copy received binary bits",*raw);
            else if(const auto text=signals.copy_text(index,shellcode_mode))request(Purpose::clipboard,ui::ServiceKind::clipboard,"Copy received text",*text);
            else if(const auto id=signals.copy_id(index)) {
                const auto found=std::find_if(inbox.items().begin(),inbox.items().end(),[&](const auto& p) { return id_label(p.message)==*id; });
                if(found==inbox.items().end()) throw Error("That received message has left the memory cache");
                const auto& bytes=found->message.data;
                if(found->message.kind!=MessageKind::text)throw Error("This message is an attachment; use Save selected");
                const auto text=received_text(bytes,shellcode_mode);
                request(Purpose::clipboard,ui::ServiceKind::clipboard,"Copy decoded text",text);
            } break;
        }
        case Command::copy_raw_signal: {
            if(!raw_signal_external_content_allowed(*selected_signal()))throw Error("This received message exceeds the unauthenticated copy limit");
            const auto bits=signals.copy_raw_bits(*selected_signal());
            request(Purpose::clipboard,ui::ServiceKind::clipboard,"Copy received raw payload bits",*bits);break;
        }
        case Command::resume_recovery:
            if(!session.resume_recovery(signals.lines()[*selected_signal()].id))throw Error("That recovery is no longer retained");
            notice("Recovery queued for another search budget.");break;
        case Command::cancel_recovery:
            session.cancel_recovery(signals.lines()[*selected_signal()].id);
            notice("Cancelling recovery; reception continues.");break;
        case Command::paste_raw_signal:
            composer_received=true;
            f(UiField::short_bits).text=*signals.copy_raw_bits(*selected_signal());short_bits_changed();
            ++f(UiField::short_bits).text_cursor_end_revision;break;
        case Command::paste_signal: {
            const auto index=*selected_signal();
            auto bytes=signals.copy_bytes(index);
            if(!bytes) {
                const auto id=signals.copy_id(index);
                const auto found=std::find_if(inbox.items().begin(),inbox.items().end(),[&](const auto& stream) {
                    return id && id_label(stream.message)==*id;
                });
                if(found==inbox.items().end())throw Error("That received message has left the memory cache");
                bytes=found->message.data;
            }
            const auto safe=received_text(*bytes,shellcode_mode);
            composer=BinaryEditor(Bytes(safe.begin(),safe.end()));composer_received=true;
            repeatable_prefix.clear();pending_repeatable_removal=false;f(UiField::repeatable).checked=false;
            seeded_message.clear();sync_composer();++f(UiField::message).text_cursor_end_revision;dirty();break;
        }
        case Command::zoom_in: zoom=std::max(1./16,zoom/2); plot_update.update_plots=true; break;
        case Command::zoom_out: zoom=std::min(256.,zoom*2); plot_update.update_plots=true; break;
        case Command::reset_zoom: zoom=1; plot_update.update_plots=true; break;
        case Command::clear_waterfall: plot_update.clear_waterfall=true; break;
        case Command::replay_simulation: session.replay_simulation();accept_snapshot(session.snapshot());break;
        case Command::pattern_first: pattern_first=0;refresh_pattern_steps();break;
        case Command::pattern_previous: pattern_first=pattern_first>page_size?pattern_first-page_size:0;refresh_pattern_steps();break;
        case Command::pattern_next: pattern_first=std::min(last_pattern_page(),pattern_first+page_size);refresh_pattern_steps();break;
        case Command::pattern_last: pattern_first=last_pattern_page();refresh_pattern_steps();break;
        default: break;
        }
    }
    void complete(ui::ServiceResult result) {
        const auto found=pending_services.find(result.id); if(found==pending_services.end()) return;
        auto pending=std::move(found->second); pending_services.erase(found);
        if(closing||result.cancelled) return;
        if(pending.purpose==Purpose::attach&&pending.attachment_revision!=attachment_revision) return;
        try {
        if(!result.error.empty()) throw Error(result.error);
        switch(pending.purpose) {
        case Purpose::planner_target: planner_target(number(result.value,"Planner target"),true);request_target_fit();break;
        case Purpose::planner_power: edit_link_budget(UiField::link_power,result.value);break;
        case Purpose::planner_loss: edit_link_budget(UiField::link_loss,result.value);break;
        case Purpose::planner_noise: edit_link_budget(UiField::link_noise,result.value);break;
        case Purpose::open_key: begin_key(path_from_text(result.value)); break;
        case Purpose::generate_names: request(Purpose::generate_path,ui::ServiceKind::save_file,"Save new encryption keyfile","shared.key",{},key_entry_names(result.value)); break;
        case Purpose::generate_path: begin_key(path_from_text(result.value),std::move(pending.names),result.track_completion?result.id:0); break;
        case Purpose::attach:
            pending_file=path_from_text(result.value); file_loading=true; dirty(); notice("Loading attachment..."); break;
        case Purpose::save: write_new_file(result.value,*pending.bytes); if(result.track_completion)service_completions.push_back({result.id,{}}); notice("Saved "+result.value); break;
        case Purpose::clipboard: notice("Selected received content copied to the clipboard."); break;
        case Purpose::folder: break;
        }
        }catch(const std::exception& error) {
            if(pending.purpose==Purpose::open_key||pending.purpose==Purpose::generate_names||
               pending.purpose==Purpose::generate_path) {
                key_error=error.what();
                ++revision;
            }
            if(result.track_completion)service_completions.push_back({result.id,error.what()});
            throw;
        }
    }
};
Controller::Controller():Controller(Options{}) {}
Controller::Controller(Options options):impl_(std::make_unique<Impl>(options)) {}
Controller::~Controller()=default;
void Controller::set_developer_mode(bool value) {
    auto& p=*impl_;p.developer_mode=value;
    p.f(UiField::fhss).options={{"off","Off"},{"fake-fcc","Fake: FCC"},{"fake-eu","Fake: EU"}};
    if(value)p.f(UiField::fhss).options.push_back({"fake-list","Fake: List"});
    p.controls();
}
void Controller::set_shellcode_mode(bool value) {
    auto& p=*impl_;
    if(p.shellcode_mode==value)return;
    p.shellcode_mode=value;
    if(!value) {
        if(p.composer_received) {
            p.reset_received_edit_history();
            p.filter_received_editor(p.composer);
            if(p.attached_message_draft)p.attached_message_draft=received_text(*p.attached_message_draft);
            p.sync_composer();p.dirty();
        }
        if(p.previous_received&&p.previous_message)p.filter_received_editor(*p.previous_message);
        // Undelivered platform requests must not retain the withdrawn exception.
        for(auto& request:p.services)
            if(request.kind==ui::ServiceKind::clipboard)request.value=received_text(request.value);
    }
    p.refresh_signals();p.short_bits_status();
}

void Controller::start(bool active) { auto& p=*impl_; if(!p.started&&!p.closing) {
    p.active_requested=active;
    p.started=true;
    p.start_or_resume_session();
} }
void Controller::poll(bool expanded_spectrum,bool planner_visible,bool keyfile_audio_idle) {
    auto& p=*impl_; std::optional<Impl::Prepared> prepared,airtime;
    p.planner_requested=planner_visible;
    std::optional<std::string> key_progress;
    { std::lock_guard lock(p.mutex); prepared.swap(p.prepared);airtime.swap(p.prepared_preview);key_progress.swap(p.key_progress); }
    try {
        if(airtime&&!p.closing)p.accept(std::move(*airtime),false);
        if(key_progress&&!prepared&&!p.closing&&p.key_loading) {
            p.notice(*key_progress+"...",10);++p.revision;
        }
        if(prepared) {
            if(p.closing) {
                if(p.worker.joinable())p.worker.join();
                p.preparing=false;
                if(prepared->completion_id)p.service_completions.push_back({prepared->completion_id,prepared->error});
            }
            else p.accept(std::move(*prepared));
        }
        p.accept_planner_result();
        if(!p.closing) {
            if(p.session_started)p.accept_snapshot(p.session.snapshot(expanded_spectrum));
            if((p.planner_requested||p.planner_fit_requested||p.planner_sample_requested)&&!p.planner_attempted)
                p.request_link_plan();
            if(p.planner_sample_requested&&!p.planner_fit_requested&&p.planner_model) {
                if(p.settings.finite_duplex||!p.planner_model->error.empty()||(p.planner_model->available&&
                    (!p.planner_model->workers||!p.planner_model->inputs.awaiting_gpu)&&!p.planner_model->fitted_target))
                    p.planner_sample_requested=false;
                else if(p.can_start_planner_sample(*p.planner_model))p.request_planner_sample();
            }
            p.dispatch_planner();
            p.dispatch(keyfile_audio_idle);
        }
    }
    catch(const std::exception& e) { p.notice(e.what(),10); }
    p.controls();
}
void Controller::close() {
    auto& p=*impl_; p.closing=true; p.worker.request_stop();p.planner_worker.request_stop(); p.session.stop(); p.pending_services.clear(); p.services.clear();
    if(p.pending_key_completion)p.service_completions.push_back({std::exchange(p.pending_key_completion,0),"Operation cancelled"});
    p.controls();
}
bool Controller::try_suspend_capture() {
    auto& p=*impl_;
    if(p.snapshot.transmitting||p.closing)return false;
    p.cancel_planner_sample();
    p.active_requested=false;
    const bool idle=!p.session_started||p.session.try_suspend_capture();
    return idle&&!p.planner_sample_active&&!p.key_loading;
}
void Controller::resume_capture() {if(!impl_->closing) {
    impl_->active_requested=true;
    impl_->start_or_resume_session();
} }
bool Controller::closing() const { return impl_->closing; }
bool Controller::ready_to_close() const {
    return impl_->closing&&!impl_->preparing&&!impl_->planner_worker.joinable()&&impl_->session.ready_to_close();
}
void Controller::edit(UiField field,std::string text) {
    auto& p=*impl_; if(!p.f(field).enabled||(p.f(field).text==text&&
        field!=UiField::link_power&&field!=UiField::link_loss&&field!=UiField::link_noise&&
        field!=UiField::snr&&field!=UiField::planner_target&&
        !(field==UiField::message&&(!p.draft_error.empty()||p.composer.raw_bits()))&&
        !(field==UiField::short_bits&&(!p.composer.raw_bits()||!p.draft_error.empty())))) return;
    try {
        const auto& screen=ui::console_screen();
        const auto declaration=std::find_if(screen.begin(),screen.end(),[&](const auto& c) { return c.field==field&&c.kind==ui::Kind::text; });
        if(declaration==screen.end()) throw Error("This field is not editable text");
        if(const auto error=ui::edit_error(*declaration,text);!error.empty())throw Error(error);
        if(field==UiField::snr||field==UiField::planner_target) {
            p.f(field).text=std::move(text);
            p.planner_sample_requested=false;
            if(field==UiField::snr)p.planner_target_edited=false;
            p.planner_fit_requested=false;
            p.invalidate_planner();
            double value=0;
            try {
                value=number(p.f(field).text,"Target SNR");
                if(value< -200||value>200)throw Error("Target SNR must be -200 to 200 dB-Hz");
            } catch(const Error& error) {
                p.planner_target_valid=false;p.notice(error.what(),10);p.controls();return;
            }
            if(field==UiField::planner_target&&value!=p.planner_inputs.target_db_hz)p.planner_target_edited=true;
            p.planner_inputs.target_db_hz=value;p.planner_target_valid=true;
            p.set_target_text(p.f(field).text);p.configure(false,nullptr,true,nullptr,nullptr,Impl::KeyOrigin::file,true);
            p.controls();return;
        }
        if(field==UiField::message) { p.message_changed(text); p.controls(); return; }
        if(field==UiField::fhss_list) {p.f(field).text=std::move(text);p.fhss_list_error="Unapplied changes · Apply list to use these frequencies.";p.controls();return;}
        if(field==UiField::planner_command) {p.f(field).text=std::move(text);p.controls();return;}
        if(field==UiField::link_power||field==UiField::link_loss||field==UiField::link_noise) {
            p.edit_link_budget(field,text,true);p.controls();return;
        }
        if(field==UiField::clock_accuracy||field==UiField::clock_region||field==UiField::clock_offset||field==UiField::audio_error) {
            auto policy=p.clock_policy();
            const auto previous=policy;
            const auto previous_audio=p.f(UiField::audio_error).text;
            auto audio=previous_audio;
            if(clock_sync::is_default(text)) {policy.reset();audio="Default";}
            else if(field==UiField::audio_error) {
                const auto value=clock_sync::duration(text);
                clock_sync::validate_audio_error(value);
                audio=clock_sync::duration_text(value);
            }
            else if(text.starts_with("GPS_"))policy=clock_sync::parse(text);
            else {
                if(!policy)policy=clock_sync::Policy{.001,.001,0};
                const auto duration=clock_sync::duration(text);
                if(field==UiField::clock_accuracy)policy->accuracy_seconds=duration;
                if(field==UiField::clock_region)policy->region_seconds=duration;
                if(field==UiField::clock_offset)policy->offset_seconds=duration;
                clock_sync::validate(*policy);
            }
            p.clock_fields(policy);
            p.f(UiField::audio_error).text=audio;
            try {p.configure();}
            catch(...) {p.clock_fields(previous);p.f(UiField::audio_error).text=previous_audio;p.configure();throw;}
            p.controls();return;
        }
        if(field==UiField::helper_callsign) {
            p.helper_callsign_changed(std::move(text));p.controls();return;
        }
        const bool untouched=!p.composer.raw_bits()&&p.draft_error.empty()&&p.f(UiField::message).text==p.seeded_message;
        if(field==UiField::calendar_epoch) {
            const auto epoch=text=="auto"?0:launch_command::parse_calendar_epoch(text);
            text=epoch?std::to_string(epoch):p.options.finite_duplex?"none":"auto";
        }
        p.f(field).text=std::move(text);
        if(field==UiField::helper_power) {
            p.configure();
            p.f(field).selected=p.settings.helper.power_w>0?p.f(field).text:"0";
        }
        else if(field==UiField::short_bits)p.short_bits_changed();
        else if(field==UiField::binary) p.binary_changed();
        else if(field==UiField::bandwidth||field==UiField::audio_sample_rate) p.configure();
        else if(field==UiField::carrier) p.configure(true);
        else if(field==UiField::device||field==UiField::rf_shift||field==UiField::doppler||field==UiField::search_margin||field==UiField::receiver_cpu_budget||
            field==UiField::calendar_epoch||field==UiField::calendar_ordinal||field==UiField::live_noise_dbfs_hz) p.configure();
        else if(field==UiField::callsign||field==UiField::grid) {
            if(field==UiField::callsign) {
                try {p.helper_callsign_changed(p.f(field).text);}
                catch(const Error&) {p.notice("Developer Callsign was retained; Helper Callsign requires at most 16 printable ASCII characters.",10);}
            }
            if(untouched&&!p.attachment&&!p.file_loading)p.seed_composer();
        }
        else p.dirty();
    } catch(const std::exception& e) {
        // Frequency drafts are validated on each keystroke. A corrected pair
        // clears the range error as soon as the next snapshot is published.
        p.notice(e.what(),field==UiField::carrier||field==UiField::rf_shift?0:10);
    }
    p.controls();
}
void Controller::commit_target(UiField field) {
    if(field!=UiField::snr&&field!=UiField::planner_target)return;
    auto& p=*impl_;
    if(p.closing||!p.f(field).enabled||!p.planner_target_valid)return;
    const auto canonical=Impl::planner_number(p.planner_inputs.target_db_hz);
    if(field==UiField::planner_target&&std::exchange(p.planner_target_edited,false))p.planner_sample_requested=true;
    p.set_target_text(canonical);p.sync_launch_command();p.request_target_fit();p.controls();
}
void Controller::select(UiField field,std::string id) {
    auto& p=*impl_; auto& state=p.f(field); if(!state.enabled) return;
    try {
        bool legacy_budget=false;
        if(field==UiField::simulation&&id!="yes"&&id!="no") {
            // Accept saved/test preset identifiers without exposing them in
            // the Simulation selector. They share the same budget.
            const auto preset=tuning::parse_simulation_preset(id);
            if(preset.enabled) {
                p.planner_inputs.tx_dbm=preset.transmit_dbm;
                p.planner_inputs.path_loss_db=-preset.attenuation_db;
                p.planner_inputs.noise_density_dbm_hz=-164;
                p.sync_link_fields();legacy_budget=true;
            }
            id=preset.enabled?"yes":"no";
        }
        if(state.selected==id&&(field!=UiField::helper_power||state.text==id)&&!legacy_budget&&!(field==UiField::dsss_factor&&p.f(UiField::dsss_version).selected!="interleave"))return;
        const bool list=std::any_of(ui::console_screen().begin(),ui::console_screen().end(),[&](const auto& control){return control.field==field&&control.kind==ui::Kind::list;});
        const bool available=list?std::any_of(state.records.begin(),state.records.end(),[&](const auto& row){return row.id==id&&row.enabled;}):
            std::any_of(state.options.begin(),state.options.end(),[&](const auto& option){return option.id==id&&option.enabled;});
        if(!available)throw Error("Select an available item");
        if(field==UiField::helper_power) {edit(field,std::move(id));return;}
        if((field==UiField::signals&&(id==signals_older_id||id==signals_newer_id))||
           (field==UiField::files&&(id==files_older_id||id==files_newer_id))) {
            const bool signals=field==UiField::signals;
            auto& page=signals?p.signal_page:p.file_page;
            auto& follow=signals?p.signals_follow_tail:p.files_follow_tail;
            const auto total=signals?p.visible_signals:p.visible_files;
            const auto last=total?(total-1)/reception_page_size:0;
            const bool older=id==signals_older_id||id==files_older_id;
            page=older?(page?page-1:0):std::min(page+1,last);
            follow=page==last;state.selected.clear();
            if(signals)p.refresh_signals();else p.refresh_files();
            ++p.revision;p.controls();return;
        }
        const auto previous_selection=state.selected;
        state.selected=std::move(id);
        if(field==UiField::volume) {
            p.settings.transmit_gain=audio_controls::volume_gain(state.selected);
            if(p.session_started)p.session.set_transmit_gain(p.settings.transmit_gain);
        }
        else if(field==UiField::mono) {
            state.checked=state.selected!="stereo";
            p.settings.mono=state.checked;
            p.settings.channel_mode=state.selected=="right"?audio::ChannelMode::right_mono:
                state.checked?audio::ChannelMode::left_mono:audio::ChannelMode::stereo;
            if(p.session_started)p.session.set_channel_mode(p.settings.channel_mode);
        }
        else if(field==UiField::key) {p.configure();++p.matrix_key_revision;}
        else if(field==UiField::wrong_key_admission) {
            // A reversible browser preference never restarts capture, drops
            // pending events or changes the original decoded content.
            p.settings.wrong_key_admission=state.selected;
            p.refresh_files(true);p.refresh_signals(true);p.refresh_pattern_steps();
            p.sync_launch_command();++p.revision;
            p.notice(p.admission_filter_status.empty()?"Unfiltered: showing all retained receptions.":p.admission_filter_status);
        }
        else if(field==UiField::signals)p.signals_follow_tail=false;
        else if(field==UiField::files)p.files_follow_tail=false;
        else if(field==UiField::dsss_version&&previous_selection=="off"&&state.selected=="interleave") {
            const auto factor=number(p.f(UiField::dsss_factor).selected,"DSSS factor");
            p.f(UiField::bandwidth).text=exact_frequency_text(3600./factor);
            p.configure();
        }
        else if(field==UiField::spread_preset) {
            p.f(UiField::selective_perturbation).selected=tuning::parse_spread_preset(state.selected).default_perturbation?"each-65":"off";
            p.configure();
        }
        else if(field==UiField::selective_perturbation) p.configure();
        else if(field==UiField::helper_power||field==UiField::helper_ratio_limit||field==UiField::simulation||field==UiField::simulation_oscillator||field==UiField::rf_oscillator||
            field==UiField::fec||field==UiField::dsp_workspace||field==UiField::fhss||
            field==UiField::minimum_carrier_spacing||field==UiField::data_cadence||
            field==UiField::symbol_burst||field==UiField::symbol_burst_random||
            field==UiField::dsss_version||field==UiField::search_arithmetic||field==UiField::receiver_strategy) p.configure();
        else if(field==UiField::dsss_factor) {
            p.f(UiField::dsss_version).selected="interleave";
            const auto factor=static_cast<unsigned>(number(state.selected,"DSSS factor"));
            if(factor>1)p.f(UiField::bandwidth).text=exact_frequency_text(3600./factor);
            p.configure();
        }
        else if(field==UiField::transmit_scope_format) {
            p.f(UiField::transmit_scope).records=transmit_scope_records(p.snapshot.transmit_trace,state.selected=="bits");
            ++p.revision;
        }
    } catch(const std::exception& e) { p.notice(e.what(),10); }
    p.controls();
}
void Controller::toggle(UiField field,bool value) {
    auto& p=*impl_;
    if(p.f(field).enabled&&p.f(field).checked!=value) {
        if(field==UiField::exclusive||field==UiField::live_duplex) {
            p.f(field).checked=value;p.configure();
        }
        else if(field==UiField::gpu) {
            const auto previous=p.gpu_preference;
            p.gpu_preference=value;
            try {p.configure();}
            catch(const std::exception& error) {
                p.gpu_preference=previous;
                p.notice(error.what(),10);
            }
        }
        else if(field==UiField::repeatable)p.set_repeatable(value);
        else if(field==UiField::mono) {
            p.f(field).checked=value;
            p.f(field).selected=value?"left":"stereo";
            p.settings.channel_mode=audio::output_channels(value);
            p.settings.mono=value;
            if(p.session_started)p.session.set_mono(value);
        }
        else { p.f(field).checked=value; p.dirty(); }
        p.controls();
    }
}
void Controller::activate(Command command) { try { impl_->action(command); } catch(const std::exception& e) { impl_->notice(e.what(),10); } impl_->controls(); }
void Controller::complete_service(ui::ServiceResult result) { try { impl_->complete(std::move(result)); } catch(const std::exception& e) { impl_->notice(e.what(),10); } impl_->controls(); }
std::vector<ui::ServiceRequest> Controller::take_services() { auto result=std::move(impl_->services); impl_->services.clear(); return result; }
std::vector<ui::ServiceCompletion> Controller::take_service_completions() {std::vector<ui::ServiceCompletion> result;result.swap(impl_->service_completions);return result;}
const ui::FieldState& Controller::field(UiField field) const { return impl_->f(field); }
bool Controller::enabled(Command command) const { return impl_->enabled(command); }
std::string Controller::command_label(Command command) const {
    if(command==Command::acknowledge_key_failure && impl_->enabled(command)) {
        const auto key=impl_->key_origin==Impl::KeyOrigin::amateur?"Amateur (public)":impl_->key_path_text();
        auto label=std::string("Resume with current key - ")+key;
        if(!impl_->key_warning.empty())label+=" (WARNING: OS-only entropy)";
        return label;
    }
    return {};
}
const live::Snapshot& Controller::snapshot() const { return impl_->snapshot; }
ui::SimulationStartup Controller::simulation_startup() const {
    const auto& p=*impl_;
    if(!p.settings_valid)return {false,p.settings_error};
    const auto& view=p.snapshot;
    if(!p.active_requested||!view.simulation)return {};
    if(!view.running&&!view.receiver_error.empty())return {false,view.receiver_error};
    return {view.running&&view.bit_seconds.has_value()&&!view.transmit_unavailable,{}};
}
std::chrono::steady_clock::time_point Controller::presentation_time() const {
    return Clock::now();
}
const live::Settings& Controller::settings() const { return impl_->settings; }
std::optional<Crypto> Controller::selected_matrix_key() const {
    if(!impl_->key_ready())return {};
    const auto* key=impl_->selected_key();
    if(!key)return {};
    return key->key;
}
bool Controller::matrix_key_ready() const { return impl_->key_ready(); }
std::uint64_t Controller::matrix_key_revision() const { return impl_->matrix_key_revision; }
std::string_view Controller::matrix_key_security() const {
    switch(impl_->key_origin) {
    case Impl::KeyOrigin::amateur: return "amateur";
    case Impl::KeyOrigin::file: return "private";
    case Impl::KeyOrigin::none: return {};
    }
    return {};
}
const std::string& Controller::matrix_key_status() const {
    if(impl_->key_loading)return impl_->f(UiField::status).text;
    if(!impl_->key_error.empty())return impl_->key_error;
    if(impl_->key_failed)return impl_->f(UiField::status).text;
    return impl_->f(UiField::key_path).text;
}
std::optional<std::pair<double,double>> Controller::spectrum_search_band() const {
    const auto& view=impl_->snapshot;
    if(view.replay_waterfall)return view.replay_waterfall->search_band_hz;
    return impl_->settings_valid?view.search_band_hz:std::nullopt;
}
std::optional<std::pair<double,double>> Controller::spectrum_helper_band() const {
    const auto& view=impl_->snapshot;
    if(view.replay_waterfall)return view.replay_waterfall->helper_band_hz;
    return impl_->settings_valid?view.helper_band_hz:std::nullopt;
}
const std::vector<audio::Device>& Controller::audio_devices() const {return impl_->audio_devices;}
const Inbox& Controller::inbox() const { return impl_->inbox; }
const Signals& Controller::signals() const { return impl_->signals; }
const std::shared_ptr<const Inspection>& Controller::inspection() const { return impl_->inspection; }
const std::optional<transfer::Estimate>& Controller::estimate() const { return impl_->estimate; }
const std::shared_ptr<const planner::Model>& Controller::link_plan() const { return impl_->link_plan(); }
void Controller::request_link_plan() { impl_->request_link_plan(); }
bool Controller::planner_details() const { return impl_->planner_details; }
bool Controller::planner_uses_draft() const { return impl_->planner_draft; }
PlotUpdate Controller::plot_update() const { const auto value=impl_->plot_update; impl_->plot_update={}; return value; }
std::uint64_t Controller::revision() const { return impl_->revision; }
const Bytes& Controller::message_bytes() const { return impl_->composer.bytes(); }
double Controller::waveform_zoom() const { return impl_->zoom; }
std::size_t Controller::pattern_first() const { return impl_->pattern_first; }
void Controller::pattern_page_size(std::size_t size) {
    impl_->page_size=std::max<std::size_t>(1,size);
    impl_->pattern_first=std::min((impl_->pattern_first/impl_->page_size)*impl_->page_size,impl_->last_pattern_page());
    impl_->refresh_pattern_steps();
}
std::size_t Controller::pattern_page_size() const { return impl_->page_size; }
void Controller::report_error(std::string message) { impl_->notice(std::move(message),10); }
}
