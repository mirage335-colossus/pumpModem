#pragma once

#include "tunnel_inverse_fourier.hpp"
#include "tunnel_inverse_matched.hpp"

#include <numeric>

namespace datapump::tunnel::inverse_test {

// Compress the public waveform templates before seeing the capture. Each
// hypothesis keeps complex coefficients, not independently detected powers.
// Both entering NRZI states and all launch phases compete in the same byte.
class Comb {
    using T=Templates;
    static constexpr unsigned phases=T::phases;
    struct Filter : T::Link {
        std::vector<Complex> weights;
        std::array<float,3> energy{};
    };
    using Bins=std::vector<unsigned>;
    std::array<Fourier,2> plans_{Fourier(800),Fourier(880)};
    std::array<Bins,64> bins_;
    std::vector<Filter> filters_;
    bool split_;
    std::array<unsigned,3> limits_;
    static unsigned group(unsigned len,unsigned v,unsigned mark) {
        return ((len-10)*16+v)*2+mark;
    }
public:
    enum class Support { individual, shared, complete, sides, wide };
    static constexpr std::array<unsigned,3> pairs{4,12,32};
    static constexpr std::array<unsigned,3> wider{48,64,96};
    explicit Comb(const Templates& models,Support support=Support::individual)
        : filters_(2*16*2*phases),split_(support==Support::sides),
          limits_(support==Support::wide?wider:pairs) {
        for(unsigned len:{10,11})for(unsigned mark=0;mark<2;++mark) {
            const unsigned n=len*character_width;
            const auto& plan=plans_[len-10];
            std::vector<Complex> scratch(n),spectra(16*phases*n);
            std::vector<float> power(16*n/2),shared(n/2);
            for(unsigned p=0;p<phases;++p) {
                std::vector<Complex> mean(n);
                for(unsigned v=0;v<16;++v) {
                    const auto& w=models.wave(len,v,mark*phases+p);
                    auto y=std::span(spectra).subspan((v*phases+p)*n,n);
                    plan.transform(std::span(w.conjugate).first(n),y,scratch);
                    for(unsigned k=1;k<n;++k)mean[k]+=y[k]/16.f;
                }
                for(unsigned v=0;v<16;++v) {
                    const auto y=std::span(spectra).subspan((v*phases+p)*n,n);
                    for(unsigned k=1;k<n/2;++k) {
                        // Average over launch phase. In the shared alphabet
                        // remove common energy for support selection only.
                        power[v*(n/2)+k]+=std::norm(y[k])+std::norm(y[n-k]);
                        shared[k]+=std::norm(y[k]-mean[k])+std::norm(y[n-k]-mean[n-k]);
                    }
                }
            }
            for(unsigned v=0;v<16;++v) {
                auto& bins=bins_[group(len,v,mark)];
                Bins order(n/2-1);
                std::iota(order.begin(),order.end(),1u);
                const auto* score=support==Support::shared?shared.data():power.data()+v*(n/2);
                std::stable_sort(order.begin(),order.end(),[&](unsigned i,unsigned j) {
                    return score[i]>score[j];
                });
                if(support!=Support::complete)order.resize(limits_.back());
                for(unsigned k:order) {
                    bins.push_back(k);
                    bins.push_back(n-k);
                }
                // The even-length Nyquist sample occurs only once. DC
                // removal is identical to the time-domain carrier fit.
                if(support==Support::complete)bins.push_back(n/2);
                for(unsigned p=0;p<phases;++p) {
                    const unsigned s=mark*phases+p;
                    auto& f=filters_[T::index(len,v,s)];
                    static_cast<T::Link&>(f)=models.wave(len,v,s);
                    const auto y=std::span(spectra).subspan((v*phases+p)*n,n);
                    f.weights.reserve(bins.size());
                    unsigned pos=0;
                    double energy=0;
                    for(unsigned j=0;j<3;++j) {
                        const auto end=j==2?bins.size():2*limits_[j];
                        while(pos<end) {
                            // y is the DFT of the conjugate template. Reverse
                            // frequency to obtain conj(DFT(template)) / N.
                            const Complex a=y[n-bins[pos++]]/float(n);
                            f.weights.push_back(a);
                            energy+=std::norm(a)*n;
                        }
                        f.energy[j]=float(energy);
                    }
                    if(split_) {
                        // At the same 32 pairs, isolate each side before
                        // testing their coherent sum on the same input.
                        f.energy[0]=f.energy[1]=0;
                        for(unsigned i=0;i<f.weights.size();++i)
                            f.energy[i%2]+=std::norm(f.weights[i])*n;
                    }
                    if(std::ranges::min(f.energy)<=0)throw std::logic_error("empty comb projection");
                }
            }
        }
    }

