#include "gui/matrix/satellite_link.hpp"
#include "gui/matrix/satellite_if_plan.hpp"
#include "gui/matrix/satellite_panel.hpp"
#include "datapump/satellite/gp.hpp"
#include "datapump/matrix/session.hpp"
#include "datapump/crypto.hpp"
#include "datapump/resampler.hpp"
#include "matrix/satellite_if.hpp"
#include "matrix_field_capture.hpp"
#include <chrono>
#include <complex>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <numeric>
#include <sstream>
#include <filesystem>
using namespace datapump; using namespace datapump::matrix; using namespace datapump::gui::matrix_ui;
namespace fs=std::filesystem;
struct Ep {double t,rr;};
class Stage {
 audio::Resampler real_,imag_;
public:
 Stage(unsigned from,unsigned to):real_(from,to),imag_(from,to){}
 template<class F> void process(std::span<const float> real,std::span<const float> imag,const F& consume,bool end) {
  std::size_t consumed=0;
  while(consumed<real.size()||(end&&!real_.finished())) {
   std::array<float,2048>a{},b{};
   const auto pa=real_.process(real.subspan(consumed),a,end),pb=imag_.process(imag.subspan(consumed),b,end);
   if(pa.consumed!=pb.consumed||pa.produced!=pb.produced)throw Error("Matrix audio converters lost I/Q alignment");
   consumed+=pa.consumed;if(pa.produced)consume(std::span<const float>(a).first(pa.produced),std::span<const float>(b).first(pb.produced));
   if(!pa.consumed&&!pa.produced)break;
  }
  if(consumed!=real.size())throw Error("Matrix audio converter did not consume a complete capture chunk");
 }
};
int main(int argc,char**argv)try {
 if(argc<2)throw std::runtime_error("mode plans|project|decode [start duration] [station]");
 const std::string mode=argv[1];const std::string site=argc>4?argv[4]:"FW";
 auto m=*std::ranges::find(satellite::catalog(),39444,&satellite::Mode::norad);
 SatelliteSettings settings;settings.fill_pass=true;
 const auto plans=pass_receive_plans(m,435142000.,settings);
 std::cout<<std::fixed<<std::setprecision(6);
 for(std::size_t i=0;i<plans.size();++i) {const auto& q=plans[i];std::cout<<"PLAN "<<i<<" word="<<q.word_seconds<<" looks="<<q.profile.mfsk_looks<<" copies="<<q.profile.copies<<" depth="<<q.profile.mfsk_interleave_depth()<<" iq="<<q.profile.iq_rate()<<" carriers="<<q.search.carrier_radius_hz<<" clock="<<q.search.clock_tolerance_ppm<<" max_word="<<q.profile.max_word_samples()/q.profile.iq_rate_hz()<<" mean_word="<<q.profile.mean_word_seconds()<<" wide="<<q.profile.wide_audio_capture()<<" slots="<<q.profile.utc_opening_period().count()<<std::endl;}
 if(mode=="plans")return 0;
 auto plan=*std::ranges::find_if(plans,[](const auto& q){return std::abs(q.word_seconds-286.72)<.01;});
 auto& search=plan.search;search.compute=Compute::cpu;search.workers=2;search.workspace_bytes=1100*1024*1024;search.keep_detector=false;search.quiet_slots=satellite_quiet_slots;search.track_helper=false;search.satellite_carrier_tracking=true;
 const double start=argc>2?std::stod(argv[2]):1798715500.;const double requested=argc>3?std::stod(argv[3]):400.;
 const auto dir=fs::absolute("local-evidence/ao73-live-20261231-1108");const auto root=fs::absolute("local-evidence/ao73-20261231-1107");const auto stem=dir/("AO73"+site+"-01");
 std::vector<std::int16_t> pcm;
 if(site=="FW") {std::ifstream f(stem.string()+".s16",std::ios::binary|std::ios::ate);const auto bytes=std::size_t(f.tellg());pcm.resize(bytes/2);f.seekg(0);f.read(reinterpret_cast<char*>(pcm.data()),bytes);}
 else pcm=matrix_field::read_adpcm(stem.string()+".adpcm");
 std::ifstream timestamps(stem.string()+".tsv");double ms,hz;std::uint64_t cursor;std::vector<double> origins;std::uint64_t last_cursor=0;double first_ms=0,last_ms=0,gap=0;
 while(timestamps>>ms>>cursor>>hz) {auto frames=site=="FW"?cursor/2:2*(cursor/1009*1001+(cursor%1009>8?cursor%1009-8:0));if(frames>pcm.size())break;if(!first_ms)first_ms=ms;if(last_ms)gap=std::max(gap,(ms-last_ms)*.001);last_ms=ms;origins.push_back(ms*.001-double(frames)/48000.);last_cursor=cursor;}
 if(origins.size()<30)throw std::runtime_error("too few timestamp packets");std::ranges::sort(origins);
 const double t0=origins[origins.size()/100]-(site=="FW"?.1:.17);
 std::cout<<"CAPTURE "<<site<<" rate=48000 samples="<<pcm.size()<<" t0="<<t0<<" end="<<t0+pcm.size()/48000.<<" packet_p99_p01="<<origins[origins.size()*99/100]-origins[origins.size()/100]<<" max_gap="<<gap<<" assumed_network_lag="<<(site=="FW"?.1:.17)<<std::endl;
 const auto first=static_cast<std::int64_t>(std::llround((start-t0)*48000));if(first<0||std::size_t(first)>=pcm.size())throw std::runtime_error("start outside capture");const auto count=std::min<std::size_t>(std::llround(requested*48000),pcm.size()-first);
 std::ifstream eph(root/(site+"39444.orbit.tsv"));std::string line;std::getline(eph,line);double t,az,el,r,rr,sun;std::vector<Ep> orbit;while(eph>>t>>az>>el>>r>>rr>>sun)orbit.push_back({t,rr});if(orbit.size()<2)throw std::runtime_error("missing orbit");
 auto ifplan=matrix_if_plan(m,1000.,0.,false);if(mode=="decode-fixed"){ifplan.shift_hz=2350.;ifplan.band={0,0,0,1000,false};}
 auto scout=std::make_unique<datapump::matrix::detail::SatelliteIf>();Stage input(48000,4000),interpolation(4000,plan.profile.iq_rate());
 std::unique_ptr<ReceiveBank> rx;if(mode=="decode"||mode=="decode-fixed") {rx=std::make_unique<ReceiveBank>(plan.profile,Crypto::amateur(),search);rx->set_capture_utc(UtcTime(std::chrono::nanoseconds(std::llround(start*1e9))),.35);}
 std::ofstream projected(root/("replay/"+site+".iq"),std::ios::binary);
 double pass_boundary=0.;
 {std::ifstream f(root/"AMSAT-GP.kvn");std::string raw{std::istreambuf_iterator<char>(f),{}};satellite::Orbit o(satellite::parse_gp_kvn(raw).at(39444));
 const satellite::Site receiver_site=site=="FW"?satellite::Site{32.821796,-97.319701,200}:satellite::Site{33.652,-97.377,309};
 const auto boundary=matrix_receive_pass_end(o,receiver_site,1798715527.163,5);if(boundary)pass_boundary=*boundary;}
 std::cout<<"PASS_BOUNDARY native_gui_utc="<<pass_boundary<<" receiver_radius_miles=5 orbit_file=AMSAT-GP.kvn"<<std::endl;
 std::vector<std::uint16_t> decoded;
 std::uint64_t output=0;unsigned words=0,quiet=0,complete=0;double phase=0;std::size_t ei=0;double previous_offset=std::numeric_limits<double>::infinity();
 const auto consume=[&](std::span<const float> a,std::span<const float> b) {
  std::vector<Sample> iq(a.size());for(std::size_t j=0;j<iq.size();++j)iq[j]={a[j],b[j]};projected.write(reinterpret_cast<const char*>(iq.data()),iq.size()*sizeof(Sample));output+=iq.size();
  if(rx)rx->push_stream_batches(iq,false,{},0,[&](std::vector<Receipt> batch){for(const auto& x:batch){std::cout<<"RECEIPT decision="<<int(x.decision)<<" payload="<<x.payload.value_or(65535)<<" ordinal="<<x.ordinal<<" first_sample="<<x.first_sample<<" through="<<x.scored_through<<" score="<<x.score<<" cutoff="<<x.cutoff<<std::endl;if(x.decision==Decision::data){++words;decoded.push_back(*x.payload);}else if(x.decision==Decision::quiet)++quiet;else if(x.decision==Decision::complete)++complete;}});
 };
 const auto emit=[&](std::span<const float> real,std::span<const float> imag,bool end=false) {
  input.process(real,imag,[&](auto a,auto b){interpolation.process(a,b,consume,false);},end);
  if(end)interpolation.process({},{},consume,true);
 };
 for(std::size_t k=0;k<count;k+=4096) {
  const auto n=std::min<std::size_t>(4096,count-k);std::vector<float> a(n),b(n);
  for(std::size_t j=0;j<n;++j) {const double utc=start+(k+j)/48000.;while(ei+1<orbit.size()&&orbit[ei+1].t<=utc)++ei;if(ei+1>=orbit.size())throw std::runtime_error("orbit end");const double vel=std::lerp(orbit[ei].rr,orbit[ei+1].rr,utc-orbit[ei].t);const double f=145958000.*(1.-vel/299792.458)-145947000.+ifplan.shift_hz;const float x=pcm[first+k+j]/32768.f;a[j]=2*x*std::cos(phase);b[j]=-2*x*std::sin(phase);phase=std::remainder(phase+2*std::numbers::pi*f/48000,2*std::numbers::pi);}
  const auto ready=scout->process(a,b,ifplan.band);emit(std::span(a).first(ready),std::span(b).first(ready));
  if(k%(4096*64)==0||std::abs(scout->offset_hz()-previous_offset)>100) {std::cout<<"PROGRESS utc="<<start+k/48000.<<" seconds="<<k/48000.<<" IF_offset="<<scout->offset_hz()<<" total_correction="<<ifplan.shift_hz+scout->offset_hz()<<" output="<<output<<std::endl;previous_offset=scout->offset_hz();}
 }
 std::array<float,4096>a,b;for(;;){const auto n=scout->flush(a,b);if(!n)break;emit(std::span(a).first(n),std::span(b).first(n));}emit({},{},true);
 if(rx){rx->push_stream_batches({},true,{},0,[&](std::vector<Receipt> batch){for(const auto& x:batch)std::cout<<"DRAIN_RECEIPT decision="<<int(x.decision)<<" payload="<<x.payload.value_or(65535)<<" score="<<x.score<<std::endl;});if(pass_boundary>0&&start+count/48000.>=pass_boundary)if(const auto x=rx->finish_satellite_pass()){++complete;std::cout<<"PASS_END_RECEIPT decision="<<int(x->decision)<<" satellite_pass_end="<<x->satellite_pass_end<<" observed_end="<<start+count/48000.<<std::endl;}
 if(complete&&!decoded.empty()){const auto text=decode_message(MessageKind::text,decoded);std::cout<<"PRODUCTION_TEXT ";for(const auto byte:text.text)std::cout<<static_cast<char>(byte);std::cout<<" DATA_WORDS";for(const auto word:decoded)std::cout<<' '<<word;std::cout<<std::endl;}const auto p=rx->processing();if(p.acquisition_observation){const auto& x=*p.acquisition_observation;std::cout<<"BEST score="<<x.score<<" cutoff="<<x.cutoff<<" payload="<<x.payload.value_or(65535)<<" ordinal="<<x.ordinal<<" carrier="<<x.carrier_hz<<" first="<<x.first_sample<<" through="<<x.scored_through<<std::endl;}std::cout<<"FINISH scored="<<p.scored_through<<" fill="<<p.acquisition_fill_samples<<" words="<<words<<" quiet="<<quiet<<" complete="<<complete<<" gaps="<<p.input_gaps<<" observed="<<count/48000.<<std::endl;}
 std::cout<<"OUTPUT IQ frames="<<output<<" rate="<<plan.profile.iq_rate()<<" epoch="<<start<<std::endl;
}catch(const std::exception&e){std::cerr<<e.what()<<std::endl;return 1;}
