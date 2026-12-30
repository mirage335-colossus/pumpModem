#pragma once

#include "matrix_interference_sections.hpp"
#include "matrix/coded_mfsk.hpp"

namespace hf_trials {

inline Search phase_search(unsigned ordinal) {
    Search s{.first_ordinal=ordinal,.ordinal_count=1,.quiet_slots=1,.carrier_radius_hz=0,
             .workers=2,.compute=Compute::cpu,.keep_detector=false,.spread=false,.configured_start=true,
             .mfsk_coherent_symbol=true};
    s.mfsk_section_phase_rad_sqrt_s=0.f;
    return s;
}

inline void mfsk_phase_contract() {
    const Profile p{.copies=1,.waveform=Waveform::mid_15_62,.coded_mfsk=true,.mfsk_looks=10,.mfsk_blind_limit=1};
    const auto key=datapump::Crypto::amateur();
    constexpr unsigned ordinal=372;
    auto s=phase_search(ordinal);
    check(detail::MfskPhase::eligible(p,s),"Stable configured word missed known-phase route");
    const auto schedule=make_schedule(p,key,ordinal);
    std::uint16_t mask=0,plain_mask=0;
    const auto code=make_mfsk_code(p,key,ordinal,mask,true);
    const auto plain=make_mfsk_code(p,key,ordinal,plain_mask);
    check(mask==plain_mask && code.labels==plain.labels && mask==schedule.word_mask,
          "Phase extraction changed the MFSK label schedule");
    struct FormerPlacement {
        std::array<std::uint8_t,64> position;
        std::uint8_t symbol;
        std::uint16_t channel;
        std::size_t offset;
    };
    static_assert(sizeof(FormerPlacement)==sizeof(detail::MfskCode::Placement));
    for(unsigned t=0;t<code.tones.size();++t) {
        const auto& a=code.tones[t];
        const auto& b=schedule.tones[t];
        check(a.phase_quarters==b.phase_quarters && a.symbol==b.symbol && a.offset==p.tone_offset(t,ordinal),
              "Compact MFSK phase disagrees with the transmitter");
        for(unsigned w=0;w<words;++w)
            check(p.position_begin()+a.position[code.labels[a.symbol][w]]*p.position_stride()==b.position[w],
                  "Phase extraction changed a candidate frequency");
    }
    for(unsigned test=0;test<8;++test) {
        auto q=s;
        auto changed=p;
        if(test==0)q.configured_start=false;
        if(test==1)q.carrier_radius_hz=.126f/(p.block_samples()/p.iq_rate_hz());
        if(test==2)q.mfsk_section_doppler_hz=.126f/(p.block_samples()/p.iq_rate_hz());
        if(test==3)q.mfsk_section_phase_rad_sqrt_s=.201f/std::sqrt(p.block_samples()/p.iq_rate_hz());
        if(test==4)q.mfsk_section_phase_rad_sqrt_s.reset();
        if(test==5)q.mfsk_section_slew_hz_per_second=.126f/std::pow(p.block_samples()/p.iq_rate_hz(),2);
        if(test==6)changed.mfsk_blind_limit=5;
        if(test==7)changed.mfsk_message_words=5;
        check(!detail::MfskPhase::eligible(changed,q),"Unqualified MFSK gained coherent phase trials");
    }
    auto disabled=s;
    disabled.mfsk_section_doppler_hz=.1f;
    check(detail::MfskBank::workspace(p,s)>detail::MfskBank::workspace(p,disabled),
          "Known-phase history escaped workspace accounting");
    detail::MfskBank bank(p,s);
    auto samples=modulate(p,schedule,713);
    bank.update(0,samples,{});
    check(bank.score_phase(code,0,0,8.f).word==(713^mask),"Known-phase rows lost the scheduled word");
    const auto next=samples.size();
    bank.reset(next);
    check(!bank.score_phase(code,0,0,8.f).score,"Reset retained old coherent phase evidence");
    std::ranges::fill(samples,Sample{});
    bank.update(next,samples,{});
    check(!bank.score_phase(code,next,0,8.f).score,"Reset left nonzero phase rows");
    const auto first = next + samples.size();
    bank.reset(first);
    bank.omit_prefix(p.tone_samples(),first);
    const auto wanted=modulate(p,schedule,713);
    bank.update(first + p.tone_samples(),std::span(wanted).subspan(p.tone_samples()),{});
    check(!bank.score_phase(code,first,0,8.f).work,"Missing prefix entered phase scoring");
    bank.update(first + wanted.size(),wanted,{});
    const auto recovered=bank.score_phase(code,first + wanted.size(),0,8.f);
    check(recovered.score>8.f && recovered.word==(713^mask),"Partial opening disabled the next complete word");
    // Each copy uses its own placements and phase draws. Exercise the
    // maximum retry length and overlap with the section-power detector.
    for (unsigned looks : {2u, 20u}) {
        Profile repeated{.copies=8, .waveform=Waveform::mid_15_31, .audio_carrier_hz=1550.,
                         .coded_mfsk=true, .mfsk_looks=looks, .fm_compact=true, .mfsk_blind_limit=1};
        std::uint16_t repeated_mask{};
        const auto map=make_mfsk_code(repeated,key,ordinal,repeated_mask,true);
        const auto iq=modulate(repeated,make_schedule(repeated,key,ordinal),713);
        detail::MfskBank repeated_bank(repeated,s);
        repeated_bank.update(0,iq,{});
        const auto hit=repeated_bank.score_phase(map,0,0,8.f);
        check(hit.score>8.f && hit.word==(713^repeated_mask) && hit.work==words,
              "Scheduled phases lost a repeated compact word");
        ++repeated.copies;
        check(!detail::MfskPhase::eligible(repeated,s),"Phase retry exceeded its tone budget");
    }
    Receiver broken(p,key,s);
    check(broken.push(std::span(wanted).first(wanted.size()/2)).empty(),
          "Incomplete word established phase reception");
    broken.discontinuity();
    samples.resize(2*p.block_samples(),Sample{});
    for(const auto& r:broken.push(samples))
        check(r.decision!=Decision::data&&r.decision!=Decision::complete,
              "Discontinuity reused stale phase evidence or completed a missing word");
    check(broken.processing().input_gaps==1,"Phase receiver lost its discontinuity");
}

inline float phase_receive(const Profile& p,const Search& s,unsigned word,std::span<const Sample> input,
                           const datapump::Crypto& key,std::size_t chunk,
                           std::optional<UtcTime> start={}, std::optional<unsigned> window={}) {
    Receiver rx(p,key,s);
    if(start)rx.set_capture_utc(*start);
    unsigned data=0,closed=0;
    float score=0;
    for(std::size_t i=0;i<input.size();i+=chunk) {
        const auto part=input.subspan(i,std::min(chunk,input.size()-i));
        for(const auto& r:rx.push(part)) {
            if(r.decision==Decision::data) {
                check(!data&&!closed&&r.payload==word&&r.ordinal==s.first_ordinal&&r.score>=r.cutoff&&
                      (!window || r.coherent_window==*window),
                      "Known-phase receiver admitted incorrect DATA");
                if (s.keep_detector) {
                    const auto schedule=make_schedule(p,key,r.ordinal);
                    check(r.detector.size()==p.tone_count() && !r.scope_iq.empty() &&
                          (!s.keep_tone_scope || r.scope_tones.size()==p.tone_count()),
                          "Known-phase receipt omitted its detector or tone scope");
                    for (unsigned t=0;t<p.tone_count();++t)
                        check(r.detector[t].position==schedule.tones[t].position[word^schedule.word_mask],
                              "Known-phase detector displayed a different tone schedule");
                }
                ++data;score=r.score;
            } else if(r.decision==Decision::complete) {
                check(data&&!closed&&i+part.size()>=2*p.block_samples(),
                      "Known-phase receiver completed without physical quiet");
                ++closed;
            }
        }
    }
    const auto stats=rx.processing();
    check(data==closed&&!stats.input_gaps,"Known-phase receiver lost closure or input");
    if (window && *window)
        check(stats.coherent.units>=words && stats.coherent_route=="CPU MFSK scheduled phases",
              "Scheduled-phase scoring omitted coherent work");
    return score;
}

inline void mfsk_phase_reception() {
    const Profile p{.copies=1,.waveform=Waveform::mid_15_62,.coded_mfsk=true,.mfsk_looks=10,.mfsk_blind_limit=1};
    const auto key=datapump::Crypto::amateur();
    std::array<std::uint8_t,64> a{},b{};
    a.fill(0x5a);b.fill(0xa5);
    const auto other_key=datapump::Crypto::from_independent_roots(a,b);
    unsigned ordinary=0,phase=0;
    for(unsigned seed=101;seed<113;++seed) {
        const unsigned ordinal=271+seed,word=(371*seed+239)%1024;
        const auto tx=modulate(p,make_schedule(p,key,ordinal),word);
        double energy=0;for(auto z:tx)energy+=std::norm(z);
        const double gain=std::sqrt(tx.size()/energy);
        std::mt19937 rng(473159+seed);
        std::normal_distribution<float> draw(0.f,float(std::sqrt(.5*p.iq_rate()*.1)));
        std::vector<Sample> input(2*tx.size()+90000);
        for(auto& z:input)z={draw(rng),draw(rng)};
        auto s=phase_search(ordinal);
        if(seed<103) {
            check(!phase_receive(p,s,word,input,key,4096),"Known-phase noise admitted DATA");
            auto other=modulate(p,make_schedule(p,key,ordinal+1),word);
            for(unsigned j=0;j<tx.size();++j)input[j]+=other[j]*Sample(std::polar(gain,.37));
            check(!phase_receive(p,s,word,input,key,4096),"Wrong ordinal admitted through phase scoring");
            for(unsigned j=0;j<tx.size();++j)input[j]-=other[j]*Sample(std::polar(gain,.37));
        }
        for(unsigned j=0;j<tx.size();++j)input[j]+=tx[j]*Sample(std::polar(gain,.37));
        auto control=s;control.mfsk_section_doppler_hz=.1f;
        ordinary+=phase_receive(p,control,word,input,key,4096)>0;
        const auto score=phase_receive(p,s,word,input,key,4096);
        phase+=score>0;
        if(seed==101) {
            check(score==phase_receive(p,s,word,input,key,317),"Input chunk changed known-phase reception");
            check(!phase_receive(p,s,word,input,other_key,4096),"Wrong key admitted through phase scoring");
        }
    }
    check(phase>=10&&phase>=ordinary+5,"Known scheduled phases gave no useful weak-signal gain");
    std::cout<<"MFSK known phases control="<<ordinary<<"/12 phase="<<phase<<"/12\n";

    // Known phase removes the transmitted quarter-turns. Additional path
    // changes still require the ordinary per-tone power decision.
    for(unsigned scenario=0;scenario<3;++scenario) {
        auto configured=p;
        std::optional<UtcTime> start;
        unsigned ordinal=811+scenario;
        if(scenario==2) {
            configured.address_mode=AddressMode::utc;
            start=utc_data_start_at_or_after(UtcTime{std::chrono::milliseconds{1798078283776}},configured);
            ordinal=utc_transmit_word_address(configured,*start,0);
        }
        constexpr unsigned word=713;
        const auto tx=modulate(configured,make_schedule(configured,key,ordinal),word);
        double energy=0;for(auto z:tx)energy+=std::norm(z);
        const double gain=std::sqrt(tx.size()/energy);
        std::mt19937 rng(776014+scenario);
        const double cn0=scenario==2?10.:14.;
        std::normal_distribution<float> draw(0.f,float(std::sqrt(.5*p.iq_rate()*std::pow(10.,-cn0/10.))));
        std::vector<Sample> input(2*tx.size()+90000);
        for(auto& z:input)z={draw(rng),draw(rng)};
        auto search=phase_search(ordinal);
        const double residual=(scenario==0?.12:0.)/(tx.size()/p.iq_rate_hz());
        search.carrier_radius_hz=float(residual);
        if(start)search.configured_utc_opening=utc_opening_address(*start,configured);
        for(unsigned j=0;j<tx.size();++j) {
            const double phase=.37+2*std::numbers::pi*residual*j/p.iq_rate_hz()+
                (scenario==1?std::numbers::pi*(j/p.tone_samples()%2):0.);
            input[j]+=tx[j]*Sample(std::polar(gain,phase));
        }
        auto control=search;control.mfsk_section_doppler_hz=.1f;
        const auto before=phase_receive(configured,control,word,input,key,4096,start);
        const auto after=phase_receive(configured,search,word,input,key,4096,start,
                                       scenario==2 ? p.tone_count() : 0u);
        check(after>0 && (scenario==2 || before>0),
              "Stable phase boundary, channel fallback or configured UTC word was lost");
        if (scenario==2) {
            search.keep_detector=true;
            search.keep_tone_scope=true;
            check(phase_receive(configured,search,word,input,key,input.size(),start,p.tone_count())==after,
                  "A full input push with detector changed the configured UTC decision");
            std::cout<<"MFSK configured UTC control="<<before<<" phase="<<after<<"\n";
        }
    }
}

} // namespace hf_trials
