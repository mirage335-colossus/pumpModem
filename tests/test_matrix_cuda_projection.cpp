#include "datapump/background_noise.hpp"
#include "datapump/crypto.hpp"
#include "datapump/matrix/receiver.hpp"
#include "matrix/projection_cuda.hpp"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <iostream>
#include <numbers>
#include <span>
#include <stdexcept>
#include <string_view>
#include <vector>

using namespace datapump;
using namespace datapump::matrix;

namespace {

constexpr std::uint16_t payload = 0x155;
constexpr double input_en0_db = 14.;

void require(bool condition, std::string_view message) {
    if (!condition) throw std::runtime_error(std::string(message));
}

struct Case {
    const char* name;
    double blocker_hz = 0.;
    float blocker_amplitude = 0.f;
    std::size_t impulse_sample = 0;
    Sample impulse{};
};

std::vector<Sample> noisy_capture(const Profile& profile, const Search& search,
                                  std::size_t signal_samples) {
    const auto quiet_samples = std::size_t(search.quiet_slots) * profile.block_samples();
    std::vector<Sample> input(signal_samples + quiet_samples + 2 * cell_samples);
    const double variance = double(profile.block_samples()) / std::pow(10., input_en0_db / 10.);
    background_noise::Generator noise({.mode = background_noise::Mode::RelativeWatts,
        .value = variance, .reference_mean_square = 1., .reference_watts = 1.});
    for (auto& sample : input) {
        const auto value = noise.gaussian_complex();
        sample = {float(value.real()), float(value.imag())};
    }
    return input;
}

void add_blocker(std::vector<Sample>& input, std::size_t count, const Case& test) {
    if (test.blocker_amplitude > 0.f) {
        for (std::size_t i = 0; i < count; ++i) {
            const double phase = 2 * std::numbers::pi * test.blocker_hz * double(i) / sample_rate;
            input[i] += test.blocker_amplitude * Sample(float(std::cos(phase)), float(std::sin(phase)));
        }
    }
    if (test.impulse_sample) input.at(test.impulse_sample) += test.impulse;
}

struct Run {
    std::vector<Receipt> receipts;
    Processing processing;
};

Run receive(const Profile& profile, const Crypto& key, Search search,
            std::span<const Sample> input, StageCompute projection) {
    search.compute = Compute::automatic;
    search.projection_compute = projection;
    search.coherent_compute = StageCompute::cpu;
    search.tensor_compute = StageCompute::cpu;
    Receiver receiver(profile, key, search);
    Run result;
    result.receipts = receiver.push(input);
    result.processing = receiver.processing();
    return result;
}

bool same_receipts(std::span<const Receipt> a, std::span<const Receipt> b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].decision != b[i].decision || a[i].payload != b[i].payload ||
            a[i].ordinal != b[i].ordinal || a[i].first_sample != b[i].first_sample ||
            a[i].score_first_sample != b[i].score_first_sample ||
            a[i].scored_through != b[i].scored_through || a[i].coherent_window != b[i].coherent_window)
            return false;
    }
    return true;
}

bool recovered(const Run& run) {
    return std::ranges::count_if(run.receipts, [](const Receipt& receipt) {
        return receipt.decision == Decision::data && receipt.payload == payload;
    }) == 1 &&
        std::ranges::count(run.receipts, Decision::complete, &Receipt::decision) == 1;
}

void print(const Case& test, std::string_view route, const Run& run, bool parity) {
    std::cout << "case=" << test.name << " route=" << route
              << " matrix_apertures=" << run.processing.projection_matrix_dft.units
              << " bounded_matrix_apertures=" << run.processing.projection_bounded_matrix.units
              << " fft_fallback_apertures=" << run.processing.projection_matrix_fft_fallbacks
              << " confirmations=" << run.processing.projection_matrix_confirmations
              << " bounded_quiet_tiles=" << run.processing.projection_bounded_quiet_tiles
              << " coherent_max=";
    if (run.processing.coherent_maximum) std::cout << *run.processing.coherent_maximum;
    else std::cout << "na";
    std::cout << " data="
              << std::ranges::count(run.receipts, Decision::data, &Receipt::decision)
              << " complete="
              << std::ranges::count(run.receipts, Decision::complete, &Receipt::decision)
              << " parity=" << parity << " recovered=" << recovered(run) << '\n';
}

