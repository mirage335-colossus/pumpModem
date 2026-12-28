#include "datapump/tunnel/stream.hpp"
#include "datapump/tunnel/transmit.hpp"
#include "datapump/tunnel/simulation.hpp"

#include <openssl/sha.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdlib>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numbers>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace datapump;
using namespace datapump::tunnel;
namespace {
using Clock=std::chrono::steady_clock;
constexpr auto dividers=rate_dividers;
constexpr double source_power=.245; // 0.7-peak sinusoid, before any outages.
constexpr std::size_t record_bits=fixed_record_bytes*8;
constexpr std::string_view source_text="Satellite Tunnel: bounded complete-message sensitivity comparison.";
// Set once from the local test option, before construction of any receiver.
std::string_view page_text="CQ TEST AB3PI";
constexpr std::string_view short_text="ab3pj 1 go";
constexpr std::string_view tiny_text="ab3pj 1";
constexpr std::string_view micro_text="ab3pj";
constexpr std::string_view status_text="ab3pi 1";
constexpr std::string_view nano_text="ab3pi";
const char* page_profile() {
    if(page_text==nano_text)return "page_v2_10bit";
    if(page_text==status_text)return "page_v2_18bit";
    if(page_text==micro_text)return "page_v2_26bit";
    return page_text==tiny_text?"page_v2_34bit":page_text==short_text?"page_v2_50bit":"page_v2_16B";
}
constexpr std::uint64_t seed_base=0x6578706572696d65ULL;

void check(bool value,const char* why) {if(!value)throw std::runtime_error(why);}
Bytes source(bool page=false) {
    const auto text=page?page_text:source_text;return Bytes(text.begin(),text.end());
}
void check_message(const Message& message,bool page=false) {
    check(message.bytes==source(page)&&!message.file&&!message.authenticated&&!message.save_allowed(),
          "native integrity delivered a changed message or authentication state");
}
std::string identity(const Record& record) {
    std::array<unsigned char,SHA256_DIGEST_LENGTH> digest{};
    check(SHA256(record.data(),record.size(),digest.data())!=nullptr,"fixture SHA256 failed");
    std::ostringstream text;text<<std::hex<<std::setfill('0');
    for(auto byte:digest)text<<std::setw(2)<<unsigned(byte);
    return text.str();
}
Record fixture(const Keys& keys,const std::optional<std::filesystem::path>& path,
               bool page=false,unsigned divider=5) {
    Record record{};
    if(path&&std::filesystem::exists(*path)) {
        std::ifstream input(*path,std::ios::binary);
        check(bool(input),"cannot open opaque fixture");
        input.read(reinterpret_cast<char*>(record.data()),static_cast<std::streamsize>(record.size()));
        check(input.gcount()==static_cast<std::streamsize>(record.size())&&
              input.peek()==std::char_traits<char>::eof(),"fixture must contain exactly 600 opaque record bytes");
    } else {
        if(page) {
            check(text_layout(source(true)).bytes<=page_source_bytes,"page source exceeds fixed compact page");
            record=seal_page(keys,"0",source(true),1766700000);
        } else {
            const auto records=seal_message(keys,"0",source(),false,1766700000,divider);
            check(records.size()==1,"comparison source must fit one fixed record");record=records.front();
        }
        if(path) {
            std::ofstream output(*path,std::ios::binary|std::ios::trunc);
            check(bool(output),"cannot create opaque fixture");
            output.write(reinterpret_cast<const char*>(record.data()),static_cast<std::streamsize>(record.size()));
            check(bool(output),"cannot write opaque fixture");
        }
    }
    if(page) {
        const auto message=open_page(keys,"0",record);
        check(message.has_value(),"opaque fixture failed compact page integrity");check_message(*message,true);
    } else {
        Assembler verify(keys,"0",divider);const auto message=verify.push(record);
        check(message.has_value(),"opaque fixture failed canonical native integrity");check_message(*message);
    }
    return record;
}

// This deliberately simple post-FM AUDIO fixture is shared by both waveforms.
// There is no RF discriminator, multipath, Doppler, clock error or field claim.
// All samples, including framing and final partial repetitions, advance the
// same clock and white-noise sequence. An outage removes SIGNAL, never noise.
class AudioChannel {
public:
    AudioChannel(double cn0,bool outage,std::uint64_t seed,bool noise=true)
        :random_(seed),sigma_(noise?std::sqrt(source_power*(sample_rate/2.)/std::pow(10.,cn0/10.)):0.),
         outage_(outage),phase_((seed^(seed>>32))%period_samples) {}
    float sample(float input) {
        const bool absent=outage_&&phase_<outage_samples;
        if(absent){input=0;++absent_;}
        if(++phase_==period_samples)phase_=0;
        ++samples_;
        return input+(sigma_?static_cast<float>(sigma_)*normal_(random_):0.f);
    }
    std::size_t samples() const {return samples_;}
    std::size_t absent() const {return absent_;}
    static constexpr std::size_t period_samples=173*sample_rate/10; // 17.3 s.
    static constexpr std::size_t outage_samples=17*period_samples/100; // 17% duty.
private:
    std::mt19937_64 random_;
    std::normal_distribution<float> normal_{0,1};
    double sigma_;
    bool outage_;
    std::size_t phase_,samples_=0,absent_=0;
};

struct Outcome {
    bool complete=false,finished=false;
    std::size_t samples=0,outage_samples=0,stripes=0,bit_errors=0,largest_frame=0;
    struct StripeEvidence {
        std::size_t visible_frames=0,missed_frames=0,wrong_ordinals=0;
        std::size_t init_bytes=0,init_correct=0,init_wrong=0;
        std::size_t body_bytes=0,body_correct=0,body_wrong=0;
    } evidence;
    double energy=0,seconds=0;
    std::size_t leading_samples=0,trailing_samples=0;
};
Outcome receive_tunnel(const Keys& keys,const Record& record,unsigned divider,double cn0,
               bool outage,std::uint64_t seed,bool noise,Clock::time_point deadline,
               bool streaming=false,bool normal_search=false,unsigned sweeps=2,bool page=false,unsigned limit=0,
               unsigned lost_leading=0,unsigned lost_trailing=0,bool diagnose_stripes=false) {
    const auto start=Clock::now();Outcome result;
    Search search;
    search.page=page;
    if(!normal_search){search.frequency_radius_hz=0;search.workers=1;}
    Receiver receiver(keys,"0",divider,search);Sender sender(record,divider,sweeps,0,page);
    const auto planned=limit?limit:stripes_per_record(divider,page)*sweeps;
    check(lost_leading+lost_trailing<=planned,"edge losses exceed transmission");
    AudioChannel channel(cn0,outage,seed,noise);
    AudioChannel guard(cn0,false,seed^0x36dac88e4db162d2ULL,noise);
    std::mt19937 chunks(14651);
    while(!limit||sender.payloads_emitted()<limit) {
        auto payload=sender.next_payload();if(!payload)break;
        if(Clock::now()>=deadline)return result;
        // A real regenerated TX frame: changed source, path H bit and padding.
        // The detector gets ALL raw PCM, and never an extracted packet/header.
        auto pcm=transmit("DP0SNX","DP0SNX",*payload,
            TransmitOptions{.path_repeated=true,.opening_flags=4});
        result.largest_frame=std::max(result.largest_frame,pcm.size());
        double energy=0;for(float x:pcm)energy+=double(x)*x;
        check(energy>0,"zero transmitter power");
        const auto gain=static_cast<float>(std::sqrt(source_power*pcm.size()/energy));
        const auto frame=sender.payloads_emitted()-1;
        const bool erased=frame<lost_leading||frame>=planned-lost_trailing;
        std::vector<float> capture;
        if(frame<lost_leading)result.leading_samples+=pcm.size();
        if(frame>=planned-lost_trailing)result.trailing_samples+=pcm.size();
        for(auto& x:pcm) {
            x*=gain;
            result.energy+=double(x)*x;
            x=channel.sample(erased?0.f:x);
        }
        // Continue sending/charging the WHOLE finite train after delivery, but
        // no further DSP can change its complete-message success outcome.
        if(streaming) {
            if(!result.complete||diagnose_stripes) {
                // Separate PTT windows with no access to the payload start.
                // Advance a separate noise source through the guards so the
                // actual on-air samples stay identical to the direct test.
                capture.resize(128+chunks()%(sample_rate/5));
                for(auto& x:capture)x=guard.sample(0);
                capture.insert(capture.end(),pcm.begin(),pcm.end());
                for(unsigned n=0;n<sample_rate/4;++n)capture.push_back(guard.sample(0));
                auto remaining=std::span<const float>(capture);
                while(!remaining.empty()) {
                    const auto count=std::min<std::size_t>(remaining.size(),17+chunks()%7000);
                    if(!result.complete)receiver.consume(remaining.first(count));
                    remaining=remaining.subspan(count);
                    if(receiver.buffered_samples()>4*sample_rate)
                        throw std::runtime_error("stream history exceeded its four-second bound");
                }
                if(!result.complete) {
                    receiver.finish_capture();
                    result.stripes=receiver.stripes_received();
                    for(auto& message:receiver.take_messages()) {
                        check_message(message,page);result.complete=true;
                    }
                }
            }
        } else if(!result.complete) {
            if(const auto stripe=detect(pcm,divider,search)) {
                ++result.stripes;
                // Do not reject or repair observations using the known source.
                // Native quality, erasures and integrity decide acceptance.
                if(auto message=receiver.push_stripe(*stripe)) {
                    check_message(*message,page);result.complete=true;
                }
            }
        }
        // This optional diagnostic runs a second blind detector pass after
        // the production-shaped receiver has consumed the input. It uses
        // no ciphertext hints and reports only aggregate error categories.
        if(diagnose_stripes&&!erased) {
            const auto observed=streaming?detect(capture,divider,search):detect(pcm,divider,search);
            auto& e=result.evidence;++e.visible_frames;
            if(!observed)++e.missed_frames;
            else {
                const auto expected=transmission_stripe(divider,frame,page).ordinal;
                e.wrong_ordinals+=observed->ordinal!=expected;
                if(observed->ordinal>=identity_extent(divider,page)/stripe_bytes(divider,page))continue;
                for(std::size_t b=0;b<observed->data.size();++b) {
                    const auto at=record_byte_offset(divider,observed->ordinal,b,page);
                    const bool init=at%page_record_bytes<page_initialization_bytes;
                    auto& total=init?e.init_bytes:e.body_bytes;
                    auto& correct=init?e.init_correct:e.body_correct;
                    auto& wrong=init?e.init_wrong:e.body_wrong;
                    ++total;
                    if(observed->data[b]==record[at])++correct;
                    else ++wrong;
                }
            }
        }
    }
    result.samples=channel.samples();result.outage_samples=channel.absent();
    result.seconds=std::chrono::duration<double>(Clock::now()-start).count();result.finished=true;
    return result;
}

// A test-only actual slow binary FSK AUDIO reference, not a second operating
// modem. Both tones have integer cycles per complete symbol and are mutually
// orthogonal: f0=1200, f1=1200+1200/divider Hz. It receives oracle symbol/record
// timing, zero acquisition overhead and cyclic soft combining. This is an
// optimistic known-timing comparison, not qualified FSK acquisition behavior.
Outcome binary_fsk(const Keys& keys,const Record& record,unsigned divider,double cn0,
                   bool outage,std::uint64_t seed,bool noise,std::size_t total_samples,
                   Clock::time_point deadline,bool page,std::size_t leading_samples,std::size_t trailing_samples) {
    const auto start=Clock::now();Outcome result;
    const std::size_t symbol_samples=samples_per_bit*divider;
    std::array<std::vector<std::complex<float>>,2> tones;
    for(unsigned bit=0;bit<2;++bit) {
        tones[bit].resize(symbol_samples);
        for(std::size_t i=0;i<symbol_samples;++i)
            tones[bit][i]=std::polar(1.f,static_cast<float>(2*std::numbers::pi*(divider+bit)*i/symbol_samples));
    }
    // Count the exact fractional FINAL symbol in both energy and duration.
    // Complete symbols begin/end at the same phase, so the signal is phase
    // continuous even when the transmitted bit changes.
    const auto whole=total_samples/symbol_samples,tail=total_samples%symbol_samples;
    double raw_energy=double(whole*symbol_samples)/2.;
    const auto bits=page?page_record_bytes*8:record_bits;
    const auto last_bit=unsigned((record[(whole%bits)/8]>>((whole%bits)%8))&1u);
    for(std::size_t i=0;i<tail;++i) {
        const double x=tones[last_bit][i].imag();raw_energy+=x*x;
    }
    check(raw_energy>0,"empty FSK comparison");
    const auto amplitude=static_cast<float>(std::sqrt(source_power*total_samples/raw_energy));
    std::vector<double> evidence(bits);
    std::vector<bool> observed(bits);
    AudioChannel channel(cn0,outage,seed,noise);
    for(std::size_t symbol=0,at=0;at<total_samples;++symbol) {
        if((symbol%64)==0&&Clock::now()>=deadline)return result;
        const auto count=std::min(symbol_samples,total_samples-at);
        const auto position=symbol%bits;
        const unsigned bit=(record[position/8]>>(position%8))&1u;
        std::array<double,2> real{},imag{},cc{},ss{},cs{};
        for(std::size_t i=0;i<count;++i) {
            // Match exact lost packet durations (including variable stuffing).
            // Lost receive audio still costs the entire source energy.
            const bool erased=at+i<leading_samples||at+i>=total_samples-trailing_samples;
            const float tx=amplitude*tones[bit][i].imag();
            result.energy+=double(tx)*tx;
            const float rx=channel.sample(erased?0.f:tx);
            for(unsigned b=0;b<2;++b) {
                const auto wave=tones[b][i];
                real[b]+=rx*wave.real();imag[b]+=rx*wave.imag();
                cc[b]+=double(wave.real())*wave.real();ss[b]+=double(wave.imag())*wave.imag();
                cs[b]+=double(wave.real())*wave.imag();
            }
        }
        std::array<double,2> power{};
        for(unsigned b=0;b<2;++b) {
            // Quadrature least-squares energy also handles a nonorthogonal
            // final partial symbol; no leftover airtime is silently dropped.
            const double determinant=cc[b]*ss[b]-cs[b]*cs[b];
            check(determinant>1e-8,"degenerate partial FSK symbol");
            power[b]=(ss[b]*real[b]*real[b]+cc[b]*imag[b]*imag[b]-2*cs[b]*real[b]*imag[b])/determinant;
        }
        evidence[position]+=power[1]-power[0];observed[position]=true;at+=count;
    }
    Record decision{};std::vector<std::size_t> erased;
    const auto active_bytes=bits/8;
    for(std::size_t byte=0;byte<active_bytes;++byte) {
        bool present=true;
        for(unsigned bit=0;bit<8;++bit) {
            const auto position=8*byte+bit;present&=observed[position];
            if(evidence[position]>0)decision[byte]|=static_cast<std::uint8_t>(1u<<bit);
            if(((decision[byte]^record[byte])>>bit)&1u)++result.bit_errors;
        }
        if(!present)erased.push_back(byte);
    }
    if(page) {
        // This reference FSK control repeats the base sweep. It never
        // observed the extra 50x parity, even when the fixture contains it.
        for(std::size_t i=page_record_bytes;i<page_coded_bytes;++i)erased.push_back(i);
        if(auto message=open_page(keys,"0",decision,erased)) {check_message(*message,true);result.complete=true;}
    } else {
        Assembler assembler(keys,"0",divider);
        if(auto message=assembler.push(decision,erased)) {check_message(*message);result.complete=true;}
    }
    result.samples=channel.samples();result.outage_samples=channel.absent();
    result.seconds=std::chrono::duration<double>(Clock::now()-start).count();result.finished=true;
    return result;
}

struct Pair {Outcome tunnel,fsk;};
Pair compare(const Keys& keys,const Record& record,unsigned divider,double cn0,bool outage,
             std::uint64_t seed,bool noise,Clock::time_point deadline,
             bool streaming=false,bool normal_search=false,unsigned sweeps=2,bool page=false,unsigned limit=0,
             unsigned lost_leading=0,unsigned lost_trailing=0,bool diagnose_stripes=false) {
    Pair pair;pair.tunnel=receive_tunnel(keys,record,divider,cn0,outage,seed,noise,deadline,streaming,normal_search,sweeps,page,limit,
                                        lost_leading,lost_trailing,diagnose_stripes);
    if(!pair.tunnel.finished)return pair;
    pair.fsk=binary_fsk(keys,record,divider,cn0,outage,seed,noise,pair.tunnel.samples,deadline,page,
                        pair.tunnel.leading_samples,pair.tunnel.trailing_samples);
    if(pair.fsk.finished) {
        check(pair.fsk.samples==pair.tunnel.samples,"comparison airtime mismatch");
        check(pair.fsk.outage_samples==pair.tunnel.outage_samples,"comparison outage-clock mismatch");
        for(const auto* result:{&pair.tunnel,&pair.fsk})
            check(std::abs(result->energy/result->samples-source_power)<1e-6,"comparison source-power mismatch");
        if(outage)check(pair.tunnel.outage_samples>0&&pair.tunnel.outage_samples<pair.tunnel.samples,
                        "outage scenario did not contain both signal and absence");
    }
    return pair;
}
void smoke(const Keys& keys,const Record& record,Clock::time_point deadline,bool page,
           const std::optional<unsigned>& selected_divider) {
    // Exercise both the fast route and the default divided DATA route before
    // interpreting noisy outcomes. The source and channel are fixed controls;
    // native cryptographic initialization stays fresh unless a fixture is used.
    std::vector<unsigned> controls;
    if(selected_divider)controls.push_back(*selected_divider);
    else if(page)controls.push_back(5);
    else controls={1,5};
    for(unsigned divider:controls) {
        const auto profile_record=(!page&&divider==1&&!selected_divider)?fixture(keys,{},false,1):record;
        const auto pair=compare(keys,profile_record,divider,50,false,seed_base,false,deadline,
                                false,false,2,page);
        check(pair.tunnel.finished&&pair.fsk.finished,"clean control exceeded experiment budget");
        check(pair.tunnel.complete&&pair.fsk.complete,"clean control failed complete native message recovery");
        check(pair.fsk.bit_errors==0,"clean FSK reference changed ciphertext bits");
        const auto bits=page?page_record_bytes*8:record_bits;
        check((pair.fsk.samples/(samples_per_bit*divider))%bits!=0,
              "clean control omitted partial final record repeat");
        std::cout<<"clean_control=tunnel_and_known_timing_fsk_complete profile="
            <<(page?page_profile():divider==1?"bulk_fast_1x":"bulk_default")<<" divider="<<divider
            <<" partial_final_record=true\n";
    }
}
double numeric(std::string_view text) {
    std::size_t used=0;const auto value=std::stod(std::string(text),&used);
    check(used==text.size()&&std::isfinite(value),"invalid numeric argument");return value;
}
struct Options {
    bool all=false,stream=false,normal_search=false,page=false,diagnose_stripes=false;
    unsigned trials=1,first=0,sweeps=2,limit=0;
    unsigned lost_leading=0,lost_trailing=0;
    double ebn0=12;
    std::optional<unsigned> divider;
    std::optional<std::filesystem::path> path;
};
Options options(int argc,char** argv) {
    Options result;bool comparison_option=false;
    for(int i=1;i<argc;++i) {
        const std::string_view option=argv[i];
        if(option=="--all")result.all=true;
        else if(option=="--stream-outage")result.stream=true;
        else if(option=="--normal-search")result.normal_search=true;
        else if(option=="--trace-stripes")result.diagnose_stripes=true;
        else if(option=="--page")result.page=true;
        else if(option=="--nano-page"){result.page=true;page_text=nano_text;}
        else if(option=="--micro-page"){result.page=true;page_text=micro_text;}
        else if(option=="--tiny-page"){result.page=true;page_text=tiny_text;}
        else if(option=="--status-page"){result.page=true;page_text=status_text;}
        else if(option=="--short-page"){result.page=true;page_text=short_text;}
        else if(option=="--help") {
            std::cout<<"Usage: test_tunnel_sensitivity [--page | --short-page | --tiny-page | --status-page | --micro-page | --nano-page] [--all | --stream-outage] [--divider 1|2|3|5|10|25|50|100] [--normal-search] [--trace-stripes] [--sweeps 1..3] [--exchanges N] [--lost-leading N] [--lost-trailing N] [--ebn0 DB] [--trials 1..3] [--first-trial 0..99] [--fixture PATH]\n"
                "--page compares an unsigned CQ page. --short-page, --tiny-page, --status-page, --micro-page and --nano-page use 50, 34, 18, 26 and 10 shared dictionary bits. The default compares 600-byte bulk records.\n"
                "--stream-outage defaults to dividers 5x and 100x; --divider selects one supported profile. --all compares all dividers unless selected.\n"
                "--normal-search enables declared frequency search; --exchanges selects an exact page prefix.\n"
                "--trace-stripes runs a second blind detector and reports aggregate init/body counts and errors; diagnostics never feed the receiver.\n"
                "--lost-leading and --lost-trailing erase whole replies at the pass edges while charging their airtime.\n"
                "Default: clean complete-message smoke only. Compact pages can share a fixture across dividers.\n"
                "The 110 s cap includes controls (300 s with --normal-search).\n";
            std::exit(0);
        } else {
            check(i+1<argc,"option requires an argument");const std::string_view value=argv[++i];
            if(option=="--ebn0") {comparison_option=true;result.ebn0=numeric(value);check(result.ebn0>=-10&&result.ebn0<=30,"Eb/N0 outside -10..30 dB");}
            else if(option=="--exchanges") {
                const auto n=numeric(value);
                check(n>=stripes_per_record(50,true)&&n<=stripes_per_record(100,true)&&n==std::floor(n),"bad page prefix length");
                result.limit=static_cast<unsigned>(n);
            }
            else if(option=="--lost-leading") {
                const auto n=numeric(value);check(n>=0&&n<=80&&n==std::floor(n),"bad leading loss count");
                result.lost_leading=static_cast<unsigned>(n);
            }
            else if(option=="--lost-trailing") {
                const auto n=numeric(value);check(n>=0&&n<=80&&n==std::floor(n),"bad trailing loss count");
                result.lost_trailing=static_cast<unsigned>(n);
            }
            else if(option=="--sweeps") {const auto n=numeric(value);check(n>=1&&n<=3&&n==std::floor(n),"sweeps outside 1..3");result.sweeps=static_cast<unsigned>(n);}
            else if(option=="--trials") {comparison_option=true;const auto n=numeric(value);check(n>=1&&n<=3&&n==std::floor(n),"trials outside 1..3");result.trials=static_cast<unsigned>(n);}
            else if(option=="--first-trial") {comparison_option=true;const auto n=numeric(value);check(n>=0&&n<=99&&n==std::floor(n),"first trial outside 0..99");result.first=static_cast<unsigned>(n);}
            else if(option=="--divider") {
                const auto n=numeric(value);check(n>=1&&n<=100&&n==std::floor(n),"invalid divider");
                result.divider=static_cast<unsigned>(n);
                check(std::find(dividers.begin(),dividers.end(),*result.divider)!=dividers.end(),
                      "divider must be one of 1,2,3,5,10,25,50,100");
            }
            else if(option=="--fixture")result.path=std::filesystem::path(value);
            else throw std::runtime_error("unknown sensitivity option: "+std::string(option));
        }
    }
    check(!result.limit||(result.stream&&result.page&&(result.divider==50||result.divider==100)),
          "--exchanges requires a 50x or 100x page in --stream-outage");
    if(result.limit) {
        const auto per_sweep=stripes_per_record(*result.divider,true);
        check(result.limit>=(*result.divider==50?per_sweep:minimum_slow_page_exchanges),
              "page prefix is shorter than one complete required sweep");
        check(result.limit<=per_sweep*result.sweeps,"page prefix exceeds selected sweeps");
        if(*result.divider==100)check(result.sweeps==1,"100x page prefixes use one sweep");
        if(*result.divider==50&&result.limit>per_sweep&&result.sweeps!=2)
            throw std::runtime_error("50x prefixes above 40 require two sweeps");
    }
    check((!result.lost_leading&&!result.lost_trailing)||(result.stream&&result.page&&
          (result.divider==50||result.divider==100)),"edge loss requires a 50x or 100x page stream diagnostic");
    const auto exchanges=result.limit?result.limit:(result.page&&result.divider?
        stripes_per_record(*result.divider,true)*result.sweeps:0);
    if(result.lost_leading||result.lost_trailing)
        check(result.lost_leading+result.lost_trailing<exchanges,"edge losses must leave at least one exchange");
    check(result.sweeps==2||result.stream||result.all,"--sweeps requires --all or --stream-outage");
    check(!result.normal_search||result.stream||result.all,"--normal-search requires --all or --stream-outage");
    check(!result.diagnose_stripes||(result.stream&&result.page&&result.divider.has_value()),
          "--trace-stripes requires a selected page divider in --stream-outage");
    check(!(result.all&&result.stream),"choose one diagnostic");
    check(!result.path||result.divider.has_value(),"--fixture requires --divider so one native profile is selected");
    check(result.all||result.stream||!comparison_option,"comparison options require a diagnostic");return result;
}
}

