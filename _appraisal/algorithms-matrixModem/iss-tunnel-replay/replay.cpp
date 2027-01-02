// Offline only. No station I/O. Pair the native 48 kHz OpenWebRX decoder
// with the unchanged Satellite Tunnel live listener group.
#include "gui/tunnel/session.hpp"
#include "gui/tunnel/packet_carrier.hpp"
#include "datapump/tunnel/tracking.hpp"
#include "datapump/tunnel/transmit.hpp"
#include "matrix_field_capture.hpp"
#include "tunnel/sideband.hpp"
#include "tunnel/page_code.hpp"
#include <bit>
#include <iostream>
#include <iomanip>
#include <sstream>
#include <numeric>
#include <fstream>
#include <cmath>
#include <algorithm>
namespace ui=datapump::gui::tunnel_ui;
namespace tt=datapump::tunnel;
using namespace std;
namespace fs=std::filesystem;
using V=vector<float>;
constexpr int rate=48000;
constexpr double pi=numbers::pi;
static_assert(endian::native==endian::little,"The desktop test uses signed little-endian samples");
struct Geometry {
    vector<double> hz; double epoch=0;
    Geometry(string site) {
        ifstream file("orbit/iss-11-00-to-11-15-rates.csv");
        for(string line;getline(file,line);){
            replace(line.begin(),line.end(),',',' ');istringstream f(line);string tag;double utc,v,r,e,voice,data;
            if(f>>tag>>utc>>v>>r>>e>>voice>>data&&tag==site){
                if(hz.empty())epoch=utc;
                if(epoch+hz.size()!=utc)throw runtime_error("orbit coverage");
                hz.push_back(data);
            }
        }
        if(hz.empty())throw runtime_error("unknown site");
    }
    double operator()(double utc)const {
        double t=utc-epoch;
        if(!isfinite(t)||t<0||t>=hz.size()-1)throw runtime_error("orbit time out of range");
        size_t n=size_t(t);
        return lerp(hz.at(n),hz.at(n+1),t-n);
    }
};
// Offline reconstruction of a real 12 kHz IF from a fixed USB recording.
// Analytic quadrature uses a centered, 127-tap Blackman Hilbert transform.
// Preserve gain and sample order, discard unsupported endpoints. The
// downlink prediction is the only frequency input, never decoded fields.
V station_if(const string& file, const string& site,double delay,double stop) {
    ifstream in(file+".tsv"); vector<double> origins;double dial=0,first=0,last=0,gap=0; size_t lastbyte=0;
    for(string line;getline(in,line);){
        istringstream f(line);long long ms;size_t cursor;double hz;
        if(!(f>>ms>>cursor>>hz))continue;
        if(!first)first=.001*ms;
        if(!cursor||cursor<=lastbyte||cursor>8000000||ms*.001<last||
           !isfinite(hz)||hz<437000000||hz>438000000)
            throw runtime_error("bad timing map");
        if(dial&&dial!=hz)throw runtime_error("changed dial");
        dial=hz; if(last)gap=max(gap,ms*.001-last);last=ms*.001;
        if(last>stop)break;
        lastbyte=cursor;
        auto samples=2*((cursor/1009)*1001+(cursor%1009>8?cursor%1009-8:0));
        origins.push_back(last-samples/double(rate));
    }
    if(origins.empty())throw runtime_error("no map");
    sort(origins.begin(),origins.end()); double t0=origins[origins.size()/100]-delay;
    auto raw=matrix_field::read_adpcm(file+".adpcm",lastbyte);
    Geometry predict(site);V out;
    double phase=0,step=0,acc=0;
    cout<<setprecision(14)<<"site="<<site<<" first="<<first<<" anchor="<<t0<<" lag="<<delay<<" packets="<<origins.size()<<" max_interarrival="<<gap<<" seconds="<<raw.size()/double(rate)<<" dial="<<dial<<" expected_audio_start="<<predict(t0)-dial<<" expected_audio_end="<<predict(t0+raw.size()/double(rate))-dial<<endl;
    float h[32];for(int k=0;k<32;k++){
        int n=2*k+1;h[k]=float(2/(pi*n)*(.42+.5*cos(pi*n/63)+.08*cos(2*pi*n/63)));
    }
    for(size_t i=63;i+63<raw.size();i++){
        if((i-63)%960==0){
            auto f=[&](size_t at){return 2*pi/rate*(12000+dial-predict(t0+double(at)/rate));};
            step=f(i);acc=(f(i+960)-step)/960.;
        }
        float q=0;
        for(int k=0;k<32;k++){int n=2*k+1;q+=h[k]*(raw[i-n]-raw[i+n]);}
        out.push_back(float((raw[i]*cos(phase)-q*sin(phase))/32768.));
        phase+=step;step+=acc;if(phase>pi)phase-=2*pi;if(phase< -pi)phase+=2*pi;
    }
    return out;
}
struct Native {
    ui::Memory state;
    ui::Settings settings;
    ui::Memory::Listeners listeners;
    ui::IfAudioProjector if_audio;
    tt::SidebandTracker tracker;
    size_t deliveries=0, frames=0;
    Native(unsigned divider=0) {
        settings.divider=divider;settings.channel="0";settings.target="iss-uhf";
        settings.live=true;settings.wide_if=true;
        listeners=state.listen_live(settings,*tt::relay("iss-uhf"));
    }
    void drain(){
        for(auto& [name,r]:state.listeners)for(auto& m:r->take_messages()){
            cout<<"delivery "<<name<<" at="<<frames/double(rate)<<" utc="<<m.utc<<" authenticated="<<m.authenticated<<" size="<<m.bytes.size()<<" hex=";
            for(auto b:m.bytes)cout<<hex<<setw(2)<<setfill('0')<<unsigned(b);
            cout<<dec<<endl;
            deliveries++;
        }
    }
    void run(span<const float> x,double applied=0){
        for(size_t i=0;i<x.size();i+=960){
            const auto n=min(x.size()-i,size_t(960));double mixer=ui::if_mixer_hz(applied,applied);
            if(!ui::valid_audio_ramp(true,applied,applied))throw runtime_error("unsupported mixer correction");
            auto y=if_audio.process(x.subspan(i,n),frames==0,false,mixer);
            if(y.size()!=n)throw runtime_error("projection rejected");
            tracker.correct(y,applied-mixer,applied-mixer);
            tt::Receiver::consume_group(listeners,y);
            frames+=n;drain();
        }
    }
    void finish(){
        for(auto& [id,r]:state.listeners)r->finish_capture();
        drain();
        for(auto& [id,r]:state.listeners)cout<<id<<" stripes="<<r->stripes_received()<<" attempts="<<r->assembly_attempts()<<" dropped="<<r->dropped_messages()<<"\n";
        cout<<"deliveries="<<deliveries<<endl;
    }
};

