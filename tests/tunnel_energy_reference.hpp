#pragma once

#include "tunnel_inverse_distance.hpp"
#include "tunnel_inverse_matched.hpp"
#include "tunnel_inverse_periodic.hpp"
#include "tunnel_regenerated_field.hpp"
#include "datapump/tunnel/simulation.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <iostream>
#include <optional>
#include <random>
#include <span>
#include <string_view>
#include <vector>

namespace datapump::tunnel::inverse_test {
namespace energy_detail {

using Values=std::array<unsigned,4>;
constexpr std::array<unsigned,5> boundary{10,32,53,75,96};
constexpr std::array levels{20,22,24,26,28};
constexpr unsigned draws=4, stride=rf_rate/rate;
static_assert(stride==4 && rate==12000 && samples_per_bit%stride==0);
using regenerated_test::detail::require;

inline Bytes encode(const Book* book,unsigned pilot,const Values& values) {
    return book?field(*book,pilot,values):sonate::rapid_field(pilot,values);
}

// Known entry NRZI state, Bell phase, deviation and lane boundary. RF
// phase is unknown. There is no score from a prefix, suffix or FCS.
struct Entry {
    bool mark;
    double phase;
};

inline void synthesize(std::span<const std::uint8_t> word,Entry entry,double deviation,
                       std::span<Complex> conjugate) {
    Bell202 bell{entry.phase};
    double theta=0.;
    unsigned n=0;
    for(auto c:word)for(unsigned b=0;b<8;++b) {
        if(((c>>b)&1u)==0)entry.mark=!entry.mark;
        std::array<float,samples_per_bit> audio{};
        bell.render(!entry.mark,audio);
        for(float sample:audio) {
            const auto z=detail::fm_sample(theta,sample,deviation);
            if(n%stride==0)conjugate[n/stride]=std::conj(z);
            ++n;
        }
    }
}

struct Reference {
    unsigned start,count;
    std::vector<Complex> bank;

