#include "blind-helper.hpp"

#include "search_fft.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <vector>

namespace matrix_detector_mockup {
namespace {

using Sample = std::complex<float>;
using Complex = std::complex<double>;
namespace native_fft = datapump::modem::detail::search_fft;

constexpr double sample_rate = 3200.;
constexpr double tau = 2. * std::numbers::pi;
constexpr std::array pilot_hz{-1000., 1250.};
constexpr double separation = pilot_hz[1] - pilot_hz[0];
constexpr std::size_t capture_limit = 8 * 32768;
constexpr int survey_size = 1024;
constexpr int survey_stride = 256;
constexpr double survey_bin_hz = sample_rate / survey_size;
constexpr int phase_window = 512;
constexpr int phase_stride = 256;
constexpr int edge_probe = 128;
constexpr int gate_samples = 13;
constexpr double gate_duration = 12.8; // Canonical Helper leading ramp, 4 ms.
constexpr std::size_t minimum_pair_run = 3;
constexpr std::size_t rearm_windows = 10;
constexpr double survey_contrast = 24.;
constexpr double phase_contrast = 8.;
constexpr std::size_t fit_duration = 8 * 3200;

bool finite(Sample sample) {
    return std::isfinite(sample.real()) && std::isfinite(sample.imag());
}

template<std::size_t N>
const auto& hann() {
    static const auto values = [] {
        std::array<double, N> result{};
        for (std::size_t i = 0; i < N; ++i) result[i] = .5 - .5 * std::cos(tau * (i + .5) / N);
        return result;
    }();
    return values;
}

double median(std::span<double> values) {
    auto middle = values.begin() + values.size() / 2;
    std::nth_element(values.begin(), middle, values.end());
    return *middle;
}

struct SurveyPair {
    std::size_t start{};
    double carrier{};
    double contrast{};
};

double fractional_bin(double left, double center, double right) {
    if (!(left > 0. && center > 0. && right > 0.)) return 0.;
    left = std::log(left);
    center = std::log(center);
    right = std::log(right);
    const double curvature = left + right - 2. * center;
    return curvature < 0. ? std::clamp(.5 * (left - right) / curvature, -.5, .5) : 0.;
}

std::optional<SurveyPair> survey_pair(std::span<const Sample> iq, std::size_t start,
                                     const BlindHelperConfig& config, const native_fft::FloatPlan& plan) {
    std::array<Sample, survey_size> transformed{};
    const auto& weights = hann<survey_size>();
    double input_power = 0.;
    for (int i = 0; i < survey_size; ++i) {
        const auto sample = iq[start + i];
        if (!finite(sample)) return {};
        input_power += std::norm(Complex(sample));
        transformed[i] = sample * static_cast<float>(weights[i]);
    }
    if (!(input_power > 0.) || !std::isfinite(input_power)) return {};
    native_fft::fft(transformed, false, plan);
    const auto power = [&](int bin) {
        return std::norm(Complex(transformed[(bin + survey_size) % survey_size]));
    };
    constexpr std::array centers{-320, 400};
    const int radius = static_cast<int>(std::ceil((config.maximum_carrier_hz +
        1250. * config.maximum_clock_ppm * 1e-6) / survey_bin_hz)) + 1;
    std::array<double, 2> floor{};
    for (std::size_t p = 0; p < centers.size(); ++p) {
        std::array<double, 20> side{};
        for (int i = 0; i < 10; ++i) {
            const int offset = radius + 4 + i;
            side[2 * i] = power(centers[p] - offset);
            side[2 * i + 1] = power(centers[p] + offset);
        }
        floor[p] = std::max(median(side), input_power * 1e-10);
    }
    const double differential_limit = 2. + separation * config.maximum_clock_ppm * 1e-6;
    const int nearby = static_cast<int>(std::ceil(differential_limit / survey_bin_hz)) + 1;
    SurveyPair best{};
    for (int low = -radius; low <= radius; ++low) {
        const int bin = centers[0] + low;
        const double raw = power(bin);
        const double left = power(bin - 1), right = power(bin + 1);
        const double low_contrast = raw / floor[0];
        if (!(low_contrast > survey_contrast && raw >= left && raw >= right)) continue;
        const double low_offset = (low + fractional_bin(left, raw, right)) * survey_bin_hz;
        for (int high = std::max(-radius, low - nearby); high <= std::min(radius, low + nearby); ++high) {
            const int other = centers[1] + high;
            const double peak = power(other);
            const double previous = power(other - 1), next = power(other + 1);
            const double contrast = std::min(low_contrast, peak / floor[1]);
            if (!(contrast > std::max(survey_contrast, best.contrast) && peak >= previous && peak >= next)) continue;
            const double high_offset = (high + fractional_bin(previous, peak, next)) * survey_bin_hz;
            if (!(std::abs(high_offset - low_offset) <= differential_limit)) continue;
            const double carrier = .5 * (low_offset + high_offset);
            if (std::abs(carrier) <= config.maximum_carrier_hz + survey_bin_hz)
                best = {start, carrier, contrast};
        }
    }
    if (!(best.contrast > 0.)) return {};
    return best;
}

double gate(double sample) {
    const double x = std::clamp(sample / gate_duration, 0., 1.);
    return x * x * x * (10. + x * (-15. + 6. * x));
}

struct EdgeFit {
    double onset{};
    std::size_t ready{};
};

std::optional<double> fit_gate(std::span<const Sample> iq, std::size_t lo, std::size_t hi,
                               std::size_t end, double carrier) {
    if (lo >= hi || hi + gate_samples + 32 > end || end > iq.size()) return {};
    const auto size = end - lo;
    std::vector<std::array<Complex, 2>> mixed(size), prefix(size + 1);
    std::array<Complex, 2> phase{Complex{1., 0.}, Complex{1., 0.}}, step;
    for (std::size_t p = 0; p < pilot_hz.size(); ++p)
        step[p] = std::polar(1., -tau * (pilot_hz[p] + carrier) / sample_rate);
    for (std::size_t i = 0; i < size; ++i) {
        if (!finite(iq[lo + i])) return {};
        for (std::size_t p = 0; p < pilot_hz.size(); ++p) {
            mixed[i][p] = Complex(iq[lo + i]) * phase[p];
            phase[p] *= step[p];
            prefix[i + 1][p] = prefix[i][p] + mixed[i][p];
        }
    }
    const auto score = [&](double offset) {
        const auto first = static_cast<std::size_t>(std::ceil(offset));
        const auto steady = static_cast<std::size_t>(std::ceil(offset + gate_duration));
        std::array<Complex, 2> projection;
        for (std::size_t p = 0; p < pilot_hz.size(); ++p)
            projection[p] = prefix[size][p] - prefix[steady][p];
        double energy = static_cast<double>(size - steady);
        for (std::size_t i = first; i < steady; ++i) {
            const double w = gate(i - offset);
            energy += w * w;
            for (std::size_t p = 0; p < pilot_hz.size(); ++p) projection[p] += w * mixed[i][p];
        }
        return (std::norm(projection[0]) + std::norm(projection[1])) / energy;
    };
    double best = 0., maximum = -1.;
    for (std::size_t i = 0; i <= 4 * (hi - lo); ++i) {
        const double offset = .25 * i;
        const double value = score(offset);
        if (value > maximum) {
            best = offset;
            maximum = value;
        }
    }
    return lo + best;
}

std::array<Complex, 2> project(std::span<const Sample> iq, std::size_t start,
                              std::size_t count, double carrier, bool taper) {
    std::array<Complex, 2> projected{}, phase, step;
    for (std::size_t p = 0; p < pilot_hz.size(); ++p) {
        const double cycles = -(pilot_hz[p] + carrier) / sample_rate;
        phase[p] = std::polar(1., tau * std::remainder(cycles * start, 1.));
        step[p] = std::polar(1., tau * cycles);
    }
    const auto& weights = hann<phase_window>();
    const double normalizer = taper ? 2. / count : 1. / count;
    for (std::size_t i = 0; i < count; ++i) {
        if (!finite(iq[start + i])) return {Complex{INFINITY, 0.}, Complex{INFINITY, 0.}};
        const Complex sample = Complex(iq[start + i]) * (taper ? weights[i] : 1.);
        for (std::size_t p = 0; p < pilot_hz.size(); ++p) {
            projected[p] += sample * phase[p];
            phase[p] *= step[p];
        }
    }
    for (auto& value : projected) value *= normalizer;
    return projected;
}

std::optional<EdgeFit> locate_edge(std::span<const Sample> iq, std::size_t first, double carrier) {
    const auto earliest = std::max<std::size_t>(edge_probe, first > survey_stride ? first - survey_stride : 0);
    const auto latest = first + survey_size;
    const auto coarse_end = latest + survey_stride;
    const auto coarse = fit_gate(iq, earliest, latest, coarse_end, carrier);
    if (!coarse) return {};
    const auto center = static_cast<std::size_t>(*coarse);
    const auto lo = std::max<std::size_t>(edge_probe, center > 48 ? center - 48 : 0);
    const auto hi = center + 48;
    const auto fine_end = hi + edge_probe + gate_samples;
    const auto fitted = fit_gate(iq, lo, hi, fine_end, carrier);
    if (!fitted) return {};
    const auto onset = static_cast<std::size_t>(std::floor(*fitted));
    const auto before = project(iq, onset - edge_probe, edge_probe, carrier, false);
    const auto after = project(iq, onset + gate_samples, edge_probe, carrier, false);
    for (std::size_t p = 0; p < pilot_hz.size(); ++p) {
        const double present = std::norm(after[p]);
        if (!(std::isfinite(present) && present > 4. * std::norm(before[p]))) return {};
    }
    return EdgeFit{*fitted, std::max(coarse_end, fine_end)};
}

struct FrequencyGroup {
    double time{};
    double common{};
    double differential{};
};

struct PhaseTrack {
    double carrier{};
    double drift{};
    double clock_ppm{};
    std::size_t observations{};
    std::size_t ready{};
    bool clock_reliable{};
    double clock_scatter_ppm{};
};

std::vector<FrequencyGroup> phase_groups(std::span<const Sample> iq, double reference, std::size_t first,
                                          double coarse, std::size_t& observations) {
    constexpr std::size_t group_strides = 10;
    const auto last = first + fit_duration;
    std::vector<FrequencyGroup> groups;
    std::optional<std::array<Complex, 2>> previous;
    FrequencyGroup group{};
    std::size_t strides = 0, contributions = 0;
    for (std::size_t start = first; start + phase_window <= last; start += phase_stride) {
        const auto aperture = iq.subspan(start, phase_window);
        const auto line = project(iq, start, phase_window, coarse, true);
        double input_power = 0.;
        for (Sample value : aperture) input_power += std::norm(Complex(value));
        const double floor = input_power / (phase_window * (phase_window / 1.5));
        const bool valid = std::all_of(line.begin(), line.end(), [floor](Complex value) {
            const auto power = std::norm(value);
            return std::isfinite(power) && power > phase_contrast * floor;
        });
        if (valid && previous) {
            constexpr double phase_to_hz = sample_rate / (tau * phase_stride);
            const double low = phase_to_hz * std::arg(line[0] * std::conj((*previous)[0]));
            const double high = phase_to_hz * std::arg(line[1] * std::conj((*previous)[1]));
            if (std::abs(low) < 4.5 && std::abs(high) < 4.5) {
                group.time += (start + .5 * (phase_window - phase_stride) - reference) / sample_rate;
                group.common += .5 * (high + low);
                group.differential += high - low;
                ++observations;
                ++contributions;
            }
        }
        if (valid) previous = line;
        else previous.reset();
        if (++strides == group_strides) {
            if (contributions >= group_strides / 2) {
                const double inv = 1. / contributions;
                groups.push_back({group.time * inv, group.common * inv, group.differential * inv});
            }
            group = {};
            strides = 0;
            contributions = 0;
        }
    }
    return groups;
}

std::optional<PhaseTrack> fit_phase_track(std::span<const Sample> iq, double reference, bool onset_observed,
                                          double coarse, const BlindHelperConfig& config) {
    // A short capture does not substitute a shorter fitting rule. A copy of
    // the IQ prefix through ready must reproduce this same estimate.
    const auto first = static_cast<std::size_t>(std::ceil(reference)) + (onset_observed ? gate_samples : 0);
    PhaseTrack track;
    track.ready = first + fit_duration;
    if (track.ready > iq.size()) return {};
    const auto groups = phase_groups(iq, reference, first, coarse, track.observations);
    if (groups.size() < 2) return {};
    std::vector<double> values;
    values.reserve(groups.size());
    for (const auto& value : groups) values.push_back(value.differential);
    const double differential = median(values);
    for (std::size_t i = 0; i < values.size(); ++i)
        values[i] = std::abs(groups[i].differential - differential);
    const double spread = median(values);
    const double ppm = 1e6 * (separation / (separation + differential) - 1.);
    track.clock_scatter_ppm = 1e6 * spread / separation;
    // Time-varying differential path phase can imitate a sample-rate error.
    // Keep the declared nominal clock when this short record cannot separate them.
    track.clock_reliable = groups.size() >= 4 && spread < .15 && std::abs(ppm) <= config.maximum_clock_ppm;
    if (track.clock_reliable) track.clock_ppm = ppm;

    for (std::size_t i = 0; i < values.size(); ++i) values[i] = groups[i].common;
    const double common = median(values);
    for (std::size_t i = 0; i < values.size(); ++i) values[i] = std::abs(groups[i].common - common);
    const double common_spread = median(values);
    double sum_time = 0., sum_frequency = 0., sum_t2 = 0., sum_tf = 0.;
    unsigned accepted = 0;
    for (const auto& group : groups) {
        if (std::abs(group.common - common) > std::max(.15, 4. * common_spread)) continue;
        sum_time += group.time;
        sum_frequency += group.common;
        sum_t2 += group.time * group.time;
        sum_tf += group.time * group.common;
        ++accepted;
    }
    double intercept = common;
    if (accepted >= 4) {
        const double denominator = sum_t2 - sum_time * sum_time / accepted;
        if (denominator > 0.) {
            const double slope = (sum_tf - sum_time * sum_frequency / accepted) / denominator;
            const double candidate = (sum_frequency - slope * sum_time) / accepted;
            for (std::size_t i = 0; i < values.size(); ++i)
                values[i] = std::abs(groups[i].common - (candidate + slope * groups[i].time));
            if (median(values) < .12 && std::abs(slope) < .5) {
                track.drift = slope;
                intercept = candidate;
            }
        }
    }
    const double scale = 1. + track.clock_ppm * 1e-6;
    track.carrier = coarse + intercept + .5 * (pilot_hz[0] + pilot_hz[1]) * (1. - 1. / scale);
    if (!(std::abs(track.carrier) <= config.maximum_carrier_hz)) return {};
    return track;
}

} // namespace

std::optional<BlindHelperAcquisition> acquire_blind_helper(
    std::span<const Sample> iq, const BlindHelperConfig& config) {
    if (iq.size() < 3 * survey_size || iq.size() > capture_limit ||
        !(config.maximum_carrier_hz > 0. && config.maximum_carrier_hz <= 100.) ||
        !(config.maximum_clock_ppm >= 0. && config.maximum_clock_ppm <= 1000.)) return {};

    const native_fft::FloatPlan plan(survey_size);
    std::array<SurveyPair, minimum_pair_run> run{};
    std::size_t count = 0, quiet_windows = 0;
    bool attempted_pair = false;
    std::optional<BlindHelperAcquisition> result;
    for (std::size_t start = 0; start + survey_size <= iq.size(); start += survey_stride) {
        const auto pair = survey_pair(iq, start, config, plan);
        if (result) {
            const double time = (start + .5 * survey_size - result->onset_samples) / sample_rate;
            const double predicted = result->carrier_hz + result->drift_hz_per_s * time;
            if (pair && std::abs(pair->carrier - predicted) <= survey_bin_hz + 1.)
                result->track_end_sample = start + survey_size;
            continue;
        }
        if (!pair) {
            count = 0;
            if (++quiet_windows >= rearm_windows) attempted_pair = false;
            continue;
        }
        quiet_windows = 0;
        if (attempted_pair) continue;
        if (count && std::abs(pair->carrier - run[count - 1].carrier) > 4.) count = 0;
        run[count++] = *pair;
        if (count < run.size()) continue;
        count = 0;
        attempted_pair = true;
        std::array<double, minimum_pair_run> offsets{};
        for (std::size_t p = 0; p < offsets.size(); ++p) offsets[p] = run[p].carrier;
        const double coarse = median(offsets);
        const auto edge = locate_edge(iq, run.front().start, coarse);
        // A pair already present at capture start can still supply an RF
        // reference. Only a verified leading gate is reported as an edge.
        const double reference = edge ? edge->onset : static_cast<double>(run.front().start);
        const auto fit = fit_phase_track(iq, reference, edge.has_value(), coarse, config);
        if (!fit) continue;
        result = BlindHelperAcquisition{reference, fit->clock_ppm, fit->carrier, fit->drift,
            std::max({start + survey_size, edge ? edge->ready : 0, fit->ready}),
            fit->observations, start + survey_size, fit->clock_reliable, fit->clock_scatter_ppm, edge.has_value()};
    }
    return result;
}

} // namespace matrix_detector_mockup