void selected_bin_parity() {
    constexpr unsigned bins = 2 * cell_samples;
    constexpr unsigned rows = 4;
    background_noise::Generator noise({.mode = background_noise::Mode::RelativeWatts,
        .value = 1., .reference_mean_square = 1., .reference_watts = 1.});
    std::vector<Sample> input(rows * bins);
    double l1[rows]{};
    for (unsigned row = 0; row < rows; ++row)
        for (unsigned i = 0; i < cell_samples; ++i) {
            const auto x = noise.gaussian_complex();
            const int exponent = 24 * (int(row) - 2);
            const auto value = Sample(float(std::ldexp(x.real(), exponent)), float(std::ldexp(x.imag(), exponent)));
            input[std::size_t(row) * bins + i] = value;
            l1[row] += std::abs(value.real()) + std::abs(value.imag());
        }

    using namespace datapump::matrix::detail;
    CudaProjectionDevice device;
    auto fft = input;
    CudaProjectionReceipt receipt;
    std::string error;
    if (!device.project(fft, CudaProjectionKind::fft, 0, 0, receipt, error))
        throw std::runtime_error(error);
    for (const int start : {-26, 64}) {
        constexpr unsigned band = 258;
        const auto first = unsigned(start + int(bins)) % bins;
        auto matrix = input;
        if (!device.project(matrix, CudaProjectionKind::matrix, start, band, receipt, error,
                            {(first + 2) % bins, 128, 64}))
            throw std::runtime_error(error);
        require(receipt.matrix_fft_fallbacks == 0, "Well-conditioned selected bins unexpectedly used FFT");
        require(receipt.output_bytes == rows * band * sizeof(Sample) + sizeof(unsigned),
                "Selected-bin DFT did not limit the readback");
        double maximum = 0.;
        for (unsigned row = 0; row < rows; ++row)
            for (unsigned bin = 0; bin < bins; ++bin) {
                const auto index = std::size_t(row) * bins + bin;
                if ((bin + bins - first) % bins < band) {
                    const double difference = std::abs(Sample(matrix[index] - fft[index]));
                    maximum = std::max(maximum, difference / l1[row]);
                } else {
                    require(matrix[index] == Sample{}, "Matrix output retained an excluded bin");
                }
            }
        std::cout << "selected_bins start=" << start << " max_error_per_input_l1=" << maximum << '\n';
        require(maximum < 2.e-6, "Compensated DFT differs from full FFT on a well-conditioned aperture");
    }
}

void bounded_selected_bin_bound() {
    constexpr unsigned bins = 2 * cell_samples;
    constexpr unsigned rows = 4;
    background_noise::Generator noise({.mode = background_noise::Mode::RelativeWatts,
        .value = 1., .reference_mean_square = 1., .reference_watts = 1.});
    std::vector<Sample> input(rows * bins);
    for (unsigned row = 0; row < rows; ++row) {
        const float scale = std::ldexp(1.f, int(row) * 5 - 8);
        for (unsigned i = 0; i < cell_samples; ++i) {
            const auto x = noise.gaussian_complex();
            input[std::size_t(row) * bins + i] = Sample(float(x.real()) * scale, float(x.imag()) * scale);
        }
    }

    using namespace datapump::matrix::detail;
    CudaProjectionDevice device;
    auto exact = input;
    auto bounded = input;
    CudaProjectionReceipt receipt;
    std::string error;
    if (!device.project(exact, CudaProjectionKind::fft, 0, 0, receipt, error))
        throw std::runtime_error(error);
    constexpr unsigned first_reference = 64;
    constexpr unsigned reference_bins = 64;
    constexpr unsigned exposure = 8;
    const int start = -26;
    constexpr unsigned band = 258;
    const auto first = unsigned(start + int(bins)) % bins;
    if (!device.project(bounded, CudaProjectionKind::bounded_matrix, start, band, receipt, error,
        {first_reference, reference_bins, exposure})) throw std::runtime_error(error);
    require(receipt.bounded_matrix_eligible && receipt.matrix_fft_fallbacks == 0,
            "Well-scaled bounded projection was not certified without cuFFT fallback");
    require(receipt.bounded_matrix_error_radius > 0., "Bounded projection omitted its certified error radius");
    const double radius = receipt.bounded_matrix_error_radius;
    for (unsigned row = 0; row < rows; ++row)
        for (unsigned bin = 0; bin < bins; ++bin) {
            const auto index = std::size_t(row) * bins + bin;
            if ((bin + bins - first) % bins < band) {
                require(double(std::abs(Sample(bounded[index] - exact[index]))) <=
                            receipt.bounded_matrix_error_radius,
                        "Bounded DFT bin exceeded its reported per-aperture complex error radius");
            } else {
                require(bounded[index] == Sample{}, "Bounded matrix output retained an excluded wrapped bin");
            }
        }

    auto zero = std::vector<Sample>(bins);
    if (!device.project(zero, CudaProjectionKind::bounded_matrix, start, band, receipt, error,
        {first_reference, reference_bins, exposure})) throw std::runtime_error(error);
    require(!receipt.bounded_matrix_eligible && receipt.matrix_fft_fallbacks > 0,
            "Exact-zero aperture did not conservatively use the cuFFT fallback");
    std::cout << "bounded_selected_bins error_radius=" << radius
              << " zero_fallbacks=" << receipt.matrix_fft_fallbacks << '\n';
}

