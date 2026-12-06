#include "fast_test_key.hpp"
#include "fast_ofdm_test_pulse.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/compression.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/preset.hpp"
#include "datapump/fast/simulation.hpp"
#include "../src/fast/sync_keystream.hpp"
#include "../src/fast/acoustic_ofdm.hpp"
#include "../src/search_fft.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <complex>
#include <cstdint>
#include <functional>
#include <iostream>
#include <numbers>
#include <numeric>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace datapump::fast;
namespace {
const WaveformSettings fixed_waveform{std::nullopt,191101,{},detail::WireNonce{17,2,57,32}};
void require(bool ok,const char* message) {if(!ok)throw std::runtime_error(message);}

Profile fixture_profile(double reference_snr) {
    auto p=resolve_snr_preset(Channel::acoustic,reference_snr).profile;
    // Preserve the original depth-eight public geometry for the retained
    // no-spread timing and physical-completion tests.
    p.interleave_depth=8;
    p.code_rate=CodeRate::two_thirds;
    require(p.acoustic_ofdm&&p.constellation==4&&p.code_rate==CodeRate::two_thirds&&
        p.ofdm_fft_size==32768&&p.ofdm_receiver_memory_samples==4096,
        "OFDM presence regression no longer exercises its fixed public profile");
    return p;
}

Profile wire_ofdm_fixture() {
    // The Tested wire preset may select a single carrier. Exercise the
    // full-band OFDM receiver independently of automatic dispatch.
    auto p=profile(Channel::acoustic);
    p.channel=Channel::wire;
    p.constellation=4096;
    p.code_rate=CodeRate::seven_ninths;
    const auto band=expected_snr_reference_band(p.channel);
    p.ofdm_low_hz=band.lower_hz;
    p.ofdm_high_hz=band.upper_hz;
    return p;
}

void reject_diffuse_echo(double reference_snr) {
    const auto p=fixture_profile(reference_snr);
    ChannelAssumptions effects;
    effects.delay_ms=5.;
    const auto rejects=[&](auto&& action) {
        try {action();}
        catch(const datapump::Error& error) {
            require(std::string_view(error.what()).find("diffuse channel")!=std::string_view::npos,
                "OFDM echo rejected for an unrelated reason");
            return;
        }
        throw std::runtime_error("OFDM diffuse echo reached waveform processing");
    };
    rejects([&]{validate_waveform_assumptions(p,effects);});
    rejects([&]{Receiver receiver(p,[](std::span<const float>,bool)->std::optional<ValidatedCapacityCycle>{return {};},{},{},{},effects);});
    std::cout<<"auto"<<reference_snr<<"_echo_rejected delay_ms=5 generated_samples=0\n";
}

struct Fixture {
    Profile profile;
    std::vector<std::uint8_t> bits;
    std::vector<float> pcm;
    double noise_sigma;
    explicit Fixture(double reference_snr):Fixture(reference_snr,fixture_profile(reference_snr)) {}
    Fixture(double reference_snr,Profile geometry):profile(geometry) {
        bits.resize(cycle_intervals(profile)*physical_interval_bits);
        std::mt19937 random(947311);
        for(auto& bit:bits)bit=static_cast<std::uint8_t>(random()&1);
        std::size_t sent=0;
        Transmitter tx(profile,[&](std::span<std::uint8_t> out) {
            if(sent==bits.size())return false;
            std::copy_n(bits.begin()+static_cast<std::ptrdiff_t>(sent),out.size(),out.begin());
            sent+=out.size();return true;
        },{},fixed_waveform);
        std::array<float,4096> chunk{};
        while(!tx.finished()) {
            const auto count=tx.read(chunk);
            pcm.insert(pcm.end(),chunk.begin(),chunk.begin()+static_cast<std::ptrdiff_t>(count));
        }
        require(sent==bits.size()&&pcm.size()==transmission_samples(profile,cycle_intervals(profile)),
            "OFDM presence source is not a complete fixed raw cycle");
        // The menu's SNR reference is the ORIGINAL 17.5 kHz band. White real
        // PCM noise has half its two-sided density in each positive-frequency
        // bin. Keep this same noise floor through the entire trailing absence.
        const auto power=std::pow(profile.amplitude/4.5,2);
        noise_sigma=std::sqrt(power*profile.sample_rate/(2*17500*std::pow(10.,reference_snr/10)));
    }
    std::size_t block_samples()const {return profile.ofdm_fft_size;}
    double sample(double coordinate)const {
        if(coordinate<0||coordinate>=pcm.size()-1)return 0;
        const auto index=static_cast<std::size_t>(coordinate);
        const auto fraction=coordinate-index;
        return pcm[index]*(1-fraction)+pcm[index+1]*fraction;
    }
};

// A common timing step is an arrival-clock change, not multipath delay spread.
struct Change {double delay_samples=0,clock_ppm=0;};

void continuing_signal(const Fixture& f,Change change,const char* name) {
    const auto& p=f.profile;
    std::vector<float> received;
    Receiver rx(p,[&](std::span<const float> soft) {
        require(received.size()+soft.size()<=f.bits.size(),"continuing OFDM signal invented extra interval positions");
        received.insert(received.end(),soft.begin(),soft.end());
    },{},{},{},ReceiverInputModel::unknown,fixed_waveform);
    // Place the channel change after acquisition and two complete data blocks,
    // independent of the profile's required pre-data training duration.
    const auto event_block=preamble_symbols(p)+2;
    const auto event=event_block*f.block_samples();
    const auto ratio=1+change.clock_ppm*1e-6;
    // A positive delay/clock step extends the last physical symbol. Retain it
    // completely rather than accidentally testing a truncated final block.
    const auto signal_end=event+static_cast<std::uint64_t>(std::ceil((f.pcm.size()-event+change.delay_samples)*ratio));
    std::mt19937 random(133831);
    std::normal_distribution<float> noise(0,static_cast<float>(f.noise_sigma));
    std::array<float,4096> chunk{};
    std::uint64_t at=0;
    while(at<signal_end) {
        const auto count=std::min<std::uint64_t>(chunk.size(),signal_end-at);
        for(std::size_t i=0;i<count;++i) {
            const auto position=at+i;
            const auto x=position<event?double(position):event+(position-event)/ratio-change.delay_samples;
            auto value=f.sample(x);
            chunk[i]=static_cast<float>(value)+noise(random);
        }
        rx.push(std::span<const float>(chunk).first(count));at+=count;
        if(rx.progress().physical_complete)
            std::cerr<<name<<" premature_end_seconds="<<double(at)/p.sample_rate
                <<" signal_seconds="<<double(signal_end)/p.sample_rate<<" delivered_bits="<<received.size()<<'\n';
        require(!rx.progress().physical_complete,"OFDM channel change ended a continuing transmitter");
    }
    require(rx.progress().acquired,"changed OFDM waveform never acquired its valid training");
    const auto feed_noise=[&](std::uint64_t samples) {
        while(samples) {
            const auto count=std::min<std::uint64_t>(samples,chunk.size());
            for(std::size_t i=0;i<count;++i)chunk[i]=noise(random);
            rx.push(std::span<const float>(chunk).first(count));samples-=count;
        }
    };
    feed_noise(p.sample_rate);
    require(rx.progress().physical_complete,"OFDM recovery missed the verified terminal");
    require(received.size()==f.bits.size(),"OFDM channel change deleted trailing fixed interval positions");
    std::size_t errors=0,erasures=0,checked=0;
    for(std::size_t begin=0;begin<received.size();begin+=physical_interval_bits) {
        std::size_t observed=0,wrong=0;
        for(std::size_t i=begin;i<begin+physical_interval_bits;++i) {
            if(received[i]==0){++erasures;continue;}
            ++observed;wrong+=(received[i]>0)!=bool(f.bits[i]);
        }
        errors+=wrong;
        // Random source intervals differ in about half their bits. An admitted
        // interval with substantial evidence must match its ORIGINAL ordinal,
        // even after missing blocks; we do not require uncoded AWGN perfection.
        if(observed>=512) {
            require(wrong*100<observed*35,"OFDM recovery shifted an observed interval to another source ordinal");
            ++checked;
        }
    }
    require(checked>cycle_intervals(p)/2,"OFDM recovery delivered mostly missing rather than observed payload");
    rx.finish();
    require(rx.progress().physical_complete,"EOF changed verified OFDM completion");
    require(received.size()==f.bits.size(),"OFDM noisy tail appended phantom intervals");
    std::cout<<name<<" intervals="<<received.size()/physical_interval_bits<<" errors="<<errors
        <<" erasures="<<erasures<<" clock_ppm="<<rx.progress().clock_error_ppm<<'\n';
}

std::size_t qpsk_bits_per_ofdm_block(const Profile& p) {
    const auto first=static_cast<std::size_t>(std::ceil(p.ofdm_low_hz*p.ofdm_fft_size/p.sample_rate));
    const auto last=static_cast<std::size_t>(std::floor(p.ofdm_high_hz*p.ofdm_fft_size/p.sample_rate));
    const auto active=last-first+1;
    const auto stride=std::max<std::size_t>(2,std::min<std::size_t>(p.ofdm_pilot_stride,active/258));
    const auto data=active-(active+stride-1)/stride;
    return 2*data;
}

void muted_block_positions(const Fixture& f) {
    const auto& p=f.profile;
    const auto length=f.block_samples();
    const auto erased_block=preamble_symbols(p)+3;
    const auto block_bits=qpsk_bits_per_ofdm_block(p);
    const auto erased_begin=3*block_bits,erased_end=4*block_bits;
    std::vector<float> received;
    Receiver rx(p,[&](std::span<const float> soft) {
        require(received.size()+soft.size()<=f.bits.size(),"muted OFDM block invented interval positions");
        received.insert(received.end(),soft.begin(),soft.end());
    },{},{},{},ReceiverInputModel::unknown,fixed_waveform);
    std::array<float,4096> chunk{};
    const auto marker_start=f.pcm.size()-length;
    for(std::size_t at=0;at<marker_start;) {
        const auto count=std::min(chunk.size(),marker_start-at);
        for(std::size_t i=0;i<count;++i)
            chunk[i]=(at+i>=erased_block*length&&at+i<(erased_block+1)*length)?0:f.pcm[at+i];
        rx.push(std::span<const float>(chunk).first(count));at+=count;
        require(!rx.progress().physical_complete,"one missing OFDM block ended the continuing source");
    }
    // Drain the last DATA tile while withholding the terminal and observing
    // less than the loss-of-lock fallback interval.
    rx.push(std::vector<float>(p.sample_rate));
    require(received.size()==f.bits.size(),"muted OFDM block deleted fixed source coordinates");
    for(std::size_t i=0;i<received.size();++i) {
        if(i>=erased_begin&&i<erased_end)
            require(received[i]==0,"missing OFDM block did not retain neutral erasures");
        else require(received[i]!=0&&(received[i]>0)==bool(f.bits[i]),
            "OFDM positions before/after missing block are not exact");
    }
    require(!rx.progress().physical_complete,"one-second OFDM tail fabricated completion");
    rx.finish();
    require(!rx.progress().physical_complete,"acquired OFDM EOF substituted for observed absence");
    std::cout<<"muted_block_positions erased_bits="<<erased_end-erased_begin<<" EOF_incomplete=1\n";
}

void terminal_commits_final_erasures(const Fixture& f) {
    const auto& p=f.profile;
    const auto length=f.block_samples();
    const auto terminal_start=f.pcm.size()-length;
    const auto last_data_block=terminal_start/length-1;
    const auto erased_begin=(last_data_block-preamble_symbols(p))*qpsk_bits_per_ofdm_block(p);
    const auto confirmed_bits=erased_begin/physical_interval_bits*physical_interval_bits;
    require(confirmed_bits>0&&erased_begin<f.bits.size(),
        "muted final DATA fixture has no confirmed prefix or late erasures");
    auto pcm=f.pcm;
    std::fill(pcm.begin()+static_cast<std::ptrdiff_t>(last_data_block*length),
        pcm.begin()+static_cast<std::ptrdiff_t>(terminal_start),0.F);
    const std::vector<float> observation(p.sample_rate,0.F);

    const auto check=[&](bool include_terminal) {
        std::vector<float> received;
        Receiver rx(p,[&](std::span<const float> soft) {
            require(received.size()+soft.size()<=f.bits.size(),"final OFDM erasure invented interval positions");
            received.insert(received.end(),soft.begin(),soft.end());
        },{},{},{},ReceiverInputModel::unknown,fixed_waveform);
        rx.push(std::span<const float>(pcm).first(terminal_start));
        require(rx.progress().acquired&&received.size()==confirmed_bits,
            "receiver committed muted final DATA before terminal evidence");
        if(include_terminal)rx.push(std::span<const float>(pcm).last(length));
        else rx.push(std::span<const float>(observation).first(length));
        rx.push(observation);
        require(rx.progress().physical_complete==include_terminal,
            "verified OFDM terminal failed to complete within receiver lookahead, or absence completed early");
        require(received.size()==(include_terminal?f.bits.size():confirmed_bits),
            "terminal evidence did not commit exactly the known final DATA positions");
        for(std::size_t i=0;i<received.size();++i) {
            if(i>=erased_begin)require(received[i]==0,"muted final DATA invented bit evidence");
            else require(received[i]!=0&&(received[i]>0)==bool(f.bits[i]),
                "terminal commit lost observed DATA before the final erasures");
        }
        const auto committed_bits=received.size();
        if(!include_terminal) {
            const auto settled_workspace=rx.workspace_bytes();
            for(unsigned second=0;second<42;++second) {
                rx.push(observation);
                require(rx.workspace_bytes()<=settled_workspace,"missing OFDM terminal grew receiver workspace during quiet");
                require(!rx.progress().physical_complete&&received.size()==committed_bits,
                    "continued quiet after missing OFDM terminal released unconfirmed evidence");
            }
            for(unsigned second=0;second<3;++second)rx.push(observation);
            require(rx.progress().physical_complete&&rx.physical_completion_input_tick(),
                "OFDM did not complete after the observed 45-second absence");
        }
        rx.finish();
        require(rx.progress().physical_complete,"transport EOF changed OFDM completion");
        require(received.size()==committed_bits,"quiet appended extra final OFDM interval positions");
    };
    check(true);
    check(false);
}

void fft(std::vector<std::complex<double>>& values,bool inverse) {
    const auto size=values.size();
    for(std::size_t i=1,j=0;i<size;++i) {
        auto bit=size>>1;
        for(;j&bit;bit>>=1)j^=bit;
        j^=bit;if(i<j)std::swap(values[i],values[j]);
    }
    for(std::size_t length=2;length<=size;length*=2) {
        const auto step=std::polar(1.,(inverse?2:-2)*std::numbers::pi/length);
        for(std::size_t start=0;start<size;start+=length) {
            std::complex<double> phase=1.;
            for(std::size_t i=0;i<length/2;++i) {
                const auto a=values[start+i],b=phase*values[start+i+length/2];
                values[start+i]=a+b;values[start+i+length/2]=a-b;phase*=step;
            }
        }
    }
    if(inverse)for(auto& value:values)value/=static_cast<double>(size);
}

void prefix_free_ciphertext_tiles() {
    auto p=profile(Channel::acoustic_short);
    p.ofdm_fft_size=4096;
    p.ofdm_receiver_memory_samples=4096;
    p.ofdm_high_hz=14000.;
    p.constellation=16;
    p.code_rate=CodeRate::half;
    p.ldpc_frame_bits=1944;
    p.interleave_depth=2;
    const auto key=fast_test::key(datapump::Bytes(32,0x5a));
    const detail::WireNonce nonce{0x1d,0x5a,0x68,0x8e};
    const WaveformSettings waveform{key,419785,{},nonce};
    const auto context=detail::transmit_waveform(p,waveform);
    const auto data_context=context.with_nonce(nonce);
    const auto nonce_bits=detail::encode_waveform_nonce(nonce);
    const auto intervals=cycle_intervals(p);
    std::size_t supplied=0;
    Transmitter tx(p,[&](std::span<std::uint8_t> out) {
        if(supplied==intervals)return false;
        std::ranges::fill(out,0);
        ++supplied;
        return true;
    },{},waveform);
    std::vector<float> pcm;
    std::array<float,4096> buffer{};
    while(const auto count=tx.read(buffer))pcm.insert(pcm.end(),buffer.begin(),buffer.begin()+static_cast<std::ptrdiff_t>(count));
    const auto n=p.ofdm_fft_size;
    const auto preamble=preamble_symbols(p);
    const auto first=static_cast<std::size_t>(std::ceil(p.ofdm_low_hz*n/p.sample_rate));
    const auto last=static_cast<std::size_t>(std::floor(p.ofdm_high_hz*n/p.sample_rate));
    const auto active=last-first+1;
    const auto stride=std::max<std::size_t>(2,std::min<std::size_t>(p.ofdm_pilot_stride,active/258));
    const auto scale=p.amplitude*n/(4.5*std::sqrt(2.*active));
    const auto constellation=square_qam_constellation(p.constellation);
    require(pcm.size()==transmission_samples(p,intervals)&&pcm.size()%n==0,
        "OFDM transfer included samples outside its scheduled constellation tiles");
    std::array<bool,16> opening_labels{};
    std::size_t distinct_domains=0;
    std::vector<std::size_t> data_bins;
    for(std::size_t k=first;k<=last;++k)if((k-first)%stride!=0)data_bins.push_back(k);
    std::vector<double> expected_raw(pcm.size());
    for(std::size_t ordinal=0;ordinal<pcm.size()/n;++ordinal) {
        std::vector<std::complex<double>> tones(n);
        const bool terminal=ordinal==pcm.size()/n-1;
        std::size_t used_data_bits=ordinal<preamble?0:(ordinal-preamble)*data_bins.size()*4;
        for(std::size_t k=first;k<=last;++k) {
            auto domain=detail::WaveformDomain::opening;
            unsigned source=0;
            if(terminal)domain=detail::WaveformDomain::terminal;
            else if(ordinal==preamble-1) {
                if((k-first)%stride==0)domain=detail::WaveformDomain::timing;
                else {
                    domain=detail::WaveformDomain::fill;
                    for(std::size_t label=0;label<nonce_bits.size()/4;++label) {
                        if(k!=data_bins[label*data_bins.size()/(nonce_bits.size()/4)])continue;
                        domain=detail::WaveformDomain::nonce;
                        for(std::size_t b=0;b<4;++b)source=(source<<1)|nonce_bits[4*label+b];
                        break;
                    }
                }
            } else if(ordinal>=preamble) {
                if((k-first)%stride==0)domain=detail::WaveformDomain::timing;
                else {
                    domain=used_data_bits<intervals*physical_interval_bits?detail::WaveformDomain::data:
                        detail::WaveformDomain::fill;
                    used_data_bits+=4;
                }
            }
            const auto& selected=ordinal<preamble?context:data_context;
            const auto expected=source^selected.label(domain,ordinal,k,4);
            tones[k]=constellation[expected];
            tones[n-k]=std::conj(tones[k]);
            if(ordinal<2)opening_labels[expected]=true;
            if(domain==detail::WaveformDomain::data)distinct_domains+=expected!=0;
        }
        fft(tones,true);
        for(std::size_t i=0;i<n;++i)expected_raw[ordinal*n+i]=tones[i].real()*scale;
    }
    const auto pulse=fast_test::ofdm_reference_pulse(p.sample_rate,
        static_cast<double>(first)*p.sample_rate/n,static_cast<double>(last)*p.sample_rate/n);
    const std::span<const double> raw(expected_raw);
    for(std::ptrdiff_t i=0;i<static_cast<std::ptrdiff_t>(pcm.size());++i)
        require(std::abs(pcm[i]-fast_test::ofdm_reference_sample(raw,i,pulse).real())<2e-6,
            "OFDM audio differs from the expected pulse-shaped 16-QAM ciphertext lattice");
    require(std::ranges::all_of(opening_labels,[](bool seen){return seen;})&&distinct_domains>0&&
        !std::equal(pcm.begin(),pcm.begin()+n,pcm.begin()+n),
        "OFDM opening or zero DATA did not use full fresh ciphertext labels");
    std::size_t wrong_epoch_intervals=0;
    const WaveformSettings wrong_epoch{key,419786};
    Receiver rejected(p,[&](std::span<const float>){++wrong_epoch_intervals;},{},{},{},ReceiverInputModel::unknown,wrong_epoch);
    rejected.push(pcm);
    rejected.push(std::vector<float>(end_silence_samples(p)));
    rejected.finish();
    require(!rejected.progress().acquired&&!rejected.progress().physical_complete&&!wrong_epoch_intervals,
        "OFDM receiver accepted a transfer from an unconfigured epoch");
}

void rejected_acquisition(const Fixture& f,bool lose_first_pair=false) {
    const auto& p=f.profile;
    const auto size=p.ofdm_fft_size;
    const auto length=f.block_samples();
    auto pcm=f.pcm;
    // Training has independent final verification. Preserve its power, real
    // waveform but flip one QPSK sign on a quarter of the
    // active tones in that final block. Earlier fitting blocks remain pristine;
    // refitting the channel to this corrupted verification would hide the fault.
    const auto start=(preamble_symbols(p)-2)*length;
    if(lose_first_pair) {
        const auto first=(preamble_symbols(p)-1-p.ofdm_training_blocks)*length;
        std::ranges::fill(std::span(pcm).subspan(first,2*length),0.F);
    }
    std::vector<std::complex<double>> bins(size);
    for(std::size_t i=0;i<size;++i)bins[i]=pcm[start+i];
    fft(bins,false);
    const auto first=static_cast<std::size_t>(std::ceil(p.ofdm_low_hz*size/p.sample_rate));
    const auto last=static_cast<std::size_t>(std::floor(p.ofdm_high_hz*size/p.sample_rate));
    const auto stride=p.channel==Channel::wire?1U:4U;
    for(auto k=first;k<=last;k+=stride) {
        bins[k]={-bins[k].real(),bins[k].imag()};bins[size-k]=std::conj(bins[k]);
    }
    fft(bins,true);
    for(std::size_t i=0;i<length;++i)
        pcm[start+i]=static_cast<float>(bins[i].real());
    // Only startup plus a few payload blocks are needed to rule out accepting
    // the corrupted independent marker. No later complete training is present.
    pcm.resize((preamble_symbols(p)+3)*length);
    std::size_t intervals=0;
    Receiver rx(p,[&](std::span<const float>){++intervals;},{},{},{},ReceiverInputModel::unknown,fixed_waveform);
    rx.push(pcm);rx.push(std::vector<float>(p.sample_rate*8));rx.finish();
    require(!rx.progress().acquired&&!rx.progress().physical_complete&&!intervals,
        "corrupted independent OFDM acquisition marker was fitted away or admitted");
    std::cout<<"corrupted_acquisition_marker rejected=1\n";
}

void bulk_nonce_fade(bool exceeds_parity=false) {
    Fixture fixture(23.,resolve_snr_preset(Channel::acoustic,25.).profile);
    const auto& p=fixture.profile;
    require(p.acoustic_ofdm&&p.ofdm_interleaved&&p.ofdm_fft_size==32768&&p.constellation==4,
        "Bulk nonce fade fixture lost the stationary Tested geometry");
    const auto n=p.ofdm_fft_size;
    const auto nonce_at=(preamble_symbols(p)-1)*n;
    const auto first=static_cast<std::size_t>(std::ceil(p.ofdm_low_hz*n/p.sample_rate));
    const auto last=static_cast<std::size_t>(std::floor(p.ofdm_high_hz*n/p.sample_rate));
    const auto stride=std::max<std::size_t>(2,std::min<std::size_t>(p.ofdm_pilot_stride,
        (last-first+1)/(2*acoustic_ofdm::short_marker_tones+2)));
    std::vector<std::size_t> data;
    for(auto bin=first;bin<=last;++bin)if((bin-first)%stride)data.push_back(bin);
    auto pcm=std::span(fixture.pcm).subspan(nonce_at,n);
    std::vector<std::complex<double>> bins(pcm.begin(),pcm.end());
    fft(bins,false);
    constexpr auto labels=detail::extended_waveform_nonce_bits/2;
    const auto observations=acoustic_ofdm::nonce_observation_count(p);
    require(observations==8,"Bulk nonce fade fixture lost its frequency observations");
    // Leave the pilot comb and opening intact. Fifty-four nonce bytes receive
    // weak, reversed QAM observations on every independently masked copy.
    // The extended RS(80,20) erasure budget can recover their fixed positions.
    const auto first_faded_label=exceeds_parity?0U:26U*4U;
    for(std::size_t copy=0;copy<observations;++copy)for(auto label=first_faded_label;label<labels;++label) {
        const auto bin=data[(copy*labels+label)*data.size()/(labels*observations)];
        bins[bin]*=-.025;
        bins[n-bin]=std::conj(bins[bin]);
    }
    fft(bins,true);
    for(std::size_t i=0;i<n;++i)pcm[i]=static_cast<float>(bins[i].real());
    std::mt19937 random(719143);
    std::normal_distribution<double> noise(0.,fixture.noise_sigma);
    for(auto& sample:fixture.pcm)sample+=static_cast<float>(noise(random));
    auto receiving=fixed_waveform;
    receiving.nonce.reset();
    std::size_t compared=0,sign_errors=0;
    Receiver rx(p,[&](std::span<const float> soft) {
        require(soft.size()<=fixture.bits.size()-compared,"Bulk nonce fade added wire intervals");
        for(const auto value:soft)sign_errors+=(value>0.F)!=(fixture.bits[compared++]!=0U);
    },{},{},{},ReceiverInputModel::unknown,receiving);
    if(exceeds_parity) {
        rx.push(std::span(fixture.pcm).first(nonce_at+3*n));
        rx.finish();
        require(!rx.progress().acquired&&!rx.progress().physical_complete&&compared==0,
            "Bulk OFDM accepted an uncorrectable nonce");
        return;
    }
    rx.push(fixture.pcm);
    rx.push(std::vector<float>(p.sample_rate));
    require(rx.progress().acquired&&rx.progress().physical_complete&&compared==fixture.bits.size()&&sign_errors==0,
        "Bulk OFDM did not recover its coded nonce after a selective frequency fade");
}

void current_preset_keyed_file_no_spread(double reference_snr,unsigned expected_depth) {
    const auto p=resolve_snr_preset(Channel::acoustic,reference_snr).profile;
    require(p.acoustic_ofdm&&p.constellation==4&&p.code_rate==CodeRate::three_quarters&&
        p.interleave_depth==expected_depth,
        "coded OFDM regression no longer exercises the current Auto 0/3 dB preset");
    datapump::Bytes original(20000);
    for(std::size_t i=0;i<original.size();++i)original[i]=static_cast<std::uint8_t>(i*19);
    original.back()=0;
    const auto key=fast_test::key(datapump::Bytes(32,0x37));
    const WaveformSettings private_waveform{key,fixed_waveform.epoch,{},fixed_waveform.nonce};
    auto encoder=testing::deterministic_encoder(p,key,byte_source(original),947311);
    // Exercise the real streaming codec reader: the physical transmitter asks
    // for complete locally fixed cycles, including bootstrap and final padding.
    Transmitter tx(p,[&](std::span<std::uint8_t> bits){return encoder.next_interval(bits);},{},private_waveform);
    const auto estimate=estimate_transmission(p,true,original.size());
    std::array<float,4096> chunk{};
    std::vector<float> pcm;
    while(!tx.finished()) {
        const auto count=tx.read(chunk);
        pcm.insert(pcm.end(),chunk.begin(),chunk.begin()+static_cast<std::ptrdiff_t>(count));
    }
    require(encoder.intervals_emitted()==estimate.intervals&&
        encoder.intervals_emitted()%cycle_intervals(p)==0&&
        pcm.size()+end_silence_samples(p)==estimate.samples,
        "coded OFDM transmitter did not stream complete estimated coding cycles");
    StreamDecoder decoder(p,key);
    std::size_t intervals=0;
    Receiver rx(p,[&](std::span<const float> soft) {
        require(++intervals<=estimate.intervals,"coded OFDM receiver appended phantom intervals");
        decoder.push_interval(soft);
    },{},{},{},ReceiverInputModel::unknown,private_waveform);
    const auto sigma=std::sqrt(std::pow(p.amplitude/4.5,2)*p.sample_rate/
        (2*17500*std::pow(10.,reference_snr/10)));
    std::mt19937 random(133831);
    std::normal_distribution<float> noise(0,static_cast<float>(sigma));
    // This is the no-spread coding/noise regression. The former changing-echo
    // geometry is checked separately for rejection before waveform generation.
    for(std::size_t at=0;at<pcm.size();) {
        const auto count=std::min(chunk.size(),pcm.size()-at);
        for(std::size_t i=0;i<count;++i)chunk[i]=pcm[at+i]+noise(random);
        rx.push(std::span<const float>(chunk).first(count));at+=count;
        require(!rx.progress().physical_complete,"coded OFDM transfer ended while transmitter continued");
        require(!decoder.snapshot().complete&&!decoder.result(),"keyed source escaped before physical completion");
    }
    require(rx.progress().acquired,"coded OFDM preset never acquired its valid training");
    decoder.finish(false);
    require(!decoder.snapshot().complete&&!decoder.result(),"coded OFDM input EOF completed the source");
    const auto feed_noise=[&](std::uint64_t samples) {
        while(samples) {
            const auto count=std::min<std::uint64_t>(samples,chunk.size());
            for(std::size_t i=0;i<count;++i)chunk[i]=noise(random);
            rx.push(std::span<const float>(chunk).first(count));samples-=count;
        }
    };
    feed_noise(p.sample_rate);
    require(rx.progress().physical_complete&&!decoder.snapshot().complete&&!decoder.result(),
        "coded OFDM terminal was missed or bypassed source finalization");
    rx.finish();decoder.finish(rx.progress().physical_complete);
    const auto state=decoder.snapshot();const auto result=decoder.result();
    require(rx.progress().physical_complete&&state.physical_end&&state.complete&&state.authenticated&&result,
        "current acoustic preset failed the complete keyed file under noise without spread");
    require(result->size()==original.size()&&std::equal(original.begin(),original.end(),result->bytes().begin()),
        "current acoustic preset recovered different keyed source bytes");
    require(intervals==estimate.intervals&&state.intervals==estimate.intervals&&
        !state.failed_cycles&&!state.ldpc_failed_frames&&
        state.ldpc_frames==estimate.intervals/cycle_intervals(p)*p.interleave_depth,
        "coded OFDM file lost fixed positions or failed an LDPC frame");
    require(state.ldpc_changed_bits>0,"coded OFDM noise fixture did not exercise LDPC correction");
    std::cout<<"current_auto"<<reference_snr<<"_keyed_file_no_spread bytes="<<result->size()
        <<" depth="<<p.interleave_depth<<" intervals="<<intervals<<" ldpc_frames="<<state.ldpc_frames
        <<" changed_bits="<<state.ldpc_changed_bits<<" failed_frames="<<state.ldpc_failed_frames<<'\n';
}

void noise_only(const Fixture& f) {
    std::mt19937 random(311481);std::normal_distribution<float> noise(0,static_cast<float>(f.noise_sigma));
    std::size_t intervals=0;Receiver rx(f.profile,[&](std::span<const float>){++intervals;},{},{},{},ReceiverInputModel::unknown,fixed_waveform);
    std::array<float,4096> chunk{};
    auto left=static_cast<std::uint64_t>(f.profile.sample_rate)*20;
    while(left) {
        const auto count=std::min<std::uint64_t>(left,chunk.size());
        for(std::size_t i=0;i<count;++i)chunk[i]=noise(random);
        rx.push(std::span<const float>(chunk).first(count));left-=count;
    }
    rx.finish();
    require(!rx.progress().acquired&&!rx.progress().physical_complete&&!intervals,
        "noise-only OFDM input invented acquisition or physical completion");
    std::cout<<"noise_only acquired=0 complete=0\n";
}
void preamble_duration_contract() {
    for(const auto channel:{Channel::acoustic,Channel::acoustic_short}) {
        auto p=profile(channel);
        p.ofdm_training_blocks=channel==Channel::acoustic_short?6:16;
        const auto block=static_cast<std::uint64_t>(p.ofdm_fft_size);
        const auto expected=static_cast<std::uint64_t>(minimum_preamble_seconds(p))*p.sample_rate;
        require(preamble_symbols(p)*block>=expected,
            "acoustic OFDM preamble is shorter than its required training duration");
        if(channel==Channel::acoustic_short) {
            p.extended_training=true;
            require(preamble_symbols(p)*block>=40ULL*p.sample_rate,
                "extended acoustic OFDM preamble is shorter than forty seconds");
        }
    }
}
void terminal_completion_contract(const Profile& p,double quiet_sigma=0,std::size_t terminal_echo_delay=0,
                                  double out_of_band_level=0,unsigned interference_seconds=0) {
    std::vector<datapump::Bytes> bits(2*cycle_intervals(p),datapump::Bytes(physical_interval_bits));
    std::mt19937 random(71331);
    for(auto& interval:bits)for(auto& bit:interval)bit=static_cast<std::uint8_t>(random()&1);
    std::vector<float> pcm;
    std::size_t next_interval=0;
    Transmitter tx(p,[&](std::span<std::uint8_t> out) {
        if(next_interval==bits.size())return false;
        std::copy(bits[next_interval].begin(),bits[next_interval].end(),out.begin());
        ++next_interval;return true;
    },{},fixed_waveform);
    std::array<float,4096> chunk{};
    while(const auto count=tx.read(chunk))pcm.insert(pcm.end(),chunk.begin(),chunk.begin()+static_cast<std::ptrdiff_t>(count));
    const auto length=p.ofdm_fft_size;
    const auto terminal_start=pcm.size()-length;
    std::vector<float> terminal_tail;
    if(terminal_echo_delay) {
        // A delayed reflection strengthens while the terminal is being sent.
        // Process backwards to add a single delayed copy of the original PCM.
        constexpr float training_echo=.30F,terminal_echo=.98F;
        terminal_tail.assign(pcm.end()-static_cast<std::ptrdiff_t>(terminal_echo_delay),pcm.end());
        for(auto& sample:terminal_tail)sample*=terminal_echo;
        for(auto i=pcm.size();i-->terminal_echo_delay;) {
            const auto gain=i>=terminal_start?terminal_echo:training_echo;
            pcm[i]+=gain*pcm[i-terminal_echo_delay];
        }
    }
    std::mt19937 quiet_random(183741);
    std::normal_distribution<float> quiet_noise(0,static_cast<float>(quiet_sigma>0?quiet_sigma:1));
    std::size_t noise_sample_index=0;
    const auto quiet_sample=[&] {
        const auto broadband=quiet_sigma>0?quiet_noise(quiet_random):0.f;
        const auto out_of_band=out_of_band_level*std::sin(2*std::numbers::pi*20000.*noise_sample_index++/p.sample_rate);
        return static_cast<float>(broadband+out_of_band);
    };
    // Calibrate acquisition and trailing absence against the same continuous
    // noise density; the receiver estimates that density during training.
    if(quiet_sigma>0||out_of_band_level>0)for(auto& sample:pcm)sample+=quiet_sample();
    const auto append_quiet=[&](std::vector<float>& samples,std::size_t count) {
        while(count--)samples.push_back(quiet_sample());
    };
    const auto append_terminal_tail=[&](std::vector<float>& samples) {
        for(auto sample:terminal_tail)samples.push_back(sample+quiet_sample());
    };
    std::size_t continuing_intervals=0;
    Receiver continuing(p,[&](std::span<const float>){++continuing_intervals;},{},{},{},ReceiverInputModel::unknown,fixed_waveform);
    for(std::size_t at=0;at<terminal_start;at+=chunk.size()) {
        const auto count=std::min(chunk.size(),terminal_start-at);
        continuing.push(std::span<const float>(pcm).subspan(at,count));
        require(!continuing.progress().physical_complete,"ordinary OFDM refresh or active data completed the transfer");
    }
    require(continuing.progress().acquired&&continuing_intervals>0,
        "OFDM terminal control did not acquire DATA");
    std::vector<float> tail(pcm.begin()+static_cast<std::ptrdiff_t>(terminal_start),pcm.end());
    append_terminal_tail(tail);
    append_quiet(tail,2ULL*p.sample_rate);
    const auto used=continuing.consume(tail);
    const auto completion=continuing.physical_completion_input_tick();
    require(continuing.progress().physical_complete&&continuing_intervals==bits.size()&&
        !continuing.progress().erased_intervals&&completion&&*completion>=terminal_start&&
        *completion<=terminal_start+used&&used<length+p.sample_rate,
        "verified OFDM terminal did not complete within DSP lookahead or consumed the following PCM");

    std::generate(pcm.begin()+static_cast<std::ptrdiff_t>(terminal_start),pcm.end(),quiet_sample);
    append_quiet(pcm,3ULL*p.sample_rate);
    std::size_t missing_intervals=0;
    Receiver missing(p,[&](std::span<const float>){++missing_intervals;},{},{},{},ReceiverInputModel::unknown,fixed_waveform);
    missing.push(pcm);
    require(missing.progress().acquired&&missing_intervals==bits.size()&&!missing.progress().physical_complete,
        "omitted OFDM terminal completed early or truncated DATA");
    if(!interference_seconds) {
        missing.finish();
        require(!missing.progress().physical_complete,"EOF substituted for observed OFDM absence");
        return;
    }

    // Resolved out-of-band noise is present throughout. Occupied carriers
    // interrupt the consecutive unlock window even without an address match.
    std::vector<float> resumed;
    const auto in_band=(p.ofdm_low_hz+p.ofdm_high_hz)*.5;
    const auto interference=static_cast<std::size_t>(interference_seconds)*p.sample_rate;
    for(std::size_t i=0;i<interference;++i)
        resumed.push_back(.30F*static_cast<float>(std::sin(2*std::numbers::pi*in_band*i/p.sample_rate))+quiet_sample());
    append_quiet(resumed,43ULL*p.sample_rate);
    missing.push(resumed);
    require(!missing.progress().physical_complete,"occupied in-band tiles failed to break consecutive unlock");
    resumed.clear();
    append_quiet(resumed,4ULL*p.sample_rate);
    missing.push(resumed);
    require(missing.progress().physical_complete&&missing_intervals==bits.size(),
        "OFDM did not complete on a new measured absence or released unsupported intervals");

    Receiver occupied(p,[](std::span<const float>){},{},{},{},ReceiverInputModel::unknown,fixed_waveform);
    occupied.push(pcm);
    std::size_t unverified_samples=0;
    const auto feed_unverified=[&](std::size_t samples) {
        while(samples&&!occupied.progress().physical_complete) {
            const auto count=std::min(samples,chunk.size());
            for(auto& value:std::span(chunk).first(count)) {
                const auto phase=2*std::numbers::pi*in_band*unverified_samples++/p.sample_rate;
                value=.30F*static_cast<float>(std::sin(phase))+quiet_sample();
            }
            occupied.push(std::span(chunk).first(count));
            samples-=count;
        }
    };
    feed_unverified(85ULL*p.sample_rate);
    require(occupied.progress().acquired&&!occupied.progress().physical_complete,
        "in-band energy without lock was counted as consecutive absence");
    feed_unverified(5ULL*p.sample_rate);
    const auto occupied_end=occupied.physical_completion_input_tick();
    require(occupied.progress().physical_complete&&occupied_end&&
        *occupied_end>=terminal_start+89ULL*p.sample_rate&&*occupied_end<=terminal_start+91ULL*p.sample_rate,
        "a persistently unresolved waveform did not complete on the measured 90-second bound");
}

double reference_noise_sigma(const Profile& p,double expected_snr) {
    // The transmitter has fixed nominal RMS amplitude/4.5, and the SNR is
    // specified in the original channel bandwidth, not the occupied band.
    return std::sqrt(std::pow(p.amplitude/4.5,2)*p.sample_rate/
        (2*expected_snr_reference_band(p.channel).bandwidth_hz()*std::pow(10.,expected_snr/10)));
}

void stationary_room_file() {
    ChannelAssumptions assumptions;
    assumptions.delay_ms=20.;
    assumptions.margin=2.;
    const auto p=resolve_snr_preset(Channel::acoustic,25.,assumptions).profile;
    require(p.acoustic_ofdm&&p.ofdm_long_delay&&p.constellation==4&&p.code_rate==CodeRate::half&&p.extended_training,
        "room-spread check lost its actual OFDM preset");
    std::mt19937 random(947311);
    datapump::Bytes original(16384);
    for(auto& byte:original)byte=static_cast<std::uint8_t>(random());
    const auto key=fast_test::key(datapump::Bytes(32,0x37));
    const WaveformSettings waveform{key,193373,{},detail::WireNonce{1,42,17,61}};
    auto encoder=testing::deterministic_encoder(p,key,byte_source(original),947311);
    Transmitter tx(p,[&](std::span<std::uint8_t> bits){return encoder.next_interval(bits);},{},waveform);
    std::array<float,4096> chunk{};
    std::vector<float> pcm;
    while(const auto count=tx.read(chunk))pcm.insert(pcm.end(),chunk.begin(),chunk.begin()+static_cast<std::ptrdiff_t>(count));
    const auto sample=[&](double coordinate) {
        if(coordinate<0||coordinate>=static_cast<double>(pcm.size()-1))return 0.;
        const auto i=static_cast<std::size_t>(coordinate);
        return pcm[i]+(coordinate-i)*(pcm[i+1]-pcm[i]);
    };
    constexpr double first_arrival=5259.625, period=1.000073;
    constexpr double reflection_delay=1919.75,reflection_gain=.92,early_gain=-.235;
    const auto sigma=reference_noise_sigma(p,25.)*std::sqrt(1+reflection_gain*reflection_gain+early_gain*early_gain);
    std::normal_distribution<double> noise(0.,sigma);
    StreamDecoder decoder(p,key);
    Receiver rx(p,[&](std::span<const float> bits,bool)->std::optional<ValidatedCapacityCycle>{
        decoder.push_interval(bits);
        return {};
    },{},{},{},assumptions,{},ReceiverInputModel::unknown,waveform);
    const auto end=static_cast<std::size_t>(std::ceil((pcm.size()+reflection_delay)*period+first_arrival));
    const auto total=end+end_silence_samples(p);
    for(std::size_t at=0;at<total&&!rx.progress().physical_complete;) {
        const auto count=std::min(chunk.size(),total-at);
        for(std::size_t k=0;k<count;++k) {
            const auto t=(at+k-first_arrival)/period;
            chunk[k]=static_cast<float>(sample(t)+reflection_gain*sample(t-reflection_delay)+early_gain*sample(t-446.)+noise(random));
        }
        rx.push(std::span<const float>(chunk).first(count));
        at+=count;
        if(at<(pcm.size()-p.ofdm_fft_size)*period+first_arrival)
            require(!rx.progress().physical_complete&&!decoder.result(),"echo or transport generated false completion");
    }
    decoder.finish(rx.progress().physical_complete);
    const auto result=decoder.result();
    require(rx.progress().acquired&&rx.progress().physical_complete&&result&&result->size()==original.size()&&
        decoder.snapshot().authenticated&&std::ranges::equal(original,result->bytes()),
        "prefix-free OFDM did not recover the authenticated file with 40 ms stationary spread");
}

struct ShortRoomCycleFade {
    unsigned seed;
    std::size_t cycle;
    double gain;
};

bool colored_short_room_text(double loss_low_hz=0.,double loss_high_hz=0.,bool interleaved=true,
                             bool one_data_tile_fade=false,bool require_exact=true,
                             bool over_budget_data_loss=false, std::optional<ShortRoomCycleFade> fade={},
                             double colored_noise_gain=0.) {
    // None declares no injected spread, while a real acoustic room still
    // adds echoes and speaker/microphone response. Model those effects on PCM.
    constexpr double expected_snr=22.;
    const ChannelAssumptions assumptions{.baseband_ppm=100.};
    auto p=resolve_snr_preset(Channel::acoustic_short,expected_snr,assumptions).profile;
    p.ofdm_interleaved=interleaved;
    require(p.acoustic_ofdm&&p.constellation==4,"Short room check lost the Auto OFDM profile");
    require(p.ofdm_high_hz==18000.&&p.ofdm_low_hz==500.,
        "Short room check lost its nominal 500–18,000 Hz passband");
    const datapump::Bytes original{'f','o','x'};
    const auto key=fade?std::optional<datapump::Crypto>{}:std::optional{fast_test::key(datapump::Bytes(32,0x42))};
    const auto encoding=fade?SourceEncoding::xz:SourceEncoding::raw;
    auto source=fade?prepare_xz_source(byte_source(original)).encoded:original;
    const WaveformSettings waveform{key,193375,{},detail::WireNonce{36,21,9,45}};
    const auto seed=fade?fade->seed:947315U;
    std::mt19937 random(seed);
    auto encoder=testing::deterministic_encoder(p,key,byte_source(std::move(source)),seed,encoding);
    Transmitter tx(p,[&](std::span<std::uint8_t> bits){return encoder.next_interval(bits);},{},waveform);
    std::array<float,4096> chunk{};
    std::vector<float> pcm;
    while(const auto count=tx.read(chunk))pcm.insert(pcm.end(),chunk.begin(),chunk.begin()+static_cast<std::ptrdiff_t>(count));

    if(one_data_tile_fade||over_budget_data_loss||fade) {
        const auto n=p.ofdm_fft_size;
        const auto preamble=preamble_symbols(p);
        const auto cycle_tiles=acoustic_ofdm::transmission_samples(p,cycle_intervals(p))/n-preamble;
        require(cycle_tiles>=3&&preamble+cycle_tiles<=pcm.size()/n,
            "Tile loss fixture is missing a fixed DATA cycle");
        if(one_data_tile_fade) {
            const auto last_data=preamble+cycle_tiles-2;
            std::fill_n(pcm.begin()+static_cast<std::ptrdiff_t>(last_data*n),n,0.F);
        } else if(fade) {
            // Soften one fixed cycle without disturbing its timing refresh
            // tile or terminal. A short taper avoids an injected edge pulse.
            const auto start=(preamble+cycle_tiles*fade->cycle)*n;
            const auto past=start+(cycle_tiles-1)*n;
            const auto taper=n/32;
            require(past<=pcm.size(),"Short fade fixture exceeds the available DATA tiles");
            for(auto i=start;i<past;++i) {
                const auto weight=std::clamp(static_cast<double>(std::min(i-start,past-i))/taper,0.,1.);
                pcm[i]*=std::lerp(1.,fade->gain,weight);
            }
        } else {
            for(auto tile=preamble;tile+cycle_tiles<=pcm.size()/n;tile+=cycle_tiles)
                std::fill_n(pcm.begin()+static_cast<std::ptrdiff_t>(tile*n),(cycle_tiles-1)*n,0.F);
        }
    }

    // A symmetric windowed FIR models a stationary band rejection. The
    // selected response applies to opening, DATA and termination alike.
    const int filter_radius=loss_high_hz>loss_low_hz?192:48;
    const auto rejection_gain=fade?.1:.03;
    std::vector<double> response(2*filter_radius+1);
    for(int lag=-filter_radius;lag<=filter_radius;++lag) {
        const auto argument=std::numbers::pi*lag;
        const auto angle=argument/filter_radius;
        const auto window=.42+.5*std::cos(angle)+.08*std::cos(2*angle);
        double bandpass=0.;
        if(loss_high_hz>loss_low_hz) {
            const auto high=2.*loss_high_hz/p.sample_rate;
            const auto low=2.*loss_low_hz/p.sample_rate;
            const auto highpass=lag?std::sin(high*argument)/argument:high;
            const auto lowpass=lag?std::sin(low*argument)/argument:low;
            bandpass=(highpass-lowpass)*window;
        }
        response[lag+filter_radius]=(lag==0?1.:0.)-(1.-rejection_gain)*bandpass;
    }
    if(loss_high_hz>loss_low_hz) {
        double maximum=0.;
        std::size_t core_bins=0;
        for(std::size_t bin=1;bin<p.ofdm_fft_size/2;++bin) {
            const auto hz=static_cast<double>(bin)*p.sample_rate/p.ofdm_fft_size;
            if(hz<loss_low_hz+400.||hz>loss_high_hz-400.)continue;
            double gain=0.;
            for(int lag=-filter_radius;lag<=filter_radius;++lag)
                gain+=response[lag+filter_radius]*std::cos(2.*std::numbers::pi*bin*lag/p.ofdm_fft_size);
            maximum=std::max(maximum,std::abs(gain));
            ++core_bins;
        }
        require(core_bins&&maximum<rejection_gain+.01,
            "Modeled room band rejection did not meet its specified core attenuation");
    }
    std::vector<double> filtered(pcm.size()+response.size()-1);
    for(std::size_t i=0;i<pcm.size();++i)
        for(std::size_t j=0;j<response.size();++j)filtered[i+j]+=pcm[i]*response[j];

    const auto sample=[&](double coordinate) {
        if(coordinate<0||coordinate>=static_cast<double>(filtered.size()-1))return 0.;
        const auto i=static_cast<std::size_t>(coordinate);
        return filtered[i]+(coordinate-i)*(filtered[i+1]-filtered[i]);
    };
    constexpr double first_arrival=4518.625,period=1.000073;
    constexpr double reflection_delay=1152.5;
    const auto end=static_cast<std::size_t>(std::ceil((filtered.size()+reflection_delay)*period+first_arrival));
    std::vector<double> room(end+p.sample_rate/2);
    for(std::size_t at=0;at<end;++at) {
        const auto t=(at-first_arrival)/period;
        room[at]=sample(t)-.55*sample(t-reflection_delay)+.22*sample(t-384.);
    }
    // Keep 22 dB in the original 17.5 kHz reference band after propagation.
    // Capture starts before the first arrival and ends after the filter halo.
    const auto power=std::inner_product(room.begin(),room.begin()+static_cast<std::ptrdiff_t>(end),
        room.begin(),0.)/(end-first_arrival);
    const auto bandwidth=expected_snr_reference_band(p.channel).bandwidth_hz();
    const auto sigma=std::sqrt(power*p.sample_rate/(2*bandwidth*std::pow(10.,expected_snr/10)));
    std::normal_distribution<double> noise(0.,sigma);
    double colored_state=0.;
    StreamDecoder decoder(p,key,1U<<20,encoding);
    Receiver rx(p,[&](std::span<const float> bits,bool)->std::optional<ValidatedCapacityCycle>{
        decoder.push_interval(bits);
        return {};
    },{},{},{},assumptions,{},ReceiverInputModel::unknown,{key,waveform.epoch});
    const auto terminal_start=static_cast<std::size_t>((pcm.size()-p.ofdm_fft_size)*period+first_arrival);
    for(std::size_t at=0;at<room.size()&&!rx.progress().physical_complete;) {
        const auto count=std::min(chunk.size(),room.size()-at);
        for(std::size_t i=0;i<count;++i) {
            const auto white=noise(random);
            colored_state=.9*colored_state+.1*white;
            const auto disturbance=colored_noise_gain>0.?.1*white+colored_noise_gain*colored_state:white;
            chunk[i]=static_cast<float>(room[at+i]+disturbance);
        }
        rx.push(std::span<const float>(chunk).first(count));
        at+=count;
        if(at<terminal_start)
            require(!rx.progress().physical_complete&&!decoder.result(),"Colored room channel generated false completion");
    }
    const auto completion=rx.physical_completion_input_tick();
    const bool acquired=rx.progress().acquired;
    const bool terminal=rx.progress().physical_complete&&completion&&
        *completion>=terminal_start&&*completion<=room.size();
    require(!decoder.result(),"Stationary acoustic source was published before physical completion confirmation");
    decoder.finish(terminal);
    const auto result=decoder.result();
    const bool exact=result&&decoder.snapshot().authenticated==key.has_value()&&
        std::ranges::equal(original,result->bytes());
    if(fade)require(acquired&&terminal,"Short cycle fade must retain acquisition and the verified terminal");
    if(over_budget_data_loss) {
        require(acquired,"Over-budget DATA erasure control lost acquisition despite intact opening");
        require(terminal,"Over-budget DATA erasure control did not verify the intact terminal");
        require(!result,"Over-budget DATA erasure control published source bytes");
    }
    if(require_exact) {
        require(acquired,"Short Auto did not acquire through the selected room response");
        require(terminal,"Short Auto did not verify the terminal promptly through the selected room response");
        require(exact,"Short Auto did not recover exact text through the selected room spectral loss");
    } else std::cout<<(fade?"short_cycle_fade_arm":over_budget_data_loss?"over_budget_data_loss_arm":"single_tile_fade_arm")
        <<" interleaved="<<interleaved<<" acquired="<<acquired<<" terminal="<<terminal
        <<" exact="<<exact<<'\n';
    return exact;
}

void short_weak_cycle_tiles() {
    const auto exact=[](ShortRoomCycleFade fade) {
        return colored_short_room_text(4000.,18000.,true,false,false,false,fade);
    };
    require(exact({947316,1,.44}),"Short weak source cycle did not recover after verified terminal");
    require(exact({947317,0,.39}),"Short weak bootstrap holdout did not recover the exact source");
    require(!exact({947316,1,.34}),"Short severe cycle fade produced an unverified source");
}

void short_interleaver_coordinates() {
    auto p=resolve_snr_preset(Channel::acoustic_short,22.).profile;
    p.ofdm_interleaved=true;
    const auto key=fast_test::key(datapump::Bytes(32,0x5a));
    const WaveformSettings waveform{key,193377,{},detail::WireNonce{21,43,8,19}};
    const auto intervals=cycle_intervals(p);
    std::vector<std::uint8_t> sent(intervals*physical_interval_bits);
    std::mt19937 random(948102);
    for(auto& bit:sent)bit=static_cast<std::uint8_t>(random()&1);
    std::size_t delivered=0;
    Transmitter tx(p,[&](std::span<std::uint8_t> output) {
        if(delivered==sent.size())return false;
        std::ranges::copy(std::span(sent).subspan(delivered,output.size()),output.begin());
        delivered+=output.size();
        return true;
    },{},waveform);
    std::vector<float> pcm(acoustic_ofdm::transmission_samples(p,intervals));
    require(tx.read(pcm)==pcm.size()&&delivered==sent.size(),
        "Interleaver coordinate fixture did not transmit one complete fixed cycle");
    struct Pair {std::uint64_t block=0;std::size_t bin=0;unsigned count=0;};
    const auto bits_per_label=std::countr_zero(p.constellation);
    std::vector<Pair> pairs(sent.size()/bits_per_label);
    std::vector<float> received_bits;
    bool invalid_coordinate=false;
    acoustic_ofdm::Receiver rx(p,[&](std::span<const float> values) {
        received_bits.insert(received_bits.end(),values.begin(),values.end());
    },{},{},[&](const acoustic_ofdm::Observation& observation) {
        if(observation.bit_offset>=sent.size()||observation.bit_offset%bits_per_label) {
            invalid_coordinate=true;
            return;
        }
        auto& pair=pairs[observation.bit_offset/bits_per_label];
        if(pair.count++==0) {
            pair.block=observation.block;
            pair.bin=observation.bin;
        } else {
            const auto bins=std::max(pair.bin,observation.bin)-std::min(pair.bin,observation.bin);
            invalid_coordinate|=pair.block==observation.block||bins*double(p.sample_rate)/p.ofdm_fft_size<8700.;
        }
    },waveform);
    rx.push(pcm);
    std::vector<float> quiet(p.sample_rate/2);
    rx.push(quiet);
    require(rx.progress().acquired&&rx.progress().physical_complete,
        "Clean interleaved cycle failed acquisition or terminal verification");
    require(!invalid_coordinate&&std::ranges::all_of(pairs,[](const Pair& pair){return pair.count==2;}),
        "Short OFDM did not place every coded label at two separated tones and time tiles");
    require(received_bits.size()==sent.size(),"Clean interleaved OFDM returned the wrong number of wire bits");
    for(std::size_t i=0;i<sent.size();++i)
        require(received_bits[i]!=0.F&&((received_bits[i]>0.F)==bool(sent[i])),
            "Clean interleaved OFDM changed or erased a fixed wire bit");
}

void acoustic_terminal_echo_contract() {
    auto p=profile(Channel::acoustic_short);
    p.constellation=4;
    p.code_rate=CodeRate::half;
    p.ldpc_frame_bits=1944;
    p.interleave_depth=2;
    p.ofdm_fft_size=4096;
    p.ofdm_receiver_memory_samples=4096;
    p.ofdm_high_hz=14000.;
    // Start at bin 48. The independent 512-sample echo is in phase with
    // tracking pilots and almost cancels the ordinary verification comb
    // when it strengthens. Other independent terminal bins stay usable.
    p.ofdm_low_hz=562.5;
    terminal_completion_contract(p,reference_noise_sigma(p,25.),512);
}

void uncoupled_noise_does_not_enlarge_quiet_limits() {
    const auto p=resolve_snr_preset(Channel::acoustic_short,22.).profile;
    terminal_completion_contract(p,reference_noise_sigma(p,25.),0,.35,7);
}

template<class Sample>
void interrupt_ofdm_continuation(std::size_t ended_samples,std::vector<Sample>& continued,std::size_t block) {
    constexpr auto radius=fast_test::ofdm_reference_radius;
    require(ended_samples>=block+radius&&continued.size()>=ended_samples+6*block,
        "OFDM continuation fixture lacks samples around the interruption");
    const auto boundary=ended_samples-block;
    std::fill(continued.begin()+static_cast<std::ptrdiff_t>(boundary-radius),
        continued.begin()+static_cast<std::ptrdiff_t>(boundary+6*block),Sample{});
    // Omit the real closing marker and its influence on the preceding tile.
    continued.resize(continued.size()-block-radius);
}

void valid_continuation_after_missing_marker() {
    const auto p=resolve_snr_preset(Channel::acoustic_short,22.).profile;
    const auto make_signal=[&](std::size_t cycles) {
        std::mt19937 encoder(937741);
        std::size_t left=cycles*cycle_intervals(p);
        Transmitter tx(p,[&](std::span<std::uint8_t> out) {
            if(!left)return false;
            --left;
            for(auto& bit:out)bit=static_cast<std::uint8_t>(encoder()&1);
            return true;
        },{},fixed_waveform);
        std::array<float,4096> chunk{};
        std::vector<float> signal;
        while(const auto count=tx.read(chunk))signal.insert(signal.end(),chunk.begin(),chunk.begin()+static_cast<std::ptrdiff_t>(count));
        return signal;
    };
    const auto block=p.ofdm_fft_size;
    const auto ended=make_signal(1);
    auto continued=make_signal(8);
    interrupt_ofdm_continuation(ended.size(),continued,block);
    Receiver control(p,[](std::span<const float>){},{},{},{},ReceiverInputModel::unknown,fixed_waveform);
    control.push(ended);
    control.push(std::vector<float>(p.sample_rate));
    require(control.progress().acquired&&control.progress().physical_complete,
        "ordinary continuation control had an unusable terminal");
    continued.resize(continued.size()+13*p.sample_rate);
    std::size_t delivered=0;
    Receiver rx(p,[&](std::span<const float>){++delivered;},{},{},{},ReceiverInputModel::unknown,fixed_waveform);
    rx.push(continued);
    rx.finish();
    require(rx.progress().acquired&&delivered>cycle_intervals(p)&&!rx.progress().physical_complete,
        "an addressed continuation failed to bridge the interrupted schedule");
}

enum class BulkRoomCase { boundary_gap, changed_response, spectral_loss_gap };
enum class BulkOriginProfile {
    tested, tested_interleaved, generous_10, short_tested, bulk_short_tested,
    short_uninterleaved_tested, narrow_nonce_boundary, wire, ssb_high
};
enum class BulkOriginSite { held_opening, nonce, frame, terminal, late_data };

void bulk_opening_pair_outage() {
    constexpr auto seed=14285391914690680144ULL;
    SimulationSettings effects;
    effects.seed=seed;
    effects.baseband_ppm=100.;
    effects.baseband_phase_rad_sqrt_s=.5*std::numbers::pi/180.;
    effects.shift_ppm=1.;
    effects.shift_phase_rad_sqrt_s=.05*std::numbers::pi/180.;
    const auto assumptions=channel_assumptions(effects);
    const auto p=resolve_snr_preset(Channel::acoustic,25.,assumptions).profile;
    require(p.acoustic_ofdm&&!p.ofdm_long_delay&&p.ofdm_fft_size==32768&&
        p.interleave_depth==16&&p.code_rate==CodeRate::half,"Bulk outage fixture lost the clean Tested geometry");
    effects.noise_dbm_hz=30.+10.*std::log10(effects.transmit_watts)-effects.path_loss_db-
        23.-10.*std::log10(expected_snr_reference_band(p.channel).bandwidth_hz());
    const datapump::Bytes original{'f','o','x'};
    const WaveformSettings sending{std::nullopt,18323326929975298664ULL,{},detail::WireNonce{7,49,28,5,61}};
    auto receiving=sending;
    receiving.nonce.reset();
    auto encoder=testing::deterministic_encoder(p,std::nullopt,byte_source(original),seed,SourceEncoding::raw);
    Transmitter tx(p,[&](auto bits){return encoder.next_interval(bits);},{},sending);
    const auto loss_first=(preamble_symbols(p)-1-p.ofdm_training_blocks)*p.ofdm_fft_size;
    const auto loss_count=2ULL*p.ofdm_fft_size;
    std::uint64_t emitted=0,muted=0;
    SimulationChannel channel(p,effects,[&](std::span<std::complex<float>> output) {
        const auto count=tx.read_analytic(output);
        const auto start=std::max<std::uint64_t>(emitted,loss_first);
        const auto end=std::min<std::uint64_t>(emitted+count,loss_first+loss_count);
        if(start<end) {
            std::ranges::fill(output.subspan(start-emitted,end-start),std::complex<float>{});
            muted+=end-start;
        }
        emitted+=count;
        return count;
    });
    StreamDecoder decoder(p,std::nullopt);
    Receiver rx(p,[&](auto bits,bool feedback){return decoder.push_interval(bits,feedback);},
        {},{},{},assumptions,{},ReceiverInputModel::unknown,receiving);
    std::array<float,1200> pcm{};
    while(const auto count=channel.read(pcm)) {
        rx.push(std::span<const float>(pcm).first(count));
        if(rx.progress().physical_complete)break;
    }
    require(muted==loss_count&&rx.progress().acquired&&rx.progress().physical_complete,
        "Bulk OFDM lost an otherwise valid transmission after the first opening pair was erased");
    require(!decoder.result(),"Bulk opening outage exposed a provisional source");
    rx.finish();
    decoder.finish(rx.progress().physical_complete);
    const auto result=decoder.result();
    require(result&&std::ranges::equal(result->bytes(),original)&&decoder.snapshot().failed_cycles==0,
        "Bulk OFDM did not recover the exact source after the opening outage");
}

void bulk_origin_step(int displacement,BulkOriginSite site,bool wrong_terminal=false,
                      BulkOriginProfile variant=BulkOriginProfile::tested,double outside_noise_gain=0.) {
    SimulationSettings effects;
    effects.baseband_ppm=100.;
    effects.seed=1901U+static_cast<unsigned>(std::abs(displacement));
    const auto ssb=variant==BulkOriginProfile::ssb_high;
    if(ssb) {
        effects.delay_ms=.5;
        effects.doppler_hz=.1;
        effects.spread_evolution=SpreadEvolution::gaussian;
    }
    const auto assumptions=channel_assumptions(effects);
    const auto tested=resolve_snr_preset(Channel::acoustic,25.,assumptions);
    const auto generous=variant==BulkOriginProfile::generous_10;
    const auto wire=variant==BulkOriginProfile::wire;
    const bool short_geometry=variant==BulkOriginProfile::short_tested||variant==BulkOriginProfile::bulk_short_tested||
        variant==BulkOriginProfile::short_uninterleaved_tested;
    auto p=wire?wire_ofdm_fixture():short_geometry?
        resolve_snr_preset(Channel::acoustic_short,22.,assumptions).profile:
        generous?resolve_generous_snr_preset(tested,10.,20,assumptions).profile:tested.profile;
    if(ssb) {
        const auto reference=resolve_snr_preset(Channel::ssb,62.,assumptions);
        p=resolve_generous_snr_preset(reference,40.,0,assumptions).profile;
        require(p.constellation==64&&p.ofdm_long_delay&&p.ofdm_pilot_stride==4,
            "SSB origin-step fixture lost its high-order OFDM geometry");
    }
    if(variant==BulkOriginProfile::bulk_short_tested) {
        p.channel=Channel::acoustic;
        p.short_acoustic_waveform=true;
    }
    if(variant==BulkOriginProfile::short_uninterleaved_tested)p.ofdm_interleaved=false;
    if(variant==BulkOriginProfile::tested)p.ofdm_interleaved=false;
    if(variant==BulkOriginProfile::narrow_nonce_boundary) {
        const auto first=static_cast<std::size_t>(std::ceil(p.ofdm_low_hz*p.ofdm_fft_size/p.sample_rate));
        p.ofdm_interleaved=false;
        p.ofdm_pilot_stride=19;
        p.ofdm_high_hz=static_cast<double>(first+5404)*p.sample_rate/p.ofdm_fft_size;
    }
    if(wire)require(p.channel==Channel::wire&&p.acoustic_ofdm&&p.ofdm_fft_size==32768,
        "Cable origin-step fixture lost its stationary OFDM geometry");
    require(wire||ssb||(short_geometry&&p.ofdm_fft_size==8192)||
        (p.channel==Channel::acoustic&&p.ofdm_fft_size==32768&&
         p.interleave_depth==(generous?4:16)&&p.code_rate==CodeRate::half&&
         p.ofdm_interleaved==(generous||variant==BulkOriginProfile::tested_interleaved)),
        "Acoustic origin-step fixture lost its stationary Auto geometry");
    effects.noise_dbm_hz=30.+10.*std::log10(effects.transmit_watts)-effects.path_loss_db-
        (wire?62.:ssb?36.:short_geometry?22.:25.)-
        10.*std::log10(expected_snr_reference_band(p.channel).bandwidth_hz());
    const auto key=fast_test::key(datapump::Bytes(32,0x37));
    const WaveformSettings sending{key,196031,{},detail::WireNonce{7,49,28,5,61}};
    auto receiving=sending;receiving.nonce.reset();
    std::mt19937 random(1901);
    datapump::Bytes original(short_geometry||variant==BulkOriginProfile::narrow_nonce_boundary?1024:
        ssb?16384:32768);
    for(auto& byte:original)byte=static_cast<std::uint8_t>(random());
    auto encoder=testing::deterministic_encoder(p,key,byte_source(original),1901);
    Transmitter tx(p,[&](std::span<std::uint8_t> bits){return encoder.next_interval(bits);},{},sending);
    const auto plan=estimate_transmission(p,true,original.size());
    const auto intervals=cycle_intervals(p);
    const auto cycle=transmission_samples(p,2*intervals)-transmission_samples(p,intervals);
    const auto frame=site==BulkOriginSite::terminal?transmission_samples(p,plan.intervals)-p.ofdm_fft_size:
        preamble_symbols(p)*p.ofdm_fft_size+cycle-p.ofdm_fft_size;
    // Move the held opening or nonce after the earlier channel/clock fit.
    // Move the late DATA tile well before the next known frame marker.
    const auto change=[&] {
        switch(site) {
        case BulkOriginSite::held_opening:
            return static_cast<std::uint64_t>(preamble_symbols(p)-2)*p.ofdm_fft_size;
        case BulkOriginSite::nonce:
            return static_cast<std::uint64_t>(preamble_symbols(p)-1)*p.ofdm_fft_size;
        case BulkOriginSite::late_data:
            if(wire)return static_cast<std::uint64_t>((preamble_symbols(p)+3)*p.ofdm_fft_size+cycle);
            return static_cast<std::uint64_t>((preamble_symbols(p)+8)*p.ofdm_fft_size+cycle+p.ofdm_fft_size/4);
        default:
            return static_cast<std::uint64_t>(frame-p.ofdm_fft_size/4);
        }
    }();
    auto foreign=sending;foreign.nonce=detail::WireNonce{7,49,28,5,62};
    auto foreign_left=plan.intervals;
    Transmitter other(p,[&](std::span<std::uint8_t> bits) {
        if(!foreign_left)return false;
        --foreign_left;std::ranges::fill(bits,0);return true;
    },{},foreign);
    std::uint64_t emitted=0;
    SimulationChannel channel(p,effects,[&](std::span<std::complex<float>> out) {
        const auto count=tx.read_analytic(out);
        if(wrong_terminal) {
            std::vector<std::complex<float>> foreign_pcm(out.size());
            require(other.read_analytic(foreign_pcm)==count,"wrong-terminal fixture lost its common schedule");
            const auto begin=static_cast<std::size_t>(std::min<std::uint64_t>(count,frame>emitted?frame-emitted:0));
            std::ranges::copy(std::span(foreign_pcm).subspan(begin,count-begin),out.begin()+static_cast<std::ptrdiff_t>(begin));
        }
        emitted+=count;return count;
    });
    StreamDecoder decoder(p,key);
    Receiver rx(p,[&](std::span<const float> bits,bool feedback){return decoder.push_interval(bits,feedback);},
        {},{},{},assumptions,{},ReceiverInputModel::unknown,receiving);
    std::array<float,1200> pcm{};
    std::uint64_t input=0;
    std::size_t discarded=0;
    bool changed=false;
    std::mt19937 noise_random(761207);
    std::normal_distribution<double> noise(0.,reference_noise_sigma(p,25.));
    double colored_noise=0.;
    while(const auto count=channel.read(pcm)) {
        if(outside_noise_gain>0.)for(std::size_t i=0;i<count;++i) {
            colored_noise=.9*colored_noise+.1*noise(noise_random);
            pcm[i]+=static_cast<float>(outside_noise_gain*colored_noise*
                std::cos(2.*std::numbers::pi*22000.*(input+i)/p.sample_rate));
        }
        auto samples=std::span<const float>(pcm).first(count);
        if(!changed&&input+count>change) {
            const auto prefix=static_cast<std::size_t>(change-input);
            rx.push(samples.first(prefix));samples=samples.subspan(prefix);
            changed=true;
            if(displacement>0)rx.push(std::vector<float>(static_cast<std::size_t>(displacement)));
            else discarded=static_cast<std::size_t>(-displacement);
        }
        const auto skip=std::min(discarded,samples.size());
        discarded-=skip;
        rx.push(samples.subspan(skip));
        input+=count;
        if(rx.progress().physical_complete)break;
        if(wrong_terminal&&input>frame+2*p.ofdm_fft_size)break;
    }
    if(wrong_terminal) {
        // A long interleaved cycle may still be buffered when the terminal
        // is replaced; require real prior DATA rather than an acquisition failure.
        require(changed&&rx.progress().acquired&&rx.progress().intervals>plan.intervals/2&&
            (!short_geometry||rx.progress().intervals==plan.intervals)&&
            !rx.progress().physical_complete&&!decoder.result(),
            "a foreign-nonce terminal passed wide alignment or released a provisional source");
        rx.finish();decoder.finish(false);
        require(!decoder.result(),"EOF accepted a foreign-nonce terminal");
        return;
    }
    require(changed&&discarded==0&&rx.progress().physical_complete&&rx.progress().intervals==plan.intervals,
        "Bulk origin step lost its fixed DATA schedule or physical terminal");
    require(!decoder.result(),"Bulk origin step exposed a provisional source");
    rx.finish();decoder.finish(rx.progress().physical_complete);
    const auto result=decoder.result();
    if(ssb)std::cout<<"SSB origin step "<<displacement<<" samples, decoded "
        <<(result?result->bytes().size():0)<<" bytes, failed frames "<<decoder.snapshot().ldpc_failed_frames<<'\n';
    require(result&&result->authenticated()&&std::ranges::equal(result->bytes(),original)&&
        decoder.snapshot().failed_cycles==0,"Bulk origin step failed its exact authenticated source");
}

void bulk_room_transfer(BulkRoomCase scenario) {
    constexpr double tested_snr=25.;
    constexpr unsigned stress_loss_percent=26;
    const bool changed_response=scenario==BulkRoomCase::changed_response;
    const bool spectral_loss=scenario==BulkRoomCase::spectral_loss_gap;
    const unsigned seed=spectral_loss?841:changed_response?772:771;
    SimulationSettings effects;
    effects.baseband_ppm=100.;
    effects.baseband_phase_rad_sqrt_s=.5*std::numbers::pi/180.;
    effects.seed=seed;
    const auto declaration=channel_assumptions(effects);
    const auto p=resolve_snr_preset(Channel::acoustic,tested_snr,declaration).profile;
    require(p.acoustic_ofdm&&p.ofdm_fft_size==32768&&p.interleave_depth==16&&p.code_rate==CodeRate::half,
        "Bulk interruption fixture lost the half-rate Auto coding cycle");
    const auto reference=expected_snr_reference_band(Channel::acoustic).bandwidth_hz();
    // Keep the Generous 20 dB noise budget while widening the notch from 20% to 26%.
    const auto budget=generous_budget(p,20.,0);
    const auto lost_carriers=(budget.total_carriers*stress_loss_percent+99)/100;
    const auto surviving=1.-static_cast<double>(lost_carriers)/budget.total_carriers;
    effects.noise_dbm_hz=30.+10.*std::log10(effects.transmit_watts)-effects.path_loss_db-
        (spectral_loss?budget.design_snr_db:tested_snr)-10.*std::log10(reference);
    if(spectral_loss)*effects.noise_dbm_hz+=10.*std::log10(surviving);

    const auto key=fast_test::key(datapump::Bytes(32,0x37));
    const WaveformSettings sending{key,193373U+3U*seed,{},detail::WireNonce{41,17,32,61,6}};
    auto receiving=sending;
    receiving.nonce.reset();
    std::mt19937 random(seed+11);
    datapump::Bytes original(200000);
    for(auto& byte:original)byte=static_cast<std::uint8_t>(random());
    auto encoder=testing::deterministic_encoder(p,key,byte_source(original),seed+1023);
    Transmitter tx(p,[&](std::span<std::uint8_t> bits){return encoder.next_interval(bits);},{},sending);
    const auto plan=estimate_transmission(p,true,original.size());
    const auto intervals=cycle_intervals(p);
    const auto cycle_samples=transmission_samples(p,2*intervals)-transmission_samples(p,intervals);
    const auto refresh=preamble_symbols(p)*p.ofdm_fft_size+2*cycle_samples-p.ofdm_fft_size;
    const auto first_source_tile=preamble_symbols(p)*p.ofdm_fft_size+cycle_samples;
    // A start late in the third tile intersects six DATA tiles without
    // losing a refresh. The boundary control separately covers both cycles.
    const auto loss_start=spectral_loss?first_source_tile+(276ULL*p.ofdm_fft_size+50)/100:
        refresh-9*p.ofdm_fft_size/8;
    const auto loss_samples=changed_response?0ULL:3ULL*p.sample_rate;
    const auto loss_end=loss_start+loss_samples;
    require(loss_end<transmission_samples(p,plan.intervals)-cycle_samples,
        "Bulk interruption fixture lacks valid DATA after the gap");

    const auto low=occupied_lower_hz(p),high=occupied_upper_hz(p);
    // Match the maintained upper-band Blackman notch. The reference pulse
    // includes 100 Hz on either side, so remove that expansion for this channel.
    auto notch=fast_test::ofdm_reference_pulse(p.sample_rate,low+surviving*(high-low)+100.,
        .45*p.sample_rate-100.);
    std::ranges::transform(notch,notch.begin(),[](double coefficient){return -coefficient;});
    notch[notch.size()/2]+=1.;
    std::array<std::complex<float>,2*notch.size()> history{};
    std::size_t cursor=0,tail=spectral_loss?notch.size()-1:0;
    std::uint64_t emitted=0,muted=0;
    SimulationChannel channel(p,effects,[&](std::span<std::complex<float>> output) {
        auto count=tx.read_analytic(output);
        const auto start=std::max<std::uint64_t>(emitted,loss_start);
        const auto end=std::min<std::uint64_t>(emitted+count,loss_end);
        if(start<end) {
            std::ranges::fill(output.subspan(start-emitted,end-start),std::complex<float>{});
            muted+=end-start;
        }
        emitted+=count;
        if(spectral_loss) {
            if(!count) {
                count=std::min(tail,output.size());
                std::ranges::fill(output.first(count),std::complex<float>{});
                tail-=count;
            }
            for(auto& sample:output.first(count)) {
                history[cursor+notch.size()]=history[cursor]=sample;
                sample={};
                for(std::size_t i=0;i<notch.size();++i)
                    sample+=static_cast<float>(notch[i])*history[cursor+1+i];
                if(++cursor==notch.size())cursor=0;
            }
        }
        return count;
    });
    StreamDecoder decoder(p,key);
    Receiver rx(p,[&](std::span<const float> bits,bool feedback){return decoder.push_interval(bits,feedback);},
        {},{},{},declaration,{},ReceiverInputModel::unknown,receiving);
    std::array<float,1200> pcm{};
    std::array<float,577> echo{};
    std::size_t echo_position=0;
    std::uint64_t received=0;
    const auto response_change=refresh-13*p.ofdm_fft_size;
    while(const auto count=channel.read(pcm)) {
        if(changed_response||spectral_loss)for(auto& sample:std::span(pcm).first(count)) {
            echo[echo_position]=sample;
            const auto gain=changed_response?(received>=response_change?1.25:.3):1.;
            const auto early=changed_response?.65:.45;
            const auto late=changed_response?.38:.22;
            sample=static_cast<float>(sample+gain*(early*echo[(echo_position+577-192)%577]-
                late*echo[(echo_position+1)%577]));
            echo_position=(echo_position+1)%577;
            ++received;
        }
        rx.push(std::span<const float>(pcm).first(count));
        if(rx.progress().physical_complete)break;
    }
    const auto terminal=rx.physical_completion_input_tick();
    const auto quiet=channel.report().quiet_start_sample;
    require(muted==loss_samples&&rx.progress().acquired&&
        (changed_response||p.ofdm_interleaved||rx.progress().erased_intervals>0)&&
        rx.progress().intervals==plan.intervals&&rx.progress().physical_complete&&terminal&&quiet&&
        *terminal<=*quiet+p.sample_rate,"Bulk interruption displaced the fixed DATA schedule or terminal");
    require(!decoder.result(),"Bulk exposed a source before committing physical completion");
    rx.finish();
    decoder.finish(rx.progress().physical_complete);
    const auto result=decoder.result();
    require(result&&result->authenticated()&&std::ranges::equal(result->bytes(),original)&&
        decoder.snapshot().failed_cycles==0,"Bulk did not recover the interrupted or changed acoustic path");
}

struct SpreadCase {
    Channel channel;
    double expected_snr;
    double delay_ms;
    double doppler_hz;
    unsigned fft_size;
    unsigned memory_samples;
    CodeRate rate;
    unsigned interleave_depth=2;
    unsigned pilot_stride=4;
    bool explicit_ofdm=false;
};

constexpr SpreadCase short_stationary{Channel::acoustic_short,20.,4.,0.,2048,512,CodeRate::half};
constexpr SpreadCase bulk_stationary{Channel::acoustic,25.,12.,0.,8192,2048,CodeRate::two_thirds};
constexpr SpreadCase slow_moving{Channel::acoustic_short,20.,1.,.5,4096,256,CodeRate::half};
constexpr SpreadCase faster_moving{Channel::acoustic_short,20.,2.,1.,2048,256,CodeRate::half};
constexpr SpreadCase bulk_moving{Channel::acoustic,25.,2.,1.,2048,256,CodeRate::half,2,4,true};
constexpr SpreadCase bulk_slow_moving{Channel::acoustic,25.,2.,.5,8192,4096,CodeRate::three_quarters,1,2};
constexpr SpreadCase short_wider_moving{Channel::acoustic_short,20.,3.,1.5,4096,512,CodeRate::half,8,2};
constexpr SpreadCase short_long_echo{Channel::acoustic_short,22.,35.,.5,8192,4096,CodeRate::half,2,2};
constexpr SpreadCase bulk_long_echo{Channel::acoustic,25.,35.,.5,8192,4096,CodeRate::half,1,2};
constexpr SpreadCase short_long_echo_margin{Channel::acoustic_short,22.,42.,.6,8192,4096,CodeRate::half,2,2};
constexpr SpreadCase bulk_long_echo_margin{Channel::acoustic,25.,42.,.6,8192,4096,CodeRate::half,1,2};

SimulationSettings spread_effects(const SpreadCase& link,unsigned seed) {
    SimulationSettings effects;
    effects.delay_ms=link.delay_ms;
    effects.doppler_hz=link.doppler_hz;
    effects.baseband_ppm=100.;
    effects.baseband_phase_rad_sqrt_s=.5*std::numbers::pi/180.;
    effects.seed=seed;
    // Expected SNR uses the configured reference band throughout the stream.
    const auto bandwidth=expected_snr_reference_band(link.channel).bandwidth_hz();
    effects.noise_dbm_hz=30.+10*std::log10(effects.transmit_watts)-effects.path_loss_db-
        link.expected_snr-10*std::log10(bandwidth);
    return effects;
}

Profile resolved_spread_profile(const SpreadCase& link,const ChannelAssumptions& declaration) {
    const auto explicit_profile=link.explicit_ofdm?
        spread_acoustic_ofdm_profile(link.channel,link.expected_snr,declaration):std::nullopt;
    require(!link.explicit_ofdm||explicit_profile.has_value(),"declared spread lost its explicit OFDM profile");
    const auto p=explicit_profile?*explicit_profile:resolve_snr_preset(link.channel,link.expected_snr,declaration).profile;
    require(p.channel==link.channel&&p.acoustic_ofdm&&p.extended_training&&p.constellation==4&&
        p.code_rate==link.rate&&p.interleave_depth==link.interleave_depth&&p.ofdm_pilot_stride==link.pilot_stride&&
        p.ofdm_fft_size==link.fft_size&&
        p.ofdm_receiver_memory_samples==link.memory_samples,
        "declared spread did not use its qualified OFDM profile");
    return p;
}

enum class PreambleLoss { none, opening_pair, both_early_pairs, first_three_nonce_tiles };

void spread_message(const SpreadCase& link,unsigned seed,std::size_t bytes,bool omit_terminal=false,
                    PreambleLoss loss=PreambleLoss::none) {
    const auto effects=spread_effects(link,seed);
    const auto declaration=channel_assumptions(effects);
    const auto p=resolved_spread_profile(link,declaration);
    const auto key=fast_test::key(datapump::Bytes(32,0x48));
    const WaveformSettings sending{key,193373,{},detail::WireNonce{41,17,32,61,6}};
    auto receiving=sending;
    receiving.nonce.reset();
    std::mt19937 random(seed);
    datapump::Bytes original(bytes);
    for(auto& byte:original)byte=static_cast<std::uint8_t>(random());
    auto encoder=testing::deterministic_encoder(p,key,byte_source(original),seed);
    Transmitter tx(p,[&](std::span<std::uint8_t> bits){return encoder.next_interval(bits);},{},sending);
    const auto plan=estimate_transmission(p,true,original.size());
    const auto complete_samples=transmission_samples(p,plan.intervals);
    const auto source_limit=omit_terminal?complete_samples-p.ofdm_fft_size:complete_samples;
    require(loss==PreambleLoss::none||p.ofdm_long_delay,"invalid long-delay preamble outage fixture");
    require(loss!=PreambleLoss::both_early_pairs||
        uses_fast_acoustic_opening(p)||(p.channel==Channel::acoustic&&p.ofdm_training_blocks==16),
        "invalid late-pair opening outage fixture");
    const auto nonce_start=acoustic_ofdm::preamble_symbols(p)-6;
    const auto block_size=p.ofdm_fft_size;
    const auto lost_opening=loss==PreambleLoss::opening_pair||loss==PreambleLoss::both_early_pairs;
    const auto loss_start=(lost_opening?nonce_start-p.ofdm_training_blocks:nonce_start)*block_size;
    const auto lost_tiles=loss==PreambleLoss::both_early_pairs?4:loss==PreambleLoss::opening_pair?2:
        loss==PreambleLoss::first_three_nonce_tiles?3:0;
    const auto loss_end=loss_start+lost_tiles*block_size;
    std::uint64_t emitted=0;
    SimulationChannel channel(p,effects,[&](std::span<std::complex<float>> out) {
        const auto capacity=std::min<std::uint64_t>(out.size(),source_limit-emitted);
        const auto count=tx.read_analytic(out.first(capacity));
        const auto start=std::max<std::uint64_t>(emitted,loss_start);
        const auto end=std::min<std::uint64_t>(emitted+count,loss_end);
        if(start<end)std::ranges::fill(out.subspan(start-emitted,end-start),std::complex<float>{});
        emitted+=count;
        return count;
    });
    if(omit_terminal)channel.reserve_quiet_observation(2ULL*p.sample_rate);
    StreamDecoder decoder(p,key);
    Receiver rx(p,[&](std::span<const float> bits,bool feedback){return decoder.push_interval(bits,feedback);},
        {},{},{},declaration,{},ReceiverInputModel::unknown,receiving);
    std::array<float,256> pcm{};
    std::uint64_t received=0;
    while(const auto count=channel.read(pcm)) {
        rx.push(std::span<const float>(pcm).first(count));
        received+=count;
        if(rx.progress().physical_complete)break;
    }
    const auto& report=channel.report();
    const auto bandwidth=expected_snr_reference_band(link.channel).bandwidth_hz();
    require(report.cn0_db_hz&&std::abs(*report.cn0_db_hz-10*std::log10(bandwidth)-link.expected_snr)<1e-9&&
        report.spread_delay_ms==link.delay_ms&&report.spread_doppler_hz==link.doppler_hz,
        "simulation did not apply the declared spread and reference-band SNR");
    require(emitted==source_limit&&rx.progress().acquired&&rx.progress().intervals==plan.intervals,
        "adapted OFDM receiver did not process all scheduled source intervals");
    const auto complete=rx.progress().physical_complete;
    const auto completion=rx.physical_completion_input_tick();
    if(omit_terminal) {
        require(report.quiet_start_sample&&received>=*report.quiet_start_sample+p.sample_rate/2,
            "missing-terminal simulation did not deliver usable post-waveform observations");
        require(!complete&&!completion,"quiet without an OFDM terminal authorized delivery");
    } else {
        require(complete&&completion&&*completion<=received&&
            received<=report.quiet_start_sample.value_or(received)+p.sample_rate,
            "OFDM did not report completion within receiver lookahead");
    }
    require(!decoder.result(),"decoder published OFDM content before physical completion was committed");
    rx.finish();
    require(rx.progress().physical_complete==complete&&rx.physical_completion_input_tick()==completion,
        "transport end changed OFDM physical completion");
    decoder.finish(complete);
    const auto result=decoder.result();
    if(omit_terminal) {
        require(!result,"decoder published private content without OFDM physical completion");
    } else {
        const auto state=decoder.snapshot();
        require(result&&state.encrypted&&state.authenticated&&std::ranges::equal(original,result->bytes()),
            "adapted OFDM did not recover the exact authenticated private content");
    }
    std::cout<<"declared_spread delay_ms="<<link.delay_ms<<" doppler_hz="<<link.doppler_hz
        <<" expected_snr="<<link.expected_snr<<" fft="<<p.ofdm_fft_size<<" seed="<<seed
        <<" bytes="<<bytes<<" terminal="<<!omit_terminal<<'\n';
}

void acoustic_worst_weak_tiles() {
    constexpr unsigned seed=1781;
    const auto effects=spread_effects(short_long_echo,seed);
    const auto declaration=channel_assumptions(effects);
    const auto p=resolved_spread_profile(short_long_echo,declaration);
    const datapump::Bytes source{'f','o','x'};
    const WaveformSettings sending{std::nullopt,193373,{},detail::WireNonce{41,17,32,61,6}};
    auto receiving=sending;
    receiving.nonce.reset();
    auto encoder=testing::deterministic_encoder(p,std::nullopt,byte_source(source),seed,SourceEncoding::raw);
    std::size_t intervals=0;
    Transmitter tx(p,[&](std::span<std::uint8_t> bits) {
        if(!encoder.next_interval(bits))return false;
        ++intervals;
        return true;
    },{},sending);
    SimulationChannel channel(p,effects,[&](std::span<std::complex<float>> out) {
        return tx.read_analytic(out);
    },ChannelPurpose::live_playback);
    std::array<float,1024> block{};
    std::vector<float> pcm;
    while(const auto count=channel.read(block))
        pcm.insert(pcm.end(),block.begin(),block.begin()+static_cast<std::ptrdiff_t>(count));

    // Model a weak upper room band and an 8 ms reflection downstream of the
    // declared diffuse playback effects. The upper band retains 5% of its
    // nominal amplitude, with a finite transition centered at 4 kHz.
    constexpr int filter_radius=48;
    constexpr double shelf=.05;
    constexpr std::size_t room_lag=385;
    constexpr double room_echo=.25;
    const auto cutoff=4000./p.sample_rate;
    std::array<double,2*filter_radius+1> transfer{};
    for(int lag=-filter_radius;lag<=filter_radius;++lag) {
        const auto x=std::numbers::pi*lag;
        const auto angle=x/filter_radius;
        const auto window=.42+.5*std::cos(angle)+.08*std::cos(2.*angle);
        transfer[lag+filter_radius]=window*(lag?std::sin(2.*cutoff*x)/x:2.*cutoff);
    }
    const auto sum=std::accumulate(transfer.begin(),transfer.end(),0.);
    for(auto& tap:transfer)tap*=(1.-shelf)/sum;
    transfer[filter_radius]+=shelf;
    std::vector<float> colored(pcm.size());
    for(std::size_t i=filter_radius;i+filter_radius<pcm.size();++i) {
        double value=0.;
        for(std::size_t j=0;j<transfer.size();++j)value+=transfer[j]*pcm[i+j-filter_radius];
        colored[i]=static_cast<float>(value);
    }
    for(std::size_t i=room_lag;i<pcm.size();++i)
        pcm[i]=static_cast<float>(colored[i]+room_echo*colored[i-room_lag]);

    // Fade most of the second coding cycle and leave the terminal start
    // unfaded. Add independent receiver noise referenced to the preamble.
    const auto n=static_cast<std::size_t>(p.ofdm_fft_size);
    const auto data_start=acoustic_ofdm::preamble_symbols(p)*n;
    const auto fade_end=acoustic_ofdm::transmission_samples(p,intervals)-n/2;
    require(intervals==2*cycle_intervals(p)&&fade_end<=pcm.size()&&data_start<fade_end,
        "Weak-tile fixture did not generate its two fixed coding cycles and tail");
    const auto fade_start=data_start+(fade_end+3*n/2-data_start)/2;
    const auto power_begin=pcm.begin()+static_cast<std::ptrdiff_t>(2*n);
    const auto power_end=pcm.begin()+static_cast<std::ptrdiff_t>(data_start);
    const auto power=std::inner_product(power_begin,power_end,power_begin,0.)/(data_start-2*n);
    const auto bw=expected_snr_reference_band(p.channel).bandwidth_hz();
    const auto sigma=std::sqrt(power*p.sample_rate/(2.*bw*std::pow(10.,short_long_echo.expected_snr/10.)));
    std::mt19937 random(71127);
    std::normal_distribution<double> noise(0.,sigma);
    for(std::size_t i=0;i<pcm.size();++i) {
        const auto fade=i>fade_start&&i<fade_end?std::min(1.,std::min(i-fade_start,fade_end-i)/2400.):0.;
        pcm[i]=static_cast<float>(pcm[i]*(1.-fade*(1.-.65))+noise(random));
    }

    StreamDecoder decoder(p,std::nullopt);
    Receiver rx(p,[&](std::span<const float> bits,bool feedback){return decoder.push_interval(bits,feedback);},
        {},{},{},declaration,{},ReceiverInputModel::unknown,receiving);
    for(std::size_t i=0;i<pcm.size()&&!rx.progress().physical_complete;i+=block.size())
        rx.push(std::span(pcm).subspan(i,std::min(block.size(),pcm.size()-i)));
    const auto terminal=rx.physical_completion_input_tick();
    require(rx.progress().acquired&&rx.progress().intervals==intervals,
        "Weak-tile fixture lost acquisition or an accounted coding interval");
    require(rx.progress().physical_complete&&terminal&&*terminal>=fade_end&&*terminal<=pcm.size(),
        "Weak-tile fixture did not verify the physical terminal");
    require(!decoder.result(),"Weak-tile payload was published without completion");
    rx.finish();decoder.finish(true);
    const auto result=decoder.result();
    require(result&&std::ranges::equal(source,result->bytes()),
        "Useful weak DATA tiles did not recover the exact source");
}

void acoustic_worst_weak_tile_interval_order(bool sustained=false) {
    const auto declaration=channel_assumptions(spread_effects(short_long_echo,82211));
    const auto p=resolved_spread_profile(short_long_echo,declaration);
    const auto intervals=cycle_intervals(p);
    const auto n=static_cast<std::size_t>(p.ofdm_fft_size);
    const WaveformSettings sending{std::nullopt,193373,{},detail::WireNonce{41,17,32,61,6}};
    auto receiving=sending;
    receiving.nonce.reset();
    std::mt19937 random(82211);
    const auto preamble_samples=acoustic_ofdm::preamble_symbols(p)*n;
    const auto cycle_samples=acoustic_ofdm::transmission_samples(p,intervals)-preamble_samples;
    const auto cycles=sustained?90ULL*p.sample_rate/cycle_samples+2:2U;
    std::size_t sent=0;
    Transmitter tx(p,[&](std::span<std::uint8_t> bits) {
        if(sent==cycles*intervals)return false;
        ++sent;
        for(auto& bit:bits)bit=static_cast<std::uint8_t>(random()&1U);
        return true;
    },{},sending);
    std::array<float,1024> chunk{};
    std::vector<float> pcm;
    while(const auto count=tx.read(chunk))
        pcm.insert(pcm.end(),chunk.begin(),chunk.begin()+static_cast<std::ptrdiff_t>(count));

    // Erase the first DATA cycle and its refresh. For the sustained check,
    // each later refresh is also erased so the DATA timings carry continuity.
    require(sent==cycles*intervals&&pcm.size()==acoustic_ofdm::transmission_samples(p,sent),
        "Weak-only fixture did not generate its complete cycles");
    const auto data_start=preamble_samples;
    const auto terminal_start=pcm.size()-n;
    const auto second_start=data_start+cycle_samples;
    std::fill(pcm.begin()+data_start,pcm.begin()+second_start,0.F);
    pcm.resize(terminal_start+4*n);
    if(!sustained)std::fill(pcm.begin()+terminal_start,pcm.end(),0.F);

    // Disturb two fifths of the held-out marker tones in each remaining
    // tile. The small signs disagree while leaving the fit, noise and DATA
    // bins intact. This separates useful DATA evidence from strict lock.
    namespace transform=datapump::modem::detail::search_fft;
    const auto first_bin=static_cast<std::size_t>(std::ceil(p.ofdm_low_hz*n/p.sample_rate));
    const auto last_bin=static_cast<std::size_t>(std::floor(p.ofdm_high_hz*n/p.sample_rate));
    const auto first_verify=first_bin+(1+4-first_bin%4)%4;
    const transform::DoublePlan fft(n);
    std::vector<std::complex<double>> spectrum(n);
    for(auto start=second_start;start<terminal_start;start+=n) {
        if((start-data_start+n)%cycle_samples==0) {
            std::fill_n(pcm.begin()+start,n,0.F);
            continue;
        }
        std::copy_n(pcm.begin()+start,n,spectrum.begin());
        transform::fft(spectrum,false,fft);
        for(auto k=first_verify+4;k<=last_bin;k+=8) {
            if(random()>=2ULL*std::mt19937::max()/5)continue;
            spectrum[k].real(-.3*spectrum[k].real());
            spectrum[n-k]=std::conj(spectrum[k]);
        }
        if(sustained) {
            // Vary the per-tile phase slope enough to suppress adjacent
            // raw-grid correlation while staying inside the channel fit.
            const auto shift=(start/n)%2?173:-173;
            const auto step=std::polar(1.,-2.*std::numbers::pi*shift/n);
            auto phase=step;
            for(std::size_t k=1;k<n/2;++k) {
                spectrum[k]*=phase;
                spectrum[n-k]=std::conj(spectrum[k]);
                phase*=step;
            }
        }
        transform::fft(spectrum,true,fft);
        for(std::size_t i=0;i<n;++i)pcm[start+i]=static_cast<float>(spectrum[i].real());
    }

    std::vector<std::size_t> nonzero;
    Receiver rx(p,[&](std::span<const float> bits,bool)->std::optional<ValidatedCapacityCycle> {
        nonzero.push_back(std::ranges::count_if(bits,[](float bit){return bit!=0;}));
        return {};
    },{},{},{},declaration,{},ReceiverInputModel::unknown,receiving);
    for(std::size_t i=0;i<pcm.size();i+=chunk.size())
        rx.push(std::span(pcm).subspan(i,std::min(chunk.size(),pcm.size()-i)));
    rx.finish();
    const auto report=rx.progress();
    const auto completion=rx.physical_completion_input_tick();
    require(report.acquired,"Weak-only DATA fixture missed training");
    if(sustained) {
        require(terminal_start-data_start>90*p.sample_rate&&report.physical_complete&&
            completion&&*completion>=terminal_start&&*completion<=pcm.size(),
            "Sustained weak DATA was abandoned before its verified terminal");
    } else {
        require(!report.last_present_signal&&!report.physical_complete&&!completion,
            "Weak-only DATA incorrectly produced strong lock telemetry or completed the transfer");
    }
    require(nonzero.size()==cycles*intervals&&report.erased_intervals==intervals&&
        std::ranges::all_of(std::span(nonzero).first(intervals),[](auto count){return count==0;})&&
        std::ranges::all_of(std::span(nonzero).subspan(intervals),[](auto count){return count>0;}),
        "An earlier erased cycle was not reported before the weak-only DATA cycle");
}

void spread_continuation_after_missing_marker() {
    const auto effects=spread_effects(slow_moving,417);
    const auto declaration=channel_assumptions(effects);
    const auto p=resolved_spread_profile(slow_moving,declaration);
    const auto make_signal=[&](std::size_t cycles) {
        std::mt19937 encoder(937741);
        std::size_t left=cycles*cycle_intervals(p);
        Transmitter tx(p,[&](std::span<std::uint8_t> out) {
            if(!left)return false;
            --left;
            for(auto& bit:out)bit=static_cast<std::uint8_t>(encoder()&1);
            return true;
        },{},fixed_waveform);
        std::array<std::complex<float>,4096> chunk{};
        std::vector<std::complex<float>> signal;
        while(const auto count=tx.read_analytic(chunk))
            signal.insert(signal.end(),chunk.begin(),chunk.begin()+static_cast<std::ptrdiff_t>(count));
        return signal;
    };
    const auto block=p.ofdm_fft_size;
    const auto ended=make_signal(1);
    auto continued=make_signal(8);
    interrupt_ofdm_continuation(ended.size(),continued,block);
    const auto check=[&](std::span<const std::complex<float>> signal,bool expect_complete) {
        std::size_t position=0;
        SimulationChannel channel(p,effects,[&](std::span<std::complex<float>> out) {
            const auto count=std::min(out.size(),signal.size()-position);
            std::copy_n(signal.begin()+static_cast<std::ptrdiff_t>(position),count,out.begin());
            position+=count;
            return count;
        });
        std::size_t delivered=0;
        Receiver rx(p,[&](std::span<const float>,bool)->std::optional<ValidatedCapacityCycle>{
            ++delivered;return {};
        },{},{},{},declaration,{},ReceiverInputModel::unknown,fixed_waveform);
        std::array<float,256> pcm{};
        while(const auto count=channel.read(pcm))rx.push(std::span<const float>(pcm).first(count));
        const auto completion=rx.physical_completion_input_tick();
        const auto quiet_start=channel.report().quiet_start_sample;
        require(rx.progress().acquired&&quiet_start&&position==signal.size(),
            "spread continuation fixture did not process the full native stream");
        if(expect_complete) {
            require(rx.progress().physical_complete&&completion&&*completion<=*quiet_start+p.sample_rate,
                "control stream did not validate the terminal used in the continuation fixture");
        } else {
            require(delivered>cycle_intervals(p)&&!rx.progress().physical_complete&&!completion,
                "spread receiver failed to retain later on-calendar DATA across an interruption");
        }
    };
    // Compare the valid closing marker against an interrupted, ongoing stream
    // at the same schedule coordinate.
    check(ended,true);
    check(continued,false);
}

void preset_terminal_contract(Channel channel,double expected_snr) {
    const auto p=resolve_snr_preset(channel,expected_snr).profile;
    require(p.channel==channel&&p.acoustic_ofdm,
        "terminal regression did not use the selected channel's OFDM profile");
    // Use this same real-PCM noise density for training, DATA and quiet.
    terminal_completion_contract(p,reference_noise_sigma(p,expected_snr));
}
}

