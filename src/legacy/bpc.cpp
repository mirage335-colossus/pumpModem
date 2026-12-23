#include "datapump/legacy/bpc.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <complex>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <utility>

namespace datapump::legacy {
namespace {
constexpr std::uint64_t rate=8000,frame_samples=20*rate;
constexpr double tau=2*std::numbers::pi;
using Complex=std::complex<double>;
using Digits=std::array<unsigned,19>;

// Each symbol carries two bits. The first symbol selects the 20-second
// boundary. The other symbols describe the start of that frame in UTC+8.
std::optional<std::int64_t> time_code(const Digits& d) {
    if(d[0]>2||d[1]!=0)return {};
    unsigned first_parity=d[9]&1u,second_parity=d[18]&1u;
    for(unsigned i=0;i<9;++i)first_parity+=std::popcount(d[i]);
    for(unsigned i=10;i<18;++i)second_parity+=std::popcount(d[i]);
    if((first_parity&1u)||(second_parity&1u))return {};
    const unsigned hour=(d[2]<<2|d[3]),minute=(d[4]<<4|d[5]<<2|d[6]);
    const unsigned week=d[7]<<2|d[8],day=d[10]<<4|d[11]<<2|d[12];
    const unsigned month=d[13]<<2|d[14];
    const unsigned yy=(d[18]>>1)<<6|d[15]<<4|d[16]<<2|d[17];
    if(hour>11||minute>59||week>7||yy>99||!day||!month||month>12)return {};
    const auto date=std::chrono::year{2000+static_cast<int>(yy)}/month/day;
    if(!date.ok())return {};
    const auto days=std::chrono::sys_days{date};
    const unsigned weekday=std::chrono::weekday{days}.iso_encoding();
    // Documentation uses both 0 and 7 for Sunday.
    if(week!=weekday&&!(week==0&&weekday==7))return {};
    const auto utc=days.time_since_epoch()+std::chrono::hours{
        static_cast<int>(hour)+static_cast<int>(d[9]>>1)*12-8}+
        std::chrono::minutes{minute}+std::chrono::seconds{d[0]*20};
    return std::chrono::duration_cast<std::chrono::milliseconds>(utc).count();
}
}

struct BpcDecoder::Impl {
    // One 10 ms coherent audio measurement per bin. A complete frame plus
    // a small search margin fits in the fixed-size ring.
    static constexpr unsigned bin_samples=80, bins_per_second=100;
    static constexpr unsigned history_size=2100;
    Announce announce;
    double carrier;
    static constexpr unsigned pieces=4,frequency_trials=9;
    Complex oscillator{1.,0.},rotation,sum{};
    std::array<Complex,pieces> partial{};
    std::array<std::array<Complex,pieces>,frequency_trials> corrections{};
    double power=0.;
    unsigned within=0;
    std::uint64_t count=0,bins=0;
    std::array<double,history_size> envelope{};
    struct Candidate {
        std::int64_t utc;
        std::uint64_t start,first_seen;
        double score;
    };
    std::optional<Candidate> candidate;
    std::optional<std::pair<std::int64_t,std::uint64_t>> previous_frame;

