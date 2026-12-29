#pragma once

// Reconstruct the archived study tables using Trial's native keyed waveform.
// Each command writes only to stdout. Run from the repository root.
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <fstream>
#include <limits>
#include "matrix/so131_exciter.hpp"
#include "matrix/tone_observation.hpp"

namespace {
constexpr int hold=1280;  // 160 ms at 8 ksample/s
constexpr int per_word=128;
constexpr std::array<int,3> probes{256,640,1024};

// Check the two derived receive files against the original stream, then
// the DATA-only reconstruction against both its bytes and the field table.
int check_references() {
    if (std::endian::native!=std::endian::little || sizeof(Complex)!=8)
        throw std::runtime_error("Reference files require little-endian PCM and float32 IQ");
    const fs::path root=archive;
    const auto compare=[&](const char* name,const auto& samples,size_t header=0) {
        std::ifstream input(root/name,std::ios::binary);
        const auto bytes=samples.size()*sizeof(samples[0]);
        std::vector<char> raw(bytes);
        if (!input.seekg(header).read(raw.data(),bytes) || input.peek()!=std::char_traits<char>::eof() ||
            std::memcmp(samples.data(),raw.data(),bytes))
            throw std::runtime_error(std::string("Changed reference: ")+name);
        std::cout<<name<<" matches "<<samples.size()<<" samples\n";
    };
    const auto received=read_adpcm(root/"captures/ARc-01.adpcm");
    if (received.size()<624000+348000) throw std::runtime_error("Short Arkansas recording");
    compare("captures/SO-131-NG5P-034551-UTC.wav",std::span(received).subspan(624000,348000),44);
    const Excerpt cut{"ARc-01","AR131.orbit",3724,1407618,1798515946.,36,0};
    compare("analysis/matched.cf32",convert(root,cut,-1290.).iq);

    Trial t(1,0,false);
    detail::TransmissionWordContext train(t.p,t.key,t.first,utc_opening_address(t.opening,t.p),t.words);
    const auto w=train.prepare(0);
    AudioWaveform wave(t.p,w.schedule,w.payload,1.f,0,w.adjacent);
    constexpr size_t length=7680; // 160 ms at 48 ksample/s
    if (wave.size_samples()!=per_word*length) throw std::runtime_error("Changed DATA length");
    auto inverse=detail::so131_precompensation(t.p,true);
    const double shift=1531.25-t.p.transmit_audio_center_hz();
    constexpr double tau=2*std::numbers::pi;
    std::vector<std::int16_t> pcm(wave.size_samples());
    std::array<float,1024> samples;
    std::array<double,1024> phase;
    static_assert(per_word*length%1024==0);
    for (size_t a=0;a<pcm.size();a+=samples.size()) {
        for (size_t j=0;j<phase.size();++j)
            phase[j]=std::remainder(tau*(a+j)*shift/48000.,tau);
        if (detail::render_so131(inverse,wave,samples,a,phase)!=samples.size())
            throw std::runtime_error("Incomplete DATA render");
        for (size_t j=0;j<samples.size();++j) {
            if (!(std::abs(samples[j])<=1.f)) throw std::runtime_error("Invalid DATA amplitude");
            pcm[a+j]=std::lround(32500.f*samples[j]);
        }
    }
    compare("station/DATA-reconstructed.s16",pcm);
    std::ifstream command(root/"analysis/command.tsv");
    std::string line;
    std::getline(command,line);
    double worst=0.;
    for (size_t i=0;i<per_word;++i) {
        double energy=0.;
        for (auto sample:std::span(pcm).subspan(i*length,length)) energy+=double(sample)*sample;
        const double db=10*std::log10(energy/(length*32768.*32768.));
        if (!std::getline(command,line) || line.find_last_of('\t')==std::string::npos || std::stoul(line)!=i)
            throw std::runtime_error("Missing command measurement");
        const double error=std::abs(db-std::stod(line.substr(line.find_last_of('\t')+1)));
        if (!(error<=.000005)) throw std::runtime_error("Changed per-tone DATA power");
        worst=std::max(worst,error);
    }
    std::cout<<per_word<<" tone powers match, largest difference "<<worst<<" dB\n";
    return 0;
}

double frequency(const IQ& samples, size_t i) {
    return i ? std::arg(samples[i]*std::conj(samples[i-1]))/rad : 0.;
}

IQ deployed_drive(const Trial& trial) {
    auto z=trial.ideal;
    auto inverse=detail::so131_precompensation(trial.p,false);
    for (auto& x:z) x*=Sample(std::polar(1.,inverse.correction(x)));
    return z;
}

double median(std::vector<double> values) {
    std::ranges::sort(values);
    const auto n=values.size();
    return .5*(values.at(n/2)+values.at((n-1)/2));
}

using Row=std::array<double,3>;
struct Measurements {
    std::array<Row,per_word> peaks{};
    std::array<bool,per_word> usable{};
    std::vector<double> drive;
    double max_error=0.;

