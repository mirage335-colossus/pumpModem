// Bounded finite-matrix discriminator for the canonical Local FIR word score.
// No transmitter, PCM, channel realization, receiver, or FEC is invoked.
// The analytic remainder concerns the ideal finite cached linear builder.
// Native FFT/factor rounding is measured here, not certified by this probe.
#include "../../src/fast/ssb_local_fir.cpp"
#include "historical_v6_references.hpp"
#include "datapump/fast/preset.hpp"
#include "datapump/fast/channel_assumptions.hpp"
#include <openssl/evp.h>
#include <bit>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <tuple>
#if defined(__unix__) || defined(__APPLE__)
#include <sys/resource.h>
#endif

using namespace datapump::fast;
using namespace datapump::fast::detail;
namespace {
std::size_t assertions=0;
struct WorkCounts {
    std::size_t native_matrices=0,pulse_caches=0,factors=0,reference_factors=0,covariance_products=0,diagnostic_products=0;
    std::size_t model_coefficient_rhs=0,validation_coefficient_rhs=0;
};
WorkCounts work;
void require(bool yes,const char* what) {++assertions;if(!yes)throw std::runtime_error(what);}
double norm(std::span<const C> x) {return std::sqrt(power(x));}
std::vector<C> column(std::span<const C> a,std::size_t rows,std::size_t columns,std::size_t j) {
    std::vector<C> out(rows);for(std::size_t i=0;i<rows;++i)out[i]=a[i*columns+j];return out;
}
void append(std::vector<unsigned char>& out,std::uint64_t bits) {
    for(unsigned i=0;i<8;++i)out.push_back(static_cast<unsigned char>(bits>>(8*i)));
}
void append(std::vector<unsigned char>& out,double value) {append(out,std::bit_cast<std::uint64_t>(value));}
std::string sha256(std::span<const unsigned char> bytes) {
    std::array<unsigned char,32> hash{};unsigned size=0;
    require(EVP_Digest(bytes.data(),bytes.size(),hash.data(),&size,EVP_sha256(),nullptr)==1&&size==32,
        "Input SHA-256 failed");
    std::ostringstream out;out<<std::hex<<std::setfill('0');
    for(auto byte:hash)out<<std::setw(2)<<unsigned(byte);
    return out.str();
}

struct Matrix {
    std::size_t rows=0,columns=0,source_columns=0,first_symbol=0;
    std::vector<C> a,a1,s,s1;
    // Frequency-independent geometric support; center-frequency zeros do not
    // remove a possible remainder contribution.
    std::size_t active_unknown=0;
    std::vector<double> active_public_weight;
    double first_tick=0.,stride=0.,frequency=0.,ridge=0.;
};

struct Fixture {
    Profile p=resolve_snr_preset(Channel::acoustic_short,-3.,{}).profile;
    SingleCarrierSchedule schedule{p};
    SsbFrontendGeometry frontend=make_ssb_frontend_geometry(p.sample_rate,p.carrier_hz,880.,8);
    SsbPulse pulse{p,frontend};
    Geometry geometry{frontend.radius(),frontend.decimation,frontend.radius(),p.symbol_rate/p.sample_rate,
        single_carrier_pulse_radius(p),0.};
    double clock=100e-6,offset=.37,gain=1.;
    std::size_t first=schedule.training_count+schedule.total_interval_symbols(1),end=first+16;
    double ridge=0.,kernel_second_bound=0.,holdout_nmse=0.,tx_grid_max=0.;

