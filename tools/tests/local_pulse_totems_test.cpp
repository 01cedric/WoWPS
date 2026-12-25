// 3.86 the shaman's pulse totems (AzerothCore 4e80596). A totem whose
// creature spell 0 is a SPELL_AURA_PERIODIC_TRIGGER_SPELL on itself casts the
// trigger every amplitude (AuraEffect::Update / HandlePeriodicTriggerSpell-
// AuraTick), the first one amplitude after the summon or, with
// SPELL_ATTR5_EXTRA_INITIAL_PERIOD (Earthbind, SpellInfoCorrections), 100 ms
// after it; Totem::Update unsummons an expired totem before its auras update.
// The child hits the enemies around the totem - radius plus combat reach, 3D
// from the totem, in its line of sight - each with the totem's own hit roll
// (its level, the owner's spell hit), the initial threat on the totem, and
// Magma Totem's fire damage through the owner's SpellDamageBonusDone with the
// totem's 5 % critical; or Earthbind's 50 % snare. Creatures take the totem as
// a threat entry and may kill it; a kill goes to the owner, whose rewards need
// a player's own damage (Creature::IsDamageEnoughForLootingAndReward).
#include "local_group_rewards_fixture.hpp"
#include "game/local_melee.hpp"
#include "game/local_pet.hpp"
#include "game/local_spell_bonus.hpp"
#include "game/local_spell_import.hpp"
#include "game/local_totems.hpp"
#include "game/local_world_catalog.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace wowee;
using namespace wowee::game;

