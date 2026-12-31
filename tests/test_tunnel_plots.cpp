#include "../src/gui/tunnel/plots.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <utility>
#include <vector>

using namespace datapump::gui;

namespace {
void check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

std::vector<unsigned char> render(const tunnel_ui::Waterfall& waterfall) {
    BitmapImage image(320, 160, PixelFormat::rgb24);
    waterfall.bitmap().paint(full_bitmap_request(320, 160, false, true),
        [&](unsigned x, unsigned y, PixelBlock block) { image.blit(x, y, block); });
    return image.pixels();
}

bool row_differs(const std::vector<unsigned char>& left,
                 const std::vector<unsigned char>& right,unsigned y) {
    constexpr unsigned width=320,channels=3;
    const auto begin=std::size_t(y)*width*channels;
    return !std::equal(left.begin()+begin,left.begin()+begin+width*channels,
                       right.begin()+begin);
}

void live_history_scrolls_in_from_bottom() {
    std::vector<float> tone(1024),quiet(1024);
    for(std::size_t i=0;i<tone.size();++i)
        tone[i]=static_cast<float>(.5*std::sin(2*3.141592653589793*1200*i/48000));
    tunnel_ui::Waterfall signal,silence;
    signal.append(tone,true);
    silence.append(quiet,true);
    const auto first=render(signal),blank=render(silence);
    check(!row_differs(first,blank,158)&&row_differs(first,blank,159),
          "first live waterfall row stretched across the plot instead of appearing at the bottom");

    tone.resize(1536);
    quiet.resize(1536);
    for(std::size_t i=0;i<tone.size();++i)
        tone[i]=static_cast<float>(.5*std::sin(2*3.141592653589793*1200*i/48000));
    signal.clear();silence.clear();
    signal.append(tone,true);silence.append(quiet,true);
    const auto growing=render(signal),quiet_growing=render(silence);
    check(row_differs(growing,quiet_growing,158)&&row_differs(growing,quiet_growing,159)&&
          !row_differs(growing,quiet_growing,157),
          "live waterfall did not retain one row per sample interval while growing upward");
}

std::vector<unsigned char> render_map(const BitmapSource& source) {
    BitmapImage image(480, 260, PixelFormat::rgb24);
    source.paint(full_bitmap_request(480, 260, false, true),
        [&](unsigned x, unsigned y, PixelBlock block) { image.blit(x, y, block); });
    return image.pixels();
}

void large_append_keeps_early_signal() {
    std::vector<float> pcm(12000);
    for (std::size_t i = 0; i < 9952; ++i)
        pcm[i] = static_cast<float>(.5 * std::sin(2 * 3.141592653589793 * 1200 * i / 48000));

    tunnel_ui::Waterfall signal, silence;
    signal.append(pcm, true);
    const std::vector<float> quiet(pcm.size());
    silence.append(quiet, true);
    check(render(signal) != render(silence),
        "large PCM append discarded its early Bell 202 band signal");

    signal.clear();
    check(render(signal) == render(tunnel_ui::Waterfall{}), "clear retained waterfall pixels");
}

void waterfall_breaks_fft_at_tx_boundaries() {
    std::vector<float> tone(512);
    for(std::size_t i=0;i<tone.size();++i)
        tone[i]=static_cast<float>(.5*std::sin(2*3.141592653589793*1200*i/48000));
    tunnel_ui::Waterfall mixed,blank;
    mixed.append(tone,false);
    mixed.discontinuity();
    mixed.append(tone,false);
    check(render(mixed)==render(blank),"Waterfall formed a spectrum frame across TX/RX discontinuity");
    std::vector<float> full(1024);
    for(std::size_t i=0;i<full.size();++i)
        full[i]=static_cast<float>(.5*std::sin(2*3.141592653589793*1200*i/48000));
    mixed.append(std::span(full).last(512),false);
    tunnel_ui::Waterfall expected;
    expected.append(full,true);
    check(render(mixed)==render(expected),"Waterfall did not resume after a transmit boundary");
}

void waterfall_keeps_rows_across_receiver_modes() {
    std::vector<float> tx(1024), rx(1024);
    for(std::size_t i=0;i<tx.size();++i)
        tx[i]=static_cast<float>(.5*std::sin(2*3.141592653589793*2200*i/48000));
    tunnel_ui::Waterfall history, expected;
    history.append(tx,false);
    expected.append(tx,true);
    const auto with_tx=render(history);
    check(with_tx!=render(tunnel_ui::Waterfall{}),"TX spectrum did not produce a visible row");

    // The downlink switches from the scheduled FM-D view to the host's IF
    // monitor after PTT. The mode boundary drops partial FFT input while
    // keeping completed rows. Both paths retain the same 1024/3600 grid.
    history.discontinuity();
    history.append(std::span(rx).first(512),true);
    check(render(history)==with_tx,"A receiver-mode switch erased the completed TX spectrum");
    history.append(std::span(rx).last(512),true);
    const auto transitioned=render(history);
    const auto blank=render(tunnel_ui::Waterfall{});
    check(row_differs(transitioned,blank,158),
          "RX spectrum did not follow the retained TX spectrum after a mode change");
    history.clear();
    check(render(history)==blank,"Explicit waterfall clear retained rows");
}

void waterfall_callback_chunks_match_continuous_audio() {
    std::vector<float> pcm(48000);
    for(std::size_t i=0;i<pcm.size();++i) {
        const auto hz=i<12000?1200.:i<30000?2200.:1750.;
        pcm[i]=static_cast<float>(.35*std::sin(2*std::numbers::pi*hz*i/48000.));
    }
    tunnel_ui::Waterfall whole,stream;
    whole.append(pcm,false);
    std::size_t at=0;
    for(const auto chunk:{17u,960u,2400u,307u,1024u,113u,121u,24000u,19058u}) {
        const auto n=std::min<std::size_t>(chunk,pcm.size()-at);
        stream.append(std::span(pcm).subspan(at,n),false);at+=n;
    }
    if(at<pcm.size())stream.append(std::span(pcm).subspan(at),false);
    check(render(stream)==render(whole),"Waterfall depends on playback callback packet sizes");
}

void receiver_views() {
    const auto slow=tunnel_ui::waterfall_caption(0);
    check(slow.find("USB-D")!=std::string::npos&&slow.find("550 Hz carrier")!=std::string::npos&&
          slow.find("1750 / 2750 Hz")!=std::string::npos,"Auto USB-D spectrum mislabeled");
    for(unsigned divider:{5u,10u,25u,50u,100u})
        check(tunnel_ui::waterfall_caption(divider)==slow,"Slow view disagrees with Auto");
    for(unsigned divider:{1u,2u,3u}) {
        const auto fast=tunnel_ui::waterfall_caption(divider);
        check(fast.find("FM-D")!=std::string::npos&&fast.find("1200 / 2200 Hz")!=std::string::npos,
              "Fast FM-D spectrum mislabeled");
    }
    std::vector<float> samples(12000);
    tunnel_ui::Waterfall silence;
    silence.append(samples,true);
    auto previous=render(silence);
    for(unsigned hz:{550u,1750u,2750u,3200u}) {
        for(std::size_t i=0;i<samples.size();++i)
            samples[i]=static_cast<float>(.5*std::sin(2*3.141592653589793*hz*i/48000));
        tunnel_ui::Waterfall view;
        view.append(samples,true);
        auto pixels=render(view);
        check(pixels!=previous&&pixels!=render(silence),"USB-D carrier or sideband missing");
        previous=std::move(pixels);
    }
}

void map_snapshot_views() {
    datapump::tunnel::Mission mission;
    mission.station({30.5052,-97.8203,240});
    const auto epoch=mission.orbit(25544)->epoch_utc()+120.;
    const auto original=render_map(tunnel_ui::map(mission,"iss-vhf",epoch));
    for(bool expanded:{false,true}) {
        const auto remote=datapump::tunnel::Site{42.5,-71.2,0};
        check(render_map(tunnel_ui::map(mission,"iss-vhf",epoch,remote,expanded))!=
              render_map(tunnel_ui::map(mission,"iss-vhf",epoch,{},expanded)),
              "Map omitted the downlink site");
    }
    const auto& relay=*datapump::tunnel::relay("iss-vhf");
    const auto scale=[&](double speed) {
        datapump::tunnel::Forecast forecast;
        forecast.tuning=datapump::tunnel::doppler_tuning(relay,speed);
        BitmapImage image(520,48,PixelFormat::rgb24);
        tunnel_ui::tuner(relay,forecast).paint(full_bitmap_request(520,48,false,true),
            [&](unsigned x,unsigned y,PixelBlock block){image.blit(x,y,block);});
        return image.pixels();
    };
    const auto rising=scale(-6.),setting=scale(6.);
    const auto half=rising.size()/2;
    check(!std::equal(rising.begin(),rising.begin()+half,setting.begin())&&
          !std::equal(rising.begin()+half,rising.end(),setting.begin()+half),
          "One or both tuner bands ignored the change in Doppler");
    auto snapshot=mission.snapshot();
    check(render_map(tunnel_ui::map(snapshot,"iss-vhf",epoch))==original,
          "Operational mission snapshot changed satellite map projection");
    snapshot.station({42.5,-71.2,0});
    check(render_map(tunnel_ui::map(snapshot,"iss-vhf",epoch))!=original,
          "Satellite map ignored the active mission station");
}
}

int main() try {
    live_history_scrolls_in_from_bottom();
    large_append_keeps_early_signal();
    waterfall_breaks_fft_at_tx_boundaries();
    waterfall_keeps_rows_across_receiver_modes();
    waterfall_callback_chunks_match_continuous_audio();
    receiver_views();
    map_snapshot_views();
    std::cout << "Tunnel waterfall streaming and clear tests passed\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
