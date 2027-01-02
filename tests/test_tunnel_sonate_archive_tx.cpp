// Archived SONATE-2 page → public Rapid field → native APRS uplink encoder.
// This is a deterministic planner/waveform regression, not an RF simulation.
#include "gui/tunnel/session.hpp"
#include "datapump/satellite/gp.hpp"
#include "datapump/satellite/observation_exchange.hpp"
#include "datapump/tunnel/mission.hpp"
#include "datapump/tunnel/sonate_page.hpp"
#include "datapump/tunnel/transmit.hpp"

#include <algorithm>
#include <array>
#include <complex>
#include <numbers>
#include <span>
#include <cmath>
#include <cstdint>
#include <sstream>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
namespace tunnel = datapump::tunnel;
namespace sonate = datapump::tunnel::sonate;

void require(bool ok, const char* why) {
    if (!ok) throw std::runtime_error(why);
}

std::vector<std::string> columns(const std::string& line) {
    std::vector<std::string> out;
    std::size_t first = 0;
    for (;;) {
        const auto tab = line.find('\t', first);
        out.push_back(line.substr(first, tab == std::string::npos ? tab : tab - first));
        if (tab == std::string::npos) return out;
        first = tab + 1;
    }
}

// Independently read the ideal local TX PCM at known bit boundaries.
// Check the actual Bell tones, stuffing, command frame and HDLC residue.
// This is a waveform assertion, with no off-air acquisition claim.
void check_pcm(std::span<const float> audio,std::span<const std::uint8_t> expected) {
    constexpr unsigned width=40,opening=45*8,closing=3*8;
    require(audio.size()%width==0&&audio.size()/width>opening+closing,"bad uplink sample count");
    static const auto tones=[] {
        std::array<std::array<std::complex<float>,width>,2> result{};
        for(unsigned i=0;i<2;++i)for(unsigned n=0;n<width;++n)
            result[i][n]=std::polar(1.f,2*std::numbers::pi_v<float>*(i?2200:1200)*n/48000.f);
        return result;
    }();
    std::vector<std::uint8_t> frame;
    unsigned ones=0,bits=0;
    bool previous=false;
    std::uint16_t crc=0xffff;
    const auto stop=audio.size()/width-closing;
    for(std::size_t k=0;k<audio.size()/width;++k) {
        std::complex<float> mark{},space{};
        for(unsigned n=0;n<width;++n) {
            const float x=audio[k*width+n];
            mark+=x*tones[0][n];
            space+=x*tones[1][n];
        }
        const bool high=std::norm(space)>std::norm(mark);
        const bool bit=high==previous;
        previous=high;
        if(k<opening||k>=stop) {
            const auto i=k<opening?k:k-stop;
            require(bit==bool(0x7e&(1u<<(i%8))),"uplink lost opening or closing flag");
            continue;
        }
        if(ones==5) {
            require(!bit,"missing AX.25 stuffed bit");
            ones=0;
            continue;
        }
        ones=bit?ones+1:0;
        if(bits%8==0)frame.push_back(0);
        frame.back()|=unsigned(bit)<<(bits++%8);
        crc=(crc>>1)^(((crc&1u)^bit)?0x8408:0);
    }
    require(bits==8*(23+expected.size()+2)&&crc==0xf0b8,"invalid AX.25 length or FCS");
    constexpr std::string_view calls="APZDP1AB3PI DP0SNX";
    for(unsigned i=0;i<calls.size();++i)
        require(frame[i+i/6]==(calls[i]<<1),"wrong AX.25 station or path");
    require(frame[6]==0xe0&&frame[13]==0x60&&frame[20]==0x61&&frame[21]==3&&frame[22]==0xf0&&
            std::equal(expected.begin(),expected.end(),frame.begin()+23),
            "wrong AX.25 command, repeat flag or Rapid payload");
}

