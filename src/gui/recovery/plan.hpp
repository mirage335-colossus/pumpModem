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
// Session token, never a catalog index. It carries no TX authorization.
inline constexpr unsigned discovery_target=std::numeric_limits<unsigned>::max()-1;
std::optional<Window> discovery_window(double center_hz,double width_hz,Bands bands);
struct ProbeWindow {
    double center_hz=0,width_hz=0;
    Bands bands=Bands::amateur;
    bool exclude_hf=true;
};
// A guarded FT4 tone-zero interval wholly inside the selected transmit
// window and radio-frequency class. The HF exclusion uses the conventional
// 30 MHz lower boundary of VHF.
std::optional<Window> probe_window(ProbeWindow);
// Picks varied tone-zero RF values inside one bounded operator window.
// Consecutive picks are guaranteed distinct without growing session state.
class DiscoveryProbes {
public:
    DiscoveryProbes(ProbeWindow,std::uint32_t seed);
    double take();
private:
    double low_=0,high_=0,last_=0;
    std::mt19937 random_;
};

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
