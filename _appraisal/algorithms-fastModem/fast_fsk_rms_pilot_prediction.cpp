#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <span>
#include <stdexcept>
#include <vector>

using C=std::complex<double>;
using Row=std::vector<double>;
using Matrix=std::vector<Row>;
constexpr double tau=2*std::numbers::pi, sample_rate=48000., symbol=.032;
constexpr double data_center=35.5*symbol;
constexpr std::array word{3,2,0,0,0,2,0,1,1,1,2,1,0,3,3,3,1,3,0,2,2,2,3,2,0,3,0,1};
constexpr unsigned tones=4, axes=8, columns=2*(3*word.size()-tones), outputs=tones*axes;
using Features=std::array<double,columns>;
using Target=std::array<double,outputs>;
using PilotGroups=std::array<std::vector<double>,tones>;
using Rows=std::array<Row,axes>;

double frequency(unsigned tone) {return 4000.+(double(tone)-1.5)*31.25;}

double dot(std::span<const double> left,std::span<const double> right) {
    double result=0.;
    for(std::size_t i=0;i<left.size();++i) result+=left[i]*right[i];
    return result;
}

constexpr std::array<int,44> distributed_calendar(bool cycle=false) {
    std::array<int,44> result{};
    for(unsigned k=0;k<16;++k) result[((2*k+1)*result.size())/32]=-1;
    unsigned pilot=0;
    for(auto& slot:result) if(slot>=0) {
        slot=cycle?static_cast<int>(pilot%tones):word[pilot];
        ++pilot;
    }
    return result;
}

PilotGroups pilot_centers(unsigned target_slot=35,bool distributed=false,bool cycle=false) {
    PilotGroups result;
    const auto target_center=(target_slot+.5)*symbol;
    const auto dispersed=distributed_calendar(cycle);
    for(int group=-1;group<=1;++group)
        for(std::size_t slot=0;slot<(distributed?dispersed.size():word.size());++slot) {
            const auto tone=distributed?dispersed[slot]:word[slot];
            if(tone>=0) result[tone].push_back((group*44.+double(slot)+.5)*symbol-target_center);
        }
    return result;
}

double largest_nearest_same_tone(const PilotGroups& pilots) {
    double largest=0.;
    for(const auto& times:pilots) {
        double nearest=10.;
        for(double time:times) nearest=std::min(nearest,std::abs(time));
        largest=std::max(largest,nearest);
    }
    return largest;
}

double centered_time(unsigned n,unsigned i) {
    return (double(i)-.5*(n-1.))/sample_rate;
}

Rows data_rows(unsigned n) {
    Rows result;
    for(unsigned j=0;j<axes;++j) {
        auto& row=result[j];row.resize(n);
        for(unsigned i=0;i<n;++i) {
            const auto phase=tau*frequency(j/2)*centered_time(n,i);
            row[i]=j%2?std::sin(phase):std::cos(phase);
        }
        for(unsigned pass=0;pass<2;++pass)
            for(unsigned k=0;k<j;++k) {
                const auto coefficient=dot(row,result[k]);
                for(unsigned i=0;i<n;++i) row[i]-=coefficient*result[k][i];
            }
        const auto norm=std::sqrt(dot(row,row));
        for(auto& value:row) value/=norm;
    }
    return result;
}

// (exp(i 2πνt)−1)/ν, without cancellation close to zero.
C secant(double nu,double time) {
    if(time==0.) return {};
    const double phase=tau*nu*time;
    if(nu==0.) return {0.,tau*time};
    return std::polar(1.,phase/2)*C(0.,tau*time*std::sin(phase/2)/(phase/2));
}

Features pilot_atom(const PilotGroups& centers,unsigned n,double delay,double nu,C gain) {
    Features result{};
    const auto sinc_arg=std::numbers::pi*nu*n/sample_rate;
    const auto sinc=nu==0.?1.:std::sin(sinc_arg)/sinc_arg;
    const auto whitening=std::sqrt(n/2.);
    unsigned at=0;
    for(unsigned tone=0;tone<tones;++tone) {
        const auto level=gain*whitening*sinc*std::polar(1.,-tau*(frequency(tone)+nu)*delay);
        auto sum=secant(nu,centers[tone][0]);
        for(unsigned j=1;j<centers[tone].size();++j) {
            const auto z=secant(nu,centers[tone][j]);
            const auto h=level*(sum-double(j)*z)/std::sqrt(double(j*(j+1)));
            result[at++]=h.real();
            result[at++]=h.imag();
            sum+=z;
        }
    }
    if(at!=columns) throw std::runtime_error("Pilot basis width changed");
    return result;
}

