#include "application.hpp"
#include "bitmap_gesture.hpp"
#include "binding_state.hpp"
#include "presentation_palette.hpp"
#include "text_policy.hpp"
#include "rev_platform.hpp"
#include "theme.hpp"
#include "control_interactions.hpp"
#include "record_interactions.hpp"
#include "service_queue.hpp"
#include "chrome_layout.hpp"
#include "control_layout.hpp"
#include "record_scroll.hpp"
#include "record_reconciliation.hpp"
#include <stdexcept>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <functional>
#include <iostream>
#include <map>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>
#if defined(__linux__)
// Xlib's Bool is int. Keep X11 macros out of the GUI contract and Rev imports.
struct _XDisplay;
extern "C" int XkbSetDetectableAutoRepeat(_XDisplay*, int, int*);
#endif
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

import Rev.Window;
import Rev.NativeWindow;
import Rev.Element;
import Rev.Element.Event;
import Rev.Element.Box;
import Rev.Element.Text;
import Rev.Element.Svg;
import Rev.Element.Button;
import Rev.Element.Checkbox;
import Rev.Element.Dropdown;
import Rev.Element.ControlTheme;
import Rev.Appearance;
import Rev.Core.Color;
import Rev.Core.Pos;
import Rev.Core.Rect;
import Rev.Core.Observable;
import Rev.Primitive.Video;
import Rev.Primitive.Lines;
import Rev.Primitive.Text;
import Rev.Graphics.Texture;
import Rev.Graphics.Canvas;

#include "backend_rev_theme.hpp"
#include "backend_rev_document.hpp"

