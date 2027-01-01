#include "packet_carrier.hpp"

#include "../../search_fft.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>
#include <string>
#include <vector>

namespace datapump::gui::tunnel_ui {
namespace {
constexpr int rate = 48000;
constexpr std::size_t window_samples = rate / 2;
constexpr std::size_t hop_samples = rate / 4;
constexpr int hilbert_half = 31;
constexpr int hilbert_size = 2 * hilbert_half + 1;
constexpr double minimum_audio_hz = 200.;
constexpr double maximum_audio_hz = 3450.;
constexpr double minimum_modulation_span_hz = 350.;
constexpr double maximum_modulation_span_hz = 6500.;
constexpr std::size_t fft_size = 32768;
constexpr std::size_t projection_tap_count = 255;

const std::array<double, hilbert_size>& hilbert_taps() {
    static const auto taps = [] {
        std::array<double, hilbert_size> result{};
        for(int k = 0; k < hilbert_size; ++k) {
            const int lag = k - hilbert_half;
            if(lag % 2 != 0)
                result[static_cast<std::size_t>(k)] = 2. / (std::numbers::pi * lag) *
                    (.54 - .46 * std::cos(2. * std::numbers::pi * k / (hilbert_size - 1)));
        }
        return result;
    }();
    return taps;
}

const std::array<std::complex<double>, projection_tap_count>& projection_taps() {
    static const auto taps = [] {
        std::array<std::complex<double>, projection_tap_count> result{};
        // After mixing, the 550 Hz audio carrier and both Bell-202 tones
        // occupy the positive 200..3450 Hz band. Form that one-sided band
        // by shifting a low-pass prototype. A real band-pass prototype
        // shifted as-is would create another lobe on the opposite side,
        // including a notch at the first FSK tone.
        constexpr double cutoff_hz = 1625.;
        constexpr double center_hz = 1825.;
        double sum = 0.;
        for(std::size_t k = 0; k < result.size(); ++k) {
            const double lag = static_cast<double>(k) - (result.size() - 1) / 2.;
            const double ideal = std::abs(lag) < 1e-12 ? 2. * cutoff_hz / rate :
                std::sin(2. * std::numbers::pi * cutoff_hz * lag / rate) /
                    (std::numbers::pi * lag);
            const double window = .42 - .5 * std::cos(2. * std::numbers::pi * k /
                    (result.size() - 1)) + .08 * std::cos(4. * std::numbers::pi * k /
                    (result.size() - 1));
            const double value = ideal * window;
            const double angle = 2. * std::numbers::pi * center_hz * lag / rate;
            result[k] = {value * std::cos(angle), value * std::sin(angle)};
            sum += value;
        }
        for(auto& tap : result)tap /= sum;
        return result;
    }();
    return taps;
}

struct WindowMeasurement {
    double audio_hz = 0;
    double modulation_span_hz = 0;
    double signal_amplitude = 0;
    bool valid = false;
};

// On weak IF replies, broadband noise can dominate the instantaneous
// phase even when the carrier and its Bell 202 sidebands are resolved.
// Require the same tone on *both* sides of the line, each above its
// own neighboring bands. Only for echo feedback, never orbit learning.
bool paired_sidebands(std::span<const std::complex<float>> spectrum,std::size_t peak) {
    constexpr double step=double(rate)/fft_size;
    const auto ratio=[&](int tone) {
        const auto at=static_cast<int>(peak)+int(std::round(tone/step));
        // Echo peaks lie within 6..18 kHz. Even the outer comparison
        // bands remain strictly within the positive-frequency half.
        double inner=0.,outer=0.;
        constexpr int width=int(85./step);
        for(int k=-width;k<=width;++k) {
            inner+=std::norm(spectrum[at+k]);
            outer+=std::norm(spectrum[at+k-3*width])+std::norm(spectrum[at+k+3*width]);
        }
        return 2.*inner/std::max(1e-30,outer);
    };
    for(int tone:{1200,2200}) {
        const double lo=ratio(-tone),hi=ratio(tone);
        if(std::min(lo,hi)>=1.8&&lo*hi>=6.25)return true;
    }
    return false;
}

WindowMeasurement measure(std::span<const float> pcm, double expected_audio_hz,
                          bool if12, bool echo) {
    // Convert the real USB capture to an analytic signal. The fixed 63-tap
    // Hilbert transform is paired in the inner loop and its startup/endpoint
    // transients are excluded below. This path retains the physical carrier;
    // no baud clock, symbols or decoder frequency correction are involved.
    if(pcm.size() != window_samples)return {};
    constexpr std::size_t guard = rate / 40; // 25 ms filter and packet-edge guard
    // Bell 202 tone frequencies bias an instantaneous-frequency average when
    // the IC-7100 USB filter clips the lower FM sideband. Measure the narrow
    // residual carrier line directly in the untouched real capture instead.
    // The spectral search is centered on the geometric prediction plus actual
    // radio dial; a mild prior keeps a stronger unrelated line from winning.
    std::vector<std::complex<float>> spectrum(fft_size);
    for(std::size_t n = 0; n < pcm.size(); ++n) {
        const double window = .5 - .5 * std::cos(2. * std::numbers::pi * n / (pcm.size() - 1));
        spectrum[n] = std::complex<float>(static_cast<float>(pcm[n] * window), 0.f);
    }
    static const modem::detail::search_fft::FloatPlan plan(fft_size);
    modem::detail::search_fft::fft(spectrum, false, plan);
    const double bin_hz = static_cast<double>(rate) / fft_size;
    // A carrier just outside the field search can leave a very strong
    // in-band sideband. Inspect the guard region in this same FFT before
    // allowing a line to steer later receive dials. An out-of-range peak
    // vetoes feedback only; the raw field still goes to the decoder.
    const double lower_bound = echo ? 6000. : if12 ? 7500. : minimum_audio_hz;
    const double upper_bound = echo ? 18000. : if12 ? 16500. : maximum_audio_hz;
    const double search_half_width = echo ? 6000. : if12 ? 4000. : 700.;
    const double search_low = std::max(lower_bound, expected_audio_hz - search_half_width);
    const double search_high = std::min(upper_bound, expected_audio_hz + search_half_width);
    if(search_low >= search_high)return {};
    const auto lo = static_cast<std::size_t>(std::ceil(search_low / bin_hz));
    const auto hi = std::min<std::size_t>(fft_size / 2 - 1,
        static_cast<std::size_t>(std::floor(search_high / bin_hz)));
    std::size_t peak = lo;
    double best = -1;
    for(std::size_t k = lo; k <= hi; ++k) {
        const double hz = k * bin_hz;
        const double delta = hz - expected_audio_hz;
        const double power = std::norm(spectrum[k]);
        const double score = power / (1. + std::pow(delta / (if12 ? 6000. : 300.), 2));
        if(score > best) { best = score; peak = k; }
    }
    if(peak <= lo || peak >= hi)return {};
    // Reject broadband noise before the more expensive phase/modulation pass.
    // A real regenerated AFSK/FM carrier contributes a coherent narrow line;
    // white receiver noise does not. The local median excludes the carrier's
    // immediate Hann main lobe and is robust to isolated adjacent sidebands.
    std::vector<double> local_noise;
    for(int d = -70; d <= 70; ++d) {
        if(std::abs(d) <= 5)continue;
        const auto k = static_cast<std::ptrdiff_t>(peak) + d;
        if(k >= static_cast<std::ptrdiff_t>(lo) && k <= static_cast<std::ptrdiff_t>(hi))
            local_noise.push_back(std::norm(spectrum[static_cast<std::size_t>(k)]));
    }
    if(local_noise.size() < 40)return {};
    auto middle = local_noise.begin() + static_cast<std::ptrdiff_t>(local_noise.size()/2);
    std::nth_element(local_noise.begin(),middle,local_noise.end());
    const double noise_power = std::max(1e-30,*middle);
    const double carrier_power = std::norm(spectrum[peak]);
    const double contrast_db = 10*std::log10(std::max(1e-30,carrier_power/noise_power));
    if(!std::isfinite(contrast_db) || contrast_db < 14.)return {};

    // Sideband evidence is cheap relative to the FFT and only evaluated after
    // a coherent line has passed the SNR gate. The Hilbert instantaneous
    // frequency is used for a robust modulation-span test, not for RF center:
    // filter clipping can bias its mean at normal 2 kHz FM deviation.
    std::vector<double> amplitude;
    amplitude.reserve(window_samples - 2 * guard);
    std::vector<double> frequency;
    frequency.reserve(window_samples - 2 * guard);
    const auto& taps = hilbert_taps();
    double prior_i = 0, prior_q = 0;
    bool have_prior = false;
    for(std::size_t n = hilbert_size - 1; n < pcm.size(); ++n) {
        double q = 0;
        for(int k = 0; k < hilbert_size; k += 2)
            q += taps[static_cast<std::size_t>(k)] * pcm[n - static_cast<std::size_t>(k)];
        const double i = pcm[n - hilbert_half];
        const double mag = std::hypot(i, q);
        if(have_prior && n >= guard + hilbert_size && n + guard < pcm.size()) {
            const double cross_i = i * prior_i + q * prior_q;
            const double cross_q = q * prior_i - i * prior_q;
            frequency.push_back(std::atan2(cross_q, cross_i) * rate / (2. * std::numbers::pi));
            amplitude.push_back(mag);
        }
        prior_i = i;
        prior_q = q;
        have_prior = true;
    }
    if(frequency.size() < rate / 8 || frequency.size() != amplitude.size())return {};
    auto amps = amplitude;
    const auto quantile = [](std::vector<double>& values, double f) {
        const auto at = static_cast<std::size_t>(f * static_cast<double>(values.size() - 1));
        std::nth_element(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(at), values.end());
        return values[at];
    };
    const double amp95 = quantile(amps, .95);
    if(!std::isfinite(amp95) || amp95 < 1e-4)return {};
    const double gate = std::max(amp95 * .35, 2e-4);
    std::vector<double> supported;
    supported.reserve(frequency.size());
    for(std::size_t n = 0; n < frequency.size(); ++n)
        if(amplitude[n] >= gate && std::isfinite(frequency[n]) && std::abs(frequency[n]) < rate / 2.)
            supported.push_back(frequency[n]);
    if(supported.size() < rate / 10)return {};
    std::sort(supported.begin(), supported.end());
    const auto qindex = [&](double f) {
        return static_cast<std::size_t>(f * static_cast<double>(supported.size() - 1));
    };
    const double low = supported[qindex(.10)], high = supported[qindex(.90)];
    const double span = high - low;
    // Bell 202 packets are FM with substantial mark/space sidebands. A line,
    // ordinary carrier drift or a packet-free channel fails this numeric test.
    if(!std::isfinite(span) || span < minimum_modulation_span_hz ||
       (span > maximum_modulation_span_hz && !(echo&&paired_sidebands(spectrum,peak))))
        return {};
    const double p0 = std::log(std::max(1e-30, double(std::norm(spectrum[peak-1]))));
    const double p1 = std::log(std::max(1e-30, double(std::norm(spectrum[peak]))));
    const double p2 = std::log(std::max(1e-30, double(std::norm(spectrum[peak+1]))));
    const double curvature = p0 - 2*p1 + p2;
    const double fractional = std::abs(curvature) > 1e-9 ?
        std::clamp(.5 * (p0-p2) / curvature, -.5, .5) : 0.;
    double center = (static_cast<double>(peak) + fractional) * bin_hz;
    // A fast pass spreads the carrier over many bins during half a
    // second. The strongest bin can then belong to either side of the
    // midpoint. Measure the frequency on both sides independently using
    // shorter Hann windows. Neither measurement assumes the orbit slope.
    const auto power = [&](std::size_t k){return double(std::norm(spectrum[k]));};
    if (power(peak-4)+power(peak+4) > .12*carrier_power) {
        constexpr std::size_t nfft=8192, width=rate/6;
        constexpr double step=double(rate)/nfft;
        static const modem::detail::search_fft::FloatPlan short_plan(nfft);
        const auto estimate = [&](std::size_t start) -> std::optional<double> {
            spectrum.resize(nfft);
            std::fill(spectrum.begin()+width,spectrum.end(),std::complex<float>{});
            for(std::size_t n=0;n<width;++n) {
                const double w=.5-.5*std::cos(2.*std::numbers::pi*n/(width-1));
                spectrum[n]=static_cast<float>(pcm[start+n]*w);
            }
            modem::detail::search_fft::fft(spectrum,false,short_plan);
            const auto mid=static_cast<std::size_t>(std::round(center/step));
            auto k=mid;
            for(auto j=mid-10;j<=mid+10;++j)if(power(j)>power(k))k=j;
            if(k==mid-10||k==mid+10||power(k)<.01*carrier_power)return {};
            // Centroid over the central lobe, ignoring the noisy wings.
            double sum=0.,moment=0.;
            for(auto j=k-3;j<=k+3;++j) {
                const double weight=std::max(0.,power(j)-noise_power/3.);
                sum+=weight;
                moment+=weight*j;
            }
            if(!(sum>0.))return {};
            return step*moment/sum;
        };
        const auto left=estimate(0),right=estimate(window_samples-width);
        if(!left||!right||std::abs(*left-*right)>88.)return {};
        center=.5*(*left+*right);
    }
    if(!std::isfinite(center) || center < lower_bound || center > upper_bound)return {};
    return {center, span, amp95, true};
}

bool valid_input(double utc, double dial, std::span<const float> pcm) {
    return std::isfinite(utc) && utc >= 0 && utc < 253402300800. &&
        std::isfinite(dial) && dial >= 1.e6 && dial <= 1.e11 &&
        !pcm.empty() && pcm.size() <= 5 * static_cast<std::size_t>(rate) &&
        std::ranges::none_of(pcm, [](float x) { return !std::isfinite(x) || std::abs(x) > 16.f; });
}
} // namespace

struct PacketCarrier::Impl {
    tunnel::Mission* mission = nullptr;
    std::string relay_id;
    double dial_hz = 0;
    bool if12 = false;
    bool inverted = false;
    PacketCarrierPurpose purpose = PacketCarrierPurpose::learn_orbit;
    std::uint64_t receiver = 0;
    tunnel::Site site{};
    satellite::GeneralPerturbations parent{};
    std::optional<double> next_utc;
    double buffer_utc = 0;
    std::vector<float> pcm;
    std::optional<PacketCarrierMeasurement> last,edge;

