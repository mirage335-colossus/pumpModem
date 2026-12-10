#include "datapump/background_noise.hpp"
#include "datapump/crypto.hpp"
#include "datapump/execution_resources.hpp"
#include "datapump/matrix/session.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <iomanip>
#include <iostream>
#include <limits>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <vector>

namespace {
using namespace datapump::matrix;

struct Options {
    Compute compute = Compute::automatic;
    Channel channel = Channel::diffuse;
    unsigned workers = 0;
    unsigned vulkan_adapters = 2;
    unsigned jobs = 1;
    unsigned trials = 1;
    unsigned copies = 2;
    unsigned hold = 1;
    unsigned spread_bins = 1;
    double en0 = 32;
    std::optional<double> cn0_db_hz;
    bool en0_explicit = false;
    double cover_ratio = 0;
    std::optional<std::uint64_t> cover_fixture_seed;
    std::optional<double> spread_hz;
    std::optional<double> delay_ms;
    std::optional<double> helper_db;
    double helper_lead = .64;
    double helper_tail = 0;
    std::optional<double> helper_aux_db{0};
    bool helper_assist = false;
    bool helper_tx_option_seen = false;
    bool wrong_key = false;
    std::optional<float> energy_cutoff;
    std::optional<float> coherent_cutoff;
    PositionPool position_pool = PositionPool::hf_wide_352;
    Waveform waveform = Waveform::standard;
    std::uint64_t seed = 1;
    bool configured_start = false;
    bool quiet = false;
    double quiet_advance = 0;
    bool detector = true;
    bool fine_phase = false;
    StageCompute projection = StageCompute::automatic;
    bool serial_projection = false;
    bool serial_groups = false;
    StageCompute coherent = StageCompute::automatic;
    StageCompute fine_search = StageCompute::automatic;
    bool hopping = false;
    std::optional<double> arrival_window;
    unsigned ordinal_offset = 0;
    double arrival = .37;
    double carrier = .7;
    double clock_ppm = 30;
    double drift = .0002;
    float clock_trial = 0, drift_trial = 0;
    std::optional<float> covariance_width;
    float covariance_delay = 0;
    float search_radius = 18.75f;
    unsigned ordinals = 8;
};

template<class T>
T number(std::string_view value, std::string_view flag) {
    T result{};
    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), result);
    if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size())
        throw std::invalid_argument("Invalid value for " + std::string(flag));
    return result;
}

