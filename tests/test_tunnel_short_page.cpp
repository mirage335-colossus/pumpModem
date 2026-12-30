// Offline short-frame experiments and tests of the native scheduled field. No radio commands.
#include "tunnel_slow_page.hpp"
#include "tunnel_packet_symbol.hpp"
#include "tunnel_scheduled96.hpp"
#include "tunnel_scheduled96_usb.hpp"
#include <iostream>
#include <numbers>
#include <random>
#include <set>
#include <string_view>
using namespace slow_page;

namespace {
void check(bool ok,const char* why) {if(!ok)throw std::runtime_error(why);}
constexpr std::int64_t epoch=1798539330;
const Bytes call{'a','b','3','p','i'};
constexpr double central=133.6,eligible=323.164;
void verify(const datapump::tunnel::Message& msg,const Bytes& expected=call) {
    check(msg.bytes==expected&&msg.utc==epoch,"incorrect page");
    check(!msg.authenticated&&!msg.file&&!msg.save_allowed(),"unsigned page gained trust");
}
auto repeat(const Bytes& field,unsigned i=0) {
    return transmit("AB3PI","DP0SNX",field,{true,18,4,std::fmod(.731*i,6.28)});
}
double seconds(const std::vector<float>& pcm) {return double(pcm.size())/sample_rate;}

void geometry(const Record& record) {
    std::array<bool,page_record_bytes> used{};
    for(unsigned i=0;i<page_record_bytes;++i) {
        check(offset(i)<used.size()&&!used[offset(i)],"repeated page coordinate");
        used[offset(i)]=true;
    }
    check(text_layout(call).dictionary_bits==10&&required_bits==432,"nano page geometry");
    check(stripe_bytes(bank,true)==8&&stripes_per_record(bank,true)==20&&
          data_repetitions(bank,true)==3,"25x geometry");
    const Sender old(record,bank,1,0,true);
    const auto normal=old.payload_at(0);
    constexpr std::string_view observed="{{D$N`D:0!-M\"<V'3"; // SpaceAPRS 64755
    check(normal.size()==256&&observed.size()==17&&std::ranges::equal(observed,std::span(normal).first(17))
          &&normal[17]=='Y'&&sync_length(bank,true)==24&&payload_header_characters(bank,true)==64,
          "observed prefix or production layout changed");
    for(unsigned n:{17,24,32,54,64,112,128,160,256}) {
        const Bytes prefix(normal.begin(),normal.begin()+n);
        const auto pcm=repeat(prefix);
        std::cout<<"legacy_prefix="<<n<<" up="<<seconds(transmit("AB3PI","DP0SNX",prefix))
                 <<" down="<<seconds(pcm)<<" slot="<<exchange(n)<<'\n';
        if(n==17)check(pcm.size()==20560,"gateway frame reference duration");
    }
    for(auto f:formats) {
        const auto short_wave=repeat(field(f,0,fragment(record,0,f.bits)));
        check(!detect(short_wave,bank,Search{.page=true}),"short burst admitted by 25x detector");
        check(!receive(f,0,std::span(short_wave).first(100)),"truncated data");
        check(!receive(f,0,std::vector<float>(sample_rate*2)),"silent data");
        for(unsigned i=0;i<f.count();++i) {
            const auto h=header(f,i);
            check(h.size()==f.header()&&h[3]!=normal[3],"overlapping prefix");
        }
    }
}

// Only analog field samples appear here, with a known local observation
// window around them. A decoy occupies the middle of that same window.
std::vector<float> scheduled96_window(unsigned slot,unsigned value,bool decoy=false) {
    auto field=scheduled96::field(slot,value);
    if(decoy)field.resize(17);
    const auto audio=synthesize_payload(field,true,.7f);
    DownlinkConfig config;
    config.front_end=FrontEnd::fm;config.rf_offset_hz=125;
    config.reply_delay_seconds=0;config.add_noise=false;config.spread=Spread::none;
    const auto downlink=simulate_downlink(audio,config).samples;
    std::vector<float> result(scheduled96::extent+2400);
    const auto count=field.size()*scheduled96::width-scheduled96::skip;
    const auto offset=600u+(scheduled96::extent-count)/2;
    check(downlink.size()>=4*(count+scheduled96::skip),"scheduled waveform size");
    for(unsigned i=0;i<count;++i)result[offset+i]=downlink[4*(i+scheduled96::skip)];
    return result;
}

void scheduled96_checks(const Record& record) {
    using namespace scheduled96;
    const auto code=encode(record);
    check(code.size()==150,"96-byte RS repair geometry");

    std::array<Bytes,slots> pilot{};
    std::set<std::string> identities;
    for(unsigned slot=0;slot<slots;++slot) {
        pilot[slot]=field(slot,0);
        check(pilot[slot].size()==field_size,"96-byte scheduled field size");
        check(identities.insert(std::string(pilot[slot].begin(),pilot[slot].begin()+10)).second,
              "scheduled slot pilot collision");
        for(unsigned value=1;value<choices;++value) {
            const auto info=field(slot,value);
            check(info.size()==field_size&&
                  std::equal(pilot[slot].begin(),pilot[slot].begin()+10,info.begin()),
                  "public pilot changed with protected byte");
        }
    }

    Observations observations;
    for(unsigned i=0;i<25;++i)observations.at[i]=code[i];
    check(!observations.verify(),"25 old bytes alone verified a page");
    Observations fifty_three;
    for(unsigned i=0;i<25;++i)fifty_three.at[i]=code[i];
    for(unsigned i=0;i<28;++i)fifty_three.at[54+i]=code[54+i];
    check(!fifty_three.verify(),"53 fixed byte positions verified a page");
    for(unsigned i=0;i<29;++i)observations.at[54+i]=code[54+i];
    const auto msg=observations.verify();
    check(msg.has_value(),"25 old bytes plus 29 new repair bytes did not verify");
    verify(*msg);
    check(!observations.verify("1"),"repair page crossed its fixed channel");

    Observations sparse;
    for(unsigned i=0;i<25;++i)sparse.at[(i*17)%54]=code[(i*17)%54];
    for(unsigned i=0;i<29;++i)sparse.at[54+(i*29)%96]=code[54+(i*29)%96];
    const auto sparse_message=sparse.verify();
    check(sparse_message.has_value(),"nonconsecutive erasures broke fixed repair coordinates");
    verify(*sparse_message);

    Observations one_error;
    for(unsigned i=0;i<25;++i)one_error.at[i]=code[i];
    one_error.at[7]=std::uint8_t(*one_error.at[7]^0x80u);
    for(unsigned i=0;i<31;++i)one_error.at[54+i]=code[54+i];
    const auto repaired=one_error.verify();
    check(repaired.has_value(),"one incorrect byte plus 31 repair bytes failed integrity");
    verify(*repaired);

    // One low-reliability error among exactly 54 decisions must not
    // deliver. The next intact observation can displace it by confidence.
    scheduled96::Session weighted;
    for(unsigned i=0;i<54;++i) {
        const auto v=unsigned(code[coordinate(i)])^(i==3?8u:0u);
        weighted.accept({i,v,42.,i==3?1.004:1.5});
    }
    check(!weighted.alone&&!weighted.softAlone,"wrong candidate passed protected page");
    weighted.accept({54,code[coordinate(54)],42.,1.5});
    check(!weighted.alone&&weighted.softAlone,"ranked erasure recovery failed");
    verify(*weighted.softAlone);

    constexpr unsigned target=23,value=0xa6;
    Bank detector(target);
    const auto audio=scheduled96_window(target,value);
    Ranked result;
    detector.search(audio,result,0);
    if(result.best()!=value||result.ratio()<=1.02f)
        throw std::runtime_error("headerless 96-byte analog waveform result "+
            std::to_string(result.best())+" expected "+std::to_string(value)+
            " vote "+std::to_string(result.hits[result.best()].vote)+
            " ratio "+std::to_string(result.ratio()));

    // A real 17-character field embedded in the scheduled slot's silence
    // can produce at most one local candidate. It cannot change its fixed
    // coordinate or the following 96-character window.
    constexpr unsigned next_slot=24,next_value=0x53;
    const auto nested=scheduled96_window(target,value,true);
    const auto next=scheduled96_window(next_slot,next_value);
    scheduled96::Session session;
    scheduled96::Detector scheduled;
    const auto first=scheduled.decide(target,nested,1.44,1.49,.05,0.);
    session.accept(first);
    const auto previous=session.independent.at[coordinate(target)];
    const auto second=scheduled.decide(next_slot,next,1.44,1.49,.05,0.);
    session.accept(second);
    check(second.strong()&&session.independent.at[coordinate(next_slot)]==next_value,
          "nested short waveform moved following fixed slot");
    check(session.independent.at[coordinate(target)]==previous&&session.ranked.size()<=2,
          "scheduled coordinates moved after a short field");
    check(!session.alone&&!session.softAlone,"decoy and one later byte verified a page");

    // Revisit the original bounded audio only after the scheduled train.
    // The fit ignores candidate values. Missing samples stay erasures.
    common::Train anchors{};
    common::Windows windows{};
    for(unsigned i=0;i<5;++i)anchors[i]={i,255u-i,100.,1.5,1.49,0.};
    anchors[4].slot=3;
    windows[next_slot]={next,1.44};
    check(common::estimate(anchors).support==0,"duplicate anchor counted twice");
    anchors[4].slot=4;
    const auto fit=common::estimate(anchors);
    check(fit.support==5&&fit.hz==0&&std::abs(fit.delay-1.49)<1e-9,"calendar fit");
    windows[target]={std::span{nested}.first(scheduled96::extent-1),1.44};
    const auto replay=common::rescore(windows,anchors);
    for(unsigned i=0;i<slots;++i) {
        check(replay[i].slot==i,"replay changed coordinate");
        if(i==next_slot)check(replay[i].strong()&&replay[i].value==next_value,"replay missed following byte");
        else check(!replay[i].weak(),"replay filled an absent or short recording");
    }

    // The USB projection only gets an interval of audio and a local slot.
    const auto sent=transmit("AB3PI","DP0SNX",scheduled96::field(target,value),{true,18,13,.57});
    DownlinkConfig cfg;
    cfg.front_end=FrontEnd::usb;cfg.spread=Spread::none;cfg.add_noise=false;
    cfg.rf_offset_hz=513.3;cfg.reply_delay_seconds=0;
    const auto down=simulate_downlink(sent,cfg);
    check(down.samples.size()>=usb::input_count,"short USB fixture");
    const auto projected=datapump::tunnel::sonate::project_usb(
        std::span{down.samples}.first(usb::input_count));
    const auto projected_decision=Detector{}.decide(target,projected.pcm,0.,.2855,.0385,-14.,false);
    check(projected_decision.strong()&&projected_decision.value==value,
          "USB scheduled field recovery");
}

// Optional single-train replay. Use the exact earlier coordinate mask on
// a newly sealed record. These are ideal known prior bytes in simulation.
void scheduled96_trial(const Record& record,double cn0,unsigned seed,std::string_view mode,bool capture) {
    namespace sched=scheduled96;
    const bool blank=mode=="blank",shortened=mode=="short";
    check(std::isfinite(cn0)&&cn0>=-30&&cn0<=60,"trial C/N0 out of range");
    check(blank||shortened||mode=="regular"||mode=="missing"||mode=="patchy",
          "unknown scheduled96 test case");
    const auto code=sched::encode(record);
    sched::Observations prior;
    for(unsigned i:{8,9,11,12,14,15,17,19,21,23,25,26,27,28,29,30,31,32,33,34,36,37,38,39,43})
        prior.at[i]=code[i];
    sched::Session session(prior);
    // Use the same 12 ksample/s post-FM noise samples for the paired UTC
    // check. The four-sample mean in PageReceiver recovers each one exactly.
    sched::PageReceiver live({}, "0",prior);
    unsigned verified=0;
    double maximum=0;
    sched::Detector detector;
    sched::common::Train initial{};
    sched::common::Windows windows{};
    std::array<std::vector<float>,sched::slots> retained;
    std::array<bool,sched::slots> present{};
    std::mt19937_64 rng(seed);
    constexpr double tau=2*std::numbers::pi;
    const double shift=seed%3==0?-17.35:seed%3==1?-12.15:-14.55;
    std::cout<<"slot,value,got,vote,ratio,delay,hz,tracking,strict_single,strict_both,"
                "weighted_single,weighted_both,served_s,erasure\n";
    for(unsigned i=0;i<sched::slots;++i) {
        const auto value=code[sched::coordinate(i)];
        const double phase=(rng()%62800)*.0001;
        auto info=sched::field(i,value);
        if(shortened)info.resize(17);
        const auto x=transmit("AB3PI","DP0SNX",info,{true,18,4,phase});
        const auto y=transmit("AB3PI","DP0SNX",info,{true,18,4,std::fmod(phase+tau/4,tau)});
        std::normal_distribution<float> noise(0,std::sqrt(.245*6000/std::pow(10.,cn0*.1)));
        auto& samples=retained[i];
        samples.resize(18000);
        for(auto& f:samples)f=noise(rng);
        const unsigned lead=120+rng()%540;
        // 'patchy' models the earlier sequence of good and missed
        // opportunities once, then repeats that same 59-slot mask.
        const bool drop=(mode=="missing"&&(41*i+13)%96<24)||
            (mode=="patchy"&&!prior.at[i%59].has_value());
        if(!blank&&!drop)for(unsigned k=0;k<x.size()/4;++k) {
            const auto a=tau*shift*k/sched::sample_rate;
            samples.at(k+lead)+=x[k*4]*std::cos(a)+y[k*4]*std::sin(a);
        }
        const auto start=std::chrono::steady_clock::now();
        sched::Decision decision;
        if(capture) {
            constexpr double first=1798584738.;
            std::array<float,960> pcm{};
            std::optional<sched::Reception> result;
            for(unsigned base=0;base<samples.size();base+=pcm.size()/4) {
                for(unsigned j=0;j<pcm.size();++j)pcm[j]=samples[base+j/4];
                if(auto r=live.consume(first+4*i+1.185+double(base)/sched::sample_rate,
                                       pcm,!base,sched::Input::fm))result=std::move(r);
            }
            check(bool(result),"no scheduled decision for complete capture");
            decision=result->decision;
            if(result->message) {
                verify(*result->message);
                check(!blank&&!shortened&&!verified,"unexpected scheduled capture delivery");
                verified=i+1;
            }
            maximum=std::max(maximum,std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count());
        } else decision=detector.decide(i,samples,1.185);
        initial[i]=decision;
        windows[i]={samples,1.185};
        present[i]=!drop&&!blank&&!shortened;
        session.accept(decision);
        const auto elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
        for(auto msg:{&session.alone,&session.both,&session.softAlone,&session.softBoth}) {
            if(!*msg)continue;
            check(!blank&&!shortened,"control waveform delivered a page");
            verify(**msg);
        }
        std::cout<<i<<','<<unsigned(value)<<','<<decision.value<<','<<decision.vote<<','
                 <<decision.ratio<<','<<decision.delay<<','<<decision.hz<<','<<decision.tracked<<','
                 <<bool(session.alone)<<','<<bool(session.both)<<','<<bool(session.softAlone)<<','
                 <<bool(session.softBoth)<<','<<elapsed<<','<<drop<<'\n';
    }
    if(capture) {
        const auto end=live.finish_pass();
        if(end&&end->message) {
            verify(*end->message);
            check(!blank&&!shortened&&!verified,"unexpected retrospective capture delivery");
        }
        std::cerr<<"UTC receiver first="<<verified<<" retrospective="<<bool(end&&end->message)
                 <<" max_slot_s="<<maximum<<'\n';
    }
    const auto fit=sched::common::estimate(initial);
    const auto replay=sched::common::rescore(windows,initial);
    sched::Session refined(prior);
    unsigned exact=0;
    for(const auto& d:replay) {
        refined.accept(d);
        exact+=present[d.slot]&&d.vote>0&&d.value==code[sched::coordinate(d.slot)];
    }
    for(auto msg:{&refined.alone,&refined.both,&refined.softAlone,&refined.softBoth}) {
        if(!*msg)continue;
        check(!blank&&!shortened,"whole-train control delivered a page");
        verify(**msg);
    }
    // These are final, retrospective results. No earlier live completion
    // time may be inferred from a fit using the entire train.
    std::cerr<<"replay anchors="<<fit.support<<" delay="<<fit.delay<<" correction="<<fit.hz
             <<" exact="<<exact<<" standalone="<<bool(refined.softAlone)
             <<" with_prior="<<bool(refined.softBoth)<<'\n';
}

void clean(Format f,const Record& record) {
    Join join,wrong("1");
    double up=0,down=0;
    for(unsigned i=0;i<f.minimum();++i) {
        const auto value=fragment(record,i,f.bits);
        const auto info=field(f,i,value);
        check(info.size()==f.length,"information extent");
        up+=seconds(transmit("AB3PI","DP0SNX",info));
        const auto wave=repeat(info,i);
        down+=seconds(wave);
        DownlinkConfig cfg;
        cfg.front_end=FrontEnd::fm;cfg.rf_offset_hz=125;
        cfg.add_noise=false;cfg.spread=Spread::none;
        cfg.reply_delay_seconds=.35+(i*7%40)/double(sample_rate);
        const auto audio=simulate_downlink(wave,cfg);
        const auto stripe=receive(f,i,audio.samples);
        if(!stripe||unpack(*stripe)!=value)
            throw std::runtime_error("clean demodulation at length "+std::to_string(f.length)+" slot "+std::to_string(i));
        const auto got=unpack(*stripe);
        check(!wrong.add(i,f.bits,got),"wrong channel delivered");
        const auto msg=join.add(i,f.bits,got,stripe->confidence);
        check(bool(msg)==(i+1==f.minimum()),"clean reply threshold");
        if(msg)verify(*msg);
    }
    const double slot=exchange(f.length);
    std::cout<<"slow="<<f.length<<" bits="<<f.bits<<" mean_up="<<up/f.minimum()
             <<" mean_down="<<down/f.minimum()<<" slot="<<slot<<" minimum="<<f.minimum()
             <<" minimum_s="<<f.minimum()*slot<<" sweep="<<f.count()<<" sweep_s="<<f.count()*slot<<std::endl;
}

void controls(const Record& record) {
    const Bytes other{'a','a'};
    const auto fresh=seal_page({},"0",other,epoch);
    Join reverse,missing,damaged;
    for(unsigned i=0;i<108;++i) {
        auto k=107-i;
        const auto value=fragment(fresh,k,4);
        const auto msg=reverse.add(k,4,value);
        check(bool(msg)==(i==107),"reverse order threshold");
        if(msg)verify(*msg,other);
        if(k!=1)check(!missing.add(k,4,value),"missing half-byte delivered");
        check(!damaged.add(k,4,value^(k==82)),"damaged minimal page delivered");
    }
    check(!missing.add(0,4,fragment(fresh,0,4)),"duplicate replaced missing nibble");
    const auto repaired=missing.add(108,4,fragment(fresh,108,4));
    check(!repaired,"one extra nibble completed an unrelated byte");
    Join erased;
    bool done=false;
    for(unsigned i=0;i<40&&!done;++i) {
        if(i%7==3)continue;
        if(auto msg=erased.add(i,16,fragment(record,i,16))) {
            verify(*msg);done=true;
        }
    }
    check(done,"repair symbols failed to recover missing slots");
}

// C/N0 in the same real post-FM audio convention as test_tunnel_sensitivity.
// Noise covers flags, addresses and guards too. There is no payload-start hint.
std::vector<float> add_noise(const std::vector<float>& wave,unsigned slot,double cn0,unsigned seed,bool blank=false) {
    std::mt19937_64 random((std::uint64_t(seed)<<32)+slot);
    const auto lead=128+random()%4800;
    std::vector<float> pcm(lead+wave.size()+3600);
    if(!blank)std::copy(wave.begin(),wave.end(),pcm.begin()+lead);
    std::normal_distribution<float> normal(0,float(std::sqrt(.245*(sample_rate/2)/std::pow(10.,cn0/10))));
    for(auto& s:pcm)s+=normal(random);
    return pcm;
}
auto noisy(const Bytes& info,unsigned slot,double cn0,unsigned seed,bool blank=false) {
    return add_noise(repeat(info,slot),slot,cn0,seed,blank);
}

// Shift both Bell tones together, maintaining continuous phase through
// every character boundary and all framing.
auto shifted(const Bytes& info,unsigned slot) {
    auto wave=repeat(info,slot);
    const auto phase=std::fmod(.731*slot,6.28);
    const auto quadrature=transmit("AB3PI","DP0SNX",info,
        {true,18,4,std::fmod(phase+std::numbers::pi/2,2*std::numbers::pi)});
    for(unsigned i=0;i<wave.size();++i) {
        const double theta=-14*2*std::numbers::pi*i/sample_rate;
        wave[i]=float(wave[i]*std::cos(theta)+quadrature[i]*std::sin(theta));
    }
    return wave;
}

struct Trial {
    unsigned total=0,exact=0,wrong=0,first=0;
    void report(const char* name,unsigned length,unsigned bits,double cn0,unsigned seed) const {
        const auto t=exchange(length);
        std::cout<<name<<','<<length<<','<<bits<<','<<cn0<<','<<seed<<','<<total<<','<<exact
                 <<','<<wrong<<','<<first<<','<<t*first<<','<<(first&&t*first<=central+1e-6)
                 <<','<<(first&&t*first<=eligible)<<std::endl;
    }
};

// Each choice is one continuous waveform, not fourteen hard decisions.
// The simplest pair repeats one long-hold character. For larger alphabets
// puncture the Walsh signs at 0 and 15. Four optional quadratic terms and
// a balancing term extend the alphabet to eight bits. Send the difference
// of signs, since the two physical characters advance phase by pi apart.
std::vector<Bytes> alphabet(unsigned bits) {
    std::vector<Bytes> words(1u<<bits,Bytes{'{','{','D'});
    for(unsigned v=0;v<words.size();++v) {
        unsigned previous=0;
        for(unsigned j=1;j<=14;++j) {
            unsigned sign=std::popcount((v&15u)&j)%2;
            if(bits>4) {
                constexpr std::array<unsigned,5> pairs{3,5,6,9,10};
                for(unsigned i=0;i<4;++i)if((v>>(4+i))&1u)sign^=(j&pairs[i])==pairs[i];
                if(std::popcount(v)%2)sign^=(j&pairs[4])==pairs[4];
            }
            words[v].push_back(binary_alphabet()[bits==1?v:previous^sign]);
            previous=sign;
        }
    }
    return words;
}

void whole(const Record& record,unsigned bits,double cn0=0,unsigned seed=0) {
    const auto words=alphabet(bits);
    const packet_symbol::Bank detector(words);
    const auto minimum=required_bits/bits;
    if(!cn0) {
        const auto sync=payload_sync(bank,true);
        check(!detector.detect(repeat(Bytes(sync.begin(),sync.begin()+17))),"clipped legacy pilot");
        for(double hz:{1200.,2200.,2250.}) {
            std::vector<float> line(24000);
            for(unsigned i=0;i<line.size();++i)line[i]=float(.7*std::sin(2*std::numbers::pi*hz*i/sample_rate));
            check(!detector.detect(line),"stationary carrier admitted");
        }
        check(!detector.detect(noisy(words[0],0,27,7100,true)),"blank capture");
        const auto corrected=detector.detect(shifted(words.back(),0),-14);
        check(corrected&&corrected->value+1==words.size()&&corrected->score>.95f,"tone correction");
    }
    Trial result;
    Join join;
    // Fixed calendar. In a missed window, no observation is submitted.
    // Keep at least one clean-minimum trial even if it exceeds this pass.
    const unsigned count=cn0?std::max(minimum,unsigned(eligible/exchange(17))):minimum;
    for(unsigned i=0;i<count;++i) {
        const auto value=fragment(record,i,bits);
        const auto& info=words[value];
        std::vector<float> pcm;
        if(cn0)pcm=noisy(info,i,cn0,seed);
        else {
            DownlinkConfig cfg;
            cfg.front_end=FrontEnd::fm;cfg.rf_offset_hz=125;
            cfg.add_noise=false;cfg.spread=Spread::none;
            cfg.reply_delay_seconds=.35+(i*7%40)/double(sample_rate);
            pcm=simulate_downlink(repeat(info,i),cfg).samples;
        }
        const auto hit=detector.detect(pcm);
        ++result.total;
        if(!cn0)check(hit&&hit->value==value,"whole-burst FM demodulation");
        if(!hit)continue;
        ++(hit->value==value?result.exact:result.wrong);
        if(auto msg=join.add(i,bits,hit->value)) {
            verify(*msg);if(!result.first)result.first=i+1;
        }
    }
    if(!cn0)check(result.first==minimum,"whole-burst clean threshold");
    result.report("whole",17,bits,cn0,seed);
}

// Matched windows and noise for the three offset experiments. The last
// branch adds the existing 0/0.5 ms two-ray channel before receiver noise.
void offset_trials(const Record& record,unsigned bits,double cn0,unsigned seed) {
    const auto words=alphabet(bits);
    const packet_symbol::Bank detector(words);
    std::array<Trial,3> result{};
    std::array<Join,3> joins;
    for(unsigned i=0;i<unsigned(eligible/exchange(17));++i) {
        const auto value=fragment(record,i,bits);
        const auto wave=shifted(words[value],i);
        DownlinkConfig cfg;
        cfg.front_end=FrontEnd::audio;cfg.spread=Spread::hf_best;
        cfg.seed=seed;cfg.scenario_time_seconds=i*exchange(17);
        cfg.add_noise=false;cfg.reply_delay_seconds=0;
        const auto faded=simulate_downlink(wave,cfg);
        const auto direct=add_noise(wave,i,cn0,seed);
        const auto echo=add_noise(faded.samples,i,cn0,seed);
        for(unsigned k=0;k<3;++k) {
            auto& trial=result[k];
            ++trial.total;
            const auto hit=detector.detect(k==2?echo:direct,k?-14:0);
            if(!hit)continue;
            ++(hit->value==value?trial.exact:trial.wrong);
            if(auto msg=joins[k].add(i,bits,hit->value)) {
                verify(*msg);if(!trial.first)trial.first=i+1;
            }
        }
    }
    result[0].report("uncorrected",17,bits,cn0,seed);
    result[1].report("corrected",17,bits,cn0,seed);
    result[2].report("two-ray",17,bits,cn0,seed);
}

// Rescore the exact same observation at several gates. Keep the ambiguity,
// clipped-pilot and steady-line vetoes fixed. Emit one diagnostic per window.
void gate_trials(const Record& record,unsigned bits,double cn0,unsigned seed,bool holdout) {
    const auto words=alphabet(bits);
    const packet_symbol::Bank detector(words);
    const auto sync=payload_sync(bank,true);
    const Bytes clipped(sync.begin(),sync.begin()+17);
    constexpr std::array gates{.004f,.005f,.006f,.0075f};
    std::array<Join,gates.size()> joins;
    const auto budget=unsigned(eligible/exchange(17));
    const auto count=holdout?budget:std::max(required_bits/bits,budget);
    for(unsigned i=0;i<count;++i) {
        const auto value=fragment(record,i,bits);
        for(unsigned type=0;type<(i<budget?3u:1u);++type) {
            const auto pcm=noisy(type==2?clipped:words[value],i,cn0,seed,type==1);
            packet_symbol::Evidence e;
            const auto hit=detector.detect(pcm,0,gates.front(),&e);
            const auto reason=e.pilot?"legacy":e.winner<gates.front()?"low":
                e.ambiguous?"ambiguous":e.line?"stationary":"candidate";
            std::cout<<bits<<','<<cn0<<','<<seed<<','<<i+1<<','<<type<<','<<e.winner
                     <<','<<e.runner_up<<','<<reason;
            for(unsigned k=0;k<gates.size();++k) {
                const bool admitted=hit&&hit->score>=gates[k];
                const bool exact=admitted&&type==0&&hit->value==value;
                bool complete=false;
                if(admitted&&type==0)if(auto msg=joins[k].add(i,bits,hit->value)) {
                    verify(*msg);complete=true;
                }
                std::cout<<','<<(complete?(exact?2:-2):exact?1:admitted?-1:0);
            }
            std::cout<<'\n';
        }
    }
}
void compare(const Record& record,double cn0,unsigned seed) {
    const Sender reference(record,bank,1,0,true);
    Receiver rx({},"0",bank,Search{.page=true});
    Trial base;
    for(unsigned i=0;i<20;++i) {
        const auto pcm=noisy(reference.payload_at(i),i,cn0,seed);
        ++base.total;
        const auto stripe=detect(pcm,bank,Search{.page=true});
        if(!stripe)continue;
        bool ok=stripe->ordinal==i;
        for(unsigned b=0;b<8;++b)ok&=stripe->data[b]==record[record_byte_offset(bank,i,b,true)];
        ++(ok?base.exact:base.wrong);
        if(auto msg=rx.push_stripe(*stripe)) {
            verify(*msg);if(!base.first)base.first=i+1;
        }
    }
    base.report("native",256,64,cn0,seed);
    for(auto f:formats) {
        Trial result;
        Join join;
        const auto budget=std::min(f.count(),std::max(f.minimum(),unsigned(eligible/exchange(f.length))));
        for(unsigned i=0;i<budget;++i) {
            const auto value=fragment(record,i,f.bits);
            const auto pcm=noisy(field(f,i,value),i,cn0,seed);
            const auto got=receive(f,i,pcm);
            ++result.total;
            if(!got)continue;
            const auto decoded=unpack(*got);
            ++(decoded==value?result.exact:result.wrong);
            if(auto msg=join.add(i,f.bits,decoded,got->confidence)) {
                verify(*msg);if(!result.first)result.first=i+1;
            }
        }
        result.report("slow",f.length,f.bits,cn0,seed);
    }
}
}

