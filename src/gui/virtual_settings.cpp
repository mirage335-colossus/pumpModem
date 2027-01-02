#include "virtual_settings.hpp"

#include "legacy/controller.hpp"
#include "matrix/controller.hpp"
#include "fast/controller.hpp"
#include "tunnel/controller.hpp"
#include "scan_station.hpp"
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

// A virtual station's simplex radio stays at Self. A planned receiving
// site belongs to the scheduler. A guest supplies its own radio location.
void set_site(satellite::Site site,Radio& out) {
    if(!valid_map_site(site))return;
    out.tx_latitude=out.latitude=site.latitude_deg;
    out.tx_longitude=out.longitude=site.longitude_deg;
    out.tx_altitude_m=out.altitude_m=site.altitude_m;
    out.tx_site_valid=out.site_valid=1;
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
virtual_radio::Practice legacy_practice(std::string_view profile) {
    using P=virtual_radio::Practice;
    if(profile=="ft8")return P::ft8;
    if(profile=="ft4")return P::ft4;
    if(profile=="morse")return P::morse;
    if(profile=="bpsk31"||profile=="qpsk31")return P::psk31;
    if(profile=="bpsk63"||profile=="qpsk63")return P::psk63;
    if(profile=="bpsk125"||profile=="qpsk125")return P::psk125;
    if(profile.ends_with("-125")||profile.ends_with("-250"))
        return P::mfsk_narrow;
    if(profile.ends_with("-500")||profile.ends_with("-1000"))return P::mfsk_medium;
    if(profile.ends_with("-2000"))return P::mfsk_wide;
    return P::general;
}
void fixed_power(std::string_view selection,Radio& out) {
    if(const auto p=ui::satellite_power_selection(selection);p&&!p->automatic()&&
       std::isfinite(p->watts)&&p->watts>0)out.power_w=p->watts;
}
double parse_db(std::string_view value,double fallback) {
    int parsed=0;
    const auto result=std::from_chars(value.data(),value.data()+value.size(),parsed);
    return result.ec==std::errc{}&&result.ptr==value.data()+value.size()?
        static_cast<double>(parsed):fallback;
}
void matrix_settings(const matrix_ui::Controller& matrix,Radio& out,bool satellite_active) {
    if(const auto site=matrix.radio_site())set_site(*site,out);
    if(satellite_active) {
        // Each real or virtual guest declares its own antenna. The peer
        // estimate is advisory and never changes either local RF leg.
        if(matrix.field(F::satellite_orbit).selected!="geo")
            out.antenna_gain_dbi=parse_db(matrix.field(F::satellite_gain).selected,0.);
        // Ground dials include IF and Doppler corrections, and some relay
        // bands overlap. A future reservation may also differ from live RX.
        const auto& target=matrix.field(F::satellite_target).selected;
        const auto index=target=="auto"||target=="ao7-pair"?
            matrix.radio_index():selected_matrix_mode(target);
        if(index)out.norad=static_cast<std::uint32_t>(satellite::catalog()[*index].norad);
    }
    if(satellite_active)fixed_power(matrix.field(F::satellite_power).selected,out);
}
void legacy_settings(const legacy_ui::Controller& legacy,Radio& out,bool satellite_active) {
    if(const auto site=legacy.satellite_site())set_site(*site,out);
    if(!satellite_active)return;
    if(const auto n=legacy.satellite_norad();n&&*n>0)out.norad=static_cast<std::uint32_t>(*n);
    if(legacy.field(F::legacy_sat_orbit).selected!="geo")
        out.antenna_gain_dbi=parse_db(legacy.field(F::legacy_sat_gain).selected,0.);
    fixed_power(legacy.field(F::legacy_sat_power).selected,out);
}
void tunnel_settings(const tunnel_ui::Controller& tunnel,Radio& out) {
    if(const auto site=tunnel.radio_site())set_site(*site,out);
    if(const auto* relay=datapump::tunnel::relay(tunnel.field(F::tunnel_target).selected);relay&&relay->norad>0)
        out.norad=static_cast<std::uint32_t>(relay->norad);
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
    // A tuner supplies the site and rig plan, never another modem's budget.
    if(modem=="matrix"||modem=="fast") {
        const auto link=modem=="matrix"?matrix.virtual_link_budget():fast.virtual_link_budget();
        if(link)result.link_budget(link->first,link->second);
    } else if(modem=="legacy")result.practice=legacy_practice(legacy.field(F::legacy_profile).selected);
    return result;
}
}
