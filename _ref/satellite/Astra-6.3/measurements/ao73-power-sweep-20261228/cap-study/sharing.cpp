// Offline comparison of shared gain reduction. See sharing.md.
#include "station.hpp"
#include "datapump/satellite/gp.hpp"
#include "datapump/satellite/noise.hpp"
#include <array>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string_view>
#include <vector>

using namespace std;
using namespace field;
using Track=vector<sat::Position>;

// Synthetic grazing passes with identical peak elevation. A spherical,
// nonrotating Earth isolates altitude, speed, slant range and dwell time.
Track grazing(double altitude) {
    constexpr double earth=6371., mu=398600.4418, peak=20*rad;
    const double r=earth+altitude, n=sqrt(mu/(r*r*r));
    const double closest=acos(earth/r*cos(peak))-peak;
    Track result;
    for (int t=-1800;t<=1800;++t) {
        const double c=cos(closest)*cos(n*t);
        const double range=hypot(r*c-earth,r*sqrt(1-c*c));
        const double elevation=asin((r*c-earth)/range)/rad;
        if (elevation>=5) result.push_back({0,0,altitude,0,elevation,range,0});
    }
    if (result.empty() || abs(result.at(result.size()/2).elevation_deg-20)>1e-6)
        throw runtime_error("grazing geometry");
    return result;
}

struct Pattern {
    string_view name;
    int center;
    double relative_db(const sat::Position& p) const {
        if (center==-1) return vertical(p);
        if (center==0) return 0; // Broad upper envelope, including a filled high-angle null.
        // Stylized elevation cuts, normalized at the lobe. No dBi read off the diagram.
        const double x=(p.elevation_deg-center)/10.;
        return max(-12.,-3*x*x);
    }
};

struct Duration {
    int samples=0,run=0,longest=0;
    void update(bool active) {
        run=active?run+1:0;
        samples+=active;
        longest=max(longest,run);
    }
};

struct Slope {
    string_view name;
    sat::RelayGainBasis basis;
    double delta;
};

void compare(ostream& out, ostream& series, const sat::Mode& mode, string_view geometry,
             const Track& track, Pattern pattern, Slope slope, double traffic, bool clear, bool fixed) {
    sat::RelayModel model;
    model.gain_basis=slope.basis;
    model.gain_delta_db=slope.delta;
    model.background=traffic;
    const auto payload=sat::transponder(mode);
    double max_demand=0,max_share=0,max_loss=0,sum=0;
    int in_band=0;
    Duration one,three,half;
    for (const auto& p:track) {
        const double watts=fixed ? 35. : step(mode.uplink_hz,proposed(p.elevation_deg));
        const double eirp=10*log10(watts)-1.5+pattern.relative_db(p);
        // Cancel only the illustrative low-elevation terrain term in clear cases.
        const double remove=clear ? sat::path_loss_db(mode.uplink_hz,p.range_km,p.elevation_deg)
            -sat::free_space_loss_db(mode.uplink_hz,p.range_km)-sat::polarization_allowance_db : 0.;
        // Only spacecraft quantities are used. The second position supplies its altitude.
        const auto link=sat::relay_budget(mode,p,p,{eirp+remove,payload},0,
                                           sat::NoiseEnvironment::typical,{},model);
        const double available=link.available_eirp_watts;
        const double base=(link.noise_demand_eirp_watts+traffic*payload.shared_eirp_watts())/available;
        const double demand=pow(10.,link.demand_eirp_dbw/10.)/available;
        const double share=pow(10.,link.carrier_eirp_dbw/10.)/available;
        const double loss=link.compression_db-10*log10(max(1.,base));
        if (!(available>0 && isfinite(loss) && loss>=-1e-10 && share>=0 && share<=1.00000001 &&
              abs(loss-10*log10(max(1.,base+demand)/max(1.,base)))<1e-9 &&
              abs(share-demand/max(1.,base+demand))<1e-9))
            throw runtime_error("shared budget mismatch");
        in_band+=p.elevation_deg>=15 && p.elevation_deg<30;
        sum+=demand;
        max_demand=max(max_demand,demand);
        max_share=max(max_share,share);
        max_loss=max(max_loss,loss);
        one.update(loss>=1);
        three.update(loss>=3);
        half.update(share>=.5);
        if (pattern.center==20 && traffic==.9 && !clear)
            series<<geometry<<','<<slope.name<<','<<fixed<<','<<p.elevation_deg<<','<<p.range_km
                  <<','<<watts<<','<<base<<','<<demand<<','<<share<<','<<loss<<'\n';
    }
    out<<geometry<<','<<pattern.name<<','<<slope.name<<','<<traffic<<','<<clear<<','<<fixed
       <<','<<track.size()<<','<<in_band<<','<<sum/track.size()<<','<<max_demand<<','<<max_share
       <<','<<max_loss;
    for (auto d : {one,three,half}) out<<','<<d.samples<<','<<d.longest;
    out<<'\n';
}

int main() try {
    ifstream kvn("../orbits/AMSAT-GP.kvn");
    const auto orbits=sat::parse_gp_kvn(string(istreambuf_iterator<char>(kvn),{}));
    const auto modes=sat::catalog();
    const auto it=ranges::find(modes,39444,&sat::Mode::norad);
    if (it==modes.end()) throw runtime_error("missing reference");
    const sat::Orbit orbit(orbits.at(it->norad));
    Track actual;
    for (long t=day_start+22*3600+900;t<=day_start+22*3600+1680;++t) {
        const auto p=orbit.at(t,tx).value(), q=orbit.at(t,rx).value();
        if (min(p.elevation_deg,q.elevation_deg)>=5.) actual.push_back(p);
    }
    if (actual.size()!=507) throw runtime_error("archived overlap");
    using enum sat::RelayGainBasis;
    const Slope gains[]={{"nominal",profile,0},{"plus13",profile,13},
                         {"idle20",idle_minus20,0},{"idle12",idle_minus12,0}};
    const Pattern patterns[]={{"vertical",-1},{"lobe12",12},{"lobe20",20},{"lobe32",32},{"broad",0}};
    ofstream out("sharing.csv");
    out<<"geometry,pattern,slope,traffic,clear,fixed,samples,band15_30,mean_demand,peak_demand,"
          "peak_share,peak_loss_db,ge1_s,longest1_s,ge3_s,longest3_s,half_s,longest_half_s\n"
       <<fixed<<setprecision(8);
    // Optional plot input on stdout. Data ordered by time within each group.
    cout<<"geometry,slope,fixed,el_deg,range_km,watts,base,demand,share,loss_db\n"<<fixed<<setprecision(8);
    for (const auto& [name,track] : {pair{"evening",actual},pair{"low550",grazing(550)},
                                     pair{"high1350",grazing(1350)}})
        for (const auto& pat:patterns) for (const auto& g:gains)
            for (double traffic:{.25,.90,1.0}) for (bool clear:{false,true}) for (bool full:{false,true})
                compare(out,cout,*it,name,track,pat,g,traffic,clear,full);
    if (!out.flush() || !cout.flush()) throw runtime_error("sharing output");
} catch(const exception& ex) {
    cerr<<ex.what()<<'\n';
    return 1;
}
