#pragma once
#include "overlay.hpp"

namespace datapump::gui::ui {
// The expanded QR feature is composed here, on the insulated side. Additional
// controls use the same fields, commands and placement rules as any other view.
inline OverlayDefinition qr_overlay_definition(Bitmap bitmap=Bitmap::qr,ScreenScope scope=ScreenScope::regular) {
    OverlayDefinition view;
    view.policy.keyboard=OverlayKeyboard::consume;
    view.policy.keys={{{Key::escape},Command::dismiss_overlay}};
    Control code{Kind::bitmap};code.bitmap=bitmap;code.scope=scope;
    code.bitmap_caption=BitmapCaption::overlay_error;code.click=Command::dismiss_overlay;
    code.help="Click to restore the original QR preview, or press Escape.";code.instance=1;
    view.controls.push_back(code);
    return view;
}
// The same map projection is used at both sizes. Pointer coordinates remain
// relative to the rendered bitmap so marker selection follows the resize.
inline OverlayDefinition world_map_overlay_definition() {
    OverlayDefinition view;
    view.policy.keyboard=OverlayKeyboard::consume;
    view.policy.keys={{{Key::escape},Command::dismiss_overlay}};
    Control map{Kind::bitmap};
    map.bitmap=Bitmap::legacy_map;map.scope=ScreenScope::legacy;
    map.label="Received QTH locations";map.pointer_coordinates=true;
    map.bitmap_caption=BitmapCaption::overlay_error;
    map.help="Select a location marker to inspect its report and restore the map, or press Escape.";
    map.instance=1;
    view.controls.push_back(map);
    return view;
}
}
