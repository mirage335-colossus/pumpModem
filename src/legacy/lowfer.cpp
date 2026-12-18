#include "datapump/legacy/lowfer.hpp"
#include "datapump/legacy/modem.hpp"
#include "datapump/legacy/opera.hpp"
#include "datapump/legacy/wspr.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <deque>
#include <limits>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

namespace datapump::legacy {
namespace {
using Complex=std::complex<double>;
constexpr double tau=2*std::numbers::pi;
constexpr std::size_t pcm_capacity=65536,track_limit=16,mark_limit=128;

void transform(std::span<Complex> values) {
    const auto n=values.size();
    for(std::size_t i=1,j=0;i<n;++i) {
        auto bit=n/2;
        while(j&bit) {j^=bit;bit>>=1;}
        j^=bit;
        if(i<j)std::swap(values[i],values[j]);
    }
    for(std::size_t width=2;width<=n;width*=2) {
        const auto root=std::polar(1.,-tau/static_cast<double>(width));
        for(std::size_t first=0;first<n;first+=width) {
            Complex phase=1;
            for(std::size_t i=0;i<width/2;++i) {
                const auto a=values[first+i],b=phase*values[first+i+width/2];
                values[first+i]=a+b;values[first+i+width/2]=a-b;phase*=root;
            }
        }
    }
}
double peak_frequency(std::span<const double> powers,std::size_t i,double bin_hz) {
    const double a=std::log(std::max(powers[i-1],1e-30));
    const double b=std::log(std::max(powers[i],1e-30));
    const double c=std::log(std::max(powers[i+1],1e-30));
    const double curve=a-2*b+c;
    const double fraction=curve<-1e-15?std::clamp(.5*(a-c)/curve,-.5,.5):0.;
    return (static_cast<double>(i)+fraction)*bin_hz;
}
std::string speed(double unit) {
    // Resolve the units only as far as this blind timing estimate supports.
    const auto tenths=std::lround(unit*10);
    return std::to_string(tenths/10)+(tenths%10?"."+std::to_string(tenths%10):"");
}
struct Mark {double begin,end;};
struct Tone {
    OperaDecoder opera;
    std::uint64_t id=0,episode=0;
    double frequency=0,level=0,last_seen=0,start=0;
    double clock=0,last_activity=-1e9,last_group=-1e9;
    double candidate_power=0,candidate_at=0;
    unsigned stable_power=0;
    bool on=false,first=true,paired=false;
    std::deque<std::pair<double,double>> onset;
    std::deque<Mark> marks;
    std::string shown;
    void restart() {
        marks.clear();clock=0;first=true;paired=false;last_group=-1e9;
        shown.clear();onset.clear();last_activity=-1e9;opera=OperaDecoder{};++episode;
    }
    void observe(double time,double power,double noise,bool opera_bank=false) {
        if(power>0)last_seen=time;
        const double previous=level;
        level=std::max(level*.9999,power);
        bool present=power>std::max(.18*level,noise*40);
        bool rebased=false;
        if(!on&&!present&&power>noise*40) {
            if(stable_power&&std::abs(power-candidate_power)<=.15*std::max(power,candidate_power))++stable_power;
            else {stable_power=1;candidate_at=time;}
            candidate_power=power;
            // A new, steady tone may be much weaker than the previous one.
            // Restart from its observed onset instead of retaining an old
            // gain reference for minutes. Falling FFT tails fail stability.
            if(stable_power>=3) {
                restart();first=false;level=power;present=true;rebased=true;
                if(opera_bank) {
                    // The new owner has no earlier gate state. Replay the
                    // two strong, stable observations that established this
                    // onset before delivering the current 128 ms hop.
                    const double hop=(time-candidate_at)/2;
                    (void)opera.observe(candidate_at,true);
                    (void)opera.observe(candidate_at+hop,true);
                }
            }
        } else stable_power=0;
        if(present&&!on&&!marks.empty()) {
            double largest=0;
            for(const auto& mark:marks)largest=std::max(largest,mark.end-mark.begin);
            const double limit=std::max(30.,clock?12*clock:10*largest);
            if(time-std::max(marks.back().end,last_group)>limit) {
                restart();
            }
        }
        if(first&&marks.empty()&&(on||present)&&onset.size()<24) {
            onset.emplace_back(time,power);
        }
        if(present&&!on) {
            start=rebased?candidate_at:time;
            on=true;
        } else if(!present&&on) {
            if(time-start>.30) {
                marks.push_back({start,time});
                if(marks.size()>mark_limit) {marks.pop_front();shown.clear();}
            }
            on=false;first=false;onset.clear();
        }
        // The first FFT can contain only the leading edge of the first mark.
        // Revisit its stored onset as the actual tone level becomes known.
        if(on&&first&&level>previous&&!onset.empty()) {
            for(const auto& [at,value]:onset)if(value>.18*level) {start=at;break;}
        }
    }
};
struct Peak {double frequency,power;};
struct Pair {
    std::uint64_t low=0,high=0,low_episode=0,high_episode=0;
    std::string shown;
};
bool opera_timing(const Tone& tone) {
    if(tone.marks.size()<2)return false;
    const auto fits=[](double seconds) {
        return std::min(std::abs(seconds-8.192),std::abs(seconds-16.384))<=.65;
    };
    const auto& a=tone.marks[tone.marks.size()-2];
    const auto& b=tone.marks.back();
    return fits(a.end-a.begin)&&fits(b.end-b.begin)&&fits(b.begin-a.end);
}
struct Bank {
    std::size_t size,hop;
    double minimum_unit,minimum_shift,maximum_shift;
    std::vector<double> window,powers;
    std::vector<Tone> tones;
    std::vector<Pair> pairs;
    std::uint64_t next_id=0;
    Bank(std::size_t n,std::size_t step,double minimum,double lower,double upper)
        :size(n),hop(step),minimum_unit(minimum),minimum_shift(lower),maximum_shift(upper),
         window(n),powers(n/2) {
        for(std::size_t i=0;i<n;++i)window[i]=.5-.5*std::cos(tau*static_cast<double>(i)/static_cast<double>(n));
    }
};

double qrss_clock(const Tone& tone,double minimum,double hop_seconds) {
    if(tone.marks.size()<6)return 0;
    double best=std::numeric_limits<double>::infinity(),unit=0;
    for(const auto& origin:tone.marks)for(const double multiple:{1.,3.}) {
        const double u=(origin.end-origin.begin)/multiple;
        if(u<minimum||u>125.)continue;
        unsigned dots=0,dashes=0,count=0,bad=0;
        double error=0;
        for(std::size_t i=0;i<tone.marks.size();++i) {
            const auto& mark=tone.marks[i];
            const double duration=mark.end-mark.begin;
            const bool dash=duration>2*u;
            const double target=dash?3*u:u;
            const double delta=std::abs(duration-target)/target;
            ++(dash?dashes:dots);++count;
            error+=delta*delta;
            if(delta>.22+hop_seconds/u)++bad;
            if(i) {
                const double gap=mark.begin-tone.marks[i-1].end;
                if(gap>9*u)continue;
                const double ratio=gap/u;
                const double closest=ratio<2?1.:ratio<5?3.:7.;
                const double deviation=std::abs(gap-closest*u)/(closest*u);
                error+=deviation*deviation;++count;
                if(deviation>.28+hop_seconds/u)++bad;
            }
        }
        const double score=error/count;
        if(dots>=2&&dashes>=2&&bad==0&&score<.0225&&score<best) {best=score;unit=u;}
    }
    return unit;
}
std::string qrss_text(const Tone& tone,double time) {
    std::string text,sequence;
    const auto emit=[&] {
        if(!sequence.empty()) {text+=detail::morse_letter(sequence);sequence.clear();}
    };
    for(std::size_t i=0;i<tone.marks.size();++i) {
        const auto& mark=tone.marks[i];
        const double duration=mark.end-mark.begin;
        const double target=duration>2*tone.clock?3*tone.clock:tone.clock;
        if(std::abs(duration-target)>.28*target)return {};
        if(i) {
            const double gap=mark.begin-tone.marks[i-1].end;
            if(gap>=2*tone.clock)emit();
            if(gap>=5*tone.clock&&!text.empty()&&text.back()!=' ')text+=' ';
        }
        if(sequence.size()<8)sequence+=(duration>2*tone.clock?'-':'.');
        else sequence="?";
    }
    const double next=tone.on?tone.start:time;
    if(!tone.marks.empty()&&next-tone.marks.back().end>=2*tone.clock)emit();
    return text;
}
struct Element {double begin,end;bool high;};
struct DfcwResult {double unit=0;std::string text,reverse;};
double overlap(const Tone& tone,double begin,double end,double time) {
    double covered=0;
    for(const auto& mark:tone.marks)covered+=std::max(0.,std::min(end,mark.end)-std::max(begin,mark.begin));
    if(tone.on)covered+=std::max(0.,std::min(end,time)-std::max(begin,tone.start));
    return covered;
}
DfcwResult fskcw_text(const Tone& low,const Tone& high,double time,double hop_seconds) {
    DfcwResult result;
    const auto read=[&](const Tone& key,const Tone& rest,std::string& text) {
        if(!key.clock||key.marks.size()<6||rest.marks.size()<3)return;
        const double unit=key.clock;
        for(std::size_t i=0;i<key.marks.size();++i) {
            const auto& mark=key.marks[i];
            const double guard=std::min(.25*unit,2*hop_seconds);
            const double width=mark.end-mark.begin-2*guard;
            if(width<=0||overlap(rest,mark.begin+guard,mark.end-guard,time)>.2*width)return;
            if(!i)continue;
            const double begin=key.marks[i-1].end+guard,end=mark.begin-guard;
            if(end<=begin||overlap(rest,begin,end,time)<.8*(end-begin))return;
        }
        result.unit=unit;
        text=qrss_text(key,time);
    };
    read(high,low,result.text);read(low,high,result.reverse);
    return result;
}
DfcwResult dfcw_text(const Tone& low,const Tone& high,double time,double minimum,double hop_seconds) {
    if(low.marks.size()<2||high.marks.size()<2)return {};
    std::vector<Element> elements;
    elements.reserve(low.marks.size()+high.marks.size());
    for(const auto& m:low.marks)elements.push_back({m.begin,m.end,false});
    for(const auto& m:high.marks)elements.push_back({m.begin,m.end,true});
    std::sort(elements.begin(),elements.end(),[](const auto& a,const auto& b){return a.begin<b.begin;});
    if(elements.size()<6)return {};
    std::vector<double> lengths;
    for(const auto& e:elements)lengths.push_back(e.end-e.begin);
    std::sort(lengths.begin(),lengths.end());
    const double unit=lengths[lengths.size()/2];
    if(unit<minimum||unit>125.)return {};
    unsigned changes=0,short_gaps=0,long_gaps=0;
    for(std::size_t i=0;i<elements.size();++i) {
        const auto& e=elements[i];
        if(std::abs(e.end-e.begin-unit)>.22*unit+hop_seconds)return {};
        if(!i)continue;
        const auto& previous=elements[i-1];
        const double gap=e.begin-previous.end;
        if(gap<.13*unit-hop_seconds)return {}; // Simultaneous carriers are not DFCW.
        if(gap>.65*unit)++long_gaps;
        else if(gap>.13*unit&&gap<.58*unit)++short_gaps;
        else return {};
        changes+=e.high!=previous.high;
    }
    // Require character boundaries as well as alternate keyed tones. Pure FSK
    // or a continuous pair can establish activity without establishing Morse.
    if(changes<3||!short_gaps||!long_gaps)return {};
    DfcwResult result{unit,{},{}};
    std::string sequence,reverse;
    const auto emit=[&] {
        if(!sequence.empty()) {
            result.text+=detail::morse_letter(sequence);
            result.reverse+=detail::morse_letter(reverse);
            sequence.clear();reverse.clear();
        }
    };
    for(std::size_t i=0;i<elements.size();++i) {
        if(i) {
            const double gap=elements[i].begin-elements[i-1].end;
            if(gap>.65*unit)emit();
            if(gap>2*unit&&!result.text.empty()) {result.text+=' ';result.reverse+=' ';}
        }
        if(sequence.size()>=8)return {};
        sequence+=elements[i].high?'-':'.';
        reverse+=elements[i].high?'.':'-';
    }
    const double next=low.on?low.start:high.on?high.start:time;
    if(next-elements.back().end>.65*unit)emit();
    return result;
}
bool readable(std::string_view text) {
    unsigned letters=0,unknown=0;
    for(char c:text) {
        if(c=='?')++unknown;
        else if(c!=' ')++letters;
    }
    return letters>=2&&unknown==0;
}
std::string tail(std::string text) {
    if(text.size()>48)text.erase(0,text.size()-48);
    return text;
}
}

struct LowferDecoder::Impl {
    struct Classified {double center,width,last,unit;bool pair;};
    struct Label {double center,last,hold;std::string payload;};
    Callback announce;
    WsprDecoder wspr;
    std::array<float,pcm_capacity> pcm{};
    std::vector<Complex> scratch=std::vector<Complex>(pcm_capacity);
    // These transforms are shared by all slow-carrier hypotheses. The long
    // aperture resolves close DFCW tones while retaining a bounded PCM ring.
    std::array<Bank,3> banks{{
        {4096,1024,.75,3.,12.},
        {8192,2048,2.,1.5,3.5},
        {65536,8192,20.,.25,1.6}
    }};
    std::uint64_t samples=0;
    std::deque<Classified> classified;
    std::deque<Label> emitted;
    std::array<double,16> activity{};
    double last_activity=-1e9;
    explicit Impl(Callback callback):announce(std::move(callback)),wspr(announce) {activity.fill(-1e9);}

