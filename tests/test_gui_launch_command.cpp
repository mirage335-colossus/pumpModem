#include "application.hpp"
#include "launch_command.hpp"
#include "datapump/tuning.hpp"
#include "datapump/clock_sync.hpp"
#include "datapump/matrix/link_plan.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <vector>

using namespace datapump::gui;
namespace {
void check(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
template<class Function> void rejects(Function function,const std::string& message) {
    try {function();}catch(const std::exception& error) {check(*error.what(),"errors must explain the invalid input");return;}
    throw std::runtime_error(message);
}
void parsing_and_formatting() {
    check(!launch_command::parse("--rate 1200").wrong_key_admission,
          "Older partial commands must leave Wrong Key Admission unchanged");
    const auto widened_audio=launch_command::parse("--audio-sample-rate '8 kHz' --rate 3.6kHz --carrier 2500");
    const auto audio_command=launch_command::format(widened_audio);
    check(widened_audio.audio_sample_rate_hz==8000&&widened_audio.rate_hz==3600&&widened_audio.carrier_hz==2500&&
          audio_command.find("--audio-sample-rate 8000")!=std::string::npos&&
          launch_command::parse(audio_command)==widened_audio,
          "Audio sample rate must round trip as numeric Hz separately from the inner Rate");
    const auto automatic_audio=launch_command::parse("--audio-sample-rate auto --rate 3.6kHz");
    const auto automatic_audio_command=launch_command::format(automatic_audio);
    check(automatic_audio.audio_sample_rate_hz==0&&automatic_audio.rate_hz==3600&&
          automatic_audio_command.find("--audio-sample-rate auto")!=std::string::npos&&
          launch_command::parse(automatic_audio_command)==automatic_audio,
          "Explicit automatic audio sample rate must round trip independently of the inner Rate");
    check(!launch_command::parse("--rate 1200").audio_sample_rate_hz&&
          launch_command::parse_audio_sample_rate("65 Hz")==65&&launch_command::parse_audio_sample_rate("192 kHz")==192000,
          "Audio sample rate must preserve omissions and accept both native bounds");
    for(const auto* value:{"0","64","6001","6000.5","192005","NaN"})
        rejects([&]{launch_command::parse(std::string("--audio-sample-rate ")+value);},"Invalid audio sample rate accepted");
    rejects([]{launch_command::format({.audio_sample_rate_hz=6001});},"Invalid audio sample rate export accepted");
    for(const auto* value:{"current","guarded","strict","very-strict","extreme","maximum"}) {
        const auto policy=launch_command::parse(std::string("--wrong-key-admission ")+value);
        check(policy.wrong_key_admission==value&&launch_command::parse(launch_command::format(policy))==policy,
              "Wrong Key Admission policy did not round trip");
    }
    for(const auto* value:{"heuristic","CURRENT","Unfiltered","fp64",""})
        rejects([&]{launch_command::parse(std::string("--wrong-key-admission ")+value);},
                "invalid Wrong Key Admission token accepted");
    check(!launch_command::parse("--rate 1200").gpu,
          "Older partial commands must leave GPU selection unspecified");
    const auto gpu_on=launch_command::parse("--gpu yes");
    const auto gpu_off=launch_command::parse("--gpu no");
    check(gpu_on.gpu==true&&gpu_off.gpu==false&&
          launch_command::parse(launch_command::format(gpu_on))==gpu_on&&
          launch_command::parse(launch_command::format(gpu_off))==gpu_off,
          "GPU selection must round trip both enabled and disabled values");
    const auto calendar=launch_command::parse("--calendar-epoch 1793850000 --calendar-ordinal 18446744073709551615 --live-noise-dbfs-hz -92.25 --dsp-workspace auto --fec rs20");
    check(calendar.calendar_epoch==1793850000ULL&&calendar.calendar_ordinal==std::numeric_limits<std::uint64_t>::max()&&
          calendar.live_noise_dbfs_hz==-92.25&&calendar.workspace_percent==0&&calendar.fec=="rs20"&&
          launch_command::parse(launch_command::format(calendar))==calendar,
          "Configured calendar, full ordinal, live noise and automatic allocation must round trip exactly");
    const auto unconfigured=launch_command::parse("--calendar-epoch none --live-noise-dbfs-hz unspecified --fec off");
    check(unconfigured.calendar_epoch==0&&unconfigured.clear_live_noise&&!unconfigured.live_noise_dbfs_hz&&
          launch_command::parse(launch_command::format(unconfigured))==unconfigured,
          "Legacy missing calendar and noise clearing must survive launch round trip");
    const auto automatic_calendar=launch_command::parse("--calendar-epoch auto");
    check(automatic_calendar.auto_calendar&&!automatic_calendar.calendar_epoch&&
          launch_command::parse(launch_command::format(automatic_calendar))==automatic_calendar,
          "Automatic calendar selection must survive launch round trip");
    const auto custom_last=launch_command::parse("--calendar-epoch auto --calendar-epoch 1793850000");
    const auto auto_last=launch_command::parse("--calendar-epoch 1793850000 --calendar-epoch auto");
    check(!custom_last.auto_calendar&&custom_last.calendar_epoch==1793850000ULL&&auto_last==automatic_calendar,
          "The last calendar epoch flag must replace the previous mode");
    const auto dated_calendar=launch_command::parse("--calendar-epoch '2026-11-23 00:00:00' --calendar-ordinal 0");
    const auto iso_calendar=launch_command::parse("--calendar-epoch 2026-11-23T00:00:00Z --calendar-ordinal 0");
    check(dated_calendar.calendar_epoch&&dated_calendar.calendar_epoch==iso_calendar.calendar_epoch&&
          dated_calendar.calendar_epoch==launch_command::parse("--calendar-epoch "+std::to_string(*dated_calendar.calendar_epoch)).calendar_epoch&&
          launch_command::format(dated_calendar).find("--calendar-epoch "+std::to_string(*dated_calendar.calendar_epoch))!=std::string::npos,
          "UTC calendar date forms must resolve identically and export as numeric seconds");
    const auto automatic_noise=launch_command::parse("--live-noise-dbfs-hz auto");
    check(automatic_noise.auto_live_noise&&!automatic_noise.clear_live_noise&&!automatic_noise.live_noise_dbfs_hz&&
          launch_command::parse(launch_command::format(automatic_noise))==automatic_noise,
          "Automatic live noise selection must survive launch round trip");
    const auto noise_manual_wins=launch_command::parse("--live-noise-dbfs-hz auto --live-noise-dbfs-hz -101.5");
    const auto noise_auto_wins=launch_command::parse("--live-noise-dbfs-hz unspecified --live-noise-dbfs-hz auto");
    check(!noise_manual_wins.auto_live_noise&&!noise_manual_wins.clear_live_noise&&noise_manual_wins.live_noise_dbfs_hz==-101.5&&
          noise_auto_wins.auto_live_noise&&!noise_auto_wins.clear_live_noise&&!noise_auto_wins.live_noise_dbfs_hz,
          "Repeated live noise flags must reset prior modes and retain the last occurrence");
    for(const auto spacing:{0.0,3.5,6.25,18.75,31.25,62.5,125.0,265.0}) {
        const auto patch=launch_command::parse("--minimum-carrier-spacing "+std::to_string(spacing));
        check(patch.minimum_carrier_spacing_hz==spacing&&
              launch_command::parse(launch_command::format(patch))==patch,
              "Minimum carrier spacing choices must survive launch round trips");
    }
    const auto three_point_five=launch_command::parse("--minimum-carrier-spacing 3.5");
    const auto formatted_three_point_five=launch_command::format(three_point_five);
    check(formatted_three_point_five.find("--minimum-carrier-spacing 3.5")!=std::string::npos&&
          formatted_three_point_five.find("3.500000")==std::string::npos,
          "Minimum carrier spacing must use canonical compact decimal formatting");
    check(!launch_command::parse("--rate 1200").calendar_epoch&&!launch_command::parse("--rate 1200").auto_calendar&&
          !launch_command::parse("--rate 1200").clear_live_noise,
          "Older partial commands must preserve configured calendar/noise");
    check(!launch_command::parse("--rate 1200").minimum_carrier_spacing_hz,
          "Older partial commands must leave the minimum carrier spacing unspecified");
    check(!launch_command::parse("--rate 1200").data_cadence,
          "Older partial commands must leave DATA cadence unspecified");
    for (const auto* cadence : {"scheduled", "scheduled-fill", "scheduled-bridge", "continuous"}) {
        const auto patch = launch_command::parse(std::string("--data-cadence ") + cadence);
        check(patch.data_cadence == cadence && launch_command::parse(launch_command::format(patch)) == patch,
              "DATA cadence must survive launch round trips");
    }
    const auto legacy_cadence=launch_command::parse("--data-cadence default");
    check(legacy_cadence.data_cadence=="scheduled-bridge" &&
          launch_command::format({.data_cadence="default"}).find("--data-cadence scheduled-bridge")!=std::string::npos &&
          launch_command::parse(launch_command::format(legacy_cadence))==legacy_cadence,
          "Legacy DATA cadence did not normalize to the named startup choice");
    rejects([] { launch_command::parse("--data-cadence auto"); }, "Invalid DATA cadence accepted");
    for(const auto* bad:{"--calendar-epoch 5","--calendar-epoch 4294967290","--calendar-epoch -1",
        "--calendar-epoch 1.5","--calendar-epoch '2026-02-30 12:00:00'","--calendar-epoch 2026-11-23T24:00:00Z",
        "--calendar-epoch 2026-11-23T00:00:00","--calendar-epoch 2026-11-23 12:00 PST",
        "--calendar-ordinal -1","--calendar-ordinal 18446744073709551616",
        "--live-noise-dbfs-hz nan","--live-noise-dbfs-hz -251","--live-noise-dbfs-hz 1",
        "--minimum-carrier-spacing -1","--minimum-carrier-spacing 1","--minimum-carrier-spacing 3.4",
        "--minimum-carrier-spacing 6.3","--minimum-carrier-spacing 18.7","--minimum-carrier-spacing 31.3",
        "--minimum-carrier-spacing 3.6","--minimum-carrier-spacing 124","--minimum-carrier-spacing 125.5",
        "--minimum-carrier-spacing 266","--minimum-carrier-spacing nan","--minimum-carrier-spacing inf","--fec rs40"})
        rejects([&]{launch_command::parse(bad);},"Invalid native receiver profile accepted");
    for(const auto* wait:{"off","1","2","3","5","10"})for(const auto* random:{"0","1","2","3"}) {
        const auto patch=launch_command::parse(std::string("--symbol-burst ")+wait+" --symbol-burst-random "+random);
        check(patch.symbol_burst==(std::string_view(wait)=="off"?0U:static_cast<unsigned>(std::stoul(wait)))&&
              patch.symbol_burst_random==static_cast<unsigned>(std::stoul(random))&&
              launch_command::parse(launch_command::format(patch))==patch,
              "Symbol_Burst waits and random limits must survive exact parameter-list round trips");
    }
    const auto older=launch_command::parse("--rate 1200");
    check(!older.symbol_burst&&!older.symbol_burst_random,
          "Older partial commands must preserve omitted Symbol_Burst preferences");
    for(const auto* bad:{"--symbol-burst 0","--symbol-burst 4","--symbol-burst 1.0","--symbol-burst 01",
        "--symbol-burst -1","--symbol-burst enabled","--symbol-burst nan","--symbol-burst-random 4",
        "--symbol-burst-random -1","--symbol-burst-random 1.5","--symbol-burst-random 01","--symbol-burst-random off"})
        rejects([&]{launch_command::parse(bad);},"Unsupported Symbol_Burst setting accepted");
    launch_command::Patch bad_burst;bad_burst.symbol_burst=4;
    rejects([&]{launch_command::format(bad_burst);},"Invalid programmatic Symbol_Burst export accepted");
    bad_burst.symbol_burst=1;bad_burst.symbol_burst_random=4;
    rejects([&]{launch_command::format(bad_burst);},"Invalid programmatic random wait export accepted");
    launch_command::Patch bad_spacing;bad_spacing.minimum_carrier_spacing_hz=100;
    rejects([&]{launch_command::format(bad_spacing);},"Invalid programmatic minimum carrier spacing export accepted");
    bad_spacing.minimum_carrier_spacing_hz=3.4;
    rejects([&]{launch_command::format(bad_spacing);},"Invalid fractional minimum carrier spacing export accepted");
    bad_spacing.minimum_carrier_spacing_hz=std::numeric_limits<double>::infinity();
    rejects([&]{launch_command::format(bad_spacing);},"Non-finite minimum carrier spacing export accepted");
    for(const auto* retired:{"--sched-hop 3","--sched-hop-dilution 3","--sched-frequency-search 8"})
        rejects([&]{launch_command::parse(retired);},"Retired scheduled option accepted");
    for(const auto* strategy:{"auto","existing","complex","amplitude"}) {
        const auto patch=launch_command::parse(std::string("--receiver-strategy ")+strategy+" --receiver-cpu-budget 0.37");
        check(patch.receiver_strategy==strategy&&patch.receiver_cpu_budget==.37&&
            launch_command::parse(launch_command::format(patch))==patch,
            "receiver strategy/budget must survive parameter-list round trips");
    }
    check(!launch_command::parse("--rate 1200").receiver_strategy&&
        !launch_command::parse("--rate 1200").receiver_cpu_budget,
        "older partial commands must leave receiver controls omitted");
    for(const auto* invalid:{"--receiver-strategy unknown","--receiver-cpu-budget 0",
        "--receiver-cpu-budget -0.1","--receiver-cpu-budget inf","--receiver-cpu-budget nan"})
        rejects([&]{launch_command::parse(invalid);},"invalid receiver policy accepted");
    for(const auto* mode:{"off","interleave"}) {
        const auto patch=launch_command::parse(std::string("--dsss-mode ")+mode+" --dsss-factor 100 --dsss-version interleave");
        check(patch.dsss_mode==mode&&patch.dsss_factor==100&&
            launch_command::parse(launch_command::format(patch))==patch,
            "DSSS mode must preserve its remembered spreading factor in saved commands");
    }
    check(!launch_command::parse("--dsss-factor 1").dsss_mode,
        "older commands must retain their factor-based activation semantics");
    for(const auto* command:{"--dsss-mode legacy","--dsss-mode interleave --dsss-factor 1",
        "--dsss-mode interleave --dsss-version legacy"})
        rejects([&]{launch_command::parse(command);},"contradictory DSSS mode accepted");
    check(!launch_command::parse("--carrier 1500").doppler,
        "an omitted Doppler value must preserve the destination selection");
    for(const auto* input:{"0c","0.001c","-35knots","100mph","20kph","-0.1%"}) {
        const auto patch=launch_command::parse(std::string("--doppler ")+input);
        check(patch.doppler==datapump::tuning::parse_doppler(input).canonical&&
            launch_command::parse(launch_command::format(patch))==patch,
            "Doppler units and signed adjustment must survive launch round trips");
    }
    const auto doppler=launch_command::parse("--carrier 1001500 --shift 1000000 --doppler 0.001c");
    check(doppler.carrier_hz==1001500&&doppler.rf_shift_hz==1000000&&doppler.doppler=="0.001c"&&
        launch_command::parse(launch_command::format(doppler))==doppler,
        "Doppler export must keep the nominal Carrier and Shift unchanged");
    const auto approaching=launch_command::parse("--carrier 1000000 --shift 1000000 --doppler -0.001c");
    check(approaching.carrier_hz==1000000&&approaching.rf_shift_hz==1000000,
        "joint validation must apply Doppler before subtracting Shift");
    check(launch_command::parse("--carrier 1000000 --shift 1000000").carrier_hz==1000000,
        "partial Carrier/Shift import must defer joint validation to retained Doppler");
    for(const auto* input:{"1c","-1c","nan%","-100%","10","10Hz"})
        rejects([&]{launch_command::parse(std::string("--doppler ")+input);},"invalid Doppler launch input accepted");
    rejects([]{launch_command::parse("--carrier 1001500 --shift 1000000 --doppler 0.01c");},
        "nonpositive Doppler-adjusted real stream accepted");
    for(const auto* id:{"default","fp32-min","fp64-force"}) {
        const auto arithmetic=launch_command::parse(std::string("--search-arithmetic ")+id);
        check(arithmetic.search_arithmetic==id&&launch_command::parse(launch_command::format(arithmetic))==arithmetic,
            "requested search arithmetic must retain its distinct saved identity");
    }
    check(launch_command::parse("--search-arithmetic 8-bit").search_arithmetic=="default"&&
        launch_command::parse("--search-arithmetic INT8").search_arithmetic=="default"&&
        launch_command::parse("--search-arithmetic FP32").search_arithmetic=="fp32-min"&&
        launch_command::parse("--search-arithmetic FP64").search_arithmetic=="fp64-force",
        "legacy arithmetic aliases must migrate to the supported public policies");
    check(!launch_command::parse("--rate 1200").search_arithmetic,
        "older partial commands must preserve the destination's arithmetic selection");
    for(const auto* id:{"matrix4","4-bit","fp8","gpu","","unknown"})
        rejects([&]{launch_command::parse(std::string("--search-arithmetic ")+id);},
            "unsupported or unimplemented search arithmetic accepted");
    launch_command::Patch unsupported;unsupported.search_arithmetic="matrix4";
    rejects([&]{launch_command::format(unsupported);},"programmatic export silently enabled unimplemented 4-bit arithmetic");
    for(const auto* value:{"default","Default","70ms","50ms"}) {
        const auto p=launch_command::parse(std::string("--clock-sync GPS_1ms-1ms_region-0ms_offset --audio-error ")+value);
        const bool uses_default=datapump::clock_sync::is_default(value);
        check(p.audio_timing_error_seconds==(std::string_view(value)=="50ms"?.05:.07)&&p.clock_sync=="GPS_1ms-1ms_region-0ms_offset"&&
            p.audio_timing_default==uses_default&&
            (launch_command::format(p).find("--audio-error default")!=std::string::npos)==uses_default&&
            launch_command::parse(launch_command::format(p))==p,
            "Default and explicit Audio allowances must round trip without changing clock policy");
    }
    const auto clock=launch_command::parse("--clock-sync GPS_0.1ms-400ms_region-2564ms_offset --audio-error 30ms --dsss-factor 1000 --fhss fake-0.4s-200 --live-duplex yes");
    check(clock.fhss=="fake-fcc"&&launch_command::format(clock).find("--fhss fake-fcc")!=std::string::npos,
        "legacy Fake FHSS must migrate to the persistent FCC preference");
    for(const auto* choice:{"off","fake-fcc","fake-eu","fake-list"}) {
        const auto patch=launch_command::parse(std::string("--fhss ")+choice);
        check(patch.fhss==choice&&launch_command::parse(launch_command::format(patch))==patch,
            "FHSS preference did not survive CLI/parameter-list round trip");
    }
    rejects([]{launch_command::parse("--fhss fake-fcc-short");},
        "The retired draft FHSS profile silently changed a saved waveform");
    const auto custom=launch_command::parse("--fhss fake-list --fhss-list '30.0015MHz,30.0075MHz,30.0215MHz'");
    check(custom.fhss_list=="30001500,30007500,30021500"&&launch_command::parse(launch_command::format(custom))==custom,"Inline FHSS list round trip failed");
    const auto file=launch_command::parse("--fhss fake-list --fhss-list-file '/no/such file;$(echo test)'");
    check(file.fhss_list_file=="/no/such file;$(echo test)"&&launch_command::parse(launch_command::format(file))==file,"FHSS path parsing opened or expanded a file");
    check(clock.audio_timing_error_seconds==.03,"audio allowance lost duration units");
    check(clock.full_duplex==true,"duplex selection was omitted from the saved settings");
    const auto half_duplex=launch_command::parse("--live-duplex no");
    check(half_duplex.full_duplex==false && launch_command::parse(launch_command::format(half_duplex))==half_duplex,
        "explicit half duplex was confused with an omitted option");
    check(!launch_command::parse("--rate 1200").full_duplex.has_value(),"older commands must leave duplex unchanged");
    for(const auto* value:{"yes","no"}) {
        const auto test=launch_command::parse(std::string("--hardware-channel-test ")+value+
            " --spread-preset hf-moderate --selective-perturbation fast-25");
        const auto selected=launch_command::parse("--spread-preset hf-moderate --selective-perturbation fast-25");
        check(test==selected && launch_command::format(test).find("--hardware-channel-test")==std::string::npos &&
              launch_command::parse(launch_command::format(test))==selected,
              "Legacy physical gate must be ignored while preserving and exporting selected channel effects");
    }
    check(launch_command::parse(launch_command::format(clock))==clock,"clock and spreading settings must round trip");
    for(const auto* version:{"legacy","interleave"}) {
        const auto patch=launch_command::parse(std::string("--dsss-factor 10 --dsss-version ")+version);
        check(patch.dsss_version==version&&launch_command::parse(launch_command::format(patch))==patch,
            "explicit DSSS waveform version did not survive launch export/import");
    }
    const auto old_v2=launch_command::parse("--dsss-version interleaved-v2");
    check(old_v2.dsss_version=="interleave"&&
        launch_command::format(old_v2).find("--dsss-version interleave")!=std::string::npos,
        "older V2 launch identifiers must migrate to public interleave construction");
    check(!launch_command::parse("--dsss-factor 10").dsss_version,
        "an omitted DSSS version must preserve the destination selection");
    for(const auto* invalid:{"v2","2","legacy-v1","INTERLEAVED-V2"})
        rejects([&]{launch_command::parse(std::string("--dsss-version ")+invalid);},"unknown DSSS waveform version accepted");
    for(const auto& path:std::vector<std::string>{"/tmp/private keys/key's file",R"(C:\User Data\O'Brien\private.keys)",
        "/tmp/$(do-not-expand) `literal` $HOME ; & | \"quoted\" \\ ending\\","--looks-like-a-flag"}) {
        launch_command::Patch keyed;keyed.keyfile=path;keyed.key_name="none";keyed.tx_key="named";
        const auto saved=launch_command::format(keyed);
        check(launch_command::parse(saved)==keyed,"keyfile paths and named selection must survive host-safe shell quoting");
        check(saved.find("--keyfile=")!=std::string::npos&&saved.find("--key-name=none")!=std::string::npos,
            "key references must export paths/names without confusing a real key named none with disabled encryption");
        keyed.key_name="--named key's $HOME";
        check(launch_command::parse(launch_command::format(keyed))==keyed,
            "flag-looking and metacharacter key names must remain literal saved arguments");
    }
    const auto keyed_file=launch_command::parse("--keyfile='private keys' --tx-key named --key-name Station");
    check(keyed_file.keyfile=="private keys"&&keyed_file.tx_key=="named"&&keyed_file.key_name=="Station"&&
        launch_command::parse(launch_command::format(keyed_file))==keyed_file,
        "keyfile selection must round trip with a named transmit key");
    check(!launch_command::parse("--rate 1200").keyfile&&!launch_command::parse("--rate 1200").tx_key,
        "older partial commands must omit key changes");
    const auto policy=datapump::clock_sync::parse(*clock.clock_sync);
    check(policy && std::abs(policy->half_window_seconds()-.2002)<1e-12 && policy->offset_seconds==2.564,
          "region must be total width with BOTH stations GPS bounds outside it");
    check(datapump::clock_sync::parse("GPS_1e-3ms-1us_region-0ms_offset")->accuracy_seconds==1e-6,
          "sub-millisecond scientific clock input lost precision");
    check(!datapump::clock_sync::parse("Default"),"Default clock policy must remain absent");
    for(const auto* command:{"--fhss-list '1MHz'","--fhss-list '1MHz,1MHz'","--fhss-list '1MHz,2MHz' --fhss-list-file file","--fhss genuine","--fhss ic-7100","--dsss-factor 2","--clock-sync GPS_nanms-1ms_region-0ms_offset",
        "--clock-sync GPS_1ms--1ms_region-0ms_offset","--audio-error -1ms",
        "--audio-error NaNms","--audio-error 61s","--audio-error 30","--live-duplex maybe","--live-duplex 1","--gpu maybe","--gpu 1",
        "--hardware-channel-test maybe","--hardware-channel-test 1"})rejects([&]{launch_command::parse(command);},"invalid clock/spreading setting accepted");
    check(launch_command::parse("--audio-error 0ms").audio_timing_error_seconds==0,
        "zero additional audio allowance must remain an explicit supported assumption");
    for(const auto* command:{"--tx-key all","--keyfile=","--key-name=","--tx-key none --key-name none"})
        rejects([&]{launch_command::parse(command);},"invalid key reference or conflicting selection accepted");
    const auto settings=launch_command::parse(
        "./datapump-gui --tx-dbm 3 --path-loss-db=170 --noise-dbm-hz -164 "
        "--oscillator gpsdo-ocxo --target-snr -8 --rate 3600 --carrier 1500 --dsp-workspace 50%");
    check(settings.tx_dbm==3&&settings.path_loss_db==170&&settings.noise_dbm_hz==-164&&
          settings.target_db_hz==-8&&settings.rate_hz==3600&&settings.carrier_hz==1500&&
          settings.workspace_percent==50&&settings.oscillator=="gpsdo-ocxo",
          "complete command did not parse its concrete settings");
    const auto command=launch_command::format(settings);
    check(launch_command::parse(command)==settings,"canonical command must round-trip every setting exactly");
    for(const auto rate:{.001,10.}) {
        auto changed=settings;changed.rate_hz=rate;
        check(launch_command::parse(launch_command::format(changed))==changed,
              "new Rate presets must round-trip exact numeric launch settings");
    }
    check(command.find("--auto-pattern")==std::string::npos&&command.find("--pattern")==std::string::npos&&command.find("--helper-frequency")==std::string::npos&&
          command.find("--short-target-snr")==std::string::npos&&command.find("--long-target-snr")==std::string::npos&&
          command.find("--target-snr -8")!=std::string::npos&&
          command.find("--rate 3600")!=std::string::npos,"canonical command must use concise readable flags and numbers");
    const auto radio=launch_command::parse("--oscillator crystal --rf-oscillator gpsdo-ocxo --carrier 10.0015MHz --shift 10MHz --search-margin 3x --reference shared-radio --sideband upper");
    check(radio.rf_shift_hz==10000000&&radio.search_margin==3&&radio.reference=="shared-radio"&&radio.rf_oscillator=="gpsdo-ocxo"&&radio.carrier_hz==10001500,
          "Radio settings did not retain separate LF/RF models and shared clocks");
    check(launch_command::parse(launch_command::format(radio))==radio,"Radio configuration did not round-trip exactly");
    const auto shorthand=launch_command::parse("--lf-reference 0Hz --rf-carrier 10.0015MHz --rf-shift 10MHz --search-margin 2");
    check(shorthand.reference=="shared-radio"&&shorthand.carrier_hz==10001500&&shorthand.rf_shift_hz==10000000,
          "LF=0 shorthand or carrier/shift aliases changed their absolute frequency meaning");
    check(launch_command::parse("--rf-shift 0 --search-margin 1").rf_shift_hz==0,"Untranslated zero-Hz RF shift was rejected");
    const auto translated=launch_command::parse("--carrier 1.0015MHz --shift 1MHz");
    check(translated.carrier_hz==1001500&&translated.rf_shift_hz==1000000,
          "absolute Carrier and Shift did not retain the translated 1.5kHz real stream");
    const auto direct=launch_command::parse("--carrier 1.0015MHz --shift 0Hz");
    check(direct.carrier_hz==1001500&&direct.rf_shift_hz==0,
          "direct real MHz carrier was reinterpreted as an audio tone");
    const auto exported=launch_command::format(translated);
    check(exported.find("--carrier ")!=std::string::npos&&exported.find("--shift ")!=std::string::npos&&
          exported.find("--rf-shift")==std::string::npos&&exported.find("--sideband")==std::string::npos&&
          launch_command::parse(exported)==translated,
          "canonical export must preserve absolute Carrier and Shift using only USB semantics");
    check(launch_command::parse("--carrier 1001500 --rf-carrier 1.0015MHz --shift 1MHz")==translated,
          "matching absolute Carrier aliases should normalize to the same patch");
    for(const auto& units:std::vector<std::pair<std::string,double>>{
        {"  1.5 KHZ  ",1500},{"\t1.0015 mHz",1001500},{"1.0000015 GhZ",1000001500},
        {"1.0000000015 THZ",1000000001500},{"1.5e-9 GHz",1.5},{"+1.5E3 hZ",1500}}) {
        const std::vector<std::string> frequency_args{"--carrier",units.first};
        const auto unit_value=launch_command::parse_arguments(frequency_args);
        check(unit_value.carrier_hz==units.second,"Frequency order units, spacing or scientific notation were rejected");
        check(launch_command::parse(launch_command::format(unit_value))==unit_value,
            "Frequency units lost precision when exported and pasted");
    }
    const auto microwave=launch_command::parse("--carrier '2.4000015 GHz' --shift '2.4 GHz'");
    const auto terahertz=launch_command::parse("--carrier 1.0000000015THz --shift 1THz");
    check(microwave.carrier_hz==2400001500&&microwave.rf_shift_hz==2400000000&&
        terahertz.carrier_hz==1000000001500&&terahertz.rf_shift_hz==1000000000000,
        "Carrier and Shift units were restricted by the real-stream rate cap");
    auto precise_frequency=microwave;
    precise_frequency.carrier_hz=std::nextafter(*microwave.carrier_hz,*microwave.carrier_hz+1);
    check(launch_command::parse(launch_command::format(precise_frequency))==precise_frequency,
        "Frequency export discarded a fractional Hz above GHz");
    auto precise=settings;precise.target_db_hz=std::nextafter(-47.,-48.);
    check(launch_command::parse(launch_command::format(precise))==precise,
          "formatting must not change the single target's precision");
    for(const auto& oscillator:datapump::tuning::oscillator_presets()) {
        auto model=settings;
        if(!oscillator.baseband_supported)model.rf_oscillator=oscillator.id;else model.oscillator=oscillator.id;
        check(launch_command::parse(launch_command::format(model))==model,"every oscillator preset must round-trip");
    }
    check(launch_command::parse("--rf-oscillator ats-mini-v4-ssb").rf_oscillator=="cb-ssb",
          "Legacy ATS RF choice must import as the combined SSB model");
    for(const auto* id:{"cb-ssb","ats-mini-v4-ssb","ic-7100"})
        rejects([&]{launch_command::parse(std::string("--oscillator ")+id);},"RF-only model accepted as audio clock");
    rejects([]{launch_command::parse("--shift 1MHz --reference shared-radio --rf-oscillator cb-ssb");},
            "RF-only oscillator accepted as a shared radio audio clock");
    for(const auto& spread:datapump::tuning::spread_presets()) {
        auto model=settings;model.spread_preset=spread.id;model.selective_perturbation="fast-25";
        check(launch_command::parse(launch_command::format(model))==model,"spread and perturbation must round-trip");
    }
    check(launch_command::parse("--spread-preset 'Acoustic worst 0.5Hz 35ms'").spread_preset=="acoustic-worst"&&
          launch_command::parse(launch_command::format([&] { auto model=settings;model.spread_preset="acoustic-worst";return model; }())).spread_preset=="acoustic-worst",
          "Fast-only acoustic spread label and ID must survive launch parsing and round trip");
    check(datapump::tuning::parse_spread_preset("none").name=="None 0Hz 0ms",
          "No-spread selection must use the compact display label");
    for(const auto* label:{"None 0Hz 0ms","None — 0 Hz 0 ms","None - 0 Hz 0 ms"})
        check(datapump::tuning::parse_spread_preset(label).id=="none","no-spread labels must import as none");
    const auto historical_hf=datapump::tuning::parse_spread_preset("hf-moderate");
    const auto midlatitude=datapump::tuning::parse_spread_preset("hf-midlatitude-moderate");
    check(historical_hf.delay_ms==6&&historical_hf.doppler_hz==10&&historical_hf.default_perturbation&&
          historical_hf.doppler_law==datapump::tuning::SpreadPreset::DopplerLaw::bounded,
          "the historical HF moderate preset must retain its bounded 10 Hz / 6 ms model");
    check(midlatitude.delay_ms==1&&midlatitude.doppler_hz==.5&&!midlatitude.default_perturbation&&
          midlatitude.doppler_law==datapump::tuning::SpreadPreset::DopplerLaw::gaussian_rays,
          "the midlatitude HF preset must declare 0.5 Hz Gaussian rays, 1 ms, and perturbation off");
    const auto spreads=datapump::tuning::spread_presets();
    const auto best=std::ranges::find(spreads,"hf-best",&datapump::tuning::SpreadPreset::id);
    check(spreads.end()-best>=3&&(best+1)->id==midlatitude.id&&(best+2)->id==historical_hf.id,
          "HF typical must appear between HF best and HF moderate");
    check(midlatitude.name=="HF typical 0.5Hz 1ms"&&
          launch_command::parse("--spread-preset 'HF typical 0.5Hz 1ms'").spread_preset==midlatitude.id&&
          launch_command::parse("--spread-preset 'HF midlatitude moderate 0.5 Hz 1 ms'").spread_preset==midlatitude.id,
          "current and legacy spread labels must import under the original preset ID");
    rejects([]{launch_command::parse("--selective-perturbation each-2");},"invalid perturbation selection accepted");
    const auto windows=launch_command::parse(R"("C:\Program Files\Data Pump\datapump-gui.exe" --rate "3.6 kHz"
        --carrier=1.5kHz --oscillator "GPSDO: OCXO" --target-snr=+23)");
    check(windows.rate_hz==3600&&windows.carrier_hz==1500&&windows.target_db_hz==23,
          "quoted Windows paths, frequency units, newlines and equals syntax must remain ordinary arguments");
    const auto portable=launch_command::parse(R"('.\datapump-gui.exe' --bw 1MHz --carrier 3e6 --tx-dbm -15)");
    check(portable.rate_hz==1000000&&portable.carrier_hz==3000000&&portable.tx_dbm==-15,
          "Windows separators and Hz unit aliases must survive tokenization");
    const auto duplicate=launch_command::parse("--rate 1200 --bw 3600 --tx-dbm 1 --tx-dbm=3 --target-snr -8 --target-snr -9");
    check(duplicate.rate_hz==3600&&duplicate.tx_dbm==3&&duplicate.target_db_hz==-9,
          "last duplicate wins for the single target and other settings");
    const std::vector<std::string> tokens{"--oscillator","GPSDO: OCXO","--rate","3.6 kHz"};
    const auto exact=launch_command::parse_arguments(tokens);
    check(exact.oscillator=="gpsdo-ocxo"&&exact.rate_hz==3600,"startup tokens must be used without another shell parse");
}
void helper_settings() {
    for(const auto& value:std::vector<std::pair<std::string,double>>{{"1.5kW",1500},{"100 W",100},{"40W",40},{"2mW",.002},{"30uW",.00003},{"1 µW",.000001},{"1500",1500},{"0",0}}) {
        auto patch=launch_command::parse("--helper-power '"+value.first+"' --helper-ratio-limit 90dB --helper-callsign 'N0CALL/P'");
        check(patch.helper_power_w&&std::abs(*patch.helper_power_w-value.second)<1e-12&&patch.helper_ratio_limit_db==90&&
              patch.helper_callsign=="N0CALL/P","Helper options lost units or values");
        check(launch_command::parse(launch_command::format(patch))==patch,"Helper settings do not round trip");
    }
    {
        const auto patch=launch_command::parse("--helper-callsign=''");
        check(patch.helper_callsign==""&&launch_command::parse(launch_command::format(patch))==patch,
              "Helper empty callsign was discarded");
    }
    {
        const auto patch=launch_command::parse("--tx-key named --helper-callsign 1234567890123456");
        check(patch.helper_callsign=="1234567890123456","A 16-character helper callsign was rejected");
    }
    for(const auto* value:{"--helper-power -1","--helper-power nan","--helper-power 1e308kW",
        "--helper-ratio-limit 30","--helper-ratio-limit 91",
        "--tx-key named --helper-callsign 12345678901234567","--helper-callsign 'N0CÄLL' --tx-key named"})
        rejects([&]{launch_command::parse(value);},"Invalid helper setting accepted");
    for(const auto* callsign:{"12345678901234567","N0CÄLL"}) {
        for(const auto& command:std::vector<std::string>{
            "--helper-callsign '"+std::string(callsign)+"' --tx-key named",
            "--tx-key named --helper-callsign '"+std::string(callsign)+"'",
            "--helper-callsign '"+std::string(callsign)+"'"}) {
            rejects([&]{launch_command::parse(command);},"Invalid keyed or context-dependent helper callsign was accepted");
        }
    }
    check(!launch_command::parse("--rate 1200").helper_power_w,"Older partial commands must preserve helper settings");
    for(const auto* command:{"--keyset none","--tx-key none","--keyset none --key-name Station"})
        rejects([&]{launch_command::parse(command);},
                "Robust launch settings must not permit an unkeyed mode");
}

void invalid_commands() {
    for(const auto* command:{"", "  \n\t", "./datapump-gui", "\"\" --tx-dbm 3", "--unknown 1", "--tx-dbm", "--tx-dbm=",
            "--tx-dbm --path-loss-db 170", "--rate 3600 trailing", "--rate '3600",
            "--auto-pattern", "--pattern auto-pattern", "--helper-frequency high",
            "--short-target-snr 32", "--long-target-snr 55",
            "--target-snr nan", "--target-snr inf", "--target-snr +-1", "--target-snr 201",
            "--tx-dbm -201", "--tx-dbm 101", "--path-loss-db -1", "--path-loss-db 501",
            "--noise-dbm-hz -251", "--noise-dbm-hz 1", "--rate 0", "--rate .0009", "--rate 31MHz",
            "--rate 3.6watts", "--carrier 0", "--carrier 30000001 --shift 0 --doppler 0c", "--dsp-workspace 90%",
            "--rf-shift -1", "--rf-shift NaN", "--rf-shift 1e308MHz", "--shift 1e308GHz", "--carrier 1e308THz", "--rate 1GHz", "--carrier '1 2 MHz'", "--carrier '1 GHz extra'", "--carrier '+-1GHz'", "--rf-carrier 0", "--rf-shift 1 --rf-carrier 1 --doppler 0c",
            "--search-margin .99", "--search-margin inf", "--reference imaginary", "--sideband imaginary", "--sideband lower", "--carrier 1500 --shift 1MHz --doppler 0c", "--carrier 1MHz --shift 1MHz --doppler 0c", "--carrier 1500 --rf-carrier 10001500", "--lf-reference 1500",
            "--reference independent --lf-reference 0", "--lf-reference 0 --reference independent", "--rf-oscillator imaginary",
            "--oscillator imaginary", "--rate $(touch /tmp/never)",
            "--rate 3600;echo", "--tx-dbm `whoami`"})
        rejects([&]{(void)launch_command::parse(command);},std::string("invalid command was accepted: ")+command);
    rejects([]{(void)launch_command::parse(std::string(8193,'x'));},"oversized command was accepted");
    auto invalid=launch_command::Patch{};invalid.tx_dbm=std::numeric_limits<double>::infinity();
    rejects([&]{(void)launch_command::format(invalid);},"invalid programmatic export was formatted");
}
void matrix_link_commands() {
    using namespace launch_command;
    for(const std::string aux:{"Off","+3dB","-3dB","-20dB","40W","4W","100mW","2mW"}) {
        MatrixLinkPatch helper;
        helper.helper_power_w=.1;
        helper.helper_ratio_limit_db=40;
        helper.helper_callsign="--A's call";
        helper.aux_only=aux;
        check(parse_matrix_link(format_matrix_link(helper))==helper,
              "Matrix Helper options did not round trip");
    }
    const auto no_call=parse_matrix_link("--helper-power 100mW --helper-callsign= --aux-only Off");
    check(no_call.helper_power_w==.1&&no_call.helper_callsign==""&&no_call.aux_only=="Off"&&
          parse_matrix_link(format_matrix_link(no_call))==no_call,
          "Matrix Helper empty callsign or power was lost");
    for(const auto bad:{"--helper-power -1","--helper-ratio-limit 30","--helper-interval never",
                         "--aux-only 1W","--helper-callsign '12345678901234567'",
                         "--helper-callsign 'line\nbreak'","--helper-power 0 --helper-power 1",
                         "--helper-callsign= --helper-callsign=test"})
        rejects([&]{(void)parse_matrix_link(bad);},"Invalid Matrix Helper option accepted");
    const auto full=parse_matrix_link("'./GUI location/datapump-gui' --modem=matrix --tx-power '4.125 mW' "
        "--path-loss-db=156.75 --noise-dbm-hz -174.25 --extra-margin-db 3.125 --oscillator crystal "
        "--rf-oscillator baseband-clock --spread-preset acoustic-worst --shift='-0.125 kHz' --waveform 6.25 "
        "--carrier-slew-hz-per-second=0.005");
    check(full.transmit_power==MatrixPower{4.125,"mw"}&&full.path_loss_db==156.75&&
          full.noise_dbm_hz==-174.25&&full.reserve_db==3.125&&full.shift_hz==-125&&
          full.baseband_oscillator=="crystal"&&full.shift_oscillator=="baseband-clock"&&
          full.spread=="acoustic-worst"&&full.waveform=="6.25"&&
          full.carrier_motion==MatrixCarrierMotion{.slew_hz_per_second=.005},
          "Matrix launch values were not parsed with their declared units");
    const auto command=format_matrix_link(full);
    check(command.find("--modem matrix --tx-power 4.125mW")!=std::string::npos&&
          command.find('\n')==std::string::npos&&parse_matrix_link(command)==full,
          "Matrix launch settings did not round trip in one line");
    const auto partial=parse_matrix_link("--tx-power -25.5dBm --spread-preset off");
    check(partial.transmit_power==MatrixPower{-25.5,"dbm"}&&partial.spread=="none"&&
          !partial.path_loss_db&&!partial.shift_oscillator&&!partial.waveform&&!partial.carrier_motion&&!partial.carrier&&
          parse_matrix_link(format_matrix_link(partial))==partial,
          "A partial Matrix command replaced omitted fields or lost the dBm declaration");
    check(!partial.fec_channel,"A partial Matrix command must preserve the selected FEC channel");
    check(!partial.clock_sync&&!partial.audio_error&&
          format_matrix_link(partial).find("--clock-sync")==std::string::npos&&
          format_matrix_link(partial).find("--audio-error")==std::string::npos,
          "Older Matrix commands must leave clock and audio settings unspecified");
    for(const auto* audio:{"default","0ms","70ms","12us","0.25s"}) {
        const auto timing=parse_matrix_link(std::string("--clock-sync default --audio-error ")+audio);
        const auto formatted=format_matrix_link(timing);
        check(timing.clock_sync=="default"&&timing.audio_error&&
              (timing.audio_error=="default")==datapump::clock_sync::is_default(audio)&&
              parse_matrix_link(formatted)==timing,
              "Matrix clock and audio selections did not round trip");
    }
    const auto gps=parse_matrix_link("--clock-sync GPS_0.1ms-400ms_region-2s_offset --audio-error=0ms");
    check(gps.clock_sync&&datapump::clock_sync::parse(*gps.clock_sync)==
              datapump::clock_sync::Policy{.accuracy_seconds=.0001,.region_seconds=.4,.offset_seconds=2}&&
          gps.audio_error=="0ms"&&parse_matrix_link(format_matrix_link(gps))==gps,
          "Matrix timing units or explicit zero allowance were lost");
    for(const auto* bad:{"--clock-sync default --clock-sync default",
                         "--audio-error=0ms --audio-error default",
                         "--clock-sync GPS_nanms-1ms_region-0ms_offset",
                         "--audio-error -1ms","--audio-error 61s","--audio-error 30",
                         "--clock-sync","--audio-error"})
        rejects([&]{(void)parse_matrix_link(bad);},std::string("Invalid Matrix timing command accepted: ")+bad);
    rejects([]{(void)format_matrix_link({.clock_sync="invalid"});},
            "Invalid programmatic Matrix clock policy exported");
    rejects([]{(void)format_matrix_link({.audio_error="61s"});},
            "Invalid programmatic Matrix audio allowance exported");
    for(unsigned channel=0;channel<=10;++channel) {
        const auto patch=parse_matrix_link("--fec-channel="+std::to_string(channel));
        check(patch.fec_channel==std::to_string(channel)&&parse_matrix_link(format_matrix_link(patch))==patch,
              "Matrix FEC channel did not round trip, including explicit default");
    }
    for(const auto* channel:{"01","11","a","abcd","abcde","10000","99999","00001"}) {
        const auto patch=parse_matrix_link(std::string("--fec-channel=")+channel);
        check(patch.fec_channel&&*patch.fec_channel==channel&&
              format_matrix_link(patch).find(std::string("--fec-channel ")+channel)!=std::string::npos&&
              parse_matrix_link(format_matrix_link(patch))==patch,
              "Named Matrix FEC channel did not round trip");
    }
    for(const auto* channel:{"A","dog25","25dog","abcdef","123456"}) {
        rejects([&]{(void)format_matrix_link({.fec_channel=channel});},
                "Invalid programmatic Matrix FEC channel was exported");
    }
    for(const auto* profile:{"off","fake-fcc","fake-eu","fake-list"}) {
        const auto patch=parse_matrix_link(std::string("--fhss=")+profile);
        check(patch.fhss==profile&&!patch.fhss_dwell&&!patch.fhss_list&&
              parse_matrix_link(format_matrix_link(patch))==patch,
              "Matrix FHSS profile did not preserve omitted fields");
    }
    for(const auto* dwell:{"auto","0.4","1","2","4","10","20","40"}) {
        const auto patch=parse_matrix_link(std::string("--fhss-dwell ")+dwell);
        check(patch.fhss_dwell==dwell&&!patch.fhss&&!patch.fhss_list&&
              parse_matrix_link(format_matrix_link(patch))==patch,
              "Matrix FHSS dwell did not round trip independently");
    }
    const auto hopping=parse_matrix_link("--modem matrix --fhss fake-list --fhss-dwell 0.4 "
                                         "--fhss-list '30.0015MHz,30.0075MHz' --fec-channel 2");
    check(hopping.fhss=="fake-list"&&hopping.fhss_dwell=="0.4"&&
          hopping.fhss_list=="30001500,30007500"&&hopping.fec_channel=="2"&&
          parse_matrix_link(format_matrix_link(hopping))==hopping,
          "Matrix FHSS settings failed to round trip with other link settings");
    for(const auto* bad:{"--fhss unknown","--fhss-dwell 0.5","--fhss-dwell 0.40",
                         "--fhss fake-eu --fhss fake-fcc","--fhss-dwell 4 --fhss-dwell 2",
                         "--fhss-list '1MHz'","--fhss-list '1MHz,1MHz'",
                         "--fhss-list '1MHz,2MHz' --fhss-list '3MHz,4MHz'","--fhss-list-file x"})
        rejects([&]{(void)parse_matrix_link(bad);},std::string("Invalid Matrix FHSS command accepted: ")+bad);
    rejects([]{(void)format_matrix_link({.fhss_dwell="3"});},
            "Invalid programmatic Matrix FHSS dwell accepted");
    // A full list may use the entire list byte allowance in addition to the
    // surrounding command. Exercise both text and already split entry points.
    std::string list;
    for(unsigned i=0;i<512;++i) {
        if(i)list+=',';
        list+=std::to_string(30000000+i);
    }
    const auto canonical=list;
    list.append(16384-list.size(),' ');
    const auto large=parse_matrix_link("--modem matrix --fhss fake-list --fhss-list '"+list+"'");
    const std::vector<std::string> hop_arguments{"--modem","matrix","--fhss","fake-list","--fhss-list="+list};
    check(large.fhss_list==canonical&&parse_matrix_link_arguments(hop_arguments)==large&&
          parse_matrix_link(format_matrix_link(large))==large,
          "Full Matrix FHSS list exceeded the link command routing allowance");
    rejects([&]{(void)parse_matrix_link("--fhss-list '"+list+" '");},
            "Oversized Matrix FHSS list accepted");
    rejects([&]{(void)parse_matrix_link("--fhss-list '"+canonical+",31000000'");},
            "Matrix accepted more than 512 RF shifts");
    rejects([&]{(void)parse("--fhss-list '"+canonical+"'");},
            "The Matrix list allowance leaked into the Robust command parser");
    // Both sides of a channel boundary must survive command export exactly.
    for(const double boundary:{8125.005,8125.015,30001512.5}) {
        for(const double hz:{std::nextafter(boundary,0.),boundary,
                             std::nextafter(boundary,std::numeric_limits<double>::infinity())}) {
            MatrixLinkPatch patch;
            patch.carrier=MatrixCarrier{hz};
            patch.shift_hz=hz;
            patch.fec_channel="10";
            check(parse_matrix_link(format_matrix_link(patch))==patch,
                  "Matrix frequency near a channel boundary lost precision on export");
        }
    }
    const auto carrier=parse_matrix_link("--carrier '8.12345 kHz' --shift 119.375Hz");
    const auto carrier_auto=parse_matrix_link("--carrier Auto");
    check(carrier.carrier==MatrixCarrier{8123.45}&&carrier.shift_hz==119.375&&
          parse_matrix_link(format_matrix_link(carrier))==carrier&&
          carrier_auto.carrier==MatrixCarrier{}&&parse_matrix_link(format_matrix_link(carrier_auto))==carrier_auto,
          "Absolute Matrix carrier, RF translation and explicit Auto must round trip independently");
    const auto grouped=parse_matrix_link("--shift '450,000 kHz' --tx-power 30uW --doppler '100 knots'");
    const auto grouped_command=format_matrix_link(grouped);
    check(grouped.shift_hz==450e6&&grouped.transmit_power==MatrixPower{30,"uw"}&&
          grouped.doppler==datapump::tuning::parse_doppler("100 knots").canonical&&
          grouped_command.find("--tx-power 30uW")!=std::string::npos&&parse_matrix_link(grouped_command)==grouped,
          "Grouped Matrix RF shift, microwatts and fixed Doppler did not round trip independently");
    const auto doppler_reset=parse_matrix_link("--doppler 0.000000c");
    check(doppler_reset.doppler=="0.000000c"&&!partial.doppler&&
          parse_matrix_link(format_matrix_link(doppler_reset))==doppler_reset,
          "Matrix lost the distinction between omitting and explicitly clearing fixed Doppler");
    check(parse_matrix_rf_shift("4.5e8")==450e6&&format_matrix_rf_shift(450e6)=="450,000 kHz"&&
          format_matrix_rf_shift(0)=="0 kHz",
          "Matrix RF shift did not support legacy bare Hz and present grouped kHz");
    for(const auto hz:{119.375,-125.,30'000'001.125,-449'999'922.7804,5.8e9})
        check(parse_matrix_rf_shift(format_matrix_rf_shift(hz))==hz,
              "Matrix grouped RF shift formatting changed the input frequency");
    const auto eme=parse_matrix_link("--shift 5.8GHz --rf-oscillator gpsdo-ocxo --if-frequency '432 MHz' "
        "--if-oscillator ic-7100 --rx-tuning-error-hz 15");
    const auto eme_reset=parse_matrix_link("--if-frequency off --rx-tuning-error-hz auto");
    check(eme.shift_hz==5.8e9&&eme.shift_oscillator=="gpsdo-ocxo"&&eme.if_frequency_hz==432e6&&
          eme.if_oscillator=="ic-7100"&&eme.receive_tuned_rf_error_hz==15.&&
          parse_matrix_link(format_matrix_link(eme))==eme,
          "Matrix launch command confused the RF shift, IF radio, and tuned RX error");
    check(eme_reset.if_frequency_hz==0.&&eme_reset.receive_tuned_rf_error_hz==0.&&
          !eme_reset.if_oscillator&&!eme_reset.shift_hz&&parse_matrix_link(format_matrix_link(eme_reset))==eme_reset,
          "Matrix launch command lost explicit IF and tuning resets");
    const auto wide_eme=parse_matrix_link("--receive-if=wide-eme --shift 5.8GHz --rf-oscillator ic-7100");
    const auto coarse_eme=parse_matrix_link("--receive-if wide-eme-coarse --shift 5.8GHz --rf-oscillator cb-ssb");
    const auto automatic_if=parse_matrix_link("--receive-if auto");
    const auto ordinary_if=parse_matrix_link("--receive-if ordinary");
    check(wide_eme.wide_eme_capture==true&&wide_eme.shift_hz==5.8e9&&wide_eme.shift_oscillator=="ic-7100"&&
          !wide_eme.if_frequency_hz&&!wide_eme.receive_tuned_rf_error_hz&&
          parse_matrix_link(format_matrix_link(wide_eme))==wide_eme&&automatic_if.wide_eme_capture==false&&
          parse_matrix_link(format_matrix_link(automatic_if))==automatic_if&&!partial.wide_eme_capture,
          "Matrix launch command failed to distinguish custom wide EME capture, explicit Auto and omission");
    check(coarse_eme.wide_eme_capture==true&&coarse_eme.wide_eme_coarse==true&&
          coarse_eme.shift_hz==5.8e9&&coarse_eme.shift_oscillator=="cb-ssb"&&
          !coarse_eme.if_frequency_hz&&!coarse_eme.receive_tuned_rf_error_hz&&
          !wide_eme.wide_eme_coarse&&!automatic_if.wide_eme_coarse&&!partial.wide_eme_coarse&&
          parse_matrix_link(format_matrix_link(coarse_eme))==coarse_eme,
          "Matrix coarse EME capture did not preserve the independent full-frequency oscillator declaration");
    check(ordinary_if.wide_eme_capture==false&&ordinary_if.ordinary_eme_capture==true&&
          !ordinary_if.wide_eme_coarse&&!automatic_if.ordinary_eme_capture&&!partial.ordinary_eme_capture&&
          parse_matrix_link(format_matrix_link(ordinary_if))==ordinary_if,
          "Matrix command failed to distinguish Ordinary receive IF from Auto selection");
    const auto check_waveform=[&](std::string_view id) {
        const auto explicit_waveform=parse_matrix_link(std::string("--waveform ").append(id));
        check(explicit_waveform.waveform==id&&parse_matrix_link(format_matrix_link(explicit_waveform))==explicit_waveform,
              "Matrix waveform command did not round trip");
    };
    check_waveform("auto");
    for(const auto waveform:datapump::matrix::supported_waveforms)
        check_waveform(datapump::matrix::waveform_id(waveform));
    const auto unknown=parse_matrix_link("--carrier-slew-hz-per-second unknown");
    const auto stationary=parse_matrix_link("--carrier-slew-hz-per-second 0");
    const auto rapid=parse_matrix_link("--carrier-slew-hz-per-second 4");
    const auto daily=parse_matrix_link("--experimental-daily-carrier --path-loss-db 154");
    check(unknown.carrier_motion==MatrixCarrierMotion{.environment="offset-only"}&&stationary.carrier_motion==MatrixCarrierMotion{0.}&&
          rapid.carrier_motion==MatrixCarrierMotion{4.}&&parse_matrix_link(format_matrix_link(rapid))==rapid&&
          daily.carrier_motion==MatrixCarrierMotion{.experimental_daily=true}&&
          parse_matrix_link(format_matrix_link(unknown))==unknown&&
          parse_matrix_link(format_matrix_link(stationary))==stationary&&parse_matrix_link(format_matrix_link(daily))==daily,
          "Matrix lost the distinction between unknown, zero and experimental daily carrier motion");
    for(const auto id:{"auto","steady-room","indoor-hvac","rapid-thermal","verified-lock","offset-only"}) {
        const auto scenario=parse_matrix_link(std::string("--oscillator-environment ")+id);
        check(scenario.carrier_motion==MatrixCarrierMotion{.environment=id}&&
              parse_matrix_link(format_matrix_link(scenario))==scenario,
              "Matrix oscillator environment did not round trip");
    }
    const auto split=parse_matrix_link("--rf-oscillator-environment=steady-room "
        "--oscillator-environment indoor-hvac --baseband-oscillator-environment rapid-thermal");
    check(split.carrier_motion==MatrixCarrierMotion{.environment="indoor-hvac",
              .baseband_environment="rapid-thermal",.rf_environment="steady-room"}&&
          parse_matrix_link(format_matrix_link(split))==split&&
          parse_matrix_link("--oscillator-environment indoor-hvac --baseband-oscillator-environment rapid-thermal "
                            "--rf-oscillator-environment steady-room")==split,
          "Separate Matrix oscillator environments depend on option order or failed to round trip");
    const auto rf_only=parse_matrix_link("--rf-oscillator-environment steady-room");
    check(rf_only.carrier_motion==MatrixCarrierMotion{.rf_environment="steady-room"}&&
          parse_matrix_link(format_matrix_link(rf_only))==rf_only,
          "An RF-only Matrix declaration did not preserve the common Auto preset");
    for(const auto bad:{"--tx-power -1W","--tx-power 0mW","--tx-power 0uW","--tx-power 1","--noise-dbm-hz nan",
                        "--modem robust --tx-power 1W","--shift --path-loss-db 5","--oscillator baseband-clock",
                        "--shift '45,00 kHz'","--shift '1,,000 kHz'","--shift '4.5e,8 Hz'","--doppler 1c",
                        "--carrier -1Hz","--carrier nAn","--carrier 1e10000Hz","--carrier ' '",
                        "--fec-channel -1","--fec-channel 1.5","--fec-channel abc_def",
                        "--fec-channel abcdef","--fec-channel ab09cdef12","--fec-channel suggest",
                        "--fec-channel dog25","--fec-channel 1e0",
                        "--fec-channel A","--fec-channel é","--fec-channel",
                        "--fec-channel 0 --fec-channel 1","--cdma-channel field",
                        "--spread-preset 'unknown'","--waveform 15.625-22","--path-loss-db 150;echo","--rate 3600",
                        "--carrier-slew-hz-per-second -0.01","--oscillator-environment snow",
                        "--experimental-daily-carrier=yes","--experimental-daily-carrier --carrier-slew-hz-per-second 0",
                        "--carrier-slew-hz-per-second unknown --experimental-daily-carrier",
                        "--oscillator-environment indoor-hvac --carrier-slew-hz-per-second 2",
                        "--experimental-daily-carrier --oscillator-environment auto",
                        "--oscillator-environment auto --oscillator-environment steady-room",
                        "--baseband-oscillator-environment auto --baseband-oscillator-environment steady-room",
                        "--rf-oscillator-environment auto --rf-oscillator-environment auto",
                        "--baseband-oscillator-environment offset-only","--rf-oscillator-environment imaginary",
                        "--baseband-oscillator-environment auto --experimental-daily-carrier",
                        "--carrier-slew-hz-per-second 0 --rf-oscillator-environment steady-room",
                        "--rf-oscillator-environment indoor-hvac --oscillator-environment offset-only",
                        "--if-frequency -1Hz","--if-frequency 1e10000Hz","--if-oscillator imaginary",
                        "--rx-tuning-error-hz -1","--rx-tuning-error-hz 3501","--rx-tuning-error-hz nan",
                        "--receive-if wide","--receive-if"})
        rejects([&]{(void)parse_matrix_link(bad);},std::string("Malformed Matrix command accepted: ")+bad);
    rejects([]{(void)parse_matrix_link("--carrier-slew-hz-per-second "+
                format_number(datapump::matrix::maximum_declared_carrier_slew_hz_per_second+1.));},
            "Out-of-range measured Matrix slew was accepted");
    rejects([]{(void)format_matrix_link({.transmit_power=MatrixPower{1,"kW"}});},
            "Unsupported Matrix programmatic power unit accepted");
    rejects([]{(void)format_matrix_link({.carrier_motion=MatrixCarrierMotion{.slew_hz_per_second=0.,
                .rf_environment="steady-room"}});},"Incompatible programmatic Matrix motion settings accepted");
}
void matrix_carrier_control_layout() {
    const auto& controls=ui::console_screen();
    const auto carrier=std::ranges::find(controls,ui::Field::matrix_link_carrier,&ui::Control::field);
    check(carrier!=controls.end()&&carrier->kind==ui::Kind::text&&carrier->slot==ui::Slot::matrix_link_carrier,
          "Matrix Console did not expose an editable absolute carrier control");
    const auto rf_shift=std::ranges::find(controls,ui::Field::matrix_link_rf_shift,&ui::Control::field);
    const auto doppler=std::ranges::find(controls,ui::Field::matrix_link_doppler,&ui::Control::field);
    check(rf_shift!=controls.end()&&rf_shift->kind==ui::Kind::text&&rf_shift->slot==ui::Slot::matrix_link_rf_shift&&
          doppler!=controls.end()&&doppler->kind==ui::Kind::text&&doppler->slot==ui::Slot::matrix_link_doppler&&
          !doppler->developer_only,"Matrix Console failed to expose RF shift and fixed Doppler separately");
    for(const auto width:{900,ui::min_width,ui::default_width}) {
        for(const bool developer:{false,true}) {
            const ui::DesktopLayout layout(width,ui::matrix_min_height,true,false,developer);
            const auto& field=layout[carrier->slot];
            const auto& status=layout[ui::Slot::matrix_link_status];
            const auto& side=layout[developer?ui::Slot::matrix_link_command:ui::Slot::matrix_qr];
            check(field.w>=110&&field.x+field.w<=status.x&&status.w>=104&&status.x+status.w<=side.x,
                  "Matrix Carrier compressed the link status or collided with the adjacent Console panel");
            const auto& shift=layout[rf_shift->slot];
            const auto& fixed=layout[doppler->slot];
            check(shift.w>0&&fixed.w>0&&shift.y==fixed.y&&shift.x+shift.w<=fixed.x&&fixed.x+fixed.w<=side.x,
                  "Matrix RF shift and fixed Doppler overlapped or extended into the adjacent Console panel");
        }
    }
}
void startup() {
    const auto invoke=[](std::vector<std::string> arguments,const std::function<int(Launch)>& run) {
        arguments.insert(arguments.begin(),"datapump-gui");std::vector<char*> argv;
        for(auto& argument:arguments)argv.push_back(argument.data());
        return gui_main(static_cast<int>(argv.size()),argv.data(),"test",run);
    };
    // Actual manual launcher settings, reaching the backend callback. --help
    // used to bypass parsing and therefore missed --audio-error default.
    bool manual_started=false;
    check(invoke({"--tx-dbm","36.020599913279625",
        "--path-loss-db","60","--noise-dbm-hz","-164","--oscillator","crystal",
        "--rf-oscillator","gpsdo-xo","--shift","3e7","--search-margin","3",
        "--reference","independent","--target-snr","40","--rate","360",
        "--carrier","30001500","--doppler","0.000000c","--dsp-workspace","50%",
        "--clock-sync","default","--audio-error","default","--dsss-mode","interleave",
        "--dsss-factor","10","--dsss-version","interleave","--minimum-carrier-spacing","265","--search-arithmetic","default",
        "--receiver-strategy","complex","--receiver-cpu-budget","0.37",
        "--live-duplex","yes","--fhss","fake-fcc","--keyfile=/synthetic/not-opened",
        "--key-name=Default","--tx-key","named"},[&](Launch launch) {
            manual_started=true;check(launch.settings&&launch.settings->audio_timing_error_seconds==.07&&
                launch.settings->clock_sync=="default"&&launch.settings->fhss=="fake-fcc"&&
                launch.settings->receiver_strategy=="complex"&&launch.settings->receiver_cpu_budget==.37&&
                launch.settings->minimum_carrier_spacing_hz==265,
                "manual launcher did not resolve its actual options");return 73;
        })==73&&manual_started,"manual launcher failed before GUI startup");
    unsigned called=0;
    check(invoke({"--monochrome","--simulation","--target-snr=-8","--rate","3.6kHz",
                  "--carrier","1500","--dsp-workspace","75%","--keyfile","private keys/key's file",
                  "--key-name","none","--tx-key","named"},[&](Launch launch) {
        ++called;check(!launch.color&&launch.simulation&&launch.settings&&launch.settings->target_db_hz==-8&&
            launch.settings->rate_hz==3600&&launch.settings->workspace_percent==75&&
            launch.settings->keyfile=="private keys/key's file"&&launch.settings->key_name=="none"&&launch.settings->tx_key=="named",
            "GUI startup must forward validated settings alongside existing launch flags");return 27;
    })==27&&called==1,"GUI startup callback must run once with the parsed settings");
    check(invoke({},[&](Launch launch){++called;check(!launch.settings&&!launch.simulation,
        "ordinary GUI startup defaults must remain unchanged");return 0;})==0,"empty startup failed");
    std::string full_list;
    for(unsigned i=0;i<200;++i) {
        if(i)full_list+=',';
        full_list+=std::to_string(30000000+i);
    }
    const auto canonical_list=full_list;
    full_list.append(8192-full_list.size(),' ');
    check(invoke({"--fhss-list",full_list,"--fhss-dwell=20","--modem=matrix","--fhss","fake-list"},
                 [&](Launch launch) {
        check(!launch.settings&&launch.matrix_link&&launch.matrix_link->fhss=="fake-list"&&
              launch.matrix_link->fhss_dwell=="20"&&launch.matrix_link->fhss_list==canonical_list,
              "Matrix FHSS arguments did not reach the launcher callback");
        return 41;
    })==41,"Full Matrix FHSS list failed through the actual launcher");
    check(invoke({"--modem=matrix"},[](Launch launch) {
        Application app(std::move(launch));
        using F=ui::Field;
        const auto expected=launch_command::parse_matrix_link(
            "--tx-power 2mW --path-loss-db 130 --noise-dbm-hz -137 --extra-margin-db 10 "
            "--oscillator crystal --rf-oscillator ic-7100 --spread-preset ft8-disturbed --waveform auto "
            "--shift 14000000 --carrier auto --oscillator-environment auto");
        check(app.field(F::fast_mode).selected=="matrix"&&
              app.field(F::matrix_link_plan).text.starts_with("Link settings accepted")&&
              launch_command::parse_matrix_link(app.field(F::matrix_link_command).text)==expected,
              "Matrix startup did not accept and export its default link settings");
        return 0;
    })==0,"Matrix default configuration failed through the actual launcher");
    check(invoke({"--modem=matrix","--simulation","--experimental-daily-carrier","--tx-power","2mW",
                  "--noise-dbm-hz","-175"},[](Launch launch) {
        check(!launch.settings&&launch.simulation&&launch.matrix_link&&
              launch.matrix_link->transmit_power==launch_command::MatrixPower{2,"mw"}&&
              launch.matrix_link->carrier_motion==launch_command::MatrixCarrierMotion{.experimental_daily=true},
              "Matrix startup did not reach its distinct launch route");
        Application app(std::move(launch));
        check(app.page()==ui::Page::console&&app.field(ui::Field::fast_mode).selected=="matrix"&&
              app.field(ui::Field::matrix_source).selected=="simulation"&&
              app.field(ui::Field::matrix_radio_fsk).text=="2"&&app.field(ui::Field::matrix_link_noise).text=="-175"&&
              app.field(ui::Field::matrix_link_loss).text=="130"&&app.field(ui::Field::matrix_link_rf_shift).text=="14,000 kHz"&&
              app.field(ui::Field::matrix_link_spread).selected=="ft8-disturbed"&&
              app.field(ui::Field::matrix_link_carrier_slew).text=="daily",
              "Matrix startup did not apply its link settings on Console");
        return 39;
    })==39,"The Matrix command failed through the actual launcher");
    check(invoke({"--modem=matrix","--simulation","--oscillator-environment=steady-room"},[](Launch launch) {
        Application app(std::move(launch));
        check(app.field(ui::Field::matrix_link_environment).selected=="steady-room"&&
              app.field(ui::Field::matrix_link_command).text.find("--oscillator-environment steady-room")!=std::string::npos,
              "Matrix startup did not select the requested oscillator environment on the Console");
        return 26;
    })==26,"The Matrix oscillator environment failed through the actual launcher");
    check(invoke({"--modem=matrix","--simulation","--carrier","8.12345 kHz"},[](Launch launch) {
        check(!launch.settings&&launch.simulation&&launch.matrix_link&&
              launch.matrix_link->carrier==launch_command::MatrixCarrier{8123.45},
              "Matrix startup sent the absolute carrier to the wrong modem or lost its precision");
        return 26;
    })==26,"The Matrix carrier command failed through the actual launcher");
    check(invoke({"--modem=matrix","--simulation","--shift","450,000 kHz","--tx-power","1uW",
                  "--doppler","-100 kph"},[](Launch launch) {
        check(!launch.settings&&launch.simulation&&launch.matrix_link&&launch.matrix_link->shift_hz==450e6&&
              launch.matrix_link->transmit_power==launch_command::MatrixPower{1,"uw"}&&
              launch.matrix_link->doppler==datapump::tuning::parse_doppler("-100 kph").canonical,
              "Matrix startup did not forward grouped RF shift, microwatts and fixed Doppler separately");
        return 26;
    })==26,"The Matrix grouped shift and Doppler command failed through the actual launcher");
    check(invoke({"--modem","matrix","--tx-power","1500W","--path-loss-db","186","--noise-dbm-hz","-178",
                  "--extra-margin-db","3","--oscillator","crystal","--rf-oscillator","gpsdo-xo",
                  "--spread-preset","eme-focused","--waveform","auto","--shift","5.8e+09",
                  "--carrier","auto","--oscillator-environment","verified-lock"},[](Launch launch) {
        check(launch.matrix_link&&launch.matrix_link->shift_hz==5.8e9&&
              launch.matrix_link->carrier_motion==launch_command::MatrixCarrierMotion{.environment="verified-lock"},
              "Matrix launcher changed the verified-lock microwave declaration");
        Application app(std::move(launch));
        using F=ui::Field;
        check(app.field(F::matrix_link_capture).selected=="auto"&&
              app.field(F::matrix_link_plan).text.starts_with("Link settings accepted")&&
              app.field(F::matrix_link_plan).text.find("62.5 Hz rate / 62.5 Hz spacing")!=std::string::npos&&
              app.field(F::matrix_preamble_repeats).selected=="auto"&&!app.field(F::matrix_preamble_repeats).enabled,
              "Verified-lock EME startup failed to keep ordinary capture without an acquisition lead-in");
        return 13;
    })==13,"The exact verified-lock EME command failed through the native launcher");
    check(invoke({"--modem","matrix","--tx-power","1mW","--path-loss-db","175",
                  "--noise-dbm-hz","-174","--extra-margin-db","3","--oscillator","crystal",
                  "--rf-oscillator","ic-7100","--spread-preset","hf-midlatitude-moderate","--waveform","auto",
                  "--shift","3e+07","--oscillator-environment","auto"},[](Launch launch) {
        check(launch.matrix_link&&launch.matrix_link->path_loss_db==175.&&launch.matrix_link->shift_hz==30.e6&&
              launch.matrix_link->carrier_motion==launch_command::MatrixCarrierMotion{},
              "The 175 dB Matrix link did not preserve the common Auto environment through startup");
        return 26;
    })==26,"The 175 dB Matrix command failed through the actual launcher");
    std::ostringstream errors;
    {
        struct Restore {std::streambuf* previous;~Restore(){std::cerr.rdbuf(previous);}} restore{std::cerr.rdbuf(errors.rdbuf())};
        for(const auto& arguments:std::vector<std::vector<std::string>>{{"--unknown"},{"--tx-dbm"},{"--self-check","--audio-error","50"},
                {"--auto-pattern"},{"--pattern","tone-1"},{"--helper-frequency","high"},
                {"--short-target-snr","32"},{"--long-target-snr","55"},
                {"--rate","nan"},{"--target-snr","201"},{"stray"},{"--rate","--simulation"},
                {"--smoke-timeout","9"},{"--smoke-timeout","1200.000001"},{"--smoke-timeout","1201"},
                {"--smoke-timeout","nan"},{"--smoke-timeout","inf"},
                {"--modem"},{"--modem","unknown"},{"--modem=matrix","--rate","3600"}})
            check(invoke(arguments,[&](Launch){++called;return 0;})==1,"invalid startup must fail before launching a backend");
    }
    check(called==2&&!errors.str().empty(),"invalid startup invoked a backend or lacked an error");
    for(const auto& value:{"10","600","1200"})
        check(invoke({"--smoke-test","--smoke-timeout",value},[&](Launch launch) {
            check(launch.smoke&&launch.timeout==std::stod(value),"Smoke startup changed its configured workload limit");
            return 29;
        })==29,"A bounded smoke workload allowance was rejected");
    errors.str({});errors.clear();
    {
        struct Restore {std::streambuf* previous;~Restore(){std::cerr.rdbuf(previous);}} restore{std::cerr.rdbuf(errors.rdbuf())};
        check(invoke({"--smoke-test"},[](Launch) -> int {
            throw datapump::Error("Shared GUI smoke timed out in phase 17: stalled work");
        })==1&&errors.str().starts_with("Data Pump test: "),
            "An ordinary timeout was misclassified as a typed workload result");
        errors.str({});errors.clear();
        check(invoke({"--smoke-test"},[](Launch) -> int {throw std::runtime_error("Assertion failed");})==1&&
            errors.str()=="Data Pump test: Assertion failed\n",
            "A correctness failure was downgraded to a workload result");
    }
}
}
int main() {
    try {parsing_and_formatting();helper_settings();invalid_commands();matrix_link_commands();matrix_carrier_control_layout();startup();std::cout<<"GUI launch command tests passed\n";return 0;}
    catch(const std::exception& error){std::cerr<<"GUI launch command tests failed: "<<error.what()<<'\n';return 1;}
}
