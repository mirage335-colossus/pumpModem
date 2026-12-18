#include "datapump/legacy/wspr.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>

namespace datapump::legacy {
namespace {
// The public WSPR synchronization vector. The data bit selects tone 0/2
// and this bit adds 0/1. Both transmission lengths use the same code.
constexpr std::string_view sync_bits=
    "110000001000111000100101111000"
    "000010010100000010110011010001"
    "101000011010101010010010110001"
    "101010001000001001001110110011"
    "010001110000010100110000000110"
    "101100011000";
constexpr int symbols=162;
static_assert(sync_bits.size()==symbols);
constexpr auto permutation=[] {
    std::array<unsigned,symbols> order{};
    unsigned next=0;
    for(unsigned i=0;i<256;++i) {
        unsigned reversed=0;
        for(unsigned j=0;j<8;++j)reversed=2*reversed+((i>>j)&1u);
        if(reversed<symbols)order[next++]=reversed;
    }
    return order;
}();
using Data=std::array<int,symbols>;

// A bounded beam for strong signals. With a perfect hard decision the
// correct path never incurs a penalty. No 2^31-state trellis or retries.
std::optional<std::uint64_t> decoded_word(const Data& data) {
    struct Path {std::uint64_t payload=0;std::uint32_t state=0;unsigned errors=0;};
    constexpr std::size_t beam=32;
    std::array<Path,beam> paths{};
    std::array<Path,2*beam> expanded{};
    std::size_t count=1;
    for(unsigned step=0;step<81;++step) {
        std::size_t end=0;
        for(std::size_t i=0;i<count;++i)for(unsigned input=0;input<=(step<50?1u:0u);++input) {
            auto next=paths[i];
            next.state=(next.state<<1)|input;
            if(step<50)next.payload=(next.payload<<1)|input;
            const auto check=[&](unsigned offset,std::uint32_t taps) {
                const int bit=data[permutation[step*2+offset]];
                if(bit>=0&&bit!=(std::popcount(next.state&taps)&1))++next.errors;
            };
            check(0,0xF2D05351u);check(1,0xE4613C47u);
            if(next.errors<=6)expanded[end++]=next;
        }
        if(!end)return {};
        count=std::min(end,beam);
        std::partial_sort(expanded.begin(),expanded.begin()+count,expanded.begin()+end,
            [](const Path& a,const Path& b){return a.errors<b.errors;});
        std::copy_n(expanded.begin(),count,paths.begin());
    }
    if(count>1&&paths[0].errors==paths[1].errors)return {};
    return paths[0].payload;
}

std::string unpack(std::uint64_t message) {
    const auto power=static_cast<int>(message&127)-64;
    const auto grid=static_cast<unsigned>((message>>7)&32767);
    auto id=static_cast<unsigned>(message>>22);
    if(power<0||power>60||(power%10!=0&&power%10!=3&&power%10!=7)||
       grid>=32400||id>=37*36*10*27*27*27)return {};
    constexpr std::string_view alphabet="0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ ";
    std::string call(6,' ');
    for(int pos=5;pos>=3;--pos) {
        call[pos]=alphabet[10+id%27];id/=27;
    }
    call[2]=alphabet[id%10];id/=10;
    call[1]=alphabet[id%36];call[0]=alphabet[id/36];
    if(call.front()==' ')call.erase(0,1);
    while(call.back()==' ')call.pop_back();
    if(call.find(' ')!=std::string::npos||call.size()<3)return {};
    const auto longitude=179-grid/180,latitude=grid%180;
    const std::string square{char('A'+longitude/10),char('A'+latitude/10),
                             char('0'+longitude%10),char('0'+latitude%10)};
    return call+" "+square+" "+std::to_string(power)+" dBm";
}

constexpr std::size_t peak_limit=12;
struct Frame {
    std::array<double,peak_limit> peaks{};
    std::size_t count=0;
};
struct Hit {std::uint64_t at=0;double frequency=0;bool full=false;};
struct Band {
    const double spacing;
    const std::string name;
    // A symbol is exactly 16/3 spectrum hops for either bank. Align the
    // current frame one hop before the final symbol center so the longer
    // FFT can finish without assuming silence beyond the captured audio.
    std::array<Frame,864> ring{};
    std::uint64_t hops=0;
    std::array<Hit,32> hits{};
    Band(double hz,std::string label):spacing(hz),name(std::move(label)) {}
    const Frame& at(int offset,int length) const {
        static const Frame empty{};
        // For the last symbol use the newest measured peak directly. This
        // is a slightly early sample, avoiding an unconditional erasure.
        const int back=std::max(0,((length-1-offset)*16+1)/3-1);
        if(hops<=static_cast<unsigned>(back))return empty;
        return ring[(hops-1-static_cast<unsigned>(back))%ring.size()];
    }
    bool repeated(double center,bool full) const {
        return std::any_of(hits.begin(),hits.end(),[&](const auto& prior) {
            return prior.at&&prior.full==full&&hops-prior.at<100&&
                   std::abs(center-prior.frequency)<1.5*spacing;
        });
    }
    void report(double center,bool full,std::string text,const WsprDecoder::Callback& send) {
        auto oldest=std::min_element(hits.begin(),hits.end(),[](const auto& a,const auto& b){return a.at<b.at;});
        *oldest={hops,center,full};
        if(send)send(center,name+" "+text);
    }
    void search(int length,int first,const WsprDecoder::Callback& send) {
        const bool full=length==symbols;
        const int last=length-1-first;
        const auto& left=at(first,length);
        const auto& right=at(last,length);
        if(!left.count||!right.count)return;
        // Anchor the frequency and a modest linear drift using known sync
        // parity at both ends. Try either sideband, keeping audio Hz positive.
        for(std::size_t a=0;a<left.count;++a)for(std::size_t b=0;b<right.count;++b) {
            if(std::abs(left.peaks[a]-right.peaks[b])>spacing*7.)continue;
            for(int reverse:{0,3})for(int lo:{0,2})for(int hi:{0,2}) {
                const int t1=(lo+(sync_bits[first]-'0'))^reverse;
                const int t2=(hi+(sync_bits[last]-'0'))^reverse;
                const double start=left.peaks[a]-(t1-1.5)*spacing;
                const double finish=right.peaks[b]-(t2-1.5)*spacing;
                const auto step=(finish-start)/(last-first);
                if(std::abs(step)>.025*spacing)continue;
                const double center=.5*(start+finish);
                if(repeated(center,full))continue;
                Data data{};
                int missed=0;
                std::array<unsigned,4> used{};
                for(int i=0;i<length;++i) {
                    const double low=start+(i-first)*step-1.5*spacing;
                    const auto& frame=at(i,length);
                    int tone=-1;
                    // Choose the strongest observed peak within the channel
                    // before checking sync. Never select a tone by parity.
                    for(std::size_t j=0;j<frame.count;++j) {
                        const double value=(frame.peaks[j]-low)/spacing;
                        if(value<-.40||value>3.40)continue;
                        const auto nearest=static_cast<int>(std::round(value));
                        if(std::abs(value-nearest)<=.40)tone=nearest^reverse;
                        break;
                    }
                    if(tone<0||(tone&1)!=sync_bits[i]-'0') {
                        data[i]=-1;
                        if(++missed>(full?10:3))break;
                    } else {
                        ++used[tone];data[i]=tone/2;
                    }
                }
                if(missed>(full?10:3)||*std::min_element(used.begin(),used.end())<3)continue;
                if(!full)report(center,false,"sync only",send);
                else if(auto word=decoded_word(data)) {
                    const auto message=unpack(*word);
                    report(center,true,message.empty()?"coded frame, other format":message,send);
                }
            }
        }
    }
    void push(std::span<const double> peaks,const WsprDecoder::Callback& send) {
        auto& next=ring[hops%ring.size()];next.count=0;
        for(double f:peaks)if(std::isfinite(f)&&f>=80.&&f<=3900.) {
            next.peaks[next.count++]=f;
            if(next.count==peak_limit)break;
        }
        ++hops;
        // Either pair can seed the same fit. A single faded symbol at an
        // anchor must not veto an otherwise recoverable transmission.
        for(int first:{5,7}) {
            if(hops>=328)search(64,first,send);
            if(hops>=850)search(symbols,first,send);
        }
    }
};
}
struct WsprDecoder::Impl {
    Callback announce;
    Band fast{12000./8192.,"WSPR-2"},slow{12000./65536.,"WSPR-15"};
    explicit Impl(Callback cb):announce(std::move(cb)) {}
};
WsprDecoder::WsprDecoder(Callback announce):impl_(std::make_unique<Impl>(std::move(announce))) {}
WsprDecoder::~WsprDecoder()=default;
void WsprDecoder::spectrum(std::size_t fft_size,std::span<const double> peaks) {
    if(fft_size==4096)impl_->fast.push(peaks,impl_->announce);
    if(fft_size==65536)impl_->slow.push(peaks,impl_->announce);
}
}
