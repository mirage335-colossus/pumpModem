// Follow the selected survey peak in the recorded audio around each revisit.
// Only the clock and dial reconstruction come from the prior offline analysis.
#define main prior_project_main
#include "project.cpp"
#undef main
extern "C" {
void *fftwf_plan_dft_r2c_1d(int, float *, float (*)[2], unsigned);
void fftwf_execute(void *);
void fftwf_destroy_plan(void *);
}
int main(int argc,char **argv) try {
    if (argc != 3 && argc != 4) throw std::runtime_error("slot CAPTURE_DIR SITE [ALPHA_HZ]");
    const int alpha=argc==4?std::stoi(argv[3]):581160850;
    if (alpha!=581160850 && alpha!=581288575 && alpha!=581289000)
        throw std::runtime_error("unknown study case");
    const int first_slot=alpha==581160850?3:10;
    const double downlink=alpha-(first_slot==3?435235000.:435355000.);
    auto capture = load_capture(argv[1],argv[2]);
    constexpr int n = 6000, rate = 48000, step = rate/n;
    std::vector<float> x(n), window(n);
    for (int i=0; i<n; ++i) window[i]=.5-.5*std::cos(2*pi*i/n);
    std::vector<std::array<float,2>> fft(n/2+1);
    auto plan=fftwf_plan_dft_r2c_1d(n,x.data(),reinterpret_cast<float (*)[2]>(fft.data()),64);
    if (!plan) throw std::runtime_error("FFT plan");
    std::cout<<"slot\trelative_mid_s\tdial_hz\tpredicted_rf_hz\tpeak_rf_hz\tpeak_audio_hz\tpeak_to_median_db\tstrongest_local_rf_hz\tstrongest_local_db\n";
    for (int slot=first_slot; slot<55; slot+=11) {
        const double start=1798565843.44+1.15*slot;
        for (int frame=-32; frame<36; ++frame) {
            const double dt=(frame+.5)*n/rate, t=start+dt;
            long first=std::lround((t-capture.epoch)*rate)-n/2;
            if (first<0 || first+n>long(capture.audio.size())) throw std::runtime_error("coverage");
            for (int i=0; i<n; ++i) x[i]=capture.audio.at(first+i)*window[i];
            fftwf_execute(plan);
            auto cmd=std::upper_bound(capture.commands.begin(),capture.commands.end(),std::make_pair(t,1.e12));
            if (cmd==capture.commands.begin()) throw std::runtime_error("no dial");
            double dial=std::prev(cmd)->second, pos=t-capture.orbit_epoch;
            auto i=std::size_t(std::floor(pos));
            double rf=downlink*(1.-std::lerp(capture.range_rates.at(i),capture.range_rates.at(i+1),pos-i)/299792.458);
            int center=std::lround((rf-dial)/step), peak=center, strongest=center;
            auto power=[&](int k){auto v=fft.at(k); return std::max(1.f,v[0]*v[0]+v[1]*v[1]);};
            std::vector<float> ref;
            for (int k=center-75;k<=center+75;++k) {
                if (std::abs(k-center)>6) ref.push_back(power(k));
                if (std::abs(k-center)<=3 && power(k)>power(peak)) peak=k;
                if (power(k)>power(strongest)) strongest=k;
            }
            std::nth_element(ref.begin(),ref.begin()+ref.size()/2,ref.end());
            auto db=[&](int k){return 10*std::log10(power(k)/ref[ref.size()/2]);};
            std::cout<<slot<<'\t'<<dt<<'\t'<<dial<<'\t'<<rf<<'\t'<<dial+peak*step<<'\t'<<peak*step
                     <<'\t'<<db(peak)<<'\t'<<dial+strongest*step<<'\t'<<db(strongest)<<'\n';
        }
    }
    fftwf_destroy_plan(plan);
    return 0;
} catch (std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