// Exercise the live IC-7100 planner without connecting to a device. Pin
// the AMSAT record from the actual transmitter, even on newer catalogs.
struct Approval {
    const char* elements;
    double open,epoch;
};
constexpr Approval morning{SONATE_IF_ARCHIVE "/orbit/59112.amsat.kvn",1798801514.,1798713815.3421121};
constexpr Approval evening{SONATE_ECHO_ARCHIVE "/orbit/sonate-amsat.kvn",1798847018.,1798784853.4255681};

datapump::gui::tunnel_ui::ApprovedPass archived_offer(std::span<const std::uint8_t> message,
                                                     Approval approval,bool use_default_margin=false) {
    using namespace datapump;
    namespace ui=gui::tunnel_ui;
    std::ifstream in(approval.elements);
    std::ostringstream kvn;
    kvn<<in.rdbuf();
    satellite::Predictions elements;
    elements.elements=satellite::parse_gp_kvn(kvn.str());
    auto exchange=std::make_shared<satellite::ObservationExchange>();
    exchange->publish_imports(elements,{});
    ui::Settings s;
    s.site={30.510399,-97.677470,0.};
    s.callsign="AB3PI";
    // Both archived approvals used 6 dB. Also check the current default separately.
    if(!use_default_margin)s.downlink.margin_db=6.;
    s.live=s.echo=s.record_pass=s.wide_if=s.if_capacity=s.sonate_auto=true;
    s.select_gain(std::nullopt);
    tunnel::Mission mission;
    mission.station(s.site);
    mission.radius_miles(s.radius_miles);
    mission.exchange(exchange);
    const auto now=approval.open-600.;
    mission.reload("absent-tunnel-replay-directory",now);
    auto offer=ui::offer_pass(mission,s,now,ui::planning_bytes(s,message,false),false);
    require(offer&&offer->relay_id=="sonate-2","physical Auto did not propose SONATE-2");
    const auto& plan=offer->plan;
    std::cout<<approval.elements<<" margin "<<s.downlink.margin_db<<" dB Auto "
             <<sonate::profile_name(plan.sonate_profile)<<" start delta "
             <<plan.window.open-approval.open<<" s, slots "<<plan.exchanges()
             <<" end delta "<<offer->end()-(approval.open+384.)<<" epoch delta "
             <<offer->orbit.epoch_utc()-approval.epoch<<" K "<<plan.sonate_required
             <<" active "<<plan.active_fields<<" expected "<<plan.expected_positions<<'\n';
    // Lowering the reserve changes the modeled usable positions, even
    // when the selected transmission calendar stays exactly the same.
    if(use_default_margin)
        require(s.downlink.margin_db==3.&&plan.expected_positions==101,
                "unexpected default-margin forecast for the evening pass");
    else require(plan.expected_positions==89,"forecast differs from archived 6 dB approval");
    require(std::abs(offer->orbit.epoch_utc()-approval.epoch)<.00001&&
            plan.sonate_profile==sonate::Profile::rapid&&plan.sonate_required==54&&
            plan.window.open==approval.open&&offer->end()==approval.open+384.&&
            plan.exchanges()==96&&plan.active_fields==64,
            "normal IC-7100 Auto proposal differs from archived approval");
    return *offer;
}

std::string lane_positions(const auto& plan) {
    std::string positions;
    for(unsigned lane=0;lane<plan.count;++lane) {
        if(lane)positions+=',';
        positions+=std::to_string(plan.positions[lane]);
    }
    return positions;
}

