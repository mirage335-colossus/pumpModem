#pragma once
#include "ui_contract.hpp"
#include "satellite_scale.hpp"
#include "oscillator_access.hpp"
#include "datapump/satellite/receive_path.hpp"
#include <array>
#include <optional>
#include <string>
#include <vector>

namespace datapump::audio {struct Device;}
namespace datapump::virtual_radio {struct Radio;}
namespace datapump::gui {
namespace fast_ui {class Controller;}
namespace legacy_ui {class Controller;}
namespace matrix_ui {class Controller;}

// The visible modem is not necessarily the owner of the station. In particular,
// an observer never needs to release and reacquire a scheduled Matrix pass.
class Transceiver {
    using F=ui::Field;
    using P=ui::Page;
public:
    // Passive scans move the needle within a target. Only pointer gestures
    // depend on that moving frequency, while an edit belongs to the target.
    struct ScaleTarget {
        std::optional<std::size_t> index;
        bool matrix=false;
        P page{};
        bool locked=false,controlled=false,wide_if=false;
        bool operator==(const ScaleTarget&) const=default;
    };
    struct ScaleFrame : ScaleTarget {
        double frequency=0;
        ScaleWindows windows{};
        bool operator==(const ScaleFrame&) const=default;
    };
private:
    mutable ScaleTarget offset_target;
    mutable std::uint64_t offset_revision=1;
    mutable std::optional<std::string> offset_edit;
    fast_ui::Controller& fast;
    legacy_ui::Controller& legacy;
    matrix_ui::Controller& matrix;
    static constexpr auto first=static_cast<unsigned>(F::transceiver_radio);
    static constexpr auto last=static_cast<unsigned>(F::transceiver_gain);
    mutable std::array<ui::FieldState,last-first+1> states;
    mutable std::array<ui::FieldState,3> virtual_states;
    std::vector<ui::Option> monitor_outputs;
    const std::string initial_monitor;
    // Present only while the GUI has released the station's local speaker.
    std::optional<std::string> suspended_monitor;
    std::uint32_t spread_index=0;
    std::string pass_status,pass_detail;
    void attach_virtual();
    std::string modem,force="auto";
    satellite::ReceivePath receive_path_=satellite::ReceivePath::automatic;
    std::string tunnel_mode,tunnel_dial,tunnel_device;
    // Manual Tunnel audio belongs to its own listener. A moving USB profile
    // must never overwrite a fixed external receiver's dial or sound card.
    ui::FieldState tunnel_inputs{.selected="default",.options={{"default","Default audio device"}}};
    std::string tunnel_channel="left",tunnel_fixed_dial="0";
    bool tunnel_locked=false,tunnel_live=true,tunnel_manual_selected=false;
    std::string virtual_notice;
    bool offer_virtual=false,offer_guests=false;
    P page=P::console;
    bool running=false,lab=false,simple_mode=false;
    bool legacy_satellite() const;
    bool legacy_if_consumer() const;
    bool locked() const;
    bool direct() const;
    bool ats() const;
    std::uint64_t matrix_dial() const;
    OscillatorAccess oscillator_access() const;
    void reconcile();
    void set_dial(const std::string&);
public:
    Transceiver(fast_ui::Controller&,legacy_ui::Controller&,matrix_ui::Controller&,bool lab,
                bool native_stations=true,bool separate_windows=true,std::string speaker={});
    void enable_monitor(bool operating);
    static bool owns(F field) {return (field>=F::transceiver_radio&&field<=F::transceiver_gain)||
        (field>=F::transceiver_time_acceleration&&field<=F::transceiver_spread);}
    bool virtual_controls() const;
    void configure_virtual(virtual_radio::Radio) const;
    void pass_message(std::string status,std::string detail={}) {
        pass_status=std::move(status);
        pass_detail=std::move(detail);
    }
    void set_simple_mode(bool simple) {simple_mode=simple;}
    void view(const std::string& selected,P visible,bool live);
    void tunnel_profile(std::string mode,std::string dial,std::string device,bool locked,bool live=true);
    void set_tunnel_devices(const std::vector<audio::Device>&);
    bool tunnel_manual() const {return tunnel_manual_selected;}
    const std::string& tunnel_input() const {return tunnel_inputs.selected;}
    const std::string& tunnel_channels() const {return tunnel_channel;}
    std::uint64_t tunnel_shift() const;
    bool matrix_satellite() const {return force=="matrix";}
    bool observing() const {return modem=="legacy"&&matrix_satellite();}
    bool receive_path_visible() const {
        return (modem=="fast"&&legacy_satellite())||
               ((modem=="matrix"||modem=="legacy")&&(direct()||legacy_satellite()));
    }
    bool observing_tx() const;
    bool satellite() const {return modem=="tunnel"||matrix_satellite()||legacy_satellite();}
    std::optional<std::string> radio_audio() const;
    void route_audio();
    void check_oscillators();
    const ui::FieldState& field(F id) const;
    void select(F id,const std::string& value);
    void edit(F id,const std::string& value);
    void legacy_preset();
    void matrix_preset();
    ScaleFrame scale() const;
    std::string commit_offset();
    bool tune(const ScalePoint&);
};
}