int main(int argc,char** argv)try {
    const auto opt=options(argc,argv);
    if(page_text==nano_text)check(text_layout(source(true)).dictionary_bits==nano_page_bits,"refresh 10-bit dictionary fixture");
    if(page_text==micro_text)check(text_layout(source(true)).dictionary_bits==micro_page_bits,"refresh 26-bit dictionary fixture");
    if(page_text==tiny_text)check(text_layout(source(true)).dictionary_bits==tiny_page_bits,"refresh 34-bit dictionary fixture");
    if(page_text==status_text)check(text_layout(source(true)).dictionary_bits==18,"refresh 18-bit dictionary fixture");
    if(page_text==short_text)check(text_layout(source(true)).dictionary_bits==short_page_bits,"refresh 50-bit dictionary fixture");
    const auto start=Clock::now(),deadline=start+std::chrono::seconds(opt.normal_search?300:110);
    Keys keys;const auto record=fixture(keys,opt.path,opt.page,opt.divider.value_or(5));
    const auto geometry=opt.page?page_profile():"bulk_600B";
    std::cout<<std::setprecision(9)<<"profile="<<geometry<<" record_sha256="<<identity(record)
        <<" sweep_bytes="<<(opt.page?page_record_bytes:record.size())
        <<" native_storage_bytes="<<record.size()<<'\n';
    smoke(keys,record,deadline,opt.page,opt.divider);
    if(opt.stream) {
        const std::vector<unsigned> selected=opt.divider?std::vector<unsigned>{*opt.divider}:std::vector<unsigned>{5,100};
        std::size_t planned=0,completed=0;bool unfinished=false,failed=false;
        for(unsigned trial=opt.first;trial<opt.first+opt.trials;++trial)for(unsigned divider:selected) {
            const double cn0=opt.ebn0+10*std::log10(double(native_baud)/divider);
            // A fixed fixture and page prefix use the same noise/outage
            // realization across 50x and 100x. Airtime differs by design.
            const auto seed=seed_base^(std::uint64_t(opt.page&&opt.limit?100:divider)<<32)^
                (0x9e3779b97f4a7c15ULL*trial);
            ++planned;
            const auto active_record=(!opt.page&&divider==1&&!opt.path)?fixture(keys,{},false,1):record;
            const auto pair=compare(keys,active_record,divider,cn0,true,seed,true,deadline,true,
                                    opt.normal_search,opt.sweeps,opt.page,opt.limit,
                                    opt.lost_leading,opt.lost_trailing,opt.diagnose_stripes);
            const auto& result=pair.tunnel;
            const double exchange=exchange_seconds(divider,.35,opt.page);
            const auto count=opt.limit?opt.limit:stripes_per_record(divider,opt.page)*opt.sweeps;
            const double planned_seconds=exchange*count;
            std::cout<<"profile="<<geometry<<" stream_outage divider="<<divider<<" seed="<<seed<<" cn0_db_hz="<<cn0
                <<" sweeps="<<opt.sweeps<<" lost_leading="<<opt.lost_leading<<" lost_trailing="<<opt.lost_trailing
                <<" zero_offset=true search_hz="<<(opt.normal_search?Search{}.frequency_radius_hz:0.)
                <<" periodic_loss=0.17 arbitrary_chunks=true workers="<<(opt.normal_search?"auto":"1")
                <<" modeled_exchange_seconds="<<exchange<<" modeled_stripes="<<count
                <<" page_ebn0_db="<<opt.ebn0
                <<" modeled_train_seconds="<<planned_seconds<<" fits_600s_pass="<<(planned_seconds<=600)
                <<" stripes="<<result.stripes<<" complete="<<result.complete
                <<" finished="<<result.finished<<" wall_seconds="<<result.seconds
                <<" audio_seconds="<<double(result.samples)/sample_rate<<" fsk_complete="<<pair.fsk.complete
                <<" fsk_errors="<<pair.fsk.bit_errors<<" fsk_finished="<<pair.fsk.finished<<std::endl;
            if(opt.diagnose_stripes) {
                const auto& e=result.evidence;
                std::cout<<"stripe_evidence divider="<<divider<<" visible="<<e.visible_frames
                    <<" missed="<<e.missed_frames<<" wrong_ordinal="<<e.wrong_ordinals
                    <<" init_bytes="<<e.init_bytes<<" init_correct="<<e.init_correct
                    <<" init_wrong="<<e.init_wrong<<" body_bytes="<<e.body_bytes
                    <<" body_correct="<<e.body_correct<<" body_wrong="<<e.body_wrong<<std::endl;
            }
            if(!result.finished||!pair.fsk.finished){unfinished=true;continue;}
            ++completed;
            failed|=!result.complete;
        }
        std::cout<<"completed_comparisons="<<completed<<" planned_comparisons="<<planned
                 <<" coverage_complete="<<!unfinished<<'\n';
        return unfinished?2:failed?1:0;
    }
    if(!opt.all) {std::cout<<"Tunnel sensitivity smoke passed; manual comparison: --all\n";return 0;}
    std::cout<<"profile="<<geometry<<" diagnostic_only=true trials="<<opt.trials
        <<" repeats="<<opt.sweeps<<" source_power="<<source_power
        <<" ebn0_db="<<opt.ebn0<<" ebn0_denominator=1200/divider_reference_gross_binary_bits_per_second\n"
        <<"post_fm_audio_only=true spread=None offset_hz=0 clock_ppm=0 detector_workers="<<(opt.normal_search?"auto":"1")
        <<" isolated_regenerated_frame_windows=true fsk_oracle_timing=true fsk_sync_overhead=0\n"
        <<"dsp_stops_at_first_delivery=true tunnel_wall_is_outcome_dependent=true"
        " matched_power_is_before_outages=true no_throughput_or_capacity_claim=true\n"
        <<"outage_period_seconds=17.3 outage_duty=0.17 noise_retained_during_outage=true"
        " same_noise_sequence_and_clock=true partial_final_fsk_symbol_and_record_charged=true\n"
        <<"Single/few seeded outcomes do not estimate a sensitivity threshold, a delivery probability,"
        " RF-FM behavior, arbitrary stream acquisition, or hardware capacity. Ciphertext is fresh unless --fixture is reused.\n"
        <<"Eb/N0 uses the reference's gross bit rate. record_ebn0_db instead charges the entire equal"
        " airtime to the same "<<(opt.page?"1280 compact page bits":"4800 protected-record bits")
        <<", including every repeat and Tunnel header.\n"
        "profile,trial,divider,condition,seed,cn0_db_hz,ebn0_db,airtime_s,outage_s,tunnel_complete,fsk_complete,"
        "tunnel_detected_before_delivery,fsk_final_bit_errors,tunnel_stage,fsk_stage,tunnel_wall_s,fsk_wall_s,"
        "largest_frame_samples,record_ebn0_db,modeled_train_seconds,fits_600s_pass\n";
    bool unfinished=false;unsigned completed=0;
    std::vector<unsigned> selected;
    if(opt.divider)selected.push_back(*opt.divider);else selected.assign(dividers.begin(),dividers.end());
    std::size_t planned=0;
    for(unsigned trial=opt.first;trial<opt.first+opt.trials;++trial)for(unsigned divider:selected)for(bool outage:{false,true}) {
        ++planned;
        const double cn0=opt.ebn0+10*std::log10(double(native_baud)/divider);
        // Consecutive seeds alone move the outage by only a sample or two.
        // Separate both its initial phase and the independent noise stream.
        const auto seed=seed_base^(std::uint64_t(divider)<<32)^(0x9e3779b97f4a7c15ULL*trial);
        if(Clock::now()>=deadline) {unfinished=true;std::cout<<"unexecuted profile="<<geometry<<" trial="<<trial<<" divider="<<divider<<" outage="<<outage<<" reason=wall_cap\n";continue;}
        const auto active_record=(!opt.page&&divider==1&&!opt.path)?fixture(keys,{},false,1):record;
        const auto pair=compare(keys,active_record,divider,cn0,outage,seed,true,deadline,
                                false,opt.normal_search,opt.sweeps,opt.page);
        if(!pair.tunnel.finished||!pair.fsk.finished) {
            unfinished=true;std::cout<<"incomplete profile="<<geometry<<" trial="<<trial<<" divider="<<divider<<" outage="<<outage
                <<" tunnel_finished="<<pair.tunnel.finished<<" fsk_finished="<<pair.fsk.finished<<" reason=wall_cap\n";continue;
        }
        ++completed;
        const double modeled_train=exchange_seconds(divider,.35,opt.page)*
            stripes_per_record(divider,opt.page)*opt.sweeps;
        std::cout<<geometry<<','<<trial<<','<<divider<<','<<(outage?"awgn_and_outage":"awgn")<<','<<seed<<','<<cn0<<','<<opt.ebn0
            <<','<<double(pair.tunnel.samples)/sample_rate<<','<<double(pair.tunnel.outage_samples)/sample_rate
            <<','<<pair.tunnel.complete<<','<<pair.fsk.complete<<','<<pair.tunnel.stripes<<','<<pair.fsk.bit_errors<<','
            <<(pair.tunnel.complete?"complete":pair.tunnel.stripes?"record_or_integrity":"sync_identity_or_data")<<','
            <<(pair.fsk.complete?"complete":"record_or_integrity")<<','<<pair.tunnel.seconds<<','<<pair.fsk.seconds
            <<','<<pair.tunnel.largest_frame<<','
            <<cn0-10*std::log10(double((opt.page?page_record_bytes:fixed_record_bytes)*8)*sample_rate/pair.tunnel.samples)
            <<','<<modeled_train<<','<<(modeled_train<=600)<<std::endl;
    }
    std::cout<<"completed_comparisons="<<completed<<" planned_comparisons="<<planned
        <<" wall_seconds="<<std::chrono::duration<double>(Clock::now()-start).count()
        <<" coverage_complete="<<!unfinished<<'\n';
    return unfinished?2:0;
}catch(const std::exception& e) {std::cerr<<"Tunnel sensitivity: "<<e.what()<<'\n';return 1;}
