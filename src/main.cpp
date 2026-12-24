#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/ui/Popup.hpp>
#include "win_image.hpp"
#include "vector_optimizer.hpp"
#include "animation.hpp"
#include "gd_catalog.hpp"
#include "win_video.hpp"
#include "chroma_mask.hpp"
#include <atomic>
#include <thread>
#include <memory>
#include <unordered_set>
using namespace geode::prelude;
// The active job pointer is only read/written on the game thread.
// Worker thread progress is communicated via atomics, never by opening Windows dialogs.
enum class AnimStage { Picking, Decoding, Optimizing, Preparing, Review, Placing };
struct AnimationJob {
    LevelEditorLayer* editor=nullptr;
    std::atomic<AnimStage> stage{AnimStage::Picking};
    std::atomic<int> done{0},total{0};
    std::atomic_bool cancelled{false};
};
static std::shared_ptr<AnimationJob> activeAnimation;
struct AnimationCancelled : std::exception {};

class $modify(ArtImporterUI, EditorUI) {
    struct Fields {
        CCMenuItemSpriteExtra* animationButton=nullptr;
        CCMenuItemSpriteExtra* cancelButton=nullptr;
        CCLabelBMFont* status=nullptr;
    };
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
        m_fields->animationButton=animButton;
        auto status=CCLabelBMFont::create("","bigFont.fnt");
        status->setScale(.35f);
        status->setPosition({size.width*.5f+25.f,size.height-57.f});
        status->setVisible(false);
        this->addChild(status,101);
        m_fields->status=status;
        auto cancelSprite=ButtonSprite::create("Cancel");
        cancelSprite->setScale(.45f);
        auto cancel=CCMenuItemSpriteExtra::create(cancelSprite,this,menu_selector(ArtImporterUI::onCancelAnimation));
        cancel->setID("animation-cancel-button"_spr);
        cancel->setPosition({154.f,-23.f});
        cancel->setVisible(false);
        menu->addChild(cancel);
        m_fields->cancelButton=cancel;
        this->addChild(menu,100);
        this->schedule(schedule_selector(ArtImporterUI::updateAnimationProgress),.15f);
        updateAnimationProgress(0.f);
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
            auto catalog=mod->getSettingValue<bool>("use-deco-catalog")?&art::gd_catalog::get():nullptr;
            auto result=art::vector::optimize(image,limit,effort,target,ellipse,false,catalog);
            if(result.shapes.empty()){
                MessageBoxW(owner,L"No visible objects were produced. Try raising detail/object limit.",L"GD Art Importer",MB_OK|MB_ICONINFORMATION);return;
            }
            size_t rectangles=0,ellipses=0,deco=0;
            for(auto const& p:result.shapes){
                if(p.kind==art::vector::Kind::Ellipse)++ellipses;
                else if(p.kind==art::vector::Kind::Decoration)++deco;
                else ++rectangles;
            }
            std::wostringstream promptStream;
            promptStream<<L"Build "<<result.shapes.size()<<L" editable shapes?\n\n"
                <<rectangles<<L" rectangles, "<<ellipses<<L" ellipses, "<<deco<<L" decorative shapes\n"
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
    void updateAnimationProgress(float) {
        auto job=activeAnimation;
        // A review popup belongs to its original level; don't keep a stale job after switching levels.
        if(job&&job->editor!=m_editorLayer&&job->stage.load()==AnimStage::Review){
            job->cancelled.store(true);activeAnimation.reset();job.reset();
        }
        bool busy=bool(job);
        if(m_fields->animationButton)m_fields->animationButton->setEnabled(!busy);
        if(m_fields->status)m_fields->status->setVisible(busy);
        if(!busy){
            if(m_fields->cancelButton)m_fields->cancelButton->setVisible(false);
            return;
        }
        auto stage=job->stage.load();
        auto cancelled=job->cancelled.load();
        bool canCancel=stage==AnimStage::Decoding||stage==AnimStage::Optimizing||stage==AnimStage::Review||stage==AnimStage::Preparing;
        if(m_fields->cancelButton){
            m_fields->cancelButton->setVisible(canCancel&&!cancelled);
            m_fields->cancelButton->setEnabled(canCancel&&!cancelled);
        }
        std::string status;
        if(cancelled)status="Cancelling...";
        else switch(stage){
            case AnimStage::Picking:status="Choose MP4...";break;
            case AnimStage::Decoding:status="Decoding: "+std::to_string(job->done.load())+" / up to "+std::to_string(job->total.load());break;
            case AnimStage::Optimizing:status="Optimizing frame "+std::to_string(job->done.load())+" / "+std::to_string(job->total.load());break;
            case AnimStage::Preparing:status="Preparing triggers...";break;
            case AnimStage::Review:status="Ready to import";break;
            case AnimStage::Placing:status="Building animation...";break;
        }
        if(m_fields->status)m_fields->status->setString(status.c_str());
    }
    void onCancelAnimation(CCObject*) {
        if(auto job=activeAnimation){
            job->cancelled.store(true);
            if(job->stage.load()==AnimStage::Review)activeAnimation.reset();
            updateAnimationProgress(0.f);
        }
    }
    void finishAnimation(std::shared_ptr<AnimationJob> const& job) {
        if(activeAnimation==job)activeAnimation.reset();
        if(LevelEditorLayer::get()==m_editorLayer)updateAnimationProgress(0.f);
    }
    void animationError(std::string message) {
        FLAlertLayer::create("Import Animation",std::move(message),"OK")->show();
    }
    void pasteAnimation(art::animation::Export const& data) {
        auto objects=this->pasteObjects(data.raw,false,false);
        if(!objects||!objects->count())throw std::runtime_error("The editor rejected the animation object string.");
        auto size=CCDirector::sharedDirector()->getWinSize();
        if(m_editorLayer&&m_editorLayer->m_objectLayer){
            auto center=m_editorLayer->m_objectLayer->convertToNodeSpace({size.width*.5f,size.height*.55f});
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
        if(objects->count()!=data.objects+data.triggers)throw std::runtime_error("Some animation objects could not be pasted. Undo the import and reduce the object budget.");
        log::info("Imported {} art objects and {} native animation triggers",data.objects,data.triggers);
    }
    void reviewAnimation(std::shared_ptr<AnimationJob> job,std::shared_ptr<ArtImporterUI> hold,
        std::shared_ptr<art::animation::Plan> plan,int width,int layer,bool limited,double speed) {
        if(activeAnimation!=job||job->cancelled.load()||LevelEditorLayer::get()!=job->editor){
            finishAnimation(job);return;
        }
        try{
            job->stage.store(AnimStage::Preparing);updateAnimationProgress(0.f);
            if(!plan->gradients.changes.empty()&&job->editor->getAllObjects()->count()!=0)throw std::runtime_error("The level is no longer empty; native gradients need a blank level.");
            std::unordered_set<int> reserved;
            auto data=std::make_shared<art::animation::Export>(art::animation::serialize(*plan,width,layer,[&](){
                int group=job->editor->getNextFreeGroupID(reserved);
                reserved.insert(group);return group;
            },speed));
            size_t overall=data->objects+data->triggers;
            size_t cap=size_t(Mod::get()->getSettingValue<int64_t>("animation-all-objects"));
            if(overall>cap)throw std::runtime_error("Animation needs "+std::to_string(overall)+" total objects, exceeding your configured limit of "+std::to_string(cap)+". Increase Animation total object limit in Geode settings.");
            std::ostringstream report;
            if(plan->maskedPixels)report<<"Chroma matte: "<<std::fixed<<std::setprecision(1)<<100.*plan->maskedPixels/(double(plan->w)*plan->h*plan->frames)<<"% of sampled pixels transparent.\n";
            if(data->gradientTriggers)report<<data->gradientTriggers<<" native vertex gradient commands (experimental).\n";
            report<<plan->frames<<" frames at "<<plan->fps<<" FPS ("<<std::fixed<<std::setprecision(2)<<double(plan->frames)/plan->fps/speed<<"s at "<<int(speed*100)<<"% speed).\n"
                <<data->objects<<" art objects, "<<data->triggers<<" triggers, "<<data->groups<<" groups.\n"
                <<plan->reused<<" retained, "<<plan->moved<<" moved shape instances.\n"
                <<(data->gradientTriggers?"Decoration residual: ":"Mean error: ")<<std::setprecision(1)<<plan->meanError<<"% (worst "<<plan->worstError<<"%).\n";
            if(limited)report<<"Frame limit reached. Only the beginning of the video is included.\n";
            if(overall>20000)report<<"Large import: the editor may pause or lag. Save your level first.\n";
            report<<"Starts at the normal Spawn trigger and follows the camera. Save first.";
            job->stage.store(AnimStage::Review);updateAnimationProgress(0.f);
            auto popup=geode::createQuickPopup("Build animation?",report.str(),"Cancel","Build",
                [job,hold,data](FLAlertLayer*,bool build){
                    if(activeAnimation!=job||job->cancelled.load()||LevelEditorLayer::get()!=job->editor){hold->finishAnimation(job);return;}
                    if(!build){hold->finishAnimation(job);return;}
                    job->stage.store(AnimStage::Placing);hold->updateAnimationProgress(0.f);
                    // Wait for the native popup to close before altering the editor.
                    Loader::get()->queueInMainThread([job,hold,data](){
                        try{
                            if(activeAnimation==job&&!job->cancelled.load()&&LevelEditorLayer::get()==job->editor)
                                hold->pasteAnimation(*data);
                            hold->finishAnimation(job);
                        }catch(std::exception const& e){hold->finishAnimation(job);hold->animationError(e.what());}
                    });
                },false);
            if(!popup)throw std::runtime_error("Could not open animation confirmation.");
            popup->show();
        }catch(std::exception const& e){finishAnimation(job);animationError(e.what());}
    }
    void onAnimation(CCObject*) {
        // Ignore duplicate touch/keyboard events. Never open a modal "busy" popup.
        if(activeAnimation||!m_editorLayer)return;
        auto job=std::make_shared<AnimationJob>();job->editor=m_editorLayer;
        activeAnimation=job;updateAnimationProgress(0.f);
        HWND owner=GetActiveWindow();if(!owner)owner=GetForegroundWindow();
        try{
            auto path=art::pickVideo(owner);
            if(!path){finishAnimation(job);return;}
            auto mod=Mod::get();
            auto setting=[&](char const* name){return int(mod->getSettingValue<int64_t>(name));};
            int fps=setting("animation-fps"),maxFrames=setting("animation-frames");
            int detail=setting("animation-detail"),budget=setting("animation-shapes");
            int total=setting("animation-total"),target=setting("animation-error"),effort=setting("animation-effort");
            int width=setting("animation-width"),layer=setting("layer");
            double speed=setting("animation-playback-percent")/100.;
            bool moveParts=mod->getSettingValue<bool>("animation-move-parts"),autoBudget=mod->getSettingValue<bool>("animation-auto-budget");
            bool mask=mod->getSettingValue<bool>("animation-chroma-mask");
            int maskThreshold=setting("animation-mask-threshold"),maskGap=setting("animation-mask-gap");
            bool gradients=mod->getSettingValue<bool>("animation-native-gradients");
            // Gradient IDs and grayscale channels 900-915 must not override an existing build.
            if(gradients&&m_editorLayer->getAllObjects()->count()!=0)
                throw std::runtime_error("Experimental native gradients require an empty level. Disable the setting to import into an existing level.");
            auto catalog=mod->getSettingValue<bool>("use-deco-catalog")?&art::gd_catalog::get():nullptr;
            auto toolbox=ObjectToolbox::sharedState();
            auto frame=toolbox?toolbox->intKeyToFrame(497):nullptr;
            bool ellipse=mod->getSettingValue<bool>("allow-ellipse")&&frame&&std::string(frame)=="d_circle_02_001.png";
            this->retain();
            // Copies of the shared holder are thread-safe; the final release is on the queued game-thread completion.
            auto hold=std::shared_ptr<ArtImporterUI>(this,[](ArtImporterUI* ui){ui->release();});
            job->total.store(maxFrames);job->stage.store(AnimStage::Decoding);updateAnimationProgress(0.f);
            log::info("Animation import started: {} FPS, up to {} frames",fps,maxFrames);
            std::thread([hold,job,path=*path,fps,maxFrames,detail,budget,total,target,effort,width,layer,ellipse,catalog,speed,moveParts,autoBudget,mask,maskThreshold,maskGap,gradients]() mutable {
                try{
                    auto progress=[&](int done,int count){
                        if(job->cancelled.load())throw AnimationCancelled{};
                        job->done.store(done);job->total.store(count);
                    };
                    auto video=art::readVideo(path,detail,fps,maxFrames,progress);
                    progress(0,int(video.frames.size()));job->stage.store(AnimStage::Optimizing);
                    if(autoBudget)total=std::max(total,int(video.frames.size())*budget);
                    size_t masked=0;
                    if(mask)for(int f=0;f<int(video.frames.size());++f){
                        progress(f,int(video.frames.size()));
                        masked+=art::mask::removeChroma(video.frames[f],maskThreshold,maskGap);
                    }
                    art::gradient::Mesh mesh;
                    if(gradients){
                        auto candidate=video.frames;
                        mesh=art::gradient::extract(candidate,progress);
                        // Don't use the mesh when its fixed setup/change overhead is
                        // unlikely to save objects versus several flat gradient bands.
                        size_t overhead=mesh.changes.size()+size_t(mesh.cols+1)*(mesh.rows+1)+art::gradient::levels;
                        if(mesh.cellsDrawn*4>overhead)video.frames=std::move(candidate);
                        else mesh={};
                    }
                    auto plan=std::make_shared<art::animation::Plan>(art::animation::optimize(video.frames,fps,budget,effort,target,ellipse,total,progress,catalog,moveParts));
                    plan->maskedPixels=masked;plan->gradients=std::move(mesh);
                    job->stage.store(AnimStage::Preparing);
                    bool limited=video.limited;
                    Loader::get()->queueInMainThread([hold=std::move(hold),job,plan,width,layer,limited,speed](){
                        hold->reviewAnimation(job,hold,plan,width,layer,limited,speed);
                    });
                }catch(AnimationCancelled const&){
                    Loader::get()->queueInMainThread([hold=std::move(hold),job](){hold->finishAnimation(job);});
                }catch(std::exception const& e){
                    std::string error=e.what();
                    Loader::get()->queueInMainThread([hold=std::move(hold),job,error=std::move(error)](){
                        bool show=activeAnimation==job&&!job->cancelled.load()&&LevelEditorLayer::get()==job->editor;
                        hold->finishAnimation(job);
                        if(show)hold->animationError(error);
                    });
                }
            }).detach();
        }catch(std::exception const& e){finishAnimation(job);animationError(e.what());}
    }
};


