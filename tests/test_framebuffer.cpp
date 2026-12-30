#include "../src/gui/framebuffer.hpp"
#include "../src/gui/framebuffer_ui.hpp"
#include "../src/gui/theme.hpp"
#include "../src/gui/plot_render.hpp"
#include <algorithm>
#include <array>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace datapump::gui;
namespace {
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
std::array<unsigned,4> at(const framebuffer::Frame& frame,unsigned x,unsigned y);
void authenticated_text_colors() {
    framebuffer::Renderer renderer({160,40,2,true});
    surface::Scene scene;scene.width=160;scene.height=40;
    surface::Primitive label;label.bounds={2,2,150,32};label.text="CQ";
    label.tone=surface::Tone::authenticated;scene.primitives.push_back(label);
    auto frame=renderer.render(scene);
    unsigned blue=0,white=0;
    for(unsigned y=0;y<frame->height;++y)for(unsigned x=0;x<frame->width;++x) {
        const auto p=at(*frame,x,y);
        if(p==std::array<unsigned,4>{0,114,178,255})++blue;
        if(p==std::array<unsigned,4>{255,255,255,255})++white;
    }
    require(blue&&white,"authenticated text lacks blue fill or white outline");
    scene.primitives[0].tone=surface::Tone::unsigned_message;
    frame=renderer.render(scene);unsigned orange=0;white=0;
    for(unsigned y=0;y<frame->height;++y)for(unsigned x=0;x<frame->width;++x) {
        const auto p=at(*frame,x,y);
        if(p==std::array<unsigned,4>{255,153,0,255})++orange;
        if(p==std::array<unsigned,4>{255,255,255,255})++white;
    }
    require(orange&&!white,"unsigned text acquired an authentication outline");
    scene.primitives[0].tone=surface::Tone::transmitted;
    frame=renderer.render(scene);
    unsigned sent=0;
    for(unsigned y=0;y<frame->height;++y)for(unsigned x=0;x<frame->width;++x) {
        const auto p=at(*frame,x,y);
        if(p==std::array<unsigned,4>{176,80,0,255})++sent;
        require(p!=std::array<unsigned,4>{255,153,0,255},"Transmitted text used the received color");
    }
    require(sent==orange,"Transmitted text lost its dim orange glyphs");
    scene.primitives[0].tone=surface::Tone::sos;
    frame=renderer.render(scene);white=0;
    for(unsigned y=0;y<frame->height;++y)for(unsigned x=0;x<frame->width;++x) {
        const auto p=at(*frame,x,y);
        require(p[0]==p[1]&&p[1]==p[2],"SOS text acquired a signature or unsigned tint");
        if(p==std::array<unsigned,4>{255,255,255,255})++white;
    }
    require(white==orange,"SOS must use white fill on the same unoutlined glyphs");
}
template<class Callable>void rejects(Callable callable,const char* message) {
    bool rejected=false;try{callable();}catch(const std::exception&){rejected=true;}require(rejected,message);
}
surface::Primitive image(ui::Rect bounds,BitmapSource source) {
    surface::Primitive result;result.kind=surface::Primitive::Kind::bitmap;result.bounds=bounds;result.bitmap=std::move(source);return result;
}
std::array<unsigned,4> at(const framebuffer::Frame& frame,unsigned x,unsigned y) {
    const auto* p=frame.pixels.data()+frame.stride_bytes*y+x*4;return {p[0],p[1],p[2],p[3]};
}
void render_and_lifetime() {
    framebuffer::FrameHandle retained;
    {
        framebuffer::Renderer renderer({24,18,1,true});surface::Scene scene;scene.width=24;scene.height=18;
        scene.primitives.push_back(image({2,3,3,2},BitmapSource([](const BitmapRequest& request,const BitmapSink& sink,bool color) {
            require(request.supports_rgb24&&color,"RGB capability lost");
            const std::array<unsigned char,12> pixels{255,0,0,0,255,0,0,0,255,77,77,77};
            sink(0,0,{3,1,12,PixelFormat::rgb24,pixels.data()});
            const std::array<unsigned char,4> gray{12,100,240,77};sink(0,1,{3,1,4,PixelFormat::gray8,gray.data()});
        })));
        retained=renderer.render(scene);
        require(retained->width==24&&retained->height==18&&retained->stride_bytes==96,"frame geometry");
        require(retained->damage.size()==1&&retained->damage[0].height==18,"initial damage");
        require(at(*retained,2,3)==std::array<unsigned,4>{255,0,0,255},"RGB pixel");
        require(at(*retained,3,4)==std::array<unsigned,4>{100,100,100,255},"padded grayscale pixel");
        require(at(*retained,1,3)==std::array<unsigned,4>{0,0,0,255},"outside bitmap changed");
        require(renderer.render(scene)==retained,"unchanged scene must retain revision");
        scene.caret=ui::Rect{0,7,1,1};const auto changed=renderer.render(scene);
        require(changed->revision==retained->revision+1&&changed->damage.size()==1&&changed->damage[0].y==7&&changed->damage[0].height==1,"precise row damage");
        require(at(*retained,0,7)[0]==0,"retained frame mutated");
        scene.width=25;const auto resized=renderer.render(scene);
        require(resized->damage.size()==1&&resized->damage[0].width==25&&resized->damage[0].height==18,"resize damage");
    }
    require(at(*retained,2,3)[0]==255,"frame lifetime depends on renderer");
}
void clipping_and_mono() {
    framebuffer::Renderer renderer({8,8,1,false});surface::Scene scene;scene.width=8;scene.height=8;
    scene.primitives.push_back(image({-2,-1,5,3},BitmapSource([](const BitmapRequest& request,const BitmapSink& sink,bool color) {
        require(!color&&!request.supports_rgb24,"monochrome capability");
        require(request.damage.x==2&&request.damage.y==1&&request.damage.width==3&&request.damage.height==2,"clipped bitmap request");
        const unsigned char row=0xa8;for(unsigned y=0;y<3;++y)sink(0,y,{5,1,1,PixelFormat::mono1,&row});
    })));
    auto frame=renderer.render(scene);
    require(at(*frame,0,0)[0]==255&&at(*frame,1,0)[0]==0&&at(*frame,2,0)[0]==255,"MSB first mono / clipping");
    require(at(*frame,3,0)[0]==0&&at(*frame,0,2)[0]==0,"bitmap escaped bounds");
    scene.primitives.clear();surface::Primitive label;label.bounds={-1,-1,5,5};label.text="TEXT";label.border=true;scene.primitives.push_back(label);
    renderer.render(scene);
    scene.primitives[0].bounds={std::numeric_limits<int>::max(),std::numeric_limits<int>::max(),100,100};renderer.render(scene);
    scene.primitives.clear();scene.primitives.push_back(image({0,0,2,2},BitmapSource([](const BitmapRequest&,const BitmapSink& sink,bool) {
        const unsigned char data=0;sink(2,0,{1,1,1,PixelFormat::gray8,&data});
    })));
    rejects([&]{renderer.render(scene);},"out-of-grid producer accepted");
    require(renderer.frame()!=nullptr,"failed render destroyed existing frame");
}
void growing_waterfall() {
    plots::SpectrumHistory history;
    for (unsigned count : {1U, 20U, 80U, 160U}) {
        while (history.rows().size() < count) history.push(std::vector<double>{0., -20.}, 20);
        for (unsigned height : {80U, 160U, 320U}) {
            surface::Scene scene; scene.width=4; scene.height=static_cast<int>(height);
            const BitmapSource source=plots::PlotSnapshot::waterfall(history);
            scene.primitives.push_back(image({0,0,4,static_cast<int>(height)},source));
            framebuffer::Renderer renderer({4,height,1,true});
            const auto frame=renderer.render(scene);
            BitmapImage native(4,height);
            source.paint(full_bitmap_request(4,height,false,true),[&](unsigned x,unsigned y,PixelBlock block){native.blit(x,y,block);});
            for(unsigned y=0;y<height;++y)for(unsigned x=0;x<4;++x) {
                const auto offset=(y*4+x)*3;
                require(at(*frame,x,y)==std::array<unsigned,4>{native.pixels()[offset],native.pixels()[offset+1],native.pixels()[offset+2],255},
                        "framebuffer stretched startup history differently from native GUI");
            }
            require(at(*frame,0,height-1)[0]!=0,"newest waterfall row disappeared");
            if(count<std::min(height,160U))require(at(*frame,0,0)[0]==0,"unfilled waterfall area is not blank");
        }
    }
}
void copy_formats() {
    framebuffer::Frame frame;frame.width=2;frame.height=2;frame.stride_bytes=12;
    frame.pixels={255,0,0,255,0,255,0,255,1,1,1,1,0,0,255,255,255,255,255,255,2,2,2,2};
    std::vector<std::uint8_t> output(24,0xa5);
    framebuffer::Surface target{2,2,12,framebuffer::Format::bgra8888,output};
    framebuffer::copy_frame(frame,target,{1,0,1,2});
    require(output[0]==0xa5&&output[8]==0xa5&&output[20]==0xa5,"copy changed padding / outside damage");
    require(output[4]==0&&output[5]==255&&output[6]==0&&output[7]==255,"BGRA copy");
    require(output[16]==255&&output[17]==255&&output[18]==255,"BGRA row stride");
    framebuffer::copy_frame(frame,target);
    require(output[0]==0&&output[1]==0&&output[2]==255,"BGRA channel order");
    output.assign(12,0xa5);target={2,2,6,framebuffer::Format::rgb565le,output};framebuffer::copy_frame(frame,target);
    require(output[0]==0&&output[1]==0xf8&&output[2]==0xe0&&output[3]==7,"RGB565 little endian");
    require(output[6]==31&&output[7]==0&&output[4]==0xa5&&output[10]==0xa5,"RGB565 padding/blue");
    const auto unchanged=output;target.stride_bytes=1;
    rejects([&]{framebuffer::copy_frame(frame,target);},"undersized stride accepted");require(output==unchanged,"failed validation changed output");
    target.stride_bytes=6;rejects([&]{framebuffer::copy_frame(frame,target,{2,0,1,1});},"out-of-bounds copy accepted");
    target.stride_bytes=std::numeric_limits<std::size_t>::max();rejects([&]{framebuffer::copy_frame(frame,target);},"overflow stride accepted");
    target.stride_bytes=6;target.pixels=std::span(output).first(5);rejects([&]{framebuffer::copy_frame(frame,target);},"undersized storage accepted");
}
void glyphs() {
    for(unsigned scale=1;scale<=4;++scale) {
        framebuffer::Renderer renderer({1600,40,scale,false});const auto metrics=renderer.metrics();
        surface::Scene scene;scene.width=metrics.cell_width*95;scene.height=metrics.line_height;
        surface::Primitive text;text.bounds={0,0,scene.width,scene.height};
        for(char c=32;c<127;++c)text.text+=c;
        scene.primitives.push_back(text);const auto frame=renderer.render(scene);
        bool antialiased=false;
        for(int glyph_index=1;glyph_index<95;++glyph_index) {
            bool visible=false;
            for(int y=0;y<metrics.line_height;++y)for(int x=0;x<metrics.cell_width;++x) {
                const auto pixel=at(*frame,static_cast<unsigned>(glyph_index*metrics.cell_width+x),static_cast<unsigned>(y));
                visible|=pixel[0]!=0;antialiased|=pixel[0]>0&&pixel[0]<theme::text;
                require(pixel[0]==pixel[1]&&pixel[1]==pixel[2]&&pixel[3]==255,"font grayscale/opacity lost");
            }
            require(visible,"printable ASCII glyph missing");
        }
        require(antialiased,"font lost antialiased coverage");
        if(scale==2)require(metrics.cell_width==8&&metrics.line_height==18,"default native-sized font metrics changed");
        scene.primitives[0].clip=ui::Rect{3,2,17,5};const auto clipped=renderer.render(scene);
        for(int y=0;y<scene.height;++y)for(int x=0;x<scene.width;++x)
            if(x<3||x>=20||y<2||y>=7)require(at(*clipped,static_cast<unsigned>(x),static_cast<unsigned>(y))[0]==0,"font escaped clip");
    }
    rejects([]{framebuffer::Renderer bad({0,5,1,true});},"zero width accepted");
    rejects([]{framebuffer::Renderer bad({8192,8192,1,true});},"allocation cap bypassed");
    rejects([]{framebuffer::Renderer bad({12,12,5,true});},"invalid font scale accepted");
}
void widget_raster() {
    framebuffer::Renderer renderer({40,20,2,false});surface::Scene scene;scene.width=40;scene.height=20;
    surface::Primitive base;base.kind=surface::Primitive::Kind::fill;base.bounds={0,0,40,20};base.fill=surface::Fill::hover;
    scene.primitives.push_back(base);
    surface::Primitive arrow;arrow.kind=surface::Primitive::Kind::icon;arrow.bounds={0,0,20,20};arrow.icon=surface::Icon::chevron_down;
    scene.primitives.push_back(arrow);arrow.bounds.x=20;arrow.icon=surface::Icon::check;scene.primitives.push_back(arrow);
    const auto frame=renderer.render(scene);const auto background=theme::widget_rgb(theme::WidgetRole::hover).red;
    for(unsigned origin:{0U,20U}) {
        unsigned changed=0;bool blended=false;
        for(unsigned y=0;y<20;++y)for(unsigned x=origin;x<origin+20;++x) {
            const auto value=at(*frame,x,y)[0];changed+=value!=background;blended|=value>background&&value<theme::text;
        }
        require(changed>15&&changed<130&&blended,"widget icon missing or not antialiased");
    }
    scene.primitives.resize(1);scene.primitives[0].enabled=false;scene.primitives[0].border=true;scene.primitives[0].focused=true;
    const auto disabled=renderer.render(scene);
    require(at(*disabled,0,0)[0]==theme::widget_rgb(theme::WidgetRole::disabled_border).red,"disabled border ignored");
    require(at(*disabled,1,1)[0]==theme::widget_rgb(theme::WidgetRole::disabled_background).red,"disabled fill ignored");
}
const ui::Control& declaration(ui::Field field) {
    for(const auto& value:ui::console_screen())if(value.field==field)return value;
    throw std::runtime_error("Missing framebuffer test declaration");
}
void disabled_editor_presentation() {
    Application app({});app.select(ui::Field::fast_mode,"matrix");auto control=declaration(ui::Field::matrix_link_carrier);
    // Keep receiver polling independent of the generic editor fixture.
    control.field=ui::Field::developer_mode;control.scope=ui::ScreenScope::shared;control.label="Effective value";
    control.placement={20,40,0,0,300,30};
    auto& state=const_cast<ui::FieldState&>(app.field(control.field));const auto saved=state;
    state.text="1500 Hz";state.display_text="choice label";state.disabled_text="201.5 kHz";state.enabled=false;
    ui::OverlayDefinition overlay;overlay.controls={control};app.show_overlay(std::move(overlay));
    framebuffer::Session session(app);const surface::Viewport viewport{1200,1048,{6,18}};
    const auto refresh=[&]{session.resize(viewport);session.tick();};
    const auto displayed=[&](std::string_view value,bool enabled) {
        return std::any_of(session.scene().primitives.begin(),session.scene().primitives.end(),[&](const auto& p){
            return p.kind==surface::Primitive::Kind::text&&p.text==value&&p.enabled==enabled;});
    };
    refresh();require(displayed("201.5 kHz",false),"Framebuffer disabled editor did not display its effective value");
    surface::Event event;event.type=surface::Event::Type::text;event.text="unwanted edit";session.input(event);
    require(state.text=="1500 Hz"&&state.display_text=="choice label","Framebuffer presentation changed configured values");
    state.disabled_text="301.5 kHz";refresh();require(displayed("301.5 kHz",false),"Framebuffer ignored a subsequent disabled value");
    state.enabled=true;refresh();require(displayed("1500 Hz",true),"Framebuffer enabled editor retained its presentation override");
    state.transient_text="Live frequency";refresh();
    require(displayed("Live frequency",true)&&state.text=="1500 Hz","Framebuffer transient readout changed configured text");
    state.enabled=false;refresh();require(displayed("301.5 kHz",false),"Framebuffer transient readout hid disabled value");
    state.enabled=true;state.transient_text.clear();refresh();require(displayed("1500 Hz",true),"Framebuffer transient readout did not clear");
    state.transient_text="Live frequency";refresh();
    event={};event.type=surface::Event::Type::pointer;event.x=24;event.y=44;session.input(event);session.tick();
    require(displayed("1500 Hz",true),"Framebuffer focused editor retained transient readout");
    state.transient_text.clear();
    state.enabled=false;state.disabled_text.clear();refresh();
    require(displayed("1500 Hz",false)&&state.text=="1500 Hz","Framebuffer withdrawing presentation did not restore configured text");
    state=saved;app.close();
}
void send(framebuffer::Session& session,surface::Event event){session.input(event);session.tick();}
void click(framebuffer::Session& session,int x,int y,surface::Event::Type type=surface::Event::Type::pointer) {
    surface::Event event;event.type=type;event.x=x;event.y=y;send(session,std::move(event));
}
void key(framebuffer::Session& session,surface::Key value,bool alt=false) {surface::Event event;event.key=value;event.alt=alt;send(session,event);}
void input(framebuffer::Session& session,std::string text,bool paste=false) {surface::Event event;event.type=surface::Event::Type::text;event.text=std::move(text);event.paste=paste;send(session,std::move(event));}
void select_all(framebuffer::Session& session) {surface::Event event;event.ctrl=true;event.text="a";send(session,event);}
void pixel_interaction() {
    Application app({});app.select(ui::Field::fast_mode,"fast");auto edit=declaration(ui::Field::fast_text);edit.label="Pixel editor";edit.byte_limit=32;edit.placement={20,40,0,0,300,76};
    auto toggle=declaration(ui::Field::developer_mode);toggle.label="Pixel toggle";toggle.placement={350,40,0,0,200,28};
    ui::OverlayDefinition overlay;overlay.controls={edit,toggle};app.show_overlay(std::move(overlay));
    framebuffer::Session session(app,false);session.resize({1200,1048,{6,18}});session.tick();
    click(session,24,44);input(session,"abcdef");require(app.field(edit.field).text=="abcdef","pixel editor input");
    click(session,30,44);click(session,48,44,surface::Event::Type::pointer_move);click(session,48,44,surface::Event::Type::pointer_up);
    input(session,"Z");require(app.field(edit.field).text=="aZef","pixel drag selection did not replace selected bytes");
    select_all(session);input(session,"A\xc3\xa9");key(session,surface::Key::backspace);require(app.field(edit.field).text=="A","pixel editor split UTF-8");
    input(session,std::string("x\0y",3),true);require(app.field(edit.field).text=="A","pixel editor accepted NUL paste");
    input(session,std::string(33,'x'),true);require(app.field(edit.field).text=="A","pixel editor bypassed byte limit");
    select_all(session);surface::Event rejected;rejected.type=surface::Event::Type::input_rejected;rejected.text="Paste rejected; draft unchanged";send(session,rejected);
    require(app.field(edit.field).text=="A","rejected pixel input changed draft");
    require(std::any_of(session.scene().primitives.begin(),session.scene().primitives.end(),[&](const auto& p){return p.text==rejected.text;}),"rejected pixel input lacked visible reason");
    input(session,"B");require(app.field(edit.field).text=="B","rejected pixel input discarded selection");select_all(session);input(session,"A");
    key(session,surface::Key::space);input(session," ");require(app.field(edit.field).text=="A ","SDL key/text Space inserted twice");
    click(session,360,48);require(app.field(toggle.field).checked,"pixel toggle click");
    click(session,-10,-10);require(app.field(toggle.field).checked,"blank click activated previous focus");
    key(session,surface::Key::space);input(session," ");require(!app.field(toggle.field).checked,"SDL key/text Space toggled twice");
    session.resize({640,480,{6,18}});session.tick();require(session.scene().width==640&&session.scene().height==480,"pixel resize lost dimensions");
    click(session,24,44);select_all(session);input(session,"resize preserved focus");require(app.field(edit.field).text=="resize preserved focus","pixel resize broke hit coordinates");
    app.edit(edit.field,"restricted");select_all(session);input(session,"current");require(app.field(edit.field).text=="current","authoritative editor refresh failed");
    app.close();
}
// These are presentation tests. Reject capture at session validation so
// switching modems never opens a real microphone or a host sound server.
void select_legacy_without_audio(Application& app) {
    app.select(ui::Field::fast_mode,"legacy");
    app.edit(ui::Field::legacy_device,"");
}
void correction_selection() {
    using F=ui::Field;
    using C=ui::Command;
    Launch launch;launch.smoke=true;Application app(launch);
    select_legacy_without_audio(app);app.navigate(ui::Page::legacy_map);
    // Supply already formatted rows at the presentation boundary, without
    // waiting for a physical radio or applying any correction.
    const_cast<ui::FieldState&>(app.field(F::legacy_time_choices)).records={
        {"1",{{"[x] WWV · +10 ms"},{"01:23:45 · 5000000 Hz"}}}};
    const_cast<ui::FieldState&>(app.field(F::legacy_frequency_choices)).records={
        {"2",{{"[ ] 60000 Hz"},{"+0.0100 Hz · unverified carrier"}}}};
    app.activate(C::legacy_map_time);
    app.toggle(F::legacy_correction_text,true);
    framebuffer::Session session(app,false);session.resize({1244,1012,{8,18}});session.tick();
    surface::Event copy;copy.ctrl=true;copy.text="c";
    const auto verify=[&](std::string_view expected) {
        send(session,copy);
        const auto requests=session.take_host_services();
        require(requests.size()==1&&requests.front().kind==ui::ServiceKind::clipboard&&
                requests.front().value==expected,"Wrong framebuffer clipboard selection");
        session.complete_host_service({requests.front().id,false,{},{}});
    };
    for(const auto field:{F::legacy_time_snapshot,F::legacy_frequency_snapshot}) {
        app.activate(field==F::legacy_time_snapshot?C::legacy_map_time:C::legacy_map_frequency);
        session.tick();
        const auto text=app.field(field).text;
        const auto& items=session.scene().primitives;
        const auto line=std::find_if(items.begin(),items.end(),[&](const auto& p) {
            return p.kind==surface::Primitive::Kind::text&&p.text==text.substr(0,text.find('\n'));
        });
        require(line!=items.end()&&text.starts_with("["),"Missing framebuffer correction snapshot");
        const auto x=line->bounds.x,y=line->bounds.y+2;
        click(session,x+24,y);
        click(session,x,y,surface::Event::Type::pointer_move);
        click(session,x,y,surface::Event::Type::pointer_up);
        verify(text.substr(0,3));
        select_all(session);input(session,"paste",true);verify(text);
    }
    send(session,copy);
    app.toggle(F::legacy_correction_text,false);app.toggle(F::legacy_correction_text,true);
    require(session.take_host_services().empty(),"Clipboard exported an expired snapshot");
    // A queued whole-list copy also belongs to this World map view.
    app.activate(C::legacy_map_time);
    app.activate(C::legacy_copy_time);
    const auto request=app.take_services();
    require(request.size()==1&&request.front().valid&&*request.front().valid&&
            request.front().value==app.field(F::legacy_time_snapshot).text,"Missing whole-list snapshot copy");
    app.navigate(ui::Page::console);
    require(!*request.front().valid,"Leaving the map retained a pending correction copy");
    app.navigate(ui::Page::legacy_map);
    app.activate(C::legacy_map_frequency);
    app.activate(C::legacy_copy_frequency);
    const auto live=app.take_services();
    require(live.size()==1&&live.front().valid&&*live.front().valid,"Could not copy again on returning to the map");
    app.activate(C::legacy_clear_received);
    require(!*live.front().valid&&!app.enabled(C::legacy_copy_time)&&!app.enabled(C::legacy_copy_frequency),
            "Clear retained pending correction bytes or enabled empty list copies");
    app.toggle(F::legacy_correction_text,true);
    require(!app.enabled(C::legacy_copy_time)&&!app.enabled(C::legacy_copy_frequency),
            "Empty correction snapshots offered to copy placeholder text");
    app.close();
}
void momentary_action() {
    Launch launch;launch.smoke=true;Application app(launch);
    select_legacy_without_audio(app);
    app.toggle(ui::Field::developer_mode,false);
    require(!app.page_visible(ui::Page::legacy_practice),"Practice visible outside Developer mode");
    app.toggle(ui::Field::developer_mode,true);app.navigate(ui::Page::legacy_practice);
    framebuffer::Session session(app);session.resize({1600,1200,{6,18}});session.tick();
    const auto key_label=std::find_if(session.scene().primitives.begin(),session.scene().primitives.end(),[](const auto& p) {
        return p.kind==surface::Primitive::Kind::text&&p.text=="Straight key · hold Space";
    });
    require(key_label!=session.scene().primitives.end(),"practice key not displayed");
    const int x=key_label->bounds.x+2,y=key_label->bounds.y+2;
    const auto status=[&](std::string_view value){return app.field(ui::Field::legacy_practice_status).text.starts_with(value);};
    click(session,x,y);require(status("Key down"),"pointer did not hold practice key");
    click(session,-10,-10,surface::Event::Type::pointer_up);require(status("Key up"),"outside release stuck practice key");
    key(session,surface::Key::space);require(status("Key down"),"Space did not hold practice key");
    surface::Event repeat;repeat.key=surface::Key::space;repeat.repeat=true;send(session,repeat);
    require(status("Key down"),"repeated Space changed held key");
    app.toggle(ui::Field::developer_mode,false);
    require(app.page()==ui::Page::console&&!app.page_visible(ui::Page::legacy_practice)&&status("Key up"),
        "Disabling Developer mode left the practice key held");
    app.toggle(ui::Field::developer_mode,true);app.navigate(ui::Page::legacy_practice);session.tick();
    key(session,surface::Key::space);
    surface::Event lost;lost.type=surface::Event::Type::focus_lost;send(session,lost);
    require(status("Key up"),"focus loss stuck practice key");
    key(session,surface::Key::space);
    surface::Event up;up.type=surface::Event::Type::key_up;up.key=surface::Key::space;send(session,up);
    require(status("Key up"),"Space release stuck practice key");
    key(session,surface::Key::down);require(status("Key down"),"Down did not hold straight key");
    up.key=surface::Key::down;send(session,up);require(status("Key up"),"Down release stuck straight key");
    key(session,surface::Key::up);require(status("Key up"),"inverted key did not silence while held");
    up.key=surface::Key::up;send(session,up);require(status("Key down"),"inverted key did not sound on release");
    surface::Event repeated_up;repeated_up.key=surface::Key::up;repeated_up.repeat=true;send(session,repeated_up);
    require(status("Key down"),"repeat interrupted inverted key");
    key(session,surface::Key::up);require(status("Key up"),"inverted key did not mute on next press");
    send(session,up);require(status("Key down"),"inverted key did not resume");
    send(session,lost);require(status("Key up"),"focus loss left inverted key sounding");
    send(session,up);require(status("Key up"),"stale release restarted inverted key");
    key(session,surface::Key::down);up.key=surface::Key::down;send(session,up);
    require(status("Key up"),"straight key did not exit inversion");
    app.close();
}
void practice_example_editing() {
    Launch launch;launch.smoke=true;Application app(launch);
    select_legacy_without_audio(app);
    app.toggle(ui::Field::developer_mode,true);app.navigate(ui::Page::legacy_practice);
    framebuffer::Session session(app,false);session.resize({1600,1200,{6,18}});session.tick();
    const auto status=[&](std::string_view value){return app.field(ui::Field::legacy_practice_status).text.starts_with(value);};
    key(session,surface::Key::up);
    surface::Event up;up.type=surface::Event::Type::key_up;up.key=surface::Key::up;send(session,up);
    require(status("Key down"),"inverted key did not sound before editing");
    const auto& primitives=session.scene().primitives;
    const auto label=std::find_if(primitives.begin(),primitives.end(),[](const auto& p) {
        return p.kind==surface::Primitive::Kind::text&&p.text=="Example text";
    });
    require(label!=primitives.end(),"practice example editor missing");
    click(session,label->bounds.x+4,label->bounds.y+label->bounds.h+4);
    require(status("Key up"),"focusing the example did not release inverted keying");
    select_all(session);input(session,"AB");
    key(session,surface::Key::left);key(session,surface::Key::space);input(session," ");
    require(app.field(ui::Field::legacy_practice_example).text=="A B"&&status("Key up"),
        "editing the example keyed Morse or lost the caret");
    key(session,surface::Key::right);input(session,"C");key(session,surface::Key::up);
    require(app.field(ui::Field::legacy_practice_example).text=="A BC"&&status("Key up"),
        "arrow in the example engaged the practice keyer");
    key(session,surface::Key::down);require(status("Key up"),"editor captured a straight-key press");
    const auto& plot_items=session.scene().primitives;
    const auto plot=std::find_if(plot_items.begin(),plot_items.end(),[](const auto& p) {
        return p.kind==surface::Primitive::Kind::bitmap;
    });
    require(plot!=plot_items.end(),"practice waterfall missing");
    click(session,plot->bounds.x+plot->bounds.w/2,plot->bounds.y+plot->bounds.h/2);
    require(status("Key up"),"clicking the waterfall keyed Morse");
    key(session,surface::Key::down);require(status("Key down"),"waterfall click did not restore arrow keying");
    up.key=surface::Key::down;send(session,up);require(status("Key up"),"restored arrow did not release");
    app.close();
}
void detached_monitor_scrollbar() {
    Launch launch;launch.smoke=true;Application app(launch);
    select_legacy_without_audio(app);
    app.activate(ui::Command::legacy_monitor);
    require(app.detached_monitor().has_value(),"detached monitor did not open");
    framebuffer::Session session(app,false);session.resize({1200,1048,{6,18}});session.tick();
    const auto& primitives=session.scene().primitives;
    const auto plot=std::find_if(primitives.begin(),primitives.end(),[](const auto& p) {
        return p.kind==surface::Primitive::Kind::bitmap;
    });
    require(plot!=primitives.end(),"detached plot missing");
    const auto bounds=plot->bounds;
    const int track_x=bounds.x+bounds.w+4;
    const auto before=app.field(ui::Field::legacy_carrier).text;
    const auto track=std::find_if(primitives.begin(),primitives.end(),[&](const auto& p) {
        return p.kind==surface::Primitive::Kind::fill&&p.bounds.x==track_x&&
               p.bounds.y==bounds.y&&p.bounds.h==bounds.h;
    });
    require(track!=primitives.end(),"detached scrollbar missing");
    click(session,track_x+2,bounds.y+bounds.h/2);
    surface::Event move;move.type=surface::Event::Type::pointer_move;
    move.x=bounds.x+10;move.y=bounds.y+10;send(session,move);
    click(session,move.x,move.y,surface::Event::Type::pointer_up);
    key(session,surface::Key::home);key(session,surface::Key::end);
    require(app.field(ui::Field::legacy_carrier).text==before,
        "dragging the detached scrollbar retuned the modem");
    require(app.detached_monitor().has_value(),"scrollbar closed the detached monitor");
    app.close();
}
void pixel_presets() {
    Application app({});app.select(ui::Field::fast_mode,"matrix");auto edit=declaration(ui::Field::matrix_link_loss);edit.label="Pixel preset";edit.placement={20,40,0,0,300,30};
    require(!app.field(edit.field).options.empty(),"pixel preset fixture has no options");
    ui::OverlayDefinition overlay;overlay.controls={edit};app.show_overlay(std::move(overlay));
    framebuffer::Session session(app,false);session.resize({1200,1048,{6,18}});session.tick();click(session,24,44);select_all(session);input(session,"1234");
    key(session,surface::Key::down,true);key(session,surface::Key::down);key(session,surface::Key::escape);
    require(app.field(edit.field).text=="1234","cancelled pixel preset discarded draft");
    key(session,surface::Key::down,true);const auto wanted=app.field(edit.field).options.front().id;key(session,surface::Key::enter);
    require(app.field(edit.field).text==wanted,"pixel preset acceptance failed");
    app.close();
}
void minimal_embedding() {
    framebuffer::FrameHandle first,second;
    {
        Launch launch;launch.simulation=true;
        framebuffer::Runtime runtime(launch,{320,240,1,true});
        require(!runtime.finished(),"unstarted embedding reported finished");
        first=runtime.update(320,240);
        require(first&&first->width==320&&first->height==240&&first->pixels.size()==320*240*4,"minimal update did not return complete surface");
        surface::Event help;help.key=surface::Key::help;
        const std::array<surface::Event,1> events{help};second=runtime.update(640,480,events);
        require(second&&second->width==640&&second->height==480,"minimal update resize failed");
        require(second->revision>first->revision&&first->pixels.size()==320*240*4,"minimal update mutated old frame");
        runtime.close();
    }
    require(first->pixels.size()==320*240*4&&second->pixels.size()==640*480*4,"runtime destruction invalidated frame handles");
}
void overlay_focus_policy() {
    Application app({});app.select(ui::Field::fast_mode,"fast");framebuffer::Session session(app,false);session.resize({1200,1048,{6,18}});session.tick();
    const auto& c=declaration(ui::Field::fast_text);const auto rect=app.control_layout(c,1200,1026).widget;
    click(session,rect.x+4,rect.y+3);input(session,"base");
    auto overlay_control=c;overlay_control.placement={20,40,0,0,300,60};
    ui::OverlayDefinition overlay;overlay.controls={overlay_control};overlay.policy.restore_focus=false;app.show_overlay(overlay);
    require(session.tick(),"external overlay was not presented on next tick");
    app.dismiss_overlay();require(session.tick(),"external overlay dismissal was not presented on next tick");input(session,"x");require(app.field(c.field).text=="base","non-restoring overlay restored old focus");
    click(session,rect.x+4,rect.y+3);key(session,surface::Key::end);
    overlay.policy.restore_focus=true;app.show_overlay(overlay);session.tick();
    click(session,24,44);key(session,surface::Key::home);
    // Replacing an overlay must keep the original desktop focus and caret.
    app.show_overlay(overlay);session.tick();app.dismiss_overlay();session.tick();input(session,"x");
    require(app.field(c.field).text=="basex","replaced overlay lost original desktop focus or caret");app.close();
}
void popup_live_options() {
    using F=ui::Field;
    Application app({.simulation_only=true});
    app.select(F::fast_mode,"fast");app.toggle(F::developer_mode,true);
    app.select(F::fast_profile,"wire");
    app.select(F::fast_expected_snr,"70");
    app.select(F::fast_constellation,"256");
    auto choice=declaration(F::fast_coding);choice.placement={20,40,0,0,300,30};
    app.select(choice.field,"five-sixths");
    const auto& coding=app.field(choice.field);
    require(coding.enabled&&coding.selected=="five-sixths","popup fixture could not select its starting rate");
    ui::OverlayDefinition overlay;overlay.controls={choice};app.show_overlay(overlay);
    framebuffer::Session session(app,false);session.resize({1200,1048,{6,18}});session.tick();
    const auto renders=[&](std::string_view label) {
        return std::any_of(session.scene().primitives.begin(),session.scene().primitives.end(),[&](const auto& p){return p.text==label;});
    };
    click(session,24,44);
    require(renders("LDPC 8/9")&&!renders("LDPC 6/7"),"popup fixture did not open with the starting options");
    key(session,surface::Key::down); // Highlight 8/9. The update inserts 6/7 before it.
    app.select(F::fast_constellation,"4096");session.tick();
    require(coding.enabled&&coding.selected=="five-sixths"&&renders("LDPC 6/7"),
            "open pixel popup did not refresh options");
    key(session,surface::Key::enter);
    require(coding.selected=="eight-ninths","popup refresh lost highlighted option identity");

    click(session,24,44);
    require(renders("LDPC 9/10"),"popup fixture could not reopen the coding choices");
    app.select(F::fast_expected_snr,"generous:50");session.tick();
    require(!coding.enabled&&!renders("LDPC 9/10"),"pixel popup stayed open after coding was locked");
    const auto fixed_rate=coding.selected;
    key(session,surface::Key::enter);
    require(coding.selected==fixed_rate,"closed pixel popup accepted stale input");
    app.close();
}
void overlay_keyboard_scope() {
    Application app({});app.select(ui::Field::fast_mode,"matrix");
    framebuffer::Session session(app,false);session.resize({1200,1048,{6,18}});session.tick();
    key(session,surface::Key::tab);key(session,surface::Key::enter);
    require(app.page()==ui::Page::console,"initial Tab skipped the first page tab");
    auto toggle=declaration(ui::Field::developer_mode);toggle.placement={20,40,0,0,200,28};
    ui::OverlayDefinition overlay;overlay.controls={toggle};overlay.policy.hide_background=false;overlay.policy.block_background=true;
    app.show_overlay(overlay);session.tick();
    key(session,surface::Key::tab);key(session,surface::Key::space);
    require(app.field(toggle.field).checked,"visible blocked background tab captured overlay focus");app.close();
}
void dropdown_chrome() {
    Application app({});app.select(ui::Field::fast_mode,"fast");app.toggle(ui::Field::developer_mode,true);
    app.select(ui::Field::fast_sim_spread,"none");
    app.select(ui::Field::fast_expected_snr,"22");
    auto choice=declaration(ui::Field::fast_coding);choice.label="Long dropdown label";
    choice.placement={20,100,0,0,80,30};choice.open_upward=true;
    const auto options=app.field(choice.field).options;require(options.size()>=2,"dropdown fixture has too few options");
    app.select(choice.field,options.front().id);
    ui::OverlayDefinition overlay;overlay.controls={choice};app.show_overlay(overlay);
    framebuffer::Session session(app,false);session.resize({320,240,{8,18}});session.tick();
    const auto& closed=session.scene().primitives;
    require(std::any_of(closed.begin(),closed.end(),[](const auto& p){return p.kind==surface::Primitive::Kind::icon&&p.icon==surface::Icon::chevron_down&&p.bounds.y>=100&&p.bounds.y+p.bounds.h<=130;}),"dropdown has no independent arrow chrome");
    require(std::any_of(closed.begin(),closed.end(),[](const auto& p){return p.kind==surface::Primitive::Kind::text&&p.bounds.y>=100&&p.bounds.y+p.bounds.h<=130&&p.text.ends_with("...");}),"narrow dropdown did not shorten its value on one baseline");
    click(session,24,104);
    const auto option=std::find_if(session.scene().primitives.begin(),session.scene().primitives.end(),[&](const auto& p){return p.text==options[1].label;});
    require(option!=session.scene().primitives.end(),"popup width cropped an available option label");
    require(option->bounds.y+option->bounds.h<100,"upward dropdown ignored its declared direction");
    const auto second=option->bounds;
    click(session,second.x+2,second.y+2,surface::Event::Type::pointer_move);
    require(app.field(choice.field).selected==options.front().id,"hover committed dropdown value");
    key(session,surface::Key::enter);require(app.field(choice.field).selected==options[1].id,"popup hover did not select the visible option");
    click(session,24,104);session.resize({80,65,{8,18}});session.tick();
    const auto panel=std::find_if(session.scene().primitives.rbegin(),session.scene().primitives.rend(),[](const auto& p){return p.kind==surface::Primitive::Kind::fill&&p.border;});
    require(panel!=session.scene().primitives.rend()&&panel->bounds.x>=0&&panel->bounds.y>=0&&panel->bounds.x+panel->bounds.w<=80&&panel->bounds.y+panel->bounds.h<=65,"resized dropdown panel escaped framebuffer");
    key(session,surface::Key::enter);require(app.field(choice.field).selected==options[1].id,"resized popup lost selected option identity");
    app.close();
}

std::string mfd_status(const framebuffer::Session& session) {
    std::string result;int left=-1;
    for(const auto& p:session.scene().primitives)if(!p.clip&&p.kind==surface::Primitive::Kind::text) {
        if(p.text.starts_with("TUNE ")||p.text.starts_with("ACTIONS ")){result=p.text;left=p.bounds.x;}
        else if(left==p.bounds.x&&p.bounds.y<70)result+=" | "+p.text;
    }
    return result;
}
ui::Rect mfd_key(const framebuffer::Session& session,unsigned number) {
    for(const auto& p:session.scene().primitives)if(!p.clip&&p.kind==surface::Primitive::Kind::text&&
        p.bounds.x>session.scene().width-70&&p.text==std::to_string(number))return p.bounds;
    throw std::runtime_error("missing right-edge MFD key");
}
bool scene_text(const framebuffer::Session& session,std::string_view value) {
    return std::any_of(session.scene().primitives.begin(),session.scene().primitives.end(),[&](const auto& p){return p.text.find(value)!=std::string::npos;});
}
void tuner_gestures() {
    using F=ui::Field;using Type=surface::Event::Type;
    Application app({.simulation=true,.simulation_only=true});app.start();
    app.select(F::fast_mode,"satellite");app.select(F::satellite_target,"mode-0"); // RS-44
    const auto& tuning=declaration(F::transceiver_tuning);
    app.edit(tuning,"-1237");require(app.submit(tuning,false,false)&&app.field(tuning.field).text=="-1237",
                                    "Framebuffer tuner setup");
    framebuffer::Session session(app,false);session.resize({1400,1022,{8,18}});session.tick();
    const auto& controls=ui::console_screen();
    const auto bar=std::ranges::find(controls,true,&ui::Control::bitmap_wheel);
    require(bar!=controls.end()&&app.control(*bar).visible,"Missing framebuffer tuner");
    const auto r=app.control_layout(*bar,1400,1000).widget;
    const int x=r.x+r.w/2,top=r.y,bottom=r.y+r.h-1;
    require(r.h>=3,"Compact framebuffer tuner cannot expose a distinct center lane");
    surface::Event wheel;wheel.type=Type::wheel;wheel.wheel=1;wheel.x=x;wheel.y=top;send(session,wheel);
    require(app.field(F::satellite_offset).text=="1237"&&app.field(tuning.field).text=="-1137",
            "Framebuffer top wheel did not adjust only downlink");
    click(session,x,bottom);
    click(session,r.x+2*r.w/3,bottom+1,Type::pointer_up);
    require(app.field(F::satellite_offset).text=="1237","Framebuffer release outside tuner retuned uplink");
    click(session,x,bottom);
    click(session,r.x+2*r.w/3,top,Type::pointer_move);
    click(session,r.x+2*r.w/3,top,Type::pointer_up);
    require(app.field(F::satellite_offset).text!="1237"&&app.field(tuning.field).text=="-1137",
            "Framebuffer drag lost the starting half");
    for(int i=0;i<2;++i) {
        click(session,x,top);
        click(session,x,top,Type::pointer_up);
    }
    require(app.field(F::satellite_offset).text=="Auto"&&app.field(tuning.field).text=="-4000",
            "Framebuffer double click did not reset both halves");
    wheel.y=r.y+r.h/2;
    send(session,wheel);
    require(app.field(tuning.field).text=="-3900"&&app.field(F::satellite_offset).text=="3900",
            "Center wheel did not move both needle halves in the framebuffer");
    app.close();
}
void disabled_action_help() {
    using F=ui::Field;
    Application app({.simulation=true,.simulation_only=true});
    app.select(F::fast_mode,"fast");app.edit(F::fast_text,"");
    ui::Control action{};action.kind=ui::Kind::action;action.command=ui::Command::fast_transmit;
    action.label="Transmit";action.scope=ui::ScreenScope::fast;action.placement={20,40,0,0,300,30};
    ui::OverlayDefinition overlay;overlay.controls={action};app.show_overlay(std::move(overlay));
    framebuffer::Session session(app,false);session.resize({1200,1048,{6,18}});session.tick();
    require(!app.enabled(action.command),"Expected a disabled transmit button");
    click(session,24,44,surface::Event::Type::pointer_move);
    require(scene_text(session,"Enter a message on the Console."),"Disabled transmit hover did not explain the missing draft");
    app.select(F::fast_encryption,"private");session.tick();
    require(scene_text(session,"Load a private key before transmitting.")&&!scene_text(session,"Enter a message on the Console."),
            "Stationary framebuffer hover kept the old transmit reason");
    click(session,0,0,surface::Event::Type::pointer_move);
    require(!scene_text(session,"Load a private key before transmitting."),"Framebuffer hover reason remained on pointer exit");
    app.close();
}
void legacy_template_buttons() {
    using F=ui::Field;
    Application app({});
    select_legacy_without_audio(app);
    app.select(F::legacy_profile,"ft4");
    framebuffer::Session session(app,false);
    session.resize({ui::legacy_min_width,ui::legacy_min_height,{8,18}});session.tick();
    const auto press=[&](std::string_view label) {
        const auto& items=session.scene().primitives;
        const auto item=std::ranges::find_if(items,[&](const auto& p) {
            return p.kind==surface::Primitive::Kind::text&&p.text==label&&p.enabled;
        });
        if(item==items.end())throw std::runtime_error("Missing Legacy tab or button "+std::string(label));
        click(session,item->bounds.x+2,item->bounds.y+2);
    };
    press("Next available");press("Odd");
    press("Templates");
    require(app.field(F::legacy_ft_slot).selected=="odd","Console slot did not reach Templates");
    press("Odd");press("Even");
    require(app.field(F::legacy_ft_slot).selected=="even","Templates slot menu failed");
    app.edit(F::legacy_callsign,"AB3PI");app.edit(F::legacy_template_grid,"EM10");
    app.edit(F::legacy_template_other,"K4YYL");session.tick();
    require(scene_text(session,"CQ AB3PI EM10")&&scene_text(session,"K4YYL AB3PI 73"),
            "The two diagnostic previews must be visible together");
    press("Use CQ");require(app.field(F::legacy_text).text=="CQ AB3PI EM10","CQ draft click failed");
    press("Use 73");require(app.field(F::legacy_text).text=="K4YYL AB3PI 73","73 draft click failed");
    app.close();
}
void screensaver_visibility() {
    Application app({});
    require(app.field(ui::Field::fast_mode).selected=="screensaver"&&app.page()==ui::Page::screensaver,
        "Framebuffer did not start in Screensaver");
    framebuffer::Session session(app,false);session.resize({1244,1012,{8,18}});session.tick();
    require(scene_text(session,"Predicted passes"),"Screensaver pass list missing");
    require(std::any_of(session.scene().primitives.begin(),session.scene().primitives.end(),[](const auto& p) {
        return p.kind==surface::Primitive::Kind::bitmap;
    }),"Screensaver map missing");
    app.select(ui::Field::legacy_sat_projection,"globe");session.tick();
    require(app.field(ui::Field::legacy_sat_projection).selected=="globe","Screensaver globe selection failed");
    app.select(ui::Field::fast_mode,"legacy-satellite");session.tick();
    require(app.page()==ui::Page::legacy_satellite,"Satellite shortcut did not open Legacy satellite page");
    app.close();
}
void fast_console_visibility() {
    Application app({});app.select(ui::Field::fast_mode,"fast");framebuffer::Session session(app,false);
    session.resize({1200,800,{8,18}});session.tick();
    const auto label_visible=[&](std::string_view label,bool enabled=true) {
        return std::any_of(session.scene().primitives.begin(),session.scene().primitives.end(),[&](const auto& p){
            return p.kind==surface::Primitive::Kind::text&&p.text==label&&p.enabled==enabled;});
    };
    const auto& baseband=declaration(ui::Field::transceiver_baseband);
    const auto frame=[&] {return app.control_layout(baseband,1200,800).frame;};
    const auto ordinary=frame();
    const auto& shift=declaration(ui::Field::transceiver_rf_shift);
    require(label_visible("Doppler / delay")&&!scene_text(session,"Search margin (x)")&&
        label_visible("RF shift (Hz)")&&label_visible("Mark tape",false),"Fast ordinary acoustic visibility");
    app.toggle(ui::Field::developer_mode,true);session.tick();
    require(label_visible("Search margin (x)")&&label_visible("RF shift (Hz)")&&
        label_visible("Mark tape")&&frame()==ordinary,"Fast Developer mode moved an existing acoustic control");
    const auto developer_shift=app.control_layout(shift,1200,800).frame;
    app.select(ui::Field::fast_profile,"wire");session.tick();
    require(!scene_text(session,"Doppler / delay"),"Audio cable exposed Doppler even in Developer mode");
    app.toggle(ui::Field::developer_mode,false);session.tick();
    const auto shift_frame=app.control_layout(shift,1200,800).frame;
    require(shift_frame.w>developer_shift.w&&shift_frame.x+shift_frame.w==developer_shift.x+developer_shift.w&&
            !scene_text(session,"FHSS Lower")&&!scene_text(session,"FHSS Upper"),
            "Hidden developer station controls did not return space to the ordinary Console");
    require(!scene_text(session,"Search margin (x)")&&label_visible("RF shift (Hz)")&&
        label_visible("Mark tape",false)&&frame()==ordinary,"Fast Audio cable selection moved an existing control");
    app.select(ui::Field::fast_profile,"ssb");session.tick();
    require(label_visible("Doppler / delay")&&label_visible("RF shift (Hz)")&&
        !scene_text(session,"Search margin (x)")&&app.control_layout(shift,1200,800).frame==shift_frame,
        "Fast ordinary radio visibility or geometry changed");
    auto& received=const_cast<ui::FieldState&>(app.field(ui::Field::fast_history));
    const std::string message="RECEIVED · authenticated · 150 bytes · Help is on the way. The first team will approach from the south road and meet us at the gate before sunset.";
    received.records={{"preview",{{.text=message,.x=5,.y=1,.w=-8,.h=ui::fast_signal_row_height-2,.wrap=true}}}};
    for(const int height:{ui::fast_min_height,ui::fast_default_height}) {
        session.resize({ui::min_width,height+22,{8,18}});session.tick();
        const auto browser=app.control_layout(declaration(ui::Field::fast_history),ui::min_width,height).widget;
        std::string rendered;int lines=0;
        for(const auto& p:session.scene().primitives) {
            if(p.kind!=surface::Primitive::Kind::text||!p.clip||*p.clip!=browser)continue;
            require(p.bounds.y>=browser.y&&p.bounds.y+p.bounds.h<=browser.y+browser.h,
                "Fast received preview extends below its browser");
            rendered+=p.text;++lines;
        }
        require(rendered==message&&lines>=2,"A complete representative preview did not wrap in the Fast browser");
    }
    app.close();
}
void bezel(framebuffer::Session& session,unsigned number) {session.press_mfd_button(number);session.tick();}
void mfd_choose(framebuffer::Session& session,std::string_view bank,std::string_view label) {
    for(int i=0;i<3&&!mfd_status(session).starts_with(bank);++i)bezel(session,1);
    require(mfd_status(session).starts_with(bank),"missing MFD bank");
    for(int i=0;i<100;++i) {
        const auto status=mfd_status(session);const auto start=status.find(" | ");
        if(start!=std::string::npos&&status.substr(start+3).starts_with(label))return;
        bezel(session,3);
    }
    throw std::runtime_error("missing MFD function: "+std::string(label)+"; last "+mfd_status(session));
}
void mfd_tuning_and_pages() {
    require(framebuffer::Config{}.mfd&&framebuffer::Config{}.color&&framebuffer::Config{}.mfd_buttons==5,"MFD/color defaults");
    Launch launch;launch.smoke=true;Application app(launch);
    select_legacy_without_audio(app);app.select(ui::Field::fast_mode,"fast");
    framebuffer::Session session(app);session.resize({1480,1220,{8,18}});session.tick();
    const auto page=app.page();
    require(mfd_status(session).find("Fast Mdm")!=std::string::npos,"MFD selected modem");
    bezel(session,4);require(app.field(ui::Field::fast_mode).selected=="fast","MFD modem endpoint wrapped");
    mfd_choose(session,"TUNE","Expected");
    const auto& snr=app.field(ui::Field::fast_expected_snr);
    require(snr.options.size()==9&&snr.options[0].id=="manual"&&snr.options[0].enabled&&
            snr.options[1].id=="22"&&snr.options[1].enabled&&snr.selected=="generous:10"&&
            snr.options[1].label=="Auto: Tested 22dB SNR 17.5kHz bw"&&
            snr.options[2].label=="Auto: Baseline Generous 22dB SNR 17.5kHz bw",
        "MFD Fast Expected did not expose the Short channel choices");
    app.select(ui::Field::fast_expected_snr,"22");session.tick();
    bezel(session,4);require(snr.selected=="manual","MFD Fast Expected did not step down to Manual");
    bezel(session,4);require(snr.selected=="manual","MFD Fast Expected wrapped at the Manual endpoint");
    bezel(session,5);require(snr.selected=="22","MFD Fast Expected did not step up to Tested");
    mfd_choose(session,"TUNE","Fast Mdm");bezel(session,5);
    require(app.field(ui::Field::fast_mode).selected=="tunnel"&&app.page()==ui::Page::tunnel_satellite,
            "MFD skipped Satellite Tunnel");
    bezel(session,5);
    require(app.field(ui::Field::fast_mode).selected=="matrix","MFD next modem");
    const auto& options=app.field(ui::Field::fast_mode).options;
    const auto shortcut=std::find_if(options.begin(),options.end(),[](const auto& option){return option.id=="satellite";});
    require(shortcut!=options.end()&&shortcut->enabled&&!shortcut->cycle,
        "Satellite shortcut must stay in the menu without trapping the MFD on Matrix");
    bezel(session,5);require(app.field(ui::Field::fast_mode).selected=="legacy"&&app.page()==page,
        "MFD could not reach Legacy without switching to satellite tracking");
    require(!scene_text(session,"Expected"),"stale Fast tuning in Legacy bank");
    bezel(session,5);require(app.detached_monitor().has_value(),"MFD last modem action did not open the monitor");
    app.close_detached_monitor();session.tick();
    require(app.field(ui::Field::fast_mode).selected=="legacy","MFD monitor changed the selected modem");
    bezel(session,4);require(app.field(ui::Field::fast_mode).selected=="matrix","MFD return from Legacy");
    bezel(session,4);require(app.field(ui::Field::fast_mode).selected=="tunnel","MFD return through Satellite Tunnel");
    bezel(session,4);require(app.field(ui::Field::fast_mode).selected=="fast","MFD return to Fast");
    bezel(session,4);require(app.field(ui::Field::fast_mode).selected=="fast","MFD cycling entered Screensaver unexpectedly");
    mfd_choose(session,"TUNE","TX vol");app.select(ui::Field::fast_volume,"100");session.tick();
    bezel(session,4);const auto lower=std::stod(app.field(ui::Field::fast_volume).selected);
    require(lower<100,"MFD lower numeric preset");bezel(session,5);
    require(std::stod(app.field(ui::Field::fast_volume).selected)>lower,"MFD higher numeric preset");
    mfd_choose(session,"ACTIONS","TX text");require(app.page()==page,"MFD bank navigation changed application tab");
    mfd_choose(session,"ACTIONS","TX noise");mfd_choose(session,"ACTIONS","Clear RX");
    bezel(session,5);require(!app.closing(),"MFD clear dispatched wrong action");
    app.toggle(ui::Field::developer_mode,true);session.tick();
    for(int n=0;n<6;++n) {bezel(session,1);require(app.page()==page,"MFD bank switched application tab");}
    require(!scene_text(session,"VIEWS"),"MFD retained view switching");
    framebuffer::Session plain(app,false);plain.resize({1480,1220,{8,18}});plain.tick();
    require(mfd_status(plain).empty(),"disabled MFD still rendered");
    const auto selected=app.page();bezel(plain,1);require(app.page()==selected,"disabled MFD accepted hardware input");
    rejects([&]{framebuffer::Session invalid(app,true,4);},"invalid bezel count accepted");app.close();
}

void mfd_default_size() {
    Launch launch;launch.smoke=true;Application app(launch);app.select(ui::Field::fast_mode,"fast");
    for(const bool mfd:{false,true}) {
        framebuffer::Session initial(app,mfd);initial.tick();
        const auto expected=framebuffer::default_window_width({8,18},mfd);
        require(initial.scene().width==static_cast<int>(expected)&&
                initial.scene().height==static_cast<int>(framebuffer::Config{}.height),
                "unresized Session disagrees with default framebuffer dimensions");
        const auto canvas=initial.scene().width-(mfd?framebuffer::mfd_bezel_width({8,18}):0);
        require(canvas==ui::default_width&&canvas>=ui::min_width,
                "unresized Session shrank the ordinary GUI canvas");
    }
    for(unsigned scale=1;scale<=4;++scale) {
        framebuffer::Config config;config.font_scale=scale;
        const auto metrics=framebuffer::Renderer(config).metrics();
        config.width=framebuffer::default_window_width(metrics,true);
        if(scale==2)require(config.width==framebuffer::Config{}.width,"default Config and host width disagree");
        require(framebuffer::default_window_width(metrics,false)==ui::default_width,"plain default lost its canvas width");
        framebuffer::Session session(app);session.resize({static_cast<int>(config.width),static_cast<int>(config.height),metrics});session.tick();
        const int canvas=static_cast<int>(config.width)-framebuffer::mfd_bezel_width(metrics);
        require(canvas==ui::default_width&&canvas>=ui::min_width,"default bezel shrank GUI below its required width");
        const auto targets=std::count_if(session.scene().primitives.begin(),session.scene().primitives.end(),[&](const auto& p){
            return !p.clip&&p.kind==surface::Primitive::Kind::fill&&p.border&&p.bounds.x>=canvas&&p.bounds.w>=48&&p.bounds.h>=48;
        });
        require(targets==5,"default MFD touch target too small");
        bool right_control=false;
        for(const auto& p:session.scene().primitives)if(p.kind==surface::Primitive::Kind::fill&&p.border&&p.clip&&p.bounds.w>0) {
            require(p.bounds.x>=0&&p.bounds.x+p.bounds.w<=canvas,"default Fast widget hidden behind bezel");
            right_control|=p.bounds.x+p.bounds.w>canvas-40;
        }
        require(right_control,"default Fast layout check did not reach rightmost controls");
    }
    app.close();
}
void mfd_input_and_modality() {
    Launch launch;launch.smoke=true;Application app(launch);app.select(ui::Field::fast_mode,"fast");
    framebuffer::Session session(app);session.resize({1480,1220,{8,18}});session.tick();
    // Labels are inert; all numbered hardware targets share the right edge.
    const auto before=mfd_status(session);click(session,1264,30);require(mfd_status(session)==before,"MFD label was clickable");
    const auto first=mfd_key(session,1);
    for(unsigned n=2;n<=5;++n) {const auto next=mfd_key(session,n);require(next.x==first.x&&next.y>first.y,"MFD keys left the right edge");}
    click(session,first.x+2,first.y+2);require(mfd_status(session).starts_with("ACTIONS"),"right bezel hit missed");
    bezel(session,3);require(mfd_status(session).find(" | TX")!=std::string::npos,"MFD transmit not prioritized after Clear");
    // Occasional GUI setup may open a service; its hardware escape remains.
    app.toggle(ui::Field::fast_encryption,true);app.activate(ui::Command::fast_open_key);session.tick();
    require(scene_text(session,"BACK"),"service dialog lacks bezel escape");
    const auto mode=app.field(ui::Field::fast_mode).selected;bezel(session,4);bezel(session,5);
    require(app.field(ui::Field::fast_mode).selected==mode,"modal MFD input reached background");
    bezel(session,1);require(!scene_text(session,"BACK"),"MFD failed to cancel service dialog");
    auto edit=declaration(ui::Field::fast_text);edit.label="Inset editor";edit.placement={20,40,0,0,300,76};
    ui::OverlayDefinition overlay;overlay.controls={edit};overlay.policy.keys={{{ui::Key::escape,false,false,false},ui::Command::dismiss_overlay}};
    app.show_overlay(std::move(overlay));session.tick();
    const auto editor=std::find_if(session.scene().primitives.begin(),session.scene().primitives.end(),[](const auto& p){return p.text=="Inset editor";});
    require(editor!=session.scene().primitives.end()&&editor->clip&&editor->clip->w<session.scene().width,"MFD did not inset/clip ordinary GUI");
    // Actual editor has its own label above it: derive its shared content frame.
    const auto inset=*editor->clip;const auto& placed=app.overlay()->controls.front();
    const auto geometry=app.control_layout(placed,inset.w,inset.h,app.overlay()->controls);
    click(session,inset.x+geometry.widget.x+4,inset.y+geometry.widget.y+4);select_all(session);input(session,"bezel editor");
    require(app.field(edit.field).text=="bezel editor","MFD pointer was not translated to inner coordinates");
    const auto caret=session.scene().caret;require(caret&&caret->x>=inset.x&&caret->y>=inset.y,"MFD caret not translated");
    bezel(session,5);require(app.overlay()!=nullptr,"blocked MFD action dismissed overlay");
    bezel(session,1);require(!app.overlay(),"MFD overlay Escape ignored shared binding");
    key(session,surface::Key::help);require(scene_text(session,"BACK"),"help lacks MFD escape");bezel(session,1);
    for(const auto size:{std::pair{480,320},std::pair{300,160},std::pair{1,1}}) {
        session.resize({size.first,size.second,{8,18}});session.tick();
        require(session.scene().width==size.first&&session.scene().height==size.second,"MFD outer resize lost");
        framebuffer::Renderer renderer;const auto frame=renderer.render(session.scene());require(frame->width==static_cast<unsigned>(size.first),"small MFD failed to rasterize");
    }
    const auto tiny_mode=app.field(ui::Field::fast_mode).selected;bezel(session,5);require(app.field(ui::Field::fast_mode).selected==tiny_mode,"tiny unreadable MFD accepted input");
    app.close();
}
void mfd_three_buttons() {
    Launch launch;launch.smoke=true;Application app(launch);select_legacy_without_audio(app);
    framebuffer::Session session(app,true,3);session.resize({1480,1220,{8,18}});session.tick();
    bezel(session,2);require(app.field(ui::Field::fast_mode).selected=="matrix","3-key decrement");
    bezel(session,3);require(app.field(ui::Field::fast_mode).selected=="legacy","3-key increment");
    const auto first=mfd_status(session);bezel(session,4);require(mfd_status(session)==first,"3-key mode accepted nonexistent key");
    bezel(session,1);require(mfd_status(session)!=first&&mfd_status(session).starts_with("TUNE"),"3-key function cycling");
    for(int n=0;n<200&&!mfd_status(session).starts_with("ACTIONS");++n)bezel(session,1);
    require(mfd_status(session).starts_with("ACTIONS"),"3-key actions unreachable");
    bezel(session,3);require(!app.closing(),"3-key clear action failed");
    for(int n=0;n<200&&!mfd_status(session).starts_with("TUNE");++n)bezel(session,1);
    require(mfd_status(session).starts_with("TUNE")&&app.page()==ui::Page::console,"3-key loop did not stay on Console");
    require(mfd_key(session,1).x==mfd_key(session,3).x,"3-key layout left the right edge");app.close();
}

void mfd_operating_subset() {
    Launch launch;launch.smoke=true;Application app(launch);framebuffer::Session session(app);
    session.resize({1480,1220,{8,18}});
    struct Inventory {const char* modem;std::vector<std::string_view> tune,actions;};
    const Inventory inventories[]{
        {"fast",{"Fast Mdm","Chan profile","Expected","TX vol","Doppler / delay"},{"Clear RX","TX text","Cancel","TX noise"}},
        {"legacy",{"Legacy Mdm","Modulation","FT TX slot (UTC)","Squelch","TX vol"},{"Clear RX","TX"}}
    };
    for(bool developer:{false,true})for(const auto& inventory:inventories) {
        const auto* modem=inventory.modem;
        if(std::string_view(modem)=="legacy")select_legacy_without_audio(app);
        else app.select(ui::Field::fast_mode,modem);
        app.toggle(ui::Field::developer_mode,developer);session.tick();
        for(const auto* bank:{"TUNE","ACTIONS"}) {
            for(int n=0;n<2&&!mfd_status(session).starts_with(bank);++n)bezel(session,1);
            auto expected=std::string_view(bank)=="TUNE"?inventory.tune:inventory.actions;
            if(std::string_view(bank)=="TUNE") {
                expected.insert(expected.end(),{"Radio mode","RF shift","Baseband osc.","Shift osc."});
                if(developer&&std::string_view(modem)=="fast")expected.push_back("Search margin (x)");
            }
            const auto initial=mfd_status(session);std::vector<std::string> seen;
            do {
                const auto value=mfd_status(session);
                for(const auto* removed:{"Previous","Attach","Use text","Copy","Paste","Save","waterfall","Zoom","zoom","VIEWS",
                    "Simulation","TX power","Path loss","Noise","Oscillator","Audio device","Dark","keyfile","Encryption","Wrong Key"})
                    require(value.find(removed)==std::string::npos,"desktop/setup control escaped into MFD");
                require(app.page()==ui::Page::console,"MFD operating subset navigated away from Console");
                const auto start=value.find(" | ");require(start!=std::string::npos,"missing MFD function label");
                auto label=value.substr(start+3,value.find(" | ",start+3)-(start+3));
                if(label.starts_with("Target SNR · Budget "))label="Target SNR";
                require(std::find(expected.begin(),expected.end(),label)!=expected.end(),("unexpected MFD function: "+value).c_str());
                require(std::find(seen.begin(),seen.end(),label)==seen.end(),"MFD cycle repeated a function before returning");
                seen.push_back(label);bezel(session,3);
                require(seen.size()<=expected.size(),"MFD cycle exceeded its declared inventory");
            }while(mfd_status(session)!=initial);
            require(seen.size()==expected.size(),"MFD cycle omitted an operating function");
        }
    }
    // External changes between presentation and key input cannot retarget it.
    app.select(ui::Field::fast_mode,"fast");session.tick();mfd_choose(session,"TUNE","Expected");
    app.select(ui::Field::fast_mode,"legacy");bezel(session,5);
    require(app.field(ui::Field::fast_mode).selected=="legacy","stale adjustment activated replacement modem control");
    app.select(ui::Field::fast_mode,"fast");session.tick();mfd_choose(session,"TUNE","TX vol");
    app.select(ui::Field::fast_volume,"50");bezel(session,5);
    require(app.field(ui::Field::fast_volume).selected=="50","stale adjustment applied a changed value");
    app.select(ui::Field::fast_mode,"fast");app.select(ui::Field::fast_profile,"acoustic");
    app.select(ui::Field::fast_device,"");
    app.toggle(ui::Field::developer_mode,true);app.toggle(ui::Field::shellcode_mode,true);
    app.edit(ui::Field::fast_text,"guard");session.tick();
    mfd_choose(session,"ACTIONS","TX text");require(app.enabled(ui::Command::fast_transmit),"stale action fixture disabled");
    app.activate(ui::Command::fast_choose_file);const auto requests=app.take_services();
    require(requests.size()==1,"stale action fixture missing service");
    app.complete_service({requests.front().id,false,"/nonexistent-mfd-fixture",""});
    require(app.enabled(ui::Command::fast_transmit)&&app.command_label(ui::Command::fast_transmit)=="Transmit file","stale action fixture did not change meaning");
    const auto status=app.field(ui::Field::fast_status).text;bezel(session,5);
    require(app.field(ui::Field::fast_status).text==status&&!app.enabled(ui::Command::fast_cancel),"stale EXEC used the same binding with a different meaning");app.close();
}

}
int main() {
    try{tuner_gestures();disabled_action_help();authenticated_text_colors();render_and_lifetime();clipping_and_mono();growing_waterfall();copy_formats();glyphs();widget_raster();disabled_editor_presentation();pixel_interaction();correction_selection();momentary_action();practice_example_editing();detached_monitor_scrollbar();pixel_presets();minimal_embedding();overlay_focus_policy();popup_live_options();overlay_keyboard_scope();dropdown_chrome();legacy_template_buttons();screensaver_visibility();fast_console_visibility();mfd_tuning_and_pages();mfd_default_size();mfd_input_and_modality();mfd_three_buttons();mfd_operating_subset();std::cout<<"Framebuffer pixel, damage, ownership, clipping, format, interaction and MFD checks passed\n";return 0;}
    catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