namespace {
constexpr uint32_t kMagma[]={8190,10585,10586,10587,25552,58731,58734};
constexpr uint32_t kMagmaCarrier[]={8188,10582,10583,10584,25551,58733,58736};
constexpr uint32_t kMagmaPulse[]={8187,10579,10580,10581,25550,58732,58735};
constexpr uint32_t kMagmaDamage[]={38,64,94,131,180,314,371};
constexpr uint32_t kEarthbind=2484,kEarthbindCarrier=6474,kEarthbindPulse=3600;
constexpr uint32_t kHealingStream[]={5394,6375,6377,10462,10463,25567,58755,58756,58757};
constexpr uint32_t kHealingStreamCarrier[]={5672,6371,6372,10460,10461,25566,58763,58764,58765};
constexpr uint32_t kHealingStreamPulse[]={52041,52046,52047,52048,52049,52050,58759,58760,58761};
constexpr uint32_t kHealingStreamValue[]={6,8,10,12,14,18,20,23,25};
constexpr uint32_t kTremor=8143,kTremorCarrier=8145,kTremorPulse=8146,kCleansing=8170,kCleansingCarrier=8172,kCleansingPulse=8171,kCleansingEffect=52025;
constexpr uint32_t kEarthTotem=5175,kFireTotem=5176,kWaterTotem=5177,kStaff=50731; // the staff: ITEM_MOD_SPELL_POWER 893
constexpr uint32_t kInstantHit=1; // the fixture's legacy 10-damage spell
std::vector<LocalTotemCategory> gCategories;

struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;LocalRealmPlayer p=rewardPlayer(1);std::string message;uint64_t seen=0;
    // places: creature positions relative to where the fire / earth totem stands.
    Fixture(const std::vector<LocalSpellDefinition>& spells,const std::shared_ptr<LocalWorldCatalog>& catalog,
            const std::vector<std::pair<float,float>>& places,float totemAngle,uint8_t npcLevel=80,bool stationary=true) {
        c->catalog=catalog;
        c->npcs[0].health=10000000;c->npcs[0].armor=0;c->npcs[0].damage=1;c->npcs[0].unitFlags=stationary?kLocalUnitFlagDisableMove:0u;
        for(const auto& d:spells)c->spells.push_back(d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        game.useContent(c);
        std::string error;if(!game.setTotemCategories(gCategories,error)){std::cerr<<error<<"\n";std::abort();}
        p.classId=7;p.race=2;p.level=80;p.orientation=0;p.resourceType=LocalResourceType::Mana;
        const auto pools=localResourcePools(p,*c);p.maxHealth=p.health=pools.health;p.maxMana=p.mana=pools.mana;
        p.knownSpells={kInstantHit};for(const auto& d:spells)if(!d.passive&&!d.triggeredOnly)p.knownSpells.push_back(d.id);
        p.inventory={{kEarthTotem,1},{kFireTotem,1},{kWaterTotem,1}};p.equipment.fill(0);
        // Spell::SelectImplicitCasterDestTargets: 3 yd along the totem target's angle.
        const float tx=3.f*std::cos(totemAngle),ty=3.f*std::sin(totemAngle);
        std::vector<LocalRealmNpc> npcs;uint64_t guid=10;
        for(const auto& [x,y]:places) {
            auto n=rewardNpc(guid++);n.health=n.maxHealth=10000000;n.level=npcLevel;n.lootOwner=0;
            n.x=n.homeX=tx+x;n.y=n.homeY=ty+y;n.attackTimer=1000;npcs.push_back(n);
        }
        game.setRemoteNpcs(npcs);
        game.tick(.01f,players());
    }
    std::vector<LocalRealmPlayer*> players(){return {&p};}
    bool cast(uint32_t id,uint64_t target=0){p.globalCooldownMs=0;p.cooldowns.clear();p.categoryCooldowns.clear();p.mana=p.maxMana;
        return game.execute(p,{LocalAction::CastSpell,target,id},players(),message);}
    void mustCast(uint32_t id,uint64_t target=0){if(!cast(id,target)){std::cerr<<"cast "<<id<<": "<<message<<"\n";std::abort();}}
    void tick(unsigned ms){while(ms){const auto step=std::min(ms,250u);game.tick(float(step)/1000.f,players());ms-=step;}}
    std::vector<LocalCombatEvent> events(){std::vector<LocalCombatEvent> r;for(const auto& e:game.combatEvents())if(e.sequence>seen)r.push_back(e);if(!r.empty())seen=r.back().sequence;return r;}
    const LocalRealmPet* totem(){for(const auto& t:game.pets())if(t.kind==LocalPetKind::Totem)return &t;return nullptr;}
    const LocalRealmNpc& npc(uint64_t guid){for(const auto& n:game.npcs())if(n.guid==guid)return n;std::abort();}
    uint64_t threat(uint64_t npcGuid,uint64_t on){for(const auto& e:npc(npcGuid).threat)if(e.guid==on)return e.amount;return 0;}
    const LocalNpcSnare* snare(uint64_t npcGuid,uint32_t spell){for(const auto& s:npc(npcGuid).snares)if(s.spellId==spell)return &s;return nullptr;}
};
}

