#include "game/local_bots.hpp"
#include <chrono>
#include <random>
#define private public
#include "game/local_realm.hpp"
#undef private
#include "../../src/game/local_realm.cpp"
#include "local_group_rewards_fixture.hpp"
#include "local_bg_spirit_templates_fixture.hpp"
#include "game/local_proc_rules.hpp"
#include <iostream>
using namespace wowee::game;
// Actual ten-human Host/director/gameplay authority, authored spells and ratios.
// No original-client, collision pack, full class or PS4 hardware acceptance.
int main(){
    std::cout.setf(std::ios::unitbuf);LocalRealm realm;auto& h=*realm.impl_;
    auto content=rewardContent();content->spells.clear();
    LocalSpellDefinition dot;dot.id=40000;dot.clientSpell=true;dot.sourceDamageClass=1;dot.schoolMask=2;
    dot.sourceAlwaysHit=true;dot.sourceCantCrit=false;dot.periodicDamage=dot.periodicDamageMax=20;
    dot.periodicEffectSlot=0;dot.periodicIntervalMs=1000;dot.durationMs=4000;dot.range=30;dot.mana=3;dot.resourceType=255;
    dot.spellFamily=3;dot.spellFamilyFlags[0]=1;dot.maxAuraStacks=2;content->spells.push_back(dot);
    auto fire=dot;fire.id=40001;fire.schoolMask=4;content->spells.push_back(fire);
    auto mixed=dot;mixed.id=40002;mixed.damage=10;content->spells.push_back(mixed);
    auto extra=dot;extra.id=40003;extra.sourceExtraInitialPeriod=true;content->spells.push_back(extra);
    auto forbidden=dot;forbidden.id=40004;forbidden.sourceNotOnPlayer=true;content->spells.push_back(forbidden);
    auto perLevel=dot;perLevel.id=40005;perLevel.periodicDamage=perLevel.periodicDamageMax=0;
    perLevel.periodicDamagePerLevel=1;perLevel.spellLevel=perLevel.baseLevel=1;content->spells.push_back(perLevel);
    auto fear=dot;fear.id=40006;fear.periodicDamage=fear.periodicDamageMax=fear.periodicIntervalMs=0;
    fear.controlProfile=5;fear.mechanic=5;fear.durationMs=6000;fear.controlBreakable=true;fear.controlBreakCharge=true;content->spells.push_back(fear);
    for(unsigned id=40100;id<=40108;++id){auto d=dot;d.id=id;content->spells.push_back(d);}
    LocalSpellDefinition immune;immune.id=40200;immune.buffSchoolImmunity=2;immune.durationMs=30000;content->spells.push_back(immune);
    LocalSpellDefinition absorb;absorb.id=40201;absorb.buffAbsorb=100;absorb.absorbSchoolMask=2;absorb.durationMs=30000;content->spells.push_back(absorb);
    LocalSpellDefinition grant;grant.id=40202;grant.periodicCritFamily=3;grant.periodicCritMask[0]=1;grant.durationMs=30000;content->spells.push_back(grant);
    LocalSpellDefinition crit;crit.id=40203;crit.npcPlayerSpellCritPct=100;content->spells.push_back(crit);
    LocalSpellDefinition heal;heal.id=40204;heal.clientSpell=true;heal.sourceDamageClass=1;heal.schoolMask=2;
    heal.heal=heal.healMax=10000;heal.sourceCantCrit=true;heal.resourceType=255;heal.range=30;content->spells.push_back(heal);
    auto lethal=dot;lethal.id=40205;lethal.periodicDamage=lethal.periodicDamageMax=lethal.periodicIntervalMs=0;
    lethal.damage=lethal.damageMax=50;content->spells.push_back(lethal);
    LocalSpellDefinition resurrection;resurrection.id=40206;resurrection.clientSpell=true;resurrection.resourceType=255;
    resurrection.resurrectHealth=resurrection.resurrectMana=10000;resurrection.range=30;content->spells.push_back(resurrection);
    LocalSpellDefinition ward;ward.id=543;ward.wardProfile=1;ward.buffAbsorb=100;ward.absorbSchoolMask=4;ward.durationMs=30000;content->spells.push_back(ward);
    LocalNpcDefinition service;service.id=88;service.npcFlags=kLocalNpcFlagBattlemaster;content->npcs.push_back(service);
    std::sort(content->spells.begin(),content->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    for(const auto& d:content->spells)assert(content->spell(d.id)==&d); // Match actual installed catalog's binary-lookup contract.
    addAuthoredBgSpiritTemplates(*content);
    addAuthoredWsgObjectives(*content);
    h.gameplay.useContent(content);h.gameplay.seedGameObjectRandom(1234);
    assert(h.gameplay.setGraveyards(buildPinnedLocalGraveyards(),h.error));
    assert(h.gameplay.content().npc(88)&&h.gameplay.content().npc(88)->npcFlags==kLocalNpcFlagBattlemaster);
    std::vector<LocalHumanRatingRatio> ratios;
    for(unsigned c=1;c<=11;++c)if(c!=10)for(unsigned l=1;l<=80;++l)ratios.push_back({uint8_t(c),uint8_t(l),{.25f,.5f,.75f}});
    assert(realm.setHumanRatingRatios(ratios));
    LocalBgProfile profile;profile.id=2;profile.map=489;profile.minTeam=5;profile.maxTeam=10;profile.preparationMs=1000;
    profile.brackets={{80,80}};profile.start={{{489,0,0,0,0},{489,1,0,0,0}}};
    assert(realm.setClientMaps({{0,0,0,0,"Authored world"},{489,3,20,0,"Authored battleground"}}));
    assert(realm.setAreaTriggers(authoredWsgCaptureVolumes()));
    assert(realm.setBattlegroundContent({profile},{{88,2}}));h.state=LocalRealmState::Hosting;h.realmId=123;h.playerLimit=100;
    h.self=rewardPlayer(1);h.self.level=80;h.self.classId=8;h.self.race=1;h.self.health=h.self.maxHealth=1000;
    h.self.mana=h.self.maxMana=10000;h.self.knownSpells.clear();for(const auto& d:content->spells)h.self.knownSpells.push_back(d.id);
    h.saved.push_back({{1,21},h.self});
    for(uint64_t id=2;id<=10;++id){auto p=h.self;p.guid=id;p.race=id<=5?1:2;
        LocalRealm::Impl::Peer peer;peer.guid=id;peer.identity={id,id+20};peer.session=id+1000;peer.loading=false;
        h.peers.push_back(peer);h.saved.push_back({peer.identity,p});}
    auto npc=rewardNpc(8800);npc.entry=88;npc.hostile=false;npc.battlemaster=true;npc.lootOwner=0;h.gameplay.setRemoteNpcs({npc});
    std::string result;assert(realm.joinBattleground(8800,2));LocalRealmCommand join{LocalAction::BattlegroundJoin};join.id=2;join.serviceNpcGuid=8800;
    for(auto& row:h.saved)if(row.player.guid!=1)assert(h.runCommand(row.player,join,result));
    const auto match=h.battlegroundDirector.matches().front().id;assert(realm.answerBattleground(match,true));
    LocalRealmCommand accept{LocalAction::BattlegroundAnswer,match,1};for(auto& row:h.saved)if(row.player.guid!=1)assert(h.runCommand(row.player,accept,result));
    auto live=h.activePlayers();auto& victim=h.findSaved(6)->player;auto& second=h.findSaved(2)->player;
    const auto refuse=[&](uint64_t target,uint32_t spell){const auto mana=h.self.mana,revision=h.self.castRevision;
        assert(!h.gameplay.execute(h.self,{LocalAction::CastSpell,target,spell},live,result));assert(h.self.mana==mana&&h.self.castRevision==revision);};
    refuse(6,40000);
    realm.setWorldLoading(false);assert(realm.confirmWorldEntry(489,h.self.instanceId,h.self.positionRevision));
    for(auto& peer:h.peers){auto& p=h.findSaved(peer.guid)->player;peer.loading=false;assert(h.acknowledgeBattlegroundEntry(p.guid,p.mapId,p.instanceId,p.positionRevision));}
    h.now=double(h.battlegroundDirector.match(1)->startAt)/1000;h.syncBattlegrounds();live=h.activePlayers();
    assert(h.battlegroundDirector.match(1)->phase==LocalBgPhase::Active);
    const auto apply=[&](LocalRealmPlayer& source,uint64_t target,uint32_t spell){
        if(!h.gameplay.execute(source,{LocalAction::CastSpell,target,spell},live,result)){
            std::cerr<<"REFUSAL "<<result<<" source="<<source.guid<<" target="<<target<<" spell="<<spell
                     <<" map="<<source.mapId<<" instance="<<source.instanceId<<" dead="<<source.dead
                     <<" known="<<(std::find(source.knownSpells.begin(),source.knownSpells.end(),spell)!=source.knownSpells.end())<<'\n';
            for(const auto id:source.knownSpells)std::cerr<<"KNOWN "<<id<<'\n';assert(false);}};
    const auto tick=[&](unsigned steps){for(unsigned i=0;i<steps;++i){for(auto* p:live)p->regenerationTickMs=0;h.gameplay.tick(.25f,live);}};
    const auto restoreVictim=[&](){apply(victim,victim.guid,40204);assert(!victim.dead&&victim.health==victim.maxHealth);};
    const auto rows=[&](uint32_t spell,uint64_t caster=1){return std::count_if(victim.harmfulAuras.begin(),victim.harmfulAuras.end(),[&](const auto& a){return a.spellId==spell&&a.casterGuid==caster;});};
    const auto damageEvents=[&](uint32_t spell){auto events=h.gameplay.combatEvents();events.erase(std::remove_if(events.begin(),events.end(),[&](const auto& e){return e.kind!=LocalCombatEventKind::PeriodicDamage||e.spell!=spell;}),events.end());return events;};
    tick(1);for(auto* p:live)p->health=p->maxHealth;
    refuse(2,40000);refuse(99,40000);refuse(1,40000);refuse(6,40003);refuse(6,40004); // P4 40002 (a direct hit beside the DoT: Fireball's shape) lands as a magic rider profile
    const auto hp=victim.health,mana=h.self.mana;apply(h.self,6,40000);
    assert(victim.health==hp&&h.self.mana==mana-3&&rows(40000)==1&&victim.harmfulAuras.front().durationMs==4000);
    tick(3);assert(damageEvents(40000).empty());apply(h.self,6,40000);
    assert(rows(40000)==1&&victim.harmfulAuras.front().stacks==2);tick(1);
    auto events=damageEvents(40000);assert(events.size()==1&&events.back().effective==40&&events.back().source==1&&events.back().target==6);
    assert(victim.health==hp-40);tick(12);assert(damageEvents(40000).size()==4);tick(3);assert(!rows(40000));
    std::cout<<"PASS actual host Human DoT: admitted target/cost, no initial tick, source stacks, refresh-preserved timer, final tick and expiry\n";
    // Different real casters keep independent applications of the same spell.
    apply(h.self,6,40000);apply(second,6,40000);assert(rows(40000)==1&&rows(40000,2)==1);tick(16);assert(!rows(40000)&&!rows(40000,2));
    restoreVictim();
    // Full absorption and school immunity do not consume a breakable fear charge.
    apply(h.self,6,40006);apply(h.self,6,40000);
    LocalStatAura shield{40201,30000,victim.mapId,victim.instanceId,victim.guid};shield.absorbRemaining=100;victim.statAuras={shield};
    tick(4);events=damageEvents(40000);assert(!events.back().effective&&events.back().absorbed==20&&localProcEventHitMask(events.back())==LocalProcHitAbsorb);
    assert(localPlayerControl(victim)==4);victim.statAuras={{40200,30000,victim.mapId,victim.instanceId,victim.guid}};
    tick(4);events=damageEvents(40000);assert(events.back().outcome==LocalMeleeOutcome::Immune&&localProcEventHitMask(events.back())==LocalProcHitImmune);
    assert(localPlayerControl(victim)==4);victim.statAuras.clear();tick(4);assert(localPlayerControl(victim)==0);tick(4);
    restoreVictim();apply(h.self,6,40005);tick(4);events=damageEvents(40005);assert(events.back().effective==79);tick(12);
    // A committed DoT survives caster death. No NPC money/XP/loot path is called.
    const auto money=h.self.money,xp=h.self.xp;apply(h.self,6,40000);h.self.health=1;apply(victim,1,40205);
    assert(h.self.dead&&h.self.corpseValid&&h.self.mapId==489);
    tick(4);assert(rows(40000)==1&&damageEvents(40000).back().effective==20&&h.self.dead);
    apply(second,1,40206);assert(h.self.resurrectGuid==2);
    assert(h.gameplay.execute(h.self,{LocalAction::ResurrectResponse,2,1},live,result));
    assert(!h.self.dead&&!h.self.ghost&&!h.self.corpseValid&&h.self.mapId==489);
    tick(12);assert(h.self.money==money&&h.self.xp==xp);
    // Reflection applies to the original human caster once; no second reflect/hit roll on ticks.
    LocalStatAura reflect{543,30000,victim.mapId,victim.instanceId,victim.guid};reflect.reflectChanceBasisPointsSnapshot=10000;reflect.absorbRemaining=100;
    victim.statAuras={reflect};apply(h.self,6,40001);assert(!rows(40001)&&h.self.harmfulAuras.size()==1);
    tick(4);events=damageEvents(40001);assert(events.back().source==1&&events.back().target==1&&events.back().effective>0);
    victim.statAuras.clear();tick(12);assert(h.self.harmfulAuras.empty());
    std::cout<<"PASS actual host Human DoT: independent casters, absorb/immune proc bits and CC preservation, real per-level amount, caster-death lease and reflection\n";
    restoreVictim();
    // Crit grant and numeric crit view are authored fixtures; no original grant provenance claimed.
    h.self.statAuras={{40202,30000,h.self.mapId,h.self.instanceId,h.self.guid}};
    h.self.harmfulAuras={{40203,30000,30000,6}};apply(h.self,6,40000);h.self.statAuras.clear();
    tick(4);events=damageEvents(40000);assert(events.back().outcome==LocalMeleeOutcome::Critical&&events.back().effective==30);
    tick(12);apply(h.self,6,40000);tick(4);events=damageEvents(40000);assert(events.back().outcome==LocalMeleeOutcome::Hit&&events.back().effective==20);tick(12);
    // Eight target applications: a refresh is allowed, a ninth refuses before cost.
    restoreVictim();for(unsigned id=40100;id<40108;++id)apply(h.self,6,id);assert(victim.harmfulAuras.size()==8);
    refuse(6,40108);apply(h.self,6,40100);assert(victim.harmfulAuras.size()==8);tick(16);assert(victim.harmfulAuras.empty());
    apply(h.self,6,40000);victim.phaseMask=2;tick(1);assert(victim.harmfulAuras.empty());victim.phaseMask=1;
    apply(h.self,6,40000);victim.health=1;tick(4);assert(victim.dead&&victim.health==0&&victim.corpseValid&&victim.harmfulAuras.empty());
    assert(h.self.money==money&&h.self.xp==xp);
    std::cout<<"PASS actual host Human DoT: application crit snapshot, no grant/no crit, target cap/refusal, phase lease removal and actual corpse without NPC rewards; not full classes/original data/hardware acceptance\n";
}
