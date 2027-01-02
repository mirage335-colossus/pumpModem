// Retrospective measurement only. Takes the output of a frozen projection,
// with the same time and frequency reference across all perturbations.
#define main historical_spectrometry_main
#include "data-snr.cpp"
#undef main

int main(int argc,char**argv) try {
    if(argc!=4) throw runtime_error("shot, projected input and tone table required");
    const string_view tag=argv[1];
    const double opening=tag=="NY35"?1798452609.024:tag=="NM8"?1798496627.712:1798496535.552;
    // Time from first projected sample to the scheduled DATA start after
    // applying the archived UTC corrections (not a newly optimized onset).
    const double start=tag=="NY35"?4.944:tag=="NM8"?5.520:7.840;
    if(tag!="NY35" && tag!="NM8" && tag!="NM35") throw runtime_error("unknown recording");
    constexpr int rate=8000, width=224, stride=256;
    const int first=lround((start+.002)*rate);
    ifstream projected(argv[2],ios::binary), table(argv[3]);
    string line;
    getline(table,line);
    array<complex<float>,width> input;
    vector<complex<double>> window(width);
    Bands total{};
    int count=0;
    while(getline(table,line)) {
        replace(line.begin(),line.end(),',',' ');
        istringstream row(line);
        double utc,hz;
        int index;
        if(!(row>>utc>>index>>hz)) throw runtime_error("malformed tone table");
        if(utc!=opening) continue;
        if(index!=count++ || index>=96) throw runtime_error("tone index");
        projected.seekg((first+stride*index)*sizeof(input[0]));
        if(!projected.read(reinterpret_cast<char*>(input.data()),sizeof(input)))
            throw runtime_error("short recording");
        for(int k=0;k<width;++k) {
            const double w=.5-.5*cos(tau*(k+.5)/width);
            window[k]=complex<double>(input[k])*w*polar(1.,-tau*k*hz/rate);
        }
        const auto values=power(window,rate);
        for(size_t j=0;j<values.size();++j) total[j]+=values[j];
    }
    if(count!=96) throw runtime_error("missing tones");
    cout<<fixed<<setprecision(5)<<"projected "<<tag<<" tones="<<count
        <<" contrast_dB="<<db(band_ratio(total))<<" SNR_100_Hz_dB=";
    if(band_ratio(total)>1) excess(cout,total); else cout<<"NA";
    cout<<" center_sum="<<total[2]<<" flank_sum="<<.5*(total[1]+total[3])<<'\n';
} catch(const exception& e) {cerr<<e.what()<<'\n';return 1;}
