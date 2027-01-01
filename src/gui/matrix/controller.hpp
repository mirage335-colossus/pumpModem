#pragma once
#include "datapump/satellite/prediction_review.hpp"
#include "datapump/receive_tuning.hpp"

#include "../ui_contract.hpp"
#include "ic7100_mixer.hpp"
#include "../scan_station.hpp"
#include "../virtual_pass.hpp"
#include "datapump/matrix/receiver.hpp"
#include "../bitmap.hpp"
#include "datapump/audio.hpp"
#include "datapump/crypto.hpp"

#include <array>
#include <functional>
#include <memory>
#include <string_view>

namespace datapump::gui::launch_command { struct MatrixLinkPatch; }
namespace datapump::matrix { struct ReceiveCalibration; }
namespace datapump::satellite { class ObservationExchange; enum class SurveySources; }
namespace datapump::gui { class SatelliteClockEvidence; struct ResourceHistory; struct ScalePoint; struct ScaleWindows; struct MatrixScaleSearch; }

namespace datapump::gui::matrix_ui {
// Retain the difference between the 20- and 75-channel EME searches.
inline constexpr int observer_ratio_digits=4;
// A GUI stall is a missed opening on the system clock. Virtual stations can
// legitimately advance farther between polls when their shared clock runs
// faster than real time. The separate UTC window bounds still apply.
inline constexpr bool scheduled_poll_interval_missed(bool virtual_station,
                                                       double now,double previous) noexcept {
    return !virtual_station&&now-previous>5.;
}
// Physical capture shutdown, AF restoration and output negotiation can run
// unkeyed ahead of the approved opening. A shared virtual clock keeps its
// existing immediate ownership handoff.
inline constexpr double scheduled_preparation_seconds(bool virtual_station) noexcept {
    return virtual_station?0.:10.;
}

struct SatelliteHardware;
constexpr bool advanced_link_control(ui::Field field) {
    using F=ui::Field;
    return (field>=F::matrix_helper_tx&&field<=F::matrix_helper_stray_limit)||
           (field>=F::matrix_carrier_power&&field<=F::matrix_carrier_status)||
           (field>=F::matrix_clock_accuracy&&field<=F::matrix_audio_error);
}
class Controller {
public:
    Controller(std::function<bool()> acquire_audio,
               std::function<std::optional<datapump::Crypto>()> selected_key = {},
               bool simulation_only = false,
               std::function<std::shared_ptr<const ResourceHistory>()> resource_history = {},
               std::function<double()> satellite_clock = {},
               std::shared_ptr<const SatelliteHardware> station = {});
    ~Controller();
    void selected(bool);
    void satellite_page(bool);
    void predictions_page(bool);
    void survey_sources(satellite::SurveySources);
    satellite::PredictionDraft prediction_draft();
    void prediction_receipt(std::string);
    void set_station_gain(const std::string&);
    void dismiss_satellite_map();
    void dismiss_satellite_tools();
    void satellite_history(int position,bool dragging);
    bool private_ready() const;
    void set_shellcode_mode(bool);
    void set_simple_mode(bool);
    void key_changed(bool was_private);
    bool has_attachment() const;
    std::string attachment_label() const;
    std::string clipboard_text(std::string_view id) const;
    std::vector<ui::ServiceRequest> take_services();
    void complete_service(ui::ServiceResult);
    std::vector<ui::ServiceCompletion> take_service_completions();
    void restart_live();
    bool listening() const;
    bool transmitting() const;
    bool station_armed() const;
    std::optional<std::size_t> scale_index() const;
    std::optional<satellite::Site> radio_site() const;
    std::optional<ScanStation> scan_station() const;
    std::vector<PassTarget> virtual_pass_targets() const;
    StationDestination station_destination() const;
    void adopt_station(const ScanStation&);
    void adopt_destination(const StationDestination&);
    bool can_use_gnss_site() const;
    void use_gnss_site(ScanStation station);
    double scale_hz() const;
    double scale_uplink_hz() const;
    std::optional<MatrixScaleSearch> scale_forecast(std::size_t index) const;
    ScaleWindows scale_windows() const;
    bool tune_scale(const ScalePoint&);
    std::string radio_dial() const;
    std::optional<std::size_t> radio_index() const;
    std::string radio_mode() const;
    std::string_view radio_serial() const;
    // The capture worker owns the sample correction. Controlled satellite
    // tuning evaluates the RF correction on the GUI thread at each new dial.
    void set_receive_calibration(std::function<datapump::matrix::ReceiveCalibration()>,
                                 std::function<double(std::string_view,double)> satellite_shift);
    // Recheck a manual station against the active link when the draft is
    // different. False means that its oscillator declarations no longer fit.
    using ManualCalibration=std::function<bool(std::uint64_t dial,std::string_view baseband,
        std::string_view shift,datapump::matrix::ReceiveCalibration&)>;
    bool manual_input(std::string_view device,std::string_view channel) const;
    void set_manual_receive_calibration(ManualCalibration);
    // Console can borrow another controller's radio without taking over
    // tuning. Empty PCM reserves the route until pairing succeeds. A Legacy
    // satellite route without a resolved target must wait for its identity.
    void set_console_if_source(std::function<audio::ReceiveTuning()>);
    void set_satellite_drive(std::optional<Ic7100BorrowedDrive> drive);
    void set_radio_audio(std::optional<std::string> device,bool external_satellite,bool can_play=true,
                         std::uint64_t console_if_dial=0,std::uint64_t console_if_epoch=0,
                         std::optional<int> satellite_norad={});
    void set_station_channels(std::string id);
    ui::SimulationStartup simulation_startup() const;
    void set_devices(const std::vector<audio::Device>&);
    // Passive native-rate live input. Empty PCM starts/resets a segment;
    // rate zero ends it. May be replaced while a live capture is running.
    void set_capture_observer(audio::CaptureMonitor observer);
    void exchange(std::shared_ptr<satellite::ObservationExchange>);
    void set_automatic_file_saving(bool enabled);
    void set_satellite_clock(SatelliteClockEvidence*);
    void reset_satellite_capture();
    bool clock_change_safe() const;
    void set_ft_intensive(bool enabled);
    void poll(bool satellite_visible=false);
    void suspend();
    void resume();
    bool suspending() const;
    bool satellite_owns(ui::Field) const;
    void clear_map_spots();
    bool has_map_spots() const;
    bool finish_rotation();
    bool satellite_drag(unsigned x,unsigned y,unsigned width,unsigned height,std::uint64_t revision,bool motion,bool expanded);
    void satellite_click(unsigned x,unsigned y,unsigned width,unsigned height,std::uint64_t revision,bool right,bool expanded=false);
    void close();
    bool ready_to_close() const;
    bool active() const;
    // Physical capture/playback or an imminent live-audio reservation. Native
    // simulations, previews and simulation suites leave the device available.
    bool using_device() const;
    // No value outside direct control. An empty value reserves audio while
    // the radio is unavailable and must never select the default device.
    std::optional<std::string> radio_audio() const;
    void edit(ui::Field, std::string);
    void preset_transmit_power(std::string);
    void suggest_fec_channel();
    void select(ui::Field, std::string);
    void load_link_settings(const launch_command::MatrixLinkPatch&);
    void toggle(ui::Field, bool);
    void scroll_history(int position, bool dragging);
    void end_history_drag();
    void activate(ui::Command);
    bool enabled(ui::Command) const;
    std::string transmit_disabled_reason(ui::Command) const;
    bool qr_available() const;
    std::string command_label(ui::Command) const;
    const ui::FieldState& field(ui::Field) const;
    std::optional<double> observer_time_ratio() const;
    std::optional<std::pair<double,double>> virtual_link_budget() const;
    void report_error(std::string);
    std::uint64_t revision() const;
    BitmapSource bitmap(ui::Bitmap,bool expanded=false) const;
    std::uint64_t bitmap_revision(ui::Bitmap) const;
    std::string bitmap_caption(ui::Bitmap, unsigned width = 640) const;
    std::string bitmap_title(ui::Bitmap) const;
    const datapump::matrix::Processing& processing() const;
    const std::array<std::uint64_t, 2>& recent_processing_work() const;
    std::uint64_t activity_revision() const;
    const std::array<std::uint64_t, 2>& recent_suite_work() const;
    std::uint64_t suite_activity_revision() const;
private:
    // No value for other commands. An empty reason permits transmission.
    std::optional<std::string_view> transmit_blocker(ui::Command) const;
    void update_satellite(bool visible);
    void poll_live_pass();
    void restore_pass_operation();
    void activate_impl(ui::Command,bool scheduled);
    void start_saved_pass();
    void load_link_draft(const launch_command::MatrixLinkPatch&);
    void apply_pending_link(bool immediate = false,bool keep_receiver = false);
    void apply_link_command(std::string_view);
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
