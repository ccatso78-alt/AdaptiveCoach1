#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <deque>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <vector>
namespace coach {
struct Bin { unsigned reached=0, deaths=0; double recentReached=0, recentDeaths=0; };
struct Stats {
    std::array<Bin,100> main{}, copy{};
    unsigned mainAttempts=0, copyAttempts=0;
    void record(double from,double to,bool died,bool practiceCopy) {
        if (!std::isfinite(from)||!std::isfinite(to)||to+0.25<from) return;
        auto& bins=practiceCopy?copy:main;
        ++(practiceCopy?copyAttempts:mainAttempts);
        for(auto& b:bins) { b.recentReached*=0.985; b.recentDeaths*=0.985; }
        int a=std::clamp(int(std::floor(from)),0,99), z=std::clamp(int(std::floor(to)),a,99);
        for(int i=a;i<=z;++i) { ++bins[i].reached; ++bins[i].recentReached; }
        if(died) { ++bins[z].deaths; ++bins[z].recentDeaths; }
    }
};
struct Start { std::string id; double percent=0; bool exempt=false; };
struct Hotspot { int bin=0; double score=0, risk=0; unsigned reached=0, deaths=0; };
inline std::vector<Hotspot> hotspots(Stats const& s) {
    std::vector<Hotspot> out;
    for(int i=0;i<100;++i) {
        auto const& m=s.main[i]; auto const& c=s.copy[i];
        double n=m.recentReached+0.65*c.recentReached, d=m.recentDeaths+0.65*c.recentDeaths;
        if(m.reached+c.reached<5 || m.deaths+c.deaths<2 || n<1.8) continue;
        double recent=(d+0.5)/(n+4.0);
        double lifetime=(m.deaths+0.65*c.deaths+0.5)/(m.reached+0.65*c.reached+4.0);
        double risk=0.8*recent+0.2*lifetime;
        if(risk<0.10 || d<0.75) continue;
        double score=risk*(1-std::exp(-n/7.0))*(1+0.20*std::log1p(m.recentDeaths));
        out.push_back({i,score,risk,m.reached+c.reached,m.deaths+c.deaths});
    }
    std::sort(out.begin(),out.end(),[](auto const& a,auto const& b){return a.score>b.score;});
    return out;
}
struct Target { std::string start; double from=0, goal=0; int hotspot=0; int required=4; int window=6; int streakRequired=2; };
inline std::optional<Target> choose(Stats const& stats,std::vector<Start> const& starts) {
    for(auto const& h:hotspots(stats)) {
        Start const* best=nullptr;
        // Choose the latest known start at or before the failure, with a short run-in.
        // Exemptions are evaluated AFTER mapping so they cannot be bypassed by an earlier start.
        for(auto const& s:starts) if(s.percent<=h.bin+0.05 && h.bin-s.percent<=18 && (!best || s.percent>best->percent)) best=&s;
        if(!best || best->exempt) continue;
        // Add run-out beyond the hotspot. Late-level drills train finishing under pressure.
        double goal=h.bin>=85?100.:std::min(100.,std::max(h.bin+8.,best->percent+12.));
        bool severe=h.risk>=0.55;
        return Target{best->id,best->percent,goal,h.bin,severe?5:4,severe?7:6,severe?3:2};
    }
    return {};
}
struct Drill {
    std::optional<Target> target;
    int successes=0, attempts=0, streak=0;
    bool counted=false;
    std::deque<bool> recent;
    void begin(Target t) { target=std::move(t); successes=attempts=streak=0; counted=false; recent.clear(); }
    void resetAttempt(){ counted=false; }
    bool outcome(bool passed) {
        if(!target||counted)return false;
        counted=true; ++attempts; streak=passed?streak+1:0;
        recent.push_back(passed);
        while(int(recent.size())>target->window)recent.pop_front();
        successes=int(std::count(recent.begin(),recent.end(),true));
        if(int(recent.size())>=target->window && successes>=target->required && streak>=target->streakRequired){target.reset();return true;}
        return false;
    }
    bool observe(std::string const& id,double progress) {
        if(!target || counted || id!=target->start || progress<target->goal) return false;
        return outcome(true);
    }
    bool finish(std::string const& id) {
        if(!target || id!=target->start) return false;
        return outcome(false);
    }
    void cancel(){target.reset();recent.clear();successes=attempts=streak=0;counted=false;}
};
// A lock belongs to a linked pair, not to a scene. Quitting a level cannot reset it.
struct Session {
    Drill drill;
    std::string drillCopy;
    int mainAttempts=0,copyAttempts=0;
    bool suppressed=false,returnMain=false;
    void begin(std::string copy,Target target){drillCopy=std::move(copy);drill.begin(std::move(target));mainAttempts=copyAttempts=0;returnMain=false;}
    void cancel(){drill.cancel();drillCopy.clear();mainAttempts=copyAttempts=0;returnMain=false;}
};
struct Group { std::string name; Stats stats; };
struct Store {
    std::map<std::string,Group> groups;
    std::map<std::string,std::string> links; // copy -> main
    std::map<std::string,std::map<std::string,Start>> starts; // physical copy -> coordinate ID
    std::string selectedMain;
    std::string groupKey(std::string const& key) const {auto i=links.find(key); return i==links.end()?key:i->second;}
    bool isCopy(std::string const& key) const {return links.contains(key);}
    std::string encode() const {
        std::ostringstream o; o<<std::setprecision(12)<<"AC1\n"<<std::quoted(selectedMain)<<'\n';
        o<<links.size()<<'\n'; for(auto const& [a,b]:links)o<<std::quoted(a)<<' '<<std::quoted(b)<<'\n';
        o<<groups.size()<<'\n'; for(auto const& [k,g]:groups){
            o<<std::quoted(k)<<' '<<std::quoted(g.name)<<' '<<g.stats.mainAttempts<<' '<<g.stats.copyAttempts<<'\n';
            for(auto const* bins:{&g.stats.main,&g.stats.copy})for(auto const& b:*bins)o<<b.reached<<' '<<b.deaths<<' '<<b.recentReached<<' '<<b.recentDeaths<<'\n';
        }
        o<<starts.size()<<'\n'; for(auto const& [key,ss]:starts){o<<std::quoted(key)<<' '<<ss.size()<<'\n';for(auto const& [id,s]:ss)o<<std::quoted(id)<<' '<<s.percent<<' '<<s.exempt<<'\n';}
        return o.str();
    }
    static Store decode(std::string const& raw){
        if(raw.empty())return {};
        Store s; std::istringstream i(raw); std::string ver,a,b; size_t n=0,m=0;
        if(!(i>>ver>>std::quoted(s.selectedMain))||ver!="AC1")return {};
        if(!(i>>n)||n>10000)return {};
        while(n--){if(!(i>>std::quoted(a)>>std::quoted(b)))return {};s.links[a]=b;}
        if(!(i>>n)||n>10000)return {};
        while(n--){Group g;if(!(i>>std::quoted(a)>>std::quoted(g.name)>>g.stats.mainAttempts>>g.stats.copyAttempts))return {};
            for(auto* bins:{&g.stats.main,&g.stats.copy})for(auto& x:*bins)if(!(i>>x.reached>>x.deaths>>x.recentReached>>x.recentDeaths)||x.deaths>x.reached||!std::isfinite(x.recentReached)||!std::isfinite(x.recentDeaths))return {};
            s.groups[a]=std::move(g);}
        if(!(i>>n)||n>10000)return {};
        while(n--){if(!(i>>std::quoted(a)>>m)||m>10000)return {};while(m--){Start p;if(!(i>>std::quoted(p.id)>>p.percent>>p.exempt)||!std::isfinite(p.percent)||p.percent<0||p.percent>100)return {};s.starts[a][p.id]=p;}}
        return s;
    }
};
}
