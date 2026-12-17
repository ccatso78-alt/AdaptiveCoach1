#include "../src/Coach.hpp"
#include <cassert>
#include <iostream>
using namespace coach;
int main(){
 Stats s;for(int i=0;i<80;++i)s.record(0,100,false,false);
 for(int i=0;i<25;++i)s.record(0,8.5,true,false);
 for(int i=0;i<20;++i)s.record(45,50.4,true,true);
 for(int i=0;i<12;++i)s.record(0,50.4,true,false);
 auto hs=hotspots(s);assert(!hs.empty()&&hs.front().bin==50);
 std::vector<Start> sp={{"early",5,false},{"middle",45,false},{"late",60,false}};
 auto t=choose(s,sp);assert(t&&t->start=="middle"&&t->goal==58&&t->window==6);
 sp[1].exempt=true;t=choose(s,sp);assert(t&&t->start=="early");sp[0].exempt=true;assert(!choose(s,sp));
 Stats late;for(int i=0;i<20;++i)late.record(80,90,true,false);auto l=choose(late,{{"late",80,false}});assert(l&&l->goal==100&&l->required==5&&l->window==7);
 Stats e;for(int i=0;i<20;++i)e.record(42,50.1,true,false);assert(e.main[5].reached==0&&e.main[50].deaths==20);for(int i=0;i<120;++i)e.record(42,60,false,false);assert(hotspots(e).empty());
 Drill d;d.begin({"middle",45,58,50,4,6,2});assert(!d.observe("wrong",90));assert(!d.observe("middle",57));
 auto rep=[&](bool pass){d.resetAttempt();return pass?d.observe("middle",58):d.finish("middle");};
 assert(!rep(true));assert(!d.observe("middle",90));assert(d.attempts==1);
 // Four total successes alone is insufficient without recent consistency and a streak.
 assert(!rep(false));assert(!rep(true));assert(!rep(true));assert(!rep(true));assert(!rep(false));assert(!rep(true));assert(rep(true));assert(!d.target);
 // A sequence of old successes followed by many misses never releases the lock.
 d.begin({"middle",45,58,50,5,7,3});for(int i=0;i<50;++i)assert(!rep(false));assert(d.target&&d.attempts==50);
 assert(!rep(true));assert(!rep(true));assert(!rep(false));assert(!rep(true));assert(!rep(true));assert(rep(true));
 Session run;run.mainAttempts=10;run.begin("copy",{"middle",45,58,50,4,6,2});assert(run.mainAttempts==0&&run.drillCopy=="copy"&&run.drill.target);run.returnMain=true;run.cancel();assert(!run.drill.target&&!run.returnMain&&run.drillCopy.empty());
 Store a;a.selectedMain="original";a.groups["original"]={"Cataclysm",s};a.links["copy"]="original";a.starts["copy"]["middle"]={"middle",45,true};auto b=Store::decode(a.encode());assert(b.selectedMain=="original"&&b.isCopy("copy")&&b.groupKey("copy")=="original"&&b.groups.at("original").stats.copy[50].deaths==20&&b.starts.at("copy").at("middle").exempt);assert(Store::decode("bad input").groups.empty());
 std::cout<<"PASS: hotspot ranking, exemptions, late-game finish, decay, rolling consistency, streak, cross-scene session state, AC1 compatibility\n";
}