    explicit Fixture(double nmse=.001):holdout_nmse(nmse) {
        require(p.modulation==ModulationFamily::qam&&!p.acoustic_ofdm&&p.sample_rate==48000&&
            p.symbol_rate==1000.&&p.constellation==4&&p.carrier_hz==1800.&&p.rolloff==.20&&
            schedule.marker_span==192&&schedule.pilot_count==16&&frontend.decimation==8&&
            frontend.taps.size()==513,"Current clean short-profile matrix fixture changed");
        // Same signal calibration and regularizer formula as the native lock.
        const auto signal_power=gain*gain*p.amplitude*p.amplitude;
        ridge=signal_power*std::max(.001,holdout_nmse/(geometry.beta*geometry.stride));
        const RrcPulseTable tx(p.rolloff,geometry.radius);
        double maximum=0.;
        const auto half=static_cast<std::ptrdiff_t>(std::ceil(tx.radius()*SsbPulseCache::samples_per_symbol));
        for(auto i=-half;i<=half;++i)
            maximum=std::max(maximum,std::abs(tx(double(i)/SsbPulseCache::samples_per_symbol)));
        tx_grid_max=maximum;
        long double second=0.;
        const auto radius=static_cast<std::ptrdiff_t>(frontend.radius());
        for(auto k=-radius;k<=radius;++k)
            second+=std::abs(frontend.taps[static_cast<std::size_t>(k+radius)])*double(k)*double(k);
        const auto kappa=2.*std::numbers::pi/p.sample_rate;
        // The L1 sums of both FIR deposition and final cubic interpolation
        // weights are 1+u(1-u)<=5/4. Amplitude and bridge gain occur once.
        kernel_second_bound=kappa*kappa*double(second)*maximum*p.amplitude*std::abs(gain)*25./16.;
    }
    Grid grid(double frequency) const {
        ++work.pulse_caches;
        return {0.,1,clock,offset,0.,
            std::make_shared<const SsbPulseCache>(pulse.make_cache(clock,frequency))};
    }
    std::optional<C> word(std::size_t symbol) const {
        if(symbol<first||symbol>=end)return {};
        return fast_historical::position(schedule,1,symbol-first).known_value;
    }
    Matrix matrix(double frequency) const {
        ++work.native_matrices;
        const auto g=grid(frequency);const auto range=geometry.range(g,first,end);
        std::vector<C> data((range.past_last-range.first)/geometry.stride);
        const auto basis=make_basis(geometry,g,{range.first,geometry.stride,data},range,{});
        require(bool(basis),"Native finite word basis unavailable");
        const auto labels=make_labels(*basis,[&](auto k){return word(k);});
        Matrix m;m.rows=data.size();m.columns=labels.count;m.source_columns=basis->columns;
        m.first_symbol=basis->first_symbol;m.first_tick=basis->first_tick;m.stride=basis->stride;
        m.frequency=frequency;m.ridge=ridge;
        m.a.resize(m.rows*m.columns);m.a1.resize(m.a.size());m.s.resize(m.rows);m.s1.resize(m.rows);
        m.active_public_weight.resize(m.rows);
        Gains gains{},slopes{};gains[0]=gain;
        std::vector<C> coefficients(basis->columns);
        const C derivative{0.,-2.*std::numbers::pi/p.sample_rate};
        for(std::size_t r=0;r<m.rows;++r) {
            require(coefficient_row(*basis,r,gains,slopes,0,coefficients),"Native static row unavailable");
            const auto x=geometry.symbol(g,basis->tick(r))-basis->first_symbol;
            for(std::size_t k=0;k<basis->columns;++k) {
                const auto value=coefficients[k];
                const auto d1=gain*derivative*basis->at(r,k,0).moment;
                const auto active=std::abs(x-double(k))<=g.pulse->support_symbols();
                if(const auto known=labels.known[k]) {
                    m.s[r]+=value* *known;m.s1[r]+=d1* *known;
                    if(active)m.active_public_weight[r]+=std::abs(*known);
                } else {
                    const auto j=static_cast<std::size_t>(labels.unknown_index(k));
                    m.a[r*m.columns+j]=value;m.a1[r*m.columns+j]=d1;
                    m.active_unknown+=active;
                }
            }
        }
        return m;
    }
    WordScore native_score(double frequency,std::span<const C> data) const {
        const auto g=grid(frequency);const auto range=geometry.range(g,first,end);
        const auto basis=make_basis(geometry,g,{range.first,geometry.stride,data},range,{});
        require(bool(basis),"Native score basis unavailable");
        const auto labels=make_labels(*basis,[&](auto k){return word(k);});
        Knot left{basis->first_tick,{}};left.gains[0]=gain;
        auto right=left;right.tick+=1.;std::size_t workspace=0;
        const auto score=score_word(*basis,labels,Bridge(left,right),[&](auto k){return word(k);},
            ridge,0.,{},workspace);
        require(bool(score),"Native score unavailable");return *score;
    }
};

Projection factor(const Matrix& m) {
    ++work.factors;
    Projection p(m.rows,m.columns,m.ridge,true);p.columns=m.a;
    require(p.prepare({}),"Native ridge factor failed");
    return p;
}
Projection row_factor(const Matrix& m) {
    ++work.factors;
    const auto count=std::max(m.columns,m.rows+1);
    Projection p(m.rows,count,m.ridge,true);
    for(std::size_t r=0;r<m.rows;++r)for(std::size_t j=0;j<m.columns;++j)
        p.columns[r*count+j]=m.a[r*m.columns+j];
    require(p.prepare({})&&p.dual,"Native row-sized ridge factor failed");
    return p;
}
std::vector<C> whiten(const Projection& p,std::span<const C> x) {
    auto out=p.eliminate(x,{});require(bool(out),"Native ridge whitening failed");return std::move(*out);
}
double quality(const Projection& p,std::span<const C> s,std::span<const C> y) {
    const auto a=whiten(p,s),b=whiten(p,y);
    return std::clamp(std::norm(inner(a,b))/(power(a)*power(b)),0.,1.);
}
std::string input_hash(const Matrix& m) {
    std::vector<unsigned char> bytes;
    append(bytes,std::uint64_t(m.rows));append(bytes,std::uint64_t(m.columns));
    append(bytes,std::uint64_t(m.first_symbol));append(bytes,m.first_tick);append(bytes,m.stride);
    append(bytes,m.frequency);append(bytes,m.ridge);
    for(const auto* v:{&m.a,&m.a1,&m.s,&m.s1})for(auto z:*v){append(bytes,z.real());append(bytes,z.imag());}
    return sha256(bytes);
}

struct Sensitivity {
    // Norm of d(AA*) after R0^{-1/2} congruence, plus ||R0^{-1/2}A1||.
    double covariance_derivative=0.,a1=0.,s1=0.,raw_s1=0.,condition_upper=0.;
    double covariance_spectral_estimate=0.;
};
Sensitivity sensitivity(const Matrix& m,const Projection& p) {
    // The augmented primal whitening is an isometry times P0^(1/2).
    // Its extra rows change neither the nonzero singular values nor η.
    const auto metric_rows=whiten(p,m.s).size();
    std::vector<C> b0(metric_rows*m.columns),b1(b0.size());
    const auto scale=1./std::sqrt(m.ridge);
    for(std::size_t j=0;j<m.columns;++j) {
        const auto x=whiten(p,column(m.a,m.rows,m.columns,j));
        const auto y=whiten(p,column(m.a1,m.rows,m.columns,j));
        for(std::size_t r=0;r<metric_rows;++r) {
            b0[r*m.columns+j]=scale*x[r];b1[r*m.columns+j]=scale*y[r];
        }
    }
    double maximum_row_sum=0.;std::vector<C> covariance(metric_rows*metric_rows);
    for(std::size_t r=0;r<metric_rows;++r) {
        double row_sum=0.;
        for(std::size_t s=0;s<metric_rows;++s) {
            C value{};
            for(std::size_t j=0;j<m.columns;++j)
                value+=b1[r*m.columns+j]*std::conj(b0[s*m.columns+j])+
                    b0[r*m.columns+j]*std::conj(b1[s*m.columns+j]);
            covariance[r*metric_rows+s]=value;row_sum+=std::abs(value);
        }
        maximum_row_sum=std::max(maximum_row_sum,row_sum);
    }
    // A numerical power estimate separates a loose safe row/Frobenius norm
    // from actual matrix sensitivity. It is not used as the theorem bound.
    std::vector<C> v(metric_rows),w(metric_rows);double estimate=0.;
    for(std::size_t i=0;i<metric_rows;++i)v[i]={1.+double(i%7),double(i%3)-1.};
    for(unsigned iteration=0;iteration<48;++iteration) {
        const auto scale=norm(v);if(!(scale>0.))break;
        for(auto& x:v)x/=scale;
        std::fill(w.begin(),w.end(),C{});
        for(std::size_t i=0;i<metric_rows;++i)for(std::size_t j=0;j<metric_rows;++j)
            w[i]+=covariance[i*metric_rows+j]*v[j];
        estimate=norm(w);v.swap(w);
    }
    const auto safe=std::min(maximum_row_sum,norm(covariance));
    return {safe,norm(b1),norm(whiten(p,m.s1)),norm(m.s1),1.+power(m.a)/m.ridge,estimate};
}

void verify_ridge_metric(const Matrix& m,const Projection& actual,std::span<const C> y) {
    Projection primal(m.rows,m.columns,m.ridge,false);primal.columns=m.a;
    require(primal.prepare({}),"Independent primal factor failed");
    // Appending exact-zero source columns leaves AA* unchanged, and forces
    // the production dual implementation even when this actual word is tall.
    const auto padded_columns=std::max(m.columns,m.rows+1);
    Projection dual(m.rows,padded_columns,m.ridge,true);
    for(std::size_t i=0;i<m.rows;++i)for(std::size_t j=0;j<m.columns;++j)
        dual.columns[i*padded_columns+j]=m.a[i*m.columns+j];
    require(dual.prepare({})&&dual.dual,"Independent dual factor failed");
    const auto ps=whiten(primal,m.s),py=whiten(primal,y);
    const auto ds=whiten(dual,m.s),dy=whiten(dual,y);
    const auto as=whiten(actual,m.s),ay=whiten(actual,y);
    const auto close=[](C a,C b) {return std::abs(a-b)<=2e-8*std::max({1.,std::abs(a),std::abs(b)});};
    require(close(inner(ps,py),inner(ds,dy))&&close(inner(ps,py),inner(as,ay))&&
        close(power(ps),power(ds))&&close(power(py),power(dy)),"Primal/dual ridge inner products differ");
    const auto coefficients=primal.solve(y,{});require(bool(coefficients),"Native normal equation solve failed");
    std::vector<C> residual(y.begin(),y.end());
    for(std::size_t i=0;i<m.rows;++i)for(std::size_t j=0;j<m.columns;++j)
        residual[i]-=m.a[i*m.columns+j]*(*coefficients)[j];
    require(close(inner(m.s,residual),inner(ps,py))&&close(inner(y,residual),power(py)),
        "Augmented ridge metric differs from v*P0w");
}

struct Cell {bool resolved=false;double eta=0.,alpha=0.,beta=0.,quality_upper=1.,retained_lower=0.;};
Cell cell_bound(const Fixture& f,const Matrix& m,const Projection& p,const Sensitivity& d,
    std::span<const C> y,double half_width) {
    const auto h=half_width;
    const auto a=norm(whiten(p,m.s)),b=norm(whiten(p,y));
    const auto tail=.5*h*h*f.kernel_second_bound;
    const auto r=tail*std::sqrt(double(m.active_unknown))/std::sqrt(m.ridge);
    Cell c;c.eta=h*d.covariance_derivative+h*h*d.a1*d.a1+
        2.*(1.+h*d.a1)*r+r*r;
    double public_sum=0.;for(auto w:m.active_public_weight)public_sum+=w*w;
    const auto s_tail=tail*std::sqrt(public_sum);
    c.alpha=h*d.s1+s_tail;
    const auto midpoint=m.first_tick+.5*double(m.rows-1)*m.stride;
    const auto kappa=2.*std::numbers::pi/f.p.sample_rate;
    std::vector<C> y1(m.rows);long double tail_squared=0.;
    for(std::size_t rindex=0;rindex<m.rows;++rindex) {
        const auto t=m.first_tick+rindex*m.stride-midpoint;
        y1[rindex]=C{0.,-kappa*t}*y[rindex];
        const auto e=.5*h*h*kappa*kappa*t*t*std::abs(y[rindex]);tail_squared+=e*e;
    }
    c.beta=h*norm(whiten(p,y1))+std::sqrt(double(tail_squared));
    if(!(c.eta<1.&&c.alpha<a&&c.beta<b))return c;
    const auto cosine=std::sqrt(quality(p,m.s,y));
    const auto angle=std::max(0.,std::acos(cosine)-std::asin(c.alpha/a)-std::asin(c.beta/b));
    const auto perturbed=std::cos(angle);
    const auto upper=(perturbed+c.eta)/(1.+c.eta*perturbed);
    c.quality_upper=std::min(1.,upper*upper);
    const auto raw_upper=norm(m.s)+h*d.raw_s1+s_tail;
    c.retained_lower=(a-c.alpha)*(a-c.alpha)/((1.+c.eta)*raw_upper*raw_upper);
    c.resolved=c.retained_lower>=.05;return c;
}

std::vector<C> rotate(const Matrix& m,std::span<const C> y,double delta,double input_rate) {
    std::vector<C> out(y.begin(),y.end());
    const auto midpoint=m.first_tick+.5*double(m.rows-1)*m.stride;
    for(std::size_t r=0;r<m.rows;++r)
        out[r]*=std::polar(1.,-2.*std::numbers::pi*delta*(m.first_tick+r*m.stride-midpoint)/input_rate);
    return out;
}

struct RemainderAudit {std::size_t comparisons=0;double a_ratio=0.,s_ratio=0.,y_ratio=0.;};
void audit_remainders(const Fixture& f,const Matrix& center,const Matrix& trial,
    std::span<const C> y,std::span<const C> trial_y,double delta,RemainderAudit& audit) {
    require(center.rows==trial.rows&&center.columns==trial.columns&&
        center.first_symbol==trial.first_symbol&&center.active_unknown==trial.active_unknown,
        "A frequency move changed fixed row/source geometry");
    const auto tail=.5*delta*delta*f.kernel_second_bound;
    double a_error_squared=0.,s_error_squared=0.,y_error_squared=0.,public_weights_squared=0.;
    for(std::size_t i=0;i<center.a.size();++i)
        a_error_squared+=std::norm(trial.a[i]-center.a[i]-delta*center.a1[i]);
    const auto midpoint=center.first_tick+.5*double(center.rows-1)*center.stride;
    const auto kappa=2.*std::numbers::pi/f.p.sample_rate;double y_tail_squared=0.;
    for(std::size_t r=0;r<center.rows;++r) {
        s_error_squared+=std::norm(trial.s[r]-center.s[r]-delta*center.s1[r]);
        const auto t=center.first_tick+r*center.stride-midpoint;
        const auto y1=C{0.,-kappa*t}*y[r];
        y_error_squared+=std::norm(trial_y[r]-y[r]-delta*y1);
        const auto y_tail=.5*delta*delta*kappa*kappa*t*t*std::abs(y[r]);
        y_tail_squared+=y_tail*y_tail;
        public_weights_squared+=center.active_public_weight[r]*center.active_public_weight[r];
    }
    const auto a_bound=tail*std::sqrt(double(center.active_unknown));
    const auto s_bound=tail*std::sqrt(public_weights_squared);
    const auto y_bound=std::sqrt(y_tail_squared);
    // These tolerances check actual floating-point outputs against the ideal
    // finite-builder inequalities; they are NOT a certified numerical budget.
    const auto guard=2e-11*std::max({1.,norm(center.a),norm(center.s),norm(y)});
    require(std::sqrt(a_error_squared)<=a_bound+guard,"Native A Taylor remainder exceeded ideal-builder envelope");
    require(std::sqrt(s_error_squared)<=s_bound+guard,"Native s Taylor remainder exceeded ideal-builder envelope");
    require(std::sqrt(y_error_squared)<=y_bound+guard,"Native y Taylor remainder exceeded carrier envelope");
    audit.comparisons+=3;
    if(a_bound>0.)audit.a_ratio=std::max(audit.a_ratio,std::sqrt(a_error_squared)/a_bound);
    if(s_bound>0.)audit.s_ratio=std::max(audit.s_ratio,std::sqrt(s_error_squared)/s_bound);
    if(y_bound>0.)audit.y_ratio=std::max(audit.y_ratio,std::sqrt(y_error_squared)/y_bound);
}

void actual_hull_motion(const Fixture& f) {
    const auto admission=receiver_assumption_bounds(f.p,{});
    const auto half=admission.admitted.frequency_hz;
    require(std::isfinite(half)&&half>0.&&half<=500.,"Unexpected native absolute CFO admission");
    // This is a finite sensitivity diagnostic, NOT a continuum enclosure.
    // Its point locations come from the actual public admission, not a fitted
    // carrier atom. Every point uses ONE common metric at absolute CFO zero.
    const auto center=f.matrix(0.);const auto p=factor(center);
    const auto metric_rows=whiten(p,center.s).size();
    const auto scale=1./std::sqrt(center.ridge);
    std::vector<C> b0(metric_rows*center.columns);
    for(std::size_t j=0;j<center.columns;++j) {
        const auto v=whiten(p,column(center.a,center.rows,center.columns,j));
        for(std::size_t r=0;r<metric_rows;++r)b0[r*center.columns+j]=scale*v[r];
    }
    std::cout<<"absolute_hull requested_half_hz="<<admission.requested.frequency_hz
        <<" admitted_low_hz="<<-half<<" admitted_high_hz="<<half
        <<" holdout_nmse="<<f.holdout_nmse<<" ridge="<<center.ridge
        <<" metric_anchor_hz=0 frequency_point_count=5 frequency_continuum_covered=0"
        <<" anchor_input_sha256="<<input_hash(center)<<'\n';
    for(const auto fraction:{-1.,-.5,0.,.5,1.}) {
        const auto frequency=fraction*half;const auto trial=f.matrix(frequency);
        require(trial.rows==center.rows&&trial.columns==center.columns&&
            trial.first_symbol==center.first_symbol,"Actual CFO hull changed fixed geometry");
        std::vector<C> b(metric_rows*center.columns),raw_difference(trial.a.size());
        for(std::size_t i=0;i<raw_difference.size();++i)raw_difference[i]=trial.a[i]-center.a[i];
        for(std::size_t j=0;j<center.columns;++j) {
            const auto v=whiten(p,column(trial.a,trial.rows,trial.columns,j));
            for(std::size_t r=0;r<metric_rows;++r)b[r*center.columns+j]=scale*v[r];
        }
        long double frobenius_squared=0.;double row_sum_max=0.;
        for(std::size_t r=0;r<metric_rows;++r) {
            double row_sum=0.;
            for(std::size_t s=0;s<metric_rows;++s) {
                C delta{};
                for(std::size_t j=0;j<center.columns;++j)
                    delta+=b[r*center.columns+j]*std::conj(b[s*center.columns+j])-
                        b0[r*center.columns+j]*std::conj(b0[s*center.columns+j]);
                row_sum+=std::abs(delta);frobenius_squared+=std::norm(delta);
            }
            row_sum_max=std::max(row_sum_max,row_sum);
        }
        std::vector<C> ds(center.rows);for(std::size_t r=0;r<center.rows;++r)ds[r]=trial.s[r]-center.s[r];
        const auto raw_e=norm(raw_difference)*scale;
        std::cout<<"hull_point frequency_hz="<<frequency
            <<" exact_matrix_relative_eta_upper="<<std::min(row_sum_max,std::sqrt(double(frobenius_squared)))
            <<" raw_E_over_sqrt_ridge="<<raw_e<<" raw_E_eta_upper="<<2*raw_e+raw_e*raw_e
            <<" template_change_metric="<<norm(whiten(p,ds))
            <<" trial_input_sha256="<<input_hash(trial)<<'\n';
    }
}

// A fixed-metric frequency chart. The nuisance polynomial is discarded once
// its uniform metric-motion bound is formed; no factor is made at fine cells.
struct PreparationStages {
    double reference=0.,factor=0.,nodes=0.,dct=0.,reference_whitening=0.,nuisance_whitening=0.,
        raw_tail=0.,public_whitening=0.,covariance=0.;
    PreparationStages& operator+=(const PreparationStages& b) {
        reference+=b.reference;factor+=b.factor;nodes+=b.nodes;dct+=b.dct;
        reference_whitening+=b.reference_whitening;nuisance_whitening+=b.nuisance_whitening;
        raw_tail+=b.raw_tail;public_whitening+=b.public_whitening;covariance+=b.covariance;
        return *this;
    }
    double sum() const {return reference+factor+nodes+dct+reference_whitening+nuisance_whitening+
        raw_tail+public_whitening+covariance;}
};
struct Chart {
    double low=0.,high=0.,anchor=0.,eta=0.,e=0.,kernel_error=0.,s_error=0.;
    double metric_s_second=0.,raw_s_second=0.;
    double covariance_polynomial_upper=0.,covariance_tail_upper=0.,preparation_seconds=0.;
    PreparationStages stages;
    Matrix reference;
    Projection metric;
    std::vector<std::vector<C>> s,metric_s;
    Chart(double lo,double hi,Matrix m,Projection p)
        :low(lo),high(hi),anchor(.5*(lo+hi)),reference(std::move(m)),metric(std::move(p)) {}
};
struct PolynomialValue {std::vector<C> value,derivative;};
PolynomialValue polynomial(const std::vector<std::vector<C>>& coefficients,double u,double half_width) {
    PolynomialValue out;out.value.resize(coefficients.front().size());out.derivative.resize(out.value.size());
    double previous=1.,current=u,previous_d=0.,current_d=1.;
    for(std::size_t k=0;k<coefficients.size();++k) {
        const auto t=k==0?1.:current;const auto d=k==0?0.:current_d;
        for(std::size_t r=0;r<out.value.size();++r) {
            out.value[r]+=t*coefficients[k][r];out.derivative[r]+=(d/half_width)*coefficients[k][r];
        }
        if(k) {
            const auto next=2*u*current-previous,next_d=2*current+2*u*current_d-previous_d;
            previous=current;current=next;previous_d=current_d;current_d=next_d;
        }
    }
    return out;
}
double chebyshev_kernel_error(const Fixture& f,double half_width,unsigned degree) {
    const auto order=degree+1;long double sum=0.,factorial=1.;
    for(unsigned k=2;k<=order;++k)factorial*=k;
    const auto radius=static_cast<std::ptrdiff_t>(f.frontend.radius());
    for(auto k=-radius;k<=radius;++k) {
        const auto phase=2.L*std::numbers::pi_v<long double>*half_width*std::abs(k)/f.p.sample_rate;
        sum+=std::abs(f.frontend.taps[static_cast<std::size_t>(k+radius)])*std::pow(phase,order);
    }
    return double(f.p.amplitude*std::abs(f.gain)*f.tx_grid_max*25.L/16*sum/
        (std::exp2(static_cast<long double>(degree))*factorial));
}

struct PulsePolynomial {
    Matrix layout;
    double half_width=0.,kernel_error=0.,preparation_seconds=0.;
    std::vector<std::vector<C>> a,s;
    Matrix at(double frequency,double ridge) const {
        auto out=layout;
        const auto pa=polynomial(a,frequency/half_width,half_width);
        const auto ps=polynomial(s,frequency/half_width,half_width);
        out.a=pa.value;out.a1=pa.derivative;out.s=ps.value;out.s1=ps.derivative;
        out.frequency=frequency;out.ridge=ridge;return out;
    }
};
PulsePolynomial pulse_polynomial(const Fixture& f,double half_width,unsigned degree) {
    const auto began=std::chrono::steady_clock::now();const auto before=work;
    PulsePolynomial out;out.layout=f.matrix(0.);out.half_width=half_width;
    out.kernel_error=chebyshev_kernel_error(f,half_width,degree);
    const auto count=degree+1;
    std::vector<Matrix> nodes;nodes.reserve(count);std::vector<double> angles(count);
    for(unsigned j=0;j<count;++j) {
        angles[j]=std::numbers::pi*(double(j)+.5)/count;
        nodes.push_back(f.matrix(half_width*std::cos(angles[j])));
        require(nodes.back().rows==out.layout.rows&&nodes.back().columns==out.layout.columns&&
            nodes.back().first_symbol==out.layout.first_symbol,"Global pulse polynomial changed geometry");
    }
    const auto native_nodes_seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-began).count();
    const auto dct_start=std::chrono::steady_clock::now();
    out.a.resize(count);out.s.resize(count);
    for(unsigned k=0;k<count;++k) {
        out.a[k].resize(out.layout.a.size());out.s[k].resize(out.layout.s.size());
        for(unsigned j=0;j<count;++j) {
            const auto weight=(k?2.:1.)/count*std::cos(k*angles[j]);
            for(std::size_t i=0;i<out.a[k].size();++i)out.a[k][i]+=weight*nodes[j].a[i];
            for(std::size_t r=0;r<out.s[k].size();++r)out.s[k][r]+=weight*nodes[j].s[r];
        }
    }
    out.preparation_seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-began).count();
    std::cout<<"global_pulse_polynomial half_width_hz="<<half_width<<" degree="<<degree
        <<" native_nodes="<<count<<" kernel_error="<<out.kernel_error
        <<" native_matrix_calls_including_layout="<<work.native_matrices-before.native_matrices
        <<" native_pulse_cache_calls_including_layout="<<work.pulse_caches-before.pulse_caches
        <<" native_nodes_seconds_including_layout="<<native_nodes_seconds
        <<" global_coefficient_dct_seconds="<<std::chrono::duration<double>(
            std::chrono::steady_clock::now()-dct_start).count()
        <<" preparation_seconds="<<out.preparation_seconds
        <<" arithmetic_certificate=ideal_builder_only\n";
    return out;
}
double hermitian_norm_upper(std::span<const C> matrix,std::size_t n) {
    std::vector<C> symmetric(matrix.begin(),matrix.end());
    for(std::size_t r=0;r<n;++r)for(std::size_t s=r;s<n;++s) {
        const auto value=r==s?C{matrix[r*n+r].real(),0.}:
            .5*(matrix[r*n+s]+std::conj(matrix[s*n+r]));
        symmetric[r*n+s]=value;symmetric[s*n+r]=std::conj(value);
    }
    double row_max=0.;long double square=0.,antisymmetric_square=0.;
    for(std::size_t r=0;r<n;++r) {
        double row=0.;for(std::size_t s=0;s<n;++s) {
            row+=std::abs(symmetric[r*n+s]);square+=std::norm(symmetric[r*n+s]);
            antisymmetric_square+=std::norm(matrix[r*n+s]-symmetric[r*n+s]);
        }
        row_max=std::max(row_max,row);
    }
    return std::min(row_max,std::sqrt(double(square)))+std::sqrt(double(antisymmetric_square));
}
double covariance_polynomial_bound(const std::vector<std::vector<C>>& b,
    std::span<const C> reference,std::size_t rows,std::size_t columns) {
    const auto count=2*b.size()-1;
    std::vector<std::vector<C>> nodes(count);std::vector<double> angles(count);
    std::vector<C> reference_gram(rows*rows);
    for(std::size_t r=0;r<rows;++r)for(std::size_t s=0;s<rows;++s)
        for(std::size_t k=0;k<columns;++k)
            reference_gram[r*rows+s]+=reference[r*columns+k]*std::conj(reference[s*columns+k]);
    work.covariance_products+=count+1;
    for(std::size_t j=0;j<count;++j) {
        angles[j]=std::numbers::pi*(double(j)+.5)/count;
        const auto value=polynomial(b,std::cos(angles[j]),1.);
        nodes[j].resize(rows*rows);
        for(std::size_t r=0;r<rows;++r)for(std::size_t s=0;s<rows;++s) {
            C h{};
            for(std::size_t k=0;k<columns;++k)
                h+=value.value[r*columns+k]*std::conj(value.value[s*columns+k]);
            nodes[j][r*rows+s]=h-reference_gram[r*rows+s];
        }
    }
    double result=0.;
    for(std::size_t k=0;k<count;++k) {
        std::vector<C> coefficient(rows*rows);
        for(std::size_t j=0;j<count;++j) {
            const auto weight=(k?2.:1.)/count*std::cos(k*angles[j]);
            for(std::size_t i=0;i<coefficient.size();++i)coefficient[i]+=weight*nodes[j][i];
        }
        result+=hermitian_norm_upper(coefficient,rows);
    }
    return result;
}

