#pragma once

#include "datapump/matrix/receiver.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

namespace datapump::matrix::detail {

// SO-131 sometimes relaxes toward a common frequency during a held tone.
// At a transition the unknown bias largely cancels. Keep only measured
// peaks. A missing, weak or unobserved look cannot support a transition.
class So131Jumps {
    static constexpr float absent = std::numeric_limits<float>::quiet_NaN();
    static constexpr unsigned max_fft = 512;
    static constexpr unsigned max_positions = 64;
    std::vector<float> peaks_;
    unsigned hop_, phases_, looks_, positions_, inset_;
    float spacing_;

    // All look geometries use a half-bin projection. Quadratic interpolation
    // is for differential scoring only. It never steers a hardware dial.
    static float peak(std::span<const Sample> fft) {
        if (fft.empty() || fft.size()>max_fft) return absent;
        const int size = int(fft.size()), edge = size * 7 / 32; // ±1750 Hz
        std::array<float,2*(max_fft*7/32)+1> sorted;
        auto power = [&](int k) { return std::norm(fft[(k + size) % size]); };
        int at = 0;
        float best = 0;
        for (int i = -edge; i <= edge; ++i) {
            const float v = sorted[i + edge] = power(i);
            if (v > best) { best = v; at = i; }
        }
        if (!(best > 0) || std::abs(at) == edge) return absent;
        std::nth_element(sorted.begin(), sorted.begin()+edge, sorted.begin()+2*edge+1);
        if (best < 16 * sorted[edge]) return absent;
        const auto a = power(at-1), b = power(at+1), curvature = 2*best-a-b;
        const float fraction = curvature > 0 ? std::clamp(.5f*(b-a)/curvature,-.5f,.5f) : 0.f;
        return (at+fraction)*(8000.f/size);
    }

    struct Hold { float left, right; };
    Hold hold(std::uint64_t first, std::uint64_t next) const {
        const auto last = (looks_-1)*phases_;
        if (first >= next || next-first > peaks_.size() || next-first <= last) return {absent,absent};
        // Sample about a fifth of the way into each end of a tone. With
        // ten 16 ms looks these are the 32 and 128 ms measurement points.
        auto get = [&](unsigned n) { return peaks_[(first+n) % peaks_.size()]; };
        if (looks_ > 10) {
            // A long hold can fade in the middle, or drift all the way
            // back to the common frequency. Only the observed ends are
            // relevant. Require a strong neighbourhood at each edge.
            for (unsigned n=0; n<3; ++n)
                if (!std::isfinite(get(n)) || !std::isfinite(get(last-n))) return {absent,absent};
        } else if (looks_ >= 3) {
            for (unsigned n = phases_/2; n < last; n += phases_)
                if (!std::isfinite(get(n))) return {absent,absent};
        }
        return {get(inset_),get(last-inset_)};
    }

    // The density on q is normalized over *all* positions for every p.
    // Thus each multiplicative factor has conditional mean one under an
    // independent random keyed placement, even when two jumps share a
    // tone. The uniform component keeps a bad jump from vetoing a word.
    // Work in the log domain. Use one table of differences, not N² logs.
    using Scores = std::array<float,words>;
    static void add(Scores& scores, const MfskCode& code, const MfskCode::Placement& before,
                    const MfskCode::Placement& after, int n, float delta, float sigma) {
        std::array<float,2*max_positions-1> density;
        std::array<float,max_positions> correction;
        float sum = 0;
        for (int i=1-n; i<n; ++i) {
            const float u = (float(i) - delta) / sigma;
            const float w = .1f / n + .9f * std::exp(-.5f*u*u) / (2.5066283f*sigma);
            density[i+n-1] = w;
            if (i >= 0) sum += w;
        }
        for (int p=0; p<n; ++p) {
            correction[p] = std::log(float(n) / sum);
            if (p+1 < n) sum += density[n-2-p] - density[2*n-2-p];
        }
        for (int i=0; i<2*n-1; ++i) density[i] = std::log(density[i]);
        const auto& left = code.labels[before.symbol];
        const auto& right = code.labels[after.symbol];
        for (unsigned word=0; word<words; ++word) {
            const int p = before.position[left[word]], q = after.position[right[word]];
            scores[word] += density[q-p+n-1] + correction[p];
        }
    }

public:
    static bool eligible(const Profile& p, const Search& s) {
        // The decimated long-HF history does not retain both edges.
        return s.so131_jump_recovery && p.coded_mfsk && !p.fhss.enabled() && !p.hopping &&
               p.mfsk_looks && p.mfsk_base_look_samples()<=max_fft/2 &&
               p.position_count()>=2 && p.position_count()<=max_positions &&
               p.mfsk_history_step()==p.mfsk_projection_step();
    }
    static std::uint64_t workspace(const Profile& p, const Search& s, std::uint64_t rows) {
        return eligible(p,s) ? sizeof(So131Jumps) + rows*sizeof(float) : 0;
    }
    So131Jumps(const Profile& p, std::size_t rows)
        : peaks_(rows,absent), hop_(p.mfsk_projection_step()), phases_(p.mfsk_base_look_samples()/hop_),
          looks_(p.mfsk_looks), positions_(unsigned(p.position_count())),
          inset_(unsigned(std::max(0L,std::lround(std::min(.2*looks_*phases_,256./hop_)-.5*phases_)))),
          spacing_(float(p.tone_spacing_hz())) {}
    void reset() { std::fill(peaks_.begin(),peaks_.end(),absent); }
    void observe(std::uint64_t index, std::span<const Sample> fft) {
        peaks_[index % peaks_.size()] = peak(fft);
    }

