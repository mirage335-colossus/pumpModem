#include "datapump/satellite/terrain.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>

namespace datapump::satellite {
namespace {
#include "terrain_data.inc"

constexpr int width=21600, height=10800;
static_assert(std::size(coast_lines)==height+1);
static_assert(coast_lines[height]==std::size(coast_changes));
static_assert(std::size(degree_offsets)==180*360);
static_assert(std::size(extreme_cells)==std::size(extreme_elevation));
static_assert(std::size(fine_elevation)==std::size(fine_tiles)*36);

unsigned data_at(unsigned index) {
    return static_cast<unsigned char>(degree_data[index/256][index%256]);
}
}

double terrain_height_m(double latitude_deg, double longitude_deg) noexcept {
    if(!std::isfinite(latitude_deg) || !std::isfinite(longitude_deg) ||
       latitude_deg < -90 || latitude_deg > 90 || longitude_deg < -180 || longitude_deg > 180)
        return 0;
    const auto x=longitude_deg==180 ? 0 : std::min(width-1,int((longitude_deg+180)*60));
    const auto y=std::min(height-1,int((90-latitude_deg)*60));

    // Row runs toggle between sea and land, starting at sea before column 0.
    // Preserve narrow water channels even within a coarse, high terrain tile.
    const auto first=coast_changes+coast_lines[y];
    const auto last=coast_changes+coast_lines[y+1];
    if((std::upper_bound(first,last,x)-first)%2==0) return 0;

    // Within and around the place presets use the individual one-minute cell.
    const unsigned key=y/6*3600+x/6;
    const auto fine=std::lower_bound(std::begin(fine_tiles),std::end(fine_tiles),key);
    if(fine!=std::end(fine_tiles) && *fine==key)
        return fine_elevation[(fine-fine_tiles)*36+(y%6)*6+x%6];

    // Retain source cells in steep terrain that would otherwise be badly biased.
    const unsigned pixel=y*width+x;
    const auto extreme=std::lower_bound(std::begin(extreme_cells),std::end(extreme_cells),pixel);
    if(extreme!=std::end(extreme_cells) && *extreme==pixel)
        return extreme_elevation[extreme-extreme_cells];

    // Each land-containing degree square has a four-byte header followed by
    // square block means. The stored side is in arcminutes per block.
    const auto offset=degree_offsets[y/60*360+x/60];
    const auto side=data_at(offset);
    const int base=int(data_at(offset+1)+256*data_at(offset+2))-500;
    const auto step=data_at(offset+3);
    const auto cell=(y%60)/side*(60/side)+(x%60)/side;
    return base+int(step*data_at(offset+4+cell));
}
} // namespace datapump::satellite
