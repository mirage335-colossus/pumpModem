#pragma once
#include "datapump/satellite/prediction_review.hpp"
#include "satellite_map.hpp"
#include "satellite_beacon_recovery.hpp"
#include "../satellite_scale.hpp"
#include "../satellite_timeline.hpp"
#include "../ui_contract.hpp"
#include "../satellite_power.hpp"
#include "../scan_station.hpp"
#include "../matrix/ic7100_hardware.hpp"
#include "datapump/legacy/session.hpp"
#include "datapump/legacy/frequencies.hpp"
#include "datapump/satellite/storage.hpp"
#include "datapump/satellite/beacon_track.hpp"
#include "datapump/satellite/frequency_trim.hpp"
#include <cmath>
#include <utility>
#include "datapump/satellite/passes.hpp"
#include "../virtual_pass.hpp"
#include "datapump/satellite/passive.hpp"
#include "datapump/satellite/observation_exchange.hpp"
#include "datapump/satellite/uplink.hpp"
#include <atomic>

namespace datapump::gui { class SatelliteClockEvidence; }
namespace datapump::gui::legacy_ui {

inline bool receive_elevation_allowed(double elevation_deg,double selected_minimum_deg) {
    return std::isfinite(elevation_deg)&&std::isfinite(selected_minimum_deg)&&
           selected_minimum_deg>=-5.&&selected_minimum_deg<=90.&&elevation_deg>=selected_minimum_deg;
}
inline bool transmit_elevation_allowed(double elevation_deg) {
    return std::isfinite(elevation_deg)&&elevation_deg>=0.;
}

class FtScan;

// Explicit low-side frequency converters, never inherited from another
// page or supplied by a received message. RX can operate independently.
struct GeoConverters {
    double rx_lo_hz=0,tx_lo_hz=0;
    std::optional<double> tx_gain_db;
    bool monitor=false;
};

// Produce physical IC-7100 dials, including the selected audio frequency.
// A blank offset chooses the measured search window and any separate
// translation correction. A numeric offset preserves manual dial pairing.
// A receiver shoulder is unpaired unless the operator separately pinned
// a valid linear uplink. A pin is nominal RF, before TX trim and Doppler.
std::optional<satellite::RigPlan> radio_plan(const satellite::Mode&, const satellite::Position&,
    std::string_view operation, const legacy::Config&, std::optional<double> offset_hz, satellite::TxPower,
    double tx_gain_dbi=0,satellite::FrequencyTrim trim={},std::optional<double> utc={},
    GeoConverters geo={},bool operator_audio=false,bool receive_shoulder=false,
    std::optional<double> pinned_uplink_hz={});
// One explicit FT slot. The nominal split is evaluated at zero radial
// velocity. The returned integer TX dial and tone trajectory are a pair.
struct FtUplink {
    double dial_hz;
    std::vector<double> tone_hz;
};
std::optional<FtUplink> ft_uplink(const satellite::Orbit&, satellite::Site,
    satellite::Adjustment, const satellite::RigPlan& nominal, const legacy::Config&, double audio_utc,
    double tx_lo_hz=0);

class SatellitePanel {
public:
    explicit SatellitePanel(std::span<ui::FieldState>, matrix_ui::SatelliteHardware = {});
    // In observer mode the live orbit display remains available, but
    // another panel owns both radio control and the USB sound card.
    void show(bool value,bool observe=false);
    // Use a dedicated panel and field storage for this display. No radio or
    // audio endpoint is opened by the screensaver path.
    satellite::Site time_site() {if(!initialized_)reload();return site_;}
    unsigned applied_radius() const {return predictions_.radius_miles;}
    std::optional<satellite::Site> applied_site() const {return predictions_.site;}
    std::optional<ScanStation> scan_station() const;
    void adopt_station(const ScanStation&);
    void adopt_destination(const StationDestination&);
    ScanStation prediction_station(std::optional<ScanStation> matrix) {
        if(!initialized_)reload();
        return configured_station(matrix);
    }
    std::optional<ScanStation> motion_station(std::optional<ScanStation> matrix) {
        const auto station=prediction_station(matrix);
        if(location_edited_||station.radius_miles>50||
           (station.chosen==std::chrono::steady_clock::time_point{}&&!baseline_.site))return {};
        return station;
    }
    bool can_use_gnss_site() const;
    void use_gnss_site(ScanStation station);
    void show_screensaver(bool value,std::optional<satellite::Site> station={},
                          std::optional<unsigned> radius={},std::uint64_t receiver=0);
    void poll_screensaver();
    bool playing_map() const {return map_time_.playing();}
    double observation_utc() const;
    bool visible() const { return visible_; }
    bool tracking() const {
        return (tracking_||(scan_&&ft_station_))&&!observing_&&!screensaver_;
    }
    std::optional<int> satellite_norad() const;
    std::vector<PassTarget> virtual_pass_targets();
    void external_operator(bool external,bool if_consumer=false);
    std::uint64_t external_if_dial() const;
    double external_if_radius() const {return .5*(plan_.if_band.high-plan_.if_band.low);}
    std::uint64_t external_if_epoch() const;
    audio::ReceiveTuning external_if_tuning() const;
    std::string radio_dial() const;
    std::string radio_mode() const;
    std::string radio_audio(bool external=false) const;
    bool operator_audio_tx() const;
    // Only an external modem borrowing the paired linear DATA split.
    std::optional<matrix_ui::Ic7100BorrowedDrive> borrowed_auto_linear() const;
    std::optional<std::size_t> scale_index() const;
    double scale_hz() const;
    double scale_uplink_hz() const;
    std::optional<double> scale_ft_dial_hz() const;
    std::optional<std::pair<double,double>> scale_if_search_hz() const;
    bool tune_scale(const ScalePoint&);
    ui::Command tab() const {return tab_;}
    void show_tab(ui::Command);
    BitmapSource map_bitmap(bool expanded=false) const {return map_.bitmap(expanded,predictions_.radius_miles);}
    std::uint64_t map_revision() const {return map_.revision();}
    std::string map_caption() const;
    void seek_map(int position,bool dragging);
    bool map_reports(std::span<const MapPoint> points,std::uint64_t revision) {return map_.reports(points,revision);}
    bool map_click(unsigned x,unsigned y,unsigned w,unsigned h,std::uint64_t revision,bool right=false,bool expanded=false);
    bool finish_rotation() {return map_.finish_rotation();}
    bool map_drag(unsigned x,unsigned y,unsigned w,unsigned h,std::uint64_t revision,bool motion,bool expanded=false) {
        return visible_&&map_.drag(x,y,w,h,revision,motion,expanded);
    }
    static bool view_control(ui::Field id) {
        return id==ui::Field::legacy_sat_projection||id==ui::Field::legacy_sat_rotation;
    }
    void toggle_tracking();
    void apply();
    void reload_predictions() {
        if(initialized_&&!visible_&&!dirty_&&!screensaver_&&!ft_station_&&!scan_)reload();
    }
    satellite::PredictionDraft prediction_draft() {
        if(!initialized_||screensaver_||observing_)return {};
        if(dirty_||ft_station_||scan_||!baseline_valid_||
           (hardware_.monitor&&(hardware_.monitor->physical_ptt()||hardware_.monitor->transmit_ready())))
            return {.blocked=true};
        return {&predictions_,&baseline_,site_chosen_};
    }
    void exchange(std::shared_ptr<satellite::ObservationExchange> models) {
        models_=models;
        survey_.exchange(std::move(models));
    }
    void survey_sources(satellite::SurveySources s) {survey_.sources(s);}
    void set_automatic_file_saving(bool enabled);
    void set_satellite_clock(SatelliteClockEvidence* evidence) {clock_=evidence;}
    bool clock_enabled() const {return clock_!=nullptr;}
    void observe_ft_clock(const legacy::Frequency&,const legacy::Detection&,double utc) const;
    bool edit(ui::Field,std::string_view);
    bool select(ui::Field,std::string_view);
    void preset(const legacy::Frequency&);
    // Looking ahead only loads local predictions. A chosen scan window
    // borrows the panel's settings until the scan relinquishes this owner.
    bool scan_ready() const {return ft_station_? !observing_&&!screensaver_:tracking()&&!dirty_;}
    // An explicit World map FT scan borrows tracking only on its RX visits.
    // Its position is separate from drafts, saved fits and the TX station.
    void begin_ft_scan(std::optional<ScanStation> matrix);
    void end_ft_scan();
    void ft_region(std::optional<ScanStation>,bool corroborated=false);
    std::string ft_station_label() const;
    // A separate flat projection for World map. Never borrows the radio,
    // moves the Satellite tab's camera or changes its selected target.
    struct FtMap {
        SatelliteMap sky;
        ScanStation receiver;
        std::string caption;
        double utc=0;
        std::optional<std::size_t> listening;
        unsigned targets=0;
    };
    void update_ft_map(FtMap&,double utc,std::optional<ScanStation> matrix,
                       std::optional<std::size_t> listening,const FtScan*,
                       std::chrono::steady_clock::time_point now);
    bool scan_available(const legacy::Frequency&,double utc);
    // FT4 calibration accepts only a live, well-predicted direct LEO frame.
    // FT8 and arbitrary audio carriers cannot bind a transmitter to RF.
    bool ft_calibration_available(const legacy::Frequency&,double utc);
    // Positive means receding. Returns no value until the same FT4
    // admission check has passed for the complete receive frame.
    std::optional<satellite::Position> ft_position(const legacy::Frequency&,double utc);
    const legacy::Frequency* live_ft_preset() const;
    const legacy::Frequency* live_ft4_preset() const {
        return requested_profile()==legacy::Mode::ft4?live_ft_preset():nullptr;
    }
    bool scan_prepare(const legacy::Frequency&);
    bool scan_tuned(const legacy::Frequency&) const;
    bool scan_ptt() const;
    void scan_finish();
    bool take_scan_warning() {const bool result=scan_warning_;scan_warning_=false;return result;}
    std::string_view scan_serial() const {return serial_;}
    bool scan_pin(std::string_view paired);
    void profile(legacy::Mode);
    std::optional<legacy::Mode> requested_profile() const;
    void refresh(bool editable);
    // True on a change of capture identity or loss of the TX window.
    bool poll(double utc,const legacy::Config&, bool sending);
    bool can_send() const;
    std::string_view send_disabled_reason() const;
    std::string receive_wait_reason() const;
    satellite::Monitor::FtCorrector ft_corrector() const;
    bool configure(legacy::Settings&,bool sending);
    void invalidate();
private:
    void apply_station(const ScanStation&);
    static std::optional<satellite::Recovery::Spread> measured_spread(
        const satellite::Predictions&,const satellite::Orbit&,double,satellite::Adjustment);
    using F=ui::Field;
    std::span<ui::FieldState> fields_;
    ui::FieldState& f(F id) const {return fields_[static_cast<std::size_t>(id)];}
    matrix_ui::SatelliteHardware hardware_;
    matrix_ui::Ic7100Usb usb_;
    matrix_ui::Ic7100Playback mixer_;
    std::string port_,serial_,error_;
    std::optional<satellite::RadioRelease> release_result_;
    satellite::Predictions predictions_;
    satellite::Predictions baseline_;
    satellite::PredictionWatcher prediction_watcher_;
    std::shared_ptr<satellite::ObservationExchange> models_;
    satellite::ObservationExchange::Imports pending_imports_;
    BeaconRecovery recovery_;
    satellite::PassiveSurvey survey_;
    // Application owns the evidence. Only the GUI poll thread uses it.
    SatelliteClockEvidence* clock_=nullptr;
    static constexpr satellite::Site default_site{30.503322,-97.801092};
    satellite::Site site_=default_site;
    std::chrono::steady_clock::time_point site_chosen_{};
    bool location_edited_=false;
    std::optional<unsigned> station_radius_miles_;
    std::optional<ScanStation> ft_station_;
    ScanStation ft_configured_{};
    bool ft_estimated_=false,ft_conflict_=false;
    enum class Origin { fallback,saved,legacy,matrix };
    Origin ft_origin_=Origin::fallback;
    ScanStation configured_station(std::optional<ScanStation> matrix) const;
    std::optional<SatelliteMap::Location> ft_candidate(const legacy::Frequency&,double,
                                                     const ScanStation&,bool estimated) const;
    satellite::Site tracking_site() const {return ft_station_?ft_station_->site:site_;}
    bool local_fit(const ScanStation& station,bool estimated) const {
        return !estimated&&station.site==site_&&station.radius_miles==predictions_.radius_miles;
    }
    bool local_fit() const {
        return !ft_station_||local_fit(*ft_station_,ft_estimated_);
    }
    satellite::Adjustment tracking_fit(int norad,double utc) const;
    std::map<int,satellite::Adjustment> map_adjustments() const;
    // Measurements always refer to the published parent. Fitted elements
    // already include its correction and are local to the observing station.
    std::map<int,satellite::Orbit> parents_,orbits_;
    const auto& tracking_orbits() const {return local_fit()?orbits_:parents_;}
    bool refresh_predictions(double utc,bool force=false);
    SatelliteMap map_;
    std::chrono::steady_clock::time_point destination_chosen_{};
    SatelliteTimeline map_time_;
    std::vector<SatelliteMap::Location> map_positions_;
    // The radio follows the live target even when the map is highlighting
    // a different spacecraft from the forecast.
    std::optional<std::size_t> map_selected_,pass_focus_,suppressed_map_selection_;
    double map_now_=0,map_minimum_=5;
    void render_map();
    ui::Command tab_=ui::Command::legacy_sat_satellites;
    bool setup() const {return tab_==ui::Command::legacy_sat_setup;}
    struct Window {
        int norad;
        satellite::Pass pass;
        std::string id;
        satellite::PassUncertainty uncertainty;
    };
    struct Forecast {
        double from=0,minimum=0,refresh=0;
        std::vector<Window> windows;
        std::map<int,satellite::Recovery::Spread> spreads;
    };
    std::optional<Forecast> forecast_;
    bool match_radio() const {return !screensaver_&&f(F::legacy_sat_pass_scope).selected=="radio";}
    bool group_pass_modes() const {return !match_radio()||f(F::legacy_sat_target).selected=="auto";}
    std::optional<std::size_t> forecast_mode(int norad) const;
    void update_passes();
    void annotate_satellites();
    bool preview_pass(std::string_view);
    GeoConverters geo_;
    GeoConverters station_converters() const;
    bool geo_selected() const;
    void setup_visibility();
    void recall_ft(legacy::Mode);
    std::optional<std::size_t> target_;
    double target_since_=0;
    std::uint64_t radio_epoch_=0;
    satellite::RigPlan plan_;
    std::vector<int> if_offsets_;
    std::optional<double> offset_;
    // No pin follows the downlink. Zero holds receive-only operation when
    // sweeping back into the passband from a previously unpaired shoulder.
    std::optional<double> pinned_uplink_hz_;
    legacy::Config scale_config_;
    // Bar tuning is scoped to one relay and operation. A wheel move from
    // an explicit Offset (Hz) keeps that field's manual RX reference.
    enum class OffsetSource { field, scale, manual_step, shoulder, manual_shoulder };
    OffsetSource offset_source_=OffsetSource::field;
    bool receive_shoulder() const {
        return offset_source_==OffsetSource::shoulder||offset_source_==OffsetSource::manual_shoulder;
    }
    bool scale_calibrated() const {
        return offset_source_==OffsetSource::scale||offset_source_==OffsetSource::shoulder;
    }
    void clear_scale_offset();
    bool radio_confirmed(bool external=false) const;
    satellite::FrequencyTrims trims_;
    struct Reference {
        satellite::BeaconTrack track;
        satellite::Adjustment parent;
        std::uint64_t receiver=0;
    };
    std::map<std::size_t,Reference> references_;
    void update_references(double utc,bool observe,bool sending);
    satellite::FrequencyTrim calibration(std::size_t index,double utc,double q) const;
    void show_trim(std::size_t);
    void show_offset();
    struct ScanRestore {
        std::string operation,target,list,trim;
        std::optional<double> offset;
        OffsetSource offset_source;
        std::optional<double> pinned_uplink_hz;
    };
    std::optional<ScanRestore> scan_;
    bool scan_warning_=false;
    double next_update_=0,next_usb_=0;
    bool visible_=false,observing_=false,external_operator_=false,external_if_consumer_=false,
         tracking_=true,screensaver_=false;
    bool initialized_=false,dirty_=false,ready_=false,baseline_valid_=false,virtual_source_=false;
    bool automatic_file_saving_=false;
    std::string leo_power_selection_{ui::satellite_auto_power_id};
    void save_validated_learning();
    void source_changed();
    struct LivePass;
    std::shared_ptr<LivePass> lease_;
    struct TxHistory;
    std::shared_ptr<TxHistory> history_;
    double last_utc_=0;
    void release(bool restore=true);
    void reload();
    void update(double utc,const legacy::Config&,bool sending);
};
}
