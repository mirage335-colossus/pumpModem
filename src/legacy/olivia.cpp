#include "datapump/legacy/modem.hpp"
#include "olivia_codec.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <deque>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <utility>

namespace datapump::legacy::detail {
namespace {
constexpr double tau=2*std::numbers::pi;
struct Geometry {
    unsigned tones,lanes,symbols,period,idle;
    bool contestia;
    explicit Geometry(Config config):tones(mfsk_tones(config.mode)),
        lanes(std::bit_width(tones)-1),symbols(is_contestia(config.mode)?32:64),
        period(tones?sample_rate*tones/mfsk_bandwidth(config.mode):0),
        idle(config.mode==Mode::olivia4_2000?8:4),contestia(is_contestia(config.mode)) {
        if(!tones||tones>64||!period||period>256)throw std::invalid_argument("Unknown Legacy MFSK geometry");
    }
    std::size_t block_samples() const {return symbols*period;}
    double frequency(Config config,unsigned tone)const {
        const double spacing=static_cast<double>(sample_rate)/period;
        return config.carrier_hz-mfsk_bandwidth(config.mode)/2.+spacing*(tone+.5);
    }
};
unsigned char contestia_code(unsigned char c) {
    if(c>='a'&&c<='z')c=static_cast<unsigned char>(c-'a'+'A');
    if(c==' ')return 59;
    if(c=='\r'||c=='\n')return 60;
    if(c>=33&&c<=90)return static_cast<unsigned char>(c-32);
    if(!c)return 0;
    throw std::invalid_argument("Contestia supports letters, digits, ASCII punctuation through Z, spaces and newlines");
}
char contestia_text(unsigned char code) {
    if(code==59)return ' ';
    if(code==60)return '\n';
    if(code==61)return '\b';
    return static_cast<char>(code+32);
}
struct Character {unsigned char code=0;std::string echo;};
class OliviaTransmitter final:public WaveTransmitter {
    Geometry geometry_;
    TextCallback sent_;
    std::vector<Character> characters_;
    std::size_t source_=0,block_=0,symbol_,position_,emitted_=0,blocks_=0;
    std::deque<std::pair<std::size_t,std::string>> echoes_;
    olivia::Tones tones_{};
    std::vector<double> overlap_,omega_,shape_;
    std::vector<float> output_;
    double phase_=0;
    std::uint32_t random_=0x6d2b79f5U;
    bool tail_done_=false;
    void next_block() {
        std::array<unsigned char,6> bytes{};
        if(block_>=geometry_.idle&&block_<blocks_-geometry_.idle) {
            std::string echo;
            for(unsigned lane=0;lane<geometry_.lanes&&source_<characters_.size();++lane) {
                const auto& character=characters_[source_++];
                bytes[lane]=character.code;echo+=character.echo;
            }
            echoes_.emplace_back((block_+1)*geometry_.block_samples()+geometry_.period,std::move(echo));
        }
        tones_=olivia::encode(std::span<const unsigned char>(bytes).first(geometry_.lanes),geometry_.contestia);
        symbol_=0;++block_;
    }
    bool fill() {
        if(symbol_==geometry_.symbols) {
            if(block_==blocks_) {
                if(tail_done_)return false;
                tail_done_=true;
                for(unsigned i=0;i<geometry_.period;++i)output_[i]=static_cast<float>(overlap_[i]);
                position_=0;return true;
            }
            next_block();
        }
        const double omega=omega_[tones_[symbol_++]];
        const double start=phase_-omega*geometry_.period/2.;
        for(unsigned i=0;i<2*geometry_.period;++i)
            overlap_[i]+=shape_[i]*std::cos(start+omega*i);
        random_^=random_<<13;random_^=random_>>17;random_^=random_<<5;
        phase_=std::remainder(phase_+omega*geometry_.period+((random_&1U)?tau/4:-tau/4),tau);
        for(unsigned i=0;i<geometry_.period;++i) {
            output_[i]=static_cast<float>(overlap_[i]);
            overlap_[i]=overlap_[i+geometry_.period];overlap_[i+geometry_.period]=0;
        }
        position_=0;return true;
    }
public:
    OliviaTransmitter(Config config,std::string text,TextCallback sent):geometry_(config),sent_(std::move(sent)),
        symbol_(geometry_.symbols),position_(geometry_.period),overlap_(2*geometry_.period),
        omega_(geometry_.tones),shape_(2*geometry_.period),output_(geometry_.period) {
        for(unsigned char byte:text) {
            if(geometry_.contestia) {
                const auto code=contestia_code(byte);
                characters_.push_back({code,std::string(1,contestia_text(code))});
            } else {
                if(byte>=128)characters_.push_back({127,{}});
                characters_.push_back({static_cast<unsigned char>(byte&127U),std::string(1,static_cast<char>(byte))});
            }
        }
        blocks_=2*geometry_.idle+(characters_.size()+geometry_.lanes-1)/geometry_.lanes;
        for(unsigned tone=0;tone<geometry_.tones;++tone)omega_[tone]=tau*geometry_.frequency(config,tone)/sample_rate;
        for(unsigned i=0;i<shape_.size();++i)shape_[i]=.25*(1-std::cos(tau*i/shape_.size()));
    }
    std::size_t read(std::span<float> output) override {
        std::size_t n=0;
        while(n<output.size()) {
            if(position_==geometry_.period&&!fill())break;
            output[n++]=output_[position_++];++emitted_;
            if(!echoes_.empty()&&emitted_==echoes_.front().first) {
                if(sent_&&!echoes_.front().second.empty())sent_(echoes_.front().second);
                echoes_.pop_front();
            }
        }
        return n;
    }
};

class OliviaReceiver final:public WaveReceiver {
    struct Phase {
        olivia::SoftBlock bits{};
        std::array<double,64> energy{};
        std::size_t count=0;
    };
    struct Candidate {olivia::DecodedBlock decoded;std::size_t end=0;};
    Geometry geometry_;
    TextCallback received_;
    double squelch_;
    std::vector<float> samples_;
    std::vector<double> cosine_,sine_;
    std::array<Phase,4> phases_{};
    std::array<unsigned,64> binary_{};
    std::size_t total_=0,last_end_=0;
    std::optional<Candidate> candidate_,first_;
    Acquisition acquisition_;
    bool escape_=false,confirmed_=false;
    void emit(const Candidate& candidate) {
        for(unsigned lane=0;lane<geometry_.lanes;++lane) {
            auto byte=candidate.decoded.characters[lane];
            if(geometry_.contestia) {
                if(!byte)continue;
                byte=static_cast<unsigned char>(contestia_text(byte));
            } else if(escape_) {byte=static_cast<unsigned char>(byte+128);escape_=false;}
            else if(byte==127) {escape_=true;continue;}
            else if(byte<8)continue;
            const char character=static_cast<char>(byte);
            if(received_)received_(std::string_view(&character,1));
        }
    }
    void accept(const Candidate& candidate) {
        last_end_=candidate.end;
        if((acquisition_==Acquisition::discovery||geometry_.contestia)&&!confirmed_) {
            // Even a tuned 32-symbol Contestia search can match one block
            // of unrelated PSK. Count complete blocks, including idle.
            // One MFSK block may carry up to six correlated characters.
            // score() already enforces the lower edge of this timing gate.
            if(!first_||candidate.end>first_->end+geometry_.block_samples()+geometry_.period/2) {
                first_=candidate;
                return;
            }
            confirmed_=true;
            emit(*first_);first_.reset();
        }
        emit(candidate);
    }
    void score() {
        const auto step=geometry_.period/4,window=2*geometry_.period;
        auto& phase=phases_[(total_/step)%4];
        std::array<double,64> power{};
        std::array<float,512> ordered_samples{};
        const auto start=total_%window;
        std::copy(samples_.begin()+static_cast<std::ptrdiff_t>(start),samples_.end(),ordered_samples.begin());
        std::copy(samples_.begin(),samples_.begin()+static_cast<std::ptrdiff_t>(start),ordered_samples.begin()+static_cast<std::ptrdiff_t>(window-start));
        double energy=0;
        for(unsigned tone=0;tone<geometry_.tones;++tone) {
            double real=0,imaginary=0;
            const auto base=tone*window;
            for(unsigned i=0;i<window;++i) {
                const auto sample=ordered_samples[i];
                real+=sample*cosine_[base+i];imaginary+=sample*sine_[base+i];
            }
            power[tone]=real*real+imaginary*imaginary;energy+=power[tone];
        }
        const auto slot=phase.count++%geometry_.symbols;
        phase.energy[slot]=energy;
        phase.bits[slot].fill(0);
        for(unsigned tone=0;tone<geometry_.tones;++tone)
            for(unsigned lane=0;lane<geometry_.lanes;++lane)
                phase.bits[slot][lane]+=(binary_[tone]&(1u<<lane))?-power[tone]:power[tone];
        for(unsigned lane=0;lane<geometry_.lanes;++lane)phase.bits[slot][lane]/=energy+1e-30;
        const auto block=geometry_.block_samples();
        if(phase.count<geometry_.symbols||(last_end_&&total_<last_end_+block-geometry_.period/2))return;
        olivia::SoftBlock ordered{};
        double accumulated_energy=0;
        for(unsigned t=0;t<geometry_.symbols;++t) {
            ordered[t]=phase.bits[(phase.count+t)%geometry_.symbols];
            accumulated_energy+=phase.energy[(phase.count+t)%geometry_.symbols];
        }
        if(accumulated_energy<1e-8)return;
        const auto decoded=olivia::decode(ordered,geometry_.lanes,geometry_.contestia);
        // A lone observed tone gives peak confidence one but many tied rows.
        // Every character lane must also separate its best Walsh hypothesis.
        if(decoded.confidence<squelch_||decoded.separation<.15)return;
        // The shortest, two-lane Contestia code can match very small signed
        // energy differences in the sidelobes of distant PSK. Measure support
        // before the Walsh normalization, using only this candidate's tones.
        // A partial onset from a wider alphabet can correlate strongly when
        // only a few symbols have weight. Require half a block of effective
        // support in each lane while acquiring the shortest profile.
        if(geometry_.contestia&&geometry_.tones==4&&
           (decoded.mean_magnitude<.30||(!confirmed_&&decoded.support<.5)))return;
        if(!candidate_||decoded.confidence>candidate_->decoded.confidence)candidate_=Candidate{decoded,total_};
    }
public:
    OliviaReceiver(Config config,TextCallback received,Acquisition acquisition):geometry_(config),received_(std::move(received)),
        squelch_(config.squelch==0?.60:config.squelch==1?.72:.85),samples_(2*geometry_.period),
        cosine_(geometry_.tones*2*geometry_.period),sine_(cosine_.size()),acquisition_(acquisition) {
        for(unsigned tone=0;tone<geometry_.tones;++tone) {
            unsigned binary=tone;
            for(unsigned shift=1;shift<geometry_.lanes;shift*=2)binary^=binary>>shift;
            binary_[tone]=binary;
            const double omega=tau*geometry_.frequency(config,tone)/sample_rate;
            for(unsigned i=0;i<2*geometry_.period;++i) {
                const auto index=tone*2*geometry_.period+i;
                const double window=1-std::cos(tau*i/(2*geometry_.period));
                cosine_[index]=window*std::cos(omega*i);sine_[index]=window*std::sin(omega*i);
            }
        }
    }
    void push(std::span<const float> input) override {
        for(const float sample:input) {
            samples_[total_%samples_.size()]=std::isfinite(sample)?sample:0;++total_;
            if(total_<samples_.size()||total_%(geometry_.period/4))continue;
            score();
            if(candidate_&&total_>=candidate_->end+geometry_.period) {
                accept(*candidate_);candidate_.reset();
            }
            if(last_end_&&total_>last_end_+3*geometry_.block_samples()) {
                last_end_=0;escape_=false;confirmed_=false;first_.reset();
            }
        }
    }
};
}
std::uint64_t olivia_samples(Config config,std::string_view text) {
    const Geometry geometry(config);
    std::uint64_t characters=0;
    for(unsigned char byte:text) {
        if(geometry.contestia) {
            (void)contestia_code(byte);
            ++characters;
        } else {
            if(byte<8||byte==127)
                throw std::invalid_argument("Olivia reserves ASCII 0..7 and 127 for idle/control signaling");
            characters+=byte>=128?2:1;
        }
    }
    // Each shaped symbol advances one period and the overlap adds one
    // final period after the last idle block.
    const auto payload=(characters+geometry.lanes-1)/geometry.lanes;
    return (2*geometry.idle+payload)*geometry.block_samples()+geometry.period;
}
std::unique_ptr<WaveTransmitter> olivia_transmitter(Config config,std::string text,TextCallback sent) {
    return std::make_unique<OliviaTransmitter>(config,std::move(text),std::move(sent));
}
std::unique_ptr<WaveReceiver> olivia_receiver(Config config,TextCallback received,Acquisition acquisition) {
    return std::make_unique<OliviaReceiver>(config,std::move(received),acquisition);
}
}