namespace {
using namespace datapump;
using namespace datapump::gui;
namespace ui=datapump::gui::ui;
namespace re=Rev::Element;
using namespace Rev::Appearance;
using Clock=std::chrono::steady_clock;

Style column={.layout={Axis::Vertical,Align::Start,Align::Start,Wrap::False},.size={Grow()}};
Style row={.layout={Axis::Horizontal,Align::Start,Align::Center,Wrap::False},.size={Grow()}};
Style plainText={.size={100_pct},.text={.color=theme::rev_color(theme::WidgetRole::foreground),.size=13_px,.wrap=Wrap::BreakWord}};
Style smallText={.size={100_pct},.text={.color=theme::rev_color(theme::WidgetRole::secondary_text),.size=Px(ui::bitmap_caption_font_size),.wrap=Wrap::BreakWord}};
Style editStyle={.overflow=Overflow::Hide,.scroll=Scroll::Both,
    .size={100_pct,30_px},.padding={.left=5_px,.right=5_px,.top=5_px,.bottom=5_px},
    .background={.color=theme::rev_color(theme::WidgetRole::canvas)},.border={.color=theme::rev_color(theme::WidgetRole::border),.radius=0_px,.width=1_px},
    .text={.color=theme::rev_color(theme::WidgetRole::data),.size=14_px,.wrap=Wrap::False}};
Style editFocus={.applies={.focus=true},.border={.color=theme::rev_color(theme::WidgetRole::focus),.width=1_px}};
Style selectedStyle={.background={.color=theme::rev_color(theme::WidgetRole::selection)}};

void configure_theme(bool color) {
    namespace t=re::ControlTheme;
    using Role=theme::WidgetRole;theme::rev_color_enabled=color;
    const auto rgb=[](Role role){return theme::rev_color(role);};
    const auto text=rgb(Role::foreground),data=rgb(Role::data);
    t::applyPalette({
        .fieldSurface=rgb(Role::canvas),.fieldDisabledSurface=rgb(Role::disabled_background),
        .dropdownSurface=rgb(Role::canvas),.optionsSurface=rgb(Role::surface_fill),
        .fieldBorder=rgb(Role::border),.fieldText=data,.labelText=text,.placeholderText=rgb(Role::secondary_text),
        .focusBorder=rgb(Role::focus),.dropdownArrow=text,.optionHover=rgb(Role::hover),
        .optionSelected=rgb(Role::selection),.optionDisabledText=rgb(Role::disabled_text),
        .sliderTrack=rgb(Role::border),.sliderThumb=rgb(Role::selection),.sliderHoverBorder=rgb(Role::focus),.sliderValueText=data,
        .checkboxSurface=rgb(Role::canvas),.checkboxBorder=rgb(Role::border),.checkboxChecked=rgb(Role::checked),
        .checkboxPress=rgb(Role::hover),.checkboxMark=rgb(Role::checked_text),
        .buttonSecondarySurface=rgb(Role::surface_fill),.buttonSecondaryBorder=rgb(Role::border),
        .buttonSecondaryHover=rgb(Role::hover),.buttonSecondaryLabel=text,
        .buttonPrimarySurface=rgb(Role::surface_fill),.buttonPrimaryHover=rgb(Role::hover),.buttonPrimaryLabel=text,
        .shadowColor=theme::rev_color(Role::canvas,0)});
    // These retained styles exist before launch mode is known. Rebind every
    // palette field so adding a color-specific shared role needs no adapter fix.
    plainText.text.color=text;smallText.text.color=rgb(Role::secondary_text);
    editStyle.text.color=data;editStyle.background.color=rgb(Role::canvas);
    editStyle.border.color=rgb(Role::border);editFocus.border.color=rgb(Role::focus);
    selectedStyle.background.color=rgb(Role::selection);
    theme::rev_disabled_text.text.color=rgb(Role::disabled_text);
    theme::rev_disabled_control.background.color=rgb(Role::disabled_background);
    theme::rev_disabled_control.border.color=rgb(Role::disabled_border);
    re::TextStyles::TextDefaults.text.color=text;
    for(auto* s:{&t::Field,&t::ButtonSecondary,&t::ButtonPrimary,&t::CheckboxBox,&t::OptionsContainer,&t::OptionsContainerUpward}) {
        s->border.radius=0_px;s->shadow.color=theme::rev_color(Role::canvas,0);s->transition=0;
    }
    for(auto* s:{&t::Label,&t::ButtonSecondaryLabel,&t::ButtonPrimaryLabel}) s->text.color=text;
    t::FieldText.text.color=data;t::Option.text.color=text;
    t::FieldDisabled.border.color=rgb(Role::disabled_border);
    t::CheckboxDisabled.background.color=rgb(Role::disabled_background);t::CheckboxDisabled.border.color=rgb(Role::disabled_border);
    t::FieldSuffix.text.color=text;t::FieldSuffixDisabled.text.color=rgb(Role::disabled_text);
    for(auto* s:{&t::OptionHover,&t::OptionSelected,&t::OptionMenuHighlight,&t::ButtonSecondaryHover,&t::ButtonPrimaryHover}) {
        s->transition=0;
    }
    t::CheckboxBox.border.radius=0_px;
    t::Control.margin={0_px,0_px,0_px,0_px};
    t::Field.margin={0_px,0_px,0_px,0_px};
    t::Field.padding={.left=5_px,.right=5_px,.top=2_px,.bottom=2_px};
    t::ButtonSecondary.padding={.left=5_px,.right=5_px,.top=2_px,.bottom=2_px};
}

// Shared rectangles are logical client coordinates. Rev alone translates them
// into retained element styles and physical backing pixels.
void place(re::Element* element,ui::Rect rect) {
    element->style->layout.position=Position::Absolute;
    element->style->position={.left=Px(rect.x),.top=Px(rect.y)};
    element->style->size={.width=Px(rect.w),.height=Px(rect.h),.min={Px(rect.w),Px(rect.h)},.max={Px(rect.w),Px(rect.h)}};
    element->style->margin={0_px,0_px,0_px,0_px};
}
void compact_dropdown(re::Dropdown* choice) {
    choice->label->style->visibility=Visibility::Hidden;
    choice->optionsContainer->style->size.min.width=Px(ui::popup_min_width);
    choice->style->margin={0_px,0_px,0_px,0_px};
}
int native_text_height(re::Text* label,int width) {
    if(label->shared->event&&(!label->font||label->dirty.style||label->style->dirty||label->styles.dirty))
        label->resolveStyle(*label->shared->event);
    if(!label->font) {label->shared->layoutDirty=true;return 0;}
    label->maxWidth=static_cast<float>(width);label->allocatedTextWidth=static_cast<float>(width);label->layoutText();
    return static_cast<int>(std::ceil(label->height));
}

// Rev owns glyph layout, caret, selection and mouse editing. This small text
// adapter adds the contract's UTF-8 boundaries, byte limit and native clipboard.
struct CheckboxView : re::Checkbox {
    CheckboxView(re::Element* parent,Params params):re::Checkbox(parent,std::move(params)) {
        label->styles.add(&theme::rev_disabled_text);check->styles.add(&theme::rev_disabled_text);
    }
    void computeStyle(re::Event& event) override {
        const bool changed=value.changed(false);re::Checkbox::computeStyle(event);
        if(changed) {
            // Native checked/press styles are inserted when the value changes.
            // The disabled palette must remain last in that native style stack.
            checkbox->styles.remove(&re::ControlTheme::CheckboxDisabled);
            checkbox->styles.add(&re::ControlTheme::CheckboxDisabled);
        }
    }
};

struct Editor : theme::RevText {
    std::size_t limit;
    bool multiline;
    bool scroll_content=false,reveal_caret=false,read_only=false;
    int displayed_cursor=-1;
    float viewport_width=-1,viewport_height=-1;
    std::uint64_t cursor_end_revision=0;
    std::uint64_t history_revision=0;
    std::string transient_text;
    bool styled_text=false;
    std::vector<ui::TextSpan> spans;
    std::array<std::unique_ptr<Rev::Primitives::Text>,6> styled_glyphs;
    std::function<void(std::size_t,std::uint64_t)> hovered;
    std::uint64_t styled_revision=0;
    RevPlatform& platform;
    std::function<void(std::string)> changed;
    std::function<void()> focus_received;
    std::function<void()> submit;
    std::function<bool(Rev::Element::Event&)> submit_event;
    std::function<void(std::string)> error;
    std::shared_ptr<bool> alive=std::make_shared<bool>(true);
    Editor(re::Element* parent, bool multi, std::size_t bytes, RevPlatform& services,bool scrolling=false)
        : theme::RevText(parent,"",{&editStyle,&editFocus,&theme::rev_disabled_text,&theme::rev_disabled_control}),limit(bytes),multiline(multi),scroll_content(scrolling),platform(services) {
        editable=true;selectable=true;tabStop=true;
        if(multi)style->text.wrap=Wrap::BreakWord;
        const auto focus_changed=[this](re::Event&) {
            if(!transient_text.empty()) {dirty.style=true;shared->layoutDirty=true;}
        };
        onGainFocus([this,focus_changed](re::Event& event) {
            focus_changed(event);
            if(focus_received)focus_received();
        });
        onLoseFocus(focus_changed);
    }
    ~Editor() override {*alive=false;}
    void apply_transient(const std::string& value) {
        if(transient_text==value)return;
        transient_text=value;dirty.style=true;shared->layoutDirty=true;
    }
    bool showing_transient() const {
        return !multiline&&!transient_text.empty()&&!targetFlags.focus&&!resolved.disabled;
    }
    void resolveStyle(re::Event& event) override {
        theme::RevText::resolveStyle(event);
        if(showing_transient()) {
            // Rev lays out strContent. Keep the editable observable and its
            // selection in the configured value for all input operations.
            strContent=transient_text;text->content=strContent;
            measureText();layoutText();
        }
    }
    void computePrimitives(re::Event& event) override {
        const bool selection_only=read_only;
        if(selection_only)editable=true;
        re::Text::computePrimitives(event);
        if(selection_only)editable=false;
        if(showing_transient()&&!line->lines.empty()) {
            // A readout has no caret or selection. Preserve both internally.
            line->lines.clear();line->compute();
        }
        if(scroll_content) {
            const float inner_width=std::max(0.0f,resolved.getInner(Axis::Horizontal));
            const float inner_height=std::max(0.0f,resolved.getInner(Axis::Vertical));
            const bool resized=inner_width!=viewport_width||inner_height!=viewport_height;
            viewport_width=inner_width;viewport_height=inner_height;
            const float maximum_x=std::max(0.0f,width+1-inner_width);
            const float maximum_y=std::max(0.0f,height-inner_height);
            resolved.scroll.x=std::clamp(resolved.scroll.x,0.0f,maximum_x);
            resolved.scroll.y=std::clamp(resolved.scroll.y,0.0f,maximum_y);
            if((targetFlags.focus||(read_only&&reveal_caret))&&inner_width>0&&inner_height>0&&!text->lines.empty()&&
               (reveal_caret||displayed_cursor!=cursor||resized)) {
                const auto& row=text->lines[cursorLineIndex()];
                const float caret_x=cursorOffsetOnLine(row),caret_y=row.rect.y-rect.y-resolved.pad.t.val;
                const auto reveal=[](float scroll,float at,float extent,float viewport,float maximum) {
                    if(at<scroll)scroll=at;
                    else if(at+extent>scroll+viewport)scroll=at+extent-viewport;
                    return std::clamp(scroll,0.0f,maximum);
                };
                resolved.scroll.x=reveal(resolved.scroll.x,caret_x,1,inner_width,maximum_x);
                resolved.scroll.y=reveal(resolved.scroll.y,caret_y,row.rect.h,inner_height,maximum_y);
            }
            reveal_caret=false;displayed_cursor=cursor;
            // Childless Rev text has no resolved scroll extent. Keep native
            // glyphs, caret, selection and pointer hit testing in one space.
            layout.rect={rect.x+resolved.pad.l.val-resolved.scroll.x,
                rect.y+resolved.pad.t.val-resolved.scroll.y,width,height};
            text->xPos-=resolved.scroll.x;text->yPos-=resolved.scroll.y;
            for(auto& row:text->lines) {row.rect.x-=resolved.scroll.x;row.rect.y-=resolved.scroll.y;}
            for(auto& strip:line->lines)for(auto& point:strip.points) {
                point.x-=resolved.scroll.x;point.y-=resolved.scroll.y;
            }
            text->compute();
        }
        // Rev exposes caret and selection strips as native line primitives.
        // Keep its glyph geometry while replacing its built-in blue highlight.
        for(auto& strip:line->lines) {
            const bool caret=strip.points.size()>1&&strip.points.front().x==strip.points.back().x;
            strip.color=theme::rev_primitive_color(caret?theme::WidgetRole::data:theme::WidgetRole::selection,
                caret?1.0f:theme::text_selection_opacity);
        }
        if(!line->lines.empty())line->compute();
        if(styled_text) {compute_styled_glyphs();styled_revision=cursor_end_revision;}
    }
    void apply_spans(bool enabled,const std::vector<ui::TextSpan>& value) {
        if(styled_text==enabled&&spans==value)return;
        styled_text=enabled;spans=value;
        style->background.color=theme::rev_color(enabled?theme::auth_background:theme::widget_rgb(theme::WidgetRole::canvas,theme::rev_color_enabled));
        dirty.style=true;
    }
    void compute_styled_glyphs() {
        if(!font)return;
        for(auto& glyphs:styled_glyphs) {
            if(!glyphs)glyphs=std::make_unique<Rev::Primitives::Text>(shared->canvas);
            glyphs->fontResource=text->fontResource;glyphs->fontSize=text->fontSize;
            glyphs->data->opacity=resolved.opacity;glyphs->lines.clear();
        }
        const auto rgba=[](theme::Rgb rgb) {
            return Rev::Primitives::Text::Data::Color{rgb.red/255.0f,rgb.green/255.0f,rgb.blue/255.0f,1};
        };
        styled_glyphs[0]->data->color=text->data->color;
        styled_glyphs[1]->data->color=rgba(theme::unsigned_text);
        styled_glyphs[2]->data->color=rgba(theme::auth_text);
        styled_glyphs[3]->data->color=rgba(theme::sos_text);
        styled_glyphs[4]->data->color=rgba(theme::transmitted_text);
        styled_glyphs[5]->data->color=rgba(theme::auth_outline);
        const auto saved_cursor=cursor;
        const float outline=1.0f/std::max(.25f,shared->canvas->details.scale);
        for(const auto& row:text->lines) {
            if(row.content.empty()||row.rect.y+row.rect.h<rect.y||row.rect.y>rect.y+rect.h)continue;
            const auto row_end=row.start+row.content.size();
            std::size_t at=row.start;
            while(at<row_end) {
                std::size_t end=row_end,group=0;
                bool authenticated=false;
                for(const auto& span:spans) {
                    if(span.end<=at||span.begin>=row_end||span.begin>=span.end)continue;
                    if(span.begin>at) {end=std::min(end,span.begin);continue;}
                    end=std::min(end,span.end);
                    authenticated=!span.sos&&!span.key.empty();
                    group=span.sos?3:span.transmitted?4:span.key.empty()?1:2;break;
                }
                end=static_cast<std::size_t>(ui::text_boundary(content.get(),static_cast<int>(end)));
                if(end<=at)break;
                cursor=static_cast<int>(at);const float x=cursorOffsetOnLine(row);
                cursor=static_cast<int>(end);const float width=cursorOffsetOnLine(row)-x;
                Rev::Primitives::Text::Line piece{row.content.substr(at-row.start,end-at),at,end-1,
                    {row.rect.x+x,row.rect.y,width,row.rect.h}};
                styled_glyphs[group]->lines.push_back(piece);
                if(authenticated)for(const auto offset:std::array<std::pair<int,int>,8>{{{-1,-1},{0,-1},{1,-1},{-1,0},{1,0},{-1,1},{0,1},{1,1}}}) {
                    auto edge=piece;edge.rect.x+=offset.first*outline;edge.rect.y+=offset.second*outline;
                    styled_glyphs[5]->lines.push_back(std::move(edge));
                }
                at=end;
            }
        }
        cursor=saved_cursor;
        for(auto& glyphs:styled_glyphs)glyphs->compute();
    }
    void draw(re::Event& event) override {
        if(!styled_text||!styled_glyphs[0]) {
            if(!read_only)return theme::RevText::draw(event);
            re::Box::draw(event);text->draw();if(targetFlags.focus)line->draw();return;
        }
        re::Box::draw(event);
        styled_glyphs.back()->draw(); // Draw the authenticated outline beneath the text.
        for(std::size_t i=0;i+1<styled_glyphs.size();++i)styled_glyphs[i]->draw();
        if(targetFlags.focus)line->draw();
    }
    void mouseMove(re::Event& event) override {
        theme::RevText::mouseMove(event);
        if(!styled_text||!hovered||targetFlags.disabled||!font||styled_revision!=cursor_end_revision||content.get()!=strContent)return;
        for(auto& row:text->lines)if(event.mouse.pos.y>=row.rect.y&&event.mouse.pos.y<row.rect.y+row.rect.h&&
                event.mouse.pos.x>=row.rect.x&&event.mouse.pos.x<row.rect.x+row.rect.w) {
            auto position=std::clamp(getCursorPosOnLine(row,event.mouse.pos.x),0,static_cast<int>(content.get().size()));
            const auto saved=cursor;cursor=position;
            if(row.rect.x+cursorOffsetOnLine(row)>event.mouse.pos.x)position=boundary(content.get(),position-1);
            cursor=saved;hovered(static_cast<std::size_t>(position),styled_revision);return;
        }
    }
    static int boundary(const std::string& value,int position) {
        return ui::text_boundary(value,position);
    }
    void clamp_positions() {
        const auto& value=content.get();cursor=boundary(value,cursor);
        selectAnchor=boundary(value,selectAnchor);selectEnd=boundary(value,selectEnd);
    }
    void apply(const std::string& value,std::uint64_t revision=0,std::uint64_t reset_history_revision=0,
               bool keep_append_view=false) {
        // This editor keeps no undo/redo history. Consume the shared request
        // explicitly so future history support has the same invalidation point.
        if(reset_history_revision&&reset_history_revision!=history_revision)history_revision=reset_history_revision;
        if(content.get()!=value) {
            const bool appends=keep_append_view&&value.starts_with(content.get());
            content=value;clamp_positions();
            if(!appends)reveal_caret=true;
        }
        if(revision&&revision!=cursor_end_revision) {
            cursor_end_revision=revision;resetVerticalCursor();
            cursor=selectAnchor=selectEnd=static_cast<int>(value.size());
            reveal_caret=true;
        }
    }
    bool replace(const std::string& input) {
        if(!editable || targetFlags.disabled) return false;
        const auto edit=ui::text_edit(content.get(),{cursor,selectAnchor,selectEnd},input,multiline,limit);
        if(!edit.error.empty()&&error)error(edit.error);
        if(!edit)return false;
        resetVerticalCursor();
        content=edit.text;cursor=edit.cursor;selectAnchor=selectEnd=cursor;
        reveal_caret=true;
        if(changed) changed(edit.text);
        if(shared && shared->event) refresh(*shared->event);
        return true;
    }
    void mouseWheel(re::Event& event) override {
        if(!scroll_content)return re::Text::mouseWheel(event);
        if(targetFlags.disabled)return;
        const auto wheel=event.mouse.wheel;
        const float dx=event.keyboard.shift&&wheel.x==0?wheel.y:wheel.x;
        const float dy=event.keyboard.shift&&wheel.x==0?0:wheel.y;
        const float x=std::clamp(resolved.scroll.x-dx*re::Element::scrollSpeed,0.0f,
            std::max(0.0f,width+1-std::max(0.0f,resolved.getInner(Axis::Horizontal))));
        const float y=std::clamp(resolved.scroll.y-dy*re::Element::scrollSpeed,0.0f,
            std::max(0.0f,height-std::max(0.0f,resolved.getInner(Axis::Vertical))));
        if(x==resolved.scroll.x&&y==resolved.scroll.y)return;
        resolved.scroll.x=x;resolved.scroll.y=y;reveal_caret=false;displayed_cursor=cursor;
        refresh(event);event.propagate=false;
    }
    void textInput(re::Event& e) override {
        if(!targetFlags.focus || !editable || targetFlags.disabled) return;
        // Native backends can emit a text event after a shortcut or editing
        // key (Ctrl+A/C/V, Delete, etc.). Its control byte is not draft text.
        const bool control_byte=e.keyboard.input.size()==1 &&
            (static_cast<unsigned char>(e.keyboard.input.front())<32 || e.keyboard.input.front()==127);
        if((e.keyboard.ctrl&&!e.keyboard.alt)||control_byte) {e.propagate=false;return;}
        replace(e.keyboard.input);e.propagate=false;
    }
    void complete_paste(ClipboardResult result) {
        if(result.text)replace(*result.text);
        else if(error)error(result.error);
    }
    void keyDown(re::Event& e) override {
        if(!targetFlags.focus || (!editable&&!read_only) || targetFlags.disabled) return;
        clamp_positions();
        if(read_only&&(e.keyboard.enter||e.keyboard.backspace||e.keyboard.del||
            (e.keyboard.ctrl&&(e.keyboard.key=="v"||e.keyboard.key=="x")))) {e.propagate=false;return;}
        if(!e.keyboard.arrows.up && !e.keyboard.arrows.down)resetVerticalCursor();
        if(e.keyboard.ctrl && (e.keyboard.key=="c" || e.keyboard.key=="x")) {
            int left=std::min(selectAnchor,selectEnd),right=std::max(selectAnchor,selectEnd);
            if(right>left) {
                try {
                    platform.copy(content.get().substr(static_cast<std::size_t>(left),static_cast<std::size_t>(right-left)));
                    if(e.keyboard.key=="x") replace("");
                } catch(const std::exception& failure) {if(error)error(failure.what());}
            }
        } else if(e.keyboard.ctrl && e.keyboard.key=="v") {
            std::weak_ptr<bool> live=alive;
            try {
                platform.paste([this,live](ClipboardResult result){
                    if(auto ok=live.lock();ok && *ok)complete_paste(std::move(result));
                });
            } catch(const std::exception& failure) {if(error)error(failure.what());}
        } else if(e.keyboard.enter) {
            if(submit_event) {if(!submit_event(e)&&multiline)replace("\n");}
            else if(submit)submit();
            else if(multiline)replace("\n");
        } else if(e.keyboard.backspace || e.keyboard.del) {
            if(selectAnchor==selectEnd) {
                const auto& value=content.get();int next=cursor;
                if(e.keyboard.backspace && cursor>0) next=boundary(value,cursor-1);
                if(e.keyboard.del && cursor<static_cast<int>(value.size())) {
                    next=cursor+1;while(next<static_cast<int>(value.size()) && (static_cast<unsigned char>(value[static_cast<std::size_t>(next)])&0xc0)==0x80) ++next;
                }
                selectAnchor=cursor;selectEnd=next;
            }
            replace("");
        } else if(e.keyboard.arrows.left || e.keyboard.arrows.right) {
            const auto& value=content.get();int next=cursor;
            if(e.keyboard.arrows.left) next=boundary(value,cursor-1);
            else if(next<static_cast<int>(value.size())) {++next;while(next<static_cast<int>(value.size()) && (static_cast<unsigned char>(value[static_cast<std::size_t>(next)])&0xc0)==0x80) ++next;}
            cursor=next;selectEnd=cursor;if(!e.keyboard.shift) selectAnchor=cursor;
        } else {
            const bool navigate=read_only&&(e.keyboard.arrows.up||e.keyboard.arrows.down||e.keyboard.key=="home"||e.keyboard.key=="end");
            if(navigate)editable=true;
            re::Text::keyDown(e);
            if(navigate)editable=false;
            clamp_positions();
        }
        refresh(e);e.propagate=false;
    }
};

struct BitmapView : theme::RevBox {
    Rev::Primitives::Video* video;
    BitmapSource snapshot;
    bool color,needs_upload=true;
    unsigned width=0,height=0;
    std::uint64_t revision=0;
    std::function<float()> scale;
    std::function<void()> focus_key_surface;
    std::function<void(unsigned,unsigned,unsigned,unsigned,bool,std::uint64_t,bool,bool,BitmapPhase)> pointer;
    bool pannable=false;
    bool secondary_pointer=false;
    bool sweep=false;
    bool sweeping=false;
    BitmapGesture pan;
    std::array<float,4> pan_bounds{};
    BitmapView(re::Element* parent,bool colored,std::function<float()> dpi)
        :theme::RevBox(parent),video(new Rev::Primitives::Video(shared->canvas)),color(colored),scale(std::move(dpi)) {}
    ~BitmapView() override {delete video;}
    void set(BitmapSource value,std::uint64_t generation=0) {snapshot=std::move(value);revision=generation;needs_upload=true;}
    std::optional<std::pair<unsigned,unsigned>> pointer_position(const re::Event& event) const {
        if(!pointer||targetFlags.disabled||needs_upload)return {};
        const auto area=pixel_rect();const float dpi=scale();
        const double x=event.mouse.pos.x*dpi-area.x,y=event.mouse.pos.y*dpi-area.y;
        if(!std::isfinite(x)||!std::isfinite(y)||x<0||y<0||x>=area.w||y>=area.h||
           area.w!=static_cast<float>(width)||area.h!=static_cast<float>(height))return {};
        return std::pair{static_cast<unsigned>(x),static_cast<unsigned>(y)};
    }
    bool send_pointer(re::Event& event,bool click,bool dragging,bool right=false,BitmapPhase phase=BitmapPhase::sample) {
        const auto p=pointer_position(event);
        if(!p)return false;
        pointer(p->first,p->second,width,height,click,revision,dragging,right,phase);
        return true;
    }
    auto pan_pointer() {return [this](auto... args){pointer(args...,BitmapPhase::sample);};}
    void cancel_sweep() {
        if(!sweeping)return;
        sweeping=false;
        targetFlags.drag=false;
        if(pointer)pointer(width,height,width,height,false,revision,false,false,BitmapPhase::cancel);
    }
    std::optional<std::pair<unsigned,unsigned>> pan_point(re::Event& event,bool start=false) {
        if(!pointer||targetFlags.disabled||needs_upload)return {};
        const auto area=pixel_rect();const float dpi=scale();
        const std::array bounds{area.x,area.y,area.w,area.h};
        if(start)pan_bounds=bounds;
        else if(bounds!=pan_bounds) {pan.cancel();return {};}
        const double x=event.mouse.pos.x*dpi-area.x,y=event.mouse.pos.y*dpi-area.y;
        if(!std::isfinite(x)||!std::isfinite(y)||x<0||y<0||x>=area.w||y>=area.h||
           area.w!=static_cast<float>(width)||area.h!=static_cast<float>(height))return {};
        return std::pair{static_cast<unsigned>(x),static_cast<unsigned>(y)};
    }
    void mouseDown(re::Event& event) override {
        if(event.mouse.lb&&focus_key_surface)focus_key_surface();
        if(event.mouse.lb&&pannable) {
            pan.cancel();
            if(const auto p=pan_point(event,true)) {
                pan.press(p->first,p->second,width,height,revision,pan_pointer());event.propagate=false;return;
            }
        }
        if(event.mouse.lb) {
            cancel_sweep();
            const auto phase=!sweep?BitmapPhase::sample:
                event.mouse.lb.isDoubleClick()?BitmapPhase::reset:BitmapPhase::press;
            if(send_pointer(event,!sweep,false,false,phase)) {
                // Rev dispatches an outside release only to its drag target.
                if(phase==BitmapPhase::press)sweeping=targetFlags.drag=true;
                event.propagate=false;return;
            }
        }
        if(event.mouse.rb&&secondary_pointer&&send_pointer(event,true,false,true)) {event.propagate=false;return;}
        theme::RevBox::mouseDown(event);
    }
    void mouseMove(re::Event& event) override {
        theme::RevBox::mouseMove(event);
        if(pannable) {
            if(event.mouse.lb) {
                if(const auto p=pan_point(event))
                    pan.move(p->first,p->second,width,height,revision,pan_pointer());
                else if(!needs_upload)pan.cancel();
                event.propagate=false;
            }
            return;
        }
        pan.cancel();
        if(!event.mouse.lb)cancel_sweep();
        if(sweep&&event.mouse.lb&&!sweeping)return;
        if(send_pointer(event,event.mouse.lb,event.mouse.lb))event.propagate=false;
    }
    void mouseLeave(re::Event& event) override {
        theme::RevBox::mouseLeave(event);
        if(sweep&&pointer&&!targetFlags.disabled&&!needs_upload)
            pointer(width,height,width,height,false,revision,false,false,BitmapPhase::sample);
    }
    void mouseUp(re::Event& event) override {
        if(sweeping&&!event.mouse.lb) {
            if(needs_upload||targetFlags.disabled||width!=sample_width()||height!=sample_height())cancel_sweep();
            else {
                sweeping=false;
                if(!send_pointer(event,false,false,false,BitmapPhase::release))
                    pointer(width,height,width,height,false,revision,false,false,BitmapPhase::release);
            }
        }
        if(pannable) {
            if(const auto p=pan_point(event))
                pan.release(p->first,p->second,width,height,revision,pan_pointer());
            else pan.cancel();
        } else pan.cancel();
        theme::RevBox::mouseUp(event);
    }
    Rev::Core::Rect drawing_rect() const {
        return {rect.x+resolved.pad.l.val,rect.y+resolved.pad.t.val,
            std::max(0.0f,rect.w-resolved.pad.l.val-resolved.pad.r.val),
            std::max(0.0f,rect.h-resolved.pad.t.val-resolved.pad.b.val)};
    }
    Rev::Core::Rect pixel_rect() const {
        const auto area=drawing_rect();const auto dpi=scale();
        const auto* window=shared->canvas->window;
        const auto edge=[dpi](float logical,int extent) {
            // Rev truncates its logical client size at fractional DPI. Keep
            // client edges on the actual framebuffer boundary, including the
            // physical row or column lost by that truncation.
            if(extent>0 && logical==static_cast<float>(static_cast<int>(extent/dpi)))
                return static_cast<float>(extent);
            return std::round(logical*dpi);
        };
        const int client_width=window?window->size.w:0,client_height=window?window->size.h:0;
        const float left=edge(area.x,client_width),top=edge(area.y,client_height);
        return {left,top,std::max(0.0f,edge(area.x+area.w,client_width)-left),
            std::max(0.0f,edge(area.y+area.h,client_height)-top)};
    }
    unsigned sample_width() const {
        return static_cast<unsigned>(pixel_rect().w);
    }
    unsigned sample_height() const {
        return static_cast<unsigned>(pixel_rect().h);
    }
    void computePrimitives(re::Event& e) override {
        re::Box::computePrimitives(e);
        const float dpi=scale();
        const auto pixels=pixel_rect();
        const unsigned w=static_cast<unsigned>(pixels.w),h=static_cast<unsigned>(pixels.h);
        if(w!=width||h!=height)cancel_sweep();
        // Use the same snapped bounds for upload and drawing so each source
        // sample covers exactly one physical pixel.
        video->data->rect={pixels.x/dpi,pixels.y/dpi,pixels.w/dpi,pixels.h/dpi};video->data->opacity=1;
        if(!w||!h) {video->data->opacity=0;width=height=0;needs_upload=true;return;}
        if(!needs_upload && width==w && height==h) return;
        BitmapImage image(w,h);
        snapshot.paint(full_bitmap_request(w,h,false,true),[&](unsigned x,unsigned y,PixelBlock pixels){image.blit(x,y,pixels);},color);
        // RGB is opaque: Gray8's alpha swizzle in Rev's glyph texture path must
        // never make a low-intensity plot sample translucent.
        const auto& bytes=image.pixels();
        if(!video->texture || video->texture->width!=w || video->texture->height!=h) {
            // Construct before replacing the live resource. If allocation or
            // painting fails, the old frame and pending upload remain valid.
            auto* replacement=new Rev::Graphics::Texture(shared->canvas->context,{
                .data=const_cast<unsigned char*>(bytes.data()),.width=w,.height=h,.channels=3,
                .filter=Rev::Graphics::Texture::Filter::Nearest});
            delete video->texture;video->texture=replacement;
        } else video->texture->update(bytes.data());
        width=w;height=h;needs_upload=false;
    }
    void draw(re::Event& e) override {re::Box::draw(e);video->draw();}
};

struct ChoiceView : re::Dropdown {
    ChoiceView(re::Element* parent,Params params,StyleList styles={})
        :re::Dropdown(parent,std::move(params),std::move(styles)) {
        dropdown->styles.add(&theme::rev_disabled_control);
        for(auto* text:{label,dropdownText})text->styles.add(&theme::rev_disabled_text);
        dropdownArrow->styles.add(&theme::rev_disabled_text);
    }
    std::string display_text;
    std::vector<ui::Option> option_presentations;
    ui::TextTone selected_tone=ui::TextTone::normal;
    int font_size=13;
    void computeChildren(re::Event& event) override {
        re::Dropdown::computeChildren(event);
        if(!display_text.empty())dropdownText->content=display_text;
        dropdownText->style->text.size=Px(font_size);
        const auto foreground=[](ui::TextTone tone,bool enabled) {
            return theme::rev_color(theme::choice_text_rgb(tone,theme::rev_color_enabled,enabled));
        };
        // Children are computed before Rev resolves inherited flags this frame.
        // Match its disabled cascade from current intent, including overlays.
        const auto enabled=[](const re::Element* element) {
            while(element) {
                if(element->targetFlags.disabled)return false;
                if(element->parent==element)break;
                element=element->parent;
            }
            return true;
        };
        dropdownText->style->text.color=foreground(selected_tone,enabled(dropdownText));
        for(std::size_t i=0;i<options.size();++i) {
            options[i]->style->text.size=Px(font_size);
            const auto tone=i<option_presentations.size()?option_presentations[i].text_tone:ui::TextTone::normal;
            options[i]->style->text.color=foreground(tone,enabled(options[i]));
        }
    }
};

struct ListView : theme::RevBox {
    struct RecordRow {
        re::Button* button=nullptr;
        std::vector<re::Text*> cells;
        const ui::Record* record=nullptr;
        int intrinsic_width=1;
        bool measure_dirty=true,geometry_dirty=true;
    };
    std::map<std::string,RecordRow> rows;
    ui::RecordReconciliation records;
    std::function<void(std::string)> select,activate;
    re::Text* empty=nullptr;
    bool color,follow_tail,reveal_selection,restore_scroll=false,measure_pending=false;
    ui::RecordScroll scroll,horizontal_scroll;
    ui::RecordInteractions interactions;
    int row_height,width=1,height=1,content_width=1;
    float measured_scale=0;
    ListView(re::Element* parent,const ui::Control& control,bool colored)
        :theme::RevBox(parent,{&column}),color(colored),follow_tail(control.follow_tail),reveal_selection(control.reveal_selection),interactions(control.activate_on_select),row_height(control.list_row_height) {
        style->overflow=Overflow::Hide;style->scroll=Scroll::Both;
        style->border={.color=theme::rev_color(theme::WidgetRole::border),.radius=0_px,.width=1_px};
        empty=new theme::RevText(this,control.empty_text,{&smallText});
        empty->style->text.size=Px(control.font_size);
    }
    void configure(const ui::Control& control) {
        const bool geometry=row_height!=control.list_row_height;
        if(geometry)capture_scroll();
        row_height=control.list_row_height;follow_tail=control.follow_tail;reveal_selection=control.reveal_selection;
        interactions.configure(control.activate_on_select);
        empty->content=control.empty_text;empty->style->text.size=Px(control.font_size);
        if(geometry) {
            for(auto& [id,row]:rows)row.geometry_dirty=true;
            layout_rows();restore_scroll=true;shared->layoutDirty=true;
        }
    }
    bool hidden_page() {
        for(auto* ancestor=static_cast<re::Element*>(this);ancestor;ancestor=ancestor->parent) {
            if(ancestor->resolved.hidden||ancestor->style->visibility==Visibility::Hidden)return true;
            if(ancestor==ancestor->parent)break;
        }
        return false;
    }
    bool at_tail() {
        if(hidden_page()||restore_scroll)return scroll.at_tail();
        // Native hidden pages have no resolved inner height. These rows have
        // declared fixed extents, so retain their tail semantics while hidden.
        return ui::RecordScroll::at_tail(resolved.scroll.y,maximum_scroll());
    }
    double maximum_scroll() const {
        return std::max(0.0,static_cast<double>(records.size())*row_height-height);
    }
    void capture_scroll() {
        if(!hidden_page()&&!restore_scroll) {
            scroll.capture(resolved.scroll.y,maximum_scroll());
            horizontal_scroll.capture(resolved.scroll.x,std::max(0,content_width-width));
        }
    }
    void computePrimitives(re::Event& event) override {
        if(measure_pending)layout_rows();
        if(!hidden_page()) {
            if(restore_scroll) {
                const float extent=static_cast<float>(records.size()*static_cast<std::size_t>(row_height));
                if(std::abs(layout.rect.h-extent)>1||resolved.getInner(Axis::Vertical)<1) {
                    shared->layoutDirty=true;refresh(event);re::Box::computePrimitives(event);return;
                }
                resolved.scroll.y=static_cast<float>(scroll.target(maximum_scroll(),follow_tail));
                resolved.scroll.x=static_cast<float>(horizontal_scroll.target(std::max(0,content_width-width),false));
                restore_scroll=false;shared->layoutDirty=true;refresh(event);
            } else capture_scroll();
        }
        re::Box::computePrimitives(event);
    }
    void mouseWheel(re::Event& event) override {
        const auto wheel=event.mouse.wheel;
        if(event.keyboard.shift&&wheel.x==0) {event.mouse.wheel.x=wheel.y;event.mouse.wheel.y=0;}
        re::Box::mouseWheel(event);event.mouse.wheel=wheel;
    }
    void retain_for_page_change() {
        capture_scroll();
        restore_scroll=true;
    }
    void resize_content(int w,int h) {
        capture_scroll();restore_scroll=restore_scroll||hidden_page();width=w;height=h;
        place(empty,ui::empty_record_rect(w,h));
        layout_rows();
        resolved.scroll.y=static_cast<float>(scroll.target(maximum_scroll(),follow_tail));
    }
    re::Button* navigate(re::Element* current,int direction) {
        const auto& order=records.order();
        const auto found=std::find_if(order.begin(),order.end(),[&](const auto& id){return rows.at(id).button==current;});
        const auto action=interactions.key(found==order.end()?std::string_view{}:*found,direction<0?ui::RecordKey::up:ui::RecordKey::down);
        if(!dispatch(action))return nullptr;
        const double top=static_cast<double>(action.index)*row_height;
        resolved.scroll.y=static_cast<float>(ui::RecordScroll::reveal(resolved.scroll.y,top,row_height,resolved.getInner(Axis::Vertical),maximum_scroll()));
        shared->layoutDirty=true;return rows.at(action.id).button;
    }
    bool dispatch(const ui::RecordInteraction& action) {
        return action.dispatch([this](const auto& id){if(select)select(id);},[this](const auto& id){if(activate)activate(id);});
    }
    void layout_cells(RecordRow& row) {
        row.button->style->size={Px(content_width),Px(row_height)};
        for(std::size_t i=0;i<row.cells.size();++i) {
            const auto& cell=row.record->cells[i];
            place(row.cells[i],ui::record_cell_rect(cell,content_width));
        }
    }
    void layout_rows() {
        int measured=std::max(1,width);measure_pending=false;
        const auto scale=shared->canvas->details.scale;
        for(auto& [id,row]:rows) {
            if(measured_scale!=scale)row.measure_dirty=true;
            if(row.measure_dirty) {
                row.measure_dirty=false;
                row.intrinsic_width=ui::record_content_width(*row.record,1,[&](const auto&,std::size_t index) {
                    auto* text=row.cells[index];
                    if(shared->event&&(!text->font||text->strContent!=text->content.get()||text->dirty.style||text->style->dirty||text->styles.dirty||measured_scale!=scale))text->resolveStyle(*shared->event);
                    if(!text->font) {row.measure_dirty=true;measure_pending=true;return 0.0f;}
                    text->layoutText();return text->width;
                });
            }
            measured=std::max(measured,row.intrinsic_width);
        }
        measured_scale=scale;
        const bool resized=measured!=content_width;
        if(resized||measure_pending)shared->layoutDirty=true;
        content_width=measured;
        // A changing pending row must not invalidate every settled native text
        // primitive. Remeasure only changed rows; place all rows only when the
        // shared horizontal extent actually changes.
        for(auto& [id,row]:rows)if(resized||row.geometry_dirty) {layout_cells(row);row.geometry_dirty=false;}
        resolved.scroll.x=static_cast<float>(horizontal_scroll.target(std::max(0,content_width-width),false));
    }
    void apply(const ui::FieldState& state) {
        capture_scroll();restore_scroll=restore_scroll||hidden_page();
        const auto changes=records.apply(state);interactions.apply(state);
        for(const auto& id:changes.removed) {delete rows.at(id).button;rows.erase(id);}
        for(const auto& id:changes.added) {
            auto& row=rows[id];row.record=&records.record(id);
            row.button=new theme::RevButton(this,re::Button::Params::Secondary(""));
            row.button->labelText->style->visibility=Visibility::Hidden;
            row.button->tabStop=true;row.button->style->padding={0_px,0_px,0_px,0_px};
            row.button->style->margin={0_px,0_px,0_px,0_px};row.button->style->border.width=0_px;
            row.button->onClick([this,id](re::Event& event){
                const auto action=event.keyboard.enter?interactions.key(id,ui::RecordKey::enter):
                    event.keyboard.space?interactions.key(id,ui::RecordKey::space):
                    interactions.pointer(id,event.mouse.pos.x,event.mouse.pos.y);
                dispatch(action);
            });
        }
        const auto update_row=[&](const std::string& id) {
            auto& row=rows.at(id);const auto& record=records.record(id);
            row.measure_dirty=row.geometry_dirty=true;
            while(row.cells.size()>record.cells.size()) {delete row.cells.back();row.cells.pop_back();}
            while(row.cells.size()<record.cells.size()) {
                auto* text=new theme::RevText(row.button,"",{&theme::rev_disabled_text});
                text->style->overflow=Overflow::Hide;
                text->style->scroll=Scroll::None;row.cells.push_back(text);
            }
            for(std::size_t i=0;i<record.cells.size();++i) {
                const auto& cell=record.cells[i];auto* text=row.cells[i];text->content=cell.text;
                text->style->text.size=Px(cell.font_size);text->style->text.weight=cell.bold?700:400;
                text->style->text.wrap=cell.wrap?Wrap::BreakWord:Wrap::False;
                const auto foreground=theme::text_rgb(cell.tone,color,record.enabled);
                text->style->text.color=theme::rev_color(foreground);
            }
        };
        for(const auto& id:changes.added)update_row(id);
        for(const auto& id:changes.updated)update_row(id);
        std::vector<re::Element*> children_order{empty};
        for(const auto& id:records.order()) {
            auto& row=rows.at(id);row.button->setDisabled(!records.enabled(id));
            if(records.selected(id))row.button->styles.add(&selectedStyle);else row.button->styles.remove(&selectedStyle);
            children_order.push_back(row.button);
        }
        // Reuse and reorder widgets by record identity so selection, focus and
        // the list's shared horizontal scroll survive snapshot replacement.
        children=std::move(children_order);
        if(changes.content())layout_rows();
        empty->style->visibility=records.empty()?Visibility::Visible:Visibility::Hidden;
        const auto maximum=maximum_scroll();
        const auto target=scroll.target(maximum,follow_tail);
        const auto selected_target=reveal_selection?scroll.target_selection(state,target,row_height,height,maximum):target;
        if(selected_target!=target)scroll.capture(selected_target,maximum);
        resolved.scroll.y=static_cast<float>(selected_target);
        if(changes.content()||changes.order||selected_target!=target)shared->layoutDirty=true;
    }
};

class ScrollbarView : public theme::RevBox {
public:
    ScrollbarView(re::Element* parent,bool has_end_arrow,bool horizontal=false)
        :theme::RevBox(parent,{&column}),horizontal_(horizontal) {
        using Role=theme::WidgetRole;
        style->background.color=theme::rev_color(Role::canvas);
        style->border.color=theme::rev_color(Role::border);
        style->border.width=1_px;
        handle_=new theme::RevBox(this,{&column});
        handle_->style->background.color=theme::rev_color(Role::secondary_text);
        if(has_end_arrow&&!horizontal_) {
            arrow_=new theme::RevButton(this,re::Button::Params::Secondary("▼"));
            arrow_->style->padding={0_px,0_px,0_px,0_px};
            arrow_->tabStop=false;
            arrow_->onClick([this](re::Event& event) {
                if(!input_allowed()||!end_clicked)return;
                grab_offset_.reset();
                end_clicked();
                state_.position=state_.maximum;
                update_thumb();
                event.propagate=false;
                refresh(event);
            });
        }
        tabStop=true;
        onGainFocus([this](re::Event&){dirty.style=true;});
        onLoseFocus([this](re::Event&){
            dirty.style=true;
            if(grab_offset_) {
                grab_offset_.reset();
                if(changed)changed(state_.position,false);
            }
        });
        onMouseDown([this](re::Event& event) {
            if(!event.mouse.lb||!input_allowed())return;
            const auto along=coordinate(event);
            if(arrow_rect_.h&&along>=arrow_rect_.y)return;
            const auto offset=along-inset-thumb_.offset;
            const bool grabbed=offset>=0&&offset<thumb_.length;
            grab_offset_=grabbed?offset:thumb_.length/2.0;
            // Pressing the thumb must not quantize seconds to whole pixels.
            send(event,grabbed?state_.position:pointer_position(along),true);
        });
        onDrag([this](re::Event& event) {
            if(grab_offset_&&event.mouse.lb&&input_allowed())
                send(event,pointer_position(coordinate(event)),true);
        });
        onMouseUp([this](re::Event& event) {
            if(grab_offset_&&!event.mouse.lb) {
                grab_offset_.reset();
                send(event,state_.position,false);
            }
        });
    }
    std::function<void(int,bool)> changed;
    std::function<bool()> input_allowed;
    std::function<void()> end_clicked;
    int wheel_rows=1;
    void resize_track(int width,int height) {
        width_=width;height_=height;
        update_thumb();
    }
    void apply(const ui::ScrollPosition& state) {
        state_=state;
        update_thumb();
    }
    void resolveStyle(re::Event& event) override {
        theme::RevBox::resolveStyle(event);
        if(targetFlags.focus&&!resolved.disabled)resolved.style.border.color=theme::rev_color(theme::WidgetRole::focus);
    }
    void mouseWheel(re::Event& event) override {
        const auto& wheel=event.mouse.wheel;
        const float detents=(horizontal_&&wheel.x!=0?wheel.x:wheel.y)/120.0f;
        if(input_allowed()&&detents!=0) {
            if(grab_offset_) {event.propagate=false;return;}
            const int rows=std::max(1,static_cast<int>(std::lround(std::abs(detents))));
            send(event,state_.position+(detents<0?rows:-rows)*wheel_rows,false);
        }
    }
    void keyDown(re::Event& event) override {
        if(!targetFlags.focus||!input_allowed()||grab_offset_)return;
        int position=state_.position;
        if(horizontal_?event.keyboard.arrows.left:event.keyboard.arrows.up)--position;
        else if(horizontal_?event.keyboard.arrows.right:event.keyboard.arrows.down)++position;
        else if(event.keyboard.key=="pageup")position-=state_.page;
        else if(event.keyboard.key=="pagedown")position+=state_.page;
        else if(event.keyboard.key=="home")position=0;
        else if(event.keyboard.key=="end")position=state_.maximum;
        else return;
        send(event,position,false);
    }
private:
    const bool horizontal_;
    re::Box* handle_=nullptr;
    theme::RevButton* arrow_=nullptr;
    ui::ScrollbarLayout thumb_{};
    ui::Rect thumb_rect_{},arrow_rect_{};
    ui::ScrollPosition state_{};
    std::optional<double> grab_offset_;
    int width_=0,height_=0;
    static constexpr int inset=2;

