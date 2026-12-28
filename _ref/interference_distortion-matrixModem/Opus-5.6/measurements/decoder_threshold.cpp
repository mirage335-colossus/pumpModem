// How much signal does the native Matrix receiver need in a given
// background, with and without a conditioning stage in front of it?
// Links the built receiver library read-only. A research harness, not a
// modem component: the conditioners here are the three used by hand in the
// field records, written from their descriptions.
//
// Trial: one ten-bit word at a random payload, carrier offset (+/-150 Hz)
// and start time, added to a background record whose median noise density is
// known, then the conditioner, then the unmodified receiver with its own
// cutoffs. Success = DATA with the right payload. "wrong" = DATA with any
// other payload. C/N0 is against the median floor density of the record.
#include "../../../../src/gui/matrix/satellite_link.hpp"
#include "capture_io.hpp"
#include "datapump/crypto.hpp"
#include "datapump/matrix/receiver.hpp"
#include <atomic>
#include <functional>
#include <iostream>
#include <random>
#include <thread>
using namespace datapump;
using namespace datapump::matrix;
using C = std::complex<float>;
using IQ = std::vector<C>;
constexpr double pi_ = std::numbers::pi;

static matrix::LinkPlan plan_for(bool jo, bool tracking, bool windows = true) {
    const double carrier = jo ? 435104000. : 435275000., audio = gui::matrix_ui::satellite_audio_hz(carrier);
    LinkInputs in{.shift_hz = carrier - audio, .shift_oscillator = "ic-7100", .spread = "hf-best", .carrier_hz = carrier,
                  .nominal_rf_shift_hz = carrier - audio};
    in.allow_dense_mfsk = true;
    gui::matrix_ui::apply_satellite_rf_reference(in);
    LinkPlan out;
    out.profile = Profile{.copies = jo ? 6u : 16u, .address_mode = AddressMode::utc, .waveform = Waveform::mid_15_62,
                          .coded_mfsk = true, .mfsk_looks = jo ? 20u : 4u};
    out.profile.fec_channel = FecChannel::parse("0");
    in.apply_channel(out.profile);
    out.profile.validate();
    out.search = plan_search_for_profile(in, out.profile);
    out.search.compute = Compute::cpu;
    out.search.workers = 1;
    out.search.keep_detector = false;
    out.search.quiet_slots = 5;
    out.search.satellite_carrier_tracking = tracking;
    out.search.track_helper = false;
    out.search.clock_sync = ClockSync{};
    // Five local frequency windows beside the full one. The receiver's own
    // satellite treatment needs these AND at least 20 looks per tone. The
    // JO-97 field replays ran with one window, so without that treatment.
    // A 0.6 s start window keeps trials short.
    out.search.mfsk_offset_windows = windows;
    out.search.acquisition_window_samples = 4800;
    return out;
}

static std::array<std::array<float, 96>, 2> lowpass() {
    std::array<std::array<float, 96>, 2> f{};
    for (int h = 0; h < 2; ++h) for (int k = -47; k <= 48; ++k) {
        const double u = k - h * .5, a = pi_ * u * 2. * 1925. / 12000.;
        f[h][k + 47] = float(2. * 1925. / 12000. * (u == 0 ? 1. : std::sin(a) / a) * (.42 + .5 * std::cos(pi_ * u / 48) + .08 * std::cos(2 * pi_ * u / 48)));
    }
    return f;
}
static IQ to8k(const std::vector<C>& x) {
    static const auto f = lowpass();
    IQ y(x.size() * 2 / 3);
    for (std::size_t j = 0; j < y.size(); ++j) { C s{}; for (int k = 0; k < 96; ++k) { const auto i = long(3 * j / 2) + k - 47; if (i >= 0 && std::size_t(i) < x.size()) s += x[std::size_t(i)] * f[j % 2][k]; } y[j] = s; }
    return y;
}
// Median density over +/-1000 Hz, 64 ms Hann windows, set to 1/8000 per Hz.
static double level(const IQ& z) {
    std::vector<double> p;
    for (std::size_t at = 0; at + 512 <= z.size(); at += 2048) { std::vector<cap::cd> f(512); double w2 = 0; for (int i = 0; i < 512; ++i) { const double w = .5 - .5 * std::cos(2 * pi_ * i / 512.); w2 += w * w; f[std::size_t(i)] = cap::cd(z[at + std::size_t(i)]) * w; } cap::fft(f); for (int k = -64; k < 64; k += 2) p.push_back(std::norm(f[std::size_t(k & 511)]) / w2); }
    return cap::quantile(p, .5) / std::log(2.);
}
static void normalise(IQ& z) { const float g = float(1 / std::sqrt(level(z))); for (auto& v : z) v *= g; }

