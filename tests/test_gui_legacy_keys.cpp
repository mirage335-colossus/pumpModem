#include "../src/gui/legacy/keys.hpp"
#include "../src/gui/legacy/traffic.hpp"
#include "datapump/legacy/browser.hpp"
#include "datapump/legacy/fec.hpp"
#include "datapump/execution.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string_view>

namespace {
using namespace datapump;
using namespace datapump::gui;
using F=ui::Field;
using C=ui::Command;
void check(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
struct Scratch {
    std::filesystem::path directory=std::filesystem::temp_directory_path()/
        ("datapump-legacy-keys-ui-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Scratch() {std::filesystem::create_directory(directory);}
    ~Scratch() {std::error_code ignored;std::filesystem::remove_all(directory,ignored);}
};
ui::FieldState& field(legacy_ui::Keys::Fields& fields,F id) {return fields.at(static_cast<std::size_t>(id));}
void settled(legacy_ui::Keys& keys) {
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(180);
    for(;;) {
        execution::pump();keys.poll();
        if(!keys.busy())break;
        check(std::chrono::steady_clock::now()<deadline,"Legacy key operation exceeded the test deadline");
        execution::sleep_for(std::chrono::milliseconds(1));
    }
}
std::string text_path(const std::filesystem::path& path) {auto value=path.u8string();return {value.begin(),value.end()};}
void saving_admitted_keys_after_enable() {
    namespace fs=std::filesystem;
    Scratch scratch;
    legacy::auth::Keyring sender(scratch.directory/"sender");
    const auto root=sender.generate("K1ROOT"),child=sender.generate("K2CHILD");
    legacy_ui::Keys::Fields fields;legacy_ui::Keys keys(fields);
    const auto destination=scratch.directory/"created only when enabled";
    const auto root_path=destination/(root.id+".SQIsign-I--v3.0_2026.pub");
    const auto child_path=destination/(child.id+".SQIsign-I--v3.0_2026.pub");
    keys.edit(F::legacy_keys_directory,text_path(destination));
    keys.toggle(F::legacy_receive_keys,true);
    keys.received(keys.ring()->receive(sender.sign_public_key(root.id,root.id),true));
    keys.activate(C::legacy_approve_key);settled(keys);
    check(keys.trusted(root.id)&&!fs::exists(destination),"Session-only approval created a key folder");
    keys.set_automatic_file_saving(true);
    check(keys.trusted(root.id)&&fs::file_size(root_path)==166,"Enabling saving missed the earlier root");

    keys.set_automatic_file_saving(false);
    keys.received(keys.ring()->receive(sender.sign_public_key(root.id,child.id),true));
    settled(keys);
    check(keys.trusted(child.id)&&!fs::exists(child_path),"An endorsed key was lost or saved while disabled");
    std::ofstream(child_path,std::ios::binary)<<"conflict";
    keys.set_automatic_file_saving(true);
    check(field(fields,F::legacy_key_notice).text.find("save failed")!=std::string::npos&&
          fs::file_size(child_path)==8&&keys.trusted(child.id),"A save conflict was hidden or changed the key");
    fs::remove(child_path);
    keys.set_automatic_file_saving(false);
    keys.set_automatic_file_saving(true);
    check(keys.trusted(child.id)&&fs::file_size(child_path)==166&&
          std::distance(fs::directory_iterator(destination),fs::directory_iterator{})==2,
          "Retry did not save just the missing key");
}
template<class Predicate>void observed(legacy_ui::Keys& keys,Predicate predicate) {
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(8);
    while(!predicate()) {
        execution::pump();keys.poll();
        check(std::chrono::steady_clock::now()<deadline,"Running Legacy instance did not pick up a directory change");
        execution::sleep_for(std::chrono::milliseconds(2));
    }
}

void live_directory() {
    Scratch scratch;legacy::auth::Keyring owner(scratch.directory/"shared");
    const auto local=owner.generate("K1WATCH");
    legacy_ui::Keys::Fields fields;legacy_ui::Keys keys(fields);
    keys.edit(F::legacy_keys_directory,text_path(owner.directory()));
    observed(keys,[&]{return field(fields,F::legacy_identity).options.size()==1;});
    check(field(fields,F::legacy_callsign).text=="K1WATCH"&&keys.signer()==local.id&&keys.take_services().empty(),
        "Automatic directory discovery did not infer one private identity or opened a folder viewer");
    keys.select(F::legacy_key_list,local.filename);keys.edit(F::legacy_callsign,"W9MANUAL");
    const auto second=owner.generate("N2WATCH");
    observed(keys,[&]{return field(fields,F::legacy_identity).options.size()==2;});
    check(field(fields,F::legacy_callsign).text=="W9MANUAL"&&
        field(fields,F::legacy_identity).selected==local.id&&keys.targets()==std::vector<std::string>{local.id},
        "Background key discovery replaced an edited callsign, signing identity or checked rows");
    legacy::auth::Keyring other(scratch.directory/"remote");const auto remote=other.generate("W3WATCH");
    const auto incoming=owner.directory()/remote.filename;
    {std::ofstream partial(incoming);partial<<"DPLKEY1\n";}
    execution::sleep_for(std::chrono::milliseconds(1100));keys.poll();
    observed(keys,[&]{return !keys.busy();});
    check(field(fields,F::legacy_key_list).records.size()==2,"Incomplete copied public key became visible");
    std::filesystem::copy_file(other.directory()/remote.filename,incoming,std::filesystem::copy_options::overwrite_existing);
    observed(keys,[&]{return keys.trusted(remote.id);});
    check(field(fields,F::legacy_key_list).records.size()==3,"Completed public key was not added to the list");
    owner.quarantine(remote.id);
    observed(keys,[&]{return !keys.trusted(remote.id);});
    check(field(fields,F::legacy_key_list).records.size()==2,"External quarantine retained a trusted visible key");
    keys.toggle(F::legacy_receive_keys,true);
    // Start an old-directory scan and deliberately edit before consuming its
    // result. A new path must not silently keep the former signer or trust.
    execution::sleep_for(std::chrono::milliseconds(1100));keys.poll();
    const auto parent=scratch.directory/"other";std::filesystem::create_directory(parent);
    keys.edit(F::legacy_keys_directory,text_path(parent));
    check(!keys.trusted(local.id)&&field(fields,F::legacy_key_list).records.empty()&&
          field(fields,F::legacy_identity).selected.empty()&&keys.targets().empty()&&
          !field(fields,F::legacy_receive_keys).checked&&!keys.enabled(C::legacy_send_key),
          "Editing the store retained the old signer, receiving policy or trust");
    {std::ofstream partial(parent/remote.filename);partial<<"DPLKEY1\n";}
    const auto pause=std::chrono::steady_clock::now()+std::chrono::milliseconds(650);
    while(std::chrono::steady_clock::now()<pause) {
        execution::pump();keys.poll();execution::sleep_for(std::chrono::milliseconds(2));
    }
    check(!std::filesystem::exists(parent/".legacy-lock-v1")&&keys.ring()->directory().empty()&&
          field(fields,F::legacy_key_list).records.empty()&&!keys.trusted(local.id),
          "Incomplete intermediate store acquired a lock or stale metadata");
    keys.edit(F::legacy_callsign,"");keys.edit(F::legacy_keys_directory,text_path(other.directory()));
    observed(keys,[&]{return keys.trusted(remote.id);});
    check(keys.signer()==remote.id&&field(fields,F::legacy_key_list).records.size()==1&&
          !keys.trusted(local.id)&&keys.take_services().empty(),"New directory did not replace the old trust view");
    keys.close();observed(keys,[&]{return keys.ready_to_close();});

#if !defined(_WIN32) && !defined(__APPLE__)
    const auto* original=std::getenv("XDG_DATA_HOME");const std::optional<std::string> saved=original?std::optional<std::string>(original):std::nullopt;
    struct Restore {
        std::optional<std::string> value;
        ~Restore(){if(value)::setenv("XDG_DATA_HOME",value->c_str(),1);else ::unsetenv("XDG_DATA_HOME");}
    } restore{saved};
    const auto base=scratch.directory/"data";::setenv("XDG_DATA_HOME",text_path(base).c_str(),1);
    legacy::auth::Keyring defaults(base/"datapump"/"legacy-keys");const auto single=defaults.generate("N4DEFAULT");
    legacy_ui::Keys::Fields defaults_fields;legacy_ui::Keys default_keys(defaults_fields);
    observed(default_keys,[&]{return default_keys.trusted(single.id);});
    check(default_keys.signer()==single.id&&field(defaults_fields,F::legacy_callsign).text=="N4DEFAULT",
        "Existing default directory did not load automatically");
    default_keys.close();observed(default_keys,[&]{return default_keys.ready_to_close();});
#endif
}

void corrected_framing() {
    Scratch scratch;legacy_ui::Keys::Fields fields;legacy_ui::Keys keys(fields);
    keys.edit(F::legacy_keys_directory,text_path(scratch.directory));
    keys.edit(F::legacy_callsign,"K1FEC");keys.activate(C::legacy_generate_keys);settled(keys);
    const auto signer=keys.signer();
    keys.toggle(F::legacy_receive_keys,true);
    for(const char replacement:{'\r','\n'}) {
        legacy_ui::Stations stations(fields);legacy_ui::Traffic traffic(keys,stations);
        ui::FieldState transcript,draft,status;
        auto wire=legacy::auth::protect(keys.ring()->sign_text(signer,"CQ repaired"));
        wire.at(20)=replacement;
        legacy::Snapshot audio;
        audio.events.push_back({1,false,wire.substr(0,21),{}});
        traffic.consume(audio,{});
        traffic.present(transcript,draft,status,true);
        keys.toggle(F::legacy_receive_keys,false);
        check(!field(fields,F::legacy_receive_keys).enabled&&field(fields,F::legacy_receive_keys).checked&&
              !keys.enabled(C::legacy_open_keys),"Receive policy changed mid-verification");
        audio.events.push_back({2,false,wire.substr(21)+"\n\n\nplain chat\n",{}});
        traffic.consume(audio,{});
        const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(10);
        while(transcript.text.find("CQ repaired")==std::string::npos&&std::chrono::steady_clock::now()<end) {
            execution::pump();traffic.present(transcript,draft,status,true);
            execution::sleep_for(std::chrono::milliseconds(1));
        }
        check(field(fields,F::legacy_receive_keys).enabled&&transcript.text.find("plain chat")!=std::string::npos,
              "A completed signed frame suppressed ordinary chat or kept receive policy locked");
        check(std::ranges::any_of(transcript.spans,[&](const auto& span) {
            return span.key==signer&&transcript.text.substr(span.begin,span.end-span.begin)=="CQ repaired\n";
        }),"A false internal line break destroyed a correctable signed message");
    }
}

void stale_signed_utc_is_not_authenticated() {
    using namespace std::chrono_literals;
    Scratch scratch;legacy_ui::Keys::Fields fields;legacy_ui::Keys keys(fields);
    keys.edit(F::legacy_keys_directory,text_path(scratch.directory));
    keys.edit(F::legacy_callsign,"K1TIME");keys.activate(C::legacy_generate_keys);settled(keys);
    const auto signer=keys.signer();
    const auto expired=legacy::auth::on_air(keys.ring()->sign_text(
        signer,"CQ stale",legacy::auth::utc_now()-31s));
    legacy_ui::Stations stations(fields);legacy_ui::Traffic traffic(keys,stations);
    ui::FieldState transcript,draft,status;
    legacy::Snapshot audio;audio.events={{1,false,expired+"\n\n\n",{}}};
    traffic.consume(audio,{legacy::Mode::qpsk63,1500});
    const auto deadline=std::chrono::steady_clock::now()+10s;
    while(traffic.verification().empty()&&std::chrono::steady_clock::now()<deadline) {
        execution::pump();traffic.present(transcript,draft,status,false);
        execution::sleep_for(1ms);
    }
    check(traffic.verification().find("UTC")!=std::string::npos&&
          std::ranges::none_of(transcript.spans,[&](const auto& span){return span.key==signer;})&&
          transcript.text.find("CQ stale")!=std::string::npos,
          "Expired signed UTC gained authenticated presentation");
}

void verification_between_directory_scans() {
    Scratch scratch;legacy_ui::Keys::Fields fields;legacy_ui::Keys keys(fields);
    const auto directory=scratch.directory/"rx";
    keys.edit(F::legacy_keys_directory,text_path(directory));
    keys.activate(C::legacy_open_keys);settled(keys);
    legacy::auth::Keyring sender(scratch.directory/"tx");
    const auto peer=sender.generate("W1TEST");
    const auto wire=legacy::auth::on_air(sender.sign_text(peer.id,"CQ from new peer"));
    // A second instance installs the key after the last UI scan. Verifying
    // already sees the key on disk. Do not allow a later scan to rescue this
    // test or a duplicate packet to supply the authenticated copy.
    std::filesystem::copy_file(scratch.directory/"tx"/peer.filename,directory/peer.filename);
    legacy::auth::Keyring other(directory);
    const auto local=other.generate("K2LOCAL");
    check(!keys.trusted(peer.id),"New key was already in the UI cache");
    legacy_ui::Stations stations(fields);legacy_ui::Traffic traffic(keys,stations);
    ui::FieldState transcript,draft,status;
    legacy::Snapshot audio;audio.events={{1,false,wire+"\n\n\n",{}}};
    traffic.consume(audio,{legacy::Mode::qpsk63,1500});
    const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(10);
    do {
        execution::pump();traffic.present(transcript,draft,status,false);
        execution::sleep_for(std::chrono::milliseconds(1));
    } while(!field(fields,F::legacy_receive_keys).enabled&&std::chrono::steady_clock::now()<end);
    check(keys.trusted(peer.id)&&!transcript.spans.empty()&&transcript.spans.back().key==peer.id&&
          transcript.text.substr(transcript.spans.back().begin)=="CQ from new peer\n",
          "A key loaded during verification lost its authenticated copy before the next UI scan");
    keys.hover(peer.id);
    check(field(fields,F::legacy_hovered_key).text==peer.filename,"Verified peer missing from key hover");
    check(traffic.verification().find(peer.filename)!=std::string::npos,"Signature result lost its signer");
    observed(keys,[&]{return field(fields,F::legacy_identity).selected==local.id;});
    check(keys.signer()==local.id,"An early public inventory update suppressed private key discovery");
    // A fresh receive transaction must also see a removal made by a peer
    // before the scanner runs. The old copy must lose its identity too.
    other.quarantine(peer.id);
    audio.events={{2,false,legacy::auth::on_air(sender.sign_text(peer.id,"CQ after quarantine"))+"\n\n\n",{}}};
    traffic.consume(audio,{legacy::Mode::olivia4_2000,1500});
    do {
        execution::pump();traffic.present(transcript,draft,status,false);
        execution::sleep_for(std::chrono::milliseconds(1));
    } while(!field(fields,F::legacy_receive_keys).enabled&&std::chrono::steady_clock::now()<end);
    check(!keys.trusted(peer.id)&&std::ranges::none_of(transcript.spans,[](const auto& s){return !s.key.empty();})&&
          traffic.verification().find("Web of trust")!=std::string::npos&&
          field(fields,F::legacy_hovered_key).text.empty(),"An absent signer retained verified trust or lacked a diagnostic");
}

void protected_key_reception_requires_explicit_enable_and_review() {
    namespace fs=std::filesystem;
    using namespace std::chrono_literals;
    Scratch scratch;
    legacy::auth::Keyring sender(scratch.directory/"sender");
    legacy::auth::Keyring second_sender(scratch.directory/"second-sender");
    const auto first=sender.generate("W1PUBLIC");
    const auto second=second_sender.generate("K2PUBLIC");
    const auto first_wire=legacy::auth::on_air(sender.sign_public_key(first.id,first.id));
    const auto second_wire=legacy::auth::on_air(second_sender.sign_public_key(second.id,second.id));

    legacy_ui::Keys::Fields fields;
    legacy_ui::Keys keys(fields);
    const auto receiver_directory=scratch.directory/"receiver-created-only-after-approval";
    keys.edit(F::legacy_keys_directory,text_path(receiver_directory));
    legacy_ui::Stations stations(fields);
    legacy_ui::Traffic traffic(keys,stations);
    ui::FieldState transcript,draft,status;

    const auto receive=[&](std::uint64_t segment,std::string wire,bool enabled) {
        legacy::Snapshot audio;
        audio.events={{segment,false,std::move(wire)+"\n\n\n",{}}};
        traffic.consume(audio,{legacy::Mode::qpsk63,1500});
        const auto deadline=std::chrono::steady_clock::now()+10s;
        do {
            execution::pump();
            traffic.present(transcript,draft,status,enabled);
            execution::sleep_for(1ms);
        } while(!field(fields,F::legacy_receive_keys).enabled&&
                std::chrono::steady_clock::now()<deadline);
        check(field(fields,F::legacy_receive_keys).enabled,
              "Public-key verification did not release the receive control");
    };

    check(!field(fields,F::legacy_receive_keys).checked,
          "Public-key reception was unexpectedly enabled by default");
    // A forged readable label is still an observation, never a station
    // report or evidence about the key in the protected attachment.
    const auto forged="-pubkey- DE W1MAP QTH FN42"+first_wire.substr(first_wire.find('\n'));
    receive(1,forged,false);
    check(stations.empty()&&transcript.text.find("QTH FN42")!=std::string::npos,
          "Forged key preview was hidden or treated as a location report");
    check(traffic.verification().find(legacy::auth::keys_disabled)!=std::string::npos&&
          !keys.trusted(first.id)&&keys.ring()->keys().empty()&&
          !keys.enabled(C::legacy_approve_key)&&stations.empty()&&
          std::ranges::none_of(transcript.spans,[](const auto& span){return !span.key.empty();})&&
          !fs::exists(receiver_directory),
          "Disabled protected-key reception created an offer, identity, saved key, or QTH report");

    keys.toggle(F::legacy_receive_keys,true);
    check(field(fields,F::legacy_receive_keys).checked,
          "Explicit public-key receive enable did not take effect");
    // Re-send the first announcement and a separate self-signed key. Both
    // must remain offers until the operator reviews them, with only the front
    // offer consumed by approval.
    receive(2,first_wire,true);
    receive(3,second_wire,true);
    check(!keys.trusted(first.id)&&!keys.trusted(second.id)&&
          keys.enabled(C::legacy_approve_key)&&
          field(fields,F::legacy_key_notice).text.find("1 more key offer")!=std::string::npos&&
          stations.empty()&&
          std::ranges::none_of(transcript.spans,[](const auto& span){return !span.key.empty();})&&
          !fs::exists(receiver_directory),
          "Enabled reception bypassed review, saved a key, or interpreted key contents as QTH");

    keys.activate(C::legacy_approve_key);
    settled(keys);
    check(keys.trusted(first.id)&&!keys.trusted(second.id)&&
          keys.enabled(C::legacy_approve_key)&&stations.empty()&&
          !fs::exists(receiver_directory),
          "Approval did not consume only the selected offer or created persistent key data");
}

void chat_after_endorsement() {
    using namespace std::chrono_literals;
    Scratch scratch;legacy_ui::Keys::Fields fields;legacy_ui::Keys keys(fields);
    const auto directory=scratch.directory/"rx";
    std::filesystem::create_directory(directory);
    legacy::auth::Keyring sender(scratch.directory/"tx");
    const auto root=sender.generate("W1ROOT"),peer=sender.generate("K2PEER");
    std::filesystem::copy_file(scratch.directory/"tx"/root.filename,directory/root.filename);
    keys.edit(F::legacy_keys_directory,text_path(directory));
    keys.activate(C::legacy_open_keys);settled(keys);
    keys.toggle(F::legacy_receive_keys,true);
    check(keys.trusted(root.id)&&!keys.trusted(peer.id),"Unexpected initial endorsement trust");
    legacy_ui::Stations stations(fields);legacy_ui::Traffic traffic(keys,stations);
    ui::FieldState transcript,draft,status;
    legacy::Snapshot audio;
    audio.events={{1,false,legacy::auth::on_air(sender.sign_public_key(root.id,peer.id))+"\n\n\n",{}},
                  {2,false,legacy::auth::on_air(sender.sign_text(peer.id,"CQ first chat"))+"\n\n\n",{}}};
    traffic.consume(audio,{legacy::Mode::qpsk63,1500});
    const auto end=std::chrono::steady_clock::now()+10s;
    auto pump=[&] {
        check(std::chrono::steady_clock::now()<end,"Timed out waiting for endorsement and chat");
        execution::pump();traffic.present(transcript,draft,status,true);execution::sleep_for(1ms);
    };
    while(traffic.verification().empty())pump();
    // The first result dirtied the inventory and the same poll admitted
    // the next packet. Hold the refresh until its verification publishes.
    check(traffic.verification().find("accepted through")!=std::string::npos&&
          !field(fields,F::legacy_receive_keys).enabled,"Endorsement did not precede the queued chat");
    keys.poll(false);
    check(!keys.busy(),"A pending import refresh raced the next signature verification");
    while(!field(fields,F::legacy_receive_keys).enabled)pump();
    check(keys.trusted(peer.id)&&!transcript.spans.empty()&&transcript.spans.back().key==peer.id&&
          transcript.text.substr(transcript.spans.back().begin)=="CQ first chat\n",
          "Chat immediately following its trusted endorsement was left unsigned");
    keys.poll(false);check(keys.busy(),"Deferred key import refresh was discarded");
    settled(keys);
}

void unterminated_attachment() {
    using namespace std::chrono_literals;
    Scratch scratch;legacy_ui::Keys::Fields fields;legacy_ui::Keys keys(fields);
    keys.edit(F::legacy_keys_directory,text_path(scratch.directory));
    keys.edit(F::legacy_callsign,"K1TAIL");keys.activate(C::legacy_generate_keys);settled(keys);
    const auto signer=keys.signer();
    legacy_ui::Stations stations(fields);legacy_ui::Traffic traffic(keys,stations);
    ui::FieldState transcript,draft,status;
    const auto wire=legacy::auth::on_air(keys.ring()->sign_text(signer,"CQ lost tail"));
    const auto split=wire.size()/2;
    const auto config=legacy::Config{legacy::Mode::olivia4_2000,1500};
    const auto probe=[&] {
        const auto deadline=std::chrono::steady_clock::now()+10s;
        do {
            execution::pump();traffic.present(transcript,draft,status,false,std::chrono::steady_clock::now()+4s);
            execution::sleep_for(1ms);
        } while(!field(fields,F::legacy_receive_keys).enabled&&std::chrono::steady_clock::now()<deadline);
        check(field(fields,F::legacy_receive_keys).enabled,"Idle recovery never released the keyring");
    };
    legacy::Snapshot audio;audio.events={{1,false,wire.substr(0,split),{}}};
    traffic.consume(audio,config);probe();
    check(transcript.spans.size()==1&&transcript.spans.front().key.empty(),"An idle partial attachment gained trust");
    if(traffic.verification().find("incomplete or damaged")==std::string::npos)
        throw std::runtime_error("Unexpected incomplete attachment diagnostic: "+traffic.verification());
    audio.events={{2,false,wire.substr(split),{}}};
    traffic.consume(audio,config);probe();
    check(transcript.text==received_text(wire)+"\nCQ lost tail\n"&&transcript.spans.back().key==signer&&
          traffic.verification().find("Verified")!=std::string::npos,
          "Missing final line feeds lost a complete, verifiable attachment");
    audio.events={{3,false,"\n\n\n",{}}};
    traffic.consume(audio,config);probe();
    check(std::ranges::count(transcript.spans,signer,&ui::TextSpan::key)==1&&
          std::ranges::count(traffic.annotations(false),signer,&legacy_ui::Annotation::key)==1,
          "Late terminators replayed a verified message");
    audio.events={{4,false,wire+"\n\n\n",{}},{5,false,wire+"\n\n\n",{}}};
    traffic.consume(audio,config);probe();
    // Adjacent verified rows from one signer share a presentation span.
    check(transcript.spans.back().key==signer&&
          transcript.text.substr(transcript.spans.back().begin)=="CQ lost tail\nCQ lost tail\n"&&
          std::ranges::count(traffic.annotations(false),signer,&legacy_ui::Annotation::key)==3,
          "Fresh repeats of a signed telegram in the same batch lost a verified copy");
    traffic.clear_received(transcript);
    check(traffic.verification().empty(),"Clear received retained the preceding signature result");
    // The tuned and browser decoders can finish independently on one PCM
    // capture. One physical reception should only start one visual replay.
    audio.audio_segment=9;
    legacy::MonitorSnapshot monitor;
    monitor.active=true;monitor.segment=monitor.capture_segment=1;
    for(unsigned i=0;i<2;++i) {
        const auto sample=800000u*(i+1);
        audio.events={{6+i,false,wire+"\n\n\n",{},0,sample}};
        monitor.detections={{config,wire+"\n\n\n",false,sample+256}};
        auto tuned=[&]{traffic.consume(audio,config);probe();};
        auto browser=[&]{traffic.consume(monitor,config,true,audio.audio_segment);probe();};
        if(i==0) {tuned();browser();} else {browser();tuned();}
        check(std::ranges::count(traffic.annotations(false),signer,&legacy_ui::Annotation::key)==i+1,
              "Two decoders of one capture triggered separate verified replays");
    }
}

void readable_attachment() {
    Scratch scratch;legacy_ui::Keys::Fields fields;legacy_ui::Keys keys(fields);
    keys.edit(F::legacy_keys_directory,text_path(scratch.directory));
    keys.edit(F::legacy_callsign,"W1MAP");keys.activate(C::legacy_generate_keys);settled(keys);
    const auto signer=keys.signer();
    for(bool changed:{false,true}) {
        std::string message="DE W1MAP QTH FN42";
        if(changed)message+="\n"+std::string(414,'Z')+" END";
        legacy_ui::Stations stations(fields);legacy_ui::Traffic traffic(keys,stations);
        ui::FieldState transcript,draft,status;
        const auto frame=legacy::auth::on_air(keys.ring()->sign_text(signer,message));
        const auto at=frame.find("DPF1.");
        auto preview=frame.substr(0,at);
        if(changed)preview.replace(preview.find("FN42"),4,"JO21");
        legacy::Snapshot audio;audio.events={{1,false,preview,{}}};
        legacy::MonitorSnapshot monitor;monitor.detections={{{},preview}};
        traffic.consume(monitor,{});
        traffic.consume(audio,{});traffic.present(transcript,draft,status,false);
        check(transcript.text==preview&&transcript.spans.size()==1&&transcript.spans.front().key.empty(),
            "Ordinary received plaintext was hidden or authenticated before its signature");
        audio.events.push_back({2,false,frame.substr(at)+"\n\n\n",{}});
        const auto before_packet=legacy_ui::Waterfall::Clock::now();
        traffic.consume(audio,{});
        const auto after_packet=legacy_ui::Waterfall::Clock::now();
        const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(10);
        while((transcript.spans.empty()||transcript.spans.back().key.empty())&&std::chrono::steady_clock::now()<end) {
            execution::pump();traffic.present(transcript,draft,status,false);
            execution::sleep_for(std::chrono::milliseconds(1));
        }
        check(!transcript.spans.empty()&&transcript.spans.back().key==signer&&
            transcript.text.substr(transcript.spans.back().begin)==std::string(message)+"\n",
            "Authentication did not come from the recovered canonical message");
        const auto observation=received_text(preview+frame.substr(at)+"\n\n\n");
        check(transcript.spans.size()==2&&transcript.spans.front().key.empty()&&
            transcript.spans.front().end==observation.size()&&transcript.text.starts_with(observation),
            "Received preview or signature data disappeared, changed or acquired the signer's identity");
        const auto labels=traffic.annotations(false);
        check(!labels.empty()&&labels.front().received_at>=before_packet&&labels.front().received_at<=after_packet,
              "The verified copy lost its packet observation time");
        check(labels.size()==(changed?5:4)&&labels.front().key==signer&&labels.front().text==received_row_text(message)&&
              labels[1].key.empty()&&labels[1].text==received_row_text(frame.substr(at))&&labels[labels.size()-2].key.empty()&&
              labels[labels.size()-2].text.find(changed?"JO21":"FN42")!=std::string::npos&&
              labels.back().key.empty()&&labels.back().text.starts_with("-signed-"),
              "Waterfall removed or relabelled an earlier unsigned observation");
        check(changed?labels.front().timing_sources.empty():
              labels.front().timing_sources.size()==1&&labels.front().timing_sources.front().serial==labels[2].serial&&
              labels.front().timing_sources.front().first==0&&labels.front().timing_sources.front().end==message.size(),
              "Verified waterfall timing was missing or borrowed from a changed preview");
        traffic.block_unsigned(true,transcript);stations.publish();
        check(transcript.text==std::string(message)+"\n"&&field(fields,F::legacy_map_list).records.size()==1&&
            field(fields,F::legacy_map_detail).text.find("FN42")!=std::string::npos,
            "Invalid location survived authenticated-only filtering");
    }
}

void preview_timing_association() {
    Scratch scratch;legacy_ui::Keys::Fields fields;legacy_ui::Keys keys(fields);
    keys.edit(F::legacy_keys_directory,text_path(scratch.directory));
    keys.edit(F::legacy_callsign,"W1TIMING");keys.activate(C::legacy_generate_keys);settled(keys);
    const auto signer=keys.signer();
    for(const int scenario:{0,1,2,3,4,5}) {
        const std::string message=scenario==0?"CQ REPEAT\nCQ REPEAT":
            scenario==1?"-signed- quoted\nDPF1.quoted\nDPL1.quoted\n-pubkey- quoted":
            scenario==5?"CQ\n\nEND":"CQ ORIGINAL";
        legacy_ui::Stations stations(fields);legacy_ui::Traffic traffic(keys,stations);
        ui::FieldState transcript,draft,status;
        const auto frame=legacy::auth::on_air(keys.ring()->sign_text(signer,message));
        const auto at=frame.find("\nDPF1.-signature-.")+1;
        check(at>0,"Timing fixture could not find its attachment");
        legacy::Snapshot audio;audio.audio_segment=8;
        if(scenario!=2) {
            audio.events={{1,false,frame.substr(0,at),{},0,16000}};
            traffic.consume(audio,{});
            if(scenario==3)traffic.clear_received(transcript);
            if(scenario==4) {
                // Remove all early labels while retaining this assembly.
                legacy::MonitorSnapshot monitor;monitor.segment=9;
                for(unsigned n=0;n<legacy_ui::Waterfall::annotation_capacity;++n) {
                    monitor.detections={{{.carrier_hz=2500},"observation "+std::to_string(n),true}};
                    traffic.consume(monitor,{},false);
                }
            }
        }
        audio.events={{scenario==2?1U:2U,false,frame.substr(at)+"\n\n\n",{},0,32000}};
        traffic.consume(audio,{});
        const auto deadline=legacy_ui::Waterfall::Clock::now()+std::chrono::seconds(10);
        while((transcript.spans.empty()||transcript.spans.back().key.empty())&&legacy_ui::Waterfall::Clock::now()<deadline) {
            execution::pump();traffic.present(transcript,draft,status,false);
            execution::sleep_for(std::chrono::milliseconds(1));
        }
        const auto labels=traffic.annotations(false);
        check(!labels.empty()&&labels.front().key==signer&&labels.front().text==received_row_text(message),
              "Timing fixture lost its independently verified body");
        const auto& sources=labels.front().timing_sources;
        if(scenario>=2&&scenario<=4) {
            check(sources.empty(),"A missing, cleared or discarded preview supplied verified timing");
            continue;
        }
        check(sources.size()==(scenario==1?4U:2U),"Multiline body lost a preview timing source");
        std::uint64_t previous=0;
        for(const auto& source:sources) {
            const auto raw=std::ranges::find(labels,source.serial,&legacy_ui::Annotation::serial);
            check(raw!=labels.end()&&raw->key.empty()&&source.serial!=previous&&source.first<source.end&&
                  raw->text.substr(source.skip)==received_row_text(std::string_view(message).substr(source.first,source.end-source.first))&&
                  source.skip==(scenario==1?1U:0U),
                  "Timing borrowed a different line, authenticated raw text, or lost quoting offsets");
            previous=source.serial;
        }
    }
}

void clear_received() {
    Scratch scratch;legacy_ui::Keys::Fields fields;legacy_ui::Keys keys(fields);
    keys.edit(F::legacy_keys_directory,text_path(scratch.directory));
    keys.edit(F::legacy_callsign,"W1CLEAR");keys.activate(C::legacy_generate_keys);settled(keys);
    const auto signer=keys.signer();
    legacy_ui::Stations stations(fields);legacy_ui::Traffic traffic(keys,stations);
    ui::FieldState transcript,draft,status;
    const legacy::Config config{legacy::Mode::bpsk125,1500};
    traffic.presentation.submitted("ABC",7);
    draft.text="ABC";
    legacy::Snapshot audio;audio.transmission=7;audio.sent_bytes=1;
    audio.events={{1,false,"OLD RX\n",{}},{2,true,"A",{}}};
    traffic.consume(audio,config);traffic.present(transcript,draft,status,false);
    check(transcript.text=="OLD RX\nA"&&draft.text=="BC","Initial mixed traffic fixture failed");

    // Clear both displayed and queued traffic while the TX is still active.
    audio.sent_bytes=2;
    audio.events={{3,false,"QUEUED RX\n",{}},{4,true,"B",{}}};
    traffic.consume(audio,config);
    legacy::MonitorSnapshot monitor;
    monitor.detections={{{legacy::Mode::bpsk125,2700},"unfinished"}};
    traffic.consume(monitor,config,false);
    traffic.clear_received(transcript);
    check(transcript.text.empty()&&transcript.spans.empty()&&traffic.annotations(false).empty(),"Clear retained chat or plot labels");
    traffic.present(transcript,draft,status,false);
    check(transcript.text.empty()&&draft.text=="C","Clear replayed queued TX or discarded draft progress");
    traffic.set_shellcode(true,transcript);traffic.set_shellcode(false,transcript);
    traffic.block_unsigned(true,transcript);traffic.block_unsigned(false,transcript);
    check(transcript.text.empty(),"Clear left hidden chat buffers behind");

    // An admitted verification may finish after clearing. It must still
    // release the keyring lock without restoring old chat, map or labels.
    const auto frame=legacy::auth::on_air(keys.ring()->sign_text(signer,"DE W1CLEAR QTH FN42"));
    audio.events={{5,false,frame+"\n\n\n",{}}};traffic.consume(audio,config);
    traffic.present(transcript,draft,status,false);
    check(!field(fields,F::legacy_receive_keys).enabled,"Verification did not start");
    // The readable on-air preview already supplied an unsigned location.
    // Clearing the map must also suppress the pending verification's marker.
    stations.publish();
    check(field(fields,F::legacy_map_list).records.size()==1,"The unsigned preview did not establish map history");
    traffic.clear_received(transcript);
    traffic.clear_map_spots();
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
    while(!field(fields,F::legacy_receive_keys).enabled&&std::chrono::steady_clock::now()<deadline) {
        execution::pump();traffic.present(transcript,draft,status,false);
        execution::sleep_for(std::chrono::milliseconds(1));
    }
    stations.publish();
    check(field(fields,F::legacy_receive_keys).enabled&&transcript.text.empty()&&
          traffic.annotations(false).empty()&&field(fields,F::legacy_map_list).records.empty()&&
          stations.points().empty()&&keys.trusted(signer),
          "A pre-clear verification restored received content");
    audio.events={{6,false,"NEW RX\n",{}},{7,true,"C",{}}};audio.sent_bytes=3;
    traffic.consume(audio,config);traffic.present(transcript,draft,status,false);
    check(transcript.text=="NEW RX\nC"&&draft.text.empty(),"Reception or TX progress did not resume after clear");
    traffic.present(transcript,draft,status,false);
    check(transcript.text=="NEW RX\nC","Post-clear traffic was duplicated");
    audio.events={{8,false,"DE W1CLEAR QTH FN42\n",{}}};traffic.consume(audio,config);
    stations.publish();
    check(stations.points().size()==1,"A fresh reception did not restore the cleared grid");
    traffic.present(transcript,draft,status,false);
    traffic.close();
}

void clear_map_during_verification() {
    Scratch scratch;legacy_ui::Keys::Fields fields;legacy_ui::Keys keys(fields);
    keys.edit(F::legacy_keys_directory,text_path(scratch.directory));
    keys.edit(F::legacy_callsign,"W1CLEAR");keys.activate(C::legacy_generate_keys);settled(keys);
    const auto signer=keys.signer();
    legacy_ui::Stations stations(fields);legacy_ui::Traffic traffic(keys,stations);
    ui::FieldState transcript,draft,status;
    const legacy::Config config{legacy::Mode::bpsk125,1500};
    legacy::Snapshot audio;
    const auto frame=legacy::auth::on_air(keys.ring()->sign_text(signer,"DE W1CLEAR QTH FN43"));
    audio.events={{1,false,frame+"\n\n\n",{}}};
    traffic.consume(audio,config);traffic.present(transcript,draft,status,false);
    stations.publish();
    check(!field(fields,F::legacy_receive_keys).enabled&&stations.points().size()==1,
          "Map-only clear fixture did not start verification");
    traffic.clear_map_spots();
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
    while(!field(fields,F::legacy_receive_keys).enabled&&std::chrono::steady_clock::now()<deadline) {
        execution::pump();traffic.present(transcript,draft,status,false);
        execution::sleep_for(std::chrono::milliseconds(1));
    }
    stations.publish();
    check(field(fields,F::legacy_receive_keys).enabled&&stations.points().empty()&&
          transcript.text.find("DE W1CLEAR QTH FN43")!=std::string::npos,
          "Map-only clear lost the pending text or restored a stale marker");
    audio.events={{2,false,"DE W1CLEAR QTH FN43\n",{}}};
    traffic.consume(audio,config);stations.publish();
    check(stations.points().size()==1,"First fresh reception did not restore the grid after map-only clear");
    traffic.close();
}

void interrupted_observations() {
    legacy_ui::Keys::Fields fields;legacy_ui::Keys keys(fields);
    legacy_ui::Stations stations(fields);legacy_ui::Traffic traffic(keys,stations);
    ui::FieldState transcript,draft,status;
    const legacy::Config tuned{legacy::Mode::bpsk125,1500};
    const legacy::Config near{legacy::Mode::bpsk125,1510};
    const std::string partial="-signed- SQIsign\nCQ TEST\nDPF1.-signature-.ab+Cd/01234";
    legacy::Snapshot local;
    local.events={{1,false,partial,{}}};
    traffic.consume(local,tuned);
    legacy::MonitorSnapshot monitor;
    monitor.detections={{near,partial}};
    traffic.consume(monitor,tuned);
    traffic.present(transcript,draft,status,false);
    check(transcript.text==received_text(partial),"Small carrier estimation error duplicated tuned wire data");
    ++monitor.segment;
    for(const auto& piece:{partial.substr(0,29),partial.substr(29)}) {
        monitor.detections={{near,piece}};traffic.consume(monitor,tuned,false);
    }
    ++monitor.segment;monitor.detections.clear();traffic.consume(monitor,tuned,false);
    traffic.present(transcript,draft,status,false);
    check(transcript.text==received_text(partial+"\nBPSK125 1510 Hz\n"+partial)&&
        transcript.spans.size()==1&&transcript.spans.front().key.empty(),
        "Interrupted detached attachment was hidden, duplicated or treated as signed");
    traffic.block_unsigned(true,transcript);
    check(transcript.text.empty(),"Unsigned filter leaked a partial signature record");
}

void nearby_qpsk_labels() {
    // +12 Hz is inside the old duplicate radius, but the tuned QPSK63
    // decoder can lose the signal while the browser still copies it.
    for(double hz:{1500.,1512.}) {
        legacy_ui::Keys::Fields fields;legacy_ui::Keys keys(fields);
        legacy_ui::Stations stations(fields);legacy_ui::Traffic traffic(keys,stations);
        const legacy::Config tuned{legacy::Mode::qpsk63,1500};
        const std::string line="CQ TEST QTH FN42 CQ TEST QTH FN42";
        legacy::Transmitter tx({tuned.mode,hz},"\n\n\n"+line+"\n"+line+"\n");
        legacy::Snapshot audio;legacy::MonitorSnapshot monitor;
        std::uint64_t serial=0,end=0;
        legacy::Receiver receiver(tuned,[&](std::string_view text) {
            audio.events.push_back({++serial,false,std::string(text),{},0,end});
        });
        legacy::SignalBrowser browser(1,{},[&](legacy::Config config,std::string_view text,std::uint64_t stamp) {
            monitor.detections.push_back({config,std::string(text),false,stamp});
        });
        const auto poll=[&] {
            traffic.consume(audio,tuned);audio.events.clear();
            traffic.consume(monitor,tuned,true,audio.audio_segment);monitor.detections.clear();
        };
        std::vector<float> block(400);
        while(const auto n=tx.read(block)) {
            end+=n;
            const auto part=std::span(block).first(n);
            receiver.push(part);browser.push(part);poll();
        }
        browser.push(std::vector<float>(legacy::sample_rate));browser.flush();poll();
        const auto labels=traffic.annotations(false);
        check(labels.size()==2&&std::ranges::all_of(labels,[&](const auto& label) {
            return label.config.mode==tuned.mode&&std::abs(label.config.carrier_hz-hz)<1&&
                   label.key.empty()&&label.text==line;
        }),"A nearby browser signal was suppressed, duplicated or assigned to the wrong carrier");
    }
    legacy_ui::Keys::Fields fields;legacy_ui::Keys keys(fields);
    legacy_ui::Stations stations(fields);legacy_ui::Traffic traffic(keys,stations);
    const legacy::Config tuned{legacy::Mode::qpsk63,1500},near{legacy::Mode::qpsk63,1503};
    legacy::Snapshot audio;legacy::MonitorSnapshot monitor;
    const auto browser=[&](std::string text,std::uint64_t end) {
        monitor.detections={{near,std::move(text),false,end}};
        traffic.consume(monitor,tuned,true,audio.audio_segment);
    };
    audio.events={{1,false,"CQ ONE",{},0,9000}};
    traffic.consume(audio,tuned);
    browser("CQ ",8800);
    const auto shared=traffic.annotations(false);
    check(shared.size()==1&&shared.front().text=="CQ ONE","A delayed decoder shortened an existing label");
    browser("TWO\n",10000);
    const auto distinct=traffic.annotations(false);
    check(distinct.size()==2&&distinct.front().text=="CQ TWO"&&distinct.back().text=="CQ ONE",
          "Diverging receiver text overwrote an earlier observation");
    audio.events={{2,false,"\nCQ THREE\n",{},0,11000}};
    traffic.consume(audio,tuned);
    browser("CQ THREE\n",51000);
    check(std::ranges::count(traffic.annotations(false),"CQ THREE",&legacy_ui::Annotation::text)==2,
          "A later repetition of the same text was treated as a duplicate");
}

void simultaneous_records() {
    legacy_ui::Keys::Fields fields;legacy_ui::Keys keys(fields);
    legacy_ui::Stations stations(fields);legacy_ui::Traffic traffic(keys,stations);
    ui::FieldState transcript,draft,status;
    const legacy::Config tuned{legacy::Mode::bpsk125,1500},off{legacy::Mode::bpsk125,2731.4};
    legacy::MonitorSnapshot monitor;legacy::Snapshot local;
    const auto other=[&](std::string part) {
        monitor.detections={{off,std::move(part)}};traffic.consume(monitor,tuned);
        traffic.present(transcript,draft,status,false);
    };
    const auto selected=[&](std::uint64_t serial,std::string part) {
        local.events={{serial,false,std::move(part),{}}};traffic.consume(local,tuned);
        traffic.present(transcript,draft,status,false);
    };
    other("-signed- SQIsign\nCQ OFF CHANNEL\nDPF1.-signature-.ab");
    selected(1,"CQ ON ");
    other("cD+.x");
    selected(2,"CHANNEL\n");
    other("yZ");
    const auto expected="\nBPSK125 2731 Hz\n-signed- SQIsign\nCQ OFF CHANNEL\nDPF1.-signature-.abcD+.xyZ"
                        "\nBPSK125 1500 Hz\nCQ ON CHANNEL\n";
    check(transcript.text==received_text(expected),"Concurrent tuned text spliced into a monitor record");
    traffic.block_unsigned(true,transcript);
    check(transcript.text.empty(),"Unsigned filtering leaked a simultaneous record");
    traffic.block_unsigned(false,transcript);traffic.set_shellcode(true,transcript);
    check(transcript.text==expected,"Changing the received-text filter reordered channel fragments");
}

void olivia_browser_alias() {
    // A single Olivia-4/2k waveform may decode at both 1500 Hz and a
    // browser estimate at 1638 Hz. The old 125 Hz rule displayed the
    // whole attachment twice. Frequency alone must not merge two stations.
    const legacy::Config tuned{legacy::Mode::olivia4_2000,1500},alias{legacy::Mode::olivia4_2000,1638};
    const std::string prefix="-signed- SQIsign\nthe quick brown fox jumps over the lazy dog\nDPF1.-signature-.";
    const std::string payload="aaD/01bCde23fGH45ijK67lmN89opQrsTuVwxYz-signature-.0123456789abcdefghijkLMNOPQRSTUVWXYZ";
    const auto wire=prefix+payload;
    const auto run=[&](std::string other,std::uint64_t delay,legacy::Config detected,
                      std::string reference={},std::size_t chunk=8) {
        if(reference.empty())reference=wire;
        legacy_ui::Keys::Fields fields;legacy_ui::Keys keys(fields);
        legacy_ui::Stations stations(fields);legacy_ui::Traffic traffic(keys,stations);
        ui::FieldState transcript,draft,status;
        legacy::Snapshot audio;audio.audio_segment=7;
        legacy::MonitorSnapshot monitor;monitor.segment=3;
        std::uint64_t serial=0;
        const auto browser=[&](std::size_t at,std::size_t length) {
            const auto end=12000+(at+length)*512+delay;
            monitor.detections={{detected,other.substr(at,length),false,end}};
            traffic.consume(monitor,tuned,true,audio.audio_segment);
        };
        std::size_t seen=0;
        for(std::size_t at=0;at<reference.size();at+=chunk) {
            const auto n=std::min(chunk,reference.size()-at);
            audio.events={{++serial,false,reference.substr(at,n),{},0,12000+(at+n)*512}};
            traffic.consume(audio,tuned);
            if(at>=chunk&&seen<other.size()) {
                const auto count=std::min(chunk,other.size()-seen);
                browser(seen,count);seen+=count;
            }
            traffic.present(transcript,draft,status,false);
        }
        while(seen<other.size()) {
            const auto count=std::min(chunk,other.size()-seen);
            browser(seen,count);seen+=count;
            traffic.present(transcript,draft,status,false);
        }
        auto labels=traffic.annotations(false);
        check(std::ranges::all_of(labels,[](const auto& label){return label.key.empty();}),
              "A raw Olivia alias gained an authenticated identity");
        return std::pair{transcript.text,std::move(labels)};
    };
    const auto duplicate=run(wire,0,alias);
    check(duplicate.first==received_text(wire),"One Olivia transmission duplicated its signed wire in chat");
    check(duplicate.second.size()==3&&std::ranges::count(duplicate.second,received_row_text("DPF1.-signature-."+payload),
          &legacy_ui::Annotation::text)==1,"One Olivia transmission produced two sets of waterfall labels");

    auto different=wire;
    different.replace(different.find("quick"),5,"other");
    const auto other=run(different,0,alias);
    check(other.first==received_text(wire+"\nOlivia-4/2k 1638 Hz\n"+different),
          "A different nearby Olivia message was hidden as an alias");
    // A shared suffix longer than the lookup window is not enough.
    const auto common=std::string(96,'c');
    auto longer=wire;longer.insert(longer.find("dog"),common);
    auto earlier=longer;earlier.replace(earlier.find("quick"),5,"other");
    const auto shared_tail=run(earlier,0,alias,longer);
    check(shared_tail.first==received_text(longer+"\nOlivia-4/2k 1638 Hz\n"+earlier)&&
          std::ranges::any_of(shared_tail.second,[](const auto& a){return a.text.starts_with("the other brown");}),
          "A shared end of a long message erased distinct earlier text");
    auto changed=wire;changed.replace(changed.find("0123456789"),10,"9876543210");
    const auto divergent=run(changed,0,alias);
    check(divergent.first==received_text(wire+"\nOlivia-4/2k 1638 Hz\n"+changed),
          "Matching Olivia plaintext hid a divergent signature observation");
    const auto later=run(wire,5*legacy::sample_rate,alias);
    check(later.first==received_text(wire+"\nOlivia-4/2k 1638 Hz\n"+wire),
          "A later identical transmission was merged with old tuned text");
    const auto distant=run(wire,0,{tuned.mode,2300});
    check(distant.first==received_text(wire+"\nOlivia-4/2k 2300 Hz\n"+wire),
          "A distinct carrier with matching text was hidden as an alias");
    std::string long_wire=prefix;
    for(int i=0;i<150;++i)long_wire+=payload;
    const auto long_copy=run(long_wire,0,alias,long_wire,1);
    check(long_copy.first==received_text(long_wire),"A long signed attachment escaped bounded duplicate correlation");

    // Reacquisition can start in the middle of the signature, with sample
    // dates unavailable after an overrun. A filtered prefix comparison
    // cannot recognize this suffix as the same received byte sequence.
    legacy_ui::Keys::Fields fields;legacy_ui::Keys keys(fields);
    legacy_ui::Stations stations(fields);legacy_ui::Traffic traffic(keys,stations);
    legacy::Snapshot audio;audio.audio_segment=7;audio.events={{1,false,wire,{},0,15000}};
    traffic.consume(audio,tuned);
    const auto original=traffic.annotations(false);
    legacy::MonitorSnapshot monitor;monitor.loss=true;monitor.segment=8;
    const auto suffix=wire.substr(prefix.size()+17);
    for(std::size_t at=0;at<suffix.size();at+=8) {
        monitor.detections={{alias,suffix.substr(at,8)}};
        traffic.consume(monitor,tuned,true,audio.audio_segment);
    }
    auto recovered=traffic.annotations(false);
    check(recovered.size()==original.size(),"Mid-attachment reacquisition left a duplicate waterfall suffix");
    monitor.detections={{alias," DIVERGENT"}};traffic.consume(monitor,tuned,true,audio.audio_segment);
    recovered=traffic.annotations(false);
    check(recovered.size()==original.size()+1&&recovered.front().config.carrier_hz==alias.carrier_hz&&
          recovered.front().text==received_row_text(suffix+" DIVERGENT"),
          "A diverging reacquired observation lost its earlier bytes");

    for(int scenario:{0,1,2,3}) {
        legacy_ui::Keys::Fields f;legacy_ui::Keys k(f);legacy_ui::Stations s(f);legacy_ui::Traffic t(k,s);
        ui::FieldState transcript,draft,status;
        legacy::Snapshot selected;selected.audio_segment=7;
        const auto split=wire.size()-8;
        selected.events={{1,false,wire.substr(0,split),{},0,10000}};t.consume(selected,tuned);
        legacy::MonitorSnapshot ahead;ahead.segment=3;
        auto other=wire;
        if(scenario==1)other.replace(split,8,"different");
        ahead.detections={{alias,other+(scenario==3?"":"\n\n"),false,10100}};
        t.consume(ahead,tuned,true,selected.audio_segment);t.present(transcript,draft,status,false);
        check(transcript.text==received_text(wire.substr(0,split)),
              "A marginally leading browser duplicated or prematurely discarded its uncertain tail");
        if(scenario==3) {
            t.present(transcript,draft,status,false,legacy_ui::Waterfall::Clock::now()+std::chrono::seconds(4));
            check(transcript.text.find(received_text("\nOlivia-4/2k 1638 Hz\n"+other))!=std::string::npos,
                  "An unterminated leading browser observation stayed hidden indefinitely");
            t.close();continue;
        }
        if(scenario==2) {
            t.clear_received(transcript);
            check(t.receiving_status().empty(),"Clear retained in-flight signature progress");
        }
        selected.events={{2,false,wire.substr(split)+"\n\n",{},0,10100}};
        t.consume(selected,tuned);t.present(transcript,draft,status,false);
        if(scenario==0)check(transcript.text==received_text(wire+"\n\n"),
            "A leading browser copy reappeared after tuned reception caught up");
        if(scenario==1)check(transcript.text.find(received_text("\nOlivia-4/2k 1638 Hz\n"+other+"\n"))!=std::string::npos,
            "A divergent leading signature lost its held bytes at completion");
        if(scenario==2)check(transcript.text==received_text(wire.substr(split)+"\n\n"),
            "A cleared pending browser copy reappeared");
        t.close();
    }
}

void receiving_signature_status() {
    legacy_ui::Keys::Fields fields;legacy_ui::Keys keys(fields);
    legacy_ui::Stations stations(fields);legacy_ui::Traffic traffic(keys,stations);
    legacy::Snapshot audio;ui::FieldState transcript;
    const std::string wire="DPF1.-signature-.aBcdEf012345";
    audio.events={{1,false,wire,{}}};traffic.consume(audio,{});
    check(traffic.receiving_status()=="Receiving signature · "+std::to_string(wire.size())+" characters · unverified",
          "An incomplete signature lacked conservative receive progress");
    traffic.clear_received(transcript);
    check(traffic.receiving_status().empty(),"Clear retained an incomplete signature status");
    legacy::MonitorSnapshot monitor;
    const std::string key="DPF1.-pubkey-.AbCdEf012345";
    monitor.detections={{{legacy::Mode::bpsk125,2700},key}};
    traffic.consume(monitor,{},false);
    check(traffic.receiving_status()=="Receiving public key · "+std::to_string(key.size())+" characters · unverified",
          "A monitor public key lacked unverified receive progress");
    traffic.clear_received(transcript);
    check(traffic.receiving_status().empty(),"Clear retained a monitor public key status");
}

void observation_history() {
    legacy_ui::Keys::Fields fields;legacy_ui::Keys keys(fields);
    legacy_ui::Stations stations(fields);legacy_ui::Traffic traffic(keys,stations);
    legacy::MonitorSnapshot monitor;
    const legacy::Config cw{legacy::Mode::morse,900};
    ui::FieldState transcript,draft,status;
    legacy::Snapshot audio;
    audio.events={{1,false,"FIRST",{}},{3,false,"SECOND",{}}};
    traffic.consume(audio,cw);traffic.reset_tuned();traffic.present(transcript,draft,status,false);
    check(transcript.text=="FIRST\nSECOND","A capture gap merged two CW rows or added a trailing empty row");
    audio.events={{4,false,"THIRD",{}}};traffic.consume(audio,cw);traffic.reset_tuned();traffic.reset_tuned();
    audio.events={{5,false,"\nFOURTH",{}}};traffic.consume(audio,cw);traffic.present(transcript,draft,status,false);
    check(transcript.text=="FIRST\nSECOND\nTHIRD\nFOURTH","CW restart lost or duplicated a newline");
    const auto receive=[&](std::string text) {
        monitor.detections={{cw,std::move(text)}};
        traffic.consume(monitor,cw);return traffic.annotations(false);
    };
    const auto first=receive("CQ");
    const auto next=receive(" TEST\nCQ");
    const auto both=receive(" TEST\n");
    check(first.size()==1&&next.size()==2&&both.size()==2&&first[0].serial==both[1].serial&&
        next[0].serial==both[0].serial&&both[0].serial!=both[1].serial&&
        both[0].text=="CQ TEST"&&both[1].text==both[0].text,
        "Repeated same-channel CW erased history or duplicated a partial label");
    const auto before=transcript.text;
    monitor.detections={{{legacy::Mode::bpsk31,100},"DCS 023N / 047I",true}};
    traffic.consume(monitor,cw);
    monitor.detections.clear();
    monitor.time_log.push({100,legacy::TimeOfDay{legacy::TimeSource::wwv,6*3600+32*60+59}});
    monitor.time_log.push({100,legacy::TimeOfDay{legacy::TimeSource::wwv,86400}});
    monitor.time_log.push({100,legacy::TimeOfDay{static_cast<legacy::TimeSource>(255),0}});
    monitor.time_log.push({1000,legacy::HlaObservation{367,24,60}});
    traffic.consume(monitor,cw);traffic.present(transcript,draft,status,false);
    monitor.time_log.clear();
    const auto radio=traffic.annotations(false);
    check(transcript.text==before&&radio.size()==4&&radio[0].observation&&radio[1].observation&&
          radio[0].visible&&radio[0].text=="WWV/WWVH 06h32m59s UTC"&&radio[1].text=="DCS 023N / 047I"&&
          radio[0].serial!=radio[1].serial&&radio[2].serial==both[0].serial,
          "Receive-only signals entered chat or displaced earlier labels");
    traffic.block_unsigned(true,transcript);
    check(!traffic.annotations(false).front().visible,"Unsigned radio observation escaped filtering");
    traffic.block_unsigned(false,transcript);
    check(traffic.annotations(false).front().visible&&transcript.text==before,
          "Restoring radio labels changed received text");
    monitor.active=true;monitor.segment=monitor.capture_segment=2;
    monitor.detections={{{legacy::Mode::bpsk31,1500},"WSPR-2 K1ABC FN42 23",true},
                        {{legacy::Mode::bpsk31,100},"DCS 023N / 047I",true},
                        {{legacy::Mode::ft4,1700},"CQ W9XYZ EN37"}};
    traffic.consume(monitor,cw,true,{},true,false,"WSPR 20 m");
    traffic.present(transcript,draft,status,false);
    check(transcript.text.find("WSPR 20 m / WSPR-2 K1ABC FN42 23")!=std::string::npos&&
          transcript.text.find("WSPR 20 m / FT4")!=std::string::npos&&
          transcript.text.find("DCS")==std::string::npos,"Scan transcript lost WSPR/FT or included tone diagnostics");
    monitor.capture_segment=3;
    traffic.consume(monitor,cw,true,{},true,false,"FT8 40 m");
    traffic.present(transcript,draft,status,false);
    check(transcript.text.find("Earlier RX / WSPR-2")!=std::string::npos&&
          transcript.text.find("FT8 40 m")==std::string::npos,"Scan credited delayed reports to a new dial");
    traffic.block_unsigned(true,transcript);
    check(transcript.text.find("K1ABC")==std::string::npos,"Unverified WSPR scan report escaped filtering");
    traffic.block_unsigned(false,transcript);
    for(int i=0;i<700;++i)receive("DE TEST "+std::to_string(i)+"\n");
    const auto history=traffic.annotations(false);
    check(history.size()==legacy_ui::Waterfall::annotation_capacity&&
          history.front().text=="DE TEST 699"&&history.back().text=="DE TEST 60",
          "Waterfall history did not retain the newest bounded annotations");
}

void distress_transcript_retention() {
    using namespace std::chrono;
    legacy_ui::TextPresentation presentation;
    ui::FieldState transcript,draft;
    legacy::Snapshot snapshot;
    const auto time=sys_days{year{2026}/12/19}+12h+34min+56s+7ms;
    const legacy::SosMatch alert{0,8000,700,12,time};
    for(const auto& [fraction,expected]:{std::pair{0ms,"000ms"},std::pair{7ms,"007ms"},
                                         std::pair{70ms,"070ms"},std::pair{999ms,"999ms"}}) {
        legacy_ui::TextPresentation check_time;
        ui::FieldState stamped;
        auto match=alert;match.received_at=floor<seconds>(time)+fraction;
        snapshot.events={{1,false,"",{},0,0,match}};
        check_time.update(snapshot,stamped,draft);
        check(stamped.text.ends_with(std::string("56_")+expected+"\n"),"SOS milliseconds need three digits");
    }
    snapshot.events={{1,false,"",{},0,0,alert}};
    presentation.update(snapshot,transcript,draft);
    const std::string label="\nMorse 700 Hz  SOS +12dB 2026-12-19-12_34_56_007ms\n";
    check(presentation.has_sos()&&transcript.text==label,"SOS timestamp or latch missing");
    // Trim through a multi-byte local echo while preserving the original alert.
    snapshot.events={{2,true,std::string(legacy_ui::TextPresentation::transcript_limit,'x')+"\xC3\xA9"}};
    presentation.update(snapshot,transcript,draft);
    check(presentation.has_sos()&&transcript.text.starts_with(label)&&
          transcript.text.ends_with("\xC3\xA9")&&transcript.text.size()<=legacy_ui::TextPresentation::transcript_limit&&
          transcript.spans.front().sos,"Ordinary traffic evicted SOS or split UTF-8");
    presentation.block_unsigned(true,transcript);
    presentation.set_shellcode_mode(true,transcript);
    check(presentation.has_sos()&&transcript.text.starts_with(label),"Display settings cleared SOS");
    // Saturating the transcript with alerts keeps the latest evidence latched.
    snapshot.events.clear();
    for(std::uint64_t i=3;i<1600;++i) {
        auto latest=alert;latest.snr_db=static_cast<int>(i);latest.carrier_hz=700+static_cast<double>(i);
        snapshot.events.push_back({i,false,"",{},0,0,latest});
    }
    presentation.update(snapshot,transcript,draft);
    check(presentation.has_sos()&&transcript.text.starts_with(label)&&
          transcript.text.size()<=legacy_ui::TextPresentation::transcript_limit&&
          transcript.text.ends_with("Morse 2299 Hz  SOS +99dB 2026-12-19-12_34_56_007ms\n"),
          "Alert saturation discarded the latest distress evidence");
    presentation.clear_received(transcript);
    check(!presentation.has_sos()&&transcript.text.empty(),"Clear received did not clear SOS");
}

void duplex_records() {
    legacy_ui::TextPresentation presentation;
    ui::FieldState transcript,draft;
    legacy::Snapshot snapshot;
    snapshot.events={{1,true,"Q\xC3",{},10},{2,false,"ab",{},11}};
    presentation.update(snapshot,transcript,draft);
    snapshot.events={{3,true,"\xA9!",{},10},{4,false,"cd",{},11}};
    presentation.update(snapshot,transcript,draft);
    check(transcript.text=="Q\xC3\xA9!abcd"&&transcript.spans.size()==2&&
        transcript.spans.front().transmitted&&transcript.spans.front().end==4&&
        !transcript.spans.back().transmitted&&transcript.spans.back().begin==4,
        "Interleaved loopback lost a split UTF-8 character or mixed TX and RX records");
    presentation.block_unsigned(true,transcript);
    check(transcript.text=="Q\xC3\xA9!","Blocking unsigned input hid outgoing loopback text");
}

void distress_history() {
    legacy_ui::Keys::Fields fields;legacy_ui::Keys keys(fields);
    legacy_ui::Stations stations(fields);legacy_ui::Traffic traffic(keys,stations);
    ui::FieldState transcript,draft,status;
    const legacy::Config cw{legacy::Mode::morse,702},tuned{legacy::Mode::ft8,1500};
    legacy::MonitorSnapshot monitor;monitor.segment=monitor.capture_segment=15;
    monitor.detections={{cw,"SOS",false,16001}};
    traffic.consume(monitor,tuned,true,7);
    const auto original=traffic.annotations(false);
    check(original.size()==1&&original[0].visible&&!original[0].sos_snr_db,
          "Ordinary CW text impersonated a measured distress signal");

    // A historical match arrives after the ordinary label has been displayed.
    // Its attached string is deliberately unrelated and must never be used.
    legacy::Detection alert{cw,"DE W1TEST QTH FN42\nDPL1.x\n",false,16000,
                            legacy::SosMatch{4000,16000,700.1,-18}};
    using namespace std::chrono;
    alert.sos->received_at=sys_days{year{2026}/12/19}+12h+34min+56s+7ms;
    const std::string timestamp="2026-12-19-12_34_56_007ms";
    monitor.detections={alert,{tuned,"SOS +14dB"}};
    traffic.consume(monitor,tuned,true,7);
    traffic.present(transcript,draft,status,true);
    const auto labels=traffic.annotations(false);
    check(labels.size()==3&&labels[1].text=="SOS"&&labels[1].sos_snr_db==-18&&labels[1].key.empty()&&
          labels[1].config.carrier_hz==700.1&&labels[1].visible&&!labels[1].observation&&
          !labels[2].visible&&!labels[2].sos_snr_db&&labels[2].serial==original[0].serial,
          "Historical SOS did not supersede just the matching unsigned label");
    const auto& times=labels[1].arrivals;
    check(times.size()==3&&times.front().segment==legacy_ui::AudioSegment{7}&&times.front().sample_end==4000&&
          times.back().sample_end==16000&&times.back().end==3,
          "Historical SOS lost the physical sample interval");
    check(transcript.text.starts_with("\nMorse 700 Hz  SOS -18dB "+timestamp+"\n")&&transcript.text.ends_with("SOS _14dB\n")&&
          transcript.spans.size()==2&&transcript.spans[0].sos&&transcript.spans[0].key.empty()&&
          !transcript.spans[0].transmitted&&!transcript.spans[1].sos&&traffic.verification().empty()&&
          traffic.receiving_status().empty()&&stations.empty()&&!keys.busy(),
          "Acoustic alert promoted received bytes or entered authentication or map processing");
    traffic.block_unsigned(true,transcript);
    const auto filtered=traffic.annotations(false);
    check(filtered[1].visible&&!filtered[0].visible&&!filtered[2].visible&&
          transcript.text=="\nMorse 700 Hz  SOS -18dB "+timestamp+"\n"&&transcript.spans.size()==1&&
          !traffic.annotations(true)[1].visible,"Filtering concealed the alert or exposed other unsigned traffic");
    traffic.block_unsigned(false,transcript);
    monitor.detections={{cw," DE TEST\n",false,23000}};
    traffic.consume(monitor,tuned,true,7);
    const auto extended=traffic.annotations(false);
    check(extended.front().visible&&extended.front().text=="SOS DE TEST",
          "Matching an SOS suppressed an extended CW message");

    traffic.clear_received(transcript);
    alert.sos->snr_db=14;monitor.detections={alert};
    traffic.consume(monitor,tuned,false);
    traffic.present(transcript,draft,status,false);
    traffic.set_shellcode(true,transcript);traffic.set_shellcode(false,transcript);
    traffic.refresh_trust(transcript);
    const auto borrowed=traffic.annotations(false);
    check(transcript.text=="\nMorse 700 Hz  SOS +14dB "+timestamp+"\n"&&transcript.spans.size()==1&&transcript.spans[0].sos&&
          borrowed.size()==1&&borrowed.front().arrivals.size()==3&&
          borrowed.front().arrivals.back().segment==legacy_ui::AudioSegment{15,true},
          "Borrowed PCM lost the SOS clock, local positive SNR sign or styling");
    traffic.clear_received(transcript);
    monitor.capture_segment=16;traffic.consume(monitor,tuned,true,8);
    const auto delayed=traffic.annotations(false);
    check(delayed.size()==1&&delayed[0].arrivals.size()==3&&
          delayed[0].arrivals.back().segment==legacy_ui::AudioSegment{15,true},
          "A delayed SOS lost its previously known capture clock");
    monitor.segment=17;monitor.capture_segment=18;traffic.consume(monitor,tuned,true,8);
    check(traffic.annotations(false).front().arrivals.empty(),"A past SOS was stamped on the next capture's clock");
    traffic.clear_received(transcript);traffic.present(transcript,draft,status,false);
    check(transcript.text.empty()&&transcript.spans.empty()&&traffic.annotations(false).empty(),
          "Clear received retained a pending SOS");
    monitor.segment=monitor.capture_segment=19;
    traffic.consume(monitor,tuned,true,9,false);
    traffic.present(transcript,draft,status,false);
    const auto muted=traffic.annotations(false);
    check(transcript.text.empty()&&!traffic.presentation.has_sos()&&!traffic.take_sos_replay()&&
          muted.size()==1&&muted.front().visible&&muted.front().sos_snr_db,
          "Off-frequency preference must leave an SOS on the waterfall only");
    traffic.clear_received(transcript);
    traffic.consume(monitor,{legacy::Mode::bpsk31,700},false,{},false);
    traffic.present(transcript,draft,status,false);
    legacy_ui::Waterfall plot;
    const auto now=legacy_ui::Waterfall::Clock::now();
    check(traffic.presentation.has_sos()&&transcript.text.find(timestamp)!=std::string::npos&&
          traffic.annotations(false,&plot).empty()&&!traffic.take_sos_replay(),
          "A tuned call must latch before its rows arrive without consuming its replay");
    const std::vector<float> pcm(18000);
    plot.update(pcm,1,true,false,now,{18,true},pcm.size());
    check(traffic.annotations(false,&plot).empty()&&!traffic.take_sos_replay(),
          "An earlier capture supplied the pending SOS replay");
    plot.update(pcm,2,true,false,now,{19,true},pcm.size());
    plot.overlay(700,traffic.annotations(false,&plot));
    check(plot.replay_sos(traffic.take_sos_replay(),now)&&!traffic.take_sos_replay(),
          "Delayed audio did not release exactly one tuned replay");
    monitor.detections.assign(legacy_ui::Waterfall::annotation_capacity+1,{tuned,"observation",true});
    traffic.consume(monitor,tuned);
    check(std::ranges::any_of(traffic.annotations(false),[](const auto& m){return m.sos_snr_db.has_value();}),
          "Ordinary label traffic evicted a retained distress call");
}

void ui_workflow() {
    Scratch scratch;legacy_ui::Keys::Fields fields;legacy_ui::Keys keys(fields);
    check(field(fields,F::legacy_filter_text).text=="party-*"&&!field(fields,F::legacy_filter).checked&&
          !field(fields,F::legacy_filter_text).enabled,"Legacy key filter defaults changed");
    check(!keys.enabled(C::legacy_generate_keys)&&field(fields,F::legacy_cipher).text.empty(),
          "Empty Legacy identity enabled key generation or claimed a cipher");
    const auto directory=scratch.directory/"operator keys";
    keys.edit(F::legacy_keys_directory,text_path(directory));
    keys.edit(F::legacy_callsign,"k1local/p");
    check(keys.enabled(C::legacy_generate_keys),"A valid portable callsign did not enable generation");
    keys.activate(C::legacy_generate_keys);
    check(keys.busy()&&!keys.enabled(C::legacy_generate_keys)&&!field(fields,F::legacy_callsign).enabled,
          "Key generation did not lock its captured inputs");
    keys.edit(F::legacy_callsign,"K9STALE");settled(keys);
    check(field(fields,F::legacy_key_notice).text.starts_with("Generated "),"GUI key generation failed");
    auto local=keys.ring()->keys();check(local.size()==1&&local.front().has_private,"Generated private identity was not loaded");
    const auto local_id=local.front().id;
    check(field(fields,F::legacy_callsign).text=="K1LOCAL/P"&&keys.signer()==local_id&&
          field(fields,F::legacy_cipher).text==legacy::auth::scheme,
          "Generated identity did not infer its callsign or exact cipher");
    check(local.front().filename.starts_with("K1LOCAL%2FP-")&&
          local.front().filename.ends_with(".SQIsign-I--v3.0_2026.pub"),"Portable filename or strict Legacy suffix changed");
    keys.toggle(F::legacy_signature,true);
    check(field(fields,F::legacy_signature).checked,"Signature checkbox did not retain its enabled state");
    keys.refresh(true,false);
    check(field(fields,F::legacy_signature).enabled&&!keys.enabled(C::legacy_send_key)&&
          field(fields,F::legacy_key_notice).text.find("Clear Signature")!=std::string::npos,
          "Invalidated Signature could not be cleared or lacked explicit guidance");
    keys.toggle(F::legacy_signature,false);keys.toggle(F::legacy_signature,true);
    check(!field(fields,F::legacy_signature).checked&&!field(fields,F::legacy_signature).enabled,
          "A mode without signature transport allowed enabling Signature");
    keys.refresh(true,true);
    keys.toggle(F::legacy_signature,true);
    keys.edit(F::legacy_callsign,"W2WRONG");
    check(!keys.enabled(C::legacy_send_key)&&field(fields,F::legacy_signature).enabled&&
          field(fields,F::legacy_key_notice).text.find("matching amateur callsign")!=std::string::npos,
          "Mismatched callsign enabled signing or prevented clearing Signature");
    bool refused=false;try {(void)keys.signer();}catch(const std::exception&) {refused=true;}
    check(refused,"Signer accepted a callsign that differs from the selected private key");
    keys.select(F::legacy_identity,local_id);
    check(keys.signer()==local_id,"Selecting a private identity did not restore its callsign");
    keys.hover(local_id);
    check(field(fields,F::legacy_hovered_key).text==local.front().filename&&!keys.enabled(C::legacy_quarantine_key),
          "Hovered protected identity could be quarantined or lost its exact filename");
    keys.select(F::legacy_key_list,local.front().filename);
    check(keys.targets()==std::vector<std::string>{local_id},"Public-file row did not select the cryptographic identity");
    keys.toggle(F::legacy_filter,true);keys.edit(F::legacy_filter_text,"party-*");
    check(field(fields,F::legacy_key_list).records.empty()&&keys.targets().size()==1,
          "Filtering discarded checked public keys or failed to hide unmatched files");
    keys.toggle(F::legacy_not_filter,true);
    check(field(fields,F::legacy_key_list).records.size()==1,"Negated filter did not show unmatched files");
    keys.activate(C::legacy_uncheck_all);check(keys.targets().empty(),"Uncheck all did not apply to visible rows");
    keys.toggle(F::legacy_not_filter,false);keys.toggle(F::legacy_filter,false);

    // A separate station's standard self-announcement needs explicit acceptance.
    legacy::auth::Keyring remote(scratch.directory/"remote");
    const auto other=remote.generate("W2REMOTE");
    // The Screensaver preference alone creates nothing. The first reviewed
    // admission can use a previously nonexistent local store.
    for(const bool save:{false,true}) {
        legacy_ui::Keys::Fields fresh_fields;legacy_ui::Keys fresh(fresh_fields);
        const auto folder=scratch.directory/(save?"opted-in":"volatile");
        fresh.set_automatic_file_saving(save);
        fresh.edit(F::legacy_keys_directory,text_path(folder));
        fresh.toggle(F::legacy_receive_keys,true);
        fresh.received(fresh.ring()->receive(remote.sign_public_key(other.id,other.id),true));
        check(!std::filesystem::exists(folder)&&fresh.enabled(C::legacy_approve_key),
              "Viewing a fresh offer wrote a file or required a directory");
        fresh.activate(C::legacy_approve_key);settled(fresh);
        check(fresh.trusted(other.id)&&std::filesystem::exists(folder)==save,
              "First review failed to honor the Screensaver permission");
        if(!save) {
            legacy::auth::Keyring local(folder);
            const auto owner=local.generate("K2STORE");
            observed(fresh,[&]{return fresh.trusted(owner.id);});
            check(fresh.trusted(other.id),"Directory discovery discarded volatile trust");
            fresh.activate(C::legacy_open_keys);settled(fresh);
            check(fresh.trusted(other.id)&&!std::filesystem::exists(folder/other.filename),
                  "Opening the same store dropped or persisted a volatile key");
        } else {
            const auto entry=std::filesystem::directory_iterator(folder);
            check(entry!=std::filesystem::directory_iterator{}&&entry->path().filename().string().starts_with(other.id)&&
                  entry->file_size()==166,"First saved public key was not a fingerprint-bound hex key");
        }
    }
    const auto offer=keys.ring()->receive(remote.sign_public_key(other.id,other.id),true);
    check(offer.offer.has_value(),"Unknown signed public key did not produce an operator offer");
    keys.received(offer);
    check(!keys.enabled(C::legacy_approve_key),"Disabled receive checkbox still queued a key for acceptance");
    keys.toggle(F::legacy_receive_keys,true);keys.received(offer);
    check(keys.enabled(C::legacy_approve_key)&&keys.enabled(C::legacy_reject_key)&&
          field(fields,F::legacy_key_notice).text.find(other.id)!=std::string::npos,
          "Received key review omitted approval actions or fingerprint");
    keys.activate(C::legacy_approve_key);settled(keys);
    check(keys.trusted(other.id)&&keys.ring()->keys().size()==2,"Explicit receive approval failed to create a trusted root");
    const auto collision=remote.generate("K1LOCAL/P");
    const auto protected_offer=keys.ring()->receive(remote.sign_public_key(collision.id,collision.id),true);
    check(protected_offer.offer&&protected_offer.offer->protected_key,"Conflicting key did not carry its private-key protection");
    keys.received(protected_offer);
    check(!keys.enabled(C::legacy_approve_key)&&keys.enabled(C::legacy_reject_key)&&
          field(fields,F::legacy_key_notice).text.find("cannot be replaced")!=std::string::npos,
          "Received collision could replace a private-key identity");
    keys.activate(C::legacy_approve_key);
    check(!keys.busy()&&keys.signer()==local_id,"Disabled conflict approval altered a private-key identity");
    keys.activate(C::legacy_reject_key);
    keys.hover(other.id);check(keys.enabled(C::legacy_quarantine_key),"Public-only hovered key could not be quarantined");
    keys.activate(C::legacy_quarantine_key);
    check(!keys.busy()&&keys.label(C::legacy_quarantine_key).starts_with("Confirm"),
          "Quarantine executed before its preview was confirmed");
    check(keys.label(C::legacy_quarantine_key).size()<=18,"Quarantine confirmation label exceeds its compact button");
    keys.hover_sos();
    check(field(fields,F::legacy_hovered_key).text=="SOS"&&!keys.enabled(C::legacy_quarantine_key)&&
          !keys.label(C::legacy_quarantine_key).starts_with("Confirm"),
          "Hovering SOS retained a quarantine target");
    keys.hover(other.id);
    check(keys.enabled(C::legacy_quarantine_key)&&!keys.label(C::legacy_quarantine_key).starts_with("Confirm"),
          "Returning to a real signer restored stale confirmation");
    keys.activate(C::legacy_quarantine_key);
    keys.hover(local_id);
    check(keys.label(C::legacy_quarantine_key).empty()&&!keys.enabled(C::legacy_quarantine_key),
          "Changing hovered identity retained an unsafe confirmation");
    keys.hover(other.id);keys.activate(C::legacy_quarantine_key);keys.activate(C::legacy_quarantine_key);settled(keys);
    check(!keys.trusted(other.id)&&keys.ring()->keys().size()==1&&
          !std::filesystem::exists(directory/".quarantine")&&!std::filesystem::exists(directory/other.filename),
          "Session-only quarantine wrote a file or retained current trust");

    // Loading the directory again infers a single private key and requests an
    // escaped file URI. It does not issue shell commands or read other modems.
    keys.edit(F::legacy_callsign,"");keys.activate(C::legacy_open_keys);settled(keys);
    check(field(fields,F::legacy_callsign).text=="K1LOCAL/P"&&keys.signer()==local_id,
          "Opening one-private-key directory did not infer the callsign");
    auto services=keys.take_services();
    check(services.size()==1&&services.front().kind==ui::ServiceKind::open_folder&&
          services.front().value.starts_with("file://")&&services.front().value.find("operator%20keys")!=std::string::npos,
          "Open keys directory did not issue an escaped native folder service");
    keys.complete_service({services.front().id,false,{},"Folder service unavailable"});
    check(field(fields,F::legacy_key_notice).text.find("folder could not be opened")!=std::string::npos&&keys.signer()==local_id,
          "Folder service failure discarded successfully loaded keys");

    // Every public file gets a unique row, while aliases share cryptographic
    // selection and protection. A metadata refresh must preserve draft identity.
    const auto alias="party-"+local.front().filename;
    std::filesystem::copy_file(directory/local.front().filename,directory/alias);
    keys.activate(C::legacy_open_keys);settled(keys);
    const auto& rows=field(fields,F::legacy_key_list).records;
    check(rows.size()==2&&rows[0].id!=rows[1].id&&field(fields,F::legacy_identity).options.size()==1,
          "Public aliases duplicated record or signing-choice identities");
    keys.select(F::legacy_key_list,alias);
    check(keys.targets()==std::vector<std::string>{local_id}&&
          std::all_of(rows.begin(),rows.end(),[](const auto& row){return row.cells.front().text.starts_with("[x]");}),
          "Alias selection did not apply to one shared cryptographic identity");
    keys.edit(F::legacy_callsign,"W2NEXT");
    legacy::auth::ReceiveResult metadata;metadata.key_imported=true;keys.received(metadata);settled(keys);
    check(field(fields,F::legacy_callsign).text=="W2NEXT","Incoming key metadata overwrote the edited callsign");
    keys.set_available(false);
    check(!keys.enabled(C::legacy_open_keys)&&!keys.enabled(C::legacy_generate_keys)&&!field(fields,F::legacy_receive_keys).enabled,
          "A host without filesystem access enabled key operations");
    keys.close();check(keys.ready_to_close(),"Idle Legacy key UI did not close");
}
}
int main() {
    try {saving_admitted_keys_after_enable();ui_workflow();corrected_framing();stale_signed_utc_is_not_authenticated();verification_between_directory_scans();protected_key_reception_requires_explicit_enable_and_review();chat_after_endorsement();unterminated_attachment();readable_attachment();preview_timing_association();clear_received();clear_map_during_verification();interrupted_observations();nearby_qpsk_labels();simultaneous_records();duplex_records();olivia_browser_alias();receiving_signature_status();observation_history();distress_history();distress_transcript_retention();live_directory();std::cout<<"Legacy key GUI workflow checks passed\n";}
    catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
