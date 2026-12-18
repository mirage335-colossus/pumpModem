#include "datapump/legacy/modem.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <string>
#include <utility>

namespace datapump::legacy::detail {
namespace {
// ITU-R M.1677-1, Annex 1. Procedure signals are intentionally not
// interpreted as letters. The wire alphabet is case insensitive.
struct Letter { char text; const char* code; };
constexpr Letter alphabet[] = {
    {'A',".-"}, {'B',"-..."}, {'C',"-.-."}, {'D',"-.."}, {'E',"."},
    {'F',"..-."}, {'G',"--."}, {'H',"...."}, {'I',".."}, {'J',".---"},
    {'K',"-.-"}, {'L',".-.."}, {'M',"--"}, {'N',"-."}, {'O',"---"},
    {'P',".--."}, {'Q',"--.-"}, {'R',".-."}, {'S',"..."}, {'T',"-"},
    {'U',"..-"}, {'V',"...-"}, {'W',".--"}, {'X',"-..-"}, {'Y',"-.--"},
    {'Z',"--.."}, {'0',"-----"}, {'1',".----"}, {'2',"..---"}, {'3',"...--"},
    {'4',"....-"}, {'5',"....."}, {'6',"-...."}, {'7',"--..."}, {'8',"---.."},
    {'9',"----."}, {'.',".-.-.-"}, {',',"--..--"}, {'?',"..--.."},
    {'\'',".----."}, {'!',"-.-.--"}, {'/',"-..-."}, {'(',"-.--."},
    {')',"-.--.-"}, {'&',".-..."}, {':',"---..."}, {';',"-.-.-."},
    {'=',"-...-"}, {'+',".-.-."}, {'-',"-....-"}, {'_',"..--.-"},
    {'"',".-..-."}, {'$',"...-..-"}, {'@',".--.-."}
};
char upper(char c) { return c>='a'&&c<='z'?static_cast<char>(c-'a'+'A'):c; }
const char* code(char c) {
    for(const auto& entry:alphabet)if(entry.text==upper(c))return entry.code;
    return nullptr;
}
char letter(std::string_view value) {
    for(const auto& entry:alphabet)if(value==entry.code)return entry.text;
    return '?'; // An unresolved sequence is visibly uncertain.
}
bool space(char c) {return c==' '||c=='\n'||c=='\r'||c=='\t';}
constexpr double pi=std::numbers::pi;
// PARIS standard word, 20 WPM, 60 ms per dot.
constexpr unsigned dot_samples=sample_rate*60/1000;

class MorseTransmitter final:public WaveTransmitter {
public:
    MorseTransmitter(Config c,std::string text,TextCallback sent)
        :text_(std::move(text)),sent_(std::move(sent)),step_(2*pi*c.carrier_hz/sample_rate) {
        for(char ch:text_)if(!space(ch)&&!code(ch))
            throw std::invalid_argument("Unsupported character in Morse text");
    }
    std::size_t read(std::span<float> out) override {
        std::size_t n=0;
        while(n<out.size()) {
            if(position_==length_) {
                if(finish_) {
                    if(sent_)sent_(std::string_view(text_).substr(index_,1));
                    ++index_;finish_=false;
                }
                if(index_==text_.size())break;
                next();
                if(!length_)continue;
            }
            const double envelope=mark_?
                std::min(1.,std::min(.5-.5*std::cos(pi*std::min(1.,position_/40.)),
                                    .5-.5*std::cos(pi*std::min(1.,(length_-1-position_)/40.)))):0.;
            out[n++]=static_cast<float>(.8*envelope*std::sin(phase_));
            phase_+=step_;if(phase_>=2*pi)phase_-=2*pi;
            ++position_;
        }
        return n;
    }
private:
    void next() {
        position_=0;
        if(space(text_[index_])) {
            // A space following a letter has already been included in its
            // seven-dot word gap. Other whitespace is a seven-dot pause.
            if(covered_space_) {covered_space_=false;length_=0;mark_=false;finish_=true;return;}
            length_=7*dot_samples;mark_=false;finish_=true;return;
        }
        const std::string_view word=code(text_[index_]);
        if(element_<word.size()) {
            if(gap_) {mark_=false;length_=dot_samples;gap_=false;}
            else {mark_=true;length_=(word[element_++]=='-'?3:1)*dot_samples;gap_=element_<word.size();}
        } else {
            mark_=false;
            const bool word_end=index_+1==text_.size()||space(text_[index_+1]);
            length_=(word_end?7:3)*dot_samples;
            covered_space_=index_+1<text_.size()&&space(text_[index_+1]);
            element_=0;gap_=false;finish_=true;
        }
    }
    std::string text_;TextCallback sent_;
    std::size_t index_=0,element_=0;
    unsigned position_=0,length_=0;
    double phase_=0,step_;
    bool mark_=false,gap_=false,finish_=false,covered_space_=false;
};

// Ten-millisecond coherent measurements, stepped by five milliseconds.
// Neighboring bins estimate noise and reject broadband energy. Their samples
// overlap, so observations are used as envelope estimates, not independent
// likelihoods. No language model fills in missing marks.
class MorseReceiver final:public WaveReceiver {
    static constexpr unsigned frame=80,hop=40;
    using Complex=std::complex<double>;
public:
    MorseReceiver(Config c,TextCallback callback):callback_(std::move(callback)),squelch_(c.squelch) {
        for(unsigned i=0;i<frame;++i) {
            const double w=.5-.5*std::cos(2*pi*i/(frame-1));
            for(unsigned b=0;b<3;++b) {
                const double hz=c.carrier_hz+(static_cast<int>(b)-1)*150.;
                kernels_[b][i]=w*std::polar(1.,-2*pi*hz*i/sample_rate);
            }
        }
    }
    void push(std::span<const float> pcm) override {
        for(float sample:pcm) {
            samples_[cursor_]=std::isfinite(sample)?sample:0;
            cursor_=(cursor_+1)%frame;
            if(++count_%hop==0&&count_>=frame)observe();
        }
    }
private:
    void observe() {
        double power[3]{};
        for(unsigned b=0;b<3;++b) {
            Complex z{};
            for(unsigned i=0;i<frame;++i)z+=static_cast<double>(samples_[(cursor_+i)%frame])*kernels_[b][i];
            power[b]=std::norm(z)/(frame*frame);
        }
        const double signal=power[1],noise=(power[0]+power[2])*.5;
        peak_=std::max(signal,peak_*.995);
        const double ratio=squelch_==0?2.5:squelch_==1?4.:7.;
        const bool present=signal>1e-9&&signal>ratio*noise&&signal>peak_*.09;
        ++tick_;
        if(present==mark_) {pending_=0;}
        else {
            if(!pending_)pending_at_=tick_;
            if(++pending_>=2) {
                pending_=0;
                if(calibrated_)transition(present,pending_at_);
                else {
                    startup_[startup_count_++]={present,pending_at_};
                    if(startup_count_==startup_.size())calibrate();
                }
                mark_=present;
            }
        }
        if(!calibrated_) {
            // A single short word may be followed by a long pause. Resolve
            // the available evidence after a bounded delay in that case.
            if(!mark_&&startup_count_&&tick_-startup_[startup_count_-1].at>80)
                calibrate();
            else return;
        }
        advance(tick_);
    }
    void advance(std::uint64_t at) {
        if(!mark_&&!pending_&&have_mark_) {
            const auto gap=at-edge_;
            if(gap>=2.0*unit_&&!emitted_) {emit_letter();emitted_=true;}
            if(gap>2000) {
                have_mark_=false;sequence_.clear();
                calibrated_=false;startup_count_=0;
            }
        }
    }
    struct Edge {bool on;std::uint64_t at;};
    void calibrate() {
        // Compare plausible dot clocks using completed marks and gaps.
        // The unfinished final gap supplies no exact duration.
        double best=std::numeric_limits<double>::infinity(),chosen=12.;
        for(unsigned tenth=40;tenth<=400;++tenth) {
            const double u=tenth/10.;
            double score=.005*std::pow(std::log(u/12.),2);
            for(unsigned i=1;i<startup_count_;++i) {
                const double duration=static_cast<double>(startup_[i].at-startup_[i-1].at);
                if(duration<=0)continue;
                const bool mark=startup_[i-1].on;
                double error=std::numeric_limits<double>::infinity();
                for(double multiple:{1.,3.,7.}) {
                    if(mark&&multiple==7.)continue;
                    error=std::min(error,std::abs(std::log(duration/(u*multiple))));
                }
                score+=error*error;
            }
            if(startup_count_&&!startup_[startup_count_-1].on) {
                // A still-open gap is a lower bound. Very long pauses may
                // exceed a word gap, so use this only during acquisition.
                const double elapsed=static_cast<double>(tick_-startup_[startup_count_-1].at);
                if(elapsed>7.*u)score+=std::pow(std::log(elapsed/(7.*u)),2);
            }
            if(score<best) {best=score;chosen=u;}
        }
        unit_=chosen;calibrated_=true;
        for(unsigned i=0;i<startup_count_;++i) {
            const auto e=startup_[i];
            if(e.on&&i)advance(e.at);
            transition(e.on,e.at);
            mark_=e.on;
        }
        startup_count_=0;
    }
    void transition(bool on,std::uint64_t at) {
        if(on) {
            if(have_mark_) {
                const auto gap=at-edge_;
                if(!emitted_) {
                    if(gap>=2.0*unit_) {emit_letter();emitted_=true;}
                }
                if(gap>=5.*unit_&&emitted_&&have_letter_&&callback_)callback_(" ");
            }
            edge_=at;emitted_=false;
        } else {
            if(!edge_||at<=edge_) {edge_=at;return;}
            const double duration=static_cast<double>(at-edge_);
            if(duration<std::max(3.,.25*unit_)||duration>5.5*unit_) {
                sequence_.clear();
            } else {
                const bool dash=duration>std::sqrt(3.)*unit_;
                const double estimate=duration/(dash?3.:1.);
                // Bounded adaptation handles steady keying while limiting
                // single damaged elements' influence on the clock.
                unit_=std::clamp(.50*unit_+.50*estimate,4.,40.);
                if(sequence_.size()<8)sequence_+=dash?'-':'.';
                else sequence_="?";
            }
            edge_=at;have_mark_=true;
        }
    }
    void emit_letter() {
        if(sequence_.empty())return;
        const char ch=letter(sequence_);
        if(callback_)callback_(std::string_view(&ch,1));
        sequence_.clear();have_letter_=true;
    }
    TextCallback callback_;unsigned squelch_;
    std::array<float,frame> samples_{};
    std::array<std::array<Complex,frame>,3> kernels_{};
    std::array<Edge,8> startup_{};
    unsigned startup_count_=0;
    unsigned cursor_=0,pending_=0;
    std::uint64_t count_=0,tick_=0,edge_=0,pending_at_=0;
    double unit_=12.,peak_=0; // 60 ms / 5 ms
    std::string sequence_;
    bool mark_=false,have_mark_=false,emitted_=false,have_letter_=false,calibrated_=false;
};
}
std::unique_ptr<WaveTransmitter> morse_transmitter(Config c,std::string text,TextCallback callback) {
    return std::make_unique<MorseTransmitter>(c,std::move(text),std::move(callback));
}
std::unique_ptr<WaveReceiver> morse_receiver(Config c,TextCallback callback) {
    return std::make_unique<MorseReceiver>(c,std::move(callback));
}
}
