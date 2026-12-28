#include "datapump/crypto.hpp"
#include "datapump/matrix/modem.hpp"
#include "matrix/fm_exciter.hpp"
#include "matrix/fm_relay.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {

void require(bool condition, std::string_view message) {
    if (!condition) throw std::runtime_error(std::string(message));
}

void sampled_relay(const datapump::matrix::Profile& p,const datapump::Crypto& key) {
    using namespace datapump::matrix;
    const std::array<std::uint16_t,1> words{0x2a5};
    const auto data=p.word_samples(0);
    const auto render=[&](const FmRelay& fm) {
        Simulation sim;
        sim.fm_relay=fm;
        sim.carrier_hz=0.;
        std::vector<Sample> iq(data+120*p.iq_rate()/1000);
        detail::render_fm_relay(iq,p,key,0,{},words,sim,{});
        return iq;
    };
    FmRelay fm;
    const auto baseline=render(fm);
    fm.sample_seconds=.25;
    fm.samples={{65.,1.}};
    fm.uplink_cn0_db_hz=40.;
    require(render(fm)==baseline,"Sampled steady uplink changed FM or used the static capture gate");
    fm.samples={{65.,-1.}};
    const auto inverted=render(fm);
    require(std::equal(inverted.begin(),inverted.end(),baseline.begin(),
        [](auto a,auto b){return a==-b;}),"A signed downlink field failed to reverse phase");
    fm.samples={{65.,1.},{65.,0.},{65.,1.},{65.,1.},{45.,1.}};
    const auto gated=render(fm);
    const auto quiet=[&](unsigned a,unsigned b) {
        return std::all_of(gated.begin()+a,gated.begin()+b,[](auto z){return z==Sample{};});
    };
    require(!quiet(500,1500)&&quiet(2200,3900)&&!quiet(4300,5700)&&quiet(8100,gated.size()),
            "FM trace lost an outage, reopening, capture loss or hang cutoff");
    fm.samples={{65.,std::numeric_limits<double>::quiet_NaN()}};
    const auto invalid=[&] {
        try {detail::validate_fm_samples(fm);} catch(const std::invalid_argument&) {return true;}
        return false;
    };
    require(invalid(),"Nonfinite FM trace accepted");
    fm.samples.assign(fm_sample_limit+1,{});
    require(invalid(),"Oversized FM trace accepted");
    fm.samples.resize(1);
    fm.sample_seconds=0.;
    require(invalid(),"Missing FM trace cadence accepted");
    fm.sample_seconds=.125;
    fm.path=FmPath::limiter;
    // Both models consume RF path samples. Only the audio repeater
    // synthesizes its input from the word schedule. A direct limiter
    // with no incident IQ must stay silent even with an open path.
    require(!invalid(),"Valid sampled limiter rejected");
    const auto silent=render(fm);
    require(std::ranges::all_of(silent,[](auto z){return z==Sample{};}),
            "FM audio synthesis leaked into a direct limiter");
    fm.samples.front().uplink_cn0_db_hz=std::numeric_limits<double>::infinity();
    require(invalid(),"Nonfinite limiter C/N0 accepted");
    fm.samples.front().uplink_cn0_db_hz=65.;
    fm.discriminator_highpass_hz=501.;
    require(invalid(),"Out-of-range limiter discriminator accepted");
    fm.discriminator_highpass_hz=300.;
    fm.path=FmPath::audio;
    require(invalid(),"Direct limiter response leaked into FM audio");
}

