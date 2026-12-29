// SO-131, 2026-12-29 16:57 UTC. Offline known-opening diagnostic only.
// Run from this directory. No recording, radio or live receiver interfaces.
#include "matrix_field_capture.hpp"
#include "gui/matrix/satellite_transfer.hpp"
#include "datapump/satellite/gp.hpp"
#include "datapump/crypto.hpp"
#include "datapump/matrix/message.hpp"
#include "datapump/matrix/receiver.hpp"
#include "matrix/fm_relay.hpp"

#include <iostream>
#include <iomanip>
#include <sstream>

using namespace std;
using namespace datapump;
using namespace datapump::matrix;
using namespace datapump::gui::matrix_ui;
using namespace matrix_field;
using CF = complex<float>;
extern "C" {
void* fftwf_plan_dft_1d(int, CF*, CF*, int, unsigned);
void fftwf_execute(void*);
void fftwf_destroy_plan(void*);
}

constexpr int fft_size = 3072, window = 768;
constexpr double bin_hz = 12000. / fft_size, opening = 1798563457.024;
using Word = array<int,128>;
using Alphabet = array<Word,1024>;

static Alphabet public_words() {
    const auto modes = satellite::catalog();
    const auto mode = ranges::find(modes,101101,&satellite::Mode::norad);
    if (mode == modes.end()) throw runtime_error("missing SO-131");
    SatelliteSettings settings;
    settings.fill_pass = true;
    settings.watts = 50.;
    settings.automatic_power = false;
    settings.courtesy = AveragePower::full;
    const auto plans = pass_receive_plans(*mode,mode->uplink_hz,settings);
    const auto plan = ranges::find_if(plans,[](const auto& q) {
        return q.fits && abs(q.word_seconds-20.48)<1e-5;
    });
    if (plan==plans.end()) throw runtime_error("missing long calendar");
    auto p = plan->profile;
    p.fec_channel = FecChannel::parse("0");
    p.validate();
    if (!p.so131_narrow || p.position_count()!=16 || p.tone_spacing_hz()!=62.5 ||
        p.mfsk_interleave_depth()!=2) throw runtime_error("changed profile");
    const auto key = Crypto::amateur();
    const auto slot = utc_data_start_at_or_after(UtcTime(chrono::seconds(1798563455)),p);
    const auto first = utc_transmit_word_address(p,slot,0);
    const auto addr = utc_opening_address(slot,p);
    if (first!=878204813) throw runtime_error("wrong UTC opening");
    Alphabet words{};
    for (unsigned u=0; u<words.size(); ++u) {
        const vector<uint16_t> text{uint16_t(u)};
        datapump::matrix::detail::TransmissionWordContext context(p,key,first,addr,text);
        auto word = context.prepare(0);
        AudioWaveform wave(p,word.schedule,word.payload,1.f,0,word.adjacent);
        if (wave.tones().size()!=128) throw runtime_error("wrong schedule size");
        size_t j=0;
        for (const auto& t:wave.tones()) {
            const int f = 8 + lround(p.position_hz(t.position)/62.5);
            if (f<0 || f>=16) throw runtime_error("invalid position");
            words[u][j++]=f;
        }
    }
    ifstream reference("reference/C.tones.tsv");
    string line;
    getline(reference,line);
    for (int k:words[1004]) {
        double utc,duration,w,id,f;
        if (!getline(reference,line) || !(istringstream(line)>>utc>>duration>>w>>id>>f) ||
            f!=(k-8)*62.5) throw runtime_error("recorded tone reference mismatch");
    }
    return words;
}

struct Peak {double value=-1; int bin=0;};

