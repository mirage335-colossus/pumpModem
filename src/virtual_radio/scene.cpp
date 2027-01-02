#include "datapump/virtual_radio/scene.hpp"

#include "datapump/background_noise.hpp"
#include "datapump/virtual_radio/replay.hpp"
#include "datapump/virtual_radio/diagnostics.hpp"
#include "datapump/virtual_radio/satellite.hpp"
#include "datapump/satellite/catalog.hpp"
#include "datapump/tunnel/sonate_page.hpp"
#include "packet_relay.hpp"
#include "practice.hpp"
#include "datapump/tuning.hpp"
#include "../gui/spread_presets.hpp"
#include "../channel_random_process.hpp"

#include <algorithm>
#include <array>
#include <openssl/rand.h>
#include <cmath>
#include <complex>
#include <cstdint>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <unordered_set>
#include <unordered_map>

namespace datapump::virtual_radio {
namespace {
using Complex = std::complex<double>;
constexpr double pi = std::numbers::pi;
constexpr double tau = 2 * pi;
constexpr std::size_t analytic_taps = 63;
constexpr std::size_t band_taps = 129;
constexpr std::size_t delay_capacity = sample_rate / 2;
// Longest shared profile is Acoustic worst (35 ms), plus interpolation.
constexpr std::size_t spread_delay_capacity = 35 * sample_rate / 1000 + 2;
bool lsb(Mode mode) { return mode == Mode::lsb; }
bool if_mode(Mode mode) { return mode == Mode::if12; }

std::array<double, analytic_taps> make_hilbert() {
    std::array<double, analytic_taps> taps{};
    constexpr int centre = static_cast<int>(analytic_taps / 2);
    for (std::size_t i = 0; i < taps.size(); ++i) {
        const int k = static_cast<int>(i) - centre;
        if (k != 0 && (k & 1)) {
            const double window = .54 - .46 * std::cos(tau * i / (taps.size() - 1));
            taps[i] = 2.0 / (pi * k) * window;
        }
    }
    return taps;
}

std::array<Complex, band_taps> make_passband(double low_hz, double high_hz) {
    std::array<Complex, band_taps> taps{};
    constexpr int centre = static_cast<int>(band_taps / 2);
    const double midpoint = (low_hz + high_hz) / 2;
    const double half_width = (high_hz - low_hz) / 2;
    for (std::size_t i = 0; i < taps.size(); ++i) {
        const int k = static_cast<int>(i) - centre;
        const double ideal = k == 0 ? 2 * half_width / sample_rate :
            std::sin(tau * half_width * k / sample_rate) / (pi * k);
        const double window = .54 - .46 * std::cos(tau * i / (taps.size() - 1));
        const double angle = tau * midpoint * static_cast<double>(k) / sample_rate;
        taps[i] = ideal * window * Complex(std::cos(angle), std::sin(angle));
    }
    return taps;
}
std::array<double, band_taps> make_lowpass(double high_hz) {
    std::array<double, band_taps> taps{};
    constexpr int centre = static_cast<int>(band_taps / 2);
    const double edge = high_hz / sample_rate;
    double sum = 0;
    for (std::size_t i = 0; i < taps.size(); ++i) {
        const int k = static_cast<int>(i) - centre;
        const double ideal = k == 0 ? 2 * edge : std::sin(tau * edge * k) / (pi * k);
        const double window = .54 - .46 * std::cos(tau * i / (taps.size() - 1));
        taps[i] = ideal * window;
        sum += taps[i];
    }
    for (auto& tap : taps) tap /= sum;
    return taps;
}
const auto& hilbert_taps() {
    static const auto value = make_hilbert();
    return value;
}
std::uint64_t key(std::uint32_t tx, std::uint32_t rx) {
    return (std::uint64_t(tx) << 32) | rx;
}
double clamp_finite(double value, double low, double high, const char* what) {
    if (!std::isfinite(value) || value < low || value > high)
        throw std::invalid_argument(what);
    return value;
}
}

struct Scene::Impl {
    std::uint64_t spread_seed{};
    explicit Impl(RelayTranslation translation):satellites(translation) {
        if(RAND_bytes(reinterpret_cast<unsigned char*>(&spread_seed),sizeof spread_seed)!=1)
            throw std::runtime_error("Cannot initialize the virtual propagation model.");
    }
    struct Transmitter {
        std::array<double, analytic_taps> history{};
        std::size_t write = 0;
        double fm_phase = 0;
        Complex analytic(double x, bool lower) {
            const auto& taps = hilbert_taps();
            history[write] = x;
            double q = 0;
            for (std::size_t i = 0; i < taps.size(); ++i) {
                const auto at = (write + history.size() - i) % history.size();
                q += taps[i] * history[at];
            }
            const auto delayed = history[(write + history.size() - taps.size() / 2) % history.size()];
            write = (write + 1) % history.size();
            Complex value(delayed, q);
            return lower ? std::conj(value) : value;
        }
        Complex render(double x, Mode mode, bool keyed) {
            if (!keyed) x = 0;
            if (mode == Mode::am) {
                const double envelope = keyed ? std::clamp(.55 + .45 * x, 0., 1.1) : 0.;
                return Complex(envelope, 0);
            }
            if (mode == Mode::fm) {
                fm_phase = std::remainder(fm_phase + tau * 2500 * std::clamp(x, -1., 1.) /
                                          sample_rate, tau);
                return keyed ? std::polar(.7, fm_phase) : Complex{};
            }
            return analytic(x, lsb(mode));
        }
    };
    struct Passband {
        std::array<Complex, band_taps> filter{};
        std::array<Complex, band_taps> filter_taps{};
        std::array<double, band_taps> lowpass_taps{};
        std::size_t filter_write = 0;
        std::uint32_t filter_bandwidth = 0;
        Mode filter_mode = Mode::usb;
        std::optional<RadioBand> clipped;
        bool lowpass = false;
        void configure(const Radio& radio, std::optional<RadioBand> limit = {}) {
            if (radio.bandwidth_hz == filter_bandwidth && radio.rx_mode == filter_mode &&
                limit == clipped) return;
            filter_bandwidth = radio.bandwidth_hz;
            filter_mode = radio.rx_mode;
            clipped = limit;
            // Fold the moving spacecraft edge into this link's existing FIR
            // without resetting its history or clipping other stations.
            auto band = clipped.value_or(radio_band(filter_mode, filter_bandwidth));
            if (lsb(filter_mode)) band = {-band.high_hz, -band.low_hz};
            lowpass = band.low_hz == -band.high_hz;
            if (lowpass) lowpass_taps = make_lowpass(band.high_hz);
            else filter_taps = make_passband(band.low_hz, band.high_hz);
        }
        Complex filter_sample(Complex input) {
            if (lsb(filter_mode)) input = std::conj(input);
            filter[filter_write] = input;
            Complex out{};
            if (lowpass) {
                for (std::size_t k = 0; k < lowpass_taps.size(); ++k) {
                    const auto at = (filter_write + filter.size() - k) % filter.size();
                    out += lowpass_taps[k] * filter[at];
                }
            } else {
                for (std::size_t k = 0; k < filter_taps.size(); ++k) {
                    const auto at = (filter_write + filter.size() - k) % filter.size();
                    out += filter_taps[k] * filter[at];
                }
            }
            filter_write = (filter_write + 1) % filter.size();
            return out;
        }
    };
    struct Receiver {
        // A new private stream for every receiver. Scale independent draws at
        // use time so changing levels does not restart the noise stream.
        background_noise::Generator noise{
            background_noise::Config{background_noise::Mode::SuppressionDb, 0., std::sqrt(2.)}};
        Passband band;
        double dial = 0, am_dc = 0, fm_phase = 0;
        bool have_phase = false;

