#pragma once

// Two *physical* blocks of a blind, interleaved page. At 40 looks per
// tone only three transitions normally fit in a 2.048 s short IF history.
// The centre changes between blocks without a gap or a generation change.
// The oracle displacements are supplied only to the simulated transmitter.
void require_satellite_if_held(unsigned copies,std::array<double,2> residual) {
    using namespace datapump;
    using namespace datapump::matrix;
    using namespace std::chrono;
    const Profile p{.copies=copies,.address_mode=AddressMode::utc,.waveform=Waveform::mid_15_62,
                    .audio_carrier_hz=1650.,.coded_mfsk=true,.mfsk_looks=40,
                    .mfsk_blind_limit=5,.mfsk_page_search=true};
    const auto key=Crypto::amateur();
    const auto start=utc_data_start_at_or_after(UtcTime{seconds{1'800'000'000}},p);
    constexpr std::array<std::uint16_t,2> page{0x12e,0x2b9};
    constexpr auto lead=rate/4;
    const auto frames=p.audio_samples(p.block_samples());
    std::vector<float> data(page.size()*frames);
    matrix::detail::TransmissionWordContext tx(p,key,utc_transmit_word_address(p,start,0),
                                               utc_opening_address(start,p),page);
    double phase=0;
    for (std::size_t b=0; b<page.size(); ++b) {
        auto w=tx.prepare(b);
        const auto in=modulate_audio(p,w.schedule,w.payload,.12f,b*frames,w.adjacent);
        const auto rotate=[](auto& t) {t.phase_quarters=(t.phase_quarters+1)%4;};
        for (auto& t:w.schedule.tones) rotate(t);
        if (w.adjacent.previous) rotate(w.adjacent.previous_tone);
        if (w.adjacent.next) rotate(w.adjacent.next_tone);
        const auto quad=modulate_audio(p,w.schedule,w.payload,.12f,b*frames,w.adjacent);
        const double step=2*std::numbers::pi*(12000.+residual[b]-p.receive_audio_center_hz())/rate;
        for (std::size_t i=0; i<frames; ++i) {
            data[b*frames+i]=float(in[i]*std::cos(phase)+quad[i]*std::sin(phase));
            phase=std::remainder(phase+step,2*std::numbers::pi);
        }
    }
    const auto saved_rate=std::exchange(fixture_iq_rate,0u);
    const auto saved_passband=std::exchange(capture_passband,22000.);
    capture_segments={{0,start-milliseconds{250}}};
    const auto tail=p.receive_tail_slots(page.size(),satellite_quiet_slots);
    const auto count=lead+data.size()+tail*frames+2*rate;
    std::mt19937 noise(24173);
    streaming_capture=StreamingCaptureFixture{count,[&](std::span<float> out,std::size_t first) {
        for (std::size_t k=0; k<out.size(); ++k) {
            const auto at=first+k;
            out[k]=.016f*(float(noise())/noise.max()-.5f);
            if (at>=lead && at-lead<data.size()) out[k]+=data[at-lead];
        }
    }};
    Search search{.quiet_slots=satellite_quiet_slots,.carrier_radius_hz=290.f,.wide_offset_guard_hz=85.f,
                  .workers=2,.compute=Compute::cpu,.keep_detector=false,.spread_bins=10,
                  .carrier_slew_hz_per_second=.05f,.clock_sync=ClockSync{},
                  .mfsk_offset_windows=true,.satellite_carrier_tracking=true};
    unsigned decoded=0,quiet=0,complete=0;
    listen(p,key,search,"satellite-if-fixture",[&](SessionUpdate update) {
        if (update.processing.input_gaps) throw std::runtime_error("Held IF lost continuous capture");
        for (const auto& r:update.receipts) {
            if (r.decision==Decision::data) {
                if (decoded>=page.size() || r.payload!=page[decoded] || quiet ||
                    r.ordinal!=utc_transmit_word_address(p,start,decoded) || r.mfsk_depth!=page.size())
                    throw std::runtime_error("Displaced held IF corrupted DATA or UTC address");
                ++decoded;
            } else if (r.decision==Decision::quiet || r.decision==Decision::complete) {
                if (decoded!=page.size() || complete || r.scored_through>count/6)
                    throw std::runtime_error("Held IF scored quiet outside the capture");
                ++quiet;
                if (r.decision==Decision::complete) {
                    if (quiet!=satellite_quiet_slots)
                        throw std::runtime_error("Held IF closed before five observed quiet slots");
                    ++complete;
                }
            }
        }
    },{},{},{},{},false,[](double utc) {
        return audio::TuningSegment{0,0,utc+.2,1,0,true,{-6000,6000,0}};
    });
    streaming_capture.reset();
    capture_segments.clear();
    capture_passband=saved_passband;
    fixture_iq_rate=saved_rate;
    if (decoded!=page.size() || complete!=1)
        throw std::runtime_error("Held satellite IF ("+std::to_string(copies)+" copies) received "+std::to_string(decoded)+
            " DATA and "+std::to_string(quiet)+" quiet slots");
}

// Optional full-duration AO-7 A stress case. Keep 57 minutes of physical
// downlink streaming through the live converter. The five quiet apertures
// contain fresh additive noise. No accelerated clock or invented closure.
void require_satellite_if_ao7a() {
    using namespace datapump;
    using namespace datapump::matrix;
    using namespace std::chrono;
    // Pin the long public AO-7 A calendar returned by pass_receive_plans.
    // The seven-lane ceiling reduces to one legal lane at this duration.
    const Profile p{.copies=7,.address_mode=AddressMode::utc,.waveform=Waveform::mid_15_62,
                    .audio_carrier_hz=1650.,.rf_shift_hz=145885350.,.absolute_carrier_hz=145887000.,
                    .coded_mfsk=true,.mfsk_looks=160,.mfsk_blind_limit=7};
    const auto key=Crypto::amateur();
    const auto start=utc_data_start_at_or_after(UtcTime{seconds{1'800'000'000}},p);
    constexpr std::uint16_t payload=0x327;
    constexpr double displacement=-1260.,cn0=23.106;
    constexpr float peak=.012f;
    const AudioWaveform data(p,expected_utc_schedule(p,key,start,0),payload,peak);
    const auto frames=data.size_samples();
    if (frames!=27'525'120 || p.mfsk_interleave_depth()!=1) throw std::runtime_error("AO-7 A long IF calendar changed");
    constexpr std::size_t lead=rate/4;
    const auto count=lead+(1+satellite_quiet_slots)*frames+8*rate;
    const auto saved_rate=std::exchange(fixture_iq_rate,0u);
    const auto saved_passband=std::exchange(capture_passband,22000.);
    capture_segments={{0,start-milliseconds{250}}};
    std::mt19937 rng(277143);
    // Real PCM has one-sided noise density 2 sigma^2/Fs and power A^2/2.
    std::normal_distribution<float> noise(0,peak*std::sqrt(rate/(4*std::pow(10.,cn0/10))));
    const double step=2*std::numbers::pi*(12000.+displacement-p.receive_audio_center_hz())/rate;
    streaming_capture=StreamingCaptureFixture{count,[&](std::span<float> out,std::size_t first) {
        std::fill(out.begin(),out.end(),0.f);
        const auto begin=std::max(first,lead), end=std::min(first+out.size(),lead+frames);
        if (end>begin) {
            std::array<double,rate/20> phase;
            for (auto i=begin; i<end; ++i) phase[i-begin]=step*(i-lead);
            if (data.render(out.subspan(begin-first,end-begin),begin-lead,
                            std::span(phase).first(end-begin))!=end-begin)
                throw std::runtime_error("Truncated AO-7 A IF fixture");
        }
        for (auto& x:out) x+=noise(rng);
    }};
    Search search{.quiet_slots=satellite_quiet_slots,.carrier_radius_hz=146.1442108f,.wide_offset_guard_hz=91.3557892f,
                  .workers=2,.compute=Compute::cpu,.keep_detector=false,.spread_bins=6,
                  .clock_trial_ppm=100.f,.carrier_slew_hz_per_second=.58357632f,.clock_sync=ClockSync{},
                  .satellite_carrier_tracking=true};
    search.reserve_satellite_calendars();
    unsigned decoded=0,quiet=0,complete=0;
    listen(p,key,search,"satellite-if-fixture",[&](SessionUpdate update) {
        if (update.processing.input_gaps) throw std::runtime_error("AO-7 A IF lost continuous capture");
        for (const auto& r:update.receipts) {
            if (r.decision==Decision::data) {
                if (decoded++ || r.payload!=payload || r.ordinal!=utc_transmit_word_address(p,start,0))
                    throw std::runtime_error("Incorrect AO-7 A IF DATA or UTC address");
                std::cout<<"AO-7 A IF DATA score "<<r.score<<" cutoff "<<r.cutoff<<std::endl;
            } else if (r.decision==Decision::quiet || r.decision==Decision::complete) {
                if (!decoded || complete || r.scored_through>count/6)
                    throw std::runtime_error("AO-7 A IF scored quiet outside the capture");
                ++quiet;
                std::cout<<"AO-7 A IF quiet slot "<<quiet<<std::endl;
                if (r.decision==Decision::complete) {
                    if (quiet!=satellite_quiet_slots) throw std::runtime_error("Premature AO-7 A closure");
                    ++complete;
                }
            }
        }
    },{},{},{},{},false,[](double utc) {
        return audio::TuningSegment{0,0,utc+.2,1,0,true,{-2500,2500,0}};
    });
    streaming_capture.reset();
    capture_segments.clear();
    capture_passband=saved_passband;
    fixture_iq_rate=saved_rate;
    if (decoded!=1 || complete!=1)
        throw std::runtime_error("AO-7 A long IF received "+std::to_string(decoded)+
            " DATA and "+std::to_string(quiet)+" quiet slots");
}
