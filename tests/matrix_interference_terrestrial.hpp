#pragma once

#include "legacy_recordings.hpp"
#include "matrix_interference_hf.hpp"
#include "datapump/resampler.hpp"

#include <numbers>

namespace hf_trials {

// Mix the recorded USB audio to the ordinary 4 kHz image-rejection stage,
// then interpolate to the same 8 kHz IQ grid as the paired synthetic trials.
// Keep one second of genuine recording on each side for filter support.
inline std::vector<Sample> terrestrial_background(std::span<const float> pcm,unsigned rate,
                                                 unsigned start,const Profile& p) {
    const auto count=3*p.block_samples()+2*p.tone_samples();
    const auto frames=(count+2*p.iq_rate())*rate/p.iq_rate();
    check(start && pcm.size()>=(start-1)*rate+frames,"Short terrestrial HF recording");
    pcm=pcm.subspan((start-1)*rate,frames);
    std::vector<Sample> iq(count);
    std::vector<float> mixed(frames),baseband(frames*4000/rate),output(count+2*p.iq_rate());
    const double step=2*std::numbers::pi*p.receive_audio_center_hz()/rate;
    for(const bool imaginary:{false,true}) {
        for(std::size_t i=0;i<frames;++i)
            mixed[i]=2*pcm[i]*float(imaginary?-std::sin(step*i):std::cos(step*i));
        const auto a=datapump::audio::Resampler(rate,4000).process(mixed,baseband,true);
        const auto b=datapump::audio::Resampler(4000,p.iq_rate()).process(baseband,output,true);
        check(a.consumed==frames && a.produced==baseband.size() &&
              b.consumed==baseband.size() && b.produced==output.size(),"HF recording conversion lost samples");
        for(std::size_t i=0;i<count;++i) {
            if(imaginary)iq[i].imag(output[i+p.iq_rate()]);
            else iq[i].real(output[i+p.iq_rate()]);
        }
    }
    return iq;
}

// Diagnostic response curve. Signal levels refer to the aggregate recorded
// background power during DATA, not a white-noise density or an RF field
// strength. No artificial silence, additional noise or repeated recording.
inline void terrestrial() {
    const Profile p{.copies=4,.waveform=Waveform::mid_15_62,.coded_mfsk=true,.mfsk_looks=4};
    const auto word=modulate(p,make_schedule(p,datapump::Crypto::amateur(),1),0x3ec);
    const auto energy=[](std::span<const Sample> samples) {
        double sum=0.;
        for(auto z:samples)sum+=std::norm(z);
        check(std::isfinite(sum) && sum>0.,"Invalid recorded HF trial power");
        return sum;
    };
    const auto replay=[&](std::string_view name,std::span<const float> pcm,unsigned rate,unsigned start) {
        const auto bg=terrestrial_background(pcm,rate,start,p);
        const double ratio=energy(std::span(bg).first(word.size()))/energy(word);
        for(const int db:{-6,-12,-18,-24,0}) {
            auto iq=bg;
            if(db) {
                const auto gain=float(std::sqrt(ratio*std::pow(10.,db/10.)));
                for(std::size_t i=0;i<word.size();++i)iq[i]+=gain*word[i];
            }
            for(const bool enabled:{false,true}) {
                // receive() rejects every wrong payload or address, in both arms.
                const auto result=receive(iq,enabled);
                unsigned data=0,quiet=0,closures=0;
                for(const auto& r:result.receipts) {
                    if(r.decision==Decision::data)
                        check(db && !closures && ++data==1,"False DATA on recorded HF background");
                    if(r.decision==Decision::quiet && data && !closures)++quiet;
                    if(r.decision==Decision::complete)
                        check(data==1 && quiet==1 && ++closures==1,"False completion on recorded HF background");
                }
                // A filter that erases very strong bins can pass the weakest
                // trial while losing the stronger word on identical audio.
                if(enabled && db && db>=-18)
                    check(closures==1,"Lost a strong word over a recorded HF background");
                std::cout<<"HF-field source="<<name<<" start_s="<<start
                         <<" signal_to_recording_db="<<(db?std::to_string(db):"absent")
                         <<" filtered="<<enabled<<" data="<<data<<" quiet="<<quiet
                         <<" complete="<<closures<<" missed="<<(db && !closures)
                         <<" conditioned="<<result.conditioned_samples<<" backlog="<<result.backlog
                         <<" service_s="<<result.seconds<<std::endl;
            }
        }
    };
    // Fixed disjoint excerpts from the Cedar Park IC-7100 capture set.
    for(const char* name:{"20261223T235828Z-2500kHz.s16le","20261223T235443Z-5000kHz.s16le",
                          "20261224T000159Z-10000kHz.s16le"}) {
        const auto pcm=legacy_test::fixture(std::string("ic7100-time/")+name,32768.);
        for(unsigned start:{15u,105u})replay(name,pcm,audio_rate,start);
    }
    // Multi-station amateur traffic. Provenance and licence in fixtures/legacy/WIKIMEDIA.md.
    replay("40m-CW",legacy_test::wikipedia_cw(),8000,2);
}

} // namespace hf_trials