        // Each receiver owns its own filter and oscillator, and receives
        // only the part of the common emission currently reaching its site.
        Passband packet_band;
        double packet_phase=0,packet_start=0,packet_last=0;
        channel_model::detail::FixedGaussianRay direct{.1,0x7291},echo{.1,0x7292};
        bool packet(const Radio& radio,const PacketRelay::Ray& ray,double utc,
                    std::span<std::complex<float>> rf,Samples& out,double* energy=nullptr) {
            const bool nonlinear=radio.rx_mode==Mode::am||radio.rx_mode==Mode::fm;
            if(packet_start!=ray.start_utc||std::abs(utc-packet_last-.02)>.0001) {
                packet_start=ray.start_utc;
                packet_band={};
                packet_phase=0;
            }
            packet_last=utc;
            if(!nonlinear)packet_band.configure(radio);
            const double step=tau*ray.offset_hz/sample_rate;
            const auto at=[&](std::int64_t i) {
                return i>=0&&i<std::int64_t(ray.carrier.size())?Complex(ray.carrier[i]):Complex{};
            };
            // HF Best, two equal-power rays with 0.5 ms delay. Retain the
            // absolute pass clock and the tail beyond the last keyed sample.
            for(std::size_t i=0;i<block_size;++i) {
                const auto index=ray.first+std::int64_t(i);
                const auto time=utc+double(i)/sample_rate;
                auto signal=(direct.value(time)*at(index)+echo.value(time)*at(index-24))*
                     (ray.field*std::polar(std::numbers::sqrt2/2.,packet_phase));
                if(energy)*energy+=std::norm(signal);
                packet_phase=std::remainder(packet_phase+step,tau);
                if(nonlinear)rf[i]+=static_cast<std::complex<float>>(signal);
                else {
                    signal=packet_band.filter_sample(signal);
                    if(if_mode(radio.rx_mode))signal*=std::polar(1.,tau*.25*double(i%4));
                    out[i]+=static_cast<float>(signal.real());
                }
            }
            return true;
        }

