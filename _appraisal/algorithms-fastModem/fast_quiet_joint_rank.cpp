// Theoretical observability probe using the production finite SSB pulse.
// It examines a common nuisance space, not a receiver or a success trial.
#include "datapump/fast/profile.hpp"
#include "../../src/fast/ssb_pulse.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <iostream>
#include <numeric>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <vector>

using C=std::complex<double>;
namespace {
// Frozen SSB reference as used by the published theoretical calculation.
// Current Fast marker and pilot choices do not change this model's inputs.
constexpr std::size_t training_count=2048, marker_count=256, legacy_sync_count=64;
constexpr unsigned pilot_stride=16, scheduled_pilot_count=16;
constexpr std::size_t payload_symbols=2048;
constexpr auto historical_word=[] {
    std::array<C,marker_count> points{};
    std::uint32_t state=0x65a39c17u;
    constexpr double v=.7071067811865475244;
    for(auto& point:points) {
        state^=state<<13;state^=state>>17;state^=state<<5;
        point={(state&1)?v:-v,(state&2)?v:-v};
    }
    return points;
}();
C historical_pilot(std::size_t index) {
    return historical_word[(11+13*index)%legacy_sync_count];
}
std::optional<C> historical_positions(std::size_t position) {
    const auto offset=position%(marker_count+payload_symbols);
    if(offset<marker_count)return historical_word[offset];
    const auto within=(offset-marker_count)%(pilot_stride+scheduled_pilot_count);
    if(within<pilot_stride)return {};
    return historical_pilot(within-pilot_stride);
}
}
extern "C" void zgesvd_(const char*,const char*,const int*,const int*,C*,const int*,double*,C*,
    const int*,C*,const int*,C*,const int*,double*,int*);
