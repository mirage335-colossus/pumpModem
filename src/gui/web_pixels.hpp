#pragma once
#include "bitmap.hpp"
#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

namespace datapump::gui::web::detail {
inline constexpr int bitmap_width_limit=640,bitmap_height_limit=320;
inline constexpr int bitmap_pixel_limit=bitmap_width_limit*bitmap_height_limit;
inline constexpr int matrix_scope_width_limit=1280;

inline std::pair<int,int> bounded_bitmap_extent(int width,int height,bool wide_scope) {
    const int w=std::clamp(width,1,wide_scope?matrix_scope_width_limit:bitmap_width_limit);
    const int h=std::clamp(height,1,std::min(bitmap_height_limit,bitmap_pixel_limit/w));
    return {w,h};
}

inline BitmapImage render_bitmap(const BitmapSource& source,int width,int height,bool use_color,bool wide_scope=false) {
    const auto [w,h]=bounded_bitmap_extent(width,height,wide_scope);
    BitmapImage image(w,h,PixelFormat::rgb24);
    // Preserve the same startup blanks and time window as native adapters.
    const auto request=full_bitmap_request(w,h,false,true);
    source.paint(request,[&](unsigned x,unsigned y,PixelBlock block){image.blit(x,y,block);},use_color);
    return image;
}
// Lossless independent RGB runs keep flat plot backgrounds off the relay.
// A bounded raw fallback avoids expanding noisy images.
inline std::vector<unsigned char> rgb_runs(const std::vector<unsigned char>& pixels) {
    std::vector<unsigned char> runs;runs.reserve(pixels.size());
    for(std::size_t at=0;at<pixels.size();) {
        std::size_t count=1;
        while(count<256&&at+count*3<pixels.size()&&
              pixels[at]==pixels[at+count*3]&&pixels[at+1]==pixels[at+count*3+1]&&pixels[at+2]==pixels[at+count*3+2])++count;
        runs.push_back(static_cast<unsigned char>(count-1));
        runs.insert(runs.end(),pixels.begin()+at,pixels.begin()+at+3);at+=count*3;
        if(runs.size()>=pixels.size())return {};
    }
    return runs;
}
}
