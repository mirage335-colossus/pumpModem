#include "controller.hpp"

#include "screen.hpp"
#include "waterfall.hpp"
#include "datapump/crypto.hpp"
#include "datapump/execution.hpp"
#include "datapump/matrix/radio.hpp"
#include "datapump/matrix/preview.hpp"
#include "datapump/matrix/session.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cctype>
#include <cstddef>
#include <cmath>
#include <iomanip>
#include <limits>
#include <mutex>
#include <sstream>

namespace datapump::gui::matrix_ui {
namespace {
using namespace ui;
constexpr std::size_t field_count=static_cast<std::size_t>(Field::count);
std::size_t index(Field field) { return static_cast<std::size_t>(field); }
void choice(FieldState& state,std::string selected,std::initializer_list<std::pair<const char*,const char*>> options) {
    state.selected=std::move(selected);
    for(const auto& [id,label]:options)state.options.push_back({id,label,true});
}
void enqueue_update(std::vector<datapump::matrix::SessionUpdate>& pending,
                    datapump::matrix::SessionUpdate update) {
    constexpr std::size_t max_updates=64,max_queued_receipts=512;
    if(update.receipts.size()>max_queued_receipts)
        update.receipts.erase(update.receipts.begin(),update.receipts.end()-max_queued_receipts);
    std::size_t queued=0;
    for(const auto& item:pending)queued+=item.receipts.size();
    while(queued+update.receipts.size()>max_queued_receipts&&!pending.empty()) {
        if(!pending.front().receipts.empty()) {
            pending.front().receipts.erase(pending.front().receipts.begin());
            --queued;
        }
        if(pending.front().receipts.empty())pending.erase(pending.begin());
    }
    while(pending.size()>=max_updates)pending.erase(pending.begin());
    pending.push_back(std::move(update));
}
std::optional<double> unit_value_to_watts(std::string_view text,std::string_view unit,bool allow_zero) {
    try {
        std::size_t used=0;
        const auto value=std::stod(std::string(text),&used);
        if(used!=text.size())return {};
        if(unit=="w")return value;
        if(unit=="mw")return value/1000.;
        if(unit=="dbm") {
            if(allow_zero&&value==-std::numeric_limits<double>::infinity())return 0.;
            return std::pow(10.,(value-30.)/10.);
        }
    } catch(const std::exception&) {}
    return {};
}
std::string watts_to_unit(double watts,std::string_view unit) {
    if(unit=="dbm") {
        if(watts==0)return "-inf";
        return std::to_string(10.*std::log10(watts)+30.);
    }
    const auto value=unit=="mw"?watts*1000.:watts;
    std::ostringstream text;
    text<<std::setprecision(10)<<value;
    return text.str();
}
std::string power_triplet(double watts) {
    std::ostringstream text;
    if(watts==0)return "0 W / 0 mW / -inf dBm";
    text<<std::setprecision(6)<<watts<<" W / "<<watts*1000<<" mW / "
        <<10.*std::log10(watts)+30<<" dBm";
    return text.str();
}
std::string radio_report_text(const datapump::matrix::RadioPower& power,
                              const datapump::matrix::RadioDriveReport& report) {
    std::ostringstream text;
    text<<(power.helper?"Helper calibrated transmit estimate\n":"Helper-off calibrated transmit estimate\n")
        <<"Requested FSK: "<<power_triplet(power.fsk_watts)<<"\n"
        <<"Requested shaped cover: "<<power_triplet(power.cover_watts)<<"\n"
        <<"Composite mean: "<<power_triplet(report.composite_mean_watts)<<"\n"
        <<"Sampled composite peak: "<<power_triplet(report.sampled_peak_watts)<<"\n"
        <<"Reconstructed PEP: "<<power_triplet(report.reconstructed_pep_watts)<<"\n"
        <<"Calibrated radio PEP reference: "<<power_triplet(report.calibrated_pep_watts)<<"\n";
    if(power.helper) {
        text<<"Requested Helper: high pilot "<<power.helper->high_pilot_to_data_db
            <<" dB / DATA · auxiliary ";
        if(power.helper->auxiliary_to_data_db)
            text<<*power.helper->auxiliary_to_data_db<<" dB / DATA";
        else text<<"Off";
        text<<" · lead "<<power.helper->lead_seconds<<" s · tail "<<power.helper->tail_seconds<<" s\n"
            <<"Protected-band stray limit: "<<power.helper_stray_limit_db<<" dB / DATA\n";
        if(report.helper_mean_watts)
            text<<"Modeled Helper mean: "<<power_triplet(*report.helper_mean_watts)<<"\n";
        else text<<"Modeled Helper mean: unavailable\n";
        if(report.helper_stray_db)
            text<<"Modeled protected-band stray: "<<*report.helper_stray_db<<" dB / DATA\n";
        else text<<"Modeled protected-band stray: unavailable\n";
    }
    if(report.supported)
        text<<"Required full-scale peak drive: "<<std::setprecision(4)<<100.*report.full_scale_peak_fraction<<"%\n";
    else
        text<<"Required full-scale peak drive: unavailable\n";
    text<<(report.supported?"Supported": "Unsupported")<<" · "<<report.status;
    return text.str();
}
}

struct Controller::Impl {
    using ReplayClock=std::chrono::steady_clock;
    explicit Impl(std::function<bool()> acquire,bool simulationOnly):
        acquire_audio(std::move(acquire)),simulation_only(simulationOnly) {
        choice(fields[index(Field::matrix_source)],"simulation",{{"simulation","Simulation"},{"live","Live audio"}});
        if(simulation_only)fields[index(Field::matrix_source)].options[1].enabled=false;
        choice(fields[index(Field::matrix_start_mode)],"blind",{{"blind","Blind acquisition"},{"aligned","Aligned configured calendar"}});
        choice(fields[index(Field::matrix_hopping)],"off",{{"off","Off"},{"hop04","0.4 s two-tone hopping"}});
        choice(fields[index(Field::matrix_search_kind)],"coarse",{{"coarse","Coarse phase"},{"fine","Fine phase acquire"}});
        choice(fields[index(Field::matrix_covariance_mode)],"off",{{"off","Off"},{"on","On"}});
        choice(fields[index(Field::matrix_radio_mode)],"off",{{"off","Off · existing 0.7 transmit path"},{"calibrated","Radio calibrated"}});
        choice(fields[index(Field::matrix_radio_fsk_unit)],"mw",{{"w","W"},{"mw","mW"},{"dbm","dBm"}});
        choice(fields[index(Field::matrix_radio_cover_unit)],"mw",{{"w","W"},{"mw","mW"},{"dbm","dBm"}});
        choice(fields[index(Field::matrix_radio_reference_unit)],"w",{{"w","W"},{"mw","mW"},{"dbm","dBm"}});
        choice(fields[index(Field::matrix_helper_tx)],"off",{{"off","Off"},{"on","On · experimental Helper waveform"}});
        choice(fields[index(Field::matrix_helper_aux_mode)],"off",{{"off","Off"},{"on","On"}});
        choice(fields[index(Field::matrix_helper_live_assist)],"off",{{"off","Off"},{"on","On · guarded receiver assistance"}});
        choice(fields[index(Field::matrix_helper_sim_assist)],"off",{{"off","Off"},{"on","On · guarded receiver assistance"}});
        choice(fields[index(Field::matrix_helper_live_tx)],"off",{{"off","Off"},{"on","On · calibrated Helper composite"}});
        choice(fields[index(Field::matrix_profile)],"hf",{{"hf","HF · 6.25 Hz / 160 ms"}});
        choice(fields[index(Field::matrix_position_pool)],"wide",{{"wide","HF wide · 352 positions"},{"guarded","HF guarded · 128 positions"}});
        choice(fields[index(Field::matrix_compute)],"automatic",{{"automatic","Default (fastest)"},{"cpu","CPU"},{"gpu","Vulkan GPU"}});
        choice(fields[index(Field::matrix_device)],"",{{"","System default"}});
        choice(fields[index(Field::matrix_channel)],"diffuse",{{"flat","Flat"},{"two-ray","Two-ray moderate"},{"diffuse","Diffuse moderate"}});
        choice(fields[index(Field::matrix_copies)],"2",{{"1","1"},{"2","2"},{"4","4"},{"8","8"},{"16","16"},{"32","32"},{"64","64"}});
        choice(fields[index(Field::matrix_hold)],"1",{{"1","1 cell"},{"2","2 cells"},{"4","4 cells"},
            {"8","8 cells"},{"16","16 cells"},{"32","32 cells"}});
        choice(fields[index(Field::matrix_key)],"amateur",{{"amateur","Public Amateur"}});
        fields[index(Field::matrix_shift)].text="0";
        fields[index(Field::matrix_epoch)].text="0";
        fields[index(Field::matrix_ordinal)].text="0";
        fields[index(Field::matrix_payload)].text="173";
        fields[index(Field::matrix_words)].text="173, 487";
        fields[index(Field::matrix_arrival)].text="0.37";
        fields[index(Field::matrix_carrier)].text="0.7";
        fields[index(Field::matrix_drift)].text="0.0002";
        fields[index(Field::matrix_spread)].text="0.5";
        fields[index(Field::matrix_en0)].text="32";
        fields[index(Field::matrix_delay)].text="1";
        fields[index(Field::matrix_clock)].text="30";
        fields[index(Field::matrix_seed)].text="1";
        fields[index(Field::matrix_carrier_radius)].text="18.75";
        fields[index(Field::matrix_start_window)].text="10";
        fields[index(Field::matrix_clock_trial)].text="0";
        fields[index(Field::matrix_drift_trial)].text="0";
        fields[index(Field::matrix_covariance_width)].text="0";
        fields[index(Field::matrix_covariance_delay)].text="0";
        fields[index(Field::matrix_cover_ratio)].text="0";
        fields[index(Field::matrix_energy_aperture)].text="1";
        fields[index(Field::matrix_radio_fsk)].text="1";
        fields[index(Field::matrix_radio_cover)].text="0";
        fields[index(Field::matrix_radio_reference)].text="100";
        fields[index(Field::matrix_helper_lead)].text="0.64";
        fields[index(Field::matrix_helper_tail)].text="0";
        fields[index(Field::matrix_helper_high_db)].text="20";
        fields[index(Field::matrix_helper_aux_db)].text="0";
        fields[index(Field::matrix_helper_stray_limit)].text="-30";
        choice(fields[index(Field::matrix_view)],"detector",{{"detector","Receiver detector"},{"fft","FFT bin power"},{"evidence","Per-tone evidence"}});
        choice(fields[index(Field::matrix_track)],"automatic",{{"automatic","Automatic"},{"energy","Per-tone maximum"},{"coherent","Coherent maximum"}});
        choice(fields[index(Field::matrix_phase)],"corrected",{{"corrected","Corrected"},{"raw","Raw projection"}});
        choice(fields[index(Field::matrix_playback)],"1",{{"0.2","0.20×"},{"1","1×"},{"5","5×"},{"fit3","3 s"},{"fit30","30 s"}});
        choice(fields[index(Field::matrix_history)],"0",{{"0","Newest"},{"1","1 row back"},{"2","2 rows back"},
            {"5","5 rows back"},{"10","10 rows back"},{"25","25 rows back"},{"100","100 rows back"}});
        for(const auto field:{Field::matrix_source,Field::matrix_profile,Field::matrix_position_pool,Field::matrix_compute,Field::matrix_channel,Field::matrix_device,
            Field::matrix_start_mode,Field::matrix_hopping,Field::matrix_search_kind,Field::matrix_covariance_mode,
            Field::matrix_copies,Field::matrix_hold,Field::matrix_key,Field::matrix_view,Field::matrix_track,
            Field::matrix_phase}) fields[index(field)].enabled=true;
        fields[index(Field::matrix_status)].text="Ready";
        fields[index(Field::matrix_decision)].text="Waiting for a scored Matrix receipt";
        fields[index(Field::matrix_processing)].text="No Matrix assignments yet";
        fields[index(Field::matrix_results)].text="No recovered words or completion receipts";
        fields[index(Field::matrix_radio_readout)].text="Radio calibration Off · live transmit uses the existing 0.7 amplitude path";
        update_radio_fields();
        update_helper_fields();
    }
    std::function<bool()> acquire_audio;
    std::function<std::optional<datapump::Crypto>()> selected_key;
    bool simulation_only=false;
    std::array<FieldState,field_count> fields{};
    std::vector<audio::Device> devices;
    mutable datapump::execution::Mutex mutex;
    datapump::execution::Task worker;
    bool selected=false, closing=false;
    std::atomic_bool running=false;
    std::string error;
    std::uint64_t revision=0, bitmap_revision=0;
    std::uint64_t decision_bitmap_revision=std::numeric_limits<std::uint64_t>::max();
    Waterfall waterfall;
    std::shared_ptr<const datapump::matrix::Receipt> computed_search_observation;
    std::vector<std::shared_ptr<const datapump::matrix::Receipt>> computed_receipts;
    std::vector<std::string> result_lines;
    std::optional<std::uint64_t> open_message_ordinal;
    std::size_t completed_messages=0;
    struct PendingRadioReport {
        datapump::matrix::RadioPower power;
        datapump::matrix::RadioDriveReport report;
    };
    std::optional<PendingRadioReport> pending_radio_report;
    datapump::matrix::Processing processing;
    std::vector<datapump::matrix::SessionUpdate> pending;
    std::string terminal_status;
    std::size_t replay_index=0;
    double replay_position_seconds=0;
    double replay_duration_seconds=0;
    double replay_start_seconds=0;
    ReplayClock::time_point replay_tick{};
    bool simulation_ready=false,replay_playing=false;
    bool simulation_run=false,preview_run=false;
    std::string nonflat_delay="1",nonflat_spread="0.5";

