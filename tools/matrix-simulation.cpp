#include "datapump/background_noise.hpp"
#include "datapump/crypto.hpp"
#include "datapump/execution_resources.hpp"
#include "datapump/matrix/link_plan.hpp"
#include "datapump/matrix/message.hpp"
#include "datapump/matrix/session.hpp"
#include "datapump/tuning.hpp"
#include "../src/frequency_parse.hpp"

#include <algorithm>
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
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#if defined(__linux__) || defined(__APPLE__)
#include <sys/resource.h>
#endif

namespace {
using namespace datapump::matrix;

constexpr UtcTime synthetic_utc_start{std::chrono::seconds{1'800'000'000}};
constexpr double max_arrival_window_seconds = 20.;

struct Options {
    Compute compute = Compute::automatic;
    Channel channel = Channel::diffuse;
    std::optional<LinkInputs> declaration;
    bool link_auto = false;
    bool plan_only = false;
    bool at_reserve = false;
    bool link_budget_explicit = false;
    bool geometry_explicit = false;
    bool oscillator_wander = true;
    bool manual_channel = false;
    bool compute_explicit = false;
    bool vulkan_adapters_explicit = false;
    bool search_radius_explicit = false;
    bool clock_search_explicit = false;
    bool spread_bins_explicit = false;
    unsigned workers = 0;
    unsigned vulkan_adapters = 2;
    unsigned jobs = 1;
    unsigned trials = 1;
    unsigned copies = 2;
    std::optional<FecChannel> fec_channel;
    std::optional<double> rf_shift_hz;
    unsigned hold = 1;
    unsigned spread_bins = 1;
    double en0 = 32;
    std::optional<double> cn0_db_hz;
    bool en0_explicit = false;
    double cover_ratio = 0;
    std::optional<std::uint64_t> cover_fixture_seed;
    std::optional<double> spread_hz;
    std::optional<double> delay_ms;
    double common_doppler_hz = 0.;
    std::vector<SimulationPathGain> path_gains;
    std::vector<SimulationImpulse> impulses;
    std::optional<SimulationRadioRestart> radio_restart;
    std::optional<SimulationDataOutage> data_outage;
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
    std::uint16_t payload = 173;
    bool configured_start = false;
    bool quiet = false;
    std::optional<unsigned> quiet_slots;
    double quiet_advance = 0;
    std::optional<double> quiet_window;
    std::optional<double> quiet_listen;
    bool detector = true;
    bool fine_phase = false;
    StageCompute projection = StageCompute::automatic;
    bool serial_projection = false;
    bool serial_groups = false;
    StageCompute coherent = StageCompute::automatic;
    StageCompute fine_search = StageCompute::automatic;
    bool hopping = false;
    std::optional<double> arrival_window;
    std::optional<double> utc_clock_offset;
    std::optional<std::uint64_t> data_address;
    std::optional<std::int64_t> data_utc_ns;
    std::optional<unsigned> ordinal_offset;
    double arrival = .37;
    double carrier = .7;
    double clock_ppm = 30;
    double drift = .0002;
    float clock_trial = 0, clock_tolerance = 0;
    std::optional<float> drift_trial;
    std::optional<float> long_carrier_wander_hz;
    std::optional<float> covariance_width;
    float covariance_delay = 0;
    float search_radius = 18.75f;
    std::optional<unsigned> ordinals;
};

template<class T>
T number(std::string_view value, std::string_view flag) {
    T result{};
    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), result);
    if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size())
        throw std::invalid_argument("Invalid value for " + std::string(flag));
    return result;
}

struct IntervalArgument {
    SimulationInterval interval;
    std::string_view level;
};

IntervalArgument interval_argument(std::string_view value, std::string_view flag) {
    const auto first = value.find(':');
    const auto second = first == value.npos ? value.npos : value.find(':', first + 1);
    if (second == value.npos)
        throw std::invalid_argument("Expected START_S:DURATION_S:LEVEL for " + std::string(flag));
    const auto start = number<double>(value.substr(0, first), flag);
    const auto duration = number<double>(value.substr(first + 1, second - first - 1), flag);
    return {{start, duration}, value.substr(second + 1)};
}

