#include "gui/matrix/satellite_link.hpp"
#include "datapump/matrix/session.hpp"
#include "datapump/crypto.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace datapump;
using namespace datapump::matrix;
using namespace datapump::gui::matrix_ui;
constexpr unsigned iq_rate=8000;
constexpr double capture_utc=1798715515.;
struct Case {
    const char* name;
    unsigned seconds;
    double utc_shift;
    bool interrupted,replace_tail,negative;
};
constexpr std::array cases{
    Case{"original315",315,0.,false,false,false},
    Case{"cut290",290,0.,true,false,false},
    Case{"rf-tail315",315,0.,false,true,false},
    Case{"wrong-utc315",315,31.,false,false,true},
    Case{"wrong-utc-cut290",290,31.,true,false,true},
    Case{"cut180",180,0.,true,false,true}
};
const char* decision_name(Decision decision) {
    switch(decision) {
    case Decision::data:return "DATA";
    case Decision::quiet:return "QUIET";
    case Decision::uncertain:return "UNCERTAIN";
    case Decision::complete:return "COMPLETE";
    }
    return "UNKNOWN";
}
struct Word {
    std::uint16_t payload;
    std::uint64_t ordinal;
    bool operator==(const Word&) const=default;
};
struct Result {
    std::vector<Word> words;
    unsigned quiet=0,complete=0,uncertain=0,interrupted_words=0;
};
void print_receipt(const char* name,const char* stage,const Receipt& receipt,
                   std::optional<std::size_t> calendar={}) {
    std::cout<<"RECEIPT case="<<name<<" stage="<<stage
        <<" update_index=";
    if(calendar)std::cout<<*calendar;else std::cout<<"none";
    std::cout<<" decision="<<decision_name(receipt.decision)<<" word=";
    if(receipt.payload)std::cout<<*receipt.payload;else std::cout<<"none";
    std::cout<<" ordinal="<<receipt.ordinal<<" first="<<receipt.first_sample
        <<" word_end="<<receipt.word_end_sample<<" scored_through="<<receipt.scored_through
        <<" score="<<receipt.score<<" cutoff="<<receipt.cutoff
        <<" missing_suffix_samples="<<receipt.missing_suffix_samples
        <<" missing_suffix_seconds="<<double(receipt.missing_suffix_samples)/iq_rate
        <<" satellite_pass_end="<<receipt.satellite_pass_end<<std::endl;
}
Result run_case(const Case& test,std::span<const LinkPlan> plans,std::span<const Sample> source,unsigned workers) {
    if(plans.empty())throw std::runtime_error("receiver bank has no public calendar");
    const auto& plan=plans.front();
    const std::size_t count=std::size_t(test.seconds)*iq_rate;
    if(count>source.size())throw std::runtime_error("capture is too short for control");
    std::vector<Sample> modified;
    auto input=source.first(count);
    if(test.replace_tail) {
        constexpr std::size_t from=400*iq_rate,to=290*iq_rate,length=10*iq_rate;
        if(source.size()<from+length)throw std::runtime_error("capture lacks disjoint background segment");
        modified.assign(input.begin(),input.end());
        std::copy_n(source.begin()+from,length,modified.begin()+to);
        input=modified;
    }
    const auto configure_search=[&](Search search) {
        search.compute=Compute::cpu;
        search.workers=workers;
        search.workspace_bytes=1100ULL*1024*1024;
        search.keep_detector=false;
        search.quiet_slots=satellite_quiet_slots;
        search.track_helper=false;
        search.satellite_carrier_tracking=true;
        return search;
    };
    const auto search=configure_search(plan.search);
    std::vector<ReceiveAlternative> alternatives;
    for(std::size_t i=1;i<plans.size();++i) {
        if(plans[i].profile.iq_rate()!=plan.profile.iq_rate())
            throw std::runtime_error("Auto calendars use different IQ rates");
        alternatives.push_back({plans[i].profile,configure_search(plans[i].search)});
    }
    std::cout<<"CASE name="<<test.name<<" genuine_input_samples="<<count
        <<" genuine_input_seconds="<<test.seconds<<" capture_utc="<<capture_utc+test.utc_shift
        <<" utc_shift_seconds="<<test.utc_shift<<" interrupted="<<test.interrupted
        <<" source="<<(test.interrupted?"independent_physical_cut290":"full_recording")
        <<" replacement="<<(test.replace_tail?"290..300_from400..410":"none")
        <<" workers="<<workers<<" workspace_bytes="<<*search.workspace_bytes
        <<" calendar_count="<<plans.size()<<std::endl;
    const auto began=std::chrono::steady_clock::now();
    ReceiveBank bank(plan.profile,Crypto::amateur(),search,alternatives);
    bank.set_capture_utc(UtcTime{std::chrono::nanoseconds{
        std::llround((capture_utc+test.utc_shift)*1.e9)}},.35);
    Result result;
    const auto accept=[&](const Receipt& receipt,const char* stage) {
        print_receipt(test.name,stage,receipt,bank.update_index());
        switch(receipt.decision) {
        case Decision::data:
            if(!receipt.payload)throw std::runtime_error("DATA receipt lacks a word");
            result.words.push_back({*receipt.payload,receipt.ordinal});
            if(receipt.missing_suffix_samples)++result.interrupted_words;
            break;
        case Decision::quiet:++result.quiet;break;
        case Decision::complete:++result.complete;break;
        case Decision::uncertain:++result.uncertain;break;
        }
    };
    const auto emit=[&](std::vector<Receipt> receipts) {
        for(const auto& receipt:receipts)accept(receipt,"stream");
    };
    std::size_t next_progress=30*iq_rate;
    for(std::size_t at=0;at<input.size();) {
        const auto size=std::min<std::size_t>(4096,input.size()-at);
        bank.push_stream_batches(input.subspan(at,size),false,{},0,emit);
        at+=size;
        if(at>=next_progress) {
            const auto processing=bank.processing();
            std::cout<<"PROGRESS case="<<test.name<<" received="<<processing.received
                <<" supplied="<<at<<" scored="<<processing.scored_through
                <<" fill="<<processing.acquisition_fill_samples<<" update_index=";
            if(const auto index=bank.update_index())std::cout<<*index;else std::cout<<"none";
            std::cout<<std::endl;
            next_progress+=30*iq_rate;
        }
    }
    // Drain only real retained samples. No pass boundary or quiet is supplied.
    bank.push_stream_batches({},true,{},0,[&](std::vector<Receipt> receipts) {
        for(const auto& receipt:receipts)accept(receipt,"drain");
    });
    if(test.interrupted) {
        if(const auto receipt=bank.interrupted_data())accept(*receipt,"interrupted_data");
        else std::cout<<"INTERRUPTION_DATA case="<<test.name<<" result=none"<<std::endl;
    }
    const auto processing=bank.processing();
    if(processing.acquisition_observation)
        print_receipt(test.name,"best_observation",*processing.acquisition_observation,bank.update_index());
    std::cout<<"RESULT case="<<test.name<<" received="<<processing.received
        <<" supplied="<<count<<" scored="<<processing.scored_through
        <<" fill="<<processing.acquisition_fill_samples<<" gaps="<<processing.input_gaps
        <<" words="<<result.words.size()<<" interrupted_words="<<result.interrupted_words
        <<" quiet="<<result.quiet<<" uncertain="<<result.uncertain<<" complete="<<result.complete
        <<" calendar_count="<<plans.size()<<" update_index=";
    if(const auto index=bank.update_index())std::cout<<*index;else std::cout<<"none";
    std::cout
        <<" elapsed_seconds="<<std::chrono::duration<double>(std::chrono::steady_clock::now()-began).count()
        <<std::endl;
    return result;
}
}

