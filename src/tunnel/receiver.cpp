#include "datapump/tunnel/receiver.hpp"
#include "datapump/execution.hpp"
#include "datapump/execution_resources.hpp"
#include "../search_fft.hpp"
#include "../fsk_history.hpp"
#include "sideband.hpp"
#include "page_modulation.hpp"
#include "repeated.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <complex>
#include <limits>
#include <memory>
#include <exception>
#include <mutex>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace datapump::tunnel {
namespace {
using Complex=std::complex<float>;
constexpr double tau=2.*std::numbers::pi;
constexpr std::size_t candidate_limit=12;
inline constexpr unsigned projection_words=34;
using Powers=std::array<Complex,projection_words>;
using Character=std::array<Complex,samples_per_character>;
struct Templates {
    std::array<Character,projection_words> words;
    std::array<Complex,projection_words> advances;
    explicit Templates(bool mark) {
        const auto alphabet=payload_alphabet();
        for(unsigned i=0;i<projection_words;++i) {
            const auto c=i<32?alphabet[i]:binary_alphabet()[i-32];
            words[i]=character_baseband(c,mark);
            bool level=mark;unsigned spaces=0;
            for(unsigned b=0;b<8;++b) {
                if(!((c>>b)&1u))level=!level;
                spaces+=!level;
            }
            advances[i]=std::polar(1.f,static_cast<float>(tau*5.*spaces/6.));
        }
    }
};
const Templates& templates(bool mark) {
    static const Templates low(false),high(true);
    return mark?high:low;
}
struct Candidate {std::size_t start;bool mark;float score;bool carrier_peak=false;};
struct Projection {
    std::vector<Powers> rows;
    std::vector<double> row_energy;
    double energy=0.;
    std::vector<std::array<Complex,2>> holds;
};

// In '<' and '{' the two possible five-bit holds start one native bit
// apart. Their polarity reverses with the incoming NRZI line state.
// Integrate the entire hold before squaring. The other bins are spaced
// by one reciprocal aperture (240 Hz), relative to the actual tone.
// Matrix's robust row scale bounds the influence of a single loud line.
// The filtered sideband need not be white, so this is relative evidence,
// never a false-alarm probability.
Complex held_tone(std::span<const float> x,bool mark) {
    constexpr unsigned length=5*samples_per_bit;
    static const auto bins=[] {
        std::array<std::array<std::array<Complex,length>,9>,2> bank{};
        for(unsigned tone=0;tone<2;++tone) {
            const double hz=tone?1200.:2200.;
            const int first=tone?-2:-6;
            unsigned at=1;
            for(int k=first;k<=first+8;++k) {
                auto& bin=bank[tone][k?at++:0];
                for(unsigned i=0;i<length;++i)
                    bin[i]=std::polar(1.f,float(-tau*i*(hz/sample_rate+double(k)/length)));
            }
        }
        return bank;
    }();
    Complex center{};
    std::array<double,9> powers{};
    for(unsigned k=0;k<powers.size();++k) {
        Complex sum{};
        for(unsigned n=0;n<length;++n)sum+=x[n]*bins[mark][k][n];
        if(!k)center=sum;
        powers[k]=std::norm(sum);
    }
    if(!powers[0])return {};
    const modem::detail::CoherentRowScale scale(std::span<double>{powers}.subspan(1));
    return center*float(std::sqrt(scale.bounded_power(powers[0])/powers[0]));
}

Projection project(std::span<const float> pcm,std::size_t first,std::size_t count,bool mark,bool binary=false,bool ssb=false) {
    const auto& bank=templates(mark);
    Projection result;
    result.rows.resize(count);result.row_energy.resize(count);
    if(ssb)result.holds.resize(count);
    for(std::size_t row=0;row<count;++row) {
        const auto input=pcm.subspan(first+row*samples_per_character,samples_per_character);
        for(float x:input)result.row_energy[row]+=double(x)*x;
        result.energy+=result.row_energy[row];
        auto& out=result.rows[row];
        if(ssb) {
            result.holds[row]={held_tone(input.subspan(samples_per_bit),mark),
                                    held_tone(input.subspan(2*samples_per_bit),!mark)};
        }
        for(unsigned letter=binary?32:0;letter<(binary?projection_words:32);++letter) {
            float real=0,imag=0;
            const auto& waveform=bank.words[letter];
            for(unsigned i=0;i<samples_per_character;++i) {
                real+=input[i]*waveform[i].real();imag-=input[i]*waveform[i].imag();
            }
            out[letter]={real,imag};
        }
    }
    return result;
}
unsigned letter_index(std::uint8_t c) {
    const auto a=payload_alphabet();
    const auto it=std::find(a.begin(),a.end(),c);
    return static_cast<unsigned>(it-a.begin());
}
std::vector<Complex> sync_wave(bool mark,unsigned divider,bool page) {
    const auto sync=payload_sync(divider,page);
    std::vector<Complex> result;
    result.reserve(sync.size()*samples_per_character);
    Complex phase{1,0};
    for(auto c:sync) {
        const auto wave=character_baseband(c,mark);
        for(auto x:wave)result.push_back(x*phase);
        bool level=mark;unsigned spaces=0;
        for(unsigned b=0;b<8;++b){if(!((c>>b)&1u))level=!level;spaces+=!level;}
        phase*=std::polar(1.f,static_cast<float>(tau*5.*spaces/6.));
    }
    return result;
}
std::vector<Candidate> locate(std::span<const float> pcm,std::size_t length,unsigned divider,const Search& search,std::stop_token stop) {
    namespace fft=modem::detail::search_fft;
    const auto size=std::bit_ceil(pcm.size());
    const fft::FloatPlan plan(size,stop);
    std::vector<Complex> spectrum(size);
    for(std::size_t i=0;i<pcm.size();++i)spectrum[i]={pcm[i],0};
    fft::fft(spectrum,false,plan,stop);
    std::vector<double> energy(pcm.size()+1);
    for(std::size_t i=0;i<pcm.size();++i)energy[i+1]=energy[i]+double(pcm[i])*pcm[i];
    // A steady audio line can correlate with the common Fourier terms of
    // every legal byte. It has no modulation support. Require energy away
    // from its seven-bin neighborhood before admitting a payload search.
    const auto low=std::max<std::size_t>(4,700*size/sample_rate);
    const auto high=std::min<std::size_t>(size/2-4,2700*size/sample_rate);
    std::size_t peak=low;
    for(auto i=low+1;i<=high;++i)if(std::norm(spectrum[i])>std::norm(spectrum[peak]))peak=i;
    double line=0.;
    for(auto i=peak-3;i<=peak+3;++i)line+=std::norm(spectrum[i]);
    if(2.*line>.90*size*energy.back())return {};
    std::vector<Candidate> choices;
    for(bool mark:{false,true}) {
        if(stop.stop_requested())return {};
        const auto sync=sync_wave(mark,divider,search.page);
        // Long pilots gain acquisition energy but a few Hz can nearly
        // cancel the integral. Search frequency as well as arrival time.
        // Max-pool the frequency bins before peak selection so one arrival
        // cannot consume the candidate budget. A coded page can nominate a
        // weaker peak because admission also requires the entire coded body.
        const bool coded=coded_page(divider,search.page);
        const unsigned side=(divider==100||coded)?unsigned(std::ceil(search.frequency_radius_hz/2.)):0;
        const float sync_floor=coded&&search.minimum_sync==Search{}.minimum_sync?
            .60f*search.minimum_sync:search.minimum_sync;
        const auto cutoff=sync_floor*sync_characters/sync_length(divider,search.page);
        std::vector<float> scores(pcm.size()-sync.size()+1);
        std::vector<Complex> kernel(size);
        for(int bin=-int(side);bin<=int(side);++bin) {
            if(stop.stop_requested())return {};
            std::fill(kernel.begin()+sync.size(),kernel.end(),Complex{});
            if(bin==0)std::copy(sync.begin(),sync.end(),kernel.begin());
            else {
                const auto step=tau*bin*search.frequency_radius_hz/(sample_rate*side);
                for(std::size_t n=0;n<sync.size();++n)
                    kernel[n]=sync[n]*std::polar(1.f,float(step*n));
            }
            fft::fft(kernel,false,plan,stop);
            for(std::size_t i=0;i<size;++i)kernel[i]=spectrum[i]*std::conj(kernel[i]);
            fft::fft(kernel,true,plan,stop);
            for(std::size_t i=0;i<scores.size();++i)
                scores[i]=std::max(scores[i],std::norm(kernel[i]));
        }
        std::vector<Candidate> peaks;
        for(std::size_t i=0;i+sync.size()<=pcm.size();++i) {
            const double power=energy[i+sync.size()]-energy[i];
            if(power<1e-16)continue;
            const auto score=static_cast<float>(2.*scores[i]/(sync.size()*power));
            if(score<cutoff)continue;
            if(peaks.empty()||i-peaks.back().start>samples_per_bit*2)peaks.push_back({i,mark,score});
            else if(score>peaks.back().score)peaks.back()={i,mark,score};
        }
        std::ranges::sort(peaks,[](auto a,auto b){return a.score>b.score;});
        if(coded) {
            // An incomplete arrival can veto a sidelobe but cannot be
            // decoded yet. Don't let ineligible peaks exhaust the shortlist
            // while only the first fraction of the history could fit.
            unsigned complete=0,incomplete=0;
            for(const auto& peak:peaks) {
                auto& kept=peak.start+length<=pcm.size()?complete:incomplete;
                if(kept<candidate_limit){choices.push_back(peak);++kept;}
                if(complete==candidate_limit&&incomplete==candidate_limit)break;
            }
            continue;
        }
        if(peaks.size()>candidate_limit)peaks.resize(candidate_limit);
        choices.insert(choices.end(),peaks.begin(),peaks.end());
    }
    std::ranges::sort(choices,[](auto a,auto b){return a.score>b.score;});
    std::vector<Candidate> complete;
    for(const auto c:choices) {
        if(c.start+length>pcm.size())continue;
        // Retain a strong internal sync even before the fixed ciphertext
        // extent has arrived. Otherwise an earlier weak sidelobe can be
        // mistaken for a complete stripe and discard the real beginning.
        // Only overlapping incomplete candidates veto that weak alias.
        if(std::ranges::any_of(choices,[&](auto other) {
            return other.start>c.start&&other.start-c.start<length&&
                   other.start+length>pcm.size()&&other.score>2*c.score;
        }))continue;
        complete.push_back(c);
        if(complete.size()==candidate_limit)break;
    }
    return complete;
}
struct IdentityCode {
    std::array<std::uint8_t,identity_length(100)> letters{};
    std::array<Complex,identity_length(100)> phase{};
};
std::span<const IdentityCode> identity_codes(bool mark,unsigned divider,bool page) {
    constexpr unsigned ordinals=maximum_ordinal+1;
    constexpr unsigned bulk=4*ordinals;
    constexpr unsigned pages=page_record_bytes/2;
    static_assert(pages==page_coded_bytes/4);
    const auto make=[](bool state) {
        auto result=std::make_unique<std::array<IdentityCode,bulk+2*pages>>();
        const auto& bank=templates(state);
        for(unsigned i=0;i<result->size();++i) {
            auto& code=(*result)[i];
            const auto symbols=i<bulk?ordinal_symbols(i%ordinals,i/ordinals):
                ordinal_symbols((i-bulk)%pages,0,i<bulk+pages?50:100);
            Complex phase{1,0};
            for(unsigned j=0;j<symbols.size();++j) {
                const auto letter=letter_index(symbols[j]);
                code.letters[j]=static_cast<std::uint8_t>(letter);code.phase[j]=std::conj(phase);
                phase*=bank.advances[letter];
            }
        }
        return result;
    };
    static const auto low=make(false),high=make(true);
    const std::span<const IdentityCode> codes=mark?*high:*low;
    if(coded_page(divider,page))return codes.subspan(divider==50?bulk:bulk+pages,pages);
    return codes.first(bulk);
}
struct Ordinal {
    unsigned ordinal=0,slot=0;
    float score=0,second=0;
    double frequency=0;
    Complex body_phase{1,0};
    float amplitude=0;
    std::array<Complex,payload_header_characters(100,true)> header{};
    unsigned known=0;
};
Ordinal identity(const Projection& p,unsigned divider,bool page,bool mark,double radius,
                 std::span<const float> pilot,std::stop_token stop) {
    const auto canonical=identity_extent(divider,page)/stripe_bytes(divider,page);
    const auto count=canonical*(divider==5?2:1);
    const auto codes=identity_codes(mark,divider,page);
    const auto& bank=templates(mark);
    Ordinal result;
    if(p.energy<1e-16)return result;
    // Carry training phase into the identity bank. For a coded page,
    // compare whole headers across frequency first, then subtract the
    // strongest pilot-only score from both winners. Subtracting a different
    // pilot at every bin can reward a false identity at a pilot null.
    std::array<Complex,sync_length(100,true)> training{};
    const auto trained=pilot.size()/samples_per_character;
    if(trained) {
        const auto symbols=payload_sync(divider,page);
        Complex phase{1,0};
        // The fixed "{{D" introducer is outside the indexed alphabet.
        for(std::size_t i=symbols.size();i-- > 3;) {
            const auto symbol=letter_index(symbols[i]);
            phase*=bank.advances[symbol];
            Complex matched{};
            for(unsigned n=0;n<samples_per_character;++n)
                matched+=pilot[i*samples_per_character+n]*std::conj(bank.words[symbol][n]);
            training[i]=matched*phase;
        }
    }
    const bool coded=coded_page(divider,page);
    float peak_reference=0;
    const auto normalization=(identity_length(divider,page)+(trained?2*(trained-3):0))*
                             samples_per_character*p.energy;
    // Half-Hz sampling is sufficient for the protected identity bank.
    const int steps=static_cast<int>(std::ceil(radius*2));
    for(int step=-steps;step<=steps;++step) {
        const double f=steps?radius*step/steps:0.;
        Complex reference{};
        for(unsigned i=0;i<trained;++i)
            reference+=training[i]*std::polar(1.f,float(tau*f*(trained-i)*samples_per_character/sample_rate));
        if(coded)peak_reference=std::max(peak_reference,std::norm(reference));
        std::array<Complex,identity_length(100)> shifted{};
        for(unsigned j=0;j<shifted.size();++j)
            shifted[j]=std::polar(1.f,static_cast<float>(-tau*f*j*samples_per_character/sample_rate));
        for(unsigned slot=0;slot<(page?1u:4u);++slot)for(unsigned ordinal=0;ordinal<count;++ordinal) {
            if(stop.stop_requested())return {};
            const auto& code=codes[slot*(maximum_ordinal+1)+ordinal];
            Complex sum{};
            for(unsigned j=0;j<identity_length(divider,page);++j)
                sum+=p.rows[j][code.letters[j]]*code.phase[j]*shifted[j];
            const auto score=static_cast<float>(2.*(std::norm(sum+reference)-(coded?0.f:std::norm(reference)))/normalization);
            if(score>result.score) {
                // Adjacent frequency hypotheses for the same identity
                // are refinements, never independent competing codewords.
                const bool different=ordinal!=result.ordinal||slot!=result.slot;
                if(different)result.second=result.score;
                result.ordinal=ordinal;result.slot=slot;result.score=score;result.frequency=f;
                result.amplitude=2*std::abs(sum)/(identity_length(divider,page)*samples_per_character);
                Complex end{1,0};
                for(unsigned j=0;j<identity_length(divider,page);++j)end*=bank.advances[code.letters[j]];
                const auto carrier=sum+reference;
                result.body_phase=carrier/std::max(1e-20f,std::abs(carrier))*end*
                    std::polar(1.f,static_cast<float>(tau*f*identity_length(divider,page)*samples_per_character/sample_rate));
            } else if((ordinal!=result.ordinal||slot!=result.slot)&&score>result.second)result.second=score;
        }
    }
    if(coded) {
        const auto floor=static_cast<float>(2.*peak_reference/normalization);
        result.score=std::max(0.f,result.score-floor);
        result.second=std::max(0.f,result.second-floor);
    }
    if(coded&&result.score>0) {
        // Refine the winning header to eighth-Hz spacing. Preserve the
        // per-character projections in reverse time order relative to
        // the end of training for joint header/body motion scoring.
        const auto& code=codes[result.ordinal];
        const auto count=identity_length(divider,true);
        constexpr double dt=double(samples_per_character)/sample_rate;
        Complex end{1,0};
        for(unsigned j=0;j<count;++j)end*=bank.advances[code.letters[j]];
        const double center=result.frequency;
        float peak=0;
        for(int bin=-5;bin<=5;++bin) {
            const double f=center+.125*bin;
            if(std::abs(f)>radius+1e-9)continue;
            const auto step=std::polar(1.f,float(tau*f*dt));
            Complex sum{},phase{1,0};
            for(unsigned j=count;j-- >0;) {
                phase*=step;
                sum+=p.rows[j][code.letters[j]]*code.phase[j]*phase;
            }
            for(unsigned j=trained;j-- >3;) {
                phase*=step;
                sum+=training[j]*phase;
            }
            if(std::norm(sum)>peak) {
                peak=std::norm(sum);
                result.frequency=f;
                result.body_phase=sum*(end/std::sqrt(peak));
                auto offset=std::conj(sum)/std::sqrt(peak);
                result.known=0;
                for(unsigned j=count;j-- >0;) {
                    offset*=step;
                    result.header[result.known++]=p.rows[j][code.letters[j]]*code.phase[j]*offset;
                }
                for(unsigned j=trained;j-- >3;) {
                    offset*=step;
                    result.header[result.known++]=training[j]*offset;
                }
            }
        }
    }
    return result;
}
struct Data {
    std::vector<std::uint8_t> bytes;
    std::vector<float> quality;
    float score=0,confidence=0;
    double frequency=0;
};
// A twelve-bit Walsh score bank per lane. For each shared byte,
// maximize the four local bits independently. Keeping the runner-up in
// each lane gives the exact nearest competing *pair*, including another
// path with the same state. No 65,536-entry table or byte hard slicing.
using Lane=std::array<float,page_modulation::lane_size>;
struct PairPeak {
    float score=-std::numeric_limits<float>::infinity(),next=score;
    unsigned a=0,b=0;
};
// Store 256 shared nibble pairs contiguously for each local nibble.
// Permute the butterfly strides in the same way, so each score keeps
// exactly the original floating-point operation order.
constexpr unsigned lane_index(unsigned word) {
    return (word>>4)|((word&15u)<<8);
}
void transform(Lane& v) {
    for(unsigned bit=1;bit<v.size();bit*=2) {
        const auto step=lane_index(bit);
        for(unsigned start=0;start<v.size();start+=2*step)
            for(unsigned i=start;i<start+step;++i) {
                const auto u=v[i],w=v[i+step];
                v[i]=u+w;v[i+step]=u-w;
            }
    }
}
struct Maxima {
    std::array<float,256> first,second;
    explicit Maxima(const Lane& v) {
        std::copy_n(v.begin(),256,first.begin());
        second.fill(-std::numeric_limits<float>::infinity());
        for(unsigned base=256;base<v.size();base+=256)
            for(unsigned i=0;i<256;++i) {
                const auto x=v[base+i];
                second[i]=std::max(second[i],std::min(first[i],x));
                first[i]=std::max(first[i],x);
            }
    }
    unsigned nibble(const Lane& v,unsigned i) const {
        for(unsigned j=0;j<15;++j)if(v[256*j+i]==first[i])return j;
        return 15;
    }
};
PairPeak page_pair(const Lane& a,const Lane& b) {
    const Maxima x(a),y(b);
    PairPeak best;
    unsigned selected=0;
    for(unsigned i=0;i<256;++i) {
        const auto metric=x.first[i]+y.first[i];
        if(metric>best.score) {
            best.next=std::max({best.score,x.second[i]+y.first[i],x.first[i]+y.second[i]});
            best.score=metric;
            selected=i;
        } else best.next=std::max(best.next,metric);
    }
    best.a=((selected&15u)<<4)|x.nibble(a,selected);
    best.b=(selected&240u)|y.nibble(b,selected);
    return best;
}

Data page_data(const Projection& p,unsigned divider,bool mark,const Ordinal& code,
               const Search& search,std::stop_token stop) {
    Data best;
    if(p.energy<1e-16)return best;
    const auto lanes=stripe_bytes(divider,true);
    const auto count=p.rows.size();
    const auto advance=templates(mark).advances[32];
    constexpr double dt=double(samples_per_character)/sample_rate;
    const double anchor=.5*(payload_header_characters(divider,true)-3)*dt;
    const int steps=search.intensive?8:0;
    const int curves=search.ssb&&search.intensive?6:0;
    const auto scale=static_cast<float>(std::sqrt(lanes*.5/p.energy));
    std::vector<Lane> scores(lanes);
    float best_metric=-std::numeric_limits<float>::infinity();
    std::array<float,2> rival{};
    rival.fill(best_metric);
    for(int path=0;path<=curves;++path) {
        const double slew=double((path+1)/2)*(path%2?-1.:1.);
        for(int bin=-steps;bin<=steps;++bin) {
            if(stop.stop_requested())return {};
            const double f=code.frequency+bin*.125;
            if(std::abs(f)>search.frequency_radius_hz+1e-9)continue;
            for(std::size_t lane=0;lane<lanes;++lane)scores[lane].fill(0);
            // For start/end signs s,t the complex template is exactly
            // s*(w0+w1)/2 + t*(w0-w1)/2. Accumulate both contributions
            // to each boundary before comparing any bit hypotheses.
            auto phase=std::conj(code.body_phase);
            float previous=0,constant=0;
            for(std::size_t i=0;i<count;++i) {
                const double t=dt*i;
                const auto rotate=phase*std::polar(1.f,float(-tau*((f-code.frequency)*anchor+
                    f*t+.5*slew*(anchor+t)*(anchor+t))));
                const auto x=(p.rows[i][32]*rotate).real()*.5f;
                const auto y=(p.rows[i][33]*rotate).real()*.5f;
                if(i==0)constant=x+y;
                else {
                    const auto at=i-1;
                    scores[at%lanes][lane_index(page_modulation::masks[at%2][at/lanes])]+=
                        (page_modulation::polarity(at)?-1.f:1.f)*(previous+x+y);
                }
                previous=x-y;
                phase*=std::conj(advance);
            }
            scores[lanes-1][lane_index(page_modulation::masks[1][count/lanes-1])]+=
                page_modulation::polarity(count-1)?-previous:previous;
            for(auto& lane:scores)transform(lane);
            float metric=constant;
            std::array<PairPeak,2> pairs;
            for(std::size_t i=0;i<lanes/2;++i) {
                pairs[i]=page_pair(scores[2*i],scores[2*i+1]);
                metric+=pairs[i].score;
            }
            if(metric<=0)continue;
            const float score=float(2.*metric*metric/(samples_per_character*count*p.energy));
            // A body alias must also explain the observed header.
            // Keep the independent body score for admission below.
            for(unsigned j=0;j<code.known;++j) {
                const auto t=anchor-dt*(j+1);
                metric+=(code.header[j]*std::polar(1.f,float(-tau*((f-code.frequency)*t+.5*slew*t*t)))).real();
            }
            for(std::size_t i=0;i<lanes/2;++i) {
                const auto& pair=pairs[i];
                // A frequency or slope alternate competes for confidence
                // only where it changes this particular 16-bit symbol.
                const bool same=!best.bytes.empty()&&best.bytes[2*i]==pair.a&&best.bytes[2*i+1]==pair.b;
                if(metric>best_metric) {
                    if(!same)rival[i]=best_metric;
                    rival[i]=std::max(rival[i],metric-(pair.score-pair.next));
                } else rival[i]=std::max(rival[i],same?metric-(pair.score-pair.next):metric);
            }
            if(metric<=best_metric)continue;
            best_metric=metric;
            best.score=score;best.frequency=f;best.confidence=0;
            best.bytes.resize(lanes);best.quality.resize(lanes);
            for(std::size_t i=0;i<lanes/2;++i) {
                const auto& pair=pairs[i];
                best.bytes[2*i]=static_cast<std::uint8_t>(pair.a);
                best.bytes[2*i+1]=static_cast<std::uint8_t>(pair.b);
            }
        }
    }
    for(std::size_t i=0;i<best.bytes.size()/2;++i) {
        const float q=-std::expm1(-std::max(0.f,(best_metric-rival[i])*scale));
        best.quality[2*i]=best.quality[2*i+1]=q;
        best.confidence+=q*2/lanes;
    }
    return best;
}

Data data(const Projection& p,unsigned divider,bool page,std::size_t bits,double center,double radius,bool deep,
          bool mark,Complex initial_phase,float amplitude,double anchor,std::stop_token stop) {
    const bool binary=divider>=5;
    const auto bytes=(bits+7)/8;
    const auto letters=binary?bits:data_characters(divider,page);
    const auto repeats=data_repetitions(divider,page);
    const unsigned alphabet=binary?2:32;
    const auto& bank=templates(mark);
    Data best;
    // The long-tone binary words differ in their phase advance by pi.
    // A whole repeated row has only two possible advances. Fast packed
    // rows retain the original six-state phase family.
    const unsigned phases=repeats<=1?1:binary?2:6;
    const double duration=double(letters*repeats*samples_per_character)/sample_rate;
    const double step=deep?std::min(.25,1./(3.*duration)):1.;
    const double width=deep?std::min(1.5,radius):0.;
    const int steps=static_cast<int>(std::ceil(width/step));
    // Once a pilot and independent identity agree, revisit the same
    // projections with a small quadratic residual carrier phase. Anchor
    // frequency at the supplied reference time before the body. Acquisition
    // stays linear, and a conventional discriminator needs no RF slew.
    const int curves=deep&&!p.holds.empty()&&repeats>1?6:0;
    for(int path=0;path<=curves;++path)
    for(int bin=-steps;bin<=steps;++bin)for(unsigned trial=0;trial<phases;++trial) {
        if(stop.stop_requested())return {};
        const unsigned phase=binary?static_cast<unsigned>((letters*(mark?4:0)+3*trial)%6):trial;
        const double slew=double((path+1)/2)*(path%2?-1.:1.);
        const double at_identity=center+(steps?width*bin/steps:0.);
        if(std::abs(at_identity)>radius+1e-9)continue;
        const double frequency=at_identity+slew*anchor;
        const auto start_phase=initial_phase*std::polar(1.f,float(tau*
            ((at_identity-center)*anchor+.5*slew*anchor*anchor)));
        std::vector<unsigned> decisions(letters);
        std::vector<float> quality(letters);
        std::vector<std::array<Complex,2>> binary_scores;
        std::vector<double> binary_energy;
        std::vector<float> contrast(letters);
        if(binary){binary_scores.resize(letters);binary_energy.resize(letters);}
        double sum=0,confidence=0;
        for(std::size_t letter=0;letter<letters;++letter) {
            Powers combined{};
            double local_energy=0.;
            std::array<double,2> energy{};
            std::array<std::complex<double>,2> phasors{};
            for(unsigned repeat=0;repeat<repeats;++repeat) {
                const auto row=repeat*letters+letter;
                local_energy+=p.row_energy[row];
                const double t=double(row*samples_per_character)/sample_rate;
                const auto rotate=std::polar(1.f,float(-tau*(phase*repeat/6.+t*(frequency+.5*slew*t))));
                for(unsigned symbol=0;symbol<alphabet;++symbol)
                    combined[symbol]+=p.rows[row][binary?32+symbol:symbol]*rotate;
                if(!p.holds.empty())for(unsigned bit=0;bit<2;++bit) {
                    const auto value=p.holds[row][bit];
                    const modem::detail::FskLookSum history{energy[bit],phasors[bit]};
                    history.accumulate(std::norm(value),value*rotate,true);
                }
            }
            if(!p.holds.empty()) {
                // Same historical projections as Matrix MFSK, with a
                // divider-specific spacing and a phase trial per repeat.
                // Keep the noncoherent channel for partial phase loss.
                std::array<double,2> evidence{};
                for(unsigned bit=0;bit<2;++bit) {
                    const modem::detail::FskLookSum history{energy[bit],phasors[bit]};
                    evidence[bit]=history.power(false)+history.power(true)/repeats;
                }
                contrast[letter]=float((evidence[0]-evidence[1])/
                    std::max(evidence[0]+evidence[1],double(repeats)));
            }
            if(binary) {
                binary_scores[letter]={combined[0],combined[1]};binary_energy[letter]=local_energy;
            }
            float first=0,second=0;
            for(unsigned symbol=0;symbol<alphabet;++symbol) {
                const auto power=std::norm(combined[symbol]);
                if(power>first){second=first;first=power;decisions[letter]=symbol;}
                else if(power>second)second=power;
            }
            sum+=first;confidence+=(first-second)/std::max(1e-12f,first);
            // Use measured native input energy as a conservative noise
            // reference. This is relative contrast evidence, not a claim
            // that oscillator/fade errors obey a Gaussian probability law.
            quality[letter]=static_cast<float>(-std::expm1(-std::max(0.,double(first-second))/
                std::max(1e-20,2.*local_energy)));
        }
        if(binary) {
            // Continuous phase also connects adjacent ciphertext bits.
            // The two legal byte words differ in endpoint phase by pi,
            // leaving only the running data parity as a two-state trellis.
            std::array<double,2> metrics{0.,-1e100};
            std::vector<std::array<std::uint8_t,2>> previous(letters);
            std::vector<std::array<float,2>> contrasts(letters);
            auto carrier=start_phase;
            for(std::size_t letter=0;letter<letters;++letter) {
                std::array<double,2> next{-1e100,-1e100};
                // Bound the extra vote because both projections use the
                // same PCM. Never choose the row parity from energy alone.
                const auto& row=binary_scores[letter];
                const float vote=contrast[letter]==0?0.f:
                    .20f*contrast[letter]*(std::abs(row[0])+std::abs(row[1]));
                for(unsigned state=0;state<2;++state)for(unsigned bit=0;bit<2;++bit) {
                    const auto value=binary_scores[letter][bit]*std::conj(carrier)*(state?-1.f:1.f);
                    const auto to=state^bit;
                    const double candidate=metrics[state]+value.real()+(bit?-vote:vote);
                    if(candidate>next[to]) {next[to]=candidate;previous[letter][to]=static_cast<std::uint8_t>(state);}
                }
                for(unsigned state=0;state<2;++state) {
                    const auto a=binary_scores[letter][0]*std::conj(carrier)*(state?-1.f:1.f);
                    const auto b=binary_scores[letter][1]*std::conj(carrier)*(state?-1.f:1.f);
                    contrasts[letter][state]=static_cast<float>(-std::expm1(-std::abs(a.real()-b.real()+2*vote)/
                        std::max(1e-20,std::sqrt(binary_energy[letter]))));
                }
                metrics=next;carrier*=bank.advances[32];
            }
            // Every repeat begins at the phase left by the previous row.
            // A path ending in the other parity cannot have produced the
            // row-to-row phase that was used to combine these observations.
            unsigned state=repeats>1?trial:unsigned(metrics[1]>metrics[0]);
            const auto coherent=metrics[state];
            if(coherent<=0)continue;
            for(std::size_t i=letters;i>0;--i) {
                const auto from=previous[i-1][state];decisions[i-1]=state^from;
                quality[i-1]=contrasts[i-1][from];state=from;
            }
            // Also test whether each byte has appreciable modulation
            // support relative to the known identity just observed. Noise
            // alone can give a large absolute bit contrast. Keep a small
            // positive weight for fades so a complete valid observation
            // remains available to the bounded outer record alternatives.
            auto reference=start_phase;
            unsigned parity=0;
            for(std::size_t byte=0;byte<bytes;++byte) {
                const auto count=std::min<std::size_t>(8,bits-byte*8);
                double support=0.;
                for(unsigned bit=0;bit<count;++bit) {
                    const auto at=byte*8+bit;
                    const auto value=decisions[at];
                    support+=(binary_scores[at][value]*std::conj(reference)*(parity?-1.f:1.f)).real();
                    parity^=value;reference*=bank.advances[32];
                }
                const double expected=std::max(1e-20,double(amplitude)*repeats*samples_per_character*(count*.5));
                const auto activity=static_cast<float>(std::clamp((support/expected-.25)/.5,.02,1.));
                for(unsigned bit=0;bit<count;++bit)quality[byte*8+bit]=std::min(quality[byte*8+bit],activity);
            }
            // Compare complete coherent paths, with the same fixed extent.
            sum=coherent*coherent/letters;
            confidence=0.;for(float q:quality)confidence+=q;
        }
        const auto score=static_cast<float>(2.*sum/(repeats*samples_per_character*p.energy));
        if(score<=best.score)continue;
        best.score=score;best.confidence=static_cast<float>(confidence/letters);best.frequency=at_identity;
        best.bytes.assign(bytes,0);best.quality.assign(bytes,1.f);
        for(std::size_t bit=0;bit<bits;++bit) {
            const auto letter=binary?bit:bit/5;
            const auto value=binary?decisions[letter]:(decisions[letter]>>(bit%5))&1u;
            best.bytes[bit/8]|=static_cast<std::uint8_t>(value<<(bit%8));
            best.quality[bit/8]=std::min(best.quality[bit/8],quality[letter]);
        }
    }
    return best;
}
std::optional<Stripe> decode(std::span<const float> pcm,unsigned divider,Candidate c,const Search& search,
                             std::stop_token stop) {
    const bool coded=coded_page(divider,search.page);
    const auto header_at=[&](std::size_t start) {
        const auto n=sync_length(divider,search.page)*samples_per_character;
        const auto head=project(pcm,start+n,identity_length(divider,search.page),c.mark);
        const auto pilot=pcm.subspan(start,(divider==100||coded||search.ssb)?n:0);
        return identity(head,divider,search.page,c.mark,search.frequency_radius_hz,pilot,stop);
    };
    auto code=header_at(c.start);
    // Test two nearby weak-pilot alignments using only the header. Keep
    // the expensive body search to one per candidate, even at 100x.
    if(coded&&search.intensive&&c.score<.04f&&(search.ssb||
       code.score>=.25f*search.minimum_ordinal*ordinal_characters/identity_length(divider,true))) {
        const auto center=c.start;
        const auto extent=payload_bytes(divider,true)*samples_per_character;
        const auto shift=search.ssb?detail::decimation:6u;
        for(int direction:{-1,1}) {
            if(direction<0&&center<shift)continue;
            const auto start=direction<0?center-shift:center+shift;
            if(start>pcm.size()-extent||stop.stop_requested())continue;
            const auto alt=header_at(start);
            if(alt.score>code.score){code=alt;c.start=start;}
        }
    }
    const float floor=coded&&!search.ssb&&search.minimum_ordinal==Search{}.minimum_ordinal?
        .42f*search.minimum_ordinal:search.minimum_ordinal;
    if(code.score<floor*ordinal_characters/identity_length(divider,search.page)||
       code.score<code.second*(search.ssb?(coded?1.10f:1.45f):1.08f))return {};
    // A strong short prefix needs independent identity support. Both
    // 50x sweeps now have their own pilot and identity family, disjoint
    // from the 100x and bulk routes. Use the same test on both sweeps.
    if(search.ssb&&code.score<(c.carrier_peak?.26f:.4f)*c.score)return {};
    const auto bytes=stripe_bytes(divider,search.page),letters=data_characters(divider,search.page);
    const auto body=project(pcm,c.start+payload_header_characters(divider,search.page)*samples_per_character,
                            letters*data_repetitions(divider,search.page),c.mark,divider>=5,search.ssb&&!coded);
    const bool deep=search.intensive&&divider>=5;
    const double anchor=.5*identity_length(divider,search.page)*samples_per_character/sample_rate;
    const auto result=coded?page_data(body,divider,c.mark,code,search,stop):
        data(body,divider,search.page,bytes*8,code.frequency,search.frequency_radius_hz,deep,
                           c.mark,code.body_phase,code.amplitude,anchor,stop);
    if(result.bytes.size()!=bytes||result.confidence<.035f||(search.ssb&&result.score<.009f))return {};
    // With a weak header a competing bank can match a sidelobe.
    // Require a clear margin over competing whole-symbol hypotheses
    // before admitting such a stripe. Strong headers retain soft data.
    if(coded&&search.ssb&&(code.score<.025f*ordinal_characters/identity_length(divider,true)||
       code.score<1.45f*code.second)&&result.confidence<(c.carrier_peak?.6f:.80f))return {};
    if(coded&&!search.ssb) {
        // A weak pilot or identity requires corroborating coded body evidence.
        const auto combined=(c.score*sync_length(divider,true)+code.score*identity_length(divider,true)+
                             result.score*letters)*samples_per_character*.5;
        if(combined<(divider==100?34.:46.))return {};
    }
    Stripe stripe{code.ordinal,code.slot,result.bytes,c.start,c.start+payload_bytes(divider,search.page)*samples_per_character,
                  result.confidence,c.score,code.score,result.frequency,deep,search.frequency_radius_hz,result.quality};
    if(coded) {
        // Even a well-resolved body is unreliable at the wrong address.
        // This is a relative gap in independent sample units, not odds.
        const float units=search.ssb?float(samples_per_character/detail::decimation)/2:samples_per_character/2.f;
        const float gap=(code.score-code.second)*identity_length(divider,true)*units;
        // A spurious alignment can win its own small identity bank.
        // Downweight it when the pilot and identity together have
        // little energy. Saturate at 16 matched units per component
        // (geometric mean), so strong stripes retain the codeword gap.
        const float pilot_power=c.score*sync_length(divider,true)*units;
        const float ordinal_power=code.score*identity_length(divider,true)*units;
        const float support=-std::expm1(-.45f*gap)*std::min(1.f,pilot_power*ordinal_power/256.f);
        for(auto& q:stripe.byte_confidence)q*=support;
    }
    const auto count=identity_extent(divider,search.page)/bytes;
    if(divider==5&&stripe.ordinal>=count) {
        stripe.ordinal-=static_cast<unsigned>(count);
        std::rotate(stripe.data.begin(),stripe.data.begin()+static_cast<std::ptrdiff_t>(bytes/2),stripe.data.end());
        std::rotate(stripe.byte_confidence.begin(),stripe.byte_confidence.begin()+static_cast<std::ptrdiff_t>(bytes/2),
                    stripe.byte_confidence.end());
    }
    return stripe;
}

std::optional<Stripe> usb_detect(std::span<const float> pcm,unsigned divider,const Search& search,
                                 detail::SidebandHistory& history,std::stop_token stop) {
    namespace fft=modem::detail::search_fft;
    const std::array pilots{sync_wave(false,divider,search.page),sync_wave(true,divider,search.page)};
    auto hits=detail::acquire_sideband(pcm,divider,search,pilots,history,stop);
    if(hits.empty()||stop.stop_requested())return {};
    const auto n=history.spectrum.size();
    const auto full=n*detail::decimation;
    static const fft::FloatPlan plan(std::bit_ceil(std::size_t{4}*sample_rate));
    std::vector<Complex> baseband(full);
    // The input can end a few samples past a power-of-two FFT boundary.
    // Only complete decimator steps participate in candidate selection.
    std::vector<float> real(history.signal.size()*detail::decimation);
    double tuned=-1;
    std::optional<Stripe> best;
    for(auto h:hits) {
        if(stop.stop_requested())return {};
        if(h.carrier!=tuned) {
            // Translate only the modulated upper sideband. Keep its
            // complex phase, without a limiter or frequency discriminator.
            const auto bin=int(std::lround((h.carrier-1800)*full/sample_rate));
            std::fill(baseband.begin(),baseband.end(),Complex{});
            for(std::size_t j=500*full/sample_rate;j<=2800*full/sample_rate;++j)
                baseband[j]=history.spectrum[(j+bin)&(n-1)]*float(detail::decimation);
            fft::fft_prefix(baseband,true,plan,real.size(),stop);
            if(stop.stop_requested())return {};
            for(std::size_t j=0;j<real.size();++j)real[j]=baseband[j].real();
            tuned=h.carrier;
        }
        Search refined=search;
        // Bulk tests up to 2,400 identities across four record slots,
        // against at most 80 for a page. Require stronger independent
        // evidence before crediting a weak match to the larger bank.
        // A nearby carrier peak corroborates weak modulation. Keep the
        // original gates when the USB filter excluded the carrier.
        bool line=false;
        if(coded_page(divider,search.page)) {
            const int center=int(std::lround((h.carrier-1800)*full/sample_rate));
            const int count=int(std::ceil(detail::pilot_shoulder_hz*full/sample_rate));
            for(int j=center-count;j<=center+count;++j)
                line|=std::norm(history.spectrum[j&(n-1)])>=detail::carrier_threshold*history.power.back();
        }
        const float identity_floor=coded_page(divider,search.page)?(line?.008f:.011f):search.page?.025f:.040f;
        refined.minimum_ordinal=std::max(search.minimum_ordinal,identity_floor);
        auto stripe=decode(real,divider,{h.first*detail::decimation,h.mark,h.score,line},refined,stop);
        if(!stripe)continue;
        stripe->frequency_offset_hz+=h.carrier-ssb_carrier_hz;
        if(!best||stripe->sync_score*stripe->ordinal_score>best->sync_score*best->ordinal_score)
            best=std::move(stripe);
        if(best->sync_score>.06&&best->ordinal_score>.12)break;
    }
    if(best&&coded_page(divider,search.page)&&best->sync_score<.04f) {
        // A strong packet at the other Auto rate can produce weak but
        // highly structured sidelobes across the entire body. Compare
        // overlapping pilots only. A competing packet may still be in
        // flight, so include pilots too recent to deliver a full stripe.
        const unsigned other=divider==50?100:50;
        const std::array rivals{sync_wave(false,other,true),sync_wave(true,other,true)};
        const auto peaks=detail::acquire_sideband(pcm,other,search,rivals,history,stop,true);
        const auto half=(best->end_sample-best->start_sample)/2;
        for(const auto& rival:peaks) {
            const auto at=rival.first*detail::decimation;
            if(at+half>best->start_sample&&at<best->start_sample+half&&
               rival.score>2*best->sync_score)return {};
        }
    }
    return stop.stop_requested()?std::nullopt:best;
}
}

