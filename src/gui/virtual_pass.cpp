#include "virtual_pass.hpp"
#include "legacy/controller.hpp"
#include "matrix/controller.hpp"
#include "tunnel/controller.hpp"
#include "datapump/satellite/pass_group.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace datapump::gui {
std::optional<double> next_enabled_pass_start(std::span<const PassTarget> targets,
    double now_utc,double horizon_seconds) {
    using namespace satellite;
    if(!std::isfinite(now_utc)||now_utc<=0||!std::isfinite(horizon_seconds)||horizon_seconds<=0)
        return {};
    double earliest=std::numeric_limits<double>::infinity();
    for(const auto& target:targets) {
        if(!target.enabled||target.norad<=0||
           !std::isfinite(target.minimum_elevation_deg)||target.minimum_elevation_deg< -90||
           target.minimum_elevation_deg>=90)continue;
        try {
            const auto horizon=std::min(horizon_seconds,earliest-now_utc);
            const auto passes=predict_passes(target.orbit,target.site,now_utc,horizon,
                                             target.adjustment,target.minimum_elevation_deg);
            std::span<const Pass> remaining=passes;
            while(!remaining.empty()) {
                // Expiry of a phase correction can divide one continuous
                // overflight between two predictions without a new rise.
                const auto& pass=remaining.front();
                remaining=remaining.subspan(pass_group_size(remaining));
                // The pass solver resolves crossings to 10 ms. An immediate
                // repeat must not select the same rise a few ms later.
                if(pass.continuous||!std::isfinite(pass.start_utc)||pass.start_utc<=now_utc+.01)
                    continue;
                earliest=std::min(earliest,pass.start_utc);
                break;
            }
        } catch(...) {
            // A malformed optional prediction must not prevent another
            // enabled, valid satellite from supplying the next pass.
        }
    }
    if(!std::isfinite(earliest))return {};
    return earliest;
}

std::vector<PassTarget> virtual_pass_targets(const legacy_ui::Controller& legacy,
    const matrix_ui::Controller& matrix,const tunnel_ui::Controller& tunnel,
    std::string_view modem,bool satellite,
    bool matrix_satellite) {
    if(modem=="tunnel")return tunnel.virtual_pass_targets();
    // Satellite ownership remains with the modem's satellite tab even while
    // the station is on a terrestrial preset. Legacy also supplies its
    // independently owned tracker to Fast and Matrix Console listeners.
    if(matrix_satellite||(!satellite&&modem=="matrix"))return matrix.virtual_pass_targets();
    if(modem=="legacy"||modem=="fast"||satellite)return legacy.virtual_pass_targets();
    return {};
}
}
