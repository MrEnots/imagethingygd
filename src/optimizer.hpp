#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <locale>
#include <map>
#include <optional>
#include <queue>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

namespace art {
struct Pixel { uint8_t r,g,b,a; };
struct Image { int w,h; std::vector<Pixel> pixels; Pixel at(int x,int y) const {return pixels.at(y*w+x);} };
struct Rect {int x,y,X,Y; int area()const{return (X-x)*(Y-y);} };
struct Shape {Rect box; Pixel color;};
struct Stat {double loss; std::optional<Pixel> color;};
struct Result {std::vector<Shape> shapes; double loss; std::string method;};
constexpr double alphaLoss=3.*255*255;

class Integral {
    using Data=std::array<int64_t,5>;
    int stride;std::vector<Data> data;
public:
    explicit Integral(Image const& im):stride(im.w+1),data(size_t(stride)*(im.h+1)){
        for(int y=0;y<im.h;++y){
            Data acc{};
            for(int x=0;x<im.w;++x){
                auto p=im.at(x,y);int a=p.a>=128;
                Data v{p.r*a,p.g*a,p.b*a,a,(p.r*p.r+p.g*p.g+p.b*p.b)*a};
                int i=(y+1)*stride+x+1;
                for(int j=0;j<5;++j){acc[j]+=v[j];data[i][j]=data[i-stride][j]+acc[j];}
            }
        }
    }
    Stat get(Rect q) const{
        Data s{};int a=q.y*stride+q.x,b=q.y*stride+q.X,c=q.Y*stride+q.x,d=q.Y*stride+q.X;
        for(int i=0;i<5;++i)s[i]=data[d][i]-data[b][i]-data[c][i]+data[a][i];
        auto [r,g,bl,n,sq]=s;
        if(!n)return {0,std::nullopt};
        auto ch=[&](int64_t v){return uint8_t(std::lround(double(v)/n));};
        Pixel col{ch(r),ch(g),ch(bl),255};
        double loss=double(sq)-2.*(r*col.r+g*col.g+bl*col.b)+double(n)*(col.r*col.r+col.g*col.g+col.b*col.b)+(q.area()-n)*alphaLoss;
        double omit=n*alphaLoss;
        if(omit<loss)return {omit,std::nullopt};
        return {std::max(0.,loss),col};
    }
};
struct Cut {double gain=-1, parentLoss=0;int balance=0,key=0;Rect a{},b{};Stat sa{},sb{};};
struct Priority{bool operator()(Cut const& a,Cut const& b)const{
    return std::tie(a.gain,a.parentLoss,a.balance)<std::tie(b.gain,b.parentLoss,b.balance);
}};
inline std::vector<Shape> adaptive(Image const& im,int budget){
    Integral table(im);std::map<int,std::pair<Rect,Stat>> leaves;
    std::priority_queue<Cut,std::vector<Cut>,Priority> work;int next=0,count=0;
    auto push=[&](Rect box,Stat s){
        int key=next++;leaves.emplace(key,std::pair{box,s});count+=s.color.has_value();
        if(s.loss<=0)return;
        Cut best;best.key=key;best.parentLoss=s.loss;
        for(int ax=0;ax<2;++ax){
            int lo=ax?box.y:box.x,hi=ax?box.Y:box.X;
            for(int k=lo+1;k<hi;++k){
                Rect a=box,b=box;if(ax){a.Y=k;b.y=k;}else{a.X=k;b.x=k;}
                auto sa=table.get(a),sb=table.get(b);double gain=std::max(0.,s.loss-sa.loss-sb.loss);
                int balance=std::min(k-lo,hi-k);
                if(std::tie(gain,balance)>std::tie(best.gain,best.balance)){
                    best.gain=gain;best.balance=balance;best.a=a;best.b=b;best.sa=sa;best.sb=sb;
                }
            }
        }
        if(best.gain>=0)work.push(best);
    };
    Rect all{0,0,im.w,im.h};push(all,table.get(all));
    while(!work.empty()){
        auto c=work.top();work.pop();auto it=leaves.find(c.key);
        if(it==leaves.end())continue;
        int old=it->second.second.color.has_value();
        int delta=int(c.sa.color.has_value())+int(c.sb.color.has_value())-old;
        if(count+delta>budget)continue;
        leaves.erase(it);count-=old;push(c.a,c.sa);push(c.b,c.sb);
    }
    std::vector<Shape> out;
    for(auto const& [k,p]:leaves)if(p.second.color)out.push_back({p.first,*p.second.color});
    return out;
}
inline int quant(int c,int step){return std::clamp(int(std::lround(double(c)/step))*step,0,255);}
inline std::vector<Shape> merged(Image const& im,int step,bool transpose,int budget){
    int w=transpose?im.h:im.w,h=transpose?im.w:im.h;
    auto color=[&](int x,int y){
        Pixel p=transpose?im.at(y,x):im.at(x,y);
        return p.a<128?-1:(quant(p.r,step)<<16)|(quant(p.g,step)<<8)|quant(p.b,step);
    };
    using Key=std::tuple<int,int,int>;std::map<Key,int> active;std::vector<Shape> out;
    auto emit=[&](Key key,int start,int end){
        auto [x,X,c]=key;Rect q{x,start,X,end};if(transpose)q={start,x,end,X};
        out.push_back({q,{uint8_t(c>>16),uint8_t(c>>8),uint8_t(c),255}});
    };
    for(int y=0;y<h;++y){
        std::map<Key,int> row;
        for(int x=0;x<w;){
            int c=color(x,y),end=x+1;while(end<w&&color(end,y)==c)++end;
            if(c>=0){Key key{x,end,c};auto it=active.find(key);row[key]=it==active.end()?y:it->second;if(it!=active.end())active.erase(it);}
            x=end;
        }
        for(auto const& [key,start]:active)emit(key,start,y);
        active=std::move(row);
        if(out.size()+active.size()>size_t(budget))return {};
    }
    for(auto const& [key,start]:active)emit(key,start,h);
    // Recolor each merged region with the exact average of its source pixels.
    Integral table(im);
    for(auto& s:out){auto stat=table.get(s.box);if(stat.color)s.color=*stat.color;}
    return out;
}
inline double score(Image const& im,std::vector<Shape> const& shapes){
    std::vector<Pixel> rendered(im.pixels.size());
    for(auto const& s:shapes)
        for(int y=s.box.y;y<s.box.Y;++y)
            for(int x=s.box.x;x<s.box.X;++x)rendered[y*im.w+x]=s.color;
    double loss=0;
    for(size_t i=0;i<rendered.size();++i){
        auto a=im.pixels[i],b=rendered[i];
        if((a.a>=128)!=(b.a>=128)){loss+=alphaLoss;continue;}
        if(a.a<128)continue;
        int r=int(a.r)-b.r,g=int(a.g)-b.g,bl=int(a.b)-b.b;loss+=r*r+g*g+bl*bl;
    }
    return loss;
}
inline Result optimize(Image const& im,int budget){
    if(im.w<1||im.h<1||im.w>512||im.h>512||im.pixels.size()!=size_t(im.w)*im.h||budget<1||budget>10000)throw std::runtime_error("Invalid image or budget");
    auto shapes=adaptive(im,budget);
    Result best{std::move(shapes),0,"Adaptive partition"};best.loss=score(im,best.shapes);
    for(int step:{1,8,16,32,64,128})for(bool transpose:{false,true}){
        auto c=merged(im,step,transpose,budget);if(c.empty()||c.size()>size_t(budget))continue;
        double loss=score(im,c);
        if(loss<best.loss||(loss==best.loss&&c.size()<best.shapes.size()))best={std::move(c),loss,"Merged regions"};
    }
    return best;
}
inline std::array<double,3> hsv(Pixel p){
    double r=p.r/255.,g=p.g/255.,b=p.b/255.,mx=std::max({r,g,b}),mn=std::min({r,g,b}),d=mx-mn,h=0;
    if(d>0){if(mx==r)h=60*std::fmod((g-b)/d,6.);else if(mx==g)h=60*((b-r)/d+2);else h=60*((r-g)/d+4);}
    if(h>180)h-=360;if(h< -180)h+=360;
    return {h,mx?d/mx:0,mx};
}
inline std::string serialize(Image const& im,std::vector<Shape> const& shapes,double widthBlocks,int group,int layer,double baseSize=1.0){
    if(widthBlocks<=0||baseSize<=0||!std::isfinite(widthBlocks)||!std::isfinite(baseSize))throw std::runtime_error("Invalid scale");
    std::ostringstream os;os.imbue(std::locale::classic());os<<std::fixed<<std::setprecision(6);
    double u=widthBlocks*30/im.w;
    for(auto const& s:shapes){auto b=s.box;auto [h,sat,v]=hsv(s.color);
        os<<"1,3092,2,"<<(b.x+b.X)*.5*u<<",3,"<<(im.h-(b.y+b.Y)*.5)*u
          <<",20,"<<layer<<",21,1010,24,5,25,1,41,1,43,"<<h<<"a"<<sat<<"a"<<v<<"a1a1,64,1,67,1,128,"<<(b.X-b.x)*u/baseSize<<",129,"<<(b.Y-b.y)*u/baseSize;
        if(group)os<<",57,"<<group;os<<';';
    }
    return os.str();
}
}
