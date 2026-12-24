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
    assert(ex.objects==p.tracks.size()&&ex.triggers>0&&ex.groups>0);
    assert(ex.raw.find("1,1268,")!=std::string::npos&&ex.raw.find("1,1007,")!=std::string::npos&&ex.raw.find("141,1,142,1")!=std::string::npos&&ex.raw.find("393,1,28,")!=std::string::npos);
    assert(ex.raw.find("1,1747,")==std::string::npos);
    auto still=optimize(std::vector<Image>(12,frames.front()),6,30,128,3,true,200);
    assert(still.tracks.size()*12==still.naiveShapes&&still.moved==0);
    std::cout<<"Static clip: "<<still.tracks.size()<<" objects instead of "<<still.naiveShapes<<"\n";
    bool cancelled=false;try{optimize(frames,6,30,128,3,true,200,[](int done,int){if(done==1)throw std::runtime_error("cancel");});}catch(std::runtime_error const& e){cancelled=std::string(e.what())=="cancel";}assert(cancelled);
    std::cout<<"PASS: lifetime, movement, camera lock, native trigger schedule and static deduplication.\n";
}
