#include "paired-base.inc"
int main(int argc,char**argv) try {
    if(argc!=3) throw std::runtime_error("usage: paired-145890 CAPTURE_DIR OUTDIR");
    namespace fs=std::filesystem;
    const std::string dir=argv[1],out=argv[2];
    fs::create_directories(out);
    auto fw=load_capture(dir,"FW-bottom"), nm=load_capture(dir,"NM-beacon");
    auto a=scan(fw,145890000.,1000.), b=scan(nm,145890000.,1000.);
    write_peaks(out+"/FW-bottom-145890-peaks.tsv",a);
    write_peaks(out+"/NM-beacon-145890-peaks.tsv",b);
    auto p=pair_sites(a,b);
    write_pairs(out+"/coincidence.tsv",p);
    write_bursts(out+"/bursts.tsv",bursts(p));
    std::cerr<<"145.890 paired windows FW="<<a.size()<<" NM="<<b.size()<<" pairs="<<p.size()<<"\n";
    return 0;
} catch(const std::exception&e) {std::cerr<<e.what()<<"\n";return 1;}
