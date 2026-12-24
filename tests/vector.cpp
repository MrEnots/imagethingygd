#include "vector_optimizer.hpp"
#include <cassert>
#include <iostream>
int main(){
    using namespace art; using namespace art::vector;
    Image logo{96,96,std::vector<Pixel>(96*96,{22,40,73,255})};
    Primitive ellipse{Kind::Ellipse,48,48,29,20,.44,{245,190,80,255}};
    spans(ellipse,logo,[&](Span s){for(int x=s.l;x<s.r;++x)logo.pixels[s.y*logo.w+x]=ellipse.color;});
    auto result=art::vector::optimize(logo,40,128,2);
    auto old=art::optimize(logo,40); auto economical=art::vector::optimize(logo,40,128,5); std::cout<<"Economical ellipse: "<<economical.shapes.size()<<" objects, error "<<rmsePercent(logo,economical.loss)<<"%\n"; assert(economical.shapes.size()<=8);
    std::cout<<"Ellipse: "<<result.shapes.size()<<" objects, error "<<rmsePercent(logo,result.loss)<<"%; old 40-object error "<<rmsePercent(logo,old.loss)<<"%\n";
    assert(result.shapes.size()<=40&&result.loss<=old.loss);
    assert(std::any_of(result.shapes.begin(),result.shapes.end(),[](auto p){return p.kind==Kind::Ellipse;}));
    Image tri{80,80,std::vector<Pixel>(80*80)};
    Primitive t{Kind::Triangle,40,40,30,30,0,{230,100,70,255}};
    spans(t,tri,[&](Span s){for(int x=s.l;x<s.r;++x)tri.pixels[s.y*tri.w+x]=t.color;});
    auto tr=art::vector::optimize(tri,80,128,1,true,true);
    std::cout<<"Transparent triangle: "<<tr.shapes.size()<<" objects, error "<<rmsePercent(tri,tr.loss)<<"%\n";
    assert(tr.shapes.size()<8&&rmsePercent(tri,tr.loss)<6);
    auto text=art::vector::serialize(tri,tr.shapes,20,9,0);
    assert(text.find("1,1747,")!=std::string::npos && text.find("121,1")!=std::string::npos);
    auto safe=art::vector::optimize(tri,80,128,3);
    assert(std::none_of(safe.shapes.begin(),safe.shapes.end(),[](auto p){return p.kind==Kind::Triangle;}));
    auto safeText=art::vector::serialize(tri,safe.shapes,20,9,0);
    assert(safeText.find("1,1747,")==std::string::npos);
    Image transparent{32,32,std::vector<Pixel>(1024)};
    assert(art::vector::optimize(transparent,100,32,0).shapes.empty());
    Image solid{32,32,std::vector<Pixel>(1024,{20,30,40,255})};
    auto s=art::vector::optimize(solid,100,32,1);
    assert(s.shapes.size()==1&&s.loss==0);
    auto rect=art::vector::optimize(logo,5,32,0,false,false);
    assert(rect.shapes.size()<=5&&std::all_of(rect.shapes.begin(),rect.shapes.end(),[](auto p){return p.kind==Kind::Rectangle;}));
    std::cout<<"PASS: vector geometry, layers, transparency, budget, early stop, primitive export and ID fallback.\n";
}