void held_word_parity() {
    Profile profile;
    profile.copies = 1;
    profile.cells_per_tone = 4;
    Search search;
    search.ordinal_count = 1;
    search.quiet_slots = 1;
    search.carrier_radius_hz = 0;
    search.spread = false;
    search.keep_detector = false;
    search.energy_cutoff = 1000.f;
    search.workers = 4;
    constexpr std::size_t arrival = 3 * sample_rate;
    search.acquisition_window_samples = arrival + 2 * cell_samples;
    const auto key = Crypto::amateur();
    const auto signal = modulate(profile, make_schedule(profile, key, 0), payload);
    std::vector<Sample> input(arrival + 2 * signal.size() + 4096);
    background_noise::Generator noise({.mode = background_noise::Mode::RelativeWatts,
        .value = double(signal.size()) / std::pow(10., 2.6),
        .reference_mean_square = 1., .reference_watts = 1.});
    for (auto& sample : input) {
        const auto value = noise.gaussian_complex();
        sample = {float(value.real()), float(value.imag())};
    }
    for (std::size_t i = 0; i < signal.size(); ++i) input[arrival + i] += signal[i];

    const auto cpu = receive(profile, key, search, input, StageCompute::cpu);
    const auto fft = receive(profile, key, search, input, StageCompute::cuda_fft);
    const bool parity = same_receipts(cpu.receipts, fft.receipts);
    std::cout << "held_word shared_apertures=" << cpu.processing.projection_shared_cells
              << " cuda_fft_apertures=" << fft.processing.projection_cuda_fft.units
              << " parity=" << parity << " recovered=" << recovered(cpu) << '\n';
    require(cpu.processing.projection_shared_cells > 0 && fft.processing.projection_cuda_fft.units > 0,
            "Held-word parity did not exercise both aperture routes");
    require(parity && recovered(cpu) && recovered(fft),
            "Held-cell FFT reuse changed DATA or quiet completion");
}

} // namespace

