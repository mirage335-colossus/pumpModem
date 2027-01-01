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
    map.help="Drag the globe or sky to rotate. Select a satellite or right-click on Earth to set your station. Escape returns to Satellite.";
    map.placement={.left=8,.top=64,.right=8,.bottom=32};map.instance=1;
    Control back{Kind::action,Field::count,Command::dismiss_overlay};
    back.scope=ScreenScope::legacy;back.label="Back to Satellite";
    back.placement={.left=8,.top=24,.width=153,.height=30};back.instance=2;
    view.controls={map,back};
    auto choice=[&](Field field,int x,const char* label) {
        Control c{Kind::choice,field};
        c.scope=ScreenScope::legacy;c.label=label;c.hide_label=false;
        c.placement={.left=x,.top=24,.width=164,.height=30};
        c.instance=static_cast<unsigned>(view.controls.size()+1);
        view.controls.push_back(c);
    };
    choice(Field::legacy_sat_projection,169,"Map view");
    choice(Field::legacy_sat_rotation,341,"Rotation");
    choice(Field::legacy_sat_orbit,513,"Orbit");
    choice(Field::legacy_sat_radius,685,"Uplink (Self) radius");
    Control timeline{Kind::scrollbar,Field::legacy_sat_history};
    timeline.scope=ScreenScope::legacy;timeline.purpose=ControlPurpose::presentation;
    timeline.horizontal_scrollbar=true;timeline.wheel_step=60;timeline.label="Map time";
    timeline.help="Drag right to preview the next 24 hours. Release to play at 1×. The left edge returns to live time.";
    timeline.placement={.left=8,.right=8,.bottom=7,.height=19,.anchor_bottom=true};
    timeline.instance=static_cast<unsigned>(view.controls.size()+1);
    view.controls.push_back(timeline);
    return view;
}
// Both modems share station choices. Each checks Other against its own
// transmission schedule. The map receives only local pixel coordinates.
inline OverlayDefinition satellite_map_overlay_definition(bool tunnel=false) {
    using F=Field;
    using C=Command;
    OverlayDefinition view;
    view.policy.keyboard=OverlayKeyboard::controls;
    view.policy.keys={{{Key::escape},C::dismiss_overlay}};
    const auto scope=tunnel?ScreenScope::shared:ScreenScope::matrix;
    auto add=[&](Control c) {
        c.instance=static_cast<unsigned>(view.controls.size()+1);
        c.scope=scope;
        view.controls.push_back(c);
    };
    auto item=[&](Kind kind,F field,C command,const char* label,int x,int y,int width,
                  const char* help="",bool labeled=false) {
        Control c{kind,field,command};
        c.label=label;c.help=help;c.hide_label=!labeled&&(kind==Kind::choice||kind==Kind::text);
        c.font_size=12;
        if(kind==Kind::text)c.byte_limit=field==F::satellite_place_filter||field==F::tunnel_place_filter?128:32;
        if(kind==Kind::label)c.purpose=ControlPurpose::presentation;
        c.placement={.left=x,.top=y,.width=width,.height=26};
        add(c);
    };
    Control map{Kind::bitmap,tunnel?F::tunnel_map:F::count};
    map.bitmap=tunnel?Bitmap::tunnel_map:Bitmap::matrix_satellite_map;
    map.hide_label=true;map.label="Satellite map";
    map.help=tunnel?"Choose either station, then click the map. Right-click sets your station.":
        "Choose either station, then click the map. Otherwise click a satellite to toggle it. Right-click sets your station or adjusts its uncertainty.";
    map.pointer_coordinates=true;map.secondary_pointer=true;map.wide_bitmap=true;
    map.placement={.left=8,.top=tunnel?116:146,.right=8,.bottom=tunnel?48:34};
    add(map);
    item(Kind::action,F::count,C::dismiss_overlay,"Back to Satellite",8,24,152,"Return to Satellite or press Escape.");
    item(Kind::choice,tunnel?F::tunnel_area:F::satellite_area,C::none,"World region",168,24,155,
         "Quick picks searches worldwide. Choose a continent to browse countries.",true);
    item(Kind::choice,tunnel?F::tunnel_country:F::satellite_country,C::none,"Country or territory",331,24,194,
         "Filter both lists without changing either location.",true);
    item(Kind::choice,tunnel?F::tunnel_region:F::satellite_region,C::none,"State / province",533,24,180,
         "Narrow the lists within a country.",true);
    item(Kind::text,tunnel?F::tunnel_place_filter:F::satellite_place_filter,C::none,"Filter locations",721,24,210,
         "Enter part of a city, region or country. Clear to reset.",true);
    item(Kind::label,tunnel?F::tunnel_matches:F::satellite_matches,C::none,"",939,24,240);
    for(bool self:{true,false}) {
        const int y=self?56:86;
        const int place_width=220;
        const int radius_x=379;
        const int latitude_label_x=500;
        const int latitude_text_x=573;
        const int longitude_label_x=tunnel?700:659;
        const int longitude_text_x=tunnel?783:742;
        const int apply_x=tunnel?907:828;
        const int status_x=tunnel?860:938;
        const auto pick=tunnel?(self?C::tunnel_pick_up:C::tunnel_pick_down):
                               (self?C::satellite_pick_tx:C::satellite_pick_rx);
        const auto place=tunnel?(self?F::tunnel_place:F::tunnel_peer):(self?F::satellite_place:F::satellite_peer);
        const auto lat=tunnel?(self?F::tunnel_latitude:F::tunnel_rx_latitude):(self?F::satellite_latitude:F::satellite_rx_latitude);
        const auto lon=tunnel?(self?F::tunnel_longitude:F::tunnel_rx_longitude):(self?F::satellite_longitude:F::satellite_rx_longitude);
        const char* label=self?"Uplink (Self)":"Downlink (Other)";
        item(Kind::action,F::count,pick,label,8,y,136,
            self?"Click the map to place this station. Click this button again to cancel.":
                 "Click the map to check a receiver. Other can rule out a LEO pass without moving its broadcast. Click this button again to cancel.");
        item(Kind::choice,place,C::none,label,153,y,place_width,
            self?"Select a preset from the filtered city list.":
                 "Optional receiver. Skip LEO passes that cannot cover Other at the planned time. Choosing a city does not retime a pass.");
        if(self||!tunnel)item(Kind::choice,tunnel?F::tunnel_radius:self?F::satellite_radius:F::satellite_rx_radius,
            C::none,self?"Uplink (Self) radius":"Reception radius",radius_x,y,110,
            self?"Uncertainty in your location. Choose Exact site only for known coordinates.":
                 "Check the entire area around Other. An unsuitable LEO broadcast is skipped without changing its timing.");
        // Full-window maps keep precise coordinate entry available in ordinary
        // mode, alongside the map placement and preset controls.
        item(Kind::label,F::count,C::none,"Latitude °",latitude_label_x,y,70);
        item(Kind::text,lat,C::none,self?"Self latitude":"Other latitude",latitude_text_x,y,tunnel?116:82,"Degrees north. Use negative values south of the equator.");
        item(Kind::label,F::count,C::none,"Longitude °",longitude_label_x,y,80);
        item(Kind::text,lon,C::none,self?"Self longitude":"Other longitude",longitude_text_x,y,tunnel?116:82,"Degrees east. Use negative values west of Greenwich.");
        if(!tunnel) {
            item(Kind::action,F::count,self?C::satellite_apply_tx:C::satellite_apply_rx,self?"Apply station":"Apply RX",
                 apply_x,y,105,"Apply these coordinates to the selected station.");
            if(self) {
                item(Kind::label,F::count,C::none,"Height m MSL",938,y,96);
                item(Kind::text,F::satellite_altitude,C::none,"Height m MSL",1038,y,144,
                     "Antenna elevation above mean sea level in metres. Clear or type Auto to use the terrain estimate.");
            }
        } else if(self)item(Kind::label,F::count,C::none,"Coordinates update as you edit",apply_x,y,275);
        if(!self) {
            if(tunnel)item(Kind::action,F::count,C::tunnel_clear_down,"Clear downlink",radius_x,y,110,
                           "Clear the optional receiver check. Keep the broadcast schedule for each pass.");
            else item(Kind::label,F::satellite_rx_status,C::none,"",status_x,y,244);
        }
    }
    if(tunnel) {
        Control projection{Kind::choice,F::tunnel_map_projection};
        projection.scope=scope;projection.label="Map view";projection.placement={.left=8,.bottom=8,.width=180,.height=28,.anchor_bottom=true};
        projection.instance=static_cast<unsigned>(view.controls.size()+1);view.controls.push_back(projection);
        Control rotation{Kind::choice,F::tunnel_map_rotation};
        rotation.scope=scope;rotation.label="Rotation";rotation.placement={.left=196,.bottom=8,.width=180,.height=28,.anchor_bottom=true};
        rotation.instance=static_cast<unsigned>(view.controls.size()+1);view.controls.push_back(rotation);
        Control history{Kind::scrollbar,F::tunnel_history};
        history.purpose=ControlPurpose::presentation;
        history.horizontal_scrollbar=true;history.wheel_step=60;history.label="Map time";
        history.help="Preview the next 24 hours. The left edge follows the current station clock. The radio stays live.";
        history.placement={.left=384,.right=8,.bottom=10,.height=24,.anchor_bottom=true};
        add(history);
        return view;
    }
    item(Kind::choice,F::satellite_orbit,C::none,"Orbit",8,116,128,"Switch between LEO and attended GEO operation.");
    item(Kind::choice,F::satellite_map_filter,C::none,"Satellites on map",144,116,180,"Map filter only. Target selection stays unchanged.");
    item(Kind::label,F::satellite_utc,C::none,"",332,116,630);
    item(Kind::label,F::satellite_tx_status,C::none,"",970,116,212);
    Control history{Kind::scrollbar,Field::satellite_history};
    history.scope=ScreenScope::matrix;history.purpose=ControlPurpose::presentation;
    history.horizontal_scrollbar=true;history.wheel_step=60;history.label="Map time";
    history.help="Review history or preview the next 24 hours. Release to follow the virtual clock, or play at 1× with a physical radio. Follow at the receiver marker.";
    Control follow{Kind::action,Field::count,Command::satellite_follow};
    follow.scope=ScreenScope::matrix;follow.label="Follow receiver";
    follow.help="Return to the current live or processed simulation time.";
    follow.placement={.right=8,.bottom=7,.width=144,.height=22,.anchor_right=true,.anchor_bottom=true};
    auto [projection,rotate]=matrix_ui::satellite_view_choices();
    projection.placement={.left=8,.bottom=7,.width=144,.height=22,.anchor_bottom=true};
    rotate.placement={.left=160,.bottom=7,.width=144,.height=22,.anchor_bottom=true};
    history.placement={.left=312,.right=160,.bottom=7,.height=21,.anchor_bottom=true};
    for(auto& c:{projection,rotate,history,follow})add(c);
    return view;
}

inline OverlayDefinition tunnel_map_overlay_definition() {
    return satellite_map_overlay_definition(true);
}
}
