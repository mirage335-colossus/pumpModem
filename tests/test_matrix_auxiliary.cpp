#include "datapump/helper_carrier.hpp"
#include "datapump/matrix/auxiliary_monitor.hpp"
#include "datapump/matrix/link_plan.hpp"
#include "datapump/matrix/receiver.hpp"
#include "../src/channel_random_process.hpp"
#include "../src/matrix/pilot_front_end.hpp"
#include <algorithm>
#include <cmath>
#include <complex>
#include <iostream>
#include <numbers>
#include <random>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {
using namespace datapump::matrix;
constexpr double tau=2*std::numbers::pi;
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void check_pilot_tuning(Waveform waveform) {
    Profile profile{.waveform=waveform};
    profile.rf_shift_hz=60.e6;
    Search search;
    search.carrier_radius_hz=2600;
    require(!detail::PilotTuner::eligible(profile,search),"Matrix tuned without a pilot request");
    search.track_helper=true;
    require(detail::PilotTuner::eligible(profile,search),"Matrix skipped wide Helper acquisition");
    search.carrier_radius_hz=20;
    require(!detail::PilotTuner::eligible(profile,search),"Matrix scanned an already narrow oscillator envelope");
    const auto rate=profile.iq_rate();
    detail::PilotFrontEnd radio(profile,2600.);
    require(radio.working_bytes()<=64*1024,"Matrix pilot tuning exceeded workspace allowance");
    std::mt19937 random(8);
    std::normal_distribution<float> noise(0,.02f);
    const auto send=[&](int ms, double hz, unsigned pilots, double phase) {
        std::vector<Sample> samples(rate*ms/1000);
        for(std::size_t i=0;i<samples.size();++i) {
            const double t=2*std::numbers::pi*i/rate;
            samples[i]={noise(random),noise(random)};
            if(pilots)samples[i]+=Sample(std::polar(1.,phase+(hz+1250)*t));
            if(pilots==2)samples[i]+=Sample(std::polar(.708,phase+(hz-1250)*t));
        }
        for(std::size_t i=0;i<samples.size();i+=137)
            radio.process(std::span(samples).subspan(i,std::min<std::size_t>(137,samples.size()-i)),{});
    };
    send(480,0,0,0);
    send(480,510,1,0);
    require(!radio.report().locks,"Matrix noise or a single tone steered the receiver");
    send(1600,2340,2,1.7);
    const auto& state=radio.report();
    require(state.tracking && state.locks==1 && state.scans && std::abs(state.offset_hz-2340)<1.,
            "Matrix failed to acquire both pilots beyond the initial IF");
    // At the next retune no samples have yet arrived. A hidden dwell
    // supplies no phase, frequency or callsign evidence to the predictor.
    radio.select_dial(40.e6);
    require(state.predictions==1 && std::abs(state.offset_hz-1560)<1.,
            "Matrix did not predict the next dial from the observed fractional error");
    send(400,0,0,0);
    radio.select_dial(40.e6);
    radio.select_dial(55.e6);
    require(state.predictions==2 && state.tracking && std::abs(state.offset_hz-2145)<1.,
            "Matrix lost the last good measurement across an obstructed dwell");
    send(400,2145,2,-2.6);
    require(state.locks==1 && std::abs(state.last_residual_hz)<1.,
            "Matrix did not resume tracking after a hop phase reset");
    send(2100,0,0,0);
    require(!state.tracking,"Matrix retained a stale pilot lock");
    send(1600,-2280,2,.5);
    require(state.locks==2 && state.tracking && std::abs(state.offset_hz+2280)<1.,
            "Matrix failed to reacquire on the opposite side of the nominal dial");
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

void check_wide_auxiliary(bool hopping,double offset,bool pilots=false) {
    Profile p{.waveform=Waveform::mid_15_62};
    p.rf_shift_hz=14.e6;
    if(hopping)configure_fhss(p,Fhss{.mode=FhssMode::fcc,.dwell_ms=400});
    const auto rate=p.iq_rate();
    const auto nominal=carrier_frequencies(p).auxiliary_hz-p.transmit_audio_center_hz();
    constexpr unsigned seconds=3;
    const CarrierSettings settings{.data_watts=4.,.helper_watts=40.,.callsign="blah",
                                   .aux_only=pilots?"Off":"+3dB"};
    const CarrierWaveform tx(p,settings,0,std::uint64_t(seconds)*rate);
    const auto key=datapump::Crypto::amateur(), wrong_key=datapump::Crypto::temporary();
    AuxiliaryMonitor monitor(p,&key,0,700.), wrong(p,&wrong_key,0,700.);
    std::mt19937 random(235);
    std::normal_distribution<float> noise(0.f,.01f);
    std::vector<Sample> block(137);
    bool decoded=false;
    for(std::uint64_t first=0;first<std::uint64_t(seconds)*rate;first+=block.size()) {
        const auto count=std::min<std::uint64_t>(block.size(),std::uint64_t(seconds)*rate-first);
        for(std::size_t i=0;i<count;++i) {
            const auto n=first+i;
            const auto t=double(n)/rate;
            const auto hop=hopping ? .83*double(n/p.dwell_samples()) : 0.;
            // Independent phase at each RF retune, with simultaneous DATA.
            const auto rotation=std::polar(1.,tau*offset*t+hop);
            const auto data=std::polar(1.,tau*80.*t);
            block[i]=Sample((tx.sample(double(n))+data)*rotation)+Sample(noise(random),noise(random));
        }
        const auto input=std::span(block).first(count);
        if(auto bad=wrong.append(input,first))
            require(!bad->callsign_decoded,"wrong key decoded a wide Auxiliary callsign");
        if(auto found=monitor.append(input,first);found && found->callsign_decoded) {
            require(found->callsign=="blah","wrong wide Auxiliary callsign");
            require(std::abs(found->frequency_hz-(p.receive_audio_center_hz()+nominal+offset))<2.,
                    "wide Auxiliary frequency was not restored");
            decoded=true;
        }
    }
    require(decoded,"wide Auxiliary callsign did not decode");
    for(bool tone:{false,true}) {
        AuxiliaryMonitor negative(p,&key,0,700.);
        std::vector<Sample> iq(std::uint64_t(rate)*seconds);
        for(std::size_t n=0;n<iq.size();++n) {
            const auto t=double(n)/rate;
            iq[n]=Sample(noise(random),noise(random));
            if(tone)iq[n]+=Sample(std::polar(1.,tau*(nominal+offset)*t));
        }
        const auto found=feed(negative,iq);
        require(!found,"noise or an unmodulated tone was reported as an Auxiliary");
    }
    // Strong DATA alone must not be interpreted as a beacon.
    AuxiliaryMonitor data_only(p,&key,0,700.);
    std::vector<Sample> data(std::uint64_t(rate)*seconds);
    for(std::size_t n=0;n<data.size();++n)
        data[n]=Sample(std::polar(1.,tau*(80.+offset)*double(n)/rate));
    require(!feed(data_only,data),"DATA alone was reported as an Auxiliary");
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

void check_single_clean_record() {
    const Profile p{.waveform=Waveform::mid_15};
    const CarrierSettings settings{.data_watts=.002,.helper_watts=.1,.callsign=""};
    const auto n=std::uint64_t(.4*p.iq_rate());
    const CarrierWaveform tx(p,settings,0,n);
    std::vector<Sample> iq(n+p.iq_rate()/50);
    for(std::uint64_t i=0;i<n;++i)iq[i]=Sample(tx.sample(double(i)));
    AuxiliaryMonitor monitor(p,nullptr,0);
    const auto observed=feed(monitor,iq);
    require(observed && observed->callsign.empty() && observed->callsign_decoded && !observed->integration_samples,
            "a single clean blank Auxiliary record required a second record");
    require(std::abs(double(observed->first_sample)-.08*p.iq_rate())<=2.,
            "Auxiliary filter latency shifted the observed record timestamp");
}

void check_aux_only_with_data(bool hopping,std::string callsign,double offset,bool fading=false) {
    Profile p{.waveform=Waveform::mid_15_62,.coded_mfsk=true,.mfsk_looks=1};
    if(hopping) {
        p.rf_shift_hz=14e6;
        configure_fhss(p,Fhss{.mode=FhssMode::fcc,.dwell_ms=40000});
    }
    const auto rate=p.iq_rate();
    constexpr unsigned seconds=16;
    const CarrierSettings settings{.data_watts=4,.helper_watts=4,.callsign=std::move(callsign),.aux_only="+3dB"};
    const auto key=datapump::Crypto::amateur();
    const CarrierWaveform tx(p,settings,0,std::uint64_t(seconds)*rate);
    AuxiliaryMonitor monitor(p,&key,0);
    const auto wrong_key=datapump::Crypto::temporary();
    AuxiliaryMonitor wrong(p,&wrong_key,0);
    datapump::channel_model::detail::FixedGaussianRay direct(1,281),echo(1,714);
    std::vector<std::complex<double>> delay(rate/500);
    std::mt19937_64 random(197);
    std::normal_distribution<float> normal;
    std::vector<Sample> chunk(137),data;
    std::uint64_t word=0, word_start=0;
    unsigned resolved=0, detected=0;
    for(std::uint64_t first=0;first<std::uint64_t(seconds)*rate;first+=chunk.size()) {
        const auto count=std::min<std::uint64_t>(chunk.size(),std::uint64_t(seconds)*rate-first);
        for(unsigned i=0;i<count;++i) {
            const auto n=first+i;
            const auto t=double(n)/rate;
            if(n-word_start==data.size()) {
                if(n)word+=p.address_step();
                word_start=n;
                data=modulate(p,make_schedule(p,key,word),173);
            }
            auto wanted=tx.sample(double(n))+std::complex<double>(data[n-word_start]);
            if(fading) {
                const auto delayed=std::exchange(delay[n%delay.size()],wanted);
                wanted=(wanted*direct.value(t)+delayed*echo.value(t))/std::sqrt(2.);
            }
            chunk[i]=Sample(wanted*std::polar(1.,2*std::numbers::pi*(offset*t+.5*.03*t*t)))+
                Sample(normal(random)*1.e-7,normal(random)*1.e-7);
        }
        const auto input=std::span(chunk).first(count);
        if(fading) {
            const auto unrelated=wrong.append(input,first);
            require(!unrelated || !unrelated->callsign_decoded,"wrong key resolved an Auxiliary callsign");
        }
        if(const auto observed=monitor.append(input,first)) {
            ++detected;
            if(!observed->callsign_decoded)continue;
            if(observed->callsign!=settings.callsign)
                throw std::runtime_error("DATA interference decoded ["+observed->callsign+"] instead of ["+
                    settings.callsign+"] at sample "+std::to_string(observed->first_sample));
            require(observed->first_sample<first+count && observed->first_sample+rate*.35>=first,
                    "Auxiliary antialias filter did not compensate its delay");
            ++resolved;
        }
    }
    require(detected>0,"modest-power Auxiliary not detected with DATA");
    // The equalizer needs at least four pairs of padding. Longer calls
    // may stay unresolved in fading, but must never be shortened.
    if(!fading || settings.callsign.size()<=8)
        require(resolved>0,"modest-power Auxiliary remained unresolved with DATA");
}

// Fixed training cases 11/23 were used to choose the 20 ms reversal
// apertures. These untouched seeds test different fading and thermal noise.
void check_weak_disturbed(unsigned seed,bool aux_only=false) {
    const Profile p{.waveform=Waveform::mid_15_62,.coded_mfsk=true,.mfsk_looks=80};
    const auto rate=p.iq_rate();
    CarrierSettings settings{.data_watts=.002,.helper_watts=.1,.callsign="blah"};
    if(aux_only)settings.aux_only="100mW";
    constexpr unsigned seconds=120;
    const CarrierWaveform tx(p,settings,0,std::uint64_t(seconds)*rate);
    datapump::channel_model::detail::FixedGaussianRay direct(10,seed),echo(10,seed+37);
    std::mt19937_64 random(seed);
    std::normal_distribution<float> normal;
    // 2 mW, 130 dB loss, -137 dBm/Hz. Unit DATA power has C/N0=10.0103 dB-Hz.
    const auto sigma=std::sqrt(rate/(2*std::pow(10.,10.0102999566/10)));
    AuxiliaryMonitor monitor(p,nullptr,0);
    std::vector<Sample> chunk(137);
    unsigned observations=0;
    for(std::uint64_t first=0;first<std::uint64_t(seconds)*rate;first+=chunk.size()) {
        const auto count=std::min<std::uint64_t>(chunk.size(),std::uint64_t(seconds)*rate-first);
        for(unsigned i=0;i<count;++i) {
            const auto n=first+i;
            const auto t=double(n)/rate;
            const auto wanted=(tx.sample(double(n))*direct.value(t)+
                tx.sample(double(n)-rate*.003)*echo.value(t))/std::sqrt(2.);
            const auto rotation=std::polar(1.,2*std::numbers::pi*(13*t+.5*.03*t*t));
            chunk[i]=Sample(wanted*rotation)+Sample(normal(random)*sigma,normal(random)*sigma);
        }
        if(const auto observed=monitor.append(std::span(chunk).first(count),first)) {
            require(observed->callsign.empty(),"weak beacon invented recoverable callsign text");
            require(observed->integration_samples && observed->first_sample<first &&
                    observed->integration_samples<=std::uint64_t(103*rate) &&
                    observed->first_sample+observed->integration_samples<=first+count,
                    "weak beacon did not describe its actual bounded observation interval");
            const auto middle=(observed->first_sample+.5*observed->integration_samples)/rate;
            require(std::abs(observed->frequency_hz-(3050+13+.03*middle))<6.,
                    "weak beacon frequency followed an offset alias");
            require(observed->power_db>-10 && observed->power_db<(aux_only?25:15),
                    "weak beacon level included the noise or combined pilot power");
            ++observations;
        }
    }
    require(observations>0,"weak disturbed Auxiliary did not accumulate a visible beacon");
}

void check_weak_wide_reversal(bool hopping,double offset,unsigned seed,bool reverse=true) {
    Profile p{.waveform=Waveform::mid_15_62,.coded_mfsk=true,.mfsk_looks=1};
    p.rf_shift_hz=14.e6;
    if(hopping)configure_fhss(p,Fhss{.mode=FhssMode::fcc,.dwell_ms=40000});
    const auto rate=p.iq_rate();
    const auto key=datapump::Crypto::amateur();
    const CarrierSettings settings{.data_watts=.002,.helper_watts=.1,.callsign="blah",.aux_only="+3dB"};
    constexpr unsigned seconds=112;
    const CarrierWaveform tx(p,settings,0,std::uint64_t(seconds)*rate);
    AuxiliaryMonitor monitor(p,&key,0,580.2);
    AuxiliaryMonitor interrupted(p,&key,0,580.2);
    datapump::channel_model::detail::FixedGaussianRay direct(1,seed),echo(1,seed+37);
    std::vector<std::complex<double>> delay(rate/500);
    std::mt19937_64 random(seed);
    std::normal_distribution<float> normal;
    // 2 mW DATA, 120 dB loss and -137 dBm/Hz give C/N0=20.0103 dB-Hz.
    const auto sigma=std::sqrt(rate/(2*std::pow(10.,20.0102999566/10)));
    const auto nominal=carrier_frequencies(p).auxiliary_hz-p.transmit_audio_center_hz();
    std::vector<Sample> chunk(137),data;
    std::uint64_t word=0,word_start=0;
    unsigned observations=0;
    for(std::uint64_t first=0;first<std::uint64_t(seconds)*rate;first+=chunk.size()) {
        const auto count=std::min<std::uint64_t>(chunk.size(),std::uint64_t(seconds)*rate-first);
        for(unsigned i=0;i<count;++i) {
            const auto n=first+i;
            const auto t=double(n)/rate;
            if(n-word_start==data.size()) {
                if(n)word+=p.address_step();
                word_start=n;
                data=modulate(p,make_schedule(p,key,word),unsigned(word*163+71)%1024);
            }
            auto beacon=tx.sample(double(n));
            // Fixed-dial control with the very same envelope, keyed
            // metadata, noise and fading, but no reversal at 160 ms.
            if(!reverse && n%(rate*2/5)>=rate*4/25)beacon=-beacon;
            const auto source=std::complex<double>(data[n-word_start])+beacon;
            const auto delayed=std::exchange(delay[n%delay.size()],source);
            const auto wanted=(source*direct.value(t)+delayed*echo.value(t))/std::sqrt(2.);
            // Retunes may reset phase. Preserve a slowly changing frequency
            // error within each dwell and let the two rays fade independently.
            const auto hop=hopping ? std::floor(t/40.) : 0.;
            const auto rotation=std::polar(1.,tau*(offset*t+.001*t*t)+.83*hop);
            chunk[i]=Sample(wanted*rotation)+Sample(normal(random)*sigma,normal(random)*sigma);
        }
        const auto input=std::span(chunk).first(count);
        // Break the capture every 20 s, before the first 64-record test.
        if(hopping && first<60ULL*rate && first%(20ULL*rate)>=chunk.size())
            require(!interrupted.append(input,first),"weak wide detection bridged a capture gap");
        if(const auto observed=monitor.append(input,first)) {
            require(reverse,"weak wide detector admitted a reference with the reversal removed");
            require(!observed->callsign_decoded && observed->callsign.empty(),
                    "weak wide beacon invented a callsign");
            require(observed->integration_samples>=25ULL*rate &&
                    observed->integration_samples<=103ULL*rate &&
                    observed->first_sample+observed->integration_samples<=first+count,
                    "weak wide beacon used an invalid observation interval");
            const auto middle=(observed->first_sample+.5*observed->integration_samples)/rate;
            require(std::abs(observed->frequency_hz-(p.receive_audio_center_hz()+nominal+offset+.002*middle))<8.,
                    "weak wide beacon followed an offset alias");
            ++observations;
        }
    }
    require(!reverse || observations>0,"weak wide Auxiliary missed the phase reversal");
}

void check_long_background_and_quiet() {
    const Profile p{.copies=1,.waveform=Waveform::mid_15_62,.coded_mfsk=true,.mfsk_looks=1};
    const auto rate=p.iq_rate();
    const auto frequencies=carrier_frequencies(p);
    const auto center=p.transmit_audio_center_hz();
    constexpr unsigned seconds=180;
    for(unsigned mode:{0u,1u,2u,3u}) {
        AuxiliaryMonitor monitor(p,nullptr,0);
        AuxiliaryMonitor wide(p,nullptr,0,580.2);
        std::mt19937_64 random(41071+139*mode);
        std::normal_distribution<float> normal;
        std::complex<double> colored{};
        std::vector<Sample> chunk(137),data;
        const CarrierSettings settings{.data_watts=.002,.helper_watts=40.,.callsign=""};
        const CarrierWaveform beacon(p,settings,0,3ULL*rate);
        datapump::channel_model::detail::FixedGaussianRay direct(10,831+mode);
        const auto key=datapump::Crypto::amateur();
        std::uint64_t word=UINT64_MAX;
        double phase=0;
        for(std::uint64_t first=0;first<std::uint64_t(seconds)*rate;first+=chunk.size()) {
            const auto count=std::min<std::uint64_t>(chunk.size(),std::uint64_t(seconds)*rate-first);
            for(unsigned i=0;i<count;++i) {
                const auto n=first+i;
                const auto t=double(n)/rate;
                Sample sample{normal(random)*20,normal(random)*20};
                if(mode==1) {
                    colored=.999*colored+std::complex<double>(sample)*std::sqrt(1-.999*.999);
                    sample=Sample(colored*std::polar(1.,2*std::numbers::pi*(frequencies.auxiliary_hz-center+19.3)*t));
                }
                if(mode==2) {
                    const auto index=n/p.block_samples();
                    if(index!=word){word=index;data=modulate(p,make_schedule(p,key,word),unsigned(word*163+71)%1024);}
                    auto wanted=std::complex<double>(data[n%data.size()]);
                    for(const auto hz:{frequencies.low_hz,frequencies.high_hz})
                        wanted+=50.*std::polar(1.,2*std::numbers::pi*(hz-center)*t);
                    if(n%(rate*4)==0)phase=std::generate_canonical<double,53>(random)*2*std::numbers::pi;
                    const auto in_hop=n%(rate*4);
                    const auto gate=in_hop<rate*.08 || in_hop>rate*3.92 ? 0. : 1.;
                    sample+=Sample(gate*wanted*direct.value(t)*std::polar(1.,phase+2*std::numbers::pi*17*t));
                }
                if(mode==3)sample+=Sample(beacon.sample(double(n)));
                chunk[i]=sample;
            }
            if(const auto observed=monitor.append(std::span(chunk).first(count),first)) {
                require(mode==3,"long noise, DATA or pilots alone admitted as Auxiliary");
                require(observed->first_sample<3ULL*rate,
                        "an ended beacon refreshed its timestamp from later quiet noise");
                require(first<107ULL*rate,"weak accumulation retained a beacon beyond its measured support");
            }
            if(mode!=3 && first<112ULL*rate) {
                for(unsigned i=0;i<count;++i)
                    chunk[i]*=Sample(std::polar(1.,tau*484*(first+i)/rate));
                require(!wide.append(std::span(chunk).first(count),first),
                        "wide acquisition admitted noise, DATA or pilots alone as Auxiliary");
            }
        }
    }
}

void check_offset_pilots(Waveform grid,double ppm,double offset) {
    const Profile p{.copies=1,.waveform=grid};
    const auto rate=p.iq_rate();
    const auto key=datapump::Crypto::amateur();
    const auto wrong_key=datapump::Crypto::temporary();
    const CarrierSettings settings{.data_watts=.002,.helper_watts=1500.,.callsign="K1TEST"};
    const CarrierWaveform tx(p,settings,0,4ULL*rate,{},&key);
    AuxiliaryMonitor monitor(p,&key,0), wrong(p,&wrong_key,0);
    // There is no DATA in this capture. The pilots must not produce a
    // DATA admission, and the transmitted call is unavailable to either RX.
    Receiver rx(p,key,Search{.ordinal_count=1,.carrier_radius_hz=15.625f,.workers=1,
        .compute=Compute::cpu,.keep_detector=false,.spread=false});
    std::array<Sample,137> chunk{};
    unsigned decoded=0;
    for(int first=0;first<4*rate;first+=int(chunk.size())) {
        const int count=std::min(int(chunk.size()),4*rate-first);
        for(int i=0;i<count;++i) {
            const auto t=double(first+i)/rate;
            chunk[i]=Sample(tx.sample((first+i)*(1+ppm*1.e-6))*
                std::polar(1.,2*std::numbers::pi*(offset*t+.015*t*t)));
        }
        const auto input=std::span(chunk).first(count);
        const auto unrelated=wrong.append(input,first);
        require(!unrelated || !unrelated->callsign_decoded,"wrong key resolved a pilot-backed callsign");
        if(auto obs=monitor.append(input,first);obs && obs->callsign_decoded) {
            require(obs->callsign=="K1TEST","pilot leakage produced an incorrect callsign");
            require(std::abs(obs->frequency_hz-(3050+offset+1500*ppm*1.e-6))<.3,
                    "Auxiliary frequency followed a pilot alias");
            ++decoded;
        }
        for(const auto& r:rx.push(input))
            require(r.decision!=Decision::data,"Helper alone produced a DATA admission");
    }
    require(decoded>0,"strong offset pilots masked a flat-channel callsign");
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
    require(observed && observed->callsign=="K1TEST" && observed->callsign_decoded,"keyed callsign not recovered");
    AuxiliaryMonitor undated(p,&key);
    const auto unavailable=feed(undated,iq);
    require(unavailable && unavailable->callsign.empty() && !unavailable->callsign_decoded,
            "keyed metadata decoded without UTC anchor");
}
}
int main() {
    try {
        check_wide_auxiliary(false,-485.);
        check_wide_auxiliary(true,485.);
        check_wide_auxiliary(true,485.,true);
        for(auto rate:{Waveform::mid_15,Waveform::fast_31,Waveform::fast_62})check_pilot_tuning(rate);
        Profile p;
        p.waveform=Waveform::standard;
        exercise(p,0);
        exercise(p,0,true);
        exercise(p,0,true,false,true);
        exercise(p,0,true,true,true);
        check_keyed(datapump::Crypto::amateur());
        check_keyed(datapump::Crypto::temporary());
        check_offset_pilots(Waveform::fast_31,-92.,-11.);
        check_offset_pilots(Waveform::fast_62,89.,12.);
        check_background(Profile{.waveform=Waveform::mid_15});
        check_background(Profile{.waveform=Waveform::fast_62});
        check_unresolved_beacon();
        check_single_clean_record();
        check_aux_only_with_data(false,"blah",13);
        check_aux_only_with_data(true,"blah",13);
        check_aux_only_with_data(true,"N9ABC",-21);
        for(const auto call:{"","K1TEST","123456789","ABCDEFGHIJKLMNOP"})
            check_aux_only_with_data(true,call,13,true);
        check_weak_disturbed(197);
        check_weak_disturbed(281);
        check_weak_disturbed(977,true);
        check_weak_wide_reversal(false,484.,1277);
        check_weak_wide_reversal(false,484.,1277,false);
        check_weak_wide_reversal(true,-484.,1871);
        check_long_background_and_quiet();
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
