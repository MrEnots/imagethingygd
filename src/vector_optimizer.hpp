#pragma once
#include "optimizer.hpp"
#include <random>
#include <numbers>
#include <numeric>

namespace art::vector {
enum class Kind { Rectangle, Ellipse, Triangle, Decoration };
struct MaskEdge {double x1,y1,x2,y2;};
struct DecoMask {int id=0;double width=1,height=1;std::vector<MaskEdge> edges;};
using Catalog=std::vector<DecoMask>;
struct Primitive {Kind kind=Kind::Rectangle;double x=0,y=0,rx=1,ry=1,angle=0;Pixel color{0,0,0,255};DecoMask const* mask=nullptr;};
// Convert an actual sampled silhouette into merged boundary runs, including holes.
inline DecoMask makeMask(int id,double width,double height,int n,std::vector<uint8_t> const& pixels){
    DecoMask m{id,width,height,{}};if(n<1||pixels.size()!=size_t(n)*n)return m;
    auto solid=[&](int x,int y){return x>=0&&x<n&&y>=0&&y<n&&pixels[y*n+x]!=0;};
    auto norm=[&](int v){return 2.*v/n-1;};
    for(int y=0;y<=n;++y)for(int x=0;x<n;){
        if(solid(x,y-1)==solid(x,y)){++x;continue;}
        int begin=x;while(x<n&&solid(x,y-1)!=solid(x,y))++x;
        m.edges.push_back({norm(begin),norm(y),norm(x),norm(y)});
    }
    for(int x=0;x<=n;++x)for(int y=0;y<n;){
        if(solid(x-1,y)==solid(x,y)){++y;continue;}
        int begin=y;while(y<n&&solid(x-1,y)!=solid(x,y))++y;
        m.edges.push_back({norm(x),norm(begin),norm(x),norm(y)});
    }
    return m;
}
struct VecResult {std::vector<Primitive> shapes;double loss=0;};
struct Span {int y,l,r;};
struct Point {double x,y;};
inline std::array<Point,4> corners(Primitive const& p){
    double c=std::cos(p.angle),s=std::sin(p.angle);
    auto t=[&](double x,double y){return Point{p.x+x*c-y*s,p.y+x*s+y*c};};
    // Native triangle sprite is the lower-right half of its square.
    return {t(-p.rx,p.ry),t(p.rx,p.ry),t(p.rx,-p.ry),t(-p.rx,-p.ry)};
}
inline bool inside(Primitive const& p,Image const& im){
    double minx=1e9,miny=1e9,maxx=-1e9,maxy=-1e9;
    if(p.kind==Kind::Ellipse){
        double c=std::cos(p.angle),s=std::sin(p.angle);
        double ex=std::hypot(p.rx*c,p.ry*s),ey=std::hypot(p.rx*s,p.ry*c);
        minx=p.x-ex;maxx=p.x+ex;miny=p.y-ey;maxy=p.y+ey;
    }else{
        auto pts=corners(p);int n=p.kind==Kind::Triangle?3:4;
        for(int i=0;i<n;++i){minx=std::min(minx,pts[i].x);maxx=std::max(maxx,pts[i].x);miny=std::min(miny,pts[i].y);maxy=std::max(maxy,pts[i].y);}
    }
    return minx>=-.00001 && miny>=-.00001 && maxx<=im.w+.00001 && maxy<=im.h+.00001;
}
template<class F> inline void spans(Primitive const& p,Image const& im,F&& f){
    if(p.kind==Kind::Decoration && p.mask){
        double c=std::cos(p.angle),sn=std::sin(p.angle);
        auto point=[&](double x,double y){return Point{p.x+x*p.rx*c-y*p.ry*sn,p.y+x*p.rx*sn+y*p.ry*c};};
        std::vector<std::pair<Point,Point>> edges;edges.reserve(p.mask->edges.size());
        double ylo=1e9,yhi=-1e9;
        for(auto const& e:p.mask->edges){auto a=point(e.x1,e.y1),b=point(e.x2,e.y2);ylo=std::min({ylo,a.y,b.y});yhi=std::max({yhi,a.y,b.y});if(std::abs(a.y-b.y)>1e-9)edges.emplace_back(a,b);}
        std::vector<double> cross;cross.reserve(edges.size());
        for(int y=std::max(0,int(std::ceil(ylo-.5)));y<std::min(im.h,int(std::ceil(yhi-.5)));++y){
            cross.clear();double py=y+.5;
            for(auto const& [a,b]:edges)if((a.y<=py&&py<b.y)||(b.y<=py&&py<a.y))cross.push_back(a.x+(py-a.y)*(b.x-a.x)/(b.y-a.y));
            std::sort(cross.begin(),cross.end());
            for(size_t j=1;j<cross.size();j+=2){
                int l=std::clamp(int(std::ceil(cross[j-1]-.5)),0,im.w),r=std::clamp(int(std::ceil(cross[j]-.5)),0,im.w);
                if(r>l)f(Span{y,l,r});
            }
        }
        return;
    }
    auto pts=corners(p);int n=p.kind==Kind::Triangle?3:4;
    double c=std::cos(p.angle),s=std::sin(p.angle);
    double A=0,B=0,C=0,miny=1e9,maxy=-1e9;
    if(p.kind==Kind::Ellipse){
        double ix=1/(p.rx*p.rx),iy=1/(p.ry*p.ry);
        A=c*c*ix+s*s*iy;B=c*s*(ix-iy);C=s*s*ix+c*c*iy;
        auto ey=std::hypot(p.rx*s,p.ry*c);miny=p.y-ey;maxy=p.y+ey;
    }else for(int i=0;i<n;++i){miny=std::min(miny,pts[i].y);maxy=std::max(maxy,pts[i].y);}
    int y0=std::max(0,int(std::ceil(miny-.5))),y1=std::min(im.h,int(std::ceil(maxy-.5)));
    for(int y=y0;y<y1;++y){
        double py=y+.5,l=1e9,r=-1e9;
        if(p.kind==Kind::Ellipse){
            double dy=py-p.y,b=B*dy,disc=b*b-A*(C*dy*dy-1);
            if(disc<0)continue;
            double d=std::sqrt(disc);l=p.x+(-b-d)/A;r=p.x+(-b+d)/A;
        }else{
            for(int k=0;k<n;k++){
                auto a=pts[k],b=pts[(k+1)%n];if((a.y<=py&&py<b.y)||(b.y<=py&&py<a.y)){
                    double v=a.x+(py-a.y)*(b.x-a.x)/(b.y-a.y);l=std::min(l,v);r=std::max(r,v);
                }
            }
        }
        int L=std::clamp(int(std::ceil(l-.5)),0,im.w),R=std::clamp(int(std::ceil(r-.5)),0,im.w);
        if(R>L)f(Span{y,L,R});
    }
}
using D=std::array<int64_t,6>;
inline double pixelError(Pixel a,Pixel b){
    if((a.a>=128)!=(b.a>=128))return alphaLoss;
    if(a.a<128)return 0;
    int r=int(a.r)-b.r,g=int(a.g)-b.g,bl=int(a.b)-b.b;return r*r+g*g+bl*bl;
}
struct Eval{double gain=-1;Primitive p;};
class Search {
    Image const& im;
    int stride;
    std::vector<D> integral;
    std::vector<int64_t> rowError;
    std::vector<Pixel> canvas;
    std::vector<double> residual;
    std::vector<double> rowLoss;
    std::mt19937 rng;
    bool ellipse,triangle;Catalog const* catalog;
    double uniform(double a,double b){return std::uniform_real_distribution<double>(a,b)(rng);}
    int randomInt(int a,int b){return std::uniform_int_distribution<int>(a,b)(rng);}
    Kind kind(){
        if(catalog&&!catalog->empty()&&randomInt(0,3)==0)return Kind::Decoration;
        if(ellipse&&triangle)return Kind(randomInt(0,2));
        if(ellipse)return Kind(randomInt(0,1));
        if(triangle&&randomInt(0,1))return Kind::Triangle;
        return Kind::Rectangle;
    }
    void recalcRow(int y){
        auto i=y*stride;rowError[i]=0;
        for(int x=0;x<im.w;++x){
            int k=y*im.w+x;residual[k]=pixelError(im.pixels[k],canvas[k]);rowError[i+x+1]=rowError[i+x]+int64_t(residual[k]);
        }
        rowLoss[y]=double(rowError[i+im.w]);
    }
public:
    Search(Image const& input,bool e,bool t,unsigned seed,Catalog const* masks=nullptr):im(input),stride(im.w+1),integral(size_t(stride)*im.h),rowError(size_t(stride)*im.h),canvas(im.pixels.size()),residual(im.pixels.size()),rowLoss(im.h),rng(seed),ellipse(e),triangle(t),catalog(masks){
        for(int y=0;y<im.h;++y){
            for(int x=0;x<im.w;++x){auto p=im.at(x,y);int a=p.a>=128;D v{p.r*a,p.g*a,p.b*a,a,(p.r*p.r+p.g*p.g+p.b*p.b)*a,1};
                int i=y*stride+x+1;for(int j=0;j<6;++j)integral[i][j]=integral[i-1][j]+v[j];}
            recalcRow(y);
        }
    }
    Eval evaluate(Primitive p)const{
        if(p.rx<.49||p.ry<.49||!inside(p,im))return {};
        D sums{};int64_t prev=0;
        spans(p,im,[&](Span s){int l=s.y*stride+s.l,r=s.y*stride+s.r;for(int i=0;i<6;++i)sums[i]+=integral[r][i]-integral[l][i];prev+=rowError[r]-rowError[l];});
        auto [r,g,b,n,ssq,count]=sums;
        if(!n || n!=count)return {}; // do not paint outside a transparent silhouette
        auto ch=[&](int64_t a){return uint8_t(std::lround(double(a)/n));};p.color={ch(r),ch(g),ch(b),255};
        auto col=p.color;double after=double(ssq)-2.*(r*col.r+g*col.g+b*col.b)+double(n)*(col.r*col.r+col.g*col.g+col.b*col.b);
        return {double(prev)-after,p};
    }
    // Score the existing color without recoloring: reused tracks must retain their color.
    double fixedGain(Primitive const& p) const {
        if(p.rx<.49||p.ry<.49||!inside(p,im))return -1;
        D sums{};int64_t prev=0;
        spans(p,im,[&](Span s){int l=s.y*stride+s.l,r=s.y*stride+s.r;for(int i=0;i<6;++i)sums[i]+=integral[r][i]-integral[l][i];prev+=rowError[r]-rowError[l];});
        auto [r,g,b,n,ssq,count]=sums;
        if(!n||n!=count)return -1;
        auto c=p.color;
        double after=double(ssq)-2.*(r*c.r+g*c.g+b*c.b)+double(n)*(c.r*c.r+c.g*c.g+c.b*c.b);
        return double(prev)-after;
    }
    Point focus(){
        double total=std::accumulate(rowLoss.begin(),rowLoss.end(),0.0);
        if(total<=0)return {im.w*.5,im.h*.5};
        double v=uniform(0,total);int y=0;
        while(y<im.h-1&&v>=rowLoss[y])v-=rowLoss[y++];
        if(rowLoss[y]<=0)return {im.w*.5,im.h*.5};
        auto i=rowError.begin()+y*stride;auto it=std::upper_bound(i,i+stride,int64_t(std::min(v,rowLoss[y]-1)));
        int x=std::clamp(int(it-i)-1,0,im.w-1);
        return {x+.5,y+.5};
    }
    Primitive propose(Point f){
        double maxr=std::max(im.w,im.h)*.52;
        auto radius=[&](){return .5*std::exp(uniform(0,std::log(maxr/.5)));};
        Primitive p{kind(),f.x,f.y,radius(),radius(),uniform(-std::numbers::pi,std::numbers::pi)};
        if(p.kind==Kind::Decoration)p.mask=&(*catalog)[randomInt(0,int(catalog->size())-1)];
        if(randomInt(0,3)==0)p.angle=0;
        // A subset of proposals are broad, roughly circular regions.
        if(randomInt(0,4)==0)p.ry=p.rx;
        if(!inside(p,im)){
            double t=1;for(int tries=0;tries<10&&!inside(p,im);++tries){p.rx*=.75;p.ry*=.75;t*=.75;}
        }
        return p;
    }
    Primitive mutate(Primitive p,double step){
        switch(randomInt(0,6)){
            case 0:p.x+=uniform(-step,step);break;
            case 1:p.y+=uniform(-step,step);break;
            case 2:p.rx=std::max(.5,p.rx*std::exp(uniform(-.6,.6)));break;
            case 3:p.ry=std::max(.5,p.ry*std::exp(uniform(-.6,.6)));break;
            case 4:p.angle+=uniform(-.5,.5);break;
            case 5:p.kind=kind();p.mask=p.kind==Kind::Decoration?&(*catalog)[randomInt(0,int(catalog->size())-1)]:nullptr;break;
            case 6:p.x+=uniform(-step,step);p.y+=uniform(-step,step);break;
        }return p;
    }
    double loss()const{return std::accumulate(rowLoss.begin(),rowLoss.end(),0.0);}
    void paint(Primitive const& p){
        spans(p,im,[&](Span s){for(int x=s.l;x<s.r;++x)canvas[s.y*im.w+x]=p.color;recalcRow(s.y);});
    }
    void refit(std::vector<Primitive>& shapes){
        std::vector<uint8_t> covered(im.pixels.size());std::vector<Primitive> keep;
        for(auto it=shapes.rbegin();it!=shapes.rend();++it){
            auto p=*it;uint64_t r=0,g=0,b=0,n=0;
            spans(p,im,[&](Span s){for(int x=s.l;x<s.r;++x){auto i=s.y*im.w+x;if(covered[i])continue;covered[i]=1;auto c=im.pixels[i];r+=c.r;g+=c.g;b+=c.b;++n;}});
            if(n){p.color={uint8_t(std::lround(double(r)/n)),uint8_t(std::lround(double(g)/n)),uint8_t(std::lround(double(b)/n)),255};keep.push_back(p);}
        }
        std::reverse(keep.begin(),keep.end());shapes=std::move(keep);
        std::fill(canvas.begin(),canvas.end(),Pixel{});
        for(auto const& p:shapes)spans(p,im,[&](Span s){for(int x=s.l;x<s.r;++x)canvas[s.y*im.w+x]=p.color;});
        for(int y=0;y<im.h;++y)recalcRow(y);
    }
    VecResult run(int budget,int effort,double goal,std::vector<Primitive> warm={},bool preserve=false){
        VecResult out;out.shapes=std::move(warm);out.loss=loss();if(out.loss<=goal)return out;
        // Seed actual connected-color regions with their oriented bounding boxes.
        // This makes clean artwork converge in a few shapes, not hundreds of tiny dots.
        std::vector<Primitive> seeds,maskRegions;
        std::vector<uint8_t> seen(im.pixels.size());
        for(int start=0;start<int(im.pixels.size());++start){
            if(seen[start])continue;seen[start]=1;auto base=im.pixels[start];if(base.a<128)continue;
            std::vector<int> q{start};int X=0,Y=0,x=im.w,y=im.h;
            for(size_t h=0;h<q.size();++h){
                int k=q[h],cx=k%im.w,cy=k/im.w;x=std::min(x,cx);X=std::max(X,cx+1);y=std::min(y,cy);Y=std::max(Y,cy+1);
                for(auto [dx,dy]:std::array<std::pair<int,int>,4>{{{1,0},{-1,0},{0,1},{0,-1}}}){
                    int nx=cx+dx,ny=cy+dy;if(nx<0||ny<0||nx>=im.w||ny>=im.h)continue;
                    int l=ny*im.w+nx;auto p=im.pixels[l];if(seen[l]||p.a<128)continue;
                    if(std::abs(int(p.r)-base.r)+std::abs(int(p.g)-base.g)+std::abs(int(p.b)-base.b)>24)continue;
                    seen[l]=1;q.push_back(l);
                }
            }
            if(q.size()<4)continue;
            Primitive p{Kind::Rectangle,(x+X)*.5,(y+Y)*.5,(X-x)*.5,(Y-y)*.5,0};
            if(catalog&&q.size()>=36)maskRegions.push_back(p);
            seeds.push_back(p);if(ellipse){p.kind=Kind::Ellipse;seeds.push_back(p);}
            // Moment fit estimates orientation and radii from a connected region.
            // An exact ellipse has covariance eigenvalues rx^2/4 and ry^2/4.
            if(q.size()>=12){
                double mx=0,my=0,xx=0,yy=0,xy=0,N=double(q.size());
                for(int k:q){mx+=k%im.w+.5;my+=k/im.w+.5;}mx/=N;my/=N;
                for(int k:q){double dx=k%im.w+.5-mx,dy=k/im.w+.5-my;xx+=dx*dx;yy+=dy*dy;xy+=dx*dy;}
                xx/=N;yy/=N;xy/=N;
                double ang=.5*std::atan2(2*xy,xx-yy),disc=std::hypot(xx-yy,2*xy);
                double major=std::max(.0625,(xx+yy+disc)/2),minor=std::max(.0625,(xx+yy-disc)/2);
                if(ellipse)seeds.push_back({Kind::Ellipse,mx,my,2*std::sqrt(major),2*std::sqrt(minor),ang});
                double loX=1e9,loY=1e9,hiX=-1e9,hiY=-1e9,c=std::cos(ang),sn=std::sin(ang);
                for(int k:q){double dx=k%im.w+.5-mx,dy=k/im.w+.5-my,u=dx*c+dy*sn,v=-dx*sn+dy*c;
                    loX=std::min(loX,u);hiX=std::max(hiX,u);loY=std::min(loY,v);hiY=std::max(hiY,v);}
                double u=(loX+hiX)*.5,v=(loY+hiY)*.5;
                seeds.push_back({Kind::Rectangle,mx+u*c-v*sn,my+u*sn+v*c,(hiX-loX+1)*.5,(hiY-loY+1)*.5,ang});
            }
            if(triangle){p.kind=Kind::Triangle;for(int k=0;k<4;++k){p.angle=k*std::numbers::pi/2;seeds.push_back(p);}}
        }
        // Evaluate the entire available catalog on the largest connected regions.
        if(catalog&&!catalog->empty()){
            std::sort(maskRegions.begin(),maskRegions.end(),[](auto const& a,auto const& b){return a.rx*a.ry>b.rx*b.ry;});
            if(maskRegions.size()>4)maskRegions.resize(4);
            for(auto bounds:maskRegions){
                Eval best;
                for(auto const& m:*catalog){
                    auto p=bounds;p.kind=Kind::Decoration;p.mask=&m;
                    auto e=evaluate(p);if(e.gain>best.gain)best=e;
                    p.angle=std::numbers::pi;e=evaluate(p);if(e.gain>best.gain)best=e;
                }
                if(best.gain>0)seeds.push_back(best.p);
            }
        }
        std::sort(seeds.begin(),seeds.end(),[](auto const& a,auto const& b){return a.rx*a.ry>b.rx*b.ry;});
        if(seeds.size()>256)seeds.resize(256);
        // Whole-frame paint is a cheap base layer for opaque pictures.
        seeds.push_back({Kind::Rectangle,im.w*.5,im.h*.5,im.w*.5,im.h*.5,0});
        for(int i=int(out.shapes.size());i<budget&&out.loss>goal;++i){
            Eval best;auto consider=[&](Primitive p){auto e=evaluate(p);if(e.gain>best.gain)best=e;};
            for(auto const& s:seeds)consider(s);
            // Randomized search looks in high-error regions, scanning all primitive types.
            for(int k=0;k<effort;++k)consider(propose(focus()));
            // One-pixel fallback means any remaining opaque error can improve.
            auto pt=focus();consider({Kind::Rectangle,pt.x,pt.y,.5,.5,0});
            if(best.gain<=0)break;
            // Refine the best candidate geometry with progressively smaller moves.
            for(int k=0;k<effort/2;++k){
                double step=std::max(.25,std::max(best.p.rx,best.p.ry)*(.4-.35*double(k)/std::max(1,effort/2)));
                consider(mutate(best.p,step));
            }
            paint(best.p);out.shapes.push_back(best.p);if(!preserve&&(i<16||i%16==0))refit(out.shapes);out.loss=loss();
            // Seeds that have already been drawn no longer need consideration.
            if(i%8==0)seeds.erase(std::remove_if(seeds.begin(),seeds.end(),[&](Primitive const& s){return evaluate(s).gain<=0;}),seeds.end());
        }
        return out;
    }
};
inline double renderLoss(Image const& im,std::vector<Primitive> const& shapes){
    std::vector<Pixel> canvas(im.pixels.size());
    for(auto const& p:shapes)spans(p,im,[&](Span s){for(int x=s.l;x<s.r;++x)canvas[s.y*im.w+x]=p.color;});
    double sum=0;for(size_t i=0;i<canvas.size();++i)sum+=pixelError(im.pixels[i],canvas[i]);return sum;
}
inline void prune(Image const& im,VecResult& result){
    std::vector<uint8_t> covered(im.pixels.size());std::vector<Primitive> keep;
    for(auto it=result.shapes.rbegin();it!=result.shapes.rend();++it){
        auto p=*it;uint64_t r=0,g=0,b=0,n=0;
        spans(p,im,[&](Span s){for(int x=s.l;x<s.r;++x){auto i=s.y*im.w+x;if(covered[i])continue;covered[i]=1;auto c=im.pixels[i];r+=c.r;g+=c.g;b+=c.b;++n;}});
        if(n){p.color={uint8_t(std::lround(double(r)/n)),uint8_t(std::lround(double(g)/n)),uint8_t(std::lround(double(b)/n)),255};keep.push_back(p);}
    }
    std::reverse(keep.begin(),keep.end());result.shapes=std::move(keep);result.loss=renderLoss(im,result.shapes);
}
inline VecResult optimize(Image const& im,int budget,int effort,double targetPercent,bool ellipse=true,bool triangle=false,Catalog const* catalog=nullptr){
    if(im.w<1||im.h<1||im.w>512||im.h>512||im.pixels.size()!=size_t(im.w)*im.h||budget<1||budget>10000)throw std::runtime_error("Invalid image or budget");
    effort=std::clamp(effort,16,256);double goal=std::pow(std::clamp(targetPercent,0.,100.)/100.,2)*alphaLoss*im.w*im.h;
    // Two independent search passes only when the higher effort setting is selected.
    Search search(im,ellipse,triangle,0xDECADE,catalog);auto best=search.run(budget,effort,goal);prune(im,best);
    if(effort>=128){Search other(im,ellipse,triangle,0xC0FFEE,catalog);auto alt=other.run(budget,effort/2,goal);prune(im,alt);
        if((alt.loss<=goal&&best.loss<=goal&&alt.shapes.size()<best.shapes.size()) || (best.loss>goal&&alt.loss<best.loss))best=std::move(alt);}
    return best;
}
inline std::string serialize(Image const& im,std::vector<Primitive>const& shapes,double widthBlocks,int group,int layer){
    if(widthBlocks<=0||!std::isfinite(widthBlocks))throw std::runtime_error("Invalid scale");
    std::ostringstream os;os.imbue(std::locale::classic());os<<std::fixed<<std::setprecision(6);double u=widthBlocks*30/im.w;
    int order=0;
    for(auto const& p:shapes){
        int id=3092;double baseX=1,baseY=1;
        if(p.kind==Kind::Ellipse){id=497;baseX=baseY=50;}
        if(p.kind==Kind::Triangle){id=1747;baseX=baseY=30;}
        if(p.kind==Kind::Decoration&&p.mask){id=p.mask->id;baseX=p.mask->width;baseY=p.mask->height;}
        auto [h,s,v]=hsv(p.color);
        os<<"1,"<<id<<",2,"<<p.x*u<<",3,"<<(im.h-p.y)*u<<",6,"<<p.angle*180/std::numbers::pi
          <<",20,"<<layer<<",21,1010,22,1010,24,5,25,"<<order++<<",41,1,42,1,43,"<<h<<"a"<<s<<"a"<<v<<"a1a1,44,"<<h<<"a"<<s<<"a"<<v<<"a1a1,64,1,67,1,121,1,128,"<<2*p.rx*u/baseX<<",129,"<<2*p.ry*u/baseY;
        if(group)os<<",57,"<<group;os<<";";
    }
    return os.str();
}
inline double rmsePercent(Image const& im,double loss){return 100*std::sqrt(loss/(alphaLoss*im.w*im.h));}
}


