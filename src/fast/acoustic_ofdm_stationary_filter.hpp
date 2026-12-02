#pragma once

#include "search_fft.hpp"
#include <array>
#include <complex>
#include <numbers>
#include <optional>
#include <numeric>

namespace datapump::fast::acoustic_ofdm {

// Bounded stationary response estimate for the same continuous transmitted
// tiles. Only independently addressed training and pre-signal noise enter
// fit(); held verification, DATA and terminal remain receiver work.
class StaticRoomConditioner {
public:
    static constexpr std::size_t fft_size = 4096;
    static constexpr std::size_t output_samples = fft_size / 2;
    static constexpr std::size_t halo = (fft_size-output_samples)/2;
    static constexpr std::size_t path_support = 288;
    static constexpr std::size_t analysis_samples = fft_size/2;
    static constexpr std::size_t minimum_training_samples = 6*analysis_samples;
    static constexpr std::size_t maximum_training_samples = 32*analysis_samples;
    static constexpr double audio_rate = 48000.;

    struct Estimate {
        double raw_noise_variance{};
        double conditioned_noise_variance{};
        double held_prediction_error{}; // Sum squared residual / observed power.
        double support_fraction{};
    };

    // Coordinates of the two spans must already agree to fractional-sample
    // precision. Use continuous pulse-shaped real training, including joins.
    std::optional<Estimate> fit(std::span<const double> expected,
                               std::span<const double> observed,
                               std::span<const double> prior_quiet,
                               double lower_hz,double upper_hz) {
        ready_=false;
        const auto count=std::min(expected.size(),maximum_training_samples);
        if(expected.size()!=observed.size()||count<minimum_training_samples||
           !(lower_hz>=100.&&upper_hz<=20000.&&upper_hz-lower_hz>=1000.))return {};
        const auto first=static_cast<std::size_t>(std::ceil(lower_hz*fft_size/audio_rate));
        const auto last=static_cast<std::size_t>(std::floor(upper_hz*fft_size/audio_rate));
        auto& w=workspace_;
        w.expected.fill(0.);
        w.observed.fill(0.);
        w.cross.fill({});
        w.held_expected.fill(0.);
        w.held_observed.fill(0.);
        w.held_cross.fill({});
        w.noise.fill(0.);
        std::size_t training_count=0,held_count=0;
        for(std::size_t start=0;start+analysis_samples<=count;start+=analysis_samples) {
            if(!spectrum(expected.subspan(start,analysis_samples),w.x)||
               !spectrum(observed.subspan(start,analysis_samples),w.y))return {};
            const bool held=(start/analysis_samples)%2!=0;
            ++(held?held_count:training_count);
            auto& power_x=held?w.held_expected:w.expected;
            auto& power_y=held?w.held_observed:w.observed;
            auto& cross=held?w.held_cross:w.cross;
            for(std::size_t k=first;k<=last;++k) {
                power_x[k]+=std::norm(w.x[k]);
                power_y[k]+=std::norm(w.y[k]);
                cross[k]+=w.y[k]*std::conj(w.x[k]);
            }
        }
        const auto quiet_count=std::min<std::size_t>(8,prior_quiet.size()/analysis_samples);
        for(std::size_t i=0;i<quiet_count;++i) {
            if(!spectrum(prior_quiet.subspan(i*analysis_samples,analysis_samples),w.y))return {};
            for(std::size_t k=first;k<=last;++k)w.noise[k]+=std::norm(w.y[k])/quiet_count;
        }

        response_.fill({});
        for(std::size_t k=first;k<=last;++k) {
            const auto hz=k*audio_rate/fft_size;
            const auto edge=std::clamp(std::min((hz-lower_hz)/150.,(upper_hz-hz)/150.),0.,1.);
            response_[k]=edge*w.cross[k]/std::max(w.expected[k],1e-20);
            response_[fft_size-k]=std::conj(response_[k]);
        }
        transform(response_,true);
        double total=0.,best=0.;
        std::size_t onset=0;
        for(std::size_t i=0;i<fft_size;++i)total+=std::norm(response_[i]);
        if(!std::isfinite(total)||total<1e-14)return {};
        double window=0.;
        for(std::size_t i=0;i<path_support;++i)window+=std::norm(response_[i]);
        for(std::size_t start=0;start<fft_size;++start) {
            if(window>best){best=window;onset=start;}
            window+=std::norm(response_[(start+path_support)%fft_size])-std::norm(response_[start]);
        }
        // The direct path may precede the strongest correlation peak.
        if(best<.9*total)return {};
        for(std::size_t i=0;i<fft_size;++i)
            if((i+fft_size-onset)%fft_size>=path_support)response_[i]={};
        transform(response_,false);

        double residual=0.,power=0.,raw_noise=0.,filtered_noise=0.;
        for(std::size_t k=1;k<fft_size/2;++k) {
            const auto h=response_[k];
            if(k<first||k>last){response_[k]=response_[fft_size-k]={};continue;}
            const auto e=std::max(0.,w.held_observed[k]+std::norm(h)*w.held_expected[k]-
                2.*std::real(std::conj(h)*w.held_cross[k]));
            residual+=e;
            power+=w.held_observed[k];
            const auto noise=quiet_count?w.noise[k]:e/held_count;
            const auto ridge=std::max(noise*training_count/std::max(w.expected[k],1e-20),5e-5);
            const auto inverse=std::conj(h)/(std::norm(h)+ridge);
            raw_noise+=noise;
            filtered_noise+=noise*std::norm(inverse);
            response_[k]=inverse;
            response_[fft_size-k]=std::conj(inverse);
        }
        const auto loss=residual/std::max(power,1e-30);
        // Independent validation of the chosen stationary model precedes the
        // ordinary addressed marker tests. Diffuse propagation fails safely.
        if(!std::isfinite(loss)||power<1e-12||loss>.25)return {};
        transform(response_,true);
        // Discard nonlocal inverse taps. Linear overlap never inserts a
        // periodic waveform or changes quiet on the raw capture path.
        for(std::size_t i=halo+1;i<fft_size-halo;++i)response_[i]={};
        transform(response_,false);
        const auto variance_normalization=2./(.375*fft_size*analysis_samples);
        ready_=true;
        return Estimate{raw_noise*variance_normalization,filtered_noise*variance_normalization,loss,best/total};
    }

