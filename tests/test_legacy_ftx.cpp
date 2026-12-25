#include "datapump/legacy/ftx.hpp"
#include "../src/legacy/ftx_search.hpp"
#include "../src/legacy/ftx_calibration.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <numbers>
#include <random>
#include <set>
#include <stdexcept>
#include <tuple>

using namespace datapump::legacy;
namespace {
void check(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
std::vector<float> tone_path(Mode mode,std::span<const double> tones,std::size_t chunk) {
    Config config;config.mode=mode;config.carrier_hz=1500;
    int echoes=0;
    Transmitter tx(config,"CQ K1ABC FN42",[&](std::string_view){++echoes;},tones);
    std::vector<float> result,block(chunk);
    while(const auto n=tx.read(block))
        result.insert(result.end(),block.begin(),block.begin()+static_cast<std::ptrdiff_t>(n));
    check(echoes==1,"FT tone path changed transmit callback");
    return result;
}
void tone_paths() {
    for(const auto mode:{Mode::ft4,Mode::ft8}) {
        const auto fixed=tone_path(mode,{},733);
        const std::array<double,2> constant{1500,1500};
        check(fixed==tone_path(mode,constant,147),"constant FT tone path changed waveform");
        const std::array<double,3> path{1472,1518,1493};
        const auto moved=tone_path(mode,path,733);
        check(moved==tone_path(mode,path,127)&&moved.size()==fixed.size(),"FT tone path depends on read chunks");
        const auto base=ftx_baseband(mode,"CQ K1ABC FN42");
        check(base.size()==moved.size(),"FT tone path changed duration");
        const double half=double(base.size())/2.;
        for(std::size_t n=0;n<base.size();++n) {
            // Independent integral of the two linear frequency segments.
            const double t=double(n),a=std::min(t,half),b=std::max(0.,t-half);
            const double cycles=(1472*a+46*a*a/(2*half)+1518*b-25*b*b/(2*half))/sample_rate;
            const auto expected=.8*std::imag(std::complex<double>(base[n])*std::polar(1.,2*std::numbers::pi*cycles));
            check(std::abs(moved[n]-expected)<.00006,"FT tone path phase differs from integrated frequency");
        }
    }
    Config config;config.mode=Mode::ft4;
    const auto rejected=[&](Config c,std::vector<double> tones) {
        try {Transmitter tx(c,"CQ K1ABC FN42",{},tones);return false;}
        catch(const std::invalid_argument&) {return true;}
    };
    check(rejected(config,{1500})&&rejected(config,std::vector<double>(514,1500))&&
          rejected(config,{1500,std::numeric_limits<double>::quiet_NaN()})&&
          rejected(config,{1500,3900})&&rejected(config,{49,1500}),"invalid FT tone path accepted");
    config.mode=Mode::bpsk31;
    check(rejected(config,{1500,1500}),"non-FT tone path accepted");
}
std::vector<float> transmit(Mode mode,double frequency,std::string text) {
    Config config;config.mode=mode;config.carrier_hz=frequency;
    std::string echo;
    auto transmitter=detail::ftx_transmitter(config,std::move(text),[&](std::string_view part){echo+=part;});
    std::vector<float> result,block(733);
    while(const auto count=transmitter->read(block))result.insert(result.end(),block.begin(),block.begin()+static_cast<std::ptrdiff_t>(count));
    check(!echo.empty(),"FT transmitter failed to acknowledge emitted text");
    check(result.size()==(mode==Mode::ft8?101120u:40320u),"FT waveform has the wrong physical duration");
    check(std::all_of(result.begin(),result.end(),[](float value){return std::isfinite(value)&&std::abs(value)<=.80001f;}),"Invalid FT waveform sample");
    check(std::abs(result.front())<1e-5&&std::abs(result.back())<1e-4,"FT waveform lacks its standard endpoint ramps");
    return result;
}
struct Results {std::set<std::string> text,additional;FtxStatistics stats;};
void physical_envelopes() {
    // QEX 2020 p.10 and WSJT-X gen_ft4wave/gen_ft8wave define different
    // physical tapers. The FT4 leading R and its next Costas tone are both 0.
    // FT8 starts with tone 3. Choose base frequencies that put each leading
    // ramp at 1000 Hz, independently of the modem's demodulator or FFT.
    for(const auto mode:{Mode::ft8,Mode::ft4}) {
        const auto pcm=transmit(mode,mode==Mode::ft8?981.25:1000.,"CQ K1ABC FN42");
        const std::size_t ramp=mode==Mode::ft8?160:384;
        for(std::size_t n=2;n<ramp;n+=8) {
            // At 1000 Hz these indices are positive carrier peaks. The
            // expected scalar samples therefore directly measure envelope.
            const double expected=.8*(.5-.5*std::cos(std::numbers::pi*n/ramp));
            check(std::abs(pcm[n]-expected)<2e-5,mode==Mode::ft8?
                "FT8 physical ramp differs from its standard 20 ms raised cosine":
                "FT4 physical ramp differs from its standard 48 ms raised cosine");
        }
        double trailing_energy=0;
        for(std::size_t n=pcm.size()-ramp;n<pcm.size();++n)trailing_energy+=pcm[n]*pcm[n];
        // Mean squared raised cosine is 3/8 and the real carrier contributes
        // 1/2. A few-percent allowance covers its finite-cycle phase term.
        const double expected_energy=.8*.8*ramp*3/16;
        check(std::abs(trailing_energy-expected_energy)<.05*expected_energy,"FT trailing ramp does not span the standard physical interval");
    }
}
Results receive(std::span<const float> pcm,bool historical) {
    Results result;
    FtxBrowser browser(historical,[&](Config config,std::string_view text) {
        check(config.mode==Mode::ft8||config.mode==Mode::ft4,"FT browser reported another mode");
        check(config.carrier_hz>=0&&config.carrier_hz<3900,"FT browser reported an invalid carrier");
        result.text.emplace(text);
        if(config.historical_search)result.additional.emplace(text);
    });
    // Irregular blocks exercise persistent FFT preparation and symbol assembly.
    for(std::size_t offset=0;offset<pcm.size();offset+=733)
        browser.push(pcm.subspan(offset,std::min<std::size_t>(733,pcm.size()-offset)));
    result.stats=browser.statistics();return result;
}
std::vector<float> fixture(const char* filename) {
    const auto path=std::filesystem::path(__FILE__).parent_path()/"fixtures"/"legacy"/filename;
    std::ifstream input(path,std::ios::binary);
    check(static_cast<bool>(input),"Cannot open independent FT capture");
    std::vector<float> result;
    char pair[2];
    while(input.read(pair,2)) {
        const auto value=static_cast<std::uint16_t>(static_cast<unsigned char>(pair[0]))|
            static_cast<std::uint16_t>(static_cast<unsigned char>(pair[1]))<<8;
        result.push_back(static_cast<std::int16_t>(value)/32768.f);
    }
    result.resize(result.size()+3*sample_rate);
    return result;
}
void numeric_grid_calibration() {
    struct Seen {std::string text;std::uint16_t grid=0;Mode mode=Mode::ft8;bool catalog_ineligible=false;};
    std::vector<Seen> seen;
    FtxBrowser browser(false,[&](Config config,std::string_view text,std::int64_t,bool,
                                  std::optional<FtxCalibration> fit) {
        if(fit)seen.push_back({std::string(text),fit->grid4,config.mode,fit->catalog_ineligible});
    });
    browser.calibration_enabled(true);
    const auto add=[&](Mode mode,std::string_view text,double carrier) {
        const auto base=ftx_baseband(mode,text);
        std::vector<float> pcm(2*sample_rate);
        for(std::size_t n=0;n<base.size();++n) {
            const auto phase=float(2*std::numbers::pi*carrier*n/sample_rate);
            pcm.push_back(.35f*std::imag(base[n]*std::polar(1.f,phase)));
        }
        pcm.resize(pcm.size()+3*sample_rate);
        browser.push(pcm);
    };
    add(Mode::ft8,"CQ K1ABC FN42",1512.5);
    check(std::ranges::any_of(seen,[](const Seen& item) {
        return item.text=="CQ K1ABC FN42"&&item.grid==10343&&item.mode==Mode::ft8&&
            !item.catalog_ineligible;
    }),"FT8 calibration did not carry its validated numeric Maidenhead grid");
    for(const auto mode:{Mode::ft8,Mode::ft4}) {
        for(const auto suffix:{"/P","/R"}) {
            browser.reset();seen.clear();
            const std::string message=std::string("CQ K1ABC")+suffix+" FN42";
            add(mode,message,1512.5);
            check(std::ranges::any_of(seen,[&](const Seen& item) {
                return item.text==message&&item.grid==10343&&item.mode==mode&&item.catalog_ineligible;
            }),"Portable or repeater-suffixed FT sender was eligible for catalog preference");
        }
    }
    seen.clear();browser.reset();
    add(Mode::ft4,"CQ K1ABC -10",1731.5);
    check(std::ranges::any_of(seen,[](const Seen& item) {
        return item.text=="CQ K1ABC -10"&&item.grid==0&&item.mode==Mode::ft4&&
            !item.catalog_ineligible;
    }),"FT report was misclassified as a numeric Maidenhead grid");
}
void independent_audio() {
    const auto ft8=receive(fixture("ft8-wsjtx-210703_133430.s16le"),false);
    check(ft8.text.contains("W1FC F5BZB -08")&&ft8.text.contains("CQ F5RXL IN94")&&
        ft8.text.contains("K1JT HA0DU KN07"),"Independent WSJT-X FT8 capture did not decode");
    const auto ft4=receive(fixture("ft4-wsjtx-000000_000002.s16le"),false);
    check(ft4.text.contains("CQ RU N9OY EN43")&&ft4.text.contains("K4SQC VE3RX RR73")&&
        ft4.text.contains("CQ RU W1QA FN32"),"Independent WSJT-X FT4 capture did not decode");
    check(ft4.text.contains("NI6G W7DRW 569 AZ")&&ft4.text.contains("HB9BUN KG4W R 549 VA")&&
        ft4.text.contains("K1JT WB4HXE 559 GA"),"FT Roundup exchanges were lost or incorrectly unpacked");
    check(ft4.stats.decoded==ft4.text.size(),"Overlapping windows duplicated one FT4 transmission");
}
void highland_ft4() {
    // Each weak burst must also work from a cold start. There is no
    // preceding call, UTC alignment input, or known text in the decoder.
    for(const auto* file:{"ft4-highland-261223_143022.s16le","ft4-highland-261223_143037.s16le"}) {
        const auto pcm=fixture(file);
        const auto result=receive(pcm,true);
        check(result.stats.decoded==1&&result.text.contains("CQ KD2YIB FN22"),
              "Independent weak FT4 burst missed or duplicated");
        check(result.stats.contrast_refinements>0&&result.stats.contrast_refinements<=6*result.stats.windows&&
              !result.stats.repeat_refinements,"Cold-start FT4 exceeded its search budget");
    }
    // Two different messages on the same carrier, separated by a silent
    // slot. The next same-parity slot is also silent.
    auto pcm=fixture("ft4-highland-261223_142852.s16le");
    pcm.resize(15*sample_rate);
    const auto next=fixture("ft4-highland-261223_142907.s16le");
    pcm.insert(pcm.end(),next.begin(),next.end());
    pcm.resize(38*sample_rate);
    unsigned reports=0,signoffs=0;
    FtxBrowser browser(true,[&](Config c,std::string_view text,std::int64_t at,bool grid) {
        check(c.mode==Mode::ft4&&at>=0&&(at<sample_rate||
              (at>=15*sample_rate&&at<16*sample_rate)),"FT4 history invented a burst in a silent slot");
        if(text=="WB0WQS NF3R +15") {
            check(at<sample_rate&&!grid,"FT4 report lost its time or type");
            ++reports;
        } else if(text=="WB0WQS NF3R RR73") {
            check(at>=15*sample_rate&&std::abs(c.carrier_hz-1421)<6,"FT4 signoff lost its time or carrier");
            ++signoffs;
        } else check(text=="CQ KD2YIB FN22","Unexpected FT4 text in Highland audio");
    });
    browser.push(pcm);
    const auto stats=browser.statistics();
    check(reports==1&&signoffs==1&&stats.repeat_refinements>0&&stats.repeat_refinements<=4*stats.windows,
          "FT4 repeat search missed a changed payload or exceeded its budget");
    browser.reset();
    browser.push(std::span<const float>(pcm).last(16*sample_rate));
    const auto reset=browser.statistics();
    check(!reset.repeat_refinements&&!reset.decoded,"FT4 history crossed a reset");
}
void ft4_repeat_interference() {
    // A real decode arms later timing hypotheses. The entire remainder
    // contains noise and a carrier inside the first symbol's tone bin.
    constexpr double carrier=1354.;
    const auto burst=transmit(Mode::ft4,carrier,"CQ K1ABC FN42");
    std::vector<float> pcm(38*sample_rate);
    std::copy(burst.begin(),burst.end(),pcm.begin()+sample_rate/2);
    std::mt19937 random(331798);
    std::normal_distribution<float> noise(0,.08f);
    for(std::size_t n=7*sample_rate;n<pcm.size();++n)
        pcm[n]=noise(random)+.15f*float(std::sin(2*std::numbers::pi*(carrier+4)*n/sample_rate));
    FtxBrowser browser(true,[](Config c,std::string_view text,std::int64_t start,bool) {
        check(c.mode==Mode::ft4&&text=="CQ K1ABC FN42"&&std::abs(start-sample_rate/2)<384,
              "FT4 repeat search reported a message in interference");
    });
    for(int n=0;n<38;++n) {
        browser.push(std::span<const float>(pcm).subspan(n*sample_rate,sample_rate));
        if(n==7||n==22||n==37) {
            const auto stats=browser.statistics();
            check(stats.decoded==1&&stats.repeat_refinements==std::uint64_t((n-7)/15),
                  "FT4 history did not try each repeat once, or duplicated a decode");
        }
    }
}
void unsupported_format() {
    // Synthetic i3=0, n3=3 Field Day codeword. The pinned FT4 encoder
    // produced these tones from 0c2830887395111100c0. Use continuous-phase
    // FSK here to check the receive path without adding a transmit format.
    constexpr std::string_view symbols=
        "001321013121332310220200201221330110230103223233213121300323002131223103002323201000312202000123302032010";
    static_assert(symbols.size()==105);
    std::vector<float> pcm(sample_rate/2);
    double phase=0;
    for(char symbol:symbols)for(int i=0;i<384;++i) {
        pcm.push_back(static_cast<float>(.65*std::sin(phase)));
        phase+=2*std::numbers::pi*(1250./sample_rate+(symbol-'0')/384.);
    }
    pcm.resize(pcm.size()+3*sample_rate);
    unsigned observations=0;
    FtxBrowser browser(true,[&](Config config,std::string_view text) {
        check(config.mode==Mode::ft4&&std::abs(config.carrier_hz-1250)<11&&text=="[unsupported format]",
            "Unsupported FT carrier lost its location or invented text");
        ++observations;
    });
    browser.push(pcm);
    check(observations==1,"Unsupported FT carrier was hidden or duplicated");
}
void historical_near_far(Mode mode,double separation,double weak_gain,double noise) {
    auto strong=transmit(mode,1234.5,"CQ K1ABC FN42");
    const auto weak=transmit(mode,1234.5+separation,"CQ W9XYZ EN37");
    std::mt19937 random(1976);std::normal_distribution<float> normal(0,static_cast<float>(noise));
    std::vector<float> pcm(static_cast<std::size_t>(.7*sample_rate),0);
    for(std::size_t n=0;n<strong.size();++n)pcm.push_back(strong[n]+static_cast<float>(weak_gain)*weak[n]+normal(random));
    pcm.resize(pcm.size()+3*sample_rate);
    const auto standard=receive(pcm,false),historical=receive(pcm,true);
    check(standard.text.contains("CQ K1ABC FN42"),"Near/far strong FT signal was missed");
    check(!standard.text.contains("CQ W9XYZ EN37"),"Near/far fixture no longer distinguishes historical work");
    check(historical.text.contains("CQ K1ABC FN42")&&historical.text.contains("CQ W9XYZ EN37"),"Retained FT subtraction failed to recover the weak overlapping signal");
    check(historical.stats.subtractions>0&&historical.stats.historical_decoded>0,"Historical result did not execute retained-waveform subtraction");
    check(standard.additional.empty()&&historical.additional.contains("CQ W9XYZ EN37")&&
        !historical.additional.contains("CQ K1ABC FN42"),"Ordinary and second-pass FT decodes were not distinguished");
}
void weak_ft4_group() {
    // Independent of the recorded four-caller RS-44 replay. Five off-grid
    // simultaneous frames in repeatable noise, with no prior call hints.
    std::vector<float> pcm(8*sample_rate);
    std::mt19937 rng(419);
    for(auto& v:pcm) {
        int sum=0;
        for(int j=0;j<12;++j)sum+=static_cast<int>(rng()>>16);
        v=.1f*(sum-393210)/65536.f;
    }
    constexpr double tones[]={452.6,973.5,1417.4,1754.2,2331.5};
    constexpr const char* messages[]={"CQ K1ABC FN42","CQ W9XYZ EN37","CQ N1ABC FN42",
                                      "CQ VK2ABC QF56","CQ W8ABC EN90"};
    constexpr int start=3621;
    for(std::size_t i=0;i<std::size(tones);++i) {
        const auto wave=ftx_baseband(Mode::ft4,messages[i]);
        for(std::size_t n=0;n<wave.size();++n) {
            const auto phase=float(2*std::numbers::pi*tones[i]*n/sample_rate);
            pcm[start+n]+=float(.013+.002*i)*std::imag(wave[n]*std::polar(1.f,phase));
        }
    }
    std::set<std::string> heard;
    FtxBrowser browser(true,[&](Config c,std::string_view text,std::int64_t at,bool grid) {
        const auto it=std::find(std::begin(messages),std::end(messages),text);
        check(c.mode==Mode::ft4&&grid&&it!=std::end(messages)&&heard.emplace(text).second,
              "Unexpected or duplicate weak FT4 result");
        check(std::abs(c.carrier_hz-tones[it-std::begin(messages)])<5&&std::abs(at-start)<96,
              "Weak FT4 tone or timing lost");
    },true,false);
    browser.push(pcm);
    check(heard.contains(messages[2])&&heard.contains(messages[3])&&heard.contains(messages[4]),
          "Intensive FT4 missed the weaker simultaneous callers");
}
void historical_affine(Mode mode,double slope) {
    // One off-grid frame on a sloping carrier. Integrate frequency directly
    // in the fixture, independently of the decoder's quantized drift bank.
    const auto baseband=ftx_baseband(mode,"CQ N1ABC FN42");
    constexpr int offset=4197;
    constexpr double center=1287.3;
    std::mt19937 random(1947);
    std::normal_distribution<float> noise(0,.1f);
    std::vector<float> pcm(baseband.size()+offset+2*sample_rate);
    for(auto& sample:pcm)sample=noise(random);
    for(std::size_t n=0;n<baseband.size();++n) {
        const double t=(double(n)-.5*baseband.size())/sample_rate;
        const double phase=2*std::numbers::pi*(center+.5*slope*t)*t;
        pcm[offset+n]+=.25f*std::imag(baseband[n]*std::polar(1.f,float(phase)));
    }
    const int period=mode==Mode::ft4?384:1280;
    for(bool intensive:{false,true}) {
        unsigned hits=0;
        FtxBrowser browser(intensive,[&](Config c,std::string_view text,std::int64_t start,bool grid) {
            check(c.mode==mode&&text=="CQ N1ABC FN42"&&grid,"Unexpected historical trajectory decode");
            check(intensive&&c.historical_search,"Displaced trajectory no longer distinguishes the extra pass");
            check(std::abs(start-offset)<period/2&&std::abs(c.carrier_hz-center)<.5*sample_rate/period,
                  "Trajectory result lost frame origin or reported an endpoint frequency");
            ++hits;
        },true); // Include the ordinary PCM refinement as the baseline.
        for(std::size_t at=0;at<pcm.size();at+=733)
            browser.push(std::span<const float>(pcm).subspan(at,std::min<std::size_t>(733,pcm.size()-at)));
        const auto stats=browser.statistics();
        check(hits==unsigned(intensive)&&stats.historical_decoded==hits,
              "Intensive trajectory search failed to add exactly one complete FT signal");
        check((stats.trajectory_windows!=0)==intensive&&(stats.trajectory_refinements!=0)==intensive&&
              stats.trajectory_windows<=48*stats.windows&&stats.trajectory_refinements<=44*stats.windows&&
              stats.contrast_refinements<=(intensive?6:0)*stats.windows&&
              stats.repeat_refinements<=(intensive?4:0)*stats.windows,
              "Historical trajectory work escaped the per-window bounds");
        check(!stats.gpu_windows&&stats.gpu_status=="CPU","CPU FT history dispatched GPU work");
        browser.reset();
        check(!browser.statistics().trajectory_windows&&!browser.statistics().trajectory_refinements,
              "Reset retained trajectory work from a previous capture");
    }
}
void broad_mixed_search() {
    const auto ft8=transmit(Mode::ft8,567.8,"CQ K1ABC FN42"),ft4=transmit(Mode::ft4,2789.4,"CQ W9XYZ EN37");
    std::vector<float> pcm(21*sample_rate);
    // Reception begins without UTC alignment. One FT4 transmission crosses a
    // later rolling search boundary while the independent FT8 signal continues.
    const std::size_t ft8_start=3291,ft4_start=71459;
    for(std::size_t n=0;n<ft8.size();++n)pcm[ft8_start+n]+=.5f*ft8[n];
    for(std::size_t n=0;n<ft4.size();++n)pcm[ft4_start+n]+=.5f*ft4[n];
    const auto result=receive(pcm,false);
    check(result.text.contains("CQ K1ABC FN42")&&result.text.contains("CQ W9XYZ EN37"),"Mixed off-grid FT signals were missed");
    check(result.stats.decoded==2,"Rolling FT search duplicated the mixed transmissions");
}
void quiet_and_noise() {
    std::vector<float> pcm(24*sample_rate);
    check(receive(pcm,true).text.empty(),"Quiet PCM produced a false FT message");
    std::mt19937 random(48321);std::normal_distribution<float> noise(0,.15f);
    for(auto& value:pcm)value=noise(random);
    pcm[12]=std::numeric_limits<float>::quiet_NaN();pcm[500]=std::numeric_limits<float>::infinity();
    check(receive(pcm,true).text.empty(),"Noise-only PCM produced a false FT message");
}
void search_backend(bool require_gpu) {
    // Include partially observed groups, edge tones, signed division, ties,
    // every search phase and both full-width and drift-search geometries.
    detail::FtxSearch search(true);
    std::mt19937 random(1242);
    for(const bool ft4:{false,true})for(const bool small:{false,true}) {
        const int blocks=ft4?166:100,bins=small?13:(ft4?188:625);
        std::vector<std::uint8_t> mag(static_cast<std::size_t>(blocks*4*bins));
        ftx_waterfall_t wf{blocks,blocks,bins,2,2,mag.data(),4*bins,ft4?FTX_PROTOCOL_FT4:FTX_PROTOCOL_FT8};
        for(auto& value:mag)value=static_cast<std::uint8_t>(random());
        const int first=ft4?-5:-7,last=blocks-(ft4?99:71);
        for(int threshold:{-255,10,0}) {
            if(!threshold)std::fill(mag.begin(),mag.end(),123);
            const int limit=small?4*(last-first)*bins:240;
            std::vector<ftx_candidate_t> cpu(limit),actual(limit);
            const int n=ftx_find_candidates_range(&wf,limit,cpu.data(),threshold,first,last);
            const int m=search.find(wf,limit,actual.data(),threshold,first,last);
            auto fields=[](const auto& c){return std::tie(c.score,c.time_offset,c.freq_offset,c.time_sub,c.freq_sub);};
            check(n==m,"FT backend changed the number of search results");
            for(int i=0;i<n;++i)check(fields(cpu[i])==fields(actual[i]),"FT backend changed a hypothesis or tie order");
        }
    }
    std::cout<<search.status<<" · "<<search.gpu_windows<<" GPU candidate searches\n";
    if(require_gpu)check(search.gpu_windows==12&&search.status.starts_with("Vulkan"),"Physical FT GPU dispatch required");
    else check(!search.gpu_windows&&search.status.starts_with("CPU fallback"),"Unavailable GPU needs explicit fallback");

    // Toggle during an unfinished packet. Compare timing, frequency, grid,
    // payload order and pass attribution through the actual decoder.
    using Message=std::tuple<Mode,double,std::string,std::int64_t,bool,bool>;
    for(const bool historical:{false,true}) {
        std::vector<Message> expected,observed;
        auto record=[](auto& list) {
            return [&list](Config c,std::string_view text,std::int64_t at,bool grid) {
                list.emplace_back(c.mode,c.carrier_hz,text,at,grid,c.historical_search);
            };
        };
        FtxBrowser cpu(historical,record(expected),!historical),other(historical,record(observed),!historical);
        for(const auto name:{"ft4-wsjtx-000000_000002.s16le","ft8-wsjtx-210703_133430.s16le"}) {
            cpu.reset();other.reset();other.gpu_enabled(false);
            check(other.statistics().gpu_status=="CPU"&&!other.statistics().gpu_windows,"FT search reset retained stale GPU counts");
            expected.clear();observed.clear();
            const auto pcm=fixture(name);
            cpu.push(pcm);
            const auto view=std::span<const float>(pcm);
            other.push(view.first(sample_rate*3));other.gpu_enabled(true);other.push(view.subspan(sample_rate*3));
            const auto a=cpu.statistics(),b=other.statistics();
            check(!expected.empty()&&expected==observed&&a.candidates==b.candidates&&a.windows==b.windows&&
                a.subtractions==b.subtractions&&a.trajectory_windows==b.trajectory_windows&&
                a.trajectory_refinements==b.trajectory_refinements&&
                a.contrast_refinements==b.contrast_refinements&&a.repeat_refinements==b.repeat_refinements,
                "FT backend transition changed capture results");
            check((b.trajectory_windows>0)==historical,"Historical FT trajectory pass missing or active during ordinary search");
            if(require_gpu&&historical)check(b.gpu_windows>=b.trajectory_windows+2*b.windows,
                "Intensive FT synchronization did not reach the GPU");
            if(require_gpu)check(b.gpu_windows>b.windows&&b.gpu_status.starts_with("Vulkan"),"Live drift or historical GPU search missing");
            else check(!b.gpu_windows&&b.gpu_status.starts_with("CPU fallback"),"FT browser hid a CPU fallback");
            std::cout<<name<<(historical?" historical":" live")<<" · "<<a.decoded<<" messages · "<<b.gpu_windows<<" GPU searches\n";
        }
    }
}
void packing() {
    transmit(Mode::ft8,1500,"hello world");
    transmit(Mode::ft4,1500,"K1ABC W9XYZ R FN42");
    transmit(Mode::ft4,1500,"K1ABC W9XYZ R-50");
    transmit(Mode::ft8,1500,"K1ABC W9XYZ +50");
    for(const auto text:{"CQ K1ABC BAD!","this is much too long for free text","CQ K1ABC FN42\n"}) {
        bool rejected=false;
        try {transmit(Mode::ft4,1500,text);}catch(const std::invalid_argument&){rejected=true;}
        check(rejected,"FT packing silently changed unsupported text");
    }
}
std::vector<float> clock_signal(Mode mode,double ppm,double carrier,double drift,double noise=0.,
                                std::string_view message="CQ K1ABC FN42") {
    const auto source=ftx_baseband(mode,message);
    constexpr double start=4000.38;
    const double clock=1+ppm*1e-6;
    std::mt19937 random(14981);
    std::normal_distribution<double> gaussian(0,noise?noise:1.);
    std::vector<float> pcm(source.size()+8000);
    for(unsigned n=0;n<pcm.size();++n) {
        const double at=(n-start)/clock;
        if(at>=0&&at+1<source.size()) {
            const auto i=static_cast<unsigned>(at);
            const double fraction=at-i,t=(n-start)/sample_rate,u=t-.5*source.size()/sample_rate;
            const auto source_value=std::complex<double>(source[i])*(1-fraction)+
                std::complex<double>(source[i+1])*fraction;
            pcm[n]=float(.45*std::real(source_value*std::polar(1.,
                2*std::numbers::pi*(carrier*t+.5*drift*u*u)+.77)));
        }
        if(noise)pcm[n]+=float(gaussian(random));
    }
    return pcm;
}
void clock_calibration() {
    for(auto mode:{Mode::ft8,Mode::ft4}) {
        const auto source=ftx_baseband(mode,"CQ K1ABC FN42");
        const int period=mode==Mode::ft8?1280:384;
        for(double ppm:{-40.,-6.,30.,150.})for(double carrier:{537.5,1500.37}) {
            const auto pcm=clock_signal(mode,ppm,carrier,.14,.001);
            detail::FtxClockFit fitter(pcm,source,period);
            const auto fit=fitter.fit(4000+period/8,carrier-.4,.14);
            check(fit&&fit->sample_error_ppm>0&&std::abs(fit->sample_ppm-ppm)<=fit->sample_error_ppm&&
                std::abs(fit->start_samples-4000.38)<=fit->timing_error_samples&&
                std::abs(fit->carrier_hz-carrier)<.001&&fit->carrier_error_hz>=.1&&
                fit->carrier_error_hz<=100&&std::abs(fit->carrier_hz-carrier)<=fit->carrier_error_hz&&
                std::abs(fit->drift_hz_s-.14)<.001,
                "Decoded FT fit confused delay, arbitrary carrier, drift or carrier-shift sign");
        }
        const auto early=clock_signal(mode,18.,1234.,0.);
        const auto prefix=std::span(early).first(4000+source.size()-4*period);
        const auto early_fit=detail::FtxClockFit(prefix,source,period).fit(4000+period/4,1234.,0.);
        check(early_fit&&early_fit->sample_error_ppm>0&&std::abs(early_fit->sample_ppm-18.)<=early_fit->sample_error_ppm,
              "Early successful decode dropped sample-clock calibration before the last symbols arrived");
        check(!detail::FtxClockFit(prefix.first(source.size()/2),source,period).fit(4000,1234.,0.),
              "A short fragment supplied a sample-clock estimate");
        const auto noisy=clock_signal(mode,30.,2789.4,-3.,.04);
        detail::FtxClockFit noise_fit(noisy,source,period);
        const auto weak=noise_fit.fit(4000+period/8,2789.,-3.);
        check(weak&&(!weak->sample_error_ppm||std::abs(weak->sample_ppm-30.)<=weak->sample_error_ppm),
              "Noisy decoded FT waveform had an overconfident clock estimate");
        auto wrong=ftx_baseband(mode,"CQ W9XYZ EN37");
        detail::FtxClockFit incorrect(noisy,wrong,period);
        check(!incorrect.fit(4000,2789.,-3.),"A different FT waveform supplied clock calibration");
        auto bad=clock_signal(mode,30.,1500.,0.);
        bad[10000]=std::numeric_limits<float>::quiet_NaN();
        detail::FtxClockFit invalid(bad,source,period);
        check(!invalid.fit(4000,1500.,0.),"Nonfinite FT audio entered numeric calibration");
        const std::array<std::string_view,3> messages{"CQ K1ABC FN42","CQ W9XYZ EN37","CQ AB3PI EM10"};
        const std::array<double,3> carriers{700.,1450.,2250.};
        std::vector<float> mixture;
        for(unsigned caller=0;caller<messages.size();++caller) {
            auto signal=clock_signal(mode,-6.,carriers[caller],0.,0.,messages[caller]);
            if(mixture.empty())mixture.resize(signal.size());
            for(unsigned n=0;n<signal.size();++n)mixture[n]+=signal[n]/3;
        }
        for(unsigned caller=0;caller<messages.size();++caller) {
            const auto pattern=ftx_baseband(mode,messages[caller]);
            detail::FtxClockFit crowded(mixture,pattern,period);
            const auto value=crowded.fit(4000+period/8,carriers[caller]-.4,0.);
            check(value&&value->sample_error_ppm>0&&value->sample_error_ppm<=20&&
                  std::abs(value->sample_ppm+6)<=value->sample_error_ppm,
                  "Other FT callers biased a plausible audio-clock measurement");
        }
    }
    for(const auto mode:{Mode::ft8,Mode::ft4}) {
    const double drift=mode==Mode::ft4?-20.:0.;
    auto pcm=clock_signal(mode,-6.,1234.7,drift,.001);
    pcm.resize(20*sample_rate);
    unsigned frames=0,measurements=0;std::uint32_t station=0;bool coarse_expected=false;
    FtxBrowser browser(mode==Mode::ft4,[&](Config c,std::string_view text,std::int64_t start,bool,
                               std::optional<FtxCalibration> measured) {
        if(c.mode!=mode||text!="CQ K1ABC FN42")return;
        ++frames;
        if(measured) {
            ++measurements;station=measured->station_id;
            if(coarse_expected)check(!measured->sample_error_ppm&&!measured->carrier_error_hz&&measured->timing_error_samples>=
                    (mode==Mode::ft8?1280:384),"A failed precision fit fabricated a clock scale");
            else check(std::abs(measured->sample_ppm+6)<=measured->sample_error_ppm&&
                  std::abs(measured->start_samples-4000.38)<=measured->timing_error_samples&&
                  std::abs(start-4000.38)<1280,
                  "FT browser lost fractional timing or clock scale");
        }
    },true);
    browser.push(pcm);
    check(frames==1&&measurements==1&&station,"Opt-in FT browser did not report one bounded station calibration");
    browser.reset();browser.calibration_enabled(false);frames=measurements=0;
    browser.push(pcm);
    check(frames==1&&!measurements,"Suspending FT calibration changed decode or retained measurements");
    browser.reset();browser.calibration_enabled(true);frames=measurements=0;coarse_expected=true;
    pcm[10000]=1.1f;
    browser.push(pcm);
    check(frames==1&&measurements==1&&station,"A rejected precision fit discarded useful decoded timing");
    }
}
}
int main(int argc,char** argv) {
    try {
        if(argc==2&&std::string_view(argv[1])=="--require-gpu"){search_backend(true);return 0;}
        if(argc==2&&std::string_view(argv[1])=="--require-fallback"){search_backend(false);return 0;}
        if(argc==2&&std::string_view(argv[1])=="--calibration"){clock_calibration();return 0;}
        check(argc==1,"Expected --require-gpu, --require-fallback or --calibration");
        tone_paths();packing();physical_envelopes();numeric_grid_calibration();independent_audio();highland_ft4();ft4_repeat_interference();
        unsupported_format();broad_mixed_search();quiet_and_noise();
        historical_near_far(Mode::ft8,3,.1,.01);
        historical_near_far(Mode::ft4,5,.08,.02);
        weak_ft4_group();
        for(double slope:{26.3,-31.4})historical_affine(Mode::ft4,slope);
        for(double slope:{-5.97,4.83})historical_affine(Mode::ft8,slope);
        clock_calibration();
        std::cout<<"Native FT8/FT4 standard captures, broad search, quiet/noise, historical subtraction and moving carriers passed\n";
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
