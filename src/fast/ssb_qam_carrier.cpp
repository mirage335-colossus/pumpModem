#include "ssb_carrier.hpp"

#include "single_carrier_waveform.hpp"
#include "sync_keystream.hpp"
#include "../search_fft.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <complex>
#include <cstdint>
#include <limits>
#include <numbers>
#include <vector>

namespace datapump::fast::detail::ssb_carrier {
namespace {
using Complex = std::complex<float>;
namespace fft = modem::detail::search_fft;
constexpr double tau = 2. * std::numbers::pi;

struct Geometry {
    unsigned stride;
    double rate;
    std::size_t anchor, half_filter, aperture, lag, held;

    std::size_t horizon() const {
        return (anchor + held + aperture) * stride + half_filter;
    }
};

Geometry geometry(const Profile& p, unsigned input_rate, double bound_hz) {
    const auto edge = .5 * (1. + p.rolloff) * p.symbol_rate + bound_hz;
    unsigned stride = 1;
    // Keep the full shifted occupied band inside the mixer/decimator passband.
    while (double(input_rate) / (2 * stride) >= 4.2 * edge) stride *= 2;
    const auto rate = double(input_rate) / stride;
    const auto symbols_to_samples = rate / p.symbol_rate;
    const auto anchor = static_cast<std::size_t>(std::ceil(
        (single_carrier_pulse_radius(p) + 4.) * symbols_to_samples));
    // The compact 125-baud waveform needs more timing evidence over the
    // full SSB aperture under noise. Preserve disjoint fit and hold windows;
    // the Doppler bound still limits each coherent part.
    const auto minimum_symbols=p.channel==Channel::ssb&&p.symbol_rate==125.&&uses_compact_cabled_qam(p)?
        56.:28.;
    const auto aperture = static_cast<std::size_t>(std::ceil(std::max(.12 * rate, minimum_symbols * symbols_to_samples)));
    const auto lag = static_cast<std::size_t>(std::max(1., std::round(symbols_to_samples)));
    return {stride, rate, anchor, 8U * stride, aperture, lag, aperture + lag + 2};
}

std::vector<Complex> baseband(const Search& search, const Geometry& g, std::size_t first,
                              std::size_t count) {
    // The satellite IF path retains the physical IF center until after its
    // acknowledged dial/Doppler trajectory has been removed. Mix the Fast
    // waveform carrier from that real-IF coordinate into this same native
    // baseband. Ordinary audio retains the original carrier exactly.
    const auto carrier_hz=search.profile.carrier_hz+search.if_shift_hz;
    const auto omega = tau * carrier_hz / search.input_rate;
    const auto cutoff = .29 / g.stride;
    std::vector<Complex> taps(2 * g.half_filter + 1);
    for (std::size_t i = 0; i < taps.size(); ++i) {
        const auto n = double(i) - g.half_filter;
        const auto phase = std::numbers::pi * n / g.half_filter;
        const auto window = .42 + .5 * std::cos(phase) + .08 * std::cos(2 * phase);
        const auto lowpass = n == 0. ? 2 * cutoff : std::sin(tau * cutoff * n) / (std::numbers::pi * n);
        taps[i] = static_cast<float>(2. * window * lowpass) *
            std::polar(1.f, static_cast<float>(-omega * n));
    }

    std::vector<Complex> result(count);
    const auto step = std::polar(1., -omega * g.stride);
    auto carrier = std::polar(1., -omega * first);
    for (std::size_t j = 0; j < count; ++j) {
        if (j % 64 == 0 && search.stop.stop_requested()) return {};
        const auto from = first + j * g.stride - g.half_filter;
        const auto pcm = search.pcm.subspan(from, taps.size());
        // Keep the dot product on separate real and imaginary accumulators.
        float real = 0., imag = 0.;
        for (std::size_t i = 0; i < taps.size(); ++i) {
            real += pcm[i] * taps[i].real();
            imag += pcm[i] * taps[i].imag();
        }
        result[j] = Complex{real, imag} * static_cast<Complex>(carrier);
        carrier *= step;
    }
    return result;
}

std::vector<Complex> training(const Search& search, const Geometry& g, std::uint64_t epoch) {
    const auto& p = search.profile;
    const WaveformContext waveform(p, search.waveform, epoch);
    const SingleCarrierSchedule schedule(p);
    const auto radius = single_carrier_pulse_radius(p);
    const RrcPulseTable pulse(p.rolloff, radius);
    const auto interval = p.symbol_rate / g.rate;
    std::vector<Complex> reference(g.held + g.aperture);
    const auto last_symbol = static_cast<std::size_t>((g.anchor + reference.size() - 1) * interval);
    std::vector<Complex> symbols(last_symbol + 1);
    for (std::size_t i = 0; i < symbols.size(); ++i)
        symbols[i] = static_cast<Complex>(schedule.training_symbol(i, waveform));
    // The transmitter uses the same finite pulse, with its peak displaced by
    // its radius, and the same independently addressed opening symbols.
    for (std::size_t j = 0; j < reference.size(); ++j) {
        if (j % 64 == 0 && search.stop.stop_requested()) return {};
        const auto time = (g.anchor + j) * interval;
        const auto first = static_cast<std::size_t>(std::ceil(std::max(0., time - 2 * radius)));
        const auto last = static_cast<std::size_t>(time);
        for (auto i = first; i <= last; ++i)
            reference[j] += symbols[i] * static_cast<float>(pulse(time - i - radius));
    }
    return reference;
}

std::vector<Complex> differences(std::span<const Complex> signal, std::size_t lag) {
    std::vector<Complex> result(signal.size() - lag);
    for (std::size_t i = 0; i < result.size(); ++i)
        result[i] = signal[i + lag] * std::conj(signal[i]);
    return result;
}

double energy(std::span<const Complex> signal) {
    double result = 0.;
    for (auto value : signal) result += std::norm(value);
    return result;
}

struct Statistic {
    std::complex<double> total;
    double energy;
};

std::vector<Statistic> prefix(std::span<const Complex> signal) {
    std::vector<Statistic> result(signal.size() + 1);
    for (std::size_t i = 0; i < signal.size(); ++i)
        result[i + 1] = {result[i].total + std::complex<double>(signal[i]),
                         result[i].energy + std::norm(signal[i])};
    return result;
}

std::vector<std::size_t> time_peaks(std::span<Complex> reference_fft, std::span<const Complex> observed_fft,
                                   std::span<const Statistic> statistics, std::span<const Complex> reference,
                                   const Geometry& g, const fft::FloatPlan& plan, std::size_t candidates,
                                   std::stop_token stop) {
    const auto diffs = differences(reference.first(g.aperture + g.lag), g.lag);
    Complex mean{};
    for (auto d : diffs) mean += d;
    mean /= float(diffs.size());
    std::ranges::fill(reference_fft, Complex{});
    for (std::size_t i = 0; i < diffs.size(); ++i) reference_fft[i] = diffs[i] - mean;
    const auto reference_energy = energy(reference_fft.first(diffs.size()));
    fft::fft(reference_fft, false, plan, stop);
    for (std::size_t k = 0; k < reference_fft.size(); ++k)
        reference_fft[k] = observed_fft[k] * std::conj(reference_fft[k]);
    fft::fft_prefix(reference_fft, true, plan, candidates, stop);
    if (stop.stop_requested()) return {};

    struct Peak { double score; std::size_t time; };
    std::vector<Peak> ranked;
    for (std::size_t time = 0; time < candidates; ++time) {
        const auto& left = statistics[time];
        const auto& right = statistics[time + diffs.size()];
        const auto variance = right.energy - left.energy - std::norm(right.total - left.total) / diffs.size();
        if (!(variance > 1.e-22)) continue;
        const auto score = std::norm(reference_fft[time]) / (variance * reference_energy);
        if (score > .065) ranked.push_back({score, time});
    }
    std::ranges::sort(ranked, std::greater<>(), &Peak::score);
    std::vector<std::size_t> result;
    const auto separation = std::max<std::size_t>(1, g.lag / 2);
    for (const auto& peak : ranked) {
        if (std::ranges::any_of(result, [&](auto t) {
            return std::max(t, peak.time) - std::min(t, peak.time) < separation;
        })) continue;
        result.push_back(peak.time);
        if (result.size() == 6) break;
    }
    return result;
}

std::size_t coherence_pieces(const Search& search,const Geometry& g) {
    // The diffuse channel can rotate as well as fade within an aperture.
    // Use the tracked QAM phase allowance pi * B * T <= .9 per coherent
    // piece while retaining at least 28 distinct symbols for discrimination.
    const auto duration=g.aperture/g.rate;
    const auto doppler=search.assumptions.doppler_hz*search.assumptions.margin;
    const auto wanted=std::max(1.,std::ceil(std::numbers::pi*doppler*duration/.9));
    const auto supported=std::max(1.,std::floor(duration*search.profile.symbol_rate/28.));
    return static_cast<std::size_t>(std::min(wanted,supported));
}

double concentration(std::span<const Complex> despread,double hz,double rate,double norm,std::size_t pieces) {
    const auto step=std::polar(1.f,static_cast<float>(-tau*hz/rate));
    double projection=0.;
    for(std::size_t i=0;i<pieces;++i) {
        const auto first=i*despread.size()/pieces;
        const auto count=(i+1)*despread.size()/pieces-first;
        Complex phase{1.f,0.f},sum{};
        for(auto value:despread.subspan(first,count)) {
            sum+=phase*value;
            phase*=step;
        }
        projection+=std::norm(sum);
    }
    return projection/std::max(norm,1.e-25);
}

struct Estimate { double hz, score; };

std::optional<Estimate> estimate(const Search& search, const Geometry& g,
        std::span<const Complex> observed, std::span<const Complex> reference,
        std::span<Complex> fit, std::span<Complex> held, double fit_reference, double held_reference) {
    const auto pieces=coherence_pieces(search,g);
    const auto despread = [&](std::size_t start, std::span<Complex> output,double reference_energy) {
        const auto x = observed.subspan(start, output.size());
        const auto y = reference.subspan(start, output.size());
        for (std::size_t j = 0; j < output.size(); ++j) output[j] = x[j] * std::conj(y[j]);
        if(pieces==1)return reference_energy*energy(x);
        double norm=0.;
        for(std::size_t i=0;i<pieces;++i) {
            const auto first=i*output.size()/pieces;
            const auto count=(i+1)*output.size()/pieces-first;
            norm+=energy(x.subspan(first,count))*energy(y.subspan(first,count));
        }
        return norm;
    };
    const auto fit_norm=despread(0,fit,fit_reference);
    const auto held_norm=despread(g.held,held,held_reference);
    Estimate best{0., 0.};
    const auto check = [&](double frequency) {
        const auto score=concentration(fit,frequency,g.rate,fit_norm,pieces);
        if (score > best.score) best = {frequency, score};
    };
    double step;
    if(search.if_shift_hz>0.) {
        // At satellite offsets, search all frequencies of the despread
        // opening in one transform per coherent piece. Choose on fit only.
        // The independent word below is still required for confirmation.
        const auto size=std::bit_ceil(4*fit.size());
        const fft::FloatPlan plan(size,search.stop);
        std::vector<Complex> bins(size);
        step=g.rate/size;
        const auto limit=static_cast<int>(std::ceil(search.bound_hz/step));
        std::vector<double> power(2*limit+1);
        for(std::size_t part=0;part<pieces;++part) {
            if(search.stop.stop_requested())return {};
            const auto first=part*fit.size()/pieces,last=(part+1)*fit.size()/pieces;
            std::ranges::fill(bins,Complex{});
            std::ranges::copy(fit.subspan(first,last-first),bins.begin());
            fft::fft(bins,false,plan,search.stop);
            for(int k=-limit;k<=limit;++k)
                power[k+limit]+=std::norm(bins[k<0?size+k:k]);
        }
        const auto bin=std::ranges::max_element(power)-power.begin()-limit;
        check(std::clamp(bin*step,-search.bound_hz,search.bound_hz));
    } else {
        // Keep worst half-grid coherent loss below the loss at a quarter turn
        // across the fit. Refinement runs on the same fitting samples only.
        const auto slots = std::max(1U, static_cast<unsigned>(std::ceil(
            8 * search.bound_hz * fit.size() / g.rate)));
        step = 2 * search.bound_hz / slots;
        for (unsigned i = 0; i <= slots; ++i) {
            if (i % 32 == 0 && search.stop.stop_requested()) return {};
            check(-search.bound_hz + i * step);
        }
    }
    if (best.score < .24) return {};
    for (unsigned pass = 0; pass < 4; ++pass) {
        const auto center = best.hz;
        step /= 4;
        for (int i = -3; i <= 3; ++i)
            check(std::clamp(center + i * step, -search.bound_hz, search.bound_hz));
    }
    // The following word does not select the fit frequency or time. Its
    // independently addressed samples must support the same proposal.
    const auto confirmation=concentration(held,best.hz,g.rate,held_norm,pieces);
    if (confirmation < .20) return {};
    return Estimate{best.hz, std::min(best.score, confirmation)};
}

}

std::size_t qam_search_samples(const Profile& p, std::uint32_t input_rate) {
    // The unshifted case permits the largest decimation factor and filter
    // support. Reserve two factor grids for independently rounded apertures.
    const auto g = geometry(p, input_rate, 0.);
    return g.horizon() + 4 * g.stride;
}

static std::optional<Proposal> find_qam_band(const Search& search,
        std::span<std::vector<Complex>> cached={}) {
    const bool wide_if=search.if_shift_hz>0.;
    if (search.stop.stop_requested() || search.first_origin > search.last_origin ||
        search.last_origin - search.first_origin > search.input_rate ||
        !std::isfinite(search.bound_hz) || search.bound_hz < 0. ||
        (wide_if?search.bound_hz>6000.:search.bound_hz>500.) ||
        !std::isfinite(search.if_shift_hz)||search.if_shift_hz<0.||
        search.profile.carrier_hz+search.if_shift_hz>=.45*search.input_rate) return {};
    const auto g = geometry(search.profile, search.input_rate, search.bound_hz);
    if (search.last_origin > search.pcm.size() || g.horizon() > search.pcm.size() - search.last_origin) return {};
    const auto count = (search.last_origin - search.first_origin) / g.stride + 1;
    const auto first = search.first_origin + g.anchor * g.stride;
    if (first < g.half_filter) return {};
    const auto observed = baseband(search, g, first, count + g.held + g.aperture - 1);
    if (observed.empty() || energy(observed) < 1.e-18) return {};

    // At the correct alignment a common carrier shift is a constant rotation
    // of these lag products. One transform scores every allowed timing
    // origin before the short list is checked across the full frequency bound.
    const auto differential = differences(observed, g.lag);
    const auto statistics = prefix(differential);
    const auto transform_size = std::bit_ceil(differential.size() + g.aperture);
    const fft::FloatPlan plan(transform_size, search.stop);
    std::vector<Complex> transformed(differential.begin(), differential.end());
    transformed.resize(transform_size);
    fft::fft(transformed, false, plan, search.stop);
    std::vector<Complex> reference_fft(transform_size), fit(g.aperture), held(g.aperture);
    std::optional<Proposal> best;
    for (std::size_t i=0;i<search.epochs.size();++i) {
        if (search.stop.stop_requested()) return {};
        const auto epoch=search.epochs[i];
        // Satellite tiles have identical geometry and keyed references.
        std::vector<Complex> local;
        auto& reference=cached.empty()?local:cached[i];
        if(reference.empty())reference=training(search,g,epoch);
        if (reference.empty()) return {};
        const auto fit_ref = energy(std::span(reference).first(g.aperture));
        const auto held_ref = energy(std::span(reference).subspan(g.held));
        const auto times = time_peaks(reference_fft, transformed, statistics, reference, g, plan,
                                     count, search.stop);
        for (const auto time : times) {
            const auto input=std::span(observed).subspan(time,reference.size());
            const auto found=estimate(search,g,input,reference,fit,held,fit_ref,held_ref);
            if (found && (!best || found->score > best->score))
                best = Proposal{epoch, search.first_origin + time * g.stride, found->hz, found->score};
        }
    }
    return search.stop.stop_requested() ? std::nullopt : best;
}

std::optional<Proposal> find_qam(const Search& search) {
    if(search.if_shift_hz==0.)return find_qam_band(search);
    if(!(search.bound_hz>=0.&&search.bound_hz<=6000.)||
       search.if_shift_hz!=satellite_if_shift_hz||search.input_rate!=48000)return {};
    // Narrower windows keep out-of-channel power out of the differential
    // timing score and bound the FFT size even on slow compact profiles.
    // Cover the full interval without ranking tiles by received energy.
    const double half_width=search.profile.symbol_rate<500.?500.:1000.;
    const auto bands=std::max(1U,static_cast<unsigned>(std::ceil(search.bound_hz/half_width)));
    if(search.epochs.empty()||search.epochs.size()>3)return {};
    std::array<std::vector<Complex>,3> cached;
    Search band=search;
    band.bound_hz=search.bound_hz/bands;
    std::optional<Proposal> best;
    for(unsigned i=0;i<bands;++i) {
        if(search.stop.stop_requested())return {};
        const auto center=(2.*i+1.-bands)*band.bound_hz;
        band.if_shift_hz=search.if_shift_hz+center;
        auto found=find_qam_band(band,cached);
        if(found&&(!best||found->score>best->score)) {
            found->offset_hz+=center;
            best=found;
        }
    }
    return best;
}
}
