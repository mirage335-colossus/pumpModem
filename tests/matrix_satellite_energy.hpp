#pragma once

#include "../src/gui/matrix/satellite_energy.hpp"
#include "../src/gui/matrix/satellite_link.hpp"

namespace {
void check_satellite_energy() {
    using namespace datapump;
    using namespace datapump::gui::matrix_ui;
    using datapump::gui::matrix_ui::detail::PassEnergy;
    using datapump::gui::matrix_ui::detail::WordEnergy;
    const auto modes=satellite::catalog();
    const auto rs=std::ranges::find(modes,44909,&satellite::Mode::norad);
    require(rs!=modes.end(),"missing RS-44 energy fixture");
    auto gap=matrix_interruption(*rs);
    gap.minimum_word_seconds=60.;
    auto plan=pass_word_plan(matrix::SatelliteChannel::scheduled(rs->norad),
                             rs->uplink_hz,gap,satellite_page_depth);
    const auto& p=plan.profile;
    const auto n=p.tone_count();
    const auto retained=std::size_t(std::lround(n*(1.-plan.modeled_outage_fraction)));
    const double cutoff=plan.mfsk_minimum_tones;
    require(plan.fits&&p.coded_mfsk&&p.mfsk_interleave_depth()==7&&!p.mfsk_message_words&&
            n%8==0&&retained<n&&retained>cutoff&&cutoff>n/2&&cutoff<7*n/8,
            "missing interrupted seven-lane RS-44 calendar");

    // An unlocated outage can erase the entire bright part. Reversing
    // time cannot improve that guarantee. The planner already charges
    // the energy lost from an otherwise uniform word.
    WordEnergy early,late;
    for(std::size_t k=0;k<n;++k) {
        early.add(k<n-retained?20.:1.);
        late.add(k>=retained?20.:1.);
    }
    require(std::abs(early.usable(plan)-1.)<1.e-7&&std::abs(late.usable(plan)-1.)<1.e-7,
            "an outage was assumed to miss the strongest placements");

    // The following masks explicitly define all variation. Keep the
    // physical calendar but remove the separate unlocated outage.
    plan.modeled_outage_fraction=0.;
    // The squared usable level is the squared mean minus a variance
    // penalty. Evaluate it directly for the known distributions below.
    const auto expected=[&](double mean,double variance) {
        return std::sqrt(mean*mean-variance*cutoff/(n-cutoff));
    };
    const auto db=[](double power){return 10.*std::log10(power);};
    const auto close=[](double a,double b){return std::abs(a-b)<1.e-7;};
    WordEnergy flat,scattered,concentrated,surviving;
    const auto limit=std::size_t(cutoff);
    for(std::size_t k=0;k<n;++k) {
        // Equal mean power, different numbers of surviving placements.
        flat.add(1.);
        scattered.add(k%8?8./7.:0.);
        concentrated.add(k<limit?double(n)/limit:0.);
        surviving.add(k<=limit?double(n)/(limit+1):0.);
    }
    require(close(flat.usable(plan),1.)&&close(scattered.usable(plan),expected(1.,1./7.))&&
            scattered.usable(plan)<flat.usable(plan)&&concentrated.usable(plan)==0.&&
            surviving.usable(plan)>0.&&surviving.usable(plan)<scattered.usable(plan),
            "equal mean power hid MFSK saturation or charged the modeled interruption twice");
    // With m bright placements and n-m unit placements, the optimal
    // clipping ceiling solves (n-m)+m*c=cutoff*c. Substitution into the
    // variance penalty gives this plateau, no matter how bright the peaks.
    const auto m=n/8;
    const double ceiling=(n-m)/(cutoff-m);
    const double plateau=std::sqrt(cutoff*(n-m)/(n*(cutoff-m)));
    double previous=0.;
    for(double peak:{1.,.5*(1.+ceiling),ceiling,10.*ceiling,1000.*ceiling}) {
        WordEnergy bright;
        for(std::size_t k=0;k<n;++k)bright.add(k<m?peak:1.);
        const double delta=peak-1.;
        const double reference=peak>=ceiling?plateau:expected(1.+delta/8.,7.*delta*delta/64.);
        const double level=bright.usable(plan);
        require(close(level,reference)&&level+1.e-10>=previous&&level+1.e-10>=1.,
                "brighter placements reduced usable energy or missed the clipping optimum");
        previous=level;
    }
    PassEnergy constant,blackout,bright_path;
    constant.add(37.);
    require(constant.level(plan,1,0.)==-std::numeric_limits<double>::infinity(),
            "one sample supplied a complete path");
    constant.add(37.);
    // The final half is either absent or a steady, usable physical floor.
    for(double power:{2000.,2000.,0.,0.,0.}) {
        blackout.add(power?db(power):-std::numeric_limits<double>::infinity());
        bright_path.add(db(std::max(power,10.)));
    }
    require(close(constant.level(plan,9,15.),37.)&&
            bright_path.level(plan,1,0.)>=db(10.)&&
            blackout.level(plan,1,0.)==-std::numeric_limits<double>::infinity(),
            "bright intervals erased a sustained floor or rescued too few surviving tones");

    // A linear ramp in power gives equally spaced tone means. Integrate
    // only DATA at the latest legal UTC start, leaving half a grid period
    // unused. Treating setup time as extra DATA would change both moments.
    PassEnergy setting;
    setting.add(db(4000.));
    setting.add(db(1000.));
    const double cadence=std::chrono::duration<double>(p.utc_opening_period()).count();
    const double slack=1.5*cadence;
    const double slope=3000./(plan.word_seconds+slack);
    const double span=slope*plan.word_seconds;
    const double variance=span*span*(1.-1./(n*n))/12.;
    const double first=expected(4000.-.5*span,variance);
    const double delayed=expected(4000.-slope*cadence-.5*span,variance);
    require(delayed<first&&close(setting.level(plan,1,slack),db(delayed)),
            "linear power integration or the delayed UTC opening was mispriced");

    // Nine words at depth seven split 4+5. Generate the physical stripes
    // in time order, independent of the planner's word-to-tone traversal.
    // Every tone returns to 1000 at its edges. Only the final lane of
    // the later group has a midpoint dip to 250, hence a mean of 625.
    PassEnergy page;
    page.add(db(1000.));
    for(unsigned width:{4u,5u})for(unsigned stripe=0;stripe<n;++stripe) {
        const unsigned rotation=p.mfsk_rotation(stripe,width);
        for(unsigned slot=0;slot<width;++slot) {
            const unsigned lane=(slot+width-rotation)%width;
            page.add(db(width==5&&lane==4?250.:1000.));
            page.add(db(1000.));
        }
    }
    require(close(page.level(plan,9,0.),db(625.)),
            "the rotated weak word in the later balanced group was averaged away");
}
}