int main(int argc,char** argv) try {
    const auto record=seal_page({},"0",call,epoch);
    if(argc==6&&std::string_view(argv[1])=="--scheduled96-usb") {
        scheduled96::usb::run(record,call,epoch,std::stod(argv[2]),std::stoull(argv[3]),
                              argv[4],std::stod(argv[5]));
        return 0;
    }
    if(argc==5&&(std::string_view(argv[1])=="--scheduled96"||std::string_view(argv[1])=="--scheduled96-capture")) {
        scheduled96_trial(record,std::stod(argv[2]),std::stoul(argv[3]),argv[4],std::string_view(argv[1])=="--scheduled96-capture");
        return 0;
    }
    const std::string_view option=argc==2?argv[1]:"";
    if(option=="--gates"||option=="--binary-holdout") {
        std::cout<<"bits,cn0,seed,slot,type,winner,runner_up,decision,g004,g005,g006,g0075\n";
        if(option=="--binary-holdout") {
            for(double cn0:{24.,21.,18.})for(unsigned seed:{127u,313u,929u})
                gate_trials(record,1,cn0,seed,true);
        } else for(unsigned bits:{1,8})for(double cn0:{24.,21.,18.})for(unsigned seed:{7100u,39444u,59112u})
            gate_trials(record,bits,cn0,seed,false);
        return 0;
    }
    if(option=="--compare"||option=="--stress") {
        std::cout<<"kind,bytes,bits,cn0,seed,total,exact,wrong,first,seconds,central,eligible\n";
        if(option=="--stress") {
            for(double cn0:{27.,24.})for(unsigned seed:{7100u,39444u,59112u})
                for(unsigned bits:{1,8})offset_trials(record,bits,cn0,seed);
            for(double cn0:{27.,24.,21.,18.})for(unsigned seed:{7100u,39444u,59112u})
                whole(record,1,cn0,seed);
            return 0;
        }
        for(double cn0:{30.,27.,24.,21.})for(unsigned seed:{7100u,39444u,59112u}) {
            compare(record,cn0,seed);
            for(unsigned bits:{4,6,8})whole(record,bits,cn0,seed);
        }
        return 0;
    }
    check(argc==1,"usage: test_tunnel_short_page [--compare|--stress|--gates|--binary-holdout|"
                  "--scheduled96[-capture] CN0 SEED CASE|--scheduled96-usb RF_CN0 SEED CASE AUDIO_HZ]");
    geometry(record);scheduled96_checks(record);controls(record);
    for(auto f:formats)clean(f,record);
    for(unsigned bits:{1,4,6,8})whole(record,bits);
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';return 1;
}
