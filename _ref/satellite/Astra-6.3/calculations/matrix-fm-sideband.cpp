// Theoretical steady-state design for the Matrix voice-repeater exciter.
// c++ -std=c++20 -O3 matrix-fm-sideband.cpp -o /tmp/fm-fit && /tmp/fm-fit
// stdout is the Shape initializer in src/matrix/fm_exciter.hpp.
// stderr is matrix-fm-sideband.txt. Its first column is RF offset in Hz,
// followed by the asymmetrically shaped fraction, the equal-drive sine
// fraction and the steady-tone bound derived in docs/channel-models.md.
// The coefficient table precedes the compact drive taper. The final four
// rows include that taper and the interpolation between the 62.5 Hz knots.
// The coefficients maximize the in-phase first-sideband term assuming a
// known voice response. Projected gradient steps give a feasible design,
// without claiming a global optimum. See docs/validation.md for the
// sampled, keyed and noised results and their interpretation limits.
// Zero mean, 2100 Hz data deviation. Linearized discriminator and voice path.
// Do not infer a link margin from this optimizer. The native sampled relay
// tests include the nonlinear IF, access tone, keyed transitions and SSB filter.
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdio>
#include <numbers>
using C = std::complex<double>;
constexpr int harmonics=6, n=192;
using Row=std::array<double,2*harmonics>;
constexpr double pi=std::numbers::pi, drive=2100, limit=2500;
C response(double f) {
    const double w=pi*f/48000;
    auto section=[&](double cutoff, bool high) {
        double k=std::tan(w)/std::tan(pi*cutoff/48000);
        return (high?-k*k:1.)/C(1-k*k,std::numbers::sqrt2*k);
    };
    C stage=.62/(1.-.38*std::polar(1.,-2*w));
    // Phase differences are output one frame ahead.
    return stage*stage*section(300,true)*section(2750,false)*std::polar(1.,2*w);
}
double dot(const Row& a,const Row& b) {
    double z=0;
    for (unsigned i=0;i<a.size();++i) z+=a[i]*b[i];
    return z;
}
void add(Row& a,const Row& b,double scale) {
    for (unsigned i=0;i<a.size();++i) a[i]+=b[i]*scale;
}
struct Cycle {
    std::array<Row,n> deviation{}, phase{}, filtered{};
    explicit Cycle(double f,bool interpolated=false) {
        // Between two fitted knots the last harmonic can roll out just
        // above the voice corner. Price the same interpolation as the TX.
        for (int j=0;j<n;++j) for (int h=1;h<=harmonics && (interpolated||h*f<=2750);++h) {
            C x=std::polar(1.,2*pi*j*h/n), y=x*response(h*f);
            int i=2*(h-1);
            deviation[j][i]=x.real(); deviation[j][i+1]=-x.imag();
            filtered[j][i]=y.real(); filtered[j][i+1]=-y.imag();
            phase[j][i]=drive*y.imag()/(h*f); phase[j][i+1]=drive*y.real()/(h*f);
        }
    }
    // Optimize in-phase projection on the ONE keyed positive sideband.
    // Peak constraints apply to audio both before and after the voice path.
    double project(const Row& a,Row& gradient) const {
        double sum=0;
        for(int j=0;j<n;++j) {
            double angle=dot(phase[j],a)-2*pi*j/n;
            add(gradient,phase[j],-std::sin(angle)/n);
            sum+=std::cos(angle);
        }
        return sum/n;
    }
    Row fit(Row a,double f) const {
        auto constrain=[&](const Row& x,double bound) {
            double z=dot(a,x);
            if (std::abs(z)>bound) add(a,x,(std::copysign(bound,z)-z)/dot(x,x));
        };
        for(int k=0;k<1200;++k) {
            Row gradient{};
            project(a,gradient);
            add(a,gradient,.65*std::pow(f/drive,2)/(1+.025*k));
            for(int iter=0;iter<4;++iter) for(int j=0;j<n;++j) {
                constrain(deviation[j],.999);
                constrain(filtered[j],1.08);
            }
        }
        double peak=1.;
        for (int j=0;j<n;++j) peak=std::max({peak,std::abs(dot(a,deviation[j]))/.999,
                                                   std::abs(dot(a,filtered[j]))/1.08});
        for(auto& v:a) v/=peak;
        return a;
    }
};
int main() {
    double mean=0,sine=0,ceiling=0;
    std::array<Row,32> table{},control{};
    std::fprintf(stderr,"Theoretical RF fractions, 2100 Hz drive, 2500 Hz limit, 300 to 2750 Hz voice path\n");
    std::fprintf(stderr,"Hz      shaped   optimized sine   zero-mean ceiling\n");
    for(int lane=0;lane<32;++lane) {
        double f=400+lane*62.5;
        Cycle cycle(f);
        C first=std::polar(std::min(1.,1.84118378*f/(drive*std::abs(response(f)))),-std::arg(response(f)));
        Row a{first.real(),first.imag()},unused{};
        double s=std::pow(cycle.project(a,unused),2);
        Row b=f*2<=2750?cycle.fit(a,f):a;
        table[lane]=b;
        control[lane]=a;
        double p=std::pow(cycle.project(b,unused),2), bound=std::pow(limit/(limit+f),2);
        mean+=p/32; sine+=s/32; ceiling+=bound/32;
        std::fprintf(stderr,"%6.1f  %.5f  sine %.5f  bound %.5f\n",f,p,s,bound);
        std::printf("    { % .7f, % .7f, {",a[0],a[1]);
        int used=2*std::min(harmonics,int(2750/f));
        for(int j=0;j<used;++j) std::printf("%s% .7f",j?", ":"",b[j]);
        std::printf("} }, // %.1f Hz\n",f);
    }
    std::fprintf(stderr,"Mean %.6f  sine %.6f  ceiling %.6f\n",mean,sine,ceiling);
    for(int width : {1000,500}) for(int lanes : {16,32}) {
        mean=sine=ceiling=0.;
        for(int j=0;j<lanes;++j) {
            const double f=400.+j*double(width)/lanes;
            const int index=int((f-400.)/62.5);
            const double fraction=(f-400.)/62.5-index;
            Cycle cycle(f,true);
            const auto project=[&](const auto& rows,double scale) {
                Row value{},gradient{};
                add(value,rows[index],(1.-fraction)*scale);
                add(value,rows[index+1],fraction*scale);
                return std::pow(cycle.project(value,gradient),2);
            };
            mean+=project(table,std::clamp(.93+(f-400.)*.00009,.93,1.))/lanes;
            sine+=project(control,1.)/lanes;
            ceiling+=std::pow(limit/(limit+f),2)/lanes;
        }
        std::fprintf(stderr,"%d Hz, %d positions: mean %.6f  sine %.6f  ceiling %.6f\n",width,lanes,mean,sine,ceiling);
    }
}
