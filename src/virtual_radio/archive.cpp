#include <datapump/virtual_radio/archive.hpp>
#include <datapump/virtual_radio/flac.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <cerrno>
#include <cstring>
#include <chrono>
#include <thread>
#include <filesystem>
#include <limits>
#include <list>
#include <mutex>
#include <stdexcept>
#include <string>
#include <system_error>
#include <type_traits>
#include <utility>

#if defined(__linux__)
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace datapump::virtual_radio {
namespace {
constexpr std::string_view csv_header = "frequency_hz,low_hz,high_hz\n";
constexpr std::string_view magic = "DPVTR1\r\n";
constexpr std::string_view marker = "\n\nDPVTR1\r\n";
constexpr std::uint64_t max_archive_bytes = 512ULL * 1024 * 1024;
constexpr std::uint64_t max_clip_samples = 48'000ULL * 60 * 60 * 24;
constexpr std::uint32_t max_clips = 100'000;
constexpr std::uint32_t max_chunks = 500'000;
constexpr std::size_t chunk_samples = 48'000;
constexpr std::size_t max_csv_bytes = 16 * 1024 * 1024;
constexpr std::size_t max_index_bytes = 16 * 1024 * 1024;
constexpr char library_name[] = "datapump.dpvtr";

void validate_entry(const Entry& e) {
    // Match the scene's RF limit. A translated satellite recording can
    // have an original RF reference above the five-byte CI-V dial limit.
    constexpr std::int64_t max_hz = 100'000'000'000LL;
    if (e.frequency_hz <= 0 || e.frequency_hz > max_hz || e.low_hz < 0 ||
        e.high_hz < e.low_hz || e.high_hz > max_hz)
        throw std::runtime_error("invalid DPVTR frequency row");
}

template<class T> void put(std::vector<std::byte>& out, T v) {
    static_assert(std::is_integral_v<T>);
    using U = std::make_unsigned_t<T>;
    const U u = static_cast<U>(v);
    for (std::size_t i = 0; i < sizeof(T); ++i)
        out.push_back(static_cast<std::byte>((u >> (8 * i)) & 0xff));
}
void put_double(std::vector<std::byte>& out, double v) { put(out, std::bit_cast<std::uint64_t>(v)); }
void put_float(std::vector<std::byte>& out, float v) { put(out, std::bit_cast<std::uint32_t>(v)); }

template<class T> T get(std::span<const std::byte> data, std::size_t& pos) {
    static_assert(std::is_integral_v<T>);
    if (pos > data.size() || data.size() - pos < sizeof(T)) throw std::runtime_error("truncated DPVTR index");
    using U = std::make_unsigned_t<T>;
    U u{};
    for (std::size_t i = 0; i < sizeof(T); ++i)
        u |= static_cast<U>(std::to_integer<unsigned char>(data[pos++])) << (8 * i);
    return static_cast<T>(u);
}
double get_double(std::span<const std::byte> d, std::size_t& p) { return std::bit_cast<double>(get<std::uint64_t>(d,p)); }
float get_float(std::span<const std::byte> d, std::size_t& p) { return std::bit_cast<float>(get<std::uint32_t>(d,p)); }

std::filesystem::path executable_directory() {
#if defined(__linux__)
    std::array<char, 4096> buf{};
    const auto n = ::readlink("/proc/self/exe", buf.data(), buf.size() - 1);
    if (n <= 0 || static_cast<std::size_t>(n) >= buf.size() - 1)
        throw std::runtime_error("cannot resolve executable for DPVTR library");
    return std::filesystem::path(std::string(buf.data(), static_cast<std::size_t>(n))).parent_path();
#else
    throw std::runtime_error("DPVTR executable-relative storage is unavailable on this platform");
#endif
}

#if defined(__linux__)
struct ScopedFd {
    int fd{-1};
    explicit ScopedFd(int value=-1):fd(value){}
    ~ScopedFd(){if(fd>=0)::close(fd);}
    ScopedFd(const ScopedFd&)=delete;
    ScopedFd& operator=(const ScopedFd&)=delete;
    int release(){const int value=fd;fd=-1;return value;}
};

void read_exact(int fd, void* out, std::size_t bytes, std::uint64_t offset) {
    auto* dst = static_cast<std::byte*>(out);
    std::size_t done = 0;
    while (done < bytes) {
        const auto absolute = offset + done;
        if (absolute > static_cast<std::uint64_t>(std::numeric_limits<off_t>::max()))
            throw std::runtime_error("DPVTR offset is outside platform limits");
        const auto n = ::pread(fd, dst + done, bytes - done, static_cast<off_t>(absolute));
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) throw std::runtime_error("short read from datapump.dpvtr");
        done += static_cast<std::size_t>(n);
    }
}
void write_all(int fd, const void* data, std::size_t bytes) {
    const auto* src = static_cast<const std::byte*>(data);
    std::size_t done = 0;
    while (done < bytes) {
        const auto n = ::write(fd, src + done, bytes - done);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) throw std::runtime_error("cannot write datapump.dpvtr");
        done += static_cast<std::size_t>(n);
    }
}
int open_archive_at(int dirfd) {
    const int fd = ::openat(dirfd, library_name, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) {
        if (errno == ENOENT) return -1;
        throw std::runtime_error("cannot open datapump.dpvtr safely");
    }
    struct stat st{};
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 0 ||
        static_cast<std::uint64_t>(st.st_size) > max_archive_bytes) {
        ::close(fd);
        throw std::runtime_error("invalid or oversized datapump.dpvtr");
    }
    return fd;
}
#endif

