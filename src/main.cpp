#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include "win_image.hpp"
#include "vector_optimizer.hpp"
#include "animation.hpp"
#include "win_video.hpp"
#include <atomic>
#include <thread>
#include <memory>
#include <unordered_set>
using namespace geode::prelude;
static std::atomic_bool animationBusy{false};

class $modify(ArtImporterUI, EditorUI) {
    bool init(LevelEditorLayer* layer) {
        if (!EditorUI::init(layer)) return false;
        auto menu=CCMenu::create();
        auto sprite=ButtonSprite::create("Import Art");
        sprite->setScale(.6f);
        auto button=CCMenuItemSpriteExtra::create(sprite,this,menu_selector(ArtImporterUI::onArt));
        button->setID("art-import-button"_spr);
        menu->setID("art-import-menu"_spr);
        auto size=CCDirector::sharedDirector()->getWinSize();
        menu->setPosition({size.width*.5f,size.height-34.f});
        button->setPosition({-64.f,0.f});
        menu->addChild(button);
        auto animSprite=ButtonSprite::create("Import Animation");
        animSprite->setScale(.6f);
        auto animButton=CCMenuItemSpriteExtra::create(animSprite,this,menu_selector(ArtImporterUI::onAnimation));
        animButton->setID("animation-import-button"_spr);
        animButton->setPosition({64.f,0.f});
        menu->addChild(animButton);
        this->addChild(menu,100);
        return true;
    }
    void onArt(CCObject*) {
        HWND owner=GetActiveWindow();
        if(!owner)owner=GetForegroundWindow();
        try {
            auto path=art::pick(owner);if(!path)return;
            auto mod=Mod::get();
            int detail=int(mod->getSettingValue<int64_t>("detail"));
            int limit=int(mod->getSettingValue<int64_t>("object-limit"));
            int width=int(mod->getSettingValue<int64_t>("width"));
            int layer=int(mod->getSettingValue<int64_t>("layer"));
            int group=int(mod->getSettingValue<int64_t>("group"));
            auto image=art::readImage(*path,detail);
            auto toolbox=ObjectToolbox::sharedState();
            auto hasFrame=[&](int id,char const* expected){
                auto f=toolbox?toolbox->intKeyToFrame(id):nullptr;
                return f && std::string(f)==expected;
            };
            bool ellipse=mod->getSettingValue<bool>("allow-ellipse") && hasFrame(497,"d_circle_02_001.png");
            // Object 1747 produced black artifacts in a live editor test; do not import it.
            int effort=int(mod->getSettingValue<int64_t>("search-effort"));
            int target=int(mod->getSettingValue<int64_t>("target-error"));
            auto result=art::vector::optimize(image,limit,effort,target,ellipse,false);
            if(result.shapes.empty()){
                MessageBoxW(owner,L"No visible objects were produced. Try raising detail/object limit.",L"GD Art Importer",MB_OK|MB_ICONINFORMATION);return;
            }
            size_t rectangles=0,ellipses=0;
            for(auto const& p:result.shapes){
                if(p.kind==art::vector::Kind::Ellipse)++ellipses;
                else ++rectangles;
            }
            std::wostringstream promptStream;
            promptStream<<L"Build "<<result.shapes.size()<<L" editable shapes?\n\n"
                <<rectangles<<L" rectangles, "<<ellipses<<L" ellipses\n"
                <<L"Estimated image error: "<<std::fixed<<std::setprecision(1)
                <<art::vector::rmsePercent(image,result.loss)<<L"%\n\n"
                <<L"Save your level first. The artwork will be placed near the editor camera.";
            auto prompt=promptStream.str();
            if(MessageBoxW(owner,prompt.c_str(),L"GD Art Importer",MB_OKCANCEL|MB_ICONQUESTION)!=IDOK)return;
            auto raw=art::vector::serialize(image,result.shapes,width,group,layer);
            // Native editor paste operation: independent of system clipboard and BetterEdit.
            // Pass withColor=false because the object string uses absolute HSV and no custom channels.
            auto objects=this->pasteObjects(raw,false,false);
            if(!objects||!objects->count()){
                MessageBoxW(owner,L"The editor did not accept the object string. Check that the editor layer is unlocked.",L"GD Art Importer",MB_OK|MB_ICONERROR);return;
            }
            auto size=CCDirector::sharedDirector()->getWinSize();
            if(m_editorLayer && m_editorLayer->m_objectLayer){
                auto center=m_editorLayer->m_objectLayer->convertToNodeSpace({size.width*.5f,size.height*.55f});
                this->repositionObjectsToCenter(objects,center,true);
            }
            this->updateButtons();
            log::info("Imported {} vector art objects",objects->count());
        } catch(std::exception const& e) {
            MessageBoxA(owner,e.what(),"GD Art Importer",MB_OK|MB_ICONERROR);
        }
    }
    void onAnimation(CCObject*) {
        HWND owner=GetActiveWindow();if(!owner)owner=GetForegroundWindow();
        if(animationBusy.load()) {
            MessageBoxW(owner,L"An animation is already being processed.",L"GD Art Importer",MB_OK|MB_ICONINFORMATION);return;
        }
        if(!m_editorLayer)return;
        try {
            auto path=art::pickVideo(owner);if(!path)return;
            auto mod=Mod::get();
            auto setting=[&](char const* name){return int(mod->getSettingValue<int64_t>(name));};
            int fps=setting("animation-fps"),maxFrames=setting("animation-frames");
            int detail=setting("animation-detail"),budget=setting("animation-shapes");
            int total=setting("animation-total"),target=setting("animation-error"),effort=setting("animation-effort");
            int width=setting("width"),layer=setting("layer");
            auto toolbox=ObjectToolbox::sharedState();
            auto frame=toolbox?toolbox->intKeyToFrame(497):nullptr;
            bool ellipse=mod->getSettingValue<bool>("allow-ellipse")&&frame&&std::string(frame)=="d_circle_02_001.png";
            std::wostringstream question;
            question<<L"Extract up to "<<maxFrames<<L" frames at "<<fps<<L" FPS?\n\n"
                <<L"The video is decoded locally, without audio. The optimizer will reuse/move similar parts and generate native Geometry Dash triggers.\n\n"
                <<L"Processing runs in the background. Stay in this level and save before importing. The editor will ask before adding any objects.";
            if(MessageBoxW(owner,question.str().c_str(),L"Import Animation",MB_OKCANCEL|MB_ICONQUESTION)!=IDOK)return;
            if(animationBusy.exchange(true))return;
            auto originalLayer=m_editorLayer;
            this->retain();
            try{
                std::thread([this,owner,originalLayer,path=*path,fps,maxFrames,detail,budget,total,target,effort,width,layer,ellipse](){
                    try{
                        auto video=art::readVideo(path,detail,fps,maxFrames);
                        auto plan=std::make_shared<art::animation::Plan>(art::animation::optimize(video.frames,fps,budget,effort,target,ellipse,total));
                        bool limited=video.limited;
                        Loader::get()->queueInMainThread([this,owner,originalLayer,plan,width,layer,limited](){
                            try{
                                if(LevelEditorLayer::get()!=originalLayer) {
                                    MessageBoxW(owner,L"The original editor was closed. No objects were added.",L"Import Animation",MB_OK|MB_ICONINFORMATION);
                                }else{
                                    std::unordered_set<int> reserved;
                                    auto data=art::animation::serialize(*plan,width,layer,[&](){
                                        int group=originalLayer->getNextFreeGroupID(reserved);
                                        reserved.insert(group);return group;
                                    });
                                    if(data.objects+data.triggers>20000)throw std::runtime_error("Animation is too large. Reduce frame count, FPS or shapes per frame.");
                                    std::wostringstream report;
                                    report<<L"Build animation?\n\n"
                                        <<plan->frames<<L" frames at "<<plan->fps<<L" FPS ("<<std::fixed<<std::setprecision(2)<<double(plan->frames)/plan->fps<<L" seconds)\n"
                                        <<data.objects<<L" unique art objects, "<<data.triggers<<L" triggers, "<<data.groups<<L" groups\n"
                                        <<plan->reused<<L" retained shape instances, "<<plan->moved<<L" moved shape instances\n"
                                        <<L"Estimated mean image error: "<<std::setprecision(1)<<plan->meanError<<L"% (worst "<<plan->worstError<<L"%)\n";
                                    if(limited)report<<L"Only the initial portion of this video is included. Raise the frame limit for a longer clip.\n";
                                    report<<L"\nThe animation starts at the single normal Spawn trigger and follows the camera. The final frame is hidden at the end. Move the whole imported selection together. Save first.";
                                    if(MessageBoxW(owner,report.str().c_str(),L"Import Animation",MB_OKCANCEL|MB_ICONQUESTION)==IDOK){
                                        auto objects=this->pasteObjects(data.raw,false,false);
                                        if(!objects||!objects->count())throw std::runtime_error("The editor rejected the animation object string.");
                                        auto size=CCDirector::sharedDirector()->getWinSize();
                                        if(m_editorLayer&&m_editorLayer->m_objectLayer){
                                            auto center=m_editorLayer->m_objectLayer->convertToNodeSpace({size.width*.5f,size.height*.55f});
                                            // Place the art (rather than the possibly tall trigger bank) at the editor camera.
                                            GameObject* kickoff=nullptr;
                                            for(unsigned i=0;i<objects->count();++i){
                                                auto object=static_cast<GameObject*>(objects->objectAtIndex(i));
                                                if(object->m_objectID==1268){
                                                    auto trigger=static_cast<EffectGameObject*>(object);
                                                    if(!trigger->m_isSpawnTriggered&&trigger->m_targetGroupID==data.kickoffGroup){kickoff=object;break;}
                                                }
                                            }
                                            if(kickoff){
                                                auto startPos=kickoff->getPosition();
                                                CCPoint delta={std::max(30.f,center.x-240.f)-startPos.x,center.y-startPos.y};
                                                for(unsigned i=0;i<objects->count();++i)this->moveObject(static_cast<GameObject*>(objects->objectAtIndex(i)),delta);
                                            }else this->repositionObjectsToCenter(objects,center,true);
                                        }
                                        this->updateButtons();
                                        if(objects->count()!=data.objects+data.triggers)
                                            MessageBoxW(owner,L"Some animation objects could not be pasted. Undo the import and reduce the object budget.",L"Import Animation",MB_OK|MB_ICONWARNING);
                                        else log::info("Imported {} art objects and {} native animation triggers",data.objects,data.triggers);
                                    }
                                }
                            }catch(std::exception const& e){MessageBoxA(owner,e.what(),"Import Animation",MB_OK|MB_ICONERROR);}
                            animationBusy.store(false);this->release();
                        });
                    }catch(std::exception const& e){
                        std::string error=e.what();
                        Loader::get()->queueInMainThread([this,owner,error=std::move(error)](){
                            MessageBoxA(owner,error.c_str(),"Import Animation",MB_OK|MB_ICONERROR);
                            animationBusy.store(false);this->release();
                        });
                    }
                }).detach();
            }catch(...){animationBusy.store(false);this->release();throw;}
        }catch(std::exception const& e){MessageBoxA(owner,e.what(),"Import Animation",MB_OK|MB_ICONERROR);}
    }
};