int main(int argc,char** argv) {
    try {
        std::filesystem::path input="../replay/FW.iq";
        const std::filesystem::path cut_input="FW.iq";
        unsigned workers=4;
        bool automatic=false;
        std::vector<std::string> selected;
        for(int i=1;i<argc;++i) {
            const std::string arg=argv[i];
            if(arg=="--help") {
                std::cout<<"Run from interruption/. Options --auto --iq PATH --workers 1..4 --case NAME (repeatable).\n";
                for(const auto& test:cases)std::cout<<test.name<<'\n';
                return 0;
            }
            if(arg=="--auto") {automatic=true;continue;}
            if(i+1==argc)throw std::runtime_error("missing option value");
            if(arg=="--iq")input=argv[++i];
            else if(arg=="--workers")workers=unsigned(std::stoul(argv[++i]));
            else if(arg=="--case")selected.emplace_back(argv[++i]);
            else throw std::runtime_error("unknown option");
        }
        if(!workers||workers>4)throw std::runtime_error("workers must be 1..4");
        for(const auto& name:selected)
            if(std::ranges::none_of(cases,[&](const auto& test){return name==test.name;}))
                throw std::runtime_error("unknown case "+name);
        const auto load_iq=[](const std::filesystem::path& path,std::uint64_t expected_bytes) {
            std::ifstream file(path,std::ios::binary|std::ios::ate);
            if(!file)throw std::runtime_error("cannot open genuine IQ capture "+path.string());
            const auto bytes=file.tellg();
            if(bytes<=0||std::uint64_t(bytes)!=expected_bytes||std::uint64_t(bytes)%sizeof(Sample))
                throw std::runtime_error("IQ size differs from kept capture "+path.string());
            std::vector<Sample> data(std::uint64_t(bytes)/sizeof(Sample));
            file.seekg(0);
            if(!file.read(reinterpret_cast<char*>(data.data()),bytes))throw std::runtime_error("incomplete IQ file read");
            return data;
        };
        const auto source=load_iq(input,31214528);
        const auto cut_source=load_iq(cut_input,18560000);
        if(cut_source.size()!=290*iq_rate)throw std::runtime_error("independent physical cut is not exactly 290 seconds");
        const auto found=std::ranges::find(satellite::catalog(),39444,&satellite::Mode::norad);
        if(found==satellite::catalog().end())throw std::runtime_error("AO-73 missing from catalog");
        SatelliteSettings settings;
        settings.fill_pass=true;
        const auto plans=pass_receive_plans(*found,435142000.,settings);
        const auto candidate=std::ranges::find_if(plans,[](const auto& plan){return std::abs(plan.word_seconds-286.72)<.01;});
        if(candidate==plans.end())throw std::runtime_error("public 286.72 s plan unavailable");
        // Preserve pass_receive_plans' ordinary priority. No recovered word
        // or selected address chooses or reorders an Auto calendar.
        const std::vector<LinkPlan> selected_plans=automatic?plans:std::vector<LinkPlan>{*candidate};
        if(automatic&&selected_plans.size()!=5)throw std::runtime_error("public five-calendar Auto bank changed");
        for(const auto& plan:selected_plans)
            if(plan.profile.iq_rate()!=iq_rate)throw std::runtime_error("public plan IQ rate differs from kept recording");
        std::cout<<std::fixed<<std::setprecision(9)
            <<"INPUT role=full_recording path="<<std::filesystem::absolute(input)
            <<" bytes="<<source.size()*sizeof(Sample)<<" frames="<<source.size()
            <<" seconds="<<double(source.size())/iq_rate<<" iq_rate="<<iq_rate
            <<" epoch="<<capture_utc<<" expected_word=none expected_ordinal=none\n"
            <<"INPUT role=independent_physical_cut290 path="<<std::filesystem::absolute(cut_input)
            <<" bytes="<<cut_source.size()*sizeof(Sample)<<" frames="<<cut_source.size()
            <<" seconds="<<double(cut_source.size())/iq_rate<<" iq_rate="<<iq_rate
            <<" epoch="<<capture_utc<<" expected_word=none expected_ordinal=none\n"
            <<"BANK mode="<<(automatic?"auto":"single")<<" calendar_count="<<selected_plans.size()
            <<" public_priority=unchanged shared_workspace_bytes="<<1100ULL*1024*1024<<std::endl;
        for(std::size_t i=0;i<selected_plans.size();++i) {
            const auto& plan=selected_plans[i];
            std::cout<<"PLAN update_index="<<i<<" word_seconds="<<plan.word_seconds
                <<" looks="<<plan.profile.mfsk_looks<<" copies="<<plan.profile.copies
                <<" depth="<<plan.profile.mfsk_interleave_depth()<<" iq_rate="<<plan.profile.iq_rate()
                <<" address_step="<<plan.profile.address_step()
                <<" opening_period_ns="<<plan.profile.utc_opening_period().count()
                <<" carrier_radius="<<plan.search.carrier_radius_hz
                <<" estimated_receiver_work="<<plan.estimated_receiver_work
                <<" quiet_slots="<<satellite_quiet_slots<<std::endl;
        }
        std::optional<Result> baseline;
        bool passed=true;
        for(const auto& test:cases) {
            if(!selected.empty()&&std::ranges::find(selected,test.name)==selected.end())continue;
            const auto result=run_case(test,selected_plans,test.interrupted?cut_source:source,workers);
            bool accepted=result.complete==0;
            if(test.negative)accepted=accepted&&result.words.empty();
            else if(std::string_view(test.name)=="original315") {
                accepted=accepted&&!result.words.empty()&&result.interrupted_words==0;
                baseline=result;
            } else if(test.interrupted) {
                accepted=accepted&&!result.words.empty()&&result.interrupted_words>0;
            }
            // Compare observed words only after blind scoring. These values
            // never enter the receiver or its acquisition configuration.
            if(!test.negative&&baseline&&std::string_view(test.name)!="original315")
                for(const auto& word:result.words)
                    accepted=accepted&&std::ranges::find(baseline->words,word)!=baseline->words.end();
            std::cout<<"CHECK case="<<test.name<<" outcome="<<(accepted?"PASS":"FAIL")
                <<" baseline_word_comparison="<<(baseline?"available":"unavailable")<<std::endl;
            passed=passed&&accepted;
        }
        std::cout<<"CHECK_ALL outcome="<<(passed?"PASS":"FAIL")<<std::endl;
        return passed?0:1;
    } catch(const std::exception& e) {
        std::cerr<<"Native interruption controls failed "<<e.what()<<std::endl;
        return 2;
    }
}