Options parse(int argc, char** argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string_view flag(argv[i]);
        if (flag == "--help") {
            std::cout << "matrix_simulation [--compute automatic|cpu|gpu] [--workers N] "
                         "[--channel flat|two-ray|diffuse] [--seed N] [--trials N] [--jobs N] "
                         "[--waveform ID] "
                         "[--copies N] [--hold CELLS] [--position-pool wide|guarded] [--spread HZ] [--delay MS] "
                         "[--spread-bins N] "
                         "[--helper-db DB] [--helper-lead SECONDS] [--helper-tail SECONDS] "
                         "[--helper-aux-db DB|off] [--helper-assist] "
                         "[--energy-cutoff NUMBER] [--coherent-cutoff NUMBER] [--wrong-key] "
                         "[--en0 DB|--cn0 DB_HZ] [--cover-ratio POWER_RATIO] [--cover-fixture-seed N] "
                         "[--arrival SECONDS] [--carrier HZ] "
                         "[--ordinal-offset N] [--search-radius HZ] [--ordinals N] "
                         "[--configured-start] [--fine-phase] [--arrival-window SECONDS] [--hopping] "
                         "[--projection automatic|cpu|vulkan|cuda-fft|matrix-dft|bounded-dft] [--serial-projection] "
                         "[--serial-groups] "
                         "[--vulkan-adapters 1|2|3|4] "
                         "[--coherent automatic|cpu|vulkan] "
                         "[--fine-search automatic|cpu|tensor] "
                         "[--clock-ppm PPM] [--clock-trial PPM] [--drift HZ_PER_S] [--drift-trial HZ_PER_S] "
                         "[--covariance-width HZ] [--covariance-delay MS] "
                         "[--quiet] [--quiet-advance SECONDS] [--no-detector]\n"
                         "--arrival is the first transmitted sample; with Helper enabled it is the Helper lead start.\n"
                         "--seed sets the propagation realization. Every trial uses fresh cryptographic background noise.\n"
                         "Supported --waveform IDs\n";
            for (auto waveform : supported_waveforms)
                std::cout << "  " << waveform_id(waveform) << "  " << waveform_label(waveform) << '\n';
            std::exit(0);
        }
        if (flag == "--configured-start") {
            options.configured_start = true;
            options.arrival = 0;
            options.carrier = 0;
            options.clock_ppm = 0;
            options.drift = 0;
            continue;
        }
        if (flag == "--quiet") {
            options.quiet = true;
            continue;
        }
        if (flag == "--no-detector") {
            options.detector = false;
            continue;
        }
        if (flag == "--fine-phase") {
            options.fine_phase = true;
            continue;
        }
        if (flag == "--serial-projection") {
            options.serial_projection = true;
            continue;
        }
        if (flag == "--serial-groups") {
            options.serial_groups = true;
            continue;
        }
        if (flag == "--hopping") {
            options.hopping = true;
            continue;
        }
        if (flag == "--helper-assist") {
            options.helper_assist = true;
            continue;
        }
        if (flag == "--wrong-key") {
            options.wrong_key = true;
            continue;
        }
        if (i + 1 >= argc) throw std::invalid_argument("Missing value for " + std::string(flag));
        const std::string_view value(argv[++i]);
        if (flag == "--workers") options.workers = number<unsigned>(value, flag);
        else if (flag == "--jobs") options.jobs = number<unsigned>(value, flag);
        else if (flag == "--trials") options.trials = number<unsigned>(value, flag);
        else if (flag == "--copies") options.copies = number<unsigned>(value, flag);
        else if (flag == "--seed") options.seed = number<std::uint64_t>(value, flag);
        else if (flag == "--en0") { options.en0 = number<double>(value, flag); options.en0_explicit = true; }
        else if (flag == "--cn0") options.cn0_db_hz = number<double>(value, flag);
        else if (flag == "--energy-cutoff") options.energy_cutoff = number<float>(value, flag);
        else if (flag == "--coherent-cutoff") options.coherent_cutoff = number<float>(value, flag);
        else if (flag == "--cover-ratio") options.cover_ratio = number<double>(value, flag);
        else if (flag == "--cover-fixture-seed") options.cover_fixture_seed = number<std::uint64_t>(value, flag);
        else if (flag == "--waveform") options.waveform = parse_waveform(value);
        else if (flag == "--spread") options.spread_hz = number<double>(value, flag);
        else if (flag == "--delay") options.delay_ms = number<double>(value, flag);
        else if (flag == "--helper-db") { options.helper_db = number<double>(value, flag); options.helper_tx_option_seen = true; }
        else if (flag == "--helper-lead") { options.helper_lead = number<double>(value, flag); options.helper_tx_option_seen = true; }
        else if (flag == "--helper-tail") { options.helper_tail = number<double>(value, flag); options.helper_tx_option_seen = true; }
        else if (flag == "--helper-aux-db") {
            options.helper_tx_option_seen = true;
            if (value == "off") options.helper_aux_db.reset();
            else options.helper_aux_db = number<double>(value, flag);
        }
        else if (flag == "--position-pool") {
            if (value == "wide") options.position_pool = PositionPool::hf_wide_352;
            else if (value == "guarded") options.position_pool = PositionPool::hf_guarded_128;
            else throw std::invalid_argument("Position pool must be wide or guarded");
        }
        else if (flag == "--arrival") options.arrival = number<double>(value, flag);
        else if (flag == "--carrier") options.carrier = number<double>(value, flag);
        else if (flag == "--ordinal-offset") options.ordinal_offset = number<unsigned>(value, flag);
        else if (flag == "--search-radius") options.search_radius = number<float>(value, flag);
        else if (flag == "--ordinals") options.ordinals = number<unsigned>(value, flag);
        else if (flag == "--spread-bins") options.spread_bins = number<unsigned>(value, flag);
        else if (flag == "--hold") options.hold = number<unsigned>(value, flag);
        else if (flag == "--quiet-advance") options.quiet_advance = number<double>(value, flag);
        else if (flag == "--arrival-window") options.arrival_window = number<double>(value, flag);
        else if (flag == "--clock-ppm") options.clock_ppm = number<double>(value, flag);
        else if (flag == "--clock-trial") options.clock_trial = number<float>(value, flag);
        else if (flag == "--drift") options.drift = number<double>(value, flag);
        else if (flag == "--drift-trial") options.drift_trial = number<float>(value, flag);
        else if (flag == "--covariance-width") options.covariance_width = number<float>(value, flag);
        else if (flag == "--covariance-delay") options.covariance_delay = number<float>(value, flag);
        else if (flag == "--compute") {
            if (value == "automatic") options.compute = Compute::automatic;
            else if (value == "cpu") options.compute = Compute::cpu;
            else if (value == "gpu") options.compute = Compute::gpu;
            else throw std::invalid_argument("Compute must be automatic, cpu or gpu");
        } else if (flag == "--vulkan-adapters") {
            if (value != "1" && value != "2" && value != "3" && value != "4")
                throw std::invalid_argument("Vulkan adapter limit must be between one and four");
            options.vulkan_adapters = static_cast<unsigned>(value[0] - '0');
        } else if (flag == "--projection") {
            if (value == "automatic") options.projection = StageCompute::automatic;
            else if (value == "cpu") options.projection = StageCompute::cpu;
            else if (value == "vulkan") options.projection = StageCompute::accelerator;
            else if (value == "cuda-fft") options.projection = StageCompute::cuda_fft;
            else if (value == "matrix-dft") options.projection = StageCompute::matrix_dft;
            else if (value == "bounded-dft") options.projection = StageCompute::bounded_matrix_dft;
            else throw std::invalid_argument("Projection route must be automatic, cpu, vulkan, cuda-fft, matrix-dft or bounded-dft");
        } else if (flag == "--coherent") {
            if (value == "automatic") options.coherent = StageCompute::automatic;
            else if (value == "cpu") options.coherent = StageCompute::cpu;
            else if (value == "vulkan") options.coherent = StageCompute::accelerator;
            else throw std::invalid_argument("Coherent route must be automatic, cpu or vulkan");
        } else if (flag == "--fine-search") {
            if (value == "automatic") options.fine_search = StageCompute::automatic;
            else if (value == "cpu") options.fine_search = StageCompute::cpu;
            else if (value == "tensor") options.fine_search = StageCompute::accelerator;
            else throw std::invalid_argument("Fine-search route must be automatic, cpu or tensor");
        } else if (flag == "--channel") {
            if (value == "flat") options.channel = Channel::flat;
            else if (value == "two-ray") options.channel = Channel::two_ray;
            else if (value == "diffuse") options.channel = Channel::diffuse;
            else throw std::invalid_argument("Channel must be flat, two-ray or diffuse");
        } else {
            throw std::invalid_argument("Unknown option " + std::string(flag));
        }
    }
    if (options.jobs == 0 || options.trials == 0 || options.jobs > options.trials)
        throw std::invalid_argument("Trials and jobs must be positive, with jobs no greater than trials");
    if (options.workers && options.jobs > options.workers)
        throw std::invalid_argument("An explicit worker budget must cover all concurrent trial jobs");
    if (options.copies == 0 || options.copies > 64)
        throw std::invalid_argument("Copies must be from 1 through 64");
    if (!std::isfinite(options.en0) || options.en0 < -40 || options.en0 > 100)
        throw std::invalid_argument("Block E/N0 must be finite and between -40 and 100 dB");
    if (options.cn0_db_hz && (!std::isfinite(*options.cn0_db_hz) || options.en0_explicit))
        throw std::invalid_argument("--cn0 must be finite and cannot be combined with --en0");
    if (options.cn0_db_hz && options.hopping)
        throw std::invalid_argument("--cn0 is not supported with hopping; use block E/N0 explicitly");
    if (options.wrong_key && options.quiet)
        throw std::invalid_argument("--wrong-key cannot be combined with --quiet");
    if ((options.energy_cutoff && !std::isfinite(*options.energy_cutoff)) ||
        (options.coherent_cutoff && !std::isfinite(*options.coherent_cutoff)))
        throw std::invalid_argument("Decision cutoffs must be finite");
    if (!std::isfinite(options.cover_ratio) || options.cover_ratio < 0 || options.cover_ratio > 16)
        throw std::invalid_argument("Cover power ratio must be finite and between 0 and 16");
    if ((options.spread_hz && (!std::isfinite(*options.spread_hz) || *options.spread_hz < 0 || *options.spread_hz > 100)) ||
        (options.delay_ms && (!std::isfinite(*options.delay_ms) || *options.delay_ms < 0 || *options.delay_ms > 500)))
        throw std::invalid_argument("Spread must be 0..100 Hz and delay must be 0..500 ms");
    if ((options.helper_db && !std::isfinite(*options.helper_db)) ||
        !std::isfinite(options.helper_lead) || !std::isfinite(options.helper_tail) ||
        (options.helper_aux_db && !std::isfinite(*options.helper_aux_db)))
        throw std::invalid_argument("Helper settings must be finite");
    if (options.helper_tx_option_seen && !options.helper_db)
        throw std::invalid_argument("Helper transmit controls require --helper-db");
    if (options.helper_db && options.position_pool != PositionPool::hf_guarded_128)
        throw std::invalid_argument("Experimental Helper transmission requires --position-pool guarded");
    if (options.helper_assist && options.position_pool != PositionPool::hf_guarded_128)
        throw std::invalid_argument("Helper assistance requires --position-pool guarded");
    if ((options.helper_db || options.helper_assist) && options.hopping)
        throw std::invalid_argument("Helper transmission and assistance require non-hopping acquisition");
    if (options.helper_db && (options.hopping || options.configured_start))
        throw std::invalid_argument("Experimental Helper transmission requires ordinary non-hopping acquisition");
    if (options.helper_db && options.channel == Channel::flat &&
        ((options.spread_hz && *options.spread_hz != 0) || (options.delay_ms && *options.delay_ms != 0)))
        throw std::invalid_argument("A flat channel cannot have delay or Doppler spread");
    if (options.configured_start && (options.arrival != 0 || options.carrier != 0 ||
        options.ordinal_offset != 0 || options.clock_ppm != 0 || options.drift != 0))
        throw std::invalid_argument("Configured start requires zero arrival, carrier, clock, drift and ordinal offsets");
    if (!(options.quiet_advance >= 0 && options.quiet_advance <= 120) ||
        (options.quiet_advance > 0 && !options.quiet))
        throw std::invalid_argument("Quiet advance needs --quiet and must be between zero and 120 seconds");
    if (options.arrival_window && !(*options.arrival_window >= 0 && *options.arrival_window <= 20))
        throw std::invalid_argument("Arrival search window must be between zero and 20 seconds");
    if (options.ordinals == 0 || options.ordinals > 16 || options.ordinal_offset >= options.ordinals)
        throw std::invalid_argument("Ordinals must be from 1 through 16 and include the selected opening address");
    if (!(std::isfinite(options.search_radius) && options.search_radius >= std::abs(options.carrier) &&
          options.search_radius <= 31.25f))
        throw std::invalid_argument("Search radius must cover the carrier offset and be at most 31.25 Hz");
    return options;
}