    void remember(double center,double width,double time,double unit,bool pair=false) {
        for(auto& old:classified)if(std::abs(old.center-center)<std::max(1.,width)) {
            old={center,width,time,unit,pair};return;
        }
        classified.push_back({center,width,time,unit,pair});
        if(classified.size()>48)classified.pop_front();
    }
    bool known(double frequency,double time) const {
        return std::any_of(classified.begin(),classified.end(),[&](const auto& item) {
            return std::abs(item.center-frequency)<=item.width&&time-item.last<std::max(30.,12*item.unit);
        });
    }
    bool paired(double frequency,double time) const {
        return std::any_of(classified.begin(),classified.end(),[&](const auto& item) {
            return item.pair&&std::abs(item.center-frequency)<=item.width&&
                   time-item.last<std::max(30.,12*item.unit);
        });
    }
    void publish(double frequency,double time,double unit,std::string payload,std::string_view label) {
        for(auto& old:emitted)if(std::abs(old.center-frequency)<.5) {
            const bool repeated=old.payload==payload&&time-old.last<old.hold;
            old={frequency,time,std::max(30.,12*unit),std::move(payload)};
            if(!repeated&&announce)announce(frequency,label);
            return;
        }
        emitted.push_back({frequency,time,std::max(30.,12*unit),std::move(payload)});
        if(emitted.size()>48)emitted.pop_front();
        if(announce)announce(frequency,label);
    }
    bool activity_allowed(double frequency,double time) {
        const auto band=static_cast<std::size_t>(frequency/250.);
        if(band>=activity.size()||time-activity[band]<60||time-last_activity<2)return false;
        activity[band]=last_activity=time;return true;
    }

