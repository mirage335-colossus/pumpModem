#pragma once

#include <string_view>

namespace datapump::matrix::detail {

// Six radix-2 DIF stages reduce each zero-padded 1024-point transform to
// 64 independent length-16 DFTs. A subgroup advances 16 leaves together,
// with four compensated real contractions producing their complex output.
inline constexpr std::string_view long_power_tensor_shader = R"glsl(#version 450
#extension GL_KHR_cooperative_matrix : require
#extension GL_KHR_memory_scope_semantics : require
#extension GL_KHR_shader_subgroup_basic : require
#extension GL_KHR_shader_subgroup_arithmetic : require
#extension GL_EXT_shader_explicit_arithmetic_types_float16 : require

layout(local_size_x = 128) in;
layout(set = 0, binding = 0, std430) readonly buffer Input { vec2 samples[]; };
layout(set = 0, binding = 1, std430) writeonly buffer Output { vec2 spectrum[]; };
layout(set = 0, binding = 2, std430) readonly buffer Roots { vec2 roots[]; };

#define Left coopmat<float16_t, gl_ScopeSubgroup, 16, 16, gl_MatrixUseA>
#define Right coopmat<float16_t, gl_ScopeSubgroup, 16, 16, gl_MatrixUseB>
#define Result coopmat<float, gl_ScopeSubgroup, 16, 16, gl_MatrixUseAccumulator>

const uint rows = 16u;
const uint tile_entries = rows * rows;
const uint bins = 1024u;
const uint aperture_samples = bins / 2u;
const int row_major = gl_CooperativeMatrixLayoutRowMajor;
const float residual_scale = 2048.0;

shared vec2 dif[bins];
shared float16_t root_high[2 * tile_entries];
shared float16_t root_residual[2 * tile_entries];
shared float16_t input_high[2 * bins];
shared float16_t input_residual[2 * bins];
shared float output_real[bins];
shared float output_imag[bins];

vec2 cmul(vec2 a, vec2 b) {
    return vec2(a.x * b.x - a.y * b.y, a.x * b.y + a.y * b.x);
}

void split_half(vec2 value, out f16vec2 high, out f16vec2 residual) {
    // Round the mantissa to nearest even in integer space. Keep values
    // below the normal half range entirely in the scaled residual.
    const uvec2 bits = floatBitsToUint(value);
    const uvec2 rounded_bits = (bits + uvec2(4095u) + ((bits >> 13u) & uvec2(1u))) & uvec2(0xffffe000u);
    const vec2 rounded = mix(vec2(0.0), uintBitsToFloat(rounded_bits),
                             greaterThanEqual(abs(value), vec2(1.0 / 16384.0)));
    precise vec2 difference = value - rounded;
    high = f16vec2(rounded);
    residual = f16vec2(difference * residual_scale);
}

Result product(Left ah, Left al, Right bh, Right bl) {
    Result correction = coopMatMulAdd(ah, bl, Result(0.0));
    correction = coopMatMulAdd(al, bh, correction);
    // Add terms after the matrix contractions. Small corrections can round
    // away in the internal alignment of a large MMA accumulation.
    const Result primary = coopMatMulAdd(ah, bh, Result(0.0));
    return primary + correction * (1.0 / residual_scale);
}

void main() {
    const uint lane = gl_LocalInvocationIndex;
    const uint aperture = gl_WorkGroupID.x;

    // In the first DIF stage the right input is zero by construction.
    for (uint i = lane; i < aperture_samples; i += gl_WorkGroupSize.x) {
        const vec2 sample_value = samples[aperture * aperture_samples + i];
        dif[i] = sample_value;
        dif[i + aperture_samples] = cmul(sample_value, roots[i]);
    }
    for (uint i = lane; i < tile_entries; i += gl_WorkGroupSize.x) {
        const uint angle = (i / rows * (i % rows)) * (bins / rows) % bins;
        const vec2 value = angle < aperture_samples ? roots[angle] : -roots[angle - aperture_samples];
        f16vec2 high, residual;
        split_half(value, high, residual);
        root_high[i] = high.x;
        root_high[i + tile_entries] = high.y;
        root_residual[i] = residual.x;
        root_residual[i + tile_entries] = residual.y;
    }
    barrier();

    for (uint half_width = aperture_samples / 2u; half_width >= rows; half_width /= 2u) {
        for (uint i = lane; i < aperture_samples; i += gl_WorkGroupSize.x) {
            const uint position = i % half_width;
            const uint left = i / half_width * (2u * half_width) + position;
            const uint right = left + half_width;
            const vec2 x = dif[left], y = dif[right];
            dif[left] = x + y;
            dif[right] = cmul(x - y, roots[position * (aperture_samples / half_width)]);
        }
        barrier();
    }

    const uint first = gl_SubgroupID * tile_entries;
    const uint sublane = gl_SubgroupInvocationID;
    float local_peak = 0.0;
    for (uint i = sublane; i < tile_entries; i += gl_SubgroupSize) {
        const vec2 magnitude = abs(dif[first + i]);
        local_peak = max(local_peak, max(magnitude.x, magnitude.y));
    }
    int exponent;
    // Fill the half range above its denormal floor. A peak in [1024, 2048)
    // leaves ample headroom for the half operands and scaled residuals.
    frexp(max(subgroupMax(local_peak), 1.e-20), exponent);
    exponent -= 11;
    const float scale = ldexp(1.0, exponent);
    const float inverse = ldexp(1.0, -exponent);
    for (uint i = sublane; i < tile_entries; i += gl_SubgroupSize) {
        const uint column = i / rows;
        const uint row = i % rows;
        const uint packed = first + row * rows + column;
        const vec2 value = dif[first + i] * inverse;
        f16vec2 high, residual;
        split_half(value, high, residual);
        input_high[packed] = high.x;
        input_high[packed + bins] = high.y;
        input_residual[packed] = residual.x;
        input_residual[packed + bins] = residual.y;
    }
    barrier();

    Left cos_high, cos_residual, sin_high, sin_residual;
    Right real_high, real_residual, imag_high, imag_residual;
    coopMatLoad(cos_high, root_high, 0u, rows, row_major);
    coopMatLoad(cos_residual, root_residual, 0u, rows, row_major);
    coopMatLoad(sin_high, root_high, tile_entries, rows, row_major);
    coopMatLoad(sin_residual, root_residual, tile_entries, rows, row_major);
    coopMatLoad(real_high, input_high, first, rows, row_major);
    coopMatLoad(real_residual, input_residual, first, rows, row_major);
    coopMatLoad(imag_high, input_high, first + bins, rows, row_major);
    coopMatLoad(imag_residual, input_residual, first + bins, rows, row_major);
    const Result real_part = product(cos_high, cos_residual, real_high, real_residual)
                           - product(sin_high, sin_residual, imag_high, imag_residual);
    const Result imag_part = product(cos_high, cos_residual, imag_high, imag_residual)
                           + product(sin_high, sin_residual, real_high, real_residual);
    coopMatStore(real_part, output_real, first, rows, row_major);
    coopMatStore(imag_part, output_imag, first, rows, row_major);
    barrier();

    for (uint i = sublane; i < tile_entries; i += gl_SubgroupSize) {
        // A DIF prefix inverts the low frequency digits of each leaf.
        const uint leaf = first / rows + i % rows;
        const uint low_bin = bitfieldReverse(leaf) >> 26u;
        const uint bin_index = low_bin + (bins / rows) * (i / rows);
        spectrum[aperture * bins + bin_index] = vec2(output_real[first + i], output_imag[first + i]) * scale;
    }
}
)glsl";

} // namespace datapump::matrix::detail
