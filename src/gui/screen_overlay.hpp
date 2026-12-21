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
    view.policy.keyboard=OverlayKeyboard::controls;
    view.policy.keys={{{Key::escape},Command::dismiss_overlay}};
    Control map{Kind::bitmap};
    map.bitmap=Bitmap::matrix_satellite_map;map.scope=ScreenScope::matrix;
    map.hide_label=true;
    map.help="Left-click a satellite to toggle it. Right-click to set the station. Repeat nearby to change the radius.";
    map.pointer_coordinates=true;map.secondary_pointer=true;map.wide_bitmap=true;
    map.placement={.left=8,.top=85,.right=8,.bottom=34};map.instance=1;
    Control back{Kind::action,Field::count,Command::dismiss_overlay};
    back.scope=ScreenScope::matrix;back.label="Back to Satellite";
    back.help="Return to the Satellite tab, or press Escape.";
    back.placement={.left=8,.top=24,.width=150,.height=30};back.instance=2;
    Control place{Kind::choice,Field::satellite_place};
    place.scope=ScreenScope::matrix;place.label="Station";
    place.help="Use an approximate city centre and terrain height. Refine the coordinates and height on the Satellite tab.";
    place.placement={.left=733,.top=24,.width=200,.height=30};place.instance=3;
    Control peer{Kind::choice,Field::satellite_peer};
    peer.scope=ScreenScope::matrix;peer.label="Simulated destination";
    peer.help="Choose the other end of the simulated Matrix link. Both stations need a view of the same satellite.";
    peer.placement={.left=943,.top=24,.width=210,.height=30};peer.instance=4;
    Control area{Kind::choice,Field::satellite_area};
    area.scope=ScreenScope::matrix;area.label="World region";
    area.help="Choose a continent to browse countries, or Quick picks for the original shortcuts.";
    area.placement={.left=168,.top=24,.width=155,.height=30};area.instance=9;
    Control country{Kind::choice,Field::satellite_country};
    country.scope=ScreenScope::matrix;country.label="Country or territory";
    country.help="Filter both city lists. Browsing leaves the station and destination unchanged.";
    country.placement={.left=333,.top=24,.width=200,.height=30};country.instance=5;
    Control region{Kind::choice,Field::satellite_region};
    region.scope=ScreenScope::matrix;region.label="State / province";
    region.help="Narrow the city lists to a region within the selected country.";
    region.placement={.left=543,.top=24,.width=180,.height=30};region.instance=6;
    Control filter_label{Kind::label};
    filter_label.scope=ScreenScope::matrix;filter_label.label="Filter locations";
    filter_label.placement={.left=8,.top=57,.width=115,.height=24};filter_label.instance=10;
    Control filter{Kind::text,Field::satellite_place_filter};
    filter.scope=ScreenScope::matrix;filter.label="Filter locations";filter.hide_label=true;
    filter.help="Type part of a city, region or country. Quick picks searches worldwide. Clear the text to reset.";
    filter.byte_limit=128;
    filter.placement={.left=125,.top=57,.width=155,.height=24};filter.instance=11;
    Control matches{Kind::label,Field::satellite_matches};
    matches.scope=ScreenScope::matrix;matches.purpose=ControlPurpose::presentation;
    matches.placement={.left=285,.top=57,.width=166,.height=24};matches.instance=12;matches.font_size=12;
    Control orbit{Kind::choice,Field::satellite_orbit};
    orbit.scope=ScreenScope::matrix;orbit.label="Orbit";orbit.hide_label=true;
    orbit.help="Switch the list, map and radio between LEO passes and attended GEO operation. Select the GEO target explicitly.";
    orbit.placement={.left=455,.top=57,.width=96,.height=24};orbit.instance=14;
    Control satellites{Kind::choice,Field::satellite_map_filter};
    satellites.scope=ScreenScope::matrix;satellites.label="Satellites on map";satellites.hide_label=true;
    satellites.help="Show linear SSB transponders or include receive-only targets. Listening and target selection stay unchanged.";
    satellites.placement={.left=553,.top=57,.width=123,.height=24};satellites.instance=13;satellites.font_size=12;
    Control clocks{Kind::label,Field::satellite_utc};
    clocks.scope=ScreenScope::matrix;clocks.purpose=ControlPurpose::presentation;
    clocks.placement={.top=57,.right=8,.width=510,.height=24,.anchor_right=true};clocks.instance=7;
    Control history{Kind::scrollbar,Field::satellite_history};
    history.scope=ScreenScope::matrix;history.purpose=ControlPurpose::presentation;
    history.horizontal_scrollbar=true;history.label="Simulation map history";
    history.help="Move to the right end to follow the latest map. Reviewing earlier times leaves the receiver running.";
    history.placement={.left=8,.right=8,.bottom=7,.height=21,.anchor_bottom=true};history.instance=8;
    view.controls={map,back,area,country,region,place,peer,filter_label,filter,matches,orbit,satellites,clocks,history};
    return view;
}
}
