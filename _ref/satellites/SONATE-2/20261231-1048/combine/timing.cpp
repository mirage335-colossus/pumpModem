#include "local.hpp"
using namespace std;
// Fixed public geometry and measured site timing only. No payload inputs.
int main()try{
    const auto prior=local_strong();
    ofstream f("timing.tsv");
    f<<"time\tsite\tslot\tpos\tvalue\tvote\tratio\tdelay_s\tlevel\tsingle_delivery\n"<<setprecision(12);
    for(auto [site,delay]:{pair{"FW2",1.423},pair{"NTX3",1.369417}}){
        vector<float> samples(sn::sample_rate*384);
        ifstream in(string(site)+"-SNif-1.f32",ios::binary);
        if(!in.read((char*)samples.data(),samples.size()*sizeof(float))||in.peek()!=EOF)throw runtime_error("bad PCM");
        for(bool control:{false,true}){
            sn::Evidence e=prior;
            unsigned strong=0,weak=0,passed=0;
            for(unsigned i=0;i<sn::slots;++i){
                const auto k=key(i);
                const auto begin=llround(sn::sample_rate*(i*4.+delay-.034+(control?1.10:0)));
                const auto n=sn::extent+llround(.068*sn::sample_rate);
                if(begin<0||begin+n>long(samples.size()))throw runtime_error("missing audio");
                sn::Bank bank(k.pilot);sn::Ranked scores;
                bank.search(span<const float>(samples).subspan(begin,n),scores,-14.f,1);
                unsigned v=scores.best();auto h=scores.hits[v];
                sn::Decision d{k.pilot,v,h.vote,scores.ratio(),(begin+h.start)/double(sn::sample_rate)-i*4.,h.hz};
                e.add(k.position,d);strong+=d.strong();weak+=d.weak();
                bool got=false;
                if(!prior.decisions[k.position].strong()&&d.weak()){
                    sn::PageReceiver rx({},"0",prior.accepted());
                    auto r=rx.observe(k.utc,d);
                    if(r.message){got=true;passed++;report_message(r);}
                }
                f<<(control?"shifted":"scheduled")<<'\t'<<site<<'\t'<<i+1<<'\t'<<k.position<<'\t'<<d.value<<'\t'<<d.vote<<'\t'<<d.ratio<<'\t'<<d.delay<<'\t'<<(d.strong()?"strong":d.weak()?"weak":"below")<<'\t'<<got<<'\n';
            }
            cout<<site<<" shifted="<<control<<" strong="<<strong<<" eligible="<<weak<<" with_local="<<e.strong()<<" strict="<<bool(e.decode({},"0",false))<<" ranked="<<bool(e.decode({},"0",true))<<" isolated="<<passed<<endl;
        }
    }
}catch(const exception& e){cerr<<e.what()<<endl; return 1;}