        void detect(const Radio& radio, std::span<const std::complex<float>> rf,
                    bool recorded, double reference, double added, Samples& samples) {
            if (dial == 0 || band.filter_mode != radio.rx_mode || band.filter_bandwidth != radio.bandwidth_hz ||
                std::abs(radio.rx_hz - dial) > radio.bandwidth_hz) {
                band = {};
                am_dc = 0;
                have_phase = false;
            }
            dial = radio.rx_hz;
            band.configure(radio);
            // Match Replay's real IF downconverter (2 exp(-jωt)). Before
            // low-pass filtering its two-sided noise density is 4 σ²/Fs.
            const double scale = 2 * added;
            const double background = 2 * reference;
            const double floor_power = (scale * scale + background * background) *
                                       radio.bandwidth_hz / sample_rate;
            for (std::size_t n = 0; n < block_size; ++n) {
                Complex x = Complex(rf[n]) + scale * noise.complex();
                if (!recorded) x += background * noise.complex();
                const Complex y = band.filter_sample(x);
                if (radio.rx_mode == Mode::am) {
                    // AC-coupled envelope detector. Track the received carrier
                    // rather than assuming the transmitter's original level.
                    const double envelope = std::abs(y);
                    am_dc += .004 * (envelope - am_dc);
                    samples[n] = static_cast<float>((envelope - am_dc) / .45);
                } else {
                    const double phase = std::arg(y);
                    const double deviation = have_phase ?
                        std::remainder(phase - fm_phase, tau) * sample_rate / tau : 0.;
                    fm_phase = phase;
                    have_phase = true;
                    // Softly quiet the discriminator on noise alone, without
                    // consulting any transmitter's keyed state or identity.
                    const double power = std::norm(y);
                    const double weight = power / (power + 8 * floor_power);
                    samples[n] = static_cast<float>(weight * std::clamp(deviation / 2500., -1., 1.));
                }
            }
        }
    };
    struct Link {
        std::array<Complex, delay_capacity> delay{};
        Passband band;
        std::size_t delay_write = 0;
        double carrier_phase = 0, if_phase = 0;
        std::size_t tail = 0;
        std::array<Complex, spread_delay_capacity> spread_delay_history{};
        std::size_t spread_write = 0;
        std::uint32_t spread_index = std::numeric_limits<std::uint32_t>::max();
        double spread_delay_samples = 0;
        std::optional<channel_model::detail::FixedGaussianRay> spread_direct_ray;
        std::optional<channel_model::detail::FixedGaussianRay> spread_echo_ray;
        double calibrated_margin_db = std::numeric_limits<double>::quiet_NaN();
        double calibrated_requirement = 0;
        bool calibrated_cn0_valid = false;
        double calibrated_margin_gain = 1;
        double last_calibration_utc = 0;
        double calibration_latitude = 0, calibration_longitude = 0;
        double calibration_tx_latitude = 0, calibration_tx_longitude = 0;
        double calibration_rx_hz = 0, calibration_tx_hz = 0;
        std::uint32_t calibration_bandwidth = 0;
        Mode calibration_rx_mode = Mode::usb, calibration_tx_mode = Mode::usb;
        std::uint32_t calibration_norad = 0, calibration_tx_norad = 0;
        bool calibration_rx_site = false, calibration_tx_site = false;
        bool margin_calibrated = false;
        double delay_samples = 0;
        double gain = 1;
        double phase_offset = 0;
        double last_path_phase = 0, continuous_path_phase = 0;
        bool have_path_phase = false;
        double last_delta = 0, last_path_gain = 0;
        double last_delay_seconds = 0;
        bool last_inverted = false, had_satellite_path = false, last_satellite_path = false;
        std::optional<RadioBand> last_clipped_band;
        void configure(double delay_seconds, double field_gain, double phase) {
            delay_samples = std::clamp(delay_seconds * sample_rate, 0.,
                                       static_cast<double>(delay_capacity - band_taps - 2));
            gain = std::clamp(field_gain, 0., 1000.);
            if (!have_path_phase) {
                continuous_path_phase = phase;
                have_path_phase = true;
            } else {
                continuous_path_phase += std::remainder(phase - last_path_phase, tau);
            }
            last_path_phase = phase;
            phase_offset = continuous_path_phase;
        }
        static std::uint64_t scramble(std::uint64_t value) {
            value += 0x9e3779b97f4a7c15ULL;
            value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ULL;
            value = (value ^ (value >> 27)) * 0x94d049bb133111ebULL;
            return value ^ (value >> 31);
        }
        void configure_spread(std::uint32_t selected, std::uint64_t identity,
                              std::uint64_t scene_seed) {
            const auto options = gui::fast_spread_presets();
            if (selected >= options.size())
                throw std::invalid_argument("virtual spread selection is invalid");
            if (spread_index == selected) return;
            const auto& preset = options[selected];
            spread_index = selected;
            spread_delay_samples = preset.delay_ms * sample_rate / 1000.;
            if(spread_delay_samples>spread_delay_history.size()-2)
                throw std::invalid_argument("Virtual spread exceeds the delay buffer");
            spread_delay_history.fill({});
            spread_write = 0;
            spread_direct_ray.reset();
            spread_echo_ray.reset();
            // Match the operating Fast and Matrix simulations. Each nonzero
            // declaration gives the full two-sigma width of both diffuse rays.
            if (preset.doppler_hz > 0) {
                const auto seed = scramble(scene_seed ^ identity ^ (std::uint64_t(selected) << 32));
                spread_direct_ray.emplace(preset.doppler_hz, scramble(seed));
                spread_echo_ray.emplace(preset.doppler_hz, scramble(seed + 1));
            }
        }
        Complex spread(Complex input, double seconds) {
            spread_delay_history[spread_write] = input;
            const auto whole = static_cast<std::size_t>(spread_delay_samples);
            const double fraction = spread_delay_samples - whole;
            const auto first = (spread_write + spread_delay_history.size() - whole) % spread_delay_history.size();
            const auto second = (first + spread_delay_history.size() - 1) % spread_delay_history.size();
            const Complex delayed = spread_delay_history[first] * (1 - fraction) +
                                    spread_delay_history[second] * fraction;
            spread_write = (spread_write + 1) % spread_delay_history.size();
            const auto direct = spread_direct_ray->value(seconds);
            const auto echo = spread_echo_ray->value(seconds);
            constexpr double path_gain = .7071067811865475244;
            return path_gain * (direct * input + echo * delayed);
        }
        bool calibrate_margin(const Radio& transmitter, const Radio& receiver, double utc,
                              double signal_rms, double background_rms, double channel_gain) {
            const bool satellite_session = transmitter.norad != 0 &&
                                           transmitter.norad == receiver.norad;
            const bool geometry_changed = receiver.site_valid != calibration_rx_site ||
                transmitter.site_valid != calibration_tx_site ||
                receiver.latitude != calibration_latitude ||
                receiver.longitude != calibration_longitude ||
                transmitter.latitude != calibration_tx_latitude ||
                transmitter.longitude != calibration_tx_longitude ||
                receiver.norad != calibration_norad ||
                transmitter.norad != calibration_tx_norad ||
                (!satellite_session && receiver.rx_hz != calibration_rx_hz) ||
                (!satellite_session && transmitter.tx_hz != calibration_tx_hz) ||
                receiver.rx_mode != calibration_rx_mode ||
                transmitter.tx_mode != calibration_tx_mode ||
                receiver.bandwidth_hz != calibration_bandwidth;
            const bool time_reset = utc < last_calibration_utc - 1.;
            if (margin_calibrated && calibrated_cn0_valid==receiver.cn0_valid &&
                !geometry_changed && !time_reset &&
                utc - last_calibration_utc < 1800.) return true;
            if (receiver.margin_db > 2. && receiver.cn0_valid) {
                if (!(signal_rms > 1e-12) || !(background_rms > 1e-12) ||
                    !(channel_gain > 0)) return false;
                const double target_rms = background_rms * std::sqrt(
                    2. * std::pow(10., (receiver.required_cn0_db + 2.) / 10.) /
                    sample_rate);
                // A weak or fading input is left alone. Calibration only
                // spends existing link margin and never boosts a waveform.
                calibrated_margin_gain = std::min(1., target_rms /
                    (signal_rms * channel_gain));
            } else {
                const double excess = std::max(0., receiver.margin_db - 2.);
                calibrated_margin_gain = std::pow(10., -excess / 20.);
            }
            calibrated_margin_db = receiver.margin_db;
            calibrated_requirement = receiver.required_cn0_db;
            calibrated_cn0_valid = receiver.cn0_valid;
            calibration_latitude = receiver.latitude;
            calibration_longitude = receiver.longitude;
            calibration_tx_latitude = transmitter.latitude;
            calibration_tx_longitude = transmitter.longitude;
            calibration_norad = receiver.norad;
            calibration_tx_norad = transmitter.norad;
            calibration_rx_site = receiver.site_valid != 0;
            calibration_tx_site = transmitter.site_valid != 0;
            calibration_rx_hz = receiver.rx_hz;
            calibration_tx_hz = transmitter.tx_hz;
            calibration_bandwidth = receiver.bandwidth_hz;
            calibration_rx_mode = receiver.rx_mode;
            calibration_tx_mode = transmitter.tx_mode;
            last_calibration_utc = utc;
            margin_calibrated = true;
            return true;
        }
        Complex delayed(Complex input) {
            delay[delay_write] = input;
            const auto whole = static_cast<std::size_t>(delay_samples);
            const auto fraction = delay_samples - whole;
            const auto first = (delay_write + delay_capacity - whole) % delay_capacity;
            const auto second = (first + delay_capacity - 1) % delay_capacity;
            const Complex output = delay[first] * (1 - fraction) + delay[second] * fraction;
            delay_write = (delay_write + 1) % delay_capacity;
            return output;
        }
        void clear_samples() {
            delay.fill({});
            spread_delay_history.fill({});
            spread_write=0;
            band.filter.fill({});
            delay_write = band.filter_write = 0;
            tail = 0;
        }
    };

