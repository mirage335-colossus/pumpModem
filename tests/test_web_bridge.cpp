#include "web_bridge.hpp"
#include "web_pixels.hpp"
#include "plot_render.hpp"
#include "document_presentation.hpp"
#include <array>
#include <iostream>
#include <map>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>

using namespace datapump::gui;
namespace {
void check(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
std::uint64_t id(const std::string& json,const std::string& label) {
    const auto label_at=json.find("\"label\":\""+label+'"');
    check(label_at!=std::string::npos,"Missing generic declaration label");
    const auto begin=json.rfind("{\"id\":\"",label_at);
    check(begin!=std::string::npos,"Missing opaque declaration ID");
    return std::stoull(json.substr(begin+7));
}
web::Event event(const web::Bridge& bridge,web::EventKind kind,std::uint64_t target,std::uint64_t sequence) {
    web::Event value;value.generation=bridge.generation();value.sequence=sequence;value.kind=kind;value.target=target;return value;
}
void disabled_editor_presentation() {
    Application app({});app.select(ui::Field::fast_mode,"matrix");web::Bridge bridge(app);
    auto& state=const_cast<ui::FieldState&>(app.field(ui::Field::matrix_link_carrier));const auto saved=state;
    state.text="1500 Hz";state.display_text="choice label";state.disabled_text="201.5 kHz \"hop\"";state.enabled=false;
    auto snapshot=bridge.snapshot(1200,1048);const auto carrier=id(snapshot,"Carrier frequency");
    const auto object=[&](const std::string& json) {
        const auto begin=json.find("{\"id\":\""+std::to_string(carrier)+"\",\"kind\":\"text\",\"label\":\"Carrier frequency\"",json.find("\"controls\":["));
        check(begin!=std::string::npos,"Carrier target disappeared");
        const auto end=json.find(",\"options\":",begin);
        check(end!=std::string::npos,"Carrier target lost its options delimiter");
        return json.substr(begin,end-begin);
    };
    const auto fields=object(snapshot);
    check(fields.find("\"enabled\":false")!=std::string::npos&&
          fields.find("\"text\":\"1500 Hz\",\"displayText\":\"choice label\",\"disabledText\":\"201.5 kHz \\\"hop\\\"\"")!=std::string::npos,
        "Web serialization confused configured text, labels and escaped disabled presentation");
    const auto revision=app.revision();auto edit=event(bridge,web::EventKind::edit,carrier,1);edit.value="unwanted edit";
    check(!bridge.accept(edit).accepted&&state.text=="1500 Hz"&&app.revision()==revision,
        "Disabled web editor accepted an edit or changed configured text");
    const auto generation=bridge.generation();state.disabled_text="301.5 kHz";snapshot=bridge.snapshot(1200,1048);
    check(bridge.generation()==generation&&object(snapshot).find("\"disabledText\":\"301.5 kHz\"")!=std::string::npos,
        "A new disabled presentation was lost or unnecessarily withdrew web identity");
    state.enabled=true;snapshot=bridge.snapshot(1200,1048);
    check(object(snapshot).find("\"enabled\":true")!=std::string::npos&&state.text=="1500 Hz",
        "Restoring web editor availability changed configured text");
    state.enabled=false;state.disabled_text.clear();snapshot=bridge.snapshot(1200,1048);
    check(object(snapshot).find("\"disabledText\":\"\"")!=std::string::npos&&state.text=="1500 Hz",
        "Withdrawing web presentation did not preserve configured text");
    state=saved;app.close();
}
void pixel_runs() {
    using web::detail::rgb_runs;
    check(rgb_runs({1,2,3}).empty(),"One pixel must use raw fallback");
    check(rgb_runs({1,2,3,4,5,6,7,8,9,10,11,12}).empty(),"Distinct pixels expanded");
    check(rgb_runs({1,2,3,1,2,3,4,5,6,7,8,9}).empty(),"Equal-size encoding must use raw");
    for(const auto count:{2U,255U,256U,257U,640U*320U}) {
        std::vector<unsigned char> pixels;
        for(unsigned i=0;i<count;++i)pixels.insert(pixels.end(),{0,127,255});
        std::vector<unsigned char> expected;
        for(unsigned remaining=count;remaining;) {
            const auto n=std::min(remaining,256U);expected.insert(expected.end(),{static_cast<unsigned char>(n-1),0,127,255});remaining-=n;
        }
        check(rgb_runs(pixels)==expected,"Bounded RGB run vector differs");
    }
}
void option_presentation() {
    Application app({});app.select(ui::Field::fast_mode,"matrix");web::Bridge bridge(app);
    auto& state=const_cast<ui::FieldState&>(app.field(ui::Field::matrix_link_spread));const auto saved=state;
    state.selected="custom";state.enabled=true;state.options={{"plain","Ordinary",true},{"custom","Generic experiment",true,ui::TextTone::discouraged}};
    const auto snapshot=bridge.snapshot(1380,1072);
    check(snapshot.find("\"label\":\"Generic experiment\",\"enabled\":true,\"tone\":5,\"foreground\":\"rgb(156,100,94)\"")!=std::string::npos,
        "Web option styling lost its resolved foreground or selectability");
    check(snapshot.find("\"label\":\"Ordinary\",\"enabled\":true,\"tone\":0,\"foreground\":\"\"")!=std::string::npos,
        "Ordinary web option inherited the discouraged selected foreground");
    state=saved;app.close();
}
void detached_monitor_history() {
    Application app({});
    app.select(ui::Field::fast_mode,"legacy");
    app.edit(ui::Field::legacy_device,""); // No host capture during a presentation check.
    app.activate(ui::Command::legacy_monitor);
    web::Bridge bridge(app);
    const auto snapshot=bridge.snapshot();
    const auto plot=app.detached_monitor()->plot;
    const auto bounds=app.control_layout(plot,1000,760).widget;
    const auto h=web::detail::bounded_bitmap_extent(bounds.w,bounds.h,plot.wide_bitmap).second;
    std::smatch id_match;
    check(std::regex_search(snapshot,id_match,std::regex(R"regex("detachedMonitor":\{"id":"([0-9]+)")regex"))&&
          snapshot.find("\"history\":{\"position\":0,\"maximum\":0,\"page\":"+std::to_string(h-9)+"}")!=std::string::npos,
          "Detached monitor did not expose its bounded history");
    const auto monitor=std::stoull(id_match[1].str());
    auto scroll=event(bridge,web::EventKind::scroll,monitor,1);
    check(bridge.accept(scroll).accepted,"Valid detached history position rejected");
    scroll.sequence=2;scroll.amount=-1;
    check(!bridge.accept(scroll).accepted,"Negative detached history position accepted");
    scroll.sequence=3;scroll.amount=1;
    check(!bridge.accept(scroll).accepted,"Out-of-range detached history position accepted");
    app.select(ui::Field::fast_mode,"legacy-monitor");
    check(bridge.snapshot().find("\"openRequest\":\"1\"")!=std::string::npos,
          "Repeated monitor selection did not request a popup focus change");
    app.select(ui::Field::fast_mode,"fast");
    check(bridge.snapshot().find("\"history\":{\"position\":0,\"maximum\":0,\"page\":311}")!=std::string::npos,
          "Detached plot did not immediately size its page to its own 320-pixel viewport");
    app.close_detached_monitor();bridge.snapshot();
    scroll.sequence=4;scroll.amount=0;
    check(!bridge.accept(scroll).accepted,"Closed monitor accepted a stale history position");
    app.close();
}
void bitmap_history() {
    // The HTML backend must preserve the native producer's startup time
    // window. Fitting a partially filled history stretches its first rows.
    for(const unsigned count:{0U,1U,2U,40U,160U}) {
        plots::SpectrumHistory history;
        for(unsigned row=0;row<count;++row)history.push(std::array<double,2>{0,0},20);
        const BitmapSource source=plots::PlotSnapshot::waterfall(history);
        for(const auto& [width,height]:{std::pair{8,4},std::pair{6,160},std::pair{9,320},std::pair{1200,600}}) {
            const auto actual=web::detail::render_bitmap(source,width,height,true);
            check(actual.width()==static_cast<unsigned>(std::min(width,640))&&
                  actual.height()==static_cast<unsigned>(std::min(height,320)),"Web bitmap raster bounds changed");
            BitmapImage native(actual.width(),actual.height(),PixelFormat::rgb24);
            source.paint(full_bitmap_request(native.width(),native.height(),false,true),
                         [&](unsigned x,unsigned y,PixelBlock block){native.blit(x,y,block);});
            check(actual.pixels()==native.pixels(),"Web waterfall differs from native startup/history fitting");
            const auto visible=std::min<std::size_t>(actual.height(),plots::SpectrumHistory::capacity);
            for(unsigned y=0;y<actual.height();++y) {
                const bool missing=count<visible-static_cast<std::size_t>(y)*visible/actual.height();
                const auto begin=actual.pixels().begin()+static_cast<std::size_t>(y)*actual.width()*3;
                const bool blank=std::all_of(begin,begin+actual.width()*3,[](auto value){return value==0;});
                check(blank==missing,"Startup waterfall invented history or lost a captured row");
            }
        }
    }
    const BitmapSource preference([](const auto&,const auto& paint,bool color){
        const std::array<unsigned char,3> pixel=color?std::array<unsigned char,3>{0,127,255}:
            std::array<unsigned char,3>{127,127,127};
        paint(0,0,{1,1,3,PixelFormat::rgb24,pixel.data()});
    });
    check(web::detail::render_bitmap(preference,1,1,false).pixels()==std::vector<unsigned char>{127,127,127},
        "Web bitmap ignored the monochrome preference");
    const auto single=web::detail::render_bitmap({},-1,0,true);
    check(single.width()==1&&single.height()==1,"Web bitmap lower raster bound changed");
    const auto wide_scope=web::detail::render_bitmap({},1100,54,true,true);
    check(wide_scope.width()==1100&&wide_scope.height()==54,"Web Matrix scope lost logical raster columns");
    const auto max_wide=web::detail::render_bitmap({},1300,320,true,true);
    check(max_wide.width()==1280&&max_wide.height()==160,"Web wide raster exceeded the shared pixel budget");
}
void envelopes_and_edits() {
    {
        Application initial_app({});web::Bridge initial_bridge(initial_app);
        check(initial_app.field(ui::Field::fast_mode).selected=="screensaver"&&initial_app.page()==ui::Page::screensaver,
              "Web default did not open Screensaver");
        const auto initial=initial_bridge.snapshot(360,640);
        check(initial.find("\"audioAllowed\":false")!=std::string::npos,"Screensaver enabled browser audio");
        check(initial.find("Satellite Radiotellegraphy")!=std::string::npos&&
              initial.find("Satellite Predictions")!=std::string::npos&&
              initial.find("Fast Modem")!=std::string::npos,"Web selector omitted modem choices");
        initial_app.close();
    }
    Application app({});app.select(ui::Field::fast_mode,"fast");web::Bridge bridge(app);
    auto e=event(bridge,web::EventKind::edit,1,1);e.value="x";
    check(!bridge.accept(e).accepted,"Input before snapshot must fail");
    auto snapshot=bridge.snapshot(360,640);const auto message=id(snapshot,"Message");
    check(snapshot.find("\"audioAllowed\":true")!=std::string::npos,"Fast did not allow browser audio");
    e=event(bridge,web::EventKind::edit,message,1);e.version=99;
    check(!bridge.accept(e).accepted,"Protocol mismatch accepted");e.version=web::protocol_version;
    e.value="<script>literal & text</script>";
    check(bridge.accept(e).accepted,"Valid UTF-8 edit rejected");
    check(app.field(ui::Field::fast_text).text==e.value,"Bridge altered locally entered source bytes");
    check(!bridge.accept(e).accepted,"Duplicate edit accepted");
    snapshot=bridge.snapshot();
    check(snapshot.find("\\u003cscript\\u003e")!=std::string::npos&&snapshot.find("<script>")==std::string::npos,"HTML-significant text not encoded literally");
    check(id(snapshot,"Message")==message,"Stable control identity changed on edit");
    check(snapshot.find("\"submitCtrlEnter\":true")!=std::string::npos,"Shared submit policy omitted");
    e=event(bridge,web::EventKind::edit,message,2);e.value=std::string("a\0b",3);
    check(!bridge.accept(e).accepted,"Embedded NUL edit accepted");
    e.sequence=3;e.value="\xc0\xaf";check(!bridge.accept(e).accepted,"Malformed UTF-8 accepted");
    e.sequence=4;e.value=std::string(1024*1024+1,'a');check(!bridge.accept(e).accepted,"Oversized input accepted");
    e=event(bridge,web::EventKind::activate,message,5);check(!bridge.accept(e).accepted,"Wrong primitive activated editor");
    e=event(bridge,web::EventKind::edit,999999,6);check(!bridge.accept(e).accepted,"Unknown ID accepted");
    const auto old=event(bridge,web::EventKind::edit,message,7);bridge.reconnect();bridge.snapshot();
    check(!bridge.accept(old).accepted,"Reconnect accepted old callback");app.close();
}
void bitmap_pointer_and_styled_text() {
    Application app({});app.select(ui::Field::fast_mode,"legacy");web::Bridge bridge(app);
    auto& transcript=const_cast<ui::FieldState&>(app.field(ui::Field::legacy_transcript));
    transcript.text="CQ TEST SOS sent";transcript.spans={{0,7,"a-local-stable-key-id",false},{8,11,"",false,true},{12,16,"",true}};
    transcript.text_cursor_end_revision=7;
    auto snapshot=bridge.snapshot();
    check(snapshot.find("\"styledText\":true")!=std::string::npos&&
          snapshot.find("\"begin\":0,\"end\":7,\"authenticated\":true,\"transmitted\":false")!=std::string::npos,
          "Web transcript lost authentication ranges");
    check(snapshot.find("\"sos\":\"rgb(255,255,255)\"")!=std::string::npos&&
          snapshot.find("\"begin\":8,\"end\":11,\"authenticated\":false,\"transmitted\":false,\"sos\":true")!=std::string::npos,
          "Web transcript lost the white, unauthenticated SOS range");
    check(snapshot.find("a-local-stable-key-id")==std::string::npos,"Web presentation leaked internal signer handles");
    check(snapshot.find("\"unsigned\":\"rgb(255,153,0)\"")!=std::string::npos&&
          snapshot.find("\"transmitted\":\"rgb(176,80,0)\"")!=std::string::npos&&
          snapshot.find("\"begin\":12,\"end\":16,\"authenticated\":false,\"transmitted\":true")!=std::string::npos,
          "Web transcript lost its distinct transmitted color or range");
    const auto hover_target=id(snapshot,"Received and transmitted text");
    auto hover=event(bridge,web::EventKind::text_hover,hover_target,1);hover.amount=2;hover.value="7";
    check(bridge.accept(hover).accepted,"Current bounded text hover rejected");
    hover.sequence=2;hover.value="6";check(!bridge.accept(hover).accepted,"Stale text hover accepted");
    hover.sequence=3;hover.value="7";hover.amount=transcript.text.size();check(!bridge.accept(hover).accepted,"Out-of-range text hover accepted");
    snapshot=bridge.snapshot();const auto plot_target=id(snapshot,"Waterfall");
    const auto label=snapshot.find("\"label\":\"Waterfall\"");check(label!=std::string::npos,"Waterfall missing");
    const auto object=snapshot.substr(label);std::smatch raster,revision;
    check(std::regex_search(object,raster,std::regex("\\\"bitmap\\\":\\{\\\"revision\\\":\\\"[0-9]+\\\",\\\"width\\\":([0-9]+),\\\"height\\\":([0-9]+)"))&&
          std::regex_search(object,revision,std::regex("\\\"pointerRevision\\\":\\\"([0-9]+)\\\"")),
          "Web bitmap lost source coordinates or revision");
    auto pointer=event(bridge,web::EventKind::pointer,plot_target,4);
    pointer.value=revision[1].str()+" 0 0 "+raster[1].str()+" "+raster[2].str();
    check(bridge.accept(pointer).accepted,"Current bounded bitmap hover rejected");
    pointer.sequence=5;pointer.value=revision[1].str()+" 0 0 16385 1";
    check(!bridge.accept(pointer).accepted,"Oversized bitmap coordinate extent accepted");
    pointer.sequence=6;pointer.value=revision[1].str()+" 0 0 "+raster[1].str()+" "+raster[2].str()+" trailing";
    check(!bridge.accept(pointer).accepted,"Trailing bitmap coordinate data accepted");
    pointer.sequence=7;pointer.amount=4;
    pointer.value=revision[1].str()+" 0 0 "+raster[1].str()+" "+raster[2].str();
    check(!bridge.accept(pointer).accepted,"An ordinary plot accepted a sweep press");
    pointer.sequence=8;pointer.amount=7;
    check(!bridge.accept(pointer).accepted,"An ordinary plot accepted a sweep reset");
    app.close();
}
void tuner_pointer_phases(bool centered) {
    using F=ui::Field;
    // The Matrix controller only accepts tuning with an active station.
    Application app({.simulation=true,.simulation_only=true,.native_stations=false});
    app.start();
    app.select(F::fast_mode,"satellite");
    app.select(F::satellite_target,"mode-0");
    if(centered) {
        const auto& controls=ui::console_screen();
        const auto tuning=std::find_if(controls.begin(),controls.end(),[](const auto& control) {
            return control.persistent&&control.field==F::transceiver_tuning;
        });
        check(tuning!=controls.end(),"Missing tuning entry");
        app.edit(*tuning,"0");
        check(app.submit(*tuning,false,false),"Could not enter paired zero");
    }
    web::Bridge bridge(app);
    const auto snapshot=bridge.snapshot(1244,876);
    auto target=id(snapshot,"Satellite tuning");
    const auto object=snapshot.substr(snapshot.find("\"label\":\"Satellite tuning\""));
    std::smatch raster,revision;
    check(std::regex_search(object,raster,std::regex(R"rx("bitmap":\{"revision":"[0-9]+","width":([0-9]+),"height":([0-9]+))rx"))&&
          std::regex_search(object,revision,std::regex(R"rx("pointerRevision":"([0-9]+)","bitmapWheel":true)rx")),
          "Satellite tuning did not expose a bounded sweep raster");
    const auto rev=revision[1].str(),w=raster[1].str(),h=raster[2].str();
    const auto top=rev+" 0 0 "+w+" "+h;
    const auto bottom=rev+" 0 "+std::to_string(std::stoi(h)-1)+" "+w+" "+h;
    std::uint64_t sequence=0;
    const auto send=[&](web::EventKind kind,int amount,const std::string& value,bool checked=false) {
        auto e=event(bridge,kind,target,++sequence);
        e.amount=amount;e.value=value;e.checked=checked;
        return bridge.accept(e).accepted;
    };
    const auto pointer=web::EventKind::pointer,wheel=web::EventKind::wheel;
    check(!send(pointer,4,top,true)&&!send(pointer,4,rev)&&!send(pointer,6,bottom)&&
          !send(pointer,7,rev)&&!send(pointer,7,top,true)&&!send(pointer,8,top),
          "Malformed sweep phase accepted");
    check(send(pointer,4,top)&&send(pointer,6,rev)&&send(pointer,4,bottom)&&
          send(pointer,5,rev)&&send(pointer,3,rev),"Sweep press, cancel or exit rejected");
    check(!send(wheel,1,rev)&&!send(wheel,1,rev+" 0 "+h+" "+w+" "+h)&&
          !send(wheel,1,top+" trailing")&&!send(wheel,1,"0 0 0 "+w+" "+h),
          "Bitmap wheel accepted missing, stale or out-of-bounds coordinates");
    const auto downlink=app.field(F::transceiver_tuning).text,uplink=app.field(F::satellite_offset).text;
    check(send(wheel,1,bottom),"Valid bottom wheel rejected");
    const auto rx=app.field(F::transceiver_tuning).text,tx=app.field(F::satellite_offset).text;
    if(rx!=downlink||tx==uplink||rx!=(centered?"0":"-4000")||tx!=(centered?"-100":"3900"))
        throw std::runtime_error("Expected bottom wheel to change only the RS-44 uplink, got RX "+downlink+
            " -> "+rx+" and TX "+uplink+" -> "+tx+" in "+app.field(F::satellite_operation).selected+
            " on "+app.field(F::satellite_target).selected);
    const auto updated=bridge.snapshot(1244,876);
    target=id(updated,"Satellite tuning");
    const auto current=updated.substr(updated.find("\"label\":\"Satellite tuning\""));
    check(std::regex_search(current,revision,std::regex(R"rx("pointerRevision":"([0-9]+)","bitmapWheel":true)rx"))&&
          !send(pointer,7,bottom)&&app.field(F::satellite_offset).text==tx,"Stale sweep reset accepted");
    check(send(pointer,7,revision[1].str()+" 0 0 "+w+" "+h)&&
          app.field(F::satellite_offset).text=="Auto"&&app.field(F::transceiver_tuning).text=="-4000",
          "Platform double-click did not restore the paired RS-44 channel");
    const auto paired=bridge.snapshot(1244,876);
    target=id(paired,"Satellite tuning");
    const auto image=paired.substr(paired.find("\"label\":\"Satellite tuning\""));
    check(std::regex_search(image,revision,std::regex(R"rx("pointerRevision":"([0-9]+)","bitmapWheel":true)rx")),
          "Missing center wheel pointer revision");
    const auto mid_y=std::to_string(std::stoi(h)/2);
    check(send(wheel,1,revision[1].str()+" 0 "+mid_y+" "+w+" "+h)&&
          app.field(F::transceiver_tuning).text=="-3900"&&app.field(F::satellite_offset).text=="3900",
          "Center wheel did not move both RS-44 needle halves");

    const auto dragged=bridge.snapshot(1244,876);
    target=id(dragged,"Satellite tuning");
    const auto drag_image=dragged.substr(dragged.find("\"label\":\"Satellite tuning\""));
    check(std::regex_search(drag_image,revision,std::regex(R"rx("pointerRevision":"([0-9]+)","bitmapWheel":true)rx")),
          "Missing center drag pointer revision");
    const auto start=revision[1].str()+" "+std::to_string(std::stoi(w)/2)+" "+mid_y+" "+w+" "+h;
    const auto finish=revision[1].str()+" "+std::to_string(std::stoi(w)/2+6)+" "+
        std::to_string(std::stoi(h)-1)+" "+w+" "+h;
    check(send(pointer,4,start)&&send(pointer,1,finish,true)&&send(pointer,5,finish),
          "Center drag was rejected");
    check(app.field(F::transceiver_tuning).text!="-3900"&&app.field(F::satellite_offset).text!="3900",
          "Center drag lost paired tuning when it crossed into the bottom third");
    app.close();
}
void suite_log_edits_keep_unseen_rows() {
    using F=ui::Field;
    Application app({.simulation=true});app.select(F::fast_mode,"fast");
    app.toggle(F::developer_mode,true);app.select_page(ui::Page::fast_simulation);
    app.edit(F::fast_suite_log,"é");
    web::Bridge bridge(app);
    auto snapshot=bridge.snapshot();const auto editor=id(snapshot,"Test log");
    check(snapshot.find("\"appendOnlyText\":true")!=std::string::npos,"Web test log did not advertise append-aware edits");
    auto& state=const_cast<ui::FieldState&>(app.field(F::fast_suite_log));
    state.text+="\nSuite row\n";
    auto edit=event(bridge,web::EventKind::edit,editor,1);edit.amount=2;edit.value="draft";
    check(!bridge.accept(edit).accepted&&state.text=="é\nSuite row\n","Web log edit accepted a base inside UTF-8");
    edit.sequence=2;edit.amount=99;
    check(!bridge.accept(edit).accepted&&state.text=="é\nSuite row\n","Web log edit accepted a base beyond the buffer");
    edit.sequence=3;edit.amount=3;
    check(bridge.accept(edit).accepted&&state.text=="draft\nSuite row\n","Web log edit dropped a concurrent result");
    edit.sequence=4;edit.amount=6;edit.value="updated";
    check(bridge.accept(edit).accepted&&state.text=="updated\nSuite row\n","A second queued web edit dropped a concurrent result");
    edit.sequence=5;edit.amount=8;edit.value=std::string(ui::fast_suite_log_byte_limit,'a');
    check(!bridge.accept(edit).accepted&&state.text=="updated\nSuite row\n","Merged web log exceeded the field's byte limit");
    app.close();
}
void matrix_long_editor_bounds() {
    using F=ui::Field;
    Application app({.simulation=true});
    app.select(F::fast_mode,"matrix");
    app.edit(F::matrix_message_bits,"0101101011"); // Select the raw-bit draft.
    web::Bridge bridge(app);
    auto snapshot=bridge.snapshot();
    const auto editor_at=snapshot.find("\"byteLimit\":4194304");
    check(editor_at!=std::string::npos,"Matrix text editor declaration missing");
    const auto editor=std::stoull(snapshot.substr(snapshot.rfind("{\"id\":\"",editor_at)+7));
    std::string escaped;
    escaped.reserve(4*1024*1024);
    for(std::size_t i=0;i<512*1024;++i)escaped+="\\x00";
    auto edit=event(bridge,web::EventKind::edit,editor,1);edit.value=escaped;
    check(bridge.accept(edit).accepted,"Legal 4 MiB literal Matrix edit rejected by bridge");
    check(app.field(F::matrix_message_text).text==escaped&&app.field(F::matrix_editor_mode).selected=="text",
          "Escaped editor did not preserve its literal payload");
    snapshot=bridge.snapshot();
    check(snapshot.size()<8*1024*1024&&snapshot.find("\\\\x00")!=std::string::npos,
          "Maximum escaped edit escaped its bounded literal presentation");
    // Exercise literal escaping of a bounded page of Matrix received rows
    // together with the maximum-size draft.
    auto& signal_field=const_cast<ui::FieldState&>(app.field(F::matrix_signals));
    for(std::size_t i=0;i<65;++i) {
        ui::Record row;row.id=std::to_string(i);
        row.cells.push_back({std::string(4096,'<'),7,3,-7,24,13,ui::TextTone::normal,false});
        signal_field.records.push_back(std::move(row));
    }
    snapshot=bridge.snapshot();
    check(snapshot.size()<8*1024*1024&&snapshot.find("\\u003c")!=std::string::npos,
          "Received rows and draft exceeded the bridge envelope");
    signal_field.records.clear();
    edit=event(bridge,web::EventKind::edit,editor,2);edit.value=std::string(2*1024*1024,'<');
    const auto expansion=bridge.accept(edit);
    bool bounded=true;
    try {(void)bridge.snapshot();} catch(const std::length_error&) {bounded=false;}
    check(!expansion.accepted&&bounded&&app.field(F::matrix_message_text).text==escaped,
          "Invalid escaped draft exceeded the bounded JSON presentation");
    edit=event(bridge,web::EventKind::edit,editor,3);edit.value=std::string(4*1024*1024+1,'x');
    check(!bridge.accept(edit).accepted&&app.field(F::matrix_message_text).text==escaped,
          "Escaped editor accepted more than its 4 MiB representation bound");
    edit=event(bridge,web::EventKind::edit,id(snapshot,"Carrier frequency"),4);edit.value=std::string(1024*1024+1,'x');
    const auto carrier=app.field(F::matrix_link_carrier).text;
    check(!bridge.accept(edit).accepted&&app.field(F::matrix_link_carrier).text==carrier,
          "Extended Message allowance leaked into another field");
    edit=event(bridge,web::EventKind::select,editor,5);edit.value=std::string(1024*1024+1,'x');
    check(!bridge.accept(edit).accepted,"Extended edit allowance leaked into another event kind");
    edit=event(bridge,web::EventKind::edit,editor,6);edit.value="";
    check(bridge.accept(edit).accepted&&app.field(F::matrix_message_text).text.empty(),"Matrix editor could not return to plain text");
    bridge.snapshot();
    const std::string plain(4*1024*1024,'x');
    edit=event(bridge,web::EventKind::edit,editor,7);edit.value=plain;
    check(bridge.accept(edit).accepted&&app.field(F::matrix_message_text).text==plain,"Maximum decoded plain text rejected");
    bridge.snapshot();
    edit=event(bridge,web::EventKind::edit,editor,8);edit.value=plain+"x";
    check(!bridge.accept(edit).accepted&&app.field(F::matrix_message_text).text==plain,
          "Extended edit bypassed Matrix byte quota");
    bridge.snapshot();
    edit=event(bridge,web::EventKind::edit,editor,9);edit.value=std::string(1024*1024,'<');
    check(bridge.accept(edit).accepted&&app.field(F::matrix_message_text).text==edit.value&&bridge.snapshot().size()<8*1024*1024,
          "Legal maximum text lost its literal HTML-safe presentation");
    app.close();
}
void message_activation() {
    using F=ui::Field;
    Application app({.simulation=true,.simulation_only=true});
    app.select(F::fast_mode,"matrix");app.start();app.select_page(ui::Page::console);
    app.toggle(F::developer_mode,true);
    app.select(F::matrix_compute,"cpu");
    app.edit(F::matrix_link_command,
        "--tx-power 40W --path-loss-db 154 --noise-dbm-hz -174 --extra-margin-db 3 "
        "--oscillator off --rf-oscillator baseband-clock --spread-preset none --waveform auto --shift 0");
    app.activate(ui::Command::matrix_load_link_command);
    app.edit(F::matrix_message_text,"t");
    app.activate(ui::Command::matrix_use_text_draft);
    app.activate(ui::Command::matrix_run_operation);
    const auto& records=app.field(F::matrix_signals).records;
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(20);
    while((records.empty()||!records.front().activatable)&&std::chrono::steady_clock::now()<deadline) {
        app.tick();std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    check(!records.empty()&&records.front().activatable,"Missing completed web Matrix message");
    web::Bridge bridge(app);
    auto snapshot=bridge.snapshot();
    check(snapshot.find("\"copyOnActivate\":true")!=std::string::npos,"Web Matrix list lost the copy gesture");
    auto click=event(bridge,web::EventKind::record,id(snapshot,"Received signals"),1);
    click.value=records.front().id;
    check(bridge.accept(click).accepted,"Web Matrix row activation rejected");
    snapshot=bridge.snapshot();
    const auto service=snapshot.find("\"service\":{\"id\":\"");
    check(service!=std::string::npos&&snapshot.find("\"copySequence\":\"1\"",service)!=std::string::npos&&
          snapshot.find("\"value\":\"t\"",service)!=std::string::npos,
          "Web clipboard service was not bound to the activating event and decoded body");
    const auto target=std::stoull(snapshot.substr(service+17));
    // Fill the remaining envelope with a synthetic expanded background.
    // Exercise the real clipboard request without decoding MiB of radio data.
    auto& draft=const_cast<ui::FieldState&>(app.field(F::matrix_message_text)).text;
    const auto original=draft;
    constexpr std::size_t limit=8*1024*1024;
    draft.append((limit-snapshot.size()-64)/6,'\n');
    const auto full=bridge.snapshot();
    draft=original;
    check(full.size()<limit&&full.find("\"service\":null")!=std::string::npos&&!bridge.service(target)&&
          app.field(F::matrix_status).text.find("8 MiB web limit")!=std::string::npos,
          "Oversized clipboard request was truncated, left active or failed silently");
    snapshot=bridge.snapshot();
    click=event(bridge,web::EventKind::record,id(snapshot,"Received signals"),2);
    click.value=records.front().id;
    check(bridge.accept(click).accepted,"Oversized clipboard request blocked a subsequent activation");
    snapshot=bridge.snapshot();
    const auto retry=snapshot.find("\"service\":{\"id\":\"");
    check(retry!=std::string::npos&&snapshot.find("\"copySequence\":\"2\"",retry)!=std::string::npos&&
          snapshot.find("\"value\":\"t\"",retry)!=std::string::npos,"Clipboard retry did not deliver intact text");
    const auto retry_target=std::stoull(snapshot.substr(retry+17));
    app.activate(ui::Command::matrix_clear_received);
    check(!bridge.service(retry_target),"Web clipboard request survived Clear received");
    app.close();
}
void layers_and_services() {
    Application app({});app.select(ui::Field::fast_mode,"fast");web::Bridge bridge(app);auto snapshot=bridge.snapshot();
    const auto message=id(snapshot,"Message");const auto old=event(bridge,web::EventKind::edit,message,1);
    ui::OverlayDefinition overlay;
    ui::Control editor{};editor.kind=ui::Kind::text;editor.field=ui::Field::fast_text;editor.scope=ui::ScreenScope::fast;
    editor.label="Extension editor";editor.multiline=true;
    overlay.controls.push_back(editor);app.show_overlay(std::move(overlay));
    check(!bridge.accept(old).accepted,"Unpublished overlay accepted background callback");
    snapshot=bridge.snapshot();check(snapshot.find("Extension editor")!=std::string::npos,"New shared primitive requires frontend feature registration");
    auto edit=event(bridge,web::EventKind::edit,id(snapshot,"Extension editor"),2);edit.value="extension";
    check(bridge.accept(edit).accepted,"Declared overlay editor unavailable");
    edit=event(bridge,web::EventKind::edit,message,3);edit.value="background";
    check(!bridge.accept(edit).accepted,"Overlay allowed background edit");
    app.dismiss_overlay();bridge.snapshot();app.toggle(ui::Field::fast_encryption,true);app.activate(ui::Command::fast_open_key);
    snapshot=bridge.snapshot();const auto service_at=snapshot.find("\"service\":{\"id\":\"");
    check(service_at!=std::string::npos,"File request omitted");
    const auto service=std::stoull(snapshot.substr(service_at+17));
    check(bridge.service(service).has_value(),"Trusted adapter cannot inspect active service");
    auto result=event(bridge,web::EventKind::service,service,4);result.cancelled=true;
    check(bridge.accept(result).accepted,"File cancellation rejected");
    check(!bridge.service(service).has_value(),"Completed service remains authorized");
    check(!bridge.accept(result).accepted,"Duplicate service completion accepted");app.close();
}
void momentary_actions() {
    Application app({});app.select(ui::Field::fast_mode,"fast");web::Bridge bridge(app);
    const auto show=[&] {
        ui::OverlayDefinition overlay;
        ui::Control key{};key.kind=ui::Kind::action;key.label="Held test key";key.scope=ui::ScreenScope::fast;
        key.command=key.release=ui::Command::dismiss_overlay;
        overlay.controls.push_back(key);app.show_overlay(std::move(overlay));
    };
    show();auto snapshot=bridge.snapshot();const auto key=id(snapshot,"Held test key");
    check(snapshot.find("\"momentary\":true")!=std::string::npos,"Momentary action not exposed");
    auto down=event(bridge,web::EventKind::press,key,1);down.checked=true;
    check(bridge.accept(down).accepted,"Momentary press rejected");
    check(!app.overlay(),"Press did not invoke its declared command");
    auto up=event(bridge,web::EventKind::press,key,2);
    check(bridge.accept(up).accepted,"Release after withdrawal was rejected");
    check(!bridge.accept(up).accepted,"Duplicate release accepted");

    show();snapshot=bridge.snapshot();const auto second=id(snapshot,"Held test key");
    auto click=event(bridge,web::EventKind::activate,second,3);
    check(!bridge.accept(click).accepted,"Momentary action accepted a synthetic click");
    down=event(bridge,web::EventKind::press,second,4);down.checked=true;
    check(bridge.accept(down).accepted,"Second momentary press rejected");
    show();
    bridge.reconnect();
    check(!app.overlay(),"Reconnect left a momentary action held");
    bridge.snapshot();check(!bridge.accept(down).accepted,"Reconnected bridge accepted stale press");
    app.close();
}
void paddle_lifetime() {
    Application app({.simulation=true});
    app.select(ui::Field::fast_mode,"legacy");app.toggle(ui::Field::developer_mode,true);
    app.select_page(ui::Page::legacy_practice);
    app.select(ui::Field::legacy_practice_keyer,"iambic-b");
    web::Bridge bridge(app);
    const auto snapshot=bridge.snapshot();
    const auto paddle=id(snapshot,"Left · Dot");
    auto down=event(bridge,web::EventKind::press,paddle,1);down.checked=true;
    check(bridge.accept(down).accepted,"Paddle press rejected");
    auto beat=event(bridge,web::EventKind::key_heartbeat,0,2);
    check(bridge.accept(beat).accepted,"Paddle heartbeat rejected");
    bridge.poll_keys(std::chrono::steady_clock::now()+std::chrono::seconds(4));
    beat.sequence=3;
    check(bridge.accept(beat).accepted,"Expired paddle heartbeat rejected");
    // An expired heartbeat must leave the button released and available.
    down.sequence=4;
    check(bridge.accept(down).accepted,"Expired paddle retained its press");
    auto up=event(bridge,web::EventKind::press,paddle,5);
    check(bridge.accept(up).accepted,"Fresh paddle release rejected");
    check(!bridge.accept(up).accepted,"Duplicate paddle release accepted");
    // Stop the currently sounding automatic element before playing a draft.
    app.activate(ui::Command::legacy_practice_clear);
    app.edit(ui::Field::legacy_practice_example,"CQ TEST");
    app.activate(ui::Command::legacy_practice_transmit);
    check(app.field(ui::Field::legacy_practice_status).text.starts_with("Playing example"),
          "Could not start the example after paddle practice");
    bridge.poll_keys(std::chrono::steady_clock::now()+std::chrono::seconds(4));
    check(app.field(ui::Field::legacy_practice_status).text.starts_with("Playing example"),
          "Expired pointer lease interrupted a later example");
    app.close();
}
void keyboard_lifetime() {
    Application app({.simulation=true});
    app.select(ui::Field::fast_mode,"legacy");app.toggle(ui::Field::developer_mode,true);
    app.select_page(ui::Page::legacy_practice);
    web::Bridge bridge(app);auto snapshot=bridge.snapshot();
    check(snapshot.find("\"keyEdgesActive\":true")!=std::string::npos,"Practice keyboard not advertised");
    auto edge=event(bridge,web::EventKind::key_edge,0,1);
    edge.amount=static_cast<int>(ui::Key::up);edge.checked=true;
    check(bridge.accept(edge).accepted,"Inverted key press rejected");
    edge.sequence=2;edge.checked=false;
    check(bridge.accept(edge).accepted,"Inverted key release rejected");
    const auto status=[&]{return app.field(ui::Field::legacy_practice_status).text;};
    check(status().find("Inverted")!=std::string::npos,"Inversion did not latch");
    auto heartbeat=event(bridge,web::EventKind::key_heartbeat,0,3);
    check(bridge.accept(heartbeat).accepted,"Keyboard heartbeat rejected");
    bridge.poll_keys(std::chrono::steady_clock::now()+std::chrono::seconds(4));
    check(status().find("Inverted")==std::string::npos&&status().starts_with("Key up"),"Lost client retained inverted mark");
    heartbeat.sequence=4;check(bridge.accept(heartbeat).accepted&&status().starts_with("Key up"),"Expired heartbeat revived keyboard");
    edge.sequence=5;edge.checked=true;check(bridge.accept(edge).accepted,"Fresh keyboard press rejected");
    edge.sequence=6;edge.checked=false;check(bridge.accept(edge).accepted,"Fresh keyboard release rejected");
    bridge.reconnect();
    check(status().find("Inverted")==std::string::npos,"Reconnect retained inverted mark");
    bridge.snapshot();
    edge=event(bridge,web::EventKind::key_edge,0,1);
    edge.amount=static_cast<int>(ui::Key::left);edge.checked=true;
    check(bridge.accept(edge).accepted,"Dot press rejected");
    auto release=event(bridge,web::EventKind::release_keys,0,2);
    check(bridge.accept(release).accepted,"Focus release rejected");
    edge.sequence=3;edge.amount=static_cast<int>(ui::Key::enter);
    check(!bridge.accept(edge).accepted,"Non-arrow key accepted");
    app.select_page(ui::Page::console);snapshot=bridge.snapshot();
    check(snapshot.find("\"keyEdgesActive\":false")!=std::string::npos,"Inactive page advertised keyboard");
    app.close();
}
void navigation_withdrawal() {
    Application app({.simulation=true});web::Bridge bridge(app);
    app.select(ui::Field::fast_mode,"matrix");app.toggle(ui::Field::developer_mode,true);
    app.select_page(ui::Page::matrix_setup);
    const auto snapshot=bridge.snapshot();
    const auto target=id(snapshot,"Matrix Modem"); // Navigation is withdrawn when Developer mode is disabled.
    const auto navigation=event(bridge,web::EventKind::navigate,target,1);
    app.toggle(ui::Field::developer_mode,false);
    check(!bridge.accept(navigation).accepted,"Withdrawn Matrix page retained stale eligibility");
    app.close();
}
void service_completion_routing() {
    Application app({});app.select(ui::Field::fast_mode,"fast");web::Bridge bridge(app);bridge.snapshot();
    app.toggle(ui::Field::fast_encryption,true);app.activate(ui::Command::fast_generate_key);
    const auto snapshot=bridge.snapshot();const auto at=snapshot.find("\"service\":{\"id\":\"");
    check(at!=std::string::npos,"Key generation save request omitted");
    const auto target=std::stoull(snapshot.substr(at+17));const auto request=bridge.service(target);
    check(request&&request->kind==ui::ServiceKind::save_file,"Expected a save capability");
    auto result=event(bridge,web::EventKind::service,target,1);
    result.track_completion=true;result.error="Destination capability denied";
    check(bridge.accept(result).accepted,"Failed authorized save result was not routed");
    const auto completed=app.take_service_completions();
    check(completed.size()==1&&completed[0].id==request->id&&completed[0].error==result.error,
          "Completion lost global request identity or failure outcome");
    check(app.take_service_completions().empty(),"Completion was replayed");
    app.enable_service_completions(false);app.activate(ui::Command::fast_generate_key);
    auto requests=app.take_services();check(requests.size()==1,"Native save request omitted");
    ui::ServiceResult native{requests[0].id,false,{},"Destination unavailable",true};
    app.complete_service(std::move(native));
    check(app.take_service_completions().empty(),"Unsubscribed native host retained completion events");app.close();
}
void shared_submit_policy() {
    Application app({});
    for(const auto& c:ui::console_screen()) {
        if(c.field==ui::Field::fast_text) {
            check(!app.submit_gesture(c,false,false)&&app.submit_gesture(c,true,false)&&!app.submit_gesture(c,true,true),"Fast text shared submit policy changed");
        }
        if(c.read_only)check(!app.submit_gesture(c,false,false)&&!app.submit_gesture(c,true,false),"Read-only control can submit");
    }
    app.close();
}
void disabled_action_help() {
    Application app({.simulation=true,.native_stations=false});web::Bridge bridge(app);
    app.select(ui::Field::fast_mode,"fast");
    app.select(ui::Field::fast_encryption,"private");
    app.edit(ui::Field::fast_text,"Test");
    const auto& controls=ui::console_screen();
    const auto tx=std::find_if(controls.begin(),controls.end(),[](const auto& c){return c.slot==ui::Slot::fast_transmit;});
    check(tx!=controls.end(),"Missing Fast transmit declaration");
    const auto locked=app.control(*tx);
    check(!locked.enabled&&!locked.contextual_help.empty(),"Missing shared disabled transmit help");
    const std::string prefix="\"kind\":\"action\",\"label\":\""+locked.label+"\",\"help\":\"";
    const auto reason=locked.contextual_help.substr(0,locked.contextual_help.find('\n'));
    check(bridge.snapshot().find(prefix+reason)!=std::string::npos,"Web lost the reason Transmit was disabled");
    app.select(ui::Field::fast_encryption,"amateur_zeros");
    const auto unlocked=app.control(*tx);
    check(unlocked.enabled&&bridge.snapshot().find(prefix+tx->help+"\",\"enabled\":true")!=std::string::npos,
          "Web retained the earlier transmit restriction");
    app.close();
}
std::string rect(ui::Rect value) {
    std::ostringstream out;out<<"{\"x\":"<<value.x<<",\"y\":"<<value.y<<",\"w\":"<<value.w<<",\"h\":"<<value.h<<'}';return out.str();
}
void shared_geometry_and_stable_snapshots() {
    Launch launch;launch.simulation=true;Application app(launch);web::Bridge bridge(app);
    auto sizing=app.window_sizing();
    check(sizing==WindowSizing{ui::default_width,ui::matrix_default_height,ui::min_width,ui::matrix_min_height,true},
          "Matrix mode must use its display-fitting window size");
    const auto small=bridge.snapshot(360,640);
    check(small.find("\"layout\":{\"width\":"+std::to_string(sizing.min_width)+",\"height\":"+std::to_string(sizing.min_height))!=std::string::npos,
          "Small browser viewport must preserve shared minimum desktop extent");
    check(small==bridge.snapshot(360,640),"Unchanged polling repainted bitmaps or advanced presentation revision");
    const int width=ui::default_width,height=ui::default_height;
    const auto snapshot=bridge.snapshot(width,height);
    check(snapshot.find("\"page\":"+rect(app.page_bounds(width,height)))!=std::string::npos,"Shared page rectangle omitted");
    for(const auto& group:ui::control_groups(ui::console_screen())) {
        const auto& c=*group.control;
        if(c.document_only||(!c.persistent&&c.page!=app.page())||
           (group.menu_items.empty()?!app.control(c).visible:!app.menu(group.menu_items).visible))continue;
        const auto geometry=app.control_layout(c,width,height);
        check(snapshot.find("\"geometry\":{\"frame\":"+rect(geometry.frame)+",\"widget\":"+rect(geometry.widget))!=std::string::npos,
              "Browser geometry differs from shared native control geometry");
        if(!group.menu_items.empty())check(snapshot.find("\"kind\":\"menu\",\"label\":\""+std::string(c.menu_label)+'"')!=std::string::npos,
              "Shared action group was expanded instead of rendered as a menu");
    }
    for(const auto& tab:app.tab_layout(width,height))if(tab.visible)
        check(snapshot.find("\"frame\":"+rect(tab.frame))!=std::string::npos,"Shared tab geometry omitted");
    check(snapshot==bridge.snapshot(width,height),"Full unchanged snapshot is not stable");
    app.toggle(ui::Field::developer_mode,true);
    app.select_page(ui::Page::matrix_setup);
    const auto setup=bridge.snapshot(sizing.min_width,sizing.min_height);
    const auto setup_page=app.page_bounds(sizing.min_width,sizing.min_height);
    for(const auto& control:ui::console_screen()) {
        if(control.page!=ui::Page::matrix_setup||control.document_only||!app.control(control).visible)continue;
        const auto frame=app.control_layout(control,sizing.min_width,sizing.min_height).frame;
        check(frame.x>=setup_page.x&&frame.y>=setup_page.y&&frame.x+frame.w<=setup_page.x+setup_page.w&&
              frame.y+frame.h<=setup_page.y+setup_page.h,
              "Compact Matrix setup control escaped its page viewport");
        check(setup.find("\"geometry\":{\"frame\":"+rect(frame))!=std::string::npos,
              "Compact Matrix setup geometry was omitted from the browser snapshot");
    }
    app.select(ui::Field::fast_mode,"fast");sizing=app.window_sizing();
    check(sizing==WindowSizing{ui::default_width,ui::fast_default_height,ui::min_width,ui::fast_min_height},
          "Fast mode must retain its existing compact window size");
    const auto fast=bridge.snapshot(width,height);
    const auto message=id(fast,"Message");auto edit=event(bridge,web::EventKind::edit,message,1);edit.value="layout";
    check(bridge.accept(edit).accepted,"Geometry-aware snapshot lost editable target");
    const auto updated=bridge.snapshot(width,height);
    check(updated!=snapshot&&updated.find("\"ack\":\"1\"")!=std::string::npos,"Actual edit/ack was suppressed by snapshot cache");
    check(updated==bridge.snapshot(width,height),"Edited presentation remains unstable after acknowledgment");
    app.select(ui::Field::fast_mode,"legacy");sizing=app.window_sizing();
    check(sizing==WindowSizing{ui::legacy_default_width,ui::legacy_default_height,ui::legacy_min_width,ui::legacy_min_height},
          "Legacy mode must use its own compact window size");
    const auto legacy=bridge.snapshot(360,480);
    check(legacy.find("\"layout\":{\"width\":"+std::to_string(sizing.min_width)+",\"height\":"+std::to_string(sizing.min_height))!=std::string::npos,
          "Legacy browser viewport must use its compact minimum desktop extent");
    app.close();
}
void measured_document_geometry() {
    ui::DocumentNode root;
    root.kind=ui::DocumentKind::column;
    ui::DocumentNode paragraph;
    paragraph.kind=ui::DocumentKind::text;paragraph.text="Measured browser paragraph";
    root.children.push_back(paragraph);
    ui::DocumentPresentation presentation;
    presentation.reset(std::make_shared<const ui::DocumentNode>(root));
    const auto before=presentation.layout(500,[](const auto&,int){return 37;});
    const auto after=presentation.layout(500,[](const auto&,int){return 74;});
    check(!before.nodes.empty()&&!after.nodes.empty(),"Document layout lost its nodes");
    check(after.nodes.back().relative.height>before.nodes.back().relative.height,
          "Measured text did not refine document geometry");
}
}
int main(int argc,char** argv) {
    try {
        if(argc==2&&std::string(argv[1])=="--snapshot") {Application app({});web::Bridge bridge(app);std::cout<<bridge.snapshot(360,640);app.close();return 0;}
        message_activation();
        pixel_runs();bitmap_history();detached_monitor_history();disabled_editor_presentation();option_presentation();envelopes_and_edits();bitmap_pointer_and_styled_text();tuner_pointer_phases(true);tuner_pointer_phases(false);suite_log_edits_keep_unseen_rows();matrix_long_editor_bounds();layers_and_services();momentary_actions();paddle_lifetime();keyboard_lifetime();navigation_withdrawal();service_completion_routing();shared_submit_policy();disabled_action_help();shared_geometry_and_stable_snapshots();measured_document_geometry();
        std::cout<<"web bridge envelopes, literal text, declarations, generations, layers and services passed\n";return 0;
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
