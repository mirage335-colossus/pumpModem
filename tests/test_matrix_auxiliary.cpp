#include "datapump/matrix/auxiliary_monitor.hpp"
#include "datapump/matrix/link_plan.hpp"
#include <algorithm>
#include <cmath>
#include <complex>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace {
using namespace datapump::matrix;
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
std::optional<AuxiliaryObservation> feed(AuxiliaryMonitor& monitor, const std::vector<Sample>& iq,
                                        std::uint64_t first = 0) {
    std::optional<AuxiliaryObservation> result;
    for (std::size_t pos=0; pos<iq.size();) {
        const auto size=std::min<std::size_t>(137,iq.size()-pos);
        if (auto next=monitor.append(std::span(iq).subspan(pos,size),first+pos)) result=next;
        pos+=size;
    }
    return result;
}
void exercise(Profile p, double offset, bool pilots=false, bool hopping=false, bool data=false) {
    CarrierSettings settings;
    settings.data_watts=.002;
    settings.helper_watts=pilots ? 40 : 1;
    settings.callsign="K1TEST";
    settings.aux_only=pilots ? "Off" : "2mW";
    if(hopping) {
        p.rf_shift_hz=145e6;
        configure_fhss(p,Fhss{.mode=FhssMode::list,.dwell_ms=400,.shifts_hz={145e6,146e6,147e6}});
    }
    const auto rate=p.iq_rate();
    const auto n=std::uint64_t(rate);
    const CarrierWaveform tx(p,settings,0,n);
    std::vector<Sample> iq(n+rate/50);
    std::vector<Sample> payload;
    if(data) {
        const auto key=datapump::Crypto::amateur();
        payload=modulate(p,make_schedule(p,key,0),173);
    }
    const auto delay=rate/100+rate/1000;
    for (std::uint64_t i=0;i<n;++i) {
        const auto phase=std::polar(1.,2*std::numbers::pi*offset*double(i)/rate);
        const auto symbol=data ? std::complex<double>(payload[i%payload.size()]) : std::complex<double>{};
        iq[delay+i]=Sample((tx.sample(double(i))+symbol)*phase);
    }
    AuxiliaryMonitor monitor(p);
    const auto observed=feed(monitor,iq);
    if(!observed) std::cerr<<"no observation rate "<<rate<<" offset "<<offset<<" pilots "<<pilots<<"\n";
    require(bool(observed),"no auxiliary packet detected");
    const double expected=p.receive_audio_center_hz()+carrier_frequencies(p).auxiliary_hz-
                          p.transmit_audio_center_hz()+offset;
    require(std::abs(observed->frequency_hz-expected)<1.,
            "incorrect measured frequency");
    if(!data && observed->callsign!="K1TEST")
        std::cerr<<"rate "<<rate<<" offset "<<offset<<" pilots "<<pilots<<" first "
                 <<observed->first_sample<<" freq "<<observed->frequency_hz
                 <<" callsign ["<<observed->callsign<<"]\n";
    if(!data) require(observed->callsign=="K1TEST","callsign not recovered");
    require(std::isfinite(observed->power_db),"invalid received power");
    std::vector<Sample> tone(rate,Sample{});
    const auto hz=carrier_frequencies(p).auxiliary_hz-p.transmit_audio_center_hz();
    for (std::size_t i=0;i<tone.size();++i)
        tone[i]=Sample(std::polar(.1,2*std::numbers::pi*hz*double(i)/rate));
    AuxiliaryMonitor tone_monitor(p);
    require(!feed(tone_monitor,tone),"continuous tone falsely admitted");
    AuxiliaryMonitor gap_monitor(p);
    const auto halfway=std::size_t(rate/5);
    require(!gap_monitor.append(std::span(iq).first(halfway),0),"partial packet admitted");
    require(!gap_monitor.append(std::span(iq).subspan(halfway,halfway),halfway+rate),"gap bridged");
}
void check_keyed() {
    Profile p;
    p.waveform=Waveform::mid_15;
    const auto key=datapump::Crypto::temporary();
    const UtcTime opening{std::chrono::seconds{1'800'000'000}};
    CarrierSettings settings;
    settings.data_watts=1;
    settings.aux_only="4W";
    settings.callsign="K1TEST";
    const auto n=std::uint64_t(p.iq_rate());
    const CarrierWaveform tx(p,settings,0,n,opening,&key);
    std::vector<Sample> iq(n+100);
    for(std::uint64_t i=0;i<n;++i) iq[i]=Sample(tx.sample(double(i)));
    // Device startup precedes the first dated capture by twenty seconds.
    AuxiliaryMonitor monitor(p,&key,1'799'999'980ULL*65536);
    monitor.set_capture_clock(1'800'000'000ULL*65536, true);
    const auto observed=feed(monitor,iq);
    require(observed && observed->callsign=="K1TEST","keyed callsign not recovered");
    AuxiliaryMonitor undated(p,&key);
    const auto unavailable=feed(undated,iq);
    require(unavailable && unavailable->callsign.empty(),"keyed metadata decoded without UTC anchor");
}
}
int main() {
    try {
        Profile p;
        p.waveform=Waveform::standard;
        exercise(p,0);
        exercise(p,0,true);
        exercise(p,0,true,false,true);
        exercise(p,0,true,true,true);
        check_keyed();
        p.waveform=Waveform::mid_15;
        exercise(p,17);
        exercise(p,17,true);
        p.waveform=Waveform::fast_31;
        exercise(p,-13);
        p.waveform=Waveform::fast_62;
        exercise(p,0);
        exercise(p,0,true,true);
        exercise(p,0,true,true,true);
        exercise(p,17,true,true,true);
        p.wide_eme_capture=true;
        exercise(p,0);
        std::cout<<"Matrix auxiliary monitor checks passed\n";
    } catch (const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
