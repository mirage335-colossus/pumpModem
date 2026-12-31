// Post-verification review only. No reference codeword enters the acquisition,
// combination or trials. Re-encode a verified page exactly as PageReceiver's
// review does, then count matches without publishing any missing bytes.
#include "local.hpp"
#include <map>
#include <tuple>
#include <optional>
#include <set>
using namespace std;
int main()try {
    auto base=local_strong();
    optional<datapump::Bytes> code;
    ifstream in("individual.tsv");
    string line;getline(in,line);
    unsigned recovered=0;
    while(getline(in,line)){
        istringstream fields(line);
        string time,level,path;unsigned slot,pos;long utc;sn::Decision d;int first,verified;
        if(!(fields>>time>>level>>path>>slot>>utc>>pos>>d.value>>d.vote>>d.ratio>>d.delay>>d.hz>>first>>verified))throw runtime_error("broken individual row");
        if(!verified||time!="scheduled")continue;
        auto public_slot=key(slot-1);d.slot=public_slot.pilot;
        if(public_slot.position!=pos||public_slot.utc!=utc||base.decisions[pos].strong()||!d.weak())throw runtime_error("invalid selection");
        auto e=base;e.add(pos,d);
        auto page=e.decode({},"0",true);
        if(!page)throw runtime_error("failed to reproduce");
        const auto req=page_coded_bytes-page->erased.size();
        auto word=sn::encode(page->record,req);
        if(code&&*code!=word)throw runtime_error("inconsistent verified pages");
        code=word;
        unsigned local_ok=0;
        for(unsigned i=0;i<sn::coordinates;i++)if(base.decisions[i].strong()&&base.decisions[i].value==word[i])++local_ok;
        cout<<"source="<<path<<" slot="<<slot<<" verified_utc="<<page->message.utc<<" required="<<req<<" local_correct="<<local_ok<<" additional_match="<<(word[pos]==d.value)<<" unsigned="<<!page->message.authenticated<<'\n';
        if(local_ok!=base.strong()||word[pos]!=d.value)throw runtime_error("unexpected mismatch");
        ++recovered;
    }
    if(!code)throw runtime_error("no verified page to review");
    cout<<"identical_verified_codewords="<<recovered<<'\n';
    ofstream report("review.tsv"),scores("review-by-path.tsv");
    report<<"time\tslot\tposition\tpath\tlevel\tchosen_by_merge\twithin_local_strong_set\tmatch_after_verification\n";
    scores<<"time\tpath\tlevel\trows\tagreements\toutside_local\toutside_agreements\n";
    for(string tag:{"scheduled","shifted"}){
        ifstream f(tag+"-candidates.tsv");getline(f,line);
        map<pair<string,string>,array<unsigned,4>> counts;
        set<unsigned> strong_agree,strong_wrong,unique_strong;
        while(getline(f,line)){
            istringstream fields(line);unsigned slot,pos,pilot,value;long utc;
            string path,level;double vote,ratio,merit,delay,hz;int selected;
            if(!(fields>>slot>>utc>>pos>>pilot>>path>>value>>vote>>ratio>>merit>>delay>>hz>>level>>selected))throw runtime_error("invalid candidate");
            if(tag=="shifted"&&path=="IC7100")continue;
            bool correct=code->at(pos)==value,known=base.decisions[pos].strong();
            report<<tag<<'\t'<<slot<<'\t'<<pos<<'\t'<<path<<'\t'<<level<<'\t'<<selected<<'\t'<<known<<'\t'<<correct<<'\n';
            auto& summary=counts[{path,level}];summary[0]++;summary[1]+=correct;summary[2]+=!known;summary[3]+=!known&&correct;
            if(level=="strong"){(correct?strong_agree:strong_wrong).insert(pos);unique_strong.insert(pos);}
        }
        cout<<tag<<" strong_positions="<<unique_strong.size()<<" with_match="<<strong_agree.size()<<" with_disagreement="<<strong_wrong.size()<<'\n';
        for(auto& [k,c]:counts) scores<<tag<<'\t'<<k.first<<'\t'<<k.second<<'\t'<<c[0]<<'\t'<<c[1]<<'\t'<<c[2]<<'\t'<<c[3]<<'\n';
    }
}catch(const exception& ex){cerr<<ex.what()<<endl;return 1;}