Target data_atom(const Rows& q,unsigned n,double delay,double nu,C gain) {
    Target result{};
    for(unsigned tone=0;tone<tones;++tone) {
        const auto level=gain*std::polar(1.,-tau*(frequency(tone)+nu)*delay);
        for(unsigned i=0;i<n;++i) {
            const auto t=centered_time(n,i);
            const auto x=std::real(level*std::polar(1.,tau*frequency(tone)*t)*secant(nu,t));
            for(unsigned row=0;row<axes;++row) result[tone*axes+row]+=x*q[row][i];
        }
    }
    return result;
}

struct Atom { double delay,nu; C level; Features a; Target b; };

std::vector<Atom> atoms(const Rows& rows,const PilotGroups& centers,unsigned n,
                        std::span<const double> delays,std::span<const double> dopplers) {
    std::vector<Atom> result;
    for(double delay:delays)
        for(double nu:dopplers)
            for(C gain:{C{1,0},C{0,1}})
                result.push_back({delay,nu,gain,pilot_atom(centers,n,delay,nu,gain),
                    data_atom(rows,n,delay,nu,gain)});
    return result;
}

Matrix lower_factor(const Matrix& gram,double ridge) {
    Matrix lower(columns,Row(columns));
    for(unsigned i=0;i<columns;++i)
        for(unsigned j=0;j<=i;++j) {
            auto value=gram[i][j]+(i==j?ridge:0.);
            for(unsigned k=0;k<j;++k) value-=lower[i][k]*lower[j][k];
            if(i==j&&!(value>0.)) throw std::runtime_error("Regularized Gram lost rank");
            lower[i][j]=i==j?std::sqrt(value):value/lower[j][j];
        }
    return lower;
}

Row solve(const Matrix& lower,Row rhs) {
    for(unsigned i=0;i<columns;++i) {
        for(unsigned j=0;j<i;++j) rhs[i]-=lower[i][j]*rhs[j];
        rhs[i]/=lower[i][i];
    }
    for(auto i=columns;i-->0;) {
        for(unsigned j=i+1;j<columns;++j) rhs[i]-=lower[j][i]*rhs[j];
        rhs[i]/=lower[i][i];
    }
    return rhs;
}

struct Metric {
    std::array<double,tones> maximum{};
    double squared_mean{};
};

Metric measure(std::span<const Atom> grid,const Matrix& weights) {
    Metric result;
    for(const auto& atom:grid)
        for(unsigned tone=0;tone<tones;++tone) {
            double energy=0.;
            for(unsigned row=0;row<axes;++row) {
                const auto i=tone*axes+row;
                const double observed=weights.empty()?0.:dot(weights[i],atom.a);
                const auto delta=atom.b[i]-observed;
                energy+=delta*delta;
            }
            result.maximum[tone]=std::max(result.maximum[tone],std::sqrt(energy));
            result.squared_mean+=energy;
        }
    result.squared_mean/=grid.size()*tones;
    return result;
}

struct Fit { Matrix weight; double noise_gain, penalty, train_peak; };

Fit choose_fit(std::span<const Atom> train,double max_noise) {
    Matrix gram(columns,Row(columns)),rhs(outputs,Row(columns));
    for(const auto& atom:train)
        for(unsigned i=0;i<columns;++i) {
            for(unsigned j=0;j<=i;++j) gram[i][j]+=atom.a[i]*atom.a[j];
            for(unsigned row=0;row<outputs;++row) rhs[row][i]+=atom.a[i]*atom.b[row];
        }
    const auto baseline=measure(train,{});
    auto best=Fit{{},0.,0.,*std::ranges::max_element(baseline.maximum)};
    for(double penalty:{.001,.01,.1,1.,10.,100.,1000.,10000.,100000.,1000000.}) {
        const auto factor=lower_factor(gram,penalty);
        Matrix weights;
        double norm_squared=0;
        for(const auto& right:rhs) {
            auto w=solve(factor,right);
            norm_squared+=dot(w,w);
            weights.push_back(std::move(w));
        }
        auto norm=std::sqrt(norm_squared);
        if(norm>max_noise) {
            for(auto& w:weights) for(auto& value:w) value*=max_noise/norm;
            norm=max_noise;
        }
        const auto receipt=measure(train,weights);
        const auto peak=*std::ranges::max_element(receipt.maximum);
        if(peak<best.train_peak) best={std::move(weights),norm,penalty,peak};
    }
    return best;
}

