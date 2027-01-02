#include "local_access.hpp"
#include "radio_access.hpp"
#include "fast/clock_command.hpp"
#include "datapump/types.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <map>
#include <thread>
#include <vector>

#if defined(__linux__) && !defined(__EMSCRIPTEN__)
#include <csignal>
#include <cstdlib>
#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/prctl.h>
#include <pthread.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace datapump::gui::local_access {
namespace detail {
int usb_index(std::string_view path) {
    constexpr std::string_view prefix="/dev/ttyUSB";
    if(!path.starts_with(prefix))return -1;
    path.remove_prefix(prefix.size());
    if(path.empty()||path.size()>4||(path.size()>1&&path.front()=='0'))return -1;
    int index=-1;
    const auto r=std::from_chars(path.data(),path.data()+path.size(),index);
    return r.ec==std::errc{}&&r.ptr==path.data()+path.size()?index:-1;
}
}

#if defined(__linux__) && !defined(__EMSCRIPTEN__)
namespace {
using Time=std::chrono::steady_clock;
using namespace std::chrono_literals;
constexpr std::uint32_t magic=0x44504c41;
enum class Operation:std::uint32_t {clock_check=1,clock_set=2,radio=3,cancel=4};
struct Request {
    std::uint32_t tag=magic,sequence=0;
    Operation operation=Operation::clock_check;
    std::int32_t index=0;
    std::int64_t target=0,reference=0;
};
struct Reply {
    std::uint32_t tag=magic,sequence=0;
    std::array<char,320> error{};
};
struct Descriptor {
    int fd=-1;
    ~Descriptor(){if(fd>=0)::close(fd);}
};
std::timed_mutex mutex;
int command_pipe=-1,response_pipe=-1;
pid_t broker=-1;
std::uint32_t sequence=0;
bool started=false;
std::string unavailable="Local permission handling was not initialized before offline startup";

// The records fit within POSIX's minimum PIPE_BUF. Blocking SIGPIPE only
// in this calling thread preserves the application's signal disposition.
bool write_packet(int fd,const void* data,std::size_t size) {
    sigset_t blocked,old,pending;
    sigemptyset(&blocked);sigaddset(&blocked,SIGPIPE);
    if(pthread_sigmask(SIG_BLOCK,&blocked,&old)!=0)return false;
    const bool was_pending=sigpending(&pending)==0&&sigismember(&pending,SIGPIPE);
    ssize_t count;
    do {count=::write(fd,data,size);}while(count<0&&errno==EINTR);
    const int error=errno;
    if(count<0&&error==EPIPE&&!was_pending) {
        const timespec zero{};
        while(sigtimedwait(&blocked,nullptr,&zero)<0&&errno==EINTR){}
    }
    (void)pthread_sigmask(SIG_SETMASK,&old,nullptr);errno=error;
    return count==static_cast<ssize_t>(size);
}
static_assert(sizeof(Request)<=512&&sizeof(Reply)<=512);
bool trusted_program(const char* path) {
    std::error_code ec;
    const auto canonical=std::filesystem::canonical(path,ec);
    if(ec)return false;
    // /bin may itself be the distribution's root-owned /usr/bin symlink.
    auto component=canonical.root_path();
    for(const auto& part:canonical.relative_path()) {
        component/=part;struct stat st{};
        if(lstat(component.c_str(),&st)!=0||st.st_uid!=0||(st.st_mode&(S_IWGRP|S_IWOTH))||
           (component==canonical?!S_ISREG(st.st_mode):!S_ISDIR(st.st_mode)))return false;
    }
    return ::access(canonical.c_str(),X_OK)==0;
}
std::string attribute(const std::filesystem::path& path) {
    std::ifstream in(path);std::string value;
    if(!std::getline(in,value)||value.size()>100)return {};
    return value;
}
std::optional<detail::RadioIdentity> radio_identity(int index,int fd,char interface_id) {
    struct stat pinned{},named{};
    const auto name="ttyUSB"+std::to_string(index);
    if(fstat(fd,&pinned)!=0||lstat(("/dev/"+name).c_str(),&named)!=0||!S_ISCHR(pinned.st_mode)||
       !S_ISCHR(named.st_mode)||major(pinned.st_rdev)!=188||pinned.st_dev!=named.st_dev||
       pinned.st_ino!=named.st_ino||pinned.st_rdev!=named.st_rdev)return {};
    std::error_code ec;
    const auto dev="188:"+std::to_string(minor(pinned.st_rdev));
    const auto node=std::filesystem::canonical("/sys/dev/char/"+dev,ec);
    if(ec||!node.string().starts_with("/sys/devices/")||node.filename()!=name||attribute(node/"dev")!=dev)
        return {};
    // The direct USB parent is the same CP2102 that station discovery uses.
    const auto usb=node.parent_path().parent_path().parent_path().parent_path();
    auto serial=attribute(usb/"serial");
    const auto generation=attribute(usb/"devnum");
    if(generation.empty()||!detail::ic7100_identity(attribute(usb/"idVendor"),attribute(usb/"idProduct"),
                                                   serial,interface_id))return {};
    std::replace(serial.begin(),serial.end(),' ','_');
    return detail::RadioIdentity{usb.parent_path(),serial,generation};
}
struct RadioPort {
    int index=-1;
    Descriptor pin;
    std::optional<detail::RadioIdentity> identity;
    bool inspect(int number,char role) {
        if(pin.fd>=0)::close(pin.fd);
        index=number;
        const auto path="/dev/ttyUSB"+std::to_string(index);
        pin.fd=::open(path.c_str(),O_PATH|O_NOFOLLOW|O_CLOEXEC);
        identity=radio_identity(index,pin.fd,role);
        return identity.has_value();
    }
    bool accessible() const {
        return ::faccessat(pin.fd,"",R_OK|W_OK,AT_EMPTY_PATH)==0;
    }
};
// The B UART has its own USB device number. It is never a CI-V target.
// Only pair it when both the radio serial and the physical hub agree.
bool find_companion(const RadioPort& station,RadioPort& companion) {
    std::error_code ec;
    for(std::filesystem::directory_iterator it("/sys/class/tty",ec),end;!ec&&it!=end;it.increment(ec)) {
        const int index=detail::usb_index("/dev/"+it->path().filename().string());
        if(index>=0&&index!=station.index&&companion.inspect(index,'B')&&
           station.identity->paired_with(*companion.identity))return true;
    }
    return false;
}
bool valid_request(const Request& r) {
    if(r.tag!=magic||!r.sequence)return false;
    switch(r.operation) {
    case Operation::clock_check:case Operation::cancel:return !r.index&&!r.target&&!r.reference;
    case Operation::radio:return r.index>=0&&r.index<=9999&&!r.target&&!r.reference;
    case Operation::clock_set:{
        const auto now=std::chrono::duration_cast<std::chrono::microseconds>(Time::now().time_since_epoch()).count();
        return !r.index&&r.target>0&&r.reference>=0&&r.reference<=now&&now-r.reference<=3'600'000'000LL&&
               r.target<=INT64_MAX-(now-r.reference);
    }}
    return false;
}
void kill_command(pid_t pid) {
    (void)::kill(-pid,SIGTERM);
    const auto until=Time::now()+200ms;int status=0;
    while(Time::now()<until) {
        const auto done=waitpid(pid,&status,WNOHANG);
        if(done==pid||(done<0&&errno==ECHILD))return;
        std::this_thread::sleep_for(10ms);
    }
    (void)::kill(-pid,SIGKILL);
    while(waitpid(pid,&status,0)<0&&errno==EINTR){}
}
detail::CommandResult run_command(int channel,const Request& request,std::vector<std::string>& args,
                                  std::chrono::seconds timeout) {
    std::vector<char*> argv;
    for(auto& item:args)argv.push_back(item.data());argv.push_back(nullptr);
    // Keep configured locale and identity lookups outside the app. The helper
    // has no caller-supplied shell, executable, destination or environment.
    char path_env[]="PATH=/usr/bin:/bin",locale_env[]="LC_ALL=C";
    char* environment[]{path_env,locale_env,nullptr};
    posix_spawn_file_actions_t files;
    if(posix_spawn_file_actions_init(&files)!=0)return {-1,"Cannot prepare the local permission command"};
    if(posix_spawn_file_actions_addchdir_np(&files,"/")!=0) {
        posix_spawn_file_actions_destroy(&files);return {-1,"Cannot isolate the local permission command directory"};
    }
    posix_spawnattr_t attributes;
    if(posix_spawnattr_init(&attributes)!=0) {
        posix_spawn_file_actions_destroy(&files);return {-1,"Cannot initialize local permission command attributes"};
    }
    int code=posix_spawnattr_setpgroup(&attributes,0);
    if(!code)code=posix_spawnattr_setflags(&attributes,POSIX_SPAWN_SETPGROUP);
    pid_t child=-1;
    if(!code)code=posix_spawn(&child,args.front().c_str(),&files,&attributes,argv.data(),environment);
    posix_spawnattr_destroy(&attributes);posix_spawn_file_actions_destroy(&files);
    if(code)return {-1,"Cannot start the local permission command"};
    const auto deadline=Time::now()+timeout;
    for(;;) {
        int status=0;
        const auto done=waitpid(child,&status,WNOHANG);
        if(done==child)return {WIFEXITED(status)?WEXITSTATUS(status):-1,{}};
        if(done<0&&errno!=EINTR) {
            if(errno!=ECHILD)kill_command(child);
            return {-1,"Cannot wait for the local permission command"};
        }
        pollfd p{channel,POLLIN,0};
        const auto polled=::poll(&p,1,10);
        if(polled>0) {
            Request next;
            const auto count=::read(channel,&next,sizeof(next));
            const bool cancel=count==sizeof(next)&&valid_request(next)&&next.operation==Operation::cancel&&
                              next.sequence==request.sequence;
            kill_command(child);
            return {-1,cancel?"Local permission request was cancelled":"Local permission request channel closed"};
        }
        if(Time::now()>=deadline) {kill_command(child);return {-ETIMEDOUT,"Local permission request timed out"};}
    }
}
std::string run(int channel,const Request& request,uid_t uid) {
    if(request.operation==Operation::radio) {
        RadioPort port,companion;
        if(!port.inspect(request.index,'A'))
            return "Automatic permissions require a directly connected IC-7100 interface A";
        const bool paired=find_companion(port,companion)&&!companion.accessible();
        static bool declined=false; // Private to this single-threaded broker process.
        return detail::grant_radio(uid,getpid(),port.pin.fd,paired?companion.pin.fd:-1,declined,trusted_program,
            [&](auto& args,auto timeout) {return run_command(channel,request,args,timeout);},
            [&] {return radio_identity(port.index,port.pin.fd,'A')==port.identity&&
                       (!paired||radio_identity(companion.index,companion.pin.fd,'B')==companion.identity);},
            [&] {return port.accessible();});
    }
    if(!trusted_program("/usr/bin/sudo"))return "sudo -n is unavailable for local clock access";
    std::vector<std::string> args{"/usr/bin/sudo","-n","-u","root","--"};
    {
        struct stat st{};
        const auto executable="/proc/"+std::to_string(getpid())+"/exe";
        Descriptor image{::open(executable.c_str(),O_RDONLY|O_CLOEXEC)};
        if(image.fd<0||fstat(image.fd,&st)!=0||!S_ISREG(st.st_mode)||(st.st_uid!=uid&&st.st_uid!=0))
            return "Clock permission handling requires a privately writable Data Pump executable";
        // Preserve the existing clock command's restriction on its own inode.
        if((st.st_mode&(S_IWGRP|S_IWOTH))&&
           (st.st_uid!=uid||fchmod(image.fd,st.st_mode&07777&~(S_IWGRP|S_IWOTH))!=0))
            return "Cannot remove shared write access from the running Data Pump clock command";
        args.push_back(executable);
        args.push_back(request.operation==Operation::clock_check?fast_ui::clock_check_argument:fast_ui::clock_set_argument);
        if(request.operation==Operation::clock_set) {
            args.push_back(std::to_string(request.target));args.push_back(std::to_string(request.reference));
        }
    }
    const auto result=run_command(channel,request,args,8s);
    if(!result.error.empty())return result.error;
    if(!result.status)return {};
    if(result.status==fast_ui::clock_permission_denied)
        return "sudo -n started Data Pump without the required clock privilege";
    return "sudo -n could not grant local access (exit "+
        (result.status>=0?std::to_string(result.status):std::string("signal"))+")";
}
void isolate_broker(int commands,int responses) {
    // Inherited connections, audio descriptors and terminal input have no role
    // in this child. Anonymous pipes are its only request endpoints.
    if(auto* directory=opendir("/proc/self/fd")) {
        const int listing=dirfd(directory);
        for(;;) {
            errno=0;
            auto* entry=readdir(directory);
            if(!entry) {if(errno)_exit(1);break;}
            char* end=nullptr;const auto n=std::strtol(entry->d_name,&end,10);
            if(end&&!*end&&n>2&&n!=listing&&n!=commands&&n!=responses)(void)::close(static_cast<int>(n));
        }
        if(closedir(directory)!=0)_exit(1);
    } else _exit(1);
    Descriptor null{::open("/dev/null",O_RDWR|O_CLOEXEC)};
    if(null.fd<0)_exit(1);
    for(int fd=0;fd<3;++fd)if(dup2(null.fd,fd)<0)_exit(1);
}
using Executor=std::string(*)(int,const Request&,uid_t);
void serve(int channel,int responses,uid_t uid,Executor execute) {
    std::map<int,std::pair<Time::time_point,std::string>> retry;
    for(;;) {
        pollfd p{channel,POLLIN,0};
        if(::poll(&p,1,-1)<0) {if(errno==EINTR)continue;break;}
        Request r;
        const auto count=::read(channel,&r,sizeof(r));
        if(count<=0)break;
        // Cancellation can race a successful command's response. It must
        // never poison the next request with an extra reply.
        if(count==sizeof(r)&&valid_request(r)&&r.operation==Operation::cancel)continue;
        Reply response;response.sequence=r.sequence;
        std::string error;
        if(count!=sizeof(r)||!valid_request(r))error="Invalid local permission request";
        else {
            const auto prior=retry.find(r.index);
            if(r.operation==Operation::radio&&prior!=retry.end()&&Time::now()<prior->second.first)
                error=prior->second.second;
            else {
                try {error=execute(channel,r,uid);}catch(...) {error="Local permission handling failed";}
                if(r.operation==Operation::radio&&!error.empty()&&error.find("cancelled")==std::string::npos) {
                    if(retry.size()>=16&&!retry.contains(r.index))retry.erase(retry.begin());
                    retry[r.index]={Time::now()+30s,error};
                }
            }
        }
        std::copy_n(error.data(),std::min(error.size(),response.error.size()-1),response.error.data());
        if(!write_packet(responses,&response,sizeof(response)))break;
    }
    ::close(channel);::close(responses);_exit(0);
}
void begin(Executor executor,bool fixture,bool inherited_nnp) {
    std::lock_guard lock(mutex);
    if(started)return;
    started=true;
    if(inherited_nnp||(!fixture&&prctl(PR_GET_NO_NEW_PRIVS,0,0,0,0)!=0)) {
        unavailable="This launch inherited no_new_privs. Start Data Pump from your normal desktop or ask an administrator for access";
        return;
    }
    if(!fixture&&(getuid()!=geteuid()||geteuid()==0)) {
        unavailable="Start Data Pump as your regular user for local permission handling";return;
    }
    int commands[2]{-1,-1},responses[2]{-1,-1};
    const auto close_all=[&] {
        for(int fd:{commands[0],commands[1],responses[0],responses[1]})if(fd>=0)::close(fd);
    };
    if(pipe2(commands,O_CLOEXEC|O_NONBLOCK)!=0||pipe2(responses,O_CLOEXEC|O_NONBLOCK)!=0) {
        close_all();unavailable="Cannot create private local permission pipes";return;
    }
    for(int* endpoint:{&commands[0],&commands[1],&responses[0],&responses[1]})if(*endpoint<3) {
        const int moved=fcntl(*endpoint,F_DUPFD_CLOEXEC,3);
        if(moved<0) {close_all();unavailable="Cannot isolate local permission descriptors";return;}
        ::close(*endpoint);*endpoint=moved;
    }
    const auto child=fork();
    if(child<0) {close_all();unavailable="Cannot start local permission handling";return;}
    if(!child) {
        ::close(commands[1]);::close(responses[0]);
        if(!fixture)isolate_broker(commands[0],responses[1]);
        serve(commands[0],responses[1],getuid(),executor);
    }
    ::close(commands[0]);::close(responses[1]);
    command_pipe=commands[1];response_pipe=responses[0];broker=child;unavailable.clear();
    std::atexit(shutdown);
}
void disconnect() {
    if(command_pipe>=0) {::close(command_pipe);command_pipe=-1;}
    if(response_pipe>=0) {::close(response_pipe);response_pipe=-1;}
    if(broker>0) {
        int status=0;const auto deadline=Time::now()+500ms;
        while(Time::now()<deadline) {
            const auto r=waitpid(broker,&status,WNOHANG);
            if(r==broker||(r<0&&errno==ECHILD)){broker=-1;return;}
            std::this_thread::sleep_for(10ms);
        }
        (void)::kill(broker,SIGKILL);
        while(waitpid(broker,&status,0)<0&&errno==EINTR){}
        broker=-1;
    }
}
std::string request(Request r,std::stop_token stop) {
    const auto queue_deadline=Time::now()+9s;
    std::unique_lock lock(mutex,std::defer_lock);
    while(!lock.try_lock_for(10ms))
        if(stop.stop_requested()||Time::now()>=queue_deadline)return "Local permission request was cancelled or busy";
    if(command_pipe<0||response_pipe<0)return unavailable.empty()?"Local permission handling is unavailable":unavailable;
    if(stop.stop_requested())return "Local permission request was cancelled";
    r.sequence=++sequence;if(!r.sequence)r.sequence=++sequence;
    if(!write_packet(command_pipe,&r,sizeof(r))) {
        const auto error=std::string(std::strerror(errno));
        disconnect();return "Local permission request channel failed ("+error+")";
    }
    const auto deadline=Time::now()+9s+(r.operation==Operation::radio?detail::prompt_timeout:0s);
    bool cancelled=false;
    for(;;) {
        if(stop.stop_requested()&&!cancelled) {
            Request cancel;cancel.sequence=r.sequence;cancel.operation=Operation::cancel;
            if(!write_packet(command_pipe,&cancel,sizeof(cancel))) {
                disconnect();return "Local permission request was cancelled";
            }
            cancelled=true;
        }
        pollfd p{response_pipe,POLLIN,0};
        if(::poll(&p,1,10)>0) {
            Reply reply;
            const auto count=::read(response_pipe,&reply,sizeof(reply));
            if(count!=sizeof(reply)||reply.tag!=magic||reply.sequence!=r.sequence||reply.error.back()) {
                disconnect();return "Invalid local permission response";
            }
            return cancelled?"Local permission request was cancelled":std::string(reply.error.data());
        }
        if(Time::now()>=deadline) {disconnect();return "Local permission response timed out";}
    }
}
#if defined(DATAPUMP_LOCAL_ACCESS_TESTS)
detail::TestExecutor fixture_executor=nullptr;
std::string execute_fixture(int,const Request& r,uid_t) {
    return fixture_executor(static_cast<detail::TestOperation>(r.operation),r.target,r.reference,r.index);
}
#endif
}
void start(){begin(run,false,false);}
void shutdown() noexcept {
    try {std::lock_guard lock(mutex);disconnect();}catch(...){}
}
std::string radio_companion(std::string_view device) {
    const int index=detail::usb_index(device);
    RadioPort station,companion;
    if(index<0||!station.inspect(index,'A')||!find_companion(station,companion))return {};
    return "/dev/ttyUSB"+std::to_string(companion.index);
}
std::string radio_permission(std::string_view device,std::stop_token stop) {
    const auto index=detail::usb_index(device);
    if(index<0)return "Automatic local access supports an IC-7100 /dev/ttyUSB port only";
    Request r;r.operation=Operation::radio;r.index=index;
    return request(r,stop);
}
void clock(bool check,std::int64_t target,std::int64_t reference,std::stop_token stop) {
    Request r;r.operation=check?Operation::clock_check:Operation::clock_set;r.target=target;r.reference=reference;
    if(auto error=request(r,stop);!error.empty())throw Error(error);
}
#if defined(DATAPUMP_LOCAL_ACCESS_TESTS)
void detail::start_fixture(TestExecutor execute,bool inherited) {
    shutdown();
    {std::lock_guard lock(mutex);started=false;fixture_executor=execute;}
    begin(execute_fixture,true,inherited);
}
#endif
#else
void start(){}
void shutdown() noexcept{}
std::string radio_permission(std::string_view,std::stop_token){return "Automatic IC-7100 permissions are supported on Linux";}
void clock(bool,std::int64_t,std::int64_t,std::stop_token){throw Error("Local clock permission handling is unsupported on this platform");}
#endif
}
