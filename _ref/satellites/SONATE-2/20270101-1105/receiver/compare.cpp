// Recorded IF only. No device, service, clock or operating receiver changes.
#include "datapump/tunnel/sonate_receiver.hpp"
#include "gui/tunnel/packet_carrier.hpp"
#include "gui/tunnel/pass_replay.hpp"
#include "search_fft.hpp"
#include "tests/matrix_field_capture.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <random>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace sn = datapump::tunnel::sonate;
using namespace std;
using Z = complex<float>;
constexpr int rate=48000, span_s=384;
constexpr double opening=1798801514, pi=numbers::pi;
using Samples=vector<float>;
#include "frontend.hpp"

// Use a published source-clock fit, never per-key alignment or inserted silence.
void unpack(const string& file,double origin,const string& out) {
    vector<int16_t> data;
    if(file.ends_with(".adpcm"))data=matrix_field::read_adpcm(file);
    else {
        ifstream f(file,ios::binary|ios::ate);
        auto size=f.tellg();
        if(size<=0||size>120000000||size%2)throw runtime_error("PCM size");
        data.resize(size/2); f.seekg(0);
        if(!f.read(reinterpret_cast<char*>(data.data()),size))throw runtime_error("PCM read");
    }
    long at=lround((opening-origin)*rate);
    if(at<0||at+span_s*rate>long(data.size()))throw runtime_error("outside recording");
    Samples x(span_s*rate);
    for(size_t i=0;i<x.size();++i)x[i]=data[at+i]/32768.f;
    ofstream f(out,ios::binary);
    f.write(reinterpret_cast<const char*>(x.data()),x.size()*4);
    f.close();if(!f)throw runtime_error("PCM write");
}

// Full-pass, payload-blind acquisition. Compare each interval's strongest
// line against the same search later in that key. No satellite-specific offset.
int acquire(span<const float> x) {
    namespace fft=datapump::modem::detail::search_fft;
    constexpr int n=32768, width=23040, mid=n/4, range=n/12;
    fft::FloatPlan plan(n);
    vector<Z> bins(n);
    vector<int> peaks,late;
    for(int slot=0;slot<96;++slot) {
        if(!sn::field_plan(sn::slot_at(opening+4*slot),sn::Profile::rapid).active)continue;
        for(int j:{0,1}){
            const size_t first=slot*4*rate+rate*3/2+j*rate*13/10;
            for(int i=0;i<width;++i)bins[i]=x[first+i]*float(.5-.5*cos(2*pi*i/width));
            fill(bins.begin()+width,bins.end(),Z{});
            fft::fft(bins,false,plan);
            int peak=mid-range;
            for(int k=peak+1;k<=mid+range;++k)if(norm(bins[k])>norm(bins[peak]))peak=k;
            (j?late:peaks).push_back(lround((peak-mid)*double(rate)/n));
        }
    }
    int best=0, count=0;
    for(int hz=-4000;hz<=4000;hz+=10) {
        auto nearby=[&](int f){return abs(f-hz)<=75;};
        int excess=count_if(peaks.begin(),peaks.end(),nearby)-count_if(late.begin(),late.end(),nearby);
        if(excess>count){best=hz;count=excess;}
    }
    if(count<4)return 0;
    erase_if(peaks,[=](int f){return abs(f-best)>75;});
    sort(peaks.begin(),peaks.end());
    return 10*lround(peaks[peaks.size()/2]/10.);
}

void response() {
    for(double frequency:{12000.,13200.,13275.,14200.}){
        Samples x(rate);
        for(size_t i=0;i<x.size();++i)x[i]=.01*cos(2*pi*frequency*i/rate);
        auto y=datapump::gui::tunnel_ui::IfAudioProjector{}.process(x,true,false,0.);
        bool usb=false;front_end(x,"flat",0.,usb);
        auto gain=[](const auto& a){
            double p=0;
            for(size_t i=rate/4;i<a.size();++i)p+=double(a[i])*a[i];
            return 10*log10(p/(a.size()-rate/4)/.00005);
        };
        cout<<frequency<<'\t'<<gain(y)<<'\t'<<gain(x)<<'\n';
    }
}

