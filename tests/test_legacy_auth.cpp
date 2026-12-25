#include "datapump/legacy/auth.hpp"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <utility>
using namespace datapump::legacy;
namespace {
namespace fs=std::filesystem;
void check(bool value,const char* text) {if(!value)throw std::runtime_error(text);}
template<class Action>void rejects(Action action,const char* text) {bool rejected=false;try {action();}catch(const std::exception&) {rejected=true;}check(rejected,text);}
struct Temporary {
    fs::path path=fs::temp_directory_path()/("pump-legacy-auth-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Temporary(){fs::create_directory(path);}
    ~Temporary(){std::error_code ec;fs::remove_all(path,ec);}
};
auth::KeyOffer self_offer(auth::Keyring& sender,const auth::KeyInfo& key,auth::Keyring& target) {
    auto result=target.receive(sender.sign_public_key(key.id,key.id),true);
    check(result.protocol&&!result.authenticated&&result.offer.has_value(),"Unknown self announcement bypassed operator approval");
    return *result.offer;
}
bool has(const auth::Keyring& ring,std::string_view id) {const auto keys=ring.keys();return std::any_of(keys.begin(),keys.end(),[&](const auto& key){return key.id==id;});}
void no_auth_state_files(const fs::path& directory) {
    check(!fs::exists(directory/".legacy-trust-v1")&&!fs::exists(directory/".legacy-lock-v1"),
        "Legacy authentication created persistent trust, replay, or lock state");
}
std::string wire_field(std::string_view wire,unsigned wanted) {
    std::size_t start=0;
    for(unsigned field=0;;++field) {
        const auto end=wire.find('.',start);
        if(field==wanted)return std::string(wire.substr(start,end==std::string_view::npos?end:end-start));
        if(end==std::string_view::npos)throw std::runtime_error("Missing signed-wire field");
        start=end+1;
    }
}
auth::KeyInfo info(const auth::Keyring& ring,std::string_view id) {for(const auto& key:ring.keys())if(key.id==id)return key;throw std::runtime_error("Missing test key");}
void add_public(const auth::Keyring& source,const auth::KeyInfo& key,auth::Keyring& target,std::string alias={}) {
    fs::copy_file(source.directory()/key.filename,target.directory()/(alias.empty()?key.filename:alias));target.reload();
}
void public_validation() {
    auto seed=sqi::generate();const auto key=sqi::derive(seed);sqi::erase(seed);
    check(sqi::valid_public(key),"Generated SQIsign public key failed structural validation");
    auto hint=key;hint.back()^=1;
    check(!sqi::valid_public(hint),"Noncanonical SQIsign selector was accepted");
    sqi::Public zero{};check(!sqi::valid_public(zero),"Known public starting curve was accepted as a signing key");
    auto singular=zero;singular[0]=2;check(!sqi::valid_public(singular),"Singular SQIsign public curve was accepted");
    auto noncanonical=zero;noncanonical.fill(255);check(!sqi::valid_public(noncanonical),"Noncanonical SQIsign field encoding was accepted");
}
void filenames_and_containers() {
    check(auth::normalize_callsign("ea8/k1abc/p")=="EA8/K1ABC/P","Portable callsign normalization failed");
    check(auth::public_filename("ea8/k1abc/p","2026-12-18")=="EA8%2FK1ABC%2FP-2026-12-18.SQIsign-I--v3.0_2026.pub","Portable callsign filename is not reversible");
    for(const auto bad:{"","ABC","123","A1/","/A1","A1//B","A1../B","A1 B","A1\\B"})rejects([&]{auth::normalize_callsign(bad);},"Invalid callsign accepted");
    rejects([]{auth::public_filename("K1ABC","2026-02-30");},"Impossible filename date accepted");
    check(auth::matches_filter("party-K1ABC-2026.pub","party-*")&&!auth::matches_filter("K1ABC-2026.pub","party-*")&&auth::matches_filter("K1ABC","K?ABC"),"Legacy glob matching failed");
    auth::Keyring dormant;check(dormant.keys().empty()&&dormant.directory().empty(),"Default keyring accessed disk");
    Temporary tmp;auth::Keyring ring(tmp.path);const auto key=ring.generate("ea8/k1abc/p","2026-12-18");
    check(key.has_private&&key.trusted&&ring.inferred_callsign()=="EA8/K1ABC/P","Private key callsign inference failed");
    const auto private_path=tmp.path/"EA8%2FK1ABC%2FP-2026-12-18.SQIsign-I--v3.0_2026.key";
    check(fs::is_regular_file(private_path),"Legacy private key filename is wrong");
#ifndef _WIN32
    const auto permissions=fs::status(private_path).permissions();
    check((permissions&(fs::perms::group_all|fs::perms::others_all))==fs::perms::none,"Legacy private key is readable by other users");
#endif
    no_auth_state_files(tmp.path);
    rejects([&]{ring.generate("EA8/K1ABC/P","2026-12-18");},"Generation replaced an existing key pair");
    rejects([&]{ring.quarantine(key.id);},"Private-key identity was quarantined");
    const auto public_alias="party-"+key.filename;fs::copy_file(tmp.path/key.filename,tmp.path/public_alias);ring.reload();
    check(ring.keys().size()==2&&ring.keys()[0].has_private&&ring.keys()[1].has_private,"Private protection did not follow a public alias");
    check(ring.quarantine_matching("*").empty(),"Bulk quarantine displaced private-key aliases");
    rejects([&]{ring.quarantine_selected({key.id});},"A confirmed bulk selection displaced a private key");
    std::ofstream(tmp.path/"other-modem.key")<<"DPAMKEY2";ring.reload();check(ring.keys().size()==2,"Other modem key leaked into Legacy keyring");
    const auto invalid=tmp.path/"N0BAD-2026-12-18.SQIsign-I--v3.0_2026.pub";
    std::ofstream(invalid)<<"DPAMKEY2\n";
    rejects([&]{ring.reload();},"Other modem contents accepted with Legacy suffix");fs::remove(invalid);
    const auto invalid_curve=tmp.path/("invalid-"+key.filename);
    std::ifstream original_public(tmp.path/key.filename);std::string public_contents,line;
    for(unsigned n=0;std::getline(original_public,line);++n)public_contents+=(n==6?std::string(166,'f'):line)+"\n";
    std::ofstream(invalid_curve)<<public_contents;
    rejects([&]{ring.reload();},"Invalid SQIsign public curve was admitted as a local root");fs::remove(invalid_curve);
#ifndef _WIN32
    const auto link=tmp.path/"N0LINK-2026-12-18.SQIsign-I--v3.0_2026.pub";fs::create_symlink(tmp.path/key.filename,link);
    rejects([&]{ring.reload();},"Key symlink was accepted");fs::remove(link);
#endif
    ring.reload();
}
void messages_and_private_collisions() {
    Temporary tmp;auth::Keyring sender(tmp.path/"sender"),receiver(tmp.path/"receiver");
    using namespace std::chrono;
    const auto alice=sender.generate("K1AAA","2026-12-18");
    const auto initially_unknown=sender.sign_text(alice.id,"readable unknown signer");
    auth::Keyring unopened;const auto no_directory=unopened.receive(initially_unknown,false);
    check(!no_directory.authenticated&&no_directory.text=="readable unknown signer"&&no_directory.key_id.empty()&&no_directory.key_filename.empty(),"Unavailable keys directory hid well-formed unauthenticated text");
    const auto unknown=receiver.receive(initially_unknown,false);
    check(!unknown.authenticated&&unknown.text=="readable unknown signer"&&unknown.key_id.empty()&&!unknown.offer&&!unknown.key_imported,"Unknown signer acquired a trusted identity or hid readable text");
    const auto announce=sender.sign_public_key(alice.id,alice.id);
    auto disabled=receiver.receive(announce,false);check(!disabled.offer&&receiver.keys().empty(),"Disabled receive imported a public key");
    // A rejected envelope should never reach the key decoder. The broken
    // public field would otherwise report a distinct encoding error.
    auto bad_key=announce;
    const auto key_at=bad_key.rfind('.',bad_key.rfind('.')-1)+1;
    bad_key[key_at]=';';
    const auto ignored=receiver.receive(bad_key,false);
    check(ignored.protocol&&!ignored.offer&&!ignored.key_imported&&ignored.text.empty()&&
          ignored.notice==disabled.notice&&ignored.notice.find("disabled")!=std::string::npos,
          "Disabled key reception parsed the wrapped public key");
    const auto late=receiver.receive(bad_key,true,auth::completion_utc(announce)+seconds(31));
    check(late.notice.find("30-second")!=std::string::npos&&!late.offer&&late.text.empty(),
          "An expired announcement decoded the public key before checking UTC");
    auto truncated_key=bad_key;truncated_key.pop_back();
    const auto incomplete=receiver.receive(truncated_key,true);
    check(incomplete.notice.find("wrong size")!=std::string::npos&&!incomplete.offer&&
          incomplete.text.empty(),"A truncated signature reached the key decoder");
    check(receiver.receive(bad_key,true).notice.find("hexadecimal")!=std::string::npos,
          "Malformed public key was not rejected when enabled");
    check(receiver.receive(announce,true).offer.has_value(),"Disabled key reception consumed a later opted-in announcement");
    const auto offer=self_offer(sender,alice,receiver);
    auto changed_offer=offer;changed_offer.filename=auth::public_filename("K2OTHER","2026-12-18");
    rejects([&]{receiver.approve(changed_offer);},"Edited review fields were accepted as the original key offer");
    rejects([&]{unopened.approve(offer);},"A different keyring accepted an offer without receiving it");
    const auto imported=receiver.approve(offer);
    check(imported.trusted&&!imported.has_private,"Approved key did not become an independent session trust root");
    no_auth_state_files(receiver.directory());
    check(receiver.receive(initially_unknown,false).authenticated,"Unverified traffic suppressed later valid reception after key acceptance");
    const auto completion=auth::utc_now();
    const auto message=sender.sign_text(alice.id,"CQ TEST\nexact bytes",completion);
    check(auth::completion_utc(message)==completion,"Signed wire did not carry the expected UTC completion time");
    auto result=receiver.receive(message,false);
    check(result.authenticated&&result.text=="CQ TEST\nexact bytes"&&result.key_filename==alice.filename,"Trusted signed text failed verification");
    const auto repeat=receiver.receive(message,false,completion+seconds(30));
    check(repeat.authenticated&&repeat.text==result.text&&repeat.key_id==alice.id,
          "An identical telegram received again within 30 seconds did not authenticate");
    const auto expired=receiver.receive(message,false,completion+seconds(31));
    check(!expired.authenticated&&expired.key_id.empty()&&expired.text==result.text,
          "A previously authenticated telegram was still trusted after 30 seconds");
    auto altered_replay=message;altered_replay.back()=altered_replay.back()=='0'?'1':'0';
    const auto replay_failure=receiver.receive(altered_replay,false);
    check(!replay_failure.authenticated&&replay_failure.key_id.empty()&&replay_failure.text==result.text,
          "A repeated telegram did not undergo independent signature verification");
    auth::Keyring restarted(receiver.directory());
    const auto after_restart=restarted.receive(message,false);
    check(!after_restart.authenticated&&after_restart.text=="CQ TEST\nexact bytes",
        "A session-only trust decision survived a process restart");
    check(auth::fresh(completion,completion+seconds(30))&&auth::fresh(completion,completion-seconds(30))&&
          !auth::fresh(completion,completion+seconds(31))&&!auth::fresh(completion,completion-seconds(31)),
          "Legacy signed UTC freshness did not enforce the inclusive 30-second boundary");
    auto changed_time=message;
    std::size_t nonce_at=0;for(unsigned field=0;field<3;++field)nonce_at=changed_time.find('.',nonce_at)+1;
    // Keep the modified time inside the window, so only the signature
    // can distinguish this edit from another valid UTC second.
    auto& last_second_digit=changed_time.at(nonce_at+15);
    last_second_digit=last_second_digit=='0'?'1':'0';
    const auto time_tamper=receiver.receive(changed_time,false,completion);
    check(auth::fresh(auth::completion_utc(changed_time),completion)&&
          !time_tamper.authenticated&&time_tamper.key_id.empty()&&time_tamper.text==result.text,
          "The signed UTC field could be altered without invalidating authentication");
    const auto edge=sender.sign_text(alice.id,"edge",completion);
    check(receiver.receive(edge,false,completion+seconds(30)).authenticated,
          "A frame within the inclusive 30-second UTC window was rejected");
    const auto stale=sender.sign_text(alice.id,"stale",completion-seconds(31));
    const auto stale_result=receiver.receive(stale,false,completion);
    check(!stale_result.authenticated&&stale_result.key_id.empty(),"A signed frame older than 30 seconds was authenticated");
    const auto future=sender.sign_text(alice.id,"future",completion+seconds(31));
    const auto future_result=receiver.receive(future,false,completion);
    check(!future_result.authenticated&&future_result.key_id.empty(),"A signed frame over 30 seconds in the future was authenticated");
    const auto fresh=sender.sign_text(alice.id,"fresh");auto altered=fresh;altered.back()=altered.back()=='0'?'1':'0';result=receiver.receive(altered,false);
    check(!result.authenticated&&result.text=="fresh"&&result.key_id.empty()&&result.key_filename.empty()&&!result.offer&&!result.key_imported,"Failed signature acquired identity or hid unauthenticated text");
    check(receiver.receive(fresh,false).authenticated,"A failed signature blocked a later valid transmission");
    auto malformed=fresh;const auto text_at=malformed.find('.',malformed.find('.',malformed.find('.',5)+1)+1)+1;malformed[text_at]='g';
    const auto malformed_result=receiver.receive(malformed,false);
    check(malformed_result.text.empty()&&malformed_result.key_id.empty()&&malformed_result.notice.find("hexadecimal")!=std::string::npos,"Invalid hexadecimal text was exposed before full parse");
    auto truncated=fresh;truncated.pop_back();const auto truncated_result=receiver.receive(truncated,false);
    check(truncated_result.text.empty()&&truncated_result.key_id.empty(),"Truncated signature exposed text before full parse");
    auto invalid_target=announce;const auto signature_at=invalid_target.rfind('.');const auto public_at=invalid_target.rfind('.',signature_at-1);
    invalid_target.replace(public_at+1,signature_at-public_at-1,166,'f');const auto invalid_offer=receiver.receive(invalid_target,true);
    check(!invalid_offer.offer&&!invalid_offer.key_imported&&invalid_offer.text.empty()&&invalid_offer.notice.find("invalid encoding")!=std::string::npos,"Invalid received SQIsign public curve reached import processing");
    const auto huge=receiver.receive("DPL1."+std::string(auth::wire_limit,'a'),false);
    check(huge.protocol&&!huge.authenticated,"Oversized signed record was accepted");
    check(receiver.receive("ordinary text",false).text=="ordinary text","Unsigned text was lost");
    no_auth_state_files(receiver.directory());
    auth::Keyring impostor(tmp.path/"impostor");const auto false_alice=impostor.generate("K1AAA","2026-12-18");
    auto collision=receiver.receive(impostor.sign_public_key(false_alice.id,false_alice.id),true);
    check(collision.offer&&collision.offer->collision&&!collision.offer->protected_key,"Public-key collision did not request permission");
    rejects([&]{receiver.approve(*collision.offer);},"Public-key collision overwrote without permission");
    receiver.approve(*collision.offer,true);check(has(receiver,false_alice.id)&&!has(receiver,alice.id),"Approved public replacement failed");
    auth::Keyring changed_file(tmp.path/"changed-file");changed_file.approve(self_offer(sender,alice,changed_file));
    const auto untrusted_offer=changed_file.receive(impostor.sign_public_key(false_alice.id,false_alice.id),true);
    check(untrusted_offer.offer&&untrusted_offer.offer->collision,
          "A received key sharing a trusted key filename did not request review");
    changed_file.approve(*untrusted_offer.offer,true,false);
    check(!has(changed_file,alice.id)&&!info(changed_file,false_alice.id).trusted,
          "Replacing a public key transferred trust to different public bytes");
    const auto unaccepted=changed_file.receive(impostor.sign_text(false_alice.id,"valid unaccepted"),false);
    check(!unaccepted.authenticated&&unaccepted.text=="valid unaccepted"&&unaccepted.key_id==false_alice.id&&unaccepted.notice.find("Valid signature")!=std::string::npos,"Valid but unaccepted signature behavior changed");
    auto protected_offer=sender.receive(impostor.sign_public_key(false_alice.id,false_alice.id),true);
    check(protected_offer.offer&&protected_offer.offer->protected_key,"Private-key filename collision was unprotected");
    rejects([&]{sender.approve(*protected_offer.offer,true);},"Permission overrode private-key protection");
    check(sender.sign_text(alice.id,"still intact").starts_with("DPL1.T."),"Collision damaged original private key");
    add_public(sender,alice,sender,"party-"+alice.filename);
    add_public(impostor,false_alice,impostor,"party-"+false_alice.filename);
    auto alias_collision=sender.receive(impostor.sign_public_key(false_alice.id,"party-"+false_alice.filename),true);
    check(alias_collision.offer&&alias_collision.offer->protected_key,"Alias lost private identity protection");
    rejects([&]{sender.approve(*alias_collision.offer,true);},"Private identity alias was overwritten");
}
void web_of_trust() {
    Temporary tmp;
    auth::Keyring a(tmp.path/"a"),b(tmp.path/"b"),c(tmp.path/"c"),d(tmp.path/"d"),observer(tmp.path/"observer");
    const auto ka=a.generate("K1AAA","2026-12-18"),kb=b.generate("K1BBB","2026-12-18"),kc=c.generate("K1CCC","2026-12-18"),kd=d.generate("K1DDD","2026-12-18");
    observer.approve(self_offer(a,ka,observer));observer.approve(self_offer(d,kd,observer));
    add_public(b,kb,a);add_public(c,kc,b);add_public(b,kb,c);add_public(c,kc,d);
    add_public(b,kb,a,"party-"+kb.filename);
    const auto labelled=observer.receive(a.sign_public_key(ka.id,"party-"+kb.filename),true);
    check(labelled.offer&&!labelled.key_imported&&!has(observer,kb.id),
        "Remote endorsement silently assigned a local party prefix");
    const auto ab=a.sign_public_key(ka.id,kb.id),bc=b.sign_public_key(kb.id,kc.id),cb=c.sign_public_key(kc.id,kb.id),dc=d.sign_public_key(kd.id,kc.id);
    check(observer.receive(ab,true).key_imported&&info(observer,kb.id).trusted,"Trusted endorsement did not admit B");
    observer.receive(a.sign_public_key(ka.id,kb.id),true);
    check(info(observer,kb.id).trusted,"A repeated randomized endorsement changed the in-memory trust graph");
    check(observer.receive(bc,true).key_imported&&info(observer,kc.id).trusted,"Transitive endorsement did not admit C");
    observer.receive(cb,true);observer.receive(dc,true);
    observer.reload();
    check(info(observer,kb.id).trusted&&info(observer,kc.id).trusted,
          "Read-only reload discarded in-memory Web of Trust edges");
    no_auth_state_files(observer.directory());
    auth::Keyring restarted(observer.directory());
    check(!has(restarted,kb.id)&&!has(restarted,kc.id),
          "Received signed keys or trust endorsements were persisted without opt-in");
    rejects([&]{observer.quarantine_selected({kb.id,std::string(64,'0')});},
        "A stale confirmation moved a subset of the selected identities");
    check(has(observer,kb.id),"A stale bulk confirmation moved an existing key");
    const auto moved=observer.quarantine(ka.id);
    // B remains reachable through the independently trusted D -> C -> B path.
    check(moved.size()==1&&!has(observer,ka.id)&&has(observer,kb.id)&&has(observer,kc.id),"Quarantine removed a key with an independent accepted path");
    const auto moved_d=observer.quarantine(kd.id);
    check(moved_d.size()==3&&observer.keys().empty(),"Unrooted endorsement cycle preserved trust");
    check(!fs::exists(observer.directory()/".quarantine"),"Session-only quarantine wrote received keys to disk");
    const auto quarantined=observer.receive(a.sign_public_key(ka.id,ka.id),true);
    check(!quarantined.offer&&!quarantined.key_imported,"Quarantined key was silently reoffered");
    no_auth_state_files(observer.directory());
}
void save_existing_keys() {
    using namespace std::chrono;
    Temporary tmp;
    const auto folder=tmp.path/"new store";
    auth::Keyring sender(tmp.path/"sender"),memory;
    const auto alice=sender.generate("K1ONE"),bob=sender.generate("K2TWO");
    const auto pending=sender.generate("K3WAIT"),removed=sender.generate("K4GONE");
    const auto when=auth::utc_now()-hours(1);
    const auto first=sender.sign_public_key(alice.id,alice.id,when);
    const auto second=sender.sign_public_key(alice.id,bob.id,when);
    const auto path=[&](const auto& key) {return folder/(key.id+".SQIsign-I--v3.0_2026.pub");};
    const auto saved=[&](const auto& key) {
        std::ifstream in(path(key),std::ios::binary);
        return std::string(std::istreambuf_iterator<char>{in},{});
    };
    const auto waiting=self_offer(sender,pending,memory);
    memory.set_automatic_file_saving(true,folder);
    check(!fs::exists(folder),"A pending offer caused automatic folder creation");
    memory.set_automatic_file_saving(false,folder);
    const auto review=memory.receive(first,true,when);
    check(review.offer&&memory.approve(*review.offer).trusted,"On-time root was not admitted");
    check(memory.receive(second,true,when).key_imported,"On-time endorsement was not admitted");
    memory.approve(self_offer(sender,removed,memory));
    memory.quarantine(removed.id);
    check(!fs::exists(folder),"Disabled saving created the target folder");
    memory.set_automatic_file_saving(true,folder);
    check(saved(alice)==wire_field(first,5)&&saved(bob)==wire_field(second,5)&&
          !fs::exists(path(removed))&&!fs::exists(path(pending))&&
          std::distance(fs::directory_iterator(folder),fs::directory_iterator{})==2,
          "Enabling saving did not publish exactly the admitted keys already in memory");
    const auto stamp=fs::last_write_time(path(alice));
    memory.set_automatic_file_saving(false,folder);
    memory.set_automatic_file_saving(true,folder);
    memory.reload();
    check(info(memory,alice.id).trusted&&info(memory,bob.id).trusted&&
          fs::last_write_time(path(alice))==stamp,"Saving again changed session trust or rewrote a key");
    auth::Keyring restarted(folder);
    check(!info(restarted,alice.id).trusted&&!info(restarted,bob.id).trusted,
          "Backfilled keys carried session trust to another receiver");
    // A second operator already has these bytes in RAM when a partial
    // file arrives from an external writer. Other keys must still save.
    auth::Keyring concurrent;
    const auto repeated=concurrent.receive(first,true,when);
    check(repeated.offer&&concurrent.approve(*repeated.offer).trusted,"Concurrent root was not admitted");
    check(concurrent.receive(second,true,when).key_imported,"Concurrent endorsement was not admitted");
    const auto other=tmp.path/"partially populated";
    fs::create_directory(other);
    const auto conflict=other/path(alice).filename(),ok=other/path(bob).filename();
    std::ofstream(conflict,std::ios::binary)<<"partial";
    rejects([&]{concurrent.set_automatic_file_saving(true,other);},"Partial file was ignored");
    check(fs::file_size(conflict)==7&&fs::file_size(ok)==166&&info(concurrent,alice.id).trusted,
          "One conflict blocked another key or changed the original");
    fs::remove(conflict);
    check(concurrent.set_automatic_file_saving(true,other)==1&&fs::file_size(conflict)==166,
          "Retry did not save just the remaining key");
    check(memory.approve(waiting).trusted&&fs::exists(path(pending)),
          "Saving earlier keys invalidated a pending review or stopped later saves");
}
void shared_directory() {
    Temporary tmp;auth::Keyring sender(tmp.path/"sender"),second_sender(tmp.path/"second"),third_sender(tmp.path/"third");
    const auto root=sender.generate("K1SHARED","2026-12-18");
    const auto child=second_sender.generate("W2CHILD","2026-12-18");
    const auto other=third_sender.generate("N3OTHER","2026-12-18");
    add_public(second_sender,child,sender);add_public(third_sender,other,sender);
    const auto shared=tmp.path/"shared";fs::create_directory(shared);
    fs::copy_file(sender.directory()/root.filename,shared/root.filename);
    auth::Keyring first(shared),second(shared);
    check(info(first,root.id).trusted&&info(second,root.id).trusted,"Manually installed key did not load as a local root");
    first.set_automatic_file_saving(true);second.set_automatic_file_saving(true);
    const auto one=sender.sign_public_key(root.id,child.id),two=sender.sign_public_key(root.id,other.id);
    const auto child_path=shared/(child.id+".SQIsign-I--v3.0_2026.pub");
    auto malformed_key=one;
    malformed_key.at(one.find(wire_field(one,5))+1)=';';
    const auto rejected=first.receive(malformed_key,true);
    check(!rejected.authenticated&&!rejected.key_imported&&!rejected.offer&&!fs::exists(child_path)&&
          rejected.notice.find("hexadecimal")!=std::string::npos,
          "Non-hexadecimal key bytes were not rejected by the parser");
    const auto origin=auth::utc_now();
    for(const auto delta:{-31,31}) {
        const auto expired=first.receive(sender.sign_public_key(root.id,child.id,origin+std::chrono::seconds(delta)),true,origin);
        check(!expired.key_imported&&!expired.offer&&!expired.authenticated&&!fs::exists(child_path),
              "An out-of-window endorsement reached the public key store");
    }
    auth::ReceiveResult first_result,second_result;
    std::thread first_writer([&]{first_result=first.receive(one,true);});
    std::thread second_writer([&]{second_result=second.receive(two,true);});
    first_writer.join();second_writer.join();
    check(first_result.authenticated&&first_result.key_imported&&second_result.authenticated&&second_result.key_imported,
        "Concurrent trusted public-key saves failed");
    const auto written=fs::last_write_time(child_path);
    const auto another=first.receive(one,true);
    check(another.authenticated&&another.key_imported&&first.keys().size()==3&&
          fs::last_write_time(child_path)==written&&std::distance(fs::directory_iterator(shared),fs::directory_iterator{})==3,
          "Repeating a fresh endorsement failed or created extra key or file state");
    for(const auto& [key,offer]:{std::pair{child,one},std::pair{other,two}}) {
        const auto path=shared/(key.id+".SQIsign-I--v3.0_2026.pub");
        check(fs::is_regular_file(path),"Automatic public-key save did not use the fingerprint-derived filename");
        std::ifstream input(path,std::ios::binary);std::string data((std::istreambuf_iterator<char>(input)),{});
        check(data.size()==166&&std::all_of(data.begin(),data.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');}),
            "Automatic public-key save included metadata, signature or non-hex wire content");
        check(data==wire_field(offer,5),"Automatic public-key save did not contain only the offered public key bytes");
    }
    no_auth_state_files(shared);
    auth::Keyring restarted(shared);
    check(has(restarted,child.id)&&has(restarted,other.id)&&!info(restarted,child.id).trusted&&
          !info(restarted,other.id).trusted,"Automatically saved keys or their trust paths were not safely separated on restart");
    const auto mismatched=tmp.path/"mismatched fingerprint";fs::create_directory(mismatched);
    auto wrong_id=child.id;wrong_id.front()=wrong_id.front()=='0'?'1':'0';
    std::ifstream child_file(shared/(child.id+".SQIsign-I--v3.0_2026.pub"),std::ios::binary);
    const std::string child_bytes((std::istreambuf_iterator<char>(child_file)),{});
    std::ofstream(mismatched/(wrong_id+".SQIsign-I--v3.0_2026.pub"),std::ios::binary)<<child_bytes;
    rejects([&]{auth::Keyring rejected(mismatched);},
        "A raw public-key file was accepted under a filename for a different fingerprint");
    const auto invalid=tmp.path/"invalid raw field";fs::create_directory(invalid);
    for(auto data:{child_bytes+"0",child_bytes.substr(1),";"+child_bytes.substr(1)}) {
        std::ofstream(invalid/child_path.filename(),std::ios::binary)<<data;
        rejects([&]{auth::Keyring rejected(invalid);},
            "Received key reload accepted a noncanonical public field");
    }
    const auto repeated=sender.sign_text(root.id,"repeat");
    check(first.receive(repeated,false).authenticated&&first.receive(repeated,false).authenticated&&
          second.receive(repeated,false).authenticated,"Repeated fresh telegrams must authenticate on either receiver");
    no_auth_state_files(shared);
    auto hostile_name=sender.sign_public_key(root.id,child.id);
    std::size_t name_at=0;
    for(unsigned field=0;field<4;++field)name_at=hostile_name.find('.',name_at)+1;
    const auto name_end=hostile_name.find('.',name_at);
    hostile_name.replace(name_at,name_end-name_at,"3b"); // ';' as received filename content
    const auto before_bad=first.keys().size();
    const auto bad_name=first.receive(hostile_name,true);
    const bool saved_bad_name=std::any_of(fs::directory_iterator(shared),fs::directory_iterator{},
        [](const auto& entry){return entry.path().filename().string().find(';')!=std::string::npos;});
    check(!bad_name.key_imported&&first.keys().size()==before_bad&&!saved_bad_name,
          "Malformed received key text reached automatic persistence");
    first.set_automatic_file_saving(false);
    const auto volatile_key=second_sender.generate("W2RAM","2026-12-18");
    add_public(second_sender,volatile_key,sender);
    const auto ann=sender.sign_public_key(root.id,volatile_key.id);
    check(first.receive(ann,true).key_imported&&info(first,volatile_key.id).trusted&&
          !fs::exists(shared/(volatile_key.id+".SQIsign-I--v3.0_2026.pub")),
          "Turning off file saving failed to keep a new endorsement in memory only");
    check(std::distance(fs::directory_iterator(shared),fs::directory_iterator{})==3,
          "Automatic saving left unexpected files or staging data");
    const auto target=shared/(volatile_key.id+".SQIsign-I--v3.0_2026.pub");
    std::ofstream(target,std::ios::binary)<<"conflict";
    rejects([&]{first.set_automatic_file_saving(true);},"A conflicting public-key file was ignored");
    check(info(first,volatile_key.id).trusted&&fs::file_size(target)==8,
          "A failed save replaced the conflicting file or discarded the in-memory key");
    fs::remove(target);
    first.set_automatic_file_saving(false);
    first.set_automatic_file_saving(true);
    check(fs::file_size(target)==166&&info(first,volatile_key.id).trusted,
          "Retry after a conflict failed to save a session-only endorsement");
    const auto pending=tmp.path/"pending directory";
    check(!auth::Keyring::discover(pending)&&!fs::exists(pending),"Automatic key discovery created a directory");
    fs::create_directory(pending);
    check(!auth::Keyring::discover(pending)&&fs::is_empty(pending),"Empty directory acquired state during discovery");
}
}
int main() {
    try {public_validation();filenames_and_containers();messages_and_private_collisions();web_of_trust();save_existing_keys();shared_directory();std::cout<<"Legacy authentication and trust checks passed\n";}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