    void clear() {
        mission = nullptr;
        relay_id.clear();
        dial_hz = 0;
        if12 = false;
        inverted = false;
        purpose = PacketCarrierPurpose::learn_orbit;
        next_utc.reset();
        buffer_utc = 0;
        pcm.clear();
        last.reset();
        edge.reset();
    }

    void analyze(tunnel::Mission& m, const tunnel::Relay& relay, double dial,
                 double window_utc, std::span<const float> window) {
        const auto orbit = m.search_orbit(relay.norad, window_utc + .25);
        const auto look = orbit ? satellite::adjusted_position(*orbit, window_utc + .25,
            m.station(), m.correction(relay.norad, window_utc + .25).value_or(satellite::Adjustment{}))
            : std::nullopt;
        if(!look)return;
        const double predicted_rf = relay.downlink_hz * (1. - look->range_rate_km_s / 299792.458)
                                    + m.search_bias(relay.id, window_utc + .25);
        const double predicted_offset = predicted_rf - dial;
        // With stale elements a narrow USB radio may already be tuned to a
        // displaced tile, placing the observed carrier at the established
        // 550 Hz sideband location even though the old orbit prediction lies
        // outside USB audio. Preserve ordinary prediction-centered tracking;
        // only use the fixed local prior when it cannot lie in the passband.
        const bool usb_tile_prior = !if12 &&
            (predicted_offset < minimum_audio_hz || predicted_offset > maximum_audio_hz ||
             (std::abs(predicted_offset-550.)>700. &&
              (!m.reference_current(relay.norad,window_utc,window_utc+.5)||orbit->disagreement_km_day()>0.)));
        const double expected_audio = if12 && purpose==PacketCarrierPurpose::echo ? 12000. :
            if12 ? 12000. + (inverted ? -predicted_offset : predicted_offset)
            : usb_tile_prior ? 550. : predicted_offset;
        const auto observation = measure(window,expected_audio,if12,purpose==PacketCarrierPurpose::echo);
        if(!observation.valid)return;
        const double center_utc = window_utc + .25;
        const double measured_offset = if12 ? observation.audio_hz - 12000. : observation.audio_hz;
        const double rf = dial + (inverted ? -measured_offset : measured_offset);
        if(!std::isfinite(rf) || rf <= 0)return;
        const PacketCarrierMeasurement point{center_utc, rf, measured_offset,
                                             observation.modulation_span_hz};
        if(purpose==PacketCarrierPurpose::echo&&std::abs(measured_offset)>4000.) {
            // A qualified guard peak contradicts an older in-band estimate
            // from this burst. Ordinary trailing noise has no such veto.
            last.reset();
            edge=point;
            return;
        }
        edge.reset();
        last=point;
        // Relay ID, measured absolute RF, physical audio center and timestamp
        // are the only passed values. No AX.25 or message state exists here.
        if(purpose==PacketCarrierPurpose::learn_orbit)
            m.observe({relay.id, center_utc, rf, observation.audio_hz, {}});
    }
};

PacketCarrier::PacketCarrier() : impl_(std::make_unique<Impl>()) {}
PacketCarrier::~PacketCarrier() = default;

void PacketCarrier::reset() { impl_->clear(); }

std::optional<PacketCarrierMeasurement> PacketCarrier::last_measurement() const {
    return impl_->last;
}
std::optional<PacketCarrierMeasurement> PacketCarrier::echo_edge() const {
    return impl_->edge;
}

struct IfAudioProjector::Impl {
    std::array<std::complex<float>, projection_tap_count> history{};
    std::size_t cursor = 0;
    double phase = 0.;
    bool inverted = false;