// Read-only diagnostic for the existing detector. The native result is returned unchanged.

// GNU ld --wrap, using the Linux x86-64 libstdc++ mangling. The symbol is
// also read by build.py. It must match the linked library's signature.
#define SYMBOL "_ZN8datapump6tunnel6detail14detect_historyESt4spanIKfLm18446744073709551615EEjRKNS0_6SearchERNS1_15SidebandHistoryESt10stop_token"
using Detector=decltype(tt::detail::detect_history);
extern Detector original asm("__real_" SYMBOL);
extern Detector trace asm("__wrap_" SYMBOL);
static double epoch=0;
static vector<tt::Stripe> detected;
static bool detail_log=true;
static size_t samples_fed=0;
optional<tt::Stripe> trace(span<const float> pcm,unsigned div,const tt::Search&s,tt::detail::SidebandHistory& h,stop_token tok){
    auto r=original(pcm,div,s,h,tok);
    if(r&&s.page&&div==50){
        if(detail_log){
            cout<<fixed<<setprecision(5)<<"hit "<<epoch+(double(samples_fed)-pcm.size()+r->start_sample)/rate<<" ord "<<r->ordinal<<" freq "<<r->frequency_offset_hz<<" confidence "<<r->confidence<<" data ";
            for(auto value:r->data)cout<<hex<<setw(2)<<setfill('0')<<unsigned(value);
            cout<<dec<<" support";for(auto w:r->byte_confidence)cout<<' '<<w;
            cout<<" record";for(size_t i=0;i<4;i++)cout<<' '<<tt::record_byte_offset(div,r->ordinal,i,true);cout<<endl;
        }
        detected.push_back(*r);
    }
    return r;
}
void put(Native& n,span<const float> x,double correction=0.) {
    for(size_t t=0;t<x.size();t+=960){
        auto v=x.subspan(t,min<size_t>(x.size()-t,960));
        samples_fed+=v.size();
        n.run(v,correction);
    }
}
void gap(Native& n){
    for(auto& [name,r]:n.state.listeners)r->discontinuity();
    n.if_audio.reset();n.tracker.reset();samples_fed=0;
}
void replay(const string &which,double lag,double correction,unsigned div){
    if(which!="oregon"&&which!="oregon2"&&which!="all"&&which!="pair"&&which!="main")
        throw runtime_error("unknown recording");
    Native group(div);
    auto part=[&](string path,string site,double base,double stop){
        auto a=station_if("web/"+path,site,lag,stop);
        epoch=base-lag;
        put(group,a,correction);
    };
    if(which=="main"){
        detail_log=false;
        part("east/AR-ISS437825-USB2","AR-NG5P",1798888026.018,1798888216);
    }
    else if(which=="oregon")part("west/OR-live-ISS-1","OR-K7OLI",1798887995.7,1798888160);
    else if(which=="oregon2")part("west/OR2-live-ISS-1","OR2",1798887987.2,1798888160);
    else{
        if(which=="all"){
            part("east/AR-ISS437825.initial-badcuts","AR-NG5P",1798887943.4,1798887952);
            gap(group);
        }
        if(which=="all"||which=="pair"){
            part("east/AR-ISS437825-USB-partial-1","AR-NG5P",1798887993.3,1798888001);
            gap(group);
        }
        part("east/AR-ISS437825-USB2","AR-NG5P",1798888026.018,1798888170);
    }
    group.finish();
}

