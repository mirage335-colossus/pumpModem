// Blind offline pilot acquisition and paired conditional byte receivers.
// No field list, gateway, message or other receiver outputs are input.
#include "matched.hpp"
#include <iomanip>

namespace {
constexpr int low=15960, span12=6240;
struct Pick {
    unsigned value{};
    double merit=-1;
    int key{};
};
using Picks = array<Pick,sn::coordinates>;

struct Peak {
    sn::Hit hit{};
    float competitor=0;
    float ratio() const {return hit.vote/max(1.e-6f,competitor);}
};

Peak acquire(sn::Bank& bank, const Raw& audio) {
    Peak p;
    Ranks scratch{};
    auto scan=[&](Peak& best,span<const float> window,float hz,unsigned stride) {
        Peak trial;
        bank.search_rapid(window,scratch,hz,stride,&trial.hit,&trial.competitor,true);
        if(trial.hit.vote>best.hit.vote)best.hit=trial.hit;
        best.competitor=max(best.competitor,trial.competitor);
    };
    for(float hz:{-18.f,-14.f,-10.f,0.f})scan(p,audio,hz,4);
    Peak fine;
    const auto lo=p.hit.start>6?p.hit.start-6:0;
    auto window=span(audio).subspan(lo,min<size_t>(sn::extent+12,audio.size()-lo));
    for(int i=-6;i<=6;i++)
        scan(fine,window,p.hit.hz+.5f*i,1);
    fine.hit.start+=lo;
    return fine;
}

// Normalize the separation of the top two scores by the spread of all
// 256 choices within the lane. A repeat competes with the existing choice.
void update(Picks& picks, Field f,const Ranks& ranks) {
    const auto plan=sn::field_plan(sn::slot_at(f.key),sn::Profile::rapid);
    for(unsigned j=0;j<4;j++) {
        const auto& r=ranks[j];
        unsigned best=r.best();
        double sum=0,sum2=0,second=0;
        for(unsigned k=0;k<sn::choices;k++) {
            double x=r.hits[k].vote;
            sum+=x;sum2+=x*x;
            if(k!=best)second=max(second,x);
        }
        double sd=sqrt(max(1.e-30,(sum2-sum*sum/sn::choices)/sn::choices));
        const double merit=(r.hits[best].vote-second)/sd;
        auto& pick=picks[plan.positions[j]];
        if(merit>pick.merit)pick={best,merit,f.key};
    }
}

string hexbyte(unsigned x) {
    constexpr char digits[]="0123456789abcdef";
    return string{digits[x/16],digits[x%16]};
}

void report(const string& name,const Picks& picks) {
    vector<unsigned> order;
    for(unsigned i=0;i<picks.size();i++)if(picks[i].merit>=0)order.push_back(i);
    stable_sort(order.begin(),order.end(),[&](auto a,auto b){return picks[a].merit>picks[b].merit;});
    sn::Observations obs;
    string result="-";
    unsigned end=0;
    for(unsigned i:order) {
        obs.at[i]=picks[i].value;
        if(obs.count()<sn::source_count||obs.count()%2)continue;
        if(auto msg=obs.verify()) {
            result="";
            for(auto b:msg->bytes)result+=hexbyte(b);
            end=obs.count();
            break;
        }
    }
    cout<<"summary\t"<<name<<'\t'<<order.size()<<'\t'<<end<<'\t'<<result<<"\t";
    for(unsigned i:order)cout<<i<<'='<<picks[i].value<<',';
    cout<<'\n';
}

struct Capture {
    int key;
    Wave iq;
    Raw cross;
    Peak first;
};
constexpr double radius=60; // 5 ms at 12 kHz
struct Fit {
    double intercept{},slope{},hz{};
    unsigned support{};
    double at(int key) const {return intercept+slope*(key-first_utc);}
};

// Fit at most one linear clock per pass, using only acquired public markers.
// A line needs separated anchors and at least five agreeing active slots.
Fit clock_fit(const vector<Capture>& pass) {
    vector<const Capture*> anchors;
    for(auto& c:pass) {
        auto& p=c.first;
        if(sn::field_plan(sn::slot_at(c.key),sn::Profile::rapid).active&&
           p.hit.vote>=50&&p.ratio()>=1.2)anchors.push_back(&c);
    }
    vector<const Capture*> best;
    for(auto a:anchors)for(auto b:anchors) {
        int dt=b->key-a->key;
        if(dt<32)continue;
        double slope=(double(b->first.hit.start)-a->first.hit.start)/dt;
        if(abs(slope)>24)continue; // 2000 ppm
        vector<const Capture*> support;
        for(auto c:anchors) {
            double y=a->first.hit.start+slope*(c->key-a->key);
            if(abs(y-c->first.hit.start)<=radius)support.push_back(c);
        }
        if(support.size()>best.size())best=move(support);
    }
    if(best.size()<5)return {};
    vector<float> hz;
    double x=0,y=0,xx=0,xy=0;
    for(auto c:best) {
        double t=c->key-first_utc,d=c->first.hit.start;
        x+=t;y+=d;xx+=t*t;xy+=t*d;
        hz.push_back(c->first.hit.hz);
    }
    sort(hz.begin(),hz.end());
    double n=best.size(),slope=(n*xy-x*y)/(n*xx-x*x);
    if(abs(slope)>24)return {};
    return {(y-slope*x)/n,slope,hz[hz.size()/2],unsigned(n)};
}

Peak refine(sn::Bank& bank,const Capture& c,const Fit& fit) {
    const auto center=lround(fit.at(c.key));
    const int lo=max(0L,center-long(radius)),hi=min(long(span12),center+long(radius));
    if(lo>hi)return {};
    auto window=span(c.cross).subspan(lo,hi-lo+sn::extent);
    Peak peak;
    Ranks scratch{};
    for(int i=-4;i<=4;i++) {
        Peak trial;
        bank.search_rapid(window,scratch,float(fit.hz+.5*i),1,&trial.hit,&trial.competitor,true);
        if(trial.hit.vote>peak.hit.vote)peak.hit=trial.hit;
        peak.competitor=max(peak.competitor,trial.competitor);
    }
    peak.hit.start+=lo;
    return peak;
}

void run(const Raw& input,int shift,bool include_fit) {
    vector<Capture> pass;
    for(int key=first_utc;key<first_utc+384;key+=4) {
        auto iq=baseband(input,(key-first_utc)*48000+4*(low-pad)+shift,13070,
                         span12+sn::extent+2*pad);
        auto cross=reference_audio(iq);
        sn::Bank bank(sn::slot_at(key).pilot);
        auto peak=acquire(bank,cross);
        pass.push_back({key,move(iq),move(cross),peak});
    }
    auto evaluate=[&](bool use_fit) {
        Fit fit=use_fit?clock_fit(pass):Fit{};
        if(use_fit)cout<<"fit\t"<<fit.support<<'\t'<<fit.intercept<<'\t'<<fit.slope<<'\t'<<fit.hz<<'\n';
        array<Picks,3> picks{};
        for(auto& c:pass) {
            const auto slot=sn::slot_at(c.key);
            const bool active=sn::field_plan(slot,sn::Profile::rapid).active;
            sn::Bank bank(slot.pilot);
            auto p=use_fit?(fit.support?refine(bank,c,fit):Peak{}):c.first;
            Field f{c.key,(low+p.hit.start)/12000.,p.hit.hz};
            cout<<"pilot\t"<<c.key<<'\t'<<active<<'\t'<<f.delay<<'\t'<<f.hz<<'\t'
                <<p.hit.vote<<'\t'<<p.ratio()<<'\n';
            if(!active||p.ratio()<1.2||p.hit.vote<(use_fit?32:50))continue;
            auto start=c.iq.begin()+pad+p.hit.start;
            Wave x(start,start+sn::extent+1);
            Ranks linear{};
            bank.search_rapid(span(c.cross).subspan(p.hit.start,sn::extent),linear,f.hz,1);
            update(picks[0],f,discriminator(x,f));
            update(picks[1],f,linear);
            update(picks[2],f,direct(x,f,1500));
        }
        report("centered",picks[0]);
        report("reference",picks[1]);
        report("matched",picks[2]);
    };
    evaluate(false);
    if(include_fit)evaluate(true);
}
}

int main(int argc,char** argv) try {
    if(argc!=5&&(argc!=6||string(argv[5])!="fit"))
        throw runtime_error("usage: matched_blind IF.f32le SEED ADDED_DB SHIFT_MS [fit]");
    int seed=stoi(argv[2]),db=stoi(argv[3]),shift=stoi(argv[4]);
    if(db< -12||db>30||(shift!=0&&shift!=1100))throw runtime_error("invalid case");
    Raw raw(samples);
    ifstream in(argv[1],ios::binary);
    if(!in.read(reinterpret_cast<char*>(raw.data()),samples*4)||in.peek()!=EOF)
        throw runtime_error("wrong IF size");
    double p=0;
    for(float v:raw)p+=double(v)*v;
    mt19937 rng(seed);
    normal_distribution<float> normal(0,1);
    float scale=float(sqrt(p/samples)*pow(10.,db/20.));
    if(seed)for(float& v:raw)v+=scale*normal(rng);
    cout<<setprecision(10);
    run(raw,shift*48,argc==6);
} catch(const exception& e) {
    cerr<<e.what()<<'\n';return 1;
}
