// Analysis for the archived 48 ksps real IF. libsndfile and FFTW runtime
// declarations follow the offline fixture pattern in tests/test_matrix_hf_recordings.cpp.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <vector>

#if __has_include(<sndfile.h>)
#include <sndfile.h>
#else
extern "C" {
using sf_count_t = std::int64_t;
struct SF_INFO { sf_count_t frames; int samplerate, channels, format, sections, seekable; };
struct SNDFILE_tag;
SNDFILE_tag* sf_open(const char*, int, SF_INFO*);
int sf_close(SNDFILE_tag*);
sf_count_t sf_read_short(SNDFILE_tag*, short*, sf_count_t);
}
constexpr int SFM_READ = 0x10;
#endif

#if __has_include(<fftw3.h>)
#include <fftw3.h>
#else
extern "C" {
using fftw_complex = double[2];
using fftw_plan = struct fftw_plan_s*;
fftw_plan fftw_plan_dft_r2c_1d(int, double*, fftw_complex*, unsigned);
fftw_plan fftw_plan_dft_1d(int, fftw_complex*, fftw_complex*, int, unsigned);
void fftw_execute(fftw_plan);
void fftw_destroy_plan(fftw_plan);
}
constexpr unsigned FFTW_ESTIMATE = 64;
constexpr int FFTW_BACKWARD = 1;
#endif

