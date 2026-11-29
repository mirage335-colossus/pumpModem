#include "ssb_local_fir.hpp"
#include "ssb_acquisition_workers.hpp"
#include "ssb_display_points.hpp"
#include "ssb_inverse.hpp"
#include "ssb_soft_calibration.hpp"
#include "datapump/execution.hpp"
#include "datapump/fast/modem.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <numbers>
#include <numeric>
#include <stdexcept>
#include <utility>


namespace datapump::fast::detail {

std::complex<double> ssb_affine_path(const SsbPulseKernelSample& pulse, std::complex<double> gain,
                                    std::complex<double> slope) noexcept {
    return gain * pulse.value - slope * pulse.tap_moment;
}

std::optional<SsbCenterRange> ssb_disjoint_fit_centers(SsbCenterRange fit,
    std::span<const SsbCenterRange> scored, std::size_t stride, std::size_t fir_radius) {
    if (!stride || fir_radius > std::numeric_limits<std::uint64_t>::max() / 2 ||
        fit.past_last <= fit.first || (fit.past_last - fit.first) % stride) return {};
    // The past-last tick is one stride beyond the last actual center.
    // A pad rounded down to a whole stride therefore leaves a strict
    // distance greater than two radii between the actual edge centers.
    const auto pad = (2 * std::uint64_t(fir_radius) / stride) * stride;
    for (const auto score : scored) {
        if (score.past_last <= score.first || (score.past_last - score.first) % stride ||
            score.first % stride != fit.first % stride) return {};
        if (fit.past_last <= score.first) {
            if (score.first < pad) return {};
            fit.past_last = std::min(fit.past_last, score.first - pad);
        } else if (score.past_last <= fit.first) {
            if (score.past_last > std::numeric_limits<std::uint64_t>::max() - pad) return {};
            fit.first = std::max(fit.first, score.past_last + pad);
        } else return {};
        if (fit.past_last <= fit.first) return {};
    }
    return fit;
}

namespace {
using C = std::complex<double>;
constexpr std::size_t max_taps = ssb_local_fir_maximum_taps;
constexpr std::size_t max_local_label_bits = 16;
constexpr std::size_t max_window_centers = 2048;
constexpr std::size_t max_interval_centers = 32768;
constexpr double maximum_clock = ssb_maximum_tracking_clock_ratio;
constexpr double exact_tick_limit = double(std::uint64_t{1} << 52);
constexpr double innovation_variance = .25;
constexpr double pilot_margin = 4.;
constexpr double inverse_margin = 6.;
constexpr std::size_t clock_context_count = 4;
constexpr std::size_t clock_fit_words = 5;
constexpr std::size_t clock_tail_words = 8;
constexpr double clock_trial_limit = ssb_local_clock_coarse_ppm.back() * 1e-6;
using Gains = std::array<C, max_taps>;

bool finite(C value) { return std::isfinite(value.real()) && std::isfinite(value.imag()); }

double power(std::span<const C> values) {
    double sum = 0.;
    for (auto value : values) sum += std::norm(value);
    return sum;
}

C inner(std::span<const C> first, std::span<const C> second) {
    C sum{};
    for (std::size_t i = 0; i < first.size(); ++i) sum += std::conj(first[i]) * second[i];
    return sum;
}

std::optional<std::vector<C>> center_public_samples(SsbAcquisitionView view,std::uint64_t reference,
    double frequency,double input_rate,std::stop_token stop) {
    if(!std::isfinite(frequency)||!std::isfinite(input_rate)||input_rate<=0.||
       view.samples.size()>max_interval_centers)return {};
    std::vector<C> result(view.samples.size());
    const auto first=view.first_center_input_tick>=reference?
        double(view.first_center_input_tick-reference):-double(reference-view.first_center_input_tick);
    for(std::size_t row=0;row<result.size();++row) {
        if(row%256==0) {execution::checkpoint();if(stop.stop_requested())return {};}
        const auto tick=first+double(row)*view.stride;
        result[row]=view.samples[row]*std::polar(1.,-2.*std::numbers::pi*
            std::remainder(frequency*tick/input_rate,1.));
    }
    return result;
}

// Column-pivoted modified Gram-Schmidt with two reorthogonalizations. This
// is a numerical subspace calculation; no received samples select its basis.
struct QuietSpan {
    std::size_t first=0,past_last=0;
    bool operator==(const QuietSpan&) const = default;
};
struct QuietSpace {
    std::size_t rows=0;
    std::vector<std::vector<C>> columns;
    std::vector<QuietSpan> spans;
    std::size_t workspace=0;

    std::vector<C> eliminate(std::span<const C> input) const {
        std::vector<C> result(input.begin(),input.end());
        for(std::size_t i=0;i<columns.size();++i) {
            const auto range=spans[i];
            const auto count=range.past_last-range.first;
            const auto dot=inner(std::span(columns[i]).subspan(range.first,count),input.subspan(range.first,count));
            for(auto r=range.first;r<range.past_last;++r)result[r]-=dot*columns[i][r];
        }
        return result;
    }
};

// The false specialization is instantiated only by the paired appraisal.
// Connected initial support components, rather than individual column spans,
// remain valid after Gram--Schmidt fill-in. Global pivot/basis order is intact.
template<bool component_spans=true>
std::optional<QuietSpace> quiet_space(std::vector<C> matrix,std::size_t rows,std::size_t count,
    std::stop_token stop,SsbWorkPool* workers=nullptr) {
    if(!rows||matrix.size()!=rows*count)return {};
    QuietSpace result;result.rows=rows;
    const auto maximum_rank=std::min(rows,count);
    result.columns.reserve(maximum_rank);result.spans.reserve(maximum_rank);
    std::vector<QuietSpan> ranges(count,QuietSpan{0,rows});
    std::vector<std::size_t> order;
    if constexpr(component_spans)order.reserve(count);
    for(std::size_t i=0;i<count;++i) {
        if(stop.stop_requested())return {};
        QuietSpan nonzero{rows,0};
        for(std::size_t r=0;r<rows;++r) {
            const auto value=matrix[i*rows+r];
            if(!finite(value))return {};
            if(value!=C{}) {nonzero.first=std::min(nonzero.first,r);nonzero.past_last=r+1;}
        }
        if constexpr(component_spans) {
            ranges[i]=nonzero;
            if(nonzero.past_last)order.push_back(i);
        }
    }
    if constexpr(component_spans) {
        std::sort(order.begin(),order.end(),[&](auto a,auto b) {
            if(ranges[a].first!=ranges[b].first)return ranges[a].first<ranges[b].first;
            if(ranges[a].past_last!=ranges[b].past_last)return ranges[a].past_last<ranges[b].past_last;
            return a<b;
        });
        for(std::size_t begin=0;begin<order.size();) {
            auto range=ranges[order[begin]];
            auto end=begin+1;
            while(end<order.size()&&ranges[order[end]].first<range.past_last) {
                range.past_last=std::max(range.past_last,ranges[order[end]].past_last);++end;
            }
            for(auto i=begin;i<end;++i)ranges[order[i]]=range;
            begin=end;
        }
    }
    const auto norm=[&](std::span<const C> column,QuietSpan range) {
        return range.past_last>range.first?power(column.subspan(range.first,range.past_last-range.first)):0.;
    };
    std::vector<double> norms(count);
    for(std::size_t i=0;i<count;++i)norms[i]=norm(std::span(matrix).subspan(i*rows,rows),ranges[i]);
    const auto scale=count?*std::ranges::max_element(norms):0.;
    constexpr auto relative_rank=1e-10;
    const auto floor=scale*relative_rank*relative_rank;
    for(std::size_t step=0;step<count&&result.columns.size()<rows;++step) {
        if(stop.stop_requested())return {};
        const auto pivot=static_cast<std::size_t>(std::ranges::max_element(norms)-norms.begin());
        if(!(norms[pivot]>floor))break;
        const auto range=ranges[pivot];
        auto selected=std::span(matrix).subspan(pivot*rows,rows);
        for(unsigned pass=0;pass<2;++pass)for(std::size_t i=0;i<result.columns.size();++i) {
            if constexpr(component_spans)if(result.spans[i]!=range)continue;
            const auto& basis=result.columns[i];
            const auto dot=inner(std::span(basis).subspan(range.first,range.past_last-range.first),
                selected.subspan(range.first,range.past_last-range.first));
            for(auto r=range.first;r<range.past_last;++r)selected[r]-=dot*basis[r];
        }
        const auto selected_norm=norm(selected,range);
        norms[pivot]=0.;
        if(!(selected_norm>floor))continue;
        const auto inverse=1./std::sqrt(selected_norm);
        result.columns.emplace_back(selected.begin(),selected.end());result.spans.push_back(range);
        for(auto& value:result.columns.back())value*=inverse;
        const auto& basis=result.columns.back();
        const auto update=[&](std::size_t i) {if(norms[i]>0.) {
            if constexpr(component_spans)if(ranges[i]!=range)return;
            auto column=std::span(matrix).subspan(i*rows,rows);
            const auto dot=inner(std::span(basis).subspan(range.first,range.past_last-range.first),
                column.subspan(range.first,range.past_last-range.first));
            for(auto r=range.first;r<range.past_last;++r)column[r]-=dot*basis[r];
            norms[i]=norm(column,range);
        }};
        const auto active=std::ranges::count_if(norms,[](double value){return value>0.;});
        if(workers&&static_cast<std::size_t>(active)*rows>=(1U<<17)) {
            // Each column keeps exactly the serial reduction/update order.
            // The pool barrier completes before the next pivot is selected.
            const auto grain=std::max<std::size_t>(1,((1U<<15)+rows-1)/rows);
            if(!workers->for_each((count+grain-1)/grain,[&](std::size_t chunk) {
                const auto end=std::min(count,(chunk+1)*grain);
                for(auto i=chunk*grain;i<end;++i)update(i);
            },stop))return {};
        } else for(std::size_t i=0;i<count;++i)update(i);
        execution::checkpoint();
    }
    result.workspace=matrix.capacity()*sizeof(C)+norms.capacity()*sizeof(double)+
        ranges.capacity()*sizeof(QuietSpan)+order.capacity()*sizeof(std::size_t)+
        result.spans.capacity()*sizeof(QuietSpan)+result.columns.capacity()*sizeof(std::vector<C>);
    for(const auto& basis:result.columns)result.workspace+=basis.capacity()*sizeof(C);
    return result;
}

double quiet_minimum_eigenvalue(std::vector<C> matrix,std::size_t count) {
    if(!count)return 0.;
    for(unsigned sweep=0;sweep<32;++sweep) {
        double largest=0.;
        for(std::size_t p=0;p<count;++p)for(std::size_t q=p+1;q<count;++q) {
            const auto off=matrix[p*count+q];
            const auto magnitude=std::abs(off);
            largest=std::max(largest,magnitude);
            if(magnitude<1e-13)continue;
            const auto a=matrix[p*count+p].real(),b=matrix[q*count+q].real();
            const auto tau=(b-a)/(2.*magnitude);
            const auto t=std::copysign(1.,tau)/(std::abs(tau)+std::sqrt(1.+tau*tau));
            const auto c=1./std::sqrt(1.+t*t),s=t*c;
            const auto phase=off/magnitude;
            for(std::size_t k=0;k<count;++k)if(k!=p&&k!=q) {
                const auto left=matrix[k*count+p],right=matrix[k*count+q];
                matrix[k*count+p]=c*left-std::conj(phase)*s*right;
                matrix[k*count+q]=phase*s*left+c*right;
                matrix[p*count+k]=std::conj(matrix[k*count+p]);
                matrix[q*count+k]=std::conj(matrix[k*count+q]);
            }
            matrix[p*count+p]=a-t*magnitude;
            matrix[q*count+q]=b+t*magnitude;
            matrix[p*count+q]=matrix[q*count+p]=0.;
        }
        if(largest<1e-12)break;
    }
    double result=1.;
    for(std::size_t i=0;i<count;++i)result=std::min(result,matrix[i*count+i].real());
    return std::max(0.,result);
}

struct Grid {
    double first_delay = 0.;
    std::size_t taps = 0;
    double clock = 0.;
    double offset = 0.;
    double observation_delay = 0.;
    std::shared_ptr<const SsbPulseCache> pulse;
};

struct Knot {
    double tick = 0.;
    Gains gains{};
};

struct State {
    Grid grid;
    Knot knot;
};

struct Bridge {
    Knot left, right;
    Gains slopes{};
    std::size_t active_count=0,singleton=0;

    Bridge(Knot first, Knot last) : left(first), right(last) {
        const auto elapsed = right.tick - left.tick;
        if (!std::isfinite(elapsed) || elapsed <= 0.)
            throw std::invalid_argument("Fast SSB FIR gain states must advance in input time");
        for (std::size_t i = 0; i < max_taps; ++i) {
            slopes[i] = (right.gains[i] - left.gains[i]) / elapsed;
            if(left.gains[i]!=C{}||slopes[i]!=C{}) {++active_count;singleton=i;}
        }
    }

    std::optional<std::size_t> static_tap() const noexcept {
        return active_count==1&&slopes[singleton]==C{}?std::optional(singleton):std::nullopt;
    }

    Gains at(double tick) const {
        Gains result;
        for (std::size_t i = 0; i < max_taps; ++i)
            result[i] = left.gains[i] + (tick - left.tick) * slopes[i];
        return result;
    }
};

struct Group {
    std::size_t first, pilot, end;
};

struct Frame {
    std::size_t ordinal, first, end;
    std::vector<Group> groups;
};

struct Geometry {
    std::uint64_t reference;
    std::size_t stride, fir_radius;
    double beta, radius, epoch;

    double relative(std::uint64_t center) const noexcept {
        return center >= reference ? double(center - reference) : -double(reference - center);
    }
    double tick(const Grid& grid, double symbol) const {
        return (epoch + grid.observation_delay + (symbol + radius) / beta - grid.offset) / (1. + grid.clock);
    }
    std::uint64_t center(const Grid& grid, double symbol) const {
        const auto x = tick(grid, symbol);
        if (!std::isfinite(x) || std::abs(x) >= exact_tick_limit)
            throw std::length_error("Fast SSB FIR exceeds exact input timing");
        const auto steps = static_cast<std::int64_t>(std::ceil(x / stride));
        const auto distance = std::uint64_t(steps < 0 ? -steps : steps) * stride;
        if (steps < 0) {
            if (distance > reference) throw std::length_error("Fast SSB FIR observation precedes capture");
            return reference - distance;
        }
        if (distance > std::numeric_limits<std::uint64_t>::max() - reference)
            throw std::length_error("Fast SSB FIR input timing overflow");
        return reference + distance;
    }
    double symbol(const Grid& grid, double tick) const noexcept {
        return ((1. + grid.clock) * tick + grid.offset - epoch - grid.first_delay) * beta - radius;
    }
    SsbCenterRange range(const Grid& grid, double first, double end) const {
        return {center(grid, first), center(grid, end)};
    }
};

std::optional<std::pair<double, std::size_t>> delay_grid(const Profile& profile,
    const SsbAcquisitionLock& lock, double declared_delay_ticks = 0.) {
    if (lock.atoms.empty() || lock.atoms.size() > DelayDopplerFit::maximum_atoms || !profile.sample_rate ||
        !std::isfinite(profile.symbol_rate) || profile.symbol_rate <= 0. ||
        !std::isfinite(lock.clock_ratio_error) || std::abs(lock.clock_ratio_error) > maximum_clock ||
        !std::isfinite(declared_delay_ticks) || declared_delay_ticks < 0.)
        return {};
    const auto strongest = std::ranges::max_element(lock.atoms, {}, [](const auto& atom) {
        return std::norm(atom.gain);
    });
    if (!finite(strongest->gain) || !(std::norm(strongest->gain) > 0.) ||
        !std::isfinite(strongest->delay_ticks)) return {};
    double minimum = strongest->delay_ticks, maximum = minimum;
    const auto limit = .025 * std::abs(strongest->gain);
    for (const auto& atom : lock.atoms) {
        if (!finite(atom.gain) || !std::isfinite(atom.delay_ticks) || !std::isfinite(atom.frequency_hz) ||
            std::abs(atom.delay_ticks) > .025 * profile.sample_rate)
            return {};
        if (std::abs(atom.gain) < limit) continue;
        minimum = std::min(minimum, atom.delay_ticks);
        maximum = std::max(maximum, atom.delay_ticks);
    }
    // A path that is faded during acquisition can later become dominant.
    // Preserve every origin compatible with the observed span and the local
    // differential-delay declaration. The strongest observed path may be the
    // late path, so the remaining uncertainty extends in both directions.
    // An observed span wider than the declaration is retained unchanged.
    const auto padding=std::max(0.,declared_delay_ticks-(maximum-minimum));
    minimum-=padding;
    maximum+=padding;
    const auto step = .5 * profile.sample_rate / profile.symbol_rate;
    const auto first = std::floor((minimum - strongest->delay_ticks) / step);
    const auto last = std::ceil((maximum - strongest->delay_ticks) / step);
    if (last - first + 1 > max_taps) return {};
    return {{strongest->delay_ticks + first * step, static_cast<std::size_t>(last - first + 1)}};
}

std::optional<std::span<const C>> observed(SsbAcquisitionView view, SsbCenterRange range, std::size_t stride) {
    if (view.stride != stride || range.first < view.first_center_input_tick || range.past_last <= range.first)
        return {};
    const auto first = range.first - view.first_center_input_tick;
    const auto last = range.past_last - view.first_center_input_tick;
    if (first % stride || last % stride || last / stride > view.samples.size()) return {};
    return view.samples.subspan(first / stride, (last - first) / stride);
}

// All taps in a row share a half-symbol lattice. A symbol at column k
// through tap a uses lattice ordinate 2*k+a.
struct Basis {
    std::span<const C> samples;
    std::size_t first_symbol, columns, taps, lattice;
    double first_tick, stride;
    std::vector<SsbPulseKernelValue> rows;