    // All hypotheses have energy count. Maximize likelihood over the
    // common rotation of the complete lane, including the carrier.
    sonate::Ranked rank(std::span<const Complex> input) const {
        const auto x=input.subspan(start,count);
        sonate::Ranked out;
        for(unsigned v=0;v<sonate::choices;++v) {
            Complex sum{};
            const auto* p=bank.data()+v*count;
            for(unsigned i=0;i<count;++i)sum+=x[i]*p[i];
            out.hits[v]={std::norm(sum),start};
        }
        return out;
    }
};

inline std::array<Reference,4> references(const Book* book,unsigned pilot,
                                         const std::array<Entry,4>& entries,double deviation) {
    std::array<Reference,4> refs;
    for(unsigned j=0;j<4;++j) {
        auto& r=refs[j];
        r.start=boundary[j]*character_width-sonate::skip;
        r.count=(boundary[j+1]-boundary[j])*character_width;
        r.bank.resize(sonate::choices*r.count);
    }
    for(unsigned v=0;v<sonate::choices;++v) {
        // Each lane encodes its byte independently. Slice it out before
        // rendering so the other three bytes cannot influence the model.
        const auto bytes=encode(book,pilot,{v,v,v,v});
        for(unsigned j=0;j<4;++j) {
            auto& r=refs[j];
            synthesize(std::span(bytes).subspan(boundary[j],boundary[j+1]-boundary[j]),
                       entries[j],deviation,std::span(r.bank).subspan(v*r.count,r.count));
        }
    }
    return refs;
}

struct Results {
    unsigned both{},reference_only{},detailed_only{},total{};
    void record(bool ref,bool detailed) {
        ++total;
        both+=ref&&detailed;
        reference_only+=ref&&!detailed;
        detailed_only+=!ref&&detailed;
    }
};

constexpr std::array calls{"W5XYZ","N0CALL-7"};
constexpr std::array deviations{1250.,1650.,1875.};
constexpr unsigned geometries=deviations.size()*calls.size();

struct Example {
    unsigned pilot;
    double deviation;
    Values data;
    regenerated_test::Frame frame;
    std::array<Entry,4> entries;
};

inline Example example(const Book* book,unsigned k,std::mt19937& messages) {
    const auto call=calls[k%calls.size()];
    const auto phase=turn*(k+.371)/geometries;
    Example e{};
    e.pilot=(13*k+7)%sonate::slots;
    e.deviation=deviations[k/calls.size()];
    for(auto& v:e.data)v=messages()%sonate::choices;
    const auto bytes=encode(book,e.pilot,e.data);
    e.frame=regenerated_test::regenerate(bytes,call,"DP0SNX",phase);
    const auto tones=transmit_tones(call,"DP0SNX",bytes,{true,18,4,phase});
    for(unsigned j=0;j<4;++j) {
        const auto bit=e.frame.data_sample/samples_per_bit+8*(boundary[j]-boundary[0]);
        const auto spaces=std::count(tones.begin(),tones.begin()+bit,1);
        // A space contributes 11/6 cycles; a mark contributes one.
        e.entries[j]={tones.at(bit-1)==0,phase-turn*(spaces%6)/6.};
    }
    return e;
}

inline void compare(std::string_view name,const Book* book) {
    if(book)distance_audit(name,*book);
    std::optional<Templates> detector;
    if(book)detector.emplace(*book);
    // Restart both streams per book. Reuse one complex noise draw across
    // levels, so these are matched comparisons, not independent trials.
    std::mt19937 messages(0x8ab24017),noise(0x51a72e35);
    std::normal_distribution<float> normal;
    std::array<Results,levels.size()> scores{},fine_vs_detailed{};
    double sum_distance=0,min_distance=2;
    unsigned clean=0,states_seen=0;
    for(unsigned k=0;k<geometries;++k) {
        const auto [pilot,deviation,data,frame,entries]=example(book,k,messages);
        states_seen|=1u<<unsigned(entries[0].mark);
        const auto refs=references(book,pilot,entries,deviation);
        // Regenerate and integrate the *whole* frame independently of the
        // templates. Ideal complex 12 ksample/s point samples, no IF filter.
        std::vector<Complex> signal(sonate::extent);
        const auto start=frame.data_sample-stride*training;
        double theta=.371+k;
        for(std::size_t i=0;i<start+stride*signal.size();++i) {
            const auto z=detail::fm_sample(theta,frame.audio.at(i),deviation);
            if(i>=start&&(i-start)%stride==0)signal[(i-start)/stride]=z;
        }
        auto detect=[&](std::span<const Complex> x) {
            return detector?detector->detect(x):sonate::match_rapid_if(x,pilot,0.f);
        };
        const auto baseline=detect(signal);
        if(!book) {
            const auto fine=sonate::match_rapid_if_fine(signal,pilot,0.f);
            for(unsigned j=0;j<4;++j)
                require(fine.lane[j].best()==data[j],"clean fine Rapid lane mismatch");
        }
        for(unsigned j=0;j<4;++j) {
            const auto& ref=refs[j];
            const auto ranks=ref.rank(signal);
            const auto truth=std::sqrt(ranks.hits[data[j]].vote)/ref.count;
            require(std::abs(truth-1.f)<.0002f && ranks.best()==data[j],
                    "energy reference disagrees with regenerated lane");
            require(baseline.lane[j].best()==data[j],"clean coherent lane mismatch");
            ++clean;
            float rival=0;
            for(unsigned v=0;v<sonate::choices;++v)
                if(v!=data[j])rival=std::max(rival,ranks.hits[v].vote);
            // min over unknown relative RF phase of ||x-y||^2 / ||x||^2.
            const double distance=2.*(1.-std::sqrt(rival)/ref.count);
            min_distance=std::min(min_distance,distance);
            sum_distance+=distance;
        }
        std::vector<Complex> white(signal.size()),input(signal.size());
        for(unsigned draw=0;draw<draws;++draw) {
            for(auto& z:white)z={normal(noise),normal(noise)};
            for(unsigned l=0;l<levels.size();++l) {
                // Unit carrier power, complex E|w|^2 = N0 Fs, half per axis.
                const float sigma=std::sqrt(rate/(2.f*std::pow(10.f,levels[l]/10.f)));
                for(unsigned i=0;i<input.size();++i)input[i]=signal[i]+sigma*white[i];
                const auto detailed=detect(input);
                for(unsigned j=0;j<4;++j)
                    scores[l].record(refs[j].rank(input).best()==data[j],
                                     detailed.lane[j].best()==data[j]);
                if(!book) {
                    const auto fine=sonate::match_rapid_if_fine(input,pilot,0.f);
                    for(unsigned j=0;j<4;++j)
                        fine_vs_detailed[l].record(fine.lane[j].best()==data[j],
                                                  detailed.lane[j].best()==data[j]);
                }
            }
        }
    }
    require(states_seen==3,"missing entering NRZI state in energy reference");
    // A vanished noise source or a units error should not produce a
    // successful diagnostic. Avoid imposing a winner or a fitted threshold.
    const auto& low=scores.front();
    require(low.both+low.reference_only<low.total && low.both+low.detailed_only<low.total
            && scores.back().both>0,"energy reference missed its noisy controls");
    std::cout<<"energy "<<name<<" clean_both="<<clean
             <<" nearest_d2_over_E_mean="<<sum_distance/clean
             <<" nearest_d2_over_E_min="<<min_distance<<'\n';
    for(unsigned l=0;l<levels.size();++l) {
        const auto& row=scores[l];
        std::cout<<"energy "<<name<<" C/N0_dBHz="<<levels[l]
                 <<" bytes="<<row.total<<" detailed="<<row.both+row.detailed_only
                 <<" reference="<<row.both+row.reference_only
                 <<" reference_only="<<row.reference_only
                 <<" detailed_only="<<row.detailed_only;
        if(!book) {
            const auto& f=fine_vs_detailed[l];
            std::cout<<" fine="<<f.both+f.reference_only
                     <<" fine_gain="<<f.reference_only<<" fine_loss="<<f.detailed_only;
        }
        std::cout<<'\n';
    }
}
// The physical RF front end uses a symmetric 255-tap FIR. Choose a reply
// delay that puts its midpoint exactly on a decimated sample. Verify this
// alignment on clean full frames, never by optimizing the noisy decisions.
inline void filtered() {
    constexpr unsigned delay=12481,group_delay=127;
    constexpr std::array cn0{22,24,26,28};
    constexpr std::array offsets{0,-2,2};
    static_assert((delay+group_delay)%stride==0);
    struct Row { Results known,fine; };
    std::array<std::array<Row,cn0.size()>,offsets.size()> rows{};
    std::mt19937 messages(0x8ab24017);
    unsigned clean=0;
    double overlap=0;
    for(unsigned k=0;k<geometries;++k) {
        const auto [pilot,deviation,data,frame,entries]=example(nullptr,k,messages);
        const auto refs=references(nullptr,pilot,entries,deviation);
        const auto start=(frame.data_sample+delay+group_delay)/stride-training;
        DownlinkConfig cfg;
        cfg.front_end=FrontEnd::if12;
        cfg.spread=Spread::none;
        cfg.reply_delay_seconds=double(delay)/rf_rate;
        cfg.deviation_hz=deviation;
        for(unsigned h=0;h<offsets.size();++h) {
            cfg.rf_offset_hz=offsets[h];
            const auto run=[&](Row* row) {
                cfg.add_noise=row!=nullptr;
                const auto rf=simulate_downlink(frame.audio,cfg);
                require(!rf.telemetry.cancelled&&rf.telemetry.reply_delay_samples==delay&&
                        rf.samples.size()==delay+frame.audio.size()+2*group_delay,
                        "unexpected Wide IF filter geometry");
                const auto x=sonate::complex_if(rf.samples,false,12000.);
                require(start>0&&start+sonate::extent<x.size(),"filtered Rapid frame truncated");
                const auto aligned=std::span(x).subspan(start,sonate::extent);
                const auto coarse=sonate::match_rapid_if(aligned,pilot,0.f);
                const auto fine=sonate::match_rapid_if_fine(aligned,pilot,0.f);
                // The reference alone knows the residual RF offset, Bell
                // launch, NRZI state and deviation. It uses unit-envelope
                // templates on the same tapered samples, without whitening.
                std::vector<Complex> corrected(x.size());
                for(unsigned i=0;i<x.size();++i)
                    corrected[i]=x[i]*std::polar(1.f,float(-turn*offsets[h]*i/rate));
                for(unsigned j=0;j<4;++j) {
                    const auto& ref=refs[j];
                    const auto known=ref.rank(std::span(corrected).subspan(start));
                    const bool a=coarse.lane[j].best()==data[j],b=fine.lane[j].best()==data[j];
                    if(row) {
                        row->known.record(known.best()==data[j],a);
                        row->fine.record(b,a);
                        continue;
                    }
                    require(a&&b&&known.best()==data[j],"clean filtered lane mismatch");
                    const auto central=known.hits[data[j]].vote;
                    for(auto at:{start-1,start+1})
                        require(central>ref.rank(std::span(corrected).subspan(at)).hits[data[j]].vote,
                                "filtered lane peak missed predicted group delay");
                    double energy=0;
                    for(auto z:aligned.subspan(ref.start,ref.count))energy+=std::norm(z);
                    overlap+=central/(energy*ref.count);
                    ++clean;
                }
            };
            run(nullptr);
            for(unsigned draw=0;draw<draws;++draw) {
                // Fixed seed per geometry and draw pairs RF noise across
                // offsets, strengths and all three receiver comparisons.
                cfg.seed=0x51a72e35+k*draws+draw;
                for(unsigned l=0;l<cn0.size();++l) {
                    cfg.loss_db=cfg.relay_power_dbm-cfg.noise_density_dbm_hz-cn0[l];
                    run(&rows[h][l]);
                }
            }
        }
    }
    std::cout<<"filtered Rapid synchronized lanes, 48 kHz IF to 12 kHz complex, "
                "known residual for reference only, no whitening, clean="<<clean
             <<" mean_squared_overlap="<<overlap/clean<<'\n';
    for(unsigned h=0;h<offsets.size();++h)for(unsigned l=0;l<cn0.size();++l) {
        const auto& [r,f]=rows[h][l];
        require(r.total==geometries*draws*4&&f.total==r.total&&
                (l||r.both+r.reference_only<r.total),"filtered noise or trial count missing");
        std::cout<<"filtered Rapid C/N0_dBHz="<<cn0[l]<<" residual_Hz="<<offsets[h]
                 <<" bytes="<<r.total<<" detailed="<<r.both+r.detailed_only
                 <<" fine="<<f.both+f.reference_only<<" reference="<<r.both+r.reference_only
                 <<" fine_gain="<<f.reference_only<<" fine_loss="<<f.detailed_only<<'\n';
    }
}
} // namespace energy_detail

inline void filtered_reference() { energy_detail::filtered(); }

inline void energy_reference() {
    std::cout<<"Synchronized raw byte decisions, 12 kHz complex point samples, AWGN, "
                "no IF filter or RF offset. Reference knows lane entry and deviation.\n"
                "Eb/N0 dB = C/N0 dBHz + 10log10(lane_seconds / 8), "
                "lane_seconds = 21/150 or 22/150. No framing overhead or FEC.\n";
    energy_detail::compare("Rapid",nullptr);
    const auto paired=design({1700.,1.},Objective::paired);
    energy_detail::compare("paired-1700",&paired);
    const auto periodic=periodic_book();
    energy_detail::compare("periodic",&periodic);
    const auto distance=distance_book();
    energy_detail::compare("distance",&distance);
}
} // namespace datapump::tunnel::inverse_test