struct Svd {std::vector<double> values;std::vector<C> left,right;};
Svd svd(std::vector<C> matrix,int rows,int columns,bool vectors=false) {
    const char left='S',right=vectors?'S':'N';const int rank=std::min(rows,columns),one=1;
    Svd out;out.values.resize(rank);out.left.resize(rows*rank);
    if(vectors)out.right.resize(rank*columns);
    const int leading_right=vectors?rank:one;
    std::vector<double> real(5*rank);C ignored,query;int workspace=-1,status=0;
    zgesvd_(&left,&right,&rows,&columns,matrix.data(),&rows,out.values.data(),out.left.data(),
        &rows,vectors?out.right.data():&ignored,&leading_right,&query,&workspace,real.data(),&status);
    if(status)throw std::runtime_error("SVD workspace query failed");
    workspace=std::max(1,int(query.real()));std::vector<C> work(workspace);
    zgesvd_(&left,&right,&rows,&columns,matrix.data(),&rows,out.values.data(),out.left.data(),
        &rows,vectors?out.right.data():&ignored,&leading_right,work.data(),&workspace,real.data(),&status);
    if(status)throw std::runtime_error("SVD failed");
    return out;
}
int main(int argc,char** argv) {
    using namespace datapump::fast;
    using namespace datapump::fast::detail;
    const unsigned groups=argc>1?std::stoul(argv[1]):8;
    const unsigned taps=argc>2?std::stoul(argv[2]):13;
    const bool affine=argc>3?std::stoi(argv[3]):false;
    const unsigned tap_step=argc>4?std::stoul(argv[4]):1;
    std::vector<double> tap_indices(taps);
    for(unsigned a=0;a<taps;++a)tap_indices[a]=a*tap_step;
    if(argc>5 && std::string(argv[5])!="-") {
        std::istringstream input(argv[5]);std::string token;tap_indices.clear();
        while(std::getline(input,token,','))tap_indices.push_back(std::stod(token));
        if(tap_indices.size()!=taps)throw std::runtime_error("tap index count mismatch");
    }
    const auto p=capacity_profile(Channel::ssb);
    const unsigned pilot_count=argc>6?std::stoul(argv[6]):scheduled_pilot_count;
    const unsigned data_count=argc>7?std::stoul(argv[7]):pilot_stride;
    // Mode 1 uses the original repeated 64-symbol proxy. Mode 2 uses the
    // extended 256-symbol word studied in the theoretical calculation.
    const unsigned marker_mode=argc>8?std::stoul(argv[8]):0U;
    const auto frontend=make_ssb_frontend_geometry(p.sample_rate,p.carrier_hz);
    SsbPulse pulse(p,frontend);const auto cache=pulse.make_cache(0.,0.);
    const auto first=marker_mode?double(training_count+8*(pilot_count+payload_symbols)):
        double(training_count+marker_count+8*(data_count+pilot_count));
    const auto end=first+(marker_mode?pilot_count:groups*(data_count+pilot_count));
    const auto beta=p.symbol_rate/p.sample_rate;
    const auto step=frontend.decimation*beta;
    const auto rows=int(std::floor((end-first)/step));
    const auto [minimum_tap,maximum_tap]=std::ranges::minmax(tap_indices);
    const auto k_first=long(std::ceil(first-cache.support_symbols()-.5*maximum_tap));
    const auto k_last=long(std::floor(end+cache.support_symbols()-.5*minimum_tap));
    const auto known=[&](long symbol)->std::optional<C> {
        if(symbol<0)return {};
        const auto index=static_cast<std::size_t>(symbol);
        if(index<training_count)return historical_word[((index%legacy_sync_count)*17+9)%legacy_sync_count]*C(0,1);
        const auto position=index-training_count;
        if(marker_mode) {
            if(marker_mode==2)return historical_positions(position);
            const auto offset=position%(pilot_count+payload_symbols);
            if(offset<pilot_count)return historical_word[offset%legacy_sync_count];
            const auto within=(offset-pilot_count)%(pilot_stride+scheduled_pilot_count);
            if(within<pilot_stride)return {};
            return historical_pilot(within-pilot_stride);
        }
        if(pilot_count!=scheduled_pilot_count || data_count!=pilot_stride) {
            if(position<marker_count)return {};
            const auto offset=(position-marker_count)%(data_count+pilot_count);
            if(offset<data_count)return {};
            return historical_pilot(offset-data_count);
        }
        return historical_positions(position);
    };
    std::set<double> unknown;
    for(auto k=k_first;k<=k_last;++k)if(!known(k))for(unsigned a=0;a<taps;++a)unknown.insert(2*k+tap_indices[a]);
    const std::vector<double> lattice(unknown.begin(),unknown.end());
    const int shapes=affine?2:1,columns=int(lattice.size())*shapes;
    std::vector<C> nuisance(std::size_t(rows)*columns),signal(std::size_t(rows)*taps*shapes);
    for(int row=0;row<rows;++row) {
        const auto t=first+row*step;
        const auto x=(t-(first+end)*.5)/(end-first);
        for(std::size_t k=0;k<lattice.size();++k) {
            const auto kernel=cache.kernel(t-.5*lattice[k]);
            nuisance[k*rows+row]=kernel.value;
            if(affine)nuisance[(k+lattice.size())*rows+row]=x*kernel.value-beta*kernel.tap_moment/(end-first);
        }
        for(auto k=k_first;k<=k_last;++k)if(const auto label=known(k))for(unsigned a=0;a<taps;++a) {
            const auto kernel=cache.kernel(t-k-.5*tap_indices[a]);
            signal[a*rows+row]+=*label*kernel.value;
            if(affine)signal[(a+taps)*rows+row]+=*label*(x*kernel.value-beta*kernel.tap_moment/(end-first));
        }
    }
    const auto u=svd(std::move(nuisance),rows,columns);
    const auto a=svd(std::move(signal),rows,taps*shapes);
    std::vector<C> noise;
    SsbFrontend noise_frontend(frontend,[&](const SsbFrontendOutput& block) {
        noise.insert(noise.end(),block.samples.begin(),block.samples.end());
    });
    std::mt19937_64 rng(421);std::normal_distribution<float> normal;
    std::vector<float> input(2*frontend.radius()+std::size_t(rows)*frontend.decimation+1024);
    for(auto& value:input)value=normal(rng);
    noise_frontend.push(input);noise_frontend.finish();noise.resize(rows);
    const auto covariance=ssb_frontend_noise_covariance(frontend,0.);
    for(const double relative:{1e-6,1e-8,1e-10}) {
        const auto rank=std::count_if(u.values.begin(),u.values.end(),[&](double s){return s>relative*u.values.front();});
        auto projected=a.left;
        for(unsigned j=0;j<taps*shapes;++j)for(int n=0;n<rank;++n) {
            C dot{};for(int row=0;row<rows;++row)dot+=std::conj(u.left[n*rows+row])*a.left[j*rows+row];
            for(int row=0;row<rows;++row)projected[j*rows+row]-=dot*u.left[n*rows+row];
        }
        const auto residual=svd(std::move(projected),rows,taps*shapes,true);
        const auto covariance_trace=[&](std::span<const C> columns,int count) {
            double energy=0.;
            for(int column=0;column<count;++column) {
                const auto term=ssb_noise_covariance_energy(columns.subspan(column*rows,rows),covariance);
                if(!term)throw std::runtime_error("Theoretical covariance trace failed");
                energy+=*term;
            }
            return energy;
        };
        const auto retained_reference=rows-covariance_trace(u.left,rank);
        const auto q=covariance_trace(residual.left,taps*shapes)/retained_reference;
        auto null_noise=noise;
        for(int n=0;n<rank;++n) {
            C dot{};for(int row=0;row<rows;++row)dot+=std::conj(u.left[n*rows+row])*noise[row];
            for(int row=0;row<rows;++row)null_noise[row]-=dot*u.left[n*rows+row];
        }
        double all_noise=0.,matched_noise=0.;for(const auto value:null_noise)all_noise+=std::norm(value);
        for(unsigned j=0;j<taps*shapes;++j) {
            C dot{};for(int row=0;row<rows;++row)dot+=std::conj(residual.left[j*rows+row])*null_noise[row];
            matched_noise+=std::norm(dot);
        }
        std::cout<<"groups="<<groups<<" data="<<data_count<<" pilots="<<pilot_count<<" marker_mode="<<marker_mode<<" taps="<<taps<<" tap_step="<<tap_step<<" affine="<<affine<<" rows="<<rows
            <<" nuisance_columns="<<columns<<" rank="<<rank<<" cutoff="<<relative
            <<" min_retained="<<std::pow(residual.values.back(),2)
            <<" max_retained="<<std::pow(residual.values.front(),2)
            <<" raw_condition_ratio="<<a.values.back()/a.values.front()
            <<" noise_joint_fraction="<<matched_noise/all_noise
            <<" noise_reference_fraction="<<q<<" expected_retained_noise_fraction="<<retained_reference/rows
            <<" noise_normalized_excess="<<(matched_noise/all_noise-q)/(1.-matched_noise/all_noise)
            <<" retained_noise_fraction="<<all_noise/std::inner_product(noise.begin(),noise.end(),noise.begin(),0.,
                std::plus<>(),[](C a,C b){return (std::conj(a)*b).real();})
            <<" pulse_support="<<cache.support_symbols()<<'\n';
        const auto dimension=taps*shapes;
        std::vector<C> weakest(rows);
        for(unsigned j=0;j<dimension;++j) {
            const auto coefficient=std::conj(residual.right[dimension-1+j*dimension]);
            for(int row=0;row<rows;++row)weakest[row]+=coefficient*a.left[j*rows+row];
        }
        const auto raw_noise=std::inner_product(noise.begin(),noise.end(),noise.begin(),0.,std::plus<>(),
            [](C a,C b){return (std::conj(a)*b).real();});
        for(const double snr:{0.,6.,20.}) {
            auto trial=noise;const auto scale=std::sqrt(raw_noise*std::pow(10.,snr/10.));
            for(int row=0;row<rows;++row)trial[row]+=scale*weakest[row];
            const auto original=trial;
            for(int n=0;n<rank;++n) {
                C dot{};for(int row=0;row<rows;++row)dot+=std::conj(u.left[n*rows+row])*original[row];
                for(int row=0;row<rows;++row)trial[row]-=dot*u.left[n*rows+row];
            }
            double energy=0.,fit=0.;for(const auto value:trial)energy+=std::norm(value);
            for(unsigned j=0;j<dimension;++j) {
                C dot{};for(int row=0;row<rows;++row)dot+=std::conj(residual.left[j*rows+row])*trial[row];
                fit+=std::norm(dot);
            }
            std::cout<<"  weakest raw_inband_snr="<<snr<<" joint_fraction="<<fit/energy
                <<" normalized_excess="<<(fit/energy-q)/(1.-fit/energy)<<'\n';
        }
    }
}
