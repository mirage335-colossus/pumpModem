#pragma once

// SO-131's target alphabet is narrower than the bounded transmitted drive.
// Coarse IF acquisition must keep those two widths separate and retain the
// weak onset long enough for a changing cluster to become observable.
void require_so131_if() {
    using namespace datapump;
    using Tracker=matrix::detail::SatelliteIf;
    using Tracking=Tracker::Tracking;
    constexpr unsigned rate=48000;
    const audio::IfBand band{-3000,3000,-500,1000};
    if(Tracker::workspace_for(Tracking::so131)!=Tracker::workspace+Tracker::lookahead_samples()*sizeof(std::complex<float>) ||
       Tracker::workspace_for(Tracking::general)!=Tracker::workspace ||
       Tracker::workspace_for(Tracking::so50)!=Tracker::workspace)
        throw std::runtime_error("Incorrect narrow SO-131 IF workspace charge");
    for(const auto tracking:{Tracking::so131,Tracking::so131_31}) {
        const double spacing=tracking==Tracking::so131?62.5:31.25;
        auto scout=std::make_unique<Tracker>(1.,tracking);
        std::array<float,631> re,im;
        std::vector<float> amplitudes;
        std::uint64_t position=0,produced=0;
        double phase=.2;
        std::mt19937 rng(17801);
        const auto consume=[&](std::size_t count) {
            for(std::size_t i=0;i<count;++i,++produced) {
                if(produced>=amplitudes.size() ||
                   std::abs(std::hypot(re[i],im[i])-amplitudes[produced])>1.e-5f)
                    throw std::runtime_error("SO-131 IF lost, padded or reordered PCM");
            }
        };
        const auto run=[&](double target,bool data,double seconds) {
            const auto end=position+std::uint64_t(seconds*rate);
            while(position<end) {
                const auto count=std::min<std::size_t>(re.size(),end-position);
                for(std::size_t i=0;i<count;++i,++position) {
                    const auto tone=int((position/7680)*7%16)-8;
                    phase=std::remainder(phase+2*std::numbers::pi*(target+tone*spacing)/rate,
                                         2*std::numbers::pi);
                    const auto line=2*std::numbers::pi*4217*position/rate;
                    auto z=std::polar(.02f,float(std::remainder(line,2*std::numbers::pi)))+
                        std::polar(.0005f,float(2*std::numbers::pi*rng()/rng.max()));
                    if(data)z+=std::polar(.08f,float(phase));
                    re[i]=z.real();im[i]=z.imag();
                    amplitudes.push_back(std::abs(z));
                }
                consume(scout->process(std::span(re).first(count),std::span(im).first(count),band));
                if(position<=Tracker::lookahead_samples(tracking) && produced)
                    throw std::runtime_error("SO-131 IF shortened acquisition lookahead");
            }
        };
        run(-500,false,2.);
        if(scout->offset_hz()!=band.prior)
            throw std::runtime_error("A stationary line acquired the SO-131 IF");
        for(const auto target:{-2120.,1410.}) {
            run(target,true,6.);
            if(std::abs(scout->offset_hz()-target)>190)
                throw std::runtime_error("Narrow SO-131 IF missed its observed grid");
            const auto held=scout->offset_hz();
            run(target,false,3.);
            if(scout->offset_hz()!=held)
                throw std::runtime_error("SO-131 IF moved into an unobserved fade");
        }
        while(const auto count=scout->flush(re,im)) consume(count);
        if(produced!=position || scout->flush(re,im))
            throw std::runtime_error("SO-131 IF changed the physical capture extent");
    }
}