    struct Result { unsigned word = 0; float score = 0; std::size_t work = 0; };
    template<class Index>
    Result score(const MfskCode& code, const Index& index, std::uint64_t next, float cutoff) const {
        // Limit a path to at most 13 adjacent transitions. Longer spans
        // quickly lose their advantage as the individual errors add.
        if (!code.layout_width || code.layout_width>7 || code.tones.size()%symbols ||
            positions_<2 || positions_>max_positions || !looks_) return {};
        using Tone = MfskCode::Placement;
        const auto samples = std::size_t(looks_) * phases_ * hop_;
        // Interleaved words have at most one placement per physical
        // stripe. Sum observed intervening jumps only across intact
        // holds. No other lane's word or assumed payload is required.
        auto visit = [&](auto&& use) {
            const Tone* prev = nullptr;
            for (std::size_t base=0; base<code.tones.size(); base+=symbols) {
                std::array<const Tone*,symbols> ordered{};
                for (const auto& t : std::span(code.tones).subspan(base,symbols))
                    ordered[t.offset/samples/code.layout_width % symbols] = &t;
                for (const auto* tone : ordered) {
                    if (!tone) { prev = nullptr; continue; }
                    if (prev) {
                        auto old = hold(index(prev->offset),next);
                        float hz = 0;
                        for (auto at=prev->offset+samples; at<=tone->offset; at+=samples) {
                            if (!std::isfinite(old.right)) { hz=absent; break; }
                            auto current = hold(index(at),next);
                            hz += current.left - old.right;
                            old = current;
                        }
                        if (std::isfinite(hz))
                            use(*prev,*tone,hz/spacing_,unsigned((tone->offset-prev->offset)/samples));
                    }
                    prev = tone;
                }
            }
        };
        unsigned count = 0;
        bool moved = false;
        visit([&](const auto&, const auto&, float delta, unsigned) {
            ++count;
            moved |= std::abs(delta) >= 1.f;
        });
        // A single placement cannot contribute more than log(N). Skip
        // all word scoring if even that ideal bound is insufficient.
        if (!moved || count*std::log(double(positions_)) <= .5*cutoff*cutoff) return {};
        std::array<Scores,2> scores{};
        visit([&](const auto& before, const auto& after, float delta, unsigned distance) {
            const float sigma = 1.05f * std::sqrt(float(distance));
            // The measured 1.30 includes the hold relaxation. Keep an
            // independent unity hypothesis for compensated transmissions.
            add(scores[0],code,before,after,positions_,delta/1.30f,sigma);
            add(scores[1],code,before,after,positions_,delta,sigma);
        });
        Result result{.work=2*words};
        for (const auto& s : scores) {
            auto best = std::max_element(s.begin(),s.end());
            const float value = std::sqrt(2.f * std::max(0.f,*best));
            if (value > result.score) result = {unsigned(best-s.begin()),value,2*words};
        }
        return result;
    }
};

} // namespace datapump::matrix::detail
