// Fixed-dial interference study. No devices, network, radio or message input.
// See ../hf-background.md for the independent comparisons and applicability.
#include "datapump/crypto.hpp"
#include "datapump/matrix/receiver.hpp"
#include "search_fft.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <numbers>
#include <numeric>
#include <random>

namespace {
using namespace datapump::matrix;
constexpr double tau = 2 * std::numbers::pi;

void spectrum(const std::filesystem::path& path) {
    namespace fft = datapump::modem::detail::search_fft;
    constexpr int n = 1024, first = 39, bins = 320;
    static_assert(std::endian::native == std::endian::little && sizeof(float) == 4);
    std::ifstream file(path, std::ios::binary);
    std::array<double, bins> powers{};
    std::array<float, n> raw;
    std::array<Sample, n> block;
    fft::FloatPlan plan(n);
    unsigned count = 0;
    while (file.read(reinterpret_cast<char*>(raw.data()), sizeof(raw))) {
        ++count;
        for (int k = 0; k < n; ++k) block[k] = raw[k] * float(.5 - .5 * std::cos(tau * k / n));
        fft::fft(block, false, plan);
        for (int k = 0; k < bins; ++k) powers[k] += std::norm(block[k + first]);
    }
    if (!count || !file.eof() || file.gcount()) throw std::runtime_error("Expected complete 128 ms frames");
    const int strongest = std::max_element(powers.begin(), powers.end()) - powers.begin();
    std::sort(powers.rbegin(), powers.rend());
    if (!(powers[bins/2] > 0)) throw std::runtime_error("Missing audio floor");
    const auto share = std::accumulate(powers.begin(), powers.begin()+4, 0.) /
                       std::accumulate(powers.begin(), powers.end(), 0.);
    std::cout << path.stem().string() << ',' << count << ',' << (strongest + first) * 8000. / n
              << ',' << 100 * share << ',' << 10 * std::log10(powers[0] / powers[bins/2]) << '\n';
}

void control(Waveform grid) {
    const auto key = datapump::Crypto::amateur();
    const Profile p{.copies = 2, .waveform = grid, .coded_mfsk = true,
                    .mfsk_looks = grid == Waveform::mid_15_62 ? 4u : 2u};
    Search search{.first_ordinal = 17, .ordinal_count = 1, .quiet_slots = 1,
                  .carrier_radius_hz = 7.5, .workers = 1, .compute = Compute::cpu};
    search.acquisition_window_samples = 4000;
    search.keep_detector = search.spread = false;
    search.mfsk_coherent_symbol = true;
    for (unsigned k = 0; k < 64; ++k) {
        search.first_ordinal = 17 + k;
        const unsigned payload = (173 + 37*k) % 1024;
        const auto word = modulate(p, make_schedule(p, key, 17 + k), payload);
        std::vector<Sample> raw(3*word.size() + 5000);
        std::mt19937 engine(81700 + k);
        std::normal_distribution<float> normal(0.f, 1.f);
        for (auto& z : raw) z = {normal(engine), normal(engine)};
        for (double scale : {0., .09, .115}) {
            auto input = raw;
            for (std::size_t i = 0; i < word.size(); ++i)
                input[i+(3117 + 53*k)%3900] += word[i] * Sample(std::polar(scale, tau * 1.25 * i / 8000));
            Receiver rx(p, key, search);
            const auto r = rx.push(input);
            bool good = scale && r.size() == 2 && r.front().decision == Decision::data &&
                r.front().payload == payload && r.front().ordinal == 17 + k &&
                r.back().decision == Decision::complete && r.back().ordinal == 18 + k;
            std::cout << p.position_count() << ',' << k << ',' << scale << ',' << good
                      << ',' << (!good && !r.empty()) << '\n';
        }
    }
}
}

int main(int argc, char** argv) try {
    if (argc == 1) {
        std::cout << "positions,index,amplitude,complete,unexpected\n";
        for (auto grid : {Waveform::mid_15_62, Waveform::mid_15_31}) control(grid);
    } else {
        std::cout << "dial,frames,peak_hz,top_four_percent,peak_above_median_db\n";
        for (int i = 1; i < argc; ++i) spectrum(argv[i]);
    }
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