// The synthetic page is fixed across all comparisons. It is never read by the field replay.
double mean_square(span<const float> x){double e=0;for(double v:x)e+=v*v;return e/x.size();}
void inject(bool ar, double db, double offset, double applied, V* stream=nullptr) {
    if(!isfinite(db)||db < -60||db>0)throw runtime_error("out of range dB");
    tt::Record record{};
    ifstream in("replay/controls/fixture.bin",ios::binary);
    if(!in.read((char*)record.data(),record.size()))throw runtime_error("record");
    auto background=ar?station_if("web/east/AR-ISS437825-USB2","AR-NG5P",0,1798888335):station_if("web/west/OR-live-ISS-1","OR-K7OLI",0,1798888160);
    const size_t first=(ar?220:20)*rate,window=rate*5/2,fields=32;
    if(first+window*fields>background.size())throw runtime_error("background too short");
    span<const float> b=span(background).subspan(first,window*fields);
    const auto power=mean_square(b);
    tt::Sender tx(record,50,2,0,true);Native group;
    tt::DownlinkConfig cfg;cfg.front_end=tt::FrontEnd::if12;cfg.spread=tt::Spread::none;
    cfg.deviation_hz=2000;cfg.rf_offset_hz=offset;cfg.rf_drift_hz_s=0;cfg.add_noise=false;cfg.reply_delay_seconds=0;
    size_t correct=0,total=0;
    double coefficient=0,energy=0,duration=0;
    detail_log=false;
    for(size_t k=0;k<fields;k++){
        const auto frame=tt::transmit("AB3PI","ARISS",tx.payload_at(k),{true,18,4});
        auto captured=tt::simulate_downlink(frame,cfg);
        if(captured.samples.empty()||captured.telemetry.cancelled||captured.samples.size()+4800>window)throw runtime_error("fixture size");
        auto base=b.subspan(k*window,window);
        V segment(base.begin(),base.end());
        if(!k){
            auto ref=cfg;ref.rf_offset_hz=0.;
            const auto centered=tt::simulate_downlink(frame,ref);
            coefficient=sqrt(power/mean_square(centered.samples))*pow(10.,db/20.);
        }
        for(size_t j=0;j<captured.samples.size();j++){
            double add=coefficient*captured.samples[j];
            segment[4800+j]+=float(add);energy+=add*add;duration++;
        }
        if(stream){
            stream->insert(stream->end(),segment.begin(),segment.end());
            continue;
        }
        detected.clear();gap(group);put(group,segment,applied);
        for(auto &s:detected){
            bool ok=s.ordinal==k&&s.data.size()==4;
            for(size_t n=0;ok&&n<4;n++)ok=s.data[n]==record.at(tt::record_byte_offset(50,k,n,true));
            correct+=ok;total++;
        }
    }
    if(stream)return;
    group.finish();
    cout<<"control reference_db="<<db<<" residual="<<offset<<" correction="<<applied<<" fields="<<fields
        <<" background_rms="<<sqrt(power)<<" level_during_packet_db="<<10*log10(energy/duration/power)
        <<" exact_50_page="<<correct<<" observed_50_page="<<total<<" messages="<<group.deliveries<<endl;
}
// Continuous 16-bit manual IF path, with identical data exported to a private sound source.
void continuous(const string& output,const string& level,double offset){
    V stream(2*rate,0.f);
    if(level=="live"){
        if(offset!=0)throw runtime_error("live export uses the orbital correction only");
        auto a=station_if("web/east/AR-ISS437825-USB2","AR-NG5P",0,1798888170);
        stream.insert(stream.end(),a.begin(),a.end());
    }else inject(true,stod(level),offset,0,&stream);
    double peak=0;for(auto v:stream)peak=max(peak,abs(double(v)));
    cout<<"input="<<level<<" offset="<<offset<<" gain=0.4 peak="<<peak<<" secs="<<stream.size()/48000.<<endl;
    if(peak>2.49)throw runtime_error("clip");
    if(fs::exists(output))throw runtime_error("output exists");
    ofstream pcm(output,ios::binary);
    for(auto& v:stream){int16_t q=int16_t(lround(.4*32768*v));pcm.write((char*)&q,2);v=q/32768.f;}
    pcm.close();if(!pcm)throw runtime_error("write");
    Native n;detail_log=false;
    for(size_t i=0;i<stream.size();i+=1200){
        auto x=n.if_audio.process(span(stream).subspan(i,min<size_t>(1200,stream.size()-i)),i==0,false);
        tt::Receiver::consume_group(n.listeners,x);
        n.frames+=x.size();n.drain();
    }
    cout<<"before_finish="<<n.deliveries<<endl;n.finish();
}
// Export a matched shifted recording for the desktop comparison. This
// operates on signed sample units, with zero extension at the two edges.
void shift_file(span<const float> x,double hz,const fs::path& path){
    if(fs::exists(path))throw runtime_error("output exists");
    ofstream out(path,ios::binary);
    double h[32],peak=0;
    for(int k=0;k<32;k++){
        const int n=2*k+1;
        h[k]=2/(pi*n)*(.42+.5*cos(pi*n/63)+.08*cos(2*pi*n/63));
    }
    // Match the twelve significant digits of the stored median.
    ostringstream value;
    value<<setprecision(12)<<hz;
    hz=stod(value.str());
    for(size_t i=0;i<x.size();++i){
        double q=0;
        for(size_t k=0;k<32;k++){
            const size_t n=2*k+1;
            q+=h[k]*((i>=n?32768.*x[i-n]:0)-(i+n<x.size()?32768.*x[i+n]:0));
        }
        const double t=-2*pi*hz*i/rate;
        const double v=32768.*x[i]*cos(t)-q*sin(t);
        peak=max(peak,abs(v));
        if(peak>32767)throw runtime_error("recentered audio would clip");
        const auto sample=int16_t(lround(v));
        out.write((const char*)&sample,2);
    }
    out.close();
    if(!out)throw runtime_error("failed PCM export");
    cout<<"measured_hz="<<hz<<" samples="<<x.size()<<" peak="<<peak<<endl;
}
// Offline experiment. The median rule is not part of the shipping ISS GUI.
void estimate(const string& path,bool omit_prefix,bool full,const fs::path& output={}){
 detail_log=false;
 if(fs::file_size(path)>15000000||fs::file_size(path)<960000||fs::file_size(path)%2)
     throw runtime_error("expected 10 to 156 seconds of signed mono audio");
 ifstream file(path,ios::binary);V x; int16_t q;
 while(file.read((char*)&q,2))x.push_back(q/32768.f);
 if(!file.eof()||x.size()<10*rate||x.size()*2!=fs::file_size(path))
     throw runtime_error("incomplete PCM");
 tt::Mission m; m.station({34.81,-92.21,166});m.receiver(1);
 ifstream tle("orbit/2027-01-02-04_38-TLE.tle");
 if(m.import_elements(string(istreambuf_iterator<char>(tle),{}))!=1)throw runtime_error("TLE");
 auto relay=tt::relay("iss-uhf");
 ui::PacketCarrier probe;double last=0;
 vector<double> hits;
 for(size_t i=0;i+1200<=(full?x.size():10*rate);i+=1200){
   double epoch=1798888024.018;
   probe.consume_if(m,*relay,epoch+i/48000.,437825000.,span(x).subspan(i,1200),i==0,false,ui::PacketCarrierPurpose::echo);
   auto mm=probe.last_measurement();
   if(mm&&mm->utc>last){
     cout<<"measurement sec="<<mm->utc-epoch<<" offset_hz="<<mm->physical_audio_hz<<" span="<<mm->modulation_span_hz<<"\n";
     hits.push_back(mm->physical_audio_hz);last=mm->utc;
   }
 }
 cout<<"estimates="<<hits.size()<<endl;
 double correction=0;
 if(hits.size()>=3){
   sort(hits.begin(),hits.end());double hz=hits[hits.size()/2];cout<<"upper_median_hz="<<setprecision(12)<<hz<<endl;
   if(abs(hz)<=4000 && hits.back()-hits.front()<=50)correction=hz;
 }
 if(full&&hits.size()<3)return;
 if(!output.empty()){
     shift_file(x,correction,output);
     return;
 }
 size_t omit=omit_prefix?10*rate:0;
 cout<<(full?"full_correction=":"first_10s_only_correction=")<<correction<<" omitted="<<omit<<endl;
 Native n;
 n.run(span(x).subspan(omit),correction);
 n.finish();
}
// Source-side reference only. Write a WAV file for independent AX.25 inspection.
// This does not use a modem output device, PTT or the station's random record.
void uplink(const fs::path& path){
    if(fs::exists(path))throw runtime_error("output exists");
    tt::Record record{};
    ifstream in("replay/controls/fixture.bin",ios::binary);
    if(!in.read((char*)record.data(),record.size()))throw runtime_error("record");
    tt::Sender tx(record,50,2,0,true);
    const auto via=tt::relay("iss-uhf")->digipeater_path;
    vector<int16_t> samples;
    for(size_t k=0;k<62;k++){
        auto payload=tx.payload_at(k);
        const auto audio=tt::transmit("AB3PI",via,payload);
        cout<<dec<<k<<" "<<audio.size()<<" ";
        for(auto value:payload)cout<<hex<<setw(2)<<setfill('0')<<unsigned(value);
        cout<<dec<<"\n";
        for(float sample:audio)
            samples.push_back(int16_t(lround(32767*clamp(sample,-1.f,1.f))));
        samples.resize(samples.size()+rate/4);
    }
    ofstream out(path,ios::binary);
    const auto put=[&](uint32_t value,int n=4){out.write((const char*)&value,n);};
    const auto bytes=uint32_t(samples.size()*2);
    out<<"RIFF";put(36+bytes);out<<"WAVEfmt ";put(16);put(1,2);put(1,2);
    put(rate);put(2*rate);put(2,2);put(16,2);out<<"data";put(bytes);
    out.write((const char*)samples.data(),bytes);
    out.close();
    if(!out)throw runtime_error("WAV write failed");
}
int main(int argc,char** argv)try{
    if(argc<2)throw runtime_error("specify field, control, continuous, buffered, discard, full, shift or uplink");
    const string mode=argv[1];
    if(mode=="uplink"&&argc==3)uplink(argv[2]);
    else if(mode=="shift"&&argc==4)estimate(argv[2],false,false,argv[3]);
    else if(mode=="field"&&argc==5)replay(argv[2],stod(argv[3]),stod(argv[4]),0);
    else if(mode=="control"&&argc==6&&(string(argv[2])=="AR"||string(argv[2])=="OR"))
        inject(string(argv[2])=="AR",stod(argv[3]),stod(argv[4]),stod(argv[5]));
    else if(mode=="continuous"&&argc==5)continuous(argv[2],argv[3],stod(argv[4]));
    else if(argc==3&&(mode=="buffered"||mode=="discard"||mode=="full"))
        estimate(argv[2],mode=="discard",mode=="full");
    else throw runtime_error("invalid case or argument count");
    return 0;
}catch(const exception& e){cerr<<e.what()<<endl;return 1;}
