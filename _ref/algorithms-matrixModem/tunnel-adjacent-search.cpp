// Theoretical 100x Tunnel opening placement search. Run in this directory:
// c++ -std=c++20 -O3 -mpopcnt tunnel-adjacent-search.cpp -o /tmp/order && /tmp/order
// Only exact erasures, all surviving replies correct. See tunnel-page-order.cpp
// for the independent per-prefix comparison against earlier schedules.
// Equal-weighted masks are engineering stress cases, not occurrence rates.
// This searches a restricted family, with no global optimality claim.
#include <algorithm>
#include <array>
#include <bit>
#include <bitset>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace {
using Bits=std::bitset<80>;
using Low=std::uint64_t;
struct Check {Bits mask; int min,max; bool periodic;};
std::array<std::vector<Check>,81> checks;
struct Bound {Low lost;int min;};
std::vector<Bound> center;
int best=1000000,candidates=0;
Bits position;

void setup() {
    for(int n=60;n<=80;++n) {
        // Preserve the earlier study's single-burst floors and at least
        // 27 missing replies anywhere in the shortest compact train.
        const int standard=(n==60||n==68)?38:39;
        const int compact=n==60||n==80?33:n==68?34:n==76?35:37;
        for(int kept:{compact,standard})for(int a=0;a<=kept;++a) {
            Bits visible;
            for(int i=0;i<n;++i)visible[i]=i<a||i>=a+n-kept;
            checks[n].push_back({visible,8,kept-(kept==compact?22:28),false});
        }
        for(int p=4;p<=12;++p)for(int w=1;4*w<=p&&w<=2;++w)for(int phase=0;phase<p;++phase) {
            Bits visible,lost;
            for(int i=n/10;i<n-n/10;++i) {
                if((i+phase)%p<w)lost.set(i);
                else visible.set(i);
            }
            const bool large=p==9&&w==2;
            checks[n].push_back({visible,8,int(visible.count())-(large?28:22),true});
            // At 60, exactly twelve opening rows survive both horizons.
            // At most four can be lost. Two in nine must leave 28 body rows.
            if(n==60)center.push_back({lost.to_ullong(),large?int(lost.count())-8:0});
        }
    }
    std::stable_sort(center.begin(),center.end(),[](auto a,auto b){return a.min>b.min;});
}

// After a feasible first 60 exchanges, place five more openings near
// four-reply spacing. Reject each impossible prefix immediately.
void extend(Bits x,int n,int rows,int penalty) {
    if(rows>20||rows+80-n<20||penalty>=best)return;
    for(const auto& t:checks[n]) {
        int k=int((x&t.mask).count());
        if(k<t.min||k>t.max)return;
        if(t.periodic) {
            penalty+=5*(int(t.mask.count())-k<28)+2*(k==8);
            if(penalty>=best)return;
        }
    }
    if(n==80) {best=penalty;position=x;return;}
    if(n>=4*rows-1)extend(x|(Bits(1)<<n),n+1,rows+1,penalty+std::abs(n-(4*rows+2)));
    if(n<=4*rows+5)extend(x,n+1,rows,penalty);
}

// Two out of eight in each residue class ensure ten survive every sixth
// reply missing, for all six phases of the 48-exchange central window.
void search(Low x,int residue) {
    for(auto t:center) {
        const int lost=std::popcount(x&t.lost);
        if(lost>4||lost+2*(6-residue)<t.min)return;
    }
    if(residue<6) {
        for(int a=6+residue;a<54;a+=6)for(int b=a+6;b<54;b+=6)
            search(x|(Low(1)<<a)|(Low(1)<<b),residue+1);
        return;
    }
    ++candidates;
    // Three additional initialization rows, at least one at either edge.
    for(Low l=1;l<64;++l)if(std::popcount(l)<=2)
        for(Low r=1;r<64;++r)if(std::popcount(l)+std::popcount(r)==3) {
            Low y=x|l|(r<<54);
            int penalty=0,row=0;
            for(auto v=y;v;v&=v-1)penalty+=std::abs(std::countr_zero(v)-(4*(row++)+2));
            extend(Bits(y),60,15,penalty);
        }
}
}

int main() {
    setup();
    search(0,0);
    std::cout<<"Central candidates "<<candidates<<", heuristic cost "<<best<<"\n";
    for(int i=0;i<80;++i)if(position[i])std::cout<<i<<' ';
    std::cout<<'\n';
    return position.count()==20?0:1;
}
