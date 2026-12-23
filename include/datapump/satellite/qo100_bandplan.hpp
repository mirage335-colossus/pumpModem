#pragma once

namespace datapump::satellite {

// AMSAT-DL NB plan, spacecraft uplink Hz. Use the entire estimated
// occupied interval, including edges. Advisory only, not a spectral mask
// measurement or a determination of authority to use the transponder.
enum class Qo100Emission { digital, cw, voice };
enum class Qo100Window { outside, narrow, wide, cw };
inline Qo100Window qo100_window(double low,double high,Qo100Emission mode) {
    using W=Qo100Window;
    const auto inside=[&](double a,double b){return low<=high&&low>=a&&high<=b;};
    if(mode==Qo100Emission::cw&&inside(2400005000.,2400040000.))return W::cw;
    if(high-low>2700.)return W::outside;
    if(inside(2400365000.,2400490000.))return W::wide;
    if(mode==Qo100Emission::voice)
        return inside(2400150000.,2400245000.)||inside(2400255000.,2400350000.)?W::wide:W::outside;
    if(mode!=Qo100Emission::digital)return W::outside;
    if(inside(2400040000.,2400080000.)&&high-low<=500.)return W::narrow;
    return inside(2400080000.,2400150000.)?W::wide:W::outside;
}
}
