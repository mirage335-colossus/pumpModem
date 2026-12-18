#include "datapump/legacy/auth.hpp"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#endif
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
std::size_t endorsement_count(const auth::Keyring& ring) {
    std::ifstream input(ring.directory()/".legacy-trust-v1");std::string line;std::size_t count=0;
    while(std::getline(input,line))if(line.starts_with("E "))++count;
    return count;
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
    const auto alice=sender.generate("K1AAA","2026-12-18");
    const auto initially_unknown=sender.sign_text(alice.id,"readable unknown signer");
    auth::Keyring unopened;const auto no_directory=unopened.receive(initially_unknown,false);
    check(!no_directory.authenticated&&no_directory.text=="readable unknown signer"&&no_directory.key_id.empty()&&no_directory.key_filename.empty(),"Unavailable keys directory hid well-formed unauthenticated text");
    const auto unknown=receiver.receive(initially_unknown,false);
    check(!unknown.authenticated&&unknown.text=="readable unknown signer"&&unknown.key_id.empty()&&!unknown.offer&&!unknown.key_imported,"Unknown signer acquired a trusted identity or hid readable text");
    const auto announce=sender.sign_public_key(alice.id,alice.id);
    auto disabled=receiver.receive(announce,false);check(!disabled.offer&&receiver.keys().empty(),"Disabled receive imported a public key");
    check(receiver.receive(announce,true).offer.has_value(),"Disabled key reception consumed a later opted-in announcement");
    const auto offer=self_offer(sender,alice,receiver);const auto imported=receiver.approve(offer);
    check(imported.trusted&&!imported.has_private,"Approved key did not become an independent trust root");
    check(receiver.receive(initially_unknown,false).authenticated,"Unverified traffic suppressed later valid reception after key acceptance");
    const auto message=sender.sign_text(alice.id,"CQ TEST\nexact bytes");
    auto result=receiver.receive(message,false);
    check(result.authenticated&&result.text=="CQ TEST\nexact bytes"&&result.key_filename==alice.filename,"Trusted signed text failed verification");
    check(receiver.receive(message,false).duplicate,"Repeated canonical signed content was accepted twice");
    auto altered_replay=message;altered_replay.back()=altered_replay.back()=='0'?'1':'0';
    const auto replay_failure=receiver.receive(altered_replay,false);
    check(replay_failure.duplicate&&replay_failure.text.empty()&&!replay_failure.authenticated,"A failed signature exposed text from a recognized replay");
    auth::Keyring restarted(receiver.directory());check(restarted.receive(message,false).duplicate,"Replay protection was lost on restart");
    const auto fresh=sender.sign_text(alice.id,"fresh");auto altered=fresh;altered.back()=altered.back()=='0'?'1':'0';result=receiver.receive(altered,false);
    check(!result.authenticated&&result.text=="fresh"&&result.key_id.empty()&&result.key_filename.empty()&&!result.offer&&!result.key_imported,"Failed signature acquired identity or hid unauthenticated text");
    check(receiver.receive(fresh,false).authenticated,"Failed signature poisoned valid-frame replay admission");
    auto malformed=fresh;const auto text_at=malformed.find('.',malformed.find('.',malformed.find('.',5)+1)+1)+1;malformed[text_at]='g';
    const auto malformed_result=receiver.receive(malformed,false);
    check(malformed_result.text.empty()&&!malformed_result.duplicate&&malformed_result.key_id.empty()&&malformed_result.notice.find("hexadecimal")!=std::string::npos,"Invalid hexadecimal text was exposed before full parse");
    auto truncated=fresh;truncated.pop_back();const auto truncated_result=receiver.receive(truncated,false);
    check(truncated_result.text.empty()&&!truncated_result.duplicate&&truncated_result.key_id.empty(),"Truncated signature exposed text before full parse");
    auto invalid_target=announce;const auto signature_at=invalid_target.rfind('.');const auto public_at=invalid_target.rfind('.',signature_at-1);
    invalid_target.replace(public_at+1,signature_at-public_at-1,166,'f');const auto invalid_offer=receiver.receive(invalid_target,true);
    check(!invalid_offer.offer&&!invalid_offer.key_imported&&invalid_offer.text.empty()&&invalid_offer.notice.find("invalid encoding")!=std::string::npos,"Invalid received SQIsign public curve reached import processing");
    const auto huge=receiver.receive("DPL1."+std::string(auth::wire_limit,'a'),false);
    check(huge.protocol&&!huge.authenticated,"Oversized signed record was accepted");
    check(receiver.receive("ordinary text",false).text=="ordinary text","Unsigned text was lost");
    auth::Keyring impostor(tmp.path/"impostor");const auto false_alice=impostor.generate("K1AAA","2026-12-18");
    auto collision=receiver.receive(impostor.sign_public_key(false_alice.id,false_alice.id),true);
    check(collision.offer&&collision.offer->collision&&!collision.offer->protected_key,"Public-key collision did not request permission");
    rejects([&]{receiver.approve(*collision.offer);},"Public-key collision overwrote without permission");
    receiver.approve(*collision.offer,true);check(has(receiver,false_alice.id)&&!has(receiver,alice.id),"Approved public replacement failed");
    auth::Keyring changed_file(tmp.path/"changed-file");changed_file.approve(self_offer(sender,alice,changed_file));
    fs::copy_file(receiver.directory()/false_alice.filename,changed_file.directory()/alice.filename,fs::copy_options::overwrite_existing);
    changed_file.reload();
    check(!has(changed_file,alice.id)&&!info(changed_file,false_alice.id).trusted,"Trust transferred to different public bytes under a trusted filename");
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
    check(observer.receive(a.sign_public_key(ka.id,kb.id),true).key_imported&&endorsement_count(observer)==1,"Repeated randomized endorsement accumulated duplicate graph edges");
    check(observer.receive(bc,true).key_imported&&info(observer,kc.id).trusted,"Transitive endorsement did not admit C");
    observer.receive(cb,true);observer.receive(dc,true);
    auth::Keyring restarted(observer.directory());
    check(info(restarted,kb.id).trusted&&info(restarted,kc.id).trusted&&endorsement_count(restarted)==4,"Endorsement provenance or deduplication was lost on restart");
    rejects([&]{restarted.quarantine_selected({kb.id,std::string(64,'0')});},
        "A stale confirmation moved a subset of the selected identities");
    check(has(restarted,kb.id),"A stale bulk confirmation moved an existing key");
    fs::rename(restarted.directory()/kc.filename,restarted.directory()/("party-"+kc.filename));restarted.reload();
    check(info(restarted,kc.id).trusted&&info(restarted,kc.id).filename=="party-"+kc.filename,"Public alias rename lost persisted trust");
    const auto moved=restarted.quarantine(ka.id);
    // B remains reachable through the independently trusted D -> C -> B path.
    check(moved.size()==1&&!has(restarted,ka.id)&&has(restarted,kb.id)&&has(restarted,kc.id),"Quarantine removed a key with an independent accepted path");
    const auto moved_d=restarted.quarantine(kd.id);
    check(moved_d.size()==3&&restarted.keys().empty(),"Unrooted endorsement cycle preserved trust");
    check(fs::is_directory(restarted.directory()/".quarantine"),"Quarantine did not retain the removed key files");
    const auto quarantined=restarted.receive(a.sign_public_key(ka.id,ka.id),true);
    check(!quarantined.offer&&!quarantined.key_imported,"Quarantined key was silently reoffered");
    auth::Keyring state_loss(tmp.path/"state-loss");state_loss.approve(self_offer(a,ka,state_loss));
    check(state_loss.receive(ab,true).key_imported,"State-loss test endorsement failed");
    fs::remove(state_loss.directory()/".legacy-trust-v1");state_loss.reload();
    check(!info(state_loss,ka.id).trusted&&!info(state_loss,kb.id).trusted,"Missing trust state promoted received keys to roots");
}
void shared_directory() {
    Temporary tmp;auth::Keyring sender(tmp.path/"sender"),second_sender(tmp.path/"second");
    const auto root=sender.generate("K1SHARED","2026-12-18");
    const auto child=second_sender.generate("W2CHILD","2026-12-18");
    auth::Keyring first(tmp.path/"shared"),second(first.directory());
    check(first.keys().empty()&&second.keys().empty(),"Shared store was not initially empty");
    add_public(sender,root,first);
    check(second.rescan()&&info(second,root.id).trusted&&!second.rescan(),
        "A running keyring missed a new manual public key or reported an unchanged directory");
    add_public(second_sender,child,sender);
    const auto endorsement=sender.sign_public_key(root.id,child.id);
    check(first.receive(endorsement,true).key_imported,"Shared endorsement was not admitted");
    check(second.rescan()&&info(second,child.id).trusted,"Second instance did not discover endorsed trust");
    auth::Keyring orphaned(tmp.path/"orphaned");
    fs::copy_file(first.directory()/child.filename,orphaned.directory()/child.filename);
    check(orphaned.rescan()&&!info(orphaned,child.id).trusted,
        "Discovery promoted a received public container without its endorsement provenance");
    first.quarantine(root.id);
    check(second.rescan()&&!has(second,root.id)&&!has(second,child.id),
        "Another instance's quarantine did not remove exclusively endorsed descendants");
    check(second.receive(sender.sign_text(root.id,"after quarantine"),false).key_id.empty(),
        "A stale receiver retained a quarantined signer");

    auth::Keyring a(tmp.path/"replays"),b(a.directory()),bad_copy(a.directory());add_public(sender,root,a);b.reload();
    const auto one=sender.sign_text(root.id,"one"),two=sender.sign_text(root.id,"two");
    check(a.receive(one,false).authenticated,"First shared receiver failed signed text");
    const auto parallel=b.receive(one,false);
    check(parallel.authenticated&&!parallel.duplicate&&parallel.text=="one",
        "A peer's replay record suppressed this already-open receiver's first presentation");
    check(a.receive(one,false).duplicate&&b.receive(one,false).duplicate,
        "Per-instance presentation accepted a repeated signed text");
    auto bad=one;bad.back()=bad.back()=='0'?'1':'0';const auto rejected=bad_copy.receive(bad,false);
    check(rejected.duplicate&&!rejected.authenticated&&rejected.text.empty(),
        "A globally seen frame with a failed signature gained a fresh local presentation");
    check(b.receive(two,false).authenticated,"Second shared receiver failed independent signed text");
    a.rescan();a.reload();const auto after_reload=a.receive(two,false);
    check(after_reload.authenticated&&!after_reload.duplicate&&after_reload.text=="two",
        "A metadata reload incorrectly consumed this instance's unseen signed text");
    auth::Keyring persisted(a.directory());
    check(persisted.receive(one,false).duplicate&&persisted.receive(two,false).duplicate,
        "A second instance overwrote another instance's replay record");
    const auto damaged=a.directory()/child.filename;
    const auto pending=tmp.path/"pending directory";
    check(!auth::Keyring::discover(pending)&&!fs::exists(pending),"Automatic key discovery created a directory");
    fs::create_directory(pending);
    check(!auth::Keyring::discover(pending)&&fs::is_empty(pending),"Empty directory acquired state during discovery");
    std::ofstream(pending/child.filename)<<"DPLKEY1\n";
    check(!auth::Keyring::discover(pending)&&!fs::exists(pending/".legacy-lock-v1"),
        "An incomplete first copy attached the directory");
    fs::copy_file(second_sender.directory()/child.filename,pending/child.filename,fs::copy_options::overwrite_existing);
    const auto discovered=auth::Keyring::discover(pending);
    check(discovered&&has(*discovered,child.id),"A complete first key did not enable automatic discovery");
    std::ofstream(damaged)<<"DPLKEY1\n";
    check(!a.rescan()&&has(a,root.id)&&!has(a,child.id),"Incomplete copied key prevented a complete store view");
    fs::copy_file(second_sender.directory()/child.filename,damaged,fs::copy_options::overwrite_existing);
    check(a.rescan()&&has(a,child.id),"Completed key copy was not discovered");

#ifndef _WIN32
    const auto three=sender.sign_text(root.id,"three"),four=sender.sign_text(root.id,"four");
    int gate[2];check(::pipe(gate)==0,"Cannot create shared-store process gate");
    std::vector<pid_t> children;
    for(const auto& wire:{three,four}) {
        const auto child_pid=::fork();check(child_pid>=0,"Cannot start shared-store process");
        if(child_pid==0) {
            ::close(gate[1]);char value;
            try {
                auth::Keyring peer(a.directory());
                if(::read(gate[0],&value,1)!=1)::_exit(2);
                const auto received=peer.receive(wire,false);
                ::_exit(received.authenticated&&!received.duplicate?0:3);
            }catch(...) {::_exit(4);}
        }
        children.push_back(child_pid);
    }
    ::close(gate[0]);check(::write(gate[1],"xx",2)==2,"Cannot release shared-store processes");::close(gate[1]);
    for(const auto child_pid:children) {
        int status=0;check(::waitpid(child_pid,&status,0)==child_pid&&WIFEXITED(status)&&WEXITSTATUS(status)==0,
            "A shared-store receiving process failed");
    }
    auth::Keyring after_processes(a.directory());
    for(const auto& wire:{one,two,three,four})check(after_processes.receive(wire,false).duplicate,
        "Concurrent processes lost a canonical replay identity");
#endif
}
}
int main() {
    try {public_validation();filenames_and_containers();messages_and_private_collisions();web_of_trust();shared_directory();std::cout<<"Legacy authentication and trust checks passed\n";}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
