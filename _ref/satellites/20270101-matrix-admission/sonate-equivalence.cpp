#include "datapump/tunnel/sonate.hpp"
#include "datapump/tunnel/mission.hpp"
#include <iomanip>
#include <iostream>

int main() {
    using namespace datapump;
    using namespace datapump::tunnel;
    const satellite::Site cedar{30.5052,-97.8203,240};
    const auto orbit=Mission{}.orbit(59112).value();
    std::cout << "slot\tstart_utc\tseed\tstatus\tuplink_dbm\teirp_dbm\tcn0_db_hz"
                 "\treply_field_start\treply_field_mid\treply_field_end\n"
              << std::setprecision(17);
    for (int slot=0; slot<96; slot+=7) {
        const double start=1798584738.0+4.0*slot;
        for (unsigned seed : {1u,2u,10u,35u}) {
            SonateScenario scenario;
            scenario.seed=seed;
            scenario.spin_deg_s=(seed%2)?5.:0.;
            scenario.vertical_tecu=seed==2?0.:seed==10?20.:5.;
            scenario.tx_gain_dbi=seed==10?5.5:0.;
            scenario.net_vertical_reference=true;
            DownlinkConfig config;
            config.antenna_gain_db=seed==10?5.9:0.;
            const auto geometry=sonate_geometry(orbit,{},cedar,cedar,start,1.30,1.13,.36);
            const auto exchange=sonate_exchange(geometry,scenario,config);
            std::cout<<slot<<'\t'<<start<<'\t'<<seed<<'\t'
                     <<static_cast<unsigned>(exchange.status)<<'\t'
                     <<exchange.uplink_dbm<<'\t'<<exchange.eirp_dbm<<'\t'<<exchange.cn0_db_hz;
            for (double field : exchange.channel.reply_field) std::cout<<'\t'<<field;
            std::cout<<'\n';
        }
    }
}
