// Controlled post-IF trials, reusing the maintained scheduled-grid experiment.
#define main original_scheduled_experiment
#include "../scheduled.cpp"
#undef main
#include "matrix/coded_mfsk.hpp"
#include <chrono>
#include <fstream>
#include <string>

namespace {
Case trial(unsigned words) {
    auto c=make_case(words,0,false);
    if (words==1) {
        c.p.fec_channel=FecChannel::parse("0");
        c.p.validate();
        c.opening=UtcTime(std::chrono::milliseconds(1798563457024));
        c.first=utc_transmit_word_address(c.p,c.opening,0);
        if (c.first!=878204813 || c.words[0]!=1004 || c.p.tone_samples()!=1280)
            throw std::runtime_error("field identity changed");
        matrix::detail::TransmissionWordContext ctx(c.p,c.key,c.first,
            utc_opening_address(c.opening,c.p),c.words);
        const auto w=ctx.prepare(0);
        c.ideal=modulate(c.p,w.schedule,w.payload,1.f,w.adjacent);
        std::ifstream in("20261229-1652/field/reference/C.tones.tsv");
        std::string header; std::getline(in,header);
        double t,d,payload,j,hz,e,m,l,p;
        const auto mask=w.payload^w.schedule.word_mask;
        if (w.schedule.tones.size()!=128) throw std::runtime_error("wrong field tone count");
        for (unsigned k=0;k<128;++k) {
            if (!(in>>t>>d>>payload>>j>>hz>>e>>m>>l>>p) || j!=k ||
                hz!=c.p.position_hz(w.schedule.tones[k].position[mask]))
                throw std::runtime_error("field tone mismatch");
        }
    }
    if (!c.search.so131_jump_recovery || c.search.quiet_slots!=5 ||
         !c.search.mfsk_offset_windows || c.p.iq_rate_hz()!=8000 ||
         c.ideal.size()%c.p.tone_samples()) throw std::runtime_error("scheduled search changed");
    return c;
}
auto relay(const Case& c,const std::vector<Sample>& drive,double gain,double tau) {
    auto out=drive;
    Simulation s;
    s.fm_relay=FmRelay{.path=FmPath::limiter,.uplink_cn0_db_hz=155.,
        .deviation_scale=gain,.discriminator_highpass_hz=1./(2.*std::numbers::pi*tau),
        .so131_compensation=false};
    matrix::detail::render_fm_relay(out,c.p,c.key,c.first,utc_opening_address(c.opening,c.p),c.words,s,{});
    return out;
}
std::vector<Sample> signal(const Case& c,const std::string& which) {
    const auto drive=inverse(c,0);
    auto z=relay(c,drive,1.25,.555);
    const size_t hold=c.p.tone_samples(), mid=z.size()/2;
    if (mid%hold) throw std::runtime_error("midpoint is not a tone boundary");
    if (which=="noise") return std::vector<Sample>(z.size());
    if (which=="fit") return z;
    if (which=="late" || which=="step" || which=="fast" || which=="fastest") {
        // Both filters run from t=0. At the switch, align only constant phase.
        const auto alt=which=="late" ? relay(c,drive,1.20631,.545) :
                       which=="step" ? relay(c,drive,1.04,.67) :
                       relay(c,drive,1.25,which=="fast" ? .15 : .05);
        const Sample phase=z[mid-1]*std::conj(alt[mid-1]);
        for (size_t k=mid;k<z.size();++k) z[k]=phase*alt[k];
        return z;
    }
    // An extreme visibility control, applied after the full relay simulation.
    if (which=="gap" || which=="gap80") std::fill_n(z.begin(),mid,Sample{});
    if (which=="gap") return z;
    const int span=which=="gap80" ? 80 : std::stoi(which);
    // From +span to -span halfway through DATA, measured from 20% to 80%
    // of each hold. The extra frequency has zero mean over each hold.
    double phase=0.;
    for (size_t k=0;k<z.size();++k) {
        const double fraction=(double(k%hold)+.5)/hold-.5;
        const double hz=(k<mid ? span : -span)*fraction/.6;
        z[k]*=Sample(std::polar(1.,phase));
        phase+=2.*std::numbers::pi*hz/c.p.iq_rate_hz();
    }
    return z;
}
void run(Case c,const std::string& which,double cn0,unsigned seed,bool jumps,bool service) {
    const auto data=signal(c,which);
    c.search.so131_jump_recovery=jumps;
    Receiver rx(c.p,c.key,c.search);
    constexpr size_t lead=16000;
    rx.set_capture_utc(c.opening-std::chrono::seconds(2),.150);
    const size_t end=lead+data.size()+13*c.p.max_word_samples()+12000;
    std::mt19937 rng(seed);
    std::normal_distribution<float> normal(0.f,float(std::sqrt(4000.*std::pow(10.,-.1*cn0))));
    unsigned decoded=0,bad=0,quiet=0,retries=0,early=0;
    bool complete=false;
    std::vector<Sample> buf(16000);
    unsigned tracks=0;
    const auto before=std::chrono::steady_clock::now();
    for (size_t at=0;at<end && !complete;at+=buf.size()) {
        size_t n=std::min(buf.size(),end-at);
        for (size_t i=0;i<n;++i) {
            const auto k=at+i;
            buf[i]=Sample{normal(rng),normal(rng)};
            if (k>=lead && k-lead<data.size()) buf[i]+=data[k-lead];
        }
        for (const auto& r:rx.push(std::span(buf).first(n))) {
            if (r.scored_through>at+n) throw std::runtime_error("unobserved samples scored");
            if (r.decision==Decision::data) {
                if (decoded>=c.words.size() || r.payload!=c.words[decoded] ||
                    r.ordinal!=utc_transmit_word_address(c.p,c.opening,decoded)) ++bad;
                ++decoded;
                retries+=r.so131_jumps;
                tracks+=r.so131_tracks;
                early+=r.scored_through<=lead+data.size()/2;
            }
            quiet+=r.decision==Decision::quiet || r.decision==Decision::complete;
            if (r.decision==Decision::complete) complete=true;
        }
    }
    const auto wall=std::chrono::duration<double>(std::chrono::steady_clock::now()-before).count();
    if (rx.processing().input_gaps) throw std::runtime_error("dropped input");
    if (which=="noise" && (decoded || quiet || complete)) throw std::runtime_error("false noise decision");
    const bool pass=decoded==c.words.size() && !bad && quiet==5 && complete;
    std::cout<<c.words.size()<<'\t'<<c.p.tone_samples()/8.<<'\t'<<which<<'\t'<<cn0<<'\t'<<seed
        <<'\t'<<jumps<<'\t'<<decoded<<'\t'<<bad<<'\t'<<early<<'\t'<<retries<<'\t'<<quiet<<'\t'<<complete<<'\t'<<pass;
    if (service) std::cout<<'\t'<<tracks<<'\t'<<rx.processing().received<<'\t'<<wall
                          <<'\t'<<detail::MfskBank::workspace(c.p,c.search);
    std::cout<<std::endl;
}
}
int main(int argc,char** argv) try {
    if (argc==1) {
        std::cout<<"words\thold_ms\tcase\tcn0_dBHz\tseed\tjumps_enabled\tdecoded\twrong\tby_midpoint\tvia_jumps\tquiet\tcomplete\texact\n";
        return 0;
    }
    const bool service=argc==7 && std::string_view(argv[6])=="--service";
    if (argc!=6 && !service) throw std::runtime_error("words case cn0 seed jump_switch [--service]");
    run(trial(std::stoul(argv[1])),argv[2],std::stod(argv[3]),std::stoul(argv[4]),std::stoi(argv[5])!=0,service);
    return 0;
} catch (const std::exception& e) {std::cerr<<e.what()<<'\n'; return 2;}