std::optional<Stripe> detail::repeated_page_fragment(std::span<const float> body,unsigned bits,
        bool mark,Complex phase,float amplitude,double frequency_hz) {
    constexpr unsigned divider=25;
    const auto repeats=data_repetitions(divider,true);
    if(bits<4||bits>64||!std::has_single_bit(bits)||body.size()!=bits*repeats*samples_per_character||
       !(amplitude>0&&amplitude<=1e6f)||!(std::abs(std::norm(phase)-1.f)<1e-3f)||
       !(std::abs(frequency_hz)<=3.)||
       std::ranges::any_of(body,[](float x){return !std::isfinite(x)||std::abs(x)>1e6f;}))return {};
    const auto rows=project(body,0,bits*repeats,mark,true);
    if(rows.energy<1e-16)return {};
    auto result=data(rows,divider,true,bits,frequency_hz,3.,true,mark,phase,amplitude,0.,{});
    if(result.bytes.size()!=(bits+7)/8||!(result.confidence>=.035f))return {};
    Stripe stripe;
    stripe.data=std::move(result.bytes);
    stripe.byte_confidence=std::move(result.quality);
    stripe.confidence=result.confidence;
    stripe.frequency_offset_hz=result.frequency;
    stripe.end_sample=body.size();
    stripe.intensive=true;
    return stripe;
}