Chart make_chart(const Fixture& f,double low,double high,unsigned degree,
    const PulsePolynomial* global=nullptr,bool covariance=false,bool raw_tail=false) {
    const auto began=std::chrono::steady_clock::now();
    require(low<high&&degree>0&&degree<=32,"Invalid bounded Chebyshev chart");
    require(!raw_tail||covariance,"Raw discarded-tail mode requires the covariance bound");
    const auto anchor=.5*(low+high),half=.5*(high-low);
    const auto reference_start=std::chrono::steady_clock::now();
    auto reference=global?global->at(anchor,f.ridge):f.matrix(anchor);
    const auto reference_seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-reference_start).count();
    ++work.reference_factors;
    const auto factor_start=std::chrono::steady_clock::now();
    auto p=covariance?row_factor(reference):factor(reference);
    const auto factor_seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-factor_start).count();
    Chart chart(low,high,std::move(reference),std::move(p));
    chart.stages.reference=reference_seconds;chart.stages.factor=factor_seconds;
    chart.kernel_error=global?global->kernel_error:chebyshev_kernel_error(f,half,degree);
    const auto count=degree+1;
    const auto nodes_start=std::chrono::steady_clock::now();
    std::vector<Matrix> nodes;nodes.reserve(count);std::vector<double> angles(count);
    for(unsigned j=0;j<count;++j) {
        angles[j]=std::numbers::pi*(double(j)+.5)/count;
        const auto frequency=anchor+half*std::cos(angles[j]);
        nodes.push_back(global?global->at(frequency,f.ridge):f.matrix(frequency));
        require(nodes.back().rows==chart.reference.rows&&nodes.back().columns==chart.reference.columns&&
            nodes.back().first_symbol==chart.reference.first_symbol,"Chart changed fixed source geometry");
    }
    chart.stages.nodes=std::chrono::duration<double>(std::chrono::steady_clock::now()-nodes_start).count();
    chart.s.resize(count);chart.metric_s.resize(count);
    std::vector<std::vector<C>> polynomial_a(count);
    const auto reference_whitening_start=std::chrono::steady_clock::now();
    const auto metric_rows=whiten(chart.metric,chart.reference.s).size();
    std::vector<C> reference_b(metric_rows*chart.reference.columns);
    for(std::size_t j=0;j<chart.reference.columns;++j) {
        const auto w=whiten(chart.metric,column(chart.reference.a,chart.reference.rows,chart.reference.columns,j));
        for(std::size_t r=0;r<metric_rows;++r)
            reference_b[r*chart.reference.columns+j]=w[r]/std::sqrt(chart.reference.ridge);
    }
    chart.stages.reference_whitening=std::chrono::duration<double>(
        std::chrono::steady_clock::now()-reference_whitening_start).count();
    constexpr unsigned retained_degree=6;
    std::vector<std::vector<C>> low_b(std::min(retained_degree,degree)+1);
    for(auto& b:low_b)b.resize(reference_b.size());
    double coefficient_motion=0.,discarded_motion=0.;std::vector<double> coefficient_bounds(count);
    for(unsigned k=0;k<count;++k) {
        const auto dct_start=std::chrono::steady_clock::now();
        std::vector<C> a(chart.reference.a.size());chart.s[k].resize(chart.reference.rows);
        for(unsigned j=0;j<count;++j) {
            const auto weight=(k?2.:1.)/count*std::cos(k*angles[j]);
            for(std::size_t i=0;i<a.size();++i)a[i]+=weight*nodes[j].a[i];
            for(std::size_t r=0;r<chart.reference.rows;++r)chart.s[k][r]+=weight*nodes[j].s[r];
        }
        polynomial_a[k]=a;
        if(k==0)for(std::size_t i=0;i<a.size();++i)a[i]-=chart.reference.a[i];
        chart.stages.dct+=std::chrono::duration<double>(std::chrono::steady_clock::now()-dct_start).count();
        double coefficient_norm=0.;
        if(raw_tail&&k>=low_b.size()) {
            const auto tail_start=std::chrono::steady_clock::now();
            // R0>=lambda I, so this is a rigorous (possibly looser) bound
            // without a numerical solve for any discarded coefficient.
            coefficient_norm=norm(a)/std::sqrt(chart.reference.ridge);
            chart.stages.raw_tail+=std::chrono::duration<double>(std::chrono::steady_clock::now()-tail_start).count();
        } else {
            const auto whitening_start=std::chrono::steady_clock::now();
            long double coefficient_squared=0.;
            for(std::size_t j=0;j<chart.reference.columns;++j) {
                ++work.model_coefficient_rhs;
                const auto w=whiten(chart.metric,column(a,chart.reference.rows,chart.reference.columns,j));
                coefficient_squared+=power(w)/chart.reference.ridge;
                if(covariance&&k<low_b.size())for(std::size_t r=0;r<metric_rows;++r)
                    low_b[k][r*chart.reference.columns+j]=w[r]/std::sqrt(chart.reference.ridge)+
                        (k==0?reference_b[r*chart.reference.columns+j]:C{});
            }
            coefficient_norm=std::sqrt(double(coefficient_squared));
            chart.stages.nuisance_whitening+=std::chrono::duration<double>(
                std::chrono::steady_clock::now()-whitening_start).count();
        }
        coefficient_bounds[k]=coefficient_norm;
        coefficient_motion+=coefficient_norm;
        if(k>=low_b.size())discarded_motion+=coefficient_norm;
        const auto public_start=std::chrono::steady_clock::now();
        chart.metric_s[k]=whiten(chart.metric,chart.s[k]);
        const auto second=k<2?0.:double(k)*k*(double(k)*k-1.)/(3.*half*half);
        chart.metric_s_second+=second*norm(chart.metric_s[k]);
        chart.raw_s_second+=second*norm(chart.s[k]);
        chart.stages.public_whitening+=std::chrono::duration<double>(std::chrono::steady_clock::now()-public_start).count();
    }
    const auto matrix_tail=chart.kernel_error*std::sqrt(double(chart.reference.active_unknown));
    chart.e=coefficient_motion+matrix_tail/std::sqrt(chart.reference.ridge);
    chart.eta=2*chart.e+chart.e*chart.e;
    if(covariance) {
        const auto covariance_start=std::chrono::steady_clock::now();
        chart.covariance_polynomial_upper=covariance_polynomial_bound(low_b,reference_b,
            metric_rows,chart.reference.columns);
        const auto tail=discarded_motion+matrix_tail/std::sqrt(chart.reference.ridge);
        chart.covariance_tail_upper=2*std::sqrt(1+chart.covariance_polynomial_upper)*tail+tail*tail;
        chart.eta=chart.covariance_polynomial_upper+chart.covariance_tail_upper;
        chart.stages.covariance=std::chrono::duration<double>(std::chrono::steady_clock::now()-covariance_start).count();
    }
    double public_weight_squared=0.;
    for(auto weight:chart.reference.active_public_weight)public_weight_squared+=weight*weight;
    chart.s_error=chart.kernel_error*std::sqrt(public_weight_squared);
    chart.preparation_seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-began).count();
    double validated_discarded_motion=discarded_motion;
    if(raw_tail) {
        validated_discarded_motion=0.;
        // Deliberately AFTER the measured preparation interval. These solves
        // independently falsify the cheaper bound; they are not model work.
        for(std::size_t k=low_b.size();k<count;++k) {
            long double squared=0.;
            for(std::size_t j=0;j<chart.reference.columns;++j) {
                ++work.validation_coefficient_rhs;
                const auto w=whiten(chart.metric,column(polynomial_a[k],chart.reference.rows,chart.reference.columns,j));
                squared+=power(w)/chart.reference.ridge;
            }
            const auto actual=std::sqrt(double(squared));validated_discarded_motion+=actual;
            require(actual<=coefficient_bounds[k]+2e-9,"Raw discarded-tail norm missed native reference whitening");
        }
    }
    // Independent native point falsifiers of the polynomial interpolation
    // remainder. These run even when the metric chart is unresolved.
    double maximum_actual_e=0.;
    for(const auto u:{-1.,0.,1.}) {
        const auto trial=f.matrix(anchor+half*u);
        const auto ps=polynomial(chart.s,u,half),pa=polynomial(polynomial_a,u,half);
        std::vector<C> ds(trial.rows);for(std::size_t r=0;r<trial.rows;++r)ds[r]=trial.s[r]-ps.value[r];
        std::vector<C> da(trial.a.size()),motion(trial.a.size());
        for(std::size_t i=0;i<da.size();++i){da[i]=trial.a[i]-pa.value[i];motion[i]=trial.a[i]-chart.reference.a[i];}
        require(norm(ds)<=chart.s_error+2e-11,"Native s polynomial exceeded ideal Chebyshev remainder");
        require(norm(da)<=matrix_tail+2e-11,"Native A polynomial exceeded ideal Chebyshev remainder");
        long double actual_e_squared=0.;std::vector<C> e(metric_rows*trial.columns);
        for(std::size_t j=0;j<trial.columns;++j) {
            const auto w=whiten(chart.metric,column(motion,trial.rows,trial.columns,j));
            actual_e_squared+=power(w)/trial.ridge;
            for(std::size_t r=0;r<metric_rows;++r)e[r*trial.columns+j]=w[r]/std::sqrt(trial.ridge);
        }
        const auto actual_e=std::sqrt(double(actual_e_squared));
        maximum_actual_e=std::max(maximum_actual_e,actual_e);
        require(actual_e<=chart.e+2e-9,"Chart polynomial motion bound missed native whitened E");
        std::vector<C> h(metric_rows*metric_rows);long double h_frobenius_squared=0.;double h_row_max=0.;
        work.diagnostic_products+=3;
        for(std::size_t r=0;r<metric_rows;++r) {
            double row_sum=0.;
            for(std::size_t s=0;s<metric_rows;++s) {
                C value{};
                for(std::size_t j=0;j<trial.columns;++j) {
                    const auto br=reference_b[r*trial.columns+j],bs=reference_b[s*trial.columns+j];
                    const auto er=e[r*trial.columns+j],es=e[s*trial.columns+j];
                    value+=er*std::conj(bs)+br*std::conj(es)+er*std::conj(es);
                }
                h[r*metric_rows+s]=value;row_sum+=std::abs(value);h_frobenius_squared+=std::norm(value);
            }
            h_row_max=std::max(h_row_max,row_sum);
        }
        std::vector<C> v(metric_rows),w(metric_rows);double estimate=0.;
        for(std::size_t r=0;r<metric_rows;++r)v[r]={1.+double(r%7),double(r%3)-1.};
        for(unsigned iteration=0;iteration<48;++iteration) {
            const auto scale=norm(v);if(!(scale>0.))break;
            for(auto& value:v)value/=scale;
            std::fill(w.begin(),w.end(),C{});
            for(std::size_t r=0;r<metric_rows;++r)for(std::size_t s=0;s<metric_rows;++s)
                w[r]+=h[r*metric_rows+s]*v[s];
            estimate=norm(w);v.swap(w);
        }
        if(covariance)require(estimate<=chart.eta+2e-9,
            "Native relative covariance norm estimate falsified the uniform chart envelope");
        std::cout<<"chart_motion_point anchor_hz="<<anchor<<" frequency_hz="<<anchor+half*u
            <<" holdout_nmse="<<f.holdout_nmse<<" whitened_E="<<actual_e
            <<" direct_H_safe_upper="<<std::min(h_row_max,std::sqrt(double(h_frobenius_squared)))
            <<" direct_H_spectral_estimate="<<estimate
            <<" E_only_eta_upper="<<2*actual_e+actual_e*actual_e<<'\n';
    }
    std::cout<<"metric_chart low_hz="<<low<<" high_hz="<<high<<" anchor_hz="<<anchor
        <<" degree="<<degree<<" holdout_nmse="<<f.holdout_nmse
        <<" kernel_interpolation_error="<<chart.kernel_error<<" whitened_E_upper="<<chart.e
        <<" native_three_point_E_max="<<maximum_actual_e
        <<" relative_metric_eta_upper="<<chart.eta<<" template_error="<<chart.s_error
        <<" covariance_polynomial_upper="<<chart.covariance_polynomial_upper
        <<" covariance_tail_upper="<<chart.covariance_tail_upper
        <<" retained_B_degree="<<(covariance?retained_degree:0)
        <<" raw_discarded_tail="<<raw_tail<<" discarded_tail_bound="<<discarded_motion
        <<" validated_discarded_white_tail="<<validated_discarded_motion
        <<" whitened_A_coefficients="<<(raw_tail?low_b.size():count)
        <<" whitened_A_column_rhs="<<(raw_tail?low_b.size():count)*chart.reference.columns
        <<" reference_B_column_rhs="<<chart.reference.columns<<" whitened_public_coefficients="<<count
        <<" metric_rows="<<metric_rows<<" model_preparation_seconds="<<chart.preparation_seconds
        <<" input_sha256="<<input_hash(chart.reference)<<'\n';
    return chart;
}
Cell chart_cell(const Fixture& f,const Chart& chart,std::span<const C> input,double low,double high) {
    const auto center=.5*(low+high),half=.5*(high-low);
    const auto chart_half=.5*(chart.high-chart.low);
    const auto u=(center-chart.anchor)/chart_half;
    const auto s=polynomial(chart.s,u,chart_half),ms=polynomial(chart.metric_s,u,chart_half);
    const auto y=rotate(chart.reference,input,center,f.p.sample_rate),my=whiten(chart.metric,y);
    const auto a=norm(ms.value),b=norm(my);
    Cell cell;cell.eta=chart.eta;
    cell.alpha=half*norm(ms.derivative)+.5*half*half*chart.metric_s_second+chart.s_error;
    const auto midpoint=chart.reference.first_tick+.5*double(chart.reference.rows-1)*chart.reference.stride;
    const auto kappa=2.*std::numbers::pi/f.p.sample_rate;
    std::vector<C> y1(y.size());long double y_tail_squared=0.;
    for(std::size_t r=0;r<y.size();++r) {
        const auto t=chart.reference.first_tick+r*chart.reference.stride-midpoint;
        y1[r]=C{0.,-kappa*t}*y[r];
        const auto tail=.5*half*half*kappa*kappa*t*t*std::abs(y[r]);y_tail_squared+=tail*tail;
    }
    cell.beta=half*norm(whiten(chart.metric,y1))+std::sqrt(double(y_tail_squared));
    if(!(cell.eta<1.&&cell.alpha<a&&cell.beta<b))return cell;
    const auto cosine=std::clamp(std::abs(inner(ms.value,my))/(a*b),0.,1.);
    const auto angle=std::max(0.,std::acos(cosine)-std::asin(cell.alpha/a)-std::asin(cell.beta/b));
    const auto c=std::cos(angle),upper=(c+cell.eta)/(1.+cell.eta*c);
    cell.quality_upper=std::min(1.,upper*upper);
    const auto raw_upper=norm(s.value)+half*norm(s.derivative)+.5*half*half*chart.raw_s_second+chart.s_error;
    cell.retained_lower=(a-cell.alpha)*(a-cell.alpha)/((1.+cell.eta)*raw_upper*raw_upper);
    cell.resolved=cell.retained_lower>=.05;return cell;
}
bool chart_union(const Fixture& f,const PulsePolynomial* global=nullptr,bool covariance=false,bool raw_tail=false) {
    const auto began=std::chrono::steady_clock::now();const auto before=work;
    const auto F=receiver_assumption_bounds(f.p,{}).admitted.frequency_hz;
    const std::array<double,6> edges{-F,-.75*F,-.5*F,.5*F,.75*F,F};
    constexpr std::size_t maximum_splits=8;
    constexpr double metric_tightness_target=.25;
    std::vector<Chart> charts;charts.reserve(5+maximum_splits);
    std::size_t splits=0,exhausted=0;double model_preparation_seconds=0.;PreparationStages stages;
    if(global) {
        const auto tail=global->kernel_error*std::sqrt(double(global->layout.active_unknown))/std::sqrt(f.ridge);
        std::cout<<"global_model_tail holdout_nmse="<<f.holdout_nmse<<" whitened_A_error="<<tail
            <<" metric_tightness_target="<<metric_tightness_target<<" maximum_coarse_splits="<<maximum_splits<<'\n';
        require(tail<.01,"Global polynomial tail is too loose for this bounded chart prototype");
    }
    const auto prepare=[&](double low,double high) {
        auto chart=make_chart(f,low,high,24,global,covariance,raw_tail);
        model_preparation_seconds+=chart.preparation_seconds;
        stages+=chart.stages;
        charts.push_back(std::move(chart));
    };
    for(std::size_t i=0;i+1<edges.size();++i)prepare(edges[i],edges[i+1]);
    while(covariance&&splits<maximum_splits) {
        const auto worst=std::max_element(charts.begin(),charts.end(),
            [](const auto& a,const auto& b){return a.eta<b.eta;});
        if(worst->eta<=metric_tightness_target)break;
        const auto low=worst->low,high=worst->high,eta=worst->eta,midpoint=.5*(low+high);
        // Release the selected parent before preparing either child. Refining
        // the largest remaining metric enclosure prevents a left-to-right
        // traversal from exhausting the public model-work cap on one edge.
        charts.erase(worst);++splits;
        std::cout<<"coarse_chart_split low_hz="<<low<<" high_hz="<<high
            <<" eta="<<eta<<" split_number="<<splits<<" allocation=largest_metric_bound_first\n";
        prepare(low,midpoint);prepare(midpoint,high);
    }
    std::sort(charts.begin(),charts.end(),[](const auto& a,const auto& b){return a.low<b.low;});
    if(covariance)for(const auto& chart:charts)exhausted+=chart.eta>metric_tightness_target;
    require(charts.front().low==-F&&charts.back().high==F,"Frequency union clipped its admitted endpoints");
    for(std::size_t i=1;i<charts.size();++i)
        require(charts[i-1].high==charts[i].low,"Frequency union has a gap or overlap");
    for(const auto& chart:charts)require(chart.reference.rows==charts.front().reference.rows&&
        chart.reference.columns==charts.front().reference.columns&&
        chart.reference.first_symbol==charts.front().reference.first_symbol,
        "Full frequency union mixed incompatible fixed geometries");
    std::mt19937_64 random(0x6672657175656e63ULL);std::normal_distribution<double> normal;
    std::vector<C> quiet(charts.front().reference.rows);for(auto& value:quiet)value={normal(random),normal(random)};
    const auto true_frequency=.975*F+.000137;const auto truth=f.matrix(true_frequency);
    auto pure=rotate(truth,truth.s,-true_frequency,f.p.sample_rate);
    auto mixed_centered=truth.s;
    for(std::size_t r=0;r<truth.rows;++r)for(std::size_t j=0;j<truth.columns;++j)
        mixed_centered[r]+=.15*truth.a[r*truth.columns+j]*C{std::cos(double(j)),std::sin(double(j))};
    const auto mixed=rotate(truth,mixed_centered,-true_frequency,f.p.sample_rate);
    const std::array<std::span<const C>,3> targets{quiet,pure,mixed};
    bool quiet_closed=false,positive_closed=true;double fine_evaluation_seconds=0.;
    for(std::size_t target=0;target<targets.size();++target) {
        std::size_t cells=0,resolved=0;double maximum_q=0.,minimum_retained=1.;
        for(const auto& chart:charts) {
            const auto count=static_cast<std::size_t>(std::ceil((chart.high-chart.low)/4.));
            double chart_maximum_q=0.,chart_minimum_retained=1.;std::size_t chart_resolved=0;
            const auto fine_start=std::chrono::steady_clock::now();
            for(std::size_t i=0;i<count;++i) {
                const auto low=std::lerp(chart.low,chart.high,double(i)/count);
                const auto high=std::lerp(chart.low,chart.high,double(i+1)/count);
                const auto cell=chart_cell(f,chart,targets[target],low,high);
                ++cells;resolved+=cell.resolved;maximum_q=std::max(maximum_q,cell.quality_upper);
                minimum_retained=std::min(minimum_retained,cell.retained_lower);
                chart_resolved+=cell.resolved;chart_maximum_q=std::max(chart_maximum_q,cell.quality_upper);
                chart_minimum_retained=std::min(chart_minimum_retained,cell.retained_lower);
            }
            fine_evaluation_seconds+=std::chrono::duration<double>(std::chrono::steady_clock::now()-fine_start).count();
            std::cout<<"chart_target target="<<target<<" holdout_nmse="<<f.holdout_nmse
                <<" low_hz="<<chart.low<<" high_hz="<<chart.high<<" cells="<<count
                <<" resolved="<<chart_resolved<<" max_q_upper="<<chart_maximum_q
                <<" min_retained_lower="<<chart_minimum_retained<<'\n';
            // Native score falsifiers at exact chart endpoints and midpoint;
            // no nuisance refactor is used for any of the fine proposal cells.
            for(const auto frequency:{chart.low,chart.anchor,chart.high}) {
                const auto count_f=static_cast<double>(count);
                const auto index=std::min(count-1,static_cast<std::size_t>(std::max(0.,
                    std::floor((frequency-chart.low)/(chart.high-chart.low)*count_f))));
                const auto low=std::lerp(chart.low,chart.high,double(index)/count);
                const auto high=std::lerp(chart.low,chart.high,double(index+1)/count);
                const auto bound=chart_cell(f,chart,targets[target],low,high);
                const auto trial=f.matrix(frequency);const auto p=factor(trial);
                const auto y=rotate(trial,targets[target],frequency,f.p.sample_rate);
                const auto q=quality(p,trial.s,y);
                if(bound.resolved) {
                    require(q<=bound.quality_upper+2e-9,"Chart-cell bound missed native frequency score");
                    require(power(whiten(p,trial.s))/power(trial.s)+2e-9>=bound.retained_lower,
                        "Chart-cell observability missed native score");
                }
            }
        }
        const auto fully_resolved=resolved==cells;
        const auto truth_metric=factor(truth);
        const auto truth_y=rotate(truth,targets[target],true_frequency,f.p.sample_rate);
        const auto native_truth_q=quality(truth_metric,truth.s,truth_y);
        Cell local_truth;
        for(const auto& chart:charts)if(true_frequency>=chart.low&&true_frequency<=chart.high) {
            const auto count=static_cast<std::size_t>(std::ceil((chart.high-chart.low)/4.));
            const auto index=std::min(count-1,static_cast<std::size_t>(std::floor(
                (true_frequency-chart.low)/(chart.high-chart.low)*count)));
            local_truth=chart_cell(f,chart,targets[target],
                std::lerp(chart.low,chart.high,double(index)/count),
                std::lerp(chart.low,chart.high,double(index+1)/count));
            break;
        }
        if(covariance&&target>0) {
            positive_closed&=local_truth.resolved;
            if(local_truth.resolved)require(native_truth_q<=local_truth.quality_upper+2e-9,
                "Resolved off-grid cell missed a native pure or nuisance-added public target");
        }
        if(fully_resolved)require(native_truth_q<=maximum_q+2e-9,
            "Full-union upper bound missed off-grid native target");
        if(target==0)quiet_closed=fully_resolved&&maximum_q<=.30;
        std::cout<<"frequency_union target="<<target<<" holdout_nmse="<<f.holdout_nmse
            <<" raw_discarded_tail="<<raw_tail
            <<" absolute_low_hz="<<-F<<" absolute_high_hz="<<F<<" metric_charts="<<charts.size()
            <<" fine_cells="<<cells<<" resolved_cells="<<resolved<<" all_cells_resolved="<<fully_resolved
            <<" max_q_upper="<<maximum_q<<" min_retained_lower="<<minimum_retained
            <<" off_grid_test_hz="<<true_frequency<<" native_off_grid_q="<<native_truth_q
            <<" off_grid_cell_resolved="<<local_truth.resolved<<" off_grid_cell_q_upper="<<local_truth.quality_upper
            <<" one_word_q_uniformly_below_point30="<<(fully_resolved&&maximum_q<=.30)
            <<" ideal_builder_arithmetic_only=1 native_roundoff_certified=0\n";
    }
    std::cout<<"chart_work holdout_nmse="<<f.holdout_nmse<<" covariance_bound="<<covariance
        <<" raw_discarded_tail="<<raw_tail
        <<" retained_metric_charts="<<charts.size()<<" coarse_splits="<<splits
        <<" tightness_cap_exhausted_intervals="<<exhausted
        <<" native_matrix_falsifier_calls="<<work.native_matrices-before.native_matrices
        <<" native_pulse_cache_falsifier_calls="<<work.pulse_caches-before.pulse_caches
        <<" reference_factors_including_discarded_parents="<<work.reference_factors-before.reference_factors
        <<" all_factors_including_validation="<<work.factors-before.factors
        <<" covariance_matrix_products="<<work.covariance_products-before.covariance_products
        <<" diagnostic_matrix_products="<<work.diagnostic_products-before.diagnostic_products
        <<" model_coefficient_column_whitenings="<<work.model_coefficient_rhs-before.model_coefficient_rhs
        <<" validation_coefficient_column_whitenings="<<work.validation_coefficient_rhs-before.validation_coefficient_rhs
        <<" model_preparation_seconds="<<model_preparation_seconds
        <<" fine_evaluation_seconds_three_targets="<<fine_evaluation_seconds
        <<" whole_probe_seconds="<<std::chrono::duration<double>(std::chrono::steady_clock::now()-began).count()
        <<" quiet_union_closed="<<quiet_closed<<" off_grid_positive_cells_closed="<<positive_closed
        <<" complete_receiver_capacity_claim=0\n";
    std::cout<<"preparation_stages holdout_nmse="<<f.holdout_nmse<<" raw_discarded_tail="<<raw_tail
        <<" reference_eval_seconds="<<stages.reference<<" factor_seconds="<<stages.factor
        <<" node_reexpansion_seconds="<<stages.nodes<<" coefficient_dct_seconds="<<stages.dct
        <<" reference_B_whitening_seconds="<<stages.reference_whitening
        <<" nuisance_coefficient_whitening_seconds="<<stages.nuisance_whitening
        <<" raw_tail_norm_seconds="<<stages.raw_tail<<" public_coefficient_whitening_seconds="<<stages.public_whitening
        <<" H_product_and_dct_seconds="<<stages.covariance
        <<" other_model_seconds="<<std::max(0.,model_preparation_seconds-stages.sum())
        <<" validation_solves_excluded_from_model_timing=1\n";
    return quiet_closed&&positive_closed;
}

