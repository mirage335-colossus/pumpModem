#include "controller.hpp"
#include "datapump/execution.hpp"
#include "datapump/execution_resources.hpp"
#include "screen.hpp"
#include "presentation.hpp"
#include "../audio_controls.hpp"
#include "../spread_presets.hpp"
#include "../utf8_policy.hpp"
#include "../plot_render.hpp"
#include "../executable_checksum.hpp"
#include "datapump/audio.hpp"
#include "datapump/audio_entropy.hpp"
#include "plots.hpp"
#include "datapump/fast/session.hpp"
#include "clock_control.hpp"
#include "datapump/fast/signing_keyfile.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/compression.hpp"
#include "datapump/tuning.hpp"
#include "datapump/fast/attachment.hpp"
#include "datapump/fast/preset.hpp"
#include "datapump/virtual_radio/diagnostics.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "datapump/crypto.hpp"
#include "datapump/received_text.hpp"
#include "datapump/attachment_name.hpp"
#include "../../fast/acoustic_ofdm.hpp"
#include "../../fast/burst_erasure.hpp"
#include "../../fast/fsk_parallel.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cmath>
#include <deque>
#include <iomanip>
#include <limits>
#include <map>
#include <mutex>
#include <optional>
#include <numbers>
#include <set>
#include <span>
#include <sstream>
#include <thread>
#include <utility>

