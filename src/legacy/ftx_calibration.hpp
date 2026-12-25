#pragma once

#include "datapump/legacy/modem.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>
#include <optional>
#include <span>
#include <vector>

namespace datapump::legacy::detail {

// One decoded frame is a known, bounded waveform. Fit its modulation clock
// jointly with delay, carrier, and carrier slope. Chosen audio frequencies
// therefore cannot masquerade as receiver RF oscillator calibration.
class FtxClockFit {
    static constexpr double tau=2*std::numbers::pi;
    static constexpr unsigned columns=5,maximum=840;
    using Complex=std::complex<double>;
    struct Row {std::array<double,columns> x;double phase,weight;};
    struct Solution {std::array<double,columns> value,error;double rms;};
    std::array<Row,maximum> rows_{};
    unsigned size_=0;
    std::span<const float> pcm_;
    std::span<const std::complex<float>> source_;
    int period_;
    double duration_;
    std::array<double,320> window_{};
    std::optional<Solution> solve(unsigned first,unsigned last) const {
        if(last-first<30)return {};
        double m[columns][2*columns+1]{};
        for(unsigned i=first;i<last;++i) {
            const auto& r=rows_[i];
            for(unsigned j=0;j<columns;++j) {
                for(unsigned k=0;k<columns;++k)m[j][k]+=r.weight*r.x[j]*r.x[k];
                m[j][2*columns]+=r.weight*r.x[j]*r.phase;
            }
        }
        double scale[columns];
        for(unsigned j=0;j<columns;++j) {
            scale[j]=std::sqrt(m[j][j]);
            if(!std::isfinite(scale[j])||scale[j]<1e-12)return {};
        }
        for(unsigned j=0;j<columns;++j) {
            for(unsigned k=0;k<columns;++k)m[j][k]/=scale[j]*scale[k];
            m[j][j+columns]=1;
            m[j][2*columns]/=scale[j];
        }
        for(unsigned j=0;j<columns;++j) {
            unsigned pivot=j;
            for(unsigned k=j+1;k<columns;++k)if(std::abs(m[k][j])>std::abs(m[pivot][j]))pivot=k;
            if(std::abs(m[pivot][j])<1e-5)return {};
            for(unsigned k=0;k<=2*columns;++k)std::swap(m[j][k],m[pivot][k]);
            const double divisor=m[j][j];
            for(unsigned k=0;k<=2*columns;++k)m[j][k]/=divisor;
            for(unsigned row=0;row<columns;++row)if(row!=j) {
                const double factor=m[row][j];
                for(unsigned k=0;k<=2*columns;++k)m[row][k]-=factor*m[j][k];
            }
        }
        Solution result{};
        for(unsigned j=0;j<columns;++j)result.value[j]=m[j][2*columns]/scale[j];
        double sum=0,weight=0;
        for(unsigned i=first;i<last;++i) {
            const auto& r=rows_[i];double error=r.phase;
            for(unsigned j=0;j<columns;++j)error-=r.x[j]*result.value[j];
            sum+=r.weight*error*error;weight+=r.weight;
        }
        result.rms=std::sqrt(sum/weight);
        const double variance=sum/(last-first-columns);
        for(unsigned j=0;j<columns;++j) {
            result.error[j]=std::sqrt(std::max(0.,variance*m[j][j+columns]))/scale[j];
            if(!std::isfinite(result.value[j])||!std::isfinite(result.error[j]))return {};
        }
        return result;
    }

    bool project(double start,double scale,double carrier,double drift) {
        size_=0;
        const double clock=1+scale*1e-6;
        if(clock<.999||clock>1.001)return false;
        // Eighth-symbol phases can unwrap a still-unmodelled satellite
        // chirp even when the ordinary decoder used a stationary grid.
        const int segment=period_/8;
        const int first=int(std::ceil(start+period_*clock));
        const int last=std::min(int(pcm_.size()),int(std::floor(start+(source_.size()-period_)*clock)));
        if(first<0||last<=first)return false;
        double previous=0,unwrapped=0;
        for(int begin=first;begin+segment<=last;begin+=segment) {
            if(size_==maximum)return false;
            double xx=0,xy=0,yy=0,rx=0,ry=0,energy=0,frequency=0,window_sum=0;
            const double middle=(begin+.5*(segment-1)-start)/sample_rate;
            const double u=middle-.5*duration_;
            // Full-rate two-quadrature least squares removes the negative
            // real-audio image, including exact 500/1500 Hz carrier aliases.
            for(int n=begin;n<begin+segment;++n) {
                const double at=(n-start)/clock;
                const auto index=static_cast<unsigned>(at);
                if(index+1>=source_.size()||!std::isfinite(pcm_[n])||std::abs(pcm_[n])>=.999f)return false;
                const double fraction=at-index;
                const auto a=Complex(source_[index]),b=Complex(source_[index+1]);
                const auto template_value=a*(1-fraction)+b*fraction;
                const double t=(n-start)/sample_rate;
                const double centered=t-.5*duration_;
                const auto ref=template_value*std::polar(1.,tau*(carrier*t+.5*drift*centered*centered));
                const double x=ref.real(),y=ref.imag(),v=pcm_[n];
                // A distant decoded caller can be much stronger. Taper
                // each short projection so its sidelobes cannot bias ppm.
                const double w=window_[n-begin];
                xx+=w*x*x;xy+=w*x*y;yy+=w*y*y;rx+=w*v*x;ry+=w*v*y;energy+=w*v*v;
                frequency+=w*std::arg(std::conj(a)*b)*sample_rate/tau;window_sum+=w;
            }
            const double determinant=xx*yy-xy*xy;
            if(determinant<=1e-9)return false;
            const double real=(rx*yy-ry*xy)/determinant,imag=(ry*xx-rx*xy)/determinant;
            const double amplitude=real*real+imag*imag;
            if(amplitude<1e-10)return false;
            const double phase=std::atan2(-imag,real);
            const double change=size_?std::remainder(phase-previous,tau):0;
            if(size_&&std::abs(change)>2.7)return false;
            unwrapped=size_?unwrapped+change:phase;previous=phase;
            frequency/=window_sum;
            const double weight=std::min(1000.,amplitude*window_sum/(std::max(1e-8,2*energy/window_sum-amplitude)));
            rows_[size_++]={{{1.,u/duration_,u*u/(duration_*duration_),
                -tau*frequency/clock,-tau*u*frequency*1e-6/(clock*clock)}},unwrapped,weight};
        }
        return size_>=100;
    }

