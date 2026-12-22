#include "datapump/legacy/modem.hpp"
#include "morse_timing.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <limits>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

namespace datapump::legacy::detail {
namespace {
// ITU-R M.1677-1, Annex 1. The wire alphabet is case insensitive.
// The joined distress signal is handled separately from single letters.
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
    // A tick is 5 ms. Below 5 WPM a coarser grid keeps the long-mark
    // search bounded. The same limits apply to Auto straight-key events.
    static constexpr double max_unit=120; // 600 ms per dot at 2 WPM
    void observe(bool present,std::uint64_t tick,bool fading) {
        fading_=fading;
        tick_=tick;
        if(present==mark_)pending_=0;
        else {
            if(!pending_)pending_at_=tick;
            // Use the *remaining* one-unit gap after ringing. A fade can
            // split a dash, but an equally short dip may be a real gap
            // on a fast or delayed path. Preserve the first edge timestamp.
            double hold=2;
            if(active_&&fading_) {
                hold=std::clamp((mark_?.5:.3)*(unit_-bias_),2.,12.);
                // Below half a corrected dot the fragment cannot yet
                // support a mark. Allow its continuation through a fade.
                if(mark_&&pending_at_-edge_<bias_+.5*unit_)hold=std::max(hold,unit_);
            }
            if(++pending_>=hold) {
                pending_=0;
                edge(present,pending_at_);
            }
        }
        poll(tick);
    }
    // Key events already have definite edges, without acoustic delay or
    // the two-frame debounce used by the audio detector.
    void contact(bool down,std::uint64_t tick) {
        direct_=true;
        if(mark_!=down)edge(down,tick);
    }
    void poll(std::uint64_t tick) {
        tick_=tick;
        if(active_) {advance(tick);return;}
        if(ready_||mark_||pending_||!count_)return;
        const auto quiet=tick-edges_[count_-1].at;
        if(quiet>=80&&fitted_!=count_)fit();
        // A dot and a dash three times faster are identical in isolation.
        // Allow another mark to arrive even across a slow word space.
        // Do not count this open-ended silence as a seven-unit observation.
        // A pair of unlike marks can already fix the dot clock, but
        // cannot establish whether an unusually long gap is repeated.
        // Two nearly equal marks and their gap may be dots within a
        // letter or dashes at triple speed. A jittery seven-dot word
        // pause can outlast the ordinary wait. Give the next onset a
        // chance to disambiguate, within the same 4.35 s ceiling.
        const bool fast_dashes=!supported_&&longest_-bias_>2*unit_;
        const bool echo_pair=count_==4&&group_wait_&&bias_>0&&longest_-bias_<2*unit_;
        const bool ambiguous=!mixed_&&count_>=4&&(fast_dashes||echo_pair);
        const double wait=ambiguous?std::min(7.25*max_unit,9.*longest_):
            group_wait_?group_wait_:7.25*std::min(max_unit,longest_);
        if(!ready_&&quiet>=std::max(80.,wait)) {
            ready_=true;ready_at_=tick_;
        }
    }
    // Only a local change of input method supplies an explicit boundary.
    void finish_character(TextCallback output) {
        if(mark_)return;
        if(!active_&&count_) {fit(true);activate(std::move(output));}
        if(active_&&!emitted_)emit_letter();
    }
    const std::string& marks() const {return sequence_;}
    double wpm() const {return active_&&learned_?240./unit_:0;}
    bool supported() const {return supported_;}
    double residual() const {return score_;}
    bool fast_clock() const {return unit_<8;}
    bool repeated() const {return count_>=6;}
    bool mixed_rhythm() const {return ready_&&supported_&&mixed_&&repeated();}
    bool pending_rhythm() const {return !ready_&&fitted_>=6&&score_<.025;}
    bool smeared() const {return bias_>.70*unit_;}
    bool isolated_group() const {return group_wait_>0;}
    bool long_marks() const {return longest_>=24;}
    std::uint64_t mark_end() const {return emitting_at_;}
    bool ready()const{return ready_;}
    double score()const{
        // Prefer the nominal 20 WPM clock when two envelope thresholds
        // explain different, equally regular rhythms. This prior selects
        // between detectors. It never replaces measured mark/gap timing.
        return score_+.07*std::pow(std::log(unit_/12.),2);
    }
    bool agrees_with(const Timing& other) const {
        if(count_!=other.count_)return false;
        for(unsigned i=0;i<count_;++i) {
            const auto a=edges_[i].at,b=other.edges_[i].at;
            if(std::max(a,b)-std::min(a,b)>2)return false;
        }
        return true;
    }
    void refit(bool agree) {if(!agree||fitted_!=count_)fit(true,agree);}
    std::uint64_t ready_at()const{return ready_at_;}
    bool full()const{return count_==edges_.size();}
    std::uint64_t first_onset()const {return edges_[0].at;}
    std::uint64_t message_deadline()const {
        return edge_+static_cast<std::uint64_t>(std::ceil(pause()));
    }
    bool observed_word_gap()const {
        // A terminal beacon ID can be followed by silence indefinitely.
        // Report the physical gap without synthesizing a text separator.
        return active_&&!mark_&&!pending_&&emitting_at_==edge_&&
            word_boundary((static_cast<double>(tick_-edge_)+bias_)/unit_);
    }
    bool long_pause()const {
        // Only a supported mixed clock may reacquire after 750 ms.
        // A shorter hold let adjacent stations seize the clock during
        // interruptions. Keep the one-second message boundary independent.
        const double minimum=supported_&&mixed_?150.:200.;
        return active_&&!mark_&&!pending_&&have_mark_&&
            static_cast<double>(tick_-edge_)>=pause(minimum);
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
    void edge(bool present,std::uint64_t at) {
        if(active_)transition(present,at);
        else if(count_<edges_.size()) {
            // A beacon may hold an unkeyed tone for several seconds
            // before sending its ID. Do not fit it as a very long dash.
            if(!present&&count_==1&&at-edges_[0].at>4*max_unit) {
                count_=0;mark_=false;return;
            }
            if(!present&&count_)longest_=std::max(longest_,double(at-edges_[count_-1].at));
            edges_[count_++]={present,at};
            // Reconsider an ambiguous prefix at bounded intervals, rather
            // than running the fit at the audio hop rate.
            if(!present&&!ready_&&count_>=12&&count_%6==0)fit(count_>=24);
        }
        mark_=present;
    }
    void fit(bool force=false,bool agree=true) {
        if(!count_)return;
        fitted_=count_;
        double best=std::numeric_limits<double>::infinity();
        double alternate=best;
        // Two bits for each completed interval, including the case in
        // which one gate collects more edges while waiting for its rival.
        using Reading=std::array<std::uint64_t,4>;
        Reading pattern{};
        bool mixed=false,short_gap=false;
        // With at least six marks, a fast clock plus an extreme echo
        // offset can explain jitter as a series of isolated dashes.
        // Penalize that fit softly. Keep the full allowance for fading
        // paths, disagreeing gates and marks shortened by filtering.
        const bool regularize=agree&&!fading_&&count_>=12;
        const auto limit=std::clamp(10*(longest_+2),480.,10*max_unit);
        for(unsigned tenth=40;tenth<=limit;tenth+=tenth<480?1:5) {
            const double u=tenth/10.;
            const double clock_cost=.005*std::pow(std::log(u/12.),2);
            const int extent=direct_?0:static_cast<int>(1.7*std::min(u,48.));
            // Filtering can shorten a mark by up to 10 ms in this model.
            // Positive ringing can extend it by up to 85% of one dot.
            for(int bi=direct_?0:-4;bi<=extent;++bi) {
                const double bias=bi*.5;
                double cost=clock_cost+(regularize&&bias>0?1.:.035)*std::pow(bias/u,2);
                bool dot=false,dash=false,inner=false;
                Reading path{};
                for(unsigned i=1;i<count_;++i) {
                    const double duration=static_cast<double>(edges_[i].at-edges_[i-1].at);
                    const bool mark=edges_[i-1].on;
                    double error=std::numeric_limits<double>::infinity();
                    unsigned kind=0;
                    for(unsigned multiple:{1u,3u,7u}) {
                        if(mark&&multiple==7)continue;
                        const double expected=multiple*u+(mark?bias:-bias);
                        // On a spread path, a one-hop edge error in a
                        // nearly filled gap should not dominate the clock.
                        const double scale=fading_?std::max(u,expected):expected;
                        const double miss=std::abs(duration-expected)/scale;
                        if(miss<error) {error=miss;kind=multiple;}
                    }
                    if(mark) {
                        // A single held dash must not stretch the clock for
                        // every other mark. Keep a penalty, and let longer
                        // carriers count against a candidate at full cost.
                        if(kind==3&&duration>3*u+bias&&duration<=max_dash*u+bias)
                            error=std::min(error,.55);
                        dot|=kind==1;dash|=kind==3;
                    } else {
                        inner|=kind==1;
                        // A stretched boundary supplies little information
                        // about mark speed. Keep the short gaps informative.
                        if(duration+bias>4.5*u)error=std::min(error,.24);
                    }
                    auto& group=path[i/32];
                    group=(group<<2)|(kind==1?0u:kind==3?1u:2u);
                    cost+=error*error;
                    if(cost>=alternate)break;
                }
                if(regularize&&!inner)cost+=.25;
                // Compare different readings, not adjacent grid points
                // which classify every mark and gap the same way.
                if(cost<best) {
                    if(path!=pattern)alternate=best;
                    best=cost;unit_=u;bias_=bias;pattern=path;
                    mixed=dot&&dash;short_gap=inner;
                } else if(path!=pattern) {
                    alternate=std::min(alternate,cost);
                }
            }
        }
        score_=best/std::max(1u,count_-1);
        bool distinct=alternate>best+.025;
        letter_gap_=2;dash_gap_=0;
        // The ordinary fit assumes standard 1:3:7 spaces. In particular
        // a slow hand can produce several 2-dot gaps inside one letter.
        // Compare a clock measured from marks alone before committing
        // the prefix to a string of separate characters.
        bool wait_for_beat=false;
        const bool grouped=agree&&hand_spacing(mixed,short_gap,wait_for_beat);
        if(grouped)distinct=true;
        // A single long gap might be a word boundary or the first
        // Farnsworth character space. Wait for a second boundary where
        // possible, before publishing spaces in the buffered prefix.
        double shortest=std::numeric_limits<double>::infinity();
        unsigned boundaries=0,short_spaces=0;
        double longest_gap=0;
        for(unsigned i=2;i<count_;i+=2) {
            const double gap=(double(edges_[i].at-edges_[i-1].at)+bias_)/unit_;
            const auto length=double(edges_[i-1].at-edges_[i-2].at)-bias_;
            if(gap>=.5&&gap<1.3)++short_spaces;
            if(gap<letter_limit(length>std::sqrt(3.)*unit_))continue;
            longest_gap=std::max(longest_gap,gap);
            shortest=std::min(shortest,gap);
            ++boundaries;
        }
        // Ordinary hand spacing can approach the five-unit midpoint.
        // Allow modest jitter around five dots, with two boundaries.
        const bool stretched=shortest>4.3&&shortest<6.5;
        // A measured tapping beat independently supports the longer
        // pauses. Keep some headroom above a near-seven-dot letter.
        const bool tapped=dash_gap_&&boundaries&&shortest>4.3;
        spacing_=((stretched&&boundaries>=2)||tapped)?shortest/3:1;
        word_gap_=tapped&&spacing_>1.85?1.35*shortest:(3*spacing_+7)/2;
        track_spacing_=short_gap&&spacing_==1&&(!grouped||(!mixed&&letter_gap_==2));
        // A short first word may precede the first complete letter
        // pause. Use all the buffered gaps before replaying its boundary.
        if(track_spacing_&&boundaries>=2&&short_spaces>=3&&longest_gap>=3.35&&longest_gap<4.8)
            consider_short_word(shortest,longest_gap);
        if(!grouped&&mixed&&!short_gap&&shortest>=2.8&&score_<.01)letter_gap_=2.55;
        // Repeated dots with three-unit spaces support a keyed carrier
        // even if a competing echo fit would add spaces between the Es.
        // Equal marks and gaps (H vs four faster Ts) lack this evidence.
        const bool repeated_dots=count_>=6&&boundaries==count_/2-1&&
            shortest>=2.5&&shortest<=3.5&&longest_-bias_<1.6*unit_;
        // A regular run of marks separated by short gaps is evidence of
        // keying, even when all the marks have the same length. Do not
        // require a run to contain a dot to publish a single character.
        const bool single_run=count_>=4&&boundaries==0;
        supported_=((mixed&&short_gap&&distinct)||repeated_dots||single_run||grouped)&&score_<.045;
        // Allow an extra two dots for an ambiguous uniform run. A long
        // pause after a *dash* group need not be 7.25 dash lengths.
        group_wait_=supported_&&single_run?(mixed||longest_-bias_>2*unit_?3:5)*unit_:0;
        mixed_=mixed;
        learned_=distinct&&count_>=4;
        // Power detection can lengthen a string of dots until they look
        // like faster dashes. If the fit has no supporting rhythm, give
        // the following marks a chance to resolve the uniform prefix.
        const bool enough=count_>=12&&(mixed||supported_||(!fading_&&(short_gap||count_>=18)));
        ready_=force||(!wait_for_beat&&distinct&&count_>=6&&
                       ((mixed&&short_gap)||enough)&&!(stretched&&boundaries==1));
        if(ready_)ready_at_=tick_;
    }
    double letter_limit(bool dash)const {
        if(compression_)return dash?1.5:2.;
        return dash&&dash_gap_?dash_gap_:letter_gap_;
    }
    // Some hands keep a steady interval between presses. A dot then
    // leaves two more units of silence than a dash. Compare onset times
    // (insensitive to a common release delay) before splitting either.
    bool tapping(unsigned marks,double unit,double offset,bool& wait_for_beat) {
        if(marks<4)return false;
        std::array<double,64> intervals{};
        unsigned n=0;
        const double split=offset+std::sqrt(3.)*unit;
        for(unsigned i=1;i<marks;++i) {
            const auto start=edges_[2*i-2].at;
            if(edges_[2*i-1].at-start<=split)
                intervals[n++]=(edges_[2*i].at-start)/unit;
        }
        if(!n)return false;
        // Longer letter pauses are in this sample too. The lower
        // quartile is less sensitive than the minimum to a rushed press.
        std::sort(intervals.begin(),intervals.begin()+n);
        const double beat=intervals[(n-1)/4];
        if(beat<2.75||beat>6.25)return false;
        // A generated dash occupies three units plus a minimum one-unit
        // space even when the operator presses the next button sooner.
        const double dash_beat=std::max(4.,beat);
        unsigned dot_links=0,dash_links=0;
        double boundary=std::numeric_limits<double>::infinity();
        for(unsigned i=1;i<marks;++i) {
            const auto start=edges_[2*i-2].at,end=edges_[2*i-1].at;
            const bool dash=end-start>split;
            const double period=(edges_[2*i].at-start)/unit;
            const double delta=period-(dash?dash_beat:beat);
            if(delta<-.8)return false;
            if(delta<.8) {++(dash?dash_links:dot_links);continue;}
            boundary=std::min(boundary,(edges_[2*i].at-end+offset)/unit);
        }
        // Repeated onsets alone also occur across ordinary letters.
        // Require both mark types and a separate character gap, not just
        // a word break. The normal silence and prefix deadlines still apply.
        if(!dot_links||boundary<beat-.6||(beat<3.75&&dot_links<2))return false;
        if(!dash_links||dot_links+dash_links<3||boundary>6.75) {
            wait_for_beat=true;
            return false;
        }
        letter_gap_=.5*(beat-1+boundary);
        dash_gap_=.5*(dash_beat-3+boundary);
        return true;
    }
    bool hand_spacing(bool& mixed,bool& inner,bool& wait_for_beat) {
        const unsigned marks=count_/2;
        if(marks<3)return false;
        std::array<double,64> lengths{};
        for(unsigned i=0;i<marks;++i)
            lengths[i]=double(edges_[2*i+1].at-edges_[2*i].at);
        std::sort(lengths.begin(),lengths.begin()+marks);
        // Split only at a clear length discontinuity. With both classes
        // present D=3u+b and d=u+b constrain the acoustic offset without
        // needing to guess how long the operator paused between marks.
        unsigned split=marks;
        double ratio=1.75;
        for(unsigned i=1;i<marks;++i)if(lengths[i]>ratio*lengths[i-1]) {
            ratio=lengths[i]/lengths[i-1];split=i;
        }
        const auto median=[&](unsigned from,unsigned to){
            return .5*(lengths[(from+to-1)/2]+lengths[(from+to)/2]);
        };
        const double dot=median(0,split);
        const bool both=split<marks;
        const double dash=both?median(split,marks):3*dot;
        // With just one mark class the echo and clock are inseparable.
        // Allow one hop of edge loss unless a clean clock already fits
        // the raw dots. Otherwise a real letter pause can shrink too far.
        bool clean_dots=score_<.01&&std::abs(dot-unit_)<=1.;
        // With a uniform train of dots and a short gap there is no
        // evidence of a lost hop. Adding it can turn an ordinary letter
        // boundary into an apparent hesitation for the entire message.
        if(!both&&marks>=5&&lengths[marks-1]-lengths[0]<=1) {
            for(unsigned i=1;i<marks;++i)
                if(edges_[2*i].at-edges_[2*i-1].at<=dot)clean_dots=true;
        }
        const double offset=direct_?0:both?std::clamp((3*dot-dash)/2,-2.,.35*dot):(clean_dots?0.:-1.);
        const double unit=std::clamp(both?.5*(dot-offset+(dash-offset)/3):dot-offset,4.,max_unit);
        double cost=0;
        for(unsigned i=0;i<marks;++i) {
            const double expected=unit*(i<split?1:3)+offset;
            const double residual=(lengths[i]-expected)/expected;
            if(lengths[i]<3||std::abs(residual)>.4)return false;
            cost+=residual*residual;
        }
        if(cost<.017*marks&&tapping(marks,unit,offset,wait_for_beat)) {
            unit_=unit;bias_=offset;score_=cost/marks;mixed=inner=true;
            return true;
        }
        // Seek a repeatable inner rhythm with room for a distinct longer
        // gap. Allow a single hesitation only when very regular marks
        // and a separate normal character pause corroborate that reading.
        double longest_inner=0,shortest_outer=std::numeric_limits<double>::infinity();
        unsigned inside=0,prolonged=0;
        for(unsigned i=1;i<marks;++i) {
            const double gap=(double(edges_[2*i].at-edges_[2*i-1].at)+offset)/unit;
            if(gap<.5)return false;
            if(gap<2.55) {
                longest_inner=std::max(longest_inner,gap);
                if(gap>=1.45)++prolonged;
                ++inside;
            } else shortest_outer=std::min(shortest_outer,gap);
        }
        const bool clear_letters=both&&cost<.02*marks&&inside>=3&&shortest_outer>=2.65&&shortest_outer<3.6;
        const bool hesitation=clear_letters&&prolonged&&inside>prolonged&&cost<.005*marks;
        const bool slow_inner=2*prolonged>inside&&(inside==prolonged||shortest_outer<4);
        const bool spaced=(hesitation||(prolonged>=2&&(clear_letters||slow_inner)))&&
                          shortest_outer-longest_inner>=.35;
        if(both&&cost>.008*marks&&std::abs(offset-bias_)>.2*unit_)return false;
        // With no mark variety a shorter clock with a large echo delay
        // can fit three-dot gaps as word breaks. Prefer the unshifted
        // explanation when repeated gaps already match letter spacing.
        const bool separate=!both&&!inside&&shortest_outer<=3.5;
        const bool dot_train=!both&&marks>=5&&prolonged*2<inside&&
            (prolonged||shortest_outer<=3.5)&&cost<.065*marks;
        // An isolated short group can have just one hesitation. Every
        // interval must still fit inside one character. For equal marks
        // and gaps only the practice key favours one group over a run
        // of three-times-faster dashes. Wait for more input until timeout.
        const bool one_group=!both&&inside+1==marks;
        if(one_group&&marks>5&&!dot_train)return false;
        const bool isolated=one_group&&(direct_||longest_inner>1.25);
        if(!spaced&&!separate&&!isolated&&!dot_train)return false;
        unit_=unit;bias_=offset;score_=cost/marks;
        if(inside&&(!dot_train||(shortest_outer<=3.5&&prolonged)))
            letter_gap_=std::max(2.,.5*(longest_inner+std::min(shortest_outer,3.)));
        mixed=both;inner=inside>0;
        return true;
    }
    // Some hand senders start the next character sooner after a
    // dash. Compare recent character-sized gaps by preceding mark,
    // excluding obvious element and word spaces. Expire both sets of
    // observations with the same 64-gap window, even on a style change.
    double dash_compression()const {
        std::array<std::array<double,9>,2> recent{};
        std::array<unsigned,2> used{};
        for(std::size_t i=0;i<gaps_.size();++i) {
            const auto pos=(next_gap_+gaps_.size()-1-i)%gaps_.size();
            if(gaps_[pos]<1.55||gaps_[pos]>3.35)continue;
            const auto group=after_dash_[pos];
            if(used[group]<recent[group].size())recent[group][used[group]++]=gaps_[pos];
            if(used[0]==recent[0].size()&&used[1]==recent[1].size())break;
        }
        if(used[0]<5||used[1]<5)return 0;
        const auto median=[&](unsigned group) {
            auto& sample=recent[group];
            const auto size=used[group];
            std::sort(sample.begin(),sample.begin()+size);
            return .5*(sample[(size-1)/2]+sample[size/2]);
        };
        const double dot=median(0),dash=median(1);
        if(dot<=2.4||dash>=2.7||dot-dash<=.45)return 0;
        return std::min(1.,dot-dash);
    }
    void consider_short_word(double letter,double word) {
        if(letter<2.55&&word>1.55*letter)word_gap_=std::max(3.25,.5*(letter+word));
    }
    // A hand sender may run letters and words together without changing
    // mark speed. Use completed silences only, never a still-open pause.
    void observe_gap(double units) {
        gaps_[next_gap_]=units;
        after_dash_[next_gap_]=last_dash_;
        next_gap_=(next_gap_+1)%gaps_.size();
        compression_=dash_compression();
        auto sorted=gaps_;
        std::sort(sorted.begin(),sorted.end());
        auto cut=[&](double limit){return std::lower_bound(sorted.begin(),sorted.end(),limit);};
        const auto elements=cut(.5),letters=cut(1.55),words=cut(3.35),end=cut(4.8);
        // A short first word may have only two internal element
        // gaps. Repeated close character pauses and a separate, longer
        // group suffice for a word decision, even on the first such gap.
        if(letters-elements>=2&&letters!=words&&words!=end&&end==sorted.end()&&
           (letters-elements>=3||words-letters>=2)) {
            if(elements[(letters-elements)/2]<1.3)
                consider_short_word(letters[(words-letters)/2],*words);
        }
        if(letters-elements<3)return;
        if(letters==words) {
            // The first mixed character may have settled the mark clock
            // before we saw any complete character spaces. Allow the
            // same stretched spacing here, once two such gaps recur
            // without evidence of an ordinary or compressed boundary.
            const auto first=cut(4.3),last=cut(6.5);
            if(first==letters&&last-first>=2) {
                const double gap=.5*(first[0]+first[1]);
                spacing_=gap/3;
                word_gap_=(gap+7)/2;
            }
            return;
        }
        spacing_=1;
        const auto median=[](auto first,auto last) {
            return .5*(first[(last-first-1)/2]+first[(last-first)/2]);
        };
        const double inner=median(elements,letters),outer=median(letters,words);
        // Two well-separated letters, or a letter and a word boundary,
        // establish room for hesitation. Do not let the first such
        // pause teach shorter letter spacing and split the remaining
        // dots. Once established, judge continued support by the clear
        // boundaries. Repeated hesitant elements can outnumber the
        // letters and pull the unclassified median into the wrong group.
        const bool word=units>=6&&units<=8;
        const bool ordinary_word=word&&outer>=2.75;
        const bool ordinary_letters=words-letters>=2&&*letters>=2.75;
        const bool hesitant=*letters>=1.85&&*letters<2.5&&cut(2.8)!=words&&letters[-1]-*elements<.16;
        // With irregular short pauses the lower end of the *letter*
        // distribution can overlap a hesitant element. Only extend the
        // cutoff for a tight inner rhythm. Trim the outer sixths so a
        // single hesitation cannot cancel an established rhythm.
        const auto n=letters-elements;
        const double spread=elements[n-1-n/6]-elements[n/6];
        const bool regular=spread<.24;
        if(regular&&inner<1.3&&(ordinary_word||ordinary_letters||hesitant)) {
            letter_gap_=2.55;
            return;
        }
        // More variable keying can include short letters and long
        // elements in the same word. Use proportional distances only
        // once both parts of the timing distribution are populated.
        if(n>=6&&words-letters>=2&&outer>=2.65&&spread>=.21&&inner<1.25&&!compression_) {
            letter_gap_=std::clamp(std::sqrt(inner*outer),1.55,1.85);
            word_gap_=std::sqrt(outer*7.);
            return;
        }
        if(!regular)letter_gap_=2;
        if(letter_gap_>2) {
            const auto longer=cut(6.);
            const bool recent_word=longer!=sorted.end()&&*longer<=8;
            if(word||(units<word_gap_&&(cut(2.75)!=words||recent_word)))return;
            letter_gap_=2;
        }
        if(words-letters==1)return;
        if((outer<2.8||compression_)&&inner<1.3) {
            letter_gap_=std::clamp(std::sqrt(inner*outer),1.55,1.85);
            // A long letter can land in the short-word group. If normal
            // word gaps are present, require compressed letters too.
            if(end-words>=2&&(end==sorted.end()||outer<2.35*inner||compression_)) {
                const double long_gap=median(words,end);
                if(compression_||long_gap>1.5*outer||(end-words>=4&&end==sorted.end()))
                    word_gap_=std::max(3.25,.5*(outer+long_gap));
            }
        } else {letter_gap_=2;word_gap_=5;}
    }
    double pause(double minimum=200.)const {return std::max(12*spacing_*unit_-bias_,minimum);}
    void check_letter(double gap) {
        if(emitted_)return;
        const bool dash=!sequence_.empty()&&sequence_.back()=='-';
        if(gap>=letter_limit(dash)*unit_-bias_) {emit_letter();emitted_=true;}
    }
    void advance(std::uint64_t at) {
        if(!mark_&&!pending_&&have_mark_)check_letter(static_cast<double>(at-edge_));
    }
    bool word_boundary(double units)const {
        return units+(last_dash_?compression_:0.)>=word_gap_&&emitted_&&have_letter_;
    }
    void transition(bool on,std::uint64_t at) {
        if(on) {
            if(have_mark_) {
                const auto gap=static_cast<double>(at-edge_);
                check_letter(gap);
                const double units=(gap+bias_)/unit_;
                if(!sequence_.empty()&&sequence_.size()<mark_ends_.size())pauses_[sequence_.size()]=units;
                if(track_spacing_)observe_gap(units);
                if(word_boundary(units)&&callback_) {
                    // CW has no message-length header. An observed pause
                    // longer than ordinary word spacing starts a new row.
                    // Wait for a real following character. A return to
                    // continuous tone after a beacon ID is not a word.
                    separator_=gap>=pause()?"\n":" ";
                }
            }
            edge_=at;emitted_=false;
        } else {
            if(!edge_||at<=edge_){edge_=at;return;}
            const double duration=static_cast<double>(at-edge_)-bias_;
            // A 20 ms dot can lose one hop on each edge. Require a
            // supported fast clock before accepting such a short mark.
            const double minimum=supported_&&unit_<6?2.:3.;
            const double maximum=(mixed_?max_dash:5.5)*unit_;
            if(at-edge_<minimum||duration<std::max(minimum,.45*unit_)||duration>maximum)sequence_.clear();
            else {
                const bool dash=duration>std::sqrt(3.)*unit_;
                last_dash_=dash;
                // Recognize a held dash without teaching its duration as
                // the new speed of subsequent dots and spaces.
                const double estimate=duration>4.5*unit_?unit_:duration/(dash?3.:1.);
                // Preserve a measured clock exactly when the next mark
                // agrees. A one-ulp drift can erase a five-unit word gap.
                // Slow the clock correction when fades perturb individual edges.
                const double gain=fading_?.04:.12;
                unit_=std::clamp(unit_+gain*(estimate-unit_),std::max(4.,bias_/.85),max_unit);
                if(sequence_.size()<mark_ends_.size()&&sequence_!="?") {
                    mark_ends_[sequence_.size()]=at;
                    sequence_+=dash?'-':'.';
                } else {sequence_="?";mark_ends_[0]=at;}
            }
            edge_=at;have_mark_=true;
        }
    }
    // Only reconsider an unassigned code. A much longer internal
    // silence can be a missed character boundary. Never expand a valid
    // punctuation mark or invent a break in an evenly timed run.
    std::size_t missed_boundary()const {
        if(sequence_.size()<5||letter(sequence_)!='?'||sequence_==code('?'))return 0;
        double longest=0,second=0;
        std::size_t cut=0;
        for(std::size_t i=1;i<sequence_.size();++i) {
            if(pauses_[i]>longest) {second=longest;longest=pauses_[i];cut=i;}
            else second=std::max(second,pauses_[i]);
        }
        if(longest<1.45||longest<1.25*second)return 0;
        const std::string_view text=sequence_;
        return letter(text.substr(0,cut))!='?'&&letter(text.substr(cut))!='?'?cut:0;
    }
    void emit_letter() {
        if(sequence_.empty())return;
        if(callback_) {
            // A joined procedure signal is plain Morse copy here. Keep
            // its three original timestamps even when acquired late.
            const auto publish=[&](char ch,std::size_t end) {
                emitting_at_=mark_ends_[end-1];
                if(!separator_.empty()) {callback_(separator_);separator_={};}
                callback_(std::string_view(&ch,1));
            };
            if(sequence_==morse_prosign) {
                publish('S',3);publish('O',6);publish('S',9);
            } else if(const auto cut=missed_boundary()) {
                const std::string_view text=sequence_;
                publish(letter(text.substr(0,cut)),cut);
                publish(letter(text.substr(cut)),text.size());
            } else publish(letter(sequence_),sequence_.size());
        }
        separator_={};
        sequence_.clear();have_letter_=true;
    }
    TextCallback callback_;
    std::array<Edge,128> edges_{};
    unsigned count_=0,pending_=0,fitted_=0;
    std::uint64_t tick_=0,pending_at_=0,edge_=0,ready_at_=0;
    double unit_=12,bias_=0,score_=0;
    double longest_=0,spacing_=1,letter_gap_=2,word_gap_=5;
    static constexpr std::size_t gap_history=64;
    std::array<double,gap_history> gaps_{};
    std::size_t next_gap_=0;
    bool track_spacing_=false,last_dash_=false;
    std::array<bool,gap_history> after_dash_{};
    double compression_=0;
    static constexpr double max_dash=8;
    double group_wait_=0,dash_gap_=0;
    bool supported_=false,learned_=false,direct_=false,fading_=false,mixed_=false;
    std::array<std::uint64_t,morse_prosign.size()> mark_ends_{};
    std::array<double,morse_prosign.size()> pauses_{};
    std::uint64_t emitting_at_=0;
    std::string sequence_;
    std::string_view separator_;
    bool mark_=false,have_mark_=false,emitted_=false,have_letter_=false,ready_=false,active_=false;
};

// Reuse overlapping 10 ms carrier measurements for edge timing and
// interference rejection. A stronger gate rejects room tails while the
// lower gate preserves marks weakened by phase cancellation.
class MorseReceiver final:public WaveReceiver {
    static constexpr unsigned frame=80,hop=40;
    static constexpr int integrated_power=4,narrow_power=5;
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
            if(++count_%hop==0)observe();
        }
    }
    MorseObservation morse_observation() const override {
        auto result=observation_;
        result.word_gap=selected_>=0&&timing_[static_cast<unsigned>(selected_)].observed_word_gap();
        return result;
    }
private:
    void observe() {
        std::array<double,9> narrow{};
        Complex carrier{};
        const auto edge_signal=std::norm(bins_[0].previous);
        const auto edge_noise=.5*(std::norm(bins_[9].previous)+std::norm(bins_[10].previous));
        for(std::size_t b=0;b<bins_.size();++b) {
            auto& bin=bins_[b];
            Complex z{};
            for(unsigned i=0;i<frame;++i)z+=static_cast<double>(samples_[(cursor_+i)%frame])*bin.kernel[i];
            // Rotate the two adjoining observations to the middle timestamp.
            // The 1:2:1 weights put a double zero at +/-100 Hz. Take power
            // only after summation, or a neighboring carrier cannot cancel.
            if(b<narrow.size()) {
                const auto value=(bin.older*bin.advance+2.*bin.previous+z*std::conj(bin.advance))*.25;
                narrow[b]=std::norm(value);
                if(b==0)carrier=value;
            }
            bin.older=bin.previous;bin.previous=z;
        }
        // The zero-initialized ring supplies the missing left half-window
        // at sample zero. Waiting another hop would cut a 60 WPM initial
        // dot below the three-tick minimum when capture starts on key-down.
        if(count_<frame+hop)return;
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
        // A stable carrier gives an additional observation of the edges.
        // Room tails can have significant amplitude but the wrong phase.
        // Rotate the reference to this hop and track it over ~120 ms.
        reference_=.96*reference_*bins_[0].advance+.04*carrier;
        const auto projection=std::real(carrier*std::conj(reference_));
        const auto aligned=projection>0?projection*projection/std::max(std::norm(reference_),1e-24):0.;
        const auto floor=std::max(noise_estimate_,.012*neighbor_peak_);
        line_peak_=std::max(line_peak_*.998,center>ratio*floor?center:0.);
        keyed_=carrier_hold_&&aligned>std::max(1e-9,line_peak_*(keyed_?.10:.18))&&
               center>(keyed_?.25:.75)*ratio*floor;
        // The shorter edge window can break up one long mark into
        // numerous apparent dots. Coherently combine seven hops for a
        // second clock with better rejection of off-frequency sound.
        // Rebuild the short sum to avoid accumulating roundoff on idle.
        history_[tick_%history_.size()]=carrier;
        Complex mean{};
        for(unsigned i=1;i<=history_.size();++i)
            mean=mean*bins_[0].advance+history_[(tick_+i)%history_.size()];
        mean/=static_cast<double>(history_.size());
        slow_reference_=.97*slow_reference_*bins_[0].advance+.03*mean;
        const auto projected=std::max(0.,std::real(mean*std::conj(slow_reference_)));
        slow_peak_=std::max(.998*slow_peak_,std::norm(mean));
        slow_keyed_=carrier_hold_&&projected*projected>std::max(slow_peak_*(slow_keyed_?.05:.10),1e-9)*
                    std::max(std::norm(slow_reference_),1e-24);
        // A fading tone can rotate through a phase null during a single
        // dash. Integrate power, preserving the short window's bandwidth.
        // The selective signal retains the adjacent-carrier null when a
        // second station appears after acquisition.
        const bool adjacent=selective_&&neighbor>std::max(center,8*opposite);
        const double power=adjacent?center:edge_signal;
        const double energy=(power+energy_history_[0]+energy_history_[1])/3;
        energy_history_[1]=energy_history_[0];energy_history_[0]=power;
        energy_peak_=std::max(energy,.995*energy_peak_);
        const double power_floor=2*ratio*(adjacent?floor:noise_estimate_);
        const double threshold=std::max({1e-9,.001*energy_peak_,power_floor*(energy_keyed_?.5:1.)});
        energy_keyed_=carrier_hold_&&energy>threshold*(energy_keyed_?.4:1.);
        // A second, unsmoothed power reading can retain a short gap when
        // the running sum spans both edges.
        const bool narrow_keyed=carrier_hold_&&center>std::max({1e-9,.004*energy_peak_,power_floor});
        if(low||keyed_||slow_keyed_||(selected_==integrated_power&&energy_keyed_)||
           (selected_==narrow_power&&narrow_keyed))last_tone_=tick_;
        const std::array gates{high,low,keyed_,slow_keyed_,energy_keyed_,narrow_keyed};
        if(selected_<0) {
            for(unsigned i=0;i<gates.size();++i)timing_[i].observe(gates[i],tick_,i>=integrated_power);
            if(std::max(center,neighbor)>ratio*noise_estimate_) {
                near_energy_+=neighbor;
                total_energy_+=center;
            }
            if(center>.2*line_peak_&&center>ratio*floor) {
                aligned_energy_+=aligned;
                marked_energy_+=center;
                background_energy_+=noise_estimate_;
                if(center>3*ratio*floor&&strong_<6)++strong_;
            }
            choose_clock(ratio);
            if(selected_>=0) {
                auto& clock=timing_[static_cast<unsigned>(selected_)];
                if(have_text_)separator_after_reset_=clock.first_onset()>=newline_at_?"\n":" ";
                clock.activate([this](std::string_view text){emit(text);});
            }
        } else {
            const auto i=static_cast<unsigned>(selected_);
            timing_[i].observe(gates[i],tick_,selected_>=integrated_power);
        }
        if((selected_>=0&&timing_[static_cast<unsigned>(selected_)].long_pause())||
           (last_tone_&&tick_-last_tone_>2000)) {
            // A new sender may be far quieter. Release the old peaks
            // together, keeping up to 20 dB over the local noise floor
            // to avoid keying on other stations during reacquisition.
            const double limit=100*noise_estimate_;
            for(double* peak:{&peak_,&line_peak_,&slow_peak_,&energy_peak_})*peak=std::min(*peak,limit);
            if(selected_>=0)newline_at_=timing_[static_cast<unsigned>(selected_)].message_deadline();
            timing_={};selected_=-1;last_tone_=0;
            near_energy_=total_energy_=aligned_energy_=marked_energy_=background_energy_=0;strong_=0;
        }
    }
    void choose_clock(double ratio) {
        // Key-down phase may restart, drift or disappear in a fade.
        // Require repeated strong observations and a supported fit.
        // At high SNR keep the envelope clocks for longer marks. Even
        // strong dots shorter than 40 ms can lose gaps to room echoes.
        const auto& [high,low,phase,smoothed,energy,narrow]=timing_;
        const bool noisy=marked_energy_<1000*background_energy_;
        const bool stable=strong_>=6&&aligned_energy_>.88*marked_energy_&&
                          (phase.fast_clock()||noisy);
        // Both short windows can split a long mark into unrelated
        // fragments. When neither has a supported rhythm, allow less
        // phase agreement, still requiring a supported timing fit below.
        const bool unsupported=!high.supported()&&!low.supported();
        const bool smooth=strong_>=6&&noisy&&
                          aligned_energy_>(unsupported?.70:.80)*marked_energy_;
        const bool short_fit=stable&&phase.ready()&&phase.supported();
        // The extra clocks must not shorten the existing acquisition
        // deadline. An isolated, strong tone with changing phase can
        // support power detection. Preserve coherent copy in a noisy room.
        bool expired=false;
        for(const auto& clock:std::span(timing_).first<integrated_power>())
            if(clock.full()||(clock.ready()&&tick_-clock.ready_at()>=800))expired=true;
        // A valid shorter interpretation can already have finished while
        // power integration merges most of the gaps in fast keying.
        const bool timed_out=last_tone_&&tick_-last_tone_>=200;
        const bool fading=strong_>=6&&marked_energy_>8*ratio*background_energy_&&
                          near_energy_<.16*total_energy_&&aligned_energy_<.9995*marked_energy_;
        const bool coherent_fit=(short_fit&&(phase.isolated_group()||noisy))||
                                (stable&&smoothed.ready()&&smoothed.supported());
        if(fading&&!coherent_fit) {
            const bool narrow_fit=narrow.mixed_rhythm()&&narrow.residual()<.025;
            if(energy.mixed_rhythm()&&(energy.residual()<.03||(unsupported&&!stable))&&
               (!energy.smeared()||!narrow_fit)) {
                selected_=integrated_power;
                return;
            }
            // A fragmented mark can make the other clocks ready first.
            // Wait within the normal deadline for a credible power fit.
            // Two close fits with matching edges can resolve a run of
            // dash-only letters before there is a mixed rhythm to score.
            const bool matching_prefix=high.ready()&&low.ready()&&
                std::max(high.residual(),low.residual())<.01;
            const bool supported=high.supported()&&low.supported()&&(noisy||!high.mixed_rhythm());
            const bool corroborated=(matching_prefix||supported)&&high.agrees_with(low);
            // If only the fast, low gate has a clear rhythm and the sum
            // has merged its gaps, waiting can erase that initial fit.
            const bool fast_copy=low.fast_clock()&&low.mixed_rhythm()&&!high.supported();
            if(!expired&&!timed_out&&!corroborated&&!energy.ready()&&
               (energy.repeated()||(energy.long_marks()&&!fast_copy)))return;
            // A small carrier error can weaken phase alignment while
            // room reflections fragment both envelope readings. A ready
            // but ambiguous integrated-power fit need not preempt a
            // cleaner narrow reading still waiting for a mixed prefix.
            if(!expired&&!timed_out&&!corroborated&&narrow.pending_rhythm())return;
            if(narrow_fit) {selected_=narrow_power;return;}
        }
        // Smoothing also lengthens edges. Preserve a clean, corroborated
        // envelope reading when the longer window worsens its timing.
        if(high.ready()&&low.ready()&&high.supported()&&low.supported()&&
           high.agrees_with(low)&&smoothed.ready()&&
           std::max(high.residual(),low.residual())<smoothed.residual()) {
            select_envelope();return;
        }
        // Preserve short isolated exercises before additional smoothing
        // can close their gaps. A long mark split by noise can make both
        // amplitude detectors commit to a spurious fast rhythm first.
        if(short_fit&&phase.isolated_group()) {selected_=2;return;}
        if(smooth&&smoothed.ready()&&smoothed.supported()&&
           (!smoothed.fast_clock()||!short_fit)) {selected_=3;return;}
        if(!expired&&smooth&&smoothed.long_marks()&&!smoothed.ready())return;
        if(short_fit) {selected_=2;return;}
        if(high.ready()&&low.ready()) {
            // A small carrier error can reduce the aligned fraction even
            // while the same mixed rhythm remains clear. Prefer that fit
            // over two unsupported readings of an isolated fading tone.
            if(fading&&noisy&&unsupported&&smoothed.mixed_rhythm()&&
               aligned_energy_>.5*marked_energy_) {selected_=3;return;}
            // Give the longer window up to half a second to finish
            // measuring gaps before publishing an unsupported reading.
            if(!expired&&smooth&&unsupported&&!smoothed.ready()&&
               tick_-std::max(high.ready_at(),low.ready_at())<=100)return;
            if(!expired&&stable&&!phase.ready()&&tick_-std::max(high.ready_at(),low.ready_at())<=80)return;
            select_envelope();
        } else if(expired) {
            if(high.ready())selected_=0;
            else if(low.ready())selected_=1;
        }
    }
    void select_envelope() {
        // A low gate can bridge a cancellation or include a long echo
        // tail. Keep both echo fits if the two gates disagree by more
        // than the 10 ms edge window, even with equal mark counts.
        const bool agree=timing_[0].agrees_with(timing_[1]);
        timing_[0].refit(agree);timing_[1].refit(agree);
        // Prefer the higher gate when both explanations fit essentially
        // equally well. It avoids stretching gaps with reverberant energy.
        selected_=timing_[1].score()+.00005<timing_[0].score()?1:0;
    }
    void emit(std::string_view text) {
        if(text.empty())return;
        const auto& clock=timing_[static_cast<unsigned>(selected_)];
        // The first full window is centred at sample 40. A delayed
        // acquisition replays the original edge.
        const auto lag=selected_==3?history_.size()/2:selected_==integrated_power?1:0;
        observation_={(clock.mark_end()-std::min<std::uint64_t>(clock.mark_end(),lag))*hop,clock.supported()};
        if(!separator_after_reset_.empty()) {
            if(callback_)callback_(separator_after_reset_);
            separator_after_reset_={};
        }
        if(callback_)callback_(text);
        have_text_=true;
    }
    TextCallback callback_;unsigned squelch_;
    MorseObservation observation_;
    std::array<float,frame> samples_{};
    std::array<Bin,offsets.size()> bins_{};
    std::array<Timing,6> timing_{};
    std::array<double,2> energy_history_{};
    double energy_peak_=0;
    bool energy_keyed_=false;
    std::array<Complex,7> history_{};
    Complex reference_{},slow_reference_{};
    double near_energy_=0,total_energy_=0;
    double slow_peak_=0;
    bool slow_keyed_=false;
    double line_peak_=0,aligned_energy_=0,marked_energy_=0,background_energy_=0;
    bool keyed_=false;
    unsigned strong_=0;
    unsigned cursor_=0;
    std::uint64_t count_=0,tick_=0,last_tone_=0;
    double peak_=0,noise_estimate_=0,neighbor_peak_=0;
    unsigned selective_=0,carrier_hold_=0;
    int selected_=-1;
    std::string_view separator_after_reset_;
    std::uint64_t newline_at_=0;
    bool have_text_=false;
};
}
struct MorseKeyTiming::Impl {
    explicit Impl(TextCallback out):output(std::move(out)) {}
    TextCallback output;
    Timing timing;
    std::optional<Time> origin;
    bool active=false,separate=false;
    std::uint64_t ticks(Time now) {
        if(!origin)origin=now;
        const auto elapsed=std::max(0.,std::chrono::duration<double>(now-*origin).count());
        return 1+static_cast<std::uint64_t>(std::llround(200*elapsed));
    }
    void poll(Time now) {
        timing.poll(ticks(now));
        if(!active&&timing.ready()) {
            active=true;
            timing.activate([this](std::string_view value) {
                if(separate) {output(" ");separate=false;}
                output(value);
            });
        }
    }
};
MorseKeyTiming::MorseKeyTiming(TextCallback output):impl_(std::make_unique<Impl>(std::move(output))) {}
MorseKeyTiming::~MorseKeyTiming()=default;
void MorseKeyTiming::key(bool down,Time now) {
    auto& p=*impl_;
    p.poll(now);
    // A single delayed poll can both resolve a short exercise and see
    // its final pause. Leave the measured speed available to the UI
    // until the next exercise actually starts.
    if(down&&p.timing.long_pause()) {
        p.timing=Timing{};p.active=false;p.separate=true;
    }
    p.timing.contact(down,p.ticks(now));
    p.poll(now);
}
void MorseKeyTiming::tick(Time now) {impl_->poll(now);}
void MorseKeyTiming::finish_character() {impl_->timing.finish_character(impl_->output);}
void MorseKeyTiming::reset() {
    impl_->timing=Timing{};impl_->origin.reset();
    impl_->active=impl_->separate=false;
}
double MorseKeyTiming::wpm() const {return impl_->timing.wpm();}
std::string MorseKeyTiming::marks() const {return impl_->timing.marks();}
std::string_view morse_code(char value) {
    if(const auto* marks=code(value))return marks;
    return {};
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

namespace datapump::legacy {
namespace {
bool draft_alnum(char c) {
    return (c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9');
}
bool word_end(std::string_view text,std::size_t at) {
    return at==text.size()||!draft_alnum(text[at]);
}
// Separators may occur inside a call, but its first and last letters must
// have word boundaries. Each match looks through at most the fixed number
// of letters in the call, so a separator run is scanned a bounded number
// of times even when it spans most of the draft.
bool match_letters(std::string_view text,std::size_t& at,std::string_view wanted) {
    auto pos=at;
    for(std::size_t i=0;i<wanted.size();++i) {
        if(i)while(pos<text.size()&&!draft_alnum(text[pos]))++pos;
        if(pos==text.size()||detail::upper(text[pos])!=wanted[i])return false;
        ++pos;
    }
    at=pos;return true;
}
// Return the marks represented by one glyph and its length in UTF-8 bytes.
// The encoder may reject typographic marks, but the warning also covers
// pasted notation that the operator could otherwise mistake for a prosign.
std::pair<std::string_view,std::size_t> draft_mark(std::string_view text,std::size_t pos) {
    if(pos>=text.size())return {};
    if(text[pos]=='.'||text[pos]=='-')return {text.substr(pos,1),1};
    if(static_cast<unsigned char>(text[pos])<128)return {};
    const auto tail=text.substr(pos);
    if(tail.starts_with("…"))return {"...",std::string_view("…").size()};
    for(const std::string_view dot:{"·","•","⋅","․"})if(tail.starts_with(dot))return {".",dot.size()};
    for(const std::string_view dash:{"–","—","−","‐","‑"})if(tail.starts_with(dash))return {"-",dash.size()};
    return {};
}
bool marked_prosign(std::string_view text,std::size_t start) {
    // Adjacent marks belong to the same sequence.
    for(std::size_t n=1;n<=3&&n<=start;++n) {
        const auto previous=draft_mark(text,start-n);
        if(previous.second==n)return false;
    }
    auto pos=start;
    bool spaced=true;
    for(;;) {
        std::size_t used=0;
        while(used<detail::morse_prosign.size()) {
            if(spaced&&used)while(pos<text.size()&&detail::space(text[pos]))++pos;
            const auto [marks,n]=draft_mark(text,pos);
            if(!n||!detail::morse_prosign.substr(used).starts_with(marks))return false;
            used+=marks.size();pos+=n;
        }
        if(!draft_mark(text,pos).second)return true;
        // Adjacent complete prosigns are common in repeated notation.
        // Consume a contiguous run once, without searching its interior.
        spaced=false;
    }
}
bool keyed_prosign(std::string_view text,std::size_t start) {
    // Compare complete Morse letters, including across word gaps. For
    // example VMS, S: and EEE TTT EEE have the same mark sequence as SOS.
    constexpr auto target=detail::morse_prosign;
    std::size_t used=0,pos=start;
    while(pos<text.size()) {
        if(detail::space(text[pos])) {
            while(pos<text.size()&&detail::space(text[pos]))++pos;
            continue;
        }
        const auto marks=detail::morse_code(text[pos++]);
        if(marks.empty()||!target.substr(used).starts_with(marks))return false;
        used+=marks.size();
        if(used==target.size()) {
            if(word_end(text,pos))return true;
            // A colon can finish these marks. The outer scan already starts
            // a fresh word after punctuation, so do not rescan that suffix.
            if(!draft_alnum(text[pos-1]))return false;
            used=0; // Adjacent repetitions must also end at a word boundary.
        }
    }
    return false;
}
}
DistressCall distress_call(std::string_view text,Mode mode) {
    for(std::size_t pos=0;pos<text.size();++pos) {
        if(text.substr(pos).starts_with("🆘"))return DistressCall::sos;
        if(draft_mark(text,pos).second&&marked_prosign(text,pos))return DistressCall::prosign;
        if(!draft_alnum(text[pos])||(pos&&draft_alnum(text[pos-1])))continue;
        for(const auto& [word,kind]:{std::pair{std::string_view("SOS"),DistressCall::sos},
                                      std::pair{std::string_view("MAYDAY"),DistressCall::mayday}}) {
            auto end=pos;
            if(!match_letters(text,end,word))continue;
            while(!word_end(text,end)) {
                auto next=end;
                if(match_letters(text,next,word)) {end=next;continue;}
                // Repeated SOS is sometimes typed with a shared S.
                if(kind==DistressCall::sos&&match_letters(text,next,"OS")) {end=next;continue;}
                break;
            }
            if(word_end(text,end))return kind;
        }
        if(mode==Mode::morse&&keyed_prosign(text,pos))return DistressCall::prosign;
    }
    return DistressCall::none;
}
}