namespace datapump::gui::fast_ui {
using F=ui::Field;using C=ui::Command;
namespace {
constexpr std::array declaration_choices{F::fast_sim_baseband_oscillator,F::fast_sim_shift_oscillator,
    F::fast_sim_spread,F::fast_sim_selective};
constexpr std::array declaration_numbers{F::fast_sim_margin,F::fast_sim_shift_hz};
constexpr std::array simulation_budget_numbers{F::fast_sim_tx_power,F::fast_sim_path_loss,F::fast_sim_noise};
constexpr std::string_view exclusive_input_shared_output="default-shared-tx";
bool exclusive_hardware_device(std::string_view id) {
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
    return id.starts_with("hw:")||id.starts_with("plughw:");
#else
    (void)id;
    return false;
#endif
}
constexpr std::string_view audio_cable_simulation_id="audio-cable";
constexpr std::string_view speakers_microphone_simulation_id="speakers-mic";
struct MeasuredSimulationLink {
    fast::AudioLinkCalibration budget;
    fast::SimulationFrontEnd front_end;
};
std::optional<MeasuredSimulationLink> measured_simulation_link(std::string_view id) {
    if(id==audio_cable_simulation_id)
        return MeasuredSimulationLink{fast::audio_cable_calibration(),fast::SimulationFrontEnd::measured_audio_cable};
    if(id==speakers_microphone_simulation_id)
        return MeasuredSimulationLink{fast::speakers_microphone_calibration(),fast::SimulationFrontEnd::measured_speakers_microphone};
    return {};
}
constexpr std::array waveform_fields{F::fast_symbol_rate,F::fast_constellation,F::fast_coding,
    F::fast_fec,F::fast_depth,F::fast_pure_ciphertext,F::fast_line_code,F::fast_differential,F::fast_timing_marker,
    F::fast_terminator_marker,F::fast_preamble_marker};
constexpr std::array suite_draft_fields{F::fast_profile,F::fast_expected_snr,F::fast_sim_spread,
    F::fast_sim_baseband_oscillator,F::fast_sim_shift_oscillator,F::fast_sim_selective,
    F::fast_sim_margin,F::fast_sim_shift_hz,F::fast_mono,F::fast_volume,F::fast_epoch};
constexpr std::size_t suite_result_room=8192;
constexpr std::size_t suite_finish_room=512;
constexpr std::size_t simulation_case_result_room=2*suite_result_room;
constexpr std::array suite_scopes{C::fast_suite_spreads,C::fast_suite_expected,C::fast_suite_channels};
constexpr bool transmit_command(C command) {
    return command==C::fast_transmit||command==C::fast_transmit_noise;
}
constexpr std::string_view generous_baseline="generous-baseline";
constexpr auto cable_apsk_id="cable-apsk24";
std::string configured_cable_apsk_id(const fast::Profile& p) {
    if(p.constellation==fast::cable_apsk_order&&p.code_rate==fast::CodeRate::five_sixths&&
       fast::cable_apsk_shape(p)==fast::CableApskShape::t23)return cable_apsk_id;
    return "configured-cable-apsk";
}
std::string cable_apsk_label(const fast::Profile& p) {
    return std::to_string(fast::modulation_bits_per_symbol(p))+"-bit APSK";
}
struct GenerousChoice { std::string_view id; int snr_db; };
constexpr std::array generic_generous_choices{
    GenerousChoice{"generous:20",20}, GenerousChoice{"generous:10",10},
    GenerousChoice{"generous:0",0}, GenerousChoice{"generous:-10",-10},
    GenerousChoice{"generous:-20",-20}, GenerousChoice{"generous:-30",-30}};
constexpr std::array wire_generous_choices{
    GenerousChoice{"generous:60",60}, GenerousChoice{"generous:50",50},
    GenerousChoice{"generous:40",40},
    GenerousChoice{"generous:20",20}, GenerousChoice{"generous:10",10},
    GenerousChoice{"generous:0",0}, GenerousChoice{"generous:-10",-10},
    GenerousChoice{"generous:-20",-20}, GenerousChoice{"generous:-30",-30}};
constexpr std::array ssb_generous_choices{
    GenerousChoice{"generous:60",60}, GenerousChoice{"generous:50",50},
    GenerousChoice{"generous:40",40}, GenerousChoice{"generous:30",30},
    GenerousChoice{"generous:20",20}, GenerousChoice{"generous:10",10},
    GenerousChoice{"generous:0",0}, GenerousChoice{"generous:-10",-10},
    GenerousChoice{"generous:-20",-20}, GenerousChoice{"generous:-30",-30}};
constexpr std::array fm_generous_choices{
    GenerousChoice{"generous:40",40}, GenerousChoice{"generous:30",30},
    GenerousChoice{"generous:20",20}, GenerousChoice{"generous:10",10},
    GenerousChoice{"generous:0",0}, GenerousChoice{"generous:-10",-10},
    GenerousChoice{"generous:-20",-20}, GenerousChoice{"generous:-30",-30}};
std::span<const GenerousChoice> generous_choices(fast::Channel channel) {
    if(channel==fast::Channel::wire)return wire_generous_choices;
    if(channel==fast::Channel::ssb)return ssb_generous_choices;
    if(channel==fast::Channel::fm)return fm_generous_choices;
    return generic_generous_choices;
}
std::string number(double value,int precision=1) {
    std::ostringstream out;out<<std::fixed<<std::setprecision(precision)<<value;return out.str();
}
std::string link_budget_number(double value) {
    std::array<char,64> buffer{};
    const auto result=std::to_chars(buffer.data(),buffer.data()+buffer.size(),value);
    return {buffer.data(),result.ptr};
}
std::string bandwidth_khz(double hz) {
    return number(hz/1000.,std::fmod(hz,100.)==0.?1:2);
}
fast::CaptureGainReview capture_gain_review(const fast::Snapshot& capture) {
    if(capture.capture_gain_review.severity==fast::CaptureGainSeverity::none&&
       capture.capture_gain_requested&&capture.capture_sample_rate&&!capture.capture_gain_start_db&&
       !capture.active&&!capture.cancelled)
        return {fast::CaptureGainSeverity::inconclusive,"No input gain measurement was recorded"};
    return capture.capture_gain_review;
}
void append_gain_review(std::string& label,const fast::CaptureGainReview& review) {
    if(review.preamble)label+="Preamble gain ";
    label+=review.reason;
}
void append_capture_gain_status(std::string& label,const fast::Snapshot& capture) {
    if(!capture.capture_gain_startup_status.empty())
        label.append(" · ").append(capture.capture_gain_startup_status);
    if(!capture.capture_preamble_gain_trial_status.empty())
        label.append(" · Preamble gain ").append(capture.capture_preamble_gain_trial_status);
    if(!capture.capture_gain_trial_status.empty())
        label.append(" · ").append(capture.capture_gain_trial_status);
    const auto review=capture_gain_review(capture);
    if(!review.reason.empty()&&review.reason!=capture.capture_preamble_gain_trial_status&&
       review.reason!=capture.capture_gain_trial_status) {
        label+=" · ";
        append_gain_review(label,review);
    }
}
std::string loopback_gain_label(const fast::Snapshot& capture) {
    if(!capture.loopback_test||(!capture.capture_gain_requested&&!capture.capture_gain_start_db))return {};
    std::string label="Input gain";
    if(capture.capture_gain_start_db) {
        label+=" "+number(*capture.capture_gain_start_db,1);
        if(capture.capture_gain_db&&capture.capture_gain_db!=capture.capture_gain_start_db)
            label+=" → "+number(*capture.capture_gain_db,1);
        label+=" dB · "+std::to_string(capture.capture_gain_adjustments)+" gain changes";
    } else if(capture_gain_review(capture).reason.empty())label+=" · not evaluated";
    append_capture_gain_status(label,capture);
    return label;
}
std::optional<std::uint64_t> parse_tape_time(std::string_view text) {
    if(text.size()<12||text.size()>16||text[4]!='-'||text[7]!='-'||text[10]!=' ')return {};
    const auto decimal=[](std::string_view value,unsigned& result) {
        if(value.empty())return false;
        const auto parsed=std::from_chars(value.data(),value.data()+value.size(),result);
        return parsed.ec==std::errc{}&&parsed.ptr==value.data()+value.size();
    };
    unsigned year=0,month=0,day=0,second_of_day=0;
    if(!decimal(text.substr(0,4),year)||!decimal(text.substr(5,2),month)||
       !decimal(text.substr(8,2),day)||!decimal(text.substr(11),second_of_day)||
       year<1970||second_of_day>=86400)return {};
    const std::chrono::year_month_day date{std::chrono::year(static_cast<int>(year)),
        std::chrono::month(month),std::chrono::day(day)};
    if(!date.ok())return {};
    const auto seconds=std::chrono::sys_days(date).time_since_epoch()+
        std::chrono::seconds(second_of_day);
    if(seconds.count()<=0)return {};
    return static_cast<std::uint64_t>(seconds.count());
}
std::string format_tape_time(std::uint64_t epoch) {
    constexpr auto end=std::chrono::sys_days(std::chrono::year{10000}/1/1).time_since_epoch();
    if(!epoch||epoch>=static_cast<std::uint64_t>(std::chrono::seconds(end).count()))return {};
    const auto point=std::chrono::sys_seconds(std::chrono::seconds(static_cast<std::int64_t>(epoch)));
    const auto days=std::chrono::floor<std::chrono::days>(point);
    const std::chrono::year_month_day date(days);
    const auto year=std::to_string(static_cast<int>(date.year()));
    const auto month=std::to_string(static_cast<unsigned>(date.month()));
    const auto day=std::to_string(static_cast<unsigned>(date.day()));
    const auto second_of_day=std::chrono::duration_cast<std::chrono::seconds>(point-days).count();
    return year+"-"+(month.size()==1?"0":"")+month+"-"+
        (day.size()==1?"0":"")+day+" "+std::to_string(second_of_day);
}
std::string coding_id(fast::CodeRate r) {
    switch(r) {
    case fast::CodeRate::half:return "half";
    case fast::CodeRate::two_thirds:return "two-thirds";
    case fast::CodeRate::three_quarters:return "three-quarters";
    case fast::CodeRate::seven_eighths:return "seven-eighths";
    case fast::CodeRate::seven_ninths:return "seven-ninths";
    case fast::CodeRate::five_sixths:return "five-sixths";
    case fast::CodeRate::six_sevenths:return "six-sevenths";
    case fast::CodeRate::eight_ninths:return "eight-ninths";
    case fast::CodeRate::nine_tenths:return "nine-tenths";
    }
    throw Error("Unknown Fast coding selection");
}
fast::CodeRate coding_rate(const std::string& id) {
    for(auto r:{fast::CodeRate::half,fast::CodeRate::two_thirds,fast::CodeRate::three_quarters,fast::CodeRate::seven_eighths,
                fast::CodeRate::seven_ninths,fast::CodeRate::five_sixths,fast::CodeRate::six_sevenths,
                fast::CodeRate::eight_ninths,fast::CodeRate::nine_tenths})
        if(coding_id(r)==id)return r;
    throw Error("Unknown Fast coding selection");
}
std::filesystem::path path_from_text(const std::string& text) {
    return std::filesystem::path(std::u8string(text.begin(),text.end()));
}
std::string path_text(const std::filesystem::path& path) {
    const auto value=path.u8string();return {value.begin(),value.end()};
}
std::string_view suite_scope(C command) {
    switch(command) {
    case C::fast_suite_spreads:return "all spreads";
    case C::fast_suite_expected:return "all spreads, all expected profiles";
    case C::fast_suite_channels:return "all spreads, all expected profiles, all channel profiles";
    default:return {};
    }
}
std::string suite_duration(double seconds) {
    // Round up to two units so a file's displayed upper bound stays conservative.
    constexpr std::array units{std::pair{86400,"d"},std::pair{3600,"h"},std::pair{60,"m"},std::pair{1,"s"}};
    for(std::size_t i=0;i+1<units.size();++i) {
        const auto [major,major_name]=units[i];
        const auto [minor,minor_name]=units[i+1];
        if(seconds<major)continue;
        const auto count=static_cast<std::uint64_t>(std::ceil(seconds/minor));
        const auto ratio=static_cast<std::uint64_t>(major/minor);
        const auto remainder=count%ratio;
        return std::to_string(count/ratio)+major_name+
            (remainder?" "+std::to_string(remainder)+minor_name:std::string{});
    }
    return number(std::ceil(seconds),0)+"s";
}
}
struct Controller::Impl {
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields;
    // Declare the lease before Session so destruction joins the audio
    // worker before releasing the original codec handle, even without a poll.
    std::shared_ptr<matrix_ui::Ic7100PcmLease> playback_lease;
    fast::Session session;
    fast::Settings settings;
    std::optional<std::string> radio_audio;
    std::optional<matrix_ui::Ic7100BorrowedDrive> satellite_drive;
    bool radio_can_play=true;
    audio::ReceiveTuning satellite_if;
    std::uint64_t if_epoch=0;
    double if_radius_hz=0.;
    std::set<F> station_fields;
    std::string shared_audio_device;
    std::vector<audio::Device> audio_devices;
    fast::SimulationSettings declared_effects,simulation_settings;
    struct SimulationBudgetDraft {
        std::array<std::string,simulation_budget_numbers.size()> numbers;
        std::string spectrum;
    } manual_simulation_budget;
    std::optional<double> rf_tuning_allowance_hz;
    std::string declaration_error,preset_error,simulation_validation_error;
    struct DeclarationDraft {
        std::array<std::string,declaration_choices.size()> choices;
        std::array<std::string,declaration_numbers.size()> numbers;
    };
    std::map<fast::Channel,DeclarationDraft> declarations;
    struct AudioDraft {
        audio::ChannelMode mode;
        std::string volume;
    };
    std::map<fast::Channel,AudioDraft> profile_audio;
    struct SuiteCases {
        struct Case {std::string spread,expected;};
        std::vector<std::string> channels;
        std::vector<Case> cases;
        std::size_t next_channel=0,next_case=0;
        bool more() const {return next_case<cases.size()||next_channel<channels.size();}
    };
    struct SuiteSimulation {
        // Make construction visible to optional while the enclosing Impl is
        // incomplete (Clang with libstdc++ checks constructibility here).
        SuiteSimulation() {}
        struct Case {
            std::string log;
            std::unique_ptr<fast::Session> session;
            fast::ModulationFamily modulation=fast::ModulationFamily::qam;
            std::size_t log_room() const {return log.size()+1+(session?simulation_case_result_room:0);}
        };
        std::unique_ptr<Controller> draft;
        std::deque<Case> cases;
        std::size_t width=1,running=0,peak_running=0,cancelled=0,log_room=0;
        std::optional<std::uint64_t> file_quota;
        void stop(bool closing) {
            for(auto& item:cases)if(item.session) {
                if(closing)item.session->close();
                else item.session->cancel();
            }
        }
        bool ready_to_close() const {
            return std::ranges::all_of(cases,[](const auto& item) {
                return !item.session||item.session->ready_to_close();
            });
        }
    };
    struct Suite {
        Suite(C command,SuiteCases plan):scope(command),plan(std::move(plan)) {}
        C scope;
        SuiteCases plan;
        fast::Settings settings;
        std::map<fast::Channel,DeclarationDraft> declarations;
        std::map<fast::Channel,AudioDraft> profile_audio;
        std::optional<fast::Profile> manual_ofdm_profile;
        bool manual_waveform=false,tape_time_valid=true;
        std::string preset_error;
        std::optional<fast::GenerousBudget> expected_budget;
        std::vector<std::pair<F,ui::FieldState>> fields;
        std::size_t attempts=0,skipped=0,succeeded=0,failed=0;
        std::optional<SuiteSimulation> simulations;
        bool waiting=false,started=false,cancelled=false,log_full=false;
        std::string error,case_title,gain_failures,gain_inconclusive;
        std::size_t finish_room() const {
            return suite_finish_room+gain_failures.size()+gain_inconclusive.size();
        }
        std::size_t result_room() const {
            // Leave space for this result and its possible index entry.
            return suite_result_room+case_title.size()+256;
        }
    };
    std::optional<Suite> suite;
    bool selecting_suite_case=false;
    std::map<std::pair<fast::Channel,fast::OfdmPolicy>,fast::SnrPreset> resolved_presets;
    struct GenerousResolution {
        std::optional<fast::SnrPreset> preset;
        std::string error;
    };
    std::map<std::pair<std::string,fast::OfdmPolicy>,GenerousResolution> generous_presets;
    std::optional<fast::GenerousBudget> expected_budget;
    std::optional<fast::Channel> selected_channel;
    std::optional<fast::Profile> manual_ofdm_profile;
    bool manual_waveform=false;
    fast::Snapshot snapshot;
    std::string status_message="Choose matching settings at both ends.";
    std::string clock_status_message;
    ClockControl clock_control;
    bool clock_armed=false,clock_probe_running=false,clock_set_running=false;
    // A retained result from before the current arming cannot set the clock.
    bool clock_session_armed=false;
    std::uint64_t clock_generation=0;
    std::shared_ptr<std::atomic_bool> clock_operation_authorized=std::make_shared<std::atomic_bool>(false);
    std::optional<fast::ClockCorrection> pending_clock_correction;
    std::uint64_t last_clock_status_revision=0;
    struct ClockResult {std::uint64_t generation=0;bool probe=false;std::string error;};
    std::optional<ClockResult> clock_result;
    execution::Task clock_worker;
    std::string last_loopback_status;
    std::optional<fast::LoopbackSnrEstimate> last_loopback_snr;
    bool stopping_loopback=false;
    std::optional<std::uint64_t> file_size;
    FastPlots plots;
    plots::PlotSnapshot qr;
    std::string qr_text,qr_error,qr_brightness;
    std::uint64_t qr_revision=1;
    fast::Profile receiving_profile;
    struct HistoryEntry {
        std::string id;
        fast::Snapshot snapshot;
        std::shared_ptr<const fast::ReceivedFile> sent_file;
        const auto& file() const {return sent_file?sent_file:snapshot.file;}
    };
    std::vector<HistoryEntry> history;
    std::string current_history;
    // Identity of the text whose live PCM is being played. Clear only after
    // the output callback drains successfully and the draft still matches.
    std::string submitted_text;
    bool submitted_text_playback=false;
    std::uint64_t submitted_source_bits=0;
    std::shared_ptr<datapump::virtual_radio::Endpoint> submitted_virtual_endpoint;
    std::shared_ptr<datapump::virtual_radio::Endpoint> receive_virtual_endpoint;
    bool selected=false,current_transmitting=false;
    bool developer_mode=false,shellcode_mode=false,received_draft=false;
    std::uint64_t displayed_noise_transmitted_bits=0;
    std::chrono::steady_clock::time_point next_noise_label_refresh{};
    std::chrono::steady_clock::time_point retry_after{};
    std::string estimate_key;
    std::optional<fast::TransmitEstimate> source_estimate;
    struct SuiteWaveform {fast::Profile profile;fast::SimulationSettings effects;};
    using SuiteWaveforms=std::map<C,std::vector<SuiteWaveform>>;
    using SuiteEstimates=std::map<C,std::string>;
    SuiteWaveforms suite_waveforms;
    SuiteEstimates suite_estimates;
    std::uint64_t suite_estimate_generation=0;
    bool suite_estimate_requested=false;
    std::function<bool()> acquire_audio;
    struct PendingLoopback {
        fast::Settings settings;
        fast::SimulationSettings channel;
        bool text_source=false;
        std::string text;
        std::filesystem::path path;
        std::optional<fast::LoopbackBudget> budget;
    };
    struct LoopbackPreflightResult {
        std::uint64_t generation=0;
        std::optional<PendingLoopback> request;
        std::string error;
        std::chrono::steady_clock::time_point completed_at;
    };
    std::optional<PendingLoopback> pending_loopback;
    // The mutex and result slots outlive the tasks that publish into them.
    execution::Mutex mutex;
    struct SuiteEstimateResult {
        std::uint64_t generation;
        SuiteWaveforms waveforms;
        SuiteEstimates estimates;
    };
    std::optional<SuiteEstimateResult> suite_estimate_result;
    execution::Task suite_estimate_worker;
    std::optional<LoopbackPreflightResult> loopback_result;
    execution::Task loopback_worker;
    bool loopback_preflighting=false,loopback_deadline_expired=false;
    std::uint64_t loopback_generation=0;
    std::chrono::steady_clock::time_point loopback_deadline;
    // An admitted receive handoff retains the validated settings that caused
    // it. A later invalid editor draft must not replace them or strand capture.
    std::optional<fast::Settings> pending_monitor_settings;
    std::vector<KeyEntry> keys;
    std::string private_key_display,amateur_key_display;
    std::uint64_t revision=0,service_id=0,history_id=0;
    bool closing=false,key_loading=false,suspended=false;
    std::atomic_bool entropy_device_reserved=false;
    bool tape_time_valid=true,show_transmit_tape_time=false;
    C pending_start=C::none;
    std::chrono::steady_clock::time_point acquire_deadline;
    struct Loaded {std::vector<KeyEntry> keys;std::optional<fast::AmateurKey> signing_key;std::filesystem::path path;std::string error,warning;bool saved=false,saved_sent=false,generated=false,created=false,amateur=false;std::uint64_t completion_id=0;};
    std::optional<Loaded> pending_generated;
    execution::Task worker;
    std::optional<Loaded> loaded;
    std::optional<std::string> key_progress;
    struct Pending {
        C command;
        std::shared_ptr<const fast::ReceivedFile> file;
        std::string security_mode;
        bool sent_file=false;
        bool revoked=false;
    };
    std::map<std::uint64_t,Pending> pending;
    std::vector<ui::ServiceRequest> services;
    std::vector<ui::ServiceCompletion> service_completions;
    ui::FieldState& f(F field) {return fields.at(static_cast<std::size_t>(field));}
    const ui::FieldState& f(F field) const {return fields.at(static_cast<std::size_t>(field));}
    const bool simulation_only;
    const bool suite_preview=false;
    explicit Impl(std::function<bool()> acquire,bool restrict_to_simulation,ClockControl clock)
        :clock_control(std::move(clock)),acquire_audio(std::move(acquire)),simulation_only(restrict_to_simulation) {
        if(!clock_control.check||!clock_control.set)clock_control=system_clock_control();
        f(F::fast_simulation).options={{"live","Live audio",!simulation_only},{"simulation","Simulation"},
                                      {"loopback","Live loopback test",!simulation_only}};
        f(F::fast_simulation).selected=simulation_only?"simulation":"live";
        f(F::fast_sim_link_preset).options={{"manual","Manual"},
            {std::string(audio_cable_simulation_id),"Audio cable · Headphones 95%, Mic 19%"},
            {std::string(speakers_microphone_simulation_id),"Speakers / mic · 95% output, 32% input"}};
        f(F::fast_sim_link_preset).selected="manual";
        f(F::fast_sim_tx_power).text="40";
        f(F::fast_sim_tx_power).options={{"40","Manual · 40 W"},{"150000","150 kW"}};
        f(F::fast_sim_path_loss).text="130";
        f(F::fast_sim_path_loss).options={{"130","130 dB"},{"180","180 dB"}};
        f(F::fast_sim_noise).text="-174";
        f(F::fast_sim_noise).options={{"-174","−174 dBm/Hz"},{"off","Off"}};
        f(F::fast_sim_noise_spectrum).options={{"flat","Flat"},
            {std::string(audio_cable_simulation_id),"Audio cable"},
            {std::string(speakers_microphone_simulation_id),"Speakers and microphone"}};
        f(F::fast_sim_noise_spectrum).selected="flat";
        f(F::fast_sim_margin).options={{"1","1×"},{"3","3×"}};
        f(F::fast_sim_shift_hz).options={{"0","0 Hz"},{"30000000","30 MHz"},{"54000000","54 MHz"},
            {"450000000","450 MHz"},{"5800000000","5.8 GHz"}};
        for(const auto& preset:tuning::oscillator_presets()) {
            if(preset.baseband_supported)
                f(F::fast_sim_baseband_oscillator).options.push_back({std::string(preset.id),std::string(preset.name)});
            f(F::fast_sim_shift_oscillator).options.push_back({std::string(preset.id),std::string(preset.name)});
        }
        f(F::fast_sim_baseband_oscillator).options.insert(f(F::fast_sim_baseband_oscillator).options.begin(),
            {"off","Off · no oscillator error"});
        f(F::fast_sim_shift_oscillator).options.insert(f(F::fast_sim_shift_oscillator).options.begin(),
            {"off","Off · no oscillator error"});
        f(F::fast_sim_shift_oscillator).options.insert(f(F::fast_sim_shift_oscillator).options.begin(),
            {"baseband-clock","Same Baseband reference"});
        f(F::fast_sim_selective).options.push_back({"off","None"});
        for(const auto* kind:{"slow","fast","each"}) for(const auto depth:{1,5,10,25,65}) {
            const std::string prefix=kind;
            f(F::fast_sim_selective).options.push_back({prefix+"-"+std::to_string(depth),
                std::string(prefix=="slow"?"Slow":prefix=="fast"?"Fast":"Each")+" — "+std::to_string(depth)+"%"});
        }
        f(F::fast_profile).options={{"wire","Audio cable"},{"ssb","IC-7100 SSB · 2.4 kHz"},{"fm","IC-7100 FM · voice band"},{"acoustic","Speakers / microphone"},{"acoustic-short","Speakers / mic · short"}};
        f(F::fast_profile).selected="acoustic-short";
        f(F::fast_constellation).options={{"4","4-QAM"},{"16","16-QAM"},{"64","64-QAM"},{"256","256-QAM"}};
        f(F::fast_coding).options={{"half","LDPC 1/2"},{"two-thirds","LDPC 2/3"},{"three-quarters","LDPC 3/4"}};
        f(F::fast_depth).options={{"1","1 LDPC block"},{"2","2 LDPC blocks"},{"4","4 LDPC blocks"},{"8","8 LDPC blocks"},{"16","16 LDPC blocks"}};
        f(F::fast_fec).options={{"sparse","Interleaved Reed–Solomon"}};
        f(F::fast_ofdm).options={{"auto","Auto"},{"disabled","Force Disable"}};
        f(F::fast_ofdm).selected="auto";
        f(F::fast_encryption).options={{"private","Private keyfile"},{"amateur_zeros","AMATEUR zeros"},{"amateur_auth","AMATEUR authentication keyfile"}};
        f(F::fast_encryption).selected="amateur_zeros";
        f(F::fast_pure_ciphertext).options={{"enabled","Pure Ciphertext Keystream"},{"disabled","Force Disabled",false}};
        f(F::fast_pure_ciphertext).selected="enabled";
        f(F::fast_line_code).options={{"auto","Auto"},{"arbitrary","Arbitrary"},{"none","None",false}};
        f(F::fast_line_code).selected="auto";
        f(F::fast_differential).options={{"auto","Auto"},{"enabled","Force Enabled"}};
        f(F::fast_differential).selected="auto";
        f(F::fast_timing_marker).options={{"auto","Auto (Default)"},{"sync_words","Sync Words"},
            {"pilot_sync","Pilot and Sync Words (DISCOURAGED)",false},{"sync_discouraged","Sync Words (DISCOURAGED)",false},
            {"noise","Noise (DISCOURAGED)",false},
            {"silence","Silence (DISCOURAGED)",false}};
        f(F::fast_timing_marker).selected="auto";
        f(F::fast_terminator_marker).options={{"symbols","Symbols"},{"noise","Noise (DISCOURAGED)",false}};
        f(F::fast_terminator_marker).selected="symbols";
        f(F::fast_preamble_marker).options={{"symbols","Symbols"},{"noise","Noise (DISCOURAGED)",false}};
        f(F::fast_preamble_marker).selected="symbols";
        f(F::fast_device).text="default";
        f(F::fast_device).selected="default";
        f(F::fast_device).options={{"default",audio::default_device_description()}};
        f(F::fast_volume).options=audio_controls::volume_options();
        f(F::fast_volume).selected="100";
        f(F::fast_mono).options={{"left","Left mono"},{"right","Right mono"},{"stereo","Stereo"}};
        f(F::fast_mono).selected="left";f(F::fast_mono).checked=true;
        f(F::fast_qr_brightness).options={{"normal","Normal"},{"dim","Dim"},{"dark","Dark"},{"off","Off"}};
        f(F::fast_qr_brightness).selected="dark";
        f(F::fast_encryption).checked=false;
        f(F::fast_source).options={{"text","Text"},{"file","File"}};f(F::fast_source).selected="text";
        f(F::fast_key).options={{"none","Choose an encryption key"}};f(F::fast_key).selected="none";
        f(F::fast_key_path).text="No fast key loaded";
        set_profile(fast::Channel::acoustic_short);refresh();
    }
    // Reuse the real dropdown handlers against an isolated draft. The idle
    // session owns no audio, and the log, history and plots are not copied.
    explicit Impl(const Impl& draft)
        :settings(draft.settings),station_fields(draft.station_fields),
         declared_effects(draft.declared_effects),simulation_settings(draft.simulation_settings),
         manual_simulation_budget(draft.manual_simulation_budget),
         rf_tuning_allowance_hz(draft.rf_tuning_allowance_hz),declaration_error(draft.declaration_error),preset_error(draft.preset_error),
         simulation_validation_error(draft.simulation_validation_error),declarations(draft.declarations),
         profile_audio(draft.profile_audio),selecting_suite_case(true),expected_budget(draft.expected_budget),
         selected_channel(draft.selected_channel),manual_ofdm_profile(draft.manual_ofdm_profile),
         manual_waveform(draft.manual_waveform),file_size(draft.file_size),
         developer_mode(draft.developer_mode),shellcode_mode(draft.shellcode_mode),
         simulation_only(draft.simulation_only),suite_preview(true) {
        for(auto field:suite_draft_fields)f(field)=draft.f(field);
        for(auto field:waveform_fields)f(field)=draft.f(field);
        for(auto field:simulation_budget_numbers)f(field)=draft.f(field);
        for(auto field:{F::fast_simulation,F::fast_sim_link_preset,F::fast_sim_noise_spectrum,F::fast_ofdm,
                F::fast_source,F::fast_text,F::fast_file,F::fast_encryption,F::fast_suite_noise})
            f(field)=draft.f(field);
    }
    ~Impl() {
        if(suite&&suite->simulations)suite->simulations->stop(true);
        clock_worker.request_stop();
        if(clock_worker.joinable())clock_worker.join();
        session.close();
        if(worker.joinable())worker.join();
    }
    void remember_audio() {
        if(selected_channel)profile_audio[*selected_channel]={settings.channel_mode,f(F::fast_volume).selected};
    }
    fast::OfdmPolicy ofdm_policy() const {
        return f(F::fast_ofdm).selected=="disabled"?fast::OfdmPolicy::disabled:fast::OfdmPolicy::automatic;
    }
    fast::Profile fsk_constellation_profile(std::string_view id,fast::OfdmPolicy policy,
                                           bool keep_active=true) const {
        const auto& active=settings.profile;
        const auto channel=active.channel;
        const auto expected=settings.expected_snr_db;
        auto candidate=fast::profile(fast::waveform_channel(active));
        candidate.channel=channel;
        candidate.short_acoustic_waveform=active.short_acoustic_waveform;
        if(keep_active&&active.modulation==fast::ModulationFamily::fsk&&
           (policy==fast::OfdmPolicy::automatic||active.fsk_groups==1)) {
            const auto modes=fast::fsk_modes(channel);
            const auto selected=std::ranges::find(modes,id,&fast::FskMode::id);
            if(selected!=modes.end()&&selected->tones==active.fsk_tones&&
               selected->spacing_hz==active.fsk_spacing_hz&&selected->symbol_rate==active.symbol_rate)
                return active;
        }
        const auto assumptions=settings.receiver_assumptions.value_or(fast::ChannelAssumptions{});
        if(id==fast::fsk::parallel::constellation_id&&policy==fast::OfdmPolicy::automatic&&
           fast::fsk::parallel::supports_single_channel(channel)) {
            namespace bank_mode=fast::fsk::parallel;
            const auto modes=channel==fast::Channel::ssb?
                std::array{bank_mode::ssb_dense_mode_id,bank_mode::ssb_mode_id}:
                std::array{bank_mode::mode_id,std::string_view{}};
            for(const auto mode:modes) {
                if(mode.empty())break;
                auto bank=candidate;
                fast::apply_fsk_mode(bank,mode);
                try {
                    fast::validate_receiver_assumptions(bank,assumptions);
                    if(expected)fast::validate_fast_expected_snr(bank,*expected,assumptions);
                    return bank;
                } catch(const Error&) {
                    // Try the smaller layout with the same constellation.
                }
            }
        }
        fast::apply_fsk_mode(candidate,id);
        return candidate;
    }
    fast::Profile base_qam_profile() const {
        const auto channel=settings.profile.channel;
        auto candidate=fast::profile(channel);
        if(candidate.acoustic_ofdm&&ofdm_policy()==fast::OfdmPolicy::disabled)
            candidate=fast::resolve_snr_preset(channel,
                fast::default_expected_snr(channel),ofdm_policy()).profile;
        return candidate;
    }
    fast::Profile manual_qam_profile(const fast::Profile& requested,fast::OfdmPolicy policy) {
        if(!requested.acoustic_ofdm||policy==fast::OfdmPolicy::automatic)return requested;
        const auto channel=requested.channel;
        auto candidate=channel==fast::Channel::wire||channel==fast::Channel::fm?fast::profile(channel):
            resolved_preset(channel,policy).profile;
        if(candidate.modulation!=fast::ModulationFamily::qam)
            throw Error("The selected QAM constellation has no admitted single-carrier waveform for these settings");
        candidate.constellation=requested.constellation;
        return candidate;
    }
    void sync_coding_options() {
        if(settings.profile.modulation==fast::ModulationFamily::fsk) {
            // FSK fixes its source-bootstrap LDPC geometry. Keep the QAM
            // choices visible so a manual family switch remains possible,
            // while exposing only coding/depth options admitted for FSK.
            const auto qam=fast::profile(settings.profile.channel);
            f(F::fast_constellation).options={{"4","4-QAM"},{"16","16-QAM"},{"64","64-QAM"},
                {"256","256-QAM"},{"1024","1024-QAM"},{"4096","4096-QAM"},
                {"16384","16384-QAM"},{"65536","65536-QAM"},{"262144","262144-QAM"},
                {"1048576","1048576-QAM"},{"4194304","4194304-QAM"}};
            if(qam.ldpc_frame_bits!=64800&&!qam.acoustic_ofdm) {
                f(F::fast_constellation).options={{"4","4-QAM"}};
                if(settings.receiver_assumptions) {
                    const auto spread=fast::spread_qam_profile(qam.channel,*settings.receiver_assumptions,16);
                    if(spread)try {
                        if(settings.expected_snr_db)
                            fast::validate_fast_expected_snr(*spread,*settings.expected_snr_db);
                        f(F::fast_constellation).options.push_back({"16","16-QAM"});
                    } catch(const Error&) {}
                }
            }
            f(F::fast_coding).options={{"half","LDPC 1/2 · fixed for FSK"}};
            const auto depth=std::to_string(settings.profile.interleave_depth);
            f(F::fast_depth).options={{depth,depth+" LDPC "+(depth=="1"?"block":"blocks")+" · fixed for FSK"}};
            f(F::fast_fec).options={{"sparse","RS · fixed FSK source-bootstrap"}};
        } else {
            f(F::fast_constellation).options={{"4","4-QAM"},{"16","16-QAM"},{"64","64-QAM"},{"256","256-QAM"},{"1024","1024-QAM"},{"4096","4096-QAM"},{"16384","16384-QAM"},{"65536","65536-QAM"},{"262144","262144-QAM"},{"1048576","1048576-QAM"},{"4194304","4194304-QAM"}};
            f(F::fast_coding).options={{"half","LDPC 1/2"},{"two-thirds","LDPC 2/3"},{"three-quarters","LDPC 3/4"},{"seven-ninths","LDPC 7/9"},{"eight-ninths","LDPC 8/9"},{"nine-tenths","LDPC 9/10"}};
            if(settings.profile.ldpc_frame_bits!=64800&&settings.profile.channel!=fast::Channel::ssb)
                f(F::fast_coding).options.resize(3);
            if(settings.profile.channel==fast::Channel::wire&&!settings.profile.acoustic_ofdm&&
               settings.profile.ldpc_frame_bits==64800) {
                auto& options=f(F::fast_coding).options;
                options.insert(options.begin()+4,{"five-sixths","LDPC 5/6"});
                if(settings.profile.extended_line_blocks&&settings.profile.constellation>=4096)
                    options.insert(options.begin()+5,{"six-sevenths","LDPC 6/7"});
            }
            if(fast::small_ldpc_frame(settings.profile.ldpc_frame_bits)&&!settings.profile.acoustic_ofdm)
                f(F::fast_constellation).options={{"4","4-QAM"}};
            f(F::fast_depth).options={{"1","1 LDPC block"},{"2","2 LDPC blocks"},{"4","4 LDPC blocks"},{"8","8 LDPC blocks"},{"16","16 LDPC blocks"}};
            if(fast::uses_short_acoustic_waveform(settings.profile)) {
                f(F::fast_depth).options.clear();
                for(unsigned depth=1;depth<=16;++depth)
                    f(F::fast_depth).options.push_back({std::to_string(depth),std::to_string(depth)+" LDPC block"+(depth==1?"":"s")});
            }
            f(F::fast_fec).options={{"sparse",fast::small_ldpc_frame(settings.profile.ldpc_frame_bits)?
                "RS · "+std::to_string(2*fast::capacity_parity_symbols(settings.profile))+" parity bytes":
                "RS · approximately 0.3%"}};
        }
        const auto channel=settings.profile.channel;
        if(channel==fast::Channel::wire) {
            const auto& profile=settings.profile;
            const bool active_apsk=fast::uses_cable_apsk(profile);
            const auto active_id=active_apsk?configured_cable_apsk_id(profile):std::string{};
            bool apsk_enabled=developer_mode&&settings.expected_snr_db&&settings.receiver_assumptions&&
                *settings.expected_snr_db>=fast::cable_apsk_minimum_snr_db;
            if(apsk_enabled)try {
                const auto candidate=configured_profile(fast::cable_apsk_profile());
                fast::validate_receiver_assumptions(candidate,*settings.receiver_assumptions);
                fast::validate_fast_expected_snr(candidate,*settings.expected_snr_db,*settings.receiver_assumptions);
            } catch(const Error&) {
                apsk_enabled=false;
            }
            if(developer_mode||active_id==cable_apsk_id)
                f(F::fast_constellation).options.push_back({cable_apsk_id,"24-bit APSK · LDPC 5/6 · 70 dB cable",apsk_enabled});
            if(active_apsk) {
                const auto rate=std::string(fast::code_rate_name(profile.code_rate));
                const auto depth=std::to_string(profile.interleave_depth);
                if(active_id!=cable_apsk_id)
                    f(F::fast_constellation).options.push_back({active_id,cable_apsk_label(profile)+" · LDPC "+rate,false});
                f(F::fast_coding).options={{coding_id(profile.code_rate),"LDPC "+rate+" · fixed for APSK"}};
                f(F::fast_depth).options={{depth,depth+" LDPC blocks · fixed for APSK"}};
            }
        }
        for(const auto& mode:fast::fsk_modes(channel)) {
            const bool wide=mode.id==fast::fsk::parallel::constellation_id;
            auto label=std::to_string(mode.tones)+"-FSK · "+number(mode.spacing_hz,2)+
                " Hz spacing · "+number(mode.symbol_rate,wide?3:2)+" symbols/s";
            bool enabled=true;
            const auto assumptions=settings.receiver_assumptions.value_or(fast::ChannelAssumptions{});
            try {
                // Enable the alphabet independently of the current OFDM policy.
                const auto candidate=fsk_constellation_profile(mode.id,fast::OfdmPolicy::automatic);
                fast::validate_receiver_assumptions(candidate,assumptions);
                if(settings.expected_snr_db)
                    fast::validate_fast_expected_snr(candidate,*settings.expected_snr_db,assumptions);
            } catch(const Error&) {
                enabled=false;
                label+=" · Unsupported channel settings";
            }
            f(F::fast_constellation).options.push_back({std::string(mode.id),std::move(label),enabled});
        }
    }
    void sync_profile_fields() {
        sync_coding_options();
        f(F::fast_depth).selected=std::to_string(settings.profile.interleave_depth);
        if(settings.profile.modulation==fast::ModulationFamily::fsk) {
            const auto modes=fast::fsk_modes(settings.profile.channel);
            const auto mode=std::find_if(modes.begin(),modes.end(),[&](const auto& candidate) {
                return candidate.tones==settings.profile.fsk_tones&&candidate.spacing_hz==settings.profile.fsk_spacing_hz&&
                    candidate.symbol_rate==settings.profile.symbol_rate;
            });
            f(F::fast_constellation).selected=mode==modes.end()?std::string{}:std::string(mode->id);
        } else f(F::fast_constellation).selected=fast::uses_cable_apsk(settings.profile)?
            configured_cable_apsk_id(settings.profile):std::to_string(settings.profile.constellation);
        f(F::fast_coding).selected=coding_id(settings.profile.code_rate);
        f(F::fast_fec).selected="sparse";
    }
    const fast::SnrPreset& resolved_preset(fast::Channel channel,fast::OfdmPolicy policy) {
        const auto key=std::pair{channel,policy};const auto found=resolved_presets.find(key);
        if(found!=resolved_presets.end())return found->second;
        const auto snr=fast::default_expected_snr(channel);
        auto preset=settings.receiver_assumptions?
            fast::resolve_snr_preset(channel,snr,*settings.receiver_assumptions,policy):
            fast::resolve_snr_preset(channel,snr,policy);
        return resolved_presets.emplace(key,std::move(preset)).first->second;
    }
    fast::Profile configured_profile(fast::Profile candidate) const {
        candidate.line_code=f(F::fast_line_code).selected=="arbitrary"?fast::LineCode::arbitrary:fast::LineCode::automatic;
        candidate.differential_encoding=f(F::fast_differential).selected=="enabled"?
            fast::DifferentialEncoding::enabled:fast::DifferentialEncoding::automatic;
        candidate.timing_marker=f(F::fast_timing_marker).selected=="sync_words"?fast::TimingMarker::sync_words:fast::TimingMarker::automatic;
        candidate.terminator_marker=f(F::fast_terminator_marker).selected=="noise"?fast::EndpointMarker::noise:fast::EndpointMarker::symbols;
        candidate.preamble_marker=f(F::fast_preamble_marker).selected=="noise"?fast::EndpointMarker::noise:fast::EndpointMarker::symbols;
        candidate=fast::normalize_ssb_frame_size(std::move(candidate));
        candidate=fast::normalize_dense_cable_burst(std::move(candidate));
        const auto assumptions=settings.receiver_assumptions.value_or(fast::ChannelAssumptions{});
        candidate.ofdm_interleaved=candidate.ofdm_interleaved&&fast::supports_ofdm_interleaving(candidate);
        candidate.ofdm_long_delay=candidate.ofdm_long_delay&&fast::supports_ofdm_long_delay(candidate);
        candidate=fast::normalize_acoustic_repair(std::move(candidate));
        candidate.extended_training=f(F::fast_sim_selective).selected!="off"||
            fast::requires_extended_training(assumptions);
        return candidate;
    }
    void validate_expected(const fast::Profile& candidate,std::optional<double> snr,
                           const fast::ChannelAssumptions& assumptions) const {
        if(snr)fast::validate_fast_expected_snr(candidate,*snr,assumptions);
    }
    void commit_profile(fast::Profile candidate,std::optional<double> snr,bool check_assumptions) {
        candidate=configured_profile(std::move(candidate));
        const auto assumptions=settings.receiver_assumptions.value_or(fast::ChannelAssumptions{});
        fast::validate(candidate);
        validate_expected(candidate,snr,assumptions);
        if(check_assumptions)
            fast::validate_receiver_assumptions(candidate,assumptions);
        settings.profile=std::move(candidate);
    }
    void commit_profile(fast::Profile candidate,bool check_assumptions=true) {
        commit_profile(std::move(candidate),settings.expected_snr_db,check_assumptions);
    }
    const fast::SnrPreset& resolved_expected(fast::Channel channel,fast::OfdmPolicy policy,
                                            const std::string& id) {
        const auto choices=generous_choices(channel);
        const auto row=std::ranges::find(choices,std::string_view(id),&GenerousChoice::id);
        if(id!=generous_baseline&&row==choices.end())return resolved_preset(channel,policy);
        const auto [found,inserted]=generous_presets.try_emplace({id,policy});
        auto& resolution=found->second;
        if(inserted)try {
            if(!settings.receiver_assumptions)throw Error("Select valid receiver channel assumptions");
            auto tested=[&] {
                try {return resolved_preset(channel,policy);}
                catch(const Error&) {
                    if(policy==fast::OfdmPolicy::automatic)throw;
                    return resolved_preset(channel,fast::OfdmPolicy::automatic);
                }
            }();
            tested.profile=configured_profile(std::move(tested.profile));
            const auto snr=row==choices.end()?tested.expected_snr_db:static_cast<double>(row->snr_db);
            const auto loss=row==choices.end()?0U:fast::generous_additional_loss(channel,snr);
            resolution.preset=fast::resolve_generous_snr_preset(tested,snr,loss,*settings.receiver_assumptions,policy,
                id==generous_baseline);
        }catch(const Error& error) {
            resolution.error=error.what();
        }
        if(!resolution.preset)throw Error(resolution.error);
        return *resolution.preset;
    }
    void apply_expected(const fast::SnrPreset& preset) {
        const auto snr=preset.expected_snr_db;
        const auto budget=preset.generous;
        commit_profile(preset.profile,snr,true);
        settings.expected_snr_db=snr;
        expected_budget=budget;
    }
    void sync_expected_options() {
        const auto channel=settings.profile.channel;
        const auto reference=bandwidth_khz(fast::expected_snr_reference_band(channel).bandwidth_hz());
        const auto tested=number(fast::default_expected_snr(channel),0);
        const auto label=[&](const std::string& name,const std::string& snr) {
            return "Auto: "+name+" "+snr+"dB SNR "+reference+"kHz bw";
        };
        auto& field=f(F::fast_expected_snr);
        field.options={{"manual","Manual"},{tested,label("Tested",tested)}};
        const auto add=[&](std::string id,std::string text) {
            bool admitted=true;
            try {(void)resolved_expected(channel,ofdm_policy(),id);}
            catch(const Error&) {admitted=false;}
            field.options.push_back({std::move(id),std::move(text),admitted});
        };
        add(std::string(generous_baseline),label("Baseline Generous",tested));
        for(const auto& choice:generous_choices(channel)) {
            const auto loss=fast::generous_additional_loss(channel,choice.snr_db);
            std::string name="Generous -";
            if(loss<10)name+='0';
            name+=std::to_string(loss)+"%bw";
            add(std::string(choice.id),label(name,std::to_string(choice.snr_db)));
        }
    }
    fast::Profile automatic_profile() {
        return resolved_preset(settings.profile.channel,ofdm_policy()).profile;
    }
    fast::Profile manual_auto_profile() {
        const auto order=settings.profile.constellation;
        if(settings.profile.modulation==fast::ModulationFamily::qam&&(order==4||order==16)&&
           settings.receiver_assumptions) {
            if(const auto spread=fast::spread_qam_profile(settings.profile.channel,*settings.receiver_assumptions,order))
                return *spread;
        }
        return fast::apply_symbol_rate_option(settings.profile,"auto");
    }
    void sync_rate_options() {
        auto& rate=f(F::fast_symbol_rate);rate.options.clear();
        for(const auto& option:fast::symbol_rate_options(settings.profile))
            rate.options.push_back({option.id,option.label});
        // Manual QPSK may have a declared spread-specific Auto rate. Keep its
        // label tied to that admitted waveform, with explicit IDs as actual timing.
        const auto timing=manual_waveform?manual_auto_profile():settings.profile;
        for(const auto& option:fast::symbol_rate_options(timing))if(option.id=="auto")
            for(auto& existing:rate.options)if(existing.id=="auto")existing.label=option.label;
    }
    void make_manual() {
        preset_error.clear();
        manual_waveform=true;
        f(F::fast_symbol_rate).selected=fast::symbol_rate_option_id(settings.profile);
    }
    void set_profile(fast::Channel channel) {
        remember_audio();
        manual_ofdm_profile.reset();
        manual_waveform=false;
        if(selected_channel) {
            auto& saved=declarations[*selected_channel];
            for(std::size_t i=0;i<declaration_choices.size();++i)
                saved.choices[i]=f(declaration_choices[i]).selected;
            for(std::size_t i=0;i<declaration_numbers.size();++i)
                saved.numbers[i]=f(declaration_numbers[i]).text;
        }
        const bool ssb=channel==fast::Channel::ssb;
        const bool fm=channel==fast::Channel::fm;
        const bool radio=ssb||fm;
        const bool wired=channel==fast::Channel::wire;
        const bool acoustic=channel==fast::Channel::acoustic||channel==fast::Channel::acoustic_short;
        auto& spread=f(F::fast_sim_spread);
        spread.options.clear();
        for(const auto& preset:fast_spread_presets()) {
            if(wired&&preset.id!="none")continue;
            if(fm&&preset.id!="none"&&preset.id!="hf-best")continue;
            spread.options.push_back({std::string(preset.id),std::string(preset.name)});
        }
        const auto default_spread=acoustic?tuning::fast_acoustic_worst_spread.id:radio?"hf-best":"none";
        const auto default_expected=wired?"generous:50":radio?"generous:30":"generous:10";
        const DeclarationDraft initial{{"crystal",radio?"ic-7100":"crystal",
            std::string(default_spread),"off"},{"1",ssb?"54000000":fm?"450000000":"0"}};
        const auto& draft=declarations.try_emplace(channel,initial).first->second;
        for(std::size_t i=0;i<declaration_choices.size();++i)
            if(!station_fields.contains(declaration_choices[i]))
                f(declaration_choices[i]).selected=draft.choices[i];
        if(std::ranges::find(spread.options,spread.selected,&ui::Option::id)==spread.options.end())
            spread.selected=default_spread;
        for(std::size_t i=0;i<declaration_numbers.size();++i)
            if(!station_fields.contains(declaration_numbers[i]))
                f(declaration_numbers[i]).text=draft.numbers[i];
        selected_channel=channel;
        const auto snr=fast::default_expected_snr(channel);
        settings.expected_snr_db=snr;
        expected_budget.reset();
        // Profile selection and receiver declarations change independently of
        // whether the current mode injects those effects into a test.
        read_declaration();
        auto& expected=f(F::fast_expected_snr);
        expected.selected=default_expected;
        try {apply_expected(resolved_expected(channel,ofdm_policy(),expected.selected));}
        catch(const Error&) {
            // A saved declaration or OFDM override can rule out this default.
            expected.selected=number(snr,0);
            try {commit_profile(resolved_preset(channel,ofdm_policy()).profile,false);}
            catch(const Error& error) {
                preset_error=error.what();
                commit_profile(fast::resolve_snr_preset(channel,snr).profile,false);
            }
        }
        sync_expected_options();
        f(F::fast_symbol_rate).selected="auto";
        const auto saved=profile_audio.find(channel);
        const AudioDraft initial_audio{audio::ChannelMode::left_mono,"100"};
        const auto& audio_draft=saved==profile_audio.end()?initial_audio:saved->second;
        if(!station_fields.contains(F::fast_mono))settings.channel_mode=audio_draft.mode;
        f(F::fast_volume).selected=audio_draft.volume;
        settings.transmit_gain=audio_controls::volume_gain(audio_draft.volume);
        settings.mono=settings.channel_mode!=audio::ChannelMode::stereo;
        f(F::fast_mono).checked=settings.mono;
        f(F::fast_mono).selected=settings.channel_mode==audio::ChannelMode::left_mono?"left":
            settings.channel_mode==audio::ChannelMode::right_mono?"right":"stereo";
        sync_profile_fields();sync_rate_options();revalidate_channel_settings();
    }
    std::string_view edit_blocker() const {
        if(closing)return "Fast Modem is closing.";
        if(suite&&!selecting_suite_case)return "Wait for the test suite to finish or cancel it.";
        if(key_loading)return "Wait for the key to load.";
        if(loopback_preflighting)return "Wait for the loopback check to finish or cancel it.";
        if(clock_worker.joinable())return "Wait for the clock check or adjustment to finish.";
        // The worker can release audio between UI polls. Keep controls locked
        // until the cancelled loopback's terminal result has been observed.
        if(stopping_loopback)return "Wait for the loopback test to stop.";
        if(transmit_command(pending_start))return "A transmission is already queued for audio.";
        if(session.poll().transmitting)return "Wait for the current transmission to finish or cancel it.";
        return {};
    }
    bool editable() const {return edit_blocker().empty();}
    bool active_noise() const {return snapshot.active&&snapshot.transmitting&&snapshot.noise;}
    bool noise_requested() const {return pending_start==C::fast_transmit_noise||active_noise();}
    bool live_audio_mode() const {return f(F::fast_simulation).selected!="simulation";}
    bool incompatible_if() const {
        return satellite_if&&(settings.profile.channel!=fast::Channel::ssb||
               settings.profile.sample_rate!=48000||(developer_mode&&settings.mark_tape));
    }
    bool radio_waiting() const {return (radio_audio&&radio_audio->empty())||incompatible_if();}
    bool receiver_ready() const {return declaration_error.empty()&&settings.receiver_assumptions.has_value();}
    bool key_ready() const {
        if(f(F::fast_encryption).selected=="private")return settings.key.has_value();
        if(f(F::fast_encryption).selected=="amateur_auth")return settings.amateur_key.has_value();
        return true;
    }
    bool authenticated_receiver_ready() const {
        const auto& security=f(F::fast_encryption).selected;
        return (security=="private"&&settings.key.has_value())||
            (security=="amateur_auth"&&settings.amateur_key.has_value());
    }
    bool unauthenticated_receive_time_ready() const {
        return shellcode_mode&&f(F::fast_encryption).selected=="amateur_zeros";
    }
    bool receive_time_request_allowed() const {
#ifdef _WIN32
        // Windows shared playback cannot provide the dated waveform origin
        // required by a clock-correcting loopback.
        if(f(F::fast_simulation).selected=="loopback"&&
           f(F::fast_device).selected==exclusive_input_shared_output)return false;
#endif
        return developer_mode&&selected&&!closing&&!suite&&!simulation_only&&live_audio_mode()&&!radio_waiting()&&
            receiver_ready()&&(authenticated_receiver_ready()||unauthenticated_receive_time_ready())&&
            tape_time_valid&&!settings.receive_epoch;
    }
    bool receive_time_route_ready() const {
#ifdef _WIN32
        return settings.exclusive&&audio::exclusive_supported();
#else
        return true;
#endif
    }
    bool receive_time_eligible() const {
        return receive_time_request_allowed()&&receive_time_route_ready();
    }
    bool attachment_permitted() const {
        return f(F::fast_encryption).selected!="amateur_zeros"||
            (shellcode_mode&&fast::public_audio_transfer_profile(settings.profile.channel));
    }
    std::string_view source_requirement(bool noise=false) const {
        if(!key_ready())return f(F::fast_encryption).selected=="private"?
            "Load a private key before transmitting.":"Load an amateur signing key before transmitting.";
        if(f(F::fast_encryption).selected=="amateur_auth"&&!settings.amateur_key->can_sign())
            return "The loaded key can only verify signatures. Select a signing key.";
        if(!noise) {
            const bool text=f(F::fast_source).selected=="text";
            if(f(text?F::fast_text:F::fast_file).text.empty())
                return text?"Enter a message on the Console.":"Choose a file on the Console.";
        }
        return {};
    }
    bool source_ready() const {return source_requirement().empty();}
    std::uint64_t attachment_encoded_upper_bound() const {
        if(!file_size||*file_size>settings.quota_bytes)throw Error("Fast source size is unavailable or exceeds its quota");
        const auto prefix=fast::attachment::prefix(fast::attachment::filename_from_path(path_from_text(f(F::fast_file).text)));
        return fast::xz_size_bound(*file_size+prefix.size());
    }
    const HistoryEntry* selected_file_entry() const {
        const auto id=!f(F::fast_files).selected.empty()?f(F::fast_files).selected:f(F::fast_history).selected;
        const auto found=std::ranges::find(history,id,&HistoryEntry::id);
        if(found==history.end()||!found->file()||!found->file()->is_attachment())return nullptr;
        return &*found;
    }
    std::shared_ptr<const fast::ReceivedFile> selected_signal() const {
        const auto found=std::find_if(history.begin(),history.end(),[&](const auto& entry){return entry.id==f(F::fast_history).selected;});
        return found==history.end()?nullptr:found->snapshot.file;
    }
    std::optional<std::string_view> transmit_blocker(C command) const {
        const bool test_suite=!suite_scope(command).empty();
        if(!transmit_command(command)&&!test_suite)return std::nullopt;
        if(closing)return "Fast Modem is closing.";
        const bool noise=command==C::fast_transmit_noise;
        // Stop noise remains a cancellation action even if the live route has changed.
        if(noise&&noise_requested()) {
            if((active_noise()&&snapshot.finishing_noise)||!enabled(C::fast_cancel))
                return "Noise transmission is finishing.";
            return "";
        }
        if(live_audio_mode()) {
            if(!radio_can_play)return radio_audio&&radio_audio->empty()?
                "Waiting for radio audio. Check the transceiver connection.":
                "The radio is receive only. Select a USB data uplink.";
            if(incompatible_if())return "Satellite WideIF requires IC-7100 SSB at 48 kHz with Mark tape off.";
            if(satellite_if&&f(F::fast_simulation).selected=="loopback")
                return "Live loopback is unavailable with satellite WideIF. Select Live audio.";
        } else if(noise)return simulation_only?"Transmit noise is unavailable in a simulation-only session.":
            "Transmit noise requires Live audio or Live loopback test.";
        if(const auto reason=edit_blocker();!reason.empty())return reason;
        if(test_suite) {
            if(!selected)return "Select Fast Modem to run the test suite.";
            if(!pending.empty())return "Finish the open dialog before starting a test suite.";
            return source_requirement();
        }
        if(const auto reason=source_requirement(noise);!reason.empty())return reason;
        if(!receiver_ready()) {
            if(!declaration_error.empty())return declaration_error;
            return "Select receiver channel assumptions.";
        }
        if(!simulation_validation_error.empty())return simulation_validation_error;
        if(!noise&&f(F::fast_source).selected!="text"&&!attachment_permitted())
            return "Select authenticated security to send a file with this profile.";
        return "";
    }
    bool enabled(C command) const {
        if(const auto reason=transmit_blocker(command))return reason->empty();
        if(closing)return false;
        if(radio_waiting()&&(command==C::fast_listen||
           (command==C::fast_generate_key&&f(F::fast_encryption).selected=="private")))return false;
        const bool edit=editable();
        switch(command) {
        case C::fast_cancel: {
            const auto current=session.poll();
            if(suite)return !suite->cancelled;
            if(clock_armed||clock_probe_running||clock_set_running)return true;
            return transmit_command(pending_start)||
                (current.active&&current.transmitting&&!stopping_loopback&&!current.force_stopping_noise);
        }
        case C::fast_save: {
            const auto entry=selected_file_entry();return !suite&&entry&&entry->file()->save_allowed(shellcode_mode)&&!key_loading;
        }
        case C::fast_copy_signal:case C::fast_paste_signal: {
            const auto file=selected_signal();return file&&file->clipboard_allowed(command==C::fast_copy_signal&&shellcode_mode)&&
                (command!=C::fast_paste_signal||edit);
        }
        case C::fast_clear_received:return !suite;
        case C::fast_toggle_qr_expanded:return true;
        case C::fast_source_action:case C::fast_use_text:case C::fast_choose_file:return edit;
        case C::fast_listen:return !suite&&!clock_set_running&&live_audio_mode()&&edit&&key_ready()&&receiver_ready()&&tape_time_valid&&
            pending_start==C::none&&!session.active();
        case C::fast_open_key:case C::fast_generate_key:return edit&&f(F::fast_encryption).selected!="amateur_zeros";
        default:return false;
        }
    }
    void update_qr() {
        const auto text=f(F::fast_source).selected=="text"?f(F::fast_text).text:std::string{};
        const auto brightness=f(F::fast_qr_brightness).selected;
        if(text==qr_text&&brightness==qr_brightness)return;
        qr_text=text;qr_brightness=brightness;qr_error.clear();std::optional<QrCode> code;
        try {if(!text.empty())code=encode_qr(text);}catch(const Error& error){qr_error=error.what();}
        const auto mode=brightness=="normal"?plots::QrBrightness::normal:brightness=="dim"?plots::QrBrightness::dim:
            brightness=="off"?plots::QrBrightness::off:plots::QrBrightness::dark;
        qr=plots::PlotSnapshot::qr(std::move(code),mode);++qr_revision;
    }
    std::string signal_status_label(const fast::Snapshot& capture) const {
        auto label=(capture.simulated?std::string("SIMULATED · "):std::string())+transfer_stage(capture);
        if(!capture.loopback_test||capture.complete)
            label+=" · "+std::to_string(capture.source_bytes)+" bytes";
        if(capture.active&&!capture.transmitting)label+=" · "+std::to_string(capture.intervals)+" intervals";
        if(!capture.active&&!capture.complete&&!capture.cancelled&&!capture.error.empty()) {
            constexpr std::size_t error_limit=512;
            label+=" · "+received_row_text(std::string_view(capture.error).substr(0,error_limit));
            if(capture.error.size()>error_limit)label+="…";
        }
        if(const auto gain=loopback_gain_label(capture);!gain.empty())label+=" · "+gain;
        return label;
    }
    std::string signal_payload_label(const fast::Snapshot& capture,bool for_suite=false) const {
        if(capture.file) {
            const auto& file=*capture.file;
            if(file.is_attachment())return "Received file: "+received_row_text(file.filename());
            else if(file.size()<=fast::text_byte_limit&&(!for_suite||file.clipboard_allowed(false)))
                return "Received text: "+received_signal_preview(file.bytes(),file.authenticated(),!for_suite&&shellcode_mode);
        }
        return {};
    }
    std::string signal_label(const fast::Snapshot& capture,bool for_suite=false) const {
        auto label=signal_status_label(capture);
        const auto payload=signal_payload_label(capture,for_suite);
        if(!payload.empty())label+=" · "+payload;
        return label;
    }
    void refresh_history() {
        auto& signals=f(F::fast_history);auto& files=f(F::fast_files);
        signals.records.clear();files.records.clear();
        for(const auto& entry:history) {
            if(const auto& file=entry.file();file&&file->is_attachment()) {
                auto label=(entry.sent_file?"Sent":"Received")+std::string(" · ")+std::to_string(file->size())+
                    " bytes · Filename: "+received_row_text(file->filename());
                files.records.push_back({entry.id,{{std::move(label),5,1,-8,26,12}},true,true});
            }
            if(entry.sent_file)continue;
            const auto& capture=entry.snapshot;
            auto status=signal_status_label(capture);
            auto payload=signal_payload_label(capture);
            std::vector<ui::RecordCell> cells;
            const bool has_payload=!payload.empty();
            cells.push_back({std::move(status),5,1,-8,has_payload?38:ui::fast_signal_row_height-2,12,
                ui::TextTone::normal,false,true});
            if(has_payload)cells.push_back({std::move(payload),5,40,-8,30,12,ui::TextTone::normal,false,true});
            signals.records.push_back({entry.id,std::move(cells),true,
                capture.file&&!capture.file->is_attachment()&&capture.file->size()<=fast::text_byte_limit});
        }
    }
    void trim_history() {
        std::map<const fast::ReceivedFile*,std::size_t> references;
        std::uint64_t retained=0;
        for(const auto& entry:history) {
            if(const auto& file=entry.file();file&&references[file.get()]++==0)retained+=file->size();
        }
        while(history.size()>64||retained>settings.quota_bytes) {
            if(const auto& file=history.front().file();file&&--references.at(file.get())==0)retained-=file->size();
            const auto& id=history.front().id;
            if(f(F::fast_files).selected==id)f(F::fast_files).selected.clear();
            if(f(F::fast_history).selected==id)f(F::fast_history).selected.clear();
            history.erase(history.begin());
        }
        refresh_history();
    }
    void record_snapshot(const fast::Snapshot& capture,std::string& row_id,bool local_transmit) {
        if(capture.loopback_test) {
            // Only terminal outcomes get a row. Incomplete tests may have no
            // acquisition at all, but still explain why no source is available.
            if(capture.active||capture.cancelled)return;
            if(capture.complete&&(!capture.physical_complete||!capture.file))return;
        } else {
            // Session clears its active TX flag on teardown; keep local
            // direction through that terminal update.
            if((local_transmit||capture.transmitting||(capture.diagnostics&&capture.diagnostics->transmitting))&&
               !capture.simulated)return;
        }
        const bool observed=capture.loopback_test||capture.intervals||
            (capture.diagnostics&&capture.diagnostics->acquired);
        if(row_id.empty()&&!observed&&!capture.file)return;
        if(row_id.empty()) {
            row_id=std::to_string(++history_id);history.push_back({row_id,{},{}});
            f(F::fast_history).selected=row_id;
        }
        const auto found=std::ranges::find(history,row_id,&HistoryEntry::id);
        if(found==history.end())return;
        found->snapshot=capture;
        found->snapshot.sent_file.reset();
        if(capture.loopback_test&&!capture.complete) {
            found->snapshot.file.reset();
            f(F::fast_files).selected.clear();
        }
        if(found->snapshot.file) {
            if(capture.file->is_attachment())f(F::fast_files).selected=row_id;
            f(F::fast_history).selected=row_id;
        }
        trim_history();
    }
    void observe_snapshot(const fast::Snapshot& next) {
        bool restore_failed=false;
        if(!next.active&&playback_lease) {
            restore_failed=!playback_lease->restore();
            playback_lease.reset();
        }
        if(plots.update(next.diagnostics,next.active))++revision;
        update_noise_label(next);
        if(next.revision==snapshot.revision&&!restore_failed)return;
        // A live virtual receiver contributes one metadata outcome at the
        // session's terminal transition. Synthetic loopbacks and test streams
        // are deliberately excluded; there is no traffic-derived history.
        if(snapshot.active&&!next.active&&!snapshot.transmitting&&!next.transmitting&&
           receive_virtual_endpoint&&!next.simulated&&!next.loopback_test) {
            using namespace datapump::virtual_radio;
            const auto outcome=next.cancelled?Outcome::cancelled:
                (!next.error.empty()?Outcome::rx_failed:
                 (next.complete&&next.physical_complete?Outcome::received:Outcome::incomplete));
            record(receive_virtual_endpoint,{.modem=Modem::fast,.outcome=outcome,
                .bits=outcome==Outcome::received?next.source_bytes*8:0,
                .backend=next.receiver_backend.empty()?Backend::unknown:Backend::cpu});
            receive_virtual_endpoint.reset();
        }
        const bool ended_send=(submitted_text_playback||submitted_virtual_endpoint)&&snapshot.active&&!next.active;
        const bool text_played=ended_send&&submitted_text_playback&&next.playback_complete;
        if(ended_send&&submitted_virtual_endpoint) {
            namespace vr=datapump::virtual_radio;
            const auto outcome=next.playback_complete?vr::Outcome::played:
                next.cancelled?vr::Outcome::cancelled:vr::Outcome::tx_failed;
            vr::record(submitted_virtual_endpoint,{vr::Modem::fast,outcome,
                submitted_source_bits,vr::Backend::cpu});
        }
        if(text_played&&f(F::fast_text).text==submitted_text) {
            f(F::fast_text).text.clear();
            ++f(F::fast_text).text_history_revision;
            ++f(F::fast_text).text_cursor_end_revision;
            received_draft=false;
            invalidate_estimates();
        }
        if(ended_send) {
            submitted_source_bits=0;
            submitted_text_playback=false;
            submitted_text.clear();
            submitted_virtual_endpoint.reset();
        }
        if(show_transmit_tape_time&&next.waveform_epoch) {
            const auto displayed=format_tape_time(*next.waveform_epoch);
            if(!displayed.empty())f(F::fast_epoch).text=displayed;
            tape_time_valid=true;settings.receive_epoch.reset();
            show_transmit_tape_time=false;
        } else if(developer_mode&&settings.mark_tape&&next.marked_tape_epoch&&tape_time_valid&&!settings.receive_epoch) {
            const auto displayed=format_tape_time(*next.marked_tape_epoch);
            if(!displayed.empty())f(F::fast_epoch).text=displayed;
        }
        const auto& message=next.error.empty()||next.cancelled?next.status:next.error;
        if(next.status!=snapshot.status||next.error!=snapshot.error||next.active!=snapshot.active) {
            status_message=message;
            if(!next.error.empty()&&!next.cancelled&&current_transmitting&&settings.exclusive&&!radio_audio&&
               f(F::fast_device).selected=="default"&&
               (message.find("cannot open Exclusive System default output")!=std::string::npos||
                (!next.loopback_test&&message.find("cannot open the Windows default device in exclusive mode")!=std::string::npos)))
                status_message="Close other playback or choose Shared TX in Audio device. "+message;
        }
        if(next.loopback_test&&!next.active) {
            last_loopback_status=message;
            last_loopback_snr=loopback_signal_snr(next);
            stopping_loopback=false;
        }
        if(!next.loopback_test&&!next.active&&!next.error.empty())
            retry_after=std::chrono::steady_clock::now()+std::chrono::seconds(2);
        if(restore_failed)status_message+=" · Check IC-7100 PCM level. Mixer restoration failed.";
        const bool sent=!next.active&&!next.cancelled&&next.sent_file&&
            (snapshot.active||next.sent_file!=snapshot.sent_file);
        snapshot=next;
        record_snapshot(snapshot,current_history,current_transmitting);
        if(sent) {
            auto id=std::to_string(++history_id);
            f(F::fast_files).selected=id;
            history.push_back({std::move(id),{},next.sent_file});
            trim_history();
        }
        ++revision;
    }
    void update_noise_label(const fast::Snapshot& next) {
        const bool active=next.active&&next.transmitting&&next.noise;
        if(!active) {
            if(displayed_noise_transmitted_bits) {
                displayed_noise_transmitted_bits=0;
                ++revision;
            }
            next_noise_label_refresh={};
            return;
        }
        const auto now=std::chrono::steady_clock::now();
        const bool phase_changed=next.noise_first_block_complete!=snapshot.noise_first_block_complete||
            next.finishing_noise!=snapshot.finishing_noise;
        if(phase_changed||now>=next_noise_label_refresh) {
            const auto changed=displayed_noise_transmitted_bits!=next.noise_transmitted_bits;
            displayed_noise_transmitted_bits=next.noise_transmitted_bits;
            next_noise_label_refresh=now+std::chrono::milliseconds(500);
            if(changed)++revision;
        }
    }
    std::optional<double> suite_noise_snr() const {
        if((!suite&&!suite_preview)||!f(F::fast_suite_noise).checked||f(F::fast_simulation).selected=="live"||
           f(F::fast_expected_snr).selected=="manual")return {};
        return expected_budget?expected_budget->declared_snr_db:fast::default_expected_snr(settings.profile.channel);
    }
    std::string effective_audio_device() const {
        if(radio_audio)return *radio_audio;
        const auto& device=f(F::fast_device);
        if(settings.exclusive&&device.selected==exclusive_input_shared_output)return "default";
        return device.selected;
    }
    void refresh_audio_device_options() {
        auto& device=f(F::fast_device);
        ui::FieldState available;
        audio_controls::set_device_options(available,audio_devices);
        if(settings.exclusive) {
            device.options={{"default",audio::default_device_description()},
                {std::string(exclusive_input_shared_output),"Shared TX · Exclusive RX"}};
            for(const auto& option:available.options)
                if(exclusive_hardware_device(option.id))device.options.push_back(option);
            // Keep a disconnected device visible so a re-enumeration cannot
            // silently redirect an explicitly selected hardware route.
            if(std::ranges::find(device.options,device.selected,&ui::Option::id)==device.options.end())
                device.options.push_back({device.selected,device.selected+" · unavailable",false});
        } else {
            device.options=std::move(available.options);
            if(!device.selected.empty()&&
               std::ranges::find(device.options,device.selected,&ui::Option::id)==device.options.end())
                device.options.push_back({device.selected,device.selected});
        }
    }
    void set_audio_device(std::string id) {
        auto& device=f(F::fast_device);
        device.text=id;
        device.selected=std::move(id);
        if(!device.selected.empty()&&std::ranges::find(device.options,device.selected,&ui::Option::id)==device.options.end())
            device.options.push_back({device.selected,device.selected});
    }
    bool set_exclusive(bool value) {
        if(settings.exclusive==value)return false;
        if(value) {
            shared_audio_device=f(F::fast_device).selected;
            const auto& selected=f(F::fast_device).selected;
            const bool available=exclusive_hardware_device(selected)&&
                std::ranges::find(audio_devices,selected,&audio::Device::id)!=audio_devices.end();
            set_audio_device(available?selected:"default");
        } else set_audio_device(std::exchange(shared_audio_device,{}));
        settings.exclusive=value;
        refresh_audio_device_options();
        f(F::fast_exclusive).checked=value;
        return true;
    }
    fast::Settings effective_settings(bool include_simulation) const {
        if(!include_simulation&&radio_waiting())throw Error("Waiting for radio audio");
        if(!receiver_ready())throw Error(declaration_error.empty()?"Select receiver channel assumptions":declaration_error);
        const auto assumptions=settings.receiver_assumptions.value_or(fast::ChannelAssumptions{});
        validate_expected(settings.profile,settings.expected_snr_db,assumptions);
        fast::validate_receiver_assumptions(settings.profile,assumptions);
        auto effective=settings;effective.device=effective_audio_device();effective.shellcode_mode=shellcode_mode;
        if(radio_audio&&!include_simulation) {
            // Feed both IC-7100 USB outputs. Stereo capture uses the first input.
            effective.mono=false;
            effective.channel_mode=audio::ChannelMode::stereo;
        }
        effective.shared_playback=settings.exclusive&&!radio_audio&&
            f(F::fast_device).selected==exclusive_input_shared_output;
        effective.receive_time=clock_armed;
        effective.mark_tape=developer_mode&&settings.mark_tape;
        effective.simulation=include_simulation?std::optional<fast::SimulationSettings>(simulation_settings):std::nullopt;
        if(effective.simulation) {
            if(!simulation_validation_error.empty())throw Error(simulation_validation_error);
            effective.simulation->expected_noise_snr_db=suite_noise_snr();
        }
        if(f(F::fast_simulation).selected!="live")effective.receive_epoch.reset();
        if(f(F::fast_encryption).selected!="private") {
            effective.key.reset();
            effective.private_signing_key.reset();
        }
        if(f(F::fast_encryption).selected!="amateur_auth")effective.amateur_key.reset();
        return effective;
    }
    PendingLoopback loopback_request(bool noise=false) const {
        if(!simulation_validation_error.empty())throw Error(simulation_validation_error);
        auto effective=effective_settings(false);
        auto effects=simulation_settings;
        effects.expected_noise_snr_db=suite_noise_snr();
        const auto effects_assumptions=fast::channel_assumptions(effects);
        const auto declared_assumptions=settings.receiver_assumptions.value_or(fast::ChannelAssumptions{});
        if(fast::requires_extended_training(effects_assumptions)||
           fast::requires_extended_training(declared_assumptions))
            effective.profile.extended_training=true;
        fast::validate(effective.profile,effects,fast::ChannelPurpose::live_playback);
        if(noise)return {std::move(effective),std::move(effects)};
        const bool text_source=f(F::fast_source).selected=="text";
        const auto& source=f(text_source?F::fast_text:F::fast_file).text;
        if(source.empty())throw Error("Loopback test requires nonempty Console text or a selected file");
        PendingLoopback request{std::move(effective),std::move(effects),text_source,
            text_source?source:std::string(),text_source?std::filesystem::path{}:path_from_text(source)};
        if(request.settings.profile.modulation==fast::ModulationFamily::fsk) {
            if(text_source) {
                if(source.size()>fast::text_byte_limit||source.size()>request.settings.quota_bytes)
                    throw Error("Fast loopback text exceeds its local source limit");
            } else {
                const auto& path=request.path;
                std::error_code file_error;
                const auto content_size=std::filesystem::file_size(path,file_error);
                if(file_error||!std::filesystem::is_regular_file(path))
                    throw Error("Fast source must be a readable regular file");
                if(content_size>request.settings.quota_bytes)
                    throw Error("Fast source exceeds local storage quota");
            }
        }
        return request;
    }
    static void preflight_loopback(PendingLoopback& request,std::stop_token stop,
                                   std::chrono::steady_clock::time_point request_started,
                                   std::chrono::steady_clock::time_point deadline) {
        const auto checked_source=[&](fast::SourceReader source) {
            return fast::SourceReader([source=std::move(source),stop,deadline](std::span<std::uint8_t> output) mutable {
                if(stop.stop_requested())throw Error("Fast loopback preflight cancelled");
                if(std::chrono::steady_clock::now()>=deadline)
                    throw Error("Fast loopback source preparation exceeded the 1200-second deadline");
                return source(output);
            });
        };
        fast::TransmitEstimate estimate;
        if(request.text_source) {
            const auto prefix=fast::attachment::inspect({reinterpret_cast<const std::uint8_t*>(request.text.data()),
                request.text.size()}).prefix_bytes;
            estimate=fast::estimate_xz_transmission(request.settings.profile,request.settings.key.has_value(),
                checked_source(fast::byte_source(Bytes(request.text.begin(),request.text.end()))),
                request.settings.quota_bytes,stop,request.settings.amateur_key.has_value(),request.settings.mark_tape,prefix);
        } else {
            const auto filename=fast::attachment::filename_from_path(request.path);
            auto attachment_source=fast::attachment::source(fast::file_source(request.path),filename,request.settings.quota_bytes);
            estimate=fast::estimate_xz_transmission(request.settings.profile,request.settings.key.has_value(),
                checked_source(std::move(attachment_source)),fast::attachment::source_limit(request.settings.quota_bytes),stop,
                request.settings.amateur_key.has_value(),request.settings.mark_tape,fast::attachment::prefix(filename).size());
        }
        if(stop.stop_requested())throw Error("Fast loopback preflight cancelled");
        if(std::chrono::steady_clock::now()>=deadline)
            throw Error("Fast loopback source preparation exceeded the 1200-second deadline");
        request.budget=fast::loopback_budget(request.settings.profile,request.channel,estimate,request.settings.mark_tape);
        const auto derived_deadline=request_started+
            std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                std::chrono::duration<double>(request.budget->wall_limit_seconds));
        request.budget->deadline=std::min(deadline,derived_deadline);
        if(std::chrono::steady_clock::now()>=request.budget->deadline)
            throw Error("Fast loopback source-derived wall deadline expired before audio handoff");
    }
    void start_loopback_preflight(PendingLoopback request,std::chrono::steady_clock::time_point request_started) {
        if(loopback_preflighting)throw Error("A Fast loopback source preflight is already running");
        if(loopback_worker.joinable())loopback_worker.join();
        const auto generation=++loopback_generation;
        const auto deadline=request_started+std::chrono::seconds(1200);
        loopback_deadline=deadline;loopback_deadline_expired=false;
        execution::Task task([this,generation,request_started,deadline,request=std::move(request)](std::stop_token stop) mutable {
            LoopbackPreflightResult result;result.generation=generation;result.request=std::move(request);
            try {preflight_loopback(*result.request,stop,request_started,deadline);}
            catch(const std::exception& error) {result.error=error.what();}
            result.completed_at=std::chrono::steady_clock::now();
            std::lock_guard lock(mutex);loopback_result=std::move(result);
        });
        loopback_worker=std::move(task);
        loopback_preflighting=true;
    }
    double simulation_number(F field,const char* name) const {
        const auto& text=f(field).text;
        try {
            std::size_t used=0;
            const double value=std::stod(text,&used);
            if(used==text.size()&&std::isfinite(value))return value;
        } catch(const std::invalid_argument&) {} catch(const std::out_of_range&) {}
        throw Error(std::string(name)+" must be a finite number");
    }
    void select_simulation_link_preset(std::string id) {
        if(const auto preset=measured_simulation_link(id)) {
            const auto& measured=preset->budget;
            const std::array values{measured.transmit_watts,measured.path_loss_db,measured.noise_dbm_hz};
            const bool save_manual=f(F::fast_sim_link_preset).selected=="manual";
            for(std::size_t i=0;i<values.size();++i) {
                auto& input=f(simulation_budget_numbers[i]).text;
                if(save_manual)manual_simulation_budget.numbers[i]=input;
                input=link_budget_number(values[i]);
            }
            auto& spectrum=f(F::fast_sim_noise_spectrum).selected;
            if(save_manual)manual_simulation_budget.spectrum=spectrum;
            spectrum=id;
        } else {
            for(std::size_t i=0;i<simulation_budget_numbers.size();++i)
                f(simulation_budget_numbers[i]).text=std::move(manual_simulation_budget.numbers[i]);
            f(F::fast_sim_noise_spectrum).selected=std::move(manual_simulation_budget.spectrum);
        }
        f(F::fast_sim_link_preset).selected=std::move(id);
        revalidate_channel_settings();
    }
    fast::SimulationSettings read_effects(double shift_hz) const {
        fast::SimulationSettings value;
        const auto baseband_off=f(F::fast_sim_baseband_oscillator).selected=="off";
        const auto baseband=baseband_off?tuning::OscillatorPreset{"off","Off",0,0,true}:
            tuning::parse_oscillator_preset(f(F::fast_sim_baseband_oscillator).selected);
        const auto shift_shared=f(F::fast_sim_shift_oscillator).selected=="baseband-clock";
        const auto shift_off=f(F::fast_sim_shift_oscillator).selected=="off";
        const auto shift=shift_shared?baseband:shift_off?tuning::OscillatorPreset{"off","Off",0,0,false}:
            tuning::parse_oscillator_preset(f(F::fast_sim_shift_oscillator).selected);
        value.baseband_ppm=baseband.clock_error_ppm;
        value.baseband_phase_rad_sqrt_s=baseband.phase_noise_degrees_per_sqrt_second*std::numbers::pi/180.;
        value.shared_reference=shift_shared;
        value.shift_ppm=value.shared_reference?baseband.clock_error_ppm:shift.clock_error_ppm;
        value.shift_phase_rad_sqrt_s=value.shared_reference?0.:
            shift.phase_noise_degrees_per_sqrt_second*std::numbers::pi/180.;
        const auto spread_id=f(F::fast_sim_spread).selected;
        const auto spread=tuning::parse_fast_spread_preset(spread_id);
        value.delay_ms=spread.delay_ms;value.doppler_hz=spread.doppler_hz;
        const auto& selective=f(F::fast_sim_selective).selected;
        if(selective!="off") {
            const auto depth=std::stod(selective.substr(selective.find('-')+1))/100.;
            if(selective.starts_with("slow-")||selective.starts_with("each-"))value.selective_slow_depth=depth;
            if(selective.starts_with("fast-")||selective.starts_with("each-"))value.selective_fast_depth=depth;
        }
        value.margin=simulation_number(F::fast_sim_margin,"Search margin");
        value.shift_hz=shift_hz;
        return value;
    }
    void read_declaration() {
        resolved_presets.clear();
        generous_presets.clear();
        settings.receiver_assumptions.reset();
        rf_tuning_allowance_hz.reset();
        declaration_error.clear();
        preset_error.clear();
        try {
            const auto shift_hz=simulation_number(F::fast_sim_shift_hz,"Shift frequency");
            auto value=read_effects(shift_hz);
            if(selected_channel==fast::Channel::ssb||selected_channel==fast::Channel::fm) {
                auto tuned=fast::tuned_radio_audio(*selected_channel,std::move(value));
                value=std::move(tuned.effects);
                rf_tuning_allowance_hz=tuned.rf_tuning_allowance_hz;
            }
            auto assumptions=fast::channel_assumptions(value);
            // Live declarations describe service requirements. Explicit
            // diagnostics exercise the synthetic selective-AM filter.
            if(f(F::fast_simulation).selected=="live") {
                assumptions.selective_slow_depth=value.selective_slow_depth;
                assumptions.selective_fast_depth=value.selective_fast_depth;
            }
            fast::validate(assumptions);
            declared_effects=std::move(value);
            settings.receiver_assumptions=std::move(assumptions);
        } catch(const std::exception& e) {
            declaration_error=e.what();
        }
    }
    void revalidate_channel_settings() {
        invalidate_suite_waveforms();
        simulation_validation_error.clear();
        settings.profile.extended_training=f(F::fast_sim_selective).selected!="off"||
            fast::requires_extended_training(settings.receiver_assumptions.value_or(fast::ChannelAssumptions{}));
        if(settings.receiver_assumptions) {
            // A still-valid previous waveform cannot clear an Auto rejection
            // for the current declaration merely because the test mode changed.
            declaration_error=preset_error;
            if(declaration_error.empty()) {
                try {
                    if(ofdm_policy()==fast::OfdmPolicy::disabled&&
                       (settings.profile.acoustic_ofdm||fast::fsk::parallel::matches(settings.profile)))
                        throw Error("The selected constellation has no admitted single-carrier waveform for these settings");
                    validate_expected(settings.profile,settings.expected_snr_db,*settings.receiver_assumptions);
                    fast::validate_receiver_assumptions(settings.profile,*settings.receiver_assumptions);
                } catch(const std::exception& e) {
                    declaration_error=e.what();
                }
            }
        }
        if(!receiver_ready()||f(F::fast_simulation).selected=="live")return;
        try {
            auto value=declared_effects;
            // Search margin expands receiver coverage, without adding
            // stronger impairments to the explicit test channel.
            value.margin=1;
            const bool simulated=!live_audio_mode();
            if(simulated) {
                if(const auto preset=measured_simulation_link(f(F::fast_sim_link_preset).selected)) {
                    const auto& measured=preset->budget;
                    value.transmit_watts=measured.transmit_watts;
                    value.path_loss_db=measured.path_loss_db;
                    value.noise_dbm_hz=measured.noise_dbm_hz;
                    value.front_end=preset->front_end;
                } else {
                    value.transmit_watts=simulation_number(F::fast_sim_tx_power,"Transmit power");
                    value.path_loss_db=simulation_number(F::fast_sim_path_loss,"Path loss");
                    const auto& noise=f(F::fast_sim_noise).text;
                    if(noise=="off"||noise=="Off")value.noise_dbm_hz.reset();
                    else value.noise_dbm_hz=simulation_number(F::fast_sim_noise,"Noise density");
                }
                const auto& spectrum=f(F::fast_sim_noise_spectrum).selected;
                if(spectrum==audio_cable_simulation_id)
                    value.noise_spectrum=fast::NoiseSpectrum::audio_cable;
                else if(spectrum==speakers_microphone_simulation_id)
                    value.noise_spectrum=fast::NoiseSpectrum::speakers_microphone;
            }
            fast::validate(settings.profile,value,simulated?
                fast::ChannelPurpose::receiver_simulation:fast::ChannelPurpose::live_playback);
            simulation_settings=std::move(value);
        } catch(const std::exception& e) {
            simulation_validation_error=e.what();
        }
    }
    void declaration_changed(bool ownership_changed=false) {
        read_declaration();
        if(settings.receiver_assumptions) {
            try {
                if(!manual_waveform) {
                    apply_expected(resolved_expected(settings.profile.channel,ofdm_policy(),
                                                     f(F::fast_expected_snr).selected));
                } else {
                    auto candidate=settings.profile;
                    if(manual_ofdm_profile)
                        candidate=manual_qam_profile(*manual_ofdm_profile,ofdm_policy());
                    else if(candidate.modulation==fast::ModulationFamily::fsk)
                        candidate=fsk_constellation_profile(f(F::fast_constellation).selected,ofdm_policy());
                    commit_profile(std::move(candidate));
                }
                if(ofdm_policy()==fast::OfdmPolicy::automatic)manual_ofdm_profile.reset();
                sync_profile_fields();sync_rate_options();
            } catch(const std::exception& error) {
                preset_error=error.what();
            }
        }
        revalidate_channel_settings();
        sync_expected_options();
        sync_coding_options();
        if(ownership_changed||receiver_ready())settings_changed();
        else invalidate_estimates();
    }
    void invalidate_suite_estimates() {
        ++suite_estimate_generation;
        suite_estimate_requested=false;
        suite_estimates.clear();
    }
    void invalidate_source_estimates() {
        estimate_key.clear();
        if(!suite)invalidate_suite_estimates();
    }
    void invalidate_suite_waveforms() {
        if(suite)return;
        suite_waveforms.clear();
        invalidate_suite_estimates();
        suite_estimate_worker.request_stop();
    }
    void invalidate_estimates() {
        estimate_key.clear();
        invalidate_suite_waveforms();
    }
    void settings_changed() {
        if(suite_preview)return;
        if((clock_armed||clock_probe_running||clock_set_running)&&!receive_time_eligible())revoke_clock_sync();
        invalidate_estimates();retry_after={};
        const bool monitor=selected&&!suite&&live_audio_mode()&&!radio_waiting()&&key_ready()&&receiver_ready()&&tape_time_valid;
        if(pending_start==C::fast_listen) {
            if(monitor)pending_monitor_settings=effective_settings(false);
            else {pending_start=C::none;pending_monitor_settings.reset();}
        }
        const auto active=session.poll();
        if(active.active&&active.listening&&!active.transmitting&&!transmit_command(pending_start)) {
            if(monitor)pending_monitor_settings=effective_settings(false);
            session.cancel();pending_start=monitor?C::fast_listen:C::none;
            acquire_deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
        }
    }
    bool loopback_start() const {
        return transmit_command(pending_start)&&(pending_loopback.has_value()||loopback_preflighting);
    }
    void revoke_clock_sync(bool clear_status=true) {
        ++clock_generation;
        clock_operation_authorized->store(false,std::memory_order_release);
        if(clock_worker.joinable())clock_worker.request_stop();
        clock_probe_running=false;clock_set_running=false;clock_armed=false;
        clock_session_armed=false;
        pending_clock_correction.reset();settings.receive_time=false;
        last_clock_status_revision=0;
        f(F::fast_receive_time).checked=false;
        if(clear_status)clock_status_message.clear();
    }
    void start_clock_probe() {
        if(!receive_time_request_allowed())
            throw Error("Receive time requires Developer mode, Fast live reception, and an authentication key or AMATEUR zeros with Shellcode mode");
        if(!clock_control.check||!clock_control.set)throw Error("system clock synchronization is unavailable on this platform");
#ifdef _WIN32
        if(!audio::exclusive_supported())
            throw Error("This Windows build does not offer WASAPI Exclusive audio");
        if(set_exclusive(true))settings_changed();
#endif
        if(clock_worker.joinable())clock_worker.join();
        const auto generation=++clock_generation;
        clock_operation_authorized=std::make_shared<std::atomic_bool>(true);
        clock_probe_running=true;clock_set_running=false;clock_armed=false;
        clock_session_armed=false;
        pending_clock_correction.reset();settings.receive_time=false;
        last_clock_status_revision=0;
        clock_status_message="Checking system clock setting permission…";
        const auto check=clock_control.check;
        const auto authorized=clock_operation_authorized;
        clock_worker=execution::Task([this,generation,check,authorized](std::stop_token stop) {
            ClockResult result;result.generation=generation;result.probe=true;
            try {
                if(stop.stop_requested()||!authorized->load(std::memory_order_acquire))throw Error("system clock permission check was cancelled");
                check(stop);
            }catch(const std::exception& error) {result.error=error.what();}
            catch(...) {result.error="system clock permission check failed";}
            std::lock_guard lock(mutex);clock_result=std::move(result);
        });
    }
    void start_clock_set(fast::ClockCorrection correction) {
        if(!clock_armed||clock_set_running||!receive_time_eligible())return;
        const bool trust_allowed=correction.authenticated?authenticated_receiver_ready():unauthenticated_receive_time_ready();
        if(!trust_allowed)return;
        if(correction.uncertainty_seconds>0.75||correction.uncertainty_seconds<0.0||
           !std::isfinite(correction.uncertainty_seconds)) {
            clock_status_message="Fast time exceeded the 0.75-second uncertainty bound.";
            revoke_clock_sync(false);return;
        }
        if(clock_worker.joinable())clock_worker.join();
        const auto generation=++clock_generation;
        clock_operation_authorized=std::make_shared<std::atomic_bool>(true);
        clock_probe_running=false;clock_set_running=true;
        pending_clock_correction=correction;
        clock_status_message=correction.authenticated?"Applying authenticated Fast time…":"Applying unauthenticated Fast time…";
        const auto set=clock_control.set;
        const auto authorized=clock_operation_authorized;
        if(!set) {
            clock_status_message="System clock synchronization is unavailable on this platform.";
            revoke_clock_sync(false);return;
        }
        clock_worker=execution::Task([this,generation,correction,set,authorized](std::stop_token stop) {
            ClockResult result;result.generation=generation;result.probe=false;
            try {
                if(stop.stop_requested()||!authorized->load(std::memory_order_acquire))throw Error("system clock update was cancelled");
                set(correction.utc_microseconds,correction.reference,stop);
            }
            catch(const std::exception& error) {result.error=error.what();}
            catch(...) {result.error="system clock update failed";}
            std::lock_guard lock(mutex);clock_result=std::move(result);
        });
    }
    void poll_clock_result() {
        std::optional<ClockResult> result;
        {std::lock_guard lock(mutex);result.swap(clock_result);}
        if(!result)return;
        if(clock_worker.joinable())clock_worker.join();
        if(result->generation!=clock_generation||closing)return;
        if(result->probe) {
            clock_probe_running=false;
            if(!result->error.empty()||!receive_time_eligible()||!f(F::fast_receive_time).checked) {
                clock_operation_authorized->store(false,std::memory_order_release);
                f(F::fast_receive_time).checked=false;
                settings.receive_time=false;clock_armed=false;
                clock_status_message=result->error.empty()?"Receive time was cancelled before permission was confirmed":
                    "Receive time unavailable: "+result->error;
            } else {
                clock_armed=true;settings.receive_time=true;
                clock_status_message=unauthenticated_receive_time_ready()?
                    "Receive time armed; waiting for a complete unauthenticated AMATEUR zeros transmission.":
                    "Receive time armed; waiting for a complete authenticated transmission.";
                settings_changed();
            }
            ++revision;
            return;
        }
        clock_set_running=false;
        const std::string trust=pending_clock_correction&&pending_clock_correction->authenticated?
            "authenticated":"unauthenticated";
        if(!result->error.empty()) {
            clock_status_message="Could not confirm synchronization from "+trust+" Fast time · "+result->error;
            revoke_clock_sync(false);
        } else {
            clock_status_message="System clock synchronized from "+trust+" Fast time. Modeled timing uncertainty "+
                number(pending_clock_correction?pending_clock_correction->uncertainty_seconds:0.,3)+" s.";
            revoke_clock_sync(false);
        }
        ++revision;
    }
    void inspect_clock_correction(const fast::Snapshot& next) {
        if(next.physical_complete&&!next.cancelled&&!next.active&&!session.active()&&clock_armed&&clock_session_armed&&
           next.revision!=last_clock_status_revision) {
            last_clock_status_revision=next.revision;
            if(next.clock_correction) {
                if(!next.clock_correction->authenticated||(next.complete&&next.authenticated))
                    start_clock_set(*next.clock_correction);
            } else if(!next.receive_time_status.empty()) {
                clock_status_message=std::string(next.authenticated?"Authenticated":"Unauthenticated")+
                    " transmission did not qualify for clock setting. "+next.receive_time_status;
                ++revision;
            }
        }
    }
    void discard_pending_start() {
        if(loopback_preflighting) {
            ++loopback_generation;loopback_worker.request_stop();loopback_deadline_expired=false;
        }
        pending_start=C::none;
        pending_loopback.reset();
        pending_monitor_settings.reset();
    }
    void cancel_pending_start() {
        if(transmit_command(pending_start)) {
            status_message=loopback_start()?"Loopback test cancelled before audio was acquired.":"Cancelled before audio was acquired.";
            if(loopback_start()) {
                last_loopback_status=status_message;
                last_loopback_snr.reset();
            }
        }
        discard_pending_start();
    }
    void fail_start(C command,std::string error) {
        if(submitted_text_playback||submitted_virtual_endpoint) {
            if(submitted_virtual_endpoint) {
                namespace vr=datapump::virtual_radio;
                vr::record(submitted_virtual_endpoint,{vr::Modem::fast,vr::Outcome::tx_failed,
                    submitted_source_bits,vr::Backend::cpu});
            }
            submitted_source_bits=0;
            submitted_text_playback=false;submitted_text.clear();submitted_virtual_endpoint.reset();
        }
        if(transmit_command(command)&&f(F::fast_simulation).selected=="loopback") {
            last_loopback_status="Loopback test incomplete · "+error;
            last_loopback_snr.reset();
            error=last_loopback_status;
        }
        if(command==C::fast_transmit&&suite&&suite->waiting)suite->error=error;
        discard_pending_start();
        retry_after=std::chrono::steady_clock::now()+std::chrono::seconds(2);
        status_message=std::move(error);
        ++revision;
    }
    std::string option_label(F field,std::string_view id) const {
        const auto& options=f(field).options;
        const auto match=std::ranges::find(options,id,&ui::Option::id);
        return match==options.end()?std::string(id):match->label;
    }
    std::string option_label(F field) const {
        return option_label(field,f(field).selected);
    }
    bool append_suite_log(std::string_view entry) {
        auto& text=f(F::fast_suite_log).text;
        const bool separator=!text.empty()&&text.back()!='\n';
        if(entry.size()+separator+1>ui::fast_suite_log_byte_limit-text.size()) {
            if(suite)suite->log_full=true;
            f(F::fast_suite_status).text="Test log is full. Shorten the log to make room.";
            ++revision;
            return false;
        }
        if(separator)text+='\n';
        text+=entry;
        text+='\n';
        ++revision;
        return true;
    }
    SuiteCases suite_plan(C command) const {
        SuiteCases plan;
        if(command==C::fast_suite_channels) {
            for(const auto& option:f(F::fast_profile).options)if(option.enabled)plan.channels.push_back(option.id);
        } else plan.channels.push_back(f(F::fast_profile).selected);
        return plan;
    }
    std::optional<SuiteCases::Case> next_suite_case(C scope,SuiteCases& plan,const auto& choose) {
        while(plan.next_case==plan.cases.size()&&plan.next_channel<plan.channels.size()) {
            choose(F::fast_profile,plan.channels[plan.next_channel++]);
            plan.cases.clear();
            plan.next_case=0;
            for(const auto& spread:f(F::fast_sim_spread).options) {
                if(scope==C::fast_suite_spreads)
                    plan.cases.push_back({spread.id,f(F::fast_expected_snr).selected});
                else for(const auto& expected:f(F::fast_expected_snr).options)
                    plan.cases.push_back({spread.id,expected.id});
            }
        }
        if(plan.next_case==plan.cases.size())return std::nullopt;
        return plan.cases[plan.next_case++];
    }
    std::string configure_suite_case(C scope,const SuiteCases::Case& test,const auto& choose) {
        std::string unavailable;
        const auto choose_expected=[&](const std::string& id) {
            const auto& options=f(F::fast_expected_snr).options;
            const auto option=std::ranges::find(options,id,&ui::Option::id);
            if(option!=options.end()&&option->enabled) {
                choose(F::fast_expected_snr,id);
                if(f(F::fast_expected_snr).selected==id&&receiver_ready())return;
            }
            try {(void)resolved_expected(settings.profile.channel,ofdm_policy(),id);}
            catch(const std::exception& e) {unavailable=e.what();}
            if(unavailable.empty())unavailable=declaration_error.empty()?"Expected profile is unavailable.":declaration_error;
        };
        choose(F::fast_sim_spread,test.spread);
        if(f(F::fast_sim_spread).selected!=test.spread)unavailable="Spread option is unavailable.";
        if(unavailable.empty()&&scope!=C::fast_suite_spreads) {
            // Manual keeps the waveform. Give this cell the Tested starting
            // point instead of inheriting the preceding case's waveform.
            if(test.expected=="manual")choose_expected(number(fast::default_expected_snr(settings.profile.channel),0));
            if(unavailable.empty())choose_expected(test.expected);
        }
        if(unavailable.empty()&&!enabled(C::fast_transmit)) {
            unavailable=!declaration_error.empty()?declaration_error:!simulation_validation_error.empty()?
                simulation_validation_error:"The ordinary action is disabled for this source and security mode.";
        }
        return unavailable;
    }
    void begin_suite(C command) {
        revoke_clock_sync();
        suite_estimate_requested=false;
        suite_estimate_worker.request_stop();
        auto& run=suite.emplace(command,suite_plan(command));
        if(!live_audio_mode())run.simulations.emplace();
        run.settings=settings;
        run.declarations=declarations;
        run.profile_audio=profile_audio;
        run.manual_ofdm_profile=manual_ofdm_profile;
        run.manual_waveform=manual_waveform;
        run.tape_time_valid=tape_time_valid;
        run.preset_error=preset_error;
        run.expected_budget=expected_budget;
        for(auto field:suite_draft_fields)run.fields.emplace_back(field,f(field));
        for(auto field:waveform_fields)run.fields.emplace_back(field,f(field));
        const auto checksum=executable_sha256();
        append_suite_log("\nSuite started · "+std::string(suite_scope(command))+" · "+option_label(F::fast_simulation)+
            "\nExecutable SHA-256: "+std::string(checksum.empty()?"Unavailable":checksum));
        if(!run.log_full)f(F::fast_suite_status).text="Starting suite…";
    }
    void size_suite_simulations(SuiteSimulation& jobs) const {
        const bool text=f(F::fast_source).selected=="text";
        if(!text) {
            std::error_code error;
            const auto size=std::filesystem::file_size(path_from_text(f(F::fast_file).text),error);
            // The worker reopens the file. Keep its local quota within the
            // size used to charge the case, even if the file grows meanwhile.
            if(!error&&size<=settings.quota_bytes)jobs.file_quota=size;
        }
#ifndef DATAPUMP_EXECUTION_FIBERS
        try {
            const auto host=execution::host_resources();
            if(!host.available_memory_bytes)return;
            constexpr std::uint64_t mib=1024*1024;
            const auto source=text?f(F::fast_text).text.size():
                fast::attachment::source_limit(jobs.file_quota.value_or(settings.quota_bytes));
            // The native XZ decoder admits up to 64 MiB. Allow another
            // 32 MiB for the modem/codec, plus stack and geometric growth
            // of the compressed and recovered source buffers.
            const auto charge=96*mib+execution::worker_stack_bytes()+5*fast::xz_size_bound(source)+3*source;
            const auto history_room=2*std::min(settings.quota_bytes,64*source);
            const auto ram=*host.available_memory_bytes;
            const auto headroom=ram/8+history_room;
            const auto memory_width=ram>headroom?(ram-headroom)/charge:0;
            jobs.width=std::max<std::size_t>(1,std::min<std::uint64_t>(host.hardware_threads,memory_width));
        } catch(const Error&) {
            // A resource query unavailable on this host leaves one case.
        }
#endif
    }
    void finish_suite() {
        auto run=std::move(*suite);
        suite.reset();
        settings=std::move(run.settings);
        selected_channel=settings.profile.channel;
        declarations=std::move(run.declarations);
        profile_audio=std::move(run.profile_audio);
        manual_ofdm_profile=std::move(run.manual_ofdm_profile);
        manual_waveform=run.manual_waveform;
        tape_time_valid=run.tape_time_valid;
        expected_budget=std::move(run.expected_budget);
        for(auto& [field,state]:run.fields)f(field)=std::move(state);
        read_declaration();
        preset_error=std::move(run.preset_error);
        revalidate_channel_settings();
        sync_expected_options();
        if(settings.profile.channel==fast::Channel::wire)sync_coding_options();
        settings_changed();
        auto summary=std::string(run.cancelled?"Suite cancelled":run.log_full?"Suite stopped because the test log is full":"Suite finished")+" · "+
            std::to_string(run.attempts)+" attempted · "+std::to_string(run.succeeded)+" succeeded · "+
            std::to_string(run.failed)+" failed · "+std::to_string(run.skipped)+" skipped";
        if(run.simulations) {
            if(run.simulations->cancelled)summary+=" · "+std::to_string(run.simulations->cancelled)+" cancelled";
            summary+="\nSimulation workers: peak "+std::to_string(run.simulations->peak_running)+
                " of "+std::to_string(run.simulations->width);
        }
        f(F::fast_suite_status).text=summary;
        if(!run.gain_failures.empty())summary+="\nExclusive input gain failures\n"+run.gain_failures;
        if(!run.gain_inconclusive.empty())summary+="\nExclusive input gain inconclusive\n"+run.gain_inconclusive;
        if(summary.ends_with('\n'))summary.pop_back();
        append_suite_log(summary);
    }
    std::string suite_configuration() const {
        const auto& detail=f(F::fast_detail).text;
        std::ostringstream entry;
        entry<<detail.substr(0,detail.find('\n'))<<'\n'<<f(F::fast_diagnostics).text<<'\n';
        entry<<"OFDM: "<<option_label(F::fast_ofdm)<<" · Inner code: "<<option_label(F::fast_coding)
            <<" · LDPC/frame: "<<settings.profile.ldpc_frame_bits<<" bits · Interleave: "<<option_label(F::fast_depth)
            <<" · Reed–Solomon: "<<option_label(F::fast_fec)<<'\n';
        const auto& profile=settings.profile;
        entry<<"Line coding: "<<(profile.line_code==fast::LineCode::none?"None":"Arbitrary")
            <<" · Differential: "<<(profile.differential_encoding==fast::DifferentialEncoding::disabled?"Disabled":"Enabled")
            <<" · Keystream: "<<option_label(F::fast_pure_ciphertext)
            <<" · Timing: Sync words · Frame marker: Short"
            <<" · Preamble: "<<option_label(F::fast_preamble_marker)
            <<" · Terminator: "<<option_label(F::fast_terminator_marker)<<'\n';
        entry<<"Baseband: "<<option_label(F::fast_sim_baseband_oscillator)<<" · Shift oscillator: "
            <<option_label(F::fast_sim_shift_oscillator)<<" · Selective AM: "<<option_label(F::fast_sim_selective)
            <<" · Search margin: "<<f(F::fast_sim_margin).text<<" · Shift: "<<f(F::fast_sim_shift_hz).text<<" Hz\n";
        if(rf_tuning_allowance_hz)entry<<radio_tuning_note()<<'\n';
        if(const auto snr=suite_noise_snr())entry<<"Suite flat noise: cryptographically random · "<<number(*snr,0)<<" dB over "
            <<number(fast::expected_snr_reference_band(profile.channel).bandwidth_hz(),0)<<" Hz\n";
        else if(f(F::fast_suite_noise).checked&&f(F::fast_simulation).selected!="live")
            entry<<"Suite flat noise: off for Manual (no named Expected SNR)\n";
        entry<<"Source: "<<option_label(F::fast_source)<<" · Security: "<<option_label(F::fast_encryption)
            <<" · Mark tape: "<<(settings.mark_tape?"on":"off");
        if(live_audio_mode())entry<<" · Device: "<<(radio_audio?*radio_audio:option_label(F::fast_device))
            <<" · Routing: "<<(radio_audio?"Stereo":option_label(F::fast_mono))
            <<" · Volume: "<<option_label(F::fast_volume)<<" · Exclusive: "<<(settings.exclusive?"yes":"no");
        else {
            entry<<"\nLink budget: "<<option_label(F::fast_sim_link_preset)
                <<" · Transmit power: "<<f(F::fast_sim_tx_power).text<<" W · Path loss: "
                <<f(F::fast_sim_path_loss).text<<" dB · Noise: ";
            if(simulation_settings.noise_dbm_hz)entry<<f(F::fast_sim_noise).text<<" dBm/Hz";
            else entry<<"Off";
            entry<<" · Noise spectrum: "<<option_label(F::fast_sim_noise_spectrum);
        }
        return entry.str();
    }
    static bool suite_success(const fast::Snapshot& snapshot,bool started,bool cancelled,bool receive_test) {
        return started&&!cancelled&&snapshot.error.empty()&&
            (!receive_test||(snapshot.complete&&snapshot.physical_complete&&snapshot.file));
    }
    static std::string suite_result_text(const fast::Snapshot& snapshot,bool started,bool cancelled,
            bool receive_test,fast::ModulationFamily modulation,std::string_view message,std::string_view signal) {
        const bool success=suite_success(snapshot,started,cancelled,receive_test);
        auto result=std::string(cancelled?"CANCELLED":success?(receive_test?"COMPLETE":"TRANSMITTED"):"FAILED")+
            " · "+received_row_text(message.substr(0,2048));
        if(started) {
            result+="\nElapsed: "+number(snapshot.elapsed_seconds,2)+" s · Intervals: "+std::to_string(snapshot.intervals);
            if(snapshot.waveform_epoch)result+=" · Waveform epoch: "+std::to_string(*snapshot.waveform_epoch);
            if(snapshot.marked_tape_epoch)result+=" · Received tape time: "+format_tape_time(*snapshot.marked_tape_epoch);
            if(snapshot.simulation) {
                result+=" · Channel seed: "+std::to_string(snapshot.simulation->seed);
                const auto& report=*snapshot.simulation;
                if(report.expected_noise_snr_db&&report.expected_noise_variance>0.)
                    result+=" · Added noise: "+number(10.*std::log10(report.expected_noise_variance),1)+" dBFS RMS";
            }
            if(const auto snr=loopback_signal_snr(snapshot))
                result+=" · Received SNR: "+number(snr->db)+" dB over "+number(snr->reference_bandwidth_hz,0)+" Hz";
            if(receive_test) {
                result+=std::string("\nReceiver: ")+(snapshot.receiver_acquired?"acquired":"never acquired")+
                    " · Physical completion: "+(snapshot.physical_complete?"yes":"no")+
                    " · LDPC failed: "+std::to_string(snapshot.ldpc_failed_frames)+"/"+std::to_string(snapshot.ldpc_frames)+
                    " · Coding cycles failed: "+std::to_string(snapshot.failed_cycles)+"/"+std::to_string(snapshot.coding_cycles);
                if(snapshot.receiver_acquired&&std::isfinite(snapshot.clock_error_ppm))
                    result+=" · RX clock estimate: "+number(snapshot.clock_error_ppm,2)+" ppm";
                if(snapshot.intervals&&modulation==fast::ModulationFamily::qam&&std::isfinite(snapshot.evm))
                    result+=" · Last QAM EVM: "+number(100*snapshot.evm,2)+"%";
                if(snapshot.physical_completion_input_tick)
                    result+=" · Completion RX sample: "+std::to_string(*snapshot.physical_completion_input_tick);
                if(snapshot.loopback_test&&snapshot.capture_sample_rate) {
                    result+="\nLoopback audio: TX "+std::to_string(snapshot.transmitted_samples)+
                        " samples · RX "+std::to_string(snapshot.captured_samples)+" samples at "+
                        std::to_string(snapshot.capture_sample_rate)+" Hz";
                    if(snapshot.capture_queue_capacity_samples)
                        result+=" · Peak RX backlog: "+std::to_string(snapshot.peak_capture_backlog_samples)+"/"+
                            std::to_string(snapshot.capture_queue_capacity_samples)+" samples";
                }
            }
            if(!signal.empty())result+="\nSignals: "+std::string(signal);
            else if(const auto gain=loopback_gain_label(snapshot);!gain.empty())result+="\n"+gain;
        }
        return result;
    }
    void log_suite_result() {
        auto& run=*suite;
        const bool cancelled=run.started?snapshot.cancelled:run.cancelled&&run.error.empty();
        const bool receive_test=f(F::fast_simulation).selected!="live";
        const bool success=suite_success(snapshot,run.started,cancelled,receive_test);
        if(success)++run.succeeded;
        else if(!cancelled)++run.failed;
        const auto& message=!run.error.empty()?run.error:!run.started?status_message:
            snapshot.error.empty()||cancelled?snapshot.status:snapshot.error;
        const auto signal=std::ranges::find(history,current_history,&HistoryEntry::id);
        auto result=suite_result_text(snapshot,run.started,cancelled,receive_test,receiving_profile.modulation,
            message,signal==history.end()?std::string{}:signal_label(signal->snapshot,true));
        if(run.started) {
            if(snapshot.loopback_test&&snapshot.capture_gain_requested) {
                const auto review=capture_gain_review(snapshot);
                if(review.severity!=fast::CaptureGainSeverity::none) {
                    auto& list=review.severity==fast::CaptureGainSeverity::failure?run.gain_failures:run.gain_inconclusive;
                    list+=run.case_title+" · "+(success?"transfer received":cancelled?"transfer cancelled":"transfer failed")+" · ";
                    append_gain_review(list,review);
                    list+='\n';
                }
            }
        } else if(settings.exclusive&&f(F::fast_simulation).selected=="loopback") {
            result+="\nInput gain · not evaluated";
        }
        append_suite_log(result);
        run.waiting=run.started=false;
        run.error.clear();
    }
    void refresh_status() {
        const auto& mode=f(F::fast_simulation).selected;
        auto& status=f(F::fast_status).text;
        const auto& validation_error=declaration_error.empty()?simulation_validation_error:declaration_error;
        status=validation_error.empty()?status_message:validation_error;
        if(loopback_preflighting)
            status=loopback_deadline_expired?
                "Cancelling FSK source preflight at the 1200-second preparation limit…":pending_start==C::fast_transmit?
                "Preparing the exact local FSK source and estimating its bounded airtime…":
                "Cancelling local FSK source preflight…";
        else if(transmit_command(pending_start))
            status=snapshot.active&&snapshot.listening&&!snapshot.transmitting?
                "Pausing reception for transmission…":"Waiting for the audio device…";
        else if(stopping_loopback)status="Stopping loopback test…";
        else if(mode=="live"&&!snapshot.transmitting&&!tape_time_valid)
            status="Enter a UTC tape time as YYYY-MM-DD N, with seconds from 0 to 86399, or leave it blank.";
        else if(validation_error.empty()&&mode=="loopback"&&(!snapshot.loopback_test||!snapshot.active)&&
                !last_loopback_status.empty()&&status!=last_loopback_status) {
            if(!status.empty())status+=" · ";
            status+="Last loopback: "+last_loopback_status;
        }
        if(!clock_status_message.empty())status=clock_status_message;
        if(incompatible_if()&&live_audio_mode())status="Satellite WideIF · select IC-7100 SSB and turn off Mark tape";
        else if(radio_waiting()&&live_audio_mode())status="Waiting for radio audio";
        else if(!radio_can_play&&live_audio_mode())status="Radio receive only · TX needs a USB data uplink";
        if(satellite_if&&live_audio_mode()&&!radio_waiting()&&snapshot.listening&&
           snapshot.active&&snapshot.satellite_if_radius_hz>0.&&snapshot.captured_samples)
            status+=snapshot.receiver_acquired?" · Satellite WideIF locked":
                " · Satellite WideIF ±"+number(snapshot.satellite_if_radius_hz,0)+" Hz";
        auto& test=f(F::fast_sim_status).text;
        if(loopback_preflighting)test="LOOPBACK TEST · "+status;
        else if(loopback_start())test="LOOPBACK TEST · "+status;
        else if(snapshot.loopback_test&&snapshot.active)test="LOOPBACK TEST · "+status;
        else if(!validation_error.empty())test=validation_error;
        else if(mode=="loopback") {
            test=last_loopback_status.empty()?"No loopback test result yet.":"LOOPBACK TEST · "+last_loopback_status;
            if(last_loopback_snr) {
                const auto& measured=*last_loopback_snr;
                test+="\nLast signal SNR ≈ "+number(measured.db)+" dB · pre-test noise "+
                    number(measured.reference_noise_dbfs)+" dBFS over "+number(measured.reference_bandwidth_hz,0)+" Hz";
            }
        }
        else if(mode=="simulation")
            test=snapshot.simulated?"SIMULATION · "+(snapshot.error.empty()?snapshot.status:snapshot.error):
                "No simulation result yet.";
        else if(snapshot.active&&!snapshot.simulated)
            test=std::string("LIVE AUDIO · ")+(snapshot.error.empty()?snapshot.status:snapshot.error);
        else test="LIVE AUDIO · no active audio session.";
    }
    bool live_if() const {
        return satellite_if&&live_audio_mode()&&!radio_waiting();
    }
    std::string radio_tuning_note() const {
        auto note="RF tuning allowance ±"+number(rf_tuning_allowance_hz.value_or(0.),0)+" Hz";
        if(live_if())
            note+=" · Satellite WideIF ±"+number(if_radius_hz,0)+" Hz";
        else if(declared_effects.ssb_capture_offset_hz>0.)
            note+=" · SSB audio acquisition ±"+number(declared_effects.ssb_capture_offset_hz,0)+" Hz";
        return note;
    }
    void describe_waveform(const fast::Profile& p) {
        const auto payload=expected_modem_rate_label(expected_modem_bitrate(p,f(F::fast_encryption).selected=="private"));
        const auto bandwidth=fast::occupied_bandwidth_hz(p);
        const auto reference=fast::expected_snr_reference_band(p.channel).bandwidth_hz();
        const auto reference_snr=settings.expected_snr_db;
        auto& diagnostics=f(F::fast_diagnostics).text;
        diagnostics="Steady est. "+payload;
        std::string capacity;
        if(expected_budget)capacity=expected_modem_rate_label(expected_budget->capacity_bps);
        else if(reference_snr)capacity=expected_modem_rate_label(fast::shannon_capacity_bps(p,*reference_snr));
        if(!capacity.empty())diagnostics+=" · Shannon–Hartley "+capacity;
        if(manual_waveform)diagnostics+=" · Manual waveform";
        diagnostics+=" · BW "+number(bandwidth,0)+" Hz";
        if(rf_tuning_allowance_hz)
            diagnostics+=" · RF tuning allowance ±"+number(*rf_tuning_allowance_hz,0)+" Hz";
        if(live_if())
            diagnostics+=" · Satellite WideIF ±"+number(if_radius_hz,0)+" Hz";
        else if(p.channel==fast::Channel::ssb&&rf_tuning_allowance_hz&&*rf_tuning_allowance_hz>fast::ssb_capture_offset_limit_hz)
            diagnostics+=" · SSB audio ±"+number(declared_effects.ssb_capture_offset_hz,0)+" Hz";
        auto& detail=f(F::fast_detail).text;
        detail+="\nLDPC frame: "+std::to_string(p.ldpc_frame_bits)+
            " bits · Steady modem payload: "+payload+" · excludes startup, quiet and compression";
        if(p.burst_parity_cycles) {
            detail+="\nBurst repair · "+std::to_string(p.burst_data_cycles)+" source cycles + "+
                std::to_string(p.burst_parity_cycles)+" parity cycles";
            if(fast::detail::uses_long_cable_burst(p))
                detail+=" · full reserve over 25 MB encoded · one repair from 32 source cycles below";
        }
        if(expected_budget) {
            const auto& budget=*expected_budget;
            const auto loss=budget.bandwidth_loss_percent;
            detail+="\nGenerous theoretical estimate · "+number(budget.declared_snr_db,0)+" dB declared · "+
                number(budget.design_snr_db,2)+" dB design SNR · "+
                number(loss,loss==std::round(loss)?0:1)+"% bandwidth loss";
            if(budget.total_carriers>1)
                detail+=" ("+std::to_string(budget.lost_carriers)+" of "+
                    std::to_string(budget.total_carriers)+" carriers budgeted lost)";
            if(fast::fsk::parallel::matches_single(p))
                detail+="\nThe receiver budget charges the loss to the weaker tone.";
            detail+="\nShannon–Hartley ideal · "+capacity+" over "+
                number(budget.usable_bandwidth_hz,1)+" Hz modeled usable bandwidth.";
        } else if(reference_snr) {
            detail+="\nShannon–Hartley ideal · "+capacity+" over "+number(bandwidth,1)+" Hz occupied · "
                "Assumes flat noise and equal received signal power.";
        }
        if(manual_waveform) {
            if(reference_snr)
                detail+="\nManual waveform · "+number(*reference_snr,0)+
                    " dB expected SNR over "+number(reference,0)+" Hz reference bandwidth for admission.";
            else detail+="\nManual waveform · Expected SNR unspecified.";
            detail+="\nBoth peers must match profile, modulation, symbol rate, coding and encryption.";
        } else if(!expected_budget) {
            detail+="\nAuto preset · "+number(*reference_snr,0)+" dB SNR (assumed) over "+number(reference,0)+
                " Hz reference bandwidth · occupied "+number(bandwidth,1)+" Hz";
            detail+="\n"+resolved_preset(p.channel,ofdm_policy()).note;
            detail+="\nEstimated rate is not measured throughput or receiver qualification. Actual reliability requires link testing.";
        }
    }
    void describe_next_waveform() {
        const auto& p=settings.profile;
        const bool waveform_ready=receiver_ready();
        // A rejected draft leaves the last valid profile in settings for UI
        // editing. Only an admitted draft has a prospective waveform and rate.
        f(F::fast_detail).text="Next: "+std::string(fast::channel_name(p.channel));
        if(waveform_ready) {
            const auto constellation=fast::uses_cable_apsk(p)?cable_apsk_label(p):std::to_string(p.constellation)+"-QAM";
            const auto waveform=p.modulation==fast::ModulationFamily::fsk?
                std::to_string(p.fsk_tones)+"-FSK · "+(p.fsk_groups>1?
                    std::to_string(p.fsk_groups)+" parallel groups · ":"")+
                    number(p.fsk_spacing_hz,2)+" Hz tone spacing · "+
                    number(p.symbol_rate,4)+" symbols/s":p.acoustic_ofdm?
                "OFDM · "+constellation+" · "+number(fast::occupied_lower_hz(p),0)+"–"+number(fast::occupied_upper_hz(p),0)+" Hz · "+
                    number(1000.*p.ofdm_receiver_memory_samples/p.sample_rate)+" ms equalizer memory · "+
                    number(1000.*p.ofdm_fft_size/p.sample_rate)+" ms blocks":
                "Single carrier · "+constellation+" · "+
                    number(p.symbol_rate,p.symbol_rate<10?4:p.symbol_rate<64?3:p.symbol_rate<1000?2:0)+
                    " symbols/s · "+number(p.carrier_hz,0)+" Hz carrier";
            f(F::fast_detail).text+=" · "+waveform+" · "+number(p.sample_rate,0)+" Hz audio · "+
                (f(F::fast_encryption).selected=="private"?"Serpent + AES-CBC + HMAC":
                 f(F::fast_encryption).selected=="amateur_auth"?"AMATEUR zeros + Fast signing suite":"AMATEUR zeros");
            if(p.ofdm_long_delay) {
                const auto observations=fast::acoustic_ofdm::long_delay_observation_count(p);
                if(observations>1)f(F::fast_detail).text+=" · "+std::to_string(observations)+
                    " observations per coded label";
            }
            else if(p.ofdm_interleaved)f(F::fast_detail).text+=" · two observations per coded label";
            else if(p.fsk_observations>1)f(F::fast_detail).text+=" · "+std::to_string(p.fsk_observations)+
                " observations per coded label";
        } else f(F::fast_detail).text+=" · waveform unavailable";
    }
    void refresh() {
        if(suite_preview)return;
        const bool edit=editable();
        bool supports_disabled=true;
        if(!manual_waveform) {
            try {(void)resolved_expected(settings.profile.channel,fast::OfdmPolicy::disabled,
                                         f(F::fast_expected_snr).selected);}
            catch(const std::exception&) {supports_disabled=false;}
        }
        auto& ofdm_options=f(F::fast_ofdm).options;
        for(auto& option:ofdm_options)if(option.id=="disabled") {
            option.enabled=supports_disabled;
            option.label=supports_disabled?"Force Disable":"Force Disable · unsupported at this SNR";
        }
        for(const auto field:{F::fast_profile,F::fast_expected_snr,F::fast_symbol_rate,F::fast_constellation,F::fast_coding,F::fast_fec,F::fast_depth,F::fast_ofdm,F::fast_device,F::fast_mono,F::fast_volume,F::fast_encryption,F::fast_pure_ciphertext,F::fast_line_code,F::fast_differential,F::fast_timing_marker,F::fast_terminator_marker,F::fast_preamble_marker,F::fast_source,F::fast_text,F::fast_file,F::fast_epoch})f(field).enabled=edit;
        f(F::fast_mark_tape).enabled=edit&&!suite&&developer_mode;
        f(F::fast_receive_time).visible=developer_mode;
        f(F::fast_receive_time).checked=clock_probe_running||clock_armed||clock_set_running;
        f(F::fast_receive_time).enabled=receive_time_request_allowed()&&clock_control.check&&clock_control.set&&
            (f(F::fast_receive_time).checked||(edit&&!clock_worker.joinable()));
        if(expected_budget)for(const auto field:waveform_fields)f(field).enabled=false;
        if(fast::uses_cable_apsk(settings.profile))
            for(const auto field:{F::fast_symbol_rate,F::fast_coding,F::fast_fec,F::fast_depth})f(field).enabled=false;
        f(F::fast_exclusive).enabled=edit&&audio::exclusive_supported()&&!radio_audio;
        const auto mode=f(F::fast_simulation).selected;
        const bool simulated=mode=="simulation";
        f(F::fast_simulation).enabled=edit&&!simulation_only;
        f(F::fast_suite_log).enabled=!closing;
        f(F::fast_suite_noise).enabled=edit&&!suite&&mode!="live";
        f(F::fast_suite_noise).disabled_text=mode=="live"?"Simulation and Live loopback only":"";
        auto& link_preset=f(F::fast_sim_link_preset);
        link_preset.enabled=edit&&simulated;
        link_preset.disabled_text=simulated?"":"Simulation only";
        const auto budget_field=[&](F field) {
            const bool manual=link_preset.selected=="manual";
            f(field).enabled=edit&&simulated&&manual;
            f(field).disabled_text=simulated?"":"Simulation only";
        };
        for(const auto field:simulation_budget_numbers)budget_field(field);
        budget_field(F::fast_sim_noise_spectrum);
        for(const auto field:declaration_choices)f(field).enabled=edit;
        for(const auto field:declaration_numbers)f(field).enabled=edit;
        const auto channel=settings.profile.channel;
        f(F::fast_sim_spread).visible=channel!=fast::Channel::wire;
        f(F::fast_sim_margin).visible=developer_mode;
        f(F::fast_sim_shift_hz).visible=developer_mode||fast::radio_audio_channel(channel);
        refresh_status();
        f(F::fast_key).enabled=edit&&f(F::fast_encryption).selected=="private";
        f(F::fast_key_path).enabled=f(F::fast_encryption).selected=="private"||f(F::fast_encryption).selected=="amateur_auth";
        f(F::fast_text).visible=f(F::fast_source).selected=="text";
        f(F::fast_file).visible=!f(F::fast_text).visible;
        update_qr();
        const auto& p=settings.profile;
        const bool waveform_ready=receiver_ready();
        describe_next_waveform();
        if(waveform_ready&&p.generous_preamble) {
            const auto baud=p.acoustic_ofdm?static_cast<double>(p.sample_rate)/p.ofdm_fft_size:p.symbol_rate;
            const auto extra=20*(fast::preamble_reserve_fifths(p)-5);
            f(F::fast_detail).text+="\nPre-data training: "+number(fast::preamble_symbols(p)/baud,3)+
                " s · "+std::to_string(extra)+"% Generous reserve, rounded up";
        } else if(waveform_ready||p.extended_training)
            f(F::fast_detail).text+="\nPre-data training: at least "+
                std::to_string(fast::minimum_preamble_seconds(p))+" s";
        if(!waveform_ready&&mode!="loopback")f(F::fast_detail).text+="\nReceiver assumptions need correction before starting.";
        else if(mode=="live")f(F::fast_detail).text+="\nLive audio · Uses declared receiver bounds with captured audio.";
        else if(mode=="simulation")f(F::fast_detail).text+="\nSimulation applies the declared channel effects.";
        if(mode=="loopback") {
            f(F::fast_detail).text+=std::string("\nLOOPBACK TEST")+
                (declaration_error.empty()?"":" blocked")+" · sends the selected Console "+
                std::string(f(F::fast_source).selected=="text"?"text":"file")+
                " or generates filler with Transmit noise. Applies declared effects.\nUses TX volume · ";
            f(F::fast_detail).text+=waveform_ready&&p.modulation==fast::ModulationFamily::fsk?
                "preflights the XZ source and tail with source-derived audio and elapsed-time limits up to 1200 s.":
                "source-derived audio and elapsed-time limits up to 1200 s, including preparation and receiver guards.";
        }
        const bool active_loopback=snapshot.active&&snapshot.loopback_test;
        const bool active_noise=snapshot.active&&snapshot.transmitting&&snapshot.noise;
        const auto loopback_stage=snapshot.force_stopping_noise?"Stopping noise":stopping_loopback?"Stopping loopback test":
            snapshot.finishing_noise?"Finishing noise":
            snapshot.loopback_stage.empty()?"Loopback test":snapshot.loopback_stage;
        f(F::fast_progress).text=pending_start!=C::none?"WAITING FOR AUDIO":
            active_loopback?loopback_stage:transfer_stage(snapshot);
        f(F::fast_progress).text+=" · "+std::to_string(snapshot.source_bytes)+" source bytes · "+std::to_string(snapshot.intervals)+" intervals · "+number(snapshot.elapsed_seconds)+" s";
        if(active_loopback&&receiving_profile.sample_rate)f(F::fast_progress).text+="\nTX queued "+
            number(static_cast<double>(snapshot.transmitted_samples)/receiving_profile.sample_rate)+" s · RX captured "+
            number(static_cast<double>(snapshot.captured_samples)/(snapshot.capture_sample_rate?
                snapshot.capture_sample_rate:receiving_profile.sample_rate))+" s";
        auto& rate=f(F::fast_rate).text;
        rate=waveform_ready?"Gross: "+number(fast::gross_bitrate(p)/1000)+" kbit/s\n":"";
        rate+=std::string(snapshot.simulated||snapshot.loopback_test?"Replay processing: ":"Measured source: ")+
            number(snapshot.goodput_bps/1000)+" kbit/s";
        const auto size=f(F::fast_text).visible?std::optional<std::uint64_t>(f(F::fast_text).text.size()):file_size;
        if(estimate_key.empty()) {
            source_estimate.reset();estimate_key="cached";
            if(waveform_ready&&mode!="loopback"&&size&&*size<=settings.quota_bytes)try {
                const bool encrypted=f(F::fast_encryption).selected=="private";
                const bool signed_mode=f(F::fast_encryption).selected=="amateur_auth";
                if(f(F::fast_text).visible) {
                    const auto input=fast::prepare_xz_text(f(F::fast_text).text,settings.quota_bytes);
                    source_estimate=fast::estimate_transmission(p,encrypted,input.encoded.size(),signed_mode,
                        settings.mark_tape,input.source_description());
                    source_estimate->source_bps=8.*static_cast<double>(input.source_bytes)/source_estimate->seconds;
                } else {
                    source_estimate=fast::estimate_transmission_upper_bound(p,encrypted,attachment_encoded_upper_bound(),
                        signed_mode,settings.mark_tape,{*size,true});
                    source_estimate->source_bps=8.*static_cast<double>(*size)/source_estimate->seconds;
                }
            }catch(const Error&) {} // A draft estimate cannot interrupt reception.
        }
        f(F::fast_airtime).text=mode=="loopback"?"Loopback test · selected source":waveform_ready&&source_estimate?
            std::string(f(F::fast_text).visible?"Transmit ≈ ":"Transmit ≤ ")+number(source_estimate->seconds)+" s":"Transmit time —";
        if(waveform_ready&&source_estimate&&mode!="loopback"&&!active_noise)
            rate+=" · Estimated source: "+number(source_estimate->source_bps/1000)+" kbit/s";
        if(active_loopback)f(F::fast_airtime).text=loopback_stage+" · "+number(snapshot.elapsed_seconds,0)+" s elapsed";
        else if(active_noise)f(F::fast_airtime).text=
            std::string(snapshot.force_stopping_noise?"Stopping noise":snapshot.finishing_noise?"Finishing noise":"Transmitting noise")+" · "+
            number(snapshot.elapsed_seconds,0)+" s elapsed";
        else if(snapshot.active&&snapshot.transmitting&&snapshot.estimated_seconds>0)f(F::fast_airtime).text=
            std::string(snapshot.simulated?"Simulating ":"Transmitting ")+
            number(snapshot.transmit_fraction*100,0)+"% · ≈ "+
            number(snapshot.estimated_seconds*(1-snapshot.transmit_fraction))+
            (snapshot.simulated?" s audio left":" s left");
        if(snapshot.estimated_seconds>0&&!snapshot.loopback_test)
            f(F::fast_progress).text+=" · "+number(snapshot.transmit_fraction*100,1)+"% · "+number(snapshot.estimated_seconds)+" s estimated total";
        const auto now=fast::Telemetry::Clock::now();
        const auto& input=snapshot.diagnostics;
        const bool current_rx=input&&snapshot.active&&!input->transmitting&&
            (fresh_input(*input,now)||(snapshot.simulated&&input->waveform_count));
        std::string opening;
        if(current_rx&&!snapshot.intervals) {
            opening=input->acquired?"Opening verified · awaiting DATA":fast::opening_status(input->opening.stage);
            if(input->opening.carrier_error_hz&&std::isfinite(*input->opening.carrier_error_hz))
                opening+=" · carrier "+number(*input->opening.carrier_error_hz,2)+" Hz";
            if(input->opening.clock_error_ppm&&std::isfinite(*input->opening.clock_error_ppm))
                opening+=" · clock "+number(*input->opening.clock_error_ppm,1)+" ppm";
        }
        if(const auto measured=loopback_signal_snr(snapshot,now)) {
            const auto age=static_cast<double>(input->samples-measured->observation_sample)/input->sample_rate;
            f(F::fast_snr).text="Last loopback signal SNR ≈ "+number(measured->db)+" dB · "+
                bandwidth_khz(measured->reference_bandwidth_hz)+" kHz ref · "+number(age)+" s of capture ago";
        } else if(current_rx) {
            f(F::fast_snr).text="Input RMS "+number(20*std::log10(std::max(1e-6,static_cast<double>(input->waveform_rms))))+" dBFS";
            if(!opening.empty())f(F::fast_snr).text+=" · "+opening;
        } else f(F::fast_snr).text="Receive level —";
        if(snapshot.active&&(snapshot.listening||snapshot.loopback_test)&&snapshot.capture_sample_rate&&settings.exclusive) {
            auto& level=f(F::fast_snr).text;
            if(snapshot.capture_gain_active&&snapshot.capture_gain_db) {
                level+=" · Auto input gain "+number(*snapshot.capture_gain_db,1)+" dB";
                append_capture_gain_status(level,snapshot);
            } else level+=" · Auto input gain unavailable";
        }
        if(waveform_ready) describe_waveform(p);
        else f(F::fast_diagnostics).text="Waveform unavailable";
        f(F::fast_tracking).text=snapshot.intervals&&(!snapshot.transmitting||snapshot.simulated||snapshot.loopback_test)?
            "RX EVM "+number(snapshot.evm*100,2)+"% · carrier "+number(snapshot.carrier_error_hz,2)+" Hz\nClock error "+number(snapshot.clock_error_ppm,2)+" ppm":
            "RX tracking · awaiting received intervals";
        if(!opening.empty()) {
            const auto dbfs=[](double amplitude) {return number(20*std::log10(std::max(1e-6,amplitude)),0);};
            f(F::fast_tracking).text="Input RMS "+dbfs(input->waveform_rms)+" dBFS · peak "+dbfs(input->waveform_peak)+" dBFS"+
                (input->waveform_peak>=.999?" · CLIPPING":"")+"\n"+opening;
        }
        f(F::fast_correction).text="RS: "+std::to_string(snapshot.corrected_bytes)+" corrected bytes · "+std::to_string(snapshot.erased_bytes)+" erasures";
        f(F::fast_correction).text+="\nLDPC: "+std::to_string(snapshot.ldpc_frames)+" blocks · "+std::to_string(snapshot.ldpc_failed_frames)+" unconverged · "+std::to_string(snapshot.ldpc_changed_bits)+" changed bits";
        f(F::fast_auth).text=integrity_label(snapshot);
        f(F::fast_progress).text_tone=snapshot.complete?ui::TextTone::data:ui::TextTone::normal;
    }
    void inspect_file() {
        std::error_code error;const auto size=std::filesystem::file_size(path_from_text(f(F::fast_file).text),error);
        file_size=error?std::nullopt:std::optional<std::uint64_t>(size);invalidate_source_estimates();
    }
    void start_transfer(C command) {
        // A worker may finish after the last UI poll. Retain its final result
        // before launch replaces the Session snapshot and reception identity.
        observe_snapshot(session.poll());
        const bool noise=command==C::fast_transmit_noise;
        std::optional<PendingLoopback> loopback;
        if(transmit_command(command)&&pending_loopback) {
            loopback=std::move(pending_loopback);pending_loopback.reset();
        } else if(command==C::fast_transmit&&f(F::fast_simulation).selected=="loopback") {
            loopback=loopback_request();
            if(loopback->settings.profile.modulation==fast::ModulationFamily::fsk)
                throw Error("Fast FSK loopback requires its completed local source preflight");
        }
        if(loopback&&!noise&&loopback->settings.profile.modulation==fast::ModulationFamily::fsk&&!loopback->budget)
            throw Error("Fast FSK loopback requires a validated local source budget");
        std::optional<fast::Settings> monitor;
        if(command==C::fast_listen) {
            monitor=std::move(pending_monitor_settings);pending_monitor_settings.reset();
            if(!monitor)throw Error("Fast receive start has no validated settings");
            if(satellite_if) {
                monitor->satellite_if=satellite_if;
                monitor->satellite_if_radius_hz=if_radius_hz;
            }
        }
        if(loopback) {
            if(!shellcode_mode)loopback->settings.shellcode_mode=false;
            if(!clock_armed)loopback->settings.receive_time=false;
        }
        const auto* captured=loopback?&loopback->settings:monitor?&*monitor:nullptr;
        const auto configured=captured?*captured:effective_settings(!live_audio_mode());
        session.configure(configured);plots.begin_stream();current_history.clear();current_transmitting=transmit_command(command);
        receive_virtual_endpoint=command==C::fast_listen&&!loopback&&
            f(F::fast_simulation).selected=="live"?
            datapump::virtual_radio::endpoint():std::shared_ptr<datapump::virtual_radio::Endpoint>{};
        const bool live_send=current_transmitting&&command==C::fast_transmit&&
            f(F::fast_simulation).selected=="live"&&!loopback&&
            (f(F::fast_source).selected=="text"||f(F::fast_source).selected=="file");
        submitted_text_playback=live_send&&f(F::fast_source).selected=="text";
        submitted_text=submitted_text_playback?f(F::fast_text).text:std::string{};
        submitted_virtual_endpoint=live_send?datapump::virtual_radio::endpoint():nullptr;
        submitted_source_bits=0;
        if(submitted_virtual_endpoint) {
            // The editor already inspected this file. Diagnostic bookkeeping
            // never needs a second filesystem access at transmit time.
            const auto bytes=submitted_text_playback?submitted_text.size():file_size.value_or(0);
            if(bytes<=std::numeric_limits<std::uint64_t>::max()/8)submitted_source_bits=bytes*8;
        }
        show_transmit_tape_time=false;
        stopping_loopback=false;
        receiving_profile=captured?captured->profile:settings.profile;
        if(current_transmitting) {
            // The operator owns PTT. A route change can cancel this send but
            // cannot replace an in-flight lease or release it before playback
            // stops. A failed launch releases the local lease immediately.
            std::shared_ptr<matrix_ui::Ic7100PcmLease> lease;
            if(live_audio_mode()&&radio_audio&&radio_can_play&&satellite_drive)
                lease=satellite_drive->prepare(configured.device,configured.transmit_gain);
            if(loopback) {
                last_loopback_snr.reset();
                if(noise)session.test_loopback_noise(loopback->channel);
                else if(loopback->text_source)session.test_loopback_text(loopback->channel,loopback->text,loopback->budget);
                else session.test_loopback_file(loopback->channel,loopback->path,loopback->budget);
            }
            else if(noise)session.transmit_noise();
            else if(f(F::fast_source).selected=="text")session.transmit_text(f(F::fast_text).text);
            else session.transmit(path_from_text(f(F::fast_file).text));
            playback_lease=std::move(lease);
            if(suite&&suite->waiting)suite->started=true;
        }
        else session.listen();
        clock_session_armed=clock_armed&&captured&&captured->receive_time;
        show_transmit_tape_time=current_transmitting&&f(F::fast_simulation).selected=="live";
        observe_snapshot(session.poll());
    }
    void request(C command,ui::ServiceKind kind,std::string title,std::string value={}) {
        const auto id=++service_id;
        const auto* entry=command==C::fast_save?selected_file_entry():nullptr;
        auto file=entry?entry->file():command==C::fast_copy_signal?selected_signal():nullptr;
        pending.emplace(id,Pending{command,std::move(file),f(F::fast_encryption).selected,entry&&entry->sent_file});
        services.push_back({id,kind,std::move(title),std::move(value)});
    }
    void show_key_path(const std::filesystem::path& path,const std::string& warning,const std::string& suffix={}) {
        f(F::fast_key_path).text=(warning.empty()?std::string():"WARNING: OS-only entropy — ")+path_text(path)+suffix;
    }
    void apply_loaded_key(Loaded result) {
        if(result.amateur) {
            settings.amateur_key=result.signing_key;
            show_key_path(result.path,{},result.generated?" (signing credential with .pub verification file)":
                result.signing_key&&result.signing_key->can_sign()?" (signing credential)":" (trusted verification credential)");
            amateur_key_display=f(F::fast_key_path).text;
            settings_changed();
            status_message=result.signing_key&&result.signing_key->can_sign()?
                "AMATEUR authentication key ready for signing and verification.":
                "Trusted AMATEUR public key ready to verify asymmetric signatures.";
            return;
        }
        keys=std::move(result.keys);
        auto& key=f(F::fast_key);key.options.clear();key.selected.clear();
        for(std::size_t i=0;i<keys.size();++i)key.options.push_back({std::to_string(i),keys[i].name+" - "+path_text(result.path)+(result.warning.empty()?"":" (WARNING: OS-only entropy)")});
        settings.key.reset();
        if(!keys.empty()) {key.selected="0";settings.key=keys.front().key;}
        settings.private_signing_key=std::move(result.signing_key);
        settings_changed();show_key_path(result.path,result.warning,result.generated?" (with .pub verification file)":"");
        private_key_display=f(F::fast_key_path).text;
        status_message=result.warning.empty()?"Fast key ready. Enter text or select a file.":"WARNING: "+result.warning;
    }
    void discard_pending_key() {
        if(!pending_generated)return;
        show_key_path(pending_generated->path,pending_generated->warning," (saved; selection cancelled)");
        pending_generated.reset();
    }
    void load(std::filesystem::path path,bool generate,std::uint64_t completion_id=0) {
        discard_pending_key();
        const bool amateur=f(F::fast_encryption).selected=="amateur_auth";
        if(generate&&!amateur&&radio_waiting())throw Error("Waiting for radio audio");
        key_loading=true;status_message=generate?(amateur?"Generating AMATEUR signing and verification keyfiles…":
            "Generating Fast private keyfile and its .pub verification file…"):"Loading fast keyfile…";
        auto input_device=effective_audio_device();
        if(input_device.empty())input_device="default";
        const bool exclusive=settings.exclusive;
        entropy_device_reserved.store(generate&&!amateur,std::memory_order_release);
        try {worker=execution::Task([this,path=std::move(path),generate,completion_id,input_device,exclusive,amateur](std::stop_token stop) {
            struct ReleaseEntropyReservation {
                std::atomic_bool& reserved;
                ~ReleaseEntropyReservation(){reserved.store(false,std::memory_order_release);}
            } release_entropy{entropy_device_reserved};
            Loaded result;result.path=path;result.completion_id=completion_id;result.generated=generate;result.amateur=amateur;
            try {
                if(stop.stop_requested())throw Error("Operation cancelled");
                if(amateur) {
                    if(generate) {
                        auto key=fast::AmateurKey::generate();
                        if(stop.stop_requested())throw Error("Operation cancelled");
                        key.save_pair(path);
                        result.created=true;
                        result.signing_key=std::move(key);
                    } else result.signing_key=fast::load_amateur_key(path);
                } else {
                    if(generate) {
                        KeyfileGenerationOptions generation;
                        generation.audio=[this,source=audio::keyfile_audio_source(input_device,exclusive)]
                            (AudioEntropySink& sink,std::stop_token token) {
                            ReleaseEntropyReservation release{entropy_device_reserved};
                            source(sink,token);
                        };
                        generation.stop=stop;
                        generation.allow_audio_fallback=true;
                        generation.progress=[this](std::string_view stage) {
                            std::lock_guard lock(mutex);key_progress=std::string(stage);
                        };
                        result.warning=fast::create_signing_keyring(path,{"Fast"},std::nullopt,generation).warning;
                        result.created=true;
                    }
                    if(stop.stop_requested())throw Error("Operation cancelled");
                    auto ring=fast::load_signing_keyring(path);
                    result.keys=std::move(ring.entries);
                    result.signing_key=std::move(ring.signing_key);
                }
                if(stop.stop_requested())throw Error("Operation cancelled");
            }
            catch(const std::exception& e) {result.error=e.what();}
            std::lock_guard lock(mutex);loaded=std::move(result);
        });}catch(...) {
            entropy_device_reserved.store(false,std::memory_order_release);key_loading=false;
            throw;
        }
    }
};
Controller::Controller(std::function<bool()> acquire,bool simulation_only,std::optional<ClockControl> clock_control)
    :impl_(std::make_unique<Impl>(std::move(acquire),simulation_only,
        clock_control?std::move(*clock_control):system_clock_control())) {}
