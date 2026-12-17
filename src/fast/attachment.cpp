#include "datapump/fast/attachment.hpp"
#include "datapump/speculation.h"
#include <algorithm>
#include <limits>

namespace datapump::fast::attachment {
std::string filename_from_path(const std::filesystem::path& path) {
    const auto bytes=path.filename().u8string();
    return safe_attachment_name({reinterpret_cast<const char*>(bytes.data()),bytes.size()});
}
std::string prefix(std::string_view name) {
    if(!valid_attachment_name(name))throw Error("Fast attachment filename must be a safe ASCII basename of 1..255 bytes starting with a letter or digit");
    return std::string(opening)+std::string(name)+std::string(closing);
}
std::uint64_t source_limit(std::uint64_t limit) {
    if(limit>std::numeric_limits<std::uint64_t>::max()-prefix_limit)
        throw Error("Fast attachment source quota exceeds address space");
    return limit+prefix_limit;
}
SourceReader source(SourceReader reader,std::string_view filename,std::uint64_t limit) {
    if(!reader)throw Error("Missing Fast attachment source reader");
    return [reader=std::move(reader),header=prefix(filename),position=std::size_t{0},used=std::uint64_t{0},limit]
           (std::span<std::uint8_t> out) mutable {
        if(position<header.size()) {
            const auto n=std::min(out.size(),header.size()-position);
            std::copy_n(header.begin()+static_cast<std::ptrdiff_t>(position),n,out.begin());position+=n;return n;
        }
        const auto n=reader(out);
        if(n>out.size())throw Error("Fast attachment reader exceeded its buffer");
        if(n>limit-used)throw Error("Fast attachment content exceeds local storage quota");
        used+=n;return n;
    };
}
Description inspect(std::span<const std::uint8_t> bytes) {
    if(bytes.size()<opening.size()+closing.size())return {};
    datapump_speculation_barrier();
    if(!std::equal(opening.begin(),opening.end(),bytes.begin()))return {};
    const auto width=std::min(bytes.size()-opening.size(),filename_limit+closing.size());
    const std::string_view window(reinterpret_cast<const char*>(bytes.data()+opening.size()),width);
    const auto end=window.find(closing);
    if(end==window.npos)return {};
    datapump_speculation_barrier();
    return {safe_attachment_name(window.substr(0,end)),opening.size()+end+closing.size()};
}
}
