#include "datapump/legacy/ftx.hpp"
#include "ftx_search.hpp"
#include "ftx_calibration.hpp"
#include <ft8/encode.h>
#include <ft8/message.h>
#include <fft/kiss_fftr.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstring>
#include <deque>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace datapump::legacy {
namespace {
constexpr double tau=2*std::numbers::pi;
using Complex=std::complex<float>;
struct Geometry {
    Mode mode;
    ftx_protocol_t protocol;
    int period,symbols,blocks,hop,first_data,last_data;
    double bt;
};
Geometry geometry(Mode mode) {
    if(mode==Mode::ft8)return {mode,FTX_PROTOCOL_FT8,1280,79,100,8,7,71,2};
    if(mode==Mode::ft4)return {mode,FTX_PROTOCOL_FT4,384,105,166,16,5,99,1};
    throw std::invalid_argument("Select FT8 or FT4");
}
std::vector<std::uint8_t> tones(const Geometry& g,const ftx_message_t& message) {
    std::vector<std::uint8_t> result(static_cast<std::size_t>(g.symbols));
    if(g.protocol==FTX_PROTOCOL_FT8)ft8_encode(message.payload,result.data());
    else ft4_encode(message.payload,result.data());
    return result;
}
// The standard Gaussian frequency pulse has unit area in symbol units and
// BT=2 for FT8 or BT=1 for FT4. Extend the endpoint tone for the filter halo.
// See Taylor et al., QEX July/August 2020, section 5.
std::vector<Complex> waveform(const Geometry& g,const std::vector<std::uint8_t>& symbols,double frequency,
                              std::span<const double> tones_hz={}) {
    const auto count=static_cast<std::size_t>(g.period*g.symbols);
    std::vector<double> step(count+2*g.period,tau*frequency/sample_rate);
    std::vector<double> pulse(static_cast<std::size_t>(3*g.period));
    constexpr double k=5.336446256636997;
    for(int n=0;n<3*g.period;++n) {
        const double t=static_cast<double>(n)/g.period-1.5;
        pulse[static_cast<std::size_t>(n)]=.5*(std::erf(k*g.bt*(t+.5))-std::erf(k*g.bt*(t-.5)));
    }
    for(int symbol=0;symbol<g.symbols;++symbol)
        for(int n=0;n<3*g.period;++n)
            step[static_cast<std::size_t>(symbol*g.period+n)]+=tau/g.period*symbols[static_cast<std::size_t>(symbol)]*pulse[static_cast<std::size_t>(n)];
    for(int n=0;n<2*g.period;++n) {
        step[static_cast<std::size_t>(n)]+=tau/g.period*symbols.front()*pulse[static_cast<std::size_t>(n+g.period)];
        step[count+static_cast<std::size_t>(n)]+=tau/g.period*symbols.back()*pulse[static_cast<std::size_t>(n)];
    }
    std::vector<Complex> result(count);
    double phase=0;
    // FT4 dedicates full 48 ms R symbols to soft keying. FT8 instead tapers
    // only the first/last T/8 (20 ms) of its endpoint sync symbols.
    const auto ramp=static_cast<std::size_t>(g.protocol==FTX_PROTOCOL_FT4?g.period:g.period/8);
    for(std::size_t n=0;n<count;++n) {
        double envelope=1;
        if(n<ramp)envelope=.5-.5*std::cos(std::numbers::pi*n/ramp);
        if(n>=count-ramp)envelope=.5+.5*std::cos(std::numbers::pi*(n-(count-ramp))/ramp);
        result[n]=static_cast<float>(envelope)*Complex(static_cast<float>(std::cos(phase)),static_cast<float>(std::sin(phase)));
        double increment=step[n+g.period];
        if(!tones_hz.empty()) {
            // Integrate the linearly interpolated tone-zero frequency over
            // this sample interval. Its midpoint gives the exact integral
            // between knots. The Gaussian symbol increments stay unchanged.
            const double x=(static_cast<double>(n)+.5)*(tones_hz.size()-1)/count;
            const auto i=std::min(static_cast<std::size_t>(x),tones_hz.size()-2);
            const double tone=tones_hz[i]+(x-i)*(tones_hz[i+1]-tones_hz[i]);
            increment+=tau*(tone-frequency)/sample_rate;
        }
        phase=std::remainder(phase+increment,tau);
    }
    return result;
}
ftx_message_t encode(std::string& text) {
    // Keep the entire submitted message visible and reject silent truncation
    // or a source-format guess that changes its text. The wire alphabet is
    // uppercase ASCII. Each transmission carries one standard 77-bit packet.
    if(text.empty()||text.size()>34)throw std::invalid_argument("FT8/FT4 needs one standard message or at most 13 free-text characters");
    for(auto& c:text) {
        if(c>='a'&&c<='z')c=static_cast<char>(c-'a'+'A');
        if(static_cast<unsigned char>(c)<32||static_cast<unsigned char>(c)>126)
            throw std::invalid_argument("FT8/FT4 accepts one ASCII message without line breaks");
    }
    while(!text.empty()&&text.back()==' ')text.pop_back();
    while(!text.empty()&&text.front()==' ')text.erase(text.begin());
    if(text.empty())throw std::invalid_argument("Enter an FT8/FT4 message");
    std::array<char,64> bounded{};
    std::copy(text.begin(),text.end(),bounded.begin());
    ftx_message_t message{};
    if(ftx_message_encode(&message,nullptr,bounded.data())!=FTX_MESSAGE_RC_OK)
        throw std::invalid_argument("Message cannot be encoded as standard FT8/FT4");
    std::array<char,64> decoded{};
    ftx_message_offsets_t offsets{};
    if(ftx_message_decode(&message,nullptr,decoded.data(),&offsets)!=FTX_MESSAGE_RC_OK||text!=decoded.data()) {
        if(text.size()>13||ftx_message_encode_free(&message,text.c_str())!=FTX_MESSAGE_RC_OK)
            throw std::invalid_argument("FT8/FT4 packing would change the message. Use standard calls, grid/report or up to 13 free-text characters");
        decoded.fill(0);
        if(ftx_message_decode(&message,nullptr,decoded.data(),&offsets)!=FTX_MESSAGE_RC_OK||text!=decoded.data())
            throw std::invalid_argument("FT8/FT4 cannot preserve this message in one packet");
    }
    return message;
}

// ARRL RTTY Roundup (i3=3). Wire field widths and multiplier numbering
// follow WSJT-X lib/77bit/packjt77.f90. No call history is assumed.
std::string roundup(const ftx_message_t& message) {
    auto bits=[&](unsigned first,unsigned count) {
        unsigned value=0;
        for(unsigned i=first;i<first+count;++i)
            value=(value<<1)|((message.payload[i/8]>>(7-i%8))&1u);
        return value;
    };
    char to[14]{},from[14]{};
    if(!ftx_unpack_call28(bits(1,28),to)||!ftx_unpack_call28(bits(29,28),from))return {};
    constexpr std::string_view multipliers[]{
        "AL","AK","AZ","AR","CA","CO","CT","DE","FL","GA",
        "HI","ID","IL","IN","IA","KS","KY","LA","ME","MD",
        "MA","MI","MN","MS","MO","MT","NE","NV","NH","NJ",
        "NM","NY","NC","ND","OH","OK","OR","PA","RI","SC",
        "SD","TN","TX","UT","VT","VA","WA","WV","WI","WY",
        "NB","NS","QC","ON","MB","SK","AB","BC","NWT","NF",
        "LB","NU","YT","PEI","DC","DR","FR","GD","GR","OV","ZH","ZL"};
    const auto exchange=bits(61,13);
    std::string result=bits(0,1)?"TU; ":"";
    result+=to;result+=' ';result+=from;result+=bits(57,1)?" R 5":" 5";
    result+=static_cast<char>('2'+bits(58,3));result+="9 ";
    if(exchange>0&&exchange<8000)result+=std::to_string(10000+exchange).substr(1);
    else if(exchange>8000&&exchange<=8000+std::size(multipliers))result+=multipliers[exchange-8001];
    else if(exchange>=8073&&exchange<=8171)result+="X"+std::to_string(exchange-8072+100).substr(1);
    else return {};
    return result;
}

class Spectrum {
public:
    explicit Spectrum(Geometry geometry):g(geometry),nfft(2*g.period),bins(static_cast<int>(ftx_search_high_hz*g.period/sample_rate)+1),
        frame(static_cast<std::size_t>(nfft)),window(frame.size()),input(frame.size()),output(frame.size()/2+1) {
        cfg=kiss_fftr_alloc(nfft,0,nullptr,nullptr);
        if(!cfg)throw std::bad_alloc();
        for(int n=0;n<nfft;++n)window[static_cast<std::size_t>(n)]=static_cast<float>((1-std::cos(tau*n/nfft))/nfft);
        wf.max_blocks=g.blocks;wf.num_bins=bins;wf.time_osr=2;wf.freq_osr=2;
        wf.block_stride=4*bins;wf.protocol=g.protocol;
    }
    ~Spectrum(){kiss_fftr_free(cfg);}
    Spectrum(const Spectrum&)=delete;
    Spectrum& operator=(const Spectrum&)=delete;
    std::vector<std::uint8_t> process(std::span<const float> block) {
        std::vector<std::uint8_t> row(static_cast<std::size_t>(wf.block_stride));
        for(int sub=0;sub<2;++sub) {
            const auto shift=static_cast<std::size_t>(g.period/2);
            std::move(frame.begin()+static_cast<std::ptrdiff_t>(shift),frame.end(),frame.begin());
            std::copy_n(block.begin()+static_cast<std::ptrdiff_t>(sub*shift),shift,frame.end()-static_cast<std::ptrdiff_t>(shift));
            for(std::size_t n=0;n<frame.size();++n)input[n]=frame[n]*window[n];
            kiss_fftr(cfg,input.data(),output.data());
            for(int frequency_sub=0;frequency_sub<2;++frequency_sub)for(int bin=0;bin<bins;++bin) {
                const auto& value=output[static_cast<std::size_t>(2*bin+frequency_sub)];
                const double power=static_cast<double>(value.r)*value.r+static_cast<double>(value.i)*value.i;
                const auto level=std::clamp(240+20*std::log10(std::max(1e-12,power)),0.,255.);
                row[static_cast<std::size_t>((2*sub+frequency_sub)*bins+bin)]=static_cast<std::uint8_t>(level);
            }
        }
        return row;
    }
    void clear(){std::fill(frame.begin(),frame.end(),0);}
    Geometry g;
    int nfft,bins;
    ftx_waterfall_t wf{};
private:
    kiss_fftr_cfg cfg=nullptr;
    std::vector<float> frame,window,input;
    std::vector<kiss_fft_cpx> output;
};
struct Decoded {
    ftx_message_t message{};
    ftx_candidate_t candidate{};
    std::string text;
    double frequency=0;
    double drift=0;
    std::int64_t start=0;
    bool standard_grid=false;
    std::uint16_t grid4=0;
};
struct Remembered {std::array<std::uint8_t,10> payload;double frequency;std::int64_t start;};
bool same(const Decoded& a,const Decoded& b,double frequency_tolerance) {
    return std::memcmp(a.message.payload,b.message.payload,10)==0&&std::abs(a.frequency-b.frequency)<frequency_tolerance&&std::abs(a.start-b.start)<sample_rate;
}

// Rank weak stationary FT4 proposals independently of their Costas score.
// Over the 87 data symbols compare the strongest of the four possible
// tones with the adjacent skirts on the same time/frequency subgrid.
// No hard decisions, decoded bits or expected messages enter this score.
int ft4_contrast(const ftx_waterfall_t& wf,const ftx_candidate_t& c) {
    const int low=std::max(0,c.freq_offset-4),high=std::min(wf.num_bins,c.freq_offset+8);
    const int neighbors=high-low-4;
    int sum=0;
    for(int t=1;t<FT4_NN-1;++t) {
        if((t-1)%FT4_SYNC_OFFSET<FT4_LENGTH_SYNC)continue;
        const auto* row=wf.mag+(c.time_offset+t)*wf.block_stride+
            (c.time_sub*wf.freq_osr+c.freq_sub)*wf.num_bins;
        const auto* tones=row+c.freq_offset;
        sum+=neighbors*int(*std::max_element(tones,tones+4));
        for(int k=low;k<c.freq_offset;++k)sum-=row[k];
        for(int k=c.freq_offset+4;k<high;++k)sum-=row[k];
    }
    return sum*8/neighbors;
}

// Revisit a few complete Costas proposals using the received audio. The
// coarse waterfall samples time and frequency in half-symbol/half-tone steps.
// After removing the known sync tones, a short FFT estimates frequency within
// each group. Combine group powers, without assuming phase between groups.
class Refinement {
    static constexpr int cells=32, ticks=16, fft_size=8*ticks;
    struct Fit {int delay=0,frequency=0,drift=0;float power=-1;};
    const Geometry g;
    const bool ft4;
    const int alphabet,groups,spacing,decimation;
    kiss_fft_cfg fft;
    std::array<std::array<Complex,cells>,8> tone{};
    std::array<Complex,(FT4_NN+2)*cells> data;
    std::vector<std::uint8_t> shifted;
    double mixed_drift=0;