    double initial_start(double start,double carrier,double drift) const {
        const int step=std::max(1,period_/32);
        double best=-1,result=start;
        // Preserve full-rate mixing here as well. Sampling a 1500 Hz real
        // carrier every eighth sample would alias its image into the fit.
        std::vector<Complex> mixed(pcm_.size());
        for(unsigned n=0;n<pcm_.size();++n) {
            const double t=(n-start)/sample_rate,u=t-.5*duration_;
            mixed[n]=double(pcm_[n])*std::polar(1.,-tau*(carrier*t+.5*drift*u*u));
        }
        // A CRC-valid decode may already be published before the last
        // few symbols arrive. Compare all delays on the same observed
        // prefix. Waiting for a duplicate decode would lose this caller.
        const int end=std::min(int(source_.size())/period_-1,
            (int(pcm_.size())-int(start)-period_/2)/period_);
        for(int shift=-period_/2;shift<=period_/2;shift+=step) {
            const auto at=static_cast<int>(start)+shift;
            if(at<0)continue;
            double score=0;
            for(int symbol=1;symbol<end;++symbol) {
                Complex sum{};
                for(int n=period_/8;n<7*period_/8;++n) {
                    const auto i=symbol*period_+n;
                    sum+=mixed[at+i]*std::conj(Complex(source_[i]));
                }
                score+=std::norm(sum);
            }
            if(score>best){best=score;result=at;}
        }
        return result;
    }
public:
    FtxClockFit(std::span<const float> pcm,std::span<const std::complex<float>> source,int period)
        :pcm_(pcm),source_(source),period_(period),duration_(double(source.size())/sample_rate) {
        for(int n=0;n<period_/8&&n<int(window_.size());++n)
            window_[n]=.5-.5*std::cos(tau*n/(period_/8-1));
    }
    std::optional<FtxCalibration> fit(double start,double carrier,double drift) {
        if(pcm_.size()>180000||source_.size()<30000||source_.size()>110000||
           !std::isfinite(start)||!std::isfinite(carrier)||!std::isfinite(drift)||
           (period_!=1280&&period_!=384)||start<0||start+.9*source_.size()>pcm_.size()||carrier<50||carrier>3850||std::abs(drift)>100)return {};
        start=initial_start(start,carrier,drift);
        double scale=0;
        for(unsigned pass=0;pass<4;++pass) {
            if(!project(start,scale,carrier,drift))return {};
            const auto result=solve(0,size_);
            if(!result||result->rms>.35)return {};
            const auto& v=result->value;
            const double delay=v[3]-v[4]*1e-6*.5*duration_/(1+scale*1e-6);
            if(std::abs(delay)>.04||std::abs(v[4])>700)return {};
            start+=delay*sample_rate;scale+=v[4];
            carrier+=v[1]/(tau*duration_);
            drift+=2*v[2]/(tau*duration_*duration_);
        }
        if(!project(start,scale,carrier,drift))return {};
        const auto all=solve(0,size_),early=solve(0,size_/2),late=solve(size_/2,size_);
        if(!all||!early||!late||all->rms>.2||std::abs(scale)>500||std::abs(all->value[4])>2)return {};
        // A split-frame disagreement screens changing paths and modelling
        // error. The floors are engineering bounds, not traceable metrology.
        const double sample_error=std::max({2.,3*all->error[4],
            std::abs(early->value[4]-late->value[4])+early->error[4]+late->error[4]});
        const double half_time=.5*duration_*1e-6/(1+scale*1e-6);
        const auto start_delta=[&](const Solution& s){return s.value[3]-s.value[4]*half_time;};
        const auto start_error=[&](const Solution& s){return s.error[3]+s.error[4]*half_time;};
        const double time_error=sample_rate*std::max({.000125,3*start_error(*all),
            std::abs(start_delta(*early)-start_delta(*late))+start_error(*early)+start_error(*late)});
        const double carrier_error=std::max({.1,3*all->error[1]/(tau*duration_),
            std::abs(early->value[1]-late->value[1])/(tau*duration_)+
                early->error[1]/(tau*duration_)+late->error[1]/(tau*duration_)});
        if(!std::isfinite(sample_error)||!std::isfinite(time_error)||time_error>sample_rate*.02)return {};
        FtxCalibration measured;
        measured.start_samples=start;
        measured.timing_error_samples=time_error;
        measured.carrier_hz=carrier;measured.drift_hz_s=drift;
        // Frequency quality must not invalidate an otherwise useful time
        // or sample-rate fit. Zero denotes no reliable carrier measurement.
        if(std::isfinite(carrier_error)&&carrier_error<=100.)measured.carrier_error_hz=carrier_error;
        if(sample_error<=100&&std::abs(scale)<=200) {
            measured.sample_ppm=scale;measured.sample_error_ppm=sample_error;
        }
        return measured;
    }
};
}
