#include "fsk_active_startup.hpp"

#include "fsk_schedule.hpp"
#include "ssb_quiet.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <vector>

namespace datapump::fast::fsk::active {
namespace {

constexpr auto pi=std::numbers::pi_v<long double>;
constexpr unsigned calibration_blocks=16,calibration_block=512;
constexpr long double window_seconds=.032L,stride_seconds=.004L;
constexpr unsigned max_tones=4;
constexpr unsigned disjoint_grids=8;
constexpr auto hour_ticks=std::uint64_t{3600}*acquisition_analysis_rate;
constexpr unsigned calibration_samples=calibration_blocks*calibration_block;
// Nomination uses the same received samples. Charge every selectable
// integer analysis origin, rather than just the clusters it accepts.
constexpr auto selectable_origins_per_hour=hour_ticks+4;
constexpr auto maximum_apertures_per_candidate=active_startup_tone_slots*active_startup_tone_runs*disjoint_grids;
static_assert(window_seconds==fsk::symbol_period_numerator/static_cast<long double>(fsk::symbol_period_denominator));
static_assert(window_seconds/stride_seconds==disjoint_grids);

using Real=long double;
using Row=std::vector<Real>;
using Plane=std::array<Row,2>;
using Affine=std::array<Row,4>;

Real dot(std::span<const Real> a,std::span<const Real> b) {
    Real sum=0.L;
    for(std::size_t i=0;i<a.size();++i)sum+=a[i]*b[i];
    return sum;
}

template<class T> Real observed_projection(const T& basis,std::span<const float> input) {
    Real square=0.L;
    for(const auto& row:basis) {
        Real coefficient=0.L;
        for(std::size_t i=0;i<input.size();++i)coefficient+=row[i]*input[i];
        square+=coefficient*coefficient;
    }
    return square;
}

void remove(Row& row,const Row& prior) {
    const auto gain=dot(row,prior);
    for(std::size_t i=0;i<row.size();++i)row[i]-=gain*prior[i];
}

bool normalize(Row& row) {
    const auto norm=std::sqrt(dot(row,row));
    if(!(norm>.001L))return false;
    for(auto& value:row)value/=norm;
    return true;
}

Affine basis(double frequency,unsigned rate,unsigned size) {
    Affine rows;
    for(auto& row:rows)row.resize(size);
    const auto center=(size-1)/2.L;
    for(unsigned n=0;n<size;++n) {
        const auto time=(n-center)/rate;
        const auto angle=2*pi*frequency*time;
        rows[0][n]=std::cos(angle);
        rows[1][n]=std::sin(angle);
        rows[2][n]=rows[0][n]*time*rate/center;
        rows[3][n]=rows[1][n]*time*rate/center;
    }
    return rows;
}

bool orthogonalize(Affine& rows) {
    for(unsigned col=0;col<rows.size();++col) {
        for(unsigned pass=0;pass<2;++pass)
            for(unsigned prior=0;prior<col;++prior)remove(rows[col],rows[prior]);
        if(!normalize(rows[col]))return false;
    }
    return true;
}

std::optional<std::span<const float>> slice(NativeSupport raw,Real first,unsigned count) {
    if(!(first>=raw.first_tick)||first-raw.first_tick>raw.samples.size())return {};
    const auto offset=static_cast<std::size_t>(first-raw.first_tick);
    if(count>raw.samples.size()-offset)return {};
    const auto view=raw.samples.subspan(offset,count);
    if(std::ranges::any_of(view,[](float x){return !std::isfinite(x);}))return {};
    return view;
}

std::optional<Real> calibrate_tone(NativeSupport raw,Real first,const AcquisitionConfig& config,
        unsigned tone,Real sample_resolution,Real tail,Real maximum_relative_covariance=1.L) {
    const auto span=slice(raw,first,calibration_samples);
    if(!span)return {};
    auto rows=basis(config.center_hz+tone_offset_hz(tone,config.tone_count),config.sample_rate,calibration_block);
    if(!orthogonalize(rows))return {};
    Real error=0.L;
    for(unsigned i=0;i<calibration_blocks;++i) {
        const auto block=span->subspan(i*calibration_block,calibration_block);
        Real energy=0.L;
        for(const auto x:block)energy+=Real(x)*x;
        // Every out-of-model deterministic component increases the
        // lower-tail noncentral chi-squared radius. No zero-input window.
        error+=std::max(0.L,energy-observed_projection(rows,block));
    }
    constexpr auto rank=calibration_blocks*(calibration_block-4);
    // Sum-of-squares lower tail with the declared covariance operator
    // bound relative to mean noise power on the retained subspace.
    const auto confidence=rank-2.L*std::sqrt(maximum_relative_covariance*rank*std::log(1/tail));
    if(!(confidence>0.L))return {};
    // Quantization can reduce the fitted residual norm. Bound its full
    // input operator before applying the white-noise lower-tail bound.
    return (std::sqrt(error)+std::sqrt(Real(calibration_samples))*sample_resolution)/std::sqrt(confidence);
}

struct ApertureGeometry {
    std::array<Affine,max_tones> tone_plane;
    std::array<std::array<Plane,max_tones>,max_tones> excludes;
    std::array<std::vector<Row>,max_tones> other_tones;
    std::array<Real,max_tones> minimum_overlap{},clock_residual{};
    std::array<Real,max_tones> other_clock_error{};
    std::array<std::array<Real,max_tones>,max_tones> clock_drift{};
};

Real linear_clock_error(std::span<const Row> rows,const Plane& carrier,Real rate_of_phase_change,unsigned sample_rate) {
    // The removed carrier plane makes the full row sum zero. Summation
    // by parts bounds Taylor's linear phase term using the maximum
    // instantaneous phase increment, including variable clock error.
    Real squared_norm=0.L;
    for(const auto& row:rows) {
        Real cosine=0.L,sine=0.L,bound=0.L;
        for(auto i=row.size()-1;i>0;--i) {
            cosine+=row[i]*carrier[0][i];
            sine+=row[i]*carrier[1][i];
            bound+=std::hypot(cosine,sine);
        }
        squared_norm+=bound*bound;
    }
    return rate_of_phase_change*std::sqrt(squared_norm)/sample_rate;
}

std::optional<ApertureGeometry> prepare(const AcquisitionConfig& config,unsigned size,Real fraction,Real phase) {
    ApertureGeometry result;
    std::array<Real,max_tones> maximum_offset{};
    std::array<Plane,max_tones> raw_tones;
    Real t2=0.L,t4=0.L;
    for(unsigned i=0;i<size;++i) {
        const auto t=(i-(size-1)/2.L)/config.sample_rate;
        t2+=t*t;
        t4+=t*t*t*t;
    }
    for(unsigned tone=0;tone<config.tone_count;++tone) {
        const auto tone_offset=tone_offset_hz(tone,config.tone_count);
        const auto frequency=config.center_hz+tone_offset;
        auto rows=basis(frequency,config.sample_rate,size);
        const auto cc=dot(rows[0],rows[0]),ss=dot(rows[1],rows[1]),cs=dot(rows[0],rows[1]);
        const auto minimum=(cc+ss-std::hypot(cc-ss,2.L*cs))/2.L;
        // The admitted carrier bound also covers additive RF offset.
        // Fractional drift of each label from the carrier is extra.
        const auto offset=2*pi*(config.carrier_half_span_hz+
            std::abs(tone_offset)*fraction);
        maximum_offset[tone]=offset;
        result.minimum_overlap[tone]=std::sqrt(minimum)-offset*std::sqrt(t2)-phase*std::sqrt(Real(size));
        result.clock_residual[tone]=offset*offset*std::sqrt(t4)/2.L+phase*std::sqrt(Real(size));
        raw_tones[tone]={rows[0],rows[1]};
        if(!(result.minimum_overlap[tone]>0.L)||!orthogonalize(rows))return {};
        result.tone_plane[tone]=std::move(rows);
    }
    for(unsigned wanted=0;wanted<config.tone_count;++wanted)
        for(unsigned rival=0;rival<config.tone_count;++rival) {
            if(rival==wanted)continue;
            auto& output=result.excludes[wanted][rival];
            for(unsigned i=0;i<2;++i) {
                auto& row=output[i];
                row=result.tone_plane[wanted][i];
                for(unsigned pass=0;pass<2;++pass) {
                    for(const auto& prior:result.tone_plane[rival])remove(row,prior);
                    if(i)remove(row,output[0]);
                }
                if(!normalize(row))return {};
            }
            result.clock_drift[wanted][rival]=linear_clock_error(output,raw_tones[rival],
                maximum_offset[rival],config.sample_rate);
        }
    for(unsigned target=0;target<config.tone_count;++target) {
        auto& output=result.other_tones[target];
        output.reserve(2*(config.tone_count-1));
        for(unsigned other=0;other<config.tone_count;++other) {
            if(other==target)continue;
            for(auto row:raw_tones[other]) {
                for(unsigned pass=0;pass<2;++pass) {
                    for(const auto& prior:result.tone_plane[target])remove(row,prior);
                    for(const auto& prior:output)remove(row,prior);
                }
                if(!normalize(row))return {};
                output.push_back(std::move(row));
            }
        }
        result.other_clock_error[target]=(result.clock_residual[target]+
            linear_clock_error(output,raw_tones[target],maximum_offset[target],config.sample_rate))/result.minimum_overlap[target];
    }
    return result;
}

struct RivalRun {unsigned tone,first,past;};

struct JointEvidence {
    Real expected_energy{},rival_energy{},contrast_energy{};
    int count{};

