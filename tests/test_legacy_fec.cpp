#include "datapump/legacy/auth.hpp"
#include "datapump/legacy/browser.hpp"
#include "datapump/legacy/fec.hpp"
#include "datapump/legacy/modem.hpp"
#include "datapump/legacy/sqi.hpp"
#include "legacy_simulation.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace datapump::legacy::auth;
void check(bool condition,const char* message) {if(!condition)throw std::runtime_error(message);}
template<class F> void rejects(F action,const char* message) {
    try {action();}catch(const std::exception&) {return;}
    throw std::runtime_error(message);
}
std::string random_hex(std::size_t bytes,std::uint32_t& state) {
    constexpr char digits[]="0123456789abcdef";std::string result;
    for(std::size_t i=0;i<bytes;++i) {state^=state<<13;state^=state>>17;state^=state<<5;const auto byte=state&255;result+=digits[byte>>4];result+=digits[byte&15];}
    return result;
}
std::string canonical(std::size_t length,bool key=false) {
    std::uint32_t state=0x475f2331;
    const auto signer=random_hex(32,state),nonce=random_hex(16,state),body=random_hex(length,state),pub=random_hex(83,state),signature=random_hex(200,state);
    return std::string(key?"DPL1.K.":"DPL1.T.")+signer+'.'+nonce+'.'+body+(key?'.'+pub:"")+'.'+signature;
}
std::vector<std::string> groups(std::string_view wire) {
    std::vector<std::string> result;
    for(std::size_t begin=5;begin<=wire.size();) {
        const auto dot=wire.find('.',begin);result.emplace_back(wire.substr(begin,dot==wire.npos?dot:dot-begin));
        if(dot==wire.npos)break;
        begin=dot+1;
    }
    return result;
}
std::string assemble(const std::vector<std::string>& groups) {
    std::string wire="DPF1";for(const auto& group:groups)wire+='.'+group;return wire;
}
void vectors() {
    for(const auto size:{1u,23u,147u,198u,199u,1000u,8192u}) {
        const auto original=canonical(size),wire=protect(original);
        check(wire.starts_with("DPF1.")&&wire.size()<=protected_wire_limit,"FEC wire framing or bound changed");
        check(wire.find('\n')==wire.npos&&wire.find('\r')==wire.npos,"FEC emitted a line delimiter");
        check(recover(wire)==original,"FEC canonical text round trip failed");
    }
    const auto original=canonical(64,true);
    const auto key_wire=protect(original);
    check(recover(key_wire)==original,"FEC canonical public-key round trip failed");
    check(recover(key_wire,false).empty(),"Disabled key reception reconstructed a public-key envelope");
    const auto signed_text=canonical(64);
    check(recover(protect(signed_text),false)==signed_text,
          "Disabled key reception suppressed signed text");
    // Labels are display text. The corrected binary record type must control
    // whether key contents are reconstructed.
    auto mislabeled=key_wire;
    mislabeled.insert(5,"-signature-.");
    check(recover(mislabeled,false).empty(),"Untrusted key labels bypassed disabled key reception");
    mislabeled=protect(signed_text);
    mislabeled.insert(5,"-pubkey-.");
    check(recover(mislabeled,false)==signed_text,"A forged label suppressed signed text");
    rejects([]{protect("DPL1.T.00");},"FEC accepted malformed DPL1");
    rejects([]{recover(std::string(protected_wire_limit+1,'a'));},"FEC accepted overlong wire");
    for(bool enabled:{false,true})
        rejects([&]{recover("DPF1.",enabled);},"FEC accepted no codeword");
    auto uppercase=canonical(2);uppercase[7]='F';
    rejects([&]{protect(uppercase);},"FEC accepted noncanonical uppercase hex");
}
void disturbances() {
    const auto original=canonical(350),wire=protect(original);const auto pristine=groups(wire);
    // Each full group ends in two unused bits. Changing only those bits
    // leaves its decoded CRC intact, but must count as an erasure. Three
    // such groups in one word exceed the 48-byte correction budget.
    constexpr std::string_view alphabet="abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789+/";
    auto padded=pristine;
    for(unsigned i=0;i<3;++i) {
        const auto index=alphabet.find(padded[i].back());
        check(padded[i].size()==39&&index<64&&index%4==0,"Expected a canonical full group");
        padded[i].back()=alphabet[index+1];
    }
    rejects([&]{recover(assemble(padded));},"FEC accepted nonzero unused armor bits");
    // Two independently damaged 24-byte groups use the full 48 erasures.
    for(const auto first:{0u,3u,9u}) {
        auto damaged=pristine;damaged[first][8]='!';damaged[first+1][13]='!';
        check(recover(assemble(damaged))==original,"FEC failed two substituted groups");
        damaged=pristine;damaged[first].erase(8,1);damaged[first+1].insert(12,"a");
        check(recover(assemble(damaged))==original,"FEC failed a character deletion and insertion");
    }
    auto damaged=pristine;damaged.erase(damaged.begin()+3,damaged.begin()+5);
    check(recover(assemble(damaged))==original,"FEC failed two completely missing groups");
    damaged=pristine;damaged[3]+=damaged[4];damaged.erase(damaged.begin()+4);
    check(recover(assemble(damaged))==original,"FEC failed one lost separator");
    damaged=pristine;damaged[3].insert(12,".");
    check(recover(assemble(damaged))==original,"FEC failed one inserted separator");
    damaged=pristine;damaged.push_back(pristine[3]);
    check(recover(assemble(damaged))==original,"FEC duplicated valid group changed content");
    std::reverse(damaged.begin(),damaged.end());
    check(recover(assemble(damaged))==original,"FEC reordered independent groups failed");
    damaged=pristine;damaged[1]="!";damaged[2]="!";damaged[3]="!";
    rejects([&]{recover(assemble(damaged));},"FEC accepted 72 erasures beyond its parity");
    damaged=pristine;damaged.resize(11);
    rejects([&]{recover(assemble(damaged));},"FEC accepted a truncated whole block");
    damaged=pristine;const auto other=groups(protect(canonical(351)));damaged[3]=other[3];
    check(recover(assemble(damaged))==original,"FEC failed a stale independently checksummed group");
}
void authenticated_roundtrip() {
    namespace fs=std::filesystem;
    struct Temporary {
        fs::path directory=fs::temp_directory_path()/("pump-legacy-fec-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        Temporary() {check(fs::create_directory(directory),"FEC test directory already exists");}
        ~Temporary() {std::error_code error;fs::remove_all(directory,error);}
    } temporary;
    Keyring sender(temporary.directory/"sender"),receiver(temporary.directory/"receiver");
    const auto key=sender.generate("N0FEC","2026-12-18");
    // Offline decoding time varies with CPU load. Use one local test clock
    // for the simulated receptions, independent of the bytes on the wire.
    const auto completion=utc_now();
    const auto announcement=sender.sign_public_key(key.id,key.id,completion);
    check(estimated_attachment(key.filename,true).size()==on_air(announcement).size(),
          "Estimated signed key framing diverged from its on-air size");
    const auto check_air=[](const std::string& record,std::string_view label) {
        const auto wire=on_air(record);
        const auto delimiter=wire.find("\nDPF1.");
        check(delimiter!=wire.npos&&wire.size()+6<=protected_wire_limit,"Missing readable attachment boundary");
        const auto attachment=wire.substr(delimiter+1);
        unsigned gap=0,markers=0;
        for(const auto& token:groups(attachment)) {
            if(token==label) {gap=0;++markers;}
            else check(markers&&++gap<=4,"Too many unlabelled armor groups");
        }
        check(markers>=2&&recover(attachment)==record,"Labelled attachment corrupted the signed record");
        return wire.substr(0,delimiter);
    };
    check(check_air(announcement,"-pubkey-")=="-pubkey- "+key.filename,"Key announcement hid its public filename");
    const std::string multiline="CQ N0FEC  \nDPF1.literal\n-signature-\rDPL1.literal\nQTH FN42";
    check(check_air(sender.sign_text(key.id,multiline),"-signature-")==
        "-signed- SQIsign\nCQ N0FEC  \n DPF1.literal\n -signature-\r DPL1.literal\nQTH FN42",
        "Conventional text lost whitespace or presented an embedded record as a new attachment");
    std::string longest;
    while(longest.size()<signed_text_limit)longest+="DPF1.\n";
    longest.resize(signed_text_limit);
    check_air(sender.sign_text(key.id,longest),"-signature-");
    auto damaged=groups(protect(announcement));damaged[2].erase(10,1);damaged[4].insert(12,"a");
    auto offer=receiver.receive(recover(assemble(damaged)),true,completion);
    check(offer.offer.has_value()&&!offer.authenticated,"Corrected key skipped explicit trust approval");
    receiver.approve(*offer.offer);
    const auto signed_text=sender.sign_text(key.id,"CQ N0FEC corrected signed text",completion);
    // A plain station can copy the message and see the periodic labels
    // before a Legacy receiver interprets any of the attachment.
    using namespace datapump::legacy;
    const auto air=on_air(signed_text);
    check(estimated_attachment("CQ N0FEC corrected signed text").size()==air.size(),
          "Estimated signed chat framing diverged from its on-air size");
    for(auto mode:{Mode::bpsk31,Mode::bpsk63,Mode::bpsk125,Mode::qpsk31,Mode::qpsk63,Mode::qpsk125,Mode::olivia4_2000,
                   Mode::olivia8_250,Mode::olivia16_1000,Mode::olivia32_1000}) {
        const Config config{mode,1500,1};
        std::string copy;
        Receiver rx(config,[&](std::string_view piece){copy+=piece;});
        Transmitter tx(config,"\n\n\n"+air+"\n\n\n");
        std::array<float,583> block{};
        const bool check_browser=mode==Mode::qpsk63||mode==Mode::olivia4_2000;
        std::vector<float> pcm;
        while(const auto n=tx.read(block)) {
            rx.push(std::span(block).first(n));
            if(check_browser)pcm.insert(pcm.end(),block.begin(),block.begin()+static_cast<std::ptrdiff_t>(n));
        }
        rx.push(std::vector<float>(sample_rate*3));
        if(copy.find(air+"\n")==copy.npos)
            throw std::runtime_error(std::string(mode_name(mode))+" failed to carry the complete readable signed record");
        if(check_browser) {
            struct Observation {Config config;std::string text;};
            std::vector<Observation> observations;
            SignalBrowser browser(1,[&](Config source,std::string_view piece) {
                auto found=std::find_if(observations.begin(),observations.end(),[&](const auto& observation) {
                    return source.mode==observation.config.mode&&source.carrier_hz==observation.config.carrier_hz;
                });
                if(found==observations.end())observations.push_back({source,std::string(piece)});
                else found->text+=piece;
            });
            // A modest software acoustic path. The same fixed coefficients
            // and 20 dB noise reference apply to both independent modes.
            // This checks framing and verification, not radio sensitivity.
            double power=0;
            for(const auto sample:pcm)power+=sample*sample;
            power/=static_cast<double>(pcm.size());
            legacy_regression::AudioNoise noise(7531);
            const auto sigma=legacy_regression::noise_sigma(power,20.);
            std::vector<float> observed(137+pcm.size()+3*sample_rate);
            double low=0,dc=0;
            for(std::size_t i=0;i<observed.size();++i) {
                const auto at=i>=137?i-137:pcm.size();
                const auto sample=at<pcm.size()?pcm[at]:0.;
                const auto echo=at>=73&&at-73<pcm.size()?.25*pcm[at-73]:0.;
                low+=.8*(sample+echo-low);dc+=.015*(low-dc);
                observed[i]=static_cast<float>(.1*(low-dc+sigma*noise.next()));
            }
            for(std::size_t i=0;i<observed.size();) {
                const auto count=std::min<std::size_t>(i%2?317:751,observed.size()-i);
                browser.push(std::span(observed).subspan(i,count));i+=count;
            }
            browser.flush();
            bool verified=false;
            for(const auto& observation:observations) {
                // The browser estimates an MFSK band center from its
                // spectrum. Use the existing browser fixture's 80 Hz
                // association radius, independently of exact signed bytes.
                if(observation.config.mode!=mode||std::abs(observation.config.carrier_hz-1500)>80)continue;
                const auto start=observation.text.find("\nDPF1.");
                const auto end=start==std::string::npos?std::string::npos:observation.text.find_first_of("\r\n",start+1);
                if(end==std::string::npos)continue;
                const auto canonical=recover(std::string_view(observation.text).substr(start+1,end-start-1));
                check(canonical==signed_text,"Browser attachment changed the canonical signed message");
                const auto result=receiver.receive(canonical,false,completion);
                check(result.authenticated&&result.key_id==key.id&&result.text=="CQ N0FEC corrected signed text",
                      "Browser decoded a signed message without actual trusted verification");
                Keyring unknown(temporary.directory/"unknown");
                const auto untrusted=unknown.receive(canonical,false,completion);
                check(!untrusted.authenticated&&untrusted.key_id.empty(),"An unknown browser signer acquired authentication");
                verified=true;
                break;
            }
            if(!verified)throw std::runtime_error(std::string(mode_name(mode))+" browser lost the complete signed attachment");
        }
    }
    damaged=groups(protect(signed_text));damaged[1].erase(8,1);damaged[3][14]='!';
    const auto received=receiver.receive(recover(assemble(damaged)),false,completion);
    check(received.authenticated&&received.text=="CQ N0FEC corrected signed text"&&received.key_id==key.id,
        "Corrected signed text failed actual keyring signature verification");
}
std::string bytes_hex(std::span<const unsigned char> bytes) {
    constexpr char digits[]="0123456789abcdef";std::string text;
    for(auto b:bytes) {text+=digits[b>>4];text+=digits[b&15];}return text;
}
std::string compact_reference(std::string_view canonical) {
    // Measurement-only uncoded control using the identical field packing and
    // six-bit alphabet. It is not an advertised receive protocol.
    std::vector<std::string_view> parts;
    while(true) {const auto dot=canonical.find('.');parts.push_back(canonical.substr(0,dot));if(dot==canonical.npos)break;canonical.remove_prefix(dot+1);}
    std::vector<unsigned char> bytes{static_cast<unsigned char>(parts[1][0]),
        static_cast<unsigned char>(parts[4].size()/2/256),static_cast<unsigned char>(parts[4].size()/2)};
    const auto digit=[](char c){return static_cast<unsigned>(c<='9'?c-'0':c-'a'+10);};
    for(std::size_t part=2;part<parts.size();++part)for(std::size_t i=0;i<parts[part].size();i+=2)
        bytes.push_back(static_cast<unsigned char>((digit(parts[part][i])<<4)|digit(parts[part][i+1])));
    constexpr std::string_view alphabet="abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789+/";
    std::string out="DPU1.";unsigned accumulator=0,bits=0;
    for(auto b:bytes) {accumulator=(accumulator<<8)|b;bits+=8;while(bits>=6) {bits-=6;out+=alphabet[(accumulator>>bits)&63];}}
    if(bits)out+=alphabet[(accumulator<<(6-bits))&63];
    return out;
}
void measure(const char* fixture=nullptr) {
    using namespace datapump::legacy;
    const auto started=std::chrono::steady_clock::now();
    // Reproduce the historical coding comparison in docs/legacy-fec.md.
    // This fixed, pre-UTC signature fixture is never admitted to live RX.
    const std::string message="CQ N0CALL signed radio check";
    sqi::Public pub{};sqi::Signature signature{};std::string original;
    std::ifstream saved;if(fixture)saved.open(fixture);
    if(saved) {
        std::string public_hex;std::getline(saved,public_hex);std::getline(saved,original);
        check(public_hex.size()==166&&original.starts_with("DPL1.T."),"invalid measurement fixture");
        const auto digit=[](char c){return static_cast<unsigned>(c<='9'?c-'0':c-'a'+10);};
        for(std::size_t i=0;i<pub.size();++i)pub[i]=static_cast<unsigned char>((digit(public_hex[2*i])<<4)|digit(public_hex[2*i+1]));
        const auto sig=std::string_view(original).substr(original.rfind('.')+1);check(sig.size()==400,"invalid signature fixture");
        for(std::size_t i=0;i<signature.size();++i)signature[i]=static_cast<unsigned char>((digit(sig[2*i])<<4)|digit(sig[2*i+1]));
    } else {
        auto seed=sqi::generate();pub=sqi::derive(seed);
        const std::string prefix="DPL1.T."+sqi::fingerprint(pub)+'.'+std::string(32,'0')+'.'+
            bytes_hex({reinterpret_cast<const unsigned char*>(message.data()),message.size()});
        signature=sqi::sign(seed,"DataPump Legacy authentication SQIsign-I--v3.0_2026\n"+prefix);sqi::erase(seed);
        original=prefix+'.'+bytes_hex(signature);
        if(fixture) {std::ofstream output(fixture);output<<bytes_hex(pub)<<'\n'<<original<<'\n';check(bool(output),"failed to save public measurement fixture");}
    }
    const std::string body="DataPump Legacy authentication SQIsign-I--v3.0_2026\n"+original.substr(0,original.rfind('.'));
    check(sqi::verify(pub,body,signature),"FEC measurement signature did not verify");
    const auto protected_text=protect(original),compact=compact_reference(original);
    const auto readable="\n\n\n"+on_air(original)+"\n\n\n";
    const auto preview=std::string_view(readable).substr(3,readable.find("\nDPF1.")+1-3);
    std::cout<<"mode,snr_db,seed,transport,characters,airtime_seconds,exact,verified,preview_exact,cpu_wall_seconds\n";
    for(const auto mode:{Mode::bpsk125,Mode::olivia4_2000}) {
        Config config{mode,1500,1};
        for(const auto snr:{20.,0.,-5.})for(const auto noise_seed:{173u,409u})for(const auto transport:{0,1,2,3}) {
            const auto begin=std::chrono::steady_clock::now();const auto& text=transport==3?readable:transport==2?protected_text:transport==1?compact:original;
            auto tx=mode==Mode::bpsk125?detail::psk_transmitter(config,text,{}):detail::olivia_transmitter(config,text,{});
            std::vector<float> pcm;std::array<float,317> block{};
            for(auto n=tx->read(block);n;n=tx->read(block))pcm.insert(pcm.end(),block.begin(),block.begin()+static_cast<std::ptrdiff_t>(n));
            double power=0;for(auto sample:pcm)power+=sample*sample;power/=static_cast<double>(pcm.size());
            const auto sigma=legacy_regression::noise_sigma(power,snr);legacy_regression::AudioNoise noise(noise_seed);
            std::string received;
            const auto callback=[&](std::string_view piece){received+=piece;};
            auto rx=mode==Mode::bpsk125?detail::psk_receiver(config,callback):detail::olivia_receiver(config,callback);
            const auto total=137+pcm.size()+3*sample_rate;
            for(std::size_t first=0;first<total;first+=block.size()) {
                const auto count=std::min(block.size(),total-first);
                for(std::size_t i=0;i<count;++i) {
                    const auto at=first+i;block[i]=static_cast<float>((at>=137&&at-137<pcm.size()?pcm[at-137]:0)+sigma*noise.next());
                }
                rx->push(std::span(block).first(count));
            }
            bool exact=false;
            try {
                if(transport==3) {
                    const auto start=received.find("\nDPF1."),end=start==received.npos?received.npos:received.find_first_of("\r\n",start+1);
                    exact=end!=received.npos&&recover(std::string_view(received).substr(start+1,end-start-1))==original;
                } else exact=transport==1?received==compact:(transport==2?recover(received):received)==original;
            }catch(const std::exception&) {}
            const bool verified=exact&&sqi::verify(pub,body,signature);
            std::cout<<(mode==Mode::bpsk125?"BPSK125":"Olivia-4/2k")<<','<<snr<<','<<noise_seed<<','<<(transport==3?"readable":transport==2?"DPF1":transport==1?"DPU1-control":"DPL1")<<','<<text.size()<<','
                <<static_cast<double>(pcm.size())/sample_rate<<','<<exact<<','<<verified<<','
                <<(transport==3?(received.find(preview)!=received.npos?"1":"0"):"")<<','
                <<std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count()<<'\n';
        }
    }
    std::cerr<<"FEC paired waveform matrix completed in "<<std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count()<<" s\n";
}
}
int main(int argc,char** argv) {
    try {
        if((argc==2||argc==3)&&std::string_view(argv[1])=="--measure")measure(argc==3?argv[2]:nullptr);
        else {vectors();disturbances();authenticated_roundtrip();std::cout<<"Legacy signed FEC framing and correction passed\n";}
    }
    catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