    std::unordered_map<std::uint32_t, Transmitter> tx_state;
    std::unordered_map<std::uint64_t, Link> links;
    std::unordered_map<std::uint32_t, Receiver> receivers;
    PacketRelay sonate{59112},iss{25544};
    Replay replay;
    SatellitePaths satellites;

    // A local host summary for a public satellite transmission window. It
    // combines anonymous receiver blocks without retaining station identities,
    // sites, dials, modulation choices or samples. No summary enters an Output.
    struct RfWindow {
        Diagnostic event{.modem=Modem::relay,.outcome=Outcome::rf_window};
        bool active() const {return event.norad!=0;}
        bool transmitter_site_missing=false;
        unsigned carrier_blocks=0;
        double signal_energy=0,background_power=0,carrier_background_power=0;

        void finish() {
            if(!active())return;
            if(event.rf_blocks) {
                if(carrier_blocks) {
                    const double real_power=signal_energy/(2.*block_size*carrier_blocks);
                    if(real_power>0)event.modeled_signal_dbfs=10.*std::log10(real_power);
                }
                const double floor=carrier_blocks?carrier_background_power/carrier_blocks:
                    background_power/event.rf_blocks;
                if(floor>0)event.modeled_background_dbfs=10.*std::log10(floor);
            }
            record(event);
            *this={};
        }
        void observe(const Input& input,Source source,double rms,bool present,double energy,
                     double offset=unmeasured) {
            ++event.rf_blocks;
            switch(source) {
            case Source::quiet:++event.rf_flat_blocks;break;
            case Source::generated:++event.rf_generated_blocks;break;
            case Source::recording:++event.rf_preset_blocks;break;
            case Source::noise:++event.rf_archive_blocks;break;
            case Source::invalid:++event.rf_invalid_blocks;break;
            }
            const double power=rms*rms*(1.+std::pow(10.,input.radio.noise_db/10.));
            background_power+=power;
            if(!input.radio.site_valid||transmitter_site_missing)++event.rf_missing_site_blocks;
            else if(!present)++event.rf_no_carrier_blocks;
            if(!present)return;
            ++carrier_blocks;
            signal_energy+=energy;
            carrier_background_power+=power;
            if(std::isfinite(offset)&&(!std::isfinite(event.modeled_offset_hz)||
               std::abs(offset)>std::abs(event.modeled_offset_hz)))
                event.modeled_offset_hz=offset;
        }
    } rf_window;
    // At most one distinct spacecraft per keyed station, even when several
    // independent passes overlap. No allocation or per-station RF history.
    std::array<RfWindow,max_stations> analog_windows{};
    RfWindow* analog_window(unsigned norad) {
        for(auto& window:analog_windows)if(window.event.norad==norad)return &window;
        return nullptr;
    }
    void update_windows(std::span<const Input> stations,double utc) {
        if(rf_window.active()&&utc<rf_window.event.utc)rf_window={};
        if(rf_window.active()&&utc>=rf_window.event.utc+tunnel::sonate::spacing)rf_window.finish();
        for(auto& window:analog_windows)if(window.active()) {
            if(utc<window.event.utc) {window={};continue;}
            // Analog relays have no field clock. Close at unkey or ten seconds.
            if(utc>=window.event.utc+10.||std::ranges::none_of(stations,[&](const Input& input) {
                return input.transmitting&&!input.radio.tunnel_norad&&input.radio.norad==window.event.norad;
            }))window.finish();
            else window.transmitter_site_missing=true;
        }
        if(!(utc>=0&&utc<=253402300799.))return;
        for(const auto& input:stations) {
            if(!input.transmitting)continue;
            if(input.radio.tunnel_norad) {
                if(rf_window.active()||input.radio.tunnel_norad!=59112||!input.relay.start)continue;
                // Use the actual first PCM block, not the PTT deadline.
                const auto slot=tunnel::sonate::slot_at(utc);
                rf_window.event.norad=59112;
                rf_window.event.utc=slot.utc;
                rf_window.event.position=int(slot.position);
                continue;
            }
            const auto id=input.radio.norad;
            if(!id)continue;
            auto* window=analog_window(id);
            if(!window) {
                if(std::ranges::none_of(satellite::catalog(),[&](const auto& m) {
                    return m.norad==static_cast<int>(id);
                }))continue;
                window=analog_window(0);
                if(!window)continue;
                window->event.norad=id;
                window->event.utc=utc;
                window->transmitter_site_missing=true;
            }
            if(input.radio.site_valid)window->transmitter_site_missing=false;
        }
    }

