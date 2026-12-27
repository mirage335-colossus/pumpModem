#include "channel_random_process.hpp"
#include "datapump/matrix/session.hpp"
#include "matrix/scoring.hpp"
#include "matrix/simulation_vulkan.hpp"
#include "matrix/tone_transition.hpp"
#include "vulkan_loader.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <future>
#include <iostream>
#include <latch>
#include <limits>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
namespace loader = datapump::gpu::vulkan::loader;
using namespace datapump::matrix;
using namespace datapump::matrix::detail;
using datapump::channel_model::detail::FixedGaussianRay;
using Complex = std::complex<double>;

constexpr double tau = 2 * std::numbers::pi;
constexpr double ray_scale = .7071067811865475244;
constexpr std::size_t block = simulation_vulkan_block_samples;
constexpr double arrival = 31.1875;
constexpr double delay = 3.46875;
constexpr double iq_rate = 3200.;
constexpr unsigned position_a = 7, position_b = grid_positions - 4;
constexpr std::uint64_t index_rollover = std::uint64_t{1} << 32;

// Keep this oracle independent of the production width selector. It encodes
// the stated IQ-sample policy directly so the GPU path is checked against
// an analytical expectation, including both duration and edge thresholds.
unsigned expected_glide_half(int before, int after, std::uint64_t tone_samples, int quarters = 0) {
    const int step = std::abs(after - before);
    const int edge = std::max(std::abs(before + first_bin), std::abs(after + first_bin));
    unsigned half = mfsk_transition_samples;
    if (tone_samples >= mfsk_glide::long_samples &&
        (step >= mfsk_glide::large_step ||
         (step >= mfsk_glide::edge_step && edge >= mfsk_glide::edge_bin)))
        half = mfsk_max_transition_samples;
    else if (tone_samples >= mfsk_glide::medium_samples && step >= mfsk_glide::medium_step)
        half = 2 * mfsk_transition_samples;
    if (quarters > 2) quarters -= 4;
    if (quarters < -2) quarters += 4;
    if (quarters) {
        const double midpoint = (.5 * (before + after) + first_bin) * 15.625;
        const double guard = 1400. - (quarters > 0 ? midpoint : -midpoint);
        const double needed = std::abs(quarters) == 1 ? 6000. : 8000.;
        if (half * guard < needed)
            half = 2 * mfsk_transition_samples * guard >= needed
                ? 2 * mfsk_transition_samples : mfsk_max_transition_samples;
    }
    return half;
}

struct ToneFixture {
    std::uint64_t tone_samples, extent;
    bool smooth_tones, rolling_glides;
    double sample_rate;
    std::array<Complex, cell_samples> phases;
    std::vector<std::uint32_t> tones;
    std::vector<std::array<Complex, interpolation_phases>> response{grid_positions};

    ToneFixture(std::uint64_t tone_length, std::size_t count, bool smooth = false,
                unsigned smooth_first = 112, unsigned smooth_last = 236, unsigned phase_step = 0,
                bool rolling = false, double rate = 8000.)
        : tone_samples(tone_length), extent(tone_length * count), smooth_tones(smooth), rolling_glides(rolling),
          sample_rate(rate),
          tones(count) {
        for (std::size_t i = 0; i < phases.size(); ++i)
            phases[i] = std::polar(1., tau * static_cast<double>(i) / phases.size());
        const unsigned first = smooth ? smooth_first : position_a, last = smooth ? smooth_last : position_b;
        for (std::size_t i = 0; i < tones.size(); ++i)
            tones[i] = (i % 2 ? last : first) | (std::uint32_t(smooth ? (i * phase_step) & 3u : (3 * i + 1) % 4) << 9);
        const auto& taps = interpolation_table();
        for (auto position : {first, last}) {
            const auto bin = first_bin + int(position);
            for (std::size_t phase = 0; phase < taps.size(); ++phase) {
                for (std::size_t tap = 0; tap < taps[phase].size(); ++tap) {
                    const double angle = tau * bin * (int(tap) - interpolation_left) / cell_samples;
                    response[position][phase] += std::polar(1., angle) * taps[phase][tap];
                }
            }
        }
    }

    SimulationVulkanSource source() const {
        SimulationVulkanSource value{extent, tone_samples, tones, phases, response};
        value.smooth_tones = smooth_tones;
        value.rolling_glides = rolling_glides;
        return value;
    }