// One capped geometry feasibility audit. This does not add a receiver, a
// waveform trial or a clock derivative approximation. Every pulse/cache and
// coefficient row is produced by the canonical finite native builder.
struct GeometryNode {
    double clock=0.,xi=0.,strip_low=0.,strip_high=0.;
    std::size_t rows=0,position=0;
};
struct GeometryPublicWord {
    std::size_t offset=0;
    std::array<C,16> values{};
};
struct GeometryWork {
    std::size_t bases=0,score_prepares=0,parity_factors=0,parity_pairs=0,motion_points=0,whitening_rhs=0;
    std::size_t parity_control_rhs=0,canonical_score_rhs=0;
    std::size_t linear_weight_factors=0,linear_weight_rhs=0;
    std::size_t linear_covariance_recipes=0,linear_noise_forms=0;
    std::size_t xi_derivative_matrices=0;
    std::size_t zero_padding_entries=0;
    double cache_seconds=0.,matrix_seconds=0.,factor_seconds=0.,parity_seconds=0.,motion_seconds=0.;
    double linear_preparation_seconds=0.,linear_evaluation_seconds=0.;
    double linear_noise_preparation_seconds=0.;
    double maximum_a_parity=0.,maximum_s_parity=0.,maximum_q_parity=0.;
    double maximum_xi_value_parity=0.;
    std::set<std::tuple<std::size_t,std::ptrdiff_t,std::size_t>> native_masks;
};
struct GeometryMatrix {
    Matrix matrix;
    std::vector<C> public_columns; // row-major, sixteen actual public-source columns.
    std::vector<C> xi_derivative; // Optional canonical symbol derivative, common source union.
    double xi=0.;
};

std::vector<GeometryNode> geometry_nodes(const Fixture& f,double Cbound) {
    constexpr double inset=1e-8;
    std::vector<GeometryNode> out;out.reserve(15);
    for(const auto clock:{-Cbound,0.,Cbound}) {
        const auto nu=f.geometry.beta*f.geometry.stride*(1.+clock);
        for(const auto rows:{95U,96U,97U}) {
            const auto low=std::max(0.,16.-rows*nu);
            const auto high=std::min(nu,16.-(rows-1)*nu);
            if(high<=low)continue;
            require(high-low>2*inset,"Geometry strip is narrower than the predeclared endpoint inset");
            const std::array<double,3> points{low+inset,.5*(low+high),high-inset};
            for(std::size_t i=0;i<points.size();++i) {
                require(std::ceil((16.-points[i])/nu)==rows,"Affine row strip disagrees with its sampled interior");
                out.push_back({clock,points[i],low,high,rows,i});
            }
        }
    }
    require(out.size()==15,"The predeclared five row strips changed");
    return out;
}

std::vector<GeometryPublicWord> geometry_dictionary(const Fixture& f) {
    const auto marker=f.schedule.marker_symbols(1);
    require(marker==192&&f.schedule.pilot_count==16,"Geometry dictionary requires the current 192/16 public calendar");
    std::vector<GeometryPublicWord> out;out.reserve(13);
    for(std::size_t offset=0;offset<marker;offset+=16)out.push_back({offset,{}});
    out.push_back({marker+f.schedule.pilot_stride,{}});
    for(auto& word:out)for(std::size_t k=0;k<word.values.size();++k) {
        const auto value=fast_historical::position(f.schedule,1,word.offset+k);
        const auto future=fast_historical::position(f.schedule,2,word.offset+k);
        require(value.kind!=SingleCarrierSchedule::Kind::data&&future.kind==value.kind&&
            value.known_value==future.known_value,"Translated public marker/pilot dictionary changed");
        word.values[k]=value.known_value;
        if(word.offset==out.back().offset) {
            const auto next=fast_historical::position(f.schedule,1,word.offset+f.schedule.pilot_stride+f.schedule.pilot_count+k);
            require(next.kind==SingleCarrierSchedule::Kind::pilot&&next.known_value==value.known_value,
                "Body pilot values are not the same fixed sixteen-symbol word");
        }
    }
    require(out.size()==13,"Geometry dictionary exceeded its predeclared thirteen entries");
    return out;
}

Grid geometry_grid(const Fixture& f,const GeometryNode& node,std::size_t source_first,double first_tick,
    std::shared_ptr<const SsbPulseCache> pulse) {
    Grid grid{0.,1,node.clock,0.,0.,std::move(pulse)};
    // xi is the first actual row's source coordinate minus the word origin.
    // It remains unnormalized: row/source boundaries are affine in (xi,c).
    grid.offset=f.geometry.epoch+(double(source_first)+f.geometry.radius+node.xi)/f.geometry.beta-
        (1.+node.clock)*first_tick;
    return grid;
}

GeometryMatrix geometry_matrix(const Fixture& f,const GeometryNode& node,double frequency,
    std::shared_ptr<const SsbPulseCache> pulse,std::size_t source_first,std::uint64_t first_tick,
    std::size_t halo,GeometryWork& counts,bool capture_xi_derivative=false) {
    const auto began=std::chrono::steady_clock::now();++work.native_matrices;++counts.bases;
    const auto grid=geometry_grid(f,node,source_first,double(first_tick),std::move(pulse));
    const auto range=f.geometry.range(grid,source_first,source_first+16);
    require(range.first==f.geometry.reference+first_tick&&
        range.past_last-range.first==node.rows*f.geometry.stride,
        "Canonical row ceilings changed the sampled geometry strip");
    std::vector<C> samples(node.rows);
    const auto basis=make_basis(f.geometry,grid,{range.first,f.geometry.stride,samples},range,{});
    require(bool(basis),"Canonical geometry basis unavailable");
    const auto actual_xi=f.geometry.symbol(grid,basis->first_tick)-source_first;
    require(std::abs(actual_xi-node.xi)<=2e-10,"Native first-row coordinate differs from the requested xi");
    const auto first_relative=std::ptrdiff_t(basis->first_symbol)-std::ptrdiff_t(source_first);
    counts.native_masks.emplace(node.rows,first_relative,basis->columns);
    require(source_first>=halo&&basis->first_symbol>=source_first-halo&&
        basis->first_symbol+basis->columns<=source_first+16+halo,
        "Canonical source aperture exceeds the fixed common union");
    GeometryMatrix out;auto& m=out.matrix;
    m.rows=node.rows;m.source_columns=16+2*halo;m.columns=2*halo;
    m.first_symbol=source_first-halo;m.first_tick=basis->first_tick;m.stride=basis->stride;
    m.frequency=frequency;m.ridge=f.ridge;
    m.a.resize(m.rows*m.columns);m.s.resize(m.rows);
    out.public_columns.resize(m.rows*16);out.xi=actual_xi;
    if(capture_xi_derivative)out.xi_derivative.resize(m.rows*m.source_columns);
    Gains gains{},slopes{};gains[0]=f.gain;
    std::vector<C> coefficients(basis->columns);
    double xi_value_parity=0.;
    for(std::size_t row=0;row<m.rows;++row) {
        require(coefficient_row(*basis,row,gains,slopes,0,coefficients),"Canonical geometry coefficient row failed");
        const auto x=f.geometry.symbol(grid,basis->tick(row))-basis->first_symbol;
        for(std::size_t j=0;j<m.source_columns;++j) {
            const auto symbol=m.first_symbol+j;
            C value{};
            if(symbol>=basis->first_symbol&&symbol-basis->first_symbol<basis->columns)
                value=coefficients[symbol-basis->first_symbol];
            else {
                // The common union adds only geometrically omitted zeros.
                // A frequency-specific numerical zero never drops a source.
                const auto term=grid.pulse->kernel(f.geometry.symbol(grid,basis->tick(row))-symbol);
                require(term.value==C{}&&term.tap_moment==C{},"Zero-padded source has finite native pulse support");
                ++counts.zero_padding_entries;
            }
            if(j>=halo&&j<halo+16)out.public_columns[row*16+j-halo]=value;
            else m.a[row*m.columns+(j<halo?j:j-16)]=value;
            if(capture_xi_derivative) {
                const auto relative=std::ptrdiff_t(symbol)-std::ptrdiff_t(basis->first_symbol);
                const auto term=grid.pulse->kernel(x-double(relative));
                xi_value_parity=std::max(xi_value_parity,std::abs(value-f.gain*term.value));
                out.xi_derivative[row*m.source_columns+j]=f.gain*term.symbol_derivative;
            }
        }
    }
    if(capture_xi_derivative) {
        require(xi_value_parity<=2e-12,"Canonical derivative lookup changed the retained coefficient values");
        counts.maximum_xi_value_parity=std::max(counts.maximum_xi_value_parity,xi_value_parity);
        ++counts.xi_derivative_matrices;
    }
    counts.matrix_seconds+=std::chrono::duration<double>(std::chrono::steady_clock::now()-began).count();
    return out;
}

std::vector<C> geometry_template(const GeometryMatrix& m,const GeometryPublicWord& word) {
    std::vector<C> out(m.matrix.rows);
    for(std::size_t row=0;row<out.size();++row)for(std::size_t k=0;k<16;++k)
        out[row]+=m.public_columns[row*16+k]*word.values[k];
    return out;
}

double geometry_difference(std::span<const C> a,std::span<const C> b) {
    require(a.size()==b.size(),"Normal-form vector dimensions changed");
    long double sum=0.;for(std::size_t i=0;i<a.size();++i)sum+=std::norm(a[i]-b[i]);
    return std::sqrt(double(sum));
}

void geometry_translation_parity(const Fixture& f,const GeometryNode& node,
    std::shared_ptr<const SsbPulseCache> pulse,const GeometryMatrix& reference,const Projection& metric,
    std::span<const GeometryPublicWord> dictionary,std::uint64_t first_tick,std::size_t halo,GeometryWork& counts) {
    const auto began=std::chrono::steady_clock::now();
    const auto interval=f.schedule.interval_symbols(1);
    require(f.p.sample_rate/f.p.symbol_rate==48.,"Translation timing requires exact nominal 48 ticks/symbol");
    const std::array<std::pair<std::size_t,std::uint64_t>,3> translations{{{0,0},{0,1024},{interval,interval*48}}};
    std::vector<C> y(node.rows);
    for(std::size_t r=0;r<y.size();++r)y[r]={std::cos(.37*r)+.1*std::sin(.13*r),std::sin(.29*r)-.2*std::cos(.21*r)};
    for(const auto& word:dictionary) {
        const auto s=geometry_template(reference,word);const auto expected_q=quality(metric,s,y);
        counts.parity_control_rhs+=2;
        for(const auto& [source_shift,tick_shift]:translations) {
            const auto first=f.first+word.offset+source_shift;
            const auto row_first=first_tick+word.offset*48+tick_shift;
            const auto translated=geometry_matrix(f,node,0.,pulse,first,row_first,halo,counts);
            const auto actual_s=geometry_template(translated,word);
            const auto a_error=geometry_difference(reference.matrix.a,translated.matrix.a);
            const auto s_error=geometry_difference(s,actual_s);
            counts.maximum_a_parity=std::max(counts.maximum_a_parity,a_error);
            counts.maximum_s_parity=std::max(counts.maximum_s_parity,s_error);
            require(a_error<=2e-10*std::max(1.,norm(reference.matrix.a))&&
                s_error<=2e-10*std::max(1.,norm(s)),"Integer source/row translation changed native A or s");
            const auto grid=geometry_grid(f,node,first,double(row_first),pulse);
            const auto range=f.geometry.range(grid,first,first+16);
            const auto basis=make_basis(f.geometry,grid,{range.first,f.geometry.stride,y},range,{});
            require(bool(basis),"Translated canonical score basis unavailable");++counts.bases;
            const auto public_word=[&](std::size_t k)->std::optional<C> {
                return k>=first&&k-first<16?std::optional(word.values[k-first]):std::nullopt;
            };
            const auto labels=make_labels(*basis,public_word);
            Knot left{basis->first_tick,{}};left.gains[0]=f.gain;auto right=left;right.tick+=1.;
            std::size_t scratch=0;
            const auto score=score_word(*basis,labels,Bridge(left,right),public_word,f.ridge,0.,{},scratch);
            ++counts.score_prepares;++work.factors;
            require(bool(score)&&score->measures.projected_template_energy>0.&&score->measures.projected_input_energy>0.,
                "Translated canonical word score unavailable");
            counts.canonical_score_rhs+=2;
            const auto q_error=std::abs(score->measures.squared_coherence-expected_q);
            counts.maximum_q_parity=std::max(counts.maximum_q_parity,q_error);
            require(q_error<=2e-8,"Normal-form zero-padding changed canonical squared coherence");
            ++counts.parity_pairs;
        }
    }
    counts.parity_seconds+=std::chrono::duration<double>(std::chrono::steady_clock::now()-began).count();
}