    void mix(std::span<const float> pcm,int start,double frequency,int slope) {
        mixed_drift=.5*slope*double(sample_rate)*sample_rate/(spacing*g.period*g.period);
        // Keep 32 complex cells per symbol centered on the candidate band.
        // A one-symbol halo covers all local timing shifts. An incomplete
        // halo at the stream edge is zero, never read beyond retained audio.
        const double angle=-tau*(frequency/sample_rate+.5*alphabet/g.period);
        const auto step=std::polar(1.,angle*decimation);
        std::array<Complex,40> taps;
        for(int i=0;i<decimation;++i)taps[i]=std::polar(1.f,float(angle*i));
        std::complex<double> phase{1.,0.};
        // The trajectory bank specifies half-tones per sync-group interval.
        // Apply its integral to the decimated cells, with the intercept at
        // the frame midpoint. Advance quadratic phase by two recurrences.
        const double curvature=-tau*.5*slope/(spacing*cells*cells);
        const double first=.5-.5/decimation-cells*(1+.5*g.symbols);
        auto increment=step;
        const auto second=std::polar(1.,curvature);
        if(slope) {
            phase=std::polar(1.,.5*curvature*first*first);
            increment*=std::polar(1.,curvature*(first+.5));
        }
        int at=start-g.period;
        for(int i=0;i<(g.symbols+2)*cells;++i,at+=decimation) {
            float re=0,im=0;
            const int lo=std::max(0,-at),hi=std::min(decimation,static_cast<int>(pcm.size())-at);
            for(int j=lo;j<hi;++j) {
                re+=taps[j].real()*pcm[at+j];
                im+=taps[j].imag()*pcm[at+j];
            }
            data[i]=Complex(phase)*Complex(re,im);
            phase*=increment;
            if(slope)increment*=second;
        }
    }
    void sync(int delay,Fit& fixed,Fit& moving) const {
        float power[FT4_NUM_SYNC][fft_size]{};
        for(int i=0;i<groups;++i) {
            std::array<kiss_fft_cpx,fft_size> in{},out;
            for(int k=0;k<(ft4?FT4_LENGTH_SYNC:FT8_LENGTH_SYNC);++k) {
                const int t=(ft4?1:0)+i*spacing+k;
                const int y=ft4?kFT4_Costas_pattern[i][k]:kFT8_Costas_pattern[k];
                const auto* p=&data[(t+1)*cells+delay];
                for(int j=0;j<cells;++j) {
                    const auto v=p[j]*tone[y][j];
                    auto& bin=in[8*k+j/(cells/8)];
                    bin.r+=v.real();bin.i+=v.imag();
                }
            }
            kiss_fft(fft,in.data(),out.data());
            for(int k=0;k<fft_size;++k)power[i][k]=out[k].r*out[k].r+out[k].i*out[k].i;
        }
        // Units are sixteenths of a tone per sync-group interval. The
        // symmetric fit reports the carrier at the middle of the frame.
        const int limit=ft4?12:36;
        for(int d=-limit;d<=limit;d+=ft4?2:1)for(int f=-8;f<=8;++f) {
            float sum=0;
            for(int i=0;i<groups;++i) {
                const int bin=f+(2*i-groups+1)*d/2;
                sum+=power[i][(bin+fft_size)%fft_size];
            }
            auto& fit=d?moving:fixed;
            if(sum>fit.power)fit={delay,f,d,sum};
        }
    }
    template<bool coherent=false>
    bool demodulate(Fit fit,Decoded& decoded,int iterations) const {
        if constexpr(coherent)if(!ft4)return false;
        std::array<Complex,coherent?FT4_NN*4:0> bins;
        Complex carrier{1,0};
        std::array<float,FT8_NN*8> amplitudes;
        float peak=0;
        for(int t=0;t<g.symbols;++t) {
            const auto* p=&data[(t+1)*cells+fit.delay];
            const double df=(fit.frequency+fit.drift*(t-.5*(g.symbols-1))/spacing)/ticks;
            auto step=std::polar(1.f,float(-tau*df/cells));
            Complex phase{1,0};
            std::array<Complex,cells> symbol;
            for(int j=0;j<cells;++j) {symbol[j]=p[j]*phase;phase*=step;}
            for(int y=0;y<alphabet;++y) {
                Complex sum{};
                for(int j=0;j<cells;++j)sum+=symbol[j]*tone[y][j];
                const float amplitude=std::abs(sum);
                if(!std::isfinite(amplitude))return false;
                if constexpr(coherent)bins[t*4+y]=sum*carrier;
                else {
                    amplitudes[t*alphabet+y]=amplitude;
                    peak=std::max(peak,amplitude);
                }
            }
            if constexpr(coherent)carrier*=phase;
        }
        if constexpr(coherent) {
            // Adjacent FT4 tones differ by whole cycles per symbol. Carry
            // the fitted residual phase across boundaries, then maximize
            // over both unknown neighbors for each possible middle tone.
            // Only the two non-data ramp symbols lack a full neighborhood.
            for(int t=1;t<FT4_NN-1;++t)for(int y=0;y<4;++y) {
                float best=0;
                for(int left=0;left<4;++left) {
                    const auto pair=bins[4*(t-1)+left]+bins[4*t+y];
                    for(int right=0;right<4;++right)
                        best=std::max(best,std::norm(pair+bins[4*(t+1)+right]));
                }
                if(!std::isfinite(best))return false;
                amplitudes[4*t+y]=std::sqrt(best);
                peak=std::max(peak,amplitudes[4*t+y]);
            }
            for(int y=0;y<4;++y)amplitudes[y]=amplitudes[4*(FT4_NN-1)+y]=0;
        }
        if(!(peak>0))return false;
        // The receiver normalizes the soft metrics by their observed
        // variance. Here their differences use matched amplitudes, with one
        // common scale across the frame. Require the ordinary BP and CRC.
        std::array<std::uint8_t,FT8_NN*8> levels;
        for(int i=0;i<g.symbols*alphabet;++i)
            levels[i]=static_cast<std::uint8_t>(std::lround(255*(amplitudes[i]/peak)));
        ftx_waterfall_t wf{g.symbols,g.symbols,alphabet,1,1,levels.data(),alphabet,g.protocol};
        ftx_candidate_t candidate{};
        ftx_decode_status_t status{};
        if(!ftx_decode_candidate(&wf,&candidate,iterations,&decoded.message,&status))return false;
        decoded.frequency+=fit.frequency*double(sample_rate)/(ticks*g.period);
        decoded.drift=mixed_drift+fit.drift*double(sample_rate)*sample_rate/(ticks*spacing*g.period*g.period);
        decoded.start+=fit.delay*decimation;
        return true;
    }
public:
    explicit Refinement(Geometry geometry):g(geometry),ft4(g.mode==Mode::ft4),
        alphabet(ft4?4:8),groups(ft4?FT4_NUM_SYNC:FT8_NUM_SYNC),
        spacing(ft4?FT4_SYNC_OFFSET:FT8_SYNC_OFFSET),decimation(g.period/cells),
        fft(kiss_fft_alloc(fft_size,0,nullptr,nullptr)) {
        if(!fft)throw std::bad_alloc();
        for(int y=0;y<alphabet;++y)for(int j=0;j<cells;++j)
            tone[y][j]=std::polar(1.f,float(-tau*(y-alphabet/2)*(j+.5-.5/decimation)/cells));
    }
    Refinement(const Refinement&)=delete;
    Refinement& operator=(const Refinement&)=delete;
    ~Refinement(){kiss_fft_free(fft);}
    // A strong chirp may have no stationary Costas peak. Re-index the same
    // half-tone spectra along a few linear tracks, then fit the original
    // samples. Shifts are in half-tones per sync-group interval.
    template<class Visit>
    int drift_candidates(ftx_waterfall_t wf,int first,int last,detail::FtxSearch& search,bool intensive,
                         FtxStatistics& stats,Visit visit) {
        shifted.resize(static_cast<std::size_t>(wf.num_blocks*wf.block_stride));
        const auto* source=wf.mag;
        wf.mag=shifted.data();
        const double pivot=.5*(wf.num_blocks-1);
        const int bins=wf.num_bins;
        int total=0;
        // Reuse one 2x2 waterfall and one shifted scratch plane. The live
        // path keeps its original proposal order and coarse slope spacing.
        // History fills every half-tone slope between the wider endpoints.
        const int radius=intensive?(ft4?6:12):(ft4?1:2);
        for(int slope=1;slope<=radius;++slope)for(int sign:{-1,1}) {
            const int step=sign*slope*(intensive||ft4?1:2);
            for(int row=0;row<2*wf.num_blocks;++row) {
                const int shift=static_cast<int>(std::round(step*(.5*row-pivot)/spacing));
                for(int sub=0;sub<2;++sub) {
                    const int from=((sub+shift)%2+2)%2;
                    const int delta=(sub+shift-from)/2;
                    const auto* in=source+(2*row+from)*bins;
                    auto* out=wf.mag+(2*row+sub)*bins;
                    // Extend the edge value instead of introducing a bright
                    // contrast against an artificial zero padding.
                    const int left=std::max(0,-delta),right=std::max(0,delta);
                    std::fill_n(out,left,in[0]);
                    std::copy_n(in+right,bins-left-right,out+left);
                    std::fill_n(out+bins-right,right,in[bins-1]);
                }
            }
            std::array<ftx_candidate_t,4> candidates;
            const int n=search.find(wf,intensive?4:2,candidates.data(),intensive?10:12,first,last);
            if(intensive)++stats.trajectory_windows;
            total+=n;
            for(int i=0;i<n;++i) {
                const auto& c=candidates[i];
                const double mid=c.time_offset+.5*c.time_sub+.5*(g.symbols-1);
                const double shift=step*(mid-pivot)/spacing;
                visit(wf,c,intensive?shift:std::round(shift),step);
            }
        }
        return total;
    }
    bool decode(std::span<const float> pcm,int start,Decoded& decoded,int slope=0,bool intensive=false) {
        mix(pcm,start,decoded.frequency,slope);
        Fit fixed,moving;
        for(int delay=-10;delay<=10;delay+=2)sync(delay,fixed,moving);
        if(intensive) {
            const int delay=moving.power>fixed.power?moving.delay:fixed.delay;
            for(int neighbor:{delay-1,delay+1})sync(neighbor,fixed,moving);
        }
        const int iterations=intensive?50:25;
        return demodulate(fixed,decoded,iterations)||
            ((intensive||moving.power>fixed.power)&&demodulate(moving,decoded,iterations))||
            (intensive&&ft4&&slope==0&&demodulate<true>(fixed,decoded,iterations));
    }
};

class Channel {
public:
    Channel(detail::FtxSearch& search,Mode mode,bool historical,FtxBrowser::GridCallback callback,bool refine=false,
            FtxBrowser::CalibrationCallback calibration={}):
        search_(search),g_(geometry(mode)),spectrum_(g_),historical_(historical),live_refine_(refine),callback_(std::move(callback)),
        calibration_(std::move(calibration)),calibration_enabled_(bool(calibration_)) {
        if(refine||historical)refinement_=std::make_unique<Refinement>(g_);
        pending_.reserve(static_cast<std::size_t>(g_.period));
        pcm_.reserve(static_cast<std::size_t>((g_.blocks+4)*g_.period));
        magnitudes_.reserve(static_cast<std::size_t>(g_.blocks*spectrum_.wf.block_stride));
    }
    void reset() {
        spectrum_.clear();pending_.clear();pcm_.clear();magnitudes_.clear();remembered_.clear();
        blocks_=0;stats_={};tried_.clear();
    }
    void push(std::span<const float> input) {
        for(const auto value:input) {
            pending_.push_back(std::isfinite(value)?value:0.f);
            if(pending_.size()==static_cast<std::size_t>(g_.period)) {
                process(pending_);pending_.clear();
            }
        }
    }
    const FtxStatistics& statistics()const{return stats_;}
    void calibration_enabled(bool enabled){calibration_enabled_=enabled;}
private:
    detail::FtxSearch& search_;
    Geometry g_;
    Spectrum spectrum_;
    bool historical_,live_refine_;
    FtxBrowser::GridCallback callback_;
    FtxBrowser::CalibrationCallback calibration_;
    bool calibration_enabled_=false;
    unsigned calibration_budget_=0;
    std::vector<float> pending_,pcm_;
    std::vector<std::uint8_t> magnitudes_;
    std::deque<Remembered> remembered_;
    std::unique_ptr<Refinement> refinement_;
    std::deque<std::pair<std::int64_t,int>> tried_;
    std::uint64_t blocks_=0;
    FtxStatistics stats_;
    bool remembered(const Decoded& decoded)const {
        return std::any_of(remembered_.begin(),remembered_.end(),[&](const auto& item) {
            return std::equal(item.payload.begin(),item.payload.end(),decoded.message.payload)&&
                std::abs(item.frequency-decoded.frequency)<.8*sample_rate/g_.period&&std::abs(item.start-decoded.start)<sample_rate;
        });
    }
    void publish(const Decoded& decoded,bool historical) {
        if(remembered(decoded))return;
        Remembered item{};std::copy_n(decoded.message.payload,10,item.payload.begin());
        item.frequency=decoded.frequency;item.start=decoded.start;remembered_.push_back(item);
        while(remembered_.size()>256)remembered_.pop_front();
        ++stats_.decoded;if(historical)++stats_.historical_decoded;
        Config config;config.mode=g_.mode;config.carrier_hz=decoded.frequency;config.historical_search=historical;
        if(callback_)callback_(config,decoded.text,decoded.start,decoded.standard_grid);
        if(calibration_) {
            std::optional<FtxCalibration> measurement;
            if(calibration_enabled_&&decoded.start>=0) {
                const auto type=ftx_message_get_type(&decoded.message);
                const auto bits=[&](unsigned first,unsigned count) {
                    std::uint32_t value=0;
                    for(unsigned n=first;n<first+count;++n)
                        value=(value<<1)|((decoded.message.payload[n/8]>>(7-n%8))&1u);
                    return value;
                };
                const auto call=type==FTX_MESSAGE_TYPE_STANDARD?bits(29,28):
                    type==FTX_MESSAGE_TYPE_ARRL_RTTY?bits(29,28):0;
                char checked_call[14]{};
                // The unpacker also returns success for unresolved hashes.
                // They cannot establish independent sender identities.
                if(call&&ftx_unpack_call28(call,checked_call)&&checked_call[0]!='<') {
                    // A CRC-qualified standard frame still supplies useful
                    // coarse timing when fades prevent precise metrology.
                    // One full symbol conservatively covers its grid error.
                    FtxCalibration baseline;
                    baseline.start_samples=double(decoded.start);
                    baseline.timing_error_samples=g_.period;
                    baseline.carrier_hz=decoded.frequency;baseline.drift_hz_s=decoded.drift;
                    measurement=baseline;
                    if(calibration_budget_) {
                        --calibration_budget_;
                        const auto source=waveform(g_,tones(g_,decoded.message),0);
                        const auto origin=static_cast<std::int64_t>(blocks_*g_.period)-static_cast<std::int64_t>(pcm_.size());
                        detail::FtxClockFit fit(pcm_,source,g_.period);
                        if(auto refined=fit.fit(double(decoded.start-origin),decoded.frequency,decoded.drift)) {
                            refined->start_samples+=origin;measurement=*refined;
                        }
                    }
                    measurement->station_id=call;
                    measurement->grid4=decoded.grid4;
                    // In standard messages bit 57 is the sender's extension
                    // flag. i3 distinguishes /R from /P, while the single
                    // flag says either extension is present. The recipient
                    // may independently be extended without affecting this
                    // sender-side check. Non-standard recognized message
                    // types are measurements, not catalogue location claims.
                    measurement->catalog_ineligible=
                        type!=FTX_MESSAGE_TYPE_STANDARD||bits(57,1)!=0;
                    if(!measurement->catalog_ineligible)
                        measurement->satellite_caller=ftx_caller_hash(checked_call);
                }
            }
            calibration_(config,decoded.text,decoded.start,decoded.standard_grid,measurement);
        }
    }
    enum class Pass { ordinary, intensive, residual };
    std::vector<Decoded> decode(ftx_waterfall_t wf,std::int64_t origin,Pass pass,std::span<const float> pcm) {
        const bool historical=pass!=Pass::ordinary;
        std::array<ftx_candidate_t,240> candidates{};
        const int count=search_.find(wf,historical?240:160,candidates.data(),historical?8:10,
            -g_.first_data,wf.num_blocks-g_.last_data);
        stats_.candidates+=static_cast<unsigned>(count);
        std::vector<Decoded> decoded;
        auto proposal=[&](ftx_candidate_t candidate,double shift=0) {
            Decoded result;result.candidate=candidate;
            result.frequency=(candidate.freq_offset+.5*(candidate.freq_sub+shift))*sample_rate/g_.period;
            // A trailing 2T FFT is centered T before its end. The first half
            // block is centered one full symbol before the symbol midpoint.
            result.start=origin+static_cast<std::int64_t>(std::llround((result.candidate.time_offset+.5*result.candidate.time_sub-1)*g_.period));
            return result;
        };
        auto accept=[&](Decoded result) {
            std::array<char,64> text{};ftx_message_offsets_t offsets{};
            const auto rc=ftx_message_decode(&result.message,nullptr,text.data(),&offsets);
            if(rc==FTX_MESSAGE_RC_ERROR_TYPE&&ftx_message_get_type(&result.message)==FTX_MESSAGE_TYPE_ARRL_RTTY) {
                result.text=roundup(result.message);
                if(result.text.empty())return;
            } else if(rc==FTX_MESSAGE_RC_ERROR_TYPE&&ftx_message_get_type(&result.message)!=FTX_MESSAGE_TYPE_UNKNOWN) {
                // LDPC and CRC passed for a recognized signal type. Keep the
                // clickable carrier without guessing a callsign or content.
                result.text="[unsupported format]";
            } else {
                if(rc!=FTX_MESSAGE_RC_OK||!std::memchr(text.data(),0,FTX_MAX_MESSAGE_LENGTH))return;
                result.text=text.data();if(result.text.empty())return;
                result.standard_grid=ftx_message_get_type(&result.message)==FTX_MESSAGE_TYPE_STANDARD &&
                    offsets.types[2]==FTX_FIELD_GRID && offsets.offsets[2]>=0;
                if(result.standard_grid) {
                    const auto raw=static_cast<unsigned>(((result.message.payload[7]&0x1fu)<<10)|
                        (result.message.payload[8]<<2)|(result.message.payload[9]>>6));
                    if(raw<32400)result.grid4=static_cast<std::uint16_t>(raw+1);
                    else result.standard_grid=false;
                }
            }
            if(std::none_of(decoded.begin(),decoded.end(),[&](const auto& old){return same(old,result,.8*sample_rate/g_.period);}))decoded.push_back(std::move(result));
        };
        for(int n=0;n<count&&decoded.size()<64;++n) {
            auto result=proposal(candidates[n]);
            ftx_decode_status_t status{};
            if(ftx_decode_candidate(&wf,&result.candidate,historical?50:25,&result.message,&status))
                accept(std::move(result));
        }
        if(live_refine_||historical) {
            // First revisit leading sync proposals. In live search, try a
            // given grid point once across overlapping rolling windows.
            const auto pcm_origin=static_cast<std::int64_t>(blocks_*g_.period)-static_cast<std::int64_t>(pcm.size());
            auto fit=[&](Decoded result,int step,std::uint64_t& attempts,int bin_shift=0) {
                const auto start=result.start-pcm_origin;
                if(decoded.size()>=64||start<0||start+g_.symbols*g_.period>static_cast<std::int64_t>(pcm.size()))return;
                if(result.frequency<0||result.frequency>ftx_search_high_hz)return;
                if(!historical) {
                    const auto& c=result.candidate;
                    const auto key=std::pair{result.start,2*c.freq_offset+c.freq_sub+bin_shift};
                    if(std::find(tried_.begin(),tried_.end(),key)!=tried_.end())return;
                    tried_.push_back(key);
                    if(tried_.size()>64)tried_.pop_front();
                }
                auto covered=[&](const auto& old) {
                    return std::abs(old.start-result.start)<=g_.period/2&&
                        std::abs(old.frequency-result.frequency)<=.5*sample_rate/g_.period;
                };
                if(std::any_of(decoded.begin(),decoded.end(),covered)||
                    (!historical&&std::any_of(remembered_.begin(),remembered_.end(),covered)))return;
                if(historical)++attempts;
                if(refinement_->decode(pcm,static_cast<int>(start),result,step,historical)&&
                   (!historical||(result.frequency>=0&&result.frequency<ftx_search_high_hz)))accept(std::move(result));
            };
            auto refine=[&](ftx_candidate_t candidate,double shift,int step) {
                fit(proposal(candidate,shift),step,stats_.trajectory_refinements,int(shift));
            };
            int leading=0;
            while(leading<std::min(historical?10:6,count)&&candidates[leading].score>=(historical?10:12))
                refine(candidates[leading++],0,0);
            // Each hop adds that many complete frame starts. Overlap one
            // block for the half-symbol grid and include the first window.
            const int last=wf.num_blocks-g_.symbols+2;
            const int first=blocks_<static_cast<unsigned>(g_.symbols+2+g_.hop)?0:last-g_.hop-1;
            // As in Matrix carrier-trajectory search, all slopes score the
            // same captured projections. Only the best unsuccessful proposals
            // spend another matched-filter pass over the original samples.
            struct Trial {ftx_candidate_t candidate;double shift;int step;};
            std::vector<Trial> retry;
            auto visit=[&](const ftx_waterfall_t& plane,ftx_candidate_t c,double shift,int step) {
                if(!historical){refine(c,shift,0);return;}
                auto result=proposal(c,shift);
                if(decoded.size()>=64||result.frequency<0||result.frequency>=ftx_search_high_hz||
                   result.start<pcm_origin||result.start+g_.symbols*g_.period>pcm_origin+static_cast<std::int64_t>(pcm.size()))return;
                ftx_decode_status_t status{};
                if(ftx_decode_candidate(&plane,&c,50,&result.message,&status))accept(std::move(result));
                else retry.push_back({c,shift,step});
            };
            stats_.candidates+=refinement_->drift_candidates(wf,first,last,search_,historical,stats_,visit);
            std::stable_sort(retry.begin(),retry.end(),[](const auto& a,const auto& b){
                return a.candidate.score>b.candidate.score;
            });
            for(std::size_t n=0;n<std::min<std::size_t>(retry.size(),12);++n)
                refine(retry[n].candidate,retry[n].shift,retry[n].step);
            // A weak burst can rank far below the first ten sync peaks.
            // Keep the original search intact. Spend six more fits only
            // on newly complete starts in the original Intensive window.
            if(pass==Pass::intensive&&g_.mode==Mode::ft4) {
                std::array<std::pair<int,int>,candidates.size()> ranked;
                int used=0;
                for(int n=leading;n<count;++n) {
                    const auto& c=candidates[n];
                    if(c.time_offset<first||c.time_offset>=last)continue;
                    const auto start=proposal(c).start-pcm_origin;
                    if(start<0||start+g_.symbols*g_.period>static_cast<std::int64_t>(pcm.size()))continue;
                    ranked[used++]={-ft4_contrast(wf,c),n};
                }
                const int limit=std::min(used,6);
                std::partial_sort(ranked.begin(),ranked.begin()+limit,ranked.begin()+used);
                for(int n=0;n<limit;++n)
                    fit(proposal(candidates[ranked[n].second]),0,stats_.contrast_refinements);

                // A caller may return on the same parity after two or four
                // slots. Use only its measured time and frequency. The new
                // frame can carry entirely different text or be absent.
                const auto end=pcm_origin+static_cast<std::int64_t>(pcm.size());
                const auto latest=end-g_.symbols*g_.period;
                const auto previous=latest-g_.hop*g_.period;
                const auto budget=stats_.repeat_refinements+4;
                for(auto it=remembered_.rbegin();it!=remembered_.rend()&&stats_.repeat_refinements<budget;++it) {
                    Decoded next;
                    next.frequency=it->frequency;
                    next.start=it->start+15*sample_rate;
                    if(next.start<=previous)next.start+=15*sample_rate;
                    if(next.start>previous&&next.start<=latest)
                        fit(std::move(next),0,stats_.repeat_refinements);
                }
            }
        }
        return decoded;
    }
    void process(std::span<const float> block) {
        auto row=spectrum_.process(block);
        if(magnitudes_.size()==static_cast<std::size_t>(g_.blocks*spectrum_.wf.block_stride))
            magnitudes_.erase(magnitudes_.begin(),magnitudes_.begin()+spectrum_.wf.block_stride);
        magnitudes_.insert(magnitudes_.end(),row.begin(),row.end());
        const auto capacity=static_cast<std::size_t>((g_.blocks+4)*g_.period);
        if(pcm_.size()+block.size()>capacity)pcm_.erase(pcm_.begin(),pcm_.begin()+static_cast<std::ptrdiff_t>(block.size()));
        pcm_.insert(pcm_.end(),block.begin(),block.end());++blocks_;
        const auto end=static_cast<std::int64_t>(blocks_*g_.period);
        while(!remembered_.empty()&&end-remembered_.front().start>60*sample_rate)remembered_.pop_front();
        if(blocks_<static_cast<unsigned>(g_.symbols+2)||blocks_%g_.hop)return;
        // Clock metrology is opt-in and cannot consume an unbounded number
        // of waveform fits in a crowded successful decode window.
        calibration_budget_=8;
        ++stats_.windows;
        auto wf=spectrum_.wf;wf.num_blocks=static_cast<int>(magnitudes_.size()/wf.block_stride);wf.mag=magnitudes_.data();
        const auto origin=end-static_cast<std::int64_t>(wf.num_blocks*g_.period);
        auto found=decode(wf,origin,Pass::ordinary,pcm_);
        for(const auto& result:found)publish(result,false);
        if(!historical_)return;
        // Revisit the same immutable recorded observations. At most two
        // successfully fitted signals are removed before one residual pass.
        // This remains bounded even in a crowded band or a noise-only stream.
        for(const auto& result:decode(wf,origin,Pass::intensive,pcm_))publish(result,true);
        if(found.empty())return;
        auto residual=pcm_;const auto pcm_origin=end-static_cast<std::int64_t>(residual.size());
        unsigned removed=0;
        for(const auto& result:found) {
            if(removed==2)break;
            if(subtract(residual,pcm_origin,result)){++removed;++stats_.subtractions;}
        }
        if(removed) {
            Spectrum residual_spectrum(g_);
            std::vector<std::uint8_t> residual_magnitudes;
            const auto skip=static_cast<std::size_t>((origin-pcm_origin)/g_.period);
            for(std::size_t offset=0;offset+g_.period<=residual.size();offset+=g_.period) {
                auto next=residual_spectrum.process(std::span<const float>(residual).subspan(offset,static_cast<std::size_t>(g_.period)));
                if(offset/g_.period>=skip)residual_magnitudes.insert(residual_magnitudes.end(),next.begin(),next.end());
            }
            auto residual_wf=residual_spectrum.wf;residual_wf.num_blocks=wf.num_blocks;residual_wf.mag=residual_magnitudes.data();
            for(const auto& result:decode(residual_wf,origin,Pass::residual,residual))publish(result,true);
        }
    }
    bool subtract(std::vector<float>& residual,std::int64_t origin,const Decoded& decoded) {
        const auto source=waveform(g_,tones(g_,decoded.message),decoded.frequency);
        auto start=decoded.start-origin;
        const auto count=static_cast<std::int64_t>(source.size());
        if(start-g_.period<0||start+count+g_.period>static_cast<std::int64_t>(residual.size()))return false;
        // First refine timing with incoherent per-symbol correlations. This
        // tolerates the coarse frequency bin while preserving unknown phase.
        const int timing_step=std::max(1,g_.period/32);
        double best=-1;std::int64_t best_start=start;
        for(int shift=-g_.period/2;shift<=g_.period/2;shift+=timing_step) {
            double score=0;
            for(int symbol=1;symbol<g_.symbols-1;++symbol) {
                std::complex<double> correlation{};
                for(int n=0;n<g_.period;n+=8) {
                    const auto i=static_cast<std::size_t>(symbol*g_.period+n);
                    correlation+=static_cast<double>(residual[static_cast<std::size_t>(start+shift)+i])*std::conj(std::complex<double>(source[i]));
                }
                score+=std::norm(correlation);
            }
            if(score>best){best=score;best_start=start+shift;}
        }
        start=best_start;
        // A phase-continuous known waveform permits fine carrier refinement
        // without assumptions about the callsign or the transmitter software.
        const double frequency_step=sample_rate/(4.*source.size());
        const double radius=sample_rate/(2.*g_.period);
        const auto correlation=[&](std::int64_t at,double frequency,int stride) {
            std::complex<double> value{};
            auto oscillator=std::complex<double>(1,0);
            const auto increment=std::polar(1.,-tau*frequency*stride/sample_rate);
            for(std::size_t n=0;n<source.size();n+=static_cast<unsigned>(stride)) {
                value+=static_cast<double>(residual[static_cast<std::size_t>(at)+n])*std::conj(std::complex<double>(source[n]))*oscillator;
                oscillator*=increment;
            }
            return value;
        };
        double best_frequency=0;best=-1;
        for(double frequency=-radius;frequency<=radius;frequency+=frequency_step) {
            const double score=std::norm(correlation(start,frequency,8));
            if(score>best){best=score;best_frequency=frequency;}
        }
        best=-1;best_start=start;
        for(int shift=-timing_step;shift<=timing_step;shift+=std::max(1,timing_step/8)) {
            const double score=std::norm(correlation(start+shift,best_frequency,8));
            if(score>best){best=score;best_start=start+shift;}
        }
        start=best_start;
        best=-1;double refined=best_frequency;
        for(int n=-4;n<=4;++n) {
            const double frequency=best_frequency+n*frequency_step/4;
            const double score=std::norm(correlation(start,frequency,8));
            if(score>best){best=score;refined=frequency;}
        }
        double xx=0,xy=0,yy=0,rx=0,ry=0,power=0;
        auto oscillator=std::complex<double>(1,0);
        const auto increment=std::polar(1.,tau*refined/sample_rate);
        for(std::size_t n=0;n<source.size();++n) {
            const auto value=std::complex<double>(source[n])*oscillator;
            const double x=value.real(),y=value.imag(),r=residual[static_cast<std::size_t>(start)+n];
            xx+=x*x;xy+=x*y;yy+=y*y;rx+=r*x;ry+=r*y;power+=r*r;oscillator*=increment;
        }
        const double determinant=xx*yy-xy*xy;
        if(!(determinant>1e-12))return false;
        const double a=(rx*yy-ry*xy)/determinant,b=(ry*xx-rx*xy)/determinant;
        const double explained=a*rx+b*ry;
        if(!std::isfinite(explained)||explained<.0003*power)return false;
        oscillator={1,0};
        for(std::size_t n=0;n<source.size();++n) {
            const auto value=std::complex<double>(source[n])*oscillator;
            residual[static_cast<std::size_t>(start)+n]-=static_cast<float>(a*value.real()+b*value.imag());oscillator*=increment;
        }
        return true;
    }
};

class FtxTransmitter final:public detail::WaveTransmitter {
public:
    FtxTransmitter(Config config,std::string text,TextCallback sent,std::span<const double> tones_hz)
        :text_(std::move(text)),sent_(std::move(sent)) {
        const auto g=geometry(config.mode);const auto message=encode(text_);
        const auto complex=waveform(g,tones(g,message),config.carrier_hz,tones_hz);
        pcm_.reserve(complex.size());for(const auto sample:complex)pcm_.push_back(.8f*sample.imag());
    }
    std::size_t read(std::span<float> output)override {
        const auto count=std::min(output.size(),pcm_.size()-position_);
        std::copy_n(pcm_.begin()+static_cast<std::ptrdiff_t>(position_),count,output.begin());position_+=count;
        if(count&&position_==pcm_.size()&&sent_)sent_(text_);
        return count;
    }
private:
    std::string text_;TextCallback sent_;std::vector<float> pcm_;std::size_t position_=0;
};
class FtxReceiver final:public detail::WaveReceiver {
public:
    FtxReceiver(Config config,TextCallback callback):channel_(search_,config.mode,config.historical_search,[callback=std::move(callback)](Config,std::string_view text,std::int64_t,bool) {
        if(callback){std::string line(text);line+='\n';callback(line);}
    }){}
    void push(std::span<const float> input)override{channel_.push(input);}
private:
    detail::FtxSearch search_;
    Channel channel_;
};
}
std::vector<std::complex<float>> ftx_baseband(Mode mode,std::string_view text) {
    const auto g=geometry(mode);
    std::string message(text);
    return waveform(g,tones(g,encode(message)),0);
}
struct FtxBrowser::Impl {
    detail::FtxSearch search;
    Channel ft8,ft4;
    Impl(bool historical,GridCallback callback,bool refine,bool gpu):search(gpu),
        ft8(search,Mode::ft8,historical,callback,refine),ft4(search,Mode::ft4,historical,std::move(callback),refine){}
    Impl(bool historical,CalibrationCallback callback,bool refine,bool gpu):search(gpu),
        ft8(search,Mode::ft8,historical,{},refine,callback),
        ft4(search,Mode::ft4,historical,{},refine,std::move(callback)){}
};
FtxBrowser::FtxBrowser(bool historical,Callback callback):FtxBrowser(historical,
    [callback=std::move(callback)](Config config,std::string_view text,std::int64_t) {if(callback)callback(config,text);}){}
