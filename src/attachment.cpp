#include "datapump/attachment.hpp"
#include "datapump/speculation.h"
#include <algorithm>

namespace datapump::attachment {
std::string marker(std::string_view filename) {
    if(!valid_attachment_name(filename))throw Error("Attachment filename must be a safe ASCII basename of 1..255 bytes starting with a letter or digit");
    return std::string(prefix)+std::string(filename)+std::string(suffix);
}
std::size_t source_limit(std::size_t content_limit) {
    if(content_limit>Bytes{}.max_size()-marker_limit)throw Error("Attachment source quota exceeds address space");
    return content_limit+marker_limit;
}
Bytes encode(const Message& message,std::size_t content_limit) {
    if(message.data.size()>content_limit)throw Error("Message exceeds content limit");
    if(message.kind==MessageKind::text)return message.data;
    if(message.kind!=MessageKind::file && message.kind!=MessageKind::screenshot)throw Error("Invalid local source kind");
    const auto label=marker(message.filename);
    (void)source_limit(content_limit);
    Bytes source;source.reserve(message.data.size()+label.size());
    source.insert(source.end(),label.begin(),label.end());
    source.insert(source.end(),message.data.begin(),message.data.end());
    return source;
}
void interpret(Message& message,std::size_t content_limit) {
    message.kind=MessageKind::text;message.filename.clear();message.repeatable=false;
    const auto& data=message.data;
    if(data.size()>=prefix.size()+suffix.size()) {
        datapump_speculation_barrier();
        if(std::equal(prefix.begin(),prefix.end(),data.begin())) {
            const auto bounded=std::min(data.size()-prefix.size(),filename_limit+suffix.size());
            const std::string_view window(reinterpret_cast<const char*>(data.data()+prefix.size()),bounded);
            const auto end=window.find(suffix);
            if(end!=window.npos) {
                datapump_speculation_barrier();
                message.filename=safe_attachment_name(window.substr(0,end));message.kind=MessageKind::file;
                message.data.erase(message.data.begin(),message.data.begin()+static_cast<std::ptrdiff_t>(prefix.size()+end+suffix.size()));
            }
        }
    }
    if(message.data.size()>content_limit)throw Error("Decoded source exceeds content limit");
}
}
