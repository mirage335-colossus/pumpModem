#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace datapump::fast::detail {
// Conditional phase through at most one four-interval DATA group. The
// Brownian bridge and the two noisy pilot phases set the prior covariance.
struct FillPhaseFit {
    static constexpr unsigned maximum=4;
    unsigned count=0;
    double span,early,late;
    std::array<double,maximum> times{},residuals{},precision_residuals{};
    std::array<std::array<double,maximum>,maximum> factor{};
    double covariance(double a,double b) const {
        return span*(std::min(a,b)-a*b)+early*(1.-a)*(1.-b)+late*a*b;
    }
    std::array<double,maximum> forward(std::array<double,maximum> rhs) const {
        for(unsigned i=0;i<count;++i) {
            for(unsigned j=0;j<i;++j)rhs[i]-=factor[i][j]*rhs[j];
            rhs[i]/=factor[i][i];
        }
        return rhs;
    }
    void initialize(const std::array<double,maximum>& noise) {
        for(unsigned i=0;i<count;++i)for(unsigned j=0;j<=i;++j) {
            auto entry=covariance(times[i],times[j])+(i==j?noise[i]:0.);
            for(unsigned k=0;k<j;++k)entry-=factor[i][k]*factor[j][k];
            factor[i][j]=i==j?std::sqrt(std::max(1e-13,entry)):entry/factor[j][j];
        }
        precision_residuals=forward(residuals);
        for(unsigned i=count;i--;) {
            for(unsigned j=i+1;j<count;++j)
                precision_residuals[i]-=factor[j][i]*precision_residuals[j];
            precision_residuals[i]/=factor[i][i];
        }
    }
    std::pair<double,double> at(double time) const {
        std::array<double,maximum> covariances{};
        auto variance=covariance(time,time);
        double correction=0.;
        for(unsigned i=0;i<count;++i) {
            covariances[i]=covariance(time,times[i]);
            correction+=covariances[i]*precision_residuals[i];
        }
        const auto projected=forward(covariances);
        for(unsigned i=0;i<count;++i)variance-=projected[i]*projected[i];
        return {correction,std::max(0.,variance)};
    }
};

} // namespace datapump::fast::detail
