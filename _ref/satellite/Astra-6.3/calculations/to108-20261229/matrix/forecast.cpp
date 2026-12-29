#include "gui/matrix/satellite_transfer.hpp"
#include "datapump/satellite/gp.hpp"
#include <fstream>
#include <iostream>
#include <algorithm>
#include <iomanip>
using namespace std;using namespace datapump;using namespace satellite;using namespace gui::matrix_ui;
int main(){
 ifstream in("AMSAT-GP.kvn");if(!in)throw runtime_error("cannot open AMSAT-GP.kvn");string file{istreambuf_iterator<char>(in),{}};auto elements=parse_gp_kvn(file);auto element=elements.find(44881);if(element==elements.end())throw runtime_error("TO-108 missing from AMSAT-GP.kvn");Orbit orbit(element->second);
 auto modes=catalog();auto m=ranges::find(modes,44881,&Mode::norad);if(m==modes.end())throw runtime_error("TO-108 missing from satellite catalog");
 Site tx{30.5052,-97.8203,240},fw{32.821796,-97.319701,200},nm{32.74884,-105.9776,1234};
 cout<<fixed<<setprecision(4);
 for(auto rx:{fw,nm}){
  auto win=predict_common_passes(orbit,tx,rx,1798516809.,1200,{},10.).at(0);
  for(double offset:{0.,-5000.})for(double margin:{13.,0.}){
   SatelliteOpportunity op{size_t(m-modes.begin()),win,offset,{},5};op.launch_slack_seconds=15.;
   SatelliteSettings s{35.,0.,margin};s.fill_pass=true;
   auto result=plan_transfer(orbit,op,tx,rx,s,win.start_utc,1,matrix::satellite_quiet_slots,0,SatelliteSchedule::conditional);
   cout<<(rx==fw?"FW":"NM")<<" offset="<<offset<<" target="<<margin<<"dB ";
   if(!result){cout<<"no transfer\n";continue;}
   auto&t=*result;
   cout<<"nominal_W="<<t.link.effective_watts<<" model_min_margin_dB="<<t.min_margin_db<<" cn0="<<t.link.cn0_db_hz<<" start="<<t.start_utc<<" end="<<t.end_utc<<" copies="<<t.link.plan.profile.copies<<" rate="<<t.link.plan.profile.fsk_rate_hz()<<"\n";
  }
 }
}
