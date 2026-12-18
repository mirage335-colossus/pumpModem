// Offline theoretical audio fixture for ../ft4-search.md. No radio or live input.
// The only input is the last tone row printed by ft4code for the test message.
// Emit a fixed bank of mono WAV test vectors into an empty working directory.
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <numbers>
#include <random>
#include <string>
#include <vector>

using Samples = std::vector<double>;
constexpr double pi = std::numbers::pi;
constexpr int fs = 12000, symbol = 576, count = 72576, start = 6000 - symbol;
constexpr double center = 1500., slope = -39.7, curvature = .35;
constexpr int len = 105 * symbol;

double time_from_center(int n) {
    return (n - start - len/2) / double(fs);
}

void wav(int index, const Samples& x) {
    // Conventional 16-bit little-endian PCM with no other RIFF chunks.
    std::string name = "000000_" + std::to_string(100000+index/60*100+index%60) + ".wav";
    std::ofstream f(name, std::ios::binary);
    auto put = [&](uint32_t v, int n) {
        for (int j = 0; j < n; ++j) f.put(char((v >> (8*j)) & 255u));
    };
    f << "RIFF"; put(36+2*count, 4); f << "WAVEfmt "; put(16, 4);
    put(1, 2); put(1, 2); put(fs, 4); put(2*fs, 4); put(2, 2); put(16, 2);
    f << "data"; put(2*count, 4);
    for (double a : x) {
        assert(std::abs(a) < 32767.);
        put(static_cast<uint16_t>(std::lround(a)), 2);
    }
    f.close();
    assert(f);
}

int main() {
    std::string tones;
    char c;
    while (std::cin >> c) {
        assert(c >= '0' && c <= '3');
        tones.push_back(c);
    }
    assert(tones.size() == 105 && tones.substr(1, 4) == "0132");
    // BT=1 GFSK at 20 5/6 baud. The 103 interior symbols shape the phase.
    Samples offset(len);
    const double b = pi * std::sqrt(2./std::log(2.));
    for (int m = 1; m <= 103; ++m) {
        for (int k = 0; k < 3*symbol; ++k) {
            const double u = (k+1.)/symbol-1.5;
            const double p = .5*(std::erf(b*(u+.5))-std::erf(b*(u-.5)));
            offset[(m-1)*symbol+k] += (tones[m]-'0') * p * fs/symbol;
        }
    }
    std::mt19937 rng(38891);
    auto uniform = [&] { return (rng()+.5)/4294967296.; };
    Samples noise(count);
    for (auto& x : noise) {
        const double a = uniform(), u = uniform();
        x = 1000.*std::sqrt(-2.*std::log(a))*std::cos(2*pi*u);
    }
    const double gain = 1000.*std::sqrt(2*2500./(fs/2.))*std::pow(10., -8./20.);
    int index = 0;
    for (int signal : {1, -1, 0}) {
        Samples raw = noise, x(count), h(count);
        double phase = .37;
        for (int j = 0; j < len; ++j) {
            const int n = j+start;
            const double t = time_from_center(n);
            const double f = center + signal*(offset[j]-31.25) + slope*t + .5*curvature*t*t;
            const double ramp = std::min({j, len-j, symbol})/double(symbol);
            if (signal) raw[n] += gain*.5*(1-std::cos(pi*ramp))*std::cos(phase);
            phase += 2*pi*f/fs;
        }
        // Model one audio filter before quantizing. Reject out-of-band
        // noise that would otherwise fold into the real reflected output.
        for (int k = -96; k <= 96; ++k) {
            auto lp = [k](double f) {
                return k == 0 ? 2*f/fs : std::sin(2*pi*k*f/fs)/(pi*k);
            };
            const double w = .5*(1+std::cos(pi*k/96))*(lp(2700)-lp(300));
            for (int n = std::max(0,k); n < std::min(count,count+k); ++n)
                x[n] += w*raw[n-k];
        }
        for (double& v : x) v = std::round(v);
        // Odd-symmetric, Hann-windowed Hilbert impulse response. Centered
        // convolution keeps the real and quadrature components time-aligned.
        for (int k = -63; k <= 63; k += 2) {
            const double weight = (1+std::cos(pi*k/64))/(pi*k);
            for (int n = std::max(0,k); n < std::min(count,count+k); ++n)
                h[n] += weight*x[n-k];
        }
        for (int sense : {1, -1}) {
            for (int trial : {-80,-70,-60,-50,-44,-43,-42,-41,-40,-39,-38,-37,-36,
                              -30,-20,-10,0,10,20,30,40,50,60,70,80}) {
                Samples out(count);
                for (int n = 0; n < count; ++n) {
                    const double t = time_from_center(n);
                    const double a = pi*trial*t*t;
                    // Remove the trial sweep. Negative order then reflects
                    // about 1500 Hz by conjugation and translation.
                    const double angle = sense == 1 ? -a : 4*pi*center*n/fs+a;
                    out[n] = x[n]*std::cos(angle) - sense*h[n]*std::sin(angle);
                }
                wav(index, out);
                std::cout << index << ' ' << signal << ' ' << sense << ' ' << trial << '\n';
                ++index;
            }
        }
    }
}
