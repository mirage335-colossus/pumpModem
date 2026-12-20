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
// The same live map remains interactive at the overlay's current dimensions.
inline OverlayDefinition satellite_map_overlay_definition() {
    OverlayDefinition view;
    view.policy.keyboard=OverlayKeyboard::consume;
    view.policy.keys={{{Key::escape},Command::dismiss_overlay}};
    Control map{Kind::bitmap};
    map.bitmap=Bitmap::matrix_satellite_map;map.scope=ScreenScope::matrix;
    map.hide_label=true;
    map.help="Left-click a satellite to toggle it. Right-click to set the station. Repeat nearby to change the radius.";
    map.pointer_coordinates=true;map.secondary_pointer=true;map.wide_bitmap=true;
    map.placement={.left=8,.top=62,.right=8,.bottom=8};map.instance=1;
    Control back{Kind::action,Field::count,Command::dismiss_overlay};
    back.scope=ScreenScope::matrix;back.label="Back to Satellite";
    back.help="Return to the Satellite tab, or press Escape.";
    back.placement={.left=8,.top=24,.width=150,.height=30};back.instance=2;
    Control place{Kind::choice,Field::satellite_place};
    place.scope=ScreenScope::matrix;place.label="Station";
    place.help="Use an approximate city centre at zero height. Refine the coordinates and height on the Satellite tab.";
    place.placement={.left=168,.top=24,.width=186,.height=30};place.instance=3;
    Control peer{Kind::choice,Field::satellite_peer};
    peer.scope=ScreenScope::matrix;peer.label="Simulated destination";
    peer.help="Choose the other end of the simulated Matrix link. Both stations need a view of the same satellite.";
    peer.placement={.left=364,.top=24,.width=186,.height=30};peer.instance=4;
    view.controls={map,back,place,peer};
    return view;
}
}
