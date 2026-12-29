// Test-only short frames. Nothing here is an application profile or a radio command.
#include "tunnel_slow_page.hpp"
#include "tunnel_packet_symbol.hpp"
#include <iostream>
#include <numbers>
#include <random>
#include <string_view>
using namespace slow_page;

namespace {
void check(bool ok,const char* why) {if(!ok)throw std::runtime_error(why);}
constexpr std::int64_t epoch=1798539330;
const Bytes call{'a','b','3','p','i'};
constexpr double central=133.6,eligible=323.164;
void verify(const Message& msg,const Bytes& expected=call) {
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
    check(argc==1,"usage: test_tunnel_short_page [--compare|--stress|--gates|--binary-holdout]");
    geometry(record);controls(record);
    for(auto f:formats)clean(f,record);
    for(unsigned bits:{1,4,6,8})whole(record,bits);
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';return 1;
}