    // A fixed central output; its two real input halos are retained by the
    // existing rolling receiver queue.
    bool apply(std::span<const double,fft_size> input,std::span<double,output_samples> output) {
        if(!ready_||!std::ranges::all_of(input,[](double x){return std::isfinite(x);}))return false;
        auto& work=workspace_.x;
        std::ranges::copy(input,work.begin());
        transform(work,false);
        for(std::size_t k=0;k<fft_size;++k)work[k]*=response_[k];
        transform(work,true);
        for(std::size_t i=0;i<output_samples;++i)output[i]=work[i+halo].real();
        return true;
    }

    std::size_t workspace_bytes() const noexcept {return sizeof(*this)+plan_.working_bytes();}

private:
    using Complex=std::complex<double>;
    using Bins=std::array<Complex,fft_size>;
    using Powers=std::array<double,fft_size/2+1>;
    struct Workspace {
        Bins x{},y{},cross{},held_cross{};
        Powers expected{},observed{},held_expected{},held_observed{},noise{};
    };

    void transform(Bins& bins,bool inverse) const {
        modem::detail::search_fft::fft(bins,inverse,plan_);
    }
    bool spectrum(std::span<const double> pcm,Bins& bins) const {
        if(!std::ranges::all_of(pcm,[](double x){return std::isfinite(x);}))return false;
        bins.fill({});
        for(std::size_t i=0;i<analysis_samples;++i)
            bins[i]=pcm[i]*(.5-.5*std::cos(2*std::numbers::pi*i/analysis_samples));
        transform(bins,false);
        return true;
    }

    modem::detail::search_fft::DoublePlan plan_{fft_size};
    Workspace workspace_;
    Bins response_{};
    bool ready_=false;
};

}
