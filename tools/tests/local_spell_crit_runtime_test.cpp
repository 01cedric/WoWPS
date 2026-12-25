#include "local_group_rewards_fixture.hpp"
#include "game/local_spell_import.hpp"
#include "game/local_spell_critical.hpp"
#include "game/local_item_spell_shapes.hpp"
#include "game/local_melee.hpp"
#include "game/local_services.hpp"
#include "game/local_proc_talents.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace wowee;
namespace {
struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;LocalRealmPlayer p=rewardPlayer(1),q=rewardPlayer(2),r=rewardPlayer(3);
    LocalRealmNpc n=rewardNpc();std::string message;uint64_t sequence=0;
    Fixture() {
        c->npcs[0].health=1000000;c->npcs[0].armor=0;
        p.race=q.race=r.race=1;p.classId=q.classId=r.classId=8;p.level=q.level=r.level=80;
        p.health=p.maxHealth=q.health=q.maxHealth=r.health=r.maxHealth=1000000;
        p.mana=p.maxMana=q.mana=q.maxMana=r.mana=r.maxMana=1000000;
        // Ten levels below the casters. Since the implementation a hostile magic spell rolls
        // MagicSpellHitResult in the player-to-creature direction, so a
        // same-level target would miss about four casts in a hundred and this
        // fixture - which is about critical outcomes and exact amounts, not
        // about hit - would report a zero-amount Miss instead. At this level
        // difference the hit chance clamps to its ceiling and every cast lands,
        // which is the premise every assertion below was written against. The
        // hit roll itself is covered by local_proc_outcomes_test.cpp.
        n.health=n.maxHealth=1000000;n.attackTimer=1000;n.level=70;n.x=1;
        LocalSpellDefinition s;s.id=900010;s.name="Direct magic fixture";s.clientSpell=true;s.allowableClasses=128;
        s.sourceDamageClass=1;s.schoolMask=4;s.damage=s.damageMax=101;s.range=100;s.resourceType=0;
        c->spells.push_back(s);s.id=900011;s.damage=s.damageMax=0;s.heal=s.healMax=101;c->spells.push_back(s);
        refresh();
    }
    void refresh(){std::sort(c->spells.begin(),c->spells.end(),[](auto& a,auto& b){return a.id<b.id;});game.useContent(c);
        std::array<uint32_t,12> races{};races[1]=1;LocalFactionTemplate f;f.id=f.faction=1;
        assert(game.setFactionTemplates({f},races,message));}
    LocalSpellDefinition& spell(uint32_t id){return *std::find_if(c->spells.begin(),c->spells.end(),[&](auto& d){return d.id==id;});}
    std::vector<LocalCombatEvent> cast(uint32_t id,uint64_t target,bool replaceNpcs=true) {
        if(replaceNpcs)game.setRemoteNpcs({n});
        if(std::find(p.knownSpells.begin(),p.knownSpells.end(),id)==p.knownSpells.end())p.knownSpells.push_back(id);p.globalCooldownMs=0;p.cooldowns.clear();p.categoryCooldowns.clear();p.mana=1000000;
        if(!game.execute(p,{LocalAction::CastSpell,target,id},{&p,&q,&r},message)){std::cerr<<id<<": "<<message<<"\n";assert(false);}
        std::vector<LocalCombatEvent> events;for(const auto& e:game.combatEvents())if(e.sequence>sequence)events.push_back(e);
        if(!events.empty())sequence=events.back().sequence;return events;
    }
};
}
int main(int argc,char** argv) {
    assert(argc==2);unsigned directCritical=0,healCritical=0,retalCritical=0,chains=0;
    assert(localMagicCriticalAmount(101)==151&&localMagicCriticalAmount(1000000)==1000000);
    Fixture f;
    // Execute authority damage and healing; zero-overheal remains a real crit
    // outcome while the replicated view reports the effective health delta.
    for(unsigned i=0;i<1024;++i) {
        for(const auto& e:f.cast(900010,f.n.guid))if(e.kind==LocalCombatEventKind::SpellDamage) {
            const bool crit=e.outcome==LocalMeleeOutcome::Critical;directCritical+=crit;
            assert(e.attempted==(crit?151u:101u));assert(f.p.meleeViews.back().amount==e.effective&&!f.p.meleeViews.back().healing);
        }
        f.p.health=f.p.maxHealth-1;
        for(const auto& e:f.cast(900011,f.p.guid))if(e.kind==LocalCombatEventKind::DirectHeal) {
            const bool crit=e.outcome==LocalMeleeOutcome::Critical;healCritical+=crit;
            assert(e.attempted==(crit?151u:101u)&&e.effective==1);
            assert(f.p.meleeViews.back().healing&&f.p.meleeViews.back().source==f.p.meleeViews.back().target&&f.p.meleeViews.back().outcome==e.outcome);
        }
    }
    assert(directCritical&&directCritical<1024&&healCritical&&healCritical<1024);
    // Attributes and damage class are authoritative eligibility gates for the
    // MAGIC critical: CANT_CRIT, DmgClass 0 and a physical school never take
    // the 1.5x roll. Since the implementation (P05-1) a DmgClass 2 definition is not "never
    // a critical" but a melee-class spell: it takes the melee roll, whose
    // critical is the melee 2x (Unit::SpellCriticalDamageBonus) and never the
    // magic 1.5x, and it can miss, be dodged and parried (this fixture used to
    // encode the no-roll behaviour, where such a row could not crit at all).
    unsigned meleeClassCriticals=0,meleeClassAvoided=0;
    for(unsigned gate=0;gate<4;++gate) {
        auto& s=f.spell(900010);s.sourceCantCrit=gate==0;s.sourceDamageClass=gate==1?0:gate==2?2:1;s.schoolMask=gate==3?1:4;
        for(unsigned i=0;i<128;++i)for(const auto& e:f.cast(s.id,f.n.guid))if(e.kind==LocalCombatEventKind::SpellDamage) {
            if(gate!=2){assert(e.outcome!=LocalMeleeOutcome::Critical);continue;}
            assert(e.attempted!=151u);
            if(e.outcome==LocalMeleeOutcome::Critical){assert(e.attempted==202u);++meleeClassCriticals;}
            else if(localMeleeAvoided(e.outcome)){assert(!e.attempted);++meleeClassAvoided;}
            else assert(e.attempted==101u);
        }
    }
    auto& chain=f.spell(900010);chain.sourceCantCrit=false;chain.sourceDamageClass=1;chain.schoolMask=4;chain.chainTargets=3;chain.chainRadius=10;chain.chainMultiplierPermille=500;
    for(unsigned i=0;i<512;++i) {
        auto a=f.n,b=f.n,c=f.n;b.guid=11;b.x=2;c.guid=12;c.x=3;f.game.setRemoteNpcs({a,b,c});unsigned hop=0;
        for(const auto& e:f.cast(chain.id,a.guid,false))if(e.kind==LocalCombatEventKind::SpellDamage) {
            const uint32_t base[]={101,50,25};assert(e.attempted==(e.outcome==LocalMeleeOutcome::Critical?localMagicCriticalAmount(base[hop]):base[hop]));++hop;
        }
        assert(hop==3);++chains;
    }
    auto& heal=f.spell(900011);heal.chainTargets=3;heal.chainRadius=10;heal.chainMultiplierPermille=500;
    for(unsigned i=0;i<256;++i) {
        f.p.health=f.q.health=f.r.health=1;unsigned hop=0;
        for(const auto& e:f.cast(heal.id,f.p.guid))if(e.kind==LocalCombatEventKind::DirectHeal) {
            const uint32_t base[]={101,50,25};assert(e.attempted==(e.outcome==LocalMeleeOutcome::Critical?localMagicCriticalAmount(base[hop]):base[hop]));++hop;
        }
        assert(hop==3);++chains;
    }
    // Source-backed spell records, with only cast time removed in the fixture
    // so this test focuses on hit/proc behavior; source audit checks cast time.
    std::map<std::string,pipeline::DBCFile> tables;
    for(const auto* name:{"Spell","SpellRange","SpellCastTimes","SpellDuration"}) {
        std::ifstream in(std::filesystem::path(argv[1])/(std::string(name)+".dbc"),std::ios::binary);
        std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(in),{}};assert(tables[name].load(bytes));
    }
    detail::ClientSpellTables t;t.spells=&tables["Spell"];t.ranges=&tables["SpellRange"];t.casts=&tables["SpellCastTimes"];t.durations=&tables["SpellDuration"];
    detail::ClientSpellTables::buildIndex(t.spells,t.spellIndex);detail::ClientSpellTables::buildIndex(t.ranges,t.rangeIndex);
    detail::ClientSpellTables::buildIndex(t.casts,t.castIndex);detail::ClientSpellTables::buildIndex(t.durations,t.durationIndex);
    auto decode=[&](uint32_t id,uint32_t classes) {LocalSpellDefinition d;d.id=id;d.clientSpell=true;d.allowableClasses=classes;
        const auto row=detail::ClientSpellTables::lookup(t.spellIndex,id);assert(row>=0);
        if(!detail::decodeClientSpell(t,uint32_t(row),d)){std::cerr<<id<<": "<<d.unsupportedReason<<"\n";assert(false);}d.castTimeMs=0;return d;};
    Fixture g;
    for(auto id:{30482u,43045u,43046u}) {
        auto parent=decode(id,128);assert(validLocalProc(parent));g.c->spells.push_back(parent);
        LocalSpellDefinition child;child.id=parent.proc.spellId;child.name="Internal source leaf";child.clientSpell=true;child.triggeredOnly=true;
        child.allowableClasses=128;child.sourceDamageClass=1;child.schoolMask=4;child.spellFamily=3;child.spellFamilyFlags[1]=8;
        child.damage=child.damageMax=parent.proc.amount;child.range=parent.proc.range;g.c->spells.push_back(child);
    }
    // Other retail Mage armor families remain decoder-blocked; exercise the
    // generic exclusive-group invariant with an explicit local fixture. Since
    // the implementation the group is SPELL_SPECIFIC_MAGE_ARMOR from LoadSpellSpecific
    // (SpellInfo.cpp:2135: family 3, flags[0] & 0x12040000), so the fixture
    // carries Mage Armor's own family bit (28) as the importer would derive
    // mageArmorGroup from it, instead of the bare hand-rule field alone.
    LocalSpellDefinition armor;armor.id=900012;armor.name="Mage armor group fixture";armor.clientSpell=true;
    armor.allowableClasses=128;armor.buffArmor=10;armor.buffSelfOnly=true;armor.durationMs=1800000;armor.mageArmorGroup=1;
    armor.spellFamily=3;armor.spellFamilyFlags[0]=0x10000000u;
    g.c->spells.push_back(armor);g.refresh();
    for(auto id:{30482u,43045u,43046u}) {
        g.cast(id,g.p.guid);assert(g.p.statAuras.size()==1&&g.p.statAuras[0].spellId==id);
        assert(localIncomingCritReductionPct(g.p,*g.c)==5);
        const auto& parent=g.spell(id);
        unsigned retalEvents=0,incomingHits=0;
        for(unsigned i=0;i<512;++i) {
            g.p.health=g.p.maxHealth=1000000;g.p.attackTarget=0;auto npc=g.n;npc.attackTimer=0;npc.targetGuid=g.p.guid;npc.threat[0]={g.p.guid,1};
            g.game.setRemoteNpcs({npc});g.game.tick(.001f,{&g.p});
            for(const auto& e:g.game.combatEvents())if(e.sequence>g.sequence&&e.kind==LocalCombatEventKind::NpcMelee&&localProcMatches(parent.proc,e,g.p.guid))++incomingHits;
            for(const auto& e:g.game.combatEvents())if(e.sequence>g.sequence&&e.kind==LocalCombatEventKind::ProcDamage) {
                ++retalEvents;const bool crit=e.outcome==LocalMeleeOutcome::Critical;retalCritical+=crit;
                assert(e.spell==parent.proc.spellId&&e.auraSpell==id&&e.auraCasterGuid==g.p.guid&&e.auraOwnerGuid==g.p.guid);
                assert(e.attempted==(crit?localMagicCriticalAmount(parent.proc.amount):parent.proc.amount));
                assert(e.procDepth==1&&e.parentSequence==e.rootSequence);
            }
            auto events=g.game.combatEvents();if(!events.empty())g.sequence=events.back().sequence;
        }
        assert(retalEvents>0&&retalEvents==incomingHits);
        g.p.knownSpells.push_back(parent.proc.spellId);g.p.globalCooldownMs=0;
        assert(!g.game.execute(g.p,{LocalAction::CastSpell,g.n.guid,parent.proc.spellId},{&g.p},g.message));
        g.cast(900012,g.p.guid);assert(g.p.statAuras.size()==1&&g.p.statAuras[0].spellId==900012&&localIncomingCritReductionPct(g.p,*g.c)==0);
    }
    if(!retalCritical) {
        std::cerr<<"Molten missing crit; last events:";for(const auto& e:g.game.combatEvents())std::cerr<<" kind="<<int(e.kind)<<" spell="<<e.spell<<" out="<<int(e.outcome)<<" target="<<e.target<<" dmg="<<e.attempted;
        std::cerr<<"\n";
    }
    assert(retalCritical);
    g.cast(43046,g.p.guid);g.p.statAuras[0].remainingMs=1;g.game.setRemoteNpcs({});g.game.tick(.002f,{&g.p});assert(g.p.statAuras.empty());
    g.cast(43046,g.p.guid);++g.p.mapId;g.game.tick(.001f,{&g.p});assert(g.p.statAuras.empty());--g.p.mapId;
    g.cast(43046,g.p.guid);g.p.health=0;g.p.dead=true;g.game.tick(.001f,{&g.p});assert(g.p.statAuras.empty());g.p.dead=false;g.p.health=g.p.maxHealth;
    g.cast(43046,g.p.guid);g.p.statAuras.push_back({900012,900000,g.p.mapId,g.p.instanceId,g.p.guid});
    normalizeLocalMageArmors(g.p,*g.c);assert(g.p.statAuras.size()==1&&g.p.statAuras[0].spellId==43046);
    LocalSpellDefinition absorb;absorb.id=900013;absorb.name="Full absorb fixture";absorb.buffAbsorb=1000000;
    absorb.absorbSchoolMask=127;absorb.durationMs=60000;g.c->spells.push_back(absorb);g.refresh();g.sequence=0;
    LocalStatAura absorbAura{absorb.id,60000,g.p.mapId,g.p.instanceId,g.p.guid,1000000};g.p.statAuras.push_back(absorbAura);
    bool fullAbsorb=false,absorbRetal=false;
    for(unsigned i=0;i<32&&!fullAbsorb;++i) {
        auto npc=g.n;npc.attackTimer=0;npc.targetGuid=g.p.guid;npc.threat[0]={g.p.guid,1};g.game.setRemoteNpcs({npc});
        g.game.tick(.001f,{&g.p});uint64_t root=0;
        for(const auto& e:g.game.combatEvents())if(e.sequence>g.sequence&&e.kind==LocalCombatEventKind::NpcMelee&&e.absorbed&&e.effective==0){root=e.sequence;fullAbsorb=true;}
        for(const auto& e:g.game.combatEvents())if(root&&e.kind==LocalCombatEventKind::ProcDamage&&e.parentSequence==root)absorbRetal=true;
        const auto events=g.game.combatEvents();if(!events.empty())g.sequence=events.back().sequence;
    }
    assert(fullAbsorb&&absorbRetal);
    // Old the implementation profiles could know these leaves. Warm initialization removes
    // all internal IDs while preserving the legitimately learned armor.
    for(auto id:{34913u,43043u,43044u})g.p.knownSpells.push_back(id);
    g.game.setRemoteNpcs({});g.game.initializePlayer(g.p,false);
    for(auto id:{34913u,43043u,43044u})assert(std::find(g.p.knownSpells.begin(),g.p.knownSpells.end(),id)==g.p.knownSpells.end());
    assert(std::find(g.p.knownSpells.begin(),g.p.knownSpells.end(),43046)!=g.p.knownSpells.end());
    // Exercise ordinary LearnSpell transactions using Jennea Cannon's actual
    // source class-trainer record, with a local positioned service actor.
    Fixture learner;learner.c=std::make_shared<LocalWorldContent>(*g.c);learner.p.money=100000000;
    LocalNpcDefinition td;td.id=5497;td.name="Jennea Cannon";td.health=100;td.faction=1;learner.c->npcs.push_back(td);learner.refresh();
    const auto* trainerSource=localServiceNpcRecord(5497);assert(trainerSource&&trainerSource->trainerClass==8);
    auto trainer=learner.n;trainer.entry=5497;trainer.hostile=false;trainer.targetGuid=0;trainer.threat={};
    trainer.classTrainer=(trainerSource->npcFlags&kLocalNpcFlagTrainerClass)!=0;trainer.trainerClass=trainerSource->trainerClass;
    learner.game.setRemoteNpcs({trainer});
    const uint32_t parentIds[]={30482,43045,43046};const uint8_t levels[]={62,71,79};
    for(unsigned rank=0;rank<3;++rank) {
        LocalRealmCommand learn{LocalAction::LearnSpell,0,parentIds[rank]};learn.serviceNpcGuid=trainer.guid;
        learner.p.level=levels[rank]-1;assert(!learner.game.execute(learner.p,learn,{&learner.p},learner.message));
        learner.p.level=levels[rank];const auto before=learner.p.money;
        assert(learner.game.execute(learner.p,learn,{&learner.p},learner.message)&&learner.p.money<before&&learner.p.talents.empty());
        assert(std::find(learner.p.knownSpells.begin(),learner.p.knownSpells.end(),parentIds[rank])!=learner.p.knownSpells.end());
        if(rank)assert(std::find(learner.p.knownSpells.begin(),learner.p.knownSpells.end(),parentIds[rank-1])==learner.p.knownSpells.end());
        const auto offers=learner.game.trainableSpells(learner.p,trainer.guid);
        for(auto id:{34913u,43043u,43044u})assert(std::find(offers.begin(),offers.end(),id)==offers.end());
    }
    // Guaranteed Exorcism critical is source creature type based.
    Fixture ex;ex.p.classId=2;ex.c->spells.push_back(decode(879,2));ex.c->npcs[0].id=3;ex.n.entry=3;ex.refresh();
    for(unsigned i=0;i<16;++i)for(const auto& e:ex.cast(879,ex.n.guid))if(e.kind==LocalCombatEventKind::SpellDamage)assert(e.outcome==LocalMeleeOutcome::Critical);
    // Lava Burst observes only its own active Flame Shock. The dot survives
    // the cast, keeps ticking without crits, and another caster cannot qualify.
    Fixture lava;lava.p.classId=7;lava.c->spells.push_back(decode(60043,64));lava.c->spells.push_back(decode(8050,64));lava.refresh();
    lava.cast(8050,lava.n.guid);for(unsigned i=0;i<16;++i)
        for(const auto& e:lava.cast(60043,lava.n.guid,false))if(e.kind==LocalCombatEventKind::SpellDamage)assert(e.outcome==LocalMeleeOutcome::Critical);
    for(unsigned i=0;i<16;++i)lava.game.tick(.25f,{&lava.p});bool tick=false;
    for(const auto& e:lava.game.combatEvents())if(e.kind==LocalCombatEventKind::PeriodicDamage){tick=true;assert(e.outcome==LocalMeleeOutcome::Hit);}assert(tick);
    Fixture foreign;foreign.p.classId=foreign.q.classId=7;foreign.c->spells.push_back(decode(60043,64));foreign.c->spells.push_back(decode(8050,64));foreign.refresh();
    foreign.q.knownSpells.push_back(8050);foreign.game.setRemoteNpcs({foreign.n});
    assert(foreign.game.execute(foreign.q,{LocalAction::CastSpell,foreign.n.guid,8050},{&foreign.p,&foreign.q},foreign.message));
    unsigned ordinary=0;for(unsigned i=0;i<128;++i)for(const auto& e:foreign.cast(60043,foreign.n.guid,false))
        if(e.kind==LocalCombatEventKind::SpellDamage&&e.source==foreign.p.guid&&e.outcome==LocalMeleeOutcome::Hit)++ordinary;
    assert(ordinary);
    // 4.1895 a worn item's ITEM_SPELLTRIGGER_CHANCE_ON_HIT spell of DmgClass MELEE (49296's 69209, SCHOOL_DAMAGE at the
    // struck unit): Player::CastItemCombatSpell casts it triggered and Unit::SpellHitResult still sends a MELEE class
    // spell to MeleeSpellHitResult, so a proc can be missed, dodged or parried and crits at 2x. The importer marks the
    // child itemChanceOnHitChild (local_spell_import.hpp, 4.1870 block); before, the triggered child always landed.
    unsigned onHitProcs=0,onHitAvoided=0,onHitCrit=0;
    {
        Fixture m;m.p.classId=1;
        auto child=decode(69209,0x5ffu);child.triggeredChild=true;
        assert(child.sourceDamageClass==2&&child.damage&&!child.weaponStrike&&!child.areaKind);
        child.triggeredOnly=true;child.itemChanceOnHitChild=true;assert(localMeleeClassSpellRoll(child));
        const uint32_t base=child.damage,top=std::max(child.damage,child.damageMax);
        m.c->spells.push_back(child);
        LocalItemDefinition sword;sword.id=49296;sword.name="Chance-on-hit fixture";sword.inventoryType=13;sword.stack=1;m.c->items.push_back(sword);
        std::sort(m.c->items.begin(),m.c->items.end(),[](auto& a,auto& b){return a.id<b.id;});m.refresh();
        m.p.equipment[15]=49296;m.p.inventory.push_back({49296,1});
        auto npc=m.n;npc.level=80;npc.x=1;npc.attackTimer=1000000;npc.targetGuid=0;npc.threat={};
        m.game.setRemoteNpcs({npc});m.p.orientation=0;
        for(unsigned i=0;i<100000&&onHitProcs<300;++i) {
            m.p.attackTarget=npc.guid;m.p.health=m.p.maxHealth;m.game.tick(1.3f,{&m.p});
            for(const auto& e:m.game.combatEvents()) {
                if(e.sequence<=m.sequence||e.spell!=69209||e.kind!=LocalCombatEventKind::SpellDamage)continue;
                ++onHitProcs;
                if(localMeleeAvoided(e.outcome)){assert(!e.attempted);++onHitAvoided;}
                else if(e.outcome==LocalMeleeOutcome::Critical){assert(e.attempted>=2*base&&e.attempted<=2*top);++onHitCrit;}
                else assert(e.outcome==LocalMeleeOutcome::Hit&&e.attempted>=base&&e.attempted<=top);
            }
            const auto events=m.game.combatEvents();if(!events.empty())m.sequence=events.back().sequence;
        }
        if(!(onHitProcs>=200&&onHitAvoided&&onHitCrit))std::cerr<<"69209 procs="<<onHitProcs<<" avoided="<<onHitAvoided<<" crit="<<onHitCrit<<"\n";
        assert(onHitProcs>=200&&onHitAvoided&&onHitCrit);
    }
    // 4.1899 Sen'jin Fetish 63712: the companion's SUMMON beside a TRIGGER_SPELL of 49963, whose PLAY_MUSIC (7294)
    // Spell::EffectPlayMusic sends to the caster - decoded as a companion with its music, and the cast summons the
    // companion and hands the caster one SMSG_PLAY_MUSIC row.
    {
        std::ifstream in(std::filesystem::path(argv[1])/"SummonProperties.dbc",std::ios::binary);
        std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(in),{}};assert(tables["SummonProperties"].load(bytes));
        t.summons=&tables["SummonProperties"];detail::ClientSpellTables::buildIndex(t.summons,t.summonIndex);
        auto fetish=decode(63712,0x5ffu);assert(fetish.companionEntry==33810&&fetish.companionMusic==7294);
        Fixture m;m.c->spells.push_back(fetish);
        LocalNpcDefinition pet;pet.id=33810;pet.name="Sen'jin Fetish";pet.health=100;m.c->npcs.push_back(pet);
        std::sort(m.c->npcs.begin(),m.c->npcs.end(),[](auto& a,auto& b){return a.id<b.id;});m.refresh();
        m.game.setRemoteNpcs({});
        if(std::find(m.p.knownSpells.begin(),m.p.knownSpells.end(),63712u)==m.p.knownSpells.end())m.p.knownSpells.push_back(63712);
        assert(m.game.execute(m.p,{LocalAction::CastSpell,m.p.guid,63712},{&m.p},m.message));
        unsigned music=0;for(const auto& row:m.game.scriptDialogues())if(row.viewerGuid==m.p.guid&&row.chatType==kLocalDialogueMusic&&row.soundId==7294)++music;
        bool summoned=false;for(const auto& n:m.game.npcs())if(n.entry==33810&&n.npcCompanion&&n.npcSummoner==m.p.guid)summoned=true;
        if(!(music==1&&summoned))std::cerr<<"fetish music="<<music<<" summoned="<<summoned<<" result="<<m.message<<"\n";
        assert(music==1&&summoned);
    }
    // 4.1901 Inferno 1122: a guardian at the cast's ground point (the Infernal, 89, for 60 s) and Inferno Effect 22703
    // cast triggered there - 200 fire at the enemies within 10 yd and MOD_STUN for 2 s. The cast needs the point.
    {
        std::ifstream in(std::filesystem::path(argv[1])/"SpellRadius.dbc",std::ios::binary);
        std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(in),{}};assert(tables["SpellRadius"].load(bytes));
        t.radii=&tables["SpellRadius"];detail::ClientSpellTables::buildIndex(t.radii,t.radiusIndex);
        auto inferno=decode(1122,256);
        assert(inferno.summonGuardianAtDest&&inferno.summonPetEntry==89&&inferno.destTriggerSpell==22703&&inferno.summonPetDurationMs==60000);
        LocalSpellDefinition impact;impact.id=22703;impact.clientSpell=true;impact.triggeredChild=true;impact.allowableClasses=256;
        {const auto row=detail::ClientSpellTables::lookup(t.spellIndex,22703);assert(row>=0&&detail::decodeClientSpell(t,uint32_t(row),impact));}
        impact.triggeredOnly=true;impact.castTimeMs=0;
        assert(impact.areaAtTarget&&impact.areaKind==1&&impact.damage&&impact.controlProfile);
        Fixture w;w.p.classId=9;w.p.level=60;w.c->spells.push_back(inferno);w.c->spells.push_back(impact);
        LocalItemDefinition stone;stone.id=5565;stone.name="Infernal Stone";stone.stack=20;w.c->items.push_back(stone);
        std::sort(w.c->items.begin(),w.c->items.end(),[](auto& a,auto& b){return a.id<b.id;});w.refresh();
        w.p.inventory.push_back({5565,1});w.p.knownSpells.push_back(1122);
        auto npc=w.n;npc.level=60;npc.x=8;npc.y=0;npc.z=0;w.game.setRemoteNpcs({npc});
        std::string why;
        assert(!w.game.execute(w.p,{LocalAction::CastSpell,0,1122},{&w.p},why)); // no point: TARGET_FLAG_DEST_LOCATION
        LocalRealmCommand cast{LocalAction::CastSpell,0,1122};cast.hasDest=true;cast.destX=8;cast.destY=0;cast.destZ=0;
        if(!w.game.execute(w.p,cast,{&w.p},why)){std::cerr<<"inferno: "<<why<<"\n";assert(false);}
        for(unsigned i=0;i<12&&w.p.castingSpellId;++i)w.game.tick(.25f,{&w.p});
        assert(!w.p.castingSpellId);
        const LocalRealmPet* infernal=nullptr;for(const auto& v:w.game.pets())if(v.ownerGuid==w.p.guid&&v.entry==89)infernal=&v;
        assert(infernal&&infernal->kind==LocalPetKind::Guardian&&std::fabs(infernal->x-8.f)<0.01f&&infernal->remainingMs>55000);
        bool hit=false;for(const auto& e:w.game.combatEvents())if(e.spell==22703&&e.target==npc.guid&&e.kind==LocalCombatEventKind::SpellDamage&&e.attempted)hit=true;
        const auto* struck=static_cast<const LocalRealmNpc*>(nullptr);for(const auto& m:w.game.npcs())if(m.guid==npc.guid)struck=&m;
        const bool stunned=struck&&std::any_of(struck->controls.begin(),struck->controls.end(),[](const auto& c){return c.spellId==22703;});
        bool resisted=false;for(const auto& e:w.game.combatEvents())if(e.spell==22703&&e.target==npc.guid&&localOutcomeNullifiesDamage(e.outcome))resisted=true;
        if(!(hit&&stunned)&&!resisted)std::cerr<<"inferno impact: hit="<<hit<<" stunned="<<stunned<<"\n";
        assert((hit&&stunned)||resisted);
        assert(std::none_of(w.p.inventory.begin(),w.p.inventory.end(),[](const auto& s){return s.itemId==5565&&s.count;})); // the reagent spent
    }
    // 4.1902 Serenity Dust 52014: the rank whose MOD_ATTACK_POWER_PCT is at TARGET_UNIT_TARGET_ALLY (kind 47). A moth
    // tamed at 48 knows it; PetAI's autocast waits for combat, then casts at the first of m_AllySet without the aura -
    // the master when no party - and the manual cast names its unit (here the moth itself: the heal and the attack
    // power both on it).
    {
        std::vector<LocalSpellDefinition> petSpells;t.ready=true;importLocalPetSpells(t,petSpells);
        const auto dust=std::find_if(petSpells.begin(),petSpells.end(),[](const auto& d){return d.id==52014;});
        assert(dust!=petSpells.end()&&dust->buffAttackPowerPct==10&&dust->durationMs==15000&&dust->triggeredOnly);
        const auto* row=localHunterPetAbility(52014);assert(row&&row->kind==47&&row->family==37&&row->level==48&&row->low==68&&row->high==92);
        Fixture w;w.p.classId=3;w.p.level=48;
        auto tame=decode(1515,4);assert(tame.channelProfile==15);
        w.c->spells.push_back(tame);w.c->spells.push_back(*dust);
        w.c->npcs[0].aggroRadius=0.01f;auto mothDef=w.c->npcs[0];mothDef.id=17349;mothDef.level=48;w.c->npcs.push_back(mothDef);
        std::sort(w.c->npcs.begin(),w.c->npcs.end(),[](auto& a,auto& b){return a.id<b.id;});w.refresh();
        auto moth=w.n;moth.guid=77;moth.entry=17349;moth.level=48;moth.x=3;moth.health=moth.maxHealth=1000;moth.targetGuid=0;moth.attackTimer=1000000;
        auto foe=w.n;foe.x=20;foe.attackTimer=1000000;foe.targetGuid=0;for(auto& t:foe.threat)t={};
        w.game.setRemoteNpcs({moth});
        w.p.knownSpells.push_back(1515);std::string why;
        if(!w.game.execute(w.p,{LocalAction::CastSpell,moth.guid,1515},{&w.p},why)){std::cerr<<"tame: "<<why<<"\n";assert(false);}
        for(unsigned i=0;i<200&&!w.game.controlledPet(w.p.guid);++i)w.game.tick(.25f,{&w.p});
        const auto* pet=w.game.controlledPet(w.p.guid);assert(pet&&pet->spellBook.hasSpell(52014));
        const uint64_t petGuid=pet->guid;
        LocalRealmCommand autocast;autocast.action=LocalAction::PetSpellAutocast;autocast.target=petGuid;autocast.id=52014;autocast.bid=1;
        assert(w.game.execute(w.p,autocast,{&w.p},why));
        const auto castAt=[&](uint64_t target){unsigned n=0;for(const auto& e:w.game.combatEvents())if(e.spell==52014&&e.kind==LocalCombatEventKind::SpellCast&&e.source==petGuid&&e.target==target)++n;return n;};
        for(unsigned i=0;i<12;++i)w.game.tick(.25f,{&w.p});
        assert(!castAt(w.p.guid)&&!castAt(petGuid)); // no combat: PetAI skips a positive spell
        w.game.setRemoteNpcs({foe});
        LocalRealmCommand attack;attack.action=LocalAction::PetAction;attack.target=petGuid;attack.id=pet::packPetAction(pet::ActionType::Command,pet::kAttack);attack.serviceNpcGuid=foe.guid;
        assert(w.game.execute(w.p,attack,{&w.p},why));
        for(unsigned i=0;i<120&&!castAt(w.p.guid);++i)w.game.tick(.25f,{&w.p});
        assert(castAt(w.p.guid)==1&&!castAt(petGuid));
        assert(std::any_of(w.p.statAuras.begin(),w.p.statAuras.end(),[](const auto& a){return a.spellId==52014&&a.remainingMs&&a.remainingMs<=15000;}));
        // The cooldown holds the manual cast; past it the cast names the moth.
        LocalRealmCommand self;self.action=LocalAction::PetAction;self.target=petGuid;self.id=pet::packPetAction(pet::ActionType::Disabled,52014);self.serviceNpcGuid=petGuid;
        assert(!w.game.execute(w.p,self,{&w.p},why));
        autocast.bid=0;assert(w.game.execute(w.p,autocast,{&w.p},why));
        for(unsigned i=0;i<244;++i)w.game.tick(.25f,{&w.p});
        assert(std::none_of(w.p.statAuras.begin(),w.p.statAuras.end(),[](const auto& a){return a.spellId==52014&&a.remainingMs;}));
        if(!w.game.execute(w.p,self,{&w.p},why)){std::cerr<<"dust: "<<why<<"\n";assert(false);}
        assert(castAt(petGuid)==1&&castAt(w.p.guid)==1);
        for(unsigned i=0;i<16;++i)w.game.tick(.25f,{&w.p});
        bool healed=false;for(const auto& e:w.game.combatEvents())if(e.spell==52014&&e.kind==LocalCombatEventKind::PeriodicHeal&&e.target==petGuid&&e.attempted>=68&&e.attempted<=92*2)healed=true;
        assert(healed);
        assert(std::none_of(w.p.statAuras.begin(),w.p.statAuras.end(),[](const auto& a){return a.spellId==52014&&a.remainingMs;}));
    }
    // P13 the perfumes and colognes: SPELL_AURA_LINKED to the inert 68478 / 68479 is not carried, the stat effects
    // beside it are - an hour of +75 attack power and ranged attack power, +45 spell power, or +20 defense rating.
    {
        const auto item=[&](uint32_t id){LocalSpellDefinition d;d.id=id;d.clientSpell=true;d.itemSpell=true;d.allowableClasses=0xFFFFFFFFu;
            const auto row=detail::ClientSpellTables::lookup(t.spellIndex,id);assert(row>=0);
            if(!detail::decodeClientSpell(t,uint32_t(row),d)||!d.unsupportedReason.empty()){std::cerr<<id<<": "<<d.unsupportedReason<<"\n";assert(false);}return d;};
        for(const uint32_t id:{70233u,70242u}){const auto d=item(id);assert(d.buffAttackPower==75&&d.buffRangedAttackPower==75&&d.durationMs==3600000&&!d.linkedAuraSpell);}
        for(const uint32_t id:{70234u,70244u}){const auto d=item(id);assert(d.buffSpellDamage==45&&d.buffSpellHealing==45&&d.durationMs==3600000);}
        for(const uint32_t id:{70235u,70243u}){const auto d=item(id);assert(d.buffRating==20&&d.buffRatingMask==2u&&d.durationMs==3600000);}
    }
    // 4.1896 an item proc's charged self buff (kLocalItemChargedBuffs), decoded as the importer decodes an item child
    // (itemSpell, triggeredOnly): AzerothCore's SpellProcEntry spends the charge and the aura goes with it - 39443 on
    // the holder's first critical damaging spell (spell_proc type DAMAGE, hit CRITICAL), 37604 on its first priest
    // spell (family 6), 28762 on its first harmful magic spell; 37174's MOD_RATING has no entry and keeps its charge.
    unsigned chargedSpent=0;
    {
        Fixture b;
        auto child=[&](uint32_t id){LocalSpellDefinition d;d.id=id;d.clientSpell=true;d.itemSpell=true;d.triggeredOnly=true;d.range=0;
            d.allowableClasses=0x5ffu;const auto row=detail::ClientSpellTables::lookup(t.spellIndex,id);assert(row>=0);
            if(!detail::decodeClientSpell(t,uint32_t(row),d)){std::cerr<<id<<": "<<d.unsupportedReason<<"\n";assert(false);}return d;};
        for(auto id:{28762u,37174u,37604u,39443u}){auto d=child(id);assert(d.itemBuffCharges==1&&d.buffSelfOnly&&localItemBuffShape(d));b.c->spells.push_back(d);}
        assert(b.spell(37174).proc.effect==LocalProcEffect::None&&b.spell(39443).proc.hitMask==LocalProcHitCritical&&b.spell(37604).proc.triggerSpellFamily==6);
        assert(b.spell(39443).buffRating&&b.spell(37174).buffRating);
        b.refresh();
        const auto hold=[&](uint32_t id){for(const auto& a:b.p.statAuras)if(a.spellId==id&&a.remainingMs)return int(a.procCharges);return -1;};
        const auto give=[&](uint32_t id){b.p.statAuras.erase(std::remove_if(b.p.statAuras.begin(),b.p.statAuras.end(),[&](auto& a){return a.spellId==id;}),b.p.statAuras.end());
            LocalStatAura a{id,10000,b.p.mapId,b.p.instanceId,b.p.guid};a.procCharges=1;b.p.statAuras.push_back(a);};
        auto& bolt=b.spell(900010);bolt.sourceCantCrit=false;bolt.sourceDamageClass=1;bolt.schoolMask=4;bolt.spellFamily=0;b.refresh();
        // 39443: a hit keeps it, the first critical spends it.
        give(39443);give(37174);bool sawHit=false;
        for(unsigned i=0;i<512&&hold(39443)==1;++i)for(const auto& e:b.cast(900010,b.n.guid))if(e.kind==LocalCombatEventKind::SpellDamage) {
            if(e.outcome==LocalMeleeOutcome::Critical){assert(hold(39443)==-1);++chargedSpent;}
            else if(e.outcome==LocalMeleeOutcome::Hit){assert(hold(39443)==1);sawHit=true;}
        }
        assert(hold(39443)==-1&&sawHit&&hold(37174)==1);
        // 37604: a spell of another family keeps it; a priest spell spends it. 28762: the harmful magic spell spends it.
        give(37604);give(28762);b.cast(900010,b.n.guid);assert(hold(37604)==1&&hold(28762)==-1);++chargedSpent;
        bolt.spellFamily=6;b.refresh();b.cast(900010,b.n.guid);assert(hold(37604)==-1);++chargedSpent;
        assert(hold(37174)==1);
        // 4.1897 the flat school cost buffs: SpellInfo::CalcPowerCost adds the amount of the spell's first school;
        // 37214 (-270, phase CAST) and 37601 (-150 magic, phase CAST) go with the cast they cheapened, 67210 (-40,
        // melee / ranged class spells only) cheapens a magic spell without being spent.
        for(auto id:{37214u,37601u,67210u}){auto d=child(id);assert(d.itemBuffCharges==1&&d.proc.effect==LocalProcEffect::ConsumeOwnerAuraCharge);b.c->spells.push_back(d);}
        b.refresh();{auto& cost=b.spell(900010);cost.spellFamily=0;cost.mana=500;cost.resourceType=0;}b.refresh();
        const auto paid=[&](){const uint32_t before=1000000;b.cast(900010,b.n.guid);return before-b.p.mana;};
        assert(paid()==500);
        give(67210);assert(paid()==460&&hold(67210)==1);
        give(37214);assert(paid()==500-270-40&&hold(37214)==-1&&hold(67210)==1);++chargedSpent;
        give(37601);assert(paid()==500-150-40&&hold(37601)==-1);++chargedSpent;
        assert(paid()==460);
        // P13 the on-use charged buffs (decoded as an on-use item spell: itemSpell, not triggered): Insight 18820 (-500 magic
        // schools, spell_proc Charges 1, phase CAST) and Focused Mind 31794 (-215, the DBC charge) go with the next cast;
        // The Eye of the Dead 28780 holds five charges of +240 damage and healing (the generated entry, phase HIT).
        {
            const auto use=[&](uint32_t id){LocalSpellDefinition d;d.id=id;d.clientSpell=true;d.itemSpell=true;d.range=0;d.allowableClasses=0x5ffu;
                const auto row=detail::ClientSpellTables::lookup(t.spellIndex,id);assert(row>=0);
                if(!detail::decodeClientSpell(t,uint32_t(row),d)||!d.unsupportedReason.empty()){std::cerr<<id<<": "<<d.unsupportedReason<<"\n";assert(false);}return d;};
            for(auto id:{18820u,31794u}){auto d=use(id);assert(d.itemBuffCharges==1&&d.proc.effect==LocalProcEffect::ConsumeOwnerAuraCharge&&d.proc.phaseMask==1&&localItemBuffShape(d));b.c->spells.push_back(d);}
            const auto eye=use(28780);
            assert(eye.itemBuffCharges==5&&eye.proc.charges==5&&eye.proc.flags==0x14000u&&eye.proc.phaseMask==2&&eye.buffSpellDamage==240&&eye.buffSpellHealing==240&&localItemBuffShape(eye));
            b.refresh();
            give(67210);for(auto& a:b.p.statAuras)if(a.spellId==67210)a.remainingMs=0;
            give(18820);assert(paid()==0&&hold(18820)==-1);++chargedSpent;
            give(31794);assert(paid()==500-215&&hold(31794)==-1);++chargedSpent;
            assert(paid()==500);
            give(67210);assert(paid()==460);
        }
        // 4.1898 70806: MOD_CASTING_SPEED_NOT_STACK 20 % (buffCastSpeedPct), spent by the next magic spell's hit.
        {auto d=child(70806);assert(d.itemBuffCharges==1&&d.buffCastSpeedPct==20);b.c->spells.push_back(d);b.refresh();}
        give(70806);b.cast(900010,b.n.guid);assert(hold(70806)==-1);++chargedSpent;
        // 64823's ADD_PCT_MODIFIER charge (4.895's item spell modifier) takes spell_proc's ProcFlags 65536 where
        // Spell.dbc has none: one charge, spent by a magic spell of the family it modifies.
        {const auto d=child(64823);assert(d.spellModCharges==1&&d.spellModMagic&&!d.itemBuffCharges);}
    }
    std::cout<<"PASS P03 direct spell/heal critical authority: damageCrit="<<directCritical<<" healCrit="<<healCritical<<" meleeClassCrit2x="<<meleeClassCriticals<<" meleeClassAvoided="<<meleeClassAvoided
        <<" itemOnHitMelee="<<onHitProcs<<"/"<<onHitAvoided<<"avoided/"<<onHitCrit<<"crit2x"<<" itemChargedBuffsSpent="<<chargedSpent<<" chainCasts="<<chains<<" moltenCrit="<<retalCritical<<"; source gates, internal leaves, self-heal views, armor exclusivity/lifecycle, Exorcism/Lava Burst ownership, noncritical periodic ticks, fully absorbed retaliation, teacher levels62/71/79, old leaked-child cleanup\n";
}
