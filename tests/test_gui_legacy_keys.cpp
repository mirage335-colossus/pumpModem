#include "../src/gui/legacy/keys.hpp"
#include "../src/gui/legacy/traffic.hpp"
#include "datapump/legacy/fec.hpp"
#include "datapump/execution.hpp"
#include <algorithm>
#include <chrono>
#include <filesystem>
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

void corrected_framing() {
    Scratch scratch;legacy_ui::Keys::Fields fields;legacy_ui::Keys keys(fields);
    keys.edit(F::legacy_keys_directory,text_path(scratch.directory));
    keys.edit(F::legacy_callsign,"K1FEC");keys.activate(C::legacy_generate_keys);settled(keys);
    const auto signer=keys.signer();
    keys.toggle(F::legacy_receive_keys,true);
    for(const char replacement:{'\r','\n'}) {
        legacy_ui::Traffic traffic(keys);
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
    try {ui_workflow();corrected_framing();std::cout<<"Legacy key GUI workflow checks passed\n";}
    catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
