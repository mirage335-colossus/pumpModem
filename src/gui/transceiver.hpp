#pragma once
#include "ui_contract.hpp"
#include <array>
#include <optional>
#include <string>

namespace datapump::gui {
namespace fast_ui {class Controller;}
namespace legacy_ui {class Controller;}
namespace matrix_ui {class Controller;}
struct ScalePoint;

// The visible modem is not necessarily the owner of the station. In particular,
// an observer never needs to release and reacquire a scheduled Matrix pass.
class Transceiver {
    using F=ui::Field;
    using P=ui::Page;
    fast_ui::Controller& fast;
    legacy_ui::Controller& legacy;
    matrix_ui::Controller& matrix;
    static constexpr auto first=static_cast<unsigned>(F::transceiver_radio);
    mutable std::array<ui::FieldState,static_cast<unsigned>(F::count)-first> states;
    std::string modem,force="auto";
    P page=P::console;
    bool running=false,lab=false;
    bool legacy_satellite() const;
    bool locked() const;
    bool direct() const;
    void reconcile();
    void set_dial(const std::string&);
public:
    Transceiver(fast_ui::Controller&,legacy_ui::Controller&,matrix_ui::Controller&,bool lab);
    static bool owns(F field) {return field>=F::transceiver_radio&&field<F::count;}
    void view(const std::string& selected,P visible,bool live);
    bool matrix_satellite() const {return force=="matrix";}
    bool observing() const {return modem=="legacy"&&matrix_satellite();}
    bool observing_tx() const;
    bool satellite() const {return matrix_satellite()||legacy_satellite();}
    std::optional<std::string> radio_audio() const;
    void route_audio();
    const ui::FieldState& field(F id) const;
    void select(F id,const std::string& value);
    void edit(F id,const std::string& value);
    void legacy_preset();
    void matrix_preset();
    std::optional<std::size_t> scale_index() const;
    double scale_hz() const;
    bool tune(const ScalePoint&);
};
}
