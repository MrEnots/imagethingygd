#include "optimizer.hpp"
#include <cassert>
#include <iostream>
int main(){
    using namespace art;
    Image solid{32,20,std::vector<Pixel>(640,{120,200,10,255})};
    auto a=optimize(solid,50);assert(a.shapes.size()==1&&a.loss==0);
    Image stripe{32,32,std::vector<Pixel>(1024,{0,0,0,0})};
    for(int y=0;y<32;y++)for(int x=0;x<32;x++)if(x<16)stripe.pixels[y*32+x]={255,0,0,255};else if(y<16)stripe.pixels[y*32+x]={0,255,0,255};
    auto b=optimize(stripe,10);assert(b.shapes.size()==2&&b.loss==0);
    auto str=serialize(stripe,b.shapes,10,8,2);assert(std::count(str.begin(),str.end(),';')==2&&str.find("57,8")!=std::string::npos);
    Image grad{48,48,std::vector<Pixel>(2304)};
    for(int y=0;y<48;y++)for(int x=0;x<48;x++)grad.pixels[y*48+x]={uint8_t(x*5),uint8_t(y*5),uint8_t((x+y)*2),255};
    auto c=optimize(grad,20),d=optimize(grad,100);assert(c.shapes.size()<=20&&d.shapes.size()<=100&&d.loss<=c.loss);
    Image empty{12,12,std::vector<Pixel>(144)};assert(optimize(empty,100).shapes.empty());
    std::cout<<"PASS: opaque, transparency, shape compression, serialization, budget, fidelity, empty image. "<<c.loss<<" -> "<<d.loss<<"\n";
}
