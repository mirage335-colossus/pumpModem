#include "runtime.hpp"
#include "datapump/host/protocol.hpp"
#include "../gui/executable_checksum.hpp"
#include <emscripten/emscripten.h>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <utility>

namespace {
std::unique_ptr<datapump::host::Runtime> runtime;
datapump::host::protocol::Decoder decoder;
bool failed=false;
int mutation_result=-1;
template<class Function>int checked(Function function) {
    if(failed)return -1;
    try{function();return 0;}catch(const std::exception& e){std::fprintf(stderr,"Data Pump Wasm: %s\n",e.what());failed=true;if(runtime)runtime->close();return -1;}
}
template<class Function>int mutate(Function function) {
    // Emscripten can lose the C return value during a fiber trampoline.
    // The serialized host consumes a receipt from the completed native call.
    mutation_result=-1;
    return mutation_result=checked(std::move(function));
}
}
extern "C" {
EMSCRIPTEN_KEEPALIVE int datapump_web_set_executable_sha256(const char* checksum,unsigned size) {return mutate([&]{
    if(runtime||!checksum||size!=64||!datapump::gui::set_wasm_executable_sha256({checksum,size}))
        throw std::runtime_error("invalid Wasm executable checksum");
});}
EMSCRIPTEN_KEEPALIVE int datapump_web_create() {return mutate([]{
    if(runtime)throw std::runtime_error("only one application per Wasm Worker is allowed");
    // Runtime creates its private MEMFS staging directory only after the host
    // explicitly selects a file import or export.
    runtime=std::make_unique<datapump::host::Runtime>(std::filesystem::path{});
});}
EMSCRIPTEN_KEEPALIVE int datapump_web_feed(const unsigned char* bytes,unsigned size) {return mutate([&]{
    if(!runtime||!bytes||!size)throw std::runtime_error("invalid Wasm input");
    for(auto& frame:decoder.feed({reinterpret_cast<const std::byte*>(bytes),size}))runtime->accept(frame,true);
});}
EMSCRIPTEN_KEEPALIVE int datapump_web_tick(){return mutate([]{if(runtime)runtime->tick();});}
EMSCRIPTEN_KEEPALIVE int datapump_web_take_mutation_result(){return std::exchange(mutation_result,-1);}
EMSCRIPTEN_KEEPALIVE const unsigned char* datapump_web_output(){if(!runtime)return nullptr;return reinterpret_cast<const unsigned char*>(runtime->output().data());}
EMSCRIPTEN_KEEPALIVE unsigned datapump_web_output_size(){return runtime?static_cast<unsigned>(runtime->output().size()):0;}
EMSCRIPTEN_KEEPALIVE int datapump_web_consume(unsigned size){return checked([&]{if(runtime)runtime->consume(size);});}
EMSCRIPTEN_KEEPALIVE void datapump_web_destroy(){if(runtime)runtime->close();runtime.reset();}
}
