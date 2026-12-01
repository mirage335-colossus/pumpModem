// Exact ridge-projector algebra on the production native pulse/Projection.
// Including the canonical implementation exposes its private numerical helper
// to this bounded component test; there is no copied receiver implementation.
#include "../src/fast/ssb_local_fir.cpp"
#include <chrono>
#include <iostream>
#include <random>
#include <stdexcept>

using namespace datapump::fast;
using namespace datapump::fast::detail;
namespace {
using Clock=std::chrono::steady_clock;
void require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
double relative(C a,C b) {return std::abs(a-b)/std::max({1e-12,std::abs(a),std::abs(b)});}
void paired(std::size_t taps,double ridge,bool duplicate) {
    const auto profile=capacity_profile(Channel::ssb);
    const auto frontend=make_ssb_frontend_geometry(profile.sample_rate,profile.carrier_hz);
    const SsbPulse pulse(profile,frontend);
    const Geometry geometry{frontend.radius(),frontend.decimation,frontend.radius(),
        profile.symbol_rate/profile.sample_rate,single_carrier_pulse_radius(profile),0.};
    const Grid grid{0.,taps,100e-6,.37,0.,
        std::make_shared<const SsbPulseCache>(pulse.make_cache(100e-6,0.))};
    std::vector<C> samples(10000);
    const SsbAcquisitionView view{frontend.radius(),frontend.decimation,samples};
    constexpr std::size_t first=1024,last=1040;
    const SingleCarrierSchedule schedule(profile,WaveformContext(profile,{},0));
    const auto basis=make_basis(geometry,grid,view,geometry.range(grid,first,last),{});
    require(bool(basis),"Native pulse basis was unavailable");
    const auto labels=make_labels(*basis,[&](std::size_t k)->std::optional<C> {
        if(k<first||k>=last)return {};
        return schedule.training_symbol(k-first);
    });
    require(basis->samples.size()<labels.count,"Fixture did not exercise the smaller dual shape");
    Knot left{basis->first_tick-100.,{}},right{basis->first_tick+500.,{}};
    left.gains[0]={.8,.2};right.gains[0]={.77,.24};
    if(taps>9){left.gains[9]={.35,-.1};right.gains[9]={.31,-.06};}
    if(taps>18){left.gains[18]={-.08,.04};right.gains[18]={-.07,.02};}
    const Bridge bridge(left,right);
    Gains single_gain{},zero_slope{};single_gain[taps-1]={.6,.8};
    Gains dense_gain{},dense_slope{};
    for(std::size_t a=0;a<taps;++a) {
        dense_gain[a]={.2/(a+1),-.1/(a+1)};
        dense_slope[a]={.001/(a+1),.002/(a+1)};
    }
    Projection primal(basis->samples.size(),labels.count,ridge,false);
    std::vector<C> expected(basis->samples.size()),second(expected.size()),target(expected.size());
    std::mt19937_64 random(0x674d23+taps);std::normal_distribution<double> normal(0.,1.);
    std::vector<C> unknown(labels.count);for(auto& value:unknown)value={normal(random),normal(random)};
    std::vector<C> batched(basis->columns),dense_batched(basis->columns),single_batched(basis->columns);
    for(std::size_t row=0;row<expected.size();++row) {
        const auto gain=bridge.at(basis->tick(row));
        require(coefficient_row(*basis,row,gain,bridge.slopes,bridge.static_tap(),batched)&&
                coefficient_row(*basis,row,dense_gain,dense_slope,{},dense_batched)&&
                coefficient_row(*basis,row,single_gain,zero_slope,taps-1,single_batched),
            "Finite row coefficient formation failed");
        for(std::size_t k=0;k<basis->columns;++k) {
            const auto value=coefficient(*basis,row,k,gain,bridge.slopes,bridge.static_tap());
            require(value==batched[k]&&
                    coefficient(*basis,row,k,dense_gain,dense_slope,{})==dense_batched[k],
                "Row batching changed a sparse or dense native coefficient");
            C dense{};
            for(std::size_t a=0;a<taps;++a)if(gain[a]!=C{}||bridge.slopes[a]!=C{}) {
                const auto term=basis->at(row,k,a);
                dense+=ssb_affine_path({term.value,{},term.moment,{}},gain[a],bridge.slopes[a]);
            }
            require(value==dense,"Exact active-tap enumeration changed a native coefficient");
            const auto singleton=coefficient(*basis,row,k,single_gain,zero_slope,taps-1);
            const auto term=basis->at(row,k,taps-1);
            require(singleton==ssb_affine_path({term.value,{},term.moment,{}},single_gain[taps-1],{}),
                "Exact singleton specialization changed a native coefficient");
            require(singleton==single_batched[k],"Row batching changed an exact singleton coefficient");
            if(const auto label=labels.known[k]) {
                expected[row]+=value* *label;
                second[row]+=value* *label*C{.2+.03*(k%3),-.1};
            } else primal.columns[row*labels.count+labels.unknown_index(k)]=value;
        }
        if(duplicate)for(std::size_t k=1;k<labels.count;k+=7)
            primal.columns[row*labels.count+k]=primal.columns[row*labels.count+k-1]*C{1.,1e-9};
        target[row]=expected[row]+.1*C{normal(random),normal(random)};
        for(std::size_t k=0;k<labels.count;++k)target[row]+=primal.columns[row*labels.count+k]*unknown[k];
    }
    auto invalid_gain=dense_gain;invalid_gain[0]={std::numeric_limits<double>::quiet_NaN(),0.};
    require(!coefficient_row(*basis,0,invalid_gain,dense_slope,{},batched),"Nonfinite row gain escaped validation");
    auto invalid_slope=dense_slope;invalid_slope[0]={0.,std::numeric_limits<double>::infinity()};
    require(!coefficient_row(*basis,0,dense_gain,invalid_slope,{},batched),"Nonfinite row slope escaped validation");
    require(coefficient_row(*basis,0,zero_slope,zero_slope,{},batched)&&
        std::ranges::all_of(batched,[](C value){return value==C{};}),"Zero row changed a coefficient");
    for(auto& value:dense_gain)value*=1e100;
    require(coefficient_row(*basis,0,dense_gain,dense_slope,{},batched),"Finite extreme row failed formation");
    for(std::size_t k=0;k<basis->columns;++k)
        require(batched[k]==coefficient(*basis,0,k,dense_gain,dense_slope,{}),"Extreme finite row changed a coefficient");
    Projection dual(basis->samples.size(),labels.count,ridge,true);
    dual.columns=primal.columns;
    auto pool=std::make_shared<SsbWorkPool>(4);
    HermitianBand serial_gram,parallel_gram;std::size_t serial_scratch=0,parallel_scratch=0;
    require(accumulate_packed_gram(serial_gram,primal.columns,primal.rows,primal.count,{},serial_scratch)&&
            accumulate_packed_gram(parallel_gram,primal.columns,primal.rows,primal.count,{},parallel_scratch,pool.get()),
        "Paired native Gram construction failed");
    for(std::size_t i=0;i<labels.count;++i)
        require(std::ranges::equal(serial_gram.lower_row(i),parallel_gram.lower_row(i)),
            "Parallel Gram changed an ordered native accumulation");
    Projection pooled(basis->samples.size(),labels.count,ridge,true,pool.get());pooled.columns=primal.columns;
    const auto start=Clock::now();require(primal.prepare({}),"Primal native factor failed");
    const auto py=primal.eliminate(target,{}),pa=primal.eliminate(expected,{}),pb=primal.eliminate(second,{});
    const auto primal_seconds=std::chrono::duration<double>(Clock::now()-start).count();
    const auto dual_start=Clock::now();require(dual.prepare({}),"Dual native factor failed");
    const auto dy=dual.eliminate(target,{}),da=dual.eliminate(expected,{}),db=dual.eliminate(second,{});
    const auto dual_seconds=std::chrono::duration<double>(Clock::now()-dual_start).count();
    require(pooled.prepare({}),"Parallel dual native factor failed");
    const auto pooled_y=pooled.eliminate(target,{}),pooled_a=pooled.eliminate(expected,{}),pooled_b=pooled.eliminate(second,{});
    require(pooled_y&&pooled_a&&pooled_b&&*pooled_y==*dy&&*pooled_a==*da&&*pooled_b==*db&&
            pool->started_helpers()>0,"Parallel Gram changed a native solve/whitening or did not execute");
    require(py&&pa&&pb&&dy&&da&&db,"Native projector transform failed");
    double worst=0.;
    for(const auto& pair:std::array{std::pair{&*py,&*dy},std::pair{&*pa,&*da},std::pair{&*pb,&*db}})
        worst=std::max(worst,relative(power(*pair.first),power(*pair.second)));
    worst=std::max(worst,relative(inner(*pa,*py),inner(*da,*dy)));
    worst=std::max(worst,relative(inner(*pa,*pb),inner(*da,*db)));
    std::vector<C> pe(py->size()),de(dy->size());
    for(std::size_t i=0;i<pe.size();++i)pe[i]=(*py)[i]-(*pa)[i];
    for(std::size_t i=0;i<de.size();++i)de[i]=(*dy)[i]-(*da)[i];
    worst=std::max(worst,relative(power(pe),power(de)));
    std::array<C,2> original_fit{},dual_fit{};
    for(const bool use_dual:{false,true}) {
        const auto& a=use_dual?*da:*pa;const auto& b=use_dual?*db:*pb;const auto& y=use_dual?*dy:*py;
        HermitianBand factor;factor.reset(2,1);
        factor.lower_row(0)[0]=inner(a,a);
        factor.lower_row(1)[0]=inner(b,a);factor.lower_row(1)[1]=inner(b,b);
        std::array<C,2> rhs{inner(a,y),inner(b,y)};
        require(factor.factor(ridge/innovation_variance)==HermitianBand::FactorResult::complete&&factor.solve_in_place(rhs),
            "Paired gain fit failed");
        (use_dual?dual_fit:original_fit)=rhs;
    }
    for(std::size_t k=0;k<2;++k)worst=std::max(worst,relative(original_fit[k],dual_fit[k]));
    std::cout<<"projection_dual taps="<<taps<<" ridge="<<ridge<<" duplicated_columns="<<duplicate
             <<" rows="<<expected.size()<<" unknown_columns="<<labels.count<<" worst_relative_difference="<<worst
             <<" primal_seconds="<<primal_seconds<<" dual_seconds="<<dual_seconds
             <<" primal_workspace="<<primal.workspace()<<" dual_workspace="<<dual.workspace()<<'\n';
    require(worst<2e-5,"Dual projector changed a paired norm/cross/error or gain fit");
}
void gram_invalid_controls() {
    auto pool=std::make_shared<SsbWorkPool>(4);
    constexpr std::size_t rows=64,count=128;
    std::vector<C> values(rows*count,C{.2,.3});HermitianBand factor;std::size_t workspace=0;
    values.back()={std::numeric_limits<double>::infinity(),0.};
    require(!accumulate_packed_gram(factor,values,rows,count,{},workspace,pool.get()),
        "Parallel Gram accepted nonfinite input");
    values.back()={std::numeric_limits<double>::quiet_NaN(),0.};
    require(!accumulate_packed_gram(factor,values,rows,count,{},workspace,pool.get()),
        "Parallel Gram accepted NaN input");
    values.back()={.2,.3};std::stop_source stop;stop.request_stop();
    require(!accumulate_packed_gram(factor,values,rows,count,stop.get_token(),workspace,pool.get()),
        "Stopped parallel Gram published a factor");
    require(!accumulate_packed_gram(factor,std::span(values).first(values.size()-1),rows,count,{},workspace,pool.get()),
        "Parallel Gram accepted a malformed matrix");
}
}
int main()try {
    gram_invalid_controls();
    for(const auto taps:{1U,13U,19U,25U})for(const auto ridge:{1e-3,1e-8})paired(taps,ridge,false);
    for(const auto taps:{19U,25U})paired(taps,1e-8,true);
    std::cout<<"Native dual projection contract passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
