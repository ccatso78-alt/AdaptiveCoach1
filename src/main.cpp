#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include "Coach.hpp"
#include <cstdint>
#include <string_view>
using namespace geode::prelude;
namespace {
coach::Store& db(){static auto v=coach::Store::decode(Mod::get()->getSavedValue<std::string>("coach-data"));return v;}
void save(){Mod::get()->setSavedValue("coach-data",db().encode());}
bool enabled(){return Mod::get()->getSettingValue<bool>("enabled");}
bool forceEnabled(){return enabled()&&Mod::get()->getSettingValue<bool>("force-training");}
std::string identity(GJGameLevel* l){
    // Stable content fingerprint; local copies with different start positions have different keys.
    std::uint64_t hash=14695981039346656037ULL;
    auto feed=[&](std::string_view s){for(unsigned char c:s){hash^=c;hash*=1099511628211ULL;}hash^=255;hash*=1099511628211ULL;};
    feed(l->m_levelName.c_str());feed(l->m_levelString.c_str());
    return fmt::format("{:016x}",hash);
}
std::string spid(StartPosObject* p){if(!p)return "zero";return fmt::format("{}:{}",std::llround(p->getPositionX()*10),std::llround(p->getPositionY()*10));}
void alert(char const* title,std::string const& text){FLAlertLayer::create(title,text,"OK")->show();}
}
class $modify(CoachPlay,PlayLayer){
public:
    struct Fields {
        std::string key,name,attemptStart;
        std::vector<StartPosObject*> objects;
        coach::Drill drill;
        bool ready=false, tracking=false, ended=false, resetting=false, autoSuppressed=false, pending=false;
        double from=0, furthest=0;
        int freeAttempts=0;
        CCLabelBMFont* hud=nullptr;
        std::string lastHud;
    };
    bool classic(){return m_levelSettings && !m_levelSettings->m_platformerMode;}
    double percent(){auto p=double(getCurrentPercent());return std::isfinite(p)?std::clamp(p,0.,100.):0.;}
    coach::Group& group(){auto& g=db().groups[db().groupKey(m_fields->key)];if(g.name.empty())g.name=m_fields->name;return g;}
    bool copy(){return db().isCopy(m_fields->key);}
    StartPosObject* findStart(std::string const& id){for(auto* p:m_fields->objects)if(spid(p)==id)return p;return nullptr;}
    std::vector<coach::Start> available(){
        std::vector<coach::Start> out;auto& known=db().starts[m_fields->key];
        for(auto* p:m_fields->objects){auto it=known.find(spid(p));if(it!=known.end())out.push_back(it->second);}
        return out;
    }
    std::optional<coach::Target> recommendation(){return coach::choose(group().stats,available());}
    bool queueTraining(){
        if(!m_fields->ready||!classic()||!copy()||m_isPracticeMode||!forceEnabled()||m_fields->drill.target)return false;
        auto t=recommendation();if(!t)return false;
        m_fields->drill.begin(*t);m_fields->pending=true;m_fields->freeAttempts=0;return true;
    }
    void cancelDrill(){m_fields->drill.cancel();m_fields->pending=false;m_fields->freeAttempts=0;}
    void addObject(GameObject* obj){PlayLayer::addObject(obj);if(obj&&obj->m_objectID==31)m_fields->objects.push_back(static_cast<StartPosObject*>(obj));}
    void setupHasCompleted(){
        PlayLayer::setupHasCompleted();auto f=m_fields.self();
        if(!m_level||!classic())return;
        f->key=identity(m_level);f->name=m_level->m_levelName.c_str();f->ready=true;
        f->hud=CCLabelBMFont::create("", "bigFont.fnt");f->hud->setScale(.28f);f->hud->setAnchorPoint({0,1});
        auto win=CCDirector::get()->getWinSize();f->hud->setPosition({5,win.height-25});f->hud->setID("adaptive-coach-hud"_spr);
        auto* parent=m_uiLayer?static_cast<CCNode*>(m_uiLayer):static_cast<CCNode*>(this);parent->addChild(f->hud,100);
        group();
    }
    void resetLevel(){
        auto f=m_fields.self();if(f->resetting){PlayLayer::resetLevel();return;}
        f->resetting=true;
        bool changedStart=false;
        if(f->ready){
            // Record completed portions of voluntarily restarted drill runs, without inventing a death.
            if(f->tracking&&!f->ended&&enabled()&&!m_isPracticeMode&&copy()&&f->furthest>=f->from+1.){
                group().stats.record(f->from,f->furthest,false,true);save();
            }
            if(!forceEnabled()||m_isPracticeMode||!copy()) {if(f->drill.target)cancelDrill();}
            if(auto const& t=f->drill.target){
                auto* p=findStart(t->start);auto& known=db().starts[f->key];
                auto it=known.find(t->start);
                if(!p||it==known.end()||it->second.exempt)cancelDrill();
                else if(m_startPosObject!=p){
                    // Only real, existing StartPos objects on an explicitly linked copy.
                    // Never move a player directly or modify a normal level.
                    m_isTestMode=true;setStartPosObject(p);changedStart=true;
                }
            }
        }
        PlayLayer::resetLevel();
        if(changedStart)startMusic();
        f->resetting=false;f->ended=false;f->tracking=false;f->pending=false;f->drill.resetAttempt();
    }
    void startTracking(){
        auto f=m_fields.self();if(!f->ready||!enabled()||m_isPracticeMode||!classic()||!m_player1)return;
        f->attemptStart=spid(m_startPosObject);f->from=m_startPosObject?percent():0.;f->furthest=f->from;f->tracking=true;
        if(m_startPosObject){auto& s=db().starts[f->key][f->attemptStart];if(s.id.empty()){s.id=f->attemptStart;s.percent=f->from;save();}}
    }
    void finishAttempt(double p,bool died){
        auto f=m_fields.self();if(!f->ready||!f->tracking||f->ended||!enabled()||m_isPracticeMode)return;
        f->ended=true;f->furthest=std::max(f->furthest,p);
        // Unlinked startpos runs are not mistaken for full runs.
        bool isCopy=copy();if(!isCopy && f->attemptStart!="zero")return;
        group().stats.record(f->from,died?p:100.,died,isCopy);save();
        bool had=bool(f->drill.target);
        if(had){if(f->drill.finish(f->attemptStart))f->freeAttempts=0;}
        else if(isCopy&&!f->autoSuppressed&&forceEnabled()){
            ++f->freeAttempts;
            if(f->freeAttempts>=Mod::get()->getSettingValue<int64_t>("attempts-between-drills"))queueTraining();
        }
    }
    void updateHud(){
        auto f=m_fields.self();if(!f->hud)return;f->hud->setVisible(enabled()&&Mod::get()->getSettingValue<bool>("show-hud"));
        if(!f->hud->isVisible())return;
        std::string msg;
        if(auto const& t=f->drill.target){msg=fmt::format("{} {:.1f} -> {:.0f}% | {}/{}",f->pending?"NEXT DRILL":"DRILL",t->from,t->goal,f->drill.successes,t->required);f->hud->setColor({255,195,105});}
        else {msg=copy()?"Coach: linked copy":"Coach: tracking main";f->hud->setColor({160,235,200});}
        if(msg!=f->lastHud){f->hud->setString(msg.c_str());f->lastHud=msg;}
    }
    void postUpdate(float dt){
        PlayLayer::postUpdate(dt);auto f=m_fields.self();if(!f->ready)return;
        if(!enabled()||m_isPracticeMode){f->tracking=false;cancelDrill();updateHud();return;}
        if(!f->tracking&&!f->ended&&m_player1&&!m_player1->m_isDead)startTracking();
        if(f->tracking&&!f->ended&&m_player1&&!m_player1->m_isDead){
            if(spid(m_startPosObject)!=f->attemptStart){f->tracking=false;startTracking();}
            double p=percent();f->furthest=std::max(f->furthest,p);
            if(!f->pending&&f->drill.observe(f->attemptStart,p))f->freeAttempts=0;
        }
        updateHud();
    }
    void destroyPlayer(PlayerObject* player,GameObject* object){
        auto f=m_fields.self();double p=f->ready?percent():0.;
        bool wasDead=player&&player->m_isDead;
        PlayLayer::destroyPlayer(player,object);
        if(f->ready&&object!=m_anticheatSpike&&!wasDead&&player&&player->m_isDead){
            if(!f->tracking&&!f->ended)startTracking();
            finishAttempt(p,true);
        }
    }
    void levelComplete(){
        auto f=m_fields.self();if(f->ready&&f->tracking&&!m_isPracticeMode){if(f->drill.observe(f->attemptStart,100.))f->freeAttempts=0;finishAttempt(100.,false);}
        PlayLayer::levelComplete();
    }
    void markMain(){auto f=m_fields.self();if(!f->ready)return; if(copy()){alert("Adaptive Coach","This level is already a linked copy. Unlink it first.");return;}db().selectedMain=f->key;group().name=f->name;save();alert("Main selected",f->name+"\nOpen your startpos copy, pause, and choose Link copy.");}
    void linkCopy(){auto f=m_fields.self();if(!f->ready)return;auto& s=db();if(s.selectedMain.empty()||s.selectedMain==f->key||f->objects.empty()||s.isCopy(s.selectedMain)){alert("Cannot link","Select the original first. Then open a separate level containing StartPos objects.");return;}cancelDrill();f->tracking=false;f->ended=true;s.links[f->key]=s.selectedMain;save();alert("Copy linked","Stats now go to "+group().name+". Use StartPos Switcher to visit each start once. Restart to track the next attempt.");}
    void unlinkCopy(){if(!copy()){alert("Adaptive Coach","This is not a linked copy.");return;}cancelDrill();m_fields->tracking=false;m_fields->ended=true;db().links.erase(m_fields->key);save();alert("Copy unlinked","Shared history stays with the original level. Restart to track independently.");}
    void exemption(){auto f=m_fields.self();if(!copy()||!m_startPosObject){alert("Adaptive Coach","Switch to a real StartPos in a linked copy first.");return;}auto id=spid(m_startPosObject);auto& known=db().starts[f->key];auto it=known.find(id);if(it==known.end()){alert("Adaptive Coach","Resume briefly so the coach can register this start, then pause again.");return;}it->second.exempt=!it->second.exempt;if(it->second.exempt&&f->drill.target&&f->drill.target->start==id)cancelDrill();save();alert("StartPos exemption",fmt::format("{:.1f}%: {}",it->second.percent,it->second.exempt?"Do not force train":"Eligible for forced drills"));}
    void manualTrain(){if(queueTraining())alert("Drill queued","Resume and restart, or die. The next reset will select the target StartPos.");else alert("No drill queued","Requires a linked copy, enabled forced training, a known eligible StartPos, and enough death data. An existing drill may already be active.");}
    void skip(){auto f=m_fields.self();cancelDrill();f->autoSuppressed=!f->autoSuppressed;alert("Training lock",f->autoSuppressed?"Released. Automatic drills suspended until you toggle this again or re-enter the level.":"Automatic drills enabled again.");}
    void status(){
        auto f=m_fields.self();auto const& g=group();auto hs=coach::hotspots(g.stats);std::string text=fmt::format("Profile: {}\n{} | Main: {} / Copy: {} attempts\n",g.name,copy()?"Linked copy":"Main or unlinked",g.stats.mainAttempts,g.stats.copyAttempts);
        text+="Weakest sections (smoothed death risk):\n";if(hs.empty())text+="Collect more attempts.\n";
        for(size_t i=0;i<std::min<size_t>(3,hs.size());++i){auto const& h=hs[i];text+=fmt::format("{}%: {:.0f}% risk ({}/{} deaths)\n",h.bin,h.risk*100,h.deaths,h.reached);}
        if(copy()) {auto ss=available();text+=fmt::format("Known starts: {}/{}\n",ss.size(),f->objects.size());if(m_startPosObject){auto id=spid(m_startPosObject);for(auto const& s:ss)if(s.id==id)text+=fmt::format("Current {:.1f}%: {}\n",s.percent,s.exempt?"EXEMPT":"eligible");}if(auto t=recommendation())text+=fmt::format("Recommended: {:.1f} -> {:.0f}%\n",t->from,t->goal);}
        if(auto const& t=f->drill.target)text+=fmt::format("LOCK: {:.1f} -> {:.0f}% ({}/{})\n",t->from,t->goal,f->drill.successes,t->required);
        alert("Adaptive Coach",text);
    }
};
class $modify(CoachPause,PauseLayer){
public:
    CoachPlay* coachLayer(){auto* p=PlayLayer::get();if(!p)return nullptr;auto* c=static_cast<CoachPlay*>(p);return c->m_fields->ready?c:nullptr;}
    void customSetup(){
        PauseLayer::customSetup();if(!coachLayer())return;
        auto* menu=CCMenu::create();auto win=CCDirector::get()->getWinSize();menu->setPosition({win.width-55,win.height/2});menu->setID("adaptive-coach-menu"_spr);
        auto add=[&](char const* name,SEL_MenuHandler cb,float y){auto* label=CCLabelBMFont::create(name,"bigFont.fnt");label->setScale(.34f);auto* b=CCMenuItemSpriteExtra::create(label,this,cb);b->setPosition({0,y});menu->addChild(b);};
        add("COACH STATS",menu_selector(CoachPause::onStats),72);add("SET MAIN",menu_selector(CoachPause::onMain),48);add("LINK COPY",menu_selector(CoachPause::onLink),24);add("UNLINK COPY",menu_selector(CoachPause::onUnlink),0);add("EXEMPT SP",menu_selector(CoachPause::onExempt),-24);add("TRAIN NOW",menu_selector(CoachPause::onTrain),-48);add("SKIP / AUTO",menu_selector(CoachPause::onSkip),-72);addChild(menu,20);
    }
    void onStats(CCObject*){if(auto* c=coachLayer())c->status();}
    void onMain(CCObject*){if(auto* c=coachLayer())c->markMain();}
    void onLink(CCObject*){if(auto* c=coachLayer())c->linkCopy();}
    void onUnlink(CCObject*){if(auto* c=coachLayer())c->unlinkCopy();}
    void onExempt(CCObject*){if(auto* c=coachLayer())c->exemption();}
    void onTrain(CCObject*){if(auto* c=coachLayer())c->manualTrain();}
    void onSkip(CCObject*){if(auto* c=coachLayer())c->skip();}
};
