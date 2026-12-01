// Retained theoretical calculation for the historical v6 marker geometry.
// Matrix/window algebra only: no TX, PCM, channel trial, receiver invocation,
// or operating-configuration qualification. See fast-weak-direction-body.md.
#include "datapump/fast/profile.hpp"
#include "historical_v6_references.hpp"
#include "fast/ssb_pulse.hpp"
#include <algorithm>
#include <cmath>
#include <complex>
#include <iomanip>
#include <iostream>
#include <optional>
#include <span>
#include <stdexcept>
#include <string_view>
#include <vector>

extern "C" void zgesvd_(const char*,const char*,const int*,const int*,std::complex<double>*,const int*,
    double*,std::complex<double>*,const int*,std::complex<double>*,const int*,std::complex<double>*,
    const int*,double*,int*);
namespace weak_body {
using Complex=std::complex<double>;
using namespace datapump::fast;
using namespace datapump::fast::detail;
void require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
double energy(std::span<const Complex> input) {double sum=0.;for(auto x:input)sum+=std::norm(x);return sum;}
struct Svd {std::vector<double> values;std::vector<Complex> left,right;};
Svd svd(std::vector<Complex> matrix,int rows,int columns) {
    const char vectors='S';const int rank=std::min(rows,columns);
    Svd out;out.values.resize(rank);out.left.resize(std::size_t(rows)*rank);out.right.resize(std::size_t(rank)*columns);
    std::vector<double> real(5*rank);Complex query;int workspace=-1,status=0;
    zgesvd_(&vectors,&vectors,&rows,&columns,matrix.data(),&rows,out.values.data(),out.left.data(),
        &rows,out.right.data(),&rank,&query,&workspace,real.data(),&status);
    require(status==0,"SVD workspace query failed");
    workspace=std::max(1,int(query.real()));std::vector<Complex> work(workspace);
    zgesvd_(&vectors,&vectors,&rows,&columns,matrix.data(),&rows,out.values.data(),out.left.data(),
        &rows,out.right.data(),&rank,work.data(),&workspace,real.data(),&status);
    require(status==0,"SVD failed");return out;
}
Complex dot(std::span<const Complex> a,std::span<const Complex> b) {
    Complex result{};for(std::size_t i=0;i<a.size();++i)result+=std::conj(a[i])*b[i];return result;
}
std::vector<Complex> multiply(std::span<const Complex> matrix,std::size_t rows,
    std::span<const Complex> coefficients) {
    std::vector<Complex> result(rows);
    for(std::size_t col=0;col<coefficients.size();++col)
        for(std::size_t row=0;row<rows;++row)result[row]+=matrix[col*rows+row]*coefficients[col];
    return result;
}

// Explicit historical coordinates. Canonical finite pulse and public symbols
// supply mathematical columns; no audio is generated or scored.
struct Matrices {
    std::vector<Complex> nuisance,signal;
    std::size_t rows=0,nuisance_count=0,taps=25,stride=4;
    double first_delay=-132.,first_tick=0.,center=0.,scale=0.;
};
Matrices historical_matrices(const Profile& profile,const SingleCarrierSchedule& schedule,
    const SsbFrontendGeometry& frontend) {
    require(profile.sample_rate==48000&&profile.symbol_rate==2400./1.10&&
        profile.carrier_hz==1500.&&profile.rolloff==.10&&profile.amplitude==.30&&
        !profile.acoustic_ofdm&&profile.constellation==4&&schedule.marker_span==256&&
        schedule.marker_cadence==1&&schedule.pilot_count==16&&schedule.pilot_stride==16&&
        schedule.training_count==2048&&frontend.decimation==4,
        "Historical v6 theoretical geometry changed; update its assumptions explicitly");
    Matrices result;
    const SsbPulse pulse(profile,frontend);
    const auto cache=pulse.make_cache(0.,0.);
    const auto beta=profile.symbol_rate/profile.sample_rate;
    const auto radius=single_carrier_pulse_radius(profile);
    const auto epoch=-double(frontend.radius());
    const auto frame_first=schedule.training_count+schedule.total_interval_symbols(1);
    const auto tick=[&](double symbol){return epoch+(symbol+radius)/beta;};
    const auto center_tick=[&](double symbol){return std::ceil(tick(symbol)/result.stride)*result.stride;};
    result.first_tick=center_tick(double(frame_first));
    const auto end_tick=center_tick(double(frame_first+schedule.marker_span));
    result.rows=static_cast<std::size_t>((end_tick-result.first_tick)/result.stride);
    const auto last_tick=result.first_tick+(result.rows-1)*result.stride;
    result.center=.5*(result.first_tick+last_tick);
    result.scale=double(result.rows*result.stride);
    const auto symbol_at=[&](double t){return (t-epoch-result.first_delay)*beta-radius;};
    const auto first_symbol=std::size_t(std::max(0.,std::ceil(symbol_at(result.first_tick)-
        .5*(result.taps-1)-cache.support_symbols())));
    const auto last_symbol=std::size_t(std::floor(symbol_at(last_tick)+cache.support_symbols())+1.);
    require(last_symbol>first_symbol,"Empty historical theoretical source window");
    const auto sources=last_symbol-first_symbol,lattice=2*(sources-1)+result.taps;
    const auto known=[&](std::size_t symbol)->std::optional<Complex> {
        if(symbol<schedule.training_count)return fast_historical::training(schedule.constellation,symbol);
        auto offset=symbol-schedule.training_count;std::size_t ordinal=0;
        while(offset>=schedule.interval_symbols(ordinal))offset-=schedule.interval_symbols(ordinal++);
        const auto position=fast_historical::position(schedule,ordinal,offset);
        return position.kind==SingleCarrierSchedule::Kind::data?std::nullopt:std::optional(position.known_value);
    };
    std::vector<std::optional<Complex>> labels(sources);
    std::vector<bool> used(lattice);
    for(std::size_t k=0;k<sources;++k) {
        labels[k]=known(first_symbol+k);
        if(!labels[k])for(std::size_t a=0;a<result.taps;++a)used[2*k+a]=true;
    }
    std::vector<std::size_t> nuisance_indices;
    for(std::size_t k=0;k<lattice;++k)if(used[k])nuisance_indices.push_back(k);
    result.nuisance_count=2*nuisance_indices.size();
    result.nuisance.resize(result.rows*result.nuisance_count);
    result.signal.resize(result.rows*2*result.taps);
    std::vector<SsbPulseKernelValue> kernels(lattice);
    for(std::size_t row=0;row<result.rows;++row) {
        const auto t=result.first_tick+row*result.stride;
        const auto x=(t-result.center)/result.scale;
        cache.half_lattice_values(symbol_at(t)-first_symbol,kernels);
        for(std::size_t j=0;j<nuisance_indices.size();++j) {
            const auto& term=kernels[nuisance_indices[j]];
            result.nuisance[j*result.rows+row]=term.value;
            result.nuisance[(j+nuisance_indices.size())*result.rows+row]=x*term.value-term.moment/result.scale;
        }
        for(std::size_t k=0;k<sources;++k)if(labels[k])for(std::size_t a=0;a<result.taps;++a) {
            const auto& term=kernels[2*k+a];
            result.signal[a*result.rows+row]+=*labels[k]*term.value;
            result.signal[(a+result.taps)*result.rows+row]+=*labels[k]*(x*term.value-term.moment/result.scale);
        }
    }
    require(result.rows==1408&&result.nuisance_count==600,
        "Historical theoretical matrix endpoints or known-symbol set changed");
    return result;
}
}
int main(int argc,char** argv) try {
    using namespace weak_body;
    using namespace datapump::fast;
    using namespace datapump::fast::detail;
    const bool restricted=argc==2&&std::string_view(argv[1])=="--restricted12";
    require(argc==1||restricted,"Unknown theoretical weak-direction argument");
    const auto profile=capacity_profile(Channel::ssb);
    const SingleCarrierSchedule schedule(profile);
    const auto frontend=make_ssb_frontend_geometry(profile.sample_rate,profile.carrier_hz);
    const auto m=historical_matrices(profile,schedule,frontend);
    const auto rows=int(m.rows);
    std::vector<std::size_t> selected;
    const std::size_t selected_first=restricted?6U:0U,selected_taps=restricted?12U:m.taps;
    for(const auto affine:{0U,1U})for(std::size_t tap=selected_first;tap<selected_first+selected_taps;++tap)
        selected.push_back(affine*m.taps+tap);
    const auto n=int(selected.size());std::vector<Complex> raw_signal(m.rows*selected.size());
    for(std::size_t column=0;column<selected.size();++column)
        std::copy_n(m.signal.begin()+selected[column]*m.rows,m.rows,raw_signal.begin()+column*m.rows);
    const auto u=svd(m.nuisance,rows,int(m.nuisance_count));
    const auto a=svd(raw_signal,rows,n);
    require(std::ranges::all_of(a.values,[](double value){return std::isfinite(value)&&value>0.;}),
        "Raw channel SVD is not finite and full rank");
    const auto rank=std::count_if(u.values.begin(),u.values.end(),[&](double s){return s>1e-10*u.values.front();});
    auto projected=a.left;
    for(int col=0;col<n;++col)for(int j=0;j<rank;++j) {
        const auto basis=std::span(u.left).subspan(std::size_t(j)*rows,rows);
        const auto raw=std::span(a.left).subspan(std::size_t(col)*rows,rows);
        const auto cross=dot(basis,raw);
        for(int row=0;row<rows;++row)projected[std::size_t(col)*rows+row]-=cross*basis[row];
    }
    const auto residual=svd(std::move(projected),rows,n);
    std::vector<Complex> v(n),h(n);
    for(int j=0;j<n;++j)v[j]=std::conj(residual.right[n-1+std::size_t(j)*n]);
    for(int tap=0;tap<n;++tap)for(int j=0;j<n;++j)
        h[tap]+=std::conj(a.right[j+std::size_t(tap)*n])*v[j]/a.values[j];
    const auto weakest=multiply(a.left,m.rows,v),reconstructed=multiply(raw_signal,m.rows,h);
    double error=0.;for(std::size_t row=0;row<m.rows;++row)error+=std::norm(weakest[row]-reconstructed[row]);
    require(std::isfinite(error)&&error<1e-12*energy(weakest),
        "Weak channel reconstruction lost the intended matrix direction");
    // Unit energy of the raw known component, without a synthetic noise draw.
    // Historical noise-normalized coefficients remain in the research note.
    const auto normalization=1./std::sqrt(energy(reconstructed));
    for(auto& x:h)x*=normalization;
    std::vector<Complex> full_h(2*m.taps);
    for(std::size_t column=0;column<selected.size();++column)full_h[selected[column]]=h[column];
    h=std::move(full_h);
    std::cout<<std::setprecision(16)<<"theoretical_historical_v6 case="<<(restricted?"restricted12":"union25")
        <<" rows="<<m.rows<<" nuisance_columns="<<m.nuisance_count
        <<" svd_nuisance_rank="<<rank<<" svd_relative_cutoff=1e-10"
        <<" channel_columns="<<n<<" full_channel_bank_columns="<<(2*m.taps)
        <<" min_retained="<<std::pow(residual.values.back(),2)
        <<" raw_condition_ratio="<<a.values.back()/a.values.front()<<" reconstruction_relative_error="<<std::sqrt(error/energy(weakest))
        <<" raw_known_component_energy=1 gain_norm="<<std::sqrt(energy(std::span(h).first(m.taps)))
        <<" affine_coefficient_norm="<<std::sqrt(energy(std::span(h).subspan(m.taps)))
        <<" slope_per_input_tick_norm="<<std::sqrt(energy(std::span(h).subspan(m.taps)))/m.scale
        <<" first_delay_ticks="<<m.first_delay+selected_first*.5*profile.sample_rate/profile.symbol_rate
        <<" last_delay_ticks="<<m.first_delay+(selected_first+selected_taps-1)*.5*profile.sample_rate/profile.symbol_rate
        <<" support_ms="<<(selected_taps-1)*.5/profile.symbol_rate*1000.
        <<" historical_declaration_ms=2.7 operating_qualification=0\n";
    for(std::size_t tap=0;tap<m.taps;++tap)
        std::cout<<"theoretical_coefficient tap="<<tap<<" static="<<h[tap]
            <<" affine="<<h[tap+m.taps]<<'\n';
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
