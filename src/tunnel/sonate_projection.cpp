#include "datapump/tunnel/sonate_projection.hpp"
#include "../search_fft.hpp"
#include "datapump/tunnel/symbols.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <complex>
#include <stdexcept>

namespace datapump::tunnel::sonate {
namespace {
using Complex = std::complex<float>;
namespace fft = datapump::modem::detail::search_fft;
constexpr std::size_t input_rate = 48000;
constexpr std::size_t minimum_input = 30720; // 640 ms
constexpr std::size_t maximum_input = 84000; // 1.75 s
constexpr double lower_carrier_hz = 350;
constexpr double upper_carrier_hz = 750;
constexpr double lower_sideband_hz = 500;
constexpr double upper_sideband_hz = 2800;
}

Projection project_usb(std::span<const float> input,bool include_nominal) {
    if (input.size() < minimum_input || input.size() > maximum_input ||
        std::ranges::any_of(input, [](float x) { return !std::isfinite(x); }))
        throw std::invalid_argument("SONATE-2 USB projection needs 0.64..1.75 seconds of finite 48 kHz audio");

    const auto fft_size = std::bit_ceil(input.size());
    const auto half = fft_size / 2;
    const auto side_size = fft_size / 4;
    const double step = double(input_rate) / fft_size;
    const auto lo_carrier = std::size_t(std::ceil(lower_carrier_hz / step));
    const auto hi_carrier = std::size_t(std::floor(upper_carrier_hz / step));
    const auto lo_sideband = std::size_t(std::ceil(lower_sideband_hz / step));
    const auto hi_sideband = std::size_t(std::floor(upper_sideband_hz / step));
    if (!fft_size || hi_carrier >= half || hi_carrier + hi_sideband >= half || hi_sideband >= side_size)
        throw std::invalid_argument("SONATE-2 USB projection frequencies exceed the FFT Nyquist bound");

    std::vector<Complex> bins(fft_size);
    std::transform(input.begin(), input.end(), bins.begin(), [](float x) { return Complex{x, 0}; });
    const fft::FloatPlan plan(fft_size);
    fft::fft(bins, false, plan);

    auto carrier = lo_carrier;
    float peak = std::norm(bins[carrier]);
    for (auto i = carrier + 1; i <= hi_carrier; ++i) {
        const auto power = std::norm(bins[i]);
        if (power > peak) {
            carrier = i;
            peak = power;
        }
    }

    std::vector<Complex> side(side_size);
    const fft::FloatPlan projection(side_size);
    const auto project=[&](std::size_t line,std::vector<float>& pcm) {
        std::fill(side.begin(),side.end(),Complex{});
        for(auto i=lo_sideband;i<=hi_sideband;++i)side[i]=bins[i+line];
        fft::fft(side,true,projection);
        pcm.resize(input.size()/4);
        for(std::size_t i=0;i<pcm.size();++i)pcm[i]=side[i].real();
    };
    Projection result;
    result.carrier_hz=carrier*step;
    project(carrier,result.pcm);
    if(include_nominal&&std::abs(result.carrier_hz-ssb_carrier_hz)>2.)
        project(std::size_t(std::llround(ssb_carrier_hz/step)),result.nominal);
    return result;
}

} // namespace datapump::tunnel::sonate
