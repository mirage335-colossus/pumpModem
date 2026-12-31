#pragma once
#include "datapump/satellite/prediction_review.hpp"
#include "datapump/satellite/receive_path.hpp"
#include "datapump/receive_tuning.hpp"
#include "../ui_contract.hpp"
#include "../scan_station.hpp"
#include "../virtual_pass.hpp"
#include "../oscillator_access.hpp"
#include "../matrix/ic7100_hardware.hpp"
#include "../bitmap.hpp"
#include "datapump/audio.hpp"
#include "datapump/satellite/orbit.hpp"
#include <functional>
#include <optional>
#include <stop_token>
#include <memory>
#include <string_view>
#include <utility>
namespace datapump::satellite { class ObservationExchange; enum class SurveySources; }
namespace datapump::gui { struct ScalePoint; class SatelliteClockEvidence; }
namespace datapump::gui::legacy_ui {
class Controller {
public:
    using ClockSetter=std::function<void(std::int64_t,std::chrono::steady_clock::time_point,std::stop_token)>;
    using ScanClock=std::function<std::chrono::steady_clock::time_point()>;
    explicit Controller(std::function<bool()> acquire_audio,ClockSetter set_clock={},
                        matrix_ui::SatelliteHardware hardware={},ScanClock scan_clock={});
    ~Controller();
    void selected(bool);
    void set_developer_mode(bool);
    // A Matrix observer consumes the existing stream. External owners
    // borrow the dial and paired codec without a second Legacy capture.
    void station_role(bool observe_matrix,bool external_console,bool external_satellite);
    void receive_path(satellite::ReceivePath path,bool if_consumer=false);
    bool console_if_active() const;
    double console_if_radius() const;
    std::uint64_t console_if_epoch() const;
    std::uint64_t console_if_dial() const;
    audio::ReceiveTuning console_if_tuning() const;
    std::optional<std::string> radio_audio() const;
    // Playback eligibility for a borrowed station with physical PTT.
    // A receive-only USB route still has a valid radio_audio() device.
    bool operator_audio_tx() const;
    std::optional<matrix_ui::Ic7100BorrowedDrive> borrowed_auto_linear() const;
    std::string radio_dial() const;
    std::string radio_mode() const;
    std::string_view radio_serial() const;
    std::string ats_source() const;
    OscillatorAccess oscillator_access(std::string_view serial,std::optional<std::uint64_t> dial_hz=std::nullopt) const;
    ReceiverCorrection receiver_correction(std::string_view serial) const;
    bool transmitting() const;
    bool scanning() const;
    bool satellite_tracking() const;
    std::optional<int> satellite_norad() const;
    std::vector<PassTarget> virtual_pass_targets() const;
    void set_satellite_tracking(bool);
    std::optional<std::size_t> scale_index() const;
    double scale_hz() const;
    double scale_uplink_hz() const;
    std::optional<double> scale_ft_dial_hz() const;
    std::optional<std::pair<double,double>> scale_if_search_hz() const;
    bool tune_scale(const ScalePoint&);
    void console_page(bool);
    void radio_page(bool,bool time_page=false);
    void exchange(std::shared_ptr<satellite::ObservationExchange>);
    void survey_sources(satellite::SurveySources);
    void reload_predictions();
    satellite::PredictionDraft prediction_draft();
    void set_automatic_file_saving(bool enabled);
    void set_satellite_clock(SatelliteClockEvidence*);
    void set_ft_intensive(bool);
    void satellite_page(bool);
    std::optional<ScanStation> apply_gnss_site();
    void set_motion_oscillators(std::string_view shift,std::string_view baseband);
    void set_scan_station(std::optional<ScanStation>);
    void adopt_station(const ScanStation&);
    std::optional<ScanStation> scan_station() const;
    void adopt_destination(const StationDestination&);
    void poll_station_identity();
    void set_station_gain(const std::string&);
    bool sos_alert() const;
    void practice_page(bool);
    bool practice_key(ui::KeyStroke,bool down,bool repeat);
    void release_practice_keys();
    void suite_page(bool);
    void scroll_history(int pages);
    void scroll_history_rows(int rows);
    void seek_history(int position,bool dragging=false);
    void end_history_drag();
    bool replaying() const;
    void seek_practice(int position,bool dragging=false);
    audio::CaptureMonitor observer() const;
    bool monitor_open() const;
    void open_monitor();
    void close_monitor();
    bool release_audio();
    void set_local_key_files_available(bool);
    void pointer(unsigned x,unsigned y,unsigned width,unsigned height,bool click,std::uint64_t revision,
                 bool dragging=false);
    void text_hover(std::size_t byte_offset,std::uint64_t text_revision,
                    ui::Field field=ui::Field::legacy_transcript);
    std::vector<ui::ServiceRequest> take_services();
    std::vector<ui::ServiceCompletion> take_service_completions();
    void complete_service(ui::ServiceResult);
    void set_shellcode_mode(bool enabled);
    void set_devices(const std::vector<audio::Device>& devices);
    void poll();
    void suspend();
    void resume();
    bool suspending() const;
    void close();
    bool ready_to_close() const;
    bool active() const;
    bool using_device() const;
    void edit(ui::Field,std::string);
    void select(ui::Field,std::string);
    void toggle(ui::Field,bool);
    void activate(ui::Command);
    void transmit(); // Start only; repeated send shortcuts never cancel TX.
    bool reviewing_distress() const;
    void dismiss_distress();
    bool enabled(ui::Command) const;
    std::string transmit_disabled_reason(ui::Command) const;
    std::string command_label(ui::Command command=ui::Command::legacy_transmit) const;
    const ui::FieldState& field(ui::Field) const;
    void report_error(std::string);
    std::uint64_t revision() const;
    BitmapSource bitmap(unsigned height=0,bool detached=false) const;
    BitmapSource practice_bitmap(unsigned height=0) const;
    std::uint64_t practice_revision() const;
    std::string practice_caption() const;
    unsigned satellite_radius() const;
    std::optional<satellite::Site> satellite_site() const;
    ScanStation prediction_station(std::optional<ScanStation> matrix);
    BitmapSource satellite_map(bool expanded=false) const;
    std::uint64_t satellite_map_revision() const;
    std::string satellite_map_caption() const;
    void satellite_seek(int position,bool dragging);
    void satellite_click(unsigned,unsigned,unsigned,unsigned,std::uint64_t,bool,bool expanded=false);
    bool finish_rotation();
    bool satellite_drag(unsigned,unsigned,unsigned,unsigned,std::uint64_t,bool motion,bool expanded);
    BitmapSource map_bitmap() const;
    bool map_slot_visible(ui::Slot) const;
    void clear_map_spots();
    bool has_map_spots() const;
    std::uint64_t map_revision() const;
    std::string map_caption() const;
    void map_click(unsigned x,unsigned y,unsigned width,unsigned height,std::uint64_t revision);
    std::uint64_t bitmap_revision() const;
    std::string bitmap_caption() const;
    std::string bitmap_title() const;
private:
    // No value for unrelated commands. An empty reason permits the action.
    std::optional<std::string_view> transmit_blocker(ui::Command) const;
    void queue_transmission();
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