    bool refresh_decision() {
        if(decision_bitmap_revision==bitmap_revision)return false;
        decision_bitmap_revision=bitmap_revision;
        auto& text=fields[index(Field::matrix_decision)].text;
        const auto current=waterfall.decision_text();
        if(text==current)return false;
        text=current;
        return true;
    }

    void update_radio_fields() {
        const bool enabled=!simulation_only&&fields[index(Field::matrix_radio_mode)].selected=="calibrated";
        for(const auto field:{Field::matrix_radio_fsk,Field::matrix_radio_fsk_unit,
            Field::matrix_radio_cover,Field::matrix_radio_cover_unit,
            Field::matrix_radio_reference,Field::matrix_radio_reference_unit})
            fields[index(field)].enabled=enabled;
        fields[index(Field::matrix_radio_mode)].enabled=!simulation_only;
        update_helper_fields();
    }

    void update_helper_fields() {
        bool zero_shift=false;
        try {zero_shift=std::stod(fields[index(Field::matrix_shift)].text)==0.;}
        catch(const std::exception&) {}
        const bool guarded=fields[index(Field::matrix_position_pool)].selected=="guarded"&&zero_shift;
        const bool sim_helper=guarded&&fields[index(Field::matrix_helper_tx)].selected=="on";
        const bool live_helper=guarded&&!simulation_only&&
            fields[index(Field::matrix_radio_mode)].selected=="calibrated"&&
            fields[index(Field::matrix_helper_live_tx)].selected=="on";
        const bool shared_helper_settings=sim_helper||live_helper;
        for(const auto field:{Field::matrix_helper_lead,Field::matrix_helper_tail,
            Field::matrix_helper_high_db,Field::matrix_helper_aux_mode})
            fields[index(field)].enabled=shared_helper_settings;
        fields[index(Field::matrix_helper_aux_db)].enabled=shared_helper_settings&&
            fields[index(Field::matrix_helper_aux_mode)].selected=="on";
        fields[index(Field::matrix_helper_tx)].enabled=guarded;
        fields[index(Field::matrix_helper_live_assist)].enabled=guarded&&!simulation_only&&
            fields[index(Field::matrix_source)].selected=="live";
        fields[index(Field::matrix_helper_sim_assist)].enabled=guarded&&
            fields[index(Field::matrix_source)].selected=="simulation";
        fields[index(Field::matrix_helper_live_tx)].enabled=live_helper||
            (guarded&&!simulation_only&&fields[index(Field::matrix_radio_mode)].selected=="calibrated");
        fields[index(Field::matrix_helper_stray_limit)].enabled=live_helper;
    }