    SsbPulseKernelValue at(std::size_t row, std::size_t column, std::size_t tap) const noexcept {
        return rows[row * lattice + 2 * column + tap];
    }
    double tick(std::size_t row) const noexcept { return first_tick + stride * row; }
    std::size_t workspace() const noexcept { return rows.capacity() * sizeof(SsbPulseKernelValue); }
};

std::optional<Basis> make_basis(const Geometry& geometry, const Grid& grid, SsbAcquisitionView view,
    SsbCenterRange range, std::stop_token stop) {
    const auto samples = observed(view, range, geometry.stride);
    if (!samples) return {};
    if (samples->size() > max_window_centers)
        throw std::length_error("Fast SSB FIR observation window exceeds its native bound");
    const auto first_tick = geometry.relative(range.first);
    const auto first_center = geometry.symbol(grid, first_tick);
    const auto last_center = geometry.symbol(grid, first_tick + (samples->size() - 1) * geometry.stride);
    const auto support = grid.pulse->support_symbols();
    const auto first_symbol = std::max(0., std::ceil(first_center - .5 * (grid.taps - 1) - support));
    const auto last_symbol = std::floor(last_center + support) + 1.;
    if (last_symbol <= first_symbol || last_symbol > exact_tick_limit ||
        last_symbol - first_symbol > SsbChannelModel::maximum_row_symbols)
        throw std::length_error("Fast SSB FIR symbol aperture exceeds its native bound");
    const auto columns = static_cast<std::size_t>(last_symbol - first_symbol);
    Basis result{*samples, static_cast<std::size_t>(first_symbol), columns, grid.taps,
        2 * (columns - 1) + grid.taps, first_tick, double(geometry.stride), {}};
    result.rows.resize(samples->size() * result.lattice);
    for (std::size_t row = 0; row < samples->size(); ++row) {
        if (row % 16 == 0 && stop.stop_requested()) return {};
        const auto x = geometry.symbol(grid, result.tick(row)) - first_symbol;
        grid.pulse->half_lattice_values(x, std::span(result.rows).subspan(row * result.lattice, result.lattice));
    }
    return result;
}

struct Labels {
    std::vector<std::optional<C>> known;
    std::vector<int> unknown;
    int unknown_index(std::size_t column) const noexcept { return unknown[column]; }
    std::size_t count = 0;
};

template<class Known>
Labels make_labels(const Basis& basis, const Known& known) {
    Labels result;
    result.known.reserve(basis.columns);
    result.unknown.reserve(basis.columns);
    for (std::size_t i = 0; i < basis.columns; ++i) {
        auto value = known(basis.first_symbol + i);
        result.known.push_back(value);
        result.unknown.push_back(value ? -1 : static_cast<int>(result.count++));
    }
    return result;
}

bool accumulate_packed_gram(HermitianBand& factor, std::span<const C> columns,
    std::size_t rows, std::size_t count, std::stop_token stop, std::size_t& scratch_bytes,
    SsbWorkPool* workers=nullptr) {
    constexpr auto limit = SsbChannelModel::maximum_row_symbols;
    scratch_bytes = 0;
    if (count > limit || stop.stop_requested()) return false;
    if (!count) return columns.empty();
    if (columns.size() % count || columns.size() / count != rows) return false;

    const auto triangle = count * (count + 1) / 2;
    std::vector<double> packed(2 * triangle);
    auto* const real = packed.data();
    auto* const imag = real + triangle;
    if(workers&&rows*triangle>=(1U<<18)) {
        // A single immutable pack is shared by disjoint output-row blocks.
        // Every Gram element retains its ascending input-row accumulation.
        std::vector<double> input(2*columns.size());
        auto* const input_real=input.data();auto* const input_imag=input_real+columns.size();
        for(std::size_t i=0;i<columns.size();++i) {
            if(i%4096==0&&stop.stop_requested())return false;
            if(!finite(columns[i]))return false;
            input_real[i]=columns[i].real();input_imag[i]=columns[i].imag();
        }
        std::vector<std::array<std::size_t,2>> blocks;
        const auto target_blocks=std::min<std::size_t>(count,2ULL*workers->worker_budget());
        const auto target_entries=std::max<std::size_t>(256,(triangle+target_blocks-1)/target_blocks);
        for(std::size_t first=0;first<count;) {
            auto end=first+1;
            const auto before=first*(first+1)/2;
            while(end<count&&(end+1)*(end+2)/2-before<=target_entries)++end;
            blocks.push_back({first,end});first=end;
        }
        scratch_bytes=packed.capacity()*sizeof(double)+input.capacity()*sizeof(double)+
            blocks.capacity()*sizeof(blocks.front());
        if(!workers->for_each(blocks.size(),[&](std::size_t block) {
            const auto [first,end]=blocks[block];
            for(std::size_t row=0;row<rows;++row) {
                if(row%16==0&&stop.stop_requested())return;
                const auto base=row*count;
                for(auto i=first;i<end;++i) {
                    const auto ar=input_real[base+i],ai=input_imag[base+i];
                    if(ar==0.&&ai==0.)continue;
                    const auto offset=i*(i+1)/2;
                    for(std::size_t j=0;j<=i;++j) {
                        real[offset+j]+=ar*input_real[base+j]+ai*input_imag[base+j];
                        imag[offset+j]+=ar*input_imag[base+j]-ai*input_real[base+j];
                    }
                }
            }
        },stop))return false;
    } else {
        std::array<double, limit> input_real, input_imag;
        scratch_bytes = packed.capacity() * sizeof(double) + sizeof(input_real) + sizeof(input_imag);
        // Separate real and imaginary lanes allow vectorization across columns.
        // Each entry still accumulates the input rows in their original order.
        for (std::size_t row = 0; row < rows; ++row) {
            if (row % 16 == 0 && stop.stop_requested()) return false;
            const auto* input = columns.data() + row * count;
            for (std::size_t i = 0; i < count; ++i) {
                input_real[i] = input[i].real();
                input_imag[i] = input[i].imag();
                if (!finite(input[i])) return false;
            }
            for (std::size_t i = 0; i < count; ++i) {
                const auto ar = input_real[i], ai = input_imag[i];
                if (ar == 0. && ai == 0.) continue;
                const auto offset = i * (i + 1) / 2;
                for (std::size_t j = 0; j <= i; ++j) {
                    real[offset + j] += ar * input_real[j] + ai * input_imag[j];
                    imag[offset + j] += ar * input_imag[j] - ai * input_real[j];
                }
            }
        }
    }

    factor.reset(count, count - 1);
    for (std::size_t i = 0; i < count; ++i) {
        if (i % 16 == 0 && stop.stop_requested()) return false;
        auto lower = factor.lower_row(i);
        const auto offset = i * (i + 1) / 2;
        for (std::size_t j = 0; j <= i; ++j) {
            const C entry{real[offset + j], imag[offset + j]};
            if (!finite(entry)) return false;
            lower[j] = entry;
        }
    }
    return !stop.stop_requested();
}

struct Projection {
    HermitianBand factor;
    std::vector<C> columns;
    std::size_t rows = 0, count = 0;
    double ridge = 0.;
    std::size_t gram_scratch = 0;
    bool allow_dual = false, dual = false;
    std::size_t transpose_scratch = 0;
    SsbWorkPool* workers = nullptr;

    Projection(std::size_t row_count, std::size_t column_count, double regularizer,bool smaller_shape=false,
        SsbWorkPool* executor=nullptr)
        : columns(row_count * column_count), rows(row_count), count(column_count), ridge(regularizer),
          allow_dual(smaller_shape),workers(executor) {}

    bool prepare(std::stop_token stop) {
        if (!count) return !stop.stop_requested();
        dual=false;
        if(allow_dual&&rows&&rows<count&&ridge>0.) {
            // The augmented ridge residual has Gram
            // I-A(A* A+ridge I)^-1 A*=ridge(AA*+ridge I)^-1.
            // Factor its smaller row shape without dropping a source or path.
            std::vector<C> adjoint(columns.size());
            for(std::size_t row=0;row<rows;++row)for(std::size_t j=0;j<count;++j)
                adjoint[j*rows+row]=std::conj(columns[row*count+j]);
            transpose_scratch=adjoint.capacity()*sizeof(C);
            if(accumulate_packed_gram(factor,adjoint,count,rows,stop,gram_scratch,workers)&&
               factor.factor(ridge,stop)==HermitianBand::FactorResult::complete) {
                dual=true;return true;
            }
            if(stop.stop_requested())return false;
            // A failed smaller factor retains the original numerical route.
        }
        return accumulate_packed_gram(factor, columns, rows, count, stop, gram_scratch,workers) &&
            factor.factor(ridge, stop) == HermitianBand::FactorResult::complete;
    }

    std::optional<std::vector<C>> solve(std::span<const C> y, std::stop_token stop) const {
        std::vector<C> rhs(count);
        if (!count) return rhs;
        std::vector<C> row_solution;
        if(dual) {
            row_solution.assign(y.begin(),y.end());
            if(!factor.solve_in_place(row_solution,stop))return {};
            y=row_solution;
        }
        for (std::size_t row = 0; row < rows; ++row) {
            const auto* input = columns.data() + row * count;
            for (std::size_t j = 0; j < count; ++j) rhs[j] += std::conj(input[j]) * y[row];
        }
        if (!dual&&!factor.solve_in_place(rhs, stop)) return {};
        return rhs;
    }

    std::optional<std::vector<C>> eliminate(std::span<const C> y, std::stop_token stop) const {
        if(dual) {
            std::vector<C> result(y.begin(),y.end());
            // Forward/scaled LDL whitening preserves every norm and inner
            // product used by public-word scoring and channel fitting.
            if(!factor.whiten_in_place(result,ridge,stop))return {};
            return result;
        }
        const auto coefficients = solve(y, stop);
        if (!coefficients) return {};
        std::vector<C> result(y.begin(), y.end());
        result.reserve(rows + count);
        if (count) for (std::size_t row = 0; row < rows; ++row) {
            const auto* input = columns.data() + row * count;
            for (std::size_t j = 0; j < count; ++j) result[row] -= input[j] * (*coefficients)[j];
        }
        const auto weight = -std::sqrt(ridge);
        for (auto value : *coefficients) result.push_back(weight * value);
        return result;
    }

    std::size_t workspace() const noexcept {
        return factor.workspace_bytes() + columns.capacity() * sizeof(C) + gram_scratch + transpose_scratch;
    }
};

C coefficient(const Basis& basis, std::size_t row, std::size_t column, const Gains& gain, const Gains& slope,
    std::optional<std::size_t> static_tap) {
    if(static_tap&&*static_tap<basis.taps)
        return gain[*static_tap]*basis.at(row,column,*static_tap).value;
    C result{};
    for (std::size_t a=0;a<basis.taps;++a) {
        if (gain[a] == C{} && slope[a] == C{}) continue;
        const auto term = basis.at(row, column, a);
        result += ssb_affine_path({term.value, {}, term.moment, {}}, gain[a], slope[a]);
    }
    return result;
}

constexpr auto coefficient_row_workspace=SsbChannelModel::maximum_row_symbols*(sizeof(C)+2*sizeof(double));

bool coefficient_row(const Basis& basis,std::size_t row,const Gains& gain,const Gains& slope,
    std::optional<std::size_t> static_tap,std::span<C> output) {
    constexpr auto limit=SsbChannelModel::maximum_row_symbols;
    if(output.size()!=basis.columns||basis.columns>limit)return false;
    if(static_tap&&*static_tap<basis.taps) {
        for(std::size_t k=0;k<basis.columns;++k) {
            output[k]=coefficient(basis,row,k,gain,slope,static_tap);
            if(!finite(output[k]))return false;
        }
        return true;
    }
    std::array<double,limit> real{},imag{};
    // Independent source lanes vectorize; each source retains the original
    // ascending tap order and complex-product parenthesization.
    for(std::size_t a=0;a<basis.taps;++a) {
        if(!finite(gain[a])||!finite(slope[a]))return false;
        if(gain[a]==C{}&&slope[a]==C{})continue;
        const auto gr=gain[a].real(),gi=gain[a].imag(),sr=slope[a].real(),si=slope[a].imag();
        for(std::size_t k=0;k<basis.columns;++k) {
            const auto term=basis.at(row,k,a);
            real[k]+=(gr*term.value.real()-gi*term.value.imag())-(sr*term.moment.real()-si*term.moment.imag());
            imag[k]+=(gr*term.value.imag()+gi*term.value.real())-(sr*term.moment.imag()+si*term.moment.real());
        }
    }
    for(std::size_t k=0;k<basis.columns;++k) {
        output[k]={real[k],imag[k]};
        if(!finite(output[k]))return false;
    }
    return true;
}

struct FitResult {
    Knot knot;
    std::size_t workspace = 0;
};

// The same affine law is used at every underlying FIR tap in the word's
// aperture. Moving the right endpoint changes a coefficient by
// alpha(t)*K0 - K1/(right.tick-left.tick).
std::optional<FitResult> fit_word(const Basis& basis, const Labels& labels, Knot prior, double center,
    double ridge, std::stop_token stop,SsbWorkPool* workers=nullptr) {
    auto estimate = prior;
    estimate.tick = center;
    const auto elapsed = center - prior.tick;
    if (!(elapsed > 0.)) return {};
    const auto inverse_elapsed = 1. / elapsed;
    std::vector<C> y(basis.samples.begin(), basis.samples.end());
    std::array<std::vector<C>, max_taps> shapes;
    for (std::size_t a = 0; a < basis.taps; ++a) shapes[a].resize(y.size());
    for (std::size_t r = 0; r < y.size(); ++r) {
        if (r % 16 == 0 && stop.stop_requested()) return {};
        const auto alpha = (basis.tick(r) - prior.tick) * inverse_elapsed;
        for (std::size_t k = 0; k < basis.columns; ++k) if (const auto label = labels.known[k]) {
            for (std::size_t a = 0; a < basis.taps; ++a) {
                const auto term = basis.at(r, k, a);
                y[r] -= (*label * prior.gains[a]) * term.value;
                shapes[a][r] += *label * (alpha * term.value - inverse_elapsed * term.moment);
            }
        }
    }
    std::size_t workspace = 0;
    std::array<C,SsbChannelModel::maximum_row_symbols> row_coefficients;
    for (unsigned pass = 0; pass < 2; ++pass) {
        Projection projection(y.size(), labels.count, ridge,true,workers);
        const Bridge nuisance(prior, estimate);
        for (std::size_t r = 0; r < y.size(); ++r) {
            if (r % 16 == 0 && stop.stop_requested()) return {};
            const auto gain = nuisance.at(basis.tick(r));
            if(!coefficient_row(basis,r,gain,nuisance.slopes,nuisance.static_tap(),
                std::span(row_coefficients).first(basis.columns)))return {};
            for (std::size_t k = 0; k < basis.columns; ++k)
                if (const auto j = labels.unknown_index(k); j >= 0)
                    projection.columns[r * labels.count + j] = row_coefficients[k];
        }
        if (!projection.prepare(stop)) return {};
        const auto target = projection.eliminate(y, stop);
        if (!target) return {};
        std::array<std::vector<C>, max_taps> features;
        for (std::size_t a = 0; a < basis.taps; ++a) {
            auto projected = projection.eliminate(shapes[a], stop);
            if (!projected) return {};
            features[a] = std::move(*projected);
        }
        HermitianBand fit;
        fit.reset(basis.taps, basis.taps - 1);
        std::vector<C> correction(basis.taps);
        for (std::size_t a = 0; a < basis.taps; ++a) {
            auto lower = fit.lower_row(a);
            for (std::size_t b = 0; b <= a; ++b) lower[b] = inner(features[a], features[b]);
            correction[a] = inner(features[a], *target);
        }
        if (fit.factor(ridge / innovation_variance, stop) != HermitianBand::FactorResult::complete ||
            !fit.solve_in_place(correction, stop)) return {};
        for (std::size_t a = 0; a < basis.taps; ++a) {
            if (!finite(correction[a])) return {};
            estimate.gains[a] = prior.gains[a] + correction[a];
        }
        workspace = std::max(workspace, projection.workspace() + fit.workspace_bytes() +
            sizeof(C) * ((1 + basis.taps) * y.size() + (1 + basis.taps) * target->size())+coefficient_row_workspace);
    }
    return FitResult{estimate, workspace + basis.workspace()};
}

struct WordScore {
    SsbQuietUnitDiagnostics::Group measures;
    C cross{};
    double error = 0.;
    bool present = false;
};

template<class Public>
std::optional<WordScore> score_word(const Basis& basis, const Labels& labels, const Bridge& bridge,
    const Public& public_word, double ridge, double noise, std::stop_token stop, std::size_t& workspace) {
    Projection projection(basis.samples.size(), labels.count, ridge,true);
    std::vector<C> y(basis.samples.begin(), basis.samples.end());
    std::vector<C> expected(y.size());
    std::array<C,SsbChannelModel::maximum_row_symbols> row_coefficients;
    for (std::size_t r = 0; r < y.size(); ++r) {
        if (r % 16 == 0 && stop.stop_requested()) return {};
        const auto gain = bridge.at(basis.tick(r));
        if(!coefficient_row(basis,r,gain,bridge.slopes,bridge.static_tap(),
            std::span(row_coefficients).first(basis.columns)))return {};
        for (std::size_t k = 0; k < basis.columns; ++k) {
            const auto value = row_coefficients[k];
            if (const auto symbol = public_word(basis.first_symbol + k)) expected[r] += value * *symbol;
            else if (const auto label = labels.known[k]) y[r] -= value * *label;
            else projection.columns[r * labels.count + labels.unknown_index(k)] = value;
        }
    }
    if (!projection.prepare(stop)) return {};
    const auto observed = projection.eliminate(y, stop);
    const auto predicted = projection.eliminate(expected, stop);
    if (!observed || !predicted) return {};
    WordScore result;
    auto& m = result.measures;
    m.centers = y.size();
    m.raw_template_energy = power(expected);
    m.projected_template_energy = power(*predicted);
    m.projected_input_energy = power(*observed);
    const auto cross = result.cross = inner(*predicted, *observed);
    m.cross_squared = std::norm(cross);
    m.informative = m.projected_template_energy > 0. &&
        m.projected_template_energy >= .05 * m.raw_template_energy;
    if (m.informative && m.projected_input_energy > 0.) {
        m.squared_coherence = std::clamp(m.cross_squared /
            (m.projected_template_energy * m.projected_input_energy), 0., 1.);
        m.amplitude = std::abs(cross) / m.projected_template_energy;
        const auto observed_power = m.projected_input_energy / m.centers;
        m.strong = m.squared_coherence >= .80 && m.amplitude >= .10 && observed_power > noise;
        result.present = m.squared_coherence >= .40 && m.amplitude >= .15 && m.amplitude <= 3. &&
            observed_power > 8. * noise;
    }
    for (std::size_t i = 0; i < observed->size(); ++i)
        result.error += std::norm((*observed)[i] - (*predicted)[i]);
    workspace = std::max(workspace, projection.workspace() + basis.workspace() +
        (y.size() + expected.size() + observed->size() + predicted->size()) * sizeof(C)+coefficient_row_workspace);
    return result;
}

struct DemapResult {
    double pilot_error = 0., pilot_variance = 0.;
    std::size_t pilots = 0, workspace = 0;
};

std::optional<DemapResult> demap_group(const Basis& basis, const Labels& labels, const Bridge& bridge,
    const Frame& frame, const Group& group, const Profile& profile, const SingleCarrierSchedule& schedule,
    double ridge, double calibration, std::span<float, physical_interval_bits> output, std::stop_token stop,
    SsbDisplayPoints* display) {
    Projection projection(basis.samples.size(), labels.count, ridge);
    std::vector<C> y(basis.samples.begin(), basis.samples.end());
    std::array<C,SsbChannelModel::maximum_row_symbols> row_coefficients;
    for (std::size_t row = 0; row < y.size(); ++row) {
        if (row % 16 == 0 && stop.stop_requested()) return {};
        const auto gain = bridge.at(basis.tick(row));
        if(!coefficient_row(basis,row,gain,bridge.slopes,bridge.static_tap(),
            std::span(row_coefficients).first(basis.columns)))return {};
        for (std::size_t k = 0; k < basis.columns; ++k) {
            const auto value = row_coefficients[k];
            if (const auto label = labels.known[k]) y[row] -= value * *label;
            else projection.columns[row * labels.count + labels.unknown_index(k)] = value;
        }
    }
    if (!projection.prepare(stop)) return {};
    const auto mean = projection.solve(y, stop);
    if (!mean || !labels.count) return {};
    std::vector<C> inverse_column(labels.count);
    DemapResult result;
    for (auto symbol = group.first; symbol < group.end; ++symbol) {
        if (symbol < basis.first_symbol || symbol - basis.first_symbol >= basis.columns) return {};
        const auto index = labels.unknown_index(symbol - basis.first_symbol);
        if (index < 0) continue;
        const auto position = schedule.position(frame.ordinal, symbol - frame.first);
        std::fill(inverse_column.begin(), inverse_column.end(), C{});
        inverse_column[index] = 1.;
        if (!projection.factor.solve_in_place(inverse_column, stop)) return {};
        const auto diagonal = ridge * inverse_column[index].real();
        if (!std::isfinite(diagonal) || diagonal <= 0. || diagonal > 1. + 1e-9) return {};
        const auto fraction = std::clamp(diagonal, 1e-5, .995);
        const auto self = 1. - fraction;
        const auto variance = fraction / self;
        const auto estimate = (*mean)[index] / self;
        if (!finite(estimate)) return {};
        if (position.kind == SingleCarrierSchedule::Kind::pilot) {
            result.pilot_error += std::norm(estimate - position.known_value);
            result.pilot_variance += variance;
            ++result.pilots;
        } else if (position.kind == SingleCarrierSchedule::Kind::data && variance < 10.) {
            std::array<double, max_local_label_bits> metrics{};
            if (schedule.bits_per_symbol > metrics.size() ||
                position.bit_offset + position.bit_count > output.size()) return {};
            if (display) display->record(position.bit_offset / schedule.bits_per_symbol, estimate);
            square_qam_soft_demodulate(profile.constellation, estimate,
                std::span(metrics).first(schedule.bits_per_symbol));
            for (unsigned bit = 0; bit < position.bit_count; ++bit)
                output[position.bit_offset + bit] = static_cast<float>(
                    std::clamp(metrics[bit] / (variance + calibration), -24., 24.));
        }
    }
    result.workspace = basis.workspace() + projection.workspace() +
        (y.capacity() + mean->capacity() + inverse_column.capacity()) * sizeof(C)+coefficient_row_workspace;
    return result;
}

bool training_pilot(std::size_t index) noexcept { return (index + 1) % 4 != 0; }

struct SavedWindow {
    std::size_t ordinal;
    std::size_t first_group;
    std::uint64_t first_center;
    std::vector<C> samples;
    Grid carried_grid;
    std::array<SsbCenterRange, clock_fit_words> fit{};
    std::array<SsbCenterRange, clock_fit_words - 1> score{};