struct GeometryReference {
    GeometryMatrix model;
    Projection metric;
    std::vector<C> gram;
    std::vector<std::vector<C>> templates,metric_templates;
};

std::vector<C> geometry_gram(const Matrix& m,const Projection& metric,GeometryWork& counts) {
    std::vector<C> b(m.rows*m.columns),gram(m.rows*m.rows);
    for(std::size_t j=0;j<m.columns;++j) {
        const auto w=whiten(metric,column(m.a,m.rows,m.columns,j));++counts.whitening_rhs;
        for(std::size_t r=0;r<m.rows;++r)b[r*m.columns+j]=w[r]/std::sqrt(m.ridge);
    }
    for(std::size_t r=0;r<m.rows;++r)for(std::size_t s=0;s<m.rows;++s)
        for(std::size_t j=0;j<m.columns;++j)gram[r*m.rows+s]+=b[r*m.columns+j]*std::conj(b[s*m.columns+j]);
    ++work.diagnostic_products;return gram;
}

double geometry_gram_motion(std::span<const C> a,std::span<const C> b,std::size_t rows) {
    require(a.size()==rows*rows&&b.size()==a.size(),"Same-row Gram layouts differ");
    std::vector<C> h(a.size());for(std::size_t i=0;i<h.size();++i)h[i]=a[i]-b[i];
    return hermitian_norm_upper(h,rows);
}

using FixedLinearDictionary=std::vector<std::array<std::vector<C>,3>>;
using LinearNoiseTable=std::array<std::array<std::array<double,3>,13>,3>;
struct LinearWitness {std::size_t node=0,word=0;double frequency=0.;};
struct LinearGainExtrema {
    double low=std::numeric_limits<double>::infinity(),high=-std::numeric_limits<double>::infinity();
    LinearWitness low_witness,high_witness;
};
struct LinearGainPair {std::size_t cases=0,nominal_defined=0,guarded_defined=0;LinearGainExtrema nominal,guarded;};
struct LinearEnvelopeSummary {
    std::size_t cases=0,nonpositive=0,worst_node=0,worst_word=0;
    double worst_frequency=0.,worst_ratio=0.,minimum_desired=std::numeric_limits<double>::infinity();
    double minimum_normalized_margin=std::numeric_limits<double>::infinity();
    double minimum_q_lower=std::numeric_limits<double>::infinity();
    double minimum_nominal_gain=std::numeric_limits<double>::infinity();
    double minimum_guarded_gain=std::numeric_limits<double>::infinity();
    LinearWitness q_lower_witness;
    std::array<double,3> row_worst_ratio{};
};

void linear_gain_extrema(LinearGainExtrema& out,double value,LinearWitness witness) {
    if(value<out.low){out.low=value;out.low_witness=witness;}
    if(value>out.high){out.high=value;out.high_witness=witness;}
}

FixedLinearDictionary fixed_linear_dictionary(const Fixture& f,const GeometryNode& reference,
    const GeometryMatrix& model,std::span<const GeometryPublicWord> dictionary,GeometryWork& counts) {
    // Exactly these three filters, designed at this row layout's fixed xi/c
    // reference and absolute CFO zero. No target retunes their weights.
    // These are fixed weights on hypothesis-centered rows: an operating
    // family must still apply D_f to raw data for EVERY candidate f and
    // enclose that data rotation. This is not one fixed raw-input filter.
    const auto metric=row_factor(model.matrix);++counts.linear_weight_factors;
    require(metric.dual,"Fixed ridge filter requires the canonical row factor");
    FixedLinearDictionary out;out.reserve(dictionary.size());
    const auto nu=f.geometry.beta*f.geometry.stride*(1.+reference.clock);
    for(const auto& word:dictionary) {
        const auto s=geometry_template(model,word);
        std::array<std::vector<C>,3> filters{s,s,s};
        for(std::size_t r=0;r<s.size();++r) {
            const auto coordinate=reference.xi+r*nu;
            if(coordinate<4.||coordinate>=12.)filters[1][r]={};
        }
        // P s = lambda (AA*+lambda I)^-1 s. This uses the actual native
        // factor once to design a filter, rather than moving P at each cell.
        require(metric.factor.solve_in_place(filters[2],{}),"Native fixed ridge-filter solve failed");
        ++counts.linear_weight_rhs;
        for(auto& value:filters[2])value*=f.ridge;
        for(const auto& filter:filters)require(power(filter)>0.&&std::isfinite(power(filter)),
            "A predeclared fixed public filter has zero or invalid energy");
        out.push_back(std::move(filters));
    }
    return out;
}

void linear_envelopes(const GeometryMatrix& model,const FixedLinearDictionary& filters,
    std::span<const GeometryPublicWord> dictionary,double constellation_peak,
    const GeometryNode& filter_reference,const std::array<std::array<double,3>,13>& noise_variance,
    std::size_t node,double frequency,std::array<LinearEnvelopeSummary,3>& summaries,
    std::array<LinearGainPair,2>& paired_gains,GeometryWork& counts,const Fixture& f) {
    const auto began=std::chrono::steady_clock::now();
    require(filters.size()==dictionary.size(),"Fixed linear filter dictionary changed");
    const auto& m=model.matrix;
    const auto reference_nu=f.geometry.beta*f.geometry.stride*(1.+filter_reference.clock);
    for(std::size_t wi=0;wi<dictionary.size();++wi) {
        const auto s=geometry_template(model,dictionary[wi]);
        std::array<double,3> nominal_gains{},guarded_gains{};
        for(std::size_t fi=0;fi<summaries.size();++fi) {
            const auto& w=filters[wi][fi];
            require(w.size()==m.rows,"Fixed linear filter crossed a row-layout boundary");
            const auto desired=std::abs(inner(w,s));
            long double envelope=0.;
            for(std::size_t j=0;j<m.columns;++j) {
                C cross{};
                for(std::size_t r=0;r<m.rows;++r)cross+=std::conj(w[r])*m.a[r*m.columns+j];
                envelope+=std::abs(cross);
            }
            const auto nuisance=constellation_peak*double(envelope);
            require(std::isfinite(desired)&&std::isfinite(nuisance),"Fixed linear response is nonfinite");
            // The candidate score's data norm must use exactly the same
            // fixed mask as its weights, not a more favorable target mask.
            long double signal_norm_upper_squared=0.;
            for(std::size_t r=0;r<m.rows;++r) {
                const auto coordinate=filter_reference.xi+r*reference_nu;
                if(fi==1&&(coordinate<4.||coordinate>=12.))continue;
                long double row_envelope=std::abs(s[r]);
                for(std::size_t j=0;j<m.columns;++j)row_envelope+=constellation_peak*std::abs(m.a[r*m.columns+j]);
                signal_norm_upper_squared+=row_envelope*row_envelope;
            }
            const auto lower=std::max(0.,desired-nuisance);
            const auto noise=noise_variance[wi][fi];
            require(noise>0.&&std::isfinite(noise)&&signal_norm_upper_squared>0.,
                "Fixed linear noise variance or same-mask signal bound is invalid");
            const auto q_lower=lower*lower/(power(w)*double(signal_norm_upper_squared));
            require(std::isfinite(q_lower)&&q_lower>=0.&&q_lower<=1.+1e-12,
                "Noiseless same-mask coherence lower bound is invalid");
            nominal_gains[fi]=desired*desired/noise;guarded_gains[fi]=lower*lower/noise;
            require(std::isfinite(nominal_gains[fi])&&std::isfinite(guarded_gains[fi]),
                "Per-unit post-frontend noise SNR gain is nonfinite");
            const auto ratio=desired>0.?nuisance/desired:std::numeric_limits<double>::infinity();
            const auto margin=1.-ratio;
            auto& summary=summaries[fi];++summary.cases;
            summary.nonpositive+=!(margin>0.);
            summary.minimum_desired=std::min(summary.minimum_desired,desired);
            summary.minimum_normalized_margin=std::min(summary.minimum_normalized_margin,margin);
            summary.minimum_nominal_gain=std::min(summary.minimum_nominal_gain,nominal_gains[fi]);
            summary.minimum_guarded_gain=std::min(summary.minimum_guarded_gain,guarded_gains[fi]);
            if(q_lower<summary.minimum_q_lower) {
                summary.minimum_q_lower=q_lower;summary.q_lower_witness={node,wi,frequency};
            }
            summary.row_worst_ratio[m.rows-95]=std::max(summary.row_worst_ratio[m.rows-95],ratio);
            if(ratio>=summary.worst_ratio) {
                summary.worst_ratio=ratio;summary.worst_node=node;summary.worst_word=wi;summary.worst_frequency=frequency;
            }
        }
        // These ratios pair EXACTLY the same geometry/frequency/public word.
        // Comparing unrelated extrema would not measure a filter SNR penalty.
        for(std::size_t pi=0;pi<paired_gains.size();++pi) {
            auto& pair=paired_gains[pi];++pair.cases;
            const LinearWitness witness{node,wi,frequency};
            if(nominal_gains[0]>0.&&nominal_gains[pi+1]>0.) {
                ++pair.nominal_defined;
                linear_gain_extrema(pair.nominal,10.*std::log10(nominal_gains[pi+1]/nominal_gains[0]),witness);
            }
            if(guarded_gains[0]>0.&&guarded_gains[pi+1]>0.) {
                ++pair.guarded_defined;
                linear_gain_extrema(pair.guarded,10.*std::log10(guarded_gains[pi+1]/guarded_gains[0]),witness);
            }
        }
    }
    counts.linear_evaluation_seconds+=std::chrono::duration<double>(std::chrono::steady_clock::now()-began).count();
}

