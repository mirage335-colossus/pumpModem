#pragma once

#include <string_view>

namespace datapump::matrix::detail {

inline constexpr std::string_view long_power_pad_shader = R"glsl(#version 450
layout(local_size_x = 256) in;
layout(push_constant) uniform Shape { uint cells; };
layout(set = 0, binding = 0, std430) readonly buffer Input { vec2 iq[]; };
layout(set = 0, binding = 1, std430) writeonly buffer Spectrum { vec2 spectrum[]; };

void main() {
    uint cell = gl_WorkGroupID.x;
    for (uint bin = gl_LocalInvocationID.x; bin < 1024; bin += 256)
        spectrum[cell * 1024 + bin] = cell < cells && bin < 512 ? iq[cell * 512 + bin] : vec2(0);
}
)glsl";

inline constexpr std::string_view long_power_normalize_shader = R"glsl(#version 450
#extension GL_ARB_gpu_shader_fp64 : require
#ifdef MATRIX_ROLLING_SUBGROUP
#extension GL_KHR_shader_subgroup_basic : require
#extension GL_KHR_shader_subgroup_shuffle : require
#endif
layout(local_size_x = 256) in;
layout(set = 0, binding = 0, std430) readonly buffer Spectrum { vec2 spectrum[]; };
layout(set = 0, binding = 1, std430) writeonly buffer Power { float power[]; };
layout(set = 0, binding = 2, std430) writeonly buffer Means { dvec2 means[]; };
layout(set = 0, binding = 3, std430) buffer Guard { uint needs_reference; };
shared float cell_power[1024];
shared float reference[512];
shared dvec2 parity[256];

uint even_bin(uint position) {
    return (672u + 2u * position) & 1023u;
}

float median_power(uint lane) {
    // Exactly the upper middle of the 352 nominal even lattice positions.
    // Pad the other positions with positive infinity.
#ifdef MATRIX_ROLLING_SUBGROUP
    // Index by subgroup lane so XOR is the exact bitonic partner, without
    // assuming that Vulkan numbers local invocations in hardware-lane order.
    uint low = gl_SubgroupID * gl_SubgroupSize + gl_SubgroupInvocationID;
    uint high = low + 256;
    float a = cell_power[even_bin(low)];
    float b = high < 352 ? cell_power[even_bin(high)] : uintBitsToFloat(0x7f800000u);
    for (uint span = 2; span <= 512; span <<= 1) {
        for (uint gap = span >> 1; gap != 0; gap >>= 1) {
            float partner_a, partner_b;
            if (gap == 256) {
                partner_a = b;
                partner_b = a;
            } else if (gap < gl_SubgroupSize) {
                partner_a = subgroupShuffleXor(a, gap);
                partner_b = subgroupShuffleXor(b, gap);
            } else {
                reference[low] = a;
                reference[high] = b;
                barrier();
                partner_a = reference[low ^ gap];
                partner_b = reference[high ^ gap];
                barrier();
            }
            bool minimum_a = ((low & gap) == 0) == ((low & span) == 0);
            bool minimum_b = ((high & gap) == 0) == ((high & span) == 0);
            a = minimum_a ? min(a, partner_a) : max(a, partner_a);
            b = minimum_b ? min(b, partner_b) : max(b, partner_b);
        }
    }
    if (low == 176) reference[176] = a;
    barrier();
#else
    for (uint p = lane; p < 512; p += 256)
        reference[p] = p < 352 ? cell_power[even_bin(p)] : uintBitsToFloat(0x7f800000u);
    barrier();
    for (uint span = 2; span <= 512; span <<= 1) {
        for (uint gap = span >> 1; gap != 0; gap >>= 1) {
            uint left = lane + (lane & ~(gap - 1));
            uint right = left + gap;
            float a = reference[left];
            float b = reference[right];
            bool ascending = (left & span) == 0;
            reference[left] = ascending ? min(a, b) : max(a, b);
            reference[right] = ascending ? max(a, b) : min(a, b);
            barrier();
        }
    }
#endif
    return reference[176];
}

void main() {
    uint lane = gl_LocalInvocationID.x;
    uint cell = gl_WorkGroupID.x;
    uint row = cell * 1024;
    for (uint bin = lane; bin < 1024; bin += 256) {
        vec2 components = spectrum[row + bin];
        precise float squared = components.x * components.x + components.y * components.y;
        cell_power[bin] = squared;
    }
    barrier();

    float floor_power = max(median_power(lane) / 0.6931471805599453, 1e-24);
    float clip_power = 8.0 * floor_power;
    bool suspect = false;
    for (uint bin = lane; bin < 1024; bin += 256) {
        float squared = cell_power[bin];
        // A strong narrow blocker can round FFT leakage into otherwise quiet
        // bins and then move the median. Refuse the complete checkpoint
        // before commitment when the floor-relative dynamic range is high.
        suspect = suspect || isnan(squared) || isinf(squared) || squared > 4096.0 * floor_power;
        float normalized = min(squared, clip_power) / floor_power;
        cell_power[bin] = normalized;
        power[row + bin] = normalized;
    }
    if (suspect) atomicOr(needs_reference, 1u);
    barrier();

    dvec2 sum = dvec2(0);
    for (uint p = lane; p < 352; p += 256) {
        uint bin = even_bin(p);
        sum += dvec2(cell_power[bin], cell_power[bin + 1]);
    }
    parity[lane] = sum;
    barrier();
    for (uint gap = 128; gap > 0; gap >>= 1) {
        if (lane < gap) parity[lane] += parity[lane + gap];
        barrier();
    }
    if (lane == 0) means[cell] = parity[0] / 352.0lf;
}
)glsl";

inline constexpr std::string_view long_power_checkpoint_shader = R"glsl(#version 450
#extension GL_ARB_gpu_shader_fp64 : require
layout(local_size_x = 256) in;
layout(set = 0, binding = 0, std430) readonly buffer Power { float power[]; };
layout(set = 0, binding = 1, std430) readonly buffer Means { dvec2 means[]; };
layout(set = 0, binding = 2, std430) writeonly buffer Checkpoints { uint deltas[]; };
layout(set = 0, binding = 3, std430) readonly buffer Guard { uint needs_reference; };

void main() {
    if (needs_reference != 0u) return;
    uint first_cell = gl_WorkGroupID.x * 16;
    for (uint bin = gl_LocalInvocationID.x; bin < 1024; bin += 256) {
        precise double sum = 0.0lf;
        for (uint cell = first_cell; cell < first_cell + 16; ++cell)
            sum += double(power[cell * 1024 + bin]) - means[cell][bin & 1];
        double scaled = sum * 4096.0lf;
        // The CPU uses lround, with halfway cases rounded away from zero.
        // Converting a signed result to uint preserves the modular delta.
        deltas[gl_WorkGroupID.x * 1024 + bin] = uint(int(scaled + (scaled < 0.0lf ? -0.5lf : 0.5lf)));
    }
}
)glsl";

} // namespace datapump::matrix::detail