int main() try {
    selected_bin_parity();
    bounded_selected_bin_bound();
    held_word_parity();
    Profile profile;
    profile.copies = 2;

    Search search;
    search.first_ordinal = 0;
    search.ordinal_count = 1;
    search.quiet_slots = 1;
    search.carrier_radius_hz = 0;
    search.configured_start = true;
    search.spread = false;
    search.energy_cutoff = 1000.f;
    search.coherent_cutoff = 20.f;
    search.workers = 4;

    const auto key = Crypto::amateur();
    const auto schedule = make_schedule(profile, key, 0);
    const auto signal = modulate(profile, schedule, payload);

    // Tune the desired signal once against one OS-cryptographic noise draw.
    // Every route and interference stratum then sees that exact same capture.
    auto clean = noisy_capture(profile, search, signal.size());
    double lower = .1, upper = 16.;
    Run cpu;
    for (unsigned iteration = 0; iteration < 12; ++iteration) {
        const double gain = (lower + upper) / 2.;
        auto candidate = clean;
        for (std::size_t i = 0; i < signal.size(); ++i)
            candidate[i] += float(gain) * signal[i];
        cpu = receive(profile, key, search, candidate, StageCompute::cpu);
        const double score = cpu.processing.coherent_maximum.value_or(0.);
        if (std::abs(score - 20.10) < .025) {
            clean = std::move(candidate);
            break;
        }
        if (score < 20.10) lower = gain;
        else upper = gain;
        if (iteration == 11) clean = std::move(candidate);
    }
    cpu = receive(profile, key, search, clean, StageCompute::cpu);
    require(cpu.processing.coherent_maximum &&
            std::abs(*cpu.processing.coherent_maximum - 20.10) < .10 && recovered(cpu),
            "CPU reference did not recover the calibrated near-threshold word");

    const Case cases[] = {
        {"clean"},
        {"cw-even-bin", 1400., 100000.f},
        {"cw-odd-bin", 1406.25, 100000.f},
        {"off-bin-impulse", 1403.125, 10000.f, 117, {25000.f, -17000.f}},
    };
    for (const auto& test : cases) {
        auto capture = clean;
        add_blocker(capture, signal.size(), test);
        const auto reference = receive(profile, key, search, capture, StageCompute::cpu);
        const auto matrix = receive(profile, key, search, capture, StageCompute::matrix_dft);
        const auto bounded = receive(profile, key, search, capture, StageCompute::bounded_matrix_dft);
        const bool parity = same_receipts(reference.receipts, matrix.receipts);
        const bool bounded_parity = same_receipts(reference.receipts, bounded.receipts);
        print(test, "cpu", reference, parity);
        print(test, "matrix-dft", matrix, parity);
        print(test, "bounded-matrix-dft", bounded, bounded_parity);
        require(matrix.processing.projection_matrix_dft.units > 0,
                "Forced matrix DFT did not execute Tensor Core projection work");
        require(parity, "Matrix DFT changed public receive decisions or receipt boundaries");
        require(bounded.processing.projection_bounded_matrix.units > 0,
                "Forced bounded DFT did not execute integer matrix projection work");
        require(bounded_parity, "Bounded matrix DFT changed public receive decisions or receipt boundaries");
        if (test.impulse_sample == 0)
            require(recovered(reference) && recovered(matrix) && recovered(bounded),
                    "An exact-bin interference stratum did not recover the near-threshold word");
        if (test.blocker_amplitude == 0.f)
            require(matrix.processing.projection_matrix_fft_fallbacks <= 2,
                    "Clean near-threshold DFT unnecessarily fell back for most apertures");
        else
            require(matrix.processing.projection_matrix_fft_fallbacks > 0,
                    "Conditioned matrix DFT did not route the strong-interference aperture through exact FFT");
        if (test.blocker_amplitude > 0.f)
            require(bounded.processing.projection_matrix_fft_fallbacks > 0 &&
                    bounded.processing.projection_matrix_confirmations > 0,
                    "Bounded strong-blocker route did not conservatively confirm/fallback");
        else
            require(bounded.processing.projection_matrix_confirmations > 0,
                    "Near-threshold bounded word did not receive exact score confirmation");
    }
    auto quiet_search = search;
    quiet_search.coherent_cutoff = 80.f;
    // Exercise the certificate with a generous admission margin. Exact
    // replay remains valid on any individual fresh block that has weak
    // score-variance evidence near the numerical bound.
    const auto fresh_quiet = noisy_capture(profile, quiet_search, 5 * signal.size());
    const auto quiet_cpu = receive(profile, key, quiet_search, fresh_quiet, StageCompute::cpu);
    const auto quiet = receive(profile, key, quiet_search, fresh_quiet, StageCompute::bounded_matrix_dft);
    const bool quiet_parity = same_receipts(quiet_cpu.receipts, quiet.receipts);
    print({"quiet"}, "bounded-matrix-dft", quiet, quiet_parity);
    require(quiet_parity, "Bounded DFT changed the fresh quiet receive decisions");
    require(quiet.processing.projection_bounded_quiet_tiles > 0,
            "Bounded DFT did not certify a stable quiet tile without exact score replay");
    return 0;
} catch (const std::exception& error) {
    std::cerr << "matrix CUDA projection test failed: " << error.what() << '\n';
    return 1;
}
