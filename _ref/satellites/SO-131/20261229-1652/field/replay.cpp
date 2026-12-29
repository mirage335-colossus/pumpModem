// Repeat the SO-131 field receiver control using the original test conversion.
// Uses the historical capture and test helpers only. No equipment access.
#define main archive_test_main
#include "test_matrix_satellite_recordings.cpp"
#undef main
#include "gui/matrix/satellite_link.hpp"
#include <iomanip>

int main(int argc, char** argv) try {
    using namespace datapump::gui::matrix_ui;
    if (argc>2) throw std::runtime_error("supply at most one fixed center");
    const bool fixed=argc==2;
    const auto catalog=datapump::satellite::catalog();
    const auto mode=std::ranges::find(catalog,101101,&datapump::satellite::Mode::norad);
    if (mode==catalog.end()) throw std::runtime_error("SO-131 unavailable");
    SatelliteSettings settings;
    settings.fill_pass=true;
    const auto plans=pass_receive_plans(*mode,mode->uplink_hz,settings);
    const auto selected=std::ranges::find_if(plans,[](const auto& p) {
        return p.fits && std::abs(p.word_seconds-20.48)<1.e-5
            && p.profile.so131_narrow && p.profile.position_count()==16
            && p.profile.mfsk_interleave_depth()==2 && p.profile.tone_spacing_hz()==62.5;
    });
    if (selected==plans.end()) throw std::runtime_error("field profile changed");
    auto plan=*selected;
    plan.profile.fec_channel=FecChannel::parse("0");
    plan.profile.validate();
    plan.search.compute=Compute::cpu;
    plan.search.workers=2;
    plan.search.quiet_slots=satellite_quiet_slots;
    plan.search.keep_detector=false;

    // Pin the two live snapshots. Never count a disconnection as quiet.
    const std::string stem="captures/AR-02";
    const auto audio=read_adpcm(stem+".adpcm",fixed ? 1562975 : 1551629);
    const auto t0=origin_from_packets(stem+".tsv",.170,fixed ? 4135 : 4105);
    const auto first=std::llround((1798563455.024-t0)*input_rate);
    constexpr std::size_t count=1642560; // 2 + 20.48 + 5*20.48 + 12 seconds
    if (first<64 || first+count+64>audio.size()) throw std::runtime_error("short input");
    const double start=t0+first/double(input_rate);
    const auto dials=read_dials(stem+".dials");
    double dial=0;
    for (const auto& d:dials) if (d.utc<=start) dial=d.hz;
    std::ifstream input("AR.orbit.tsv");
    std::string line;
    std::getline(input,line);
    double epoch=0,t,az,el,range,rate,sun;
    std::vector<OrbitPoint> orbit;
    while (input>>t>>az>>el>>range>>rate>>sun) {
        if (orbit.empty()) epoch=t;
        if (t!=epoch+orbit.size()) throw std::runtime_error("orbit gap");
        orbit.push_back({436888000.*(1.-rate/299792.458)});
    }
    const double center=fixed ? std::stod(argv[1])
        : dial+2400.-interpolated_center(orbit,epoch,start);
    auto iq=recenter_audio(audio,t0,dials,orbit,epoch,first,count,center);
    if (!fixed) iq=acquire({std::move(iq),center},101101);
    std::cout<<std::fixed<<std::setprecision(6)<<(fixed?"fixed":"automatic")
             <<" start="<<start<<" center="<<center;
    const auto result=replay(plan,iq,start,878204813,.150,1004);
    std::cout<<"jumps="<<result.jumps<<std::endl;
    return result.words==1 && result.complete==1 && result.quiet==5 && !result.jumps ? 0 : 1;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<std::endl;
    return 2;
}