std::optional<Stripe> detect(std::span<const float> pcm,unsigned divider,const Search& search,std::stop_token stop) {
    detail::SidebandHistory history;
    return detail::detect_history(pcm,divider,search,history,stop);
}
std::optional<Stripe> detail::detect_history(std::span<const float> pcm,unsigned divider,const Search& search,
                                              SidebandHistory& history,std::stop_token stop) {
    const auto length=payload_bytes(divider,search.page)*samples_per_character;
    if(pcm.size()<length||stop.stop_requested())return {};
    if(pcm.size()>4*sample_rate||!std::isfinite(search.frequency_radius_hz)||
       search.frequency_radius_hz<0||search.frequency_radius_hz>20||search.workers>256||
       !(search.minimum_sync>0&&search.minimum_sync<=1)||
       !(search.minimum_ordinal>0&&search.minimum_ordinal<=1))
        throw std::invalid_argument("Tunnel receiver search outside fixed bounds");
    if(std::ranges::any_of(pcm,[](float x){return !std::isfinite(x)||std::abs(x)>1e6f;}))return {};
    if(search.ssb) {
        if(!sideband_reception(divider)||!std::isfinite(search.ssb_radius_hz)||
           search.ssb_radius_hz<0||search.ssb_radius_hz>500)
            throw std::invalid_argument("Unsupported Tunnel USB-D search");
        return usb_detect(pcm,divider,search,history,stop);
    }
    const auto candidates=locate(pcm,length,divider,search,stop);
    if(candidates.empty()||stop.stop_requested())return {};
    std::vector<std::optional<Stripe>> decoded(candidates.size());
    const auto capacity=search.workers?search.workers:2*execution::host_resources(false).hardware_threads;
    const auto workers=std::min<unsigned>(std::max(1u,capacity),static_cast<unsigned>(candidates.size()));
    std::atomic<std::size_t> next=0;
    std::exception_ptr failure;
    execution::Mutex failure_mutex;
    const auto work=[&] {
        try {
            for(;;) {
                const auto at=next.fetch_add(1,std::memory_order_relaxed);
                if(at>=candidates.size()||stop.stop_requested())return;
                decoded[at]=decode(pcm,divider,candidates[at],search,stop);
            }
        } catch(...) {
            std::lock_guard lock(failure_mutex);
            if(!failure)failure=std::current_exception();
            next.store(candidates.size(),std::memory_order_relaxed);
        }
    };
    std::vector<execution::Task> helpers;
    helpers.reserve(workers-1);
    for(unsigned i=1;i<workers;++i)helpers.emplace_back(work);
    work();
    for(auto& worker:helpers)worker.join();
    if(failure)std::rethrow_exception(failure);
    std::optional<Stripe> best;
    for(auto& result:decoded)if(result) {
        // Overlapping starts compete for the same fixed waveform. Keep
        // strong identity support there, then deliver distinct complete
        // payloads in time order so a later strong frame cannot discard
        // an earlier weak one from a continuous capture.
        const bool shadowed=std::ranges::any_of(decoded,[&](const auto& other) {
            if(!other||&other==&result)return false;
            const bool overlap=result->start_sample<other->end_sample&&other->start_sample<result->end_sample;
            return overlap&&other->ordinal_score>2*result->ordinal_score;
        });
        if(shadowed)continue;
        if(!best||result->start_sample+samples_per_character<best->start_sample||
           (result->start_sample<=best->start_sample+samples_per_character&&
            result->ordinal_score>best->ordinal_score))best=*result;
    }
    return best;
}
} // namespace datapump::tunnel