    SsbAcquisitionView view(std::size_t stride) const { return {first_center, stride, samples}; }
};

struct ClockCapture {
    std::uint64_t wire_cycle;
    Grid base;
    std::array<std::optional<SavedWindow>, clock_context_count> windows{};
    std::optional<SavedWindow> tail{};

    bool complete() const {
        return tail && std::ranges::all_of(windows, [](const auto& item) { return item.has_value(); });
    }
};

double clock_observation_guard(const SingleCarrierSchedule& schedule, std::size_t cycle_intervals) {
    if (cycle_intervals < 8 || (schedule.data_symbols + schedule.pilot_stride - 1) / schedule.pilot_stride < 24)
        return 0.;
    const auto period = double(schedule.pilot_count + schedule.pilot_stride);
    const auto horizon = double(cycle_intervals) * schedule.interval_symbols(0) + 2. * period;
    const auto clock_slip = clock_trial_limit * horizon / (1. - maximum_clock);
    // Reserve history on both sides of the permitted rate and phase movement.
    return std::ceil((.5 * period + clock_slip) / (1. - maximum_clock)) + 2.;
}

constexpr std::array<std::size_t, 2> routing_words{3, 7};
constexpr std::size_t routing_fit_groups = 9;
// Word 8's padded fit rows overlap held-out word 7. Word 9 supplies
// the later, independently observed gain knot needed to score word 7.
constexpr std::array<std::size_t, routing_fit_groups> timing_marker_words{0,1,2,3,4,5,6,7,9};

struct RoutingAperture {
    SsbCenterRange all{};
    std::array<std::optional<SsbCenterRange>, routing_fit_groups> fit;
    std::array<SsbCenterRange, routing_words.size()> score;
};

std::vector<std::size_t> periodic_indices(std::size_t size) {
    std::vector<std::size_t> indices;
    for (unsigned i = 0; i < 8; ++i) {
        const auto index = i * size / 8;
        if (indices.empty() || index > indices.back()) indices.push_back(index);
    }
    return indices;
}

} // namespace

struct SsbLocalFirProposal {
    const void* owner = nullptr;
    std::uint64_t revision = 0;
    std::uint64_t ordinal = 0;
    State state;
    double calibration = .02;
};

SsbLocalFirEvidence::SsbLocalFirEvidence() = default;
SsbLocalFirEvidence::~SsbLocalFirEvidence() = default;
SsbLocalFirEvidence::SsbLocalFirEvidence(SsbLocalFirEvidence&&) noexcept = default;
SsbLocalFirEvidence& SsbLocalFirEvidence::operator=(SsbLocalFirEvidence&&) noexcept = default;

struct SsbLocalFir::Impl {
    Profile profile;
    SingleCarrierSchedule schedule;
    Geometry geometry;
    SsbPulse pulse;
    std::vector<C> marker_noise_lags;
    std::shared_ptr<SsbWorkPool> workers;
    Grid nominal;
    State committed;
    std::vector<SsbAcquisitionAtom> acquisition;
    double signal_power = 0., ridge = 0., calibration = .02;
    std::size_t observation_bound = 0;
    mutable std::optional<std::pair<std::uint64_t,SsbMarkerNullEvidence>> marker_null_cache;
    bool quiet_only=false;
    bool joint_marker_supported=true;
    double marker_frequency_center=0.;
    std::size_t cycle_intervals = 0, protected_bits = 0;
    std::uint64_t revision = 0;
    std::optional<std::uint64_t> last_present;
    std::optional<ClockCapture> feedback;
    std::optional<SsbPublicTimingAnchor> public_anchor;
    std::array<SsbPublicTimingAnchor,8> public_timing_history{};
    std::size_t public_timing_count=0,public_timing_next=0;
    std::optional<std::pair<std::uint64_t,SsbPublicTimingRefinement>> public_timing_cache;
    std::uint64_t acquisition_public_tick=0;
    double acquisition_public_coordinate=0.;

    Impl(const Profile& p, const SsbFrontendGeometry& frontend, const SsbAcquisitionLock& lock,
        std::pair<double, std::size_t> support, std::stop_token stop)
        : profile(p), schedule(p),
          geometry{lock.reference_input_tick, frontend.decimation, frontend.radius(), p.symbol_rate / p.sample_rate,
              single_carrier_pulse_radius(p), lock.epoch_from_reference_ticks},
          pulse(p, frontend),marker_noise_lags(ssb_frontend_noise_covariance(frontend,0.)),
          nominal{support.first, support.second, lock.clock_ratio_error, 0., 0.,
              std::make_shared<const SsbPulseCache>(pulse.make_cache(lock.clock_ratio_error, 0., stop))},
          committed{nominal, {}}, acquisition(lock.atoms),
          cycle_intervals(fast::cycle_intervals(p)), protected_bits(capacity_coded_bits(p)) {
        if (!geometry.stride || geometry.reference < frontend.radius() ||
            (geometry.reference - frontend.radius()) % geometry.stride ||
            !std::isfinite(geometry.epoch) || std::abs(geometry.epoch) > 2. * p.sample_rate ||
            !std::isfinite(lock.diagnostics.public_holdout_nmse) || lock.diagnostics.public_holdout_nmse < 0.)
            throw std::invalid_argument("Invalid Fast SSB FIR lock coordinates");
        const auto strongest = std::ranges::max_element(acquisition, {}, [](const auto& atom) {
            return std::norm(atom.gain);
        });
        nominal.observation_delay = strongest->delay_ticks;
        committed.grid.observation_delay = nominal.observation_delay;
        acquisition_public_tick=geometry.center(nominal,schedule.training_count+32.);
        acquisition_public_coordinate=geometry.symbol(nominal,geometry.relative(acquisition_public_tick));
        for (const auto& atom : acquisition) signal_power += std::norm(atom.gain) * p.amplitude * p.amplitude;
        if (!(signal_power > 0.) || !std::isfinite(signal_power))
            throw std::invalid_argument("Invalid Fast SSB FIR signal calibration");
        const auto centers_per_symbol = 1. / (geometry.beta * geometry.stride);
        ridge = signal_power * std::max(.001, centers_per_symbol * lock.diagnostics.public_holdout_nmse);
        const auto lookahead = schedule.marker_span + schedule.pilot_stride + schedule.pilot_count;
        const auto guard = clock_observation_guard(schedule, cycle_intervals);
        const auto bound = std::ceil((schedule.interval_symbols(0) + lookahead + 2 * schedule.pilot_count + 24. +
            2. * (guard + pilot_margin)) *
            centers_per_symbol / (1. - maximum_clock)) + 2.;
        if (!std::isfinite(bound) || bound > max_interval_centers)
            throw std::length_error("Fast SSB FIR interval exceeds its native observation bound");
        observation_bound = static_cast<std::size_t>(bound);
    }

    Frame frame(std::uint64_t ordinal) const {
        if (ordinal >= std::numeric_limits<std::size_t>::max())
            throw std::length_error("Fast SSB FIR interval ordinal exceeds local geometry");
        const auto first = schedule.total_interval_symbols(static_cast<std::size_t>(ordinal));
        const auto end = schedule.total_interval_symbols(static_cast<std::size_t>(ordinal) + 1);
        if (end > std::numeric_limits<std::size_t>::max() - schedule.training_count - schedule.pilot_count)
            throw std::length_error("Fast SSB FIR interval position exceeds local geometry");
        Frame out{static_cast<std::size_t>(ordinal), schedule.training_count + first,
            schedule.training_count + end, {}};
        auto position = out.first + schedule.marker_symbols(out.ordinal);
        for (auto left = schedule.data_symbols; left;) {
            const auto n = std::min(left, schedule.pilot_stride);
            out.groups.push_back({position, position + n, position + n + schedule.pilot_count});
            left -= n;
            position = out.groups.back().end;
        }
        if (position != out.end || out.groups.empty())
            throw std::logic_error("Fast SSB FIR interval disagrees with the public schedule");
        return out;
    }

    std::optional<C> startup(std::size_t symbol) const {
        if (symbol < schedule.training_count) return schedule.training_symbol(symbol);
        if (symbol - schedule.training_count < schedule.marker_symbols(0))
            return schedule.position(0, symbol - schedule.training_count).known_value;
        return {};
    }

    std::optional<C> training(const Frame& f, const Group& group, std::size_t symbol) const {
        if (auto initial = startup(symbol)) return initial;
        if (symbol < group.pilot || symbol >= group.end || !training_pilot(symbol - group.pilot)) return {};
        return schedule.position(f.ordinal, symbol - f.first).known_value;
    }

    std::optional<C> training_in_frame(const Frame& f, std::size_t symbol) const {
        if (symbol < f.first || symbol >= f.end) return {};
        const auto it = std::ranges::upper_bound(f.groups, symbol, {}, &Group::first);
        if (it == f.groups.begin()) return {};
        const auto& group = *(it - 1);
        return training(f, group, symbol);
    }

    SsbCenterRange required(const Grid& grid, const Frame& f) const {
        const auto future = frame(f.ordinal + 1);
        const auto pre = f.ordinal ? inverse_margin : schedule.pilot_count + pilot_margin;
        auto range = geometry.range(grid, f.first - pre, future.groups.front().end + pilot_margin);
        if (cycle_intervals && f.ordinal >= cycle_intervals && f.ordinal % cycle_intervals == cycle_intervals - 1 &&
            f.groups.size() >= 24) {
            const auto guarded = recurring_tail_range(grid, f);
            range.first = std::min(range.first, guarded.first);
            range.past_last = std::max(range.past_last, guarded.past_last);
        }
        return range;
    }

    SsbCenterRange seed_range() const {
        const auto last = schedule.training_count + schedule.marker_symbols(0);
        return geometry.range(nominal, last - schedule.pilot_count - pilot_margin, last + pilot_margin);
    }

    RoutingAperture routing_aperture(const Grid& grid, const Frame& f) const {
        RoutingAperture out;
        if (f.groups.size() < routing_fit_groups) return out;
        auto common = grid;
        common.observation_delay = 0.;
        for (std::size_t i = 0; i < routing_words.size(); ++i) {
            const auto& group = f.groups[routing_words[i]];
            out.score[i] = geometry.range(common, group.pilot, group.end);
        }
        out.all = {out.score.front().first, out.score.back().past_last};
        const auto include = [&](SsbCenterRange range) {
            out.all.first = std::min(out.all.first, range.first);
            out.all.past_last = std::max(out.all.past_last, range.past_last);
        };
        if (!f.ordinal) {
            const auto seed = seed_range();
            const auto separated = ssb_disjoint_fit_centers(seed, out.score, geometry.stride, geometry.fir_radius);
            if (!separated || separated->first != seed.first || separated->past_last != seed.past_last) return {};
            include(seed);
        }
        for (std::size_t i = 0; i < out.fit.size(); ++i) {
            if (std::ranges::find(routing_words, i) != routing_words.end()) continue;
            const auto& group = f.groups[i];
            const auto raw = geometry.range(grid, group.pilot - pilot_margin, group.end + pilot_margin);
            out.fit[i] = ssb_disjoint_fit_centers(raw, out.score, geometry.stride, geometry.fir_radius);
            if (out.fit[i]) include(*out.fit[i]);
        }
        return out;
    }

    std::optional<Knot> seed(SsbAcquisitionView view, std::stop_token stop, std::size_t& workspace) const {
        const auto last = schedule.training_count + schedule.marker_symbols(0);
        const auto first = last - schedule.pilot_count;
        const auto center = geometry.tick(nominal, .5 * (first + last - 1));
        Knot prior;
        prior.tick = center - (schedule.pilot_count + schedule.pilot_stride) / geometry.beta;
        const auto step = .5 / geometry.beta;
        const auto tau = 2. * std::numbers::pi;
        for (const auto& atom : acquisition) {
            const auto index = std::llround((atom.delay_ticks - nominal.first_delay) / step);
            if (index < 0 || index >= static_cast<long long>(nominal.taps)) continue;
            prior.gains[index] += atom.gain * std::polar(1., tau * std::remainder(
                atom.frequency_hz * prior.tick / profile.sample_rate, 1.));
        }
        const auto basis = make_basis(geometry, nominal, view, seed_range(), stop);
        if (!basis) return {};
        const auto labels = make_labels(*basis, [&](std::size_t symbol) { return startup(symbol); });
        const auto result = fit_word(*basis, labels, prior, center, ridge, stop,workers.get());
        if (!result) return {};
        workspace = std::max(workspace, result->workspace);
        return result->knot;
    }

    std::optional<Knot> fit_pilot(const Grid& grid, SsbAcquisitionView view, const Frame& f,
        const Group& group, Knot prior, std::stop_token stop, std::size_t& workspace,
        std::optional<SsbCenterRange> actual_rows = {}) const {
        const auto basis = make_basis(geometry, grid, view,
            actual_rows.value_or(geometry.range(grid, group.pilot - pilot_margin, group.end + pilot_margin)), stop);
        if (!basis) return {};
        const auto labels = make_labels(*basis, [&](std::size_t symbol) { return training(f, group, symbol); });
        const auto center = geometry.tick(grid, .5 * (group.pilot + group.end - 1));
        const auto result = fit_word(*basis, labels, prior, center, ridge, stop,workers.get());
        if (!result) return {};
        workspace = std::max(workspace, result->workspace);
        return result->knot;
    }

    std::optional<WordScore> public_word(const Grid& grid, SsbAcquisitionView view, const Frame& f,
        std::size_t first_symbol, std::size_t last_symbol, SsbCenterRange rows, const Bridge& bridge,
        double noise, std::stop_token stop, std::size_t& workspace) const {
        const auto basis = make_basis(geometry, grid, view, rows, stop);
        if (!basis) return {};
        const auto symbol = [&](std::size_t k) -> std::optional<C> {
            if (k < first_symbol || k >= last_symbol) return {};
            return schedule.position(f.ordinal, k - f.first).known_value;
        };
        const auto known = make_labels(*basis, [&](std::size_t k) -> std::optional<C> {
            if (const auto word = symbol(k)) return word;
            return startup(k);
        });
        return score_word(*basis, known, bridge, symbol, ridge, noise, stop, workspace);
    }

    std::optional<WordScore> predict(const Grid& grid, SsbAcquisitionView view, const Frame& f,
        const Group& group, Knot prior, double noise, std::stop_token stop, std::size_t& workspace) const {
        auto same = prior;
        same.tick += 1.;
        return public_word(grid, view, f, group.pilot, group.end, geometry.range(grid, group.pilot, group.end),
            Bridge(prior, same), noise, stop, workspace);
    }

    struct ScoreSum {
        double error = 0., power = 0.;
        std::size_t present_words = 0;
        double nmse() const noexcept { return error / std::max(1e-15, power); }
    };

    std::optional<std::vector<Knot>> heldout_fit(const State& state, SsbAcquisitionView view, const Frame& f,
        std::span<const std::size_t> withheld, std::size_t last, std::stop_token stop, std::size_t& workspace) const {
        std::vector<Knot> states{state.knot};
        for (std::size_t i = 0; i < last; ++i) {
            if (std::ranges::find(withheld, i) != withheld.end()) continue;
            const auto next = fit_pilot(state.grid, view, f, f.groups[i], states.back(), stop, workspace);
            if (!next) return {};
            states.push_back(*next);
        }
        return states;
    }

    std::optional<ScoreSum> heldout_score(const Grid& grid, const Grid& raw_grid, SsbAcquisitionView view,
        const Frame& f, std::span<const Knot> states, std::span<const std::size_t> words,
        std::stop_token stop, std::size_t& workspace, std::span<const SsbCenterRange> actual_rows = {}) const {
        ScoreSum sum;
        if (!actual_rows.empty() && actual_rows.size() != words.size()) return {};
        for (std::size_t i = 0; i < words.size(); ++i) {
            const auto index = words[i];
            const auto& group = f.groups[index];
            const auto tick = geometry.tick(grid, .5 * (group.pilot + group.end - 1));
            const auto right = std::ranges::lower_bound(states, tick, {}, &Knot::tick);
            if (right == states.begin() || right == states.end()) return {};
            const auto rows = actual_rows.empty() ? geometry.range(raw_grid, group.pilot, group.end) : actual_rows[i];
            const auto score = public_word(grid, view, f, group.pilot, group.end, rows,
                Bridge(*(right - 1), *right), 0., stop, workspace);
            if (!score || !score->measures.informative) return {};
            sum.error += score->error;
            sum.power += score->measures.projected_input_energy;
            sum.present_words += score->present;
        }
        if (!std::isfinite(sum.error) || !(sum.power > 0.)) return {};
        return sum;
    }

