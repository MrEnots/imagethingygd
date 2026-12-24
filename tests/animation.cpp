#include "animation.hpp"
#include <cassert>
#include <iostream>
int main(){
    using namespace art;using namespace art::animation;
    std::vector<Image> frames;
    for(int f=0;f<6;++f){
        Image im{64,48,std::vector<Pixel>(64*48,{20,35,55,255})};
        art::vector::Primitive ball{Kind::Ellipse,20.+3*f,24,9,7,0,{245,190,70,255}};
        art::vector::spans(ball,im,[&](art::vector::Span s){for(int x=s.l;x<s.r;++x)im.pixels[s.y*im.w+x]=ball.color;});
        frames.push_back(im);
    }
    int updates=0;auto p=optimize(frames,6,30,128,3,true,200,[&](int done,int total){assert(done<=total&&total==6);++updates;});assert(updates==7);
    std::cout<<"Tracks="<<p.tracks.size()<<" independent shape instances="<<p.naiveShapes<<" reused="<<p.reused<<" moved="<<p.moved<<" mean error="<<p.meanError<<"%\n";
    assert(p.tracks.size()<p.naiveShapes&&p.reused>0&&p.moved>0&&p.meanError<5);
    // Simulate the visible parts in each frame and verify track lifetime, position and order.
    for(int f=0;f<p.frames;++f){
        std::vector<std::pair<int,Primitive>> visible;
        for(auto const& t:p.tracks)if(t.begin<=f&&f<=t.end){
            auto q=t.first;for(auto const& m:t.moves)if(m.frame<=f){q.x=m.x;q.y=m.y;}
            visible.push_back({t.z,q});
        }
        std::sort(visible.begin(),visible.end(),[](auto const& a,auto const& b){return a.first<b.first;});
        std::vector<Primitive> parts;for(auto const& a:visible)parts.push_back(a.second);
        assert(art::vector::rmsePercent(frames[f],art::vector::renderLoss(frames[f],parts))<7);
    }
    int group=100;auto ex=serialize(p,20,0,[&](){return ++group;});
    assert(ex.objects==p.tracks.size()+1&&ex.triggers>0&&ex.groups>0);
    assert(ex.raw.find("1,1268,")!=std::string::npos&&ex.raw.find("1,1007,")!=std::string::npos&&ex.raw.find("141,1,142,1")!=std::string::npos&&ex.raw.find("393,1,28,")!=std::string::npos);
    assert(ex.raw.find("1,1747,")==std::string::npos);
    auto still=optimize(std::vector<Image>(12,frames.front()),6,30,128,3,true,200);
    assert(still.tracks.size()*12==still.naiveShapes&&still.moved==0);
    std::cout<<"Static clip: "<<still.tracks.size()<<" objects instead of "<<still.naiveShapes<<"\n";
    bool cancelled=false;try{optimize(frames,6,30,128,3,true,200,[](int done,int){if(done==1)throw std::runtime_error("cancel");});}catch(std::runtime_error const& e){cancelled=std::string(e.what())=="cancel";}assert(cancelled);
    // Large exports should no longer be stopped by the old hard-coded 20k cap.
    Plan big;big.w=64;big.h=48;big.fps=120;big.frames=2;
    for(int i=0;i<25000;++i){
        Primitive shape{Kind::Rectangle,10.+i%20,10.+(i/20)%20,1,1,0,{50,60,70,255}};
        big.tracks.push_back({shape,0,1,i%1800-999,{{1,shape.x+1,shape.y}}});
    }
    int id=0;auto bigEx=serialize(big,20,0,[&](){return ++id;});
    assert(bigEx.objects==25001&&bigEx.groups==6&&bigEx.triggers==6);
    std::cout<<"Large export: "<<bigEx.objects<<" parts, "<<bigEx.triggers<<" triggers, "<<bigEx.groups<<" shared groups.\n";
    auto high=optimize(std::vector<Image>{frames.front()},120,1800,32,5,true,375000);
    assert(high.tracks.size()>0&&high.tracks.size()<=1800);
    bool budgetError=false;try{optimize(frames,6,30,128,3,true,1);}catch(std::runtime_error const& e){budgetError=std::string(e.what()).find("Art budget of 1 reached at frame")!=std::string::npos;}assert(budgetError);
    // Inspect the serialized chain, including the speed setting; cumulative delays are exact.
    int g2=200;auto slow=serialize(p,20,0,[&](){return ++g2;},.5);
    double sumDelay=0;size_t pos=0;
    while(pos<slow.raw.size()){
        auto end=slow.raw.find(';',pos);auto line=slow.raw.substr(pos,end-pos);pos=end+1;
        if(line.starts_with("1,1268,")){auto delay=line.rfind(",63,");if(delay!=std::string::npos)sumDelay+=std::stod(line.substr(delay+4));}
    }
    assert(std::abs(sumDelay-double(p.frames)/p.fps/.5)<1e-4);
    auto fixed=optimize(frames,6,30,128,3,true,200,{},nullptr,false);assert(fixed.moved==0);
    std::cout<<"PASS: lifetime, movement, camera lock, native trigger schedule and static deduplication.\n";
}
