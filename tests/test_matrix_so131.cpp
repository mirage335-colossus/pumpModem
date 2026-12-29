// SO-131's measured slow relaxation is a channel hypothesis. The
// receiver is not given the gain, relaxation, onset, phase or payload.
#include "matrix/coded_mfsk.hpp"
#include "datapump/crypto.hpp"
#include "../src/matrix/fm_relay.hpp"

#include <array>
#include <iostream>
#include <numbers>
#include <random>

namespace {
using namespace datapump::matrix;
void require(bool ok, const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}

constexpr unsigned ordinal = 17;

// Independent synthetic examples, away from the archived callsign,
// ordinal and timestamp. One lost stretch plus a slow bias ramp.
std::vector<Sample> distorted(const Profile& p, const datapump::Crypto& key, std::span<const unsigned> payload,
                              std::size_t onset, double gain, double tau) {
    const auto n = p.tone_samples();
    const unsigned width = payload.size();
    std::vector<DataTone> transmitted(width*p.tone_count());
    for (unsigned lane=0; lane<width; ++lane) {
        const auto schedule = make_schedule(p,key,ordinal+lane);
        for (unsigned i=0; i<schedule.tones.size(); ++i)
            transmitted[p.mfsk_interleaved_tone(lane,i,width)] =
                selected_tone(schedule.tones[i],payload[lane]^schedule.word_mask);
    }
    std::vector<Sample> iq((width+1)*p.max_word_samples()+onset+2*n+2048);
    std::mt19937 rng(1093);
    const auto noise = [&] { return float(double(rng())/4294967296.-.5); };
    for (auto& z : iq) z = {noise(),noise()};
    const auto decay = std::exp(-1./(p.iq_rate_hz()*tau));
    double previous = 0, response = 0;
    for (unsigned i=0; i<transmitted.size(); ++i) {
        const auto& t = transmitted[i];
        const auto hz = p.position_hz(t.position);
        response += hz - previous;
        previous = hz;
        double phase = .25*t.phase_quarters;
        for (unsigned k=0; k<n; ++k) {
            const auto at = i*n+k;
            if (i<12 || i>=25)
                iq[onset+at] += std::polar(.45f,float(2*std::numbers::pi*phase));
            phase += (-540.+4.*at/p.iq_rate_hz()+gain*response)/p.iq_rate_hz();
            response *= decay;
        }
    }
    return iq;
}

void check() {
    const auto key = datapump::Crypto::amateur();
    const Profile p{.copies=2,.waveform=Waveform::mid_15_62,.audio_carrier_hz=1850.,.coded_mfsk=true,
                    .mfsk_looks=10,.mfsk_blind_limit=1};
    Search s{.first_ordinal=ordinal,.ordinal_count=1,.quiet_slots=1,.carrier_radius_hz=290.f,.wide_offset_guard_hz=85.f,
             .workers=1,.compute=Compute::cpu,.keep_detector=false,.spread_bins=10,
             .acquisition_window_samples=unsigned(5*p.tone_samples()),.carrier_slew_hz_per_second=.05f,.mfsk_offset_windows=true};
    const auto ordinary = s;
    require(!s.so131_jump_recovery, "Enabled relay-specific search on unrelated links");
    s.so131_jump_recovery = true;
    require(detail::MfskBank::workspace(p,s)>detail::MfskBank::workspace(p,ordinary),
            "Missing SO-131 peak-history budget");
    std::array<std::uint8_t,64> a{}, b{};
    a.fill(0x53);
    b.fill(0x7c);
    const auto wrong_key=datapump::Crypto::from_independent_roots(a,b);
    const auto onset = 3*p.tone_samples()+79;
    for (const auto payload : {379u,822u}) {
        const auto iq = distorted(p,key,std::span(&payload,1),onset,payload==379 ? 1.36 : 1.04,
                                  payload==379 ? .48 : .67);
        require(Receiver(p,key,ordinary).push(iq).empty(), "Distorted fixture no longer isolates jump recovery");
        const auto split = onset+p.max_word_samples()+2*p.tone_samples();
        std::optional<Receipt> first;
        for (bool detector : {false,true}) {
            auto search = s;
            search.keep_detector = detector;
            Receiver rx(p,key,search);
            auto prefix = std::span(iq).first(split);
            std::vector<Receipt> receipts;
            while (!prefix.empty()) {
                const auto n=detector ? std::min<std::size_t>(631,prefix.size()) : prefix.size();
                const auto block=rx.push(prefix.first(n));
                receipts.insert(receipts.end(),block.begin(),block.end());
                prefix=prefix.subspan(n);
            }
            require(receipts.size()==1 && receipts[0].decision==Decision::data &&
                    receipts[0].payload==payload && receipts[0].ordinal==ordinal &&
                    receipts[0].so131_jumps && receipts[0].score>receipts[0].cutoff &&
                    receipts[0].cutoff>s.energy_cutoff_for(p,true) &&
                    !receipts[0].satellite_tracking_bins,
                    "SO-131 jump search failed or lost threshold charge");
            if (first) require(first->score==receipts[0].score && first->first_sample==receipts[0].first_sample,
                               "Ingress chunk boundaries changed SO-131 evidence");
            else first=receipts[0];
            const auto quiet=rx.push(std::span(iq).subspan(split));
            require(quiet.size()==1 && quiet[0].decision==Decision::complete &&
                    !quiet[0].so131_jumps && quiet[0].scored_through<=iq.size(),
                    "SO-131 did not close on observed quiet");
        }
        auto wrong = s;
        ++wrong.first_ordinal;
        require(Receiver(p,key,wrong).push(iq).empty(),"SO-131 accepted an unrelated address");
        require(Receiver(p,wrong_key,s).push(iq).empty(),"SO-131 accepted an unrelated key");
        auto clipped=iq;
        std::fill(clipped.begin()+onset+6*p.tone_samples(),clipped.end(),Sample{});
        require(Receiver(p,key,s).push(clipped).empty(),"SO-131 accepted an isolated short run");
        Receiver rx(p,key,s);
        require(rx.push(std::span(iq).first(split/2)).empty(),"SO-131 admitted a partial word");
        rx.discontinuity();
        require(rx.push(clipped).empty(),"SO-131 retained jump evidence across a gap");
        auto flat=modulate(p,make_schedule(p,key,ordinal),payload);
        flat.resize(flat.size()+2*p.tone_samples());
        const auto good=Receiver(p,key,s).push(flat);
        const auto control=Receiver(p,key,ordinary).push(flat);
        require(good.size()==control.size() && !good.empty() && good[0].decision==Decision::data &&
                !good[0].so131_jumps && good[0].payload==payload && good[0].score==control[0].score,
                "Jump search displaced ordinary admission");
    }

    const std::vector<Sample> carrier(2*p.max_word_samples(),Sample{1.f,0.f});
    require(Receiver(p,key,s).push(carrier).empty(),"Stationary carrier passed SO-131 admission");

    auto slow=p;
    slow.mfsk_looks=40;
    const unsigned payload=163;
    const auto tail=distorted(slow,key,std::span(&payload,1),onset,1.36,.59);
    const auto held=Receiver(slow,key,s).push(tail);
    require(held.size()==2 && held[0].so131_jumps && held[0].payload==payload &&
            held[1].decision==Decision::complete,"Lost SO-131 transitions across long relaxing holds");

    // Each lane visits different neighbours in every stripe. All five
    // words must survive the same physical gap without a cross-lane crib.
    auto interleaved=p;
    constexpr std::array page{379u,122u,793u,219u,571u};
    interleaved.copies=3;
    interleaved.mfsk_looks=4;
    interleaved.mfsk_blind_limit=page.size();
    s.acquisition_window_samples=unsigned(5*interleaved.tone_samples());
    const auto iq=distorted(interleaved,key,page,3*interleaved.tone_samples()+79,1.36,.45);
    const auto data=Receiver(interleaved,key,s).push(iq);
    require(data.size()==page.size(),"Incomplete or spurious SO-131 interleaved group");
    for (unsigned i=0; i<page.size(); ++i)
        require(data[i].decision==Decision::data && data[i].so131_jumps &&
                data[i].mfsk_depth==page.size() && data[i].payload==page[i],
                "SO-131 jump recovery mixed interleaved lanes");
}

Profile so131_profile(Waveform waveform, unsigned looks) {
    Profile p;
    p.copies=4;
    p.address_mode=AddressMode::utc;
    p.waveform=waveform;
    p.satellite_channel=SatelliteChannel::scheduled(101101);
    p.coded_mfsk=true;
    p.mfsk_looks=looks;
    p.so131_narrow=true;
    p.mfsk_blind_limit=7;
    p.validate();
    return p;
}

template<class F> void rejects(F&& f, const char* reason) {
    bool did=false;
    try { f(); } catch (const std::invalid_argument&) { did=true; }
    require(did,reason);
}

void so131_waveform_contract() {
    const auto key=datapump::Crypto::amateur();
    constexpr auto requested=UtcTime{std::chrono::seconds{1'800'000'000}};
    const std::array<std::uint16_t,3> words{379,822,163};
    const auto exercise=[&](Waveform waveform,unsigned looks,double spacing) {
        auto p=so131_profile(waveform,looks);
        require(p.position_count()==16 && std::abs(p.tone_spacing_hz()-spacing)<1.e-9,
                "SO-131 did not select its sixteen-position physical alphabet");
        const double low=spacing==31.25?-250.:-500.;
        const double high=spacing==31.25?218.75:437.5;
        require(std::abs(p.position_hz(p.position_begin())-low)<1.e-9 &&
                std::abs(p.position_hz(p.position_begin()+15*p.position_stride())-high)<1.e-9,
                "SO-131 alphabet escaped its centered narrow frequency extent");
        require(detail::so131_command_band(p)==std::pair{datapump::satellite::so131_low_hz,
                                                       datapump::satellite::so131_high_hz},
                "SO-131 physical command band shrank with its desired tone alphabet");
        auto low_audio=p;
        low_audio.audio_carrier_hz=1000.;
        low_audio.validate(); // Its desired tones still fit positive audio.
        rejects([&]{(void)detail::so131_precompensation(low_audio,true);},
                "SO-131 PCM inverse accepted commands below the usable USB audio band");
        (void)detail::so131_precompensation(low_audio,false);
        low_audio.audio_carrier_hz=1175.;
        (void)detail::so131_precompensation(low_audio,true);
        require(p.mean_word_seconds()>10.24,"SO-131 test no longer exercises a multi-section word");
        auto console_bound=p;
        console_bound.satellite_channel=SatelliteChannel::console(101101);
        console_bound.validate();

        auto wrong=p; wrong.satellite_channel=SatelliteChannel::scheduled(25544);
        rejects([&]{wrong.validate();},"SO-131 narrow profile accepted another satellite channel");
        wrong=p; wrong.satellite_channel=SatelliteChannel::console(25544);
        rejects([&]{wrong.validate();},"SO-131 narrow profile accepted another console channel");
        wrong=p; wrong.satellite_channel.reset();
        rejects([&]{wrong.validate();},"SO-131 narrow profile accepted a missing satellite channel");
        wrong=p; wrong.fm_compact=true;
        rejects([&]{wrong.validate();},"SO-131 narrow profile was conflated with compact FM-D");
        wrong=p; wrong.hopping=true;
        rejects([&]{wrong.validate();},"SO-131 narrow profile accepted hopping");
        wrong=p; wrong.fhss.mode=FhssMode::list;
        rejects([&]{wrong.validate();},"SO-131 narrow profile accepted an FHSS schedule");

        const auto opened=utc_data_start_at_or_after(requested,p);
        const auto opening=utc_opening_address(opened,p);
        const auto first=utc_transmit_word_address(p,opened,0);
        // Choose legal low-mean words. Independently map each logical
        // placement into the physical train the peer must receive.
        auto payloads=words;
        std::vector<DataTone> expected(words.size()*p.tone_count());
        for(std::size_t lane=0;lane<words.size();++lane) {
            const auto peer=detail::transmission_word_schedule(p,key,first,lane,opening);
            double lowest=0.;
            for(unsigned w=0;w<1024;++w) {
                double sum=0.;
                for(const auto& tone:peer.tones)sum+=p.position_hz(tone.position[w^peer.word_mask]);
                if(sum<lowest){lowest=sum;payloads[lane]=w;}
            }
            for(std::size_t i=0;i<peer.tones.size();++i)
                expected[p.mfsk_interleaved_tone(lane,i,words.size())]=
                    selected_tone(peer.tones[i],payloads[lane]^peer.word_mask);
        }
        detail::TransmissionWordContext context(p,key,first,opening,payloads);
        std::vector<Sample> train;
        std::vector<AudioWaveform> waves;
        train.reserve(payloads.size()*p.max_word_samples());
        for(std::size_t w=0;w<payloads.size();++w) {
            const auto prepared=context.prepare(w);
            waves.emplace_back(p,prepared.schedule,prepared.payload,.7f,p.audio_samples(train.size()),prepared.adjacent);
            for(std::size_t i=0;i<p.tone_count();++i) {
                const auto& a=expected[w*p.tone_count()+i];
                const auto& b=waves.back().tones()[i];
                require(a.position==b.position && a.phase_quarters==b.phase_quarters && p.contains_position(a.position),
                        "SO-131 interleaved schedule escaped its keyed sixteen-tone grid");
            }
            auto block=modulate(p,prepared.schedule,prepared.payload,0.45f,prepared.adjacent);
            train.insert(train.end(),block.begin(),block.end());
        }
        const auto original=train;
        detail::precompensate_so131(train,p,key,first,opening,payloads,{});
        for(std::size_t i=1;i<train.size();++i) {
            const auto f=std::arg(train[i]*std::conj(train[i-1]))*p.iq_rate_hz()/(2*std::numbers::pi);
            require(std::isfinite(f) && f>=datapump::satellite::so131_low_hz-0.1 &&
                    f<=datapump::satellite::so131_high_hz+0.1,
                    "SO-131 interleaved IQ drive exceeded the bounded command envelope");
            require(std::abs(std::abs(train[i])-std::abs(original[i]))<2.e-6,
                    "SO-131 IQ inverse changed the RF envelope");
        }

        auto sample_only=original;
        auto old_inverse=detail::so131_precompensation(p,false);
        for(auto& z:sample_only) z*=Sample(std::polar(1.,old_inverse.correction(z)));
        const auto pinned=[&](std::span<const Sample> samples) {
            std::size_t count=0;
            for(std::size_t i=1;i<samples.size();++i) {
                const auto f=std::arg(samples[i]*std::conj(samples[i-1]))*p.iq_rate_hz()/(2*std::numbers::pi);
                count+=f<datapump::satellite::so131_low_hz+1. || f>datapump::satellite::so131_high_hz-1.;
            }
            return count;
        };
        require(pinned(train)<=pinned(sample_only),
                "SO-131 section planner increased edge pinning on a biased train");
        // The regularized inverse can itself eliminate all limiting on
        // these keyed words. A sustained legal target still exercises an
        // offset that the bounded forecast must find on the wider grid.
        if (spacing==62.5) {
            const DataTone held{static_cast<std::uint16_t>(p.position_begin()+p.position_stride()),0};
            const auto size=p.max_word_samples();
            std::vector<Sample> planned(size),fixed(size);
            const double hz=p.position_hz(held.position);
            for (std::size_t i=0;i<size;++i)
                planned[i]=fixed[i]=std::polar(1.f,float(std::remainder(
                    2.*std::numbers::pi*hz*i/p.iq_rate_hz(),2.*std::numbers::pi)));
            auto bounded=detail::so131_precompensation(p,false);
            auto unshifted=detail::so131_precompensation(p,false);
            detail::so131_sections(bounded,p.tone_count(),p.tone_samples(),p.iq_rate(),0,size,
                [&](std::size_t){return held;},[&](std::size_t at,std::size_t count) {
                    for (auto& z:std::span(planned).subspan(at,count))
                        z*=Sample(std::polar(1.,bounded.correction(z)));
                });
            for (auto& z:fixed) z*=Sample(std::polar(1.,unshifted.correction(z)));
            require(bounded.whole_word() && pinned(planned)<pinned(fixed),
                    "SO-131 regularized forecast missed a feasible common offset");
        }

        const auto render=[&](std::size_t chunk,double doppler,double phase=0.) {
            auto inverse=detail::so131_precompensation(p,true);
            std::vector<float> out(p.audio_samples(train.size()));
            std::array<double,1024> tuning{};
            std::size_t cursor=0;
            for(const auto& wave:waves) {
                for(std::size_t at=0;at<wave.size_samples();) {
                    const auto n=std::min(chunk,wave.size_samples()-at);
                    for(std::size_t j=0;j<n;++j)
                        tuning[j]=phase+2*std::numbers::pi*doppler*(cursor+j)/audio_rate;
                    require(detail::render_so131(inverse,wave,std::span(out).subspan(cursor,n),at,
                                                 std::span(tuning).first(n))==n,
                            "SO-131 real-audio renderer dropped a callback slice");
                    at+=n;
                    cursor+=n;
                }
            }
            require(cursor==out.size(),"SO-131 PCM and IQ train durations disagree");
            return out;
        };
        const auto pcm=render(1024,41.), split=render(227,41.);
        const auto base=render(227,0.), quadrature=render(227,0.,-std::numbers::pi/2.);
        for(std::size_t i=0;i<pcm.size();++i) {
            const double phase=2*std::numbers::pi*41.*i/audio_rate;
            require(std::abs(pcm[i]-split[i])<2.e-7 && std::abs(pcm[i])<.70001f,
                    "SO-131 real audio depends on callback chunking or exceeds its amplitude");
            // Ground Doppler is an independent post-compensation tuning term.
            require(std::abs(pcm[i]-(base[i]*std::cos(phase)-quadrature[i]*std::sin(phase)))<3.e-7,
                    "SO-131 inverse canceled ground Doppler");
        }
        // Check the actual analytic phase of the two real renders, over
        // word and section boundaries. Compare each hold with the IQ path.
        const auto audio=[&](std::size_t i){return std::complex<double>{base[i],quadrature[i]};};
        const double scale=audio_rate/(2.*std::numbers::pi);
        for(std::size_t i=1;i<base.size();++i) {
            if(std::abs(audio(i-1))<.01||std::abs(audio(i))<.01)continue;
            const double hz=std::arg(audio(i)*std::conj(audio(i-1)))*scale-p.transmit_audio_center_hz();
            require(hz>=datapump::satellite::so131_low_hz-.01&&hz<=datapump::satellite::so131_high_hz+.01,
                    "SO-131 USB-D drive exceeded the command envelope");
        }
        for(std::size_t i=p.tone_samples()/2;i<train.size();i+=p.tone_samples()) {
            const auto at=p.audio_samples(i);
            const auto hz=std::arg(audio(at)*std::conj(audio(at-1)))*scale-p.transmit_audio_center_hz();
            const auto iq=std::arg(train[i]*std::conj(train[i-1]))*p.iq_rate_hz()/(2.*std::numbers::pi);
            require(std::abs(hz-iq)<1.,"SO-131 PCM and simulated IQ diverged on a hold");
        }
        auto reset=detail::so131_precompensation(p,true);
        (void)reset.correction({1.f,0.f});
        (void)reset.correction({0.f,1.f});
        require(reset.correction({})==0. && reset.correction({1.f,0.f})==0.,
                "SO-131 quiet sample did not reset compensation state");
    };
    exercise(Waveform::mid_15_31,5,31.25);
    exercise(Waveform::mid_15_62,10,62.5);

    // Forecast and emitted recurrence agree at both native output rates,
    // including a reversal and the state retained from the preceding hold.
    const auto p=so131_profile(Waveform::mid_15_62,10);
    for (const bool pcm : {false,true}) {
        auto inverse=detail::so131_precompensation(p,pcm);
        const double rate=pcm?audio_rate:p.iq_rate_hz();
        const double center=pcm?p.transmit_audio_center_hz():0.;
        const auto step=inverse.forecast(1.);
        require(step.decay>0. && step.decay<1.,"SO-131 inverse lost its background regularization");
        double phase=0.,expected=0.;
        (void)inverse.correction({1.f,0.f});
        for (double hz : {125.,-125.}) {
            expected=step.decay*expected+step.frequency_gain*hz;
            for (unsigned i=0;i<unsigned(rate);++i) {
                phase=std::remainder(phase+2.*std::numbers::pi*(center+hz)/rate,2.*std::numbers::pi);
                (void)inverse.correction(Sample(std::polar(1.,phase)));
            }
            require(std::abs(inverse.background_hz()-expected)<.001,
                    "SO-131 section forecast diverged from the emitted regularized state");
        }
    }
}
// Exercise the native hold likelihood without giving it a word, shift,
// fade or chirp hypothesis. The field replay separately tests selection
// by the streaming receiver and its physical quiet observations.
void check_tracks() {
    const auto key=datapump::Crypto::amateur();
    for (const auto waveform:{Waveform::mid_15_31,Waveform::mid_15_62}) {
        const bool dense=waveform==Waveform::mid_15_31;
        auto p=so131_profile(waveform,dense?5:10);
        p.mfsk_blind_limit=2;
        Search s;
        s.so131_jump_recovery=true;
        s.mfsk_offset_windows=true;
        s.spread=true;
        s.spread_bins=dense?19:12;
        const auto step=p.tone_spacing_hz();
        const auto hold=p.tone_samples();
        const auto address=utc_transmit_word_address(p,utc_data_start_at_or_after(
            UtcTime(std::chrono::seconds(1'800'000'000)),p),0);
        std::uint16_t mask,unused;
        const auto code=make_mfsk_code(p,key,address,mask);
        const auto other=make_mfsk_code(p,key,address+1,unused);
        auto ordinary=s;
        ordinary.so131_jump_recovery=false;
        require(detail::So131Tracks::workspace(p,s,1000)>0 &&
                !detail::So131Tracks::workspace(p,ordinary,1000),
                "Missing or unconditional SO-131 hold workspace");
        auto generic=p;
        generic.so131_narrow=false;
        require(!detail::So131Tracks::eligible(generic,s),
                "Narrow hold search leaked into ordinary FSK");
        detail::MfskBank bank(p,s);
        // Each test reverses the slope halfway through. The middle run
        // alone is present. Detection must survive silent edges, and
        // losing the entire middle must clear any earlier evidence.
        constexpr float cutoff=9.7f;
        for (int shift:{-3,-1,0,1,3}) {
            const unsigned word=unsigned(689+shift*17);
            auto iq=modulate(p,make_schedule(p,key,address),word);
            double phase=0.;
            const double sweep=shift ? (dense ? 80. : std::abs(shift)==1 ? 160. : 320.) : 0.;
            for (std::size_t i=0;i<iq.size();++i) {
                const double t=(double(i%hold)+.5)/hold-.5;
                const auto hz=shift*step+(i<iq.size()/2?sweep:-sweep)*t/.6;
                if (i<iq.size()/4 || i>=3*iq.size()/4) iq[i]={};
                else iq[i]*=Sample(std::polar(1.,phase));
                phase=std::remainder(phase+2.*std::numbers::pi*hz/p.iq_rate_hz(),2.*std::numbers::pi);
            }
            bank.reset(0);
            bank.update(0,iq,{});
            const auto hit=bank.score_tracks(code,0,0.,cutoff);
            require(hit.score>cutoff && (hit.word^mask)==word && hit.work==words*detail::So131Tracks::centers,
                    "SO-131 hold tracks lost a reversing sweep or shifted grid");
            require(bank.score_tracks(other,0,0.,cutoff).score<=cutoff,
                    "SO-131 tracks accepted an unrelated UTC address");
            const auto prefix=iq.size()/4;
            bank.reset(0);
            bank.omit_prefix(prefix,0);
            bank.update(prefix,std::span(iq).subspan(prefix),{});
            const auto partial=bank.score_tracks(code,0,0.,cutoff);
            require(partial.score==hit.score && partial.word==hit.word,
                    "An omitted quiet prefix altered the observed hold evidence");
            std::ranges::fill(iq,Sample{});
            bank.reset(0);
            bank.update(0,iq,{});
            require(!bank.score_tracks(code,0,0.,cutoff).work,
                    "SO-131 retained evidence across reset or scored empty holds");
        }
    }
}
} // namespace

int main() try {
    check();
    so131_waveform_contract();
    check_tracks();
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
