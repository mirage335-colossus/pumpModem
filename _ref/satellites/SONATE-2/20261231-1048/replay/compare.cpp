#include "datapump/tunnel/sonate_receiver.hpp"
#include <iostream>
#include <iomanip>
#include <fstream>
#include <sstream>
#include <cmath>
#include <filesystem>
#include <map>
#include <string>
using namespace datapump::tunnel;
int main(int argc,char**argv) {
    // Only compare completed, immutable decision logs. No audio or receiver state.
    std::map<long,std::pair<unsigned long,std::string>> sightings;
    double utc; unsigned long id; std::string info;
    while(std::cin>>id>>utc>>info) {
        auto key=sonate::slot_at(utc).utc;
        if(key<1798714094||key>=1798714478||info.size()!=sonate::field_size)continue;
        sightings[long(key)]={id,info};
    }
    std::cout<<"gateway_id\tkey_epoch_utc\tlog\tposition\tstrong\tvote\tmatch_96_chars\n";
    for(int i=1;i<argc;i++) {
        std::ifstream in(argv[i]);if(!in)return 2;
        std::string line;
        while(std::getline(in,line)) {
            if(!line.starts_with("slot_utc="))continue;
            std::istringstream s(line);std::map<std::string,std::string> m;
            for(std::string p;s>>p;) {
                auto k=p.find('=');if(k!=std::string::npos)m[p.substr(0,k)]=p.substr(k+1);
            }
            const auto key=std::stol(m.at("slot_utc"));
            if(!sightings.contains(key))continue;
            auto slot=sonate::slot_at(key);
            if(slot.utc!=key||slot.position!=std::stoul(m.at("position")))return 3;
            auto proposed=sonate::field(slot.pilot,std::stoul(m.at("value")));
            const auto& [packet,seen]=sightings.at(key);
            const bool matches=std::string(proposed.begin(),proposed.end())==seen;
            std::cout<<packet<<'\t'<<key<<'\t'<<argv[i]<<'\t'<<slot.position<<'\t'
                     <<m.at("field_strong")<<'\t'<<m.at("vote")<<'\t'<<matches<<'\n';
        }
    }
}
