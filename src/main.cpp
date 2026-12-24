#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include "win_image.hpp"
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
            auto result=art::optimize(image,limit);
            if(result.shapes.empty()){
                MessageBoxW(owner,L"No visible objects were produced. Try raising detail/object limit.",L"GD Art Importer",MB_OK|MB_ICONINFORMATION);return;
            }
            auto prompt=L"Build "+std::to_wstring(result.shapes.size())+L" editable decorations?\n\n"
                        L"Save your level first. The artwork will be placed near the editor camera.\n"
                        L"Use Geode mod settings to change width, detail, group, layer and object limit.";
            if(MessageBoxW(owner,prompt.c_str(),L"GD Art Importer",MB_OKCANCEL|MB_ICONQUESTION)!=IDOK)return;
            auto raw=art::serialize(image,result.shapes,width,group,layer);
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
            log::info("Imported {} art objects using {}",objects->count(),result.method);
        } catch(std::exception const& e) {
            MessageBoxA(owner,e.what(),"GD Art Importer",MB_OK|MB_ICONERROR);
        }
    }
};