struct Trial {
    bool success = false;
    bool data = true;
    bool complete = false;
    bool complete_after_data = false;
    bool wrong_data = false;
    unsigned data_count = 0;
    unsigned coherent_count = 0;
    unsigned statistical_count = 0;
    unsigned helper_aided_count = 0;
    unsigned completion_count = 0;
    std::uint64_t samples = 0;
    double block_en0_db = 0;
    std::optional<double> helper_carrier_hz;
    std::uint64_t helper_observed_through = 0;
    Processing processing;
    std::string error;
};

Trial run_trial(const Options& options, unsigned trial, unsigned workers) {
    Trial result;
    try {
        Profile profile;
        profile.copies = options.copies;
        profile.cells_per_tone = options.hold;
        profile.hopping = options.hopping;
        profile.position_pool = options.position_pool;
        profile.waveform = options.waveform;
        profile.validate();
        const auto iq_rate = profile.iq_rate();
        const double block_en0 = options.cn0_db_hz
            ? *options.cn0_db_hz + 10.0 * std::log10(double(profile.block_samples()) / iq_rate)
            : options.en0;
        if (!std::isfinite(block_en0) || block_en0 < -40 || block_en0 > 100)
            throw std::invalid_argument("Converted block E/N0 from --cn0 must be between -40 and 100 dB");
        result.block_en0_db = block_en0;
        Search search;
        search.first_ordinal = profile.epoch;
        search.ordinal_count = options.ordinals;
        search.spread_bins = options.spread_bins;
        search.carrier_radius_hz = options.search_radius;
        search.workers = workers;
        search.vulkan_adapter_limit = options.vulkan_adapters;
        search.compute = options.compute;
        search.configured_start = options.configured_start;
        search.keep_detector = options.detector;
        search.fine_phase_search = options.fine_phase;
        search.projection_compute = options.projection;
        search.projection_lookahead = !options.serial_projection;
        search.coarse_group_batching = !options.serial_groups;
        search.coherent_compute = options.coherent;
        search.tensor_compute = options.fine_search;
        search.helper_assistance = options.helper_assist;
        if (options.energy_cutoff) {
            search.energy_cutoff = *options.energy_cutoff;
            search.acquisition_energy_cutoff = *options.energy_cutoff;
        }
        if (options.coherent_cutoff) search.coherent_cutoff = *options.coherent_cutoff;
        search.clock_trial_ppm = options.clock_trial;
        search.drift_trial_hz_per_second = options.drift_trial;
        search.diffuse_covariance_hz = options.covariance_width;
        search.covariance_delay_ms = options.covariance_delay;
        if (options.arrival_window)
            search.acquisition_window_samples = unsigned(std::ceil(*options.arrival_window * iq_rate));
        search.spread = true;

        Simulation channel;
        channel.channel = options.channel;
        channel.block_en0_db = block_en0;
        channel.wrong_key_control = options.wrong_key;
        channel.seed = options.seed + std::uint64_t(trial) * 0x9e3779b97f4a7c15ULL;
        channel.source_ordinal_offset = options.ordinal_offset;
        channel.carrier_hz = options.carrier;
        channel.arrival_seconds = options.arrival;
        channel.drift_hz_per_second = options.drift;
        channel.clock_ppm = options.clock_ppm;
        channel.delay_ms = options.delay_ms.value_or(options.channel == Channel::flat ? 0.0 : 1.0);
        channel.spread_hz = options.spread_hz.value_or(options.channel == Channel::flat ? 0.0 : .5);
        channel.cover_power_ratio = options.cover_ratio;
        if (options.cover_fixture_seed)
            channel.cover_fixture_seed = *options.cover_fixture_seed + std::uint64_t(trial) * 0x9e3779b97f4a7c15ULL;
        if (options.helper_db) {
            HelperTransmit helper;
            helper.lead_seconds = options.helper_lead;
            helper.tail_seconds = options.helper_tail;
            helper.high_pilot_to_data_db = *options.helper_db;
            helper.auxiliary_to_data_db = options.helper_aux_db;
            channel.helper = helper;
        }

        const auto key = datapump::Crypto::amateur();
        const std::array<std::uint16_t, 1> payloads{173};
        const auto started = std::chrono::steady_clock::now();
        const auto observe = [&](std::span<const Receipt> receipts, const Processing& processing) {
            result.samples = processing.received;
            result.processing = processing;
            if (processing.helper_carrier_hz) {
                result.helper_carrier_hz = processing.helper_carrier_hz;
                result.helper_observed_through = processing.helper_observed_through;
            }
            for (const auto& receipt : receipts) {
                if (receipt.decision == Decision::data) {
                    ++result.data_count;
                    if (receipt.coherent_window) ++result.coherent_count;
                    if (receipt.statistical) ++result.statistical_count;
                    if (receipt.helper_aided) ++result.helper_aided_count;
                    const bool correct = receipt.payload && *receipt.payload == payloads.front();
                    result.wrong_data = result.wrong_data || !correct;
                    result.data = result.data && correct;
                }
                if (receipt.decision == Decision::complete) {
                    result.complete = true;
                    result.complete_after_data = result.data_count == payloads.size();
                    ++result.completion_count;
                }
            }
        };
        if (options.quiet) {
            Receiver receiver(profile, key, search);
            const auto variance = static_cast<double>(profile.block_samples()) /
                                 std::pow(10.0, block_en0 / 10.0);
            datapump::background_noise::Generator noise({.mode = datapump::background_noise::Mode::RelativeWatts,
                .value = variance, .reference_mean_square = 1., .reference_watts = 1.});
            const std::size_t samples = profile.block_samples() + 15 * 64 +
                profile.tone_samples() + 4 * 64 + 1 +
                std::size_t(std::ceil(options.quiet_advance * iq_rate));
            constexpr std::size_t chunk_size = 4096;
            for (std::size_t offset = 0; offset < samples; offset += chunk_size) {
                const auto count = std::min(chunk_size, samples - offset);
                std::vector<Sample> chunk(count);
                for (auto& sample : chunk)
                    sample = static_cast<Sample>(noise.gaussian_complex());
                const auto receipts = receiver.push(chunk);
                observe(receipts, receiver.processing());
            }
            result.processing = receiver.processing();
            result.samples = result.processing.received;
            result.data = false;
            result.complete = result.completion_count > 0;
            result.success = result.data_count == 0 && result.completion_count == 0;
        } else if (options.wrong_key) {
            result.processing = simulate(profile, key, search, payloads, channel,
                [&](SessionUpdate update) { observe(update.receipts, update.processing); });
            result.data = result.data_count == 0;
            result.complete = result.completion_count != 0;
            result.success = result.data_count == 0 && result.completion_count == 0;
        } else {
            result.processing = simulate(profile, key, search, payloads, channel,
                [&](SessionUpdate update) { observe(update.receipts, update.processing); });
            result.data = result.data && result.data_count == payloads.size();
            result.success = result.data && result.data_count == payloads.size() &&
                             result.complete && result.complete_after_data &&
                             result.completion_count == 1;
        }
        const auto elapsed = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - started).count();
        result.processing.elapsed_seconds = elapsed;
    } catch (const std::exception& error) {
        result.error = error.what();
    }
    return result;
}