struct Chunk {
    std::uint32_t samples{};
    std::uint32_t length{};
    std::uint64_t offset{};
};
struct StoredClip { Clip clip; std::vector<Chunk> chunks; };
struct ParsedFile {
    std::vector<StoredClip> clips;
    std::uint64_t payload_start{};
    std::uint64_t file_size{};
};
void validate_clip_fields(const Clip& c) {
    validate_entry(c.entry);
    if (!std::isfinite(c.utc) || c.utc<0 || c.utc>=1e12 || !std::isfinite(c.noise_rms) || c.noise_rms<0 || c.noise_rms>1 ||
        c.if_hz<0 || c.if_hz>24000 || c.low_offset_hz < -c.if_hz || c.high_offset_hz > 24000-c.if_hz ||
        c.low_offset_hz>=c.high_offset_hz)
        throw std::runtime_error("invalid DPVTR clip metadata");
}

#if defined(__linux__)
ParsedFile parse_file(int fd) {
    ParsedFile parsed;
    if (fd < 0) return parsed;
    struct stat st{};
    if (::fstat(fd, &st) != 0 || st.st_size < 0) throw std::runtime_error("cannot stat datapump.dpvtr");
    parsed.file_size = static_cast<std::uint64_t>(st.st_size);
    if (parsed.file_size > max_archive_bytes) throw std::runtime_error("DPVTR archive limit exceeded");

    std::string prefix;
    prefix.reserve(4096);
    std::array<char,4096> block{};
    std::uint64_t cursor = 0;
    std::size_t found = std::string::npos;
    while (found == std::string::npos) {
        if (prefix.size() >= max_csv_bytes + marker.size()) throw std::runtime_error("DPVTR CSV exceeds size limit");
        const auto take = std::min<std::uint64_t>(block.size(), parsed.file_size - cursor);
        if (take == 0) throw std::runtime_error("DPVTR index marker is missing");
        read_exact(fd, block.data(), static_cast<std::size_t>(take), cursor);
        prefix.append(block.data(), static_cast<std::size_t>(take));
        cursor += take;
        found = prefix.find(marker,cursor>take+marker.size()?cursor-take-marker.size():0);
    }
    const auto csv_end = found + 2;
    const auto index_start = found + marker.size();
    const auto csv = std::string_view(prefix).substr(0, csv_end - 1);
    const auto entries = parse_csv(csv);
    std::size_t local = index_start;
    auto read_index = [&](std::size_t n) {
        if (local > prefix.size() || prefix.size() - local < n) {
            const auto absolute = static_cast<std::uint64_t>(local);
            if (absolute + n > parsed.file_size) throw std::runtime_error("truncated DPVTR index");
            std::vector<std::byte> b(n);
            read_exact(fd,b.data(),n,absolute);
            local += n;
            return b;
        }
        std::vector<std::byte> b(n);
        std::memcpy(b.data(),prefix.data()+local,n);
        local += n;
        return b;
    };
    // Always continue from the marker end. The prefix may contain some payload,
    // but no byte of an index field is consumed twice.
    local = index_start;
    auto read_u32 = [&]() {
        auto b=read_index(4); std::size_t p=0; return get<std::uint32_t>(b,p);
    };
    const auto count = read_u32();
    if (count != entries.size() || count > max_clips) throw std::runtime_error("DPVTR CSV/index count mismatch");
    parsed.clips.reserve(count);
    std::uint64_t total_chunks=0;
    for (std::uint32_t i=0; i<count; ++i) {
        const auto record = read_index(60);
        std::size_t p=0;
        StoredClip stored;
        auto& c=stored.clip;
        c.entry={get<std::int64_t>(record,p),get<std::int64_t>(record,p),get<std::int64_t>(record,p)};
        validate_entry(c.entry);
        if (c.entry.frequency_hz!=entries[i].frequency_hz || c.entry.low_hz!=entries[i].low_hz || c.entry.high_hz!=entries[i].high_hz)
            throw std::runtime_error("DPVTR CSV does not match index");
        c.utc=get_double(record,p); c.if_hz=get<std::int32_t>(record,p);
        c.low_offset_hz=get<std::int32_t>(record,p); c.high_offset_hz=get<std::int32_t>(record,p);
        c.noise_rms=get_float(record,p); c.samples=get<std::uint64_t>(record,p);
        const auto chunk_count=get<std::uint32_t>(record,p);
        validate_clip_fields(c);
        if (c.samples==0 || c.samples>max_clip_samples || chunk_count==0 ||
            chunk_count>86'400 || total_chunks+chunk_count>max_chunks)
            throw std::runtime_error("invalid DPVTR clip index");
        total_chunks+=chunk_count;
        stored.chunks.reserve(chunk_count);
        std::uint64_t sum=0;
        for (std::uint32_t j=0; j<chunk_count; ++j) {
            const auto b=read_index(16); std::size_t q=0;
            Chunk chunk{get<std::uint32_t>(b,q),get<std::uint32_t>(b,q),get<std::uint64_t>(b,q)};
            if (chunk.samples==0 || chunk.samples>chunk_samples || chunk.length==0 || chunk.length>1024*1024)
                throw std::runtime_error("invalid DPVTR FLAC block index");
            if (j+1<chunk_count && chunk.samples!=chunk_samples)
                throw std::runtime_error("short interior DPVTR block");
            if (chunk.offset>parsed.file_size || chunk.length>parsed.file_size-chunk.offset)
                throw std::runtime_error("DPVTR FLAC block points outside file");
            sum+=chunk.samples;
            stored.chunks.push_back(chunk);
        }
        if (sum!=c.samples) throw std::runtime_error("DPVTR indexed sample count mismatch");
        parsed.clips.push_back(std::move(stored));
    }
    parsed.payload_start=static_cast<std::uint64_t>(local);
    if (parsed.payload_start>parsed.file_size) throw std::runtime_error("DPVTR index exceeds file");
    auto expected=parsed.payload_start;
    for (const auto& clip : parsed.clips) for (const auto& chunk : clip.chunks) {
        if (chunk.offset!=expected) throw std::runtime_error("DPVTR FLAC blocks are not contiguous");
        expected+=chunk.length;
    }
    if (expected!=parsed.file_size) throw std::runtime_error("trailing or missing DPVTR payload bytes");
    return parsed;
}
#endif

std::string csv_for(const std::vector<StoredClip>& clips) {
    std::string out(csv_header);
    for (const auto& c : clips) {
        validate_entry(c.clip.entry);
        out += std::to_string(c.clip.entry.frequency_hz) + ',' + std::to_string(c.clip.entry.low_hz) + ',' +
               std::to_string(c.clip.entry.high_hz) + '\n';
    }
    out += '\n';
    if (out.size()>max_csv_bytes) throw std::runtime_error("DPVTR CSV exceeds size limit");
    return out;
}

std::vector<std::byte> make_index(const std::vector<StoredClip>& clips, std::uint64_t payload_start) {
    if (clips.size()>max_clips) throw std::runtime_error("too many DPVTR clips");
    std::vector<std::byte> out;
    put(out,static_cast<std::uint32_t>(clips.size()));
    std::uint64_t next=payload_start;
    std::uint64_t total_chunks=0;
    for (const auto& s : clips) {
        const auto& c=s.clip;
        validate_clip_fields(c);
        if (c.samples==0 || c.samples>max_clip_samples || s.chunks.empty() || s.chunks.size()>86'400 ||
            total_chunks+s.chunks.size()>max_chunks)
            throw std::runtime_error("invalid DPVTR clip metadata");
        total_chunks+=s.chunks.size();
        put(out,c.entry.frequency_hz); put(out,c.entry.low_hz); put(out,c.entry.high_hz);
        put_double(out,c.utc); put(out,static_cast<std::int32_t>(c.if_hz));
        put(out,static_cast<std::int32_t>(c.low_offset_hz)); put(out,static_cast<std::int32_t>(c.high_offset_hz));
        put_float(out,c.noise_rms); put(out,c.samples);
        put(out,static_cast<std::uint32_t>(s.chunks.size()));
        std::uint64_t sample_sum=0;
        for (const auto& chunk:s.chunks) {
            if (chunk.samples==0 || chunk.samples>chunk_samples || chunk.length==0 || chunk.length>1024*1024)
                throw std::runtime_error("invalid DPVTR FLAC block");
            put(out,chunk.samples); put(out,chunk.length); put(out,next);
            next+=chunk.length; sample_sum+=chunk.samples;
        }
        if (sample_sum!=c.samples) throw std::runtime_error("DPVTR chunk sample count mismatch");
    }
    if(out.size()>max_index_bytes) throw std::runtime_error("DPVTR index exceeds size limit");
    return out;
}

#if defined(__linux__)
void check_cancelled(std::stop_token token) {
    if(token.stop_requested())throw std::runtime_error("Recording cancelled before commit");
}
struct LockedDirectory {
    int fd{-1};
    explicit LockedDirectory(const std::filesystem::path& path,std::stop_token token) {
        fd=::open(path.c_str(),O_RDONLY|O_CLOEXEC|O_DIRECTORY);
        if(fd<0) throw std::runtime_error("cannot open executable directory for DPVTR");
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(3);
        while(::flock(fd,LOCK_EX|LOCK_NB)!=0) {
            if((errno==EINTR||errno==EWOULDBLOCK)&&!token.stop_requested()&&
               std::chrono::steady_clock::now()<deadline) {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                continue;
            }
            ::close(fd); fd=-1; throw std::runtime_error("cannot lock executable directory for DPVTR");
        }
    }
    ~LockedDirectory(){ if(fd>=0){::flock(fd,LOCK_UN);::close(fd);} }
};

void copy_range(int source,int destination,std::uint64_t start,std::uint64_t length,std::stop_token token) {
    std::array<std::byte,64*1024> buf{};
    while(length) {
        check_cancelled(token);
        const auto n=static_cast<std::size_t>(std::min<std::uint64_t>(length,buf.size()));
        read_exact(source,buf.data(),n,start);
        write_all(destination,buf.data(),n);
        start+=n; length-=n;
    }
}

void write_archive(int dirfd,int oldfd,const ParsedFile& old,const std::vector<StoredClip>& clips,
                   std::span<const std::int16_t> new_samples,std::stop_token token) {
    const auto csv=csv_for(clips);
    std::size_t index_size=4;
    std::uint64_t chunks=0;
    for(const auto& c:clips) {
        if(c.chunks.size()>std::numeric_limits<std::size_t>::max()/16) throw std::runtime_error("DPVTR index overflow");
        index_size+=60+c.chunks.size()*16;
        chunks+=c.chunks.size();
    }
    if(chunks>max_chunks || index_size>max_index_bytes) throw std::runtime_error("DPVTR index exceeds limit");
    const std::uint64_t payload_start=csv.size()+magic.size()+index_size;
    std::uint64_t total_size=payload_start;
    for(const auto& c:clips) for(const auto& b:c.chunks) total_size+=b.length;
    if(total_size>max_archive_bytes) throw std::runtime_error("DPVTR archive limit exceeded");
    const auto index=make_index(clips,payload_start);
    if(index.size()!=index_size) throw std::runtime_error("internal DPVTR index size mismatch");

    std::string temp_name;
    int outfd=-1;
    for(unsigned attempt=0;attempt<64 && outfd<0;++attempt) {
        temp_name=".tmp."+std::to_string(::getpid())+'.'+std::to_string(attempt)+".dpvtr";
        outfd=::openat(dirfd,temp_name.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0600);
        if(outfd<0 && errno!=EEXIST) throw std::runtime_error("cannot create private DPVTR temporary file");
    }
    if(outfd<0) throw std::runtime_error("cannot reserve DPVTR temporary file");
    bool committed=false;
    try {
        write_all(outfd,csv.data(),csv.size());
        write_all(outfd,magic.data(),magic.size());
        write_all(outfd,index.data(),index.size());
        if(oldfd>=0) copy_range(oldfd,outfd,old.payload_start,old.file_size-old.payload_start,token);
        for(std::size_t offset=0;offset<new_samples.size();offset+=chunk_samples) {
            check_cancelled(token);
            const auto n=std::min(chunk_samples,new_samples.size()-offset);
            const auto block=encode_flac(new_samples.subspan(offset,n));
            if(block.size()!=clips.back().chunks[offset/chunk_samples].length)
                throw std::runtime_error("FLAC output changed between bounded DPVTR passes");
            write_all(outfd,block.data(),block.size());
        }
        if(::fsync(outfd)!=0) throw std::runtime_error("cannot flush datapump.dpvtr");
        if(::close(outfd)!=0) { outfd=-1; throw std::runtime_error("cannot close datapump.dpvtr"); }
        outfd=-1;
        struct stat existing{};
        const int stat_result=::fstatat(dirfd,library_name,&existing,AT_SYMLINK_NOFOLLOW);
        if(stat_result==0 && !S_ISREG(existing.st_mode))
            throw std::runtime_error("refusing non-regular datapump.dpvtr destination");
        if(stat_result!=0 && errno!=ENOENT) throw std::runtime_error("cannot inspect datapump.dpvtr destination");
        check_cancelled(token);
        if(::renameat(dirfd,temp_name.c_str(),dirfd,library_name)!=0) throw std::runtime_error("cannot commit datapump.dpvtr");
        committed=true;
        if(::fsync(dirfd)!=0) throw std::runtime_error("cannot flush executable directory after DPVTR commit");
    } catch(...) {
        if(outfd>=0) ::close(outfd);
        if(!committed) ::unlinkat(dirfd,temp_name.c_str(),0);
        throw;
    }
}
#endif
} // namespace

