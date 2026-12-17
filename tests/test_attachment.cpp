#include "datapump/attachment.hpp"
#include <iostream>
#include <limits>
using namespace datapump;
namespace {
void check(bool value,const char* reason){if(!value)throw Error(reason);}
void convention() {
    Message message;message.kind=MessageKind::file;message.filename="Notes-3_a_b.bin";
    message.data={0,255,'x',0};message.repeatable=true;
    const auto source=attachment::encode(message,4);
    const auto label=attachment::marker(message.filename);
    check(label=="#ATTACHMENT### Notes-3_a_b.bin ###ATTACHMENT# ","attachment uses the exact visible source marker");
    check(Bytes(source.begin()+label.size(),source.end())==message.data,"marker changed attachment bytes");
    Message received;received.data=source;attachment::interpret(received,4);
    check(received.kind==MessageKind::file && received.filename==message.filename && received.data==message.data && !received.repeatable,
          "attachment marker must restore filename/exact bytes and disable repeatable");
    for(const auto data:{Bytes{'h','i'},Bytes{0,255,0},Bytes{}}) {
        Message plain;plain.data=data;plain.filename="received.bin";
        attachment::interpret(plain,16);
        check(plain.kind==MessageKind::text && plain.filename.empty() && plain.data==data,"ordinary binary/text bytes must not become files");
    }
    for(const auto& name:{std::string{},std::string("../outside.bin"),std::string("a\\b"),std::string("a\nb"),
        std::string("a\0b",3),std::string(256,'x'),std::string("\xc0\x80",2),std::string(".."),std::string("a ###ATTACHMENT# b"),
        std::string("a\xc2\x80" "b"),std::string("a\xc2\x85" "b"),std::string("a\xc2\x9f" "b"),
        std::string("\xc2"),std::string("\xe2\x82"),std::string("\xf0\x9f\x92"),
        std::string("Signal 3.wav"),std::string("NUL.txt"),std::string("coM9.tar.gz")}) {
        bool rejected=false;try{attachment::marker(name);}catch(const Error&){rejected=true;}
        check(rejected,"invalid local attachment name was accepted");
    }
    Message long_name;long_name.kind=MessageKind::file;long_name.filename=std::string(255,'x');
    auto raw=attachment::encode(long_name,0);Message empty;empty.data=raw;attachment::interpret(empty,0);
    check(empty.kind==MessageKind::file && empty.data.empty(),"empty attachment and maximum bounded filename must survive");
    const std::string incomplete="#ATTACHMENT### never closes";
    Message plain;plain.data.assign(incomplete.begin(),incomplete.end());attachment::interpret(plain,100);
    check(plain.kind==MessageKind::text && plain.data.size()==incomplete.size(),"truncated application marker is not an attachment");
}
void received_names() {
    const Bytes payload={0,255,0,128,'x',0};
    const auto inspect=[&](const std::string& name) {
        const auto marker=std::string(attachment::prefix)+name+std::string(attachment::suffix);
        Message message;message.data.assign(marker.begin(),marker.end());
        message.data.insert(message.data.end(),payload.begin(),payload.end());
        attachment::interpret(message,payload.size());
        return message;
    };
    constexpr std::string_view alnum="abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    for(unsigned byte=0;byte<256;++byte) {
        const auto c=static_cast<char>(byte);
        const bool first=alnum.find(c)!=alnum.npos;
        const bool inner=first||c=='.'||c=='-'||c=='_';
        const auto verify=[&](const std::string& name,bool allowed) {
            const auto result=inspect(name);
            check(result.kind==MessageKind::file&&result.filename==(allowed?name:"received.bin")&&
                  result.data==payload,"Bytewise filename policy changed");
        };
        verify(std::string{c,'x'},first);
        verify(std::string{'x',c,'x'},inner);
        verify(std::string{'x',c},inner&&c!='.');
    }
    for(const auto& name:{std::string(""),std::string("../outside.bin"),std::string("a\\b"),
            std::string("a\nb"),std::string("a\0b",3),std::string("caf\xc3\xa9.bin"),
            std::string("bad\xc0\x80"),std::string(".hidden"),std::string("-name"),
            std::string("Signal 3.wav"),std::string("a."),std::string("a "),std::string("a$b"),
            std::string("NUL.txt"),std::string("coM9.tar.gz"),std::string("LpT1 .txt"),
            std::string("CON"),std::string("PrN.bin"),std::string("AuX")}) {
        const auto message=inspect(name);
        check(message.kind==MessageKind::file && message.filename=="received.bin" && message.data==payload,
              "unsafe received filename must be replaced without changing payload");
    }
    for(const auto& name:{std::string("A"),std::string("Signal-3.wav"),std::string("x_y-z.tar.xz"),
                          std::string("a..b"),std::string("COM10.log"),std::string("PRNode"),
                          std::string(255,'a')}) {
        const auto message=inspect(name);
        check(message.kind==MessageKind::file && message.filename==name && message.data==payload,
              "acceptable received filename changed");
    }
    const auto raw=std::string(attachment::prefix)+std::string(256,'a')+std::string(attachment::suffix);
    Message overlong;overlong.data.assign(raw.begin(),raw.end());
    const auto original=overlong.data;
    attachment::interpret(overlong,1024);
    check(overlong.kind==MessageKind::text && overlong.data==original,"overlong marker escaped the bounded search");
    bool rejected=false;
    try{attachment::marker("a ###ATTACHMENT#");}catch(const Error&){rejected=true;}
    check(rejected,"ambiguous local filename accepted");
}
void quota_overflow() {
    bool rejected=false;
    try{(void)attachment::source_limit(std::numeric_limits<std::size_t>::max());}catch(const Error&){rejected=true;}
    check(rejected,"attachment quota padding must reject address-space overflow");
}
}
int main(){try{convention();received_names();quota_overflow();std::cout<<"Attachment application convention passed\n";}
catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
