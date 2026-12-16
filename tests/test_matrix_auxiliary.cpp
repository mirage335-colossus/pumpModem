#include "datapump/helper_carrier.hpp"
#include "datapump/matrix/auxiliary_monitor.hpp"
#include "datapump/matrix/link_plan.hpp"
#include <algorithm>
#include <cmath>
#include <complex>
#include <iostream>
#include <numbers>
#include <random>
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
    AuxiliaryMonitor monitor(p,nullptr,0);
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
void check_background(Profile p) {
    const auto rate=p.iq_rate();
    const auto baseband=carrier_frequencies(p).auxiliary_hz-p.transmit_audio_center_hz();
    // Include narrowband wandering noise at the expected beacon frequency.
    // It previously passed the opposite-plateau checks without any beacon.
    for (unsigned mode : {0u,1u,2u,3u,6u,7u,8u,9u,10u}) {
        AuxiliaryMonitor monitor(p);
        std::mt19937_64 generator(884+mode);
        std::normal_distribution<float> normal;
        std::complex<double> colored{};
        std::vector<Sample> chunk(137);
        for (unsigned first=0; first<32*rate; first+=chunk.size()) {
            for (unsigned i=0; i<chunk.size(); ++i) {
                auto z=Sample{normal(generator),normal(generator)};
                const auto position=first+i;
                if (mode==0) z={};
                if (mode==2) {
                    colored=.98*colored+std::complex<double>(z)*.2;
                    z=Sample(colored);
                }
                if (mode==3)
                    z=Sample(std::polar(1.,2*std::numbers::pi*baseband*position/rate));
                if (mode==6) z=Sample(normal(generator),0);
                if (mode>=7 && mode<=9) {
                    const double rho=mode==7?.95:mode==8?.99:.999;
                    colored=rho*colored+std::complex<double>(z)*std::sqrt(1-rho*rho);
                    z=Sample(colored*std::polar(1.,2*std::numbers::pi*baseband*position/rate));
                }
                if (mode==10) z=position%1601<3 ? z*100.f : Sample{};
                chunk[i]=z;
            }
            require(!monitor.append(chunk,first),"background noise or a straight tone admitted as Auxiliary");
        }
    }
    const auto key=datapump::Crypto::amateur();
    const auto iq=modulate(p,make_schedule(p,key,0),173);
    AuxiliaryMonitor data_only(p);
    require(!feed(data_only,iq),"DATA alone admitted as Auxiliary");
}

void check_unresolved_beacon() {
    Profile p;
    p.waveform=Waveform::mid_15;
    const auto rate=p.iq_rate();
    CarrierSettings settings;
    settings.data_watts=1;
    settings.aux_only="4W";
    settings.callsign="blah";
    const CarrierWaveform tx(p,settings,0,8*rate);
    std::mt19937_64 generator(9921);
    std::normal_distribution<float> normal;
    std::vector<Sample> chunk(137);
    AuxiliaryMonitor monitor(p,nullptr,0);
    unsigned unresolved=0;
    for (unsigned first=0; first<8*rate; first+=chunk.size()) {
        for (unsigned i=0; i<chunk.size(); ++i) {
            const auto position=first+i;
            const auto carrier=tx.sample(position)*.7*
                std::polar(1.,2*std::numbers::pi*17*position/rate);
            chunk[i]=Sample(carrier)+Sample{normal(generator),normal(generator)};
        }
        if (const auto observation=monitor.append(chunk,first)) {
            require(std::abs(observation->frequency_hz-3067.)<1.,"unresolved beacon frequency was wrong");
            if (observation->callsign.empty()) ++unresolved;
        }
    }
    require(unresolved>=4,"weak Auxiliary required a decodable callsign");
}

void check_keyed(const datapump::Crypto& key) {
    Profile p;
    p.waveform=Waveform::mid_15;
    const UtcTime opening{std::chrono::seconds{1'800'000'000}};
    CarrierSettings settings;
    settings.data_watts=1;
    settings.aux_only="4W";
    settings.callsign="K1TEST";
    const auto n=std::uint64_t(p.iq_rate());
    const CarrierWaveform tx(p,settings,0,131*n,opening,&key);
    const auto first=tx.renderer_record(0), second=tx.renderer_record(1);
    require(!std::equal(first.symbols.begin()+1,first.symbols.end(),second.symbols.begin()+1),
            "Matrix repeated the callsign symbols at different 400 ms epochs");
    // 325 records span exactly 16 periods of the clear time phase.
    const auto later=tx.renderer_record(325);
    require(first.symbols.front()==later.symbols.front() &&
            !std::equal(first.symbols.begin()+1,first.symbols.end(),later.symbols.begin()+1),
            "Matrix repeated the callsign ciphertext when the clear time phase wrapped");
    const CarrierWaveform halfway(p,settings,0,131*n,opening+std::chrono::milliseconds(200),&key);
    for (const auto i : {0u,1u,2u,100u,324u})
        require(halfway.renderer_record(i).symbols==tx.renderer_record(i+1).symbols,
                "Matrix rounded an exact half-dwell inconsistently");
    const auto expected=datapump::helper::metadata_packet(1'800'000'000ULL*65536,settings.callsign,&key);
    for(std::size_t i=0;i<first.symbols.size();++i)
        require(first.symbols[i]==datapump::helper::apsk_point(expected.symbols[i]),
                "Matrix bypassed the shared keyed callsign codec");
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
        check_keyed(datapump::Crypto::amateur());
        check_keyed(datapump::Crypto::temporary());
        check_background(Profile{.waveform=Waveform::mid_15});
        check_background(Profile{.waveform=Waveform::fast_62});
        check_unresolved_beacon();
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
