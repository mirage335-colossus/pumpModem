// Conditional byte diagnostic for the 2027-01-01 Alamogordo recording only.
// Alignment comes from the successful FM receiver. No acquisition or page claims.
#include "matched.hpp"
namespace {
vector<Field> fields(const string& file, bool develop) {
    ifstream in(file);
    string line;
    int count=0;
    vector<Field> result;
    while(getline(in,line)) {
        if(!line.starts_with("slot_utc="))continue;
        istringstream row(line);
        map<string,string> data;
        for(string item;row>>item;) {
            auto eq=item.find('=');
            data.emplace(item.substr(0,eq),item.substr(eq+1));
        }
        if(data.at("field_strong")!="1")continue;
        if((++count%2==1)!=develop)continue;
        Field f{stoi(data.at("slot_utc")),stod(data.at("delay_s")),stof(data.at("tone_hz"))};
        if(f.key<first_utc || f.key>first_utc+380 || f.delay<1.3 || f.delay>1.9 ||
           !sn::field_plan(sn::slot_at(f.key),sn::Profile::rapid).active)
            throw runtime_error("bad reference field");
        result.push_back(f);
    }
    if(count!=27)throw runtime_error("wrong stream or field count");
    return result;
}

struct Test {
    int key,seed,noise,dev;
    string method;
    Ranks result;
};

void score(const vector<Test>& tests,const string& path) {
    ifstream file(path);
    string line;
    getline(file,line);
    array<unsigned,150> truth{};
    for(int p=0;p<150;p++) {
        if(!getline(file,line))throw runtime_error("short reference");
        istringstream row(line);
        int i;
        string skipped;
        row>>i;
        for(int j=0;j<5;j++)row>>skipped;
        if(!(row>>truth[p]) || p!=i || truth[p]>=256)throw runtime_error("bad reference");
    }
    cout<<"key\tseed\tadded_dB\tmethod\tdeviation_Hz\tcorrect\trank0\trank1\trank2\trank3\n";
    for(auto& test:tests) {
        auto plan=sn::field_plan(sn::slot_at(test.key),sn::Profile::rapid);
        array<int,4> ranks{};
        int correct=0;
        for(int j=0;j<4;j++) {
            unsigned target=truth[plan.positions[j]];
            const auto& r=test.result[j];
            const auto v=r.hits[target].vote;
            if(!(v>0))throw runtime_error("zero energy");
            for(int k=0;k<256;k++)
                ranks[j]+=(r.hits[k].vote>v || (r.hits[k].vote==v && k<int(target)));
            correct+=(r.best()==target);
        }
        cout<<test.key<<'\t'<<test.seed<<'\t';
        if(test.noise==-99)cout<<"clean";else cout<<test.noise;
        cout<<'\t'<<test.method<<'\t'<<test.dev<<'\t'<<correct;
        for(int r:ranks)cout<<'\t'<<r+1;
        cout<<'\n';
    }
}
}

int main(int argc,char** argv) try {
    if(argc!=5)throw runtime_error("usage: matched IF.f32le NM-stream.txt positions.tsv develop|DEVIATION_HZ");
    bool develop=string(argv[4])=="develop";
    auto subset=fields(argv[2],develop);
    vector<int> deviations=develop?vector<int>{500,1000,1500,2000,2500,3000}:vector<int>{stoi(argv[4])};
    Raw raw(samples),noise(samples),input(samples);
    ifstream in(argv[1],ios::binary);
    if(!in.read(reinterpret_cast<char*>(raw.data()),samples*4)||in.peek()!=EOF)
        throw runtime_error("wrong IF size");
    double p=0;
    for(float v:raw)p+=double(v)*v;
    const double rms=sqrt(p/samples);
    cerr<<"raw_rms="<<rms<<" fields="<<subset.size()<<'\n';
    vector<Test> tests;
    auto run=[&](int seed,int db,int shift) {
        float scale=db==-99?0.f:float(rms*pow(10.,db/20.));
        for(int i=0;i<samples;i++)input[i]=raw[i]+noise[i]*scale;
        for(auto f:subset) {
            int at=(f.key-first_utc)*48000+4*lround(f.delay*12000)+shift;
            auto nominal=baseband(input,at,12000);
            auto centered=baseband(input,at,13070);
            string suffix=shift?"-late":"";
            tests.push_back({f.key,seed,db,0,"nominal"+suffix,discriminator(nominal,f)});
            tests.push_back({f.key,seed,db,0,"centered"+suffix,discriminator(centered,f)});
            const auto both=baseband(input,at-4*pad,13070,sn::extent+2*pad);
            auto project=[&](const string& name,const Wave& signal) {
                auto reference=reference_audio(both,signal);
                Ranks ref{};
                sn::Bank(sn::slot_at(f.key).pilot).search_rapid(reference,ref,f.hz,1);
                tests.push_back({f.key,seed,db,0,name+suffix,ref});
            };
            project("reference",both);
            if(!develop) {
                // Retain the same full-band reference for every projection.
                project("upper",baseband(input,at-4*pad,13070,sn::extent+2*pad,1300,1700));
                project("lower",baseband(input,at-4*pad,13070,sn::extent+2*pad,-1300,1700));
            }
            for(auto d:deviations)
                tests.push_back({f.key,seed,db,d,"matched"+suffix,direct(centered,f,d)});
        }
    };
    run(0,-99,0);
    if(!develop)run(0,-99,52800);
    for(int seed=develop?7100:7101;seed<=(develop?7100:7106);seed++) {
        mt19937 rng(seed);
        normal_distribution<float> normal(0,1);
        for(float& x:noise)x=normal(rng);
        for(int db:{-12,-6,0,6,12,18})if(!develop||db==0||db==6||db==12)run(seed,db,0);
    }
    score(tests,argv[3]);
} catch(const exception& e) {
    cerr<<e.what()<<'\n';return 1;
}
