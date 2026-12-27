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
const uint muted_tone = 0xffffffffu;
const uint outage_flag = 0x80000000u;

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
layout(std430, binding = 1) readonly buffer Models {
    Ray rays[4];
    Block blocks[256];
#ifdef MATRIX_SOURCE_CARRIER
    uint carrier[];
#endif
};
layout(std430, binding = 2) readonly buffer Diffusion { double phase[]; };
layout(std430, binding = 3) readonly buffer Constants { uint constants[]; };
layout(std430, binding = 4) readonly buffer Knots { float knots[]; };
layout(std430, binding = 5) buffer Output { uint status; vec2 samples[]; };

layout(push_constant, std430) uniform Settings {
    double first_sample, arrival, delay, support_end, inverse_rate, transition_limit;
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

#ifdef MATRIX_SMOOTH_TONES
double source_tone_samples() {
#ifdef MATRIX_WIDE_SOURCE
    return p.wide_tone_samples;
#else
    return double(p.tone_samples);
#endif
}

uint source_tone_count() {
#ifdef MATRIX_WIDE_SOURCE
    return uint(round(p.wide_source_extent * p.inverse_tone_samples));
#else
    return p.source_extent / p.tone_samples;
#endif
}

double transition_width(uint before, uint after) {
#ifdef MATRIX_ROLLING_GLIDES
    const double rate = 1.0lf / p.inverse_rate;
    const double scale = rate / 8000.0lf;
    const int previous = int(before & 511u);
    const int following = int(after & 511u);
    const double edge = double(max(abs(previous + first_bin), abs(following + first_bin))) * scale;
    const double step = double(abs(following - previous)) * scale;
    const double normalized_duration = source_tone_samples() / scale;
    const double half_width = normalized_duration >= double(MATRIX_GLIDE_LONG_SAMPLES) &&
        (step >= double(MATRIX_GLIDE_LARGE_STEP) ||
         (step >= double(MATRIX_GLIDE_EDGE_STEP) && edge >= double(MATRIX_GLIDE_EDGE_BIN)))
        ? double(MATRIX_MAX_TRANSITION_SAMPLES)
        : (normalized_duration >= double(MATRIX_GLIDE_MEDIUM_SAMPLES) &&
           step >= double(MATRIX_GLIDE_MEDIUM_STEP))
            ? 2.0lf * double(MATRIX_TRANSITION_SAMPLES) : double(MATRIX_TRANSITION_SAMPLES);
    double width = 2.0lf * half_width * scale;
    int quarters = int((after >> 9) & 3u) - int((before >> 9) & 3u);
    if (quarters > 2) quarters -= 4;
    if (quarters < -2) quarters += 4;
    if (quarters != 0) {
        const double midpoint = (0.5lf * double(previous + following) + double(first_bin)) * rate / 512.0lf;
        const double guard = 1400.0lf - (quarters > 0 ? midpoint : -midpoint);
        const double rotation = (abs(quarters) == 1 ? 1.5lf : 2.0lf) * rate / guard;
        width = half_width == double(MATRIX_TRANSITION_SAMPLES) ? rotation : max(rotation, width);
    }
    return width;
#else
    // Keep this GPU decision in IQ-sample units and feed its policy from the
    // shared C++ constants. Width also has to fit the keyed quarter-turn
    // phase adjustment without exceeding the audio guard band.
    const int previous = int(before & 511u);
    const int following = int(after & 511u);
    const int step = abs(following - previous);
    const int edge = max(abs(previous + first_bin), abs(following + first_bin));
    const double duration = source_tone_samples();
    uint radius = uint(MATRIX_TRANSITION_SAMPLES);
    if (duration >= double(MATRIX_GLIDE_LONG_SAMPLES) &&
        (step >= MATRIX_GLIDE_LARGE_STEP ||
         (step >= MATRIX_GLIDE_EDGE_STEP && edge >= MATRIX_GLIDE_EDGE_BIN)))
        radius = uint(MATRIX_MAX_TRANSITION_SAMPLES);
    else if (duration >= double(MATRIX_GLIDE_MEDIUM_SAMPLES) && step >= MATRIX_GLIDE_MEDIUM_STEP)
        radius = 2u * uint(MATRIX_TRANSITION_SAMPLES);

    int quarters = int((after >> 9) & 3u) - int((before >> 9) & 3u);
    if (quarters > 2) quarters -= 4;
    if (quarters < -2) quarters += 4;
    if (quarters != 0) {
        const double midpoint = (0.5lf * double(previous + following) + double(first_bin)) * 15.625lf;
        const double guard = 1400.0lf - (quarters > 0 ? midpoint : -midpoint);
        const double needed = abs(quarters) == 1 ? 6000.0lf : 8000.0lf;
        if (double(radius) * guard < needed)
            radius = double(2u * uint(MATRIX_TRANSITION_SAMPLES)) * guard >= needed
                ? 2u * uint(MATRIX_TRANSITION_SAMPLES) : uint(MATRIX_MAX_TRANSITION_SAMPLES);
    }
    return 2.0lf * double(radius);
#endif
}

bool smooth_interior(uint slot, double within_tone) {
    const double left = double(interpolation_left);
    const double right = double(interpolation_taps - interpolation_left - 1);
    const double edge = double(MATRIX_EDGE_SAMPLES);
    // Avoid fetching both neighbours and computing their exact widths for
    // samples in the flat interior. Rolling joins use a source-wide bound.
    const double remaining = source_tone_samples() - within_tone;
#ifdef MATRIX_ROLLING_GLIDES
    if (within_tone >= left + p.transition_limit && remaining > right + p.transition_limit) return true;
#else
    if (within_tone >= left + edge && remaining > right + edge) return true;
#endif
    const uint tone = constants[tone_start + slot];
    const uint previous = slot > 0u ? constants[tone_start + slot - 1u] : muted_tone;
    const uint next = slot + 1u < source_tone_count() ? constants[tone_start + slot + 1u] : muted_tone;
    const double left_transition = previous == muted_tone ? 0.0lf : 0.5lf * transition_width(previous, tone);
    const double right_transition = next == muted_tone ? 0.0lf : 0.5lf * transition_width(tone, next);
    if (within_tone < left + left_transition || remaining <= right + right_transition) return false;
    if (within_tone < left + edge && previous == muted_tone) return false;
    if (remaining <= right + edge && next == muted_tone) return false;
    return true;
}

double transition_phase(uint before, uint after, bool following, double distance, double width) {
    const double u = 0.5lf - distance / width;
    if (u <= 0.0lf) return 0.0lf;
    const double area = u*u*u*u * (2.5lf + u * (u - 3.0lf));
    const double turn = u*u*u * (10.0lf + u * (6.0lf*u - 15.0lf));
    const double delta = double(int(after & 511u) - int(before & 511u));
    int quarters = int((after >> 9) & 3u) - int((before >> 9) & 3u);
    if (quarters > 2) quarters -= 4;
    if (quarters < -2) quarters += 4;
    const double phase_turn = (following ? -0.25lf : 0.25lf) * double(quarters) * turn;
    return tau * (delta * 15.625lf * width / 8000.0lf * area + phase_turn);
}
#endif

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
    return constants[tone_start + tone_index(index, within_tone)];
}

