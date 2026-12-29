// Offline TO-108 beacon and 145.890 MHz carrier search. Uses the existing
// capture loader / timestamp / Doppler code in ../project.cpp.
#define main earlier_capture_project_main
#include "../project.cpp"
#undef main

#include <random>

extern "C" {
void* fftwf_plan_dft_r2c_1d(int,float*,float (*)[2],unsigned);
void fftwf_execute(void*);
void fftwf_destroy_plan(void*);
}

namespace {
constexpr int kRate=48000, kN=24000, kBins=kN/2+1, kHop=12000;
constexpr double kC=299792.458;
constexpr double kBeacon=145910000.;
struct Peak { double residual=0, rf=0, snr=0, power=0; };
struct Window { double t=0, dial=0, predicted=0; std::vector<Peak> peaks; };
struct Pair { double t=0, residual=0, fw_rf=0, nm_rf=0, score=0, difference=0, fw_snr=0, nm_snr=0; };
double range_rate(const Capture&c,double t) {
    const double p=t-c.orbit_epoch; if(p<0||p+1>=c.range_rates.size()) throw std::runtime_error("capture time outside orbit table");
    const auto j=static_cast<std::size_t>(std::floor(p)); return std::lerp(c.range_rates.at(j),c.range_rates.at(j+1),p-j);
}
double current_dial(const Capture&c,double t) {
    auto i=std::upper_bound(c.commands.begin(),c.commands.end(),std::make_pair(t,1.e30));
    if(i==c.commands.begin()) throw std::runtime_error("no receiver dial command at window time");
    return std::prev(i)->second;
}
double median(std::vector<double> v) {
    if(v.empty()) return NAN;
    auto m=v.begin()+v.size()/2; std::nth_element(v.begin(),m,v.end()); return *m;
}
std::vector<Window> scan(const Capture&c,double nominal,double width) {
    if(c.sample_rate!=kRate) throw std::runtime_error("capture loader did not supply expected 48 kHz audio");
    std::vector<float> input(kN); std::vector<std::array<float,2>> output(kBins);
    void* plan=fftwf_plan_dft_r2c_1d(kN,input.data(),reinterpret_cast<float(*)[2]>(output.data()),64);
    if(!plan) throw std::runtime_error("could not create FFT plan");
    std::vector<double> hann(kN); for(int i=0;i<kN;++i) hann[i]=.5-.5*std::cos(2.*std::numbers::pi*i/(kN-1));
    std::vector<Window> windows;
    const double first=c.epoch+.5, last=c.epoch+double(c.audio.size())/kRate-.5;
    for(double t=first;t<=last;t+=double(kHop)/kRate) {
        const auto center=std::llround((t-c.epoch)*kRate), begin=center-kN/2;
        if(begin<0||begin+kN>static_cast<long long>(c.audio.size())) continue;
        const double dial=current_dial(c,t), predicted=nominal*(1.-range_rate(c,t)/kC);
        const double center_audio=predicted-dial;
        for(int i=0;i<kN;++i) input[i]=float(c.audio[begin+i])*float(hann[i]);
        fftwf_execute(plan);
        const int lo=std::max(2,int(std::ceil((center_audio-width)*kN/kRate)));
        const int hi=std::min(kBins-3,int(std::floor((center_audio+width)*kN/kRate)));
        if(hi<=lo) continue;
        std::vector<double> p(kBins); for(int b=0;b<kBins;++b) p[b]=double(output[b][0])*output[b][0]+double(output[b][1])*output[b][1];
        auto local=[&](int b){return (p[b-2]+p[b-1]+p[b]+p[b+1]+p[b+2])/5.;};
        std::vector<int> maxima;
        for(int b=lo+2;b<=hi-2;++b) if(local(b)>=local(b-1)&&local(b)>=local(b+1)) maxima.push_back(b);
        std::sort(maxima.begin(),maxima.end(),[&](int a,int b){return local(a)>local(b);});
        Window w; w.t=t; w.dial=dial; w.predicted=predicted;
        for(int b:maxima) {
            const double audio_hz=double(b)*kRate/kN, rf=dial+audio_hz, residual=rf-predicted;
            if(std::any_of(w.peaks.begin(),w.peaks.end(),[&](const Peak&x){return std::abs(x.residual-residual)<35.;})) continue;
            std::vector<double> bg;
            for(int q=lo+2;q<=hi-2;++q) if(std::abs(q-b)>10) bg.push_back(local(q));
            const double floor=median(std::move(bg)), level=local(b);
            if(!(floor>0)&&!(level>0)) continue;
            w.peaks.push_back({residual,rf,10.*std::log10(std::max(level,1.)/std::max(floor,1.)),level});
            if(w.peaks.size()==8) break;
        }
        windows.push_back(std::move(w));
    }
    fftwf_destroy_plan(plan); return windows;
}
void write_peaks(const std::string&path,const std::vector<Window>&ws) {
    std::ofstream o(path); if(!o) throw std::runtime_error("cannot write "+path);
    o<<"unix_utc\tobserved_rf_hz\tresidual_from_doppler_track_hz\tpeak_to_median_db\n"<<std::fixed<<std::setprecision(3);
    for(const auto&w:ws) for(const auto&p:w.peaks) o<<w.t<<'\t'<<p.rf<<'\t'<<p.residual<<'\t'<<p.snr<<'\n';
}
std::vector<Pair> pair_sites(const std::vector<Window>&fw,const std::vector<Window>&nm) {
    std::vector<Pair> pairs;
    for(const auto&a:fw) {
        auto it=std::lower_bound(nm.begin(),nm.end(),a.t,[](const Window&w,double t){return w.t<t;});
        const Window* b=nullptr; if(it!=nm.end()) b=&*it;
        if(it!=nm.begin()&&(!b||std::abs(std::prev(it)->t-a.t)<std::abs(b->t-a.t))) b=&*std::prev(it);
        if(!b||std::abs(a.t-b->t)>.38) continue;
        Pair best; bool have=false;
        for(const auto&x:a.peaks) for(const auto&y:b->peaks) {
            const double df=std::abs(x.residual-y.residual), score=std::min(x.snr,y.snr)-df/150.;
            if(df<=150.&&(!have||score>best.score)) { best={(a.t+b->t)/2,(x.residual+y.residual)/2,x.rf,y.rf,std::min(x.snr,y.snr),df,x.snr,y.snr}; have=true; }
        }
        if(have) pairs.push_back(best);
    }
    return pairs;
}
void write_pairs(const std::string&path,const std::vector<Pair>&p) {
    std::ofstream o(path); if(!o) throw std::runtime_error("cannot write "+path);
    o<<"unix_utc\tresidual_mean_hz\tFW_observed_rf_hz\tNM_observed_rf_hz\tFW_peak_to_median_db\tNM_peak_to_median_db\tresidual_difference_hz\n"<<std::fixed<<std::setprecision(3);
    for(const auto&x:p) o<<x.t<<'\t'<<x.residual<<'\t'<<x.fw_rf<<'\t'<<x.nm_rf<<'\t'<<x.fw_snr<<'\t'<<x.nm_snr<<'\t'<<x.difference<<'\n';
}
struct Burst { double first,last,resid,resid_sd,rf_sd,mean_snr,min_snr; int n; };
std::vector<Burst> bursts(const std::vector<Pair>&pairs) {
    std::vector<Burst> out; std::vector<Pair> active;
    auto finish=[&](){ if(active.empty())return; double m=0,m2=0,rf=0,rf2=0,s=0,mn=1.e9; for(const auto&p:active){m+=p.residual;m2+=p.residual*p.residual;double x=(p.fw_rf+p.nm_rf)/2;rf+=x;rf2+=x*x;s+=p.score;mn=std::min(mn,p.score);} const double n=active.size(),mu=m/n,rmu=rf/n; if(active.back().t-active.front().t>=2.) out.push_back({active.front().t,active.back().t,mu,std::sqrt(std::max(0.,m2/n-mu*mu)),std::sqrt(std::max(0.,rf2/n-rmu*rmu)),s/n,mn,static_cast<int>(active.size())}); active.clear(); };
    for(const auto&p:pairs) { if(p.score<12.||p.difference>150.) {finish();continue;} if(!active.empty()&&(p.t-active.back().t>.8||std::abs(p.residual-active.back().residual)>120.)) finish(); active.push_back(p); }
    finish(); return out;
}
void write_bursts(const std::string&path,const std::vector<Burst>&bs) {
    std::ofstream o(path); if(!o) throw std::runtime_error("cannot write "+path);
    o<<"start_utc\tend_utc\tduration_s\tmean_residual_hz\tresidual_sd_hz\tobserved_rf_sd_hz\tmean_pair_score_db\tmin_pair_score_db\tpaired_frames\tperiod_from_previous_s\tperiod_80_93s\n"<<std::fixed<<std::setprecision(2);
    for(std::size_t i=0;i<bs.size();++i) { double period=i?((bs[i].first+bs[i].last-bs[i-1].first-bs[i-1].last)/2):NAN; o<<bs[i].first<<'\t'<<bs[i].last<<'\t'<<bs[i].last-bs[i].first<<'\t'<<bs[i].resid<<'\t'<<bs[i].resid_sd<<'\t'<<bs[i].rf_sd<<'\t'<<bs[i].mean_snr<<'\t'<<bs[i].min_snr<<'\t'<<bs[i].n<<'\t'<<period<<'\t'<<(period>=80&&period<=93?"yes":"no")<<'\n'; }
}
void scan_sweep(const Capture&c,const std::string&prefix) {
    auto w=scan(c,145890000.,6000.); write_peaks(prefix+"-peaks.tsv",w);
}
void self_test() {
    constexpr double epoch=1798517000., duration=280.; std::mt19937 rng(19); std::uniform_int_distribution<int> noise(-100,100);
    auto make=[&](std::string name,double dial,bool inject_ground) {
        Capture c; c.sample_rate=kRate; c.epoch=epoch; c.orbit_epoch=epoch; c.commands={{epoch,dial}}; c.range_rates.resize(282);
        for(std::size_t j=0;j<c.range_rates.size();++j)c.range_rates[j]=-4.+8.*j/281.+(name=="NM"?.08:0.);
        c.audio.resize(static_cast<std::size_t>(duration*kRate)); double phase=0,ground_phase=0;
        for(std::size_t i=0;i<c.audio.size();++i) {
            const double t=double(i)/kRate, rr=std::lerp(c.range_rates[std::size_t(t)],c.range_rates[std::size_t(t)+1],t-std::floor(t));
            const double rf=(kBeacon-320.)*(1.-rr/kC), af=rf-dial; phase+=2*std::numbers::pi*af/kRate;
            double x=noise(rng);
            if(inject_ground&&name=="FW") { const double gf=145909650.-dial; ground_phase+=2*std::numbers::pi*gf/kRate; x+=5000.*std::sin(ground_phase); }
            bool on=false; for(double start:{20.,105.,190.}) if(t>=start&&t<start+10.)on=true;
            if(on) x+=1800.*std::sin(phase);
            c.audio[i]=static_cast<std::int16_t>(std::clamp(x,-32767.,32767.));
        }
        return c;
    };
    auto f=make("FW",145893000.,true), n=make("NM",145888500.,false);
    auto fw=scan(f,kBeacon,1000.),nm=scan(n,kBeacon,1000.); auto p=pair_sites(fw,nm); auto b=bursts(p);
    int good=0; for(const auto&x:b) if(std::abs(x.resid+320.)<35.&&x.last-x.first>=7&&x.last-x.first<=12)++good;
    if(good<3) throw std::runtime_error("synthetic coincidence/burst test failed");
    for(std::size_t i=1;i<b.size();++i) if(b[i].first-b[i-1].first<60.) throw std::runtime_error("fixed ground line created a false coincident burst");
    Capture sweep; sweep.sample_rate=kRate; sweep.epoch=epoch; sweep.orbit_epoch=epoch; sweep.commands={{epoch,145880000.}}; sweep.range_rates.assign(14,0.); sweep.audio.resize(12*kRate);
    double sp=0.; for(std::size_t i=0;i<sweep.audio.size();++i) { double t=double(i)/kRate, f=145890000.-4000.+1000.*t-145880000.; sp+=2*std::numbers::pi*f/kRate; sweep.audio[i]=static_cast<std::int16_t>(1800*std::sin(sp)+noise(rng)); }
    auto sw=scan(sweep,145890000.,6000.); double sx=0,sy=0,sxx=0,sxy=0; int sn=0;
    for(const auto&w:sw) if(!w.peaks.empty()&&w.peaks.front().snr>15.) { const double rt=w.t-epoch; sx+=rt; sy+=w.peaks.front().residual; sxx+=rt*rt; sxy+=rt*w.peaks.front().residual; ++sn; }
    const double slope=(sn*sxy-sx*sy)/(sn*sxx-sx*sx);
    if(sn<20||slope<950.||slope>1050.) { std::cerr<<"synthetic sweep n="<<sn<<" slope="<<slope<<"\n"; throw std::runtime_error("synthetic 145.890 MHz sweep test failed"); }
    std::cout<<"self-test PASS: three two-site 10-s bursts at -320 Hz residual (85-s period) found despite FW ground line; 145.890 sweep recovered at "<<slope<<" Hz/s\n";
}
}