Controller::Controller(const Impl& draft):impl_(std::make_unique<Impl>(draft)) {}
Controller::~Controller() {close();}
void Controller::calculate_suite_estimates(std::stop_token stop) {
    auto& p=*impl_;
    const auto security=p.f(F::fast_encryption).selected;
    const bool is_text=p.f(F::fast_source).selected=="text";
    const bool loopback=p.f(F::fast_simulation).selected=="loopback";
    if(loopback&&!is_text&&p.file_size==0) {
        for(auto scope:suite_scopes)p.suite_estimates[scope]="no runnable cases";
        return;
    }
    const auto& text=p.f(F::fast_text).text;
    std::uint64_t encoded_size;
    fast::SourceDescription source{};
    try {
        if(is_text) {
            const auto input=fast::prepare_xz_text(text,p.settings.quota_bytes,stop);
            encoded_size=input.encoded.size();source=input.source_description();
        } else {
            encoded_size=p.attachment_encoded_upper_bound();source={*p.file_size,true};
        }
    } catch(const Error&) {
        for(auto scope:suite_scopes)p.suite_estimates[scope]="time unavailable";
        return;
    }
    const bool public_attachment_text=is_text&&security=="amateur_zeros"&&source.attachment;
    const bool encrypted=security=="private",signed_mode=security=="amateur_auth";
    for(auto scope:suite_scopes) {
        if(stop.stop_requested())return;
        auto [found,inserted]=p.suite_waveforms.try_emplace(scope);
        auto& waveforms=found->second;
        if(inserted) {
            // Text and file size edits can reuse the admitted waveforms.
            Controller draft(p);
            auto& candidate=*draft.impl_;
            auto plan=candidate.suite_plan(scope);
            const auto choose=[&](F field,const std::string& id){draft.select(field,id);};
            while(const auto test=candidate.next_suite_case(scope,plan,choose)) {
                execution::checkpoint();
                if(stop.stop_requested())return;
                if(candidate.configure_suite_case(scope,*test,choose).empty())
                    waveforms.push_back({candidate.settings.profile,candidate.simulation_settings});
            }
        }
        double seconds=0.;
        bool estimate_failed=false;
        for(const auto& [profile,effects]:waveforms) {
            execution::checkpoint();
            if(stop.stop_requested())return;
            if(public_attachment_text&&(!p.shellcode_mode||!fast::public_audio_transfer_profile(profile.channel)))continue;
            try {
                const auto estimate=is_text?
                    fast::estimate_transmission(profile,encrypted,encoded_size,signed_mode,p.settings.mark_tape,source):
                    fast::estimate_transmission_upper_bound(profile,encrypted,encoded_size,signed_mode,p.settings.mark_tape,source);
                if(loopback&&is_text) {
                    // Exact size lets us exclude cases that fail loopback
                    // preflight before any audio. A file bound cannot do this.
                    try {seconds+=fast::loopback_budget(profile,effects,estimate,p.settings.mark_tape).estimated_seconds;}
                    catch(const Error&) {continue;}
                } else if(loopback)seconds+=std::min(estimate.seconds,static_cast<double>(fast::max_loopback_audio_seconds));
                else seconds+=estimate.seconds;
            } catch(const Error&) {
                estimate_failed=true;
                break;
            }
        }
        p.suite_estimates[scope]=estimate_failed?"time unavailable":seconds>0.?
            std::string(is_text?"≈ ":"≤ ")+suite_duration(seconds)+" audio":"no runnable cases";
    }
}
void Controller::poll_suite_estimates() {
    auto& p=*impl_;
    if(p.suite_estimate_worker.joinable()) {
        std::optional<Impl::SuiteEstimateResult> result;
        {std::lock_guard lock(p.mutex);result.swap(p.suite_estimate_result);}
        if(!result)return;
        const bool cancelled=p.suite_estimate_worker.get_stop_token().stop_requested();
        p.suite_estimate_worker.join();
        if(!cancelled) {
            // Source edits leave the admitted waveforms reusable, but only
            // the current source may supply the estimates shown by the GUI.
            if(!result->waveforms.empty())p.suite_waveforms=std::move(result->waveforms);
            if(result->generation==p.suite_estimate_generation) {
                p.suite_estimates=std::move(result->estimates);
                for(auto scope:suite_scopes)p.suite_estimates.try_emplace(scope,"time unavailable");
                ++p.revision;
            }
        }
    }
    if(!std::exchange(p.suite_estimate_requested,false)||p.closing||p.suite||
       !p.suite_estimates.empty()||!p.source_ready())return;

    try {
        auto draft=std::unique_ptr<Controller>(new Controller(p));
        draft->impl_->suite_waveforms=p.suite_waveforms;
        const auto generation=p.suite_estimate_generation;
        p.suite_estimate_worker=execution::Task([&p,generation,draft=std::move(draft)](std::stop_token stop) mutable {
            Impl::SuiteEstimateResult result{generation,{},{}};
            try {
                if(!stop.stop_requested())draft->calculate_suite_estimates(stop);
                result.waveforms=std::move(draft->impl_->suite_waveforms);
                result.estimates=std::move(draft->impl_->suite_estimates);
            } catch(const std::exception&) {
                // A failed estimate must leave the suite and the current
                // modem draft usable. The polling owner supplies the label.
            }
            draft.reset();
            std::lock_guard lock(p.mutex);
            p.suite_estimate_result.emplace(std::move(result));
        });
    } catch(const std::exception&) {
        for(auto scope:suite_scopes)p.suite_estimates[scope]="time unavailable";
        ++p.revision;
    }
}
void Controller::advance_suite() {
    auto& p=*impl_;
    if(!p.suite||p.closing)return;
    auto& run=*p.suite;
    if(run.simulations) {
        advance_simulation_suite();
        return;
    }
    if(run.waiting) {
        if(p.pending_start==C::fast_transmit||p.loopback_preflighting||(run.started&&p.snapshot.active))return;
        p.log_suite_result();
    }
    const bool more=run.plan.more();
    if(more&&p.f(F::fast_suite_log).text.size()>ui::fast_suite_log_byte_limit-run.finish_room()-2*suite_result_room)
        run.log_full=true;
    if(run.cancelled||run.log_full||!more) {
        p.finish_suite();
        return;
    }

    // Use the real dropdown handlers and the ordinary send action. While
    // doing so the frontend is still locked to the externally visible suite.
    p.selecting_suite_case=true;
    const auto choose=[this](F field,const std::string& id){select(field,id);};
    const auto test=p.next_suite_case(run.scope,run.plan,choose);
    if(!test) {
        p.selecting_suite_case=false;
        return;
    }
    const auto title="Case "+std::to_string(run.attempts+run.skipped+1)+" · "+p.option_label(F::fast_profile)+
        " · "+p.option_label(F::fast_sim_spread,test->spread)+" · "+p.option_label(F::fast_expected_snr,test->expected);
    run.case_title=title;
    p.f(F::fast_suite_status).text=title;
    if(!p.append_suite_log("\n"+title)) {
        p.selecting_suite_case=false;
        p.finish_suite();
        return;
    }
    const auto unavailable=p.configure_suite_case(run.scope,*test,choose);
    if(!unavailable.empty()) {
        ++run.skipped;
        p.append_suite_log("SKIPPED · "+received_row_text(unavailable));
    } else if(p.append_suite_log(p.suite_configuration())&&
              p.f(F::fast_suite_log).text.size()<=ui::fast_suite_log_byte_limit-run.finish_room()-run.result_room()) {
        ++run.attempts;
        run.waiting=true;
        activate(C::fast_transmit);
    } else run.log_full=true;
    p.selecting_suite_case=false;
}
void Controller::advance_simulation_suite() {
    auto& p=*impl_;
    auto& run=*p.suite;
    auto& jobs=*run.simulations;
    if(!jobs.draft&&!run.cancelled&&!run.log_full) {
        p.size_suite_simulations(jobs);
        jobs.draft.reset(new Controller(p));
    }

    for(auto& item:jobs.cases) {
        if(!item.session)continue;
        const auto snapshot=item.session->poll();
        if(snapshot.active)continue;
        jobs.log_room-=item.log_room();
        --jobs.running;
        if(Impl::suite_success(snapshot,true,snapshot.cancelled,true))++run.succeeded;
        else if(snapshot.cancelled)++jobs.cancelled;
        else ++run.failed;
        std::string row;
        if(!snapshot.cancelled)p.record_snapshot(snapshot,row,true);
        const auto& message=snapshot.error.empty()||snapshot.cancelled?snapshot.status:snapshot.error;
        item.log+="\n"+p.suite_result_text(snapshot,true,snapshot.cancelled,true,item.modulation,message,
            row.empty()?std::string{}:p.signal_label(snapshot,true));
        // Only the bounded log block waits for its turn. Signals and files
        // go straight into the existing browser's retention budget.
        item.session.reset();
        jobs.log_room+=item.log_room();
    }
    const auto flush=[&] {
        while(!jobs.cases.empty()&&!jobs.cases.front().session) {
            auto& item=jobs.cases.front();
            p.append_suite_log(item.log);
            jobs.log_room-=item.log_room();
            jobs.cases.pop_front();
        }
    };
    flush();

    if(jobs.draft&&!run.cancelled&&!run.log_full&&run.plan.more()) {
        auto& draft=*jobs.draft;
        auto& candidate=*draft.impl_;
        const auto choose=[&](F field,const std::string& id){draft.select(field,id);};
        const auto prepare_until=std::chrono::steady_clock::now()+std::chrono::milliseconds(8);
        do {
            if(jobs.running>=jobs.width)break;
            const auto log_room=ui::fast_suite_log_byte_limit-p.f(F::fast_suite_log).text.size();
            // In a nearly full log, completed blocks can wait behind an
            // earlier session without taking that session's result space.
            if(log_room<run.finish_room()+jobs.log_room+simulation_case_result_room+suite_result_room) {
                if(jobs.cases.empty())run.log_full=true;
                break;
            }
            const auto test=candidate.next_suite_case(run.scope,run.plan,choose);
            if(!test)break;
            Impl::SuiteSimulation::Case item;
            item.log="\nCase "+std::to_string(run.attempts+run.skipped+1)+" · "+
                candidate.option_label(F::fast_profile)+" · "+candidate.option_label(F::fast_sim_spread,test->spread)+
                " · "+candidate.option_label(F::fast_expected_snr,test->expected);
            if(const auto unavailable=candidate.configure_suite_case(run.scope,*test,choose);!unavailable.empty()) {
                ++run.skipped;
                item.log+="\nSKIPPED · "+received_row_text(std::string_view(unavailable).substr(0,2048));
            } else {
                ++run.attempts;
                candidate.describe_next_waveform();
                candidate.describe_waveform(candidate.settings.profile);
                item.log+="\n"+candidate.suite_configuration();
                item.modulation=candidate.settings.profile.modulation;
                try {
                    auto settings=candidate.effective_settings(true);
                    if(jobs.width>1)settings.simulation_decode_threads=1;
                    settings.simulation_file_max_bytes=jobs.file_quota;
                    auto session=std::make_unique<fast::Session>();
                    session->configure(settings);
                    if(candidate.f(F::fast_source).selected=="text")session->transmit_text(candidate.f(F::fast_text).text);
                    else session->transmit(path_from_text(candidate.f(F::fast_file).text));
                    item.session=std::move(session);
                    jobs.peak_running=std::max(jobs.peak_running,++jobs.running);
                } catch(const std::exception& error) {
                    ++run.failed;
                    item.log+="\n"+p.suite_result_text({},false,false,true,item.modulation,error.what(),{});
                }
            }
            jobs.log_room+=item.log_room();
            jobs.cases.push_back(std::move(item));
            flush();
        } while(std::chrono::steady_clock::now()<prepare_until);
    }

    if(jobs.cases.empty()&&(run.cancelled||run.log_full||!run.plan.more())) {
        p.finish_suite();
        return;
    }
    auto status=std::string(run.cancelled?"Cancelling suite":"Simulating suite")+" · "+
        std::to_string(jobs.running)+" running · "+std::to_string(run.succeeded+run.failed+jobs.cancelled)+
        " finished · "+std::to_string(run.skipped)+" skipped";
    if(status!=p.f(F::fast_suite_status).text) {
        p.f(F::fast_suite_status).text=std::move(status);
        ++p.revision;
    }
}
void Controller::poll() {
    auto& p=*impl_;
    p.poll_clock_result();
    std::optional<Impl::Loaded> loaded;
    std::optional<Impl::LoopbackPreflightResult> loopback_result;
    std::optional<std::string> key_progress;
    {std::lock_guard lock(p.mutex);loaded.swap(p.loaded);loopback_result.swap(p.loopback_result);key_progress.swap(p.key_progress);}
    const bool preflight_completed_in_time=loopback_result&&loopback_result->completed_at<p.loopback_deadline;
    if(p.loopback_preflighting&&!preflight_completed_in_time&&
       std::chrono::steady_clock::now()>=p.loopback_deadline&&!p.loopback_deadline_expired) {
        p.loopback_deadline_expired=true;p.loopback_worker.request_stop();
        p.status_message="Fast loopback source preparation reached its 1200-second limit; cancelling.";
        ++p.revision;
    }
    if(loopback_result) {
        if(p.loopback_worker.joinable())p.loopback_worker.join();
        const auto current_generation=loopback_result->generation==p.loopback_generation;
        const bool timed_out=p.loopback_deadline_expired;
        p.loopback_preflighting=false;p.loopback_deadline_expired=false;
        ++p.revision;
        if(current_generation&&!p.closing&&p.pending_start==C::fast_transmit) {
            if(timed_out) p.fail_start(C::fast_transmit,"Fast loopback source preparation exceeded the 1200-second deadline");
            else if(!loopback_result->error.empty())p.fail_start(C::fast_transmit,loopback_result->error);
            else if(!loopback_result->request||!loopback_result->request->budget)
                p.fail_start(C::fast_transmit,"Fast loopback preflight did not produce a bounded source estimate");
            else if(std::chrono::steady_clock::now()>=loopback_result->request->budget->deadline)
                p.fail_start(C::fast_transmit,"Fast loopback source-derived wall deadline expired before audio handoff");
            else {
                p.pending_loopback=std::move(loopback_result->request);
                p.acquire_deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
                // Keep an existing receiver until the bounded local source is
                // ready; the hardware handoff begins only after preflight.
                if(p.session.active())p.session.cancel();
            }
        }
    }
    if(loaded) {
        p.key_loading=false;if(p.worker.joinable())p.worker.join();
        if(loaded->completion_id) {
            auto completion_error=loaded->error;
            if(loaded->created&&!completion_error.empty())completion_error="Keyfile saved but not loaded: "+completion_error;
            if(!loaded->warning.empty()&&!completion_error.empty())completion_error+=". WARNING: "+loaded->warning;
            const auto output=loaded->generated&&loaded->created&&completion_error.empty()?
                ui::ServiceOutput::fast_key_pair:ui::ServiceOutput::standard;
            p.service_completions.push_back({loaded->completion_id,std::move(completion_error),output});
        }
        if(!p.closing) {
            if(!loaded->error.empty()) {
                if(loaded->created) {
                    p.show_key_path(loaded->path,loaded->warning," (saved; load failed)");
                    loaded->error="Keyfile saved but not loaded: "+loaded->error;
                    if(!loaded->warning.empty())loaded->error+=". WARNING: "+loaded->warning;
                }
                report_error(loaded->error);
            }
            else if(loaded->saved)p.status_message=loaded->saved_sent?"Saved complete sent bytes.":"Saved complete received bytes.";
            else {
                const auto current=p.session.poll();
                if(loaded->generated&&current.active&&current.listening) {
                    p.pending_generated=std::move(*loaded);
                    p.show_key_path(p.pending_generated->path,p.pending_generated->warning," (saved; selection pending)");
                    p.status_message="Keyfile saved; selection pending until reception ends. Open the saved keyfile to switch now.";
                } else p.apply_loaded_key(std::move(*loaded));
            }
        }
        ++p.revision;
    }
    const auto snapshot=p.session.poll();
    p.observe_snapshot(snapshot);
    p.inspect_clock_correction(snapshot);
    if(!p.closing&&!p.suite&&p.pending_generated&&!snapshot.active&&!p.session.active()) {
        auto ready=std::move(*p.pending_generated);p.pending_generated.reset();
        p.apply_loaded_key(std::move(ready));++p.revision;
    } else if(!p.closing&&p.pending_generated&&snapshot.error.empty()) {
        p.status_message="Keyfile saved; selection pending until reception ends. Open the saved keyfile to switch now.";
    }
    if(key_progress&&!loaded&&!p.closing&&p.key_loading) {
        p.status_message=*key_progress+"…";++p.revision;
    }
    const auto now=std::chrono::steady_clock::now();
    if(!p.closing&&p.loopback_start()&&!p.loopback_preflighting&&now>=p.acquire_deadline) {
        p.fail_start(p.pending_start,snapshot.active?
            "Timed out waiting for the previous audio capture to stop.":
            "Timed out waiting for the audio device.");
    } else if(!p.closing&&!p.loopback_preflighting&&p.pending_start!=C::none&&!snapshot.active&&!p.key_loading&&
              !p.clock_worker.joinable()) {
        const auto command=p.pending_start;
        try {
            if(!p.live_audio_mode()) {
                p.pending_start=C::none;
                p.pending_monitor_settings.reset();
                // Simulation uses a local source and sampled channel. A pending
                // transmit may have been queued while cancelling Live audio;
                // do not reacquire or hand off the shared hardware for it.
                if(command==C::fast_transmit)p.start_transfer(command);
                ++p.revision;
            } else if(p.acquire_audio()) {
                p.pending_start=C::none;p.start_transfer(command);++p.revision;
            } else if(now>=p.acquire_deadline) {
                p.fail_start(command,"Waiting for the audio device to become available.");
            }
        }catch(const std::exception& e) {
            p.fail_start(command,e.what());
        }
    }
    advance_suite();
    poll_suite_estimates();
    if(p.selected&&std::chrono::steady_clock::now()>=p.retry_after&&p.enabled(C::fast_listen)) {
        activate(C::fast_listen);
    }
    p.refresh();
}
void Controller::set_selected(bool selected) {
    auto& p=*impl_;if(p.closing||p.selected==selected)return;
    p.selected=selected;p.retry_after={};
    if(!selected) {
        p.revoke_clock_sync();
        if(p.suite&&!p.suite->cancelled)activate(C::fast_cancel);
        p.cancel_pending_start();
        const auto current=p.session.poll();
        // Ordinary background reception releases the shared audio path when
        // Fast is hidden. A loopback test is duplex (both flags are true), so
        // retain it until its own bounded capture/playback finishes.
        if(current.listening&&!current.transmitting) {
            p.session.cancel();
            p.plots.interrupt();
        }
    }

    ++p.revision;p.refresh();
}
void Controller::suspend() {
    auto& p=*impl_;
    if(p.closing||p.suspended)return;
    set_selected(false);
    p.suspended=true;
    p.revoke_clock_sync();
    p.suite_estimate_requested=false;
    p.suite_estimate_worker.request_stop();
    if(p.suite) {
        p.suite->cancelled=true;
        if(p.suite->simulations)p.suite->simulations->stop(false);
    }
    p.discard_pending_start();
    // A normal noise cancellation drains its terminal. Screensaver has no
    // output owner, so release even a noise or duplex loopback session.
    p.session.cancel();
    p.session.force_stop_noise();
    p.worker.request_stop();
    ++p.revision;
}
void Controller::resume() {
    auto& p=*impl_;
    if(p.closing||!p.suspended)return;
    p.suspended=false;
    ++p.revision;
}
bool Controller::suspending() const {
    const auto& p=*impl_;
    return p.suspended&&(p.session.active()||p.key_loading||p.loopback_preflighting||
        p.clock_worker.joinable()||p.suite_estimate_worker.joinable()||bool(p.suite));
}
void Controller::set_developer_mode(bool enabled) {
    auto& p=*impl_;if(p.developer_mode==enabled)return;
    p.developer_mode=enabled;
    if(!enabled)p.revoke_clock_sync();
    if(p.settings.profile.channel==fast::Channel::wire)p.sync_coding_options();
    if(!enabled&&p.settings.mark_tape) {
        p.settings.mark_tape=false;
        p.f(F::fast_mark_tape).checked=false;
        if(p.suite)p.suite->settings.mark_tape=false;
        if(p.enabled(C::fast_cancel))activate(C::fast_cancel);
        p.settings_changed();
    }
    ++p.revision;p.refresh();
}
void Controller::set_shellcode_mode(bool enabled) {
    auto& p=*impl_;if(p.shellcode_mode==enabled)return;
    const bool revoke_clock=!enabled&&
        (((p.clock_armed||p.clock_probe_running)&&p.unauthenticated_receive_time_ready())||
         (p.pending_clock_correction&&!p.pending_clock_correction->authenticated));
    p.shellcode_mode=enabled;
    p.invalidate_estimates();
    if(p.suite&&!p.suite->cancelled)activate(C::fast_cancel);
    if(!enabled) {
        if(revoke_clock) {
            p.revoke_clock_sync(false);
            p.clock_status_message="Receive time cancelled because Shellcode mode was turned off.";
        }
        for(auto& [id,request]:p.pending)
            if(request.command==C::fast_save&&request.file&&!request.file->save_allowed())
                request.revoked=true;
        if(p.received_draft) {
            ++p.f(F::fast_text).text_history_revision;
            p.f(F::fast_text).text=received_text(p.f(F::fast_text).text);
            ++p.f(F::fast_text).text_cursor_end_revision;
        }
        std::erase_if(p.services,[&](const auto& request) {
            if(request.kind!=ui::ServiceKind::clipboard)return false;
            const auto pending=p.pending.find(request.id);
            if(pending==p.pending.end()||!pending->second.file||pending->second.file->clipboard_allowed())return false;
            p.pending.erase(pending);
            return true;
        });
        for(auto& request:p.services)if(request.kind==ui::ServiceKind::clipboard)
            request.value=received_text(request.value);
    }
    if(revoke_clock||fast::public_audio_transfer_profile(p.settings.profile.channel)||
        (!enabled&&fast::public_audio_transfer_profile(p.receiving_profile.channel)))p.settings_changed();
    p.refresh_history();++p.revision;p.refresh();
}
void Controller::close() {
    auto& p=*impl_;
    if(p.closing)return;
    p.closing=true;
    p.revoke_clock_sync();
    if(p.suite&&p.suite->simulations)p.suite->simulations->stop(true);
    p.discard_pending_start();
    p.worker.request_stop();
    p.loopback_worker.request_stop();
    p.suite_estimate_worker.request_stop();
    p.session.close();
    p.pending_generated.reset();
    p.pending.clear();
    p.services.clear();
    p.refresh();
}
bool Controller::ready_to_close() const {
    const auto& p=*impl_;
    return p.closing&&!p.key_loading&&!p.loopback_preflighting&&!p.clock_worker.joinable()&&
        !p.suite_estimate_worker.joinable()&&p.session.ready_to_close()&&
        (!p.suite||!p.suite->simulations||p.suite->simulations->ready_to_close());
}
bool Controller::active() const {
    return impl_->suite||impl_->session.active()||impl_->pending_start!=C::none||impl_->loopback_preflighting||
        impl_->clock_worker.joinable();
}
bool Controller::transmitting() const {
    const auto& p=*impl_;
    return p.live_audio_mode()&&((p.current_transmitting&&p.session.active())||transmit_command(p.pending_start)||
        p.loopback_preflighting||(p.suite&&!p.suite->cancelled));
}
bool Controller::using_device() const {
    const auto& p=*impl_;
    if(p.session.using_device()||p.entropy_device_reserved.load(std::memory_order_acquire))return true;
    return !p.closing&&p.live_audio_mode()&&(p.pending_start!=C::none||
        (p.suite&&!p.suite->simulations&&!p.suite->cancelled));
}
ui::SimulationStartup Controller::simulation_startup() const {
    const auto& error=impl_->declaration_error.empty()?impl_->simulation_validation_error:impl_->declaration_error;
    return {!impl_->live_audio_mode()&&error.empty(),error};
}
void Controller::set_devices(const std::vector<audio::Device>& devices) {
    auto& p=*impl_;p.audio_devices=devices;p.refresh_audio_device_options();++p.revision;
}
std::optional<std::pair<double,double>> Controller::virtual_link_budget() const {
    const auto& p=*impl_;
    const auto channel=p.settings.profile.channel;
    if((channel!=fast::Channel::ssb&&channel!=fast::Channel::fm)||
       !p.live_audio_mode()||!p.receiver_ready()||!p.preset_error.empty()||
       p.manual_waveform||!p.expected_budget||!p.settings.expected_snr_db)return {};
    // Only Generous distinguishes the declared SNR from the level used
    // to admit the selected waveform. Use the full-bank equivalent retained
    // by apply_expected(), so a lost tone group isn't charged a second time.
    const double declared=p.expected_budget->declared_snr_db;
    const double reserve=declared-*p.settings.expected_snr_db;
    const auto bandwidth=fast::expected_snr_reference_band(channel).bandwidth_hz();
    const double cn0=declared+10.*std::log10(bandwidth);
    if(!std::isfinite(cn0)||!std::isfinite(reserve)||reserve<=0||cn0<=reserve)return {};
    return std::pair{cn0,reserve};
}
double Controller::satellite_search_radius() const {
    const auto& p=*impl_;
    const auto& state=p.snapshot;
    if(!p.live_if()||!state.listening||!state.active||state.cancelled||
       !state.captured_samples||state.receiver_acquired)return 0.;
    return state.satellite_if_radius_hz;
}
void Controller::set_satellite_drive(std::optional<matrix_ui::Ic7100BorrowedDrive> drive) {
    if(!impl_->closing)impl_->satellite_drive=std::move(drive);
}
void Controller::set_radio_audio(std::optional<std::string> device,bool can_play,
                                 audio::ReceiveTuning tuning,std::uint64_t epoch,double radius) {
    auto& p=*impl_;
    can_play=!device||(!device->empty()&&can_play);
    if(!device||device->empty())tuning={};
    if(!tuning)epoch=0;
    const bool route_changed=p.radio_audio!=device||bool(p.satellite_if)!=bool(tuning)||p.if_epoch!=epoch;
    // A pass continuously updates its Doppler model. Only a new capture
    // needs a new callback and search width, never restart on each VFO step.
    if(!p.closing) {
        p.if_radius_hz=tuning?radius:0.;
        p.satellite_if=std::move(tuning);
        p.if_epoch=epoch;
    }
    if(p.closing||(!route_changed&&p.radio_can_play==can_play))return;
    p.radio_audio=std::move(device);
    p.radio_can_play=can_play;
    // A queued TX belongs to its original route. Reconnection may restart
    // reception, but must never replay a TX or pick up a queued loopback.
    if(route_changed&&p.entropy_device_reserved.load(std::memory_order_acquire))p.worker.request_stop();
    if(p.live_audio_mode()&&(route_changed||(!can_play&&transmitting()))) {
        p.revoke_clock_sync();
        if(p.suite)p.suite->cancelled=true;
        p.cancel_pending_start();
        if(p.session.active()&&(route_changed||p.session.poll().transmitting)) {
            p.session.cancel();
            p.session.force_stop_noise();
            p.plots.interrupt();
        }
        p.retry_after={};
    }
    ++p.revision;p.refresh();
}
void Controller::set_station_field(F field,std::string value) {
    auto& p=*impl_;
    if(!owns(field)||!p.f(field).enabled)return;
    if(field==F::fast_device) {
        // A station route chosen in another modem can require shared access.
        // An explicit selection must not be replaced by the host default.
        if(value==exclusive_input_shared_output&&!p.settings.exclusive)return;
        if(p.settings.exclusive&&value!="default"&&value!=exclusive_input_shared_output&&
           !exclusive_hardware_device(value)) {
            p.set_exclusive(false);
            edit(field,std::move(value));
        } else if(value!=p.f(field).selected) {
            if(p.settings.exclusive&&std::ranges::none_of(p.f(field).options,[&](const auto& option) {
                return option.enabled&&option.id==value;
            })) {
                // Preserve a missing named hardware route rather than using
                // whatever happened to be selected on this page previously.
                p.set_audio_device(std::move(value));
                p.refresh_audio_device_options();
                p.settings_changed();++p.revision;p.refresh();
            } else if(p.settings.exclusive)select(field,std::move(value));
            else edit(field,std::move(value));
        }
        p.station_fields.insert(field);
        return;
    }
    if(field==F::fast_sim_shift_hz) {
        p.station_fields.insert(field);
        if(p.f(field).text==value)return;
        // The shared radio row remains editable for a non-radio Fast profile.
        p.f(field).text=std::move(value);p.declaration_changed();
        ++p.revision;p.refresh();
        return;
    }
    if(field!=F::fast_sim_baseband_oscillator&&field!=F::fast_sim_shift_oscillator&&field!=F::fast_mono)return;
    if(p.f(field).selected!=value)select(field,value);
    if(p.f(field).selected==value)p.station_fields.insert(field);
}
void Controller::set_capture_observer(audio::CaptureMonitor observer) {
    impl_->session.set_capture_observer(std::move(observer));
}
void Controller::edit(F field,std::string text) {
    auto& p=*impl_;if(!owns(field)||!p.f(field).enabled||!p.f(field).visible)return;
    if(field==F::fast_suite_log) {
        const auto room=p.suite?p.suite->finish_room()+(p.suite->simulations?p.suite->simulations->log_room:
            p.suite->waiting?p.suite->result_room():0):0;
        if(text.size()>ui::fast_suite_log_byte_limit-room) {
            p.f(F::fast_suite_status).text="Shorten the log to leave room for test results and the suite report.";
            ++p.revision;return;
        }
        p.f(field).text=std::move(text);++p.revision;return;
    }
    if(field==F::fast_epoch) {
        p.settings.receive_epoch=parse_tape_time(text);
        p.tape_time_valid=text.empty()||p.settings.receive_epoch.has_value();
        p.f(field).text=std::move(text);
        p.settings_changed();
        ++p.revision;p.refresh();return;
    }
    if(field==F::fast_text) {
        if(text.empty()&&p.received_draft) {
            ++p.f(F::fast_text).text_history_revision;p.received_draft=false;
        }
        // Native undo and delayed editor callbacks can restore an older RX
        // draft after the exception is disabled. Keep its provenance until a
        // deliberate clear starts a fresh, locally entered message.
        if(p.received_draft)text=received_text(text,p.shellcode_mode);
        const auto bytes=std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(text.data()),text.size());
        if(text.size()>fast::text_byte_limit||!valid_clipboard_text(bytes)) {report_error("Fast text requires valid UTF-8 without NUL, up to 32,768 bytes.");return;}
    }
    if(field==F::fast_sim_tx_power||field==F::fast_sim_path_loss||field==F::fast_sim_noise||
       field==F::fast_sim_margin||field==F::fast_sim_shift_hz) {
        p.f(field).text=std::move(text);
        if(std::ranges::find(declaration_numbers,field)!=declaration_numbers.end())p.declaration_changed();
        else p.revalidate_channel_settings();
        ++p.revision;p.refresh();return;
    }
    if(field==F::fast_device||field==F::fast_file||field==F::fast_text) {
        if(field==F::fast_device) {
            if(p.settings.exclusive) {
                // Exclusive accepts only routes from the picker, even when
                // an adapter submits a late custom-device edit.
                select(field,std::move(text));
                return;
            }
            // Preserve programmatic/custom-device edits while native adapters
            // present only the enumerated device dropdown.
            if(text==exclusive_input_shared_output)return;
            p.set_audio_device(std::move(text));
            p.settings_changed();
        } else {
            p.f(field).text=std::move(text);
            if(field==F::fast_file)p.inspect_file();
        }
        p.invalidate_source_estimates();++p.revision;p.refresh();
    }
}
void Controller::select(F field,std::string id) {
    auto& p=*impl_;if(!owns(field)||(!p.f(field).enabled&&!p.selecting_suite_case))return;
    if(field==F::fast_history||field==F::fast_files) {
        if(std::none_of(p.f(field).records.begin(),p.f(field).records.end(),[&](const auto& record){return record.id==id;}))return;
        p.f(field).selected=std::move(id);
        if(field==F::fast_history)p.f(F::fast_files).selected.clear();
        ++p.revision;p.refresh();return;
    }
    const auto& options=p.f(field).options;
    if(std::none_of(options.begin(),options.end(),[&](const auto& option){return option.id==id&&option.enabled;}))return;
    try {
        bool audio_route_changed=false;
        if(field==F::fast_simulation) {
            if(id==p.f(field).selected)return;
            const bool was_live=p.live_audio_mode();
            p.f(field).selected=std::move(id);
            p.declaration_changed(was_live!=p.live_audio_mode());
            ++p.revision;p.refresh();return;
        }
        if(field==F::fast_sim_link_preset||field==F::fast_sim_noise_spectrum) {
            if(id==p.f(field).selected)return;
            if(field==F::fast_sim_link_preset)p.select_simulation_link_preset(std::move(id));
            else {p.f(field).selected=std::move(id);p.revalidate_channel_settings();}
            ++p.revision;p.refresh();return;
        }
        if(field==F::fast_volume) {
            p.settings.transmit_gain=audio_controls::volume_gain(id);
            p.f(field).selected=std::move(id);++p.revision;p.refresh();return;
        }
        if(field==F::fast_device) {
            if(id==p.f(field).selected)return;
            const auto previous=p.effective_audio_device();
            p.set_audio_device(std::move(id));
            // Changing only the TX policy must not tear down an active RX
            // or release its gain control. TX gets fresh settings at start.
            if(previous!=p.effective_audio_device()||
               ((p.clock_armed||p.clock_probe_running||p.clock_set_running)&&!p.receive_time_eligible()))
                p.settings_changed();
            else p.retry_after={};
            ++p.revision;p.refresh();return;
        }
        if(field==F::fast_encryption) {
            if(p.f(field).selected==id)return;
            if(id=="amateur_zeros"||p.f(field).selected=="amateur_zeros")p.revoke_clock_sync();
            p.discard_pending_key();
            p.f(field).selected=id;
            const auto display=id=="private"?p.private_key_display:
                id=="amateur_auth"?p.amateur_key_display:std::string{};
            p.f(F::fast_key_path).text=display.empty()?"No fast key loaded":display;
            p.settings_changed();++p.revision;p.refresh();return;
        }
        if(field==F::fast_pure_ciphertext) {
            if(id=="disabled")return;
            p.f(field).selected=std::move(id);p.settings_changed();++p.revision;p.refresh();return;
        }
        if(field==F::fast_line_code||field==F::fast_differential||field==F::fast_timing_marker||
           field==F::fast_terminator_marker||field==F::fast_preamble_marker) {
            auto candidate=p.manual_qam_profile(p.settings.profile,p.ofdm_policy());
            auto previous=std::exchange(p.f(field).selected,std::move(id));
            try {p.commit_profile(std::move(candidate));}
            catch(...) {p.f(field).selected=std::move(previous);throw;}
            p.generous_presets.clear();p.sync_expected_options();
            p.make_manual();p.sync_profile_fields();p.revalidate_channel_settings();
            p.settings_changed();++p.revision;p.refresh();return;
        }
        if(field==F::fast_profile) {
            if(id==p.f(field).selected)return;
            const auto channel=fast::parse_channel(id);
            p.set_profile(channel);
            if(!p.selecting_suite_case&&channel==fast::Channel::wire&&audio::exclusive_supported()&&
               !p.radio_audio&&(!p.station_fields.contains(F::fast_device)||p.f(F::fast_device).selected=="default"||
                              exclusive_hardware_device(p.f(F::fast_device).selected)))
                audio_route_changed=p.set_exclusive(true);
        }
        else if(field==F::fast_expected_snr) {
            if(id=="manual") {
                if(id==p.f(field).selected)return;
                if(!fast::uses_cable_apsk(p.settings.profile))p.settings.expected_snr_db.reset();
                p.expected_budget.reset();
                p.make_manual();
            } else {
                if(id==p.f(field).selected&&!p.manual_waveform&&p.receiver_ready())return;
                if(!p.settings.receiver_assumptions)throw Error("Select valid receiver channel assumptions");
                p.apply_expected(p.resolved_expected(p.settings.profile.channel,p.ofdm_policy(),id));
                p.manual_waveform=false;
                p.manual_ofdm_profile.reset();
                p.f(F::fast_symbol_rate).selected="auto";
                p.preset_error.clear();
            }
            p.sync_rate_options();
        }
        else if(field==F::fast_ofdm) {
            if(id==p.f(field).selected)return;
            const auto policy=id=="disabled"?fast::OfdmPolicy::disabled:fast::OfdmPolicy::automatic;
            const bool preset=!p.manual_waveform;
            const auto previous=p.settings.profile;
            const auto channel=p.settings.profile.channel;
            if(!preset&&previous.acoustic_ofdm&&policy==fast::OfdmPolicy::disabled&&!p.manual_ofdm_profile)
                p.manual_ofdm_profile=previous;
            if(preset) {
                p.apply_expected(p.resolved_expected(channel,policy,p.f(F::fast_expected_snr).selected));
                p.preset_error.clear();
            } else {
                // The policy is a request even when the current manual
                // waveform cannot realize it. Keep a reversible draft.
                try {
                    auto candidate=p.manual_ofdm_profile?p.manual_qam_profile(*p.manual_ofdm_profile,policy):
                        previous.modulation==fast::ModulationFamily::fsk?
                            p.fsk_constellation_profile(p.f(F::fast_constellation).selected,policy,false):previous;
                    p.commit_profile(std::move(candidate));
                    p.preset_error.clear();
                    if(policy==fast::OfdmPolicy::automatic)p.manual_ofdm_profile.reset();
                } catch(const Error& error) {
                    p.preset_error=error.what();
                }
            }
            p.f(field).selected=id;
            p.f(F::fast_symbol_rate).selected=preset?"auto":fast::symbol_rate_option_id(p.settings.profile);
            p.sync_rate_options();
        }
        else if(field==F::fast_symbol_rate) {
            auto candidate=id=="auto"?
                (p.manual_waveform?p.manual_auto_profile():p.automatic_profile()):
                fast::apply_symbol_rate_option(p.settings.profile,id);
            p.commit_profile(std::move(candidate));
            if(id!="auto")p.make_manual();
            p.sync_profile_fields();p.sync_rate_options();
        }
        else if(field==F::fast_constellation&&id==cable_apsk_id) {
            p.commit_profile(fast::cable_apsk_profile());
            p.expected_budget.reset();
            p.f(F::fast_expected_snr).selected="manual";
            p.manual_ofdm_profile.reset();
            p.make_manual();p.sync_rate_options();
        }
        else if(field==F::fast_constellation) {
            const auto modes=fast::fsk_modes(p.settings.profile.channel);
            const auto fsk_mode=std::find_if(modes.begin(),modes.end(),[&](const auto& mode) {
                return mode.id==id;
            });
            auto candidate=p.settings.profile;
            if(fsk_mode!=modes.end()) {
                candidate=p.fsk_constellation_profile(id,p.ofdm_policy());
            }
            else {
                if(fast::uses_cable_apsk(candidate)) {
                    candidate=fast::cable_tested_qam_profile();
                    if(p.settings.profile.constellation!=fast::cable_apsk_order)
                        candidate.amplitude=p.settings.profile.amplitude;
                }
                if(candidate.modulation==fast::ModulationFamily::fsk) {
                    const bool parallel=fast::fsk::parallel::matches(candidate);
                    candidate=p.base_qam_profile();
                    if((id=="4"||id=="16")&&p.settings.receiver_assumptions) {
                        const auto& assumptions=*p.settings.receiver_assumptions;
                        auto spread=parallel&&id=="4"&&p.ofdm_policy()==fast::OfdmPolicy::automatic?
                            fast::spread_acoustic_ofdm_profile(candidate.channel,fast::default_expected_snr(candidate.channel),assumptions):
                            std::optional<fast::Profile>{};
                        if(!spread)spread=fast::spread_qam_profile(candidate.channel,assumptions,id=="4"?4U:16U);
                        if(spread)candidate=std::move(*spread);
                    }
                }
                candidate.modulation=fast::ModulationFamily::qam;
                candidate.constellation=static_cast<unsigned>(std::stoul(id));
                if(candidate.channel==fast::Channel::wire&&candidate.constellation<4096) {
                    if(candidate.marker_spacing_intervals==fast::dense_cable_marker_spacing)
                        candidate.marker_spacing_intervals=fast::profile(candidate.channel).marker_spacing_intervals;
                    if(candidate.code_rate==fast::CodeRate::six_sevenths)
                        candidate.code_rate=fast::CodeRate::five_sixths;
                }
                candidate=p.manual_qam_profile(candidate,p.ofdm_policy());
            }
            p.commit_profile(std::move(candidate));
            if(fsk_mode!=modes.end())p.manual_ofdm_profile.reset();
            else if(p.manual_ofdm_profile)
                p.manual_ofdm_profile->constellation=p.settings.profile.constellation;
            p.make_manual();p.sync_rate_options();
        }
        else if(field==F::fast_coding) {
            auto candidate=p.manual_qam_profile(p.settings.profile,p.ofdm_policy());
            candidate.code_rate=coding_rate(id);
            p.commit_profile(std::move(candidate));
            if(p.manual_ofdm_profile)p.manual_ofdm_profile->code_rate=p.settings.profile.code_rate;
            p.make_manual();p.sync_rate_options();
        }
        else if(field==F::fast_depth) {
            auto candidate=p.manual_qam_profile(p.settings.profile,p.ofdm_policy());
            candidate.interleave_depth=static_cast<unsigned>(std::stoul(id));
            p.commit_profile(std::move(candidate));
            if(p.manual_ofdm_profile)p.manual_ofdm_profile->interleave_depth=p.settings.profile.interleave_depth;
            p.make_manual();p.sync_rate_options();
        }
        else if(field==F::fast_mono) {
            if(id==p.f(field).selected)return;
            p.settings.channel_mode=id=="left"?audio::ChannelMode::left_mono:id=="right"?audio::ChannelMode::right_mono:audio::ChannelMode::stereo;
            p.settings.mono=id!="stereo";p.f(field).checked=p.settings.mono;
        }
        else if(field==F::fast_key) {p.discard_pending_key();p.settings.key=p.keys.at(std::stoul(id)).key;}
        else if(field==F::fast_sim_selective) {
            p.f(field).selected=std::move(id);p.declaration_changed();
            ++p.revision;p.refresh();return;
        }
        else if(field==F::fast_sim_baseband_oscillator||field==F::fast_sim_shift_oscillator||
                field==F::fast_sim_spread) {
            p.f(field).selected=std::move(id);p.declaration_changed();
            ++p.revision;p.refresh();return;
        }
        else if(field==F::fast_sim_tx_power||field==F::fast_sim_path_loss||field==F::fast_sim_noise||
                field==F::fast_sim_margin||field==F::fast_sim_shift_hz) {
            p.f(field).text=std::move(id);
            if(std::ranges::find(declaration_numbers,field)!=declaration_numbers.end())p.declaration_changed();
            else p.revalidate_channel_settings();
            ++p.revision;p.refresh();return;
        }
        else if(field==F::fast_source||field==F::fast_qr_brightness) {} // Independent local presentation fields.
        else return;
        p.f(field).selected=std::move(id);p.sync_profile_fields();p.invalidate_estimates();
        const bool waveform_edit=field==F::fast_profile||field==F::fast_expected_snr||field==F::fast_symbol_rate||
            field==F::fast_constellation||field==F::fast_coding||field==F::fast_depth||field==F::fast_ofdm;
        if(waveform_edit&&p.status_message.starts_with("Fast FSK signal level is below"))
            p.status_message.clear();
        if(waveform_edit) {
            p.revalidate_channel_settings();
            p.sync_expected_options();
        }
        // A valid waveform can still exceed the declared receiver's bounds.
        // Keep the prior admitted monitor until that draft is corrected, just
        // as for an invalid oscillator or spread edit. Device/key changes
        // continue to invalidate the previous capture ownership normally.
        if(field!=F::fast_source&&field!=F::fast_qr_brightness&&
           (audio_route_changed||!waveform_edit||p.receiver_ready()))p.settings_changed();
        ++p.revision;p.refresh();
    }catch(const std::exception& e) {
        report_error(e.what());
    }
}
void Controller::toggle(F field,bool value) {
    auto& p=*impl_;
    if(field==F::fast_mono) {select(field,value?"left":"stereo");return;}
    if(field==F::fast_mark_tape&&p.f(field).enabled&&p.f(field).checked!=value) {
        p.settings.mark_tape=value;p.f(field).checked=value;
        p.invalidate_source_estimates();
        p.settings_changed();++p.revision;p.refresh();return;
    }
    if(field==F::fast_receive_time&&p.f(field).visible&&p.f(field).enabled&&
       p.f(field).checked!=value) {
        if(value) {
            p.f(field).checked=true;
            try {p.start_clock_probe();}
            catch(const std::exception& error) {
                p.f(field).checked=false;p.clock_status_message="Receive time unavailable: "+std::string(error.what());
            }
        } else {
            p.revoke_clock_sync(true);
            p.settings_changed();
        }
        ++p.revision;p.refresh();return;
    }
    if(field==F::fast_suite_noise&&p.f(field).enabled&&p.f(field).checked!=value) {
        p.f(field).checked=value;++p.revision;p.refresh();return;
    }
    if(field==F::fast_exclusive&&p.f(field).enabled&&p.set_exclusive(value)) {
        p.settings_changed();++p.revision;p.refresh();return;
    }
    if(field==F::fast_encryption)select(field,value?"private":"amateur_zeros");
}
void Controller::activate(C command) {
    auto& p=*impl_;
    if(command==C::fast_source_action)
        command=p.f(F::fast_source).selected=="text"?C::fast_choose_file:C::fast_use_text;
    if(!p.enabled(command))return;
    if(command==C::fast_transmit_noise&&p.noise_requested())command=C::fast_cancel;
    try {
        switch(command) {
        case C::fast_open_key:p.request(command,ui::ServiceKind::open_file,
            p.f(F::fast_encryption).selected=="amateur_auth"?"Open AMATEUR authentication keyfile":"Open private encryption keyfile");break;
        case C::fast_generate_key:p.request(command,ui::ServiceKind::save_file,
            p.f(F::fast_encryption).selected=="amateur_auth"?"Generate AMATEUR authentication keyfile":"Generate private encryption keyfile",
            p.f(F::fast_encryption).selected=="amateur_auth"?"fast-amateur.key":"fast.key");break;
        case C::fast_choose_file:p.request(command,ui::ServiceKind::open_file,"Choose fast source file");break;
        case C::fast_use_text:p.f(F::fast_source).selected="text";p.invalidate_estimates();break;
        case C::fast_copy_signal: {
            const auto bytes=p.selected_signal()->bytes();
            p.request(command,ui::ServiceKind::clipboard,"Copy received Fast text",received_text(bytes,p.shellcode_mode));break;
        }
        case C::fast_paste_signal: {
            const auto bytes=p.selected_signal()->bytes();p.f(F::fast_source).selected="text";
            p.f(F::fast_text).text=received_text(bytes,p.shellcode_mode);p.received_draft=true;
            ++p.f(F::fast_text).text_cursor_end_revision;p.invalidate_estimates();break;
        }
        case C::fast_clear_received:
            // Consume a terminal update that arrived between UI polls before
            // clearing, so the next poll cannot recreate that cleared row.
            p.observe_snapshot(p.session.poll());
            p.session.clear_received();p.snapshot.file.reset();p.snapshot.sent_file.reset();
            // A row click authorizes that copy only while it is pending.
            // Clear also retracts copies the frontend has not collected yet.
            std::erase_if(p.services,[&](const auto& request) {
                if(request.kind!=ui::ServiceKind::clipboard)return false;
                p.pending.erase(request.id);return true;
            });
            p.history.clear();p.current_history.clear();p.f(F::fast_history).selected.clear();p.f(F::fast_files).selected.clear();
            p.refresh_history();p.status_message="Signals and files cleared from memory.";break;
        case C::fast_save: {
            const auto& entry=*p.selected_file_entry();
            p.request(command,ui::ServiceKind::save_file,entry.sent_file?"Save sent file":"Save received attachment",
                suggested_save_filename(entry.file()->filename()));
            break;
        }
        case C::fast_suite_spreads:case C::fast_suite_expected:case C::fast_suite_channels:
            p.begin_suite(command);break;
        case C::fast_cancel: {
            const auto current=p.session.poll();
            const bool finish_noise_loopback=current.active&&current.loopback_test&&current.noise&&
                current.transmitting&&!current.finishing_noise;
            if(!finish_noise_loopback)p.revoke_clock_sync();
            if(p.suite) {
                p.suite->cancelled=true;
                if(p.suite->simulations)p.suite->simulations->stop(false);
            }
            const bool force_noise=p.active_noise()&&p.snapshot.finishing_noise;
            const bool preflighting=p.loopback_preflighting;
            p.stopping_loopback=current.active&&current.loopback_test&&!current.complete&&(!current.noise||force_noise);
            p.cancel_pending_start();
            if(force_noise)p.session.force_stop_noise();
            else if(!preflighting)p.session.cancel();
            if(current.noise)p.observe_snapshot(p.session.poll());
            break;
        }
        case C::fast_transmit:case C::fast_transmit_noise:case C::fast_listen:
            fast::validate(p.settings.profile);
            if(command==C::fast_listen)p.pending_monitor_settings=p.effective_settings(false);
            else p.pending_monitor_settings.reset();
            if(transmit_command(command)&&p.f(F::fast_simulation).selected=="loopback") {
                const auto request_started=std::chrono::steady_clock::now();
                const bool noise=command==C::fast_transmit_noise;
                auto request=p.loopback_request(noise);
                if(!noise&&request.settings.profile.modulation==fast::ModulationFamily::fsk) {
                    p.pending_start=command;
                    p.start_loopback_preflight(std::move(request),request_started);
                    p.status_message="Preparing the exact local FSK source and bounded loopback airtime.";
                    ++p.revision;
                    break;
                }
                p.pending_loopback=std::move(request);
            }
            p.acquire_deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
            p.pending_start=command;
            if(p.session.active()) {
                p.session.cancel();
            } else if(!p.live_audio_mode()||p.acquire_audio()) {
                p.pending_start=C::none;p.start_transfer(command);
            } else p.status_message="Waiting for the audio device…";
            break;
        default:return;
        }
        ++p.revision;p.refresh();
    }catch(const std::exception& e) {
        if(command==C::fast_listen||transmit_command(command)) {
            p.fail_start(command,e.what());p.refresh();
        } else report_error(e.what());
    }
}
bool Controller::enabled(C command) const {return impl_->enabled(command);}
std::string Controller::transmit_disabled_reason(C command) const {
    return std::string(impl_->transmit_blocker(command).value_or(""));
}
std::string Controller::command_label(C command,bool include_suite_estimate) const {
    if(const auto scope=suite_scope(command);!scope.empty()) {
        auto& p=*impl_;
        const auto& mode=p.f(F::fast_simulation).selected;
        const auto action=mode=="simulation"?"Simulate":mode=="loopback"?"Run loopback test":"Transmit";
        auto label=std::string(action)+" · "+std::string(scope);
        if(!include_suite_estimate)return label;
        label+=" · ";
        if(p.f(p.f(F::fast_source).selected=="text"?F::fast_text:F::fast_file).text.empty())return label+"select source";
        if(!p.source_ready())return label+"time unavailable";
        const auto estimate=p.suite_estimates.find(command);
        if(estimate!=p.suite_estimates.end())return label+estimate->second;
        if(p.suite||p.closing)return label+"time unavailable";
        p.suite_estimate_requested=true;
        return label+"Estimating…";
    }
    if(command==C::fast_transmit) {
        if(impl_->f(F::fast_simulation).selected=="loopback")return "Run loopback test";
        const auto action=impl_->f(F::fast_simulation).selected=="simulation"?"Simulate ":"Transmit ";
        return std::string(action)+(impl_->f(F::fast_source).selected=="text"?"text":"file");
    }
    if(command==C::fast_transmit_noise) {
        if(!impl_->noise_requested())return "Transmit noise";
        if(impl_->pending_start==C::fast_transmit_noise)return "0bit · Stop noise";
        const auto finishing=impl_->active_noise()&&impl_->snapshot.finishing_noise;
        return noise_bit_count_label(impl_->displayed_noise_transmitted_bits,
            impl_->snapshot.noise_first_block_complete)+" · "+(finishing?"Finishing":"Stop noise");
    }
    if(command==C::fast_source_action)
        return impl_->f(F::fast_source).selected=="text"?"Attach file…":"Use text";
    if(command==C::fast_cancel) {
        if(impl_->active_noise()&&impl_->snapshot.finishing_noise)
            return impl_->snapshot.force_stopping_noise?"Stopping noise…":"Force Stop Noise";
        return "Cancel";
    }
    return {};
}
const ui::FieldState& Controller::field(F field) const {return impl_->f(field);}
void Controller::complete_service(ui::ServiceResult result) {
    auto& p=*impl_;const auto found=p.pending.find(result.id);if(found==p.pending.end())return;
    const auto pending=found->second;p.pending.erase(found);
    if(p.closing||result.cancelled)return;
    if(!result.error.empty()) {if(result.track_completion)p.service_completions.push_back({result.id,result.error});report_error(result.error);return;}
    try {
        switch(pending.command) {
        case C::fast_open_key:case C::fast_generate_key:
            if(pending.security_mode!=p.f(F::fast_encryption).selected||!p.enabled(pending.command))
                throw Error("Fast security settings changed before the keyfile was selected");
            p.load(path_from_text(result.value),pending.command==C::fast_generate_key,result.track_completion?result.id:0);
            break;
        case C::fast_choose_file:
            if(p.f(F::fast_source).selected!="file")p.invalidate_suite_waveforms();
            p.f(F::fast_file).text=std::move(result.value);p.f(F::fast_source).selected="file";p.inspect_file();break;
        case C::fast_copy_signal:p.status_message="Received text copied to the clipboard.";break;
        case C::fast_save:if(pending.file) {
            if(pending.revoked||p.key_loading||!pending.file->save_allowed(p.shellcode_mode))
                throw Error("Fast file is unavailable for saving under the current settings");
            p.key_loading=true;
            p.status_message=pending.sent_file?"Saving complete sent bytes…":"Saving complete received bytes…";
            p.worker=execution::Task([&p,file=pending.file,path=path_from_text(result.value),
                shellcode_mode=p.shellcode_mode,sent_file=pending.sent_file,completion_id=result.track_completion?result.id:0] {
                Impl::Loaded saved;saved.saved=true;saved.saved_sent=sent_file;saved.completion_id=completion_id;
                try {file->save(path,shellcode_mode);}catch(const std::exception& e) {saved.error=e.what();}
                std::lock_guard lock(p.mutex);p.loaded=std::move(saved);
            });
        }break;
        default:break;
        }
        ++p.revision;p.refresh();
    }catch(const std::exception& e) {if(result.track_completion)p.service_completions.push_back({result.id,e.what()});report_error(e.what());}
}
std::vector<ui::ServiceRequest> Controller::take_services() {std::vector<ui::ServiceRequest> result;result.swap(impl_->services);return result;}
std::vector<ui::ServiceCompletion> Controller::take_service_completions() {std::vector<ui::ServiceCompletion> result;result.swap(impl_->service_completions);return result;}
void Controller::report_error(std::string message) {impl_->status_message=std::move(message);impl_->refresh_status();++impl_->revision;}
std::uint64_t Controller::revision() const {return impl_->revision;}
BitmapSource Controller::bitmap(ui::Bitmap id) const {return id==ui::Bitmap::fast_qr?BitmapSource(impl_->qr):impl_->plots.source(id);}
std::uint64_t Controller::bitmap_revision(ui::Bitmap id) const {return id==ui::Bitmap::fast_qr?impl_->qr_revision:owns(id)?impl_->plots.revision():0;}
std::string Controller::bitmap_caption(ui::Bitmap id,unsigned width) const {return id==ui::Bitmap::fast_qr?impl_->qr_error:impl_->plots.caption(id,width);}
std::string Controller::bitmap_title(ui::Bitmap id) const {return id==ui::Bitmap::fast_qr?"Message QR code":impl_->plots.title(id,impl_->snapshot.loopback_test);}
}
