// Theoretical 100x Satellite Tunnel page erasure geometry. C++20, GCC 14.
// c++ -O3 -mpopcnt -std=c++20 _ref/algorithms-matrixModem/tunnel-page-order.cpp -o /tmp/tunnel-page-order
// /tmp/tunnel-page-order
// Every correct reply contributes one 16-bit symbol. Independent shortened
// RS lanes require any eight initialization rows and 19/20/21/22/28 encrypted
// symbols. No receiver noise, symbol errors, timing or acquisition here.
// The final evaluator compares the earlier slow-table order with the new
// schedule found by tunnel-adjacent-search.cpp. The original search below
// required one row per four replies. Optimize only a fixed permutation,
// keeping the public ordinal and receiver mapping independent of pass length.
// The initial ordering is the earlier 50x receiver layout. Fix groups
// 0 and 14..19 and enumerate groups 1..13 under the constraints below.
// Heuristic cost, no claim of global optimality. Every declared erasure
// mask is checked, with perfect detection of all remaining replies.
// Single bursts have no other losses. Periodic masks also lose floor(n/10)
// positions at each end. They span all phases for lengths 60..80. Counts
// weight masks equally and do not estimate real-world probabilities.
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <vector>
namespace {
using Order=std::array<int,20>;
constexpr Order before{3,1,0,1,2,0,0,2,2,1,2,0,2,0,3,3,1,3,1,3};
struct Mask {
    std::uint64_t bits[2]{};
    void set(int i){bits[i/64]|=std::uint64_t(1)<<(i%64);}
    int count(Mask m) const {return std::popcount(bits[0]&m.bits[0])+std::popcount(bits[1]&m.bits[1]);}
};
Mask mask(Order x) {
    Mask out;
    for(int i=0;i<20;++i)out.set(4*i+x[i]);
    return out;
}
struct Test {Mask m;int available,lo,hi;};
std::vector<Test> hard,periodic;
Mask outage(int n,int a,int b) {
    Mask m;
    for(int i=0;i<n;++i)if(i<a||i>=a+b)m.set(i);
    return m;
}
Mask repeat(int n,int p,int missing,int offset) {
    Mask m;
    for(int i=n/10;i<n-n/10;++i)if((i+offset)%p>=missing)m.set(i);
    return m;
}
void initialize(){
    for(int n=60;n<=80;++n) {
        for(int k:{22,28}) {
            const int kept=k==22?(n==60||n==68?34:n==80?33:n==76?35:37):(n==60||n==68?38:39);
            for(int a=0;a<=kept;++a)hard.push_back({outage(n,a,n-kept),kept,8,kept-k});
        }
        for(int p=4;p<=12;++p)for(int w=1;w<=(p>=8?2:1);++w)for(int o=0;o<p;++o) {
            const auto m=repeat(n,p,w,o);
            const int left=m.count(m);
            if(p==9&&w==2)hard.push_back({m,left,8,left-28});
            if(n==60&&p==6)hard.push_back({m,left,10,left-22});
            periodic.push_back({m,left,0,0});
        }
    }
}
std::int64_t score(const Order& x) {
    auto v=mask(x);
    std::int64_t sum=0;
    for(const auto& t:hard){
        int r=v.count(t.m);
        sum+=1000000*(std::max(0,t.lo-r)+std::max(0,r-t.hi));
    }
    for(const auto& t:periodic){
        const int r=v.count(t.m),delta=4*r-t.available;
        sum+=delta*delta+20000*(r<8)+200*(r<9)+50*(t.available-r<28);
    }
    // Small secondary cost for variation over consecutive groups.
    for(int i=1;i<20;++i)sum+=2*std::abs(x[i]-x[i-1]);
    return sum;
}
void describe(Order x) {
    for(auto i:x)std::cout<<i<<',';
    auto v=mask(x);
    int bad=0,sse=0,short_misses=0,long_misses=0;
    for(const auto& t:hard){const int r=v.count(t.m);bad+=r<t.lo||r>t.hi;}
    for(const auto& t:periodic){const int d=4*v.count(t.m)-t.available;sse+=d*d;}
    std::cout<<"\nhard violations "<<bad<<" periodic RMS (rows vs 25%) "<<std::sqrt(sse/(16.*periodic.size()))<<'\n';
    std::cout<<"period lost min_rows n60_min n60_max missed_22 missed_28\n";
    for(int p=4;p<=12;++p)for(int w=1;w<=(p>=8?2:1);++w) {
        int lo=100,l60=100,h60=0,a=0,b=0;
        for(int n=60;n<=80;++n)for(int o=0;o<p;++o) {
            const auto m=repeat(n,p,w,o);
            const int r=v.count(m),body=m.count(m)-r;
            lo=std::min(lo,r);
            if(n==60){l60=std::min(l60,r);h60=std::max(h60,r);}
            a+=r<8||body<22;b+=r<8||body<28;
        }
        short_misses+=a;long_misses+=b;
        std::cout<<p<<' '<<w<<' '<<lo<<' '<<l60<<' '<<h60<<' '<<a<<' '<<b<<'\n';
    }
    std::cout<<"periodic masks "<<periodic.size()<<" missed_22 "<<short_misses<<" missed_28 "<<long_misses<<'\n';
    std::cout<<"prefix burst bounds for 28,22,21,20 encrypted symbols\n";
    for(int n=60;n<=80;++n){
        std::cout<<n;
        for(int k:{28,22,21,20}) {
            int b=0;
            for(;;++b){
                bool good=true;
                for(int s=0;s+b<=n;++s){
                    int r=v.count(outage(n,s,b));
                    if(r<8||n-b-r<k)good=false;
                }
                if(!good)break;
            }
            std::cout<<' '<<b-1;
        }
        std::cout<<'\n';
    }
    std::cout<<std::flush;
}
}
// Search all central position patterns with equal residue counts modulo
// six. The 48 central exchanges at n=60 must contain exactly 12 rows
// to give 10 survivors in every phase and at least 28 body symbols in
// every 2-in-9 loss. There are two partly-visible groups on the edges.
Order best=before;
std::int64_t low=1LL<<60;
std::array<int,6> residues{};
int candidates=0,min_misses=122;
void search(Order& x,int group) {
    if(group==14) {
        for(int r:residues)if(r!=2)return;
        const auto v=mask(x);
        for(int t=0;t<9;++t) {
            auto m=repeat(60,9,2,t);
            if(v.count(m)<8||m.count(m)-v.count(m)<28)return;
        }
        int misses=0;
        for(int p=4;p<=12;++p)for(int w=1;w<=(p>=8?2:1);++w)for(int t=0;t<p;++t)
            if(v.count(repeat(60,p,w,t))<8)++misses;
        min_misses=std::min(min_misses,misses);
        if(misses>2)return;
        ++candidates;
        auto k=score(x);
        if(k<low){low=k;best=x;}
        return;
    }
    for(int j=0;j<4;++j){
        const int at=4*group+j;
        const bool visible=at>=6&&at<54;
        int& r=residues[at%6];
        if(visible&&r>=2)continue;
        x[group]=j;
        r+=visible;
        search(x,group+1);
        r-=visible;
    }
}
// Earlier shortened Golay alternative. Enumerate the row rank of every
// eight-observation subset of the first sweep. Permuting the rows cannot
// change this count. The current shortened RS code has full rank for all.
void binary_subsets() {
    std::array<unsigned,20> rows{};
    for(unsigned bit=0;bit<8;++bit) {
        unsigned word=0xae3u<<bit;
        word|=(std::popcount(word)&1u)<<19;
        for(unsigned i=0;i<20;++i)rows[i]|=((word>>i)&1u)<<bit;
    }
    unsigned count=0,full=0;
    for(unsigned subset=0;subset<(1u<<20);++subset) {
        if(std::popcount(subset)!=8)continue;
        ++count;
        std::array<unsigned,8> pivots{};
        unsigned rank=0;
        for(unsigned left=subset;left;left&=left-1) {
            auto row=rows[std::countr_zero(left)];
            while(row) {
                auto& pivot=pivots[std::countr_zero(row)];
                if(!pivot){pivot=row;++rank;break;}
                row^=pivot;
            }
        }
        full+=rank==8;
    }
    std::cout<<"Shortened binary opening, full rank "<<full<<" of "<<count<<'\n';
}
int burst_limit(const Mask& selected,int n,int body_need) {
    int accepted=0;
    for(int length=1;length<=n;++length) {
        bool good=true;
        for(int start=0;start+length<=n;++start) {
            const auto received=outage(n,start,length);
            const int init=selected.count(received);
            if(init<8||n-length-init<body_need) {good=false;break;}
        }
        if(!good)break;
        accepted=length;
    }
    return accepted;
}
void evaluate_positions(const char* label,const Order& positions) {
    Mask selected;
    for(const auto at:positions)selected.set(at);
    std::cout<<"\nExact emission-position evaluation: "<<label<<'\n';
    std::cout<<"positions";
    for(const auto at:positions)std::cout<<' '<<at;
    std::cout<<'\n';
    int failed22=0,failed28=0,failed28_p9=0,min_init22=100,min_body22=100;
    int min_init28=100,min_body28=100,min_init28_p9=100,min_body28_p9=100;
    int checked28_p9=0,checked22=0;
    for(int n=60;n<=80;++n) {
        for(int p=4;p<=12;++p)for(int w=1;w<=(p>=8?2:1);++w)
            for(int phase=0;phase<p;++phase) {
                const auto kept=repeat(n,p,w,phase);
                const int available=kept.count(kept);
                const int init=selected.count(kept),body=available-init;
                ++checked22;
                min_init22=std::min(min_init22,init-8);
                min_body22=std::min(min_body22,body-22);
                failed22+=init<8||body<22;
                min_init28=std::min(min_init28,init-8);
                min_body28=std::min(min_body28,body-28);
                failed28+=init<8||body<28;
                if(p==9&&w==2) {
                    ++checked28_p9;
                    min_init28_p9=std::min(min_init28_p9,init-8);
                    min_body28_p9=std::min(min_body28_p9,body-28);
                    failed28_p9+=init<8||body<28;
                }
            }
    }
    std::cout<<"periodic checks "<<checked22<<"; 50-bit minimum (8 init + 22 body) failures "
             <<failed22<<", minimum spare init "<<min_init22<<", body "<<min_body22<<'\n';
    std::cout<<"16-byte form (8 init + 28 body) failures "<<failed28<<"/"<<checked22
             <<", minimum spare init "<<min_init28<<", body "<<min_body28<<'\n';
    std::cout<<"2/9 subset failures "<<failed28_p9<<"/"<<checked28_p9
             <<", minimum spare init "<<min_init28_p9<<", body "<<min_body28_p9<<'\n';
    std::cout<<"single contiguous erasure limits (all burst offsets), n 60..80: n / 50-bit / 16-byte\n";
    for(int n=60;n<=80;++n)
        std::cout<<n<<' '<<burst_limit(selected,n,22)<<' '
                 <<burst_limit(selected,n,28)<<'\n';
}
int main(){
    initialize();
    auto x=before;
    search(x,1);
    std::cout<<"n=60 minimum periodic misses after 1/6 and 2/9 constraints "<<min_misses<<'\n';
    std::cout<<"candidates "<<candidates<<'\n';
    std::cout<<"Before\n";describe(before);
    std::cout<<"Candidate\n";describe(best);
    binary_subsets();
    constexpr Order current_slow=[] {
        constexpr std::array<int,20> slow{
            3,3,2,1,0,3,2,2,3,2,2,1,3,3,3,3,1,3,1,3
        };
        Order positions{};
        for(int i=0;i<20;++i)positions[i]=4*i+slow[i];
        return positions;
    }();
    constexpr Order proposed{
        2,7,10,13,16,24,27,30,35,38,41,44,51,56,58,62,66,71,74,78
    };
    evaluate_positions("previous emission order",current_slow);
    evaluate_positions("revised emission order",proposed);
}
