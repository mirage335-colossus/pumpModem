#pragma once
#include "control_binding.hpp"
#include <cmath>
#include <span>

namespace datapump::gui::ui {
inline constexpr int document_side_padding=20,document_top_padding=18,document_bottom_padding=24;
inline constexpr int document_min_content_width=220;
// Native scrollbars can consume horizontal space; document margins and the
// minimum content width remain common presentation policy.
inline int document_content_width(int viewport_width,int native_reserved_width=0) {
    return std::max(document_min_content_width,viewport_width-2*document_side_padding-std::max(0,native_reserved_width));
}
inline bool drawable(Rect rect) {return rect.w>0&&rect.h>0;}
struct ControlLayout {
    Rect frame,widget,label,suggestions,caption;
    bool has_label=false,has_suggestions=false,has_caption=false,border=false,caption_overlay=false,popup_upward=false;
    bool operator==(const ControlLayout&) const = default;
};
inline void layout_bitmap_content(const Control& c,ControlLayout& out) {
    if(c.kind==Kind::bitmap) {
        out.has_caption=true;
        if(c.bitmap_caption==BitmapCaption::compact) {
            // The complete row belongs to the plot and accepts gestures.
            // An optional one-line hover readout floats over its lower edge.
            const int caption_height=std::min(label_height,out.widget.h);
            out.caption_overlay=true;
            out.caption={out.widget.x,out.widget.y+out.widget.h-caption_height,out.widget.w,caption_height};
        }
        else if(c.bitmap_caption==BitmapCaption::overlay_error) {
            out.caption_overlay=true;
            out.caption={out.widget.x+std::min(8,out.widget.w),out.widget.y+std::min(8,out.widget.h),
                std::max(0,out.widget.w-16),std::max(0,out.widget.h-16)};
        }
        else {
            out.border=true;
            const int inset_x=std::min(4,out.widget.w),inset_y=std::min(4,out.widget.h);
            const int caption_height=std::min(22,out.widget.h);
            out.caption={out.widget.x+inset_x,out.widget.y+out.widget.h-caption_height,std::max(0,out.widget.w-8),caption_height};
            out.widget={out.widget.x+inset_x,out.widget.y+inset_y,std::max(0,out.widget.w-8),std::max(0,out.widget.h-30)};
        }
    }
}
inline ControlLayout control_content_layout(const Control& c,const FieldState& state,Rect frame) {
    ControlLayout out;out.frame=frame;out.popup_upward=c.open_upward;
    out.widget=out.frame;
    out.has_label=c.kind==Kind::label || (!c.hide_label&&c.kind!=Kind::action&&c.kind!=Kind::toggle&&c.kind!=Kind::scrollbar&&c.label[0]);
    if(panel_frame(c)) {
        out.has_label=false;
        out.border=true;
    }
    out.label=c.kind==Kind::label?out.frame:out.frame.label_above(
        c.kind==Kind::bitmap||c.kind==Kind::list?23:label_height);
    if(c.footer_height)out.widget=out.widget.without_footer(c.footer_height);
    if(c.kind==Kind::text&&!c.read_only&&!state.options.empty()) {
        out.has_suggestions=true;
        const int suggestions_width=std::min(23,out.widget.w);
        out.suggestions={out.widget.x+out.widget.w-suggestions_width,out.widget.y,suggestions_width,out.widget.h};
        out.widget.w-=suggestions_width;
    }
    layout_bitmap_content(c,out);
    return out;
}
// Document bounds include the label, unlike desktop widget slots.
inline ControlLayout document_control_layout(const Control& c,const FieldState& state,Rect outer) {
    auto widget=outer;
    const bool label=!c.hide_label&&c.kind!=Kind::label&&c.kind!=Kind::action&&c.kind!=Kind::toggle&&c.kind!=Kind::scrollbar&&c.label[0];
    const int inset=label?std::min(label_height,outer.h):0;
    widget.y+=inset;widget.h-=inset;
    auto result=control_content_layout(c,state,widget);result.frame=outer;
    if(label)result.label={outer.x,outer.y,outer.w,inset};
    return result;
}
inline Rect overlay_control_rect(const OverlayPlacement& p,int width,int height) {
    width=std::max(0,width);height=std::max(0,height);
    const int left=std::clamp(p.left,0,width),top=std::clamp(p.top,0,height);
    const int right=std::clamp(p.right,0,width-left),bottom=std::clamp(p.bottom,0,height-top);
    const int available_width=width-left-right,available_height=height-top-bottom;
    const int w=p.width>0?std::min(p.width,available_width):available_width;
    const int h=p.height>0?std::min(p.height,available_height):available_height;
    return {p.anchor_right?width-right-w:left,p.anchor_bottom?height-bottom-h:top,w,h};
}
// All rectangles are absolute logical client coordinates. No adapter knows the
// meaning of a slot or independently reserves space for application controls.
inline ControlLayout control_layout(const Control& c,const FieldState& state,int width,int height,
                                    std::span<const Control> controls=console_screen(),
                                    bool transmit_scope_visible=true,bool force_transmit_visible=false,
                                    Rect page_viewport={},bool matrix_workspace_visible=false,
                                    bool satellite_scale=false,bool developer_controls=true,bool simple_mode=false,
                                    bool receive_path_visible=false,bool virtual_controls=false) {
    if(c.surface)return control_content_layout(c,state,overlay_control_rect(c.placement,width,height));
    const DesktopLayout desktop(width,height,transmit_scope_visible,force_transmit_visible,matrix_workspace_visible,
                                satellite_scale,developer_controls,simple_mode,receive_path_visible,virtual_controls);
    ControlLayout out;
    out.popup_upward=c.open_upward;
    out.frame=desktop[c.slot];
    if(c.page_cell.w>0) {
        const Rect page=page_viewport.w>0&&page_viewport.h>0?page_viewport:desktop[Slot::page];
        const int grid_width=std::max(0,page.w-16),grid_height=std::max(698,page.h);
        const auto x=[&](int v){return static_cast<int>(std::int64_t(v)*grid_width/1200);};
        const auto y=[&](int v){return static_cast<int>(std::int64_t(v)*grid_height/724);};
        const auto cell=c.page_cell;
        const auto h=cell.h<=30?cell.h:y(cell.y+cell.h)-y(cell.y);
        out.frame={page.x+8+x(cell.x),page.y+y(cell.y),
                   std::max(0,x(cell.x+cell.w)-x(cell.x)-8),h};
    } else if(c.slot==Slot::none) {
        std::uint64_t total=0,before=0;bool found=false;
        // Use the actual declaration when available. Two ordinary controls can
        // intentionally have the same binding (including unbound labels), but
        // still occupy different positions in declaration order. A copied
        // declaration falls back to binding identity within its full scope.
        const bool declared=std::any_of(controls.begin(),controls.end(),[&](const auto& value){return &value==&c;});
        const auto matches=[&](const Control& sibling) {
            if(c.menu!=Menu::none)return same_menu(sibling,c);
            if(declared)return &sibling==&c;
            return sibling.surface==c.surface&&sibling.menu==Menu::none&&sibling.kind==c.kind&&sibling.field==c.field&&
                sibling.command==c.command&&sibling.bitmap==c.bitmap&&sibling.page==c.page&&
                sibling.persistent==c.persistent&&sibling.instance==c.instance;
        };
        for(std::size_t i=0;i<controls.size();++i) {
            const auto& sibling=controls[i];
            if(sibling.document_only||sibling.surface!=c.surface||sibling.page!=c.page||sibling.row!=c.row||sibling.slot!=Slot::none||menu_continuation(controls,i))continue;
            total+=sibling.stretch;
            if(matches(sibling))found=true;
            else if(!found)before+=sibling.stretch;
        }
        const auto page=page_viewport.w>0&&page_viewport.h>0?page_viewport:desktop[Slot::page];
        if(!total){total=c.stretch;before=0;}
        const int available=std::max(0,page.w-16);
        // A zero stretch reserves no width, including an entirely empty row.
        // Widen the weights before summing and avoid integer multiplication
        // overflow when declarations use large relative weights.
        const auto allocate=[&](std::uint64_t weight) {
            return total?static_cast<int>(static_cast<long double>(available)*weight/total):0;
        };
        out.frame={page.x+8+allocate(before),
                   page.y+unslotted_top+static_cast<int>(c.row)*unslotted_row_spacing,
                   std::max(0,allocate(c.stretch)-8),c.unslotted_height};
    }
    out.frame.w=std::max(0,out.frame.w);out.frame.h=std::max(0,out.frame.h);
    return control_content_layout(c,state,out.frame);
}
inline Rect record_cell_rect(const RecordCell& cell,int row_width) {
    return {cell.x,cell.y,cell.w>0?cell.w:std::max(1,row_width-cell.x+cell.w),cell.h};
}
// A list has one horizontal content extent for all rows. Fixed cells retain
// their width. Flexible cells expand to fit unwrapped text or wrap in the
// available width. Toolkits only measure glyphs.
template<class Measure> int record_content_width(const Record& record,int minimum,Measure&& measure) {
    int width=std::max(1,minimum);
    for(std::size_t index=0;index<record.cells.size();++index) {
        const auto& cell=record.cells[index];
        if(cell.wrap&&cell.w<=0)continue;
        const int extent=cell.w>0?cell.w:static_cast<int>(std::ceil(measure(cell,index)))-cell.w;
        width=std::max(width,cell.x+extent);
    }
    return width;
}
// Regular page controls retain their desktop coordinates. The scroll extent
// includes the last control and a bottom margin, independently of the viewport.
template<class Layout>
int page_scroll_content_height(Page page, Rect viewport, std::span<const Control> controls, Layout layout) {
    int height=viewport.h;
    for(const auto& control:controls) {
        if(control.page!=page||control.persistent||control.surface||control.document_only)continue;
        const auto frame=layout(control).frame;
        if(drawable(frame))height=std::max(height,frame.y+frame.h-viewport.y+margin);
    }
    return height;
}
inline Rect page_rect(int width,int height) {
    return DesktopLayout(width,height)[Slot::page];
}
inline Rect tabs_rect(int width,int height) {
    auto rect=DesktopLayout(width,height)[Slot::tabs];rect.h=28;return rect;
}
struct TabLayout {Page page;Rect frame;bool visible=true;};
inline std::vector<TabLayout> tab_layout(int width,int height,std::span<const PageDefinition> definitions=pages()) {
    const auto bounds=tabs_rect(width,height);int x=bounds.x;
    std::vector<TabLayout> result;result.reserve(definitions.size());
    for(const auto& page:definitions) {
        result.push_back({page.id,{x,bounds.y,page.tab_width,bounds.h}});x+=page.tab_width;
    }
    return result;
}
}
