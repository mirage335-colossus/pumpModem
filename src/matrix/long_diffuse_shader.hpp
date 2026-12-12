#pragma once

#include <string_view>

namespace datapump::matrix::detail {

inline constexpr std::string_view long_diffuse_pad_shader = R"glsl(#version 450
layout(local_size_x = 256) in;
layout(push_constant) uniform Shape { uint look_samples; uint fft_samples; uint looks; };
layout(set = 0, binding = 0, std430) readonly buffer Input { vec2 iq[]; };
layout(set = 0, binding = 1, std430) writeonly buffer Spectrum { vec2 spectrum[]; };

void main() {
    uint look = gl_WorkGroupID.x;
    for (uint bin = gl_LocalInvocationID.x; bin < fft_samples; bin += 256)
        spectrum[look * fft_samples + bin] = look < looks && bin < look_samples
            ? iq[look * look_samples + bin] : vec2(0);
}
)glsl";

// LongDiffuse::project_look on the resident VkFFT spectrum. The floor uses
// only the declared keyed positions. The weighted means retain both carrier
// parities independently, including when the position pool is guarded.
inline constexpr std::string_view long_diffuse_normalize_shader = R"glsl(#version 450
#extension GL_ARB_gpu_shader_fp64 : require
layout(local_size_x = 256) in;
layout(push_constant) uniform Shape {
    uint fft_samples, look_samples, reference_begin, reference_count, side_bins, sort_size;
    double weights[9];
};
layout(set = 0, binding = 0, std430) readonly buffer Spectrum { vec2 spectrum[]; };
layout(set = 0, binding = 1, std430) writeonly buffer Weighted { double weighted[]; };
layout(set = 0, binding = 2, std430) writeonly buffer Means { dvec2 means[]; };
layout(set = 0, binding = 3, std430) buffer Guard { uint needs_reference; };
shared float reference[512];
shared dvec2 parity[256];

float power(uint origin, uint bin) {
    vec2 components = spectrum[origin + bin];
    precise float squared = components.x * components.x + components.y * components.y;
    return squared;
}

float normalized(uint origin, uint bin, float floor_power) {
    return min(power(origin, bin), 8.0 * floor_power) / floor_power;
}

void main() {
    uint lane = gl_LocalInvocationID.x;
    uint look = gl_WorkGroupID.x;
    uint origin = look * fft_samples;
    uint grid_step = fft_samples / 1024;
    uint mode_step = fft_samples / look_samples;
    uint mask = fft_samples - 1;
    for (uint p = lane; p < sort_size; p += 256) {
        uint bin = ((672u + 2u * (reference_begin + p)) & 1023u) * grid_step;
        reference[p] = p < reference_count ? power(origin, bin) : uintBitsToFloat(0x7f800000u);
    }
    barrier();
    for (uint span = 2; span <= sort_size; span <<= 1) {
        for (uint gap = span >> 1; gap != 0; gap >>= 1) {
            if (lane < sort_size / 2) {
                uint left = lane + (lane & ~(gap - 1));
                uint right = left + gap;
                float a = reference[left];
                float b = reference[right];
                bool ascending = (left & span) == 0;
                reference[left] = ascending ? min(a, b) : max(a, b);
                reference[right] = ascending ? max(a, b) : min(a, b);
            }
            barrier();
        }
    }
    float floor_power = max(reference[reference_count / 2] / 0.6931471805599453, 1e-24);
    bool suspect = false;
    for (uint k = lane; k < fft_samples; k += 256) {
        float squared = power(origin, k);
        suspect = suspect || isnan(squared) || isinf(squared) || squared > 4096.0 * floor_power;
    }
    if (suspect) atomicOr(needs_reference, 1u);

    dvec2 sum = dvec2(0);
    for (uint bin = lane; bin < 1024; bin += 256) {
        uint k = bin * grid_step;
        precise double value = double(normalized(origin, k, floor_power));
        for (uint side = 1; side <= side_bins; ++side) {
            uint offset = side * mode_step;
            float pair = normalized(origin, (k - offset) & mask, floor_power) +
                normalized(origin, (k + offset) & mask, floor_power);
            value += weights[side] * double(pair);
        }
        weighted[look * 1024 + bin] = value;
        uint position = ((bin - 672u) & 1023u) / 2;
        if (position >= reference_begin && position - reference_begin < reference_count)
            sum[bin & 1u] += value;
    }
    parity[lane] = sum;
    barrier();
    for (uint gap = 128; gap > 0; gap >>= 1) {
        if (lane < gap) parity[lane] += parity[lane + gap];
        barrier();
    }
    if (lane == 0) means[look] = parity[0] / double(reference_count);
}
)glsl";

// Accumulate independent looks in the original time order and preserve the
// signed Q12 rounding and clipping of LongPower's CPU reference.
inline constexpr std::string_view long_diffuse_checkpoint_shader = R"glsl(#version 450
#extension GL_ARB_gpu_shader_fp64 : require
layout(local_size_x = 256) in;
layout(push_constant) uniform Shape { uint looks_per_checkpoint; double noise_scale; };
layout(set = 0, binding = 0, std430) readonly buffer Weighted { double weighted[]; };
layout(set = 0, binding = 1, std430) readonly buffer Means { dvec2 means[]; };
layout(set = 0, binding = 2, std430) writeonly buffer Checkpoints { uint deltas[]; };
layout(set = 0, binding = 3, std430) readonly buffer Guard { uint needs_reference; };

void main() {
    if (needs_reference != 0u) return;
    uint checkpoint = gl_WorkGroupID.x;
    uint first = checkpoint * looks_per_checkpoint;
    for (uint bin = gl_LocalInvocationID.x; bin < 1024; bin += 256) {
        precise double sum = 0.0lf;
        for (uint look = first; look < first + looks_per_checkpoint; ++look)
            sum += noise_scale * (weighted[look * 1024 + bin] - means[look][bin & 1u]);
        double scaled = clamp(sum, -128.0lf, 128.0lf) * 4096.0lf;
        deltas[checkpoint * 1024 + bin] = uint(int(scaled + (scaled < 0.0lf ? -0.5lf : 0.5lf)));
    }
}
)glsl";

} // namespace datapump::matrix::detail
