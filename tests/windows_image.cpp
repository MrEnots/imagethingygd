#include "win_image.hpp"
#include <iostream>
int wmain(int argc,wchar_t** argv){
    if(argc<2)return 2;
    auto image=art::readImage(argv[1],192);
    auto result=art::optimize(image,1000);
    if(result.shapes.empty())return 3;
    std::cout<<"WIC image decode and optimization PASS: "<<image.w<<"x"<<image.h<<", "<<result.shapes.size()<<" shapes\n";
}
