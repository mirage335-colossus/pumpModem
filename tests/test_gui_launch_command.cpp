#include "application.hpp"
#include "launch_command.hpp"
#include "fhss_profile.hpp"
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
// Shared tokenization and validation are exercised through the surviving
// Matrix command interface, including quoted values and partial updates.
void invalid_commands() {
    using namespace launch_command;
    for(const auto* command:{"", "  \n\t", "./datapump-gui", "\"\" --tx-power 1W", "--unknown 1",
            "--tx-power", "--tx-power=", "--tx-power --path-loss-db 170", "--tx-power '1W",
            "--path-loss-db nan", "--path-loss-db inf", "--path-loss-db +-1", "--path-loss-db -1",
            "--noise-dbm-hz NaN", "--extra-margin-db -1", "--shift 1e308GHz",
            "--shift '1 2 MHz'", "--carrier '1 GHz extra'", "--oscillator imaginary",
            "--rf-oscillator imaginary", "--shift $(touch /tmp/never)", "--path-loss-db 150;echo",
            "--modem fast", "--rate 3600"})
        rejects([&]{(void)parse_matrix_link(command);},std::string("Invalid Matrix command accepted: ")+command);
    rejects([]{(void)parse_matrix_link("--shift "+std::string(8193,'x'));},"Oversized command accepted");
    rejects([]{(void)format_matrix_link({.path_loss_db=std::numeric_limits<double>::infinity()});},
            "Non-finite programmatic export accepted");
    for(const auto& [power,expected]:std::vector<std::pair<std::string,double>>{
            {"1.5kW",1500},{"100 W",100},{"40W",40},{"2mW",.002},{"30uW",.00003},{"1 µW",.000001},{"1500",1500},{"0",0}}) {
        const auto patch=parse_matrix_link("--helper-power '"+power+"' --helper-ratio-limit 90dB --helper-callsign 'N0CALL/P'");
        check(patch.helper_power_w&&std::abs(*patch.helper_power_w-expected)<1e-12&&
              patch.helper_ratio_limit_db==90&&patch.helper_callsign=="N0CALL/P"&&
              parse_matrix_link(format_matrix_link(patch))==patch,"Matrix Helper settings did not round trip");
    }
    for(const auto* command:{"--helper-power -1","--helper-power nan","--helper-power 1e308kW",
            "--helper-ratio-limit 30","--helper-ratio-limit 91",
            "--helper-callsign 12345678901234567","--helper-callsign 'N0CÄLL'"})
        rejects([&]{(void)parse_matrix_link(command);},"Invalid Matrix Helper setting accepted");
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
    const auto exact_span=parse_matrix_link("--waveform auto --mfsk-message-words 384");
    check(exact_span.mfsk_message_words==384&&
          parse_matrix_link(format_matrix_link(exact_span))==exact_span&&
          format_matrix_link(exact_span).find("--mfsk-message-words 384")!=std::string::npos,
          "Exact MFSK DATA span did not round trip through the link command");
    const auto automatic_span=parse_matrix_link("--mfsk-message-words auto");
    check(automatic_span.mfsk_message_words==0&&
          parse_matrix_link(format_matrix_link(automatic_span))==automatic_span,
          "Auto MFSK DATA span did not round trip through the link command");
    check(parse_matrix_link("--mfsk-message-words 1024").mfsk_message_words==
          datapump::matrix::Profile::mfsk_max_message_words,
          "Maximum supported MFSK DATA span was rejected");
    for(const auto bad:{"--mfsk-message-words 1","--mfsk-message-words 1025",
            "--mfsk-message-words -2","--mfsk-message-words 2 --mfsk-message-words 3"})
        rejects([&]{(void)parse_matrix_link(bad);},"Invalid exact MFSK DATA span accepted");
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
          !hopping.fhss_lower&&!hopping.fhss_upper&&
          parse_matrix_link(format_matrix_link(hopping))==hopping,
          "Matrix FHSS settings failed to round trip with other link settings");
    const auto offsets=parse_matrix_link("--fhss-lower '-1.5 kHz' --fhss-upper 2k");
    check(offsets.fhss_lower=="-1500"&&offsets.fhss_upper=="2000"&&
          parse_matrix_link(format_matrix_link(offsets))==offsets,
          "Matrix FHSS offsets lost their sign or scale");
    const auto reset_upper=parse_matrix_link("--fhss-upper auto");
    check(!reset_upper.fhss_lower&&reset_upper.fhss_upper=="Auto"&&
          parse_matrix_link(format_matrix_link(reset_upper))==reset_upper&&
          fhss::parse_range("0","Auto").relative,
          "Explicit FHSS Auto was confused with an omitted field");
    {
        using namespace datapump;
        static_assert(!fhss::satellite_available());
        satellite::Mode mode{12345,"Example",2405e6,145e6,20000.,true,0.,""};
        const double low=mode.uplink_hz-1500.-10000.;
        matrix::Fhss hops{.mode=matrix::FhssMode::list,.shifts_hz={20.,10.,50.,30.}};
        const auto dials=fhss::satellite_dials(mode,hops,low,1500.,2000.);
        check(dials==std::vector<double>{low+5625.,low+1250.,low+18750.,low+10000.},
              "Satellite FHSS lost irregular list spacing, order or passband guards");
        hops.mode=matrix::FhssMode::fcc;
        const auto generic=fhss::satellite_dials(mode,hops,low,1500.,2000.);
        check(generic.size()==8&&generic.front()==low+1250.&&generic.back()==low+18750.,
              "Narrow microwave transponder failed to use the generic guarded spacing");
        hops.range=fhss::parse_range("5000","10000");
        const auto restricted=fhss::satellite_dials(mode,hops,low,1500.,2000.);
        check(restricted==std::vector<double>{low+5000.,low+7500.,low+10000.},
              "Satellite FHSS ignored an explicit range relative to the RF shift");
        mode.fm_only=true;
        check(fhss::satellite_dials(mode,hops,low,1500.,2000.).empty(),
              "FM receive target offered satellite hopping");
    }
    for(const auto* bad:{"--fhss unknown","--fhss-dwell 0.5","--fhss-dwell 0.40",
                         "--fhss-lower auto","--fhss-upper nan","--fhss-lower 1k --fhss-upper 1k",
                         "--fhss-lower 1k --fhss-lower 2k","--fhss-upper auto --fhss-upper 5k",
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
    for(const auto* value:{"0c","0.001c","-0.001c","-35knots","100mph","20kph","-0.1%"}) {
        const auto patch=parse_matrix_link(std::string("--carrier 1001500 --shift 1000000 --doppler ")+value);
        check(patch.carrier==MatrixCarrier{1001500}&&patch.shift_hz==1000000&&
              patch.doppler==datapump::tuning::parse_doppler(value).canonical&&
              parse_matrix_link(format_matrix_link(patch))==patch,
              "Fixed Doppler must preserve both nominal frequencies and round trip the signed adjustment");
    }
    for(const auto* value:{"1c","-1c","nan%","-100%","10","10Hz"})
        rejects([&]{(void)parse_matrix_link(std::string("--doppler ")+value);},
                "Invalid fixed Doppler accepted by the Matrix link editor");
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
    const auto rf_shift=std::ranges::find(controls,ui::Field::transceiver_rf_shift,&ui::Control::field);
    const auto doppler=std::ranges::find(controls,ui::Field::matrix_link_doppler,&ui::Control::field);
    check(rf_shift!=controls.end()&&rf_shift->kind==ui::Kind::text&&rf_shift->slot==ui::Slot::transceiver_rf_shift&&
          rf_shift->persistent&&std::ranges::none_of(controls,[](const auto& c){return c.field==ui::Field::matrix_link_rf_shift;})&&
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
            check(shift.w>0&&fixed.w>0&&shift.y+shift.h<=fixed.y&&shift.x+shift.w<=width&&fixed.x+fixed.w<=side.x,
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
    unsigned called=0;
    check(invoke({"--monochrome","--simulation","--modem","matrix","--tx-power","2mW",
                  "--clock-sync","default","--audio-error","default"},[&](Launch launch) {
        ++called;
        check(!launch.color&&launch.simulation&&launch.matrix_link&&
              launch.matrix_link->transmit_power==launch_command::MatrixPower{2,"mw"}&&
              launch.matrix_link->clock_sync=="default"&&launch.matrix_link->audio_error=="default",
              "GUI startup must forward Matrix settings alongside existing launch flags");
        return 27;
    })==27&&called==1,"GUI startup callback must run once with the parsed settings");
    check(invoke({},[&](Launch launch){++called;check(!launch.matrix_link&&!launch.simulation,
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
        check(launch.matrix_link&&launch.matrix_link->fhss=="fake-list"&&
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
        check(launch.simulation&&launch.matrix_link&&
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
        check(launch.simulation&&launch.matrix_link&&
              launch.matrix_link->carrier==launch_command::MatrixCarrier{8123.45},
              "Matrix startup sent the absolute carrier to the wrong modem or lost its precision");
        return 26;
    })==26,"The Matrix carrier command failed through the actual launcher");
    check(invoke({"--modem=matrix","--simulation","--shift","450,000 kHz","--tx-power","1uW",
                  "--doppler","-100 kph"},[](Launch launch) {
        check(launch.simulation&&launch.matrix_link&&launch.matrix_link->shift_hz==450e6&&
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
    try {invalid_commands();matrix_link_commands();matrix_carrier_control_layout();startup();std::cout<<"GUI launch command tests passed\n";return 0;}
    catch(const std::exception& error){std::cerr<<"GUI launch command tests failed: "<<error.what()<<'\n';return 1;}
}