    Complex integer_sample(std::int64_t sample) const {
        if (sample < 0 || std::uint64_t(sample) >= extent) return {};
        const auto slot = std::uint64_t(sample) / tone_samples;
        const auto tone = tones[slot];
        if (tone & simulation_outage_flag) return {};
        const auto phase = (first_bin + int(tone & 511u)) * (sample % cell_samples) +
            (tone >> 9) * (cell_samples / 4);
        auto value = std::polar(1., tau * static_cast<double>(phase) / cell_samples);
        if (!smooth_tones) return value;
        const double local = double(std::uint64_t(sample) % tone_samples);
        const double remaining = double(tone_samples) - local;
        const auto previous = slot ? tones[slot - 1] : simulation_muted_tone;
        const auto next = slot + 1 < tones.size() ? tones[slot + 1] : simulation_muted_tone;
        // Independently integrate the smoothstep frequency ramp from the
        // previous flat oscillator, then compare with the current tone.
        const auto integrated_step = [](double u) {
            return std::pow(u, 6) - 3. * std::pow(u, 5) + 2.5 * std::pow(u, 4);
        };
        const auto normalize_turn = [](int turn) { return turn > 2 ? turn - 4 : turn < -2 ? turn + 4 : turn; };
        const int left_turn = previous == simulation_muted_tone ? 0 : normalize_turn(
            int((tone >> 9) & 3u) - int((previous >> 9) & 3u));
        const int right_turn = next == simulation_muted_tone ? 0 : normalize_turn(
            int((next >> 9) & 3u) - int((tone >> 9) & 3u));
        const auto rolling_width = [&](std::uint32_t before, std::uint32_t after, int turn) {
            const int a = int(before & 511u), b = int(after & 511u);
            const double scale = sample_rate / 8000.;
            const double edge = std::max(std::abs(a + first_bin), std::abs(b + first_bin)) * scale;
            const double step = std::abs(a - b) * scale;
            const double duration = double(tone_samples) / scale;
            const double half = duration >= mfsk_glide::long_samples &&
                (step >= mfsk_glide::large_step ||
                 (step >= mfsk_glide::edge_step && edge >= mfsk_glide::edge_bin))
                ? mfsk_max_transition_samples
                : duration >= mfsk_glide::medium_samples && step >= mfsk_glide::medium_step
                    ? 2. * mfsk_transition_samples : double(mfsk_transition_samples);
            double width = 2. * half * scale;
            if (turn) {
                const double midpoint = (.5 * (a + b) + first_bin) * sample_rate / cell_samples;
                const double guard = 1400. - (turn > 0 ? midpoint : -midpoint);
                const double rotation = (std::abs(turn) == 1 ? 1.5 : 2.) * sample_rate / guard;
                width = half == mfsk_transition_samples ? rotation : std::max(rotation, width);
            }
            return width;
        };
        const double left_width = previous == simulation_muted_tone ? 0. : rolling_glides
            ? rolling_width(previous, tone, left_turn)
            : 2. * expected_glide_half(int(previous & 511u), int(tone & 511u), tone_samples, left_turn);
        const double right_width = next == simulation_muted_tone ? 0. : rolling_glides
            ? rolling_width(tone, next, right_turn)
            : 2. * expected_glide_half(int(tone & 511u), int(next & 511u), tone_samples, right_turn);
        double phase_area = 0.;
        if (local < .5 * left_width && previous != simulation_muted_tone) {
            const double width = left_width;
            const double delta = int(tone & 511u) - int(previous & 511u);
            const double u = .5 - local / width;
            const double turn = u*u*u*(10. + u*(6.*u-15.));
            phase_area = delta * width * integrated_step(u) - .25 * left_turn * turn * cell_samples;
        }
        if (remaining <= .5 * right_width && next != simulation_muted_tone) {
            const double width = right_width;
            const double delta = int(next & 511u) - int(tone & 511u);
            const double u = .5 - remaining / width;
            const double turn = u*u*u*(10. + u*(6.*u-15.));
            phase_area += delta * width * integrated_step(u) +
                .25 * right_turn * turn * cell_samples;
        }
        value *= std::polar(1., tau * phase_area / cell_samples);
        if (!rolling_glides && previous == simulation_muted_tone && local < mfsk_edge_samples)
            value *= .5 - .5 * std::cos(std::numbers::pi * local / (mfsk_edge_samples - 1));
        if (!rolling_glides && next == simulation_muted_tone && remaining <= mfsk_edge_samples)
            value *= .5 - .5 * std::cos(std::numbers::pi * (remaining - 1.) / (mfsk_edge_samples - 1));
        return value;
    }

    // Reference every fractional sample by summing the zero-extended waveform.
    // The device's resident short-tone response has a separate derivation above.
    Complex sample(double coordinate) const {
        if (coordinate < 0 || coordinate >= extent + fractional_support_samples) return {};
        auto center = static_cast<std::int64_t>(coordinate);
        const auto fraction = coordinate - static_cast<double>(center);
        if (fraction == 0) return integer_sample(center);
        auto phase = static_cast<std::size_t>(std::lround(fraction * interpolation_phases));
        if (phase == interpolation_phases) {
            phase = 0;
            ++center;
        }
        Complex result{};
        for (std::size_t tap = 0; tap < interpolation_taps; ++tap)
            result += interpolation_table()[phase][tap] * integer_sample(center + int(tap) - interpolation_left);
        return result;
    }
};

double polynomial(const std::array<double, 4>& c, double index) {
    return c[0] + index * (c[1] + index * (c[2] + index * c[3]));
}

struct RestartFixture {
    std::uint64_t sample;

    struct Motion {
        long double bias, rate, acceleration, elapsed;

        double angle() const {
            return static_cast<double>(std::remainder(bias + rate * elapsed + acceleration * elapsed * elapsed,
                2.L * std::numbers::pi_v<long double>));
        }
    };

    Motion motion(double coordinate) const {
        // Keep the independent golden's phase accurately representable
        // near the end of a tone longer than 2^32 samples as well.
        const long double curvature = sample > index_rollover ? 1.e-12L : 3.e-5L;
        if (coordinate >= double(sample))
            return {1.23L, -.027L, -curvature, static_cast<long double>(coordinate) - sample};
        return {-.22L, .051L, curvature, coordinate};
    }