    explicit Measurements(const Trial& trial) {
        auto z=deployed_drive(trial);
        for (size_t i=0;i<z.size();++i) drive.push_back(frequency(z,i));
        std::ifstream drift(fs::path(archive)/"analysis/drift.tsv");
        std::ifstream command(fs::path(archive)/"analysis/command.tsv");
        std::string line;
        std::getline(drift,line);
        std::getline(command,line);
        for (int i=0;i<per_word;++i) {
            int index;
            double target,bound,retune,level,movement;
            auto& y=peaks[i];
            if (!(drift>>index>>target>>bound>>retune>>level>>y[0]>>y[1]>>y[2]>>movement>>usable[i]) ||
                index!=i || target!=trial.targets.at(i))
                throw std::runtime_error("Invalid tone track or changed transmitted order");
            Row u;
            if (!(command>>index>>target>>u[0]>>u[1]>>u[2]) || index!=i || target!=trial.targets.at(i))
                throw std::runtime_error("Invalid command table");
            std::getline(command,line);
            for (int j=0;j<3;++j)
                max_error=std::max(max_error,std::abs(u[j]-drive.at(i*hold+probes[j])));
        }
    }
};

// For each pole, fit the zero-state response, a constant offset and the
// transient from an unknown starting state. Center the two regressors to
// eliminate the intercept before solving the 2 by 2 normal equations.
struct Fit {
    double tau=0., g=0., center=0., initial=0., mse=std::numeric_limits<double>::infinity();
    int start=0;
};

Fit fit_response(const Measurements& m, int first, int end) {
    Fit best;
    for (int ms=80;ms<=2000;ms+=5) {
        const double tau=ms*.001, a=std::exp(-1./(8000*tau));
        std::vector<Row> rows;
        double b=0., sx=0., se=0., sy=0.;
        for (int i=first;i<end;++i) {
            int j=0;
            for (int k=0;k<hold;++k) {
                const double x=m.drive[i*hold+k]-b;
                if (m.usable[i] && j<3 && k==probes[j]) {
                    const double e=std::exp(-((i-first)*hold+k)/(8000*tau));
                    const double y=m.peaks[i][j++];
                    rows.push_back({x,e,y});
                    sx+=x; se+=e; sy+=y;
                }
                b+=(1.-a)*x;
            }
        }
        const double n=rows.size();
        if (n<3) throw std::runtime_error("Insufficient tone measurements");
        double xx=0., ee=0., xe=0., xy=0., ey=0.;
        for (auto [x,e,y]:rows) {
            x-=sx/n; e-=se/n; y-=sy/n;
            xx+=x*x; ee+=e*e; xe+=x*e; xy+=x*y; ey+=e*y;
        }
        const double det=xx*ee-xe*xe;
        if (!(det>0.)) throw std::runtime_error("Degenerate fit");
        const double g=(xy*ee-ey*xe)/det, c=(ey*xx-xy*xe)/det;
        const double center=(sy-g*sx-c*se)/n;
        double squared=0.;
        for (auto [x,e,y]:rows) squared+=std::pow(y-(g*x+center+c*e),2);
        if (squared/n<best.mse) best={tau,g,center,-c/g,squared/n,first};
    }
    return best;
}

auto predictions(const Measurements& m, const Fit& fit) {
    std::array<Row,per_word> result{};
    const double a=std::exp(-1./(8000*fit.tau));
    double b=fit.initial;
    for (int i=fit.start;i<per_word;++i) {
        int j=0;
        for (int k=0;k<hold;++k) {
            const double x=m.drive[i*hold+k]-b;
            if (j<3 && k==probes[j]) result[i][j++]=fit.g*x+fit.center;
            b+=(1.-a)*x;
        }
    }
    return result;
}

int report_fits() {
    const Measurements m(Trial(1,0,false));
    const auto early=fit_response(m,5,80), late=fit_response(m,80,128);
    std::cout<<"# max_8k_vs_48k_command_error_Hz "<<m.max_error<<'\n'
             <<"fit\tfirst\tend_exclusive\tpoints\tgain\ttau_s\tcenter_Hz\tinitial_Hz"
               "\tRMSE_Hz\tmedian_residual_Hz\tmedian_abs_movement_error_Hz\n";
    const auto report=[&](const char* label, const Fit& f, int first, int end) {
        auto prediction=predictions(m,f);
        std::vector<double> residual, movement;
        double sum=0.;
        for (int i=first;i<end;++i) if (m.usable[i]) {
            const auto& y=m.peaks[i];
            const auto& p=prediction[i];
            for (int j=0;j<3;++j) {
                residual.push_back(y[j]-p[j]);
                sum+=std::pow(y[j]-p[j],2);
            }
            movement.push_back(std::abs((y[2]-y[0])-(p[2]-p[0])));
        }
        std::cout<<label<<'\t'<<first<<'\t'<<end<<'\t'<<residual.size()<<'\t'<<f.g<<'\t'<<f.tau
                 <<'\t'<<f.center<<'\t'<<f.initial<<'\t'<<std::sqrt(sum/residual.size())
                 <<'\t'<<median(residual)<<'\t'<<median(movement)<<'\n';
    };
    report("early",early,5,80);
    report("early_on_holdout",early,80,128);
    report("late_refit",late,80,128);
    return 0;
}

// The original inexpensive 1 ms screening proxy is separate from the
// full-rate smoothed waveform and bit decisions used in the sensitivity runs.
double projection(const Trial& trial, double shift, double leak=0.) {
    const double a=std::exp(-.001/relaxation), decay=std::exp(-.001*leak);
    double estimate=0., state=0., sum=0.;
    for (double target:trial.targets) {
        const double desired=target+shift;
        for (int k=0;k<160;++k) {
            const double u=std::clamp(estimate+desired/(gain*a),-1000.,937.5);
            estimate=(estimate+(1.-a)*(u-estimate))*decay;
            const double received=gain*a*(u-state);
            state+=(1.-a)*(u-state);
            if (k<32 || k>=128) continue;
            const double x=std::numbers::pi*(received-desired)/62.5;
            sum+=std::abs(x)<1.e-8 ? 1. : std::pow(std::sin(x)/x,2);
        }
    }
    return sum/(96*trial.targets.size());
}

int report_offsets() {
    std::cout<<"words\tsequence\tbest_shift_Hz\tbest_score\tzero_score\tplus31.25_score"
               "\tplus31.25_leak0.05\tplus31.25_leak0.2\n";
    for (int count:{1,3,9}) for (int seq=0;seq<4;++seq) {
        const Trial trial(count,seq,false);
        double best=-1., shift=0.;
        for (int k=-5;k<=5;++k) {
            const double score=projection(trial,k*31.25);
            if (score>best) { best=score; shift=k*31.25; }
        }
        std::cout<<count<<'\t'<<seq<<'\t'<<shift<<'\t'<<best<<'\t'<<projection(trial,0.)
                 <<'\t'<<projection(trial,31.25)<<'\t'<<projection(trial,31.25,.05)
                 <<'\t'<<projection(trial,31.25,.2)<<'\n';
    }
    return 0;
}

int report_tracks() {
    const Trial trial(1,0,false);
    const Measurements m(trial);
    // Preserve the rounded coefficients originally used to publish tracks.tsv.
    const auto fit=predictions(m,Fit{.555,1.2499,-8.53317,70.3548,0.,5});
    const auto shifted=trial.candidate(125.), down=trial.relay(shifted,false);
    std::cout<<"interval\tfit32_Hz\tfit80_Hz\tfit128_Hz\tshifted_bound_fraction"
               "\tshifted_downlink80_minus125_Hz\n"<<std::fixed<<std::setprecision(4);
    for (int i=0;i<per_word;++i) {
        int hits=0;
        for (int k=256;k<1024;++k) {
            const double f=frequency(shifted,i*hold+k);
            hits+=f< -999.99 || f>937.49;
        }
        std::cout<<i;
        if (i<5) std::cout<<"\tNA\tNA\tNA";
        else for (double f:fit[i]) std::cout<<'\t'<<f;
        std::cout<<'\t'<<hits/768.<<'\t'<<frequency(down,i*hold+640)-125.<<'\n';
    }
    return 0;
}

int report_blocks() {
    std::cout<<"sequence\tcase\tblock\tmean_target_Hz\tbound_tones"
               "\tover_one_spacing_at_midpoint\tmedian_abs_midpoint_error_Hz\n";
    for (int seq=0;seq<4;++seq) for (std::string model:{"nominal","stress","rescue","faster"}) {
        const Trial trial(9,seq,model=="stress" || model=="rescue");
        const double shift=model=="rescue" ? 125. : 0.;
        const auto command=shift ? trial.candidate(shift) : deployed_drive(trial);
        const auto down=trial.signal(model=="nominal" ? "deployed" : model,shift);
        for (int block=0;block<9;++block) {
            int hits=0, large=0;
            double sum=0.;
            std::vector<double> errors;
            for (int i=block*per_word;i<(block+1)*per_word;++i) {
                for (int k=256;k<=1024;++k) {
                    const double u=frequency(command,i*hold+k);
                    if (u<=-999.98 || u>=937.48) { ++hits; break; }
                }
                const double target=trial.targets[i];
                sum+=target;
                errors.push_back(std::abs(frequency(down,i*hold+640)-target-shift));
                large+=errors.back()>=62.5;
            }
            std::cout<<seq<<'\t'<<model<<'\t'<<block+1<<'\t'<<sum/per_word<<'\t'<<hits
                     <<'\t'<<large<<'\t'<<median(errors)<<'\n';
        }
    }
    return 0;
}
} // namespace