void geometry_probe() {
    const auto began=std::chrono::steady_clock::now();
    const Fixture f(0.);const auto admission=receiver_assumption_bounds(f.p,{});
    constexpr double clock_bound=.0003;
    require(admission.admitted.clock_ppm==300.&&admission.admitted.frequency_hz==280.,
        "Geometry audit must follow the unchanged clean native admission");
    const auto nodes=geometry_nodes(f,clock_bound);const auto dictionary=geometry_dictionary(f);
    // Exact retained floor-chart partition from the preceding balanced probe.
    // It is fixed here: this geometry audit does not refine the CFO grid.
    constexpr std::array<double,14> edges{-280.,-262.5,-245.,-227.5,-210.,-175.,-140.,140.,175.,210.,227.5,245.,262.5,280.};
    std::set<double> frequencies;
    for(std::size_t i=0;i+1<edges.size();++i) {
        frequencies.insert(edges[i]);frequencies.insert(.5*(edges[i]+edges[i+1]));frequencies.insert(edges[i+1]);
    }
    require(frequencies.size()==27,"Fixed floor charts changed their twenty-seven unique point locations");
    const auto support=std::max(f.pulse.support_symbols(clock_bound),f.pulse.support_symbols(-clock_bound));
    const auto halo=static_cast<std::size_t>(std::ceil(support))+1;
    const auto first_tick=static_cast<std::uint64_t>(std::ceil((f.first+f.geometry.radius)/
        (f.geometry.beta*f.geometry.stride)))*f.geometry.stride;
    std::array<std::size_t,3> references{};references.fill(nodes.size());
    for(std::size_t i=0;i<nodes.size();++i)if(nodes[i].position==1&&
        (nodes[i].rows!=96||nodes[i].clock==0.))references[nodes[i].rows-95]=i;
    for(auto index:references)require(index<nodes.size(),"Same-row geometry reference unavailable");
    GeometryWork counts;
    std::vector<unsigned char> input;
    for(auto value:{f.p.symbol_rate,f.p.rolloff,f.p.amplitude,f.ridge,f.geometry.beta,clock_bound})append(input,value);
    append(input,std::uint64_t(f.p.sample_rate));append(input,std::uint64_t(f.geometry.stride));
    append(input,std::uint64_t(halo));
    for(auto tap:f.frontend.taps)append(input,tap);
    for(const auto& node:nodes) {
        append(input,node.clock);append(input,node.xi);append(input,std::uint64_t(node.rows));
    }
    for(const auto& word:dictionary) {
        append(input,std::uint64_t(word.offset));
        for(auto symbol:word.values){append(input,symbol.real());append(input,symbol.imag());}
    }
    for(auto edge:edges)append(input,edge);
    std::cout<<std::setprecision(17)<<"geometry_scope sampled_feasibility=1 timing_clock_continuum_certificate=0"
        <<" native_roundoff_certified=0 receiver_qualification=none singleton_gain="<<f.gain
        <<" normalized_ridge="<<f.ridge/(f.gain*f.gain*f.p.amplitude*f.p.amplitude)
        <<" clock_half_width="<<clock_bound<<" endpoint_inset_symbols=1e-8 geometry_nodes="<<nodes.size()
        <<" same_row_references=3 cfo_charts=13 unique_cfo_points="<<frequencies.size()
        <<" public_dictionary_entries="<<dictionary.size()<<" common_source_columns="<<16+2*halo
        <<" common_unknown_columns="<<2*halo<<" common_unknown_mask_classes=1"
        <<" common_source_relative_low="<<-std::ptrdiff_t(halo)<<" common_source_relative_high="<<16+halo
        <<" input_sha256="<<sha256(input)<<'\n';
    for(std::size_t i=0;i<nodes.size();++i)std::cout<<"geometry_node index="<<i<<" clock="<<nodes[i].clock
        <<" rows="<<nodes[i].rows<<" strip_low="<<nodes[i].strip_low<<" strip_high="<<nodes[i].strip_high
        <<" xi="<<nodes[i].xi<<" position="<<nodes[i].position<<'\n';
    // Only these 81 caches can be made; chart endpoints share their caches.
    std::vector<double> frequency_points(frequencies.begin(),frequencies.end());
    std::vector<std::array<std::shared_ptr<const SsbPulseCache>,3>> pulse_caches(frequency_points.size());
    std::size_t retained_pulse_bytes=0;
    for(std::size_t fi=0;fi<frequency_points.size();++fi)for(std::size_t k=0;k<3;++k) {
        const auto started=std::chrono::steady_clock::now();++work.pulse_caches;
        pulse_caches[fi][k]=std::make_shared<const SsbPulseCache>(f.pulse.make_cache(
            (double(k)-1.)*clock_bound,frequency_points[fi]));
        retained_pulse_bytes+=pulse_caches[fi][k]->workspace_bytes();
        counts.cache_seconds+=std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count();
    }
    const auto cache_for=[&](double clock,double frequency)->std::shared_ptr<const SsbPulseCache> {
        const auto found=std::lower_bound(frequency_points.begin(),frequency_points.end(),frequency);
        require(found!=frequency_points.end()&&*found==frequency,"CFO chart requested an undeclared pulse cache");
        return pulse_caches[found-frequency_points.begin()][clock<0.?0:clock>0.?2:1];
    };
    std::array<FixedLinearDictionary,3> linear_filters;
    for(std::size_t ri=0;ri<references.size();++ri) {
        const auto started=std::chrono::steady_clock::now();
        const auto& node=nodes[references[ri]];
        const auto model=geometry_matrix(f,node,0.,cache_for(node.clock,0.),f.first,first_tick,halo,counts);
        linear_filters[ri]=fixed_linear_dictionary(f,node,model,dictionary,counts);
        counts.linear_preparation_seconds+=std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count();
    }
    // This fixed QPSK profile has peak source magnitude one. Bounding each
    // unknown symbol by its enclosing complex disk is conservative for every
    // actual constellation sequence, including neighboring public symbols.
    const auto constellation_peak=std::abs(square_qam_point(f.p.constellation,0));
    require(f.p.constellation==4&&std::abs(constellation_peak-1.)<=4*std::numeric_limits<double>::epsilon(),
        "Linear-envelope probe requires the unchanged unit-peak QPSK source");
    std::array<LinearEnvelopeSummary,3> linear_summaries;
    std::array<LinearGainPair,2> paired_gains;
    // C_f is the existing normalized POST-frontend white-noise covariance
    // after D_f. Its positive-lag phase is +2*pi*f*lag/Fs. This is a mean
    // quadratic variance comparison, without a proper-complex/noise-tail claim.
    std::vector<LinearNoiseTable> noise_variances(frequency_points.size());
    const auto noise_started=std::chrono::steady_clock::now();
    for(std::size_t fi=0;fi<frequency_points.size();++fi) {
        const auto covariance=ssb_frontend_noise_covariance(f.frontend,frequency_points[fi]);
        ++counts.linear_covariance_recipes;
        for(std::size_t ri=0;ri<linear_filters.size();++ri)for(std::size_t wi=0;wi<dictionary.size();++wi)
            for(std::size_t filter=0;filter<3;++filter) {
                const auto variance=ssb_noise_covariance_energy(linear_filters[ri][wi][filter],covariance);
                ++counts.linear_noise_forms;
                require(variance&&*variance>0.&&std::isfinite(*variance),"Canonical fixed-filter covariance quadratic failed");
                noise_variances[fi][ri][wi][filter]=*variance;
            }
    }
    counts.linear_noise_preparation_seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-noise_started).count();
    std::set<std::pair<std::size_t,double>> linear_cases;
    double maximum_eta=0.,maximum_geometry_eta=0.,maximum_template=0.;std::size_t above_point25=0;
    for(std::size_t ci=0;ci+1<edges.size();++ci) {
        const auto anchor=.5*(edges[ci]+edges[ci+1]);
        std::vector<GeometryReference> prepared;prepared.reserve(3);
        for(auto reference_index:references) {
            const auto& node=nodes[reference_index];
            auto m=geometry_matrix(f,node,anchor,cache_for(node.clock,anchor),f.first,first_tick,halo,counts);
            const auto started=std::chrono::steady_clock::now();auto p=row_factor(m.matrix);++work.reference_factors;
            counts.factor_seconds+=std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count();
            auto gram=geometry_gram(m.matrix,p,counts);
            GeometryReference ref{std::move(m),std::move(p),std::move(gram),{}, {}};
            for(const auto& word:dictionary) {
                ref.templates.push_back(geometry_template(ref.model,word));
                ref.metric_templates.push_back(whiten(ref.metric,ref.templates.back()));++counts.whitening_rhs;
            }
            prepared.push_back(std::move(ref));
        }
        for(const auto frequency:{edges[ci],anchor,edges[ci+1]}) {
          // Keep the same geometry reference at this frequency as well, so
          // additional geometry motion is not confused with CFO motion.
          std::array<GeometryMatrix,3> same_frequency;
          std::array<std::vector<C>,3> same_frequency_gram;
          std::array<std::vector<std::vector<C>>,3> same_frequency_templates,same_frequency_metric_templates;
          std::array<double,3> cfo_only_eta{};
          for(std::size_t ri=0;ri<references.size();++ri) {
            const auto& node=nodes[references[ri]];const auto& ref=prepared[ri];
            same_frequency[ri]=frequency==anchor?ref.model:geometry_matrix(f,node,frequency,
                cache_for(node.clock,frequency),f.first,first_tick,halo,counts);
            same_frequency_gram[ri]=frequency==anchor?ref.gram:geometry_gram(same_frequency[ri].matrix,ref.metric,counts);
            cfo_only_eta[ri]=geometry_gram_motion(same_frequency_gram[ri],ref.gram,node.rows);
            for(const auto& word:dictionary) {
                same_frequency_templates[ri].push_back(geometry_template(same_frequency[ri],word));
                same_frequency_metric_templates[ri].push_back(whiten(ref.metric,same_frequency_templates[ri].back()));
                ++counts.whitening_rhs;
            }
          }
          for(std::size_t ni=0;ni<nodes.size();++ni) {
            const auto started=std::chrono::steady_clock::now();const auto& node=nodes[ni];
            const auto& ref=prepared[node.rows-95];
            const auto trial=geometry_matrix(f,node,frequency,cache_for(node.clock,frequency),f.first,first_tick,halo,counts);
            const auto rows=trial.matrix.rows;
            // Chart endpoints repeat, but fixed-filter feasibility is capped
            // at the 15*27 unique geometry/frequency pairs, with 13 words each.
            if(linear_cases.emplace(ni,frequency).second) {
                const auto frequency_index=std::lower_bound(frequency_points.begin(),frequency_points.end(),frequency)-frequency_points.begin();
                linear_envelopes(trial,linear_filters[rows-95],dictionary,constellation_peak,
                    nodes[references[rows-95]],noise_variances[frequency_index][rows-95],
                    ni,frequency,linear_summaries,paired_gains,counts,f);
            }
            const auto gram=geometry_gram(trial.matrix,ref.metric,counts);
            const auto eta=geometry_gram_motion(gram,ref.gram,rows);
            const auto geometry_eta=geometry_gram_motion(gram,same_frequency_gram[rows-95],rows);
            double relative_template=0.,retained_lower=1.;
            for(std::size_t wi=0;wi<dictionary.size();++wi) {
                const auto s=geometry_template(trial,dictionary[wi]);
                std::vector<C> ds(rows);for(std::size_t r=0;r<rows;++r)ds[r]=s[r]-same_frequency_templates[rows-95][wi][r];
                const auto delta=norm(whiten(ref.metric,ds)),base=norm(same_frequency_metric_templates[rows-95][wi]);
                const auto metric_s=whiten(ref.metric,s);counts.whitening_rhs+=2;
                require(base>0.&&power(s)>0.&&std::isfinite(delta)&&std::isfinite(eta),
                    "Sampled geometry has invalid template or covariance motion");
                relative_template=std::max(relative_template,delta/base);
                retained_lower=std::min(retained_lower,power(metric_s)/((1.+eta)*power(s)));
            }
            maximum_eta=std::max(maximum_eta,eta);maximum_template=std::max(maximum_template,relative_template);
            maximum_geometry_eta=std::max(maximum_geometry_eta,geometry_eta);
            if(ni==references[rows-95]&&frequency==anchor)
                require(eta<=1e-10&&relative_template<=1e-10,"Geometry self-reference has nonzero motion");
            // This reports the previous CFO preparation target; it is not
            // a geometry acceptance cutoff and never removes a sampled case.
            above_point25+=eta>.25;++counts.motion_points;
            counts.motion_seconds+=std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count();
            std::cout<<"geometry_motion chart="<<ci<<" chart_low_hz="<<edges[ci]<<" chart_high_hz="<<edges[ci+1]
                <<" anchor_hz="<<anchor<<" node="<<ni<<" rows="<<rows<<" clock="<<node.clock<<" xi="<<node.xi
                <<" frequency_hz="<<frequency<<" same_row_reference="<<references[rows-95]
                <<" point_combined_H_norm_upper="<<eta<<" point_CFO_only_H_norm_upper="<<cfo_only_eta[rows-95]
                <<" point_geometry_H_norm_upper="<<geometry_eta<<" max_dictionary_template_relative_change="<<relative_template
                <<" min_dictionary_point_retained_lower="<<retained_lower<<" continuum_enclosure=0\n";
            if(frequency==0.) {
                // Translation parity uses the target geometry's own metric,
                // independently of the same-row motion reference above.
                const auto factor_started=std::chrono::steady_clock::now();auto metric=factor(trial.matrix);
                ++counts.parity_factors;
                counts.factor_seconds+=std::chrono::duration<double>(std::chrono::steady_clock::now()-factor_started).count();
                geometry_translation_parity(f,node,cache_for(node.clock,frequency),trial,metric,
                    dictionary,first_tick,halo,counts);
            }
          }
        }
    }
    require(counts.motion_points==15*13*3&&counts.parity_pairs==15*13*3&&
        work.pulse_caches==81&&work.reference_factors==39&&counts.parity_factors==15&&
        counts.parity_control_rhs==390&&counts.canonical_score_rhs==1170&&linear_cases.size()==405&&
        counts.linear_weight_factors==3&&counts.linear_weight_rhs==39&&
        counts.linear_covariance_recipes==27&&counts.linear_noise_forms==3159,
        "Geometry audit omitted a predeclared case");
    for(const auto& [rows,first,sources]:counts.native_masks)
        std::cout<<"geometry_native_mask rows="<<rows<<" source_first_relative="<<first<<" source_columns="<<sources<<'\n';
    std::cout<<"geometry_work native_matrices="<<work.native_matrices<<" canonical_basis_calls="<<counts.bases
        <<" native_pulse_caches="<<work.pulse_caches<<" reference_factors="<<work.reference_factors
        <<" target_parity_factors="<<counts.parity_factors<<" all_factor_prepare_calls="<<work.factors
        <<" fixed_linear_weight_factors="<<counts.linear_weight_factors<<" fixed_linear_weight_rhs="<<counts.linear_weight_rhs
        <<" normalized_noise_covariance_recipes="<<counts.linear_covariance_recipes
        <<" fixed_linear_noise_quadratic_forms="<<counts.linear_noise_forms
        <<" translated_score_prepare_calls="<<counts.score_prepares
        <<" parity_pairs="<<counts.parity_pairs<<" motion_points="<<counts.motion_points
        <<" reference_and_motion_whitening_rhs="<<counts.whitening_rhs
        <<" parity_control_whitening_rhs="<<counts.parity_control_rhs
        <<" canonical_score_whitening_rhs="<<counts.canonical_score_rhs
        <<" diagnostic_covariance_products="<<work.diagnostic_products
        <<" native_row_source_mask_classes="<<counts.native_masks.size()<<" common_unknown_mask_classes=1"
        <<" verified_zero_padding_entries="<<counts.zero_padding_entries
        <<" max_A_parity="<<counts.maximum_a_parity<<" max_s_parity="<<counts.maximum_s_parity
        <<" max_q_parity="<<counts.maximum_q_parity<<" sampled_max_H_upper="<<maximum_eta
        <<" sampled_max_geometry_H_upper="<<maximum_geometry_eta<<" retained_native_pulse_bytes="<<retained_pulse_bytes
        <<" sampled_max_template_relative_change="<<maximum_template<<" sampled_H_above_point25="<<above_point25<<'\n';
    std::cout<<"geometry_cost native_cache_seconds="<<counts.cache_seconds<<" native_matrix_seconds="<<counts.matrix_seconds
        <<" reference_and_parity_factor_seconds="<<counts.factor_seconds<<" translation_parity_seconds="<<counts.parity_seconds
        <<" geometry_motion_seconds="<<counts.motion_seconds
        <<" fixed_linear_preparation_seconds="<<counts.linear_preparation_seconds
        <<" fixed_linear_noise_preparation_seconds="<<counts.linear_noise_preparation_seconds
        <<" fixed_linear_envelope_seconds="<<counts.linear_evaluation_seconds<<" whole_probe_seconds="
        <<std::chrono::duration<double>(std::chrono::steady_clock::now()-began).count()
        <<" nested_stage_timers=1 complete_receiver_capacity_claim=0\n";
    std::cout<<"geometry_assertions_so_far="<<assertions<<" geometry_parity_and_sampled_motion=passed"
        <<" continuum_certificate=none native_roundoff_certified=0 receiver_qualification=none\n";
    constexpr std::array<const char*,3> filter_names{"full_word","central_eight_symbols","fixed_ridge"};
    bool useful=false;
    for(std::size_t fi=0;fi<linear_summaries.size();++fi) {
        const auto& result=linear_summaries[fi];
        require(result.cases==15*27*13,"Fixed linear-envelope probe omitted a predeclared case");
        const auto positive=result.minimum_normalized_margin>0.;useful|=positive;
        std::cout<<"linear_envelope filter="<<filter_names[fi]<<" cases="<<result.cases
            <<" coordinate=hypothesis_centered per_hypothesis_derotation_required=1"
            <<" constellation_peak="<<constellation_peak<<" nonpositive_margin_cases="<<result.nonpositive
            <<" min_desired_response="<<result.minimum_desired<<" max_nuisance_over_desired="<<result.worst_ratio
            <<" min_normalized_margin="<<result.minimum_normalized_margin
            <<" min_noiseless_same_mask_q_lower="<<result.minimum_q_lower
            <<" min_nominal_SNR_gain_per_postfrontend_noise_variance="<<result.minimum_nominal_gain
            <<" min_guarded_SNR_gain_per_postfrontend_noise_variance="<<result.minimum_guarded_gain
            <<" row95_max_ratio="<<result.row_worst_ratio[0]<<" row96_max_ratio="<<result.row_worst_ratio[1]
            <<" row97_max_ratio="<<result.row_worst_ratio[2]<<" worst_node="<<result.worst_node
            <<" worst_word="<<result.worst_word<<" worst_frequency_hz="<<result.worst_frequency
            <<" min_q_node="<<result.q_lower_witness.node<<" min_q_word="<<result.q_lower_witness.word
            <<" min_q_frequency_hz="<<result.q_lower_witness.frequency
            <<" sampled_noiseless_margin_positive="<<positive<<" noise_qualification=0 continuum_certificate=0\n";
    }
    for(std::size_t pi=0;pi<paired_gains.size();++pi) {
        const auto& pair=paired_gains[pi];
        require(pair.cases==15*27*13,"Paired fixed-filter SNR comparison omitted a case");
        std::cout<<"paired_linear_SNR filter="<<filter_names[pi+1]<<" reference_filter=full_word"
            <<" cases="<<pair.cases<<" nominal_defined_cases="<<pair.nominal_defined
            <<" guarded_defined_cases="<<pair.guarded_defined
            <<" nominal_extrema_domain_complete="<<(pair.nominal_defined==pair.cases)
            <<" guarded_extrema_domain_complete="<<(pair.guarded_defined==pair.cases)
            <<" nominal_min_db="<<pair.nominal.low<<" nominal_max_db="<<pair.nominal.high
            <<" guarded_min_db="<<pair.guarded.low<<" guarded_max_db="<<pair.guarded.high
            <<" normalization=unit_postfrontend_noise_variance noise_tail_probability_qualified=0\n";
        const std::array<std::pair<const char*,const LinearGainExtrema*>,2> kinds{{{"nominal",&pair.nominal},{"guarded",&pair.guarded}}};
        for(const auto& [kind,extrema]:kinds) {
            std::cout<<"paired_linear_SNR_witness filter="<<filter_names[pi+1]<<" kind="<<kind
                <<" min_node="<<extrema->low_witness.node<<" min_word="<<extrema->low_witness.word
                <<" min_frequency_hz="<<extrema->low_witness.frequency
                <<" max_node="<<extrema->high_witness.node<<" max_word="<<extrema->high_witness.word
                <<" max_frequency_hz="<<extrema->high_witness.frequency<<'\n';
        }
    }
    std::cout<<"fixed_linear_feasibility any_predeclared_filter_positive="<<useful
        <<" weight_retuning=0 additional_geometry_samples=0 target_data_rotation_continuum_covered=0"
        <<" operating_statistic_qualification=0\n";
    require(useful,"All three fixed linear filters lack a positive sampled worst-case nuisance margin");
    std::cout<<"assertions="<<assertions<<" fixed_linear_noiseless_feasibility=passed"
        <<" noise_qualification=none continuum_certificate=none receiver_qualification=none\n";
}

long double kb_up(long double value) {
    return std::nextafter(value,std::numeric_limits<long double>::infinity());
}
long double kb_add(long double a,long double b) {return kb_up(a+b);}
long double kb_mul(long double a,long double b) {return kb_up(a*b);}
long double kb_div(long double a,long double b) {return kb_up(a/b);}
struct ScalarKernelBounds {
    long double s0=0.,sd=0.,sd2=0.,t0=0.,t1=0.,edge_g=0.,edge_taps=0.,j=0.,jx=0.;
    long double b0=0.,bx=0.,bc=0.,bf=0.,bxx=0.;
    std::size_t edge_count=0,nonzero_edge_count=0;
};

ScalarKernelBounds scalar_kernel_bounds(const Fixture& f,double clock_bound,bool second_order) {
    constexpr auto Q=std::ptrdiff_t(SsbPulseCache::samples_per_symbol);
    const auto half=static_cast<std::ptrdiff_t>(std::ceil(f.geometry.radius*Q));
    const RrcPulseTable tx(f.p.rolloff,f.geometry.radius);
    std::vector<double> g(static_cast<std::size_t>(2*half+1));
    for(auto i=-half;i<=half;++i)g[static_cast<std::size_t>(i+half)]=f.p.amplitude*tx(double(i)/Q);
    const auto at=[&](std::ptrdiff_t i)->long double {
        return i>=-half&&i<=half?g[static_cast<std::size_t>(i+half)]:0.;
    };
    const auto residue=[](std::ptrdiff_t i) {
        const auto r=i%Q;return static_cast<std::size_t>(r<0?r+Q:r);
    };
    std::array<long double,Q> sums{},differences{};
    ScalarKernelBounds out;
    for(auto i=-half;i<=half;++i) {
        sums[residue(i)]=kb_add(sums[residue(i)],std::abs(at(i)));
        if(std::abs(i)>=half-4)out.edge_g=std::max(out.edge_g,std::abs(at(i)));
    }
    for(auto i=-half-1;i<=half;++i) {
        const auto delta=at(i+1)-at(i);
        const auto upper=std::max(std::abs(std::nextafter(delta,-std::numeric_limits<long double>::infinity())),
            std::abs(kb_up(delta)));
        differences[residue(i)]=kb_add(differences[residue(i)],upper);
    }
    out.s0=*std::max_element(sums.begin(),sums.end());out.sd=*std::max_element(differences.begin(),differences.end());
    if(second_order) {
        std::array<long double,Q> second_differences{};
        for(auto i=-half-2;i<=half;++i) {
            // Multiplication by two is exact for these finite grid values;
            // bracket both signed subtractions before taking an absolute bound.
            const auto first_low=std::nextafter(at(i+2)-2*at(i+1),-std::numeric_limits<long double>::infinity());
            const auto first_high=kb_up(at(i+2)-2*at(i+1));
            const auto low=std::nextafter(first_low+at(i),-std::numeric_limits<long double>::infinity());
            const auto high=kb_up(first_high+at(i));
            second_differences[residue(i)]=kb_add(second_differences[residue(i)],std::max(std::abs(low),std::abs(high)));
        }
        out.sd2=*std::max_element(second_differences.begin(),second_differences.end());
    }
    const auto radius=static_cast<std::ptrdiff_t>(f.frontend.radius());
    const auto one_minus_c=std::nextafter(1.L-clock_bound,-std::numeric_limits<long double>::infinity());
    const auto minimum_advance=std::nextafter(static_cast<long double>(f.geometry.beta)*one_minus_c,
        -std::numeric_limits<long double>::infinity());
    for(auto k=-radius;k<=radius;++k) {
        const auto tap=std::abs(static_cast<long double>(f.frontend.taps[static_cast<std::size_t>(k+radius)]));
        out.t0=kb_add(out.t0,tap);out.t1=kb_add(out.t1,kb_mul(tap,std::abs(k)));
        // Closed comparison is conservative at an exact support boundary.
        const auto distance=std::nextafter((radius-std::abs(k))*minimum_advance,
            -std::numeric_limits<long double>::infinity());
        if(distance<=kb_div(4.,Q)) {
            ++out.edge_count;out.nonzero_edge_count+=tap>0.;out.edge_taps=kb_add(out.edge_taps,tap);
        }
    }
    const auto kappa=kb_div(kb_mul(2.,kb_up(std::numbers::pi_v<long double>)),f.p.sample_rate);
    out.j=kb_mul(25.L/16.,kb_mul(out.edge_g,out.edge_taps));
    out.b0=kb_mul(25.L/16.,kb_mul(out.t0,out.s0));
    out.bx=kb_mul(15.L/8.,kb_mul(Q,kb_mul(out.t0,out.sd)));
    out.bc=kb_mul(kb_div(5.,3.),kb_mul(Q,kb_mul(f.geometry.beta,kb_mul(out.t1,out.sd))));
    out.bf=kb_mul(25.L/16.,kb_mul(kappa,kb_mul(out.t1,out.s0)));
    if(second_order) {
        out.bxx=kb_mul(15.L/4.,kb_mul(Q,kb_mul(Q,kb_mul(out.t0,out.sd2))));
        out.jx=kb_mul(15.L/4.,kb_mul(Q,kb_mul(out.edge_g,out.edge_taps)));
        require(out.sd2>0.&&out.bxx>0.,"Invalid second-difference scalar constant");
    }
    require(out.s0>0.&&out.sd>0.&&out.t0>0.&&out.t1>0.&&out.j>=0.,"Invalid finite-grid scalar constants");
    return out;
}