    SimulationSourcePhase coefficients(std::uint64_t start) const {
        auto m = motion(static_cast<double>(start));
        return {m.angle(), static_cast<double>(m.rate + 2.L * m.acceleration * m.elapsed),
            static_cast<double>(m.acceleration)};
    }
};

constexpr double uniform53(std::uint64_t random) {
    return static_cast<double>(random >> 11) * 0x1p-53;
}

struct EntropyFixture {
    std::vector<std::array<std::uint64_t, 2>> words;
    std::vector<std::uint8_t> bytes;

    explicit EntropyFixture(std::size_t count) : words(count), bytes(count * 16) {
        constexpr auto maximum = std::numeric_limits<std::uint64_t>::max();
        std::mt19937_64 random(46937);
        for (auto& sample : words) sample = {random(), random()};
        words[0] = {0, maximum};
        words[1] = {maximum, std::uint64_t{1} << 62}; // Radius near 6.06 sigma, quarter turn.
        words[2] = {1u << 11, maximum}; // Smallest positive radius draw.
        words[3] = {std::uint64_t{1} << 54, std::uint64_t{3} << 62};
        for (std::size_t i = 0; i < words.size(); ++i)
            for (unsigned word = 0; word < 2; ++word)
                for (unsigned byte = 0; byte < 8; ++byte)
                    bytes[16 * i + 8 * word + byte] = static_cast<std::uint8_t>(words[i][word] >> (56 - 8 * byte));
    }

    Complex noise(std::size_t i, double variance) const {
        return std::polar(std::sqrt(-variance * std::log1p(-uniform53(words[i][0]))),
            tau * uniform53(words[i][1]));
    }
};