std::vector<std::complex<double>> relay_sideband(
    const datapump::matrix::Profile& profile, const datapump::Crypto& key,
    std::optional<std::uint16_t> position, bool asymmetric, double ssb_half_width_hz=1100.,
    double low=300., double high=2750., double scale=1.) {
    using namespace datapump::matrix;
    auto schedule = make_schedule(profile, key, 0);
    if(position)for (auto& tone : schedule.tones) tone.position[0] = *position;
    const auto payload = schedule.word_mask; // select the word-zero lane
    const AudioWaveform waveform(profile, schedule, payload, 1.f);
    const auto frames = waveform.size_samples();
    require(frames % 6 == 0, "FM relay fixture does not align to its 8 kHz capture clock");
    std::vector<Sample> received(frames / 6);
    FmRelay relay_config;
    relay_config.uplink_cn0_db_hz = 140.; // negligible noise; retain the real RF/discriminator/filter path
    relay_config.asymmetric = asymmetric;
    relay_config.ssb_half_width_hz = ssb_half_width_hz;
    relay_config.voice_low_hz = low;
    relay_config.voice_high_hz = high;
    relay_config.deviation_scale = scale;
    detail::FmRepeater relay(relay_config, profile, 0x51f15eULL);
    detail::FmExciter exciter(asymmetric,profile.fm_compact);
    std::array<float, 1536> audio{};
    std::size_t output = 0;
    for (std::size_t first = 0; first < frames;) {
        const auto n = std::min(audio.size(), frames - first);
        auto chunk = std::span(audio).first(n);
        require(exciter.render(waveform, chunk, first, fm::playback_amplitude) == n,
                "FM relay fixture could not render canonical audio");
        for (std::size_t i = 0; i < n; i += 6) {
            for (std::size_t j = 0; j < 6; ++j) relay.push(chunk[i + j]);
            received[output++] = relay.sample();
        }
        first += n;
    }
    require(output == received.size(), "FM relay fixture produced the wrong sample count");

    // For fixed lanes measure the settled middle. For a real keyed
    // sequence include every transition and drain the receive FIR. Only
    // its fixed group delay is compensated, without fitting to payload.
    const unsigned delay=position?0:(216-5)/6;
    for(unsigned i=0;i<delay;++i) {
        for(int j=0;j<6;++j)relay.push(0.f);
        received.push_back(relay.sample());
    }
    const auto tone_frames = profile.audio_samples(profile.tone_samples()) / 6;
    const auto guard = position ? std::min<std::size_t>(96, tone_frames / 4) : 0;
    const auto begin = guard;
    const auto end = tone_frames - guard;
    std::vector<std::complex<double>> projections;
    projections.reserve(schedule.tones.size());
    for (std::size_t tone = 0; tone < schedule.tones.size(); ++tone) {
        const auto target_hz=profile.position_hz(schedule.tones[tone].position[0]);
        const auto tone_start = profile.audio_samples(profile.tone_offset(tone, schedule.ordinal)) / 6+delay;
        require(tone_start+end<=received.size(),"Tone projection escaped the drained FM stream");
        std::complex<double> average{};
        std::size_t samples = 0;
        for (std::size_t n = begin; n < end; ++n) {
            const double phase = 2.0 * std::numbers::pi_v<double> * target_hz * n / 8000.0;
            average += static_cast<std::complex<double>>(received[tone_start + n]) *
                       std::polar(1.0, -phase);
            ++samples;
        }
        require(samples != 0, "FM relay fixture has no steady tone interval");
        average /= static_cast<double>(samples);
        // Remove only the known quarter-cycle key and the decimator
        // phase (sixth sample of each block, 216-frame group delay).
        const double expected = 2.*std::numbers::pi*(schedule.tones[tone].phase_quarters*.25 +
                                                     target_hz*(5.+6.*delay-216.)/48000.);
        projections.push_back(average*std::polar(1.,-expected));
    }
    return projections;
}

}