    std::optional<State> support_trial(const State& checkpoint, SsbAcquisitionView view, const Frame& f,
        std::stop_token stop, std::size_t& workspace) const {
        const auto& grid = checkpoint.grid;
        if (grid.taps < 2 || f.groups.size() < 32 || !schedule.marker_cadence ||
            f.ordinal < 2 * schedule.marker_cadence || f.ordinal % schedule.marker_cadence)
            return {};
        const auto all = std::span(checkpoint.knot.gains).first(grid.taps);
        const auto energy = power(all);
        if (!(energy > 1e-15)) return {};
        const auto left = std::norm(all.front()) / energy, right = std::norm(all.back()) / energy;
        const int shift = left >= .10 && right <= .01 ? -1 : right >= .10 && left <= .01 ? 1 : 0;
        if (!shift) return {};
        auto translated = checkpoint;
        translated.grid.first_delay += shift * .5 / geometry.beta;
        translated.knot.gains.fill(C{});
        for (std::size_t a = 0; a < grid.taps; ++a) {
            const auto old = static_cast<int>(a) + shift;
            if (old >= 0 && old < static_cast<int>(grid.taps)) translated.knot.gains[a] = all[old];
        }
        const auto n = f.groups.size();
        const std::array<std::size_t, 4> selection{n / 16 - 1, n / 8 - 1, 3 * n / 16 - 1, n / 4 - 1};
        const std::array<std::size_t, 4> validation{3 * n / 8 - 1, n / 2 - 1, 3 * n / 4 - 1, 7 * n / 8 - 1};
        std::array<std::size_t, 8> withheld;
        std::ranges::copy(selection, withheld.begin());
        std::ranges::copy(validation, withheld.begin() + selection.size());
        const auto compare = [&](const State& state, std::size_t end, auto words) {
            const auto knots = heldout_fit(state, view, f, withheld, end, stop, workspace);
            return knots ? heldout_score(state.grid, grid, view, f, *knots, words, stop, workspace) : std::nullopt;
        };
        const auto baseline = compare(checkpoint, selection.back() + 2, std::span(selection));
        const auto candidate = compare(translated, selection.back() + 2, std::span(selection));
        if (!baseline || !candidate || candidate->nmse() >= baseline->nmse()) return {};
        const auto control = heldout_fit(checkpoint, view, f, withheld, n, stop, workspace);
        const auto moved = heldout_fit(translated, view, f, withheld, n, stop, workspace);
        if (!control || !moved) return {};
        const auto control_score = heldout_score(grid, grid, view, f, *control, validation, stop, workspace);
        const auto moved_score = heldout_score(translated.grid, grid, view, f, *moved, validation, stop, workspace);
        if (!control_score || !moved_score || moved_score->nmse() >= control_score->nmse()) return {};
        translated.knot = moved->back();
        return translated;
    }

    std::optional<std::pair<std::size_t, std::size_t>> clock_window(const Frame& f) const {
        if (cycle_intervals < 8) return {};
        const auto relative = f.ordinal % cycle_intervals;
        const std::array<std::size_t, 4> ordinals{
            cycle_intervals / 8 - 1, 3 * cycle_intervals / 8 - 1, 5 * cycle_intervals / 8 - 1, cycle_intervals - 1};
        const auto found = std::ranges::find(ordinals, relative);
        if (found == ordinals.end()) return {};
        const auto index = static_cast<std::size_t>(found - ordinals.begin());
        const auto n = f.groups.size();
        if (n < 24) return {};
        if (relative != ordinals.back()) return {{index, n / 4 - 3}};
        const auto first_bit = relative * physical_interval_bits;
        if (first_bit >= protected_bits) return {};
        const auto bits = std::min<std::size_t>(physical_interval_bits, protected_bits - first_bit);
        const auto complete = bits / (schedule.pilot_stride * schedule.bits_per_symbol);
        if (complete < 12) return {};
        auto group = 3 * complete / 4 - 1;
        if (f.ordinal >= cycle_intervals) {
            // The independently scored tail word contributes no labels to
            // the protected fits, including their extended waveform basis.
            const auto period = double(schedule.pilot_count + schedule.pilot_stride);
            const auto gap = static_cast<std::size_t>(std::ceil((pulse.support_symbols(maximum_clock) +
                .5 * max_taps + clock_observation_guard(schedule, cycle_intervals)) / period));
            const auto witness = n - 6;
            if (witness < gap + clock_fit_words) return {};
            group = std::min(group, witness - gap - clock_fit_words);
        }
        if (group + clock_fit_words > n) return {};
        return {{index, group}};
    }

    SsbCenterRange recurring_tail_range(const Grid& grid, const Frame& f) const {
        const auto margin = pilot_margin + clock_observation_guard(schedule, cycle_intervals);
        return geometry.range(grid, f.groups[f.groups.size() - clock_tail_words].pilot - margin, f.end + margin);
    }

    std::optional<SavedWindow> save(SsbAcquisitionView view, const Frame& f, std::size_t group,
        SsbCenterRange range) const {
        const auto samples = observed(view, range, geometry.stride);
        if (!samples || samples->size() > observation_bound) return {};
        return SavedWindow{f.ordinal, group, range.first, {samples->begin(), samples->end()}, committed.grid};
    }