struct FullScalarModel {
    GeometryNode reference;
    std::vector<std::vector<C>> weights;
    std::vector<double> d_lower,u_upper,m_lower;
    std::vector<std::vector<double>> row_signal_upper;
    std::vector<double> d_x_upper,u_x_upper;
    std::vector<std::vector<double>> row_x_upper;
};
struct ScalarBoundWork {std::size_t node_matrices=0,point_matrices=0,point_words=0,nonvacuous_points=0;};

C source_coefficient(const GeometryMatrix& m,std::size_t row,std::size_t source,std::size_t halo) {
    return source>=halo&&source<halo+16?m.public_columns[row*16+source-halo]:
        m.matrix.a[row*m.matrix.columns+(source<halo?source:source-16)];
}

FullScalarModel full_scalar_model(const Fixture& f,const GeometryNode& reference,
    std::span<const GeometryPublicWord> dictionary,double source_peak,double F,std::size_t halo,std::uint64_t first_tick,
    GeometryWork& geometry_counts,ScalarBoundWork& counts,bool second_order) {
    constexpr unsigned degree=24,count=degree+1;
    std::vector<GeometryMatrix> nodes;nodes.reserve(count);std::array<double,count> angles{};
    for(unsigned n=0;n<count;++n) {
        angles[n]=std::numbers::pi*(double(n)+.5)/count;
        const auto frequency=2*n+1==count?0.:F*std::cos(angles[n]);
        ++work.pulse_caches;
        auto cache=std::make_shared<const SsbPulseCache>(f.pulse.make_cache(reference.clock,frequency));
        nodes.push_back(geometry_matrix(f,reference,frequency,std::move(cache),f.first,first_tick,halo,geometry_counts,second_order));
        ++counts.node_matrices;
    }
    FullScalarModel out;out.reference=reference;
    const auto rows=reference.rows,sources=nodes.front().matrix.source_columns;
    out.d_lower.resize(dictionary.size());out.u_upper.resize(dictionary.size());
    out.m_lower.resize(dictionary.size());out.row_signal_upper.resize(dictionary.size(),std::vector<double>(rows));
    if(second_order) {
        out.d_x_upper.resize(dictionary.size());out.u_x_upper.resize(dictionary.size());
        out.row_x_upper.resize(dictionary.size(),std::vector<double>(rows));
    }
    std::vector<C> d_constant(dictionary.size());std::vector<double> d_nonconstant(dictionary.size());
    std::vector<double> unknown_row_upper(rows),unknown_row_x_upper(second_order?rows:0);
    for(const auto& word:dictionary)out.weights.push_back(geometry_template(nodes[count/2],word));
    for(unsigned k=0;k<count;++k) {
        std::vector<C> coefficient(rows*sources),derivative(second_order?rows*sources:0);
        for(unsigned n=0;n<count;++n) {
            const auto weight=(k?2.:1.)/count*std::cos(k*angles[n]);
            for(std::size_t r=0;r<rows;++r)for(std::size_t j=0;j<sources;++j) {
                coefficient[r*sources+j]+=weight*source_coefficient(nodes[n],r,j,halo);
                if(second_order)derivative[r*sources+j]+=weight*nodes[n].xi_derivative[r*sources+j];
            }
        }
        for(std::size_t r=0;r<rows;++r)for(std::size_t j=0;j<sources;++j)if(j<halo||j>=halo+16) {
            unknown_row_upper[r]+=source_peak*std::abs(coefficient[r*sources+j]);
            if(second_order)unknown_row_x_upper[r]+=source_peak*std::abs(derivative[r*sources+j]);
        }
        for(std::size_t wi=0;wi<dictionary.size();++wi) {
            std::vector<C> s(rows),s_x(second_order?rows:0);
            for(std::size_t r=0;r<rows;++r) {
                for(std::size_t j=0;j<16;++j) {
                    s[r]+=dictionary[wi].values[j]*coefficient[r*sources+halo+j];
                    if(second_order)s_x[r]+=dictionary[wi].values[j]*derivative[r*sources+halo+j];
                }
                out.row_signal_upper[wi][r]+=std::abs(s[r]);
                if(second_order)out.row_x_upper[wi][r]+=std::abs(s_x[r]);
            }
            const auto d=inner(out.weights[wi],s);
            if(!k)d_constant[wi]=d;else d_nonconstant[wi]+=std::abs(d);
            if(second_order)out.d_x_upper[wi]+=std::abs(inner(out.weights[wi],s_x));
            for(std::size_t j=0;j<sources;++j)if(j<halo||j>=halo+16) {
                C cross{},cross_x{};
                for(std::size_t r=0;r<rows;++r) {
                    cross+=std::conj(out.weights[wi][r])*coefficient[r*sources+j];
                    if(second_order)cross_x+=std::conj(out.weights[wi][r])*derivative[r*sources+j];
                }
                out.u_upper[wi]+=source_peak*std::abs(cross);
                if(second_order)out.u_x_upper[wi]+=source_peak*std::abs(cross_x);
            }
        }
    }
    const auto kernel_error=chebyshev_kernel_error(f,F,degree);
    // Raw Catmull derivative coefficient L1 <=3Q replaces readout's5/4;
    // the same finite FIR frequency moment gives this derivative-specific tail.
    const auto derivative_kernel_error=kernel_error*(12./5.)*SsbPulseCache::samples_per_symbol;
    for(std::size_t wi=0;wi<dictionary.size();++wi) {
        double weight_l1=0.;for(auto value:out.weights[wi])weight_l1+=std::abs(value);
        out.d_lower[wi]=std::max(0.,std::abs(d_constant[wi])-d_nonconstant[wi]-16*source_peak*weight_l1*kernel_error);
        out.u_upper[wi]+=nodes.front().matrix.columns*source_peak*weight_l1*kernel_error;
        out.m_lower[wi]=out.d_lower[wi]-out.u_upper[wi];
        for(std::size_t r=0;r<rows;++r) {
            out.row_signal_upper[wi][r]+=unknown_row_upper[r]+sources*source_peak*kernel_error;
            if(second_order)out.row_x_upper[wi][r]+=unknown_row_x_upper[r]+sources*source_peak*derivative_kernel_error;
        }
        if(second_order) {
            out.d_x_upper[wi]+=16*source_peak*weight_l1*derivative_kernel_error;
            out.u_x_upper[wi]+=nodes.front().matrix.columns*source_peak*weight_l1*derivative_kernel_error;
        }
    }
    // Same fixed 27 frequencies as the prior geometry calculation. These
    // compare native rounded values with the ideal analytic enclosure;
    // their tolerance does not certify FFT/DCT or libm arithmetic.
    constexpr std::array<double,14> edges{-280.,-262.5,-245.,-227.5,-210.,-175.,-140.,140.,175.,210.,227.5,245.,262.5,280.};
    std::set<double> points;
    for(std::size_t i=0;i+1<edges.size();++i) {points.insert(edges[i]);points.insert(.5*(edges[i]+edges[i+1]));points.insert(edges[i+1]);}
    require(points.size()==27,"Scalar reference falsifier budget changed");
    for(auto frequency:points) {
        ++work.pulse_caches;auto cache=std::make_shared<const SsbPulseCache>(f.pulse.make_cache(reference.clock,frequency));
        const auto actual=geometry_matrix(f,reference,frequency,std::move(cache),f.first,first_tick,halo,geometry_counts,second_order);
        ++counts.point_matrices;
        for(std::size_t wi=0;wi<dictionary.size();++wi) {
            const auto s=geometry_template(actual,dictionary[wi]);const auto& w=out.weights[wi];
            const auto d=std::abs(inner(w,s));double u=0.;
            for(std::size_t j=0;j<actual.matrix.columns;++j) {
                C cross{};for(std::size_t r=0;r<rows;++r)cross+=std::conj(w[r])*actual.matrix.a[r*actual.matrix.columns+j];
                u+=source_peak*std::abs(cross);
            }
            require(d+2e-9>=out.d_lower[wi]&&u<=out.u_upper[wi]+2e-9,
                "Native scalar response falsified the ideal CFO coefficient enclosure");
            for(std::size_t r=0;r<rows;++r) {
                double b=std::abs(s[r]);
                for(std::size_t j=0;j<actual.matrix.columns;++j)b+=source_peak*std::abs(actual.matrix.a[r*actual.matrix.columns+j]);
                require(b<=out.row_signal_upper[wi][r]+2e-9,"Native raw signal row falsified the CFO coefficient enclosure");
            }
            if(second_order) {
                std::vector<C> s_x(rows);double u_x=0.;
                for(std::size_t r=0;r<rows;++r)for(std::size_t j=0;j<16;++j)
                    s_x[r]+=dictionary[wi].values[j]*actual.xi_derivative[r*sources+halo+j];
                for(std::size_t j=0;j<sources;++j)if(j<halo||j>=halo+16) {
                    C cross{};for(std::size_t r=0;r<rows;++r)cross+=std::conj(w[r])*actual.xi_derivative[r*sources+j];
                    u_x+=source_peak*std::abs(cross);
                }
                require(std::abs(inner(w,s_x))<=out.d_x_upper[wi]+2e-9&&u_x<=out.u_x_upper[wi]+2e-9,
                    "Native projected xi derivative falsified the CFO derivative enclosure");
                for(std::size_t r=0;r<rows;++r) {
                    double row_x=std::abs(s_x[r]);
                    for(std::size_t j=0;j<sources;++j)if(j<halo||j>=halo+16)row_x+=source_peak*std::abs(actual.xi_derivative[r*sources+j]);
                    require(row_x<=out.row_x_upper[wi][r]+2e-9,"Native xi derivative row falsified the CFO derivative enclosure");
                }
            }
            ++counts.point_words;counts.nonvacuous_points+=out.m_lower[wi]>0.;
        }
    }
    std::cout<<"scalar_CFO_reference rows="<<rows<<" clock="<<reference.clock<<" xi="<<reference.xi
        <<" first_kind_nodes=25 degree=24 absolute_low_hz="<<-F<<" absolute_high_hz="<<F
        <<" kernel_interpolation_error="<<kernel_error<<" native_falsifier_points=27"
        <<" geometric_refinement=0 numerical_roundoff_certified=0\n";
    if(second_order)std::cout<<"scalar_xi_derivative_reference rows="<<rows
        <<" derivative_kernel_interpolation_error="<<derivative_kernel_error
        <<" derivative=canonical_cache_symbol_derivative numerical_roundoff_certified=0\n";
    return out;
}

