// Appended to the native SO-50 test's unmodified archive readers and Hilbert transform.
#include <bit>
int main(int argc,char** argv) try {
    static_assert(std::endian::native == std::endian::little && sizeof(float)==4);
    require(argc==7,"usage: emit stem orbit.tsv ordinal seconds raw|0 destination");
    const auto clip=read_clip(argv[1]);
    const auto orbit=read_orbit(argv[2]);
    const double target=std::stoull(argv[3])*2.048;
    const std::size_t frames=std::stoul(argv[4])*pcm_rate;
    const auto start=std::llround((target-24.-clip.origin)*pcm_rate);
    require(start>=0 && start+frames<=clip.pcm.size(),"insufficient source coverage");
    const auto first=std::size_t(start);
    const double source=clip.origin+double(first)/pcm_rate;
    const bool tracked=std::string(argv[5])=="0";
    require(tracked || std::string(argv[5])=="raw","unknown projection");
    const std::filesystem::path output=argv[6];
    const auto modes=satellite::catalog();
    const auto mode=std::ranges::find(modes,27607,&satellite::Mode::norad);
    require(mode!=modes.end(),"missing SO-50");
    const auto plan=matrix_if_plan(*mode,0,0,false);
    const auto predicted=[&](double t){return interpolate(orbit,t);};
    const auto tune=[&](double t){return plan.tune(predicted(t)+fm::sideband_center_hz,{},{},{});};
    require(plan.shift_hz==-1000 && fm::sideband_center_hz==900,"SO-50 plan changed");
    std::vector<std::complex<float>> signal;
    if(tracked) {
        signal.resize(frames);
        for(std::size_t i=0;i<frames;++i)signal[i]={clip.pcm[first+i]/32768.f,0};
        analytic(signal);
    }
    std::vector<float> pcm(frames);
    std::ofstream audio(output / "capture.f32le", std::ios::binary);
    std::ofstream map(output / "capture.tsv");
    map << "seq\tfirst_frame\tutc\tseconds_per_frame\tutc_source\tuncertainty_seconds"
        "\tdiscontinuity\tended\tsample_offset\tsamples\ttuning_generation\toffset_hz\trate_hz_s"
        "\tuntil_utc\tcapture_correction_ms\tsatellite_if\tif_lsb\tif_low_hz\tif_high_hz"
        "\tif_prior_hz\tif_half_span_hz\tif_intermittent\tpass_end_utc"
        "\ttiming_revision\tclock_discontinuity\tingress_adjustment_seconds\tapplied_audio_center_hz\n";
    map << std::setprecision(17);
    std::uint64_t sequence = 0;
    double minimum=1e99,maximum=-1e99,dial_min=1e99,dial_max=-1e99;
    auto block=[&](std::size_t offset,std::size_t count,double dial) {
        const double utc=source+double(offset)/pcm_rate;
        const double center=tune(utc).model_hz-dial+(tracked?12000.:0.);
        const double slope=(predicted(utc+.05)-predicted(utc))/.05;
        minimum=std::min(minimum,center); maximum=std::max(maximum,center);
        dial_min=std::min(dial_min,dial);dial_max=std::max(dial_max,dial);
        map<<sequence++<<'\t'<<first+offset<<'\t'<<utc<<'\t'<<1./pcm_rate
           <<"\t2\t0.2\t0\t0\t"<<offset<<'\t'<<count<<"\t1\t"<<center-12000.
           <<'\t'<<slope<<'\t'<<utc+double(count)/pcm_rate+1.e-5
           <<"\t0\t1\t0\t"<<plan.band.low<<'\t'<<plan.band.high<<'\t'<<plan.band.prior
           <<'\t'<<plan.band.half_span<<'\t'<<plan.band.intermittent<<"\t-\t0\t0\t0\t"<<center<<'\n';
    };
    std::size_t packet=0,last=0;
    double held=0,phase=0,previous=0;
    for(std::size_t i=0;i<frames;++i) {
        const double utc=source+double(i)/pcm_rate;
        while(packet+1<clip.packets.size() && clip.packets[packet+1].utc<=utc)++packet;
        const auto web=clip.packets[packet].dial;
        if(tracked && i%9600==0)held=tune(source+double(i/9600)*.2).radio_hz;
        const auto dial=tracked?held:web;
        if(i && (i%2400==0 || previous!=dial)){block(last,i-last,previous);last=i;}
        previous=dial;
        if(tracked) {
            pcm[i]=std::real(signal[i]*std::polar(1.f,float(phase)));
            phase=std::remainder(phase+2*pi*(12000.+web-held)/pcm_rate,2*pi);
        } else pcm[i]=clip.pcm[first+i]/32768.f;
    }
    block(last,frames-last,previous);
    map<<sequence<<'\t'<<first+frames<<"\t-\t"<<1./pcm_rate<<"\t0\t-\t0\t1\t"
       <<frames<<"\t0\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t-\t0\t0\t0\t-\n";
    audio.write(reinterpret_cast<const char*>(pcm.data()),frames*sizeof(float));
    audio.close();map.close();
    require(audio && map,"capture write failed");
    std::cout<<std::setprecision(17)<<"origin_p01="<<clip.origin<<" first_frame="<<first<<" frames="<<frames
             <<" start="<<source<<" end_exclusive="<<source+double(frames)/pcm_rate<<" rows="<<sequence
             <<" projection="<<argv[5]<<" center_low="<<minimum<<" center_high="<<maximum
             <<" dial_low="<<dial_min<<" dial_high="<<dial_max<<'\n';
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
