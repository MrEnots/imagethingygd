#pragma once
#include "optimizer.hpp"

namespace art::mask {
// Binary chroma matte. The gap closing recovers the gray/black islands in a
// colorful glitch texture without filling entire enclosed faces.
inline size_t removeChroma(Image& im,int threshold,int gapPercent){
    if(threshold<=0)return 0;
    int w=im.w,h=im.h;
    std::vector<uint8_t> core(im.pixels.size()),horizontal(core.size()),vertical(core.size());
    for(size_t i=0;i<core.size();++i){
        auto p=im.pixels[i];int hi=std::max({p.r,p.g,p.b}),lo=std::min({p.r,p.g,p.b});
        core[i]=p.a>=128 && hi-lo>=threshold;
    }
    int gap=std::max(0,int(std::lround(w*gapPercent/100.)));
    horizontal=vertical=core;
    auto bridge=[&](bool rows,std::vector<uint8_t>& dst){
        int lines=rows?h:w,length=rows?w:h;
        for(int a=0;a<lines;++a){
            auto index=[&](int b){return rows?a*w+b:b*w+a;};
            int last=-1;
            for(int b=0;b<length;++b)if(core[index(b)]){
                if(last>=0&&b-last-1<=gap)for(int c=last+1;c<b;++c)dst[index(c)]=1;
                last=b;
            }
        }
    };
    if(gap>0){bridge(true,horizontal);bridge(false,vertical);}
    size_t removed=0;
    for(size_t i=0;i<core.size();++i){
        if(im.pixels[i].a>=128&&(core[i]||(horizontal[i]&&vertical[i]))){
            im.pixels[i]={0,0,0,0};++removed;
        }
    }
    return removed;
}
}
