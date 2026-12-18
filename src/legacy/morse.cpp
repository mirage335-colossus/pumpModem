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
        for(std::size_t i=0;i<text_.size();++i)if(!space(text_[i])) {
            if(!code(text_[i]))throw std::invalid_argument("Unsupported character in Morse text");
            last_letter_=i;
        }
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
            // The local application needs an observable transmission gap.
            // Keep ordinary word spacing inside the draft at seven dots.
            length_=index_==last_letter_?std::max(14*dot_samples,sample_rate*12/10):(word_end?7:3)*dot_samples;
            covered_space_=index_+1<text_.size()&&space(text_[index_+1]);
            element_=0;gap_=false;finish_=true;
        }
    }
    std::string text_;TextCallback sent_;
    std::size_t index_=0,element_=0,last_letter_=std::string::npos;
    unsigned position_=0,length_=0;
    double phase_=0,step_;
    bool mark_=false,gap_=false,finish_=false,covered_space_=false;
};

// Mark and gap measurements share their edges. A ringing audio path can
// lengthen marks and shorten the following gaps by the same fixed amount.
// Fit that offset with the dot clock, before committing the startup text.
class Timing {
public:
    void observe(bool present,std::uint64_t tick) {
        tick_=tick;
        if(present==mark_)pending_=0;
        else {
            if(!pending_)pending_at_=tick;
            if(++pending_>=2) {
                pending_=0;
                if(active_)transition(present,pending_at_);
                else if(count_<edges_.size()) {
                    edges_[count_++]={present,pending_at_};
                    if(count_==12)fit();
                }
                mark_=present;
            }
        }
        if(!ready_&&!mark_&&count_&&tick-edges_[count_-1].at>80)fit();
        if(active_)advance(tick);
    }
    bool ready()const{return ready_;}
    double score()const{
        // Prefer the nominal 20 WPM clock when two envelope thresholds
        // explain different, equally regular rhythms. This prior selects
        // between detectors. It never replaces measured mark/gap timing.
        return score_+.07*std::pow(std::log(unit_/12.),2);
    }
    void refit(){fit(true);}
    std::uint64_t ready_at()const{return ready_at_;}
    bool full()const{return count_==edges_.size();}
    bool long_pause()const {
        return active_&&!mark_&&!pending_&&have_mark_&&
            static_cast<double>(tick_-edge_)>=std::max(12*unit_-bias_,200.);
    }
    void activate(TextCallback callback) {
        callback_=std::move(callback);active_=true;
        const bool current=mark_;mark_=false;
        for(unsigned i=0;i<count_;++i) {
            const auto e=edges_[i];
            if(e.on&&i)advance(e.at);
            transition(e.on,e.at);mark_=e.on;
        }
        count_=0;mark_=current;advance(tick_);
    }
private:
    struct Edge {bool on;std::uint64_t at;};
    void fit(bool force=false) {
        if(ready_&&!force)return;
        double best=std::numeric_limits<double>::infinity();
        for(unsigned tenth=40;tenth<=400;++tenth) {
            const double u=tenth/10.;
            const int extent=static_cast<int>(1.7*u);
            // Filtering can shorten a mark by up to 10 ms in this model.
            // Positive ringing can extend it by up to 85% of one dot.
            for(int bi=-4;bi<=extent;++bi) {
                const double bias=bi*.5;
                double cost=.005*std::pow(std::log(u/12.),2)+.002*std::pow(bias/u,2);
                for(unsigned i=1;i<count_;++i) {
                    const double duration=static_cast<double>(edges_[i].at-edges_[i-1].at);
                    const bool mark=edges_[i-1].on;
                    double error=std::numeric_limits<double>::infinity();
                    for(double multiple:{1.,3.,7.}) {
                        if(mark&&multiple==7.)continue;
                        const double expected=multiple*u+(mark?bias:-bias);
                        error=std::min(error,std::abs(duration-expected)/expected);
                    }
                    cost+=error*error;
                }
                if(count_&&!edges_[count_-1].on) {
                    // A censored startup gap is a lower bound, never an
                    // observed character/word duration. This breaks some
                    // slow-dot versus fast-dash ambiguities before replay.
                    const double elapsed=static_cast<double>(tick_-edges_[count_-1].at);
                    const double longest=7*u-bias;
                    if(elapsed>longest)cost+=std::pow(elapsed/longest-1,2);
                }
                if(cost<best){best=cost;unit_=u;bias_=bias;}
            }
        }
        score_=best/std::max(1u,count_-1);ready_=true;ready_at_=tick_;
    }
    void advance(std::uint64_t at) {
        if(!mark_&&!pending_&&have_mark_) {
            const auto gap=static_cast<double>(at-edge_);
            if(gap>=2*unit_-bias_&&!emitted_){emit_letter();emitted_=true;}
        }
    }
    void transition(bool on,std::uint64_t at) {
        if(on) {
            if(have_mark_) {
                const auto gap=static_cast<double>(at-edge_);
                if(!emitted_&&gap>=2*unit_-bias_){emit_letter();emitted_=true;}
                if(gap>=5*unit_-bias_&&emitted_&&have_letter_&&callback_) {
                    // CW has no message-length header. An observed pause
                    // longer than ordinary word spacing starts a new row.
                    // Publish it when another mark arrives, so the final
                    // word does not acquire a speculative trailing newline.
                    callback_(gap>=std::max(12*unit_-bias_,200.)?"\n":" ");
                }
            }
            edge_=at;emitted_=false;
        } else {
            if(!edge_||at<=edge_){edge_=at;return;}
            const double duration=static_cast<double>(at-edge_)-bias_;
            if(at-edge_<3||duration<std::max(3.,.25*unit_)||duration>5.5*unit_)sequence_.clear();
            else {
                const bool dash=duration>std::sqrt(3.)*unit_;
                const double estimate=duration/(dash?3.:1.);
                unit_=std::clamp(.8*unit_+.2*estimate,std::max(4.,bias_/.85),40.);
                if(sequence_.size()<8)sequence_+=dash?'-':'.';else sequence_="?";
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
    TextCallback callback_;
    std::array<Edge,128> edges_{};
    unsigned count_=0,pending_=0;
    std::uint64_t tick_=0,pending_at_=0,edge_=0,ready_at_=0;
    double unit_=12,bias_=0,score_=0;
    std::string sequence_;
    bool mark_=false,have_mark_=false,emitted_=false,have_letter_=false,ready_=false,active_=false;
};

// Reuse overlapping 10 ms carrier measurements for edge timing and
// interference rejection. A stronger gate rejects room tails while the
// lower gate preserves marks weakened by phase cancellation.
class MorseReceiver final:public WaveReceiver {
    static constexpr unsigned frame=80,hop=40;
    using Complex=std::complex<double>;
    // Center, adjacent carriers, six noise references, ordinary edge bands.
    static constexpr std::array offsets{0.,-100.,100.,-250.,250.,-350.,350.,-450.,450.,-150.,150.};
    struct Bin {
        std::array<Complex,frame> kernel{};
        Complex advance{},older{},previous{};
    };
public:
    MorseReceiver(Config c,TextCallback callback):callback_(std::move(callback)),squelch_(c.squelch) {
        for(std::size_t b=0;b<bins_.size();++b) {
            const double omega=2*pi*(c.carrier_hz+offsets[b])/sample_rate;
            bins_[b].advance=std::polar(1.,omega*hop);
            for(unsigned i=0;i<frame;++i) {
                const double w=.5-.5*std::cos(2*pi*i/(frame-1));
                bins_[b].kernel[i]=w*std::polar(1.,-omega*i)/static_cast<double>(frame);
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
        std::array<double,9> narrow{};
        const auto edge_signal=std::norm(bins_[0].previous);
        const auto edge_noise=.5*(std::norm(bins_[9].previous)+std::norm(bins_[10].previous));
        for(std::size_t b=0;b<bins_.size();++b) {
            auto& bin=bins_[b];
            Complex z{};
            for(unsigned i=0;i<frame;++i)z+=static_cast<double>(samples_[(cursor_+i)%frame])*bin.kernel[i];
            // Rotate the two adjoining observations to the middle timestamp.
            // The 1:2:1 weights put a double zero at +/-100 Hz. Take power
            // only after summation, or a neighboring carrier cannot cancel.
            if(b<narrow.size())
                narrow[b]=std::norm((bin.older*bin.advance+2.*bin.previous+z*std::conj(bin.advance))*.25);
            bin.older=bin.previous;bin.previous=z;
        }
        if(count_<frame+2*hop)return;
        const double center=narrow[0];
        const double neighbor=std::max(narrow[1],narrow[2]),opposite=std::min(narrow[1],narrow[2]);
        // Middle two of six exponential powers have mean sum 94/60
        // times the noise mean. Add 50% margin for correlated observations.
        std::sort(narrow.begin()+3,narrow.end());
        const double background=(narrow[5]+narrow[6])*(90./94.);
        noise_estimate_=tick_?.9*noise_estimate_+.1*background:background;
        neighbor_peak_=std::max(neighbor,.7*neighbor_peak_);
        if(neighbor>std::max({1e-9,10*background,.1*center,8*opposite}))selective_=100;
        double signal=edge_signal,noise=edge_noise;
        if(selective_) {
            // Hold through short gaps in the other station. Before acquiring
            // our own timing, reject residual energy from its keying edges.
            --selective_;signal=center;
            noise=std::max({background,noise_estimate_,(selected_<0?.025:.012)*neighbor_peak_});
        }
        peak_=std::max(signal,peak_*.995);
        const double ratio=squelch_==0?2.5:squelch_==1?4.:7.;
        // Confirm the carrier before accepting short-window edge evidence.
        // A 1.2 s hold spans ordinary slow word spaces and room cancellations.
        if(center>2*ratio*noise_estimate_)carrier_hold_=240;
        const bool coherent=carrier_hold_&&signal>1e-9&&signal>ratio*noise;
        if(carrier_hold_)--carrier_hold_;
        ++tick_;
        const bool high=coherent&&signal>peak_*.30,low=coherent&&signal>peak_*.03;
        if(low)last_tone_=tick_;
        if(selected_<0) {
            timing_[0].observe(high,tick_);timing_[1].observe(low,tick_);
            if(timing_[0].ready()&&timing_[1].ready())select();
            else for(unsigned i=0;i<2;++i)
                if(timing_[i].ready()&&(timing_[i].full()||tick_-timing_[i].ready_at()>800)){selected_=static_cast<int>(i);break;}
            if(selected_>=0)timing_[static_cast<unsigned>(selected_)].activate([this](std::string_view text){emit(text);});
        } else timing_[static_cast<unsigned>(selected_)].observe(selected_?low:high,tick_);
        if((selected_>=0&&timing_[static_cast<unsigned>(selected_)].long_pause())||
           (last_tone_&&tick_-last_tone_>2000)) {
            timing_={};selected_=-1;last_tone_=0;separator_after_reset_=have_text_;
        }
    }
    void select() {
        timing_[0].refit();timing_[1].refit();
        // Prefer the higher gate when both explanations fit essentially
        // equally well. It avoids stretching gaps with reverberant energy.
        selected_=timing_[1].score()+.00005<timing_[0].score()?1:0;
    }
    void emit(std::string_view text) {
        if(text.empty())return;
        if(separator_after_reset_) {
            if(callback_)callback_("\n");
            separator_after_reset_=false;
        }
        if(callback_)callback_(text);
        have_text_=true;
    }
    TextCallback callback_;unsigned squelch_;
    std::array<float,frame> samples_{};
    std::array<Bin,offsets.size()> bins_{};
    std::array<Timing,2> timing_{};
    unsigned cursor_=0;
    std::uint64_t count_=0,tick_=0,last_tone_=0;
    double peak_=0,noise_estimate_=0,neighbor_peak_=0;
    unsigned selective_=0,carrier_hold_=0;
    int selected_=-1;
    bool have_text_=false,separator_after_reset_=false;
};
}
char morse_letter(std::string_view marks) {return letter(marks);}
std::uint64_t morse_samples(Config,std::string_view text) {
    // Mirror MorseTransmitter::next(), including the final transmission
    // pause and the first whitespace byte already covered by a word gap.
    std::size_t last_letter=std::string_view::npos;
    for(std::size_t i=0;i<text.size();++i)if(!space(text[i])) {
        if(!code(text[i]))throw std::invalid_argument("Unsupported character in Morse text");
        last_letter=i;
    }
    std::uint64_t count=0;
    bool covered_space=false;
    for(std::size_t i=0;i<text.size();++i) {
        if(space(text[i])) {
            if(!covered_space)count+=7*dot_samples;
            covered_space=false;
            continue;
        }
        const std::string_view word=code(text[i]);
        for(char element:word)count+=(element=='-'?3:1)*dot_samples;
        count+=(word.size()-1)*dot_samples;
        const bool next_space=i+1<text.size()&&space(text[i+1]);
        const bool word_end=i+1==text.size()||next_space;
        count+=i==last_letter?std::max(14*dot_samples,sample_rate*12/10):
            (word_end?7:3)*dot_samples;
        covered_space=next_space;
    }
    return count;
}
std::unique_ptr<WaveTransmitter> morse_transmitter(Config c,std::string text,TextCallback callback) {
    return std::make_unique<MorseTransmitter>(c,std::move(text),std::move(callback));
}
std::unique_ptr<WaveReceiver> morse_receiver(Config c,TextCallback callback) {
    return std::make_unique<MorseReceiver>(c,std::move(callback));
}
}