int main() try {
    const auto words = public_words();
    const auto audio = read_adpcm("captures/AR-02.adpcm");
    const auto origin = origin_from_packets("captures/AR-02.tsv",.170,2484); // Freeze the first complete preview.
    const auto dials = read_dials("captures/AR-02.dials");
    ifstream input("AR.orbit.tsv");
    string line;
    getline(input,line);
    double epoch=0,utc,az,el,range,rate,sun;
    vector<OrbitPoint> orbit;
    while (input>>utc>>az>>el>>range>>rate>>sun) {
        if (orbit.empty()) epoch=utc;
        if (utc!=epoch+orbit.size()) throw runtime_error("noncontiguous orbit");
        orbit.push_back({436888000.*(1.-rate/299792.458)});
    }
    vector<CF> x(fft_size),y(fft_size);
    auto plan=fftwf_plan_dft_1d(fft_size,x.data(),y.data(),-1,64);
    if (!plan) throw runtime_error("FFT plan failed");
    cout<<"offset_s\tlag_ms\tblock\trank_1004\tscore_1004\tcenter_1004_Hz\tbest_other_word\tscore_other\tcenter_other_Hz\n";
    for (int offset:{0,-60,-30,30}) for (int lag:{-125,-141,-109,-157,-93}) {
        if (offset && lag!=-125) continue;
        const auto first=llround((opening+offset-origin-2.)*input_rate);
        if (first<0) throw runtime_error("missing pre-roll");
        const auto start=origin+first/double(input_rate)+2.;
        vector<array<array<double,16>,128>> table(461);
        array<int,4> n{};
        for (int j=0;j<128;++j) for (int delta:{-32,0,32}) {
            const double t=j*.160+.080+(lag+delta)*.001;
            if (ranges::any_of(dials,[&](auto& d){return abs(start+t-d.utc)<.125;})) continue;
            double dial=0;
            for (auto d:dials) if (d.utc<=start+t) dial=d.hz;
            if (!dial) throw runtime_error("no matching dial");
            const long i=first+lround((t+2.)*input_rate);
            for (int k=0;k<window;++k)
                x[k]=float(audio.at(i+k-window/2))*float(.5-.5*cos(2*numbers::pi*k/window));
            fftwf_execute(plan);
            array<float,1205> power{};
            for (int k=24;k<=1228;++k) power[k-24]=norm(y[k]);
            auto mid=power.begin()+power.size()/2;
            nth_element(power.begin(),mid,power.end());
            array<float,1229> contrast{};
            for (int k=24;k<=1228;++k)
                contrast[k]=clamp(10.*log10((norm(y[k])+1.e-12)/(*mid+1.e-12)),0.,20.);
            const int zero=lround((interpolated_center(orbit,epoch,start+t)-dial)/bin_hz);
            ++n[j/32];
            for (int b=0;b<=460;++b) for (int tone=0;tone<16;++tone) {
                const int k=zero-460+2*b+(tone-8)*16;
                if (k>=24&&k<=1228) table[b][j][tone]+=contrast[k];
            }
        }
        if (ranges::find(n,0)!=n.end()) throw runtime_error("empty quarter");
        array<array<Peak,1024>,7> best{};
        for (int b=0;b<=460;++b) for (unsigned u=0;u<words.size();++u) {
            array<double,4> s{};
            for (int j=0;j<128;++j) s[j/32]+=table[b][j][words[u][j]];
            const auto keep=[&](int block,double value) {
                if (value>best[block][u].value) best[block][u]={value,2*b-460};
            };
            for (int q=0;q<4;++q) keep(q,s[q]/n[q]);
            keep(4,(s[0]+s[1])/(n[0]+n[1]));
            keep(5,(s[2]+s[3])/(n[2]+n[3]));
            keep(6,(s[0]+s[1]+s[2]+s[3])/(n[0]+n[1]+n[2]+n[3]));
        }
        const array<string,7> names{"Q1","Q2","Q3","Q4","first_half","last_half","whole"};
        for (size_t block=0;block<names.size();++block) {
            const auto& r=best[block];
            unsigned other=0,rank=1;
            for (unsigned u=0;u<words.size();++u) if (u!=1004) {
                if (r[u].value>=r[1004].value) ++rank;
                if (r[u].value>r[other].value) other=u;
            }
            cout<<fixed<<setprecision(4)<<offset<<'\t'<<lag<<'\t'<<names[block]<<'\t'<<rank
                <<'\t'<<r[1004].value<<'\t'<<r[1004].bin*bin_hz<<'\t'<<other
                <<'\t'<<r[other].value<<'\t'<<r[other].bin*bin_hz<<'\n';
        }
    }
    fftwf_destroy_plan(plan);
} catch(const exception& e) {
    cerr<<e.what()<<'\n';
    return 1;
}
