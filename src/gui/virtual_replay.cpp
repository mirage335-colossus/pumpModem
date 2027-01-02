#include "datapump/virtual_radio/replay.hpp"

#include "datapump/legacy/ftx.hpp"
#include "datapump/background_noise.hpp"
#include "datapump/virtual_radio/archive.hpp"
#include "datapump/virtual_radio/flac.hpp"
#include "../virtual_radio/practice.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

namespace datapump::virtual_radio {
namespace {
constexpr double pi = std::numbers::pi;
constexpr double if_center_hz = 12000.;
constexpr std::size_t filter_radius=63;
constexpr std::size_t hilbert_radius=31;
constexpr std::size_t replay_halo=filter_radius+hilbert_radius;
constexpr std::size_t noise_samples=1u<<17;
// One signed PCM count in a 250 ms recorder window. A missing or
// sub-resolution estimate cannot set the gain of an entire playlist.
const float minimum_indexed_rms=1.f/(32768.f*std::sqrt(12000.f));
bool centered(Mode mode) {return mode==Mode::if12||mode==Mode::am||mode==Mode::fm;}
const auto hilbert=[] {
    std::array<double,2*hilbert_radius+1> taps{};
    for(int k=-static_cast<int>(hilbert_radius);k<=static_cast<int>(hilbert_radius);k+=2)
        taps[k+hilbert_radius]=-2./(pi*k)*(.54+.46*std::cos(pi*k/(hilbert_radius+1.)));
    return taps;
}();

double oscillator_phase(double hz,std::int64_t sample) {
    constexpr std::int64_t rate=sample_rate;
    const auto whole_seconds=sample/rate;
    return 2*pi*(std::remainder((hz-std::round(hz))*whole_seconds,1.)+
                 hz*(static_cast<double>(sample%rate)/rate));
}

std::array<double,2*filter_radius+1> bandpass(double low_hz,double high_hz) {
    std::array<double,2*filter_radius+1> h{};
    low_hz=std::clamp(low_hz,0.,sample_rate/2.);
    high_hz=std::clamp(high_hz,0.,sample_rate/2.);
    if(high_hz<=low_hz)return h;
    if(low_hz<=0.&&high_hz>=sample_rate/2.) {
        h[filter_radius]=1.;
        return h;
    }
    const double a=low_hz/sample_rate,b=high_hz/sample_rate;
    for(int n=-static_cast<int>(filter_radius);n<=static_cast<int>(filter_radius);++n) {
        const auto sinc=[](double x){return std::abs(x)<1e-12?1.:std::sin(pi*x)/(pi*x);};
        const double ideal=2*b*sinc(2*b*n)-2*a*sinc(2*a*n);
        const double window=0.42+0.5*std::cos(pi*n/filter_radius)+
                            0.08*std::cos(2*pi*n/filter_radius);
        h[static_cast<std::size_t>(n+filter_radius)]=ideal*window;
    }
    const double mid=(a+b)*0.5;
    double gain=0;
    for(int n=-static_cast<int>(filter_radius);n<=static_cast<int>(filter_radius);++n)
        gain+=h[static_cast<std::size_t>(n+filter_radius)]*std::cos(2*pi*mid*n);
    if(std::abs(gain)>1e-12)for(auto& x:h)x/=gain;
    return h;
}
template<std::size_t N>
float filter_at(const std::array<float,N>& data,std::size_t center,
                const std::array<double,2*filter_radius+1>& taps) {
    double y=0;
    for(int k=-static_cast<int>(filter_radius);k<=static_cast<int>(filter_radius);++k)
        y+=data[static_cast<std::size_t>(static_cast<std::int64_t>(center)+k)]*
           taps[static_cast<std::size_t>(k+filter_radius)];
    return static_cast<float>(y);
}
int band_of(double hz) {
    if(hz>=160000&&hz<190000)return 1750;
    if(hz>=135700&&hz<137800)return 2200;
    if(hz>=472000&&hz<479000)return 630;
    if(hz>=50000000&&hz<54000000)return 6;
    if(hz>=144000000&&hz<148000000)return 2;
    if(hz>=420000000&&hz<450000000)return 70;
    if(hz>=1800000&&hz<2000000)return 160;
    if(hz>=3500000&&hz<4000000)return 80;
    if(hz>=7000000&&hz<7300000)return 40;
    if(hz>=10100000&&hz<10150000)return 30;
    if(hz>=14000000&&hz<14350000)return 20;
    if(hz>=18068000&&hz<18168000)return 17;
    if(hz>=21000000&&hz<21450000)return 15;
    if(hz>=24890000&&hz<24990000)return 12;
    if(hz>=28000000&&hz<29700000)return 10;
    return 0;
}
struct Generated {
    double center_hz{};
    double audio_hz=1500.;
    double slot_s{};
    double offset_s{};
    unsigned level_offset=0;
    std::vector<std::complex<float>> samples;
};
Generated make_generated(double center, legacy::Mode mode, std::string_view text,
                         double slot, double offset, unsigned level_offset=0,double audio_hz=1500.) {
    Generated g;
    g.center_hz=center;g.audio_hz=audio_hz;
    g.slot_s=slot;g.offset_s=offset;g.level_offset=level_offset;
    g.samples=legacy::ftx_baseband(mode,text);
    return g;
}
}

struct Replay::Impl {
    std::unique_ptr<Archive> archive;
    bool invalid=false;
    bool noise_started=false;
    std::int64_t noise_next=0;
    std::vector<float> flat_noise;
    std::unique_ptr<background_noise::Generator> noise;
    std::array<Generated,3> generated;
    struct Selection {
        double tune=0;
        Mode mode=Mode::usb;
        unsigned width=0;
        std::size_t index=std::numeric_limits<std::size_t>::max();
        struct Segment { std::size_t index; std::uint64_t end; };
        std::vector<Segment> segments;
        std::optional<float> recording_scale;
        auto segment(std::uint64_t offset) const {
            return std::upper_bound(segments.begin(),segments.end(),offset,
                [](auto sample,const Segment& part){return sample<part.end;});
        }
    };
    std::array<Selection,max_stations> selections{};
    explicit Impl(bool use_library) {
        if(use_library) {
            try {
                archive=std::make_unique<Archive>();
                invalid=!archive->clips().empty() && !flac_available();
            } catch(...) { invalid=true; }
        }
        try {
            generated[0]=make_generated(14074000.,legacy::Mode::ft8,
                "K1ABC W9XYZ EN50",15.,0.5);
            generated[1]=make_generated(14074000.,legacy::Mode::ft8,
                "W9XYZ K1ABC -10",15.,0.5,5,2500.);
            generated[2]=make_generated(14080000.,legacy::Mode::ft4,
                "K1ABC W9XYZ EN50",7.5,0.452);
        } catch(...) { generated={}; invalid=true; }
        try {
            noise=std::make_unique<background_noise::Generator>(
                background_noise::Config{background_noise::Mode::SuppressionDb,0.,std::sqrt(2.)});
            flat_noise.resize(noise_samples);
        } catch(...) {invalid=true;}
    }
    std::size_t choose_recording(const Radio& radio) const {
        const double tune=radio.rx_hz,width=radio.bandwidth_hz;
        const double left=tune-(centered(radio.rx_mode)?width/2.:radio.rx_mode==Mode::lsb?width:0.);
        if(!archive)return std::numeric_limits<std::size_t>::max();
        const auto& clips=archive->clips();
        if(clips.empty())return std::numeric_limits<std::size_t>::max();
        std::size_t best=std::numeric_limits<std::size_t>::max();
        double score=std::numeric_limits<double>::infinity();
        for(std::size_t i=0;i<clips.size();++i) {
            const auto& c=clips[i];
            if(c.samples==0||c.entry.frequency_hz<=0)continue;
            const bool preset=c.entry.low_hz==c.entry.high_hz;
            if(!preset)continue;
            const double low=c.entry.frequency_hz+c.low_offset_hz;
            const double high=c.entry.frequency_hz+c.high_offset_hz;
            if(left+width<=low||left>=high)continue;
            if(std::abs(c.entry.low_hz-tune)<.5)return i;
            const double d=std::abs(c.entry.frequency_hz-tune);
            if(d<score){score=d;best=i;}
        }
        return best;
    }
    std::size_t choose_noise(double tune) const {
        if(!archive)return std::numeric_limits<std::size_t>::max();
        const auto& clips=archive->clips();
        std::size_t best=std::numeric_limits<std::size_t>::max();
        double score=std::numeric_limits<double>::infinity();
        const int band=band_of(tune);
        for(std::size_t i=0;i<clips.size();++i) {
            const auto& c=clips[i];
            if(!c.samples||c.entry.low_hz==c.entry.high_hz)continue;
            const int cb=band_of(static_cast<double>(c.entry.frequency_hz));
            const bool inside=tune>=c.entry.low_hz&&tune<=c.entry.high_hz;
            // An explicit range can also describe a non-amateur band. Outside
            // it, never borrow a clip from an unrelated or unknown band.
            if(!inside&&(!band||band!=cb))continue;
            const double candidate=std::abs(c.entry.frequency_hz-tune)+(inside?0.:1e8);
            if(candidate<score){score=candidate;best=i;}
        }
        return best;
    }
    bool generated_available(const Input& in) const {
        if(in.radio.rx_mode==Mode::fm||in.radio.rx_mode==Mode::am)return false;
        for(const auto& g:generated) {
            if(g.samples.empty())continue;
            const double offset=g.center_hz-in.radio.rx_hz+g.audio_hz;
            if(in.radio.rx_mode==Mode::if12&&std::abs(offset)>in.radio.bandwidth_hz/2.)continue;
            if(in.radio.rx_mode==Mode::usb&&(offset<0.||offset>in.radio.bandwidth_hz))continue;
            if(in.radio.rx_mode==Mode::lsb&&(offset>=0.||-offset>in.radio.bandwidth_hz))continue;
            return true;
        }
        return false;
    }
    void select(const Input& in,Selection& choice) const {
        choice={in.radio.rx_hz,in.radio.rx_mode,in.radio.bandwidth_hz,choose_recording(in.radio),{}};
        if(choice.index==std::numeric_limits<std::size_t>::max()&&!generated_available(in))
            choice.index=choose_noise(in.radio.rx_hz);
        if(choice.index==std::numeric_limits<std::size_t>::max())return;
        const auto& clips=archive->clips();
        const auto& first=clips[choice.index];
        // Repeated captures with identical RF geometry form one timeline.
        // Use the first capture's epoch, including after retuning.
        std::uint64_t end=0;
        float floor=std::numeric_limits<float>::infinity();
        for(std::size_t i=choice.index;i<clips.size();++i) {
            const auto& c=clips[i];
            if(c.entry.frequency_hz!=first.entry.frequency_hz||c.entry.low_hz!=first.entry.low_hz||
               c.entry.high_hz!=first.entry.high_hz||c.if_hz!=first.if_hz||
               c.low_offset_hz!=first.low_offset_hz||c.high_offset_hz!=first.high_offset_hz)continue;
            end+=c.samples;
            choice.segments.push_back({i,end});
            if(c.noise_rms>=minimum_indexed_rms)floor=std::min(floor,c.noise_rms);
        }
        if(std::isfinite(floor)) {
            // Both exact presets and range backgrounds are in recorder
            // units. Use the full captured width, never the overlapping
            // slice or the current block. Stronger intervals stay stronger.
            const float bandwidth=first.high_offset_hz-first.low_offset_hz;
            const float target=reference_noise_rms*std::sqrt(bandwidth/(sample_rate/2.f));
            choice.recording_scale=target/floor;
        }
    }
    bool read_samples(const Selection& choice,std::uint64_t offset,std::span<float> out) {
        std::size_t done=0;
        while(done<out.size()) {
            const auto part=choice.segment(offset);
            const auto before=part==choice.segments.begin()?0:(part-1)->end;
            const auto n=std::min<std::uint64_t>(out.size()-done,part->end-offset);
            try {
                auto pcm=archive->read(part->index,offset-before,static_cast<std::size_t>(n));
                if(pcm.size()!=n)return false;
                for(std::size_t i=0;i<pcm.size();++i)
                    out[done+i]=static_cast<float>(pcm[i])/32768.f;
            } catch(...) {invalid=true;return false;}
            done+=static_cast<std::size_t>(n);
            offset=(offset+n)%choice.segments.back().end;
        }
        return true;
    }
    bool ensure_noise(std::int64_t first,std::size_t count) {
        if(!noise||flat_noise.empty())return false;
        const auto end=first+static_cast<std::int64_t>(count);
        if(!noise_started||first<noise_next-static_cast<std::int64_t>(flat_noise.size())||
           first>noise_next+static_cast<std::int64_t>(flat_noise.size())) {
            try {
                noise=std::make_unique<background_noise::Generator>(
                    background_noise::Config{background_noise::Mode::SuppressionDb,0.,std::sqrt(2.)});
            } catch(...) {return false;}
            noise_next=first;
            noise_started=true;
        }
        while(noise_next<end) {
            const auto index=static_cast<std::size_t>(
                (noise_next%static_cast<std::int64_t>(flat_noise.size())+
                 static_cast<std::int64_t>(flat_noise.size()))%
                 static_cast<std::int64_t>(flat_noise.size()));
            flat_noise[index]=static_cast<float>(noise->real());
            ++noise_next;
        }
        return true;
    }
    float noise_at(std::int64_t sample) const noexcept {
        if(flat_noise.empty())return 0.f;
        const auto index=static_cast<std::size_t>(
            (sample%static_cast<std::int64_t>(flat_noise.size())+
             static_cast<std::int64_t>(flat_noise.size()))%
             static_cast<std::int64_t>(flat_noise.size()));
        return flat_noise[index];
    }
    float render(const Input& in,double utc,Output& out) {
        out.samples.fill(0.f);
        if(!std::isfinite(utc)||std::abs(utc)>1e11||
           !std::isfinite(in.radio.rx_hz)||in.radio.rx_hz<=0) {
            out.source=Source::invalid;return reference_noise_rms;
        }
        auto& choice=selections[in.id%max_stations];
        if(choice.tune!=in.radio.rx_hz||choice.mode!=in.radio.rx_mode||choice.width!=in.radio.bandwidth_hz) {
            select(in,choice);
        }
        const auto selected=choice.index;
        float rms=reference_noise_rms;
        const auto absolute_sample=static_cast<std::int64_t>(std::llround(utc*sample_rate));
        const auto sample_time=absolute_sample;
        constexpr std::size_t noise_halo=filter_radius;
        const auto noise_first=sample_time-static_cast<std::int64_t>(noise_halo);
        const bool have_noise=ensure_noise(noise_first,block_size+2*noise_halo);
        bool recorded=false;
        double covered_low=0,covered_high=sample_rate/2.;
        if(selected!=std::numeric_limits<std::size_t>::max()) {
            const auto length=static_cast<std::int64_t>(choice.segments.back().end);
            const auto elapsed_samples=static_cast<std::int64_t>(
                std::llround((utc-archive->clips()[selected].utc)*sample_rate));
            const auto start=static_cast<std::uint64_t>((elapsed_samples%length+length)%length);
            const auto& c=archive->clips()[choice.segment(start)->index];
            // Stored RMS covers only the indexed RF bandwidth. Match its
            // power per Hz when synthesizing a full-Nyquist white floor.
            if(c.noise_rms>0&&(c.noise_rms>=minimum_indexed_rms||!choice.recording_scale))
                rms=c.noise_rms*choice.recording_scale.value_or(1.f)*std::sqrt(float(sample_rate/2)/
                    static_cast<float>(c.high_offset_hz-c.low_offset_hz));
            std::array<float,block_size+2*replay_halo> padded{};
            const auto padded_start=(start+length-replay_halo%length)%length;
            if(read_samples(choice,padded_start,padded)) {
                const double width=in.radio.bandwidth_hz;
                const bool invert=in.radio.rx_mode==Mode::lsb;
                const bool wide=centered(in.radio.rx_mode);
                const double left=wide?-width/2.:invert?-width:0.;
                const double right=left+width;
                double dial_offset=in.radio.rx_hz-c.entry.frequency_hz;
                // Only a range row is representative noise. If the requested
                // passband still overlaps the original capture, keep true RF.
                // Otherwise reuse the background at the new dial.
                if(c.entry.low_hz!=c.entry.high_hz&&
                   (dial_offset+right<=c.low_offset_hz||dial_offset+left>=c.high_offset_hz)) {
                    dial_offset=0;
                    if(right<=c.low_offset_hz||left>=c.high_offset_hz)
                        dial_offset=(c.low_offset_hz+c.high_offset_hz-left-right)/2.;
                }
                const double carrier=c.if_hz+dial_offset;
                const double shift=wide?if_center_hz-carrier:invert?carrier:-carrier;
                auto source_low=std::clamp(c.if_hz+static_cast<double>(c.low_offset_hz),0.,sample_rate/2.);
                auto source_high=std::clamp(c.if_hz+static_cast<double>(c.high_offset_hz),0.,sample_rate/2.);
                if(wide) {
                    source_low=std::max(source_low,c.if_hz+dial_offset-width/2.);
                    source_high=std::min(source_high,c.if_hz+dial_offset+width/2.);
                } else if(in.radio.rx_mode==Mode::lsb) {
                    source_low=std::max(source_low,c.if_hz+dial_offset-width);
                    source_high=std::min(source_high,c.if_hz+dial_offset);
                } else {
                    source_low=std::max(source_low,c.if_hz+dial_offset);
                    source_high=std::min(source_high,c.if_hz+dial_offset+width);
                }
                // Translation beyond Nyquist would fold an RF component back
                // into the passband. Trim at the output Nyquist boundaries.
                if(!invert) {
                    source_low=std::max(source_low,-shift);
                    source_high=std::min(source_high,sample_rate/2.-shift);
                    covered_low=std::clamp(source_low+shift,0.,sample_rate/2.);
                    covered_high=std::clamp(source_high+shift,0.,sample_rate/2.);
                } else {
                    source_low=std::max(source_low,shift-sample_rate/2.);
                    source_high=std::min(source_high,shift);
                    covered_low=std::clamp(shift-source_high,0.,sample_rate/2.);
                    covered_high=std::clamp(shift-source_low,0.,sample_rate/2.);
                }
                if(source_low<source_high&&covered_low<covered_high) {
                    const auto source_filter=bandpass(source_low,source_high);
                    // Filter out every captured component beyond the indexed
                    // coverage. The Hilbert pair then translates surviving
                    // RF components into the newly tuned 12 kHz IF.
                    std::array<float,block_size+2*hilbert_radius> filtered_samples{};
                    for(std::size_t j=0;j<filtered_samples.size();++j) {
                        const auto center=replay_halo+j-hilbert_radius;
                        filtered_samples[j]=filter_at(padded,center,source_filter);
                    }
                    for(std::size_t i=0;i<block_size;++i) {
                        const auto center=i+hilbert_radius;
                        const float real=filtered_samples[center];
                        const auto clock_sample=absolute_sample+static_cast<std::int64_t>(i);
                        const double phase=oscillator_phase(shift,clock_sample);
                        if(std::abs(shift)<1e-9)out.samples[i]=real;
                        else {
                            double quadrature=0;
                            for(int k=-static_cast<int>(hilbert_radius);
                                k<=static_cast<int>(hilbert_radius);k+=2) {
                                const double h=hilbert[k+hilbert_radius];
                                quadrature+=filtered_samples[static_cast<std::size_t>(
                                    static_cast<std::int64_t>(center)+k)]*h;
                            }
                            out.samples[i]=real*static_cast<float>(std::cos(phase))+
                                (invert?1.f:-1.f)*static_cast<float>(quadrature*std::sin(phase));
                        }
                    }
                    // Only recorded PCM needs converting here. Flat fill
                    // and added noise use the converted density above.
                    if(choice.recording_scale)
                        for(auto& sample:out.samples)sample*=*choice.recording_scale;
                    out.source=c.entry.low_hz==c.entry.high_hz?Source::recording:Source::noise;
                    recorded=true;
                } else out.source=Source::quiet;
            } else out.source=Source::invalid;
        } else if(!invalid) {
            bool active=false;
            if(generated_available(in))for(const auto& g:generated) {
                if(g.samples.empty())continue;
                const auto slot=static_cast<std::int64_t>(std::floor(utc/g.slot_s));
                const double slot_start=slot*g.slot_s;
                // The native analytic envelope has unit peak. Its real
                // projection has half the power, excluding the key ramps.
                const float scale=static_cast<float>(std::numbers::sqrt2*
                    practice::from_snr(practice::level(slot,g.level_offset)));
                const auto first=static_cast<std::int64_t>(
                    std::llround((utc-slot_start-g.offset_s)*8000.));
                for(std::size_t i=0;i<block_size;++i) {
                    const auto sample=first+static_cast<std::int64_t>(i*8000/sample_rate);
                    if(sample<0||static_cast<std::uint64_t>(sample)>=g.samples.size())continue;
                    const double rf_offset=g.center_hz-in.radio.rx_hz+g.audio_hz;
                    if(in.radio.rx_mode==Mode::if12&&
                       std::abs(rf_offset)>in.radio.bandwidth_hz/2.0)continue;
                    if(in.radio.rx_mode==Mode::usb&&
                       (rf_offset<0.||rf_offset>in.radio.bandwidth_hz))continue;
                    if(in.radio.rx_mode==Mode::lsb&&
                       (rf_offset>=0.||-rf_offset>in.radio.bandwidth_hz))continue;
                    active=true;
                    const double rel=(in.radio.rx_mode==Mode::if12?if_center_hz+
                        rf_offset:(in.radio.rx_mode==Mode::lsb?-rf_offset:rf_offset));
                    const auto clock_sample=absolute_sample+static_cast<std::int64_t>(i);
                    const auto z=g.samples[sample];
                    const double angle=oscillator_phase(rel,clock_sample);
                    out.samples[i]+=scale*(z.real()*static_cast<float>(std::cos(angle))-
                                             z.imag()*static_cast<float>(std::sin(angle)));
                }
            }
            out.source=active||generated_available(in)?Source::generated:Source::quiet;
        } else out.source=Source::invalid;
        if(recorded) {
            const auto noise_filter=bandpass(covered_low,covered_high);
            std::array<float,block_size+2*filter_radius> padded_noise{};
            for(std::size_t i=0;i<padded_noise.size();++i) {
                padded_noise[i]=noise_at(noise_first+static_cast<std::int64_t>(i))*rms;
            }
            for(std::size_t i=0;have_noise&&i<block_size;++i) {
                const auto center=filter_radius+i;
                const auto inband=filter_at(padded_noise,center,noise_filter);
                out.samples[i]+=padded_noise[center]-inband;
            }
        } else {
            for(std::size_t i=0;i<block_size;++i)
                if(have_noise)out.samples[i]+=rms*noise_at(sample_time+i);
        }
        return rms;
    }
};

Replay::Replay():impl_(std::make_unique<Impl>(true)){}
Replay::Replay(bool use_library):impl_(std::make_unique<Impl>(use_library)){}
Replay::~Replay()=default;
Replay::Replay(Replay&&) noexcept=default;
Replay& Replay::operator=(Replay&&) noexcept=default;
float Replay::render(const Input& in,double utc,Output& out,std::span<std::complex<float>> rf) {
    if(!impl_){out={};out.source=Source::invalid;return reference_noise_rms;}
    const float rms=impl_->render(in,utc,out);
    if(in.radio.rx_mode==Mode::am||in.radio.rx_mode==Mode::fm) {
        if(rf.size()!=block_size)out.source=Source::invalid;
        else if(out.source==Source::recording||out.source==Source::noise) {
            // Downconvert the real IF at Fs/4. The shared complex receive
            // filter rejects the negative-frequency image at Fs/2.
            constexpr std::complex<float> lo[]={{2,0},{0,-2},{-2,0},{0,2}};
            const auto first=std::llround(utc*sample_rate);
            for(std::size_t i=0;i<block_size;++i)rf[i]=out.samples[i]*lo[(first+i)%4];
        } else std::fill(rf.begin(),rf.end(),std::complex<float>{});
        out.samples.fill(0);
    }
    return rms;
}

} // namespace datapump::virtual_radio
