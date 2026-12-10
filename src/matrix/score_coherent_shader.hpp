#pragma once

#include <string_view>

namespace datapump::matrix::detail {
// One workgroup owns one public hypothesis. Every word and every rung is
// evaluated; the shader only returns the final per-hypothesis maximum.
inline constexpr std::string_view score_coherent_shader = R"glsl(#version 450
layout(local_size_x = 64) in;
layout(std430, binding = 0) readonly buffer ComplexRows { vec2 samples[]; };
layout(std430, binding = 1) readonly buffer TonePositions { uint positions[]; };
struct Hypothesis { uint row_offset; uint map_offset; int shift; uint row_stride; };
layout(std430, binding = 2) readonly buffer Hypotheses { Hypothesis hypotheses[]; };
struct Result { float score; uint word; uint window; float matrix_support_upper; uint flags; };
layout(std430, binding = 3) writeonly buffer Results { Result results[]; };
layout(push_constant) uniform Batch {
    uint tone_count; uint cells_per_tone; float matrix_error_norm; uint tones_per_hop;
    float confirmation_cutoff;
} batch;
#ifdef MATRIX_HOPPING
#define MAX_RUNGS 1
#else
#define MAX_RUNGS 11
#endif
uint map_entry(uint logical_index) {
    uint packed = positions[logical_index >> 1u];
    uint shift = (logical_index & 1u) * 11u;
    return (packed >> shift) & 2047u;
}
shared float means[MAX_RUNGS][64];
shared float moments[MAX_RUNGS][64];
shared float maxima[MAX_RUNGS][64];
shared uint counts[MAX_RUNGS][64];
shared uint max_words[MAX_RUNGS][64];
void main() {
    const uint h = gl_WorkGroupID.y;
    const uint lane = gl_LocalInvocationID.x;
    const Hypothesis hyp = hypotheses[h];
    const uint flip = (batch.cells_per_tone & uint(hyp.shift) & 1u);
    float best_score = 0.0;
    uint best_word = 0u;
    uint best_window = 0u;
    bool found = false;
    float matrix_support_upper = batch.matrix_error_norm > 0.0
        ? -3.402823466e+38 : uintBitsToFloat(0x7f800000u);
    uint matrix_scored = 0u;
    uint confirm_on_host = 0u;
    uint rung_count =
#ifdef MATRIX_HOPPING
        1u;
#else
        uint(findMSB(batch.tone_count - 1u) + 1);
#endif
    precise float lane_mean[MAX_RUNGS];
    precise float lane_m2[MAX_RUNGS];
    precise float lane_max[MAX_RUNGS];
    uint lane_count[MAX_RUNGS];
    uint lane_max_word[MAX_RUNGS];
    for (uint rung = 0u; rung < rung_count; ++rung) {
        lane_mean[rung] = 0.0;
        lane_m2[rung] = 0.0;
        lane_max[rung] = -3.402823466e+38;
        lane_count[rung] = 0u;
        lane_max_word[rung] = 0xffffffffu;
    }
    // Each word streams through a binary-carry tree. A pending left sum is
    // retained at each level; completed dyadic windows are scored as soon as
    // their right child arrives. This keeps private storage O(log tones).
    for (uint block = 0u; block < 16u; ++block) {
        uint word = block * 64u + lane;
        vec2 pending[MAX_RUNGS];
        precise float word_scores[MAX_RUNGS];
        for (uint rung = 0u; rung < rung_count; ++rung) word_scores[rung] = 0.0;
        for (uint slot = 0u; slot < batch.tone_count; ++slot) {
            uint mapped = map_entry(hyp.map_offset + slot * 1024u + word);
            uint pos = mapped & 511u;
            uint bin = uint(2 * (int(pos) - 176) + hyp.shift) & 1023u;
            vec2 v = samples[hyp.row_offset + slot * hyp.row_stride * 1024u + bin];
            uint turn = ((mapped >> 9u) + ((slot & flip) << 1u)) & 3u;
            if (turn == 1u) v = vec2(v.y, -v.x);
            else if (turn == 2u) v = -v;
            else if (turn == 3u) v = vec2(-v.y, v.x);
            precise float power = v.x * v.x + v.y * v.y;
            if (power > 8.0) v *= inversesqrt(power / 8.0);
#ifdef MATRIX_HOPPING
            if ((slot & 1u) == 0u) pending[0] = v;
            else {
                vec2 pair_sum = pending[0] + v;
                word_scores[0] += dot(pair_sum, pair_sum) * 0.5;
            }
            if (slot + 1u == batch.tone_count && (batch.tone_count & 1u) != 0u)
                word_scores[0] += dot(v, v);
#else
            vec2 carried = v;
            for (uint level = 0u; level < rung_count; ++level) {
                uint child = 1u << level;
                uint parent = child << 1u;
                uint within = (slot + 1u) & (parent - 1u);
                if (within == child) {
                    pending[level] = carried;
                    break;
                }
                if (within == 0u) {
                    carried = pending[level] + carried;
                    word_scores[level] += dot(carried, carried) / float(parent);
                } else {
                    break;
                }
            }
#endif
        }
#ifndef MATRIX_HOPPING
        // Close each rung's final short window from the binary decomposition
        // of tone_count. Build the right tail low-to-high, prepending each
        // larger pending left child to preserve the balanced tree ordering.
        for (uint rung = 0u; rung < rung_count; ++rung) {
            uint window = 1u << (rung + 1u);
            uint tail = batch.tone_count & (window - 1u);
            if (tail != 0u) {
                vec2 sum = vec2(0.0);
                bool have_sum = false;
                for (uint level = 0u; level <= rung; ++level) {
                    if ((tail & (1u << uint(level))) != 0u) {
                        if (have_sum) sum = pending[level] + sum;
                        else { sum = pending[level]; have_sum = true; }
                    }
                }
                word_scores[rung] += dot(sum, sum) / float(tail);
            }
        }
#endif
        for (uint rung = 0u; rung < rung_count; ++rung) {
            uint n = ++lane_count[rung];
            precise float delta = word_scores[rung] - lane_mean[rung];
            lane_mean[rung] += delta / float(n);
            precise float delta_after = word_scores[rung] - lane_mean[rung];
            lane_m2[rung] += delta * delta_after;
            if (word_scores[rung] > lane_max[rung] ||
                (word_scores[rung] == lane_max[rung] && word < lane_max_word[rung])) {
                lane_max[rung] = word_scores[rung];
                lane_max_word[rung] = word;
            }
        }
    }
    for (uint rung = 0u; rung < rung_count; ++rung) {
        means[rung][lane] = lane_mean[rung];
        moments[rung][lane] = lane_m2[rung];
        maxima[rung][lane] = lane_max[rung];
        counts[rung][lane] = lane_count[rung];
        max_words[rung][lane] = lane_max_word[rung];
    }
    barrier();
    uint window = 2u;
    for (uint rung = 0u; rung < rung_count; ++rung, window <<= 1u) {
        for (uint stride = 32u; stride > 0u; stride >>= 1u) {
            if (lane < stride) {
                uint right = lane + stride;
                uint combined = counts[rung][lane] + counts[rung][right];
                precise float delta = means[rung][right] - means[rung][lane];
                precise float weight = float(counts[rung][right]) / float(combined);
                moments[rung][lane] += moments[rung][right] + delta * delta *
                    (float(counts[rung][lane]) * weight);
                means[rung][lane] += delta * weight;
                counts[rung][lane] = combined;
                if (maxima[rung][right] > maxima[rung][lane] ||
                    (maxima[rung][right] == maxima[rung][lane] && max_words[rung][right] < max_words[rung][lane])) {
                    maxima[rung][lane] = maxima[rung][right];
                    max_words[rung][lane] = max_words[rung][right];
                }
            }
            barrier();
        }
        if (lane == 0u) {
            precise float deviation = sqrt(moments[rung][0] / float(counts[rung][0]));
            uint groups = (batch.tone_count + window - 1u) / window;
            precise float maximum = maxima[rung][0];
            precise float group_scale = sqrt(float(groups));
            if (batch.confirmation_cutoff < 32.0) {
                // A high common power can round away differences that the
                // host's double word-power sums retain. Test whether an
                // arithmetic allowance around this rung can reach the
                // cutoff in both physical support and keyed contrast.
                const float epsilon = 1.1920928955078125e-7;
                precise float scale = max(maximum, 1.0);
                // Clipping and complex tree rounding depend on the inputs
                // even when the resulting group sum nearly cancels. The
                // radius is for the vector of exposure-normalized groups.
                precise float radius = 64.0 * epsilon * sqrt(8.0 * float(batch.tone_count));
                precise float allowance = (float(groups) + 64.0) * epsilon * scale +
                    radius * (2.0 * sqrt(scale) + radius);
                precise float support_upper = 2.25 * (maximum + allowance - float(groups)) / group_scale;
                if (support_upper >= batch.confirmation_cutoff &&
                    !(maximum - means[rung][0] + 2.0 * allowance <
                      batch.confirmation_cutoff * (deviation - allowance)))
                    confirm_on_host = 2u;
            }
            if (batch.matrix_error_norm > 0.0 && groups != 0u) {
                precise float raw_max = max(maxima[rung][0], 0.0);
                precise float root = sqrt(raw_max);
                precise float rho = batch.matrix_error_norm;
                precise float amplitude_ceiling = root + rho;
                precise float power_ceiling = amplitude_ceiling * amplitude_ceiling;
                precise float support = 2.25 * (power_ceiling - float(groups)) / sqrt(float(groups));
                matrix_support_upper = max(matrix_support_upper,
                    support + 8.0e-6 * max(abs(support), 1.0));
                precise float perturbation = 2.0 * rho * root + rho * rho;
                precise float slack = 64.0 * 1.1920928955078125e-7 *
                    max(max(raw_max, perturbation), max(deviation, 1.0));
                if (deviation > perturbation + slack ||
                    raw_max - means[rung][0] > 2.0 * perturbation + slack) matrix_scored = 1u;
            }
            if (deviation > 0.0) {
                precise float z = (maxima[rung][0] - means[rung][0]) / deviation;
                precise float support = (maximum - float(groups)) / group_scale;
                precise float value = min(z, 2.25 * support);
                if (!found || value > best_score) {
                    best_score = value;
                    best_word = max_words[rung][0];
                    best_window = min(window, batch.tone_count);
                    found = true;
                }
            }
        }
        barrier();
    }
    if (lane == 0u) results[h] = Result(best_score, best_word, best_window,
        matrix_support_upper, matrix_scored | confirm_on_host);
}
)glsl";
} // namespace datapump::matrix::detail
