// Offline analysis of the archived NG5P USB audio. Run from the field directory.
#include "matrix_field_capture.hpp"
#include <iomanip>
#include <iostream>
#include <string>

using namespace std;
using namespace matrix_field;
constexpr int N = 6144, S = input_rate, hold = 1920;
constexpr double bin = double(S)/N;
extern "C" { // Single-precision FFTW 3 complex interface.
void* fftwf_plan_dft_1d(int, Complex*, Complex*, int, unsigned);
void fftwf_execute(void*);
void fftwf_destroy_plan(void*);
}

struct Spectrum {
    vector<Complex> input, out;
    void* plan;
    explicit Spectrum(int n) : input(n), out(n),
        plan(fftwf_plan_dft_1d(n, input.data(), out.data(), -1, 64)) {
        if (!plan) throw runtime_error("FFTW plan failed");
    }
    Spectrum(const Spectrum&) = delete;
    ~Spectrum() { fftwf_destroy_plan(plan); }
    double power(int k) const { return norm(out.at((k+int(out.size())) % int(out.size()))); }
};
double db(double ratio) { return 10*log10(max(ratio,1e-20)); }
double median(vector<double>& v) {
    const auto mid = v.begin()+v.size()/2;
    nth_element(v.begin(),mid,v.end());
    return *mid;
}

struct Capture {
    vector<int16_t> audio;
    vector<DialPoint> dials;
    vector<OrbitPoint> orbit;
    double epoch{}, t0, base, opening{};
    vector<double> target;
    explicit Capture(string label) {
        const bool complete = label=="C";
        const string stem = complete ? "captures/AR-02" : "captures/AR-01";
        audio = read_adpcm(stem+".adpcm");
        dials = read_dials(stem+".dials");
        t0 = origin_from_packets(stem+".tsv",.170,complete ? 2484 : 3840);
        base = complete ? -1437.5 : -1700.;
        string header;
        ifstream file("AR.orbit.tsv");
        getline(file,header);
        double t,az,el,range,rate,sun;
        while (file>>t>>az>>el>>range>>rate>>sun) {
            if (orbit.empty()) epoch=t;
            if (t!=epoch+orbit.size()) throw runtime_error("orbit gap");
            orbit.push_back({436888000.*(1.-rate/299792.458)});
        }
        if (orbit.empty()) throw runtime_error("no orbit");
        ifstream table("reference/"+label+".tones.tsv");
        getline(table,header);
        double dur,word,id,hz,early,mid,late,p;
        for (int j=0;j<(complete ? 128 : 16);++j) {
            if (!(table>>t>>dur>>word>>id>>hz>>early>>mid>>late>>p)) throw runtime_error("short schedule");
            if (!j) opening=t-.125;
            if (abs(t-.125-opening-j*.160)>1e-6 || dur!=.160) throw runtime_error("unexpected timing");
            target.push_back(hz);
        }
    }
    double dial(double t) const {
        double hz=dials.front().hz;
        for (auto d:dials) if (d.utc<=t) hz=d.hz;
        return hz;
    }
    double distance(double t) const {
        double delta=1e6;
        for (auto d:dials) delta=min(delta,abs(t-d.utc));
        return delta;
    }
    double usb(double t) const { return interpolated_center(orbit,epoch,t)-dial(t)+base; }
    long long sample(double t) const { return llround((t-t0)*S); }
};

// Replicate the earlier unknown-tone, full-band nine-window screen, with this
// pass's packet timing and center. No test on distance between peak bins.
void broad(const Capture& c, const string& name, ostream& rows) {
    const auto first=c.sample(c.opening-.25);
    const auto samples=recenter_audio(c.audio,c.t0,c.dials,c.orbit,c.epoch,first,
                                     hold*c.target.size()+S/4,c.base);
    Spectrum f(1024);
    for (int j=0;j<int(c.target.size());++j) {
        double floor=1e6,dist=c.distance(c.opening+.160*j+.080);
        array<int,9> bins{};
        for (int a=1;a<=9;++a) {
            const int start=2000+1280*j+128*a-96;
            for (int i=0;i<192;++i)
                f.input[i]=samples.at(start+i)*float(.7-.3*cos(2*pi*i/192));
            fftwf_execute(f.plan);
            vector<double> pow;
            for (int k=-225;k<=225;++k) pow.push_back(f.power(k));
            bins[a-1]=int(max_element(pow.begin(),pow.end())-pow.begin())-225;
            floor=min(floor,db(f.power(bins[a-1])/median(pow)));
        }
        rows<<name<<'\t'<<j<<'\t'<<dist*1000<<'\t'<<floor<<'\t'<<(floor>=14 && dist>=.125)
            <<'\t'<<(bins[7]-bins[1])*7.8125;
        for (auto b:bins) rows<<'\t'<<b;
        rows<<'\n';
    }
}

