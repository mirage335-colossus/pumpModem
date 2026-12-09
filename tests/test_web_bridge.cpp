#include "web_bridge.hpp"
#include "web_pixels.hpp"
#include "plot_render.hpp"
#include "document_presentation.hpp"
#include "record_presentations.hpp"
#include <array>
#include <iostream>
#include <map>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <string>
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
    Application app({});app.select(ui::Field::fast_mode,"robust");web::Bridge bridge(app);
    auto& state=const_cast<ui::FieldState&>(app.field(ui::Field::carrier));const auto saved=state;
    state.text="1500 Hz";state.display_text="choice label";state.disabled_text="201.5 kHz \"hop\"";state.enabled=false;
    auto snapshot=bridge.snapshot(1200,1048);const auto carrier=id(snapshot,"Carrier");
    const auto object=[&](const std::string& json) {
        const auto begin=json.find("{\"id\":\""+std::to_string(carrier)+"\",\"kind\":\"text\",\"label\":\"Carrier\"",json.find("\"controls\":["));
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
    Application app({});app.select(ui::Field::fast_mode,"robust");web::Bridge bridge(app);
    auto& state=const_cast<ui::FieldState&>(app.field(ui::Field::bandwidth));const auto saved=state;
    state.selected="custom";state.enabled=true;state.options={{"plain","Ordinary",true},{"custom","Generic experiment",true,ui::TextTone::discouraged}};
    const auto snapshot=bridge.snapshot(1380,1072);
    check(snapshot.find("\"label\":\"Generic experiment\",\"enabled\":true,\"tone\":5,\"foreground\":\"rgb(156,100,94)\"")!=std::string::npos,
        "Web option styling lost its resolved foreground or selectability");
    check(snapshot.find("\"label\":\"Ordinary\",\"enabled\":true,\"tone\":0,\"foreground\":\"\"")!=std::string::npos,
        "Ordinary web option inherited the discouraged selected foreground");
    state=saved;app.close();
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
    Application app({});web::Bridge bridge(app);
    auto e=event(bridge,web::EventKind::edit,1,1);e.value="x";
    check(!bridge.accept(e).accepted,"Input before snapshot must fail");
    auto snapshot=bridge.snapshot(360,640);const auto message=id(snapshot,"Message");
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
void robust_long_editor_bounds() {
    using F=ui::Field;
    Application app({.simulation=true});
    app.edit(F::binary,"00000000"); // Select the lossless escaped-byte editor.
    web::Bridge bridge(app);
    auto snapshot=bridge.snapshot();
    const auto editor_at=snapshot.find("\"byteLimit\":4194304");
    check(editor_at!=std::string::npos,"Robust escaped editor declaration missing");
    const auto editor=std::stoull(snapshot.substr(snapshot.rfind("{\"id\":\"",editor_at)+7));
    std::string escaped;
    escaped.reserve(4*1024*1024);
    for(std::size_t i=0;i<1024*1024;++i)escaped+="\\x00";
    auto edit=event(bridge,web::EventKind::edit,editor,1);edit.value=escaped;
    check(bridge.accept(edit).accepted,"Legal 4 MiB escaped Robust edit rejected by bridge");
    check(app.field(F::message).text==escaped&&app.field(F::airtime).text.starts_with("Long text · 1048576 bytes · FEC Off"),
          "Escaped editor did not preserve its 1 MiB decoded payload");
    snapshot=bridge.snapshot();
    check(snapshot.size()<8*1024*1024&&snapshot.find("\\\\x00")!=std::string::npos,
          "Maximum escaped edit escaped its bounded literal presentation");
    // The full receive history is retained, but only one bounded page enters
    // any frontend snapshot. Exercise JSON's six-byte HTML escaping together
    // with the maximum legal escaped draft and a full file-history page.
    Signals history;Inbox received;
    for(std::size_t i=0;i<Signals::maximum_records;++i) {
        SignalLine row;row.id=i;row.text=std::string(4096,'<');row.complete=true;
        row.robust_reception=true;row.wrong_key_evidence.available=true;
        row.wrong_key_evidence.data_bits=4096;row.wrong_key_evidence.passing_bits.fill(4096);
        history.update(std::move(row));
        datapump::StreamContent file;file.message.kind=datapump::MessageKind::file;
        file.message.local_id[0]=static_cast<std::uint8_t>(i);
        file.message.local_id[1]=static_cast<std::uint8_t>(i>>8);
        file.message.filename=std::string(255,'a');received.put(std::move(file));
    }
    auto& signal_field=const_cast<ui::FieldState&>(app.field(F::signals));
    auto& file_field=const_cast<ui::FieldState&>(app.field(F::files));
    signal_field.records=signal_records(history,true,WrongKeyAdmission::current,63);
    file_field.records=file_records(received,WrongKeyAdmission::current,63);
    check(history.lines().size()==4096&&signal_field.records.size()==65&&file_field.records.size()==65,
          "Receive pagination dropped history or exposed more than one bounded page");
    snapshot=bridge.snapshot();
    check(snapshot.size()<8*1024*1024&&snapshot.find("Older records")!=std::string::npos,
          "Long receive history and maximum draft exceeded the bridge envelope");
    signal_field.records.clear();file_field.records.clear();
    edit=event(bridge,web::EventKind::edit,editor,2);edit.value=std::string(2*1024*1024,'<');
    const auto expansion=bridge.accept(edit);
    bool bounded=true;
    try {(void)bridge.snapshot();} catch(const std::length_error&) {bounded=false;}
    check(!expansion.accepted&&bounded&&app.field(F::message).text==escaped,
          "Invalid escaped draft exceeded the bounded JSON presentation");
    edit=event(bridge,web::EventKind::edit,editor,3);edit.value=escaped+"x";
    check(!bridge.accept(edit).accepted&&app.field(F::message).text==escaped,
          "Escaped editor accepted more than its 4 MiB representation bound");
    edit=event(bridge,web::EventKind::edit,id(snapshot,"Carrier"),4);edit.value=std::string(1024*1024+1,'x');
    const auto carrier=app.field(F::carrier).text;
    check(!bridge.accept(edit).accepted&&app.field(F::carrier).text==carrier,
          "Extended Message allowance leaked into another field");
    edit=event(bridge,web::EventKind::select,editor,5);edit.value=std::string(1024*1024+1,'x');
    check(!bridge.accept(edit).accepted,"Extended edit allowance leaked into another event kind");
    edit=event(bridge,web::EventKind::edit,editor,6);edit.value="";
    check(bridge.accept(edit).accepted&&app.field(F::message).text.empty(),"Long editor could not return to plain text");
    bridge.snapshot();
    const std::string plain(1024*1024,'x');
    edit=event(bridge,web::EventKind::edit,editor,7);edit.value=plain;
    check(bridge.accept(edit).accepted&&app.field(F::message).text==plain,"Maximum decoded plain text rejected");
    bridge.snapshot();
    edit=event(bridge,web::EventKind::edit,editor,8);edit.value=plain+"x";
    check(bridge.accept(edit).accepted&&app.field(F::message).text==plain,
          "Extended representation allowance bypassed decoded byte quota");
    bridge.snapshot();
    edit=event(bridge,web::EventKind::edit,editor,9);edit.value=std::string(1024*1024,'<');
    check(bridge.accept(edit).accepted&&app.field(F::message).text==edit.value&&bridge.snapshot().size()<8*1024*1024,
          "Legal maximum text lost its literal HTML-safe presentation");
    app.close();
}
void layers_and_services() {
    Application app({});web::Bridge bridge(app);auto snapshot=bridge.snapshot();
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
void document_withdrawal() {
    Launch launch;launch.page=ui::Page::planner;
    Application app(launch);web::Bridge bridge(app);
    const auto snapshot=bridge.snapshot(1000,760);
    const auto text=snapshot.find("\"kind\":\"action\",\"text\":\"Model limits and references\"");
    check(text!=std::string::npos,"Planner fixture requires the details action");
    const auto begin=snapshot.find(",\"id\":\"",text);
    check(begin!=std::string::npos,"Document action has no opaque identity");
    const auto target=std::stoull(snapshot.substr(begin+7));
    // Navigation withdraws the previously rendered document before another
    // snapshot. Eligibility must be checked independently of stale handles.
    app.select_page(ui::Page::console);
    const auto result=bridge.accept(event(bridge,web::EventKind::activate,target,1));
    check(!result.accepted&&result.error.find("Presentation changed")!=std::string::npos,
          "Withdrawn document action retained stale eligibility");app.close();
}
void service_completion_routing() {
    Application app({});web::Bridge bridge(app);bridge.snapshot();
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
std::string rect(ui::Rect value) {
    std::ostringstream out;out<<"{\"x\":"<<value.x<<",\"y\":"<<value.y<<",\"w\":"<<value.w<<",\"h\":"<<value.h<<'}';return out.str();
}
void shared_geometry_and_stable_snapshots() {
    Launch launch;launch.simulation=true;Application app(launch);web::Bridge bridge(app);
    auto sizing=app.window_sizing();
    check(sizing==WindowSizing{ui::default_width,ui::default_height,ui::min_width,ui::min_height},
          "Robust mode must use the compact shared window size");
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
    app.select_page(ui::Page::robust_setup);
    const auto setup=bridge.snapshot(ui::min_width,ui::min_height);
    const auto setup_page=app.page_bounds(ui::min_width,ui::min_height);
    for(const auto& control:ui::console_screen()) {
        if(control.page!=ui::Page::robust_setup||control.document_only||!app.control(control).visible)continue;
        const auto frame=app.control_layout(control,ui::min_width,ui::min_height).frame;
        check(frame.x>=setup_page.x&&frame.y>=setup_page.y&&frame.x+frame.w<=setup_page.x+setup_page.w&&
              frame.y+frame.h<=setup_page.y+setup_page.h,
              "Compact Robust setup control escaped its page viewport");
        check(setup.find("\"geometry\":{\"frame\":"+rect(frame))!=std::string::npos,
              "Compact Robust setup geometry was omitted from the browser snapshot");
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
    Launch launch;launch.page=ui::Page::planner;Application app(launch);web::Bridge bridge(app);
    constexpr int width=ui::min_width,height=1000;
    auto snapshot=bridge.snapshot(width,height);
    const std::regex request("\\\"measure\\\":\\{\\\"id\\\":\\\"([0-9]+)\\\",\\\"width\\\":([0-9]+),\\\"height\\\":(-?[0-9]+)\\}");
    std::map<std::uint64_t,int> requests;
    for(auto i=std::sregex_iterator(snapshot.begin(),snapshot.end(),request);i!=std::sregex_iterator();++i)
        requests.emplace(std::stoull((*i)[1]),std::stoi((*i)[2]));
    check(!requests.empty()&&requests.size()<=512,"Document did not request bounded browser glyph measurements");
    std::uint64_t sequence=1;
    auto measured=event(bridge,web::EventKind::measure,0,sequence++);
    const auto first=requests.begin()->first;
    for(const auto value:{std::to_string(first)+" -1\n",std::to_string(first)+" 16385\n",std::to_string(first)+" 37",std::to_string(first)+" 37\n999999 37\n",std::to_string(first)+" 37\n"+std::to_string(first)+" 37\n"}) {
        measured.sequence=sequence++;measured.value=value;
        check(!bridge.accept(measured).accepted,"Malformed, duplicate or unknown measurement was accepted");
    }
    measured.sequence=sequence++;measured.value.clear();
    for(const auto& [target,available]:requests){(void)available;measured.value+=std::to_string(target)+" 37\n";}
    check(bridge.accept(measured).accepted,"Browser text measurement batch was rejected");
    snapshot=bridge.snapshot(width,height);
    ui::DocumentPresentation presentation;
    const int content_width=ui::document_content_width(app.page_bounds(width,height).w,16);
    presentation.reset(app.document(app.page(),content_width));
    const auto geometry=presentation.layout(content_width,[](const auto&,int){return 37;});
    for(const auto& item:geometry.nodes) {
        const auto r=item.relative,c=item.content;
        const auto expected="\"geometry\":{\"frame\":"+rect({r.x,r.y,r.width,r.height})+",\"content\":"+rect({c.x,c.y,c.width,c.height});
        check(snapshot.find(expected)!=std::string::npos,"Web document diverged from the shared measured C++ layout");
    }
    check(snapshot==bridge.snapshot(width,height),"Measured document geometry did not stabilize");
    bridge.snapshot(width+400,height);
    measured.sequence=sequence++;measured.value=std::to_string(first)+" 44\n";
    // The first auto-width paragraph changes its measurement identity on resize.
    check(!bridge.accept(measured).accepted,"Resized document accepted a retired glyph-width measurement");
    bridge.reconnect();bridge.snapshot(width,height);measured.sequence=sequence++;
    check(!bridge.accept(measured).accepted,"Reconnected document accepted an old measurement generation");
    app.close();
}
}
int main(int argc,char** argv) {
    try {
        if(argc==2&&std::string(argv[1])=="--snapshot") {Application app({});web::Bridge bridge(app);std::cout<<bridge.snapshot(360,640);app.close();return 0;}
        pixel_runs();bitmap_history();disabled_editor_presentation();option_presentation();envelopes_and_edits();suite_log_edits_keep_unseen_rows();robust_long_editor_bounds();layers_and_services();document_withdrawal();service_completion_routing();shared_submit_policy();shared_geometry_and_stable_snapshots();measured_document_geometry();
        std::cout<<"web bridge envelopes, literal text, declarations, generations, layers and services passed\n";return 0;
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
