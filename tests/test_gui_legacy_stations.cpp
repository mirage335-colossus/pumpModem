#include "../src/gui/legacy/stations.hpp"
#include "../src/gui/legacy/traffic.hpp"
#include "../src/gui/legacy/ft_slots.hpp"
#include "../src/gui/legacy/ft_reply.hpp"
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
int main() {
    try {reports();streams();satellite_ft_transcript();ft8_time_cue();satellite_reply_choices();mfsk_sources();digital_frequencies();scan_selection();std::cout<<"Legacy station map and live reports passed\n";}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
