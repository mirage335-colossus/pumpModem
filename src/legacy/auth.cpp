#include "datapump/legacy/auth.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <span>
#include <stdexcept>
#include <system_error>
#include <tuple>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <sddl.h>
#else
#include <fcntl.h>
#ifndef __EMSCRIPTEN__
#include <sys/file.h>
#endif
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace datapump::legacy::auth {
namespace {
namespace fs=std::filesystem;
constexpr std::size_t key_limit=512,edge_limit=4096,replay_limit=1024;
constexpr std::string_view suffix=".SQIsign-I--v3.0_2026";
constexpr std::string_view domain="DataPump Legacy authentication SQIsign-I--v3.0_2026\n";
constexpr std::string_view state_name=".legacy-trust-v1";
#ifndef __EMSCRIPTEN__
constexpr std::string_view lock_name=".legacy-lock-v1";
#endif
[[noreturn]] void fail(std::string_view text) {throw std::runtime_error(std::string(text));}
bool letter(char c) {return (c>='A'&&c<='Z')||(c>='a'&&c<='z');}
bool digit(char c) {return c>='0'&&c<='9';}
void erase_text(std::string& text) noexcept {
    volatile char* data=text.data();
    for(std::size_t i=0;i<text.size();++i)data[i]=0;
}
struct FileText {
    std::string value;
    ~FileText(){erase_text(value);}
};
std::string hex(std::span<const unsigned char> bytes) {
    constexpr char alphabet[]="0123456789abcdef";
    std::string out;out.reserve(bytes.size()*2);
    for(auto b:bytes) {out+=alphabet[b>>4];out+=alphabet[b&15];}
    return out;
}
std::string hex(std::string_view text) {return hex({reinterpret_cast<const unsigned char*>(text.data()),text.size()});}
unsigned nibble(char c) {
    if(digit(c))return static_cast<unsigned>(c-'0');
    if(c>='a'&&c<='f')return static_cast<unsigned>(c-'a'+10);
    fail("Legacy key or signed message has invalid hexadecimal data");
}
std::string unhex(std::string_view text,std::size_t limit) {
    if(text.size()%2||text.size()/2>limit)fail("Legacy key or signed message exceeds its field limit");
    std::string out;out.reserve(text.size()/2);
    for(std::size_t i=0;i<text.size();i+=2)out+=static_cast<char>((nibble(text[i])<<4)|nibble(text[i+1]));
    return out;
}
template<std::size_t N>std::array<unsigned char,N> bytes(std::string_view text) {
    if(text.size()!=2*N)fail("Legacy SQIsign field has the wrong size");
    std::array<unsigned char,N> out{};
    for(std::size_t i=0;i<N;++i)out[i]=static_cast<unsigned char>((nibble(text[2*i])<<4)|nibble(text[2*i+1]));
    return out;
}
bool fingerprint_ok(std::string_view id) {
    return id.size()==64&&std::all_of(id.begin(),id.end(),[](char c){return digit(c)||(c>='a'&&c<='f');});
}
std::vector<std::string_view> split(std::string_view text,char separator,std::size_t maximum) {
    std::vector<std::string_view> out;
    for(;;) {
        if(out.size()==maximum)fail("Legacy record has too many fields");
        const auto at=text.find(separator);out.push_back(text.substr(0,at));
        if(at==std::string_view::npos)break;
        text.remove_prefix(at+1);
    }
    return out;
}
void validate_date(std::string_view date) {
    if(date.size()!=10||date[4]!='-'||date[7]!='-')fail("Legacy key date must use YYYY-MM-DD");
    for(std::size_t i=0;i<date.size();++i)if(i!=4&&i!=7&&!digit(date[i]))fail("Legacy key date must use YYYY-MM-DD");
    const auto number=[](std::string_view s){unsigned out=0;for(auto c:s)out=out*10+static_cast<unsigned>(c-'0');return out;};
    const std::chrono::year_month_day ymd{std::chrono::year{static_cast<int>(number(date.substr(0,4)))},
        std::chrono::month{number(date.substr(5,2))},std::chrono::day{number(date.substr(8,2))}};
    if(!ymd.ok()||static_cast<int>(ymd.year())<1900)fail("Legacy key date is invalid");
}
std::string today() {
    const std::chrono::year_month_day ymd{std::chrono::floor<std::chrono::days>(std::chrono::system_clock::now())};
    char out[32];std::snprintf(out,sizeof out,"%04d-%02u-%02u",static_cast<int>(ymd.year()),static_cast<unsigned>(ymd.month()),static_cast<unsigned>(ymd.day()));
    return out;
}
std::string encode_call(std::string_view call) {
    std::string out;for(char c:call)if(c=='/')out+="%2F";else out+=c;return out;
}
std::string decode_call(std::string_view call) {
    std::string out;
    for(std::size_t i=0;i<call.size();++i) {
        if(call[i]=='%') {if(call.substr(i,3)!="%2F")fail("Legacy callsign filename has an invalid escape");out+='/';i+=2;}
        else out+=call[i];
    }
    if(normalize_callsign(out)!=out)fail("Legacy callsign filename must use uppercase letters");
    return out;
}
struct Name {std::string callsign,date;bool private_key=false;};
Name parse_name(std::string_view name) {
    if(name.empty()||name.size()>180||name.find_first_of("/\\\0",0,3)!=std::string_view::npos||name=="."||name=="..")fail("Invalid Legacy key short filename");
    Name out;
    const auto tail=name.ends_with(".pub")?std::string_view(".pub"):name.ends_with(".key")?std::string_view(".key"):std::string_view{};
    if(tail.empty())fail("Legacy keys require the SQIsign-I--v3.0_2026.key or .pub suffix");
    out.private_key=tail==".key";name.remove_suffix(tail.size());
    if(!name.ends_with(suffix))fail("This key belongs to another modem or authentication scheme");
    name.remove_suffix(suffix.size());
    if(name.size()<12||name[name.size()-11]!='-')fail("Legacy key filename is missing its callsign or date");
    out.date=std::string(name.substr(name.size()-10));validate_date(out.date);name.remove_suffix(11);
    const auto separator=name.rfind('-');
    if(separator!=std::string_view::npos) {
        const auto prefix=name.substr(0,separator+1);
        if(prefix.size()>80||!std::all_of(prefix.begin(),prefix.end(),[](char c){return letter(c)||digit(c)||c=='-'||c=='_';}))fail("Legacy public key prefix contains invalid characters");
        name.remove_prefix(separator+1);
    }
    out.callsign=decode_call(name);return out;
}
std::string random_nonce() {
    auto seed=sqi::generate();const auto out=hex(std::span<const unsigned char>(seed).first(16));sqi::erase(seed);return out;
}
bool path_exists(const fs::path& path) {return fs::symlink_status(path).type()!=fs::file_type::not_found;}
void check_regular(const fs::path& path) {if(!fs::is_regular_file(fs::symlink_status(path)))fail("Legacy keys and trust records must be regular files, never symlinks");}
std::string read(const fs::path& path,std::size_t limit) {
#ifdef _WIN32
    const auto handle=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(handle==INVALID_HANDLE_VALUE)fail("Cannot open Legacy key or trust record");
    struct Close {HANDLE h;~Close(){CloseHandle(h);}} close{handle};
    BY_HANDLE_FILE_INFORMATION info{};
    if(!GetFileInformationByHandle(handle,&info)||(info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY))||info.nFileSizeHigh||info.nFileSizeLow>limit)fail("Legacy key or trust record is not a bounded regular file");
    std::string out(info.nFileSizeLow,'\0');DWORD count=0;
    if(!ReadFile(handle,out.data(),static_cast<DWORD>(out.size()),&count,nullptr)||count!=out.size())fail("Cannot read Legacy key or trust record");
    return out;
#else
    const int fd=::open(path.c_str(),O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
    if(fd<0)fail("Cannot open Legacy key or trust record");
    struct Close {int fd;~Close(){::close(fd);}} close{fd};
    struct stat info{};
    if(::fstat(fd,&info)||!S_ISREG(info.st_mode)||info.st_size<0||static_cast<std::uintmax_t>(info.st_size)>limit)fail("Legacy key or trust record is not a bounded regular file");
    std::string out(static_cast<std::size_t>(info.st_size),'\0');std::size_t at=0;
    while(at<out.size()) {const auto n=::read(fd,out.data()+at,out.size()-at);if(n<=0)fail("Cannot read Legacy key or trust record");at+=static_cast<std::size_t>(n);}
    char extra;if(::read(fd,&extra,1)!=0)fail("Legacy key or trust record changed while reading");
    return out;
#endif
}
void create(const fs::path& path,std::string_view data) {
#ifdef _WIN32
    PSECURITY_DESCRIPTOR descriptor=nullptr;
    if(!ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P(A;;FA;;;OW)",SDDL_REVISION_1,&descriptor,nullptr))
        fail("Cannot construct owner-only Legacy key permissions");
    SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES),descriptor,FALSE};
    const auto handle=CreateFileW(path.c_str(),GENERIC_WRITE,0,&attributes,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    LocalFree(descriptor);
    if(handle==INVALID_HANDLE_VALUE)fail("Cannot create Legacy key file without replacing an existing file");
    bool success=false;
    try {DWORD n=0;if(!WriteFile(handle,data.data(),static_cast<DWORD>(data.size()),&n,nullptr)||n!=data.size()||!FlushFileBuffers(handle))fail("Cannot write Legacy key file");success=true;}
    catch(...) {CloseHandle(handle);DeleteFileW(path.c_str());throw;}
    CloseHandle(handle);(void)success;
#else
    const int fd=::open(path.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0600);
    if(fd<0)fail("Cannot create Legacy key file without replacing an existing file");
    try {std::size_t at=0;while(at<data.size()) {const auto n=::write(fd,data.data()+at,data.size()-at);if(n<=0)fail("Cannot write Legacy key file");at+=static_cast<std::size_t>(n);}if(::fsync(fd))fail("Cannot flush Legacy key file");}
    catch(...) {::close(fd);::unlink(path.c_str());throw;}
    ::close(fd);
#endif
}
void replace(const fs::path& from,const fs::path& to) {
    if(path_exists(to))check_regular(to);
#ifdef _WIN32
    if(!MoveFileExW(from.c_str(),to.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))fail("Cannot save Legacy trust state");
#else
    fs::rename(from,to);
#endif
}
// The lock inode stays in place. OS ownership releases on close or process
// exit, so a crashed instance cannot leave a persistent busy condition.
class DirectoryLock {
public:
    explicit DirectoryLock(const fs::path& directory) {
#ifdef _WIN32
        handle_=CreateFileW((directory/lock_name).c_str(),GENERIC_READ|GENERIC_WRITE,
            FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_ALWAYS,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        BY_HANDLE_FILE_INFORMATION info{};
        if(handle_==INVALID_HANDLE_VALUE||!GetFileInformationByHandle(handle_,&info)||
           (info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY))) {
            if(handle_!=INVALID_HANDLE_VALUE)CloseHandle(handle_);
            handle_=INVALID_HANDLE_VALUE;fail("Cannot lock the Legacy keys directory");
        }
        OVERLAPPED overlap{};
        if(!LockFileEx(handle_,LOCKFILE_EXCLUSIVE_LOCK,0,1,0,&overlap)) {
            CloseHandle(handle_);handle_=INVALID_HANDLE_VALUE;fail("Cannot lock the Legacy keys directory");
        }
#elif !defined(__EMSCRIPTEN__)
        descriptor_=::open((directory/lock_name).c_str(),O_RDWR|O_CREAT|O_CLOEXEC|O_NOFOLLOW,0600);
        struct stat info{};
        if(descriptor_<0||::fstat(descriptor_,&info)||!S_ISREG(info.st_mode)) {
            if(descriptor_>=0)::close(descriptor_);
            descriptor_=-1;fail("Cannot lock the Legacy keys directory");
        }
        while(::flock(descriptor_,LOCK_EX)) {
            if(errno==EINTR)continue;
            ::close(descriptor_);descriptor_=-1;fail("Cannot lock the Legacy keys directory");
        }
#else
        (void)directory;
#endif
    }
    ~DirectoryLock() {
#ifdef _WIN32
        if(handle_!=INVALID_HANDLE_VALUE)CloseHandle(handle_);
#elif !defined(__EMSCRIPTEN__)
        if(descriptor_>=0)::close(descriptor_);
#endif
    }
    DirectoryLock(const DirectoryLock&)=delete;
    DirectoryLock& operator=(const DirectoryLock&)=delete;
private:
#ifdef _WIN32
    HANDLE handle_=INVALID_HANDLE_VALUE;
#elif !defined(__EMSCRIPTEN__)
    int descriptor_=-1;
#endif
};
struct File {
    Name name;sqi::Public key{};std::optional<sqi::Seed> seed;bool received=false;
    ~File(){if(seed)sqi::erase(*seed);}
};
File parse_file(std::string_view content,std::string_view filename) {
    const auto parts=split(content,'\n',10);
    File out;out.name=parse_name(filename);
    const auto count=out.name.private_key?9u:8u;
    if(parts.size()!=count||!parts.back().empty()||parts[0]!="DPLKEY1"||parts[1]!=scheme||parts[2]!=(out.name.private_key?"private":"public")||parts[3]!=out.name.callsign||parts[4]!=out.name.date||(parts[5]!="manual"&&parts[5]!="received"))fail("Not a valid Legacy SQIsign-I--v3.0_2026 key container");
    if(out.name.private_key&&parts[5]!="manual")fail("Received key containers cannot contain a private key");
    out.received=parts[5]=="received";out.key=bytes<83>(parts[6]);
    if(!sqi::valid_public(out.key))fail("Legacy SQIsign public key has an invalid encoding or selector");
    if(out.name.private_key) {out.seed=bytes<48>(parts[7]);if(sqi::derive(*out.seed)!=out.key)fail("Legacy private key does not match its public key");}
    return out;
}
std::string container(const Name& name,const sqi::Public& key,bool received,const sqi::Seed* seed=nullptr) {
    std::string out="DPLKEY1\n"+std::string(scheme)+"\n"+(seed?"private":"public")+"\n"+name.callsign+"\n"+name.date+"\n"+(received?"received":"manual")+"\n"+hex(key)+"\n";
    if(seed)out+=hex(*seed)+"\n";
    return out;
}
struct Wire {
    char kind='T';std::string body,signer,nonce,text,filename;std::optional<sqi::Public> key;sqi::Signature signature{};
};
Wire parse_wire(std::string_view line) {
    if(line.size()>wire_limit||!line.starts_with("DPL1."))fail("Invalid Legacy signed-message prefix or size");
    const auto fields=split(line,'.',8);
    if(fields.size()<6||fields[0]!="DPL1"||(fields[1]!="T"&&fields[1]!="K")||!fingerprint_ok(fields[2])||fields[3].size()!=32)fail("Malformed Legacy signed message");
    (void)bytes<16>(fields[3]);Wire out;out.kind=fields[1][0];out.signer=std::string(fields[2]);out.nonce=std::string(fields[3]);
    if(out.kind=='T') {if(fields.size()!=6)fail("Malformed Legacy signed text");out.text=unhex(fields[4],signed_text_limit);if(out.text.empty()||out.text.find('\0')!=std::string::npos)fail("Invalid Legacy signed text");}
    else {
        if(fields.size()!=7)fail("Malformed Legacy signed public key");
        out.filename=unhex(fields[4],180);
        if(parse_name(out.filename).private_key)fail("Private keys cannot be transmitted");
        out.key=bytes<83>(fields[5]);
        if(!sqi::valid_public(*out.key))fail("Received Legacy SQIsign public key has an invalid encoding or selector");
    }
    out.signature=bytes<200>(fields.back());out.body=std::string(line.substr(0,line.rfind('.')));return out;
}
std::string signed_domain(const Wire& wire) {return std::string(domain)+wire.body;}
}

std::string normalize_callsign(std::string_view value) {
    if(value.size()<3||value.size()>24)fail("Enter an Amateur Radio callsign of 3 to 24 letters, digits, and optional portable slashes");
    std::string out;bool alpha=false,numeric=false,previous_slash=true;
    for(char c:value) {
        if(c=='/') {if(previous_slash)fail("Callsign slashes must separate nonempty letters or digits");previous_slash=true;}
        else {if(!letter(c)&&!digit(c))fail("Amateur Radio callsign accepts letters, digits, and portable slashes only");previous_slash=false;alpha|=letter(c);numeric|=digit(c);if(c>='a'&&c<='z')c=static_cast<char>(c-'a'+'A');}
        out+=c;
    }
    if(previous_slash||!alpha||!numeric)fail("Amateur Radio callsign must contain a letter and digit, with no trailing slash");
    return out;
}
std::string public_filename(std::string_view call,std::string_view date) {validate_date(date);return encode_call(normalize_callsign(call))+"-"+std::string(date)+std::string(suffix)+".pub";}
bool matches_filter(std::string_view name,std::string_view glob) {
    if(glob.size()>180)return false;
    std::size_t i=0,j=0,star=std::string_view::npos,back=0;
    while(i<name.size()) {
        if(j<glob.size()&&(glob[j]=='?'||glob[j]==name[i])) {++i;++j;}
        else if(j<glob.size()&&glob[j]=='*') {star=j++;back=i;}
        else if(star!=std::string_view::npos) {j=star+1;i=++back;}
        else return false;
    }
    while(j<glob.size()&&glob[j]=='*')++j;
    return j==glob.size();
}

struct Keyring::Impl {
    struct Entry {KeyInfo info;sqi::Public key{};bool received=false;};
    mutable std::mutex mutex;fs::path dir;
    std::vector<Entry> entries;std::map<std::string,std::string> private_files;
    std::set<std::string> roots,revoked,accepted;
    std::vector<std::string> endorsements;
    std::deque<std::string> replays;
    // Persisted replay IDs are shared. Presentation history belongs to this
    // receiver, seeded once when the directory opens.
    std::deque<std::string> presented_replays;
    using Stamp=std::tuple<std::string,fs::file_type,std::uintmax_t,fs::file_time_type>;
    std::vector<Stamp> inventory;
    std::optional<std::string> state_snapshot;
    bool incomplete_files=false;
    bool opened=false;
    void require_open() const {if(!opened)fail("Open the Legacy keys directory first");}
    const Entry& entry(std::string_view handle) const {
        const auto named=std::find_if(entries.begin(),entries.end(),[&](const auto& e){return e.info.filename==handle;});
        if(named!=entries.end())return *named;
        const auto id=std::find_if(entries.begin(),entries.end(),[&](const auto& e){return e.info.id==handle;});
        if(id==entries.end())fail("Legacy public key is no longer loaded");
        return *id;
    }
    const Entry* find(std::string_view id) const {const auto i=std::find_if(entries.begin(),entries.end(),[&](const auto& e){return e.info.id==id;});return i==entries.end()?nullptr:&*i;}
    bool verifies(const Wire& w) const {
        const auto* signer=find(w.signer);
        if(signer)return sqi::verify(signer->key,signed_domain(w),w.signature);
        return w.kind=='K'&&w.key&&sqi::fingerprint(*w.key)==w.signer&&sqi::verify(*w.key,signed_domain(w),w.signature);
    }
    bool endorsed(std::string_view signer,std::string_view target) const {
        return std::any_of(endorsements.begin(),endorsements.end(),[&](const auto& line) {
            const auto previous=parse_wire(line);
            return previous.kind=='K'&&previous.key&&previous.signer==signer&&
                sqi::fingerprint(*previous.key)==target&&verifies(previous);
        });
    }
    std::set<std::string> reachable(const std::set<std::string>& excluded={}) const {
        std::set<std::string> out;
        for(const auto& id:roots)if(find(id)&&!revoked.contains(id)&&!excluded.contains(id))out.insert(id);
        for(const auto& [id,file]:private_files) { (void)file;if(find(id)&&!excluded.contains(id))out.insert(id);}
        // Visit each edge at most once. A reverse-ordered chain must not
        // repeat expensive public-key checks for every level of trust.
        std::map<std::string,std::vector<Wire>> edges;
        for(const auto& line:endorsements) {
            auto w=parse_wire(line);
            if(w.kind=='K'&&w.key)edges[w.signer].push_back(std::move(w));
        }
        std::deque<std::string> pending(out.begin(),out.end());
        while(!pending.empty()) {
            auto current=std::move(pending.front());pending.pop_front();
            const auto children=edges.find(current);if(children==edges.end())continue;
            for(const auto& w:children->second) {
                const auto id=sqi::fingerprint(*w.key);
                if(out.contains(id)||revoked.contains(id)||excluded.contains(id)||!find(id)||!verifies(w))continue;
                out.insert(id);pending.push_back(id);
            }
        }
        return out;
    }
    void refresh() {
        accepted=reachable();
        for(auto& e:entries) {e.info.has_private=private_files.contains(e.info.id);e.info.trusted=accepted.contains(e.info.id);}
    }
    void save() {
        require_open();
        std::string text="DPLTRUST1\n";
        for(const auto& id:roots)text+="R "+id+"\n";
        for(const auto& id:revoked)text+="X "+id+"\n";
        for(const auto& line:endorsements)text+="E "+line+"\n";
        for(const auto& replay:replays)text+="S "+replay+"\n";
        if(text.size()>8*1024*1024)fail("Legacy trust state exceeds its bounded storage limit");
        const auto temporary=dir/(std::string(state_name)+"-"+random_nonce()+".tmp");
        create(temporary,text);
        try {replace(temporary,dir/state_name);}
        catch(...) {std::error_code ec;fs::remove(temporary,ec);throw;}
        state_snapshot=std::move(text);
        // Only this state file was written. A non-cooperating manual copy
        // may have added a key since load(), so leave other stamps untouched.
        Stamp stamp{std::string(state_name),fs::file_type::regular,fs::file_size(dir/state_name),fs::last_write_time(dir/state_name)};
        const auto old=std::find_if(inventory.begin(),inventory.end(),[](const auto& item){return std::get<0>(item)==state_name;});
        if(old==inventory.end()) {inventory.push_back(std::move(stamp));std::sort(inventory.begin(),inventory.end());}
        else *old=std::move(stamp);
    }
    std::vector<Stamp> scan() const {
        std::vector<Stamp> result;
        for(const auto& item:fs::directory_iterator(dir)) {
            const auto name=item.path().filename().string();
            if(name!=state_name&&!std::string_view(name).ends_with(std::string(suffix)+".pub")&&
                !std::string_view(name).ends_with(std::string(suffix)+".key"))continue;
            if(result.size()==key_limit*2+1)fail("Legacy keys directory exceeds 512 public/private key pairs");
            const auto status=fs::symlink_status(item.path());
            const bool regular=fs::is_regular_file(status);
            result.emplace_back(name,status.type(),regular?fs::file_size(item.path()):0,
                regular?fs::last_write_time(item.path()):fs::file_time_type{});
        }
        std::sort(result.begin(),result.end());return result;
    }
    std::optional<std::string> current_state() const {
        if(path_exists(dir/state_name))return read(dir/state_name,8*1024*1024);
        return std::nullopt;
    }
    bool changed() const {
        // State replacement can retain a coarse filesystem timestamp and size.
        // Compare its exact bounded contents before reusing parsed trust state.
        return scan()!=inventory||current_state()!=state_snapshot;
    }
    void load_current(bool tolerate_incomplete=false) {
        if((!tolerate_incomplete&&incomplete_files)||changed())load(tolerate_incomplete);
    }
    void load(bool tolerate_incomplete=false) {
        require_open();std::vector<Entry> next;std::map<std::string,std::string> privates;
        std::set<std::string> new_roots,new_revoked;std::vector<std::string> new_endorsements;std::deque<std::string> new_replays;
        const auto current_inventory=scan();
        bool skipped=false;
        std::size_t eligible=0;
        for(const auto& item:fs::directory_iterator(dir)) {
            const auto name=item.path().filename().string();
            if(!std::string_view(name).ends_with(std::string(suffix)+".pub")&&!std::string_view(name).ends_with(std::string(suffix)+".key"))continue;
            if(++eligible>key_limit*2)fail("Legacy keys directory exceeds 512 public/private key pairs");
            std::optional<File> parsed;
            try {
                FileText contents{read(item.path(),4096)};
                parsed.emplace(parse_file(contents.value,name));
            } catch(const std::exception&) {if(!tolerate_incomplete)throw;skipped=true;}
            if(!parsed)continue;
            const auto& file=*parsed;const auto id=sqi::fingerprint(file.key);
            if(file.name.private_key) {
                if(privates.contains(id))fail("Duplicate Legacy private-key aliases require operator cleanup");
                privates[id]=name;
            } else {
                next.push_back({{id,name,file.name.callsign,false,false},file.key,file.received});
                if(!file.received)new_roots.insert(id);
            }
        }
        std::sort(next.begin(),next.end(),[](const auto& a,const auto& b){return a.info.filename<b.info.filename;});
        if(next.size()>key_limit)fail("Legacy keys directory exceeds 512 public key files");
        const auto content=current_state();
        if(content) {
            const auto lines=split(*content,'\n',edge_limit+key_limit*4+replay_limit+2);
            if(lines.empty()||lines.front()!="DPLTRUST1"||!lines.back().empty())fail("Invalid Legacy trust state");
            for(std::size_t n=1;n+1<lines.size();++n) {
                const auto line=lines[n];
                if(line.size()<3||line[1]!=' ')fail("Invalid Legacy trust-state record");
                const auto value=line.substr(2);
                if(line[0]=='R'||line[0]=='X') {if(!fingerprint_ok(value))fail("Invalid Legacy trust identity");(line[0]=='R'?new_roots:new_revoked).insert(std::string(value));}
                else if(line[0]=='E') {const auto w=parse_wire(value);if(w.kind!='K'||new_endorsements.size()==edge_limit)fail("Invalid or excessive Legacy endorsements");new_endorsements.emplace_back(value);}
                else if(line[0]=='S') {if(value.size()!=97||value[64]!='.'||!fingerprint_ok(value.substr(0,64)))fail("Invalid Legacy replay record");(void)bytes<16>(value.substr(65));new_replays.emplace_back(value);if(new_replays.size()>replay_limit)fail("Excessive Legacy replay records");}
                else fail("Unknown Legacy trust-state record");
            }
        }
        entries=std::move(next);private_files=std::move(privates);roots=std::move(new_roots);revoked=std::move(new_revoked);endorsements=std::move(new_endorsements);replays=std::move(new_replays);refresh();
        inventory=current_inventory;state_snapshot=content;incomplete_files=skipped;
    }
    sqi::Seed signing_seed(std::string_view signer) const {
        const auto& e=entry(signer);const auto at=private_files.find(e.info.id);
        if(at==private_files.end())fail("A Legacy private key is required to sign");
        FileText contents{read(dir/at->second,4096)};
        const auto file=parse_file(contents.value,at->second);
        if(!file.seed||file.key!=e.key)fail("Legacy private key changed; reload the keys directory");
        return *file.seed;
    }
    std::string sign(std::string_view signer,char kind,std::string payload) {
        require_open();const auto& e=entry(signer);auto seed=signing_seed(signer);
        struct Erase {sqi::Seed& seed;~Erase(){sqi::erase(seed);}} erase{seed};
        const auto body="DPL1."+std::string(1,kind)+"."+e.info.id+"."+random_nonce()+"."+payload;
        return body+"."+hex(sqi::sign(seed,std::string(domain)+body));
    }
    bool paired_private(const std::string& name,const std::string& id) const {
        if(private_files.contains(id))return true;
        auto paired=name;paired.replace(paired.size()-3,3,"key");return path_exists(dir/paired);
    }
    KeyOffer offer(const Wire& w,std::string_view line) const {
        const auto id=sqi::fingerprint(*w.key);const auto* signer=find(w.signer);
        KeyOffer out{std::string(line),id,w.filename,parse_name(w.filename).callsign,w.signer,signer?signer->info.filename:std::string{},false,paired_private(w.filename,id)};
        out.collision=path_exists(dir/w.filename);
        if(out.collision) {
            const auto old=parse_file(read(dir/w.filename,4096),w.filename);
            if(old.key==*w.key)out.collision=false;
            else if(private_files.contains(sqi::fingerprint(old.key)))out.protected_key=true;
        }
        return out;
    }
    fs::path quarantine_dir() {
        const auto path=dir/".quarantine";
        if(!path_exists(path))fs::create_directory(path);
        if(!fs::is_directory(fs::symlink_status(path)))fail("Legacy quarantine must be a real directory, never a symlink");
        return path;
    }
    fs::path move_aside(const fs::path& source) {
        check_regular(source);const auto q=quarantine_dir();auto target=q/source.filename();
        for(unsigned n=1;path_exists(target);++n) {if(n>10000)fail("Legacy quarantine filename collision limit reached");target=q/(source.filename().string()+"."+std::to_string(n));}
        // Hard-link creation refuses an existing destination atomically. Both
        // paths are on the same filesystem, and the original is removed last.
        fs::create_hard_link(source,target);
        try {if(!fs::remove(source))fail("Cannot move Legacy public key to quarantine");}
        catch(...) {std::error_code ec;fs::remove(target,ec);throw;}
        return target;
    }
    KeyInfo import(const Wire& w,std::string_view line,bool allow_overwrite,bool root) {
        auto offered=offer(w,line);
        if(revoked.contains(offered.id))fail("This Legacy public key is quarantined; restore it explicitly before accepting it");
        if(offered.protected_key) {
            const auto present=std::find_if(entries.begin(),entries.end(),[&](const auto& e){return e.info.filename==offered.filename&&e.key==*w.key;});
            if(present==entries.end())fail("A received public key cannot replace any private-key identity or paired filename");
        }
        if(offered.collision&&!allow_overwrite)fail("Replacing an existing Legacy public key requires operator permission");
        const auto old_roots=roots;const auto old_endorsements=endorsements;
        std::optional<fs::path> backup;bool created=false;
        try {
            if(offered.collision)backup=move_aside(dir/offered.filename);
            if(!path_exists(dir/offered.filename)) {
                if(entries.size()==key_limit)fail("Legacy public-key file limit reached");
                create(dir/offered.filename,container(parse_name(offered.filename),*w.key,true));created=true;
            }
            if(root)roots.insert(offered.id);
            if(w.signer!=offered.id&&!endorsed(w.signer,offered.id)) {
                if(endorsements.size()==edge_limit)fail("Legacy endorsement limit reached");
                endorsements.emplace_back(line);
            }
            save();load();return entry(offered.filename).info;
        } catch(...) {
            roots=old_roots;endorsements=old_endorsements;
            std::error_code ec;if(created)fs::remove(dir/offered.filename,ec);
            if(backup&&!path_exists(dir/offered.filename))fs::rename(*backup,dir/offered.filename,ec);
            throw;
        }
    }
    std::vector<std::string> quarantine_ids(std::set<std::string> ids) {
        for(const auto& id:ids)if(private_files.contains(id))fail("A Legacy key with a private key cannot be quarantined");
        const auto survivors=reachable(ids);
        for(const auto& id:accepted)if(!survivors.contains(id)&&!private_files.contains(id))ids.insert(id);
        std::vector<std::pair<fs::path,fs::path>> moved;
        const auto old_roots=roots,old_revoked=revoked;
        try {
            for(const auto& e:entries)if(ids.contains(e.info.id)) {
                // Check again immediately before mutation so a newly added
                // paired private file cannot be displaced by a stale UI list.
                if(paired_private(e.info.filename,e.info.id))fail("A private key now protects this Legacy public key; reload the directory");
                const auto from=dir/e.info.filename;moved.emplace_back(from,move_aside(from));
            }
            for(const auto& id:ids) {roots.erase(id);revoked.insert(id);}
            save();load();
        } catch(...) {
            roots=old_roots;revoked=old_revoked;
            for(auto i=moved.rbegin();i!=moved.rend();++i) {std::error_code ec;if(!path_exists(i->first))fs::rename(i->second,i->first,ec);}
            throw;
        }
        std::vector<std::string> out;for(const auto& pair:moved)out.push_back(pair.first.filename().string());return out;
    }
};

Keyring::Keyring():impl_(std::make_unique<Impl>()){}
Keyring::Keyring(const fs::path& directory):Keyring(){open(directory);}
Keyring::~Keyring()=default;
void Keyring::open(const fs::path& directory) {
    std::lock_guard lock(impl_->mutex);
    if(directory.empty())fail("Choose a Legacy keys directory");
    if(!path_exists(directory))fs::create_directories(directory);
    if(!fs::is_directory(fs::symlink_status(directory)))fail("Legacy keys directory must be a real directory, never a symlink");
    const auto path=fs::canonical(directory);const auto previous=impl_->dir;const auto was_open=impl_->opened;
    impl_->dir=path;impl_->opened=true;
    try {DirectoryLock transaction(impl_->dir);impl_->load();impl_->presented_replays=impl_->replays;}catch(...) {impl_->dir=previous;impl_->opened=was_open;throw;}
}
std::shared_ptr<Keyring> Keyring::discover(const fs::path& directory) {
    if(directory.empty()||!fs::is_directory(fs::symlink_status(directory)))return {};
    auto store=std::make_shared<Keyring>();
    auto& p=*store->impl_;
    p.dir=fs::canonical(directory);p.opened=true;
    // The field may still be edited. Keep this first view private and
    // read-only so a parent directory never acquires a lock file by accident.
    p.load(true);
    if(p.entries.empty()&&p.private_files.empty())return {};
    DirectoryLock transaction(p.dir);
    p.load_current(true);
    if(p.entries.empty()&&p.private_files.empty())return {};
    p.presented_replays=p.replays;
    return store;
}
void Keyring::reload() {
    std::lock_guard lock(impl_->mutex);impl_->require_open();DirectoryLock transaction(impl_->dir);impl_->load();
}
bool Keyring::rescan() {
    std::lock_guard lock(impl_->mutex);auto& p=*impl_;p.require_open();DirectoryLock transaction(p.dir);
    if(!p.changed())return false;
    const auto previous=p.entries;const auto privates=p.private_files;
    p.load(true);
    return privates!=p.private_files||previous.size()!=p.entries.size()||
        !std::equal(previous.begin(),previous.end(),p.entries.begin(),[](const auto& a,const auto& b) {
            return a.info.id==b.info.id&&a.info.filename==b.info.filename&&
                a.info.callsign==b.info.callsign&&a.info.has_private==b.info.has_private&&a.info.trusted==b.info.trusted;
        });
}
fs::path Keyring::directory() const {std::lock_guard lock(impl_->mutex);return impl_->dir;}
std::vector<KeyInfo> Keyring::keys() const {std::lock_guard lock(impl_->mutex);std::vector<KeyInfo> out;for(const auto& e:impl_->entries)out.push_back(e.info);return out;}
std::string Keyring::inferred_callsign() const {
    std::lock_guard lock(impl_->mutex);if(impl_->private_files.size()!=1)return {};
    return parse_name(impl_->private_files.begin()->second).callsign;
}
KeyInfo Keyring::generate(std::string_view callsign,std::string_view date) {
    std::lock_guard lock(impl_->mutex);auto& p=*impl_;p.require_open();DirectoryLock transaction(p.dir);p.load();
    const auto day=date.empty()?today():std::string(date);const auto pub=public_filename(callsign,day);auto priv=pub;priv.replace(priv.size()-3,3,"key");
    if(path_exists(p.dir/pub)||path_exists(p.dir/priv))fail("Legacy keys already exist for this callsign and date; existing keys will be retained");
    if(p.entries.size()==key_limit)fail("Legacy public-key file limit reached");
    auto seed=sqi::generate();struct Erase {sqi::Seed& s;~Erase(){sqi::erase(s);}} erase{seed};
    const auto key=sqi::derive(seed);const auto name=parse_name(pub);
    FileText private_text{container(name,key,false,&seed)};
    create(p.dir/priv,private_text.value);
    try {create(p.dir/pub,container(name,key,false));}
    catch(...) {std::error_code ec;fs::remove(p.dir/priv,ec);throw;}
    p.load();return p.entry(pub).info;
}
std::string Keyring::sign_text(std::string_view signer,std::string_view text) {
    std::lock_guard lock(impl_->mutex);impl_->require_open();DirectoryLock transaction(impl_->dir);impl_->load();
    if(text.empty()||text.size()>signed_text_limit||text.find('\0')!=std::string_view::npos)fail("Signed Legacy text must contain 1 to 8192 non-NUL bytes");
    return impl_->sign(signer,'T',hex(text));
}
std::string Keyring::sign_public_key(std::string_view signer,std::string_view target) {
    std::lock_guard lock(impl_->mutex);impl_->require_open();DirectoryLock transaction(impl_->dir);impl_->load();const auto& e=impl_->entry(target);
    return impl_->sign(signer,'K',hex(e.info.filename)+"."+hex(e.key));
}
ReceiveResult Keyring::receive(std::string_view line,bool receive_keys) {
    std::lock_guard lock(impl_->mutex);auto& p=*impl_;ReceiveResult out;
    out.protocol=line.starts_with("DPL1.");
    if(!out.protocol) {out.text=std::string(line.substr(0,signed_text_limit));return out;}
    try {
        const auto w=parse_wire(line);
        if(w.kind=='K'&&!receive_keys) {
            out.notice="Legacy signed public-key reception is disabled";
            return out;
        }
        // Every transaction starts from the shared directory's latest state.
        // In particular a second process must see quarantines and replay IDs.
        std::optional<DirectoryLock> transaction;
        if(p.opened) {transaction.emplace(p.dir);p.load_current(w.kind=='T');}
        if(w.kind=='K')p.require_open();
        const auto replay=w.signer+"."+w.nonce;
        const bool seen=std::find(p.replays.begin(),p.replays.end(),replay)!=p.replays.end();
        if(!p.verifies(w)) {
            if(seen) {out.duplicate=true;out.notice="Repeated Legacy signed transmission";return out;}
            if(w.kind=='T') {
                out.text=w.text;
                out.notice=p.find(w.signer)?"Signature failed. Showing unauthenticated text.":
                    "Signer key is not loaded. Showing unauthenticated text.";
            } else out.notice="Legacy signature verification failed";
            return out;
        }
        const auto* signer=p.find(w.signer);out.key_id=w.signer;out.key_filename=signer?signer->info.filename:std::string{};
        out.authenticated=p.accepted.contains(w.signer)&&!p.revoked.contains(w.signer);
        const bool presented=std::find(p.presented_replays.begin(),p.presented_replays.end(),replay)!=p.presented_replays.end();
        if(w.kind=='K'?seen:presented) {out.duplicate=true;out.notice="Repeated Legacy signed transmission";return out;}
        if(w.kind=='T') {out.text=w.text;if(!out.authenticated)out.notice="Valid signature from an unaccepted Legacy key";}
        else if(receive_keys) {
            auto offered=p.offer(w,line);
            const auto name=parse_name(offered.filename);
            // Remote endorsements cannot select a local group prefix such
            // as party- without an independent operator decision.
            const bool original_name=offered.filename==public_filename(name.callsign,name.date);
            if(p.revoked.contains(offered.id))out.notice="Quarantined Legacy key announcement ignored";
            else if(out.authenticated&&original_name&&w.signer!=offered.id&&!offered.collision&&!offered.protected_key) {
                p.import(w,line,false,false);out.key_imported=true;out.notice="Signed Legacy public key accepted through a trusted signer";
            } else {out.offer=std::move(offered);out.notice=out.offer->protected_key?"Received Legacy key is protected by a private key":out.offer->collision?"Received Legacy key conflicts with an existing file; approval required":"Review the Legacy public-key fingerprint before accepting";}
        }
        // Persist canonical signer/nonce identities, never randomized signature
        // bytes. SQIsign does not claim strong unforgeability.
        if(!seen) {p.replays.push_back(replay);if(p.replays.size()>replay_limit)p.replays.pop_front();p.save();}
        p.presented_replays.push_back(replay);if(p.presented_replays.size()>replay_limit)p.presented_replays.pop_front();
    } catch(const std::exception& e) {out.authenticated=false;out.notice=e.what();}
    return out;
}
KeyInfo Keyring::approve(const KeyOffer& offer,bool allow_overwrite,bool trust_root) {
    std::lock_guard lock(impl_->mutex);auto& p=*impl_;p.require_open();DirectoryLock transaction(p.dir);p.load();const auto w=parse_wire(offer.wire);
    if(w.kind!='K'||!w.key||!p.verifies(w)||sqi::fingerprint(*w.key)!=offer.id||w.filename!=offer.filename||w.signer!=offer.signer_id)fail("Legacy key offer changed or its signature is no longer valid");
    return p.import(w,offer.wire,allow_overwrite,trust_root);
}
void Keyring::trust(std::string_view handle) {
    std::lock_guard lock(impl_->mutex);auto& p=*impl_;p.require_open();DirectoryLock transaction(p.dir);p.load();const auto id=p.entry(handle).info.id;
    if(p.revoked.contains(id))fail("Restore the quarantined Legacy public key before trusting it");
    const auto roots=p.roots;p.roots.insert(id);try {p.save();p.refresh();}catch(...) {p.roots=roots;throw;}
}
std::vector<std::string> Keyring::quarantine(std::string_view handle) {
    std::lock_guard lock(impl_->mutex);auto& p=*impl_;p.require_open();DirectoryLock transaction(p.dir);p.load();return p.quarantine_ids({p.entry(handle).info.id});
}
std::vector<std::string> Keyring::quarantine_selected(const std::vector<std::string>& fingerprints) {
    if(fingerprints.empty())return {};
    if(fingerprints.size()>key_limit)fail("Too many public keys selected");
    std::lock_guard lock(impl_->mutex);auto& p=*impl_;p.require_open();DirectoryLock transaction(p.dir);p.load();
    std::set<std::string> ids;
    for(const auto& id:fingerprints) {
        if(!fingerprint_ok(id)||!p.find(id))fail("The key selection changed. Reload and confirm again.");
        ids.insert(id);
    }
    return p.quarantine_ids(std::move(ids));
}
std::vector<std::string> Keyring::quarantine_matching(std::string_view glob,bool negate) {
    if(glob.size()>180||glob.find('\0')!=std::string_view::npos)fail("Legacy key filter is too long or contains NUL");
    std::lock_guard lock(impl_->mutex);auto& p=*impl_;p.require_open();DirectoryLock transaction(p.dir);p.load();std::set<std::string> ids;
    for(const auto& e:p.entries)if(!e.info.has_private&&(matches_filter(e.info.filename,glob)!=negate))ids.insert(e.info.id);
    if(ids.empty())return {};
    return p.quarantine_ids(std::move(ids));
}
}