// slide_out: frequency removed by the Doppler correction, less its first
// value, at 8 kHz. Mixing back by it returns to the frame where a local
// oscillator line stands still.
static IQ capture(const std::string& audio, const std::string& orbit, int column, double from, double seconds, std::vector<float>& slide_out, double shift = 0) {
    const auto a = cap::read(audio);
    const bool ad = audio.ends_with("adpcm");
    const auto stem = audio.substr(0, audio.rfind('.'));
    const auto dl = cap::dials(stem + "-dial.tsv");
    const double t0 = cap::origin(stem + ".tsv", ad, ad ? .17 : .1);
    std::vector<double> centre; double epoch = 0;
    { std::ifstream in(orbit); std::string row; while (std::getline(in, row)) { std::istringstream s(row); double t, v[2]; s >> t >> v[0] >> v[1]; if (centre.empty()) epoch = t; centre.push_back(v[column] + shift); } }
    const auto first = std::size_t((from - t0) * a.rate), count = std::min(a.x.size() - first, std::size_t(seconds * a.rate));
    IQ x(count); double phase = 0, c0 = 0; std::size_t di = 0; std::vector<float> track(count);
    for (std::size_t i = 0; i < count; ++i) {
        const double u = t0 + double(first + i) / a.rate;
        while (di + 1 < dl.size() && dl[di + 1].utc <= u) ++di;
        const double s = u - epoch; const auto k = std::size_t(s);
        const double c = centre.at(k) + (s - double(k)) * (centre.at(k + 1) - centre.at(k));
        if (!i) c0 = c;
        track[i] = float(c - c0);
        x[i] = C(std::polar(1., phase)) * a.x[first + i];
        phase = std::fmod(phase + 2 * pi_ * (dl[di].hz - c) / a.rate, 2 * pi_);
    }
    auto y = to8k(x); normalise(y);
    slide_out.resize(y.size()); for (std::size_t j = 0; j < y.size(); ++j) slide_out[j] = track[std::min(count - 1, 3 * j / 2)];
    return y;
}
static IQ white(double seconds, unsigned seed) {
    std::mt19937_64 r(seed); std::normal_distribution<float> q;
    std::vector<C> x(std::size_t(seconds * 12000)); for (auto& v : x) v = {q(r), q(r)};
    auto y = to8k(x); normalise(y); return y;
}
// Line at cn0 dB-Hz, start offset, slide Hz/s, Lorentzian width Hz.
static void add_line(IQ& z, double cn0, double hz, double slide, double width, unsigned seed, double wrap = 0) {
    std::mt19937_64 r(seed); std::normal_distribution<double> q;
    const double amp = std::sqrt(std::pow(10., cn0 / 10) / 8000.); double phase = 0, f = hz;
    for (auto& v : z) { v += C(std::polar(amp, phase)); phase = std::fmod(phase + 2 * pi_ * f / 8000. + std::sqrt(2 * pi_ * width / 8000.) * q(r), 2 * pi_); f += slide / 8000.; if (wrap && std::abs(f) > wrap) f = -std::copysign(wrap, f); }
}

