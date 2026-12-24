#include "win_video.hpp"
#include <iostream>
#include <cassert>
int wmain(int argc,wchar_t** argv){
    assert(argc==2);
    int updates=0;auto clip=art::readVideo(std::filesystem::path(argv[1]),64,8,16,[&](int done,int max){assert(done<=max&&max==16);++updates;});assert(updates>0);
    std::cout<<"Frames="<<clip.frames.size()<<" duration="<<clip.sourceSeconds<<" dimensions="<<clip.frames[0].w<<"x"<<clip.frames[0].h<<"\n";
    assert(clip.frames.size()>=7&&clip.frames.size()<=9); // one-second fixture
    auto const& first=clip.frames.front();
    auto top=first.at(2,2),bottom=first.at(2,first.h-3);
    std::cout<<"Top RGB "<<int(top.r)<<","<<int(top.g)<<","<<int(top.b)<<" bottom "<<int(bottom.r)<<","<<int(bottom.g)<<","<<int(bottom.b)<<"\n";
    assert(top.r>200&&top.b<40&&bottom.b>200&&bottom.r<40);
    bool cancelled=false;try{art::readVideo(std::filesystem::path(argv[1]),64,8,16,[](int done,int){if(done>=2)throw std::runtime_error("cancel");});}catch(std::runtime_error const& e){cancelled=std::string(e.what())=="cancel";}assert(cancelled);
    auto fast=art::readVideo(std::filesystem::path(argv[1]),512,120,6000);assert(fast.frames.size()>=119&&fast.frames.size()<=121);
    std::cout<<"PASS: video decoder, timestamps and RGB orientation.\n";
}
