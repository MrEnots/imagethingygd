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
    // A glitch checker contains legitimate black and white cells that have
    // no chroma themselves. Recover compact near-black/white components
    // whose perimeter is substantially adjacent to colored texture. Avoid
    // unbounded black backgrounds and ordinary mid-gray faces.
    if(gap>0){
        std::vector<uint8_t> seen(core.size()),extra(core.size());
        auto matte=[&](int i){return core[i]||(horizontal[i]&&vertical[i]);};
        auto tone=[&](int i){
            auto p=im.pixels[i];if(p.a<128||matte(i))return 0;
            int hi=std::max({p.r,p.g,p.b}),lo=std::min({p.r,p.g,p.b});
            if(hi<=48)return 1;if(lo>=205)return 2;return 0;
        };
        for(int i=0;i<int(core.size());++i){
            if(seen[i])continue;int t=tone(i);seen[i]=1;if(!t)continue;
            std::vector<int> q{i};int perimeter=0,touch=0;
            for(size_t k=0;k<q.size();++k){
                int v=q[k],x=v%w,y=v/w;
                for(auto [dx,dy]:std::array<std::pair<int,int>,4>{{{1,0},{-1,0},{0,1},{0,-1}}}){
                    int nx=x+dx,ny=y+dy;
                    if(nx<0||nx>=w||ny<0||ny>=h){++perimeter;continue;}
                    int j=ny*w+nx;
                    if(tone(j)==t){if(!seen[j]){seen[j]=1;q.push_back(j);}}
                    else{++perimeter;if(matte(j))++touch;}
                }
            }
            if(q.size()<=size_t(gap)*gap*5&&q.size()<=core.size()/8&&touch>=4&&touch*5>=perimeter)
                for(int v:q)extra[v]=1;
        }
        for(size_t i=0;i<core.size();++i)if(extra[i])core[i]=1;
    }
    size_t removed=0;
    for(size_t i=0;i<core.size();++i){
        if(im.pixels[i].a>=128&&(core[i]||(horizontal[i]&&vertical[i]))){
            im.pixels[i]={0,0,0,0};++removed;
        }
    }
    return removed;
}
}