FtxBrowser::FtxBrowser(bool historical,TimedCallback callback):FtxBrowser(historical,
    [callback=std::move(callback)](Config config,std::string_view text,std::int64_t start,bool) {
        if(callback)callback(config,text,start);
    }){}
FtxBrowser::FtxBrowser(bool historical,GridCallback callback,bool refine,bool gpu)
    :impl_(std::make_unique<Impl>(historical,std::move(callback),refine,gpu)){}
FtxBrowser::FtxBrowser(bool historical,CalibrationCallback callback,bool refine,bool gpu)
    :impl_(std::make_unique<Impl>(historical,std::move(callback),refine,gpu)){}
FtxBrowser::~FtxBrowser()=default;
void FtxBrowser::push(std::span<const float> input){impl_->ft8.push(input);impl_->ft4.push(input);}
void FtxBrowser::reset(){impl_->ft8.reset();impl_->ft4.reset();impl_->search.gpu_windows=0;}
void FtxBrowser::gpu_enabled(bool enabled){impl_->search.gpu_enabled(enabled);}
void FtxBrowser::calibration_enabled(bool enabled){impl_->ft8.calibration_enabled(enabled);impl_->ft4.calibration_enabled(enabled);}
FtxStatistics FtxBrowser::statistics()const {
    auto result=impl_->ft8.statistics();const auto& other=impl_->ft4.statistics();
    result.gpu_status=impl_->search.status;result.gpu_windows=impl_->search.gpu_windows;
    result.trajectory_windows+=other.trajectory_windows;
    result.trajectory_refinements+=other.trajectory_refinements;
    result.contrast_refinements+=other.contrast_refinements;
    result.repeat_refinements+=other.repeat_refinements;
    result.windows+=other.windows;result.candidates+=other.candidates;result.decoded+=other.decoded;
    result.subtractions+=other.subtractions;result.historical_decoded+=other.historical_decoded;return result;
}
std::uint64_t ftx_waveform_samples(Mode mode) {
    const auto g=geometry(mode);
    return static_cast<std::uint64_t>(g.period)*g.symbols;
}
namespace detail {
std::uint64_t ftx_samples(Config config,std::string_view text) {
    // Use the same packing validation as the transmitter. All supported
    // packets of a given mode have the same number of symbols.
    std::string message(text);
    (void)encode(message);
    return ftx_waveform_samples(config.mode);
}
std::unique_ptr<WaveTransmitter> ftx_transmitter(Config config,std::string text,TextCallback sent,
                                               std::span<const double> tones_hz) {
    validate(config);validate_ft_tones(config,tones_hz);
    return std::make_unique<FtxTransmitter>(config,std::move(text),std::move(sent),tones_hz);
}
std::unique_ptr<WaveReceiver> ftx_receiver(Config config,TextCallback text){return std::make_unique<FtxReceiver>(config,std::move(text));}
}
}
