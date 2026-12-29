// Bounded SO-131 narrow-grid validation. Run only against native in-tree code.
#include "gui/matrix/satellite_link.hpp"
#include "datapump/crypto.hpp"
#include "datapump/matrix/link_plan.hpp"
#include "datapump/matrix/receiver.hpp"
#include <iostream>
#include "matrix/fm_relay.hpp"

#include <algorithm>
#include <array>
#include <iomanip>
#include <random>

using namespace datapump;
using namespace datapump::matrix;

namespace {
struct Case {
    Profile p;
    Search search;
    Crypto key=Crypto::amateur();
    UtcTime opening;
    std::uint64_t first;
    std::vector<std::uint16_t> words;
    std::vector<Sample> ideal;
};

Case make_case(unsigned count,unsigned sequence,bool biased,bool recorded_opening=false) {
    using namespace datapump::gui::matrix_ui;
    const auto mode=std::ranges::find(satellite::catalog(),101101,&satellite::Mode::norad);
    if(mode==satellite::catalog().end())throw std::runtime_error("Missing SO-131");
    SatelliteSettings settings;
    settings.fill_pass=true;
    auto bank=pass_receive_plans(*mode,mode->uplink_hz,settings);
    if(bank.empty())throw std::runtime_error("No calendar");
    const auto& plan=*std::ranges::min_element(bank,{},[&](const LinkPlan& l){return std::abs(count*l.word_seconds-25.);});
    Case c;
    c.p=plan.profile;
    if(!plan.fits || !c.p.so131_narrow || c.p.tone_spacing_hz()!=62.5 ||
       c.p.mfsk_interleave_depth()!=(count==1?2:5) ||
       std::abs(plan.word_seconds-(count==1?20.48:6.144))>1.e-6)
        throw std::runtime_error("Scheduled geometry changed since the experiment");
    c.search=plan.search;
    c.search.compute=Compute::cpu;
    c.search.workers=1;
    c.search.keep_detector=false;
    c.search.track_helper=false;
    c.search.satellite_carrier_tracking=true;
    c.search.quiet_slots=satellite_quiet_slots;
    c.search.clock_sync=ClockSync{};
    c.opening=utc_data_start_at_or_after(recorded_opening
        ? UtcTime(std::chrono::milliseconds(1798515951616))
        : UtcTime(std::chrono::seconds(1798515950+360*(1+sequence))),c.p);
    c.first=utc_transmit_word_address(c.p,c.opening,0);
    std::mt19937 rng(19490+sequence);
    for(unsigned i=0;i<count;++i) {
        auto word=static_cast<std::uint16_t>(count==1?1004:rng()%1024);
        if(biased && count>1) {
            const auto schedule=matrix::detail::transmission_word_schedule(c.p,c.key,c.first,i,utc_opening_address(c.opening,c.p));
            const double target=i<count/2?-111.328125:-236.328125;
            double best=1.e9;
            for(unsigned candidate=0;candidate<1024;++candidate) {
                double mean=0.;
                for(const auto& tone:schedule.tones)
                    mean+=c.p.position_hz(tone.position[candidate^schedule.word_mask]);
                const double error=std::abs(mean/schedule.tones.size()-target);
                if(error<best){best=error;word=static_cast<std::uint16_t>(candidate);}
            }
        }
        c.words.push_back(word);
    }
    matrix::detail::TransmissionWordContext context(c.p,c.key,c.first,
        utc_opening_address(c.opening,c.p),c.words);
    for(std::size_t i=0;i<c.words.size();++i) {
        const auto w=context.prepare(i);
        auto samples=modulate(c.p,w.schedule,w.payload,1.f,w.adjacent);
        c.ideal.insert(c.ideal.end(),samples.begin(),samples.end());
    }
    return c;
}

std::vector<Sample> inverse(const Case& c,int which) {
    auto result=c.ideal;
    if(which==3)return result;
    if(which==0) {
        matrix::detail::precompensate_so131(result,c.p,c.key,c.first,
            utc_opening_address(c.opening,c.p),c.words,{});
    } else {
        satellite::So131Precompensation inv(c.p.iq_rate_hz(),0.,
            satellite::so131_low_hz,satellite::so131_high_hz,which==1);
        for(auto& z:result)z*=Sample(std::polar(1.,inv.correction(z)));
    }
    return result;
}

void measure(std::span<const Sample> drive,const Profile& p) {
    constexpr double r=2.*std::numbers::pi;
    double low=1.e9,high=-1.e9;
    unsigned clipped=0,pinned=0,seen=0;
    for(std::size_t i=1;i<drive.size();++i) {
        if(drive[i]==Sample{}||drive[i-1]==Sample{})continue;
        const double f=std::arg(std::complex<double>(drive[i])*std::conj(std::complex<double>(drive[i-1])))
            *p.iq_rate_hz()/r;
        low=std::min(low,f);high=std::max(high,f);++seen;
        clipped+=f<satellite::so131_low_hz-.01||f>satellite::so131_high_hz+.01;
        pinned+=std::abs(f-satellite::so131_low_hz)<=.01||std::abs(f-satellite::so131_high_hz)<=.01;
    }
    std::cout<<low<<'\t'<<high<<'\t'<<seen<<'\t'<<clipped<<'\t'<<pinned<<'\t';
}

struct ToneError {double mean=0.,rms=0.,max_abs=0.;};
ToneError tone_error(const Case& c,std::span<const Sample> source) {
    matrix::detail::TransmissionWordContext context(c.p,c.key,c.first,
        utc_opening_address(c.opening,c.p),c.words);
    std::vector<double> errors;
    std::size_t word_start=0;
    for(std::size_t wi=0;wi<c.words.size();++wi) {
        const auto word=context.prepare(wi);
        const auto masked=word.payload^word.schedule.word_mask;
        for(std::size_t ti=0;ti<word.schedule.tones.size();++ti) {
            const auto center=word_start+c.p.tone_offset(ti,word.schedule.ordinal)+c.p.tone_samples()/2;
            constexpr std::size_t radius=32;
            double measured=0.;unsigned n=0;
            for(std::size_t i=center-radius;i<center+radius;++i) {
                if(i==0||i>=source.size()||source[i]==Sample{}||source[i-1]==Sample{})continue;
                measured+=std::arg(std::complex<double>(source[i])*std::conj(std::complex<double>(source[i-1])))
                    *c.p.iq_rate_hz()/(2.*std::numbers::pi);
                ++n;
            }
            if(n) errors.push_back(measured/n-c.p.position_hz(word.schedule.tones[ti].position[masked]));
        }
        word_start+=c.p.word_samples(word.schedule.ordinal);
    }
    ToneError result;
    if(errors.empty())return result;
    for(const auto e:errors)result.mean+=e;
    result.mean/=errors.size();
    double square=0.;
    for(const auto e:errors) {
        const auto centered=e-result.mean;
        square+=centered*centered;
        result.max_abs=std::max(result.max_abs,std::abs(centered));
    }
    result.rms=std::sqrt(square/errors.size());
    return result;
}
struct ProbeResult {bool complete=false;unsigned words=0,quiet=0,jumps=0,bad=0;double error_mean=0.,error_rms=0.,error_max=0.;};
ProbeResult decode(const Case& c,std::vector<Sample> source,double gain,double tau_s,unsigned seed,double db) {
    Simulation path;
    path.fm_relay=FmRelay{.path=FmPath::limiter,.uplink_cn0_db_hz=155.,.deviation_scale=gain,
        .discriminator_highpass_hz=1./(2.*std::numbers::pi*tau_s),.so131_compensation=false};
    matrix::detail::render_fm_relay(source,c.p,c.key,c.first,utc_opening_address(c.opening,c.p),c.words,path,{});
    const auto errors=tone_error(c,source);
    const auto data_end=source.size();
    const auto tail=13*c.p.max_word_samples()+12000;
    source.resize(data_end+tail);
    const float noise_std=static_cast<float>(std::sqrt(4000.*std::pow(10.,-.1*db)));
    std::mt19937 rng(seed);
    std::normal_distribution<float> normal(0.f,noise_std);
    Receiver rx(c.p,c.key,c.search);
    rx.set_capture_utc(c.opening,.150);
    ProbeResult out;
    out.error_mean=errors.mean;out.error_rms=errors.rms;out.error_max=errors.max_abs;
    std::vector<Sample> noisy(16000);
    for(std::size_t at=0;at<source.size();at+=noisy.size()) {
        const auto n=std::min(noisy.size(),source.size()-at);
        for(std::size_t i=0;i<n;++i)
            noisy[i]=source[at+i]+Sample{normal(rng),normal(rng)};
        for(const auto& receipt:rx.push(std::span(noisy).first(n))) {
            if(receipt.decision==Decision::data) {
                if(out.words>=c.words.size()||receipt.payload!=c.words[out.words]||
                   receipt.ordinal!=utc_transmit_word_address(c.p,c.opening,out.words))++out.bad;
                ++out.words;out.jumps+=receipt.so131_jumps;
            }
            if(receipt.decision==Decision::quiet||receipt.decision==Decision::complete)++out.quiet;
            if(receipt.decision==Decision::complete)out.complete=true;
        }
        if(out.complete)break;
    }
    return out;
}
}

