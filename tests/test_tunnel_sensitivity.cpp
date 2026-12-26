#include "datapump/tunnel/stream.hpp"
#include "datapump/tunnel/transmit.hpp"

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
constexpr std::array<unsigned,6> dividers={1,2,3,5,10,100};
constexpr double source_power=.245; // 0.7-peak sinusoid, before any outages.
constexpr std::size_t record_bits=fixed_record_bytes*8;
constexpr std::string_view source_text="Satellite Tunnel: bounded complete-message sensitivity comparison.";
constexpr std::uint64_t seed_base=0x6578706572696d65ULL;

void check(bool value,const char* why) {if(!value)throw std::runtime_error(why);}
Bytes source() {return Bytes(source_text.begin(),source_text.end());}
void check_message(const Message& message) {
    check(message.bytes==source()&&!message.file&&!message.authenticated&&!message.save_allowed(),
          "native integrity delivered a changed message or authentication state");
}
std::string identity(const Record& record) {
    std::array<unsigned char,SHA256_DIGEST_LENGTH> digest{};
    check(SHA256(record.data(),record.size(),digest.data())!=nullptr,"fixture SHA256 failed");
    std::ostringstream text;text<<std::hex<<std::setfill('0');
    for(auto byte:digest)text<<std::setw(2)<<unsigned(byte);
    return text.str();
}
Record fixture(const Keys& keys,const std::optional<std::filesystem::path>& path) {
    Record record{};
    if(path&&std::filesystem::exists(*path)) {
        std::ifstream input(*path,std::ios::binary);
        check(bool(input),"cannot open opaque fixture");
        input.read(reinterpret_cast<char*>(record.data()),static_cast<std::streamsize>(record.size()));
        check(input.gcount()==static_cast<std::streamsize>(record.size())&&
              input.peek()==std::char_traits<char>::eof(),"fixture must contain exactly 600 ciphertext bytes");
    } else {
        const auto records=seal_message(keys,"0",source(),false,1766700000);
        check(records.size()==1,"comparison source must fit one fixed record");record=records.front();
        if(path) {
            std::ofstream output(*path,std::ios::binary|std::ios::trunc);
            check(bool(output),"cannot create opaque fixture");
            output.write(reinterpret_cast<const char*>(record.data()),static_cast<std::streamsize>(record.size()));
            check(bool(output),"cannot write opaque fixture");
        }
    }
    Assembler verify(keys,"0");const auto message=verify.push(record);
    check(message.has_value(),"opaque fixture failed canonical native integrity");check_message(*message);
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
    double energy=0,seconds=0;
};
Outcome receive_tunnel(const Keys& keys,const Record& record,unsigned divider,double cn0,
               bool outage,std::uint64_t seed,bool noise,Clock::time_point deadline,bool streaming=false,bool normal_search=false,unsigned sweeps=2) {
    const auto start=Clock::now();Outcome result;
    Search search;
    if(!normal_search){search.frequency_radius_hz=0;search.workers=1;}
    Receiver receiver(keys,"0",divider,search);Sender sender(record,divider,sweeps);
    AudioChannel channel(cn0,outage,seed,noise);
    AudioChannel guard(cn0,false,seed^0x36dac88e4db162d2ULL,noise);
    std::mt19937 chunks(14651);
    while(auto payload=sender.next_payload()) {
        if(Clock::now()>=deadline)return result;
        // A real regenerated TX frame: changed source, path H bit and padding.
        // The detector gets ALL raw PCM, and never an extracted packet/header.
        auto pcm=transmit("DP0SNX","DP0SNX",*payload,
            TransmitOptions{.path_repeated=true,.opening_flags=4});
        result.largest_frame=std::max(result.largest_frame,pcm.size());
        double energy=0;for(float x:pcm)energy+=double(x)*x;
        check(energy>0,"zero transmitter power");
        const auto gain=static_cast<float>(std::sqrt(source_power*pcm.size()/energy));
        for(auto& x:pcm) {x*=gain;result.energy+=double(x)*x;x=channel.sample(x);}
        // Continue sending/charging the WHOLE finite train after delivery, but
        // no further DSP can change its complete-message success outcome.
        if(!result.complete) {
            receiver.discontinuity();
            if(streaming) {
                // Separate PTT windows with no access to the payload start.
                // Advance a separate noise source through the guards so the
                // actual on-air samples stay identical to the direct test.
                std::vector<float> capture(128+chunks()%(sample_rate/5));
                for(auto& x:capture)x=guard.sample(0);
                capture.insert(capture.end(),pcm.begin(),pcm.end());
                for(unsigned n=0;n<sample_rate/4;++n)capture.push_back(guard.sample(0));
                auto remaining=std::span<const float>(capture);
                while(!remaining.empty()) {
                    const auto count=std::min<std::size_t>(remaining.size(),17+chunks()%7000);
                    receiver.consume(remaining.first(count));remaining=remaining.subspan(count);
                    if(receiver.buffered_samples()>4*sample_rate)
                        throw std::runtime_error("stream history exceeded its four-second bound");
                }
                result.stripes=receiver.stripes_received();
                for(auto& message:receiver.take_messages()) {
                    check_message(message);result.complete=true;
                }
            } else if(const auto stripe=detect(pcm,divider,search)) {
                ++result.stripes;
                // Do not reject or repair observations using the known source.
                // Native quality, erasures and integrity decide acceptance.
                if(auto message=receiver.push_stripe(*stripe)) {
                    check_message(*message);result.complete=true;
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
                   Clock::time_point deadline) {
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
    const auto last_bit=unsigned((record[(whole%record_bits)/8]>>((whole%record_bits)%8))&1u);
    for(std::size_t i=0;i<tail;++i) {
        const double x=tones[last_bit][i].imag();raw_energy+=x*x;
    }
    check(raw_energy>0,"empty FSK comparison");
    const auto amplitude=static_cast<float>(std::sqrt(source_power*total_samples/raw_energy));
    std::array<double,record_bits> evidence{};
    std::array<bool,record_bits> observed{};
    AudioChannel channel(cn0,outage,seed,noise);
    for(std::size_t symbol=0,at=0;at<total_samples;++symbol) {
        if((symbol%64)==0&&Clock::now()>=deadline)return result;
        const auto count=std::min(symbol_samples,total_samples-at);
        const auto position=symbol%record_bits;
        const unsigned bit=(record[position/8]>>(position%8))&1u;
        std::array<double,2> real{},imag{},cc{},ss{},cs{};
        for(std::size_t i=0;i<count;++i) {
            const float tx=amplitude*tones[bit][i].imag();result.energy+=double(tx)*tx;
            const float rx=channel.sample(tx);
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
    for(std::size_t byte=0;byte<decision.size();++byte) {
        bool present=true;
        for(unsigned bit=0;bit<8;++bit) {
            const auto position=8*byte+bit;present&=observed[position];
            if(evidence[position]>0)decision[byte]|=static_cast<std::uint8_t>(1u<<bit);
            if(((decision[byte]^record[byte])>>bit)&1u)++result.bit_errors;
        }
        if(!present)erased.push_back(byte);
    }
    Assembler assembler(keys,"0");
    if(auto message=assembler.push(decision,erased)) {check_message(*message);result.complete=true;}
    result.samples=channel.samples();result.outage_samples=channel.absent();
    result.seconds=std::chrono::duration<double>(Clock::now()-start).count();result.finished=true;
    return result;
}

struct Pair {Outcome tunnel,fsk;};
Pair compare(const Keys& keys,const Record& record,unsigned divider,double cn0,bool outage,
             std::uint64_t seed,bool noise,Clock::time_point deadline,
             bool streaming=false,bool normal_search=false,unsigned sweeps=2) {
    Pair pair;pair.tunnel=receive_tunnel(keys,record,divider,cn0,outage,seed,noise,deadline,streaming,normal_search,sweeps);
    if(!pair.tunnel.finished)return pair;
    pair.fsk=binary_fsk(keys,record,divider,cn0,outage,seed,noise,pair.tunnel.samples,deadline);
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
void smoke(const Keys& keys,const Record& record,Clock::time_point deadline) {
    // Exercise both the fast route and the default divided DATA route before
    // interpreting noisy outcomes. The source and channel are fixed controls;
    // native cryptographic initialization stays fresh unless a fixture is used.
    for(unsigned divider:{1u,5u}) {
        const auto pair=compare(keys,record,divider,50,false,seed_base,false,deadline);
        check(pair.tunnel.finished&&pair.fsk.finished,"clean control exceeded experiment budget");
        check(pair.tunnel.complete&&pair.fsk.complete,"clean control failed complete native message recovery");
        check(pair.fsk.bit_errors==0,"clean FSK reference changed ciphertext bits");
        check((pair.fsk.samples/(samples_per_bit*divider))%record_bits!=0,
              "clean control omitted partial final record repeat");
        std::cout<<"clean_control=tunnel_and_known_timing_fsk_complete divider="<<divider
            <<" partial_final_record=true\n";
    }
}
double numeric(std::string_view text) {
    std::size_t used=0;const auto value=std::stod(std::string(text),&used);
    check(used==text.size()&&std::isfinite(value),"invalid numeric argument");return value;
}
struct Options {bool all=false,stream=false,normal_search=false;unsigned trials=1,first=0,sweeps=2;double ebn0=12;std::optional<std::filesystem::path> path;};
Options options(int argc,char** argv) {
    Options result;bool comparison_option=false;
    for(int i=1;i<argc;++i) {
        const std::string_view option=argv[i];
        if(option=="--all")result.all=true;
        else if(option=="--stream-outage")result.stream=true;
        else if(option=="--normal-search")result.normal_search=true;
        else if(option=="--help") {
            std::cout<<"Usage: test_tunnel_sensitivity [--all | --stream-outage [--normal-search] [--sweeps 1..3]] [--ebn0 DB] [--trials 1..3] [--first-trial 0..99] [--fixture PATH]\n"
                "--stream-outage: 5x and 100x periodic outages through the streaming receiver.\n"
                "Default: clean complete-message smoke only. --all: all six dividers, AWGN and AWGN+outages.\n"
                "The 110 s cap includes controls (300 s for --normal-search with the ordinary frequency and worker settings). --fixture creates/loads one opaque 600-byte native record.\n";
            std::exit(0);
        } else {
            check(i+1<argc,"option requires an argument");const std::string_view value=argv[++i];
            if(option=="--ebn0") {comparison_option=true;result.ebn0=numeric(value);check(result.ebn0>=-10&&result.ebn0<=30,"Eb/N0 outside -10..30 dB");}
            else if(option=="--sweeps") {const auto n=numeric(value);check(n>=1&&n<=3&&n==std::floor(n),"sweeps outside 1..3");result.sweeps=static_cast<unsigned>(n);}
            else if(option=="--trials") {comparison_option=true;const auto n=numeric(value);check(n>=1&&n<=3&&n==std::floor(n),"trials outside 1..3");result.trials=static_cast<unsigned>(n);}
            else if(option=="--first-trial") {comparison_option=true;const auto n=numeric(value);check(n>=0&&n<=99&&n==std::floor(n),"first trial outside 0..99");result.first=static_cast<unsigned>(n);}
            else if(option=="--fixture")result.path=std::filesystem::path(value);
            else throw std::runtime_error("unknown sensitivity option: "+std::string(option));
        }
    }
    check(result.sweeps==2||result.stream,"--sweeps requires --stream-outage");
    check(!result.normal_search||result.stream,"--normal-search requires --stream-outage");
    check(!(result.all&&result.stream),"choose one diagnostic");
    check(result.all||result.stream||!comparison_option,"comparison options require a diagnostic");return result;
}
}

int main(int argc,char** argv)try {
    const auto opt=options(argc,argv);
    const auto start=Clock::now(),deadline=start+std::chrono::seconds(opt.normal_search?300:110);
    Keys keys;const auto record=fixture(keys,opt.path);
    std::cout<<std::setprecision(9)<<"record_sha256="<<identity(record)<<" record_bytes="<<record.size()<<'\n';
    smoke(keys,record,deadline);
    if(opt.stream) {
        for(unsigned trial=opt.first;trial<opt.first+opt.trials;++trial)for(unsigned divider:{5u,100u}) {
            const double cn0=opt.ebn0+10*std::log10(double(native_baud)/divider);
            const auto seed=seed_base^(std::uint64_t(divider)<<32)^(0x9e3779b97f4a7c15ULL*trial);
            const auto pair=compare(keys,record,divider,cn0,true,seed,true,deadline,true,opt.normal_search,opt.sweeps);
            const auto& result=pair.tunnel;
            std::cout<<"stream_outage divider="<<divider<<" seed="<<seed<<" cn0_db_hz="<<cn0
                <<" sweeps="<<opt.sweeps<<" zero_offset=true search_hz="<<(opt.normal_search?Search{}.frequency_radius_hz:0.)
                <<" periodic_loss=0.17 arbitrary_chunks=true workers="<<(opt.normal_search?"auto":"1")
                <<" stripes="<<result.stripes<<" complete="<<result.complete
                <<" finished="<<result.finished<<" wall_seconds="<<result.seconds
                <<" audio_seconds="<<double(result.samples)/sample_rate<<" fsk_complete="<<pair.fsk.complete
                <<" fsk_errors="<<pair.fsk.bit_errors<<" fsk_finished="<<pair.fsk.finished<<std::endl;
            if(!result.finished||!pair.fsk.finished)return 2;
            if(!result.complete)return 1;
        }
        return 0;
    }
    if(!opt.all) {std::cout<<"Tunnel sensitivity smoke passed; manual comparison: --all\n";return 0;}
    std::cout<<"diagnostic_only=true trials="<<opt.trials<<" repeats=2 source_power="<<source_power
        <<" ebn0_db="<<opt.ebn0<<" ebn0_denominator=1200/divider_reference_gross_binary_bits_per_second\n"
        <<"post_fm_audio_only=true spread=None offset_hz=0 clock_ppm=0 detector_workers=1"
        " isolated_regenerated_frame_windows=true fsk_oracle_timing=true fsk_sync_overhead=0\n"
        <<"dsp_stops_at_first_delivery=true tunnel_wall_is_outcome_dependent=true"
        " matched_power_is_before_outages=true no_throughput_or_capacity_claim=true\n"
        <<"outage_period_seconds=17.3 outage_duty=0.17 noise_retained_during_outage=true"
        " same_noise_sequence_and_clock=true partial_final_fsk_symbol_and_record_charged=true\n"
        <<"Single/few seeded outcomes do not estimate a sensitivity threshold, a delivery probability,"
        " RF-FM behavior, arbitrary stream acquisition, or hardware capacity. Ciphertext is fresh unless --fixture is reused.\n"
        <<"Eb/N0 uses the reference's gross bit rate. record_ebn0_db instead charges the entire equal"
        " airtime to the same 4800 protected-record bits, including every repeat and Tunnel header.\n"
        <<"trial,divider,condition,seed,cn0_db_hz,ebn0_db,airtime_s,outage_s,tunnel_complete,fsk_complete,"
        "tunnel_detected_before_delivery,fsk_final_bit_errors,tunnel_stage,fsk_stage,tunnel_wall_s,fsk_wall_s,"
        "largest_frame_samples,record_ebn0_db\n";
    bool unfinished=false;unsigned completed=0;
    for(unsigned trial=opt.first;trial<opt.first+opt.trials;++trial)for(unsigned divider:dividers)for(bool outage:{false,true}) {
        const double cn0=opt.ebn0+10*std::log10(double(native_baud)/divider);
        // Consecutive seeds alone move the outage by only a sample or two.
        // Separate both its initial phase and the independent noise stream.
        const auto seed=seed_base^(std::uint64_t(divider)<<32)^(0x9e3779b97f4a7c15ULL*trial);
        if(Clock::now()>=deadline) {unfinished=true;std::cout<<"unexecuted trial="<<trial<<" divider="<<divider<<" outage="<<outage<<" reason=110s_wall_cap\n";continue;}
        const auto pair=compare(keys,record,divider,cn0,outage,seed,true,deadline);
        if(!pair.tunnel.finished||!pair.fsk.finished) {
            unfinished=true;std::cout<<"incomplete trial="<<trial<<" divider="<<divider<<" outage="<<outage
                <<" tunnel_finished="<<pair.tunnel.finished<<" fsk_finished="<<pair.fsk.finished<<" reason=110s_wall_cap\n";continue;
        }
        ++completed;
        std::cout<<trial<<','<<divider<<','<<(outage?"awgn_and_outage":"awgn")<<','<<seed<<','<<cn0<<','<<opt.ebn0
            <<','<<double(pair.tunnel.samples)/sample_rate<<','<<double(pair.tunnel.outage_samples)/sample_rate
            <<','<<pair.tunnel.complete<<','<<pair.fsk.complete<<','<<pair.tunnel.stripes<<','<<pair.fsk.bit_errors<<','
            <<(pair.tunnel.complete?"complete":pair.tunnel.stripes?"record_or_integrity":"sync_identity_or_data")<<','
            <<(pair.fsk.complete?"complete":"record_or_integrity")<<','<<pair.tunnel.seconds<<','<<pair.fsk.seconds
            <<','<<pair.tunnel.largest_frame<<','
            <<cn0-10*std::log10(double(record_bits)*sample_rate/pair.tunnel.samples)<<std::endl;
    }
    std::cout<<"completed_comparisons="<<completed<<" planned_comparisons="<<12*opt.trials
        <<" wall_seconds="<<std::chrono::duration<double>(Clock::now()-start).count()
        <<" coverage_complete="<<!unfinished<<'\n';
    return unfinished?2:0;
}catch(const std::exception& e) {std::cerr<<"Tunnel sensitivity: "<<e.what()<<'\n';return 1;}
