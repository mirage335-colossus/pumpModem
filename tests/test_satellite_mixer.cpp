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
                  !ic7100_pcm_target(0,127,format,-12800,step,{105,105},{1},-12),
                  "mute or unknown codec range changed");
        }
        check(!ic7100_weak_drive_profile({})&&!ic7100_weak_drive_profile(0)&&ic7100_weak_drive_profile(44)&&
              !ic7100_weak_drive_profile(45),"USB drive guard");
        Ic7100PcmLease inert;
        check(inert.restore()&&inert.restore(),"empty mixer release");
        const auto ready=ic7100_pcm_description(0,128,1,-12800,100,{105,105},{1});
        const auto higher=ic7100_pcm_description(0,128,1,-12800,100,{121,121},{1});
        check(!higher.weak_drive&&ic7100_prepare_drive({},inert,higher,44,true)==higher&&
              ic7100_prepare_drive({},inert,ready,45,true)==ready,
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
