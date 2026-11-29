// Exact support components on the canonical native marker matrices. The dense
// specialization is a reference instantiation of the same QR, not a receiver.
#include <complex>
#include <cstddef>
#include <stdexcept>
#include <vector>
namespace component_appraisal {
using Complex=std::complex<double>;
struct Captured {};
struct Matrix {std::vector<Complex> unknown,known;std::size_t rows=0,nuisance=0,channel=0;};
inline Matrix matrix;
template<class... Rest> void capture(const std::vector<Complex>& unknown,const std::vector<Complex>& known,
    std::size_t rows,std::size_t nuisance,std::size_t channel,const Rest&...) {
    matrix={unknown,known,rows,nuisance,channel};throw Captured{};
}
}
#define DATAPUMP_FAST_APPRAISAL_MARKER_MATRICES(...) component_appraisal::capture(__VA_ARGS__)
#include "../../src/fast/ssb_local_fir.cpp"
#undef DATAPUMP_FAST_APPRAISAL_MARKER_MATRICES
#include "datapump/fast/preset.hpp"
#include <chrono>
#include <iostream>
#include <limits>
#include <random>
using namespace datapump::fast;
using namespace datapump::fast::detail;
namespace {
void require(bool condition,const char* message) {if(!condition)throw std::runtime_error(message);}
std::optional<QuietSpace> paired(const std::vector<C>& input,std::size_t rows,std::size_t count,bool parallel=false) {
    const auto dense=quiet_space<false>(input,rows,count,{});
    auto pool=parallel?std::make_unique<SsbWorkPool>(4):nullptr;
    auto sparse=quiet_space(input,rows,count,{},pool.get());
    require(bool(dense)==bool(sparse),"Component spans changed QR availability");
    if(!dense)return {};
    require(dense->columns==sparse->columns,"Component spans changed ordered QR bases/rank");
    std::vector<C> target(rows);for(std::size_t r=0;r<rows;++r)target[r]={.2*(r%7)-.3,.1*(r%3)};
    require(dense->eliminate(target)==sparse->eliminate(target),"Component spans changed the exact eliminated vector");
    return sparse;
}
void elementary() {
    constexpr std::size_t rows=17,count=7;
    std::vector<C> disjoint(rows*count);
    for(std::size_t c=0;c<count;++c) {
        const auto first=c<3?0U:10U;
        for(std::size_t r=first;r<first+6;++r)disjoint[c*rows+r]={double((r+3*c)%5)-2.,.2*double((r+c)%3)};
    }
    paired(disjoint,rows,count,true);
    auto chain=disjoint;chain[2*rows+7]=1.;chain[3*rows+7]=.5;paired(chain,rows,count);
    auto tiny_bridge=disjoint;tiny_bridge[rows+10]={1e-30,-1e-30};paired(tiny_bridge,rows,count);
    std::vector<C> ties(rows*count);for(std::size_t c=0;c<count;++c)ties[c*rows+c]=1.;paired(ties,rows,count);
    paired(std::vector<C>(rows*count),rows,count);
    auto dense=disjoint;for(auto& value:dense)value+=C{.01,.02};paired(dense,rows,count);
    auto extreme=disjoint;for(auto& value:extreme)value*=1e140;paired(extreme,rows,count);
    auto invalid=disjoint;invalid[rows+8]={std::numeric_limits<double>::quiet_NaN(),0.};paired(invalid,rows,count);
    invalid[rows+8]={0.,std::numeric_limits<double>::infinity()};paired(invalid,rows,count);
    std::stop_source stop;stop.request_stop();
    require(!quiet_space(disjoint,rows,count,stop.get_token())&&!quiet_space<false>(disjoint,rows,count,stop.get_token()),
        "Stopped QR published an accepted basis");
}
void native(bool acoustic) {
    const auto profile=acoustic?resolve_snr_preset(Channel::acoustic_short,-3.,{}).profile:capacity_profile(Channel::ssb);
    const auto frontend=acoustic?make_ssb_frontend_geometry(profile.sample_rate,profile.carrier_hz,880.,8):
        make_ssb_frontend_geometry(profile.sample_rate,profile.carrier_hz);
    SsbAcquisitionLock lock{frontend.radius(),-double(frontend.radius()),0.,{{0.,0.,{1.,0.}}},{}};
    if(acoustic)lock.atoms.push_back({250.,0.,{.3,0.}});
    lock.diagnostics.public_holdout_nmse=.001;
    SsbLocalFir model(profile,frontend,lock,{},acoustic?0.:.0027*profile.sample_rate,true);
    require(model.supports_joint_markers(),"Native component fixture lacks joint markers");
    require(model.path_support().second==(acoustic?12U:25U),"Native component fixture changed its tap bank");
    const auto range=model.quiet_groups(1).front();
    std::vector<C> input((range.past_last-frontend.radius())/frontend.decimation+1,C{.1,.2});
    component_appraisal::matrix={};
    try {model.marker_null_evidence({frontend.radius(),frontend.decimation,input},1);}
    catch(const component_appraisal::Captured&) {}
    auto m=std::move(component_appraisal::matrix);require(m.rows&&m.nuisance&&m.channel,"Canonical native matrix capture did not run");
    const auto began=std::chrono::steady_clock::now();
    const auto unknown=paired(m.unknown,m.rows,m.nuisance,true);
    const auto raw=paired(m.known,m.rows,m.channel);
    require(unknown&&raw&&raw->columns.size()==m.channel,"Native QR bank lost a direction");
    std::vector<C> projected(m.rows*m.channel),gram(m.channel*m.channel);
    for(std::size_t a=0;a<m.channel;++a) {
        const auto column=unknown->eliminate(raw->columns[a]);
        std::copy(column.begin(),column.end(),projected.begin()+a*m.rows);
        for(std::size_t b=0;b<=a;++b) {
            const auto dot=inner(column,std::span(projected).subspan(b*m.rows,m.rows));
            gram[a*m.channel+b]=dot;gram[b*m.channel+a]=std::conj(dot);
        }
    }
    const auto minimum=quiet_minimum_eigenvalue(gram,m.channel);
    const auto known=paired(projected,m.rows,m.channel);require(known&&known->columns.size()==m.channel,"Projected native bank lost a direction");
    const auto covariance=ssb_frontend_noise_covariance(frontend,.47);
    const auto trace=[&](const QuietSpace& space) {
        double total=0.;
        for(std::size_t i=0;i<space.columns.size();++i) {
            const auto full=ssb_noise_covariance_energy(space.columns[i],covariance);
            const auto range=space.spans[i];
            const auto cropped=ssb_noise_covariance_energy(std::span(space.columns[i]).subspan(range.first,range.past_last-range.first),covariance);
            require(full&&cropped&&*full==*cropped,"Exact covariance support crop changed native energy");total+=*cropped;
        }
        return total;
    };
    const auto q=trace(*known)/(double(m.rows)-trace(*unknown));
    std::vector<C> noise(m.rows);std::mt19937 random(421);std::normal_distribution<double> normal;
    for(auto& value:noise)value={normal(random),normal(random)};
    const auto residual=unknown->eliminate(noise);double fitted=0.;
    for(const auto& column:known->columns)fitted+=std::norm(inner(column,residual));
    const auto fraction=std::clamp(fitted/power(residual),0.,1.);
    SsbMarkerNullEvidence evidence{};evidence.observable=true;evidence.joint_fraction=fraction;
    evidence.noise_reference_fraction=q;evidence.normalized_excess=(fraction-q)/(1.-fraction);
    std::cout<<"component_qr channel="<<(acoustic?"acoustic":"ssb")<<" taps="<<model.path_support().second
        <<" rows="<<m.rows<<" columns="<<m.nuisance<<" rank="<<unknown->columns.size()
        <<" min_retained="<<minimum<<" q="<<q<<" T="<<fraction<<" Z="<<evidence.normalized_excess
        <<" decision="<<int(ssb_marker_null_decision(evidence))
        <<" paired_seconds="<<std::chrono::duration<double>(std::chrono::steady_clock::now()-began).count()<<'\n';
}
}
int main()try {elementary();native(false);native(true);std::cout<<"Exact component-span QR contract passed\n";}
catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
