#pragma once

#include "datapump/if_projector.hpp"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>
#include <stdexcept>
#include <vector>

inline void test_legacy_if_projection() {
    using SatelliteIf=datapump::audio::IfProjector<6>;
    constexpr double pi=std::numbers::pi;
    constexpr unsigned input_rate=48000;

    const auto amplitude=[](const std::vector<float>& samples,double ppm,double frequency) {
        const double rate=8000.*(1.+ppm*1e-6);
        const std::size_t first=std::min<std::size_t>(1000,samples.size()/4);
        double real=0,imag=0;
        for(std::size_t i=first;i<samples.size();++i) {
            const double phase=2.*std::numbers::pi*frequency*double(i)/rate;
            real+=samples[i]*std::cos(phase);
            imag-=samples[i]*std::sin(phase);
        }
        return 2.*std::hypot(real,imag)/double(samples.size()-first);
    };

    // The same shared projector can retain a full 48 kHz clock for Fast.
    // It must produce ordinary 1.5 kHz USB audio, without admitting the
    // real IF's mirrored lower sideband or changing sample coordinates.
    {
        constexpr std::size_t frames=input_rate;
        std::vector<float> input(frames);
        for(std::size_t i=0;i<frames;++i) {
            const double t=double(i)/input_rate;
            input[i]=float(std::cos(2.*pi*(12000.+1500.)*t)+
                           std::cos(2.*pi*(12000.-1500.)*t));
        }
        const int offsets[]{0};
        datapump::audio::IfProjector<1> receiver(offsets,0.,0.);
        receiver.process(input,0.,0.);
        const auto out=receiver.audio(0);
        if(out.size()!=input.size())
            throw std::runtime_error("48 kHz IF projector changed sample coordinates");
        double real=0,imag=0;
        for(std::size_t i=1000;i<out.size();++i) {
            const double phase=2.*pi*1500.*double(i)/input_rate;
            real+=out[i]*std::cos(phase);
            imag-=out[i]*std::sin(phase);
        }
        const double wanted=2.*std::hypot(real,imag)/double(out.size()-1000);
        if(std::abs(wanted-1.)>.025||receiver.workspace_bytes()==0)
            throw std::runtime_error("48 kHz IF projector lost selected audio or workspace accounting");
    }

    // A real IF also contains the negative-frequency mirror. Only the
    // selected positive sideband should reach Legacy's ordinary audio.
    {
        constexpr double ppm=125.,audio_hz=1500.;
        const double rate=input_rate*(1.+ppm*1e-6);
        std::vector<float> input(input_rate*2);
        for(std::size_t i=0;i<input.size();++i) {
            const double t=double(i)/rate;
            input[i]=float(std::cos(2.*pi*(12000.+audio_hz)*t)+
                           std::cos(2.*pi*(12000.-audio_hz)*t));
        }
        const int offsets[]{0};
        SatelliteIf receiver(offsets,ppm,0.);
        receiver.process(input,0.,0.);
        const auto out=receiver.audio(0);
        const std::vector<float> copy(out.begin(),out.end());
        const double wanted=amplitude(copy,ppm,audio_hz);
        if(std::abs(wanted-1.)>.025)
            throw std::runtime_error("Legacy IF projector lost its USB audio tone");

        for(std::size_t i=0;i<input.size();++i) {
            const double t=double(i)/rate;
            input[i]=float(std::cos(2.*pi*(12000.-audio_hz)*t));
        }
        SatelliteIf lower(offsets,ppm,0.);
        lower.process(input,0.,0.);
        const auto rejected=lower.audio(0);
        const std::vector<float> lower_audio(rejected.begin(),rejected.end());
        if(amplitude(lower_audio,ppm,audio_hz)>.006)
            throw std::runtime_error("Legacy IF projector admitted the mirrored LSB");
    }

    // With an LSB Console dial, higher audio runs toward lower RF. A
    // positive audio correction must still raise the demodulated tone.
    {
        const int offsets[]{0,-3000};
        constexpr double dial=900.,shift=-12.;
        std::vector<float> input(input_rate);
        for(std::size_t i=0;i<input.size();++i) {
            const double t=double(i)/input_rate;
            input[i]=float(std::cos(2.*pi*(12000.+dial-1400.)*t)+
                           std::cos(2.*pi*(12000.+dial-3000.-2000.)*t)+
                           std::cos(2.*pi*(12000.+dial+1100.)*t));
        }
        SatelliteIf receiver(offsets,0.,shift,true);
        receiver.process(input,dial,0.);
        const auto main=receiver.audio(0),next=receiver.audio(1);
        const std::vector<float> primary(main.begin(),main.end()),adjacent(next.begin(),next.end());
        if(std::abs(amplitude(primary,0.,1400.+shift)-1.)>.025||
           std::abs(amplitude(adjacent,0.,2000.+shift)-1.)>.025||
           amplitude(primary,0.,1100.-shift)>.006)
            throw std::runtime_error("Console IF LSB inversion, adjacent slice or calibration failed");
    }

    // Nonzero sample-clock, carrier and Doppler calibrations must produce
    // the same phase-continuous output whether capture callbacks are large
    // or split at arbitrary positions.
    {
        constexpr double ppm=-87.,dial=437.25,slope=-13.75,audio_hz=1723.5,shift=17.25;
        constexpr std::size_t frames=input_rate*2+137;
        const double rate=input_rate*(1.+ppm*1e-6);
        std::vector<float> input(frames);
        for(std::size_t i=0;i<frames;++i) {
            const double t=double(i)/rate;
            const double phase=2.*pi*((12000.+dial+audio_hz)*t+.5*slope*t*t);
            input[i]=float(std::cos(phase));
        }
        const int offsets[]{0};
        SatelliteIf whole(offsets,ppm,shift),split(offsets,ppm,shift);
        whole.process(input,dial,slope);
        const auto whole_view=whole.audio(0);
        const std::vector<float> all(whole_view.begin(),whole_view.end());

        std::vector<float> pieces;
        constexpr std::array<std::size_t,7> chunks{1,5,137,2049,19,4093,31};
        std::size_t start=0,chunk=0;
        while(start<input.size()) {
            const auto count=std::min(chunks[chunk++%chunks.size()],input.size()-start);
            split.process(std::span(input).subspan(start,count),
                          dial+slope*double(start)/rate,slope);
            const auto output=split.audio(0);
            pieces.insert(pieces.end(),output.begin(),output.end());
            start+=count;
        }
        if(all.size()!=pieces.size())
            throw std::runtime_error("Legacy IF callback splits changed decimated sample count");
        double max_error=0;
        for(std::size_t i=0;i<all.size();++i)
            max_error=std::max(max_error,std::abs(double(all[i]-pieces[i])));
        if(max_error>2.e-5)
            throw std::runtime_error("Legacy IF callback splits broke chirp phase continuity");
        if(std::abs(amplitude(all,ppm,audio_hz+shift)-1.)>.025)
            throw std::runtime_error("Legacy IF sample-clock or shift calibration was not applied");
    }

    // The FIR emits at input indices 0, 6, ... and its symmetric response
    // centers an impulse delay_frames later.
    {
        const int offsets[]{0};
        SatelliteIf receiver(offsets,0.,0.);
        if(SatelliteIf::delay_frames!=240)
            throw std::runtime_error("Legacy IF FIR delay changed without updating its calendar");
        std::vector<float> input(input_rate,0.f);
        constexpr std::size_t impulse=600;
        input[impulse]=1.f;
        receiver.process(input,0.,0.);
        const auto output=receiver.audio(0);
        constexpr std::size_t expected=(impulse+SatelliteIf::delay_frames)/6;
        if(output.size()!=input.size()/6||
           std::max_element(output.begin(),output.end(),[](float a,float b){return std::abs(a)<std::abs(b);})-
               output.begin()!=static_cast<std::ptrdiff_t>(expected))
            throw std::runtime_error("Legacy IF FIR latency or decimation phase changed");
    }
}
