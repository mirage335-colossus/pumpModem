#pragma once
#include "datapump/tunnel/sonate_page.hpp"
#include "sonate_matched.hpp"
#include <deque>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

namespace datapump::tunnel::sonate {

inline constexpr double lower_sideband_hz=500,upper_sideband_hz=2800;

// One history per clock strategy. Character, two-block and whole-lane
// rankings remain separate even when a segment cannot stand alone.
using DirectPicks=std::array<Decision,coordinates>;
struct MatchedSegment {double end;std::array<DirectPicks,3> picks;};
std::pair<unsigned,std::size_t> clock_priority(const std::bitset<coordinates>& fresh,
                                              const std::deque<MatchedSegment>& prior);

// Internal recording diagnostics only. The public constructor always runs
// the integrated receiver. An isolated trial cannot become an app setting.
class PageReceiver;
enum class IfTrials { automatic, reference, history, coherent, matched, extended, adaptive };
struct IfComparison {
    static std::unique_ptr<PageReceiver> make(IfTrials);
    // Offline regeneration studies keep the original pilot and calendar.
    // Only the direct matched trial may use the experimental data letters.
    using Scorer=std::function<MatchedRanks(std::span<const std::complex<float>>,unsigned,float,bool)>;
    static std::unique_ptr<PageReceiver> compare(Scorer scorer,IfTrials trial=IfTrials::matched);
    static std::unique_ptr<PageReceiver> regenerated(std::array<std::uint8_t,4> transitions);
};

// One field and one RF view only. A Balanced pilot sweep also evaluates
// the Rapid marker, never the other profile's byte or lock decisions.
class PilotReuse {
    friend class Detector;
    std::vector<float> samples;
    double nominal=0;
    unsigned pilot=slots;
    float rapid_hz=0;
};

// Independent Rapid trials. They may share the RF scan on the same samples
// but never use another trial's pilot, timing, score or data decision.
enum class HistoryMode { power, coherent };
struct Fold { double hz; float score; };
struct HistoryField {
    std::array<Decision,4> lanes{};
    double center_hz=0;
    Fold fold{};
};
struct HistoryFit { double center_hz,delay,tone; };
// Both sidebands and carrier, before any local phase decision. Index zero
// retains the same public time as the first 48 kHz input sample.
std::vector<std::complex<float>> complex_if(std::span<const float> input,bool inverted,
                                            double center_hz);
// Two pilot views share one translation of the received field.
std::vector<float> long_reference(std::span<const std::complex<float>> side);
std::vector<float> pilot_reference(std::span<const std::complex<float>> side);
HistoryField search_history(std::span<const float> input,bool inverted,double origin,
                            unsigned pilot,HistoryMode mode,std::optional<HistoryFit> fit={},
                            std::optional<Fold> scan={});

} // namespace datapump::tunnel::sonate
