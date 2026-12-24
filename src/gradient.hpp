#pragma once
#include "optimizer.hpp"
#include <functional>

namespace art::gradient {
// Fixed shared-vertex mesh; each cell is one native 4-vertex gradient.
// Quantized grayscale channels are shared across the entire clip.
struct Change {int frame,cell,top,bottom;bool horizontal=false;}; // top == -1: turn off
struct Mesh {int cols=0,rows=0;std::vector<Change> changes;size_t cellsDrawn=0;double loss=0;};
inline constexpr int levels=16;
inline int value(int i){return i*17;}
inline int quantize(double v){return std::clamp(int(std::lround(v/17.)),0,levels-1);}
inline std::optional<std::pair<int,int>> fit(Image const& im,Rect r,double& loss,bool horizontal=false){
    int w=r.X-r.x,h=r.Y-r.y;
    if(w<12||h<12)return {};
    auto axis=[&](int x,int y){return horizontal?(x-r.x+.5)/w:(y-r.y+.5)/h;};
    double s=0,st=0,stt=0,svt=0;int n=w*h;
    for(int y=r.y;y<r.Y;++y)for(int x=r.x;x<r.X;++x){
        auto p=im.pixels[y*im.w+x];double t=axis(x,y);
        if(p.a<128||std::max({p.r,p.g,p.b})-std::min({p.r,p.g,p.b})>12)return {};
        double v=(int(p.r)+p.g+p.b)/3.;s+=v;st+=t;stt+=t*t;svt+=v*t;
    }
    double slope=(n*svt-st*s)/(n*stt-st*st),offset=(s-slope*st)/n;
    int a=quantize(offset),b=quantize(offset+slope);
    if(std::abs(value(a)-value(b))<34)return {}; // avoid gradients for flat color
    loss=0;
    for(int y=r.y;y<r.Y;++y)for(int x=r.x;x<r.X;++x){
        double v=value(a)+(value(b)-value(a))*axis(x,y);
        auto p=im.pixels[y*im.w+x];
        for(int c:{p.r,p.g,p.b}){
            double d=c-v;if(std::abs(d)>25)return {};
            loss+=d*d;
        }
    }
    if(std::sqrt(loss/(3*n))>8)return {};
    return std::pair{a,b};
}
inline Mesh extract(std::vector<Image>& frames,std::function<void(int,int)> progress={}){
    Mesh mesh;if(frames.empty())return mesh;
    int w=frames.front().w,h=frames.front().h;
    mesh.cols=std::clamp(w/24,1,12);mesh.rows=std::clamp(h/24,1,8);
    std::vector<std::tuple<int,int,bool>> previous(mesh.cols*mesh.rows,{-1,-1,false});
    for(int f=0;f<int(frames.size());++f){
        if(progress)progress(f,int(frames.size()));
        auto& im=frames[f];
        for(int y=0;y<mesh.rows;++y)for(int x=0;x<mesh.cols;++x){
            int cell=y*mesh.cols+x;
            Rect r{x*w/mesh.cols,y*h/mesh.rows,(x+1)*w/mesh.cols,(y+1)*h/mesh.rows};
            double loss=0,otherLoss=0;auto result=fit(im,r,loss);auto other=fit(im,r,otherLoss,true);
            bool horizontal=other&&(!result||otherLoss<loss);
            if(horizontal){result=other;loss=otherLoss;}
            auto pair=result.value_or(std::pair{-1,-1});
            auto key=std::tuple{pair.first,pair.second,horizontal};
            if(key!=previous[cell])mesh.changes.push_back({f,cell,pair.first,pair.second,horizontal});
            previous[cell]=key;
            if(!result)continue;
            ++mesh.cellsDrawn;mesh.loss+=loss;
            for(int yy=r.y;yy<r.Y;++yy)for(int xx=r.x;xx<r.X;++xx)im.pixels[yy*w+xx]={0,0,0,0};
        }
    }
    for(int cell=0;cell<int(previous.size());++cell)if(std::get<0>(previous[cell])>=0)mesh.changes.push_back({int(frames.size()),cell,-1,-1});
    return mesh;
}
}
