// Fixed clock and fixed IF passband, no message, carrier fit or detection input.
#include "search_fft.hpp"
#include <array>
#include <bit>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <sstream>
#include <stdexcept>

namespace fft = datapump::modem::detail::search_fft;
using namespace std;
constexpr size_t rate=48000, sample_count=10220832, n=512, width=rate*480/1000;
static_assert(endian::native==endian::little && sizeof(float)==4);
struct Run { double utc; size_t start, end; };

int main(int argc,char **argv) try {
    if (argc!=3) throw runtime_error("use window_power MAP SAMPLES");
    vector<float> x(sample_count);
    ifstream samples(argv[2],ios::binary);
    if (!samples.read(reinterpret_cast<char *>(x.data()),sample_count*4) || samples.peek()!=EOF)
        throw runtime_error("bad capture length");
    ifstream map(argv[1]);
    string row;
    getline(map,row);
    vector<Run> runs;
    size_t offset=0;
    while (getline(map,row)) {
        istringstream fields(row);
        double time;
        size_t seq,dial,gap,start,len;
        string mode;
        if (!(fields>>seq>>time>>dial>>mode>>gap>>start>>len) || start!=offset ||
            mode!="IF" || len>sample_count-offset) throw runtime_error("capture map");
        if (gap) runs.push_back({time,start,start});
        if (runs.empty()) throw runtime_error("no recording anchor");
        runs.back().end=offset+=len;
    }
    if (offset!=sample_count || runs.size()!=68) throw runtime_error("sample coverage");
    fft::FloatPlan plan(n);
    array<complex<float>,n> bins;
    array<float,n> hann;
    double window_sum=0;
    for (size_t j=0;j<n;++j) {
        hann[j]=float(.5-.5*cos(2*numbers::pi*j/n));
        window_sum+=double(hann[j])*hann[j];
    }
    cout << "slot\tkey_utc_s\toffset\tband_6_18\tedge_6_8\tedge_16_18\touter_edges_6_7_17_18\n" << setprecision(12);
    for (unsigned slot=1;slot<=96;++slot) {
        const auto t=1798847018+4*(slot-1);
        size_t start=0,covered=0;
        for (const auto& r:runs) {
            const auto i=llround((t+1.50-r.utc)*rate);
            if (i>=0 && size_t(i)+width<=r.end-r.start) {
                start=r.start+i;
                ++covered;
            }
        }
        if (covered!=1) throw runtime_error("gap or overlap");
        double power=0,lo=0,hi=0,outer=0;
        unsigned segments=0;
        for (size_t i=start;i+n<=start+width;i+=n/2) {
            for (size_t j=0;j<n;++j) bins[j]=hann[j]*x[i+j];
            fft::fft(bins,false,plan);
            for (size_t k=n/8;k<=3*n/8;++k) {
                const double y=norm(bins[k])*(k==n/8 || k==3*n/8 ? .5:1.);
                power+=y;
                if (k*rate<=8000*n) lo+=y;
                if (k*rate>=16000*n) hi+=y;
                if (k*rate<=7000*n || k*rate>=17000*n) outer+=y;
            }
            ++segments;
        }
        const double factor=2./(segments*n*window_sum);
        if (!(power>0 && isfinite(power) && segments==89)) throw runtime_error("power");
        cout<<slot<<'\t'<<t<<'\t'<<start<<'\t'<<power*factor<<'\t'<<lo*factor<<'\t'<<hi*factor<<'\t'<<outer*factor<<'\n';
    }
} catch (const exception& e) {
    cerr<<e.what()<<'\n';
    return 1;
}
