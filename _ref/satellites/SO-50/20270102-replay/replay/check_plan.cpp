#include "gui/matrix/saved_pass.hpp"
#include <iostream>
#include <iomanip>
using namespace datapump;
using namespace gui::matrix_ui;
int main(int argc,char** argv) {
    if(argc>2)return 2;
    const auto modes=satellite::catalog();
    const auto mode=std::ranges::find(modes,27607,&satellite::Mode::norad);
    if(mode==modes.end())return 2;
    const auto offset=matrix_channel(*mode).offset_hz;
    const auto carrier=mode->uplink_hz+offset;
    std::cerr<<std::fixed<<"offset_hz="<<offset<<" uplink_hz="<<carrier<<" downlink_hz="
             <<mode->downlink_hz+offset<<" AF_hz="<<satellite_audio_hz(carrier)<<'\n';
    SatelliteSettings settings;
    settings.fill_pass=true;settings.automatic_power=true;settings.watts=50.;
    const auto plans=pass_receive_plans(*mode,carrier,settings);
    if (plans.empty() || offset!=0. || carrier!=145850000. || mode->inverting ||
        mode->downlink_hz+offset!=436795000. || satellite_audio_hz(carrier)!=1650.)return 1;
    for(const auto& x:plans)
        if(x.profile.so131_narrow || !x.profile.fm_compact || x.profile.rf_shift_hz!=145848350. ||
            x.profile.receive_audio_center_hz()!=1650.)return 1;
    if(argc==1) {
        std::cout<<std::setprecision(17)<<"DATAPUMP-MATRIX-CAPTURE 1\nrate=48000\nchannels=1\nformat=f32le\n"
            "key_material=excluded\nreceiver_payloads=excluded\nsatellite_channel="<<plans.front().profile.satellite_channel.value().text()
            <<"\nsample_correction_ppm=0\nfrequency_correction_hz=0\ncalendar_count="<<plans.size()<<'\n';
        for(std::size_t index=0;index<plans.size();++index) {
            const auto& p=plans[index].profile;
            std::cout<<"calendar="<<index<<" waveform="<<unsigned(p.waveform)
                <<" coded_mfsk="<<p.coded_mfsk<<" copies="<<p.copies<<" looks="<<p.mfsk_looks
                <<" cells_per_tone="<<p.cells_per_tone<<" iq_rate="<<p.iq_rate()
                <<" word_seconds="<<p.mean_word_seconds()<<" audio_center_hz="<<p.receive_audio_center_hz()
                <<" nominal_shift_hz="<<p.nominal_shift_hz<<" position_pool="<<unsigned(p.position_pool)
                <<" wide_if="<<p.wide_if_capture<<" wide_eme="<<p.wide_eme_capture
                <<" fm_compact="<<p.fm_compact<<" so131_narrow="<<p.so131_narrow
                <<" address_mode="<<unsigned(p.address_mode)<<" fec_channel="<<p.fec_channel.text()
                <<" epoch="<<p.epoch<<" hopping="<<p.hopping<<" rf_shift_hz="<<p.rf_shift_hz
                <<" mfsk_message_words="<<p.mfsk_message_words<<" mfsk_blind_limit="<<p.mfsk_blind_limit
                <<" mfsk_page_search="<<p.mfsk_page_search<<" mfsk_sparse_utc="<<p.mfsk_sparse_utc<<'\n';
        }
        return std::cout?0:1;
    }
    auto replay=saved_public_pass(argv[1]);
    bool ok=plans.size()==replay.calendars.size();
    for(std::size_t i=0;i<plans.size();i++) {
        const auto& a=plans[i].profile;
        if (i>=replay.calendars.size())return 1;
        const auto& b=replay.calendars[i].profile;
        std::cout<<"calendar="<<i<<" waveform="<<unsigned(a.waveform)
                 <<" looks="<<a.mfsk_looks<<" copies="<<a.copies
                 <<" blind="<<a.mfsk_blind_limit<<" page="<<a.mfsk_page_search
                 <<" address="<<unsigned(a.address_mode)<<" FEC="<<a.fec_channel.text()
                 <<" word_s="<<a.mean_word_seconds()<<" rf_shift="<<a.rf_shift_hz
                 <<" AF="<<a.receive_audio_center_hz()<<" channel="<<a.satellite_channel.value().text()<<'\n';
#define MATCH(field) if(a.field!=b.field){std::cout<<"mismatch " #field "\n";ok=false;}
        MATCH(satellite_channel) MATCH(waveform) MATCH(coded_mfsk) MATCH(copies) MATCH(mfsk_looks)
        MATCH(mfsk_blind_limit) MATCH(mfsk_page_search) MATCH(mfsk_sparse_utc) MATCH(fm_compact)
        MATCH(so131_narrow) MATCH(receive_audio_center_hz()) MATCH(rf_shift_hz) MATCH(fec_channel.text())
        MATCH(mean_word_seconds()) MATCH(iq_rate()) MATCH(cells_per_tone) MATCH(address_mode)
        MATCH(wide_if_capture) MATCH(wide_eme_capture) MATCH(nominal_shift_hz) MATCH(position_pool)
        MATCH(epoch) MATCH(hopping) MATCH(mfsk_message_words)
#undef MATCH
    }
    return ok?0:1;
}
