// Offline research utility. Only its generated table is compiled into Data Pump.
#include "datapump/satellite/places.hpp"
#include <tiffio.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <set>
#include <utility>
#include <memory>
#include <stdexcept>
#include <vector>

namespace {
constexpr int width=21600, height=10800;
constexpr int sea=-32768;
std::vector<std::int16_t> grid(width*height);

// NOAA ETOPO 2022 60-second surface, cell registered, north to south.
void read_grid(const char* path) {
    TIFFSetWarningHandler(nullptr);
    std::unique_ptr<TIFF, decltype(&TIFFClose)> tif(TIFFOpen(path,"r"), TIFFClose);
    std::uint32_t w{},h{},tw{},th{};
    std::uint16_t fmt{},bits{},channels{};
    if(!tif || !TIFFGetField(tif.get(),TIFFTAG_IMAGEWIDTH,&w) || w!=width ||
       !TIFFGetField(tif.get(),TIFFTAG_IMAGELENGTH,&h) || h!=height ||
       !TIFFGetField(tif.get(),TIFFTAG_TILEWIDTH,&tw) || tw!=256 ||
       !TIFFGetField(tif.get(),TIFFTAG_TILELENGTH,&th) || th!=256 ||
       !TIFFGetField(tif.get(),TIFFTAG_BITSPERSAMPLE,&bits) || bits!=32 ||
       !TIFFGetField(tif.get(),TIFFTAG_SAMPLESPERPIXEL,&channels) || channels!=1 ||
       !TIFFGetField(tif.get(),TIFFTAG_SAMPLEFORMAT,&fmt) || fmt!=SAMPLEFORMAT_IEEEFP)
        throw std::runtime_error("unexpected ETOPO raster layout");
    std::vector<float> block(256*256);
    for(int y=0;y<height;y+=256) for(int x=0;x<width;x+=256) {
        if(TIFFReadTile(tif.get(),block.data(),x,y,0,0)!=256*256*4)
            throw std::runtime_error("invalid ETOPO tile");
        for(int i=0;i<256&&y+i<height;++i) for(int j=0;j<256&&x+j<width;++j) {
            const auto v=block[i*256+j];
            if(!std::isfinite(v)||v < -12000 || v>9000)
                throw std::runtime_error("invalid ETOPO elevation");
            grid[(y+i)*width+x+j]=std::lround(v);
        }
    }
}

// Offshore elevations are bathymetry. Keep land depressions disconnected
// from the ocean. Wrap the international date line, never the poles.
void mark_ocean() {
    std::deque<int> pending;
    auto add=[&](int index) {
        if(grid[index]<=0 && grid[index]!=sea) {
            grid[index]=sea;
            pending.push_back(index);
        }
    };
    // Narrow straits may disappear at this resolution.
    for(auto [lat,lon]:{std::pair{0,-160},{43,34},{40,28}})
        add((90-lat)*60*width+(lon+180)*60);
    // Enclosed Caspian Sea. Do not use the depth at the bottom.
    for(int y=(90-47)*60;y<(90-36)*60;++y) for(int x=(180+46)*60;x<(180+55)*60;++x)
        if(grid[y*width+x]<-28) grid[y*width+x]=-28;
    // Deep disconnected fjords, straits and enclosed water. This threshold
    // is below the lowest exposed land in the input.
    for(int p=0;p<height*width;++p) if(grid[p]<-500) add(p);
    while(!pending.empty()) {
        const int p=pending.front(),x=p%width;
        pending.pop_front();
        add(p+(x==0?width-1:-1));
        add(p+(x==width-1?1-width:1));
        if(p>=width) add(p-width);
        if(p<width*(height-1)) add(p+width);
    }
}

template<class T>
void emit(const char* declaration, const std::vector<T>& v) {
    std::printf("constexpr %s[]={\n",declaration);
    for(std::size_t i=0;i<v.size();++i) {
        std::printf("%d,",static_cast<int>(v[i]));
        if(i%24==23) std::putchar('\n');
    }
    std::puts("\n};");
}

void coastline() {
    std::vector<int> lines,boundaries;
    for(int y=0;y<height;++y) {
        lines.push_back(boundaries.size());
        bool land=false;
        for(int x=0;x<width;++x) {
            if((grid[y*width+x]!=sea)!=land) {
                boundaries.push_back(x);
                land=!land;
            }
        }
    }
    lines.push_back(boundaries.size());
    emit("std::uint32_t coast_lines",lines);
    emit("std::uint16_t coast_changes",boundaries);
    std::fprintf(stderr,"coastline %zu bytes\n",lines.size()*4+boundaries.size()*2);
}

std::set<int> detailed_cells() {
    std::set<int> fine;
    for(auto& city:datapump::satellite::satellite_places) {
        int y=int((90-city.site.latitude_deg)*10);
        int x=int((180+city.site.longitude_deg)*10);
        for(int j=y-1;j<=y+1;++j) for(int i=x-1;i<=x+1;++i)
            if(j>=0&&j<1800) fine.insert(j*3600+(i+3600)%3600);
    }
    std::vector<int> cells(fine.begin(),fine.end()),values;
    for(auto cell:cells) {
        int tx=(cell%3600)*6,ty=(cell/3600)*6;
        for(int y=ty;y<ty+6;++y) for(int x=tx;x<tx+6;++x) {
            int z=grid[y*width+x];
            values.push_back(z==sea?0:z);
        }
    }
    emit("std::uint32_t fine_tiles",cells);
    emit("std::int16_t fine_elevation",values);
    std::fprintf(stderr,"%zu fine tiles, %zu bytes\n",cells.size(),cells.size()*4+values.size()*2);
    return fine;
}

// Height variation of land samples in the degree square, in metres.
// Finer n x n blocks where coarsening would remove substantial variation.
int resolution(long long count,long long sum,long long squares) {
    constexpr std::array limits{5,15,30,50,75,125,175,250,400,600,1000};
    constexpr std::array sides{1,2,3,4,5,6,6,10,10,12,15,20};
    for(std::size_t i=0;i<limits.size();++i)
        if(squares*count-sum*sum<=count*count*limits[i]*limits[i]) return sides[i];
    return sides.back();
}

void terrain(const std::set<int>& fine) {
    std::vector<int> offsets;
    std::vector<std::pair<int,int>> exceptions;
    std::vector<std::uint8_t> packed;
    std::array<long long,10000> errors{};
    long long absolute=0,squared=0,total=0,max_error=0;
    for(int ty=0;ty<height;ty+=60) for(int tx=0;tx<width;tx+=60) {
        long long count=0,sum=0,squares=0;
        for(int y=ty;y<ty+60;++y) for(int x=tx;x<tx+60;++x) {
            int z=grid[y*width+x];
            if(z==sea) continue;
            ++count;
            sum+=z;
            squares+=z*z;
        }
        offsets.push_back(packed.size());
        if(!count) continue; // marine cells exit before looking up this offset
        const int n=resolution(count,sum,squares), side=60/n;
        std::vector<int> values(n*n,sea);
        int low=9000,high=-500;
        for(int j=0;j<n;++j) for(int i=0;i<n;++i) {
            int c=0,s=0;
            for(int y=0;y<side;++y) for(int x=0;x<side;++x) {
                int z=grid[(ty+j*side+y)*width+tx+i*side+x];
                if(z==sea) continue;
                ++c;s+=z;
            }
            if(c) {
                int z=std::lround(double(s)/c);
                values[j*n+i]=z;
                low=std::min(low,z);
                high=std::max(high,z);
            }
        }
        const int step=std::max(1,(high-low+254)/255);
        packed.push_back(side);
        packed.push_back((low+500)&255);
        packed.push_back((low+500)>>8);
        packed.push_back(step);
        for(auto z:values) packed.push_back(z==sea?0:(z-low+step/2)/step);
        for(int y=ty;y<ty+60;++y) for(int x=tx;x<tx+60;++x) {
            int z=grid[y*width+x];
            if(z==sea) continue;
            const auto code=packed[offsets.back()+4+(y-ty)/side*n+(x-tx)/side];
            int error=fine.count(y/6*3600+x/6)?0:std::abs(low+step*code-z);
            // A small sparse correction list stops a few steep peaks and valleys
            // from moving by whole kilometres when averaged with their neighbours.
            if(error>=700) {
                exceptions.emplace_back(y*width+x,z);
                error=0;
            }
            ++errors.at(error);++total;absolute+=error;squared+=error*error;
            max_error=std::max<long long>(max_error,error);
        }
    }
    std::sort(exceptions.begin(),exceptions.end());
    std::vector<int> indices,altitudes;
    for(auto [index,z]:exceptions) {
        indices.push_back(index);
        altitudes.push_back(z);
    }
    emit("std::uint32_t extreme_cells",indices);
    emit("std::int16_t extreme_elevation",altitudes);
    std::fprintf(stderr,"%zu extreme cells, %zu bytes\n",exceptions.size(),exceptions.size()*6);
    emit("std::uint32_t degree_offsets",offsets);
    // Keep each literal short for portability. No run-time unpack buffer.
    std::puts("constexpr char degree_data[][257]={");
    for(std::size_t i=0;i<packed.size();++i) {
        if(i%256==0) std::putchar('"');
        std::printf("\\%03o",unsigned(packed[i]));
        if(i%256==255 || i+1==packed.size()) std::puts("\",");
    }
    std::puts("};");
    std::fprintf(stderr,"terrain %zu bytes (%zu data)\n",
                 offsets.size()*4+(packed.size()+255)/256*257,packed.size());
    std::fprintf(stderr,"%lld land samples, mean absolute %.2f m, RMS %.2f m, max %lld m\n",
        total,double(absolute)/total,std::sqrt(double(squared)/total),max_error);
    for(int pct:{50,90,95,99}) {
        long long seen=0;
        for(std::size_t i=0;i<errors.size();++i) {
            seen+=errors[i];
            if(seen*100>=total*pct) {
                std::fprintf(stderr,"p%d %zu m\n",pct,i);
                break;
            }
        }
    }
}
}

int main(int argc,char** argv) {
    if(argc!=2) return 1;
    read_grid(argv[1]);
    mark_ocean();
    std::puts("// Derived from NOAA ETOPO 2022, CC0. See _ref/satellite/Astra-6.3/terrain/README.md.");
    coastline();
    terrain(detailed_cells());
    return std::fflush(stdout) || std::ferror(stdout);
}
