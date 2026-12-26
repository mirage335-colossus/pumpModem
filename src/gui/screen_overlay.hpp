#pragma once
#include "overlay.hpp"
#include "matrix/screen.hpp"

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
    map.bitmap_caption=BitmapCaption::compact;
    map.help="Select a location marker to inspect its report and restore the map, or press Escape.";
    map.instance=1;
    view.controls.push_back(map);
    return view;
}
inline OverlayDefinition legacy_satellite_map_overlay_definition() {
    OverlayDefinition view;
    view.policy.keyboard=OverlayKeyboard::controls;
    view.policy.keys={{{Key::escape},Command::dismiss_overlay}};
    Control map{Kind::bitmap};
    map.bitmap=Bitmap::legacy_sat_map;map.scope=ScreenScope::legacy;
    map.hide_label=true;map.pointer_coordinates=true;map.secondary_pointer=true;map.wide_bitmap=true;
    map.help="Drag the globe to rotate. Select a satellite or right-click to set your station. Escape returns to Satellite.";
    map.placement={.left=8,.top=64,.right=8,.bottom=32};map.instance=1;
    Control back{Kind::action,Field::count,Command::dismiss_overlay};
    back.scope=ScreenScope::legacy;back.label="Back to Satellite";
    back.placement={.left=8,.top=24,.width=153,.height=30};back.instance=2;
    view.controls={map,back};
    auto choice=[&](Field field,int x,const char* label) {
        Control c{Kind::choice,field};
        c.scope=ScreenScope::legacy;c.label=label;c.hide_label=true;
        c.placement={.left=x,.top=24,.width=190,.height=30};
        c.instance=static_cast<unsigned>(view.controls.size()+1);
        view.controls.push_back(c);
    };
    choice(Field::legacy_sat_projection,169,"Map view");
    choice(Field::legacy_sat_exaggeration,367,"Altitude scale");
    choice(Field::legacy_sat_rotation,565,"Rotate globe");
    Control timeline{Kind::scrollbar,Field::legacy_sat_history};
    timeline.scope=ScreenScope::legacy;timeline.purpose=ControlPurpose::presentation;
    timeline.horizontal_scrollbar=true;timeline.wheel_step=60;timeline.label="Map time";
    timeline.help="Drag right to preview the next 24 hours. Drag to the left edge for the live map.";
    timeline.placement={.left=8,.right=8,.bottom=7,.height=19,.anchor_bottom=true};
    timeline.instance=static_cast<unsigned>(view.controls.size()+1);
    view.controls.push_back(timeline);
    return view;
}
// The same live map remains interactive at the overlay's current dimensions.
inline OverlayDefinition tunnel_map_overlay_definition() {
    OverlayDefinition view;
    view.policy.keyboard=OverlayKeyboard::controls;
    view.policy.keys={{{Key::escape},Command::dismiss_overlay}};
    auto button=[&](Command cmd,const char* label,int left) {
        Control c{Kind::action,Field::count,cmd};
        c.scope=ScreenScope::shared;c.label=label;
        c.placement={.left=left,.top=8,.width=152,.height=30};
        c.instance=static_cast<unsigned>(view.controls.size()+1);
        view.controls.push_back(c);
    };
    button(Command::dismiss_overlay,"Back to Satellite",8);
    button(Command::tunnel_pick_up,"Uplink site",168);
    button(Command::tunnel_pick_down,"Downlink site",328);
    button(Command::tunnel_clear_down,"Clear downlink",488);
    Control map{Kind::bitmap,Field::tunnel_map};
    map.bitmap=Bitmap::tunnel_map;map.scope=ScreenScope::shared;
    map.pointer_coordinates=true;map.secondary_pointer=true;map.wide_bitmap=true;
    map.hide_label=true;map.instance=5;map.label="Tunnel map";
    map.help="Choose a site and click the map. Right-click sets the uplink. Escape returns to Satellite.";
    map.placement={.left=8,.top=46,.right=8,.bottom=8};
    view.controls.push_back(map);
    return view;
}
inline OverlayDefinition satellite_map_overlay_definition() {
    OverlayDefinition view;
    view.policy.keyboard=OverlayKeyboard::controls;
    view.policy.keys={{{Key::escape},Command::dismiss_overlay}};
    Control map{Kind::bitmap};
    map.bitmap=Bitmap::matrix_satellite_map;map.scope=ScreenScope::matrix;
    map.hide_label=true;
    map.help="Set RX on map uses the next left click. Otherwise left-click a satellite to toggle it. Right-click to set your station. Repeat nearby to change its uncertainty radius.";
    map.pointer_coordinates=true;map.secondary_pointer=true;map.wide_bitmap=true;
    map.placement={.left=8,.top=116,.right=8,.bottom=34};map.instance=1;
    Control back{Kind::action,Field::count,Command::dismiss_overlay};
    back.scope=ScreenScope::matrix;back.label="Back to Satellite";
    back.help="Return to the Satellite tab, or press Escape.";
    back.placement={.left=8,.top=24,.width=150,.height=30};back.instance=2;
    Control place{Kind::choice,Field::satellite_place};
    place.scope=ScreenScope::matrix;place.label="Station";
    place.help="Use an approximate city centre and terrain height. Refine the coordinates and height on the Satellite tab.";
    place.placement={.left=733,.top=24,.width=200,.height=30};place.instance=3;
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
    Control pick{Kind::action,Field::count,Command::satellite_pick_rx};
    pick.scope=ScreenScope::matrix;pick.label="Set RX on map";
    pick.help="Then left-click the map to set the reception center. Click this button again to cancel.";
    // Match the Satellite tab's RX row, including its eight-pixel cell gutters.
    pick.placement={.left=8,.top=86,.width=136,.height=26};pick.instance=15;
    Control peer{Kind::choice,Field::satellite_peer};
    peer.scope=ScreenScope::matrix;peer.label="RX destination";peer.hide_label=true;peer.font_size=12;
    peer.help="Choose the reception center for Live and Simulation. Default clears the target and restores local live planning and the nearby simulated peer.";
    peer.placement={.left=153,.top=86,.width=133,.height=26};peer.instance=4;
    Control radius{Kind::choice,Field::satellite_rx_radius};
    radius.scope=ScreenScope::matrix;radius.label="Reception radius";radius.hide_label=true;
    radius.help="Wait for the entire reception area to meet the message margin. The violet circle is separate from satellite footprints.";
    radius.placement={.left=295,.top=86,.width=116,.height=26};radius.instance=16;radius.font_size=12;
    Control lat{Kind::text,Field::satellite_rx_latitude};
    lat.scope=ScreenScope::matrix;lat.label="RX latitude";lat.hide_label=true;lat.byte_limit=32;
    lat.help="Reception center latitude in degrees north. Use negative values south of the equator.";
    lat.placement={.left=590,.top=86,.width=100,.height=26};lat.instance=17;
    Control lon=lat;lon.field=Field::satellite_rx_longitude;lon.label="RX longitude";
    lon.help="Reception center longitude in degrees east. Use negative values west of Greenwich.";
    lon.placement.left=736;lon.instance=18;
    Control apply{Kind::action,Field::count,Command::satellite_apply_rx};
    apply.scope=ScreenScope::matrix;apply.label="Apply RX";
    apply.help="Use these coordinates for message scheduling. Your transmitting station stays in place.";
    apply.placement={.left=844,.top=86,.width=90,.height=26};apply.instance=19;
    Control status{Kind::label,Field::satellite_rx_status};
    status.scope=ScreenScope::matrix;status.purpose=ControlPurpose::presentation;
    status.placement={.left=943,.top=86,.right=8,.height=26};status.instance=20;status.font_size=12;
    Control north{Kind::label};north.scope=ScreenScope::matrix;north.label="Lat °";
    north.placement={.left=552,.top=86,.width=38,.height=26};north.instance=21;
    Control east=north;east.label="Lon °";east.placement.left=698;east.instance=22;
    Control history{Kind::scrollbar,Field::satellite_history};
    history.scope=ScreenScope::matrix;history.purpose=ControlPurpose::presentation;
    history.horizontal_scrollbar=true;history.wheel_step=60;history.label="Map time";
    history.help="Review simulation history or preview the next 24 hours. Only the map moves.";
    Control follow{Kind::action,Field::count,Command::satellite_follow};
    follow.scope=ScreenScope::matrix;follow.label="Follow receiver";follow.instance=26;
    follow.help="Return to the current live or processed simulation time.";
    follow.placement={.right=8,.bottom=7,.width=144,.height=22,.anchor_right=true,.anchor_bottom=true};
    auto [projection,exaggeration,rotate]=matrix_ui::satellite_view_choices();
    projection.placement={.left=8,.bottom=7,.width=97,.height=22,.anchor_bottom=true};projection.instance=23;
    exaggeration.placement={.left=113,.bottom=7,.width=133,.height=22,.anchor_bottom=true};exaggeration.instance=24;
    rotate.placement={.left=254,.bottom=7,.width=92,.height=22,.anchor_bottom=true};rotate.instance=25;
    history.placement={.left=354,.right=160,.bottom=7,.height=21,.anchor_bottom=true};history.instance=8;
    view.controls={map,back,area,country,region,place,filter_label,filter,matches,orbit,satellites,clocks,
                   pick,peer,radius,north,lat,east,lon,apply,status,projection,exaggeration,rotate,history,follow};
    return view;
}
}
