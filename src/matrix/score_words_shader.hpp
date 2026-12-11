#pragma once

#include <string_view>

namespace datapump::matrix::detail {
inline constexpr std::string_view score_words_shader = R"glsl(#version 450
layout(local_size_x = 128) in;
#ifdef MATRIX_SHIFTED_ROWS
layout(std430, binding = 0) readonly buffer PowerRows { uint row_bits[]; };
#else
layout(std430, binding = 0) readonly buffer PowerRows { float power[]; };
#endif
layout(std430, binding = 1) readonly buffer TonePositions { uint positions[]; };
struct Hypothesis {
    uint row_offset;
    uint map_offset;
    int shift;
    uint row_stride;
};
layout(std430, binding = 2) readonly buffer Hypotheses { Hypothesis hypotheses[]; };
struct CandidateSummary {
    float maximum;
    float mean;
    float deviation;
    uint candidate_index;
    uint candidate_count;
};
layout(std430, binding = 3) writeonly buffer Results { CandidateSummary results[]; };
layout(push_constant) uniform Batch { uint tone_count; } batch;
uint map_entry(uint logical_index) {
    uint packed = positions[logical_index >> 1u];
    uint shift = (logical_index & 1u) * 11u;
    return (packed >> shift) & 2047u;
}
shared float partial_max[128];
shared float partial_mean[128];
shared float partial_m2[128];
shared uint partial_count[128];
shared uint candidate_counts[128];
shared uint candidate_indices[128];
shared float word_scores[1024];
void main() {
    uint hypothesis_index = gl_WorkGroupID.y;
    Hypothesis hypothesis = hypotheses[hypothesis_index];
    uint lane = gl_LocalInvocationID.x;
    precise float lane_max = 0.0;
    precise float lane_mean = 0.0;
    precise float lane_m2 = 0.0;
    uint lane_count = 0;
    for (uint word = lane; word < 1024; word += 128) {
        precise float sum = 0.0;
        for (uint tone = 0; tone < batch.tone_count; ++tone) {
            uint position = map_entry(hypothesis.map_offset + tone * 1024 + word) & 511u;
            uint bin = uint(2 * (int(position) - 176) + hypothesis.shift) & 1023;
#ifdef MATRIX_SHIFTED_ROWS
            // The descriptor's fourth field points to this path's offsets
            // after the contiguous shared power rows in the same buffer.
            bin = (bin + row_bits[hypothesis.row_stride + tone]) & 1023u;
            sum = sum + uintBitsToFloat(row_bits[hypothesis.row_offset + tone * 1024 + bin]);
#else
            sum = sum + power[hypothesis.row_offset + tone * hypothesis.row_stride * 1024 + bin];
#endif
        }
        word_scores[word] = sum;
        lane_max = max(lane_max, sum);
        ++lane_count;
        precise float delta = sum - lane_mean;
        lane_mean = lane_mean + delta / float(lane_count);
        precise float delta_after = sum - lane_mean;
        lane_m2 = lane_m2 + delta * delta_after;
    }
    partial_max[lane] = lane_max;
    partial_mean[lane] = lane_mean;
    partial_m2[lane] = lane_m2;
    partial_count[lane] = lane_count;
    barrier();
    for (uint stride = 64; stride > 0; stride >>= 1) {
        if (lane < stride) {
            uint right = lane + stride;
            partial_max[lane] = max(partial_max[lane], partial_max[right]);
            precise float delta = partial_mean[right] - partial_mean[lane];
            uint combined = partial_count[lane] + partial_count[right];
            precise float right_weight = float(partial_count[right]) / float(combined);
            partial_m2[lane] = partial_m2[lane] + partial_m2[right] +
                delta * delta * (float(partial_count[lane]) * right_weight);
            partial_mean[lane] = partial_mean[lane] + delta * right_weight;
            partial_count[lane] = combined;
        }
        barrier();
    }
    precise float gamma = (4.0 * float(batch.tone_count) * 1.1920928955078125e-7) /
                          (1.0 - 4.0 * float(batch.tone_count) * 1.1920928955078125e-7);
    precise float maximum = partial_max[0];
    precise float minimum_normal = 1.1754943508222875e-38;
    precise float margin = maximum * (2.0 * gamma + 8.0 * 1.1920928955078125e-7) +
                           2.0 * float(batch.tone_count) * minimum_normal;
    precise float threshold = maximum - margin;
    uint local_candidates = 0;
    uint local_first = 0xffffffffu;
    for (uint word = lane; word < 1024; word += 128) {
        if (word_scores[word] >= threshold) {
            ++local_candidates;
            local_first = min(local_first, word);
        }
    }
    candidate_counts[lane] = local_candidates;
    candidate_indices[lane] = local_first;
    barrier();
    for (uint stride = 64; stride > 0; stride >>= 1) {
        if (lane < stride) {
            candidate_counts[lane] += candidate_counts[lane + stride];
            candidate_indices[lane] = min(candidate_indices[lane], candidate_indices[lane + stride]);
        }
        barrier();
    }
    if (lane == 0) {
        results[hypothesis_index].maximum = partial_max[0];
        results[hypothesis_index].mean = partial_mean[0];
        results[hypothesis_index].deviation = sqrt(partial_m2[0] / float(partial_count[0]));
        results[hypothesis_index].candidate_index = candidate_indices[0];
        results[hypothesis_index].candidate_count = candidate_counts[0];
    }
}
)glsl";
} // namespace datapump::matrix::detail