// Reconstruct the exact nonce-bearing record for TX comparison only.
// The GUI replay runs separately, without this journal or the reports.
auto evening_codeword(std::span<const std::uint8_t> message) {
    std::ifstream journal(SONATE_ECHO_ARCHIVE "/station/pass-1798847014828474-0/events.log");
    sonate::Observations observed;
    for(std::string line;std::getline(journal,line);) {
        for(auto i=line.find("\\t");i!=line.npos;i=line.find("\\t",i+1))line.replace(i,2,"\t");
        const auto c=columns(line);
        if(c.size()!=19||c[18]!="Rapid"||c[13]!="1")continue;
        if(c[2]!="scheduled"&&c[2]!="fit-34ms"&&c[2]!="fit-12ms"&&c[2]!="fit-clock")continue;
        const auto pos=std::stoul(c[6]),value=std::stoul(c[7]);
        require(pos<sonate::coordinates&&value<256,"invalid station observation");
        auto& byte=observed.at[pos];
        require(!byte||*byte==value,"conflicting strong station observations");
        byte=static_cast<std::uint8_t>(value);
    }
    const auto recovered=sonate::recover(observed,{},"0",sonate::source_count);
    require(observed.count()==114&&recovered&&recovered->message.utc==1798847014&&
            std::ranges::equal(recovered->message.bytes,message)&&!recovered->message.authenticated&&
            !recovered->message.save_allowed(),"evening station observations failed verification");
    return sonate::encode(recovered->record);
}

// Match the exact serialization of this archived SpaceAPRS snapshot.
// The printable Rapid alphabet has one JSON escape in this fixture.
void check_report(std::string_view snapshot,const std::string& id,std::span<const std::uint8_t> field) {
    const auto start=snapshot.find("{\"id\":"+id+",");
    require(start!=snapshot.npos&&field.size()==sonate::field_size,"missing evening packet");
    const auto packet=snapshot.substr(start,snapshot.find("},{\"id\":",start)-start);
    std::string expected="\"sourceCall\":\"AB3PI\",\"destination\":\"APZDP1\","
                         "\"path\":\"DP0SNX*,qAR,W0JW-6\",\"infoField\":\"";
    for(const auto ch:field) {
        if(ch=='<')expected+="\\u003C";
        else expected+=static_cast<char>(ch);
    }
    expected+='"';
    require(packet.find(expected)!=packet.npos,"evening Rapid field differs from gateway packet");
}

void check_echo_schedule(std::span<const std::uint8_t> message,const tunnel::Relay& relay) {
    const auto approval=archived_offer(message,evening);
    const auto current=archived_offer(message,evening,true);
    const auto word=evening_codeword(message);
    std::ifstream reports(SONATE_ECHO_ARCHIVE "/postpass-reports.json");
    std::ostringstream snapshot;
    snapshot<<reports.rdbuf();
    std::ifstream timeline(SONATE_ECHO_ARCHIVE "/field-timeline.tsv");
    std::string line;
    require(bool(std::getline(timeline,line)),"missing Wide IF timeline");
    unsigned count=0,played=0,matched=0;
    double max_error=0.;
    while(std::getline(timeline,line)) {
        const auto c=columns(line);
        require(c.size()>=19&&count<approval.plan.exchanges(),"invalid Wide IF timeline");
        const auto utc=std::stod(c[2]);
        const auto key=sonate::slot_at(utc);
        const auto plan=sonate::field_plan(key,approval.plan.sonate_profile);
        require(utc==approval.plan.exchange_start(count)&&utc==current.plan.exchange_start(count)&&
                key.pilot==std::stoul(c[3]),"Wide IF UTC key or pilot changed");
        if(plan.active) {
            require(c[4]=="played"&&c[5]=="yes"&&plan.count==4&&c[6]==lane_positions(plan),
                    "Wide IF active field changed");
            std::array<unsigned,4> values{};
            for(unsigned lane=0;lane<values.size();++lane)values[lane]=word[plan.positions[lane]];
            const auto field=sonate::rapid_field(key.pilot,values);
            const auto audio=tunnel::transmit("AB3PI",relay.digipeater_path,field);
            check_pcm(audio,field);
            const auto position=current.orbit.at(utc+.5*audio.size()/48000.,current.site);
            require(bool(position),"missing evening TX geometry");
            const auto hz=tunnel::doppler_tuning(relay,position->range_rate_km_s).uplink_hz;
            const auto error=std::abs(hz-std::stod(c[9]));
            require(std::isfinite(error),"invalid evening TX frequency");
            max_error=std::max(max_error,error);
            if(c[18]!="-") {
                check_report(snapshot.view(),c[18],field);
                ++matched;
            }
            ++played;
        } else require(c[4]=="quiet"&&c[5]=="no"&&c[6]=="-","Wide IF quiet slot changed");
        ++count;
    }
    std::cout<<"evening TX midpoint maximum disagreement "<<max_error
             <<" Hz, archived gateway matches "<<matched<<'\n';
    require(count==96&&played==64&&matched==23,"incomplete Wide IF calendar or gateway set");
    require(max_error<1.,"evening TX midpoint differs by at least one Hz");
}

