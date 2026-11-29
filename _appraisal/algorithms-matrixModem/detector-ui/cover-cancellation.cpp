#include "cover-cancellation.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <limits>
#include <vector>

namespace matrix_detector_mockup {
namespace {

using Complex = std::complex<double>;
using Index = std::ptrdiff_t;

constexpr int delay_limit = 256;
constexpr Index group_size = 2048;
constexpr Index tracking_size = 512;
constexpr Index search_segment = 128;
constexpr Index tile_size = 64;
constexpr Index fit_side_samples = 512;
constexpr Index held_out_guard = 8;
constexpr std::size_t features_per_path = 10;
constexpr std::size_t max_features = 2 * features_per_path;
constexpr double acquisition_coherence = .20;
constexpr double echo_coherence = .11;
constexpr double acquisition_contrast = 2.15;
constexpr double residual_fraction = .50;
constexpr double ridge_fraction = .002;
constexpr std::size_t maximum_samples = 1 << 20;

using Features = std::array<Complex, max_features>;
using Gram = std::array<Features, max_features>;

Complex reference_at(std::span<const IqSample> reference, Index i) {
    return i >= 0 && i < static_cast<Index>(reference.size()) ? Complex(reference[i]) : Complex{};
}

struct DelayFit {
    std::array<int, 2> lag{};
    std::array<double, 2> rate{}; // radians per sample
    std::size_t path_count{};
};

DelayFit acquire(std::span<const IqSample> received, std::span<const IqSample> reference,
                 Index begin, Index end) {
    if (end - begin < 2 * search_segment) return {};
    std::array<double, 2 * delay_limit + 1> coherence{};
    std::array<std::array<double, 2 * delay_limit + 1>, 2> halves{};
    double observed_power = 0.;
    for (Index i = begin; i < end; i += 2) observed_power += std::norm(Complex(received[i]));
    if (observed_power == 0.) return {};

    // Average coherent evidence over short subapertures so a rotating echo
    // cannot disappear merely because its phase winds across the entire group.
    for (int lag = -delay_limit; lag <= delay_limit; ++lag) {
        auto& leading = halves[0][lag + delay_limit];
        auto& trailing = halves[1][lag + delay_limit];
        for (Index segment = begin; segment < end; segment += search_segment) {
            Complex projection{};
            double reference_power = 0.;
            for (Index i = segment; i < std::min(segment + search_segment, end); i += 2) {
                const auto x = reference_at(reference, i - lag);
                projection += std::conj(x) * Complex(received[i]);
                reference_power += std::norm(x);
            }
            if (reference_power > 0.) {
                auto& half = segment - begin < (end - begin) / 2 ? leading : trailing;
                half += std::norm(projection) / reference_power;
            }
        }
        coherence[lag + delay_limit] = (leading + trailing) / observed_power;
    }
    const auto strongest = std::max_element(coherence.begin(), coherence.end());
    auto typical = coherence;
    std::nth_element(typical.begin(), typical.begin() + delay_limit, typical.end());
    // Compare to a typical in-search lag as well as requiring absolute fits.
    // This protects the narrow grids whose short-window noise correlations are
    // intrinsically larger because fewer independent dimensions are present.
    if (*strongest < std::max(acquisition_coherence, acquisition_contrast * typical[delay_limit])) return {};
    DelayFit result{{static_cast<int>(strongest - coherence.begin()) - delay_limit, 0}, {}, 1};
    double second = std::max(echo_coherence, 1.5 * typical[delay_limit]);
    for (int lag = -delay_limit; lag <= delay_limit; ++lag) {
        const auto score = coherence[lag + delay_limit];
        if (std::abs(lag - result.lag[0]) < 5 || score <= second) continue;
        second = score;
        result.lag[1] = lag;
        result.path_count = 2;
    }
    // Both disjoint supports need a correlation peak near one of the proposed
    // paths. Allow eight samples for shifts of a blended narrowband peak.
    // A single unusually similar segment is insufficient.
    for (const auto& half : halves) {
        const auto peak = std::max_element(half.begin(), half.end());
        const int lag = static_cast<int>(peak - half.begin()) - delay_limit;
        const auto retained = std::span(result.lag).first(result.path_count);
        if (*peak == 0. || std::none_of(retained.begin(), retained.end(), [lag](int d) {
                return std::abs(d - lag) <= 8;
            })) return {};
    }
    return result;
}

Features features_at(std::span<const IqSample> reference, const DelayFit& delays, Index sample,
                     double center, double radius) {
    Features x{};
    const double offset = sample - center;
    const double time = offset / radius;
    const double curvature = .5 * (3. * time * time - 1.);
    const double cubic = .5 * time * (5. * time * time - 3.);
    for (std::size_t path = 0; path < delays.path_count; ++path) {
        const Index start = sample - delays.lag[path];
        auto* feature = x.data() + path * features_per_path;
        const auto rotate = std::polar(1., offset * delays.rate[path]);
        for (int tap = -2; tap <= 2; ++tap) feature[tap + 2] = rotate * reference_at(reference, start + tap);
        feature[5] = time * feature[1];
        feature[6] = time * feature[2];
        feature[7] = time * feature[3];
        feature[8] = curvature * feature[2];
        feature[9] = cubic * feature[2];
    }
    return x;
}

bool solve_ridge(Gram& lower, Features& coefficients, std::size_t dimension) {
    double energy = 0.;
    for (std::size_t i = 0; i < dimension; ++i) energy += lower[i][i].real();
    const double ridge = ridge_fraction * energy / dimension;
    if (!(ridge > 0.)) return false;
    for (std::size_t i = 0; i < dimension; ++i) {
        lower[i][i] += ridge;
        for (std::size_t j = 0; j <= i; ++j) {
            auto entry = lower[i][j];
            for (std::size_t k = 0; k < j; ++k) entry -= lower[i][k] * std::conj(lower[j][k]);
            if (i == j) {
                if (!(entry.real() > 0.)) return false;
                lower[i][i] = std::sqrt(entry.real());
            } else {
                lower[i][j] = entry / lower[j][j].real();
            }
        }
    }
    for (std::size_t i = 0; i < dimension; ++i) {
        for (std::size_t j = 0; j < i; ++j) coefficients[i] -= lower[i][j] * coefficients[j];
        coefficients[i] /= lower[i][i].real();
    }
    for (std::size_t i = dimension; i-- > 0;) {
        for (std::size_t j = i + 1; j < dimension; ++j) coefficients[i] -= std::conj(lower[j][i]) * coefficients[j];
        coefficients[i] /= lower[i][i].real();
    }
    return true;
}

void fit_phase_rates(std::span<const IqSample> received, std::span<const IqSample> reference,
                     Index begin, Index end, DelayFit& delays) {
    std::array<Complex, 2> cross{}, previous{};
    std::array<double, 2> magnitude{};
    bool have_previous = false;
    for (Index left = begin; left + search_segment <= end; left += search_segment) {
        Gram gram{};
        Features coefficients{};
        for (Index sample = left; sample < left + search_segment; ++sample) {
            std::array<Complex, 2> x{};
            for (std::size_t i = 0; i < delays.path_count; ++i)
                x[i] = reference_at(reference, sample - delays.lag[i]);
            for (std::size_t i = 0; i < delays.path_count; ++i) {
                coefficients[i] += std::conj(x[i]) * Complex(received[sample]);
                for (std::size_t j = 0; j <= i; ++j) gram[i][j] += std::conj(x[i]) * x[j];
            }
        }
        if (!solve_ridge(gram, coefficients, delays.path_count)) {
            have_previous = false;
            continue;
        }
        for (std::size_t i = 0; i < delays.path_count; ++i) {
            if (have_previous) {
                const auto difference = coefficients[i] * std::conj(previous[i]);
                cross[i] += difference;
                magnitude[i] += std::abs(difference);
            }
            previous[i] = coefficients[i];
        }
        have_previous = true;
    }
    for (std::size_t i = 0; i < delays.path_count; ++i) {
        if (magnitude[i] > 0. && std::abs(cross[i]) >= .75 * magnitude[i]) {
            delays.rate[i] = std::arg(cross[i]) / search_segment;
        }
    }
}

struct TileEnergy {
    double before{};
    double after{};
};

TileEnergy predict_tile(std::span<const IqSample> received, std::span<const IqSample> reference,
                         const DelayFit& delays, Index begin, Index end,
                         std::span<IqSample> prediction) {
    const auto dimension = delays.path_count * features_per_path;
    const double center = .5 * (begin + end - 1.);
    const double radius = .5 * (end - begin) + held_out_guard + fit_side_samples;
    const auto features = [&](Index sample) {
        return features_at(reference, delays, sample, center, radius);
    };
    Gram lower{};
    Features coefficients{};
    const auto accumulate = [&](Index left, Index right) {
        for (Index sample = left; sample < right; ++sample) {
            const auto x = features(sample);
            const Complex y = received[sample];
            for (std::size_t i = 0; i < dimension; ++i) {
                const auto conj = std::conj(x[i]);
                coefficients[i] += conj * y;
                for (std::size_t j = 0; j <= i; ++j) lower[i][j] += conj * x[j];
            }
        }
    };
    // The whole output tile is withheld from the fit, including a short
    // separation on either side for correlation introduced by the DATA FIR.
    accumulate(std::max<Index>(0, begin - held_out_guard - fit_side_samples), begin - held_out_guard);
    accumulate(end + held_out_guard, std::min<Index>(received.size(), end + held_out_guard + fit_side_samples));
    if (!solve_ridge(lower, coefficients, dimension)) return {};

    TileEnergy energy;
    for (Index sample = begin; sample < end; ++sample) {
        const auto x = features(sample);
        Complex estimate{};
        for (std::size_t i = 0; i < dimension; ++i) estimate += x[i] * coefficients[i];
        prediction[sample] = static_cast<IqSample>(estimate);
        const Complex y = received[sample];
        energy.before += std::norm(y);
        energy.after += std::norm(y - Complex(prediction[sample]));
    }
    return energy;
}

} // namespace

bool cancel_received_cover(std::span<IqSample> received, std::span<const IqSample> reference,
                           CoverCancellationReport& report) {
    report = {};
    if (received.size() != reference.size() || received.size() > maximum_samples) return false;
    double peak = 0.;
    for (std::size_t i = 0; i < reference.size(); ++i) {
        const double power = std::norm(Complex(reference[i]));
        if (!std::isfinite(power) || !std::isfinite(std::norm(Complex(received[i])))) return false;
        peak = std::max(peak, power);
    }
    if (peak == 0.) return true;

    const Index samples = static_cast<Index>(reference.size());
    const auto has_signal = [threshold = peak * 1e-6](IqSample sample) {
        return std::norm(Complex(sample)) > threshold;
    };
    const Index first = std::max<Index>(0, std::find_if(reference.begin(), reference.end(), has_signal) -
                                          reference.begin() - delay_limit);
    const Index last = std::min<Index>(samples, samples + delay_limit -
        (std::find_if(reference.rbegin(), reference.rend(), has_signal) - reference.rbegin()));

    static_assert(cover_cancellation_lookahead_samples >= std::size_t(group_size - 1));
    static_assert(group_size % tracking_size == 0 && tracking_size % tile_size == 0);
    static_assert(cover_cancellation_lookahead_samples >=
        std::size_t(tile_size + held_out_guard + fit_side_samples - 1));
    report.lookahead_samples = cover_cancellation_lookahead_samples;
    std::vector<IqSample> prediction(received.size());
    double before = 0., after = 0.;
    for (Index begin = first; begin < last; begin += group_size) {
        const Index end = std::min(begin + group_size, last);
        const auto acquisition = acquire(received, reference, begin, end);
        if (!acquisition.path_count) {
            report.rejected_windows += (end - begin + tile_size - 1) / tile_size;
            continue;
        }
        for (Index segment = begin; segment < end; segment += tracking_size) {
            const Index segment_end = std::min(segment + tracking_size, end);
            auto delays = acquisition;
            // Track rotation on a neighboring interval so neither its phase
            // fit nor the fine coefficients can use the output tile samples.
            const Index phase_begin = segment == begin ? segment_end : segment - tracking_size;
            const Index phase_end = segment == begin ? std::min(phase_begin + tracking_size, end) : segment;
            fit_phase_rates(received, reference, phase_begin, phase_end, delays);
            for (Index tile = segment; tile < segment_end; tile += tile_size) {
                const Index tile_end = std::min(tile + tile_size, segment_end);
                const auto energy = predict_tile(received, reference, delays, tile, tile_end, prediction);
                if (energy.before > 0. && energy.after < residual_fraction * energy.before) {
                    if (report.fitted_windows == 0) report.acquisition_delay_samples = delays.lag[0];
                    ++report.fitted_windows;
                } else {
                    ++report.rejected_windows;
                    std::fill(prediction.begin() + tile, prediction.begin() + tile_end, IqSample{});
                }
            }
        }
    }
    for (Index i = first; i < last; ++i) {
        before += std::norm(Complex(received[i]));
        received[i] -= prediction[i];
        after += std::norm(Complex(received[i]));
    }
    if (before > 0.) report.predicted_suppression_db = 10. * (std::log10(before) -
        std::log10(std::max(after, std::numeric_limits<double>::min())));
    return true;
}

} // namespace matrix_detector_mockup