    void add(const JointEvidence& entry,int sign) {
        expected_energy+=sign*entry.expected_energy;
        rival_energy+=sign*entry.rival_energy;
        contrast_energy+=sign*entry.contrast_energy;
        count+=sign*entry.count;
    }
};

Real noise_radius(Real sigma,Real numeric,int apertures,unsigned rank_per_aperture,Real exponent) {
    const Real rank=Real(rank_per_aperture)*apertures;
    return sigma*std::sqrt(rank+2.L*std::sqrt(rank*exponent)+2.L*exponent)+
        numeric*std::sqrt(Real(apertures));
}

Real joint_margin(const JointEvidence& evidence,Real sigma,Real numeric,Real relative_error,Real exponent) {
    if(evidence.count<2)return 0.L;
    const auto noise=noise_radius(sigma,numeric,evidence.count,2,exponent);
    const auto radius=noise*(1.L+relative_error)+std::sqrt(std::max(0.L,evidence.rival_energy));
    return std::min(std::sqrt(std::max(0.L,evidence.expected_energy))/noise,
        std::sqrt(std::max(0.L,evidence.contrast_energy))/radius);
}

std::vector<RivalRun> ordinary_runs(unsigned tones) {
    const auto word=public_word_for(tones);
    std::vector<RivalRun> result;
    for(unsigned first=0;first<word.size();) {
        auto past=first+1;
        while(past<word.size()&&word[past]==word[first])++past;
        if(past-first>=2)result.push_back({word[first],first,past});
        first=past;
    }
    return result;
}

struct RunTiming {
    Real fractional_clock,ratio,path,slot,halo;
    RunTiming(const AcquisitionConfig& config,const StartupToneLimits& limits)
        :fractional_clock(std::nextafter(Real(config.clock_bound_ppm)*1e-6L,1.L)),
         ratio(Real(config.sample_rate)/acquisition_analysis_rate),
         path(limits.maximum_path_ticks*ratio/(1.L-fractional_clock)),
         slot(fsk::symbol_period_numerator*Real(config.sample_rate)/fsk::symbol_period_denominator),
         halo(std::ceil(ratio)+2.L+
            std::ceil(limits.converter_half_support_seconds*config.sample_rate/(1.L-fractional_clock))) {}
};

std::optional<Real> identify_tone_runs(NativeSupport raw,const AcquisitionConfig& config,
        StartupToneLimits limits,const RunTiming& timing,Real min_epoch,Real max_epoch,Real sigma,
        bool terminal,std::stop_token stop,std::optional<Real> calibration_first={}) {
    const auto [fraction,ratio,path,slot,halo]=timing;
    if(max_epoch>std::numeric_limits<std::int64_t>::max()/2||min_epoch>max_epoch)return {};
    // Charge the entire local comparison family over each capture hour.
    const Real hour=std::floor(min_epoch/(Real(config.sample_rate)*3600.L));
    const auto hour_weight=1.L/((hour+1.L)*(hour+2.L));
    const auto window_budget=hour_weight/selectable_origins_per_hour/maximum_apertures_per_candidate/(terminal?2:1);
    const auto projection_tail=5.e-5L*window_budget/(2*max_tones);
    const auto phase_tail=1.e-4L*window_budget;

    const auto size=static_cast<unsigned>(std::ceil(window_seconds*config.sample_rate));
    const auto increment=static_cast<unsigned>(std::ceil(stride_seconds*config.sample_rate));
    // Center each candidate aperture. The two half-windows and two
    // Brownian reflection tails are paid before any waveform comparison.
    const auto phase=limits.common_phase_rad_sqrt_s*std::sqrt(
        (Real(size)-1)/config.sample_rate/(1.L-fraction)*std::log(8.L/phase_tail));
    const auto geometry=prepare(config,size,fraction,phase);
    if(!geometry)return {};
    const auto thermal=sigma*std::sqrt(2.L*std::log(1/projection_tail));
    // Bounded sample representation and long-double projector arithmetic.
    const auto numeric=std::sqrt(Real(size))*limits.sample_resolution;
    const Real disturbance=thermal+numeric;

    const auto phase_count=static_cast<std::size_t>(std::ceil(active_group_symbols*slot/((1.L-fraction)*ratio)))+2;
    const Real phase_zero=min_epoch-(phase_count-1)*ratio;
    const auto joint_tail=5.e-5L*hour_weight/selectable_origins_per_hour/phase_count/disjoint_grids/3;
    const auto identity_tail=5.e-5L*hour_weight/selectable_origins_per_hour/
        active_startup_tone_runs/disjoint_grids/(3*(max_tones-1)+2);
    // Each cell is one analyzer sample wide. Record the strongest
    // observation rejecting the complete ordinary-family cell.
    std::vector<Real> strongest(phase_count);
    std::array<std::vector<JointEvidence>,disjoint_grids> joint;
    for(auto& grid:joint)grid.resize(phase_count+1);
    Real largest_relative_rival_error=0.L;
    for(unsigned wanted=0;wanted<config.tone_count;++wanted)
        for(unsigned rival=0;rival<config.tone_count;++rival) {
            if(rival==wanted)continue;
            const auto bound=(geometry->clock_residual[rival]+geometry->clock_drift[wanted][rival])/
                geometry->minimum_overlap[rival];
            largest_relative_rival_error=std::max(largest_relative_rival_error,bound);
        }
    const auto rivals=ordinary_runs(config.tone_count);
    const auto add_witness=[&](Real start,Real past,unsigned rival,Real margin,unsigned grid_index,const JointEvidence& entry) {
        constexpr auto search_extent=(active_startup_last_overlapped_group+3)*active_group_symbols;
        for(std::size_t group=0;group<search_extent;group+=active_group_symbols)for(const auto& run:rivals) {
            if(run.tone!=rival)continue;
            const auto left=(past+halo-(group+run.past)*slot/(1.L+fraction)-phase_zero)/ratio;
            const auto right=(start-halo-path-(group+run.first)*slot/(1.L-fraction)-phase_zero)/ratio-1.L;
            const auto first=std::ceil(std::max(0.L,left));
            const auto last=std::floor(std::min(Real(phase_count-1),right));
            if(first>last)continue;
            const auto begin=static_cast<std::size_t>(first);
            const auto end=static_cast<std::size_t>(last)+1;
            if(margin>required_multiple)
                for(auto i=begin;i<end;++i)strongest[i]=std::max(strongest[i],margin);
            joint[grid_index][begin].add(entry,1);
            joint[grid_index][end].add(entry,-1);
        }
    };

    std::array<bool,max_tones> observed_tones{};
    const auto identity_exponent=std::log(1/identity_tail);
    for(unsigned ordinal=0;ordinal<active_startup_tone_runs;++ordinal) {
        std::array<std::array<JointEvidence,max_tones>,disjoint_grids> run_evidence{};
        std::array<Real,disjoint_grids> other_energy{};
        const auto target=terminal?active_terminal_tone(ordinal,config.tone_count):active_startup_tone(ordinal,config.tone_count);
        const auto first=((terminal?0:active_startup_tone_first)+ordinal*active_startup_tone_slots)*slot;
        const auto past=first+active_startup_tone_slots*slot;
        const auto left=std::ceil(max_epoch+first/(1.L-fraction)+path+halo);
        const auto right=std::floor(min_epoch+past/(1.L+fraction)-halo);
        for(auto start=left;start+size<=right;start+=increment) {
            if(stop.stop_requested())return {};
            if(calibration_first&&start+size>*calibration_first&&start<*calibration_first+calibration_samples)
                continue;
            const auto observed=slice(raw,start,size);
            if(!observed)continue;
            const auto wanted=std::span(geometry->tone_plane[target]).first<2>();
            const auto wanted_energy=observed_projection(wanted,*observed);
            const auto wanted_margin=std::sqrt(wanted_energy)/disturbance;
            const auto grid_index=static_cast<unsigned>((start-left)/increment)%disjoint_grids;
            const auto other=observed_projection(geometry->other_tones[target],*observed);
            other_energy[grid_index]+=other;
            if(terminal) {
                // A valid-looking word with a strong second legal carrier
                // is ambiguous. Check the contained apertures individually
                // as well as the positive run score, so a short competing
                // burst cannot be averaged over an entire plateau.
                const auto exponent=std::log(1/projection_tail);
                const auto rival_noise=noise_radius(sigma,numeric,1,2*(config.tone_count-1),exponent);
                const auto bound=rival_noise+geometry->other_clock_error[target]*
                    (std::sqrt(wanted_energy)+disturbance);
                if(std::sqrt(other)>bound)return {};
            }
            for(unsigned rival=0;rival<config.tone_count;++rival) {
                if(rival==target)continue;
                const auto base=std::span(geometry->tone_plane[rival]).first<2>();
                const auto rival_energy=observed_projection(base,*observed);
                const auto relative_error=(geometry->clock_residual[rival]+geometry->clock_drift[target][rival])/
                    geometry->minimum_overlap[rival];
                const auto radius=disturbance+relative_error*(std::sqrt(rival_energy)+disturbance);
                const auto contrast=observed_projection(geometry->excludes[target][rival],*observed);
                const auto margin=std::min(wanted_margin,std::sqrt(contrast)/radius);
                const JointEvidence entry{wanted_energy,relative_error*relative_error*rival_energy,contrast,1};
                run_evidence[grid_index][rival].add(entry,1);
                add_witness(start,start+size,rival,margin,grid_index,entry);
            }
        }
        // Identify the tone in its own scheduled run. Reject co-present
        // legal tones with the joint residual outside the expected tone's
        // response, so stationary mixtures cannot impersonate changes.
        for(unsigned index=0;index<disjoint_grids;++index) {
            const auto& grid=run_evidence[index];
            const auto& expected=grid[(target+1)%config.tone_count];
            if(expected.count<2)continue;
            const auto fit_noise=noise_radius(sigma,numeric,expected.count,2,identity_exponent);
            const auto other_noise=noise_radius(sigma,numeric,expected.count,2*(config.tone_count-1),identity_exponent);
            const auto bound=other_noise+geometry->other_clock_error[target]*
                (std::sqrt(expected.expected_energy)+fit_noise);
            if(std::sqrt(other_energy[index])>bound)continue;
            bool identified=true;
            for(unsigned rival=0;rival<config.tone_count;++rival) {
                if(rival==target)continue;
                identified&=joint_margin(grid[rival],sigma,numeric,largest_relative_rival_error,
                    identity_exponent)>required_multiple;
            }
            if(identified) {observed_tones[target]=true;break;}
        }
    }
    if(std::ranges::count(observed_tones,true)<2)return {};

    // One grid contains disjoint apertures in every marker run. For a
    // given phase, forced pure runs cannot cover one aperture twice.
    // The three projected native noise vectors each have rank 2J.
    // Relative rival distortion uses RSS plus the worst row scale on
    // the joint noise radius. Pay all grids without mixing their samples.
    const auto exponent=std::log(1/joint_tail);
    for(auto& grid:joint) {
        JointEvidence total;
        for(std::size_t i=0;i<phase_count;++i) {
            total.add(grid[i],1);
            const auto margin=joint_margin(total,sigma,numeric,largest_relative_rival_error,exponent);
            if(margin>required_multiple)strongest[i]=std::max(strongest[i],margin);
        }
    }

    const auto margin=std::ranges::min(strongest);
    return margin>required_multiple?std::optional(margin):std::nullopt;
}

bool valid_tone_model(const AcquisitionConfig& config,const StartupToneLimits& limits) {
    return config.sample_rate>=fsk_public_minimum_hardware_rate&&config.sample_rate<=192000&&
        std::isfinite(config.center_hz)&&config.center_hz>=1000.&&config.center_hz<.45*config.sample_rate&&
        supported_tone_count(config.tone_count)&&config.clock_bound_ppm>=0.&&config.clock_bound_ppm<=1000.&&
        limits.maximum_path_ticks<=maximum_word_memory*data_samples_per_symbol&&
        limits.common_phase_rad_sqrt_s>=0.&&std::isfinite(limits.common_phase_rad_sqrt_s)&&
        limits.sample_resolution>=0.&&std::isfinite(limits.sample_resolution)&&
        limits.converter_half_support_seconds>=0.&&std::isfinite(limits.converter_half_support_seconds);
}

} // namespace

std::optional<long double> confirm_startup_tones(const StreamStartup& frame,const AcquisitionConfig& config,
        StartupToneLimits limits,std::stop_token stop) {
    if(stop.stop_requested()||frame.candidate.public_first_min>frame.candidate.public_first_max||
       !valid_tone_model(config,limits))return {};
    const RunTiming timing(config,limits);
    const auto min_epoch=frame.candidate.public_first_min*timing.ratio;
    const auto max_epoch=frame.candidate.public_first_max*timing.ratio;
    // A subsequent marker must use observations independent of this fit.
    const auto hour=std::floor(Real(frame.candidate.public_first_min)/hour_ticks);
    const auto calibration_tail=1.e-5L/((hour+1.L)*(hour+2.L)*selectable_origins_per_hour);
    const auto before=std::floor(min_epoch-
        fsk::Schedule::preamble_symbols()*timing.slot/(1.L-timing.fractional_clock)-
        std::ceil(timing.ratio)-2);
    const auto sigma=calibrate_tone(frame.raw,before-calibration_samples,config,0,
        limits.sample_resolution,calibration_tail);
    if(!sigma||!identify_tone_runs(frame.raw,config,limits,timing,min_epoch,max_epoch,*sigma,false,stop))return {};
    return sigma;
}

struct ConstellationTerminal::Impl {
    AcquisitionConfig config;
    StartupToneLimits limits;
    RunTiming timing;
    const Real preamble_noise_sigma;
    Real noise_sigma;
    unsigned block_samples;
    std::array<Affine,max_tones> tone_basis;
    std::optional<std::uint64_t> group;
    std::uint64_t next_quiet_tick{};
    TerminalObservation result;
    bool identified{};
    Real previous_projection{};

