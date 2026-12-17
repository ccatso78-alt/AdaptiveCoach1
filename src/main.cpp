#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/binding/GJGameLoadingLayer.hpp>
#include <Geode/binding/LocalLevelManager.hpp>
#include <Geode/binding/GameLevelManager.hpp>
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
std::map<std::string,coach::Session>& sessions(){static std::map<std::string,coach::Session> v;return v;}
// Retain the real online object, never synthesize a new original or edit level data.
std::map<std::string,Ref<GJGameLevel>>& originals(){static std::map<std::string,Ref<GJGameLevel>> v;return v;}
GJGameLevel* localCopy(std::string const& key){
    auto* manager=LocalLevelManager::sharedState();auto* levels=manager?manager->m_localLevels:nullptr;
    if(levels)for(unsigned i=0;i<levels->count();++i){auto* l=static_cast<GJGameLevel*>(levels->objectAtIndex(i));if(l&&identity(l)==key)return l;}
    return nullptr;
}
GJGameLevel* original(std::string const& key){
    auto it=originals().find(key);if(it!=originals().end()&&it->second.data()&&identity(it->second.data())==key)return it->second.data();
    auto id=Mod::get()->getSavedValue<int>("original-id-"+key);
    if(id>0){auto* l=GameLevelManager::sharedState()->getSavedLevel(id);if(l&&identity(l)==key)return l;}
    return nullptr;
}
void alert(char const* title,std::string const& text){FLAlertLayer::create(title,text,"OK")->show();}
}
class $modify(CoachPlay,PlayLayer){
public:
    struct Fields {
        std::string key,name,attemptStart;
        std::vector<StartPosObject*> objects;
        bool ready=false,tracking=false,ended=false,resetting=false,transition=false,armed=false;
        double from=0,furthest=0;
        CCLabelBMFont* hud=nullptr;
        std::string lastHud;
    };
    bool classic(){return m_levelSettings&&!m_levelSettings->m_platformerMode;}
    double percent(){auto p=double(getCurrentPercent());return std::isfinite(p)?std::clamp(p,0.,100.):0.;}
    std::string mainKey(){return db().groupKey(m_fields->key);}
    coach::Group& group(){auto& g=db().groups[mainKey()];if(g.name.empty())g.name=m_fields->name;return g;}
    coach::Session& session(){return sessions()[mainKey()];}
    bool copy(){return db().isCopy(m_fields->key);}
    bool linkedMain(){if(copy())return false;for(auto const& [k,v]:db().links)if(v==m_fields->key)return true;return false;}
    StartPosObject* findStart(std::string const& id){for(auto* p:m_fields->objects)if(spid(p)==id)return p;return nullptr;}
    std::vector<coach::Start> available(std::string const& key){
        std::vector<coach::Start> out;auto it=db().starts.find(key);if(it==db().starts.end())return out;
        for(auto const& [id,s]:it->second)if(key!=m_fields->key||findStart(id))out.push_back(s);
        return out;
    }
    // Find a real, accessible local copy; never redirect to an arbitrary level.
    std::optional<std::pair<std::string,coach::Target>> recommendation(){
        if(copy()){if(auto t=coach::choose(group().stats,available(m_fields->key)))return std::pair{m_fields->key,*t};return {};}
        for(auto const& [key,main]:db().links)if(main==m_fields->key&&localCopy(key)){
            if(auto t=coach::choose(group().stats,available(key)))return std::pair{key,*t};
        }return {};
    }
    bool queueTraining(){
        auto f=m_fields.self();auto& r=session();
        if(!f->ready||!classic()||(!copy()&&!linkedMain())||m_isPracticeMode||!forceEnabled()||r.drill.target||r.returnMain)return false;
        auto t=recommendation();if(!t)return false;
        // Return to the exact original must be possible before starting a forced drill.
        if(!original(mainKey()))return false;
        r.begin(t->first,t->second);f->armed=false;return true;
    }
    void cancelDrill(){session().cancel();m_fields->armed=false;}
    bool lockedHere(){auto& r=session();return r.drill.target&&r.drillCopy==m_fields->key&&copy();}
    // Defer scene changes out of the gameplay callback. Use GD's loading transition so
    // the old game layer can unload before the next PlayLayer is constructed.
    bool go(GJGameLevel* dest){
        auto f=m_fields.self();if(!dest||f->transition)return false;
        Ref<GJGameLevel> keep=dest;Ref<PlayLayer> source=static_cast<PlayLayer*>(this);
        f->transition=true;
        Loader::get()->queueInMainThread([source,keep](){
            if(PlayLayer::get()!=source.data())return;
            auto* c=static_cast<CoachPlay*>(source.data());
            if(!forceEnabled()||c->m_isPracticeMode||(!c->session().drill.target&&!c->session().returnMain)){c->m_fields->transition=false;return;}
            GJGameLoadingLayer::transitionToLoadingLayer(keep.data(),false);
        });return true;
    }
    bool route(){
        auto f=m_fields.self();auto& r=session();if(f->transition)return true;
        if(!forceEnabled()||m_isPracticeMode)return false;
        if(r.returnMain){
            if(!copy()){r.cancel();return false;}
            if(auto* l=original(mainKey()))return go(l);
            r.cancel();alert("Coach: return unavailable","Open your original level manually. The drill has ended.");return false;
        }
        if(r.drill.target&&r.drillCopy!=f->key){
            if(auto* l=localCopy(r.drillCopy))return go(l);
            r.cancel();alert("Coach: copy unavailable","The linked copy may have changed. Relink it to restore drills.");
        }return false;
    }
    bool completedDrill(){
        auto& r=session();r.returnMain=true;r.mainAttempts=r.copyAttempts=0;m_fields->armed=false;
        return route();
    }
    void addObject(GameObject* obj){PlayLayer::addObject(obj);if(obj&&obj->m_objectID==31)m_fields->objects.push_back(static_cast<StartPosObject*>(obj));}
    void setupHasCompleted(){
        PlayLayer::setupHasCompleted();auto f=m_fields.self();if(!m_level||!classic())return;
        f->key=identity(m_level);f->name=m_level->m_levelName.c_str();f->ready=true;
        if(linkedMain()||db().selectedMain==f->key){originals()[f->key]=m_level;Mod::get()->setSavedValue("original-id-"+f->key,m_level->m_levelID.value());}
        f->hud=CCLabelBMFont::create("", "bigFont.fnt");f->hud->setScale(.28f);f->hud->setAnchorPoint({0,1});
        auto win=CCDirector::get()->getWinSize();f->hud->setPosition({5,win.height-25});f->hud->setID("adaptive-coach-hud"_spr);
        auto* parent=m_uiLayer?static_cast<CCNode*>(m_uiLayer):static_cast<CCNode*>(this);parent->addChild(f->hud,100);group();
        // A completed drill arriving at its main is released before the first attempt.
        if(!copy()&&session().returnMain)session().cancel();
    }
    void deferReset(){
        auto f=m_fields.self();if(f->transition)return;f->transition=true;
        Ref<PlayLayer> source=static_cast<PlayLayer*>(this);
        Loader::get()->queueInMainThread([source](){if(PlayLayer::get()!=source.data())return;auto* c=static_cast<CoachPlay*>(source.data());c->m_fields->transition=false;source.data()->resetLevel();});
    }
    void resetLevel(){
        auto f=m_fields.self();if(f->transition)return;if(f->resetting){PlayLayer::resetLevel();return;}
        f->resetting=true;bool changedStart=false;
        if(f->ready){
            auto& r=session();
            if(!forceEnabled()){cancelDrill();}
            if(!m_isPracticeMode&&lockedHere()&&f->armed&&f->tracking&&!f->ended&&!r.drill.counted){
                // A manual restart is a failed repetition, not a fabricated death.
                r.drill.finish(r.drill.target->start);
            }
            if(!m_isPracticeMode&&route()){f->resetting=false;return;}
            if(!m_isPracticeMode&&lockedHere()){
                auto const& t=*r.drill.target;auto* p=findStart(t.start);auto& known=db().starts[f->key];auto it=known.find(t.start);
                if(!p||it==known.end()||it->second.exempt){cancelDrill();alert("Coach: start unavailable","Drill cancelled. Register or relink your StartPos copy.");}
                else {m_isTestMode=true;if(m_startPosObject!=p){setStartPosObject(p);changedStart=true;}f->armed=true;r.drill.resetAttempt();}
            }else f->armed=false;
        }
        PlayLayer::resetLevel();if(changedStart)startMusic();
        f->resetting=false;f->ended=false;f->tracking=false;
    }
    void startTracking(){
        auto f=m_fields.self();if(!f->ready||!enabled()||m_isPracticeMode||!classic()||!m_player1)return;
        f->attemptStart=spid(m_startPosObject);f->from=m_startPosObject?percent():0.;f->furthest=f->from;f->tracking=true;
        if(m_startPosObject&&copy()){auto& s=db().starts[f->key][f->attemptStart];if(s.id.empty()){s.id=f->attemptStart;s.percent=f->from;save();}else f->from=s.percent;}
    }
    void finishAttempt(double p,bool died){
        auto f=m_fields.self();if(!f->ready||!f->tracking||f->ended||!enabled()||m_isPracticeMode)return;
        f->ended=true;f->furthest=std::max(f->furthest,p);bool isCopy=copy();if(!isCopy&&f->attemptStart!="zero")return;
        group().stats.record(f->from,died?p:100.,died,isCopy);save();auto& r=session();
        if(lockedHere()&&f->armed){if(died)r.drill.finish(f->attemptStart);return;}
        if(r.drill.target||r.returnMain||r.suppressed||!forceEnabled()||(!isCopy&&!linkedMain())||!died)return;
        auto& count=isCopy?r.copyAttempts:r.mainAttempts;++count;
        if(count>=Mod::get()->getSettingValue<int64_t>("attempts-between-drills")){
            if(queueTraining()){if(!isCopy)route();}else count=0;
        }
    }
    void updateHud(){
        auto f=m_fields.self();if(!f->hud)return;
        f->hud->setVisible(enabled()&&Mod::get()->getSettingValue<bool>("show-hud")&&(copy()||Mod::get()->getSettingValue<bool>("show-main-hud")));
        if(!f->hud->isVisible())return;auto& r=session();std::string msg;
        if(auto const& t=r.drill.target){msg=fmt::format("{} {:.1f} -> {:.0f}% | {}/{} last {} | streak {}/{}",f->armed?"DRILL":"NEXT DRILL",t->from,t->goal,r.drill.successes,t->required,t->window,r.drill.streak,t->streakRequired);f->hud->setColor({255,195,105});}
        else {msg=copy()?"Coach: linked copy":"Coach: tracking main";f->hud->setColor({160,235,200});}
        if(msg!=f->lastHud){f->hud->setString(msg.c_str());f->lastHud=msg;}
    }
    void postUpdate(float dt){
        PlayLayer::postUpdate(dt);auto f=m_fields.self();if(!f->ready||f->transition)return;
        if(!enabled()||!forceEnabled()){if(!forceEnabled()&&(session().drill.target||session().returnMain))cancelDrill();if(!enabled()){f->tracking=false;updateHud();return;}}
        if(m_isPracticeMode){f->tracking=false;f->armed=false;updateHud();return;}
        auto& r=session();
        if(route())return;
        if(lockedHere()&&(!f->armed||spid(m_startPosObject)!=r.drill.target->start)){
            // A StartPos Switcher change cannot count as a valid rep at a different start.
            deferReset();return;
        }
        if(!f->tracking&&!f->ended&&m_player1&&!m_player1->m_isDead)startTracking();
        if(f->tracking&&!f->ended&&m_player1&&!m_player1->m_isDead){
            if(spid(m_startPosObject)!=f->attemptStart){f->tracking=false;startTracking();}
            double p=percent();f->furthest=std::max(f->furthest,p);
            if(lockedHere()&&f->armed&&r.drill.target->goal<100.&&p>=r.drill.target->goal&&!r.drill.counted){
                auto goal=r.drill.target->goal;bool complete=r.drill.observe(f->attemptStart,p);
                if(r.drill.counted){f->ended=true;group().stats.record(f->from,goal,false,true);save();if(complete)completedDrill();else deferReset();return;}
            }
        }
        updateHud();
    }
    void destroyPlayer(PlayerObject* player,GameObject* object){
        auto f=m_fields.self();double p=f->ready?percent():0.;bool wasDead=player&&player->m_isDead;
        PlayLayer::destroyPlayer(player,object);
        if(f->ready&&!f->transition&&object!=m_anticheatSpike&&!wasDead&&player&&player->m_isDead){if(!f->tracking&&!f->ended)startTracking();finishAttempt(p,true);}
    }
    void levelComplete(){
        auto f=m_fields.self();if(f->ready&&f->tracking&&!m_isPracticeMode){
            if(lockedHere()&&f->armed&&f->attemptStart==session().drill.target->start){auto& r=session();bool done=r.drill.observe(f->attemptStart,100.);finishAttempt(100.,false);if(done){if(completedDrill())return;}else if(go(m_level))return;}
            finishAttempt(100.,false);
        }PlayLayer::levelComplete();
    }
    void markMain(){auto f=m_fields.self();if(!f->ready)return;if(copy()||!f->objects.empty()){alert("Adaptive Coach","Select the real original without StartPos objects.");return;}db().selectedMain=f->key;originals()[f->key]=m_level;Mod::get()->setSavedValue("original-id-"+f->key,m_level->m_levelID.value());group().name=f->name;save();alert("Main selected",f->name+"\nOpen your StartPos copy and choose Link copy.");}
    void linkCopy(){auto f=m_fields.self();auto& s=db();if(!f->ready||s.selectedMain.empty()||s.selectedMain==f->key||f->objects.empty()||s.isCopy(s.selectedMain)){alert("Cannot link","Select the original first, then a separate level with StartPos objects.");return;}cancelDrill();f->tracking=false;f->ended=true;s.links[f->key]=s.selectedMain;save();alert("Copy linked","Stats go to "+group().name+". Visit each StartPos once, then open the main level.");}
    void unlinkCopy(){if(!copy()){alert("Adaptive Coach","This is not a linked copy.");return;}cancelDrill();m_fields->tracking=false;m_fields->ended=true;db().links.erase(m_fields->key);save();alert("Copy unlinked","Shared history stays with the original.");}
    void exemption(){auto f=m_fields.self();if(!copy()||!m_startPosObject){alert("Adaptive Coach","Switch to a real StartPos in a linked copy first.");return;}auto id=spid(m_startPosObject);auto& known=db().starts[f->key];auto it=known.find(id);if(it==known.end()){alert("Adaptive Coach","Resume briefly to register this start, then pause.");return;}it->second.exempt=!it->second.exempt;if(it->second.exempt&&lockedHere()&&session().drill.target->start==id)cancelDrill();save();alert("StartPos exemption",fmt::format("{:.1f}%: {}",it->second.percent,it->second.exempt?"Do not force train":"Eligible for forced drills"));}
    void manualTrain(){if(queueTraining()){alert("Drill queued","Resume to begin the mandatory drill.");}else alert("No drill queued","Requires linked levels, known eligible starts, enough death data and access to the original. Open the original once if necessary.");}
    void skip(){auto& r=session();bool active=r.drill.target||r.returnMain;cancelDrill();if(active)r.suppressed=true;else r.suppressed=!r.suppressed;alert("Training lock",r.suppressed?"Released. Automatic drills paused for this profile until toggled again or GD is restarted.":"Automatic drills enabled again.");}
    void status(){
        auto f=m_fields.self();auto const& g=group();auto& r=session();auto hs=coach::hotspots(g.stats);std::string text=fmt::format("Profile: {}\n{} | Main: {} / Copy: {} attempts\n",g.name,copy()?"Linked copy":"Main or unlinked",g.stats.mainAttempts,g.stats.copyAttempts);
        text+="Weakest sections (smoothed death risk):\n";if(hs.empty())text+="Collect more attempts.\n";
        for(size_t i=0;i<std::min<size_t>(3,hs.size());++i){auto const& h=hs[i];text+=fmt::format("{}%: {:.0f}% risk ({}/{} deaths)\n",h.bin,h.risk*100,h.deaths,h.reached);}
        if(copy()){auto ss=available(f->key);text+=fmt::format("Known starts: {}/{}\n",ss.size(),f->objects.size());}
        if(auto const& t=r.drill.target)text+=fmt::format("LOCK: {:.1f} -> {:.0f}%\nPasses {}/{} in last {} | streak {}/{}\n",t->from,t->goal,r.drill.successes,t->required,t->window,r.drill.streak,t->streakRequired);
        else if(auto t=recommendation())text+=fmt::format("Recommended: {:.1f} -> {:.0f}%\n",t->second.from,t->second.goal);
        text+=fmt::format("Main deaths since drill: {} | Auto: {}",r.mainAttempts,r.suppressed?"OFF":"ON");alert("Adaptive Coach",text);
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