    Impl(Announce cb,double hz):announce(std::move(cb)),carrier(hz),
        rotation(std::polar(1.,-tau*hz/rate)) {
        if(!std::isfinite(hz)||hz<100||hz>3900)
            throw std::invalid_argument("BPC audio carrier must be between 100 and 3900 Hz");
        // A 10 ms coherent bin has a null at 100 Hz tuning error. Combine
        // shorter pieces over a modest beat-frequency search instead.
        for(unsigned f=0;f<frequency_trials;++f) {
            const double offset=15.*(static_cast<int>(f)-static_cast<int>(frequency_trials/2));
            for(unsigned p=0;p<pieces;++p)
                corrections[f][p]=std::polar(1.,-tau*offset*p*(bin_samples/pieces)/rate);
        }
    }
    double mean(std::uint64_t start,unsigned first,unsigned last) const {
        double value=0.;
        for(unsigned i=first;i<last;++i)value+=envelope[(start+i)%history_size];
        return value/(last-first);
    }
    std::optional<std::pair<std::int64_t,double>> evaluate(std::uint64_t start) const {
        Digits digits{};
        double score=0.;
        // Each data second starts with reduced carrier power and returns to
        // full power after 100, 200, 300 or 400 ms. Measure the local edge
        // contrast to tolerate slow fading without a global amplitude gate.
        for(unsigned second=1;second<20;++second) {
            const auto at=start+second*bins_per_second;
            const double before=mean(at-100,90,98),early=mean(at,2,8);
            if(before<1e-6||early>before*.78)return {};
            double best=0.;
            unsigned digit=0;
            for(unsigned q=0;q<4;++q) {
                const unsigned edge=(q+1)*10;
                const double left=mean(at,edge-3,edge-1);
                const double right=mean(at,edge+1,edge+3);
                const double contrast=(right-left)/std::max({left,right,1e-9});
                if(contrast>best) {best=contrast;digit=q;}
            }
            if(best<.24)return {};
            const double high=mean(at,55,90);
            if(high<1e-6||early>high*.76)return {};
            digits[second-1]=digit;
            score+=best+std::max(0.,1.-early/before);
        }
        // Frame marker has no carrier reduction. A persistent dip here
        // usually indicates a one-second displacement of the data fields.
        const double marker=mean(start,10,90);
        const double marker_first=mean(start,2,8);
        if(marker<1e-6||marker_first<marker*.70)return {};
        if(const auto utc=time_code(digits))return std::pair{*utc,score};
        return {};
    }
    void finish_candidate() {
        const auto best=*candidate;
        candidate.reset();
        const auto sample=best.start*bin_samples;
        if(previous_frame&&best.utc-previous_frame->first==20000&&
           sample>=previous_frame->second) {
            const auto delta=sample-previous_frame->second;
            if(delta>=frame_samples-160&&delta<=frame_samples+160&&announce)
                announce(carrier,TimeSource::bpc,best.utc,sample);
        }
        previous_frame=std::pair{best.utc,sample};
    }
    void analyse() {
        if(bins<20*bins_per_second)return;
        const auto start=bins-20*bins_per_second;
        const auto result=evaluate(start);
        if(result) {
            const auto [utc,score]=*result;
            if(candidate&&(candidate->utc!=utc||start>candidate->first_seen+40))
                finish_candidate();
            if(!candidate)candidate=Candidate{utc,start,start,score};
            else if(score>candidate->score) {candidate->start=start;candidate->score=score;}
        }
        if(candidate&&start>=candidate->first_seen+40)finish_candidate();
    }
    void push(std::span<const float> pcm) {
        for(float sample:pcm) {
            const double x=std::isfinite(sample)?sample:0.;
            sum+=x*oscillator;power+=x*x;
            partial[within/(bin_samples/pieces)]+=x*oscillator;
            oscillator*=rotation;
            ++count;
            if(count%rate==0)oscillator/=std::abs(oscillator);
            if(++within<bin_samples)continue;
            double coherent=std::norm(sum);
            for(const auto& correction:corrections) {
                Complex value{};
                for(unsigned p=0;p<pieces;++p)value+=partial[p]*correction[p];
                coherent=std::max(coherent,std::norm(value));
            }
            const double quality=power>1e-20?std::min(1.,2.*coherent/(bin_samples*power)):0.;
            const double amp=2.*std::sqrt(coherent)/bin_samples;
            envelope[bins%history_size]=quality>=.35?amp:0.;
            ++bins;within=0;sum={};partial={};power=0.;
            analyse();
        }
    }
};
BpcDecoder::BpcDecoder(Announce announce,double carrier_hz):
    impl_(std::make_unique<Impl>(std::move(announce),carrier_hz)) {}
BpcDecoder::~BpcDecoder()=default;
void BpcDecoder::push(std::span<const float> pcm) {impl_->push(pcm);}
}