void run() {
    constexpr std::int64_t message_utc = 1798801510;
    constexpr std::array<std::uint8_t, 5> message{'a','b','3','p','i'};

    // Each new sender generates a fresh random nonce. Preserve the original
    // sealed page by recovering it from Alamogordo's observations alone.
    // No gateway data or verified_word values participate in recovery.
    tunnel::Keys keys;
    std::ifstream observations(std::string(SONATE_IF_ARCHIVE)+"/replay/positions.tsv");
    std::string line;
    require(bool(std::getline(observations,line)),"no analog observations");
    sonate::Observations analog;
    for(unsigned i=0;i<sonate::coordinates;++i) {
        require(bool(std::getline(observations,line)),"truncated analog observations");
        const auto c=columns(line);
        require(c.size()>=2&&std::stoul(c[0])==i,"wrong analog coordinate");
        if(c[1]!="-") {
            const auto v=std::stoul(c[1]);
            require(v<256,"invalid analog byte");
            analog.at[i]=static_cast<std::uint8_t>(v);
        }
    }
    const auto recovered=sonate::recover(analog,keys,"0",sonate::source_count);
    require(recovered&&recovered->message.utc==message_utc&&
            std::ranges::equal(recovered->message.bytes,message)&&!recovered->message.authenticated&&
            !recovered->message.save_allowed(),"Alamogordo observations failed original-page verification");
    const auto codeword = sonate::encode(recovered->record);
    const auto fresh = sonate::encode(tunnel::seal_page(keys,"0",message,message_utc));
    sonate::Observations sent;
    // Assert the current common relay contract and run the native encoder for
    // every archived played key. Quiet keys must remain silent.
    const auto* relay = tunnel::relay("sonate-2");
    require(relay && relay->norad == 59112 && relay->format == tunnel::RelayFormat::ax25_afsk1200_fm &&
            relay->symbol_rate_hz == 1200 && relay->uplink_hz == 145825000 &&
            relay->digipeater_path == "DP0SNX" && tunnel::available(*relay, 1),
            "SONATE-2 no longer selects the archived AX.25 AFSK1200 uplink format");

    check_echo_schedule(message,*relay);
    const auto offer=archived_offer(message,morning);
    std::ifstream journal(std::string(SONATE_IF_ARCHIVE)+"/station/pass-1798801510807815-0/events.log");
    std::ifstream capture(std::string(SONATE_IF_ARCHIVE)+
        "/station/pass-1798801510807815-0/capture.tsv");
    require(bool(capture),"cannot open archived SONATE-2 FM-D capture index");
    require(bool(std::getline(capture,line)),"missing SONATE-2 capture header");
    std::vector<std::pair<double,double>> capture_dials;
    while(std::getline(capture,line)) {
        const auto c=columns(line);
        require(c.size()==14,"malformed SONATE-2 capture row");
        require(c[3]=="FM-D","archived SONATE-2 played-key capture is not FM-D");
        if(c[4]=="1")capture_dials.emplace_back(std::stod(c[1]),std::stod(c[2]));
    }
    require(capture_dials.size()==64,"archive does not contain 64 FM-D capture discontinuities");
    double max_rf_error=0.;
    double max_rx_error=0.,max_dial_error=0.;
    double first_rx_prediction=0.,last_rx_prediction=0.;
    double first_rx_dial=0.,last_rx_dial=0.;
    std::ifstream timeline(std::string(SONATE_IF_ARCHIVE) + "/field-timeline.tsv");
    require(bool(timeline), "cannot open archived SONATE-2 field timeline");
    require(bool(std::getline(timeline, line)), "missing SONATE-2 timeline header");
    unsigned played = 0, quiet = 0;
    for (; std::getline(timeline, line);) {
        const auto c = columns(line);
        require(c.size() >= 6, "malformed SONATE-2 timeline row");
        const auto utc = std::stod(c[2]);
        require(utc==offer.plan.exchange_start(played+quiet),"scheduled key moved");
        const auto pilot = unsigned(std::stoul(c[3]));
        const auto key = sonate::slot_at(utc);
        const auto plan = sonate::field_plan(key, sonate::Profile::rapid);
        require(key.pilot == pilot, "archive pilot disagrees with native public calendar");
        if (c[4] == "quiet") {
            require(!plan.active && c[5] == "-", "archived quiet key became a transmit key");
            ++quiet;
            continue;
        }
        require(c[4] == "played" && plan.active && plan.count == 4,
                "archived played key disagrees with native Rapid schedule");
        require(c[5] == lane_positions(plan), "archived public positions disagree with native Rapid plan");
        std::array<unsigned, 4> values{};
        for (unsigned lane = 0; lane < values.size(); ++lane) {
            const auto pos=plan.positions[lane];
            values[lane]=fresh[pos];
            sent.at[pos]=fresh[pos];
        }
        const auto field = sonate::rapid_field(key.pilot, values);
        const auto audio = tunnel::transmit("AB3PI", relay->digipeater_path, field);
        check_pcm(audio,field);
        // Recreate the archived waveform for its exact bit-stuffed
        // duration. The session chooses TX Doppler at audio midpoint.
        for(unsigned i=0;i<4;++i)values[i]=codeword[plan.positions[i]];
        const auto original=sonate::rapid_field(key.pilot,values);
        const auto archived=tunnel::transmit("AB3PI",relay->digipeater_path,original);
        check_pcm(archived,original);
        const auto at=utc+.5*archived.size()/48000.;
        const auto position=offer.orbit.at(at,offer.site);
        require(bool(position),"no archived TX geometry");
        const double tx=tunnel::doppler_tuning(*relay,position->range_rate_km_s).uplink_hz;
        std::string row;
        while(std::getline(journal,row)&&row.find("\ttx_audio\\t")==row.npos){}
        require(bool(journal),"missing archived TX audio entry");
        for(auto i=row.find("\\t");i!=row.npos;i=row.find("\\t",i+1))row.replace(i,2,"\t");
        const auto log=columns(row);
        require(log.size()==7&&std::stod(log[4])==utc,"misaligned TX audio journal");
        const auto error=std::abs(tx-std::stod(log[6]));
        require(std::isfinite(error),"invalid TX frequency");
        max_rf_error=std::max(max_rf_error,error);

        // A scheduled reply uses the actual bit-stuffed uplink duration,
        // then the 350 ms relay delay and the regenerated reply midpoint.
        // Compare that independent orbital prediction with the recorded
        // integer-Hz FM-D receive dial; this is not a Wide IF measurement.
        const auto reply=tunnel::transmit("AB3PI",relay->digipeater_path,original,{true,18,4});
        const double reply_midpoint=utc+double(archived.size())/48000.+.35+
            .5*double(reply.size())/48000.;
        const auto reply_position=offer.orbit.at(reply_midpoint,offer.site);
        require(bool(reply_position),"no archived reply midpoint geometry");
        const double rx=tunnel::doppler_tuning(*relay,reply_position->range_rate_km_s).downlink_hz;
        const auto [capture_utc,capture_dial]=capture_dials.at(played);
        require(capture_utc>=utc+1.&&capture_utc<utc+2.56&&capture_dial==std::round(capture_dial),
                "FM-D receive dial does not align with a played reply window");
        const auto rx_error=std::abs(rx-capture_dial);
        require(std::isfinite(rx_error),"invalid FM-D receive dial");
        max_rx_error=std::max(max_rx_error,rx_error);
        max_dial_error=std::max(max_dial_error,std::abs(std::round(rx)-capture_dial));
        if(played==0) {
            first_rx_prediction=rx;
            first_rx_dial=capture_dial;
        }
        last_rx_prediction=rx;
        last_rx_dial=capture_dial;
        ++played;
    }
    require(played == 64 && quiet == 32, "archive does not contain the expected 64/32 schedule");
    std::cout<<"maximum TX midpoint disagreement "<<max_rf_error<<" Hz\n";
    require(max_rf_error<1.,"archived TX midpoint differs by at least one Hz");
    const double predicted_rx_span=std::abs(last_rx_prediction-first_rx_prediction);
    const double captured_rx_span=std::abs(last_rx_dial-first_rx_dial);
    std::cout<<"maximum FM-D reply-midpoint disagreement "<<max_rx_error
             <<" Hz, maximum dial difference "<<max_dial_error
             <<" Hz, predicted/captured pass span "<<predicted_rx_span<<"/"
             <<captured_rx_span<<" Hz\n";
    // The archive site is an estimate. Compare actual integer-Hz commands
    // at the radio boundary and separately bound the unrounded difference
    // by the observed uplink prediction discrepancy plus half a dial step.
    require(max_dial_error<=1.&&max_rx_error<=max_rf_error+.5,
            "archived FM-D dial departed from the predicted Doppler curve");
    require(captured_rx_span>7000.,"recorded receive dials did not follow the pass");
    require(std::abs(predicted_rx_span-captured_rx_span)<=2.,
            "archived FM-D pass span differs from orbital midpoint prediction");
    const auto page=sent.verify();
    require(page&&page->utc==message_utc&&std::ranges::equal(page->bytes,message),
            "new page could not be verified from the played positions");

    // Compare every one of the 13 independently reported gateway information
    // fields to its same-key native field generated from the recovered page.
    std::ifstream gateway(std::string(SONATE_IF_ARCHIVE) + "/station/gateway-fields.tsv");
    require(bool(gateway), "cannot open archived gateway information fields");
    unsigned matched = 0;
    for (; std::getline(gateway, line);) {
        const auto c = columns(line);
        require(c.size() == 2, "malformed gateway-field row");
        const auto utc = std::stod(c[0]);
        const auto slot = sonate::slot_at(utc);
        const auto plan = sonate::field_plan(slot, sonate::Profile::rapid);
        require(plan.active && c[1].size() == sonate::field_size,
                "gateway packet does not map to a played fixed Rapid field");
        std::array<unsigned, 4> values{};
        for (unsigned lane = 0; lane < values.size(); ++lane)
            values[lane] = codeword[plan.positions[lane]];
        const auto field = sonate::rapid_field(slot.pilot, values);
        require(std::equal(field.begin(), field.end(), c[1].begin(), c[1].end()),
                "native Rapid field differs from an archived gateway packet");
        ++matched;
    }
    require(matched == 13, "archive does not contain all 13 gateway reports");
    std::cout<<"played "<<played<<" quiet "<<quiet<<" archived gateway matches "<<matched
             <<" Alamogordo observations "<<analog.count()<<'\n';
}
} // namespace

int main() {
    try {
        run();
        std::cout << "SONATE-2 archived Rapid field and native TX format verified\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "test_tunnel_sonate_archive_tx: " << e.what() << '\n';
        return 1;
    }
}