    void clear() {
        history.fill({});
        cursor = 0;
        phase = 0.;
        inverted = false;
    }
};

IfAudioProjector::IfAudioProjector() : impl_(std::make_unique<Impl>()) {}
IfAudioProjector::~IfAudioProjector() = default;
void IfAudioProjector::reset() { impl_->clear(); }

std::vector<float> IfAudioProjector::process(std::span<const float> if_pcm,
                                              bool discontinuity, bool inverted,
                                              double offset_hz) {
    auto& state = *impl_;
    if(discontinuity || state.inverted != inverted)state.clear();
    state.inverted = inverted;
    if(if_pcm.empty() || if_pcm.size() > 5 * static_cast<std::size_t>(rate) ||
       !std::isfinite(offset_hz) || std::abs(offset_hz) > 4000. ||
       std::ranges::any_of(if_pcm, [](float x) {return !std::isfinite(x) || std::abs(x) > 16.f;})) {
        state.clear();
        return {};
    }
    // Map the IF center to Tunnel's established 550 Hz USB-D carrier. For an
    // inverted IF, use the opposite-side LO and conjugate so RF above dial
    // still appears above the 550 Hz audio carrier.
    // The offset is measured RF minus the captured dial frequency.
    const double mixer_hz = inverted ? 12000. + 550. - offset_hz
                                     : 12000. - 550. + offset_hz;
    const double step = -2. * std::numbers::pi * mixer_hz / rate;
    const auto& taps = projection_taps();
    std::vector<float> output(if_pcm.size());
    for(std::size_t n = 0; n < if_pcm.size(); ++n) {
        const auto oscillator = std::polar(1.f, static_cast<float>(state.phase));
        std::complex<float> mixed = if_pcm[n] * oscillator;
        if(inverted)mixed = std::conj(mixed);
        state.history[state.cursor] = mixed;
        std::complex<double> filtered{};
        auto index = state.cursor;
        for(std::size_t k = 0; k < taps.size(); ++k) {
            filtered += taps[k] * std::complex<double>(state.history[index]);
            index = index == 0 ? state.history.size() - 1 : index - 1;
        }
        output[n] = static_cast<float>(2. * filtered.real());
        state.cursor = (state.cursor + 1) % state.history.size();
        state.phase = std::remainder(state.phase + step, 2. * std::numbers::pi);
    }
    return output;
}

void PacketCarrier::consume(tunnel::Mission& mission, const tunnel::Relay& relay,
                            double first_utc, double dial_hz, std::span<const float> pcm,
                            bool discontinuity) {
    auto& s = *impl_;
    if(discontinuity) s.clear();
    if(!valid_input(first_utc, dial_hz, pcm)) {
        s.clear();
        return;
    }
    const auto published = mission.orbit(relay.norad);
    if (!published || !mission.receiver() || relay.format != tunnel::RelayFormat::ax25_afsk1200_fm) {
        s.clear();
        return;
    }
    if(s.mission != &mission || s.relay_id != relay.id || s.dial_hz != dial_hz || s.if12 ||
       s.site != mission.station() || s.receiver != mission.receiver() || s.parent != published->gp()) {
        s.clear();
        s.mission = &mission;
        s.site = mission.station();
        s.receiver = mission.receiver();
        s.parent = published->gp();
        s.relay_id = std::string(relay.id);
        s.dial_hz = dial_hz;
        s.if12 = false;
        s.inverted = false;
    }
    if(s.next_utc) {
        const double delta = first_utc - *s.next_utc;
        if(delta < -.001)return; // stale/replayed capture
        if(std::abs(delta) > .001) {
            s.pcm.clear();
            s.next_utc.reset();
        }
    }
    if(s.pcm.empty())s.buffer_utc = first_utc;
    s.next_utc = first_utc + static_cast<double>(pcm.size()) / rate;

    // Process in bounded half-second frames with quarter-second overlap. Do
    // not retain arbitrarily long history, even if the caller gives 5 seconds.
    std::size_t at = 0;
    while(at < pcm.size()) {
        const auto need = window_samples - std::min(window_samples, s.pcm.size());
        const auto count = std::min(need ? need : hop_samples, pcm.size() - at);
        s.pcm.insert(s.pcm.end(), pcm.begin() + static_cast<std::ptrdiff_t>(at),
                     pcm.begin() + static_cast<std::ptrdiff_t>(at + count));
        at += count;
        if(s.pcm.size() < window_samples)continue;
        s.analyze(mission, relay, dial_hz, s.buffer_utc, s.pcm);
        s.pcm.erase(s.pcm.begin(), s.pcm.begin() + static_cast<std::ptrdiff_t>(hop_samples));
        s.buffer_utc += static_cast<double>(hop_samples) / rate;
    }
}

void PacketCarrier::consume_if(tunnel::Mission& mission, const tunnel::Relay& relay,
                               double first_utc, double dial_hz, std::span<const float> pcm,
                               bool discontinuity, bool inverted, PacketCarrierPurpose purpose) {
    auto& s = *impl_;
    if(discontinuity) s.clear();
    if(!valid_input(first_utc, dial_hz, pcm)) {
        s.clear();
        return;
    }
    const auto published = mission.orbit(relay.norad);
    if (!published || !mission.receiver() || relay.format != tunnel::RelayFormat::ax25_afsk1200_fm) {
        s.clear();
        return;
    }
    if(s.mission != &mission || s.relay_id != relay.id || s.dial_hz != dial_hz || !s.if12 ||
       s.inverted != inverted || s.purpose != purpose || s.site != mission.station() || s.receiver != mission.receiver() ||
       s.parent != published->gp()) {
        s.clear();
        s.mission = &mission;
        s.site = mission.station();
        s.receiver = mission.receiver();
        s.parent = published->gp();
        s.relay_id = std::string(relay.id);
        s.dial_hz = dial_hz;
        s.if12 = true;
        s.inverted = inverted;
        s.purpose = purpose;
    }
    if(s.next_utc) {
        const double delta = first_utc - *s.next_utc;
        if(delta < -.001)return;
        if(std::abs(delta) > .001) {
            s.pcm.clear();
            s.next_utc.reset();
        }
    }
    if(s.pcm.empty())s.buffer_utc = first_utc;
    s.next_utc = first_utc + static_cast<double>(pcm.size()) / rate;
    std::size_t at = 0;
    while(at < pcm.size()) {
        const auto need = window_samples - std::min(window_samples, s.pcm.size());
        const auto count = std::min(need ? need : hop_samples, pcm.size() - at);
        s.pcm.insert(s.pcm.end(), pcm.begin() + static_cast<std::ptrdiff_t>(at),
                     pcm.begin() + static_cast<std::ptrdiff_t>(at + count));
        at += count;
        if(s.pcm.size() < window_samples)continue;
        s.analyze(mission, relay, dial_hz, s.buffer_utc, s.pcm);
        s.pcm.erase(s.pcm.begin(), s.pcm.begin() + static_cast<std::ptrdiff_t>(hop_samples));
        s.buffer_utc += static_cast<double>(hop_samples) / rate;
    }
}

} // namespace datapump::gui::tunnel_ui
