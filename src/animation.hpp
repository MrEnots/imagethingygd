#pragma once
#include "vector_optimizer.hpp"
#include "gradient.hpp"
#include <functional>
#include <unordered_map>
#include <set>

namespace art::animation {
using vector::Primitive;
using vector::Kind;
struct Motion {int frame;double x,y;};
struct Track {Primitive first;int begin=0,end=0,z=0;std::vector<Motion> moves;};
struct Plan {
    int w=0,h=0,fps=0,frames=0;
    size_t naiveShapes=0,reused=0,moved=0;
    double worstError=0,meanError=0;
    std::vector<Track> tracks;
    gradient::Mesh gradients;
    size_t maskedPixels=0;
};
struct Active {size_t id;Primitive p;};
inline std::vector<bool> visible(Image const& im,std::vector<Primitive>const& shapes){
    std::vector<bool> keep(shapes.size());std::vector<uint8_t> covered(im.pixels.size());
    for(int i=int(shapes.size())-1;i>=0;--i)vector::spans(shapes[i],im,[&](vector::Span s){
        for(int x=s.l;x<s.r;++x){auto& c=covered[s.y*im.w+x];if(!c){keep[i]=true;c=1;}}
    });
    return keep;
}
inline Plan optimize(std::vector<Image>const& frames,int fps,int budget,int effort,int target,bool ellipse,int totalLimit,std::function<void(int,int)> progress={},vector::Catalog const* catalog=nullptr,bool moveParts=true){
    if(frames.empty()||fps<1||budget<1||budget>1800||totalLimit<1)throw std::runtime_error("Invalid animation settings");
    Plan plan;plan.w=frames[0].w;plan.h=frames[0].h;plan.fps=fps;plan.frames=int(frames.size());
    std::vector<Active> active;
    for(int f=0;f<plan.frames;++f){
        if(progress)progress(f,plan.frames);
        auto const& im=frames[f];if(im.w!=plan.w||im.h!=plan.h||im.pixels.size()!=size_t(im.w)*im.h)throw std::runtime_error("Video dimensions changed");
        double goal=std::pow(target/100.,2)*alphaLoss*im.w*im.h;
        std::vector<Primitive> old;for(auto const& a:active)old.push_back(a.p);
        double oldLoss=vector::renderLoss(im,old);
        bool maskSafe=true;
        if(oldLoss<=goal)for(auto const& p:old)vector::spans(p,im,[&](vector::Span s){for(int x=s.l;x<s.r;++x)if(im.pixels[s.y*im.w+x].a<128)maskSafe=false;});
        if(!old.empty()&&oldLoss<=goal&&maskSafe){
            for(auto const& a:active){plan.tracks[a.id].end=f;++plan.reused;}
            plan.naiveShapes+=active.size();
            double error=vector::rmsePercent(im,oldLoss);plan.meanError+=error;plan.worstError=std::max(plan.worstError,error);continue;
        }
        vector::VecResult result;
        std::vector<size_t> warmIds;
        if(!active.empty()){
            vector::Search search(im,ellipse,false,0xA91F+unsigned(f),catalog);
            std::vector<Primitive> warm;
            for(auto const& a:active){
                auto best=a.p;double gain=search.fixedGain(best),original=gain;
                // Keep dimensions, angle and color. Nearby translation is cheaper than replacing a part.
                if(moveParts)for(int step:{1,3,6})for(auto [dx,dy]:std::array<std::pair<int,int>,8>{{{1,0},{-1,0},{0,1},{0,-1},{1,1},{1,-1},{-1,1},{-1,-1}}}){
                    auto q=a.p;q.x+=dx*step;q.y+=dy*step;double v=search.fixedGain(q);
                    // Small motion has an extra trigger cost, so require a meaningful improvement.
                    if(v>gain+std::max(300.,std::max(0.,original)*.015)){best=q;gain=v;}
                }
                if(gain<=0)continue;
                search.paint(best);warm.push_back(best);warmIds.push_back(a.id);
                if(int(warm.size())>=budget)break;
            }
            result=search.run(budget,effort,goal,std::move(warm),true);
            // On a changed scene, allow a clean fit rather than keeping obsolete parts.
            if(result.loss>goal*1.4 && int(result.shapes.size())>=budget){
                auto fresh=vector::optimize(im,budget,effort,target,ellipse,false,catalog);
                if(fresh.loss<result.loss*.82){result=std::move(fresh);warmIds.clear();}
            }
        }else result=vector::optimize(im,budget,effort,target,ellipse,false,catalog);
        auto keep=visible(im,result.shapes);
        int z=-999;
        for(size_t i=0;i<warmIds.size();++i)if(keep[i])z=std::max(z,plan.tracks[warmIds[i]].z+1);
        int newCount=0;for(size_t i=warmIds.size();i<keep.size();++i)if(keep[i])++newCount;
        if(z+newCount>1000){ // Avoid exceeding the editor's conservative Z-order range.
            result=vector::optimize(im,budget,effort,target,ellipse,false,catalog);warmIds.clear();keep=visible(im,result.shapes);z=-999;
        }
        std::vector<Active> next;
        for(size_t i=0;i<result.shapes.size();++i){
            if(!keep[i])continue;
            auto p=result.shapes[i];size_t id;
            if(i<warmIds.size()){
                id=warmIds[i];auto& t=plan.tracks[id];auto it=std::find_if(active.begin(),active.end(),[&](Active const& a){return a.id==id;});
                if(it==active.end())throw std::runtime_error("Invalid animation track");
                if(std::abs(p.x-it->p.x)>1e-7||std::abs(p.y-it->p.y)>1e-7){t.moves.push_back({f,p.x,p.y});++plan.moved;}
                t.end=f;++plan.reused;
            }else{
                if(int(plan.tracks.size())>=totalLimit){
                    auto estimated=static_cast<long long>(std::ceil(double(totalLimit)*plan.frames/(f+1)));
                    throw std::runtime_error("Art budget of "+std::to_string(totalLimit)+" reached at frame "+std::to_string(f+1)+" / "+std::to_string(plan.frames)+". Rough full-clip estimate: "+std::to_string(estimated)+" decorations. Increase Animation total art budget in settings.");
                }
                id=plan.tracks.size();plan.tracks.push_back({p,f,f,z++,{}});
            }
            next.push_back({id,p});
        }
        active=std::move(next);plan.naiveShapes+=active.size();
        std::vector<Primitive> rendered;for(auto const& a:active)rendered.push_back(a.p);
        double error=vector::rmsePercent(im,vector::renderLoss(im,rendered));plan.meanError+=error;plan.worstError=std::max(plan.worstError,error);
    }
    plan.meanError/=plan.frames;if(progress)progress(plan.frames,plan.frames);return plan;
}
struct Export {std::string raw;size_t objects=0,triggers=0,groups=0,gradientTriggers=0;int kickoffGroup=0;};
inline Export serialize(Plan const& plan,double width,int layer,std::function<int()> allocate,double speed=1.0,int paletteBase=900){
    if(plan.frames<=0||plan.w<=0||width<=0||(plan.tracks.empty()&&plan.gradients.changes.empty()&&!plan.maskedPixels)||speed<=0)throw std::runtime_error("No animation shapes");
    Export out;std::ostringstream os;os.imbue(std::locale::classic());os<<std::fixed<<std::setprecision(6);
    std::set<int> used;
    auto group=[&](){int g=allocate();if(g<1||g>9999||!used.insert(g).second)throw std::runtime_error("Not enough free GD group IDs (maximum 9999). Use a level with more free groups or reduce the animation complexity.");++out.groups;return g;};
    const int master=group(),start=group();out.kickoffGroup=start;
    std::map<std::pair<int,int>,int> life;
    std::map<int,int> events;
    std::vector<int> motionGroups(plan.tracks.size(),0);
    using MotionKey=std::vector<std::tuple<int,int,int>>;
    std::map<MotionKey,int> motionBank;
    auto event=[&](int f){if(f==0)return start;auto it=events.find(f);if(it!=events.end())return it->second;int g=group();events.emplace(f,g);return g;};
    double u=width*30/plan.w,centerX=240.,centerY=0.;
    size_t uniqueMotions=0;
    for(size_t i=0;i<plan.tracks.size();++i){
        auto const& t=plan.tracks[i];auto k=std::pair{t.begin,t.end};if(!life.contains(k))life[k]=group();
        MotionKey key;int prevX=0,prevY=0;
        for(auto const& m:t.moves){
            int x=int(std::lround((m.x-t.first.x)*u)),y=int(std::lround((t.first.y-m.y)*u));
            if(x==prevX&&y==prevY)continue;
            key.emplace_back(m.frame,x-prevX,y-prevY);prevX=x;prevY=y;
        }
        if(!key.empty()){
            auto it=motionBank.find(key);
            if(it==motionBank.end()){uniqueMotions+=key.size();it=motionBank.emplace(std::move(key),group()).first;}
            motionGroups[i]=it->second;
        }
    }
    for(size_t i=0;i<plan.tracks.size();++i){
        auto const& t=plan.tracks[i];auto const& p=t.first;
        int id=p.kind==Kind::Ellipse?497:3092;double baseX=id==497?50.:1.,baseY=baseX;
        if(p.kind==Kind::Decoration&&p.mask){id=p.mask->id;baseX=p.mask->width;baseY=p.mask->height;}
        auto [h,s,v]=hsv(p.color);
        os<<"1,"<<id<<",2,"<<centerX+(p.x-plan.w*.5)*u<<",3,"<<centerY+(plan.h*.5-p.y)*u<<",6,"<<p.angle*180/std::numbers::pi
          <<",20,"<<layer<<",21,1010,22,1010,24,5,25,"<<t.z<<",41,1,42,1,43,"<<h<<"a"<<s<<"a"<<v<<"a1a1,44,"<<h<<"a"<<s<<"a"<<v<<"a1a1,64,1,67,1,121,1,128,"<<2*p.rx*u/baseX<<",129,"<<2*p.ry*u/baseY
          <<",57,"<<master<<"."<<life.at({t.begin,t.end});
        if(motionGroups[i])os<<"."<<motionGroups[i];os<<";";++out.objects;
    }
    // One ordinary spawn trigger starts a timeline. All other triggers are spawn-only.
    const size_t columns=std::max<size_t>(32,size_t(std::ceil(std::sqrt(double(2+life.size()*3+uniqueMotions+size_t(plan.frames))))));
    auto trigger=[&](int id,int belonging){
        size_t n=out.triggers++;double x=belonging?35.+double(n%columns)*8:0.;double y=belonging?plan.h*u*.5+45.+double(n/columns)*8:0.;
        os<<"1,"<<id<<",2,"<<x<<",3,"<<y<<",20,"<<layer;
        if(belonging)os<<",57,"<<belonging<<",62,1";
    };
    auto spawn=[&](int belonging,int target,double delay){trigger(1268,belonging);os<<",51,"<<target<<",63,"<<delay<<";";};
    auto alpha=[&](int belonging,int target,bool on){trigger(1007,belonging);os<<",51,"<<target<<",10,0,35,"<<int(on)<<";";};
    spawn(0,start,0);
    // Native vertex-mode gradients. Each grid vertex is backed by a shared
    // invisible, camera-followed decoration. A stable gradient ID per cell
    // is updated only when the fitted colors change.
    if(!plan.gradients.changes.empty()){
        if(paletteBase<1||paletteBase+gradient::levels-1>999)throw std::runtime_error("Invalid gradient palette");
        auto const& mesh=plan.gradients;
        std::map<std::pair<int,int>,int> vertices;
        auto vertex=[&](int x,int y){
            auto key=std::pair{x,y};auto it=vertices.find(key);
            if(it!=vertices.end())return it->second;
            int g=group();vertices.emplace(key,g);
            os<<"1,3092,2,"<<centerX+(x*plan.w/mesh.cols-plan.w*.5)*u<<",3,"<<centerY+(plan.h*.5-y*plan.h/mesh.rows)*u
              <<",20,"<<layer<<",21,1011,22,1011,24,5,25,-999,64,1,67,1,121,1,135,1,128,1,129,1,57,"<<master<<"."<<g<<";";
            ++out.objects;return g;
        };
        std::set<int> palette;
        for(auto const& c:mesh.changes)if(c.top>=0){palette.insert(c.top);palette.insert(c.bottom);}
        for(int i:palette){
            int v=gradient::value(i);trigger(899,start);
            os<<",7,"<<v<<",8,"<<v<<",9,"<<v<<",10,0,23,"<<paletteBase+i<<",35,1;";
        }
        for(auto const& c:mesh.changes){
            int x=c.cell%mesh.cols,y=c.cell/mesh.cols;
            // GL alpha blending mode 0, background layer 2, editor preview opaque.
            int eventGroup=event(c.frame);
            int tl=0,tr=0,bl=0,br=0;
            if(c.top>=0){tl=vertex(x,y);tr=vertex(x+1,y);bl=vertex(x,y+1);br=vertex(x+1,y+1);}
            trigger(2903,eventGroup);++out.gradientTriggers;
            os<<",209,"<<c.cell+1;
            if(c.top<0)os<<",208,1;";
            else os<<",6,"<<(c.horizontal?270:0)<<",21,"<<paletteBase+c.top<<",22,"<<paletteBase+c.bottom<<",155,"<<paletteBase+c.top<<",156,"<<paletteBase+c.bottom
                <<",174,0,202,2,203,"<<bl<<",204,"<<br<<",205,"<<tl<<",206,"<<tr<<",207,1,456,1;";
        }
    }
    // Camera lock includes invisible parts so that future frames appear in the correct space.
    trigger(901,start);os<<",51,"<<master<<",10,"<<double(plan.frames)/plan.fps/speed+.1<<",141,1,142,1,143,1,144,1;";
    for(auto const& [interval,g]:life){
        auto [first,last]=interval;
        if(first>0){alpha(start,g,false);alpha(event(first),g,true);}
        alpha(event(last+1),g,false);
    }
    // Tracks with identical quantized motion use a single group and one shared trigger per step.
    for(auto const& [key,g]:motionBank)for(auto const& [frame,dx,dy]:key){
        trigger(901,event(frame));os<<",51,"<<g<<",10,0,393,1,28,"<<dx<<",29,"<<dy<<";";
    }
    // A single relative-delay chain instead of hundreds of simultaneous pending spawns.
    int previousFrame=0,previousGroup=start;
    for(auto [frame,g]:events){
        spawn(previousGroup,g,double(frame-previousFrame)/plan.fps/speed);
        previousFrame=frame;previousGroup=g;
    }
    // Keep a classic level long enough to show the whole clip, even at high player speed.
    // An invisible non-colliding marker remains static, unlike the camera-follow art.
    const double endX=std::max(600.,double(plan.frames)/plan.fps/speed*600.+600.);
    os<<"1,3092,2,"<<endX<<",3,240,20,"<<layer<<",21,1011,24,5,25,-999,64,1,67,1,121,1,135,1,128,1,129,1;";
    ++out.objects;
    out.raw=os.str();return out;
}
}



