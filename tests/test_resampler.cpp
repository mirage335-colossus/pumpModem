#include "resource_test_margin.hpp"
#include "datapump/resampler.hpp"
#include "datapump/audio.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>

using datapump::audio::Resampler;
using datapump::audio::ResamplingBand;
namespace {
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F> void rejects(F action){try{action();}catch(const datapump::Error&){return;}throw std::runtime_error("invalid resampler input accepted");}
std::vector<float> convert(std::span<const float> input,std::uint32_t from,std::uint32_t to,std::size_t in_chunk,std::size_t out_chunk,
    ResamplingBand band=ResamplingBand::standard) {
    Resampler converter(from,to,false,band);
    const auto workspace=converter.workspace_bytes();
    std::vector<float> result,output(out_chunk);
    std::size_t input_offset=0;
    while(!converter.finished()) {
        const auto count=std::min(in_chunk,input.size()-input_offset);
        const auto progress=converter.process(input.subspan(input_offset,count),output,input_offset+count==input.size());
        require(progress.consumed || progress.produced || converter.finished(),"resampler stalled");
        input_offset+=progress.consumed;
        result.insert(result.end(),output.begin(),output.begin()+static_cast<std::ptrdiff_t>(progress.produced));
        require(converter.workspace_bytes()==workspace,"resampler memory grew with stream duration");
    }
    require(input_offset==input.size(),"resampler lost input at EOF");
    require(result.size()==(input.size()*to+from-1)/from,"conversion changed media duration");
    std::vector<float> empty_out(10);
    const auto done=converter.process({},empty_out,true);
    require(done.consumed==0 && done.produced==0,"resampler EOF is not idempotent");
    rejects([&]{converter.process(std::array<float,1>{0},empty_out);});
    return result;
}
std::vector<float> sine(std::uint32_t rate,double frequency,std::size_t count) {
    std::vector<float> result(count);
    for(std::size_t i=0;i<count;++i)result[i]=static_cast<float>(.6*std::sin(2*std::numbers::pi*frequency*static_cast<double>(i)/rate+.37));
    return result;
}
double rms(std::span<const float> values) {double sum=0;for(const auto x:values)sum+=x*x;return std::sqrt(sum/static_cast<double>(values.size()));}
std::vector<float> adjusted(std::span<const float> input,std::uint32_t from,std::uint32_t to,
                            std::size_t in_chunk,std::size_t out_chunk) {
    Resampler converter(from,to,true);
    converter.initialize_timing(.375,-.0001);
    converter.set_rate_correction(.00015,.00001);
    const auto workspace=converter.workspace_bytes();
    std::vector<float> result,output(out_chunk);
    std::size_t offset=0;
    long double previous=-1;
    while(!converter.finished()) {
        const auto count=std::min(in_chunk,input.size()-offset);
        const auto progress=converter.process(input.subspan(offset,count),output,offset+count==input.size());
        require(progress.consumed || progress.produced || converter.finished(),"adjustable converter stalled");
        offset+=progress.consumed;
        result.insert(result.end(),output.begin(),output.begin()+static_cast<std::ptrdiff_t>(progress.produced));
        require(converter.source_seconds()>=previous,"UTC correction rewound logical PCM");
        previous=converter.source_seconds();
        require(converter.workspace_bytes()==workspace,"UTC correction grew the converter workspace");
    }
    require(offset==input.size(),"UTC correction discarded the input tail");
    const auto elapsed=static_cast<double>(result.size())/to;
    require(std::abs(converter.rate_correction()-(-.0001+.00001*elapsed))<1e-10,"UTC rate slew depends on callback duration");
    require(std::abs(static_cast<double>(converter.source_seconds())-static_cast<double>(input.size())/from)<2./to,
        "UTC correction manufactured an extended EOF");
    return result;
}
struct ComposedOutput {
    std::vector<float> samples,payload;
    std::vector<long double> seconds;
};
ComposedOutput composed(std::span<const float> input,std::uint32_t from,std::uint32_t to,
                       std::size_t in_chunk,std::size_t out_chunk,bool adjustable,bool enabled) {
    Resampler converter(from,to,adjustable);
    if(adjustable) {
        converter.initialize_timing(.375,-.0001);
        converter.set_rate_correction(.00015,.00001);
    }
    ComposedOutput result;
    std::size_t gain_calls=0;
    long double gain_seconds=-1;
    if(enabled) {
        converter.set_output_gain([&](long double seconds) {++gain_calls;gain_seconds=seconds;return .25;});
        converter.set_output_transform([&](float payload,long double seconds,std::uint32_t rate) {
            require(rate==to,"output transform received an intermediate sample rate");
            require(gain_calls==result.seconds.size()+1 && seconds==gain_seconds,
                "output transform did not follow the final safety gain");
            result.payload.push_back(payload);result.seconds.push_back(seconds);
            return payload+static_cast<float>(.1*std::cos(2*std::numbers::pi_v<long double>*17*seconds));
        });
    } else converter.set_output_transform({});
    const auto workspace=converter.workspace_bytes();
    std::vector<float> output(out_chunk);
    std::size_t offset=0;
    while(!converter.finished()) {
        const auto count=std::min(in_chunk,input.size()-offset);
        const auto progress=converter.process(input.subspan(offset,count),output,offset+count==input.size());
        require(progress.consumed || progress.produced || converter.finished(),"output composition stalled");
        offset+=progress.consumed;
        result.samples.insert(result.samples.end(),output.begin(),output.begin()+static_cast<std::ptrdiff_t>(progress.produced));
        require(converter.workspace_bytes()==workspace,"output composition grew converter workspace");
    }
    require(offset==input.size(),"output composition dropped input");
    require(!enabled || result.seconds.size()==result.samples.size(),"output transform did not run once per final frame");
    rejects([&]{converter.set_output_transform({});});
    return result;
}
}
int main(){try {
    {
        constexpr std::uint32_t logical=6000, hardware=48000;
        constexpr std::size_t first=500, stop=700;
        std::vector<float> source(1200);
        std::fill(source.begin()+first,source.begin()+stop,1.f);
        const auto playback=convert(source,logical,hardware,137,271);
        const auto roundtrip=convert(playback,hardware,logical,251,227);
        const auto halo=datapump::audio::native_roundtrip_filter_halo_samples(logical);
        require(halo>=109 && halo<first,"native FIR bound missed a cascaded converter");
        require(std::ranges::any_of(std::span(roundtrip).subspan(first-halo,halo-32),[](float x){return x!=0;}),
            "roundtrip edge failed to exercise support beyond the modem's fixed guard");
        require(std::ranges::all_of(std::span(roundtrip).first(first-halo),[](float x){return x==0;}) &&
                std::ranges::all_of(std::span(roundtrip).subspan(stop+halo),[](float x){return x==0;}),
            "roundtrip audio leaked outside the declared FIR bound");
    }
    // Composition happens after all conversion and the payload safety gain.
    // This permits an independent hardware-rate tone while keeping payload PCM
    // and its clock unchanged, including multistage and corrected conversion.
    for(auto rates:{std::pair{48000U,48000U},std::pair{44100U,48000U},
                   std::pair{64U,48000U},std::pair{48000U,1024U}})
    for(bool adjustable:{false,true}) {
        const auto input=sine(rates.first,12,rates.first/4+3);
        const auto baseline=adjustable?adjusted(input,rates.first,rates.second,input.size(),4096):
            convert(input,rates.first,rates.second,input.size(),4096);
        const auto disabled=composed(input,rates.first,rates.second,17,31,adjustable,false);
        require(disabled.samples==baseline,"disabled output transform changed PCM");
        const auto large=composed(input,rates.first,rates.second,input.size(),4096,adjustable,true);
        const auto small=composed(input,rates.first,rates.second,17,31,adjustable,true);
        require(large.samples==small.samples && large.payload==small.payload && large.seconds==small.seconds,
            "output composition depends on callback chunk boundaries");
        require(large.samples.size()==baseline.size(),"output transform changed stream duration");
        for(std::size_t i=0;i<baseline.size();++i) {
            require(large.payload[i]==static_cast<float>(.25*baseline[i]),"output transform received unmasked/intermediate payload");
            const long double t=static_cast<long double>(i)/rates.second;
            const auto expected=adjustable?.375L/rates.first+t*(1-.0001L)+.5L*.00001L*t*t:t;
            require(std::abs(large.seconds[i]-expected)<1e-12L,"output transform source coordinate lost clock correction");
            require(large.samples[i]==large.payload[i]+static_cast<float>(.1*std::cos(2*std::numbers::pi_v<long double>*17*large.seconds[i])),
                "output transform result changed before final output");
        }
    }
    for(auto rates:{std::pair{48000U,48000U},std::pair{44100U,48000U},std::pair{48000U,1024U}})
    for(const auto bad:{std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()})
        rejects([&]{Resampler converter(rates.first,rates.second);
            converter.set_output_transform([=](float,long double,std::uint32_t){return bad;});
            std::array<float,3> input{},output{};converter.process(input,output,true);});

    // The final-stage mask must remain exact even when FIR interpolation fills
    // a source-side zero. Include multistage conversion and adjustable clocks.
    for(auto rates:{std::pair{64U,48000U},std::pair{1024U,48000U},std::pair{48000U,48000U},std::pair{48000U,1024U}})
    for(bool adjustable:{false,true}) {
        Resampler converter(rates.first,rates.second,adjustable);
        std::vector<double> gains;
        converter.set_output_gain([&](long double seconds) {
            // A fixed local envelope tests final-stage masking without a modem.
            const auto phase=std::fmod(seconds,.4L);
            const auto edge=std::min(phase,.4L-phase);
            const auto gain=edge<.01L?0.:edge<.02L?
                .5-.5*std::cos(std::numbers::pi*static_cast<double>((edge-.01L)/.01L)):1.;
            gains.push_back(gain);return gain;
        });
        if(adjustable){converter.initialize_timing(.375,.0001);converter.set_rate_correction(-.0001,.00001);}
        auto input=sine(rates.first,12,rates.first*2);std::array<float,113> output{};std::size_t at=0,produced=0,quiet=0;
        const auto memory=converter.workspace_bytes();
        while(!converter.finished()) {
            const auto count=std::min<std::size_t>(17,input.size()-at);
            const auto progress=converter.process(std::span(input).subspan(at,count),output,at+count==input.size());at+=progress.consumed;
            require(gains.size()==produced+progress.produced,"output envelope not evaluated exactly once per final frame");
            for(std::size_t i=0;i<progress.produced;++i)if(gains[produced+i]==0){++quiet;require(output[i]==0,"final interpolation refilled a protected output zero");}
            produced+=progress.produced;require(converter.workspace_bytes()==memory,"output gain changed converter workspace");
        }
        require(quiet>50,"final output guard was not exercised");
        rejects([&]{converter.set_output_gain({});});
    }

    {
        Resampler slow(48000,48000,true);
        slow.initialize_timing(0,.001);slow.set_rate_correction(0,1e-16);
        const std::vector<float> input(48100,0);std::vector<float> output(48000);
        const auto progress=slow.process(input,output);
        require(progress.produced==48000,"tiny-slew fixture produced an incomplete second");
        require(std::abs(slow.rate_correction()-(.001-1e-16))<3e-19,
            "sub-ULP timing slew was discarded on every sample");
    }
    for(const auto pair:{std::pair{48000u,48000u},std::pair{44100u,48000u},std::pair{48000u,8000u}}) {
        const auto input=sine(pair.first,701,pair.first*2+19);
        const auto large=adjusted(input,pair.first,pair.second,input.size(),4096);
        const auto small=adjusted(input,pair.first,pair.second,31,17);
        require(large==small,"continuous UTC correction depends on input/output block boundaries");
        double error=0,energy=0;
        for(std::size_t i=200;i+200<large.size();++i) {
            const double t=static_cast<double>(i)/pair.second;
            const double source=.375/pair.first+t*(1-.0001)+.5*.00001*t*t;
            const double ideal=.6*std::sin(2*std::numbers::pi*701*source+.37);
            error+=(large[i]-ideal)*(large[i]-ideal);energy+=ideal*ideal;
        }
        require(error/energy<1e-7,"smooth correction adds excessive passband interpolation error");
    }
    rejects([]{Resampler fixed(48000,48000);fixed.set_rate_correction(.0001,.00001);});
    rejects([]{Resampler variable(48000,48000,true);variable.initialize_timing(1);});
    rejects([]{Resampler variable(48000,48000,true);variable.set_rate_correction(.1,.00001);});
    rejects([]{Resampler variable(48000,48000,true);variable.set_rate_correction(0,0);});
    rejects([]{Resampler variable(48000,48000,true);std::array<float,1> out{};variable.process({},out);variable.initialize_timing(0);});
    for(const auto from:{44100u,48000u,96000u})for(const auto to:{44100u,48000u,96000u}) {
        const auto input=sine(from,3173,from/3+13);
        const auto large=convert(input,from,to,input.size(),4096);
        const auto fragmented=convert(input,from,to,37,29);
        require(large==fragmented,"sample timestamps/filter history depend on callback boundaries");
        const auto ideal=sine(to,3173,large.size());
        double error=0;
        for(std::size_t i=200;i+200<large.size();++i)error=std::max(error,std::abs(static_cast<double>(large[i])-ideal[i]));
        require(error<.00012,"resampling changed passband phase, amplitude or sample clock");
        if(from==to)require(input==large,"identity converter changed PCM");
    }
    // The conversion filter must remove energy that would alias into baseband.
    const auto rejected=convert(sine(96000,30000,96000),96000,44100,157,113);
    require(rms(std::span<const float>(rejected).subspan(200,rejected.size()-400))<.00005,"downsampling aliases out-of-band input");
    const auto preserved=convert(sine(96000,18000,96000),96000,44100,83,131);
    require(std::abs(rms(std::span<const float>(preserved).subspan(300,preserved.size()-600))-.6/std::sqrt(2.))<.001,"filter attenuates declared passband");
    {
        constexpr auto wide=ResamplingBand::wide_audio;
        constexpr double edge=19800.;
        for(const auto& [from,to]:{std::pair{44100u,48000u},std::pair{48000u,44100u}}) {
            const auto input=sine(from,edge,from/12);
            const auto converted=convert(input,from,to,77,113,wide);
            const auto ideal=sine(to,edge,converted.size());
            require(converted==convert(input,from,to,input.size(),4096,wide),
                "wide audio conversion depends on callback boundaries");
            for(std::size_t i=250;i+250<converted.size();++i)
                require(std::abs(converted[i]-ideal[i])<.00015,"wide audio conversion distorts the cable band edge");
            const Resampler standard(from,to),widened(from,to,false,wide);
            require(standard.passband_hz()<edge&&widened.passband_hz()>=edge,
                "wide audio format does not cover the tested band edge");
            require(widened.capture_transport().kind==datapump::audio::CaptureTransportKind::unknown&&
                standard.capture_transport().kind==datapump::audio::CaptureTransportKind::fixed_nominal_audio,
                "wide audio converter presented the standard capture kernel witness");
            const auto support=Resampler::source_support_seconds(from,to,false,wide);
            require(std::abs(widened.source_lookahead_seconds()-support-1./from)<1e-14&&
                widened.source_lookahead_seconds()>standard.source_lookahead_seconds(),
                "wide audio converter did not report its actual filter support");
            const auto response=widened.response_bound(edge,edge);
            require(response.bounded&&response.support_seconds==support,
                "wide audio response certificate used the standard filter support");
        }
        const auto aliased=convert(sine(48000,22080.,6000),48000,44100,83,131,wide);
        require(rms(std::span(aliased).subspan(250,aliased.size()-500))<.0001,
            "wide audio conversion admits energy above the lower Nyquist limit");
        const auto identity=sine(44100,edge,900);
        require(convert(identity,44100,44100,73,79,wide)==identity&&
            Resampler(44100,44100,false,wide).passband_hz()==22050.,
            "wide audio mode changed same-rate PCM");
        using datapump::audio::native_roundtrip_filter_halo_samples;
        require(native_roundtrip_filter_halo_samples(48000,44100,wide)>
            native_roundtrip_filter_halo_samples(48000,44100),"wide audio roundtrip halo did not include both filters");
    }
    // A non-integer ratio and many bounded calls must not accumulate clock error.
    const auto long_tone=convert(sine(44100,701,44100*3+1),44100,48000,257,191);
    const auto ideal=sine(48000,701,long_tone.size());
    require(std::abs(long_tone[long_tone.size()-1000]-ideal[ideal.size()-1000])<.00012,"resampler accumulated timing drift");
    for(const auto& pair:{std::pair{8000u,384000u},std::pair{384000u,8000u}}) {
        Resampler converter(pair.first,pair.second);
        require(datapump::testing::benchmark_below(converter.workspace_bytes(),std::size_t{5*1024*1024},"test_resampler.converter_workspace_bytes","workspace_bytes"),"rate conversion workspace is unbounded");
        const auto output=convert(sine(pair.first,200,pair.first/10),pair.first,pair.second,73,53);
        require(!output.empty(),"extreme supported rate ratio failed");
    }
    for(const auto count:{0u,1u,2u,3u,47u}) {
        (void)convert(std::vector<float>(count,.25f),44100,96000,1,1);
        (void)convert(std::vector<float>(count,.25f),96000,44100,1,1);
    }
    rejects([]{Resampler invalid(0,48000);});
    // Very low DSP clocks require several bounded filter stages, rather than
    // one coefficient table proportional to the entire hardware/DSP ratio.
    for(const auto& pair:{std::pair{48000u,64u},std::pair{64u,48000u},std::pair{120000000u,64u}}) {
        Resampler converter(pair.first,pair.second);
        require(datapump::testing::benchmark_below(converter.workspace_bytes(),std::size_t{5*1024*1024},"test_resampler.converter_workspace_bytes","workspace_bytes"),"wide rate range creates an oversized filter table");
    }
    const auto low_input=sine(48000,12,48000*4+3);
    const auto low_large=convert(low_input,48000,64,low_input.size(),4096);
    const auto low_fragmented=convert(low_input,48000,64,17,3);
    require(low_large==low_fragmented,"multistage conversion depends on callback boundaries");
    const auto low_ideal=sine(64,12,low_large.size());
    for(std::size_t i=70;i+70<low_large.size();++i)
        require(std::abs(low_large[i]-low_ideal[i])<.0002,"low-rate conversion loses passband phase or amplitude");
    const auto low_alias=convert(sine(48000,123,48000*4),48000,64,257,13);
    require(rms(std::span<const float>(low_alias).subspan(70,low_alias.size()-140))<.0001,"multistage downsampling aliases rejected frequencies");
    for(const auto count:{0u,1u,2u,3u,47u,1001u}) {
        (void)convert(std::vector<float>(count,.25f),48000,64,1,1);
        (void)convert(std::vector<float>(count,.25f),64,48000,1,17);
    }
    rejects([]{Resampler invalid(48000,120000001);});
    rejects([]{Resampler invalid(48000,44100);std::array<float,3> out{};invalid.process(std::array<float,1>{std::numeric_limits<float>::quiet_NaN()},out,true);});
    std::cout<<"Bounded band-limited sample-rate conversion tests passed\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
