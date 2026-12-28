// Theoretical 50x Tunnel erasure order comparison. From repository root:
// c++ -O3 -std=c++20 -mpopcnt _ref/algorithms-matrixModem/tunnel-paired-order.cpp -o /tmp/tunnel-paired-order
// /tmp/tunnel-paired-order
// A reply carries two symbols. One of each two replies also carries
// an initialization row in place of one body symbol. Keep the symbol
// parity in each pair. Compare all 40..80 prefixes with 10% horizon
// losses (rounded down), one loss every 4..12 and two adjacent losses
// every 8..12 exchanges at every phase, including around the ~9-exchange
// repeating fade. Each mask has equal weight. No waveform or RF model.
// The score adds a stress model of independent further whole-reply
// erasures after the mask. A single surviving initialization row
// contributes one body symbol. Other survivors contribute two. The
// figures do not estimate real link probabilities or optimize the RF
// detector. Preserve all previous single-burst and periodic guarantees.
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <iostream>
#include <vector>
using U=std::uint64_t;
constexpr int first[40]={3,1,0,1,2,0,0,2,2,1,2,0,2,0,3,3,1,3,1,3,
    3,1,0,2,1,3,2,0,3,2,0,1,0,2,1,3,1,0,3,2};
constexpr U original=[] { U r=0;for(int i=0;i<40;++i)r|=U(first[i]/2)<<i;return r;}();
struct Mask {
    U odd=0,even=0;
    void add(int i){(i%2?odd:even)|=U(1)<<(i/2);}
    int count(U r) const {return std::popcount((odd&r)|(even&~r));}
    int size() const {return std::popcount(odd)+std::popcount(even);}
};
struct Bound {Mask mask;int lo,hi;};
std::vector<Bound> required;
std::vector<Mask> fades;
int remain(int n,int k,U r) {
    for(int m=0;m<=n;++m) {
        bool ok=true;
        for(int i=0;i<=m;++i) {
            Mask b;
            for(int j=0;j<i;++j)b.add(j);
            for(int j=n-m+i;j<n;++j)b.add(j);
            int h=b.count(r);
            if(h<8||2*m-h<k){ok=false;break;}
        }
        if(ok)return m;
    }
    return n;
}
double success[3][81][41][3]{};
void init(){
    for(int n=40;n<=80;++n){
        for(int k:{19,20,21,22,28}){
            int m=remain(n,k,original);
            for(int i=0;i<=m;++i){
                Mask b;
                for(int j=0;j<i;++j)b.add(j);
                for(int j=n-m+i;j<n;++j)b.add(j);
                required.push_back({b,8,2*m-k});
            }
        }
        for(int p=4;p<=12;++p)for(int w=1;w<=(p>=8?2:1);++w)for(int a=0;a<p;++a){
            Mask b;
            for(int j=n/10;j<n-n/10;++j)if((j+a)%p>=w)b.add(j);
            fades.push_back(b);
            required.push_back({b,8,2*b.size()-28});
        }
    }
    for(int d=0;d<3;++d) {
        double loss=.1*(d+1);
        double pmf[81][81]={{1}};
        for(int n=1;n<=80;++n)for(int i=0;i<=n;++i)
            pmf[n][i]=loss*pmf[n-1][i]+(i?(1-loss)*pmf[n-1][i-1]:0);
        for(int n=1;n<=80;++n)for(int r=8;r<=std::min(n,40);++r)
            for(int a=8;a<=r;++a)for(int b=0;b<=n-r;++b) {
                auto& x=success[d][n][r];
                const double q=pmf[r][a]*pmf[n-r][b];
                x[0]+=q*(a+2*b>=19);x[1]+=q*(a+2*b>=22);x[2]+=q*(a+2*b>=28);
            }
    }
}
double cost(U r,bool report=false){
    int hard=0,lo=40,bad=0,spread=0;
    for(auto t:required) {
        int k=t.mask.count(r);
        if(k<t.lo||k>t.hi) {
            if(!report)return 1e10;
            ++hard;
        }
    }
    double loss[3][3]{};
    for(auto b:fades){
        int n=b.size(),k=b.count(r);
        lo=std::min(lo,k);bad+=k<12;
        spread+=(2*k-n)*(2*k-n);
        for(int d=0;d<3;++d)for(int j=0;j<3;++j)
            loss[d][j]+=1-success[d][n][k][j];
    }
    if(report) {
        for(int i=0;i<40;++i)std::cout<<(first[i]^int(((r^original)>>i&1)*2))<<',';
        std::cout<<"\nviolations "<<hard<<" masks "<<fades.size()<<" min rows "<<lo
                 <<" masks under 12 rows "<<bad<<" squared imbalance "<<spread<<"\n";
        for(int d=0;d<3;++d)std::cout<<"Expected misses at "<<(d+1)*10<<"% extra erasures (19,22,28 body) "
                                   <<loss[d][0]<<' '<<loss[d][1]<<' '<<loss[d][2]<<'\n';
        for(int n:{40,60,68,76,80})
            std::cout<<n<<" burst standard/short "<<n-remain(n,28,r)<<' '<<n-remain(n,22,r)<<'\n';
    }
    double score=10*bad+.006*spread-150*lo;
    for(int d=0;d<3;++d)score+=(loss[d][0]+loss[d][1]+loss[d][2])*(3-d);
    return score;
}
// Independent check after search. At 1.922 s/reply compare 1,000
// phases of a 17% blackout every 17.3 s by testing reply midpoints.
// After 20% independent extra reply erasures, only count cases inside
// the RS guaranteed bound with independent 5% unknown symbol errors.
// For the opening, charge a whole row if either byte of that row is bad.
// This deliberately ignores any gain from soft decoding or partial
// overlap. Offline profiling uses no recorded or user-entered frames.
void holdout(U r) {
    double pmf[161][161]={{1}},fec[161][161]={{1}};
    for(int n=1;n<=160;++n)for(int i=0;i<=n;++i){
        pmf[n][i]=.2*pmf[n-1][i]+(i?.8*pmf[n-1][i-1]:0);
        fec[n][i]=.95*fec[n-1][i]+(i?.05*fec[n-1][i-1]:0);
    }
    auto good=[&](int n,int k) {
        double q=0;
        for(int i=0;2*i+k<=n;++i)q+=fec[n][i];
        return q;
    };
    double fail[81][41]{};
    for(int n=0;n<=80;++n)for(int k=0;k<=std::min(n,40);++k) {
        double ok=0;
        for(int a=8;a<=k;++a)for(int b=0;b<=n-k;++b)
            ok+=pmf[k][a]*pmf[n-k][b]*good(a,8)*good(a+2*b,19);
        fail[n][k]=1-ok;
    }
    double sum=0,short_sum=0;
    int lo=40;
    for(int n=40;n<=80;++n)for(int phase=0;phase<1000;++phase) {
        Mask m;
        for(int i=n/10;i<n-n/10;++i)
            if(((2*i+1)*9610+phase*173)%173000>=29410)m.add(i);
        auto k=m.count(r);
        lo=std::min(lo,k);
        sum+=fail[m.size()][k];
        if(n==40)short_sum+=fail[m.size()][k];
    }
    std::cout<<"Holdout min rows "<<lo<<" expected 19-symbol misses at 40 (of 1000) "
             <<short_sum<<" at 40..80 (of 41000) "<<sum<<'\n';
}
int main(){
    init();
    std::cout<<"Baseline\n";cost(original,true);
    U r=original;double low=cost(r);
    for(int iteration=0;iteration<24;++iteration){
        U next=r;
        for(int i=0;i<40;++i)for(int j=i;j<40;++j) {
            auto x=r^((U(1)<<i)|(U(1)<<j));
            auto c=cost(x);
            if(c<low){low=c;next=x;}
        }
        if(r==next)break;
        r=next;
    }
    holdout(original);
    std::cout<<"Candidate\n";cost(r,true);holdout(r);
}