int main() {
    using namespace datapump::matrix;
    try {
        Profile profile;
        profile.waveform = Waveform::mid_15_62;
        profile.copies = 1;
        profile.nominal_shift_hz = 100;
        profile.coded_mfsk = true;
        profile.mfsk_looks = 4;
        profile.fm_compact=true;
        const auto key = datapump::Crypto::amateur();
        sampled_relay(profile,key);
        const auto schedule = make_schedule(profile, key, 0);
        const AudioWaveform waveform(profile, schedule, 0x2a5, 1.f);
        std::vector<float> whole(waveform.size_samples());
        detail::FmExciter exciter;
        const auto rendered = exciter.render(waveform, whole, 0, .6f);
        require(rendered == whole.size(), "FM-D did not render the complete word");
        require(std::ranges::all_of(whole, [](float value) {
            return std::isfinite(value) && std::abs(value) <= .60001f;
        }), "FM-D exceeded its normalized amplitude bound");
        require(std::ranges::any_of(whole, [](float value) { return std::abs(value) > .02f; }),
                "FM-D output was unexpectedly silent");

        detail::FmExciter chunked;
        std::vector<float> chunks(whole.size());
        constexpr std::size_t chunk_size = 113;
        for (std::size_t first = 0; first < chunks.size(); first += chunk_size) {
            const auto count = chunked.render(waveform, std::span(chunks).subspan(first,
                std::min(chunk_size, chunks.size() - first)), first, .6f);
            require(count == std::min(chunk_size, chunks.size() - first),
                    "FM-D chunk render made incomplete progress");
        }
        for (std::size_t i = 0; i < whole.size(); ++i)
            require(std::abs(whole[i] - chunks[i]) < 2e-6f,
                    "FM-D result changed at an audio callback boundary");

        detail::FmExciter symmetric(false);
        std::vector<float> control(whole.size());
        require(symmetric.render(waveform, control, 0, .6f) == control.size(),
                "symmetric FM-D control did not render the complete word");
        double difference = 0.0;
        for (std::size_t i = 0; i < whole.size(); ++i)
            difference += std::abs(static_cast<double>(whole[i] - control[i]));
        require(difference > 1.0, "asymmetric FM-D control had no observable harmonic effect");

        // Absolute reconstruction check, independent of the coefficient table.
        // The canonical train fades to zero at both ends. Any DC accumulation
        // left by clipping phase differences or by stale glide coefficients
        // appears directly in the integral, even across callback boundaries.
        double angle=0, peak=0;
        for (float sample : chunks) {
            angle += (sample/.6f)*(fm::deviation_hz-fm::access_deviation_hz)*
                     (2.*std::numbers::pi/48000.);
            peak=std::max(peak,std::abs(angle));
        }
        std::cout<<"Keyed word net phase "<<angle<<" rad, peak "<<peak<<" rad\n";
        require(std::abs(angle)<.001 && peak>1.5 && peak<4.001,
                "FM-D phase failed to close across keyed changes");

        // Random access and tiny final callbacks have no hidden state.
        for (auto i : {std::size_t{0},std::size_t{1},std::size_t{32},
                       whole.size()/2,whole.size()-2,whole.size()-1}) {
            float value=0;
            require(chunked.render(waveform,std::span(&value,1),i,.6f)==1 &&
                    std::abs(whole[i]-value)<2e-6f, "single frame changed FM-D phase");
        }
        require(!chunked.render(waveform,chunks,0,std::numeric_limits<float>::quiet_NaN()) &&
                !chunked.render(waveform,chunks,0,1.01f) &&
                !chunked.render(waveform,chunks,whole.size(),.6f),
                "FM-D accepted invalid drive or out of range request");

        detail::FmExciter muted;
        std::vector<float> silence(whole.size(), 1.f);
        require(muted.render(waveform, silence, 0, 0.f) == silence.size(),
                "zero-amplitude FM-D did not preserve render progress");
        require(std::ranges::all_of(silence, [](float value) { return value == 0.f; }),
                "zero-amplitude FM-D emitted nonzero audio");

        // Retain the full grid as a controlled comparison in simulation.
        profile.fm_compact=false;
        // Measure the modulation through the same conditional limiter,
        // discriminator, voice filtering and downlink channelizer used by
        // the FM satellite simulator. Sweep every 62.5 Hz tone in the
        // ordinary ~2 kHz Matrix channel at the live 1650 Hz audio center
        // and nominal playback amplitude. Project and average each known-key
        // keyed tone independently, then remove the known key to check
        // coherent use of that sideband across the entire grid.
        require(profile.position_count()==32 && profile.transmit_audio_center_hz()==fm::audio_center_hz,
                "FM-D sweep missed the live channel");
        double minimum_gain_db = std::numeric_limits<double>::infinity();
        double total_gain_db = 0.0;
        double total_asymmetric_power = 0.0, total_symmetric_power = 0.0;
        double minimum_asymmetric_power = std::numeric_limits<double>::infinity();
        double minimum_symmetric_power = std::numeric_limits<double>::infinity();
        unsigned measured = 0;
        std::complex<double> coherent{};
        double magnitude=0.;
        const auto first_position = profile.position_begin();
        for (std::size_t lane = 0; lane < profile.position_count(); ++lane) {
            const auto position = static_cast<std::uint16_t>(first_position + lane * profile.position_stride());
            const auto shaped = relay_sideband(profile, key, position, true, 1200.);
            const auto sinusoidal = relay_sideband(profile, key, position, false, 1200.);
            require(shaped.size() == sinusoidal.size(),
                    "FM relay asymmetric and symmetric tone counts differ");
            double asymmetric_mean = 0.0, symmetric_mean = 0.0;
            for (std::size_t tone = 0; tone < shaped.size(); ++tone) {
                const double a=std::norm(shaped[tone]), s=std::norm(sinusoidal[tone]);
                coherent+=shaped[tone];
                magnitude+=std::sqrt(a);
                require(a > 0.0 && s > 0.0,
                        "FM relay first-sideband projection was not measurable");
                const double gain_db = 10.0 * std::log10(a / s);
                minimum_gain_db = std::min(minimum_gain_db, gain_db);
                total_gain_db += gain_db;
                asymmetric_mean += a;
                symmetric_mean += s;
                minimum_asymmetric_power = std::min(minimum_asymmetric_power, a);
                minimum_symmetric_power = std::min(minimum_symmetric_power, s);
                ++measured;
            }
            std::cout << profile.position_hz(position) + fm::audio_center_hz + fm::full_grid_translation_hz
                      << " Hz, projected " << asymmetric_mean/shaped.size()
                      << " vs " << symmetric_mean/sinusoidal.size() << '\n';
            total_asymmetric_power += asymmetric_mean / shaped.size();
            total_symmetric_power += symmetric_mean / sinusoidal.size();
        }
        const double mean_gain_db = total_gain_db / measured;
        const double mean_asymmetric_power = total_asymmetric_power / profile.position_count();
        const double mean_symmetric_power = total_symmetric_power / profile.position_count();
        std::cout << "FM-D relay upper first-sideband: mean power " << mean_asymmetric_power
                  << " vs symmetric " << mean_symmetric_power << ", minimum per-tone power "
                  << minimum_asymmetric_power << " vs symmetric " << minimum_symmetric_power
                  << "; asymmetry gain min " << minimum_gain_db << " dB, mean " << mean_gain_db
                  << " dB over " << measured << " keyed tone projections\n";
        std::cout<<"Key-corrected phase concentration "<<std::abs(coherent)/magnitude
                 <<", coherent power "<<std::norm(coherent/double(measured))
                 <<", gain of mean powers "<<10.*std::log10(mean_asymmetric_power/mean_symmetric_power)
                 <<" dB\n";
        require(std::abs(coherent)>.98*magnitude, "keyed first sideband lost phase coherence");
        require(-10.*std::log10(mean_asymmetric_power) <= datapump::matrix::fm::sideband_loss_db &&
                mean_asymmetric_power > .30 && minimum_asymmetric_power > .09,
                "FM-D absolute usable energy no longer supports the planning allowance or edge tones");
        require(minimum_gain_db > -0.15,
                "asymmetric FM-D materially reduced positive first-sideband efficiency");
        require(mean_symmetric_power>.24 && mean_gain_db > .65,
                "asymmetric FM-D did not improve positive first-sideband efficiency on average");

        // Measure usable power and phase after the 2.2 kHz SSB receiver.
        // Hold the keyed symbol for 64 ms on both orthogonal grids.
        for (auto waveform : {Waveform::mid_15_62, Waveform::mid_15_31}) {
            auto compact=profile;
            compact.fm_compact=true;
            compact.waveform=waveform;
            compact.mfsk_looks=waveform==Waveform::mid_15_31 ? 2 : 4;
            compact.validate();
            const auto lanes=compact.position_count();
            require(lanes==16 && lanes*compact.tone_spacing_hz()==(compact.fm_half_khz()?500.:1000.) &&
                    compact.position_hz(compact.position_begin())+fm::sideband_center_hz==400.,
                    "compact FM-D placement escaped its low-frequency region");
            double total=0., sine=0., worst=1., mag=0.;
            std::complex<double> sum{};
            unsigned count=0;
            for (std::size_t j=0;j<lanes;++j) {
                const auto position=compact.position_begin()+j*compact.position_stride();
                const auto shaped=relay_sideband(compact,key,position,true);
                const auto control=relay_sideband(compact,key,position,false);
                for (std::size_t i=0;i<shaped.size();++i) {
                    total+=std::norm(shaped[i]);
                    sine+=std::norm(control[i]);
                    worst=std::min(worst,std::norm(shaped[i]));
                    sum+=shaped[i];
                    mag+=std::abs(shaped[i]);
                    ++count;
                }
            }
            std::cout<<lanes<<" x "<<compact.tone_spacing_hz()<<" Hz, mean power "<<total/count
                     <<", sine "<<sine/count<<", minimum "<<worst
                     <<", coherent "<<std::norm(sum/double(count))<<", concentration "<<std::abs(sum)/mag<<'\n';
            require(total/count>.43 && worst>.26 && total>1.32*sine &&
                    std::norm(sum/double(count))>.42 && std::abs(sum)>.98*mag,
                    "compact SSB grid lost useful keyed power or phase");
            if(compact.fm_half_khz())
                require(total/count>.52 && worst>.38 && std::norm(sum/double(count))>.51,
                        "500 Hz grid did not concentrate power into the wanted sideband");
            compact.mfsk_looks/=2;
            compact.copies=5;
            compact.validate();
            for(bool shaped:{false,true}) {
                const auto active=relay_sideband(compact,key,std::nullopt,shaped);
                double power=0.;
                std::complex<double> coherent{};
                for(auto z:active){power+=std::norm(z);coherent+=z;}
                power/=active.size();
                const auto keyed=std::norm(coherent/double(active.size()));
                std::cout<<compact.tone_spacing_hz()<<" Hz spacing, 32 ms with transitions, "
                         <<(shaped?"shaped":"sine")<<", visits "<<active.size()
                         <<", power "<<power<<", coherent "<<keyed<<'\n';
                const double floor=shaped?(compact.fm_half_khz()?.49:.40):.28;
                require(active.size()==160&&power>floor&&keyed>floor,
                        "FM-D lost the wanted line over complete keyed intervals");
            }
        }
        profile.fm_compact=true;
        struct VoicePath { double low, high, scale; };
        for (const auto& path : {VoicePath{300,2750,1.},VoicePath{350,2400,.8},VoicePath{250,3050,1.1}}) {
            const auto z=relay_sideband(profile,key,profile.position_begin(),true,
                                       1100.,path.low,path.high,path.scale);
            std::complex<double> sum{};
            double total=0.;
            for(auto value:z) {sum+=value;total+=std::norm(value);}
            const double coherent=std::norm(sum/double(z.size()));
            std::cout<<"400 Hz lane, voice "<<path.low<<'-'<<path.high<<" scale "<<path.scale
                     <<", mean "<<total/z.size()<<", coherent "<<coherent<<'\n';
            require(coherent>(path.scale==1.?.60:.35),"weak coherent power at the lowest keyed tone");
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