void scalar_bound_probe(bool second_order) {
    const auto started=std::chrono::steady_clock::now();const Fixture f(0.);
    const auto admission=receiver_assumption_bounds(f.p,{});constexpr double Cbound=.0003;
    require(admission.admitted.clock_ppm==300.&&admission.admitted.frequency_hz==280.,"Scalar bound admission changed");
    const auto nodes=geometry_nodes(f,Cbound);const auto dictionary=geometry_dictionary(f);
    require(f.gain==1.,"Scalar kernel constants require the fixed unit bridge gain");
    // Native public QPSK literals round slightly outside the exact unit
    // circle; retain a fixed one-double-ulp source envelope, not a failed
    // strict-unit setup guard or an uncharged alphabet rounding assumption.
    const auto source_peak=std::nextafter(1.,std::numeric_limits<double>::infinity());
    const auto within_source_disk=[&](C value) {
        const auto real=static_cast<long double>(value.real()),imag=static_cast<long double>(value.imag());
        return real*real+imag*imag<=static_cast<long double>(source_peak)*source_peak;
    };
    for(std::uint32_t label=0;label<f.p.constellation;++label)
        require(within_source_disk(square_qam_point(f.p.constellation,label)),"Scalar bound QPSK data exceeds the rounded-unit envelope");
    for(const auto& word:dictionary)for(auto value:word.values)
        require(within_source_disk(value),"Scalar bound public alphabet exceeds the rounded-unit envelope");
    std::array<std::size_t,3> refs{};refs.fill(nodes.size());
    for(std::size_t i=0;i<nodes.size();++i)if(nodes[i].position==1&&(nodes[i].rows!=96||nodes[i].clock==0.))refs[nodes[i].rows-95]=i;
    for(auto index:refs)require(index<nodes.size(),"Scalar row-layout reference missing");
    const auto constants=scalar_kernel_bounds(f,Cbound,second_order);
    const auto support=std::max(f.pulse.support_symbols(Cbound),f.pulse.support_symbols(-Cbound));
    const auto halo=static_cast<std::size_t>(std::ceil(support))+1;
    require(halo==39,"Scalar calculation's fixed 94-source union changed");
    const auto first_tick=static_cast<std::uint64_t>(std::ceil((f.first+f.geometry.radius)/
        (f.geometry.beta*f.geometry.stride)))*f.geometry.stride;
    GeometryWork geometry_counts;ScalarBoundWork counts;std::vector<FullScalarModel> models;models.reserve(3);
    std::cout<<std::setprecision(std::numeric_limits<long double>::max_digits10)
        <<"scalar_kernel_constants S0="<<constants.s0<<" SDelta="<<constants.sd
        <<" T0="<<constants.t0<<" T1="<<constants.t1<<" G_edge_max="<<constants.edge_g
        <<" edge_tap_sum="<<constants.edge_taps<<" edge_tap_count="<<constants.edge_count
        <<" nonzero_edge_tap_count="<<constants.nonzero_edge_count<<" J="<<constants.j
        <<" B0="<<constants.b0<<" Bx="<<constants.bx<<" Bc_deposition="<<constants.bc
        <<" Bf="<<constants.bf<<" constants_positive_sums_outward_long_double=1"
        <<" remaining_arithmetic_outward_certified=0 FFT_DCT_roundoff_certified=0 ideal_finite_builder_only=1\n";
    if(second_order)std::cout<<"scalar_second_kernel_constants SDelta2="<<constants.sd2
        <<" Bxx="<<constants.bxx<<" Jx="<<constants.jx
        <<" cutoff_derivative_comparison_source_L1=2Jx numerical_roundoff_certified=0\n";
    for(auto index:refs)models.push_back(full_scalar_model(f,nodes[index],dictionary,source_peak,280.,halo,first_tick,
        geometry_counts,counts,second_order));
    struct Vertex {double clock,xi;};
    struct Domain {const char* name;std::size_t rows;std::vector<Vertex> vertices;};
    const auto nu=[&](double clock){return f.geometry.beta*f.geometry.stride*(1.+clock);};
    const auto vm=nu(-Cbound),v0=nu(0.),vp=nu(Cbound);
    const std::array<Domain,5> domains{{
        {"row97_negative_clock",97,{{-Cbound,0.},{-Cbound,16.-96*vm},{0.,0.}}},
        {"row96_negative_clock",96,{{-Cbound,16.-96*vm},{-Cbound,vm},{0.,0.},{0.,v0}}},
        {"row96_zero_clock",96,{{0.,0.},{0.,v0}}},
        {"row96_positive_clock",96,{{0.,0.},{0.,v0},{Cbound,0.},{Cbound,16.-95*vp}}},
        {"row95_positive_clock",95,{{0.,v0},{Cbound,16.-95*vp},{Cbound,vp}}}
    }};
    bool every_margin=true,every_q40=true,every_second_margin=true,every_second_q40=true;
    std::size_t bounded_words=0,second_bounded_words=0;
    for(const auto& domain:domains) {
        const auto& model=models[domain.rows-95];std::vector<long double> erosion_rows(domain.rows);
        long double domain_clock_radius=0.,domain_xi_radius=0.;
        for(const auto vertex:domain.vertices)domain_xi_radius=std::max(domain_xi_radius,
            kb_up(std::abs(static_cast<long double>(vertex.xi)-model.reference.xi)));
        for(std::size_t r=0;r<domain.rows;++r) {
            long double maximum_shift=0.,maximum_clock_displacement=0.;
            for(const auto vertex:domain.vertices) {
                const auto dc=static_cast<long double>(vertex.clock)-model.reference.clock;
                const auto dx=static_cast<long double>(vertex.xi)-model.reference.xi+
                    r*static_cast<long double>(f.geometry.beta)*f.geometry.stride*dc;
                maximum_shift=std::max(maximum_shift,kb_up(std::abs(dx)));
                maximum_clock_displacement=std::max(maximum_clock_displacement,kb_up(std::abs(dc)));
            }
            domain_clock_radius=std::max(domain_clock_radius,maximum_clock_displacement);
            erosion_rows[r]=kb_add(kb_add(kb_mul(constants.bx,maximum_shift),kb_mul(constants.bc,maximum_clock_displacement)),kb_mul(4.,constants.j));
        }
        for(std::size_t wi=0;wi<dictionary.size();++wi) {
            const auto& w=model.weights[wi];long double erosion=0.,b_squared=0.,clock_erosion=0.,clock_b_squared=0.,weight_l1=0.;
            for(std::size_t r=0;r<domain.rows;++r) {
                erosion=kb_add(erosion,kb_mul(source_peak,kb_mul(std::abs(w[r]),erosion_rows[r])));
                const auto b=kb_add(model.row_signal_upper[wi][r],kb_mul(source_peak,erosion_rows[r]));b_squared=kb_add(b_squared,kb_mul(b,b));
                const auto ec=kb_add(kb_add(kb_mul(constants.bx,kb_mul(r*f.geometry.beta*f.geometry.stride,domain_clock_radius)),
                    kb_mul(constants.bc,domain_clock_radius)),kb_mul(4.,constants.j));
                clock_erosion=kb_add(clock_erosion,kb_mul(source_peak,kb_mul(std::abs(w[r]),ec)));
                const auto clock_b=kb_add(model.row_signal_upper[wi][r],kb_mul(source_peak,ec));
                clock_b_squared=kb_add(clock_b_squared,kb_mul(clock_b,clock_b));weight_l1+=std::abs(w[r]);
            }
            // One joint erosion, because known and unknown columns partition
            // the all-integer-source bound. M is the fixed rounded-unit
            // envelope checked against every actual source alphabet value.
            const auto margin=static_cast<long double>(model.m_lower[wi])-erosion;
            const auto positive=std::max(0.L,margin);
            const auto q_lower=positive*positive/(power(w)*b_squared);
            // A local sufficient xi radius around THIS reference only. It
            // does not certify hypothetical new slab centers or allocate them.
            const auto qroot=std::sqrt(.40L),weight_norm=std::sqrt(static_cast<long double>(power(w)));
            const auto numerator=model.m_lower[wi]-clock_erosion-qroot*weight_norm*std::sqrt(clock_b_squared);
            const auto denominator=source_peak*constants.bx*(weight_l1+qroot*weight_norm*std::sqrt(static_cast<long double>(domain.rows)));
            const auto local_xi_halfwidth=numerator>0.?numerator/denominator:0.;
            require(std::isfinite(double(erosion))&&std::isfinite(double(q_lower)),"Scalar erosion bound is nonfinite");
            every_margin&=margin>0.;every_q40&=q_lower>.40;++bounded_words;
            std::cout<<"scalar_full_strip domain="<<domain.name<<" rows="<<domain.rows<<" word="<<wi
                <<" reference_D_lower="<<model.d_lower[wi]<<" reference_U_upper="<<model.u_upper[wi]
                <<" reference_margin_lower="<<model.m_lower[wi]<<" joint_weighted_erosion="<<double(erosion)
                <<" erosion_over_reference_D="<<(model.d_lower[wi]>0.?double(erosion/model.d_lower[wi]):std::numeric_limits<double>::infinity())
                <<" uniform_margin_lower="<<double(margin)<<" uniform_same_mask_q_lower="<<double(q_lower)
                <<" reference_local_xi_halfwidth_q40="<<double(local_xi_halfwidth)
                <<" local_radius_diagnostic_only=1 new_slab_centers_qualified=0"
                <<" ideal_arithmetic_enclosure_candidate=1 numerical_roundoff_certified=0\n";
            if(second_order) {
                const auto h=domain_xi_radius;
                const auto xi_linear=h*(model.d_x_upper[wi]+model.u_x_upper[wi]);
                const auto row_quadratic=kb_mul(.5L,kb_mul(constants.bxx,kb_mul(h,h)));
                const auto row_cut=kb_add(kb_mul(4.,constants.j),kb_mul(2.,kb_mul(constants.jx,h)));
                long double xi_quadratic=0.,clock_part=0.,cut_part=0.,second_b_squared=0.;
                for(std::size_t r=0;r<domain.rows;++r) {
                    const auto row_clock=kb_add(kb_mul(constants.bx,kb_mul(r*f.geometry.beta*f.geometry.stride,domain_clock_radius)),
                        kb_mul(constants.bc,domain_clock_radius));
                    const auto mw=kb_mul(source_peak,std::abs(w[r]));
                    xi_quadratic=kb_add(xi_quadratic,kb_mul(mw,row_quadratic));
                    clock_part=kb_add(clock_part,kb_mul(mw,row_clock));
                    cut_part=kb_add(cut_part,kb_mul(mw,row_cut));
                    const auto remainder=kb_add(kb_add(row_quadratic,row_clock),row_cut);
                    const auto second_b=kb_add(kb_add(model.row_signal_upper[wi][r],kb_mul(h,model.row_x_upper[wi][r])),
                        kb_mul(source_peak,remainder));
                    second_b_squared=kb_add(second_b_squared,kb_mul(second_b,second_b));
                }
                const auto second_erosion=xi_linear+xi_quadratic+clock_part+cut_part;
                const auto second_margin=static_cast<long double>(model.m_lower[wi])-second_erosion;
                const auto second_positive=std::max(0.L,second_margin);
                const auto second_q=second_positive*second_positive/(power(w)*second_b_squared);
                require(std::isfinite(double(second_erosion))&&std::isfinite(double(second_q)),"Second-order scalar bound is nonfinite");
                every_second_margin&=second_margin>0.;every_second_q40&=second_q>.40;++second_bounded_words;
                std::cout<<"scalar_second_full_strip domain="<<domain.name<<" rows="<<domain.rows<<" word="<<wi
                    <<" xi_radius="<<double(h)<<" clock_radius="<<double(domain_clock_radius)
                    <<" projected_Dx_upper="<<model.d_x_upper[wi]<<" projected_Ux_upper="<<model.u_x_upper[wi]
                    <<" xi_linear_erosion="<<double(xi_linear)<<" xi_quadratic_erosion="<<double(xi_quadratic)
                    <<" clock_erosion="<<double(clock_part)<<" cutoff_erosion="<<double(cut_part)
                    <<" total_erosion="<<double(second_erosion)<<" uniform_margin_lower="<<double(second_margin)
                    <<" uniform_same_mask_q_lower="<<double(second_q)
                    <<" first_order_margin_lower="<<double(margin)<<" first_order_q_lower="<<double(q_lower)
                    <<" geometric_refinement=0 ideal_arithmetic_enclosure_candidate=1 numerical_roundoff_certified=0\n";
            }
        }
    }
    require(counts.node_matrices==75&&counts.point_matrices==81&&counts.point_words==1053&&bounded_words==65&&
        work.pulse_caches==156&&work.factors==0&&work.covariance_products==0&&work.diagnostic_products==0,
        "Cheap scalar bound exceeded its fixed preparation/falsifier budget");
    require(geometry_counts.xi_derivative_matrices==(second_order?156U:0U)&&second_bounded_words==(second_order?65U:0U),
        "Second-order scalar extension exceeded its same-geometry work budget");
    std::cout<<"scalar_bound_work CFO_node_matrices="<<counts.node_matrices<<" native_point_matrices="<<counts.point_matrices
        <<" native_point_word_falsifiers="<<counts.point_words<<" positive_reference_margin_falsifiers="<<counts.nonvacuous_points
        <<" full_strip_word_bounds="<<bounded_words<<" pulse_caches="<<work.pulse_caches<<" factors="<<work.factors
        <<" covariance_products="<<work.covariance_products<<" diagnostic_products="<<work.diagnostic_products
        <<" source_peak="<<source_peak<<" bridge_gain=1 xi_refinement=0 additional_filter_search=0 whole_probe_seconds="
        <<std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count()<<'\n';
    if(second_order)std::cout<<"scalar_second_work native_xi_derivative_matrices="<<geometry_counts.xi_derivative_matrices
        <<" maximum_xi_value_parity="<<geometry_counts.maximum_xi_value_parity
        <<" full_strip_word_bounds="<<second_bounded_words<<" additional_geometry_points=0 additional_pulse_caches=0\n";
    std::cout<<"assertions="<<assertions<<" scalar_bound_calculation=passed"
        <<" all_full_strip_margins_positive="<<every_margin<<" all_full_strip_q_above_point40="<<every_q40
        <<" uniform_margin_outcome="<<(every_margin?"closed":"not_closed")
        <<" uniform_q40_outcome="<<(every_q40?"closed":"not_closed")
        <<" source_model=ideal_finite_cache_builder native_roundoff_certified=0 receiver_qualification=none\n";
    if(second_order)std::cout<<"scalar_second_bound_calculation=passed all_full_strip_margins_positive="<<every_second_margin
        <<" all_full_strip_q_above_point40="<<every_second_q40
        <<" uniform_margin_outcome="<<(every_second_margin?"closed":"not_closed")
        <<" uniform_q40_outcome="<<(every_second_q40?"closed":"not_closed")
        <<" source_model=ideal_finite_cache_builder native_roundoff_certified=0 receiver_qualification=none\n";
}

void run(bool motion,bool charts,bool covariance,bool raw_tail) {
    Fixture f;constexpr double fc=-.179982;
    auto m=f.matrix(fc);auto p=factor(m);const auto d=sensitivity(m,p);
    std::cout<<std::setprecision(17)<<"scope=ideal_finite_cache_algebra native_roundoff_certified=0"
        <<" channel=acoustic_short profile_snr=-3 Fs="<<f.p.sample_rate<<" Rs="<<f.p.symbol_rate
        <<" clock="<<f.clock<<" fc="<<fc<<" first_symbol="<<f.first<<" rows="<<m.rows
        <<" nuisance="<<m.columns<<" ridge="<<m.ridge<<" raw_to_metric="
        <<power(whiten(p,m.s))/power(m.s)<<" ridge_condition_upper="<<d.condition_upper
        <<" covariance_derivative_upper="<<d.covariance_derivative<<" A1_whitened_frobenius="<<d.a1
        <<" covariance_derivative_spectral_estimate="<<d.covariance_spectral_estimate
        <<" s1_metric="<<d.s1<<" kernel_second_uniform="<<f.kernel_second_bound
        <<" input_sha256="<<input_hash(m)<<'\n';
    require(m.rows<=128&&m.columns<=384,"Matrix probe escaped its bounded geometry");
    // Derivative identity checks are native-cache falsifiers, not the proof of
    // a continuum remainder. The proof uses the finite absolute moment above.
    constexpr double dh=1e-3;const auto plus=f.matrix(fc+dh),minus=f.matrix(fc-dh);
    double derivative_error=0.,derivative_scale=0.;
    for(std::size_t i=0;i<m.a.size();++i) {
        derivative_error=std::max(derivative_error,std::abs((plus.a[i]-minus.a[i])/(2.*dh)-m.a1[i]));
        derivative_scale=std::max(derivative_scale,std::abs(m.a1[i]));
    }
    require(derivative_error<1e-7*std::max(1.,derivative_scale),"Native centered pulse derivative disagrees");
    std::cout<<"native_derivative_max_error="<<derivative_error<<'\n';
    std::mt19937_64 random(0x6672657175656e63ULL);std::normal_distribution<double> normal;
    std::vector<C> algebraic_target(m.rows);for(auto& v:algebraic_target)v={normal(random),normal(random)};
    verify_ridge_metric(m,p,algebraic_target);
    RemainderAudit remainder;std::size_t resolved_cells=0,nonvacuous_cell_comparisons=0;
    for(const auto h:{.18,30.,100.,280.})for(const auto present:{false,true}) {
        const auto true_delta=.5*h;
        const auto truth=f.matrix(fc+true_delta);
        // Pure matrix vectors, never a transmitted or simulated waveform.
        const auto y=present?rotate(m,truth.s,-true_delta,f.p.sample_rate):algebraic_target;
        const auto cell=cell_bound(f,m,p,d,y,h);
        const auto center_q=quality(p,m.s,y);
        const auto native=f.native_score(fc,y);
        require(std::abs(center_q-native.measures.squared_coherence)<2e-10,
            "Captured matrix score differs from canonical score_word");
        double sampled_max=0.,minimum_retained=1.;
        for(const auto fraction:{-1.,-.5,0.,.5,1.}) {
            const auto delta=h*fraction;const auto trial=f.matrix(fc+delta);const auto trial_p=factor(trial);
            const auto trial_y=rotate(m,y,delta,f.p.sample_rate);
            audit_remainders(f,m,trial,y,trial_y,delta,remainder);
            const auto q=quality(trial_p,trial.s,trial_y);sampled_max=std::max(sampled_max,q);
            const auto retained=power(whiten(trial_p,trial.s))/power(trial.s);
            minimum_retained=std::min(minimum_retained,retained);
            if(cell.resolved) {
                require(q<=cell.quality_upper+2e-9,"Frequency-cell bound missed a native finite score");
                require(retained+2e-9>=cell.retained_lower,"Frequency-cell observability bound missed native score");
                nonvacuous_cell_comparisons+=2;
            }
        }
        resolved_cells+=cell.resolved;
        std::cout<<"cell half_width_hz="<<h<<" target="<<(present?"public_at_midpoint":"fixed_algebraic_vector")
            <<" absolute_low_hz="<<fc-h<<" absolute_high_hz="<<fc+h
            <<" eta="<<cell.eta<<" alpha="<<cell.alpha<<" beta="<<cell.beta
            <<" resolved="<<cell.resolved<<" q_center="<<center_q<<" q_sample_max="<<sampled_max
            <<" q_upper="<<cell.quality_upper<<" retained_sample_min="<<minimum_retained
            <<" retained_lower="<<cell.retained_lower
            <<" point_only_misses_strong="<<(center_q<=.30&&sampled_max>=.80)<<'\n';
    }
    require(remainder.comparisons==120,"Remainder audit did not cover every finite point");
    require(resolved_cells>0&&nonvacuous_cell_comparisons>0,"All frequency-cell comparisons were vacuous");
    std::cout<<"remainder_comparisons="<<remainder.comparisons<<" max_A_remainder_ratio="<<remainder.a_ratio
        <<" max_s_remainder_ratio="<<remainder.s_ratio<<" max_y_remainder_ratio="<<remainder.y_ratio
        <<" resolved_cells="<<resolved_cells<<" nonvacuous_cell_comparisons="<<nonvacuous_cell_comparisons<<'\n';
    if(motion) {
        actual_hull_motion(f);
        // Excellent locks may reach this actual native regularizer floor.
        // The .001-holdout fixture above is not worst-case conditioning.
        actual_hull_motion(Fixture(0.));
    }
    if(charts) {chart_union(f);chart_union(Fixture(0.));}
    bool coverage_closed=true;
    if(covariance) {
        const auto F=receiver_assumption_bounds(f.p,{}).admitted.frequency_hz;
        const auto global=pulse_polynomial(f,F,24);
        const auto ordinary=chart_union(f,&global,true,raw_tail);
        const auto floor=chart_union(Fixture(0.),&global,true,raw_tail);
        coverage_closed=ordinary&&floor;
    }
    #if defined(__unix__) || defined(__APPLE__)
    rusage usage{};
    if(getrusage(RUSAGE_SELF,&usage)==0) {
        const auto rss=static_cast<std::uint64_t>(usage.ru_maxrss);
        #if defined(__APPLE__)
        const auto kib=rss/1024;
        #else
        const auto kib=rss;
        #endif
        std::cout<<"process_peak_rss_kib="<<kib<<" includes_legacy_controls_and_native_falsifiers=1"
            <<" operating_DSP_workspace_qualification=0\n";
    }
    #endif
    require(coverage_closed,"Bounded covariance-chart probe did not close the full quiet union and positive cells");
    std::cout<<"assertions="<<assertions<<" finite_matrix_discriminator=passed"
        <<" receiver_qualification=none timing_continuum_certificate=none\n";
}
}
int main(int argc,char** argv)try {
    require(argc==1||(argc==2&&(std::string_view(argv[1])=="--motion"||std::string_view(argv[1])=="--charts"||
        std::string_view(argv[1])=="--covariance-charts"||std::string_view(argv[1])=="--raw-tail-covariance"||
        std::string_view(argv[1])=="--geometry"||std::string_view(argv[1])=="--scalar-bound"||
        std::string_view(argv[1])=="--scalar-second-bound")),
        "Use --motion, --charts, --covariance-charts, --raw-tail-covariance, --geometry, --scalar-bound or --scalar-second-bound");
    if(argc==2&&std::string_view(argv[1])=="--geometry")geometry_probe();
    else if(argc==2&&(std::string_view(argv[1])=="--scalar-bound"||std::string_view(argv[1])=="--scalar-second-bound"))
        scalar_bound_probe(std::string_view(argv[1])=="--scalar-second-bound");
    else run(argc==2&&std::string_view(argv[1])=="--motion",argc==2&&std::string_view(argv[1])=="--charts",
        argc==2&&(std::string_view(argv[1])=="--covariance-charts"||std::string_view(argv[1])=="--raw-tail-covariance"),
        argc==2&&std::string_view(argv[1])=="--raw-tail-covariance");
}
catch(const std::exception& e){std::cerr<<"assertions="<<assertions<<" error="<<e.what()<<'\n';return 1;}