struct Fit {
    double peak{},flat{},score{},delta{},sweep{};
    double gain() const { return db(peak/flat); }
};
struct Search {
    Spectrum fft{N};
    int half;
    vector<vector<Complex>> bank;
    double sum{},sum2{};
    explicit Search(int trim) : half(hold/2-trim*12) {
        for (int s=-200;s<=200;s+=4) {
            auto& row=bank.emplace_back();
            for (int i=-half;i<half;++i) {
                const double dt=double(i)/S;
                const double a=min(1.,double(half-abs(i))/120.);
                const double w=.5-.5*cos(pi*a);
                row.push_back(polar(float(w),float(-pi*dt*dt*s/.096)));
                if (!s) { sum+=w; sum2+=w*w; }
            }
        }
    }
    Fit estimate(const vector<Complex>& mixed, double usb, double meanPower) {
        Fit fit;
        for (int s=-200;s<=200;s+=4) {
            const auto& row=bank[(s+200)/4];
            for (size_t i=0;i<mixed.size();++i) fft.input[i]=mixed[i]*row[i];
            fftwf_execute(fft.plan);
            for (int k=-44;k<=44;++k) {
                if (usb+k*bin-abs(s)*.55<90) continue;
                const double power=fft.power(k);
                if (power>fit.peak) { fit.peak=power; fit.delta=k*bin; fit.sweep=s; }
                if (!s) fit.flat=max(fit.flat,power);
            }
        }
        if (!(fit.flat>0 && meanPower>0)) throw runtime_error("empty fit");
        fit.score=db(fit.peak/(sum2*meanPower));
        return fit;
    }
};

struct Segment {
    vector<Complex> mixed;
    vector<double> phase;
    double meanPower{},usb;
    long long center;
    Segment(const Capture& c, int j, double tc, int half)
        : usb(c.usb(tc)+c.target[j]),center(c.sample(tc)) {
        double theta=0;
        for (int i=-half;i<half;++i) {
            const double sample=c.audio.at(center+i);
            phase.push_back(theta);
            mixed.push_back(float(sample)*polar(1.f,float(remainder(-theta,2*pi))));
            theta+=2*pi*(c.usb(tc+double(i)/S)+c.target[j])/S;
            meanPower+=sample*sample;
        }
        meanPower/=mixed.size();
    }
};

// Test the fitted amplitude at the original USB frequency on other audio.
// These backgrounds are reused across test sweeps and are not iid trials.
void injection(const Capture& c, Search& model, const Segment& seg, const Fit& fit, ostream& rows) {
    const double amp=2*sqrt(fit.peak)/model.sum;
    const double noise=sqrt(max(0.,seg.meanPower-amp*amp*.5));
    const int half=model.half;
    for (int s:{0,-32,80}) {
        vector<Complex> mixed(2*half);
        for (int r=0;r<128;++r) {
            const auto center=c.sample(c.opening+60+.080)+r*hold;
            double energy=0;
            for (int i=-half;i<half;++i) energy+=pow(double(c.audio.at(center+i)),2);
            const double scale=noise/sqrt(energy/mixed.size());
            double p=0;
            for (int i=-half;i<half;++i) {
                const double dt=double(i)/S, theta=seg.phase[i+half];
                const double v=scale*c.audio.at(center+i)+amp*cos(theta+2*pi*(
                    fit.delta*dt+.5*dt*dt*s/.096+r*.618034));
                mixed[i+half]=float(v)*polar(1.f,float(remainder(-theta,2*pi)));
                p+=v*v;
            }
            const Fit result=model.estimate(mixed,seg.usb,p/mixed.size());
            rows<<s<<'\t'<<r<<'\t'<<result.sweep<<'\t'<<result.gain()<<'\t'<<result.score<<'\n';
        }
    }
}

void measure(const Capture& c, const string& label, Search& model, int shift, int offset,
             ostream& rows, ostream* control=nullptr) {
    for (int j=0;j<int(c.target.size());++j) {
        if ((shift || model.half!=696) && j!=87) continue;
        const double tc=c.opening+j*.160+.080+shift*.001+offset;
        if (c.distance(tc)<.205) continue;
        const Segment seg(c,j,tc,model.half);
        const Fit fit=model.estimate(seg.mixed,seg.usb,seg.meanPower);
        rows<<label<<'\t'<<j<<'\t'<<shift<<'\t'<<(960-model.half)/12<<'\t'<<offset<<'\t'
            <<c.target[j]<<'\t'<<seg.usb<<'\t'<<fit.delta<<'\t'<<fit.sweep<<'\t'
            <<fit.gain()<<'\t'<<fit.score<<'\t'<<(fit.score>=15)<<'\n';
        if (control && j==87) injection(c,model,seg,fit,*control);
    }
}

