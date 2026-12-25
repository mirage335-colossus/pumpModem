#pragma once

#include <string_view>

namespace datapump::matrix::detail {

// One workgroup owns a complete (start, address, clock, frequency window).
// The occurrence list is stable within each symbol, even when the keyed
// shuffle puts several visits to one symbol in a 32-tone chunk.
inline constexpr std::string_view score_mfsk_shader = R"glsl(#version 450
layout(local_size_x = 128) in;
layout(std430, binding = 0) readonly buffer History { float rows[]; };
layout(std430, binding = 1) readonly buffer Codebook { uint maps[]; };
layout(std430, binding = 2) readonly buffer Hypotheses { uint indices[]; };
struct Peak { float score; uint word; float variance; };
layout(std430, binding = 3) writeonly buffer Peaks { Peak peaks[]; };
layout(push_constant) uniform Shape {
    uint tones, positions, capacity, windows, rows_count;
} shape;

shared float sums[32 * 64];
shared float maxima[128];
shared uint winners[128];
shared float variances[128];
uint power_index(uint table, uint shift, uint tone, uint window) {
    uint row = indices[table + tone] + shift;
    if (row >= shape.rows_count) row -= shape.rows_count;
    return row * (shape.capacity + 2u) * shape.windows + window;
}
uint byte_at(uint base, uint i) {
    return (maps[base + (i >> 2u)] >> ((i & 3u) * 8u)) & 255u;
}
void main() {
    uint lane = gl_LocalInvocationID.x;
    uint window = gl_WorkGroupID.x;
    uint trial = gl_WorkGroupID.y;
    uint view = trial * 3u;
    uint labels = indices[view];
    uint table = indices[view + 1u];
    uint shift = indices[view + 2u];
    uint visits = labels + 32u * 256u;
    uint positions = visits + shape.tones;
    float variance = 0.0;
    for (uint tone = lane; tone < shape.tones; tone += 128u) {
        uint base = power_index(table, shift, tone, window);
        variance += rows[base + (shape.capacity + 1u) * shape.windows];
    }
    variances[lane] = variance;
    for (uint i = lane; i < 32u * shape.positions; i += 128u) {
        uint symbol = i / shape.positions;
        uint pos = i % shape.positions;
        precise float sum = 0.0;
        for (uint j = symbol; j < shape.tones; j += 32u) {
            uint tone = maps[visits + j];
            uint base = power_index(table, shift, tone, window);
            uint source = byte_at(positions, tone * shape.positions + pos);
            sum += rows[base + source * shape.windows] - rows[base + shape.capacity * shape.windows];
        }
        sums[i] = sum;
    }
    barrier();

    precise float best = 0.0;
    uint winner = lane;
    for (uint word = lane; word < 1024u; word += 128u) {
        precise float score = 0.0;
        for (uint s = 0u; s < 32u; ++s)
            score += sums[s * shape.positions + byte_at(labels, s * 1024u + word)];
        if (word == lane || score > best) {
            best = score;
            winner = word;
        }
    }
    maxima[lane] = best;
    winners[lane] = winner;
    barrier();
    for (uint stride = 64u; stride > 0u; stride >>= 1u) {
        if (lane < stride) {
            uint other = lane + stride;
            variances[lane] += variances[other];
            if (maxima[other] > maxima[lane] ||
                (maxima[other] == maxima[lane] && winners[other] < winners[lane])) {
                maxima[lane] = maxima[other];
                winners[lane] = winners[other];
            }
        }
        barrier();
    }
    if (lane == 0u) peaks[trial * shape.windows + window] = Peak(maxima[0], winners[0], variances[0]);
}
)glsl";

} // namespace datapump::matrix::detail