int main() try {
    std::cout<<std::fixed<<std::setprecision(3);
    std::cout<<"words\tsequence\tcase\tcompensation\trelay\tdrive_min_hz\tdrive_max_hz\tsteps\toutside"
               "\tat_limit\tcn0_db_hz\tcomplete\tdecoded\twrong\tquiet\tjumps\tmean_hz\tcentered_rms_hz\tcentered_peak_hz\n";
    // Keep the same noise realization for all four exciters and both downlink levels.
    for(unsigned count:{1u,9u,30u}) for(unsigned sequence=0;sequence<(count==30?1u:2u);++sequence)
        for(bool biased:{false,true}) {
            if(count==1&&biased)continue;
            const auto c=make_case(count,sequence,biased,count==1&&sequence==1);
            constexpr std::array methods{"adaptive","fixed","previous","off"};
            for(unsigned method=0;method<methods.size();++method) {
                const auto driven=inverse(c,method);
                for(bool late:{false,true}) {
                    if(!late && method>1)continue;
                    const unsigned seed=20261229+count*1000+sequence*100+(biased?20:0)+late;
                    for(double db:{31.,count==1?21.:25.}) {
                        if(!late && db!=31.)continue;
                        const auto received=decode(c,driven,late?1.20631:1.25,late?.545:.555,seed,db);
                        std::cout<<count<<'\t'<<sequence<<'\t'<<(biased?"biased":"varied")<<'\t'
                                 <<methods[method]<<'\t'<<(late?"late":"fit")<<'\t';
                        measure(driven,c.p);
                        std::cout<<db<<'\t'<<received.complete<<'\t'<<received.words<<'\t'<<received.bad
                                 <<'\t'<<received.quiet<<'\t'<<received.jumps<<'\t'<<received.error_mean
                                 <<'\t'<<received.error_rms<<'\t'<<received.error_max<<std::endl;
                    }
                }
            }
        }
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
