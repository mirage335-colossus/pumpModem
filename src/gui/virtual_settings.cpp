#include "virtual_settings.hpp"

#include "legacy/controller.hpp"
#include "matrix/controller.hpp"
#include "fast/controller.hpp"
#include "tunnel/controller.hpp"
#include "satellite_power.hpp"
#include "datapump/satellite/catalog.hpp"
#include "datapump/tunnel/mission.hpp"
#include "datapump/tunnel/simulation.hpp"

#include <charconv>
#include <cmath>
#include <string>
#include <optional>

namespace datapump::gui {
namespace {
using F=ui::Field;
using Radio=virtual_radio::Radio;

void set_site(satellite::Site site,Radio& out,bool transmit) {
    if(!std::isfinite(site.latitude_deg)||!std::isfinite(site.longitude_deg)||
       !std::isfinite(site.altitude_m)||std::abs(site.latitude_deg)>90||std::abs(site.longitude_deg)>180)return;
    if(transmit) {
        out.tx_latitude=site.latitude_deg;out.tx_longitude=site.longitude_deg;
        out.tx_altitude_m=site.altitude_m;out.tx_site_valid=1;
    } else {
        out.latitude=site.latitude_deg;out.longitude=site.longitude_deg;
        out.altitude_m=site.altitude_m;out.site_valid=1;
    }
}
std::optional<std::size_t> selected_matrix_mode(std::string_view id) {
    constexpr std::string_view prefix="mode-";
    if(!id.starts_with(prefix))return {};
    id.remove_prefix(prefix.size());
    std::size_t index=0;
    const auto parsed=std::from_chars(id.data(),id.data()+id.size(),index);
    if(parsed.ec!=std::errc{}||parsed.ptr!=id.data()+id.size()||index>=satellite::catalog().size())return {};
    return index;
}
void fast_settings(const fast_ui::Controller& fast,Radio& out) {
    // A forced satellite owner can supply the tuning and site, but its
    // waveform's sensitivity does not describe the Fast receiver.
    out.margin_db=out.required_cn0_db=0;
    if(const auto link=fast.virtual_link_budget()) {
        out.margin_db=link->second;
        out.required_cn0_db=link->first-link->second;
    }
}
void fixed_power(std::string_view selection,Radio& out) {
    if(const auto p=ui::satellite_power_selection(selection);p&&!p->automatic()&&
       std::isfinite(p->watts)&&p->watts>0)out.power_w=p->watts;
}
void matrix_settings(const matrix_ui::Controller& matrix,Radio& out,bool satellite_active) {
    const auto station=matrix.scan_station();
    const auto destination=matrix.station_destination();
    if(station)set_site(station->site,out,true);
    if(destination.site)set_site(*destination.site,out,false);
    else if(station)set_site(station->site,out,false);
    if(satellite_active) {
        // Ground dials include IF and Doppler corrections, and some relay
        // bands overlap. A future reservation may also differ from live RX.
        const auto& target=matrix.field(F::satellite_target).selected;
        const auto index=target=="auto"||target=="ao7-pair"?
            matrix.radio_index():selected_matrix_mode(target);
        if(index)out.norad=static_cast<std::uint32_t>(satellite::catalog()[*index].norad);
    }
    if(const auto link=matrix.virtual_link_budget()) {
        out.margin_db=link->second;
        out.required_cn0_db=link->first-link->second;
    }
    if(satellite_active)fixed_power(matrix.field(F::satellite_power).selected,out);
}
void legacy_settings(const legacy_ui::Controller& legacy,Radio& out,bool satellite_active) {
    if(satellite_active)if(const auto n=legacy.satellite_norad();n&&*n>0)
        out.norad=static_cast<std::uint32_t>(*n);
    if(const auto s=legacy.satellite_site()) {
        out.latitude=s->latitude_deg;out.longitude=s->longitude_deg;out.altitude_m=s->altitude_m;
        out.site_valid=1;
        out.tx_latitude=s->latitude_deg;out.tx_longitude=s->longitude_deg;out.tx_altitude_m=s->altitude_m;
        out.tx_site_valid=1;
    }
    if(satellite_active)fixed_power(legacy.field(F::legacy_sat_power).selected,out);
}
void tunnel_settings(const tunnel_ui::Controller& tunnel,Radio& out) {
    // The selected local station is both ends of this simplex radio. The
    // tunnel destination is planning context and must not move its receiver.
    if(const auto site=tunnel.radio_site()) {
        set_site(*site,out,false);
        set_site(*site,out,true);
    }
    if(const auto* relay=datapump::tunnel::relay(tunnel.field(F::tunnel_target).selected);relay&&relay->norad>0)
        out.norad=static_cast<std::uint32_t>(relay->norad);
    const auto parse_db=[](std::string_view value,double fallback) {
        int parsed=0;
        const auto result=std::from_chars(value.data(),value.data()+value.size(),parsed);
        return result.ec==std::errc{}&&result.ptr==value.data()+value.size()?
            static_cast<double>(parsed):fallback;
    };
    out.downlink_loss_db=parse_db(tunnel.field(F::tunnel_downlink_loss).selected,
                                  datapump::tunnel::DownlinkConfig::typical_loss_db);
    out.antenna_gain_dbi=parse_db(tunnel.field(F::tunnel_gain).selected,0.);
    out.indoor_loss_db=parse_db(tunnel.field(F::tunnel_indoor).selected,0.);
    // Tunnel's link reserve is for planning. Leave required_cn0_db unset
    // so it cannot also change the amplitude of the virtual RF path.
    out.margin_db=parse_db(tunnel.field(F::tunnel_margin).selected,
                           datapump::tunnel::DownlinkConfig::default_margin_db);
    fixed_power(tunnel.field(F::tunnel_power).selected,out);
}
}

virtual_radio::Radio virtual_settings(const legacy_ui::Controller& legacy,
    const matrix_ui::Controller& matrix,const fast_ui::Controller& fast,
    const tunnel_ui::Controller& tunnel,std::string_view modem, bool satellite, bool matrix_satellite) {
    Radio result;
    result.power_w=0;
    if(modem=="tunnel")tunnel_settings(tunnel,result);
    else if(matrix_satellite||(!satellite&&modem=="matrix"))
        matrix_settings(matrix,result,matrix_satellite);
    else legacy_settings(legacy,result,satellite&&legacy.satellite_tracking());
    if(modem=="fast")fast_settings(fast,result);
    return result;
}
}
