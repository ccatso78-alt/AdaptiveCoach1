#include "../src/Coach.hpp"
#include <cassert>
#include <iostream>
using namespace coach;
int main(){
  Stats s;
  for(int i=0;i<80;++i)s.record(0,100,false,false);
  for(int i=0;i<25;++i)s.record(0,8.5,true,false);
  for(int i=0;i<20;++i)s.record(45,50.4,true,true);
  for(int i=0;i<12;++i)s.record(0,50.4,true,false);
  auto hs=hotspots(s);assert(!hs.empty()&&hs.front().bin==50);
  std::vector<Start> sp={{"early",5,false},{"middle",45,false},{"late",60,false}};
  auto t=choose(s,sp);assert(t&&t->start=="middle"&&t->goal==55);
  sp[1].exempt=true;t=choose(s,sp);assert(t&&t->start=="early");
  sp[0].exempt=true;assert(!choose(s,sp));
  Stats e;for(int i=0;i<20;++i)e.record(42,50.1,true,false);assert(e.main[5].reached==0&&e.main[50].deaths==20);
  for(int i=0;i<120;++i){e.record(42,60,false,false);}
  assert(hotspots(e).empty());
  Drill d;d.begin({"middle",45,55,50,3});assert(!d.observe("wrong",90));assert(!d.observe("middle",54));assert(!d.observe("middle",55));assert(!d.observe("middle",56));assert(d.successes==1);
  d.resetAttempt();assert(!d.observe("middle",55));d.resetAttempt();assert(d.observe("middle",55)&&!d.target);
  d.begin({"middle",45,55,50,4});for(int i=0;i<39;++i)assert(!d.finish("middle"));assert(d.finish("middle")&&!d.target);
  Store a;a.selectedMain="original";a.groups["original"]={"Cataclysm",s};a.links["copy"]="original";a.starts["copy"]["middle"]={"middle",45,true};
  auto b=Store::decode(a.encode());assert(b.selectedMain=="original"&&b.isCopy("copy")&&b.groupKey("copy")=="original"&&b.groups.at("original").stats.copy[50].deaths==20&&b.starts.at("copy").at("middle").exempt);
  assert(Store::decode("bad input").groups.empty());
  std::cout<<"PASS: conditional exposure, hotspot ranking, exemptions, decay, drill completion, cap, and persistence\n";
}
