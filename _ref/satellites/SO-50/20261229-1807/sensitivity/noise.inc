// Offline measurement only. Insert after the canonical replay's IF conversion.
{
    require(std::getenv("SO50_DB") && std::getenv("SO50_SEED"), "set SO50_DB and SO50_SEED");
    const double rise = std::stod(std::getenv("SO50_DB"));
    const auto seed = std::stoul(std::getenv("SO50_SEED"));
    const double carrier = 12000. + nominal(target) - held_dial(std::llround((target - source)*pcm_rate)) - 3187.5;
    constexpr int n=1536;
    std::vector<std::complex<float>> buf(n);
    auto raw=reinterpret_cast<FftPair*>(buf.data());
    auto fft=fftwf_plan_dft_1d(n, raw, raw, -1, 64);
    require(fft, "PSD plan");
    double en=0;
    std::vector<float> win(n);
    for(int i=0;i<n;++i) {
        win[i]=.5-.5*std::cos(2*pi*i/n);
        en+=win[i]*win[i];
    }
    auto estimate=[&](double from, double to) {
        std::vector<float> power;
        auto last=std::llround((target+to-source)*pcm_rate);
        for(auto pos=std::llround((target+from-source)*pcm_rate);pos+n<=last;pos+=n) {
            require(pos>=0 && pos+n<=std::int64_t(replay_pcm.size()), "PSD bounds");
            for(int i=0;i<n;++i) buf[i]=win[i]*replay_pcm[pos+i];
            fftwf_execute(fft);
            for(int k=1;k<n/2;++k) {
                double f=double(k)*pcm_rate/n;
                if(f-carrier>=380. && f-carrier<=1360.) power.push_back(std::norm(buf[k]));
            }
        }
        require(!power.empty(), "PSD sample count");
        auto mid=power.begin()+power.size()/2;
        std::nth_element(power.begin(),mid,power.end());
        return *mid/(en*std::log(2.));
    };
    const double pre=estimate(-12.,-2.), during=estimate(0.,20.48), post=estimate(24.,34.);
    fftwf_destroy_plan(fft);
    auto db=[](double v){return 10*std::log10(v*2/pcm_rate);};
    const double variance=std::min({pre,during,post});
    const double sigma=std::sqrt(variance*(std::pow(10.,rise/10.)-1.));
    std::mt19937_64 generator(seed);
    std::normal_distribution<float> gaussian;
    float peak=0;
    for(auto& s:replay_pcm) {
        s=float((s+sigma*gaussian(generator))/8.);
        peak=std::max(peak,std::abs(s));
    }
    std::cout<<"noise: carrier="<<carrier<<" floor before/during/after="<<db(pre)<<"/"<<db(during)<<"/"<<db(post)
             <<" dB/Hz rise="<<rise<<" seed="<<seed<<" sigma="<<sigma<<" peak="<<peak<<std::endl;
    require(peak<=1.,"overrange");
}