std::vector<Entry> parse_csv(std::string_view csv) {
    if(csv.size()>max_csv_bytes) throw std::runtime_error("DPVTR CSV exceeds size limit");
    std::size_t pos{};
    if(csv.starts_with("frequency_hz,low_hz,high_hz\r\n")) pos=csv_header.size()+1;
    else if(csv.starts_with(csv_header)) pos=csv_header.size();
    else throw std::runtime_error("DPVTR CSV header must be frequency_hz,low_hz,high_hz");
    std::vector<Entry> entries;
    while(pos<csv.size()) {
        const auto end=csv.find('\n',pos);
        const auto line_end=end==std::string_view::npos?csv.size():end;
        auto line=csv.substr(pos,line_end-pos);
        if(!line.empty() && line.back()=='\r') line.remove_suffix(1);
        if(line.empty()) {
            for(std::size_t tail=end==std::string_view::npos?csv.size():end+1;tail<csv.size();++tail)
                if(csv[tail]!='\r' && csv[tail]!='\n' && csv[tail]!=' ' && csv[tail]!='\t')
                    throw std::runtime_error("DPVTR CSV has data after a blank line");
            break;
        }
        Entry e;
        std::array<std::int64_t*,3> fields{&e.frequency_hz,&e.low_hz,&e.high_hz};
        std::size_t p=0;
        for(std::size_t i=0;i<3;++i) {
            const auto q=line.find(',',p);
            if((i<2 && q==std::string_view::npos)||(i==2 && q!=std::string_view::npos))
                throw std::runtime_error("DPVTR CSV row must have three integer fields");
            const auto stop=q==std::string_view::npos?line.size():q;
            const auto [ptr,ec]=std::from_chars(line.data()+p,line.data()+stop,*fields[i]);
            if(ec!=std::errc{} || ptr!=line.data()+stop) throw std::runtime_error("invalid integer in DPVTR CSV");
            p=stop+1;
        }
        validate_entry(e);
        entries.push_back(e);
        if(entries.size()>max_clips) throw std::runtime_error("too many DPVTR CSV rows");
        pos=end==std::string_view::npos?csv.size():end+1;
    }
    return entries;
}

