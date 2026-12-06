#include "line_code.hpp"
#include "burst_erasure.hpp"
#include <algorithm>
#include <bit>
#include <cmath>

namespace datapump::fast::detail {
namespace {

struct Layout {
    unsigned width;
    std::size_t block,labels,data_bits;

    explicit Layout(const Profile& p):width(modulation_bits_per_symbol(p)),
        block(line_label_block_length(p)),labels(physical_interval_bits/width),
        data_bits((labels/block*(block-2)+std::max<std::size_t>(labels%block,2)-2)*width) {
        if(resolved_line_code(p)!=LineCode::arbitrary)
            throw Error("Fast requires Arbitrary line coding");
    }
};

// Gray label sign bits reflect the QAM point without altering the magnitude
// labels. FSK uses its full tone label. Reset the differential comparison every
// pair so loss in one observation affects at most one neighboring label.
bool differential_bit(const Profile& p,unsigned width,unsigned bit) {
    return p.modulation==ModulationFamily::fsk||bit==0||bit==width/2;
}
bool invert_bit(const Profile& p,unsigned width,unsigned bit) {
    return bit==0||(p.modulation==ModulationFamily::qam&&bit==width/2);
}
float xor_metric(float a,float b) {
    const auto magnitude=std::min(std::abs(a),std::abs(b));
    return (a>0)!=(b>0)?magnitude:-magnitude;
}

void write_labels(const Profile& p,const Layout& l,std::span<const std::uint8_t> input,
                  std::span<std::uint8_t> wire) {
    std::size_t offset=0;
    const bool differential=use_differential_encoding(p);
    for(std::size_t first=0;first<l.labels;first+=l.block) {
        const auto count=std::min(l.block,l.labels-first);
        if(count<3)break;
        const auto anchor=input.subspan(offset,l.width);
        for(unsigned bit=0;bit<l.width;++bit) {
            wire[first*l.width+bit]=anchor[bit];
            wire[(first+1)*l.width+bit]=anchor[bit];
            wire[(first+2)*l.width+bit]=anchor[bit]^invert_bit(p,l.width,bit);
        }
        offset+=l.width;
        for(std::size_t slot=3;slot<count;++slot) {
            for(unsigned bit=0;bit<l.width;++bit) {
                const auto position=(first+slot)*l.width+bit;
                wire[position]=input[offset++];
                if(differential&&slot%2==0&&differential_bit(p,l.width,bit))
                    wire[position]^=wire[position-l.width];
            }
        }
    }
}

void read_labels(const Profile& p,const Layout& l,std::span<const float> wire,std::span<float> output) {
    std::size_t offset=0;
    const bool differential=use_differential_encoding(p);
    for(std::size_t first=0;first<l.labels;first+=l.block) {
        const auto count=std::min(l.block,l.labels-first);
        if(count<3)break;
        for(unsigned bit=0;bit<l.width;++bit) {
            const auto position=first*l.width+bit;
            const auto reflected=wire[position+2*l.width];
            const auto combined=(static_cast<double>(wire[position])+wire[position+l.width]+
                (invert_bit(p,l.width,bit)?-reflected:reflected))/2;
            output[offset++]=static_cast<float>(std::clamp(combined,-50.,50.));
        }
        for(std::size_t slot=3;slot<count;++slot) {
            for(unsigned bit=0;bit<l.width;++bit) {
                const auto position=(first+slot)*l.width+bit;
                const auto metric=wire[position];
                output[offset++]=differential&&slot%2==0&&differential_bit(p,l.width,bit)?
                    xor_metric(metric,wire[position-l.width]):metric;
            }
        }
    }
}

}

LineCode resolved_line_code(const Profile& p) noexcept {
    return p.line_code==LineCode::automatic?LineCode::arbitrary:p.line_code;
}
bool use_differential_encoding(const Profile& p) noexcept {
    return p.differential_encoding!=DifferentialEncoding::disabled;
}
std::size_t line_label_block_length(const Profile& p) noexcept {
    // Dense wire already has an independent timing observation in every
    // interval. Keep one Arbitrary anchor and the same pairwise
    // differential resets within each fixed DATA interval.
    if(uses_long_cable_burst(p)&&p.extended_line_blocks&&!p.acoustic_ofdm&&p.constellation>=4096)
        return physical_interval_bits/(std::bit_width(p.constellation)-1);
    // These waveforms supply independent timing observations. The longer
    // line blocks fit 1944 coded bits in one 2048-bit interval while
    // differential comparisons still reset after each pair of labels.
    if(p.extended_line_blocks||uses_fast_acoustic_opening(p)||p.modulation==ModulationFamily::fsk||
       (source_bootstrap_framing(p)&&p.pilot_spacing_symbols<=32))return 48;
    return 16;
}
std::size_t line_input_bits(const Profile& p) {
    return Layout(p).data_bits;
}
void encode_line_interval(const Profile& p,std::span<const std::uint8_t> data,std::span<std::uint8_t> wire) {
    const Layout layout(p);
    if(wire.size()!=physical_interval_bits||data.size()!=layout.data_bits)
        throw Error("Invalid Fast line-code interval geometry");
    std::fill(wire.begin(),wire.end(),0);
    write_labels(p,layout,data,wire);
}
void decode_line_interval(const Profile& p,std::span<const float> wire,std::span<float> data) {
    const Layout layout(p);
    if(wire.size()!=physical_interval_bits||data.size()!=layout.data_bits)
        throw Error("Invalid Fast line-code interval geometry");
    read_labels(p,layout,wire,data);
}

}
