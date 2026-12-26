#include "../src/gui/tunnel/plots.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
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
}

int main() try {
    large_append_keeps_early_signal();
    std::cout << "Tunnel waterfall streaming and clear tests passed\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