    std::optional<SavedWindow> save_clock_context(SsbAcquisitionView view, const Frame& f, std::size_t group,
        const Grid& capture_grid) const {
        const auto range = geometry.range(capture_grid, f.groups[group].pilot,
            f.groups[group + clock_fit_words - 1].end);
        auto result = save(view, f, group, range);
        if (!result) return {};
        for (std::size_t i = 0; i < result->fit.size(); ++i) {
            const auto& word = f.groups[group + i];
            result->fit[i] = geometry.range(capture_grid, word.pilot, word.end);
            if (i) {
                const auto margin = (word.pilot - word.first) / 3;
                result->score[i - 1] = geometry.range(capture_grid, word.first + margin, word.pilot - margin);
            }
        }
        return result;
    }
};

bool SsbLocalFir::eligible_quiet_geometry(const Profile& p, const SsbFrontendGeometry& frontend) {
    if (p.modulation!=ModulationFamily::qam || !p.capacity_mode || p.acoustic_ofdm ||
        p.sample_rate != frontend.input_rate || !frontend.decimation ||
        (single_carrier_low_rate_decimation(p) != 1 && !supports_narrow_acoustic_fit(p))) return false;
    const SingleCarrierSchedule schedule(p);
    const auto centers_per_symbol = p.sample_rate / (p.symbol_rate * frontend.decimation * (1. - maximum_clock));
    const auto group = schedule.pilot_count + schedule.pilot_stride;
    const auto guard = clock_observation_guard(schedule, fast::cycle_intervals(p));
    const auto extent = schedule.interval_symbols(0) + schedule.marker_span + group + 2 * schedule.pilot_count + 24. +
        2. * (guard + pilot_margin);
    return schedule.pilot_count == 16 && schedule.pilot_stride >= 8 && schedule.pilot_stride <= 64 &&
        schedule.marker_span >= schedule.pilot_count &&
        (schedule.marker_span>=160||
         (schedule.data_symbols+schedule.pilot_stride-1)/schedule.pilot_stride>=routing_fit_groups)&&
        std::ceil((group + 2 * inverse_margin) * centers_per_symbol) + 2. <= max_window_centers &&
        std::ceil(extent * centers_per_symbol) + 2. <= max_interval_centers;
}

bool SsbLocalFir::eligible_geometry(const Profile& p, const SsbFrontendGeometry& frontend) {
    if(!eligible_quiet_geometry(p,frontend)||single_carrier_low_rate_decimation(p)!=1)return false;
    const SingleCarrierSchedule schedule(p);
    return schedule.bits_per_symbol<=max_local_label_bits&&
        (schedule.data_symbols+schedule.pilot_stride-1)/schedule.pilot_stride>=routing_fit_groups;
}

namespace {
bool joint_marker_geometry_bound(const Profile& p,const SsbFrontendGeometry& frontend,
    std::size_t taps,const SsbPulse& pulse) {
    const SingleCarrierSchedule schedule(p);
    if(!taps||taps>max_taps||schedule.marker_cadence!=1||schedule.marker_span<128)return false;
    const auto centers_per_symbol=p.sample_rate/(p.symbol_rate*frontend.decimation*(1.-maximum_clock));
    const auto support=std::max(pulse.support_symbols(maximum_clock),pulse.support_symbols(-maximum_clock));
    const auto rows=std::ceil(schedule.marker_span*centers_per_symbol)+2.;
    const auto sources=std::ceil(schedule.marker_span+2*support+.5*(taps-1))+4.;
    return std::isfinite(rows)&&std::isfinite(sources)&&rows<=max_window_centers&&sources<=512.;
}
}

bool SsbLocalFir::supports_joint_marker_geometry(const Profile& p,const SsbFrontendGeometry& frontend,
    std::size_t taps) {
    if(!eligible_quiet_geometry(p,frontend))return false;
    const SingleCarrierSchedule schedule(p);
    if(!taps||taps>max_taps||schedule.marker_cadence!=1||schedule.marker_span<128)return false;
    const SsbPulse pulse(p,frontend);
    return joint_marker_geometry_bound(p,frontend,taps,pulse);
}

bool SsbLocalFir::eligible(const Profile& p,const SsbFrontendGeometry& frontend,const SsbAcquisitionLock& lock,
    double declared_delay_ticks) {
    return eligible_geometry(p,frontend)&&delay_grid(p,lock,declared_delay_ticks).has_value();
}

bool SsbLocalFir::eligible_quiet(const Profile& p,const SsbFrontendGeometry& frontend,const SsbAcquisitionLock& lock,
    double declared_delay_ticks) {
    return eligible_quiet_geometry(p,frontend)&&delay_grid(p,lock,declared_delay_ticks).has_value();
}

SsbLocalFir::SsbLocalFir(const Profile& p, const SsbFrontendGeometry& frontend, const SsbAcquisitionLock& lock,
    std::stop_token stop, double declared_delay_ticks,bool allow_joint_marker,bool quiet_only) {
    const auto permitted=quiet_only?eligible_quiet(p,frontend,lock,declared_delay_ticks):
        eligible(p,frontend,lock,declared_delay_ticks);
    if (!permitted) throw std::invalid_argument("Fast SSB FIR requires supported public geometry and short acquired support");
    impl_ = std::make_unique<Impl>(p, frontend, lock, *delay_grid(p, lock, declared_delay_ticks), stop);
    auto& model=*impl_;
    model.quiet_only=quiet_only;
    const auto strongest=std::ranges::max_element(lock.atoms,{},[](const auto& atom){return std::norm(atom.gain);});
    model.marker_frequency_center=strongest->frequency_hz;
    double first_frequency=strongest->frequency_hz,last_frequency=first_frequency;
    for(const auto& atom:lock.atoms)if(std::abs(atom.gain)>=.15*std::abs(strongest->gain)) {
        first_frequency=std::min(first_frequency,atom.frequency_hz);
        last_frequency=std::max(last_frequency,atom.frequency_hz);
    }
    // Public admission qualifies narrow evolution before this component can
    // become the complete receiver's local winner. Strong observed differential
    // frequency can still invalidate that acquired model's joint scorer; small
    // fit residual atoms are not a propagation-width measurement. A common
    // carrier offset is removed separately from this local evolution.
    model.joint_marker_supported=allow_joint_marker&&last_frequency-first_frequency<=6.&&
        joint_marker_geometry_bound(p,frontend,model.nominal.taps,model.pulse);
}
SsbLocalFir::~SsbLocalFir() = default;
SsbLocalFir::SsbLocalFir(SsbLocalFir&&) noexcept = default;
SsbLocalFir& SsbLocalFir::operator=(SsbLocalFir&&) noexcept = default;

SsbPublicPresence ssb_marker_null_decision(const SsbMarkerNullEvidence& evidence) noexcept {
    if(!evidence.observable||!std::isfinite(evidence.joint_fraction)||
       evidence.joint_fraction<0.||evidence.joint_fraction>1.)return SsbPublicPresence::no_detection;
    // The independent strong-coherence veto always precedes absence. A high
    // geometry noise reference must never turn a strong match into a null.
    if(evidence.joint_fraction>=.80)return SsbPublicPresence::present;
    if(std::isfinite(evidence.noise_reference_fraction)&&evidence.noise_reference_fraction>=0.&&
       evidence.noise_reference_fraction<1.&&std::isfinite(evidence.normalized_excess)&&
       evidence.normalized_excess<=ssb_marker_null_maximum_excess)return SsbPublicPresence::absent;
    return SsbPublicPresence::no_detection;
}

SsbCenterRange SsbLocalFir::required_centers(std::uint64_t ordinal) const {
    return impl_->required(impl_->committed.grid, impl_->frame(ordinal));
}

SsbCenterRange SsbLocalFir::holdout_centers(std::uint64_t ordinal) const {
    return impl_->routing_aperture(impl_->committed.grid, impl_->frame(ordinal)).all;
}

std::vector<SsbCenterRange> SsbLocalFir::quiet_groups(std::uint64_t ordinal) const {
    const auto& p = *impl_;
    const auto groups = ssb_public_group_symbols(p.schedule, ordinal);
    std::vector<SsbCenterRange> result;
    const auto marker=p.joint_marker_supported?p.schedule.marker_symbols(ordinal):0U;
    const auto first_body=marker?2U:0U;
    if(marker)result.push_back(p.geometry.range(p.committed.grid,groups.front().first,groups[1].past_last));
    for (const auto unit : ssb_quiet_units(groups.size()-first_body))
        result.push_back(p.geometry.range(p.committed.grid, groups[first_body+unit.first].first,
            groups[first_body+unit.end - 1].past_last));
    return result;
}

std::optional<SsbPublicPresence> SsbLocalFir::score_group(SsbAcquisitionView view, std::uint64_t ordinal,
    std::size_t group_index, std::stop_token stop, std::optional<double> noise_power,
    SsbQuietUnitDiagnostics* diagnostics) const {
    if (diagnostics) *diagnostics = {};
    if (stop.stop_requested()) return {};
    const auto& p = *impl_;
    const auto f = p.frame(ordinal);
    const auto groups = ssb_public_group_symbols(p.schedule, ordinal);
    const auto marker=p.joint_marker_supported?p.schedule.marker_symbols(ordinal):0U;
    if(marker && group_index==0) {
        const auto evidence=marker_null_evidence(view,ordinal,stop);
        if(!evidence)return {};
        if(diagnostics) {
            diagnostics->joint_marker=true;
            diagnostics->joint_marker_observable=evidence->observable;
            diagnostics->joint_marker_fraction=evidence->joint_fraction;
            diagnostics->joint_noise_reference=evidence->noise_reference_fraction;
            diagnostics->joint_normalized_excess=evidence->normalized_excess;
            diagnostics->minimum_retained_fraction=evidence->minimum_retained_fraction;
            diagnostics->workspace_bytes=evidence->workspace_bytes;
        }
        // Frozen engineering split from a separate native noise/signal screen.
        // This scale-invariant statistic is not claimed CFAR in arbitrary noise.
        return ssb_marker_null_decision(*evidence);
    }
    const auto first_body=marker?2U:0U;
    const auto units = ssb_quiet_units(groups.size()-first_body);
    const auto body_index=group_index-(marker?1U:0U);
    if (body_index >= units.size()) throw std::out_of_range("Fast SSB FIR quiet group outside its public slot");
    const auto& grid = p.committed.grid;
    auto unit = units[body_index];
    unit.first+=first_body;unit.end+=first_body;
    const auto range = p.geometry.range(grid, groups[unit.first].first, groups[unit.end - 1].past_last);
    const auto complete = observed(view, range, p.geometry.stride);
    if (!complete) return {};
    const bool exact_zero = std::ranges::all_of(*complete, [](C value) { return value == C{}; });
    const auto amplitude = std::sqrt(p.signal_power) / p.profile.amplitude;
    std::array<SsbQuietGroupProjection, ssb_quiet_maximum_groups> projections{};
    const auto per_word_bound=quiet_word_workspace_bound();
    const auto lanes=p.workers&&!p.workers->serial_fallback()?
        std::min<std::size_t>(grid.taps,p.workers->worker_budget()):1U;
    const auto workspace_bound=lanes*per_word_bound+
        max_taps*(sizeof(std::optional<WordScore>)+sizeof(std::size_t))+sizeof(projections);
    if(diagnostics)diagnostics->workspace_bytes=workspace_bound;
    const auto marker_end = f.first + p.schedule.marker_symbols(f.ordinal);
    for (auto i = unit.first; i < unit.end; ++i) {
        const auto group = groups[i];
        const auto first = group.first < marker_end ? group.first : group.past_last - p.schedule.pilot_count;
        const auto basis = make_basis(p.geometry, grid, view,
            p.geometry.range(grid, first, group.past_last), stop);
        if (!basis) return {};
        const auto word = [&](std::size_t k) -> std::optional<C> {
            if (k < first || k >= group.past_last) return {};
            return p.schedule.position(f.ordinal, k - f.first).known_value;
        };
        const auto labels = make_labels(*basis, word);
        std::optional<WordScore> best;
        std::array<std::optional<WordScore>,max_taps> scores{};
        std::array<std::size_t,max_taps> workspaces{};
        // Absence uses the entire bounded physical delay grid with free
        // complex correlation, independent of a stale carried gain array.
        const auto measure=[&](std::size_t tap) {
            Knot left{basis->first_tick, {}};
            left.gains[tap] = amplitude;
            auto right = left;
            right.tick += 1.;
            scores[tap]=score_word(*basis, labels, Bridge(left, right), word, p.ridge,
                noise_power.value_or(0.), stop, workspaces[tap]);
        };
        if(p.workers) {
            if(!p.workers->for_each(grid.taps,measure,stop))return {};
        } else for(std::size_t tap=0;tap<grid.taps;++tap)measure(tap);
        // Each path score is independent; retain original tap-order tie breaks
        // and complete every callback before applying physical quiet evidence.
        for(std::size_t tap=0;tap<grid.taps;++tap) {
            const auto& score=scores[tap];
            if(workspaces[tap]>per_word_bound)
                throw std::logic_error("Fast SSB quiet word exceeded its admitted DSP workspace");
            if (!score) return stop.stop_requested() ? std::nullopt :
                std::optional(SsbPublicPresence::unscored);
            if (score->measures.informative &&
                (!best || score->measures.squared_coherence > best->measures.squared_coherence))
                best = score;
        }
        if (!best) return SsbPublicPresence::unscored;
        const auto& m = best->measures;
        projections[i - unit.first] = {m.centers, m.raw_template_energy, m.projected_template_energy,
            m.projected_input_energy, best->cross};
    }
    const auto result = classify_ssb_quiet_unit(std::span(projections).first(unit.end - unit.first), exact_zero,
        noise_power, diagnostics);
    if(diagnostics)diagnostics->workspace_bytes=workspace_bound;
    // A single matching path can establish continuing presence. Missing
    // every individual template does not establish a null for their mixture.
    if (result == SsbPublicPresence::absent && !exact_zero && grid.taps > 1)
        return SsbPublicPresence::no_detection;
    return result;
}

std::optional<SsbPublicPresence> SsbLocalFir::timing_family_veto(SsbAcquisitionView view,
    std::uint64_t ordinal, std::size_t group_index, const SsbPublicTimingAnchor& anchor,
    double admitted_abs_clock_ratio, std::stop_token stop, std::optional<double> noise_power,
    SsbQuietUnitDiagnostics* diagnostics) const {
    if(diagnostics)*diagnostics={};
    if(stop.stop_requested())return {};
    constexpr std::size_t word_symbols=16,maximum_words=64,maximum_phases=128;
    constexpr std::size_t maximum_scores=32768;
    constexpr double phase_step_symbols=.125;
    const auto& p=*impl_;
    const auto& grid=p.committed.grid;
    const auto noise=noise_power.value_or(0.);
    if(!std::isfinite(anchor.source_coordinate)||!std::isfinite(anchor.half_width_symbols)||
       anchor.half_width_symbols<0.||!std::isfinite(admitted_abs_clock_ratio)||
       admitted_abs_clock_ratio<0.||admitted_abs_clock_ratio>maximum_clock||
       !std::isfinite(noise)||noise<0.)return SsbPublicPresence::unscored;

    try {
        struct WordFamily {
            std::size_t first=0,end=0,phases=0;
            double midpoint=0.,first_tick=0.,last_tick=0.;
        };
        std::array<WordFamily,maximum_words> words{};
        std::size_t word_count=0;
        const auto append=[&](std::size_t first,std::size_t end) {
            if(end<=first||end-first<word_symbols)return false;
            while(first<end) {
                if(word_count==maximum_words)return false;
                // A nonmultiple marker tail reuses its final complete public word.
                // Reuse covers the tail; it does not imply independent noise trials.
                const auto start=end-first<word_symbols?end-word_symbols:first;
                words[word_count++]={start,start+word_symbols};
                first=start+word_symbols;
            }
            return true;
        };
        const auto f=p.frame(ordinal);
        const auto groups=ssb_public_group_symbols(p.schedule,ordinal);
        const auto marker=p.joint_marker_supported?p.schedule.marker_symbols(ordinal):0U;
        const auto marker_end=f.first+p.schedule.marker_symbols(ordinal);
        if(marker&&group_index==0) {
            if(!append(f.first,marker_end))return SsbPublicPresence::unscored;
        } else {
            const auto first_body=marker?2U:0U;
            const auto units=ssb_quiet_units(groups.size()-first_body);
            const auto body_index=group_index-(marker?1U:0U);
            if(body_index>=units.size())
                throw std::out_of_range("Fast SSB timing family outside its public slot");
            for(auto i=first_body+units[body_index].first;i<first_body+units[body_index].end;++i) {
                const auto group=groups[i];
                const auto first=group.first<marker_end?group.first:group.past_last-p.schedule.pilot_count;
                if(!append(first,group.past_last))return SsbPublicPresence::unscored;
            }
        }
        if(word_count<ssb_quiet_minimum_groups)return SsbPublicPresence::unscored;

        const auto anchor_tick=p.geometry.relative(anchor.input_tick);
        const auto symbols_per_tick=p.geometry.beta*(1.+grid.clock);
        const auto observation_shift=(grid.observation_delay-grid.first_delay)*p.geometry.beta;
        const auto trial_at=[&](const WordFamily& word,double tick) {
            auto trial=grid;
            trial.offset=p.geometry.epoch+grid.first_delay+(word.midpoint+p.geometry.radius)/p.geometry.beta-
                (1.+grid.clock)*tick;
            return trial;
        };
        std::size_t score_count=0;
        bool exact_zero=true;
        std::optional<SsbCenterRange> all_centers;
        // Preflight the complete family before doing numerical work. The
        // affine time map reaches its extrema at the anchor/clock endpoints,
        // including words before the anchor. Never clip to the available view.
        for(auto& word:std::span(words).first(word_count)) {
            word.midpoint=.5*(double(word.first)+double(word.end))+observation_shift;
            word.first_tick=std::numeric_limits<double>::infinity();
            word.last_tick=-std::numeric_limits<double>::infinity();
            for(const auto sign:{-1.,1.})for(const auto clock_sign:{-1.,1.}) {
                const auto coordinate=anchor.source_coordinate+sign*anchor.half_width_symbols;
                const auto tick=anchor_tick+(word.midpoint-coordinate)/
                    (p.geometry.beta*(1.+clock_sign*admitted_abs_clock_ratio));
                word.first_tick=std::min(word.first_tick,tick);
                word.last_tick=std::max(word.last_tick,tick);
            }
            const auto intervals=std::ceil((word.last_tick-word.first_tick)*symbols_per_tick/phase_step_symbols);
            if(!std::isfinite(word.first_tick)||!std::isfinite(word.last_tick)||
               !std::isfinite(intervals)||intervals<0.||intervals>=maximum_phases)
                return SsbPublicPresence::unscored;
            word.phases=static_cast<std::size_t>(intervals)+1;
            const auto scores=word.phases*grid.taps;
            if(scores>maximum_scores-score_count)return SsbPublicPresence::unscored;
            score_count+=scores;
            const auto left=trial_at(word,word.first_tick),right=trial_at(word,word.last_tick);
            const SsbCenterRange hull{p.geometry.center(left,word.first),p.geometry.center(right,word.end)};
            const auto samples=observed(view,hull,p.geometry.stride);
            if(!samples)return {};
            if(!all_centers)all_centers=hull;
            else {all_centers->first=std::min(all_centers->first,hull.first);
                all_centers->past_last=std::max(all_centers->past_last,hull.past_last);}
            exact_zero&=std::ranges::all_of(*samples,[](C value){return value==C{};});
        }
        if(exact_zero)return SsbPublicPresence::absent;
        auto scoring_view=view;
        std::vector<C> centered;
        std::shared_ptr<const SsbPulseCache> carrier_pulse=grid.pulse;
        std::size_t carrier_workspace=0;
        if(p.marker_frequency_center!=0.) {
            const auto input=observed(view,*all_centers,p.geometry.stride);
            if(!input)return {};
            const SsbAcquisitionView bounded{all_centers->first,p.geometry.stride,*input};
            auto rotated=center_public_samples(bounded,p.geometry.reference,p.marker_frequency_center,p.profile.sample_rate,stop);
            if(!rotated)return stop.stop_requested()?std::nullopt:std::optional(SsbPublicPresence::unscored);
            centered=std::move(*rotated);
            scoring_view={all_centers->first,p.geometry.stride,centered};
            const auto cache=p.pulse.cache_storage_bound(grid.clock);
            carrier_workspace=centered.capacity()*sizeof(C)+cache.retained+cache.temporary;
            try {carrier_pulse=std::make_shared<const SsbPulseCache>(
                p.pulse.make_cache(grid.clock,p.marker_frequency_center,stop));}
            catch(const std::runtime_error&) {if(stop.stop_requested())return {};throw;}
        }

        const auto per_word_bound=quiet_word_workspace_bound();
        const auto lanes=p.workers&&!p.workers->serial_fallback()?
            std::min<std::size_t>(grid.taps,p.workers->worker_budget()):1U;
        std::array<SsbQuietGroupProjection,maximum_words> projections{};
        std::array<std::optional<WordScore>,max_taps> scores{};
        std::array<std::size_t,max_taps> workspaces{};
        const auto workspace_bound=lanes*per_word_bound+sizeof(words)+sizeof(projections)+
            sizeof(scores)+sizeof(workspaces)+SsbChannelModel::maximum_row_symbols*
            (sizeof(std::optional<C>)+sizeof(int))+carrier_workspace;
        if(diagnostics)diagnostics->workspace_bytes=workspace_bound;
        const auto amplitude=std::sqrt(p.signal_power)/p.profile.amplitude;
        for(std::size_t index=0;index<word_count;++index) {
            const auto& family=words[index];
            const auto word=[&](std::size_t symbol)->std::optional<C> {
                if(symbol<family.first||symbol>=family.end)return {};
                return p.schedule.position(f.ordinal,symbol-f.first).known_value;
            };
            std::optional<WordScore> best;
            // This endpoint-inclusive mesh is a candidate timing screen, not
            // a continuum certificate. A retained-clock pulse cache leaves
            // within-word slope and interpolation mismatch to qualification.
            // Sixteen-symbol words bound that slope lever arm to eight symbols
            // around the aperture midpoint, plus the existing pulse support.
            for(std::size_t phase=0;phase<family.phases;++phase) {
                if(stop.stop_requested())return {};
                const auto tick=family.phases==1?family.first_tick:
                    std::lerp(family.first_tick,family.last_tick,double(phase)/(family.phases-1));
                auto trial=trial_at(family,tick);trial.pulse=carrier_pulse;
                const auto basis=make_basis(p.geometry,trial,scoring_view,
                    p.geometry.range(trial,family.first,family.end),stop);
                if(!basis)return {};
                const auto labels=make_labels(*basis,word);
                scores.fill(std::nullopt);workspaces.fill(0);
                const auto measure=[&](std::size_t tap) {
                    Knot left{basis->first_tick,{}};
                    left.gains[tap]=amplitude;
                    auto right=left;right.tick+=1.;
                    scores[tap]=score_word(*basis,labels,Bridge(left,right),word,p.ridge,noise,stop,workspaces[tap]);
                };
                if(p.workers) {
                    if(!p.workers->for_each(grid.taps,measure,stop))return {};
                } else for(std::size_t tap=0;tap<grid.taps;++tap)measure(tap);
                for(std::size_t tap=0;tap<grid.taps;++tap) {
                    if(workspaces[tap]>per_word_bound)return SsbPublicPresence::unscored;
                    const auto& score=scores[tap];
                    if(!score)return stop.stop_requested()?std::nullopt:
                        std::optional(SsbPublicPresence::unscored);
                    // Keep this independent of the coherence winner: a weaker
                    // correlation can have the amplitude of a strong fragment.
                    if(score->measures.strong)return SsbPublicPresence::present;
                    if(!score->measures.informative)return SsbPublicPresence::no_detection;
                    if(!best||score->measures.squared_coherence>best->measures.squared_coherence)
                        best=score;
                }
            }
            if(!best)return SsbPublicPresence::unscored;
            const auto& m=best->measures;
            projections[index]={m.centers,m.raw_template_energy,m.projected_template_energy,
                m.projected_input_energy,best->cross};
        }
        for(const auto unit:ssb_quiet_units(word_count)) {
            const auto result=classify_ssb_quiet_unit(std::span(projections).subspan(unit.first,unit.end-unit.first),
                exact_zero,noise_power,diagnostics);
            if(diagnostics)diagnostics->workspace_bytes=workspace_bound;
            if(result!=SsbPublicPresence::absent)return result;
        }
        return SsbPublicPresence::absent;
    } catch(const std::length_error&) {
        return SsbPublicPresence::unscored;
    } catch(const std::bad_alloc&) {
        return SsbPublicPresence::unscored;
    }
}

std::size_t SsbLocalFir::maximum_observation_centers() const noexcept { return impl_->observation_bound; }
double SsbLocalFir::reference_power() const noexcept { return impl_->signal_power; }
std::pair<double,std::size_t> SsbLocalFir::path_support() const noexcept {
    return {impl_->nominal.first_delay,impl_->nominal.taps};
}
bool SsbLocalFir::supports_joint_markers() const noexcept {return impl_->joint_marker_supported;}
void SsbLocalFir::set_work_pool(std::shared_ptr<SsbWorkPool> workers) noexcept {impl_->workers=std::move(workers);}
std::size_t SsbLocalFir::quiet_word_workspace_bound() const {
    const auto& p=*impl_;
    const auto centers_per_symbol=p.profile.sample_rate/
        (p.profile.symbol_rate*p.geometry.stride*(1.-maximum_clock));
    const auto support=std::max(p.pulse.support_symbols(maximum_clock),p.pulse.support_symbols(-maximum_clock));
    const auto symbols=p.joint_marker_supported?p.schedule.pilot_count:
        std::max(p.schedule.pilot_count,(p.schedule.marker_span+1)/2);
    const auto rows=static_cast<std::size_t>(std::ceil(symbols*centers_per_symbol))+2;
    const auto columns=static_cast<std::size_t>(std::ceil(symbols+2*support+.5*(max_taps-1)))+4;
    if(rows>max_window_centers||columns>SsbChannelModel::maximum_row_symbols)
        throw std::length_error("Fast SSB quiet word exceeds its native workspace geometry");
    const auto basis=rows*(2*(columns-1)+max_taps)*sizeof(SsbPulseKernelValue);
    const auto designs=2*rows*columns*sizeof(C); // Input plus possible dual transpose.
    const auto factor=sizeof(HermitianBand)+columns*columns*sizeof(C);
    const auto gram=columns*(columns+1)*sizeof(double)+2*SsbChannelModel::maximum_row_symbols*sizeof(double)+
        2*rows*columns*sizeof(double)+2*columns*sizeof(std::array<std::size_t,2>);
    const auto vectors=(4*rows+4*columns)*sizeof(C)+coefficient_row_workspace+2*sizeof(Bridge)+sizeof(WordScore);
    return basis+designs+factor+gram+vectors;
}

std::size_t SsbLocalFir::shared_workspace_bound() const {
    const auto& p=*impl_;
    const auto cache=p.pulse.cache_storage_bound(maximum_clock);
    // Future retained timing/feedback windows and all distinct local pulse
    // caches are independent of received lengths and data contents.
    const auto history=(clock_context_count+1)*p.observation_bound*sizeof(C);
    // Saved carried grids can each own a different cache, alongside the
    // nominal/committed/base grids and the current winning/trial grids.
    // Public timing/family scoring can retain one bounded carrier-centered
    // observation copy. The baseline carrier cache, rate-trial carrier cache
    // and DATA-coordinate replacement cache can coexist during refinement.
    // Reserve these separately from the older protected-feedback cache bound.
    const auto public_timing=max_interval_centers*sizeof(C)+3*cache.retained+cache.temporary+
        (routing_fit_groups+1)*sizeof(Knot)+sizeof(SsbLocalFirHoldout)+4*sizeof(double);
    const auto tracking=history+(clock_context_count+8)*cache.retained+cache.temporary+public_timing;
    // Helpers remain alive during serial pilot fitting, DATA demapping and
    // protected feedback. Bound those larger windows too, rather than using
    // the shorter quiet-word lane bound as a substitute for their storage.
    constexpr auto serial_rows=max_window_centers;
    constexpr auto serial_columns=SsbChannelModel::maximum_row_symbols;
    constexpr auto serial_lattice=2*(serial_columns-1)+max_taps;
    const auto serial_basis=serial_rows*serial_lattice*sizeof(SsbPulseKernelValue);
    const auto serial_designs=2*serial_rows*serial_columns*sizeof(C);
    const auto serial_factor=2*serial_columns*serial_columns*sizeof(C)+sizeof(HermitianBand);
    const auto serial_gram=serial_columns*(serial_columns+1)*sizeof(double)+2*serial_columns*sizeof(double)+
        2*serial_rows*serial_columns*sizeof(double)+2*serial_columns*sizeof(std::array<std::size_t,2>);
    // Fit targets, gain/rate features, inverse and solve vectors, and public
    // labels all coexist with at most one Basis/Projection. Sum their maxima.
    const auto serial_vectors=2*(2*max_taps+6)*(serial_rows+serial_columns)*sizeof(C)+
        serial_columns*(sizeof(std::optional<C>)+sizeof(int))+coefficient_row_workspace;
    const auto serial_frames=p.schedule.data_symbols*(sizeof(Group)+sizeof(Knot))+sizeof(SsbLocalFirProposal);
    const auto serial=serial_basis+serial_designs+serial_factor+serial_gram+serial_vectors+serial_frames;
    if(!p.joint_marker_supported)return tracking+serial;
    const auto centers_per_symbol=p.profile.sample_rate/
        (p.profile.symbol_rate*p.geometry.stride*(1.-maximum_clock));
    const auto support=std::max(p.pulse.support_symbols(maximum_clock),p.pulse.support_symbols(-maximum_clock));
    const auto rows=static_cast<std::size_t>(std::ceil(p.schedule.marker_span*centers_per_symbol))+2;
    const auto sources=static_cast<std::size_t>(std::ceil(p.schedule.marker_span+2*support+.5*(max_taps-1)))+4;
    if(rows>max_window_centers||sources>512)
        throw std::length_error("Fast SSB marker exceeds its shared workspace geometry");
    const auto lattice=2*(sources-1)+max_taps;
    const auto nuisance=2*lattice,channel=2*max_taps;
    const auto qr=[&](std::size_t columns) {
        return rows*(columns+std::min(rows,columns))*sizeof(C)+
            columns*(sizeof(double)+sizeof(QuietSpan)+sizeof(std::size_t))+
            std::min(rows,columns)*(sizeof(QuietSpan)+sizeof(std::vector<C>));
    };
    // Sum all QR preparation peaks conservatively, even though their input
    // design buffers retire at different times. Include projected/raw banks,
    // Gram and target vectors, label/index metadata, and covariance receipts.
    const auto marker=qr(nuisance)+2*qr(channel)+rows*channel*sizeof(C)+channel*channel*sizeof(C)+
        2*rows*sizeof(C)+lattice*(sizeof(SsbPulseKernelValue)+sizeof(std::size_t)+sizeof(bool))+
        sources*sizeof(std::optional<C>)+(std::min(rows,nuisance)+channel)*sizeof(double)+
        p.marker_noise_lags.capacity()*sizeof(C)+cache.retained+cache.temporary;
    return marker+tracking+serial;
}

std::optional<SsbMarkerNullEvidence> SsbLocalFir::marker_null_evidence(SsbAcquisitionView view,
    std::uint64_t ordinal,std::stop_token stop) const {
    const auto& p=*impl_;
    const auto frame=p.frame(ordinal);
    const auto marker=p.schedule.marker_symbols(ordinal);
    if(!p.joint_marker_supported||marker<128||stop.stop_requested())return {};
    if(p.marker_null_cache && p.marker_null_cache->first==ordinal) {
        if(!observed(view,p.marker_null_cache->second.range,p.geometry.stride))return {};
        return p.marker_null_cache->second;
    }
    const auto& grid=p.committed.grid;
    const auto marker_pulse=p.pulse.make_cache(grid.clock,p.marker_frequency_center,stop);
    const auto range=p.geometry.range(grid,frame.first,frame.first+marker);
    const auto input=observed(view,range,p.geometry.stride);
    if(!input||input->empty()||input->size()>max_window_centers)return {};
    if(std::ranges::all_of(*input,[](C value){return value==C{};})) {
        SsbMarkerNullEvidence zero{range};zero.joint_fraction=0.;zero.observable=true;
        zero.noise_reference_fraction=0.;zero.retained_noise_fraction=1.;zero.normalized_excess=0.;
        p.marker_null_cache={{ordinal,zero}};return zero;
    }
    SsbMarkerNullEvidence invalid{range};
    if(!std::ranges::all_of(*input,[](C value){return finite(value);}))return invalid;
    const auto input_energy=power(*input);
    if(!std::isfinite(input_energy)||input_energy<=std::numeric_limits<double>::min()*input->size())return invalid;
    const auto first_tick=p.geometry.relative(range.first);
    const auto last_tick=first_tick+(input->size()-1)*p.geometry.stride;
    const auto first_center=p.geometry.symbol(grid,first_tick);
    const auto last_center=p.geometry.symbol(grid,last_tick);
    const auto first_symbol=std::max(0.,std::ceil(first_center-.5*(grid.taps-1)-marker_pulse.support_symbols()));
    const auto last_symbol=std::floor(last_center+marker_pulse.support_symbols())+1.;
    if(last_symbol<=first_symbol||last_symbol-first_symbol>512)return {};
    const auto sources=static_cast<std::size_t>(last_symbol-first_symbol);
    const auto lattice=2*(sources-1)+grid.taps;
    const auto public_symbol=[&](std::size_t symbol)->std::optional<C> {
        if(auto startup=p.startup(symbol))return startup;
        auto candidate=frame;
        if(symbol<candidate.first) {
            if(!ordinal)return {};
            candidate=p.frame(ordinal-1);
        } else if(symbol>=candidate.end)candidate=p.frame(ordinal+1);
        if(symbol<candidate.first||symbol>=candidate.end)return {};
        const auto position=p.schedule.position(candidate.ordinal,symbol-candidate.first);
        if(position.kind==SingleCarrierSchedule::Kind::data)return {};
        return position.known_value;
    };
    std::vector<std::optional<C>> labels(sources);
    std::vector<bool> used(lattice);
    for(std::size_t k=0;k<sources;++k) {
        labels[k]=public_symbol(static_cast<std::size_t>(first_symbol)+k);
        if(!labels[k])for(std::size_t a=0;a<grid.taps;++a)used[2*k+a]=true;
    }
    std::vector<std::size_t> nuisance_indices;
    for(std::size_t k=0;k<lattice;++k)if(used[k])nuisance_indices.push_back(k);
    const auto rows=input->size(),nuisance_count=2*nuisance_indices.size(),channel_count=2*grid.taps;
    std::vector<C> nuisance(rows*nuisance_count),signal(rows*channel_count);
    std::vector<SsbPulseKernelValue> kernels(lattice);
    const auto scale=double(rows*p.geometry.stride),center=.5*(first_tick+last_tick);
    for(std::size_t row=0;row<rows;++row) {
        if(row%16==0&&stop.stop_requested())return {};
        const auto tick=first_tick+row*p.geometry.stride;
        const auto x=(tick-center)/scale;
        marker_pulse.half_lattice_values(p.geometry.symbol(grid,tick)-first_symbol,kernels);
        for(std::size_t j=0;j<nuisance_indices.size();++j) {
            const auto& term=kernels[nuisance_indices[j]];
            nuisance[j*rows+row]=term.value;
            nuisance[(j+nuisance_indices.size())*rows+row]=x*term.value-term.moment/scale;
        }
        for(std::size_t k=0;k<sources;++k)if(labels[k])for(std::size_t a=0;a<grid.taps;++a) {
            const auto& term=kernels[2*k+a];
            signal[a*rows+row]+=*labels[k]*term.value;
            signal[(a+grid.taps)*rows+row]+=*labels[k]*(x*term.value-term.moment/scale);
        }
    }
#ifdef DATAPUMP_FAST_APPRAISAL_MARKER_MATRICES
    // Reproduce theoretical matrices from the canonical builder without an
    // operating callback, copied DSP implementation, or retained bulk capture.
    DATAPUMP_FAST_APPRAISAL_MARKER_MATRICES(nuisance,signal,rows,nuisance_count,channel_count,
        p.profile,p.geometry,grid,range,first_tick,center,scale);
#endif
    auto unknown=quiet_space(std::move(nuisance),rows,nuisance_count,stop,p.workers.get());
    auto raw=quiet_space(std::move(signal),rows,channel_count,stop,p.workers.get());
    if(!unknown||!raw||stop.stop_requested())return {};
    SsbMarkerNullEvidence result{range};
    result.nuisance_rank=unknown->columns.size();
    result.channel_rank=raw->columns.size();
    result.workspace_bytes=unknown->workspace+raw->workspace+kernels.capacity()*sizeof(SsbPulseKernelValue)+marker_pulse.workspace_bytes();
    if(raw->columns.size()!=channel_count) {p.marker_null_cache={{ordinal,result}};return result;}
    std::vector<C> projected(rows*channel_count),gram(channel_count*channel_count);
    for(std::size_t a=0;a<channel_count;++a) {
        const auto column=unknown->eliminate(raw->columns[a]);
        std::copy(column.begin(),column.end(),projected.begin()+static_cast<std::ptrdiff_t>(a*rows));
        for(std::size_t b=0;b<=a;++b) {
            const auto dot=inner(column,std::span(projected).subspan(b*rows,rows));
            gram[a*channel_count+b]=dot;gram[b*channel_count+a]=std::conj(dot);
        }
    }
    result.minimum_retained_fraction=quiet_minimum_eigenvalue(std::move(gram),channel_count);
    // This floor guards numerical loss of a direction, not channel sensitivity.
    if(result.minimum_retained_fraction<64.*std::numeric_limits<double>::epsilon()) {
        p.marker_null_cache={{ordinal,result}};return result;
    }
    auto known=quiet_space(std::move(projected),rows,channel_count,stop,p.workers.get());
    if(!known||known->columns.size()!=channel_count) {p.marker_null_cache={{ordinal,result}};return result;}
    auto covariance=p.marker_noise_lags;
    for(std::size_t lag=1;lag<covariance.size();++lag)covariance[lag]*=std::polar(1.,2.*std::numbers::pi*
        std::remainder(p.marker_frequency_center*double(lag*p.geometry.stride)/p.profile.sample_rate,1.));
    const auto trace=[&](const QuietSpace& space)->std::optional<double> {
        std::vector<double> energies(space.columns.size(),std::numeric_limits<double>::quiet_NaN());
        const auto measure=[&](std::size_t i) {
            const auto range=space.spans[i];
            // The frontend covariance is stationary on this native lattice;
            // exact zero padding contributes no quadratic-form terms.
            if(const auto energy=ssb_noise_covariance_energy(std::span(space.columns[i]).subspan(
                range.first,range.past_last-range.first),covariance,stop))energies[i]=*energy;
        };
        if(p.workers) {
            if(!p.workers->for_each(energies.size(),measure,stop))return {};
        } else for(std::size_t i=0;i<energies.size();++i)measure(i);
        double total=0.;
        // Preserve the serial final sum, independent of callback scheduling.
        for(const auto energy:energies) {
            if(!std::isfinite(energy)||energy<0.)return {};
            total+=energy;
        }
        return std::isfinite(total)?std::optional(total):std::nullopt;
    };
    const auto nuisance_noise=trace(*unknown),known_noise=trace(*known);
    result.workspace_bytes+=known->workspace+covariance.capacity()*sizeof(C)+rows*channel_count*sizeof(C)+
        std::max(unknown->columns.size(),known->columns.size())*sizeof(double);
    if(stop.stop_requested())return {};
    const auto remaining=nuisance_noise?double(rows)-*nuisance_noise:0.;
    const auto numerical_floor=128.*std::numeric_limits<double>::epsilon()*rows;
    if(!known_noise||*known_noise<=numerical_floor||!std::isfinite(remaining)||remaining<=numerical_floor) {
        p.marker_null_cache={{ordinal,result}};return result;
    }
    result.noise_reference_fraction=*known_noise/remaining;
    result.retained_noise_fraction=remaining/rows;
    if(!std::isfinite(result.noise_reference_fraction)||result.noise_reference_fraction<=0.||
       result.noise_reference_fraction>=1.-128.*std::numeric_limits<double>::epsilon()) {
        p.marker_null_cache={{ordinal,result}};return result;
    }
    std::vector<C> rotated(input->begin(),input->end());
    for(std::size_t row=0;row<rows;++row)rotated[row]*=std::polar(1.,-2.*std::numbers::pi*
        std::remainder(p.marker_frequency_center*(first_tick+row*p.geometry.stride)/p.profile.sample_rate,1.));
    const auto target=unknown->eliminate(rotated);
    const auto energy=power(target);
    if(!std::ranges::all_of(target,[](C value){return finite(value);})||!std::isfinite(energy)||
       energy<=128.*std::numeric_limits<double>::epsilon()*input_energy) {
        p.marker_null_cache={{ordinal,result}};return result;
    }
    double fitted=0.;
    for(const auto& column:known->columns)fitted+=std::norm(inner(column,target));
    const auto fraction=fitted/energy;
    if(!std::isfinite(fitted)||fitted<0.||!std::isfinite(fraction)||fraction<0.) {
        p.marker_null_cache={{ordinal,result}};return result;
    }
    result.joint_fraction=std::clamp(fraction,0.,1.);
    result.normalized_excess=result.joint_fraction<1.?
        (result.joint_fraction-result.noise_reference_fraction)/(1.-result.joint_fraction):
        std::numeric_limits<double>::infinity();
    result.observable=true;
    result.workspace_bytes+=target.capacity()*sizeof(C);
    p.marker_null_cache={{ordinal,result}};
    return result;
}

void SsbLocalFir::synchronize_quiet_timing(const SsbChannelModel& model,std::stop_token stop) {
    auto& p=*impl_;
    if(model.reference_tick()!=p.geometry.reference)throw std::invalid_argument("Fast quiet model timing reference mismatch");
    auto& grid=p.committed.grid;
    if(grid.clock!=model.clock())grid.pulse=std::make_shared<const SsbPulseCache>(p.pulse.make_cache(model.clock(),0.,stop));
    grid.clock=model.clock();grid.offset=model.adjustment().clock_offset;grid.observation_delay=0.;
    if(!model.atoms().empty())p.marker_frequency_center=std::ranges::max_element(model.atoms(),{},
        [](const auto& atom){return std::norm(atom.gain);})->frequency_hz;
    p.marker_null_cache.reset();
}

std::size_t SsbLocalFir::workspace_bytes() const noexcept {
    const auto& p = *impl_;
    auto bytes = sizeof(Impl) + p.pulse.workspace_bytes() +
        p.acquisition.capacity() * sizeof(SsbAcquisitionAtom)+p.marker_noise_lags.capacity()*sizeof(C);
    std::array<const SsbPulseCache*,clock_context_count+4> caches{};
    std::size_t cache_count=0;
    const auto note_cache=[&](const Grid& grid) {
        const auto* cache=grid.pulse.get();
        if(cache&&std::find(caches.begin(),caches.begin()+cache_count,cache)==caches.begin()+cache_count) {
            caches[cache_count++]=cache;
            bytes+=cache->workspace_bytes();
        }
    };
    note_cache(p.nominal);note_cache(p.committed.grid);
    if (p.feedback) {
        note_cache(p.feedback->base);
        for (const auto& window : p.feedback->windows)
            if (window) {bytes += window->samples.capacity() * sizeof(C);note_cache(window->carried_grid);}
        if (p.feedback->tail) {bytes += p.feedback->tail->samples.capacity() * sizeof(C);note_cache(p.feedback->tail->carried_grid);}
    }
    return bytes;
}

std::optional<SsbPublicTimingAnchor> SsbLocalFir::public_timing_anchor() const noexcept {
    return impl_->public_anchor;
}

std::optional<SsbPublicTimingRefinement> SsbLocalFir::refine_public_timing(SsbAcquisitionView view,
    std::uint64_t ordinal,double admitted_clock,std::stop_token stop) {
    auto& p=*impl_;
    if(stop.stop_requested())return {};
    if(!std::isfinite(admitted_clock)||admitted_clock<0.||admitted_clock>maximum_clock)
        throw std::invalid_argument("Invalid Fast public timing clock envelope");
    auto f=p.frame(ordinal);
    const auto marker_symbols=p.schedule.marker_symbols(ordinal);
    const bool marker_routing=marker_symbols>=(timing_marker_words.back()+1)*p.schedule.pilot_count;
    if(marker_routing) {
        f.groups.clear();f.groups.reserve(routing_fit_groups);
        for(std::size_t i=0;i<routing_fit_groups;++i) {
            const auto first=f.first+timing_marker_words[i]*p.schedule.pilot_count;
            f.groups.push_back({first,first,first+p.schedule.pilot_count});
        }
    }
    const auto raw_grid=p.committed.grid;
    const auto aperture=p.routing_aperture(raw_grid,f);
    // Geometry eligibility is only a size bound. Require the actual fixed
    // FIR-disjoint fit apertures to supply a knot on both sides of each
    // held-out word. A missing later knot is unavailable public evidence,
    // never a negative public score. Rows beyond a short marker are allowed:
    // make_basis/make_labels retain every neighboring unknown source column.
    for(const auto index:routing_words) {
        if(index>=f.groups.size())return {};
        const auto middle=f.groups[index].pilot+f.groups[index].end;
        bool before=false,after=false;
        for(std::size_t i=0;i<aperture.fit.size();++i)if(aperture.fit[i]) {
            const auto fit_middle=f.groups[i].pilot+f.groups[i].end;
            before|=fit_middle<middle;after|=fit_middle>middle;
        }
        if(!before||!after)return {};
    }
    if(!observed(view,aperture.all,p.geometry.stride))return {};
    if(p.public_timing_cache&&p.public_timing_cache->first==ordinal)return p.public_timing_cache->second;
    SsbPublicTimingRefinement result;
    result.clock_ratio=raw_grid.clock;
    std::size_t carrier_workspace=0,active_rate_cache=0;
    const auto complete=[&]() -> std::optional<SsbPublicTimingRefinement> {
        result.workspace_bytes+=carrier_workspace;
        p.public_timing_cache={{ordinal,result}};return result;
    };
    const auto input=observed(view,aperture.all,p.geometry.stride);
    auto fit_view=SsbAcquisitionView{aperture.all.first,p.geometry.stride,*input};
    std::vector<C> centered;
    auto carrier_pulse=raw_grid.pulse;
    const auto carrier_frequency=p.marker_frequency_center;
    if(carrier_frequency!=0.) {
        auto rotated=center_public_samples(fit_view,p.geometry.reference,carrier_frequency,p.profile.sample_rate,stop);
        if(!rotated)return {};
        centered=std::move(*rotated);fit_view.samples=centered;
        const auto cache=p.pulse.cache_storage_bound(raw_grid.clock);
        carrier_workspace=centered.capacity()*sizeof(C)+cache.retained;
        result.workspace_bytes=cache.temporary;
        try {carrier_pulse=std::make_shared<const SsbPulseCache>(
            p.pulse.make_cache(raw_grid.clock,carrier_frequency,stop));}
        catch(const std::runtime_error&) {if(stop.stop_requested())return {};throw;}
    }
    constexpr std::size_t maximum_trials=256;
    const auto anchor_tick=aperture.score.back().first+
        (aperture.score.back().past_last-aperture.score.back().first)/2/p.geometry.stride*p.geometry.stride;
    const auto relative_anchor=p.geometry.relative(anchor_tick);
    const auto predicted=p.geometry.symbol(raw_grid,relative_anchor);
    const auto old_tick=p.public_anchor?p.public_anchor->input_tick:p.acquisition_public_tick;
    const auto old_coordinate=p.public_anchor?p.public_anchor->source_coordinate:p.acquisition_public_coordinate;
    const auto initial_width=p.public_anchor?p.public_anchor->half_width_symbols:1.;
    const auto dt=p.geometry.relative(anchor_tick)-p.geometry.relative(old_tick);
    const auto center=old_coordinate+p.geometry.beta*dt-predicted;
    const auto width=initial_width+p.geometry.beta*admitted_clock*std::abs(dt);
    auto low=std::min(-1.,center-width),high=std::max(1.,center+width);
    std::size_t evaluated=0;
    const auto evaluate=[&](const Grid& candidate)->std::optional<SsbLocalFirHoldout> {
        if(evaluated++>=maximum_trials) {result.exhausted=true;return {};}
        auto grid=candidate;
        if(grid.clock==raw_grid.clock)grid.pulse=carrier_pulse;
        std::size_t scratch=0;
        bool seeded_first_group=false;
        auto prior=p.committed.knot;
        if(carrier_frequency!=0.) {
            const auto rotation=std::polar(1.,-2.*std::numbers::pi*
                std::remainder(carrier_frequency*prior.tick/p.profile.sample_rate,1.));
            for(auto& gain:prior.gains)gain*=rotation;
        }
        if(!p.last_present) {
            const auto first=f.groups.front().pilot;
            const auto end=first+p.schedule.pilot_count;
            auto seed_rows=p.geometry.range(raw_grid,first-pilot_margin,end+pilot_margin);
            const auto independent=ssb_disjoint_fit_centers(seed_rows,aperture.score,p.geometry.stride,p.geometry.fir_radius);
            if(!independent)return {};
            const auto basis=make_basis(p.geometry,grid,fit_view,*independent,stop);
            if(!basis)return {};
            const auto labels=make_labels(*basis,[&](std::size_t symbol)->std::optional<C> {
                if(auto startup=p.startup(symbol))return startup;
                if(symbol<f.first||symbol>=f.end)return {};
                const auto position=p.schedule.position(ordinal,symbol-f.first);
                return position.kind==SingleCarrierSchedule::Kind::data?std::nullopt:std::optional(position.known_value);
            });
            const auto tick=p.geometry.tick(grid,.5*(first+end-1));
            prior={tick-(p.schedule.pilot_count+p.schedule.pilot_stride)/p.geometry.beta,{}};
            for(const auto& atom:p.acquisition) {
                const auto a=std::llround((atom.delay_ticks-grid.first_delay)*2.*p.geometry.beta);
                if(a>=0&&a<static_cast<long long>(grid.taps))prior.gains[std::size_t(a)]+=atom.gain*
                    std::polar(1.,2.*std::numbers::pi*std::remainder(
                        (atom.frequency_hz-carrier_frequency)*prior.tick/p.profile.sample_rate,1.));
            }
            const auto seeded=fit_word(*basis,labels,prior,tick,p.ridge,stop);
            if(!seeded)return {};
            scratch=std::max(scratch,seeded->workspace);
            prior=seeded->knot;
            seeded_first_group=true;
        }
        std::vector<Knot> states{prior};states.reserve(routing_fit_groups+1);
        for(std::size_t i=0;i<aperture.fit.size();++i)if(aperture.fit[i]&&!(seeded_first_group&&i==0)) {
            const auto next=p.fit_pilot(grid,fit_view,f,f.groups[i],states.back(),stop,scratch,aperture.fit[i]);
            if(!next)return {};
            states.push_back(*next);
        }
        const auto score=[&](std::size_t i) {
            return p.heldout_score(grid,raw_grid,fit_view,f,states,std::span(routing_words).subspan(i,1),
                stop,scratch,std::span(aperture.score).subspan(i,1));
        };
        const auto selection=score(0),validation=score(1);
        if(!selection||!validation)return {};
        result.workspace_bytes=std::max(result.workspace_bytes,
            scratch+states.capacity()*sizeof(Knot)+active_rate_cache);
        return SsbLocalFirHoldout{selection->nmse(),validation->nmse(),0,
            (selection->error+validation->error)/(selection->power+validation->power),
            selection->present_words==1,validation->present_words==1};
    };
    const auto baseline=evaluate(raw_grid);
    SsbLocalFirHoldout best_fit{};
    double best_phase=0.;
    bool have_best=false;
    double compatible_low=std::numeric_limits<double>::infinity(),compatible_high=-compatible_low;
    double mesh=0.;bool bounded=false;
    for(unsigned expansion=0;expansion<4&&!stop.stop_requested();++expansion) {
        mesh=high-low<=4.?1./16.:1./8.;
        if(!std::isfinite(low)||!std::isfinite(high)||high<=low||high-low>16.) {
            result.exhausted=true;return complete();
        }
        const auto count=static_cast<std::size_t>(std::ceil((high-low)/mesh))+1;
        if(count>129||evaluated+count>maximum_trials) {
            result.exhausted=true;return complete();
        }
        mesh=(high-low)/(count-1);
        bool boundary=false;compatible_low=std::numeric_limits<double>::infinity();compatible_high=-compatible_low;
        best_fit={};best_phase=0.;have_best=false;
        // An asymmetric endpoint mesh need not land on zero. The separately
        // evaluated current geometry remains a selection/compatibility control.
        if(baseline&&baseline->admission_present&&std::isfinite(baseline->admission_nmse)) {
            best_fit=*baseline;have_best=true;
        }
        if(baseline&&baseline->accepts())compatible_low=compatible_high=0.;
        for(std::size_t i=0;i<count;++i) {
            const auto phase=low+(high-low)*double(i)/double(count-1);
            auto grid=raw_grid;grid.offset+=phase/p.geometry.beta;
            auto fit=std::abs(phase)<1e-12?baseline:evaluate(grid);
            if(stop.stop_requested())return {};
            if(fit&&fit->admission_present&&std::isfinite(fit->admission_nmse)&&
               (!have_best||fit->admission_nmse<best_fit.admission_nmse)) {
                best_fit=*fit;best_phase=phase;have_best=true;
            }
            if(fit&&fit->accepts()) {
                compatible_low=std::min(compatible_low,phase);compatible_high=std::max(compatible_high,phase);
                boundary|=i==0||i+1==count;
            }
        }
        if(!boundary) {bounded=true;break;}
        low-=1.;high+=1.;
    }
    if(!bounded) {result.exhausted=true;return complete();}
    const bool baseline_present=baseline&&baseline->accepts();
    const bool selected_present=have_best&&best_fit.accepts();
    if(!baseline_present&&!selected_present)return complete();
    if(!std::isfinite(compatible_low)||!std::isfinite(compatible_high)||compatible_high<compatible_low) {
        result.exhausted=true;return complete();
    }
    result.present=true;result.verified_public_range=aperture.score.back();
    auto selected=raw_grid;
    if(selected_present&&std::abs(best_phase)>1e-12&&(!baseline_present||
        (best_fit.admission_nmse<=.98*baseline->admission_nmse&&
         best_fit.prospective_nmse<=.98*baseline->prospective_nmse)))
        selected.offset+=best_phase/p.geometry.beta;
    // Keep the hull of every compatible public hypothesis, not just the winner.
    // The mesh/interpolation allowance is an engineering qualification margin;
    // callers retain the full admitted clock envelope for later absence tests.
    const auto margin=.5*mesh+1./SsbPulseCache::samples_per_symbol+
        p.geometry.beta*(admitted_clock+std::abs(raw_grid.clock))*
        double(aperture.score.back().past_last-aperture.score.back().first)*.5;
    SsbPublicTimingAnchor anchor{anchor_tick,predicted+.5*(compatible_low+compatible_high),
        .5*(compatible_high-compatible_low)+margin};
    const auto& oldest=p.public_timing_history[p.public_timing_count< p.public_timing_history.size()?0:p.public_timing_next];
    if(p.public_timing_count>=3&&anchor.input_tick>oldest.input_tick&&evaluated+2<=maximum_trials) {
        const auto elapsed=double(anchor.input_tick-oldest.input_tick);
        const auto rate=(anchor.source_coordinate-oldest.source_coordinate)/(p.geometry.beta*elapsed)-1.;
        if(std::isfinite(rate)&&std::abs(rate)<=admitted_clock) {
            auto rate_grid=selected;
            rate_grid.clock=std::clamp(rate,selected.clock-50e-6,selected.clock+50e-6);
            rate_grid.offset+=(selected.clock-rate_grid.clock)*relative_anchor;
            if(rate_grid.clock!=selected.clock) {
                const auto cache=p.pulse.cache_storage_bound(rate_grid.clock);
                result.workspace_bytes=std::max(result.workspace_bytes,cache.retained+cache.temporary);
                try {rate_grid.pulse=std::make_shared<const SsbPulseCache>(p.pulse.make_cache(rate_grid.clock,carrier_frequency,stop));}
                catch(const std::runtime_error&) {if(stop.stop_requested())return {};throw;}
                active_rate_cache=cache.retained;
                const auto receipt=evaluate(rate_grid);
                if(stop.stop_requested())return {};
                const auto phase_receipt=evaluate(selected);
                if(receipt&&phase_receipt&&receipt->accepts()&&
                    receipt->admission_nmse<=1.01*phase_receipt->admission_nmse&&
                    receipt->prospective_nmse<=1.01*phase_receipt->prospective_nmse) {
                    selected=std::move(rate_grid);result.rate_changed=true;
                }
                active_rate_cache=0;
            }
        }
    }
    result.geometry_changed=selected.clock!=raw_grid.clock||selected.offset!=raw_grid.offset;
    if(result.geometry_changed) {
        // Timing proposals were scored after carrier removal. DATA retains
        // its original input coordinates and zero-offset pulse cache.
        if(selected.clock!=raw_grid.clock&&carrier_frequency!=0.) {
            const auto cache=p.pulse.cache_storage_bound(selected.clock);
            result.workspace_bytes=std::max(result.workspace_bytes,2*cache.retained+cache.temporary);
            try {selected.pulse=std::make_shared<const SsbPulseCache>(p.pulse.make_cache(selected.clock,0.,stop));}
            catch(const std::runtime_error&) {if(stop.stop_requested())return {};throw;}
        }
        p.committed.grid=std::move(selected);p.marker_null_cache.reset();++p.revision;
    }
    result.clock_ratio=p.committed.grid.clock;
    p.public_anchor=anchor;
    p.public_timing_history[p.public_timing_next]=anchor;
    p.public_timing_next=(p.public_timing_next+1)%p.public_timing_history.size();
    p.public_timing_count=std::min(p.public_timing_count+1,p.public_timing_history.size());
    return complete();
}

std::optional<SsbLocalFirHoldout> SsbLocalFir::public_holdout(SsbAcquisitionView view, std::uint64_t ordinal,
    std::stop_token stop) const {
    const auto& p = *impl_;
    const auto f = p.frame(ordinal);
    if (stop.stop_requested()) return {};
    std::size_t workspace = 0;
    auto state = p.committed;
    const auto aperture = p.routing_aperture(state.grid, f);
    if (!observed(view, aperture.all, p.geometry.stride)) return {};
    if (!p.last_present) {
        if (ordinal != 0) return {};
        const auto seed = p.seed(view, stop, workspace);
        if (!seed) return {};
        state.knot = *seed;
    }
    std::vector<Knot> fitted{state.knot};
    for (std::size_t i = 0; i < aperture.fit.size(); ++i) {
        if (!aperture.fit[i]) continue;
        const auto next = p.fit_pilot(state.grid, view, f, f.groups[i], fitted.back(), stop, workspace, aperture.fit[i]);
        if (!next) return {};
        fitted.push_back(*next);
    }
    const auto score = [&](std::size_t i) {
        return p.heldout_score(state.grid, state.grid, view, f, fitted, std::span(routing_words).subspan(i, 1),
            stop, workspace, std::span(aperture.score).subspan(i, 1));
    };
    const auto admission = score(0);
    const auto prospective = score(1);
    if (!admission || !prospective) return {};
    const auto pooled = (admission->error + prospective->error) / (admission->power + prospective->power);
    return SsbLocalFirHoldout{admission->nmse(), prospective->nmse(),
        workspace + fitted.capacity() * sizeof(Knot), pooled,
        admission->present_words == 1, prospective->present_words == 1};
}

std::optional<SsbLocalFirEvidence> SsbLocalFir::estimate(SsbAcquisitionView view, std::uint64_t ordinal,
    std::stop_token stop, std::optional<double> noise_power, SsbDisplayPoints* display) const {
    if(impl_->quiet_only)throw std::logic_error("Fast quiet-only FIR cannot decode DATA");
    if (stop.stop_requested()) return {};
    if (noise_power && (!std::isfinite(*noise_power) || *noise_power < 0.))
        throw std::invalid_argument("Invalid Fast SSB FIR noise estimate");
    const auto& p = *impl_;
    const auto f = p.frame(ordinal);
    auto state = p.committed;
    const auto& grid = state.grid;
    if (!observed(view, p.required(grid, f), p.geometry.stride)) return {};
    SsbLocalFirEvidence out;
    out.ordinal = ordinal;
    const auto sampled = periodic_indices(f.groups.size());
    const auto noise = noise_power.value_or(0.);
    if (noise_power && ordinal) {
        const bool candidate = std::ranges::any_of(sampled, [&](std::size_t i) {
            const auto& g = f.groups[i];
            const auto y = observed(view, p.geometry.range(grid, g.pilot, g.end), p.geometry.stride);
            return y && power(*y) > 8. * noise * y->size();
        });
        if (!candidate) return out;
    }
    if (!p.last_present) {
        if (ordinal) return {};
        const auto seed = p.seed(view, stop, out.workspace_bytes);
        if (!seed) return {};
        state.knot = *seed;
    }
    std::vector<Knot> knots{state.knot};
    knots.reserve(f.groups.size() + 1);
    unsigned predicted = 0;
    for (std::size_t i = 0; i < f.groups.size(); ++i) {
        const auto& g = f.groups[i];
        if (std::ranges::find(sampled, i) != sampled.end()) {
            const auto score = p.predict(grid, view, f, g, knots.back(), noise, stop, out.workspace_bytes);
            if (!score) return {};
            predicted += score->present;
            out.presence.coherence += score->measures.squared_coherence / sampled.size();
            out.presence.amplitude += score->measures.amplitude / sampled.size();
            out.presence.projected_power += score->measures.projected_input_energy /
                (score->measures.centers * sampled.size());
        }
        const auto next = p.fit_pilot(grid, view, f, g, knots.back(), stop, out.workspace_bytes);
        if (!next) return {};
        knots.push_back(*next);
    }
    if (predicted < 2) return out;
    out.presence.present = true;

    const auto future = p.frame(ordinal + 1);
    const auto next = p.predict(grid, view, future, future.groups.front(), knots.back(), noise, stop,
        out.workspace_bytes);
    if (!next) return {};
    const auto previous = p.last_present && *p.last_present + 1 == ordinal ?
        std::optional(p.frame(ordinal - 1)) : std::nullopt;
    double floor = p.calibration;
    const auto floor_guard = ssb_demapper_variance_guard(p.profile.constellation);
    std::size_t pilots = 0;
    for (std::size_t i = 0; i < f.groups.size(); ++i) {
        const auto& g = f.groups[i];
        const auto basis = make_basis(p.geometry, grid, view,
            p.geometry.range(grid, g.first - inverse_margin, g.end + inverse_margin), stop);
        if (!basis) return {};
        const auto labels = make_labels(*basis, [&](std::size_t k) -> std::optional<C> {
            if (const auto known = p.startup(k)) return known;
            if (k < f.first && previous) return p.training_in_frame(*previous, k);
            if (k >= f.end && next->present) return p.training_in_frame(future, k);
            return p.training_in_frame(f, k);
        });
        const auto decoded = demap_group(*basis, labels, Bridge(knots[i], knots[i + 1]),
            f, g, p.profile, p.schedule, p.ridge, floor, out.soft_bits, stop, display);
        if (!decoded || !decoded->pilots) return {};
        pilots += decoded->pilots;
        out.pilot_error_power += decoded->pilot_error;
        out.expected_pilot_variance += decoded->pilot_variance;
        floor = std::clamp((decoded->pilot_error - decoded->pilot_variance) / decoded->pilots, floor_guard, .35);
        out.workspace_bytes = std::max(out.workspace_bytes, decoded->workspace);
    }
    out.pilot_error_power /= pilots;
    out.expected_pilot_variance /= pilots;
    auto future_state = state;
    future_state.knot = knots.back();
    if (auto trial = p.support_trial(state, view, f, stop, out.workspace_bytes))
        future_state = std::move(*trial);
    if (stop.stop_requested()) return {};
    out.tracker_proposed = true;
    out.proposal_ = std::make_unique<SsbLocalFirProposal>(
        SsbLocalFirProposal{&p, p.revision, ordinal, std::move(future_state), floor});
    out.workspace_bytes += knots.capacity() * sizeof(Knot) + sizeof(SsbLocalFirProposal);
    return out;
}

bool SsbLocalFir::commit_present(const SsbLocalFirEvidence& estimate, SsbAcquisitionView view,
    std::stop_token stop) {
    auto& p = *impl_;
    if(p.quiet_only)throw std::logic_error("Fast quiet-only FIR cannot commit DATA");
    if (stop.stop_requested() || !estimate.presence.present || !estimate.proposal_ ||
        estimate.proposal_->owner != &p || estimate.proposal_->revision != p.revision ||
        estimate.proposal_->ordinal != estimate.ordinal || (p.last_present && estimate.ordinal <= *p.last_present))
        return false;
    const auto f = p.frame(estimate.ordinal);
    if (p.cycle_intervals >= 8 && f.groups.size() >= 24) {
        const auto cycle = f.ordinal / p.cycle_intervals;
        if (!p.feedback || p.feedback->wire_cycle != cycle)
            p.feedback = ClockCapture{cycle, cycle ? p.committed.grid : p.nominal};
        auto& capture = *p.feedback;
        if (const auto window = p.clock_window(f))
            capture.windows[window->first] = p.save_clock_context(view, f, window->second, capture.base);
        if (f.ordinal % p.cycle_intervals == p.cycle_intervals - 1) {
            const auto first = f.groups.size() - 4;
            if (cycle) {
                capture.tail = p.save(view, f, first, p.recurring_tail_range(capture.base, f));
            } else {
                const auto anchor = p.geometry.tick(p.nominal, p.schedule.training_count);
                const auto end = p.geometry.tick(p.nominal, f.end);
                const auto drift = std::ceil(std::abs(end - anchor) * clock_trial_limit * p.geometry.beta /
                    (1. - maximum_clock));
                const auto margin = pilot_margin + drift + 2.;
                capture.tail = p.save(view, f, first,
                    p.geometry.range(p.nominal, f.groups[first].pilot - margin, f.end + margin));
            }
        }
    }
    if (stop.stop_requested()) return false;
    const auto coordinate_shift=(p.committed.grid.first_delay-estimate.proposal_->state.grid.first_delay)*p.geometry.beta;
    if(coordinate_shift!=0.) {
        if(p.public_anchor)p.public_anchor->source_coordinate+=coordinate_shift;
        for(std::size_t i=0;i<p.public_timing_count;++i)
            p.public_timing_history[i].source_coordinate+=coordinate_shift;
        p.acquisition_public_coordinate+=coordinate_shift;
    }
    p.committed = estimate.proposal_->state;
    p.calibration = estimate.proposal_->calibration;
    p.last_present = estimate.ordinal;
    ++p.revision;
    return true;
}

bool SsbLocalFir::wants_cycle_feedback(std::uint64_t ordinal) const noexcept {
    const auto& p = *impl_;
    if(p.quiet_only)return false;
    return p.cycle_intervals && p.feedback && p.feedback->wire_cycle == ordinal / p.cycle_intervals &&
        ordinal % p.cycle_intervals == p.cycle_intervals - 1 && p.feedback->complete();
}

namespace {

struct ProtectedKnot {
    Knot center;
    Gains slopes{};
};

template<class Label>
std::optional<ProtectedKnot> fit_protected_affine(const Basis& basis, const Label& label, double tick, double scale,
    double ridge, std::stop_token stop, std::size_t& workspace) {
    const auto labels = make_labels(basis, label);
    if (labels.count) return {};
    const auto n = basis.taps, columns = 2 * n;
    HermitianBand gram;
    gram.reset(columns, columns - 1);
    std::vector<C> rhs(columns);
    std::array<C, 2 * max_taps> features{};
    std::array<std::span<C>, 2 * max_taps> lower;
    for (std::size_t i = 0; i < columns; ++i) lower[i] = gram.lower_row(i);
    for (std::size_t row = 0; row < basis.samples.size(); ++row) {
        if (row % 16 == 0 && stop.stop_requested()) return {};
        features.fill(C{});
        const auto elapsed = basis.tick(row) - tick;
        for (std::size_t k = 0; k < basis.columns; ++k) {
            const auto symbol = *labels.known[k];
            for (std::size_t a = 0; a < n; ++a) {
                const auto term = basis.at(row, k, a);
                features[a] += symbol * term.value;
                features[n + a] += (symbol / scale) * (elapsed * term.value - term.moment);
            }
        }
        for (std::size_t a = 0; a < columns; ++a) {
            const auto adjoint = std::conj(features[a]);
            rhs[a] += adjoint * basis.samples[row];
            for (std::size_t b = 0; b <= a; ++b) lower[a][b] += adjoint * features[b];
        }
    }
    if (gram.factor(ridge, stop) != HermitianBand::FactorResult::complete ||
        !gram.solve_in_place(rhs, stop)) return {};
    ProtectedKnot result{{tick, {}}};
    for (std::size_t a = 0; a < n; ++a) {
        if (!finite(rhs[a])) return {};
        result.center.gains[a] = rhs[a];
        result.slopes[a] = rhs[n + a] / scale;
    }
    workspace = std::max(workspace, basis.workspace() + gram.workspace_bytes() + rhs.capacity() * sizeof(C));
    return result;
}

template<class Label>
std::optional<std::pair<double, double>> predict_protected(const Basis& basis, const Label& label,
    const Bridge& bridge, std::stop_token stop, std::size_t& workspace) {
    const auto labels = make_labels(basis, label);
    if (labels.count) return {};
    double error = 0., signal = 0.;
    for (std::size_t row = 0; row < basis.samples.size(); ++row) {
        if (row % 16 == 0 && stop.stop_requested()) return {};
        const auto gain = bridge.at(basis.tick(row));
        C expected{};
        for (std::size_t k = 0; k < basis.columns; ++k)
            expected += *labels.known[k] * coefficient(basis, row, k, gain, bridge.slopes,bridge.static_tap());
        error += std::norm(basis.samples[row] - expected);
        signal += std::norm(basis.samples[row]);
    }
    if (!std::isfinite(error) || !(signal > 0.)) return {};
    workspace = std::max(workspace, basis.workspace());
    return {{error, signal}};
}

} // namespace

bool ssb_local_fir_cycle_feedback(const ValidatedCapacityCycle& event, std::uint64_t wire_ordinal,
    std::size_t protected_bits) noexcept {
    return event.wire_ordinal == wire_ordinal && event.protected_bits.size() == protected_bits &&
        (event.validation == CapacityCycleValidation::authenticated ||
            event.validation == CapacityCycleValidation::checksummed);
}

std::optional<std::size_t> ssb_local_protected_offset(std::size_t relative_interval, std::size_t bit_offset,
    std::size_t bit_count, std::size_t protected_bits) noexcept {
    if (relative_interval > protected_bits / physical_interval_bits || !bit_count ||
        bit_count > physical_interval_bits || bit_offset > physical_interval_bits - bit_count) return {};
    const auto base = relative_interval * physical_interval_bits;
    const auto remaining = protected_bits - base;
    if (bit_offset > remaining || bit_count > remaining - bit_offset) return {};
    return base + bit_offset;
}

std::optional<double> ssb_local_coherent_delay(const SsbPulseCache& pulse, std::span<const C> gains,
    std::span<const C> slopes, double first_delay, double symbols_per_tick, std::stop_token stop) {
    if (gains.empty() || gains.size() != slopes.size() || gains.size() > max_taps ||
        !std::isfinite(first_delay) || !std::isfinite(symbols_per_tick) || !(symbols_per_tick > 0.)) return {};
    constexpr double resolution = 8.;
    const auto first = static_cast<int>(std::floor(-pulse.support_symbols() * resolution));
    const auto end = static_cast<int>(std::ceil((pulse.support_symbols() + .5 * (gains.size() - 1)) * resolution));
    double mass = 0., moment = 0.;
    std::array<SsbPulseKernelValue, max_taps> kernels;
    for (auto i = first; i <= end; ++i) {
        if ((i - first) % 64 == 0 && stop.stop_requested()) return {};
        const auto symbol = i / resolution;
        pulse.half_lattice_values(symbol, std::span(kernels).first(gains.size()));
        C coherent{};
        for (std::size_t tap = 0; tap < gains.size(); ++tap) {
            const auto& kernel = kernels[tap];
            coherent += ssb_affine_path({kernel.value, {}, kernel.moment, {}}, gains[tap], slopes[tap]);
        }
        const auto energy = std::norm(coherent);
        mass += energy;
        moment += symbol * energy;
    }
    if (!(mass > 0.) || !std::isfinite(mass) || !std::isfinite(moment)) return {};
    const auto delay = first_delay + moment / (mass * symbols_per_tick);
    return std::isfinite(delay) ? std::optional(delay) : std::nullopt;
}

bool ssb_local_phase_eligible(double current, double candidate, double heldout,
    double symbols_per_tick, double pilot_period) noexcept {
    return std::isfinite(current) && std::isfinite(candidate) && std::isfinite(heldout) &&
        std::isfinite(symbols_per_tick) && symbols_per_tick > 0. && std::isfinite(pilot_period) &&
        std::abs(candidate - current) * symbols_per_tick < .5 * pilot_period &&
        std::abs(candidate - heldout) < std::abs(current - heldout);
}

std::optional<double> ssb_local_clock_midpoint(
    const std::array<std::optional<double>, ssb_local_clock_coarse_ppm.size()>& scores,
    std::size_t coarse_winner) noexcept {
    const auto usable = [](const auto& score) { return score && std::isfinite(*score) && *score >= 0.; };
    if (coarse_winner >= scores.size() || !usable(scores[coarse_winner])) return {};
    auto runner_up = scores.size();
    for (std::size_t i = 0; i < scores.size(); ++i) {
        if (i == coarse_winner || !usable(scores[i])) continue;
        if (runner_up == scores.size() || *scores[i] < *scores[runner_up]) runner_up = i;
    }
    if (runner_up == scores.size() || std::max(runner_up, coarse_winner) - std::min(runner_up, coarse_winner) != 1)
        return {};
    return std::midpoint(ssb_local_clock_coarse_ppm[coarse_winner], ssb_local_clock_coarse_ppm[runner_up]);
}

bool ssb_local_clock_holdout_accepts(double nominal, double carried, double candidate) noexcept {
    return candidate <= .10 && candidate <= .90 * nominal && candidate <= .90 * carried;
}

SsbCycleRefinement SsbLocalFir::finish_coding_cycle(std::uint64_t wire_ordinal,
    const std::optional<ValidatedCapacityCycle>& event, std::stop_token stop) {
    auto& p = *impl_;
    SsbCycleRefinement result;
    if(p.quiet_only)return result;
    if (!p.feedback || p.feedback->wire_cycle != wire_ordinal || stop.stop_requested()) return result;
    const auto capture = std::exchange(p.feedback, std::nullopt);
    if (!event || !ssb_local_fir_cycle_feedback(*event, wire_ordinal, p.protected_bits) || !capture->complete()) return result;
    const auto& base = capture->base;
    const auto& tail = *capture->tail;
    const auto final_frame = p.frame(tail.ordinal);
    const auto first_frame = tail.ordinal - tail.ordinal % p.cycle_intervals;
    const auto cadence = p.schedule.marker_cadence;
    const auto next_marker = (cadence - first_frame % cadence) % cadence;
    const auto anchor_frame = p.frame(first_frame + (next_marker < p.cycle_intervals ? next_marker : 0));
    const auto anchor_symbol = next_marker < p.cycle_intervals ? anchor_frame.first : anchor_frame.groups.front().pilot;
    const auto anchor = p.geometry.tick(base, anchor_symbol);
    const auto* witness = wire_ordinal ? &final_frame.groups[final_frame.groups.size() - 6] : nullptr;
    result.attempted = true;
    // The saved observations remain alive throughout calibration. They
    // are released before the receiver samples the retained workspace.
    std::size_t saved_bytes = tail.samples.capacity() * sizeof(C) + sizeof(ClockCapture);
    if (base.pulse != p.nominal.pulse) saved_bytes += base.pulse->workspace_bytes();
    for (const auto& window : capture->windows) saved_bytes += window->samples.capacity() * sizeof(C);
    const auto cache_build_bytes = [&](double clock) {
        // Bound the sum of rounded transmit and FIR half-supports plus
        // cache interpolation padding. During construction, three FFT
        // arrays, a twiddle table, and both result kernels may coexist.
        const auto half = static_cast<std::size_t>(std::ceil(
            p.pulse.support_symbols(clock) * SsbPulseCache::samples_per_symbol)) + 3;
        const auto values = 2 * half + 1;
        const auto fft = std::bit_ceil(values);
        return (4 * fft + 2 * values) * sizeof(C);
    };
    const auto trial = [&](double ppm) -> std::optional<Grid> {
        auto grid = base;
        grid.clock += ppm * 1e-6;
        grid.offset += (base.clock - grid.clock) * anchor;
        if (ppm) {
            try {
                grid.pulse = std::make_shared<const SsbPulseCache>(p.pulse.make_cache(grid.clock, 0., stop));
            } catch (const std::runtime_error&) {
                if (stop.stop_requested()) return {};
                throw;
            }
        }
        return grid;
    };
    struct ProtectedScore {
        Impl::ScoreSum observations;
        std::optional<double> delay;
        double nmse() const { return observations.nmse(); }
    };
    const auto score = [&](const Grid& grid, const SavedWindow& window,
        std::size_t& scratch_bytes, bool estimate_delay = false) -> std::optional<ProtectedScore> {
        const auto f = p.frame(window.ordinal);
        if (f.ordinal / p.cycle_intervals != wire_ordinal) return {};
        const auto label = [&](std::size_t symbol) -> std::optional<C> {
            if (symbol < f.first || symbol >= f.end) return {};
            if (witness && symbol >= witness->pilot && symbol < witness->end) return {};
            const auto position = p.schedule.position(f.ordinal, symbol - f.first);
            if (position.kind != SingleCarrierSchedule::Kind::data) return position.known_value;
            const auto offset = ssb_local_protected_offset(f.ordinal % p.cycle_intervals,
                position.bit_offset, position.bit_count, event->protected_bits.size());
            if (!offset) return {};
            unsigned index = 0;
            for (unsigned i = 0; i < position.bit_count; ++i) {
                const auto bit = event->protected_bits[*offset + i];
                if (bit > 1) return {};
                index = (index << 1) | bit;
            }
            index <<= p.schedule.bits_per_symbol - position.bit_count;
            return square_qam_point(p.profile.constellation, index);
        };
        std::array<ProtectedKnot, clock_fit_words> knots;
        const auto view = window.view(p.geometry.stride);
        const auto scale = (p.schedule.pilot_count + p.schedule.pilot_stride) / p.geometry.beta;
        for (std::size_t i = 0; i < knots.size(); ++i) {
            const auto& g = f.groups[window.first_group + i];
            const auto basis = make_basis(p.geometry, grid, view, window.fit[i], stop);
            if (!basis) return {};
            const auto fit = fit_protected_affine(*basis, label, p.geometry.tick(grid, .5 * (g.pilot + g.end - 1)),
                scale, p.ridge / innovation_variance, stop, scratch_bytes);
            if (!fit) return {};
            knots[i] = *fit;
        }
        ProtectedScore result;
        for (std::size_t i = 1; i < knots.size(); ++i) {
            const auto basis = make_basis(p.geometry, grid, view, window.score[i - 1], stop);
            if (!basis) return {};
            const auto prediction = predict_protected(*basis, label,
                Bridge(knots[i - 1].center, knots[i].center), stop, scratch_bytes);
            if (!prediction) return {};
            result.observations.error += prediction->first;
            result.observations.power += prediction->second;
        }
        if (estimate_delay) {
            std::array<double, clock_fit_words> centers{};
            for (std::size_t i = 0; i < knots.size(); ++i) {
                const auto center = ssb_local_coherent_delay(*grid.pulse,
                    std::span(knots[i].center.gains).first(grid.taps), std::span(knots[i].slopes).first(grid.taps),
                    grid.first_delay, p.geometry.beta, stop);
                if (!center) return result;
                centers[i] = *center;
            }
            std::ranges::sort(centers);
            result.delay = centers[centers.size() / 2];
        }
        return result;
    };
    double best = std::numeric_limits<double>::infinity();
    double selected = 0.;
    std::optional<Grid> winning;
    const auto rank = [&](double ppm) -> std::optional<double> {
        if (stop.stop_requested() || std::abs(base.clock + ppm * 1e-6) > maximum_clock) return {};
        if (ppm) {
            const auto retained_winner = winning && winning->pulse != base.pulse ?
                winning->pulse->workspace_bytes() : 0;
            result.workspace_bytes = std::max(result.workspace_bytes,
                retained_winner + cache_build_bytes(base.clock + ppm * 1e-6));
        }
        auto grid = trial(ppm);
        if (!grid) return {};
        const auto bank_bytes = (grid->pulse == base.pulse ? 0 : grid->pulse->workspace_bytes()) +
            (winning && winning->pulse != base.pulse ? winning->pulse->workspace_bytes() : 0);
        std::size_t scratch_bytes = 0;
        Impl::ScoreSum total;
        bool valid = true;
        for (const auto& window : std::span(capture->windows).first(3)) {
            const auto observed = score(*grid, *window, scratch_bytes);
            if (!observed) { valid = false; break; }
            total.error += observed->observations.error;
            total.power += observed->observations.power;
        }
        result.workspace_bytes = std::max(result.workspace_bytes, bank_bytes + scratch_bytes);
        if (!valid) return {};
        const auto nmse = total.nmse();
        if (nmse < best) {
            best = nmse;
            selected = ppm;
            winning = std::move(*grid);
        }
        return nmse;
    };
    std::array<std::optional<double>, ssb_local_clock_coarse_ppm.size()> scores;
    // Keep the original zero-first coarse order for equal scores.
    for (const auto index : {2U, 0U, 1U, 3U, 4U}) scores[index] = rank(ssb_local_clock_coarse_ppm[index]);
    if (winning && !stop.stop_requested()) {
        const auto winner = std::ranges::find(ssb_local_clock_coarse_ppm, selected) - ssb_local_clock_coarse_ppm.begin();
        if (const auto midpoint = ssb_local_clock_midpoint(scores, static_cast<std::size_t>(winner)))
            (void)rank(*midpoint);
    }
    std::size_t scratch_bytes = 0;
    const auto tail_view = tail.view(p.geometry.stride);
    const auto rebuild = [&](const Grid& grid, std::span<const SsbCenterRange> withheld = {}) -> std::optional<State> {
        Knot fresh;
        fresh.tick = p.geometry.tick(grid, final_frame.groups[tail.first_group].pilot) -
            (p.schedule.pilot_stride + p.schedule.pilot_count) / p.geometry.beta;
        for (auto i = tail.first_group; i < final_frame.groups.size(); ++i) {
            const auto& group = final_frame.groups[i];
            const auto rows = p.geometry.range(grid, group.pilot - pilot_margin, group.end + pilot_margin);
            const auto fit = ssb_disjoint_fit_centers(rows, withheld, p.geometry.stride, p.geometry.fir_radius);
            if (!fit) return {};
            const auto next = p.fit_pilot(grid, tail_view, final_frame, group, fresh, stop, scratch_bytes, fit);
            if (!next) return {};
            fresh = *next;
        }
        return State{grid, fresh};
    };
    const auto& last = *capture->windows.back();
    auto prospective = p.committed;
    if (selected && winning && !stop.stop_requested()) {
        const auto unchanged = score(base, last, scratch_bytes);
        const auto carried = score(last.carried_grid, last, scratch_bytes);
        const auto corrected = score(*winning, last, scratch_bytes);
        if (carried) result.baseline_holdout_nmse = carried->nmse();
        if (corrected) result.selected_holdout_nmse = corrected->nmse();
        if (unchanged && carried && corrected &&
            ssb_local_clock_holdout_accepts(unchanged->nmse(), carried->nmse(), corrected->nmse())) {
            if (auto rebuilt = rebuild(*winning)) {
                prospective = std::move(*rebuilt);
                result.updated_rates = true;
            }
        }
    }
    const auto phase = [&]() -> std::optional<State> {
        const auto& retained = prospective.grid;
        // A closing interval's ordinary tracker may already have used this
        // word. With no rate update, use the basis captured before that
        // interval when constructing the independent phase witness.
        const auto& phase_grid = result.updated_rates ? retained : tail.carried_grid;
        std::array<double, clock_context_count - 1> proposals{};
        for (std::size_t i = 0; i < proposals.size(); ++i) {
            const auto observed = score(phase_grid, *capture->windows[i], scratch_bytes, true);
            if (!observed || !observed->delay) return {};
            proposals[i] = *observed->delay;
        }
        std::ranges::sort(proposals);
        const auto candidate = proposals[proposals.size() / 2];
        const auto holdout = score(phase_grid, last, scratch_bytes, true);
        if (!holdout || !holdout->delay || !ssb_local_phase_eligible(retained.observation_delay,
            candidate, *holdout->delay, p.geometry.beta, p.schedule.pilot_count + p.schedule.pilot_stride)) return {};
        auto moved = phase_grid;
        moved.observation_delay = candidate;
        const auto old_range = p.geometry.range(retained, witness->pilot, witness->end);
        const auto moved_range = p.geometry.range(moved, witness->pilot, witness->end);
        if ((old_range.first == moved_range.first && old_range.past_last == moved_range.past_last) ||
            !observed(tail_view, moved_range, p.geometry.stride)) return {};
        const std::array withheld{moved_range};
        const auto excludes_witness = [&](SsbCenterRange rows) {
            const auto separated = ssb_disjoint_fit_centers(rows, withheld, p.geometry.stride, p.geometry.fir_radius);
            return separated && separated->first == rows.first && separated->past_last == rows.past_last;
        };
        for (const auto& window : capture->windows)
            if (!std::ranges::all_of(window->fit, excludes_witness) ||
                !std::ranges::all_of(window->score, excludes_witness)) return {};

        // Fit public words bracketing the withheld pilot on disjoint real
        // FIR input apertures. No decoded or alignment labels enter here.
        const auto count = final_frame.groups.size();
        const std::array fit_groups{count - 8, count - 7, count - 5};
        std::array<Knot, fit_groups.size()> knots;
        Knot prior;
        prior.tick = p.geometry.tick(moved, final_frame.groups[fit_groups.front()].pilot) -
            (p.schedule.pilot_count + p.schedule.pilot_stride) / p.geometry.beta;
        for (std::size_t i = 0; i < fit_groups.size(); ++i) {
            const auto& group = final_frame.groups[fit_groups[i]];
            const auto rows = p.geometry.range(moved, group.pilot - pilot_margin, group.end + pilot_margin);
            const auto fit = ssb_disjoint_fit_centers(rows, withheld, p.geometry.stride, p.geometry.fir_radius);
            if (!fit) return {};
            const auto next = p.fit_pilot(moved, tail_view, final_frame, group, prior, stop, scratch_bytes, fit);
            if (!next) return {};
            knots[i] = prior = *next;
        }
        const auto verification = p.public_word(moved, tail_view, final_frame, witness->pilot, witness->end,
            moved_range, Bridge(knots[1], knots[2]), 0., stop, scratch_bytes);
        if (!verification || !verification->present) return {};
        auto future_grid = retained;
        future_grid.observation_delay = candidate;
        return rebuild(future_grid, withheld);
    };
    if (witness && !stop.stop_requested()) {
        if (auto moved = phase()) {
            prospective = std::move(*moved);
            result.updated_observation_phase = true;
        }
    }
    if (!stop.stop_requested() && (result.updated_rates || result.updated_observation_phase)) {
        p.committed = std::move(prospective);
        ++p.revision;
        result.accepted = true;
    } else {
        result.updated_rates = result.updated_observation_phase = false;
    }
    const auto bank_bytes = winning && winning->pulse != base.pulse ? winning->pulse->workspace_bytes() : 0;
    result.workspace_bytes = std::max(result.workspace_bytes, bank_bytes + scratch_bytes);
    result.workspace_bytes += saved_bytes;
    return result;
}

} // namespace datapump::fast::detail
