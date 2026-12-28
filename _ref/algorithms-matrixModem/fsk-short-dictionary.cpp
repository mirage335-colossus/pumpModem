// Theoretical ten-bit DATA word counts before channel coding, copies and quiet.
// Build from the repository root:
// c++ -O2 -std=c++20 -I. -Iinclude _ref/algorithms-matrixModem/fsk-short-dictionary.cpp src/compression_short.cpp -o local-evidence/dictionary-report
// local-evidence/dictionary-report
// Each distinct base call in the compiled WW Digi / VHFdx catalog counts once.
// Equal weight for space + 0 and space + 1. No traffic or occupancy inference.
// "selected" retains the original four-bit and six-bit byte table.
// "selected+ab3pi" adds one ten-bit token and checks the production codec.
#include "datapump/compression.hpp"
#include <algorithm>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {
using namespace std::literals;
struct Station { unsigned id, grid, day; };
constexpr Station catalog[]{
#include "src/gui/legacy/ft_catalog_data.inc"
};

// Invert the base-call radices in _ref/satellite/Astra-6.3/ft-catalog/build.py.
// Only this offline comparison lowercases the sample. The codec preserves case.
std::string callsign(unsigned station) {
    std::string s(6,' ');
    unsigned v=station-2063592-4194304;
    for(int i=5;i>=3;--i) {
        s[i]=" abcdefghijklmnopqrstuvwxyz"[v%27];
        v/=27;
    }
    s[2]='0'+v%10;
    v/=10;
    s[1]="0123456789abcdefghijklmnopqrstuvwxyz"[v%36];
    v/=36;
    s[0]=" 0123456789abcdefghijklmnopqrstuvwxyz"sv.at(v);
    const auto first=s.find_first_not_of(' ');
    return s.substr(first,s.find_last_not_of(' ')-first+1);
}

struct Alphabet {
    std::string_view name, four, five;
    unsigned cost(char c) const {
        if(name=="previous") {
            if(" etao"sv.find(c)!=std::string_view::npos)return 3;
            if(c=='i'||c=='n')return 4;
            return "shrdlucmfwypbg"sv.find(c)!=std::string_view::npos?6:13;
        }
        if(four.find(c)!=std::string_view::npos)return 4;
        if(five.find(c)!=std::string_view::npos)return 5;
        if((c>='a'&&c<='z')||(c>='0'&&c<='9'))return 6;
        if(c=='/'||c=='-')return 7;
        return ".,:;?!"sv.find(c)!=std::string_view::npos?8:16;
    }
    unsigned bits(std::string_view text) const {
        unsigned n=0;
        for(char c:text)n+=cost(c);
        if(name=="selected+ab3pi") {
            // The five individual byte costs sum to 26 bits. Occurrences
            // cannot overlap, so each exact match saves 16 source bits.
            for(auto i=text.find("ab3pi");i!=text.npos;i=text.find("ab3pi",i+5))n-=16;
            using namespace datapump::compression;
            const datapump::Bytes bytes(text.begin(),text.end());
            const auto encoded=encode_short_bits(bytes);
            if(short_bit_count(bytes)!=n || encoded.size()!=n || decode_short_bits(encoded)!=bytes)
                throw std::runtime_error("current codec disagrees with model");
        }
        return n;
    }
};
}

int main() {
    std::cout<<std::fixed<<std::setprecision(4);
    for(auto table:std::initializer_list<Alphabet>{
            {"previous","",""},{"space"," aknw3","ers457"},
            {"selected"," aknw301",""},{"selected+ab3pi"," aknw301",""}}) {
        double plain=0,bits=0,callwords=0,words=0,shortwords=0;
        unsigned count=0,c4=0,c3=0,worst=0,shortcount=0,last=0;
        for(auto row:catalog) {
            if(row.id<=last)throw std::runtime_error("expected unique sorted base calls");
            last=row.id;
            const auto call=callsign(row.id);
            const auto length=table.bits(call);
            plain+=length;
            callwords+=(length+9)/10;
            for(auto flag:{" 0"," 1"}) {
                const auto n=table.bits(call+flag);
                const auto w=(n+9)/10;
                ++count;
                bits+=n;
                words+=w;
                c4+=w<=4;
                c3+=w<=3;
                worst=std::max(n,worst);
                if(call.size()<=4) {
                    shortwords+=w;
                    ++shortcount;
                }
            }
        }
        std::cout<<table.name<<" calls="<<count/2<<" mean_bits="<<2*plain/count<<" words="<<2*callwords/count
            <<" flagged_mean_bits="<<bits/count<<" words="<<words/count<<" <=4="<<c4<<" <=3="<<c3
            <<" max_bits="<<worst<<" flagged_short_call_words="<<shortwords/shortcount<<'\n';
        for(std::string_view s:{"the next pass starts in ten minutes. please listen for my signal and let me know how well you can hear it.",
                                "cq ab3pi em10, weak signal at 14:30 utc. please try again on 20m. 73",
                                "the quick brown fox jumps over the lazy dog lorem ipsum",
                                "ab3pi","ab3pi 0","ab3pi 1","AB3PI 0","ab3pi 1 go"}) {
            const auto n=table.bits(s),w=(n+9)/10;
            std::cout<<"  "<<n<<" bits / "<<w<<(w==1?" word / ":" words / ")
                     <<double(n)/s.size()<<" bits per byte  "<<s<<'\n';
        }
    }
}