Options parse(int argc, char** argv) {
    Options options;
    const auto link_carrier = std::any_of(argv + 1, argv + argc, [](const char* argument) {
        return std::string_view(argument) == "--link-auto";
    });
    bool carrier_motion_declared = false;
    bool auto_waveform_requested = false;
    bool receive_tuning_declared = false;
    std::optional<double> receive_tuning_error_hz;
    std::optional<double> if_frequency_hz;
    std::optional<std::string_view> if_oscillator;
    std::optional<std::string_view> receive_if;
    const auto declare_carrier_motion = [&]() -> LinkInputs& {
        if (carrier_motion_declared)
            throw std::invalid_argument("Select one Matrix carrier motion declaration.");
        carrier_motion_declared = true;
        if (!options.declaration) options.declaration.emplace();
        return *options.declaration;
    };
    for (int i = 1; i < argc; ++i) {
        const std::string_view flag(argv[i]);
        if (flag == "--help") {
            std::cout << "matrix_simulation [--compute automatic|cpu|gpu] [--workers N] "
                         "[--channel flat|two-ray|diffuse|bounded-rays] [--fec-channel LABEL] [--seed N] [--trials N] [--jobs N] [--payload 0..1023] "
                         "[--link-auto [--carrier auto|FREQUENCY] [--tx-dbm DBM --path-loss-db DB --noise-dbm-hz DBM_HZ --extra-margin-db DB] [--at-reserve]] "
                         "[--oscillator ID --rf-oscillator ID --shift HZ --spread-preset ID] "
                         "[--if-frequency HZ --if-oscillator ID] [--rx-tuning-error-hz auto|HZ] "
                         "[--receive-if auto|ordinary|wide-eme|wide-eme-coarse] "
                         "[--oscillator-environment auto|steady-room|indoor-hvac|rapid-thermal|verified-lock|offset-only "
                         "| --carrier-slew-hz-per-second HZ_PER_S|unknown | --experimental-daily-carrier] "
                         "[--baseband-oscillator-environment ID] [--rf-oscillator-environment ID] "
                         "[--oscillator-motion daily|stationary] "
                         "[--long-carrier-wander-hz HZ] "
                         "[--waveform ID|auto] "
                         "[--copies N] [--hold CELLS] [--position-pool wide|guarded] [--spread HZ] [--delay MS] "
                         "[--path-gain START_S:DURATION_S:DB|off] [--impulse START_S:DURATION_S:DB] [--common-doppler-hz HZ] "
                         "[--radio-restart START_S:DURATION_S:FROM:TO] "
                         "[--data-outage FIRST_TONE:TONE_COUNT[:RETURN_FRACTION|phase]] "
                         "[--spread-bins N] "
                         "[--helper-db DB] [--helper-lead SECONDS] [--helper-tail SECONDS] "
                         "[--helper-aux-db DB|off] [--helper-assist] "
                         "[--energy-cutoff NUMBER] [--coherent-cutoff NUMBER] [--wrong-key] "
                         "[--en0 DB|--cn0 DB_HZ] [--cover-ratio POWER_RATIO] [--cover-fixture-seed N] "
                         "[--arrival SECONDS] [--carrier HZ] "
                         "[--ordinals N] [--ordinal-offset N] [--utc-clock-offset SECONDS] [--search-radius HZ] "
                         "[--data-address N|--data-utc-ns N] "
                         "[--configured-start] [--fine-phase] [--arrival-window SECONDS] [--hopping] "
                         "[--projection automatic|cpu|vulkan|cuda-fft|matrix-dft|bounded-dft] [--serial-projection] "
                         "[--serial-groups] "
                         "[--vulkan-adapters 1|2|3|4] "
                         "[--coherent automatic|cpu|vulkan] "
                         "[--fine-search automatic|cpu|tensor] "
                         "[--clock-ppm PPM] [--clock-trial PPM] [--clock-tolerance-ppm PPM] "
                         "[--drift HZ_PER_S] [--drift-trial HZ_PER_S] "
                         "[--covariance-width HZ] [--covariance-delay MS] "
                         "[--quiet-slots 1|2|5] [--quiet] [--quiet-advance SECONDS] [--quiet-window-seconds SECONDS] [--no-detector]\n"
                         "[--quiet-listen-seconds SECONDS]\n"
                         "--fec-channel accepts 1 to 5 lowercase ASCII letters or 1 to 5 digits.\n"
                         "--link-auto applies the declared link's waveform and receiver search on the UTC calendar.\n"
                         "With --link-auto, --carrier is the absolute RF frequency, including --shift. Otherwise it is the manual offset in Hz.\n"
                         "With --link-auto, --if-frequency and --if-oscillator declare an independent IF radio in the positive RF shift.\n"
                         "--receive-if auto can choose wide EME when necessary. ordinary restricts Auto to the ordinary IF.\n"
                         "wide-eme declares custom wide EME receive hardware. wide-eme-coarse uses ±3500 Hz after external tuning.\n"
                         "When the link needs a receiver scan, a DATA replay uses the recommended lead-in before its payload.\n"
                         "--rx-tuning-error-hz declares a positive RF residual bound up to 3500 Hz after external tuning,\n"
                         "valid throughout capture, or Auto to use the full oscillator allowance.\n"
                         "--data-outage FIRST_TONE:TONE_COUNT:phase resets RF phase on return while the oscillator keeps running.\n"
                         "--waveform sub9 uses --link-auto with the none, sub9-best, or sub9-moderate spread preset.\n"
                         "--plan-only prints the --link-auto decision and exits before simulation.\n"
                         "--at-reserve subtracts the requested margin from the link C/N0 for the test.\n"
                         "--oscillator-environment selects an engineering slew allowance for the named oscillators.\n"
                         "The per-reference settings override it for independent oscillators. A shared reference uses the baseband environment.\n"
                         "Auto is the default for a declared link and uses equipment-specific operating allowances.\n"
                         "Verified lock uses the tight envelope for a qualified GPSDO output.\n"
                         "--carrier-slew-hz-per-second overrides the allowance with a measured relative rate.\n"
                         "Use 'unknown' as an alias for the offset-only environment.\n"
                         "--experimental-daily-carrier enables the historical daily-motion comparison.\n"
                         "--oscillator-motion stationary holds the simulated carrier at its seeded constant offset.\n"
                         "For rolling long holds, vulkan selects GPU FFT and matrix-dft selects Vulkan Tensor projection.\n"
                         "--quiet-window-seconds times two consecutive receiver pushes after the first scored group.\n"
                         "With this option --quiet-advance supplies extra warm-up before timing.\n"
                         "--quiet-listen-seconds streams fresh Gaussian noise through one receiver for a continuous interval.\n"
                         "--arrival is the first transmitted sample; with Helper enabled it is the Helper lead start.\n"
                         "--utc-clock-offset selects the UTC calendar instead of ordinal controls. A positive value makes\n"
                         "the receiver clock read later. The test input range is -60 to +60 seconds.\n"
                         "--data-address replays a DATA UTC address with one legal opening. --data-utc-ns specifies\n"
                         "the exact physical opening in Unix UTC nanoseconds when an address has several openings.\n"
                         "Both date the first transmitted word of the lead-in when one is used.\n"
                         "--clock-tolerance-ppm allows tracked timing slip without resampling in blind held-tone search.\n"
                         "--path-gain changes received signal power (off for blackout). --impulse adds broadband noise\n"
                         "power relative to the background. Both are repeatable and timed from the first capture sample.\n"
                         "--radio-restart interrupts RF from a time measured from first DATA, then resumes the same word\n"
                         "with independent phase. FROM and TO are signed fractions of the declared RF tolerance.\n"
                         "Use zero for both with a shared reference to reset only phase.\n"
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
        if (flag == "--link-auto") {
            options.link_auto = true;
            if (!options.declaration) options.declaration.emplace();
            continue;
        }
        if (flag == "--plan-only") {
            options.plan_only = true;
            continue;
        }
        if (flag == "--at-reserve") {
            options.at_reserve = true;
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
            options.geometry_explicit = true;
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
        if (flag == "--experimental-daily-carrier") {
            declare_carrier_motion().experimental_daily_carrier = true;
            continue;
        }
        if (i + 1 >= argc) throw std::invalid_argument("Missing value for " + std::string(flag));
        const std::string_view value(argv[++i]);
        if ((flag == "--carrier" && !link_carrier) || flag == "--clock-ppm" || flag == "--drift" || flag == "--channel" ||
            flag == "--spread" || flag == "--delay") options.manual_channel = true;
        if ((flag == "--waveform" && value != "auto" && value != "sub9") || flag == "--copies" ||
            flag == "--hold" || flag == "--position-pool")
            options.geometry_explicit = true;
        const bool budget_field = flag == "--tx-dbm" || flag == "--path-loss-db" || flag == "--noise-dbm-hz" ||
            flag == "--extra-margin-db";
        if (budget_field) options.link_budget_explicit = true;
        if (flag == "--oscillator" || flag == "--rf-oscillator" ||
            flag == "--spread-preset" || budget_field) {
            if (!options.declaration) options.declaration.emplace();
        }
        if (flag == "--workers") options.workers = number<unsigned>(value, flag);
        else if (flag == "--jobs") options.jobs = number<unsigned>(value, flag);
        else if (flag == "--trials") options.trials = number<unsigned>(value, flag);
        else if (flag == "--copies") options.copies = number<unsigned>(value, flag);
        else if (flag == "--fec-channel") {
            if (options.fec_channel) throw std::invalid_argument("Repeated option --fec-channel");
            try {
                options.fec_channel = FecChannel::parse(value);
            } catch (const std::invalid_argument& error) {
                throw std::invalid_argument(std::string(flag) + ": " + error.what());
            }
        }
        else if (flag == "--seed") options.seed = number<std::uint64_t>(value, flag);
        else if (flag == "--data-address") options.data_address = number<std::uint64_t>(value, flag);
        else if (flag == "--data-utc-ns") options.data_utc_ns = number<std::int64_t>(value, flag);
        else if (flag == "--payload") {
            options.payload = number<std::uint16_t>(value, flag);
            if (options.payload > 1023) throw std::invalid_argument("--payload requires a ten-bit value (0–1023)");
        }
        else if (flag == "--en0") { options.en0 = number<double>(value, flag); options.en0_explicit = true; }
        else if (flag == "--cn0") options.cn0_db_hz = number<double>(value, flag);
        else if (flag == "--tx-dbm") options.declaration->transmit_dbm = number<double>(value, flag);
        else if (flag == "--path-loss-db") options.declaration->path_loss_db = number<double>(value, flag);
        else if (flag == "--noise-dbm-hz") options.declaration->noise_dbm_hz = number<double>(value, flag);
        else if (flag == "--extra-margin-db") options.declaration->reserve_db = number<double>(value, flag);
        else if (flag == "--oscillator") options.declaration->baseband_oscillator = value;
        else if (flag == "--rf-oscillator") options.declaration->shift_oscillator = value;
        else if (flag == "--shift") {
            if (options.rf_shift_hz) throw std::invalid_argument("Repeated option --shift");
            options.rf_shift_hz = number<double>(value, flag);
            if (!std::isfinite(*options.rf_shift_hz) || std::abs(*options.rf_shift_hz) > max_rf_shift_hz)
                throw std::invalid_argument("--shift requires a finite RF translation within 300 GHz");
        }
        else if (flag == "--spread-preset") options.declaration->spread = value;
        else if (flag == "--if-frequency") {
            if (if_frequency_hz) throw std::invalid_argument("Repeated option --if-frequency");
            if_frequency_hz = datapump::frequency_input::parse(value);
            if (!if_frequency_hz || *if_frequency_hz <= 0. || *if_frequency_hz > 300.e9)
                throw std::invalid_argument("--if-frequency requires a positive IF frequency up to 300 GHz");
        }
        else if (flag == "--if-oscillator") {
            if (if_oscillator) throw std::invalid_argument("Repeated option --if-oscillator");
            if_oscillator = datapump::tuning::parse_oscillator_preset(value).id;
        }
        else if (flag == "--receive-if") {
            if (receive_if) throw std::invalid_argument("Repeated option --receive-if");
            if (value != "auto" && value != "ordinary" && value != "wide-eme" && value != "wide-eme-coarse")
                throw std::invalid_argument("--receive-if requires auto, ordinary, wide-eme or wide-eme-coarse");
            receive_if = value;
        }
        else if (flag == "--rx-tuning-error-hz") {
            if (receive_tuning_declared) throw std::invalid_argument("Repeated option --rx-tuning-error-hz");
            receive_tuning_declared = true;
            if (value != "auto" && value != "Auto") {
                receive_tuning_error_hz = datapump::frequency_input::parse(value);
                if (!receive_tuning_error_hz || *receive_tuning_error_hz <= 0. || *receive_tuning_error_hz > 3500.)
                    throw std::invalid_argument("--rx-tuning-error-hz requires Auto or a positive bound up to 3500 Hz");
            }
        }
        else if (flag == "--oscillator-environment")
            declare_carrier_motion().oscillator_environment = parse_oscillator_environment(value);
        else if (flag == "--baseband-oscillator-environment" || flag == "--rf-oscillator-environment") {
            if (!options.declaration) options.declaration.emplace();
            auto& inputs = *options.declaration;
            auto& environment = flag == "--baseband-oscillator-environment" ? inputs.baseband_oscillator_environment :
                inputs.rf_oscillator_environment;
            if (environment) throw std::invalid_argument("Repeated option " + std::string(flag));
            environment = parse_oscillator_environment(value);
        }
        else if (flag == "--carrier-slew-hz-per-second") {
            auto& inputs = declare_carrier_motion();
            if (value == "unknown") inputs.oscillator_environment = OscillatorEnvironment::offset_only;
            else inputs.carrier_slew_hz_per_second = number<double>(value, flag);
        }
        else if (flag == "--oscillator-motion") {
            if (value == "daily") {
                options.oscillator_wander = true;
                declare_carrier_motion().experimental_daily_carrier = true;
            } else if (value == "stationary") {
                if (!options.declaration) options.declaration.emplace();
                options.oscillator_wander = false;
            } else {
                throw std::invalid_argument("Oscillator motion must be daily or stationary");
            }
        }
        else if (flag == "--energy-cutoff") options.energy_cutoff = number<float>(value, flag);
        else if (flag == "--coherent-cutoff") options.coherent_cutoff = number<float>(value, flag);
        else if (flag == "--cover-ratio") options.cover_ratio = number<double>(value, flag);
        else if (flag == "--cover-fixture-seed") options.cover_fixture_seed = number<std::uint64_t>(value, flag);
        else if (flag == "--waveform") {
            if (value == "auto") auto_waveform_requested = true;
            else options.waveform = parse_waveform(value);
        }
        else if (flag == "--spread") options.spread_hz = number<double>(value, flag);
        else if (flag == "--delay") options.delay_ms = number<double>(value, flag);
        else if (flag == "--path-gain") {
            const auto [interval, level] = interval_argument(value, flag);
            if (options.path_gains.size() == simulation_interval_limit)
                throw std::invalid_argument("Too many --path-gain intervals");
            options.path_gains.push_back({interval, level == "off" ? std::nullopt :
                std::optional<double>{number<double>(level, flag)}});
        }
        else if (flag == "--impulse") {
            const auto [interval, level] = interval_argument(value, flag);
            if (options.impulses.size() == simulation_interval_limit)
                throw std::invalid_argument("Too many --impulse intervals");
            options.impulses.push_back({interval, number<double>(level, flag)});
        }
        else if (flag == "--radio-restart") {
            if (options.radio_restart) throw std::invalid_argument("Specify only one Matrix radio restart");
            const auto [interval, offsets] = interval_argument(value, flag);
            const auto separator = offsets.find(':');
            if (separator == offsets.npos)
                throw std::invalid_argument("Expected START_S:DURATION_S:FROM:TO for --radio-restart");
            options.radio_restart = SimulationRadioRestart{interval.start_seconds, interval.duration_seconds,
                number<double>(offsets.substr(0, separator), flag), number<double>(offsets.substr(separator + 1), flag)};
        }
        else if (flag == "--data-outage") {
            if (options.data_outage) throw std::invalid_argument("Specify only one Matrix DATA outage");
            const auto separator = value.find(':');
            if (separator == value.npos)
                throw std::invalid_argument("Expected FIRST_TONE:TONE_COUNT[:RETURN_FRACTION|phase] for --data-outage");
            const auto duration_and_return = value.substr(separator + 1);
            const auto return_separator = duration_and_return.find(':');
            auto outage = SimulationDataOutage{0, number<unsigned>(value.substr(0, separator), flag),
                number<unsigned>(duration_and_return.substr(0, return_separator), flag)};
            if (return_separator != value.npos) {
                const auto rf_return = duration_and_return.substr(return_separator + 1);
                if (rf_return == "phase") outage.reset_rf_phase = true;
                else outage.return_rf_fraction = number<double>(rf_return, flag);
            }
            options.data_outage = outage;
        }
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
        else if (flag == "--carrier") {
            if (link_carrier) {
                if (!options.declaration) options.declaration.emplace();
                if (value == "auto" || value == "Auto") options.declaration->carrier_hz.reset();
                else {
                    const auto frequency = datapump::frequency_input::parse(value);
                    if (!frequency || *frequency <= 0.)
                        throw std::invalid_argument("Declared --carrier requires Auto or a positive absolute frequency");
                    options.declaration->carrier_hz = *frequency;
                }
            } else options.carrier = number<double>(value, flag);
        }
        else if (flag == "--common-doppler-hz") options.common_doppler_hz = number<double>(value, flag);
        else if (flag == "--ordinal-offset") options.ordinal_offset = number<unsigned>(value, flag);
        else if (flag == "--search-radius") { options.search_radius = number<float>(value, flag); options.search_radius_explicit = true; }
        else if (flag == "--ordinals") options.ordinals = number<unsigned>(value, flag);
        else if (flag == "--spread-bins") { options.spread_bins = number<unsigned>(value, flag); options.spread_bins_explicit = true; }
        else if (flag == "--hold") options.hold = number<unsigned>(value, flag);
        else if (flag == "--quiet-slots") options.quiet_slots = number<unsigned>(value, flag);
        else if (flag == "--quiet-advance") options.quiet_advance = number<double>(value, flag);
        else if (flag == "--quiet-window-seconds") options.quiet_window = number<double>(value, flag);
        else if (flag == "--quiet-listen-seconds") options.quiet_listen = number<double>(value, flag);
        else if (flag == "--arrival-window") options.arrival_window = number<double>(value, flag);
        else if (flag == "--utc-clock-offset") options.utc_clock_offset = number<double>(value, flag);
        else if (flag == "--clock-ppm") options.clock_ppm = number<double>(value, flag);
        else if (flag == "--clock-trial") { options.clock_trial = number<float>(value, flag); options.clock_search_explicit = true; }
        else if (flag == "--clock-tolerance-ppm") { options.clock_tolerance = number<float>(value, flag); options.clock_search_explicit = true; }
        else if (flag == "--long-carrier-wander-hz") options.long_carrier_wander_hz = number<float>(value, flag);
        else if (flag == "--drift") options.drift = number<double>(value, flag);
        else if (flag == "--drift-trial") options.drift_trial = number<float>(value, flag);
        else if (flag == "--covariance-width") options.covariance_width = number<float>(value, flag);
        else if (flag == "--covariance-delay") options.covariance_delay = number<float>(value, flag);
        else if (flag == "--compute") {
            options.compute_explicit = true;
            if (value == "automatic") options.compute = Compute::automatic;
            else if (value == "cpu") options.compute = Compute::cpu;
            else if (value == "gpu") options.compute = Compute::gpu;
            else throw std::invalid_argument("Compute must be automatic, cpu or gpu");
        } else if (flag == "--vulkan-adapters") {
            if (value != "1" && value != "2" && value != "3" && value != "4")
                throw std::invalid_argument("Vulkan adapter limit must be between one and four");
            options.vulkan_adapters = static_cast<unsigned>(value[0] - '0');
            options.vulkan_adapters_explicit = true;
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
            else if (value == "bounded-rays") options.channel = Channel::bounded_rays;
            else throw std::invalid_argument("Channel must be flat, two-ray, diffuse or bounded-rays");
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
    // A shift on its own still requests the declared oscillator model.
    // With an explicit manual channel it supplies only the nominal dial.
    if (options.rf_shift_hz && !options.manual_channel && !options.declaration) options.declaration.emplace();
    if (options.declaration) {
        options.declaration->fec_channel = options.fec_channel.value_or(0);
        if (options.rf_shift_hz) options.declaration->shift_hz = *options.rf_shift_hz;
    }
    if (!options.link_auto && (options.link_budget_explicit || options.at_reserve || options.plan_only))
        throw std::invalid_argument("Link budget options, --at-reserve and --plan-only require --link-auto");
    if ((if_frequency_hz || if_oscillator || receive_tuning_declared) && !options.link_auto)
        throw std::invalid_argument("IF radio and receive tuning options require --link-auto");
    if (receive_if && !options.link_auto)
        throw std::invalid_argument("--receive-if requires --link-auto");
    if (if_frequency_hz.has_value() != if_oscillator.has_value())
        throw std::invalid_argument("Use --if-frequency and --if-oscillator together");
    if (if_frequency_hz) options.declaration->if_radio = IfRadio{*if_frequency_hz, *if_oscillator};
    if (receive_tuning_declared) options.declaration->receive_tuned_rf_error_hz = receive_tuning_error_hz;
    if (receive_if) {
        options.declaration->wide_eme_capture = *receive_if == "wide-eme" || *receive_if == "wide-eme-coarse";
        options.declaration->wide_eme_coarse = *receive_if == "wide-eme-coarse";
        options.declaration->allow_automatic_eme_capture = *receive_if != "ordinary";
    }
    if (!options.link_auto && auto_waveform_requested)
        throw std::invalid_argument("--waveform auto requires --link-auto");
    if (!options.link_auto && options.waveform == Waveform::sub9)
        throw std::invalid_argument("--waveform sub9 requires --link-auto and a compatible spread declaration");
    if (options.link_auto && options.geometry_explicit)
        throw std::invalid_argument("--link-auto chooses the waveform, copies, hold, position pool and hopping");
    if (options.link_auto && (options.ordinals || options.ordinal_offset))
        throw std::invalid_argument("--link-auto uses the UTC calendar instead of ordinal controls");
    if ((options.data_address && options.data_utc_ns) ||
        ((options.data_address || options.data_utc_ns) && (options.ordinals || options.ordinal_offset)))
        throw std::invalid_argument("A UTC DATA replay accepts one opening option and no ordinal controls");
    if (options.at_reserve && (options.cn0_db_hz || options.en0_explicit))
        throw std::invalid_argument("--at-reserve cannot be combined with --cn0 or --en0");
    if (options.declaration && options.manual_channel)
        throw std::invalid_argument("Declared simulation cannot be combined with manual oscillator, channel, spread or delay settings");
    if (options.declaration && options.declaration->carrier_slew_hz_per_second && !options.link_auto)
        throw std::invalid_argument("--carrier-slew-hz-per-second requires --link-auto to choose a guarded rolling profile");
    if (!std::isfinite(options.en0) || options.en0 < -40 || options.en0 > 100)
        throw std::invalid_argument("Block E/N0 must be finite and between -40 and 100 dB");
    if (options.cn0_db_hz && (!std::isfinite(*options.cn0_db_hz) || options.en0_explicit))
        throw std::invalid_argument("--cn0 must be finite and cannot be combined with --en0");
    if (options.cn0_db_hz && options.hopping)
        throw std::invalid_argument("--cn0 is not supported with hopping; use block E/N0 explicitly");
    if (options.wrong_key && options.quiet)
        throw std::invalid_argument("--wrong-key cannot be combined with --quiet");
    if (options.quiet && (!options.path_gains.empty() || !options.impulses.empty()))
        throw std::invalid_argument("Capture stress intervals require transmitted DATA; --quiet times the receiver alone");
    if (options.radio_restart && (!options.declaration || options.quiet || options.plan_only || options.configured_start))
        throw std::invalid_argument("--radio-restart requires a declared oscillator and a blind DATA replay");
    if (options.data_outage && (options.quiet || options.plan_only))
        throw std::invalid_argument("--data-outage requires a DATA replay");
    if (options.data_outage && options.data_outage->return_rf_fraction && (!options.declaration || options.configured_start))
        throw std::invalid_argument("A DATA outage RF return requires a declared oscillator and blind reception");
    if (options.data_outage && options.data_outage->reset_rf_phase && (!options.declaration || options.configured_start))
        throw std::invalid_argument("A DATA outage RF phase reset requires a declared oscillator and blind reception");
    if (options.quiet_slots && !valid_quiet_slots(*options.quiet_slots))
        throw std::invalid_argument("--quiet-slots must be one, two or five");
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
        options.ordinal_offset.value_or(0) != 0 || options.clock_ppm != 0 || options.drift != 0 ||
        options.utc_clock_offset.value_or(0) != 0))
        throw std::invalid_argument("Configured start requires zero arrival, carrier, clock, drift and address offsets");
    if (options.quiet_window && (!options.quiet ||
        !(*options.quiet_window > 0 && *options.quiet_window <= 120)))
        throw std::invalid_argument("Quiet timing window needs --quiet and must be greater than zero and at most 120 seconds");
    if (options.quiet_listen && (!options.quiet || !std::isfinite(*options.quiet_listen) ||
        !(*options.quiet_listen > 0 && *options.quiet_listen <= 604800) ||
        options.quiet_window || options.quiet_advance > 0 || options.configured_start || options.arrival_window ||
        options.plan_only))
        throw std::invalid_argument("Quiet listening needs --quiet, 0 < seconds <= 604800, and no quiet window, advance, configured start, arrival window or plan-only mode");
    if (options.arrival_window && !(*options.arrival_window >= 0 && *options.arrival_window <= max_arrival_window_seconds))
        throw std::invalid_argument("Arrival search window must be between zero and 20 seconds");
    if (options.utc_clock_offset &&
        (!std::isfinite(*options.utc_clock_offset) || std::abs(*options.utc_clock_offset) > 60 ||
         options.ordinals || options.ordinal_offset))
        throw std::invalid_argument("--utc-clock-offset must be between -60 and +60 seconds and replaces ordinal controls");
    if ((options.link_auto || options.utc_clock_offset || options.data_address || options.data_utc_ns) &&
        (!(options.arrival >= 0 && options.arrival <= max_simulation_arrival_seconds) ||
        !std::isfinite(options.clock_ppm) || std::abs(options.clock_ppm) > 1000))
        throw std::invalid_argument("UTC capture requires arrival between 0 and 60 seconds and clock offset within 1000 ppm");
    const auto ordinals = options.ordinals.value_or(8);
    if (ordinals == 0 || ordinals > 16 || options.ordinal_offset.value_or(0) >= ordinals)
        throw std::invalid_argument("Ordinals must be from 1 through 16 and include the selected opening address");
    if (!(options.search_radius >= 0.f && options.search_radius <= 31.25f))
        throw std::invalid_argument("Search radius must be between zero and 31.25 Hz");
    if (!options.declaration && !(options.search_radius >= std::abs(options.carrier)))
        throw std::invalid_argument("Search radius must cover the manual carrier offset");
    return options;
}

struct QuietWindow {
    std::uint64_t samples = 0, scored_samples = 0, input_gaps = 0;
    std::uint64_t carrier_admission_certified = 0;
    double push_seconds = 0.;
    bool acquisition_exhausted = false;
    Work cpu, gpu, coherent, projection, projection_clock, long_wander_vulkan;
};

struct Trial {
    bool success = false;
    bool data = true;
    bool complete = false;
    bool complete_after_data = false;
    bool wrong_data = false;
    unsigned data_count = 0;
    unsigned coherent_count = 0;
    unsigned statistical_count = 0;
    unsigned keyed_placement_count = 0;
    unsigned helper_aided_count = 0;
    unsigned correct_wander_words = 0;
    double data_wander_hz = 0., data_drift_hz_per_second = 0.;
    unsigned data_restart_tone = 0;
    double data_before_restart_hz = 0., data_after_restart_hz = 0.;
    unsigned completion_count = 0;
    std::uint64_t samples = 0;
    double block_en0_db = 0;
    Search search;
    std::optional<double> helper_carrier_hz;
    std::uint64_t helper_observed_through = 0;
    std::optional<std::uint64_t> admitted_data_address, completion_address;
    std::uint64_t quiet_warmup_samples = 0;
    double quiet_warmup_push_seconds = 0.;
    std::array<QuietWindow, 2> quiet_windows;
    std::uint64_t quiet_openings = 0, quiet_coherent_openings = 0, quiet_statistical_openings = 0,
                  quiet_energy_openings = 0, quiet_helper_openings = 0;
    std::optional<std::uint64_t> first_quiet_opening_sample;
    std::optional<float> first_quiet_opening_score, first_quiet_opening_cutoff;
    std::optional<unsigned> first_quiet_opening_window;
    bool quiet_message_open = false;
    Processing processing;
    std::optional<SimulationOscillatorReport> oscillators;
    std::optional<SimulationTuningReport> tuning;
    std::optional<Channel> simulation_channel;
    double spread_hz = 0., delay_ms = 0.;
    std::string error;
};

Work work_delta(const Work& before, const Work& after) {
    return {.assignments = after.assignments - before.assignments, .units = after.units - before.units,
        .total_seconds = after.total_seconds - before.total_seconds};
}

// Preserve fractional dial and carrier settings without changing the
// precision of the remaining plan and replay statistics.
std::string frequency_hz(double value) {
    std::array<char, 64> buffer;
    const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
    if (result.ec != std::errc{}) throw std::runtime_error("Cannot format Matrix frequency");
    return {buffer.data(), result.ptr};
}

std::string_view channel_id(Channel channel) {
    switch (channel) {
    case Channel::flat: return "flat";
    case Channel::two_ray: return "two-ray";
    case Channel::diffuse: return "gaussian-rays";
    case Channel::bounded_rays: return "bounded-rays";
    }
    return "unknown";
}

std::optional<UtcTime> scheduled_data_start(const Options& options, const Profile& profile) {
    if (profile.address_mode != AddressMode::utc) return std::nullopt;
    const auto period = profile.utc_opening_period();
    if (options.data_utc_ns) {
        const UtcTime opening{std::chrono::nanoseconds{*options.data_utc_ns}};
        (void)utc_opening_address(opening, profile);
        return opening;
    }
    if (!options.data_address) return utc_data_start_at_or_after(synthetic_utc_start, profile);
    if (profile.packed()) return utc_opening_time(*options.data_address, profile);
    const auto slot = profile.utc_key_slot();
    const auto first = utc_address_time(*options.data_address, slot);
    const auto opening = utc_data_start_at_or_after(first, period);
    const auto offset = opening - first;
    if (offset >= slot)
        throw std::invalid_argument("The DATA UTC address has no legal physical opening for this profile");
    if (slot - offset > period)
        throw std::invalid_argument("The DATA UTC address has multiple legal openings; use --data-utc-ns");
    return opening;
}

std::size_t payload_slot(const LinkPlan& plan, unsigned quiet_slots) {
    return plan.recommended_lead_in_repeats ?
        plan.recommended_lead_in_repeats * (acquisition_words().size() + quiet_slots) : 0;
}

Trial run_trial(const Options& options, const Profile& profile, const std::optional<LinkPlan>& planned,
                std::optional<double> cn0_db_hz, std::optional<UtcTime> data_start, unsigned trial, unsigned workers) {
    Trial result;
    try {
        profile.validate();
        const auto iq_rate = profile.iq_rate_hz();
        const double block_en0 = cn0_db_hz
            ? *cn0_db_hz + 10.0 * std::log10(double(profile.block_samples()) / iq_rate)
            : options.en0;
        if (!std::isfinite(block_en0) || block_en0 < -40 || block_en0 > 100)
            throw std::invalid_argument("Converted block E/N0 from --cn0 must be between -40 and 100 dB");
        result.block_en0_db = block_en0;
        Search search = planned ? planned->search : Search{};
        if (!planned) {
            search.first_ordinal = profile.epoch;
            search.ordinal_count = data_start ? 1u : options.ordinals.value_or(8);
        }
        if (!planned || options.spread_bins_explicit) search.spread_bins = options.spread_bins;
        if (!planned || options.search_radius_explicit) search.carrier_radius_hz = options.search_radius;
        search.workers = workers;
        if (!planned || options.vulkan_adapters_explicit) search.vulkan_adapter_limit = options.vulkan_adapters;
        if (!planned || options.compute_explicit) search.compute = options.compute;
        if (options.quiet_slots) search.quiet_slots = *options.quiet_slots;
        if (options.configured_start) search.configured_start = true;
        if (!options.detector) search.keep_detector = false;
        if (options.fine_phase) search.fine_phase_search = true;
        if (options.projection != StageCompute::automatic) search.projection_compute = options.projection;
        if (options.serial_projection) search.projection_lookahead = false;
        if (options.serial_groups) search.coarse_group_batching = false;
        if (options.coherent != StageCompute::automatic) search.coherent_compute = options.coherent;
        if (options.fine_search != StageCompute::automatic) search.tensor_compute = options.fine_search;
        if (options.helper_assist) search.helper_assistance = true;
        if (options.energy_cutoff) {
            search.energy_cutoff = *options.energy_cutoff;
            search.acquisition_energy_cutoff = *options.energy_cutoff;
        }
        if (options.coherent_cutoff) search.coherent_cutoff = *options.coherent_cutoff;
        if (!planned || options.clock_search_explicit) {
            search.clock_trial_ppm = options.clock_trial;
            search.clock_tolerance_ppm = options.clock_tolerance;
        }
        if (options.drift_trial) search.drift_trial_hz_per_second = *options.drift_trial;
        if (options.long_carrier_wander_hz) search.long_carrier_wander_hz = *options.long_carrier_wander_hz;
        if (options.covariance_width) search.diffuse_covariance_hz = options.covariance_width;
        if (!planned || options.covariance_delay != 0.) search.covariance_delay_ms = options.covariance_delay;
        if (options.arrival_window) {
            // Sub9's fractional IQ rate cannot round up at the physical cap.
            const auto requested = unsigned(std::ceil(*options.arrival_window * iq_rate));
            const auto limit = unsigned(max_arrival_window_seconds * iq_rate);
            search.acquisition_window_samples = std::min(requested, limit);
        }
        Simulation channel;
        channel.channel = options.channel;
        channel.block_en0_db = block_en0;
        channel.wrong_key_control = options.wrong_key;
        channel.seed = options.seed + std::uint64_t(trial) * 0x9e3779b97f4a7c15ULL;
        channel.source_ordinal_offset = options.ordinal_offset.value_or(0);
        channel.carrier_hz = options.carrier;
        channel.common_doppler_hz = options.common_doppler_hz;
        channel.arrival_seconds = options.arrival;
        channel.drift_hz_per_second = options.drift;
        channel.clock_ppm = options.clock_ppm;
        channel.delay_ms = options.delay_ms.value_or(options.channel == Channel::flat ? 0.0 : 1.0);
        channel.spread_hz = options.spread_hz.value_or(options.channel == Channel::flat ? 0.0 : .5);
        channel.path_gains = options.path_gains;
        channel.impulses = options.impulses;
        channel.radio_restart = options.radio_restart;
        if (planned) {
            apply_declared_simulation(channel, *planned, options.oscillator_wander);
            channel.automatic_tuning = planned->requires_automatic_tuning && !options.quiet;
        } else if (options.declaration) {
            const auto& inputs = *options.declaration;
            if (!spread_compatible(profile, inputs.spread))
                throw std::invalid_argument("Declared spread is incompatible with the selected waveform geometry");
            const auto plan = plan_link(inputs, profile, profile.waveform);
            if (!plan.word_seconds) throw std::invalid_argument(plan.limit);
            apply_declared_simulation(channel, plan, options.oscillator_wander);
            const auto declared_search = profile.long_tone_energy() ? plan_search_for_profile(inputs, profile) : plan.search;
            if (!options.search_radius_explicit) search.carrier_radius_hz = declared_search.carrier_radius_hz;
            if (!options.spread_bins_explicit) search.spread_bins = plan.search.spread_bins;
            if (!options.clock_search_explicit && !options.configured_start) {
                if (profile.cells_per_tone > 1)
                    search.clock_tolerance_ppm = static_cast<float>(plan.declared_oscillators.clock_bound_ppm);
                else
                    search.clock_trial_ppm = static_cast<float>(plan.declared_oscillators.clock_bound_ppm);
            }
            if (declared_search.long_diffuse_projection && !search.long_carrier_wander_hz &&
                long_diffuse_envelope(profile.iq_rate(), declared_search.long_diffuse_doppler_hz,
                    search.carrier_radius_hz, search.clock_tolerance_ppm)) {
                search.long_diffuse_projection = true;
                search.long_diffuse_doppler_hz = declared_search.long_diffuse_doppler_hz;
                search.long_diffuse_phase_rad_sqrt_s = declared_search.long_diffuse_phase_rad_sqrt_s;
                search.spread = false;
            }
        }
        result.search = search;
        result.simulation_channel = channel.channel;
        result.spread_hz = channel.spread_hz;
        result.delay_ms = channel.delay_ms;
        channel.cover_power_ratio = options.cover_ratio;
        if (data_start) {
            channel.scheduled_data_utc = data_start;
            channel.capture_clock_offset = std::chrono::round<std::chrono::nanoseconds>(
                std::chrono::duration<double>{options.utc_clock_offset.value_or(0.)});
        }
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
        const std::array message{options.payload};
        std::span<const std::uint16_t> payloads(message);
        std::vector<std::uint16_t> train;
        std::vector<std::uint64_t> lead_in_addresses;
        std::vector<bool> lead_in_received;
        std::size_t payload_index = 0;
        std::optional<std::uint64_t> expected_payload_address, expected_completion_address;
        if (channel.automatic_tuning) {
            if (!data_start || search.configured_start)
                throw std::invalid_argument("Automatic receiver tuning requires blind UTC acquisition");
            payload_index = payload_slot(*planned, search.quiet_slots);
            if (payload_index) {
                channel.inter_message_quiet_slots = search.quiet_slots;
                train = acquisition_train(message, planned->recommended_lead_in_repeats, search.quiet_slots);
                payloads = train;
                lead_in_addresses.reserve(payload_index);
                for (std::size_t word = 0; word < payload_index; ++word)
                    lead_in_addresses.push_back(utc_transmit_word_address(profile, *data_start, word));
                lead_in_received.resize(payload_index);
            }
        }
        if (!options.quiet && data_start && (channel.automatic_tuning || options.data_address || options.data_utc_ns)) {
            expected_payload_address = utc_transmit_word_address(profile, *data_start, payload_index);
            expected_completion_address = utc_transmit_word_address(profile, *data_start,
                payload_index + search.quiet_slots);
        }
        if (options.data_outage) {
            auto outage = *options.data_outage;
            outage.word_index = payload_index;
            channel.data_outages.push_back(outage);
        }
        const auto started = std::chrono::steady_clock::now();
        const auto observe = [&](std::span<const Receipt> receipts, const Processing& processing) {
            result.samples = processing.received;
            result.processing = processing;
            if (processing.helper_carrier_hz) {
                result.helper_carrier_hz = processing.helper_carrier_hz;
                result.helper_observed_through = processing.helper_observed_through;
            }
            for (const auto& receipt : receipts) {
                if (options.quiet_listen) {
                    if (receipt.decision == Decision::data && !result.quiet_message_open) {
                        ++result.quiet_openings;
                        result.quiet_message_open = true;
                        if (receipt.helper_aided) ++result.quiet_helper_openings;
                        else if (receipt.coherent_window) ++result.quiet_coherent_openings;
                        else if (receipt.statistical) ++result.quiet_statistical_openings;
                        else ++result.quiet_energy_openings;
                        if (!result.first_quiet_opening_sample) {
                            result.first_quiet_opening_sample = receipt.score_first_sample;
                            result.first_quiet_opening_score = receipt.score;
                            result.first_quiet_opening_cutoff = receipt.cutoff;
                            result.first_quiet_opening_window = receipt.coherent_window;
                        }
                    } else if (receipt.decision == Decision::complete) {
                        result.quiet_message_open = false;
                    }
                }
                if (!options.wrong_key && payload_index && receipt.ordinal < *expected_payload_address) {
                    if (receipt.decision != Decision::data && receipt.decision != Decision::complete)
                        continue;
                    const auto expected = std::ranges::lower_bound(lead_in_addresses, receipt.ordinal);
                    if (expected == lead_in_addresses.end() || *expected != receipt.ordinal) {
                        result.wrong_data = true;
                        continue;
                    }
                    const auto word = static_cast<std::size_t>(expected - lead_in_addresses.begin());
                    const bool valid = receipt.decision == Decision::data ? receipt.payload == train[word] :
                        train[word] == quiet_transmit_slot && train[word + 1] != quiet_transmit_slot;
                    result.wrong_data |= !valid || lead_in_received[word];
                    lead_in_received[word] = true;
                    continue;
                }
                if (receipt.decision == Decision::data) {
                    ++result.data_count;
                    if (data_start && !result.admitted_data_address) result.admitted_data_address = receipt.ordinal;
                    if (receipt.coherent_window) ++result.coherent_count;
                    if (receipt.statistical) ++result.statistical_count;
                    if (receipt.keyed_placement) ++result.keyed_placement_count;
                    if (receipt.helper_aided) ++result.helper_aided_count;
                    const bool correct = receipt.payload == message.front();
                    if (correct && (receipt.carrier_wander_hz != 0. ||
                                    (search.long_carrier_wander_hz > 0 && receipt.drift_hz_per_second != 0.))) {
                        ++result.correct_wander_words;
                        result.data_wander_hz = receipt.carrier_wander_hz;
                        result.data_drift_hz_per_second = receipt.drift_hz_per_second;
                    }
                    if (correct && receipt.carrier_restart_tone) {
                        result.data_restart_tone = receipt.carrier_restart_tone;
                        result.data_before_restart_hz = receipt.carrier_hz;
                        result.data_after_restart_hz = receipt.carrier_after_restart_hz;
                    }
                    result.wrong_data = result.wrong_data || !correct;
                    result.data = result.data && correct;
                }
                if (receipt.decision == Decision::complete) {
                    result.complete = true;
                    result.complete_after_data = result.data_count == message.size();
                    ++result.completion_count;
                    if (data_start && !result.completion_address) result.completion_address = receipt.ordinal;
                }
            }
        };
        const auto observe_session = [&](SessionUpdate update) {
            if (update.oscillators) result.oscillators = update.oscillators;
            if (update.tuning) result.tuning = update.tuning;
            observe(update.receipts, update.processing);
        };
        if (options.quiet) {
            std::optional<UtcTime> capture_utc;
            if (channel.scheduled_data_utc) {
                const auto start = utc_data_start_at_or_after(*channel.scheduled_data_utc, profile);
                const double helper_lead = channel.helper ? double(channel.helper->lead_samples()) / iq_rate : 0.;
                const double clock_rate = planned ? 1. : 1. + options.clock_ppm * 1.e-6;
                const auto arrival = std::chrono::round<std::chrono::nanoseconds>(std::chrono::duration<double>{
                    (helper_lead + options.arrival) / clock_rate});
                const auto displacement = channel.capture_clock_offset - arrival;
                if (displacement < -start.time_since_epoch() || displacement > UtcTime::max() - start)
                    throw std::invalid_argument("Matrix quiet capture start lies outside the supported UTC range");
                capture_utc = start + displacement;
                if (search.configured_start) {
                    search.first_ordinal = utc_transmit_word_address(profile, start, 0);
                    search.configured_utc_opening = utc_opening_address(start, profile);
                }
            }
            Receiver receiver(profile, key, search);
            if (capture_utc) receiver.set_capture_utc(*capture_utc);
            const auto ns_per_sample = static_cast<std::uint64_t>(profile.iq_sample_period_ns());
            auto remaining_utc_samples = capture_utc
                ? static_cast<std::uint64_t>((UtcTime::max() - *capture_utc).count()) / ns_per_sample
                : std::numeric_limits<std::uint64_t>::max();
            const auto variance = static_cast<double>(profile.block_samples()) /
                                 std::pow(10.0, block_en0 / 10.0);
            datapump::background_noise::Generator noise({.mode = datapump::background_noise::Mode::RelativeWatts,
                .value = variance, .reference_mean_square = 1., .reference_watts = 1.});
            const auto push_noise = [&](std::size_t count) {
                if (count > remaining_utc_samples)
                    throw std::invalid_argument("Matrix quiet capture exceeds the supported UTC range");
                remaining_utc_samples -= count;
                std::vector<Sample> chunk(count);
                for (auto& sample : chunk)
                    sample = static_cast<Sample>(noise.gaussian_complex());
                const auto push_start = std::chrono::steady_clock::now();
                const auto receipts = receiver.push(chunk);
                const auto elapsed = std::chrono::duration<double>(
                    std::chrono::steady_clock::now() - push_start).count();
                observe(receipts, receiver.processing());
                return elapsed;
            };
            const auto feed_chunks = [&](std::size_t count) {
                constexpr std::size_t chunk_size = 4096;
                while (count > 0) {
                    const auto fed = std::min(count, chunk_size);
                    result.quiet_warmup_push_seconds += push_noise(fed);
                    count -= fed;
                }
            };
            const auto extra = std::size_t(std::ceil(options.quiet_advance * iq_rate));
            if (options.quiet_listen) {
                feed_chunks(receiver.processing().acquisition_fill_samples);
                const auto listen_samples_double = std::ceil(*options.quiet_listen * iq_rate);
                if (!std::isfinite(listen_samples_double) || listen_samples_double < 1 ||
                    listen_samples_double > static_cast<double>(std::numeric_limits<std::size_t>::max()))
                    throw std::invalid_argument("Quiet listening duration is outside the supported sample range");
                const auto listen_samples = static_cast<std::size_t>(listen_samples_double);
                feed_chunks(listen_samples);
            } else if (options.quiet_window) {
                const auto window_samples = static_cast<std::size_t>(std::llround(*options.quiet_window * iq_rate));
                if (window_samples == 0)
                    throw std::invalid_argument("Quiet timing window is shorter than half an IQ sample");
                const auto fit = profile.long_tone_energy() ? profile.acquisition_step_samples() : profile.tone_samples();
                // The short SSB receiver compares the checkpoints of one
                // tone before scoring its first blind group.
                const auto startup_support = profile.short_ssb_rolling_waveform() ? profile.tone_samples() : fit;
                // Time both blind cursors at steady state. The first
                // contiguous result can precede a whole block by minutes.
                const auto span = profile.mfsk_interleave_depth() > 1 ?
                    profile.mfsk_history_span() : profile.block_samples();
                const auto clock_ppm = std::abs(search.clock_trial_ppm);
                const auto clock_margin = std::size_t(std::ceil(span * clock_ppm /
                                                                 (1.e6 - clock_ppm)));
                // Long MFSK symbols can exceed the one-second warm-up
                // allowance. Include fit support and a whole onset group.
                const auto initial_samples = profile.coded_mfsk ?
                    receiver.processing().acquisition_fill_samples +
                        (search.configured_start ? 0 : profile.tone_samples()) :
                    span + (search.configured_start ? 0 : startup_support);
                const auto warm_limit = initial_samples + clock_margin + static_cast<std::size_t>(std::ceil(iq_rate));
                const auto step = search.fine_phase_search ? std::size_t{1} : profile.acquisition_step_samples();
                feed_chunks(initial_samples);
                while (!result.processing.scored_through && !result.processing.acquisition_exhausted &&
                       result.samples < warm_limit) {
                    result.quiet_warmup_push_seconds += push_noise(step);
                }
                if (!result.processing.scored_through || result.processing.acquisition_exhausted)
                    throw std::runtime_error("Quiet timing warm-up could not reach the first scored group");
                feed_chunks(extra);
                result.quiet_warmup_samples = result.samples;
                for (auto& window : result.quiet_windows) {
                    const auto before = result.processing;
                    window.push_seconds = push_noise(window_samples);
                    const auto& after = result.processing;
                    window.samples = after.received - before.received;
                    window.scored_samples = after.scored_through - before.scored_through;
                    window.input_gaps = after.input_gaps - before.input_gaps;
                    window.carrier_admission_certified =
                        after.long_wander_admission_certified - before.long_wander_admission_certified;
                    window.acquisition_exhausted = after.acquisition_exhausted;
                    window.cpu = work_delta(before.cpu, after.cpu);
                    window.gpu = work_delta(before.gpu, after.gpu);
                    window.coherent = work_delta(before.coherent, after.coherent);
                    window.projection = work_delta(before.projection, after.projection);
                    window.projection_clock = work_delta(before.projection_clock, after.projection_clock);
                    window.long_wander_vulkan = work_delta(before.long_wander_vulkan, after.long_wander_vulkan);
                }
            } else {
                if (profile.long_tone_energy()) {
                    feed_chunks(profile.block_samples() + 2 * profile.acquisition_step_samples() + extra);
                } else {
                    feed_chunks(profile.block_samples() + 15 * 64 + profile.tone_samples() + 4 * 64 + 1 + extra);
                }
            }
            result.processing = receiver.processing();
            result.samples = result.processing.received;
            result.data = false;
            result.complete = result.completion_count > 0;
            result.success = result.data_count == 0 && result.completion_count == 0;
            if (options.quiet_listen)
                result.success = result.success && result.quiet_openings == 0 &&
                    !result.processing.acquisition_exhausted && result.processing.input_gaps == 0 &&
                    result.processing.scored_through > result.processing.acquisition_fill_samples;
            if (options.quiet_window) {
                result.success = result.success && std::ranges::all_of(result.quiet_windows, [](const auto& window) {
                    return window.scored_samples > 0 && window.input_gaps == 0 && !window.acquisition_exhausted;
                });
            }
        } else if (options.wrong_key) {
            result.processing = simulate(profile, key, search, payloads, channel, observe_session);
            result.data = result.data_count == 0;
            result.complete = result.completion_count != 0;
            result.success = result.data_count == 0 && result.completion_count == 0;
        } else {
            result.processing = simulate(profile, key, search, payloads, channel, observe_session);
            result.data = result.data && result.data_count == message.size();
            if (expected_payload_address) {
                result.data = result.data && result.admitted_data_address == expected_payload_address;
                const auto expected = *expected_completion_address;
                const auto actual = result.completion_address.value_or(0);
                const auto tolerance = profile.utc_uniform_calendar() && !profile.utc_exact_calendar() ? 1u : 0u;
                result.complete_after_data = result.complete_after_data && result.completion_address &&
                    std::max(actual, expected) - std::min(actual, expected) <= tolerance;
            }
            const auto expected_gaps = result.tuning ? result.tuning->input_gaps : 0;
            result.success = result.data && !result.wrong_data && result.complete && result.complete_after_data &&
                result.completion_count == 1 && result.processing.input_gaps == expected_gaps &&
                (!channel.automatic_tuning || (result.tuning && result.tuning->confirmed_sample != 0));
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

void print_memory_rejections(std::string_view stage, const SimulationAdapterWork::Memory::Rejected& rejected) {
    if (!rejected.type_mask) return;
    std::cout << " simulation_adapter_" << stage << "_rejected_type_mask=" << rejected.type_mask
              << " simulation_adapter_" << stage << "_rejected_heap_mask=" << rejected.heap_mask
              << " simulation_adapter_" << stage << "_rejected_local_type_mask=" << rejected.device_local_type_mask
              << " simulation_adapter_" << stage << "_result_mask=" << rejected.result_mask;
}

std::optional<std::uint64_t> peak_process_rss_kib() {
#if defined(__linux__) || defined(__APPLE__)
    struct rusage usage{};
    if (::getrusage(RUSAGE_SELF, &usage) == 0 && usage.ru_maxrss > 0) {
#if defined(__APPLE__)
        return static_cast<std::uint64_t>(usage.ru_maxrss) / 1024;
#else
        return static_cast<std::uint64_t>(usage.ru_maxrss);
#endif
    }
#endif
    return {};
}

} // namespace

int main(int argc, char** argv) {
    try {
        const auto options = parse(argc, argv);
        Profile profile;
        profile.copies = options.copies;
        profile.cells_per_tone = options.hold;
        profile.hopping = options.hopping;
        profile.position_pool = options.position_pool;
        profile.waveform = options.waveform;
        profile.fec_channel = options.fec_channel.value_or(0);
        if (options.rf_shift_hz) profile.rf_shift_hz = *options.rf_shift_hz;
        if (options.link_auto || options.utc_clock_offset || options.data_address || options.data_utc_ns)
            profile.address_mode = AddressMode::utc;

        auto cn0_db_hz = options.cn0_db_hz;
        std::optional<LinkPlan> planned;
        if (options.link_auto) {
            const auto& inputs = options.declaration.value();
            const auto waveform = options.waveform == Waveform::sub9 ? std::optional{Waveform::sub9} : std::nullopt;
            planned = plan_link(inputs, profile, waveform);
            if (!planned->fits && !options.plan_only)
                throw std::invalid_argument("Matrix Auto rejected link. " + planned->limit);
            profile = planned->profile;
            if (!cn0_db_hz && !options.en0_explicit)
                cn0_db_hz = planned->cn0_db_hz - (options.at_reserve ? inputs.reserve_db : 0.);
        }
        const auto data_start = planned && !planned->fits ? std::nullopt : scheduled_data_start(options, profile);
        if (planned) {
            const auto& inputs = options.declaration.value();
            const auto& oscillators = planned->declared_oscillators;
            const auto motion = estimate_oscillator_motion(inputs);
            const auto environment = inputs.experimental_daily_carrier ? std::string_view{"experimental-daily"} :
                inputs.carrier_slew_hz_per_second ? std::string_view{"custom"} :
                oscillator_environment_id(inputs.oscillator_environment);
            std::cout << "link_auto=1 plan_fits=" << planned->fits << " waveform=" << waveform_id(profile.waveform)
                      << " fec_channel=" << profile.fec_channel.text()
                      << " rf_shift_hz=" << frequency_hz(profile.rf_shift_hz)
                      << " nominal_carrier_hz=" << frequency_hz(profile.nominal_carrier_hz())
                      << " copies=" << profile.copies << " hold=" << profile.cells_per_tone
                      << " fsk_rate_hz=" << profile.fsk_rate_hz() << " coded_mfsk=" << profile.coded_mfsk
                      << " tone_positions=" << profile.position_count()
                      << " iq_rate=" << profile.iq_rate_hz() << " planned_path_loss_db=" << inputs.path_loss_db
                      << " word_seconds=" << planned->word_seconds
                      << " data_word_iq_samples=" << (planned->word_seconds > 0. ? profile.block_samples() : 0)
                      << " plan_cn0_db_hz=" << planned->cn0_db_hz << " estimated_margin_db=" << planned->margin_db
                      << " planned_required_en0_db=" << planned->required_en0_db
                      << " planned_margin_shortfall_db=" << planned->margin_shortfall_db
                      << " requested_margin_db=" << inputs.reserve_db << " at_reserve=" << options.at_reserve
                      << " oscillator_motion_loss_db=" << planned->oscillator_motion_loss_db
                      << " estimated_receiver_work=" << planned->estimated_receiver_work
                      << " estimated_word_scores_per_second=" << planned->estimated_word_scores_per_second
                      << " planned_carrier_radius_hz=" << planned->search.carrier_radius_hz
                      << " planned_carrier_wander_hz=" << planned->search.long_carrier_wander_hz
                      << " planned_carrier_restart_bins=" << (planned->search.carrier_restart_bins ?
                          std::to_string(*planned->search.carrier_restart_bins) : "none")
                      << " planned_tone_positions=" << profile.position_count()
                      << " planned_full_rolling_pool=" << (profile.position_pool == PositionPool::hf_full_rolling)
                      << " planned_carrier_paths=" << planned->estimated_carrier_paths
                      << " planned_carrier_centers=" << planned->estimated_carrier_centers
                      << " planned_wide_if=" << profile.wide_if_capture
                      << " planned_wide_eme_capture=" << profile.wide_eme_capture
                      << " planned_automatic_tuning=" << planned->requires_automatic_tuning
                      << " planned_lead_in_repeats=" << planned->recommended_lead_in_repeats
                      << " estimated_tuning_seconds=" << planned->estimated_tuning_seconds
                      << " planned_receive_audio_center_hz=" << frequency_hz(profile.receive_audio_center_hz())
                      << " planned_daily_carrier=" << (planned->search.long_carrier_wander_hz > 0.f &&
                                                         !planned->search.carrier_slew_hz_per_second)
                      << " planned_adaptive_sections=" << planned->search.wide_offset_section_bins.size()
                      << " minimum_capture_audio_hz=" << planned->minimum_capture_audio_hz
                      << " maximum_capture_audio_hz=" << planned->maximum_capture_audio_hz
                      << " planned_diffuse_projection=" << planned->search.long_diffuse_projection
                      << " planned_diffuse_translations=" << planned->search.long_diffuse_translations;
            if (planned->uninterrupted_margin_db)
                std::cout << " uninterrupted_margin_db=" << *planned->uninterrupted_margin_db
                          << " modeled_outage_fraction=" << planned->modeled_outage_fraction;
            std::cout << " uncompensated_rf_error_hz=" << planned->uncompensated_rf_error_hz;
            if (inputs.if_radio)
                std::cout << " if_frequency_hz=" << inputs.if_radio->frequency_hz
                          << " if_oscillator=" << inputs.if_radio->oscillator;
            if (inputs.receive_tuned_rf_error_hz)
                std::cout << " requested_rx_tuning_error_hz=" << *inputs.receive_tuned_rf_error_hz;
            if (oscillators.tuned_rf_error_hz)
                std::cout << " planned_rx_tuning_error_hz=" << *oscillators.tuned_rf_error_hz;
            std::cout << " oscillator_environment=" << environment
                      << " baseband_oscillator_environment=" << oscillator_environment_id(inputs.baseband_environment())
                      << " rf_oscillator_environment=" << oscillator_environment_id(inputs.rf_environment())
                      << " effective_baseband_oscillator_environment=" << oscillator_environment_id(motion.baseband.environment)
                      << " effective_rf_oscillator_environment=" << oscillator_environment_id(motion.rf.environment);
            if (motion.if_radio)
                std::cout << " effective_if_oscillator_environment=" << oscillator_environment_id(motion.if_radio->environment);
            std::cout << " declared_clock_bound_ppm=" << oscillators.clock_bound_ppm
                      << " declared_rf_bound_ppm=" << oscillators.rf_bound_ppm
                      << " declared_carrier_slew_hz_per_second=";
            if (inputs.carrier_slew_hz_per_second) std::cout << *inputs.carrier_slew_hz_per_second;
            else std::cout << "unknown";
            std::cout << " resolved_carrier_slew_hz_per_second=";
            if (oscillators.carrier_slew_hz_per_second) std::cout << *oscillators.carrier_slew_hz_per_second;
            else std::cout << "unknown";
            if (oscillators.clock_slew_ppm_per_second)
                std::cout << " resolved_clock_slew_ppm_per_second=" << *oscillators.clock_slew_ppm_per_second;
            if (oscillators.rf_slew_ppm_per_second)
                std::cout << " resolved_rf_slew_ppm_per_second=" << *oscillators.rf_slew_ppm_per_second;
            if (planned->search.carrier_slew_hz_per_second)
                std::cout << " planned_carrier_slew_hz_per_second=" << *planned->search.carrier_slew_hz_per_second;
            if (data_start)
                std::cout << " data_utc_ns=" << data_start->time_since_epoch().count()
                          << " data_address=" << utc_transmit_word_address(profile, *data_start, 0);
            if (data_start && planned->recommended_lead_in_repeats && !options.quiet)
                std::cout << " planned_payload_address=" << utc_transmit_word_address(profile, *data_start,
                    payload_slot(*planned, options.quiet_slots.value_or(planned->search.quiet_slots)));
            std::cout << '\n' << std::flush;
            if (options.plan_only) {
                if (!planned->fits) std::cout << planned->limit << '\n';
                return planned->fits ? 0 : 1;
            }
        }
        profile.validate();
        const auto quiet_limit = profile.long_tone_energy() || profile.sub9() ?
            double(profile.block_samples()) / profile.iq_rate_hz() : 120.;
        if (!(options.quiet_advance >= 0 && options.quiet_advance <= quiet_limit) ||
            (options.quiet_advance > 0 && !options.quiet))
            throw std::invalid_argument("Quiet advance needs --quiet and must be between zero and " +
                                        std::to_string(quiet_limit) + " seconds");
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
                    results[trial] = run_trial(options, profile, planned, cn0_db_hz, data_start, trial, per_trial_workers);
                }
            });
        }
        for (auto& job : jobs) job.join();
        const auto whole_elapsed = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - whole_start).count();

        const auto& search = results.front().search;
        const auto energy_cutoff = search.energy_cutoff_for(profile, false);
        const auto acquisition_cutoff = search.energy_cutoff_for(profile, !search.configured_start);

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
                      << " wrong_key_input=" << options.wrong_key;
            if (data_start)
                std::cout << " utc_clock_offset_seconds=" << options.utc_clock_offset.value_or(0.)
                          << " data_utc_ns=" << data_start->time_since_epoch().count();
            if (result.admitted_data_address) std::cout << " admitted_data_address=" << *result.admitted_data_address;
            if (result.completion_address) std::cout << " completion_address=" << *result.completion_address;
            if (const auto& tuning = result.tuning)
                std::cout << " tuning_commands=" << tuning->commands << " tuning_offset_hz=" << tuning->offset_hz
                          << " tuning_recenter_commands=" << tuning->recenter_commands
                          << " tuning_confirmed=" << tuning->confirmed
                          << " tuning_confirmed_sample=" << tuning->confirmed_sample
                          << " tuning_skipped_samples=" << tuning->skipped_samples
                          << " tuning_input_gaps=" << tuning->input_gaps;
            if (result.search.clock_tolerance_ppm)
                std::cout << " clock_tolerance_ppm=" << result.search.clock_tolerance_ppm;
            if (result.search.long_diffuse_projection)
                std::cout << " diffuse_projection_width_hz=" << result.search.long_diffuse_doppler_hz;
            if (options.common_doppler_hz != 0.)
                std::cout << " common_doppler_hz=" << options.common_doppler_hz;
            if (planned)
                std::cout << " carrier_radius_hz=" << result.search.carrier_radius_hz
                          << " carrier_wander_search_hz=" << result.search.long_carrier_wander_hz
                          << " clock_trial_ppm=" << result.search.clock_trial_ppm
                          << " quiet_slots=" << result.search.quiet_slots;
            if (result.simulation_channel)
                std::cout << " channel=" << channel_id(*result.simulation_channel)
                          << " spread_hz=" << result.spread_hz << " delay_ms=" << result.delay_ms;
            if (result.oscillators) {
                const auto& oscillator = *result.oscillators;
                std::cout << " oscillator_motion=" << (!oscillator.wander ? "stationary" :
                                                         oscillator.carrier_slew_hz_per_second ? "aperiodic" : "daily")
                          << " simulated_clock_bound_ppm=" << oscillator.clock_bound_ppm
                          << " simulated_rf_bound_ppm=" << oscillator.rf_bound_ppm
                          << " simulated_rf_shift_hz=" << frequency_hz(oscillator.shift_hz)
                          << " simulated_shared_reference=" << oscillator.shared_reference
                          << " simulated_phase_rad_sqrt_s=" << oscillator.phase_rad_sqrt_s
                          << " min_simulated_clock_ppm=" << oscillator.minimum_clock_ppm
                          << " max_simulated_clock_ppm=" << oscillator.maximum_clock_ppm
                          << " min_simulated_rf_hz=" << oscillator.minimum_rf_hz
                          << " max_simulated_rf_hz=" << oscillator.maximum_rf_hz
                          << " carrier_range_kind=" << (oscillator.carrier_ranges_are_bounds ? "bound" : "extrema")
                          << " min_simulated_carrier_hz=" << oscillator.minimum_carrier_hz
                          << " max_simulated_carrier_hz=" << oscillator.maximum_carrier_hz
                          << " simulated_oscillator_samples=" << oscillator.observed_samples;
                if (profile.fhss.enabled())
                    std::cout << " simulated_fhss_retunes=" << oscillator.fhss_retunes
                              << " simulated_fhss_phase=independent-tx-rx";
                if (oscillator.tuned_rf_error_hz)
                    std::cout << " simulated_rx_tuning_error_hz=" << *oscillator.tuned_rf_error_hz;
                if (oscillator.carrier_slew_hz_per_second)
                    std::cout << " simulated_carrier_slew_bound_hz_per_second=" << *oscillator.carrier_slew_hz_per_second
                              << " min_simulated_carrier_slew_hz_per_second=" << oscillator.minimum_carrier_slew_hz_per_second
                              << " max_simulated_carrier_slew_hz_per_second=" << oscillator.maximum_carrier_slew_hz_per_second;
                if (oscillator.radio_restart) {
                    const auto& restart = *oscillator.radio_restart;
                    std::cout << " radio_restart_start_seconds=" << restart.start_seconds
                              << " radio_restart_duration_seconds=" << restart.duration_seconds;
                    if (restart.rf_before_hz && restart.rf_after_hz)
                        std::cout << " radio_restart_rf_before_hz=" << *restart.rf_before_hz
                                  << " radio_restart_rf_after_hz=" << *restart.rf_after_hz;
                }
            }
            std::cout << " data_words=" << result.data_count << " completion_count=" << result.completion_count
                      << " scored_through=" << result.processing.scored_through << " input_gaps=" << result.processing.input_gaps
                      << " carrier_restart_words=" << result.processing.carrier_restart_words
                      << " carrier_restart_quiet_bounds=" << result.processing.carrier_restart_quiet_bounds
                      << " carrier_restart_assignments=" << result.processing.carrier_restart.assignments
                      << " coherent_words=" << result.coherent_count << " statistical_words=" << result.statistical_count
                      << " keyed_placement_words=" << result.keyed_placement_count
                      << " helper_aided_words=" << result.helper_aided_count
                      << " energy_cutoff=" << energy_cutoff << " acquisition_energy_cutoff=" << acquisition_cutoff
                      << " coherent_cutoff=" << result.search.coherent_cutoff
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
            if (result.data_restart_tone)
                std::cout << " data_restart_tone=" << result.data_restart_tone
                          << " data_before_restart_hz=" << result.data_before_restart_hz
                          << " data_after_restart_hz=" << result.data_after_restart_hz;
            if (result.search.long_carrier_wander_hz > 0)
                std::cout << " correct_wander_words=" << result.correct_wander_words
                          << " data_wander_hz=" << result.data_wander_hz
                          << " data_drift_hz_per_second=" << result.data_drift_hz_per_second
                          << " long_wander_support_pruned=" << result.processing.long_wander_support_pruned
                          << " long_wander_admission_certified=" << result.processing.long_wander_admission_certified
                          << " long_wander_grouped_paths=" << result.processing.long_wander_grouped_paths
                          << " long_wander_peak_group_seconds=" << result.processing.long_wander_peak_group_seconds;
            if (const auto& work = result.processing.simulation_work) {
                std::cout << " simulation_phase_seconds=" << work->phase_seconds
                          << " simulation_render_seconds=" << work->render_seconds
                          << " simulation_source_seconds=" << work->source_seconds
                          << " simulation_vulkan_setup_seconds=" << work->vulkan_setup_seconds
                          << " simulation_vulkan_workspace_deferrals=" << work->render_workspace_deferrals
                          << " simulation_vulkan_workspace_recoveries=" << work->render_workspace_recoveries
                          << " simulation_receiver_seconds=" << work->receiver_seconds
                          << " simulation_observer_seconds=" << work->observer_seconds
                          << " simulation_phase_overlap_seconds=" << work->phase_overlap_seconds
                          << " simulation_render_lanes=" << work->render_lanes
                          << " simulation_peak_buffer_bytes=" << work->peak_buffer_bytes;
                print_work("simulation_render_cpu", work->render_cpu);
                print_work("simulation_render_vulkan", work->render_vulkan);
                if (work->channel_center_fading_db)
                    std::cout << " channel_center_fading_db=" << *work->channel_center_fading_db;
                if (const auto& stages = work->render_vulkan_stages; stages.batches) {
                    std::cout << " simulation_vulkan_batches=" << stages.batches
                              << " simulation_vulkan_failed_batches=" << stages.failed_batches
                              << " simulation_vulkan_dispatches=" << stages.dispatches
                              << " simulation_vulkan_submissions=" << stages.submissions
                              << " simulation_vulkan_timed_submissions=" << stages.timed_submissions
                              << " simulation_vulkan_ray_seconds=" << stages.ray_seconds
                              << " simulation_vulkan_entropy_seconds=" << stages.entropy_seconds
                              << " simulation_vulkan_mapped_input_bytes=" << stages.mapped_input_bytes
                              << " simulation_vulkan_mapped_output_bytes=" << stages.mapped_output_bytes
                              << " simulation_vulkan_mapped_input_seconds=" << stages.mapped_input_seconds
                              << " simulation_vulkan_mapped_output_seconds=" << stages.mapped_output_seconds
                              << " simulation_vulkan_submit_fence_seconds=" << stages.submit_fence_seconds;
                    if (stages.timed_submissions)
                        std::cout << " simulation_vulkan_device_command_seconds=" << stages.device_command_seconds;
                }
                if (!work->render_status.empty())
                    std::cout << " simulation_render_status=" << std::quoted(work->render_status);
                for (const auto& adapter : work->render_adapters) {
                    std::cout << " simulation_adapter_uuid=";
                    constexpr std::string_view hex = "0123456789abcdef";
                    for (const auto byte : adapter.uuid) std::cout << hex[byte >> 4] << hex[byte & 15];
                    print_work("simulation_adapter_render", adapter.render);
                    const auto& memory = adapter.memory;
                    std::cout << " simulation_adapter_buffer_bytes=" << memory.buffer_bytes
                              << " simulation_adapter_device_local_buffer_bytes=" << memory.device_local_bytes
                              << " simulation_adapter_allocation_retries=" << memory.allocation_retries
                              << " simulation_adapter_mapping_retries=" << memory.mapping_retries
                              << " simulation_adapter_device_local_fallback_buffers=" << memory.device_local_fallback_buffers
                              << " simulation_adapter_host_fallback_buffers=" << memory.host_fallback_buffers
                              << " simulation_adapter_mapped_type_mask=" << memory.mapped_type_mask
                              << " simulation_adapter_mapped_heap_mask=" << memory.mapped_heap_mask;
                    print_memory_rejections("allocation", memory.allocation_rejected);
                    print_memory_rejections("mapping", memory.mapping_rejected);
                }
            }
            if (result.processing.process_cpu_percent)
                std::cout << " process_cpu_percent=" << *result.processing.process_cpu_percent;
            print_work("cpu", result.processing.cpu);
            print_work("long_wander", result.processing.long_wander);
            if (result.search.long_carrier_wander_hz > 0)
                print_work("long_wander_vulkan", result.processing.long_wander_vulkan);
            if (result.processing.long_wander_maximum)
                std::cout << " long_wander_max=" << *result.processing.long_wander_maximum
                          << " long_wander_max_bounded=" << result.processing.long_wander_maximum_bounded;
            print_work("gpu", result.processing.gpu);
            print_work("coherent", result.processing.coherent);
            print_work("statistical", result.processing.statistical);
            print_work("opening_verification", result.processing.opening_verification);
            std::cout << " opening_rejections=" << result.processing.opening_rejections;
            print_work("coherent_opening_verification", result.processing.coherent_opening_verification);
            std::cout << " coherent_opening_rejections=" << result.processing.coherent_opening_rejections;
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
                      << " rolling_projection_reference_batches=" << result.processing.rolling_projection_reference_batches
                      << " rolling_pending_samples=" << result.processing.rolling_pending_samples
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
            if (result.processing.energy_maximum_cutoff)
                std::cout << " energy_max_cutoff=" << *result.processing.energy_maximum_cutoff;
            if (result.processing.carrier_restart_maximum && result.processing.carrier_restart_maximum_cutoff)
                std::cout << " carrier_restart_max=" << *result.processing.carrier_restart_maximum
                          << " carrier_restart_max_cutoff=" << *result.processing.carrier_restart_maximum_cutoff;
            if(result.processing.coherent_maximum) std::cout << " coherent_max=" << *result.processing.coherent_maximum;
            if(result.processing.statistical_maximum) std::cout << " statistical_max=" << *result.processing.statistical_maximum;
            if (!result.error.empty()) std::cout << " error=" << result.error;
            std::cout << '\n';
            if (options.quiet_listen) {
                const auto through = result.processing.scored_through;
                const auto scored_samples = through - std::min(through, result.processing.acquisition_fill_samples);
                const double requested = *options.quiet_listen;
                const double captured = double(result.samples) / profile.iq_rate_hz();
                const double exposure = double(scored_samples) / profile.iq_rate_hz();
                std::cout << "quiet_trial=" << trial << " quiet_capture_seconds=" << captured << " quiet_exposure_seconds=" << exposure
                          << " quiet_exposure_samples=" << scored_samples
                          << " quiet_requested_seconds=" << requested
                          << " false_openings=" << result.quiet_openings
                          << " false_coherent_openings=" << result.quiet_coherent_openings
                          << " false_statistical_openings=" << result.quiet_statistical_openings
                          << " false_energy_openings=" << result.quiet_energy_openings
                          << " false_helper_openings=" << result.quiet_helper_openings;
                if (result.first_quiet_opening_sample)
                    std::cout << " first_false_opening_sample=" << *result.first_quiet_opening_sample
                              << " first_false_opening_score=" << *result.first_quiet_opening_score
                              << " first_false_opening_cutoff=" << *result.first_quiet_opening_cutoff
                              << " first_false_opening_window=" << *result.first_quiet_opening_window;
                std::cout << '\n';
            }
            if (options.quiet_window && result.quiet_warmup_samples > 0) {
                const auto rate = profile.iq_rate_hz();
                std::cout << "quiet_warmup_trial=" << trial << " samples=" << result.quiet_warmup_samples
                          << " push_seconds=" << result.quiet_warmup_push_seconds << '\n';
                for (std::size_t i = 0; i < result.quiet_windows.size(); ++i) {
                    const auto& window = result.quiet_windows[i];
                    if (!window.samples) break;
                    std::cout << "quiet_window=" << i + 1 << " trial=" << trial
                              << " received_samples=" << window.samples << " scored_samples=" << window.scored_samples
                              << " push_seconds=" << window.push_seconds
                              << " compute_seconds_per_received_second=" << window.push_seconds * rate / window.samples;
                    if (window.scored_samples > 0)
                        std::cout << " compute_seconds_per_scored_second="
                                  << window.push_seconds * rate / window.scored_samples;
                    std::cout << " input_gaps=" << window.input_gaps
                              << " acquisition_exhausted=" << window.acquisition_exhausted
                              << " carrier_admission_certified=" << window.carrier_admission_certified;
                    print_work("cpu", window.cpu);
                    print_work("gpu", window.gpu);
                    print_work("coherent", window.coherent);
                    print_work("projection", window.projection);
                    print_work("projection_clock", window.projection_clock);
                    if (result.search.long_carrier_wander_hz > 0)
                        print_work("long_wander_vulkan", window.long_wander_vulkan);
                    std::cout << '\n';
                }
            }
        }
        if (options.quiet_window) {
            if (const auto rss = peak_process_rss_kib()) std::cout << "quiet_peak_process_rss_kib=" << *rss << '\n';
        }
        std::cout << "trials=" << options.trials << " jobs=" << options.jobs
                  << " waveform=" << waveform_id(profile.waveform) << " iq_rate=" << profile.iq_rate_hz()
                  << " fec_channel=" << profile.fec_channel.text()
                  << " rf_shift_hz=" << frequency_hz(profile.rf_shift_hz)
                  << " nominal_carrier_hz=" << frequency_hz(profile.nominal_carrier_hz())
                  << " copies=" << profile.copies << " hold=" << profile.cells_per_tone
                  << " fsk_rate_hz=" << profile.fsk_rate_hz() << " coded_mfsk=" << profile.coded_mfsk
                  << " tone_positions=" << profile.position_count()
                  << " payload=" << options.payload
                  << " background_noise=fresh_cryptographic"
                  << " path_gain_intervals=" << options.path_gains.size()
                  << " impulse_intervals=" << options.impulses.size()
                  << " data_outages=" << bool(options.data_outage)
                  << " data_outage_rf_return=" << (options.data_outage && options.data_outage->return_rf_fraction)
                  << " data_outage_phase_only=" << (options.data_outage && options.data_outage->reset_rf_phase)
                  << " cover_power_ratio=" << options.cover_ratio
                  << " cover_seed=" << (options.cover_fixture_seed ? "fixture" : "fresh")
                  << " cn0_db_hz=" << (cn0_db_hz ? std::to_string(*cn0_db_hz) : "not_set")
                  << " position_pool=" << (profile.wide_offset_pool() ? "wide-offset" :
                      profile.position_pool == PositionPool::hf_guarded_128 ? "guarded" : "wide")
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
                  << " coherent_cutoff=" << search.coherent_cutoff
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
