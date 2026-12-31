#pragma once
#include "datapump/tunnel/sonate_receiver.hpp"
#include <iostream>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <stdexcept>
#include <vector>
#include <cmath>
#include <string>
#include <cstdint>
#include <algorithm>
#include <array>
using namespace datapump::tunnel;
namespace sn=datapump::tunnel::sonate;
constexpr std::int64_t start_key=1798714094;
using Train=std::array<sn::Decision,sn::slots>;
inline sn::Slot key(unsigned i){ return sn::slot_at(start_key+sn::spacing*i); }
inline Train local_train(){
    std::ifstream in("../station/preclose/decisions.tsv");
    std::string l;
    if(!std::getline(in,l)) throw std::runtime_error("missing GUI decisions");
    Train t{};
    unsigned n=0;
    while(std::getline(in,l)){
        std::istringstream s(l); std::int64_t k; std::string tm,num; unsigned pos,flag;
        sn::Decision d;
        if(!(s>>k>>tm>>num>>pos>>d.slot>>d.value>>d.vote>>d.ratio>>d.delay>>d.hz>>d.seconds>>d.polarity>>d.tracked>>flag))throw std::runtime_error("bad local row");
        if(num=="pre")continue;
        if(n>=t.size()||n+1!=std::stoul(num)||key(n).utc!=k||pos!=key(n).position||d.slot!=key(n).pilot||flag!=d.strong())throw std::runtime_error("GUI calendar/classification mismatch");
        t[n++]=d;
    }
    if(n!=93) throw std::runtime_error("incomplete local archive");
    return t;
}
inline sn::Evidence local_strong(){
    sn::Evidence e; auto t=local_train();
    for(unsigned i=0;i<t.size();++i)if(t[i].strong())e.add(key(i).position,t[i]);
    if(e.strong()!=53)throw std::runtime_error("local count mismatch");
    return e;
}
inline void report_message(const sn::Reception& r){
    if(!r.message)return;
    std::cout<<"delivery_utc="<<std::int64_t(r.slot.utc)<<" prior="<<r.continuation<<" ranked="<<r.ranked<<" refined="<<r.refined<<" page_utc="<<r.message->utc<<" length="<<r.message->bytes.size()<<" signed="<<r.message->authenticated<<" text_hex=";
    for(auto b:r.message->bytes)std::cout<<std::hex<<std::setfill('0')<<std::setw(2)<<unsigned(b);
    std::cout<<std::dec<<'\n';
}