using Conditioner = std::function<IQ(const IQ&)>;
template<class Gain> static IQ stft(const IQ& x, int n, int hop, bool sine, bool synth, Gain gain) {
    const long frames = long(x.size()) / hop + n / hop + 1; std::vector<float> w(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) w[std::size_t(i)] = sine ? float(std::sin(pi_ * (i + .5) / n)) : float(.5 - .5 * std::cos(2 * pi_ * i / n));
    std::vector<IQ> S(static_cast<std::size_t>(frames));
    for (long m = 0; m < frames; ++m) { std::vector<cap::cd> f(static_cast<std::size_t>(n)); for (int i = 0; i < n; ++i) { const long j = m * hop + i - n; if (j >= 0 && j < long(x.size())) f[std::size_t(i)] = cap::cd(x[std::size_t(j)] * w[std::size_t(i)]); } cap::fft(f); S[std::size_t(m)].assign(f.begin(), f.end()); }
    gain(S);
    IQ y(x.size()); std::vector<float> norm(x.size());
    for (long m = 0; m < frames; ++m) { std::vector<cap::cd> f(S[std::size_t(m)].begin(), S[std::size_t(m)].end()); cap::fft(f, true); for (int i = 0; i < n; ++i) { const long j = m * hop + i - n; if (j < 0 || j >= long(x.size())) continue; const float s = synth ? w[std::size_t(i)] : 1.f; y[std::size_t(j)] += C(f[std::size_t(i)]) * (s / float(n)); norm[std::size_t(j)] += s * w[std::size_t(i)]; } }
    for (std::size_t j = 0; j < y.size(); ++j) if (norm[j] > 1e-6f) y[j] /= norm[j];
    return y;
}
static float med(std::vector<float> v) { std::nth_element(v.begin(), v.begin() + long(v.size() / 2), v.end()); return v[v.size() / 2]; }
// RS-44 record: 512 sine, hop 256, power over +/-25 frames, min(1, sqrt(1.5 M/P)).
static IQ rs44(const IQ& x) { return stft(x, 512, 256, true, true, [](std::vector<IQ>& S) {
    const long F = long(S.size()); std::vector<std::vector<float>> g(S.size(), std::vector<float>(512, 1));
    std::vector<double> sum(512); for (long m = 0; m < std::min(F, 25L); ++m) for (int k = 0; k < 512; ++k) sum[std::size_t(k)] += std::norm(S[std::size_t(m)][std::size_t(k)]);
    for (long m = 0; m < F; ++m) { for (int k = 0; k < 512; ++k) { if (m + 25 < F) sum[std::size_t(k)] += std::norm(S[std::size_t(m + 25)][std::size_t(k)]); if (m - 26 >= 0) sum[std::size_t(k)] -= std::norm(S[std::size_t(m - 26)][std::size_t(k)]); }
        std::vector<float> v; for (int k = -112; k < 112; ++k) v.push_back(float(sum[std::size_t(k & 511)])); const float M = med(v);
        for (int k = 0; k < 512; ++k) g[std::size_t(m)][std::size_t(k)] = float(std::min(1., std::sqrt(1.5 * M / std::max(sum[std::size_t(k)], 1e-20)))); }
    for (long m = 0; m < F; ++m) for (int k = 0; k < 512; ++k) S[std::size_t(m)][std::size_t(k)] *= g[std::size_t(m)][std::size_t(k)]; }); }
// TO-108 record: 256 sine, hop 128, 56-frame blocks, sqrt(R/max(.35R,P)), cap 6 sqrt(R).
static IQ to108(const IQ& x) { return stft(x, 256, 128, true, true, [](std::vector<IQ>& S) {
    for (std::size_t b = 0; b < S.size(); b += 56) { const auto e = std::min(S.size(), b + 56); std::vector<float> P(256); for (std::size_t k = 0; k < 256; ++k) { std::vector<float> v; for (auto m = b; m < e; ++m) v.push_back(std::norm(S[m][k])); P[k] = med(v); }
        std::vector<float> v; for (int k = -40; k <= 40; ++k) v.push_back(P[std::size_t(k & 255)]); const float R = std::max(med(v), 1e-20f);
        for (auto m = b; m < e; ++m) for (std::size_t k = 0; k < 256; ++k) { auto& s = S[m][k]; s *= std::sqrt(R / std::max(.35f * R, P[k])); const float a = std::abs(s), top = 6 * std::sqrt(R); if (a > top) s *= top / a; } } }); }
