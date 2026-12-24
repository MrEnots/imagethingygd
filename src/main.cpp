#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include "win_image.hpp"
#include "vector_optimizer.hpp"
using namespace geode::prelude;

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
        menu->addChild(button);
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
            bool triangle=mod->getSettingValue<bool>("allow-triangle") && hasFrame(1747,"lighttriangle_01_02_color_001.png");
            int effort=int(mod->getSettingValue<int64_t>("search-effort"));
            int target=int(mod->getSettingValue<int64_t>("target-error"));
            auto result=art::vector::optimize(image,limit,effort,target,ellipse,triangle);
            if(result.shapes.empty()){
                MessageBoxW(owner,L"No visible objects were produced. Try raising detail/object limit.",L"GD Art Importer",MB_OK|MB_ICONINFORMATION);return;
            }
            size_t rectangles=0,ellipses=0,triangles=0;
            for(auto const& p:result.shapes){
                if(p.kind==art::vector::Kind::Ellipse)++ellipses;
                else if(p.kind==art::vector::Kind::Triangle)++triangles;
                else ++rectangles;
            }
            std::wostringstream promptStream;
            promptStream<<L"Build "<<result.shapes.size()<<L" editable shapes?\n\n"
                <<rectangles<<L" rectangles, "<<ellipses<<L" ellipses, "<<triangles<<L" triangles\n"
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
};
