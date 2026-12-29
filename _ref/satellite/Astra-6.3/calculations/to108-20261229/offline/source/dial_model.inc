#include <sstream>
struct Track {
 vector<pair<double,double>>v;
 double prior(double t)const{
  auto it=upper_bound(v.begin(),v.end(),make_pair(t,1e15));
  if(it==v.begin())throw runtime_error("no earlier tuning record");
  return prev(it)->second;
 }
 double factor(double t)const{
  auto j=upper_bound(v.begin(),v.end(),make_pair(t,1e15));
  if(j==v.end()||j==v.begin())throw runtime_error("orbit coverage");
  auto [t0,a]=*prev(j);auto [t1,b]=*j;
  return 1.-lerp(a,b,(t-t0)/(t1-t0))/299792.458;
 }
 void orbit(string site){
  ifstream file(site+".orbit.tsv");string h;getline(file,h);double t,a,e,r,w,f;
  while(file>>t>>a>>e>>r>>w>>f)v.push_back({t,w});
 }
};
struct DialModel {
 Track tx,rx,up,down;
 DialModel(string prefix,double lead){
  auto name=prefix.substr(0,prefix.size()-2);
  up.orbit("CP");down.orbit(name.substr(0,name.find('-')));
  ifstream a("data-live.log"),b(name+".monitor");string line,st,tag,cmd;double t,hz;
  while(getline(a,line)){
   istringstream s(line);if(!(s>>t>>cmd))continue;
   if(cmd=="dial"&&(s>>hz))tx.v.push_back({t-lead,hz});
   if(cmd=="MATRIX"&&(s>>st>>tag>>cmd>>hz)&&st=="PTT")tx.v.push_back({t,hz});
  }
  while(getline(b,line)){
   istringstream s(line);if((s>>t>>st>>tag>>cmd>>hz)&&cmd=="dial")rx.v.push_back({t/1000.+.115,hz});
  }
  if(tx.v.size()<200||rx.v.empty())throw runtime_error("missing dial metadata");
 }
 double residual(int i,double utc,int off,int sense)const{
   double dt=(i+.5)*.032,t=1798517373.44+dt,u=utc+dt;
   return ((145925000.+off)-sense*((tx.prior(t)-1531.25)*up.factor(t)-435280000.))*down.factor(u)-rx.prior(u)-11500.;
 }
};
