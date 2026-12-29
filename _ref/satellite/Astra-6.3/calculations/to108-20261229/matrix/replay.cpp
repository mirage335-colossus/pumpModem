#include "gui/matrix/satellite_link.hpp"
#include "datapump/crypto.hpp"
#include "datapump/matrix/message.hpp"
#include "datapump/matrix/receiver.hpp"
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <cmath>
#include <complex>
using namespace std;using namespace datapump;using namespace datapump::matrix;using namespace datapump::gui::matrix_ui;
constexpr double opening=1798517373.44;
UtcTime toTime(double utc){return UtcTime(chrono::nanoseconds(llround(utc*1e9)));}
int main(int argc,char**argv)try{
 if(argc<3||argc>5)throw runtime_error("replay synthetic|file.cf32 epoch [time_adjust_s] [mix_hz]");
 auto modes=satellite::catalog();auto mode=ranges::find(modes,44881,&satellite::Mode::norad);
 if(mode==modes.end())throw runtime_error("TO-108 missing from satellite catalog");
 auto m=*mode;
 SatelliteSettings cfg{35.,0.,13.};cfg.fill_pass=true;
 auto plans=pass_receive_plans(m,435280000.,cfg);
 auto found=ranges::find_if(plans,[](auto&p){return abs(p.word_seconds-56.32)<.001;});
 if(found==plans.end())throw runtime_error("short profile missing");
 auto p=found->profile;p.fec_channel=FecChannel::parse("0");p.validate();
 auto s=found->search;s.compute=Compute::cpu;s.workers=2;s.keep_detector=false;s.quiet_slots=satellite_quiet_slots;s.satellite_carrier_tracking=true;s.track_helper=false;s.clock_sync=ClockSync{};
 const double epoch=stod(argv[2]);const double change=argc>3?stod(argv[3]):0, mix=argc>4?stod(argv[4]):0;
 if(p.iq_rate()!=8000||!isfinite(epoch)||!isfinite(mix)||!isfinite(change))throw runtime_error("clock or rate");
 const auto key=Crypto::amateur();
 cout<<fixed<<setprecision(6)<<"epoch="<<epoch<<" time_adjust_s="<<change<<" mix_hz="<<mix<<" carrier_radius_hz="<<s.carrier_radius_hz<<" calendar_s="<<p.mean_word_seconds()<<" depth="<<p.mfsk_interleave_depth()<<"\n";
 vector<Sample>x;
 const string scenario=argv[1];
 bool synthetic=scenario=="synthetic"||scenario=="once5"||scenario=="once10"||scenario=="once20"||scenario=="cycles21";
 if(synthetic){
  const auto when=utc_data_start_at_or_after(toTime(opening-.001),p);
  const auto actual=chrono::duration<double>(when.time_since_epoch()).count();if(abs(actual-opening)>.0001)throw runtime_error("opening");
  auto payload=encode_message(MessageKind::text,Bytes{'a','b','3','p','i'});
  auto data=modulate(p,make_utc_opening_schedule(p,key,utc_opening_address(when,p)),payload.at(0));
  x.resize(600*8000);mt19937 g(44881);normal_distribution<float> z(0,.70710678);
  for(auto&v:x)v=Sample(z(g),z(g));
  if(auto bg=getenv("TO108_CONTROL_PROJECTION")){
   ifstream in(bg,ios::binary|ios::ate);
   if(!in||in.tellg()!=streamoff(400*8000*8))throw runtime_error("background size");
   x.resize(400*8000);in.seekg(0);
   if(!in.read((char*)x.data(),x.size()*8))throw runtime_error("background read");
   cout<<"INJECTION on real projected background "<<bg<<" baseline 0.4976 average on-power per unit total background power, no station calibration"<<endl;
  }
  auto first=llround((opening-epoch+.096)*8000);
  double E=0;for(auto v:data)E+=norm(v);
  double scale=sqrt(pow(10.,.1*36.)/8000.*data.size()/E);
  cout<<"synthetic ONLY word="<<payload.at(0)<<" 36dB-Hz in unit white noise, gate "<<scenario<<" +281.25Hz +96ms gate also applies to following CW ID\n";
  if(auto gain=getenv("TO108_TEST_DB")){
   scale*=pow(10.,stod(gain)/20.);cout<<"injected power increment dB "<<gain<<endl;
  }
  auto add=[&](long i,Sample v){const double t=i/8000.;
   bool on=scenario=="synthetic"?fmod(t+.63,7.)<2.:scenario=="cycles21"?fmod(t+.63,21.)<7.:
    (t>=18.&&t<18.+(scenario=="once5"?5.:scenario=="once10"?10.:20.));
   if(on)x.at(first+i)+=v*Sample(polar(scale,2*M_PI*281.25*i/8000.));};
  for(size_t i=0;i<data.size();i++)add(i,data[i]);
  double t=56.52;for(string letter:{".-","-...","...--",".--.",".."}){for(char c:letter){double d=(c=='.'?1:3)/15.;for(long i=lround(t*8000);i<lround((t+d)*8000);i++)add(i,{1,0});t+=d+1./15.;}t+=2./15.;}
 }else{
  ifstream in(argv[1],ios::binary|ios::ate);if(!in||in.tellg()<streamoff(8*8000)||in.tellg()>streamoff(8*8000*900)||streamoff(in.tellg())%8)throw runtime_error("invalid capture size");
  x.resize(in.tellg()/8);in.seekg(0);if(!in.read((char*)x.data(),x.size()*8))throw runtime_error("short read");
 }
 if(mix)for(size_t i=0;i<x.size();i++)x[i]*=Sample(polar(1.,-2*M_PI*mix*i/8000.));
 Receiver rx(p,key,s);rx.set_capture_utc(toTime(epoch+change));vector<uint16_t> words;int n=0,nd=0,nc=0;bool expected=false;
 for(size_t i=0;i<x.size();i+=16000)for(auto&r:rx.push(span(x).subspan(i,min(size_t(16000),x.size()-i)))){
  ++n;cout<<epoch+change+r.first_sample/8000.<<" "<<(r.decision==Decision::data?"DATA":r.decision==Decision::complete?"COMPLETE":r.decision==Decision::uncertain?"UNCERTAIN":"QUIET")
    <<" addr="<<r.ordinal<<" score="<<r.score<<" cutoff="<<r.cutoff<<" carrier="<<r.carrier_hz+mix;
  if(r.payload)cout<<" word="<<*r.payload;
  cout<<endl;
  if(r.decision==Decision::data&&r.payload){++nd;words.push_back(*r.payload);}
  if(r.decision==Decision::complete){++nc;expected|=(words==vector<uint16_t>{1004});words.clear();}
 }
 cout<<"samples_s="<<x.size()/8000.<<" decisions="<<n<<" data="<<nd<<" complete="<<nc<<" complete_ab3pi="<<expected<<" gaps="<<rx.processing().input_gaps<<endl;
 return synthetic&&!expected?1:0;
}catch(exception&e){cerr<<e.what()<<endl;return 2;}
