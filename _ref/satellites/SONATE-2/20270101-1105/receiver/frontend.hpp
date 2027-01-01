// Offline, centered FIRs. A complex analytic passband, decimated before
// downconversion. An integer-Hz center permits an exact repeating oscillator.
vector<Z> band(span<const float> x,int carrier,double lo,double hi,
               int half=48,int step=4,bool blackman=false,bool shifted_real=false) {
    const double width=(hi-lo)/rate,mid=carrier+(lo+hi)/2;
    vector<float> a,b;
    double sum=0;
    for(int k=-half;k<=half;++k) {
        const double window=blackman?.42+.5*cos(pi*k/half)+.08*cos(2*pi*k/half):.54+.46*cos(pi*k/half);
        auto lowpass=[k](double f){return k?sin(2*pi*f*k/rate)/(pi*k):2*f/rate;};
        // Reconstruct both lobes of the production shifted real bandpass
        // for the phase-only ablation. Check against the actual projector.
        const auto t=window*(shifted_real ? lowpass(hi)-lowpass(lo)
                                          : (k?sin(pi*width*k)/(pi*k):width));
        const auto angle=-2*pi*mid*k/rate;
        a.push_back(t*cos(angle)); b.push_back(t*sin(angle));sum+=t;
    }
    vector<Z> osc(rate/step);
    for(size_t i=0;i<osc.size();++i)
        osc[i]=polar(float(1./sum),float(remainder(-2*pi*carrier*i*step/rate,2*pi)));
    Samples in(x.size()+2*half);
    copy(x.begin(),x.end(),in.begin()+half);
    vector<Z> out((x.size()+step-1)/step);
    for(size_t i=0;i<out.size();++i) {
        float re=0,im=0;
        const float* p=in.data()+step*i;
        for(size_t j=0;j<a.size();++j){
            re+=p[j]*a[j];im+=p[j]*b[j];
        }
        out[i]=Z(re,im)*osc[i%osc.size()];
    }
    return out;
}

void front_end(Samples& x,string mode,double center,bool& usb) {
    if(center!=round(center))throw runtime_error("whole Hz only");
    const int carrier=12000+int(center);
    if(mode=="flat"||mode=="tracked"||mode=="replica"||mode=="phase-only") {
        // Compare the complex 200..3450 Hz prototype from the Tunnel
        // simulator with the current radio response, with/without tracking.
        const bool shifted_real=mode=="replica"||mode=="phase-only";
        auto z=band(x,carrier-550,200,3450,127,1,true,shifted_real);
        if(mode=="tracked"||mode=="phase-only") {
            // Remove just the residual phase. Retain the 550 Hz tone,
            // projector delay and native USB weighting for this comparison.
            auto c=band(x,carrier,-175,175,384);
            for(size_t i=0;i<z.size();++i)
                z[i]*=conj(c[i/4])/max(1.e-7f,abs(c[i/4]));
        }
        for(size_t i=0;i<x.size();++i)x[i]=i>=127?2*z[i-127].real():0;
        usb=true;
        return;
    }
    const bool upper=mode.ends_with("-u"),lower=mode.ends_with("-l");
    if(upper||lower)mode.resize(mode.size()-2);
    double bw=mode=="wide"?4800:mode=="narrow"?2400:3000;
    auto z=band(x,carrier,upper?-400:-bw,lower?400:bw);
    const bool cross=mode=="cross"||mode=="unit"||mode=="slope";
    vector<Z> reference;
    if(cross)reference=band(x,carrier,-175,175,384);
    Z previous{};
    float old=0;
    for(size_t i=0;i<z.size();++i) {
        float y;
        if(mode=="fm"||mode=="wide"||mode=="narrow")
            y=arg(z[i]*conj(previous));
        else if(mode=="lag")y=imag(z[i]*conj(previous));
        else if(mode=="linear")y=z[i].real();
        else if(cross) {
            y=imag(z[i]*conj(reference[i]));
            if(mode!="cross")y/=max(1.e-7f,abs(reference[i]));
            if(mode=="slope"){const auto p=y;y-=old;old=p;}
        } else throw runtime_error("unknown path");
        previous=z[i];
        fill_n(x.begin()+i*4,min(size_t(4),x.size()-i*4),y);
    }
}
