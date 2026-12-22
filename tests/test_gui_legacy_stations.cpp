#include "../src/gui/legacy/stations.hpp"
#include "../src/gui/legacy/traffic.hpp"
#include "../src/gui/legacy/radio.hpp"
#include <algorithm>
#include <iostream>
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
}
int main() {
    try {reports();streams();mfsk_sources();digital_frequencies();std::cout<<"Legacy station map and live reports passed\n";}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
