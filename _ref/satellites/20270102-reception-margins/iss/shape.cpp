// Offline sensitivity contrast. No radio, telemetry or receiver answers enter these controls.
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <vector>
namespace fs=std::filesystem;
constexpr std::size_t start=927743, quarter=160*1536, length=4*quarter, count=7967999;
using Energy=std::array<double,4>;
void require(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
auto read(const fs::path& dir){
    static_assert(std::endian::native==std::endian::little && sizeof(float)==4);
    auto file=dir/"capture.f32le";
    require(fs::file_size(file)==4*count,"unexpected file length");
    std::vector<float> x(count);
    std::ifstream in(file,std::ios::binary);
    require(bool(in.read(reinterpret_cast<char*>(x.data()),4*count)),"short read");
    return x;
}
double sum(Energy x){return x[0]+x[1]+x[2]+x[3];}
int main(int argc,char**argv)try{
    require(argc==2,"shape TRIALS");
    const fs::path root=argv[1];
    auto bg=read(root/"OR-0"),ref=read(root/"weaker");
    Energy source{},floor{};
    for(std::size_t i=0;i<count;++i){
        bg[i]*=.5f;
        if(i>=start&&i<start+length){
            const auto q=(i-start)/quarter;
            const double x=double(ref[i])-bg[i];
            source[q]+=x*x;
            floor[q]+=double(bg[i])*bg[i];
        }
    }
    const Energy weights{0.,std::pow(10.,-.638),std::pow(10.,-.015),std::pow(10.,.331)};
    Energy weighted{};
    for(int j=0;j<4;++j)weighted[j]=weights[j]*source[j];
    const double adjust=sum(source)/sum(weighted);
    std::cout<<std::setprecision(12)
        <<"trial\tquarter_0_all\tlinear_gain\tbackground_sum_sq\tadded_sum_sq\tadded_over_background_db\tscale_error_db\n";
    for(std::string trial:{"weaker","late16","flat1765","late1765"}){
        const bool late=trial.starts_with("late");
        const double factor=trial.ends_with("1765")?std::pow(10.,-1.65/20.):1.;
        Energy gains{};
        for(int j=0;j<4;++j)gains[j]=factor*(late?std::sqrt(weights[j]*adjust):1.);
        auto mix=ref;
        if(trial!="weaker"){
            auto dir=root/trial;
            require(fs::create_directory(dir),"output already exists");
            for(auto file:{"capture.tsv","session.txt"})fs::copy_file(root/"weaker"/file,dir/file);
            std::ofstream label(dir/"SYNTHETIC.txt");
            label<<"Synthetic ISS FM control only. Same padded Oregon background, trial "<<trial<<"\n";
            for(std::size_t i=0;i<count;++i){
                // Carry each endpoint gain through the short measured IF filter tail.
                const auto q=i<start?0:std::min(std::size_t(3),(i-start)/quarter);
                mix[i]=float(bg[i]+gains[q]*(double(ref[i])-bg[i]));
            }
            std::ofstream out(dir/"capture.f32le",std::ios::binary);
            out.write(reinterpret_cast<char*>(mix.data()),4*count);
            out.close();require(bool(out),"write failed");
            mix=read(dir);
        }
        Energy added{};
        for(std::size_t i=0;i<count;++i){
            require(std::isfinite(mix[i]) && std::abs(mix[i])<=1.,"invalid or clipped PCM");
            if(i<start||i>=start+length)continue;
            const auto q=(i-start)/quarter;
            const double delta=double(mix[i])-bg[i];
            if(late && q==0)require(delta==0.,"wanted energy in muted quarter");
            added[q]+=delta*delta;
        }
        for(int j=-1;j<4;++j){
            const double a=j<0?sum(added):added[j], b=j<0?sum(floor):floor[j];
            const double expected=j<0?sum(source)*factor*factor:source[j]*gains[j]*gains[j];
            const double error=expected?10*std::log10(a/expected):0.;
            require(std::abs(error)<1.e-5,"PCM energy mismatch");
            std::cout<<trial<<'\t'<<j+1<<'\t'<<(j<0?factor:gains[j])<<'\t'<<b<<'\t'<<a<<'\t'
                <<10*std::log10(a/b)<<'\t'<<error<<'\n';
        }
    }
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}
