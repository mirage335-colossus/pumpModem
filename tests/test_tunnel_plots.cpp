#include "../src/gui/tunnel/plots.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <utility>
#include <vector>

using namespace datapump::gui;

namespace {
std::vector<unsigned char> render(const tunnel_ui::Waterfall& waterfall) {
    BitmapImage image(320, 160, PixelFormat::rgb24);
    waterfall.bitmap().paint(full_bitmap_request(320, 160, false, true),
        [&](unsigned x, unsigned y, PixelBlock block) { image.blit(x, y, block); });
    return image.pixels();
}

void check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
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
}

int main() try {
    large_append_keeps_early_signal();
    receiver_views();
    std::cout << "Tunnel waterfall streaming and clear tests passed\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
