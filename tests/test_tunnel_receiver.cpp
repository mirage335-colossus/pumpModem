#include "datapump/tunnel/receiver.hpp"
#include "datapump/tunnel/transmit.hpp"
#include "search_fft.hpp"
#include <complex>

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>
#include <numbers>
#include <random>
#include <stdexcept>

using namespace datapump::tunnel;
namespace {
void check(bool yes,const char* message) {if(!yes)throw std::runtime_error(message);}
std::vector<std::uint8_t> content(unsigned divider,bool page=false) {
    std::vector<std::uint8_t> result(stripe_bytes(divider,page));
    for(std::size_t i=0;i<result.size();++i)result[i]=static_cast<std::uint8_t>(i*173+29);
    return result;
}
void alphabet_checks() {
    for(auto c:payload_alphabet()) {
        check(c>32&&c<127&&std::popcount(unsigned(c))%2==0,"nonprintable or changing NRZI endpoint");
        unsigned run=0;
        for(unsigned bit=0;bit<8;++bit) {
            if((c>>bit)&1u)check(++run<5,"stuffing-dependent Tunnel alphabet");else run=0;
        }
    }
    check(rate_dividers==std::array<unsigned,8>{1,2,3,5,10,25,50,100},"rate divider list");
    for(unsigned divider:rate_dividers)for(bool page:{false,true}) {
        const auto bytes=content(divider,page);
        const auto payload=encode_payload(divider,0,bytes,0,false,page);
        check(payload.size()==payload_bytes(divider,page)&&payload.size()<=256,"payload geometry");
        check(bytes.size()==stripe_bytes(divider,page),"stripe geometry");
    }
}
void check_page(unsigned divider,bool regenerated) {
    auto expected=content(divider,true);
    if(regenerated&&(divider==10||divider==100))expected.front()^=1;
    const bool half=divider==5&&regenerated;
    const auto ordinal=static_cast<unsigned>(160/stripe_bytes(divider,true)-1);
    const auto payload=encode_payload(divider,ordinal,expected,0,half,true);
    auto pcm=transmit(regenerated?"DP0SNX":"AB3PI",regenerated?"DP0SNX":"ARISS",payload,
        TransmitOptions{.path_repeated=regenerated,.opening_flags=static_cast<std::uint8_t>(regenerated?4:45)});
    pcm.insert(pcm.begin(),73,0.f);
    Search search{.frequency_radius_hz=0,.workers=1,.page=true};
    const auto result=detect(pcm,divider,search);
    check(result.has_value(),"native page payload missing");
    check(result->ordinal==ordinal&&result->record_slot==0&&result->data==expected,
          "page ciphertext or identity changed through regeneration");
    check(result->end_sample-result->start_sample==payload.size()*samples_per_character,
          "page receive geometry changed");
    if(divider==1&&!regenerated) {
        auto noisy=pcm;
        std::mt19937 rng(0x1a7);std::normal_distribution<float> noise(0,.004f);
        for(auto& x:noisy)x+=noise(rng);
        const auto weak=detect(noisy,divider,search);
        check(weak&&weak->data==expected,"short-sync 1x page failed benign strong-AWGN reception");
    }
}
void check_frame(unsigned divider,bool regenerated) {
    auto expected=content(divider);
    // Repeated binary rows must work with either phase increment.
    if(regenerated&&(divider==10||divider==100))expected.front()^=1;
    const unsigned ordinal=fixed_record_bytes/stripe_bytes(divider)-1;
    const auto payload=encode_payload(divider,ordinal,expected,2);
    auto pcm=transmit(regenerated?"DP0SNX":"AB3PI",regenerated?"DP0SNX":"ARISS",payload,
        TransmitOptions{.path_repeated=regenerated,.opening_flags=static_cast<std::uint8_t>(regenerated?4:45)});
    pcm.insert(pcm.begin(),137,0.f);
    pcm.resize(pcm.size()+229,0.f);
    const auto start=std::chrono::steady_clock::now();
    const auto result=detect(pcm,divider,Search{.frequency_radius_hz=0,.workers=1});
    std::cerr<<"divider "<<divider<<" regenerated "<<regenerated<<" detected "<<bool(result)
             <<" in "<<std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()<<" s";
    if(result)std::cerr<<" ordinal "<<result->ordinal<<" slot "<<result->record_slot<<" sync "<<result->sync_score
                       <<" identity "<<result->ordinal_score<<" confidence "<<result->confidence;
    std::cerr<<'\n';
    check(result.has_value(),"native regenerated payload missing");
    check(result->ordinal==ordinal&&result->record_slot==2&&result->data==expected,"ciphertext or ordinal changed through packet regeneration");
    if((divider==1&&!regenerated)||(divider==5&&regenerated)) {
        const auto partial=std::span(pcm).first(result->end_sample-2*samples_per_character);
        check(!detect(partial,divider,Search{.frequency_radius_hz=0,.workers=1}),
              "an incomplete internal payload sync was consumed as a weak complete alias");
    }
    check(result->end_sample-result->start_sample==payload.size()*samples_per_character&&
          result->end_sample<=pcm.size(),"received header changed payload geometry");
}
std::vector<float> distorted(std::vector<float> pcm,double offset,double ppm,double cn0,unsigned seed) {
    // Translate actual independently framed TX audio with the shared FFT
    // analytic projection. The receive clock then runs at a separate rate.
    namespace fft=datapump::modem::detail::search_fft;
    const auto n=std::bit_ceil(2*pcm.size());
    fft::FloatPlan plan(n);
    std::vector<std::complex<float>> analytic(n);
    for(std::size_t i=0;i<pcm.size();++i)analytic[i]={pcm[i],0};
    fft::fft(analytic,false,plan);
    for(std::size_t i=1;i<n/2;++i)analytic[i]*=2.f;
    for(std::size_t i=n/2;i<n;++i)analytic[i]={};
    fft::fft(analytic,true,plan);
    for(std::size_t i=0;i<pcm.size();++i)
        pcm[i]=(analytic[i]*std::polar(1.f,static_cast<float>(2*std::numbers::pi*offset*i/sample_rate))).real();
    const double factor=1.+ppm*1e-6;
    std::vector<float> shifted(static_cast<std::size_t>(pcm.size()*factor));
    for(std::size_t i=0;i<shifted.size();++i) {
        const double at=i/factor;
        const auto k=std::min(pcm.size()-1,static_cast<std::size_t>(at));
        shifted[i]=std::lerp(pcm[k],pcm[std::min(pcm.size()-1,k+1)],static_cast<float>(at-k));
    }
    std::mt19937 random(seed);
    const double variance=.7*.7*.5*(sample_rate/2.)/std::pow(10.,cn0/10.);
    std::normal_distribution<float> noise(0,static_cast<float>(std::sqrt(variance)));
    for(auto& x:shifted)x+=noise(random);
    return shifted;
}
void weak_offset() {
    for(const unsigned divider:{5u,100u})for(int sign:{-1,1}) {
        const auto expected=content(divider);
        const auto ordinal=static_cast<unsigned>(fixed_record_bytes/stripe_bytes(divider)-1);
        const auto tx=transmit("N0CALL","ARISS",encode_payload(divider,ordinal,expected,1));
        const double cn0=divider==5?34.:24.;
        auto pcm=distorted(tx,sign*2.2,sign*70.,cn0,0x2453);
        const auto result=detect(pcm,divider,Search{.workers=1});
        if(divider==5&&sign==1) {
            const auto control=content(1);
            const auto raw=transmit("N0CALL","ARISS",encode_payload(1,0,control,1));
            const auto noisy=distorted(raw,sign*2.2,sign*70.,cn0,0x2453);
            const auto received=detect(noisy,1,Search{.workers=1});
            check(!received||received->data!=control,
                  "matched weak fixture did not distinguish the gain from divided reception");
        }
        std::cerr<<"weak divider "<<divider<<" C/N0 "<<cn0<<" Hz dB offset "<<sign*2.2
                 <<" Hz clock "<<sign*70<<" ppm received "<<bool(result);
        if(result)std::cerr<<" fitted "<<result->frequency_offset_hz<<" Hz sync "<<result->sync_score
                          <<" identity "<<result->ordinal_score;
        std::cerr<<'\n';
        check(result&&result->ordinal==ordinal&&result->record_slot==1&&result->data==expected,
              "weak divided payload failed with independent carrier and sample clock errors");
        check(std::abs(result->frequency_offset_hz)<=3.&&result->frequency_uncertainty_hz>=3.,
              "phase-aliased audio center was declared as a precise calibration");
    }
}
void earliest_complete() {
    const auto bytes=content(1);
    for(unsigned ordinal=0;ordinal+1<fixed_record_bytes/stripe_bytes(1);++ordinal) {
        auto first=transmit("N0CALL","ARISS",encode_payload(1,ordinal,bytes),TransmitOptions{.opening_flags=1});
        auto last=transmit("DP0SNX","DP0SNX",encode_payload(1,ordinal+1,bytes),TransmitOptions{.opening_flags=1});
        std::mt19937 rng(0x49f);std::normal_distribution<float> noise(0,.035f);
        for(auto& x:first)x=.5f*x+noise(rng);
        first.insert(first.end(),last.begin(),last.end());
        check(first.size()<4*sample_rate,"two payload test outside capture limit");
        const auto result=detect(first,1,Search{.frequency_radius_hz=0,.workers=1});
        check(result&&result->ordinal==ordinal,"later payload consumed an earlier complete ciphertext stripe");
    }
}
double tone_residual(std::span<const float> pcm,double hz) {
    double cc=0,ss=0,cs=0,xc=0,xs=0,energy=0;
    for(std::size_t i=0;i<pcm.size();++i) {
        const double phase=2*std::numbers::pi*hz*i/sample_rate;
        const double c=std::cos(phase),s=std::sin(phase),x=pcm[i];
        cc+=c*c;ss+=s*s;cs+=c*s;xc+=x*c;xs+=x*s;energy+=x*x;
    }
    const double det=cc*ss-cs*cs;
    const double fit=(ss*xc*xc+cc*xs*xs-2*cs*xc*xs)/det;
    return std::max(0.,energy-fit)/std::max(1e-20,energy);
}
void long_physical_tones() {
    for(unsigned divider:{5,10,100})for(unsigned bit:{0,1}) {
        std::vector<std::uint8_t> bytes(stripe_bytes(divider),bit?0xff:0);
        const auto payload=encode_payload(divider,0,bytes);
        const auto pcm=transmit("AB3PI","ARISS",payload);
        const auto found=detect(pcm,divider,Search{.frequency_radius_hz=0,.workers=1});
        check(found&&found->data==bytes,"constant binary stripe lost its physical line state");
        const auto body=found->start_sample+payload_header_characters(divider)*samples_per_character;
        const auto hold=body+(bit?2:1)*samples_per_bit;
        const auto tone=std::span(pcm).subspan(hold,5*samples_per_bit);
        const double low=tone_residual(tone,1200.),high=tone_residual(tone,2200.);
        check(std::min(low,high)<1e-10,"regenerated payload did not contain the required five native tone intervals");
        const auto longer=std::span(pcm).subspan(hold-samples_per_bit,7*samples_per_bit);
        check(std::min(tone_residual(longer,1200.),tone_residual(longer,2200.))>.01,
              "native packet padding was misreported as an arbitrarily slow continuous tone");
        check(found->byte_confidence.size()==bytes.size()&&std::all_of(found->byte_confidence.begin(),
              found->byte_confidence.end(),[](float q){return std::isfinite(q)&&q>=0&&q<=1;}),
              "fixed byte confidence missing or outside bounds");
    }
}
void half_shift() {
    const auto expected=content(5);
    const auto original=encode_payload(5,24,expected,3);
    const auto shifted=encode_payload(5,24,expected,3,true);
    check(original.size()==shifted.size()&&original!=shifted,"alternate sweep changed public extent or did not interleave");
    const auto pcm=transmit("W5ABC-15","DP0SNX",shifted,TransmitOptions{.path_repeated=true,.opening_flags=4});
    const auto got=detect(pcm,5,Search{.frequency_radius_hz=0,.workers=1});
    check(got&&got->ordinal==24&&got->record_slot==3&&got->data==expected&&
          got->byte_confidence.size()==expected.size(),"half-shifted stripe did not restore canonical bytes and identity");
    bool denied=false;
    try{(void)encode_payload(10,0,content(10),0,true);}catch(const std::invalid_argument&){denied=true;}
    check(denied,"unsupported half-shift format silently enabled");
}
void interrupted_quality() {
    const auto expected=content(5);
    auto pcm=transmit("N0CALL","ARISS",encode_payload(5,0,expected),TransmitOptions{.opening_flags=3});
    const auto clean=detect(pcm,5,Search{.frequency_radius_hz=0,.workers=1});
    check(clean&&clean->data==expected,"missing clean interruption control");
    const auto body=clean->start_sample+payload_header_characters(5)*samples_per_character;
    const auto at=body+(clean->end_sample-body)/3;
    std::fill_n(pcm.begin()+static_cast<std::ptrdiff_t>(at),120*48,0.f);
    std::mt19937 rng(0x5017);std::normal_distribution<float> noise(0,
        static_cast<float>(std::sqrt(.245*24000/std::pow(10.,3.4))));
    for(auto& x:pcm)x+=noise(rng);
    const auto interrupted=detect(pcm,5,Search{.frequency_radius_hz=0,.workers=1});
    check(interrupted&&interrupted->byte_confidence.size()==expected.size()&&
          std::any_of(interrupted->byte_confidence.begin(),interrupted->byte_confidence.end(),
              [](float value){return value<.25f;}),"noise-only body interval remained a confident ciphertext byte");
}
void noise_control() {
    std::mt19937 random(0x8f539);
    std::normal_distribution<float> noise(0,.3f);
    std::vector<float> pcm(2*sample_rate);
    for(auto& x:pcm)x=noise(random);
    check(!detect(pcm,5,Search{.frequency_radius_hz=0,.workers=1}),"white noise manufactured a ciphertext stripe");
    for(std::size_t i=0;i<pcm.size();++i)pcm[i]=.7f*std::cos(2*std::numbers::pi*1700.25*i/sample_rate);
    check(!detect(pcm,100,Search{.frequency_radius_hz=0,.workers=1}),"steady carrier manufactured a ciphertext stripe");
    pcm[500]=std::numeric_limits<float>::quiet_NaN();
    check(!detect(pcm,5),"nonfinite capture admitted");
}
}
int main()try {
    alphabet_checks();
    for(unsigned divider:rate_dividers)for(bool repeat:{false,true})check_frame(divider,repeat);
    for(unsigned divider:rate_dividers)for(bool repeat:{false,true})check_page(divider,repeat);
    weak_offset();long_physical_tones();half_shift();interrupted_quality();earliest_complete();noise_control();
    std::cout<<"Tunnel raw payload receiver checks passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
