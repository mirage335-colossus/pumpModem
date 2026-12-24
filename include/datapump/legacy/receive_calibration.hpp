#pragma once
#include "datapump/resampler.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <chrono>
#include <optional>
#include <complex>
#include <cstdint>
#include <memory>
#include <numbers>
#include <span>
#include <stdexcept>
#include <vector>

namespace datapump::legacy {
// Receive-only logical 8 kHz PCM calibration. Positive ppm consumes input
// faster, positive shift raises audio frequencies. Neither controls the radio.
class ReceiveCalibration {
public:
    static constexpr double max_ppm=200, max_shift_hz=2000;
    static constexpr unsigned delay_samples=64;
    static void validate(double ppm,double shift) {
        if(!std::isfinite(ppm)||std::abs(ppm)>max_ppm||
           !std::isfinite(shift)||std::abs(shift)>max_shift_hz)
            throw std::invalid_argument("Invalid Legacy receive calibration");
    }
    ReceiveCalibration(double ppm=0,double shift=0):ppm_(ppm),shift_(shift) {
        validate(ppm,shift);
        if(ppm!=0) {
            resampler_=std::make_unique<audio::Resampler>(8000,8000,true,audio::ResamplingBand::wide_audio);
            resampler_->initialize_timing(0,ppm*1e-6);
        }
        if(shift!=0) {
            // Windowed analytic bandpass. Restrict the input to frequencies
            // whose translated positive-frequency image remains in (0, Nyquist).
            // Finite transition bands are not a perfect brick-wall filter.
            const double lo=std::max(0.,-shift),hi=std::min(4000.,4000.-shift);
            const double width=(hi-lo)/8000.,center=(hi+lo)/16000.;
            for(unsigned k=0;k<taps;++k) {
                const int n=int(k)-int(delay_samples);
                const double w=.42-.5*std::cos(2*std::numbers::pi*k/(taps-1))
                                      +.08*std::cos(4*std::numbers::pi*k/(taps-1));
                const double a=n==0?width:std::sin(std::numbers::pi*width*n)/(std::numbers::pi*n);
                kernel_[k]=2*w*a*std::polar(1.,2*std::numbers::pi*center*n);
            }
        }
    }
    bool active() const noexcept {return ppm_!=0||shift_!=0;}
    unsigned delay() const noexcept {return shift_!=0?delay_samples:0;}
    double source_step() const noexcept {return 1+ppm_*1e-6;}
    // Recreate at a discontinuity. No filter history or oscillator phase is
    // carried across missing samples.
    std::vector<float> process(std::span<const float> input) {
        std::vector<float> result;
        if(!resampler_) result.assign(input.begin(),input.end());
        else {
            std::array<float,1024> out{};
            while(!input.empty()) {
                const auto p=resampler_->process(input,out);
                result.insert(result.end(),out.begin(),out.begin()+p.produced);
                input=input.subspan(p.consumed);
                if(!p.consumed&&!p.produced)throw std::runtime_error("Legacy calibration resampler stalled");
            }
        }
        if(shift_==0)return result;
        const double step=2*std::numbers::pi*shift_/8000.;
        for(auto& x:result) {
            history_[head_]=x;
            std::complex<double> z{};
            unsigned pos=head_;
            for(unsigned k=0;k<taps;++k) {
                z+=kernel_[k]*history_[pos];
                pos=pos?pos-1:taps-1;
            }
            head_=(head_+1)%taps;
            x=static_cast<float>(z.real()*std::cos(phase_)-z.imag()*std::sin(phase_));
            phase_=std::remainder(phase_+step,2*std::numbers::pi);
        }
        return result;
    }
private:
    static constexpr unsigned taps=2*delay_samples+1;
    double ppm_,shift_,phase_=0;
    unsigned head_=0;
    std::unique_ptr<audio::Resampler> resampler_;
    std::array<double,taps> history_{};
    std::array<std::complex<double>,taps> kernel_{};
};
// Maps the calibrated output calendar to physical capture time. Input anchors
// date the first uncorrected sample; output runs at the nominal physical rate.
// The resampler's source coordinate and the output calendar are distinct.
class ReceiveCalibrationCalendar {
public:
    using Clock=std::chrono::steady_clock;
    explicit ReceiveCalibrationCalendar(double ppm):input_rate_(8000*(1+ppm*1e-6)) {
        ReceiveCalibration::validate(ppm,0);
    }
    void reset() noexcept {origin_.reset();input_count_=output_count_=0;}
    // Call once for every input block, including blocks yielding no output.
    // An absent anchor holds the previous mapping. Before the first anchor,
    // callback arrival provides the best available end-time estimate.
    void input(std::optional<Clock::time_point> first,std::size_t count,Clock::time_point arrival) {
        if(first || !origin_) {
            const auto start=first.value_or(arrival-duration(double(count)/input_rate_));
            origin_=start-duration(double(input_count_)/input_rate_);
        }
        input_count_+=count;
    }
    Clock::time_point output(std::size_t count,unsigned delay) {
        if(!origin_)throw std::logic_error("Receive calendar has no input");
        output_count_+=count;
        return *origin_+duration((double(output_count_)-delay)/8000.);
    }
private:
    static Clock::duration duration(double seconds) {
        return std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(seconds));
    }
    double input_rate_;
    std::optional<Clock::time_point> origin_;
    std::uint64_t input_count_=0,output_count_=0;
};

}