// JO-97 record: 512 Hann, hop 128, reciprocal mean magnitude over +/-60 frames.
static IQ jo97(const IQ& x) { return stft(x, 512, 128, false, false, [](std::vector<IQ>& S) {
    const long F = long(S.size()); std::vector<IQ> out = S; std::vector<double> sum(512); double all = 0; for (auto& f : S) for (int k = -100; k < 100; ++k) all += std::abs(f[std::size_t(k & 511)]); all /= double(F) * 200; long n = 0;
    for (long m = 0; m < std::min(F, 60L); ++m, ++n) for (std::size_t k = 0; k < 512; ++k) sum[k] += std::abs(S[std::size_t(m)][k]);
    for (long m = 0; m < F; ++m) { if (m + 60 < F) { ++n; for (std::size_t k = 0; k < 512; ++k) sum[k] += std::abs(S[std::size_t(m + 60)][k]); } if (m - 61 >= 0) { --n; for (std::size_t k = 0; k < 512; ++k) sum[k] -= std::abs(S[std::size_t(m - 61)][k]); }
        for (int k = -256; k < 256; ++k) { const auto i = std::size_t(k & 511); const double taper = std::abs(k) <= 102 ? 1 : std::abs(k) >= 116 ? 0 : .5 + .5 * std::cos(pi_ * (std::abs(k) - 102) / 14.); out[std::size_t(m)][i] *= float(taper / std::max(sum[i] / double(n) / all, .4)); } }
    S = std::move(out); }); }

// Two past-only candidates, given 8 s of earlier audio as a running receiver
// would have. Not used in the field; written for this comparison.
// gate: 1024 Hann frames, hop 256, in the local oscillator's frame. A bin is
// removed, with one neighbour each side, when its median power over the
// previous 8 s (every 4th frame, mask refreshed every 0.5 s) is over 3 times
// the median of the 65 bins around it. track is empty for a fixed line.
static void retune(IQ& x, std::span<const float> track, double sign) { if (track.empty()) return; const double mid = track[track.size() / 2]; double ph = 0; for (std::size_t i = 0; i < x.size(); ++i) { x[i] *= C(std::polar(1., ph)); ph = std::fmod(ph + sign * 2 * pi_ * (track[i] - mid) / 8000., 2 * pi_); } }
static IQ gate(const IQ& in, std::span<const float> track) {
    IQ x = in; retune(x, track, 1);
    auto y = stft(x, 1024, 256, false, false, [](std::vector<IQ>& S) {
        const long F = long(S.size()); std::vector<std::vector<float>> pw(S.size(), std::vector<float>(1024)); std::vector<char> cut(1024);
        for (long m = 0; m < F; ++m) { for (std::size_t k = 0; k < 1024; ++k) pw[std::size_t(m)][k] = std::norm(S[std::size_t(m)][k]);
            if (m >= 24 && m % 16 == 0) { std::vector<float> b(1024); for (std::size_t k = 0; k < 1024; ++k) { std::vector<float> v; for (long q = m - 4; q >= 4 && q > m - 254; q -= 4) v.push_back(pw[std::size_t(q)][k]); b[k] = med(v); }
                std::vector<char> hit(1024); for (int k = 0; k < 1024; ++k) { std::vector<float> v; for (int j = -32; j <= 32; ++j) v.push_back(b[std::size_t((k + j) & 1023)]); hit[std::size_t(k)] = b[std::size_t(k)] > 3 * med(v); }
                for (int k = 0; k < 1024; ++k) cut[std::size_t(k)] = hit[std::size_t(k)] || hit[std::size_t((k + 1) & 1023)] || hit[std::size_t((k - 1) & 1023)]; }
            for (std::size_t k = 0; k < 1024; ++k) if (cut[k]) S[std::size_t(m)][k] = {}; } });
    retune(y, track, -1); return y;
}
// limiter: magnitude held to 3.5 times the noise RMS implied by the median
// magnitude of the current 0.5 s.
static IQ limiter(IQ x) { for (std::size_t at = 0; at < x.size(); at += 4000) { const auto e = std::min(x.size(), at + 4000); std::vector<float> a; for (auto i = at; i < e; ++i) a.push_back(std::abs(x[i])); const float top = 3.5f * med(a) / 1.1774f; for (auto i = at; i < e; ++i) { const float v = std::abs(x[i]); if (v > top) x[i] *= top / v; } } return x; }
static void add_pulses(IQ& z, double per_second, double db, unsigned seed) { std::mt19937_64 r(seed); std::normal_distribution<float> q; std::exponential_distribution<double> gap(per_second); for (double t = gap(r); t * 8000 + 8 < double(z.size()); t += gap(r)) { const float a = float(std::sqrt(std::pow(10., db / 10) / 2)) * std::exp(.7f * q(r)); for (std::size_t i = 0; i < 8; ++i) z[std::size_t(t * 8000) + i] += C(q(r), q(r)) * a; } }