int main(int argc,char**argv) try {
    if(argc==2&&std::string(argv[1])=="--self-test") { self_test(); return 0; }
    if(argc<3||argc>5) throw std::runtime_error("usage: to108-beacon-search CAPTURE_DIR OUTPUT_DIR [--sweep] [--secondary]");
    const std::string dir=argv[1], out=argv[2]; fs::create_directories(out);
    bool do_sweep=false,do_secondary=false;
    for(int i=3;i<argc;++i) { const std::string f=argv[i]; if(f=="--sweep")do_sweep=true; else if(f=="--secondary")do_secondary=true; else throw std::runtime_error("unknown option "+f); }
    const auto fw=load_capture(dir,"FW-low"), nm=load_capture(dir,"NM-beacon");
    const auto fwp=scan(fw,kBeacon,1000.), nmp=scan(nm,kBeacon,1000.);
    write_peaks(out+"/FW-low-beacon-peaks.tsv",fwp); write_peaks(out+"/NM-beacon-peaks.tsv",nmp);
    const auto pairs=pair_sites(fwp,nmp); write_pairs(out+"/two-site-coincidence.tsv",pairs);
    const auto bs=bursts(pairs); write_bursts(out+"/two-site-bursts.tsv",bs);
    std::cerr<<"FW-low windows="<<fwp.size()<<" NM-beacon windows="<<nmp.size()<<" pairs="<<pairs.size()<<" candidate_bursts="<<bs.size()<<"\n";
    if(do_sweep) { const auto bottom=load_capture(dir,"FW-bottom"); scan_sweep(bottom,out+"/FW-bottom-145890"); std::cerr<<"FW-bottom 145.890 sweep windows analyzed\n"; }
    if(do_secondary) {
        const auto fwide=load_capture(dir,"FW"), nwide=load_capture(dir,"NM");
        const auto fwlines=scan(fwide,145918000.,1500.), nmlines=scan(nwide,145918000.,1500.);
        write_peaks(out+"/FW-wide-145917-919-peaks.tsv",fwlines); write_peaks(out+"/NM-wide-145917-919-peaks.tsv",nmlines);
        const auto hits=pair_sites(fwlines,nmlines); write_pairs(out+"/145917-919-coincidence.tsv",hits); write_bursts(out+"/145917-919-bursts.tsv",bursts(hits));
        std::cerr<<"145917-919 windows FW="<<fwlines.size()<<" NM="<<nmlines.size()<<" pairs="<<hits.size()<<"\n";
    }
    return 0;
} catch(const std::exception&e) { std::cerr<<"error: "<<e.what()<<"\n"; return 1; }
