#include "game/local_spell_import.hpp"
#include "game/local_aura_presentation.hpp"
#include "game/local_arena_entry_aura.hpp"
#include <cassert>
#include <cstring>
#include <memory>
#include <iostream>
using namespace wowee::game;
static uint32_t bits(float f){uint32_t n;std::memcpy(&n,&f,4);return n;}
static std::unique_ptr<wowee::pipeline::DBCFile> dbc(std::vector<std::vector<uint32_t>> rows){
 std::vector<uint8_t> data{'W','D','B','C'};auto put=[&](uint32_t v){for(int i=0;i<4;++i)data.push_back(uint8_t(v>>(i*8)));};
 put(rows.size());put(rows[0].size());put(rows[0].size()*4);put(1);for(auto& row:rows)for(auto v:row)put(v);data.push_back(0);
 auto d=std::make_unique<wowee::pipeline::DBCFile>();assert(d->load(data));return d;
}
int main(){
 std::vector<uint32_t> row(234),range(40);row[0]=99001;row[28]=row[40]=row[46]=1;row[68]=UINT32_MAX;row[71]=6;row[86]=21;row[80]=6;row[95]=8;row[98]=250;range[0]=1;range[3]=range[4]=bits(30);
 auto ranges=dbc({range}),casts=dbc({{1,0,0,0}}),durations=dbc({{1,1000,0,0}});detail::ClientSpellTables tables;tables.ranges=ranges.get();tables.casts=casts.get();tables.durations=durations.get();
 detail::ClientSpellTables::buildIndex(ranges.get(),tables.rangeIndex);detail::ClientSpellTables::buildIndex(casts.get(),tables.castIndex);detail::ClientSpellTables::buildIndex(durations.get(),tables.durationIndex);
 for(unsigned count:{0u,1u,3u,255u,256u,UINT32_MAX}){
  row[49]=count;auto spells=dbc({row});tables.spells=spells.get();LocalSpellDefinition d;
  const bool ok=detail::decodeClientSpell(tables,0,d);assert(ok==(count<=255));if(ok)assert(d.maxAuraStacks==std::max(1u,count));
 }
 row[49]=3;
 for(unsigned allow:{0u,0x00100000u,0x00200000u,0x00400000u})for(unsigned remove:{0u,2u,4u,8u}) {
  auto source=row;source[8]=allow;source[9]=remove;
  auto spells=dbc({source});tables.spells=spells.get();LocalSpellDefinition d;
  assert(detail::decodeClientSpell(tables,0,d));
  assert(d.sourceAllowEnteringArena==bool(allow&0x00200000u));
  assert(d.sourceRemoveEnteringArena==bool(remove&4u));
 }
 {auto source=row;source[8]=4;source[9]=0x00200000u;auto spells=dbc({source});
  tables.spells=spells.get();LocalSpellDefinition d;assert(detail::decodeClientSpell(tables,0,d));
  assert(!d.sourceAllowEnteringArena&&!d.sourceRemoveEnteringArena);}
 {LocalSpellDefinition d;
  assert(localAuraRemovedOnArenaEntry(d,true)&&localAuraRemovedOnArenaEntry(d,false));
  d.deathPersistent=true;assert(localAuraRemovedOnArenaEntry(d,true)&&!localAuraRemovedOnArenaEntry(d,false));
  d.passive=true;assert(!localAuraRemovedOnArenaEntry(d,true));
  d.sourceAllowEnteringArena=true;assert(!localAuraRemovedOnArenaEntry(d,true));
  d.sourceRemoveEnteringArena=true;
  assert(localAuraRemovedOnArenaEntry(d,true)&&localAuraRemovedOnArenaEntry(d,false));}
 std::cout<<"PASS actual arena-entry attribute decoder: Attr4 bit21, Attr5 bit2, neighboring/wrong-column guards; removal predicate respects passive/allow/death persistence and forced-remove precedence; not live aura cleanup\n";
 {auto prepRow=row;prepRow[0]=32727;prepRow[49]=0;prepRow[86]=1;prepRow[95]=215;prepRow[98]=0;prepRow[80]=0;
  auto spells=dbc({prepRow}),permanent=dbc({{1,UINT32_MAX,0,UINT32_MAX}});tables.spells=spells.get();tables.durations=permanent.get();
  detail::ClientSpellTables::buildIndex(spells.get(),tables.spellIndex);LocalSpellDefinition d;
  assert(!detail::decodeClientPvpPreparation(tables,32727,d)&&!d.unsupportedReason.empty());
  tables.ready=true;
  assert(detail::decodeClientPvpPreparation(tables,32727,d)&&d.triggeredOnly&&!d.allowableClasses&&d.indefiniteDuration);
  assert(!detail::decodeClientPvpPreparation(tables,44521,d)&&!d.unsupportedReason.empty()&&d.triggeredOnly&&!d.allowableClasses);
  assert(!detail::decodeClientPvpPreparation(tables,99001,d)&&!d.unsupportedReason.empty());
  {auto costRow=prepRow;costRow[72]=6;costRow[87]=1;costRow[96]=72;costRow[111]=4;costRow[81]=uint32_t(-101);costRow[75]=1;
   costRow[73]=6;costRow[88]=1;costRow[97]=73;costRow[112]=4;costRow[82]=9;costRow[76]=1;
   auto costs=dbc({costRow});tables.spells=costs.get();
   assert(detail::decodeClientPvpPreparation(tables,32727,d));
   assert(d.preparationPowerCostPct[2]==-100&&d.preparationPowerCostFlat[2]==10&&!d.preparationPowerCostPct[0]);
   costRow[111]=128;auto invalid=dbc({costRow});tables.spells=invalid.get();
   assert(!detail::decodeClientPvpPreparation(tables,32727,d));}
  prepRow[72]=2;prepRow[87]=6;prepRow[225]=4;auto mixed=dbc({prepRow});tables.spells=mixed.get();
  assert(!detail::decodeClientPvpPreparation(tables,32727,d)&&!d.unsupportedReason.empty()&&d.triggeredOnly&&!d.allowableClasses);
  tables.durations=durations.get();tables.spellIndex.clear();tables.ready=false;
  std::cout<<"PASS canonical PvP preparation decoder: classless server-only complete UntilRemoved profile, absent/noncanonical/mixed direct profile refused; authored DBC rows only\n";
 }
 {auto prepRow=row;prepRow[0]=99002;prepRow[49]=0;prepRow[86]=1;prepRow[95]=215;prepRow[98]=0;prepRow[80]=0;
  auto spells=dbc({prepRow});tables.spells=spells.get();LocalSpellDefinition d;d.clientSpell=true;
  assert(detail::decodeClientSpell(tables,0,d));assert(localSourcePreparationAura(d)&&localHasTimedAura(d)&&d.buffSelfOnly);
  {auto permanent=dbc({{1,UINT32_MAX,0,UINT32_MAX}});tables.durations=permanent.get();
   LocalSpellDefinition indefinite;indefinite.clientSpell=true;
   assert(detail::decodeClientSpell(tables,0,indefinite));
   assert(localSourcePreparationAura(indefinite)&&indefinite.indefiniteDuration&&!indefinite.durationMs);
   tables.durations=durations.get();}
  prepRow[116]=1;auto triggered=dbc({prepRow});tables.spells=triggered.get();assert(!detail::decodeClientSpell(tables,0,d));
  std::cout<<"PASS actual decoder admits self preparation aura215 with finite and UntilRemoved duration, refuses unsupported trigger; authored DBC rows only\n";
 }
 for(unsigned attr:{0u,2u,4u,6u}){
  row[9]=attr;auto spells=dbc({row});tables.spells=spells.get();LocalSpellDefinition d;
  assert(detail::decodeClientSpell(tables,0,d));assert(d.sourceNoReagentCostWithAura==bool(attr&2u));
 }
 row[9]=0;row[8]=2;{auto spells=dbc({row});tables.spells=spells.get();LocalSpellDefinition d;
  assert(detail::decodeClientSpell(tables,0,d));assert(!d.sourceNoReagentCostWithAura);}
 row[8]=0;
 std::cout<<"PASS preparation reagent Attr5 bit1 import, neighboring-bit and wrong-attribute-column refusal; authored DBC rows only\n";
 for(unsigned column:{34u,36u,116u}){row[column]=1;auto spells=dbc({row});tables.spells=spells.get();LocalSpellDefinition d;assert(!detail::decodeClientSpell(tables,0,d));row[column]=0;}
 row[72]=3;auto spells=dbc({row});tables.spells=spells.get();LocalSpellDefinition d;assert(!detail::decodeClientSpell(tables,0,d));
 LocalRealmPlayer p;p.healingAuras={{1,100,100,2,0}};assert(!validLocalHealingAuraViews(p));p.healingAuras[0].stacks=255;assert(validLocalHealingAuraViews(p));
 std::cout<<"PASS periodic stack import: default, 1/3/255 boundaries, overflow rejection, proc/charge/trigger/mixed-effect guards and zero view rejection\n";
}
