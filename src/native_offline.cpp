#include "datapump/offline.hpp"
#include "native_offline_policy.hpp"

#include <atomic>
#include <cerrno>
#include <stdexcept>
#include <system_error>

#if defined(__linux__)
#include <cstddef>
#include <cstdlib>
#include <dirent.h>
#include <linux/audit.h>
#include <linux/seccomp.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace datapump::offline {
namespace {
#if defined(__linux__)
std::atomic<bool> installed{false};
[[noreturn]] void fail(const char* message) {
    throw std::system_error(errno,std::generic_category(),message);
}
void close_inherited_network_sockets() {
    DIR* directory=opendir("/proc/self/fd");
    if(!directory)fail("cannot inspect inherited descriptors for offline startup");
    const int listing=dirfd(directory);
    std::vector<int> unwanted;
    int error=0;
    while(true) {
        errno=0;
        const auto* entry=readdir(directory);
        if(!entry) {error=errno;break;}
        char* end=nullptr;
        const auto value=std::strtol(entry->d_name,&end,10);
        if(!end||*end||value<0||value>2147483647||value==listing)continue;
        const int fd=static_cast<int>(value);
        struct stat st{};
        if(fstat(fd,&st)!=0) {if(errno==EBADF)continue;error=errno;break;}
        if(!S_ISSOCK(st.st_mode))continue;
        int family=0,listening=0;
        socklen_t size=sizeof(family);
        if(getsockopt(fd,SOL_SOCKET,SO_DOMAIN,&family,&size)!=0) {error=errno;break;}
        size=sizeof(listening);
        if(getsockopt(fd,SOL_SOCKET,SO_ACCEPTCONN,&listening,&size)!=0) {error=errno;break;}
        if(family!=AF_UNIX||listening)unwanted.push_back(fd);
    }
    if(closedir(directory)!=0&&!error)error=errno;
    if(error) {errno=error;fail("cannot classify inherited sockets for offline startup");}
    for(int fd:unwanted)
        if(close(fd)!=0&&errno!=EBADF&&errno!=EINTR)fail("cannot close inherited network socket");
}
#endif
}

#if defined(__linux__)
std::vector<sock_filter> native_filter() {
#if defined(__x86_64__)
    constexpr auto architecture=AUDIT_ARCH_X86_64;
#elif defined(__aarch64__)
    constexpr auto architecture=AUDIT_ARCH_AARCH64;
#elif defined(__arm__)
    constexpr auto architecture=AUDIT_ARCH_ARM;
#elif defined(__i386__)
    constexpr auto architecture=AUDIT_ARCH_I386;
#else
    throw std::runtime_error("native offline boundary has no policy for this Linux architecture");
    return {};
#endif
#if defined(__x86_64__) || defined(__aarch64__) || defined(__arm__) || defined(__i386__)
    std::vector<sock_filter> filters{
        BPF_STMT(BPF_LD|BPF_W|BPF_ABS,offsetof(seccomp_data,arch)),
        BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,architecture,1,0),
        BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_KILL_PROCESS),
        BPF_STMT(BPF_LD|BPF_W|BPF_ABS,offsetof(seccomp_data,nr)),
    };
    const auto deny=[&](int call) {
        filters.push_back(BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,static_cast<unsigned>(call),0,1));
        filters.push_back(BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ERRNO|EPERM));
    };
#if defined(__x86_64__)
    filters.push_back(BPF_JUMP(BPF_JMP|BPF_JSET|BPF_K,0x40000000,0,1));
    filters.push_back(BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ERRNO|EPERM));
#endif
    // Local GUI, audio and private helper IPC need Unix client sockets.
    // Never dereference a sockaddr pointer in a syscall filter.
    const auto unix_only=[&](int call) {
        filters.push_back(BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,static_cast<unsigned>(call),0,4));
        filters.push_back(BPF_STMT(BPF_LD|BPF_W|BPF_ABS,offsetof(seccomp_data,args[0])));
        filters.push_back(BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,AF_UNIX,0,1));
        filters.push_back(BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ALLOW));
        filters.push_back(BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ERRNO|EPERM));
    };
#ifdef SYS_socket
    unix_only(SYS_socket);
#endif
#ifdef SYS_socketpair
    unix_only(SYS_socketpair);
#endif
#ifdef SYS_socketcall
    deny(SYS_socketcall);
#endif
#ifdef SYS_bind
    deny(SYS_bind);
#endif
#ifdef SYS_listen
    deny(SYS_listen);
#endif
#ifdef SYS_accept
    deny(SYS_accept);
#endif
#ifdef SYS_accept4
    deny(SYS_accept4);
#endif
#ifdef SYS_io_uring_setup
    deny(SYS_io_uring_setup);
    deny(SYS_io_uring_enter);
    deny(SYS_io_uring_register);
#endif
#ifdef SYS_pidfd_getfd
    deny(SYS_pidfd_getfd);
#endif
#ifdef SYS_ptrace
    deny(SYS_ptrace);
#endif
#ifdef SYS_bpf
    deny(SYS_bpf);
#endif
    filters.push_back(BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ALLOW));
    return filters;
#endif
}
#endif

void enforce() {
#if defined(__linux__)
    if(installed.load(std::memory_order_acquire))return;
    auto filters=native_filter();
    sock_fprog program{static_cast<unsigned short>(filters.size()),filters.data()};
    if(prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0)!=0)fail("cannot set native offline privileges");
    // TSYNC also covers any threads a runtime started before the entry point.
    // A positive result names an unsynchronized thread and is a failure too.
    const auto result=syscall(SYS_seccomp,SECCOMP_SET_MODE_FILTER,SECCOMP_FILTER_FLAG_TSYNC,&program);
    if(result!=0) {
        if(result>0)errno=EBUSY;
        fail("cannot install required native offline boundary");
    }
    close_inherited_network_sockets();
    installed.store(true,std::memory_order_release);
#endif
}
bool enforced() {
#if defined(__linux__)
    return installed.load(std::memory_order_acquire)&&
        prctl(PR_GET_SECCOMP)==SECCOMP_MODE_FILTER&&prctl(PR_GET_NO_NEW_PRIVS,0,0,0,0)==1;
#else
    return false;
#endif
}
}