    Impl(AcquisitionConfig c,StartupToneLimits l,Real sigma)
        :config(c),limits(l),timing(c,l),preamble_noise_sigma(sigma),noise_sigma(sigma),
         block_samples(static_cast<unsigned>(std::ceil(window_seconds*c.sample_rate))) {
        if(!valid_tone_model(c,l)||!(sigma>=0.L&&std::isfinite(sigma)))
            throw Error("Invalid Fast FSK terminal observation bounds");
        for(unsigned tone=0;tone<c.tone_count;++tone) {
            tone_basis[tone]=basis(c.center_hz+tone_offset_hz(tone,c.tone_count),c.sample_rate,block_samples);
            if(!orthogonalize(tone_basis[tone]))throw Error("Fast FSK terminal tone geometry is singular");
        }
    }

    void interrupt() noexcept {
        group.reset();
        next_quiet_tick=0;
        result={};
        identified=false;
        previous_projection=0.L;
        noise_sigma=preamble_noise_sigma;
    }

    TerminalObservation observe(const StreamTerminal& frame,std::stop_token stop) {
        if(group!=frame.close_group) {
            interrupt();
            group=frame.close_group;
        }
        if(stop.stop_requested()||result.outcome==TerminalOutcome::complete||
           result.outcome==TerminalOutcome::missing_terminal)return result;
        if(frame.raw.samples.size()>std::numeric_limits<std::uint64_t>::max()-frame.raw.first_tick)
            return {};
        const auto raw_end=frame.raw.first_tick+frame.raw.samples.size();
        if(!identified) {
            const auto first=frame.terminal_start_raw.first_start;
            const auto last=frame.terminal_start_raw.last_start;
            // The causal servo can carry a multi-symbol family. The marker
            // uses only apertures common to the entire admitted family.
            const auto maximum_span=maximum_word_memory*fsk::symbol_samples_ceil(config.sample_rate);
            if(first<frame.raw.first_tick||last<first||last-first>maximum_span) {
                result.outcome=TerminalOutcome::missing_terminal;
                return result;
            }
            const auto marker_end=std::ceil(last+timing.slot*active_terminal_tone_symbols/
                (1.L-timing.fractional_clock)+timing.path+timing.halo);
            if(marker_end>raw_end)return result;
            auto margin=identify_tone_runs(frame.raw,config,limits,timing,first,last,noise_sigma,true,stop);
            if(!margin&&!stop.stop_requested()) {
                // The first sustained legal tone provides a second reference
                // if background rises after the DATA. Its native apertures do
                // not also witness the word. Allow up to twice the mean
                // residual variance in each tested in-band noise direction.
                const auto calibration=std::ceil(last+timing.path+timing.halo);
                const auto run_past=first+timing.slot*active_terminal_tone_slots/
                    (1.L+timing.fractional_clock)-timing.halo;
                if(calibration+calibration_samples<=run_past) {
                    const auto hour=std::floor(Real(first)/(Real(config.sample_rate)*3600.L));
                    const auto tail=1.e-5L/((hour+1.L)*(hour+2.L)*selectable_origins_per_hour);
                    const auto candidate=calibrate_tone(frame.raw,calibration,config,
                        active_terminal_tone(0,config.tone_count),limits.sample_resolution,tail,2.L);
                    if(candidate&&*candidate*std::numbers::sqrt2_v<Real> > noise_sigma) {
                        noise_sigma=*candidate*std::numbers::sqrt2_v<Real>;
                        margin=identify_tone_runs(frame.raw,config,limits,timing,first,last,
                            noise_sigma,true,stop,calibration);
                    }
                }
            }
            if(stop.stop_requested())return {};
            if(!margin) {
                result.outcome=TerminalOutcome::missing_terminal;
                return result;
            }
            result.minimum_margin=*margin;
            next_quiet_tick=static_cast<std::uint64_t>(marker_end);
            identified=true;
        }
        // Score native samples only. The independent preamble noise bound is
        // held fixed. A nearby carrier or any of the legal tone responses
        // exceeding it interrupts the quiet run. The affine rows
        // retain energy from small CFO and within-symbol frequency motion.
        const auto required=std::uint64_t(config.sample_rate)*detail::physical_quiet_seconds;
        const auto hour=std::floor(Real(next_quiet_tick)/(Real(config.sample_rate)*3600.L));
        const auto comparisons=selectable_origins_per_hour*(required/block_samples+1)*max_tones*max_tones*2;
        const auto exponent=std::log(1.e6L*(hour+1.L)*(hour+2.L)*comparisons);
        const auto quantization=std::sqrt(Real(block_samples))*limits.sample_resolution;
        const auto ceiling=noise_radius(noise_sigma,quantization,1,4,exponent);
        const auto paired_ceiling=noise_radius(noise_sigma,quantization,2,4,exponent);
        if(next_quiet_tick<frame.raw.first_tick) {
            next_quiet_tick=frame.raw.first_tick;
            result.credited_ticks=0;
            previous_projection=0.L;
        }
        while(next_quiet_tick<=raw_end&&block_samples<=raw_end-next_quiet_tick&&!stop.stop_requested()) {
            const auto input=slice(frame.raw,next_quiet_tick,block_samples);
            next_quiet_tick+=block_samples;
            Real strongest=0.L;
            if(input)for(unsigned tone=0;tone<config.tone_count;++tone)
                strongest=std::max(strongest,observed_projection(tone_basis[tone],*input));
            // The two blocks use disjoint native samples. Test every
            // tone pair through the two maxima, including an isolated
            // symbol split across the observation boundary.
            if(!input||strongest>ceiling*ceiling||
               strongest+previous_projection>paired_ceiling*paired_ceiling) {
                previous_projection=strongest;
                result.credited_ticks=0;
                result.outcome=TerminalOutcome::continuing_or_ambiguous;
                continue;
            }
            previous_projection=strongest;
            result.credited_ticks+=block_samples;
            result.outcome=TerminalOutcome::scored_absent;
            if(result.credited_ticks>=required) {
                result.completion_tick=next_quiet_tick;
                result.outcome=TerminalOutcome::complete;
                return result;
            }
        }
        return result;
    }
};

ConstellationTerminal::ConstellationTerminal(AcquisitionConfig config,StartupToneLimits limits,long double noise_sigma)
    :impl_(std::make_unique<Impl>(config,limits,noise_sigma)) {}
ConstellationTerminal::~ConstellationTerminal()=default;
TerminalObservation ConstellationTerminal::observe(const StreamTerminal& frame,std::stop_token stop) {
    return impl_->observe(frame,stop);
}
void ConstellationTerminal::interrupt() noexcept { impl_->interrupt(); }
std::size_t ConstellationTerminal::workspace_bytes() const noexcept {
    auto bytes=sizeof(Impl);
    for(const auto& rows:impl_->tone_basis)for(const auto& row:rows)bytes+=row.capacity()*sizeof(Real);
    return bytes;
}

std::size_t startup_tone_workspace_bound(const AcquisitionConfig& config) noexcept {
    constexpr auto max_phase_cells=(active_group_symbols*data_samples_per_symbol*1000+998)/999+3;
    const auto tones=std::size_t{config.tone_count};
    const auto aperture=fsk::symbol_samples_ceil(config.sample_rate);
    const auto rows=4*tones+4*tones*(tones-1)+2*tones+4;
    return rows*aperture*sizeof(Real)+disjoint_grids*(max_phase_cells+1)*sizeof(JointEvidence)+
        max_phase_cells*sizeof(Real)+sizeof(ApertureGeometry)+public_slots*sizeof(RivalRun)+
        disjoint_grids*(max_tones*sizeof(JointEvidence)+sizeof(Real));
}

} // namespace datapump::fast::fsk::active
