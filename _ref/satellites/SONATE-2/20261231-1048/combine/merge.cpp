#include "local.hpp"
#include <set>
#include <map>
using namespace std;

using Row=array<Train,7>;
using D=sn::Decision;
const array<string,7> label{"IC7100","FW_IF_FM","NTX_IF_FM","FW_NFM","NTX_NFM","FW_IF_USB","NTX_IF_USB"};
const array<string,6> names{"FW2-SNif-1","NTX3-SNif-1","FW2-SNfm-1","NTX3-SNfm-1","FW2-SNif-1","NTX3-SNif-1"};
Row read_rows(bool control) {
    Row all{}; all[0]=local_train();
    for(unsigned f=1;f<=6;++f){
        string filename=string(f>4?"../ifgui/":"../replay/")+names[f-1]+(control?".control":"")+".log";
        ifstream is(filename); string line; unsigned i=0;
        while(getline(is,line)){
            if(!line.starts_with("slot_utc="))continue;
            map<string,string> fields;
            istringstream ss(line);string kv;
            while(ss>>kv){auto j=kv.find('='); fields[kv.substr(0,j)]=kv.substr(j+1);}
            if(i>=sn::slots||key(i).utc!=stod(fields.at("slot_utc"))||key(i).position!=stoul(fields.at("position")))throw runtime_error("invalid key in "+filename);
            auto& d=all[f][i];d.slot=key(i).pilot; d.value=stoul(fields.at("value"));
            d.vote=stod(fields.at("vote"));d.ratio=stod(fields.at("ratio"));d.hz=stod(fields.at("tone_hz"));d.delay=stod(fields.at("delay_s"));
            if(d.strong()!=bool(stoi(fields.at("field_strong"))))throw runtime_error("classifier mismatch");
            ++i;
        }
        if(i!=sn::slots)throw runtime_error("bad row count in "+filename);
    }
    return all;
}
struct Join{
    sn::Evidence e;
    array<int,sn::slots> owner{};
    Join(){owner.fill(-1);}
    void add(int src,unsigned i,const D& d){
        const auto p=key(i).position;
        const auto old=e.decisions[p];
        e.add(p,d);
        const auto& best=e.decisions[p];
        if(best.weak()&&(!old.weak()||best.strong()!=old.strong()||best.merit()!=old.merit()))owner[i]=src;
    }
};
Join combine(const Row& all,unsigned mask){
    Join join;
    for(unsigned i=0;i<sn::slots;++i)
        for(unsigned j=0;j<label.size();++j) if((mask&(1u<<j))&&all[j][i].weak())join.add(j,i,all[j][i]);
    return join;
}
unsigned stream(const sn::Evidence& e,bool strong_only){
    sn::PageReceiver rx({},"0");
    unsigned deliveries=0;
    for(unsigned i=0;i<sn::slots;++i){
        auto k=key(i);auto d=e.decisions[k.position];
        if(strong_only?!d.strong():!d.weak())continue;
        auto r=rx.observe(k.utc,d);
        if(r.message){report_message(r);++deliveries;}
    }
    if(auto r=rx.finish_pass();r&&r->message){report_message(*r);++deliveries;}
    return deliveries;
}
int main()try{
    ofstream stats("sets.tsv"),single("individual.tsv");
    stats<<"time\tset\tstrong_positions\teligible_positions\tstrict_page\tranked_page\tstrong_stream_deliveries\tall_stream_deliveries\n";
    single<<"time\tlevel\tpath\tslot\tkey_utc\tposition\tvalue\tvote\tratio\tdelay\thz\tunique_candidate\tverified\n"<<setprecision(13);
    const auto base=local_strong();
    for(bool shifted:{false,true}){
        string tag=shifted?"shifted":"scheduled";
        auto all=read_rows(shifted);
        auto merged=combine(all,127);
        ofstream candidates(tag+"-candidates.tsv"),summary(tag+"-slots.tsv");
        candidates<<setprecision(13)<<"slot\tkey_utc\tposition\tpilot\tsource\tvalue\tvote\tratio\tmerit\tdelay_s\ttone_hz\tclassification\tselected\n";
        summary<<"slot\tUTC\tposition\tpilot";
        for(auto& n:label)summary<<'\t'<<n;
        summary<<"\tunique_strong_values\tstrong_winner\twinner_source\n";
        unsigned nstrong=0,multiple=0,conflicts=0,extra=0,extra_double=0,same=0;
        for(unsigned i=0;i<sn::slots;++i) {
            auto k=key(i);set<unsigned> values;unsigned count=0;
            auto time=static_cast<long long>(k.utc)%86400;
            summary<<i+1<<'\t'<<setfill('0')<<setw(2)<<time/3600<<':'<<setw(2)<<time/60%60<<':'<<setw(2)<<time%60<<'\t'<<k.position<<'\t'<<k.pilot;
            for(unsigned j=0;j<label.size();++j){
                auto d=all[j][i];
                summary<<'\t';
                if(!j&&i>=93)continue;
                candidates<<i+1<<'\t'<<long(k.utc)<<'\t'<<k.position<<'\t'<<k.pilot<<'\t'<<label[j]<<'\t'<<d.value<<'\t'<<d.vote<<'\t'<<d.ratio<<'\t'<<d.merit()<<'\t'<<d.delay<<'\t'<<d.hz<<'\t'<<(d.strong()?"strong":d.weak()?"weak":"below")<<'\t'<<(merged.owner[i]==int(j))<<'\n';
                if(d.strong()){summary<<d.value;++nstrong;++count;values.insert(d.value);}
            }
            multiple+=count>1; conflicts+=values.size()>1;
            same+=count>1&&values.size()==1;
            extra+=count&&!all[0][i].strong();extra_double+=count>1&&!all[0][i].strong();
            auto& best=merged.e.decisions[k.position];
            summary<<'\t'<<values.size()<<'\t';
            if(best.strong())summary<<best.value<<'\t'<<label[merged.owner[i]];else summary<<'\t';
            summary<<'\n';
        }
        cout<<tag<<" strong_rows="<<nstrong<<" unique="<<merged.e.strong()<<" extra="<<extra<<" extra_multi_source="<<extra_double<<" multi_source="<<multiple<<" disagree="<<conflicts<<" fully_agree="<<same<<endl;
        for(auto [name,mask]:map<string,unsigned>{{"local",1},{"local_IF_FM",7},{"local_IF_USB",97},{"local_NFM",25},{"local_FW_NFM",9},{"local_NTX_NFM",17},{"web_IF_FM",6},{"web_IF_USB",96},{"web_NFM",24},{"web_all",126},{"all",127}}){
            auto e=combine(all,mask).e;
            auto n=count_if(e.decisions.begin(),e.decisions.end(),[](auto& d){return d.weak();});
            auto strict=e.decode({},"0",false),ranked=e.decode({},"0",true);
            auto s=stream(e,true),r=stream(e,false);
            stats<<tag<<'\t'<<name<<'\t'<<e.strong()<<'\t'<<n<<'\t'<<bool(strict)<<'\t'<<bool(ranked)<<'\t'<<s<<'\t'<<r<<endl;
        }
        set<pair<unsigned,unsigned>> seen;
        for(bool strong:{true,false}){
            unsigned n=0,ok=0;
            for(unsigned i=0;i<sn::slots;++i){
                auto k=key(i);
                if(base.decisions[k.position].strong())continue;
                for(unsigned j=shifted?1:0;j<label.size();++j){
                    auto d=all[j][i];
                    if(d.strong()!=strong||!d.weak())continue;
                    bool first=seen.emplace(k.position,d.value).second;
                    bool verified=false;
                    if(first){
                        ++n;
                        sn::PageReceiver rx({},"0",base.accepted());
                        auto r=rx.observe(k.utc,d);
                        if(r.message){verified=true; ++ok; cout<<tag<<" slot="<<i+1<<" value="<<d.value<<" src="<<label[j]<<" strong="<<strong<<' '; report_message(r);}
                    }
                    single<<tag<<'\t'<<(strong?"strong":"weak")<<'\t'<<label[j]<<'\t'<<i+1<<'\t'<<long(k.utc)<<'\t'<<k.position<<'\t'<<d.value<<'\t'<<d.vote<<'\t'<<d.ratio<<'\t'<<d.delay<<'\t'<<d.hz<<'\t'<<first<<'\t'<<verified<<'\n';
                }
            }
            cout<<tag<<" single="<<(strong?"strong":"weak")<<" distinct="<<n<<" verified="<<ok<<endl;
        }
    }
}catch(const exception& e){cerr<<e.what()<<endl;return 1;}
