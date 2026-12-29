// Offline trial C through successively weaker instances of the fitted relay.
#define main original_scheduled_experiment
#include "../scheduled.cpp"
#undef main
#include <string>

Case field_case(unsigned variant,unsigned count,bool biased) {
    if(count!=1) return make_case(count,variant,biased);
    auto c=make_case(1,0,false);
    c.p.fec_channel=FecChannel::parse("0");
    c.opening=UtcTime(std::chrono::milliseconds(1798563457024));
    c.first=utc_transmit_word_address(c.p,c.opening,0);
    if(c.first!=878204813 || c.words[0]!=1004 || c.p.tone_samples()!=1280)
        throw std::runtime_error("Field schedule identity changed");
    if(variant) {
        c.opening=utc_data_start_at_or_after(c.opening+std::chrono::seconds(360*variant),c.p);
        c.first=utc_transmit_word_address(c.p,c.opening,0);
        c.words[0]=variant==1?379:822;
    }
    detail::TransmissionWordContext context(c.p,c.key,c.first,utc_opening_address(c.opening,c.p),c.words);
    auto w=context.prepare(0);
    c.ideal=modulate(c.p,w.schedule,w.payload,1.f,w.adjacent);
    return c;
}

int main(int argc,char** argv) try {
    if(argc==1) {
        std::cout<<"words\tcase\tbiased\tinverse\tstrength\tcn0_dBHz\tseed\tdecoded\twrong\tquiet\tcomplete\tvia_jumps\texact\tcentered_rms_Hz\n";
        return 0;
    }
    if(argc!=8) throw std::runtime_error("inverse[0..3] highpass-strength cn0 seed case words biased");
    const unsigned variant=std::stoul(argv[5]);
    const unsigned count=std::stoul(argv[6]);
    const bool biased=std::stoi(argv[7])!=0;
    auto c=field_case(variant,count,biased);
    const unsigned method=std::stoul(argv[1]),seed=std::stoul(argv[4]);
    const double strength=std::stod(argv[2]),cn0=std::stod(argv[3]);
    if(method>3 || strength<0. || strength>1.) throw std::runtime_error("invalid case");
    auto source=inverse(c,method);
    Simulation channel;
    channel.fm_relay=FmRelay{.path=FmPath::limiter,.uplink_cn0_db_hz=155.,.deviation_scale=1.25,
        .discriminator_highpass_hz=strength*satellite::so131_fitted_highpass_hz,.so131_compensation=false};
    detail::render_fm_relay(source,c.p,c.key,c.first,utc_opening_address(c.opening,c.p),c.words,channel,{});
    auto error=tone_error(c,source);
    constexpr size_t lead=16000;
    const auto end=lead+source.size()+13*c.p.max_word_samples()+12000;
    Receiver rx(c.p,c.key,c.search);
    rx.set_capture_utc(c.opening-std::chrono::seconds(2),.150);
    std::mt19937 rng(seed);
    std::normal_distribution<float> noise(0.f,float(std::sqrt(4000.*std::pow(10.,-.1*cn0))));
    unsigned decoded=0,wrong=0,quiet=0,jumps=0;
    bool complete=false;
    std::vector<Sample> block(16000);
    for(size_t at=0;at<end&&!complete;at+=block.size()) {
        auto n=std::min(block.size(),end-at);
        for(size_t i=0;i<n;++i) {
            auto k=at+i;
            block[i]={noise(rng),noise(rng)};
            if(k>=lead&&k-lead<source.size())block[i]+=source[k-lead];
        }
        for(const auto& r:rx.push(std::span(block).first(n))) {
            if(r.scored_through>at+n)throw std::runtime_error("unobserved input scored");
            if(r.decision==Decision::data) {
                wrong+=decoded>=c.words.size() || r.payload!=c.words[decoded] ||
                    r.ordinal!=utc_transmit_word_address(c.p,c.opening,decoded);
                ++decoded;jumps+=r.so131_jumps;
            }
            quiet+=r.decision==Decision::quiet||r.decision==Decision::complete;
            complete|=r.decision==Decision::complete;
        }
    }
    if(rx.processing().input_gaps)throw std::runtime_error("input gap");
    #ifdef SO131_BASELINE
    constexpr const char* labels[]={"adaptive","fixed","previous","off"};
#else
    constexpr const char* labels[]={"regularized","fixed_regularized","previous","off"};
#endif
    bool exact=decoded==c.words.size()&&!wrong&&quiet==5&&complete;
    std::cout<<count<<'\t'<<variant<<'\t'<<biased<<'\t'<<labels[method]<<'\t'<<strength<<'\t'<<cn0<<'\t'<<seed<<'\t'<<decoded<<'\t'
        <<wrong<<'\t'<<quiet<<'\t'<<complete<<'\t'<<jumps<<'\t'<<exact<<'\t'<<error.rms<<std::endl;
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 2;}
