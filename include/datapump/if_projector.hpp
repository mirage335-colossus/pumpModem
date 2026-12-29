#pragma once

#include "datapump/if_slice.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>
#include <ranges>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

namespace datapump::audio {

// Extract ordinary USB or LSB audio from a real 48 ksample/s 12 kHz IF.
// Decimation six feeds the existing 8 kHz Legacy audio path. Decimation one
// preserves a 48 kHz audio clock for receivers with a wide input format.
// Both modes use the same phase-continuous channel filter and coordinates.
template<unsigned Decimation=6>
class IfProjector {
    static_assert(Decimation==1||Decimation==6);
    static constexpr unsigned input_rate=48000;
    static constexpr unsigned taps=481;
    static constexpr unsigned delay=taps/2;
    static constexpr unsigned max_slices=1+IfSlice::max_adjacent;

    struct Slice {
        int offset_hz=0;
        std::complex<double> oscillator{1,0};
        std::complex<double> step{1,0};
        std::complex<double> curvature{1,0};
        std::array<std::complex<float>,2*taps> history{};
        unsigned head=0;
        std::vector<float> output;
    };

    std::vector<Slice> slices_;
    std::array<std::complex<float>,taps> coefficients_{};
    std::size_t input_index_=0;
    double sample_rate_=input_rate;
    double shift_hz_=0,side_=1.;

    static std::complex<double> rotation(double radians) {
        return {std::cos(radians),std::sin(radians)};
    }

    void set_chirp(Slice& slice,double dial_offset_hz,double slope_hz_s) {
        const double frequency=side_*(12000.+dial_offset_hz+slice.offset_hz)-shift_hz_;
        const double omega=-2.*std::numbers::pi*frequency/sample_rate_;
        const double curve=-side_*2.*std::numbers::pi*slope_hz_s/(sample_rate_*sample_rate_);
        // dial_offset_hz is specified at the start of this call. The phase
        // oscillator carries all earlier samples across arbitrary block cuts.
        slice.step=rotation(omega+.5*curve);
        slice.curvature=rotation(curve);
    }

public:
    static constexpr unsigned delay_frames=delay;

    IfProjector(std::span<const int> offsets,double sample_ppm,double shift_hz,bool lsb=false)
        :sample_rate_(input_rate*(1.+sample_ppm*1e-6)),shift_hz_(shift_hz),side_(lsb?-1.:1.) {
        if(offsets.empty()||offsets.size()>max_slices||
           !std::isfinite(sample_ppm)||std::abs(sample_ppm)>5000.||
           !std::isfinite(shift_hz)||std::abs(shift_hz)>2000.)
            throw std::invalid_argument("Invalid IF projector configuration");
        for(std::size_t i=0;i<offsets.size();++i) {
            const int hz=offsets[i];
            if((i==0&&hz!=0)||(i&&(!hz||hz%IfSlice::probe_step!=0))||
               std::ranges::any_of(slices_,[&](const Slice& slice){return slice.offset_hz==hz;}))
                throw std::invalid_argument("IF slices must start at zero and use unique 1.5 kHz steps");
            Slice slice;
            slice.offset_hz=hz;
            slices_.push_back(std::move(slice));
        }

        // Analytic USB channel, nominally [0, 4000] Hz. A complex low-pass
        // shifted to 2000 Hz rejects the mirrored sideband before real audio.
        constexpr double cutoff=2000.,center=2000.;
        double sum=0;
        for(unsigned i=0;i<taps;++i) {
            const double k=double(i)-delay;
            const double ideal=k==0?2.*cutoff/input_rate:
                std::sin(2.*std::numbers::pi*cutoff*k/input_rate)/(std::numbers::pi*k);
            const double a=2.*std::numbers::pi*i/(taps-1);
            const double window=.35875-.48829*std::cos(a)+.14128*std::cos(2*a)-.01168*std::cos(3*a);
            const double scale=ideal*window;
            coefficients_[i]=std::complex<float>(float(scale*std::cos(2.*std::numbers::pi*center*k/input_rate)),
                                                   float(scale*std::sin(2.*std::numbers::pi*center*k/input_rate)));
            sum+=scale;
        }
        for(auto& coefficient:coefficients_)coefficient/=float(sum);
    }

    void process(std::span<const float> input,double dial_offset_hz,double slope_hz_s) {
        if(!std::isfinite(dial_offset_hz)||std::abs(dial_offset_hz)>48000.||
           !std::isfinite(slope_hz_s)||std::abs(slope_hz_s)>2000.)
            throw std::invalid_argument("Invalid IF projector tuning trajectory");
        const auto end=input_index_+input.size();
        const auto first=input_index_+(Decimation-input_index_%Decimation)%Decimation;
        const auto count=first<end?1+(end-1-first)/Decimation:0;
        for(auto& slice:slices_)slice.output.clear(),slice.output.reserve(count);
        for(auto& slice:slices_)set_chirp(slice,dial_offset_hz,slope_hz_s);

        std::size_t local_index=0;
        for(const float sample:input) {
            if(!std::isfinite(sample))throw std::invalid_argument("Non-finite IF sample");
            for(auto& slice:slices_) {
                const double center=12000.+dial_offset_hz+slice.offset_hz-side_*shift_hz_+
                    slope_hz_s*double(local_index)/sample_rate_;
                const bool representable=side_>0?center>=0.&&center+3850.<sample_rate_/2.:
                                                center>3850.&&center<sample_rate_/2.;
                const auto mixed=representable?std::complex<float>(float(sample*slice.oscillator.real()),
                                                                   float(sample*slice.oscillator.imag())):
                                                std::complex<float>{};
                slice.history[slice.head]=mixed;
                slice.history[slice.head+taps]=mixed;
                slice.head=(slice.head+1)%taps;
                if(input_index_%Decimation==0) {
                    float filtered=0;
                    for(unsigned i=0;i<taps;++i) {
                        const auto x=slice.history[slice.head+i];
                        const auto h=coefficients_[taps-1-i];
                        filtered+=x.real()*h.real()-x.imag()*h.imag();
                    }
                    slice.output.push_back(2.f*filtered);
                }
                slice.oscillator*=slice.step;
                slice.step*=slice.curvature;
                if((input_index_&4095)==4095) {
                    const double magnitude=std::abs(slice.oscillator);
                    if(magnitude>0)slice.oscillator/=magnitude;
                    const double step_magnitude=std::abs(slice.step);
                    if(step_magnitude>0)slice.step/=step_magnitude;
                }
            }
            ++input_index_;
            ++local_index;
        }
    }

    std::span<const float> audio(std::size_t index) const {
        if(index>=slices_.size())throw std::out_of_range("IF projector slice index");
        return slices_[index].output;
    }

    std::size_t workspace_bytes() const noexcept {
        std::size_t bytes=slices_.capacity()*sizeof(Slice);
        for(const auto& slice:slices_)bytes+=slice.output.capacity()*sizeof(float);
        return bytes;
    }
};

} // namespace datapump::audio
