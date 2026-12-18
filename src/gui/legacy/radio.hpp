#pragma once
#include "../ui_contract.hpp"
#include "datapump/legacy/frequencies.hpp"
#include <array>
namespace datapump::gui::legacy_ui {
// This is the declared external oscillator. Audio samples stay at baseband.
class RadioPanel {
    using Fields=std::array<ui::FieldState,static_cast<std::size_t>(ui::Field::count)>;
public:
    explicit RadioPanel(Fields&);
    void edit(std::string dial);
    bool select(ui::Field,const std::string&);
    const legacy::Frequency* station() const {return station_;}
    legacy::TimePreset time_preset() const;
    void describe(double carrier);
    std::string frequency(double carrier) const;
private:
    Fields& fields_;
    const legacy::Frequency* station_=nullptr;
    ui::FieldState& field(ui::Field id) const {return fields_[static_cast<std::size_t>(id)];}
    void list();
    void load(const legacy::Frequency&,std::string);
};
}
