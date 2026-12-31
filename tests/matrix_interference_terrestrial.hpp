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
    // A few source frames cover the finite right wing of the final
    // resampler. Otherwise awkward duration ratios can leave a couple of
    // requested IQ support samples unproduced.
    const auto frames=(count+2*p.iq_rate())*rate/p.iq_rate()+32;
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

// Opt-in multi-minute page against changing archived IC-7100 HF audio. This
// is a stitched receiver stress replay, not a continuous over-the-air capture.
inline void terrestrial_long() {
    using namespace std::chrono_literals;
    constexpr std::array<std::uint16_t,5> payload{713,82,1001,419,267};
    constexpr double residual_hz=.65;
    constexpr double clock_error_ppm=30.;
    const Profile p{.copies=1,.address_mode=AddressMode::utc,
                    .waveform=Waveform::mid_15_62,.audio_carrier_hz=1650.,
                    .rf_shift_hz=14'074'000.,.absolute_carrier_hz=14'075'650.,
                    .coded_mfsk=true,.mfsk_looks=40,.mfsk_blind_limit=5,.mfsk_page_search=true};
    const Search base{.quiet_slots=2,.carrier_radius_hz=1.2f,.workers=2,.compute=Compute::cpu,
                      .keep_detector=false,.spread=true,.spread_bins=1,.clock_trial_ppm=50.f};
    const auto key=datapump::Crypto::amateur();
    const auto start=utc_data_start_at_or_after(UtcTime{1798078283776ms},p);
    detail::TransmissionWordContext tx(p,key,utc_transmit_word_address(p,start,0),
                                       utc_opening_address(start,p),payload);
    const auto block=p.block_samples();
    std::vector<Sample> data(payload.size()*block);
    for(std::size_t i=0;i<payload.size();++i) {
        const auto word=tx.prepare(i);
        modulate_into(p,word.schedule,word.payload,std::span(data).subspan(i*block,block),
                      1.f,word.adjacent);
    }
    double signal_power=0.;
    for(const auto z:data) signal_power+=std::norm(z);
    signal_power/=data.size();
    check(signal_power>0.,"Long terrestrial page has no transmitted energy");

    const auto rate=p.iq_rate_hz();
    const auto fit=p.tone_samples()+base.tracking_radius_steps(p)*p.acquisition_step_samples();
    const std::size_t arrival=rate/4;
    const std::size_t end=arrival+data.size()+p.receive_tail_slots(payload.size(),base.quiet_slots)*block+
                          2*fit+rate;
    check(end<=240*rate,"Long terrestrial page exceeds stitched recording span");
    const std::size_t per_source=60*rate;
    std::vector<Sample> background;
    background.reserve(end);
    const std::array<std::string_view,4> names{
        "ic7100-time/20261223T235828Z-2500kHz.s16le",
        "ic7100-time/20261223T235443Z-5000kHz.s16le",
        "ic7100-time/20261224T000159Z-10000kHz.s16le",
        "ic7100-time/20261223T235828Z-2500kHz.s16le"};
    const std::array<unsigned,4> offsets{22,110,83,171};
    for(unsigned source=0;background.size()<end;++source) {
        const auto count=std::min(per_source,end-background.size());
        const auto pcm=legacy_test::fixture(names[source],32768.);
        auto part=terrestrial_background(pcm,32768,offsets[source],p);
        check(part.size()>=count,"Recorded HF part shorter than planned");
        background.insert(background.end(),part.begin(),part.begin()+std::ptrdiff_t(count));
    }
    double background_power=0.;
    for(const auto z:background) background_power+=std::norm(z);
    background_power/=background.size();
    check(background_power>0. && std::isfinite(background_power),
          "Long terrestrial page has no recorded background power");
    std::vector<Sample> clean_noise(background.size());
    std::mt19937_64 noise_rng(0x7b16e4a9);
    std::normal_distribution<float> clean_sample(0.f,float(std::sqrt(background_power/2.)));
    for(auto& z:clean_noise)z={clean_sample(noise_rng),clean_sample(noise_rng)};
    std::array<std::uint8_t,64> wrong_serpent{},wrong_aes{};
    wrong_serpent.fill(0x5a);
    wrong_aes.fill(0xa5);
    struct Trial { double nominal; bool clean=false, has_message=true, wrong_key=false; };
    constexpr Trial trials[]{{12.},{12.,false,false},{12.,false,true,true},{24.,true},{9.},{6.}};
    for(const auto [nominal,clean,has_message,wrong_key]:trials) {
        const float gain=float(std::sqrt(background_power/rate*std::pow(10.,nominal/10.)/signal_power));
        for(const bool enabled:{false,true}) {
            if(!enabled&&nominal<12.)continue; // Additional weak guarded cases.
            const auto receiver_key=wrong_key?
                datapump::Crypto::from_independent_roots(wrong_serpent,wrong_aes):key;
            Search search=base;
            search.suppress_interference=enabled;
            search.configured_start=false;
            search.acquisition_window_samples=unsigned(1250*rate/1000);
            Receiver rx(p,receiver_key,search);
            rx.set_capture_utc(start-250ms);
            std::array<Sample,4096> input{};
            unsigned decoded=0,quiet=0,closed=0;
            double push_seconds=0.;
            for(std::size_t pos=0;pos<end;pos+=input.size()) {
                auto slice=std::span(input).first(std::min(input.size(),end-pos));
                for(std::size_t j=0;j<slice.size();++j) {
                    const auto n=pos+j;
                    slice[j]=clean?clean_noise[n]:background[n];
                    if(has_message&&n>=arrival) {
                        const double source=double(n-arrival)*(1.+clock_error_ppm*1.e-6);
                        const auto left=std::size_t(source);
                        if(left<data.size()) {
                            const auto right=std::min(left+1,data.size()-1);
                            const float fraction=float(source-double(left));
                            const Sample interpolated=data[left]*(1.f-fraction)+data[right]*fraction;
                            const double phase=2*std::numbers::pi*residual_hz*double(n-arrival)/rate;
                            slice[j]+=gain*interpolated*Sample{float(std::cos(phase)),float(std::sin(phase))};
                        }
                    }
                }
                const auto before=std::chrono::steady_clock::now();
                const auto receipts=rx.push_stream(slice,pos+slice.size()==end);
                push_seconds+=std::chrono::duration<double>(std::chrono::steady_clock::now()-before).count();
                for(const auto& receipt:receipts) {
                    if(receipt.decision==Decision::data) {
                        check(has_message&&!wrong_key&&decoded<payload.size()&&
                              receipt.payload==payload[decoded]&&
                              receipt.ordinal==utc_transmit_word_address(p,start,decoded)&&
                              receipt.mfsk_depth==payload.size()&&receipt.mfsk_lane==decoded,
                              "Long terrestrial replay admitted false or wrong DATA");
                        ++decoded;
                    } else if(receipt.decision==Decision::quiet) {
                        check(decoded==payload.size()&&!quiet&&!closed&&
                              pos+slice.size()>=arrival+data.size()+block&&
                              receipt.scored_through>=arrival+data.size()+block,
                              "Long terrestrial replay admitted premature quiet");
                        ++quiet;
                    } else if(receipt.decision==Decision::complete) {
                        check(quiet==1&&!closed&&
                              pos+slice.size()>=arrival+data.size()+base.quiet_slots*block&&
                              receipt.scored_through>=arrival+data.size()+base.quiet_slots*block,
                              "Long terrestrial replay admitted premature completion");
                        ++closed;
                    }
                }
            }
            if(clean)
                check(decoded==payload.size()&&quiet==1&&closed==1,
                      "Matched-white long control did not complete at 24 dB-Hz");
            if(!clean&&enabled&&has_message&&!wrong_key)
                check(decoded==payload.size()&&quiet==1&&closed==1,
                      "Interference guard lost the long page in archived HF audio");
            const auto stats=rx.processing();
            check(stats.received==end && !stats.input_gaps,"Long terrestrial replay lost input");
            std::cout<<"terrestrial_long background="<<(clean?"matched-white":"recorded-stitched")
                     <<" filtered="<<enabled<<" message="<<has_message
                     <<" wrong_key="<<wrong_key<<" nominal_cn0_db_hz="<<nominal
                     <<" signal_to_background_db="<<(nominal-10.*std::log10(rate))
                     <<" looks="<<p.mfsk_looks<<" data_s="<<data.size()/rate
                     <<" input_s="<<end/rate<<" decoded="<<decoded<<" quiet="<<quiet
                     <<" closures="<<closed
                     <<" backlog_samples="<<stats.backlog_samples<<" gaps="<<stats.input_gaps
                     <<" push_s="<<push_seconds<<std::endl;
        }
    }
}

} // namespace hf_trials
