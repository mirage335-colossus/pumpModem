#include "datapump/offline.hpp"
#include "native_offline_policy.hpp"

#include <atomic>
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdlib>
#include <dirent.h>
#include <fcntl.h>
#include <iostream>
#include <linux/audit.h>
#include <linux/seccomp.h>
#include <stdexcept>
#include <string_view>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <thread>
#include <utility>
#include <unistd.h>

namespace {
void require(bool ok,const char* message) {if(!ok)throw std::runtime_error(message);}
unsigned evaluate(const std::vector<sock_filter>& code,unsigned architecture,unsigned call,unsigned family=0) {
    unsigned accumulator=0;
    for(std::size_t pc=0;pc<code.size();++pc) {
        const auto& op=code[pc];
        if(op.code==(BPF_LD|BPF_W|BPF_ABS)) {
            if(op.k==offsetof(seccomp_data,nr))accumulator=call;
            else if(op.k==offsetof(seccomp_data,arch))accumulator=architecture;
            else if(op.k==offsetof(seccomp_data,args[0]))accumulator=family;
            else throw std::runtime_error("unexpected offline policy field");
        } else if(op.code==(BPF_JMP|BPF_JEQ|BPF_K))pc+=accumulator==op.k?op.jt:op.jf;
        else if(op.code==(BPF_JMP|BPF_JSET|BPF_K))pc+=(accumulator&op.k)?op.jt:op.jf;
        else if(op.code==(BPF_RET|BPF_K))return op.k;
        else throw std::runtime_error("unexpected offline policy instruction");
    }
    throw std::runtime_error("offline policy did not terminate");
}
bool prohibited_socket(int family) {
    errno=0;
    const int fd=socket(family,SOCK_STREAM,0);
    const int error=errno;
    if(fd>=0)close(fd);
    return fd<0&&error==EPERM;
}
void check_policy() {
#if defined(__x86_64__)
    constexpr auto architecture=AUDIT_ARCH_X86_64;
#elif defined(__aarch64__)
    constexpr auto architecture=AUDIT_ARCH_AARCH64;
#elif defined(__arm__)
    constexpr auto architecture=AUDIT_ARCH_ARM;
#else
    constexpr auto architecture=AUDIT_ARCH_I386;
#endif
    const auto filter=datapump::offline::native_filter();
    const auto deny=SECCOMP_RET_ERRNO|EPERM;
    for(unsigned call:{SYS_socket,SYS_socketpair}) {
        require(evaluate(filter,architecture,call,AF_UNIX)==SECCOMP_RET_ALLOW,"local Unix IPC denied");
        for(unsigned family:{AF_INET,AF_INET6,AF_NETLINK,AF_PACKET,AF_UNSPEC,65535})
            require(evaluate(filter,architecture,call,family)==deny,"foreign socket family allowed");
    }
    const auto denied=[&](unsigned call) {
        require(evaluate(filter,architecture,call)==deny,"forbidden offline operation allowed");
    };
#ifdef SYS_bind
    denied(SYS_bind);
#endif
#ifdef SYS_listen
    denied(SYS_listen);
#endif
#ifdef SYS_accept
    denied(SYS_accept);
#endif
#ifdef SYS_accept4
    denied(SYS_accept4);
#endif
#ifdef SYS_socketcall
    require(evaluate(filter,architecture,SYS_socketcall)==deny,"legacy socket dispatcher allowed");
#endif
#ifdef SYS_io_uring_setup
    for(unsigned call:{SYS_io_uring_setup,SYS_io_uring_enter,SYS_io_uring_register})
        require(evaluate(filter,architecture,call)==deny,"asynchronous socket dispatcher allowed");
#endif
#ifdef SYS_pidfd_getfd
    require(evaluate(filter,architecture,SYS_pidfd_getfd)==deny,"foreign descriptor import allowed");
#endif
    for(unsigned call:{SYS_read,SYS_write,SYS_close,SYS_ioctl,SYS_connect,SYS_sendmsg,SYS_recvmsg})
        require(evaluate(filter,architecture,call)==SECCOMP_RET_ALLOW,"required local operation denied");
    require(evaluate(filter,architecture^1U,SYS_read)==SECCOMP_RET_KILL_PROCESS,"foreign syscall ABI allowed");
#if defined(__x86_64__)
    require(evaluate(filter,architecture,SYS_socket|0x40000000U,AF_UNIX)==deny,"x32 syscall namespace allowed");
#endif
}
void remove_outer_sockets() {
    // Some runner sandboxes permit Unix IPC but deny SO_DOMAIN inspection.
    // Remove their sockets in this isolated test child before exercising the
    // production filter. The application itself still fails closed there.
    DIR* listing=opendir("/proc/self/fd");
    require(listing,"cannot inspect test child descriptors");
    std::vector<int> sockets;
    while(const auto* entry=readdir(listing)) {
        char* end=nullptr;
        const auto value=std::strtol(entry->d_name,&end,10);
        if(!end||*end||value<0||value>2147483647)continue;
        const int fd=static_cast<int>(value);
        struct stat st{};
        if(fstat(fd,&st)==0&&S_ISSOCK(st.st_mode))sockets.push_back(fd);
    }
    closedir(listing);
    for(int fd:sockets)close(fd);
}
void check_kernel(const std::vector<std::pair<int,int>>& inherited,int local,bool classify) {
    if(!classify)remove_outer_sockets();
    std::atomic<bool> released{false},thread_denied{false};
    std::jthread existing_thread([&] {
        while(!released.load(std::memory_order_acquire))std::this_thread::yield();
        thread_denied=prohibited_socket(AF_INET);
    });
    try {datapump::offline::enforce();}
    catch(...) {released.store(true,std::memory_order_release);existing_thread.join();throw;}
    const bool active=datapump::offline::enforced();
    released.store(true,std::memory_order_release);
    existing_thread.join();
    require(active,"native offline filter inactive");
    require(thread_denied,"preexisting application thread escaped the filter");
    if(classify)for(const auto& [original,copy]:inherited) {
        require(fcntl(original,F_GETFD)<0&&errno==EBADF,"inherited IP socket remained open");
        require(fcntl(copy,F_GETFD)<0&&errno==EBADF,"duplicate inherited IP socket remained open");
    }
    if(classify)require(fcntl(local,F_GETFD)>=0,"inherited private Unix socket was closed");
    require(prohibited_socket(AF_INET)&&prohibited_socket(AF_INET6),"kernel allowed IP socket creation");
    require(prohibited_socket(AF_NETLINK)&&prohibited_socket(AF_PACKET),"kernel allowed another network family");
    int pair[2];
    require(socketpair(AF_UNIX,SOCK_STREAM,0,pair)==0,"local helper socketpair unavailable");
    char in='x',out=0;
    require(write(pair[0],&in,1)==1&&read(pair[1],&out,1)==1&&out==in,"local Unix IPC failed");
    close(pair[0]);close(pair[1]);
    errno=0;
    require(listen(-1,1)<0&&errno==EPERM,"kernel allowed listener dispatch");
    require(bind(-1,nullptr,0)<0&&errno==EPERM,"kernel allowed bind dispatch");
    const auto child=fork();
    require(child>=0,"cannot test offline exec inheritance");
    if(!child) {execl("/proc/self/exe","test_native_offline","--inherited",nullptr);_exit(127);}
    int status=0;
    require(waitpid(child,&status,0)==child&&WIFEXITED(status)&&WEXITSTATUS(status)==0,
            "child exec lost offline restriction");
    datapump::offline::enforce();
    require(datapump::offline::enforced(),"repeated offline setup lost enforcement");
}
}
int main(int argc,char** argv) {try {
    if(argc==2&&std::string_view(argv[1])=="--inherited") {
        require(prohibited_socket(AF_INET)&&prohibited_socket(AF_INET6),"exec did not inherit IP denial");
        datapump::offline::enforce();
        require(datapump::offline::enforced(),"executed child could not retain local-only policy");
        return 0;
    }
    if(argc==2&&std::string_view(argv[1])=="--policy") {
        check_policy();
        std::cout<<"Native offline BPF policy passed without socket creation\n";
        return 0;
    }
    require(argc==1,"unknown offline test argument");
    check_policy();
    // Allocate only unconnected descriptors. This test never binds, listens
    // or makes an outbound network connection, even before enforcement.
    std::vector<std::pair<int,int>> inherited;
    std::array<int,2> fixture_errors{};
    const std::array families{AF_INET,AF_INET6};
    for(std::size_t i=0;i<families.size();++i) {
        const int fd=socket(families[i],SOCK_STREAM,0);
        if(fd<0) {
            const int error=errno;
            require(error==EPERM||error==EACCES||error==EAFNOSUPPORT||error==EPROTONOSUPPORT,
                    "cannot prepare inherited socket fixture for an unexpected reason");
            fixture_errors[i]=error;
            continue;
        }
        const int copy=dup(fd);
        require(copy>=0,"cannot duplicate inherited socket fixture");
        inherited.emplace_back(fd,copy);
    }
    int local[2];
    require(socketpair(AF_UNIX,SOCK_STREAM,0,local)==0,"cannot prepare private Unix fixture");
    int family=0;
    socklen_t family_size=sizeof(family);
    const bool classify=getsockopt(local[0],SOL_SOCKET,SO_DOMAIN,&family,&family_size)==0;
    const int classify_error=classify?0:errno;
    require(classify?(family==AF_UNIX):(classify_error==EPERM||classify_error==EACCES),
            "cannot inspect private Unix fixture for an unexpected reason");
    const auto child=fork();
    require(child>=0,"cannot isolate native offline test");
    if(!child) {
        try {check_kernel(inherited,local[0],classify);_exit(0);}
        catch(const std::exception& e) {std::cerr<<e.what()<<'\n';_exit(1);}
    }
    int status=0;
    require(waitpid(child,&status,0)==child&&WIFEXITED(status)&&WEXITSTATUS(status)==0,"offline kernel test failed");
    for(const auto& [original,copy]:inherited) {close(original);close(copy);}
    close(local[0]);close(local[1]);
    std::cout<<"Native offline socket policy, local IPC, threads and exec passed\n"
             <<"Inherited IP descriptor closure checked for "<<(classify?inherited.size():0)<<" families\n";
    if(!classify)std::cout<<"Inherited socket checks unavailable because outer policy denies SO_DOMAIN (errno "
                         <<classify_error<<")\n";
    for(std::size_t i=0;i<fixture_errors.size();++i)
        if(fixture_errors[i])std::cout<<(i?"IPv6":"IPv4")
            <<" inherited descriptor fixture unavailable before enforcement (errno "<<fixture_errors[i]<<")\n";
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}}