struct Archive::Impl {
#if defined(__linux__)
    // Up to two one-second chunks per station span a block and its FIR
    // history. A stable descriptor and an absolute offset identify a chunk.
    struct Decoded {std::uint64_t offset;std::vector<std::int16_t> samples;};
    std::list<Decoded> cache;
    std::mutex cache_mutex;
    const std::vector<std::int16_t>& decoded(const Chunk& chunk) {
        auto hit=std::find_if(cache.begin(),cache.end(),[&](const auto& item) {
            return item.offset==chunk.offset;
        });
        if(hit!=cache.end())cache.splice(cache.begin(),cache,hit);
        else {
            std::vector<std::byte> encoded(chunk.length);
            read_exact(fd,encoded.data(),encoded.size(),chunk.offset);
            cache.push_front({chunk.offset,decode_flac(encoded,chunk.samples)});
            if(cache.size()>16)cache.pop_back();
        }
        return cache.front().samples;
    }
    std::filesystem::path directory{executable_directory()};
    int dirfd{-1};
    int fd{-1};
    std::vector<StoredClip> stored;
    std::vector<Clip> public_clips;
    std::uint64_t payload_start{};
    std::uint64_t file_size{};
    Impl() {
        dirfd=::open(directory.c_str(),O_RDONLY|O_CLOEXEC|O_DIRECTORY);
        if(dirfd<0) throw std::runtime_error("cannot open executable directory for DPVTR");
        try { fd=open_archive_at(dirfd); auto parsed=parse_file(fd); stored=std::move(parsed.clips); payload_start=parsed.payload_start; file_size=parsed.file_size; refresh(); }
        catch(...) { if(fd>=0)::close(fd); ::close(dirfd); fd=-1; dirfd=-1; throw; }
    }
    ~Impl(){ if(fd>=0)::close(fd); if(dirfd>=0)::close(dirfd); }
    void refresh(){ public_clips.clear(); public_clips.reserve(stored.size()); for(const auto& c:stored)public_clips.push_back(c.clip); }
#else
    Impl(){ throw std::runtime_error("DPVTR executable-relative access is unavailable on this platform"); }
    std::vector<StoredClip> stored;
    std::vector<Clip> public_clips;
#endif
};

