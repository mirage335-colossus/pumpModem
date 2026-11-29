#include "datapump/fast/modem.hpp"
#include "fast/fsk_compatibility.hpp"
#include <array>
#include <iostream>
#include <stdexcept>
#include <stop_token>

using namespace datapump;
using namespace datapump::fast;
namespace {
std::size_t assertions=0;
void check(bool value,const char* reason) {if(!value)throw std::runtime_error(reason);++assertions;}
template<class F> void rejects(F&& operation,const char* reason) {
    bool rejected=false;
    try {operation();}catch(const Error&) {rejected=true;}
    check(rejected,reason);
}
NativeReceiverInput input(std::uint32_t rate) {
    return {{audio::CaptureTransportKind::fixed_nominal_audio,rate,rate,0,0}};
}
}
int main() try {
    auto wire=capacity_profile(Channel::acoustic_short);
    apply_fsk_mode(wire,fsk_modes()[6].id);
    wire.sample_rate=48000;wire.amplitude=.001;
    const auto identity=profile_id(wire);
    const ChannelAssumptions clean;
    for(const auto rate:std::array<std::uint32_t,3>{48000,44100,96000}) {
        // No source, waveform, simulated noise or ADC claim: these checks
        // bind the local working format and pre-input lifecycle only.
        const auto receipt=detail::fsk_compatibility(wire,clean,detail::FskReceiveGeometry{rate,true});
        check(receipt.admitted,"Native working geometry was not physically admitted");
        check(receipt.sample_rate==rate&&receipt.wire_sample_rate==wire.sample_rate&&receipt.unconverted_input,
            "Native receipt confused working and peer sample rates");
        check(receipt.transmit_hardware_rate_floor==fsk_public_minimum_hardware_rate,
            "Actual capture rate narrowed the remote transmitter floor");
        std::size_t callbacks=0;
        Receiver receiver(wire,IntervalSink([&](std::span<const float>){++callbacks;}),{},{},input(rate));
        check(receiver.input_sample_rate()==rate,"Canonical receiver lost actual input units");
        check(receiver.input_model()==ReceiverInputModel::unknown,"Native input inherited a synthetic mean assumption");
        check(receiver.backend_name()=="noncoherent-fsk","Native input selected another detector");
        check(!receiver.progress().acquired&&!receiver.progress().physical_complete&&receiver.progress().intervals==0,
            "Native format preparation manufactured observations");
        receiver.finish();
        check(!receiver.progress().physical_complete&&!receiver.physical_completion_input_tick()&&callbacks==0,
            "Native input EOF manufactured physical completion or a DATA interval");
        check(profile_id(wire)==identity,"Local working format changed peer identity");
        std::cout<<"wire_rate="<<wire.sample_rate<<" input_rate="<<receiver.input_sample_rate()
            <<" core_count="<<receipt.core_count<<" guard_samples="<<receipt.guard_samples
            <<" native_input=1 waveform_samples=0\n";
    }
    auto malformed=input(48000);malformed.transport.kind=audio::CaptureTransportKind::unknown;
    rejects([&]{Receiver receiver(wire,IntervalSink([](auto){}),{},{},malformed);},"Unknown input provenance accepted");
    malformed=input(44100);malformed.transport.logical_rate=48000;
    rejects([&]{Receiver receiver(wire,IntervalSink([](auto){}),{},{},malformed);},"Converted input called native");
    for(const auto rate:{32000U,384000U})
        rejects([&]{Receiver receiver(wire,IntervalSink([](auto){}),{},{},input(rate));},"Unsupported native rate accepted");
    malformed=input(48000);malformed.transport.raw_zero=1;
    rejects([&]{Receiver receiver(wire,IntervalSink([](auto){}),{},{},malformed);},"Stale input origin accepted");
    auto raised_floor=wire;raised_floor.fsk_minimum_hardware_rate=96000;
    check(profile_id(raised_floor)==identity,"Local capture floor changed peer identity");
    rejects([&]{Receiver receiver(raised_floor,IntervalSink([](auto){}),{},{},input(44100));},
        "Native input relaxed the caller's explicit capture-rate floor");
    Receiver supplied(raised_floor,IntervalSink([](auto){}));
    check(supplied.input_sample_rate()==wire.sample_rate&&supplied.input_model()==ReceiverInputModel::unknown,
        "Supplied profile-rate PCM was treated as a hardware format or exact synthetic mean");
    supplied.finish();
    constexpr auto ideal=ReceiverInputModel::ideal_unfiltered_fsk_awgn_reference;
    rejects([&]{Receiver reference(wire,IntervalSink([](auto){}),{},{},{},ideal);},
        "Plain receiver accepted an operating ideal timing reference");
    rejects([&]{Receiver reference(wire,ValidatedIntervalSink([](auto,bool)->std::optional<ValidatedCapacityCycle>{return {};}),
        {},{},{},clean,{},ideal);},"Typed receiver accepted an operating ideal timing reference");
    rejects([&]{Receiver receiver(wire,IntervalSink([](auto){}),{},{},input(48000),ideal);},
        "Hardware input was accepted as an ideal synthetic model");
    auto impaired=clean;impaired.baseband_ppm=1;
    rejects([&]{Receiver receiver(wire,ValidatedIntervalSink([](auto,bool)->std::optional<ValidatedCapacityCycle>{return {};}),
        {},{},{},impaired,{},ideal);},"Impaired input was accepted as a zero-impairment reference");
    rejects([&]{Receiver receiver(wire,IntervalSink([](auto){}),{},{},{},static_cast<ReceiverInputModel>(99));},
        "Unknown input model enum accepted");
    const auto qam=profile(Channel::acoustic_short);
    rejects([&]{Receiver receiver(qam,IntervalSink([](auto){}),{},{},input(48000));},"Native option selected a QAM raw path");
    rejects([&]{Receiver receiver(qam,IntervalSink([](auto){}),{},{},{},ideal);},"FSK reference model selected a QAM path");
    std::stop_source stopped;stopped.request_stop();
    rejects([&]{Receiver receiver(wire,ValidatedIntervalSink([](auto,bool)->std::optional<ValidatedCapacityCycle>{return {};}),
        {},{},stopped.get_token(),clean,input(48000));},"Pre-cancelled native preparation continued");
    std::cout<<"Fast FSK native input metadata contract passed "<<assertions<<" assertions; PCM samples=0\n";
} catch(const std::exception& error) {
    std::cerr<<"Fast FSK native input metadata failed after "<<assertions
        <<" passed assertions; PCM samples=0: "<<error.what()<<'\n';return 1;
}
