#include "gui/matrix/satellite_transfer.hpp"
#include "datapump/satellite/gp.hpp"
#include "datapump/crypto.hpp"
#include "datapump/matrix/message.hpp"
#include "datapump/matrix/receiver.hpp"
#include "matrix/tone_observation.hpp"
#include <iostream>
#include <fstream>
#include <iomanip>
#include <algorithm>
#include <numbers>
#include <set>
using namespace std;
using namespace datapump;
using namespace datapump::satellite;
using namespace datapump::matrix;
using namespace datapump::gui::matrix_ui;
void require(bool ok,string text){if(!ok)throw runtime_error(text);}
string stamp(double when){auto t=time_t(floor(when));char s[50];strftime(s,50,"%F %T",gmtime(&t));return string(s);}
int main(int argc,char**argv)try{
 require(argc==2,"usage: render earliest_DATA_unix_utc");
 ifstream f("AMSAT-GP.kvn");string raw{istreambuf_iterator<char>(f),{}};
 Orbit orbit(parse_gp_kvn(raw).at(44881));
 auto modes=catalog();auto sat_it=ranges::find(modes,44881,&Mode::norad);
 require(sat_it!=modes.end(),"TO-108 missing from satellite catalog");
 auto sat=*sat_it;
 Site tx{30.5052,-97.8203,240},fw{32.821796,-97.319701,200},nm{32.74884,-105.9776,1234};
 SatelliteSettings s{35.,0.,13.};s.fill_pass=true;
 auto payload=encode_message(MessageKind::text,Bytes{'a','b','3','p','i'});
 require(payload.size()==1&&payload.front()==1004,"unexpected text mapping");
 cout<<fixed<<setprecision(6)<<"Offline only. No radio access. Public Amateur ab3pi="<<payload.front()<<" default uplink="<<sat.uplink_hz+matrix_channel(sat).offset_hz<<" test uplink="<<sat.uplink_hz<<" return="<<sat.downlink_hz<<'\n';
 auto plans=pass_receive_plans(sat,sat.uplink_hz,s);
 for(auto& plan:plans)cout<<"calendar_s="<<plan.word_seconds<<" baud="<<plan.profile.fsk_rate_hz()<<" copies="<<plan.profile.copies<<" reference="<<plan.cn0_db_hz<<'\n';
 auto plan=ranges::find_if(plans,[](auto&q){return abs(q.word_seconds-56.32)<1e-6;});require(plan!=plans.end(),"current TO-108 calendar missing");
 auto p=plan->profile;p.fec_channel=FecChannel::parse("0");p.validate();
 auto place=satellite_placement(sat,0.,s,p);
 require(place.kind==SatellitePlacementKind::inside&&!overlaps_ft_window(sat,place,0.),"expected passband/FT clearance");
 auto base=utc_data_start_at_or_after(UtcTime(chrono::nanoseconds(llround(stod(argv[1])*1e9))),p);
 double start=chrono::duration<double>(base.time_since_epoch()).count();
 double stop=start+plan->word_seconds,end=stop+satellite_quiet_slots*plan->word_seconds;
 require(start>=1798517250.&&stop<1798517520.&&end<1798517900.,"outside intended pass");
 auto key=Crypto::amateur();auto ord=utc_transmit_word_address(p,base,0);
 auto addr=utc_opening_address(base,p);
 matrix::detail::TransmissionWordContext context(p,key,ord,addr,payload);auto w=context.prepare(0);
 AudioWaveform wave(p,w.schedule,w.payload,1.f,0,w.adjacent);
 auto n=wave.size_samples();
 require(n==2703360&&w.schedule.tones.size()==1760&&p.fsk_rate_hz()==31.25&&p.tone_spacing_hz()==62.5&&!p.hopping&&!p.fhss.enabled(),"unexpected waveform");
 auto range=satellite_tone_range(p);double center=1500.-.5*(range.low_hz+range.high_hz),shift=center-p.transmit_audio_center_hz();
 require(center+range.low_hz>400&&center+range.high_hz<2600,"audio range");
 cout<<"DATA "<<stamp(start)<<" unix="<<start<<" end="<<stop<<" quiet_end="<<end<<" opening="<<addr<<" ordinal="<<ord<<" audio_ref="<<center<<" shift="<<shift<<" frames="<<n<<" tones="<<w.schedule.tones.size()<<" RF_limits="<<place.low_hz<<".."<<place.high_hz<<"\n";
 ofstream tones("reference.tsv"),dial("tracking.tsv"),pcm("ab3pi-data.s16",ios::binary);
 tones<<fixed<<setprecision(6);dial<<fixed<<setprecision(6)<<"utc_unix\tTX_el_deg\tFW_el_deg\tNM_el_deg\tCP_LSB_dial_hz\tFW_RX_center_hz\tNM_RX_center_hz\tCP_RF_hz\n";
 set<double> used;double min_rms=1,max_rms=0,max_error=0;
 for(size_t i=0;i<w.schedule.tones.size();++i){
  auto &tone=w.schedule.tones[i];auto hz=p.position_hz(tone.position[w.payload^w.schedule.word_mask]);used.insert(hz);
  tones<<.032*i<<'\t'<<.032<<'\t'<<sat.downlink_hz+hz<<'\n';
  array<float,1536> y;array<double,1536> phase;
  for(size_t j=0;j<y.size();++j)phase[j]=remainder(2*numbers::pi*shift*(i*y.size()+j)/48000.,2*numbers::pi);
  require(wave.render(y,i*y.size(),phase)==y.size(),"incomplete PCM");
  double energy=0.,num=0.,den=0.;
  for(size_t j=0;j<y.size();++j){
   require(isfinite(y[j])&&abs(y[j])<=1.0001,"unsafe PCM");int16_t sample=lround(32500.*y[j]);
   pcm.write(reinterpret_cast<char*>(&sample),sizeof sample);energy+=y[j]*y[j];
   if(j>=480&&j<1056){num+=y[j]*(y[j-1]+y[j+1]);den+=2.*y[j]*y[j];}
  }
  double rms=sqrt(energy/y.size());min_rms=min(min_rms,rms);max_rms=max(max_rms,rms);
  double actual=acos(num/den)*48000./(2*numbers::pi);max_error=max(max_error,abs(actual-hz-center));
 }
 for(int i=-250;i<=int(ceil((end-start+10)*5));i++){
  auto t=start+.2*i;auto a=orbit.at(t,tx).value(),b=orbit.at(t,fw).value(),c=orbit.at(t,nm).value();
  auto q=[](Position x){return 1.-x.range_rate_km_s/299792.458;};auto up=sat.uplink_hz/q(a);
  dial<<t<<'\t'<<a.elevation_deg<<'\t'<<b.elevation_deg<<'\t'<<c.elevation_deg<<'\t'<<round(up+center)<<'\t'<<sat.downlink_hz*q(b)<<'\t'<<sat.downlink_hz*q(c)<<'\t'<<up<<'\n';
  if(i==0||i==140||i==281||i==1690)cout<<stamp(t)<<" el CP/FW/NM="<<a.elevation_deg<<'/'<<b.elevation_deg<<'/'<<c.elevation_deg<<" dial="<<round(up+center)<<" FW/NM="<<sat.downlink_hz*q(b)<<'/'<<sat.downlink_hz*q(c)<<'\n';
 }
 cout<<"positions="<<used.size()<<" tone RMS range="<<min_rms<<".."<<max_rms<<" max_interior_freq_error_hz="<<max_error<<"\n";
 require(used.size()==32&&max_error<.1&&pcm&&tones&&dial,"output verification failed");
}catch(exception&e){cerr<<e.what()<<'\n';return 1;}
