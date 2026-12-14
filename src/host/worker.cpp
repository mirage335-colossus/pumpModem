#include "runtime.hpp"
#include "datapump/host/protocol.hpp"
#include "datapump/host/sandbox.hpp"
#include "datapump/types.hpp"
#include <array>
#include <charconv>
#include <chrono>
#include <csignal>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string_view>
#if defined(__linux__)
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace {
constexpr int native_output_stalled = 71;
constexpr int native_output_closed = 72;
constexpr int native_output_write_failed = 73;
constexpr int native_allocation_failed = 74;
constexpr int native_output_queue_full = 75;

class WorkerFailure : public datapump::Error {
public:
    WorkerFailure(int status, const char* message) : datapump::Error(message), status(status) {}
    int status;
};

struct Workspace {
    std::filesystem::path path;
    ~Workspace(){if(!path.empty()){std::error_code ignored;std::filesystem::remove_all(path,ignored);}}
};
#if defined(__linux__)
void nonblocking(int fd) {
    const int flags=fcntl(fd,F_GETFL);if(flags<0 || fcntl(fd,F_SETFL,flags|O_NONBLOCK)<0)throw datapump::Error("cannot make worker pipe nonblocking");
}
int run(int file_fd,bool simulation,bool require_gpu,bool simulation_only) {
    using namespace datapump;using namespace datapump::host;
    verify_anonymous_pipe(STDIN_FILENO,true);verify_anonymous_pipe(STDOUT_FILENO,false);
    if(file_fd>=0)verify_anonymous_pipe(file_fd,true);
    nonblocking(STDIN_FILENO);nonblocking(STDOUT_FILENO);if(file_fd>=0)nonblocking(file_fd);
    // Private backing files never choose a server pathname. The trusted host
    // may instead complete file selectors using its separate capability pipe.
    std::array<char,40> name{};const std::string pattern="/tmp/datapump-worker-XXXXXX";std::copy(pattern.begin(),pattern.end(),name.begin());
    auto* created=mkdtemp(name.data());if(!created)throw Error("cannot create private worker file workspace");Workspace workspace{created};
    Runtime runtime(workspace.path,simulation,require_gpu,false,simulation_only);protocol::Decoder input,files;
    bool input_open=true,files_open=file_fd>=0;
    using Clock=std::chrono::steady_clock;
    std::optional<Clock::time_point> blocked_output_since;
    std::array<std::byte,65536> bytes{};
    while(!runtime.finished()) {
        runtime.tick();
        auto output=runtime.output();
        std::array<pollfd,3> descriptors{{{input_open?STDIN_FILENO:-1,POLLIN,0},{STDOUT_FILENO,static_cast<short>(output.empty()?0:POLLOUT),0},{files_open?file_fd:-1,POLLIN,0}}};
        const int ready=poll(descriptors.data(),descriptors.size(),10);if(ready<0){if(errno==EINTR)continue;throw Error("worker pipe poll failed");}
        if(descriptors[1].revents&(POLLERR|POLLHUP|POLLNVAL))throw WorkerFailure(native_output_closed,"host output pipe closed");
        bool wrote_output=false;
        if(descriptors[1].revents&POLLOUT) {
            const auto count=write(STDOUT_FILENO,output.data(),output.size());
            if(count>0){runtime.consume(static_cast<std::size_t>(count));wrote_output=true;}
            else if(count<0 && errno!=EINTR && errno!=EAGAIN)throw WorkerFailure(native_output_write_failed,"worker pipe write failed");
        }
        // Start the stall timer only after pending output had a chance to
        // write. A slow application tick can produce output after a long idle
        // interval, and successful writes must clear an earlier blockage.
        if(output.empty() || wrote_output)blocked_output_since.reset();
        else {
            const auto now=Clock::now();
            if(!blocked_output_since)blocked_output_since=now;
            else if(now-*blocked_output_since>std::chrono::seconds(3))throw WorkerFailure(native_output_stalled,"host output pipe stalled");
        }
        for(unsigned i:{0U,2U}) {
            if(descriptors[i].revents&(POLLERR|POLLNVAL))throw Error("host input pipe failed");
            if(!(descriptors[i].revents&(POLLIN|POLLHUP)))continue;
            const auto count=read(descriptors[i].fd,bytes.data(),bytes.size());auto& decoder=i==0?input:files;
            if(count>0)for(auto& frame:decoder.feed(std::span(bytes).first(static_cast<std::size_t>(count))))runtime.accept(frame,i==2);
            else if(count==0){decoder.finish();if(i==0){input_open=false;runtime.close();}else files_open=false;}
            else if(errno!=EINTR&&errno!=EAGAIN)throw Error("worker pipe read failed");
        }
    }
    return 0;
}
#endif
}
int main(int argc,char** argv) {
    bool simulation_only=false;
    try {
        int file_fd=-1;bool simulation=false,require_gpu=false,prefer_gpu=false,version=false,check=false,help=false;
        for(int i=1;i<argc;++i) {
            const std::string_view arg=argv[i];
            if(arg=="--version")version=true;
            else if(arg=="--self-check")check=true;
            else if(arg=="--help")help=true;
            else if(arg=="--simulation")simulation=true;
            else if(arg=="--simulation-only")simulation_only=true;
            else if(arg=="--require-gpu")require_gpu=true;
            else if(arg=="--prefer-gpu")prefer_gpu=true;
            else if(arg=="--file-events-fd"&&i+1<argc) {
                const std::string_view value=argv[++i];const auto result=std::from_chars(value.data(),value.data()+value.size(),file_fd);
                if(result.ec!=std::errc{}||result.ptr!=value.data()+value.size()||file_fd<3)throw datapump::Error("invalid trusted file pipe descriptor");
            }else throw datapump::Error("unknown worker argument");
        }
        if(require_gpu&&prefer_gpu)throw datapump::Error("Choose either --require-gpu or --prefer-gpu");
        std::vector<int> retained{0,1,2};if(file_fd>=0)retained.push_back(file_fd);
        datapump::host::restrict_descriptors(retained);
        datapump::host::install_no_socket_boundary();
        if(version){std::cout<<"Data Pump " DATAPUMP_VERSION " (pipe worker, protocol 1)\n";return 0;}
        if(check){std::cout<<"No-socket worker boundary active; protocol 1\n";return 0;}
        if(help){std::cout<<"Data Pump pipe worker\n  --file-events-fd N  trusted anonymous pipe for host-selected file services\n  --simulation       start in shared application simulation mode\n  --simulation-only  offer the application's simulated modem modes and disable physical audio\n  --prefer-gpu       accepted as a compatibility alias; GPU use is selected automatically when usable\n  --require-gpu      require a GPU receiver for Robust settings\n  --self-check --version\nThe existing host owns HTTP and file selection. stdin/stdout must be anonymous pipes.\n";return 0;}
#if defined(__linux__)
        std::signal(SIGPIPE,SIG_IGN);
        return run(file_fd,simulation,require_gpu,simulation_only);
#else
        throw datapump::Error("no-socket worker is not qualified for this platform");
#endif
    }catch(const std::exception& error){
        std::cerr<<"datapump-worker: "<<error.what()<<'\n';
        if(simulation_only) {
            if(const auto* failure=dynamic_cast<const WorkerFailure*>(&error))return failure->status;
            if(dynamic_cast<const std::bad_alloc*>(&error))return native_allocation_failed;
            if(dynamic_cast<const datapump::host::OutputQueueFull*>(&error))return native_output_queue_full;
        }
        return 1;
    }
}
