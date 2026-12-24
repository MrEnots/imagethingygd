#pragma once
#include <Geode/Geode.hpp>
#include <Geode/cocos/misc_nodes/CCRenderTexture.h>
#include <Geode/cocos/platform/CCImage.h>
#include "vector_optimizer.hpp"
#include <set>
namespace art::gd_catalog {
// Run on the game thread. Only numeric silhouette boundaries are retained;
// source textures remain in the user's own GD installation.
inline vector::Catalog scan(){
    using namespace geode::prelude;
    vector::Catalog result;
    auto toolbox=ObjectToolbox::sharedState();
    auto cache=CCSpriteFrameCache::sharedSpriteFrameCache();
    constexpr int N=24;
    auto rt=CCRenderTexture::create(N,N);
    if(!toolbox||!cache||!rt)return result;
    std::set<std::string> seen;
    for(auto const& [id,name]:toolbox->m_allKeys){
        // Baseline primitives are already measured. The old black triangle is intentionally excluded.
        if(id==3092||id==497||id==1747||name.empty())continue;
        auto frame=cache->spriteFrameByName(name.c_str());
        if(!frame)continue;
        // Avoid creating trigger/portal/ring classes for non-deco frames.
        if(name.starts_with("edit_")||name.starts_with("portal_")||name.starts_with("ring_")||name.starts_with("player_"))continue;
        auto obj=GameObject::createWithKey(id);
        if(!obj||obj->getType()!=GameObjectType::Decoration||obj->m_hasColorSprite)continue;
        auto sprite=CCSprite::createWithSpriteFrame(frame);
        if(!sprite)continue;
        auto sz=sprite->getContentSize();auto real=obj->getContentSize();
        if(sz.width<=0||sz.height<=0||real.width<=0||real.height<=0)continue;
        sprite->setPosition({N*.5f,N*.5f});sprite->setScaleX(N/sz.width);sprite->setScaleY(N/sz.height);
        rt->beginWithClear(0,0,0,0);sprite->visit();rt->end();
        auto image=rt->newCCImage(true);
        if(!image)continue;
        auto bytes=image->getData();int w=image->getWidth(),h=image->getHeight();
        if(!bytes||!image->hasAlpha()||w<N||h<N){image->release();continue;}
        std::vector<uint8_t> mask(N*N);int solid=0,dark=0,partial=0;
        for(int y=0;y<N;++y)for(int x=0;x<N;++x){
            auto px=bytes+4*(size_t((y+.5)*h/N)*w+size_t((x+.5)*w/N));
            int a=px[3],v=std::min({int(px[0]),int(px[1]),int(px[2])});
            if(a>=192){mask[y*N+x]=1;++solid;if(v<std::min(230,a-12))++dark;}
            else if(a>=32)++partial;
        }
        image->release();
        // Flat white/opaque pixels are reliably tintable. Reject gradients, baked black,
        // multicolour art, glow-only and soft/complex textures instead of corrupting frames.
        if(solid<12||solid>N*N-5||dark*20>solid||partial*3>solid)continue;
        std::string key(mask.begin(),mask.end());if(!seen.insert(key).second)continue;
        auto m=vector::makeMask(id,real.width,real.height,N,mask);
        if(m.edges.size()>=4&&m.edges.size()<=160)result.push_back(std::move(m));
    }
    return result;
}
inline vector::Catalog const& get(){
    static vector::Catalog cache=[](){
        try{
            auto result=scan();
            geode::log::info("Scanned {} compatible unique decorative silhouettes",result.size());
            return result;
        }catch(std::exception const& e){geode::log::warn("Decoration catalog unavailable: {}",e.what());return vector::Catalog{};}
    }();
    return cache;
}
}