// Independent full USB peak trace. Include all frames, even at low contrast.
// The expected column is for comparison only and does not enter the search.
void trace(const Capture& c, const string& label, int first, ostream& rows) {
    Spectrum f(N);
    const int len=480;
    for (int j=first;j<int(c.target.size());++j) {
        for (int ms=16;ms<=144;ms+=16) {
            const double elapsed=.160*j+.001*ms, tc=c.opening+elapsed;
            const auto start=c.sample(tc)-len/2;
            for (int i=0;i<len;++i)
                f.input[i]=float(c.audio.at(start+i)*(.5-.5*cos(2*pi*i/len)));
            fftwf_execute(f.plan);
            vector<double> powers;
            for (int k=47;k<=2457;++k) powers.push_back(f.power(k));
            const int k=47+int(max_element(powers.begin(),powers.end())-powers.begin());
            const double ref=median(powers), pred=c.usb(tc)+c.target[j];
            const int lo=max(47,int(ceil((pred-120)/bin))),hi=min(2457,int(floor((pred+120)/bin)));
            int near=lo;
            for (int i=lo+1;i<=hi;++i) if (f.power(i)>f.power(near)) near=i;
            rows<<label<<'\t'<<j<<'\t'<<ms<<'\t'<<elapsed<<'\t'<<pred<<'\t'<<k*bin<<'\t'
                <<db(f.power(k)/ref)<<'\t'<<near*bin-pred<<'\t'<<db(f.power(near)/ref)<<'\t'
                <<c.distance(tc)*1000<<'\n';
        }
    }
}

// Store one byte per pixel for chart rendering. Each column is an independent
// Hann spectrum. No scheduled tone or line fit supplies any pixel intensity.
void panel(const Capture& c, const fs::path& folder, const string& name,
           int width, int height, double left, double right, double low, double high,
           int windowMs, bool correct, double target=0) {
    Spectrum f(N);
    vector<unsigned char> pixels(width*height);
    const int len=windowMs*12;
    for (int x=0;x<width;++x) {
        const double tc=c.opening+left+(right-left)*(x+.5)/width;
        const auto start=c.sample(tc)-len/2;
        for (int i=0;i<len;++i)
            f.input[i]=float(c.audio.at(start+i)*(.5-.5*cos(2*pi*i/len)));
        fftwf_execute(f.plan);
        vector<double> powers;
        for (int k=47;k<=2457;++k) powers.push_back(f.power(k));
        const double ref=median(powers);
        const double offset=correct ? c.usb(tc)+target : 0;
        for (int y=0;y<height;++y) {
            const double hz=offset+high-(high-low)*(y+.5)/height;
            const double k=hz/bin;
            const int i=int(floor(k));
            const double power=k<0 ? 0. : lerp(f.power(i),f.power(i+1),k-i);
            pixels[y*width+x]=lround(clamp(db(power/ref)/24.,0.,1.)*255);
        }
    }
    ofstream output(folder/(name+".u8"),ios::binary);
    output.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());
    if (!output) throw runtime_error("raster write failed");
}

int main(int argc, char** argv) {
    if (argc!=2) throw runtime_error("provide output directory");
    const fs::path folder=argv[1];
    fs::create_directories(folder);
    auto table=[&](const string& name, const string& header) {
        ofstream out(folder/(name+".tsv"));
        out.exceptions(ios::badbit|ios::failbit);
        out<<fixed<<setprecision(4)<<header<<'\n';
        return out;
    };
    const Capture c("C"),a("A");
    auto broadRows=table("peaks","trial\thold\tdistance_ms\tmin_dB\tpass\tsweep_Hz\tk16\tk32\tk48\tk64\tk80\tk96\tk112\tk128\tk144");
    broad(c,"C",broadRows);
    broad(a,"A",broadRows);
    const string header="trial\thold\tshift_ms\ttrim_ms\toffset_s\ttarget_Hz\tpredicted_USB_Hz\tcenter_error_Hz\tsweep_Hz\tgain_dB\tscore_dB\tselected";
    auto mainRows=table("fits",header), checks=table("checks",header);
    auto injected=table("injections","input_Hz\tbackground\tfitted_Hz\tgain_dB\tscore_dB");
    Search model(22);
    measure(c,"C",model,0,0,mainRows,&injected);
    measure(a,"A",model,0,0,mainRows);
    for (int shift:{-32,-16,16,32}) measure(c,"C",model,shift,0,checks);
    for (int trim:{8,14,28,34}) {
        Search alternate(trim);
        measure(c,"C",alternate,0,0,checks);
    }
    for (int offset:{-60,-30,30,60,90,120}) measure(c,"C",model,0,offset,checks);
    auto track=table("trace","trial\thold\tms\ttime_s\texpected_USB_Hz\tpeak_USB_Hz\tpeak_dB\tlocal_error_Hz\tlocal_dB\tretune_distance_ms");
    trace(c,"C",0,track);
    trace(a,"A",0,track);
    panel(c,folder,"ending",1440,255,18.24,20.48,0,3000,40,false);
    panel(c,folder,"raw",1440,290,-1,25,0,4800,64,false);
    panel(c,folder,"late",1440,380,12.48,16.64,-625,625,48,true);
    panel(a,folder,"prefix",1440,248,0,2.56,-625,625,48,true);
    for (int j:{81,87,100})
        panel(c,folder,"tone"+to_string(j),424,312,j*.160,(j+1)*.160,-100,100,40,true,c.target.at(j));
}
