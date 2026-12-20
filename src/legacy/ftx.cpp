#include "datapump/legacy/ftx.hpp"
#include <ft8/decode.h>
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
std::vector<Complex> waveform(const Geometry& g,const std::vector<std::uint8_t>& symbols,double frequency) {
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
        phase=std::remainder(phase+step[n+g.period],tau);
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
    explicit Spectrum(Geometry geometry):g(geometry),nfft(2*g.period),bins(static_cast<int>(3900.*g.period/sample_rate)+1),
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
    std::int64_t start=0;
    bool standard_grid=false;
};
struct Remembered {std::array<std::uint8_t,10> payload;double frequency;std::int64_t start;};
bool same(const Decoded& a,const Decoded& b,double frequency_tolerance) {
    return std::memcmp(a.message.payload,b.message.payload,10)==0&&std::abs(a.frequency-b.frequency)<frequency_tolerance&&std::abs(a.start-b.start)<sample_rate;
}

class Channel {
public:
    Channel(Mode mode,bool historical,FtxBrowser::GridCallback callback):g_(geometry(mode)),spectrum_(g_),historical_(historical),callback_(std::move(callback)) {
        pending_.reserve(static_cast<std::size_t>(g_.period));
        pcm_.reserve(static_cast<std::size_t>((g_.blocks+4)*g_.period));
        magnitudes_.reserve(static_cast<std::size_t>(g_.blocks*spectrum_.wf.block_stride));
    }
    void reset() {
        spectrum_.clear();pending_.clear();pcm_.clear();magnitudes_.clear();remembered_.clear();
        blocks_=0;stats_={};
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
private:
    Geometry g_;
    Spectrum spectrum_;
    bool historical_;
    FtxBrowser::GridCallback callback_;
    std::vector<float> pending_,pcm_;
    std::vector<std::uint8_t> magnitudes_;
    std::deque<Remembered> remembered_;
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
    }
    std::vector<Decoded> decode(ftx_waterfall_t wf,std::int64_t origin,bool historical) {
        std::array<ftx_candidate_t,240> candidates{};
        const int count=ftx_find_candidates_range(&wf,historical?240:160,candidates.data(),historical?8:10,
            -g_.first_data,wf.num_blocks-g_.last_data);
        stats_.candidates+=static_cast<unsigned>(count);
        std::vector<Decoded> decoded;
        for(int n=0;n<count&&decoded.size()<64;++n) {
            Decoded result;result.candidate=candidates[static_cast<std::size_t>(n)];
            ftx_decode_status_t status{};
            if(!ftx_decode_candidate(&wf,&result.candidate,historical?50:25,&result.message,&status))continue;
            std::array<char,64> text{};ftx_message_offsets_t offsets{};
            const auto rc=ftx_message_decode(&result.message,nullptr,text.data(),&offsets);
            if(rc==FTX_MESSAGE_RC_ERROR_TYPE&&ftx_message_get_type(&result.message)==FTX_MESSAGE_TYPE_ARRL_RTTY) {
                result.text=roundup(result.message);
                if(result.text.empty())continue;
            } else if(rc==FTX_MESSAGE_RC_ERROR_TYPE&&ftx_message_get_type(&result.message)!=FTX_MESSAGE_TYPE_UNKNOWN) {
                // LDPC and CRC passed for a recognized signal type. Keep the
                // clickable carrier without guessing a callsign or content.
                result.text="[unsupported format]";
            } else {
                if(rc!=FTX_MESSAGE_RC_OK||!std::memchr(text.data(),0,FTX_MAX_MESSAGE_LENGTH))continue;
                result.text=text.data();if(result.text.empty())continue;
                result.standard_grid=ftx_message_get_type(&result.message)==FTX_MESSAGE_TYPE_STANDARD &&
                    offsets.types[2]==FTX_FIELD_GRID && offsets.offsets[2]>=0;
            }
            result.frequency=(result.candidate.freq_offset+.5*result.candidate.freq_sub)*sample_rate/g_.period;
            // A trailing 2T FFT is centered T before its end. The first half
            // block is centered one full symbol before the symbol midpoint.
            result.start=origin+static_cast<std::int64_t>(std::llround((result.candidate.time_offset+.5*result.candidate.time_sub-1)*g_.period));
            if(std::none_of(decoded.begin(),decoded.end(),[&](const auto& old){return same(old,result,.8*sample_rate/g_.period);}))decoded.push_back(std::move(result));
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
        ++stats_.windows;
        auto wf=spectrum_.wf;wf.num_blocks=static_cast<int>(magnitudes_.size()/wf.block_stride);wf.mag=magnitudes_.data();
        const auto origin=end-static_cast<std::int64_t>(wf.num_blocks*g_.period);
        auto found=decode(wf,origin,false);
        for(const auto& result:found)publish(result,false);
        if(!historical_)return;
        // Revisit the same immutable recorded observations. At most two
        // successfully fitted signals are removed before one residual pass.
        // This remains bounded even in a crowded band or a noise-only stream.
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
            for(const auto& result:decode(residual_wf,origin,true))publish(result,true);
        } else {
            // Extra BP iterations revisit weak surviving synchronization
            // hypotheses even when no strong signal can first be subtracted.
            for(const auto& result:decode(wf,origin,true))publish(result,true);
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
    FtxTransmitter(Config config,std::string text,TextCallback sent):text_(std::move(text)),sent_(std::move(sent)) {
        const auto g=geometry(config.mode);const auto message=encode(text_);
        const auto complex=waveform(g,tones(g,message),config.carrier_hz);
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
    FtxReceiver(Config config,TextCallback callback):channel_(config.mode,config.historical_search,[callback=std::move(callback)](Config,std::string_view text,std::int64_t,bool) {
        if(callback){std::string line(text);line+='\n';callback(line);}
    }){}
    void push(std::span<const float> input)override{channel_.push(input);}
private:
    Channel channel_;
};
}
std::vector<std::complex<float>> ftx_baseband(Mode mode,std::string_view text) {
    const auto g=geometry(mode);
    std::string message(text);
    return waveform(g,tones(g,encode(message)),0);
}
struct FtxBrowser::Impl {
    Channel ft8,ft4;
    Impl(bool historical,GridCallback callback):ft8(Mode::ft8,historical,callback),ft4(Mode::ft4,historical,std::move(callback)){}
};
FtxBrowser::FtxBrowser(bool historical,Callback callback):FtxBrowser(historical,
    [callback=std::move(callback)](Config config,std::string_view text,std::int64_t) {if(callback)callback(config,text);}){}
FtxBrowser::FtxBrowser(bool historical,TimedCallback callback):FtxBrowser(historical,
    [callback=std::move(callback)](Config config,std::string_view text,std::int64_t start,bool) {
        if(callback)callback(config,text,start);
    }){}
FtxBrowser::FtxBrowser(bool historical,GridCallback callback):impl_(std::make_unique<Impl>(historical,std::move(callback))){}
FtxBrowser::~FtxBrowser()=default;
void FtxBrowser::push(std::span<const float> input){impl_->ft8.push(input);impl_->ft4.push(input);}
void FtxBrowser::reset(){impl_->ft8.reset();impl_->ft4.reset();}
FtxStatistics FtxBrowser::statistics()const {
    auto result=impl_->ft8.statistics();const auto& other=impl_->ft4.statistics();
    result.windows+=other.windows;result.candidates+=other.candidates;result.decoded+=other.decoded;
    result.subtractions+=other.subtractions;result.historical_decoded+=other.historical_decoded;return result;
}
namespace detail {
std::uint64_t ftx_samples(Config config,std::string_view text) {
    const auto g=geometry(config.mode);
    // Use the same packing validation as the transmitter. All supported
    // packets of a given mode have the same number of symbols.
    std::string message(text);
    (void)encode(message);
    return static_cast<std::uint64_t>(g.period)*g.symbols;
}
std::unique_ptr<WaveTransmitter> ftx_transmitter(Config config,std::string text,TextCallback sent){return std::make_unique<FtxTransmitter>(config,std::move(text),std::move(sent));}
std::unique_ptr<WaveReceiver> ftx_receiver(Config config,TextCallback text){return std::make_unique<FtxReceiver>(config,std::move(text));}
}
}