    void analyse(Bank& bank) {
        const double bin_hz=static_cast<double>(sample_rate)/static_cast<double>(bank.size);
        const double hop_seconds=static_cast<double>(bank.hop)/sample_rate;
        const double time=(static_cast<double>(samples)-static_cast<double>(bank.size)/2)/sample_rate;
        auto values=std::span(scratch).first(bank.size);
        for(std::size_t i=0;i<bank.size;++i)
            values[i]=static_cast<double>(pcm[(samples-bank.size+i)&(pcm_capacity-1)])*bank.window[i];
        transform(values);
        for(std::size_t i=0;i<bank.powers.size();++i)bank.powers[i]=std::norm(values[i]);
        auto ordered=bank.powers;
        std::nth_element(ordered.begin()+1,ordered.begin()+static_cast<std::ptrdiff_t>(ordered.size()/2),ordered.end());
        const double noise=std::max(ordered[ordered.size()/2],
            1e-12*static_cast<double>(bank.size)*static_cast<double>(bank.size));
        const auto begin=static_cast<std::size_t>(std::ceil(80./bin_hz));
        const auto end=static_cast<std::size_t>(std::floor(3900./bin_hz));
        std::vector<Peak> peaks;
        for(std::size_t i=begin;i<=end&&i+16<bank.powers.size();++i) {
            const double power=bank.powers[i];
            if(power<=noise*40||power<=bank.powers[i-1]||power<bank.powers[i+1])continue;
            const auto near_begin=i>16?i-16:0;
            const auto near_end=std::min(i+17,bank.powers.size());
            const double strongest=*std::max_element(bank.powers.begin()+static_cast<std::ptrdiff_t>(near_begin),
                                                      bank.powers.begin()+static_cast<std::ptrdiff_t>(near_end));
            if(power<strongest*.001)continue;
            double local=0;for(auto j=i-2;j<=i+2;++j)local+=bank.powers[j];
            if(power<(bank.size==65536?.35:.25)*local)continue;
            peaks.push_back({peak_frequency(bank.powers,i,bin_hz),power});
        }
        std::sort(peaks.begin(),peaks.end(),[](const auto& a,const auto& b){return a.power>b.power;});
        if(peaks.size()>32)peaks.resize(32);
        if(bank.size==4096||bank.size==65536) {
            std::array<double,32> frequencies{};
            for(std::size_t i=0;i<peaks.size();++i)frequencies[i]=peaks[i].frequency;
            wspr.spectrum(bank.size,std::span(frequencies).first(peaks.size()));
        }
        std::vector<bool> assigned(bank.tones.size(),false);
        const double radius=.55*bin_hz;
        for(const auto& peak:peaks) {
            auto found=bank.tones.size();double closest=radius;
            for(std::size_t i=0;i<bank.tones.size();++i)if(!assigned[i]) {
                const double distance=std::abs(peak.frequency-bank.tones[i].frequency);
                if(distance<closest) {closest=distance;found=i;}
            }
            if(found==bank.tones.size()) {
                if(std::any_of(bank.tones.begin(),bank.tones.end(),[&](const auto& t){return std::abs(t.frequency-peak.frequency)<1.1*radius;}))continue;
                if(bank.tones.size()==track_limit) {
                    // Opera-32 has ordinary 16.384-second gaps. A recent
                    // train of its 8.192/16.384-second marks and gaps keeps
                    // its carrier owner across that interval, while other
                    // speculative tracks remain eligible for replacement.
                    const auto protected_opera=[&](const Tone& tone) {
                        return bank.size==4096&&time-tone.last_seen<18&&opera_timing(tone);
                    };
                    auto stale=bank.tones.end();
                    for(auto it=bank.tones.begin();it!=bank.tones.end();++it)
                        if(!protected_opera(*it)&&(stale==bank.tones.end()||it->last_seen<stale->last_seen))stale=it;
                    if(stale==bank.tones.end())continue;
                    if(time-stale->last_seen<10) {
                        stale=bank.tones.end();
                        for(auto it=bank.tones.begin();it!=bank.tones.end();++it)
                            if(!it->paired&&it->shown.empty()&&!protected_opera(*it)&&
                               (stale==bank.tones.end()||it->level<stale->level))stale=it;
                        if(stale==bank.tones.end()||peak.power<4*stale->level)continue;
                    }
                    const auto index=static_cast<std::size_t>(stale-bank.tones.begin());
                    bank.tones.erase(stale);assigned.erase(assigned.begin()+static_cast<std::ptrdiff_t>(index));
                }
                Tone tone;tone.id=++bank.next_id;tone.frequency=peak.frequency;tone.level=peak.power;
                bank.tones.push_back(std::move(tone));assigned.push_back(false);found=bank.tones.size()-1;
            }
            auto& tone=bank.tones[found];
            tone.frequency=.95*tone.frequency+.05*peak.frequency;
            tone.observe(time,peak.power,noise,bank.size==4096);assigned[found]=true;
        }
        for(std::size_t i=0;i<bank.tones.size();++i)if(!assigned[i])bank.tones[i].observe(time,0,noise,bank.size==4096);
        if(bank.size==4096)for(auto& tone:bank.tones)
            if(const auto label=tone.opera.observe(time,tone.on);!label.empty()&&announce)announce(tone.frequency,label);
        std::erase_if(bank.tones,[&](const auto& t){return time-t.last_seen>1800.;});
        std::erase_if(bank.pairs,[&](const auto& pair) {
            return std::none_of(bank.tones.begin(),bank.tones.end(),[&](const auto& t){return t.id==pair.low&&t.episode==pair.low_episode;})||
                   std::none_of(bank.tones.begin(),bank.tones.end(),[&](const auto& t){return t.id==pair.high&&t.episode==pair.high_episode;});
        });
        for(auto& tone:bank.tones)tone.paired=false;
        for(auto& tone:bank.tones)if(!tone.clock)
            tone.clock=qrss_clock(tone,bank.minimum_unit,hop_seconds);
        // Pairing checks both exclusivity and character spacing. The coding
        // has no checksum or station identity, so polarity stays explicit.
        for(std::size_t i=0;i<bank.tones.size();++i)for(std::size_t j=i+1;j<bank.tones.size();++j) {
            auto* low=&bank.tones[i];auto* high=&bank.tones[j];
            if(low->frequency>high->frequency)std::swap(low,high);
            const double shift=high->frequency-low->frequency;
            if(shift<bank.minimum_shift||shift>bank.maximum_shift)continue;
            auto decoded=fskcw_text(*low,*high,time,hop_seconds);
            const bool fskcw=decoded.unit!=0;
            if(!fskcw)decoded=dfcw_text(*low,*high,time,bank.minimum_unit,hop_seconds);
            if(!decoded.unit)continue;
            low->paired=high->paired=true;
            low->last_group=high->last_group=std::max(low->last_seen,high->last_seen);
            remember((low->frequency+high->frequency)/2,shift/2+2,
                     std::max(low->last_seen,high->last_seen),decoded.unit,true);
            if(!readable(decoded.text)&&!readable(decoded.reverse))continue;
            auto pair=std::find_if(bank.pairs.begin(),bank.pairs.end(),[&](const auto& p){return p.low==low->id&&p.high==high->id;});
            if(pair==bank.pairs.end()) {
                bank.pairs.push_back({low->id,high->id,low->episode,high->episode,{}});pair=bank.pairs.end()-1;
            }
            const bool reverse_first=!readable(decoded.text)&&readable(decoded.reverse);
            const std::string high_name=fskcw?" high=key ":" high=dash ";
            const std::string low_name=fskcw?" low=key ":" high=dot ";
            std::string label=(fskcw?"FSK/CW":"DFCW")+speed(decoded.unit)+(reverse_first?low_name:high_name)+
                tail(reverse_first?decoded.reverse:decoded.text);
            const auto& alternative=reverse_first?decoded.text:decoded.reverse;
            if(!alternative.empty()&&decoded.reverse!=decoded.text)
                label+=" or"+(reverse_first?high_name:low_name)+tail(reverse_first?decoded.text:decoded.reverse);
            if(label!=pair->shown) {
                pair->shown=label;
                publish((low->frequency+high->frequency)/2,std::max(low->last_seen,high->last_seen),
                        decoded.unit,(fskcw?"F:":"D:")+decoded.text+"|"+decoded.reverse,label);
            }
        }
        for(auto& tone:bank.tones) {
            if(tone.paired||paired(tone.frequency,time))continue;
            if(tone.clock) {
                const auto text=qrss_text(tone,time);
                if(readable(text)) {
                    remember(tone.frequency,2,tone.last_seen,tone.clock);
                    const std::string label="QRSS"+speed(tone.clock)+" "+tail(text);
                    if(label!=tone.shown) {
                        tone.shown=label;
                        publish(tone.frequency,tone.last_seen,tone.clock,"Q:"+text,label);
                    }
                }
            }
            const bool fresh=tone.on||(!tone.marks.empty()&&time-tone.marks.back().end<=hop_seconds);
            if(bank.size==4096&&fresh&&tone.shown.empty()&&!known(tone.frequency,time)&&time-tone.last_activity>=30&&
               ((tone.on&&time-tone.start>=10)||tone.marks.size()>=3)) {
                bool slow=true;for(const auto& mark:tone.marks)if(mark.end-mark.begin<.7)slow=false;
                if(slow&&activity_allowed(tone.frequency,time)) {
                    tone.last_activity=time;
                    if(announce)announce(tone.frequency,tone.marks.size()>=3?"Slow keyed carrier - unclassified":"Slow carrier - unclassified");
                }
            }
        }
    }
    void push(std::span<const float> input) {
        for(float value:input) {
            pcm[samples&(pcm_capacity-1)]=std::isfinite(value)?value:0.f;
            ++samples;
            for(auto& bank:banks)if(samples>=bank.size&&samples%bank.hop==0)analyse(bank);
        }
    }
};
LowferDecoder::LowferDecoder(Callback callback):impl_(std::make_unique<Impl>(std::move(callback))) {}
LowferDecoder::~LowferDecoder()=default;
void LowferDecoder::push(std::span<const float> pcm) {impl_->push(pcm);}
}