    datapump::matrix::Profile profile() const {
        datapump::matrix::Profile result;
        result.copies=static_cast<unsigned>(std::stoul(fields[index(Field::matrix_copies)].selected));
        result.cells_per_tone=static_cast<unsigned>(std::stoul(fields[index(Field::matrix_hold)].selected));
        result.position_pool=fields[index(Field::matrix_position_pool)].selected=="guarded"?
            datapump::matrix::PositionPool::hf_guarded_128:datapump::matrix::PositionPool::hf_wide_352;
        result.nominal_shift_hz=std::stoi(fields[index(Field::matrix_shift)].text);
        result.hopping=fields[index(Field::matrix_hopping)].selected=="hop04";
        if(result.hopping&&result.cells_per_tone!=1)
            throw std::invalid_argument("0.4 s two-tone hopping supports one-cell tone geometry only");
        const auto& epoch_text=fields[index(Field::matrix_epoch)].text;
        const auto epoch_parse=std::from_chars(epoch_text.data(),epoch_text.data()+epoch_text.size(),result.epoch);
        if(epoch_parse.ec!=std::errc{}||epoch_parse.ptr!=epoch_text.data()+epoch_text.size())
            throw std::invalid_argument("Address epoch must be a nonnegative integer");
        return result;
    }
    void stop() {
        if(worker.joinable()) {
            worker.request_stop();
            worker.join();
        }
        running.store(false);
    }
    void refresh_processing() {
        std::ostringstream text;
        text<<processing.route<<" · "<<processing.workers<<" workers · "<<processing.received<<" samples · "
            <<processing.gpu.assignments<<" GPU / "<<processing.cpu.assignments<<" CPU assignments · "
            <<std::fixed<<std::setprecision(3)<<processing.elapsed_seconds<<" s";
        text<<" · CPU "<<processing.cpu.total_seconds<<" s · GPU "<<processing.gpu.total_seconds<<" s";
        text<<" · coherent "<<processing.coherent.assignments<<" assignments / "
            <<processing.coherent.units<<" units / "<<processing.coherent.total_seconds<<" s";
        if(processing.timing.assignments)
            text<<" · affine timing "<<processing.timing.assignments<<" assignments / "
                <<processing.timing.total_seconds<<" s";
        if(processing.statistical.assignments)
            text<<" · diffuse covariance "<<processing.statistical.assignments<<" assignments / "
                <<processing.statistical.total_seconds<<" s";
        if(processing.helper.assignments)
            text<<" · Helper "<<processing.helper.assignments<<" assignments / "
                <<processing.helper.units<<" observations / "<<processing.helper.total_seconds<<" s";
        text<<"\nSchedule "<<processing.schedule.total_seconds<<" s · projection "
            <<processing.projection.total_seconds<<" s · arrival fit "<<processing.timing.total_seconds<<" s";
        text<<"\nScored "<<static_cast<double>(processing.scored_through)/datapump::matrix::sample_rate
            <<" s · "<<processing.input_gaps<<" input gaps";
        if(processing.command_seconds>0)text<<" · device "<<processing.command_seconds<<" s";
        if(processing.upload_seconds+processing.readback_seconds>0)
            text<<" · transfer "<<processing.upload_seconds+processing.readback_seconds<<" s";
        if(processing.process_cpu_percent)text<<" · process CPU "<<*processing.process_cpu_percent<<"%";
        if(processing.acquisition_exhausted)text<<" · acquisition exhausted: no candidate within the start window";
        if(processing.helper_carrier_hz)
            text<<" · measured Helper carrier "<<*processing.helper_carrier_hz<<" Hz through "
                <<static_cast<double>(processing.helper_observed_through)/datapump::matrix::sample_rate<<" s";
        if(!processing.device.empty())text<<" · "<<processing.device;
        if(!processing.device_status.empty())text<<" · "<<processing.device_status;
        fields[index(Field::matrix_processing)].text=text.str();
    }
    void accept_receipt(const datapump::matrix::Receipt& receipt) {
        const auto scored=static_cast<double>(receipt.scored_through)/datapump::matrix::sample_rate;
        std::ostringstream line;
        line<<std::fixed<<std::setprecision(3)<<scored<<" s · ";
        if(receipt.decision==datapump::matrix::Decision::data&&receipt.payload) {
            open_message_ordinal=receipt.ordinal;
            line<<"DATA ordinal "<<receipt.ordinal<<" · word "<<*receipt.payload;
            if(receipt.helper_aided)line<<" · Helper-aided carrier hypothesis";
            if(receipt.clock_ppm!=0||receipt.drift_hz_per_second!=0)
                line<<std::showpos<<std::setprecision(2)<<" · clock "<<receipt.clock_ppm
                    <<" ppm · drift "<<std::setprecision(6)<<receipt.drift_hz_per_second
                    <<" Hz/s"<<std::noshowpos;
        } else if(receipt.decision==datapump::matrix::Decision::complete) {
            ++completed_messages;
            line<<"MESSAGE COMPLETE";
            if(open_message_ordinal)line<<" · ordinal "<<*open_message_ordinal;
            line<<" · 2 scored quiet blocks";
            open_message_ordinal.reset();
        } else if(receipt.decision==datapump::matrix::Decision::uncertain) {
            line<<"Uncertain observation · ordinal "<<receipt.ordinal;
        } else {
            line<<"Quiet observation · ordinal "<<receipt.ordinal;
        }
        result_lines.push_back(line.str());
        if(result_lines.size()>32)result_lines.erase(result_lines.begin());
        std::ostringstream history;
        for(std::size_t i=0;i<result_lines.size();++i) {
            if(i)history<<'\n';
            history<<result_lines[i];
        }
        fields[index(Field::matrix_results)].text=history.str();
    }
    double playback_rate() const {
        const auto& mode=fields[index(Field::matrix_playback)].selected;
        if(mode=="0.2")return .2;
        if(mode=="5")return 5.;
        if(mode=="fit3")return replay_duration_seconds/3.;
        if(mode=="fit30")return replay_duration_seconds/30.;
        return 1.;
    }
    void start_playback(bool restart) {
        if(!simulation_ready)return;
        if(restart) {
            replay_position_seconds=0;
            replay_index=0;
            waterfall.clear();
            result_lines.clear();
            open_message_ordinal.reset();
            completed_messages=0;
            fields[index(Field::matrix_results)].text="No recovered words or completion receipts";
            ++bitmap_revision;
            refresh_decision();
        }
        replay_playing=true;
        fields[index(Field::matrix_status)].text=restart?
            "Simulation replay restarted":"Simulation replay playing";
        replay_tick=ReplayClock::now();
    }
};

Controller::Controller(std::function<bool()> acquire,
                       std::function<std::optional<datapump::Crypto>()> selected_key,
                       bool simulation_only)
    :impl_(std::make_unique<Impl>(std::move(acquire),simulation_only)) {
    impl_->selected_key=std::move(selected_key);
}
Controller::~Controller() { close(); }
const datapump::matrix::Processing& Controller::processing() const { return impl_->processing; }
void Controller::selected(bool value) {
    if(impl_->selected==value)return;
    impl_->selected=value;
    if(!value) {impl_->stop();impl_->replay_playing=false;}
    ++impl_->revision;
}
void Controller::set_devices(const std::vector<audio::Device>& devices) {
    impl_->devices=devices;
    auto& state=impl_->fields[index(Field::matrix_device)];
    const auto selected=state.selected;
    state.options.clear();
    state.options.push_back({"","System default"});
    for(const auto& device:devices)state.options.push_back({device.id,device.description});
    const auto found=std::find_if(state.options.begin(),state.options.end(),[&](const auto& option){return option.id==selected;});
    state.selected=found==state.options.end()?std::string{}:selected;
}
void Controller::poll() {
    if(impl_->worker.joinable()&&impl_->worker.get_stop_token().stop_requested())impl_->stop();
    std::lock_guard lock(impl_->mutex);
    if(impl_->pending_radio_report) {
        impl_->fields[index(Field::matrix_radio_readout)].text=radio_report_text(
            impl_->pending_radio_report->power,impl_->pending_radio_report->report);
        impl_->pending_radio_report.reset();
        ++impl_->revision;
    }
    for(auto& update:impl_->pending) {
        impl_->processing=update.processing;
        if(impl_->simulation_run)
            impl_->computed_search_observation=update.processing.acquisition_observation;
        else {
            impl_->waterfall.set_search_observation(update.processing.acquisition_observation);
            ++impl_->bitmap_revision;
        }
        for(auto& receipt:update.receipts) {
            auto immutable=std::make_shared<const datapump::matrix::Receipt>(std::move(receipt));
            if(impl_->simulation_run)impl_->computed_receipts.push_back(std::move(immutable));
            else {
                impl_->waterfall.push(immutable);
                impl_->accept_receipt(*immutable);
                ++impl_->bitmap_revision;
            }
        }
        if(impl_->computed_receipts.size()>512)
            impl_->computed_receipts.erase(impl_->computed_receipts.begin(),impl_->computed_receipts.begin()+
                static_cast<std::ptrdiff_t>(impl_->computed_receipts.size()-512));
    }
    impl_->pending.clear();
    if(!impl_->terminal_status.empty()) {
        const auto terminal=std::move(impl_->terminal_status);
        if(impl_->preview_run&&terminal.starts_with("Expected TX preview generated")) {
            impl_->fields[index(Field::matrix_status)].text=terminal;
            impl_->preview_run=false;
        } else if(impl_->preview_run) {
            impl_->fields[index(Field::matrix_status)].text="TX preview failed: "+terminal;
            impl_->preview_run=false;
        } else if(impl_->simulation_run&&terminal=="Matrix operation completed") {
            if(!impl_->computed_receipts.empty())
                impl_->fields[index(Field::matrix_status)].text="Simulation computation ended; paced replay pending";
            else
                impl_->fields[index(Field::matrix_status)].text="Simulation completed without scored receiver receipts";
        } else if(impl_->simulation_run&&terminal=="Cancelled")
            impl_->fields[index(Field::matrix_status)].text="Simulation cancelled; message completion not inferred";
        else if(impl_->simulation_run)
            impl_->fields[index(Field::matrix_status)].text="Simulation failed: "+terminal;
        else if(terminal=="Transmission completed")
            impl_->fields[index(Field::matrix_status)].text="Transmission completed";
        else if(impl_->fields[index(Field::matrix_status)].text.starts_with("Transmitting"))
            impl_->fields[index(Field::matrix_status)].text=terminal=="Cancelled"?
                "Transmission cancelled":"Transmission failed: "+terminal;
        else if(terminal=="Matrix operation completed")
            impl_->fields[index(Field::matrix_status)].text=impl_->completed_messages?
                "Capture ended after scored Matrix message completion":"Capture ended without Matrix message completion";
        else if(terminal=="Cancelled")
            impl_->fields[index(Field::matrix_status)].text="Capture cancelled; message completion not inferred";
        else
            impl_->fields[index(Field::matrix_status)].text="Capture ended without completion: "+terminal;
        impl_->terminal_status.clear();
        if(impl_->simulation_run&&terminal=="Matrix operation completed"&&!impl_->computed_receipts.empty()) {
            impl_->simulation_ready=true;
            impl_->replay_start_seconds=impl_->computed_receipts.front()->scored_through/
                static_cast<double>(datapump::matrix::sample_rate);
            impl_->replay_duration_seconds=std::max(0.,impl_->computed_receipts.back()->scored_through/
                static_cast<double>(datapump::matrix::sample_rate)-impl_->replay_start_seconds);
            impl_->start_playback(true);
            impl_->fields[index(Field::matrix_status)].text="Simulation replay playing";
        }
        if(impl_->simulation_run&&impl_->computed_receipts.empty()) {
            impl_->waterfall.set_search_observation(impl_->computed_search_observation);
            ++impl_->bitmap_revision;
        }
        ++impl_->revision;
    }
    if(impl_->replay_playing) {
        const auto now=Impl::ReplayClock::now();
        impl_->replay_position_seconds+=std::chrono::duration<double>(now-impl_->replay_tick).count()*impl_->playback_rate();
        impl_->replay_tick=now;
        while(impl_->replay_index<impl_->computed_receipts.size()&&
              impl_->computed_receipts[impl_->replay_index]->scored_through/
                    static_cast<double>(datapump::matrix::sample_rate)<=impl_->replay_start_seconds+impl_->replay_position_seconds) {
            const auto& receipt=impl_->computed_receipts[impl_->replay_index++];
            impl_->waterfall.push(receipt);
            impl_->accept_receipt(*receipt);
            ++impl_->bitmap_revision;
        }
        if(impl_->replay_position_seconds>=impl_->replay_duration_seconds) {
            impl_->replay_playing=false;
            if(impl_->simulation_run)
                impl_->fields[index(Field::matrix_status)].text=impl_->completed_messages?
                    "Simulation replay ended after scored Matrix message completion":"Simulation replay ended without Matrix message completion";
        }
    }
    impl_->refresh_processing();
    if(impl_->refresh_decision())++impl_->revision;
}
void Controller::close() {
    if(!impl_||impl_->closing)return;
    impl_->closing=true;
    impl_->stop();
}
bool Controller::ready_to_close() const { return !impl_->running; }
bool Controller::active() const { return impl_->running; }
ui::SimulationStartup Controller::simulation_startup() const {
    if(impl_->running)return {};
    return {true,{}};
}
void Controller::edit(Field field,std::string value) {
    if(!owns(field))return;
    auto& state=impl_->fields[index(field)];
    if(state.text==value)return;
    state.text=std::move(value);++impl_->revision;
    if(field==Field::matrix_shift)impl_->update_helper_fields();
}
void Controller::select(Field field,std::string value) {
    if(!owns(field))return;
    auto& state=impl_->fields[index(field)];
    const auto found=std::find_if(state.options.begin(),state.options.end(),[&](const auto& option){return option.id==value&&option.enabled;});
    if(found==state.options.end()||state.selected==value)return;
    const auto previous=state.selected;
    state.selected=std::move(value);
    if(field==Field::matrix_radio_mode)impl_->update_radio_fields();
    if(field==Field::matrix_helper_tx||field==Field::matrix_helper_live_tx||field==Field::matrix_helper_aux_mode||field==Field::matrix_source||
       field==Field::matrix_position_pool)impl_->update_helper_fields();
    const auto convert_radio_unit=[&](Field unit_field,Field value_field,bool allow_zero) {
        if(field!=unit_field)return;
        const auto watts=unit_value_to_watts(impl_->fields[index(value_field)].text,previous,allow_zero);
        if(watts)impl_->fields[index(value_field)].text=watts_to_unit(*watts,state.selected);
    };
    convert_radio_unit(Field::matrix_radio_fsk_unit,Field::matrix_radio_fsk,false);
    convert_radio_unit(Field::matrix_radio_cover_unit,Field::matrix_radio_cover,true);
    convert_radio_unit(Field::matrix_radio_reference_unit,Field::matrix_radio_reference,false);
    if(field==Field::matrix_channel) {
        auto& delay=impl_->fields[index(Field::matrix_delay)].text;
        auto& spread=impl_->fields[index(Field::matrix_spread)].text;
        if(state.selected=="flat"&&previous!="flat") {
            impl_->nonflat_delay=delay=="0"?impl_->nonflat_delay:delay;
            impl_->nonflat_spread=spread=="0"?impl_->nonflat_spread:spread;
            delay="0";
            spread="0";
        } else if(previous=="flat"&&state.selected!="flat") {
            // Preserve named non-flat channel settings when returning from the
            // Flat preset, which has no excess delay or Doppler spread.
            delay=impl_->nonflat_delay;
            spread=impl_->nonflat_spread;
        }
    }
    if(field==Field::matrix_view)impl_->waterfall.set_view(state.selected=="fft"?WaterfallView::fft_power:
        state.selected=="evidence"?WaterfallView::evidence:WaterfallView::detector);
    else if(field==Field::matrix_track)impl_->waterfall.set_track(state.selected=="energy"?WaterfallTrack::per_tone_maximum:
        state.selected=="coherent"?WaterfallTrack::coherent_maximum:WaterfallTrack::automatic);
    else if(field==Field::matrix_phase)impl_->waterfall.set_phase(state.selected=="raw"?WaterfallPhase::raw:WaterfallPhase::corrected);
    else if(field==Field::matrix_history) {
        try { impl_->waterfall.select_row(std::stoul(state.selected)); }
        catch(const std::exception&) { return; }
    }
    if(field==Field::matrix_view||field==Field::matrix_track||field==Field::matrix_phase||field==Field::matrix_history)
        ++impl_->bitmap_revision;
    if(field==Field::matrix_track||field==Field::matrix_phase||field==Field::matrix_history)
        impl_->refresh_decision();
    ++impl_->revision;
}
void Controller::toggle(Field field,bool value) {
    if(field!=Field::matrix_history)return;
    impl_->waterfall.set_follow(value);
    ++impl_->bitmap_revision;
    impl_->refresh_decision();
    ++impl_->revision;
}
void Controller::activate(Command command) {
    if(command==Command::matrix_cancel) { impl_->stop();++impl_->revision;return; }
    if(command==Command::matrix_play) {impl_->start_playback(false);++impl_->revision;return;}
    if(command==Command::matrix_pause) {
        if(impl_->replay_playing) {
            const auto now=Impl::ReplayClock::now();
            impl_->replay_position_seconds+=std::chrono::duration<double>(now-impl_->replay_tick).count()*impl_->playback_rate();
            impl_->replay_playing=false;
            impl_->fields[index(Field::matrix_status)].text="Simulation replay paused";
        }
        ++impl_->revision;return;
    }
    if(command==Command::matrix_replay) {impl_->start_playback(true);++impl_->revision;return;}
    if(command==Command::matrix_follow) {
        impl_->waterfall.set_follow(true);
        ++impl_->bitmap_revision;
        impl_->refresh_decision();
        ++impl_->revision;return;
    }
    if(command==Command::matrix_previous||command==Command::matrix_next) {
        const auto current=impl_->waterfall.selected_row();
        impl_->waterfall.set_follow(false);
        impl_->waterfall.select_row(command==Command::matrix_previous?current+1:(current?current-1:0));
        ++impl_->bitmap_revision;
        impl_->refresh_decision();
        ++impl_->revision;return;
    }
    if(command!=Command::matrix_start&&command!=Command::matrix_transmit&&command!=Command::matrix_preview)return;
    if(impl_->running||!impl_->selected)return;
    impl_->stop();
    datapump::matrix::Profile profile;
    try {
        profile=impl_->profile();
        profile.validate();
    } catch(const std::exception& error) {
        impl_->fields[index(Field::matrix_status)].text=error.what();++impl_->revision;return;
    }
    impl_->waterfall.set_position_range(profile.position_begin(),profile.position_count());
    datapump::matrix::Search search;
    const auto& ordinal_text=impl_->fields[index(Field::matrix_ordinal)].text;
    const auto ordinal_parse=std::from_chars(ordinal_text.data(),ordinal_text.data()+ordinal_text.size(),search.first_ordinal);
    if(ordinal_parse.ec!=std::errc{}||ordinal_parse.ptr!=ordinal_text.data()+ordinal_text.size()) {
        impl_->fields[index(Field::matrix_status)].text="First ordinal must be a nonnegative integer";
        ++impl_->revision;return;
    }
    const auto route=impl_->fields[index(Field::matrix_compute)].selected;
    search.compute=route=="gpu"?datapump::matrix::Compute::gpu:
        route=="cpu"?datapump::matrix::Compute::cpu:datapump::matrix::Compute::automatic;
    const auto source=impl_->fields[index(Field::matrix_source)].selected;
    const bool preview=command==Command::matrix_preview;
    if(impl_->simulation_only&&source=="live"&&!preview) {
        impl_->fields[index(Field::matrix_status)].text="Live audio is unavailable in simulation-only mode";
        ++impl_->revision;return;
    }
    if(!preview) {
        search.helper_assistance=impl_->fields[index(source=="simulation"?
            Field::matrix_helper_sim_assist:Field::matrix_helper_live_assist)].selected=="on";
        if(search.helper_assistance&&
           (profile.position_pool!=datapump::matrix::PositionPool::hf_guarded_128||profile.nominal_shift_hz!=0)) {
            impl_->fields[index(Field::matrix_status)].text=
                "Matrix Helper receiver assistance requires the guarded HF pool and zero nominal shift";
            ++impl_->revision;return;
        }
    }
    const bool aligned=source=="simulation"&&impl_->fields[index(Field::matrix_start_mode)].selected=="aligned";
    search.configured_start=aligned;
    if(aligned)search.ordinal_count=1;
    if(source=="simulation"&&!preview) {
        try {
            search.carrier_radius_hz=static_cast<float>(std::stod(
                impl_->fields[index(Field::matrix_carrier_radius)].text));
        } catch(const std::exception&) {
            impl_->fields[index(Field::matrix_status)].text="Carrier search radius must be numeric";
            ++impl_->revision;return;
        }
        search.fine_phase_search=impl_->fields[index(Field::matrix_search_kind)].selected=="fine";
        if(!std::isfinite(search.carrier_radius_hz)||search.carrier_radius_hz<0||search.carrier_radius_hz>31.25f) {
            impl_->fields[index(Field::matrix_status)].text="Carrier search radius must be from 0 through 31.25 Hz";
            ++impl_->revision;return;
        }
        if(search.fine_phase_search&&profile.cells_per_tone!=1) {
            impl_->fields[index(Field::matrix_status)].text="Fine phase acquire currently supports one-cell tone geometry only";
            ++impl_->revision;return;
        }
        try {
            const auto& aperture=impl_->fields[index(Field::matrix_energy_aperture)].text;
            const auto parsed=std::from_chars(aperture.data(),aperture.data()+aperture.size(),search.spread_bins);
            if(parsed.ec!=std::errc{}||parsed.ptr!=aperture.data()+aperture.size()||search.spread_bins<1||search.spread_bins>16) {
                impl_->fields[index(Field::matrix_status)].text="Energy aperture must be from 1 through 16 bins per side";
                ++impl_->revision;return;
            }
        } catch(const std::exception&) {
            impl_->fields[index(Field::matrix_status)].text="Energy aperture must be an integer from 1 through 16";
            ++impl_->revision;return;
        }
        if(search.fine_phase_search) {
            double window_ms=0;
            try {window_ms=std::stod(impl_->fields[index(Field::matrix_start_window)].text);}
            catch(const std::exception&) {
                impl_->fields[index(Field::matrix_status)].text="Start search window must be numeric";
                ++impl_->revision;return;
            }
            if(!std::isfinite(window_ms)||window_ms<0||window_ms>20000) {
                impl_->fields[index(Field::matrix_status)].text="Start search window must be from 0 through 20000 ms";
                ++impl_->revision;return;
            }
            search.acquisition_window_samples=static_cast<unsigned>(std::llround(
                window_ms*datapump::matrix::sample_rate/1000.));
        }
        try {
            search.clock_trial_ppm=static_cast<float>(std::stod(impl_->fields[index(Field::matrix_clock_trial)].text));
            search.drift_trial_hz_per_second=static_cast<float>(std::stod(impl_->fields[index(Field::matrix_drift_trial)].text));
        } catch(const std::exception&) {
            impl_->fields[index(Field::matrix_status)].text="Clock and drift trial limits must be numeric";
            ++impl_->revision;return;
        }
        if(!std::isfinite(search.clock_trial_ppm)||search.clock_trial_ppm<0||search.clock_trial_ppm>1000||
           !std::isfinite(search.drift_trial_hz_per_second)||search.drift_trial_hz_per_second<0||search.drift_trial_hz_per_second>1) {
            impl_->fields[index(Field::matrix_status)].text="Clock trial must be 0–1000 ppm and drift trial 0–1 Hz/s";
            ++impl_->revision;return;
        }
        if(aligned&&search.clock_trial_ppm>0) {
            impl_->fields[index(Field::matrix_status)].text="Clock trial search requires Blind timing, not Aligned configured-calendar mode";
            ++impl_->revision;return;
        }
        if(impl_->fields[index(Field::matrix_covariance_mode)].selected=="on") {
            try {
                search.diffuse_covariance_hz=static_cast<float>(std::stod(
                    impl_->fields[index(Field::matrix_covariance_width)].text));
                search.covariance_delay_ms=static_cast<float>(std::stod(
                    impl_->fields[index(Field::matrix_covariance_delay)].text));
            } catch(const std::exception&) {
                impl_->fields[index(Field::matrix_status)].text="Diffuse covariance width and delay must be numeric";
                ++impl_->revision;return;
            }
            if(!std::isfinite(*search.diffuse_covariance_hz)||*search.diffuse_covariance_hz<0||
               *search.diffuse_covariance_hz>100||!std::isfinite(search.covariance_delay_ms)||
               search.covariance_delay_ms<0||search.covariance_delay_ms>500) {
                impl_->fields[index(Field::matrix_status)].text="Diffuse covariance width must be 0–100 Hz and delay 0–500 ms";
                ++impl_->revision;return;
            }
        }
    }
    const auto channel=impl_->fields[index(Field::matrix_channel)].selected;
    datapump::matrix::Simulation simulation;
    simulation.channel=channel=="flat"?datapump::matrix::Channel::flat:
        channel=="two-ray"?datapump::matrix::Channel::two_ray:datapump::matrix::Channel::diffuse;
    if(source=="simulation"||preview) {
        try {
            simulation.block_en0_db=std::stod(impl_->fields[index(Field::matrix_en0)].text);
            simulation.cover_power_ratio=std::stod(impl_->fields[index(Field::matrix_cover_ratio)].text);
            if(!preview) {
                simulation.carrier_hz=std::stod(impl_->fields[index(Field::matrix_carrier)].text);
                simulation.drift_hz_per_second=std::stod(impl_->fields[index(Field::matrix_drift)].text);
                simulation.arrival_seconds=std::stod(impl_->fields[index(Field::matrix_arrival)].text);
                simulation.spread_hz=std::stod(impl_->fields[index(Field::matrix_spread)].text);
                simulation.delay_ms=std::stod(impl_->fields[index(Field::matrix_delay)].text);
                simulation.clock_ppm=std::stod(impl_->fields[index(Field::matrix_clock)].text);
            }
        } catch(const std::exception&) {
            impl_->fields[index(Field::matrix_status)].text="Simulation channel settings must be numeric";
            ++impl_->revision;return;
        }
        const auto& seed_text=impl_->fields[index(Field::matrix_seed)].text;
        const auto seed_parse=std::from_chars(seed_text.data(),seed_text.data()+seed_text.size(),simulation.seed);
        if(!preview&&(seed_parse.ec!=std::errc{}||seed_parse.ptr!=seed_text.data()+seed_text.size())) {
            impl_->fields[index(Field::matrix_status)].text="Simulation seed must be a nonnegative integer";
            ++impl_->revision;return;
        }
        if(!preview&&channel=="flat"&&(simulation.delay_ms!=0||simulation.spread_hz!=0)) {
            impl_->fields[index(Field::matrix_status)].text="Flat channel requires 0 ms excess delay and 0 Hz Doppler width";
            ++impl_->revision;return;
        }
        if(!preview&&aligned&&(simulation.arrival_seconds!=0||simulation.carrier_hz!=0||
                     simulation.drift_hz_per_second!=0||simulation.clock_ppm!=0)) {
            impl_->fields[index(Field::matrix_status)].text=
                "Aligned configured-calendar mode requires zero arrival, carrier, drift, and clock errors";
            ++impl_->revision;return;
        }
        if(!std::isfinite(simulation.cover_power_ratio)||simulation.cover_power_ratio<0||simulation.cover_power_ratio>16) {
            impl_->fields[index(Field::matrix_status)].text=
                "Simulation cover power ratio must be from 0 through 16 (linear); 0 is Off";
            ++impl_->revision;return;
        }
        if(impl_->fields[index(Field::matrix_helper_tx)].selected=="on") {
            if(profile.position_pool!=datapump::matrix::PositionPool::hf_guarded_128||
               profile.nominal_shift_hz!=0||profile.hopping) {
                impl_->fields[index(Field::matrix_status)].text=
                    "Experimental Helper transmission requires the unshifted, non-hopping guarded pool";
                ++impl_->revision;return;
            }
            try {
                datapump::matrix::HelperTransmit helper;
                helper.lead_seconds=std::stod(impl_->fields[index(Field::matrix_helper_lead)].text);
                helper.tail_seconds=std::stod(impl_->fields[index(Field::matrix_helper_tail)].text);
                helper.high_pilot_to_data_db=std::stod(impl_->fields[index(Field::matrix_helper_high_db)].text);
                if(impl_->fields[index(Field::matrix_helper_aux_mode)].selected=="on")
                    helper.auxiliary_to_data_db=std::stod(impl_->fields[index(Field::matrix_helper_aux_db)].text);
                else helper.auxiliary_to_data_db.reset();
                helper.validate();
                if(!preview&&aligned&&helper.lead_seconds!=0)
                    throw std::invalid_argument("Aligned configured-calendar mode requires zero Helper lead");
                simulation.helper=helper;
            } catch(const std::exception& error) {
                impl_->fields[index(Field::matrix_status)].text=std::string("Invalid Matrix Helper settings: ")+error.what();
                ++impl_->revision;return;
            }
        }
    }
    unsigned payload_value=0;
    if(source=="simulation"||command==Command::matrix_transmit||command==Command::matrix_preview) {
        const auto& payload_text=impl_->fields[index(Field::matrix_payload)].text;
        const auto payload_parse=std::from_chars(payload_text.data(),payload_text.data()+payload_text.size(),payload_value);
        if(payload_parse.ec!=std::errc{}||payload_parse.ptr!=payload_text.data()+payload_text.size()||payload_value>1023) {
            impl_->fields[index(Field::matrix_status)].text="Enter a ten-bit integer from 0 through 1023";
            ++impl_->revision;return;
        }
    }
    const auto payload=static_cast<std::uint16_t>(payload_value);
    std::optional<datapump::matrix::RadioPower> radio_power;
    const bool live_helper_selected=impl_->fields[index(Field::matrix_helper_live_tx)].selected=="on";
    if(command==Command::matrix_transmit&&source=="live"&&live_helper_selected) {
        if(impl_->fields[index(Field::matrix_radio_mode)].selected!="calibrated") {
            impl_->fields[index(Field::matrix_status)].text=
                "Live Helper transmission requires Radio calibration On; the existing amplitude path cannot transmit Helper";
            ++impl_->revision;return;
        }
        if(profile.position_pool!=datapump::matrix::PositionPool::hf_guarded_128||profile.nominal_shift_hz!=0) {
            impl_->fields[index(Field::matrix_status)].text=
                "Live Helper transmission requires the HF guarded pool and zero nominal shift";
            ++impl_->revision;return;
        }
    }
    if(command==Command::matrix_transmit&&source=="live"&&
       impl_->fields[index(Field::matrix_radio_mode)].selected=="calibrated") {
        const auto fsk=unit_value_to_watts(impl_->fields[index(Field::matrix_radio_fsk)].text,
            impl_->fields[index(Field::matrix_radio_fsk_unit)].selected,false);
        const auto cover=unit_value_to_watts(impl_->fields[index(Field::matrix_radio_cover)].text,
            impl_->fields[index(Field::matrix_radio_cover_unit)].selected,true);
        const auto reference=unit_value_to_watts(impl_->fields[index(Field::matrix_radio_reference)].text,
            impl_->fields[index(Field::matrix_radio_reference_unit)].selected,false);
        if(!fsk||!cover||!reference||!std::isfinite(*fsk)||!std::isfinite(*cover)||
           !std::isfinite(*reference)||*fsk<=0||*cover<0||*reference<=0) {
            impl_->fields[index(Field::matrix_radio_readout)].text=
                "Enter positive FSK power and radio PEP reference, and nonnegative cover power in W, mW, or dBm.";
            impl_->fields[index(Field::matrix_status)].text="Radio calibration inputs are invalid";
            ++impl_->revision;return;
        }
        datapump::matrix::RadioPower power{*fsk,*cover,*reference};
        if(live_helper_selected) {
            try {
                datapump::matrix::HelperTransmit helper;
                helper.lead_seconds=std::stod(impl_->fields[index(Field::matrix_helper_lead)].text);
                helper.tail_seconds=std::stod(impl_->fields[index(Field::matrix_helper_tail)].text);
                helper.high_pilot_to_data_db=std::stod(impl_->fields[index(Field::matrix_helper_high_db)].text);
                if(impl_->fields[index(Field::matrix_helper_aux_mode)].selected=="on")
                    helper.auxiliary_to_data_db=std::stod(impl_->fields[index(Field::matrix_helper_aux_db)].text);
                else helper.auxiliary_to_data_db.reset();
                helper.validate();
                power.helper=helper;
                power.helper_stray_limit_db=std::stod(impl_->fields[index(Field::matrix_helper_stray_limit)].text);
                if(!std::isfinite(power.helper_stray_limit_db))throw std::invalid_argument("stray limit must be finite");
            } catch(const std::exception& error) {
                impl_->fields[index(Field::matrix_radio_readout)].text=
                    std::string("Invalid Live Helper calibration settings: ")+error.what();
                impl_->fields[index(Field::matrix_status)].text="Live Helper settings are invalid";
                ++impl_->revision;return;
            }
        }
        radio_power=std::move(power);
    }
    auto words=std::vector<std::uint16_t>{};
    if(source=="simulation"&&!preview) {
        std::stringstream parse(impl_->fields[index(Field::matrix_words)].text);
        std::string part;
        while(std::getline(parse,part,',')) {
            while(!part.empty()&&std::isspace(static_cast<unsigned char>(part.front())))part.erase(part.begin());
            while(!part.empty()&&std::isspace(static_cast<unsigned char>(part.back())))part.pop_back();
            unsigned value=0;
            const auto result=std::from_chars(part.data(),part.data()+part.size(),value);
            if(result.ec!=std::errc{}||result.ptr!=part.data()+part.size()||value>1023) {
                impl_->error="Simulation words must be comma-separated integers from 0 through 1023";
                impl_->fields[index(Field::matrix_status)].text=impl_->error;++impl_->revision;return;
            }
            words.push_back(static_cast<std::uint16_t>(value));
        }
        if(words.empty())words.push_back(payload);
    }
    const auto device=impl_->fields[index(Field::matrix_device)].selected;
    if(source=="live"&&command==Command::matrix_start) {
        if(!impl_->acquire_audio||!impl_->acquire_audio()) {
            impl_->fields[index(Field::matrix_status)].text="The audio device is busy";++impl_->revision;return;
        }
    }
    if(command==Command::matrix_transmit) {
        if(source=="simulation") {
            impl_->fields[index(Field::matrix_status)].text="Transmit is available in Live audio mode";
            ++impl_->revision;return;
        }
        if(!impl_->acquire_audio||!impl_->acquire_audio()) {
            impl_->fields[index(Field::matrix_status)].text="The audio device is busy";++impl_->revision;return;
        }
    }
    std::optional<datapump::Crypto> key=impl_->selected_key?impl_->selected_key():std::nullopt;
    if(!key) {
        impl_->fields[index(Field::matrix_status)].text="Select a loaded waveform key before starting Matrix";
        ++impl_->revision;return;
    }
    impl_->running=true;impl_->error.clear();
    impl_->preview_run=command==Command::matrix_preview;
    impl_->terminal_status.clear();
    if(command!=Command::matrix_preview) {
        impl_->simulation_ready=false;
        impl_->simulation_run=source=="simulation"&&command==Command::matrix_start;
        impl_->replay_playing=false;
        impl_->replay_index=0;
        impl_->replay_position_seconds=0;
        impl_->replay_duration_seconds=0;
        impl_->replay_start_seconds=0;
        impl_->computed_receipts.clear();
        impl_->computed_search_observation.reset();
        impl_->result_lines.clear();
        impl_->open_message_ordinal.reset();
        impl_->completed_messages=0;
        impl_->pending.clear();
        impl_->terminal_status.clear();
        impl_->fields[index(Field::matrix_results)].text="No recovered words or completion receipts";
        impl_->waterfall.clear();
        ++impl_->bitmap_revision;
        impl_->refresh_decision();
    }
    impl_->fields[index(Field::matrix_status)].text=command==Command::matrix_transmit?
        "Transmitting configured ten-bit word":command==Command::matrix_preview?
        "Generating expected emitted TX composite preview":source=="simulation"?
        "Matrix simulation running":"Matrix receiver listening";
    if(command==Command::matrix_transmit&&radio_power)
        impl_->fields[index(Field::matrix_radio_readout)].text="Generating Helper-off calibrated composite and transmitting…";
    impl_->worker=datapump::execution::Task([state=impl_.get(),profile,search,source,simulation,words,payload,device,command,
        radio_power,key=std::move(*key)](std::stop_token stop) mutable {
        datapump::matrix::RadioDriveReport radio_report;
        if(radio_power)radio_report.calibrated_pep_watts=radio_power->calibrated_pep_watts;
        try {
            if(command==Command::matrix_preview) {
                datapump::matrix::TransmitPreviewOptions options;
                options.cover_ratio=simulation.cover_power_ratio;
                options.helper=simulation.helper;
                options.block_en0_db=simulation.block_en0_db;
                auto preview=std::make_shared<const datapump::matrix::TransmitPreview>(
                    datapump::matrix::preview_transmission(profile,key,search.first_ordinal,payload,options,stop));
                std::lock_guard lock(state->mutex);
                state->waterfall.set_transmit_preview(std::move(preview));
                ++state->bitmap_revision;
            } else if(command==Command::matrix_transmit) {
                if(radio_power) {
                    datapump::matrix::transmit(profile,key,search.first_ordinal,payload,device,*radio_power,radio_report,stop);
                    std::lock_guard lock(state->mutex);
                    state->pending_radio_report=Impl::PendingRadioReport{*radio_power,radio_report};
                } else {
                    datapump::matrix::transmit(profile,key,search.first_ordinal,payload,device,.7f,stop);
                }
            } else if(source=="simulation") {
                datapump::matrix::simulate(profile,key,search,words,simulation,[state](datapump::matrix::SessionUpdate update) {
                    std::lock_guard lock(state->mutex);
                    enqueue_update(state->pending,std::move(update));
                },stop);
            } else {
                datapump::matrix::listen(profile,key,search,device,[state](datapump::matrix::SessionUpdate update) {
                    std::lock_guard lock(state->mutex);
                    enqueue_update(state->pending,std::move(update));
                },{},stop);
            }
            std::lock_guard lock(state->mutex);
            state->terminal_status=stop.stop_requested()?"Cancelled":
                command==Command::matrix_transmit?"Transmission completed":
                command==Command::matrix_preview?"Expected TX preview generated · no propagation or receiver decision":"Matrix operation completed";
        } catch(const std::exception& error) {
            std::lock_guard lock(state->mutex);
            if(radio_power) {
                if(radio_report.status.empty())radio_report.status=error.what();
                state->pending_radio_report=Impl::PendingRadioReport{*radio_power,std::move(radio_report)};
            }
            state->terminal_status=error.what();
        }
        std::lock_guard lock(state->mutex);
        state->running.store(false);
    });
    ++impl_->revision;
}
bool Controller::enabled(Command command) const {
    if(command==Command::matrix_cancel)return impl_->running;
    if(command==Command::matrix_start)return !impl_->running;
    if(command==Command::matrix_transmit)
        return !impl_->running&&!impl_->simulation_only&&
            impl_->fields[index(Field::matrix_source)].selected=="live";
    if(command==Command::matrix_preview)return !impl_->running;
    if(command==Command::matrix_play)return impl_->simulation_ready&&!impl_->replay_playing;
    if(command==Command::matrix_pause)return impl_->replay_playing;
    if(command==Command::matrix_replay)return impl_->simulation_ready;
    return command==Command::matrix_follow||command==Command::matrix_previous||command==Command::matrix_next;
}
std::string Controller::command_label(Command command) const {
    if(command==Command::matrix_start)
        return impl_->fields[index(Field::matrix_source)].selected=="simulation"?"Run simulation":"Start receiving";
    if(command==Command::matrix_cancel&&!impl_->running)return {};
    if(command==Command::matrix_play)return impl_->replay_playing?"Playing…":"Play";
    if(command==Command::matrix_pause)return impl_->replay_playing?"Pause":"Paused";
    return {};
}
const FieldState& Controller::field(Field field) const {
    static const FieldState empty;
    if(!owns(field))return empty;
    return impl_->fields[index(field)];
}
void Controller::report_error(std::string error) {
    impl_->error=error;impl_->fields[index(Field::matrix_status)].text=std::move(error);++impl_->revision;
}
std::uint64_t Controller::revision() const {return impl_->revision;}
BitmapSource Controller::bitmap(Bitmap bitmap) const {
    if(bitmap==Bitmap::matrix_waterfall)return impl_->waterfall.source();
    if(bitmap==Bitmap::matrix_detector_phase)return impl_->waterfall.phase_source();
    if(bitmap==Bitmap::matrix_tx_preview)return impl_->waterfall.transmit_preview_source();
    if(bitmap==Bitmap::matrix_scope)return impl_->waterfall.scope_source();
    if(bitmap==Bitmap::matrix_search_observation)return impl_->waterfall.search_observation_source();
    return {};
}
std::uint64_t Controller::bitmap_revision(Bitmap bitmap) const {
    return bitmap==Bitmap::matrix_waterfall||bitmap==Bitmap::matrix_scope||
        bitmap==Bitmap::matrix_search_observation||bitmap==Bitmap::matrix_tx_preview||
        bitmap==Bitmap::matrix_detector_phase?impl_->bitmap_revision:0;
}
std::string Controller::bitmap_caption(Bitmap bitmap,unsigned) const {
    if(bitmap==Bitmap::matrix_waterfall)return impl_->waterfall.inspector_text();
    if(bitmap==Bitmap::matrix_detector_phase)return impl_->waterfall.phase_caption();
    if(bitmap==Bitmap::matrix_tx_preview)return impl_->waterfall.transmit_preview_caption();
    if(bitmap==Bitmap::matrix_scope)return impl_->waterfall.scope_caption();
    if(bitmap==Bitmap::matrix_search_observation)return impl_->waterfall.search_observation_caption();
    return {};
}
std::string Controller::bitmap_title(Bitmap bitmap) const {
    if(bitmap==Bitmap::matrix_waterfall)return "Detector waterfall";
    if(bitmap==Bitmap::matrix_detector_phase)
        return impl_->fields[index(Field::matrix_phase)].selected=="raw"?"Raw tone phase":"Corrected tone phase";
    if(bitmap==Bitmap::matrix_tx_preview)return "Expected emitted composite · TX preview only";
    if(bitmap==Bitmap::matrix_scope)return "Observed IQ trace";
    if(bitmap==Bitmap::matrix_search_observation)return "Raw acquisition observation";
    return {};
}
}
