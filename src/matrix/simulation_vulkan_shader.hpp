#pragma once

#include <string_view>

namespace datapump::matrix::detail {

inline constexpr std::string_view simulation_vulkan_shader = R"shader(#version 450
#extension GL_ARB_gpu_shader_fp64 : require

layout(local_size_x = 128) in;

const uint block_samples = 4096;
const uint source_cell_samples = 512;
const uint position_count = 352;
const int first_bin = -176;
const uint interpolation_phases = 256;
const int interpolation_taps = 48;
const int interpolation_left = 23;
const double tau = 6.2831853071795864769lf;
const double inverse_tau = 0.15915494309189533577lf;
const uint response_start = 2 * source_cell_samples;
const uint weight_start = response_start + 2 * position_count * interpolation_phases;
const uint tone_start = weight_start + interpolation_phases * interpolation_taps;
#ifdef MATRIX_SOURCE_OUTAGES
const uint muted_tone = 0xffffffffu;
#endif

struct Ray {
    double first, rate, origin;
    float covariance[4];
    uint offset, count;
};
struct Block {
    double clock0, clock1, clock2, clock3;
    double carrier0, carrier1, carrier2, carrier3;
    uint source_finished;
};
layout(std430, binding = 0) readonly buffer Entropy { uvec4 entropy[]; };
layout(std430, binding = 1) readonly buffer Models { Ray rays[4]; Block blocks[]; };
layout(std430, binding = 2) readonly buffer Diffusion { double phase[]; };
layout(std430, binding = 3) readonly buffer Constants { uint constants[]; };
layout(std430, binding = 4) readonly buffer Knots { float knots[]; };
layout(std430, binding = 5) buffer Output { uint status; vec2 samples[]; };

layout(push_constant, std430) uniform Settings {
    double first_sample, arrival, delay, support_end, inverse_rate;
    uint count, source_extent, tone_samples, phase_enabled;
    float noise_scale;
    uint model;
    vec2 static_direct, static_delayed;
#ifdef MATRIX_WIDE_SOURCE
    double wide_source_extent, wide_tone_samples, inverse_tone_samples;
#endif
#ifdef MATRIX_SOURCE_RESTART_PHASE
    double source_phase_first;
    uint source_phase_count;
#endif
} p;

vec2 multiply(vec2 a, vec2 b) {
    return vec2(a.x * b.x - a.y * b.y, a.x * b.y + a.y * b.x);
}

vec2 cis(double angle) {
    // Keep enough absolute phase precision over many hours of capture. The
    // device's single-precision trig functions only see the reduced angle.
    precise double reduced = angle - floor(angle * inverse_tau + 0.5lf) * tau;
    float argument = float(reduced);
    return vec2(cos(argument), sin(argument));
}

uint network_word(uint word) {
    return (word << 24) | ((word << 8) & 0x00ff0000u) |
           ((word >> 8) & 0x0000ff00u) | (word >> 24);
}

double uniform53(uvec2 word) {
    return double(network_word(word.x)) * 2.3283064365386962890625e-10lf +
        double(network_word(word.y) >> 11) * 1.1102230246251565404236316680908203125e-16lf;
}

vec2 noise(uint index) {
    uvec4 word = entropy[index];
    double u = uniform53(word.xy);
    float uf = float(u);
    // Subtract from one before narrowing, so the upper 53-bit tail never
    // makes log(0). Near zero use -log(1-u)'s first three terms, avoiding
    // cancellation when the float complement would round to one.
    float power = uf < 0.0009765625 ? uf * (1.0 + uf * (0.5 + uf / 3.0)) :
        -log(float(1.0lf - u));
    double angle = uniform53(word.zw);
    if (angle > 0.5lf) angle -= 1.0lf;
    float phi = float(angle * tau);
    return p.noise_scale * sqrt(power) * vec2(cos(phi), sin(phi));
}

vec2 source_table_at(uint slot) {
    return uintBitsToFloat(uvec2(constants[slot], constants[slot + 1]));
}

uint unpack_tone(uint packed, bool upper) {
#ifdef MATRIX_SOURCE_OUTAGES
    if (packed == muted_tone) return packed;
#endif
    uint offset = packed >> 11;
    uint tone = packed & 0x7ffu;
    if (upper && offset != 0u) tone = (tone & ~511u) | ((tone & 511u) + offset);
    return tone;
}

#ifdef MATRIX_WIDE_SOURCE
#define MatrixSourceIndex double
#define matrix_source_extent p.wide_source_extent

double integer_index(double coordinate) { return floor(coordinate); }

uint tone_index(double index, out double within_tone) {
    uint tone = uint(floor(index * p.inverse_tone_samples));
    // A reciprocal product can round to a neighboring tone at a boundary.
    // Check its exact integer remainder before reading the table.
    precise double remainder = index - double(tone) * p.wide_tone_samples;
    if (remainder < 0.0lf) {
        --tone;
        remainder += p.wide_tone_samples;
    } else if (remainder >= p.wide_tone_samples) {
        ++tone;
        remainder -= p.wide_tone_samples;
    }
    within_tone = remainder;
    return tone;
}

uint tone_at(double index) {
    double within_tone;
    uint packed = constants[tone_start + tone_index(index, within_tone)];
    bool upper = mod(floor(index / double(source_cell_samples)), 2.0lf) != 0.0lf;
    return unpack_tone(packed, upper);
}

bool interior_tone(double center, out uint tone) {
    if (center >= matrix_source_extent) return false;
    double within_tone;
    uint index = tone_index(center, within_tone);
    if (within_tone < double(interpolation_left) ||
        p.wide_tone_samples - within_tone <= double(interpolation_taps - interpolation_left - 1)) return false;
    double within_cell = center - double(source_cell_samples) * floor(center / double(source_cell_samples));
    uint packed = constants[tone_start + index];
    if ((packed >> 11) != 0u && (within_cell < double(interpolation_left) ||
        double(source_cell_samples) - within_cell <= double(interpolation_taps - interpolation_left - 1))) return false;
    tone = unpack_tone(packed, mod(floor(center / double(source_cell_samples)), 2.0lf) != 0.0lf);
    return true;
}

uint phase_index_at(double index) {
    const double cells_per_sample = 1.0lf / double(source_cell_samples);
    return uint(index - double(source_cell_samples) * floor(index * cells_per_sample));
}
#else
#define MatrixSourceIndex uint
#define matrix_source_extent p.source_extent

uint integer_index(double coordinate) { return uint(coordinate); }
uint tone_at(uint index) {
    uint packed = constants[tone_start + index / p.tone_samples];
    return unpack_tone(packed, ((index / source_cell_samples) & 1u) != 0u);
}

bool interior_tone(uint center, out uint tone) {
    uint within_tone = center % p.tone_samples;
    if (center >= matrix_source_extent || within_tone < uint(interpolation_left) ||
        p.tone_samples - within_tone <= uint(interpolation_taps - interpolation_left - 1)) return false;
    uint within_cell = center % source_cell_samples;
    uint packed = constants[tone_start + center / p.tone_samples];
    if ((packed >> 11) != 0u && (within_cell < uint(interpolation_left) ||
        source_cell_samples - within_cell <= uint(interpolation_taps - interpolation_left - 1))) return false;
    tone = tone_at(center);
    return true;
}

uint phase_index_at(uint index) { return index; }
#endif

vec2 oscillator(uint tone, MatrixSourceIndex index) {
    uint position = tone & 511u;
    uint quarter_phase = (tone >> 9) & 3u;
    uint phase_index = (uint(first_bin + int(position)) * phase_index_at(index) + quarter_phase * 128u) & 511u;
    return source_table_at(2 * phase_index);
}

vec2 integer_sample(double coordinate) {
    if (coordinate < 0.0lf || coordinate >= double(matrix_source_extent)) return vec2(0.0);
    MatrixSourceIndex index = integer_index(coordinate);
#ifdef MATRIX_SOURCE_OUTAGES
    uint tone = tone_at(index);
    if (tone == muted_tone) return vec2(0.0);
    return oscillator(tone, index);
#else
    return oscillator(tone_at(index), index);
#endif
}

#ifdef MATRIX_SOURCE_RESTART_PHASE
vec2 unrotated_source_sample(double coordinate) {
#else
vec2 source_sample(double coordinate) {
#endif
    if (coordinate < 0.0lf || coordinate >= double(matrix_source_extent) + 24.0lf) return vec2(0.0);
    MatrixSourceIndex center = integer_index(coordinate);
    double fraction = coordinate - double(center);
    if (fraction == 0.0lf) return integer_sample(coordinate);
    precise double phase_coordinate = fraction * double(interpolation_phases);
    uint phase_slot = uint(phase_coordinate);
    if (phase_coordinate - double(phase_slot) >= 0.5lf) ++phase_slot;
    if (phase_slot == interpolation_phases) {
        ++center;
        phase_slot = 0;
    }
    uint tone;
    if (interior_tone(center, tone)) {
#ifdef MATRIX_SOURCE_OUTAGES
        if (tone == muted_tone) return vec2(0.0);
#endif
        uint response_slot = response_start + 2 * ((tone & 511u) * interpolation_phases + phase_slot);
        return multiply(oscillator(tone, center), source_table_at(response_slot));
    }
    vec2 result = vec2(0.0);
    for (int tap = 0; tap < interpolation_taps; ++tap) {
        uint weight = weight_start + phase_slot * interpolation_taps + uint(tap);
        result += integer_sample(double(center) + double(tap - interpolation_left)) * uintBitsToFloat(constants[weight]);
    }
    return result;
}

#ifdef MATRIX_SOURCE_RESTART_PHASE
vec2 source_sample(double coordinate) {
    if (coordinate < 0.0lf || coordinate >= double(matrix_source_extent) + 24.0lf) return vec2(0.0);
    const double samples_per_cell = double(source_cell_samples);
    precise double relative = coordinate - p.source_phase_first;
    double cell = floor(relative / samples_per_cell);
    if (cell < 0.0lf || cell >= double(p.source_phase_count)) {
        atomicOr(status, 4u);
        return vec2(0.0);
    }
    // The host appends transmitter coefficients after any receive diffusion.
    uint first = (p.phase_enabled != 0 ? p.count : 0u) + 3u * uint(cell);
    precise double local = relative - cell * samples_per_cell;
    precise double angle = phase[first] + local * (phase[first + 1] + local * phase[first + 2]);
    // Apply transmitter phase at each ray's emission time. An echo may
    // still contain the prior transmitter phase after direct arrival changes.
    return multiply(unrotated_source_sample(coordinate), cis(angle));
}
#endif

float ray_value(uint ray, double seconds) {
    Ray r = rays[ray];
    precise double coordinate = seconds * r.rate + r.origin;
    double whole = floor(coordinate);
    double index = whole - r.first;
    if (index < 1.0lf || index + 2.0lf >= double(r.count)) {
        atomicOr(status, 1u);
        return 0.0;
    }
    float u = float(coordinate - whole);
    float u2 = u * u;
    float u3 = u2 * u;
    vec4 weights = vec4(-0.5*u + u2 - 0.5*u3, 1.0 - 2.5*u2 + 1.5*u3,
                        0.5*u + 2.0*u2 - 1.5*u3, -0.5*u2 + 0.5*u3);
    uint first = r.offset + uint(index) - 1;
    vec4 neighbors = vec4(knots[first], knots[first + 1], knots[first + 2], knots[first + 3]);
    float variance = r.covariance[0] * dot(weights, weights) + 2.0 * (
        r.covariance[1] * dot(weights.xyz, weights.yzw) +
        r.covariance[2] * dot(weights.xy, weights.zw) + r.covariance[3] * weights.x * weights.w);
    return dot(weights, neighbors) * inversesqrt(variance);
}

vec2 propagated(uint i) {
    Block block = blocks[i / block_samples];
    if (block.source_finished != 0) return vec2(0.0);
    double local_index = double(i % block_samples);
    precise double displacement = block.clock0 + local_index *
        (block.clock1 + local_index * (block.clock2 + local_index * block.clock3));
    precise double source_index = (p.first_sample + double(i)) + displacement - p.arrival;
    if (source_index < 0.0lf || source_index >= p.support_end) return vec2(0.0);
    vec2 value = source_sample(source_index);
    if (p.model == 2u) {
        double seconds = source_index * p.inverse_rate;
        vec2 d = vec2(ray_value(0, seconds), ray_value(1, seconds));
        vec2 r = vec2(ray_value(2, seconds), ray_value(3, seconds));
        // The individual real and imaginary fields contribute one half of
        // each proper complex ray's variance. Both paths have equal power.
        value = 0.5 * (multiply(value, d) + multiply(source_sample(source_index - p.delay), r));
    } else if (p.model == 1u) {
        value = 0.7071067811865475244 * (multiply(value, p.static_direct) +
            multiply(source_sample(source_index - p.delay), p.static_delayed));
    }
    double offset_phase = p.phase_enabled != 0 ? phase[i] : 0.0lf;
    precise double carrier = block.carrier0 + local_index *
        (block.carrier1 + local_index * (block.carrier2 + local_index * block.carrier3));
    return multiply(value, cis(offset_phase + carrier));
}

void main() {
    uint row = gl_WorkGroupID.y * gl_NumWorkGroups.x + gl_WorkGroupID.x;
    uint index = row * gl_WorkGroupSize.x + gl_LocalInvocationID.x;
    if (index >= p.count) return;
    vec2 value = noise(index);
#ifndef MATRIX_NOISE_ONLY
    value += propagated(index);
#endif
    if (any(isnan(value)) || any(isinf(value))) atomicOr(status, 2u);
    samples[index] = value;
}
)shader";

} // namespace datapump::matrix::detail
