#include "local.hpp"
#include <optional>
using namespace std;
int main()try{
    auto base=local_strong();auto t=local_train();
    optional<datapump::Bytes> verified_word;
    // Repeat each saved local weak alternative in chronological order, with
    // the 53 strong local decisions and no synthesized prior or outside inputs.
    int checks=0,successes=0;
    for(unsigned i=0;i<t.size();i++){
        if(!t[i].weak()||t[i].strong())continue;
        ++checks;
        sn::PageReceiver rx({},"0");sn::Evidence e;
        for(unsigned j=0;j<t.size();j++){
            if(!t[j].strong()&&j!=i)continue;
            const auto k=key(j);
            e.add(k.position,t[j]);
            const auto r=rx.observe(k.utc,t[j]);
            if(r.message){
                report_message(r);++successes;
                auto page=e.decode({},"0",true);
                if(!page) throw runtime_error("Failed to reproduce ranked result");
                auto word=sn::encode(page->record,page_coded_bytes-page->erased.size());
                if(verified_word&&*verified_word!=word)throw runtime_error("Inconsistent results");
                verified_word=word;
                cout<<"additional_slot="<<i+1<<" through_slot="<<j+1<<'\n';
            }
        }
        if(rx.finish_pass())throw runtime_error("unexpected PCM result");
    }
    cout<<"local_chronological_trials="<<checks<<" verified="<<successes<<endl;
    if(!verified_word)throw runtime_error("no accepted word");
    ifstream f("timing.tsv");string line;getline(f,line);
    ofstream out("timing-review.tsv");out<<"time\tsite\tslot\tposition\tlevel\tvote\tmatch_after_verification\n";
    while(getline(f,line)){
        istringstream row(line);string tag,site,level;unsigned slot,pos,value,flag;double vote,ratio,delay;
        if(!(row>>tag>>site>>slot>>pos>>value>>vote>>ratio>>delay>>level>>flag))throw runtime_error("bad timing results");
        if(key(slot-1).position!=pos)throw runtime_error("invalid public calendar");
        out<<tag<<'\t'<<site<<'\t'<<slot<<'\t'<<pos<<'\t'<<level<<'\t'<<vote<<'\t'<<(verified_word->at(pos)==value)<<'\n';
    }
}catch(const exception& e){cerr<<e.what()<<endl;return 1;}
