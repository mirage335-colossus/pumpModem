#include "../src/gui/legacy/stations.hpp"
#include "../src/gui/legacy/traffic.hpp"
#include "../src/gui/legacy/ft_slots.hpp"
#include "../src/gui/legacy/ft_reply.hpp"
#include "../src/gui/legacy/radio.hpp"
#include "../src/gui/legacy/ft_calibration.hpp"
#include "../src/gui/legacy/ft_activity.hpp"
#include "../src/gui/matrix/satellite_map.hpp"
#include "datapump/modem.hpp"
#include "datapump/resampler.hpp"
#include "../src/gui/control_layout.hpp"
#include <algorithm>
#include <bit>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <tuple>

using namespace datapump;
using namespace datapump::gui;
using namespace datapump::gui::legacy_ui;
namespace {
using F=ui::Field;
using M=legacy::Mode;
void check(bool value,const char* reason) {if(!value)throw std::runtime_error(reason);}
void reports_over_satellites() {
    // Put both an active spacecraft and the receiver behind report markers.
    constexpr unsigned w=385,h=205;
    const auto sky=matrix_ui::satellite_map({{"RS-44",0,0,1200,true,true,-1,{{0,0},{30,85}},.4}},
                                            satellite::Site{0,60},5);
    std::vector<MapPoint> points{{0,0,false,true},{0,0,true,false},{0,60,true,false}};
    const auto overlay=world_map_reports(sky,points);
    check(map_hit(points,192,102,w,h)==0&&map_hit(points,252,102,w,h)==2,
          "Flat map hit and selected report no longer match the projected centers");
    points.clear();
    for(const auto format:{PixelFormat::rgb24,PixelFormat::gray8,PixelFormat::mono1}) {
        auto req=full_bitmap_request(w,h,format==PixelFormat::mono1,true);
        const auto paint=[&](const BitmapSource& source,BitmapImage& out) {
            source.paint(req,[&](unsigned x,unsigned y,PixelBlock b) {
                check(b.format==format,"World map overlay ignored display preference");
                out.blit(x,y,b);
            },format!=PixelFormat::gray8);
        };
        BitmapImage full(w,h),tile(w,h),base(w,h);
        paint(overlay,full);paint(sky,base);
        check(full.pixels()!=base.pixels(),"Satellite artwork obscured all reports");
        if(format==PixelFormat::rgb24) {
            const auto color=[&](unsigned x,unsigned char r,unsigned char g,unsigned char b) {
                const auto* p=full.pixels().data()+3*(102*w+x);
                return p[0]==r&&p[1]==g&&p[2]==b;
            };
            check(color(192,213,94,0)&&color(252,0,114,178),
                  "World map lost unsigned selection priority or authenticated color");
        }
        // Unaligned splits cross the marker and its selection ring.
        for(const auto damage:{PixelRect{0,0,193,h},PixelRect{193,0,w-193,107},PixelRect{193,107,w-193,h-107}}) {
            req.damage=damage;paint(overlay,tile);
        }
        check(full.pixels()==tile.pixels(),"Tiled repaint changed satellite or report pixels");
    }
}
void reports() {
    Stations::Fields fields;
    Stations map(fields);
    auto& list=fields[static_cast<std::size_t>(F::legacy_map_list)];
    const auto& detail=fields[static_cast<std::size_t>(F::legacy_map_detail)].text;
    map.receive({M::ft8,1000},"K1ABC W9XYZ R FN42");
    map.receive({M::ft4,1200},"K1ABC W9XYZ RR73");
    map.receive({M::ft8,1000},"K1ABC W9XYZ R FN42");
    check(map.publish()&&list.records.size()==1&&detail.find("W9XYZ")!=std::string::npos,"FT sender attribution or duplicate suppression failed");
    auto previous=map.revision();
    const auto id=list.selected;
    map.receive({M::bpsk31,1275},"DE N0CALL QTH IS IO91 73");
    map.receive({M::olivia4_2000,1500},"LOC EM12");
    map.receive({M::morse,800},"QTH 0 0");
    map.publish();
    check(list.records.size()==4&&detail.find("Morse")!=std::string::npos,"Text reports did not reach map");
    check(!map.click(400,200,800,400,previous),"Out-of-date map click was accepted");
    check(map.select(id)&&map.publish()&&detail.find("FN42")!=std::string::npos,"Report selection failed");
    check(map.click(400,200,800,400,map.revision())&&map.publish()&&detail.find("Morse")!=std::string::npos,"Marker hit did not select report");
    check(map.toggle(F::legacy_map_ft,false),"Could not disable FT");
    map.receive({M::ft4,600},"CQ K1SSB FN43");
    map.publish();
    check(list.records.size()==3&&!map.select(id),"Hidden station still reachable");
    map.toggle(F::legacy_map_ft,true);map.publish();
    check(list.records.size()==4,"Disabled source accumulated reports or lost earlier history");
    map.receive({M::bpsk31,1275},"DE N0CALL QTH IS IO91 73","id","N0CALL.pub");map.publish();
    check(list.records.size()==4,"Verified report duplicated preview");
    map.receive({M::bpsk31,1277},"DE N0CALL QTH IS IO91 73");
    map.receive({M::bpsk31,1275},"DE N0CALL QTH IS IO91 73","id","N0CALL.pub");map.publish();
    check(list.records.size()==4,"Late monitor copy duplicated a signed location");
    map.block_unsigned(true);map.publish();
    check(list.records.size()==1&&detail.find("N0CALL.pub")!=std::string::npos,"Signature-only map included unverified station or lost signer");
    map.refresh_trust([](const auto&){return false;});map.publish();
    check(list.records.empty(),"Quarantined signer remained on filtered map");
    map.block_unsigned(false);
    for(int i=0;i<300;++i)map.receive({M::bpsk63,1100},"QTH 1 "+std::to_string(i-150));
    map.publish();check(list.records.size()==256,"Map history not bounded");
    map.clear();map.publish();check(list.records.empty()&&map.empty()&&list.selected.empty(),"Clear left stale markers");
    map.receive({M::qpsk31,1010},std::string(130,'\n')+"QTH FN42","a","a.pub");
    map.receive({M::qpsk31,1010},"QTH FN42","b","b.pub");map.publish();
    check(list.records.size()==2,"A valid late line or distinct signer disappeared");
}
void streams() {
    Stations::Fields fields;
    Stations stations(fields);Keys keys(fields);Traffic traffic(keys,stations);
    auto& list=fields[static_cast<std::size_t>(F::legacy_map_list)];
    legacy::Snapshot tuned;tuned.events={{1,true,"QTH FN42\n",{}},{2,false,"QTH J",{}},{4,false,"O21\n",{}}};
    traffic.consume(tuned,{M::bpsk125,1111});
    stations.publish();check(list.records.empty(),"TX or discontinuous RX created a station");
    legacy::MonitorSnapshot stream;
    stream.segment=1;
    stream.detections={{{M::ft8,800},"CQ RU N9OY EN43"},{{M::morse,700},"DE K1ABC QTH FN"},{{M::morse,700},"42 "},
        {{M::olivia4_2000,1500},"QTH IO91\n"},{{M::bpsk31,1000},"QTH FM"}};
    stream.detections.front().standard_grid=true;
    stream.detections.push_back({{M::ft4,1100},"CQ W1XYZ FN44"}); // Free text with no encoded grid.
    traffic.consume(stream,{M::ft4,1500});
    stream.segment=2;stream.detections={{{M::bpsk31,1000},"19\n"}};
    traffic.consume(stream,{M::ft4,1500});
    stations.publish();check(list.records.size()==3,"Wideband carrier separation, gap, CW or FT reports failed");
    stream.detections={{{M::qpsk31,1210},"QTH "},{{M::olivia4_2000,1500},"QTH "}};
    traffic.consume(stream,{});
    traffic.reset_reports(F::legacy_map_psk);
    stream.detections={{{M::qpsk31,1210},"FN45\n"},{{M::olivia4_2000,1500},"IO99\n"}};
    traffic.consume(stream,{});stations.publish();
    check(list.records.size()==4&&list.records.front().cells.front().text.find("IO99")!=std::string::npos,
        "Source toggle retained a partial report or reset a different source");
    traffic.clear_map_spots({5,90000});
    ui::FieldState transcript,draft,status;
    stream.detections={{{M::ft4,1400},"CQ W1XYZ FN44"},{{M::olivia4_2000,1500},"QTH IO99\n"}};
    auto& ft=stream.detections.front();
    ft.standard_grid=true;ft.config.historical_search=true;
    for(const auto segment:{3u,4u,5u}) {
        stream.segment=segment;
        ft.sample_end=segment<5?120000:90000;
        traffic.consume(stream,{M::ft4,1500});stations.publish();
        check(list.records.empty(),"An earlier monitor delivery restored a cleared spot");
    }
    traffic.present(transcript,draft,status,false);
    check(transcript.text.find("CQ W1XYZ FN44")!=std::string::npos,"Map-only clear discarded delayed chat");
    ft.sample_end=90001;
    traffic.consume(stream,{M::ft4,1500});stations.publish();
    check(list.records.size()==1,"First post-clear FT observation could not restore the grid");
}
void satellite_ft_transcript() {
    using namespace std::chrono;
    using legacy::FtSlot;
    const auto midnight=system_clock::time_point{}+days(1);
    legacy::Detection report{{M::ft4,1500},"CQ W1XYZ FN44"};
    report.ft_start_utc=midnight-7500ms+FtSlot::offset(M::ft4)-200ms;
    check(ft_rx_label(report,true,midnight)=="RX 235952.5Z odd / reply even  ",
          "FT4 RX timing used the previous slot for a slightly early ramp");
    check(ft_rx_label(report,true,midnight+7500ms)=="RX 235952.5Z odd  "&&
          ft_rx_label(report,false,midnight)=="RX 235952.5Z odd  ",
          "A delayed or old-segment decode suggested a reply");
    report.ft_start_utc=midnight+FtSlot::offset(M::ft4);
    check(ft_rx_label(report,true,midnight+6s)=="RX 000000Z even / reply odd  ",
          "An FT4 caller changing parity retained its earlier suggestion");
    report.config.mode=M::ft8;
    report.ft_start_utc=midnight+FtSlot::offset(M::ft8)+1001ms;
    check(ft_rx_label(report,true,midnight+14s)=="RX slot unknown  ",
          "An ambiguous FT8 phase was rounded into a reply hint");
    report.ft_start_utc=midnight+FtSlot::offset(M::ft8);
    report.config.historical_search=true;
    report.ft_corrected=true;
    check(ft_rx_label(report,true,midnight+14s)=="RX 000000Z even  ",
          "Deep FT8 history suggested a live reply");

    Stations::Fields fields;
    Stations stations(fields);Keys keys(fields);Traffic traffic(keys,stations);
    ui::FieldState transcript,draft,status;
    legacy::MonitorSnapshot rx;
    rx.active=true;rx.segment=rx.capture_segment=2;
    rx.detections.push_back(report);
    report.ft_start_utc.reset();report.config.historical_search=report.ft_corrected=false;
    rx.detections.push_back(report);
    traffic.consume(rx,{M::ft4,1500},true,2,true,true);
    traffic.ft_played(M::ft4,FtSlot{midnight+7500ms+FtSlot::offset(M::ft4),{}});
    traffic.present(transcript,draft,status,false);
    check(transcript.text.find("RX 000000Z even  FT8 deep tracked 1500 Hz  CQ W1XYZ FN44")!=std::string::npos&&
          transcript.text.find("RX slot unknown  FT8 1500 Hz")!=std::string::npos&&
          transcript.text.find("Local FT4 playback · 00:00:07.5Z odd")!=std::string::npos&&draft.text.empty(),
          "Local/received satellite slot provenance was missing or corrupted by the text filter");
    draft.text="CQ AB3PI EM10";
    report.text="AB3PI N2YZH R+07";
    report.sample_end=100000;report.ft_start_utc=midnight+FtSlot::offset(M::ft8);
    rx.detections={report};
    FtReplies replies;
    replies.update(rx,M::ft8,"AB3PI",midnight+14s);
    traffic.consume(rx,{M::ft4,1500},true,2,true,true);
    traffic.present(transcript,draft,status,false);
    check(replies.entries().size()==1&&replies.entries().front().label.ends_with("report plus 7 dB")&&
          transcript.text.find("AB3PI N2YZH R_07")!=transcript.text.npos&&draft.text=="CQ AB3PI EM10",
          "An addressed FT8 report changed the draft or bypassed filtered presentation");
    auto sideband=report;sideband.if_offset_hz=3000;
    sideband.text="CQ W1XYZ FN44";sideband.standard_grid=true;
    replies.clear();rx.detections={sideband};
    replies.update(rx,M::ft8,"AB3PI",midnight+14s);
    check(replies.entries().empty(),"An off-dial IF FT report offered a reply tuned to its local audio pitch");
    Stations::Fields side_fields;
    Stations side_stations(side_fields);Keys side_keys(side_fields);Traffic side_traffic(side_keys,side_stations);
    ui::FieldState side_transcript,side_draft,side_status;
    side_traffic.consume(rx,{M::ft8,1500},true,2,true,true);
    side_traffic.present(side_transcript,side_draft,side_status,false);
    side_stations.publish();
    const auto& side_list=side_fields[static_cast<std::size_t>(F::legacy_map_list)];
    check(side_transcript.text.find("IF up 3000 Hz")!=std::string::npos&&
          side_transcript.text.find("reply")==std::string::npos&&side_list.records.size()==1&&
          side_traffic.annotations(false).empty(),
          "Off-dial FT lost its signed IF label or grid report, or created a main-channel hotspot");
    legacy::Detection browser{{M::morse,700},"CQ "};
    browser.if_offset_hz=-3000;
    rx.detections={browser};side_traffic.consume(rx,{M::ft8,1500},true,2,true,true);
    rx.detections.front().text="TEST";
    side_traffic.consume(rx,{M::ft8,1500},true,2,true,true);
    side_traffic.present(side_transcript,side_draft,side_status,false);
    check(side_traffic.annotations(false).empty()&&
          side_transcript.text.find("IF down 3000 Hz  CQ TEST")!=std::string::npos,
          "Off-dial Morse text lost its IF offset, continuity or channel isolation");
    // These have equal RF offset plus pitch but represent separate LSB
    // carriers. Neither should append its characters to the other's line.
    browser.config.carrier_hz=3400;browser.if_offset_hz=-6000;browser.text="HIGH";
    rx.detections={browser};
    browser.config.carrier_hz=400;browser.if_offset_hz=-3000;browser.text="LOW";
    rx.detections.push_back(browser);
    side_traffic.consume(rx,{M::ft8,1500},true,2,true,true);
    side_traffic.present(side_transcript,side_draft,side_status,false);
    check(side_transcript.text.find("3400 Hz / IF down 6000 Hz  HIGH")!=std::string::npos&&
          side_transcript.text.find("400 Hz / IF down 3000 Hz  LOW")!=std::string::npos,
          "Different LSB side-channel records merged at equal offset plus pitch");
    traffic.block_unsigned(true,transcript);
    check(transcript.text.find("RX ")==std::string::npos&&transcript.text.find("W1XYZ")==std::string::npos&&
          transcript.text.find("Local FT4 playback")!=std::string::npos,
          "FT timing labels bypassed unsigned-message controls or hid a local completion");
}

void ft8_time_cue() {
    using namespace std::chrono;
    using legacy::FtSlot;
    const auto epoch=system_clock::time_point{seconds(1798070400)};
    const auto hit=[&](unsigned slot,microseconds correction) {
        legacy::Detection d{{M::ft8,1500}, "ignored"};
        d.ft_start_utc=epoch+seconds(15*slot)+FtSlot::offset(M::ft8)-correction;
        return d;
    };
    Ft8Cue cue;
    legacy::MonitorSnapshot rx;
    rx.active=true;rx.segment=rx.capture_segment=1;
    auto poll=[&](unsigned slot) {
        rx.sample_end+=120000;
        return cue.update(rx,epoch+seconds(15*slot+13));
    };
    rx.detections={hit(0,120000us),hit(0,125000us)};
    check(!poll(0),"Duplicate FT8 callers established a time cue");
    rx.detections={hit(1,121000us)};
    check(!poll(1),"Two FT8 slots established a time cue");
    rx.detections={hit(2,119000us)};
    check(poll(2)==120000,"FT8 cue correction sign or median changed");
    check(!poll(2),"Repeated FT8 slot republished a time cue");
    rx.segment=rx.capture_segment=2;
    rx.detections.clear();
    check(!poll(2),"Retuning retained old FT8 timing evidence");
    rx.detections={hit(3,-240000us)};check(!poll(3),"New segment reused old evidence");
    auto historical=hit(4,-240000us);historical.config.historical_search=true;
    auto ft4=hit(4,-240000us);ft4.config.mode=M::ft4;
    rx.detections={historical,ft4,hit(4,1200000us)};
    check(!poll(4),"Historical, FT4 or ambiguous data supplied a cue");
    rx.detections={hit(4,-240000us)};check(!poll(4),"Two new slots supplied a cue");
    rx.detections={hit(5,-240000us)};
    check(poll(5)==-240000,"Negative FT8 correction was lost");
    rx.loss=true;rx.detections.clear();check(!poll(6),"Loss retained a time cue");
    rx.loss=false;rx.detections={hit(6,-240000us)};
    check(!poll(6),"Loss did not discard previous FT8 slots");
    rx.detections={hit(7,400000us)};check(!poll(7),"Two slots supplied a cue after loss");
    rx.detections={hit(8,-240000us)};check(!poll(8),"Inconsistent FT8 timings supplied a cue");
    rx.detections={hit(0,-240000us)};
    check(!poll(20),"Stale FT8 timing supplied a cue");
}
void ft_calibration_survey() {
    using namespace std::chrono;
    FtSurvey survey;
    // Place this deterministic fixture 14 seconds into an FT8 period so
    // three complete, valid slot starts fit inside the 45-second freshness
    // window, independent of the machine running the test.
    const auto wall=system_clock::time_point{seconds(1798070414)};
    const auto steady=OscillatorAccess::Time{}+seconds(1000);
    const auto wall_us=duration_cast<microseconds>(wall.time_since_epoch()).count();
    const auto pair=legacy::TimeCorrection{0,steady,wall_us};
    const auto make_frame=[&](std::uint32_t station,unsigned slot,double correction_ms,
                              double sample_ppm,int dial=14074000,bool satellite=false) {
        legacy::Detection d;
        d.config.mode=satellite?M::ft4:M::ft8;
        d.config.carrier_hz=station%2?700.:2800.; // Caller-selected audio is a nuisance.
        d.sample_end=satellite?40320:101120;
        const auto boundary=legacy::FtSlot::boundary_at(M::ft8,wall)-
            seconds((3-slot)*15);
        d.ft_start_utc=boundary+milliseconds(500)-milliseconds(static_cast<long long>(correction_ms));
        legacy::FtxCalibration fit;
        fit.station_id=station;fit.start_samples=0;fit.timing_error_samples=40;
        fit.sample_ppm=sample_ppm;fit.sample_error_ppm=.5;
        fit.carrier_hz=d.config.carrier_hz;fit.drift_hz_s=.01;
        d.ft_calibration=fit;
        const legacy::Frequency row{"FT8","test",static_cast<std::uint64_t>(dial),"USB",1500,
            satellite?std::optional{M::ft4}:std::optional{M::ft8},"",legacy::TimePreset::automatic,
            satellite?44909:0};
        const auto accepted=survey.observe(d,row,"radio-one",3.,steady,pair,
            satellite?std::optional<double>{2.}:std::nullopt);
        return std::tuple{accepted,d,row};
    };
    // Three independent senders agree across two boundaries. One sender
    // repeats an incompatible value without receiving extra votes.
    for(unsigned station:{101u,102u,103u,104u})
        for(unsigned slot=1;slot<=2;++slot)
            make_frame(station,slot,station==104?650.:100.,station==104?25.:1.5);
    const auto time=survey.time.result();
    const auto frequency=survey.frequency.result();
    check(time.count==3&&time.diverse&&std::abs(time.value-100.)<.01&&
          frequency.count==3&&std::abs(frequency.value-4.5)<.01,
          "FT consensus was not sender-balanced across distinct slots");
    ui::FieldState time_rows,frequency_rows;
    survey.time.publish(time_rows);survey.frequency.publish(frequency_rows);
    check(time_rows.records.size()==4&&frequency_rows.records.size()==4&&
          time_rows.records.front().cells.front().text.find("[x] ")==0&&
          time_rows.records.back().cells.front().text.find("[ ] ")==0,
          "FT normative cluster or excluded outlier was not shown in the review lists");
    std::array<legacy::TimeCorrection,16> selected{};
    const auto corrections=survey.time.selection(selected);
    check(corrections.size()==3&&std::abs(corrections.front().delta_us-100000)<1&&
          survey.frequency.selection(selected).empty(),
          "FT slot timing did not preserve its signed fractional correction");
    // An arbitrary FT audio placement changes the nuisance carrier only.
    const auto before=frequency.value;
    for(unsigned station=101;station<=103;++station)
        make_frame(station,3,100.,1.5,static_cast<int>(14074000+station*100));
    check(std::abs(survey.frequency.result().value-before)<1e-8,
          "Caller-selected audio offsets biased sample-clock calibration");

    // Explicit choices survive the next consensus update.
    const auto outlier_id=frequency_rows.records.back().id;
    check(survey.frequency.toggle(outlier_id),"Could not select an FT frequency row");
    auto later=make_frame(105,1,101.,1.8);
    check(std::get<0>(later),"A later independent FT station was discarded");
    survey.frequency.publish(frequency_rows);
    const auto outlier=std::ranges::find(frequency_rows.records,outlier_id,&ui::Record::id);
    check(outlier!=frequency_rows.records.end()&&outlier->cells.front().text.find("[x] ")==0,
          "Manual FT calibration choice was lost when consensus was recomputed");

    // The receiver has already undone its applied scale before this fit.
    // Restore it exactly once and remove the downlink Doppler time stretch.
    // A satellite needs its own prediction-qualified FT4 entry and a
    // measured range-rate correction. Arbitrary uplink audio is not a vote.
    FtSurvey satellite_survey;
    legacy::Detection sat;
    sat.config.mode=M::ft4;sat.config.carrier_hz=2600;sat.sample_end=40320;
    const auto sat_boundary=legacy::FtSlot::boundary_at(M::ft4,wall-seconds(15));
    sat.ft_start_utc=sat_boundary+milliseconds(452)-milliseconds(120);
    sat.ft_calibration=legacy::FtxCalibration{301,0,40,-4.,.5,2600.,.01};
    const legacy::Frequency sat_row{"FT4","RS-44",435612000,"USB",1500,M::ft4,"",
        legacy::TimePreset::automatic,44909};
    auto choose_single=[&] {
        ui::FieldState list;satellite_survey.frequency.publish(list);
        return list.records.size()==1&&!satellite_survey.frequency.result().count&&
            satellite_survey.frequency.toggle(list.records.front().id);
    };
    check(satellite_survey.observe(sat,sat_row,"radio-one",3.,steady,pair,2.)&&choose_single()&&
          std::abs(satellite_survey.frequency.result().value-(-4.+3.-2./299792.458*1e6))<.01,
          "Applied sample scale or satellite downlink Doppler stretch was mishandled");
    auto other=sat;other.ft_calibration->station_id=302;
    other.config.carrier_hz=3100;other.ft_calibration->carrier_hz=3100;
    check(satellite_survey.observe(other,sat_row,"radio-two",3.,steady,pair,2.)&&
          satellite_survey.frequency.count()==1&&choose_single()&&
          std::abs(satellite_survey.frequency.result().value-(-4.+3.-2./299792.458*1e6))<.01,
          "Changing radio identities retained stale FT calibration");
    ui::FieldState changed_radio;
    satellite_survey.frequency.publish(changed_radio);
    check(changed_radio.records.size()==1&&
          changed_radio.records.front().cells.front().text.find("#302")!=std::string::npos,
          "Old radio's FT calibration survived a source change");
    check(!satellite_survey.observe(sat,sat_row,"radio-two",3.,steady,pair)&&
          !satellite_survey.observe(sat,sat_row,"radio-one",3.,steady,pair,10.),
          "Satellite FT4 without an admissible range-rate reference was accepted");
    auto historical=sat;historical.config.historical_search=true;
    check(!satellite_survey.observe(historical,sat_row,"radio-one",3.,steady,pair,2.),
          "Historical FT search supplied live calibration");
    auto anonymous=sat;anonymous.ft_calibration->station_id=0;
    check(!satellite_survey.observe(anonymous,sat_row,"radio-one",3.,steady,pair,2.),
          "Anonymous content supplied a station calibration vote");
    auto rejected=sat;rejected.observation=true;
    check(!satellite_survey.observe(rejected,sat_row,"radio-one",3.,steady,pair,2.),
          "A generic observation supplied FT calibration");
    check(satellite_survey.expire(steady+minutes(16),pair)&&
          satellite_survey.frequency.count()==0&&satellite_survey.time.count()==0,
          "Stale FT frequency or timing evidence remained selected");
    // Terrestrial FT4 contributes timing and baseband measurements with its
    // own 7.5 s slot epoch and 5.04 s waveform age. It has no relay Doppler
    // requirement, while satellite FT4 above still requires one.
    FtSurvey terrestrial_ft4;
    legacy::Detection terrestrial;
    terrestrial.config.mode=M::ft4;terrestrial.config.carrier_hz=2200;
    terrestrial.sample_end=40320;
    const auto ft4_boundary=legacy::FtSlot::boundary_at(M::ft4,wall);
    terrestrial.ft_start_utc=ft4_boundary+legacy::FtSlot::offset(M::ft4)+100ms;
    terrestrial.ft_calibration=legacy::FtxCalibration{711,0,40,2.,.5,2200.,.01};
    const legacy::Frequency terrestrial_row{"FT4","terrestrial test",14080000,"USB",1500,M::ft4,""};
    check(terrestrial_ft4.observe(terrestrial,terrestrial_row,"radio-one",0.,steady,pair)&&
          terrestrial_ft4.time.count()==1,
          "Terrestrial FT4 did not contribute a 7.5 s slot timing observation");
    ui::FieldState terrestrial_rows;
    terrestrial_ft4.time.publish(terrestrial_rows);
    check(terrestrial_rows.records.size()==1&&
          terrestrial_rows.records.front().cells.front().text.find("FT4")!=std::string::npos,
          "Terrestrial FT4 timing was mislabeled in the review list");
    survey.clear();
    for(unsigned i=0;i<5;++i)make_frame(401+i,1,i==0?-180.:i==4?180.:0.,i==0?-12.:i==4?12.:0.);
    check(!survey.time.result().count&&!survey.frequency.result().count,
          "A single crowded FT slot qualified for automatic selection");
    make_frame(402,2,0.,0.);
    check(survey.time.result().count==3&&survey.frequency.result().count==3,
          "A strict majority common to two tied FT windows was discarded");
    survey.clear();
    for(unsigned i=0;i<6;++i)make_frame(501+i,1+i%2,i<3?-300.:300.,i<3?-18.:18.);
    check(!survey.time.result().count&&!survey.frequency.result().count,
          "Disjoint FT populations were trusted as one consensus");
    survey.clear();
    for(unsigned i=0;i<48;++i)make_frame(601+i,1+i/24,10.,1.);
    check(survey.time.result().count==16&&survey.time.result().diverse,
          "A crowded FT slot evicted all previous-slot evidence");
    survey.clear();
    check(survey.time.count()==0&&survey.frequency.count()==0,
          "Clear left accumulated FT calibration evidence");
}
// Explicit offline test only. The GUI has no way to feed a file into
// the live calibration path. Times from calculations/hf-ft8-replay.csv.
void ft_capture_review(const std::filesystem::path& root) {
    using namespace std::chrono;
    if constexpr(std::endian::native!=std::endian::little)return;
    struct Input {const char* file;unsigned dial;microseconds utc;bool active;};
    const Input captures[]{
        {"3573000",3573000,8h+46min+43s+71365us,true},
        {"7074000",7074000,8h+45min+53s+759638us,true},
        {"3573000-holdout",3573000,9h+7min+5s+604273us,true},
        {"7074000-holdout",7074000,9h+6min+15s+659039us,true},
        {"10131000",10131000,8h+58min+7s+72787us,false},
        {"432174000",432174000,8h+50min+52s+860560us,false}
    };
    unsigned agreements=0;
    for(const auto& input:captures) {
        std::ifstream file(root/"hf-ft8-20261222"/(std::string(input.file)+".f32"),std::ios::binary|std::ios::ate);
        const auto bytes=file.tellg();
        check(bytes==(input.active?48:32)*8000*4,"Retained FT test input missing or truncated");
        std::vector<float> pcm(bytes/4);
        check(bool(file.seekg(0).read(reinterpret_cast<char*>(pcm.data()),bytes)),"FT recording read failed");
        unsigned hints=0;
        const auto looks=pcm.size()/4096;
        for(std::size_t i=0;i<looks;++i)
            hints+=ft_activity(std::span(pcm).subspan(i*4096,4096));
        std::cout<<input.file<<" short activity hints "<<hints<<"/"<<looks<<"\n";
        // The two non-decoding recordings include colored background
        // noise and a persistent interfering line. The screen need only
        // guide scheduling, and must not monopolize the radio on either.
        check(input.active?hints*2>looks:hints*10<looks,"Activity scheduling lost discrimination in IC-7100 replay");
        const auto origin=sys_days{year{2026}/12/22}+input.utc;
        const legacy::Frequency row{"FT8","fixture",input.dial,"USB",1500,M::ft8,""};
        FtSurvey review;
        unsigned decodes=0,identified=0,fine=0,scale=0;
        unsigned located=0,matched=0,disputed=0;
        auto now=origin;
        legacy::FtxBrowser browser(false,[&](legacy::Config c,std::string_view,std::int64_t first,
                                              bool,std::optional<legacy::FtxCalibration> fit) {
            if(c.mode!=M::ft8||c.historical_search)return;
            ++decodes;
            if(!fit||first<0)return;
            ++identified;
            if(fit->timing_error_samples<1280)++fine;
            legacy::Detection d;
            d.config=c;d.sample_end=first+legacy::ftx_waveform_samples(c.mode);
            d.ft_calibration=fit;d.ft_start_utc=origin+125us*first;
            const auto steady=OscillatorAccess::Time{}+1h+(now-origin);
            const auto stamp=duration_cast<microseconds>(now.time_since_epoch()).count();
            if(fit->grid4) {
                ++located;
                const auto a=ft_agreement(fit->station_id,fit->grid4,stamp/1000,fit->catalog_ineligible);
                matched+=a==FtAgreement::match;disputed+=a==FtAgreement::conflict;
            }
            review.observe(d,row,"fixture",0,steady,{0,steady,stamp});
            if(fit->sample_error_ppm>0&&fit->sample_error_ppm<=20&&std::abs(fit->sample_ppm)<=50)++scale;
        },true,false);
        for(std::size_t i=0;i<pcm.size();i+=400) {
            now+=50ms;
            browser.push(std::span(pcm).subspan(i,400));
        }
        const auto time=review.time.result(),frequency=review.frequency.result();
        std::cout<<input.file<<" decodes "<<decodes<<" identified "<<identified<<" fine "<<fine
                 <<" scale "<<scale<<" grids "<<located<<" matched "<<matched<<" disputed "<<disputed
                 <<" selected "<<time.count<<" ("<<time.value<<" ms, allowance "<<time.error
                 <<(time.catalog_supported?" ms, catalog":" ms, ordinary")<<") / "
                 <<frequency.count<<" ("<<frequency.value<<" ppm)\n";
        if(input.active) {
            check(identified>=3&&review.time.count()>=2,"Real FT8 slot evidence disappeared");
            if(time.usable_phase()&&std::abs(time.value)<400)++agreements;
        } else check(!review.time.count()&&!review.frequency.count(),"Background-only capture created a calibration");
    }
    check(agreements==4,"Missing bounded multi-sender phase on an active IC-7100 recording");

    // These isolated FT4 downlinks already include Doppler correction.
    // Check live-branch timing extraction only. They cannot stand in for
    // a current orbit, independent radio calibration or a live UTC input.
    unsigned slots=0,frames=0;
    for(const auto name:{"261222_135907.wav","261222_140037.wav","261222_140522.wav",
                         "highland/261222_135952.wav","highland/261222_140000.wav","highland/261222_140007.wav"}) {
        std::ifstream stream(root/"rs44-20261222-am"/name,std::ios::binary);
        const auto wav=modem::read_wav(stream,1024*1024);
        check(wav.sample_rate==12000&&wav.samples.size()==90000,"Expected one recorded FT4 slot");
        audio::Resampler resampler(wav.sample_rate,8000);
        const auto before=frames;
        legacy::FtxBrowser browser(false,[&](legacy::Config c,std::string_view,std::int64_t,
                                            bool,std::optional<legacy::FtxCalibration> fit) {
            if(c.mode!=M::ft4||!fit||!fit->station_id||c.historical_search)return;
            if(std::abs(fit->start_samples/8000.-.452)<.1)++frames;
        },true,false);
        std::array<float,4096> output;
        std::span<const float> in(wav.samples);
        while(!resampler.finished()) {
            const auto n=resampler.process(in,output,true);
            check(n.consumed||n.produced||resampler.finished(),"FT4 test resampler stalled");
            browser.push(std::span(output).first(n.produced));
            in=in.subspan(n.consumed);
        }
        browser.push(std::vector<float>(32000));
        slots+=frames>before;
    }
    std::cout<<"RS-44 FT4 slots "<<slots<<" timing frames "<<frames<<'\n';
    check(slots==6&&frames>=12,"Lost recorded FT4 slot timing on the live search branch");
}
void satellite_reply_choices() {
    using namespace std::chrono;
    using legacy::FtSlot;
    const auto midnight=system_clock::time_point{}+days(1);
    legacy::MonitorSnapshot rx;
    rx.active=true;rx.segment=rx.capture_segment=12;
    legacy::Detection report{{M::ft4,947.917},"AB3PI N2YZH +07"};
    report.sample_end=50000;
    report.ft_start_utc=midnight+FtSlot::offset(M::ft4);
    rx.detections={report};
    FtReplies replies;
    replies.update(rx,M::ft4,"AB3PI",midnight+6s);
    check(replies.entries().size()==1,"Fresh addressed FT4 report offered no reply gesture");
    const auto original=replies.entries().front();
    check(original.parity==legacy::FtParity::odd&&original.config.carrier_hz==947.917&&
          original.label.find("AB3PI N2YZH _07")!=original.label.npos&&
          original.label.ends_with("report plus 7 dB")&&original.label.find('+')==original.label.npos&&
          original.label.find("000000Z even")!=original.label.npos,
          "Reply gesture lost measured tone, opposite parity or filtered caller text");
    check(replies.select(original.id,midnight+6s).has_value()&&
          !replies.select(original.id,midnight+15s)&&!replies.select(original.id,midnight+6s,"N2YZH"),
          "Reply selection retained an expired slot or a newly configured local identity");
    report.ft_corrected=true;report.config.carrier_hz=951;
    rx.detections={report};replies.update(rx,M::ft4,"AB3PI",midnight+7s);
    check(replies.entries().size()==1&&replies.entries().front().id==original.id&&
          replies.select(original.id,midnight+7s)->config.carrier_hz==951,
          "Corrected receive coordinate did not replace the same raw reception");
    rx.detections.front().ft_corrected=false;rx.detections.front().config.carrier_hz=943;
    replies.update(rx,M::ft4,"AB3PI",midnight+8s);
    check(replies.entries().front().config.carrier_hz==951,"Raw duplicate replaced corrected tuning");
    replies.update(rx,M::ft4,"n2yzh",midnight+8s);
    check(replies.entries().empty(),"Local sender callsign retained a self reply");

    const auto reject=[&](legacy::Detection d,const char* reason){
        replies.clear();rx.detections={std::move(d)};
        replies.update(rx,M::ft4,"AB3PI",midnight+7s);
        check(replies.entries().empty(),reason);
    };
    auto invalid=report;invalid.config.historical_search=true;
    reject(invalid,"Intensive history created a live reply");
    invalid=report;invalid.config.mode=M::ft8;reject(invalid,"Wrong FT mode created a reply");
    invalid=report;invalid.sample_end=0;reject(invalid,"Undated capture created a reply");
    invalid=report;invalid.ft_start_utc.reset();reject(invalid,"Missing UTC created a reply");
    invalid=report;invalid.ft_start_utc=*report.ft_start_utc+1001ms;
    reject(invalid,"Ambiguous UTC phase created a reply");
    invalid=report;invalid.text="CQ AB3PI EM10";reject(invalid,"Local CQ created a self reply");
    invalid=report;invalid.text="THANKS FOR QSO";reject(invalid,"Free text created a reply gesture");
    invalid=report;invalid.text="[unsupported format]";reject(invalid,"Unsupported message created a reply");
    invalid=report;invalid.text="AB3PI N2YZH HELLO";reject(invalid,"Unrecognized message suffix created a reply");
    invalid=report;invalid.text="CQ * N2YZH FN22";reject(invalid,"Unrecognized CQ modifier created a reply");
    for(auto text:{"AB3PI N2YZH _07","AB3PI N2YZH +51","AB3PI N2YZH R+07X",
                   "AB3PI N2YZH R -10","AB3PI AB3PI R-04","AB3PI N2YZH +07\n"})
        {invalid=report;invalid.text=text;reject(invalid,"Invalid or self report created a reply");}
    invalid=report;invalid.config.carrier_hz=std::numeric_limits<double>::quiet_NaN();
    reject(invalid,"Nonfinite audio carrier created a reply");
    invalid=report;invalid.if_offset_hz=-3000;
    reject(invalid,"Negative off-dial IF offset created a reply");

    rx.detections={report};replies.update(rx,M::ft4,"AB3PI",midnight+7s);
    rx.detections.clear();rx.loss=true;replies.update(rx,M::ft4,"AB3PI",midnight+7s);
    check(replies.entries().empty(),"Capture loss retained a reply from earlier audio");
    rx.loss=false;rx.detections={report};replies.update(rx,M::ft4,"AB3PI",midnight+7s);
    rx.capture_segment=13;replies.update(rx,M::ft4,"AB3PI",midnight+7s);
    check(replies.entries().empty(),"Changed capture inherited an old queued reply");
    rx.segment=13;rx.detections={report};replies.update(rx,M::ft4,"AB3PI",midnight+7s);
    replies.update(rx,std::nullopt,"AB3PI",midnight+7s);
    check(replies.entries().empty(),"Leaving the FT satellite operation retained a reply");

    report.config.mode=M::ft8;report.ft_start_utc=midnight+15s+FtSlot::offset(M::ft8);
    rx.detections={report};replies.update(rx,M::ft8,"AB3PI",midnight+29s);
    check(replies.entries().size()==1&&replies.entries().front().parity==legacy::FtParity::even,
          "Odd FT8 reception chose the wrong reply period");
    replies.update(rx,M::ft8,"AB3PI",midnight+45s);
    check(replies.entries().empty(),"Stale FT8 offered a reply");
    report.config.mode=M::ft4;report.ft_start_utc=midnight+FtSlot::offset(M::ft4);
    rx.detections.clear();
    for(int i=0;i<20;++i) {
        report.config.carrier_hz=300+i*50;
        rx.detections.push_back(report);
    }
    replies.update(rx,M::ft4,"AB3PI",midnight+6s);
    check(replies.entries().size()==16,"Simultaneous callers exceeded the bounded reply list");
    replies.clear();
    report.text="CQ DX W1XYZ FN42";rx.detections={report};
    replies.update(rx,M::ft4,"AB3PI",midnight+6s);
    check(replies.entries().size()==1,"Directed CQ lost its sender");
    report.text="CQ N2YZH";rx.detections={report};
    replies.update(rx,M::ft4,"AB3PI",midnight+6s);
    check(replies.entries().size()==2,"CQ without a locator lost its sender");
    replies.update(rx,M::ft4,"AB3PI",midnight-1s);
    check(replies.entries().empty(),"A clock moving before a receive slot retained its reply");

    // The new slot is crowded, with an unrelated near match and a later
    // corrected copy of our earlier reply. All are still within two periods.
    for(auto mode:{M::ft4,M::ft8}) {
        replies.clear();
        const auto period=FtSlot::period(mode);
        const auto now=midnight+2*period-1s;
        legacy::Detection addressed{{mode,920},"AB3PI N2YZH R-09"};
        addressed.sample_end=130000;addressed.ft_start_utc=midnight+FtSlot::offset(mode);
        rx.detections={addressed};
        replies.update(rx,mode,"ab3pi",now);
        check(replies.entries().size()==1,"Missing addressed message before crowded slot");
        const auto id=replies.entries().front().id;
        rx.detections.clear();
        auto cq=addressed;
        cq.ft_start_utc=*addressed.ft_start_utc+period;
        for(int i=0;i<20;++i) {
            cq.text=std::string("CQ W1X")+char('A'+i)+" FN42";
            cq.config.carrier_hz=400+50*i;
            rx.detections.push_back(cq);
        }
        cq.text="AB3PIA NF3R +22";rx.detections.push_back(cq);
        addressed.ft_corrected=true;addressed.config.carrier_hz=925;
        rx.detections.push_back(addressed);
        replies.update(rx,mode,"ab3pi",now);
        const auto& menu=replies.entries();
        check(menu.size()==16&&menu.front().id==id&&menu.front().config.carrier_hz==925&&
              menu.front().label.ends_with("report minus 9 dB")&&menu[1].text=="AB3PIA NF3R +22"&&
              menu[2].text=="CQ W1XT FN42"&&menu.back().text=="CQ W1XG FN42",
              "A crowded slot lost the addressed reply, corrected tone or latest callers");
        rx.detections.clear();
        replies.update(rx,mode,"AB3PIA",now);
        check(menu.front().text=="AB3PIA NF3R +22"&&menu.back().id==id,
              "Changing callsign did not reprioritize existing choices");
        replies.update(rx,mode,"AB3PI",now);
        check(menu.front().id==id,"A near match took priority over the exact recipient");
        replies.update(rx,mode,"AB3PI",midnight+2*period);
        check(menu.size()==15&&!replies.select(id,now),"An addressed reply bypassed expiry");
    }
}
void mfsk_sources() {
    Stations::Fields fields;
    Stations map(fields);
    auto& list=fields[static_cast<std::size_t>(F::legacy_map_list)];
    check(fields[static_cast<std::size_t>(F::legacy_map_contestia)].checked,
        "Contestia map source should be enabled by default");
    map.receive({M::olivia8_250,1000},"QTH FN42");
    map.receive({M::contestia8_250,1200},"QTH IO91");
    map.publish();check(list.records.size()==2,"New MFSK modes did not reach the map");
    check(map.toggle(F::legacy_map_contestia,false),"Contestia toggle unavailable");
    map.receive({M::contestia64_2000,1700},"QTH EM12");
    map.publish();check(list.records.size()==1,"Contestia toggle also hid Olivia");
    map.toggle(F::legacy_map_contestia,true);map.publish();
    check(list.records.size()==2,"Disabled Contestia source collected reports or lost history");
    map.toggle(F::legacy_map_olivia,false);map.publish();
    check(list.records.size()==1&&list.records.front().cells.front().text.find("Contestia")!=std::string::npos,
        "Olivia toggle also hid Contestia");
}
void digital_frequencies() {
    Stations::Fields fields;
    RadioPanel radio(fields);
    const auto field=[&](F id)->const ui::FieldState& {return fields[static_cast<std::size_t>(id)];};
    struct Case {const char* group;const char* label;const char* dial;const char* rf;
                 std::optional<M> profile;};
    for(const auto& c:std::array{
        Case{"WSPR","WSPR 20 m","14095600","14.097100 MHz",std::nullopt},
        Case{"FT8","FT8 20 m","14074000","14.075500 MHz",M::ft8},
        Case{"FT8","FT8 20 m DXpedition","14090000","14.091500 MHz",M::ft8},
        Case{"FT4","FT4 40 m","7047500","7.049000 MHz",M::ft4}}) {
        check(radio.select(F::legacy_frequency_group,c.group),"Missing digital frequency group");
        const auto& rows=field(F::legacy_frequencies).records;
        const auto row=std::ranges::find_if(rows,[&](const auto& r) {
            return !r.cells.empty()&&r.cells.front().text==c.label;
        });
        check(row!=rows.end(),"Missing digital frequency row");
        check(radio.select(F::legacy_frequencies,row->id),"Could not select digital frequency");
        check(radio.station()&&radio.station()->profile==c.profile&&radio.station()->audio_hz==1500&&
              field(F::legacy_dial).text==c.dial&&field(F::legacy_sideband).selected=="USB"&&
              radio.frequency(1500).find(c.rf)!=std::string::npos,
              "Digital frequency dial, sideband, offset or profile mismatch");
    }
    radio.edit("12345000");
    radio.describe(1500);
    check(field(F::legacy_dial).text=="12345000"&&
          field(F::legacy_shift_oscillator).selected=="custom"&&
          radio.frequency(1500).find("12.346500 MHz")!=std::string::npos,
          "Legacy did not retain the custom dial and USB audio offset");
}
void scan_selection() {
    using C=ui::Command;
    Stations::Fields fields;
    RadioPanel radio(fields);
    const auto& catalog=legacy::frequencies();
    const auto field=[&](F id)->const ui::FieldState& {return fields[static_cast<std::size_t>(id)];};
    check(radio.select(F::legacy_frequency_group,"FT4 satellite"),"Satellite FT4 filter missing");
    const auto& choices=field(F::legacy_frequencies).records;
    check(!choices.empty(),"Satellite FT4 filter empty");
    const auto first=choices.front().id;
    const auto second=choices.size()>1?choices[1].id:std::string{};
    check(radio.select(F::legacy_frequencies,first),"Could not select satellite preset");
    const auto* station=radio.station();
    const auto dial=field(F::legacy_dial).text;
    check(radio.scan_action(C::legacy_scan_add)&&radio.scan_entries().size()==1,
          "Could not add selected satellite to scan");
    const auto scannable=std::ranges::count_if(choices,[](const auto& r){return r.cells.back().text!="Setup required";});
    check(scannable+1==static_cast<int>(choices.size()),"Expected QO-100 to require explicit setup");
    check(radio.scan_action(C::legacy_scan_group)&&radio.scan_entries().size()==std::size_t(scannable),
          "Satellite group duplicated a selected entry");
    check(!radio.scan_action(C::legacy_scan_group),"Repeated group addition changed the scan");
    for(const auto index:radio.scan_entries())
        check(catalog[index].satellite_norad>0&&catalog[index].profile==M::ft4,
              "Satellite group included a terrestrial or wrong-mode entry");
    if(!second.empty()) {
        check(radio.select(F::legacy_scan_list,second),"Could not select a queued row");
        const auto active=radio.scan_entries().front();
        radio.scan_highlight(active);
        const auto& preset=field(F::legacy_frequencies).records.front();
        check(preset.id==first&&preset.cells.back().text=="Listening",
              "Active scan was not shown in the preset list");
        for(const auto& cell:preset.cells) {
            const auto rect=ui::record_cell_rect(cell,590);
            check(rect.x>=0&&rect.x+rect.w<=590&&rect.y+rect.h<=28,
                  "Preset cell exceeds the narrow pane");
        }
        const auto& scan=field(F::legacy_scan_list).records.front();
        for(const auto& cell:scan.cells) {
            const auto rect=ui::record_cell_rect(cell,250);
            check(rect.x>=0&&rect.x+rect.w<=250&&rect.y+rect.h<=40,
                  "Scan cell exceeds the narrow pane");
        }
        check(scan.cells.back().y==20&&scan.cells.back().x>=170,
              "Scan indicator overlaps the preset name or dial");
        check(field(F::legacy_scan_list).selected==second&&
              field(F::legacy_scan_list).records.front().cells.back().text=="Listening",
              "Active scan changed the selected removal row");
        radio.scan_highlight(std::numeric_limits<std::size_t>::max());
        check(field(F::legacy_scan_list).selected==second&&
              field(F::legacy_scan_list).records.front().cells.back().text=="Queued",
              "Stopping scan retained an active row or lost selection");
        check(radio.scan_action(C::legacy_scan_remove)&&radio.scan_entries().size()+1==std::size_t(scannable),
              "Removing a queued row failed");
    }
    check(radio.station()==station&&field(F::legacy_dial).text==dial,
          "Editing the scan changed the tuned station");
    check(radio.select(F::legacy_frequency_group,"FT8 satellite")&&radio.scan_action(C::legacy_scan_group),
          "Could not add FT8 satellites");
    check(radio.select(F::legacy_frequency_group,"WSPR")&&radio.scan_action(C::legacy_scan_group),
          "Could not add WSPR receive references");
    check(radio.select(F::legacy_frequency_group,"Time")&&!radio.scan_action(C::legacy_scan_group),
          "Time references joined a modem scan");
    check(!radio.select(F::legacy_scan_list,"999999")&&radio.scan_action(C::legacy_scan_clear)&&
          radio.scan_entries().empty()&&field(F::legacy_scan_list).records.empty(),
          "Clear or invalid scan selection failed");
    check(radio.select(F::legacy_frequency_group,"All")&&radio.scan_action(C::legacy_scan_group),
          "Could not add all supported presets");
    bool ft4=false,ft8=false,wspr=false,psk=false,olivia=false,contestia=false;
    for(const auto index:radio.scan_entries()) {
        const auto& entry=catalog[index];
        check(entry.satellite_norad!=43700,"Converter reference entered the direct-radio scan");
        if(entry.profile==M::ft4) {ft4=true;check(RadioPanel::scan_dwell(entry)>=15,"Short FT4 dwell");}
        else if(entry.profile==M::ft8) {ft8=true;check(RadioPanel::scan_dwell(entry)>=30,"Short FT8 dwell");}
        else if(entry.group=="WSPR") {wspr=true;check(RadioPanel::scan_dwell(entry)>=240,"Short WSPR dwell");}
        else if(entry.group=="PSK31")psk=true;
        else if(entry.group=="Olivia")olivia=true;
        else if(entry.group=="Contestia")contestia=true;
        else check(false,"Unexpected scan group");
    }
    check(ft4&&ft8&&wspr&&psk&&olivia&&contestia,"Scan all omitted a requested mode");
}
}
int main(int argc,char** argv) {
    try {
        if(argc==3&&std::string_view(argv[1])=="--ft-captures"){ft_capture_review(argv[2]);return 0;}
        check(argc==1,"Expected --ft-captures directory");
        reports();reports_over_satellites();streams();satellite_ft_transcript();ft8_time_cue();ft_calibration_survey();satellite_reply_choices();mfsk_sources();digital_frequencies();scan_selection();std::cout<<"Legacy station map and live reports passed\n";}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
