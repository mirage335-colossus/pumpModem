#pragma once
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <random>
#include <vector>

namespace datapump::gui::recovery_ui {

enum class Bands { amateur, extended, microwave };
bool eligible(unsigned target,Bands bands);
bool probe_allowed(unsigned target,Bands bands);
double ft_center(unsigned target);
struct Window {
    double low_hz,high_hz; // incoming RF, tone 0
    unsigned tiles;
};
Window window(unsigned target,Bands bands,double speed_km_s);
// A receive-session token only. It cannot be used to look up a
// spacecraft, make a probe or select an assumed translation.
inline constexpr unsigned discovery_target=std::numeric_limits<unsigned>::max()-1;
std::optional<Window> discovery_window(double center_hz,double width_hz,Bands bands);

enum class VisitKind { nominal, predicted, sweep, follow };
struct Visit {
    unsigned target;
    double dial_hz;
    VisitKind kind;
};
struct Coverage {
    unsigned visited=0, total=0, cycles=0;
};

// Only completed, uninterrupted capture visits advance the sweep ledger.
// Forecasts affect the receiver alone. Probe rotation and RNG are separate.
class Search {
public:
    Search(std::vector<unsigned> targets,Bands bands,double speed_km_s,std::uint32_t seed);
    unsigned target() const;
    Visit next(double predicted_speed,std::optional<double> follow_hz) const;
    void complete(const Visit&,bool candidate);
    Coverage coverage(unsigned target) const;
private:
    struct State {
        unsigned id;
        Window rf;
        std::vector<unsigned> order;
        unsigned step=0, tile=0, cycles=0;
    };
    std::vector<State> states_;
    std::size_t current_=0;
    std::mt19937 random_;
    bool revisit_=false;
};

struct Probe {unsigned target;double tone0_hz;};
class Probes {
public:
    Probes(std::vector<unsigned> targets,Bands bands,std::uint32_t seed);
    std::optional<Probe> take();
private:
    std::vector<unsigned> indices_;
    std::size_t current_=0;
    std::mt19937 random_;
    std::vector<double> previous_;
};

// One budget per physical radio, including stops and target changes.
// All timestamps are elapsed seconds, independent of the UTC slot clock.
struct Budget {
    double next=0;
    double remaining(double now) const;
    void charge(double ended,double keyed_seconds,double duty_percent);
};
}
