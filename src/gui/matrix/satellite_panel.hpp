#pragma once
#include "datapump/satellite/prediction_review.hpp"
#include "../ui_contract.hpp"
#include "../scan_station.hpp"
#include "../satellite_timeline.hpp"
#include "../satellite_scale.hpp"
#include "ic7100_hardware.hpp"
#include "satellite_acquisition.hpp"
#include "satellite_map.hpp"
#include "satellite_transfer.hpp"
#include "datapump/capture_observer.hpp"
#include "datapump/receive_tuning.hpp"
#include "datapump/satellite/beacon_track.hpp"
#include "datapump/satellite/passive.hpp"
#include "datapump/satellite/simulation.hpp"
#include "datapump/satellite/storage.hpp"
#include "../virtual_pass.hpp"
#include <atomic>
#include <memory>
#include <deque>
#include <functional>
#include <chrono>
#include <mutex>
#include <tuple>
#if !defined(__EMSCRIPTEN__) && !defined(DATAPUMP_EXECUTION_FIBERS)
#include <future>
#endif

namespace datapump::gui {class SatelliteClockEvidence;}
namespace datapump::gui::matrix_ui {
// Station-local schedule line for a composed train. UTC follows the
// selected live or simulation clock, independently of the map cursor.
std::string satellite_tx_plan_text(const SatelliteTransfer&,satellite::Site,double utc);
// Receive-only end of the current LEO pass, after the geometric setting
// crossing, its independently bounded timing uncertainty and receive tails.
std::optional<double> matrix_receive_pass_end(const satellite::Orbit&,satellite::Site,
    double utc,unsigned radius_miles,satellite::Adjustment={});

// One owner on the application thread. Capture sees the passive tap and
// the monitor's independently synchronized receive-dial history.
// Defer filesystem access, propagation and worker creation until first use.
class SatellitePanel {
public:
    explicit SatellitePanel(std::span<ui::FieldState> fields,SatelliteHardware hardware={});
    void exchange(std::shared_ptr<satellite::ObservationExchange> models) {
        models_=std::move(models);
        passive_.exchange(models_);
    }
    void predictions_page(bool);
    void survey_sources(satellite::SurveySources sources) {passive_.sources(sources);}
    satellite::PredictionDraft prediction_draft() {
        if(!initialized_||!baseline_valid_)return {.blocked=true};
        return {&predictions_,&prediction_baseline_,site_chosen_.value_or(std::chrono::steady_clock::time_point{})};
    }
    void set_automatic_file_saving(bool enabled);
    using ReceiverShift=MatrixReceiveReference::ReceiverShift;
    void set_receiver_shift(ReceiverShift fn) {receiver_shift_=std::move(fn);}
    bool select(ui::Field,std::string_view);
    std::optional<std::size_t> scale_index() const;
    double scale_hz() const;
    double scale_uplink_hz() const;
    std::optional<MatrixScaleSearch> scale_forecast(std::size_t index) const;
    ScaleWindows scale_windows() const;
    bool tune_scale(const ScalePoint&);
    // The planned radio dial includes Doppler, possible IF conversion and
    // the audio offset. It is not an independent readback from the radio.
    double radio_dial() const {return transmitting_watts_&&rx_dial_?tx_dial_:rx_dial_;}
    // Interim listening can be on another relay than the reserved pass.
    std::optional<std::size_t> radio_index() const {return radio_dial()>0?active_:std::nullopt;}
    void filter_places(std::string text);
    void edit_position(ui::Field,std::string text);
    void edit_reception(ui::Field,std::string text);
    bool picking_rx() const {return picking_rx_;}
    void dismiss_map();
    bool picking_tx() const {return picking_tx_;}
    bool can_pick_tx() const {return !transfer_&&!transmitting_watts_&&!rx_draft_;}
    bool placement_pending() const {return picking_rx_||picking_tx_||rx_draft_;}
    bool activate(ui::Command);
    void import(std::string_view);
    void error(std::string message);
    static bool view_control(ui::Field f) {
        return f==ui::Field::satellite_projection||f==ui::Field::satellite_rotation;
    }
    bool finish_rotation() {
        if(!view_.finish_rotation())return false;
        ++revision_;
        return true;
    }
    bool drag(unsigned x,unsigned y,unsigned w,unsigned h,std::uint64_t revision,bool motion,bool expanded);
    void click(unsigned x,unsigned y,unsigned width,unsigned height,std::uint64_t revision,bool right,bool expanded=false);
    // Returns true on a new presentation snapshot or tuning decision.
    bool poll(double utc,bool visible,bool live,bool transmitting,
              std::optional<double> matrix_radius_hz={},double receiving_word_seconds=0,
              const matrix::Profile* applied_profile=nullptr,bool completing_rx=false);
    audio::ReceiveTuning matrix_tuning();
    void matrix_data(double utc,std::uint64_t generation);
    bool receiving_pass_tail(double utc) const;
    void stop();
    // A single owner chooses the serial and PCM endpoints as a pair.
    // A changed pair requires a new input stream and a new CI-V session.
    bool refresh_usb(bool direct);
    bool usb_current() const;
    bool transmit_ready(double applied_watts) const;
    const std::string& notice() const {return notice_;}
    const std::optional<Ic7100Usb>& usb() const {return usb_;}
    void source_changed();
    void set_satellite_clock(SatelliteClockEvidence* p){
        clock_evidence_=p;
        if(!p)capture_correction_->store(0,std::memory_order_relaxed);
    }
    void set_ft_intensive(bool enabled);
    bool simulated_survey() const {return simulation_!=nullptr;}
    std::shared_ptr<satellite::Monitor> survey_monitor();
    audio::CaptureMonitor stream() const {return tap_.stream();}
    BitmapSource map(bool expanded=false) const;
    std::string map_caption() const;
    bool seek(int position,bool dragging);
    const std::string& link_summary() const {return link_summary_;}
    std::optional<double> path_loss() const {return path_loss_;}
    std::optional<double> effective_watts() const {return watts_;}
    std::optional<std::string> calibration_context(bool require_verified=true) const;
    void retain_if_pep(bool confirmed);
    bool transmit_configured(double applied_watts) const;
    bool begin_transmit(double applied_watts,const matrix::Profile& profile={},
                        std::shared_ptr<satellite::TransmitMeterLog> meters={});
    bool radio_transmission() const {return transmitting_watts_.has_value();}
    bool automatic_ptt(bool noise=false) const;
    matrix::TransmitPower transmit_power(bool noise=false,bool allow_drive=false);
    void update_transmit_power(double utc);
    std::string end_transmit(Ic7100TransmitSnapshot* snapshot=nullptr);
    void tx_log_notice(std::string text) {tx_log_notice_=std::move(text);dirty_=true;}
    std::optional<double> cn0() const {return cn0_;}
    std::optional<std::pair<double,double>> virtual_link_budget() const {
        if(!cn0_||!link_margin_||!std::isfinite(*cn0_)||!std::isfinite(*link_margin_))return {};
        return std::pair{*cn0_,*link_margin_};
    }
    const std::string& tracking_error() const {return link_error_;}
    bool queue_transfer(std::size_t words,std::optional<unsigned> repeats={});
    bool geo_only() const;
    // The virtual radio uses the same Self as tracking, even before an
    // explicit edit creates a station choice to share with other modems.
    std::optional<satellite::Site> radio_site() const {return predictions_.site;}
    std::optional<ScanStation> scan_station() const {
        if(!site_chosen_||!predictions_.site)return {};
        return ScanStation{*predictions_.site,predictions_.radius_miles,*site_chosen_};
    }
    StationDestination station_destination() const {
        return {reception_?std::optional<satellite::Site>{reception_->center}:std::nullopt,
                rx_miles(),destination_chosen_};
    }
    void adopt_station(const ScanStation&);
    void adopt_destination(const StationDestination&);
    bool can_use_gnss_site() const;
    void use_gnss_site(ScanStation station);
    bool queue_live(double utc,std::size_t words,std::optional<unsigned> repeats={},bool prefer_current=false,
                    double remaining_quiet_seconds=0);
    const SatelliteTransfer* pending() const {return transfer_?&*transfer_:nullptr;}
    const SatelliteTransfer* live_transfer() const {
        return transfer_&&transfer_->schedule==SatelliteSchedule::conditional?&*transfer_:nullptr;
    }
    bool live_transfer_valid(double utc,bool force_refresh=false,bool preparing=false);
    std::optional<double> live_pass_end() const;
    bool paired_next() const {return second_mode_.has_value();}
    bool advance_ao7(double utc);
    bool fm_audio() const;
    std::vector<double> tx_audio_offsets() const {
        if(fm_audio())return {}; // RF Doppler steps, no audio translation on FM-D.
        return live_context_?live_context_->uplink.audio_offsets_hz:std::vector<double>{};
    }
    bool ready() const {return transfer_&&!live_transfer()&&simulated_utc_>=transfer_->end_utc;}
    void finish_transfer(std::string message={});
    std::vector<satellite::SpectrumRow> spectrum() const {
        if(simulation_)return simulated_.rows;
        return monitoring_?monitor_->spectrum():std::vector<satellite::SpectrumRow>{};
    }
    std::uint64_t revision() const {return revision_;}
    // Clear displayed grids while retaining receiver and prediction evidence.
    void clear_map_spots();
    bool has_map_spots() const;
    bool maintaining() const {return maintaining_;}
    bool tracking_reference() const;
    bool receiving_before_preflight() const {return interim_rx_;}
    std::optional<double> channel() const {return channel_;}
    std::optional<matrix::SatelliteChannel> tracking_channel() const;
    std::optional<Qo100Station> tracking_converter() const;
    // The active listening pass can differ from a future reservation.
    bool tracking_fm_audio() const;
    bool tracking_so131() const;
    bool tracking_so131_narrow() const;
    matrix::Interruption tracking_interruption() const;
    bool automatic_pass_rx() const;
    bool automatic_pass_profile() const;
    std::vector<matrix::LinkPlan> receive_plans() const;
    void commit_link(std::optional<double> accepted,std::string error={});
    std::string console_notice() const;
    static double now();
    std::vector<PassTarget> virtual_pass_targets();
private:
    friend struct SatellitePanelTestAccess;
    struct Entry {
        bool enabled=true;
        std::optional<satellite::Position> position;
        double coverage_rad=0;
        int evidence=0;
        double observed=0;
        std::string source;
        std::string decoded;
        double decoded_utc=0, fixed_utc=0, moving_utc=0;
        satellite::BeaconTrack beacon, auxiliary;
        MatrixReceiveReference matrix_reference;
        satellite::Adjustment beacon_parent{};
        bool restored_center=false;
        double beacon_slot=-1;
        std::optional<double> held_bias;
        satellite::Recovery recovery;
        // Re-evaluate the direct-beacon residual only on new evidence or a
        // changed correction, never at the radio-control refresh cadence.
        satellite::Adjustment assessed_fit{};
        std::optional<satellite::Recovery::Spread> residual;
        satellite::RelayTracking relay_track;
        satellite::ReferenceProgress::Result fit_result=satellite::ReferenceProgress::collecting;
        double last_use=0;
    };
    std::span<ui::FieldState> fields_;
    ui::FieldState& field(ui::Field f) const {return fields_[static_cast<std::size_t>(f)];}
    void initialize();
    void rebuild();
    void restore_history(double utc);
    void clear_diagnostics();
    void clear_reservation();
    std::string channel_summary(SatellitePlacement);
    void reset_observations();
    void reset_receiver(bool hardware_changed=true);
    void restore_centers(double utc);
    void bind_beacon(std::size_t,double utc);
    void store_relay(std::size_t);
    void restart_survey();
    const std::map<int,satellite::Adjustment>& adjustments() const;
    void place_options(ui::Field changed=ui::Field::count);
    void set_site(satellite::Site,bool preserve_rounded=true);
    void set_radius(unsigned);
    void advance_simulation(double wall_utc);
    void refresh_map(double utc);
    // Retain changes to observations and link settings. Reconstruct the
    // geometry and relay state at the viewed UTC without rewinding the DSP.
    struct MapState {
        double utc;
        unsigned radius;
        struct Marker {
            bool enabled,active;
            int evidence;
            double observed;
            double offset;
            bool operator==(const Marker&) const=default;
        };
        std::vector<Marker> modes;
        std::map<int,satellite::Adjustment> adjustments;
        SatelliteSettings budget;
        bool auto_courtesy;
        bool same_as(const MapState&) const;
    };
    void reset_history();
    void render_map(double utc,const MapState&);
    void update_history(double utc);
    void render_cursor();
    void observe(double utc);
    void collect_fit();
    void choose(double utc,bool transmitting,bool automatic_usb);
    satellite::Adjustment correction(int id,double utc) const;
    std::optional<satellite::Position> position(std::size_t,double) const;
    double offset(std::size_t) const;
    double downlink(std::size_t) const;
    void clear_scale();
    void release(bool restore=true);
    void remember(const satellite::Detection&);
    satellite::Site peer() const;
    std::optional<MapReception> reception_;
    std::chrono::steady_clock::time_point destination_chosen_{};
    bool picking_rx_=false,picking_tx_=false,rx_draft_=false;
    void apply_reception(const StationDestination&,std::string_view);
    void set_reception(std::optional<satellite::Site>,std::string_view name="map");
    void reception_changed();
    std::string reception_label() const;
    unsigned rx_miles() const {return reception_?reception_->radius_miles:0;}
    satellite::Site destination() const {return reception_?reception_->center:peer();}
    SatelliteBands bands() const;
    void power_options();
    std::string leo_power_,geo_power_;
    void target_options();
    void access_options();
    void model_controls();
    bool eligible(std::size_t index) const;
    std::string leo_target_="auto";
    std::string station_gain(ui::Field override_field) const;
    SatelliteSettings settings() const;
    satellite::RelayModel relay_model() const;
    void update_relay_model(double utc);
    bool automatic_courtesy() const;
    bool avoid_fragile() const;
    matrix::AveragePower manual_courtesy() const;
    std::optional<satellite::CourtesyOverlap> exposure(std::optional<std::size_t> target,
        double offset_hz,satellite::Site site,unsigned radius,double utc,
        satellite::CourtesySpectrum spectrum={}) const;
    struct LiveCourtesy {
        std::optional<std::size_t> target;
        double offset;
        satellite::CourtesySpectrum spectrum;
        satellite::Site site;
        unsigned radius;
        std::shared_ptr<std::atomic<matrix::AveragePower>> level;
        double updated;
        bool hold_reduced;
    };
    std::optional<LiveCourtesy> live_courtesy_;
    void forecast(double utc);
    bool prediction_covers(const SatelliteOpportunity&,double start_utc,double latest_end_utc) const;
    struct Forecast {
        // LEO offers are an unmodified subset of local passes. Only the
        // attended GEO path uses a shared interval as the scheduling window.
        std::vector<satellite::Pass> local;
        // Contiguous prediction segments share a rise time for exclusion.
        struct Offer { satellite::Pass segment; double rise; };
        std::vector<Offer> offers;
        std::optional<satellite::Adjustment> reference;
        double local_from=0;
        bool offers_valid=false;
        struct Row {
            struct Key {
                double time_bin,offset,launch_slack;
                unsigned radius_miles;
                double watts,gain_db,margin_db;
                satellite::NoiseEnvironment noise;
                bool automatic_power;
                satellite::SpacecraftScenario scenario;
                satellite::RelayModel relay_model;
                std::optional<Qo100Station> qo100;
                SatelliteBands bands;
                std::optional<double> peer_gain_db;
                satellite::FrequencyTrim trim;
                std::optional<double> shared_cn0_db_hz;
                double indoor_loss_db,auto_scale;
                matrix::AveragePower courtesy;
                bool automatic_courtesy,avoid_fragile;
                std::optional<double> gap_seconds;
                double minimum_word_seconds;
                bool fill_pass;
                bool automatic_tx_antenna,automatic_rx_antenna;
                bool operator==(const Key&) const=default;
            } key;
            std::string duration;
            bool receiver_rejected=false;
        };
        // Multiple rejected passes can precede one offer on each mode.
        std::map<std::pair<std::size_t,double>,Row> rows;
    };
    std::map<int,Forecast> forecasts_;
    double forecast_utc_=0,last_live_utc_=0,last_observed_utc_=0;
    std::optional<SatelliteTransfer> transfer_,second_mode_;
    std::string tx_banner(satellite::Site,double utc) const;
    struct LiveTransferContext {
        satellite::Site site;
        satellite::Adjustment correction;
        unsigned radius;
        double offset,rx_lo,tx_lo;
        satellite::Orbit orbit;
        double launch_slack;
        std::vector<std::string> choices;
        satellite::Site destination;
        MatrixUplink uplink{};
        std::optional<double> held_rx;
        std::size_t words=0;
        std::optional<unsigned> repeats;
        double earliest=0;
    };
    std::optional<LiveTransferContext> live_context_;
    std::vector<std::string> live_choices() const;
    bool schedule(SatelliteSchedule,double utc,std::size_t words,std::optional<unsigned> repeats,
                  bool prefer_current,double remaining_quiet_seconds=0);
    std::vector<satellite::Detection> fixes_;
    std::string link_summary_,handoff_warning_;
    std::optional<double> cn0_,link_margin_,watts_,transmitting_watts_;
    std::optional<double> path_loss_;
    unsigned excellent_=60;
    satellite::Predictions predictions_;
    satellite::Predictions prediction_baseline_;
    satellite::PredictionWatcher watcher_;
    std::map<int,satellite::Orbit> parents_;
    // Suppress parent-specific phase adjustments on whole fitted orbits.
    mutable std::map<int,satellite::Adjustment> scoped_adjustments_;
    bool refresh_predictions(double utc,bool force,bool replan);
    std::optional<std::chrono::steady_clock::time_point> site_chosen_;
    std::map<int,satellite::Orbit> orbits_;
    std::vector<Entry> entries_;
    std::optional<double> custom_offset_,channel_,accepted_channel_;
    // A bar selection is scoped to one pinned satellite. A survey selection
    // changes only RX, never the shared Matrix rendezvous.
    // The Matrix channel and reservation always use the uplink. A separate
    // nominal downlink is needed only while the two needles disagree.
    std::optional<double> scale_offset_,scale_rx_hz_,survey_hz_;
    std::string offset_draft_;
    bool survey_ft_=false,survey_side_=false;
    double needle_hz_=0,rx_dial_=0;
    std::optional<MatrixScaleSearch> matrix_search_;
    satellite::FrequencyTrims trims_;
    std::size_t trim_index_=0;
    void show_trim();
    std::optional<std::size_t> active_;
    double since_=0,last_tick_=0,last_map_=0,scan_time_=0,scan_slope_=0;
    std::string notice_,link_error_,device_,requested_device_,usb_serial_,receiver_serial_;
    Ic7100Playback usb_mixer_;
    std::optional<Ic7100Usb> usb_;
    std::chrono::steady_clock::time_point usb_check_{};
    MapView view_;
    struct Rotation {
        unsigned x,y,w,h;
        bool expanded;
        MapView start;
        double degrees_per_pixel;
        bool pick_rx,pick_tx,editable;
        std::optional<std::size_t> target;
    };
    std::optional<Rotation> rotation_;
    bool oriented_=false;
    // Resample only the displayed tracks on a projection switch. Orbit
    // copies share immutable elements, including during history review.
    struct TrackSource {
        std::size_t index;
        double utc;
        satellite::Orbit orbit;
        satellite::Site site;
        satellite::Adjustment fit;
        std::optional<satellite::Position> at(double when) const;
        std::vector<satellite::Site> sample(MapView view) const;
    };
    std::vector<MapSatellite> pins_;
    std::vector<TrackSource> track_sources_;
    std::vector<satellite::Site> map_grids_;
    satellite::GridHistory grid_history_;
    std::optional<double> live_spots_cleared_utc_;
    bool grids_changed_=false;
    unsigned map_radius_=5;
    std::deque<MapState> history_;
    SatelliteTimeline timeline_;
    std::uint64_t revision_=0;
    std::uint64_t context_revision_=0;
#if !defined(__EMSCRIPTEN__) && !defined(DATAPUMP_EXECUTION_FIBERS)
    std::future<std::optional<satellite::Adjustment>> fit_;
    std::uint64_t fit_revision_=0;
    int fit_norad_=0;
    std::size_t fit_mode_=0;
#endif
    double rx_lo_=0,tx_lo_=0,tx_dial_=0;
    bool beacon_tile_=false,needs_converter_=false,radio_was_set_=false;
    satellite::ReferenceDwell dwell_;
    std::shared_ptr<satellite::ObservationExchange> models_;
    satellite::PassiveSurvey passive_;
    SatelliteClockEvidence* clock_evidence_=nullptr;
    std::shared_ptr<std::atomic<int>> capture_correction_=std::make_shared<std::atomic<int>>(0);
    struct ReceivePassEnd {
        std::mutex mutex;
        std::uint64_t generation=0;
        double utc=0,channel=0;
        int norad=0;
    };
    std::shared_ptr<ReceivePassEnd> receive_pass_end_=std::make_shared<ReceivePassEnd>();
    bool maintaining_=false,interim_rx_=false;
    struct ProtectedPass {
        satellite::Orbit orbit;
        satellite::Adjustment fit;
        satellite::Site site;
        unsigned radius;
        double checked;
        std::optional<satellite::Pass> pass;
        double guard=0;
    };
    std::map<int,ProtectedPass> protected_passes_;
    bool protect_matrix(std::size_t,double);
    void start_monitor();
    SatelliteAcquisition acquisition_;
    struct ReceiveDial { std::size_t mode; double hz; };
    std::optional<ReceiveDial> held_if_dial_;
    ReceiverShift receiver_shift_;
    bool dirty_=true,initialized_=false,monitoring_=false,baseline_valid_=false,virtual_source_=false;
    bool automatic_file_saving_=false;
    bool height_edited_=false,location_edited_=false;
    bool native_mixer_=false,drive_eligible_=false,strong_drive_eligible_=false;
    std::shared_ptr<satellite::Monitor> monitor_;
    // Receive-only USB IF replaces the live radio plan, never the intended
    // AF split or its power ceiling. A probe must restore and verify both.
    struct IfSplit {std::size_t mode; satellite::RigPlan plan; double slope;};
    std::optional<IfSplit> if_split_;
    std::optional<unsigned> if_pep_mod_;
    bool if_split_for_pep() const;
    // One lease belongs to one physical playback, including failed preflight.
    // The worker prepares/releases it and the GUI reads its status under lock.
    struct DrivePlayback {
        std::mutex mutex;
        Ic7100PcmLease lease;
        std::optional<Ic7100Playback> prepared;
        Ic7100DriveTarget target=Ic7100DriveTarget::none;
        Ic7100TransmitSnapshot observation;
        bool finished=false;
        std::string fault;
    };
    std::shared_ptr<DrivePlayback> drive_;
    std::string drive_notice_;
    std::string last_tx_notice_,tx_log_notice_;
    decltype(SatelliteHardware::discover) discover_;
    decltype(SatelliteHardware::playback) playback_;
    Ic7100Playback read_playback(const Ic7100Usb&) const;
    std::unique_ptr<satellite::SurveySimulation> simulation_;
    satellite::SurveyState simulated_;
    unsigned speed_=1000;
    double simulated_utc_=0,wall_utc_=0,rate_start_=0,rate_origin_=0,achieved_=0;
    bool simulating_=false;
    audio::CaptureObserver tap_;
};
}
