#include "ft_catalog.hpp"

#include <algorithm>

namespace datapump::gui::legacy_ui {
namespace {
constexpr FtQth stations[] = {
#include "ft_catalog_data.inc"
};
static_assert(sizeof(FtQth)==8 && sizeof(stations)<=1024*1024);
static_assert([] {
    std::uint32_t previous=0;
    for(const auto& r:stations) {
        if(r.station<=previous||r.station>=(1u<<28)||!r.grid||r.grid>32400||!r.day)return false;
        previous=r.station;
    }
    return true;
}());
}
std::span<const FtQth> ft_catalog() noexcept {return stations;}

FtAgreement ft_agreement(std::uint32_t station,std::uint16_t grid,
                         std::int64_t slot_ms,bool ineligible) noexcept {
    if(ineligible||!grid||grid>32400||slot_ms<=0)return FtAgreement::neutral;
    const auto rows=ft_catalog();
    const auto row=std::lower_bound(rows.begin(),rows.end(),station,
        [](const FtQth& a,std::uint32_t b){return a.station<b;});
    if(row==rows.end()||row->station!=station)return FtAgreement::neutral;
    // Use the host-derived slot date, never a date in a received message.
    // The two-year horizon is an aging policy, not an oscillator estimate.
    const auto age=slot_ms/86400000-row->day;
    if(age<0||age>=730)return FtAgreement::neutral;
    return row->grid==grid?FtAgreement::match:FtAgreement::conflict;
}
}
