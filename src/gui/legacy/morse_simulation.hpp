#pragma once

#include "../ui_contract.hpp"
#include "datapump/execution.hpp"
#include "datapump/fast/simulation.hpp"
#include "datapump/legacy/monitor.hpp"
#include "datapump/legacy/practice.hpp"

#include <mutex>
#include <span>
#include <string>
#include <vector>

namespace datapump::gui::legacy_ui {
// One virtual receiver per round. Its sample clock is independent of the
// microphone, wall time and the rate at which the UI polls.
class MorseSimulation {
public:
    struct Progress {
        std::vector<legacy::MorseAlphabetWindow> windows;
        legacy::MonitorSnapshot rx;
        std::uint64_t seed=0,total=0;
        double seconds=0;
        bool done=false;
        std::string error;
    };
    explicit MorseSimulation(std::span<ui::FieldState> fields);
    bool selected() const;
    bool choose(ui::Field,std::string_view);
    void refresh(bool suite,bool editable);
    fast::SimulationSettings channel_settings() const;
    std::string description() const;
    void start(unsigned speed,unsigned pitch,unsigned squelch);
    Progress take();
    void stop();
private:
    std::span<ui::FieldState> fields_;
    ui::FieldState& field(ui::Field id) const {return fields_[static_cast<std::size_t>(id)];}
    bool speakers_=false;
    void preset(std::string_view);
    std::mutex mutex_;
    Progress progress_;
    execution::Task worker_; // joins before the worker's state is released
};
}
