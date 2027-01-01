#include "datapump/matrix/receiver.hpp"
#include "../dsp_cancelled.hpp"

#include "datapump/crypto.hpp"
#include "datapump/execution_resources.hpp"
#include "datapump/matrix/helper.hpp"
#include "matrix/assignment.hpp"
#include "matrix/carrier_correction.hpp"
#include "matrix/carrier_trajectory.hpp"
#include "matrix/coherent.hpp"
#include "matrix/coded_mfsk.hpp"
#include "matrix/guard_projection.hpp"
#include "matrix/interference.hpp"
#include "matrix/coherent_opening.hpp"
#include "matrix/coherent_tensor.hpp"
#include "matrix/energy_search.hpp"
#include "matrix/fractional.hpp"
#include "matrix/keyed_placement_tail.hpp"
#include "matrix/long_power.hpp"
#include "matrix/restart_scoring.hpp"
#include "matrix/statistical.hpp"
#include "matrix/strategy_costs.hpp"
#include "matrix/sub9_tail.hpp"
#include "matrix/tone_observation.hpp"
#include "search_fft.hpp"

#include "matrix/projection_device.hpp"
#if defined(DATAPUMP_MATRIX_CUDA_PROJECTION)
#include "matrix/projection_cuda.hpp"
#endif

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <deque>
#include <limits>
#include <mutex>
#include <numbers>
#include <unordered_map>
#include <utility>

namespace datapump::matrix {

bool detail::LongPower::device_candidate(const Search& search) noexcept {
#if defined(DATAPUMP_MATRIX_VULKAN)
    return !search.long_diffuse_translations && search.compute != Compute::cpu &&
           search.projection_compute != StageCompute::cpu;
#else
    (void)search;
    return false;
#endif
}

namespace {

using Clock = std::chrono::steady_clock;
using detail::Hypothesis;
using detail::projection_bins;
using modem::detail::search_fft::FloatPlan;
using modem::detail::search_fft::fft;

constexpr unsigned timing_step = cell_samples / 8;
constexpr unsigned max_starts = 16;
constexpr unsigned max_coarse_groups = 4;
// At 62.5 Bd a 4096-sample read exposes 32 adjacent coded groups.
// Give one lease that whole ready prefix when its UTC menu is shared.
constexpr unsigned max_mfsk_groups = 32;
constexpr unsigned default_track_steps = 4;
constexpr unsigned max_tolerant_track_steps = 16;
constexpr unsigned prefetch_row_limit = 128;
constexpr float bin_hz = float(sample_rate) / projection_bins;
constexpr float energy_reference = 6.7f;
constexpr float aided_coherent_cutoff = 22.f;
constexpr float statistical_cutoff = 10.f;
constexpr float power_cap = 8.f;
constexpr unsigned long_diffuse_nominal_plane = 1;
// For K >= 32, a projection error E <= median / (16 sqrt(K)) gives
// sqrt(K) * (sqrt(ln 2) + sqrt(8)) * E / (median - E) < 0.232
// after median scaling and radial clipping. Leave room for FP32 arithmetic.
constexpr float bounded_matrix_norm = .24f;
constexpr double tau = 2 * std::numbers::pi;
constexpr std::array<Sample, 4> undo_phase{{{1,0}, {0,-1}, {-1,0}, {0,1}}};

class LongScopeCapture {
public:
    struct Excerpt {
        std::uint64_t first_sample;
        std::array<Sample, cell_samples> samples{};
        std::size_t captured = 0;
    };

    LongScopeCapture(const Profile& profile, std::size_t retention)
        : stride_(profile.tone_samples() / 2), length_(profile.spacing_interval_samples()),
          retention_(retention), next_(stride_ / 2) {}

    void reset(std::uint64_t origin) {
        excerpts_.clear();
        next_ = origin + stride_ / 2;
    }

    // Valid input is contiguous until reset. Copy only the intersections
    // with the scheduled apertures, including ones split across pushes.
    void push(std::uint64_t first, std::span<const Sample> samples) {
        const auto end = first + samples.size();
        while (next_ < end) {
            if (excerpts_.empty() || excerpts_.back().first_sample != next_)
                excerpts_.emplace_back(next_);
            auto& excerpt = excerpts_.back();
            const auto offset = excerpt.first_sample + excerpt.captured - first;
            const auto count = std::min<std::uint64_t>(samples.size() - offset, length_ - excerpt.captured);
            std::ranges::copy(samples.subspan(offset, count), excerpt.samples.begin() + excerpt.captured);
            excerpt.captured += count;
            if (excerpt.captured != length_) break;
            next_ += stride_;
        }
        while (!excerpts_.empty() && end - excerpts_.front().first_sample > retention_)
            excerpts_.pop_front();
    }

    const Excerpt* latest(std::uint64_t first, std::uint64_t end) const {
        if (end - first < length_) return nullptr;
        const auto after = std::ranges::upper_bound(excerpts_, end - length_, {}, &Excerpt::first_sample);
        if (after == excerpts_.begin()) return nullptr;
        const auto& excerpt = *std::prev(after);
        return excerpt.first_sample >= first && excerpt.captured == length_ ? &excerpt : nullptr;
    }

private:
    const std::size_t stride_, length_, retention_;
    std::uint64_t next_;
    std::deque<Excerpt> excerpts_;
};

unsigned fft_bin(unsigned position, int shift = 0) {
    return unsigned(2 * (first_bin + int(position)) + shift) & (projection_bins - 1);
}

double seconds(Clock::time_point time) {
    return std::chrono::duration<double>(Clock::now() - time).count();
}

void add_work(Work& work, std::size_t units, double elapsed) {
    ++work.assignments;
    work.units += units;
    work.last_seconds = elapsed;
    work.total_seconds += elapsed;
}

void record_scoring_contention(ScoringContention& contention, const detail::assignment::Report& report) {
    ++contention.rounds;
    contention.completion_seconds += report.completion_seconds;
    contention.host_pause_seconds += report.paused_seconds;
    contention.quota_observed_rounds += report.quota_observed;
    contention.quota_throttled_rounds += report.throttled;
    contention.gpu_busy_sessions += report.gpu_busy_sessions;
}

void record(Work& work, Clock::time_point start, std::size_t units) {
    work.last_seconds = seconds(start);
    work.total_seconds += work.last_seconds;
    work.units += units;
    ++work.assignments;
}

std::pair<unsigned, unsigned> noise_reference_positions(const Profile& profile) {
    // A five-tone Sub9 allocation is too narrow to estimate the floor in
    // its own bins. Use the full centered reference band so diffuse DATA
    // and adjacent-bin energy do not normalize themselves away.
    if (profile.sub9()) return {0, grid_positions};
    return {profile.position_begin(), profile.position_extent()};
}

bool normalize(std::span<Sample, projection_bins> spectrum, const Profile& profile,
               bool complete_spectrum = true) {
    std::array<float, grid_positions> reference{};
    const auto [first, count] = noise_reference_positions(profile);
    for (unsigned p = 0; p < count; ++p)
        reference[p] = std::norm(spectrum[fft_bin(first + p)]);
    const auto median = reference.begin() + count / 2;
    std::nth_element(reference.begin(), median, reference.begin() + count);
    const float floor = std::max(*median / std::numbers::ln2_v<float>, 1.e-24f);
    float scale = 1 / std::sqrt(floor);
    // A nearly empty noise reference can occur alongside a large bin. Retain
    // amplitude ratios while keeping held-cell coherent sums squareable.
    if (scale > 1.e9f) {
        if (!complete_spectrum) return false;
        float component_peak = 1;
        for (const auto value : spectrum)
            component_peak = std::max({component_peak, std::abs(value.real()), std::abs(value.imag())});
        scale = std::min(scale, 1.e18f / component_peak);
    }
    for (auto& value : spectrum) value *= scale;
    return true;
}

enum class SpreadAperture { rolling_triangle, local_triangle, flat };

void spread_power(std::span<const float> power, std::span<float> wide, unsigned side_bins,
                  SpreadAperture aperture = SpreadAperture::rolling_triangle) {
    if (side_bins == 1 && aperture != SpreadAperture::flat) {
        for (unsigned bin = 0; bin < projection_bins; ++bin) {
            wide[bin] = .5f * power[bin] + .25f * (power[(bin + 2) % projection_bins] +
                                                   power[(bin + projection_bins - 2) % projection_bins]);
        }
        return;
    }
    const int n = int(side_bins) + 1;
    const bool flat = aperture == SpreadAperture::flat;
    const float gain = 1.f / (flat ? 2 * n - 1 : n * n);
    if (aperture != SpreadAperture::rolling_triangle) {
        // Wide-offset trajectories share an unshifted smoothed row on the
        // GPU. Sum in the same local order at each bin so smoothing before
        // and after a circular shift gives the same FP32 result.
        for (unsigned bin = 0; bin < projection_bins; ++bin) {
            float sum = (flat ? 1.f : float(n)) * power[bin];
            for (unsigned side = 1; side <= side_bins; ++side) {
                const auto left = (bin - 2 * side) & (projection_bins - 1);
                const auto right = (bin + 2 * side) & (projection_bins - 1);
                const float weight = flat ? 1.f : float(n - int(side));
                sum += weight * (power[left] + power[right]);
            }
            wide[bin] = sum * gain;
        }
        return;
    }
    // Two moving box sums form the triangular weights independently
    // on each FFT parity. Work remains linear in the number of bins.
    for (int parity = 0; parity < 2; ++parity) {
        float box = 0, triangle = 0;
        std::array<float, 17> boxes{};
        const auto bin_at = [&](int offset) { return unsigned(parity + 2 * offset) & (projection_bins - 1); };
        for (int i = 1 - n; i <= 0; ++i) box += power[bin_at(i)];
        for (int i = 0; i < n; ++i) {
            boxes[i] = box;
            triangle += box;
            box += power[bin_at(i + 1)] - power[bin_at(i + 1 - n)];
        }
        for (int i = 0; i < int(projection_bins / 2); ++i) {
            wide[bin_at(i)] = std::max(0.f, triangle * gain);
            auto& oldest = boxes[i % n];
            triangle += box - oldest;
            oldest = box;
            box += power[bin_at(i + n + 1)] - power[bin_at(i + 1)];
        }
    }
}

SpreadAperture rolling_aperture(const Profile& profile, const Search& search) {
    if (search.wide_offset_flat_spread) return SpreadAperture::flat;
    return profile.wide_offset_pool() ? SpreadAperture::local_triangle : SpreadAperture::rolling_triangle;
}

enum class Sub9Evidence { ordinary, contrast, noise_weighted };

struct Tile {
    std::vector<Sample> complex;
    std::vector<float> energy, spread, observed, coherent_gain;
    std::vector<float> contrast_energy, contrast_spread;
    std::vector<float> noise_weighted;
    // Radially clipped copy of complex with signed bins in ascending order,
    // for scoring adjacent carrier shifts in one pass.
    std::vector<float> clipped_real, clipped_imag;
    unsigned stride = 0;
};

struct Affine {
    float clock_ppm = 0;
    float drift = 0;
    bool operator==(const Affine&) const = default;
};

struct Peak {
    std::uint64_t start = 0;
    unsigned schedule = 0;
    unsigned word = 0;
    unsigned window = 0;
    double frequency = 0;
    float score = -std::numeric_limits<float>::infinity();
    float cutoff = 1;
    bool spread = false;
    double fractional_arrival = 0;
    Affine affine;
    bool statistical = false;
    bool helper_aided = false;
    unsigned long_wander_path = 0; // One-based; zero selects the stationary projection.
    unsigned long_diffuse_plane = long_diffuse_nominal_plane;
    bool carrier_score_bounded = false;
    unsigned restart_tone = 0;
    int restart_shift = 0;
    Sub9Evidence sub9_evidence = Sub9Evidence::ordinary;
    bool keyed_placement = false;
    bool opening_rejected = false;
    unsigned mfsk_tracking_bins = 0;
    unsigned mfsk_window = 0;
    bool so131_jumps = false;
    bool so131_tracks = false;
};

float ratio(const Peak& peak) {
    const auto score_ratio = peak.score / peak.cutoff;
    return peak.opening_rejected ? std::min(score_ratio, 1.f) : score_ratio;
}

struct OpeningFinalists {
    std::array<Peak, 3> peaks;

    void offer(const Peak& offered) {
        const auto ranked = ratio(offered);
        if (!(ranked > 1.f) || ranked <= ratio(peaks.back())) return;
        auto candidate = offered;
        // Neighboring timing and carrier trials often produce the same word
        // under the same address. Keep room for a distinct keyed candidate.
        for (auto& peak : peaks) {
            if (ratio(peak) <= 1.f || peak.word != candidate.word || peak.schedule != candidate.schedule) continue;
            if (ratio(peak) >= ratio(candidate)) return;
            peak = {};
            break;
        }
        for (auto& peak : peaks)
            if (ratio(candidate) > ratio(peak)) std::swap(candidate, peak);
    }
};

struct WanderPruning {
    std::size_t below_incumbent = 0, below_admission = 0;

    void add(std::size_t count, float threshold, float admission) {
        if (threshold > admission) below_incumbent += count;
        else below_admission += count;
    }
    void merge(const WanderPruning& other) {
        below_incumbent += other.below_incumbent;
        below_admission += other.below_admission;
    }
    std::size_t total() const { return below_incumbent + below_admission; }
};

struct LongWanderLane {
    std::vector<float> energy, spread;
    std::unique_ptr<float[]> grouped_power;
    std::array<std::vector<float>, 2> support_upper;
    Peak peak;
    WanderPruning pruning;
};

struct WanderShiftRange {
    unsigned path;
    int first_shift, last_shift;
};

struct LongWanderSearch {
    static constexpr std::size_t max_adaptive_rows = 4096;
    struct DeviceTile {
        std::vector<float> rows;
        std::vector<Hypothesis> hypotheses;
    };
    detail::CarrierTrajectoryGeometry geometry;
    std::size_t centers = 0;
    std::vector<LongWanderLane> lanes;
    std::vector<std::array<double, projection_bins>> means;
    std::vector<float> subrows;
    std::vector<float> adaptive_subrows;
    std::vector<std::uint32_t> bin_offsets;
    std::vector<WanderShiftRange> eligible;
    std::array<DeviceTile, detail::assignment::device_limit> devices;
    detail::assignment::Ledger ledger;
};

struct SearchPeaks {
    Peak energy, coherent, statistical, wander;
    // Keep these diagnostics out of the per-path carrier search scratch.
    std::optional<CoherentOpeningEvidence> coherent_opening{};
};

struct CoarseGroups {
    std::span<SearchPeaks> results;
    unsigned starts_per_group = 0;
    std::size_t calendar_step = 0;
    bool share_previous_phase = false;
};

float absolute_energy_score(float support) {
    return support * energy_reference / wide_energy_support_cutoff;
}

float keyed_energy_score(const detail::Maximum& result, float support) {
    const float relative = result.deviation > 0 ? (result.score - result.mean) / result.deviation : 0;
    // Require keyed contrast as well as energy above the noise reference.
    return std::min(relative, absolute_energy_score(support));
}

float wander_energy_support(float power, unsigned tones, float scale, float gain) {
    return (power - float(tones)) * scale * gain;
}

void wander_support_upper(std::span<const float> values, const Profile& profile, int first_shift,
                          float scale, float gain, std::span<float> upper) {
    const auto tones = unsigned(profile.tone_count());
    const auto first = fft_bin(profile.position_begin(), first_shift);
    std::array<float, projection_bins> row_maxima;
    const auto maxima = std::span(row_maxima).first(upper.size());
    std::ranges::fill(upper, 0.f);
    for (unsigned tone = 0; tone < tones; ++tone) {
        const auto power = values.subspan(tone * projection_bins).first<projection_bins>();
        if (!detail::rolling_carrier_pool_maxima(power, profile, first, maxima)) {
            std::ranges::fill(upper, std::numeric_limits<float>::infinity());
            return;
        }
        // Match the exact scorer's ascending FP32 tone additions. Each
        // add is monotone, so rounding preserves the upper bound.
        std::ranges::transform(upper, maxima, upper.begin(), std::plus<>{});
    }
    for (auto& score : upper)
        score = absolute_energy_score(wander_energy_support(score, tones, scale, gain));
}

bool restart_below_admission(std::span<const float> rows, const Profile& profile, int shift_count, float minimum_sum) {
    const auto tones = profile.tone_count();
    const auto centers = 1 + 2 * shift_count;
    const auto beginning = fft_bin(profile.position_begin(), -shift_count);
    std::array<float, projection_bins> row_maxima{};
    auto maxima = std::span(row_maxima).first(centers);
    std::vector<double> totals(centers), prefix(tones - 1);
    const auto add_tone = [&](std::size_t tone) {
        if (!detail::rolling_carrier_pool_maxima(rows.subspan(tone * projection_bins).first<projection_bins>(),
                                               profile, beginning, maxima)) return false;
        std::ranges::transform(totals, maxima, totals.begin(), std::plus<>{});
        return true;
    };
    for (std::size_t tone = 0; tone + 1 < tones; ++tone) {
        if (!add_tone(tone)) return false;
        prefix[tone] = *std::ranges::max_element(totals);
    }
    std::ranges::fill(totals, 0.);
    const auto roundoff = 2. * tones * std::numeric_limits<float>::epsilon() * std::abs(minimum_sum);
    for (auto tone = tones - 1; tone > 0; --tone) {
        if (!add_tone(tone) || prefix[tone - 1] + *std::ranges::max_element(totals) >= minimum_sum - roundoff)
            return false;
    }
    return true;
}

Search normalized_search(Search search, double frequency_scale) {
    // The transforms and coherent kernels advance on the same 512-sample
    // grid for every profile. Convert physical units once to that reference
    // coordinate; positions and capture sample indexes remain unchanged.
    search.carrier_radius_hz /= frequency_scale;
    search.long_carrier_wander_hz /= frequency_scale;
    search.drift_trial_hz_per_second /= frequency_scale * frequency_scale;
    if (search.diffuse_covariance_hz) *search.diffuse_covariance_hz /= frequency_scale;
    search.covariance_delay_ms *= frequency_scale;
    return search;
}

} // namespace

UtcArrivalWindow ClockSync::window(std::optional<double> capture_uncertainty_seconds) const {
    using namespace std::chrono;
    clock_sync::validate(policy);
    clock_sync::validate_audio_error(audio_error_seconds);
    if (capture_uncertainty_seconds && (!std::isfinite(*capture_uncertainty_seconds) ||
                                       *capture_uncertainty_seconds < 0))
        throw Error("Invalid Matrix capture timestamp uncertainty.");
    // Each uncalibrated station adds a causal lag in [0,A]. A dated ADC
    // sample has already accounted for the receive queue.
    const auto half = policy.half_window_seconds() + capture_uncertainty_seconds.value_or(0.);
    const auto lag = audio_error_seconds * (capture_uncertainty_seconds ? 1. : 2.);
    const auto offset = duration<double>(policy.offset_seconds);
    if (2 * half + lag <= duration<double>(2 * utc_search_radius).count()) {
        const auto earliest = floor<nanoseconds>(offset - duration<double>(half));
        const auto latest = ceil<nanoseconds>(offset + duration<double>(half + lag));
        if (latest - earliest <= 2 * utc_search_radius) return {earliest, latest};
    }
    // An over-wide declaration gives only a center estimate. Keep the
    // existing calendar budget, including for large provider uncertainties.
    const auto center = round<nanoseconds>(offset + duration<double>(lag / 2));
    return {center - utc_search_radius, center + utc_search_radius};
}

void Search::validate(std::uint32_t iq_rate) const {
    if (clock_sync) (void)clock_sync->window();
    // Profile-specific capture bounds are checked by Receiver after the
    // public Search settings have been validated in physical units.
    if (wide_eme_carrier_bank && (iq_rate != 32000 || !carrier_slew_hz_per_second))
        throw Error("Matrix wide EME requires a 32 kHz rate-bounded carrier bank.");
    const auto guarded_capture = wide_offset_guard_hz > 0 && (iq_rate == 8000 || wide_eme_carrier_bank);
    const auto max_carrier = wide_eme_carrier_bank ? wide_eme_iq_edge_hz :
        guarded_capture ? wide_if_iq_edge_hz : 31.25;
    const auto max_guard = wide_eme_carrier_bank ? wide_eme_max_guard_hz : 350.f;
    if (!ordinal_count || ordinal_count > 16 || !valid_quiet_slots(quiet_slots) ||
        (compute != Compute::automatic && compute != Compute::cpu && compute != Compute::gpu) || first_ordinal >
            std::numeric_limits<std::uint64_t>::max() - ordinal_count ||
        !(carrier_radius_hz >= 0 && carrier_radius_hz <= max_carrier) || workers > 1024 ||
        !(wide_offset_guard_hz >= 0 && wide_offset_guard_hz <= max_guard))
        throw Error("Matrix search requires valid carrier bounds, 1–16 consecutive ordinals, 1, 2 or 5 quiet slots and at most 1024 workers.");
    if (vulkan_adapter_limit < 1 || vulkan_adapter_limit > 4)
        throw Error("Matrix Vulkan adapter limit must be between one and four.");
    if (projection_compute != StageCompute::automatic && projection_compute != StageCompute::cpu &&
        projection_compute != StageCompute::accelerator && projection_compute != StageCompute::cuda_fft &&
        projection_compute != StageCompute::matrix_dft &&
        projection_compute != StageCompute::bounded_matrix_dft)
        throw Error("Unsupported Matrix projection strategy.");
    if (compute == Compute::cpu && projection_compute != StageCompute::automatic &&
        projection_compute != StageCompute::cpu)
        throw Error("Matrix CPU-only operation cannot require an accelerator stage.");
    for (const auto route : {coherent_compute, tensor_compute}) {
        if (route != StageCompute::automatic && route != StageCompute::cpu && route != StageCompute::accelerator)
            throw Error("Unsupported Matrix stage strategy.");
        if (compute == Compute::cpu && route == StageCompute::accelerator)
            throw Error("Matrix CPU-only operation cannot require an accelerator stage.");
    }
    if (tensor_compute == StageCompute::accelerator && !fine_phase_search)
        throw Error("Matrix Tensor scoring requires fine-phase search.");
    if (fine_phase_search && !configured_start && !acquisition_window_samples)
        throw Error("Matrix fine phase acquisition requires an explicit local start window.");
    if (acquisition_window_samples && *acquisition_window_samples > 20ull * iq_rate)
        throw Error("Matrix acquisition start window exceeds 20 seconds.");
    if (spread_bins == 0 || spread_bins > (guarded_capture && iq_rate == 8000 ? Profile::mfsk_max_side_bins : 16))
        throw Error("Matrix spread aperture exceeds its supported range.");
    if (carrier_restart_bins && (*carrier_restart_bins > 16 || !carrier_radius_hz || long_diffuse_projection ||
        clock_trial_ppm || drift_trial_hz_per_second || fine_phase_search))
        throw Error("Matrix carrier restart requires bounded nominal-rate power apertures.");
    if (wide_offset_flat_spread && (!spread || !guarded_capture))
        throw Error("Matrix flat spread weighting requires the guarded wide-offset spread aperture.");
    if (!wide_offset_section_bins.empty() && (!wide_offset_flat_spread ||
        wide_offset_section_bins.size() > LongWanderSearch::max_adaptive_rows ||
        std::ranges::any_of(wide_offset_section_bins, [&](auto bins) { return bins > spread_bins; })))
        throw Error("Matrix adaptive spread requires bounded section apertures within the flat capture guard.");
    if (!(long_carrier_wander_hz >= 0 && long_carrier_wander_hz <= carrier_radius_hz))
        throw Error("Matrix long carrier wander must be between zero and the carrier radius.");
    if (const auto slew = carrier_slew_hz_per_second;
        slew && !(*slew >= 0.f && *slew <= maximum_declared_carrier_slew_hz_per_second))
        throw Error("Matrix carrier slew must be between 0 and 1000 Hz/s.");
    if (const auto width = mfsk_fhss_doppler_hz;
        (width && (!(*width >= 0) || !std::isfinite(*width))) ||
        !(mfsk_section_doppler_hz >= 0.f && std::isfinite(mfsk_section_doppler_hz)))
        throw Error("Matrix MFSK Doppler width must be finite and nonnegative.");
    if (const auto diffusion = mfsk_section_phase_rad_sqrt_s;
        (diffusion && !(*diffusion >= 0.f && std::isfinite(*diffusion))) ||
        !(mfsk_section_slew_hz_per_second >= 0.f && std::isfinite(mfsk_section_slew_hz_per_second)))
        throw Error("Matrix MFSK phase diffusion and carrier slew must be finite and nonnegative.");
    if (long_diffuse_translations && (!long_diffuse_projection || iq_rate != sample_rate ||
        long_diffuse_doppler_hz != .5f || carrier_radius_hz > long_diffuse_max_carrier_hz ||
        clock_tolerance_ppm > long_diffuse_max_clock_ppm))
        throw Error("Matrix common Doppler search requires the stable-carrier 0.5 Hz diffuse projection on the standard grid.");
    if (long_diffuse_projection) {
        if (!long_diffuse_envelope(iq_rate, long_diffuse_doppler_hz, carrier_radius_hz, clock_tolerance_ppm) ||
            long_carrier_wander_hz || spread)
            throw Error("Matrix long diffuse projection exceeds its carrier, clock or Doppler bounds.");
        if (!(long_diffuse_doppler_hz >= 0 && long_diffuse_doppler_hz <= long_diffuse_max_doppler_hz) ||
            !(std::isfinite(long_diffuse_phase_rad_sqrt_s) && long_diffuse_phase_rad_sqrt_s >= 0))
            throw Error("Matrix long diffuse projection needs a Gaussian Doppler width of 0–55 Hz and finite phase diffusion.");
        if (projection_compute > StageCompute::accelerator)
            throw Error("Matrix long diffuse projection supports CPU or Vulkan FFT projection.");
        if (long_diffuse_translations && (projection_compute == StageCompute::accelerator ||
            (compute == Compute::gpu && projection_compute == StageCompute::automatic)))
            throw Error("Matrix three-center diffuse projection requires CPU projection.");
    }
    if (!std::isfinite(energy_cutoff) || energy_cutoff <= 0 ||
        !std::isfinite(coherent_cutoff) || coherent_cutoff <= 0)
        throw Error("Matrix energy and coherent cutoffs must be finite and positive.");
    if (acquisition_energy_cutoff && (!std::isfinite(*acquisition_energy_cutoff) || *acquisition_energy_cutoff <= 0))
        throw Error("Matrix acquisition energy cutoff must be finite and positive.");
    if (!(clock_trial_ppm >= 0 && clock_trial_ppm <= 1000 &&
          drift_trial_hz_per_second >= 0 && drift_trial_hz_per_second <= 1))
        throw Error("Matrix affine search supports discrete trials up to 1000 ppm and 1 Hz/s.");
    if (configured_start && clock_trial_ppm > 0)
        throw Error("Matrix clock search requires blind timing with interpolation input before DATA.");
    if (!(clock_tolerance_ppm >= 0 && clock_tolerance_ppm <= 1000))
        throw Error("Matrix held-tone clock tolerance must be between 0 and 1000 ppm.");
    if (clock_tolerance_ppm && (clock_trial_ppm || drift_trial_hz_per_second || fine_phase_search || configured_start))
        throw Error("Matrix held-tone clock tolerance requires blind coarse search without affine trials.");
    if ((diffuse_covariance_hz && !(*diffuse_covariance_hz >= 0 && *diffuse_covariance_hz <= 100)) ||
         !(covariance_delay_ms >= 0 && covariance_delay_ms <= 500))
        throw Error("Matrix diffuse covariance needs a width of 0–100 Hz and a delay of 0–500 ms.");
}

unsigned Search::tracking_radius_steps(const Profile& profile) const {
    if (!clock_tolerance_ppm && !profile.long_tone_energy() && !profile.sub9()) return default_track_steps;
    if (profile.cells_per_tone <= 1)
        throw Error("Matrix clock tolerance without resampling requires held tones.");
    // The slowest admissible sample clock gives the greater displacement.
    // Each passing DATA resets the timing anchor, while quiet slots advance
    // the nominal prediction. Leave one step for coarse onset quantization.
    const bool anchored = profile.wide_eme_capture || profile.short_ssb_rolling_waveform();
    const auto slip_words = anchored ? 2u : quiet_slots;
    const double slip = double(profile.packed() ? profile.max_word_samples() : profile.block_samples()) *
                        slip_words * clock_tolerance_ppm /
                        (1.e6 - clock_tolerance_ppm);
    // Long-word energy can pass on either side of the true UTC onset. The
    // exact calendar binds the key to one launch point, but local timing
    // still has up to twice the capture clock allowance between hypotheses.
    // Short rolling profiles bind subsequent lookups to the sample position
    // that admitted DATA. Apply the full UTC uncertainty to blind addresses
    // without looking far enough back for the previous word to mask quiet.
    const double utc_uncertainty = !anchored && (profile.long_tone_energy() || profile.sub9()) &&
        profile.address_mode == AddressMode::utc ?
        2. * std::chrono::duration<double>(utc_search_radius).count() * profile.iq_rate_hz() : 0.;
    const double steps = 1 + std::ceil((slip + utc_uncertainty) / profile.acquisition_step_samples());
    if (!(steps <= max_tolerant_track_steps))
        throw Error("Matrix held-tone clock tolerance exceeds the tracked timing window.");
    const auto minimum_steps = anchored ? 1u : default_track_steps;
    const auto radius = std::max(minimum_steps, static_cast<unsigned>(steps));
    // The extended radius may change tile shape, but stays inside the
    // row capacity of the existing maximum-copy tracked search.
    if ((2 * radius + 1) * profile.tone_count() > (2 * default_track_steps + 1) * symbols * 64u)
        throw Error("Matrix held-tone clock tolerance exceeds the tracked scoring tile.");
    return radius;
}

void Search::reserve_satellite_calendars() {
    // The transmitting station cannot know which other profiles a receiver
    // is searching. Charge all seven even for a subset or a fixed floor.
    // Idempotent when the bank receives a pre-budgeted planner search.
    const auto cutoff = detail::carrier_trajectory_cutoff(
        std::max(energy_cutoff, compact_acquisition_energy_cutoff), satellite_calendar_limit - 1);
    acquisition_energy_cutoff = std::max(acquisition_energy_cutoff.value_or(cutoff), cutoff);
}

float Search::energy_cutoff_for(const Profile& profile, bool acquiring, bool layout_known) const {
    const auto tracked = profile.long_tone_energy() ? std::max(energy_cutoff, long_acquisition_energy_cutoff) :
        energy_cutoff;
    const auto charge_carriers = [&](float cutoff) {
        if (profile.coded_mfsk) {
            // The original cutoff covers one layout with its own clock
            // search. Charge for the additional clock choices as well as
            // the layout when only the long block needs multiple slopes.
            const auto single = profile.mfsk_slopes(clock_trial_ppm, false);
            // Extending the clock grid can add trials even at width
            // one. Keep the original single-layout allowance fixed.
            const auto baseline = profile.mfsk_page_search ?
                std::min(single, Profile::mfsk_single_clock_trials) : single;
            const auto trials_per_window = !acquiring && !layout_known && profile.mfsk_message_words
                ? profile.mfsk_tail_trials(clock_trial_ppm) : profile.mfsk_search_count(clock_trial_ppm);
            const auto total = mfsk_windows() * trials_per_window;
            auto trials = (total + baseline - 1) / baseline;
            if (profile.mfsk_layout_count() > 7) {
                // Keep the original singleton allowance, even for a much
                // longer history. Split the remaining allowance among all
                // non-singleton layout / slope / window combinations.
                auto compact = profile;
                compact.mfsk_blind_limit = 7;
                const auto first = (mfsk_windows() * compact.mfsk_search_count(clock_trial_ppm) +
                                    baseline - 1) / baseline;
                const auto other = total - mfsk_windows() * baseline;
                const auto remaining = baseline * (first - mfsk_windows());
                trials = (other * first + remaining - 1) / remaining;
            }
            if (trials > 1) return detail::carrier_trajectory_cutoff(cutoff, trials - 1);
        }
        if (profile.wide_offset_pool()) {
            // Bound the whole half-bin carrier family. The receiver stores
            // frequencies in normalized units internally, so use the
            // physical passband bound for both planning and scoring.
            const auto centers = std::size_t(2 * std::ceil(profile.capture_iq_edge_hz() /
                (profile.bin_spacing_hz() / 2.)));
            return detail::carrier_trajectory_cutoff(cutoff, centers);
        }
        return long_diffuse_translations ?
            detail::carrier_trajectory_cutoff(cutoff, detail::LongDiffuse::translated_planes - 1) : cutoff;
    };
    if (!acquiring) return charge_carriers(tracked);
    // A partial DATA aperture can admit the wrong word before its true
    // onset, particularly with a compact tone alphabet.
    const auto fallback = profile.waveform == Waveform::standard ? tracked :
        std::max(tracked, compact_acquisition_energy_cutoff);
    const auto initial = acquisition_energy_cutoff.value_or(fallback);
    if (!profile.long_tone_energy()) return charge_carriers(initial);
    const auto minimum = profile.waveform == Waveform::standard ? long_acquisition_energy_cutoff :
        compact_acquisition_energy_cutoff;
    return charge_carriers(detail::long_utc_acquisition_cutoff(profile, std::max(initial, minimum)));
}

struct Receiver::Impl {
    Profile profile;
    Crypto key;
    const double frequency_scale;
    Search search;
    const unsigned workers;
    const unsigned tones;
    const std::size_t block;
    const std::chrono::nanoseconds key_quantum;
    const std::uint64_t address_stride;
    const bool exact_calendar, bucket_calendar;
    const unsigned exact_address_limit;
    const std::size_t fit_radius;
    const std::uint64_t clock_support;
    const std::uint64_t left_support;
    const unsigned track_steps;
    const unsigned group_starts;
    const unsigned aperture_step;
    const int shift_count;
    const bool clip_rows;
    const float spread_support_gain;
    const Clock::time_point started = Clock::now();
    const std::optional<double> initial_cpu = execution::process_cpu_seconds();
    const std::optional<double> cpu_capacity = execution::resource_usage().cpu_capacity;
    detail::EnergySearch energy_search;
    std::unique_ptr<detail::LineGuard> line_guard;
    // The standard flat-tone scope promises the actual sample peaks and
    // phase. Keep its optional, short history in lockstep with input.
    // Rolling scopes store excerpts. Never duplicate a coded HF bank.
    std::optional<std::vector<Sample>> flat_scope;
    std::vector<Sample> rolling_iq;
    std::unique_ptr<detail::LongPower> long_power;
    std::optional<LongScopeCapture> long_scope;
    std::optional<LongWanderSearch> long_wander;
    FloatPlan fft_plan{projection_bins};
    detail::StrategyCosts projection_costs, held_projection_costs, coarse_shift_costs;
    double cpu_projection_seconds = 0.;
    detail::ProjectionPool projection_device;
#if defined(DATAPUMP_MATRIX_VULKAN)
    detail::StrategyCosts rolling_projection_costs;
    double rolling_cpu_seconds = 0.;
    unsigned rolling_retry_batches = 0;
#endif
#if defined(DATAPUMP_MATRIX_CUDA_PROJECTION)
    detail::CudaProjectionDevice cuda_projection;
    bool cuda_fft_usable = true, cuda_projection_warm = false, bounded_device_usable = true;
#endif
    bool projected_matrix = false, projected_host = false;
    bool bounded_matrix = false, bounded_matrix_ready = false;
    detail::StrategyCosts::Shape bounded_matrix_shape{};
    bool projection_device_usable = true;
    std::optional<detail::StatisticalModel> covariance;
    struct AddressMenu {
        UtcAddressRange continuations, openings;
        std::uint64_t step = 1;
        unsigned size() const { return openings.count + continuations.count; }
        bool operator==(const AddressMenu&) const = default;
    };
    std::vector<Schedule> schedules;
    std::unique_ptr<detail::MfskBank> mfsk;
    detail::StrategyCosts mfsk_projection_costs;
    std::uint64_t mfsk_projection_retry_after = 0;

    std::vector<detail::MfskCode> mfsk_codes;
    struct ClockMenu {
        std::array<float, Profile::mfsk_clock_trials> ppm{};
        unsigned count = 0, phase = 0;
    };
    std::array<ClockMenu, Profile::mfsk_max_depth> blind_clocks{};
    AddressMenu schedule_menu;
    // Blind cursors typically search different UTC buckets. Retain the
    // small address banks across audio callbacks, but just one FFT history.
    struct MfskStandby {
        AddressMenu menu{};
        std::vector<Schedule> schedules;
        std::vector<detail::MfskCode> codes;
        std::shared_ptr<const detail::MapBankStamp> stamp;
    };
    std::array<MfskStandby, Profile::mfsk_max_depth> standby;
    unsigned prepared_width = 1;
    std::vector<std::uint32_t> maps;
    std::vector<std::uint32_t> phase_map;
    std::shared_ptr<const detail::MapBankStamp> map_bank;
    detail::StrategyCosts fine_coherent_costs;
    // Measured costs of coarse scoring units on the host lanes and on each
    // scoring adapter, with the adapters' health.
    detail::assignment::Ledger scoring_ledger;
    detail::TensorCoherentPool tensor_workspace;
    bool tensor_device_usable = true;
    // Coarse scoring time spent with no device taking part.
    double host_scoring_seconds = 0;
    std::vector<Sample> input;
    Tile tile;
    std::vector<std::complex<double>> clock_samples;
    std::uint64_t clock_origin = 0, clock_received = 0, clock_first = 0;
    unsigned clock_starts = 0;
    float clock_ppm = 0;
    struct PrefetchedSpectrum {
        std::vector<Sample> bins;
        bool consumed = false;
        bool host_reference = true;
        std::uint8_t slot = 0;
    };
    std::unordered_map<std::uint64_t, PrefetchedSpectrum> prefetched_spectra;
    std::optional<std::uint64_t> projection_start;
    std::uint64_t projected_group_start = 0;
    unsigned projected_group_count = 0;
    std::size_t projected_start_step = 0;
    unsigned projected_diffuse_plane = long_diffuse_nominal_plane;
    bool accelerator_prefetch_measured = false;
    unsigned accelerator_prefetch_skips = 0;
    double accelerator_prefetch_penalty = 0.;
    Affine tile_affine;
    // A word address selects one public projection grid, even during cold
    // acquisition. Only grids present in the current menu are scored.
    std::size_t timing_phase = 0, projected_phase = 0;
    std::size_t phase_of(std::size_t address) const {
        const auto layout = profile.dwell_layout();
        if (layout.slots == 1) return 0;
        const auto ordinal = schedules[address].ordinal;
        const auto slot = layout.phase(ordinal);
        // All words starting inside a dwell and finishing before the
        // next RF change project the same consecutive tone apertures.
        // Stepping back K-G slots at a time finds a representative in
        // [1,K-G] without searching the potentially long calendar.
        if (slot && slot + layout.groups <= layout.slots)
            return (layout.slots - 1) / (layout.slots - layout.groups);
        return ordinal / address_stride % layout.slots;
    }

    // One cursor per possible layout, with one shared FFT history. Once
    // acquired, lanes share the physical epoch and commit in address order.
    // Only inactive cursors live in cursors[], the active one is next.
    unsigned width = 1, lane = 0;
    bool singleton = false, widths_checked = false;
    std::array<std::uint64_t, Profile::mfsk_max_depth> cursors{};
    unsigned layout_index(unsigned depth) const {
        return profile.mfsk_message_words ? 0u : depth - 1;
    }
    std::uint64_t oldest_aperture() const {
        if (profile.mfsk_message_words) return next;
        auto first = next;
        for (unsigned d = 1; d <= profile.mfsk_interleave_depth(); ++d)
            if (d != width) first = std::min(first, cursors[d - 1]);
        return first;
    }
    std::uint64_t decision_floor = 0;

    // Blind openings provisionally ruled out while a wider continuation
    // is still possible. No samples, decisions or quiet time are cached.
    struct Reopening {
        std::uint64_t first;
        std::array<std::uint64_t, Profile::mfsk_max_depth> cursor;
        std::array<bool, Profile::mfsk_max_depth> crossing{};
        float maximum = 0, cutoff = 0;
    };
    std::optional<Reopening> reopening;
    double group_clock_ppm = 0;

    std::size_t word_support(std::uint64_t address) const {
        if (width > 1) return width * block;
        return profile.packed() ? profile.word_samples(address) : block;
    }

    std::size_t acquisition_support() const {
        if (width > 1) return width * block;
        return profile.packed() ? profile.max_word_samples() : block;
    }
    std::size_t maximum_support() const {
        return profile.mfsk_interleave_depth() > 1 ? profile.mfsk_history_span() : acquisition_support();
    }
    Processing stats;
    std::size_t pending_capture_samples = 0;
    bool interrupted_interval = false, interval_admitted_data = false;
    std::uint64_t interval_start = 0;

    // Reserve nonnegative coordinates for candidate UTC openings before
    // capture. This is a translation, never input or elapsed quiet time.
    std::uint64_t bias = 0;
    std::uint64_t partial_capture_start = 0;
    std::uint64_t received = 0, origin = 0, next = 0, acquisition_origin = 0, ordinal;

    void start_partial_search() {
        // Each layout sweeps the same starts per second as steady state.
        // Its first trial needs at least one complete stripe. Never sweep
        // the longer layouts' extra history for a shorter permutation.
        const auto back = [&](unsigned d) {
            return received + left_support - d * (block - profile.tone_samples());
        };
        mfsk->omit_prefix(bias, received - bias);
        partial_capture_start = received;
        next = back(width);
        if (!profile.mfsk_message_words)
            for (unsigned d = 1; d <= profile.mfsk_interleave_depth(); ++d) cursors[d - 1] = back(d);
    }

    std::uint64_t public_sample(std::uint64_t sample) const {
        return sample - std::min(sample, bias);
    }

    void publish(Receipt& r) const {
        // Detector offsets are relative to the entire group. Publish the
        // actual first observed sample and the missing extent separately,
        // including when a capture gap occurred partway along the timeline.
        r.score_first_sample += r.missing_prefix_samples;
        if (!bias) return;
        // Logical lanes can predate capture, including their entire
        // logical slot. Their evidence still lies on the observed stripes.
        r.first_sample = public_sample(r.first_sample);
        r.score_first_sample = public_sample(r.score_first_sample);
        r.word_end_sample = public_sample(r.word_end_sample);
        r.scored_through = public_sample(r.scored_through);
        r.scope_first_sample = public_sample(r.scope_first_sample);
        for (auto& tone : r.scope_tones) {
            tone.first_sample = public_sample(tone.first_sample);
            tone.end_sample = public_sample(tone.end_sample);
        }
    }
    struct CaptureAnchor {
        UtcTime time;
        std::uint64_t sample;
        UtcArrivalWindow arrival;
    };
    std::optional<CaptureAnchor> capture_utc;
    std::optional<CaptureAnchor> tracked_capture_anchor;
    std::vector<CaptureAnchor> long_capture_history;
    struct PendingDate {
        std::uint64_t sample;
        UtcTime time;
        std::optional<double> uncertainty;
    };
    std::deque<PendingDate> pending_dates;
    std::size_t held() const { return line_guard ? line_guard->pending() : 0; }
    void discard_held() {
        received += held();
        pending_dates.clear();
        if (line_guard) line_guard->reset();
    }
    // Compact bucket fallback leaves the transmitter's position within an
    // acquired key bucket unresolved. The exact calendars need no interval.
    struct TransmitTimeRange {
        std::uint64_t first, last;
    };
    std::optional<TransmitTimeRange> transmit_time;
    std::optional<std::uint64_t> last_bucket;
    bool aligned = false, fixed_timing = false, open = false;
    bool confirming_short_acquisition = false;
    struct ShortAcquisition {
        std::uint64_t start, end;
        unsigned count;
        SearchPeaks peaks;
        AddressMenu menu;
    };
    std::optional<ShortAcquisition> short_acquisition;
    double tracked_clock_ppm = 0;
    unsigned quiet = 0;
    bool intact_data_run = false;

    Impl(Profile p, const Crypto& k, Search s, bool shared_input)
        : profile(p), key(k), frequency_scale(p.iq_rate_hz() / sample_rate),
          search(normalized_search(s, frequency_scale)),
          workers(s.workers ? s.workers : 2 * execution::host_resources(false).hardware_threads),
          tones(static_cast<unsigned>(p.tone_count())), block(p.block_samples()),
          key_quantum(p.utc_key_slot()), address_stride(p.address_step()), exact_calendar(p.utc_exact_calendar()),
          bucket_calendar(p.address_mode == AddressMode::utc && p.utc_uniform_calendar() && !exact_calendar),
          exact_address_limit(p.utc_candidate_limit()),
          fit_radius((p.long_tone_energy() || p.sub9()) ? p.acquisition_step_samples() : p.tone_samples()),
          clock_support(s.clock_trial_ppm ? detail::fractional_support_samples + 1 +
              std::uint64_t(std::ceil((p.coded_mfsk ? p.mfsk_history_span() :
                                      p.packed() ? p.max_word_samples() : block) * s.clock_trial_ppm /
                                      (1.e6 - s.clock_trial_ppm))) : 0),
          left_support(s.clock_trial_ppm ? detail::fractional_support_samples : 0),
          track_steps(s.tracking_radius_steps(p)),
          // Compare a whole tone of adjacent onset hypotheses before committing
          // the short SSB word. Early partial overlaps can also score as DATA.
          group_starts(p.coded_mfsk || p.short_ssb_rolling_waveform() ? unsigned(p.tone_samples() / p.acquisition_step_samples()) :
              p.long_tone_energy() ? 1u : p.sub9() ? sub9_starts_per_group :
                  std::min(max_starts, std::max(1u, 1024u / tones))),
          aperture_step(s.fine_phase_search ? 1u : p.acquisition_step_samples()),
          shift_count(s.long_diffuse_projection ? 0 : int(std::ceil(search.carrier_radius_hz / bin_hz))),
          // Schedules sharing RF runs use the direct coherent scorer.
          clip_rows(!p.sub9() && !p.fractional_dwell() &&
                    std::size_t(1 + 2 * shift_count) >= detail::coherent_shift_minimum &&
                    s.coherent_compute != StageCompute::accelerator),
          spread_support_gain([&] {
              if (s.wide_offset_flat_spread) return std::sqrt(2.f * s.spread_bins + 1.f);
              const float n = s.spread_bins + 1.f;
              // Match the existing three-bin support reference and account
              // for the variance of the different weighted bin sums.
              return 1.4f * std::sqrt(3.f / 8 * (3 * n * n * n) / (2 * n * n + 1));
          }()),
          energy_search(s.compute, workers, s.coherent_compute == StageCompute::accelerator,
                        s.vulkan_adapter_limit, s.vulkan_adapter_rotation),
          projection_device(s.vulkan_adapter_limit, s.vulkan_adapter_rotation),
          next(left_support), ordinal(s.first_ordinal),
          aligned(s.configured_start), fixed_timing(s.configured_start) {
        stats.workers = workers;
        if (!shared_input && detail::LineGuard::eligible(p, s)) {
            line_guard = std::make_unique<detail::LineGuard>(p, s, p.tone_samples());
            if (p.long_tone_energy()) rolling_iq.reserve(detail::LongPower::maximum_batch_samples);
            else if (!p.coded_mfsk && s.keep_detector && s.keep_tone_scope) flat_scope.emplace();
        }
        width = std::max(1u, profile.mfsk_message_words);
        cursors.fill(next);
        stats.compute = search.compute;
        if (p.coded_mfsk) {
            mfsk = std::make_unique<detail::MfskBank>(p, s);
            if (!fixed_timing && !s.acquisition_window_samples && p.address_mode == AddressMode::utc &&
                p.mfsk_interleave_depth() > 1) {
                bias = p.mfsk_interleave_depth() * (block - p.tone_samples());
                origin = received = stats.scored_through = bias;
                start_partial_search();
            }
            input.reserve(detail::MfskBank::input_capacity(p, s));
            stats.projection_route = s.mfsk_section_looks(p) ? "CPU MFSK section power" :
                s.mfsk_coherent_symbol ? "CPU MFSK coherent symbols" : "CPU MFSK short-look power";
            stats.route = "CPU";
        }
        // Exposure and throughput probes must first fill the longest
        // aperture. Live scoring still starts as soon as either is ready.
        stats.acquisition_fill_samples = left_support +
            (fixed_timing ? word_support(ordinal) : maximum_support() + fit_radius + clock_support);
        if (profile.long_tone_energy()) {
            // Retain a word and the full left/right tracking support. One
            // ingest chunk may finish several checkpoints before scoring.
            const auto starts = std::max(2 * track_steps + 1, profile.short_ssb_confirmation_starts());
            const auto retention = block + fit_radius +
                                   std::max(starts * std::size_t(aperture_step), p.short_ssb_confirmation_history()) +
                                   detail::LongPower::maximum_batch_samples;
            std::optional<detail::LongDiffuse> diffuse;
            if (s.long_diffuse_projection)
                diffuse.emplace(profile, s.long_diffuse_doppler_hz, s.carrier_radius_hz, s.long_diffuse_phase_rad_sqrt_s);
            else if (p.wide_offset_pool())
                diffuse.emplace(profile, detail::wide_offset_power_plan);
            const auto history_budget = s.workspace_bytes ? *s.workspace_bytes : workspace_budget_bytes();
            // A live push can be much shorter than a parallel CPU batch.
            // Offer each complete checkpoint to the same cost comparison
            // as bulk input, even when the capture split it across pushes.
            long_power = std::make_unique<detail::LongPower>(retention, detail::LongPower::device_candidate(s),
                profile.long_checkpoint_factor(), std::move(diffuse), s.long_diffuse_translations, history_budget);
            if (s.keep_detector && s.keep_tone_scope)
                long_scope.emplace(profile, retention);
            stats.rolling_projection = true;
            stats.projection_route = s.long_diffuse_projection ? "CPU rolling diffuse projection" : "CPU rolling power";
            if (s.long_diffuse_translations)
                stats.projection_status = "Doppler-weighted FFT with three shared carrier centers";
            else if (s.long_diffuse_projection)
                stats.projection_status = "Doppler-weighted FFT with declared carrier envelope";
            else if (s.compute == Compute::gpu && s.projection_compute == StageCompute::cpu)
                stats.projection_status = "CPU rolling projection selected";
            stats.route = "CPU";
            if (search.long_carrier_wander_hz > 0) prepare_long_wander(p.wide_offset_pool() ? s : search);
            if (long_wander && search.compute == Compute::automatic && workers > 1)
                energy_search.request_accelerator();
        }
        scoring_ledger.processors = execution::host_resources(false).concurrent_threads;
        scoring_ledger.throttles = &execution::quota_throttle_count;
        if (search.diffuse_covariance_hz)
            covariance.emplace(p.tone_samples() / double(sample_rate), search.covariance_delay_ms / 1000.,
                               *search.diffuse_covariance_hz);
        if (bucket_calendar && fixed_timing) {
            transmit_time = key_bucket(ordinal);
            if (search.configured_utc_opening) {
                const auto start = utc_opening_time(*search.configured_utc_opening, profile);
                const auto ns = std::uint64_t(start.time_since_epoch().count());
                transmit_time = TransmitTimeRange{ns, ns};
            }
        }
        if (profile.address_mode == AddressMode::ordinal || fixed_timing)
            prepare(configured_menu(aligned ? 1 : search.ordinal_count));
        interval_start = received;
    }

    static constexpr auto max_utc_ns = std::uint64_t(std::chrono::nanoseconds::max().count());

    TransmitTimeRange key_bucket(std::uint64_t address) const {
        const auto first = std::uint64_t(utc_address_time(address, key_quantum).time_since_epoch().count());
        return {first, std::min(max_utc_ns, first + key_quantum.count() - 1)};
    }

    UtcAddressRange possible_buckets(TransmitTimeRange range) const {
        const auto width = std::uint64_t(key_quantum.count());
        return {range.first / width, unsigned(range.last / width - range.first / width + 1)};
    }

    TransmitTimeRange advance_bucket(TransmitTimeRange range) const {
        const auto word = std::uint64_t(profile.utc_slot().count());
        if (range.first > max_utc_ns - word) throw Error("Matrix UTC continuation exceeds the time range.");
        return {range.first + word, std::min(max_utc_ns, range.last + word)};
    }

    bool no_room_for_next_word(double end_utc) const {
        if (!std::isfinite(end_utc) || end_utc <= 0 || !intact_data_run ||
            quiet || lane || received < next) return false;
        // After the final logical lane, ordinal and next refer to the
        // first opportunity following DATA. Never use the UTC search
        // tick or a shorter idle calendar as the duration of that word.
        const auto duration = std::uint64_t(profile.word_samples(ordinal)) * profile.iq_sample_period_ns();
        std::uint64_t start_ns;
        if (exact_calendar) {
            const auto start = profile.packed() ? utc_opening_time(ordinal, profile) :
                                                   utc_address_time(ordinal, key_quantum);
            start_ns = start.time_since_epoch().count();
        } else if (transmit_time) {
            // A compact key bucket admits more than one onset. A full
            // word fitting at even the earliest onset precludes inference.
            start_ns = transmit_time->first;
        } else {
            // Standard UTC addresses need not name exact onsets. Use
            // the fitted physical boundary in the observed capture.
            if (!capture_utc) return false;
            start_ns = capture_time(next, capture_anchor(next)).time_since_epoch().count();
        }
        if (duration > max_utc_ns - start_ns) return false;
        // Round the two UTC endpoints to the same resolution as the
        // pass clock. A word ending exactly at set still fits.
        const auto seconds = [](std::uint64_t ns) { return static_cast<double>(ns / 1.e9L); };
        return end_utc >= seconds(start_ns) && end_utc < seconds(start_ns + duration);
    }

    void commit_bucket_address(Receipt& receipt) {
        auto range = transmit_time ? *transmit_time : key_bucket(receipt.ordinal);
        if (receipt.decision == Decision::data) {
            const auto verified = key_bucket(receipt.ordinal);
            range.first = std::max(range.first, verified.first);
            range.last = std::min(range.last, verified.last);
        } else {
            // Quiet confirms physical absence while leaving both possible
            // addresses available for the next scored opportunity.
            receipt.ordinal = possible_buckets(range).first;
        }
        receipt.address_step = last_bucket ? receipt.ordinal - *last_bucket :
            std::uint64_t(profile.utc_slot() / key_quantum);
        if (receipt.decision == Decision::complete && !fixed_timing) {
            transmit_time.reset();
            last_bucket.reset();
        } else {
            last_bucket = receipt.ordinal;
            transmit_time = advance_bucket(range);
            ordinal = possible_buckets(*transmit_time).first;
        }
    }

    AddressMenu configured_menu(unsigned count) const {
        if (bucket_calendar) {
            const auto current = possible_buckets(*transmit_time);
            if (count == 1) return {current, {}};
            const auto successor = possible_buckets(advance_bucket(*transmit_time));
            return {{current.first, count}, {}, successor.first - current.first};
        }
        if (search.configured_utc_opening && !profile.utc_uniform_calendar())
            return {{count > 1 ? ordinal + 1 : 0, count - 1}, {*search.configured_utc_opening, 1}};
        return {{ordinal, count}, {}, count > 1 ? address_stride : 1};
    }

    void prepare(AddressMenu menu, std::stop_token stop = {}) {
        if (!profile.mfsk_message_words && prepared_width != width) {
            const auto exchange = [&](MfskStandby& bank) {
                std::swap(schedule_menu, bank.menu);
                schedules.swap(bank.schedules);
                mfsk_codes.swap(bank.codes);
                map_bank.swap(bank.stamp);
            };
            exchange(standby[prepared_width - 1]);
            exchange(standby[width - 1]);
            prepared_width = width;
        }
        const auto count = menu.size();
        const auto address_limit = profile.address_mode == AddressMode::utc ?
            (exact_calendar ? exact_address_limit : max_utc_menu) : 16u;
        const auto last_offset = menu.continuations.count ? menu.continuations.count - 1 : 0;
        if (!count || count > address_limit ||
            last_offset > (std::numeric_limits<std::uint64_t>::max() - menu.continuations.first) / menu.step)
            throw Error("Matrix receive address menu exceeds the supported range.");
        if (map_bank && schedule_menu == menu) return;
        const auto started_schedule = Clock::now();
        map_bank.reset();
        auto previous = std::move(schedules);
        schedules.clear();
        schedules.resize(count);
        unsigned generated = count;
        if (mfsk) {
            auto old_codes = std::move(mfsk_codes);
            mfsk_codes.resize(count);
            for (std::size_t i = 0; i < previous.size(); ++i) {
                const auto address = previous[i].ordinal;
                if (address < menu.continuations.first) continue;
                const auto delta = address - menu.continuations.first;
                if (delta % menu.step || delta / menu.step >= count) continue;
                const auto index = delta / menu.step;
                schedules[index] = std::move(previous[i]);
                mfsk_codes[index] = std::move(old_codes[i]);
                --generated;
            }
            energy_search.parallel(count, stop, [&](std::size_t address) {
                if (!mfsk_codes[address].tones.empty()) return;
                auto& schedule = schedules[address];
                schedule.ordinal = menu.continuations.first + address * menu.step;
                mfsk_codes[address] = make_mfsk_code(profile, key, schedule.ordinal, schedule.word_mask,
                                                    mfsk->phase_combining());
            });
            schedule_menu = menu;
            map_bank = std::make_shared<detail::MapBankStamp>();
            record(stats.schedule, started_schedule, generated);
            return;
        }
        // Retain immutable keyed schedules when either UTC range advances.
        for (auto& schedule : previous) {
            const auto& range = schedule.utc_opening ? menu.openings : menu.continuations;
            const auto address = schedule.utc_opening.value_or(schedule.ordinal);
            if (schedule.tones.empty() || address < range.first) continue;
            const auto step = schedule.utc_opening ? 1 : menu.step;
            const auto offset = address - range.first;
            if (offset % step || offset / step >= range.count) continue;
            const auto base = schedule.utc_opening ? 0 : menu.openings.count;
            schedules[base + offset / step] = std::move(schedule);
            --generated;
        }
        previous.clear();
        maps.resize(std::size_t(count) * tones * words);
        phase_map.resize(std::size_t(count) * tones);
        energy_search.parallel(count, stop, [&](std::size_t address) {
            auto& schedule = schedules[address];
            if (schedule.tones.empty()) {
                if (address < menu.openings.count)
                    schedule = make_utc_opening_schedule(profile, key, menu.openings.first + address);
                else
                    schedule = make_schedule(profile, key, menu.continuations.first +
                        (address - menu.openings.count) * menu.step);
            }
            auto* target = maps.data() + address * tones * words;
            auto* phases = phase_map.data() + address * tones;
            for (const auto& tone : schedule.tones) {
                target = std::copy(tone.position.begin(), tone.position.end(), target);
                *phases++ = tone.phase_quarters;
            }
        });
        schedule_menu = menu;
        map_bank = std::make_shared<detail::MapBankStamp>();
        record(stats.schedule, started_schedule, generated);
    }

    void date_capture(UtcTime time, std::optional<double> uncertainty) {
        capture_utc = CaptureAnchor{time, received,
            search.clock_sync ? search.clock_sync->window(uncertainty) : UtcArrivalWindow{}};
        if ((!long_power && !mfsk && !profile.sub9()) || profile.address_mode != AddressMode::utc) return;

        auto spacing = std::uint64_t(std::ceil(60 * profile.iq_rate_hz()));
        if (mfsk) {
            // Coded words can run for hours. Target half a timing step
            // of slip at 100 ppm, retaining at most one date per minute
            // on slower grids. Short words can use the latest stamp.
            spacing = std::min(spacing, std::uint64_t(aperture_step) * 5000);
            if (profile.mfsk_history_span() < spacing) return;
        }
        if (long_capture_history.empty() || received - long_capture_history.back().sample >= spacing) {
            long_capture_history.push_back(*capture_utc);
        } else if (long_capture_history.back().sample == received) {
            long_capture_history.back() = *capture_utc;
        }
        // Keep the predecessor of the oldest onset that can still be scored.
        // A new timestamp cannot date an hours-old onset at the nominal
        // sample rate to within the UTC search when the sample clock slips.
        const auto starts = std::max(2 * track_steps + 1, profile.short_ssb_confirmation_starts()) + 3;
        const auto reach = (mfsk ? profile.mfsk_history_span() : block) + std::max(starts * std::size_t(aperture_step),
            profile.short_ssb_confirmation_history() + 3 * std::size_t(aperture_step)) +
            detail::LongPower::maximum_batch_samples;
        const auto oldest = received - std::min<std::uint64_t>(received, reach);
        const auto after = std::ranges::upper_bound(long_capture_history, oldest, {}, &CaptureAnchor::sample);
        if (after != long_capture_history.begin())
            long_capture_history.erase(long_capture_history.begin(), std::prev(after));
    }

    const CaptureAnchor& capture_anchor(std::uint64_t sample) const {
        if (long_capture_history.empty()) return capture_utc.value();
        const auto after = std::ranges::upper_bound(long_capture_history, sample, {}, &CaptureAnchor::sample);
        return after == long_capture_history.begin() ? long_capture_history.front() : *std::prev(after);
    }

    UtcTime capture_time(std::uint64_t sample, const CaptureAnchor& anchor) const {
        const auto ns_per_sample = std::uint64_t(profile.iq_sample_period_ns());
        const auto epoch_ns = std::uint64_t(anchor.time.time_since_epoch().count());
        const auto maximum = std::uint64_t(std::chrono::nanoseconds::max().count());
        if (sample >= anchor.sample) {
            const auto distance = sample - anchor.sample;
            const auto time = distance > (maximum - epoch_ns) / ns_per_sample ? maximum :
                epoch_ns + distance * ns_per_sample;
            return UtcTime(std::chrono::nanoseconds(time));
        }
        const auto distance = anchor.sample - sample;
        const auto time = distance > epoch_ns / ns_per_sample ? 0 : epoch_ns - distance * ns_per_sample;
        return UtcTime(std::chrono::nanoseconds(time));
    }

    UtcArrivalWindow arrival_window(const CaptureAnchor& anchor, std::uint64_t first, std::uint64_t last) const {
        if (!search.clock_sync) return {};
        const auto ppm = std::max(search.clock_trial_ppm, search.clock_tolerance_ppm);
        if (!ppm) return anchor.arrival;
        // A precise UTC stamp says nothing about the sample oscillator.
        // Widen with the age of the most distant sample, up to the original
        // search width. Use the same guard for the entire scoring group.
        const auto distance = [&](auto sample) {
            return sample >= anchor.sample ? sample - anchor.sample : anchor.sample - sample;
        };
        const auto age = std::max(distance(first), distance(last)) + aperture_step;
        const long double slip = static_cast<long double>(age) * profile.iq_sample_period_ns() *
            ppm / (1.e6L - ppm);
        const auto room = (2 * utc_search_radius - (anchor.arrival.latest - anchor.arrival.earliest)) / 2;
        const auto extra = std::chrono::nanoseconds(static_cast<std::int64_t>(
            std::min<long double>(std::ceil(slip), room.count())));
        return {anchor.arrival.earliest - extra, anchor.arrival.latest + extra};
    }

    AddressMenu utc_menu(std::uint64_t first, std::uint64_t last, const CaptureAnchor& anchor,
                         UtcArrivalWindow arrival) const {
        // Cover the nearest coarse proposal to an onset, including a
        // search-window edge. The later timing fit does not change its key.
        const auto earliest = capture_time(first >= aperture_step ? first - aperture_step : 0, anchor);
        const auto latest = capture_time(last + aperture_step, anchor);
        if (profile.packed())
            return {utc_packed_addresses(profile, earliest, latest, arrival), {}};
        if (exact_calendar)
            return {utc_candidate_word_points(earliest, latest, key_quantum, exact_address_limit, arrival), {}};
        return {utc_candidate_addresses(earliest, latest, key_quantum, arrival),
                profile.utc_uniform_calendar() ? UtcAddressRange{} : utc_candidate_openings(earliest, latest, arrival)};
    }

    AddressMenu utc_menu(std::uint64_t first, std::uint64_t last) const {
        const auto& anchor = capture_anchor(first);
        return utc_menu(first, last, anchor, arrival_window(anchor, first, last));
    }

    double physical_frequency(double normalized_hz) const { return normalized_hz * frequency_scale; }
    double physical_drift(double normalized_drift) const { return normalized_drift * frequency_scale * frequency_scale; }

    struct StartAddress {
        unsigned row, address;
    };

    bool compatible_tracked_utc(std::uint64_t sample, std::uint64_t address) const {
        const auto& anchor = *tracked_capture_anchor;
        const auto captured = capture_time(sample, anchor);
        const auto scheduled = profile.packed() ? utc_opening_time(address, profile) :
            utc_address_time(address, key_quantum);
        const auto age = sample > anchor.sample ? sample - anchor.sample : anchor.sample - sample;
        const auto ns_per_sample = profile.iq_sample_period_ns();
        const auto ppm = std::max(search.clock_trial_ppm, search.clock_tolerance_ppm);
        const long double clock_slip = static_cast<long double>(age) * ns_per_sample * ppm / (1.e6L - ppm);
        const auto guard = (aperture_step + 1) * ns_per_sample + clock_slip;
        const auto delta = (captured - scheduled).count();
        return delta >= anchor.arrival.earliest.count() - guard && delta <= anchor.arrival.latest.count() + guard;
    }

    std::vector<StartAddress> start_addresses(std::uint64_t start, unsigned count,
                                              std::size_t calendar_step = 0, bool all_phases = false) const {
        std::vector<StartAddress> pairs;
        pairs.reserve(std::size_t(count) * (calendar_step ? 1 : schedules.size()));
        const auto* anchor = profile.address_mode == AddressMode::utc && !aligned ? &capture_anchor(start) : nullptr;
        const auto arrival = anchor ? arrival_window(*anchor, start, start + std::uint64_t(count - 1) * aperture_step)
                                    : UtcArrivalWindow{};
        for (unsigned row = 0; row < count; ++row) {
            if (anchor) {
                const auto sample = start + std::uint64_t(row) * aperture_step;
                const auto menu = utc_menu(sample, sample, *anchor, arrival);
                const auto append = [&](UtcAddressRange range, unsigned base, std::uint64_t menu_first) {
                    if (!range.count) return;
                    const auto first = base + unsigned(range.first - menu_first);
                    for (unsigned address = first; address < first + range.count; ++address)
                        pairs.push_back({row, address});
                };
                append(menu.openings, 0, schedule_menu.openings.first);
                append(menu.continuations, schedule_menu.openings.count, schedule_menu.continuations.first);
            } else {
                const unsigned first = calendar_step ? row : 0;
                const auto addresses = calendar_step ? 1u : unsigned(schedules.size());
                for (unsigned address = first; address < first + addresses; ++address)
                    pairs.push_back({row, address});
            }
        }
        if (tracked_capture_anchor) {
            // A known continuation address still constrains physical timing.
            // On the wide search, an impossible early aperture can mistake
            // energy from the previous word for DATA at the successor address.
            const auto compatible = [&](const StartAddress& pair) {
                return compatible_tracked_utc(start + std::uint64_t(pair.row) * aperture_step + lane * block,
                                              schedules[pair.address].ordinal);
            };
            // Retain the full local search if no row agrees with the
            // established date. A date alone never scores absence.
            if (std::ranges::any_of(pairs, compatible))
                std::erase_if(pairs, [&](const auto& pair) { return !compatible(pair); });
        }
        if (!all_phases && profile.packed())
            std::erase_if(pairs, [&](const auto& pair) { return phase_of(pair.address) != timing_phase; });
        return pairs;
    }

    std::span<const Sample> aperture(std::uint64_t start, std::size_t count) const {
        return std::span(input).subspan(static_cast<std::size_t>(start - origin), count);
    }

    bool manual_guard_enabled() const {
        // The normalized 32 kHz profiles place the pilots at ±125 Hz and
        // Auxiliary at 150 Hz. Never fit a guard overlapping the full public
        // DATA search. Each fit is local to a single FFT cell.
        if (search.fine_phase_search || !detail::ManualGuardProjection::supports(profile)) return false;
        const auto first = profile.position_begin();
        const auto last = first + profile.position_extent() - 1;
        const auto edge = std::max(std::abs(profile.position_hz(first)), std::abs(profile.position_hz(last))) /
                          frequency_scale;
        const auto spread = search.spread ? search.spread_bins * bin_hz : 0.;
        return edge + (shift_count + 3) * bin_hz + spread < 125.;
    }

    void prepare_cell(std::uint64_t start, std::size_t offset, std::span<Sample, projection_bins> scratch,
                      Affine affine, std::span<const std::complex<double>> clock_input = {}) const {
        std::fill(scratch.begin() + cell_samples, scratch.end(), Sample{});
        if (affine == Affine{}) {
            const auto source = aperture(start + offset, cell_samples);
            std::copy(source.begin(), source.end(), scratch.begin());
        } else if (affine.drift == 0) {
            if (clock_input.empty()) {
                const auto scale = 1. / (1. + affine.clock_ppm * 1.e-6);
                detail::sample_bandlimited_clock(input, start - origin, offset, scale,
                    std::span<Sample>(scratch.data(), cell_samples));
            } else {
                std::ranges::transform(clock_input, scratch.begin(), [](auto value) { return Sample(value); });
            }
        } else {
            const auto scale = 1. / (1. + affine.clock_ppm * 1.e-6);
            const auto time_step = scale / sample_rate;
            const auto elapsed = offset * time_step;
            const auto phase_scale = -std::numbers::pi * affine.drift;
            auto phase = std::polar(1., phase_scale * elapsed * elapsed);
            auto step = std::polar(1., phase_scale * time_step * (2 * elapsed + time_step));
            const auto change = std::polar(1., 2 * phase_scale * time_step * time_step);
            const auto input_origin = start - origin;
            for (unsigned i = 0; i < cell_samples; ++i) {
                const auto sample = !clock_input.empty() ? clock_input[i] :
                    affine.clock_ppm ? detail::sample_bandlimited(input, input_origin + (offset + i) * scale) :
                                       std::complex<double>(input[input_origin + offset + i]);
                scratch[i] = Sample(sample * phase);
                phase *= step;
                step *= change;
            }
        }
        if (manual_guard_enabled()) {
            using Guard = detail::ManualGuardProjection;
            const auto cell = scratch.first<cell_samples>();
            Guard::subtract(cell, Guard::strength(cell));
        }
    }

    void project_cell(std::uint64_t start, std::size_t offset, std::span<Sample, projection_bins> scratch,
                      std::stop_token stop, Affine affine,
                      std::span<const std::complex<double>> clock_input = {}) const {
        prepare_cell(start, offset, scratch, affine, clock_input);
        fft(scratch, false, fft_plan, stop);
        normalize(scratch, profile);
    }

    void project_cell_raw(std::uint64_t start, std::size_t offset, std::span<Sample, projection_bins> scratch,
                          std::stop_token stop) const {
        prepare_cell(start, offset, scratch, {});
        fft(scratch, false, fft_plan, stop);
    }

    void retire_prefetch() {
        for (const auto& [_, saved] : prefetched_spectra)
            if (!saved.consumed) ++stats.projection_prefetch_unused;
        prefetched_spectra.clear();
    }

    std::vector<std::uint64_t> plan_prefetch(std::uint64_t start, unsigned count, Affine affine) const {
        std::vector<std::uint64_t> plan;
        if (!search.projection_lookahead || search.projection_compute != StageCompute::automatic ||
            projected_start_step != aperture_step ||
            workers < 2 || !count || affine != Affine{} || received - origin < cell_samples)
            return plan;

        const auto stride_per_cell = unsigned(cell_samples / aperture_step);
        const unsigned cells = profile.cells_per_tone;
        const auto future = aligned
            ? next + profile.word_samples(ordinal) - (fixed_timing ? 0 : track_steps * aperture_step)
            : start + std::uint64_t(count) * aperture_step;
        auto starts = count;
        if (!aligned && search.acquisition_window_samples) {
            if (future < acquisition_origin || future - acquisition_origin > *search.acquisition_window_samples)
                return plan;
            starts = unsigned(std::min<std::uint64_t>(starts, 1 +
                (*search.acquisition_window_samples - (future - acquisition_origin)) / aperture_step));
        }
        const unsigned stride = profile.guarded_hops() ? starts : std::min(starts, cells * stride_per_cell);
        const auto rows = std::size_t(starts) + std::size_t(tones - 1) * stride;
        const auto cache_rows = std::min(2u * count + 16u, prefetch_row_limit);
        plan.reserve(cache_rows);
        const auto retained_end = projection_start
            ? *projection_start + (tile.complex.size() / projection_bins +
                  std::size_t(cells - 1) * stride_per_cell) * aperture_step
            : start;
        // In a rolling grid, jump straight to the next unretained tail.
        // Hopping and other shaped groups enumerate their actual row starts.
        const std::size_t first_row = projection_start && starts > stride && retained_end > future
            ? std::min<std::uint64_t>((retained_end - future) / aperture_step, rows) : 0;
        const auto last_row = std::min(rows, first_row + prefetch_row_limit * 4);
        for (auto row = first_row; row < last_row && plan.size() < cache_rows; ++row) {
            const auto raw_start = future + (starts <= stride ? row % stride : row) * aperture_step;
            const auto tone_offset = starts <= stride ? profile.tone_offset(unsigned(row / stride), aligned ? ordinal + address_stride : timing_phase * address_stride) : 0;
            for (unsigned cell = 0; cell < cells && plan.size() < cache_rows; ++cell) {
                const auto coordinate = raw_start + tone_offset + std::uint64_t(cell) * cell_samples;
                if (coordinate < origin || coordinate > received - cell_samples || prefetched_spectra.contains(coordinate))
                    continue;
                if (projection_start && coordinate >= *projection_start && coordinate < retained_end &&
                    (coordinate - *projection_start) % aperture_step == 0)
                    continue;
                if (std::ranges::find(plan, coordinate) == plan.end()) plan.push_back(coordinate);
            }
        }
        return plan;
    }

    void commit_prefetch(std::uint64_t coordinate, std::span<const Sample, projection_bins> spectrum,
                         bool host_reference = true) {
        if (prefetched_spectra.contains(coordinate)) return;
        if (prefetched_spectra.size() == prefetch_row_limit) {
            auto replace = std::ranges::find_if(prefetched_spectra, [](const auto& entry) {
                return entry.second.consumed;
            });
            if (replace == prefetched_spectra.end()) {
                replace = std::max_element(prefetched_spectra.begin(), prefetched_spectra.end(),
                    [](const auto& a, const auto& b) { return a.first < b.first; });
                if (replace->first <= coordinate) return;
                ++stats.projection_prefetch_unused;
            }
            prefetched_spectra.erase(replace);
        }
        auto& saved = prefetched_spectra[coordinate];
        saved.host_reference = host_reference;
        for (unsigned slot = 0; slot < prefetch_row_limit; ++slot) {
            const bool occupied = std::any_of(prefetched_spectra.begin(), prefetched_spectra.end(),
                [&](const auto& entry) { return entry.first != coordinate && entry.second.slot == slot; });
            if (!occupied) {
                saved.slot = static_cast<std::uint8_t>(slot);
                break;
            }
        }
        saved.bins.assign(spectrum.begin(), spectrum.end());
        stats.projection_prefetch_peak_bytes = std::max(stats.projection_prefetch_peak_bytes,
            prefetched_spectra.size() * projection_bins * sizeof(Sample));
    }

    void record_adapter(const std::array<std::uint8_t, 16>& uuid, const std::string& name,
                        Work AdapterWork::* stage, std::size_t units, double elapsed) {
        auto found = std::ranges::find(stats.adapters, uuid, &AdapterWork::uuid);
        if (found == stats.adapters.end()) {
            stats.adapters.push_back({uuid, name, {}, {}, {}, {}});
            found = stats.adapters.end() - 1;
        }
        auto& work = (*found).*stage;
        ++work.assignments;
        work.units += units;
        work.last_seconds = elapsed;
        work.total_seconds += elapsed;
    }

    void record_projection_adapters(std::span<const detail::ProjectionAssignment> assignments,
                                    Work AdapterWork::* stage = &AdapterWork::projection) {
        for (const auto& assignment : assignments)
            record_adapter(assignment.uuid, assignment.name, stage, assignment.rows, assignment.seconds);
        // CPU word scoring never supplies a device identity. Identify the
        // busiest projection shard for telemetry until a scorer takes over.
        if (stats.device.empty() && !assignments.empty()) {
            const auto primary = std::ranges::max_element(assignments, {}, &detail::ProjectionAssignment::rows);
            stats.device_uuid = primary->uuid;
            stats.device_pci_address = primary->pci_address;
        }
    }

    // Future apertures that host lanes project when they would otherwise
    // wait for a device tile. Rows finished before the round ends are kept.
    struct HostLookahead {
        std::vector<std::uint64_t> coordinates;
        std::vector<Sample> generated;
        std::vector<std::uint8_t> finished;
        Clock::time_point queued = Clock::now();
        std::atomic<std::int64_t> first_start{-1};
        std::atomic<std::uint64_t> nanoseconds{0};
    };

    void project_ahead(HostLookahead& ahead, std::uint32_t row, std::stop_token stop) const {
        const auto started = Clock::now();
        std::int64_t unset = -1;
        ahead.first_start.compare_exchange_strong(unset,
            std::chrono::duration_cast<std::chrono::nanoseconds>(started - ahead.queued).count());
        project_cell_raw(ahead.coordinates[row], 0, std::span<Sample, projection_bins>(
            ahead.generated.data() + std::size_t(row) * projection_bins, projection_bins), stop);
        ahead.finished[row] = 1;
        ahead.nanoseconds.fetch_add(std::uint64_t(
            std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - started).count()));
    }

    void commit_ahead(const HostLookahead& ahead) {
        std::size_t rows = 0;
        for (std::size_t row = 0; row < ahead.coordinates.size(); ++row) {
            if (!ahead.finished[row]) continue;
            commit_prefetch(ahead.coordinates[row], std::span<const Sample, projection_bins>(
                ahead.generated.data() + row * projection_bins, projection_bins));
            ++rows;
        }
        if (!rows) return;
        stats.projection_queue_wait_seconds += double(ahead.first_start.load()) * 1e-9;
        add_work(stats.projection_prefetch, rows, double(ahead.nanoseconds.load()) * 1e-9);
        ++stats.host_projection_assignments;
    }

    // A device FFT of future apertures, for a round in which the first
    // scoring device has nothing to score.
    struct DeviceLookahead {
        std::vector<std::uint64_t> coordinates;
        std::vector<Sample> generated;
        std::vector<detail::ProjectionAssignment> assignments;
        std::string device, error;
        Clock::time_point started{}, finished{};
        bool warm = false, ran = false, complete = false;
    };

    DeviceLookahead plan_device_lookahead(double host_round_seconds) {
        DeviceLookahead ahead;
#ifdef DATAPUMP_MATRIX_VULKAN
        if (search.compute != Compute::automatic || !projection_device_usable || !routing_pressure() ||
            host_scoring_seconds < .35 || host_round_seconds < .004)
            return ahead;
        auto coordinates = plan_prefetch(projected_group_start, projected_group_count, tile_affine);
        if (coordinates.size() < 8) return ahead;
        // Use the measured time this score can hide and the host projection
        // work saved when these apertures are consumed. Cold setup is
        // charged once, and the warm assignment is measured separately.
        const auto expected_host_saved = stats.projection.units
            ? stats.projection.total_seconds * coordinates.size() / stats.projection.units : 0.;
        if (accelerator_prefetch_measured && accelerator_prefetch_penalty > expected_host_saved &&
            ++accelerator_prefetch_skips < 32)
            return ahead;
        accelerator_prefetch_skips = 0;
        ahead.warm = projection_device.ready();
        ahead.coordinates = std::move(coordinates);
        ahead.generated.resize(ahead.coordinates.size() * projection_bins);
#else
        (void)host_round_seconds;
#endif
        return ahead;
    }

    void run_device_lookahead(DeviceLookahead& ahead) {
        ahead.started = Clock::now();
        for (std::size_t row = 0; row < ahead.coordinates.size(); ++row)
            prepare_cell(ahead.coordinates[row], 0, std::span<Sample, projection_bins>(
                ahead.generated.data() + row * projection_bins, projection_bins), {});
        ahead.complete = projection_device.project(ahead.generated, ahead.device, ahead.error, ahead.assignments, 1);
        ahead.finished = Clock::now();
        ahead.ran = true;
    }

    void commit_device_lookahead(const DeviceLookahead& ahead, double round_seconds, double host_round_seconds) {
        if (!ahead.ran) return;
        if (!ahead.complete) {
            projection_device_usable = projection_device.ready();
            stats.projection_status = "Lookahead FFT unavailable: " + ahead.error;
            return;
        }
        if (ahead.warm) {
            accelerator_prefetch_measured = true;
            accelerator_prefetch_penalty = std::max(0., round_seconds - host_round_seconds);
        }
        for (std::size_t row = 0; row < ahead.coordinates.size(); ++row)
            commit_prefetch(ahead.coordinates[row], std::span<const Sample, projection_bins>(
                ahead.generated.data() + row * projection_bins, projection_bins), false);
        const auto elapsed = std::chrono::duration<double>(ahead.finished - ahead.started).count();
        add_work(stats.projection_prefetch, ahead.coordinates.size(), elapsed);
        add_work(stats.projection_prefetch_gpu, ahead.coordinates.size(), elapsed);
        record_projection_adapters(ahead.assignments);
    }

    // A rectangular cell gives unbiased energies at the native (even) bin
    // spacing in white noise. The oversampling adds half-bin carrier offsets.
    // Held tones keep every cell: average energies independently of phase and
    // retain an exposure-normalized coherent sum at each trial frequency.
    void project(std::uint64_t start, unsigned start_count, std::stop_token stop, Affine affine = {},
                 bool require_exact = false, std::size_t calendar_step = 0, bool share_previous_phase = false) {
        const auto started_projection = Clock::now();
        const unsigned cells = profile.cells_per_tone;
        const unsigned grid_stride = cells * (cell_samples / aperture_step);
        const auto sample_step = calendar_step ? calendar_step : aperture_step;
        const unsigned stride = calendar_step || profile.guarded_hops() || affine != Affine{} ? start_count :
            std::min(start_count, grid_stride);
        const std::size_t row_count = start_count + (tones - 1) * stride;
        // Reuse the overlap between consecutive acquisition groups when each
        // row still names exactly the same aperture and independent noise
        // normalization. A tracked fit, gap or different row lattice misses.
        const bool continuous_grid = !calendar_step && affine == Affine{} && !profile.guarded_hops() && stride == grid_stride;
        const auto old_rows = tile.energy.size() / projection_bins;
        const auto overlap_offset = projection_start && continuous_grid && !(require_exact && projected_matrix) &&
                                    start >= *projection_start && (start - *projection_start) % aperture_step == 0 ?
                                    (start - *projection_start) / aperture_step : old_rows;
        const auto reused = overlap_offset < old_rows ?
            std::min(row_count, old_rows - static_cast<std::size_t>(overlap_offset)) : 0;
        bounded_matrix = bounded_matrix_ready = false;
        std::array<std::atomic_bool, prefetch_row_limit> prefetched_used{};
        const auto retain_rows = [&](auto& values) {
            if (reused && overlap_offset) {
                const auto first = values.begin() + overlap_offset * projection_bins;
                std::move(first, first + reused * projection_bins, values.begin());
            }
            values.resize(row_count * projection_bins);
        };
        const auto previous_phase = projected_phase;
        const bool share_host = share_previous_phase && projected_host && !require_exact && !reused &&
            start == projected_group_start && start_count == projected_group_count && tile_affine == affine &&
            stride == tile.stride && old_rows == row_count;
        projected_host = false;
        tile.stride = stride;
        if (timing_phase != projected_phase) clock_starts = 0;
        projected_phase = timing_phase;
        tile_affine = affine;
        retain_rows(tile.complex);
        retain_rows(tile.energy);
        if (search.spread) retain_rows(tile.spread);
        if (search.keep_detector || profile.sub9()) retain_rows(tile.observed);
        tile.contrast_energy.clear();
        tile.contrast_spread.clear();
        tile.noise_weighted.clear();
        if (search.fine_phase_search) retain_rows(tile.coherent_gain);
        if (clip_rows) {
            retain_rows(tile.clipped_real);
            retain_rows(tile.clipped_imag);
        }
        projection_start.reset();
        const auto row_location = [&](std::size_t row) {
            const auto first = start + (start_count <= stride ? row % stride : row) * sample_step;
            const auto offset = start_count <= stride ? profile.tone_offset(row / stride, timing_phase * address_stride) : 0;
            return std::pair{first, offset};
        };
        // Opposite drift trials share the same double-precision interpolation
        // when their clock and source coordinates match. Keep one clock bank.
        constexpr std::size_t clock_cache_budget = 16u * 1024 * 1024;
        const auto clock_row_width = std::size_t(cells) * cell_samples;
        const bool cache_clock = affine.clock_ppm != 0 && search.drift_trial_hz_per_second > 0 &&
            row_count <= clock_cache_budget / sizeof(std::complex<double>) / clock_row_width;
        if (cache_clock) {
            if (clock_origin == origin && clock_received == received && clock_first == start &&
                clock_starts == start_count && clock_ppm == affine.clock_ppm &&
                clock_samples.size() == row_count * clock_row_width) {
                stats.projection_clock_reused_cells += row_count * cells;
            } else {
                const auto started_clock = Clock::now();
                clock_starts = 0;
                if (clock_samples.capacity() < row_count * clock_row_width)
                    std::vector<std::complex<double>>{}.swap(clock_samples);
                clock_samples.resize(row_count * clock_row_width);
                const auto scale = 1. / (1. + affine.clock_ppm * 1.e-6);
                energy_search.parallel(row_count, stop, [&](std::size_t row) {
                    const auto [first, tone] = row_location(row);
                    auto* target = clock_samples.data() + row * clock_row_width;
                    detail::sample_bandlimited_clock(input, first - origin, tone, scale,
                        std::span(target, clock_row_width));
                });
                clock_origin = origin;
                clock_received = received;
                clock_first = start;
                clock_starts = start_count;
                clock_ppm = affine.clock_ppm;
                record(stats.projection_clock, started_clock, row_count * cells);
                ++stats.host_projection_assignments;
            }
        }
        const auto cached_clock_cell = [&](std::size_t row, unsigned cell) -> std::span<const std::complex<double>> {
            if (!cache_clock) return {};
            return std::span(clock_samples).subspan(row * clock_row_width + cell * cell_samples, cell_samples);
        };
        // Clock interpolation is identical for every transform strategy.
        // Do not compare a CPU assignment that built the bank with an
        // accelerator assignment that reused the same bank on another drift.
        const auto started_strategy = Clock::now();
        const auto accumulate = [&](unsigned cell, std::span<const Sample> spectrum,
                                    std::span<Sample> complex, std::span<float> power) {
            if (cell == 0) {
                std::fill(complex.begin(), complex.end(), Sample{});
                std::fill(power.begin(), power.end(), 0.f);
            }
            const float gain = 1 / std::sqrt(float(cells));
            for (unsigned bin = 0; bin < projection_bins; ++bin) {
                power[bin] += std::norm(spectrum[bin]) / float(cells);
                complex[bin] += ((cell & bin & 1u) ? -gain : gain) * spectrum[bin];
            }
        };
        const auto finish_row = [&](std::size_t row) {
            auto complex = std::span(tile.complex).subspan(row * projection_bins, projection_bins);
            auto power = std::span(tile.energy).subspan(row * projection_bins, projection_bins);
            if (search.keep_detector || profile.sub9())
                std::copy(power.begin(), power.end(), tile.observed.begin() + row * projection_bins);
            if (search.fine_phase_search) {
                auto gains = std::span(tile.coherent_gain).subspan(row * projection_bins, projection_bins);
                for (unsigned bin = 0; bin < projection_bins; ++bin) {
                    const auto coherent_power = std::norm(complex[bin]);
                    gains[bin] = coherent_power > power_cap ? std::sqrt(power_cap / coherent_power) : 1.f;
                }
            }
            if (clip_rows)
                detail::clip_coherent_row(complex, tile.clipped_real.data() + row * projection_bins,
                                          tile.clipped_imag.data() + row * projection_bins);
            for (auto& value : power) value = std::min(value, power_cap);
            if (!search.spread) return;
            auto wide = std::span(tile.spread).subspan(row * projection_bins, projection_bins);
            spread_power(power, wide, search.spread_bins);
        };
        const auto project_or_cached = [&](std::size_t row, unsigned cell, std::span<Sample, projection_bins> scratch) {
            const auto [first, tone_offset] = row_location(row);
            const auto coordinate = first + tone_offset + std::uint64_t(cell) * cell_samples;
            auto saved = affine == Affine{} ? prefetched_spectra.find(coordinate) : prefetched_spectra.end();
            if (saved != prefetched_spectra.end() && (!require_exact || saved->second.host_reference)) {
                std::copy(saved->second.bins.begin(), saved->second.bins.end(), scratch.begin());
                prefetched_used[saved->second.slot].store(true, std::memory_order_relaxed);
                normalize(scratch, profile);
            } else {
                project_cell(first, tone_offset + std::size_t(cell) * cell_samples, scratch, stop, affine,
                             cached_clock_cell(row, cell));
            }
        };
        const auto process_cpu_row = [&](std::size_t row) {
            auto complex = std::span(tile.complex).subspan(row * projection_bins, projection_bins);
            auto power = std::span(tile.energy).subspan(row * projection_bins, projection_bins);
            std::array<Sample, projection_bins> scratch{};
            for (unsigned cell = 0; cell < cells; ++cell) {
                project_or_cached(row, cell, scratch);
                accumulate(cell, scratch, complex, power);
            }
            finish_row(row);
        };
        const auto process_cpu = [&](std::size_t first_row, std::size_t end_row) {
            const auto rows = end_row - first_row;
            const auto independent_rows = [&] {
                energy_search.parallel(rows, stop, [&](std::size_t offset) {
                    process_cpu_row(first_row + offset);
                });
            };
            const auto steps_per_cell = std::size_t(cell_samples / aperture_step);
            if (calendar_step || cells == 1 || rows <= steps_per_cell || stride <= steps_per_cell ||
                affine != Affine{} || profile.guarded_hops()) {
                independent_rows();
                return;
            }

            // Each task walks one residue class of aperture starts. Reuse
            // normalized cells by absolute coordinate, including across the
            // gaps between sparse tone rows. A ring holds just one tone's
            // cells, and each row still accumulates them in the original order.
            const bool sparse = start_count <= stride;
            const auto group_width = sparse ? stride : 4 * steps_per_cell;
            const auto first_group = first_row / group_width;
            const auto groups = (end_row - 1) / group_width - first_group + 1;
            const auto groups_per_job = sparse ? std::clamp<std::size_t>(groups * steps_per_cell / (4 * workers),
                                                                        1, 16) : 1;
            const auto jobs = ((groups + groups_per_job - 1) / groups_per_job) * steps_per_cell;
            constexpr std::size_t shared_budget = 8u * 1024u * 1024u;
            const auto scratch_bytes = std::size_t(cells) * projection_bins * sizeof(Sample);
            if (std::min<std::size_t>(workers, jobs) > shared_budget / scratch_bytes) {
                independent_rows();
                return;
            }

            const detail::StrategyCosts::Shape held_shape{
                cells, group_width, rows, first_row % group_width};
            const auto route = held_projection_costs.choose_held_projection(held_shape, routing_pressure(),
                                                                           !aligned && start_count > group_starts);
            const auto started = Clock::now();
            if (route == detail::Strategy::cpu) {
                independent_rows();
            } else {
                std::atomic<std::size_t> reused_cells{};
                energy_search.parallel(jobs, stop, [&](std::size_t job) {
                    const auto group_begin = first_group + job / steps_per_cell * groups_per_job;
                    const auto group_end = std::min(first_group + groups, group_begin + groups_per_job);
                    const auto residue = job % steps_per_cell;
                    std::vector<Sample> ring;
                    unsigned ring_start = 0;
                    std::uint64_t previous = 0;
                    std::size_t saved = 0;
                    for (auto group = group_begin; group < group_end; ++group) {
                        auto begin = group * group_width + residue;
                        if (begin < first_row) {
                            const auto skipped = first_row - begin;
                            begin += ((skipped + steps_per_cell - 1) / steps_per_cell) * steps_per_cell;
                        }
                        const auto end = std::min(end_row, (group + 1) * group_width);
                        if (group_begin + 1 == group_end && begin < end && begin + steps_per_cell >= end) {
                            process_cpu_row(begin);
                            continue;
                        }
                        for (auto row = begin; row < end && !stop.stop_requested(); row += steps_per_cell) {
                            unsigned advance = cells;
                            if (sparse) {
                                const auto [first, offset] = row_location(row);
                                const auto coordinate = first + offset;
                                if (!ring.empty()) advance = unsigned(std::min<std::uint64_t>(cells,
                                    (coordinate - previous) / cell_samples));
                                previous = coordinate;
                            } else if (!ring.empty()) {
                                advance = 1;
                            }
                            if (ring.empty()) ring.resize(std::size_t(cells) * projection_bins);
                            ring_start = (ring_start + advance) % cells;
                            auto complex = std::span(tile.complex).subspan(row * projection_bins, projection_bins);
                            auto power = std::span(tile.energy).subspan(row * projection_bins, projection_bins);
                            for (unsigned cell = 0; cell < cells; ++cell) {
                                const auto index = (ring_start + cell) % cells;
                                auto spectrum = std::span<Sample, projection_bins>(
                                    ring.data() + std::size_t(index) * projection_bins, projection_bins);
                                if (cell + advance >= cells) project_or_cached(row, cell, spectrum);
                                accumulate(cell, spectrum, complex, power);
                            }
                            saved += cells - advance;
                            finish_row(row);
                        }
                    }
                    reused_cells.fetch_add(saved, std::memory_order_relaxed);
                });
                stats.projection_shared_cells += reused_cells.load(std::memory_order_relaxed);
            }
            held_projection_costs.record(held_shape, route, seconds(started));
        };

        const bool sliding_available = row_count > reused && reused == 0 && cells == 1 &&
            search.fine_phase_search && aperture_step == 1 && affine == Affine{} && !profile.guarded_hops() &&
            stride == start_count && start_count <= max_starts;
        const auto process_sliding = [&] {
            static const auto rotate = [] {
                std::array<Sample, projection_bins> factors{};
                for (unsigned bin = 0; bin < projection_bins; ++bin) {
                    const auto angle = 2 * std::numbers::pi * double(bin) / projection_bins;
                    factors[bin] = Sample(std::polar(1., angle));
                }
                return factors;
            }();
            energy_search.parallel(tones, stop, [&](std::size_t slot) {
                if (stop.stop_requested()) return;
                const auto row_base = slot * stride;
                const auto tone_offset = profile.tone_offset(slot);
                auto first = start + tone_offset;
                std::array<Sample, projection_bins> raw{};
                project_cell_raw(first, 0, raw, stop);
                for (std::size_t t = 0; t < stride; ++t) {
                    if (stop.stop_requested()) return;
                    if (t) {
                        const auto previous = first + t - 1;
                        const auto outgoing = aperture(previous, 1).front();
                        const auto incoming = aperture(previous + cell_samples, 1).front();
                        for (unsigned bin = 0; bin < projection_bins; ++bin) {
                            const auto edge = (bin & 1u) ? -incoming : incoming;
                            raw[bin] = rotate[bin] * (raw[bin] - outgoing + edge);
                        }
                    }
                    auto normalized = raw;
                    normalize(normalized, profile);
                    const auto row = row_base + t;
                    auto complex = std::span(tile.complex).subspan(row * projection_bins, projection_bins);
                    auto power = std::span(tile.energy).subspan(row * projection_bins, projection_bins);
                    accumulate(0, normalized, complex, power);
                    finish_row(row);
                }
            });
        };

        constexpr std::size_t host_budget = 8u * 1024u * 1024u;
        constexpr std::size_t aperture_bytes = projection_bins * sizeof(Sample);
        constexpr std::size_t max_apertures = host_budget / aperture_bytes;
        const auto remaining = row_count - reused;
        [[maybe_unused]] const bool device_geometry = remaining && cells <= max_apertures &&
                                                        search.compute != Compute::cpu;
        const bool vulkan_available =
#if defined(DATAPUMP_MATRIX_VULKAN)
            device_geometry && projection_device_usable;
#else
            false;
#endif
        const bool cuda_fft_available =
#if defined(DATAPUMP_MATRIX_CUDA_PROJECTION)
            device_geometry && cuda_fft_usable;
#else
            false;
#endif
        const bool matrix_available =
#if defined(DATAPUMP_MATRIX_CUDA_PROJECTION)
            device_geometry;
#else
            false;
#endif
        const std::size_t cost_flags = std::size_t(profile.guarded_hops()) | (std::size_t(search.spread) << 1) |
            (std::size_t(search.keep_detector) << 2) | (std::size_t(search.fine_phase_search) << 3) |
            (std::size_t(affine.clock_ppm != 0) << 4) | (std::size_t(affine.drift != 0) << 5) |
            (std::size_t(calendar_step != 0) << 6) | (std::size_t(share_host) << 7);
        const detail::StrategyCosts::Shape shape{cells, stride, row_count - reused, cost_flags};

        const bool bounded_geometry = cells == 1 && !search.helper_assistance && !search.fine_phase_search &&
            !search.diffuse_covariance_hz && !search.clock_trial_ppm && !search.drift_trial_hz_per_second &&
            (!search.spread || search.spread_bins == 1);
        auto strategy = detail::Strategy::cpu;
        auto split_accelerator = detail::Strategy::cpu;
        [[maybe_unused]] double split_device_share = 0.;
        const auto requested = require_exact ? StageCompute::cpu : search.projection_compute;
        const bool forced = requested != StageCompute::automatic && requested != StageCompute::cpu;
        const bool gpu_projection = search.compute == Compute::gpu && requested == StageCompute::automatic;
        if (forced && remaining) {
            switch (requested) {
            case StageCompute::accelerator:
                if (!vulkan_available) throw Error("Matrix Vulkan projection is unavailable.");
                strategy = detail::Strategy::vulkan;
                break;
            case StageCompute::cuda_fft:
                if (!cuda_fft_available) throw Error("Matrix CUDA FFT projection is unavailable.");
                strategy = detail::Strategy::cuda_fft;
                break;
            case StageCompute::bounded_matrix_dft:
                if (!matrix_available || !bounded_geometry)
                    throw Error("Bounded Matrix DFT requires native CUDA and one-cell coarse search without affine or Helper trials.");
                strategy = detail::Strategy::matrix_bounded;
                break;
            case StageCompute::matrix_dft:
                if (!matrix_available) throw Error("Matrix CUDA matrix DFT projection is unavailable.");
                strategy = detail::Strategy::matrix_dft;
                break;
            default: break;
            }
        } else if (requested == StageCompute::automatic && remaining && (gpu_projection || affine == Affine{})) {
            // Affine trials measured worse complete service when staging their
            // quiet acquisitions on the accelerators. Their exact interpolation
            // and FFT remain together on the CPU in the automatic route.
            const auto apertures = remaining * cells;
            const bool vulkan_candidate = vulkan_available && (gpu_projection || detail::projection_can_probe(
                detail::Strategy::vulkan, projection_device.ready(), apertures, cpu_projection_seconds));
            bool cuda_warm = false;
#ifdef DATAPUMP_MATRIX_CUDA_PROJECTION
            cuda_warm = cuda_projection_warm;
#endif
            const bool cuda_candidate = cuda_fft_available && (gpu_projection || detail::projection_can_probe(
                detail::Strategy::cuda_fft, cuda_warm, apertures, cpu_projection_seconds));
            constexpr std::size_t split_minimum_apertures = 256;
            const bool allow_split = workers > 1 && remaining >= split_minimum_apertures &&
                                     apertures <= max_apertures;
            // Do not replace a reusable exact projection grid with a new
            // bounded trial. Non-overlapping ready groups can compare it
            // against the FFT routes on this processor.
            const bool bounded_candidate = matrix_available && bounded_geometry && cuda_warm &&
#ifdef DATAPUMP_MATRIX_CUDA_PROJECTION
                                           bounded_device_usable &&
#endif
                                           !reused && apertures >= 128;
            const auto choice = projection_costs.choose_projection(shape, vulkan_candidate,
                sliding_available, cuda_candidate, routing_pressure(), allow_split, bounded_candidate, gpu_projection);
            strategy = choice.strategy;
            split_accelerator = choice.accelerator;
            split_device_share = choice.device_share;
            if (gpu_projection && device_geometry && strategy == detail::Strategy::cpu)
                throw Error("Matrix GPU projection was required but is unavailable.");
        }

        // A matching aperture is reusable with either arithmetic. Keep track
        // of retained matrix rows so the admission check replaces the entire
        // projection with the reference when any of them can affect it.
        projected_matrix = projected_matrix && reused;
        bounded_matrix = strategy == detail::Strategy::matrix_bounded;
        bounded_matrix_ready = bounded_matrix && !reused;
        bounded_matrix_shape = shape;
        std::string failure;
#if defined(DATAPUMP_MATRIX_VULKAN) || defined(DATAPUMP_MATRIX_CUDA_PROJECTION)
        bool tried_vulkan = false, tried_cuda_fft = false;
        for (;;) {
            const bool mixed = strategy == detail::Strategy::mixed;
            const auto accelerator_strategy = mixed ? split_accelerator : strategy;
            const bool gpu = mixed || strategy == detail::Strategy::vulkan || strategy == detail::Strategy::cuda_fft ||
                             strategy == detail::Strategy::matrix_dft || bounded_matrix;
            if (!gpu) break;
            tried_vulkan |= accelerator_strategy == detail::Strategy::vulkan;
            tried_cuda_fft |= accelerator_strategy == detail::Strategy::cuda_fft;
            const auto started_gpu = Clock::now();
            try {
                const bool matrix = accelerator_strategy == detail::Strategy::matrix_dft || bounded_matrix;
                bool matrix_approximated = false;
                const auto rows_per_chunk = max_apertures / cells;
                const auto process_accelerator_rows = [&](std::size_t first_row, std::size_t active_rows,
                                                          bool use_workers = true) {
                    if (stop.stop_requested()) throw DspCancelled("Matrix accelerator projection was cancelled.");
                    std::vector<Sample> apertures(active_rows * cells * projection_bins);
                    const auto row_window = [&](std::size_t offset, unsigned cell) {
                        return std::span<Sample, projection_bins>(
                            apertures.data() + (offset * cells + cell) * projection_bins, projection_bins);
                    };
                    const auto prepare = [&](std::size_t offset) {
                        const auto row = first_row + offset;
                        const auto [sample, tone] = row_location(row);
                        for (unsigned cell = 0; cell < cells; ++cell)
                            prepare_cell(sample, tone + std::size_t(cell) * cell_samples, row_window(offset, cell), affine,
                                         cached_clock_cell(row, cell));
                    };
                    const auto prepare_inputs = [&] {
                        if (use_workers) energy_search.parallel(active_rows, stop, prepare);
                        else for (std::size_t offset = 0; offset < active_rows; ++offset) prepare(offset);
                    };
                    prepare_inputs();

                    bool complete_spectrum = !matrix;
                    if (accelerator_strategy == detail::Strategy::vulkan) {
#ifdef DATAPUMP_MATRIX_VULKAN
                        std::vector<detail::ProjectionAssignment> assignments;
                        const auto project = [&] {
                            return projection_device.project(apertures, stats.projection_device, failure, assignments,
                                use_workers ? energy_search.available_coordinators() : 1);
                        };
                        bool completed = project();
                        if (!completed && gpu_projection && projection_device.ready() && !stop.stop_requested()) {
                            // The pool retired failing shards. Rebuild the
                            // partially transformed apertures before retrying.
                            prepare_inputs();
                            completed = project();
                        }
                        if (!completed)
                            throw Error(failure.empty() ? "Matrix Vulkan projection failed." : failure);
                        record_projection_adapters(assignments);
#endif
                    } else {
#ifdef DATAPUMP_MATRIX_CUDA_PROJECTION
                        const auto neighbor = search.spread ? 2 * int(search.spread_bins) : 0;
                        const auto guard = shift_count + neighbor;
                        const auto first_position = search.keep_detector ? 0u : profile.position_begin();
                        const auto positions = search.keep_detector ? unsigned(grid_positions) : profile.position_extent();
                        auto first_bin_needed = 2 * (first_bin + int(first_position)) - guard;
                        auto needed_bins = unsigned(2 * (positions - 1) + 2 * guard + 1);
                        const auto [reference_first, reference_count] = noise_reference_positions(profile);
                        if (matrix && profile.sub9()) {
                            // A partial matrix projection needs the noise
                            // reference as well as the signal bins.
                            const auto after_bin = std::max(first_bin_needed + int(needed_bins),
                                2 * (first_bin + int(reference_first + reference_count) - 1) + 1);
                            first_bin_needed = std::min(first_bin_needed, 2 * (first_bin + int(reference_first)));
                            needed_bins = std::min<unsigned>(projection_bins, unsigned(after_bin - first_bin_needed));
                        }
                        detail::CudaProjectionReceipt work;
                        const auto kind = bounded_matrix ? detail::CudaProjectionKind::bounded_matrix :
                            matrix ? detail::CudaProjectionKind::matrix : detail::CudaProjectionKind::fft;
                        if (!cuda_projection.project(apertures, kind, first_bin_needed, needed_bins, work, failure,
                            {fft_bin(reference_first), reference_count, tones * cells}))
                            throw Error(failure.empty() ? "Matrix CUDA projection failed." : failure);
                        cuda_projection_warm = true;
                        stats.projection_device = std::move(work.device);
                        stats.projection_input_bytes += work.input_bytes;
                        stats.projection_output_bytes += work.output_bytes;
                        stats.projection_upload_seconds += work.upload_seconds;
                        stats.projection_command_seconds += work.command_seconds;
                        stats.projection_readback_seconds += work.readback_seconds;
                        stats.projection_matrix_fft_fallbacks += work.matrix_fft_fallbacks;
                        if (bounded_matrix)
                            bounded_matrix_ready &= work.bounded_matrix_eligible && work.matrix_fft_fallbacks == 0;
                        complete_spectrum = !matrix || work.matrix_fft_fallbacks == active_rows * cells;
                        matrix_approximated |= !complete_spectrum;
#endif
                    }

                    const auto finish = [&](std::size_t offset) {
                        const auto row = first_row + offset;
                        auto complex = std::span(tile.complex).subspan(row * projection_bins, projection_bins);
                        auto power = std::span(tile.energy).subspan(row * projection_bins, projection_bins);
                        for (unsigned cell = 0; cell < cells; ++cell) {
                            auto spectrum = row_window(offset, cell);
                            if (!normalize(spectrum, profile, complete_spectrum)) {
                                const auto [sample, tone] = row_location(row);
                                project_cell(sample, tone + std::size_t(cell) * cell_samples, spectrum, stop, affine,
                                             cached_clock_cell(row, cell));
                            }
                            accumulate(cell, spectrum, complex, power);
                        }
                        finish_row(row);
                    };
                    if (use_workers) energy_search.parallel(active_rows, stop, finish);
                    else for (std::size_t offset = 0; offset < active_rows; ++offset) finish(offset);
                };

                const auto first_new_row = reused;
                if (mixed) {
                    const auto cpu_rows = std::clamp<std::size_t>(
                        std::size_t(std::llround(remaining * (1. - split_device_share))), 1, remaining - 128);
                    const auto device_rows = remaining - cpu_rows;
                    auto* work = accelerator_strategy == detail::Strategy::vulkan ?
                        &stats.projection_vulkan : &stats.projection_cuda_fft;
                    Clock::time_point cpu_started, cpu_completed;
                    std::once_flag first_cpu_projection;
                    std::atomic<std::size_t> cpu_finished{};
                    energy_search.parallel_during(cpu_rows, stop, [&](std::size_t offset) {
                        std::call_once(first_cpu_projection, [&] { cpu_started = Clock::now(); });
                        process_cpu_row(first_new_row + offset);
                        if (cpu_finished.fetch_add(1, std::memory_order_relaxed) + 1 == cpu_rows)
                            cpu_completed = Clock::now();
                    }, [&] {
                        const auto gpu_started = Clock::now();
                        process_accelerator_rows(first_new_row + cpu_rows, device_rows, false);
                        record(*work, gpu_started, device_rows * cells);
                    });
                    if (cpu_finished.load(std::memory_order_relaxed) == cpu_rows) {
                        const auto elapsed = std::chrono::duration<double>(cpu_completed - cpu_started).count();
                        stats.projection_split_cpu.last_seconds = elapsed;
                        stats.projection_split_cpu.total_seconds += elapsed;
                        stats.projection_split_cpu.units += cpu_rows * cells;
                        ++stats.projection_split_cpu.assignments;
                        ++stats.host_projection_assignments;
                        record(stats.projection_split, started_strategy, remaining * cells);
                    }
                } else {
                    for (std::size_t first_row = first_new_row; first_row < row_count;
                         first_row += rows_per_chunk) {
                        const auto active_rows = std::min(rows_per_chunk, row_count - first_row);
                        process_accelerator_rows(first_row, active_rows);
                    }
                }
                projected_matrix |= matrix_approximated;
                stats.projection_status = "Accelerator projection completed";
                auto* work = accelerator_strategy == detail::Strategy::vulkan ?
                    &stats.projection_vulkan : &stats.projection_cuda_fft;
                stats.projection_route = mixed ? "CPU + Vulkan FFT" : "Vulkan FFT";
                if (accelerator_strategy == detail::Strategy::cuda_fft) {
                    work = &stats.projection_cuda_fft;
                    stats.projection_route = mixed ? "CPU + CUDA FFT" : "CUDA FFT";
                } else if (bounded_matrix) {
                    work = &stats.projection_bounded_matrix;
                    stats.projection_route = "CUDA bounded INT8 matrix DFT";
                } else if (matrix) {
                    work = &stats.projection_matrix_dft;
                    stats.projection_route = "CUDA compensated matrix DFT";
                }
                if (!mixed) record(*work, started_gpu, remaining * cells);
                break;
            } catch (const std::exception& error) {
                failure = error.what();
                if (stop.stop_requested() || forced) throw;
#ifdef DATAPUMP_MATRIX_VULKAN
                if (accelerator_strategy == detail::Strategy::vulkan)
                    projection_device_usable = projection_device.ready();
#endif
#ifdef DATAPUMP_MATRIX_CUDA_PROJECTION
                if (accelerator_strategy == detail::Strategy::cuda_fft) cuda_fft_usable = false;
                if (bounded_matrix) bounded_device_usable = false;
#endif
                bounded_matrix = bounded_matrix_ready = false;
                if (gpu_projection) {
                    // Compiled backends can still fail device discovery or
                    // resource admission. Retry on another device backend
                    // using the original samples before rejecting GPU-only.
                    if (vulkan_available && !tried_vulkan) strategy = detail::Strategy::vulkan;
                    else if (cuda_fft_available && !tried_cuda_fft) strategy = detail::Strategy::cuda_fft;
                    else throw;
                    continue;
                }
                stats.projection_status = "Accelerator projection unavailable; CPU fallback: " + failure;
                strategy = detail::Strategy::cpu;
                break;
            }
        }
#endif
        std::size_t shared_rows = 0;
        if (strategy == detail::Strategy::sliding) {
            process_sliding();
            ++stats.host_projection_assignments;
            stats.projection_route = "CPU sliding recurrence";
            stats.projection_device.clear();
            stats.projection_status = "CPU sliding recurrence active";
        } else if (strategy == detail::Strategy::cpu) {
            const auto started_cpu = Clock::now();
            // A failed device attempt can already have overwritten part
            // of the previous tile. Rebuild every row on fallback.
            if (share_host && failure.empty()) {
                // A row is a function of start, affine trial and actual
                // tone offset, independent of the keyed positions. Keep all
                // its normalized planes in place until that offset changes.
                std::vector<unsigned> changed;
                for (unsigned tone = 0; tone < tones; ++tone)
                    if (profile.tone_offset(tone, previous_phase * address_stride) !=
                        profile.tone_offset(tone, timing_phase * address_stride))
                        changed.push_back(tone);
                shared_rows = row_count - changed.size() * stride;
                stats.projection_shared_cells += shared_rows * cells;
                energy_search.parallel(changed.size() * stride, stop, [&](std::size_t i) {
                    process_cpu_row(changed[i / stride] * stride + i % stride);
                });
            } else {
                process_cpu(reused, row_count);
            }
            projected_host = true;
            if (row_count > reused + shared_rows) ++stats.host_projection_assignments;
            if (requested == StageCompute::automatic && affine == Affine{} && remaining)
                cpu_projection_seconds += seconds(started_cpu);
            stats.projection_route = "CPU FFT";
            stats.projection_device.clear();
            if (failure.empty()) {
                stats.projection_status = require_exact ? "CPU reference projection" :
                    gpu_projection ? "CPU projection for unsupported GPU geometry" : "CPU projection active";
            }
        }
        // Worker threads only record coordinates in their own row slots. Mark
        // shared cache entries after all projection work has joined.
        for (auto& [_, saved] : prefetched_spectra) {
            if (prefetched_used[saved.slot].exchange(false, std::memory_order_relaxed)) {
                saved.consumed = true;
                ++stats.projection_prefetch_hits;
            }
        }
        if (strategy == detail::Strategy::mixed)
            projection_costs.record_projection_split(shape, split_accelerator, seconds(started_strategy));
        else if (strategy != detail::Strategy::matrix_dft && !bounded_matrix)
            projection_costs.record(shape, strategy, seconds(started_strategy));
        if (continuous_grid && !bounded_matrix) projection_start = start;
        projected_group_start = start;
        projected_group_count = start_count;
        projected_start_step = sample_step;
        record(stats.projection, started_projection, (row_count - reused - shared_rows) * cells);
    }

    float sub9_peak_power(std::span<const float, projection_bins> power) const {
        const auto margin = shift_count + (search.spread ? 2 * int(search.spread_bins) : 0);
        const auto first = fft_bin(profile.position_begin(), -margin);
        const auto count = 2 * (profile.position_extent() - 1) + 2 * margin + 1;
        float peak = power_cap;
        for (std::size_t offset = 0; offset < count; ++offset)
            peak = std::max(peak, power[(first + offset) & (projection_bins - 1)]);
        return peak;
    }

    bool sub9_clipped() const {
        const auto observed = std::span(tile.observed);
        for (std::size_t offset = 0; offset < observed.size(); offset += projection_bins)
            if (sub9_peak_power(observed.subspan(offset).first<projection_bins>()) > power_cap)
                return true;
        return false;
    }

    void prepare_sub9_contrast(std::stop_token stop) {
        if (!tile.contrast_energy.empty()) return;
        tile.contrast_energy.resize(tile.observed.size());
        if (search.spread) tile.contrast_spread.resize(tile.observed.size());
        energy_search.parallel(tile.observed.size() / projection_bins, stop, [&](std::size_t row) {
            const auto offset = row * projection_bins;
            const auto observed = std::span(tile.observed).subspan(offset).first<projection_bins>();
            const auto power = std::span(tile.contrast_energy).subspan(offset).first<projection_bins>();
            // Retain in-row ordering when strong diffuse sidelobes exceed
            // the per-bin cap together. The common gain leaves unit noise
            // centered at one while bounding the influence of each tone.
            const auto gain = (power_cap - 1.f) / (sub9_peak_power(observed) - 1.f);
            for (std::size_t bin = 0; bin < projection_bins; ++bin)
                power[bin] = std::min(std::lerp(1.f, observed[bin], gain), power_cap);
            if (search.spread)
                spread_power(power, std::span(tile.contrast_spread).subspan(offset, projection_bins), search.spread_bins);
        });
    }

    void prepare_sub9_noise_weighted(std::stop_token stop) {
        if (!tile.noise_weighted.empty()) return;
        tile.noise_weighted.resize(tile.observed.size());
        const auto first = fft_bin(profile.position_begin(), -shift_count);
        const auto count = 2 * (profile.position_extent() - 1) + 2 * shift_count + 1;
        // A unit-noise periodogram mean has nominal deviation 1/sqrt(cells).
        // Keep rows near that floor quiet, then limit the contribution of a
        // strong tone. This is a weight, not a test for a physical quiet slot.
        const auto noise_edge = 1.f + 2.f / std::sqrt(float(profile.cells_per_tone));
        energy_search.parallel(tile.observed.size() / projection_bins, stop, [&](std::size_t row) {
            const auto offset = row * projection_bins;
            const auto observed = std::span(tile.observed).subspan(offset).first<projection_bins>();
            const auto evidence = std::span(tile.noise_weighted).subspan(offset).first<projection_bins>();
            const auto local = [&](unsigned bin) {
                // Use half-bin shoulders, leaving the adjacent FSK centers
                // outside the sum. This integrates diffuse energy with less
                // direct leakage between labels than the full-bin aperture.
                return .5f * observed[bin] + .25f *
                    (observed[(bin - 1) & (projection_bins - 1)] +
                     observed[(bin + 1) & (projection_bins - 1)]);
            };
            auto scale = noise_edge;
            for (std::size_t i = 0; i < count; ++i)
                scale = std::max(scale, local((first + i) & (projection_bins - 1)) - noise_edge);
            for (unsigned bin = 0; bin < projection_bins; ++bin) {
                const auto excess = std::clamp((local(bin) - noise_edge) / scale, 0.f, 1.f);
                evidence[bin] = (power_cap - 1.f) * excess * excess;
            }
        });
    }

    void confirm_sub9_placements(std::span<const Hypothesis> hypotheses,
                                 std::span<const detail::Maximum> results,
                                 std::span<SearchPeaks> output, unsigned starts_per_group,
                                 std::uint64_t start, std::size_t sample_step, float energy_cutoff,
                                 std::stop_token stop) {
        // Charge every possible alignment in a physical word, the complete
        // UTC menu at each alignment, all carrier centers and all 1024 words.
        // Use the live search budget even when a simulation has a short window.
        constexpr double additional_false_budget = 1.e-6;
        constexpr auto clock_guard = std::chrono::nanoseconds(utc_search_radius).count();
        const auto search_span = 2 * (clock_guard + aperture_step * profile.iq_sample_period_ns());
        const auto addresses = 1 + search_span / key_quantum.count();
        const auto starts = block / aperture_step + 1;
        const auto tail_limit = additional_false_budget / (double(starts) * addresses * (2 * shift_count + 1) * words);
        const auto placement_cutoff = static_cast<float>(-std::log10(tail_limit));
        const auto power_cutoff = detail::carrier_trajectory_cutoff(energy_cutoff, unsigned(Sub9Evidence::noise_weighted));
        const auto scale = std::sqrt(float(profile.cells_per_tone) / float(tones));
        const auto first_position = profile.position_begin();
        const auto stride = profile.position_stride();
        const auto started = Clock::now();
        std::size_t checked = 0;
        for (std::size_t index = 0; index < hypotheses.size() && !stop.stop_requested(); ++index) {
            const auto& hypothesis = hypotheses[index];
            auto& best = output[hypothesis.first_row / starts_per_group].energy;
            if (ratio(best) > 1.f && !best.keyed_placement) continue;
            const auto& result = results[index];
            // Reuse the shortlisted word from the noise-weighted scoring
            // round. The lower prefilter just avoids expensive confirmation
            // of poor nominees. Admission requires both checks.
            if (!(result.deviation > 0 && (result.score - result.mean) / result.deviation >= energy_reference))
                continue;
            const auto& schedule = schedules[hypothesis.first_tone / tones];
            std::array<std::array<float, sub9_tone_positions>, symbols> rows;
            std::array<unsigned, symbols> labels;
            float measured_power = 0.f;
            for (unsigned tone = 0; tone < tones; ++tone) {
                const auto offset = std::size_t(hypothesis.first_row + tone * hypothesis.row_stride) * projection_bins;
                const auto position = schedule.tones[tone].position[result.word];
                labels[tone] = static_cast<unsigned>((position - first_position) / stride);
                measured_power += tile.energy[offset + fft_bin(position, hypothesis.shift)];
                for (unsigned label = 0; label < sub9_tone_positions; ++label)
                    rows[tone][label] = tile.noise_weighted[offset + fft_bin(first_position + label * stride,
                                                                            hypothesis.shift)];
            }
            if (!(absolute_energy_score((measured_power - float(tones)) * scale) > power_cutoff)) continue;
            ++checked;
            const auto tail = detail::sub9_score_tail(rows, labels);
            if (!(tail < tail_limit)) continue;
            const auto placement_score = static_cast<float>(-std::log10(tail));
            if (placement_score <= placement_cutoff || (best.keyed_placement && placement_score <= best.score))
                continue;
            best = Peak{start + hypothesis.first_row * sample_step, hypothesis.first_tone / tones, result.word, 0,
                hypothesis.shift * double(bin_hz), placement_score, placement_cutoff, false, 0, {}};
            best.sub9_evidence = Sub9Evidence::noise_weighted;
            best.keyed_placement = true;
        }
        if (checked) {
            const auto elapsed = seconds(started);
            add_work(stats.cpu, checked, elapsed);
            host_scoring_seconds += elapsed;
        }
    }

    bool routing_pressure() const {
        const auto needed_through = ready_through();
        if (!needed_through) return false;
        const auto seen = std::min(stats.scored_through, received);
        // The first unscored aperture already includes one word of input.
        // Ask how much ready work follows it, even for minute-long words.
        const auto required = *needed_through > seen ? *needed_through - seen : 0;
        return stats.backlog_samples > required &&
            stats.backlog_samples - required > static_cast<std::uint64_t>(profile.iq_rate_hz());
    }

    void update_backlog() {
        const auto scored = std::max(stats.scored_through, origin);
        const auto unscored = received - std::min(received, scored);
        const auto queued = std::min<std::uint64_t>(pending_capture_samples,
                                                   std::numeric_limits<std::uint64_t>::max() - unscored);
        stats.backlog_samples = unscored + queued;
        stats.peak_backlog_samples = std::max(stats.peak_backlog_samples, stats.backlog_samples);
    }

    static constexpr float coherent_dispatch_guard = .25f;
    static constexpr float energy_dispatch_guard = .05f;

    bool coherent_cpu_confirmation(const detail::CoherentMaximum& value) const {
        return value.confirm_on_host || !std::isfinite(value.score) ||
            value.score >= search.coherent_cutoff - coherent_dispatch_guard;
    }

    bool long_energy_cpu_confirmation(const detail::Maximum& value, bool spread, float cutoff) const {
        const float scale = std::sqrt(float(profile.cells_per_tone) / float(tones));
        const float support = (value.score - float(tones)) * scale * (spread ? spread_support_gain : 1.f);
        const float score = keyed_energy_score(value, support);
        return !std::isfinite(score) || score >= cutoff - energy_dispatch_guard;
    }

    bool coherent_comparison_matches(const detail::CoherentMaximum& cpu,
                                     const detail::CoherentMaximum& device) const {
        return std::isfinite(device.score) && std::abs(cpu.score - device.score) <= coherent_dispatch_guard &&
            (cpu.score <= search.coherent_cutoff || (cpu.word == device.word && cpu.window == device.window));
    }

    // A device returns its own word moments, and the host resolves the
    // winning word and its sum. Judge the keyed contrast that decides.
    static float energy_comparison_difference(const detail::Maximum& cpu, const detail::Maximum& device) {
        const auto contrast = [](const detail::Maximum& value) {
            return value.deviation > 0 ? (value.score - value.mean) / value.deviation : 0.f;
        };
        if (cpu.word != device.word || cpu.score != device.score)
            return std::numeric_limits<float>::infinity();
        const float difference = std::abs(contrast(cpu) - contrast(device));
        return std::isfinite(difference) ? difference : std::numeric_limits<float>::infinity();
    }

    detail::CoherentMaximum score_host_coherent(const Hypothesis& hypothesis, unsigned tones_per_hop) const {
        return detail::score_coherent(tile.complex, hypothesis,
            schedules[hypothesis.first_tone / tones].tones, profile.tone_samples(), {0, 0, tones_per_hop},
            {}, {}, nullptr, bounded_matrix_ready ? bounded_matrix_norm : 0.f);
    }

    // Scores one run of adjacent carrier shifts with the host arithmetic.
    void score_host_coherent_run(std::span<const Hypothesis> run, std::span<detail::CoherentMaximum> results,
                                 unsigned tones_per_hop) const {
        const auto& first = run.front();
        if (clip_rows && detail::score_coherent_shifts({tile.clipped_real, tile.clipped_imag}, first,
                schedules[first.first_tone / tones].tones, profile.tone_samples(), tones_per_hop,
                bounded_matrix_ready ? bounded_matrix_norm : 0.f, results))
            return;
        for (std::size_t index = 0; index < run.size(); ++index)
            results[index] = score_host_coherent(run[index], tones_per_hop);
    }

    // Scores the coarse energy and coherent searches of one tile as a single
    // round. The host lanes and every ready scoring adapter draw from the
    // same queues of shift runs, so the split follows their actual speeds on
    // this tile and no stage waits for another to finish.
    void score_coarse(std::span<const Hypothesis> hypotheses, const detail::ScoreBatch& narrow,
                      const detail::ScoreBatch& wide, std::span<detail::Maximum> narrow_results,
                      std::span<detail::Maximum> wide_results, std::span<detail::CoherentMaximum> coherent,
                      unsigned tones_per_hop, std::stop_token stop, float long_energy_cutoff = 0.f) {
        namespace assign = detail::assignment;
        const auto started = Clock::now();
        detail::EnergySearch::validate(narrow);
        const bool score_spread = !wide_results.empty();
        if (score_spread) detail::EnergySearch::validate(wide);
        const bool energy_forced = search.compute == Compute::gpu;
        const bool score_coherence = !coherent.empty();
        const bool coherent_required = score_coherence && search.coherent_compute == StageCompute::accelerator;
        auto runs = detail::shift_runs(hypotheses, detail::coherent_shift_limit);
        // The two-tone device kernel assumes every pair ends a phase
        // interval. A repeated RF channel can extend one across a guard.
        const bool coherent_eligible = score_coherence && tones <= detail::coherent_device_tone_limit &&
            (!tones_per_hop || (tones_per_hop == 2 && (!profile.fhss.enabled() ||
                std::ranges::none_of(runs, [&](const detail::ShiftRun& run) {
                    const auto address = hypotheses[run.first].first_tone / tones;
                    return detail::shared_rf_groups(schedules[address].tones, 2);
                }))));
        if (coherent_required && !coherent_eligible)
            throw Error("Matrix Vulkan coherent scoring needs a supported schedule within its tone limit.");
        const bool prefer_gpu_coherence = score_coherence && energy_forced &&
            search.coherent_compute == StageCompute::automatic;
        // A lone lane cannot overlap a device with host scoring.
        const bool energy_shared = search.compute == Compute::automatic && workers > 1;
        const bool coherent_shared = search.compute != Compute::cpu && coherent_eligible &&
            (workers > 1 || energy_forced) &&
            search.coherent_compute == StageCompute::automatic;
        if ((energy_shared || coherent_shared) && host_scoring_seconds >= .15) energy_search.request_accelerator();
        const auto scorers = energy_search.scorers();
        const auto devices = unsigned(std::min<std::size_t>(scorers.size(), assign::device_limit));
        const auto every = devices ? (1u << devices) - 1u : 0u;
        const auto available_lanes = energy_search.available_coordinators();
        unsigned coherent_devices = every;
        bool coherent_device_ready = false;
        if (prefer_gpu_coherence) {
            for (unsigned i = 0; i < std::min(devices, available_lanes); ++i) {
                const auto& health = scoring_ledger.health[i][std::size_t(assign::Kind::coherent)];
                if (!health.usable) coherent_devices &= ~(1u << i);
                else if (!health.rest) coherent_device_ready = true;
            }
        }
        const bool coherent_gpu_only = prefer_gpu_coherence && coherent_eligible && coherent_device_ready;
        const bool coherent_forced = coherent_required || coherent_gpu_only;
        std::size_t longest = 1;
        for (const auto& run : runs) longest = std::max(longest, run.count);
        const detail::StrategyCosts::Shape shift_shape{hypotheses.size(), runs.size(), available_lanes, devices};
        auto shift_strategy = detail::Strategy::cpu;
        // A narrow configured or tracking grid may fit in one SIMD run.
        // Compare subdividing it across spare lanes with the larger SIMD run.
        // Broad grids and device-only jobs retain the larger tiles.
        const auto balanced_limit = hypotheses.empty() ? 1 : 1 + (hypotheses.size() - 1) / available_lanes;
        const auto limit = longest >= 2 * detail::coherent_shift_minimum
            ? std::max(balanced_limit, detail::coherent_shift_minimum) : balanced_limit;
        const bool compare_shift_layouts = !energy_forced && !coherent_forced &&
            runs.size() < available_lanes && limit < longest;
        if (compare_shift_layouts) {
            shift_strategy = coarse_shift_costs.choose_coarse_shifts(shift_shape, routing_pressure());
            if (shift_strategy == detail::Strategy::coarse_parallel_shifts) {
                runs = detail::shift_runs(hypotheses, limit);
                longest = limit;
            }
        }
        const auto units = std::uint32_t(runs.size());
        const auto range_hypotheses = [&](assign::Units range) {
            const auto& last = runs[range.first + range.count - 1];
            return last.first + last.count - runs[range.first].first;
        };
        const auto pull = [&runs, longest](const assign::Claim& claim) {
            return detail::HypothesisClaim([&runs, longest, &claim](std::size_t capacity) -> detail::HypothesisRange {
                const auto taken = claim(std::uint32_t(std::clamp<std::size_t>(
                    capacity / longest, 1, std::numeric_limits<std::uint32_t>::max())));
                if (!taken.count) return {};
                const auto& last = runs[taken.first + taken.count - 1];
                return {runs[taken.first].first, last.first + last.count - runs[taken.first].first};
            });
        };

        constexpr std::uint32_t audit_slots = 8;
        // Largest differences the audits of this round found. The round
        // compares them on this thread after its lanes have finished.
        float energy_difference = 0.f, coherent_difference = 0.f;
        std::array<assign::Job, 3> jobs;
        std::array<std::array<detail::DeviceScore, assign::device_limit>, 3> receipts{};
        const auto add_receipt = [](detail::DeviceScore& total, const detail::DeviceScore& receipt) {
            total.row_bytes += receipt.row_bytes;
            total.map_bytes += receipt.map_bytes;
            total.result_bytes += receipt.result_bytes;
            total.upload_seconds += receipt.upload_seconds;
            total.command_seconds += receipt.command_seconds;
            total.readback_seconds += receipt.readback_seconds;
            total.refine_seconds += receipt.refine_seconds;
        };
        std::vector<detail::Maximum> energy_reference(2 * audit_slots * longest);
        std::vector<detail::CoherentMaximum> coherent_reference(score_coherence ? audit_slots * longest : 0);
        unsigned job_count = 0;
        const auto add_energy = [&](const detail::ScoreBatch& batch, std::span<detail::Maximum> results) {
            const auto index = job_count++;
            auto& job = jobs[index];
            job.kind = assign::Kind::energy;
            job.units = units;
            job.host = !energy_forced;
            job.devices = energy_forced || energy_shared ? every : 0u;
            job.score = [&runs, batch, results](std::uint32_t unit) {
                const auto run = runs[unit];
                detail::score_cpu_shifts(batch, batch.hypotheses.subspan(run.first, run.count),
                                         results.subspan(run.first, run.count));
            };
            job.session = [&, batch, results, index](unsigned device, const assign::Claim& claim, std::string& error) {
                detail::DeviceScore receipt;
                const auto next = pull(claim);
                const std::optional<bool> complete = energy_forced
                    ? std::optional{scorers[device]->score(batch, results, receipt, error, next)}
                    : scorers[device]->try_score(batch, results, receipt, error, next);
                add_receipt(receipts[index][device], receipt);
                return complete;
            };
            const auto reference = std::span(energy_reference).subspan(index * audit_slots * longest,
                                                                       audit_slots * longest);
            job.audit_slots = audit_slots;
            job.reference = [&runs, batch, reference, longest](std::uint32_t unit, std::uint32_t slot) {
                const auto run = runs[unit];
                detail::score_cpu_shifts(batch, batch.hypotheses.subspan(run.first, run.count),
                                         reference.subspan(slot * longest, run.count));
            };
            job.agrees = [&runs, &energy_difference, results, reference, longest](std::uint32_t unit,
                                                                                  std::uint32_t slot) {
                const auto run = runs[unit];
                float worst = 0.f;
                for (std::size_t index = 0; index < run.count; ++index)
                    worst = std::max(worst, energy_comparison_difference(reference[slot * longest + index],
                                                                         results[run.first + index]));
                energy_difference = std::max(energy_difference, worst);
                return worst <= energy_dispatch_guard;
            };
        };
        add_energy(narrow, narrow_results);
        if (score_spread) add_energy(wide, wide_results);
        const auto coherent_index = job_count;
        const detail::CoherentScoreBatch coherent_batch{tile.complex, maps, phase_map, hypotheses, tones,
            profile.cells_per_tone, map_bank, bounded_matrix_ready ? bounded_matrix_norm : 0.f, tones_per_hop,
            search.coherent_cutoff};
        if (score_coherence) {
            ++job_count;
            auto& job = jobs[coherent_index];
            job.kind = assign::Kind::coherent;
            job.units = units;
            job.host = !coherent_forced;
            job.devices = coherent_forced || coherent_shared ? coherent_devices : 0u;
            job.audit_device_only = coherent_gpu_only;
            job.score = [&](std::uint32_t unit) {
                const auto run = runs[unit];
                score_host_coherent_run(hypotheses.subspan(run.first, run.count),
                                        coherent.subspan(run.first, run.count), tones_per_hop);
            };
            job.session = [&](unsigned device, const assign::Claim& claim, std::string& error) {
                detail::DeviceScore receipt;
                const auto next = pull(claim);
                const std::optional<bool> complete = coherent_forced
                    ? std::optional{scorers[device]->score_coherent(coherent_batch, coherent, receipt, error, next)}
                    : scorers[device]->try_score_coherent(coherent_batch, coherent, receipt, error, next);
                add_receipt(receipts[coherent_index][device], receipt);
                return complete;
            };
            job.audit_slots = audit_slots;
            job.reference = [&](std::uint32_t unit, std::uint32_t slot) {
                const auto run = runs[unit];
                score_host_coherent_run(hypotheses.subspan(run.first, run.count),
                    std::span(coherent_reference).subspan(slot * longest, run.count), tones_per_hop);
            };
            job.agrees = [&](std::uint32_t unit, std::uint32_t slot) {
                const auto run = runs[unit];
                bool matches = true;
                for (std::size_t index = 0; index < run.count; ++index) {
                    const auto& host = coherent_reference[slot * longest + index];
                    const auto& device = coherent[run.first + index];
                    const float difference = std::abs(host.score - device.score);
                    coherent_difference = std::max(coherent_difference,
                        std::isfinite(difference) ? difference : std::numeric_limits<float>::infinity());
                    // Skip this comparison only when the new guard already
                    // requires an exact replacement of an apparent rejection.
                    if (device.confirm_on_host &&
                        device.score < search.coherent_cutoff - coherent_dispatch_guard)
                        continue;
                    matches = matches && coherent_comparison_matches(host, device);
                }
                return matches;
            };
        }

        auto& knowledge = scoring_ledger.find({tones, profile.cells_per_tone, tones_per_hop, tile.stride,
            std::uint32_t(longest), bounded_matrix_ready ? 1u : 0u});
        const auto lanes = devices ? available_lanes : std::min(available_lanes, std::max(1u, units * job_count));
        assign::Round round(scoring_ledger, knowledge, std::span<const assign::Job>(jobs.data(), job_count),
                            lanes, devices, stop);
        // Lanes left waiting for a device tile project apertures the next
        // group will need. A device with nothing to score transforms them.
        HostLookahead host_ahead;
        const double host_round_seconds = knowledge.round_seconds;
        auto device_ahead = score_coherence ? plan_device_lookahead(host_round_seconds) : DeviceLookahead{};
        if (!device_ahead.coordinates.empty()) {
            round.idle_device([&] { run_device_lookahead(device_ahead); });
        } else if (!energy_forced && score_coherence && devices && round.lanes() > 1) {
            host_ahead.coordinates = plan_prefetch(projected_group_start, projected_group_count, tile_affine);
            host_ahead.generated.resize(host_ahead.coordinates.size() * projection_bins);
            host_ahead.finished.assign(host_ahead.coordinates.size(), 0);
            round.background(std::uint32_t(host_ahead.coordinates.size()),
                             [&](std::uint32_t row) { project_ahead(host_ahead, row, stop); });
        }
        energy_search.parallel_admitted(round.lanes(), stop, [&](std::size_t lane) { round.lane(lane); });
        const auto& ledger_health = scoring_ledger.health;
        const auto withdrawn = [&](unsigned device, assign::Kind kind) {
            return !ledger_health[device][std::size_t(kind)].usable;
        };
        double repair_energy_seconds = 0., repair_coherent_seconds = 0.;
        bool confirmed_coherent = false;
        std::size_t confirmed_energy = 0;
        std::optional<std::string> coherent_device_failure;
        const auto finalize = [&](const assign::Report& scored) {
            const auto finalize_started = Clock::now();
            commit_ahead(host_ahead);
            commit_device_lookahead(device_ahead, scored.seconds, host_round_seconds);
            for (unsigned index = 0; index < job_count; ++index) {
                if (!scored.jobs[index].failed) continue;
                if (index == coherent_index && coherent_gpu_only && !stop.stop_requested()) {
                    coherent_device_failure = scored.jobs[index].error;
                    continue;
                }
                throw Error((index == coherent_index ? "Matrix Vulkan coherent scoring failed: "
                                                     : "Matrix GPU scoring failed: ") + scored.jobs[index].error);
            }
            // A whole coherent replay also replaces its withdrawn trials.
            // Forced energy jobs do not participate in this audit.
            if (!coherent_device_failure && !scored.repair.empty()) {
                const auto repair_started = Clock::now();
                energy_search.parallel(scored.repair.size(), stop, [&](std::size_t index) {
                    jobs[scored.repair[index].first].score(scored.repair[index].second);
                });
                const double elapsed = seconds(repair_started);
                const auto coherent_repairs = std::ranges::count(scored.repair, coherent_index,
                    &std::pair<unsigned, std::uint32_t>::first);
                repair_coherent_seconds = elapsed * coherent_repairs / scored.repair.size();
                repair_energy_seconds = elapsed - repair_coherent_seconds;
            }
            // Recheck possible admissions in the host arithmetic; continue
            // using the device moments for candidates well below the cutoff.
            if (coherent_device_failure) {
                const auto repair_started = Clock::now();
                energy_search.parallel(units, stop, [&](std::size_t unit) { jobs[coherent_index].score(unit); });
                repair_coherent_seconds += seconds(repair_started);
            } else if (score_coherence) {
                std::vector<std::size_t> confirmation;
                for (unsigned device = 0; device < devices; ++device) {
                    if (withdrawn(device, assign::Kind::coherent)) continue;
                    for (const auto range : scored.jobs[coherent_index].device[device].ranges) {
                        const auto first = runs[range.first].first;
                        for (auto index = first; index < first + range_hypotheses(range); ++index)
                            if (coherent_cpu_confirmation(coherent[index])) confirmation.push_back(index);
                    }
                }
                if (!confirmation.empty()) {
                    confirmed_coherent = true;
                    const auto confirmation_started = Clock::now();
                    energy_search.parallel(confirmation.size(), stop, [&](std::size_t index) {
                        const auto hypothesis = confirmation[index];
                        coherent[hypothesis] = score_host_coherent(hypotheses[hypothesis], tones_per_hop);
                    });
                    repair_coherent_seconds += seconds(confirmation_started);
                }
            } else if (long_energy_cutoff > 0.f) {
                std::vector<std::pair<bool, std::size_t>> confirmation;
                for (unsigned device = 0; device < devices; ++device) {
                    if (withdrawn(device, assign::Kind::energy)) continue;
                    for (unsigned job = 0; job < job_count; ++job) {
                        const auto results = job ? wide_results : narrow_results;
                        for (const auto range : scored.jobs[job].device[device].ranges) {
                            const auto first = runs[range.first].first;
                            for (auto index = first; index < first + range_hypotheses(range); ++index)
                                if (long_energy_cpu_confirmation(results[index], bool(job), long_energy_cutoff))
                                    confirmation.emplace_back(bool(job), index);
                        }
                    }
                }
                if (!confirmation.empty()) {
                    const auto confirmation_started = Clock::now();
                    energy_search.parallel(confirmation.size(), stop, [&](std::size_t item) {
                        const auto [spread, hypothesis] = confirmation[item];
                        const auto& batch = spread ? wide : narrow;
                        const auto results = spread ? wide_results : narrow_results;
                        results[hypothesis] = detail::score_cpu(batch, hypotheses[hypothesis]);
                    });
                    confirmed_energy = confirmation.size();
                    repair_energy_seconds += seconds(confirmation_started);
                }
            }
            return seconds(finalize_started);
        };
        const auto report = devices || !device_ahead.coordinates.empty() ? round.finish(finalize) : round.finish();
        record_scoring_contention(stats.scoring_contention, report);
        stats.scoring_audits += report.audited;
        stats.scoring_audit_failures += report.disagreed;
        stats.scoring_audit_energy_difference = std::max(stats.scoring_audit_energy_difference, energy_difference);
        stats.scoring_audit_coherent_difference =
            std::max(stats.scoring_audit_coherent_difference, coherent_difference);

        // Each stage is charged its share of the round's lane time. Device
        // sessions overlap those totals and are reported at their wall time.
        const double lane_share = 1. / report.lanes;
        std::size_t host_energy = 0, device_energy = 0, device_coherent = 0, most = 0;
        double host_energy_seconds = repair_energy_seconds, device_coherent_seconds = 0.;
        int busiest = -1;
        for (unsigned index = 0; index < job_count; ++index) {
            const auto& job = report.jobs[index];
            const bool is_coherent = index == coherent_index;
            std::size_t on_devices = 0;
            for (unsigned device = 0; device < devices; ++device) {
                const auto& work = job.device[device];
                if (!work.sessions) continue;
                std::size_t scored = 0;
                for (const auto range : work.ranges) scored += range_hypotheses(range);
                const bool accepted = !(is_coherent && coherent_device_failure) &&
                    !withdrawn(device, is_coherent ? assign::Kind::coherent : assign::Kind::energy);
                const auto accepted_units = accepted ? scored : 0;
                on_devices += accepted_units;
                const auto& receipt = receipts[index][device];
                stats.gpu_map_bytes_total += receipt.map_bytes;
                if (!scored) continue;
                if (accepted_units) {
                    if (const auto uuid = scorers[device]->uuid())
                        record_adapter(*uuid, scorers[device]->name(),
                                       is_coherent ? &AdapterWork::coherent : &AdapterWork::energy,
                                       accepted_units * (is_coherent ? words : 1), work.seconds);
                }
                if (is_coherent) {
                    add_work(stats.coherent_vulkan, accepted_units * words, work.seconds);
                    device_coherent_seconds += work.seconds;
                } else {
                    add_work(stats.gpu, accepted_units, work.seconds);
                    stats.row_bytes = receipt.row_bytes;
                    stats.map_bytes = receipt.map_bytes;
                    stats.result_bytes = receipt.result_bytes;
                    stats.upload_seconds = receipt.upload_seconds;
                    stats.command_seconds = receipt.command_seconds;
                    stats.readback_seconds = receipt.readback_seconds;
                    stats.refine_seconds = receipt.refine_seconds;
                }
                if (scored > most || (scored && scorers[device]->uuid() == stats.device_uuid)) {
                    most = scorers[device]->uuid() == stats.device_uuid ? hypotheses.size() + 1 : scored;
                    busiest = int(device);
                }
            }
            if (is_coherent) {
                device_coherent = on_devices;
            } else {
                device_energy += on_devices;
                host_energy += hypotheses.size() - on_devices;
                host_energy_seconds += (job.host_lane_seconds + job.audit_lane_seconds) * lane_share;
            }
        }
        const auto energy_total = hypotheses.size() * (score_spread ? 2 : 1);
        if (host_energy || confirmed_energy || host_energy_seconds > 0.)
            add_work(stats.cpu, host_energy + confirmed_energy, host_energy_seconds);
        const auto status_of = [&](assign::Kind kind) -> std::string {
            for (unsigned device = 0; device < devices; ++device)
                if (const auto& health = ledger_health[device][std::size_t(kind)]; !health.status.empty())
                    return health.status;
            return {};
        };
        const auto energy_status = status_of(assign::Kind::energy);
        stats.route = !device_energy ? (energy_status.empty() ? "CPU" : "CPU fallback")
            : device_energy == energy_total ? "GPU" : "CPU + GPU";
        stats.device_status = devices ? energy_status : energy_search.device_status();
        const auto host_coherent = score_coherence ? hypotheses.size() - device_coherent : 0;
        const auto coherent_total = score_coherence ? hypotheses.size() * words : 0;
        if (score_coherence) {
            if (host_coherent || confirmed_coherent) ++stats.host_coherent_assignments;
            stats.coherent_status = status_of(assign::Kind::coherent);
            if (coherent_device_failure)
                stats.coherent_status = "Vulkan coherent scoring failed; CPU fallback: " + *coherent_device_failure;
            else if (prefer_gpu_coherence && !coherent_eligible)
                stats.coherent_status = "CPU coherent scoring for unsupported GPU geometry";
            else if (prefer_gpu_coherence && !coherent_gpu_only && stats.coherent_status.empty())
                stats.coherent_status = "Vulkan coherent scoring unavailable; CPU fallback";
            stats.coherent_route = !device_coherent
                ? (stats.coherent_status.empty() ? "CPU direct" : "CPU fallback")
                : host_coherent ? "CPU direct + Vulkan FP32" : "Vulkan FP32 direct";
            add_work(stats.coherent, coherent_total,
                     (report.jobs[coherent_index].host_lane_seconds + report.jobs[coherent_index].audit_lane_seconds +
                      device_coherent_seconds) * lane_share + repair_coherent_seconds);
        }
        if (busiest >= 0 || (devices && stats.adapters.empty())) {
            const auto& scorer = *scorers[busiest >= 0 ? unsigned(busiest) : 0u];
            stats.device = scorer.name();
            stats.device_uuid = scorer.uuid();
            stats.device_pci_address = scorer.pci_address();
        }
        if (device_energy + device_coherent && host_energy + host_coherent)
            record(stats.scoring_overlap, started, energy_total + coherent_total);
        if (!(device_energy + device_coherent)) host_scoring_seconds += report.seconds;
        if (compare_shift_layouts)
            coarse_shift_costs.record(shift_shape, shift_strategy, seconds(started));
    }

    void prepare_long_wander(const Search& motion_search) {
        auto geometry = detail::carrier_trajectories(profile, motion_search);
        if (geometry.paths.empty()) {
            if (!search.wide_offset_section_bins.empty())
                throw Error("Matrix adaptive spread requires a carrier trajectory bank.");
            return;
        }
        long_wander.emplace();
        auto& bank = *long_wander;
        bank.geometry = std::move(geometry);
        bank.subrows.resize(bank.geometry.rows() * projection_bins);
        if (!search.wide_offset_section_bins.empty()) bank.adaptive_subrows.resize(bank.subrows.size());
        if (search.compute != Compute::cpu && bank.geometry.sections_per_tone == 1) {
            bank.bin_offsets.reserve(bank.geometry.paths.size() * tones);
            for (const auto& path : bank.geometry.paths)
                for (unsigned tone = 0; tone < tones; ++tone)
                    bank.bin_offsets.push_back(unsigned(path.offsets[tone]) & (projection_bins - 1));
        }
        // Admit the actual receiver budget up to the number of ready paths.
        // Allocate scratch only for lanes that prepare a path or an audit.
        bank.lanes.resize(std::min(std::size_t(workers), bank.geometry.paths.size()));
        for (const auto& path : bank.geometry.paths)
            bank.centers += path.last_shift - path.first_shift + 1;
        bank.ledger.processors = execution::host_resources(false).concurrent_threads;
        bank.ledger.throttles = &execution::quota_throttle_count;
    }

    LongWanderLane& long_wander_lane(std::size_t index) {
        auto& lane = long_wander->lanes[index];
        lane.energy.resize(tones * projection_bins);
        if (search.spread) lane.spread.resize(lane.energy.size());
        return lane;
    }

#if defined(DATAPUMP_MATRIX_VULKAN)
    bool audit_rolling_projection(std::span<const Sample> samples, std::span<const std::uint32_t> increments,
                                  std::span<const detail::ProjectionAssignment> assignments,
                                  bool diffuse, std::stop_token stop) {
        constexpr unsigned audit_interval = 64;
        constexpr int checkpoint_tolerance = 4; // Signed increments at the rolling Q12 scale.
        const auto checkpoint = long_power->checkpoint_length_samples();
        const auto cells_per_checkpoint = long_power->checkpoint_length_cells();
        std::size_t offset = 0;
        for (const auto& assignment : assignments) {
            const auto found = std::ranges::find(stats.adapters, assignment.uuid, &AdapterWork::uuid);
            const auto previous = found == stats.adapters.end() ? 0 :
                (diffuse ? found->projection.assignments : found->tensor.assignments);
            const auto count = assignment.rows / cells_per_checkpoint;
            if (previous % audit_interval == 0) {
                // Audit a new device before committing its first batch, then
                // rotate the sampled checkpoint within later batches.
                const auto index = offset + previous / audit_interval % count;
                std::array<std::uint32_t, projection_bins> cpu{};
                long_power->reference_checkpoint(samples.subspan(index * checkpoint, checkpoint), cpu, stop);
                const auto gpu = increments.subspan(index * projection_bins, projection_bins);
                if (!std::ranges::equal(cpu, gpu, [](std::uint32_t left, std::uint32_t right) {
                        const auto delta = std::bit_cast<std::int32_t>(left - right);
                        return delta >= -checkpoint_tolerance && delta <= checkpoint_tolerance;
                    })) {
                    if (diffuse) projection_device.retire_rolling_diffuse(assignment.uuid);
                    else projection_device.retire_rolling_tensor(assignment.uuid);
                    return false;
                }
                if (!diffuse) ++stats.projection_matrix_confirmations;
            }
            offset += count;
        }
        return true;
    }
#endif

    void accumulate_rolling_power(std::span<const Sample> input, std::stop_token stop) {
        const auto started_projection = Clock::now();
        std::size_t device_cells = 0;
        detail::LongPower::BatchProjector projector;
#if defined(DATAPUMP_MATRIX_VULKAN)
        std::optional<detail::StrategyCosts::Shape> host_shape;
        std::optional<detail::Strategy> guarded_strategy;
        const auto requested = search.projection_compute;
        const bool forced = requested == StageCompute::accelerator || requested == StageCompute::matrix_dft;
        const bool gpu_only = search.compute == Compute::gpu && requested == StageCompute::automatic;
        const auto diffuse = long_power->diffuse_device_plan();
        if (detail::LongPower::device_candidate(search)) {
            projector = [&](std::span<const Sample> samples, std::span<std::uint32_t> increments) {
                using detail::Strategy;
                const detail::StrategyCosts::Shape shape{1, 0, samples.size() / cell_samples, 0};
                constexpr auto cold_cpu_seconds = .035;
                const bool available = !rolling_retry_batches &&
                    (projection_device.ready() || rolling_cpu_seconds >= cold_cpu_seconds);
                if (rolling_retry_batches) --rolling_retry_batches;
                const bool tensor_available = !diffuse && projection_device.has_rolling_tensor_adapter();
                const bool fft_candidate = gpu_only ? projection_device.has_rolling_fft_adapter() || !tensor_available : available;
                auto strategy = requested == StageCompute::matrix_dft ? Strategy::tensor :
                    forced ? Strategy::vulkan : rolling_projection_costs.choose_rolling_projection(shape,
                        fft_candidate, (gpu_only || available) && tensor_available, routing_pressure(), gpu_only);
                if (strategy == Strategy::cpu) {
                    host_shape = shape;
                    return false;
                }
                const auto started_device = Clock::now();
                std::vector<detail::ProjectionAssignment> assignments;
                std::string device, failure;
                bool requires_reference = false;
                const auto project = [&] {
                    if (stop.stop_requested()) throw DspCancelled("Matrix long power projection interrupted");
                    return projection_device.project_long(samples, increments, strategy == Strategy::tensor,
                        device, failure, assignments, energy_search.available_coordinators(), &requires_reference,
                        diffuse ? &*diffuse : nullptr);
                };
                bool completed = project();
                if (!completed && !requires_reference && gpu_only) {
                    // A failed adapter is quarantined by the pool. Try a
                    // surviving FFT adapter or the other GPU arithmetic.
                    strategy = !diffuse && !projection_device.has_rolling_fft_adapter() && projection_device.has_rolling_tensor_adapter()
                        ? Strategy::tensor : Strategy::vulkan;
                    completed = project();
                }
                const bool tensor = strategy == Strategy::tensor;
                if (!completed) {
                    if (!requires_reference && (forced || gpu_only))
                        throw Error("Matrix Vulkan rolling projection: " + failure);
                    if (requires_reference) {
                        ++stats.rolling_projection_reference_batches;
                        guarded_strategy = strategy;
                        stats.projection_status = "CPU reference for high-dynamic-range rolling input";
                    } else {
                        // The pool retires a failing shard independently. A
                        // later batch can still use another physical adapter.
                        if (!tensor) rolling_retry_batches = projection_device.ready() ? 16 : 256;
                        stats.projection_status = "Vulkan rolling projection unavailable; CPU fallback: " + failure;
                    }
                    host_shape = shape;
                    return false;
                }
                if (stop.stop_requested()) throw DspCancelled("Matrix long power projection interrupted");
                if ((diffuse || (tensor && !forced)) &&
                    !audit_rolling_projection(samples, increments, assignments, diffuse.has_value(), stop)) {
                    ++stats.rolling_projection_reference_batches;
                    guarded_strategy = strategy;
                    host_shape = shape;
                    stats.projection_status = "Vulkan rolling checkpoint disagreed with CPU reference";
                    return false;
                }
                auto& work = tensor ? stats.projection_matrix_dft : stats.projection_vulkan;
                record_projection_adapters(assignments, tensor ? &AdapterWork::tensor : &AdapterWork::projection);
                for (const auto& assignment : assignments) {
                    add_work(work, assignment.rows, assignment.seconds);
                    device_cells += assignment.rows;
                }
                rolling_projection_costs.record(shape, strategy, seconds(started_device));
                stats.projection_input_bytes += samples.size_bytes();
                stats.projection_output_bytes += increments.size_bytes();
                stats.projection_device = std::move(device);
                if (profile.wide_offset_pool())
                    stats.projection_route = stats.host_projection_assignments ?
                        "CPU + Vulkan FFT wide-offset rolling power" : "Vulkan FFT wide-offset rolling power";
                else if (diffuse)
                    stats.projection_route = stats.host_projection_assignments ?
                        "CPU + Vulkan FFT rolling diffuse projection" : "Vulkan FFT rolling diffuse projection";
                else
                    stats.projection_route = tensor ? "Vulkan Tensor Core rolling power" :
                        stats.host_projection_assignments ? "CPU + Vulkan FFT rolling power" : "Vulkan FFT rolling power";
                stats.projection_status = "Vulkan rolling projection completed";
                return true;
            };
        }
#endif
        const auto cells = long_power->push(input, energy_search, stop, projector);
        if (!cells) return;
        record(stats.projection, started_projection, cells);
        if (cells > device_cells) {
            ++stats.host_projection_assignments;
            if (stats.projection_vulkan.assignments) {
                if (profile.wide_offset_pool())
                    stats.projection_route = "CPU + Vulkan FFT wide-offset rolling power";
                else if (search.long_diffuse_projection)
                    stats.projection_route = "CPU + Vulkan FFT rolling diffuse projection";
                else
                    stats.projection_route = "CPU + Vulkan FFT rolling power";
            }
        }
#if defined(DATAPUMP_MATRIX_VULKAN)
        if (host_shape && guarded_strategy) {
            // Measure the route that withdrew the batch with its CPU replay.
            rolling_projection_costs.record(*host_shape, *guarded_strategy, stats.projection.last_seconds);
        } else if (host_shape) {
            const auto elapsed = stats.projection.last_seconds;
            rolling_cpu_seconds += elapsed;
            rolling_projection_costs.record(*host_shape, detail::Strategy::cpu, elapsed);
        }
#endif
    }

    void project_long(std::uint64_t start, unsigned count, std::stop_token stop,
                      unsigned diffuse_plane = long_diffuse_nominal_plane) {
        const auto rows = std::size_t(count) * tones;
        tile.stride = count;
        tile.energy.resize(rows * projection_bins);
        if (search.spread) tile.spread.resize(tile.energy.size());
        if (long_wander) long_wander->means.resize(count);
        energy_search.parallel(rows, stop, [&](std::size_t row) {
            const auto slot = row / count;
            const auto onset = start + (row % count) * aperture_step + profile.tone_offset(slot);
            const auto values = std::span(tile.energy).subspan(row * projection_bins, projection_bins);
            long_power->row(onset, profile.cells_per_tone, std::span<float, projection_bins>(values), diffuse_plane);
        });
        // Remove stationary spectral structure from the whole candidate
        // word. At this accumulation depth even a weak constant line or
        // passband ripple can dominate an uncentered energy statistic.
        energy_search.parallel(count, stop, [&](std::size_t timing) {
            std::array<double, projection_bins> mean{};
            for (unsigned slot = 0; slot < tones; ++slot) {
                const auto* power = tile.energy.data() + (timing + slot * count) * projection_bins;
                for (unsigned bin = 0; bin < projection_bins; ++bin) mean[bin] += power[bin];
            }
            for (auto& value : mean) value /= tones;
            if (long_wander) long_wander->means[timing] = mean;
            for (unsigned slot = 0; slot < tones; ++slot) {
                const auto offset = (timing + slot * count) * projection_bins;
                const auto power = std::span(tile.energy).subspan(offset, projection_bins);
                for (unsigned bin = 0; bin < projection_bins; ++bin)
                    power[bin] = std::clamp(float(1 + power[bin] - mean[bin]), 0.f, power_cap);
                if (search.spread)
                    spread_power(power, std::span(tile.spread).subspan(offset, projection_bins), search.spread_bins,
                                 rolling_aperture(profile, search));
            }
        });
        projected_group_start = start;
        projected_group_count = count;
        projected_start_step = aperture_step;
        projected_diffuse_plane = diffuse_plane;
    }

    void collect_long_wander_rows(std::uint64_t onset, unsigned timing, std::stop_token stop) {
        auto& bank = *long_wander;
        const auto& mean = bank.means[timing];
        const auto sections = bank.geometry.sections_per_tone;
        energy_search.parallel(bank.geometry.rows(), stop, [&](std::size_t row) {
            const auto tone = row / sections;
            const auto part = row % sections;
            const auto first = bank.geometry.cell_edges[part];
            const auto length = bank.geometry.cell_edges[part + 1] - first;
            const auto weight = float(length) / profile.cells_per_tone;
            const std::span<float, projection_bins> values(bank.subrows.data() + row * projection_bins, projection_bins);
            long_power->row(onset + profile.tone_offset(tone) + std::uint64_t(first) * cell_samples, length, values);
            // Remove persistent power in the physical bin before sliding it
            // along a trajectory. Otherwise a stationary blocker could
            // manufacture a plausible moving feature after the correction.
            for (unsigned bin = 0; bin < projection_bins; ++bin)
                values[bin] = float(values[bin] - mean[bin]) * weight;
            if (bank.adaptive_subrows.empty()) return;

            // These FFT modes are separated by one physical resolution bin.
            // Whiten their sum before combining sections, so each section
            // retains the same noise variance as its single-bin projection.
            auto* adaptive = bank.adaptive_subrows.data() + row * projection_bins;
            const unsigned sides = search.wide_offset_section_bins[row];
            const float gain = 1.f / std::sqrt(2.f * sides + 1.f);
            for (unsigned bin = 0; bin < projection_bins; ++bin) {
                float sum = values[bin];
                for (unsigned side = 1; side <= sides; ++side) {
                    const auto left = (bin - 2 * side) & (projection_bins - 1);
                    const auto right = (bin + 2 * side) & (projection_bins - 1);
                    sum += values[left] + values[right];
                }
                adaptive[bin] = sum * gain;
            }
        });
    }

    void correct_long_wander(const detail::CarrierTrajectoryPath& path, std::span<float> energy,
                            std::span<float> wide, bool restrict_to_candidates = false) const {
        const auto& subrows = long_wander->subrows;
        const auto& adaptive_subrows = long_wander->adaptive_subrows;
        const auto sections = long_wander->geometry.sections_per_tone;
        // Adaptive power was already weighted in physical frequency. After
        // correction both scorers only read bins that a legal word and
        // carrier can select. A post-correction spread needs its neighbors.
        const bool restricted = restrict_to_candidates && profile.bounded_carrier_scoring() && !wide.empty() &&
            !adaptive_subrows.empty();
        const auto band = detail::carrier_correction_band(profile, path, restricted);
        for (unsigned slot = 0; slot < tones; ++slot) {
            auto* power = energy.data() + slot * projection_bins;
            auto* adaptive = adaptive_subrows.empty() || wide.empty() ? nullptr : wide.data() + slot * projection_bins;
            std::fill_n(power, projection_bins, 1.f);
            if (adaptive) std::fill_n(adaptive, projection_bins, 1.f);
            for (unsigned part = 0; part < sections; ++part) {
                const auto row = slot * sections + part;
                // The shared single-section GPU table passes an empty path
                // and applies the offsets on the device.
                const auto shift = path.offsets.empty() ? 0u : unsigned(path.offsets[row]) & (projection_bins - 1);
                detail::add_carrier_section(power, subrows.data() + row * projection_bins, shift, band);
                if (adaptive)
                    detail::add_carrier_section(adaptive, adaptive_subrows.data() + row * projection_bins, shift, band);
            }
            detail::clip_carrier_power(power, band, power_cap);
            if (wide.empty()) continue;
            if (adaptive) {
                detail::clip_carrier_power(adaptive, band, power_cap);
                continue;
            }
            spread_power(std::span(power, projection_bins), wide.subspan(slot * projection_bins, projection_bins),
                         search.spread_bins, rolling_aperture(profile, search));
        }
    }

    float wander_support_gain(bool spread) const {
        return spread && search.wide_offset_section_bins.empty() ? spread_support_gain : 1.f;
    }

    template<class Consume>
    WanderPruning score_host_wander_path(const detail::CarrierTrajectoryPath& path, int first_shift, int last_shift,
            std::span<const StartAddress> addresses, LongWanderLane& lane, const Consume& consume,
            const std::atomic<float>* incumbent = nullptr, float scale = 0.f,
            float admission = -std::numeric_limits<float>::infinity()) {
        correct_long_wander(path, lane.energy, lane.spread, profile.bounded_carrier_scoring());
        const unsigned shifts = last_shift - first_shift + 1;
        WanderPruning pruning;
        if (incumbent) {
            lane.support_upper[0].resize(shifts);
            wander_support_upper(lane.energy, profile, first_shift, scale, 1.f, lane.support_upper[0]);
            if (search.spread) {
                lane.support_upper[1].resize(shifts);
                wander_support_upper(lane.spread, profile, first_shift, scale, wander_support_gain(true),
                                     lane.support_upper[1]);
            }
            const auto threshold = incumbent->load(std::memory_order_relaxed);
            const auto below = [&](float upper) { return upper < threshold; };
            if (std::ranges::all_of(lane.support_upper[0], below) &&
                (!search.spread || std::ranges::all_of(lane.support_upper[1], below))) {
                pruning.add(addresses.size() * shifts * (search.spread ? 2 : 1), threshold, admission);
                return pruning;
            }
        }

        std::array<Hypothesis, 32> hypotheses;
        std::array<detail::Maximum, hypotheses.size()> results;
        for (const auto [row, address] : addresses) {
            // Shared CPU and Vulkan results are laid out by address, then
            // aperture, then carrier shift, including across these chunks.
            const auto score = [&](std::span<const float> values, bool spread) {
                for (unsigned offset = 0; offset < shifts; offset += hypotheses.size()) {
                    const auto size = std::min<std::size_t>(shifts - offset, hypotheses.size());
                    auto begin = std::size_t(offset);
                    auto end = begin + size;
                    if (incumbent) {
                        const auto threshold = incumbent->load(std::memory_order_relaxed);
                        const auto& upper = lane.support_upper[spread];
                        // Equality can change the winning path or carrier.
                        // Trim only strict losers, keeping interior holes in
                        // the SIMD run when the surviving shifts straddle them.
                        while (begin < end && upper[begin] < threshold) ++begin;
                        while (begin < end && upper[end - 1] < threshold) --end;
                        pruning.add(size - (end - begin), threshold, admission);
                        if (begin == end) continue;
                    }
                    const auto count = end - begin;
                    const auto run = std::span(hypotheses).first(count);
                    const auto maxima = std::span(results).first(count);
                    const int first = first_shift + int(begin);
                    for (unsigned k = 0; k < count; ++k)
                        run[k] = {0, address * tones, first + int(k), 1};
                    detail::score_cpu_shifts({values, maps, run, tones, phase_map, map_bank}, run, maxima);
                    consume(address, spread, first, maxima);
                }
            };
            score(lane.energy, false);
            if (search.spread) score(lane.spread, true);
        }
        return pruning;
    }

    void consume_wander_scores(std::span<const detail::Maximum> values, unsigned path, unsigned address,
                               bool spread, int first_shift, float scale, float cutoff,
                               std::uint64_t onset, Peak& best, OpeningFinalists* finalists = nullptr) const {
        const float gain = wander_support_gain(spread);
        for (std::size_t k = 0; k < values.size(); ++k) {
            const auto& result = values[k];
            const float support = wander_energy_support(result.score, tones, scale, gain);
            const auto z = keyed_energy_score(result, support);
            if (!(z > best.score) && !(finalists && z > cutoff)) continue;
            const Peak peak{.start = onset, .schedule = address, .word = result.word,
                .frequency = (first_shift + int(k)) * double(bin_hz), .score = z,
                .cutoff = cutoff, .spread = spread, .affine = {}, .long_wander_path = path + 1};
            if (finalists) finalists->offer(peak);
            if (z > best.score) best = peak;
        }
    }

    std::pair<Peak, std::size_t> score_shared_wander(std::uint64_t onset, std::span<const StartAddress> addresses,
            std::span<const std::shared_ptr<detail::DeviceScorer>> scorers, unsigned lanes,
            float scale, float cutoff, std::stop_token stop, std::span<const WanderShiftRange> eligible,
            OpeningFinalists* finalists) {
        namespace assign = detail::assignment;
        auto& bank = *long_wander;
        const bool forced = search.compute == Compute::gpu;
        const bool reduce = profile.bounded_carrier_scoring();
        const unsigned apertures = search.spread ? 2 : 1;
        const auto& paths = bank.geometry.paths;
        const auto path_count = eligible.empty() ? paths.size() : eligible.size();
        const auto candidate = [&](unsigned unit) {
            if (!eligible.empty()) return eligible[unit];
            const auto& path = paths[unit];
            return WanderShiftRange{unit, path.first_shift, path.last_shift};
        };
        std::vector<std::size_t> offsets(path_count + 1);
        std::size_t most_scores = 0;
        for (unsigned unit = 0; unit < path_count; ++unit) {
            const auto range = candidate(unit);
            const auto count = addresses.size() * apertures * (range.last_shift - range.first_shift + 1);
            offsets[unit + 1] = offsets[unit] + count;
            most_scores = std::max(most_scores, count);
        }
        // Wide IF can score billions of words per onset. Keep the exact
        // winner of each path, plus full scores in active tiles and audit
        // slots. A repair replaces a path's entire winner before commit.
        const auto scored_units = offsets.back();
        std::vector<detail::Maximum> results(reduce ? 0 : scored_units);
        static_assert(sizeof(Peak) <= 128 && sizeof(detail::Maximum) == 16 && sizeof(Hypothesis) == 20);
        std::vector<Peak> peaks(reduce ? path_count : 0);
        const auto path_scores = [&](std::size_t unit) {
            return std::span(results).subspan(offsets[unit], offsets[unit + 1] - offsets[unit]);
        };
        const auto consume_path = [&](unsigned unit, std::span<const detail::Maximum> values, Peak& best,
                                      OpeningFinalists* openings = nullptr) {
            const auto range = candidate(unit);
            const unsigned shifts = range.last_shift - range.first_shift + 1;
            for (const auto [row, address] : addresses)
                for (unsigned aperture = 0; aperture < apertures; ++aperture) {
                    consume_wander_scores(values.first(shifts), range.path, address, aperture != 0,
                        range.first_shift, scale, cutoff, onset, best, openings);
                    values = values.subspan(shifts);
                }
        };
        const auto host_scores = [&](unsigned unit, LongWanderLane& lane, std::span<detail::Maximum> output) {
            const auto range = candidate(unit);
            score_host_wander_path(paths[range.path], range.first_shift, range.last_shift, addresses, lane,
                [&](unsigned, bool, int, std::span<const detail::Maximum> values) {
                    std::ranges::copy(values, output.begin());
                    output = output.subspan(values.size());
                });
        };
        const auto host_path = [&](unsigned unit, LongWanderLane& lane) {
            if (!reduce) {
                host_scores(unit, lane, path_scores(unit));
                return;
            }
            const auto range = candidate(unit);
            Peak best;
            score_host_wander_path(paths[range.path], range.first_shift, range.last_shift, addresses, lane,
                [&](unsigned address, bool spread, int first_shift, std::span<const detail::Maximum> values) {
                    consume_wander_scores(values, range.path, address, spread, first_shift, scale, cutoff, onset, best);
                });
            peaks[unit] = best;
        };
        // With one section per tone, correction is just a circular shift of
        // the same clipped power row. Spread smoothing commutes with that
        // shift, so both rows can stay on the device for this entire onset.
        const auto row_stride = std::size_t(tones) * projection_bins;
        std::vector<float> shared_rows;
        std::shared_ptr<const detail::RollingPowerStamp> shared_power;
        if (!bank.bin_offsets.empty()) {
            shared_rows.resize(apertures * row_stride);
            auto rows = std::span(shared_rows);
            correct_long_wander({}, rows.first(row_stride), rows.subspan(row_stride));
            shared_power = std::make_shared<detail::RollingPowerStamp>();
        }
        // Keep dense fallback staging within the same 8 MiB per adapter.
        // A shared-row claim carries only hypotheses and reuses all rows.
        constexpr unsigned dense_paths = 8;
        constexpr unsigned shared_paths = 64;
        constexpr unsigned audit_slots = 8;
        const auto audit_scores = forced && reduce ? 0 : audit_slots * most_scores;
        std::vector<detail::Maximum> audit(audit_scores);
        std::vector<detail::Maximum> audited_output(reduce ? audit_scores : 0);
        std::array<std::array<unsigned, audit_slots>, assign::device_limit> audit_units;
        for (auto& slots : audit_units) slots.fill(std::numeric_limits<unsigned>::max());
        decltype(assign::Job::retain_audit) retain_audit;
        if (reduce && !forced) retain_audit = [&](unsigned adapter, std::uint32_t unit, std::uint32_t slot) noexcept {
            audit_units[adapter][slot] = unit;
        };
        std::array<detail::DeviceScore, assign::device_limit> receipts;
        // Round callbacks borrow the scratch of their active pool lane.
        static thread_local unsigned lane_index = 0;
        float difference = 0.f;
        const assign::Job job{
            .kind = assign::Kind::energy,
            .units = static_cast<unsigned>(path_count),
            .host = !forced,
            .devices = (1u << scorers.size()) - 1u,
            .score = [&](std::uint32_t unit) { host_path(unit, long_wander_lane(lane_index)); },
            .session = [&](unsigned adapter, const assign::Claim& claim, std::string& error) {
                return scorers[adapter]->energy_session(forced, [&](detail::DeviceScorer& device) {
                    auto& tile = bank.devices[adapter];
                    std::vector<detail::Maximum> tile_output;
                    const auto score_range = [&](assign::Units range, bool shared) {
                        if (!shared) {
                            tile.rows.reserve(dense_paths * apertures * row_stride);
                            tile.rows.resize(std::size_t(range.count) * apertures * row_stride);
                        }
                        const auto output_size = offsets[range.first + range.count] - offsets[range.first];
                        std::span<detail::Maximum> output;
                        if (reduce) {
                            if (tile_output.empty()) tile_output.reserve(
                                std::min<std::size_t>(path_count, shared ? shared_paths : dense_paths) * most_scores);
                            tile_output.resize(output_size);
                            output = tile_output;
                        } else output = std::span(results).subspan(offsets[range.first], output_size);
                        tile.hypotheses.clear();
                        tile.hypotheses.reserve(output.size());
                        for (unsigned i = 0; i < range.count; ++i) {
                            const auto item = candidate(range.first + i);
                            const auto& path = paths[item.path];
                            const auto first_row = shared ? 0u : i * apertures * tones;
                            if (!shared) {
                                auto rows = std::span(tile.rows).subspan(std::size_t(i) * apertures * row_stride,
                                                                        apertures * row_stride);
                                correct_long_wander(path, rows.first(row_stride), rows.subspan(row_stride));
                            }
                            const auto path_offset = shared ? item.path * tones : 0u;
                            for (const auto [row, address] : addresses)
                                for (unsigned aperture = 0; aperture < apertures; ++aperture)
                                    for (int shift = item.first_shift; shift <= item.last_shift; ++shift)
                                        tile.hypotheses.push_back({
                                            first_row + aperture * tones, address * tones, shift, 1, path_offset});
                        }
                        const detail::ScoreBatch batch{
                            shared ? std::span<const float>(shared_rows) : std::span<const float>(tile.rows),
                            maps, tile.hypotheses, tones, phase_map, map_bank,
                            shared ? std::span<const std::uint32_t>(bank.bin_offsets) : std::span<const std::uint32_t>{},
                            shared ? shared_power : nullptr};
                        detail::DeviceScore receipt;
                        if (!device.score(batch, output, receipt, error)) return false;
                        auto& total = receipts[adapter];
                        total.row_bytes += receipt.row_bytes;
                        total.map_bytes += receipt.map_bytes;
                        total.result_bytes += receipt.result_bytes;
                        total.upload_seconds += receipt.upload_seconds;
                        total.command_seconds += receipt.command_seconds;
                        total.readback_seconds += receipt.readback_seconds;
                        total.refine_seconds += receipt.refine_seconds;
                        // Resolve near-admission cases with the CPU's word moments.
                        const auto confirmation_started = Clock::now();
                        for (std::size_t i = 0; i < output.size(); ++i) {
                            const auto& hypothesis = tile.hypotheses[i];
                            const bool spread = (hypothesis.first_row / tones) % apertures != 0;
                            if (long_energy_cpu_confirmation(output[i], spread, cutoff))
                                output[i] = detail::score_cpu(batch, hypothesis);
                        }
                        if (reduce) {
                            const auto unit_output = [&](unsigned unit) {
                                return output.subspan(offsets[unit] - offsets[range.first], offsets[unit + 1] - offsets[unit]);
                            };
                            for (unsigned unit = range.first; unit < range.first + range.count; ++unit) {
                                Peak best;
                                consume_path(unit, unit_output(unit), best);
                                peaks[unit] = best;
                            }
                            for (unsigned slot = 0; slot < audit_slots; ++slot) {
                                const auto unit = audit_units[adapter][slot];
                                if (unit >= range.first && unit - range.first < range.count)
                                    std::ranges::copy(unit_output(unit), audited_output.data() + slot * most_scores);
                            }
                        }
                        total.refine_seconds += seconds(confirmation_started);
                        return true;
                    };
                    bool shared = bool(shared_power);
                    for (auto range = claim(shared ? shared_paths : dense_paths); range.count;
                         range = claim(shared ? shared_paths : dense_paths)) {
                        if (shared && score_range(range, true)) continue;
                        shared = false;
                        // A device that cannot admit the shared table still
                        // has the original exact, bounded dense route.
                        for (unsigned first = range.first, end = first + range.count; first < end;) {
                            const auto count = std::min(dense_paths, end - first);
                            if (!score_range({first, count}, false)) return false;
                            first += count;
                        }
                    }
                    return true;
                });
            },
            .audit_slots = audit_slots,
            .retain_audit = std::move(retain_audit),
            .reference = [&](std::uint32_t unit, std::uint32_t slot) {
                host_scores(unit, long_wander_lane(lane_index), std::span(audit).subspan(slot * most_scores,
                    offsets[unit + 1] - offsets[unit]));
            },
            .agrees = [&](std::uint32_t unit, std::uint32_t slot) {
                const auto actual = reduce ? std::span(audited_output).subspan(slot * most_scores,
                    offsets[unit + 1] - offsets[unit]) : path_scores(unit);
                const auto expected = std::span(audit).subspan(slot * most_scores, actual.size());
                float worst = 0.f;
                for (std::size_t i = 0; i < actual.size(); ++i)
                    worst = std::max(worst, energy_comparison_difference(expected[i], actual[i]));
                difference = std::max(difference, worst);
                return worst <= energy_dispatch_guard;
            },
        };
        // In a certified menu the work per retained path follows the width
        // of its surviving carrier range. Bucket that width so neighboring
        // onsets can reuse timings as the number of retained paths changes.
        const auto unit_width = path_count * addresses.size() * apertures;
        const auto measured_shifts = eligible.empty() ? static_cast<unsigned>(path_count) :
            std::bit_ceil(static_cast<unsigned>((scored_units + unit_width - 1) / unit_width));
        auto& knowledge = bank.ledger.find({tones, profile.cells_per_tone, 0,
            static_cast<unsigned>(addresses.size()), measured_shifts, apertures});
        assign::Round round(bank.ledger, knowledge, std::span(&job, 1), lanes,
                            static_cast<unsigned>(scorers.size()), stop);
        energy_search.parallel_admitted(round.lanes(), stop, [&](std::size_t lane) {
            lane_index = static_cast<unsigned>(lane);
            round.lane(lane);
        });
        double repair_seconds = 0.;
        const auto report = round.finish([&](const assign::Report& scored) {
            if (scored.jobs[0].failed)
                throw Error("Matrix Vulkan carrier trajectory scoring failed: " + scored.jobs[0].error);
            if (scored.repair.empty()) return 0.;
            const auto started = Clock::now();
            const auto helpers = static_cast<unsigned>(std::min<std::size_t>(lanes, scored.repair.size()));
            std::atomic<std::size_t> next{0};
            energy_search.parallel_admitted(helpers, stop, [&](std::size_t index) {
                auto& lane = long_wander_lane(index);
                while (!stop.stop_requested()) {
                    const auto item = next.fetch_add(1, std::memory_order_relaxed);
                    if (item >= scored.repair.size()) break;
                    host_path(scored.repair[item].second, lane);
                }
            });
            repair_seconds = seconds(started);
            return repair_seconds;
        });
        record_scoring_contention(stats.scoring_contention, report);
        stats.scoring_audits += report.audited;
        stats.scoring_audit_failures += report.disagreed;
        stats.scoring_audit_energy_difference = std::max(stats.scoring_audit_energy_difference, difference);
        const auto& work = report.jobs[0];
        std::size_t device_units = 0, busiest_units = 0;
        for (unsigned adapter = 0; adapter < scorers.size(); ++adapter) {
            const auto& health = bank.ledger.health[adapter][std::size_t(assign::Kind::energy)];
            if (!health.status.empty()) stats.device_status = health.status;
            const auto& device_work = work.device[adapter];
            const auto& receipt = receipts[adapter];
            stats.gpu_map_bytes_total += receipt.map_bytes;
            if (!health.usable || device_work.ranges.empty()) continue;
            std::size_t completed = 0;
            for (const auto range : device_work.ranges)
                completed += offsets[range.first + range.count] - offsets[range.first];
            device_units += completed;
            add_work(stats.gpu, completed, device_work.seconds);
            add_work(stats.long_wander_vulkan, completed, device_work.seconds);
            if (const auto uuid = scorers[adapter]->uuid())
                record_adapter(*uuid, scorers[adapter]->name(), &AdapterWork::energy, completed, device_work.seconds);
            if (completed <= busiest_units) continue;
            busiest_units = completed;
            stats.device = scorers[adapter]->name();
            stats.device_uuid = scorers[adapter]->uuid();
            stats.device_pci_address = scorers[adapter]->pci_address();
            stats.row_bytes = receipt.row_bytes;
            stats.map_bytes = receipt.map_bytes;
            stats.result_bytes = receipt.result_bytes;
            stats.upload_seconds = receipt.upload_seconds;
            stats.command_seconds = receipt.command_seconds;
            stats.readback_seconds = receipt.readback_seconds;
            stats.refine_seconds = receipt.refine_seconds;
        }
        const auto host_units = scored_units - device_units;
        const auto host_seconds = (work.host_lane_seconds + work.audit_lane_seconds) / report.lanes + repair_seconds;
        if (host_units || host_seconds > 0.) add_work(stats.cpu, host_units, host_seconds);
        if (device_units && host_units) add_work(stats.scoring_overlap, scored_units, report.seconds);
        if (device_units && (host_units || stats.route != "GPU")) stats.route = "CPU + GPU";
        if (host_units && stats.route == "GPU") stats.route = "CPU + GPU";

        Peak best;
        if (reduce) {
            for (const auto& peak : peaks) {
                if (finalists) finalists->offer(peak);
                if (peak.score > best.score || (peak.score == best.score && peak.long_wander_path < best.long_wander_path))
                    best = peak;
            }
        } else {
            for (unsigned unit = 0; unit < path_count; ++unit) consume_path(unit, path_scores(unit), best, finalists);
        }
        return {best, scored_units};
    }

    std::pair<Peak, WanderPruning> score_direct_wander(std::uint64_t onset, std::span<const StartAddress> addresses,
            unsigned lanes, float scale, float cutoff, std::stop_token stop, OpeningFinalists* finalists) {
        auto& bank = *long_wander;
        const auto& paths = bank.geometry.paths;
        // The largest carrier menus may prove absence at their real cutoff.
        // Candidates at or above it still use the exact scorer and tie order.
        const bool certify_admission = profile.bounded_carrier_scoring() || profile.daily_carrier_model();
        const float admission = certify_admission ? cutoff : -std::numeric_limits<float>::infinity();
        std::atomic<float> incumbent{admission};
        const auto* bound = profile.wide_offset_pool() ? &incumbent : nullptr;
        const auto score_path = [&](std::size_t path, LongWanderLane& lane, OpeningFinalists* local) {
            const auto& trajectory = paths[path];
            lane.pruning.merge(score_host_wander_path(trajectory, trajectory.first_shift, trajectory.last_shift,
                addresses, lane,
                [&](unsigned address, bool spread, int first_shift, std::span<const detail::Maximum> values) {
                    const auto previous = local ? local->peaks.back().score : lane.peak.score;
                    consume_wander_scores(values, static_cast<unsigned>(path), address, spread,
                        first_shift, scale, cutoff, onset, lane.peak, local);
                    if (!bound) return;
                    // The third retained nominee, rather than an unverified
                    // winner, bounds which other hypotheses can be discarded.
                    const auto retained = local ? local->peaks.back().score : lane.peak.score;
                    if (retained <= previous) return;
                    auto best = incumbent.load(std::memory_order_relaxed);
                    while (retained > best && !incumbent.compare_exchange_weak(best, retained,
                                                                              std::memory_order_relaxed)) {}
                }, bound, scale, admission));
        };
        if (lanes == 1) {
            auto& lane = long_wander_lane(0);
            OpeningFinalists local;
            lane.peak = {};
            lane.pruning = {};
            for (std::size_t path = 0; path < paths.size(); ++path) {
                execution::checkpoint();
                if (stop.stop_requested()) break;
                score_path(path, lane, finalists ? &local : nullptr);
            }
            if (stop.stop_requested()) throw DspCancelled("Matrix scoring was cancelled.");
            if (finalists) for (const auto& peak : local.peaks) finalists->offer(peak);
            return {lane.peak, lane.pruning};
        }

        // Paths admit different numbers of carrier centers. Claim a path
        // when a lane finishes rather than pinning an equal path count to it.
        std::atomic<std::size_t> next{0};
        std::mutex finalists_lock;
        energy_search.parallel_admitted(lanes, stop, [&](std::size_t index) {
            auto& lane = bank.lanes[index];
            OpeningFinalists local;
            lane.peak = {};
            lane.pruning = {};
            auto path = next.fetch_add(1, std::memory_order_relaxed);
            if (path >= paths.size()) return;
            long_wander_lane(index);
            while (path < paths.size() && !stop.stop_requested()) {
                score_path(path, lane, finalists ? &local : nullptr);
                path = next.fetch_add(1, std::memory_order_relaxed);
            }
            if (finalists && ratio(local.peaks.front()) > 1.f) {
                std::lock_guard lock(finalists_lock);
                for (const auto& peak : local.peaks) finalists->offer(peak);
            }
        });
        Peak best;
        WanderPruning pruning;
        for (const auto& lane : std::span(bank.lanes).first(lanes)) {
            pruning.merge(lane.pruning);
            // Each lane visits its paths in order. Merge equal maxima by
            // path number to preserve the public order across lanes as well.
            if (lane.peak.score > best.score || (lane.peak.score == best.score &&
                lane.peak.long_wander_path < best.long_wander_path))
                best = lane.peak;
        }
        return {best, pruning};
    }

    bool certify_quiet_wander(unsigned lanes, float scale, float cutoff, std::stop_token stop) {
        const auto& paths = long_wander->geometry.paths;
        std::atomic<std::size_t> next{0};
        std::atomic<bool> unresolved{false};
        energy_search.parallel_admitted(lanes, stop, [&](std::size_t index) {
            auto& lane = long_wander_lane(static_cast<unsigned>(index));
            while (!stop.stop_requested() && !unresolved.load(std::memory_order_relaxed)) {
                const auto at = next.fetch_add(1, std::memory_order_relaxed);
                if (at >= paths.size()) break;
                const auto& path = paths[at];
                correct_long_wander(path, lane.energy, lane.spread);
                const auto below = [&](std::span<const float> values, float gain) {
                    auto& upper = lane.support_upper[0];
                    upper.resize(path.last_shift - path.first_shift + 1);
                    wander_support_upper(values, profile, path.first_shift, scale, gain, upper);
                    return std::ranges::all_of(upper, [cutoff](float score) { return score < cutoff; });
                };
                if (!below(lane.energy, 1.f) || (search.spread && !below(lane.spread, wander_support_gain(true))))
                    unresolved.store(true, std::memory_order_relaxed);
            }
        });
        if (stop.stop_requested()) throw DspCancelled("Matrix scoring was cancelled.");
        return !unresolved.load(std::memory_order_relaxed);
    }

    std::size_t narrow_wander_carriers(unsigned lanes, float scale, float cutoff, std::stop_token stop) {
        auto& bank = *long_wander;
        const auto& paths = bank.geometry.paths;
        bank.eligible.resize(paths.size());
        const bool grouped = paths.size() / detail::carrier_correction_group >= lanes &&
            detail::group_carrier_corrections(profile, search, paths.size(), bank.geometry.rows());
        const auto group = grouped ? detail::carrier_correction_group : 1u;
        const auto path_stride = std::size_t(tones) * projection_bins;
        const auto plane_size = group * path_stride;
        std::atomic<unsigned> next{0};
        energy_search.parallel_admitted(lanes, stop, [&](std::size_t index) {
            auto& lane = long_wander_lane(static_cast<unsigned>(index));
            const auto find_eligible = [&](unsigned at, std::span<const float> energy, std::span<const float> spread) {
                const auto& path = paths[at];
                WanderShiftRange keep{at, path.last_shift + 1, path.first_shift - 1};
                const auto include = [&](std::span<const float> values, float gain) {
                    auto& upper = lane.support_upper[0];
                    upper.resize(path.last_shift - path.first_shift + 1);
                    wander_support_upper(values, profile, path.first_shift, scale, gain, upper);
                    const auto unresolved = [cutoff](float score) { return !(score < cutoff); };
                    const auto first = std::ranges::find_if(upper, unresolved);
                    if (first == upper.end()) return;
                    const auto last = std::find_if(upper.rbegin(), upper.rend(), unresolved).base() - 1;
                    // Keep the contiguous union over both apertures so
                    // surviving shifts can still share the SIMD scorer.
                    keep.first_shift = std::min(keep.first_shift, path.first_shift + int(first - upper.begin()));
                    keep.last_shift = std::max(keep.last_shift, path.first_shift + int(last - upper.begin()));
                };
                include(energy, 1.f);
                if (search.spread) include(spread, wander_support_gain(true));
                bank.eligible[at] = keep;
            };
            while (!stop.stop_requested()) {
                const auto at = next.fetch_add(group, std::memory_order_relaxed);
                if (at >= paths.size()) break;
                if (!grouped) {
                    correct_long_wander(paths[at], lane.energy, lane.spread, true);
                    find_eligible(at, lane.energy, lane.spread);
                    continue;
                }
                if (!lane.grouped_power)
                    lane.grouped_power = std::make_unique_for_overwrite<float[]>(2 * plane_size);
                const auto count = std::min<std::size_t>(group, paths.size() - at);
                const auto batch = std::span(paths).subspan(at, count);
                const std::span<float> energy(lane.grouped_power.get(), count * path_stride);
                const std::span<float> spread(lane.grouped_power.get() + plane_size, count * path_stride);
                const auto correct = [&](const auto path_batch) {
                    detail::correct_adaptive_carrier_group(profile, bank.geometry.sections_per_tone, path_batch,
                        bank.subrows, bank.adaptive_subrows, energy, spread, power_cap);
                };
                if (count == detail::carrier_correction_group)
                    correct(batch.first<detail::carrier_correction_group>());
                else
                    correct(batch);
                for (unsigned path = 0; path < count; ++path) {
                    const auto offset = path * path_stride;
                    find_eligible(at + path, energy.subspan(offset, path_stride), spread.subspan(offset, path_stride));
                }
            }
        });
        if (stop.stop_requested()) throw DspCancelled("Matrix scoring was cancelled.");
        if (grouped) stats.long_wander_grouped_paths += paths.size();
        std::erase_if(bank.eligible, [](const auto& range) { return range.first_shift > range.last_shift; });
        std::size_t retained = 0;
        for (const auto& range : bank.eligible) retained += range.last_shift - range.first_shift + 1;
        return bank.centers - retained;
    }

    Peak score_long_wander(std::uint64_t start, unsigned count, std::span<const StartAddress> pairs,
                           float stationary_cutoff, std::stop_token stop, OpeningFinalists* finalists) {
        auto& bank = *long_wander;
        const float cutoff = detail::carrier_trajectory_cutoff(stationary_cutoff, bank.geometry.paths.size());
        const float scale = std::sqrt(float(profile.cells_per_tone) / float(tones));
        std::size_t units = 0, direct_covered = 0;
        double host_seconds = 0.;
        WanderPruning pruning;
        Peak best;
        const auto started = Clock::now();
        const auto lanes = std::min<unsigned>(static_cast<unsigned>(bank.lanes.size()),
                                               energy_search.available_coordinators());
        const auto devices = search.compute != Compute::cpu && (lanes > 1 || search.compute == Compute::gpu)
            ? energy_search.scorers() : std::span<const std::shared_ptr<detail::DeviceScorer>>{};
        const auto scorers = devices.first(std::min<std::size_t>(devices.size(), lanes));
        const bool narrow_mixed = search.compute == Compute::automatic && profile.bounded_carrier_scoring();
        const bool try_quiet_proof = search.compute == Compute::automatic && profile.daily_carrier_model();
        for (unsigned timing = 0; timing < count; ++timing) {
            const auto addresses = std::ranges::equal_range(pairs, timing, {}, &StartAddress::row);
            if (addresses.empty()) continue;
            const auto onset = start + std::uint64_t(timing) * aperture_step;
            const auto stage_started = Clock::now();
            collect_long_wander_rows(onset, timing, stop);
            const auto covered = bank.centers * addresses.size() * (search.spread ? 2 : 1);
            if (!scorers.empty()) {
                std::span<const WanderShiftRange> eligible;
                if (narrow_mixed) {
                    const auto excluded = narrow_wander_carriers(lanes, scale, cutoff, stop) *
                        addresses.size() * (search.spread ? 2 : 1);
                    host_seconds += seconds(stage_started);
                    pruning.below_admission += excluded;
                    direct_covered += excluded;
                    if (bank.eligible.empty()) continue;
                    eligible = bank.eligible;
                } else if (try_quiet_proof) {
                    // Preserve the quiet shortcut on the narrower daily
                    // profiles, including early exit on ambiguous evidence.
                    const bool quiet = certify_quiet_wander(lanes, scale, cutoff, stop);
                    host_seconds += seconds(stage_started);
                    if (quiet) {
                        pruning.below_admission += covered;
                        direct_covered += covered;
                        continue;
                    }
                }
                const auto [peak, scored] = score_shared_wander(onset, addresses, scorers, lanes, scale, cutoff, stop,
                                                               eligible, finalists);
                units += scored;
                if (peak.score > best.score) best = peak;
                continue;
            }
            const auto [peak, proved] = score_direct_wander(onset, addresses, lanes, scale, cutoff, stop, finalists);
            pruning.merge(proved);
            direct_covered += covered;
            host_seconds += seconds(stage_started);
            if (peak.score > best.score) best = peak;
        }
        stats.long_wander_support_pruned += pruning.below_incumbent;
        stats.long_wander_admission_certified += pruning.below_admission;
        best.carrier_score_bounded = pruning.below_admission && ratio(best) <= 1.f;
        const auto direct_host = direct_covered - pruning.total();
        units += direct_host;
        if (units || direct_covered) {
            const auto elapsed = seconds(started);
            if (host_seconds > 0.) add_work(stats.cpu, direct_host, host_seconds);
            add_work(stats.long_wander, units, elapsed);
            stats.long_wander_peak_group_seconds = std::max(stats.long_wander_peak_group_seconds, elapsed);
        }
        return best;
    }

    Peak score_carrier_restart(std::uint64_t start, unsigned count, std::span<const StartAddress> pairs,
                               float stationary_cutoff, std::stop_token stop) {
        const auto started = Clock::now();
        const auto spread_bins = *search.carrier_restart_bins;
        const auto centers = unsigned(1 + 2 * shift_count);
        const auto planes = spread_bins ? 2u : 1u;
        const auto cutoff = detail::carrier_restart_cutoff(stationary_cutoff, tones, centers, planes);
        const auto scale = std::sqrt(float(profile.cells_per_tone) / float(tones));
        const auto row_width = std::size_t(tones) * projection_bins;
        std::vector<float> raw(row_width), smooth(spread_bins ? row_width : 0);
        std::size_t work = 0;
        Peak best;
        for (unsigned timing = 0; timing < count; ++timing) {
            if (stop.stop_requested()) throw DspCancelled("Matrix carrier restart search was cancelled.");
            const auto addresses = std::ranges::equal_range(pairs, timing, {}, &StartAddress::row);
            if (addresses.empty()) continue;
            for (unsigned tone = 0; tone < tones; ++tone) {
                const auto row = std::span(tile.energy).subspan((timing + tone * tile.stride) * projection_bins,
                                                               projection_bins);
                std::ranges::copy(row, raw.begin() + tone * projection_bins);
                if (spread_bins) spread_power(row, std::span(smooth).subspan(tone * projection_bins, projection_bins),
                                              spread_bins, SpreadAperture::flat);
            }
            for (unsigned plane = 0; plane < planes; ++plane) {
                const auto& power = plane ? smooth : raw;
                const auto gain = plane ? std::sqrt(2.f * spread_bins + 1.f) : 1.f;
                const auto minimum = float(tones) + cutoff * wide_energy_support_cutoff / (energy_reference * scale * gain);
                if (restart_below_admission(power, profile, shift_count, minimum)) {
                    ++stats.carrier_restart_quiet_bounds;
                    continue;
                }
                std::vector<Peak> peaks(addresses.size());
                energy_search.parallel(peaks.size(), stop, [&](std::size_t index) {
                    const auto address = addresses[index].address;
                    const auto maps_for_address = std::span(maps).subspan(std::size_t(address) * tones * words,
                                                                         std::size_t(tones) * words);
                    const auto nominees = detail::nominate_carrier_restarts(power, maps_for_address, tones,
                                                                           -shift_count, shift_count, minimum, stop);
                    if (nominees.empty()) return;
                    std::vector<std::uint32_t> offsets(tones);
                    auto& peak = peaks[index];
                    for (const auto& candidate : nominees) {
                        // Confirm every competing keyed word at the same
                        // split and center pair as the nominated word.
                        const auto bins = std::span(offsets);
                        std::ranges::fill(bins.first(candidate.split), std::uint32_t(candidate.before_shift));
                        std::ranges::fill(bins.subspan(candidate.split), std::uint32_t(candidate.after_shift));
                        const auto result = detail::score_cpu({.rows = power, .positions = maps_for_address,
                            .hypotheses = {}, .tone_count = tones, .map_bank = {}, .bin_offsets = bins}, {0, 0, 0});
                        const auto z = keyed_energy_score(result, wander_energy_support(result.score, tones, scale, gain));
                        if (result.word == candidate.word && z > peak.score)
                            peak = Peak{.start = start + std::uint64_t(timing) * aperture_step, .schedule = address,
                                .word = result.word, .frequency = candidate.before_shift * double(bin_hz),
                                .score = z, .cutoff = cutoff, .spread = plane != 0, .affine = {},
                                .restart_tone = candidate.split, .restart_shift = candidate.after_shift};
                    }
                });
                work += addresses.size() * centers;
                for (const auto& peak : peaks)
                    if (peak.score > best.score) best = peak;
            }
        }
        if (work) {
            const auto elapsed = seconds(started);
            add_work(stats.cpu, work, elapsed);
            add_work(stats.carrier_restart, work, elapsed);
            host_scoring_seconds += elapsed;
        }
        if (std::isfinite(best.score) && (!stats.carrier_restart_maximum || best.score > *stats.carrier_restart_maximum)) {
            stats.carrier_restart_maximum = best.score;
            stats.carrier_restart_maximum_cutoff = cutoff;
        }
        return best.score > cutoff ? best : Peak{};
    }

    bool verify_openings() const {
        return !aligned && profile.address_mode == AddressMode::utc && !profile.sub9() &&
            !profile.guarded_hops() && !search.fine_phase_search && !search.helper_assistance;
    }

    bool verify_coherent_openings() const {
        // Clock trials use disjoint nominal apertures for this test. Do not
        // apply that approximation if a word can slip over 1/16 of a cell.
        return profile.cells_per_tone == 1 && search.clock_trial_ppm * 1.e-6 * tones <= 1. / 16;
    }

    double opening_cutoff(const Peak& peak) const {
        const auto rate = profile.iq_rate_hz();
        // Preserve the design's per-word allowance as well as an expected
        // one admission per day under the independent-placement model.
        constexpr double minimum_words = 10000.;
        const double samples = std::max(86400. * rate, minimum_words * acquisition_support());
        const double starts = std::ceil(samples / aperture_step) + 2. * track_steps + 3.;
        const auto clock_guard = std::chrono::nanoseconds(utc_search_radius).count();
        const auto padded_ns = 2. * (clock_guard + double(aperture_step) * profile.iq_sample_period_ns());
        const auto continuations = 1. + std::ceil(padded_ns / key_quantum.count());
        const auto openings = profile.utc_uniform_calendar() ? 0. :
            1. + std::ceil(padded_ns / std::chrono::nanoseconds(utc_data_start_period).count());
        const auto centers = 1. + 2. * shift_count;
        double geometries = centers * (search.spread ? 2. : 1.);
        if (peak.window) {
            geometries = centers * std::bit_width(tones - 1);
        } else if (peak.long_wander_path) {
            geometries = long_wander->centers * (search.spread ? 2. : 1.);
        } else if (peak.restart_tone) {
            geometries = (tones - 1.) * centers * (centers - 1.) * (*search.carrier_restart_bins ? 2. : 1.);
        } else if (search.long_diffuse_translations) {
            geometries *= detail::LongDiffuse::translated_planes;
        }
        const auto families = 1u + unsigned(bool(long_wander)) + unsigned(bool(search.carrier_restart_bins)) +
            unsigned(verify_coherent_openings()) + unsigned(bool(covariance));
        const auto affine = (search.clock_trial_ppm ? 3u : 1u) * (search.drift_trial_hz_per_second ? 3u : 1u);
        const auto addresses = profile.address_mode == AddressMode::utc ? continuations + openings : search.ordinal_count;
        return std::log(starts * addresses * words * geometries * families * affine);
    }

    // Two unequal constant-envelope transmitters produce a smooth beat in
    // |y|^2. Ignore flat envelopes, broadband fluctuations and large steps.
    // These bounds only gate the extra search, never the ordinary detectors.
    static double beat_power(std::span<const Sample> cell) {
        double sum = 0, squares = 0, differences = 0;
        double previous = std::norm(cell.front());
        for (auto sample : cell) {
            const double power = std::norm(sample);
            sum += power;
            squares += power * power;
            differences += (power - previous) * (power - previous);
            previous = power;
        }
        const auto mean = sum / cell_samples;
        const auto variation = squares - sum * mean;
        // Require positive short-range correlation (roughly above 1/2).
        // A resampled frequency step can contribute a burst of fast ripple
        // even when there is a clear beat over the rest of the cell.
        return variation > .00025 * sum * mean && variation < .15 * sum * mean &&
               differences < variation ? mean : 0.;
    }

    // For y = A + s, the component y (|y|^2 - mean power) contains
    // |A|^2 s and A^2 conj(s). The former preserves the weaker tone even
    // when the loud transmitter A changes frequency inside this cell.
    // The mirror and tone collisions can cost votes. Nominate at most one
    // concentrated bin per cell, without consulting any keyed schedule.
    std::optional<unsigned> beat_position(std::span<const Sample> cell, std::stop_token stop) const {
        const auto mean = beat_power(cell);
        if (!mean) return {};
        std::array<Sample, cell_samples> residual;
        double energy = 0;
        const auto scale = 1. / std::sqrt(mean);
        for (unsigned i = 0; i < cell_samples; ++i) {
            residual[i] = Sample(std::complex<double>(cell[i]) * ((std::norm(cell[i]) / mean - 1.) * scale));
            energy += std::norm(residual[i]);
        }
        fft(residual, false, fft_plan, stop);
        double best = .18 * cell_samples * energy;
        std::optional<unsigned> position;
        for (unsigned p = 0; p < profile.position_count(); ++p) {
            const auto bin = unsigned(profile.position_begin()) + p;
            const auto power = std::norm(residual[fft_bin(bin) / 2]);
            if (power > best) {
                best = power;
                position = bin;
            }
        }
        return position;
    }

    Peak recover_overlap(std::uint64_t start, unsigned count, const Peak& primary, std::stop_token stop) {
        Peak best;
        if (profile.address_mode != AddressMode::utc || profile.waveform != Waveform::fast_62 ||
            profile.guarded_hops() || profile.cells_per_tone != 1 || tones != symbols || shift_count > 1 ||
            fixed_timing || search.fine_phase_search || search.helper_assistance ||
            search.energy_cutoff != energy_reference || search.acquisition_energy_cutoff ||
            search.coherent_cutoff != Search{}.coherent_cutoff) return best;

        // Screen out ordinary noise and isolated FSK before any extra FFT.
        // Probe the whole word if necessary. A few fixed probe locations
        // can all hit an interruption or a collision with the other station.
        unsigned beats = 0;
        for (unsigned t = 0; t < symbols && beats < 2; ++t)
            beats += beat_power(aperture(start + t * cell_samples, cell_samples)) > 0;
        if (beats < 2) return best;

        const auto began = Clock::now();
        const bool timing_only = ratio(primary) > 1.f;
        const auto pairs = start_addresses(start, count);
        // Allocate this search an additional 1e-4 of the ordinary opening
        // allowance, including all starts, addresses and 1024 possible words.
        const double cutoff = opening_cutoff(best) / std::log(10.) + 4.;
        const auto log_positions = std::log10(double(profile.position_count()));
        constexpr unsigned minimum = symbols / 2;
        // Successive onsets one cell apart share all but the last FFT.
        // Keep these bounded, key-independent observations local to the group.
        constexpr unsigned steps = cell_samples / timing_step;
        constexpr auto max_rows = std::max(max_starts, 2 * max_tolerant_track_steps + 1);
        std::array<std::optional<unsigned>, (symbols - 1) * steps + max_rows> cache{};
        std::size_t checked = 0;
        for (unsigned row = 0; row < count; ++row) {
            const auto onset = start + row * aperture_step;
            std::array<unsigned, symbols> slots;
            std::array<std::uint16_t, symbols> positions;
            unsigned valid = 0;
            for (unsigned t = 0; t < symbols && valid + symbols - t >= minimum; ++t) {
                auto& position = cache[row + t * steps];
                if (!position) position = beat_position(aperture(onset + t * cell_samples, cell_samples), stop)
                    .value_or(grid_positions);
                if (*position < grid_positions) {
                    slots[valid] = t;
                    positions[valid++] = static_cast<std::uint16_t>(*position);
                }
            }
            if (valid < minimum) continue;
            for (const auto& pair : pairs) {
                if (pair.row != row || (timing_only && pair.address != primary.schedule)) continue;
                if (stop.stop_requested()) throw DspCancelled("Matrix reception stopped.");
                const auto& schedule = schedules[pair.address];
                unsigned word = primary.word, hits = 0;
                if (timing_only) {
                    // An ordinary admission owns the word and address. Check
                    // only whether the residual supports fitting its timing.
                    for (unsigned i = 0; i < valid; ++i)
                        hits += schedule.tones[slots[i]].position[word] == positions[i];
                } else {
                    std::array<std::uint16_t, words> votes{};
                    const auto tally = [&](unsigned first, unsigned end) {
                        for (unsigned i = first; i < end; ++i) {
                            const auto& labels = schedule.tones[slots[i]].position;
                            for (unsigned w = 0; w < words; ++w)
                                votes[w] += labels[w] == positions[i];
                        }
                        return unsigned(std::ranges::max(votes));
                    };
                    // Even a perfect suffix cannot rescue an unrelated
                    // address without six matches in the prefix.
                    constexpr unsigned suffix = minimum - 6;
                    if (tally(0, valid - suffix) + suffix >= minimum) {
                        hits = tally(valid - suffix, valid);
                        if (hits >= minimum)
                            word = unsigned(std::ranges::find(votes, hits) - votes.begin());
                    }
                }
                ++checked;
                if (hits < minimum) continue;
                // Under independent per-tone placement the probability of
                // any h matches is at most choose(valid,h) / positions^h.
                double score = hits * log_positions;
                for (unsigned i = 0; i < hits; ++i)
                    score -= std::log10(double(valid - i) / (i + 1));
                if (float(score) > float(cutoff) && float(score) > best.score) {
                    best = Peak{onset, pair.address, word, 0, 0, float(score), float(cutoff), false, 0, {}};
                    best.keyed_placement = true;
                }
            }
        }
        const auto elapsed = seconds(began);
        add_work(stats.cpu, checked, elapsed);
        host_scoring_seconds += elapsed;
        return best;
    }

    void coherent_clock_row(const Peak& peak, unsigned slot, int shift, unsigned position,
                            std::span<Sample, projection_bins> scratch, std::stop_token stop) const {
        // Interpolating the clock would correlate the noise bins. Instead
        // rotate this entire raw cell by the clock error at the keyed bin.
        // Use elapsed time from the word origin to preserve phase across hops.
        const auto offset = std::size_t(slot) * cell_samples;
        const auto samples = aperture(peak.start + offset, cell_samples);
        const double extra = (first_bin + int(position) + .5 * shift) * peak.affine.clock_ppm * 1.e-6 / cell_samples;
        for (unsigned i = 0; i < cell_samples; ++i) {
            const double n = offset + i;
            const double t = n / sample_rate;
            scratch[i] = samples[i] * Sample(std::polar(1., -tau * (extra * n + .5 * peak.affine.drift * t * t)));
        }
        std::fill(scratch.begin() + cell_samples, scratch.end(), Sample{});
        fft(scratch, false, fft_plan, stop);
    }

    bool confirm_coherent_opening(const Peak& peak, CoherentOpeningEvidence& evidence, std::stop_token stop) {
        const auto first_row = (peak.start - projected_group_start) / projected_start_step;
        const auto shift = int(std::lround(peak.frequency / bin_hz));
        const auto& schedule = schedules[peak.schedule];
        std::array<Sample, projection_bins> scratch;
        std::array<double, grid_positions> reference;
        detail::CoherentOpeningTail tail;
        for (unsigned slot = 0; slot < tones; ++slot) {
            if (stop.stop_requested()) throw DspCancelled("Matrix coherent opening verification was cancelled.");
            const auto& tone = schedule.tones[slot];
            const auto position = tone.position[peak.word];
            const auto offset = (first_row + slot * tile.stride) * projection_bins;
            auto row = std::span(tile.complex).subspan(offset, projection_bins);
            if (peak.affine.clock_ppm) {
                coherent_clock_row(peak, slot, shift, position, scratch, stop);
                row = scratch;
            }
            unsigned count = 0;
            for (auto p = profile.position_begin(); p < profile.position_begin() + profile.position_extent(); ++p)
                if (p != position) reference[count++] = std::norm(std::complex<double>(row[fft_bin(p, shift)]));
            const auto phase = (tone.phase_quarters + ((slot & unsigned(shift) & 1u) << 1)) & 3;
            const auto keyed = row[fft_bin(position, shift)] * undo_phase[phase];
            const bool end_group = (slot + 1) % peak.window == 0 || slot + 1 == tones;
            if (!tail.add(keyed, std::span(reference).first(count), end_group)) return false;
        }
        evidence.noise = tail.negative_log_bound();
        evidence.required = opening_cutoff(peak);
        if (!(evidence.noise > evidence.required)) return false;

        // Only revisit a finalist that passed the white-noise test. Use
        // the common affine tile even for clock trials: the disjoint FFT
        // above was rotated for the selected bin and would bias the null.
        detail::CoherentPlacement placement(evidence.required, tones);
        const auto first = profile.position_begin(), step = profile.position_stride();
        auto positions = std::span(scratch).first(profile.position_count());
        for (unsigned slot = 0; slot < tones; ++slot) {
            if (stop.stop_requested()) throw DspCancelled("Matrix coherent placement verification was cancelled.");
            const auto& tone = schedule.tones[slot];
            const auto offset = (first_row + slot * tile.stride) * projection_bins;
            for (unsigned p = 0; p < positions.size(); ++p)
                positions[p] = tile.complex[offset + fft_bin(first + p * step, shift)];
            const auto selected = (tone.position[peak.word] - first) / step;
            const auto phase = (tone.phase_quarters + ((slot & unsigned(shift) & 1u) << 1)) & 3;
            const bool end_group = (slot + 1) % peak.window == 0 || slot + 1 == tones;
            if (!placement.add(positions, selected, undo_phase[phase], reference, end_group)) return false;
        }
        evidence.strong_rows = placement.strong_rows();
        evidence.concentrated_rows = placement.concentrated_rows();
        evidence.placement = placement.log_evidence();
        evidence.placement_checked = placement.requires_check(tones);
        if (!evidence.placement_checked) return true;
        ++stats.coherent_placement_checks;
        if (evidence.placement > evidence.required) return true;
        ++stats.coherent_placement_rejections;
        return false;
    }

    // Covariance can reward accidental phase agreement on the sidelobes
    // of strong unrelated FSK. Only request additional power evidence in
    // that regime. The gate is independent of the proposed keyed positions.
    bool loud_covariance_rows(const Peak& peak) const {
        const auto start_row = (peak.start - projected_group_start) / projected_start_step;
        const auto shift = int(std::lround(peak.frequency / bin_hz));
        unsigned loud = 0;
        for (unsigned tone = 0; tone < tones; ++tone) {
            const auto offset = (start_row + tone * tile.stride) * projection_bins;
            for (unsigned i = 0; i < profile.position_count(); ++i) {
                const auto bin = fft_bin(profile.position_begin() + i * profile.position_stride(), shift);
                if (std::norm(tile.complex[offset + bin]) > 32.f) {
                    if (8 * ++loud >= tones) return true;
                    break;
                }
            }
        }
        return false;
    }

    void verify_opening(Peak& peak, std::uint64_t start, unsigned count, std::stop_token stop,
                        std::optional<CoherentOpeningEvidence>* opening = nullptr) {
        if (!(ratio(peak) > 1.f)) return;
        if (peak.statistical && !loud_covariance_rows(peak)) return;
        const auto began = Clock::now();
        if (peak.window) {
            CoherentOpeningEvidence evidence;
            peak.opening_rejected = !confirm_coherent_opening(peak, evidence, stop);
            if (opening && !peak.opening_rejected) *opening = evidence;
            record(stats.coherent_opening_verification, began, 1);
            stats.coherent_opening_rejections += peak.opening_rejected;
            return;
        }
        if (long_power && projected_diffuse_plane != peak.long_diffuse_plane)
            project_long(start, count, stop, peak.long_diffuse_plane);
        const auto start_row = (peak.start - projected_group_start) / projected_start_step;
        auto* moving = peak.long_wander_path ? &long_wander_lane(0) : nullptr;
        if (moving) {
            collect_long_wander_rows(peak.start, static_cast<unsigned>(start_row), stop);
            correct_long_wander(long_wander->geometry.paths[peak.long_wander_path - 1], moving->energy, moving->spread);
        }
        const auto& evidence = moving ? (peak.spread ? moving->spread : moving->energy) :
            (peak.spread && !peak.restart_tone ? tile.spread : tile.energy);
        const auto shift = search.long_diffuse_translations ? 0 : int(std::lround(peak.frequency / bin_hz));
        const auto& schedule = schedules[peak.schedule];
        const auto first = profile.position_begin();
        const auto positions = profile.position_count();
        const auto step = profile.position_stride();
        detail::KeyedPlacementTail tail;
        std::array<float, grid_positions> marks;
        for (unsigned tone = 0; tone < tones; ++tone) {
            if (stop.stop_requested()) throw DspCancelled("Matrix opening verification was cancelled.");
            const auto offset = std::size_t(moving ? tone : start_row + tone * tile.stride) * projection_bins;
            auto row = std::span(evidence).subspan(offset, projection_bins);
            std::array<float, projection_bins> restart_spread;
            if (peak.restart_tone && peak.spread) {
                spread_power(row, restart_spread, *search.carrier_restart_bins, SpreadAperture::flat);
                row = restart_spread;
            }
            const auto carrier = peak.restart_tone && tone >= peak.restart_tone ? peak.restart_shift : shift;
            for (unsigned i = 0; i < positions; ++i)
                marks[i] = row[fft_bin(first + step * i, carrier)] / power_cap;
            const auto placed = schedule.tones[tone].position[peak.word];
            if (!tail.add(std::span(marks).first(positions), unsigned((placed - first) / step))) break;
        }
        peak.opening_rejected = !(tail.negative_log_bound() > opening_cutoff(peak));
        record(stats.opening_verification, began, 1);
        stats.opening_rejections += peak.opening_rejected;
    }

    void verify_opening_finalists(Peak& best, const OpeningFinalists& finalists,
                                  std::uint64_t start, unsigned count, std::stop_token stop,
                                  std::optional<CoherentOpeningEvidence>* opening = nullptr) {
        verify_opening(best, start, count, stop, opening);
        if (!best.opening_rejected) return;
        for (auto candidate : finalists.peaks) {
            if (ratio(candidate) <= 1.f) break;
            if (candidate.schedule == best.schedule && candidate.word == best.word) continue;
            verify_opening(candidate, start, count, stop, opening);
            if (candidate.opening_rejected) continue;
            best = candidate;
            return;
        }
    }

    SearchPeaks score_tile(std::uint64_t start, unsigned count, std::stop_token stop, Affine affine,
                           bool require_exact_projection = false, CoarseGroups groups = {}) {
        const auto energy_cutoff = search.energy_cutoff_for(profile, !aligned);
        const auto started_tile = Clock::now();
        if (long_power) project_long(start, count, stop);
        else project(start, count, stop, affine, require_exact_projection,
                     groups.calendar_step, groups.share_previous_phase);
        const auto projection_elapsed = seconds(started_tile);
        const bool matrix_projection = projected_matrix;
        const bool certify = bounded_matrix;
        const auto measured_shape = bounded_matrix_shape;
        const auto score_exact = [&] {
            const auto approximate_time = seconds(started_tile);
            const auto before_projection = stats.projection.total_seconds;
            ++stats.projection_matrix_confirmations;
            const auto result = score_tile(start, count, stop, affine, true, groups);
            if (certify)
                projection_costs.record(measured_shape, detail::Strategy::matrix_bounded,
                    approximate_time + stats.projection.total_seconds - before_projection);
            return result;
        };
        if (certify && !bounded_matrix_ready) return score_exact();
        SearchPeaks single;
        const auto output = groups.results.empty() ? std::span(&single, 1) : groups.results;
        const bool check_opening = verify_openings();
        const bool check_coherent = check_opening && verify_coherent_openings();
        std::array<OpeningFinalists, max_coarse_groups> energy_finalists;
        std::array<OpeningFinalists, max_coarse_groups> coherent_finalists;
        const auto starts_per_group = groups.starts_per_group ? groups.starts_per_group : count;
        const auto sample_step = groups.calendar_step ? groups.calendar_step : aperture_step;
        std::ranges::fill(output, SearchPeaks{});
        for (std::size_t i = 0; i < output.size(); ++i) {
            output[i].energy.start = start + i * starts_per_group * sample_step;
            if (groups.calendar_step) output[i].energy.schedule = unsigned(i);
        }
        std::vector<Hypothesis> hypotheses;
        const unsigned shifts = 1 + 2 * shift_count;
        const auto pairs = start_addresses(start, count, groups.calendar_step);
        hypotheses.reserve(pairs.size() * shifts);
        for (const auto [row, address] : pairs)
            for (int shift = -shift_count; shift <= shift_count; ++shift)
                hypotheses.push_back({row, address * tones, shift, tile.stride});
        const auto families = hypotheses.size();
        const auto energy_jobs = families * (search.spread ? 2 : 1);
        std::vector<detail::Maximum> results(energy_jobs);
        const auto group = profile.tones_per_hop();
        const unsigned tones_per_hop = group < tones ? static_cast<unsigned>(group) : 0u;
        const detail::ScoreBatch narrow{tile.energy, maps, hypotheses, tones, phase_map, map_bank};
        const detail::ScoreBatch wide{tile.spread, maps, hypotheses, tones, phase_map, map_bank};
        double upper_energy = -std::numeric_limits<double>::infinity();
        // Each energy word is the squared norm of the clipped tone vector.
        // The three-bin branch likewise stacks square-root weighted tones,
        // since its positive weights sum to one at every tone.
        const double additions = (tones + 16) * (std::numeric_limits<float>::epsilon() / 2.);
        const double energy_roundoff = additions / (1. - additions);
        const auto consume_energy = [&](std::span<const detail::Maximum> energies, bool spread,
                                        unsigned diffuse_plane = long_diffuse_nominal_plane,
                                        Sub9Evidence sub9_evidence = Sub9Evidence::ordinary) {
            const double translated_hz = search.long_diffuse_translations ?
                (int(diffuse_plane) - int(long_diffuse_nominal_plane)) * detail::LongDiffuse::translated_step_hz : 0.;
            // Retain the existing decisions while charging the additional
            // evidence families under the same provisional trial allowance.
            const auto cutoff = sub9_evidence == Sub9Evidence::ordinary ? energy_cutoff :
                detail::carrier_trajectory_cutoff(energy_cutoff, unsigned(sub9_evidence));
            for (std::size_t index = 0; index < hypotheses.size(); ++index) {
                const auto& hypothesis = hypotheses[index];
                const auto group = hypothesis.first_row / starts_per_group;
                auto& best = output[group].energy;
                if (sub9_evidence != Sub9Evidence::ordinary && ratio(best) > 1.f &&
                    best.sub9_evidence < sub9_evidence) continue;
                const auto& result = energies[index];
                const float scale = std::sqrt(float(profile.cells_per_tone) / float(tones));
                auto power = result.score;
                if (sub9_evidence == Sub9Evidence::noise_weighted) {
                    // Weights are useful for comparing words. Absolute
                    // support still comes from the unweighted receiver power.
                    power = 0;
                    const auto& schedule = schedules[hypothesis.first_tone / tones];
                    for (unsigned tone = 0; tone < tones; ++tone) {
                        const auto row = hypothesis.first_row + tone * hypothesis.row_stride;
                        const auto bin = fft_bin(schedule.tones[tone].position[result.word], hypothesis.shift);
                        power += tile.energy[std::size_t(row) * projection_bins + bin];
                    }
                }
                const float support = (power - float(tones)) * scale * (spread ? spread_support_gain : 1.f);
                if (certify) {
                    const double root = std::sqrt(std::max(0., double(result.score)) / (1. - energy_roundoff));
                    const double amplitude_upper = root + bounded_matrix_norm;
                    const double power_upper = amplitude_upper * amplitude_upper * (1. + energy_roundoff);
                    const double upper_support = (power_upper - tones) * scale *
                        (spread ? spread_support_gain : 1.f);
                    upper_energy = std::max(upper_energy, upper_support * energy_reference / wide_energy_support_cutoff);
                }
                const float z = keyed_energy_score(result, support);
                Peak peak{start + hypothesis.first_row * sample_step, hypothesis.first_tone / tones,
                    result.word, 0, hypothesis.shift * double(bin_hz) + translated_hz, z, cutoff, spread, 0, affine};
                peak.long_diffuse_plane = diffuse_plane;
                peak.sub9_evidence = sub9_evidence;
                if (check_opening && z > cutoff) energy_finalists[group].offer(peak);
                if (ratio(peak) > ratio(best)) best = peak;
            }
        };
        const auto narrow_results = std::span(results).first(families);
        const auto wide_results = std::span(results).subspan(families);
        if (long_power) {
            const bool shared = search.compute == Compute::automatic && workers > 1;
            if (shared && host_scoring_seconds >= .15) energy_search.request_accelerator();
            const bool device_scoring = search.compute == Compute::gpu || (shared && !energy_search.scorers().empty());
            std::vector<detail::ShiftRun> runs;
            const auto score_long_plane = [&](const detail::ScoreBatch& plane, unsigned plane_index) {
                if (device_scoring) {
                    score_coarse(hypotheses, plane, wide, narrow_results, wide_results, {}, 0, stop, energy_cutoff);
                } else {
                    const auto started = Clock::now();
                    if (runs.empty()) runs = detail::shift_runs(hypotheses);
                    energy_search.parallel(runs.size(), stop, [&](std::size_t i) {
                        const auto [first, size] = runs[i];
                        const auto run = std::span(hypotheses).subspan(first, size);
                        detail::score_cpu_shifts(plane, run, narrow_results.subspan(first, size));
                        if (search.spread) detail::score_cpu_shifts(wide, run, wide_results.subspan(first, size));
                    });
                    const auto elapsed = seconds(started);
                    if (energy_jobs) add_work(stats.cpu, energy_jobs, elapsed);
                    host_scoring_seconds += elapsed;
                    stats.route = "CPU";
                    if (shared) stats.device_status = energy_search.device_status();
                }
                consume_energy(narrow_results, false, plane_index);
                if (search.spread) consume_energy(wide_results, true);
            };
            score_long_plane(narrow, long_diffuse_nominal_plane);
            if (search.long_diffuse_translations) {
                for (unsigned plane = 0; plane < detail::LongDiffuse::translated_planes; ++plane) {
                    if (plane == long_diffuse_nominal_plane) continue;
                    project_long(start, count, stop, plane);
                    score_long_plane({tile.energy, maps, hypotheses, tones, phase_map, map_bank}, plane);
                }
            }
            OpeningFinalists wander_finalists;
            if (long_wander)
                output.front().wander = score_long_wander(start, count, pairs, energy_cutoff, stop,
                                                          check_opening ? &wander_finalists : nullptr);
            // Keep verification from starting a new exhaustive search on
            // every strong unrelated transmission. The already scored
            // ordinary and trajectory nominees can still compete.
            const bool try_restart = search.carrier_restart_bins && ratio(output.front().energy) <= 1.f &&
                ratio(output.front().wander) <= 1.f;
            if (check_opening) {
                verify_opening_finalists(output.front().energy, energy_finalists.front(), start, count, stop);
                verify_opening_finalists(output.front().wander, wander_finalists, start, count, stop);
            }
            if (try_restart) {
                auto restarted = score_carrier_restart(start, count, pairs, energy_cutoff, stop);
                if (restarted.restart_tone) {
                    if (check_opening) verify_opening(restarted, start, count, stop);
                    output.front().wander = restarted;
                }
            }
            return output.front();
        }
        // Sub9 combines per-cell energies so diffuse spread or oscillator
        // motion can decorrelate the visits without losing their power.
        std::vector<detail::CoherentMaximum> coherent(profile.sub9() || profile.single_tone_dwell() ? 0 : families);
        score_coarse(hypotheses, narrow, wide, narrow_results, wide_results, coherent, tones_per_hop, stop);
        consume_energy(narrow_results, false);
        if (search.spread) consume_energy(wide_results, true);
        const auto energy_rejected = [&] {
            return std::ranges::any_of(output, [](const SearchPeaks& peaks) { return ratio(peaks.energy) <= 1.f; });
        };
        if (profile.sub9() && energy_rejected() && sub9_clipped()) {
            // A fixed per-bin cap protects weak neighbors from an unrelated
            // carrier, but can flatten all candidates under a strong wanted
            // signal. Retry the same menu from the retained raw energies.
            prepare_sub9_contrast(stop);
            auto contrast = narrow;
            auto contrast_wide = wide;
            contrast.rows = tile.contrast_energy;
            contrast_wide.rows = tile.contrast_spread;
            score_coarse(hypotheses, contrast, contrast_wide, narrow_results, wide_results, {}, 0, stop);
            consume_energy(narrow_results, false, long_diffuse_nominal_plane, Sub9Evidence::contrast);
            if (search.spread)
                consume_energy(wide_results, true, long_diffuse_nominal_plane, Sub9Evidence::contrast);
            if (search.spread && energy_rejected()) {
                prepare_sub9_noise_weighted(stop);
                contrast.rows = tile.noise_weighted;
                score_coarse(hypotheses, contrast, {}, narrow_results, {}, {}, 0, stop);
                consume_energy(narrow_results, false, long_diffuse_nominal_plane, Sub9Evidence::noise_weighted);
                // The placement null counts one independent choice per
                // visit. All single-round holds have the same 32 choices.
                if (!aligned && profile.copies == 1 && exact_calendar &&
                    profile.address_mode == AddressMode::utc && !fixed_timing &&
                    search.energy_cutoff == energy_reference && !search.acquisition_energy_cutoff && energy_rejected())
                    confirm_sub9_placements(hypotheses, narrow_results, output, starts_per_group,
                                            start, sample_step, energy_cutoff, stop);
            }
        }
        auto& independent = output.front().coherent;
        auto& statistical = output.front().statistical;
        OpeningFinalists statistical_finalists;
        for (std::size_t index = 0; index < coherent.size(); ++index) {
            const auto& hypothesis = hypotheses[index];
            const auto& result = coherent[index];
            if (!result.window) continue;
            const Peak peak{start + hypothesis.first_row * sample_step, hypothesis.first_tone / tones,
                            result.word, result.window, hypothesis.shift * double(bin_hz),
                            result.score, search.coherent_cutoff, false, 0, affine};
            const auto group = hypothesis.first_row / starts_per_group;
            if (check_coherent && peak.score > peak.cutoff) coherent_finalists[group].offer(peak);
            auto& best = output[group].coherent;
            if (ratio(peak) > ratio(best)) best = peak;
        }
        if (covariance) {
            const auto started_statistical = Clock::now();
            std::vector<detail::Maximum> likelihood(hypotheses.size());
            energy_search.parallel(hypotheses.size(), stop, [&](std::size_t index) {
                const auto& hypothesis = hypotheses[index];
                likelihood[index] = covariance->score(tile.complex, hypothesis,
                    schedules[hypothesis.first_tone / tones].tones, profile.tone_samples(), {0, 0, tones_per_hop});
            });
            record(stats.statistical, started_statistical, hypotheses.size() * words);
            for (std::size_t index = 0; index < hypotheses.size(); ++index) {
                const auto& hypothesis = hypotheses[index];
                const auto& result = likelihood[index];
                const Peak peak{start + hypothesis.first_row * aperture_step,
                    hypothesis.first_tone / tones, result.word, 0, hypothesis.shift * double(bin_hz),
                    result.score, statistical_cutoff, false, 0, affine, true};
                if (peak.score > peak.cutoff) statistical_finalists.offer(peak);
                if (ratio(peak) > ratio(statistical)) statistical = peak;
            }
        }
        if (search.fine_phase_search && !profile.single_tone_dwell()) {
            // Coefficients stay in the carrier's nearest oversampled FFT bin.
            // At the declared radius a single rectangular cell loses at most
            // 0.92 dB from sinc mismatch. This bank corrects independent
            // phase across cells and never shortlists on per-tone energy.
            constexpr std::array arrival{-0.4375, -0.3125, -0.1875, -0.0625, 0.0625, 0.1875, 0.3125, 0.4375};
            static const auto arrival_tables = [&] {
                std::array<std::array<Sample, grid_positions>, arrival.size()> values{};
                for (std::size_t a = 0; a < arrival.size(); ++a)
                    for (int p = 0; p < grid_positions; ++p) {
                        const double signed_frequency = (first_bin + p) * spacing_hz;
                        values[a][p] = static_cast<Sample>(std::polar(1., tau * signed_frequency * arrival[a] / sample_rate));
                    }
                return values;
            }();
            const auto frequency_step = double(sample_rate) / (2 * acquisition_support());
            const auto count_each_side = unsigned(std::ceil(search.carrier_radius_hz / frequency_step));
            const auto frequencies = 2 * count_each_side + 1;
            const auto frequency_at = [&](unsigned i) {
                return std::clamp((int(i) - int(count_each_side)) * frequency_step,
                                  -double(search.carrier_radius_hz), double(search.carrier_radius_hz));
            };
            const auto bin_at = [&](unsigned i) { return int(std::lround(frequency_at(i) / bin_hz)); };
            const auto starts = pairs.size();
            const auto trials = starts * frequencies * arrival.size();
            // Reuse a bounded keyed gather across compatible residuals. Limit
            // each job to sixteen adjacent frequencies to keep worker lanes
            // available for narrow start windows and to bound job duration.
            constexpr unsigned frequency_job_limit = 16;
            std::vector<std::pair<unsigned, unsigned>> frequency_jobs;
            if (tones <= detail::coherent_gather_tone_limit) {
                for (unsigned begin = 0; begin < frequencies;) {
                    const int bin = bin_at(begin);
                    unsigned end = begin + 1;
                    while (end < frequencies && end - begin < frequency_job_limit && bin_at(end) == bin)
                        ++end;
                    frequency_jobs.emplace_back(begin, end);
                    begin = end;
                }
            }
            const auto jobs_per_start = frequency_jobs.empty() ? frequencies * arrival.size() : frequency_jobs.size();
            const auto jobs = starts * jobs_per_start;
            constexpr std::size_t result_limit = 8192;
            std::vector<Peak> fine(std::min(jobs, result_limit));
            const bool tensor_required = search.tensor_compute == StageCompute::accelerator;
            const bool tensor_geometry = !tones_per_hop && std::ranges::any_of(frequency_jobs, [](const auto& job) {
                return job.second - job.first >= 8;
            });
            if (tensor_required && !tensor_geometry)
                throw Error("Matrix Tensor scoring needs non-hopping fine search with grouped residual frequencies.");
#ifdef DATAPUMP_MATRIX_CUDA
            const bool tensor_available = search.compute != Compute::cpu &&
                search.tensor_compute != StageCompute::cpu && tensor_geometry;
#else
            constexpr bool tensor_available = false;
#endif
            stats.tensor_route = "CPU direct";
            const bool prefer_gpu_tensor = search.compute == Compute::gpu &&
                search.tensor_compute == StageCompute::automatic;
            if (prefer_gpu_tensor && !tensor_available)
                stats.tensor_status = tensor_geometry ? "CUDA Tensor coherent scoring unavailable; CPU fallback" :
                    "CPU fine scoring for unsupported GPU geometry";
            const auto started_fine = Clock::now();
            for (std::size_t first = 0; first < jobs; first += fine.size()) {
                const auto tile_jobs = std::min(jobs - first, fine.size());
                const detail::StrategyCosts::Shape shape{tile_jobs, tones, frequencies, jobs_per_start};
                const bool gpu_tensor = prefer_gpu_tensor && tensor_available && tensor_device_usable;
                const bool verify_gpu_shape = gpu_tensor && !fine_coherent_costs.measured(shape, detail::Strategy::tensor);
                const auto choice = tensor_required || gpu_tensor
                    ? detail::StrategyCosts::Selection{detail::Strategy::tensor, false} :
                    fine_coherent_costs.choose(shape, false, tensor_available && tensor_device_usable,
                                               routing_pressure(), false, workers > 1 && tile_jobs >= 8);
                const bool tensor_probe = choice.strategy == detail::Strategy::tensor && choice.probe;
                unsigned tensor_coordinators = 1;
                double tensor_seconds = 0;
                const auto run_job = [&](std::size_t i, bool use_tensor, bool verify) {
                    const auto index = first + i;
                    const auto [row, address] = pairs[index / jobs_per_start];
                    const auto local = index % jobs_per_start;
                    Peak best_fine;
                    const auto cpu_result = [&](const Hypothesis& hypothesis, unsigned frequency_index,
                                                std::size_t arrival_index, const detail::CoherentGather* gathered) {
                        const auto frequency = frequency_at(frequency_index);
                        return detail::score_coherent(tile.complex, hypothesis,
                            schedules[address].tones, profile.tone_samples(),
                            {frequency - hypothesis.shift * double(bin_hz), arrival[arrival_index], tones_per_hop},
                            tile.coherent_gain, arrival_tables[arrival_index], gathered);
                    };
                    const auto consider = [&](unsigned frequency_index, std::size_t arrival_index,
                                              const detail::CoherentMaximum& result) {
                        if (!result.window) return;
                        const Peak peak{start + row * aperture_step, address, result.word, result.window, frequency_at(frequency_index),
                            result.score, search.coherent_cutoff, false, arrival[arrival_index], affine};
                        if (ratio(peak) > ratio(best_fine)) best_fine = peak;
                    };
                    if (frequency_jobs.empty()) {
                        if (use_tensor) return false;
                        const auto frequency = unsigned(local / arrival.size());
                        const auto a = local % arrival.size();
                        consider(frequency, a, cpu_result({row, address * tones, bin_at(frequency), tile.stride},
                                                          frequency, a, nullptr));
                    } else {
                        const auto [begin, end] = frequency_jobs[local];
                        if (use_tensor && end - begin < 8) return false;
                        const auto job_started = Clock::now();
                        const Hypothesis hypothesis{row, address * tones, bin_at(begin), tile.stride};
                        const auto gathered = detail::gather_coherent(tile.complex, hypothesis, schedules[address].tones,
                            profile.tone_samples(), tones_per_hop, tile.coherent_gain);
                        if (use_tensor) {
                            std::vector<detail::PhaseTrial> bank;
                            bank.reserve((end - begin) * arrival.size());
                            for (unsigned frequency = begin; frequency < end; ++frequency)
                                for (double sample : arrival)
                                    bank.push_back({frequency_at(frequency) - hypothesis.shift * double(bin_hz), sample});
                            std::vector<detail::CoherentMaximum> device_results(bank.size());
                            std::vector<detail::TensorCoherentAssignment> assignments;
                            const auto tensor_started = Clock::now();
                            if (!tensor_workspace.score(gathered, schedules[address].tones,
                                profile.tone_samples(), bank, device_results, stats.tensor_device,
                                stats.tensor_status, stop, tensor_coordinators, assignments, routing_pressure())) {
                                if (tensor_required || (prefer_gpu_tensor && stop.stop_requested()))
                                    throw Error("Matrix Tensor scoring failed: " + stats.tensor_status);
                                tensor_device_usable = false;
                                return false;
                            }
                            record(stats.coherent_tensor, tensor_started, bank.size() * words);
                            for (const auto& assignment : assignments)
                                record_adapter(assignment.uuid, assignment.name, &AdapterWork::tensor,
                                               assignment.trials * words, assignment.seconds);
                            const auto scored_seconds = seconds(job_started);
                            const bool compare = verify || std::ranges::any_of(assignments,
                                [](const auto& assignment) { return assignment.first_use; });
                            double confirmation_seconds = 0.;
                            bool equivalent = true;
                            for (std::size_t trial = 0; trial < bank.size(); ++trial) {
                                const auto frequency = begin + unsigned(trial / arrival.size());
                                const auto a = trial % arrival.size();
                                auto value = device_results[trial];
                                const bool confirm = coherent_cpu_confirmation(value);
                                if (compare || confirm) {
                                    const auto confirmation_started = Clock::now();
                                    const auto cpu = cpu_result(hypothesis, frequency, a, &gathered);
                                    if (confirm) confirmation_seconds += seconds(confirmation_started);
                                    if (compare && !coherent_comparison_matches(cpu, value)) equivalent = false;
                                    value = cpu;
                                }
                                consider(frequency, a, value);
                            }
                            if (compare || confirmation_seconds > 0.) ++stats.host_coherent_assignments;
                            tensor_seconds += verify ? scored_seconds + confirmation_seconds : seconds(job_started);
                            if (!equivalent) {
                                stats.tensor_status = "Tensor coherent comparison exceeded its dispatch guard";
                                tensor_device_usable = false;
                            }
                            fine[i] = best_fine;
                            return true;
                        }
                        for (unsigned frequency = begin; frequency < end; ++frequency) {
                            if (stop.stop_requested()) return false;
                            for (std::size_t a = 0; a < arrival.size(); ++a)
                                consider(frequency, a, cpu_result(hypothesis, frequency, a, &gathered));
                        }
                    }
                    fine[i] = best_fine;
                    return false;
                };
                const auto tile_started = Clock::now();
                std::vector<unsigned char> done;
                std::size_t device_jobs = 0;
                if (choice.strategy == detail::Strategy::tensor || choice.strategy == detail::Strategy::mixed) {
                    done.resize(tile_jobs);
                    std::vector<std::size_t> tensor_jobs, cpu_jobs;
                    const auto tensor_limit = choice.strategy == detail::Strategy::mixed
                        ? std::clamp<std::size_t>(std::llround(tile_jobs *
                            fine_coherent_costs.device_share(shape, detail::Strategy::tensor)), 1, tile_jobs - 1)
                        : tile_jobs;
                    for (std::size_t i = 0; i < tile_jobs; ++i) {
                        const auto [begin, end] = frequency_jobs[(first + i) % jobs_per_start];
                        (end - begin >= 8 && tensor_jobs.size() < tensor_limit ? tensor_jobs : cpu_jobs).push_back(i);
                    }
                    const auto coordinators = energy_search.available_coordinators();
                    const auto reserve_cpu = !tensor_probe && !cpu_jobs.empty() && coordinators > 1;
                    tensor_coordinators = std::max(1u, tensor_workspace.coordinator_limit(coordinators - reserve_cpu));
                    const auto score_device_jobs = [&] {
                        for (auto i : tensor_jobs) {
                            if (!tensor_device_usable || stop.stop_requested()) break;
                            // Reuse the already initialized workspace for the rate sample.
                            if (tensor_probe) tensor_seconds = 0.;
                            // Check both of a new shape's first two eligible
                            // GPU groups against the complete CPU reference.
                            const bool verify = tensor_probe || (verify_gpu_shape && device_jobs < 2);
                            if (run_job(i, true, verify)) {
                                ++device_jobs;
                                done[i] = 1;
                                if (tensor_probe && device_jobs == 2) break;
                            }
                        }
                    };
                    if (tensor_probe)
                        score_device_jobs();
                    else
                        energy_search.parallel_during(cpu_jobs.size(), stop, [&](std::size_t j) {
                            const auto i = cpu_jobs[j];
                            run_job(i, false, false);
                            done[i] = 1;
                        }, score_device_jobs, tensor_coordinators);
                    if (!tensor_probe && !cpu_jobs.empty()) ++stats.host_coherent_assignments;
                    if (device_jobs && tensor_probe) {
                        const auto cpu_started = Clock::now();
                        energy_search.parallel(tile_jobs, stop, [&](std::size_t i) { run_job(i, false, false); });
                        ++stats.host_coherent_assignments;
                        const auto cpu_seconds = seconds(cpu_started);
                        fine_coherent_costs.record(shape, detail::Strategy::cpu, cpu_seconds);
                        if (tensor_device_usable) {
                            // Two paired jobs bound exploration and avoid projecting startup
                            // cost onto every group when the workspace is already warm.
                            const auto projected_seconds = tensor_seconds * tensor_jobs.size() +
                                cpu_seconds * cpu_jobs.size() / tile_jobs;
                            fine_coherent_costs.record(shape, detail::Strategy::tensor, projected_seconds);
                        }
                        stats.tensor_route = "CPU direct + Tensor comparison";
                    }
                }
                if (!(tensor_probe && device_jobs)) {
                    if (done.empty() || std::ranges::find(done, 0) != done.end()) {
                        energy_search.parallel(tile_jobs, stop, [&](std::size_t i) {
                            if (done.empty() || !done[i]) run_job(i, false, false);
                        });
                        ++stats.host_coherent_assignments;
                    }
                    if (device_jobs) {
                        stats.tensor_route = device_jobs == tile_jobs ? "CUDA FP16 Tensor" : "CUDA FP16 Tensor + CPU direct";
                        if (prefer_gpu_tensor && tensor_device_usable && device_jobs < tile_jobs)
                            stats.tensor_status = "CPU fine scoring for unsupported residual groups";
                        fine_coherent_costs.record(shape, choice.strategy, seconds(tile_started));
                    } else {
                        fine_coherent_costs.record(shape, detail::Strategy::cpu, seconds(tile_started));
                    }
                }
                for (const auto& peak : std::span(fine).first(tile_jobs))
                    if (ratio(peak) > ratio(independent)) independent = peak;
            }
            record(stats.coherent, started_fine, trials * words);
        }
        // Low-precision projection does not decide close or positive physical
        // observations. Repeat all configured scoring families on exact CPU
        // projections so both DATA and quiet use their original admission rule.
        if (certify) {
            const bool coherent_quiet = std::ranges::all_of(coherent, [&](const auto& result) {
                return result.matrix_support_upper < search.coherent_cutoff;
            });
            std::vector<unsigned char> matrix_scored(output.size());
            for (std::size_t i = 0; i < coherent.size(); ++i)
                if (coherent[i].matrix_scored)
                    matrix_scored[hypotheses[i].first_row / starts_per_group] = 1;
            bool stable_observations = true;
            for (std::size_t i = 0; i < output.size(); ++i) {
                stable_observations &= output[i].coherent.window && matrix_scored[i];
            }
            if (!stable_observations || !coherent_quiet || !(upper_energy < energy_cutoff) ||
                std::ranges::any_of(output, [](const auto& peaks) {
                    return ratio(peaks.energy) > 1.f || ratio(peaks.coherent) > 1.f;
                }))
                return score_exact();
            stats.projection_bounded_quiet_tiles += output.size();
            projection_costs.record(measured_shape, detail::Strategy::matrix_bounded, projection_elapsed);
            return output.front();
        }
        constexpr float matrix_confirmation_ratio = .90f;
        if (matrix_projection && std::ranges::any_of(output, [&](const auto& peaks) {
                return std::max({ratio(peaks.energy), ratio(peaks.coherent), ratio(peaks.statistical)}) >=
                    matrix_confirmation_ratio;
            })) {
            return score_exact();
        }
        if (check_opening) {
            for (std::size_t i = 0; i < output.size(); ++i) {
                verify_opening_finalists(output[i].energy, energy_finalists[i], start, count, stop);
                if (check_coherent && ratio(output[i].energy) <= 1.f)
                    verify_opening_finalists(output[i].coherent, coherent_finalists[i], start, count, stop,
                                             &output[i].coherent_opening);
            }
        }
        // Several consecutive tones can share an RF setting even when
        // the calendar group is only one tone. Strong unrelated FSK can
        // then produce a covariance peak on its sidelobes. Check keyed
        // placement on the current timing tile, including tracked DATA.
        if (covariance && (profile.packed() || (!aligned && !profile.guarded_hops())) &&
            ratio(output.front().energy) <= 1.f)
            verify_opening_finalists(statistical, statistical_finalists, start, count, stop);
        return output.front();
    }

    static void merge_trials(SearchPeaks& result, const SearchPeaks& trial) {
        if (ratio(trial.energy) > ratio(result.energy)) result.energy = trial.energy;
        if (ratio(trial.coherent) > ratio(result.coherent)) {
            result.coherent = trial.coherent;
            result.coherent_opening = trial.coherent_opening;
        }
        if (ratio(trial.statistical) > ratio(result.statistical)) result.statistical = trial.statistical;
    }

    void score_trials(std::uint64_t start, unsigned count, std::stop_token stop, CoarseGroups groups) {
        score_tile(start, count, stop, {}, false, groups);
        const std::array clocks{0.f, -search.clock_trial_ppm, search.clock_trial_ppm};
        const std::array drifts{0.f, -search.drift_trial_hz_per_second, search.drift_trial_hz_per_second};
        const auto clock_count = search.clock_trial_ppm ? clocks.size() : 1;
        const auto drift_count = search.drift_trial_hz_per_second ? drifts.size() : 1;
        std::array<SearchPeaks, max_coarse_groups> trial_peaks;
        const auto trials = std::span(trial_peaks).first(groups.results.size());
        for (std::size_t clock = 0; clock < clock_count; ++clock) {
            for (std::size_t drift = 0; drift < drift_count; ++drift) {
                if (!clock && !drift) continue;
                score_tile(start, count, stop, {clocks[clock], drifts[drift]}, false,
                    {trials, groups.starts_per_group, groups.calendar_step});
                for (std::size_t i = 0; i < trials.size(); ++i)
                    merge_trials(groups.results[i], trials[i]);
            }
        }
    }

    void project_mfsk(std::stop_token stop) {
        const auto projection = Clock::now();
        const auto first = received - input.size();
        const auto pending = mfsk->pending_looks(first,input.size());
        const bool forced = search.projection_compute == StageCompute::accelerator;
        const detail::StrategyCosts::Shape shape{pending, profile.mfsk_projection_step(),
            search.spread ? search.spread_bins : 0, std::size_t(profile.fhss.enabled()) |
            (std::size_t(search.mfsk_coherent_symbol)<<1)};
        auto strategy = detail::Strategy::cpu;
        detail::MfskBank::BatchProjector projector;
        bool failed = false;
#if defined(DATAPUMP_MATRIX_VULKAN)
        const bool available = search.compute != Compute::cpu && search.projection_compute != StageCompute::cpu &&
            stats.projection.assignments >= mfsk_projection_retry_after && (forced || pending >= 32);
        if (forced || available) {
            strategy = forced ? detail::Strategy::vulkan :
                mfsk_projection_costs.choose_projection(shape,true,false,false,routing_pressure()).strategy;
        }
        if (strategy == detail::Strategy::vulkan) {
            projector = [&](std::span<Sample> apertures) {
                if (failed) return false;
                if (stop.stop_requested()) throw DspCancelled("Matrix MFSK projection interrupted.");
                const auto started_device = Clock::now();
                std::vector<detail::ProjectionAssignment> assignments;
                std::string device, error;
                const bool completed = projection_device.project(apertures, device, error, assignments,
                    energy_search.available_coordinators(), 2 * profile.mfsk_base_look_samples());
                if (!completed) {
                    if (forced) throw Error("Required Vulkan MFSK projection unavailable · " + error);
                    failed = true;
                    mfsk_projection_retry_after = stats.projection.assignments + 64;
                    stats.projection_status = "Vulkan MFSK projection unavailable · CPU fallback · " + error;
                    return false;
                }
                mfsk_projection_retry_after = 0;
                stats.projection_device = std::move(device);
                record(stats.projection_vulkan, started_device, apertures.size() / (2 * profile.mfsk_base_look_samples()));
                record_projection_adapters(assignments);
                stats.projection_input_bytes += apertures.size_bytes();
                stats.projection_output_bytes += apertures.size_bytes();
                stats.projection_route = "Vulkan MFSK FFT + CPU power";
                stats.projection_status = forced ? "Required Vulkan FFT · " + std::to_string(2 * profile.mfsk_base_look_samples()) + " bins" : "Automatic Vulkan FFT · " + std::to_string(2 * profile.mfsk_base_look_samples()) + " bins";
                stats.route = "CPU + GPU";
                return true;
            };
        }
#else
        if (forced) throw Error("Matrix MFSK Vulkan projection is unavailable in this build.");
#endif
        const auto looks = mfsk->update(first,input,stop,projector);
        if (!mfsk->retain_iq(profile, search) && input.size() > profile.mfsk_base_look_samples())
            input.erase(input.begin(), input.end() - profile.mfsk_base_look_samples());
        if (looks) {
            const auto elapsed = seconds(projection);
            if (!failed) mfsk_projection_costs.record(shape,strategy,elapsed);
            record(stats.projection,projection,looks);
            // Ordered power and conditional-moment updates stay on the CPU.
            ++stats.host_projection_assignments;
            if (strategy == detail::Strategy::cpu || failed) {
                stats.projection_route = search.mfsk_section_looks(profile) ? "CPU MFSK section power" :
                    search.mfsk_coherent_symbol ? "CPU MFSK coherent symbols" : "CPU MFSK short-look power";
                if (stats.projection_vulkan.assignments && !mfsk_projection_retry_after)
                    stats.projection_status = "Automatic CPU selection · Vulkan FFT used on earlier batches";
            }
        }
    }

    // A menu can survive a layout change or reuse individual addresses.
    // Restore offsets from logical tone indices, never from permuted offsets.
    void set_mfsk_layout(bool provisional = false) {
        if (profile.mfsk_interleave_depth() == 1) return;
        if (!provisional) mfsk->tracking_span(width * profile.max_word_samples() / profile.iq_rate_hz());
        for (auto& code : mfsk_codes) {
            const auto offset = [&](std::size_t i) {
                return (width > 1 ? profile.mfsk_interleaved_tone(lane, i, width) : i) * profile.tone_samples();
            };
            // No second round exists in a one-copy code. Track the
            // permutation explicitly across bank swaps and address reuse.
            if (code.layout_width == width && code.layout_lane == lane) continue;
            code.layout_width = width;
            code.layout_lane = lane;
            for (std::size_t i = 0; i < code.tones.size(); ++i)
                code.tones[i].offset = offset(i);
        }
    }

    ClockMenu mfsk_clocks(std::uint64_t start) {
        const auto limit = search.clock_trial_ppm;
        const auto trials = profile.mfsk_slopes_for(limit, width);
        if (trials == 1) return {.count = 1};
        const auto hop = profile.mfsk_history_step();
        // Blind, non-hopping starts in one batch have identical phase and
        // lane zero. Every address uses the same physical offsets. Coalesce
        // clocks only when *every* visit selects exactly the same FFT row.
        // Keep the full menu for aligned tracking and carrier refinement.
        // During a late entry the clock also shifts the estimated onset.
        // Two clocks with identical relative rows can then differ in UTC.
        const bool merge = !aligned && profile.mfsk_interleave_depth() > 1 && aperture_step % hop == 0 &&
            !(profile.mfsk_spectral_history() && start < partial_capture_start);
        const unsigned phase = (start - mfsk->origin()) % hop;
        auto& cache = blind_clocks[layout_index(width)];
        if (merge && cache.count && cache.phase == phase) return cache;
        ClockMenu menu{.phase = phase};
        const auto identical = [&](float a, float b) {
            const auto first = 1. / (1. + a * 1.e-6), second = 1. / (1. + b * 1.e-6);
            for (const auto& tone : mfsk_codes.front().tones)
                if (detail::mfsk_row_index(phase, first, tone.offset, hop) !=
                    detail::mfsk_row_index(phase, second, tone.offset, hop)) return false;
            return true;
        };
        for (unsigned i = 0; i < trials; ++i) {
            const auto ppm = limit * (2.f * float(i) / (trials - 1) - 1.f);
            if (merge && menu.count && identical(menu.ppm[menu.count - 1], ppm)) {
                auto& previous = menu.ppm[menu.count - 1];
                if (std::abs(ppm) < std::abs(previous)) previous = ppm;
            } else menu.ppm[menu.count++] = ppm;
        }
        if (merge) cache = menu;
        return menu;
    }

    // A rebalancer unit is one complete (opening, address, clock) trial.
    // Its frequency windows travel together and share one placement table.
    void score_mfsk_round(std::span<Peak> candidates, unsigned slopes, std::stop_token stop) {
        namespace assign = detail::assignment;
        if (candidates.empty()) return;
        const auto started = Clock::now();
        const bool forced = search.compute == Compute::gpu;
        const unsigned windows = search.mfsk_windows();
        const std::size_t weight = words * windows;
        const auto cpu = [&](std::size_t i) {
            const auto& p = candidates[i];
            return mfsk->score(mfsk_codes[p.schedule], p.start, p.affine.clock_ppm, p.cutoff);
        };
        const auto save = [&](std::size_t i, detail::MfskResult r) {
            auto& p = candidates[i];
            p.word = r.word;
            p.score = r.score;
            p.mfsk_window = r.window;
        };
        const auto host = [&](std::size_t i) { save(i, cpu(i)); };
        const bool recurring = search.compute == Compute::automatic && workers > 1 &&
            (host_scoring_seconds >= .15 || routing_pressure());
        if (recurring) energy_search.request_accelerator();
        const auto scorers = energy_search.scorers();
        const unsigned devices = unsigned(std::min<std::size_t>(scorers.size(), assign::device_limit));
        if (!devices || !(forced || recurring)) {
            if (forced) throw Error("Required MFSK scoring unavailable: " + energy_search.device_status());
            if (recurring && !devices) stats.device_status = energy_search.device_status();
            energy_search.parallel(candidates.size(), stop, host);
            const double cost = seconds(started);
            host_scoring_seconds += cost;
            add_work(stats.cpu, candidates.size() * weight, cost);
            return;
        }

        // At an integral projection hop, the same sampling-clock trial
        // shifts every visit by exactly the same number of spectral rows.
        // Hopping schedules may have address-specific physical gaps.
        const auto hop = profile.mfsk_history_step();
        const bool shared_rows = !profile.fhss.enabled() && !profile.dwell_layout().tones &&
                                 aperture_step % hop == 0;
        std::vector<detail::MfskAddress> addresses(candidates.size());
        for (std::size_t i = 0; i < candidates.size(); ++i)
            addresses[i] = {candidates[i].schedule, shared_rows ? unsigned(i % slopes) : Profile::mfsk_clock_trials,
                            candidates[i].start / hop};
        auto batch = mfsk->batch();
        batch.codes = mfsk_codes;
        batch.map_bank = map_bank;
        batch.addresses = addresses;
        batch.indices = [&](std::size_t i, std::span<std::uint32_t> dest) {
            const auto& p = candidates[i];
            mfsk->indices(mfsk_codes[p.schedule], p.start, p.affine.clock_ppm, dest);
        };
        std::vector<detail::MfskPeak> peaks(candidates.size() * windows);
        const bool retry_ranking = aligned && open && mfsk->tracking_bins();
        const auto finish = [&](std::size_t i, bool audit = false) {
            const auto& p = candidates[i];
            const auto results = std::span(peaks).subspan(i * windows, windows);
            detail::MfskResult best{};
            float second = -std::numeric_limits<float>::infinity();
            for (unsigned w = 0; w < windows; ++w) {
                const auto& r = results[w];
                const float score = r.variance > 0 ? float(r.score / std::sqrt(double(r.variance))) : 0.f;
                if (!w || score > best.score) {
                    if (w) second = best.score;
                    best = {r.variance > 0 ? r.word : 0u, score, w};
                } else second = std::max(second, score);
            }
            // Preserve the original FP64 variance on near ties and when
            // subthreshold scores select the continuation retry. Recheck
            // possible admissions with the full host scorer.
            if (!std::isfinite(best.score) || best.score >= p.cutoff - energy_dispatch_guard) {
                if (audit) return mfsk->device_result(mfsk_codes[p.schedule], p.start, p.affine.clock_ppm,
                                                      p.cutoff, results);
                return cpu(i);
            }
            if (retry_ranking || best.score - second < .0001f)
                return mfsk->device_result(mfsk_codes[p.schedule], p.start, p.affine.clock_ppm, p.cutoff, results);
            return best;
        };
        std::array<detail::DeviceScore, assign::device_limit> receipts;
        std::array<detail::MfskResult, 8> reference;
        assign::Job job;
        job.units = static_cast<std::uint32_t>(candidates.size());
        job.host = !forced;
        job.devices = (1u << devices) - 1u;
        job.score = host;
        job.session = [&](unsigned d, const assign::Claim& claim, std::string& error) {
            return scorers[d]->energy_session(forced, [&](detail::DeviceScorer& scorer) {
                return scorer.score_mfsk(batch, peaks, receipts[d], error, [&](std::size_t capacity) {
                    const auto taken = claim(std::uint32_t(std::min(capacity, candidates.size())));
                    return detail::HypothesisRange{taken.first, taken.count};
                });
            });
        };
        job.audit_slots = reference.size();
        job.audit_device_only = forced;
        job.reference = [&](unsigned i, unsigned slot) { reference[slot] = cpu(i); };
        job.agrees = [&](unsigned i, unsigned slot) {
            const auto a = reference[slot], b = finish(i, true);
            const auto error = std::abs(a.score - b.score);
            stats.scoring_audit_energy_difference = std::max(stats.scoring_audit_energy_difference, error);
            return a.word == b.word && a.window == b.window && error <= energy_dispatch_guard &&
                   (a.score > candidates[i].cutoff) == (b.score > candidates[i].cutoff);
        };

        // Physical permutations change offsets, not tile arithmetic.
        // Reuse measured service across equivalent widths and distinguish
        // row-table costs by clock count rather than number of words.
        auto& knowledge = scoring_ledger.find({tones, batch.positions, windows, job.units,
            slopes, 2u});
        assign::Round round(scoring_ledger, knowledge, std::span(&job, 1),
                            energy_search.available_coordinators(), devices, stop);
        energy_search.parallel_admitted(round.lanes(), stop, [&](std::size_t i) { round.lane(i); });
        const auto usable = [&](unsigned d) {
            return scoring_ledger.health[d][std::size_t(assign::Kind::energy)].usable;
        };
        std::vector<std::uint32_t> ready;
        double final_seconds = 0.;
        const auto report = round.finish([&](const assign::Report& scored) {
            const auto start = Clock::now();
            const auto& work = scored.jobs[0];
            if (work.failed) throw Error("Matrix MFSK GPU scoring failed: " + work.error);
            if (forced && scored.disagreed) throw Error("Matrix MFSK GPU audit failed.");
            for (unsigned d = 0; d < devices; ++d) {
                if (!usable(d)) continue;
                for (const auto range : work.device[d].ranges)
                    for (auto i = range.first; i < range.first + range.count; ++i) ready.push_back(i);
            }
            energy_search.parallel(ready.size() + scored.repair.size(), stop, [&](std::size_t n) {
                if (n >= ready.size()) return host(scored.repair[n - ready.size()].second);
                const auto i = ready[n];
                save(i, finish(i));
            });
            final_seconds = seconds(start);
            return final_seconds;
        });
        record_scoring_contention(stats.scoring_contention, report);
        stats.scoring_audits += report.audited;
        stats.scoring_audit_failures += report.disagreed;
        const auto& work = report.jobs[0];
        // A successful adapter must not hide another adapter's cooldown
        // or audit failure, even if it contributed earlier in this round.
        if (!ready.empty()) stats.device_status.clear();
        for (unsigned d = 0; d < devices; ++d) {
            const auto& health = scoring_ledger.health[d][std::size_t(assign::Kind::energy)];
            if (!health.status.empty()) stats.device_status = health.status;
            const auto& part = work.device[d];
            if (!part.units || !usable(d)) continue;
            const auto& r = receipts[d];
            stats.device = scorers[d]->name();
            stats.device_uuid = scorers[d]->uuid();
            stats.device_pci_address = scorers[d]->pci_address();
            if (stats.device_uuid)
                record_adapter(*stats.device_uuid, stats.device, &AdapterWork::energy, part.units * weight, part.seconds);
            add_work(stats.gpu, part.units * weight, part.seconds);
            stats.gpu_map_bytes_total += r.map_bytes;
            stats.row_bytes = r.row_bytes;
            stats.map_bytes = r.map_bytes;
            stats.result_bytes = r.result_bytes;
            stats.upload_seconds = r.upload_seconds;
            stats.command_seconds = r.command_seconds;
            stats.readback_seconds = r.readback_seconds;
        }
        const auto host_units = candidates.size() - ready.size();
        if (host_units) add_work(stats.cpu, host_units * weight,
            (work.host_lane_seconds + work.audit_lane_seconds) / report.lanes + final_seconds);
        if (host_units && !ready.empty()) record(stats.scoring_overlap, started, candidates.size() * weight);
        if (!ready.empty()) {
            stats.route = stats.cpu.units ? "CPU + GPU" : "GPU";
        } else if (!stats.gpu.units && !stats.device_status.empty()) stats.route = "CPU fallback";
    }

    SearchPeaks score_mfsk(std::uint64_t start, unsigned count, std::stop_token stop,
                           std::span<SearchPeaks> groups = {}, bool checking_later_lane = false, bool provisional = false) {
        set_mfsk_layout(provisional);
        const auto clocks = mfsk_clocks(start);
        const auto slopes = clocks.count;
        // The final singleton recheck after exhausting the tail menu
        // scores the same evidence. Keep its original boundary charge.
        const bool known = !checking_later_lane && (lane || singleton || !open ||
            profile.mfsk_following_depth(quiet) == 1);
        float cutoff = search.energy_cutoff_for(profile, !aligned, known);
        const auto depth = profile.mfsk_layout_count();
        if (!fixed_timing && depth > 7 && width == 1) {
            auto compact = profile;
            compact.mfsk_blind_limit = 7;
            cutoff = search.energy_cutoff_for(compact, !aligned);
        }
        if (fixed_timing && depth > 2) {
            // Fixed timing has one start and one clock. Spend half of the
            // trajectory allowance on the singleton, the other half on all
            // fallback widths together. Sum of inverse trial factors across
            // every width and carrier window is still exactly one.
            const auto trials = search.mfsk_windows() * 2u * (width == 1 ? 1u : depth - 1);
            cutoff = detail::carrier_trajectory_cutoff(search.energy_cutoff, trials - 1);
        }
        // The stable exact-calendar route keeps power and coherent phase
        // as separate decisions. Split its allowance between the two.
        const bool phase_retry = fixed_timing && mfsk->phase_combining();
        if (phase_retry) cutoff = detail::carrier_trajectory_cutoff(cutoff, 1);
        SearchPeaks result;
        if (groups.empty()) groups = std::span(&result, 1);
        std::array<std::size_t, max_mfsk_groups> ends{};
        std::vector<Peak> candidates;
        candidates.reserve(groups.size() * count * schedules.size() * slopes);
        for (std::size_t g = 0; g < groups.size(); ++g) {
            // Preserve each group's UTC guard and eligibility, even when
            // multiple groups can share a single assignment round.
            const auto first = start + g * count * aperture_step;
            for (const auto [row, address] : start_addresses(first, count, 0, true)) {
                const auto arrival = first + row * std::uint64_t(aperture_step);
                for (unsigned s = 0; s < slopes; ++s) {
                    const auto onset = !aligned && profile.mfsk_spectral_history() ?
                        detail::mfsk_prefix_start(arrival, partial_capture_start, mfsk->origin(),
                                                  clocks.ppm[s], profile.mfsk_history_step()) : arrival;
                    candidates.push_back(Peak{onset, address, 0, 0, 0., 0.f, cutoff, search.spread,
                        0., {clocks.ppm[s], 0.f}});
                }
            }
            ends[g] = candidates.size();
        }
        score_mfsk_round(candidates, slopes, stop);
        std::size_t i = 0;
        for (std::size_t g = 0; g < groups.size(); ++g) {
            const auto begin = i;
            for (; i < ends[g]; ++i)
                if (candidates[i].score > groups[g].energy.score) groups[g].energy = candidates[i];
            // A dispersed aperture buys frequency coverage, but loses
            // sensitivity when most of a hold is phase-stable on grid.
            // Keep the public broad search first. On a miss verify at
            // most two ranked proposals with the same keyed positions.
            // A weak broad score cannot bound a phase-coherent sum.
            auto& best = groups[g].energy;
            if (!mfsk->center_hold() || !(best.score > 0.f) || ratio(best) > 1.f) continue;
            const auto started = Clock::now();
            const Peak* second = nullptr;
            for (const auto& p : std::span(candidates).subspan(begin, i - begin)) {
                if (!(p.score > 0.f) || (p.start == best.start && p.schedule == best.schedule &&
                    p.affine == best.affine)) continue;
                if (!second || p.score > second->score) second = &p;
            }
            // The proposal is selected on the same audio. Charge the
            // full word alphabet even though just one word is verified
            // per start. Never add the two correlated scores.
            const auto retry_cutoff = detail::carrier_trajectory_cutoff(
                std::max({cutoff, compact_acquisition_energy_cutoff, search.energy_cutoff_for(profile, true)}),
                words - 1);
            const auto first = best;
            for (const Peak* p : {&first, second}) {
                if (!p) continue;
                const auto checked = mfsk->verify_center(mfsk_codes[p->schedule], p->start,
                    p->affine.clock_ppm, p->word, retry_cutoff);
                if (checked.score > retry_cutoff && checked.score > best.score) {
                    best = *p;
                    best.score = checked.score;
                    best.cutoff = retry_cutoff;
                    best.spread = false;
                    best.mfsk_window = detail::mfsk_center_hold;
                }
            }
            record(stats.cpu, started, second ? 2 : 1);
        }
        if (detail::So131Jumps::eligible(profile,search)) {
            // The conditional placement tail is bounded by exp(-log L).
            // Convert the full acquisition cutoff with a Mills-ratio
            // allowance for two jump responses and each track center.
            // The slope selection precedes normalization at every hold.
            const auto z = std::max({cutoff, compact_acquisition_energy_cutoff,
                                     search.energy_cutoff_for(profile,true)});
            const bool tracks = detail::So131Tracks::eligible(profile,search);
            const auto models = 2.f + (tracks ? detail::So131Tracks::centers : 0);
            const float retry_cutoff = std::sqrt(z*z+2.f*std::log(models*2.506629f*(z+1.f/z)));
            const auto started = Clock::now();
            std::size_t work = 0;
            for (std::size_t g=0; g<groups.size(); ++g) {
                auto& best = groups[g].energy;
                // Preserve ordinary and jump admission priority. Never
                // combine multiple scores computed from the same samples.
                for (const bool use_tracks : {false,true}) {
                    if (ratio(best)>1.f || (use_tracks && !tracks)) break;
                    for (std::size_t j=g ? ends[g-1] : 0; j<ends[g]; ++j) {
                        if (stop.stop_requested()) throw DspCancelled("Matrix acquisition cancelled.");
                        const auto& p = candidates[j];
                        const auto& code = mfsk_codes[p.schedule];
                        const auto hit = use_tracks ?
                            mfsk->score_tracks(code,p.start,p.affine.clock_ppm,retry_cutoff) :
                            mfsk->score_jumps(code,p.start,p.affine.clock_ppm,retry_cutoff);
                        work += hit.work;
                        if (hit.score > retry_cutoff && hit.score > best.score) {
                            best = p;
                            best.word = hit.word;
                            best.score = hit.score;
                            best.cutoff = retry_cutoff;
                            best.so131_jumps = !use_tracks;
                            best.so131_tracks = use_tracks;
                            best.mfsk_window = 0;
                        }
                    }
                }
            }
            record(stats.cpu,started,work);
        }
        if (phase_retry) {
            // The phase scorer charges every word and common-phase
            // direction through a conditional Chernoff bound. Convert
            // the remaining Gaussian-tail allowance conservatively.
            const float z = cutoff;
            const float retry_cutoff = std::sqrt(z*z + 2.f * std::log(2.506629f * (z + 1.f/z)));
            const auto started = Clock::now();
            std::size_t work = 0;
            for (std::size_t g = 0; g < groups.size(); ++g) {
                if (ratio(groups[g].energy) > 1.f) continue;
                auto& best = groups[g].coherent;
                for (std::size_t j = g ? ends[g-1] : 0; j < ends[g]; ++j) {
                    if (stop.stop_requested()) throw DspCancelled("Matrix phase scoring cancelled.");
                    const auto& p = candidates[j];
                    const auto hit = mfsk->score_phase(mfsk_codes[p.schedule], p.start,
                                                       p.affine.clock_ppm, retry_cutoff);
                    work += hit.work;
                    if (hit.work && hit.score > best.score) {
                        best = p;
                        best.word = hit.word;
                        best.window = tones;
                        best.score = hit.score;
                        best.cutoff = retry_cutoff;
                    }
                }
            }
            if (work) {
                record(stats.coherent, started, work);
                stats.coherent_route = "CPU MFSK scheduled phases";
            }
        }
        if (!aligned) return groups.front();
        // A prior cannot veto a broad decision. Only try the predicted
        // continuation timing and the strongest ordinary timing after a
        // miss. Charge all possible timing/clock selections for the retry.
        const auto bins = mfsk->tracking_bins();
        if (!bins || !aligned || !open || candidates.empty() || ratio(result.energy) > 1.f) return result;
        const auto retry_cutoff = detail::carrier_trajectory_cutoff(
            std::max({cutoff, compact_acquisition_energy_cutoff, search.energy_cutoff_for(profile, true)}),
            candidates.size());
        const auto retry = [&](Peak peak) {
            const auto& code = mfsk_codes[peak.schedule];
            const auto projection = Clock::now();
            const auto first = std::max(peak.start, origin);
            const auto samples = aperture(first, *ready_through() - first);
            const auto projected = mfsk->project_prediction(profile, code, samples, peak.start,
                                                            peak.affine.clock_ppm, stop, first - peak.start);
            record(stats.projection, projection, profile.tone_count() * profile.mfsk_looks);
            ++stats.host_projection_assignments;
            if (!projected) return;
            const auto begin = Clock::now();
            const auto best = mfsk->score_prediction(code, retry_cutoff);
            record(stats.cpu, begin, words);
            if (best.score > retry_cutoff) {
                peak.word = best.word;
                peak.score = best.score;
                peak.cutoff = retry_cutoff;
                peak.mfsk_tracking_bins = bins;
                result.energy = peak;
            }
        };
        // The tracked UTC interval can straddle two address buckets.
        for (const auto& peak : candidates) {
            if (peak.start != next || peak.affine.clock_ppm != tracked_clock_ppm) continue;
            retry(peak);
            if (result.energy.mfsk_tracking_bins) return result;
        }
        if (result.energy.start != next || result.energy.affine.clock_ppm != tracked_clock_ppm)
            retry(result.energy);
        return result;
    }

    SearchPeaks score(std::uint64_t start, unsigned count, std::stop_token stop) {
        if (mfsk) return score_mfsk(start, count, stop);
        if (!profile.packed() || schedules.size() == 1) {
            timing_phase = phase_of(0);
            return score_phase(start, count, stop);
        }
        SearchPeaks result;
        score_packed(start, count, stop, {std::span(&result, 1), count});
        return result;
    }

    void score_packed(std::uint64_t start, unsigned count, std::stop_token stop, CoarseGroups groups) {
        std::vector<std::size_t> eligible;
        for (const auto pair : start_addresses(start, count, 0, true))
            eligible.push_back(phase_of(pair.address));
        std::ranges::sort(eligible);
        eligible.erase(std::unique(eligible.begin(), eligible.end()), eligible.end());
        for (std::size_t g = 0; g < groups.results.size(); ++g)
            groups.results[g].energy.start = start + g * groups.starts_per_group * aperture_step;
        // Keep opposing drift trials together to reuse their interpolation.
        if (!search.coarse_group_batching || search.drift_trial_hz_per_second) {
            for (const auto phase : eligible) {
                timing_phase = phase;
                merge_trials(groups.results.front(), score_phase(start, count, stop));
            }
            return;
        }

        // In physical slot order each retune moves monotonically through
        // the word. Adjacent candidate grids usually change only one group.
        // Keep one tile, visiting all phases before changing the clock.
        // Merge in the original phase order for deterministic ties.
        const auto layout = profile.dwell_layout();
        std::vector<std::size_t> order;
        for (std::size_t i = 0; i < eligible.size(); ++i) order.push_back(i);
        std::ranges::sort(order, {}, [&](auto i) { return layout.phase(eligible[i] * address_stride); });
        const auto size = groups.results.size();
        std::vector<SearchPeaks> peaks(eligible.size() * size);
        std::array<SearchPeaks, max_coarse_groups> trial_peaks;
        const auto trial = std::span(trial_peaks).first(size);
        const auto visit = [&](float ppm) {
            for (auto i : order) {
                timing_phase = eligible[i];
                score_tile(start, count, stop, {ppm, 0.f}, false,
                           {trial, groups.starts_per_group, 0, i != order.front()});
                for (std::size_t g = 0; g < size; ++g) {
                    auto& best = peaks[i * size + g];
                    if (ppm == 0.f) best = trial[g];
                    else merge_trials(best, trial[g]);
                }
            }
        };
        visit(0.f);
        if (search.clock_trial_ppm) {
            visit(-search.clock_trial_ppm);
            visit(search.clock_trial_ppm);
        }
        for (std::size_t i = 0; i < peaks.size(); ++i) merge_trials(groups.results[i % size], peaks[i]);
    }

    SearchPeaks score_phase(std::uint64_t start, unsigned count, std::stop_token stop) {
        SearchPeaks result;
        score_trials(start, count, stop, {std::span(&result, 1), count, 0});
        if (search.helper_assistance) {
            const auto measured = Clock::now();
            const auto support = profile.packed() ? word_support(timing_phase * address_stride) : block;
            const auto samples = std::min<std::size_t>(support, 2 * sample_rate);
            const auto estimate = estimate_helper(aperture(start, samples), search.carrier_radius_hz, stop);
            stats.helper_carrier_hz = estimate ? std::optional(estimate->carrier_hz) : std::nullopt;
            stats.helper_observed_through = start + samples;
            std::size_t aided_units = 0;
            // The Helper can contribute an extra frequency hypothesis when
            // independent DATA evidence has not admitted the group. It never
            // supplies a time or an address, or overrides passing DATA.
            if (estimate && ratio(result.energy) <= 1 && ratio(result.coherent) <= 1 &&
                ratio(result.statistical) <= 1) {
                if (tile_affine != Affine{} || projected_matrix)
                    project(start, count, stop, {}, true);
                const double carrier = estimate->carrier_hz;
                const int bin = int(std::lround(carrier / bin_hz));
                const auto residual = carrier - bin * double(bin_hz);
                const auto pairs = start_addresses(start, count);
                std::vector<detail::CoherentMaximum> aided(pairs.size());
                energy_search.parallel(aided.size(), stop, [&](std::size_t i) {
                    const auto [row, address] = pairs[i];
                    aided[i] = detail::score_coherent(tile.complex, {row, address * tones, bin, tile.stride},
                        schedules[address].tones, profile.tone_samples(), {residual, 0, 0});
                });
                aided_units = aided.size() * words;
                for (std::size_t i = 0; i < aided.size(); ++i) {
                    const auto& candidate = aided[i];
                    if (!candidate.window) continue;
                    const auto [row, address] = pairs[i];
                    const Peak peak{start + std::uint64_t(row) * aperture_step, address,
                        candidate.word, candidate.window, carrier, candidate.score, aided_coherent_cutoff,
                        false, 0, {}, false, true};
                    if (ratio(peak) > 1 && ratio(peak) > ratio(result.coherent)) result.coherent = peak;
                }
            }
            record(stats.helper, measured, aided_units);
        }
        return result;
    }

    Peak refine(Peak peak, std::stop_token stop, bool separate = false) {
        // Keep the admitted word and branch. This fit uses nothing outside the
        // bounded local observed support. It adjusts display/tracking, not the
        // whole-search decision. Only DATA decisions can steer the calendar.
        if (mfsk || long_power || fixed_timing || peak.affine != Affine{} || peak.restart_tone) return peak;
        const auto started_timing = Clock::now();
        constexpr int frequency_steps = 6;
        const auto first = peak.start - std::min<std::uint64_t>(fit_radius, peak.start - origin);
        const auto last = peak.start + fit_radius;
        // Held-tone DATA can pass with a partially overlapping word. Fit the
        // admitted word's timing with the same short coherent support used by
        // its power detector. A full-hold coherent fit can favor a fade or
        // the wrong carrier on a dispersed channel.
        const bool power_admission = !peak.window && !peak.statistical;
        const bool short_cells = profile.cells_per_tone > 1 && (power_admission || search.clock_tolerance_ppm > 0);
        const auto step_samples = short_cells ? aperture_step : 1u;
        const auto n = std::size_t((last - first) / step_samples + 1);
        const auto last_offset = (n - 1) * step_samples;
        const auto& schedule = schedules[peak.schedule];
        std::array<float, 2 * frequency_steps + 1> energies{};
        std::array<unsigned, energies.size()> arrivals{};
        const auto tone_length = profile.tone_samples();
        // In near/far overlap a raw fit can follow a loud coincident bin
        // off by a whole tone. Fit the confirmed weak component instead.
        double mean = 0;
        if (separate) {
            const auto support = word_support(schedule.ordinal);
            for (auto sample : aperture(peak.start, support)) mean += std::norm(sample);
            mean /= support;
        }
        // A raw timing fit can follow pilot leakage by a whole tone even
        // after a correct DATA decision. Condition the observed word and
        // its timing margins once for all frequency trials. A truncated
        // margin may leave a partial cell. Fit the last full cell from
        // the original input to avoid subtracting twice in the overlap.
        std::vector<Sample> conditioned;
        if (!separate && manual_guard_enabled()) {
            using Guard = detail::ManualGuardProjection;
            const auto source = aperture(first, word_support(schedule.ordinal) + last_offset);
            for (std::size_t i = 0; i < source.size(); i += cell_samples) {
                if (stop.stop_requested()) throw DspCancelled("Matrix reception stopped.");
                const auto offset = std::min(i, source.size() - cell_samples);
                const auto cell = source.subspan(offset).first<cell_samples>();
                const auto blend = Guard::strength(cell);
                if (!(blend > 0.f)) continue;
                if (conditioned.empty()) conditioned.assign(source.begin(), source.end());
                auto output = std::span(conditioned).subspan(offset).first<cell_samples>();
                if (offset != i) std::ranges::copy(cell, output.begin());
                Guard::subtract(output, blend);
            }
        }
        energy_search.parallel(energies.size(), stop, [&](std::size_t fi) {
            const double f = peak.frequency + (int(fi) - frequency_steps) * .25;
            if (std::abs(f) > search.carrier_radius_hz + bin_hz / 2) return;
            std::vector<double> power(n);
            std::vector<std::complex<double>> prefix(tone_length + last_offset + 1);
            const auto cell_stride = cell_samples / step_samples;
            std::vector<double> cell_power(short_cells ? n + (profile.cells_per_tone - 1) * cell_stride : 0);
            for (unsigned slot = 0; slot < tones; ++slot) {
                const auto position = schedule.tones[slot].position[peak.word];
                const auto step = std::polar(1., -tau * ((first_bin + int(position)) * double(spacing_hz) + f) /
                                                     sample_rate);
                std::complex<double> rotation = 1.;
                const auto offset = profile.tone_offset(slot, schedule.ordinal);
                const auto data = conditioned.empty() ? aperture(first + offset, tone_length + last_offset) :
                    std::span<const Sample>(conditioned).subspan(offset, tone_length + last_offset);
                for (std::size_t i = 0; i < data.size(); ++i) {
                    auto sample = std::complex<double>(data[i]);
                    if (mean > 0) sample *= std::norm(sample) / mean - 1.;
                    prefix[i + 1] = prefix[i] + sample * rotation;
                    rotation *= step;
                }
                if (!short_cells) {
                    for (std::size_t i = 0; i < n; ++i)
                        power[i] += std::norm(prefix[i + tone_length] - prefix[i]);
                    continue;
                }
                for (std::size_t i = 0; i < cell_power.size(); ++i) {
                    const auto sample = i * step_samples;
                    cell_power[i] = std::norm(prefix[sample + cell_samples] - prefix[sample]);
                }
                for (std::size_t phase = 0; phase < std::min<std::size_t>(n, cell_stride); ++phase) {
                    double held_power = 0.;
                    for (unsigned cell = 0; cell < profile.cells_per_tone; ++cell)
                        held_power += cell_power[phase + cell * cell_stride];
                    power[phase] += held_power;
                    for (std::size_t i = phase + cell_stride; i < n; i += cell_stride) {
                        held_power += cell_power[i + (profile.cells_per_tone - 1) * cell_stride] -
                                      cell_power[i - cell_stride];
                        power[i] += held_power;
                    }
                }
            }
            const auto best = std::max_element(power.begin(), power.begin() + n);
            energies[fi] = *best;
            arrivals[fi] = unsigned(best - power.begin());
        });
        const auto best = std::max_element(energies.begin(), energies.end());
        if (*best > 0) {
            const auto fi = std::size_t(best - energies.begin());
            peak.start = first + std::uint64_t(arrivals[fi]) * step_samples;
            peak.frequency += (int(fi) - frequency_steps) * .25;
        }
        record(stats.timing, started_timing, energies.size() * n);
        return peak;
    }

    std::vector<DetectorRow> detector(const Peak& peak, std::stop_token stop) {
        if (peak.sub9_evidence == Sub9Evidence::contrast) prepare_sub9_contrast(stop);
        if (peak.sub9_evidence == Sub9Evidence::noise_weighted) prepare_sub9_noise_weighted(stop);
        std::vector<DetectorRow> rows(std::min(tones, 512u));
        const auto& schedule = schedules[peak.schedule];
        const auto start_row = (peak.start - projected_group_start) / projected_start_step;
        const int initial_shift = search.long_diffuse_translations ? 0 : static_cast<int>(std::lround(peak.frequency / bin_hz));
        // Both planes must use the winning trajectory's corrected bins. The
        // power display keeps the narrow projection, while evidence uses the
        // aperture (narrow or spread) that supplied the decision.
        const auto* moving = peak.long_wander_path ? &long_wander->lanes.front() : nullptr;
        const auto& power = moving ? moving->energy : (long_power ? tile.energy : tile.observed);
        const auto& evidence = moving ? (peak.spread ? moving->spread : moving->energy) :
            peak.sub9_evidence == Sub9Evidence::noise_weighted ? tile.noise_weighted :
            peak.sub9_evidence == Sub9Evidence::contrast ? (peak.spread ? tile.contrast_spread : tile.contrast_energy) :
            (peak.spread ? tile.spread : tile.energy);
        energy_search.parallel(rows.size(), stop, [&](std::size_t index) {
            const auto slot = index + tones - rows.size();
            const auto offset = (start_row + slot * tile.stride) * projection_bins;
            const auto display_offset = moving ? slot * projection_bins : offset;
            const int shift = peak.restart_tone && slot >= peak.restart_tone ? peak.restart_shift : initial_shift;
            std::array<float, projection_bins> restart_spread;
            if (peak.restart_tone && peak.spread)
                spread_power(std::span(tile.energy).subspan(offset, projection_bins), restart_spread,
                             *search.carrier_restart_bins, SpreadAperture::flat);
            auto& display = rows[index];
            for (unsigned p = 0; p < grid_positions; ++p) {
                const auto physical_bin = fft_bin(p, shift);
                const auto bin = display_offset + physical_bin;
                display.power_db[p] = 10.f * std::log10(std::max(1.e-8f, power[bin]));
                display.evidence[p] = (peak.restart_tone && peak.spread ? restart_spread[physical_bin] : evidence[bin]) / power_cap;
            }
            const auto& tone = schedule.tones[slot];
            display.position = tone.position[peak.word];
            if (long_power) {
                display.raw_phase = display.corrected_phase = std::numeric_limits<float>::quiet_NaN();
                return;
            }
            const auto value = tile.complex[offset + fft_bin(unsigned(display.position), shift)];
            display.raw_phase = std::arg(value);
            const auto phase_slot = profile.guarded_hops() ? slot % profile.tones_per_hop() : slot;
            const auto correction = tau / sample_rate *
                ((first_bin + int(display.position)) * double(spacing_hz) * peak.fractional_arrival -
                 peak.frequency * double(tone.phase_group_offset + phase_slot * profile.tone_samples()));
            display.corrected_phase = std::arg(value * undo_phase[tone.phase_quarters] * Sample(std::polar(1., correction)));
        });
        return rows;
    }

    unsigned acquisition_starts() const {
        auto starts = confirming_short_acquisition ? profile.short_ssb_confirmation_starts() : group_starts;
        if (short_acquisition)
            starts = static_cast<unsigned>(std::min<std::uint64_t>(starts,
                (short_acquisition->end - next) / aperture_step));
        if (!search.acquisition_window_samples) return starts;
        const auto age = next - acquisition_origin;
        if (age > *search.acquisition_window_samples) return 0;
        return unsigned(std::min<std::uint64_t>(starts,
            (*search.acquisition_window_samples - age) / aperture_step + 1));
    }

    std::optional<std::uint64_t> ready_through() const {
        if (!aligned) {
            const auto starts = acquisition_starts();
            if (!starts) return std::nullopt;
            return next + acquisition_support() + std::uint64_t(starts - 1) * aperture_step + fit_radius + clock_support;
        }
        const auto support = word_support(ordinal);
        if (fixed_timing) return next + support;
        return next + support + track_steps * aperture_step + fit_radius + clock_support;
    }

    bool ready() const {
        const auto support = ready_through();
        return support && received >= *support;
    }

    void trim() {
        if (long_power) return;
        const std::size_t retain = track_steps * aperture_step + fit_radius + left_support;
        const auto oldest = aligned ? next : oldest_aperture();
        if (oldest <= origin + retain) return;
        const auto remove = static_cast<std::size_t>(oldest - origin - retain);
        // Move a long coded word in batches, never once per short start.
        if (mfsk && remove < 4u * profile.iq_rate()) return;
        if (!mfsk || mfsk->retain_iq(profile, search))
            input.erase(input.begin(), input.begin() + remove);
        if (flat_scope) flat_scope->erase(flat_scope->begin(), flat_scope->begin() + remove);
        origin += remove;
        std::erase_if(prefetched_spectra, [&](const auto& entry) {
            if (entry.first >= origin) return false;
            if (!entry.second.consumed) ++stats.projection_prefetch_unused;
            return true;
        });
    }

    void capture_tone_scope(Receipt& receipt, const Peak& peak, std::stop_token stop) {
        const auto& schedule = schedules[peak.schedule];
        const auto clock_scale = 1. + peak.affine.clock_ppm * 1.e-6;
        const auto available_end = std::min(receipt.scored_through, origin + input.size());
        const auto timebase = ScopeTimebase::from_profile(profile);
        receipt.scope_carrier_hz = physical_frequency(peak.frequency);
        receipt.scope_tones.resize(schedule.tones.size());
        std::vector<std::complex<double>> projected(schedule.tones.size());
        energy_search.parallel(schedule.tones.size(), stop, [&](std::size_t slot) {
            const auto nominal_onset = (width > 1 ? mfsk_codes[peak.schedule].tones[slot].offset :
                profile.tone_offset(slot, schedule.ordinal)) + peak.fractional_arrival;
            const auto onset = nominal_onset / clock_scale;
            const auto end = (nominal_onset + profile.tone_samples()) / clock_scale;
            // An input sample belongs to this half-open aperture when its
            // actual integer sample coordinate lies inside the fitted tone.
            const auto offset = static_cast<std::uint64_t>(std::ceil(onset));
            auto& tone = receipt.scope_tones[slot];
            tone.first_sample = peak.start + offset;
            tone.end_sample = peak.start + static_cast<std::uint64_t>(std::ceil(end));
            if (tone.first_sample < origin || tone.end_sample > available_end) return;

            const auto& scheduled = schedule.tones[slot];
            tone.slot = static_cast<unsigned>(slot);
            tone.position = scheduled.position[peak.word];
            if (profile.fhss.enabled()) tone.hop_shift_hz = profile.fhss.shifts_hz[scheduled.fhss_channel];
            tone.expected_phase = detail::keyed_phase_radians(scheduled.phase_quarters);
            tone.if_timebase = timebase;
            // A coded word can span thousands of visits with hundreds
            // of IF cycles each. Retain a resolved, measured two-cycle
            // excerpt at the center of a held visit. Keep the original
            // clock and keyed phase origin for both mixers.
            const auto span = tone.end_sample - tone.first_sample;
            if (mfsk && profile.tone_samples() > 2 * timebase.spacing_samples && span > timebase.spacing_samples) {
                tone.first_sample += (span - timebase.spacing_samples) / 2;
                tone.end_sample = tone.first_sample + timebase.spacing_samples;
                tone.sampled_excerpt = true;
                tone.excerpt_carrier_hz = receipt.scope_carrier_hz;
            }
            const auto observed_offset = tone.first_sample - peak.start;
            const auto data = std::span<const Sample>(flat_scope ? *flat_scope : input)
                .subspan(tone.first_sample - origin, tone.end_sample - tone.first_sample);
            projected[slot] = detail::project_scope_tone(tone, data, {.samples_after_onset = observed_offset - onset,
                .samples_since_word = static_cast<double>(observed_offset), .clock_scale = clock_scale,
                .carrier_hz = physical_frequency(peak.frequency), .drift_hz_per_second = physical_drift(peak.affine.drift),
                .mfsk_excerpt = bool(mfsk)});
        });
        std::erase_if(receipt.scope_tones, [](const ScopeTone& tone) { return tone.position < 0; });

        // RX has an unknown common angle even with carrier and drift removed.
        // Use one phase reference for the word, giving each sufficiently
        // coherent tone one vote regardless of its amplitude. Require
        // evidence from at least a quarter of the scheduled tones before
        // applying a correction to the entire word. The keyed hypothesis
        // stays available in the capture frame without that correction.
        constexpr float minimum_tone_coherence = .5f;
        const auto minimum_phase_tones = (schedule.tones.size() + 3) / 4;
        constexpr double minimum_phase_agreement = .65;
        std::complex<double> common_phase{};
        std::size_t support = 0;
        for (const auto& tone : receipt.scope_tones) {
            if (!(tone.coherence >= minimum_tone_coherence)) continue;
            const auto signal = projected[tone.slot];
            const auto magnitude = std::abs(signal);
            if (!(magnitude > 0)) continue;
            const auto unkey = std::complex<double>(undo_phase[schedule.tones[tone.slot].phase_quarters]);
            common_phase += (signal / magnitude) * unkey;
            ++support;
        }
        if (support >= minimum_phase_tones &&
            std::abs(common_phase) >= minimum_phase_agreement * static_cast<double>(support)) {
            const auto correction = static_cast<float>(-std::arg(common_phase));
            for (auto& tone : receipt.scope_tones) {
                tone.phase_correction = correction;
                tone.phase_alignment_verified = true;
            }
        }
    }

    void capture_long_tone_scope(Receipt& receipt, const Peak& peak, std::stop_token stop) {
        const auto& schedule = schedules[peak.schedule];
        const auto timebase = ScopeTimebase::from_profile(profile);
        const auto tone_samples = profile.tone_samples();
        // Keep snapshots away from the uncertain edges of a scored tone.
        // Leave more than a half-visit interval for the periodic apertures.
        const auto clock_slip = double(block) * search.clock_tolerance_ppm /
                                (1.e6 - search.clock_tolerance_ppm);
        const auto edge = std::min(tone_samples / 8, aperture_step + std::size_t(std::ceil(clock_slip)));
        receipt.scope_carrier_hz = physical_frequency(peak.frequency);
        receipt.scope_tones.reserve(schedule.tones.size());

        const auto* geometry = peak.long_wander_path ? &long_wander->geometry : nullptr;
        const auto* path = geometry ? &geometry->paths[peak.long_wander_path - 1] : nullptr;
        // Integrate the same piecewise carrier corrections used for scoring.
        // This keeps a single mixer phase reference through the word, even
        // though rolling power cannot verify the received phase alignment.
        std::vector<double> shift_area;
        if (path) {
            const auto sections = geometry->sections_per_tone;
            shift_area.resize(geometry->rows());
            double area = 0.;
            for (std::size_t row = 0; row < shift_area.size(); ++row) {
                const auto part = row % sections;
                const auto length = (geometry->cell_edges[part + 1] - geometry->cell_edges[part]) * cell_samples;
                shift_area[row] = area;
                area += double(path->offsets[row]) * length;
            }
        }
        for (std::size_t slot = 0; slot < schedule.tones.size() && !stop.stop_requested(); ++slot) {
            const auto tone_offset = profile.tone_offset(slot, schedule.ordinal);
            const auto onset = peak.start + tone_offset;
            const auto end = std::min(onset + tone_samples - edge, receipt.scored_through);
            if (end <= onset + edge) break;
            const auto* excerpt = long_scope->latest(onset + edge, end);
            if (!excerpt) continue;

            const auto clip_offset = excerpt->first_sample - onset;
            auto carrier = peak.restart_tone && slot >= peak.restart_tone ?
                physical_frequency(peak.restart_shift * bin_hz) : receipt.scope_carrier_hz;
            double carrier_phase_offset = 0.;
            if (path) {
                const auto& edges = geometry->cell_edges;
                const auto cell = (clip_offset + excerpt->captured / 2) / cell_samples;
                const auto part = std::ranges::upper_bound(edges, cell) - edges.begin() - 1;
                const auto row = slot * geometry->sections_per_tone + part;
                const auto shift = path->offsets[row];
                const auto section_start = tone_offset + std::size_t(edges[part]) * cell_samples;
                const auto physical_bin_hz = physical_frequency(bin_hz);
                carrier += shift * physical_bin_hz;
                carrier_phase_offset = (shift_area[row] - double(shift) * section_start) * physical_bin_hz /
                                       profile.iq_rate_hz();
            }

            const auto& scheduled = schedule.tones[slot];
            auto& tone = receipt.scope_tones.emplace_back();
            tone.first_sample = excerpt->first_sample;
            tone.end_sample = excerpt->first_sample + excerpt->captured;
            tone.slot = static_cast<unsigned>(slot);
            tone.position = scheduled.position[peak.word];
            if (profile.fhss.enabled()) {
                const auto hop = (tone_offset + clip_offset) / profile.dwell_samples();
                tone.hop_shift_hz = fhss_shifts(profile, key, schedule.ordinal, schedule.utc_opening, hop, 1).front();
            }
            tone.expected_phase = detail::keyed_phase_radians(scheduled.phase_quarters);
            tone.if_timebase = timebase;
            tone.sampled_excerpt = true;
            tone.excerpt_carrier_hz = carrier;
            detail::project_scope_tone(tone, std::span(excerpt->samples).first(excerpt->captured),
                {.samples_after_onset = double(clip_offset), .samples_since_word = double(tone_offset + clip_offset),
                 .carrier_hz = carrier, .carrier_phase_offset_cycles = carrier_phase_offset});
        }
    }

    void capture_detector(Receipt& receipt, const Peak& winner, const Peak& alternate,
                          std::uint64_t start, unsigned count, std::stop_token stop) {
        if (long_power) {
            if (projected_diffuse_plane != winner.long_diffuse_plane)
                project_long(start, count, stop, winner.long_diffuse_plane);
            if (winner.long_wander_path) {
                const auto timing = unsigned((winner.start - projected_group_start) / projected_start_step);
                collect_long_wander_rows(winner.start, timing, stop);
                auto& lane = long_wander_lane(0);
                correct_long_wander(long_wander->geometry.paths[winner.long_wander_path - 1], lane.energy, lane.spread);
            }
            receipt.detector = detector(winner, stop);
            return;
        }
        // Four float extrema per bin keep the optional per-receipt payload at
        // or below the former 1,024 complex-sample excerpt (8 KiB).
        constexpr std::size_t max_scope_bins = 512;
        // A compact HF bank retains only the FFT overlap in input.
        // It is not a recording at the logical group origin.
        const auto available_end = mfsk && !mfsk->retain_iq(profile, search) ? origin : origin + input.size();
        const auto scope_start=std::max(receipt.first_sample,origin);
        const auto requested_end=receipt.first_sample+word_support(receipt.ordinal);
        const auto scope_end=std::min({requested_end,receipt.scored_through,available_end});
        receipt.scope_first_sample = scope_start;
        receipt.scope_sample_count=scope_end>scope_start?scope_end-scope_start:0;
        receipt.scope_iq.clear();
        if(receipt.scope_sample_count) {
            const auto bin_count=static_cast<std::size_t>(std::min<std::uint64_t>(max_scope_bins,receipt.scope_sample_count));
            receipt.scope_iq.resize(bin_count);
            const auto* scope=(flat_scope ? *flat_scope : input).data()+(scope_start-origin);
            for(std::size_t bin=0;bin<bin_count;++bin) {
                const auto first=bin*receipt.scope_sample_count/bin_count;
                const auto last=(bin+1)*receipt.scope_sample_count/bin_count;
                if (mfsk) {
                    receipt.scope_iq[bin] = mfsk->scope_bin(scope_start + first, {scope + first, scope + last});
                    continue;
                }
                auto& envelope=receipt.scope_iq[bin];
                for(auto i=first;i<last;++i) {
                    const auto& sample=scope[i];
                    if(std::isfinite(sample.real())) {
                        envelope.i_min=std::min(envelope.i_min,sample.real());
                        envelope.i_max=std::max(envelope.i_max,sample.real());
                    }
                    if(std::isfinite(sample.imag())) {
                        envelope.q_min=std::min(envelope.q_min,sample.imag());
                        envelope.q_max=std::max(envelope.q_max,sample.imag());
                    }
                }
            }
        }
        if (mfsk) {
            receipt.detector = mfsk->detector(profile, mfsk_codes[winner.schedule], winner.word,
                                               winner.start, winner.affine.clock_ppm, winner.mfsk_tracking_bins != 0,
                                               winner.mfsk_window);
            return;
        }
        const bool admitted = receipt.decision == Decision::data;
        const auto retains = [&](const Peak& peak) {
            timing_phase = phase_of(peak.schedule);
            if (timing_phase != projected_phase || tile_affine != peak.affine ||
                peak.start < projected_group_start || !projected_start_step)
                return false;
            const auto offset = peak.start - projected_group_start;
            return offset % projected_start_step == 0 && offset / projected_start_step < projected_group_count;
        };
        if (!retains(winner) || (admitted && projected_matrix))
            project(start, count, stop, winner.affine, admitted);
        receipt.detector = detector(winner, stop);
        if (std::isfinite(alternate.score)) {
            if (!retains(alternate)) project(start, count, stop, alternate.affine);
            receipt.alternate = DetectorTrack{detector(alternate, stop), alternate.start,
                physical_frequency(alternate.frequency), alternate.affine.clock_ppm, physical_drift(alternate.affine.drift),
                alternate.score, alternate.cutoff, alternate.window, alternate.statistical, alternate.helper_aided};
        }
    }

    std::uint64_t reopening_start(std::uint64_t boundary) const {
        // Allow one additional word of sample-clock slip around the
        // physical end of quiet. The next UTC message can start immediately.
        const auto ppm = std::max(search.clock_trial_ppm, search.clock_tolerance_ppm);
        const auto slip = double(block) * ppm / (1.e6 - ppm);
        const auto steps = track_steps + std::uint64_t(std::ceil(slip / aperture_step));
        return boundary - std::min(boundary - origin, steps * aperture_step);
    }

    void commit_group(std::uint64_t start, unsigned count, const SearchPeaks& peaks,
                      std::vector<Receipt>& receipts, std::stop_token stop) {
        if (stop.stop_requested()) throw DspCancelled("Matrix reception stopped.");
        const auto support_end = start + acquisition_support() + std::uint64_t(count - 1) * aperture_step +
                                 (fixed_timing ? 0 : fit_radius + clock_support);
        const auto retain_maximum = [](std::optional<float>& maximum, float score) {
            if (std::isfinite(score) && (!maximum || score > *maximum)) maximum = score;
        };
        if (!peaks.energy.keyed_placement && std::isfinite(peaks.energy.score) &&
            (!stats.energy_maximum || peaks.energy.score > *stats.energy_maximum)) {
            stats.energy_maximum = peaks.energy.score;
            stats.energy_maximum_cutoff = peaks.energy.cutoff;
        }
        retain_maximum(stats.coherent_maximum, peaks.coherent.score);
        retain_maximum(stats.statistical_maximum, peaks.statistical.score);
        retain_maximum(stats.long_wander_maximum, peaks.wander.score);
        stats.long_wander_maximum_bounded |= peaks.wander.carrier_score_bounded;
        const auto& energy = ratio(peaks.wander) > ratio(peaks.energy) ? peaks.wander : peaks.energy;
        const auto& phase_best = ratio(peaks.statistical) > ratio(peaks.coherent) ? peaks.statistical : peaks.coherent;
        const bool phase_admission = ratio(energy) <= 1 && ratio(phase_best) > 1;
        // Complete all configured branches before assigning either absence or DATA.
        // A single-tone dwell has no phase pair to score. Its completed
        // energy search still establishes both DATA and physical quiet.
        const bool scored = (mfsk || long_power || profile.sub9() || profile.single_tone_dwell() ||
                             peaks.coherent.window) && std::isfinite(energy.score);
        const auto& primary = phase_admission ? phase_best : energy;
        const auto recovered = scored && !mfsk ? recover_overlap(start, count, primary, stop) : Peak{};
        const auto& winner = ratio(primary) <= 1 && recovered.keyed_placement ? recovered : primary;
        const auto& alternate = phase_admission ? energy : phase_best;
        const bool admitted = scored && ratio(winner) > 1.f;
        auto peak = winner;
        if (recovered.keyed_placement) peak.start = recovered.start;
        if (admitted) peak = refine(peak, stop, recovered.keyed_placement);
        const auto& schedule = schedules[peak.schedule];
        Receipt receipt;
        receipt.ordinal = schedule.ordinal;
        receipt.address_step = address_stride;
        receipt.address_mode = profile.address_mode;
        receipt.acquired = profile.address_mode == AddressMode::utc && !aligned && admitted;
        // Quiet commits against the prediction. In acquisition, the
        // observed candidate is for inspection without a public slot.
        receipt.first_sample = admitted || !aligned ? peak.start : next;
        receipt.score_first_sample = winner.start;
        if (mfsk && winner.start < origin) receipt.missing_prefix_samples = origin - winner.start;
        receipt.mfsk_depth = width;
        receipt.so131_jumps = winner.so131_jumps;
        receipt.so131_tracks = winner.so131_tracks;
        if (width > 1) receipt.mfsk_lane = lane;
        receipt.scored_through = profile.packed() ?
            start + word_support(schedule.ordinal) + std::uint64_t(count - 1) * aperture_step +
                (fixed_timing ? 0 : fit_radius + clock_support) : support_end;
        receipt.scored_through = std::max(receipt.scored_through, decision_floor);
        receipt.carrier_hz = physical_frequency(winner.frequency);
        if (profile.fhss.enabled()) receipt.fhss_tracking_bins = winner.mfsk_tracking_bins;
        else receipt.satellite_tracking_bins = winner.mfsk_tracking_bins;
        if (mfsk && (!admitted || winner.so131_jumps || winner.so131_tracks)) mfsk->forget_frequency();
        if (admitted && mfsk && !winner.so131_jumps && !winner.so131_tracks && search.wide_offset_guard_hz > 0 && mfsk->retain_iq(profile, search)) {
            const auto first = std::max(peak.start, origin);
            receipt.carrier_hz = mfsk->carrier(profile, mfsk_codes[peak.schedule], peak.word,
                std::span(input).subspan(first - origin), peak.start, peak.affine.clock_ppm, stop,
                peak.mfsk_window, first - peak.start);
            peak.frequency = receipt.carrier_hz / frequency_scale;
        }
        if (winner.restart_tone) {
            receipt.carrier_restart_tone = winner.restart_tone;
            receipt.carrier_after_restart_hz = physical_frequency(winner.restart_shift * bin_hz);
        }
        receipt.drift_hz_per_second = physical_drift(winner.affine.drift);
        if (winner.long_wander_path) {
            const auto& path = long_wander->geometry.paths[winner.long_wander_path - 1];
            receipt.section_tracked_carrier = true;
            receipt.carrier_wander_hz = physical_frequency(path.amplitude_hz);
            receipt.carrier_wander_phase_radians = path.phase;
            receipt.carrier_hz += path.center_delta_hz;
            if (path.drift_hz_per_second) {
                receipt.drift_hz_per_second = profile.wide_offset_pool() ? path.drift_hz_per_second :
                    physical_drift(path.drift_hz_per_second);
                // Match the affine report's origin convention for a ramp.
                receipt.carrier_hz -= .5 * block / profile.iq_rate_hz() * receipt.drift_hz_per_second;
            }
        }
        receipt.clock_ppm = winner.affine.clock_ppm;
        receipt.score = peak.score;
        receipt.cutoff = peak.cutoff;
        if (admitted && &winner == &peaks.coherent) receipt.coherent_opening = peaks.coherent_opening;
        receipt.keyed_placement = peak.keyed_placement;
        receipt.carrier_score_bounded = !admitted && peaks.wander.carrier_score_bounded;
        receipt.spread = peak.spread;
        receipt.coherent_window = peak.window;
        receipt.statistical = peak.statistical;
        receipt.helper_aided = peak.helper_aided;
        receipt.nominal_shift_hz = profile.nominal_shift_hz;
        receipt.receive_audio_center_hz = profile.receive_audio_center_hz();
        if (!aligned && !admitted) {
            const auto& previous = stats.acquisition_observation;
            if (search.keep_detector && scored &&
                (!previous || public_sample(support_end) >= previous->scored_through + profile.iq_rate_hz() / 4)) {
                receipt.decision = Decision::uncertain;
                capture_detector(receipt, winner, alternate, start, count, stop);
                publish(receipt);
                stats.acquisition_observation = std::make_shared<Receipt>(std::move(receipt));
            }
            next += std::uint64_t(count) * aperture_step;
            stats.scored_through = std::max(stats.scored_through, support_end);
            trim();
            return;
        }
        stats.acquisition_observation.reset();
        if (admitted) {
            interval_admitted_data = true;
            reopening.reset();
            if (winner.restart_tone) ++stats.carrier_restart_words;
            if (!fixed_timing) retire_prefetch();
            if (!aligned && profile.address_mode == AddressMode::utc &&
                (mfsk || profile.bounded_carrier_scoring() || profile.sub9() || search.carrier_slew_hz_per_second) &&
                exact_calendar && capture_utc) {
                // Preserve the date that established this message across
                // wall-clock steps. A physical discontinuity still resets it.
                const auto first = peak.start >= aperture_step ? peak.start - aperture_step : 0;
                tracked_capture_anchor = capture_anchor(first);
            }
            receipt.decision = Decision::data;
            receipt.payload = static_cast<std::uint16_t>(peak.word ^ schedule.word_mask);
            intact_data_run = !open || (intact_data_run && !quiet);
            aligned = open = true;
            tracked_clock_ppm = peak.affine.clock_ppm;
            quiet = 0;
        } else if (!scored || width > 1) {
            // A missing lane in an admitted block overlaps the other lanes.
            // It cannot certify a physically quiet interval.
            receipt.decision = Decision::uncertain;
            intact_data_run = false;
            quiet = 0;
        } else if (open && ++quiet == search.quiet_slots) {
            receipt.decision = Decision::complete;
            open = false;
            quiet = 0;
            if (!fixed_timing) retire_prefetch();
            // Fresh DATA can arrive out of phase with the old episode.
            // A UTC receiver rebuilds its prior from those new samples.
            if (!fixed_timing) {
                aligned = false;
                tracked_capture_anchor.reset();
            }
        }
        if (bucket_calendar) commit_bucket_address(receipt);
        if (search.keep_detector) capture_detector(receipt, winner, alternate, start, count, stop);
        if (admitted && search.keep_detector && search.keep_tone_scope) {
            if (mfsk) schedules[peak.schedule] = make_schedule(profile, key, schedule.ordinal);
            if (long_scope) capture_long_tone_scope(receipt, peak, stop);
            else capture_tone_scope(receipt, peak, stop);
            if (mfsk) std::vector<Tone>().swap(schedules[peak.schedule].tones);
        }
        if (stop.stop_requested()) throw DspCancelled("Matrix reception stopped.");
        if (!bucket_calendar) {
            if (schedule.ordinal > std::numeric_limits<std::uint64_t>::max() - receipt.address_step)
                throw Error("Matrix ordinal limit reached.");
            ordinal = schedule.ordinal + receipt.address_step;
        }
        search.configured_utc_opening.reset();
        if (width > 1) {
            // Reuse the physical group anchor for subsequent lanes. The
            // receipt calendar stays in logical word order for the codec.
            if (!lane) {
                next = receipt.first_sample;
                group_clock_ppm = tracked_clock_ppm;
            }
            const auto boundary = [&](unsigned i) {
                return next + std::uint64_t(std::llround(i * block / (1. + group_clock_ppm * 1.e-6)));
            };
            receipt.first_sample = boundary(lane);
            receipt.word_end_sample = boundary(lane + 1);
            if (++lane == width) {
                // The first half of even the shortest split train cannot
                // be this short. No longer continuation can follow it.
                singleton = profile.mfsk_terminal_width(width);
                next = receipt.word_end_sample;
                width = 1;
                lane = 0;
            }
        } else {
            next = receipt.first_sample + std::uint64_t(std::llround(
                profile.word_samples(receipt.ordinal) / (1. + tracked_clock_ppm * 1.e-6)));
            receipt.word_end_sample = next;
            // A single ungrouped word is terminal on a grouped profile.
            // Reopen all widths after scored physical quiet.
            singleton = open && (singleton || admitted);
            widths_checked = false;
        }
        if (receipt.decision == Decision::complete && profile.mfsk_message_words) {
            width = profile.mfsk_message_words;
            singleton = false;
        }
        if (receipt.decision == Decision::complete && !fixed_timing) {
            if ((mfsk || long_power || profile.sub9()) && profile.address_mode == AddressMode::utc)
                next = reopening_start(next);
            acquisition_origin = next;
            cursors.fill(next);
            if (reopening && reopening->first == next) {
                // Replay the last rejected group for the detector display,
                // and every group from the first threshold crossing onward.
                for (unsigned d = 0; d < profile.mfsk_layout_count(); ++d)
                    if (reopening->cursor[d] > next)
                        cursors[d] = reopening->cursor[d] - group_starts * aperture_step;
                next = cursors[width - 1];
                if (reopening->maximum > stats.energy_maximum.value_or(0.f)) {
                    stats.energy_maximum = reopening->maximum;
                    stats.energy_maximum_cutoff = reopening->cutoff;
                }
            }
            reopening.reset();
        }
        stats.scored_through = std::max(stats.scored_through, receipt.scored_through);
        receipts.push_back(std::move(receipt));
        trim();
    }

    bool coarse_group_geometry() const {
        return !long_power && search.coarse_group_batching && !search.helper_assistance && !search.fine_phase_search &&
            !search.clock_trial_ppm && !search.drift_trial_hz_per_second && !covariance;
    }

    unsigned ready_groups(unsigned count) const {
        if (long_power) return 1;
        if (mfsk) {
            if (aligned || count != group_starts || !search.coarse_group_batching ||
                (count * aperture_step) % profile.mfsk_history_step()) return 1;
            // Batch only input already in the ring. Never wait for more
            // samples or enlarge the calendar to fill a device tile.
            const auto last = next + (count - 1) * aperture_step;
            const bool utc = profile.address_mode == AddressMode::utc;
            const auto first_menu = utc ? utc_menu(next, last) : AddressMenu{};
            unsigned n = 1;
            // Cap speculative storage independently of the width count.
            // Never reduce a previously admitted four-group batch.
            const auto addresses = utc ? std::max(1u, first_menu.size()) : search.ordinal_count;
            const unsigned trials = count * addresses * profile.mfsk_slopes_for(search.clock_trial_ppm, width);
            const auto limit = std::clamp(4096u / trials, max_coarse_groups, max_mfsk_groups);
            for (; n < limit; ++n) {
                const auto offset = n * count * aperture_step;
                if (received < last + offset + acquisition_support() + fit_radius + clock_support ||
                    (search.acquisition_window_samples &&
                     last + offset - acquisition_origin > *search.acquisition_window_samples) ||
                    (utc && first_menu != utc_menu(next + offset, last + offset))) break;
            }
            return n;
        }
        const bool packed = profile.packed();
        // Clock guidance widens its UTC window with the age of the
        // farthest sample in each group. Preserve those individual windows.
        if (packed && (aligned || !profile.fractional_dwell() || search.clock_sync ||
                       search.drift_trial_hz_per_second)) return 1;
        // Four Sub9 starts share a bounded UTC menu. A larger speculative
        // batch would exceed the menu before scoring its oldest onset.
        if (profile.sub9() && !aligned) return 1;
        if (fixed_timing && coarse_group_geometry()) {
            if (received - next < 2 * block || profile.word_samples(ordinal) != block) return 1;
            if (bucket_calendar) {
                const auto range = *transmit_time;
                return possible_buckets(range).count == 1 && possible_buckets(advance_bucket(range)).count == 1 ? 2 : 1;
            }
            return ordinal <= std::numeric_limits<std::uint64_t>::max() - 2 * address_stride ? 2 : 1;
        }
        if (aligned || count != group_starts) return 1;
        const bool held = profile.cells_per_tone > 1;
        if (!coarse_group_geometry() && ((!held && !packed) || !search.coarse_group_batching || search.helper_assistance ||
            search.fine_phase_search || covariance)) return 1;
        // Each extra held or packed group adds at most count*tones rows. A sparse
        // train with fewer starts than one cell cannot reuse its later cell
        // projections. Allow a wider tile on the nominal long-hold path to
        // cover those overlapping starts, under a fixed row budget.
        const bool sparse_nominal_hold = profile.cells_per_tone >= 16 && tones == 256 &&
                                         !search.clock_trial_ppm && !search.drift_trial_hz_per_second;
        const auto row_limit = sparse_nominal_hold ? 4096u : 2048u;
        const auto maximum = (held || packed) ? std::clamp(row_limit / (count * tones), 1u, max_coarse_groups) : 2u;
        auto groups = 1u;
        for (; groups < maximum; ++groups) {
            const auto latest_start = next + ((groups + 1) * count - 1) * aperture_step;
            if (received < latest_start + acquisition_support() + fit_radius + clock_support ||
                (search.acquisition_window_samples && latest_start - acquisition_origin > *search.acquisition_window_samples))
                break;
        }
        return groups;
    }

    void commit_short_acquisition(std::uint64_t start, unsigned count, const SearchPeaks& peaks,
                                  std::vector<Receipt>& receipts, std::stop_token stop) {
        const auto best = [](const SearchPeaks& candidate) -> const Peak& {
            return ratio(candidate.wander) > ratio(candidate.energy) ? candidate.wander : candidate.energy;
        };
        if (!confirming_short_acquisition) {
            if (ratio(best(peaks)) > 1.f) {
                // A partial word can pass under a different UTC address before
                // the true onset is scoreable. Recheck the nearby starts first.
                confirming_short_acquisition = true;
                if (acquisition_starts() > count) return;
                confirming_short_acquisition = false;
            }
            commit_group(start, count, peaks, receipts, stop);
            return;
        }

        if (!short_acquisition) {
            short_acquisition = ShortAcquisition{start, start + profile.short_ssb_confirmation_history(), count, peaks, schedule_menu};
        } else if (ratio(best(peaks)) > ratio(best(short_acquisition->peaks))) {
            *short_acquisition = {start, short_acquisition->end, count, peaks, schedule_menu};
        }
        const auto& candidate = *short_acquisition;
        const auto& peak = best(candidate.peaks);
        const auto boundary = start + count * std::uint64_t(aperture_step);
        // A strong interior peak can finish the comparison early. A weaker
        // peak keeps its original cutoff and can win after the bounded scan.
        // End the scan well before a full word of new start opportunities, so
        // a stronger continuation does not displace the opening word.
        constexpr float early_confirmation_ratio = 1.5f;
        const bool well_supported = ratio(peak) >= early_confirmation_ratio &&
            boundary - peak.start >= profile.tone_samples();
        if (!well_supported && ratio(peak) > 1.f) {
            next = boundary;
            if (acquisition_starts()) return;
        }

        const auto selected = std::exchange(short_acquisition, std::nullopt);
        confirming_short_acquisition = false;
        if (selected->start != start) {
            prepare(selected->menu, stop);
            if (search.keep_detector) project_long(selected->start, selected->count, stop);
        }
        commit_group(selected->start, selected->count, selected->peaks, receipts, stop);
    }

    // A fade can remove the first lane of a *continuation*. Check the
    // other known addresses before admitting any trailing quiet. This
    // never supplies DATA: each lane must still pass its ordinary search.
    bool later_lane_present(std::uint64_t start, unsigned count, std::stop_token stop) {
        if (!open) return false;
        const auto original = schedule_menu;
        auto buckets = transmit_time;
        auto address = ordinal;
        bool present = false;
        for (lane = 1; lane < width; ++lane) {
            if (bucket_calendar) {
                buckets = advance_bucket(*buckets);
                prepare({possible_buckets(*buckets), {}}, stop);
            } else {
                if (address > std::numeric_limits<std::uint64_t>::max() - address_stride) break;
                address += address_stride;
                prepare({{address, 1}, {}}, stop);
            }
            if (ratio(score_mfsk(start, count, stop, {}, true).energy) > 1.f) {
                present = true;
                break;
            }
        }
        lane = 0;
        prepare(original, stop);
        set_mfsk_layout();
        return present;
    }

    // Long interleavers can postpone closure by minutes. A blind search
    // of all the short layouts in one push at closure can then overrun the
    // audio queue even when average service is far faster than real time.
    // Use the wait itself to score ordinary blind openings. Only cache
    // misses dated by the retained, immutable prefix of the UTC history.
    void search_postroll(std::stop_token stop) {
        if (!bias || !aligned || !open || lane || singleton || widths_checked || width < 2 ||
            profile.mfsk_message_words || long_capture_history.empty()) return;
        const auto step = std::uint64_t(std::llround(block / (1. + tracked_clock_ppm * 1.e-6)));
        const auto until_quiet = (search.quiet_slots - quiet) * step;
        if (received - next < until_quiet) return;
        const auto first = reopening_start(next + until_quiet);
        if (received - first < block + fit_radius + clock_support) return;
        if (!reopening || reopening->first != first) {
            // Clang with libstdc++ can reject a nested aggregate's implicit
            // default constructor in optional::emplace while Impl is incomplete.
            reopening.emplace(Reopening{});
            reopening->first = first;
            reopening->cursor.fill(first);
        }

        struct Restore {
            Impl& rx;
            unsigned width;
            std::uint64_t next;
            std::optional<CaptureAnchor> date;
            ~Restore() {
                rx.width = width;
                rx.next = next;
                rx.tracked_capture_anchor = date;
                rx.aligned = rx.open = true;
            }
        } restore{*this, width, next, tracked_capture_anchor};
        aligned = open = false;
        tracked_capture_anchor.reset();
        // prepare() selects the appropriate bank again on the next
        // continuation. Keep the tracked frequency model untouched.
        for (width = 1; width < restore.width; ++width) {
            const auto i = width - 1;
            next = reopening->cursor[i];
            while (!reopening->crossing[i] && ready()) {
                if (stop.stop_requested()) throw DspCancelled("Matrix reception stopped.");
                const auto count = group_starts;
                const auto groups = ready_groups(count);
                const auto menu = utc_menu(next, next + (count - 1) * aperture_step);
                if (!menu.size()) {
                    next += std::uint64_t(groups) * count * aperture_step;
                    continue;
                }
                prepare(menu, stop);
                std::array<SearchPeaks, max_mfsk_groups> scores;
                score_mfsk(next, count, stop, std::span(scores).first(groups), false, true);
                for (unsigned g = 0; g < groups; ++g) {
                    const auto& peak = scores[g].energy;
                    if (ratio(peak) > 1.f) {
                        reopening->crossing[i] = true;
                        break;
                    }
                    if (peak.score > reopening->maximum) {
                        reopening->maximum = peak.score;
                        reopening->cutoff = peak.cutoff;
                    }
                    next += std::uint64_t(count) * aperture_step;
                }
            }
            reopening->cursor[i] = next;
        }
    }

    bool next_aperture() {
        if (aligned || profile.mfsk_layout_count() == 1) return ready();
        // A short acquisition need not wait for a maximum-width span.
        // Prefer the longest ready layout when their frontiers coincide.
        for (unsigned d = profile.mfsk_interleave_depth(); d; --d) {
            cursors[width - 1] = next;
            width = d;
            next = cursors[width - 1];
            if (ready()) return true;
        }
        return false;
    }

    void run(std::vector<Receipt>& receipts, std::stop_token stop) {
        while (next_aperture()) {
            if (stop.stop_requested()) throw DspCancelled("Matrix reception stopped.");
            const auto left = aligned && !fixed_timing && next >= origin + left_support ?
                std::min<std::uint64_t>((next - origin - left_support) / aperture_step, track_steps) : 0;
            const auto start = next - left * aperture_step;
            const auto count = aligned ? (fixed_timing ? 1 : unsigned(left + track_steps + 1)) : acquisition_starts();
            update_backlog();
            const auto group_count = ready_groups(count);
            const bool batch_groups = group_count > 1;
            const auto total_starts = group_count * count;
            const bool utc_blind = profile.address_mode == AddressMode::utc && !aligned;
            const auto menu_starts = mfsk ? count : total_starts;
            const auto menu = utc_blind ? utc_menu(start, start + std::uint64_t(menu_starts - 1) * aperture_step) :
                configured_menu(aligned ? (batch_groups ? 2u : 1u) : search.ordinal_count);
            if (utc_blind && !menu.size()) {
                // No legal UTC launch intersects these acquisition apertures.
                // Advance coverage without manufacturing a scored quiet slot.
                if (short_acquisition) {
                    commit_short_acquisition(start, count, {}, receipts, stop);
                } else {
                    confirming_short_acquisition = false;
                    stats.scored_through = std::max(stats.scored_through,
                        start + acquisition_support() + std::uint64_t(total_starts - 1) * aperture_step +
                        fit_radius + clock_support);
                    next += std::uint64_t(total_starts) * aperture_step;
                    trim();
                }
                continue;
            }
            // Start device setup alongside schedule generation and projection on
            // a broad ready search. Small or narrow work uses the measured CPU gate.
            constexpr std::size_t startup_tones_per_worker = 32768;
            const auto addresses = fixed_timing && batch_groups ? 1u : menu.size();
            const auto coarse_tones = std::size_t(total_starts) * addresses *
                (1 + 2 * shift_count) * tones;
            if (!long_power && (profile.sub9() || search.coherent_compute == StageCompute::automatic) &&
                tones <= detail::coherent_device_tone_limit && routing_pressure() &&
                coarse_tones / workers >= startup_tones_per_worker)
                energy_search.request_accelerator();
            prepare(menu, stop);
            if (!batch_groups) {
                const auto peaks = score(start, count, stop);
                if (aligned && !singleton && !widths_checked && !lane &&
                    profile.mfsk_following_depth(quiet) > 1 &&
                    !(ratio(peaks.energy) > 1.f) && (width == 1 || !later_lane_present(start, count, stop))) {
                    // A one-word miss can overlap a real group. Exhaust
                    // all widths before counting contiguous scored quiet.
                    if (width < profile.mfsk_following_depth(quiet)) {
                        do { ++width; } while (!profile.mfsk_tail_width(width));
                    }
                    else {
                        decision_floor = *ready_through();
                        widths_checked = true;
                        width = 1;
                    }
                    continue;
                }
                if (utc_blind && profile.short_ssb_rolling_waveform())
                    commit_short_acquisition(start, count, peaks, receipts, stop);
                else
                    commit_group(start, count, peaks, receipts, stop);
                continue;
            }
            const auto calendar_step = fixed_timing ? block : 0;
            std::array<SearchPeaks, max_mfsk_groups> groups;
            const CoarseGroups batch{std::span(groups).first(group_count), count, calendar_step};
            if (mfsk) score_mfsk(start, count, stop, batch.results);
            else if (profile.packed()) score_packed(start, total_starts, stop, batch);
            else score_trials(start, total_starts, stop, batch);
            stats.coarse_groups_batched += group_count;
            for (unsigned group = 0; group < group_count; ++group) {
                commit_group(next, count, groups[group], receipts, stop);
                // A passing blind group selects a different time and menu for
                // the next slot, so the later speculative scores are obsolete.
                if (!calendar_step && aligned) {
                    stats.coarse_groups_discarded += group_count - group - 1;
                    break;
                }
            }
        }
        search_postroll(stop);
        stats.acquisition_exhausted = !aligned && search.acquisition_window_samples && !acquisition_starts() &&
            oldest_aperture() - acquisition_origin > *search.acquisition_window_samples;
        if (stats.acquisition_exhausted) {
            input.clear();
            if (flat_scope) flat_scope->clear();
            origin = received;
            projection_start.reset();
            retire_prefetch();
        }
    }

    void gap(bool recover_opening = true) {
        interrupted_interval = interval_admitted_data = false;
        interval_start = received;
        // A physical discontinuity clears the sample lock. UTC reacquires
        // from newly dated input; explicit ordinal mode retains its next address.
        input.clear();
        if (flat_scope) flat_scope->clear();
        projection_start.reset();
        retire_prefetch();
        clock_starts = 0;
        stats.acquisition_observation.reset();
        stats.helper_carrier_hz.reset();
        stats.helper_observed_through = 0;
        origin = acquisition_origin = received;
        tracked_capture_anchor.reset();
        long_capture_history.clear();
        if (mfsk) mfsk->reset(received);
        partial_capture_start = 0;
        if (long_power) long_power->reset(received);
        if (long_scope) long_scope->reset(received);
        next = received + left_support;
        cursors.fill(next);
        decision_floor = 0;
        reopening.reset();
        lane = 0;
        singleton = widths_checked = false;
        width = std::max(1u, profile.mfsk_message_words);
        if (bias && recover_opening) start_partial_search();
        aligned = false;
        fixed_timing = false;
        confirming_short_acquisition = false;
        short_acquisition.reset();
        search.configured_utc_opening.reset();
        transmit_time.reset();
        last_bucket.reset();
        if (profile.address_mode == AddressMode::utc) open = false;
        tracked_clock_ppm = 0;
        quiet = 0;
        ++stats.input_gaps;
        stats.acquisition_exhausted = false;
    }

    Receipt missing_observation(std::uint64_t first) const {
        Receipt lost;
        lost.decision = Decision::uncertain;
        lost.first_sample = first;
        lost.ordinal = ordinal;
        lost.address_step = profile.address_step();
        lost.address_mode = profile.address_mode;
        lost.scored_through = stats.scored_through;
        return lost;
    }
};

Receiver::Receiver(Profile profile, const Crypto& key, Search search)
    : Receiver(profile, key, std::move(search), false) {}

Receiver::Receiver(Profile profile, const Crypto& key, Search search, bool shared_input) {
    profile.validate();
    if (!profile.mfsk_clock_grid_fits(search.clock_trial_ppm))
        throw Error("MFSK span exceeds the supported clock grid.");
    search.validate(profile.iq_rate());
    if (!profile.coded_mfsk && search.spread_bins > 16)
        throw Error("Matrix spread apertures above 16 bins require coded MFSK.");
    if(search.mfsk_offset_windows&&(!profile.coded_mfsk||!search.spread||
       search.spread_bins<=Search::mfsk_inner_bins||search.mfsk_coherent_symbol))
        throw Error("Offset windows require guarded MFSK power integration.");
    if (profile.wide_capture_rolling_waveform() != search.wide_eme_carrier_bank ||
        profile.wide_eme_capture != search.wide_eme_carrier_bank)
        throw Error("Matrix wide IF reception requires its dedicated real IF and carrier bank.");
    if (profile.sub9()) {
        if (search.carrier_radius_hz > sub9_max_carrier_hz)
            throw Error("Matrix Sub9 carrier search exceeds the qualified ±0.9 Hz baseband range.");
        if (search.spread_bins != 1 || search.fine_phase_search || search.clock_trial_ppm ||
            search.drift_trial_hz_per_second || search.diffuse_covariance_hz || search.helper_assistance ||
            search.coherent_compute == StageCompute::accelerator)
            throw Error("Matrix Sub9 uses bounded held-tone power with the one-bin neighboring aperture.");
        if (search.acquisition_window_samples && *search.acquisition_window_samples > 20 * profile.iq_rate_hz())
            throw Error("Matrix Sub9 acquisition start window exceeds 20 seconds.");
    }
    if (search.mfsk_coherent_symbol && (!profile.coded_mfsk || search.spread ||
        !profile.mfsk_carrier_fits_symbol(search.carrier_radius_hz)))
        throw Error("Full-symbol MFSK integration requires at most half a cycle of carrier error per symbol.");
    if (profile.coded_mfsk && (search.projection_compute > StageCompute::accelerator ||
        search.coherent_compute > StageCompute::cpu || search.tensor_compute > StageCompute::cpu ||
        search.fine_phase_search || search.helper_assistance || search.diffuse_covariance_hz ||
        search.drift_trial_hz_per_second || search.long_carrier_wander_hz || search.long_diffuse_projection ||
        search.wide_offset_flat_spread || search.clock_trial_ppm > 100.f))
        throw Error("Coded MFSK requires native short-look scoring within 100 ppm and supports CPU or Vulkan projection and scoring.");
    if (profile.coded_mfsk && (search.carrier_radius_hz > profile.mfsk_frequency_bin_hz() ||
        (search.spread && search.spread_bins > 1)) &&
        (!search.spread || !search.carrier_slew_hz_per_second || search.wide_offset_guard_hz < 50.f ||
         search.carrier_radius_hz > search.spread_bins * profile.mfsk_frequency_bin_hz()))
        throw Error("Coded MFSK spectral window does not cover the declared carrier radius.");
    if (search.carrier_restart_bins && (!profile.supports_carrier_restart() ||
        2 * std::ceil(search.carrier_radius_hz / (profile.bin_spacing_hz() / 2.)) + 1 > projection_bins ||
        (profile.wide_offset_pool() && *search.carrier_restart_bins * profile.bin_spacing_hz() > search.wide_offset_guard_hz)))
        throw Error("Matrix carrier restart exceeds the rolling tone or capture bounds.");
    if (profile.wide_offset_pool() || (profile.coded_mfsk && search.wide_offset_guard_hz > 0)) {
        const auto center = profile.receive_audio_center_hz();
        const auto first = profile.position_hz(profile.position_begin());
        const auto last = profile.position_hz(profile.position_begin() + profile.position_extent() - 1);
        const auto guard = double(search.carrier_radius_hz) + search.wide_offset_guard_hz;
        if (!(search.wide_offset_guard_hz >= 50.f) || center + first - guard < profile.capture_audio_low_hz() ||
            center + last + guard > profile.capture_audio_high_hz() ||
            std::max(std::abs(first), std::abs(last)) + guard > profile.capture_iq_edge_hz())
            throw Error("Matrix wide-offset reception exceeds its qualified real-audio or I/Q capture span.");
        if (profile.coded_mfsk && (!search.spread ||
            guard < search.mfsk_edge_bins(profile) * profile.mfsk_frequency_bin_hz() + 50.))
            throw Error("Coded MFSK spectral window exceeds the guarded receive band.");
    } else if (search.wide_offset_guard_hz != 0.f || search.carrier_slew_hz_per_second) {
        throw Error("Matrix wide-offset search requires its guarded tone pool.");
    }
    if (profile.wide_offset_pool()) {
        const auto trajectory = detail::wide_offset_trajectory(profile, search);
        if (!profile.long_tone_energy() || search.configured_start || search.long_diffuse_projection || !trajectory)
            throw Error("Matrix wide-offset reception requires the bounded blind carrier-trajectory search.");
        if (!search.wide_offset_section_bins.empty() &&
            search.wide_offset_section_bins.size() != profile.tone_count() * trajectory->sections_per_tone)
            throw Error("Matrix adaptive spread aperture count does not match the carrier trajectory.");
        if (search.wide_offset_flat_spread && search.wide_offset_guard_hz <
            detail::wide_offset_center_guard_hz(*trajectory) + search.spread_bins * profile.bin_spacing_hz())
            throw Error("Matrix flat spectral aperture exceeds the declared wide-offset capture guard.");
    }
    if (search.long_carrier_wander_hz > 0 && (!profile.long_tone_energy() ||
        (!profile.wide_offset_pool() && profile.copies > 4)))
        throw Error("Matrix carrier trajectories need rolling holds with supported section boundaries.");
    if (search.long_diffuse_projection && !profile.long_tone_energy())
        throw Error("Matrix long diffuse projection requires extended rolling-power holds.");
    if (search.long_diffuse_translations && profile.waveform != Waveform::standard)
        throw Error("Matrix common Doppler search requires the standard waveform.");
    if (search.long_diffuse_projection && 2. * search.long_diffuse_doppler_hz > profile.tone_spacing_hz())
        throw Error("Matrix long diffuse projection requires tone spacing of at least twice the declared Doppler width.");
    if (profile.long_tone_energy() && profile.waveform != Waveform::standard &&
        !profile.wide_offset_pool() && !search.long_diffuse_projection)
        throw Error("Matrix compact long holds require the stable-carrier diffuse projection.");
    if (profile.cells_per_tone * profile.copies > legacy_max_long_tone_cells && !search.long_diffuse_projection &&
        !profile.daily_carrier_model())
        throw Error("The deepest Matrix holds require the stable-carrier diffuse or wide daily carrier projection.");
    if (profile.long_tone_energy() &&
        (search.clock_trial_ppm || search.drift_trial_hz_per_second || search.fine_phase_search ||
         search.diffuse_covariance_hz || search.helper_assistance ||
         (!profile.wide_offset_pool() && !search.long_diffuse_projection && search.spread_bins != 1) ||
         search.projection_compute == StageCompute::cuda_fft || search.projection_compute == StageCompute::bounded_matrix_dft ||
         search.coherent_compute > StageCompute::cpu || search.tensor_compute > StageCompute::cpu))
        throw Error("Matrix long holds use rolling power without affine, phase, covariance or Helper trials.");
    if (profile.wide_offset_pool() && search.projection_compute == StageCompute::matrix_dft)
        throw Error("Matrix wide-offset projection uses the guarded FFT power bank.");
#if !defined(DATAPUMP_MATRIX_VULKAN)
    if (profile.long_tone_energy() && (search.projection_compute > StageCompute::cpu ||
        (search.long_diffuse_projection && search.compute == Compute::gpu &&
         search.projection_compute == StageCompute::automatic)))
        throw Error("Matrix Vulkan rolling projection is unavailable in this CPU-only build.");
#endif
    if (search.configured_utc_opening &&
        (profile.address_mode != AddressMode::utc || !search.configured_start ||
         utc_transmit_word_address(profile, utc_opening_time(*search.configured_utc_opening,
                                   profile), 0) != search.first_ordinal))
        throw Error("Matrix configured UTC opening must match the first DATA word address.");
    if (search.fine_phase_search && profile.cells_per_tone != 1)
        throw Error("Matrix fine phase search currently requires one-cell tones.");
    if (search.helper_assistance && (profile.fhss.enabled() || profile.position_pool != PositionPool::hf_guarded_128 ||
                                     profile.nominal_shift_hz != 0))
        throw Error("Matrix Helper assistance requires the guarded HF pool at zero nominal shift with RF FHSS off.");
    impl_ = std::make_unique<Impl>(profile, key, search, shared_input);
}

Receiver::~Receiver() = default;

unsigned Receiver::simulation_lanes() const {
    return impl_->energy_search.available_coordinators();
}

void Receiver::prepare_simulation(unsigned jobs, std::stop_token stop,
                                  const std::function<void(std::size_t)>& work) {
    impl_->energy_search.parallel(jobs, stop, work);
}

std::vector<Receipt> Receiver::push(std::span<const Sample> samples, std::stop_token stop,
                                    std::size_t pending_capture_samples) {
    if (impl_->held()) throw Error("Drain Matrix stream before switching to synchronous input.");
    std::vector<Receipt> receipts;
    impl_->pending_capture_samples = pending_capture_samples;
    ingest(samples, {}, false, stop, receipts);
    impl_->update_backlog();
    for (auto& r : receipts) impl_->publish(r);
    return receipts;
}

std::vector<Receipt> Receiver::push_stream(std::span<const Sample> samples, bool drain,
                                           std::stop_token stop, std::size_t pending_capture_samples) {
    auto& b = *impl_;
    if (!samples.empty() && b.interrupted_interval)
        throw Error("Interrupted Matrix input requires a discontinuity and fresh capture date.");
    if (!b.line_guard) return push(samples, stop, pending_capture_samples);
    if (!samples.empty() && b.profile.address_mode == AddressMode::utc && !b.capture_utc)
        throw Error("Matrix UTC reception needs the capture time of its first IQ sample.");
    if (samples.size() > std::numeric_limits<std::uint64_t>::max()-b.received-b.held())
        throw Error("Matrix input sample counter exhausted.");
    b.pending_capture_samples = pending_capture_samples;
    std::vector<Receipt> receipts;
    const auto apply_date = [&] {
        if (b.pending_dates.empty() || b.pending_dates.front().sample != b.received) return;
        const auto& date = b.pending_dates.front();
        b.date_capture(date.time, date.uncertainty);
        b.pending_dates.pop_front();
    };
    b.line_guard->stream(samples, drain, stop, [&](auto iq, auto original) {
        // A refreshed clock dates its original input boundary, never the
        // oldest sample waiting in the interference estimator.
        while (!iq.empty()) {
            apply_date();
            const auto n = b.pending_dates.empty() ? iq.size() :
                std::min<std::uint64_t>(iq.size(), b.pending_dates.front().sample - b.received);
            ingest(iq.first(n), original.empty() ? original : original.first(n), true, stop, receipts);
            iq = iq.subspan(n);
            if (!original.empty()) original = original.subspan(n);
        }
    });
    // A date may fall exactly at the end of a drain. It also applies
    // if the next sample is supplied through the synchronous API.
    apply_date();
    b.update_backlog();
    for (auto& r : receipts) b.publish(r);
    return receipts;
}

std::optional<Receipt> Receiver::interrupted_data(std::stop_token stop) {
    auto& b = *impl_;
    if (stop.stop_requested()) return {};
    if (b.held()) throw Error("Drain real Matrix input before scoring an interrupted interval.");
    if (b.interrupted_interval || b.received == b.interval_start) return {};
    // This API marks a real terminal cut. It never creates a sample gap,
    // advances a sample clock, or permits a later capture to join this one.
    b.interrupted_interval = true;
    b.stats.interrupted_search.reset();
    const auto& p = b.profile;
    if (!b.mfsk || b.aligned || b.open || b.interval_admitted_data || b.fixed_timing ||
        p.address_mode != AddressMode::utc || !p.satellite_channel ||
        !p.satellite_channel->text().ends_with("/scheduled") || !b.capture_utc || p.copies < 2 ||
        p.mfsk_message_words || p.fhss.enabled() || p.hopping || p.mfsk_sparse_utc ||
        p.so131_narrow || p.fm_compact || b.search.mfsk_coherent_symbol ||
        b.search.mfsk_section_looks(p)) return {};

    // Bound the extra search by one repeated physical round. All earlier
    // rounds must be present. This gives the final blind singleton another
    // observation without opening an arbitrary partial-word search family.
    const auto round = std::uint64_t(symbols) * p.tone_samples();
    if (b.block != round * p.copies) return {};
    const auto fastest = 1. + b.search.clock_trial_ppm * 1.e-6;
    const auto minimum_prefix = std::uint64_t(std::floor((b.block - round) / fastest));
    if (b.received < minimum_prefix) return {};
    auto latest = b.received - minimum_prefix;
    auto first = b.width == 1 ? b.next : b.cursors[0];
    const auto minimum = b.origin + b.left_support;
    if (first < minimum)
        first += ((minimum - first + b.aperture_step - 1) / b.aperture_step) * b.aperture_step;
    if (b.search.acquisition_window_samples) {
        if (first - b.acquisition_origin > *b.search.acquisition_window_samples) return {};
        latest = std::min(latest, b.acquisition_origin + *b.search.acquisition_window_samples);
    }
    if (first > latest) return {};
    const auto count64 = 1 + (latest - first) / b.aperture_step;
    if (count64 > std::numeric_limits<unsigned>::max())
        throw Error("Interrupted Matrix onset search exceeds its public bound.");
    const auto count = unsigned(count64);

    // The regular scorer's maps and UTC/clock menus remain authoritative.
    // Only the physical extent of each tone row changes. The terminal view
    // is a separate trial family and pays for every extra candidate.
    struct Restore {
        Impl& owner;
        unsigned width, lane;
        ~Restore() { owner.width = width; owner.lane = lane; }
    } restore{b,b.width,b.lane};
    b.width = 1;
    b.lane = 0;
    // Prepare one ordinary coarse group at a time. Its address/code banks
    // and candidate vector fit the same public geometry as normal receive
    // work, including its explicit workspace allowance. A counting pass
    // gives the entire terminal family its exact additional trial charge.
    const auto visit_groups = [&](const auto& consume) {
        for (unsigned offset = 0; offset < count;) {
            if (stop.stop_requested()) return false;
            const auto n = std::min(b.group_starts,count-offset);
            const auto group = first + std::uint64_t(offset) * b.aperture_step;
            const auto menu = b.utc_menu(group,group + std::uint64_t(n-1) * b.aperture_step);
            offset += n;
            if (!menu.size()) continue;
            b.prepare(menu,stop);
            b.set_mfsk_layout(true);
            std::vector<Peak> candidates;
            candidates.reserve(std::size_t(n) * menu.size() *
                p.mfsk_slopes(b.search.clock_trial_ppm,false));
            for (const auto [row,address] : b.start_addresses(group,n,0,true)) {
                if (stop.stop_requested()) return false;
                const auto start = group + std::uint64_t(row) * b.aperture_step;
                const auto clocks = b.mfsk_clocks(start);
                for (unsigned c = 0; c < clocks.count; ++c) {
                    const auto ppm = clocks.ppm[c];
                    const auto scale = 1. / (1. + ppm * 1.e-6);
                    const auto end = start + std::uint64_t(std::llround(b.block * scale));
                    // Fully observed candidates belong to the regular
                    // receiver. This path never reconsiders their decisions.
                    if (end <= b.received) continue;
                    if (end-b.received > std::uint64_t(std::llround(round * scale))) continue;
                    Peak peak;
                    peak.start = start;
                    peak.schedule = address;
                    peak.affine.clock_ppm = ppm;
                    candidates.push_back(peak);
                }
            }
            consume(candidates);
        }
        return true;
    };
    std::size_t trial_count = 0;
    if (!visit_groups([&](const auto& candidates) {
        if (candidates.size() > std::numeric_limits<std::size_t>::max()-trial_count)
            throw Error("Interrupted Matrix trial count overflow.");
        trial_count += candidates.size();
    }) || !trial_count) return {};
    if (b.search.compute == Compute::gpu)
        throw Error("Required GPU interrupted MFSK scoring is unavailable.");
    // For long, repeated linear words a central strong part of a pass
    // can be surrounded by two weak edges. Charge both fixed views for
    // every candidate, even when they have almost identical scores.
    const bool edge_fade = p.copies >= 3 && p.tone_samples() >= std::size_t(p.iq_rate());
    const auto views = edge_fade ? 2u : 1u;
    if (trial_count > std::numeric_limits<std::size_t>::max() / views)
        throw Error("Interrupted Matrix view count overflow.");
    const auto cutoff = detail::carrier_trajectory_cutoff(
        b.search.energy_cutoff_for(p,true),trial_count * views);
    Peak best;
    std::uint64_t best_ordinal = 0;
    std::uint16_t best_mask = 0;
    std::size_t scored = 0;
    double cost = 0.;
    if (!visit_groups([&](auto& candidates) {
        const auto began = Clock::now();
        b.energy_search.parallel(candidates.size(),stop,[&](std::size_t i) {
            auto& peak = candidates[i];
            const auto result = b.mfsk->score_interrupted(b.mfsk_codes[peak.schedule],
                peak.start,peak.affine.clock_ppm,cutoff,b.received,edge_fade);
            peak.word = result.word;
            peak.score = result.score;
            peak.cutoff = cutoff;
            peak.mfsk_window = result.window;
        });
        cost += seconds(began);
        scored += candidates.size();
        for (const auto& peak : candidates) if (peak.score > best.score) {
            best = peak;
            const auto& schedule = b.schedules[peak.schedule];
            best_ordinal = schedule.ordinal;
            best_mask = schedule.word_mask;
        }
    }) || stop.stop_requested()) return {};
    if (scored != trial_count)
        throw Error("Interrupted Matrix terminal trial family changed while scoring.");
    add_work(b.stats.cpu,trial_count * views * words * b.search.mfsk_windows(),cost);
    b.host_scoring_seconds += cost;
    b.stats.route = b.stats.gpu.units ? "CPU + GPU" : "CPU";
    const auto* winner = &best;
    if (!std::isfinite(winner->score)) return {};
    const auto end = winner->start + std::uint64_t(std::llround(
        b.block / (1. + winner->affine.clock_ppm * 1.e-6)));
    b.stats.interrupted_search = InterruptedSearch{
        .candidates = trial_count, .score = winner->score, .cutoff = cutoff,
        .missing_suffix_samples = end - b.received, .admitted = winner->score > cutoff};
    if (!(winner->score > cutoff)) return {};
    Receipt receipt;
    receipt.decision = Decision::data;
    receipt.payload = std::uint16_t(winner->word ^ best_mask);
    receipt.ordinal = best_ordinal;
    receipt.address_step = b.address_stride;
    receipt.address_mode = p.address_mode;
    receipt.acquired = true;
    receipt.first_sample = receipt.score_first_sample = winner->start;
    receipt.word_end_sample = std::min(end,b.received);
    receipt.missing_suffix_samples = end - receipt.word_end_sample;
    receipt.scored_through = std::min(end,b.received);
    receipt.mfsk_depth = 1;
    receipt.clock_ppm = winner->affine.clock_ppm;
    receipt.score = winner->score;
    receipt.cutoff = cutoff;
    receipt.spread = b.search.spread;
    receipt.nominal_shift_hz = p.nominal_shift_hz;
    receipt.receive_audio_center_hz = p.receive_audio_center_hz();
    b.interval_admitted_data = true;
    b.stats.scored_through = std::max(b.stats.scored_through,receipt.scored_through);
    b.publish(receipt);
    return receipt;
}

void Receiver::ingest(std::span<const Sample> samples, std::span<const Sample> original,
                      bool conditioned, std::stop_token stop, std::vector<Receipt>& receipts) {
    if (!samples.empty() && impl_->interrupted_interval)
        throw Error("Interrupted Matrix input requires a discontinuity and fresh capture date.");
    if (!samples.empty() && impl_->profile.address_mode == AddressMode::utc && !impl_->capture_utc)
        throw Error("Matrix UTC reception needs the capture time of its first IQ sample.");
    while (!samples.empty()) {
        const auto chunk_size = detail::receive_batch_samples(
            impl_->profile, impl_->fixed_timing && impl_->coarse_group_geometry());
        const auto part = samples.first(std::min(samples.size(), chunk_size));
        const auto raw = original.empty() ? part : original.first(part.size());
        if (!original.empty()) original = original.subspan(part.size());
        samples = samples.subspan(part.size());
        if (stop.stop_requested()) throw DspCancelled("Matrix reception stopped.");
        if (impl_->received > std::numeric_limits<std::uint64_t>::max() - part.size() -
                impl_->maximum_support() - impl_->fit_radius - impl_->clock_support -
                max_mfsk_groups * max_starts * impl_->aperture_step)
            throw Error("Matrix input sample counter exhausted.");
        auto first = part.begin();
        while (first != part.end()) {
            const bool valid = detail::valid_matrix_iq(*first);
            auto last = std::find_if(first, part.end(), [valid](Sample value) { return detail::valid_matrix_iq(value) != valid; });
            const auto start = impl_->received;
            impl_->received += static_cast<std::uint64_t>(last - first);
            if (valid) {
                const auto captured = raw.subspan(first-part.begin(), last-first);
                if (impl_->long_power) {
                    if (!impl_->stats.acquisition_exhausted) {
                        std::span<const Sample> iq(first, last);
                        // The rolling scope records what arrived (including
                        // impulse times). Only the scorer gets the cleaned IQ.
                        if (impl_->long_scope) impl_->long_scope->push(start, captured);
                        if (!conditioned && impl_->line_guard) {
                            impl_->rolling_iq.assign(first, last);
                            impl_->line_guard->condition(impl_->rolling_iq, stop);
                            iq = impl_->rolling_iq;
                        }
                        impl_->accumulate_rolling_power(iq, stop);
                    }
                } else {
                    if (impl_->flat_scope) impl_->flat_scope->insert(impl_->flat_scope->end(), captured.begin(), captured.end());
                    impl_->input.insert(impl_->input.end(), first, last);
                    auto added = std::span(impl_->input).last(last - first);
                    if (!conditioned && impl_->line_guard) impl_->line_guard->condition(added, stop);
                    // Spread the initial minutes of FFT work over arriving
                    // samples instead of generating a burst at first score.
                    if (impl_->mfsk && !impl_->stats.acquisition_exhausted) {
                        impl_->mfsk->observe_scope(start, added);
                        impl_->project_mfsk(stop);
                    }
                }
                impl_->run(receipts, stop);
            } else {
                // Streaming already drained and reset at the source gap.
                if (!conditioned && impl_->line_guard) impl_->line_guard->reset();
                impl_->gap();
                receipts.push_back(impl_->missing_observation(start));
            }
            first = last;
        }
    }
}

void Receiver::set_capture_utc(UtcTime time, std::optional<double> uncertainty) {
    if (time < UtcTime{})
        throw Error("Matrix capture time precedes the UTC addressing epoch.");
    const auto at = impl_->received + impl_->held();
    auto& dates = impl_->pending_dates;
    if (!dates.empty() && dates.back().sample == at) dates.pop_back();
    if (impl_->held()) {
        if (dates.size() == 1024) throw Error("Too many Matrix UTC updates during line confirmation.");
        dates.push_back({at, time, uncertainty});
    } else impl_->date_capture(time, uncertainty);
}

void Receiver::discontinuity() {
    impl_->discard_held();
    impl_->capture_utc.reset();
    impl_->gap();
}

std::optional<Receipt> Receiver::finish_satellite_pass(std::optional<double> end_utc) {
    auto& s=*impl_;
    if(!s.profile.satellite_channel ||
       !s.profile.satellite_channel->text().ends_with("/scheduled") ||
       s.profile.address_mode!=AddressMode::utc)
        throw Error("Matrix pass closure requires a scheduled satellite receiver.");
    if(!s.open)return {};
    if(s.held())throw Error("Drain received satellite samples before closing the pass.");
    Receipt receipt;
    receipt.decision=Decision::complete;
    receipt.satellite_pass_end=true;
    receipt.satellite_pass_no_room=end_utc && s.no_room_for_next_word(*end_utc);
    receipt.ordinal=s.ordinal;
    receipt.address_step=s.address_stride;
    receipt.address_mode=s.profile.address_mode;
    receipt.first_sample=receipt.word_end_sample=receipt.scored_through=s.public_sample(s.received);
    receipt.receive_audio_center_hz=s.profile.receive_audio_center_hz();
    s.open=false;
    s.capture_utc.reset();
    s.gap(false);
    --s.stats.input_gaps; // An explicit pass boundary is not missing input.
    return receipt;
}

void Receiver::restart_at(std::uint64_t sample, bool after_completion) {
    const auto maximum = std::numeric_limits<std::uint64_t>::max() - impl_->maximum_support() -
        impl_->fit_radius - impl_->clock_support - max_mfsk_groups * max_starts * impl_->aperture_step;
    if (sample > maximum - impl_->bias) throw Error("Matrix input sample counter exhausted.");
    impl_->pending_dates.clear();
    if (impl_->line_guard) impl_->line_guard->reset();
    impl_->received = sample + impl_->bias;
    impl_->pending_capture_samples = 0;
    impl_->capture_utc.reset();
    impl_->gap(!after_completion); // Replaying a completed boundary must not rediscover that message.
    impl_->stats.scored_through = impl_->received;
    impl_->update_backlog();
}

std::optional<Receipt> Receiver::skip_input(std::size_t samples) {
    if (!samples) return {};
    impl_->discard_held();
    const auto maximum = std::numeric_limits<std::uint64_t>::max() - impl_->maximum_support() -
        impl_->fit_radius - impl_->clock_support - max_mfsk_groups * max_starts * impl_->aperture_step;
    if (impl_->received > maximum || samples > maximum - impl_->received)
        throw Error("Matrix input sample counter exhausted.");
    const auto first = impl_->received;
    impl_->received += samples;
    impl_->pending_capture_samples = 0;
    const bool partial = first == 0 && impl_->profile.mfsk_message_words && !impl_->fixed_timing &&
        impl_->profile.address_mode == AddressMode::utc &&
        samples <= impl_->profile.mfsk_history_span() -
            impl_->profile.mfsk_message_words * impl_->profile.tone_samples();
    discontinuity();
    if (partial) {
        // On a known elapsed capture clock keep the original blind starts.
        // Only an agreed, multi-lane first span can use this path. All its
        // lanes overlap real input, and the quiet search starts after it.
        // origin remains the first physical sample for IQ diagnostics.
        impl_->acquisition_origin = impl_->next = 0;
        impl_->mfsk->omit_prefix(samples);
    }
    impl_->update_backlog();
    auto lost = impl_->missing_observation(first);
    impl_->publish(lost);
    return lost;
}

Processing Receiver::processing() const {
    auto result = impl_->stats;
    if (impl_->line_guard) result.interference = impl_->line_guard->report();
    result.received = impl_->public_sample(impl_->received + impl_->held());
    result.scored_through = impl_->public_sample(result.scored_through);
    result.elapsed_seconds = seconds(impl_->started);
    if (impl_->long_power) {
        result.rolling_pending_samples = impl_->long_power->buffered_samples();
        if (result.route == "CPU" && (result.projection_vulkan.assignments || result.projection_matrix_dft.assignments))
            result.route = result.compute == Compute::gpu && !result.rolling_projection_reference_batches ? "GPU" : "CPU + GPU";
        if (impl_->search.long_diffuse_projection && result.gpu.assignments && result.host_projection_assignments)
            result.route = "CPU + GPU";
    }
    const auto now_cpu = execution::process_cpu_seconds();
    if (now_cpu && impl_->initial_cpu && impl_->cpu_capacity && *impl_->cpu_capacity > 0 && result.elapsed_seconds > 0)
        result.process_cpu_percent = 100 * (*now_cpu - *impl_->initial_cpu) /
                                     (result.elapsed_seconds * *impl_->cpu_capacity);
    return result;
}

} // namespace datapump::matrix
