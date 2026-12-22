#include "../src/gui/legacy/stations.hpp"
#include "../src/gui/legacy/traffic.hpp"
#include "../src/gui/legacy/ft_slots.hpp"
#include "../src/gui/legacy/radio.hpp"
#include "../src/gui/control_layout.hpp"
#include <algorithm>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace datapump;
using namespace datapump::gui;
using namespace datapump::gui::legacy_ui;
namespace {
using F=ui::Field;
using M=legacy::Mode;
void check(bool value,const char* reason) {if(!value)throw std::runtime_error(reason);}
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
    traffic.block_unsigned(true,transcript);
    check(transcript.text.find("RX ")==std::string::npos&&transcript.text.find("W1XYZ")==std::string::npos&&
          transcript.text.find("Local FT4 playback")!=std::string::npos,
          "FT timing labels bypassed unsigned-message controls or hid a local completion");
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
    const auto scannable=std::ranges::count_if(choices,[](const auto& r){return r.cells.back().text!="Reference";});
    check(scannable+1==static_cast<int>(choices.size()),"Expected QO-100 as a reference in the satellite group");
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
int main() {
    try {reports();streams();satellite_ft_transcript();mfsk_sources();digital_frequencies();scan_selection();std::cout<<"Legacy station map and live reports passed\n";}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