bool interior_tone(double center, out uint tone) {
    if (center >= matrix_source_extent) return false;
    double within_tone;
    uint index = tone_index(center, within_tone);
    if (within_tone < double(interpolation_left) ||
        p.wide_tone_samples - within_tone <= double(interpolation_taps - interpolation_left - 1)) return false;
    tone = constants[tone_start + index];
#ifdef MATRIX_SMOOTH_TONES
    if (!smooth_interior(index, within_tone)) return false;
#endif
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
uint tone_at(uint index) { return constants[tone_start + index / p.tone_samples]; }

uint tone_index(uint index, out double within_tone) {
    within_tone = double(index % p.tone_samples);
    return index / p.tone_samples;
}

bool interior_tone(uint center, out uint tone) {
    uint within_tone = center % p.tone_samples;
    if (center >= matrix_source_extent || within_tone < uint(interpolation_left) ||
        p.tone_samples - within_tone <= uint(interpolation_taps - interpolation_left - 1)) return false;
    tone = tone_at(center);
#ifdef MATRIX_SMOOTH_TONES
    if (!smooth_interior(center / p.tone_samples, double(within_tone))) return false;
#endif
    return true;
}

uint phase_index_at(uint index) { return index; }
#endif

vec2 oscillator(uint tone, MatrixSourceIndex index) {
    uint position = tone & 511u;
    uint quarter_phase = tone >> 9;
    uint phase_index = (uint(first_bin + int(position)) * phase_index_at(index) + quarter_phase * 128u) & 511u;
    return source_table_at(2 * phase_index);
}

vec2 integer_sample(double coordinate) {
    if (coordinate < 0.0lf || coordinate >= double(matrix_source_extent)) return vec2(0.0);
    MatrixSourceIndex index = integer_index(coordinate);
#ifdef MATRIX_SMOOTH_TONES
    double within_tone;
    uint slot = tone_index(index, within_tone);
    uint tone = constants[tone_start + slot];
    if ((tone & outage_flag) != 0u) return vec2(0.0);
    double remaining = source_tone_samples() - within_tone;
#ifdef MATRIX_ROLLING_GLIDES
    if (within_tone >= p.transition_limit && remaining > p.transition_limit)
        return oscillator(tone, index);
#else
    if (within_tone >= double(MATRIX_EDGE_SAMPLES) && remaining > double(MATRIX_EDGE_SAMPLES))
        return oscillator(tone, index);
#endif
    uint previous = slot > 0u ? constants[tone_start + slot - 1u] : muted_tone;
    uint next = slot + 1u < source_tone_count() ? constants[tone_start + slot + 1u] : muted_tone;
    double correction = 0.0lf;
    if (previous != muted_tone) {
        const double width = transition_width(previous, tone);
        if (within_tone < 0.5lf * width)
            correction += transition_phase(previous, tone, true, within_tone, width);
    }
    if (next != muted_tone) {
        const double width = transition_width(tone, next);
        if (remaining <= 0.5lf * width)
            correction += transition_phase(tone, next, false, remaining, width);
    }
    double gain = 1.0lf;
#ifndef MATRIX_ROLLING_GLIDES
    if (previous == muted_tone && within_tone < double(MATRIX_EDGE_SAMPLES))
        gain = 0.5lf - 0.5lf * cos(float(0.5lf*tau*within_tone/double(MATRIX_EDGE_SAMPLES - 1)));
    if (next == muted_tone && remaining <= double(MATRIX_EDGE_SAMPLES))
        gain *= 0.5lf - 0.5lf * cos(float(0.5lf*tau*(remaining - 1.0lf)/double(MATRIX_EDGE_SAMPLES - 1)));
#endif
    vec2 result = oscillator(tone, index);
    if (correction != 0.0lf) result = multiply(result, cis(correction));
    return float(gain) * result;
#elif defined(MATRIX_SOURCE_OUTAGES)
    uint tone = tone_at(index);
    if ((tone & outage_flag) != 0u) return vec2(0.0);
    return oscillator(tone, index);
#else
    return oscillator(tone_at(index), index);
#endif
}

vec2 data_sample(double coordinate) {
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
        if ((tone & outage_flag) != 0u) return vec2(0.0);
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

#ifdef MATRIX_SOURCE_CARRIER
double carrier_double(uint slot) {
    return packDouble2x32(uvec2(carrier[slot], carrier[slot+1]));
}
float carrier_float(uint slot) { return uintBitsToFloat(carrier[slot]); }
float carrier_ramp(double seconds, double length) {
    if (seconds <= 0.0lf) return 0.0;
    if (seconds >= length) return 1.0;
    return float(0.5lf - 0.5lf*cos(float(3.14159265358979323846lf*seconds/length)));
}
float carrier_smooth(double x) {
    double t=clamp(x,0.0lf,1.0lf);
    // Preserve the shaped transition near its endpoints. Evaluating the
    // seventh-degree polynomial in float magnifies cancellation beside
    // milliwatt DATA and a many-watt Auxiliary.
    return float(t*t*t*t*(35.0lf+t*(-84.0lf+t*(70.0lf-20.0lf*t))));
}
vec2 carrier_point(uint slot) {
    return uintBitsToFloat(uvec2(carrier[slot],carrier[slot+1]));
}
vec2 carrier_oscillator(double frequency, double time) {
    // Reduce in cycles before multiplying by tau, matching the native
    // source even after billions of source samples.
    precise double cycles=frequency*time;
    precise double reduced=cycles-floor(cycles+0.5lf);
    return cis(tau*reduced);
}
vec2 carrier_sample(double coordinate) {
    // The DATA and beacon use the same transmitter sample clock. Each
    // propagation ray evaluates this source at its own emission coordinate.
    double local=coordinate-carrier_double(0u);
    const double rate=carrier_double(2u);
    precise double quotient=local/rate;
    // Some devices lower division through a reciprocal. Recover its
    // residual before the many-hour source clock enters carrier phase.
    precise double correction=fma(-quotient,rate,local)/rate;
    precise double time=quotient+correction;
    double duration=carrier_double(4u);
    if (time<0.0lf || time>=duration) return vec2(0.0);
    float gain=carrier_ramp(min(time,duration-time),.004lf);
    uint record_count=carrier[15u];
    uint quiet_count=carrier[18u];
    uint quiet_start=20u+record_count*20u;
    // Quiet intervals are sorted. Find the following interval once, then
    // apply the same independent 4 ms edge tapers as the CPU source.
    uint left=0u,right=quiet_count;
    while(left<right) {
        uint mid=(left+right)/2u;
        if(carrier_double(quiet_start+4u*mid)<=coordinate) left=mid+1u;
        else right=mid;
    }
    if(left>0u) {
        double after=carrier_double(quiet_start+4u*(left-1u)+2u);
        if(coordinate<after) return vec2(0.0);
        gain*=carrier_ramp((coordinate-after)/carrier_double(2u),.004lf);
    }
    if(left<quiet_count)
        gain*=carrier_ramp((carrier_double(quiet_start+4u*left)-coordinate)/carrier_double(2u),.004lf);
    if(gain==0.0) return vec2(0.0);
    vec2 result=carrier_float(12u)*carrier_oscillator(carrier_double(6u),time)+
                carrier_float(13u)*carrier_oscillator(carrier_double(8u),time);
    double record=floor(time/.4lf);
    double staged=record-carrier_double(16u);
    if(staged<0.0lf || staged>=double(record_count)) {
        atomicOr(status,8u);
        return vec2(0.0);
    }
    uint first=20u+20u*uint(staged);
    double elapsed=time-record*.4lf;
    double t=clamp(min(elapsed,.4lf-elapsed)/.008lf,0.0lf,1.0lf);
    float envelope=float(t*t*t*(10.0lf+t*(-15.0lf+6.0lf*t)));
    float reversal=elapsed<.160lf ? 1.0-carrier_smooth((elapsed-.152lf)/.008lf) :
        -carrier_smooth((elapsed-.160lf)/.008lf);
    vec2 modulation=vec2(reversal,0.0);
    if(elapsed>=.212lf) {
        double position=(elapsed-.212lf)/.020lf;
        uint symbol=uint(floor(position));
        vec2 previous=symbol==0u ? vec2(1.0,0.0) : carrier_point(first+2u+2u*min(symbol-1u,8u));
        vec2 current=carrier_point(first+2u+2u*min(symbol,8u));
        modulation=reversal*mix(previous,current,carrier_smooth(position-double(symbol)));
    }
    result+=carrier_float(14u)*carrier_float(first)*envelope*
        multiply(carrier_oscillator(carrier_double(10u),time),modulation);
    return gain*result;
}
#endif

vec2 source_sample(double coordinate) {
    vec2 value=data_sample(coordinate);
#ifdef MATRIX_SOURCE_CARRIER
    value+=carrier_sample(coordinate);
#endif
#ifdef MATRIX_SOURCE_RESTART_PHASE
    if (coordinate < 0.0lf || coordinate >= double(matrix_source_extent) + 24.0lf) return vec2(0.0);
    const double samples_per_cell = double(source_cell_samples);
    precise double relative = coordinate - p.source_phase_first;
    double cell = floor(relative / samples_per_cell);
    if (cell < 0.0lf || cell >= double(p.source_phase_count)) {
        atomicOr(status, 4u);
        return vec2(0.0);
    }
    uint first = (p.phase_enabled != 0 ? p.count : 0u) + 3u * uint(cell);
    precise double local = relative - cell * samples_per_cell;
    precise double angle = phase[first] + local * (phase[first + 1] + local * phase[first + 2]);
    value=multiply(value,cis(angle));
#endif
    return value;
}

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