int main(int argc,char** argv) {try {
    unsigned failed=0,executed=0;
    const auto run=[&](const char* name,const std::function<void()>& test) {
        if(argc>1&&std::string_view(argv[1])!=name)return;
        ++executed;
        try {test();}
        catch(const std::exception& error) {++failed;std::cerr<<name<<": "<<error.what()<<'\n';}
    };
    run("auto0_echo_rejected",[]{reject_diffuse_echo(0);});
    run("auto3_echo_rejected",[]{reject_diffuse_echo(3);});
    run("auto3_common_timing_step",[]{const Fixture three(3);continuing_signal(three,{16,0},"auto3_common_timing_step");});
    run("auto0_clock",[]{const Fixture zero(0);continuing_signal(zero,{0,100},"auto0_clock");});
    run("muted_block_positions",[]{const Fixture three(3);muted_block_positions(three);});
    run("terminal_commits_final_erasures",[]{const Fixture three(3);terminal_commits_final_erasures(three);});
    run("corrupted_acquisition",[]{const Fixture three(3);rejected_acquisition(three);});
    run("corrupted_fallback_acquisition",[]{const Fixture three(3);rejected_acquisition(three,true);});
    run("wire_corrupted_acquisition",[]{
        const Fixture wire(62.,wire_ofdm_fixture());
        rejected_acquisition(wire);
    });
    run("bulk_nonce_fade",[]{bulk_nonce_fade();});
    run("bulk_nonce_over_budget",[]{bulk_nonce_fade(true);});
    run("noise_only",[]{const Fixture zero(0);noise_only(zero);});
    run("preamble_duration_contract",preamble_duration_contract);
    run("prefix_free_ciphertext_tiles",prefix_free_ciphertext_tiles);
    run("terminal_completion_contract",[]{terminal_completion_contract(fixture_profile(0));});
    run("acoustic_terminal_echo_contract",acoustic_terminal_echo_contract);
    run("uncoupled_noise_does_not_enlarge_quiet_limits",uncoupled_noise_does_not_enlarge_quiet_limits);
    run("valid_continuation_after_missing_marker",valid_continuation_after_missing_marker);
    run("bulk_opening_pair_outage",bulk_opening_pair_outage);
    run("short_held_opening_origin_step",[]{
        bulk_origin_step(48,BulkOriginSite::held_opening,false,BulkOriginProfile::short_tested);
        bulk_origin_step(-500,BulkOriginSite::held_opening,false,BulkOriginProfile::short_tested);
    });
    run("short_nonce_origin_step",[]{
        bulk_origin_step(-48,BulkOriginSite::nonce,false,BulkOriginProfile::short_tested);
        bulk_origin_step(500,BulkOriginSite::nonce,false,BulkOriginProfile::short_tested);
    });
    run("short_uninterleaved_nonce_origin_step",[]{
        bulk_origin_step(-48,BulkOriginSite::nonce,false,BulkOriginProfile::short_uninterleaved_tested);
        bulk_origin_step(500,BulkOriginSite::nonce,false,BulkOriginProfile::short_uninterleaved_tested);
    });
    run("short_data_origin_step",[]{
        for(const int displacement:{48,-48,500,-500})
            bulk_origin_step(displacement,BulkOriginSite::late_data,false,BulkOriginProfile::short_tested);
    });
    run("bulk_short_data_origin_step",[]{
        for(const int displacement:{500,-500})
            bulk_origin_step(displacement,BulkOriginSite::late_data,false,BulkOriginProfile::bulk_short_tested);
    });
    run("short_origin_foreign_terminal",[]{
        bulk_origin_step(500,BulkOriginSite::terminal,true,BulkOriginProfile::short_tested);
    });
    run("bulk_held_opening_origin_step",[]{
        bulk_origin_step(48,BulkOriginSite::held_opening);
        bulk_origin_step(-1200,BulkOriginSite::held_opening);
    });
    run("bulk_outside_noise",[]{bulk_origin_step(0,BulkOriginSite::frame,false,BulkOriginProfile::tested,80.);});
    run("bulk_nonce_origin_step",[]{
        bulk_origin_step(1200,BulkOriginSite::nonce);
        bulk_origin_step(-2048,BulkOriginSite::nonce);
    });
    run("bulk_interleaved_nonce_origin_step",[]{
        bulk_origin_step(1200,BulkOriginSite::nonce,false,BulkOriginProfile::tested_interleaved);
        bulk_origin_step(-2048,BulkOriginSite::nonce,false,BulkOriginProfile::tested_interleaved);
    });
    run("wire_nonce_origin_step",[]{
        bulk_origin_step(500,BulkOriginSite::nonce,false,BulkOriginProfile::wire);
    });
    run("wire_data_origin_alias",[]{
        // A full fitting-comb period is indistinguishable there. The
        // staggered held markers must repair it during the DATA cycle.
        bulk_origin_step(1024,BulkOriginSite::late_data,false,BulkOriginProfile::wire);
    });
    run("wire_origin_foreign_terminal",[]{
        bulk_origin_step(500,BulkOriginSite::terminal,true,BulkOriginProfile::wire);
    });
    run("narrow_nonce_boundary_origin_step",[]{
        bulk_origin_step(1200,BulkOriginSite::nonce,false,BulkOriginProfile::narrow_nonce_boundary);
        bulk_origin_step(-2048,BulkOriginSite::nonce,false,BulkOriginProfile::narrow_nonce_boundary);
    });
    run("bulk_data_origin_plus1200",[]{bulk_origin_step(1200,BulkOriginSite::late_data);});
    run("bulk_data_origin_minus1200",[]{bulk_origin_step(-1200,BulkOriginSite::late_data);});
    run("bulk_data_origin_even_alias",[]{bulk_origin_step(2048,BulkOriginSite::late_data);});
    run("ssb_ofdm_data_origin_step",[]{
        for(const auto displacement:{660,-660,1548,-1548})
            bulk_origin_step(displacement,BulkOriginSite::late_data,false,BulkOriginProfile::ssb_high);
    });
    run("bulk_generous_data_origin",[] {
        bulk_origin_step(1200,BulkOriginSite::late_data,false,BulkOriginProfile::generous_10);
    });
    run("bulk_origin_forward_alias",[]{bulk_origin_step(3072,BulkOriginSite::frame);});
    run("bulk_origin_backward_fraction",[]{bulk_origin_step(-1417,BulkOriginSite::frame);});
    run("bulk_terminal_even_alias",[]{bulk_origin_step(2048,BulkOriginSite::terminal);});
    run("bulk_wrong_terminal_domain",[]{bulk_origin_step(2048,BulkOriginSite::terminal,true);});
    run("bulk_interleaved_wrong_terminal_domain",[]{
        bulk_origin_step(2048,BulkOriginSite::terminal,true,BulkOriginProfile::tested_interleaved);
    });
    run("bulk_generous_origin_forward",[]{bulk_origin_step(3072,BulkOriginSite::frame,false,BulkOriginProfile::generous_10);});
    run("bulk_generous_origin_backward",[]{bulk_origin_step(-1417,BulkOriginSite::frame,false,BulkOriginProfile::generous_10);});
    run("bulk_generous_wrong_terminal",[]{bulk_origin_step(2048,BulkOriginSite::terminal,true,BulkOriginProfile::generous_10);});
    run("bulk_data_boundary_gap",[]{bulk_room_transfer(BulkRoomCase::boundary_gap);});
    run("bulk_changed_room_response",[]{bulk_room_transfer(BulkRoomCase::changed_response);});
    run("bulk_spectral_loss_gap",[]{bulk_room_transfer(BulkRoomCase::spectral_loss_gap);});
    run("stationary_room_file",stationary_room_file);
    run("colored_short_room_text",[]{colored_short_room_text();});
    run("short_colored_noise",[]{colored_short_room_text(0.,0.,true,false,true,false,{},20.);});
    run("short_low_edge_interleaved",[]{colored_short_room_text(500.,5000.);});
    run("short_high_edge_interleaved",[]{colored_short_room_text(13500.,18000.);});
    run("short_interior_notch_interleaved",[]{colored_short_room_text(4000.,5600.);});
    run("short_high_edge_legacy_order",[]{colored_short_room_text(13500.,18000.,false);});
    run("short_single_tile_fade_comparison",[] {
        const auto interleaved=colored_short_room_text(0.,0.,true,true,false);
        const auto legacy=colored_short_room_text(0.,0.,false,true,false);
        std::cout<<"short_single_tile_fade interleaved_exact="<<interleaved<<" legacy_exact="<<legacy<<'\n';
        require(interleaved,"Interleaved OFDM failed the single DATA tile fade");
    });
    run("short_over_budget_tile_loss",[] {
        const auto exact=colored_short_room_text(0.,0.,true,false,false,true);
        require(!exact,"Short OFDM published a source after every DATA tile was erased");
    });
    run("short_weak_cycle_tiles",short_weak_cycle_tiles);
    run("short_interleaver_coordinates",short_interleaver_coordinates);
    run("declared_stationary_short",[]{spread_message(short_stationary,417,63);});
    run("declared_stationary_bulk",[]{spread_message(bulk_stationary,82763,8192);});
    run("declared_moving_short",[]{spread_message(slow_moving,1781,63);spread_message(faster_moving,82763,63);});
    run("explicit_moving_bulk",[]{spread_message(bulk_moving,417,8192);});
    run("declared_slow_moving_bulk",[]{spread_message(bulk_slow_moving,417,8192);});
    run("declared_wider_moving_short",[]{spread_message(short_wider_moving,417,63);});
    run("acoustic_worst_short",[]{spread_message(short_long_echo,417,63);});
    run("acoustic_worst_bulk",[]{spread_message(bulk_long_echo,82763,8192);});
    run("acoustic_worst_short_margin",[]{spread_message(short_long_echo_margin,1781,63);});
    run("acoustic_worst_bulk_margin",[]{spread_message(bulk_long_echo_margin,417,2048);});
    run("acoustic_worst_bulk_early_pairs_outage",[]{
        spread_message(bulk_long_echo,417,63,false,PreambleLoss::both_early_pairs);
    });
    run("acoustic_worst_opening_pair_outage",[]{spread_message(short_long_echo,417,63,false,PreambleLoss::opening_pair);});
    run("acoustic_worst_short_early_pairs_outage",[]{
        spread_message(short_long_echo,417,63,false,PreambleLoss::both_early_pairs);
    });
    run("acoustic_worst_nonce_outage",[]{spread_message(short_long_echo,417,63,false,PreambleLoss::first_three_nonce_tiles);});
    run("acoustic_worst_weak_tiles",acoustic_worst_weak_tiles);
    run("acoustic_worst_weak_tile_interval_order",[]{acoustic_worst_weak_tile_interval_order();});
    run("acoustic_worst_sustained_weak_timing",[]{acoustic_worst_weak_tile_interval_order(true);});
    run("acoustic_worst_missing_terminal",[]{spread_message(short_long_echo,417,63,true);});
    run("declared_spread_missing_terminal",[]{spread_message(slow_moving,417,63,true);});
    run("declared_wider_spread_missing_terminal",[]{spread_message(short_wider_moving,417,63,true);});
    run("declared_spread_continuation",spread_continuation_after_missing_marker);
    run("wire_terminal_completion_contract",[]{preset_terminal_contract(Channel::wire,36);});
    run("wire_narrow_terminal_completion_contract",[]{
        auto p=wire_ofdm_fixture();
        p.constellation=4;
        p.code_rate=CodeRate::half;
        p.interleave_depth=1;
        p.ofdm_low_hz=7950.;
        p.ofdm_high_hz=10650.;
        terminal_completion_contract(p,reference_noise_sigma(p,0.));
    });
    run("fm3_terminal_completion_contract",[]{preset_terminal_contract(Channel::fm,3);});
    run("fm20_terminal_completion_contract",[]{preset_terminal_contract(Channel::fm,20);});
    run("current_auto3_keyed_file_no_spread",[]{current_preset_keyed_file_no_spread(3,1);});
    run("current_auto0_keyed_file_no_spread",[]{current_preset_keyed_file_no_spread(0,1);});
    require(executed>0,"unknown OFDM presence test case");
    if(failed){std::cerr<<failed<<" of "<<executed<<" OFDM presence cases failed\n";return 1;}
    std::cout<<"Fast OFDM presence tests passed ("<<executed<<" cases)\n";return 0;
}catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}}
