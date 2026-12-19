#pragma once
#include "datapump/legacy/monitor.hpp"
#include "datapump/legacy/practice.hpp"
#include <deque>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace datapump::gui::legacy_ui {
// UI-thread evaluator. Only the live or simulated browser stream enters
// observe(). The known sequence and practice clock never enter acquisition.
class MorseSuiteLog {
public:
    using Clock=legacy::MorsePractice::Clock;
    void start(unsigned pitch,bool repeat,std::string settings,
               std::optional<std::uint64_t> prior_loss_segment={},bool simulation=false);
    void begin_round(std::span<const legacy::MorseAlphabetWindow> windows,
                     std::optional<std::uint64_t> seed={});
    void simulation_time(std::uint64_t samples,double seconds);
    void observe(const legacy::MonitorSnapshot&,Clock::time_point playback);
    void interrupt(std::string reason,bool stopped);
    bool complete() const {return next_==cases_.size();}
    bool error() const {return error_;}
    bool repeat() const {return repeat_;}
    std::uint64_t round() const {return round_;}
    std::uint64_t revision() const {return revision_;}
    std::string totals() const;
    std::string text() const;
    std::string received() const;
private:
    struct Mark {
        double hz;
        std::int64_t offset;
        std::string text;
    };
    struct Case {
        legacy::MorseAlphabetWindow window;
        std::vector<Mark> marks;
        std::size_t bytes=0;
        bool overflow=false;
    };
    void finish(const Case&,std::string_view interrupted={},bool stopped=false);
    void append(std::string entry);
    unsigned pitch_=0;
    bool repeat_=false,error_=false,simulation_=false;
    std::uint64_t round_=0,completed_=0,passed_=0,failed_=0,omitted_=0,revision_=0;
    std::optional<std::uint64_t> segment_,prior_loss_segment_,seed_;
    std::string header_,ending_,timing_;
    std::deque<std::string> entries_;
    std::size_t bytes_=0,next_=0;
    std::vector<Case> cases_;
};
}
