#include "datapump/legacy/modem.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <complex>
#include <deque>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace datapump::legacy::detail {
namespace {
constexpr double pi=std::numbers::pi;
using Complex=std::complex<double>;

// Wire constants, not a dictionary shared with any of the other modems.
// PSK31 specification: https://www.arrl.org/psk31-spec . The published page has
// transcription errors around Z and p; these entries and the 8-bit extension
// agree with the FLDigi PSK varicode wire table. No FLDigi implementation is used.
constexpr auto varicode=[] {
    std::array<unsigned,256> result{
        683,731,749,887,747,863,751,765,767,239,29,879,733,31,885,939,
        759,757,941,943,859,875,877,855,891,893,951,853,861,955,763,895,
        1,511,351,501,475,725,699,383,251,247,367,479,117,53,87,431,
        183,189,237,255,375,347,363,429,427,439,245,445,493,85,471,687,
        701,125,235,173,181,119,219,253,341,127,509,381,215,187,221,171,
        213,477,175,111,109,343,437,349,373,379,685,503,495,507,703,365,
        735,11,95,47,45,3,61,91,43,13,491,191,27,59,15,7,
        63,447,21,23,5,55,123,107,223,93,469,695,443,693,727,949
    };
    // The extension enumerates the remaining no-double-zero, odd binary words
    // in increasing numerical order, beginning at 1110111101 (byte 128).
    unsigned candidate=957;
    for(std::size_t i=128;i<result.size();++i) {
        for(;;candidate+=2) {
            bool valid=true;
            for(unsigned word=candidate;word>1;word>>=1)
                if((word&3u)==0)valid=false;
            if(valid)break;
        }
        result[i]=candidate;candidate+=2;
    }
    return result;
}();

std::size_t symbol_samples(Mode mode) {
    const double rate=psk_baud(mode);
    if(rate==0)throw std::invalid_argument("Legacy PSK requires a PSK modulation");
    return static_cast<std::size_t>(sample_rate/rate);
}

// ITU-R M.2034 / Martinez PSK31 K=5, rate-1/2 convolutional code.
// Both parity outputs select a differential quarter-turn, rather than two
// independently sent BPSK symbols. Zero input idles at phase reversal.
unsigned qpsk_rotation(unsigned word) {
    const auto a=std::popcount(word&0x17u)&1u,b=std::popcount(word&0x19u)&1u;
    return b?(a?1u:0u):(a?3u:2u);
}
Complex quarter_turn(unsigned rotation) {
    constexpr std::array<Complex,4> turns{Complex{1,0},Complex{0,1},Complex{-1,0},Complex{0,-1}};
    return turns[rotation];
}

class QpskViterbi {
public:
    void reset() {metrics_.fill(0);paths_.fill(0);symbols_=0;loss_=0;}
    bool push(Complex difference,bool& bit) {
        std::array<double,16> next;next.fill(std::numeric_limits<double>::infinity());
        std::array<std::uint64_t,16> paths{};
        for(unsigned state=0;state<16;++state)for(unsigned input=0;input<2;++input) {
            const unsigned word=(state<<1)|input,target=word&15;
            const auto score=metrics_[state]+1-(difference*std::conj(quarter_turn(qpsk_rotation(word)))).real();
            if(score<next[target]) {next[target]=score;paths[target]=(paths_[state]<<1)|input;}
        }
        const auto best=static_cast<unsigned>(std::min_element(next.begin(),next.end())-next.begin());
        const double cost=next[best];loss_+=.04*(cost-loss_);
        for(auto& value:next)value-=cost;
        metrics_=next;paths_=paths;
        if(++symbols_<traceback)return false;
        bit=((paths_[best]>>(traceback-1))&1u)!=0;return true;
    }
    double loss()const{return loss_;}
private:
    static constexpr unsigned traceback=32;
    std::array<double,16> metrics_{};
    std::array<std::uint64_t,16> paths_{};
    unsigned symbols_=0;
    double loss_=0;
};

class PskTransmitter final:public WaveTransmitter {
public:
    PskTransmitter(Config config,std::string text,TextCallback sent)
        :text_(std::move(text)),sent_(std::move(sent)),period_(symbol_samples(config.mode)),
        idle_symbols_(8192/period_),sample_(period_),qpsk_(is_qpsk(config.mode)),step_(2*pi*config.carrier_hz/sample_rate) {}
    std::size_t read(std::span<float> out) override {
        std::size_t written=0;
        while(written<out.size()) {
            if(sample_==period_) {
                if(character_finished_) {
                    if(sent_)sent_(std::string_view(text_).substr(character_,1));
                    ++character_;character_finished_=false;
                }
                if(!next_symbol())break;
                sample_=0;
            }
            Complex envelope=previous_+(target_-previous_)*(.5-.5*std::cos(pi*sample_/period_));
            // A raised-cosine edge prevents keying clicks at the start and end.
            if(symbol_==1)envelope*=.5-.5*std::cos(pi*sample_/period_);
            if(last_symbol_)envelope*=.5+.5*std::cos(pi*sample_/period_);
            out[written++]=static_cast<float>(.8*(envelope*Complex(std::cos(phase_),std::sin(phase_))).real());
            phase_+=step_;if(phase_>=2*pi)phase_-=2*pi;
            ++sample_;
            if(sample_==period_&&character_finished_) {
                if(sent_)sent_(std::string_view(text_).substr(character_,1));
                ++character_;character_finished_=false;
            }
        }
        return written;
    }
private:
    bool next_symbol() {
        bool bit=false;
        if(symbol_<idle_symbols_) {}
        else if(character_<text_.size()) {
            if(bit_position_==0) {
                word_=varicode[static_cast<unsigned char>(text_[character_])];
                code_length_=std::bit_width(word_);
            }
            bit=bit_position_<code_length_&&((word_>>(code_length_-1-bit_position_))&1u);
            if(++bit_position_==code_length_+2) {bit_position_=0;character_finished_=true;}
        } else {
            const auto tail=idle_symbols_+(qpsk_?16:0);
            if(trailer_==tail)return false;
            // Coded zeros drain the trellis and keep the last character's
            // delimiter observable through the Viterbi traceback delay.
            bit=!qpsk_;last_symbol_=++trailer_==tail;
        }
        previous_=target_;
        if(qpsk_) {code_state_=((code_state_<<1)|static_cast<unsigned>(bit))&31u;target_*=quarter_turn(qpsk_rotation(code_state_));}
        else if(!bit)target_=-target_;
        ++symbol_;
        return true;
    }
    std::string text_;TextCallback sent_;
    std::size_t period_,idle_symbols_,sample_,symbol_=0,character_=0,trailer_=0;
    unsigned word_=0,code_length_=0,bit_position_=0;
    bool qpsk_=false;unsigned code_state_=0;
    double step_,phase_=0;
    Complex previous_=1,target_=1;
    bool character_finished_=false,last_symbol_=false;
};

class PskReceiver final:public WaveReceiver {
public:
    PskReceiver(Config config,TextCallback callback)
        :squelch_(config.squelch),qpsk_(is_qpsk(config.mode)),callback_(std::move(callback)),period_(symbol_samples(config.mode)),
         decimation_(period_/16),window_(period_/2),step_(2*pi*config.carrier_hz/sample_rate) {}
    void push(std::span<const float> pcm) override {
        for(const auto sample:pcm) {
            // Half-symbol integrate-and-dump, evaluated at sixteen clock phases.
            // Differential decisions remove the unknown receive carrier phase.
            const auto finite=std::isfinite(sample)?static_cast<double>(sample):0.;
            const Complex mixed=finite*Complex(std::cos(phase_),-std::sin(phase_));
            phase_+=step_;if(phase_>=2*pi)phase_-=2*pi;
            sum_+=mixed-history_[position_];history_[position_]=mixed;
            position_=(position_+1)%window_;
            // Check frequency support before decimation. A remote carrier can
            // alias onto the symbol clock after the integrate-and-dump stage.
            if(!qpsk_) {
                const double nearby=(sum_*std::conj(full_previous_)).real();
                const double energy=.5*(std::norm(sum_)+std::norm(full_previous_));
                full_correlation_+=.002*(nearby-full_correlation_);
                full_energy_+=.002*(energy-full_energy_);
                full_previous_=sum_;
            }
            if(++samples_%decimation_==0)observe(sum_/static_cast<double>(window_));
        }
    }
private:
    struct ClockCandidate {
        Complex previous{};
        double power=0;
        unsigned reversals=0,coherent_symbols=0;
        std::uint32_t transitions=0;
    };
    unsigned squelch_=1;
    bool qpsk_=false;
    void observe(Complex value) {
        // Samples a sixteenth of a symbol apart should have positive
        // in-phase correlation within the BPSK passband. A distant tone
        // leaking through the rectangular window can reverse at the
        // symbol clock yet rotate rapidly between those decisions.
        correlation_+=.02*((value*std::conj(adjacent_)).real()-correlation_);
        adjacent_=value;
        const auto phase=static_cast<unsigned>(ticks_%16);
        auto& candidate=clocks_[phase];
        const double power=std::norm(value);
        const double old_power=std::norm(candidate.previous);
        const auto difference=value*std::conj(candidate.previous);
        const double scale=std::sqrt(power*old_power);
        const double confidence=scale>1e-18?difference.real()/scale:0;
        candidate.power+=.08*(power-candidate.power);
        clock_power_[phase]+=.02*(power-clock_power_[phase]);
        if(phase==0)measure_clock();
        candidate.reversals=(confidence<-.7&&power>1e-12)?std::min(32u,candidate.reversals+1):0;
        const double axis=scale>1e-18?std::max(std::abs(difference.real()),std::abs(difference.imag()))/scale:0;
        candidate.coherent_symbols=((qpsk_?axis:std::abs(confidence))>.9&&power>1e-12)?
            std::min(24u,candidate.coherent_symbols+1):0;
        candidate.transitions=((candidate.transitions<<1)|static_cast<unsigned>(confidence<0))&0xffffffu;
        candidate.previous=value;
        if(!locked_&&ticks_>=16*20) {
            unsigned best=0;
            double minimum=clocks_[0].power;
            for(unsigned i=1;i<16;++i) {
                if(clocks_[i].power>clocks_[best].power)best=i;
                minimum=std::min(minimum,clocks_[i].power);
            }
            // A radio receiver can join ongoing text after its idle preamble.
            // Require 24 strongly coherent differential decisions, both phase
            // changes and holds, and modulation with an observable symbol
            // clock. Fixed-size histories provide no source-text evidence.
            const auto changes=std::popcount(candidate.transitions);
            const bool ongoing=candidate.coherent_symbols>=24&&changes>=2&&changes<=22&&
                minimum<.9*candidate.power;
            if(phase==best&&supported_symbols_>=4&&(candidate.reversals>=16||ongoing)&&
               (qpsk_||(correlation_>0&&full_correlation_>.9*full_energy_))) {
                locked_=true;previous_=value;next_tick_=ticks_+16;weak_symbols_=0;steady_symbols_=0;
                word_=0;bits_=0;zero_=false;overlong_=false;
                character_sync_=candidate.reversals>=16;
                if(qpsk_) {for(auto& decoder:viterbi_)decoder.reset();for(auto& bits:qpsk_bits_)bits.clear();qpsk_selected_=-1;quarter_symbols_=0;}
            }
        } else if(locked_&&ticks_==next_tick_) {
            const double previous_power=std::norm(previous_);
            const double norm=std::sqrt(power*previous_power);
            const double decision=norm>1e-18?(value*std::conj(previous_)).real()/norm:0;
            const auto differential=norm>1e-18?value*std::conj(previous_)/norm:Complex{};
            const bool present=clock_supported_&&power>1e-12&&(qpsk_?std::max(std::abs(differential.real()),std::abs(differential.imag())):std::abs(decision))>(squelch_==0?.35:squelch_==1?.55:.8);
            previous_=value;next_tick_+=16;
            if(!present) {
                word_=0;bits_=0;zero_=false;overlong_=false;character_sync_=false;
                // Preserve the code's symbol calendar through an erasure.
                // A zero likelihood supplies no preferred phase or bit.
                if(qpsk_)decode_qpsk({});
                weak_symbols_+=2;
                if(weak_symbols_>=12)locked_=false;
            } else {
                if(weak_symbols_)--weak_symbols_;
                // For BPSK a steady carrier represents consecutive ones.
                // In QPSK a quarter-turn is also a valid data symbol, even
                // when pulse shaping gives it a small positive projection.
                const bool steady=qpsk_?decision>std::abs(differential.imag()):decision>0;
                steady_symbols_=steady?steady_symbols_+1:0;
                if(steady_symbols_>=24)locked_=false;
                else if(qpsk_)decode_qpsk(differential);
                else decode(decision>0);
            }
            // Very slow phase tracking follows ordinary sound-card clock error.
            // No timing updates during an unmodulated postamble.
            if(locked_&&++track_symbols_%16==0) {
                unsigned best=phase;
                double minimum=candidate.power;
                for(unsigned i=0;i<16;++i) {
                    if(clocks_[i].power>clocks_[best].power)best=i;
                    minimum=std::min(minimum,clocks_[i].power);
                }
                if(minimum<.75*clocks_[best].power) {
                    const int delta=(static_cast<int>(best)-static_cast<int>(phase)+24)%16-8;
                    if(delta>0)++next_tick_;else if(delta<0)--next_tick_;
                }
            }
        }
        ++ticks_;
    }
    void measure_clock() {
        static const auto roots=[] {
            std::array<Complex,16> values{};
            for(unsigned i=0;i<values.size();++i)values[i]=std::polar(1.,2*pi*i/values.size());
            return values;
        }();
        Complex fundamental{},second{},fourth{};double total=0;
        for(unsigned i=0;i<clock_power_.size();++i) {
            const double value=clock_power_[i];total+=value;
            fundamental+=value*roots[i];second+=value*roots[(2*i)%16];fourth+=value*roots[(4*i)%16];
        }
        const double strength=std::abs(fundamental);
        // Faster symbol clocks appear at harmonics of a slower trial clock.
        // A keyed carrier has no persistent symbol-rate envelope line.
        const bool distinct=strength>4*(std::abs(second)+std::abs(fourth));
        const bool acquisition=distinct&&strength>.04*total;
        // Sparse legal varicode has fewer reversals than the idle preamble.
        // Retain a lower floor after BPSK locks, keeping acquisition strict.
        clock_supported_=distinct&&strength>(locked_&&!qpsk_?.015:.04)*total;
        supported_symbols_=acquisition?std::min(4u,supported_symbols_+1):0;
    }
    void decode_qpsk(Complex difference) {
        if(std::abs(difference.imag())>.85)++quarter_symbols_;
        for(unsigned polarity=0;polarity<2;++polarity) {
            bool bit=false;
            if(viterbi_[polarity].push(polarity?std::conj(difference):difference,bit)) {
                auto& pending=qpsk_bits_[polarity];pending.push_back(bit);
                if(pending.size()>256)pending.pop_front();
            }
        }
        if(qpsk_selected_<0&&quarter_symbols_>=4&&qpsk_bits_[0].size()>=16) {
            const auto best=viterbi_[0].loss()<viterbi_[1].loss()?0:1;
            if(viterbi_[best].loss()<(squelch_==0?.2:squelch_==1?.12:.07)&&
               viterbi_[best].loss()+.04<viterbi_[1-best].loss())qpsk_selected_=best;
        }
        if(qpsk_selected_<0)return;
        auto& pending=qpsk_bits_[static_cast<unsigned>(qpsk_selected_)];
        if(!clock_supported_||viterbi_[static_cast<unsigned>(qpsk_selected_)].loss()>.3) {
            character_sync_=false;word_=0;bits_=0;zero_=false;
        } else for(const bool bit:pending)decode(bit);
        for(auto& bits:qpsk_bits_)bits.clear();
    }
    void decode(bool bit) {
        if(!character_sync_) {
            // A joined stream may begin halfway through a valid codeword. Its
            // suffix is not a character: wait for an observed 00 delimiter.
            if(!bit&&zero_) {character_sync_=true;zero_=false;}
            else zero_=!bit;
            return;
        }
        if(!bit&&zero_) {
            // The pending zero belongs to the delimiter, never to the code.
            if(bits_&&!overlong_) {
                const auto found=std::find(varicode.begin(),varicode.end(),word_);
                if(found!=varicode.end()) {
                    const char character=static_cast<char>(found-varicode.begin());
                    if(callback_)callback_(std::string_view(&character,1));
                }
            }
            word_=0;bits_=0;overlong_=false;zero_=false;
        } else if(bit) {
            if(zero_&&bits_) {word_<<=1;++bits_;}
            zero_=false;
            if(bits_<12) {word_=(word_<<1)|1u;++bits_;}
            else overlong_=true;
        } else zero_=true;
    }
    TextCallback callback_;
    std::size_t period_,decimation_,window_,position_=0;
    std::array<Complex,128> history_{};
    std::array<ClockCandidate,16> clocks_{};
    std::array<double,16> clock_power_{};
    bool clock_supported_=false;
    unsigned supported_symbols_=0;
    Complex sum_{},previous_{},adjacent_{},full_previous_{};
    double correlation_=0,full_correlation_=0,full_energy_=0;
    double step_,phase_=0;
    std::uint64_t samples_=0,ticks_=0,next_tick_=0;
    unsigned weak_symbols_=0,steady_symbols_=0,track_symbols_=0,word_=0,bits_=0;
    bool locked_=false,zero_=false,overlong_=false,character_sync_=false;
    std::array<QpskViterbi,2> viterbi_{};
    std::array<std::deque<bool>,2> qpsk_bits_{};
    int qpsk_selected_=-1;
    unsigned quarter_symbols_=0;
};
}

std::uint64_t psk_samples(Config config,std::string_view text) {
    const auto period=symbol_samples(config.mode);
    std::uint64_t symbols=is_qpsk(config.mode)?16:0;
    for(const unsigned char byte:text)symbols+=std::bit_width(varicode[byte])+2;
    return 16384+symbols*period;
}

std::unique_ptr<WaveTransmitter> psk_transmitter(Config config,std::string text,TextCallback sent) {
    return std::make_unique<PskTransmitter>(config,std::move(text),std::move(sent));
}
std::unique_ptr<WaveReceiver> psk_receiver(Config config,TextCallback received) {
    return std::make_unique<PskReceiver>(config,std::move(received));
}
}
