#include "datapump/legacy/auth.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <charconv>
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
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace datapump::legacy::auth {
namespace {
namespace fs=std::filesystem;
constexpr std::size_t key_limit=512,edge_limit=4096;
constexpr std::string_view suffix=".SQIsign-I--v3.0_2026";
// Distinguish old signatures over random nonces from UTC-bound signatures.
constexpr std::string_view domain="DataPump Legacy authentication SQIsign-I--v3.0_2026 UTC-end-v1\n";
constexpr std::string_view public_suffix=".SQIsign-I--v3.0_2026.pub";
constexpr std::string_view key_prefix="DPL1.K.";
constexpr std::size_t public_bytes=sqi::Public{}.size(),signature_bytes=sqi::Signature{}.size();
// Signer, nonce, short filename, public key and signature in hex, plus dots.
constexpr std::size_t key_wire_limit=key_prefix.size()+64+32+2*180+2*public_bytes+2*signature_bytes+4;
constexpr std::string_view stale_utc="Legacy signed UTC outside the 30-second receive window";
constexpr std::int64_t max_utc=253402300799; // Last second of UTC year 9999.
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
std::span<const std::string_view> split(std::string_view text,char separator,std::span<std::string_view> out) {
    std::size_t count=0;
    for(;;) {
        if(count==out.size())fail("Legacy record has too many fields");
        const auto at=text.find(separator);out[count++]=text.substr(0,at);
        if(at==std::string_view::npos)return out.first(count);
        text.remove_prefix(at+1);
    }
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
std::string timed_nonce(std::chrono::sys_seconds completion) {
    const auto utc=completion.time_since_epoch().count();
    if(utc<=0||utc>max_utc)fail("Invalid Legacy completion time");
    auto seed=sqi::generate();
    for(unsigned n=0;n<8;++n)seed[n]=static_cast<unsigned char>(utc>>(56-8*n));
    const auto out=hex(std::span<const unsigned char>(seed).first(16));sqi::erase(seed);return out;
}
std::chrono::sys_seconds nonce_time(std::string_view nonce) {
    std::int64_t utc=0;
    if(nonce.size()!=32)fail("Missing Legacy signed UTC");
    const auto end=nonce.data()+16;
    const auto parsed=std::from_chars(nonce.data(),end,utc,16);
    if(parsed.ec!=std::errc{}||parsed.ptr!=end||utc<=0||utc>max_utc)
        fail("Invalid Legacy signed UTC");
    return std::chrono::sys_seconds{std::chrono::seconds{utc}};
}
std::string received_name(std::string_view id) {return std::string(id)+std::string(public_suffix);}
bool fingerprint_name(std::string_view name) {
    return name.ends_with(public_suffix)&&fingerprint_ok(name.substr(0,name.size()-public_suffix.size()));
}
bool path_exists(const fs::path& path) {return fs::symlink_status(path).type()!=fs::file_type::not_found;}
void check_regular(const fs::path& path) {if(!fs::is_regular_file(fs::symlink_status(path)))fail("Legacy keys must be regular files, never symlinks");}
std::string read(const fs::path& path,std::size_t limit) {
#ifdef _WIN32
    const auto handle=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(handle==INVALID_HANDLE_VALUE)fail("Cannot open Legacy key");
    struct Close {HANDLE h;~Close(){CloseHandle(h);}} close{handle};
    BY_HANDLE_FILE_INFORMATION info{};
    if(!GetFileInformationByHandle(handle,&info)||(info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY))||info.nFileSizeHigh||info.nFileSizeLow>limit)fail("Legacy key is not a bounded regular file");
    std::string out(info.nFileSizeLow,'\0');DWORD count=0;
    if(!ReadFile(handle,out.data(),static_cast<DWORD>(out.size()),&count,nullptr)||count!=out.size())fail("Cannot read Legacy key");
    return out;
#else
    const int fd=::open(path.c_str(),O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
    if(fd<0)fail("Cannot open Legacy key");
    struct Close {int fd;~Close(){::close(fd);}} close{fd};
    struct stat info{};
    if(::fstat(fd,&info)||!S_ISREG(info.st_mode)||info.st_size<0||static_cast<std::uintmax_t>(info.st_size)>limit)fail("Legacy key is not a bounded regular file");
    std::string out(static_cast<std::size_t>(info.st_size),'\0');std::size_t at=0;
    while(at<out.size()) {const auto n=::read(fd,out.data()+at,out.size()-at);if(n<=0)fail("Cannot read Legacy key");at+=static_cast<std::size_t>(n);}
    char extra;if(::read(fd,&extra,1)!=0)fail("Legacy key changed while reading");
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
struct File {
    Name name;sqi::Public key{};std::optional<sqi::Seed> seed;bool received=false;
    ~File(){if(seed)sqi::erase(*seed);}
};
File read_key_file(const fs::path& path,std::string_view filename) {
    if(fingerprint_name(filename)) {
        // A received key is one fixed hex field. Never try the local
        // credential container parser, even if this file is malformed.
        File out;out.received=true;
        out.key=bytes<public_bytes>(read(path,2*public_bytes));
        if(!sqi::valid_public(out.key)||received_name(sqi::fingerprint(out.key))!=filename)
            fail("Received Legacy public key does not match its fingerprint");
        return out;
    }
    FileText contents{read(path,4096)};
    std::array<std::string_view,9> storage;
    const auto parts=split(contents.value,'\n',storage);
    File out;out.name=parse_name(filename);
    const auto count=out.name.private_key?9u:8u;
    if(parts.size()!=count||!parts.back().empty()||parts[0]!="DPLKEY1"||parts[1]!=scheme||parts[2]!=(out.name.private_key?"private":"public")||parts[3]!=out.name.callsign||parts[4]!=out.name.date||(parts[5]!="manual"&&parts[5]!="received"))fail("Not a valid Legacy SQIsign-I--v3.0_2026 key container");
    if(out.name.private_key&&parts[5]!="manual")fail("Received key containers cannot contain a private key");
    out.received=parts[5]=="received";out.key=bytes<public_bytes>(parts[6]);
    if(!sqi::valid_public(out.key))fail("Legacy SQIsign public key has an invalid encoding or selector");
    if(out.name.private_key) {out.seed=bytes<48>(parts[7]);if(sqi::derive(*out.seed)!=out.key)fail("Legacy private key does not match its public key");}
    return out;
}
std::string local_container(const Name& name,const sqi::Public& key,const sqi::Seed* seed=nullptr) {
    std::string out="DPLKEY1\n"+std::string(scheme)+"\n"+(seed?"private":"public")+"\n"+name.callsign+"\n"+name.date+"\nmanual\n"+hex(key)+"\n";
    if(seed)out+=hex(*seed)+"\n";
    return out;
}
struct Wire {
    char kind='T';
    std::string_view body;
    std::string signer,text,filename,key_id,callsign;
    bool original_name=true;
    std::chrono::sys_seconds completion;
    std::optional<sqi::Public> key;
    sqi::Signature signature{};
};
// The body borrows the caller's exact signed bytes for this verification
// only. Delayed operator review rechecks the immutable original separately.
Wire parse_wire(std::string_view line,std::optional<std::chrono::sys_seconds> received_at) {
    if(!line.starts_with("DPL1.")||line.size()>(line.starts_with(key_prefix)?key_wire_limit:wire_limit))
        fail("Invalid Legacy signed-message prefix or size");
    std::array<std::string_view,7> storage;
    const auto fields=split(line,'.',storage);
    if(fields.size()<6||fields[0]!="DPL1"||(fields[1]!="T"&&fields[1]!="K")||!fingerprint_ok(fields[2])||fields[3].size()!=32)fail("Malformed Legacy signed message");
    Wire out;out.kind=fields[1][0];
    if(fields.size()!=(out.kind=='K'?7u:6u))fail("Malformed Legacy signed record");
    (void)bytes<16>(fields[3]);
    out.completion=nonce_time(fields[3]);
    if(out.kind=='K'&&received_at&&!fresh(out.completion,*received_at))fail(stale_utc);
    out.signer=fields[2];
    out.signature=bytes<signature_bytes>(fields.back());
    out.body=line.substr(0,line.size()-fields.back().size()-1);
    if(out.kind=='T') {
        out.text=unhex(fields[4],signed_text_limit);
        if(out.text.empty()||out.text.find('\0')!=std::string::npos)fail("Invalid Legacy signed text");
    } else {
        out.filename=unhex(fields[4],180);
        const bool by_id=fingerprint_name(out.filename);
        if(!by_id) {
            const auto name=parse_name(out.filename);
            if(name.private_key)fail("Private keys cannot be transmitted");
            out.callsign=name.callsign;
            out.original_name=out.filename==public_filename(name.callsign,name.date);
        }
        out.key=bytes<public_bytes>(fields[5]);
        if(!sqi::valid_public(*out.key))fail("Received Legacy SQIsign public key has an invalid encoding or selector");
        out.key_id=sqi::fingerprint(*out.key);
        if(by_id&&out.filename!=received_name(out.key_id))
            fail("Received Legacy key name does not match its public key");
    }
    return out;
}
std::string signed_domain(const Wire& wire) {return std::string(domain).append(wire.body);}
}

bool fresh(std::chrono::sys_seconds completion,std::chrono::sys_seconds received) noexcept {
    const auto t=completion.time_since_epoch().count();
    const auto r=received.time_since_epoch().count();
    return t>0&&t<=max_utc&&r>=t-30&&r<=t+30;
}
std::chrono::sys_seconds completion_utc(std::string_view canonical) {
    constexpr std::size_t start=7+64+1;
    if(canonical.size()>wire_limit||canonical.size()<=start+32||!canonical.starts_with("DPL1.")||
       canonical[start-1]!='.'||canonical[start+32]!='.')fail("Malformed Legacy signed UTC");
    return nonce_time(canonical.substr(start,32));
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
    struct Entry {
        KeyInfo info;
        sqi::Public key{};
        bool received=false;
        std::string file; // Empty for a session-only admission.
    };
    mutable std::mutex mutex;fs::path dir;
    std::vector<Entry> entries;std::map<std::string,std::string> private_files;
    std::set<std::string> roots,revoked,accepted;
    // Only verified identities are needed to recompute the session graph.
    std::set<std::pair<std::string,std::string>> endorsements;
    std::shared_ptr<KeyOffer::Session> session=std::make_shared<KeyOffer::Session>();
    bool automatic_file_saving=false;
    fs::path destination;
    using Stamp=std::tuple<std::string,fs::file_type,std::uintmax_t,fs::file_time_type>;
    std::vector<Stamp> inventory;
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
        return w.kind=='K'&&w.key&&w.key_id==w.signer&&sqi::verify(*w.key,signed_domain(w),w.signature);
    }
    std::set<std::string> reachable(const std::set<std::string>& excluded={}) const {
        std::set<std::string> out;
        std::deque<std::string> pending;
        const auto admit=[&](const std::string& id) {
            if(!revoked.contains(id)&&!excluded.contains(id)&&out.insert(id).second)
                pending.push_back(id);
        };
        for(const auto& e:entries)
            if(!e.received||roots.contains(e.info.id)||private_files.contains(e.info.id))admit(e.info.id);
        while(!pending.empty()) {
            auto current=std::move(pending.front());pending.pop_front();
            for(auto it=endorsements.lower_bound({current,{}});
                it!=endorsements.end()&&it->first==current;++it)
                if(find(it->second))admit(it->second);
        }
        return out;
    }
    void refresh() {
        accepted=reachable();
        for(auto& e:entries) {e.info.has_private=private_files.contains(e.info.id);e.info.trusted=accepted.contains(e.info.id);}
    }
    std::vector<Stamp> scan() const {
        std::vector<Stamp> result;
        for(const auto& item:fs::directory_iterator(dir)) {
            const auto name=item.path().filename().string();
            if(!std::string_view(name).ends_with(public_suffix)&&
                !std::string_view(name).ends_with(std::string(suffix)+".key"))continue;
            if(result.size()==key_limit*2)fail("Legacy keys directory exceeds 512 public/private key pairs");
            const auto status=fs::symlink_status(item.path());
            const bool regular=fs::is_regular_file(status);
            result.emplace_back(name,status.type(),regular?fs::file_size(item.path()):0,
                regular?fs::last_write_time(item.path()):fs::file_time_type{});
        }
        std::sort(result.begin(),result.end());return result;
    }
    bool changed() const {return scan()!=inventory;}
    void load_current(bool tolerate_incomplete=false) {
        if((!tolerate_incomplete&&incomplete_files)||changed())load(tolerate_incomplete);
    }
    void load(bool tolerate_incomplete=false) {
        require_open();std::vector<Entry> next;std::map<std::string,std::string> privates;
        const auto current_inventory=scan();
        bool skipped=false;
        std::size_t eligible=0;
        for(const auto& item:fs::directory_iterator(dir)) {
            const auto name=item.path().filename().string();
            if(!std::string_view(name).ends_with(std::string(suffix)+".pub")&&!std::string_view(name).ends_with(std::string(suffix)+".key"))continue;
            if(++eligible>key_limit*2)fail("Legacy keys directory exceeds 512 public/private key pairs");
            std::optional<File> parsed;
            const bool by_id=fingerprint_name(name);
            try {
                parsed.emplace(read_key_file(item.path(),name));
            } catch(const std::exception&) {if(!tolerate_incomplete)throw;skipped=true;}
            if(!parsed)continue;
            const auto& file=*parsed;
            // read_key_file already verified the entire fingerprint filename.
            const auto id=by_id?name.substr(0,64):sqi::fingerprint(file.key);
            if(file.name.private_key) {
                if(privates.contains(id))fail("Duplicate Legacy private-key aliases require operator cleanup");
                privates[id]=name;
            } else {
                Entry e{{id,name,file.name.callsign,false,false},file.key,file.received,name};
                // The file has no peer metadata. Preserve a name learned
                // locally only for this session and this exact public key.
                if(by_id) {
                    if(const auto* previous=find(id);previous&&previous->received)
                        e.info=previous->info;
                }
                next.push_back(std::move(e));
            }
        }
        // A refresh must not drop volatile keys or resurrect removed files.
        for(const auto& e:entries)if(e.file.empty()) {
            if(std::ranges::any_of(next,[&](const auto& disk){return disk.info.id==e.info.id;}))continue;
            if(std::ranges::any_of(next,[&](const auto& disk){return disk.info.filename==e.info.filename;}))
                fail("A local file conflicts with an in-memory Legacy public key");
            next.push_back(e);
        }
        std::sort(next.begin(),next.end(),[](const auto& a,const auto& b){return a.info.filename<b.info.filename;});
        if(next.size()>key_limit)fail("Legacy keyring exceeds 512 public keys");
        entries=std::move(next);private_files=std::move(privates);
        std::erase_if(roots,[&](const auto& id){return !find(id);});
        std::erase_if(endorsements,[&](const auto& edge){return !find(edge.first)||!find(edge.second);});
        refresh();
        inventory=current_inventory;incomplete_files=skipped;
    }
    sqi::Seed signing_seed(std::string_view signer) const {
        const auto& e=entry(signer);const auto at=private_files.find(e.info.id);
        if(at==private_files.end())fail("A Legacy private key is required to sign");
        const auto file=read_key_file(dir/at->second,at->second);
        if(!file.seed||file.key!=e.key)fail("Legacy private key changed; reload the keys directory");
        return *file.seed;
    }
    std::string sign(std::string_view signer,char kind,std::string payload,std::chrono::sys_seconds completion) {
        require_open();const auto& e=entry(signer);auto seed=signing_seed(signer);
        struct Erase {sqi::Seed& seed;~Erase(){sqi::erase(seed);}} erase{seed};
        const auto body="DPL1."+std::string(1,kind)+"."+e.info.id+"."+timed_nonce(completion)+"."+payload;
        return body+"."+hex(sqi::sign(seed,std::string(domain)+body));
    }
    bool paired_private(const std::string& name,const std::string& id) const {
        if(private_files.contains(id))return true;
        if(!opened)return false;
        auto paired=name;paired.replace(paired.size()-3,3,"key");return path_exists(dir/paired);
    }
    KeyOffer offer(const Wire& w) const {
        const auto& id=w.key_id;const auto* signer=find(w.signer);
        KeyOffer out;
        out.id=id;out.filename=w.filename;out.callsign=w.callsign;out.signer_id=w.signer;
        if(signer)out.signer_filename=signer->info.filename;
        out.protected_key=paired_private(w.filename,id);
        for(const auto& e:entries)if(e.info.filename==w.filename&&e.info.id!=id) {
            out.collision=true;
            if(private_files.contains(e.info.id))out.protected_key=true;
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
    // Attaching a first local store must not discard volatile approvals or
    // pending offers. Discovery is read-only and requires actual key material.
    enum class Attach { open,discover,save_existing };
    bool attach(const fs::path& directory,Attach mode=Attach::open) {
        const bool discover_only=mode==Attach::discover;
        if(!discover_only) {
            if(directory.empty())fail("Choose a Legacy keys directory");
            if(!path_exists(directory))fs::create_directories(directory);
        }
        if(directory.empty()||!fs::is_directory(fs::symlink_status(directory))) {
            if(discover_only)return false;
            fail("Legacy keys directory must be a real directory, never a symlink");
        }
        const auto path=fs::canonical(directory);
        if(opened&&path==dir) {load(discover_only);return true;}
        if(opened) {
            if(discover_only)return false;
            Impl next;next.dir=path;next.opened=true;next.load();
            dir=path;entries=std::move(next.entries);
            private_files=std::move(next.private_files);inventory=std::move(next.inventory);
            roots.clear();endorsements.clear();revoked.clear();session=std::move(next.session);
            incomplete_files=false;refresh();
            return true;
        }
        dir=path;opened=true;
        // A partial public file must not block publication of unrelated
        // keys. save_public checks every actual destination individually.
        try {load(mode!=Attach::open);}
        catch(...) {opened=false;dir.clear();throw;}
        if(discover_only&&private_files.empty()&&
           std::ranges::none_of(entries,[](const auto& entry){return !entry.file.empty();})) {
            opened=false;dir.clear();return false;
        }
        return true;
    }
    std::string save_public(const sqi::Public& key) const {
        require_open();
        if(!automatic_file_saving)fail("Automatic key saving is disabled");
        if(!sqi::valid_public(key))fail("Invalid Legacy public key");
        const auto name=received_name(sqi::fingerprint(key));
        const auto path=dir/name;
        const auto data=hex(key);
        // Publish only validated key bytes. A competing publisher may win
        // the atomic link, but must have supplied exactly the same bytes.
        if(!path_exists(path)) {
            const auto stage=dir/(".public-"+timed_nonce(utc_now())+".tmp");
            create(stage,data);
            std::error_code ec;
            fs::create_hard_link(stage,path,ec);
            std::error_code cleanup;fs::remove(stage,cleanup);
            if(cleanup)fail("Cannot remove temporary Legacy public key");
            if(ec&&!path_exists(path))fail("Cannot publish the Legacy public key");
        }
        if(read(path,data.size())!=data)fail("Conflicting Legacy public-key file");
        return name;
    }
    KeyInfo import(const Wire& w,bool allow_overwrite,bool root) {
        if(automatic_file_saving&&!opened)attach(destination);
        auto offered=offer(w);
        if(revoked.contains(offered.id))fail("This Legacy public key is quarantined");
        if(offered.protected_key)fail("A received public key cannot replace a private-key identity");
        if(offered.collision&&!allow_overwrite)fail("Replacing a Legacy public key requires operator permission");
        const auto edge=std::pair{w.signer,offered.id};
        const bool endorse=w.signer!=offered.id&&!endorsements.contains(edge);
        if(endorse&&endorsements.size()>=edge_limit)fail("Legacy endorsement limit reached");
        if(!find(offered.id)&&!offered.collision&&entries.size()>=key_limit)fail("Legacy public-key limit reached");
        if(offered.collision) {
            const auto& old=entry(offered.filename);
            if(!old.file.empty())fail("Quarantine the existing public file before accepting a different key");
            quarantine_ids({old.info.id},false);
        }
        auto existing=std::ranges::find(entries,offered.id,[](const Entry& e){return e.info.id;});
        const bool persist=automatic_file_saving&&(existing==entries.end()||existing->file.empty());
        const auto file=persist?save_public(*w.key):std::string{};
        if(existing==entries.end()) {
            entries.push_back({{offered.id,offered.filename,offered.callsign},*w.key,true,file});
        } else if(existing->received) {
            if(!file.empty())existing->file=file;
            if(fingerprint_name(existing->info.filename)) {
                existing->info.filename=offered.filename;
                existing->info.callsign=offered.callsign;
            }
        }
        if(root)roots.insert(offered.id);
        if(endorse)endorsements.insert(edge);
        refresh();
        return entry(offered.id).info;
    }
    std::vector<std::string> quarantine_ids(std::set<std::string> ids,bool move_files=true) {
        for(const auto& id:ids)if(private_files.contains(id))fail("A Legacy key with a private key cannot be quarantined");
        const auto survivors=reachable(ids);
        for(const auto& id:accepted)if(!survivors.contains(id)&&!private_files.contains(id))ids.insert(id);
        std::vector<std::pair<fs::path,fs::path>> moved;
        std::vector<std::string> removed;
        if(revoked.size()+ids.size()>edge_limit)fail("Legacy session quarantine limit reached");
        try {
            for(const auto& e:entries)if(ids.contains(e.info.id)) {
                // Check again immediately before mutation so a newly added
                // paired private file cannot be displaced by a stale UI list.
                if(paired_private(e.info.filename,e.info.id))fail("A private key now protects this Legacy public key; reload the directory");
                removed.push_back(e.info.filename);
                if(e.file.empty())continue;
                if(!move_files)fail("Quarantine dependent public files before replacing this identity");
                const auto from=dir/e.file;
                if(read_key_file(from,e.file).key!=e.key)fail("Legacy key changed before quarantine");
                moved.emplace_back(from,move_aside(from));
            }
        } catch(...) {
            for(auto i=moved.rbegin();i!=moved.rend();++i) {std::error_code ec;if(!path_exists(i->first))fs::rename(i->second,i->first,ec);}
            throw;
        }
        for(const auto& id:ids) {roots.erase(id);revoked.insert(id);}
        std::erase_if(entries,[&](const auto& e){return ids.contains(e.info.id);});
        std::erase_if(endorsements,[&](const auto& edge){return ids.contains(edge.first)||ids.contains(edge.second);});
        refresh();
        return removed;
    }
};

Keyring::Keyring():impl_(std::make_unique<Impl>()){}
Keyring::Keyring(const fs::path& directory):Keyring(){open(directory);}
Keyring::~Keyring()=default;
void Keyring::open(const fs::path& directory) {
    std::lock_guard lock(impl_->mutex);
    impl_->attach(directory);
}
std::shared_ptr<Keyring> Keyring::discover(const fs::path& directory,std::shared_ptr<Keyring> store) {
    if(!store)store=std::make_shared<Keyring>();
    std::lock_guard lock(store->impl_->mutex);
    return store->impl_->attach(directory,Impl::Attach::discover)?store:nullptr;
}
void Keyring::reload() {
    std::lock_guard lock(impl_->mutex);impl_->require_open();impl_->load();
}
bool Keyring::rescan() {
    std::lock_guard lock(impl_->mutex);auto& p=*impl_;p.require_open();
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
    std::lock_guard lock(impl_->mutex);auto& p=*impl_;p.require_open();p.load();
    const auto day=date.empty()?today():std::string(date);const auto pub=public_filename(callsign,day);auto priv=pub;priv.replace(priv.size()-3,3,"key");
    if(path_exists(p.dir/pub)||path_exists(p.dir/priv))fail("Legacy keys already exist for this callsign and date; existing keys will be retained");
    if(p.entries.size()==key_limit)fail("Legacy public-key file limit reached");
    auto seed=sqi::generate();struct Erase {sqi::Seed& s;~Erase(){sqi::erase(s);}} erase{seed};
    const auto key=sqi::derive(seed);const auto name=parse_name(pub);
    FileText private_text{local_container(name,key,&seed)};
    create(p.dir/priv,private_text.value);
    try {create(p.dir/pub,local_container(name,key));}
    catch(...) {std::error_code ec;fs::remove(p.dir/priv,ec);throw;}
    p.load();return p.entry(pub).info;
}
std::size_t Keyring::set_automatic_file_saving(bool enabled,const fs::path& destination) {
    std::lock_guard lock(impl_->mutex);auto& p=*impl_;
    p.destination=destination;
    p.automatic_file_saving=enabled;
    const auto unsaved=[&](const Impl::Entry& e) {
        return e.received&&e.file.empty()&&!e.info.has_private&&!p.revoked.contains(e.info.id);
    };
    if(!enabled||std::ranges::none_of(p.entries,unsaved))return 0;
    // Admission already checked the original receipt time and signature.
    // Attaching can replace entries with identical keys already on disk.
    if(!p.opened)p.attach(destination,Impl::Attach::save_existing);
    else p.load_current(true);
    std::size_t saved=0,failed=0;
    std::string reason;
    for(auto& e:p.entries)if(unsaved(e)) {
        try {
            if(p.paired_private(e.info.filename,e.info.id))
                fail("A private key now protects this Legacy identity");
            e.file=p.save_public(e.key);
            ++saved;
        } catch(const std::exception& error) {
            if(!failed)reason=error.what();
            ++failed;
        }
    }
    if(failed)fail("Saved "+std::to_string(saved)+" Legacy public keys. "+
                   std::to_string(failed)+" still in memory only. "+reason);
    return saved;
}
std::string Keyring::sign_text(std::string_view signer,std::string_view text,std::chrono::sys_seconds completion) {
    std::lock_guard lock(impl_->mutex);impl_->require_open();impl_->load();
    if(text.empty()||text.size()>signed_text_limit||text.find('\0')!=std::string_view::npos)fail("Signed Legacy text must contain 1 to 8192 non-NUL bytes");
    return impl_->sign(signer,'T',hex(text),completion);
}
std::string Keyring::sign_public_key(std::string_view signer,std::string_view target,std::chrono::sys_seconds completion) {
    std::lock_guard lock(impl_->mutex);impl_->require_open();impl_->load();const auto& e=impl_->entry(target);
    return impl_->sign(signer,'K',hex(e.info.filename)+"."+hex(e.key),completion);
}
ReceiveResult Keyring::receive(std::string_view line,bool receive_keys,std::chrono::sys_seconds received_at) {
    std::lock_guard lock(impl_->mutex);auto& p=*impl_;ReceiveResult out;
    out.protocol=line.starts_with("DPL1.");
    if(!out.protocol) {out.text=std::string(line.substr(0,signed_text_limit));return out;}
    try {
        if(!receive_keys&&line.starts_with(key_prefix)) {
            out.notice=keys_disabled;
            return out;
        }
        const auto w=parse_wire(line,received_at);
        if(w.kind=='T'&&!fresh(w.completion,received_at)) {
            out.notice=stale_utc;
            out.text=w.text;
            return out;
        }
        if(p.opened)p.load_current(w.kind=='T');
        if(!p.verifies(w)) {
            if(w.kind=='T') {
                out.text=w.text;
                out.notice=p.find(w.signer)?"Signature failed. Showing unauthenticated text.":
                    "Signer key is not loaded. Check Web of trust.";
            } else out.notice="Legacy signature verification failed";
            return out;
        }
        const auto* signer=p.find(w.signer);out.key_id=w.signer;out.key_filename=signer?signer->info.filename:std::string{};
        out.authenticated=p.accepted.contains(w.signer)&&!p.revoked.contains(w.signer);
        if(w.kind=='T') {out.text=w.text;if(!out.authenticated)out.notice="Valid signature from an unaccepted Legacy key";}
        else if(receive_keys) {
            auto offered=p.offer(w);
            // Remote endorsements cannot select a local group prefix such
            // as party- without an independent operator decision.
            if(p.revoked.contains(offered.id))out.notice="Quarantined Legacy key announcement ignored";
            else if(out.authenticated&&w.original_name&&w.signer!=offered.id&&!offered.collision&&!offered.protected_key) {
                p.import(w,false,false);out.key_imported=true;out.notice="Signed Legacy public key accepted through a trusted signer";
            } else {
                out.offer=std::move(offered);
                out.notice=out.offer->protected_key?"Received Legacy key is protected by a private key":
                    out.offer->collision?"Received Legacy key conflicts with an existing key":
                    "Review the Legacy public-key fingerprint before accepting";
                // Review can take longer than the receive window. Only allow
                // the identical frame admitted locally while it was fresh.
                out.offer->wire_=std::make_shared<const std::string>(line);
                out.offer->session_=p.session;
            }
        }
    } catch(const std::exception& e) {out.authenticated=false;out.notice=e.what();}
    return out;
}
KeyInfo Keyring::approve(const KeyOffer& offer,bool allow_overwrite,bool trust_root) {
    std::lock_guard lock(impl_->mutex);auto& p=*impl_;if(p.opened)p.load();
    if(offer.session_.lock()!=p.session||!offer.wire_)fail("Legacy key offer belongs to a different receiving session");
    const auto w=parse_wire(*offer.wire_,std::nullopt);
    if(w.kind!='K'||!w.key||w.key_id!=offer.id||w.filename!=offer.filename||
       w.signer!=offer.signer_id||!p.verifies(w))fail("Legacy key offer changed or its signature is no longer valid");
    return p.import(w,allow_overwrite,trust_root);
}
void Keyring::trust(std::string_view handle) {
    std::lock_guard lock(impl_->mutex);auto& p=*impl_;if(p.opened)p.load();const auto id=p.entry(handle).info.id;
    if(p.revoked.contains(id))fail("Restore the quarantined Legacy public key before trusting it");
    p.roots.insert(id);p.refresh();
}
std::vector<std::string> Keyring::quarantine(std::string_view handle) {
    std::lock_guard lock(impl_->mutex);auto& p=*impl_;if(p.opened)p.load();return p.quarantine_ids({p.entry(handle).info.id});
}
std::vector<std::string> Keyring::quarantine_selected(const std::vector<std::string>& fingerprints) {
    if(fingerprints.empty())return {};
    if(fingerprints.size()>key_limit)fail("Too many public keys selected");
    std::lock_guard lock(impl_->mutex);auto& p=*impl_;if(p.opened)p.load();
    std::set<std::string> ids;
    for(const auto& id:fingerprints) {
        if(!fingerprint_ok(id)||!p.find(id))fail("The key selection changed. Reload and confirm again.");
        ids.insert(id);
    }
    return p.quarantine_ids(std::move(ids));
}
std::vector<std::string> Keyring::quarantine_matching(std::string_view glob,bool negate) {
    if(glob.size()>180||glob.find('\0')!=std::string_view::npos)fail("Legacy key filter is too long or contains NUL");
    std::lock_guard lock(impl_->mutex);auto& p=*impl_;if(p.opened)p.load();std::set<std::string> ids;
    for(const auto& e:p.entries)if(!e.info.has_private&&(matches_filter(e.info.filename,glob)!=negate))ids.insert(e.info.id);
    if(ids.empty())return {};
    return p.quarantine_ids(std::move(ids));
}
}