// "live": the second JO-97 transmission as received (no added word), with
// the frequency alignment, epoch and 400 s span of the field record.
// "live-checks": no filter; tracking off, other centre frequencies (1,668 Hz
// undoes the offline centring), and wrong
// clock times (which select untransmitted schedules).
static void live(const std::string& A, unsigned threads, bool checks) {
    std::vector<float> track; const double from = 1798429676.;
    const IQ z = capture(A + "captures/NMjo-01.adpcm", A + "orbits/NM.orbit", 0, from, 400, track, -1711. + 43.);
    struct Run { bool windows; int filter; bool tracking = true; double hz = 0, late = 0; std::string text{}; };
    std::vector<Run> runs; if (!checks) for (bool w : {false, true}) for (int f = 0; f < 6; ++f) runs.push_back({w, f});
    else { for (bool w : {false, true}) runs.push_back({w, 0, false}); for (double hz : {-300., -200., -100., 100., 200., 300., 1668.}) runs.push_back({true, 0, true, hz}); for (double late : {-7200., -3600., -600., 600., 3600., 7200.}) runs.push_back({true, 0, true, 0, late}); }
    const char* names[] = {"none", "RS-44 record filter", "TO-108 record filter", "JO-97 record filter", "past-only line gate", "limiter, then line gate"};
    std::atomic<std::size_t> next{0};
    const auto work = [&] { for (std::size_t i; (i = next++) < runs.size();) {
        auto& run = runs[i]; IQ x = run.filter == 0 ? z : run.filter == 1 ? rs44(z) : run.filter == 2 ? to108(z) : run.filter == 3 ? jo97(z) : gate(run.filter == 5 ? limiter(z) : z, track);
        if (run.hz) for (std::size_t j = 0; j < x.size(); ++j) x[j] *= C(std::polar(1., 2 * pi_ * std::fmod(run.hz * double(j) / 8000., 1.)));
        auto plan = plan_for(true, run.tracking, run.windows); plan.search.acquisition_window_samples.reset(); plan.search.workers = 2; plan.search.reserve_satellite_calendars(); // seven-profile allowance, as in the field cutoffs
        Receiver rx(plan.profile, Crypto::amateur(), plan.search); rx.set_capture_utc(UtcTime(std::chrono::nanoseconds(std::llround((from + .155 + run.late) * 1e9))));
        int data = 0, quiet = 0; double cut = 0; std::ostringstream o;
        for (std::size_t at = 0; at < x.size(); at += 16000) for (const auto& q : rx.push(std::span<const C>(x).subspan(at, std::min<std::size_t>(16000, x.size() - at)))) {
            if (q.decision == Decision::data) { ++data; o << " payload " << (q.payload ? int(*q.payload) : -1) << " score " << q.score << " cutoff " << q.cutoff; }
            else if (q.decision == Decision::quiet || q.decision == Decision::complete) { ++quiet; cut = q.cutoff; if (q.decision == Decision::complete) o << " complete"; } }
        if (checks) o << "  [tracking " << (run.tracking ? "on" : "off") << ", moved " << run.hz << " Hz, clock " << run.late << " s]";
        std::ostringstream t; t << (run.windows ? "six" : "one") << "\t" << names[run.filter] << "\t" << data << "\t" << quiet << "\t" << cut << "\t" << o.str(); run.text = t.str(); } };
    { std::vector<std::jthread> pool; for (unsigned i = 0; i < threads; ++i) pool.emplace_back(work); }
    std::printf("windows\tfilter\tDATA words\tquiet decisions\tquiet cutoff\tdetail\n"); for (auto& run : runs) std::printf("%s\n", run.text.c_str());
}

