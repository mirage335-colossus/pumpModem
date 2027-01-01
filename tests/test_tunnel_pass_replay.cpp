#include "gui/tunnel/pass_recording.hpp"
#include "gui/tunnel/pass_replay.hpp"
#include "gui/tunnel/packet_carrier.hpp"
#include "datapump/tunnel/tracking.hpp"
#include "tunnel_pass_fixture.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace {
using namespace datapump;
using namespace datapump::gui::tunnel_ui;
namespace fs=std::filesystem;

void check(bool ok,const char* why) {
    if(!ok)throw std::runtime_error(why);
}

struct Temp {
    fs::path root=fs::temp_directory_path()/
        ("tunnel-recording-replay-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Temp(){check(fs::create_directory(root),"Cannot create replay test folder");}
    ~Temp(){std::error_code ec;fs::remove_all(root,ec);}
};

void generated_page(const fs::path& dir) {
    constexpr double first=1798714094.;
    const Bytes text{'a','b','3','p','i'};
    write_balanced_pass(dir,.0001); // ±0.1 ms exceeds several 48 kHz sample periods.
    // The log is deliberately absent. Replay must classify from PCM alone.
    fs::remove(dir/"events.log");
    Settings s;
    s.sonate_auto=true;
    Events events;
    unsigned deliveries=0;
    events.received=[&](tunnel::Message message) {
        ++deliveries;
        check(message.bytes==text&&message.utc==std::int64_t(first)&&!message.file&&
              !message.authenticated&&!message.save_allowed(),"Replay altered the page or conferred a privilege");
    };
    events.playback_complete=[] {throw std::runtime_error("Pass replay completed a TX job");};
    const auto result=replay_pass(dir/"capture.tsv",s,events,{});
    check(deliveries==1&&result.find("26 gaps")!=result.npos&&
          result.find("Sensitive ")!=result.npos&&result.find("Balanced 54 strong / 1 verified")!=result.npos,
          "Auto replay failed to identify the correct branch and verify the page");

    // A valid early message must stay private if a later recording row
    // proves malformed. Playback at a live station must never be consulted.
    std::ofstream(dir/"capture.tsv",std::ios::app|std::ios::binary)<<"invalid\n";
    bool rejected=false;
    try {(void)replay_pass(dir/"capture.tsv",s,events,{});}
    catch(const Error&) {rejected=true;}
    check(rejected&&deliveries==1,"A malformed trailing index row leaked an earlier candidate");
}

void generated_rapid_page(const fs::path& dir) {
    // Exercise the normal replay entry point with complete PCM for every
    // public UTC window. The first 14 whole replies carry 56 distinct
    // coordinates. Later active windows are recorded as receiver silence.
    constexpr double first=1798714094.;
    const Bytes text{'a','b','3','p','i'};
    const auto code=tunnel::sonate::encode(
        tunnel::seal_page({},"0",text,std::int64_t(first)),54);
    tunnel::DownlinkConfig cfg;
    cfg.front_end=tunnel::FrontEnd::fm;
    cfg.spread=tunnel::Spread::none;
    cfg.reply_delay_seconds=.2;
    cfg.add_noise=false;
    const auto write=[&](const fs::path& path,unsigned wanted) {
        PassRecording recording(path);
        unsigned replies=0, active=0, quiet=0;
        constexpr unsigned key_count=24;
        for(unsigned key=0;key<key_count;++key) {
            const auto slot=tunnel::sonate::slot_at(first+key*tunnel::sonate::spacing);
            const auto field=tunnel::sonate::field_plan(slot,tunnel::sonate::Profile::rapid);
            if(!field.active)++quiet;
            std::vector<float> pcm(76800);
            if(field.active) {
                if(replies<wanted) {
                    std::array<unsigned,4> values{};
                    for(unsigned lane=0;lane<values.size();++lane)
                        values[lane]=code[field.positions[lane]];
                    const auto chars=tunnel::sonate::rapid_field(slot.pilot,values);
                    check(chars.size()==96,"Rapid field changed AX.25 information-field length");
                    const auto frame=tunnel::transmit("AB3PI","DP0SNX",chars,{true,18,4});
                    pcm=tunnel::simulate_downlink(frame,cfg).samples;
                    pcm.resize(76800);
                    ++replies;
                }
                ++active;
            }
            recording.audio(slot.utc+1.,145825000.,"FM-D",true,std::span(pcm).first(38400));
            recording.audio(slot.utc+1.8,145825000.,"FM-D",false,std::span(pcm).subspan(38400));
        }
        const auto saved=recording.finish();
        check(saved.find("saved")!=saved.npos&&saved.find("missing")==saved.npos&&
              replies==wanted&&active>replies&&quiet>0,
              "Rapid pass fixture did not retain reply, erasure and quiet windows");
        fs::remove(path/"events.log");
    };
    write(dir,14);

    Settings automatic;
    automatic.sonate_auto=true;
    Events events;
    unsigned deliveries=0;
    events.received=[&](tunnel::Message message) {
        ++deliveries;
        check(message.bytes==text&&message.utc==std::int64_t(first)&&!message.file&&
              !message.authenticated&&!message.save_allowed(),
              "Rapid replay altered the page or conferred a privilege");
    };
    const auto result=replay_pass(dir/"capture.tsv",automatic,events,{});
    check(deliveries==1&&result.find("Sensitive ")!=result.npos&&
          result.find("Balanced ")!=result.npos&&
          result.find("Rapid 56 strong / 1 verified")!=result.npos,
          "Auto replay failed to verify a 14-reply Rapid page across its three branches");

    Settings balanced;
    balanced.sonate_auto=false;
    balanced.sonate_profile=tunnel::sonate::Profile::balanced;
    unsigned mismatched_deliveries=0;
    Events mismatch;
    mismatch.received=[&](auto){++mismatched_deliveries;};
    const auto wrong=replay_pass(dir/"capture.tsv",balanced,mismatch,{});
    check(mismatched_deliveries==0&&wrong.find("Balanced ")!=wrong.npos&&
          wrong.find(" / 1 verified")==wrong.npos,
          "The Balanced-only receiver verified Rapid-only field content");

    write(dir/"shortfall",13);
    const auto shortfall=replay_pass(dir/"shortfall"/"capture.tsv",automatic,events,{});
    check(deliveries==1&&shortfall.find("Rapid 52 strong / 0 verified")!=shortfall.npos,
          "A 13-reply Rapid shortfall delivered or exceeded its 52 distinct positions");
}

void replay_corrections(const fs::path& dir) {
    // A variable residual across two consecutive USB blocks followed by
    // a gap, an untracked interval, and both real-IF orientations.
    using Correction=std::optional<std::pair<double,double>>;
    PassRecording recording(dir);
    tunnel::SidebandTracker tracker;
    IfAudioProjector projector;
    std::vector<std::vector<float>> expected;
    const auto block=[&](std::string_view mode,bool gap,Correction correction,bool reset) {
        std::vector<float> pcm(960);
        const bool wide=mode.starts_with("IF");
        for(unsigned i=0;i<pcm.size();++i)
            pcm[i]=float(.5*std::cos((wide?1.58:.07)*i+.1*expected.size()));
        recording.audio(100.+.02*expected.size(),145825000.,mode,gap,pcm,correction);
        if(reset)tracker.reset();
        if(wide)pcm=projector.process(pcm,reset,mode=="IF-inverted");
        if(correction)tracker.correct(pcm,correction->first,correction->second);
        expected.push_back(std::move(pcm));
    };
    block("USB-D",true,std::pair{-35.125,22.75},true);
    block("USB-D",false,std::pair{22.75,67.875},false);
    block("USB-D",true,std::pair{0.,0.},true);
    block("USB-D",false,{},true);
    block("USB-D",false,std::pair{-500.,500.},true);
    block("IF",false,std::pair{22.,23.},true);
    block("IF",false,std::pair{23.,24.},false);
    block("IF-inverted",false,std::pair{-14.,-3.},true);
    const auto saved=recording.finish();
    check(saved.find("saved")!=saved.npos&&saved.find("missing")==saved.npos,
          "Could not record Doppler fixture");
    Events events;
    unsigned seen=0;
    events.samples=[&](std::span<const float> pcm,bool ssb) {
        check(ssb&&seen<expected.size()&&std::ranges::equal(pcm,expected[seen]),
              "Replay differed from the projected, tracked USB input");
        ++seen;
    };
    const auto summary=replay_pass(dir/"capture.tsv",Settings{},events,{});
    check(seen==expected.size()&&summary.find("5 gaps")!=summary.npos&&
          summary.find("recorded Doppler")!=summary.npos&&
          summary.find("alternate IF views 0 restored / 0 unavailable")!=summary.npos,
          "Recorded Doppler or IF replay counts missing from the summary");
}

void fixed_if_ramps(const fs::path& root) {
    fs::create_directory(root);
    using Correction=std::optional<std::pair<double,double>>;
    // A fixed IF dial removes the coarse carrier offset in the projector;
    // only the narrow residual ramp reaches the USB-D display tracker.
    for(const bool inverted:{false,true}) {
        const double sign=inverted?-1.:1.;
        const double first=sign*3520.,last=sign*3540.;
        const double mixer=sign*3530.;
        check(if_mixer_hz(first,last)==mixer&&valid_audio_ramp(true,first,last),
              "IF mixer did not select the ramp midpoint");
        check(!valid_audio_ramp(true,sign*4001.,sign*4001.)&&
              !valid_audio_ramp(true,sign*2000.,sign*4000.),
              "IF ramp bounds accepted an overlarge mixer or residual");
        check(if_mixer_hz(-35.125,22.75)==0.&&
              valid_audio_ramp(false,-500.,500.)&&
              !valid_audio_ramp(false,500.1,500.1),
              "Legacy USB-D ramp bounds changed");

        const auto dir=root/(inverted?"inverted":"normal");
        PassRecording recording(dir);
        IfAudioProjector expected_projector;
        tunnel::SidebandTracker expected_tracker;
        std::vector<std::vector<float>> expected;
        // No ramp, a coarse ±3.53 kHz ramp, and a changed coarse ramp all
        // remain contiguous raw IF. The latter two leave only ±10 Hz residual.
        const std::array<Correction,3> ramps={Correction{},Correction{std::pair{first,last}},
            Correction{std::pair{sign*3540.,sign*3520.}}};
        constexpr std::size_t count=960;
        constexpr double rate=48000.;
        std::size_t absolute=0;
        for(const auto& ramp:ramps) {
            std::vector<float> raw(count);
            const double source_hz=inverted?12000.+550.-mixer:12000.-550.+mixer;
            for(std::size_t i=0;i<count;++i,++absolute)
                raw[i]=float(.45*std::cos(2.*std::numbers::pi*source_hz*absolute/rate+.2));
            recording.audio(100.+(absolute-count)/rate,145825000.,
                            inverted?"IF-inverted":"IF",absolute==count,raw,ramp);
            auto projected=expected_projector.process(raw,absolute==count,inverted,
                                                       ramp?if_mixer_hz(ramp->first,ramp->second):0.);
            if(ramp)expected_tracker.correct(projected,
                ramp->first-if_mixer_hz(ramp->first,ramp->second),
                ramp->second-if_mixer_hz(ramp->first,ramp->second));
            expected.push_back(std::move(projected));
        }
        const auto saved=recording.finish();
        check(saved.find("saved")!=saved.npos&&saved.find("missing")==saved.npos,
              "Could not record fixed-dial IF ramps");
        Events events;
        std::size_t seen=0;
        events.samples=[&](std::span<const float> pcm,bool ssb) {
            check(ssb&&seen<expected.size()&&std::ranges::equal(pcm,expected[seen]),
                  "Replay failed to remove the IF midpoint and track only its residual");
            ++seen;
        };
        const auto summary=replay_pass(dir/"capture.tsv",Settings{},events,{});
        check(seen==expected.size()&&summary.find("0 gaps")!=summary.npos&&
              summary.find("recorded Doppler")!=summary.npos,
              "IF display-ramp transitions created a raw IF gap");
    }
}

void displaced_views(const fs::path& dir) {
    // Each ordinary public acquisition starts at slot+1.00, ends at
    // slot+2.56 and is supplied as eight 200 ms blocks. Silence makes a
    // projection observable without providing the detector any page bytes.
    PassRecording recording(dir);
    const std::array<float,9600> silence{};
    for(unsigned field=0;field<3;++field) {
        const double origin=103.+4.*field;
        for(unsigned i=0;i<8;++i) {
            std::optional<FieldSearch::Projection> view;
            if(i==7)view=FieldSearch::Projection{origin,74880,field?-950.:950.,1.5,-.25};
            // An explicit gap invalidates the third window even though
            // its UTCs, raw length and recorded view geometry all match.
            const bool gap=i==0||(field==2&&i==3);
            recording.audio(origin+.2*i,145825000.,field?"IF-inverted":"IF",
                            gap,silence,std::pair{0.,0.},view);
        }
    }
    const auto saved=recording.finish();
    check(saved.find("saved")!=saved.npos&&saved.find("missing")==saved.npos,
          "Could not record alternate projections");
    Settings s;
    s.sonate_auto=true;
    Events events;
    events.received=[](auto){throw std::runtime_error("Displaced silence yielded a message");};
    const auto result=replay_pass(dir/"capture.tsv",s,events,{});
    check(result.find("alternate IF views 2 restored / 1 unavailable")!=result.npos&&
          result.find("Sensitive 0 strong / 0 verified")!=result.npos&&
          result.find("Balanced 0 strong / 0 verified")!=result.npos,
          "Wrong IF replay count or alternate view crossed a gap");
}

void displaced_page(const fs::path& root) {
    // Feed the same native real-IF waveform to both receivers. The alternate
    // view uses a fixed displaced tuning, deliberately 1.5 Hz off the
    // simulator carrier. All filtering, timing and decisions occur in replay.
    PassRecording mapped(root/"mapped"),untracked(root/"untracked"),missing(root/"erasure");
    tunnel::DownlinkConfig cfg;
    cfg.front_end=tunnel::FrontEnd::if12;
    cfg.rf_offset_hz=-3748.5;
    unsigned reply=0;
    generate_balanced_replies(cfg,[&](double utc,std::span<const float> pcm) {
        // Multiplication by (-1)^n mirrors real IF about Fs/4, 12 kHz.
        // Alternate orientation between fields, always separated by a gap.
        const bool inverted=reply%2;
        std::vector<float> raw(pcm.begin(),pcm.end());
        if(inverted)for(std::size_t i=1;i<raw.size();i+=2)raw[i]=-raw[i];
        const auto mode=inverted?"IF-inverted":"IF";
        for(std::size_t at=0;at<pcm.size();at+=9600) {
            const auto block=pcm.subspan(at,9600);
            const auto start=utc+at/48000.;
            std::optional<FieldSearch::Projection> view;
            if(at+block.size()==pcm.size())
                view=FieldSearch::Projection{utc,74880,-3750.,0.,0.};
            mapped.audio(start,145825000.,"IF",at==0,block,std::pair{0.,0.},view);
            const auto capture=std::span(raw).subspan(at,block.size());
            untracked.audio(start,145825000.,mode,at==0,capture);
            if(reply!=12)missing.audio(start,145825000.,mode,at==0,capture);
        }
        ++reply;
    });
    for(auto* recording:{&mapped,&untracked,&missing}) {
        const auto saved=recording->finish();
        check(saved.find("saved")!=saved.npos&&saved.find("missing")==saved.npos,
              "Displaced IF page recording incomplete");
        fs::remove(recording->directory()/"events.log");
    }

    Settings s;
    s.sonate_auto=true;
    Events events;
    unsigned deliveries=0;
    events.received=[&](tunnel::Message message) {
        ++deliveries;
        check(message.bytes==Bytes{'a','b','3','p','i'}&&message.utc==1798714094&&
              !message.file&&!message.authenticated&&!message.save_allowed(),
              "Displaced IF replay changed the page or conferred a privilege");
    };
    const auto result=replay_pass(mapped.directory()/"capture.tsv",s,events,{});
    std::cout<<"Displaced IF: "<<result<<'\n';
    check(deliveries==1&&result.find("alternate IF views 27 restored / 0 unavailable")!=result.npos&&
          result.find("Balanced 54 strong / 1 verified")!=result.npos,
          "Displaced IF replay failed to recover the minimum page");
    const auto acquired=replay_pass(untracked.directory()/"capture.tsv",s,events,{});
    std::cout<<"Untracked IF: "<<acquired<<'\n';
    check(deliveries==2&&acquired.find("alternate IF views 0 restored / 0 unavailable")!=acquired.npos&&
          acquired.find("IF carrier tracking")!=acquired.npos&&
          acquired.find("recorded Doppler")==acquired.npos&&
          acquired.find("Balanced 54 strong / 1 verified")!=acquired.npos,
          "Raw IF did not acquire the displaced page independently of tracking metadata");
    s.sonate_auto=false;
    s.sonate_profile=tunnel::sonate::Profile::balanced;
    const auto control=replay_pass(missing.directory()/"capture.tsv",s,events,{});
    check(deliveries==2&&control.find("Balanced 52 strong / 0 verified")!=control.npos,
          "A missing IF reply did not leave two distinct erasures");
}

void integrity_and_gaps(const fs::path& dir) {
    const auto index=dir/"capture.tsv",pcm=dir/"capture.f32le";
    const std::array<float,480> quiet{};
    {
        PassRecording recording(dir);
        recording.audio(100.,145825000.,"IF",true,quiet);
        recording.audio(100.01,145825100.,"IF",false,quiet); // IF retune
        recording.audio(100.02,145825100.,"IF-inverted",false,quiet);
        recording.audio(100.03,145825100.,"USB-D",false,quiet);
        recording.audio(100.10,145825100.,"USB-D",false,quiet); // 60 ms missing
        recording.audio(100.11,145825100.,"USB-D",true,quiet); // flagged with no time jump
        recording.audio(100.12,145825100.,"FM-D",false,quiet);
        recording.audio(100.13,145825200.,"FM-D",false,quiet); // small Doppler step
        recording.audio(100.14,145826200.,"FM-D",false,quiet);
        (void)recording.finish();
    }
    Settings s;
    Events events;
    events.received=[](auto){throw std::runtime_error("Silence yielded a replayed message");};
    auto result=replay_pass(index,s,events,{});
    check(result.find("7 gaps")!=result.npos&&result.find("IF carrier tracking")!=result.npos&&
          result.find("nominal USB-D")!=result.npos&&
          result.find("Sensitive 0 strong / 0 verified")!=result.npos&&result.find("Balanced")==result.npos,
          "Wrong nominal projection, retune, gap or pinned receiver summary");
    std::stop_source stop;
    events.status=[&](std::string){stop.request_stop();};
    check(replay_pass(index,s,events,stop.get_token())=="Pass replay cancelled",
          "Operator cancellation was ignored");
    events.status={};
    const auto rejects=[&] {
        try {(void)replay_pass(index,s,events,{});}
        catch(const Error&) {return;}
        throw std::runtime_error("Invalid pass capture accepted");
    };
    // The original schema remains readable but has no live tracking data.
    const std::string legacy="seq\tutc\tdial_hz\tmode\tdiscontinuity\tsample_offset\tsamples";
    std::string header=legacy;
    const auto replace_index=[&](std::string_view data) {
        std::ofstream(index,std::ios::binary)<<header<<'\n'<<data;
    };
    fs::resize_file(pcm,4);
    constexpr std::string_view single="1\t100\t145825000\tFM-D\t0\t0\t1\n";
    replace_index(single);
    (void)replay_pass(index,s,events,{});
    for(const std::string& bad:std::vector<std::string>{
        "1\tnan\t145825000\tFM-D\t0\t0\t1\n", "1\t100\tinf\tFM-D\t0\t0\t1\n",
        "1\t100\t145825000\tRX\t0\t0\t1\n", "1\t100\t145825000\tFM-D\t2\t0\t1\n",
        "1\t100\t145825000\tFM-D\t0\t1\t1\n", "1\t100\t145825000\tFM-D\t0\t0\t48001\n",
        "1\t100\t145825000\tFM-D\t0\t0\t1", std::string(512,'0')+"\n",
        std::string(single)+"1\t101\t145825000\tFM-D\t0\t1\t1\n"}) {
        replace_index(bad);rejects();
    }
    std::ofstream(index,std::ios::binary)<<"not a capture\n"<<single;
    rejects();
    header=legacy+"\tstart_hz\tend_hz";
    replace_index("1\t100\t145825000\tIF\t0\t0\t1\t0\t0\n");
    result=replay_pass(index,s,events,{});
    check(result.find("recorded Doppler")!=result.npos&&
          result.find("alternate IF views not replayed")!=result.npos,
          "Nine-column Doppler capture lost compatibility");
    replace_index(single);rejects();
    for(const auto bad:{"0\t-","-\t0","inf\t0","0\tnan","-500.1\t0","0\t500.1","1\t2\t3"}) {
        replace_index("1\t100\t145825000\tUSB-D\t0\t0\t1\t"+std::string(bad)+"\n");
        rejects();
    }
    for(const auto bad:{"4001\t4001","2000\t4000","-4001\t-4001","-2000\t-4000"}) {
        replace_index("1\t100\t145825000\tIF\t0\t0\t1\t"+std::string(bad)+"\n");
        rejects();
    }
    replace_index("1\t100\t145825000\tFM-D\t0\t0\t1\t0\t0\n");rejects();
    header+="\tview_utc\tview_samples\tview_offset_hz\tview_start_hz\tview_end_hz";
    for(const auto bad:{"-\t-\t-\t-\t0","100\t1\t-\t0\t0","nan\t1\t0\t0\t0",
                        "100\t0\t0\t0\t0","98.25\t84001\t0\t0\t0","100\t1\t4001\t0\t0",
                        "100\t1\t0\t-501\t0","100\t1\t0\t0\t501","100\t1\t0\tinf\t0",
                        "100\t1\tnan\t0\t0","97\t1\t0\t0\t0","101\t1\t0\t0\t0",
                        "100\t1\t0\t0","100\t1\t0\t0\t0\t0"}) {
        replace_index("1\t100\t145825000\tIF\t0\t0\t1\t0\t0\t"+std::string(bad)+"\n");
        rejects();
    }
    replace_index("1\t100\t145825000\tUSB-D\t0\t0\t1\t0\t0\t100\t1\t0\t0\t0\n");rejects();
    replace_index("1\t100\t145825000\tIF\t0\t0\t1\t-\t-\t100\t1\t0\t0\t0\n");rejects();
    replace_index("1\t100\t145825000\tIF\t0\t0\t1\t0\t0\t98.25\t84000\t-4000\t-500\t500\n");
    result=replay_pass(index,s,events,{});
    check(result.find("alternate IF views 0 restored / 1 unavailable")!=result.npos,
          "A valid bounded view without captured history was synthesized or rejected");
    header=legacy;
    replace_index("1\t100\t145825000\tUSB-D\t0\t0\t1\t0\t0\n");rejects();
    replace_index(single);
    fs::resize_file(pcm,8);rejects();
    fs::resize_file(pcm,3);rejects();
    std::ofstream(pcm,std::ios::binary).write("\x00\x00\xc0\x7f",4);rejects();
    fs::resize_file(pcm,0);fs::resize_file(pcm,4);
    fs::rename(pcm,dir/"other");
    std::error_code ec;
    fs::create_symlink(dir/"other",pcm,ec);
    if(!ec)rejects();
}
} // namespace

int main() try {
    Temp tmp;
    integrity_and_gaps(tmp.root/"bounds");
    replay_corrections(tmp.root/"correction");
    fixed_if_ramps(tmp.root/"fixed-if-ramp");
    displaced_views(tmp.root/"alternate");
    displaced_page(tmp.root);
    generated_page(tmp.root/"recorded");
    generated_rapid_page(tmp.root/"rapid");
    std::cout<<"Receive-only SONATE pass replay passed\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
