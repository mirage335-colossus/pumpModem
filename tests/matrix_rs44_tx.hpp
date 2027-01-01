#pragma once
#include "datapump/station_clock.hpp"
#include "datapump/matrix/message.hpp"
#include "datapump/satellite/gp.hpp"
#include <complex>

namespace {
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
// Only the clock and the serial/audio providers are replaced. The GUI
// composes, books, preflights, keys and renders the ordinary live message.
void rs44_archived_transmit() {
    using namespace datapump;
    using namespace datapump::satellite;
    using namespace datapump::gui::matrix_ui;
    struct DatedClock final:station_clock::Source {
        std::atomic<double> value{1798767066.};
        std::atomic<bool> advancing{true};
        std::chrono::steady_clock::time_point began=std::chrono::steady_clock::now();
        double utc() const noexcept override {
            return advancing.load()?1798767066.+std::chrono::duration<double>(
                std::chrono::steady_clock::now()-began).count():value.load();
        }
        std::uint64_t epoch() const noexcept override {return 1;}
    };
    const auto clock=std::make_shared<DatedClock>();
    const auto previous_clock=station_clock::station.exchange(clock);
    struct Reset {
        std::shared_ptr<station_clock::Source> previous;
        ~Reset(){inspect_playback={};prepared_playback=false;hold_playback=false;station_clock::station=previous;}
    } reset{previous_clock};
    const auto archive=std::filesystem::path(__FILE__).parent_path().parent_path()/
        "_ref/satellites/RS-44/20270101-0125/pass";
    const auto read=[&](const char* file) {
        std::ifstream in(archive/file);
        check(bool(in),"Missing RS-44 source archive");
        return std::string(std::istreambuf_iterator<char>(in),{});
    };
    // The original keyed positions are independent evidence. They are
    // consumed exclusively by this observer, never by the GUI transmitter.
    struct Tone {double start,end,offset;unsigned symbol,copy,position;};
    std::vector<Tone> tones;
    std::istringstream table(read("reference/actual.tsv"));
    std::string line;
    while(std::getline(table,line)) {
        if(line.empty()||line[0]=='#'||line.starts_with("start_s"))continue;
        Tone tone{};double amplitude=0;unsigned word=99;
        std::istringstream row(line);
        check(bool(row>>tone.start>>tone.end>>tone.offset>>amplitude>>word>>tone.symbol>>tone.copy>>tone.position)&&
              word==0&&amplitude==1.,"Invalid archived RS-44 tone reference");
        tones.push_back(tone);
    }
    check(tones.size()==192&&tones.front().offset==-1000.&&tones.back().end==491.52,
          "Archived RS-44 reference lost its full DATA geometry");
    const auto bytes=std::array<std::uint8_t,5>{'a','b','3','p','i'};
    const auto payload=matrix::encode_message(matrix::MessageKind::text,bytes);
    check(payload==std::vector<std::uint16_t>{1004},"Historical RS-44 text encoding changed");
    const auto elements=parse_gp_kvn(read("2027-01-01-01_15-OMM.kvn")).at(44909);
    const Orbit orbit(elements);
    const Site site{30.5129,-97.8187,286.};
    constexpr double opening=1798767106.048,data_start=1798767108.096;
    constexpr std::uint64_t ordinal=878304252;
    constexpr std::size_t frames=23592960; // 491.52 s of ordinary 48 kHz PCM.
    constexpr std::size_t scored_frames=4096;
    struct Evidence {
        std::array<std::complex<double>,192> tone{};
        std::array<double,192> energy{};
        std::array<unsigned,192> count{};
        std::atomic<unsigned> checkpoint{},confirmed{};
        std::array<double,4> check_at{0.,160.,300.,480.};
        std::array<double,4> watts{};
        std::array<double,4> rx_dial{},tx_dial{};
        std::optional<std::size_t> keyed_commands;
        std::size_t next_checkpoint=0;
    } evidence;
    tx_radio=std::make_shared<FakeRadio>();
    fixture_usb_available=true;nonzero_blocks=0;full_drive_block=false;
    const auto outputs=output_attempts.load();
    auto hardware=fake_hardware();
    hardware->satellite_clock=[clock]{return clock->utc();};
    Controller controller([]{return true;},[]{return Crypto::amateur();},false,{},
                          [clock]{return clock->utc();},hardware);
    controller.selected(true);
    controller.satellite_page(true);
    controller.toggle(F::matrix_gpu,false);
    controller.edit(F::satellite_latitude,"30.5129");
    controller.edit(F::satellite_longitude,"-97.8187");
    controller.edit(F::satellite_altitude,"286");
    controller.activate(C::satellite_set_site);
    controller.edit(F::satellite_import,read("2027-01-01-01_15-OMM.kvn"));
    controller.activate(C::satellite_load);
    controller.select(F::satellite_target,"mode-0");
    controller.select(F::satellite_operation,"track");
    controller.edit(F::matrix_fec_channel,"0");
    controller.edit(F::matrix_message_text,"ab3pi");
    check(controller.field(F::satellite_margin).selected=="6"&&
          controller.field(F::satellite_gain).selected=="auto"&&
          controller.field(F::satellite_power).selected=="auto"&&
          controller.field(F::satellite_courtesy).selected=="avoid",
          "RS-44 reconstruction lost current operating defaults");
    check(!keyed()&&!tx_radio->key_entered&&output_attempts==outputs,
          "Historical receive preparation keyed the fixture radio");
    const auto startup_deadline=std::chrono::steady_clock::now()+35s;
    while(std::chrono::steady_clock::now()<startup_deadline&&(!controller.listening()||!receiving_if())) {
        controller.poll(true);
        std::this_thread::sleep_for(20ms);
    }
    if(!controller.listening()||!receiving_if())
        throw std::runtime_error("Default Auto listener did not become ready in the private startup interval · "+
            controller.field(F::matrix_console_status).text+" / "+controller.field(F::satellite_status).text);
    const double ready_utc=clock->utc();
    check(ready_utc<1798767106.,"Default Auto startup exceeded the dated fixture's click time");
    // The zero-input receive provider has established the ordinary default
    // bank. Advance the private station to the click, then let the GUI
    // update its current radio request before booking. Playback advances
    // this same source by actual supplied PCM frame counts below.
    clock->value=1798767106.;clock->advancing=false;
    controller.poll(true);
    check(controller.field(F::satellite_pass_use).selected=="auto"&&
          controller.enabled(C::matrix_run_operation),"Missing default Auto reservation control");
    controller.activate(C::matrix_run_operation);
    const auto default_plan=controller.field(F::satellite_tx_plan).text;
    check(controller.station_armed()&&default_plan.find("duration 491.5 s")!=default_plan.npos,
          "Default Auto did not offer the recorded public DATA duration");
    controller.activate(C::matrix_cancel);
    check(!controller.station_armed()&&controller.field(F::matrix_message_text).text=="ab3pi"&&
          !keyed()&&!tx_radio->key_entered&&output_attempts==outputs,
          "Cancelling the default forecast transmitted or discarded the historical draft");
    // Auto remains selected for actual playback. The Transmit button
    // must admit the complete physical path and choose its public calendar.
    expected_playback_frames=frames;
    prepared_playback=true;
    inspect_playback=[&](std::span<const float> pcm,std::size_t first) {
        check(audio::detail::utc_playback_epoch&&
              std::abs(*audio::detail::utc_playback_epoch-data_start)<1.e-6,
              "GUI playback used a different historical UTC DATA opening");
        {
            std::lock_guard lock(tx_radio->mutex);
            check(tx_radio->split==1&&tx_radio->mode[1]==FakeRadio::Bytes{0,1,1},
                  "Historical PCM escaped the verified LSB-D split");
            if(evidence.keyed_commands)for(auto j=*evidence.keyed_commands;j<tx_radio->commands.size();++j) {
                const auto& command=tx_radio->commands[j];
                check(command[0]!=7&&(command[0]!=0x0f||command.size()==1),
                      "Keyed Doppler tracking switched VFO ownership or split state");
            }
            evidence.keyed_commands=tx_radio->commands.size();
        }
        for(std::size_t i=0;i<tones.size();++i) {
            const auto middle=std::size_t(std::llround((tones[i].start+tones[i].end)*.5*matrix::audio_rate));
            const auto begin=middle-scored_frames/2,after=begin+scored_frames;
            const auto a=std::max(first,begin),b=std::min(first+pcm.size(),after);
            if(a>=b)continue;
            // The public keyed offsets and the ordinary stepped-uplink
            // placement give an AF center of 1650 - 119 = 1531 Hz.
            const double hz=1531.+tones[i].offset;
            for(auto j=a;j<b;++j) {
                const double sample=pcm[j-first];
                const double phase=2.*std::numbers::pi*hz*(j-begin)/matrix::audio_rate;
                evidence.tone[i]+=sample*std::polar(1.,-phase);
                evidence.energy[i]+=sample*sample;
                ++evidence.count[i];
            }
        }
        const double seconds=double(first+pcm.size())/matrix::audio_rate;
        clock->value=data_start+seconds;
        if(evidence.next_checkpoint<evidence.check_at.size()&&
           seconds>=evidence.check_at[evidence.next_checkpoint]) {
            const auto point=++evidence.next_checkpoint;
            evidence.checkpoint=point;
            const auto until=std::chrono::steady_clock::now()+2s;
            while(evidence.confirmed.load()<point&&std::chrono::steady_clock::now()<until)
                std::this_thread::sleep_for(1ms);
            check(evidence.confirmed.load()>=point,"GUI did not verify dated Doppler and Auto drive during PCM");
        }
    };
    controller.toggle(F::matrix_record_tx,true);
    check(controller.enabled(C::matrix_run_operation),"Dated RS-44 GUI did not enable Transmit");
    controller.activate(C::matrix_run_operation);
    const auto& banner=controller.field(F::satellite_tx_plan).text;
    check(controller.station_armed()&&banner.find("duration 491.5 s")!=banner.npos&&
          controller.field(F::satellite_queued_message).text=="ab3pi"&&!keyed(),
          "Transmit did not reserve the historical-length RS-44 message");
    clock->value=opening;
    SatelliteSettings expected;
    expected.watts=0.;expected.automatic_power=true;
    const auto timeout=std::chrono::steady_clock::now()+15s;
    while(std::chrono::steady_clock::now()<timeout) {
        controller.poll(true);
        const auto checkpoint=evidence.checkpoint.load();
        if(checkpoint>evidence.confirmed.load()) {
            const auto pos=orbit.at(clock->utc(),site).value();
            const double watts=satellite_drive_watts(catalog()[0],pos,expected,4000.);
            const auto percent=ic7100_power_percent(catalog()[0].uplink_hz,watts);
            const unsigned level=(unsigned(percent)*255+50)/100;
            // Read the actual command-25 VFO bytes. These independent RF
            // relations include the RS-44 catalog correction and the
            // observed 1531 Hz LSB audio center. TX targets the middle
            // of its 0.2 s command interval, as it does at the station.
            const auto hz=[](const FakeRadio::Bytes& encoded) {
                check(encoded.size()==5,"Invalid historical VFO readback length");
                double value=0.,scale=1.;
                for(const auto b:encoded) {
                    check((b&15)<10&&(b>>4)<10,"Invalid historical VFO BCD");
                    value+=scale*((b&15)+10*(b>>4));scale*=100.;
                }
                return value;
            };
            double rx=0.,tx=0.;
            {std::lock_guard lock(tx_radio->mutex);rx=hz(tx_radio->frequency[0]);tx=hz(tx_radio->frequency[1]);}
            const double q=1.-pos.range_rate_km_s/299792.458;
            const auto mid=orbit.at(clock->utc()+.1,site).value();
            const double mid_q=1.-mid.range_rate_km_s/299792.458;
            const double wanted_rx=std::round(435633400.*q-1650.);
            const double wanted_tx=std::round(145969000./mid_q+1531.);
            if(hardware->monitor->rf_power_level()==level&&hardware->monitor->power_ready(0,watts)&&
               std::abs(rx-wanted_rx)<=1.&&std::abs(tx-wanted_tx)<=1.) {
                evidence.watts[checkpoint-1]=watts;
                evidence.rx_dial[checkpoint-1]=rx;evidence.tx_dial[checkpoint-1]=tx;
                evidence.confirmed=checkpoint;
            }
        }
        if(tx_radio->key_entered&&!controller.transmitting()&&!controller.station_armed())break;
        std::this_thread::sleep_for(2ms);
    }
    wait_for(controller,[&]{return !controller.transmitting()&&!controller.station_armed();},
             "Dated RS-44 message did not finish GUI playback");
    check(evidence.confirmed==4&&output_attempts==outputs+1&&nonzero_blocks&&full_drive_block&&
          last_tx_gain==1.&&!keyed(),"Historical GUI TX lost full drive, control or one-shot completion");
    check(evidence.rx_dial.front()-evidence.rx_dial.back()>5000.&&
          evidence.tx_dial.back()-evidence.tx_dial.front()>1500.,
          "Historical split failed to follow both downlink and uplink Doppler");
    double minimum_coherence=1.,minimum_amplitude=1.,maximum_amplitude=0.;
    for(std::size_t i=0;i<tones.size();++i) {
        check(evidence.count[i]==scored_frames,"GUI skipped an archived tone placement");
        const auto n=double(evidence.count[i]);
        const double coherent=2.*std::norm(evidence.tone[i])/(n*evidence.energy[i]);
        const double amplitude=2.*std::abs(evidence.tone[i])/n;
        minimum_coherence=std::min(minimum_coherence,coherent);
        minimum_amplitude=std::min(minimum_amplitude,amplitude);
        maximum_amplitude=std::max(maximum_amplitude,amplitude);
        check(coherent>.99&&amplitude>.69&&amplitude<.71,
              "GUI PCM disagrees with an archived RS-44 tone or its full DATA envelope");
    }
    wait_for(controller,[&] {
        return controller.field(F::satellite_status).text.find("TX recording saved")!=std::string::npos;
    },"Historical GUI did not finish its public TX journal");
    const auto logs=saved_transmissions();
    check(std::ranges::any_of(logs,[](const TxFields& f) {
        return f.at("norad")=="44909"&&f.at("data_ordinal")==std::to_string(ordinal)&&
            f.at("data_start_utc_ns")=="1798767108096000000"&&f.at("frames")==std::to_string(frames)&&
            f.at("waveform_complete")=="1"&&f.at("keyed")=="1"&&f.at("playback_error")=="0"&&
            f.at("cancelled")=="0"&&f.at("courtesy_percent_preflight")=="100";
    }),"GUI TX journal did not prove the historical UTC address and complete DATA output");
    check(controller.field(F::matrix_message_text).text.empty(),"Completed dated message retained its draft");
    for(int i=0;i<5;++i)controller.poll(true);
    check(output_attempts==outputs+1&&!keyed(),"Dated RS-44 GUI repeated its message");
    inspect_playback={};prepared_playback=false;
    controller.close();
    wait_for(controller,[&]{return controller.ready_to_close()&&active==0;},"Dated GUI did not close");
    tx_radio.reset();
    std::cout<<"RS-44 GUI TX verified: ready_utc="<<std::fixed<<std::setprecision(6)<<ready_utc
             <<" default_auto_duration=491.52 data_utc=1798767108.096 ordinal=878304252 frames="<<frames
             <<" tones="<<tones.size()<<" minimum_coherence="<<minimum_coherence
             <<" amplitude_range="<<minimum_amplitude<<".."<<maximum_amplitude
             <<" drive_checkpoints="<<evidence.confirmed.load()<<" watts=";
    for(const auto watts:evidence.watts)std::cout<<watts<<' ';
    std::cout<<" rx_dials=";for(const auto hz:evidence.rx_dial)std::cout<<hz<<' ';
    std::cout<<" tx_dials=";for(const auto hz:evidence.tx_dial)std::cout<<hz<<' ';
    std::cout<<'\n';
}
#endif
}