void print_work(std::string_view name, const Work& work) {
    std::cout << ' ' << name << "_assignments=" << work.assignments
              << ' ' << name << "_units=" << work.units
              << ' ' << name << "_seconds=" << work.total_seconds;
}

} // namespace

int main(int argc, char** argv) {
    try {
        const auto options = parse(argc, argv);
        const auto energy_cutoff = options.energy_cutoff.value_or(Search{}.energy_cutoff);
        const auto acquisition_cutoff = options.configured_start ? energy_cutoff :
            options.energy_cutoff.value_or(options.waveform == Waveform::standard ? energy_cutoff :
                std::max(energy_cutoff, compact_acquisition_energy_cutoff));
        const auto host = datapump::execution::host_resources(false);
        const auto total_workers = options.workers ? options.workers : std::max(1u, 2 * host.hardware_threads);
        if (options.jobs > total_workers)
            throw std::invalid_argument("Concurrent trial jobs exceed the resolved native worker budget");
        const auto per_trial_workers = std::max(1u, total_workers / options.jobs);
        std::vector<Trial> results(options.trials);
        std::atomic<unsigned> next{0};
        std::vector<std::jthread> jobs;
        jobs.reserve(options.jobs);
        const auto whole_start = std::chrono::steady_clock::now();
        for (unsigned job = 0; job < options.jobs; ++job) {
            jobs.emplace_back([&] {
                while (true) {
                    const auto trial = next.fetch_add(1);
                    if (trial >= options.trials) return;
                    results[trial] = run_trial(options, trial, per_trial_workers);
                }
            });
        }
        for (auto& job : jobs) job.join();
        const auto whole_elapsed = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - whole_start).count();

        bool success = true;
        std::uint64_t samples = 0, gpu_units = 0, cpu_units = 0, coherent_units = 0, projection_units = 0;
        for (unsigned trial = 0; trial < options.trials; ++trial) {
            const auto& result = results[trial];
            success = success && result.success;
            samples += result.samples;
            gpu_units += result.processing.gpu.units;
            cpu_units += result.processing.cpu.units;
            coherent_units += result.processing.coherent.units;
            projection_units += result.processing.projection.units;
            std::cout << std::setprecision(std::numeric_limits<float>::max_digits10)
                      << "trial=" << trial << " status=" << (result.success ? "passed" : "failed")
                      << " data=" << result.data << " quiet_complete=" << result.complete
                      << " wrong_data=" << result.wrong_data << " quiet_input=" << options.quiet
                      << " wrong_key_input=" << options.wrong_key
                      << " data_words=" << result.data_count << " completion_count=" << result.completion_count
                      << " coherent_words=" << result.coherent_count << " statistical_words=" << result.statistical_count
                      << " helper_aided_words=" << result.helper_aided_count
                      << " energy_cutoff=" << energy_cutoff << " acquisition_energy_cutoff=" << acquisition_cutoff
                      << " coherent_cutoff=" << options.coherent_cutoff.value_or(20.0f)
                      << " block_en0_db=" << result.block_en0_db
                      << " acquisition_exhausted=" << result.processing.acquisition_exhausted
                      << " projection_route=" << (result.processing.projection_route.empty() ? "unreported" : result.processing.projection_route)
                      << " projection_device=" << (result.processing.projection_device.empty() ? "none" : result.processing.projection_device)
                      << " projection_status=" << (result.processing.projection_status.empty() ? "none" : result.processing.projection_status)
                      << " coherent_route=" << (result.processing.coherent_route.empty() ? "unreported" : result.processing.coherent_route)
                      << " coherent_status=" << (result.processing.coherent_status.empty() ? "none" : result.processing.coherent_status)
                      << " tensor_route=" << (result.processing.tensor_route.empty() ? "unreported" : result.processing.tensor_route)
                      << " tensor_device=" << (result.processing.tensor_device.empty() ? "none" : result.processing.tensor_device)
                      << " tensor_status=" << (result.processing.tensor_status.empty() ? "none" : result.processing.tensor_status)
                      << " backlog_samples=" << result.processing.backlog_samples
                      << " peak_backlog_samples=" << result.processing.peak_backlog_samples
                      << " samples=" << result.samples << " route=" << result.processing.route
                      << " device=" << (result.processing.device.empty() ? "unavailable" : result.processing.device)
                      << " device_status=" << (result.processing.device_status.empty() ? "none" : result.processing.device_status);
            print_work("cpu", result.processing.cpu);
            print_work("gpu", result.processing.gpu);
            print_work("coherent", result.processing.coherent);
            print_work("statistical", result.processing.statistical);
            print_work("projection", result.processing.projection);
            print_work("projection_vulkan", result.processing.projection_vulkan);
            print_work("projection_cuda_fft", result.processing.projection_cuda_fft);
            print_work("projection_matrix_dft", result.processing.projection_matrix_dft);
            print_work("projection_split", result.processing.projection_split);
            print_work("projection_split_cpu", result.processing.projection_split_cpu);
            print_work("projection_prefetch", result.processing.projection_prefetch);
            print_work("projection_prefetch_gpu", result.processing.projection_prefetch_gpu);
            print_work("projection_bounded_matrix", result.processing.projection_bounded_matrix);
            print_work("projection_clock", result.processing.projection_clock);
            print_work("scoring_overlap", result.processing.scoring_overlap);
            std::cout << " scoring_audits=" << result.processing.scoring_audits
                      << " scoring_audit_failures=" << result.processing.scoring_audit_failures
                      << " scoring_audit_energy_difference=" << result.processing.scoring_audit_energy_difference
                      << " scoring_audit_coherent_difference=" << result.processing.scoring_audit_coherent_difference;
            std::cout << " coarse_groups_batched=" << result.processing.coarse_groups_batched
                      << " coarse_groups_discarded=" << result.processing.coarse_groups_discarded
                      << " projection_matrix_confirmations=" << result.processing.projection_matrix_confirmations
                      << " projection_matrix_fft_fallbacks=" << result.processing.projection_matrix_fft_fallbacks
                      << " projection_bounded_quiet_tiles=" << result.processing.projection_bounded_quiet_tiles
                      << " projection_prefetch_hits=" << result.processing.projection_prefetch_hits
                      << " projection_prefetch_unused=" << result.processing.projection_prefetch_unused
                      << " projection_prefetch_peak_bytes=" << result.processing.projection_prefetch_peak_bytes
                      << " projection_queue_wait_seconds=" << result.processing.projection_queue_wait_seconds
                      << " projection_clock_reused_cells=" << result.processing.projection_clock_reused_cells
                      << " projection_shared_cells=" << result.processing.projection_shared_cells
                      << " projection_input_bytes=" << result.processing.projection_input_bytes
                      << " projection_output_bytes=" << result.processing.projection_output_bytes
                      << " projection_upload_seconds=" << result.processing.projection_upload_seconds
                      << " projection_command_seconds=" << result.processing.projection_command_seconds
                      << " projection_readback_seconds=" << result.processing.projection_readback_seconds
                      << " gpu_map_bytes_total=" << result.processing.gpu_map_bytes_total;
            print_work("coherent_vulkan", result.processing.coherent_vulkan);
            print_work("coherent_tensor", result.processing.coherent_tensor);
            print_work("schedule", result.processing.schedule);
            print_work("timing", result.processing.timing);
            print_work("helper", result.processing.helper);
            for (const auto& adapter : result.processing.adapters) {
                std::cout << " adapter_uuid=";
                constexpr std::string_view hex = "0123456789abcdef";
                for (const auto byte : adapter.uuid) std::cout << hex[byte >> 4] << hex[byte & 15];
                print_work("adapter_energy", adapter.energy);
                print_work("adapter_coherent", adapter.coherent);
                print_work("adapter_projection", adapter.projection);
                print_work("adapter_tensor", adapter.tensor);
            }
            if (result.processing.gpu.assignments)
                std::cout << " gpu_last_upload_seconds=" << result.processing.upload_seconds
                          << " gpu_last_command_seconds=" << result.processing.command_seconds
                          << " gpu_last_readback_seconds=" << result.processing.readback_seconds
                          << " gpu_last_refine_seconds=" << result.processing.refine_seconds
                          << " gpu_last_row_bytes=" << result.processing.row_bytes
                          << " gpu_last_map_bytes=" << result.processing.map_bytes;
            if (result.helper_carrier_hz)
                std::cout << " helper_carrier_hz=" << *result.helper_carrier_hz
                          << " helper_observed_through=" << result.helper_observed_through;
            if(result.processing.energy_maximum) std::cout << " energy_max=" << *result.processing.energy_maximum;
            if(result.processing.coherent_maximum) std::cout << " coherent_max=" << *result.processing.coherent_maximum;
            if(result.processing.statistical_maximum) std::cout << " statistical_max=" << *result.processing.statistical_maximum;
            if (!result.error.empty()) std::cout << " error=" << result.error;
            std::cout << '\n';
        }
        std::cout << "trials=" << options.trials << " jobs=" << options.jobs
                  << " waveform=" << waveform_id(options.waveform)
                  << " iq_rate=" << Profile{.waveform = options.waveform}.iq_rate()
                  << " background_noise=fresh_cryptographic"
                  << " cover_power_ratio=" << options.cover_ratio
                  << " cover_seed=" << (options.cover_fixture_seed ? "fixture" : "fresh")
                  << " cn0_db_hz=" << (options.cn0_db_hz ? std::to_string(*options.cn0_db_hz) : "not_set")
                  << " position_pool=" << (options.position_pool == PositionPool::hf_guarded_128 ? "guarded" : "wide")
                  << " helper_tx=" << (options.helper_db ? "on" : "off")
                  << " helper_db=" << (options.helper_db ? std::to_string(*options.helper_db) : "not_set")
                  << " helper_aux_db=" << (options.helper_aux_db ? std::to_string(*options.helper_aux_db) : "off")
                  << " helper_lead_seconds=" << options.helper_lead
                  << " helper_tail_seconds=" << options.helper_tail
                  << " helper_assist=" << options.helper_assist
                  << " projection_request=" << (options.projection == StageCompute::cpu ? "cpu" :
                        options.projection == StageCompute::accelerator ? "vulkan" :
                        options.projection == StageCompute::cuda_fft ? "cuda-fft" :
                        options.projection == StageCompute::matrix_dft ? "matrix-dft" :
                        options.projection == StageCompute::bounded_matrix_dft ? "bounded-dft" : "automatic")
                  << " serial_projection=" << options.serial_projection
                  << " serial_groups=" << options.serial_groups
                  << " coherent_request=" << (options.coherent == StageCompute::cpu ? "cpu" : options.coherent == StageCompute::accelerator ? "vulkan" : "automatic")
                  << " fine_search_request=" << (options.fine_search == StageCompute::cpu ? "cpu" : options.fine_search == StageCompute::accelerator ? "tensor" : "automatic")
                  << " fine_phase=" << options.fine_phase
                  << " energy_cutoff=" << energy_cutoff << " acquisition_energy_cutoff=" << acquisition_cutoff
                  << " coherent_cutoff=" << options.coherent_cutoff.value_or(20.0f)
                  << " workers_per_job=" << per_trial_workers << " samples=" << samples
                  << " complete_wall_seconds=" << whole_elapsed
                  << " samples_per_second=" << (whole_elapsed > 0 ? samples / whole_elapsed : 0)
                  << " gpu_units=" << gpu_units << " cpu_units=" << cpu_units
                  << " coherent_units=" << coherent_units
                  << " projection_units=" << projection_units
                  << " status=" << (success ? "passed" : "failed") << '\n';
        return success ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