    double coordinate(const re::Event& event) const {
        return horizontal_?static_cast<double>(event.mouse.pos.x)-rect.x:
                           static_cast<double>(event.mouse.pos.y)-rect.y;
    }
    int pointer_position(double along) const {
        if(!thumb_.travel)return state_.position;
        return thumb_.position_at(static_cast<int>(std::lround(along-*grab_offset_-inset)),state_.maximum);
    }
    void update_thumb() {
        const auto arrow_bounds=ui::scrollbar_end_arrow({0,0,width_,height_},arrow_!=nullptr);
        if(arrow_&&arrow_bounds!=arrow_rect_) {
            arrow_rect_=arrow_bounds;
            place(arrow_,arrow_rect_);
            if(shared)shared->layoutDirty=true;
        }
        const int extent=horizontal_?width_:height_-arrow_rect_.h;
        thumb_=ui::scrollbar_layout(extent-2*inset,10,state_);
        const int span=std::max(0,(horizontal_?height_:width_)-2*inset);
        const ui::Rect thumb=horizontal_?ui::Rect{inset+thumb_.offset,inset,thumb_.length,span}:
                                         ui::Rect{inset,inset+thumb_.offset,span,thumb_.length};
        if(thumb==thumb_rect_)return;
        thumb_rect_=thumb;
        place(handle_,thumb);
        if(shared)shared->layoutDirty=true;
    }
    void send(re::Event& event,int position,bool dragging) {
        state_.position=std::clamp(position,0,state_.maximum);
        update_thumb();
        if(changed)changed(state_.position,dragging);
        event.propagate=false;
        refresh(event);
    }
};

struct Binding {
    const ui::Control& control;
    re::Element* element=nullptr;
    re::Text* label=nullptr;
    re::Text* caption=nullptr;
    Editor* editor=nullptr;
    ChoiceView* suggestions=nullptr;
    ChoiceView* choice=nullptr;
    re::Checkbox* toggle=nullptr;
    re::Button* button=nullptr;
    ListView* list=nullptr;
    BitmapView* bitmap=nullptr;
    ScrollbarView* scrollbar=nullptr;
    ChoiceView* menu=nullptr;
    std::vector<const ui::Control*> menu_items;
    BindingState presentation;
};

struct OverlayView {
    std::shared_ptr<const ui::OverlayDefinition> definition;
    std::shared_ptr<bool> alive=std::make_shared<bool>(true);
    std::unique_ptr<theme::RevBox> element;
    std::vector<Binding> bindings;
    ~OverlayView() {*alive=false;}
};

class DetachedMonitor final : public Rev::Window {
    Application& application;
    DetachedMonitorPresentation presentation;
    BitmapView* plot=nullptr;
    ScrollbarView* history=nullptr;
    re::Text* heading=nullptr;
    re::Text* caption=nullptr;
    Editor* readout=nullptr;
    re::Button* quarantine=nullptr;
public:
    DetachedMonitor(std::vector<void*>& windows,Application& app,RevPlatform& platform,
            DetachedMonitorPresentation descriptor,bool color)
        :Rev::Window(windows,{.name=descriptor.title,.size={720,560,{440,320},{0,0}}}),
         application(app),presentation(std::move(descriptor)) {
        if(details.scale!=1) {
            window->setSize(static_cast<int>(std::ceil(720*details.scale)),static_cast<int>(std::ceil(560*details.scale)));
            Rev::Window::onResize(window->size.w,window->size.h);
        }
        setMinimumSize(440,320);
        style->background.color=theme::rev_color(theme::WidgetRole::canvas);
        heading=new theme::RevText(this,presentation.readout_label,{&plainText});
        readout=new Editor(this,false,4096,platform);
        readout->editable=false;readout->read_only=true;
        readout->error=[this](std::string error){application.report_error(std::move(error));};
        quarantine=new theme::RevButton(this,re::Button::Params::Secondary(presentation.quarantine_label));
        quarantine->tabStop=true;
        quarantine->onClick([this](re::Event&){application.detached_monitor_quarantine();});
        plot=new BitmapView(this,color,[this]{return details.scale;});
        history=new ScrollbarView(this,false);
        history->input_allowed=[this]{return !application.closing()&&application.detached_monitor().has_value();};
        history->wheel_rows=ui::legacy_waterfall_wheel_rows;
        history->changed=[this](int position,bool dragging){application.seek_detached_monitor(position,dragging);};
        plot->pointer=[this](unsigned x,unsigned y,unsigned width,unsigned height,bool click,std::uint64_t revision,bool dragging,bool right,BitmapPhase phase) {
            application.bitmap_pointer(presentation.plot,x,y,width,height,click,revision,true,dragging,right,phase);
        };
        plot->onMouseWheel([this](re::Event& event) {
            if(event.mouse.wheel.y) {
                const int detents=std::max(1,static_cast<int>(std::lround(std::abs(event.mouse.wheel.y)/120.0f)));
                application.scroll_detached_monitor(event.mouse.wheel.y>0?detents:-detents);
                event.propagate=false;
            }
        });
        caption=new theme::RevText(this,"",{&smallText});
        layout_monitor();apply(presentation);show();refresh(event);
    }
    void layout_monitor() {
        if(!plot)return;
        constexpr int margin=12,gap=8,field=30,label=22;
        const int width=details.size.width,height=details.size.height,button=std::min(210,(width-3*margin)/2);
        place(heading,{margin,margin,width-2*margin,label});
        place(readout,{margin,margin+label,width-3*margin-button,field});
        place(quarantine,{width-margin-button,margin+label,button,field});
        const int top=margin+label+field+gap;
        const int plot_height=std::max(1,height-top-label-margin);
        place(plot,{margin,top,std::max(1,width-2*margin-ui::page_scrollbar_width-gap),plot_height});
        place(history,{width-margin-ui::page_scrollbar_width,top,ui::page_scrollbar_width,plot_height});
        history->resize_track(ui::page_scrollbar_width,plot_height);
        place(caption,{margin,height-label-margin,width-2*margin,label});
        shared->layoutDirty=true;
    }
    void apply(const DetachedMonitorPresentation& descriptor) {
        if(presentation.open_request!=descriptor.open_request)show();
        presentation=descriptor;setTitle(presentation.title);
        history->apply(presentation.history);
        heading->content=presentation.readout_label;
        quarantine->labelText->content=presentation.quarantine_label;
        quarantine->setDisabled(!presentation.quarantine_enabled||application.closing());
        if(presentation.readout!=ui::Field::count) {
            const auto& state=application.field(presentation.readout);
            readout->apply(state.text,state.text_cursor_end_revision,state.text_history_revision);
        }
        const auto next=application.bitmap(presentation.plot,plot->sample_width(),plot->sample_height(),true);
        if(next.revision!=plot->revision)plot->set(next.source,next.revision);
        caption->content=next.caption;
        caption->style->text.color=theme::rev_color(theme::text_rgb(next.caption_tone,theme::rev_color_enabled,true));
        refresh(event);
    }
    void onResize(int width,int height) override {Rev::Window::onResize(width,height);layout_monitor();}
    void onScale(float scale) override {Rev::Window::onScale(scale);setMinimumSize(440,320);layout_monitor();}
    void onClose(bool& reject) override {reject=true;application.close_detached_monitor();}
};

class RevApp : public Rev::Window {
public:
    Application application;
    RevPlatform platform;
    Launch& launch;
    std::map<ui::Page,re::Box*> pages;
    std::map<ui::Page,re::Box*> page_extents;
    re::Box* surface=nullptr;
    re::Box* navigation=nullptr;
    re::Text* help_text=nullptr;
    ui::TooltipTiming help_timing;
    // Keep the hover even when this control currently has no help. A
    // disabled reason can appear or disappear without any pointer motion.
    re::Element* help_target=nullptr;
    re::Element* help_owner=nullptr;
    bool popup_was_open=false;
    std::map<ui::Page,re::Button*> tabs;
    std::optional<ui::Page> displayed_page;
    std::map<ui::Page,RevDocumentView*> documents;
    std::vector<Binding> bindings;
    struct DocumentControlHost;
    std::shared_ptr<bool> document_registry_alive=std::make_shared<bool>(true);
    std::vector<DocumentControlHost*> document_control_bindings;
    std::span<const ui::Control> declarations;
    std::function<void(ui::Command)> command_observer;
    struct HeldAction {ui::Control control;re::Element* button;bool keyboard;};
    std::optional<HeldAction> held_action;
    void release_action() {
        if(!held_action)return;
        const auto control=held_action->control;
        held_action.reset();application.press(control,false);
    }
    void hold_action(const ui::Control& control,re::Element* button,bool keyboard) {
        if(held_action||!allows_input(button))return;
        held_action=HeldAction{control,button,keyboard};application.press(control,true);
    }
    std::unique_ptr<OverlayView> overlay_view;
    std::vector<std::unique_ptr<OverlayView>> retired_overlays;
    re::Element* overlay_previous_focus=nullptr;
    unsigned native_callback_depth=0;
    struct NativeCallback {
        unsigned& depth;
        explicit NativeCallback(unsigned& value):depth(value){++depth;}
        ~NativeCallback(){--depth;}
    };
    template<class Function> auto callback(std::shared_ptr<const ui::OverlayDefinition> lifetime,
            std::shared_ptr<bool> alive,Function function) {
        return [this,lifetime=std::move(lifetime),alive=std::move(alive),function=std::move(function)](auto&&... args) mutable
                ->std::invoke_result_t<Function&,decltype(args)...> {
            using Result=std::invoke_result_t<Function&,decltype(args)...>;
            if(alive&&!*alive) {if constexpr(std::is_void_v<Result>)return;else return Result{};}
            NativeCallback guard(native_callback_depth);
            return function(std::forward<decltype(args)>(args)...);
        };
    }
    struct DocumentControlHost final : RevDocumentControl {
        RevApp& app;
        ui::Control control;
        std::array<std::string,4> text;
        std::vector<Binding> bindings;
        std::shared_ptr<bool> alive=std::make_shared<bool>(true);
        std::weak_ptr<bool> registry_alive;
        std::unique_ptr<theme::RevBox> root;
        DocumentControlHost(RevApp& owner,re::Element* parent,const ui::Control& declaration)
            :app(owner),control(declaration),registry_alive(owner.document_registry_alive),
             root(std::make_unique<theme::RevBox>(parent)) {
            retain(declaration);
            root->style->overflow=Overflow::Hide;root->style->zIndex=1;
            app.create_controls(std::span(&control,1),bindings,root.get(),{},alive);
            app.document_control_bindings.push_back(this);
        }
        ~DocumentControlHost() override {
            *alive=false;
            if(const auto registry=registry_alive.lock();registry&&*registry) {
                for(auto& binding:bindings)if(app.help_target==binding.element)app.hide_help(true);
                std::erase(app.document_control_bindings,this);
            }
        }
        re::Element* element() const override {return root.get();}
        bool busy() const override {return app.native_callback_depth!=0;}
        void retain(const ui::Control& declaration) {
            // A retained document can refer back to this host's control text.
            // Snapshot aliases before writes and keep unchanged buffers alive.
            const std::array<std::string,4> incoming{
                declaration.label,declaration.menu_label,declaration.help,declaration.empty_text};
            for(std::size_t i=0;i<text.size();++i)
                if(text[i]!=incoming[i])text[i]=incoming[i];
            control=declaration;control.label=text[0].c_str();control.menu_label=text[1].c_str();
            control.help=text[2].c_str();control.empty_text=text[3].c_str();
        }
        void apply(const ui::Control& declaration,const ui::DocumentPresentation::Placement& placement,float document_y) override {
            retain(declaration);
            const auto& clip=placement.clip;const auto& absolute=placement.absolute;
            place(root.get(),{clip.x,clip.y,clip.width,clip.height});
            root->style->visibility=placement.allocated?Visibility::Visible:Visibility::Hidden;
            root->setDisabled(!placement.enabled);
            const auto state=app.application.control(control);
            const auto geometry=ui::document_control_layout(control,state.state,
                {absolute.x-clip.x,absolute.y-clip.y,absolute.width,absolute.height});
            app.apply_controls(bindings,std::span(&control,1),&geometry);
            app.layout_controls(bindings,std::span(&control,1),&geometry,
                {static_cast<int>(std::round(root->parent->rect.x))+clip.x,
                 static_cast<int>(std::round(document_y))+clip.y,0,0});
            const auto visible=[&](ui::Rect box) {
                return box.w>0&&box.h>0&&box.x<clip.width&&box.y<clip.height&&
                    static_cast<long long>(box.x)+box.w>0&&static_cast<long long>(box.y)+box.h>0;
            };
            *alive=placement.enabled&&state.visible&&state.enabled&&
                (visible(geometry.widget)||(geometry.has_suggestions&&visible(geometry.suggestions)));
            for(auto& binding:bindings) {
                const auto hide_clipped=[&](re::Element* widget,ui::Rect box) {
                    if(!widget)return;
                    widget->setDisabled(!state.enabled||!placement.enabled||!visible(box));
                    if(visible(box))return;
                    widget->style->visibility=Visibility::Hidden;
                    if(auto* focused=app.focused_control();descendant(focused,widget))app.focus_control(nullptr);
                };
                for(auto* widget:std::initializer_list<re::Element*>{binding.editor,binding.choice,binding.toggle,
                        binding.button,binding.list,binding.bitmap,binding.menu})hide_clipped(widget,geometry.widget);
                hide_clipped(binding.suggestions,geometry.suggestions);
                if(!placement.enabled)if(auto* focused=app.focused_control();descendant(focused,root.get()))app.focus_control(nullptr);
            }
            if(!*alive)close_popups();
        }
        static bool descendant(re::Element* element,re::Element* ancestor) {
            for(;element;element=element->parent) {
                if(element==ancestor)return true;
                if(element==element->parent)break;
            }
            return false;
        }
        void close_popups() {
            for(auto& binding:bindings)for(auto* choice:{binding.choice,binding.suggestions,binding.menu})
                if(choice)choice->closeMenu();
        }
        void hide() override {
            *alive=false;root->style->visibility=Visibility::Hidden;root->setDisabled(true);close_popups();
            if(auto* focused=app.focused_control();descendant(focused,root.get()))app.focus_control(nullptr);
            for(auto& binding:bindings)if(app.help_target==binding.element)app.hide_help(true);
        }
    };
    std::vector<void*>* group;
    std::unique_ptr<DetachedMonitor> monitor;
    ui::ServiceQueue services;
    re::Box* dialog=nullptr;
    re::Box* modal=nullptr;
    Editor* prompt=nullptr;
    re::Text *dialog_title_text=nullptr,*dialog_body_text=nullptr;
    re::Button *dialog_accept=nullptr,*dialog_cancel=nullptr;
    ui::ServiceDialogPresentation dialog_presentation;
    re::Element* previous_focus=nullptr;
    std::optional<ui::ServiceResult> dialog_result;
    bool service_probe=false;
    bool smoke_layout_pending=false;
    std::optional<WindowSizing> applied_window_sizing;
    DesktopLayoutState desktop_layout;
    RevApp(std::vector<void*>& windows,Launch options,std::span<const ui::Control> controls=ui::console_screen())
        :Rev::Window(windows,{.name=ui::window_title(),.size={initial_window_sizing(options).width,initial_window_sizing(options).height,
            {initial_window_sizing(options).min_width,initial_window_sizing(options).min_height},{0,0}}}),
         application(options),launch(application.launch),declarations(controls),group(&windows) {
#if defined(__linux__)
        // X11 otherwise sends synthetic release/press pairs during a held
        // key. Detectable repeat keeps those pairs from interrupting keying.
        if(Rev::NativeWindow::xDisplay) {
            int supported=0;
            XkbSetDetectableAutoRepeat(Rev::NativeWindow::xDisplay,1,&supported);
        }
#endif
        // Native sizes are physical pixels; the shared desktop dimensions are
        // logical units, just as in FLTK at a scaled display setting.
        if(details.scale!=1) {
            int x=0,y=0;window->getClientPos(x,y);
            const int center_x=x+window->size.w/2,center_y=y+window->size.h/2;
            const auto sizing=application.window_sizing();
            window->setSize(static_cast<int>(std::ceil(sizing.width*details.scale)),static_cast<int>(std::ceil(sizing.height*details.scale)));
            // Native creation centered the unscaled size. Center the final
            // physical size on that same display before showing the window.
            for(const auto& display:Rev::NativeWindow::getDisplays())
                if(center_x>=display.x && center_x<display.x+display.w && center_y>=display.y && center_y<display.y+display.h) {
                    setPos(display.x+std::max(0,(display.w-window->size.w)/2),display.y+std::max(0,(display.h-window->size.h)/2));break;
                }
            Rev::Window::onResize(window->size.w,window->size.h);
        }
        apply_window_sizing();
        style->layout={Axis::Vertical,Align::Start,Align::Start,Wrap::False};
        surface=new theme::RevBox(this,{&column});surface->style->size={100_pct,100_pct};
        surface->style->background.color=theme::rev_color(theme::WidgetRole::surface_fill);
        navigation=new theme::RevBox(surface,{&row});
        for(const auto& definition:ui::pages()) {
            auto* button=new theme::RevButton(navigation,re::Button::Params::Secondary(definition.title));tabs[definition.id]=button;
            button->onClick([this,id=definition.id](re::Event&){application.navigate(id);select_page(application.page());});button->tabStop=true;
            auto* page=new theme::RevBox(surface,{&column});pages[definition.id]=page;
            page->style->overflow=Overflow::Hide;
            page->style->scroll=definition.document||definition.scrollable?Scroll::Vertical:Scroll::None;
            if(definition.scrollable&&!definition.document) {
                // Rev scrolls in-flow children. Absolute controls must be
                // relative to this scrolling content box, not the viewport.
                auto* extent=new theme::RevBox(page,{&column});
                extent->style->background.color=theme::rev_color(theme::WidgetRole::surface_fill,0);
                page_extents[definition.id]=extent;
            }
            if(definition.document) {documents[definition.id]=new RevDocumentView(page,launch.color,
                [this](re::Element* parent,const BitmapSource& source)->re::Element* {
                    auto* view=new BitmapView(parent,launch.color,[this]{return details.scale;});view->set(source);return view;
                },[this](ui::Command command){dispatch(command);},
                [this](re::Element* parent,const ui::Control& control) {
                    return std::make_unique<DocumentControlHost>(*this,parent,control);
                });
                documents[definition.id]->style->padding={.left=Px(ui::document_side_padding),.right=Px(ui::document_side_padding),.top=Px(ui::document_top_padding),.bottom=Px(ui::document_bottom_padding)};
            }
        }
        help_text=new theme::RevText(this,"",{&smallText});
        help_text->style->text.color=theme::rev_color(theme::WidgetRole::foreground);
        help_text->style->visibility=Visibility::Hidden;help_text->style->zIndex=application.overlay_layers().tooltip_order;
        help_text->style->background.color=theme::rev_color(theme::WidgetRole::surface_fill);
        help_text->style->padding={Px(ui::tooltip_padding),Px(ui::tooltip_padding),Px(ui::tooltip_padding),Px(ui::tooltip_padding)};
        help_text->style->text.size=Px(ui::tooltip_font_size);help_text->style->overflow=Overflow::Hide;
        help_text->style->border={.color=theme::rev_color(theme::WidgetRole::border),.width=1_px};
        create_controls(declarations,bindings);
        select_page(launch.page);application.start();apply();layout_desktop();show();refresh(event);
    }
    ~RevApp() override {release_action();*document_registry_alive=false;monitor.reset();window->tryMakeContextCurrent();application.close();}
    void draw(re::Event& e) override {
        if(!native_callback_depth&&!retired_overlays.empty()) {
            retired_overlays.clear();shared->layoutDirty=true;
        }
        update_help();
        Rev::Window::draw(e);
        // The restored surface must resolve its visible style before the
        // ordinary focus checks can accept one of its retained descendants.
        if(!overlay_view&&overlay_previous_focus&&!dialog) {
            auto* previous=overlay_previous_focus;overlay_previous_focus=nullptr;focus_control(previous);
        }
        // Run once after a shared presentation reaches its normal native frame.
        // Resizes can queue this frame for the next event batch; forcing a
        // second draw in the polling loop would delay simulation measurements.
        if(smoke_layout_pending) {smoke_layout_pending=false;verify_layout();}
    }
    void onClose(bool& reject) override {reject=true;hide_help(true);application.close();}
    void onResize(int width,int height) override {
        Rev::Window::onResize(width,height);if(surface)layout_desktop();
    }
    void onScale(float scale) override {
        Rev::Window::onScale(scale);
        const auto sizing=application.window_sizing();
        Rev::Window::setMinimumSize(sizing.min_width,sizing.min_height);
    }
    bool allows_input(re::Element* target) const {
        for(auto* element=target;element;element=element->parent) {
            if(element->targetFlags.disabled || element->resolved.hidden || element->style->visibility==Visibility::Hidden)return false;
            if(element==this)break; // Rev's root window is its own parent.
        }
        return true;
    }
    re::Element* focused_control() const {
        re::Element* target=nullptr;
        std::function<void(re::Element*)> find=[&](re::Element* element) {
            if(element->targetFlags.focus && element->tabStop)target=element;
            for(auto* child:element->children)find(child);
        };
        for(auto* child:children)find(child);
        return target;
    }
    void focus_control(re::Element* target) {
        if(held_action&&held_action->button!=target)release_action();
        bool present=false;
        std::function<void(re::Element*)> clear=[&](re::Element* element) {
            present=present || element==target;
            element->targetFlags.focus=false;element->dirty.style=true;
            for(auto* child:element->children)clear(child);
        };
        clear(this);shared->focusedText=nullptr;
        // A received list may have changed while a prompt was open. Compare
        // pointers against the current tree before dereferencing saved focus.
        if(present && target && allows_input(target)) {
            auto* editor=dynamic_cast<Editor*>(target);
            shared->focusedText=editor;
            if(editor&&editor->editable&&!editor->read_only)
                application.release_keys();
            for(auto* element=target;element && element!=this;element=element->parent) {
                element->targetFlags.focus=true;element->dirty.style=true;
            }
        }
        refresh(event);
    }
    void mouseDown(re::Event& e) override {
        // Native pointer dispatch may clear the editor's focus before it
        // reaches the bitmap gesture. Retain it before that dispatch begins.
        NativeCallback guard(native_callback_depth);
        if(held_action)release_action();
        auto* previous=focused_control();Rev::Window::mouseDown(e);
        if(active_popup())application.release_keys();
        if(application.overlay()&&!overlay_view&&!overlay_previous_focus)overlay_previous_focus=previous;
    }
    void mouseUp(re::Event& e) override {
        if(held_action&&!held_action->keyboard)release_action();
        Rev::Window::mouseUp(e);
    }
    void keyUp(re::Event& e) override {
        if(key_stroke(e).key==ui::Key::space&&held_action&&held_action->keyboard)release_action();
        if(application.key_edge(key_stroke(e),false)) {e.propagate=false;return;}
        Rev::Window::keyUp(e);
    }
    void onDefocus() override {
        for(auto& b:bindings)if(b.bitmap)b.bitmap->cancel_sweep();
        release_action();application.release_keys();Rev::Window::onDefocus();
    }
    static ui::KeyStroke key_stroke(re::Event& e) {
        auto& keyboard=e.keyboard;
        auto key=ui::Key::other;
        // Rev retains the state of every held arrow. The textual key identifies
        // the actual edge, including a release while another arrow is down.
        if(!keyboard.key.empty()) {
            if(keyboard.key=="left")key=ui::Key::left;
            else if(keyboard.key=="right")key=ui::Key::right;
            else if(keyboard.key=="up")key=ui::Key::up;
            else if(keyboard.key=="down")key=ui::Key::down;
            else if(keyboard.key=="escape")key=ui::Key::escape;
            else if(keyboard.key=="enter")key=ui::Key::enter;
            else if(keyboard.key==" ")key=ui::Key::space;
            else if(keyboard.key=="tab")key=ui::Key::tab;
            else if(keyboard.key=="backspace")key=ui::Key::backspace;
            else if(keyboard.key=="delete")key=ui::Key::del;
        } else if(keyboard.escape)key=ui::Key::escape;
        else if(keyboard.enter)key=ui::Key::enter;
        else if(keyboard.space)key=ui::Key::space;
        else if(keyboard.tab)key=ui::Key::tab;
        else if(keyboard.arrows.left)key=ui::Key::left;
        else if(keyboard.arrows.right)key=ui::Key::right;
        else if(keyboard.arrows.up)key=ui::Key::up;
        else if(keyboard.arrows.down)key=ui::Key::down;
        else if(keyboard.backspace)key=ui::Key::backspace;
        else if(keyboard.del)key=ui::Key::del;
        return {key,static_cast<bool>(keyboard.ctrl),static_cast<bool>(keyboard.shift),static_cast<bool>(keyboard.alt)};
    }
    std::vector<std::span<Binding>> binding_sets() {
        std::vector<std::span<Binding>> result{std::span<Binding>(bindings)};
        if(overlay_view)result.emplace_back(overlay_view->bindings);
        for(auto* host:document_control_bindings)result.emplace_back(host->bindings);
        return result;
    }
    ChoiceView* active_popup() {
        for(auto set:binding_sets())for(auto& binding:set)
            for(auto* popup:{binding.choice,binding.suggestions,binding.menu})
                if(popup&&popup->open&&allows_input(popup))return popup;
        return nullptr;
    }
    void textInput(re::Event& e) override {
        NativeCallback guard(native_callback_depth);
        const bool popup_active=active_popup()!=nullptr;
        if(ui::overlay_key_action(application.overlay().get(),{ui::Key::other},dialog!=nullptr,popup_active).consumed||popup_active) {
            e.propagate=false;return;
        }
        Rev::Window::textInput(e);
    }
    void keyDown(re::Event& e) override {
        NativeCallback guard(native_callback_depth);
        auto* popup=active_popup();
        if(application.overlay_key(key_stroke(e),dialog!=nullptr,popup!=nullptr)) {e.propagate=false;return;}
        if(popup) {popup->keyDown(e);e.propagate=false;return;}
        if(dialog && e.keyboard.escape) {
            if(const auto* request=services.current())dialog_result=ui::ServiceResult{request->id,true,{},{}};
            e.propagate=false;return;
        }
        auto* editor=dynamic_cast<Editor*>(focused_control());
        const bool editing=editor&&editor->editable&&!editor->read_only&&allows_input(editor);
        if(!dialog && !editing && application.key_edge(key_stroke(e),true)) {e.propagate=false;return;}
        if(e.keyboard.tab) {
            std::vector<re::Element*> stops;
            std::function<void(re::Element*)> collect=[&](re::Element* element) {
                if(!allows_input(element)) return;
                if(element->tabStop) stops.push_back(element);
                if(auto* document=dynamic_cast<RevDocumentView*>(element)) {
                    for(auto* child:document->tab_elements())collect(child);
                    return;
                }
                for(auto* child:element->children)collect(child);
            };
            collect(dialog?static_cast<re::Element*>(dialog):static_cast<re::Element*>(this));
            if(!stops.empty()) {
                auto found=std::find_if(stops.begin(),stops.end(),[](auto* element){return element->targetFlags.focus;});
                std::size_t index=found==stops.end()?(e.keyboard.shift?stops.size()-1:0):
                    (static_cast<std::size_t>(found-stops.begin())+(e.keyboard.shift?stops.size()-1:1))%stops.size();
                auto* target=stops[index];focus_control(target);
                // Reveal the focused control inside every containing scroll pane.
                for(auto* element=target->parent;element && element!=this;element=element->parent) {
                    if(element->resolved.style.scroll==Scroll::Vertical || element->resolved.style.scroll==Scroll::Both) {
                        if(target->rect.y<element->rect.y)element->resolved.scroll.y-=element->rect.y-target->rect.y;
                        else if(target->rect.y+target->rect.h>element->rect.y+element->rect.h)element->resolved.scroll.y+=target->rect.y+target->rect.h-element->rect.y-element->rect.h;
                    }
                }
                shared->layoutDirty=true;refresh(e);
            }
            e.propagate=false;return;
        }
        for(auto* element:topDown)if(element->targetFlags.focus && element->tabStop && !allows_input(element)) {
            focus_control(dialog?prompt:nullptr);break;
        }
        // Rev's Button invokes click on every key. The adapter limits activation
        // to the ordinary button keys while editors/dropdowns retain their keys.
        for(auto* element:topDown) if(element->targetFlags.focus && element->tabStop && allows_input(element) && dynamic_cast<re::Button*>(element)) {
            if(auto* list=dynamic_cast<ListView*>(element->parent);list&&(e.keyboard.arrows.up||e.keyboard.arrows.down)) {
                if(auto* target=list->navigate(element,e.keyboard.arrows.up?-1:1))focus_control(target);
            } else {
                const ui::Control* momentary=nullptr;
                for(auto set:binding_sets())for(auto& binding:set)
                    if(binding.button==element&&binding.control.release!=ui::Command::none)momentary=&binding.control;
                if(momentary) {
                    if(e.keyboard.space&&!e.keyboard.ctrl&&!e.keyboard.alt&&!e.keyboard.shift)
                        hold_action(*momentary,element,true);
                } else if(e.keyboard.enter || e.keyboard.space)element->click(e);
            }
            e.propagate=false;return;
        }
        for(auto set:binding_sets())for(auto& binding:set)if(binding.toggle && binding.toggle->checkbox->targetFlags.focus && allows_input(binding.toggle->checkbox) && (e.keyboard.enter || e.keyboard.space)) {
            if(application.control(binding.control).enabled)binding.toggle->checkbox->click(e);
            e.propagate=false;return;
        }
        Rev::Window::keyDown(e);
    }
    void select_page(ui::Page page) {
        application.select_page(page);page=application.page();if(displayed_page&&*displayed_page==page)return;
        hide_help(true);
        if(displayed_page)for(auto& binding:bindings)
            if(binding.list&&!binding.control.persistent&&binding.control.page==*displayed_page)binding.list->retain_for_page_change();
        displayed_page=page;
        for(const auto& [id,body]:pages) {body->style->visibility=id==page?Visibility::Visible:Visibility::Hidden;body->dirty.style=true;}
        for(const auto& [id,button]:tabs) {
            if(id==page)button->styles.add(&selectedStyle);else button->styles.remove(&selectedStyle);
        }
        shared->layoutDirty=true;refresh(event);
    }
    void scroll_page(double fraction) {
        auto* page=pages.at(application.page());
        const auto extent=std::max(0.0f,page->layout.rect.h-page->resolved.getInner(Axis::Vertical));
        const auto position=extent*static_cast<float>(fraction);
        if(page->resolved.scroll.y!=position) {page->resolved.scroll.y=position;shared->layoutDirty=true;refresh(event);}
    }
    const ui::FieldState& state(const ui::Control& control) const {
        static const ui::FieldState empty;
        return control.field==ui::Field::count?empty:application.field(control.field);
    }
    void verify_layout() const {
        for(const auto& binding:bindings) {
            if(binding.button&&binding.button->labelText->content.get()!=application.control(binding.control).label)
                throw std::runtime_error("Rev smoke: native action label missed its current shared presentation");
            if(binding.menu) {
                const auto expected=application.menu(binding.menu_items);
                if(binding.menu->params.options.size()!=expected.options.size())throw std::runtime_error("Rev smoke: native menu omitted shared options");
                for(std::size_t index=0;index<expected.options.size();++index)
                    if(binding.menu->params.options[index].name!=expected.options[index].label)
                        throw std::runtime_error("Rev smoke: native menu omitted its declared or current action label");
            }
            if(binding.control.page!=application.page()&&!binding.control.persistent)continue;
            bool hidden=false;
            for(auto* element=binding.element;element&&element!=this;element=element->parent)hidden=hidden||element->resolved.hidden;
            if(hidden)continue;
            if(application.smoke_passed()&&binding.list&&binding.control.follow_tail&&!binding.list->at_tail())
                throw std::runtime_error("Rev smoke: visible record tail lost after page changes: scroll="+std::to_string(binding.list->resolved.scroll.y)+" retained="+std::to_string(binding.list->scroll.position())+" content="+std::to_string(binding.list->layout.rect.h)+" height="+std::to_string(binding.list->height)+" inner="+std::to_string(binding.list->resolved.getInner(Axis::Vertical)));
            const auto& rect=binding.element->rect;
            const auto frame=application.control_layout(binding.control,details.size.width,details.size.height,declarations).frame;
            const float scroll=!binding.control.persistent&&!binding.control.surface&&page_extents.contains(binding.control.page)?
                pages.at(binding.control.page)->resolved.scroll.y:0;
            if(rect.w<1||rect.h<=0||std::abs(rect.x-frame.x)>1||std::abs(rect.y-(frame.y-scroll))>1||std::abs(rect.w-frame.w)>1||std::abs(rect.h-frame.h)>1)
                throw std::runtime_error("Rev smoke: shared desktop placement mismatch for '"+std::string(binding.control.label)+
                    "' kind="+std::to_string(static_cast<int>(binding.control.kind))+" field="+std::to_string(static_cast<int>(binding.control.field))+
                    " actual="+std::to_string(rect.x)+","+std::to_string(rect.y)+","+std::to_string(rect.w)+","+std::to_string(rect.h)+
                    " expected="+std::to_string(frame.x)+","+std::to_string(frame.y)+","+std::to_string(frame.w)+","+std::to_string(frame.h)+
                    " layoutDirty="+std::to_string(shared->layoutDirty));
        }
    }
    void dispatch(ui::Command command) {
        application.dispatch(command);if(command_observer)command_observer(command);
    }
    void dispatch(const ui::Control& control) {
        application.activate(control);if(command_observer)command_observer(control.command);
    }
    static double help_now() {return std::chrono::duration<double>(Clock::now().time_since_epoch()).count();}
    void hide_help(bool cancel=false) {
        if(cancel)help_timing.cancel();else help_timing.leave(help_now());
        help_target=help_owner=nullptr;help_text->style->visibility=Visibility::Hidden;
    }
    void update_help() {
        // Native dropdowns own the foreground while open. Cancel the old
        // hover so its tooltip cannot cover options or reappear on selection.
        if(active_popup()){
            if(!popup_was_open)application.release_keys();
            popup_was_open=true;hide_help(true);return;
        }
        popup_was_open=false;
        const bool visible=help_owner&&!dialog&&help_timing.visible(help_now());
        help_text->style->visibility=visible?Visibility::Visible:Visibility::Hidden;
        if(!visible)return;
        const int height=native_text_height(help_text,std::max(1,ui::tooltip_width(details.size.width)-2*ui::tooltip_padding));
        place(help_text,ui::tooltip_layout({static_cast<int>(help_owner->rect.x),static_cast<int>(help_owner->rect.y),
            static_cast<int>(help_owner->rect.w),static_cast<int>(help_owner->rect.h)},details.size.width,details.size.height,height));
    }
    void show_help(std::string_view text,re::Element* owner) {
        if(help_target==owner&&(help_owner?help_text->content.get()==text:text.empty()))return;
        if(dialog||application.closing()||active_popup())return;
        if(text.empty()&&help_owner)hide_help(true);
        help_target=owner;
        if(text.empty())return;
        if(help_text->content.get()!=text)help_text->content=std::string(text);
        if(help_owner==owner)return;
        help_owner=owner;help_timing.enter(help_now());update_help();refresh(event);
    }
    void create_controls(std::span<const ui::Control> controls,std::vector<Binding>& target,
            re::Element* parent=nullptr,std::shared_ptr<const ui::OverlayDefinition> lifetime={},std::shared_ptr<bool> alive={}) {
        for(const auto& declaration:ui::control_groups(controls)) {
            const auto& c=*declaration.control;
            if(c.document_only&&!parent)continue;
            Binding b{c};
            auto* host=parent;
            if(!host)host=c.persistent?surface:
                (page_extents.contains(c.page)?page_extents.at(c.page):pages.at(c.page));
            b.element=new theme::RevBox(host,{&column});
            auto* container=b.element;
            if(c.menu!=ui::Menu::none) {
                b.menu_items=declaration.menu_items;
                b.menu=new ChoiceView(container,{.label="",.placeholder=c.menu_label,.openUpward=c.open_upward});
                compact_dropdown(b.menu);b.menu->dropdown->tabStop=true;
                b.menu->onChange=callback(lifetime,alive,[this,items=b.menu_items,choice=b.menu](re::Event&){
                    const auto value=choice->params.value;choice->params.value.clear();application.select_menu(items,value);
                });
            } else {
                const auto geometry=application.control_layout(c,details.size.width,details.size.height,controls);
                // Retain every native text role; shared geometry decides when
                // it is allocated, including labels added after construction.
                b.label=new theme::RevText(container,"",{&plainText,&theme::rev_disabled_text});
                switch(c.kind) {
                case ui::Kind::label:break;
                case ui::Kind::text:
                    b.editor=new Editor(container,c.multiline,c.byte_limit,platform,c.document_only&&c.multiline);
                    if(!c.read_only)b.editor->focus_received=callback(lifetime,alive,[this]{application.release_keys();});
                    b.editor->hovered=callback(lifetime,alive,[this,control=&c](std::size_t offset,std::uint64_t revision){application.text_hover(*control,offset,revision);});
                    b.editor->changed=callback(lifetime,alive,[this,control=&c](std::string text){application.edit(*control,std::move(text));});
                    b.editor->error=callback(lifetime,alive,[this](std::string error){application.report_error(std::move(error));});
                    b.editor->submit_event=callback(lifetime,alive,[this,control=&c](re::Event& event){return application.submit(*control,event.keyboard.ctrl,event.keyboard.shift);});
                    {
                        b.suggestions=new ChoiceView(container,{.label="",.placeholder="",.openUpward=c.open_upward});
                        compact_dropdown(b.suggestions);b.suggestions->style->visibility=geometry.has_suggestions?Visibility::Visible:Visibility::Hidden;b.suggestions->dropdownText->style->visibility=Visibility::Hidden;
                        b.suggestions->dropdown->tabStop=true;
                        b.suggestions->onChange=callback(lifetime,alive,[this,control=&c,choice=b.suggestions](re::Event&){const auto value=choice->params.value;choice->params.value.clear();application.preset(*control,value);});
                    }
                    break;
                case ui::Kind::choice:
                    b.choice=new ChoiceView(container,{.label="",.placeholder=ui::choice_placeholder,.openUpward=c.open_upward});
                    compact_dropdown(b.choice);b.choice->dropdown->tabStop=true;
                    b.choice->onChange=callback(lifetime,alive,[this,control=&c,choice=b.choice](re::Event&){application.select(*control,choice->params.value);});break;
                case ui::Kind::toggle:
                    b.toggle=new CheckboxView(container,{.label=c.label,.def=false});b.toggle->checkbox->tabStop=true;
                    b.toggle->checkbox->onClick(callback(lifetime,alive,[this,control=&c,toggle=b.toggle](re::Event&){application.toggle(*control,toggle->value.get());}));break;
                case ui::Kind::action:
                    b.button=new theme::RevButton(container,re::Button::Params::Secondary(c.label));b.button->tabStop=true;
                    b.button->styles.add(&theme::rev_disabled_control);b.button->labelText->styles.add(&theme::rev_disabled_text);
                    if(c.release!=ui::Command::none) {
                        auto* button=b.button;
                        button->onMouseDown(callback(lifetime,alive,[this,control=&c,button](re::Event& event) {
                            if(event.mouse.lb)hold_action(*control,button,false);
                        }));
                        button->onLoseFocus(callback(lifetime,alive,[this,button](re::Event&) {
                            if(held_action&&held_action->button==button)release_action();
                        }));
                    } else b.button->onClick(callback(lifetime,alive,[this,control=&c](re::Event&){dispatch(*control);}));
                    break;
                case ui::Kind::list:
                    b.list=new ListView(container,c,launch.color);
                    b.list->select=callback(lifetime,alive,[this,control=&c](std::string id){application.select(*control,std::move(id));});
                    b.list->activate=callback(lifetime,alive,[this,control=&c](std::string id){application.activate_record(*control,id);});
                    break;
                case ui::Kind::bitmap:
                    b.bitmap=new BitmapView(container,launch.color,callback(lifetime,alive,[this]{return details.scale;}));
                    b.bitmap->focus_key_surface=callback(lifetime,alive,[this,control=&c,container] {
                        // Clicking a plot returns keyboard control to a page
                        // with key edges, after editing text on that page.
                        auto* editor=dynamic_cast<Editor*>(focused_control());
                        if(application.key_edges_active()&&!control->surface&&control->page==application.page()&&
                           allows_input(container)&&editor&&editor->editable&&!editor->read_only)
                            focus_control(nullptr);
                    });
                    b.bitmap->secondary_pointer=c.secondary_pointer;
                    b.bitmap->sweep=c.bitmap_wheel;
                    if(c.bitmap_wheel)b.bitmap->onMouseWheel(callback(lifetime,alive,[this,control=&c,container,plot=b.bitmap](re::Event& event) {
                        const int steps=ui::ControlInteractions::wheel_steps(event.mouse.wheel.y/120.0);
                        if(!steps||!allows_input(container))return;
                        if(const auto p=plot->pointer_position(event))
                            application.bitmap_wheel(*control,steps,plot->revision,plot->width,p->second,plot->height);
                        event.propagate=false;
                    }));
                    if(c.pointer_coordinates)b.bitmap->pointer=callback(lifetime,alive,[this,control=&c,container](unsigned x,unsigned y,unsigned width,unsigned height,bool click,std::uint64_t revision,bool dragging,bool right,BitmapPhase phase) {
                        if(allows_input(container)||phase==BitmapPhase::cancel)
                            application.bitmap_pointer(*control,x,y,width,height,click,revision,false,dragging,right,phase);
                    });
                    if(geometry.has_caption) {
                        b.caption=new theme::RevText(container,"",{&smallText});
                        if(c.bitmap_caption==ui::BitmapCaption::compact) {
                            b.caption->interceptHits=false;
                            b.caption->style->background.color=theme::rev_color(theme::WidgetRole::surface_fill);
                        }
                    }
                    break;
                case ui::Kind::scrollbar:
                    b.scrollbar=new ScrollbarView(container,c.click!=ui::Command::none,c.horizontal_scrollbar);
                    b.scrollbar->wheel_rows=c.wheel_step;
                    b.scrollbar->input_allowed=callback(lifetime,alive,[this,scrollbar=b.scrollbar]{return allows_input(scrollbar);});
                    b.scrollbar->changed=callback(lifetime,alive,[this,control=&c](int position,bool dragging){application.scroll(*control,position,dragging);});
                    if(c.click!=ui::Command::none)
                        b.scrollbar->end_clicked=callback(lifetime,alive,[this,control=&c]{application.gesture(*control,control->click);});
                    break;
                }
            }
            {
                auto interactions=std::make_shared<ui::ControlInteractions>();
                container->onMouseDown(callback(lifetime,alive,[this,control=&c,interactions,container](re::Event& event){
                    if(!allows_input(container))return;
                    if(event.mouse.rb) {
                        if(interactions->right_pointer(*control).dispatch([this,control](ui::Command command){application.gesture(*control,command);if(command_observer)command_observer(command);}))event.propagate=false;
                        return;
                    }
                    if(!event.mouse.lb||control->kind==ui::Kind::scrollbar||
                       (control->click==ui::Command::none&&control->double_click==ui::Command::none))return;
                    if(interactions->pointer(*control,event.mouse.pos.x,event.mouse.pos.y).dispatch([this,control](ui::Command command){application.gesture(*control,command);if(command_observer)command_observer(command);}))event.propagate=false;
                }));
            }

            {
                container->onMouseEnter(callback(lifetime,alive,[this,control=&c,container](re::Event&){
                    const auto presentation=application.control(*control);
                    show_help(presentation.help(*control),container);
                }));
                container->onMouseLeave(callback(lifetime,alive,[this,container](re::Event&){
                    if(help_target==container){hide_help();refresh(event);}
                }));
            }
            container->onMouseWheel(callback(lifetime,alive,[this,control=&c,container](re::Event& event){
                    if(!allows_input(container))return;
                    // Rev reports 120 native wheel units per detent.
                    if(ui::ControlInteractions::wheel(*control,event.mouse.wheel.y/120.0,event.keyboard.ctrl)
                       .dispatch([this,control](ui::Command command){
                           application.gesture(*control,command);if(command_observer)command_observer(command);
                       }))event.propagate=false;
                }));
            target.push_back(std::move(b));
        }
    }
    void layout_desktop() {
        const auto viewport=application.page_bounds(details.size.width,details.size.height);
        const auto tab_bounds=application.tabs_bounds(details.size.width,details.size.height);
        const auto tab_layout=application.tab_layout(details.size.width,details.size.height);
        place(navigation,tab_bounds);
        for(const auto& tab:tab_layout) {
            auto frame=tab.frame;frame.x-=tab_bounds.x;frame.y-=tab_bounds.y;
            place(tabs.at(tab.page),frame);place(pages.at(tab.page),viewport);
        }
        for(const auto& [id,extent]:page_extents) {
            const int height=ui::page_scroll_content_height(id,viewport,declarations,[&](const ui::Control& c) {
                return application.control_layout(c,details.size.width,details.size.height,declarations);
            });
            const auto width=Px(std::max(1,viewport.w-ui::page_scrollbar_width));
            extent->style->size={.width=width,.height=Px(height),.min={width,Px(height)},.max={width,Px(height)}};
        }
        layout_controls(bindings,declarations);
        if(overlay_view) {
            place(overlay_view->element.get(),{0,0,details.size.width,details.size.height});
            layout_controls(overlay_view->bindings,overlay_view->definition->controls);
        }
        update_documents();desktop_layout.applied_layout(viewport,tab_bounds,tab_layout);
        shared->layoutDirty=true;refresh(event);
    }
    BindingPresentation control_view(const Binding& binding,std::span<const ui::Control> controls,
            const ui::ControlLayout* geometry=nullptr) {
        if(!geometry)return binding_presentation(application,binding.control,binding.menu_items,
            details.size.width,details.size.height,controls);
        auto menu=binding.menu_items.empty()?std::nullopt:std::optional{application.menu(binding.menu_items)};
        return resolve_binding(binding.control,application.control(binding.control),*geometry,std::move(menu));
    }
    void layout_controls(std::vector<Binding>& target,std::span<const ui::Control> controls,
            const ui::ControlLayout* document_geometry=nullptr,ui::Rect document_origin={}) {
        const auto viewport=application.page_bounds(details.size.width,details.size.height);
        for(auto& binding:target) {
            const auto& c=binding.control;
            const auto view=control_view(binding,controls,document_geometry);
            const auto& geometry=view.geometry;
            binding.presentation.applied_layout(geometry,c.font_size);
            auto frame=geometry.frame;if(!document_geometry&&!c.surface&&!c.persistent){frame.x-=viewport.x;frame.y-=viewport.y;}place(binding.element,frame);
            binding.element->style->visibility=view.visible?Visibility::Visible:Visibility::Hidden;
            for(auto* widget:std::initializer_list<re::Element*>{binding.editor,binding.choice,binding.toggle,binding.button,binding.list,binding.bitmap,binding.scrollbar,binding.menu})
                if(widget)widget->style->visibility=view.widget_visible?Visibility::Visible:Visibility::Hidden;
            if(binding.suggestions)binding.suggestions->style->visibility=view.suggestions_visible?Visibility::Visible:Visibility::Hidden;
            const auto local=[&](ui::Rect rect){rect.x-=geometry.frame.x;rect.y-=geometry.frame.y;return rect;};
            const auto popup=[&](ChoiceView* choice,ui::Rect screen) {
                choice->font_size=c.font_size;
                if(document_geometry){screen.x+=document_origin.x;screen.y+=document_origin.y;}
                else if(!c.surface&&!c.persistent&&page_extents.contains(c.page))
                    screen.y-=static_cast<int>(std::lround(pages.at(c.page)->resolved.scroll.y));
                const auto layout=ui::popup_layout(screen,details.size.width,geometry.popup_upward);
                if(choice->params.openUpward!=layout.open_upward) {
                    choice->optionsContainer->styles.remove(choice->params.openUpward?&re::ControlTheme::OptionsContainerUpward:&re::ControlTheme::OptionsContainer);
                    choice->optionsContainer->styles.add(layout.open_upward?&re::ControlTheme::OptionsContainerUpward:&re::ControlTheme::OptionsContainer);
                    choice->params.openUpward=layout.open_upward;
                }
                choice->optionsContainer->style->size.min.width=Px(layout.width);choice->optionsContainer->style->size.max.width=Px(layout.width);
                choice->optionsContainer->style->position.left=Px(layout.left);choice->optionsContainer->style->position.right={};
            };
            if(binding.label) {
                place(binding.label,local(geometry.label));binding.label->style->text.wrap=Wrap::False;
                binding.label->style->visibility=view.label_visible?Visibility::Visible:Visibility::Hidden;
                binding.label->style->overflow=Overflow::Hide;binding.label->style->text.size=Px(c.font_size);
            }
            if(binding.menu) {const auto rect=local(geometry.widget);place(binding.menu,rect);place(binding.menu->dropdown,{0,0,rect.w,rect.h});popup(binding.menu,geometry.widget);}
            if(binding.editor) {place(binding.editor,local(geometry.widget));binding.editor->style->text.size=Px(c.font_size);}
            if(binding.suggestions&&geometry.has_suggestions) {const auto rect=local(geometry.suggestions);place(binding.suggestions,rect);place(binding.suggestions->dropdown,{0,0,rect.w,rect.h});popup(binding.suggestions,geometry.suggestions);}
            if(binding.choice) {const auto rect=local(geometry.widget);place(binding.choice,rect);place(binding.choice->dropdown,{0,0,rect.w,rect.h});popup(binding.choice,geometry.widget);}
            if(binding.toggle) {const auto rect=local(geometry.widget);const auto chrome=ui::checkbox_layout(rect.w,rect.h);place(binding.toggle,rect);place(binding.toggle->checkbox,chrome.box);place(binding.toggle->label,chrome.label);binding.toggle->label->style->text.size=Px(c.font_size);}
            if(binding.button) {place(binding.button,local(geometry.widget));binding.button->labelText->style->text.size=Px(c.font_size);}
            if(binding.list) {place(binding.list,local(geometry.widget));binding.list->resize_content(geometry.widget.w,geometry.widget.h);}
            if(binding.bitmap)place(binding.bitmap,local(geometry.widget));
            if(binding.scrollbar) {place(binding.scrollbar,local(geometry.widget));binding.scrollbar->resize_track(geometry.widget.w,geometry.widget.h);}
            if(binding.caption) {place(binding.caption,local(geometry.caption));binding.caption->style->overflow=Overflow::Hide;binding.caption->style->zIndex=geometry.caption_overlay?1:0;}
            binding.element->style->border={.color=theme::rev_color(theme::WidgetRole::border),.radius=0_px,.width=geometry.border?1_px:0_px};
        }
    }
    void update_documents() {
        const auto viewport=application.page_bounds(details.size.width,details.size.height);
        for(const auto& [page,view]:documents) {
            auto* pane=pages.at(page);
            RevDocumentView::ScrollAnchor anchor;
            if(page==application.page()&&view->anchor_scroll_current())
                anchor=[&](int displacement,int height) {
                    const float maximum=std::max(0.0f,static_cast<float>(height)-pane->resolved.getInner(Axis::Vertical));
                    pane->resolved.scroll.y=std::clamp(pane->resolved.scroll.y+static_cast<float>(displacement),0.0f,maximum);
                    shared->layoutDirty=true;
                };
            view->apply(application.document(page,ui::document_content_width(viewport.w)),std::move(anchor));
        }
    }
    void sync_overlay() {
        const auto definition=application.overlay();
        if(overlay_view&&overlay_view->definition!=definition) {
            hide_help(true);
            if(!definition&&!overlay_view->definition->policy.restore_focus)overlay_previous_focus=nullptr;
            *overlay_view->alive=false;
            overlay_view->element->style->visibility=Visibility::Hidden;
            overlay_view->element->setDisabled(true);
            retired_overlays.push_back(std::move(overlay_view));
            shared->layoutDirty=true;
        }
        if(definition&&!overlay_view) {
            application.release_keys();
            hide_help(true);
            if(!overlay_previous_focus)overlay_previous_focus=focused_control();
            overlay_view=std::make_unique<OverlayView>();overlay_view->definition=definition;
            overlay_view->element=std::make_unique<theme::RevBox>(this);
            create_controls(definition->controls,overlay_view->bindings,overlay_view->element.get(),definition,overlay_view->alive);
            place(overlay_view->element.get(),{0,0,details.size.width,details.size.height});
            layout_controls(overlay_view->bindings,definition->controls);
        }
    }
    void apply_layers() {
        const auto layers=application.overlay_layers(dialog!=nullptr);
        surface->style->visibility=layers.show_background?Visibility::Visible:Visibility::Hidden;
        surface->setDisabled(!layers.enable_background);surface->dirty.style=true;
        if(overlay_view) {
            auto* element=overlay_view->element.get();
            element->style->visibility=layers.show_overlay?Visibility::Visible:Visibility::Hidden;
            element->style->zIndex=layers.overlay_order;element->setDisabled(!layers.enable_overlay);
            element->style->background.color=theme::rev_color(theme::WidgetRole::canvas,layers.show_background?0.0f:1.0f);
            element->interceptHits=!layers.enable_background;element->dirty.style=true;
        }
        if(modal)modal->style->zIndex=layers.service_order;
        if(dialog)dialog->style->zIndex=layers.service_order;
        help_text->style->zIndex=layers.tooltip_order;
        if(auto* focused=focused_control();focused&&!allows_input(focused))focus_control(nullptr);
    }
    void apply() {
        apply_window_sizing();
        application.set_service_active(dialog!=nullptr);sync_overlay();apply_layers();
        select_page(application.page());
        for(const auto& tab:application.tab_layout(details.size.width,details.size.height)) {
            auto* button=tabs.at(tab.page);const auto visibility=tab.visible?Visibility::Visible:Visibility::Hidden;
            if(button->style->visibility!=visibility) {
                button->style->visibility=visibility;button->dirty.style=true;shared->layoutDirty=true;
            }
        }
        bool relayout=desktop_layout.needs_layout(application.page_bounds(details.size.width,details.size.height),
            application.tabs_bounds(details.size.width,details.size.height),
            application.tab_layout(details.size.width,details.size.height));
        relayout=apply_controls(bindings,declarations)||relayout;
        if(overlay_view)relayout=apply_controls(overlay_view->bindings,overlay_view->definition->controls)||relayout;
        if(relayout)layout_desktop();
        update_plots();update_documents();services.synchronize(application.take_services(),application.closing());process_services();
        update_monitor();
        application.set_service_active(dialog!=nullptr);apply_layers();refresh(event);
    }
    void update_monitor() {
        const auto descriptor=application.detached_monitor();
        if(!descriptor||application.closing()) {monitor.reset();window->tryMakeContextCurrent();return;}
        if(!monitor)monitor=std::make_unique<DetachedMonitor>(*group,application,platform,*descriptor,launch.color);
        else monitor->apply(*descriptor);
        // Native windows use separate drawing contexts, even though glyph and
        // texture resources are shared. Resume the main window explicitly.
        window->tryMakeContextCurrent();
    }
    void apply_window_sizing() {
        const auto sizing=application.window_sizing();
        if(applied_window_sizing==sizing)return;
        Rev::Window::setMinimumSize(sizing.min_width,sizing.min_height);
        applied_window_sizing=sizing;
        // A new mode can grow the restored window or fit it to the display.
        // Subsequent resize notifications give us the actual client size.
#ifdef _WIN32
        if(IsZoomed(window->handle))return;
#else
        if(window->maximized||window->fullscreen)return;
#endif
        const int minimum_width=static_cast<int>(std::ceil(sizing.min_width*window->scale));
        const int minimum_height=static_cast<int>(std::ceil(sizing.min_height*window->scale));
        const int width=std::max(window->size.w,minimum_width);
        int height=std::max(window->size.h,minimum_height);
        if(sizing.fit_display_height) {
            ui::Rect client{0,0,window->size.w,window->size.h},display_area;
            window->getClientPos(client.x,client.y);
#ifndef _WIN32
            const auto displays=Rev::NativeWindow::getDisplays();
            const int center_x=client.x+window->size.w/2,center_y=client.y+window->size.h/2;
            const auto display=std::ranges::find_if(displays,[&](const auto& candidate) {
                return center_x>=candidate.x&&center_x<candidate.x+candidate.w&&
                    center_y>=candidate.y&&center_y<candidate.y+candidate.h;
            });
            if(display!=displays.end())display_area={display->x,display->y,display->w,display->h};
            else if(!displays.empty()) {
                const auto& first=displays.front();
                display_area={first.x,first.y,first.w,first.h};
            }
#endif
            auto bounds=platform.window_bounds(window->handle,client,display_area);
            bounds.placement.w=width;
            bounds.placement.h=height;
            const auto fitted=ui::fit_window_height(bounds.placement,bounds.available,minimum_height);
            if(fitted.y!=bounds.placement.y)setPos(fitted.x,fitted.y);
            height=fitted.h;
        }
        if(width!=window->size.w||height!=window->size.h) {
            window->setSize(width,height);
            // Native setters cache the requested size before the OS event;
            // a matching ConfigureNotify can therefore omit its Resize callback.
            onResize(window->size.w,window->size.h);
        }
    }
    bool apply_controls(std::vector<Binding>& target,std::span<const ui::Control> controls,
            const ui::ControlLayout* document_geometry=nullptr) {
        bool relayout=false;
        for(auto& b:target) {
            const auto view=control_view(b,controls,document_geometry);
            const auto& value=view.control.state;
            relayout=relayout||b.presentation.needs_layout(view.geometry,b.control.font_size);
            if(b.label) {
                b.label->content=view.control.label;
                if(b.control.kind==ui::Kind::label) {
                    b.label->style->text.color=theme::rev_color(theme::text_rgb(value.text_tone,launch.color,view.enabled));
                    b.label->style->text.weight=value.text_bold?700:400;
                }
            }
            if(b.toggle)b.toggle->label->content=view.control.label;
            if(b.bitmap&&(!view.visible||!view.enabled))b.bitmap->cancel_sweep();
            b.element->style->visibility=view.visible?Visibility::Visible:Visibility::Hidden;b.element->setDisabled(!view.enabled);
            if(help_target==b.element) {
                // A disabled control can explain how to make it available.
                if(!view.visible)hide_help(true);
                else show_help(view.control.help(b.control),b.element);
            }
            if(b.editor){b.editor->limit=b.control.byte_limit;b.editor->read_only=b.control.read_only;
                if(b.control.read_only&&!b.control.styled_text) {
                    const auto tone=value.text_tone==ui::TextTone::normal?ui::TextTone::data:value.text_tone;
                    b.editor->style->text.color=theme::rev_color(theme::text_rgb(tone,launch.color,view.enabled));
                }
                b.editor->apply_spans(b.control.styled_text,value.spans);
                b.editor->scroll_content=b.control.multiline&&(b.control.document_only||b.control.read_only||
                    b.control.follow_tail||b.control.scrollable);
                b.editor->apply(ui::editor_text(value,view.enabled),value.text_cursor_end_revision,
                    value.text_history_revision,b.control.scrollable);
                b.editor->editable=view.enabled&&!b.control.read_only;b.editor->setDisabled(!view.enabled);
                b.editor->apply_transient(view.enabled&&!b.control.read_only?value.transient_text:std::string{});}
            if(b.presentation.update_options(view.options)) {
                for(auto* menu:{b.choice,b.suggestions,b.menu})if(menu) {
                    menu->params.options.clear();
                    for(const auto& option:b.presentation.options())menu->params.options.push_back({option.label,option.id,!option.enabled});
                    menu->option_presentations=b.presentation.options();
                }
            }
            if(b.choice) {b.choice->params.value=value.selected;b.choice->display_text=value.display_text;
                b.choice->selected_tone=ui::choice_text_tone(value);if(!view.popup_allowed())b.choice->closeMenu();}
            if(b.suggestions) {
                b.suggestions->style->visibility=view.suggestions_visible?Visibility::Visible:Visibility::Hidden;
                if(!view.suggestions_allowed())b.suggestions->closeMenu();
            }
            if(b.toggle)b.toggle->value=value.checked;
            if(b.list){b.list->configure(b.control);b.list->apply(value);}
            if(b.scrollbar)b.scrollbar->apply(value.scroll);
            if(b.button) {b.button->setDisabled(!view.enabled);b.button->labelText->content=view.control.label;}
            if(b.menu) {
                b.menu->params.placeholder=view.control.label;
                b.menu->setDisabled(!view.enabled);if(!view.popup_allowed())b.menu->closeMenu();
            }
        }
        return relayout;
    }
#ifdef DATAPUMP_REV_ADAPTER_TEST
#include "../../tests/rev_adapter_probes.inc"
#endif
    void update_plots() {
        update_bitmaps(bindings,declarations);
        if(overlay_view)update_bitmaps(overlay_view->bindings,overlay_view->definition->controls);
    }
    void update_bitmaps(std::vector<Binding>& target,std::span<const ui::Control> controls) {
        for(auto& binding:target)if(binding.bitmap) {
            const auto geometry=application.control_layout(binding.control,details.size.width,details.size.height,controls);
            if(!ui::drawable(geometry.widget))continue;
            const auto presentation=application.bitmap(binding.control,binding.bitmap->sample_width(),binding.bitmap->sample_height());
            binding.bitmap->pannable=presentation.pannable;
            if(binding.presentation.update_bitmap(binding.control.bitmap,presentation.revision))binding.bitmap->set(presentation.source,presentation.revision);
            if(binding.label)binding.label->content=presentation.title;
            if(binding.caption) {
                binding.caption->content=presentation.caption;
                binding.caption->style->visibility=presentation.caption.empty()||!ui::drawable(geometry.caption)?Visibility::Hidden:Visibility::Visible;
                const auto foreground=theme::text_rgb(presentation.caption_tone,launch.color,application.control(binding.control).enabled);
                binding.caption->style->text.color=theme::rev_color(foreground);
            }
        }
    }
    void layout_service_dialog() {
        if(!dialog)return;
        const auto geometry=ui::service_dialog_layout(dialog_presentation,details.size.width,details.size.height,
            [this](const std::string&,int,int width,ui::ServiceTextRole role) {
                return native_text_height(role==ui::ServiceTextRole::title?dialog_title_text:dialog_body_text,width);
            });
        place(dialog,geometry.frame);place(dialog_title_text,geometry.title);place(dialog_body_text,geometry.body);
        dialog_body_text->style->visibility=geometry.body.h?Visibility::Visible:Visibility::Hidden;
        place(prompt,geometry.input);place(dialog_accept,geometry.accept);place(dialog_cancel,geometry.cancel);
    }
    void sync_service_state() {
        application.set_service_active(dialog!=nullptr);
        apply_controls(bindings,declarations);
        if(overlay_view)apply_controls(overlay_view->bindings,overlay_view->definition->controls);
        apply_layers();
    }
    void process_services() {
        if(services.closed()) {
            hide_help(true);
            dialog_result.reset();service_probe=false;
            if(modal) {delete modal;modal=nullptr;dialog=nullptr;prompt=nullptr;focus_control(nullptr);}
            previous_focus=nullptr;sync_service_state();return;
        }
        if(dialog_result) {
            auto result=std::move(*dialog_result);dialog_result.reset();
            if(!services.complete(result))return;
            delete modal;modal=nullptr;dialog=nullptr;prompt=nullptr;
            if(!service_probe)application.complete_service(std::move(result));service_probe=false;
            sync_service_state();focus_control(previous_focus);previous_focus=nullptr;
        }
        if(dialog) {sync_service_state();layout_service_dialog();return;}
        if(!application.overlay_layers().present_services)return;
        const auto* next=services.next();if(!next)return;
        const auto request=*next;
        if(request.kind==ui::ServiceKind::clipboard || request.kind==ui::ServiceKind::open_folder) {
            ui::ServiceResult result{request.id};
            try {if(request.kind==ui::ServiceKind::clipboard)platform.copy(request.value);else RevPlatform::open_folder(request.value);}
            catch(const std::exception& e){result.error=e.what();}
            if(services.complete(result))application.complete_service(std::move(result));return;
        }
        dialog_presentation=ui::service_dialog(request);
        application.release_keys();
        previous_focus=focused_control();
        modal=new theme::RevBox(this);modal->style->layout.position=Position::Absolute;
        modal->style->position={.left=0_px,.top=0_px};modal->style->size={100_pct,100_pct};
        modal->style->background.color=theme::rev_color(theme::WidgetRole::canvas,theme::modal_overlay_opacity);modal->style->zIndex=application.overlay_layers(true).service_order;modal->interceptHits=true;
        dialog=new theme::RevBox(modal,{&column});dialog->style->layout.position=Position::Absolute;
        dialog->style->padding={0_px,0_px,0_px,0_px};
        dialog->style->background.color=theme::rev_color(theme::WidgetRole::dialog);dialog->style->border={.color=theme::rev_color(theme::WidgetRole::dialog_border),.width=1_px};
        dialog->style->zIndex=application.overlay_layers(true).service_order;dialog->interceptHits=true;
        hide_help(true);
        dialog_title_text=new theme::RevText(dialog,dialog_presentation.title,{&plainText});dialog_title_text->style->text.size=Px(ui::chrome_font_size);
        dialog_body_text=new theme::RevText(dialog,dialog_presentation.body,{&smallText});dialog_body_text->style->text.size=Px(ui::tooltip_font_size);
        dialog_body_text->style->text.color=theme::rev_color(theme::WidgetRole::foreground);
        prompt=new Editor(dialog,dialog_presentation.input.multiline,dialog_presentation.input.byte_limit,platform);
        prompt->style->text.size=Px(ui::chrome_font_size);prompt->apply(dialog_presentation.value);
        prompt->error=[this](std::string error){application.report_error(std::move(error));};
        prompt->submit=[this,id=request.id]{dialog_result=ui::ServiceResult{id,false,prompt->content.get(),{}};};
        dialog_accept=new theme::RevButton(dialog,re::Button::Params::Secondary(dialog_presentation.accept_label));
        dialog_accept->labelText->style->text.size=Px(ui::chrome_font_size);
        dialog_accept->onClick([this,id=request.id](re::Event&){dialog_result=ui::ServiceResult{id,false,prompt->content.get(),{}};});dialog_accept->tabStop=true;
        dialog_cancel=new theme::RevButton(dialog,re::Button::Params::Secondary(dialog_presentation.cancel_label));
        dialog_cancel->labelText->style->text.size=Px(ui::chrome_font_size);
        dialog_cancel->onClick([this,id=request.id](re::Event&){dialog_result=ui::ServiceResult{id,true,{},{}};});dialog_cancel->tabStop=true;
        layout_service_dialog();sync_service_state();
        focus_control(prompt);
        shared->layoutDirty=true;
    }
};

#ifndef DATAPUMP_REV_ADAPTER_TEST
int run(Launch launch) {
    configure_theme(launch.color);std::vector<void*> windows;
    auto app=std::make_unique<RevApp>(windows,launch);
    while(!app->application.finished()) {
        if(!Rev::NativeWindow::pumpEvents())app->application.close();
        app->platform.poll();
        if(app->application.tick()) {
            app->select_page(app->application.page());app->apply();
            app->smoke_layout_pending=launch.smoke;
            if(app->application.smoke_passed())app->scroll_page(launch.scroll);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(app->application.idle_view()?32:4));
    }
    return app->application.result();
}
#endif
}
#ifndef DATAPUMP_REV_ADAPTER_TEST
int datapump_rev_main(int argc,char** argv) {return datapump::gui::gui_main(argc,argv,"rev",run);}
#ifndef _WIN32
int main(int argc,char** argv) {return datapump_rev_main(argc,argv);}
#endif
#endif
