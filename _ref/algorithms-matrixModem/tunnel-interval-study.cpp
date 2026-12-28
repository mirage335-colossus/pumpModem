// Theoretical comparison only. From repository root with GCC 14.2:
// c++ -O3 -march=native -std=c++20 _ref/algorithms-matrixModem/tunnel-interval-study.cpp -o local-evidence/tunnel-interval-study
// local-evidence/tunnel-interval-study
// Ideal coherent signs, one per eight 1200-baud bits, all usable energy in the
// sign, one matched sample per sign, exact timing, polarity and frequency.
// This is not a Bell 202 waveform, acquisition, SSB, outer code or page test.
// The controlled blackout removes only signal. The receiver gets no mask.
// Because the models are linear with white symmetric noise, all-zero data
// after undoing public polarity have the same error rate as uniform inputs.
// The 10-bit masks below are the historical comparison, retained so the
// experiment remains reproducible when the implementation changes.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <random>

namespace {
using Masks=std::array<unsigned,160>;
using Scores=std::array<float,65536>;
constexpr std::array<unsigned,80> reference{
    809,403,868,401,773,908,521,599,163,171,656,181,397,270,3,879,
    62,500,301,823,769,816,187,533,1020,800,186,957,607,900,200,647,
    930,860,569,770,89,817,737,971,428,767,477,207,166,600,306,987,
    842,874,340,822,551,466,622,774,30,680,22,755,56,602,549,425,
    979,228,145,581,780,9,151,35,683,784,885,461,910,451,495,638
};

// Reorder bits so the two local groups precede the shared bits. The
// k=16 option degenerates to a single, unconstrained 16-bit code.
unsigned embed(unsigned mask,unsigned k,unsigned lane) {
    const auto n=16-k,local=(1u<<n)-1;
    return ((mask&local)<<(lane*n))|((mask&~local)<<n);
}

template<class T>
void walsh(std::array<T,65536>& x) {
    for(int w=1;w<65536;w*=2)
        for(int j=0;j<65536;j+=w*2)
            for(int i=j;i<j+w;++i) {
                const auto a=x[i],b=x[i+w];x[i]=a+b;x[i+w]=a-b;
            }
}

int distance(const Masks& masks,int n) {
    std::array<int,65536> x{};
    for(int i=0;i<n;++i)++x[masks[i]];
    walsh(x);
    return (n-*std::max_element(x.begin()+1,x.end()))/2;
}

// A small, preselected mask-design search on distance alone. Independent
// trials below never enter this selection. For smaller lanes visit every
// nonzero local mask before repeating. Shared columns vary by lane.
Masks make(unsigned k,unsigned seed) {
    std::mt19937 g(seed);
    Masks m{};
    for(unsigned lane=0;lane<2;++lane) {
        const unsigned n=16-k,l=(1u<<n)-1;
        std::array<unsigned,255> local{};
        for(unsigned j=0;j<80;++j) {
            if(k==10)m[2*j+lane]=embed(reference[j],k,lane);
            else if(k==16)m[2*j+lane]=1+g()%65535;
            else {
                if(j%l==0) {
                    std::iota(local.begin(),local.begin()+l,1u);
                    for(unsigned h=l;h>1;--h)std::swap(local[h-1],local[g()%h]);
                }
                const unsigned shared=g()&((1u<<(k-n))-1);
                m[2*j+lane]=embed(local[j%l]|(shared<<n),k,lane);
            }
        }
    }
    return m;
}
Masks choose(unsigned k) {
    int best=-1;
    unsigned seed=0;
    for(unsigned i=1;i<=(k==10?1u:512u);++i) {
        const auto m=make(k,i);
        const int score=3*distance(m,96)+2*distance(m,160);
        if(score>best){best=score;seed=i;}
    }
    const auto m=make(k,seed);
    std::cout<<"bits="<<k<<" seed="<<seed<<" d96="<<distance(m,96)
             <<" d160="<<distance(m,160)<<'\n';
    if(k==16) {
        for(auto v:m)std::cout<<v<<',';
        std::cout<<'\n';
    }
    if(k==12)for(unsigned lane=0;lane<2;++lane) {
        std::cout<<"lane "<<lane<<" masks (low 4 local, high 8 shared)\n";
        for(unsigned j=0;j<80;++j) {
            const unsigned row=m[2*j+lane];
            std::cout<<((row>>8)*16+((row>>(4*lane))&15))<<',';
            if(j%16==15)std::cout<<'\n';
        }
    }
    return m;
}

bool error(const Masks& masks,const std::array<float,160>& input,int n) {
    Scores score{};
    for(int i=0;i<n;++i)score[masks[i]]+=input[i];
    walsh(score);
    return *std::max_element(score.begin()+1,score.end())>=score[0];
}
} // namespace

int main() {
    std::cout<<"Theoretical 16-bit outer-symbol error on coherent AWGN signs.\n"
             <<"Ideal synchronization. Blackout leaves noise. No packet acquisition or outer repair.\n";
    const std::array<Masks,4> codes{choose(8),choose(10),choose(12),choose(16)};
    constexpr int trials=2048;
    std::cout<<"Matched trials="<<trials<<". Counts for 8,10,12,16 bits. Last 3 columns are\n"
             <<"paired error-rate differences in percentage points vs 10, approximate 95% half-width.\n"
             <<"For sparse discordance (<20) ignore the normal interval. A zero count in 2048\n"
             <<"trials has one-sided 95% upper limit 0.147%, not proof of zero probability.\n"
             <<"signs C/N0_dBHz loss   e8 e10 e12 e16   diff8  diff12  diff16\n"<<std::flush;
    std::mt19937 g(24601);
    std::normal_distribution<float> gaussian;
    // Keep the original mask selection, random stream and 96/160 cases.
    // The longer pilots leave 88 or 144 signs. Measure these as additional
    // prefixes with no mask re-optimization and fresh matched noise.
    for(int n:{96,160,88,144})for(double cn0:{13.79,15.79,16.79})for(int gap:{0,n/4}) {
        if(n==88&&cn0==13.79&&!gap) {
            std::cout<<"Longer pilots, unchanged mask selection. Distances for 8,10,12,16 bits.\n";
            for(int length:{88,144}) {
                std::cout<<"d"<<length;
                for(const auto& code:codes)std::cout<<' '<<distance(code,length);
                std::cout<<'\n';
            }
        }
        const float amplitude=std::sqrt(2.*std::pow(10.,cn0/10.)*8./1200.);
        std::array<int,4> misses{},discordant{};
        for(int t=0;t<trials;++t) {
            const int first=g()%(n-gap+1);
            std::array<float,160> obs{};
            for(int j=0;j<n;++j)
                obs[j]=gaussian(g)+(j>=first&&j<first+gap?0.f:amplitude);
            std::array<bool,4> wrong{};
            for(int k=0;k<4;++k) {
                wrong[k]=error(codes[k],obs,n);
                misses[k]+=wrong[k];
            }
            for(int k=0;k<4;++k)discordant[k]+=wrong[k]!=wrong[1];
        }
        std::cout<<n<<' '<<cn0<<' '<<100*gap/n<<"% ";
        for(int x:misses)std::cout<<' '<<std::setw(4)<<x;
        std::cout<<std::fixed<<std::setprecision(2);
        for(int k:{0,2,3}) {
            const double d=double(misses[k]-misses[1])/trials;
            const double variance=(double(discordant[k])/trials-d*d)/(trials-1);
            std::cout<<"   "<<100*d<<" +/- "<<196*std::sqrt(variance);
        }
        std::cout<<std::endl;
    }
}
