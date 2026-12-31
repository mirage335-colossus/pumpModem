#pragma once
#include "datapump/execution.hpp"
#include "datapump/execution_resources.hpp"

#include <algorithm>
#include <array>
#include <exception>

namespace datapump::tunnel::detail {
// Each lane owns its scratch until the join. The caller runs lane zero.
// Keep serial search available when sharing a single workspace is cheaper.
template<unsigned Limit,class Search>
void search_tasks(unsigned count,const Search& search) {
    const auto lanes=std::min({Limit,count,execution::host_resources(false).hardware_threads});
    if(lanes<2) {search(0,1);return;}
    std::array<std::exception_ptr,Limit> errors{};
    const auto run=[&](unsigned i) {
        try {search(i,lanes);}
        catch(...) {errors[i]=std::current_exception();}
    };
    std::array<execution::Task,Limit-1> helpers;
    for(unsigned i=1;i<lanes;++i)helpers[i-1]=execution::Task(run,i);
    run(0);
    for(unsigned i=1;i<lanes;++i)helpers[i-1].join();
    for(auto error:errors)if(error)std::rethrow_exception(error);
}
}
