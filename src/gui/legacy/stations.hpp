#pragma once
#include "qth.hpp"
#include "world_map.hpp"
#include "../ui_contract.hpp"
#include <array>
#include <deque>
#include <span>
#include <string>

namespace datapump::gui::legacy_ui {
// Session-local observations. The map never infers an operator's position,
// geocodes received text or feeds station names back into the decoder.
class Stations {
public:
    using Fields=std::array<ui::FieldState,static_cast<std::size_t>(ui::Field::count)>;
    explicit Stations(Fields&);
    static ui::Field source(legacy::Mode);
    void receive(legacy::Config,std::string_view text,std::string_view key={},std::string_view filename={});
    void clear();
    bool empty() const {return reports_.empty();}
    bool toggle(ui::Field,bool);
    void block_unsigned(bool);
    bool select(std::string_view id);
    bool click(unsigned x,unsigned y,unsigned width,unsigned height,std::uint64_t revision);
    template<class Trusted>void refresh_trust(Trusted trusted) {
        for(auto& report:reports_)if(!report.key.empty()&&!trusted(report.key)) {
            report.key.clear();report.filename.clear();dirty_=true;
        }
    }
    bool publish();
    std::span<const MapPoint> points() const {return points_;}
    BitmapSource bitmap() const {return world_map(points_);}
    std::uint64_t revision() const {return revision_;}
    std::string caption() const;
private:
    struct Report {
        Qth qth;
        legacy::Config config;
        std::string id,utc,key,filename;
    };
    Fields& fields_;
    std::deque<Report> reports_;
    std::vector<MapPoint> points_;
    std::uint64_t revision_=0,next_id_=0;
    bool dirty_=true,blocked_=false;
    std::string selected_;
    ui::FieldState& field(ui::Field id) const {return fields_[static_cast<std::size_t>(id)];}
    bool visible(const Report&) const;
};
}
