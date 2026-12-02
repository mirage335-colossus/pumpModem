#include "fast_ofdm_test_pulse.hpp"
#include "fast_test_key.hpp"
#include "resource_test_margin.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/codec.hpp"
#include "../src/fast/sync_keystream.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <complex>
#include <iostream>
#include <limits>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string_view>
#include <vector>
using namespace datapump;
using namespace datapump::fast;
constexpr std::uint64_t fixture_epoch=0x5a551e05U;
constexpr std::array<std::uint8_t,16> fixture_nonce{19,27};
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
Receiver fixture_receiver(Profile profile,IntervalSink sink,SymbolObserver input={},const std::optional<Crypto>& key={}) {
    return Receiver(profile,std::move(sink),{},std::move(input),{},ReceiverInputModel::unknown,{key,fixture_epoch});
}
Profile config() {
    auto p=capacity_profile();p.channel=Channel::acoustic;p.acoustic_ofdm=true;
    p.constellation=16;p.code_rate=CodeRate::three_quarters;p.interleave_depth=1;p.amplitude=.2;
    return p;
}
void inverse_fft(std::vector<std::complex<double>>& values) {
    const auto n=values.size();
    for(std::size_t i=1,j=0;i<n;++i) {
        auto bit=n>>1;for(;j&bit;bit>>=1)j^=bit;j^=bit;
        if(i<j)std::swap(values[i],values[j]);
    }
    for(std::size_t length=2;length<=n;length*=2) {
        const auto step=std::polar(1.,2*std::numbers::pi/length);
        for(std::size_t start=0;start<n;start+=length) {
            auto rotation=std::complex<double>{1,0};
            for(std::size_t j=0;j<length/2;++j) {
                const auto even=values[start+j],odd=values[start+j+length/2]*rotation;
                values[start+j]=even+odd;values[start+j+length/2]=even-odd;rotation*=step;
            }
        }
    }
    for(auto& value:values)value/=static_cast<double>(n);
}
std::complex<double> qam(unsigned order,unsigned label) {
    const auto axis=static_cast<unsigned>(std::countr_zero(order)/2);
    const auto side=1u<<axis;
    auto i=label>>axis,q=label&(side-1);
    for(unsigned shift=1;shift<axis;shift<<=1){i^=i>>shift;q^=q>>shift;}
    const auto scale=std::sqrt(2.*(order-1)/3.);
    return {(2.*i+1-side)/scale,(2.*q+1-side)/scale};
}
void training_is_in_constellation(unsigned order) {
    auto p=config();p.constellation=order;p.ofdm_fft_size=2048;p.ofdm_receiver_memory_samples=256;
    const auto n=p.ofdm_fft_size;
    std::vector<float> block(n);
    std::size_t intervals=0;
    const WaveformSettings settings{std::nullopt,fixture_epoch,{},fixture_nonce};
    Transmitter tx(p,[&](std::span<std::uint8_t> bits) {
        if(intervals++>=cycle_intervals(p))return false;
        std::fill(bits.begin(),bits.end(),0);return true;
    },{},settings);
    require(tx.read(block)==n,"OFDM training block was incomplete");
    const auto first=static_cast<std::size_t>(std::ceil(p.ofdm_low_hz*n/p.sample_rate));
    const auto last=static_cast<std::size_t>(std::floor(p.ofdm_high_hz*n/p.sample_rate));
    const auto scale=p.amplitude*n/(4.5*std::sqrt(2.*(last-first+1)));
    const auto context=fast::detail::transmit_waveform(p,settings);
    const auto width=std::countr_zero(order);
    std::vector<double> raw(2*n);
    for(std::size_t tile=0;tile<2;++tile) {
        std::vector<std::complex<double>> spectrum(n);
        for(auto bin=first;bin<=last;++bin) {
            spectrum[bin]=qam(order,context.label(fast::detail::WaveformDomain::opening,tile,bin,width));
            spectrum[n-bin]=std::conj(spectrum[bin]);
        }
        inverse_fft(spectrum);
        for(std::size_t i=0;i<n;++i)raw[tile*n+i]=spectrum[i].real()*scale;
    }
    const auto pulse=fast_test::ofdm_reference_pulse(p.sample_rate,
        static_cast<double>(first)*p.sample_rate/n,static_cast<double>(last)*p.sample_rate/n);
    const std::span<const double> raw_samples(raw);
    for(std::size_t i=0;i<n;++i)
        require(std::abs(block[i]-fast_test::ofdm_reference_sample(raw_samples,i,pulse).real())<2e-6,
            "OFDM training does not use the configured pulse-shaped DATA constellation");
}
std::vector<float> transmit(Profile p,const std::vector<Bytes>& bits,const std::optional<Crypto>& key={}) {
    std::size_t index=0,calls=0;Transmitter tx(p,[&](std::span<std::uint8_t> out){
        ++calls;
        if(index==bits.size())return false;std::copy(bits[index].begin(),bits[index].end(),out.begin());++index;return true;
    },{},{key,fixture_epoch,{},fixture_nonce});
    std::vector<float> pcm;std::array<float,977> chunk{};
    for(;;){auto n=tx.read(chunk);if(!n)break;pcm.insert(pcm.end(),chunk.begin(),chunk.begin()+static_cast<std::ptrdiff_t>(n));}
    const auto calls_at_end=calls;
    require(calls_at_end==bits.size()+1,"OFDM polled its source again after transmitting the terminal");
    require(tx.finished()&&!tx.read(chunk)&&!tx.read(chunk)&&calls==calls_at_end,"OFDM source revived after transmitter completion");
    require(pcm.size()==transmission_samples(p,bits.size()),"OFDM exact sample estimate");return pcm;
}
std::vector<float> resample(const std::vector<float>& input,double ppm) {
    if(ppm==0)return input;
    const auto ratio=1+ppm*1e-6;std::vector<float> output(static_cast<std::size_t>(input.size()*ratio));
    const auto pi=std::acos(-1.);
    for(std::size_t i=0;i<output.size();++i) {
        const auto time=i/ratio;const auto center=static_cast<std::int64_t>(time);double sum=0,weight=0;
        for(int j=-23;j<=24;++j) {
            const auto k=center+j;if(k<0||k>=static_cast<std::int64_t>(input.size()))continue;
            const auto t=k-time;
            const auto w=(std::abs(t)<1e-12?1.:std::sin(pi*t)/(pi*t))*(.42+.5*std::cos(pi*t/24)+.08*std::cos(2*pi*t/24));
            sum+=input[static_cast<std::size_t>(k)]*w;weight+=w;
        }
        output[i]=static_cast<float>(sum/weight);
    }
    return output;
}
void reject_diffuse_echo(Profile p,std::size_t echo_delay) {
    ChannelAssumptions effects;
    effects.delay_ms=1000.*echo_delay/p.sample_rate;
    const auto rejects=[&](auto&& action) {
        try {action();}
        catch(const Error& error) {
            require(std::string_view(error.what()).find("diffuse channel")!=std::string_view::npos,
                "OFDM echo rejected for an unrelated reason");
            return;
        }
        throw std::runtime_error("OFDM diffuse echo reached waveform processing");
    };
    rejects([&]{validate_waveform_assumptions(p,effects);});
    rejects([&]{Receiver rx(p,[](std::span<const float>,bool)->std::optional<ValidatedCapacityCycle>{return {};},{},{},{},effects);});
    std::cout<<"OFDM echo admission delay_ms="<<effects.delay_ms<<" rejected=1 generated_samples=0\n";
}
void raw_case(double noise=0,double ppm=0,Profile p=config()) {
    std::mt19937 rng(9817);
    std::vector<Bytes> input(cycle_intervals(p),Bytes(physical_interval_bits));
    for(auto& interval:input)for(auto& bit:interval)bit=static_cast<std::uint8_t>(rng()&1);
    auto signal=transmit(p,input);std::vector<float> pcm(1371,0);pcm.insert(pcm.end(),signal.begin(),signal.end());
    pcm.resize(pcm.size()+48000*8);
    std::normal_distribution<float> gaussian(0,static_cast<float>(noise));
    for(auto& sample:pcm)sample+=gaussian(rng);
    pcm=resample(pcm,ppm);
    std::vector<Bytes> received;auto rx=fixture_receiver(p,[&](std::span<const float> llr){Bytes out;for(auto v:llr)out.push_back(v>0);received.push_back(std::move(out));});
    for(std::size_t i=0;i<pcm.size();i+=1201)rx.push(std::span(pcm).subspan(i,std::min<std::size_t>(1201,pcm.size()-i)));
    std::size_t errors=0;for(std::size_t i=0;i<std::min(input.size(),received.size());++i)for(std::size_t j=0;j<physical_interval_bits;++j)errors+=input[i][j]!=received[i][j];
    std::cout<<"OFDM raw spread=none noise="<<noise<<" ppm="<<ppm<<" acquired="<<rx.progress().acquired<<" intervals="<<received.size()<<" errors="<<errors<<" clock="<<rx.progress().clock_error_ppm<<" EVM="<<rx.progress().evm<<'\n';
    require(rx.progress().acquired,"OFDM acquisition");require(rx.progress().physical_complete,"OFDM physical completion");
    require(received.size()==input.size(),"OFDM spurious or missing intervals");require(errors==0,"OFDM raw recovery");
}
void coded_and_terminal() {
    auto p=config();p.constellation=64;
    Bytes source(4096);std::mt19937 rng(1913);for(auto& b:source)b=static_cast<std::uint8_t>(rng());
    StreamEncoder encoder(p,std::nullopt,byte_source(source));std::vector<Bytes> bits;
    for(;;){Bytes interval(physical_interval_bits);if(!encoder.next_interval(interval))break;bits.push_back(std::move(interval));}
    auto pcm=transmit(p,bits);
    const auto peak=std::abs(*std::max_element(pcm.begin(),pcm.end(),[](auto a,auto b){return std::abs(a)<std::abs(b);}));
    require(peak<.35,"OFDM cycle padding causes coherent clipping peak");
    StreamDecoder decoder(p,std::nullopt);auto rx=fixture_receiver(p,[&](std::span<const float> v){decoder.push_interval(v);});
    const auto terminal_start=pcm.size()-p.ofdm_fft_size;
    rx.push(std::span(pcm).first(terminal_start));
    require(!rx.progress().physical_complete&&!decoder.result(),"OFDM DATA alone exposed the coded source");
    rx.push(std::span(pcm).subspan(terminal_start));
    rx.push(std::vector<float>(p.sample_rate));
    const auto completion=rx.physical_completion_input_tick();
    require(completion&&*completion<=pcm.size()+p.sample_rate,"verified OFDM terminal failed to complete within filter lookahead");
    decoder.finish(rx.progress().physical_complete);
    require(decoder.snapshot().complete,"OFDM full coded recovery");
    require(std::equal(source.begin(),source.end(),decoder.result()->bytes().begin(),decoder.result()->bytes().end()),"OFDM source mismatch");
    require(rx.progress().intervals==bits.size(),"OFDM phantom tail intervals");
    require(datapump::testing::benchmark_below(rx.workspace_bytes(),std::size_t{8*1024*1024},"test_fast_acoustic.rx_workspace_bytes","workspace_bytes"),"OFDM workspace scales with caller chunk");
    const auto retained=rx.workspace_bytes(),intervals=rx.progress().intervals,symbols=rx.progress().symbols;
    rx.push(std::vector<float>(48000*30));
    require(rx.workspace_bytes()==retained&&rx.progress().intervals==intervals&&rx.progress().symbols==symbols,
        "OFDM post-completion input changed state or retained PCM");
    bool invalid_rejected=false;
    try{const std::array<float,1> invalid{std::numeric_limits<float>::quiet_NaN()};rx.push(invalid);}catch(const std::exception&){invalid_rejected=true;}
    require(invalid_rejected,"OFDM post-completion input bypassed finiteness validation");
    auto truncated=fixture_receiver(p,[](std::span<const float>){});
    truncated.push(std::span(pcm).first(terminal_start+p.ofdm_fft_size/8));
    truncated.push(std::vector<float>(5ULL*p.sample_rate));
    truncated.finish();
    require(truncated.progress().acquired&&!truncated.progress().physical_complete,
        "OFDM partial terminal or EOF fabricated completion");
    std::cout<<"OFDM codec64QAM peak="<<peak<<" exact bytes="<<source.size()<<'\n';
}
void flat_gain_and_noisy_refresh() {
    auto p=config();
    Bytes source(20000);std::mt19937 rng(0x6d756c74);
    for(auto& byte:source)byte=static_cast<std::uint8_t>(rng());
    StreamEncoder encoder(p,std::nullopt,byte_source(source));std::vector<Bytes> bits;
    for(;;) {Bytes interval(physical_interval_bits);if(!encoder.next_interval(interval))break;bits.push_back(std::move(interval));}
    auto signal=transmit(p,bits);const auto block=p.ofdm_fft_size;
    const auto cycle=transmission_samples(p,cycle_intervals(p))/block-preamble_symbols(p)-1;
    const auto refresh_start=(preamble_symbols(p)+cycle)*block;
    std::vector<float> pcm(1371,0);pcm.insert(pcm.end(),signal.begin(),signal.end());
    pcm.resize(pcm.size()+48000*8);
    std::normal_distribution<float> noise(0,.006F);
    // Flat gain variation and one noisy full-band refresh exercise maintained
    // estimation beyond the initial preamble. No delayed reflection is injected.
    for(std::size_t i=pcm.size();i-->0;) {
        pcm[i]=static_cast<float>(pcm[i]*(1+.08*std::sin(double(i)/48000*.7)));
        if(i>=1371+refresh_start&&i<1371+refresh_start+block)pcm[i]+=noise(rng);
    }
    StreamDecoder decoder(p,std::nullopt);auto receiver=fixture_receiver(p,[&](std::span<const float> soft){decoder.push_interval(soft);});
    for(std::size_t i=0;i<pcm.size();i+=1201)receiver.push(std::span(pcm).subspan(i,std::min<std::size_t>(1201,pcm.size()-i)));
    decoder.finish(receiver.progress().physical_complete);
    require(decoder.snapshot().complete&&decoder.result()&&
        Bytes(decoder.result()->bytes().begin(),decoder.result()->bytes().end())==source,
        "OFDM flat gain and noisy refresh lost the multi-cycle source");
}
void startup_gain_and_capture_offsets() {
    auto p=config();std::mt19937 rng(711);
    std::vector<Bytes> bits(cycle_intervals(p),Bytes(physical_interval_bits));
    for(auto& interval:bits)for(auto& bit:interval)bit=static_cast<std::uint8_t>(rng()&1);
    const auto original=transmit(p,bits);
    const auto block=p.ofdm_fft_size;
    for(const auto [gain,cut]:std::array<std::pair<double,std::size_t>,3>{{{3.,0},{.25,0},{1.,p.ofdm_receiver_memory_samples}}}) {
        auto pcm=original;
        // An input AGC settling during training must not invalidate the final
        // independent marker. Every transmitted sample remains unclipped.
        for(std::size_t i=0;i<pcm.size();++i) {
            const auto progress=std::clamp((double(i)/block-3.)/11.,0.,1.);
            pcm[i]*=static_cast<float>(1.+(gain-1.)*progress);
        }
        pcm.erase(pcm.begin(),pcm.begin()+static_cast<std::ptrdiff_t>(cut));
        if(!cut)pcm.insert(pcm.begin(),1371,0);
        pcm.resize(pcm.size()+48000*8);
        std::size_t delivered=0,wrong=0;
        auto receiver=fixture_receiver(p,[&](std::span<const float> soft) {
            require(delivered<bits.size(),"OFDM startup produced spurious intervals");
            for(std::size_t i=0;i<soft.size();++i)wrong+=(soft[i]>0)!=bool(bits[delivered][i]);
            ++delivered;
        });
        for(std::size_t i=0;i<pcm.size();i+=1201)
            receiver.push(std::span(pcm).subspan(i,std::min<std::size_t>(1201,pcm.size()-i)));
        require(receiver.progress().acquired&&receiver.progress().physical_complete&&
            delivered==bits.size()&&!wrong,"OFDM startup gain/late capture recovery");
    }
}
void noisy_startup_gain_without_spread() {
    auto p=config();p.constellation=64;p.interleave_depth=4;
    Bytes source(30000);std::mt19937 rng(712);
    for(auto& byte:source)byte=static_cast<std::uint8_t>(rng());
    auto crypto=fast_test::key(Bytes(32,0x4d));
    auto encoder=fast::testing::deterministic_encoder(p,crypto,byte_source(source),713);
    std::vector<Bytes> bits;
    for(;;) {
        Bytes interval(physical_interval_bits);
        if(!encoder.next_interval(interval))break;
        bits.push_back(std::move(interval));
    }
    auto signal=transmit(p,bits,crypto);const auto block=p.ofdm_fft_size;
    for(std::size_t i=0;i<signal.size();++i) {
        const auto fraction=std::clamp((double(i)/block-2.)/12.,0.,1.);
        signal[i]*=static_cast<float>(.2+.8*fraction);
    }
    std::vector<float> pcm(1371,0);pcm.insert(pcm.end(),signal.begin(),signal.end());
    pcm.resize(pcm.size()+48000*8);
    std::mt19937 noise_rng(714);std::normal_distribution<float> gaussian(0,.006F);
    // Fixed additive noise without spread: weak startup blocks have noisier
    // normalized channel estimates than the later settled blocks.
    for(auto& sample:pcm)sample+=gaussian(noise_rng);
    StreamDecoder decoder(p,crypto);
    auto receiver=fixture_receiver(p,[&](std::span<const float> soft){decoder.push_interval(soft);},{},crypto);
    for(std::size_t i=0;i<pcm.size();i+=1201)
        receiver.push(std::span(pcm).subspan(i,std::min<std::size_t>(1201,pcm.size()-i)));
    decoder.finish(receiver.progress().physical_complete);
    require(receiver.progress().physical_complete&&decoder.snapshot().complete&&
        !decoder.snapshot().ldpc_failed_frames&&decoder.result()&&
        Bytes(decoder.result()->bytes().begin(),decoder.result()->bytes().end())==source,
        "OFDM noisy startup gain lost the exact coded source");
}
void bad_training() {
    auto p=config();std::vector<Bytes> bits(cycle_intervals(p),Bytes(physical_interval_bits,1));auto pcm=transmit(p,bits);
    pcm.resize(2*p.ofdm_fft_size);pcm.insert(pcm.begin(),1371,0);pcm.resize(pcm.size()+48000*8,0);
    std::size_t delivered=0,input_points=0;
    auto rx=fixture_receiver(p,[&](std::span<const float>){++delivered;},[&](std::complex<float>){++input_points;});rx.push(pcm);
    require(!rx.progress().acquired&&!delivered,"OFDM rejected held-out marker admitted a stream");
    require(datapump::testing::benchmark_below(rx.workspace_bytes(),std::size_t{8*1024*1024},"test_fast_acoustic.rx_workspace_bytes","workspace_bytes"),"OFDM failed acquisition retained unbounded PCM");
    std::vector<float> noise(48000*12);std::mt19937 rng(378);std::normal_distribution<float> normal(0,.1F);
    for(auto& value:noise)value=normal(rng);
    rx.push(noise);require(!rx.progress().acquired&&!delivered,"OFDM noise acquired");
    require(input_points>0,"OFDM unsynchronized input observations missing");
    require(datapump::testing::benchmark_below(rx.workspace_bytes(),std::size_t{8*1024*1024},"test_fast_acoustic.rx_workspace_bytes","workspace_bytes"),"OFDM noise workspace unbounded");
}
void missing_block() {
    auto p=config();std::mt19937 rng(3882);
    std::vector<Bytes> bits(cycle_intervals(p),Bytes(physical_interval_bits));
    for(auto& interval:bits)for(auto& bit:interval)bit=static_cast<std::uint8_t>(rng()&1);
    auto pcm=transmit(p,bits);const auto length=p.ofdm_fft_size;
    const auto missing=preamble_symbols(p)+2;
    std::fill(pcm.begin()+static_cast<std::ptrdiff_t>(missing*length),pcm.begin()+static_cast<std::ptrdiff_t>((missing+1)*length),0);
    pcm.resize(pcm.size()+48000*8,0);
    std::size_t intervals=0,erased=0,wrong=0;
    auto rx=fixture_receiver(p,[&](std::span<const float> soft){
        require(intervals<bits.size(),"OFDM missing block created phantom intervals");
        for(std::size_t i=0;i<soft.size();++i){erased+=soft[i]==0;if(soft[i]!=0)wrong+=(soft[i]>0)!=bool(bits[intervals][i]);}
        ++intervals;
    });
    rx.push(pcm);
    require(rx.progress().physical_complete&&intervals==bits.size(),"OFDM missing block deleted fixed positions");
    require(erased>2048&&!wrong,"OFDM missing block corrupted later fixed coordinates");
}
int main(){try{
    training_is_in_constellation(4);training_is_in_constellation(16);training_is_in_constellation(256);
    reject_diffuse_echo(config(),1703);reject_diffuse_echo(config(),3360);
    raw_case();raw_case(.0001);raw_case(0,100);raw_case(0,-100);
    coded_and_terminal();flat_gain_and_noisy_refresh();startup_gain_and_capture_offsets();
    noisy_startup_gain_without_spread();bad_training();missing_block();
    auto short_marker=config();short_marker.channel=Channel::acoustic_short;short_marker.ofdm_fft_size=2048;
    short_marker.ofdm_receiver_memory_samples=256;short_marker.ofdm_training_blocks=6;short_marker.ldpc_frame_bits=16200;
    short_marker.interleave_depth=1;short_marker.frame_marker=FrameMarker::unique;
    raw_case(0,0,short_marker);
    auto sparse=config();sparse.ofdm_fft_size=16384;sparse.ofdm_pilot_stride=16;sparse.constellation=64;
    reject_diffuse_echo(sparse,3360);raw_case(.0001,100,sparse);
    std::cout<<"acoustic OFDM tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