namespace study {
using Vec = std::vector<double>;
using Spectrum = std::vector<std::complex<double>>;
constexpr int rate = 48000, frames = 120 * rate;
constexpr int gate = rate / 10, bandwidth = 15000;
constexpr double tau = double(gate) / rate;
inline double db(double p) { return 10 * std::log10(p); }
inline double linear(double d) { return std::pow(10., d / 10); }
void require(bool pass, const char* message) {
    if (!pass) throw std::runtime_error(message);
}
double median(Vec v) {
    require(!v.empty(), "No measurements");
    std::sort(v.begin(), v.end());
    return (v[(v.size()-1)/2] + v[v.size()/2]) / 2;
}
double rms(const Vec& v) {
    return std::sqrt(std::inner_product(v.begin(), v.end(), v.begin(), 0.) / v.size());
}

Vec load(const char* path) {
    SF_INFO info{};
    auto* f = sf_open(path, SFM_READ, &info);
    require(f, "Cannot open FLAC");
    std::vector<short> pcm(2 * frames);
    bool ok = info.samplerate == rate && info.channels == 2 && info.frames == frames
        && info.format == 0x170002 && sf_read_short(f, pcm.data(), pcm.size()) == 2 * frames;
    require(sf_close(f) == 0 && ok, "Expected the 120 s stereo PCM16 FLAC");
    Vec x(frames);
    for (int c : {0, 1}) {
        double energy = 0;
        int peak = 0, rails = 0;
        for (int i = 0; i < frames; ++i) {
            const int s = pcm[2*i+c];
            rails += (s == -32768 || s == 32767);
            peak = std::max(peak, std::abs(s));
            energy += s * s;
            if (!c) x[i] = s;
        }
        std::cout << "channel " << c << " peak " << peak << " rails " << rails
                  << " rms_dBFS " << db(energy / frames / (32768. * 32768)) << '\n';
    }
    return x;
}

struct Event { int start, end; };
std::vector<Event> detect(const Vec& x) {
    // Form 5 ms powers. Fit threshold on the first minute only. Bridge
    // gaps of at most 10 ms and reject isolated clicks and long carriers.
    Vec sum(frames+1), training;
    for (int i = 0; i < frames; ++i) sum[i+1] = sum[i] + x[i]*x[i];
    constexpr int bin = rate/200;
    for (int i = 0; i < frames/2; i += bin) training.push_back(sum[i+bin]-sum[i]);
    const double threshold = median(training)*linear(4.5);
    auto edge = [&](int t, int sign) {
        double best = -1e100;
        int at = t;
        constexpr int w = rate/125;
        for (int i = t-2*bin; i <= t+2*bin; ++i) {
            double change = sign * (sum[i+w]+sum[i-w]-2*sum[i]);
            if (change > best) { best = change; at = i; }
        }
        return at;
    };
    std::vector<Event> events;
    int first = -1, end = -1;
    for (int i = 0; i < frames; i += bin) {
        if (sum[i+bin]-sum[i] > threshold) {
            if (first < 0) first = i;
            end = i+bin;
        } else if (first >= 0 && i-end >= 2*bin) {
            if (end-first >= 12*bin && end-first <= 30*bin &&
                first >= rate/2 && end < frames-4*bin && first+gate+14*bin <= frames) {
                // Noise spikes can join the rising edge. First localize the
                // most energetic 100 ms, then measure its two edges separately.
                int start = first - 10*bin;
                for (int j = start+1; j <= first+10*bin; ++j)
                    if (sum[j+gate]-sum[j] > sum[start+gate]-sum[start]) start = j;
                events.push_back({edge(start, 1), edge(start+gate, -1)});
            }
            first = -1;
        }
    }
    return events;
}

struct Clock { double epoch, period; };
Clock fit(const std::vector<Event>& events, int train) {
    require(train >= 20, "Too few training bursts");
    double t = 0, cross = 0, ss = 0;
    const double middle = (train-1)*0.5;
    for (int i = 0; i < train; ++i) {
        const double time = double(events[i].start) / rate;
        const double k = i-middle;
        t += time;
        cross += time*k;
        ss += k*k;
        if (i) {
            const double gap = double(events[i].start - events[i-1].start) / rate;
            require(gap > 1.2 && gap < 2.5, "Training cadence ambiguous");
        }
    }
    return {t/train - middle*cross/ss, cross/ss};
}

void transform(fftw_plan plan) {
    require(plan, "FFT plan failed");
    fftw_execute(plan);
    fftw_destroy_plan(plan);
}
fftw_complex* data_ptr(Spectrum& s) {
    return reinterpret_cast<fftw_complex*>(s.data());
}
// 4.5 to <19.5 kHz. Only positive-frequency bins of this real IF.
constexpr int low = 450, high = low + bandwidth/10;
Spectrum spectrum(const Vec& x, int start) {
    require(start >= 0 && start+gate <= frames, "Short gate");
    Vec segment(x.begin()+start, x.begin()+start+gate);
    Spectrum result(gate/2+1);
    transform(fftw_plan_dft_r2c_1d(gate, segment.data(), data_ptr(result), FFTW_ESTIMATE));
    return Spectrum(result.begin()+low, result.begin()+high);
}
double power(const Spectrum& a) {
    double p = 0;
    for (auto v : a) p += std::norm(v);
    return p;
}
double match(const Spectrum& ref, const Spectrum& a) {
    // Absolute analytic correlation allows one arbitrary phase and a
    // circular shift of up to 10 ms. Use the same maximization on controls.
    Spectrum product(gate);
    for (int j = 0; j < high-low; ++j) product[j] = a[j]*std::conj(ref[j]);
    transform(fftw_plan_dft_1d(gate, data_ptr(product), data_ptr(product),
                               FFTW_BACKWARD, FFTW_ESTIMATE));
    double peak = 0;
    for (int j = -gate/10; j <= gate/10; ++j)
        peak = std::max(peak, std::norm(product[(j+gate)%gate]));
    return std::sqrt(peak / (power(ref)*power(a)));
}

struct Geometry { double period; Vec errors; };
Geometry measure(const char* path) {
    const Vec x = load(path);
    const auto events = detect(x);
    const int train = std::count_if(events.begin(), events.end(),
        [](Event e) { return e.end < frames/2; });
    const auto clock = fit(events, train);
    const auto ref = spectrum(x, events.front().start);
    std::cout << std::fixed << std::setprecision(8) << "training " << train
              << " epoch_s " << clock.epoch << " period_s " << clock.period << '\n';
    std::ofstream out("events.tsv");
    out << "index\tset\tstart_frame\tend_frame\tpredicted_s\terror_ms\ton_vs_off_dB"
           "\tburst_correlation\tcontrol_correlation\n" << std::fixed << std::setprecision(7);
    Vec widths, intervals, training_errors, errors, contrast, matches, controls;
    std::array<double, 15> on_power{}, off_power{};
    int hits = 0, expected = 0, close = 0;
    for (int i = 0; ; ++i) {
        const double t = clock.epoch + i*clock.period;
        if (t + tau > 120) break;
        if (i >= train) ++expected;
        const auto event = std::find_if(events.begin(), events.end(), [&](Event e) {
            return std::abs(e.start/double(rate)-t) < .050;
        });
        if (event == events.end()) continue;
        const int start = event->start;
        const double error = start/double(rate) - t;
        const auto a = spectrum(x, start), b = spectrum(x, start-rate*2/5);
        const double level = db(power(a)/power(b));
        const double r = match(ref, a), control = match(ref, b);
        out << i << '\t' << (i < train ? "fit" : "test") << '\t' << start << '\t'
            << event->end << '\t' << t << '\t' << error*1000 << '\t'
            << level << '\t' << r << '\t' << control << '\n';
        if (i < train) {
            training_errors.push_back(error);
            widths.push_back(double(event->end-start)/rate);
            if (i) intervals.push_back((start-events[i-1].start)/double(rate));
        } else {
            ++hits;
            close += std::abs(error) < .025;
            errors.push_back(error);
            contrast.push_back(level);
            matches.push_back(r);
            controls.push_back(control);
            for (int j = 0; j < high-low; ++j) {
                on_power[j/100] += std::norm(a[j]);
                off_power[j/100] += std::norm(b[j]);
            }
        }
    }
    out.close();
    require(out.good() && !errors.empty() && int(widths.size()) == train, "Event analysis failed");
    std::cout << "training median_width_ms " << median(widths)*1000
              << " median_interval_s " << median(intervals)
              << " rms_error_ms " << rms(training_errors)*1000 << '\n';
    std::cout << "test predicted " << expected << " within_25ms " << close << " within_50ms " << hits << " extra "
              << int(events.size())-train-hits << " rms_error_ms " << rms(errors)*1000
              << " max_abs_error_ms " << 1000*std::abs(*std::max_element(errors.begin(), errors.end(),
                  [](double a, double b) { return std::abs(a) < std::abs(b); })) << '\n';
    std::cout << "test median_contrast_dB " << median(contrast)
              << " median_corr " << median(matches) << " max_corr "
              << *std::max_element(matches.begin(), matches.end())
              << " median_control_corr " << median(controls) << '\n';
    std::cout << "test pooled_on_off_dB_by_kHz_from_4500Hz";
    for (int j = 0; j < 15; ++j) std::cout << ' ' << std::setprecision(2) << db(on_power[j]/off_power[j]);
    std::cout << '\n';
    for (Event e : events) {
        const double t = double(e.start)/rate;
        const double k = (t-clock.epoch)/clock.period;
        if (std::abs(k-std::round(k))*clock.period >= .050)
            std::cout << "unmatched candidate_s " << std::setprecision(6) << t << '\n';
    }
    require(hits == expected, "Incomplete residual train for the replay");
    training_errors.insert(training_errors.end(), errors.begin(), errors.end());
    return {clock.period, training_errors};
}
} // namespace study
