#include "datapump/virtual_radio/satellite.hpp"
#include "datapump/satellite/orbit.hpp"
#include "datapump/satellite/path_loss.hpp"
#include "datapump/satellite/storage.hpp"

#include <algorithm>
#include <cmath>
#include <chrono>
#include <iostream>
#include <limits>

using namespace datapump::virtual_radio;

int main() {
    SatellitePaths paths;
    Radio tx,rx;
    tx.norad=rx.norad=44909;
    tx.tx_hz=145965000.;
    rx.rx_hz=435640000.;
    tx.site_valid=rx.site_valid=1;
    tx.latitude=30.5052;tx.longitude=-97.8203;
    rx.latitude=32.74884;rx.longitude=-105.9776;
    // This catalogued pass is used by the maintained adverse-pass calculation.
    const double start=std::chrono::duration<double>(
        std::chrono::sys_days(std::chrono::year{2026}/12/26).time_since_epoch()).count()+13*3600+33*60+50;
    std::optional<SatelliteLink> found;
    double found_utc=start;
    double weakest=std::numeric_limits<double>::infinity(),strongest=0;
    unsigned path_samples=0;
    for(int i=0;i<=74;++i) {
        const double sample_utc=start+10.*i;
        const auto sample=paths.path(tx,rx,sample_utc);
        if(!sample)continue;
        if(!found){found=*sample;found_utc=sample_utc;}
        weakest=std::min(weakest,sample->gain);
        strongest=std::max(strongest,sample->gain);
        ++path_samples;
    }
    if(!found||!(found->carrier_hz>435000000&&found->carrier_hz<436000000)||
       !(found->delay_s>0&&found->delay_s<.1)||!(found->gain>0&&found->gain<10)||!found->inverted) {
        std::cerr<<"catalogued two-site satellite path unavailable or malformed\n";
        return 1;
    }
    if(path_samples<20||!(strongest>weakest*1.05)) {
        std::cerr<<"RS-44 pass did not exercise changing geometric and fade attenuation\n";
        return 10;
    }
    const auto offset=paths.path(Radio{.tx_hz=145966000.,.latitude=30.5052,.longitude=-97.8203,
        .site_valid=1,.norad=44909},Radio{.rx_hz=435640000.,.latitude=32.74884,
        .longitude=-105.9776,.site_valid=1,.norad=44909},found_utc);
    if(!offset||std::abs((offset->carrier_hz-found->carrier_hz)+1000.)>1.) {
        std::cerr<<"inverting relay did not preserve signed uplink frequency offset\n";
        return 2;
    }
    tx.tx_hz=std::numeric_limits<double>::quiet_NaN();
    if(paths.path(tx,rx,start)) {
        std::cerr<<"non-finite RF input accepted\n";
        return 3;
    }
    tx.tx_hz=145965000.;tx.site_valid=1;tx.latitude=91;
    if(paths.path(tx,rx,start)) {
        std::cerr<<"invalid site accepted\n";
        return 4;
    }
    tx.latitude=30.5052;
    rx.norad=43803;
    if(paths.path(tx,rx,start)) {
        std::cerr<<"mismatched selected spacecraft accepted\n";
        return 5;
    }
    // SONATE-2 is an APRS decoder/repeater path. No waveform-only analog
    // forwarding is present, so this must not invent a ground-to-ground reply.
    Radio sonate_tx,sonate_rx;
    sonate_tx.norad=sonate_rx.norad=59112;
    sonate_tx.tx_hz=sonate_rx.rx_hz=145825000.;
    if(paths.path(sonate_tx,sonate_rx,start)) {
        std::cerr<<"SONATE-2 produced a synthetic analog relay path\n";
        return 6;
    }
    // Keep the real SONATE-2 pass geometry and one-way RF leg available for
    // attenuation checks. No downlink waveform is invented for its digital
    // regenerative service.
    const auto records=datapump::satellite::builtin_elements();
    const auto sonate_record=records.find(59112);
    if(sonate_record==records.end())return 7;
    const datapump::satellite::Orbit sonate_orbit(sonate_record->second);
    const datapump::satellite::Site site{30.5052,-97.8203,240};
    const double sonate_start=std::chrono::duration<double>(
        std::chrono::sys_days(std::chrono::year{2026}/12/29).time_since_epoch()).count()+22*3600+52*60+18;
    unsigned visible_legs=0;
    double weakest_leg=0,strongest_leg=std::numeric_limits<double>::infinity();
    for(unsigned i=0;i<96;++i) {
        const auto position=sonate_orbit.at(sonate_start+4.*i,site);
        if(!position||position->elevation_deg<0)continue;
        const double loss=datapump::satellite::path_loss_db(145825000.,position->range_km,
                                                             position->elevation_deg);
        if(!std::isfinite(loss))return 8;
        ++visible_legs;
        weakest_leg=std::max(weakest_leg,loss);
        strongest_leg=std::min(strongest_leg,loss);
    }
    if(visible_legs<80||!(weakest_leg>strongest_leg)) {
        std::cerr<<"SONATE-2 pass geometry or one-way attenuation was not exercised\n";
        return 9;
    }
    const auto rs44_record=records.find(44909);
    if(rs44_record==records.end())return 11;
    const datapump::satellite::Orbit rs44_orbit(rs44_record->second);
    rx.norad=44909;
    rx.rx_mode=Mode::if12;
    rx.bandwidth_hz=20000;
    bool heard=false;
    for(int i=0;i<100&&!heard;++i) {
        const double t=(std::ceil(start/7.5)+i)*7.5+1.;
        const auto down=rs44_orbit.at(t,{rx.latitude,rx.longitude,rx.altitude_m});
        if(!down||down->elevation_deg<=0)continue;
        rx.rx_hz=435611250.*(1.-down->range_rate_km_s/299792.458);
        Samples audio{};
        if(!paths.listen(rx,t,audio))continue;
        heard=std::ranges::any_of(audio,[](float x){return std::abs(x)>1e-9;});
        if(!heard||!std::ranges::all_of(audio,[](float x){return std::isfinite(x);}))return 13;
        Radio away=rx;
        away.rx_hz+=50000;
        const auto previous=audio;
        if(paths.listen(away,t,audio,1)||paths.listen(sonate_rx,t,audio,2)||audio!=previous) {
            std::cerr<<"independent caller leaked outside its passband or relay service\n";
            return 14;
        }
    }
    if(!heard) {
        std::cerr<<"no scheduled RS-44 FT4 downlink on a visible pass\n";
        return 15;
    }
    std::optional<double> below_horizon_utc;
    for(int i=0;i<288&&!below_horizon_utc;++i) {
        const double t=start-12*3600.+300.*i;
        const auto a=rs44_orbit.at(t,{tx.latitude,tx.longitude,tx.altitude_m});
        const auto b=rs44_orbit.at(t,{rx.latitude,rx.longitude,rx.altitude_m});
        if(a&&b&&(a->elevation_deg<0||b->elevation_deg<0))below_horizon_utc=t;
    }
    if(!below_horizon_utc||paths.path(tx,rx,*below_horizon_utc)) {
        std::cerr<<"below-horizon satellite path was not rejected\n";
        return 12;
    }
    return 0;
}