Archive::Archive():impl_(std::make_unique<Impl>()){}
Archive::~Archive()=default;
Archive::Archive(Archive&&) noexcept=default;
Archive& Archive::operator=(Archive&&) noexcept=default;
const std::vector<Clip>& Archive::clips() const { static const std::vector<Clip> empty; return impl_?impl_->public_clips:empty; }

std::vector<std::int16_t> Archive::read(std::size_t index,std::uint64_t offset,std::size_t count) const {
    if(!impl_ || index>=impl_->stored.size()) throw std::out_of_range("DPVTR clip index");
    const auto& clip=impl_->stored[index].clip;
    if(offset>clip.samples) throw std::out_of_range("DPVTR sample offset");
    count=static_cast<std::size_t>(std::min<std::uint64_t>(count,clip.samples-offset));
    std::vector<std::int16_t> out; out.reserve(count);
#if defined(__linux__)
    const auto start=static_cast<std::size_t>(offset/chunk_samples);
    std::uint64_t base=start*chunk_samples;
    for(const auto& chunk:std::span(impl_->stored[index].chunks).subspan(start)) {
        const auto end=base+chunk.samples;
        if(end<=offset){base=end;continue;}
        if(base>=offset+count) break;
        std::lock_guard guard(impl_->cache_mutex);
        const auto& decoded=impl_->decoded(chunk);
        const auto first=static_cast<std::size_t>(offset>base?offset-base:0);
        const auto last=static_cast<std::size_t>(std::min<std::uint64_t>(chunk.samples,offset+count-base));
        out.insert(out.end(),decoded.begin()+static_cast<std::ptrdiff_t>(first),decoded.begin()+static_cast<std::ptrdiff_t>(last));
        base=end;
    }
#endif
    if(out.size()!=count) throw std::runtime_error("DPVTR read did not cover requested samples");
    return out;
}

