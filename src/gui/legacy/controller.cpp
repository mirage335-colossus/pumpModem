#include "controller.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "datapump/virtual_radio/diagnostics.hpp"
#include "screen.hpp"
#include "traffic.hpp"
#include "ft_slots.hpp"
#include "gnss.hpp"
#include "datapump/satellite/terrain.hpp"
#include "datapump/satellite/geoid.hpp"
#include "ft_activity.hpp"
#include "ft_scan.hpp"
#include "ft_reply.hpp"
#include "radio.hpp"
#include "satellite_panel.hpp"
#include "console_rig.hpp"
#include "clock_job.hpp"
#include "clock_rate.hpp"
#include "time_display.hpp"
#include "time_choices.hpp"
#include "time_scan.hpp"
#include "reference_capture.hpp"
#include "ats_guide.hpp"
#include "frequency_choices.hpp"
#include "morse_suite.hpp"
#include "morse_simulation.hpp"
#include "datapump/legacy/practice.hpp"
#include "datapump/legacy/sos.hpp"
#include "datapump/legacy/fec.hpp"
#include "datapump/satellite/traffic.hpp"
#include "datapump/received_text.hpp"
#include "datapump/runtime.hpp"
#include <charconv>
#include <cmath>
#include <ctime>
#include <deque>
#include "plots.hpp"
#include "practice_display.hpp"
#include "practice_text.hpp"
#include "../audio_controls.hpp"
#include "../satellite_scale.hpp"
#include <array>
#include <optional>
#include <stdexcept>
namespace datapump::gui::legacy_ui {
static_assert(Waterfall::wheel_rows==ui::legacy_waterfall_wheel_rows);
using F=ui::Field;using C=ui::Command;
namespace {
// A system-time correction must never renew a calibration. Include laptop
// suspend where the operating system supplies a suspend-aware clock.
OscillatorAccess::Time elapsed_time() {
#if defined(__linux__) && defined(CLOCK_BOOTTIME)
    timespec ts{};
    if(clock_gettime(CLOCK_BOOTTIME,&ts)==0)
        return OscillatorAccess::Time{std::chrono::seconds(ts.tv_sec)+std::chrono::nanoseconds(ts.tv_nsec)};
#endif
    return std::chrono::steady_clock::now();
}
using Mode=legacy::Mode;
using Keyer=legacy::MorseKeyer;
constexpr char follow_audio[]="follow-audio";
struct KeyerChoice {Keyer keyer;const char* id;const char* label;};
constexpr KeyerChoice keyers[]={
    {Keyer::classic,"classic","Classic · single taps"},
    {Keyer::single,"single","Single lever · automatic"},
    {Keyer::iambic_a,"iambic-a","Iambic A · automatic"},
    {Keyer::iambic_b,"iambic-b","Iambic B · automatic"},
    {Keyer::ultimatic,"ultimatic","Ultimatic · automatic"},
    {Keyer::bug,"bug","Bug · semi-automatic"},
    {Keyer::sideswiper,"sideswiper","Sideswiper · manual"}};
struct Profile {Mode mode;const char* id;};
constexpr Profile profiles[]={
    {Mode::bpsk31,"bpsk31"},{Mode::bpsk63,"bpsk63"},{Mode::bpsk125,"bpsk125"},
    {Mode::qpsk31,"qpsk31"},{Mode::qpsk63,"qpsk63"},{Mode::qpsk125,"qpsk125"},
    {Mode::olivia4_2000,"olivia4-2000"},{Mode::olivia8_250,"olivia8-250"},
    {Mode::olivia16_1000,"olivia16-1000"},{Mode::olivia32_1000,"olivia32-1000"},
    {Mode::contestia4_125,"contestia4-125"},{Mode::contestia8_250,"contestia8-250"},
    {Mode::contestia16_500,"contestia16-500"},{Mode::contestia32_1000,"contestia32-1000"},
    {Mode::contestia64_2000,"contestia64-2000"},
    {Mode::ft8,"ft8"},{Mode::ft4,"ft4"},{Mode::morse,"morse"}};
std::string duration_text(std::uint64_t samples) {
    const auto seconds=(samples+legacy::sample_rate-1)/legacy::sample_rate;
    std::string out;
    if(seconds>=3600)out=std::to_string(seconds/3600)+"h ";
    if(seconds>=60)out+=std::to_string(seconds/60%60)+"m ";
    return out+std::to_string(seconds%60)+"s";
}
std::string practice_time(std::uint64_t samples) {
    const auto seconds=samples/8000;
    return std::to_string(seconds/60)+(seconds%60<10?":0":":")+std::to_string(seconds%60);
}
}
struct Controller::Impl {
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields;
    SatellitePanel satellites;
    ConsoleRig console_rig;
    legacy::Session session;
    legacy::Settings settings;
    legacy::Snapshot snapshot;
    std::shared_ptr<virtual_radio::Endpoint> diagnostic_rx_endpoint,diagnostic_tx_endpoint;
    std::uint64_t diagnostic_rx_serial=0,diagnostic_tx_transmission=0;
    std::size_t diagnostic_tx_bytes=0;
    Keys keys{fields};
    Stations stations{fields};
    Traffic traffic{keys,stations};
    legacy::Monitor monitor;
    RadioPanel radio{fields};
    bool radio_page=false,time_page=false;
    C map_panel=C::legacy_map_reports;
    enum class Role { normal, matrix_observer, external_console, external_satellite };
    Role role=Role::normal;
    satellite::ReceivePath receive_path=satellite::ReceivePath::automatic;
    bool if_consumer=false;
    bool satellite_view=false;
    bool observing() const {return role==Role::matrix_observer;}
    bool borrowed() const {return role!=Role::normal;}
    ScanClock scan_clock;
    struct Scan {
        legacy::Config original;
        bool valid;
        std::string serial;
        std::size_t cursor=0;
        std::optional<std::size_t> entry;
        using Time=std::chrono::steady_clock::time_point;
        Time next{},started{};
        std::optional<Time> receiving;
        std::uint64_t segment=0;
        std::optional<FtScan> search;
        Time next_pass_check{};
        double audio_utc=0;
        unsigned ft_hits=0;
        bool ft() const {return search.has_value();}
        bool map() const {return timing()||ft();}
        std::vector<std::size_t> time_entries;
        bool timing() const {return !time_entries.empty();}
        TimeDwell dwell=TimeDwell::target("standard");
        std::string slot;
        unsigned completed=0,quiet=0;
        bool repeat=false;
        bool revisited=false,rechecking=false;
        std::optional<std::size_t> revisit;
        TimeScanGoal goal;
        std::optional<ReferenceSweep> reference;
        std::optional<legacy::Frequency> reference_row;
        std::shared_ptr<ReferenceCapture> capture;
        bool reference_missed=false;
        std::optional<ReceiverCorrection> survey;
        // Indexed by the fixed local catalog. Reorder one bounded queue
        // in place so no frequency is permanently dropped on a miss.
        std::vector<unsigned> priority;
    };
    std::optional<Scan> scan;
    std::optional<AtsGuide> guide;
    ClockJob clock;
    ClockRate clock_rate;
    TimeChoices choices;
    FrequencyChoices frequency_refs;
    std::string capture_source,prior_serial;
    std::optional<OscillatorAccess::Time> declared;
    std::string calibration_status;
    Ft8Cue ft8_cue;
    FtSurvey ft_survey;
    CommunityGnss gnss;
    const legacy::Frequency* live_relay=nullptr;
    double live_sample_ppm=0,live_shift_hz=0;
    OscillatorAccess motion_models;
    bool motion_needs_site=false;
    void gnss_readout(legacy::TimeCorrection pair) {
        const auto now=scan_clock();
        ft_survey.motion.advance(now);
        const bool write=f(F::legacy_gnss_write).checked;
        if(!write&&map_panel!=C::legacy_map_gnss)return;
        const auto before=gnss.snapshot().area;
        gnss.update(ft_survey,now,pair,write);
        if(map_panel==C::legacy_map_gnss&&before!=gnss.snapshot().area) {
            ++ft_map_revision;++revision;
        }
        auto& status=f(F::legacy_gnss_status).text;
        auto next=gnss.status(now,scan.has_value());
        const auto motion=motion_needs_site?"Apply a satellite map location first.\nUse a radius of 50 mi or less.":ft_survey.motion.status(now);
        if(!motion.empty())next=motion+"\n"+next;
        if(next!=status) {status=std::move(next);++revision;}
    }
    std::optional<ScanStation> matrix_station;
    std::optional<SatellitePanel::FtMap> ft_map;
    std::uint64_t ft_map_revision=0;
    void update_ft_map(bool reset=false) {
        const bool show=time_page&&f(F::legacy_ft_satellites).checked;
        if(!show&&!ft_map)return;
        if(!show)ft_map.reset();
        else {
            const auto utc=satellites.observation_utc();
            const auto* search=scan&&scan->ft()?&*scan->search:nullptr;
            std::optional<std::size_t> listening;
            if(search&&scan->entry&&scan->receiving&&snapshot.listening&&
               satellites.scan_tuned(legacy::frequencies()[*scan->entry]))listening=scan->entry;
            // Do not sample all the orbits at audio poll frequency. A
            // receiver handoff, site reload or clock step can redraw early.
            if(reset)ft_map.reset();
            if(ft_map&&ft_map->listening==listening&&utc>=ft_map->utc&&
               std::floor(utc)==std::floor(ft_map->utc))return;
            if(!ft_map)ft_map.emplace();
            const auto empty=ft_map->targets==0&&!ft_map->caption.empty();
            satellites.update_ft_map(*ft_map,utc,matrix_station,listening,search,scan_clock());
            if(empty&&!ft_map->targets)return;
        }
        ++ft_map_revision;++revision;
    }
    bool ft_panel() const {return map_panel==C::legacy_map_ft_time||map_panel==C::legacy_map_ft_frequency;}
    bool ft_measurement() const {
        if(!scan)return selected&&satellite_view&&satellite_ft()&&
            (settings.config.mode==Mode::ft4||satellites.clock_enabled())&&
            satellites.tracking()&&!practicing&&!suite_running;
        if(!scan->entry||(scan->ft()&&scan->search->probing()))return false;
        const auto& row=legacy::frequencies()[*scan->entry];
        // The checkbox controls automatic pass discovery. An operator
        // can also select a satellite FT4 row explicitly in Frequencies.
        return row.satellite_norad?FtScan::satellite_preset(row)||(satellites.clock_enabled()&&row.profile==Mode::ft8):
                                   row.profile&&legacy::is_ft(*row.profile);
    }
    bool ft_applicable() const {
        const auto r=ft_survey.frequency.result();
        return r.count>=3&&r.diverse&&frequency_refs.accepts_ft(ft_survey.source,r.value,r.error,r.oldest,scan_clock());
    }
    std::uint64_t capture_segment=0;
    PracticeDisplay exercise;
    legacy::MorsePractice practice;
    struct PracticeKeys {
        bool left=false,right=false,down=false,up=false,button=false,inverted=false;
        bool left_button=false,right_button=false;
        bool paddles() const {return left||right||left_button||right_button;}
    } held;
    bool example_valid=false;
    legacy::MorsePassage passage;
    bool show_result=false;
    std::string preview_text;
    bool practicing=false,suite=false,suite_running=false;
    MorseSuiteLog report;
    MorseSimulation simulation{fields};
    unsigned suite_speed=0,suite_pitch=0;
    std::uint64_t report_revision=0;
    std::optional<Waterfall::Clock::time_point> playback_finished;
    std::string suite_save_note;
    // Key service IDs count up from 1. Keep clipboard and file exports distinct.
    std::uint64_t copy_id=std::uint64_t{1}<<62;
    std::optional<ui::ServiceRequest> copy_request;
    C copy_action=C::none;
    std::chrono::steady_clock::time_point copy_feedback_until{};
    bool copy_failed=false;
    std::uint64_t save_id=std::uint64_t{1}<<63;
    std::optional<std::string> save_snapshot;
    bool save_requested=false;
    std::vector<ui::ServiceCompletion> completions;
    std::string draft_time;
    std::string ft_airtime;
    std::chrono::steady_clock::time_point clock_update{};
    std::optional<legacy::TimeProgress> time_status;
    legacy::Config listening;
    std::string monitor_status;
    bool detached=false,background=false,hidden=false,blocked=false,monitor_loss=false,console=true;
    Waterfall::Clock::time_point yield_until{};
    // Adapters present at a lower cadence than polling. Keep exactly the
    // recent immutable views they could be pointing at, never retarget a hit.
    mutable std::deque<Waterfall> presented;
    struct Submission {
        std::string text;
        legacy::SignedTransmission signing;
        std::optional<legacy::FtSlot> slot={};
    };
    Waterfall waterfall;
    bool check_pressed{};
    std::function<bool()> acquire_audio;
    std::optional<Submission> pending_tx;
    std::uint64_t scheduled_epoch=0;
    struct FtAttempt {
        legacy::FtSlot slot;
        Mode mode;
        std::uint64_t transmission;
    };
    std::optional<FtAttempt> ft_attempt;
    FtReplies ft_replies;
    Waterfall::Clock::time_point send_deadline{};
    std::string radio_tx_error;
    bool radio_output=false;
    Waterfall::Clock::time_point capture_retry{};
    Waterfall::Clock::time_point last_satellite_audio{};
    std::string satellite_wait;
    bool selected=false,watch_keys=false,closing=false,suspended=false,valid=true,failed=false,reconfigure=false,cancelling=false;
    bool virtual_source=false;
    std::uint64_t revision=1;
    ui::FieldState& f(F field) {return fields.at(static_cast<std::size_t>(field));}
    const ui::FieldState& f(F field) const {return fields.at(static_cast<std::size_t>(field));}
    // A key selection can change the callsign and a station edit can move the
    // grid. Resolve both at use time, without reading any received messages.
    struct TemplateInputs {
        std::string own,other,grid;
        Mode mode;
        bool operator==(const TemplateInputs&) const =default;
    };
    std::optional<TemplateInputs> last_templates;
    bool cq_ready=false,signoff_ready=false;
    std::string template_hint;
    void update_templates() {
        TemplateInputs input{f(F::legacy_callsign).text,f(F::legacy_template_other).text,
                             f(F::legacy_template_grid).text,settings.config.mode};
        if(const auto site=satellites.applied_site();input.grid.empty()&&site)
            input.grid=satellite::maidenhead4(*site);
        if(last_templates==input)return;
        last_templates=input;
        auto call=[](std::string_view text) -> std::string {
            if(text.empty())return {};
            try {return legacy::auth::normalize_callsign(text);}
            catch(const std::runtime_error&) {return {};}
        };
        const auto own=call(input.own),other=call(input.other);
        auto& grid=input.grid;
        for(char& c:grid)if(c>='a'&&c<='z')c=static_cast<char>(c-'a'+'A');
        const bool valid_grid=grid.size()==4&&grid[0]>='A'&&grid[0]<='R'&&grid[1]>='A'&&grid[1]<='R'&&
                              grid[2]>='0'&&grid[2]<='9'&&grid[3]>='0'&&grid[3]<='9';
        const std::string me=own.empty()?"MY_CALLSIGN":own;
        auto& cq=f(F::legacy_template_cq).text;
        auto& signoff=f(F::legacy_template_73).text;
        cq="CQ "+me+" "+(valid_grid?grid:"GRID");
        signoff=(other.empty()?"OTHER_CALLSIGN":other)+" "+me+" 73";
        auto fits=[&](const std::string& text) {
            // The FT sample count goes through the transmitter's exact packet
            // packing check without rendering audio or reserving a TX slot.
            if(!legacy::is_ft(input.mode))return true;
            try {(void)legacy::transmit_samples({.mode=input.mode},text);}
            catch(const std::invalid_argument&) {return false;}
            return true;
        };
        cq_ready=!own.empty()&&valid_grid&&fits(cq);
        signoff_ready=!own.empty()&&!other.empty()&&fits(signoff);
        if(own.empty())template_hint="Enter your callsign. Example CQ AB3PI EM10";
        else if(!valid_grid)template_hint="CQ needs a four-character grid, e.g. EM10.";
        else if(!cq_ready)template_hint="CQ cannot be packed as one FT message.";
        else if(other.empty())template_hint="Enter the other callsign for 73.";
        else if(!signoff_ready)template_hint="73 cannot be packed as one FT message.";
        else template_hint="Review the draft before transmitting.";
    }
    const std::string& practice_output() const {
        // Resolve only the operator's manual route. The USB controller pairs
        // its codec on a copy of settings for the live radio session.
        const auto& selected=f(F::legacy_practice_device).selected;
        return selected==follow_audio?settings.device:selected;
    }
    void practice_devices(const std::vector<audio::Device>& devices) {
        auto& output=f(F::legacy_practice_device);
        audio_controls::set_device_options(output,devices);
        std::erase_if(output.options,[](const auto& option){return option.id==follow_audio;});
        output.options.insert(output.options.begin(),ui::Option{follow_audio,"Follow Audio device"});
    }
    void close_labels() {
        auto& labels=f(F::legacy_labels);
        if(!labels.visible)return;
        labels.visible=false;labels.text.clear();labels.spans.clear();
        ++labels.text_cursor_end_revision;++labels.text_history_revision;
        f(F::legacy_transcript).visible=true;
    }
    void open_labels() {
        auto& labels=f(F::legacy_labels);
        labels.text.clear();labels.spans.clear();
        auto messages=waterfall.retained_labels();
        for(auto it=messages.rbegin();it!=messages.rend();++it) {
            const auto& message=*it;
            const bool sos=message.sos_snr_db.has_value();
            const auto filename=sos||message.key.empty()?std::string{}:keys.trusted_filename(message.key);
            if(blocked&&!sos&&filename.empty())continue;
            const auto heading=message.observation?"Receive only":std::string(legacy::mode_name(message.config.mode));
            const auto prefix=heading+" | "+std::to_string(std::lround(message.config.carrier_hz))+" Hz | "+
                (filename.empty()?"Unverified":"Verified "+filename)+"\n";
            const auto snr=sos?" "+legacy::sos_snr_label(*message.sos_snr_db):std::string{};
            constexpr std::size_t limit=512*1024;
            if(prefix.size()+message.text.size()+snr.size()+2>limit-labels.text.size())break;
            labels.text+=prefix;
            const auto begin=labels.text.size();
            labels.text+=message.text;labels.text+=snr;
            if(begin<labels.text.size())labels.spans.push_back({begin,labels.text.size(),filename.empty()?std::string{}:message.key,false,sos});
            labels.text+="\n\n";
        }
        if(labels.text.empty())labels.text="No visible waterfall labels.";
        labels.visible=true;f(F::legacy_transcript).visible=false;
        ++labels.text_cursor_end_revision;++labels.text_history_revision;
    }
    void validate_labels() {
        if(!f(F::legacy_labels).visible)return;
        for(const auto& span:f(F::legacy_labels).spans)
            if(!span.key.empty()&&!keys.trusted(span.key)) {close_labels();return;}
    }
    Impl(std::function<bool()> acquire,ClockSetter set_clock,matrix_ui::SatelliteHardware hardware,ScanClock now)
        :satellites(fields,hardware),console_rig(fields,std::move(hardware)),
         scan_clock(now?std::move(now):ScanClock{elapsed_time}),
         clock(std::move(set_clock)),acquire_audio(std::move(acquire)) {
        scan_summary();
        f(F::legacy_labels).visible=false;
        f(F::legacy_time_snapshot).visible=f(F::legacy_frequency_snapshot).visible=false;
        auto& modes=f(F::legacy_profile).options;
        for(const auto& profile:profiles) {
            // Disabled headings make the modulation families visible in every
            // frontend. Only profile IDs below them can be selected.
            const char* heading=profile.mode==Mode::bpsk31?"BPSK":
                profile.mode==Mode::qpsk31?"QPSK":profile.mode==Mode::olivia4_2000?"Olivia":
                profile.mode==Mode::contestia4_125?"Contestia":profile.mode==Mode::ft8?"Other modes":nullptr;
            if(heading)modes.push_back({std::string("group-")+profile.id,heading,false});
            modes.push_back({profile.id,std::string(legacy::mode_name(profile.mode))});
        }
        settings.observer=monitor.observer();
        f(F::legacy_sos_notifications).checked=true;
        auto& slot=f(F::legacy_ft_slot);
        slot.options={{"any","Next available"},{"even","Even"},{"odd","Odd"}};
        slot.selected="any";
        configure_monitor();
        f(F::legacy_profile).selected="bpsk31";f(F::legacy_carrier).text="1500";
        f(F::legacy_squelch).options={{"low","Low · weak signals"},{"normal","Normal"},{"high","High · cleaner text"}};
        f(F::legacy_squelch).selected="normal";
        f(F::legacy_mono).options={{"left","Left mono"},{"right","Right mono"},{"stereo","Stereo"}};
        f(F::legacy_mono).selected="left";
        f(F::legacy_device).selected=f(F::legacy_device).text="default";
        f(F::legacy_device).options={{"default","Default audio device"}};
        f(F::legacy_volume).options=audio_controls::volume_options();
        f(F::legacy_volume).selected="100";
        auto& speed=f(F::legacy_practice_wpm);
        speed.options.push_back({"auto","Auto"});
        for(auto wpm:legacy::morse_practice_rates)
            speed.options.push_back({std::to_string(wpm),std::to_string(wpm)+" WPM"});
        speed.selected="auto";
        auto& keyer=f(F::legacy_practice_keyer);
        for(auto& item:keyers)keyer.options.push_back({item.id,item.label});
        keyer.selected=keyers[0].id;
        auto& pitch=f(F::legacy_practice_pitch);
        for(int hz=300;hz<=1200;hz+=50)pitch.options.push_back({std::to_string(hz),std::to_string(hz)+" Hz"});
        pitch.selected="700";practice.configure_auto(700);
        f(F::legacy_practice_device).selected=follow_audio;
        practice_devices({});
        f(F::legacy_practice_status).text="Ready · silent practice";
        f(F::legacy_suite_status).text="Ready · choose a speed or simulate all 15 speeds";
        f(F::legacy_time_scan_scope).options={{"regional","Regional"},{"hf","WWV USB"},{"all","All supported"}};
        f(F::legacy_time_scan_scope).selected="regional";
        f(F::legacy_time_precision).options={{"quick","Quick"},{"quick-time","Quick + time"},
            {"standard","Standard"},{"fine","Fine"}};
        f(F::legacy_time_precision).selected="quick";
        f(F::legacy_time_scan_status).text="Receive only · retries until ready or stopped";
        auto& prior=f(F::legacy_oscillator_prior);
        prior.options={{"auto","No declaration"}};
        for(const auto& radio:radio_classes)prior.options.push_back({radio.id,radio.name});
        prior.selected="auto";
        time_readout();frequency_rows();
        f(F::legacy_status).text="Select Legacy Modem to receive.";
        verification_status();
        estimate();
        refresh();
    }
    void verification_status() {
        auto& text=f(F::legacy_verification).text;
        auto next=traffic.verification();
        if(next.empty()&&!blocked)next=traffic.receiving_status();
        if(next.empty())next="Last signature check · none yet";
        if(next!=text) {text=std::move(next);++revision;}
    }
    void key_estimate() {
        auto& text=f(F::legacy_key_duration).text;
        text.clear();
        if(!valid||!legacy::carries_signed_text(settings.config.mode))return;
        for(bool multi:{false,true}) {
            const auto names=keys.announcement_names(multi);
            if(names.empty())continue;
            std::uint64_t total=0;
            for(auto name:names) {
                const auto body="\n\n\n"+legacy::auth::estimated_attachment(name,true)+"\n\n\n";
                total+=legacy::transmit_samples(settings.config,body);
            }
            text+=multi?"   ·   Selected ("+std::to_string(names.size())+") ":"Est. own key ";
            text+=duration_text(total);
        }
    }
    void estimate() {
        const auto& draft=f(F::legacy_text).text;
        const auto config=settings.config;
        ft_airtime.clear();
        try {
            const bool signed_text=f(F::legacy_signature).checked;
            if(!valid||draft.empty())draft_time="Est. TX  —";
            else if(signed_text&&!legacy::carries_signed_text(config.mode))draft_time="Signature unavailable";
            else {
                std::string body=signed_text?legacy::auth::estimated_attachment(draft):draft;
                if(legacy::carries_signed_text(config.mode)||legacy::is_contestia(config.mode))
                    body="\n\n\n"+body+(signed_text?"\n\n\n":"\n");
                const auto samples=legacy::transmit_samples(config,body);
                draft_time="Est. TX  "+duration_text(samples);
                if(legacy::is_ft(config.mode)) {
                    const auto hundredths=(100*samples+legacy::sample_rate/2)/legacy::sample_rate;
                    ft_airtime=std::to_string(hundredths/100)+(hundredths%100<10?".0":".")+
                               std::to_string(hundredths%100)+" s";
                    draft_time+=" + slot wait";
                }
            }
        } catch(const std::invalid_argument&) {draft_time="Check TX text";}
        tx_time();
    }
    bool satellite_ft() const {
        return !borrowed()&&satellites.visible()&&legacy::is_ft(settings.config.mode)&&
               satellites.requested_profile()==settings.config.mode;
    }
    bool ft_timing() const {
        return satellites.visible()?satellite_ft():!borrowed()&&legacy::is_ft(settings.config.mode);
    }
    auto ft_lead() const {
        return controlled()?legacy::FtSlot::radio_lead:legacy::FtSlot::audio_lead;
    }
    void reply_options() {
        std::vector<ui::Option> options{{"any","Next available"},{"even","Even"},{"odd","Odd"}};
        for(const auto& entry:ft_replies.entries())options.push_back({entry.id,entry.label});
        auto& previous=f(F::legacy_ft_slot).options;
        if(previous.size()==options.size()&&std::equal(previous.begin(),previous.end(),options.begin(),
            [](const auto& a,const auto& b){return a.id==b.id&&a.label==b.label;}))return;
        previous=std::move(options);++revision;
    }
    legacy::FtSlot next_ft() const {
        using legacy::FtParity;
        const auto& choice=f(F::legacy_ft_slot).selected;
        const auto parity=choice=="even"?FtParity::even:
                          choice=="odd"?FtParity::odd:FtParity::any;
        return legacy::FtSlot::next(settings.config.mode,virtual_radio::now(),
                                    Waterfall::Clock::now(),parity,ft_lead());
    }
    void tx_time() {
        auto& out=f(F::legacy_duration).text;
        if(ft_timing()&&!cancelling) {
            const auto mode=settings.config.mode;
            if(pending_tx&&pending_tx->slot) {
                out="Reserved "+ft_slot_label(mode,pending_tx->slot->boundary(mode));
                return;
            }
            if(ft_attempt&&snapshot.transmitting&&!snapshot.generated_samples) {
                out="Preparing "+ft_slot_label(mode,ft_attempt->slot.boundary(mode));
                return;
            }
            if(!snapshot.transmitting&&valid&&(!ft_airtime.empty()||f(F::legacy_text).text.empty())) {
                out="Next "+ft_slot_label(mode,next_ft().boundary(mode));
                if(!ft_airtime.empty())out+=" · "+ft_airtime;
                return;
            }
        }
        if(!snapshot.transmitting||!snapshot.tx_samples) {out=draft_time;return;}
        const auto left=snapshot.tx_samples-std::min(snapshot.tx_samples,snapshot.generated_samples);
        out=snapshot.tx_parts>1?"Key "+std::to_string(snapshot.tx_part)+"/"+std::to_string(snapshot.tx_parts)+"  ":"TX  ";
        out+=left?duration_text(left)+" left":"draining";
    }
    void straight_key() {
        if(held.inverted||held.down||held.button) {
            if(practice.paddles_active())practice.cancel_key();
            held.left=held.right=held.left_button=held.right_button=false;
        }
        // A release from one input must not lift another input's mark.
        if(held.inverted&&!held.up)practice.begin_inverted_mark();
        else practice.key(held.down||held.button);
    }
    void paddle(bool right,bool down,bool button) {
        if(held.inverted||held.down||held.button)return;
        const bool dash=right!=f(F::legacy_practice_reverse).checked;
        if(button&&f(F::legacy_practice_keyer).selected=="classic") {
            if(down)practice.element(dash);
            return;
        }
        auto& key=right?held.right:held.left;
        auto& mouse=right?held.right_button:held.left_button;
        const bool before=key||mouse;
        (button?mouse:key)=down;
        if(before!=(key||mouse))practice.paddle(dash,down);
    }
    unsigned fixed_speed() const {
        const auto& id=f(F::legacy_practice_wpm).selected;
        return id=="auto"?0u:static_cast<unsigned>(std::stoul(id));
    }
    void prepare_check() {
        show_result=false;
        passage=example_valid?practice.passage(f(F::legacy_practice_example).text):legacy::MorsePassage{};
    }
    std::string check_status(const legacy::MorseSendingReport& score) const {
        if(show_result) {
            std::string text=score.passed?"PASS on this text":score.interrupted?"Interrupted":!score.active?"Not passed":"Sending";
            if(score.active&&!score.elapsed_samples)return "Ready · key the first character to start the clock";
            const auto tenths=static_cast<unsigned>(std::floor(score.wpm*10+.00001));
            return text+" · "+practice_time(score.elapsed_samples)+" · "+std::to_string(tenths/10)+"."+
                std::to_string(tenths%10)+"/"+std::to_string(score.target_wpm)+" WPM · clean "+
                practice_time(score.clean_samples)+" · "+std::to_string(score.errors)+(score.errors==1?" error":" errors");
        }
        const auto speed=fixed_speed();
        if(speed<20)return "Choose 20 or 40 WPM, then enter text or click Fill 5 min";
        if(!example_valid&&!f(F::legacy_practice_example).text.empty())
            return "Check the example text and its Morse preview";
        const auto duration=passage.samples;
        if(duration<300*8000)
            return "Text "+practice_time(duration)+" · add "+practice_time(300*8000-duration+7999)+
                " or click Fill 5 min";
        return "Ready · "+practice_time(duration)+" of text · target "+(speed>=40?"40":"20")+" WPM";
    }
    void update_practice() {
        if(practicing) {
            practice.tick();
            // A stalled UI or failed playback can revoke a sustained mark.
            // It must take a fresh gesture to start again.
            if(held.inverted&&!held.up&&!practice.down())held={};
            if(exercise.poll()) {history_state();++revision;}
        }
        auto& sound=f(F::legacy_practice_audio);
        if(sound.checked&&!practice.audio_active()) {sound.checked=false;refresh();++revision;}
        auto set=[&](F id,std::string value){
            if(f(id).text!=value) {f(id).text=std::move(value);++revision;}
        };
        const auto score=practice.sending_check();
        auto& prompt=f(F::legacy_practice_prompt);
        if(prompt.visible!=score.active) {
            prompt.visible=score.active;
            f(F::legacy_practice_example).visible=!score.active;
            if(!score.active) {
                prompt.text.clear();
                set(F::legacy_practice_preview,preview_text);
            }
            refresh();++revision;
        }
        if(score.active) {
            // Keep the following words in view without moving the cursor or
            // giving the text editor ownership of the paddle shortcuts.
            auto cue=passage.text.substr(score.next,64);
            if(cue.size()<32)cue+=" "+passage.text.substr(0,32);
            if(prompt.text!=cue) {
                set(F::legacy_practice_prompt,cue);
                set(F::legacy_practice_preview,legacy::MorsePractice::preview(cue.substr(0,12)));
            }
        }
        set(F::legacy_sending_status,check_status(score));
        set(F::legacy_practice_marks,practice.marks());
        set(F::legacy_practice_text,practice.text());
        auto& decoded=f(F::legacy_practice_decoded);
        if(decoded.text!=exercise.decoded) {
            decoded.text=exercise.decoded;
            ++decoded.text_cursor_end_revision;++revision;
        }
        const auto error=practice.error();
        std::string status=practice.example_active()?"Playing example":practice.down()?"Key down":"Key up";
        if(held.inverted)status+=" · Inverted (Down exits)";
        if(sound.checked)status+=" · local sidetone";
        else if(example_valid)status+=" · enable Local sidetone to hear";
        else status+=" · silent practice";
        const auto& speed=f(F::legacy_practice_wpm).selected;
        if(speed=="auto") {
            const auto measured=practice.estimated_wpm();
            if(measured>0)status+=" · Auto "+std::to_string(std::lround(measured))+" WPM";
            else status+=" · Auto · learning · elements 15 WPM";
        } else {
            const auto unit=1200./std::stoi(speed);
            status+=" · dot "+std::to_string(std::lround(unit))+" ms · dash "+std::to_string(std::lround(3*unit))+" ms";
        }
        if(!error.empty())status+=" · "+error;
        set(F::legacy_practice_status,std::move(status));
    }
    void suite_status(std::string value) {
        auto& received=f(F::legacy_suite_received);
        if(auto next=report.received();next!=received.text) {
            received.text=std::move(next);
            ++received.text_cursor_end_revision;++revision;
        }
        if(report_revision!=report.revision()) {
            report_revision=report.revision();
            auto& log=f(F::legacy_suite_log);
            log.text=report.text();
            ++log.text_cursor_end_revision;++revision;
        }
        auto& status=f(F::legacy_suite_status).text;
        if(!suite_save_note.empty())value+=" · "+suite_save_note;
        if(status!=value) {status=std::move(value);++revision;}
    }
    void end_suite(bool stopped) {
        if(stopped)report.interrupt(simulation.selected()?"Simulation cancelled":"Playback or collection cancelled",true);
        if(simulation.selected())simulation.stop();
        else practice.stop_audio();
        suite_running=false;
        suite_status(std::string(stopped?"Stopped":report.error()?"Completed with error · see log":"Completed")+
                     " · "+report.totals());
        refresh();++revision;
    }
    void start_round() {
        playback_finished.reset();
        const auto round=report.round()+1;
        try {
            if(simulation.selected())simulation.start(suite_speed,suite_pitch,settings.config.squelch);
            else {
                practice.start_alphabet(practice_output(),suite_speed,settings.channel_mode);
                report.begin_round(practice.alphabet_windows());
            }
        } catch(const std::exception& e) {
            report.interrupt(e.what(),false);end_suite(false);return;
        }
        suite_running=true;
        suite_status("Running · Round "+std::to_string(round)+" · "+
                     std::to_string(suite_speed?suite_speed:legacy::morse_practice_rates.front())+" WPM");
        refresh();++revision;
    }
    void start_suite(unsigned speed) {
        suite_speed=speed;suite_save_note.clear();
        suite_pitch=static_cast<unsigned>(std::stoul(f(F::legacy_practice_pitch).selected));
        const bool sim=simulation.selected();
        const auto device=[](const std::string& s){return received_row_text(s.substr(0,256));};
        const auto path=sim?simulation.description():
            "Input "+device(settings.device)+" | Output "+device(practice_output())+
            "\nConsole "+std::string(legacy::mode_name(settings.config.mode))+" "+
            std::to_string(std::lround(settings.config.carrier_hz))+" Hz | "+f(F::legacy_mono).selected+
            (settings.exclusive?" | Exclusive":" | Shared");
        // Only a manual start creates a new event. Internal Test to Fail
        // rounds retain their own results under the same frozen settings.
        for(auto id:{F::legacy_suite_log,F::legacy_suite_received}) {
            f(id).text.clear();++f(id).text_history_revision;
        }
        report.start(suite_pitch,f(F::legacy_suite_test_to_fail).checked,
            path+" | Squelch "+f(F::legacy_squelch).selected+(speed?" | "+std::to_string(speed)+" WPM":" | All speeds"),
            !sim&&monitor_loss?std::optional{capture_segment}:std::nullopt,sim);
        start_round();
    }
    void update_simulation() {
        auto current=simulation.take();
        if(!current.windows.empty())report.begin_round(current.windows,current.seed);
        if(current.rx.sample_end)report.observe(current.rx,{});
        if(!current.error.empty())report.interrupt(std::move(current.error),false);
        if(report.error()) {end_suite(false);return;}
        if(current.done) {
            if(!report.complete()||!current.total)report.interrupt("Simulation ended before final RX observations",false);
            else report.simulation_time(current.rx.sample_end,current.seconds);
            if(report.repeat()&&!report.error())start_round();
            else end_suite(false);
            return;
        }
        if(current.total)suite_status("Simulating · Round "+std::to_string(report.round())+" · "+
            std::to_string(std::min(current.rx.sample_end,current.total)/legacy::sample_rate)+"/"+
            std::to_string(current.total/legacy::sample_rate)+" s · "+report.totals());
    }
    void update_suite(const legacy::MonitorSnapshot& observed) {
        const auto now=Waterfall::Clock::now();
        const auto origin=practice.alphabet_origin();
        if(origin)report.observe(observed,*origin);
        const bool playing=practice.audio_active();
        if(!playing&&!practice.error().empty())report.interrupt(practice.error(),false);
        if(failed&&!snapshot.error.empty())report.interrupt(snapshot.error,false);
        if(!playing&&!report.complete()) {
            if(!playback_finished)playback_finished=now;
            // A stopped or missing microphone cannot advance the sample
            // clock. Bound that wait independently of the decode verdict.
            if(now-*playback_finished>std::chrono::seconds(12))
                report.interrupt("Timed out waiting for Live RX audio",false);
        }
        if(report.error()) {end_suite(false);return;}
        if(!playing&&report.complete()) {
            if(report.repeat())start_round();
            else end_suite(false);
            return;
        }
        const auto progress=playing?practice.alphabet_status():"Listening for final letters";
        suite_status(progress+" · Round "+std::to_string(report.round())+" · "+report.totals());
    }
    const legacy::Frequency* time_station() const {
        if(guide&&!guide->listening)return nullptr;
        if(scan&&scan->reference_row)return &*scan->reference_row;
        if(scan)return scan->entry?&legacy::frequencies()[*scan->entry]:nullptr;
        return radio.station();
    }
    bool ats() const {return f(F::legacy_rig).selected==ats_mini.control&&!controlled()&&!observing();}
    std::string ats_key() const {
        return ats()?"ats:"+f(F::legacy_mono).selected+":"+settings.device:std::string{};
    }
    std::string calibration_key() const {
        return ats()?ats_key():std::string(console_rig.scan_serial());
    }
    void ats_input_changed() {
        if(!ats())return;
        revoke_prior();
        frequency_refs.profile(true,ats_key());frequency_rows();retune();
    }
    void time_receiver() {
        const bool use_ats=ats();
        auto& scope=f(F::legacy_time_scan_scope);
        auto& precision=f(F::legacy_time_precision);
        if(use_ats) {
            f(F::legacy_ten_mhz_reference).checked=false;
            scope.options={{"hf","WWV USB"},{"stop","Stop guide",bool(guide)}};
            scope.selected="hf";
            if(precision.selected!="quick"&&precision.selected!="quick-time")precision.selected="quick-time";
        } else if(scope.options.size()==2) {
            scope.options={{"regional","Regional"},{"hf","WWV USB"},{"all","All supported"}};
            scope.selected="regional";
        }
        for(auto& o:precision.options)o.enabled=!use_ats||o.id=="quick"||o.id=="quick-time";
        auto& options=f(F::legacy_time_preset).options;
        const auto rows=legacy::frequencies();
        for(auto& option:options) {
            unsigned id=0;
            std::from_chars(option.id.data(),option.id.data()+option.id.size(),id);
            if(id&&id<=rows.size())option.enabled=!use_ats||rows[id-1].dial_hz>=150000;
        }
        if(use_ats&&radio.station()&&radio.station()->group=="Time"&&radio.station()->dial_hz<150000)
            radio.select(F::legacy_time_preset,"auto");
        f(F::legacy_time_scan_status).text=use_ats?"ATS Mini · ALL band USB · tune manually · use one audio input":
            "Receive only · retries until ready or stopped";
    }
    std::string time_prompt() const {
        using T=legacy::TimePreset;
        const auto* row=time_station();
        if(observing()||satellites.visible())return "Broadcast time off · satellite tuning active";
        if(guide&&!guide->listening)return guide->prompt()+"\nUse the headphone output. Keep SSB calibration unchanged.";
        if(!row||row->group!="Time")
            return "Broadcast time off · select a Time signal preset to begin.";
        if(scan&&scan->reference_row)return "10 MHz local standard · frequency only\n"
            "No time code expected. Verify source lock.";
        const bool manual=!console_rig.direct();
        const auto mode=!manual&&row->radio_mode=="USB"?"USB-D":row->radio_mode;
        auto text=std::string(manual?"Tune manually · ":"IC-7100 target · ")+
            std::to_string(row->dial_hz)+" Hz "+std::string(mode)+
            " · "+std::to_string(row->audio_hz)+" Hz audio\n";
        if(time_status)text+=time_progress_text(time_status);
        else if(!manual&&!f(F::legacy_rig_status).text.empty())
            text+="Waiting for audio · "+f(F::legacy_rig_status).text;
        else text+="Waiting for receive audio";
        switch(row->time_preset) {
        case T::lf60:case T::dcf:case T::jjy:case T::mikes:
            return text+"\nAllow 2–3 clear minutes. Keep squelch open and use slow AGC.";
        case T::wwv:return text+"\nIf AM filters out the 100 Hz code, try the matching USB preset.";
        case T::wwv_usb:return text+"\nWWV seconds first · full UTC can take 2–3 clear minutes.";
        case T::vlf:return text+"\nBelow IC-7100 coverage. Use a VLF receiver or converter. Markers only.";
        case T::bpl:return text+"\nExperimental Eurofix · time alignment unverified.";
        case T::hla:return text+"\nHLA candidate only · shared frequency, no verified UTC calendar.";
        case T::rwm:case T::bpm:case T::lol:
            return text+"\nScheduled markers · no absolute date or time from ticks alone.";
        default:return text+"\nKeep the receiver tuned through consecutive complete frames.";
        }
    }
    void revoke_prior() {
        declared.reset();prior_serial.clear();
        f(F::legacy_oscillator_prior).selected="auto";
    }
    void calibration_readout(bool force=false) {
        const auto now=scan_clock();
        auto remaining=[&](auto when,auto lifetime) {
            if(!when||now<*when||now-*when>=lifetime)return std::string("stale");
            return std::to_string(std::chrono::ceil<std::chrono::minutes>(lifetime-(now-*when)).count())+"m";
        };
        if(declared) {
            const auto serial=calibration_key();
            if(prior_serial.empty())prior_serial=serial;
            if(!OscillatorAccess::recent(declared,now)||(!serial.empty()&&serial!=prior_serial))revoke_prior();
        }
        std::string status;
        if(declared)status="Prior "+f(F::legacy_oscillator_prior).selected+" "+remaining(declared,OscillatorAccess::lifetime);
        if(frequency_refs.active()) {
            if(!status.empty())status+=" · ";
            if(frequency_refs.sample_measured())status+="BB "+remaining(frequency_refs.sample_measured(),frequency_refs.validity());
            if(frequency_refs.shift_measured())
                status+=(frequency_refs.sample_measured()?" RF ":"RF ")+remaining(frequency_refs.shift_measured(),frequency_refs.validity());
        }
        if(!force&&calibration_status==status)return;
        calibration_status=std::move(status);
        auto& review=f(F::legacy_frequency_review);
        review.display_text=calibration_status;
        if(ft_panel()) {
            review.text=ft_survey.frequency.preview();
            if(!ft_survey.frequency.count()&&ft_survey.time.count())
                review.text="FT baseband · RF unchanged\nTiming received. No reliable scale fit.\nTry more stations or a known reference.";
            if(ft_survey.frequency.result().count)
                review.text+=ft_applicable()?"\nReview before applying to this receiver.":"\nNo clear improvement to apply.";
        } else review.text=frequency_refs.preview();
        ++revision;
    }
    // Only use the locally formatted, bounded numeric rows. Keep inclusion
    // marks and both lines of each row, even those outside the viewport.
    std::string correction_rows(F list) const {
        std::string text;
        for(const auto& row:f(list).records)for(const auto& cell:row.cells) {
            if(!text.empty())text+='\n';
            text+=cell.text;
        }
        return text;
    }
    void forget_copy() {
        copy_request.reset();
        copy_action=C::none;
        copy_feedback_until={};
    }
    void correction_text(bool show) {
        auto& toggle=f(F::legacy_correction_text);
        if(toggle.checked==show)return;
        // Copy the bounded, locally formatted cells once. The live lists can
        // change order, expire or gain new readings during a selection.
        const auto snapshot=[&](F list,F text,const char* empty) {
            auto& rows=f(list);
            auto& view=f(text);
            rows.visible=!show;
            view.visible=show;
            view.text.clear();
            ++view.text_history_revision;
            if(!show)return;
            view.text=correction_rows(list);
            view.enabled=!view.text.empty();
            if(!view.enabled)view.text=empty;
        };
        snapshot(F::legacy_time_choices,F::legacy_time_snapshot,"No live corrections yet");
        snapshot(F::legacy_frequency_choices,F::legacy_frequency_snapshot,"No stable references yet");
        toggle.checked=show;
        ++revision;
    }
    void frequency_rows() {
        if(ft_panel())ft_survey.frequency.publish(f(F::legacy_frequency_choices));
        else frequency_refs.publish(f(F::legacy_frequency_choices));
        calibration_readout(true);
    }
    void time_rows() {
        if(ft_panel())ft_survey.time.publish(f(F::legacy_time_choices));
        else choices.publish(f(F::legacy_time_choices));
        ++revision;
    }
    void time_readout() {
        const auto now=TimeChoices::local_pair();
        if(choices.expire(now))time_rows();
        if(ft_survey.expire(scan_clock(),now)&&ft_panel()) {time_rows();frequency_rows();}
        gnss_readout(now);
        auto& out=f(F::legacy_time_review).text;
        f(F::legacy_time_choices).enabled=!guide&&!clock.held()&&!clock.busy();
        f(F::legacy_frequency_choices).enabled=!guide;
        if(ft_panel()&&!clock.held()&&!clock.busy()) {
            auto text=ft_survey.time.preview();
            if(const auto area=ft_survey.region.estimate(scan_clock())) {
                text+=area->local?"\nVHF area ~":"\nHF senders ~";
                text+=std::to_string(std::lround(area->site.latitude_deg))+"°, "+
                    std::to_string(std::lround(area->site.longitude_deg))+"° · "+
                    std::to_string(area->senders)+" stations";
            }
            if(out!=text) {out=std::move(text);++revision;}
            clock_update=Waterfall::Clock::now()+std::chrono::milliseconds(500);
            return;
        }
        auto next=choices.selected()&&!clock.held()?choices.preview(now):
                  clock.has_reading()?clock.preview():time_prompt();
        if(time_status||clock.has_reading()||choices.selected()) {
            const auto rate=clock_rate.update();
            if(!rate.empty()&&std::count(next.begin(),next.end(),'\n')<3)next+="\n"+rate;
        } else clock_rate.reset();
        if(!clock.held()&&time_status&&std::count(next.begin(),next.end(),'\n')<3) {
            if(auto label=carrier_text(time_status->carrier,time_status->coarse_hz);!label.empty())next+="\n"+label;
        }
        if(out!=next) {out=std::move(next);++revision;}
        clock_update=Waterfall::Clock::now()+std::chrono::milliseconds(500);
    }
    void history_state() {
        const auto update=[&](F field,const Waterfall& plot) {
            auto& bar=f(field);
            bar.scroll={plot.position(),plot.maximum(),plot.page_size()};
            bar.enabled=!closing&&bar.scroll.maximum>0;
        };
        update(F::legacy_history_scroll,waterfall);
        update(F::legacy_practice_scroll,exercise.plot);
    }
    void refresh() {
        history_state();
        const bool receive=!closing&&!snapshot.transmitting&&!pending_tx&&!cancelling;
        const bool edit=receive&&!scan;
        satellites.refresh(edit&&!observing());console_rig.refresh(edit&&!observing());
        f(F::legacy_ft_gpu).enabled=receive&&!observing();
        f(F::legacy_ft_slot).enabled=edit&&ft_timing();
        if(!ft_timing())f(F::legacy_ft_slot).selected="any";
        f(F::legacy_profile).enabled=edit&&!observing();f(F::legacy_carrier).enabled=edit&&!observing();f(F::legacy_squelch).enabled=edit;
        f(F::legacy_mono).enabled=f(F::legacy_device).enabled=
            edit&&!controlled()&&!observing()&&!practice.audio_active()&&!suite_running;
        f(F::legacy_volume).enabled=edit&&!observing();
        f(F::legacy_exclusive).enabled=edit&&!controlled()&&!observing()&&audio::exclusive_supported();
        f(F::legacy_text).enabled=!closing;
        f(F::legacy_historical_search).enabled=receive;
        f(F::legacy_frequency_group).enabled=f(F::legacy_scan_list).enabled=edit;
        f(F::legacy_rf_detail).visible=!scan;
        f(F::legacy_sos_notifications).enabled=!closing;
        f(F::legacy_sos_search).enabled=!closing;
        for(auto id:{F::legacy_frequencies,F::legacy_dial,F::legacy_sideband,F::legacy_shift_oscillator})
            f(id).enabled=edit&&!observing();
        f(F::legacy_gnss_write).enabled=!closing;
        f(F::legacy_ft_satellites).enabled=edit&&!guide&&!ats()&&!borrowed()&&!satellites.visible();
        f(F::legacy_ten_mhz_reference).enabled=edit&&!guide&&!ats()&&!borrowed()&&!satellites.visible();
        f(F::legacy_time_scan_scope).enabled=f(F::legacy_time_precision).enabled=edit&&!borrowed()&&!satellites.visible();
        f(F::legacy_oscillator_prior).enabled=edit&&!borrowed()&&!satellites.visible()&&
            (f(F::legacy_rig).selected=="usb"||ats());
        f(F::legacy_time_preset).enabled=edit&&!observing()&&!satellites.visible();
        f(F::legacy_practice_device).enabled=edit&&!practice.audio_active()&&!suite_running;
        f(F::legacy_practice_pitch).enabled=edit&&!suite_running;
        f(F::legacy_suite_test_to_fail).enabled=edit&&suite&&!suite_running;
        simulation.refresh(suite,edit&&!suite_running);
        f(F::legacy_practice_audio).enabled=edit&&practicing&&!borrowed();
        f(F::legacy_practice_keyer).enabled=edit&&practicing;
        f(F::legacy_practice_reverse).enabled=edit&&practicing;
        f(F::legacy_practice_example).enabled=edit&&practicing&&!practice.sending_check().active;
        keys.refresh(edit,legacy::carries_signed_text(settings.config.mode));
    }
    void overlay() {
        const auto old=waterfall.revision();
        const auto verified=waterfall.overlay(settings.config.carrier_hz,traffic.annotations(hidden,&waterfall),settings.config.mode);
        if(!closing&&!hidden&&!waterfall.dragging()&&((selected&&console)||detached))
            if(const auto sos=traffic.take_sos_replay())waterfall.replay_sos(sos);
        if(verified&&!closing&&(selected||detached))waterfall.on_verification(verified);
        if(old!=waterfall.revision()) {history_state();++revision;}
    }
    void configure_monitor() {
        using Scope=legacy::Monitor::Scope;
        // A detached Legacy observer must not borrow Matrix's GPU.
        const bool gpu=selected&&!borrowed()&&f(F::legacy_ft_gpu).checked;
        // Keep the same search segment when switching CPU/GPU or enabling
        // history. Live FT decoding follows the waterfall in every profile.
        const auto scope=selected?Scope::satellite:detached?Scope::live:Scope::sos_only;
        monitor.configure(!closing&&!suspended,settings.config.squelch,settings.config.historical_search,scope,gpu,ft_measurement());
    }
    bool offline_suite() const {return suite&&simulation.selected()&&!detached;}
    void suite_mode_changed() {
        if(offline_suite()&&session.active()&&!pending_tx&&!snapshot.transmitting) {
            // A rapid switch back to live can precede capture teardown.
            // Only submit loopback to the replacement input stream.
            reconfigure=true;
            session.cancel();
        }
        if(suite&&!suite_running)f(F::legacy_suite_status).text=simulation.selected()?
            "Ready · choose a speed or simulate all 15 speeds":"Ready · live loopback · all 15 speeds take about 6 minutes";
        refresh();++revision;
    }
    void tune_monitor() {
        const auto preset=observing()||satellites.visible()||(ats()&&(!selected||borrowed()))||(guide&&!guide->listening)?
            legacy::TimePreset::automatic:radio.time_preset();
        const auto* station=radio.station();
        monitor.retune(preset,ats()&&station&&preset==legacy::TimePreset::wwv_usb?time_rf(*station):0);
    }
    void retune() {
        ft8_cue.reset();
        tune_monitor();
        time_status.reset();
        clock.invalidate_latest();time_readout();
    }
    void changed_settings() {
        satellite_wait.clear();
        ft_replies.clear();reply_options();
        radio.describe(settings.config.carrier_hz);
        configure_monitor();overlay();refresh();estimate();key_estimate();
        failed=false;reconfigure=true;session.cancel();++revision;
    }
    bool controlled() const {return satellites.visible()||console_rig.direct();}
    void console_path() {
        // Fixed-frequency Fast expects ordinary AF. Satellite borrowing has its own IF route.
        console_rig.receive_path(role==Role::external_console&&!if_consumer?
            satellite::ReceivePath::automatic:receive_path);
        satellites.external_operator(role==Role::external_satellite,
                                     role==Role::external_satellite&&if_consumer);
    }
    void station_owner(bool role_change=false) {
        // Release the old CI-V owner before exposing its replacement. The
        // page can stay visible while Matrix owns both CI-V and the codec.
        const bool sat=role==Role::external_satellite||
            (selected&&satellite_view&&role!=Role::external_console);
        if(sat||observing())console_rig.show(false);
        console_path();
        satellites.show(sat,observing());
        console_rig.show(!sat&&!observing()&&(selected||role==Role::external_console));
        if(sat&&!observing())satellite_profile();
        // Switching Legacy tabs while borrowing one continuous Matrix
        // stream must not break a partially received FT frame.
        if(!observing()||role_change)
            tune_monitor();
        radio_tx_error.clear();
        f(F::legacy_status).text=observing()?"Observing Matrix Satellite · receive only":
            !valid?"Check the carrier frequency for the selected mode.":
            sat?"Checking satellite receiver…":"Waiting for audio…";
    }
    void scan_status(std::string text) {
        auto& out=f(scan&&scan->map()?F::legacy_time_scan_status:F::legacy_scan_status).text;
        if(out!=text) {out=std::move(text);++revision;}
    }
    void scan_summary() {
        const auto count=radio.scan_entries().size();
        scan_status(count?std::to_string(count)+" presets · receive only · leaving Frequencies stops scanning":
                          "Add a preset or group to scan the paired IC-7100 and its USB audio.");
    }
    void stop_guide(bool done=false) {
        if(!guide)return;
        frequency_refs.expire_scan(scan_clock());
        frequency_refs.finish_scan();
        choices.finish_scan(TimeChoices::local_pair(),true);
        const bool ready=done&&guide->goal.done(frequency_refs,choices);
        const auto cue=guide->goal.cue(choices);
        guide.reset();
        radio.select(F::legacy_time_preset,"auto");
        time_receiver();
        f(F::legacy_time_scan_status).text=std::string(ready?"ATS · review ALL USB calibration":"ATS guide stopped")+
            (cue==TimeChoices::Cue::none?" · no time cue":cue==TimeChoices::Cue::phase?" · phase only":" · dated");
        frequency_rows();time_rows();retune();changed_settings();
    }
    void guide_action() {
        if(!guide) {
            if(!valid) {
                f(F::legacy_time_scan_status).text="Correct the Legacy Console carrier before starting the guide.";
                ++revision;return;
            }
            guide.emplace();
            correction_text(false);
            choices.begin_scan();frequency_refs.begin_scan(true);
            guide->goal={choices.generation(),frequency_refs.generation(),
                         f(F::legacy_time_precision).selected=="quick-time",false};
            radio.select(F::legacy_time_preset,"auto");
            time_receiver();frequency_rows();time_rows();
        } else if(guide->listening) {
            guide->next();
            radio.select(F::legacy_time_preset,"auto");
        } else {
            const auto rows=legacy::frequencies();
            const auto it=std::ranges::find_if(rows,[&](const auto& r) {
                return r.time_preset==legacy::TimePreset::wwv_usb&&time_rf(r)==guide->target();
            });
            if(it==rows.end()||!radio.select(F::legacy_time_preset,std::to_string(it-rows.begin()+1))) {
                stop_guide();return;
            }
            guide->confirm();
        }
        f(F::legacy_time_scan_status).text=guide->listening?"ATS · waiting for fresh audio":guide->prompt();
        retune();changed_settings();
    }
    void guide_observation(const legacy::MonitorSnapshot& observed) {
        if(!guide||!guide->listening)return;
        if(observed.loss||(observed.time_status&&!observed.time_status->live)) {
            guide->listening=false;
            radio.select(F::legacy_time_preset,"auto");
            f(F::legacy_time_scan_status).text="Audio gap · "+guide->prompt();
            retune();changed_settings();return;
        }
        auto& g=*guide;
        if(g.segment!=observed.capture_segment) {
            g.confirm();g.segment=observed.capture_segment;
        }
        if(observed.time_phase)g.dwell.observe_phase();
        if(observed.time)g.dwell.observe(*observed.time);
        if(!observed.time_status)return;
        const auto& s=*observed.time_status;
        g.dwell.observe(s);
        if(g.goal.done(frequency_refs,choices)) {stop_guide(true);return;}
        const bool need_audio=!frequency_refs.has_scale_since(g.goal.first_frequency);
        if(g.next_due(s,need_audio,frequency_refs.ats_checked())) {guide_action();return;}
        f(F::legacy_time_scan_status).text="ATS · "+std::to_string(g.target()/1000-1)+" kHz USB · "+
            std::to_string(s.seconds)+" s · "+(frequency_refs.ats_checked()?"checking audio":
            frequency_refs.ats_rf()?"checking RF stability":"checking WWV");
        ++revision;
    }
    void accumulate_ft(const legacy::MonitorSnapshot& observed) {
        if(virtual_radio::active()||!ft_measurement()||!selected||borrowed()||reconfigure||!snapshot.listening||
           pending_tx||snapshot.transmitting||!session.active()||capture_source.empty()||
           observed.loss||!observed.active||!observed.sample_origin||
           observed.segment!=observed.capture_segment||observed.detections.empty())return;
        if(scan) {
            if(!scan->receiving||scan->segment!=snapshot.audio_segment||capture_source!=scan->serial)return;
        } else if(!live_relay||live_relay!=satellites.live_ft_preset()||
                  satellites.scan_serial()!=capture_source)return;
        const auto& row=scan?legacy::frequencies()[*scan->entry]:*live_relay;
        if(scan&&(row.satellite_norad?!satellites.scan_tuned(row):!console_rig.scan_tuned()))return;
        const auto pair=TimeChoices::local_pair();
        if(std::abs(std::chrono::duration<double>(pair.observed-*observed.sample_origin).count()-
                    double(observed.sample_end)/legacy::sample_rate)>.5)return;
        bool added=false;
        for(const auto& hit:observed.detections) {
            if(!hit.ft_calibration||!hit.ft_start_utc||hit.config.mode!=row.profile)continue;
            std::optional<double> rate;
            std::optional<satellite::Position> relay;
            if(row.satellite_norad) {
                // Use the already decoded, live capture. Timing needs no
                // radio calibration and does not enter the World map fit.
                satellites.observe_ft_clock(row,hit,pair.wall_us*1.e-6);
                if(hit.config.mode!=Mode::ft4)continue;
                const double utc=std::chrono::duration<double>(hit.ft_start_utc->time_since_epoch()).count();
                relay=satellites.ft_position(row,utc);
                if(!relay)continue;
                rate=relay->range_rate_km_s;
            }
            const double ppm=scan?scan->survey.value_or(ReceiverCorrection{}).sample_ppm:live_sample_ppm;
            if(ft_survey.observe(hit,row,capture_source,ppm,scan_clock(),pair,rate,relay,
                                 observed.capture_segment,live_shift_hz)) {
                added=true;
                if(scan)++scan->ft_hits;
            }
        }
        if(added&&ft_panel()) {time_rows();frequency_rows();time_readout();}
        else if(added)gnss_readout(pair);
    }
    void poll_monitor() {
        auto& p=*this;
        auto observed=p.monitor.poll();
        auto& ft=p.f(F::legacy_ft_status).text;
        auto message=std::move(observed.ft_status);
        if(message.empty()&&p.snapshot.listening&&p.snapshot.sample_end)message="FT4 + FT8 · listening";
        if(ft!=message){ft=std::move(message);++p.revision;}
        if(p.suite_running) {
            if(p.simulation.selected())p.update_simulation();
            else p.update_suite(observed);
        }
        if(p.scan&&p.scan->reference_row)return; // No FT phase or clock evidence from the local tone.
        p.accumulate_ft(observed);
        if(p.capture_segment!=observed.capture_segment) {
            p.ft_survey.motion.capture_changed(observed.capture_segment);
            p.capture_segment=observed.capture_segment;
            p.time_status.reset();
            p.clock.invalidate_latest();p.time_readout();
        }
        const bool own_time=!virtual_radio::active()&&(!p.ats()||(p.selected&&!p.borrowed()&&!p.reconfigure&&
            !p.suite_running&&!p.practicing&&p.snapshot.listening&&p.capture_source==p.ats_key()));
        if(own_time&&observed.segment==observed.capture_segment&&observed.time_status) {
            p.time_status=observed.time_status;
            if(!p.clock.has_reading())p.time_readout();
        }
        p.ft_replies.update(observed,p.satellite_ft()&&p.snapshot.listening&&!p.pending_tx&&
            !p.snapshot.transmitting&&!p.hidden&&!p.blocked?std::optional{p.settings.config.mode}:std::nullopt,
            p.f(F::legacy_callsign).text,virtual_radio::now());
        p.reply_options();
        if(observed.segment==observed.capture_segment) {
            bool added=false;
            const auto* row=own_time?p.time_station():nullptr;
            const auto hz=row&&row->group=="Time"?time_rf(*row):0;
            auto distance=[&](legacy::TimeSource source) {
                if(!hz)return 0.;
                const auto site=p.satellites.time_site();
                return legacy::detail::time_distance_km(row->time_preset,source,site.latitude_deg,site.longitude_deg,hz).value_or(0.);
            };
            if(!virtual_radio::active()&&p.scan&&p.scan->timing()&&p.scan->entry&&p.scan->receiving&&!observed.loss) {
                if(observed.time_phase)p.scan->dwell.observe_phase();
                if(observed.time)p.scan->dwell.observe(*observed.time);
                if(observed.time_status)p.scan->dwell.observe(*observed.time_status);
            }
            if(row&&!observed.loss&&observed.time_status&&p.time_status&&
               !p.suite_running&&!p.practicing&&!p.observing()&&!p.satellites.visible()&&
               p.frequency_refs.observe(*row,*p.time_status,distance(legacy::TimeSource::unknown),
                                        observed.capture_segment,p.scan_clock(),p.capture_source,
                                        p.controlled()?&ic7100:p.ats()?&ats_mini:nullptr,
                                        p.scan?p.scan->survey:std::nullopt))p.frequency_rows();
            if(own_time&&observed.time) {
                p.clock.receive(*observed.time);
                if(!observed.loss)added=p.choices.calendar(*observed.time,TimeChoices::local_pair(),hz,distance(observed.time->source));
            }
            if(own_time&&!observed.loss&&observed.time_phase) {
                const auto& phase=*observed.time_phase;
                const bool accepted=p.choices.phase(phase,hz,distance(legacy::TimeSource::wwv));
                if(accepted&&phase.period_s==1&&row&&row->time_preset==legacy::TimePreset::wwv_usb&&
                   (p.ats()||(p.scan&&p.scan->timing()&&p.scan->receiving))&&
                   p.frequency_refs.identify(hz,observed.capture_segment,phase.correction_us,
                                             p.scan_clock(),p.capture_source))p.frequency_rows();
                added=accepted||added;
            }
            // FT8 is a phase cue only. Keep replay, acquisition tests and
            // simulated input out of the operator's clock choices.
            if(!virtual_radio::active()&&!p.ft_measurement()&&!p.suite_running&&!p.practicing&&observed.sample_origin&&
               std::abs(std::chrono::duration<double>(Waterfall::Clock::now()-*observed.sample_origin).count()-
                        double(observed.sample_end)/legacy::sample_rate)<.5) {
                if(auto offset=p.ft8_cue.update(observed))added=p.choices.ft8(*offset)||added;
            } else p.ft8_cue.reset();
            if(added)p.time_rows();
            if(added||observed.time)p.time_readout();
            if(own_time&&p.guide)p.guide_observation(observed);
        }
        if(Waterfall::Clock::now()>=p.clock_update)p.time_readout();
        // A background Legacy listener still owns the input. Switch clocks
        // only when observing another modem's capture.
        const bool external=(!p.selected||p.borrowed())&&!p.snapshot.active;
        const auto scan_label=p.scan&&p.scan->entry?legacy::frequencies()[*p.scan->entry].label:std::string_view{};
        p.traffic.consume(observed,p.settings.config,p.snapshot.listening,
                          external?std::nullopt:std::optional{p.snapshot.audio_segment},
                          p.f(F::legacy_sos_notifications).checked,p.satellites.visible()||p.observing(),scan_label);
        if(external&&p.waterfall.update(observed.recent_samples,observed.audio_revision,
                observed.active,false,Waterfall::Clock::now(),{observed.segment,true},observed.sample_end)) {
            p.history_state();++p.revision;
        }
        p.monitor_loss=observed.loss;
        if(observed.status!=p.monitor_status) {p.monitor_status=std::move(observed.status);++p.revision;}
    }
    void start_scan(bool time=false,bool ft=false) {
        close_labels();
        scan.emplace(Scan{settings.config,valid,std::string(console_rig.scan_serial())});
        scan->slot=f(F::legacy_ft_slot).selected;
        if(ft) {
            correction_text(false);
            if(!ft_panel()&&map_panel!=C::legacy_map_gnss)map_panel=C::legacy_map_ft_time;
            time_rows();frequency_rows();time_readout();
            scan->search.emplace(f(F::legacy_ft_satellites).checked,
                map_panel==C::legacy_map_gnss||f(F::legacy_gnss_write).checked);
            if(scan->search->satellites()) {
                satellites.begin_ft_scan(matrix_station);
                update_ft_map(true);
            }
        }
        if(time) {
            const auto site=satellites.time_site();
            scan->time_entries=time_queue(f(F::legacy_time_scan_scope).selected,site.latitude_deg,site.longitude_deg);
            if(f(F::legacy_ten_mhz_reference).checked) {
                scan->reference.emplace();
                // Under the declaration the 10 MHz broadcast channel is
                // contaminated. Never count it again as a distant station.
                std::erase_if(scan->time_entries,[](auto i) {
                    return time_rf(legacy::frequencies()[i])==ReferenceSweep::rf;
                });
            }
            if(!scan->timing()) {scan.reset();return;}
            correction_text(false);
            choices.begin_scan();time_rows();time_readout();
            const auto& precision=f(F::legacy_time_precision).selected;
            scan->dwell=TimeDwell::target(precision);
            frequency_refs.begin_scan(scan->dwell.quick());frequency_rows();
            scan->goal={choices.generation(),frequency_refs.generation(),precision!="quick",!scan->dwell.quick()};
            scan->priority.assign(legacy::frequencies().size(),5);
            if(scan->dwell.quick()) {
                // USB can contribute both a beat and a time cue. Don't
                // spend time on duplicate AM paths first.
                const auto rows=legacy::frequencies();
                std::stable_partition(scan->time_entries.begin(),scan->time_entries.end(),
                    [&](auto i){return rows[i].radio_mode=="USB";});
                // At WWV/WWVB sites the HF dials supply much more RF
                // leverage and can also produce a short second-phase cue.
                // Preserve the regional shortlist and other regions' order.
                auto& queue=scan->time_entries;
                if(rows[queue.front()].time_preset==legacy::TimePreset::lf60)
                    std::stable_partition(queue.begin(),queue.end(),[&](auto i) {
                        const auto& r=rows[i];
                        return r.time_preset==legacy::TimePreset::wwv_usb&&time_rf(r)<=10000000&&
                            legacy::detail::time_distance_km(r.time_preset,legacy::TimeSource::unknown,
                                site.latitude_deg,site.longitude_deg,time_rf(r)).value_or(21000)<4000;
                    });
            }
        }
        scan_status("Preparing receive scan…");
        session.cancel();refresh();++revision;
    }
    void stop_scan(bool finished=false) {
        if(!scan)return;
        session.cancel();
        satellites.show(false);
        console_rig.scan_finish();console_rig.show(selected);
        settings.config=scan->original;
        settings.config.historical_search=f(F::legacy_historical_search).checked;
        const bool time=scan->timing();
        const bool ft=scan->ft();
        if(ft) {
            ft_survey.motion.clear();
            satellites.end_ft_scan();
            scan_status("FT scan stopped · "+std::to_string(ft_survey.time.count())+" timing · "+
                std::to_string(ft_survey.frequency.count())+" baseband · review selections");
        }
        if(time) {
            const bool quick=scan->dwell.quick();
            frequency_refs.expire_scan(scan_clock());
            choices.finish_scan(TimeChoices::local_pair(),quick);frequency_refs.finish_scan();
            time_rows();frequency_rows();
            const auto cue=scan->goal.cue(choices);
            const bool ready=scan->goal.done(frequency_refs,choices);
            const std::string outcome=!finished||!ready?
                (frequency_refs.shift_only()?"Stopped · RF only":
                 frequency_refs.audio_only()?"Stopped · audio only":"Stopped"):
                std::string(frequency_refs.rf_limited()?
                    (frequency_refs.audio_only()?"Audio ready · RF unchanged":"Reference limited · unchanged"):
                    "Frequency ready")+(cue==TimeChoices::Cue::none?" · no time cue":
                cue==TimeChoices::Cue::phase?" · phase only":" · date found");
            const auto reference=frequency_refs.has_reference()?" · 10 MHz ref":
                scan->reference_missed?" · 10 MHz unconfirmed":"";
            f(F::legacy_time_scan_status).text=outcome+reference+" · "+
                std::to_string(choices.checked())+" time / "+std::to_string(frequency_refs.checked())+
                " freq checked · "+std::to_string(scan->completed)+" visits · "+std::to_string(scan->quiet)+" quiet";
        }
        if(scan->slot=="even"||scan->slot=="odd")f(F::legacy_ft_slot).selected=scan->slot;
        valid=scan->valid;scan.reset();
        if(ft) {update_ft_map(true);gnss_readout(TimeChoices::local_pair());}
        radio.scan_highlight(SIZE_MAX);
        retune();changed_settings();scan_summary();
        const bool satellite_warning=satellites.take_scan_warning();
        if(console_rig.take_scan_warning()||satellite_warning) {
            scan_status("Scan stopped · radio restoration uncertain · check PTT, VFOs and settings");
            f(F::legacy_status).text=f(F::legacy_scan_status).text;
            if(time||ft)f(F::legacy_time_scan_status).text="Check PTT and radio restoration";
        }
    }
    // Only an explicitly enabled scan may borrow the satellite receiver.
    // Never transfer an inferred location between physical receivers.
    std::optional<std::size_t> ft_pass(double utc,Scan::Time now) {
        if(ft_survey.motion.active()||!scan->search->satellites())return {};
        if(!satellites.visible()) {
            std::optional<ScanStation> hint;
            bool corroborated=false;
            if(!scan->serial.empty()&&scan->serial==ft_survey.source) {
                const auto region=ft_survey.region.estimate(now);
                if(region&&region->local) {
                    hint=ScanStation{region->site,region->radius_miles};
                    corroborated=region->corroborated;
                }
            }
            satellites.ft_region(hint,corroborated);
        }
        return scan->search->satellite(now,[&](std::size_t i) {
            return satellites.ft_calibration_available(legacy::frequencies()[i],utc);
        });
    }
    // No capture can be reused across dials. Wait for the old worker before
    // handing a pinned physical radio from one tuning owner to the other.
    bool prepare_scan(double utc) {
        auto& state=*scan;
        const auto now=scan_clock();
        if(state.timing()) {
            if(frequency_refs.expire_scan(now))frequency_rows();
            if(choices.expire())time_rows();
        }
        if(state.entry||state.reference_row)return true;
        if(session.active()||now<state.next)return false;
        const bool covered=state.repeat||state.cursor==state.time_entries.size();
        if(state.timing()&&(state.dwell.quick()||covered)&&state.goal.done(frequency_refs,choices)) {
            stop_scan(true);return false;
        }
        if(state.timing()&&!state.revisit&&state.cursor==state.time_entries.size()) {
            // Always retain the full scope. A quiet dial can recover and an
            // earlier success can age out while we seek the other correction.
            std::stable_sort(state.time_entries.begin(),state.time_entries.end(),
                [&](auto a,auto b){return state.priority[a]<state.priority[b];});
            state.cursor=0;state.repeat=true;
            if(state.reference&&!frequency_refs.has_reference())state.reference.emplace();
        }
        if(state.reference&&!state.reference->finished()) {
            const auto row=state.reference->station();
            satellites.show(false);console_rig.show(true);
            if(!console_rig.scan_prepare(row,state.serial)) {
                state.next=now+std::chrono::seconds(1);
                scan_status("10 MHz · waiting for the paired IC-7100");return false;
            }
            state.reference_row=row;state.started=now;
            if(!state.reference->position)state.reference->first=now;
            settings.config.mode=Mode::bpsk31;
            settings.config.carrier_hz=row.audio_hz;valid=true;
            ft8_cue.reset();time_status.reset();monitor.retune();
            clock.invalidate_latest();time_readout();changed_settings();
            return true;
        }
        const auto& queue=state.timing()?state.time_entries:radio.scan_entries();
        const auto candidates=state.ft()?state.search->size():queue.size();
        const bool time_only=state.timing()&&(state.dwell.quick()||state.repeat)&&
            state.goal.wait_for_time&&frequency_refs.agreed_since(state.goal.first_frequency);
        for(std::size_t n=0;n<candidates;++n) {
            if(state.timing()&&!state.revisit&&state.cursor>=queue.size())break;
            state.rechecking=state.revisit.has_value();
            std::size_t index;
            if(state.ft()) {
                auto next=ft_pass(utc,now);
                if(next)state.search->interrupt();
                else next=ft_survey.motion.active()?state.search->motion_dial(now):state.search->next_dial(now,utc);
                if(!next)break;
                index=*next;
            } else {
                index=state.rechecking?*state.revisit:queue[state.cursor++];
                state.revisit.reset();
                if(!state.timing())state.cursor%=queue.size();
            }
            const auto& row=legacy::frequencies()[index];
            if(time_only&&!calendar_preset(row.time_preset))continue;
            if(state.timing())state.priority[index]=5; // no audio or no tuning
            if(row.satellite_norad) {
                if(!state.ft()&&!satellites.scan_available(row,utc))continue;
                if(!satellites.scan_pin(state.serial)) {
                    if(state.ft())state.search->finish(index,now,0,true);
                    continue;
                }
                console_rig.show(false);
                satellites.show(true);
                if(!satellites.scan_prepare(row)) {
                    if(state.ft())state.search->finish(index,now,0,true);
                    continue;
                }
            } else {
                satellites.show(false);
                console_rig.show(true);
                if(!console_rig.scan_prepare(row,state.serial)) {
                    if(state.ft())state.search->finish(index,now,0,true);
                    continue;
                }
            }
            state.entry=index;state.started=now;state.survey.reset();state.ft_hits=0;
            // WSPR has no chat profile. Its decoder runs independently in
            // the wideband monitor along with the FT4 and FT8 receivers.
            settings.config.mode=row.profile.value_or(Mode::bpsk31);
            settings.config.carrier_hz=row.audio_hz;valid=true;
            ft8_cue.reset();time_status.reset();
            monitor.retune(row.time_preset);clock.invalidate_latest();time_readout();
            changed_settings();
            return true;
        }
        if(state.timing()) {
            // No usable tuning owner or no eligible dial in this suffix.
            // Avoid polling an unavailable radio in a tight loop.
            state.next=now+std::chrono::seconds(1);
            scan_status("Waiting for an eligible time signal · retrying");
            return false;
        }
        satellites.show(false);console_rig.show(false);
        if(state.ft())scan_status("Waiting for paired IC-7100 USB · retrying");
        else scan_status(satellites.scan_ready()?"Waiting for a visible satellite or usable receive preset…":
                                             "Satellite tracking stopped or edits pending · check Satellite setup");
        state.next=now+std::chrono::seconds(2);
        return false;
    }
    bool advance_reference(Scan& state,Scan::Time now) {
        auto& sweep=*state.reference;
        const auto& row=*state.reference_row;
        const auto label="10 MHz ref "+std::to_string(sweep.position+1)+"/5 · "+
            std::to_string(row.dial_hz)+" Hz USB-D · "+std::to_string(row.audio_hz)+" Hz · ";
        if(state.serial.empty())state.serial=console_rig.scan_serial();
        ReferenceCapture::Report report;
        if(console_rig.scan_tuned()&&state.capture&&snapshot.listening&&!reconfigure&&session.active()&&
           !state.serial.empty()&&capture_source==state.serial) {
            report=state.capture->poll();
            if(!state.receiving)state.receiving=now;
            // Stop each clean fit at the first useful resolution. A noisy
            // visit can improve for a few more seconds, never indefinitely.
            const auto precision=f(F::legacy_time_precision).selected;
            const double goal=precision=="fine"?.00025:precision=="standard"?.0005:.001;
            const bool good=report.point&&report.point->error_hz<=goal;
            const bool quiet=report.quiet&&report.samples>=10000;
            if(!good&&!quiet&&report.samples<10*8000+2000&&now-*state.receiving<std::chrono::seconds(14)) {
                scan_status(label+"Listening · "+std::to_string(report.samples/8000)+" s");return true;
            }
        } else {
            state.receiving.reset();
            const bool held=console_rig.scan_ptt();
            if(held)state.started=now;
            scan_status(label+(held?"PTT held · paused":"Waiting for verified USB audio"));
            if(held||now-state.started<std::chrono::seconds(12))return true;
        }
        sweep.advance(report.point,report.seconds);
        if(sweep.finished()) {
            const auto fit=sweep.result();
            state.reference_missed=!(fit&&OscillatorAccess::recent(fit->measured,now)&&
                frequency_refs.reference(*fit,state.serial));
            if(!state.reference_missed)frequency_rows();
        }
        session.cancel();state.reference_row.reset();state.capture.reset();state.receiving.reset();
        scan_status(state.reference_missed?"10 MHz unconfirmed · checking broadcasts":"10 MHz · advancing…");
        return false;
    }
    bool advance_scan(double utc) {
        auto& state=*scan;
        if(state.reference_row)return advance_reference(state,scan_clock());
        const auto index=*state.entry;
        const auto& row=legacy::frequencies()[index];
        const auto now=scan_clock();
        const bool sat=row.satellite_norad!=0;
        const bool tuned=sat?satellites.scan_tuned(row):console_rig.scan_tuned();
        const bool ptt=sat?satellites.scan_ptt():console_rig.scan_ptt();
        if(state.serial.empty())state.serial=sat?satellites.scan_serial():console_rig.scan_serial();
        const auto advance=[&](std::string status) {
            session.cancel();state.entry.reset();state.receiving.reset();
            radio.scan_highlight(SIZE_MAX);scan_status(std::move(status));
            return false;
        };
        if(state.ft()&&!sat&&!ptt&&state.search->satellites()&&now>=state.next_pass_check) {
            state.next_pass_check=now+std::chrono::seconds(1);
            if(ft_pass(utc,now)) {
                // A pass may rise during a long terrestrial slot. Never
                // carry a partial waveform into the new receiver segment.
                if(state.ft_hits)state.search->finish(index,now,state.ft_hits);
                state.search->interrupt();
                return advance("Acquiring satellite FT4…");
            }
        }
        const bool quick=state.timing()&&state.dwell.quick();
        const auto label=state.timing()?(state.rechecking?"Recheck ":state.repeat?"Retry ":"")+std::to_string(state.cursor)+"/"+std::to_string(state.time_entries.size())+
            " · "+std::to_string(time_rf(row)/1000)+" kHz · ":std::string(row.label)+" · ";
        if(state.ft()&&!ptt&&state.search->return_due(now,utc))
            return advance("Returning for the next FT slot…");
        if(!tuned||!snapshot.listening||reconfigure||!snapshot.sample_end||!session.active()) {
            state.receiving.reset();radio.scan_highlight(SIZE_MAX);
            if(ptt)state.started=now;
            const auto& detail=f(sat?F::legacy_sat_status:F::legacy_rig_status).text;
            scan_status(label+(ptt?"PTT held · scan paused":failed?snapshot.error:
                tuned?"Waiting for USB audio…":detail.substr(0,detail.find('\n'))));
            if(ptt||((!sat||satellites.scan_available(row,utc))&&now-state.started<std::chrono::seconds(12)))
                return true;
        } else {
            if(!state.receiving||state.segment!=snapshot.audio_segment) {
                state.receiving=now;state.segment=snapshot.audio_segment;
                state.ft_hits=0;state.audio_utc=utc;
                if(state.timing())state.dwell=TimeDwell::target(f(F::legacy_time_precision).selected,state.repeat||state.rechecking);
                radio.scan_highlight(index);
                if(state.ft()&&!sat) {
                    auto& search=*state.search;
                    search.tuned(std::chrono::duration<double>(now-state.started).count());
                    if(!ft_survey.motion.active()&&search.reserve(index,now,utc,double(snapshot.sample_end)/legacy::sample_rate))
                        return advance("Checking other dials before the next FT slot…");
                }
            }
            state.started=now;
            const auto duration=std::chrono::duration<double>(now-*state.receiving).count();
            if(state.timing()) {
                const auto aim=state.goal.aim(choices,frequency_refs);
                const bool frequency_needed=!frequency_refs.agreed_since(state.goal.first_frequency);
                if(quick&&frequency_needed&&!state.repeat&&!state.revisited&&aim==QuickAim::scale) {
                    const auto hz=frequency_refs.missing_spacing();
                    if(hz==time_rf(row)) {
                        state.dwell.retry=true;
                        state.revisited=true;
                    } else if(hz) {
                        for(auto j:state.time_entries) {
                            const auto& candidate=legacy::frequencies()[j];
                            if(candidate.time_preset!=legacy::TimePreset::wwv_usb||time_rf(candidate)!=hz)continue;
                            state.revisit=j;state.revisited=true;break;
                        }
                    }
                }
                const auto& dwell=state.dwell;
                const bool done=quick&&state.goal.done(frequency_refs,choices)&&
                    (frequency_refs.cross_checked()||dwell.cue_seen||dwell.stable>=3);
                if(!done&&!dwell.ready(duration,row.time_preset,aim,frequency_needed)) {
                    auto left=dwell.limit(row.time_preset,aim)-duration;
                    const auto stage=dwell.screening()&&(quick||state.repeat)?(state.repeat?"weak check 8 s":"check 0.5 s"):
                        !quick?"":dwell.timing_window(row.time_preset,aim)?"time cue · ":
                        dwell.scale_window(row.time_preset,aim)?"audio scale · ":"carrier · ";
                    const auto cue=state.goal.cue(choices);
                    const auto progress=!frequency_needed&&aim==QuickAim::time?" · frequency ready · seeking time":
                        cue==TimeChoices::Cue::dated?" · date found":cue==TimeChoices::Cue::phase?" · phase only":
                        choices.cue_since(state.goal.first_clock)!=TimeChoices::Cue::none?" · time needs cross-check":
                        state.repeat?" · seeking frequency":"";
                    scan_status(label+(frequency_refs.has_reference()?"10 MHz ref · ":
                        state.reference_missed?"10 MHz unconfirmed · ":"")+"Listening · "+stage+(dwell.screening()&&(quick||state.repeat)?std::string{}:
                        "≤"+std::to_string(int(std::ceil(left)))+" s")+progress);
                    return true;
                }
                if(dwell.screening()&&dwell.screen_complete)++state.quiet;
                state.priority[index]=dwell.priority();
                ++state.completed;
            } else if(state.ft()&&state.search->probing()) {
                if(snapshot.recent_samples.size()>=4096&&capture_source==state.serial&&!state.serial.empty()) {
                    state.search->sampled(index,now,ft_activity(snapshot.recent_samples));
                    return advance("Surveying FT activity between slots…");
                }
                if(duration>=1.)return advance("Ending short FT check…");
                scan_status(label+"Activity check · 0.5 s · RX only");
                return true;
            } else {
                if(state.ft()&&ft_survey.motion.hold(row.dial_hz,now)) {
                    scan_status(label+(ft_survey.motion.recording()?"Recording parked reference":"Monitoring motion")+" · RX only");
                    return true;
                }
                const auto left=(state.ft()?state.search->listen_seconds(index,state.audio_utc,state.ft_hits>0):
                                             RadioPanel::scan_dwell(row)+2.)-duration;
                if(left>0) {
                    auto status=label+(state.ft()?"":"Listening · ")+std::to_string(int(std::ceil(left)))+" s · ";
                    if(state.ft()) {
                        status+=std::to_string(ft_survey.time.result().count)+" time / "+
                            std::to_string(ft_survey.frequency.result().count)+" baseband selected";
                        if(state.search->satellites())
                            status+=std::string(sat?" · ":" · watching passes · ")+satellites.ft_station_label();
                        else status+=" · RX only";
                    } else status+=f(F::legacy_ft_status).text;
                    scan_status(std::move(status));
                    return true;
                }
            }
            // A single continuously available channel needs no periodic gap.
            if(!state.map()&&radio.scan_entries().size()==1) {state.receiving=now;return true;}
        }
        if(state.ft()) {
            if(state.receiving)state.search->completed(index,now,state.audio_utc,state.ft_hits);
            else state.search->finish(index,now,0,true);
            if(sat&&state.receiving&&ft_pass(utc,now)==index) {
                state.receiving=now;state.audio_utc=utc;state.ft_hits=0;
                return true;
            }
        }
        return advance("Advancing receive scan…");
    }
    bool simplex() const {return controlled()||simulation.selected();}
    void satellite_profile(bool reset_data=false) {
        const auto wanted=satellites.requested_profile();
        if(!wanted||(*wanted==Mode::morse&&!reset_data&&f(F::legacy_sat_operation).selected=="data"))return;
        if(!reset_data&&*wanted==settings.config.mode&&valid)return;
        settings.config.mode=*wanted;
        settings.config.carrier_hz=*wanted==Mode::morse?700:legacy::satellite_ft_audio_hz;
        for(const auto& profile:profiles)if(profile.mode==*wanted)f(F::legacy_profile).selected=profile.id;
        f(F::legacy_carrier).text=std::to_string(int(settings.config.carrier_hz));
        valid=true;
    }
    void submitted(std::shared_ptr<virtual_radio::Endpoint> endpoint={}) {
        const auto transmission=session.poll().transmission;
        if(endpoint&&!pending_tx->text.empty()&&pending_tx->signing.public_keys.empty()) {
            diagnostic_tx_endpoint=std::move(endpoint);
            diagnostic_tx_transmission=transmission;
            diagnostic_tx_bytes=pending_tx->text.size();
        }
        traffic.presentation.submitted(pending_tx->text,transmission);
        if(pending_tx->slot)ft_attempt=FtAttempt{*pending_tx->slot,settings.config.mode,transmission};
        pending_tx.reset();
    }
    void start_loopback() {
        auto output=settings;
        output.device=practice_output();
        output.signing=pending_tx->signing;
        output.ft_slot=pending_tx->slot;
        session.test_loopback_text(output,output.signing.public_keys.empty()?pending_tx->text:"Public key");
        submitted();
    }
    void observe() {
        auto next=session.take_snapshot();
        // Diagnostics are local to the selected virtual station. A retained
        // Endpoint cannot append after its station has been shut down or
        // replaced, and these records contain no decoded text.
        if(diagnostic_rx_endpoint&&!next.live_loopback) {
            for(const auto& event:next.events) {
                if(event.transmitted||!event.serial||event.serial<=diagnostic_rx_serial)continue;
                diagnostic_rx_serial=event.serial;
                // A Legacy text event can be just one decoded character.
                virtual_radio::record(diagnostic_rx_endpoint,{.modem=virtual_radio::Modem::legacy,
                    .outcome=virtual_radio::Outcome::observation,.bits=event.text.size()*8});
            }
        }
        if(diagnostic_rx_endpoint&&!next.listening) {
            if(!next.error.empty())virtual_radio::record(diagnostic_rx_endpoint,
                {virtual_radio::Modem::legacy,virtual_radio::Outcome::rx_failed});
            diagnostic_rx_endpoint.reset();diagnostic_rx_serial=0;
        }
        if(diagnostic_tx_endpoint&&next.transmission==diagnostic_tx_transmission&&!next.active) {
            const bool played=diagnostic_tx_bytes&&next.sent_bytes>=diagnostic_tx_bytes;
            const auto outcome=played?virtual_radio::Outcome::played:
                !next.error.empty()?virtual_radio::Outcome::tx_failed:virtual_radio::Outcome::cancelled;
            virtual_radio::record(diagnostic_tx_endpoint,{virtual_radio::Modem::legacy,outcome,
                static_cast<std::uint64_t>(diagnostic_tx_bytes)*8,virtual_radio::Backend::cpu});
            diagnostic_tx_endpoint.reset();diagnostic_tx_bytes=0;diagnostic_tx_transmission=0;
        }
        traffic.consume(next,listening);
        if(ft_attempt) {
            // Generated text can be echoed before a failed drain. Only the
            // matching committed submission gets a local playback record.
            if(next.transmission==ft_attempt->transmission&&next.sent_bytes) {
                traffic.ft_played(ft_attempt->mode,ft_attempt->slot);
                ft_attempt.reset();
            } else if(!next.active||next.transmission!=ft_attempt->transmission)ft_attempt.reset();
        }
        if(next.revision!=snapshot.revision) {
            const bool satellite_rx=satellites.visible()&&!scan&&next.listening&&!next.transmitting;
            if(satellite_rx&&next.audio_revision!=snapshot.audio_revision)
                last_satellite_audio=Waterfall::Clock::now();
            if(!next.error.empty()) {
                // A failed live send ends that attempt. Resume paired RX,
                // preserving the diagnostic until the next explicit send.
                const bool send_failure=controlled()&&radio_output;
                failed=!send_failure;
                if(failed&&controlled())capture_retry=Waterfall::Clock::now()+std::chrono::seconds(2);
                if(send_failure)radio_tx_error=next.error;
                f(F::legacy_status).text=next.error;
            } else if(valid&&!reconfigure&&(next.status!=snapshot.status||!snapshot.error.empty()||
                      (satellite_rx&&!pending_tx&&next.sample_end&&!snapshot.sample_end))) {
                auto status=satellite_rx&&!next.sample_end?"Opening IC-7100 USB audio…":next.status;
                if(controlled()&&!radio_tx_error.empty())status+=" · "+radio_tx_error;
                f(F::legacy_status).text=std::move(status);
            }
            if(!next.active)radio_output=false;
            snapshot=std::move(next);tx_time();++revision;
        }
        if(cancelling) {
            if(!snapshot.active) {cancelling=false;++revision;}
            else f(F::legacy_status).text="Cancelling transmission…";
        }
        if((selected||snapshot.active)&&waterfall.update(snapshot.recent_samples,snapshot.audio_revision,
                snapshot.active,snapshot.transmitting&&!snapshot.listening,Waterfall::Clock::now(),snapshot.audio_segment,snapshot.sample_end))
            ++revision;
        refresh();
    }
};
Controller::Controller(std::function<bool()> acquire,ClockSetter set_clock,matrix_ui::SatelliteHardware hardware,ScanClock now)
    :impl_(std::make_unique<Impl>(std::move(acquire),std::move(set_clock),std::move(hardware),std::move(now))) {}
Controller::~Controller()=default;
void Controller::set_developer_mode(bool enabled) {
    auto& p=*impl_;
    auto& rig=p.f(F::legacy_rig);
    auto& options=rig.options;
    const auto ats=std::ranges::find(options,ats_mini.control,&ui::Option::id);
    if(enabled==(ats!=options.end()))return;
    if(enabled)options.push_back({ats_mini.control,ats_mini.connection});
    else {
        options.erase(ats);
        if(rig.selected==ats_mini.control) {
            // Both profiles are manually tuned. Drop the experimental
            // calibration even if another owner currently locks this menu.
            const bool receiving=p.ats()&&p.selected&&!p.borrowed()&&!p.suite_running&&rig.enabled;
            p.stop_guide();
            rig.selected="manual";
            p.revoke_prior();p.time_receiver();
            p.frequency_refs.profile(false,{});p.frequency_rows();
            if(receiving) {p.retune();p.changed_settings();}
        }
    }
    ++p.revision;
}
void Controller::selected(bool value) {
    auto& p=*impl_;if(p.closing||p.selected==value)return;
    p.selected=value;p.watch_keys|=value;p.background=false;++p.revision;
    if(!value) {
        radio_page(false);
        dismiss_distress();
        p.waterfall.end_drag();
        if(!p.detached&&p.waterfall.replaying())p.waterfall.live();
        p.satellite_view=false;suite_page(false);practice_page(false);p.pending_tx.reset();p.session.cancel();
    }
    else {p.console=true;p.failed=false;}
    p.station_owner();
    if(p.ats())p.retune();
    p.configure_monitor();p.refresh();
}
void Controller::suspend() {
    auto& p=*impl_;
    if(p.closing||p.suspended)return;
    selected(false);
    close_monitor();
    radio_page(false);
    satellite_page(false);
    suite_page(false);
    practice_page(false);
    p.suspended=true;
    p.pending_tx.reset();
    p.session.cancel();
    p.satellites.show(false);
    p.console_rig.show(false);
    p.practice.stop_audio();
    p.clock.cancel();
    p.clock.invalidate_latest();
    p.configure_monitor();
    ++p.revision;
}
void Controller::resume() {
    auto& p=*impl_;
    if(p.closing||!p.suspended)return;
    p.suspended=false;
    // A radio change hides both tuners even when Matrix or Fast keeps
    // borrowing the same one. Reopen its view for the next discovery poll.
    if(p.borrowed())p.station_owner();
    p.configure_monitor();
    ++p.revision;
}
bool Controller::suspending() const {
    const auto& p=*impl_;
    return p.suspended&&(p.session.active()||p.clock.busy()||p.keys.busy()||!p.traffic.ready_to_close());
}
void Controller::station_role(bool observe_matrix,bool external_console,bool external_satellite) {
    auto& p=*impl_;
    using Role=Impl::Role;
    const auto role=observe_matrix?Role::matrix_observer:external_satellite?Role::external_satellite:
        external_console?Role::external_console:Role::normal;
    if(p.closing||p.role==role)return;
    p.stop_guide();p.stop_scan();
    dismiss_distress();
    if(p.suite_running)p.end_suite(true);
    if(p.practice.audio_active()) {
        p.practice.stop_audio();
        p.f(F::legacy_practice_audio).checked=false;
    }
    p.pending_tx.reset();p.session.cancel();
    p.role=role;
    p.station_owner(true);
    p.changed_settings();
}
void Controller::receive_path(satellite::ReceivePath path,bool if_consumer) {
    auto& p=*impl_;
    if(p.closing||(p.receive_path==path&&p.if_consumer==if_consumer))return;
    const bool fixed_path_changes=p.receive_path!=path;
    p.receive_path=path;
    p.if_consumer=if_consumer;
    p.console_path();
    if(fixed_path_changes&&p.console_rig.direct()&&!p.borrowed()) {
        p.pending_tx.reset();
        p.changed_settings();
    }
}
bool Controller::console_if_active() const {
    return console_if_dial()!=0;
}
double Controller::console_if_radius() const {
    return impl_->satellites.external_if_radius();
}
std::uint64_t Controller::console_if_epoch() const {
    const auto& p=*impl_;
    if(p.closing||!p.if_consumer)return 0;
    if(p.role==Impl::Role::external_satellite)return p.satellites.external_if_epoch();
    return p.role==Impl::Role::external_console?p.console_rig.if_epoch():0;
}
std::uint64_t Controller::console_if_dial() const {
    const auto& p=*impl_;
    if(p.closing||!p.if_consumer)return 0;
    if(p.role==Impl::Role::external_satellite)return p.satellites.external_if_dial();
    return p.role==Impl::Role::external_console?p.console_rig.if_dial():0;
}
audio::ReceiveTuning Controller::console_if_tuning() const {
    if(!console_if_active())return {};
    if(impl_->role==Impl::Role::external_satellite)return impl_->satellites.external_if_tuning();
    return impl_->console_rig.if_tuning();
}
std::optional<std::string> Controller::radio_audio() const {
    const auto& p=*impl_;
    if(p.closing||p.observing())return {};
    if(p.satellites.visible()&&p.satellites.tracking())
        return p.satellites.radio_audio(p.role==Impl::Role::external_satellite);
    if(p.console_rig.direct())return p.console_rig.radio_audio(p.role==Impl::Role::external_console);
    if(p.scan)return std::string{};
    return {};
}
bool Controller::operator_audio_tx() const {
    const auto& p=*impl_;
    if(p.closing)return false;
    if(p.role==Impl::Role::external_satellite)return p.satellites.operator_audio_tx();
    return p.role==Impl::Role::external_console&&p.console_rig.operator_audio_tx();
}
std::optional<matrix_ui::Ic7100BorrowedDrive> Controller::borrowed_auto_linear() const {
    const auto& p=*impl_;
    if(p.closing||p.role!=Impl::Role::external_satellite)return {};
    return p.satellites.borrowed_auto_linear();
}
std::string Controller::radio_dial() const {
    const auto& p=*impl_;
    return p.satellites.visible()?p.satellites.radio_dial():p.console_rig.radio_dial();
}
std::string Controller::radio_mode() const {
    const auto& p=*impl_;
    return p.satellites.visible()?p.satellites.radio_mode():p.console_rig.radio_mode();
}
std::string_view Controller::radio_serial() const {
    const auto& p=*impl_;
    return p.satellites.visible()?p.satellites.scan_serial():p.console_rig.scan_serial();
}
std::string Controller::ats_source() const {return impl_->ats_key();}
OscillatorAccess Controller::oscillator_access(std::string_view serial,std::optional<std::uint64_t> dial) const {
    const auto& p=*impl_;
    const auto now=p.scan_clock();
    const bool ats=!serial.empty()&&p.ats()&&serial==p.ats_key();
    OscillatorAccess access(ats?ats_mini:ic7100);
    auto dial_hz=dial.value_or(0);
    if(ats&&!dial) {
        const auto& value=p.f(F::legacy_dial).text;
        const auto parsed=std::from_chars(value.data(),value.data()+value.size(),dial_hz);
        if(parsed.ec!=std::errc{}||parsed.ptr!=value.data()+value.size())dial_hz=0;
    }
    if(!serial.empty())p.frequency_refs.allow(access,serial,now,
        ats&&p.f(F::legacy_sideband).selected=="USB"?dial_hz:0);
    if(OscillatorAccess::recent(p.declared,now)&&(p.prior_serial.empty()||serial==p.prior_serial))
        access.declare(p.f(F::legacy_oscillator_prior).selected);
    return access;
}
ReceiverCorrection Controller::receiver_correction(std::string_view serial) const {
    return serial.empty()?ReceiverCorrection{}:impl_->frequency_refs.applied(serial);
}
bool Controller::transmitting() const {
    const auto& p=*impl_;
    return p.pending_tx||p.snapshot.transmitting||p.cancelling||p.radio_output;
}
bool Controller::scanning() const {return impl_->scan.has_value();}
bool Controller::satellite_tracking() const {return impl_->satellites.tracking();}
std::optional<int> Controller::satellite_norad() const {return impl_->satellites.satellite_norad();}
void Controller::set_satellite_tracking(bool value) {
    auto& p=*impl_;
    if(!p.satellites.visible()||p.satellites.tracking()==value||!enabled(C::legacy_sat_listen))return;
    p.satellites.toggle_tracking();p.changed_settings();
}
std::optional<std::size_t> Controller::scale_index() const {return impl_->satellites.scale_index();}
double Controller::scale_hz() const {return impl_->satellites.scale_hz();}
double Controller::scale_uplink_hz() const {return impl_->satellites.scale_uplink_hz();}
std::optional<double> Controller::scale_ft_dial_hz() const {return impl_->satellites.scale_ft_dial_hz();}
std::optional<std::pair<double,double>> Controller::scale_if_search_hz() const {
    return impl_->satellites.scale_if_search_hz();
}
bool Controller::tune_scale(const ScalePoint& point) {
    auto& p=*impl_;
    if(p.closing||p.observing()||p.scan||!p.satellites.visible()||transmitting()||
       reviewing_distress()||!p.satellites.tune_scale(point))return false;
    if(point.path==ScalePath::paired)
        p.satellite_profile(point.mark==ScaleMark::ft||point.mark==ScaleMark::beacon||point.mark==ScaleMark::auxiliary);
    p.changed_settings();
    return true;
}
void Controller::set_motion_oscillators(std::string_view shift,std::string_view baseband) {
    auto& models=impl_->motion_models;
    // The automatic scanner acquires the IC-7100 even from Manual mode.
    // Never assume a tighter oscillator than the hardware profile.
    models=OscillatorAccess{};
    models.shift_ppm=std::max(models.shift_ppm,OscillatorAccess::local_ppm(shift));
    models.baseband_ppm=std::max(models.baseband_ppm,OscillatorAccess::local_ppm(baseband));
}
void Controller::set_scan_station(std::optional<ScanStation> station) {
    if(!impl_->scan) {
        impl_->motion_needs_site=false;
        impl_->matrix_station=station;
        impl_->update_ft_map(true);
    }
}
void Controller::adopt_station(const ScanStation& station) {
    const auto before=impl_->satellites.scan_station();
    impl_->satellites.adopt_station(station);
    if(before==impl_->satellites.scan_station())return;
    impl_->update_templates();
    impl_->update_ft_map(true);
    ++impl_->revision;
}
std::optional<ScanStation> Controller::scan_station() const {
    return impl_->satellites.scan_station();
}
void Controller::adopt_destination(const StationDestination& destination) {
    const auto before=impl_->satellites.map_revision();
    impl_->satellites.adopt_destination(destination);
    if(before==impl_->satellites.map_revision())return;
    impl_->update_ft_map(true);
    ++impl_->revision;
}
void Controller::poll_station_identity() {
    auto& p=*impl_;
    if(p.closing)return;
    if(!p.keys.poll(true))return;
    p.traffic.refresh_trust(p.f(F::legacy_transcript));p.validate_labels();
    p.verification_status();p.presented.clear();p.key_estimate();p.update_templates();++p.revision;
}
std::optional<ScanStation> Controller::apply_gnss_site() {
    if(!enabled(C::legacy_gnss_apply))return {};
    auto& p=*impl_;
    // Revalidate immediately against expiry and require the displayed
    // estimate. A queued click must never apply a different solution.
    const auto shown=p.gnss.snapshot().area;
    p.gnss_readout(TimeChoices::local_pair());
    if(shown!=p.gnss.snapshot().area)return {};
    auto station=p.gnss.snapshot().station(p.scan_clock());
    if(!station)return {};
    auto& site=station->site;
    site.altitude_m=satellite::terrain_height_m(site.latitude_deg,site.longitude_deg)+
        satellite::geoid_undulation_m(site);
    station->chosen=std::chrono::steady_clock::now();
    p.satellites.use_gnss_site(*station);
    set_scan_station(station);
    p.f(F::legacy_time_scan_status).text="Satellite maps updated · uncertainty "+
        std::to_string(station->radius_miles)+" mi · verify station before TX";
    ++p.revision;
    return station;
}
void Controller::console_page(bool visible) {impl_->console=visible;}
void Controller::radio_page(bool visible,bool time_page) {
    auto& p=*impl_;
    p.radio_page=visible;p.time_page=time_page;
    if(!time_page&&p.guide)p.stop_guide();
    if(!time_page) {p.correction_text(false);p.forget_copy();}
    if(p.scan&&!(p.scan->map()?time_page:visible))p.stop_scan();
    if(time_page&&!p.scan&&!p.ats()) {
        const auto site=p.satellites.time_site();
        p.f(F::legacy_time_scan_status).text="Site "+std::to_string(site.latitude_deg).substr(0,6)+
            "°, "+std::to_string(site.longitude_deg).substr(0,7)+"° · RX only";
        ++p.revision;
    }
    p.update_ft_map();
}
void Controller::satellite_page(bool visible) {
    auto& p=*impl_;
    if(p.satellite_view==visible||p.closing)return;
    dismiss_distress();
    p.pending_tx.reset();p.session.cancel();
    p.satellite_view=visible;
    p.station_owner();
    p.changed_settings();
}
bool Controller::sos_alert() const {return impl_->traffic.presentation.has_sos();}
void Controller::practice_page(bool active) {
    auto& p=*impl_;
    if(p.practicing==active)return;
    p.practicing=active;
    if(active) {
        p.exercise.start(std::stod(p.f(F::legacy_practice_pitch).selected),p.settings.config.squelch);
        p.practice.observe(p.exercise.monitor.timed_observer());
    } else {
        p.exercise.plot.seek(p.exercise.plot.position(),false);
        p.held={};
        p.practice.cancel_key();
        p.practice.stop_audio();p.f(F::legacy_practice_audio).checked=false;
        p.practice.observe({});
        p.exercise.stop();
    }
    p.refresh();p.update_practice();++p.revision;
}
bool Controller::practice_key(ui::KeyStroke stroke,bool down,bool repeat) {
    using K=ui::Key;
    auto& p=*impl_;
    auto& held=p.held;
    bool* pressed;
    switch(stroke.key) {
    case K::left:pressed=&held.left;break;
    case K::right:pressed=&held.right;break;
    case K::down:pressed=&held.down;break;
    case K::up:pressed=&held.up;break;
    default:return false;
    }
    if(down) {
        if(*pressed)return true;
        if(stroke.ctrl||stroke.alt||stroke.shift)return false;
        if(repeat)return true;
    } else if(!*pressed)return false;
    if(stroke.key==K::left||stroke.key==K::right) {
        p.paddle(stroke.key==K::right,down,false);
    } else {
        *pressed=down;
        if(down&&stroke.key==K::up)p.practice.stop_example();
        // Down always wins a chord. Releasing a previously muted Up after
        // Down must never re-arm the continuous mark.
        if(down)held.inverted=stroke.key==K::up&&!held.down&&!held.button;
        p.straight_key();
    }
    p.update_practice();
    return true;
}
void Controller::release_practice_keys() {
    auto& p=*impl_;
    if(!p.practicing)return;
    if(p.practice.example_active()) {
        p.practice.stop_example();
        p.update_practice();
    }
    if(!p.practice.sending_check().active&&!p.held.inverted&&!p.held.down&&!p.held.up&&!p.held.button&&
       !p.held.paddles()&&!p.practice.paddles_active()&&!p.practice.down()&&p.practice.marks().empty())return;
    p.practice.cancel_key();
    p.held={};
    p.update_practice();
}
void Controller::suite_page(bool active) {
    auto& p=*impl_;
    if(p.suite==active)return;
    p.suite=active;
    if(!active&&p.suite_running)p.end_suite(true);
    p.suite_mode_changed();
}
void Controller::scroll_history(int pages) {
    auto& p=*impl_;
    if(!p.closing&&(p.selected||p.detached)&&p.waterfall.scroll(pages)) {p.history_state();++p.revision;}
}
void Controller::scroll_history_rows(int rows) {
    auto& p=*impl_;
    if(!p.closing&&(p.selected||p.detached)&&p.waterfall.scroll_rows(rows)) {p.history_state();++p.revision;}
}
void Controller::seek_history(int position,bool dragging) {
    auto& p=*impl_;
    if(!p.closing&&(p.selected||p.detached)&&p.waterfall.seek(position,dragging)) {p.history_state();++p.revision;}
}
void Controller::end_history_drag() {
    auto& p=*impl_;
    p.waterfall.end_drag();p.history_state();
}
bool Controller::replaying() const {return impl_->waterfall.replaying();}
void Controller::seek_practice(int position,bool dragging) {
    auto& p=*impl_;
    if(!p.closing&&p.practicing&&p.exercise.plot.seek(position,dragging)) {p.history_state();++p.revision;}
}
audio::CaptureMonitor Controller::observer() const {return impl_->monitor.observer();}
bool Controller::monitor_open() const {return impl_->detached&&!impl_->closing;}
void Controller::open_monitor() {
    auto& p=*impl_;
    if(p.closing||p.detached)return;
    p.detached=true;p.watch_keys=true;p.failed=false;
    p.configure_monitor();++p.revision;
}
void Controller::close_monitor() {
    auto& p=*impl_;if(!p.detached)return;
    p.waterfall.end_drag();
    if(!p.selected&&p.waterfall.replaying())p.waterfall.live();
    p.history_state();
    p.detached=false;if(!p.selected||p.offline_suite())p.session.cancel();
    p.configure_monitor();++p.revision;
}
bool Controller::release_audio() {
    auto& p=*impl_;
    if(p.borrowed()||(!p.selected&&p.detached)) {
        p.yield_until=Waterfall::Clock::now()+std::chrono::milliseconds(500);
        p.session.cancel();
    }
    return !p.session.active()&&!p.pending_tx&&!p.practice.audio_active();
}
bool Controller::using_device() const {return impl_->session.active()||impl_->pending_tx.has_value()||impl_->practice.audio_active();}
void Controller::set_local_key_files_available(bool available) {
    impl_->keys.set_available(available);++impl_->revision;
}
std::vector<ui::ServiceRequest> Controller::take_services() {
    auto& p=*impl_;auto requests=p.keys.take_services();
    if(p.copy_request) {
        requests.push_back(std::move(*p.copy_request));
        p.copy_request.reset();
    }
    if(p.save_requested) {
        requests.push_back({p.save_id,ui::ServiceKind::save_file,"Save Morse test log","morse-test-log.txt",32768,{}});
        p.save_requested=false;
    }
    return requests;
}
std::vector<ui::ServiceCompletion> Controller::take_service_completions() {
    std::vector<ui::ServiceCompletion> out;
    out.swap(impl_->completions);return out;
}
void Controller::complete_service(ui::ServiceResult result) {
    auto& p=*impl_;
    if(result.id==p.copy_id&&p.copy_action!=C::none) {
        if(result.cancelled)p.forget_copy();
        else {
            p.copy_failed=!result.error.empty();
            p.copy_feedback_until=std::chrono::steady_clock::now()+std::chrono::seconds(2);
        }
        ++p.revision;return;
    }
    if(result.id!=p.save_id||!p.save_snapshot) {
        p.keys.complete_service(std::move(result));++p.revision;return;
    }
    auto error=std::move(result.error);
    if(!result.cancelled&&error.empty()) {
        try {
            const auto& text=*p.save_snapshot;
            write_new_file(result.value,{reinterpret_cast<const std::uint8_t*>(text.data()),text.size()});
        } catch(const std::exception& e) {error=e.what();}
    }
    p.save_snapshot.reset();
    if(result.track_completion)p.completions.push_back({result.id,error});
    if(!result.cancelled) {
        p.suite_save_note=error.empty()?"Log saved":"Save failed · "+received_row_text(error.substr(0,256));
        if(!p.suite_running)p.suite_status(p.report.totals());
    }
    ++p.revision;
}
void Controller::set_shellcode_mode(bool enabled) {
    auto& p=*impl_;
    p.traffic.set_shellcode(enabled,p.f(F::legacy_transcript));
    if(!enabled) {p.presented.clear();p.close_labels();}
    p.overlay();++p.revision;
}
void Controller::poll() {
    auto& p=*impl_;
    const bool virtual_source=virtual_radio::active();
    if(p.virtual_source!=virtual_source) {
        p.virtual_source=virtual_source;
        p.clock.cancel();p.clock.invalidate_latest();
        p.time_status.reset();p.ft8_cue.reset();
        p.stop_guide();
    }
    if(p.copy_feedback_until!=std::chrono::steady_clock::time_point{}&&
       std::chrono::steady_clock::now()>=p.copy_feedback_until) {p.forget_copy();++p.revision;}
    if(p.declared||p.frequency_refs.active())p.calibration_readout();
    if(p.ft_survey.motion.active()&&p.ft_survey.motion.advance(p.scan_clock()))p.gnss_readout(TimeChoices::local_pair());
    if((p.ats()||p.frequency_refs.has_reference())&&p.frequency_refs.expire_scan(p.scan_clock()))p.frequency_rows();
    if(p.suspended&&!p.closing) {
        // Drain already admitted jobs without reopening capture, scanning
        // directories or admitting another verification from received text.
        if(p.clock.busy()&&p.clock.poll())p.time_readout();
        if(p.keys.busy()&&p.keys.poll(false))++p.revision;
        return;
    }
    if((p.clock.busy()||Waterfall::Clock::now()>=p.clock_update)&&p.clock.poll())p.time_readout();
    if(p.practicing)p.update_practice();
    if(p.keys.poll(p.watch_keys)) {
        p.traffic.refresh_trust(p.f(F::legacy_transcript));p.validate_labels();p.verification_status();p.presented.clear();p.key_estimate();++p.revision;
    }
    const bool audio_active=p.session.active();
    if(audio_active||p.snapshot.active)p.observe();
    if(!p.closing)p.poll_monitor();
    const auto before=p.f(F::legacy_text).text.size();
    if(p.traffic.present(p.f(F::legacy_transcript),p.f(F::legacy_text),p.f(F::legacy_status),
                         p.f(F::legacy_receive_keys).checked))++p.revision;
    p.verification_status();
    p.validate_labels();
    if(before!=p.f(F::legacy_text).text.size())p.estimate();
    if(p.stations.publish())++p.revision;
    p.overlay();
    if(p.waterfall.advance_replay()) {p.history_state();++p.revision;}
    const auto utc=p.scan&&p.scan->ft()?p.satellites.observation_utc():
        virtual_radio::utc_now();
    if(p.scan&&!p.prepare_scan(utc)) {p.update_ft_map();return;}
    if(p.pending_tx&&(p.controlled()||p.pending_tx->slot)) {
        const auto station=virtual_radio::endpoint();
        const auto& slot=p.pending_tx->slot;
        const bool jumped=slot&&(station ? station->epoch()!=p.scheduled_epoch :
            p.scheduled_epoch!=0||!slot->clock_valid(virtual_radio::now(),Waterfall::Clock::now()));
        const bool expired=station&&slot ?
            virtual_radio::now()>=slot->utc-p.ft_lead()+legacy::FtSlot::tolerance :
            Waterfall::Clock::now()>=p.send_deadline;
        if(jumped||expired) {
            p.pending_tx.reset();p.refresh();
            report_error(jumped?"Clock changed before FT transmission. Draft retained.":
                                "Live audio handoff timed out. Draft retained.");
        }
    }
    if(p.controlled()&&!p.closing) {
        const bool tracking=p.satellites.visible();
        const auto status=tracking?F::legacy_sat_status:F::legacy_rig_status;
        const auto before=p.f(status).text;
        const auto map_revision=p.satellites.map_revision();
        if(tracking)p.satellites.map_reports(p.stations.points(),p.stations.revision());
        const bool sending=!p.borrowed()&&(p.pending_tx||p.snapshot.transmitting);
        if(tracking?p.satellites.poll(utc,p.settings.config,sending):p.console_rig.poll(utc,sending)) {
            const bool interrupted=p.pending_tx||p.snapshot.transmitting;
            p.pending_tx.reset();
            p.changed_settings();
            if(interrupted)report_error("Live pass or radio changed. Transmission cancelled.");
        }
        if(before!=p.f(status).text||map_revision!=p.satellites.map_revision())++p.revision;
    }
    if(!p.scan&&p.ft_timing()&&!p.snapshot.transmitting) {
        const auto previous=p.f(F::legacy_duration).text;
        p.tx_time();
        if(previous!=p.f(F::legacy_duration).text)++p.revision;
    }
    const bool waiting=p.scan&&(!p.controlled()||!p.advance_scan(utc));
    p.update_ft_map();
    if(waiting)return;
    if(p.guide&&!p.valid)p.stop_guide();
    if(p.closing||p.borrowed()||(!p.selected&&!p.detached)||!p.valid||(p.offline_suite()&&!p.pending_tx))return;
    // Keep the receiver and its continuous FT observation intact until the
    // last capture-release interval. The live pass remains pinned above.
    const bool keep_rx=p.pending_tx&&p.pending_tx->slot&&p.simplex()&&
        (virtual_radio::active()?virtual_radio::now()<p.pending_tx->slot->utc-p.ft_lead()-legacy::FtSlot::capture_release:
         Waterfall::Clock::now()<p.pending_tx->slot->start-p.ft_lead()-legacy::FtSlot::capture_release);
    if(p.session.active()) {
        // A USB stream can stay open through a handoff but never supply
        // another block. Silent PCM still advances audio_revision. Cancel
        // only passive RX and let the old worker release its device before
        // the normal acquisition path checks the pass and paired codec again.
        if(p.satellites.visible()&&!p.scan&&!p.pending_tx&&!p.reconfigure&&
           p.snapshot.listening&&!p.snapshot.transmitting&&
           Waterfall::Clock::now()-p.last_satellite_audio>=std::chrono::seconds(2)) {
            p.reconfigure=true;
            p.session.cancel();
            p.f(F::legacy_status).text="No USB samples · restarting satellite RX…";
            ++p.revision;
            return;
        }
        if(p.pending_tx&&p.pending_tx->slot&&p.simplex()&&!keep_rx)p.session.cancel();
        if(p.pending_tx&&!p.simplex()&&p.snapshot.listening&&!p.reconfigure) {
            try {p.start_loopback();p.observe();}
            catch(const std::exception& e) {p.pending_tx.reset();report_error(e.what());p.refresh();}
        }
        return;
    }
    if(!p.selected&&Waterfall::Clock::now()<p.yield_until)return;
    // The worker can close after observe() took its snapshot. Consume the
    // final state before another session makes active() true again, otherwise
    // cancellation remains pending and a final playback error can be lost.
    p.observe();
    if(p.failed&&p.pending_tx&&p.pending_tx->slot) {
        p.pending_tx.reset();p.refresh();
        report_error("Live capture failed before FT transmission. Draft retained.");
    }
    if(p.failed&&p.guide) {
        p.stop_guide();
        p.f(F::legacy_time_scan_status).text="ATS audio failed · check the input device and restart the guide.";
        ++p.revision;return;
    }
    if(p.failed&&!p.pending_tx) {
        // A temporary busy codec or reconnect must not strand a live receiver.
        // Only acquisition is retried. A send always needs a new user action.
        if(!p.controlled()||Waterfall::Clock::now()<p.capture_retry)return;
        p.failed=false;
    }
    std::shared_ptr<virtual_radio::Endpoint> submission_endpoint;
    try {
        if(p.acquire_audio&&!p.acquire_audio()) {
            if(p.selected&&p.f(F::legacy_status).text!="Waiting for the other modem to release audio…") {
                p.satellite_wait.clear();
                p.f(F::legacy_status).text="Waiting for the other modem to release audio…";++p.revision;
            }
            return;
        }
        auto settings=p.settings;
        p.background=!p.selected;
        const bool simplex=p.pending_tx&&p.simplex()&&!keep_rx;
        if(simplex) {
            settings.signing=p.pending_tx->signing;
            settings.ft_slot=p.pending_tx->slot;
        }
        p.live_relay=!simplex&&!p.scan&&p.satellite_ft()?p.satellites.live_ft_preset():nullptr;
        if(p.satellites.visible()&&!simplex) {
            settings.if_observer=p.monitor.if_observer();
            // Keep provider timestamps for an FT8 search even if Auto
            // clock is enabled partway through the pass.
            if(p.ft_measurement()||p.satellite_ft())
                settings.capture_observer=p.monitor.capture_observer(p.satellites.ft_corrector());
            else settings.timed_observer=p.monitor.timed_observer(p.satellites.ft_corrector());
        } else if(!simplex) {
            settings.capture_observer=p.monitor.capture_observer();
            if(p.console_rig.direct())settings.if_observer=p.monitor.if_observer();
        }
        if((p.satellites.visible()&&!p.satellites.configure(settings,simplex))||
           (p.console_rig.direct()&&!p.console_rig.configure(settings,simplex))) {
            if(p.pending_tx) {
                p.pending_tx.reset();p.refresh();
                report_error("Radio no longer ready. Draft retained.");
            } else if(p.satellites.visible()&&!p.scan) {
                // Report changes once, without covering subsequent operator
                // errors or notifications with the same idle explanation.
                auto reason=p.satellites.receive_wait_reason();
                if(reason!=p.satellite_wait) {
                    p.satellite_wait=std::move(reason);
                    p.f(F::legacy_status).text=p.satellite_wait;
                    ++p.revision;
                }
            }
            return;
        }
        if(!simplex&&!p.suite_running&&!p.practicing) {
            p.capture_source=p.controlled()?std::string(radio_serial()):p.ats()?p.ats_key():"manual:"+settings.device;
            if(p.scan&&p.scan->reference_row) {
                // Work in raw ADC coordinates on every sweep, even after
                // Apply. Discontinuities enter observer as empty blocks.
                p.scan->capture=std::make_shared<ReferenceCapture>(p.scan->reference_row->audio_hz);
                settings.rx_sample_ppm=settings.rx_shift_hz=0;
                settings.capture_observer={};
                settings.observer=[capture=p.scan->capture](auto pcm,auto rate){capture->push(pcm,rate);};
            } else if(!p.ats()||!p.time_station()||p.time_station()->group!="Time") {
                // ATS comparisons also start in physical ADC coordinates.
                if(p.scan&&p.scan->reference)
                    p.scan->survey=p.frequency_refs.for_survey(p.capture_source);
                else if(p.scan&&p.ft_measurement())p.scan->survey=p.frequency_refs.applied(p.capture_source);
                // Correct the oscillator actually generating the IF. The
                // selected sideband supplies the sign of the audio shift.
                const auto physical=p.console_rig.if_dial();
                p.frequency_refs.configure(settings,physical?std::to_string(physical):radio_dial(),radio_mode(),p.capture_source,
                                           p.scan?p.scan->survey:std::nullopt);
            }
        }
        p.live_sample_ppm=settings.rx_sample_ppm;p.live_shift_hz=settings.rx_shift_hz;
        auto endpoint=settings.device==virtual_radio::device_id?virtual_radio::endpoint():nullptr;
        if(simplex)submission_endpoint=endpoint;
        p.session.configure(settings);p.reconfigure=false;p.failed=false;p.satellite_wait.clear();
        if(simplex) {
            const auto& submitted=*p.pending_tx;
            const bool announcement=!submitted.signing.public_keys.empty();
            p.session.transmit_text(announcement?"Public key":submitted.text);
            p.radio_output=p.controlled();
            p.submitted(std::move(submission_endpoint));
        } else {
            p.listening=settings.config;p.traffic.reset_tuned();p.session.listen();
            p.diagnostic_rx_endpoint=std::move(endpoint);
            p.diagnostic_rx_serial=0;
            if(p.satellites.visible())p.last_satellite_audio=Waterfall::Clock::now();
            if(p.pending_tx&&!keep_rx)p.start_loopback();
        }
        p.observe();
    } catch(const std::exception& e) {
        const bool send_failure=p.controlled()&&p.pending_tx;
        if(submission_endpoint&&p.pending_tx&&!p.pending_tx->text.empty())
            virtual_radio::record(submission_endpoint,{virtual_radio::Modem::legacy,virtual_radio::Outcome::tx_failed,
                static_cast<std::uint64_t>(p.pending_tx->text.size())*8,virtual_radio::Backend::cpu});
        p.pending_tx.reset();p.failed=!send_failure;
        if(p.failed&&p.controlled())p.capture_retry=Waterfall::Clock::now()+std::chrono::seconds(2);
        if(send_failure)p.radio_tx_error=e.what();
        report_error(e.what());p.refresh();
    }
}
void Controller::close() {auto& p=*impl_;radio_page(false);p.satellites.show(false);p.console_rig.show(false);p.closing=true;p.selected=false;suite_page(false);practice_page(false);p.pending_tx.reset();p.session.close();p.monitor.close();p.exercise.monitor.close();p.clock.close();p.traffic.close();p.keys.close();p.refresh();++p.revision;}
bool Controller::ready_to_close() const {return impl_->closing&&impl_->session.ready_to_close()&&impl_->monitor.ready_to_close()&&impl_->exercise.monitor.ready_to_close()&&impl_->clock.ready_to_close()&&impl_->traffic.ready_to_close()&&impl_->keys.ready_to_close();}
bool Controller::active() const {return !impl_->background&&using_device();}
void Controller::set_devices(const std::vector<audio::Device>& devices) {
    auto& p=*impl_;audio_controls::set_device_options(p.f(F::legacy_device),devices);
    p.practice_devices(devices);++p.revision;
}
void Controller::edit(F field,std::string value) {
    auto& p=*impl_;if(p.closing||!p.f(field).enabled||p.f(field).text==value)return;
    dismiss_distress();
    if(field==F::legacy_template_grid||field==F::legacy_template_other) {
        if(auto error=ui::edit_error(value,false,32);!error.empty()) {report_error(std::move(error));return;}
        p.f(field).text=std::move(value);++p.revision;return;
    }
    if(p.satellites.edit(field,value)) {++p.revision;return;}
    if(field==F::legacy_practice_example) {
        if(const auto error=ui::edit_error(value,false,legacy::MorsePractice::example_limit);!error.empty()) {
            report_error(error);return;
        }
        p.practice.stop_example();
        auto& preview=p.f(F::legacy_practice_preview);
        try {
            preview.text=legacy::MorsePractice::preview(value);
            p.example_valid=!preview.text.empty();
        } catch(const std::invalid_argument& e) {
            preview.text=e.what();p.example_valid=false;
        }
        ++preview.text_cursor_end_revision;
        p.preview_text=preview.text;
        p.f(field).text=std::move(value);
        p.prepare_check();
        p.update_practice();++p.revision;return;
    }
    if(field==F::legacy_dial) {
        if(ui::edit_error(value,false,20).empty()) {
            if(p.guide)p.stop_guide();
            p.radio.edit(std::move(value));p.retune();
            if(p.console_rig.direct()){p.console_rig.invalidate();p.changed_settings();return;}
            if(p.frequency_refs.active())p.changed_settings();
            p.radio.describe(p.settings.config.carrier_hz);++p.revision;
        }
        return;
    }
    if(p.keys.edit(field,value)) {
        p.key_estimate();
        if(field==F::legacy_keys_directory) {
            p.traffic.refresh_trust(p.f(F::legacy_transcript));
            p.close_labels();
            p.verification_status();
            p.stations.publish();p.presented.clear();p.overlay();
        }
        ++p.revision;return;
    }
    if(field==F::legacy_text) {
        if(const auto error=ui::edit_error(value,true,legacy::text_byte_limit);!error.empty()) {report_error(error);return;}
        p.traffic.presentation.edited(value);p.f(field).text=std::move(value);p.estimate();++p.revision;
    } else if(field==F::legacy_device) {
        if(const auto error=ui::edit_error(value,false,4096);!error.empty()) {report_error(error);return;}
        const bool changed=p.settings.device!=value;
        if(p.guide&&changed)p.stop_guide();
        p.settings.device=value;p.f(field).selected=value;p.f(field).text=std::move(value);
        if(changed)p.ats_input_changed();
        auto& options=p.f(field).options;
        if(!p.f(field).selected.empty()&&std::none_of(options.begin(),options.end(),[&](const auto& option){return option.id==p.f(field).selected;}))
            options.push_back({p.f(field).selected,p.f(field).selected});
        p.changed_settings();p.refresh();
    } else if(field==F::legacy_carrier) {
        if(const auto error=ui::edit_error(value,false,32);!error.empty()) {report_error(error);return;}
        p.f(field).text=std::move(value);p.valid=false;
        try {
            std::size_t count=0;const auto carrier=std::stod(p.f(field).text,&count);
            if(count!=p.f(field).text.size())throw std::invalid_argument("invalid carrier");
            auto config=p.settings.config;config.carrier_hz=carrier;legacy::validate(config);
            p.settings.config=config;p.valid=true;if(p.satellites.visible())p.satellites.invalidate();p.changed_settings();
        } catch(const std::exception&) {
            p.session.cancel();p.estimate();report_error("Enter a carrier frequency within the selected mode's audio passband.");
        }
    }
}
void Controller::set_station_gain(const std::string& gain) {
    // The station can change while Legacy is an observer with disabled
    // satellite controls. Do not switch profiles or claim the radio here.
    auto& p=*impl_;
    auto& state=p.f(F::legacy_sat_gain);
    if(p.closing||transmitting()||state.selected==gain||
       std::ranges::find(state.options,gain,&ui::Option::id)==state.options.end())return;
    state.selected=gain;
    p.satellites.invalidate();
    ++p.revision;
}
void Controller::select(F field,std::string value) {
    dismiss_distress();
    auto& p=*impl_;if(p.keys.select(field,value)) {p.key_estimate();++p.revision;return;}
    if(p.closing||p.suite_running||!p.f(field).enabled)return;
    if(field==F::legacy_oscillator_prior) {
        auto& prior=p.f(field);
        if(!p.time_page||!p.selected||p.borrowed()||p.scan||transmitting()||
           std::ranges::find(prior.options,value,&ui::Option::id)==prior.options.end())return;
        p.revoke_prior();
        if(value!="auto") {
            prior.selected=std::move(value);
            p.prior_serial=p.calibration_key();
            p.declared=p.scan_clock();
        }
        p.calibration_readout(true);
        return;
    }
    if(field==F::legacy_time_scan_scope||field==F::legacy_time_precision) {
        if(p.guide&&field==F::legacy_time_scan_scope&&value=="stop"){p.stop_guide();return;}
        if(std::ranges::any_of(p.f(field).options,[&](const auto& o){return value==o.id&&o.enabled;})) {
            if(p.guide&&field==F::legacy_time_precision)p.stop_guide();
            p.f(field).selected=std::move(value);++p.revision;
        }
        return;
    }
    if(field==F::legacy_frequency_choices) {
        if(p.f(field).visible&&(p.ft_panel()?p.ft_survey.frequency.toggle(value):p.frequency_refs.toggle(value)))p.frequency_rows();
        return;
    }
    if(field==F::legacy_time_choices) {
        if(p.f(field).visible&&!p.clock.held()&&!p.clock.busy()&&(p.ft_panel()?p.ft_survey.time.toggle(value):p.choices.toggle(value))) {
            p.time_rows();p.time_readout();
        }
        return;
    }
    if(field==F::legacy_ft_slot) {
        if(p.ft_timing()&&(value=="any"||value=="even"||value=="odd")) {
            p.f(field).selected=std::move(value);
            p.tx_time();++p.revision;
        } else if(p.satellite_ft()&&p.snapshot.listening&&!p.pending_tx&&!p.snapshot.transmitting&&
                  !p.hidden&&!p.blocked) {
            const auto reply=p.ft_replies.select(value,virtual_radio::now(),p.f(F::legacy_callsign).text);
            if(!reply||reply->config.mode!=p.settings.config.mode)return;
            const auto parity=reply->parity==legacy::FtParity::even?"even":"odd";
            edit(F::legacy_carrier,std::to_string(reply->config.carrier_hz));
            if(!p.valid)return;
            p.f(field).selected=parity;p.tx_time();
            p.f(F::legacy_status).text=reply->label+" / TX "+parity+". Check the draft, then Transmit.";
            ++p.revision;
        }
        return;
    }
    if(SatellitePanel::view_control(field)||field==F::legacy_sat_trim_target||
       field==F::legacy_sat_passes||field==F::legacy_sat_pass_scope||
       field==F::legacy_sat_orbit||field==F::legacy_sat_radius) {
        if(p.satellites.select(field,value))++p.revision;
        return;
    }
    if(field==F::legacy_rig) {
        if(p.guide&&value!=ats_mini.control)p.stop_guide();
        const bool was_ats=p.ats();
        if(p.console_rig.select(value)) {
            p.revoke_prior();p.time_receiver();p.retune();
            if(was_ats||p.ats()) {
                p.frequency_refs.profile(p.ats(),p.ats_key());p.frequency_rows();
            }
            p.radio_tx_error.clear();p.changed_settings();
        }
        return;
    }
    if(p.satellites.select(field,value)) {
        p.satellite_profile(field==F::legacy_sat_operation);
        p.changed_settings();return;
    }
    if(p.suite&&p.simulation.choose(field,value)) {p.suite_mode_changed();return;}
    if(field==F::legacy_practice_keyer) {
        const auto selected=std::ranges::find(keyers,value,&KeyerChoice::id);
        if(selected==std::end(keyers)||p.f(field).selected==value)return;
        release_practice_keys();
        p.practice.select_keyer(selected->keyer);
        p.show_result=false;
        p.f(field).selected=value;
        p.update_practice();++p.revision;return;
    }
    if(field==F::legacy_practice_wpm||field==F::legacy_practice_pitch||field==F::legacy_practice_device) {
        auto& choice=p.f(field);
        if(std::ranges::none_of(choice.options,[&](auto& o){return o.id==value&&o.enabled;}))return;
        if(choice.selected==value)return;
        release_practice_keys();
        choice.selected=value;
        const double pitch=std::stod(p.f(F::legacy_practice_pitch).selected);
        const auto& speed=p.f(F::legacy_practice_wpm).selected;
        if(speed=="auto")p.practice.configure_auto(pitch);
        else p.practice.configure(std::stoul(speed),pitch);
        p.prepare_check();
        if(field!=F::legacy_practice_device)p.exercise.tune(pitch);
        p.update_practice();++p.revision;return;
    }
    if(p.guide&&(field==F::legacy_time_preset||field==F::legacy_sideband||
       field==F::legacy_frequencies||field==F::legacy_shift_oscillator))p.stop_guide();
    if(p.radio.select(field,value)) {
        if(field==F::legacy_scan_list) {++p.revision;return;}
        if(field!=F::legacy_frequency_group) {
            p.retune();
            if(p.console_rig.direct())p.console_rig.invalidate();
        }
        if(const auto* entry=p.radio.station();field==F::legacy_frequencies&&entry&&entry->profile) {
            auto config=p.settings.config;config.mode=*entry->profile;config.carrier_hz=entry->audio_hz;
            legacy::validate(config);p.settings.config=config;p.valid=true;
            for(auto& profile:profiles)if(profile.mode==config.mode)p.f(F::legacy_profile).selected=profile.id;
            p.f(F::legacy_carrier).text=std::to_string(entry->audio_hz);
            p.satellites.preset(*entry);
            p.changed_settings();
        } else if(field!=F::legacy_frequency_group&&(p.console_rig.direct()||p.frequency_refs.active()))p.changed_settings();
        p.radio.describe(p.settings.config.carrier_hz);++p.revision;return;
    }
    if(field==F::legacy_map_list) {
        if(!p.closing&&p.stations.select(value)&&p.stations.publish())++p.revision;
        return;
    }
    if((field!=F::legacy_profile&&field!=F::legacy_squelch&&field!=F::legacy_mono&&field!=F::legacy_device&&field!=F::legacy_volume)||p.closing||!p.f(field).enabled||value==p.f(field).selected)return;
    const auto& options=p.f(field).options;
    if(std::none_of(options.begin(),options.end(),[&](const auto& option){return option.id==value&&option.enabled;}))return;
    if(field==F::legacy_device) {
        if(p.guide)p.stop_guide();
        p.settings.device=value;p.f(field).text=value;p.f(field).selected=std::move(value);
        p.ats_input_changed();
        p.changed_settings();p.refresh();return;
    }
    if(field==F::legacy_volume) {
        p.settings.transmit_gain=audio_controls::volume_gain(value);p.f(field).selected=std::move(value);
        ++p.revision;return;
    }
    if(field==F::legacy_mono) {
        if(value!="left"&&value!="right"&&value!="stereo")return;
        if(p.guide)p.stop_guide();
        p.settings.mono=value!="stereo";
        p.settings.channel_mode=value=="right"?audio::ChannelMode::right_mono:
            p.settings.mono?audio::ChannelMode::left_mono:audio::ChannelMode::stereo;
        p.f(field).selected=std::move(value);p.ats_input_changed();p.changed_settings();return;
    }
    auto config=p.settings.config;
    if(field==F::legacy_squelch) {
        if(value!="low"&&value!="normal"&&value!="high")return;
        config.squelch=value=="low"?0:value=="normal"?1:2;
    }
    else {
        const auto profile=std::ranges::find(profiles,value,&Profile::id);
        if(profile==std::end(profiles))return;
        config.mode=profile->mode;
    }
    try {legacy::validate(config);}
    catch(const std::exception& e) {report_error(e.what());return;}
    if(p.satellites.visible()&&field==F::legacy_profile)p.satellites.profile(config.mode);
    p.settings.config=config;p.f(field).selected=std::move(value);p.changed_settings();
}
void Controller::survey_sources(satellite::SurveySources sources) {
    impl_->satellites.survey_sources(sources);
}
void Controller::reload_predictions() {
    if(!transmitting()&&!reviewing_distress())impl_->satellites.reload_predictions();
}
satellite::PredictionDraft Controller::prediction_draft() {
    if(transmitting()||reviewing_distress())return {.blocked=true};
    return impl_->satellites.prediction_draft();
}
void Controller::exchange(std::shared_ptr<satellite::ObservationExchange> models) {
    impl_->satellites.exchange(std::move(models));
}
void Controller::set_automatic_file_saving(bool enabled) {
    impl_->satellites.set_automatic_file_saving(enabled);
    impl_->keys.set_automatic_file_saving(enabled);
}
void Controller::set_satellite_clock(SatelliteClockEvidence* clock) {
    auto& p=*impl_;
    const bool was=p.ft_measurement();
    p.satellites.set_satellite_clock(clock);
    if(!p.closing&&was!=p.ft_measurement())p.configure_monitor();
}
void Controller::set_ft_intensive(bool value) {
    auto& p=*impl_;
    if(p.closing||p.settings.config.historical_search==value)return;
    p.settings.config.historical_search=value;p.f(F::legacy_historical_search).checked=value;
    p.configure_monitor();++p.revision;
}
void Controller::toggle(F field,bool value) {
    auto& p=*impl_;
    if(p.closing||!p.f(field).enabled||p.f(field).checked==value)return;
    if(field==F::legacy_gnss_write) {
        if(p.selected&&p.time_page&&p.map_panel==C::legacy_map_gnss) {
            p.f(field).checked=value;
            p.gnss_readout(TimeChoices::local_pair());++p.revision;
        }
        return;
    }
    if(field==F::legacy_ft_satellites) {
        if(p.time_page&&!p.scan&&!p.ats()) {p.f(field).checked=value;p.update_ft_map();}
        return;
    }
    if(field==F::legacy_ten_mhz_reference) {
        if(p.time_page&&!p.scan&&!p.ats()) {p.f(field).checked=value;++p.revision;}
        return;
    }
    if(field==F::legacy_correction_text) {
        if(p.time_page)p.correction_text(value);
        return;
    }
    if(field>=F::legacy_distress_danger&&field<=F::legacy_distress_truth) {
        if(reviewing_distress()) {p.f(field).checked=value;++p.revision;}
        return;
    }
    dismiss_distress();
    if(field==F::legacy_suite_test_to_fail) {
        if(p.suite&&!p.suite_running) {p.f(field).checked=value;++p.revision;}
        return;
    }
    if(p.keys.toggle(field,value)) {p.estimate();++p.revision;return;}
    if(field==F::legacy_practice_reverse) {
        release_practice_keys();
        p.f(field).checked=value;
        p.show_result=false;p.update_practice();++p.revision;return;
    }
    if(field==F::legacy_practice_audio&&p.practicing) {
        release_practice_keys();
        try {
            if(value)p.practice.start_audio(p.practice_output(),p.settings.channel_mode);
            else p.practice.stop_audio();
        } catch(const std::exception& e) {report_error(e.what());}
        p.f(field).checked=p.practice.audio_active();p.update_practice();p.refresh();++p.revision;return;
    }
    if(p.stations.toggle(field,value)) {
        p.traffic.reset_reports(field);p.stations.publish();++p.revision;return;
    }
    if(field==F::legacy_historical_search) {set_ft_intensive(value);return;}
    if(field==F::legacy_ft_gpu) {p.f(field).checked=value;p.configure_monitor();++p.revision;return;}
    if(field==F::legacy_sos_search) {
        p.monitor.sos_search(value);p.f(field).checked=value;++p.revision;return;
    }
    if(field==F::legacy_sos_notifications) {
        p.f(field).checked=value;++p.revision;return;
    }
    if(field!=F::legacy_exclusive)return;
    p.settings.exclusive=value;p.f(field).checked=value;p.changed_settings();p.refresh();
}
void Controller::activate(C command) {
    if(!enabled(command))return;
    auto& p=*impl_;
    try {
        if(command>=C::legacy_map_reports&&command<=C::legacy_map_gnss) {
            if(p.map_panel!=command) {
                const bool was_ft=p.ft_panel();
                if(command==C::legacy_map_gnss||p.map_panel==C::legacy_map_gnss)++p.ft_map_revision;
                p.map_panel=command;
                if(was_ft!=p.ft_panel()) {
                    p.correction_text(false);p.time_rows();p.frequency_rows();p.time_readout();
                } else if(command==C::legacy_map_gnss) {
                    p.correction_text(false);p.gnss_readout(TimeChoices::local_pair());
                }
                ++p.revision;
            }
            return;
        }
        if(command==C::legacy_copy_time||command==C::legacy_copy_frequency) {
            const bool time=command==C::legacy_copy_time;
            auto text=p.f(F::legacy_correction_text).checked?
                p.f(time?F::legacy_time_snapshot:F::legacy_frequency_snapshot).text:
                p.correction_rows(time?F::legacy_time_choices:F::legacy_frequency_choices);
            if(text.empty()||text.size()>ui::ServiceRequest{}.byte_limit)return;
            p.copy_request=ui::ServiceRequest{++p.copy_id,ui::ServiceKind::clipboard,
                time?"Time corrections":"Frequency references",std::move(text),32768,{}};
            p.copy_action=command;p.copy_feedback_until={};++p.revision;return;
        }
        if(command==C::legacy_use_cq||command==C::legacy_use_73) {
            edit(F::legacy_text,p.f(command==C::legacy_use_cq?F::legacy_template_cq:F::legacy_template_73).text);
            ++p.f(F::legacy_text).text_cursor_end_revision;
            return;
        }
        if(command==C::legacy_gnss_park) {
            auto& motion=p.ft_survey.motion;
            p.motion_needs_site=false;
            if(motion.active())motion.clear();
            else if(const auto station=p.satellites.motion_station(p.matrix_station)) {
                motion.begin(p.scan_clock(),*station,p.motion_models.shift_ppm,p.motion_models.baseband_ppm);
                if(!p.scan)p.start_scan(false,true);
                else {
                    // Redirect an already-running scan at its next tune.
                    p.scan->search->interrupt();
                    if(p.scan->entry) {
                        p.session.cancel();p.scan->entry.reset();p.scan->receiving.reset();
                        p.radio.scan_highlight(SIZE_MAX);
                    }
                }
            } else p.motion_needs_site=true;
            p.gnss_readout(TimeChoices::local_pair());++p.revision;return;
        }
        if(command==C::legacy_ft_cal_scan) {
            if(p.scan) {
                if(p.scan->entry&&p.scan->receiving)p.poll_monitor();
                p.stop_scan();
            } else p.start_scan(false,true);
            return;
        }
        if(command==C::legacy_time_scan) {
            if(p.ft_panel()||p.map_panel==C::legacy_map_gnss) {
                if(p.map_panel==C::legacy_map_gnss)++p.ft_map_revision;
                p.map_panel=C::legacy_map_time;p.correction_text(false);p.time_rows();p.frequency_rows();
            }
            if(p.ats())p.guide_action();
            else if(p.scan) {
                // Consume the latest published result on its original dial
                // before retune invalidates it. Do not wait or start another.
                if(p.scan->entry&&p.scan->receiving)p.poll_monitor();
                p.stop_scan();
            } else p.start_scan(true);
            return;
        }
        if(command==C::legacy_scan_start) {
            if(p.scan)p.stop_scan();
            else p.start_scan();
            return;
        }
        if(command>=C::legacy_scan_add&&command<=C::legacy_scan_clear) {
            if(p.radio.scan_action(command)) {p.scan_summary();++p.revision;}
            else if(command==C::legacy_scan_add&&p.radio.station()&&p.radio.station()->satellite_norad==43700)
                p.scan_status("QO-100 is a converter reference · satellite scanning supports direct LEO reception");
            else p.scan_status("No change · select a supported preset or group to add");
            return;
        }
        if(command>=C::legacy_sat_satellites&&command<=C::legacy_sat_setup) {
            p.satellites.show_tab(command);++p.revision;return;
        }
        if(command==C::legacy_sat_apply||command==C::legacy_sat_listen) {
            if(command==C::legacy_sat_apply)p.satellites.apply();
            else p.satellites.toggle_tracking();
            p.changed_settings();return;
        }
        if(command==C::legacy_confirm_distress) {
            // Consume all confirmations before signing or queuing anything.
            dismiss_distress();
            queue_transmission();
            return;
        }
        if(command>=C::legacy_suite_5&&command<=C::legacy_suite_all) {
            const auto index=static_cast<unsigned>(command)-static_cast<unsigned>(C::legacy_suite_5);
            const unsigned speed=command==C::legacy_suite_all?0:legacy::morse_practice_rates.at(index);
            p.start_suite(speed);return;
        }
        if(command==C::legacy_suite_stop) {p.end_suite(true);return;}
        if(command==C::legacy_suite_save) {
            p.save_snapshot=p.f(F::legacy_suite_log).text;
            p.save_requested=true;++p.save_id;++p.revision;return;
        }
        if(command==C::legacy_clear_received) {
            if(p.guide)p.stop_guide();
            clear_map_spots();
            p.monitor.discard_detections();
            p.forget_copy();
            p.correction_text(false);
            p.ft_survey.clear();p.motion_needs_site=false;p.frequency_refs.clear();p.frequency_rows();
            p.choices.clear();p.ft8_cue.reset();p.clock.invalidate_latest();
            p.time_rows();p.time_readout();
            p.traffic.clear_received(p.f(F::legacy_transcript));
            p.close_labels();
            p.verification_status();
            p.keys.clear_hover();
            p.presented.clear();
            p.waterfall.clear();
            p.refresh();++p.revision;return;
        }
        if(command==C::legacy_older||command==C::legacy_newer) {scroll_history(command==C::legacy_older?1:-1);return;}
        if(command==C::legacy_wheel_older||command==C::legacy_wheel_newer) {
            scroll_history_rows(command==C::legacy_wheel_older?Waterfall::wheel_rows:-Waterfall::wheel_rows);return;
        }
        if(command==C::legacy_live) {seek_history(0);return;}
        if(command==C::legacy_find_verified) {
            if(p.waterfall.find_verified()) {p.history_state();++p.revision;}
            return;
        }
        if(command==C::legacy_read_labels) {
            if(p.f(F::legacy_labels).visible)p.close_labels();else p.open_labels();
            ++p.revision;return;
        }
        if(command==C::legacy_apply_calibration||command==C::legacy_reset_calibration) {
            if(command==C::legacy_reset_calibration) {p.frequency_refs.reset();p.revoke_prior();}
            else if(p.ft_panel()) {
                const auto now=p.scan_clock();
                if(p.ft_survey.expire(now,TimeChoices::local_pair())) {p.time_rows();p.frequency_rows();return;}
                const auto r=p.ft_survey.frequency.result();
                if(!p.ft_applicable()||!p.frequency_refs.apply_ft(p.ft_survey.source,r.value,r.error,r.oldest,now))return;
            } else {
                if((p.ats()||p.frequency_refs.has_reference())&&p.frequency_refs.expire_scan(p.scan_clock())) {
                    p.frequency_rows();return;
                }
                if(!p.frequency_refs.apply())return;
            }
            p.frequency_rows();p.retune();p.changed_settings();return;
        }
        if(command==C::legacy_hold_time||command==C::legacy_sync_clock) {
            if(command==C::legacy_sync_clock)p.clock.sync();
            else if(p.clock.held())p.clock.release();
            else if(p.ft_panel()) {
                if(p.ft_survey.expire(p.scan_clock(),TimeChoices::local_pair())) {p.time_rows();p.time_readout();return;}
                std::array<legacy::TimeCorrection,16> selected{};
                p.clock.hold_average(p.ft_survey.time.selection(selected));
            } else if(p.choices.selected()) {
                std::array<legacy::TimeCorrection,16> selected{};
                p.clock.hold_average(p.choices.selection(selected));
            } else p.clock.hold();
            p.choices.freeze(p.clock.held());p.time_rows();
            p.time_readout();++p.revision;return;
        }
        if(command==C::legacy_practice_older||command==C::legacy_practice_newer) {
            if(p.exercise.plot.scroll(command==C::legacy_practice_older?1:-1)) {p.history_state();++p.revision;}
            return;
        }
        if(command==C::legacy_practice_wheel_older||command==C::legacy_practice_wheel_newer) {
            if(p.exercise.plot.scroll_rows(command==C::legacy_practice_wheel_older?Waterfall::wheel_rows:-Waterfall::wheel_rows)) {
                p.history_state();++p.revision;
            }
            return;
        }
        if(command==C::legacy_fill_practice) {
            const auto& input=p.f(F::legacy_practice_example).text;
            auto longer=fill_practice_text(input,p.fixed_speed());
            if(longer==input) {report_error("No room for another sentence. Shorten the example first.");return;}
            edit(F::legacy_practice_example,std::move(longer));
            return;
        }
        if(command==C::legacy_sending_check) {
            p.held={};
            if(p.practice.sending_check().active)p.practice.stop_sending_check();
            else {
                p.exercise.clear();p.history_state();
                p.practice.start_sending_check(p.passage.text);
                p.show_result=true;
            }
            p.update_practice();++p.revision;return;
        }
        if(command==C::legacy_practice_transmit) {
            if(p.practice.example_active())p.practice.stop_example();
            else {
                p.exercise.plot.live();
                p.practice.play_example(p.f(F::legacy_practice_example).text);
            }
            p.history_state();p.update_practice();++p.revision;return;
        }
        if(command==C::legacy_practice_dot||command==C::legacy_practice_dot_release||
           command==C::legacy_practice_dash||command==C::legacy_practice_dash_release) {
            p.paddle(command==C::legacy_practice_dash||command==C::legacy_practice_dash_release,
                     command==C::legacy_practice_dot||command==C::legacy_practice_dash,true);
            p.update_practice();return;
        }
        if(command>=C::legacy_practice_key&&command<=C::legacy_practice_clear) {
            if(command==C::legacy_practice_clear) {
                p.held={};
                p.show_result=false;
                p.practice.clear();p.exercise.clear();p.history_state();++p.revision;
            }
            else {
                p.held.button=command==C::legacy_practice_key;
                if(p.held.button)p.held.inverted=false;
                p.straight_key();
            }
            p.update_practice();return;
        }
        if(command==C::legacy_map_clear) {
            clear_map_spots();return;
        }
        if(p.keys.activate(command)) {p.key_estimate();++p.revision;return;}
        if(command==C::legacy_monitor) {
            if(p.detached)close_monitor();
            else open_monitor();
            return;
        }
        if(command==C::legacy_hide_messages||command==C::legacy_block_unsigned) {
            p.close_labels();
            if(command==C::legacy_hide_messages) {
                p.hidden=!p.hidden;
                if(p.hidden&&p.waterfall.replaying())p.waterfall.live();
            }
            else {p.blocked=!p.blocked;p.traffic.block_unsigned(p.blocked,p.f(F::legacy_transcript));p.stations.publish();}
            p.ft_replies.clear();p.reply_options();
            p.presented.clear();p.verification_status();p.overlay();++p.revision;return;
        }
        if(command==C::legacy_send_key||command==C::legacy_send_selected) {
            const auto signer=p.keys.signer();
            auto targets=command==C::legacy_send_key?std::vector<std::string>{signer}:p.keys.targets();
            if(targets.empty())return;
            p.pending_tx=Impl::Submission{{},{p.keys.ring(),signer,std::move(targets)}};
            p.failed=false;
            if(p.simplex())p.session.cancel();
            p.f(F::legacy_status).text="Preparing signed public keys…";
            p.refresh();++p.revision;return;
        }
        if(p.pending_tx||p.snapshot.transmitting) {
            const bool listening=p.pending_tx&&p.pending_tx->slot&&p.snapshot.listening;
            p.pending_tx.reset();p.cancelling=!listening&&p.session.active();
            if(!listening)p.session.cancel();
            p.f(F::legacy_status).text=p.cancelling?"Cancelling transmission…":"Transmission cancelled";
            p.refresh();p.tx_time();++p.revision;return;
        }
        transmit();
    }catch(const std::exception& error) {p.time_readout();report_error(error.what());}
}
void Controller::transmit() {
    auto& p=*impl_;
    if(!enabled(C::legacy_transmit)||p.pending_tx||p.snapshot.transmitting||p.cancelling)return;
    const auto& draft=p.f(F::legacy_text).text;
    const auto call=legacy::distress_call(draft,p.settings.config.mode);
    if(call!=legacy::DistressCall::none) {
        auto& title=p.f(F::legacy_distress_title);
        const char* signal=call==legacy::DistressCall::mayday?"MAYDAY":
            call==legacy::DistressCall::prosign?"Morse SOS pattern":"SOS";
        title.text=std::string("Possible distress call — ")+signal;
        title.text_tone=ui::TextTone::alert;title.text_bold=true;
        p.f(F::legacy_distress_preview).text=draft;
        ++p.revision;
        return;
    }
    queue_transmission();
}
bool Controller::reviewing_distress() const {
    return !impl_->f(F::legacy_distress_preview).text.empty();
}
void Controller::dismiss_distress() {
    if(!reviewing_distress())return;
    auto& p=*impl_;
    p.f(F::legacy_distress_preview).text.clear();
    p.f(F::legacy_distress_title).text.clear();
    for(auto field:{F::legacy_distress_danger,F::legacy_distress_help,F::legacy_distress_truth})
        p.f(field).checked=false;
    ++p.revision;
}
void Controller::queue_transmission() {
    auto& p=*impl_;
    Impl::Submission message{p.f(F::legacy_text).text,{}};
    if(p.f(F::legacy_signature).checked) {
        try {
            if(!legacy::carries_signed_text(p.settings.config.mode))
                throw std::invalid_argument("Select PSK or Olivia for signatures, or clear Signature before switching modes.");
            message.signing={p.keys.ring(),p.keys.signer(),{}};
        } catch(const std::exception& e) {report_error(e.what());return;}
    }
    if(legacy::is_ft(p.settings.config.mode)) {
        // Validate before reserving a period or interrupting reception.
        try { (void)legacy::transmit_samples(p.settings.config,message.text); }
        catch(const std::invalid_argument& e) {report_error(e.what());return;}
        message.slot=p.next_ft();
        const auto clock=virtual_radio::endpoint();
        p.scheduled_epoch=clock?clock->epoch():0;
        p.send_deadline=message.slot->start-p.ft_lead()+legacy::FtSlot::tolerance;
    } else if(p.controlled())p.send_deadline=Waterfall::Clock::now()+std::chrono::seconds(3);
    if(p.controlled())p.radio_tx_error.clear();
    p.pending_tx=std::move(message);p.failed=false;
    if(p.simplex()&&!p.pending_tx->slot)p.session.cancel();
    p.f(F::legacy_status).text=p.pending_tx->slot?"Listening until UTC transmit slot…":"Preparing transmission…";
    p.refresh();p.tx_time();++p.revision;
}
std::optional<std::string_view> Controller::transmit_blocker(C command) const {
    const bool confirm=command==C::legacy_confirm_distress;
    const bool key=command==C::legacy_send_key||command==C::legacy_send_selected;
    const bool practice=command==C::legacy_practice_transmit;
    if(command!=C::legacy_transmit&&!confirm&&!key&&!practice)return std::nullopt;
    const auto& p=*impl_;
    if(p.closing)return "Legacy Modem is closing.";
    if(p.borrowed())return "Another modem controls the radio.";
    if(p.scan)return "Stop the receive scan before transmitting.";
    if(!p.selected)return "Select Legacy Modem to transmit.";
    if(reviewing_distress()!=confirm)return confirm?"Review the distress message first.":"Finish reviewing the distress message first.";

    const bool active=p.pending_tx||p.snapshot.transmitting;
    if(practice) {
        if(!p.practicing)return "Open Morse practice to play an example.";
        if(p.practice.sending_check().active)return "Finish the sending check before playing an example.";
        if(!p.example_valid)return "Enter a valid Morse example to play.";
        if(p.held.inverted||p.held.paddles()||p.practice.down())return "Release the key and paddles before playing an example.";
        if(active||p.cancelling)return "Wait for transmission to finish.";
        return "";
    }
    if(p.practicing)return "Leave Morse practice before transmitting.";
    if(p.suite_running)return "Wait for the modem tests to finish.";
    if(p.clock.busy())return "Wait for the clock update to finish.";
    if(key) {
        if(p.controlled())return "Sending keys is unavailable under direct radio control.";
        if(!p.valid)return "Enter a carrier within the selected mode's audio passband.";
        if(p.keys.enabled(command))return "";
        if(active||p.cancelling)return "Wait for transmission to finish.";
        if(!legacy::carries_signed_text(p.settings.config.mode))return "Select a mode that supports signed text to send keys.";
        if(command==C::legacy_send_selected&&p.keys.enabled(C::legacy_send_key))return "Select the public keys to send.";
        return "Check that your callsign and signing key are ready and no key operation is in progress.";
    }
    if(p.cancelling)return "Waiting for transmission to stop.";
    // An active Transmit button is Cancel, even after the draft or radio state changes.
    if(active)return confirm?"Wait for transmission to finish.":"";
    if(p.satellites.visible()) {
        if(const auto reason=p.satellites.send_disabled_reason();!reason.empty())return reason;
    } else if(p.console_rig.direct()&&!p.console_rig.can_send()) {
        const auto& time=p.f(F::legacy_time_preset).selected;
        if(!time.empty()&&time!="auto")return "Time stations are receive-only.";
        const auto& mode=p.f(F::legacy_sideband).selected;
        if(mode!="USB"&&mode!="LSB")return "Select USB or LSB to transmit text.";
        return "Waiting for the radio to confirm tuning. Check the transceiver status.";
    }
    if(!p.valid)return "Enter a carrier within the selected mode's audio passband.";
    if(confirm) {
        if(p.f(F::legacy_distress_preview).text!=p.f(F::legacy_text).text)return "The draft changed. Review the distress message again.";
        if(!p.f(F::legacy_distress_danger).checked||!p.f(F::legacy_distress_help).checked||
           !p.f(F::legacy_distress_truth).checked)return "Distress transmission requires all three statements to be true and confirmed.";
    } else if(p.f(F::legacy_text).text.empty())return "Enter a message to transmit.";
    return "";
}
std::string Controller::transmit_disabled_reason(C command) const {
    return std::string(transmit_blocker(command).value_or(""));
}
bool Controller::enabled(C command) const {
    if(const auto reason=transmit_blocker(command))return reason->empty();
    const auto& p=*impl_;
    if(p.closing)return false;
    if(command>=C::legacy_map_reports&&command<=C::legacy_map_gnss)
        return p.time_page&&p.selected;
    if(command==C::legacy_gnss_park)return p.selected&&p.time_page&&p.map_panel==C::legacy_map_gnss&&
        !p.borrowed()&&!p.guide&&!p.pending_tx&&!transmitting()&&
        (p.scan?p.scan->ft():enabled(C::legacy_ft_cal_scan));
    if(command==C::legacy_gnss_apply)return p.selected&&p.time_page&&p.map_panel==C::legacy_map_gnss&&
        !p.scan&&!p.guide&&!p.borrowed()&&!p.pending_tx&&!transmitting()&&!p.satellites.visible()&&
        p.satellites.can_use_gnss_site()&&p.gnss.snapshot().station(p.scan_clock()).has_value();
    if(command==C::legacy_copy_time||command==C::legacy_copy_frequency) {
        if(!p.time_page||!p.selected||(p.copy_action!=C::none&&
           p.copy_feedback_until==std::chrono::steady_clock::time_point{}))return false;
        const bool time=command==C::legacy_copy_time;
        return p.f(F::legacy_correction_text).checked?
            p.f(time?F::legacy_time_snapshot:F::legacy_frequency_snapshot).enabled:
            !p.f(time?F::legacy_time_choices:F::legacy_frequency_choices).records.empty();
    }
    if(p.borrowed()&&(command==C::legacy_scan_start||(command>=C::legacy_suite_5&&command<=C::legacy_suite_all)))
        return false;
    if(p.guide&&(command==C::legacy_hold_time||command==C::legacy_sync_clock||
                 command==C::legacy_apply_calibration||command==C::legacy_reset_calibration))return false;
    if(p.observing()&&(command==C::legacy_sat_apply||command==C::legacy_sat_listen))return false;
    if(p.scan)return command==(p.scan->timing()?C::legacy_time_scan:p.scan->ft()?C::legacy_ft_cal_scan:C::legacy_scan_start)||command==C::legacy_clear_received;
    // Applying corrections requires a review of the current checkmarks.
    if(p.f(F::legacy_correction_text).checked&&(command==C::legacy_hold_time||
       command==C::legacy_sync_clock||command==C::legacy_apply_calibration))return false;
    if(command==C::legacy_ft_cal_scan&&(p.ats()||p.guide))return false;
    if(command==C::legacy_time_scan||command==C::legacy_ft_cal_scan)return p.time_page&&p.selected&&!p.borrowed()&&!p.satellites.visible()&&
        !p.pending_tx&&!p.snapshot.transmitting&&!p.cancelling&&!p.suite_running&&!p.practicing&&
        !p.clock.held()&&!p.clock.busy()&&!reviewing_distress();
    if(command>=C::legacy_scan_add&&command<=C::legacy_scan_start) {
        if(!p.radio_page||!p.selected||p.pending_tx||p.snapshot.transmitting||p.cancelling||
           p.suite_running||p.practicing||reviewing_distress())return false;
        if(command==C::legacy_scan_add)return !p.f(F::legacy_frequencies).selected.empty();
        if(command==C::legacy_scan_remove)return !p.f(F::legacy_scan_list).selected.empty();
        return command==C::legacy_scan_group||!p.radio.scan_entries().empty();
    }
    if(command>=C::legacy_sat_satellites&&command<=C::legacy_sat_setup)
        return p.satellites.visible()&&!reviewing_distress();
    if(command==C::legacy_sat_apply||command==C::legacy_sat_listen)
        return p.satellites.visible()&&!p.pending_tx&&!p.snapshot.transmitting&&!p.cancelling&&!reviewing_distress();
    if(reviewing_distress())return false;
    if(command==C::legacy_quarantine_key)return (p.detached||p.selected)&&p.keys.enabled(command);
    if(!p.selected)return false;
    if(command==C::legacy_use_cq||command==C::legacy_use_73) {
        if(transmitting()||p.practicing||p.suite_running||!p.f(F::legacy_text).enabled)return false;
        impl_->update_templates();
        return command==C::legacy_use_cq?p.cq_ready:p.signoff_ready;
    }
    if(command>=C::legacy_suite_5&&command<=C::legacy_suite_all)
        return p.suite&&!p.suite_running&&!p.practice.audio_active()&&!p.pending_tx&&!p.snapshot.transmitting&&!p.cancelling;
    if(command==C::legacy_suite_stop)return p.suite&&p.suite_running;
    if(command==C::legacy_suite_save)return p.suite&&!p.save_snapshot&&!p.f(F::legacy_suite_log).text.empty();
    if(command==C::legacy_clear_received)return true;
    if(command==C::legacy_read_labels)return true;
    if(command==C::legacy_find_verified)return p.waterfall.has_verified();
    if(command==C::legacy_practice_wheel_older)return p.practicing&&p.exercise.plot.can_scroll_back();
    if(command==C::legacy_practice_wheel_newer)return p.practicing&&p.exercise.plot.position()>0;
    if(command==C::legacy_wheel_older)return p.waterfall.can_scroll_back();
    if(command==C::legacy_wheel_newer)return p.waterfall.position()>0;
    if(command==C::legacy_practice_older)return p.practicing&&p.exercise.plot.can_scroll_back();
    if(command==C::legacy_practice_newer)return p.practicing&&p.exercise.plot.position()>0;
    if(command==C::legacy_older)return p.waterfall.can_scroll_back();
    if(command==C::legacy_live)return p.waterfall.replaying()||p.waterfall.pages_back()!=0;
    if(command==C::legacy_newer)return p.waterfall.pages_back()!=0;
    if(command==C::legacy_apply_calibration||command==C::legacy_reset_calibration)
        return !p.pending_tx&&!p.snapshot.transmitting&&!p.cancelling&&!p.suite_running&&
               !p.practicing&&!p.borrowed()&&
               (command==C::legacy_apply_calibration?(p.ft_panel()?p.ft_applicable():p.frequency_refs.can_apply()):p.frequency_refs.active()||p.declared);
    if(command==C::legacy_hold_time)return !p.clock.busy()&&(p.clock.held()||(p.ft_panel()?p.ft_survey.time.result().count>0:p.choices.selected()||p.clock.can_hold()));
    if(command==C::legacy_sync_clock)return p.clock.can_sync()&&!p.pending_tx&&!p.snapshot.transmitting;
    if(command==C::legacy_fill_practice||command==C::legacy_sending_check) {
        if(!p.practicing)return false;
        if(p.practice.sending_check().active)return command==C::legacy_sending_check;
        if(p.fixed_speed()<20||p.practice.example_active()||p.held.inverted||p.held.paddles()||
           p.practice.down()||p.pending_tx||p.snapshot.transmitting||p.cancelling)return false;
        if(command==C::legacy_fill_practice)
            return p.passage.samples<315*8000&&(p.example_valid||p.f(F::legacy_practice_example).text.empty());
        return p.passage.samples>=300*8000;
    }
    if(command==C::legacy_practice_guide)return p.practicing;
    if((command>=C::legacy_practice_key&&command<=C::legacy_practice_clear)||
       command==C::legacy_practice_dot_release||command==C::legacy_practice_dash_release)
        return p.practicing&&!p.pending_tx&&!p.snapshot.transmitting;
    if(command==C::legacy_map_clear)return !p.stations.empty();
    if(command==C::legacy_monitor||command==C::legacy_hide_messages||command==C::legacy_block_unsigned)return true;
    return p.keys.enabled(command);
}
std::string Controller::command_label(C command) const {
    const auto& p=*impl_;
    if(command==C::legacy_map_ft_time)return p.map_panel==command?"[FT time]":"FT time";
    if(command==C::legacy_map_gnss)return p.map_panel==command?"[GNSS]":"GNSS";
    if(command==C::legacy_map_ft_frequency)return p.map_panel==command?"[FT frequency]":"FT frequency";
    if(command==C::legacy_gnss_park)return p.ft_survey.motion.recording()?"Cancel parked":
        p.ft_survey.motion.active()?"Reset motion":"Record parked";
    if(command==C::legacy_ft_cal_scan)return p.scan&&p.scan->ft()?"Stop FT scan":"Scan FT8/FT4";
    if(command==C::legacy_map_reports)return p.map_panel==command?"[Reports]":"Reports";
    if(command==C::legacy_map_time)return p.map_panel==command?"[Time]":"Time";
    if(command==C::legacy_map_frequency)return p.map_panel==command?"[Frequency]":"Frequency";
    if(command!=C::none&&command==p.copy_action&&p.copy_feedback_until!=std::chrono::steady_clock::time_point{})
        return p.copy_failed?"Copy failed":command==C::legacy_copy_time?"Time list copied":"Frequencies copied";
    if(command==C::legacy_time_scan) {
        if(p.ats())return !p.guide?"Guide WWV":p.guide->listening?"Skip dial":"Tuned · listen";
        return p.scan&&p.scan->timing()?"Stop time scan":"Scan time · IC-7100";
    }
    if(command==C::legacy_scan_start)return p.scan?"Stop scan":"Start scan · IC-7100";
    if(command==C::legacy_sat_satellites)return p.satellites.tab()==command?"[Satellites]":"Satellites";
    if(command==C::legacy_sat_passes)return p.satellites.tab()==command?"[Passes]":"Passes";
    if(command==C::legacy_sat_setup)return p.satellites.tab()==command?"[Setup]":"Setup";
    if(command==C::legacy_sat_listen)return p.satellites.tracking()?"Stop tracking":"Start tracking";
    if(command==C::legacy_practice_transmit)return p.practice.example_active()?"Stop":"Transmit";
    if(command==C::legacy_sending_check)return p.practice.sending_check().active?"End check":"Start check";
    if(command==C::legacy_practice_dot||command==C::legacy_practice_dash) {
        const bool right=command==C::legacy_practice_dash;
        std::string label=right?"Right · ":"Left · ";
        if(p.f(F::legacy_practice_keyer).selected=="sideswiper")return label+"Key";
        return label+(right!=p.f(F::legacy_practice_reverse).checked?"Dash":"Dot");
    }
    if(command==C::legacy_hold_time&&p.clock.held())return "Release time";
    if(command==C::legacy_hold_time&&p.ft_panel())return "Hold FT average";
    if(command==C::legacy_apply_calibration&&p.ft_panel())return "Apply baseband";
    if(command==C::legacy_apply_calibration&&p.frequency_refs.shift_only())return "Apply RF only";
    if(command==C::legacy_apply_calibration&&p.frequency_refs.audio_only())return "Apply audio only";
    if(command==C::legacy_hold_time&&p.choices.selected())return p.choices.checked()==1?"Hold correction":"Hold average";
    if(command==C::legacy_transmit)return p.cancelling?"Cancelling…":p.pending_tx||p.snapshot.transmitting?"Cancel":
        p.simplex()?"Transmit":"Run loopback";
    if(command==C::legacy_monitor&&p.detached)return "Close Legacy Monitor";
    if(command==C::legacy_hide_messages&&p.hidden)return "Show Messages";
    if(command==C::legacy_block_unsigned&&p.blocked)return "Allow Unsigned";
    if(command==C::legacy_read_labels&&p.f(F::legacy_labels).visible)return "Chat";
    return p.keys.label(command);
}
void Controller::pointer(unsigned x,unsigned y,unsigned width,unsigned height,bool click,std::uint64_t revision,
                         bool dragging) {
    auto& p=*impl_;
    if(p.closing||(!p.selected&&!p.detached)||!width||width>16384||!height||height>16384||x>=width||y>=height)return;
    const auto shown=std::ranges::find(p.presented,revision,&Waterfall::revision);
    if(shown==p.presented.end())return;
    const auto label=shown->hit(x,y,width,height);
    if(label&&label->sos_snr_db) {p.keys.hover_sos();++p.revision;}
    else if(label&&!label->key.empty()) {p.keys.hover(label->key);++p.revision;}
    // Replay immediately moves the badge away from the pointer. Keep the
    // rest of that press from dragging the carrier on the new frame.
    if(click&&!dragging)p.check_pressed=label&&label->confirmation;
    if(dragging&&(p.check_pressed||(label&&label->confirmation)))return;
    if(click&&label&&label->confirmation) {
        // Resolve the mark in the painted frame, then find that exact
        // message in current history. A stale mark must never tune audio.
        const bool started=label->sos_snr_db?p.waterfall.replay_sos(label->serial):
            p.keys.trusted(label->key)&&p.waterfall.replay_verified(label->serial);
        if(started) {
            p.history_state();++p.revision;
        }
        return;
    }
    if(!click||!p.f(F::legacy_carrier).enabled)return;
    if(label&&label->observation) {p.f(F::legacy_status).text="Receive only · "+label->text;++p.revision;return;}
    auto next=p.settings.config;
    if(label) {next.mode=label->config.mode;next.carrier_hz=label->config.carrier_hz;}
    else next.carrier_hz=4000.*x/std::max(1u,width-1);
    next.carrier_hz=std::round(next.carrier_hz*10)/10;
    try {legacy::validate(next);}catch(const std::exception& e){report_error(e.what());return;}
    char buffer[32];
    const auto [end,ec]=std::to_chars(buffer,buffer+sizeof buffer,next.carrier_hz,std::chars_format::fixed,
        next.carrier_hz==std::floor(next.carrier_hz)?0:1);
    if(ec!=std::errc{})return;
    p.f(F::legacy_carrier).text.assign(buffer,end);
    for(const auto& profile:profiles)if(profile.mode==next.mode)p.f(F::legacy_profile).selected=profile.id;
    if(p.satellites.visible()) {
        if(next.mode!=p.settings.config.mode)p.satellites.profile(next.mode);
        else p.satellites.invalidate();
    }
    p.valid=true;p.settings.config=next;p.changed_settings();
}
void Controller::text_hover(std::size_t offset,std::uint64_t revision,F field) {
    if(field!=F::legacy_transcript&&field!=F::legacy_labels)return;
    auto& p=*impl_;const auto& transcript=p.f(field);
    if(p.closing||!transcript.visible||revision!=transcript.text_cursor_end_revision||offset>=transcript.text.size())return;
    for(const auto& span:transcript.spans)if(offset>=span.begin&&offset<span.end&&(span.sos||!span.key.empty())) {
        if(span.sos)p.keys.hover_sos();
        else p.keys.hover(span.key);
        ++p.revision;return;
    }
}
const ui::FieldState& Controller::field(F field) const {
    auto& p=*impl_;
    if(field>=F::legacy_template_cq&&field<=F::legacy_template_context) {
        p.update_templates();
        if(field==F::legacy_template_context) {
            const bool sat=p.satellite_view;
            p.f(field).text=std::string(p.observing()?"Matrix observer":sat?"Satellite":"Console")+
                " · Use replaces the draft only.\n"+p.template_hint+"\n"+
                p.f(sat?F::legacy_sat_status:F::legacy_rig_status).text;
        }
    }
    return p.f(field);
}
void Controller::report_error(std::string error) {impl_->f(F::legacy_status).text=std::move(error);++impl_->revision;}
std::uint64_t Controller::revision() const {return impl_->revision;}
BitmapSource Controller::practice_bitmap(unsigned height) const {
    auto& p=*impl_;
    if(p.exercise.plot.viewport(height)) {p.history_state();++p.revision;}
    return p.exercise.plot.source();
}
std::uint64_t Controller::practice_revision() const {return impl_->exercise.plot.revision();}
std::string Controller::practice_caption() const {return impl_->exercise.caption();}
ScanStation Controller::prediction_station(std::optional<ScanStation> matrix) {
    return impl_->satellites.prediction_station(matrix);
}
unsigned Controller::satellite_radius() const {return impl_->satellites.applied_radius();}
std::optional<satellite::Site> Controller::satellite_site() const {return impl_->satellites.applied_site();}
std::vector<PassTarget> Controller::virtual_pass_targets() const {
    return impl_->satellites.virtual_pass_targets();
}
BitmapSource Controller::satellite_map(bool expanded) const {return impl_->satellites.map_bitmap(expanded);}
std::uint64_t Controller::satellite_map_revision() const {return impl_->satellites.map_revision();}
std::string Controller::satellite_map_caption() const {return impl_->satellites.map_caption();}
void Controller::satellite_seek(int position,bool dragging) {
    auto& p=*impl_;
    if(!p.selected||p.closing||!p.satellites.visible()||reviewing_distress())return;
    p.satellites.seek_map(position,dragging);
    ++p.revision;
}
bool Controller::finish_rotation() {
    if(!impl_->satellites.finish_rotation())return false;
    ++impl_->revision;
    return true;
}
bool Controller::satellite_drag(unsigned x,unsigned y,unsigned w,unsigned h,std::uint64_t revision,bool motion,bool expanded) {
    auto& p=*impl_;
    if(!p.selected||p.closing||reviewing_distress()||!p.satellites.map_drag(x,y,w,h,revision,motion,expanded))return false;
    ++p.revision;
    return true;
}
void Controller::satellite_click(unsigned x,unsigned y,unsigned w,unsigned h,std::uint64_t revision,bool right,bool expanded) {
    auto& p=*impl_;
    if(!p.selected||p.closing||p.observing()||p.pending_tx||p.snapshot.transmitting||p.cancelling||reviewing_distress())return;
    if(p.satellites.map_click(x,y,w,h,revision,right,expanded)) {
        p.satellite_profile();p.changed_settings();
    }
}
BitmapSource Controller::map_bitmap() const {
    const auto& p=*impl_;
    std::optional<BitmapSource> sky;
    if(p.ft_map&&p.ft_map->targets)sky=p.ft_map->sky.bitmap(false,p.ft_map->receiver.radius_miles);
    const auto& area=p.gnss.snapshot().area;
    const auto points=p.stations.points();
    if(p.map_panel==C::legacy_map_gnss&&area)
        return world_map_region(std::move(sky),{points.begin(),points.end()},area->site.latitude_deg,
                                area->site.longitude_deg,area->radius_miles);
    if(!sky)return p.stations.bitmap();
    return world_map_reports(std::move(*sky),{points.begin(),points.end()});
}
bool Controller::has_map_spots() const {return !impl_->stations.empty();}
void Controller::clear_map_spots() {
    auto& p=*impl_;
    if(p.session.active()||p.snapshot.active)p.observe();
    p.traffic.clear_map_spots(p.monitor.position());
    p.satellites.map_reports(p.stations.points(),p.stations.revision());
    ++p.revision;
}
std::uint64_t Controller::map_revision() const {return impl_->stations.revision()+impl_->ft_map_revision;}
std::string Controller::map_caption() const {
    if(impl_->map_panel==C::legacy_map_gnss&&impl_->gnss.snapshot().area) {
        std::string label="Amber · approximate receiver region";
        return impl_->ft_map?label+" · "+impl_->ft_map->caption:label;
    }
    if(!impl_->ft_map)return impl_->stations.caption();
    const auto count=impl_->stations.points().size();
    if(!count&&!impl_->blocked)return impl_->ft_map->caption;
    return impl_->ft_map->caption+" · "+(impl_->blocked?"signed only · ":"")+
           std::to_string(count)+(count==1?" report":" reports");
}
bool Controller::map_slot_visible(ui::Slot slot) const {
    // Only presentation changes here. Acquisition and the user's checked
    // rows, held time and copy snapshots belong to the whole World map page.
    using S=ui::Slot;
    switch(slot) {
    case S::legacy_map_list:case S::legacy_map_detail:
        return impl_->map_panel==C::legacy_map_reports;
    case S::legacy_time_review:case S::legacy_time_choices:case S::legacy_copy_time:
    case S::legacy_hold_time:case S::legacy_sync_clock:
        return impl_->map_panel==C::legacy_map_time||impl_->map_panel==C::legacy_map_ft_time;
    case S::legacy_frequency_review:case S::legacy_frequency_choices:case S::legacy_copy_frequency:
    case S::legacy_apply_calibration:case S::legacy_reset_calibration:
        return impl_->map_panel==C::legacy_map_frequency||impl_->map_panel==C::legacy_map_ft_frequency;
    case S::legacy_gnss_status:case S::legacy_gnss_write:case S::legacy_gnss_apply:case S::legacy_gnss_park:
        return impl_->map_panel==C::legacy_map_gnss;
    case S::legacy_correction_text:
        return impl_->map_panel!=C::legacy_map_reports&&impl_->map_panel!=C::legacy_map_gnss;
    default:return true;
    }
}
void Controller::map_click(unsigned x,unsigned y,unsigned width,unsigned height,std::uint64_t revision) {
    auto& p=*impl_;
    if(!p.closing&&p.selected&&revision==map_revision()&&
       p.stations.click(x,y,width,height,p.stations.revision())&&p.stations.publish()) {
        const bool was_ft=p.ft_panel();
        if(p.map_panel==C::legacy_map_gnss)++p.ft_map_revision;
        p.map_panel=C::legacy_map_reports;
        if(was_ft) {p.correction_text(false);p.time_rows();p.frequency_rows();p.time_readout();}
        ++p.revision;
    }
}
BitmapSource Controller::bitmap(unsigned height,bool detached) const {
    auto& p=*impl_;
    if((!detached||!p.selected)&&p.waterfall.viewport(height)) {p.history_state();++p.revision;}
    if(p.presented.empty()||p.presented.back().revision()!=p.waterfall.revision()) {
        p.presented.push_back(p.waterfall);if(p.presented.size()>6)p.presented.pop_front();
    }
    return p.waterfall.source();
}
std::uint64_t Controller::bitmap_revision() const {return impl_->waterfall.revision();}
std::string Controller::bitmap_caption() const {
    const auto& p=*impl_;
    // A warning describes the live monitor even when the user is inspecting
    // older audio. Keep the history position visible in that case too.
    if(p.waterfall.position()) {
        auto caption=p.waterfall.caption();
        const auto& status=p.monitor_status;
        std::string warning;
        if(status.find("input interrupted or overrun")!=std::string::npos)warning="Input interrupted/overrun";
        else if(status.find("text backlog exceeded")!=std::string::npos)warning="Text backlog exceeded";
        else if(status.find("input rate unavailable")!=std::string::npos)warning="Input rate unavailable";
        else if(status.find("decoding failed")!=std::string::npos)warning="Monitor decoding failed";
        else if(status.find("capacity reached")!=std::string::npos)warning="Search capacity reached";
        else if(p.detached&&!p.selected&&!status.empty()&&status!="Legacy monitor listening") {
            constexpr std::string_view prefix="Legacy monitor ";
            warning=status.starts_with(prefix)?status.substr(prefix.size()):status;
        }
        if(!warning.empty())caption+=" · "+warning;
        return caption;
    }
    if((p.monitor_loss||(p.detached&&!p.selected))&&!p.monitor_status.empty())return p.monitor_status;
    if(p.monitor_status.find("capacity")!=std::string::npos||p.monitor_status.find("overrun")!=std::string::npos)
        return p.monitor_status;
    const auto rf=p.satellites.visible()||p.observing()?std::string{}:p.radio.frequency(p.settings.config.carrier_hz);
    return (rf.empty()?"":rf+" · ")+p.waterfall.caption();
}
std::string Controller::bitmap_title() const {return impl_->waterfall.title();}
}
