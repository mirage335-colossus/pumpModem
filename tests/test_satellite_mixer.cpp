#include "../src/gui/matrix/ic7100_mixer.hpp"

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace datapump::gui::matrix_ui;
void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
}

int main() {
    try {
        const auto db=ic7100_pcm_gain_db(105,0,128,1,-12800,100);
        check(db && *db==-23., "ALSA dB scale conversion");
        const auto low=ic7100_pcm_gain_db(0,0,128,1,-12800,0x10000u|100u);
        check(low && std::isinf(*low) && *low<0, "muted scale endpoint");
        const auto middle=ic7100_pcm_gain_db(64,0,128,4,-12800,0);
        check(middle && *middle==-64., "min/max conversion");
        const auto muted=ic7100_pcm_gain_db(0,0,128,5,-12800,0);
        check(muted && std::isinf(*muted), "muted min/max endpoint");
        check(!ic7100_pcm_gain_db(105,0,128,2,-12800,100) &&
              !ic7100_pcm_gain_db(105,0,128,3,-12800,100) &&
              !ic7100_pcm_gain_db(129,0,128,1,-12800,100) &&
              !ic7100_pcm_gain_db(1,1,1,1,-12800,100) &&
              !ic7100_pcm_gain_db(1,0,128,1,-12800,0), "unsupported metadata accepted");
        for(unsigned format:{1,4,5}) {
            const auto step=format==1?100u:0u;
            check(ic7100_pcm_target(0,128,format,-12800,step,{105,105},{1,1},-12)==116,
                  "paired codec did not select the measured playback setting");
            for(const auto& raw:std::vector<std::vector<long>>{{105},{118,118},{128,128},{104,105},{0,0},{97,97}})
                check(!ic7100_pcm_target(0,128,format,-12800,step,raw,{1},-12),
                      "unrecognized, attenuated deliberately, or already stronger playback changed");
            check(!ic7100_pcm_target(0,128,format,-12800,step,{105,105},{1,0},-12)&&
                  !ic7100_pcm_target(0,127,format,-12800,step,{105,105},{1},-12)&&
                  !ic7100_pcm_target(0,128,format,-12800,step,{116,116},{1,1},-12),
                  "mute or unknown codec range changed");
            for(long raw:{116,119,120})
                check(ic7100_pcm_target(0,128,format,-12800,step,{raw,raw},{1,1},-8,true)==120,
                      "recognized −12 through −8 dB pair must be eligible for UHF reference");
            check(!ic7100_pcm_target(0,128,format,-12800,step,{121,121},{1,1},-8,true)&&
                  !ic7100_pcm_target(0,128,format,-12800,step,{105,105},{1,0},-8,true),
                  "stronger operator setting or mismatched pair must not be changed");
        }
        check(!ic7100_weak_drive_profile({})&&!ic7100_weak_drive_profile(0)&&ic7100_weak_drive_profile(44)&&
              !ic7100_weak_drive_profile(45),"USB drive guard");
        const Ic7100MatrixDrivePolicy allowed{
            .requested=true,.native=true,.automatic_radio=true,.selected_watts=0,
            .routine_relay=true,.automatic_ptt=true,.full_envelope=true,
            .scheduled=true,.fixed_channel=true};
        for(double gain:{.0001,.5,.95,1.})
            check(ic7100_matrix_drive_requested(true,false,gain),
                  "software attenuation also removed the prepared mixer reference");
        for(double gain:{-1.,0.,1.05,1.75,std::numeric_limits<double>::quiet_NaN()})
            check(!ic7100_matrix_drive_requested(true,false,gain),"mute or boost requested mixer change");
        check(!ic7100_matrix_drive_requested(false,false,.5)&&!ic7100_matrix_drive_requested(true,true,.5),
              "manual or calibrated playback requested mixer change");
        check(ic7100_matrix_drive_allowed(allowed),"ordinary scheduled native drive was excluded");
        auto so50=allowed;
        so50.routine_relay=false;so50.coded_mfsk=true;so50.tx_dial_hz=145850000.;so50.applied_watts=50.;
        check(ic7100_so50_drive_allowed(so50,27607,true,44),"SO-50 field-reference fallback excluded");
        for(auto member:{&Ic7100MatrixDrivePolicy::requested,&Ic7100MatrixDrivePolicy::native,
                         &Ic7100MatrixDrivePolicy::automatic_radio,&Ic7100MatrixDrivePolicy::automatic_ptt,
                         &Ic7100MatrixDrivePolicy::full_envelope,&Ic7100MatrixDrivePolicy::scheduled,
                         &Ic7100MatrixDrivePolicy::fixed_channel,&Ic7100MatrixDrivePolicy::coded_mfsk}) {
            auto denied=so50;denied.*member=false;
            check(!ic7100_so50_drive_allowed(denied,27607,true,44),"SO-50 fallback lost a required eligibility condition");
        }
        for(int id:{25544,101101,44909})
            check(!ic7100_so50_drive_allowed(so50,id,true,44),"SO-50 PCM reference leaked to another relay");
        check(!ic7100_so50_drive_allowed(so50,27607,false,44)&&
              !ic7100_so50_drive_allowed(so50,27607,true,{})&&
              !ic7100_so50_drive_allowed(so50,27607,true,43)&&
              !ic7100_so50_drive_allowed(so50,27607,true,45),"SO-50 waveform or USB MOD reference was guessed");
        for(double watts:{0.,25.,49.9,100.}) {
            auto denied=so50;denied.applied_watts=watts;
            check(!ic7100_so50_drive_allowed(denied,27607,true,44),"SO-50 fallback ignored actual Auto 50 W setting");
        }
        for(double watts:{1.,50.,std::numeric_limits<double>::quiet_NaN()}) {
            auto denied=so50;denied.selected_watts=watts;
            check(!ic7100_so50_drive_allowed(denied,27607,true,44),"SO-50 fallback overwrote an explicit RF policy");
        }
        for(double hz:{145840000.,435850000.,std::numeric_limits<double>::quiet_NaN()}) {
            auto denied=so50;denied.tx_dial_hz=hz;
            check(!ic7100_so50_drive_allowed(denied,27607,true,44),"SO-50 fallback ignored the actual uplink band");
        }
        auto so131=so50;
        so131.tx_dial_hz=145925000.;
        check(ic7100_so131_drive_requested(true,false,1.),"SO-131 full-volume native request excluded");
        for(double gain:{.0001,.5,.95,0.,-1.,1.05,std::numeric_limits<double>::quiet_NaN()})
            check(!ic7100_so131_drive_requested(true,false,gain),"SO-131 changed a user TX Volume setting");
        check(!ic7100_so131_drive_requested(false,false,1.)&&
              !ic7100_so131_drive_requested(true,true,1.),"SO-131 manual or calibrated playback requested a codec loan");
        check(ic7100_so131_drive_allowed(so131,101101,true,44),"SO-131 measured paired-codec reference excluded");
        for(auto member:{&Ic7100MatrixDrivePolicy::requested,&Ic7100MatrixDrivePolicy::native,
                         &Ic7100MatrixDrivePolicy::automatic_radio,&Ic7100MatrixDrivePolicy::automatic_ptt,
                         &Ic7100MatrixDrivePolicy::full_envelope,&Ic7100MatrixDrivePolicy::scheduled,
                         &Ic7100MatrixDrivePolicy::fixed_channel,&Ic7100MatrixDrivePolicy::coded_mfsk}) {
            auto denied=so131;denied.*member=false;
            check(!ic7100_so131_drive_allowed(denied,101101,true,44),"SO-131 codec loan lost a required guard");
        }
        for(int id:{25544,27607,44909})
            check(!ic7100_so131_drive_allowed(so131,id,true,44),"SO-131 codec reference leaked to another satellite");
        check(!ic7100_so131_drive_allowed(so131,101101,false,44)&&
              !ic7100_so131_drive_allowed(so131,101101,true,{})&&
              !ic7100_so131_drive_allowed(so131,101101,true,43)&&
              !ic7100_so131_drive_allowed(so131,101101,true,45),"SO-131 grid or USB MOD reference was guessed");
        for(double watts:{0.,25.,49.9,100.,std::numeric_limits<double>::quiet_NaN()}) {
            auto denied=so131;denied.applied_watts=watts;
            check(!ic7100_so131_drive_allowed(denied,101101,true,44),"SO-131 reference ignored applied Auto 50 W");
        }
        for(double watts:{-1.,1.,50.,std::numeric_limits<double>::quiet_NaN()}) {
            auto denied=so131;denied.selected_watts=watts;
            check(!ic7100_so131_drive_allowed(denied,101101,true,44),"SO-131 reference overrode an explicit watt policy");
        }
        for(double hz:{145850000.,145920000.,145930000.,435925000.,std::numeric_limits<double>::quiet_NaN()}) {
            auto denied=so131;denied.tx_dial_hz=hz;
            check(!ic7100_so131_drive_allowed(denied,101101,true,44),"SO-131 reference ignored its measured uplink");
        }
        for(double hz:{145921000.,145928000.}) {
            auto doppler=so131;doppler.tx_dial_hz=hz;
            check(ic7100_so131_drive_allowed(doppler,101101,true,44),"SO-131 reference rejected normal uplink Doppler");
        }
        auto strong=allowed;
        strong.coded_mfsk=true;
        strong.tx_dial_hz=435.1e6;
        strong.applied_watts=35.;
        check(ic7100_matrix_strong_drive_allowed(strong),"Auto at actual full UHF power was excluded");
        strong.coded_mfsk=false;
        check(!ic7100_matrix_strong_drive_allowed(strong),"uncoded format received stronger drive");
        strong.coded_mfsk=true;
        for(double hz:{145.9e6,1.2e9,std::numeric_limits<double>::quiet_NaN()}) {
            auto denied=strong;
            denied.tx_dial_hz=hz;
            check(!ic7100_matrix_strong_drive_allowed(denied),"unexpected frequency received stronger drive");
        }
        for(double watts:{0.,20.,34.99,40.,std::numeric_limits<double>::quiet_NaN()}) {
            auto denied=strong;
            denied.applied_watts=watts;
            check(!ic7100_matrix_strong_drive_allowed(denied),"non-full UHF power received stronger drive");
        }
        for(auto member:{&Ic7100MatrixDrivePolicy::requested,&Ic7100MatrixDrivePolicy::native,
                         &Ic7100MatrixDrivePolicy::automatic_radio,&Ic7100MatrixDrivePolicy::routine_relay,
                         &Ic7100MatrixDrivePolicy::automatic_ptt,&Ic7100MatrixDrivePolicy::full_envelope,
                         &Ic7100MatrixDrivePolicy::scheduled,&Ic7100MatrixDrivePolicy::fixed_channel}) {
            auto denied=strong;
            denied.*member=false;
            check(!ic7100_matrix_drive_allowed(denied)&&!ic7100_matrix_strong_drive_allowed(denied),"missing drive condition accepted");
        }
        auto denied=strong;
        for(double watts:{-1.,.002,1.,4.,35.,40.,1500.,std::numeric_limits<double>::quiet_NaN(),
                          std::numeric_limits<double>::infinity()}) {
            denied.selected_watts=watts;
            check(!ic7100_matrix_drive_allowed(denied)&&!ic7100_matrix_strong_drive_allowed(denied),"explicit or invalid watt limit accepted");
        }
        Ic7100PcmLease inert;
        check(inert.restore()&&inert.restore(),"empty mixer release");
        const auto ready=ic7100_pcm_description(0,128,1,-12800,100,{105,105},{1});
        const auto at_minus12=ic7100_pcm_description(0,128,1,-12800,100,{116,116},{1});
        const auto at_minus9=ic7100_pcm_description(0,128,1,-12800,100,{119,119},{1});
        const auto at_minus8=ic7100_pcm_description(0,128,1,-12800,100,{120,120},{1});
        const auto higher=ic7100_pcm_description(0,128,1,-12800,100,{121,121},{1});
        check(ready.weak_drive&&ready.strong_drive&&at_minus12.strong_drive&&at_minus9.strong_drive&&
              at_minus8.strong_drive&&!higher.strong_drive,"paired PCM reference recognition boundaries");
        check(ic7100_drive_target(ready,44,true,true)==Ic7100DriveTarget::full_power_minus_8_db&&
              ic7100_drive_target(at_minus12,44,true,true)==Ic7100DriveTarget::full_power_minus_8_db&&
              ic7100_drive_target(at_minus9,44,true,true)==Ic7100DriveTarget::full_power_minus_8_db&&
              ic7100_drive_target(at_minus8,44,true,true)==Ic7100DriveTarget::full_power_minus_8_db,
              "USB MOD 44 eligible UHF cases choose −8 dB target");
        check(ic7100_drive_target(ready,44,true,ic7100_so131_drive_allowed(so131,101101,true,44))==
                  Ic7100DriveTarget::full_power_minus_8_db&&
              ic7100_drive_target_db(Ic7100DriveTarget::full_power_minus_8_db)==-8,
              "SO-131 eligible playback did not select its measured −8 dB reference");
        check(ic7100_drive_target(ready,43,true,true)==Ic7100DriveTarget::fallback_minus_12_db&&
              ic7100_drive_target(ready,45,true,true)==Ic7100DriveTarget::none&&
              ic7100_drive_target(ready,44,true,false)==Ic7100DriveTarget::fallback_minus_12_db&&
              ic7100_drive_target(at_minus9,44,true,false)==Ic7100DriveTarget::none&&
              ic7100_drive_target(higher,44,true,true)==Ic7100DriveTarget::none&&
              ic7100_drive_target(ready,44,false,true)==Ic7100DriveTarget::none,
              "fallback and stronger-target exclusions");
        check(!higher.weak_drive&&ic7100_prepare_drive({},inert,higher,44,true)==higher&&
              ic7100_prepare_drive({},inert,ready,45,true)==ready&&
              ic7100_prepare_drive({},inert,ready,44,false)==ready,
              "already sufficient playback must not need write access");
        check(ready.weak_drive && !ready.muted && ready.description==
              "PCM 105/128 (-23.00 dB, on), 105/128 (-23.00 dB, on)", "stereo description");
        const auto changed=ic7100_pcm_description(0,128,1,-12800,100,{105,104},{1,0});
        check(changed.muted && changed.description=="PCM 105/128 (-23.00 dB, on), 104/128 (-24.00 dB, off)",
              "channel or switch change lost");
        check(ic7100_pcm_description(0,128,5,-12800,0,{0},{1}).muted,"silent channel accepted");
        check(ic7100_pcm_description(0,128,1,-12800,100,{105},{2}).description.empty() &&
              ic7100_pcm_description(0,128,1,-12800,100,{105,105},{}).description.empty() &&
              ic7100_playback({}).description.empty(), "invalid mixer accepted");
        std::cout << "IC-7100 mixer conversion tests passed\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
