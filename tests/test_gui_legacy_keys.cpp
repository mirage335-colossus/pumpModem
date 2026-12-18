#include "../src/gui/legacy/keys.hpp"
#include "../src/gui/legacy/traffic.hpp"
#include "datapump/legacy/fec.hpp"
#include "datapump/execution.hpp"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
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

void readable_attachment() {
    Scratch scratch;legacy_ui::Keys::Fields fields;legacy_ui::Keys keys(fields);
    keys.edit(F::legacy_keys_directory,text_path(scratch.directory));
    keys.edit(F::legacy_callsign,"W1MAP");keys.activate(C::legacy_generate_keys);settled(keys);
    const auto signer=keys.signer();
    constexpr std::string_view message="DE W1MAP QTH FN42";
    for(bool changed:{false,true}) {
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
        traffic.consume(audio,{});
        const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(10);
        while((transcript.spans.empty()||transcript.spans.back().key.empty())&&std::chrono::steady_clock::now()<end) {
            execution::pump();traffic.present(transcript,draft,status,false);
            execution::sleep_for(std::chrono::milliseconds(1));
        }
        check(!transcript.spans.empty()&&transcript.spans.back().key==signer&&
            transcript.text.substr(transcript.spans.back().begin)==std::string(message)+"\n",
            "Authentication did not come from the recovered canonical message");
        if(changed)check(transcript.spans.size()==2&&transcript.spans.front().key.empty()&&transcript.text.starts_with(preview),
            "A modified unsigned preview disappeared or acquired the signer's identity");
        else check(transcript.text==std::string(message)+"\n","Exact plaintext preview was duplicated");
        const auto labels=traffic.annotations(false);
        check(labels.size()==(changed?2:1)&&labels.front().key==signer&&labels.front().text==message&&
              (!changed||(labels.back().key.empty()&&labels.back().text.find("JO21")!=std::string::npos)),
              "Waterfall merged a differing preview or kept a duplicate after verification");
        traffic.block_unsigned(true,transcript);stations.publish();
        check(transcript.text==std::string(message)+"\n"&&field(fields,F::legacy_map_list).records.size()==1&&
            field(fields,F::legacy_map_detail).text.find("FN42")!=std::string::npos,
            "Invalid location survived authenticated-only filtering");
    }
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
    keys.hover(local_id);
    check(keys.label(C::legacy_quarantine_key).empty()&&!keys.enabled(C::legacy_quarantine_key),
          "Changing hovered identity retained an unsafe confirmation");
    keys.hover(other.id);keys.activate(C::legacy_quarantine_key);keys.activate(C::legacy_quarantine_key);settled(keys);
    check(!keys.trusted(other.id)&&keys.ring()->keys().size()==1&&
          std::filesystem::exists(directory/".quarantine"/other.filename),
          "Confirmed quarantine did not move the public key and revoke current trust");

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
    try {ui_workflow();corrected_framing();readable_attachment();live_directory();std::cout<<"Legacy key GUI workflow checks passed\n";}
    catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