int main(int argc, char** argv) {
    const std::string which = argc > 1 ? argv[1] : "white";
    const int trials = argc > 2 ? std::atoi(argv[2]) : 16;
    const unsigned threads = argc > 3 ? unsigned(std::atoi(argv[3])) : 4;
    const std::string A = "_ref/satellite/Astra-6.3/measurements/cedar-park-matrix-20261228/";
    if (which.starts_with("live")) { live(A, threads, which == "live-checks"); return 0; }
    // Matched controls for the native receiver. Keep satellite tracking
    // and all six windows, varying only the automatic line treatment.
    const bool paired = argc > 4 && std::string(argv[4]) == "paired";
    const bool second = argc > 4 && std::string(argv[4]) == "candidates";
    struct Bg { std::string name; IQ z; std::vector<float> track{}; };
    std::vector<Bg> bgs;
    if (which == "white") bgs.push_back({"white noise", white(420, 1)});
    else if (which == "level") for (double c : {25., 30., 35., 40., 50., 60., 80.}) { auto z = white(420, 1); add_line(z, c, -700, 16, 0, 7, 1000); bgs.push_back({"clean line " + std::to_string(int(c)) + " dB-Hz sliding 16 Hz/s", std::move(z)}); }
    else if (which == "shape") { struct L { const char* n; double slide, width, hz; }; for (auto l : {L{"fixed on a grid bin", 0, 0, -625}, L{"fixed half a bin off", 0, 0, -632.8}, L{"fixed, 25 Hz wide", 0, 25, -625}, L{"sliding 16 Hz/s, 25 Hz wide", 16, 25, -700}}) { auto z = white(420, 1); add_line(z, 37, l.hz, l.slide, l.width, 7, 1000); bgs.push_back({std::string("37 dB-Hz line ") + l.n, std::move(z)}); } }
    else if (which == "NM") { Bg b{"New Mexico, TO-108 track, line present", {}}; b.z = capture(A + "captures/NM-01.adpcm", A + "orbits/NM.orbit", 1, 1798430075, 330, b.track); bgs.push_back(std::move(b)); }
    else if (which == "FW") { Bg b{"Fort Worth, TO-108 track, line present", {}}; b.z = capture(A + "captures/FW-01.s16", A + "orbits/FW.orbit", 1, 1798430075, 330, b.track); bgs.push_back(std::move(b)); }
    else if (which == "WV") { Bg b{"West Virginia, TO-108 track, no strong line", {}}; b.z = capture(A + "captures/WV-01.adpcm", A + "orbits/WV.orbit", 1, 1798430075, 330, b.track); bgs.push_back(std::move(b)); }
    else if (which == "pulses") for (double d : {20., 40.}) { auto z = white(420, 1); add_pulses(z, 10, d, 9); bgs.push_back({"1 ms pulses, 10/s, +" + std::to_string(int(d)) + " dB", std::move(z)}); }
    else throw std::runtime_error("unknown background");
    const std::vector<std::pair<std::string, Conditioner>> conditioners{{"none", [](const IQ& x) { return x; }}, {"RS-44 record", rs44}, {"TO-108 record", to108}, {"JO-97 record", jo97}};
    const bool brief = which == "level" || which == "shape";
    const auto key = Crypto::amateur();
    for (bool jo : {true, false}) { const auto q = plan_for(jo, true); std::printf("# %s: tone %.0f ms, word %.3f s, search +/-%.1f Hz, windows %u, coherent symbol %d, looks %u\n", jo ? "3.125Bdx6" : "15.625Bdx16", 1e3 / q.profile.fsk_rate_hz(), q.profile.mean_word_seconds(), double(q.search.carrier_radius_hz), q.search.mfsk_windows(), int(q.search.mfsk_coherent_symbol), q.profile.mfsk_looks); }
    std::printf("background\tprofile\treceiver input\tC/N0 needed, median\tquartile\tquartile\tnever within 24 dB\twrong words\ttrials\n");
    for (const auto& bg : bgs) for (bool jo : {true, false}) for (int mode = 0; mode < (paired ? 2 : second || brief ? 3 : 5); ++mode) {
        // mode 0: receiver with its satellite treatment off. 1: on. 2..: a conditioner in front, treatment on.
        const auto& cond = conditioners[std::size_t(brief ? (mode < 2 ? 0 : 1) : std::max(0, mode - 1))];
        // "candidates": 0 one window, tracking on (JO-97 as replayed); 1 gate;
        // 2 limiter then gate; 1 and 2 with six windows, tracking on.
        auto plan = plan_for(jo, paired || second || mode > 0, !second || mode > 0);
        if (paired) plan.search.suppress_interference = mode == 1;
        const auto& p = plan.profile;
        // Each trial has its own threshold: the least C/N0 at which this word
        // decodes in this stretch of background, by bisection in 0.75 dB
        // steps over 24 dB. Reported: median and quartiles over the trials.
        const double low = jo ? 11 : 14, step = .75; constexpr int levels = 32;
        std::vector<double> need_cn0(static_cast<std::size_t>(trials), low + step * levels);
        std::atomic<int> next{0}, wrong{0};
        const auto work = [&] { for (int t; (t = next++) < trials;) {
            std::mt19937_64 r(1000 + unsigned(t)); const auto payload = std::uint16_t(r() % 1024); const double off = double(r() % 3001) / 10. - 150.;
            const std::size_t lead = 2400, need = lead + p.block_samples() + 12000;
            const std::size_t at = std::size_t(double(bg.z.size() - need - 1) * (double(t) + .5) / trials);
            const auto start = utc_data_start_at_or_after(UtcTime(std::chrono::seconds(1798430100 + long(t) * 7)), p);
            auto tx = modulate(p, make_schedule(p, key, utc_transmit_word_address(p, start, 0)), payload);
            double e = 0; for (auto v : tx) e += std::norm(v); const double unit = std::sqrt(double(tx.size()) / e / 8000.);
            for (std::size_t i = 0; i < tx.size(); ++i) tx[i] = C(cap::cd(tx[i]) * std::polar(unit, 2 * pi_ * off * double(i) / 8000.));
            const auto decodes = [&](double cn0) {
                IQ x(bg.z.begin() + long(at), bg.z.begin() + long(at + need));
                const float g = float(std::pow(10., cn0 / 20));
                for (std::size_t i = 0; i < tx.size(); ++i) x[lead + i] += tx[i] * g;
                if (second && mode) {
                    const std::size_t pre = std::min<std::size_t>(at, 64000);
                    IQ w(bg.z.begin() + long(at - pre), bg.z.begin() + long(at)); w.insert(w.end(), x.begin(), x.end());
                    if (mode == 2) w = limiter(std::move(w));
                    w = gate(w, bg.track.empty() ? std::span<const float>{} : std::span<const float>(bg.track).subspan(at - pre, w.size()));
                    x.assign(w.begin() + long(pre), w.end());
                } else if (!second) x = cond.second(x);
                Receiver rx(p, key, plan.search);
                rx.set_capture_utc(start - std::chrono::nanoseconds(std::llround(double(lead) / 8000. * 1e9)));
                for (std::size_t i = 0; i < x.size(); i += 8000) for (const auto& q : rx.push(std::span<const C>(x).subspan(i, std::min<std::size_t>(8000, x.size() - i))))
                    if (q.decision == Decision::data) { if (q.payload && *q.payload == payload) return true; ++wrong; return false; }
                return false;
            };
            int lo = -1, hi = levels;                    // lo fails, hi assumed to decode
            while (hi - lo > 1) { const int mid = (lo + hi) / 2; (decodes(low + step * mid) ? hi : lo) = mid; }
            need_cn0[std::size_t(t)] = low + step * hi;
        } };
        std::vector<std::jthread> pool; for (unsigned i = 0; i < threads; ++i) pool.emplace_back(work); pool.clear();
        const double top = low + step * levels; const int never = int(std::count(need_cn0.begin(), need_cn0.end(), top));
        std::printf("%s\t%s\t%s\t%.1f\t%.1f\t%.1f\t%d\t%d\t%d\n", bg.name.c_str(), jo ? "3.125 Bd x 6" : "15.625 Bd x 16", paired ? (mode ? "six conditioned" : "six baseline") : second ? (mode == 0 ? "tracking on, one window" : mode == 1 ? "after past-only line gate" : "after limiter and line gate") : mode == 0 ? "tracking off" : mode == 1 ? "tracking on, six windows" : ("after " + cond.first + " filter").c_str(),
                    cap::quantile(need_cn0, .5), cap::quantile(need_cn0, .25), cap::quantile(need_cn0, .75), never, int(wrong), trials); std::fflush(stdout);
    }
}
