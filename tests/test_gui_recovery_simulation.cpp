#include "../src/gui/recovery/plan.hpp"
#include "../src/gui/recovery/simulation.hpp"
#include "datapump/satellite/catalog.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace datapump::gui::recovery_ui;

namespace {
constexpr double epoch=1798070400.; // exact FT4 slot near synthetic closest approach
void check(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}
unsigned target(int norad) {
    const auto modes=datapump::satellite::catalog();
    for(unsigned i=0;i<modes.size();++i)if(modes[i].norad==norad)return i;
    throw std::runtime_error("Missing simulation target");
}
double energy(const SimAudio& signal,const SimAudio& noise) {
    double sum=0;
    for(std::size_t i=0;i<signal.pcm.size();++i) {
        const double diff=signal.pcm[i]-noise.pcm[i];
        sum+=diff*diff;
    }
    return sum/signal.pcm.size();
}
void to108() {
    const auto id=target(44881);
    const double dial=ft_center(id)-1500;
    const auto noise=simulate(id,Scenario::silent,Antenna::omni,50,epoch,dial,1);
    check(noise.pcm.size()==120000&&noise.signal_seconds==0,"empty relay generated a signal");
    double previous_gate=0;
    for(const auto scenario:{Scenario::intermittent,Scenario::random}) {
        double elapsed=-1;
        for(const auto antenna:{Antenna::omni,Antenna::fixed,Antenna::random}) {
            double previous=-1.e9,last_energy=0,first=0;
            for(double watts:{50.,150.,1500.}) {
                const auto capture=simulate(id,scenario,antenna,watts,epoch,dial,1);
                const double measured=energy(capture,noise);
                check(capture.pcm.size()==noise.pcm.size()&&
                      std::ranges::all_of(capture.pcm,[](float x){return std::isfinite(x);}),
                      "invalid synthetic PCM");
                check(capture.signal_seconds>0&&capture.signal_seconds<9.&&
                      std::isfinite(capture.cn0_db_hz)&&capture.cn0_db_hz>=previous&&
                      measured>0&&measured>=last_energy*.999,
                      "missing outage, invalid budget or received energy fell with higher drive");
                check(antenna==Antenna::omni?capture.gain_dbi==0.:
                      capture.gain_dbi>=-15.&&capture.gain_dbi<=12.,"implausible antenna gain");
                if(elapsed<0)elapsed=capture.signal_seconds;
                check(elapsed==capture.signal_seconds,"changing the link changed the outage schedule");
                if(watts==50.)first=capture.cn0_db_hz;
                // 30 times the ground power cannot buy 14.77 dB under the stressed shared limit.
                if(watts==1500.)check(capture.cn0_db_hz-first<14.,
                                      "stressed relay acted as an unlimited amplifier");
                std::cout<<"TO-108 "<<(scenario==Scenario::intermittent?"cyclic":"stochastic")
                         <<" antenna "<<int(antenna)<<" "<<watts<<" W · "<<capture.cn0_db_hz
                         <<" dB-Hz · "<<capture.signal_seconds<<" s in filter · energy "<<measured<<'\n';
                previous=capture.cn0_db_hz;last_energy=measured;
            }
        }
        check(elapsed!=previous_gate,"random opening duplicated the periodic case");
        previous_gate=elapsed;
    }
    const auto a=simulate(id,Scenario::random,Antenna::random,50,epoch,dial,1);
    const auto b=simulate(id,Scenario::random,Antenna::random,50,epoch+7.5,dial,1);
    check(std::equal(a.pcm.begin()+60000,a.pcm.end(),b.pcm.begin()),"overlapping visits changed the scene");
    // Independent draws can both land in sidelobes with identical gain.
    bool varied=false;
    for(int n=1;n<=32&&!varied;++n) {
        const auto c=simulate(id,Scenario::random,Antenna::random,50,epoch+15.*n,dial,1);
        varied=a.gain_dbi!=c.gain_dbi;
    }
    check(varied,"random pointing never changed");
}
void controls() {
    for(int norad:{44909,43803,39444,43700}) {
        const auto id=target(norad);
        const double dial=ft_center(id)-1500.;
        const auto stable=simulate(id,Scenario::stable,Antenna::omni,50,epoch,dial,2);
        const auto silent=simulate(id,Scenario::silent,Antenna::omni,50,epoch,dial,2);
        check(std::abs(stable.signal_seconds-10.08)<.001&&energy(stable,silent)>0.,
              "two complete scheduled FT4 frames did not reach a centered receiver");
        const auto shifted=simulate(id,Scenario::displaced,Antenna::omni,50,epoch,dial,2);
        check(std::abs(shifted.tone0_hz-ft_center(id))>ft_center(id)*8/299792.458&&
              shifted.signal_seconds==0.&&shifted.pcm==silent.pcm,
              "displaced signal folded into the nominal receiver band");
        const auto found=simulate(id,Scenario::displaced,Antenna::omni,50,epoch,shifted.tone0_hz-1500.,2);
        check(found.signal_seconds>2.&&energy(found,silent)>0.,"retuning could not recover displaced downlink");
        const auto interference=simulate(id,Scenario::interference,Antenna::omni,50,epoch,dial,2);
        check(energy(interference,stable)>0.,"missing unrelated terrestrial caller");
    }
    bool rejected=false;
    try {simulate(target(25544),Scenario::stable,Antenna::omni,50,epoch,145e6,1);}
    catch(const std::invalid_argument&) {rejected=true;}
    check(rejected,"FM satellite simulated a linear relay");
}
}
int main() {
    try {
        to108();controls();
        std::cout<<"Satellite recovery channel checks passed\n";
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