void replay_file(const filesystem::path& file) {
    namespace ui=datapump::gui::tunnel_ui;
    ui::Settings settings;
    settings.sonate_auto=true;
    ui::Events events;
    events.received=[](const auto& m){
        cout<<"delivery "<<m.utc<<" authenticated="<<m.authenticated<<" hex="<<hex<<setfill('0');
        for(auto c:m.bytes)cout<<setw(2)<<unsigned(c);
        cout<<dec<<'\n';
    };
    cout<<ui::replay_pass(file,settings,events,{})<<'\n';
}

// Prepare the analog-input format for the existing GUI replay handler.
// Here "FM-D" identifies the audio boundary. No discriminator is applied.
void gui_check(Samples& x,const filesystem::path& dir) {
    if(x.size()!=span_s*rate||!filesystem::create_directory(dir))
        throw runtime_error("expected full recording and a new output directory");
    const int center=acquire(x);
    cout<<"unit reference offset "<<center<<" Hz\n";
    bool usb=false;
    front_end(x,"unit",center,usb);
    ofstream raw(dir/"capture.f32le",ios::binary),index(dir/"capture.tsv");
    raw.write(reinterpret_cast<const char*>(x.data()),x.size()*4);
    index<<"seq\tutc\tdial_hz\tmode\tdiscontinuity\tsample_offset\tsamples\n"<<setprecision(17);
    for(size_t i=0;i<x.size();i+=960)
        index<<i/960<<'\t'<<opening+double(i)/rate<<"\t145825000\tFM-D\t"<<(i==0)<<'\t'<<i<<"\t960\n";
    index.close();raw.close();
    if(!index||!raw)throw runtime_error("writing input pair");
    replay_file(dir/"capture.tsv");
}

