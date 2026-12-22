#pragma once
#include "satellite_map.hpp"
#include "../ui_contract.hpp"
#include "../matrix/ic7100_hardware.hpp"
#include "datapump/legacy/session.hpp"
#include "datapump/legacy/frequencies.hpp"
#include "datapump/satellite/storage.hpp"
#include <atomic>

namespace datapump::gui::legacy_ui {

// Produce physical IC-7100 dials, including the selected audio frequency.
// The catalog's two FM rows remain receive-only in Matrix.
std::optional<satellite::RigPlan> radio_plan(const satellite::Mode&, const satellite::Position&,
    std::string_view operation, const legacy::Config&, double offset_hz, double limit_watts);

class SatellitePanel {
public:
    explicit SatellitePanel(std::span<ui::FieldState>, matrix_ui::SatelliteHardware = {});
    void show(bool);
    bool visible() const { return visible_; }
    bool tracking() const { return tracking_; }
    bool setup() const {return setup_;}
    void toggle_setup();
    BitmapSource map_bitmap() const {return map_.bitmap();}
    std::uint64_t map_revision() const {return map_.revision();}
    std::string map_caption() const {return map_.caption();}
    bool map_reports(std::span<const MapPoint> points,std::uint64_t revision) {return map_.reports(points,revision);}
    bool map_click(unsigned x,unsigned y,unsigned w,unsigned h,std::uint64_t revision,bool right=false);
    void toggle_tracking();
    void apply();
    bool edit(ui::Field,std::string_view);
    bool select(ui::Field,std::string_view);
    void preset(const legacy::Frequency&);
    void profile(legacy::Mode);
    std::optional<legacy::Mode> requested_profile() const;
    void refresh(bool editable);
    // True on a change of capture identity or loss of the TX window.
    bool poll(double utc,const legacy::Config&, bool sending);
    bool can_send() const;
    satellite::Monitor::FtCorrector ft_corrector() const;
    bool configure(legacy::Settings&,bool sending);
    void invalidate();
private:
    using F=ui::Field;
    std::span<ui::FieldState> fields_;
    ui::FieldState& f(F id) const {return fields_[static_cast<std::size_t>(id)];}
    matrix_ui::SatelliteHardware hardware_;
    matrix_ui::Ic7100Usb usb_;
    matrix_ui::Ic7100Playback mixer_;
    std::string port_,serial_,error_;
    satellite::Predictions predictions_;
    satellite::Site site_{30.503322,-97.801092};
    std::map<int,satellite::Orbit> orbits_;
    SatelliteMap map_;
    bool setup_=false;
    void setup_visibility();
    std::optional<std::size_t> target_;
    std::uint64_t radio_epoch_=0;
    satellite::RigPlan plan_;
    std::optional<double> offset_;
    double next_update_=0,next_usb_=0;
    bool visible_=false,tracking_=true,initialized_=false,dirty_=false,ready_=false;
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