void show(const char* label, std::span<const Atom> grid,const Matrix& weights) {
    const auto base=measure(grid,{}),after=measure(grid,weights);
    std::cout<<label<<" atoms="<<grid.size()<<" peak_baseline_or_residual=";
    for(unsigned k=0;k<tones;++k)
        std::cout<<(k?",":"")<<base.maximum[k]<<"/"<<after.maximum[k];
    std::cout<<" mean_squared="<<base.squared_mean<<"/"<<after.squared_mean<<'\n';
}

// Proper Gaussian tap formed by convolving white input with a normalized
// sine on [0,support]. Its covariance is zero outside that interval.
double compact_covariance(double lag,double support) {
    const auto fraction=std::abs(lag)/support;
    if(fraction>=1.) return 0.;
    const auto angle=std::numbers::pi*fraction;
    return (1.-fraction)*std::cos(angle)+std::sin(angle)/std::numbers::pi;
}

void independent_pilot_innovation(const Rows& q,unsigned n,double support,double midpoint_gap) {
    constexpr double declared_rms=.25;
    const auto motion_share=4.*support*support*declared_rms*declared_rms;
    const auto nearest_gap=midpoint_gap+centered_time(n,0);
    constexpr double causal_allowance=.001+50./sample_rate;
    if(!(nearest_gap>support+causal_allowance)) throw std::runtime_error("Gaussian innovation overlaps a pilot");
    std::vector<double> centered_covariance(n*n);
    for(unsigned i=0;i<n;++i)
        for(unsigned j=0;j<n;++j) {
            const auto a=centered_time(n,i),b=centered_time(n,j);
            centered_covariance[i*n+j]=compact_covariance(a-b,support)-
                compact_covariance(a,support)-compact_covariance(b,support)+1.;
        }
    std::cout<<"pilot_independent_innovation support_s="<<support<<" nearest_gap_s="<<nearest_gap
            <<" share="<<motion_share<<" trace_per_total_path_power=";
    for(unsigned tone=0;tone<tones;++tone) {
        double trace=0.;
        for(unsigned i=0;i<n;++i)
            for(unsigned j=0;j<n;++j) {
                double row_product=0.;
                for(const auto& axis:q) row_product+=axis[i]*axis[j];
                const auto lag=(double(i)-j)/sample_rate;
                trace+=row_product*centered_covariance[i*n+j]*
                    std::cos(tau*frequency(tone)*lag)*motion_share*.5;
            }
        std::cout<<(tone?",":"")<<trace;
    }
    std::cout<<'\n';
}

