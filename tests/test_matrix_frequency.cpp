#include "datapump/matrix/session.hpp"
#include "matrix/frequency_path.hpp"
#include "matrix/power_envelope.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <iostream>
#include <limits>
#include <numbers>
#include <random>
#include <stdexcept>
#include <vector>

using namespace datapump::matrix;
namespace {
void check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
void envelope() {
    constexpr int n=8192;
    const detail::PowerEnvelope full(AveragePower::full,1);
    check(peak_fraction(AveragePower::full)==1&&full.gain(0,n)==1&&full.gain(n/3,n)==1,
          "full drive changed");
    for(const auto setting:{AveragePower::tenth,AveragePower::voice,AveragePower::half}) {
        const detail::PowerEnvelope a(setting,0), b(setting,1);
        const auto mean=average_fraction(setting);
        double energy=0,dc=0,minimum=1,maximum=0;
        std::array<std::complex<double>,7> harmonics{};
        for(int i=0;i<n;++i) {
            const auto g=a.gain(i,n);
            check(g>0&&g<1&&std::abs(g-b.gain(n-i,n))<1e-13,"tone schedule envelope lost symmetry");
            minimum=std::min(minimum,g*g);
            maximum=std::max(maximum,g*g);
            energy+=g*g/n;
            dc+=g/n;
            for(std::size_t j=0;j<harmonics.size();++j)
                harmonics[j]+=std::polar(g/n,2*std::numbers::pi*(j+1)*i/n);
        }
        double near=dc*dc;
        for(auto c:harmonics)near+=2*std::norm(c);
        check(std::abs(minimum/mean-.98)<1e-8&&std::abs(maximum/mean-1.02)<1e-8&&
              std::abs(maximum-peak_fraction(setting))<1e-8&&maximum<=peak_fraction(setting),
              "settled courtesy crest disagrees with the RF planner");
        check(a.gain(n,n)==b.gain(0,n)&&std::abs(a.gain(n-1,n)-a.gain(n,n))<2e-8,
              "courtesy stepped at a word boundary");
        check(std::abs(energy-mean)<1e-12&&dc*dc/energy>.99995&&dc*dc/energy<.99996&&
              (energy-near)/energy<2e-9,"changed envelope energy or coherent response");
    }
}
void curve() {
    const std::array knots{SimulationFrequency{0,2}, SimulationFrequency{2,6}, SimulationFrequency{4,-2}};
    detail::FrequencyPath path(knots);
    check(path.frequency(-1)==2 && path.frequency(1)==4 && path.frequency(3)==2 &&
          path.frequency(5)==-2, "frequency interpolation or extrapolation");
    check(std::abs(path.cycles(.25)+.4375)<1e-12 &&
          std::abs(path.cycles(2.25)-.375)<1e-12 &&
          std::abs(path.cycles(4.25)+.5)<1e-12, "analytic emitted phase integral");
    for (double edge : {0.,2.,4.}) {
        const double step=1.e-7;
        const auto rotation=[](double c){return std::polar(1.,2*std::numbers::pi*c);};
        check(std::abs(rotation(path.cycles(edge-step))-rotation(path.cycles(edge+step)))<1.e-5,
              "frequency knot reset phase");
    }
    const auto rejects=[](std::vector<SimulationFrequency> data) {
        try { detail::FrequencyPath invalid(data); } catch(const std::invalid_argument&) {return true;}
        return false;
    };
    check(rejects({{0,1},{0,2}}) && rejects({{1,1},{0,2}}) &&
          rejects({{0,std::numeric_limits<double>::quiet_NaN()}}) &&
          rejects({{1.e10,0}}) && rejects({{0,1.e7}}) &&
          rejects(std::vector<SimulationFrequency>(1026)), "unbounded frequency path accepted");
}
void sampled() {
    const Profile profile{.copies=1};
    const auto key=datapump::Crypto::amateur();
    const Search search{.ordinal_count=1,.carrier_radius_hz=31.25,.workers=1,.compute=Compute::cpu,
                        .keep_detector=false,.spread=false};
    const std::array<std::uint16_t,1> payloads{173};
    Simulation channel{.channel=Channel::flat,.block_en0_db=100,.carrier_hz=0,
        .drift_hz_per_second=0,.clock_ppm=0,.arrival_seconds=0,.delay_ms=0,.spread_hz=0};
    unsigned data=0,complete=0;
    const auto capture=[&](const Simulation& settings) {
        std::vector<Sample> out;
        data=complete=0;
        (void)simulate(profile,key,search,payloads,settings,[&](SessionUpdate update){
            for (const auto& receipt:update.receipts) {
                if(receipt.decision==Decision::data&&receipt.payload==payloads.front())++data;
                if(receipt.decision==Decision::complete)++complete;
            }
        },{},{},{},[&](CaptureRow row){
            check(row.first_sample==out.size(),"non-contiguous observed capture");
            out.insert(out.end(),row.iq.begin(),row.iq.end());
        });
        return out;
    };
    const auto ordinary=capture(channel);
    channel.courtesy=AveragePower::voice;
    const auto voice=capture(channel);
    check(voice.size()==ordinary.size()&&data==1&&complete==1,"courtesy lost DATA or physical closure");
    double full_energy=0,reduced_energy=0;
    for(std::size_t i=0;i<ordinary.size();++i) {
        full_energy+=std::norm(ordinary[i]);
        reduced_energy+=std::norm(voice[i]);
    }
    check(std::abs(reduced_energy/full_energy-.2)<.001,"courtesy did not reach the sampled signal");
    const double seconds=profile.block_samples()/profile.iq_rate_hz();
    channel.full_drive_intervals={{0,seconds/2}};
    const auto changed=capture(channel);
    check(changed.size()==ordinary.size()&&data==1&&complete==1,"Auto transition lost DATA or closure");
    double early=0,late=0;
    for(std::size_t i=0;i<profile.block_samples();++i) {
        if(i<profile.block_samples()/4)early+=std::norm(changed[i]-ordinary[i]);
        if(i>3*profile.block_samples()/4)late+=std::norm(changed[i]-voice[i]);
    }
    check((early+late)/full_energy<1e-6,"Auto failed to change the emitted signal within a train");
    channel.full_drive_intervals.clear();
    channel.courtesy=AveragePower::full;
    channel.path_frequencies={{0,17.},{1,23.},{2,-11.}};
    const detail::FrequencyPath path(channel.path_frequencies);
    auto shifted=capture(channel);
    check(shifted.size()==ordinary.size(),"frequency path changed capture duration");
    double error=0,energy=0;
    for (std::size_t i=0;i<ordinary.size();++i) {
        const auto expected=std::complex<double>(ordinary[i])*std::polar(1.,2*std::numbers::pi*path.cycles(double(i)/profile.iq_rate_hz()));
        error+=std::norm(std::complex<double>(shifted[i])-expected);energy+=std::norm(expected);
    }
    check(error/energy<1.e-4,"sampled curve lost emitted phase or chunk continuity");
    channel.channel=Channel::bounded_rays;
    constexpr int delay=16;
    channel.delay_ms=1000.*delay/profile.iq_rate_hz();
    const auto echoed=capture(channel);
    std::mt19937_64 random(channel.seed^0x965d607bc54f3289ULL);
    const auto echo_phase=std::polar(1.,2*std::numbers::pi*std::generate_canonical<double,53>(random));
    error=0;energy=0;
    const auto value=[&](std::size_t i) {
        return i<ordinary.size()?std::complex<double>(ordinary[i])*
            std::polar(1.,2*std::numbers::pi*path.cycles(double(i)/profile.iq_rate_hz())):std::complex<double>{};
    };
    for (std::size_t i=delay;i<echoed.size();++i) {
        const auto expected=(value(i)+echo_phase*value(i-delay))*std::sqrt(.5);
        error+=std::norm(std::complex<double>(echoed[i])-expected);energy+=std::norm(expected);
    }
    check(error/energy<1.e-4,"echo did not retain its emission phase and delayed tail");
    channel.channel=Channel::flat;channel.delay_ms=0;
    channel.path_frequencies={{0,15000},{10,15000}};
    const auto lost=capture(channel);
    energy=0;for (const auto& x:lost)energy+=std::norm(x);
    check(energy/lost.size()<.01&&data==0,"off-channel satellite signal aliased into the receiver");
    channel.oscillators=SimulationOscillators{.wander=false};
    channel.path_frequencies.clear();channel.common_doppler_hz=.9;
    const auto scalar=capture(channel);
    channel.common_doppler_hz=.2;channel.path_frequencies={{0,.7},{20,.7}};
    const auto composed=capture(channel);
    check(data==1&&complete==1&&scalar.size()==composed.size(),
          "declared transmitter frequency did not reach actual DATA and closure");
    error=0;energy=0;
    for(std::size_t i=0;i<scalar.size();++i) {
        error+=std::norm(scalar[i]-composed[i]);energy+=std::norm(scalar[i]);
    }
    check(error/energy<1.e-4,"emitted frequency did not add to common Doppler with declared clocks");
}
}
int main() try {
    curve();envelope();sampled();std::cout<<"Matrix emitted frequency checks passed\n";
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