int main(int argc,char** argv) {
    assert(argc==3);
    std::map<std::string,pipeline::DBCFile> tables;
    for(const auto* name:{"Spell","SpellRange","SpellCastTimes","SpellDuration","SpellIcon","SkillLineAbility","SkillLine","Talent","TalentTab",
                          "SpellRuneCost","SpellRadius","SummonProperties","TotemCategory"}) {
        std::ifstream file(std::filesystem::path(argv[1])/(std::string(name)+".dbc"),std::ios::binary);
        std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file),{}};assert(tables[name].load(bytes));
    }
    auto t=[&](const char* name){return &tables.at(name);};
    std::cout<<std::unitbuf;
    {
        const auto* dbc=t("TotemCategory");
        for(uint32_t row=0;row<dbc->getRecordCount();++row)
            gCategories.push_back({dbc->getUInt32(row,0),dbc->getUInt32(row,18),dbc->getUInt32(row,19),dbc->getString(row,1)});
    }
    auto imported=importClientStarterSpells(t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),t("SpellIcon"),
        t("SkillLineAbility"),t("SkillLine"),t("Talent"),t("SpellRuneCost"),t("SpellRadius"),t("SummonProperties"));
    game::detail::importClientTalents(imported,t("Talent"),t("TalentTab"),t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),
        t("SpellIcon"),t("SpellRuneCost"),t("SpellRadius"));
    game::detail::retireUnreachablePassives(imported);
    const auto find=[&](uint32_t id)->const LocalSpellDefinition*{for(const auto& d:imported.spells)if(d.id==id&&!d.npcOnly)return &d;return nullptr;};
    const auto admitted=[&](uint32_t id)->const LocalSpellDefinition&{
        const auto* d=find(id);
        if(!d||!d->unsupportedReason.empty()){std::cerr<<id<<": "<<(d?d->unsupportedReason:"absent")<<"\n";std::abort();}
        return *d;
    };
    const auto refusal=[&](uint32_t id)->std::string{
        if(const auto* d=find(id))return d->unsupportedReason;
        for(const auto& r:imported.audit)if(r.id==id)return r.status;
        return "absent";
    };
    auto catalog=std::make_shared<LocalWorldCatalog>();
    {std::string error;if(!catalog->load(argv[2],error)){std::cerr<<"catalog: "<<error<<"\n";return 1;}}
    // --- the decoder ---------------------------------------------------------------------------------
    std::vector<LocalSpellDefinition> set;
    {
        for(size_t i=0;i<std::size(kMagma);++i) {
            const auto& d=admitted(kMagma[i]);
            assert(d.totemSlot==1&&d.totemTarget==44&&d.totemHealth==5&&!d.totemAuraSpell&&d.totemCategories[0]==4);
            assert(d.totemPulseAura==kMagmaCarrier[i]&&d.totemPulseSpell==kMagmaPulse[i]&&d.totemPulseMs==2000&&!d.totemPulseAtApply);
            assert(d.durationMs==21000&&d.manaPercent==27);
            const auto& child=admitted(kMagmaPulse[i]);
            assert(child.triggeredOnly&&child.areaKind==1&&child.areaRadius==8.f&&child.schoolMask==4&&child.sourceDamageClass==1&&
                   child.damage==kMagmaDamage[i]&&child.directEffectSlot==0&&!child.snarePercent&&!child.maxAffectedTargets);
            set.push_back(d);set.push_back(child);
        }
        const auto& earthbind=admitted(kEarthbind);
        assert(earthbind.totemSlot==2&&earthbind.totemTarget==41&&earthbind.totemPulseAura==kEarthbindCarrier&&
               earthbind.totemPulseSpell==kEarthbindPulse&&earthbind.totemPulseMs==3000&&earthbind.totemPulseAtApply&&earthbind.durationMs==45000);
        const auto& snare=admitted(kEarthbindPulse);
        assert(snare.triggeredOnly&&snare.areaKind==1&&snare.areaRadius==10.f&&snare.snarePercent==50&&snare.areaSnareSlot==0&&
               snare.durationMs==5000&&!snare.damage&&snare.schoolMask==8);
        set.push_back(earthbind);set.push_back(snare);
        // 3.87 Healing Stream Totem 1-9: a carrier of the class family, its
        // dummy on the owner's party within 30 yd and spell_sha_healing_stream_totem's heal 52042.
        for(size_t i=0;i<std::size(kHealingStream);++i) {
            const auto& d=admitted(kHealingStream[i]);
            assert(d.totemPulseAura==kHealingStreamCarrier[i]&&d.totemPulseSpell==kHealingStreamPulse[i]&&d.totemPulseMs==2000&&!d.totemPulseAtApply);
            const auto& child=admitted(kHealingStreamPulse[i]);
            assert(child.triggeredOnly&&child.areaKind==2&&child.areaRadius==30.f&&child.heal==kHealingStreamValue[i]&&child.totemHealSpell==52042);
            const auto& carrier=admitted(kHealingStreamCarrier[i]);assert(carrier.spellFamily==11&&carrier.sourceDamageClass==1);
            set.push_back(d);set.push_back(child);set.push_back(carrier);
        }
        {const auto& heal=admitted(52042);assert(heal.sourceNoThreat&&!heal.sourceDamageClass);set.push_back(heal);}
        // 3.89 the Healing Stream dummies carry the corrected SPELL_ATTR2_IGNORE_LINE_OF_SIGHT.
        for(const auto id:kHealingStreamPulse)assert(admitted(id).sourceIgnoreLineOfSight);
        // 3.89 Tremor Totem (earth): every 3 s from 100 ms (EXTRA_INITIAL_PERIOD by SpellInfoCorrections)
        // its DISPEL_MECHANIC charm, fear and sleep on the party within 30 yd, in the totem's line of sight;
        // Cleansing Totem (water): every 3 s its dummy, whose script casts 52025 - one poison, one disease -
        // at each party member, regardless of line of sight.
        {
            const auto& tremor=admitted(kTremor);
            assert(tremor.totemSlot==2&&tremor.totemPulseAura==kTremorCarrier&&tremor.totemPulseSpell==kTremorPulse&&
                   tremor.totemPulseMs==3000&&tremor.totemPulseAtApply&&!tremor.totemAuraSpell);
            const auto& effect=admitted(kTremorPulse);
            assert(effect.triggeredOnly&&effect.areaKind==2&&effect.areaRadius==30.f&&effect.spellLevel==18&&
                   effect.totemDispelMechanicMask==((1u<<1)|(1u<<5)|(1u<<10))&&!effect.totemDispelSpell&&!effect.sourceIgnoreLineOfSight);
            const auto& cleansing=admitted(kCleansing);
            assert(cleansing.totemSlot==3&&cleansing.totemPulseAura==kCleansingCarrier&&cleansing.totemPulseSpell==kCleansingPulse&&
                   cleansing.totemPulseMs==3000&&!cleansing.totemPulseAtApply&&!cleansing.totemAuraSpell);
            const auto& pulse=admitted(kCleansingPulse);
            assert(pulse.triggeredOnly&&pulse.areaKind==2&&pulse.areaRadius==30.f&&pulse.spellLevel==38&&
                   pulse.totemDispelSpell==kCleansingEffect&&!pulse.totemDispelMechanicMask&&pulse.sourceIgnoreLineOfSight);
            const auto& dispel=admitted(kCleansingEffect);
            assert(dispel.triggeredOnly&&dispel.dispelTarget==1&&dispel.dispelTypes[0]==4&&dispel.dispelTypes[1]==3&&!dispel.dispelTypes[2]&&
                   dispel.dispelCounts[0]==1&&dispel.dispelCounts[1]==1&&!dispel.sourceNoThreat);
            for(const auto id:{kTremor,kTremorCarrier,kTremorPulse,kCleansing,kCleansingCarrier,kCleansingPulse,kCleansingEffect})set.push_back(admitted(id));
        }
        // spell_sha_earthbind_totem acts only for an owner with Earthen Power or
        // Storm, Earth and Fire; neither talent is admitted, so the script is inert.
        for(const auto id:{51483u,51485u,51486u,51523u,51524u})assert(!refusal(id).empty());
        std::cout<<"PASS decoder: Tremor Totem - every 3 s from 100 ms a charm/fear/sleep DISPEL_MECHANIC on the party within "
                   "30 yd; Cleansing Totem - every 3 s a dummy whose script casts 52025 (one poison, one disease) at each "
                   "party member, regardless of line of sight\n";
        std::cout<<"PASS decoder: Magma Totem 1-7 (fire, front left, 21 s) - creature spell 0 a PERIODIC_TRIGGER_SPELL every 2 s "
                   "of its fire nova, 8 yd, 38 .. 371; Earthbind Totem (earth, front right, 45 s) - every 3 s from 100 ms "
                   "(EXTRA_INITIAL_PERIOD by SpellInfoCorrections) its 10 yd 50 % snare for 5 s; Earthen Power and Storm, "
                   "Earth and Fire refused, so the Earthbind script stays inert\n";
        for(const auto id:{3599u,5730u,8177u,6495u})
            std::cout<<"  refused "<<id<<": "<<refusal(id)<<"\n";
    }
    constexpr float kFrontLeft=3.14159265358979323846f/4.f,kFrontRight=-kFrontLeft;
    // --- the targets around the totem, the first pulse at the amplitude ------------------------------------
    {
        // In range: 5 yd and 8.3 yd (8 plus the creature's 0.389 combat reach)
        // from the totem; out: 8.5 yd, and a creature 7 yd from the shaman but
        // 9 yd behind the totem.
        Fixture f(set,catalog,{{5.f,0.f},{8.3f,0.f},{8.5f,0.f},{-9.f,0.f}},kFrontLeft);
        f.mustCast(58734);
        const auto* totem=f.totem();assert(totem&&totem->entry==31167&&totem->maxHealth==5);
        const auto totemGuid=totem->guid;
        f.events();
        f.tick(1750);
        for(const auto& e:f.events())assert(e.spell!=58735);
        f.tick(250);
        std::map<uint64_t,unsigned> struck;
        for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==58735){assert(e.source==totemGuid);++struck[e.target];}
        assert(struck.size()==2&&struck[10]==1&&struck[11]==1);
        // The initial threat (SpellLevel 78, split between the two targets) and
        // the damage sit on the totem, never on the shaman.
        for(const uint64_t n:{10ull,11ull})assert(f.threat(n,totemGuid)&&!f.threat(n,1)&&f.npc(n).targetGuid==totemGuid);
        assert(!f.threat(12,totemGuid)&&!f.threat(13,totemGuid));
        std::cout<<"PASS targets: nothing before 2 s, then one pulse on the two creatures within 8 yd plus their combat reach "
                   "of the totem - not the one at 8.5 yd, nor the one 7 yd from the shaman but 9 yd behind the totem; the "
                   "events come from the totem and the threat is the totem's\n";
    }
    // --- the damage, the critical, the owner's spell power --------------------------------------------
    {
        Fixture f(set,catalog,{{2.f,0.f},{3.f,1.f},{4.f,-1.f},{2.f,2.f},{5.f,0.f}},kFrontLeft);
        std::map<uint32_t,unsigned> amounts;unsigned misses=0,pulses=0;
        for(unsigned round=0;round<12;++round) {
            f.mustCast(58734);f.events();
            f.tick(21000);
            for(const auto& e:f.events()) {
                if(e.kind==LocalCombatEventKind::SpellCast&&e.spell==58735)++pulses;
                if(e.kind!=LocalCombatEventKind::SpellDamage||e.spell!=58735)continue;
                if(localOutcomeNullifiesDamage(e.outcome)){++misses;continue;}
                assert(e.outcome==(e.attempted==371?LocalMeleeOutcome::Hit:LocalMeleeOutcome::Critical));
                ++amounts[e.attempted];
            }
            assert(!f.totem());
        }
        // Ten pulses per totem: at 2, 4 .. 20 s - none at its 21 s expiry.
        assert(pulses==120);
        const unsigned hits=amounts[371],crits=amounts[556],total=hits+crits+misses;
        assert(amounts.size()==2&&total==600&&misses>0&&misses<60&&crits>5&&crits<70);
        // SpellDamageBonusDone forwarded to the owner: 893 spell power x 0.1.
        Fixture g(set,catalog,{{2.f,0.f}},kFrontLeft);g.p.equipment[15]=kStaff;
        uint32_t bonused=0;
        for(unsigned round=0;round<4&&!bonused;++round) {
            g.mustCast(58734);g.events();g.tick(21000);
            for(const auto& e:g.events())if(e.kind==LocalCombatEventKind::SpellDamage&&e.outcome==LocalMeleeOutcome::Hit)bonused=e.attempted;
        }
        assert(bonused==371+89);
        std::cout<<"PASS Magma Totem VII: 120 pulses from 12 totems (ten each, none at the 21 s expiry) on five creatures: "
                 <<hits<<" hits of 371, "<<crits<<" criticals of 556 (the totem's 5 %), "<<misses
                 <<" misses (level 80 against 80: 4 %); with the owner's 893 spell power 460 (x 0.1)\n";
    }
    // --- the totem's level and the owner's hit ------------------------------------------------------------
    {
        // Three levels above the totem: 94 - 11 = 83 % to hit.
        Fixture f(set,catalog,{{2.f,0.f},{3.f,1.f},{4.f,-1.f},{2.f,2.f},{5.f,0.f}},kFrontLeft,83);
        unsigned landed=0,missed=0;
        for(unsigned round=0;round<8;++round) {
            f.mustCast(58734);f.events();f.tick(21000);
            for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==58735)
                (localOutcomeNullifiesDamage(e.outcome)?missed:landed)+=1;
        }
        assert(landed+missed==400&&missed>35&&missed<105);
        std::cout<<"PASS hit roll: against creatures three levels above the totem "<<missed<<" of 400 miss (17 % expected)\n";
    }
    // --- Earthbind: the first pulse at 100 ms, the snare, the refresh ----------------------------------------
    {
        Fixture f(set,catalog,{{6.f,0.f},{10.3f,0.f},{10.6f,0.f}},kFrontRight);
        f.mustCast(kEarthbind);
        const auto totemGuid=f.totem()->guid;
        assert(!f.snare(10,kEarthbindPulse));
        f.tick(250);
        const auto* s=f.snare(10,kEarthbindPulse);
        assert(s&&s->percent==50&&s->remainingMs==5000&&s->casterGuid==1&&f.snare(11,kEarthbindPulse)&&!f.snare(12,kEarthbindPulse));
        assert(f.threat(10,totemGuid)&&f.npc(10).targetGuid==totemGuid);
        f.tick(2750); // 3000 ms: 2750 of the snare's 5000 gone
        assert(f.snare(10,kEarthbindPulse)->remainingMs==2250);
        f.tick(250);  // the second pulse (at 3100 ms, in this update) refreshes it
        assert(f.snare(10,kEarthbindPulse)->remainingMs==5000);
        unsigned pulses=2;
        for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::SpellCast&&e.spell==kEarthbindPulse)assert(e.source==totemGuid);
        for(unsigned ms=3250;ms<45000;ms+=250){f.tick(250);for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::SpellCast&&e.spell==kEarthbindPulse)++pulses;}
        assert(!f.totem()&&pulses==15);
        // The last pulse's snare outlives the totem.
        assert(f.snare(10,kEarthbindPulse)&&f.snare(10,kEarthbindPulse)->remainingMs>0);
        std::cout<<"PASS Earthbind Totem: its first pulse 100 ms after the summon, a 50 % snare for 5 s on the creatures "
                   "within 10 yd plus their reach, renewed every 3 s - fifteen pulses in 45 s - the last one outliving the totem\n";
    }
    // --- creatures fight the totem; the kill and its rewards ---------------------------------------------------
    {
        Fixture f(set,catalog,{{1.5f,0.f}},kFrontLeft,80,false);
        f.c->npcs[0].damage=10;
        f.mustCast(58734);
        const auto totemGuid=f.totem()->guid;
        f.tick(2000);
        assert(f.npc(10).targetGuid==totemGuid);
        bool killed=false;
        for(unsigned ms=0;ms<10000&&!killed;ms+=250){f.tick(250);for(const auto& e:f.events())if(e.target==totemGuid&&e.kind==LocalCombatEventKind::NpcMelee&&e.killed)killed=true;}
        assert(killed&&!f.totem());
        std::cout<<"PASS the creature takes the totem as its victim and kills it; the totem goes with its pulses\n";
    }
    {
        // A creature only a totem damaged dies without rewards; one the shaman
        // struck too credits the shaman's quest.
        for(const bool struck:{false,true}) {
            Fixture f(set,catalog,{{2.f,0.f}},kFrontLeft);
            auto npcs=f.game.npcs();npcs[0].health=npcs[0].maxHealth=700;f.game.setRemoteNpcs(npcs);f.tick(10);
            if(struck)f.mustCast(kInstantHit,10);
            f.mustCast(58734);
            for(unsigned ms=0;ms<21000&&!f.npc(10).dead;ms+=250)f.tick(250);
            assert(f.npc(10).dead);
            assert(f.p.quests[0].progress[0]==(struck?1:0));
        }
        std::cout<<"PASS kill credit: a creature killed by the totem alone rewards nobody (no player damage), one the shaman "
                   "also struck gives the shaman its quest credit\n";
    }
    // --- Healing Stream: the dummy's value, the heal's 0.0827 through the owner ------------------------------
    {
        Fixture f(set,catalog,{},kFrontLeft);
        f.p.health=100;
        f.mustCast(58757);
        f.events();f.tick(2000);
        uint32_t healed=0;
        for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::DirectHeal&&e.spell==52042){assert(e.source==f.totem()->guid&&e.target==1);healed=e.attempted;}
        assert(healed==25);
        Fixture g(set,catalog,{},kFrontLeft);g.p.health=100;g.p.equipment[15]=kStaff;
        g.mustCast(58757);g.events();g.tick(2000);
        for(const auto& e:g.events())if(e.kind==LocalCombatEventKind::DirectHeal&&e.spell==52042)healed=e.attempted;
        assert(healed==25+uint32_t(893.f*.0827f));
        std::cout<<"PASS Healing Stream Totem IX: every 2 s its dummy heals the owner for 25, and 52042 adds 0.0827 of "
                   "the owner's 893 healing power (98)\n";
    }
    // --- 3.89 Tremor and Cleansing: the pulses at the owner ------------------------------------------------
    {
        Fixture f(set,catalog,{},kFrontLeft);
        const auto totemOf=[&](uint32_t entry)->uint64_t{for(const auto& t:f.game.pets())if(t.kind==LocalPetKind::Totem&&t.entry==entry)return t.guid;return 0;};
        f.mustCast(kTremor);
        const auto tremor=totemOf(5913);assert(tremor);
        f.events();
        const auto pulses=[&](uint32_t spell,uint64_t source,uint64_t target){
            unsigned count=0;
            for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::SpellCast&&e.spell==spell){assert(e.source==source&&e.target==target);++count;}
            return count;
        };
        f.tick(250);assert(pulses(kTremorPulse,tremor,0)==1);
        f.tick(2750);assert(pulses(kTremorPulse,tremor,0)==0);
        f.tick(250);assert(pulses(kTremorPulse,tremor,0)==1);
        f.mustCast(kCleansing);
        const auto cleansing=totemOf(5924);assert(cleansing&&cleansing!=tremor);
        f.events();f.tick(2750);
        for(const auto& e:f.events())assert(e.spell!=kCleansingPulse&&e.spell!=kCleansingEffect);
        f.tick(250);
        unsigned pulse=0,effect=0;
        for(const auto& e:f.events()) {
            if(e.kind!=LocalCombatEventKind::SpellCast)continue;
            if(e.spell==kCleansingPulse){assert(e.source==cleansing&&!e.target);++pulse;}
            if(e.spell==kCleansingEffect){assert(e.source==cleansing&&e.target==1);++effect;}
        }
        assert(pulse==1&&effect==1);
        std::cout<<"PASS Tremor Totem pulses 100 ms after its summon and every 3 s; Cleansing Totem every 3 s, casting 52025 "
                   "at its owner\n";
    }
    std::cout<<"All pulse totem tests passed\n";
}