void Archive::append(Clip clip,std::span<const std::int16_t> samples,std::stop_token token) {
    if(!impl_) throw std::runtime_error("moved-from DPVTR archive");
    validate_clip_fields(clip);
    if(samples.empty() || samples.size()>max_clip_samples) throw std::runtime_error("DPVTR recording length outside limits");
    clip.samples=samples.size();
    StoredClip added; added.clip=clip;
    for(std::size_t offset=0;offset<samples.size();offset+=chunk_samples) {
        if(token.stop_requested())throw std::runtime_error("Recording cancelled before encoding");
        const auto n=std::min(chunk_samples,samples.size()-offset);
        const auto encoded=encode_flac(samples.subspan(offset,n));
        if(encoded.empty() || encoded.size()>1024*1024) throw std::runtime_error("encoded DPVTR FLAC block exceeds limit");
        added.chunks.push_back({static_cast<std::uint32_t>(n),static_cast<std::uint32_t>(encoded.size()),0});
    }
#if defined(__linux__)
    LockedDirectory lock(impl_->directory,token);
    ScopedFd latest(open_archive_at(lock.fd));
    ParsedFile current=parse_file(latest.fd);
    auto next=std::move(current.clips);
    if(next.size()>=max_clips) throw std::runtime_error("too many DPVTR clips");
    next.push_back(added);
    write_archive(lock.fd,latest.fd,current,next,samples,token);
    ScopedFd replacement(open_archive_at(impl_->dirfd));
    if(replacement.fd<0) throw std::runtime_error("DPVTR replacement disappeared after commit");
    if(impl_->fd>=0)::close(impl_->fd);
    impl_->fd=replacement.release();
    impl_->cache.clear();
    const auto parsed=parse_file(impl_->fd);
    impl_->stored=parsed.clips; impl_->payload_start=parsed.payload_start; impl_->file_size=parsed.file_size;
    impl_->refresh();
#else
    throw std::runtime_error("DPVTR writes are unavailable on this platform");
#endif
}
} // namespace datapump::virtual_radio