std::size_t compare_capture(const MatrixVulkanAdapter& adapter, const ToneFixture& tones,
                            double noise_variance, bool diffuse = true, std::uint64_t restart_sample = 0,
                            const CarrierSettings* carrier_settings = nullptr, double rate = iq_rate,
                            const datapump::Crypto* carrier_key = nullptr) {
    if (restart_sample % cell_samples)
        throw std::runtime_error("Renderer fixture restart must align with staged source phase cells");
    const SimulationVulkanChannel channel{.iq_rate = rate, .arrival = arrival, .delay_samples = delay,
        .support_end = tones.extent + delay + fractional_support_samples, .noise_variance = noise_variance,
        .model = diffuse ? SimulationVulkanChannel::diffuse : SimulationVulkanChannel::flat, .phase_staging = diffuse};
    std::string error;
    auto source = tones.source();
    source.restart_phase = restart_sample != 0;
    std::optional<CarrierWaveform> carrier;
    std::vector<std::pair<std::uint64_t,std::uint64_t>> quiet;
    if (carrier_settings) {
        Profile profile;
        if(rate==8000)profile.waveform=Waveform::mid_15;
        if(profile.iq_rate_hz()!=rate)throw std::runtime_error("Carrier fixture rate mismatch");
        carrier.emplace(profile,*carrier_settings,0,tones.extent,
            UtcTime{std::chrono::seconds{1'800'000'000}},carrier_key);
        source.carrier=&*carrier;
        for(std::size_t i=0;i<tones.tones.size();++i)
            if(tones.tones[i]==simulation_muted_tone)
                quiet.emplace_back(i*tones.tone_samples,(i+1)*tones.tone_samples);
        source.carrier_quiet=quiet;
    }
    const RestartFixture restart{restart_sample};
    auto device = make_simulation_vulkan_device(adapter, source, channel, error);
    if (!device || device->device_uuid() != adapter.uuid)
        throw std::runtime_error("Physical Vulkan simulation unavailable: " + error);
    const auto placement = device->memory();
    if (!placement.buffer_bytes || placement.device_local_bytes > placement.buffer_bytes ||
        !placement.mapped_type_mask || !placement.mapped_heap_mask)
        throw std::runtime_error("Vulkan renderer memory receipt omitted actual mappings");
    FixedGaussianRay direct(.5, 17), echo(.5, 44929);
    double worst_error = 0;
    const auto run = [&](std::uint64_t first_sample, std::size_t count, bool finished, bool integer_source = false) {
        const EntropyFixture entropy(count);
        std::vector<SimulationVulkanBlock> blocks((count + block - 1) / block);
        std::vector<double> phase(diffuse ? count : 0);
        for (std::size_t b = 0; b < blocks.size(); ++b) {
            blocks[b] = {{.2361 + .078125 * b, 71.e-6, -1.4e-9, 4.3e-14},
                         {14'401'777.125 + 72.23 * b, .0168, 1.3e-8, -1.6e-13},
                         static_cast<std::uint32_t>(finished)};
            if (integer_source) blocks[b].clock = {arrival, 0., 0., 0.};
        }
        for (std::size_t i = 0; i < phase.size(); ++i) phase[i] = .18 * std::sin(.1073 * i);

        std::array<SimulationVulkanRay, 4> rays;
        std::array<std::vector<double>, 4> knots;
        if (!finished && diffuse) {
            const auto source_offset = integer_source ? 0. : -arrival;
            const auto start = (double(first_sample) + source_offset - 2) / rate;
            const auto end = (double(first_sample + count) + source_offset + 2) / rate;
            const auto direct_knots = direct.knot_windows(start, end, simulation_vulkan_maximum_ray_knots,
                std::span(knots).first<2>());
            const auto echo_knots = echo.knot_windows(start, end, simulation_vulkan_maximum_ray_knots,
                std::span(knots).last<2>());
            for (unsigned r = 0; r < rays.size(); ++r) {
                const auto& window = r < 2 ? direct_knots[r] : echo_knots[r - 2];
                rays[r] = {window.origin, window.rate, window.first, window.covariance, window.knots};
            }
        }
        const auto phase_first = first_sample > 1024 ? (first_sample - 1024) / cell_samples * cell_samples : 0;
        std::vector<SimulationSourcePhase> source_phase;
        if (source.restart_phase && !finished) {
            const auto phase_end = std::min(first_sample + count + 1024, tones.extent + fractional_support_samples);
            for (auto start = phase_first; start < phase_end; start += cell_samples)
                source_phase.push_back(restart.coefficients(start));
        }
        const SimulationVulkanBatch batch{static_cast<std::size_t>(first_sample), blocks,
            finished ? std::span<const double>{} : phase, rays, entropy.bytes, phase_first, source_phase};
        std::vector<Sample> output(count);
        SimulationWork::VulkanStages stages;
        if (!device->render(batch, output, {}, error, &stages))
            throw std::runtime_error("Vulkan render failed: " + error);
        // Active batches add four std430 ray descriptors, block metadata,
        // staged phases and float knots to the cryptographic input.
        const auto model_bytes = finished ? 0 :
            4 * 48 + batch.blocks.size_bytes() + batch.phase.size_bytes() + batch.source_phase.size_bytes();
        auto mapped_input_bytes = batch.entropy.size_bytes() + model_bytes;
        for (const auto& ray : rays) mapped_input_bytes += ray.knots.size() * sizeof(float);
        if(carrier && !finished) {
            const auto clamp_record=[&](double sample) {
                return std::uint64_t(std::floor(std::clamp(sample/rate,0.,tones.extent/rate)/.4));
            };
            double first=std::numeric_limits<double>::infinity(),last=-first;
            for(std::size_t b=0;b<blocks.size();++b) {
                const double n=double(std::min<std::size_t>(block,count-b*block)-1);
                first=std::min(first,double(first_sample+b*block)+blocks[b].clock[0]-arrival-delay);
                last=std::max(last,double(first_sample+b*block)+n+polynomial(blocks[b].clock,n)-arrival);
            }
            const auto opening=clamp_record(first)>0 ? clamp_record(first)-1 : 0;
            const auto records=clamp_record(last)+2-opening;
            mapped_input_bytes+=80+records*80+quiet.size()*16;
        }
        const auto mapped_output_bytes = sizeof(std::uint32_t) + output.size() * sizeof(Sample);
        if (stages.mapped_input_bytes != mapped_input_bytes || stages.mapped_output_bytes != mapped_output_bytes ||
            stages.dispatches != 1 || stages.submissions != 1 || stages.timed_submissions > 1 ||
            !(stages.submit_fence_seconds > 0.) || !(stages.device_command_seconds >= 0.) ||
            (!stages.timed_submissions && stages.device_command_seconds != 0.))
            throw std::runtime_error("Vulkan renderer profile omitted or miscounted completed batch work");
        const auto expect_no_commit = [&](const auto& rejected, std::stop_token stop, const char* message) {
            constexpr Sample sentinel{1001, -2002};
            std::ranges::fill(output, sentinel);
            if (device->render(rejected, output, stop, error) || error.empty() ||
                !std::ranges::all_of(output, [sentinel](Sample s) { return s == sentinel; }))
                throw std::runtime_error(message);
        };

        const auto emitted = [&](double coordinate) {
            auto value = tones.sample(coordinate);
            if(carrier) {
                double gain=1;
                const auto ramp=[](double t) {return .5-.5*std::cos(std::numbers::pi*std::clamp(t,0.,1.));};
                for(const auto& interval:quiet) {
                    if(coordinate>=interval.first && coordinate<interval.second) {gain=0;break;}
                    if(coordinate>=interval.second) gain*=ramp((coordinate-interval.second)/rate/.004);
                    if(coordinate<interval.first) gain*=ramp((interval.first-coordinate)/rate/.004);
                }
                value+=gain*carrier->sample(coordinate);
            }
            if (source.restart_phase && coordinate >= 0. && coordinate < tones.extent + fractional_support_samples)
                value *= std::polar(1., restart.motion(coordinate).angle());
            return value;
        };
        double signal_power = 0;
        for (std::size_t i = 0; i < output.size(); ++i) {
            const auto& coefficients = blocks[i / block];
            const double local = static_cast<double>(i % block);
            const double coordinate = double(first_sample + i) + polynomial(coefficients.clock, local) - arrival;
            Complex signal{};
            if (!finished && coordinate >= 0 && coordinate < channel.support_end) {
                const auto time = coordinate / rate;
                signal = diffuse ? ray_scale * (emitted(coordinate) * direct.value(time) +
                    emitted(coordinate - delay) * echo.value(time)) : emitted(coordinate);
                signal *= std::polar(1., polynomial(coefficients.carrier, local) + (diffuse ? phase[i] : 0.));
            }
            signal_power += std::norm(signal);
            const auto noise = entropy.noise(i, noise_variance);
            const auto delta = std::abs(Complex(output[i]) - (signal + noise));
            // Bound rounded interpolation/rays plus the float log near one,
            // where rounding the uniform complement most affects amplitude.
            const auto tolerance = 1.25e-5 * (1 + std::abs(signal)) +
                8e-6 * std::sqrt(noise_variance) + 3e-6 * std::abs(noise);
            worst_error = std::max(worst_error, delta);
            if (!(delta <= tolerance))
                throw std::runtime_error("Vulkan simulation exceeded IQ tolerance at capture sample " +
                    std::to_string(first_sample + i) + " (error " + std::to_string(delta) + ")");
        }
        if (!finished && signal_power < 1.) throw std::runtime_error("Active fixture produced no useful signal");
        if (first_sample == 0 && noise_variance == 0 && diffuse) {
            auto missing_knots = batch;
            missing_knots.rays[0].first += 100;
            expect_no_commit(missing_knots, {}, "A device render with missing ray knots committed output");
            if (source.restart_phase) {
                auto missing_phase = batch;
                missing_phase.source_phase = batch.source_phase.first(1);
                expect_no_commit(missing_phase, {}, "A device render with missing transmitter phase committed output");
                if (error.find("unstaged transmitter-phase cell") == std::string::npos)
                    throw std::runtime_error("The renderer failed to identify missing transmitter phase: " + error);
            }
        }
        if (finished && noise_variance > 0) {
            if (output[0] != Sample{} || std::abs(output[1]) < 6 * std::sqrt(noise_variance) ||
                std::abs(Complex(output[2]) - entropy.noise(2, noise_variance)) > 4.e-6 *
                    std::abs(entropy.noise(2, noise_variance)))
                throw std::runtime_error("Boundary AES words lost their Gaussian zero or tail behavior");
            std::stop_source cancel;
            cancel.request_stop();
            expect_no_commit(batch, cancel.get_token(), "A cancelled device render committed partial output");
        }
    };

    run(0, block + 137, false);
    if (tones.extent > index_rollover) {
        // This window crosses the old index limit within the first tone and
        // then reaches the second tone. The delayed ray still interpolates.
        run(index_rollover - 128, block + 137, false, true);
    }
    run(tones.extent - tones.tone_samples - 170, block + 137, false);
    run(tones.extent - 100, block + 137, false);
    run(tones.extent + 8192, 37, true);
    std::cout << "Vulkan simulation samples=" << tones.extent << " diffuse=" << diffuse
              << " variance=" << noise_variance << " max_iq_error=" << worst_error
              << " muted_tones=" << std::ranges::count(tones.tones, simulation_muted_tone)
              << " obstructed_tones=" << std::ranges::count_if(tones.tones, [](auto tone) {
                    return tone != simulation_muted_tone && (tone & simulation_outage_flag);
                 })
              << " restart_phase=" << source.restart_phase << " carrier=" << bool(carrier)
              << " smooth_tones=" << source.smooth_tones
              << " iq_rate=" << rate << '\n';
    return device->memory().buffer_bytes;
}

void compare_coded_mfsk_dispatch(const MatrixVulkanAdapter& adapter) {
    // A bounded prefix of the reported multi-hour geometry verifies the
    // complete simulator can actually select its device renderer.
    Profile profile{.copies=209,.waveform=Waveform::mid_15_62,.coded_mfsk=true,.mfsk_looks=80};
    const auto key=datapump::Crypto::amateur();
    const std::array<std::uint16_t,1> words{173};
    Search search{.ordinal_count=1,.carrier_radius_hz=0,.workers=2,.compute=Compute::automatic,
                  .keep_detector=false,.spread=false};
    search.vulkan_adapter_limit=1;
    search.vulkan_adapter_rotation=adapter.index;
    Simulation channel{.channel=Channel::diffuse,.block_en0_db=15.,.carrier_hz=0.,
        .drift_hz_per_second=0.,.clock_ppm=0.,.arrival_seconds=0.,.delay_ms=3.,.spread_hz=10.,
        .oscillators=SimulationOscillators{.wander=false}};
    channel.carrier=CarrierSettings{.data_watts=.002,.helper_watts=.1,.callsign="blah"};
    bool device_ran=false;
    std::stop_source stop;
    try {
        simulate(profile,key,search,words,channel,[&](SessionUpdate update) {
            if(!update.processing.simulation_work)return;
            const auto& work=*update.processing.simulation_work;
            if(work.render_vulkan.units) {
                if(work.render_vulkan_stages.failed_batches)
                    throw std::runtime_error("Coded MFSK carrier renderer fell back after a device failure");
                device_ran=true;
                std::cout<<"Coded MFSK Helper Vulkan prefix samples="<<work.render_vulkan.units
                         <<" batches="<<work.render_vulkan.assignments<<" renderer="<<adapter.name
                         <<" receiver="<<update.processing.route<<'\n';
                stop.request_stop();
            } else if(work.render_cpu.units>=4*simulation_vulkan_maximum_samples) {
                throw std::runtime_error("Coded MFSK Helper never dispatched its eligible device renderer: "+work.render_status);
            }
        },stop.get_token());
    } catch(const std::exception&) {
        if(!stop.stop_requested())throw;
    }
    if(!device_ran)throw std::runtime_error("No device-rendered coded MFSK Helper prefix");
}

// Run before any concurrent fixtures. Override only the loader's local
// function pointers in this test process, and only inject on the renderer's
// entropy buffer. All other allocations and commands use the real driver.
class EntropyMappingFailure {
public:
    EntropyMappingFailure(VkResult result, bool repeat)
        : result_(result), repeat_(repeat), map_(loader::vkMapMemory), free_(loader::vkFreeMemory) {
        active_ = this;
        loader::vkMapMemory = map;
        loader::vkFreeMemory = free;
    }
    ~EntropyMappingFailure() {
        loader::vkMapMemory = map_;
        loader::vkFreeMemory = free_;
        active_ = nullptr;
    }
    unsigned rejected() const { return rejected_; }
    unsigned attempts() const { return attempts_; }
    bool released() const { return pending_ == VK_NULL_HANDLE && freed_ == rejected_; }

private:
    static VKAPI_ATTR VkResult VKAPI_CALL map(VkDevice device, VkDeviceMemory memory, VkDeviceSize offset,
                                              VkDeviceSize size, VkMemoryMapFlags flags, void** data) {
        auto& fault = *active_;
        if (size == 16 * simulation_vulkan_maximum_samples) {
            ++fault.attempts_;
            if (fault.repeat_ || !fault.rejected_) {
                ++fault.rejected_;
                fault.pending_ = memory;
                return fault.result_;
            }
        }
        return fault.map_(device, memory, offset, size, flags, data);
    }
    static VKAPI_ATTR void VKAPI_CALL free(VkDevice device, VkDeviceMemory memory,
                                          const VkAllocationCallbacks* callbacks) {
        auto& fault = *active_;
        if (fault.pending_ == memory) {
            ++fault.freed_;
            fault.pending_ = VK_NULL_HANDLE;
        }
        fault.free_(device, memory, callbacks);
    }

    static inline EntropyMappingFailure* active_ = nullptr;
    VkResult result_;
    bool repeat_;
    PFN_vkMapMemory map_;
    PFN_vkFreeMemory free_;
    VkDeviceMemory pending_ = VK_NULL_HANDLE;
    unsigned attempts_ = 0, rejected_ = 0, freed_ = 0;
};

void compare_mapping_recovery(MatrixVulkanAdapter adapter, const ToneFixture& tones) {
    // Allow one renderer so a subsequent successful open also checks lease
    // release after the deliberately failed constructions.
    adapter.local_bytes = 8 * 48 * 1024 * 1024;
    const SimulationVulkanChannel channel{.iq_rate = iq_rate, .support_end = double(tones.extent),
        .noise_variance = 1., .phase_staging = false};
    const EntropyFixture entropy(block);
    const std::array<SimulationVulkanBlock, 1> blocks{};
    const SimulationVulkanBatch batch{16, blocks, {}, {}, entropy.bytes};
    std::string error;
    const auto render = [&](SimulationVulkanDevice& device) {
        std::vector<Sample> output(block);
        if (!device.render(batch, output, {}, error))
            throw std::runtime_error("Mapping fixture failed to render: " + error);
        return output;
    };
    const auto open = [&](bool& busy) {
        return make_simulation_vulkan_device(adapter, tones.source(), channel, error, &busy);
    };
    bool busy = false;
    auto baseline = open(busy);
    if (!baseline) throw std::runtime_error("Mapping fixture failed to initialize: " + error);
    const auto expected = render(*baseline);
    baseline.reset();

    std::unique_ptr<SimulationVulkanDevice> fallback;
    {
        EntropyMappingFailure fault(VK_ERROR_MEMORY_MAP_FAILED, false);
        fallback = open(busy);
        if (fault.rejected() != 1 || !fault.released())
            throw std::runtime_error("A failed Vulkan mapping did not release its candidate allocation");
    }
    if (fallback) {
        const auto memory = fallback->memory();
        if (busy || memory.mapping_retries != 1 ||
            memory.mapping_rejected.result_mask != (std::uint32_t{1} << -VK_ERROR_MEMORY_MAP_FAILED) ||
            !memory.mapping_rejected.type_mask || !memory.mapping_rejected.heap_mask ||
            memory.device_local_fallback_buffers + memory.host_fallback_buffers != 1 ||
            render(*fallback) != expected)
            throw std::runtime_error("The alternate Vulkan mapping lost its placement receipt or changed rendered IQ");
    } else if (!busy || error.find("memory mapping") == std::string::npos) {
        // A device with a single compatible type cannot recover until its
        // mapping pressure clears, and must report that as a deferral.
        throw std::runtime_error("Vulkan mapping exhaustion was not classified as temporary: " + error);
    }
    const bool recovered = bool(fallback);
    fallback.reset();

    {
        EntropyMappingFailure fault(VK_ERROR_MEMORY_MAP_FAILED, true);
        if (open(busy) || !busy || !fault.rejected() || !fault.released() ||
            error.find("memory mapping") == std::string::npos)
            throw std::runtime_error("Exhausted Vulkan mapping candidates did not defer and release: " + error);
    }
    {
        EntropyMappingFailure fault(VK_ERROR_DEVICE_LOST, true);
        if (open(busy) || busy || fault.attempts() != 1 || !fault.released())
            throw std::runtime_error("A terminal Vulkan mapping error was retried or leaked");
    }
    auto reopened = open(busy);
    if (!reopened || busy || render(*reopened) != expected)
        throw std::runtime_error("Vulkan mapping errors did not release the renderer lease: " + error);
    std::cout << "Vulkan mapping recovery and cleanup passed; alternate resident route " <<
        (recovered ? "exercised" : "unavailable") << '\n';
}

void compare_shared_renderers(MatrixVulkanAdapter adapter, const ToneFixture& tones) {
    // Lower the discovery quote to give this adapter exactly two renderer
    // leases. Allocations still use the real device and the production bounds.
    adapter.local_bytes = 8 * 2 * 48 * 1024 * 1024;
    const SimulationVulkanChannel channel{.iq_rate = iq_rate, .arrival = 0., .delay_samples = 0.,
        .support_end = double(tones.extent), .noise_variance = 1., .phase_staging = false};
    std::string error;
    const auto open_renderer = [&] {
        auto device = make_simulation_vulkan_device(adapter, tones.source(), channel, error);
        if (!device || device->device_uuid() != adapter.uuid)
            throw std::runtime_error("Shared Vulkan renderer unavailable: " + error);
        return device;
    };
    auto first = open_renderer();
    auto second = open_renderer();
    bool busy = false;
    if (make_simulation_vulkan_device(adapter, tones.source(), channel, error, &busy) || !busy)
        throw std::runtime_error("Shared Vulkan renderer did not enforce its lease bound: " + error);

    const EntropyFixture entropy(block);
    const std::array<SimulationVulkanBlock, 1> blocks{};
    const SimulationVulkanBatch first_batch{16, blocks, {}, {}, entropy.bytes};
    const SimulationVulkanBatch second_batch{std::size_t(tones.tone_samples) + 23, blocks, {}, {}, entropy.bytes};
    const auto render = [](SimulationVulkanDevice& device, const SimulationVulkanBatch& batch) {
        std::vector<Sample> output(block);
        std::string failure;
        if (!device.render(batch, output, {}, failure))
            throw std::runtime_error("Shared Vulkan renderer failed: " + failure);
        return output;
    };
    const auto first_expected = render(*first, first_batch);
    const auto second_expected = render(*first, second_batch);
    if (first_expected == second_expected)
        throw std::runtime_error("Shared Vulkan fixture sampled indistinguishable tones");

    std::latch ready(2);
    auto asynchronous = std::async(std::launch::async, [&] {
        ready.arrive_and_wait();
        return render(*first, first_batch);
    });
    ready.arrive_and_wait();
    if (render(*second, second_batch) != second_expected || asynchronous.get() != first_expected)
        throw std::runtime_error("Concurrent Vulkan renderers lost independent sample data");

    first.reset();
    auto reopened = open_renderer();
    if (render(*second, first_batch) != first_expected || render(*reopened, second_batch) != second_expected)
        throw std::runtime_error("Closing and reopening a Vulkan renderer affected independent sample data");
    std::cout << "Vulkan concurrent renderer leases released and reused\n";
}
} // namespace

int main(int argc, char** argv) {
    try {
        unsigned index = 0;
        if (argc != 1) {
            if (argc != 3 || std::string_view(argv[1]) != "--device-index")
                throw std::runtime_error("Usage: test_matrix_simulation_vulkan [--device-index N]");
            const std::string_view value(argv[2]);
            const auto [end, error] = std::from_chars(value.begin(), value.end(), index);
            if (end != value.end() || error != std::errc{}) throw std::runtime_error("Invalid Vulkan device index");
        }
        std::string discovery_error;
        const auto adapters = matrix_vulkan_adapters(discovery_error);
        const auto adapter = std::ranges::find(adapters, index, &MatrixVulkanAdapter::index);
        if (adapter == adapters.end() || !adapter->renderer_capable)
            throw std::runtime_error("Physical Vulkan renderer unavailable at device index " +
                std::to_string(index) + (discovery_error.empty() ? "" : ": " + discovery_error));
        const ToneFixture tones(1u << 22, 65);
        const auto diffuse_bytes = compare_capture(*adapter, tones, 0.);
        const auto flat_bytes = compare_capture(*adapter, tones, 0., false);
        if (!flat_bytes || diffuse_bytes <= flat_bytes)
            throw std::runtime_error("Vulkan allocated inactive phase or fading buffers for a flat capture");
        compare_capture(*adapter, tones, 1.e4);
        ToneFixture muted_tones(2 * cell_samples, 9);
        muted_tones.tones[1] = muted_tones.tones[2] = simulation_muted_tone;
        compare_capture(*adapter, muted_tones, 0.);
        compare_capture(*adapter, muted_tones, 0., true, 3 * muted_tones.tone_samples);
        compare_capture(*adapter, muted_tones, 1.e4, false, 3 * muted_tones.tone_samples);
        if constexpr (std::numeric_limits<std::size_t>::digits > 32) {
            ToneFixture long_tones(index_rollover + 3 * cell_samples, 3);
            compare_capture(*adapter, long_tones, 1.e4);
            long_tones.tones[1] = simulation_muted_tone;
            compare_capture(*adapter, long_tones, 0.);
            compare_capture(*adapter, long_tones, 0., true, 2 * long_tones.tone_samples);
        }
        CarrierSettings helper{.data_watts=.002,.helper_watts=.1,.callsign="blah"};
        ToneFixture mfsk(10240,16);
        compare_capture(*adapter,mfsk,0.,true,0,&helper,8000);
        mfsk.tones[3]=mfsk.tones[4]=simulation_muted_tone;
        compare_capture(*adapter,mfsk,1.,false,3*mfsk.tone_samples,&helper,8000);
        const auto key=datapump::Crypto::temporary();
        helper.aux_only="40W";
        ToneFixture short_mfsk(128,512);
        compare_capture(*adapter,short_mfsk,0.,true,0,&helper,8000,&key);
        ToneFixture smooth_short(128,512,true);
        compare_capture(*adapter,smooth_short,0.,true,0,nullptr,8000);
        smooth_short.tones[3]=smooth_short.tones[4]=simulation_muted_tone;
        smooth_short.tones[7]|=simulation_outage_flag;
        smooth_short.tones[8]|=simulation_outage_flag;
        // Staged source phase resets occur on 512-sample cells. Here the
        // reset is inside the two short quiet tones covering samples 384–640.
        compare_capture(*adapter,smooth_short,1.,false,cell_samples,&helper,8000,&key);
        // Exercise each adaptive-width branch, including keyed phase-turn
        // support at the same-frequency boundary.
        if (expected_glide_half(112,236,128) != 6 || expected_glide_half(112,127,256) != 6 ||
            expected_glide_half(112,128,256) != 12 || expected_glide_half(112,236,256) != 12 ||
            expected_glide_half(112,236,512) != 24 || expected_glide_half(112,120,512) != 6 ||
            expected_glide_half(144,207,512) != 12 || expected_glide_half(144,208,512) != 24 ||
            expected_glide_half(129,161,512) != 12 || expected_glide_half(128,160,512) != 24 ||
            expected_glide_half(112,112,128,2) != 6 || expected_glide_half(112,112,128,-2) != 24)
            throw std::runtime_error("Vulkan adaptive phase-glide fixtures do not cover the specified width boundaries");
        ToneFixture smooth_medium(256,32,true);
        compare_capture(*adapter,smooth_medium,0.,false,0,nullptr,8000);
        ToneFixture smooth_phase_quarter(128,32,true,112,236,1);
        compare_capture(*adapter,smooth_phase_quarter,0.,false,0,nullptr,8000);
        ToneFixture smooth_phase_half(128,32,true,112,236,2);
        compare_capture(*adapter,smooth_phase_half,0.,false,0,nullptr,8000);
        ToneFixture smooth_same_frequency(128,32,true,112,236,2);
        for (auto& tone : smooth_same_frequency.tones) tone = 112u | (tone & (3u << 9));
        compare_capture(*adapter,smooth_same_frequency,0.,false,0,nullptr,8000);
        for (const double rate : {3200., 8000., 16000., 32000.}) {
            ToneFixture rolling(4096,12,true,165,187,1,true,rate);
            compare_capture(*adapter,rolling,0.,false,0,nullptr,rate);
        }
        ToneFixture smooth_medium_small_step(256,32,true,112,120);
        compare_capture(*adapter,smooth_medium_small_step,0.,false,0,nullptr,8000);
        ToneFixture smooth_large_step_boundary(512,32,true,144,208);
        compare_capture(*adapter,smooth_large_step_boundary,0.,false,0,nullptr,8000);
        ToneFixture smooth_long_edge(512,32,true,100,132);
        compare_capture(*adapter,smooth_long_edge,0.,false,0,nullptr,8000);
        ToneFixture smooth_edge_boundary(512,32,true,128,160);
        compare_capture(*adapter,smooth_edge_boundary,0.,false,0,nullptr,8000);
        ToneFixture smooth_below_edge_boundary(512,32,true,129,161);
        compare_capture(*adapter,smooth_below_edge_boundary,0.,false,0,nullptr,8000);
        ToneFixture smooth_long_low_edge(512,32,true,144,176);
        compare_capture(*adapter,smooth_long_low_edge,0.,false,0,nullptr,8000);
        ToneFixture smooth_slow(1280,32,true);
        compare_capture(*adapter,smooth_slow,0.,true,0,&helper,8000);
        helper.aux_only="Off";
        helper.helper_watts=40.;
        ToneFixture long_helper(1u<<22,3);
        compare_capture(*adapter,long_helper,1.,true,0,&helper);
        if constexpr (std::numeric_limits<std::size_t>::digits > 32) {
            ToneFixture wide_helper(index_rollover+3*cell_samples,3);
            compare_capture(*adapter,wide_helper,0.,false,0,&helper);
            ToneFixture smooth_wide(index_rollover+3*cell_samples,4,true);
            smooth_wide.tones[1]|=simulation_outage_flag;
            smooth_wide.tones[2]=simulation_muted_tone;
            compare_capture(*adapter,smooth_wide,0.,false,0,&helper,8000);
            ToneFixture rolling_wide(index_rollover+3*cell_samples,4,true,165,187,1,true,32000.);
            compare_capture(*adapter,rolling_wide,0.,false,0,nullptr,32000.);
        }
        compare_mapping_recovery(*adapter, tones);
        compare_shared_renderers(*adapter, tones);
        compare_coded_mfsk_dispatch(*adapter);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