int main() {
    std::cout<<std::setprecision(11);
    constexpr std::array train_delay{0.,.00025,.0005,.00075,.001};
    constexpr std::array held_delay{.000031,.000113,.000193,.000437,.000613,.000733,.000937,.000998};
    constexpr std::array train_nu{-100.,-37.,-10.,-4.,-2.,-1.5,-1.,-.5,-.25,-.125,0.,
        .125,.25,.5,1.,1.5,2.,4.,10.,37.,100.};
    constexpr std::array held_nu{-173.,-72.,-38.,-15.,-7.5,-3.,-1.302083333,-.67,-.33,-.21,-.035,
        .035,.21,.33,.67,1.302083333,3.,7.5,15.,38.,72.,173.};
    constexpr std::array two_line{-0.25,0.25};
    constexpr std::array rare_sideband{-37.,37.};
    constexpr std::array rank_one{0.};
    std::vector<double> dense_train_nu, dense_held_nu;
    for(int i=-400;i<=400;++i) dense_train_nu.push_back(.05*i);
    for(int i=-400;i<400;++i) dense_held_nu.push_back(.05*(i+.5));
    dense_train_nu.insert(dense_train_nu.end(),train_nu.begin(),train_nu.end());
    dense_held_nu.insert(dense_held_nu.end(),held_nu.begin(),held_nu.end());
    for(unsigned n:{891,934}) {
        const auto q=data_rows(n);
        const auto center=pilot_centers();
        const auto train=atoms(q,center,n,train_delay,train_nu);
        const auto chosen=choose_fit(train,2.);
        std::cout<<"width="<<n<<" row_norm_cap="<<chosen.noise_gain<<" penalty="<<chosen.penalty
                 <<" training_peak="<<chosen.train_peak<<"\n";
        show("held",atoms(q,center,n,held_delay,held_nu),chosen.weight);
        show("symmetric_0.25",atoms(q,center,n,held_delay,two_line),chosen.weight);
        show("rare_symmetric_37",atoms(q,center,n,held_delay,rare_sideband),chosen.weight);
        show("normalized_dc_tangent",atoms(q,center,n,held_delay,rank_one),chosen.weight);
        const auto dense_train=atoms(q,center,n,train_delay,dense_train_nu);
        const auto dense=choose_fit(dense_train,2.);
        std::cout<<"dense_width="<<n<<" noise_gain="<<dense.noise_gain<<" penalty="<<dense.penalty
                 <<" training_peak="<<dense.train_peak<<"\n";
        show("dense_held",atoms(q,center,n,held_delay,dense_held_nu),dense.weight);
        show("dense_symmetric_0.25",atoms(q,center,n,held_delay,two_line),dense.weight);
        show("dense_rare_symmetric_37",atoms(q,center,n,held_delay,rare_sideband),dense.weight);
        show("dense_normalized_dc_tangent",atoms(q,center,n,held_delay,rank_one),dense.weight);
        independent_pilot_innovation(q,n,.2,data_center-28.*symbol);

        // Hold out the distributed DATA position with the widest distance
        // from its closest same-tone pilot over all four legal labels.
        constexpr auto calendar=distributed_calendar();
        double worst_gap=0.;
        unsigned worst_slot=0;
        for(unsigned slot=0;slot<calendar.size();++slot) {
            if(calendar[slot]>=0) continue;
            const auto distance=largest_nearest_same_tone(pilot_centers(slot,true));
            if(distance>worst_gap) {
                worst_gap=distance;
                worst_slot=slot;
            }
        }
        const auto dispersed=pilot_centers(worst_slot,true);
        const auto dispersed_train=atoms(q,dispersed,n,train_delay,dense_train_nu);
        const auto dispersed_fit=choose_fit(dispersed_train,2.);
        std::cout<<"distributed_width="<<n<<" worst_data_slot="<<worst_slot
                 <<" nearest_same_tone_worst_s="<<worst_gap<<" noise_gain="
                 <<dispersed_fit.noise_gain<<" training_peak="<<dispersed_fit.train_peak<<'\n';
        show("distributed_held",atoms(q,dispersed,n,held_delay,dense_held_nu),dispersed_fit.weight);
        show("distributed_symmetric_0.25",atoms(q,dispersed,n,held_delay,two_line),dispersed_fit.weight);
        independent_pilot_innovation(q,n,.004,.5*symbol);

        constexpr auto cyclic=distributed_calendar(true);
        double cyclic_gap=0.;
        unsigned cyclic_slot=0;
        for(unsigned slot=0;slot<cyclic.size();++slot) {
            if(cyclic[slot]>=0) continue;
            const auto gap=largest_nearest_same_tone(pilot_centers(slot,true,true));
            if(gap>cyclic_gap) {
                cyclic_gap=gap;
                cyclic_slot=slot;
            }
        }
        const auto cyclic_pilots=pilot_centers(cyclic_slot,true,true);
        const auto cyclic_train=atoms(q,cyclic_pilots,n,train_delay,dense_train_nu);
        const auto cyclic_fit=choose_fit(cyclic_train,2.);
        std::cout<<"interleaved_cycle_width="<<n<<" worst_data_slot="<<cyclic_slot
                 <<" nearest_same_tone_worst_s="<<cyclic_gap<<" noise_gain="
                 <<cyclic_fit.noise_gain<<" training_peak="<<cyclic_fit.train_peak<<'\n';
        show("interleaved_cycle_held",atoms(q,cyclic_pilots,n,held_delay,dense_held_nu),cyclic_fit.weight);
    }
}