    // Wrapped signed indices in (+k, -k) order. At 48 kHz a word spans
    // the same duration, so only the wrapping of negative k changes.
    std::span<const unsigned> bins(unsigned len,unsigned value,bool mark) const {
        return bins_.at(group(len,value,mark));
    }

    // Three independent page orderings occupy the comparison harness's
    // character, half and lane slots in increasing support order (or
    // upper, lower and both sides for the sign comparison). A
    // single-budget measurement does no larger-bank dot products or joins.
    sonate::MatchedRanks detect(std::span<const Complex> baseband,int only=-1) const {
        T::validate(baseband);
        if(only< -1||only>2||(split_&&only!=-1))
            throw std::invalid_argument("invalid comb budget");
        const unsigned first=only<0?0:unsigned(only),last=only<0?3:first+1;
        sonate::MatchedRanks out;
        std::array banks{&out.character,&out.half,&out.lane};
        std::vector<std::array<T::Symbol,2>> trials(last-first);
        std::array<Complex,T::max_samples> x,y,scratch;
        unsigned at=training;
        for(unsigned lane=0;lane<4;++lane) {
            const auto start=at;
            T::Rotations rotation{};
            for(unsigned half=0;half<2;++half) {
                const unsigned len=lengths[lane*2+half],n=len*character_width;
                for(unsigned r=0;r<residuals.size();++r) {
                    const auto step=std::polar(1.f,float(-turn*residuals[r]/rate));
                    Complex phase=1.f;
                    for(unsigned i=0;i<n;++i) {
                        x[i]=baseband[at+i]*phase;
                        phase*=step;
                    }
                    if(!half)rotation[r]=phase;
                    // One transform supplies every candidate at this offset.
                    plans_[len-10].transform(std::span(x).first(n),std::span(y).first(n),scratch);
                    for(unsigned v=0;v<16;++v)for(unsigned s=0;s<phases*2;++s) {
                        const auto& bins=bins_[group(len,v,s/phases)];
                        const auto& f=filters_[T::index(len,v,s)];
                        if(split_) {
                            std::array<Complex,3> side{};
                            for(unsigned i=0;i<bins.size();++i) {
                                const auto a=y[bins[i]]*f.weights[i];
                                side[i%2]+=a;
                                side[2]+=a;
                            }
                            for(unsigned j=0;j<3;++j)
                                trials[j][half][v][s*residuals.size()+r]={side[j],f.energy[j]};
                            continue;
                        }
                        unsigned pos=0;
                        Complex z{};
                        for(unsigned j=first;j<last;++j) {
                            const auto end=j==2?bins.size():2*limits_[j];
                            for(;pos<end;++pos)z+=y[bins[pos]]*f.weights[pos];
                            trials[j-first][half][v][s*residuals.size()+r]={z,f.energy[j]};
                        }
                    }
                }
                at+=n;
            }
            for(unsigned j=first;j<last;++j)
                T::join((*banks[j])[lane],start,trials[j-first],rotation,
                        [&](unsigned hi,unsigned s)->T::Link {
                            return filters_[T::index(lengths[2*lane],hi,s)];
                        });
        }
        return out;
    }
};
} // namespace datapump::tunnel::inverse_test