    static double light_delay(const Radio& a, const Radio& b) {
        if (!a.site_valid || !b.site_valid) return 0;
        const auto lat1 = a.latitude * pi / 180, lat2 = b.latitude * pi / 180;
        const auto dlat = lat2 - lat1, dlon = (b.longitude - a.longitude) * pi / 180;
        const auto h = std::pow(std::sin(dlat / 2), 2) +
                       std::cos(lat1) * std::cos(lat2) * std::pow(std::sin(dlon / 2), 2);
        const double surface = 6371000 * 2 * std::asin(std::sqrt(std::clamp(h, 0., 1.)));
        const double dz = b.altitude_m - a.altitude_m;
        return std::hypot(surface, dz) / 299792458.;
    }

    void mix(std::span<const Input> stations, std::span<Output> outputs, double utc) {
        if (stations.size() > max_stations || stations.size() != outputs.size())
            throw std::invalid_argument("virtual scene station count is invalid");
        clamp_finite(utc, -1e10, 1e10, "virtual scene time is invalid");
        std::unordered_set<std::uint32_t> ids;
        for (const auto& input : stations) {
            if (!ids.insert(input.id).second)
                throw std::invalid_argument("virtual station ids must be unique");
            clamp_finite(input.radio.rx_hz, 1., 1e11, "virtual receive frequency is invalid");
            clamp_finite(input.radio.tx_hz, 1., 1e11, "virtual transmit frequency is invalid");
            clamp_finite(input.radio.power_w, 0., 1e6, "virtual transmit power is invalid");
            clamp_finite(input.radio.margin_db, -300., 300., "virtual receive margin is invalid");
            clamp_finite(input.radio.required_cn0_db, -1000., 1000.,
                         "virtual required C/N0 is invalid");
            clamp_finite(input.radio.latitude, -90., 90., "virtual latitude is invalid");
            clamp_finite(input.radio.longitude, -180., 180., "virtual longitude is invalid");
            clamp_finite(input.radio.altitude_m, -1000., 100000., "virtual altitude is invalid");
            if (input.radio.rx_mode > Mode::if12 || input.radio.tx_mode > Mode::fm ||
                input.radio.practice > Practice::morse || input.radio.cn0_valid > 1 ||
                input.radio.bandwidth_hz < 100 || input.radio.bandwidth_hz > 24000 ||
                input.radio.spread >= gui::fast_spread_presets().size() ||
                input.transmitting > 1 || input.listening > 1 ||
                (input.radio.tunnel_norad&&input.radio.tunnel_norad!=59112&&input.radio.tunnel_norad!=25544)||
                input.relay.start>1||input.relay.complete>1||input.relay.count>24||input.relay.up_count>24||
                (input.relay.tones>>input.relay.count)||(input.relay.up_tones>>input.relay.up_count))
                throw std::invalid_argument("virtual radio mode or modulation is invalid");
            clamp_finite(input.radio.antenna_gain_dbi,-12.,40.,"virtual antenna gain is invalid");
            clamp_finite(input.radio.indoor_loss_db,0.,23.,"virtual indoor loss is invalid");
            clamp_finite(input.radio.downlink_loss_db,100.,200.,"virtual downlink loss is invalid");
            if (input.radio.noise_db != 0 && input.radio.noise_db != 3 &&
                input.radio.noise_db != 6 && input.radio.noise_db != 10 &&
                input.radio.noise_db != 20 && input.radio.noise_db != 30 &&
                input.radio.noise_db != -3 && input.radio.noise_db != -10 &&
                input.radio.noise_db != -30 && input.radio.noise_db != -60)
                throw std::invalid_argument("virtual noise setting is invalid");
        }
        std::erase_if(tx_state, [&](const auto& item) {return !ids.contains(item.first);});
        std::erase_if(links, [&](const auto& item) {
            return !ids.contains(static_cast<std::uint32_t>(item.first >> 32)) ||
                   !ids.contains(static_cast<std::uint32_t>(item.first));
        });
        std::erase_if(receivers, [&](const auto& item) {return !ids.contains(item.first);});
        std::array<std::array<Complex, block_size>, max_stations> analytic_complex{};
        std::array<double, max_stations> tx_rms{};
        for (std::size_t i = 0; i < stations.size(); ++i) {
            const auto& transmitter = stations[i];
            auto& history = tx_state[transmitter.id];
            auto& block = analytic_complex[i];
            double energy = 0;
            for (std::size_t n = 0; n < block_size; ++n) {
                block[n] = history.render(std::isfinite(transmitter.samples[n]) ?
                                          transmitter.samples[n] : 0.,
                                          transmitter.radio.tx_mode,
                                          transmitter.transmitting != 0);
                energy += std::norm(block[n]);
            }
            tx_rms[i] = std::sqrt(energy / (2. * block_size));
        }
        sonate.advance(stations,utc,satellites);
        iss.advance(stations,utc,satellites);
        update_windows(stations,utc);
        for (std::size_t r = 0; r < stations.size(); ++r) {
            const auto& receiver = stations[r];
            auto& out = outputs[r];
            if (!receiver.listening || receiver.transmitting) {
                out = {};
                receivers.erase(receiver.id);
                for (auto& [pair, link] : links)
                    if (static_cast<std::uint32_t>(pair) == receiver.id)
                        link.clear_samples();
                continue;
            }
            const bool nonlinear = receiver.radio.rx_mode == Mode::am ||
                                   receiver.radio.rx_mode == Mode::fm;
            std::array<std::complex<float>, block_size> rf{};
            const float replay_rms = nonlinear ? replay.render(receiver, utc, out, rf) :
                                                 replay.render(receiver, utc, out);
            const auto replay_source=out.source;
            if (!nonlinear && receiver.radio.norad && !receiver.radio.tunnel_norad &&
                (out.source == Source::quiet || out.source == Source::noise) &&
                satellites.listen(receiver.radio, utc, out.samples, receiver.id))
                out.source = Source::generated;
            for (std::size_t n = 0; n < block_size; ++n)
                if (!std::isfinite(out.samples[n])) out.samples[n] = 0;

            const auto ray=(receiver.radio.tunnel_norad==59112?sonate:iss).downlink(receiver.radio,utc);
            auto* window=receiver.radio.norad&&!receiver.radio.tunnel_norad?
                analog_window(receiver.radio.norad):nullptr;
            double signal_energy=0;
            for (std::size_t t = 0; t < stations.size(); ++t) {
                const auto& transmitter = stations[t];
                if (transmitter.id == receiver.id) continue;
                // Nearby ground transmitters can swamp a spacecraft return.
                // Use the ordinary RF mixer during overlap, never turn an
                // unrelayed Tunnel uplink into a substitute downlink.
                const bool packet_link=receiver.radio.tunnel_norad||transmitter.radio.tunnel_norad;
                const auto link_id = key(transmitter.id, receiver.id);
                auto prior_link = links.find(link_id);
                if(packet_link&&!ray) {
                    if(prior_link!=links.end()&&prior_link->second.tail)prior_link->second.clear_samples();
                    continue;
                }
                const bool draining = !transmitter.transmitting &&
                    prior_link != links.end() && prior_link->second.tail > 0;
                if (!transmitter.transmitting && !draining) continue;
                bool tx_lower = lsb(transmitter.radio.tx_mode);
                double delta = transmitter.radio.tx_hz - receiver.radio.rx_hz;
                double block_gain = 1, block_phase = 0;
                bool invert = false;
                bool satellite_path = false;
                bool path_live = !draining;
                double delay_seconds = light_delay(transmitter.radio, receiver.radio);
                auto& link = links[link_id];
                if (link.spread_index == std::numeric_limits<std::uint32_t>::max() ||
                    (!link.tail && link.spread_index != receiver.radio.spread))
                    link.configure_spread(receiver.radio.spread, link_id, spread_seed);
                // A new terrestrial transmission can use a newly accepted
                // budget. Never follow changing estimates within a burst or
                // recalibrate at every key during a fading satellite pass.
                if (!link.tail && !receiver.radio.norad && !transmitter.radio.norad &&
                    (link.calibrated_margin_db != receiver.radio.margin_db ||
                     link.calibrated_requirement != receiver.radio.required_cn0_db))
                    link.margin_calibrated = false;
                if (draining) {
                    delta = link.last_delta;
                    block_gain = link.last_path_gain;
                    delay_seconds = link.last_delay_seconds;
                    invert = link.last_inverted;
                    satellite_path = link.last_satellite_path;
                } else if (packet_link) {
                    block_gain=packet_interference_gain(transmitter.radio,receiver.radio,delay_seconds);
                } else if (transmitter.radio.norad || receiver.radio.norad) {
                    if (!transmitter.radio.norad ||
                        transmitter.radio.norad != receiver.radio.norad) continue;
                    const auto path = satellites.path(transmitter.radio, receiver.radio, utc);
                    satellite_path = true;
                    if (path) {
                        delta = path->carrier_hz - receiver.radio.rx_hz;
                        block_gain = path->gain;
                        block_phase = path->phase_rad;
                        invert = path->inverted;
                        delay_seconds = path->delay_s;
                        link.last_delta = delta;
                        link.last_path_gain = block_gain;
                        link.last_delay_seconds = delay_seconds;
                        link.last_inverted = invert;
                        link.last_clipped_band = path->clipped_band;
                        link.had_satellite_path = true;
                        link.last_satellite_path = true;
                    } else if (link.had_satellite_path && link.tail) {
                        path_live = false;
                        delta = link.last_delta;
                        block_gain = link.last_path_gain;
                        invert = link.last_inverted;
                    } else {
                        link.had_satellite_path = false;
                        link.margin_calibrated = false;
                        continue;
                    }
                    if (invert) tx_lower = !tx_lower;
                } else if (practice::ordinary(transmitter.radio,receiver.radio)) {
                    block_gain=practice::hf_gain(transmitter,receiver,utc);
                }
                // The supported real audio interface represents a single
                // Nyquist interval around the station carrier.
                if (std::abs(delta) > sample_rate / 2.0) {
                    link.clear_samples();
                    continue;
                }
                if (path_live) {
                    if (!satellite_path) {
                        link.last_delta = delta;
                        link.last_path_gain = block_gain;
                        link.last_delay_seconds = delay_seconds;
                        link.last_inverted = invert;
                        link.last_clipped_band.reset();
                        link.last_satellite_path = false;
                    }
                    link.configure(delay_seconds, block_gain, block_phase);
                }
                double channel_gain = link.gain;
                if (!packet_link && !satellite_path)
                    channel_gain *= std::sqrt(transmitter.radio.power_w / 10.);
                // The practice path already includes its nominal drive
                // and propagation. Never reuse a previous receiver's
                // sensitivity trim, nor recalibrate a draining tail.
                if (!draining && receiver.radio.practice!=Practice::off) {
                    link.calibrated_margin_gain=1.;
                    link.margin_calibrated=false;
                } else if (!draining && !packet_link && block_gain > 0)
                    (void)link.calibrate_margin(transmitter.radio, receiver.radio, utc,
                        tx_rms[t], replay_rms, channel_gain);
                if (transmitter.transmitting && path_live && block_gain > 0)
                    link.tail = std::min(delay_capacity, static_cast<std::size_t>(
                        std::ceil(link.delay_samples + (satellite_path ? 0 : link.spread_delay_samples) +
                                  band_taps + analytic_taps)));
                const bool filter_link = !nonlinear || link.last_clipped_band.has_value();
                if (filter_link) link.band.configure(receiver.radio, link.last_clipped_band);
                else if (link.band.filter_bandwidth) link.band = {};
                const double path_gain = packet_link?channel_gain:channel_gain*link.calibrated_margin_gain;
                const bool measure=window&&satellite_path&&transmitter.radio.norad==receiver.radio.norad;
                for (std::size_t n = 0; n < block_size; ++n) {
                    Complex signal = path_live && block_gain > 0 ?
                        analytic_complex[t][n] : Complex{};
                    if (tx_lower != lsb(transmitter.radio.tx_mode)) signal = std::conj(signal);
                    signal = link.delayed(signal);
                    if(!satellite_path&&link.spread_direct_ray)
                        signal = link.spread(signal, utc + static_cast<double>(n) / sample_rate);
                    const double dphi = tau * delta / sample_rate;
                    link.carrier_phase = std::remainder(link.carrier_phase + dphi, tau);
                    signal *= std::polar(path_gain, link.carrier_phase + link.phase_offset);
                    if (filter_link) signal = link.band.filter_sample(signal);
                    if(measure)signal_energy+=std::norm(signal);
                    if (nonlinear) {
                        // FM capture and AM beating depend on the vector sum
                        // at the antenna, before a single receiver detector.
                        rf[n] += static_cast<std::complex<float>>(signal);
                    } else {
                        if (if_mode(receiver.radio.rx_mode)) {
                            link.if_phase = std::remainder(link.if_phase + tau * 12000. / sample_rate, tau);
                            signal *= std::polar(1., link.if_phase);
                        }
                        out.samples[n] += static_cast<float>(signal.real());
                    }
                    if ((!transmitter.transmitting || !path_live || block_gain == 0) &&
                        link.tail) --link.tail;
                }
            }
            auto& front_end = receivers[receiver.id];
            double relay_energy=0;
            const bool measure_packet=rf_window.active()&&receiver.radio.tunnel_norad==59112;
            const bool packet=ray&&front_end.packet(receiver.radio,*ray,utc,rf,out.samples,
                                                    measure_packet?&relay_energy:nullptr);
            const double ref = std::max(1e-9f, replay_rms);
            const double added = ref * std::pow(10., receiver.radio.noise_db / 20.);
            if(measure_packet)rf_window.observe(receiver,replay_source,ref,ray.has_value(),relay_energy,
                                                ray?ray->offset_hz:unmeasured);
            if(window)window->observe(receiver,replay_source,ref,
                signal_energy>0&&std::isfinite(signal_energy),signal_energy);
            if (nonlinear) {
                const bool recorded = out.source == Source::recording || out.source == Source::noise;
                front_end.detect(receiver.radio, rf, recorded, ref, added, out.samples);
            } else {
                front_end.dial = 0;
                for (auto& sample : out.samples)
                    sample += static_cast<float>(added * front_end.noise.real());
            }
            if(packet)out.source=Source::generated;
        }
    }
};

Scene::Scene(RelayTranslation translation) : impl_(std::make_unique<Impl>(translation)) {}
Scene::~Scene() = default;
Scene::Scene(Scene&&) noexcept = default;
Scene& Scene::operator=(Scene&&) noexcept = default;
void Scene::mix(std::span<const Input> stations, std::span<Output> receivers, double utc) {
    impl_->mix(stations, receivers, utc);
}
void Scene::idle(double utc) {
    impl_->update_windows({},utc);
}
} // namespace datapump::virtual_radio