struct Row { sn::Slot slot; string stage; unsigned lane; sn::Decision d; };
int main(int argc,char** argv) try {
    if(argc==5&&string(argv[1])=="unpack"){unpack(argv[2],stod(argv[3]),argv[4]);return 0;}
    if(argc==2&&string(argv[1])=="response"){response();return 0;}
    if(argc==3&&string(argv[1])=="replay"){replay_file(argv[2]);return 0;}
    const bool gui=argc==4&&string(argv[2])=="gui";
    if(!gui&&argc!=10)throw runtime_error("compare RAW.f32 MODE CENTER_HZ NOISE_DB|clean SEED SHIFT_S BLOCK FIRST_OFFSET_S TRACE|-");
    ifstream f(argv[1],ios::binary|ios::ate);
    const auto bytes=f.tellg();
    if(bytes!=streamoff(4*rate*span_s)&&bytes!=streamoff(4*(rate*span_s-1)))
        throw runtime_error("expected full pass float32 mono input");
    Samples x(bytes/4);
    f.seekg(0);
    if(!f.read(reinterpret_cast<char*>(x.data()),bytes))throw runtime_error("read");
    if(any_of(x.begin(),x.end(),[](float v){return !isfinite(v)||abs(v)>16;}))
        throw runtime_error("invalid float input");
    if(gui){gui_check(x,argv[3]);return 0;}
    const string mode=argv[2], noise=argv[4];
    double center=string(argv[3])=="auto"?0:stod(argv[3]);
    const double shift=stod(argv[6]), offset=stod(argv[8]);
    const unsigned seed=stoul(argv[5]), block=stoul(argv[7]);
    if(!block||block>rate||!isfinite(center)||!isfinite(shift)||!isfinite(offset)||
       abs(center)>4000||abs(shift)>1.2||abs(offset)>.1)throw runtime_error("parameters");
    double rms=0;
    for(auto s:x)rms+=double(s)*s;
    rms=sqrt(rms/x.size());
    if(noise!="clean"){
        mt19937 gen(seed);
        normal_distribution<float> normal;
        const auto db=stod(noise);
        if(!isfinite(db)||abs(db)>30||!rms)throw runtime_error("noise level");
        float sd=float(rms*pow(10.,db/20));
        for(auto& s:x)s=(mode.starts_with("empty-")?0.f:s)+sd*normal(gen);
    }
    const auto start=chrono::steady_clock::now();
    auto since=[&]{return chrono::duration<double>(chrono::steady_clock::now()-start).count();};
    const auto cpu=clock();
    if(string(argv[3])=="auto")center=acquire(x);
    if(mode=="scan"){cout<<center<<'\n';return 0;}
    sn::PageReceiver rx({},"0",{},false,{},sn::Profile::rapid);
    vector<Row> rows;
    rx.trace([&](sn::Slot k,string_view stage,unsigned lane,const sn::Decision& d) {
        rows.push_back({k,string(stage),lane,d});
    });
    datapump::gui::tunnel_ui::IfAudioProjector projector;
    const bool stock=mode=="stock"||mode=="inverted";
    bool usb=stock;
    if(!stock&&mode!="saved")front_end(x,mode.starts_with("empty-")?mode.substr(6):mode,center,usb);
    double front=since();
    unsigned messages=0,early=0,ranked=0,final=0,at_delivery=0;
    string result="-";
    const auto record=[&](const auto& r,bool eof) {
        if(!r||!r->message)return;
        if(r->continuation)throw runtime_error("unexpected history");
        ++messages;
        if(eof)++final;
        else early=1+unsigned((r->slot.utc-opening)/4);
        ranked+=r->ranked; at_delivery=r->strong;
        ostringstream value;
        value<<r->message->utc<<'/'<<r->message->authenticated<<'/'<<hex<<setfill('0');
        for(auto c:r->message->bytes)value<<setw(2)<<unsigned(c);
        result=value.str();
    };
    for(size_t at=0;at<x.size();at+=block) {
        auto chunk=span<const float>(x).subspan(at,min(size_t(block),x.size()-at));
        Samples mapped;
        if(stock){
            const auto before=since();
            mapped=projector.process(chunk,at==0,mode=="inverted",center);
            if(mapped.size()!=chunk.size())throw runtime_error("bad projection");
            chunk=mapped;front+=since()-before;
        }
        record(rx.consume(opening+offset+double(at)/rate+shift,chunk,at==0,
                          usb?sn::Input::usb:sn::Input::fm),false);
    }
    const unsigned before_fit=rx.pass_strong();
    record(rx.finish_pass(),true);
    const auto& pass=rx.last_pass();
    const auto wall=since(),cpu_s=double(clock()-cpu)/CLOCKS_PER_SEC;
    if(pass.fields!=64||pass.quiet!=32)throw runtime_error("incomplete pass");
    sn::Evidence winners;
    unsigned qstrong=0;
    ofstream log;
    if(string(argv[9])!="-"){
        log.open(argv[9]);if(!log)throw runtime_error("trace");
        log<<"key\tstage\tlane\tposition\tvalue\tvote\tratio\tpilot_ratio\tdelay\thz\tstrong\tweak\tveto\n"<<setprecision(10);
    }
    for(size_t n=0;n<rows.size();++n){
        const auto& [k,s,l,d]=rows[n];
        const auto plan=sn::field_plan(k,sn::Profile::rapid);
        const int pos=plan.active?int(plan.positions[l]):-1;
        if(s=="background-rejected")continue;
        if(s=="quiet"&&d.strong())++qstrong;
        const bool veto=n+1<rows.size()&&rows[n+1].stage=="background-rejected";
        if(!veto&&plan.active&&(s=="scheduled"||s.starts_with("fit-"))&&d.weak())
            winners.add(pos,d);
        if(log.is_open())log<<long(k.utc)<<'\t'<<s<<'\t'<<l<<'\t'<<pos<<'\t'<<d.value<<'\t'<<d.vote<<'\t'
            <<d.ratio<<'\t'<<d.pilot_ratio<<'\t'<<d.delay<<'\t'<<d.hz<<'\t'<<d.strong()<<'\t'<<d.weak()<<'\t'<<veto<<'\n';
    }
    if(winners.strong()!=pass.strong())throw runtime_error("trace mismatch");
    ostringstream choices;
    for(auto& d:winners.decisions) {
        if(d.strong())choices<<hex<<setfill('0')<<setw(2)<<d.value;
        else choices<<"--";
    }
    cout<<setprecision(8)<<mode<<'\t'<<center<<'\t'<<noise<<'\t'<<seed<<'\t'<<shift<<'\t'<<block<<'\t'<<offset
        <<'\t'<<rms<<'\t'<<before_fit<<'\t'<<pass.strong()<<'\t'<<qstrong<<'\t'<<pass.control_hits
        <<'\t'<<messages<<'\t'<<early<<'\t'<<at_delivery<<'\t'<<ranked<<'\t'<<final<<'\t'<<result
        <<'\t'<<front<<'\t'<<wall<<'\t'<<cpu_s<<'\t'<<choices.str()<<endl;
} catch(const exception& e) {cerr<<e.what()<<endl;return 1;}
