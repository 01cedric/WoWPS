// 4.1897 a worn weapon's ITEM_SPELLTRIGGER_CHANCE_ON_HIT spell through the real swing path against a creature
// (Player::CastItemCombatSpell: GetPPMProcChance over the weapon's attack time, cast triggered at the struck unit), with
// the client's own decoded spell: Shadowfang-class Puncture Armor 11791 from item 9485 (3.0 PPM, 1.6 s) - a flat
// SPELL_AURA_MOD_RESISTANCE on armor (misc 1) that Creature::UpdateArmor adds to UNIT_MOD_ARMOR's TOTAL_VALUE.
// Also the decoder's admission of MOD_STAT debuffs (Decayed Strength 13528) and melee-class strikes (Wound 13486).
#include "local_group_rewards_fixture.hpp"
#include "game/local_class_pools.hpp"
#include "game/local_melee.hpp"
#include "game/local_spell_import.hpp"
#include "game/local_scripted_absorb.hpp"
#include "game/local_stat_auras.hpp"
#include "game/local_item_equip_spells.hpp"
#include "game/local_item_use_spells.hpp"
#include "game/local_party.hpp"
#include "game/local_transform.hpp"
#include "game/local_ward_reflection.hpp"
#include "game/local_spell_amount.hpp"
#include "game/local_item_random_casts.hpp"
#include "game/local_server_spells.hpp"
#include "game/local_aura_presentation.hpp"
#include "game/local_human_ratings.hpp"
#include "game/local_unit_movement_speeds.hpp"
#include "game/local_forms.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <map>
#include <set>
#include <tuple>
using namespace wowee;
using namespace wowee::game;

int main(int argc,char** argv) {
    assert(argc==2);
    std::map<std::string,pipeline::DBCFile> tables;
    for(const auto* name:{"Spell","SpellRange","SpellCastTimes","SpellDuration","SpellIcon","SkillLineAbility","SkillLine","Talent","TalentTab","SpellRuneCost","SpellRadius","SummonProperties"}) {
        std::ifstream file(std::filesystem::path(argv[1])/(std::string(name)+".dbc"),std::ios::binary);
        std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file),{}};assert(tables[name].load(bytes));
    }
    auto t=[&](const char* name){return &tables.at(name);};
    auto imported=importClientStarterSpells(t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),
        t("SpellIcon"),t("SkillLineAbility"),t("SkillLine"),t("Talent"),t("SpellRuneCost"),t("SpellRadius"),t("SummonProperties"));
    const auto find=[&](uint32_t id)->const LocalSpellDefinition*{for(const auto& d:imported.spells)if(d.id==id&&!d.npcOnly)return &d;return nullptr;};
    std::cout<<std::unitbuf;
    const auto* puncture=find(11791);
    assert(puncture&&puncture->unsupportedReason.empty()&&puncture->triggeredOnly);
    assert(puncture->debuffResistance==-100&&puncture->debuffResistanceMask==1);
    const auto* decayed=find(13528);
    assert(decayed&&decayed->unsupportedReason.empty()&&decayed->debuffStatFlat==-10);
    const auto* wound=find(13486);
    assert(wound&&wound->unsupportedReason.empty()&&wound->sourceDamageClass==2&&wound->damage);
    std::cout<<"PASS decoder: Puncture Armor's flat armor -100, Decayed Strength's MOD_STAT -10, Wound's melee-class strike admitted\n";
    // 4.1898 the equip procs 71871 / 71873's Blessing of Light (71870 / 71872): MOD_HEALING +300 / +340 at the paladin.
    for(const auto [id,amount]:{std::pair<uint32_t,int32_t>{71870,300},{71872,340}}) {
        const auto* blessing=find(id);
        assert(blessing&&blessing->unsupportedReason.empty()&&blessing->buffHealingTakenFlat==amount&&blessing->buffHealingTakenFlatMask==127);
        assert(!blessing->healRaidTarget&&blessing->durationMs==10000);
    }
    std::cout<<"PASS decoder: Blessing of Light's +300 / +340 healing taken at the holder for 10 s\n";
    // P13 Overpower Bonus 37528 -> Overpower 37529: +100 attack power for 5 s whose one charge the next melee ability
    // spends (the generated SpellProcEntry: DBC ProcFlags 0x10, every type, phase HIT).
    {
        const auto* bonus=find(37528);const auto* child=find(37529);
        assert(bonus&&bonus->unsupportedReason.empty()&&bonus->itemProcSpell==37529&&bonus->itemProcFlags==0x10u);
        assert(child&&child->unsupportedReason.empty()&&child->buffAttackPower==100&&child->buffRangedAttackPower==100&&child->durationMs==5000);
        assert(child->itemBuffCharges==1&&child->proc.effect==LocalProcEffect::ConsumeOwnerAuraCharge&&child->proc.flags==0x10u);
    }
    // P13 the rogue finisher sets: Finisher Combo 37168 -> Seal Fate 14189 (+1), the T10 4P 70803 -> Mayhem 70802 (+3):
    // SPELLFAMILY_GENERIC ADD_COMBO_POINTS alone, added at the finisher's target (localItemProcComboShape).
    for(const auto [parent,childId,points]:{std::tuple<uint32_t,uint32_t,uint8_t>{37168,14189,1},{70803,70802,3}}) {
        const auto* bonus=find(parent);const auto* child=find(childId);
        assert(bonus&&bonus->unsupportedReason.empty()&&bonus->itemProcSpell==childId);
        assert(child&&child->unsupportedReason.empty()&&child->comboGain==points&&localItemProcComboShape(*child)&&!child->damage);
    }
    std::cout<<"PASS decoder: Overpower Bonus' charged +100 attack power, the finisher sets' combo points (Seal Fate +1, Mayhem +3)\n";
    // P13 the threat drops around the user: Spell::EffectThreat on every enemy within 10 yd (TARGET_SRC_CASTER /
    // TARGET_UNIT_SRC_AREA_ENEMY), the base points + 1, nothing else.
    for(const auto [id,amount]:{std::pair<uint32_t,int32_t>{32599,-720},{32641,-473},{35352,-901},{25892,-650},{33486,-1075}}) {
        const auto* soothe=find(id);
        assert(soothe&&soothe->unsupportedReason.empty()&&soothe->threatEffect&&soothe->threatAmount==amount&&soothe->areaKind==1);
        assert(!soothe->areaAtTarget&&soothe->areaRadius>0.f&&localItemHostileShape(*soothe));
    }
    // P13 the TRANSFORMs of MiscValue 0 that HandleAuraTransform resolves by spell id.
    {
        const auto* orb=find(16739);const auto* murloc=find(42365);
        assert(orb&&orb->unsupportedReason.empty()&&orb->buffTransformEntry==16739&&orb->durationMs==300000);
        assert(murloc&&murloc->unsupportedReason.empty()&&murloc->buffTransformEntry==42365);
        assert(localCoreTransformDisplay(16739,1,0)==10137&&localCoreTransformDisplay(16739,1,1)==10138);   // a human: the Horde look
        assert(localCoreTransformDisplay(16739,10,0)==17829&&localCoreTransformDisplay(16739,4,1)==10144);
        assert(localCoreTransformDisplay(42365,2,1)==21723&&localCoreTransformDisplay(1,1,0)==0);
        LocalStatAura fresh{};localAssignTransformDisplay(fresh,*orb,nullptr,1,7);assert(fresh.transformDisplayId==10149); // a gnome woman
        LocalStatAura costume{};localAssignTransformDisplay(costume,*murloc,nullptr,0,3);assert(costume.transformDisplayId==21723);
    }
    std::cout<<"PASS decoder: Soothe / Grace of Earth / Heart's Mystique threat drops around the user, Orb of Deception's race models and the Murloc Costume\n";
    // P13 Burst of Knowledge 15646: MOD_POWER_COST_SCHOOL -100 on the magic schools for 10 s (Unit's
    // UNIT_FIELD_POWER_COST_MODIFIER, read by the cost of every spell of those schools while it holds).
    {
        const auto* burst=find(15646);
        assert(burst&&burst->unsupportedReason.empty()&&burst->durationMs==10000&&localItemBuffShape(*burst));
        assert(burst->preparationPowerCostFlat[0]==0&&burst->preparationPowerCostFlat[2]==-100&&burst->preparationPowerCostFlat[6]==-100);
    }
    // P13 Enlarge 8212 (Elixir of Giant Growth's): +8 strength and MOD_SCALE_2 +30 % for 20 min; its EffectTriggerSpell
    // names the recipe 8240 (a CREATE_ITEM), which neither aura reads.
    {
        const auto* enlarge=find(8212);
        assert(enlarge&&enlarge->unsupportedReason.empty()&&enlarge->buffScalePct==30&&enlarge->buffStats[0]==8&&enlarge->durationMs==1200000);
    }
    std::cout<<"PASS decoder: Burst of Knowledge's -100 magic school cost, Enlarge's +30 % scale and +8 strength\n";
    // P13 Blinding Light 23733: two MOD_RATING effects of other ratings - 330 spell haste (CR 19) and 250 melee haste (CR 17), 20 s.
    {
        const auto* light=find(23733);
        assert(light&&light->unsupportedReason.empty()&&light->durationMs==20000);
        assert(light->buffRatingMask==(1u<<19)&&light->buffRating==330&&light->buffRating2Mask==(1u<<17)&&light->buffRating2==250);
    }
    // P13 Damage Absorb 25750: a physical absorb of -1 + 1d303 for 15 s - the realm's deterministic midpoint, 151.
    {
        const auto* absorb=find(25750);
        assert(absorb&&absorb->unsupportedReason.empty()&&absorb->buffAbsorb==151&&absorb->absorbSchoolMask==1&&absorb->durationMs==15000);
    }
    std::cout<<"PASS decoder: Blinding Light's two haste ratings, Damage Absorb's rolled physical shield\n";
    // P13 Nature Aligned 23734: +250 spell damage and healing on the magic schools, +20 % their mana cost, 20 s.
    {
        const auto* aligned=find(23734);
        assert(aligned&&aligned->unsupportedReason.empty()&&aligned->durationMs==20000&&localItemBuffShape(*aligned));
        assert(aligned->preparationPowerCostPct[0]==0&&aligned->preparationPowerCostPct[3]==20&&aligned->buffSpellHealing==250);
    }
    // P13 Gift of Stone 16470: +1000 armor and MOD_PACIFY_SILENCE at the user for 10 s (pacify-silence state 2).
    {
        const auto* stone=find(16470);
        assert(stone&&stone->unsupportedReason.empty()&&stone->buffArmor==1000&&stone->buffPacify==2&&stone->durationMs==10000);
    }
    std::cout<<"PASS decoder: Nature Aligned's spell power and +20 % magic cost, Gift of Stone's armor and pacify-silence\n";
    // P13 the disguise items' on-use spells (kLocalItemDisguiseSpells): FORCE_REACTION held as the character's own self aura
    // (localPlayerForcedRank) - Sunfury Disguise 34603 (Sunfury 968 at 3, the transform 18850, 10 min), Brain Damage 35409
    // (faction 1013 at 2 beside its MOD_INVISIBILITY_DETECT, 1 min).
    {
        const auto* sunfury=find(34603);const auto* brain=find(35409);
        assert(sunfury&&sunfury->unsupportedReason.empty()&&sunfury->areaAuraSpell&&sunfury->durationMs==600000);
        assert(sunfury->npcForcedReactionCount==1&&sunfury->npcForcedReactions[0].faction==968&&sunfury->npcForcedReactions[0].rank==4);
        assert(sunfury->buffTransformEntry==18850);
        assert(brain&&brain->unsupportedReason.empty()&&brain->areaAuraSpell&&brain->durationMs==60000);
        assert(brain->npcForcedReactionCount==1&&brain->npcForcedReactions[0].faction==1013&&brain->npcForcedReactions[0].rank==3);
    }
    std::cout<<"PASS decoder: Sunfury Disguise and Brain Damage hold their forced reactions as the character's own aura\n";
    // P13 the toys' endless self auras held until cancelled: Feet of Flame 45416, Fire Dancing 45418, Doomsday Messenger 74491
    // (an unscripted SPELL_AURA_DUMMY of SpellDuration -1) and Sense Demons 47524 (TRACK_CREATURES demons).
    for(const uint32_t id:{45416u,45418u,74491u,47524u}) {
        const auto* toy=find(id);
        assert(toy&&toy->unsupportedReason.empty()&&toy->indefiniteDuration&&!toy->durationMs&&localItemBuffShape(*toy));
        assert(id==47524u?toy->trackCreatureMask==(1u<<2):toy->buffInertDummy);
    }
    std::cout<<"PASS decoder: the endless toy auras (Feet of Flame, Fire Dancing, Doomsday Messenger) and Sense Demons' demon tracking\n";
    // P13 SPELL_EFFECT_SUMMON_CHANGE_ITEM: Call Anathema 23041 turns the worn Benediction 18608 into Anathema 18609 after its
    // cast, in the same slot, its enchantment kept (Spell::EffectSummonChangeItem); the other three of the shape decode alike.
    {
        for(const auto [id,into]:{std::pair<uint32_t,uint32_t>{23041,18609},{23042,18608},{21180,17223},{21181,17074}}) {
            const auto* change=find(id);
            assert(change&&change->unsupportedReason.empty()&&change->itemChangeTo==into&&localItemOnUseShape(*change));
        }
        const auto* call=find(23041);
        auto c13=rewardContent();c13->spells.push_back(*call);
        std::sort(c13->spells.begin(),c13->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto [id,name]:{std::pair<uint32_t,const char*>{18608,"Benediction"},{18609,"Anathema"}}) {
            LocalItemDefinition staff;staff.id=id;staff.name=name;staff.inventoryType=17;staff.stack=1;c13->items.push_back(staff);
        }
        std::sort(c13->items.begin(),c13->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c13);
        auto pr=rewardPlayer(31);pr.classId=5;pr.race=1;pr.level=60;pr.resourceType=LocalResourceType::Mana;pr.mana=pr.maxMana=10000;
        pr.health=pr.maxHealth=10000;pr.inventory={{18608,1}};pr.inventory[0].instance.permanentEnchantId=2504;
        const auto mainHand=localEquipmentIndex(LocalEquipmentSlot::MainHand);pr.equipment[mainHand]=18608;
        std::string msg;
        if(!g.execute(pr,{LocalAction::UseItem,0,18608},{&pr},msg)){std::cerr<<"change: "<<msg<<"\n";std::abort();}
        for(int i=0;i<200&&pr.castingSpellId;++i)g.tick(.05f,{&pr});
        assert(pr.equipment[mainHand]==18609&&pr.inventory.size()==1&&pr.inventory[0].itemId==18609&&pr.inventory[0].instance.permanentEnchantId==2504);
        // In the bags it changes there; the item's 30 min cooldown refuses an immediate second use of the same spell.
        assert(!g.execute(pr,{LocalAction::UseItem,0,18609},{&pr},msg));
    }
    std::cout<<"PASS item change: Call Anathema turned the worn Benediction into Anathema in its slot, enchantment kept\n";
    // P13 Luffa 23595 (spell_item_luffa): the worn trinket removes the user's harmful bleeds of a caster at most level 60 -
    // a Black Ravager's (628) Rend 13443 here; with nothing such it is SPELL_FAILED_NOTHING_TO_DISPEL.
    {
        const auto* luffa=find(23595);
        assert(luffa&&luffa->unsupportedReason.empty()&&luffa->itemBleedCleanseMaxLevel==60&&localItemOnUseShape(*luffa));
        const LocalSpellDefinition* rend=nullptr;for(const auto& d:imported.spells)if(d.id==13443&&d.npcOnly)rend=&d;
        assert(rend&&rend->periodicDamage);
        auto c14=rewardContent();c14->spells.push_back(*luffa);c14->spells.push_back(*rend);
        std::sort(c14->spells.begin(),c14->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition trinket;trinket.id=19141;trinket.name="Luffa";trinket.inventoryType=12;trinket.stack=1;c14->items.push_back(trinket);
        std::sort(c14->items.begin(),c14->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        c14->npcs[0].id=628;c14->npcs[0].level=20;c14->npcs[0].health=1000000;c14->npcs[0].damage=1;
        LocalGameplay g;g.seedGameObjectRandom(11);
        auto pl=rewardPlayer(32);pl.level=20;pl.health=pl.maxHealth=10000000;pl.x=10;
        pl.inventory={{19141,1}};
        for(size_t slot=0;slot<pl.equipment.size();++slot)if(localEquipmentFits(12,0,slot)){pl.equipment[slot]=19141;break;}
        LocalRealmNpc m=rewardNpc();m.entry=628;m.level=20;m.health=m.maxHealth=1000000;m.targetGuid=pl.guid;m.threat[0]={pl.guid,1000000};
        m.attackTimer=0.f;m.spawnId=20;m.guid=0xf130000000000000ULL|m.spawnId;
        c14->spawns.push_back({m.spawnId,m.entry,m.mapId,m.x,m.y,m.z,m.orientation});
        g.useContent(c14);g.tick(0,{&pl});g.setRemoteNpcs({m});
        std::string msg;
        assert(!g.execute(pl,{LocalAction::UseItem,0,19141},{&pl},msg)&&msg=="Nothing to dispel");
        const auto ticks=[&]{unsigned k=0;for(const auto& e:g.combatEvents())if(e.spell==13443&&e.kind==LocalCombatEventKind::PeriodicDamage&&e.target==pl.guid)++k;return k;};
        for(unsigned i=0;i<240&&!ticks();++i){pl.health=pl.maxHealth;g.tick(.25f,{&pl});}
        assert(ticks()>=1);
        if(!g.execute(pl,{LocalAction::UseItem,0,19141},{&pl},msg)){std::cerr<<"luffa: "<<msg<<"\n";std::abort();}
        // the old Rend is gone: any Rend the next update shows is a fresh one the creature cast since (near its full 15 s)
        bool heldBefore=false;for(const auto& h:pl.harmfulAuras)if(h.spellId==13443&&h.remainingMs<14000)heldBefore=true;
        assert(heldBefore);
        g.tick(.25f,{&pl});
        for(const auto& h:pl.harmfulAuras)assert(h.spellId!=13443||h.remainingMs>=14500);
        assert(!g.execute(pl,{LocalAction::UseItem,0,19141},{&pl},msg)); // 3 min cooldown (or nothing to dispel)
    }
    std::cout<<"PASS Luffa: the worn trinket removed the Black Ravager's Rend from its user\n";
    // P13 a key's OPEN_LOCK at TARGET_GAMEOBJECT_TARGET (Opening 3366, Unlocking 10738, Flames of Retribution 12534): the
    // Dull Iron Key 3467 (charges -1) aimed at a chest whose lock names it - after the 5 s cast the chest's use (its loot)
    // and the key spent; with no object the key opens near, SPELL_FAILED_BAD_TARGETS.
    {
        for(const uint32_t id:{3366u,10738u,12534u}) {
            const auto* key=find(id);
            assert(key&&key->unsupportedReason.empty()&&key->itemOpenLockObject&&localItemOnUseShape(*key));
        }
        const auto* opening=find(3366);assert(opening->castTimeMs==5000);
        const auto* row=std::find_if(std::begin(kLocalItemUseSpells),std::end(kLocalItemUseSpells),[](const auto& r){return r.item==3467;});
        assert(row!=std::end(kLocalItemUseSpells)&&row->spell==3366&&row->charges==-1);
        auto c=rewardContent();c->spells.push_back(*opening);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {LocalItemDefinition it;it.id=3467;it.name="Dull Iron Key";it.stack=1;c->items.push_back(it);}
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameObject o;o.id=900021;o.entry=o.id;o.mapId=0;o.name="Locked chest";o.kind=LocalGameObjectKind::Chest;o.catalogObject=true;o.x=2;
        o.keyItemId=3467;o.lootTable={LocalGameObjectLootRow{117,100,0,1,1,false}};c->gameObjects.push_back(o);
        LocalGameplay g;g.useContent(c);
        auto u=rewardPlayer(76);u.level=20;u.health=u.maxHealth=5000;u.inventory={{3467,1}};
        const std::vector<LocalRealmPlayer*> all{&u};
        g.tick(0,all);
        const auto held=[&](uint32_t id){uint32_t n=0;for(const auto& s:u.inventory)if(s.itemId==id)n+=s.count;return n;};
        std::string msg;
        u.x=40;assert(!g.execute(u,{LocalAction::UseItem,0,3467},all,msg)&&msg=="Nothing here opens with that");
        u.x=0;
        if(!g.execute(u,{LocalAction::UseItem,localGameObjectGuid(900021),3467},all,msg)){std::cerr<<"key: "<<msg<<"\n";std::abort();}
        assert(u.castingSpellId==3366&&held(3467)==1);
        for(int i=0;i<30&&u.castingSpellId;++i)g.tick(.25f,all);
        assert(!u.castingSpellId&&held(117)==1&&held(3467)==0);
    }
    std::cout<<"PASS key OPEN_LOCK: the Dull Iron Key opened its chest after the 5 s cast and was spent\n";
    // P13 the Eternal Belt Buckle 41611's 55655 (SPELL_EFFECT_ENCHANT_ITEM_PRISMATIC 3729) at a worn belt without sockets: after the
    // 4 s cast PRISMATIC_ENCHANTMENT_SLOT is set and the buckle spent; a second buckle is SPELL_FAILED_MAX_SOCKETS; the belt's first
    // socket without a colour then takes a red gem (HandleSocketOpcode's firstPrismatic), not a meta one.
    {
        const auto* buckle=find(55655);
        assert(buckle&&buckle->unsupportedReason.empty()&&buckle->itemPrismaticEnchant==kLocalPrismaticSocketEnchant&&localItemOnUseShape(*buckle)&&buckle->castTimeMs==4000);
        auto c=rewardContent();c->spells.push_back(*buckle);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto [id,name,type,stack]:{std::tuple<uint32_t,const char*,uint32_t,uint16_t>{41,"Test belt",6,1},{41611,"Eternal Belt Buckle",0,20},{23094,"Teardrop Blood Garnet",0,20}}) {
            LocalItemDefinition it;it.id=id;it.name=name;it.inventoryType=type;it.stack=stack;c->items.push_back(it);
        }
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        assert(localMeleeItem(41)&&localMeleeItem(41)->inventoryType==6&&!localItemSockets(41)&&localGem(23094)&&localGem(23094)->color!=1);
        LocalGameplay g;g.useContent(c);
        auto u=rewardPlayer(77);u.level=80;u.health=u.maxHealth=5000;u.inventory={{41,1},{41611,2},{23094,1}};
        const auto waist=localEquipmentIndex(LocalEquipmentSlot::Waist);u.equipment[waist]=41;
        const std::vector<LocalRealmPlayer*> all{&u};
        g.tick(0,all);
        std::string msg;
        assert(!g.execute(u,{LocalAction::SocketGems,0,uint32_t(waist),23094,0,0},all,msg)&&msg=="That item has no sockets");
        if(!g.execute(u,{LocalAction::UseItem,0,41611,uint32_t(waist+1)},all,msg)){std::cerr<<"buckle: "<<msg<<"\n";std::abort();}
        for(int i=0;i<30&&u.castingSpellId;++i)g.tick(.25f,all);
        const auto belt=[&]()->const LocalItemStack&{for(const auto& s:u.inventory)if(s.itemId==41)return s;std::abort();};
        assert(belt().instance.prismaticEnchantId==3729);
        unsigned buckles=0;for(const auto& s:u.inventory)if(s.itemId==41611)buckles+=s.count;
        assert(buckles==1);
        assert(!g.execute(u,{LocalAction::UseItem,0,41611,uint32_t(waist+1)},all,msg)&&msg=="That item already has the maximum number of sockets");
        if(!g.execute(u,{LocalAction::SocketGems,0,uint32_t(waist),23094,0,0},all,msg)){std::cerr<<"prismatic socket: "<<msg<<"\n";std::abort();}
        assert(belt().instance.socketEnchantIds[0]==localGem(23094)->enchant);
        assert(!g.execute(u,{LocalAction::SocketGems,0,uint32_t(waist),0,23094,0},all,msg)); // only the first colourless socket
    }
    std::cout<<"PASS Eternal Belt Buckle: the belt gained its prismatic socket and took a red gem in it\n";
    // P13 the wrapping papers (ITEM_FLAG_IS_WRAPPER; Wrapping Paper - Dummy Spell 68417 has no handler): CMSG_WRAP_ITEM turns the
    // item into the paper's gift (5042 -> 5043) keeping its own entry, flags and instance (character_gifts, ITEM_FIELD_GIFTCREATOR);
    // a gift is not wrapped again; opening it (HandleOpenItemOpcode) gives the item back as it was.
    {
        const auto* paperSpell=find(68417);
        assert(paperSpell&&paperSpell->unsupportedReason.empty()&&paperSpell->itemRuntimeUse&&localItemOnUseShape(*paperSpell));
        auto c=rewardContent();c->spells.push_back(*paperSpell);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto [id,name,flags,stack]:{std::tuple<uint32_t,const char*,uint32_t,uint16_t>{41,"Test belt",0,1},{5042,"Red Ribboned Wrapping Paper",0x200,10},
                                               {5043,"Red Ribboned Gift",0,1},{118,"Stackable",0,20}}) {
            LocalItemDefinition it;it.id=id;it.name=name;it.sourceItemFlags=flags;it.stack=stack;if(id==41)it.inventoryType=6;c->items.push_back(it);
        }
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c);
        auto u=rewardPlayer(78);u.level=20;u.health=u.maxHealth=5000;u.inventory={{41,1},{5042,3},{118,5}};
        u.inventory[0].instance.permanentEnchantId=2504;u.inventory[0].instance.instanceFlags=0x10;
        const auto before=u.inventory[0].instance;
        const std::vector<LocalRealmPlayer*> all{&u};
        g.tick(0,all);
        std::string msg;
        const auto held=[&](uint32_t id){uint32_t n=0;for(const auto& s:u.inventory)if(s.itemId==id)n+=s.count;return n;};
        assert(!g.execute(u,{LocalAction::UseItem,0,5042},all,msg)&&msg=="Choose an item to wrap"&&held(5042)==3);
        assert(!g.execute(u,{LocalAction::WrapItem,0,5042,118},all,msg)&&msg=="Stackable items can't be wrapped");
        if(!g.execute(u,{LocalAction::UseItem,0,5042,41},all,msg)){std::cerr<<"wrap: "<<msg<<"\n";std::abort();}
        assert(held(41)==0&&held(5043)==1&&held(5042)==2);
        for(const auto& s:u.inventory)if(s.itemId==5043)
            assert(s.instance.giftEntry==41&&s.instance.giftFlags==0x10&&s.instance.giftCreator==u.guid&&s.instance.instanceFlags==0x8&&s.instance.permanentEnchantId==2504);
        assert(!g.execute(u,{LocalAction::WrapItem,0,5042,5043},all,msg)&&msg=="Wrapped items can't be wrapped");
        if(!g.execute(u,{LocalAction::UseItem,0,5043},all,msg)){std::cerr<<"unwrap: "<<msg<<"\n";std::abort();}
        assert(held(5043)==0&&held(41)==1);
        for(const auto& s:u.inventory)if(s.itemId==41)assert(s.instance==before);
    }
    std::cout<<"PASS wrapping paper: the belt wrapped into the Red Ribboned Gift and opened back, its enchantment kept\n";
    // P13 the on-use passive auras (itemPassiveUse): the Demon Stalker Pendant 28043's Increased Block 10 13675 (MOD_RATING block
    // +10) and the Frostfire Circlet 43777's Increase Spell Dam 87 52849 (+87 spell damage and healing) last while the item is
    // worn and through death; the Glyph of the Penguin 39302's 52648 is an endless inert dummy the sheep's model reads.
    {
        const auto* block=find(13675);const auto* power=find(52849);const auto* penguin=find(52648);
        assert(block&&block->unsupportedReason.empty()&&block->itemPassiveUse&&block->itemBoundAura&&block->indefiniteDuration&&!block->durationMs);
        assert(block->buffRating==10&&block->buffRatingMask==(1u<<4)&&localItemOnUseShape(*block)&&!block->passive);
        assert(power&&power->unsupportedReason.empty()&&power->itemPassiveUse&&power->itemBoundAura&&power->buffSpellDamage==87&&
               power->buffSpellDamageMask==126&&power->buffSpellHealing==87&&localItemOnUseShape(*power));
        assert(penguin&&penguin->unsupportedReason.empty()&&penguin->itemPassiveUse&&!penguin->itemBoundAura&&penguin->indefiniteDuration&&
               penguin->buffInertDummy&&localItemOnUseShape(*penguin));
        auto c15=rewardContent();c15->spells.push_back(*block);c15->spells.push_back(*penguin);
        std::sort(c15->spells.begin(),c15->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition pendant;pendant.id=28043;pendant.name="Demon Stalker Pendant";pendant.inventoryType=2;pendant.stack=1;c15->items.push_back(pendant);
        LocalItemDefinition glyph;glyph.id=39302;glyph.name="Glyph of the Penguin";glyph.stack=20;c15->items.push_back(glyph);
        std::sort(c15->items.begin(),c15->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c15);
        auto pp=rewardPlayer(33);pp.classId=8;pp.race=1;pp.level=70;pp.health=pp.maxHealth=10000;pp.inventory={{28043,1},{39302,1}};
        const auto neck=localEquipmentIndex(LocalEquipmentSlot::Neck);pp.equipment[neck]=28043;
        const auto held=[&](uint32_t id){for(const auto& a:pp.statAuras)if(a.spellId==id&&a.remainingMs)return true;return false;};
        const auto glyphs=[&]{uint32_t k=0;for(const auto& st:pp.inventory)if(st.itemId==39302)k+=st.count;return k;};
        std::string msg;
        if(!g.execute(pp,{LocalAction::UseItem,0,28043},{&pp},msg)){std::cerr<<"pendant: "<<msg<<"\n";std::abort();}
        if(!g.execute(pp,{LocalAction::UseItem,0,39302},{&pp},msg)){std::cerr<<"glyph: "<<msg<<"\n";std::abort();}
        for(int i=0;i<40;++i)g.tick(.25f,{&pp});
        assert(held(13675)&&held(52648)&&!glyphs());
        pp.dead=true;pp.health=0;g.tick(.25f,{&pp}); // Unit::RemoveAllAurasOnDeath keeps the passive auras
        assert(held(13675)&&held(52648));
        pp.dead=false;pp.health=pp.maxHealth;
        pp.equipment[neck]=0;g.tick(.25f,{&pp}); // unequipped: RemoveAurasDueToItemSpell
        assert(!held(13675)&&held(52648));
    }
    std::cout<<"PASS on-use passive auras: the pendant's block rating held while worn and through death, the penguin glyph's aura held\n";
    // P13 the Springtime Stout's Weak Alcohol 42263: INEBRIATE 5 and TRIGGER_SPELL Flower Child 49818 (10 s, PERIODIC_TRIGGER_SPELL
    // every 709 ms) -> Summon Flowers 49798: a Wild Flower 27870 within 3 yd of the drinker for 1 min at each of the 14 ticks.
    {
        const auto* stout=find(42263);const auto* child=find(49818);const auto* flowers=find(49798);
        assert(stout&&stout->unsupportedReason.empty()&&stout->inebriate==5&&localItemOnUseShape(*stout));
        assert(std::find(stout->itemTriggerSpells.begin(),stout->itemTriggerSpells.end(),49818u)!=stout->itemTriggerSpells.end());
        assert(child&&child->unsupportedReason.empty()&&child->itemPeriodicTriggerSpell==49798u&&child->itemPeriodicTriggerMs==709u&&child->durationMs==10000u);
        assert(flowers&&flowers->unsupportedReason.empty()&&flowers->itemRandomSummonEntry==27870u&&flowers->itemRandomSummonMs==60000u&&
               flowers->itemRandomSummonRadius==3.f);
        auto c16=rewardContent();for(const auto* d:{stout,child,flowers})c16->spells.push_back(*d);
        std::sort(c16->spells.begin(),c16->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {auto def=c16->npcs[0];def.id=27870;def.name="Wild Flower";def.hostile=false;def.loot.clear();c16->npcs.push_back(def);}
        std::sort(c16->npcs.begin(),c16->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition brew;brew.id=37492;brew.name="Springtime Stout";brew.stack=20;c16->items.push_back(brew);
        std::sort(c16->items.begin(),c16->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c16);
        auto u=rewardPlayer(34);u.race=1;u.classId=1;u.level=60;u.health=u.maxHealth=5000;u.inventory={{37492,1}};
        const std::vector<LocalRealmPlayer*> all{&u};
        g.tick(0,all);
        std::string message;
        const auto count=[&]{unsigned k=0;for(const auto& n:g.npcs())if(n.entry==27870&&n.npcSummoner==u.guid&&!n.dead&&!n.npcUnsummoned&&!n.npcDespawned){
            {const float dx=n.x-u.x,dy=n.y-u.y;assert(dx*dx+dy*dy<=3.01f*3.01f);}++k;}return k;};
        if(!g.execute(u,{LocalAction::UseItem,0,37492},all,message)){std::cerr<<"springtime stout: "<<message<<"\n";std::abort();}
        assert(u.drunk>=5);
        for(int i=0;i<44;++i)g.tick(.25f,all);
        assert(count()==14);
        for(int i=0;i<4*62;++i)g.tick(.25f,all);
        assert(count()==0); // each flower's minute is over
    }
    std::cout<<"PASS Springtime Stout: Flower Child summoned 14 Wild Flowers around the drinker, each gone after its minute\n";
    // P13 Fresh Brewfest Hops 66052 / Fresh Dwarven Hops 66050 (spell_item_brewfest_hops): every 3 s the mounted holder
    // rides a Brewfest mount - an Alliance character the ram (the faction swap: the kodo), swift from a 100 % mount.
    {
        const auto* hops=find(66052);const auto* dwarven=find(66050);
        assert(hops&&hops->unsupportedReason.empty()&&hops->brewfestHops==1&&localItemBuffShape(*hops));
        assert(dwarven&&dwarven->unsupportedReason.empty()&&dwarven->brewfestHops==2&&localItemBuffShape(*dwarven));
        auto c15=rewardContent();c15->spells.push_back(*hops);c15->spells.push_back(*dwarven);
        for(const auto [id,speed]:{std::pair<uint32_t,uint32_t>{458,60},{23228,100},{43899,60},{43900,100},{49378,60},{49379,100}}) {
            LocalSpellDefinition mount;mount.id=id;mount.name="Mount";mount.mountDisplayId=2404;mount.mountSpeedPercent=speed;c15->spells.push_back(mount);
        }
        std::sort(c15->spells.begin(),c15->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c15);
        auto pr=rewardPlayer(33);pr.race=1;pr.level=60;pr.health=pr.maxHealth=10000;
        const auto hold=[&](uint32_t spell){pr.statAuras.clear();LocalStatAura a;a.spellId=spell;a.remainingMs=3600000;a.mapId=pr.mapId;a.instanceId=pr.instanceId;pr.statAuras.push_back(a);};
        const auto wait=[&]{for(int i=0;i<13;++i)g.tick(.25f,{&pr});};
        hold(66052);g.tick(0,{&pr});wait();assert(!pr.mountSpellId); // not mounted: nothing
        pr.mountSpellId=458;wait();assert(pr.mountSpellId==43899);
        pr.mountSpellId=23228;wait();assert(pr.mountSpellId==43900);
        wait();assert(pr.mountSpellId==43900); // already on a Brewfest mount
        hold(66050);pr.mountSpellId=458;wait();assert(pr.mountSpellId==49378);
        pr.race=2;pr.mountSpellId=23228;wait();assert(pr.mountSpellId==43900); // a Horde character: the swap gives the ram
    }
    std::cout<<"PASS Brewfest hops: the mounted holder rides the Brewfest ram or kodo, swift from a swift mount, swapped by Dwarven Hops\n";
    // P13 Enamored Water Spirit 20503's Mana Spring Totem 24854: totem 15304 in the water slot for 24 s, whose creature spell
    // 24853 is APPLY_AREA_AURA_PARTY of PERIODIC_ENERGIZE 27 mana every 2 s (SpellDuration -1): the owner's subgroup within
    // 20 yd of the totem, each recipient's aura ticking from its own application; nothing for a raid member of another
    // subgroup, one out of range, or at full mana (an IsPermanent aura).
    {
        const auto* totem=find(24854);const auto* spring=find(24853);
        assert(totem&&totem->unsupportedReason.empty()&&totem->totemAuraSpell==24853u&&totem->totemSlot==3);
        assert(spring&&spring->unsupportedReason.empty()&&spring->areaAuraParty&&spring->areaAuraPeriodicMs==2000u&&
               spring->areaAuraTypes[0]==24&&spring->areaAuraAmounts[0]==27&&spring->areaAuraRadius==20.f);
        auto c17=rewardContent();c17->spells.push_back(*totem);c17->spells.push_back(*spring);
        std::sort(c17->spells.begin(),c17->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition spirit;spirit.id=20503;spirit.name="Enamored Water Spirit";spirit.inventoryType=12;spirit.stack=1;c17->items.push_back(spirit);
        std::sort(c17->items.begin(),c17->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c17);
        std::vector<LocalRealmPlayer> ps;
        for(const auto [guid,x]:std::initializer_list<std::pair<uint64_t,float>>{{41,0.f},{42,10.f},{43,60.f},{44,8.f}}) {
            auto m=rewardPlayer(guid);m.classId=8;m.race=1;m.level=60;m.x=x;m.resourceType=LocalResourceType::Mana;
            m.health=m.maxHealth=4000;m.maxMana=8000;m.mana=1000;ps.push_back(m);
        }
        ps[0].inventory={{20503,1}};
        for(size_t slot=0;slot<ps[0].equipment.size();++slot)if(localEquipmentFits(12,0,slot)){ps[0].equipment[slot]=20503;break;}
        const std::vector<LocalRealmPlayer*> all{&ps[0],&ps[1],&ps[2],&ps[3]};
        LocalParty raid;raid.id=1;raid.raid=true;raid.members={41,42,43,44};raid.subgroups={0,0,0,1};assert(g.setPartyMembership({raid}));
        g.tick(0,all);
        std::string msg;
        if(!g.execute(ps[0],{LocalAction::UseItem,0,20503},all,msg)){std::cerr<<"mana spring totem: "<<msg<<"\n";std::abort();}
        unsigned totems=0;for(const auto& v:g.pets())if(v.kind==LocalPetKind::Totem&&v.ownerGuid==41u&&v.entry==15304u)++totems;
        assert(totems==1);
        for(auto& p:ps)p.mana=1000;
        for(int i=0;i<4*25;++i)g.tick(.25f,all); // the totem's 24 s
        unsigned left=0;for(const auto& v:g.pets())if(v.kind==LocalPetKind::Totem&&v.ownerGuid==41u)++left;
        assert(!left);
        // the totem's first reconciliation lands within its first update; each 2 s tick gives 27: 11 or 12 ticks in 24 s.
        // (the out-of-range member and the other subgroup's show the regeneration alone)
        assert(ps[2].mana==ps[3].mana);
        for(size_t k:{0u,1u}){const auto gain=ps[k].mana-ps[2].mana;assert(gain>=27*11&&gain<=27*12&&gain%27==0);}
        // at full mana nothing is credited
        ps[0].cooldowns.clear();ps[0].categoryCooldowns.clear();ps[0].globalCooldownMs=0;ps[0].mana=ps[0].maxMana;
        if(!g.execute(ps[0],{LocalAction::UseItem,0,20503},all,msg)){std::cerr<<"mana spring totem again: "<<msg<<"\n";std::abort();}
        for(int i=0;i<4*5;++i)g.tick(.25f,all);
        assert(ps[0].mana==ps[0].maxMana);
    }
    std::cout<<"PASS Mana Spring Totem item: 27 mana every 2 s at the owner's subgroup within 20 yd for the totem's 24 s\n";
    // P13 the Draenic Pale Ale 37495's Weak Alcohol 42264: INEBRIATE 5 and TRIGGER_SPELL 50180 (spell_item_draenic_pale_ale):
    // 30 % of the drinks mount the drinker on the Pink Elekk 49908 for 30 s and bring 1-2 Parading Pink Elekks 27958 that
    // follow it, of its faction, immune to all, passive, gone after the spell's 30 s.
    {
        const auto* ale=find(42264);const auto* parade=find(50180);const auto* elekk=find(49908);
        assert(ale&&ale->unsupportedReason.empty()&&ale->inebriate==5&&localItemOnUseShape(*ale));
        assert(std::find(ale->itemTriggerSpells.begin(),ale->itemTriggerSpells.end(),50180u)!=ale->itemTriggerSpells.end());
        assert(parade&&parade->unsupportedReason.empty()&&parade->paleAleElekkEntry==27958u&&parade->paleAleElekkMin==1&&parade->paleAleElekkMax==2&&
               parade->paleAleElekkRadius==3.f&&parade->paleAleMountSpell==49908u&&parade->durationMs==30000u);
        assert(elekk&&elekk->unsupportedReason.empty()&&elekk->mountDisplayId&&!elekk->mountSpeedPercent&&elekk->durationMs==30000u);
        auto c18=rewardContent();for(const auto* d:{ale,parade,elekk})c18->spells.push_back(*d);
        std::sort(c18->spells.begin(),c18->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {auto def=c18->npcs[0];def.id=27958;def.name="Parading Pink Elekk";def.hostile=false;def.loot.clear();c18->npcs.push_back(def);}
        std::sort(c18->npcs.begin(),c18->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition brew;brew.id=37495;brew.name="Draenic Pale Ale";brew.stack=50;c18->items.push_back(brew);
        std::sort(c18->items.begin(),c18->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c18);
        auto u=rewardPlayer(51);u.race=1;u.classId=1;u.level=60;u.health=u.maxHealth=5000;u.inventory={{37495,50}};
        const std::vector<LocalRealmPlayer*> all{&u};
        g.tick(0,all);
        const auto elekks=[&]{std::vector<const LocalRealmNpc*> v;for(const auto& n:g.npcs())if(n.entry==27958&&n.npcSummoner==u.guid&&!n.dead&&!n.npcUnsummoned&&!n.npcDespawned)v.push_back(&n);return v;};
        std::string message;unsigned drinks=0;
        while(elekks().empty()&&drinks<60) {
            u.cooldowns.clear();u.categoryCooldowns.clear();u.globalCooldownMs=0;u.drunk=0;
            if(!g.execute(u,{LocalAction::UseItem,0,37495},all,message)){std::cerr<<"draenic pale ale: "<<message<<"\n";std::abort();}
            ++drinks;
            if(elekks().empty())assert(!u.mountSpellId);
        }
        assert(!elekks().empty()&&elekks().size()<=2); // 70 % of the drinks bring nothing
        assert(u.mountSpellId==49908u);
        for(const auto* n:elekks()) {
            assert(n->followGuid==u.guid&&n->npcReactState==0&&(n->npcUnitFlags&(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc))==(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc));
            const float dx=n->x-u.x,dy=n->y-u.y;assert(dx*dx+dy*dy<=(1.5f+6.3f+3.f)*(1.5f+6.3f+3.f)+0.01f);
        }
        for(int i=0;i<4*29;++i)g.tick(.25f,all);
        assert(u.mountSpellId==49908u&&!elekks().empty());
        for(int i=0;i<4*2;++i)g.tick(.25f,all);
        assert(!u.mountSpellId&&elekks().empty()); // the 30 s aura and summons are over
    }
    std::cout<<"PASS Draenic Pale Ale: a 30 % drink mounts the Pink Elekk and brings 1-2 following Parading Pink Elekks for 30 s\n";
    // P13 Fresh Holly 21212's Reindeer Transformation 25860 (spell_item_reindeer_transformation): unmounted nothing; mounted, the mount
    // goes and the reindeer of the mounted speed rates replaces it - flight 410 % Flying Reindeer 44827, run 200 % Reindeer 25859,
    // run 160 % Reindeer 25858.
    {
        const auto* holly=find(25860);
        assert(holly&&holly->unsupportedReason.empty()&&holly->itemReindeer&&localItemOnUseShape(*holly));
        auto c19=rewardContent();c19->spells.push_back(*holly);
        for(const auto id:kLocalReindeerMounts) {
            const auto* m=find(id);
            assert(m&&m->unsupportedReason.empty()&&m->mountDisplayId&&m->mountSpeedPercent&&m->triggeredOnly);
            c19->spells.push_back(*m);
        }
        assert(find(25858)->mountSpeedPercent==60&&find(25859)->mountSpeedPercent==100&&find(44827)->mountFlightSpeedPercent==310&&
               find(44825)->mountFlightSpeedPercent==280&&find(44824)->mountFlightSpeedPercent==150);
        std::sort(c19->spells.begin(),c19->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition sprig;sprig.id=21212;sprig.name="Fresh Holly";sprig.stack=20;c19->items.push_back(sprig);
        std::sort(c19->items.begin(),c19->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        // Fresh Holly asks for the Feast of Winter Veil (holiday 141): its world event running.
        {LocalWorldEventSchedule ev;ev.id=2;ev.name="Feast of Winter Veil";ev.clock=LocalWorldEventClock::Holiday;ev.holidayId=141;ev.holidayStage=1;c19->worldEvents.push_back(ev);}
        LocalGameplay g;g.useContent(c19);g.setActiveWorldEvents({2});
        auto u=rewardPlayer(52);u.race=1;u.classId=1;u.level=70;u.health=u.maxHealth=5000;u.inventory={{21212,20}};
        const std::vector<LocalRealmPlayer*> all{&u};
        g.tick(0,all);
        std::string message;
        const auto use=[&]{u.cooldowns.clear();u.categoryCooldowns.clear();u.globalCooldownMs=0;
            if(!g.execute(u,{LocalAction::UseItem,0,21212},all,message)){std::cerr<<"fresh holly: "<<message<<"\n";std::abort();}};
        use();assert(!u.mountSpellId);
        for(const auto [from,to]:{std::pair{44827u,44827u},{44825u,44825u},{44824u,44824u},{25859u,25859u},{25858u,25858u}}) {
            u.mountSpellId=from;use();
            if(u.mountSpellId!=to){std::cerr<<"reindeer from "<<from<<": "<<u.mountSpellId<<"\n";std::abort();}
        }
    }
    std::cout<<"PASS Fresh Holly: a mounted user becomes the reindeer of its mounted speed, an unmounted one nothing\n";
    // P13 Binary Brew 37496's Weak Alcohol 42259: INEBRIATE and TRIGGER_SPELL Teach Language 50243 (spell_item_teach_language) -
    // roll_chance_i(34) the drinker holds Learn Gnomish Binary 50242 (Alliance) / Learn Goblin Binary 50246 (Horde) for its 5 min.
    {
        const auto* brew=find(42259);const auto* teach=find(50243);const auto* gnomish=find(50242);const auto* goblin=find(50246);
        assert(brew&&brew->unsupportedReason.empty()&&localItemOnUseShape(*brew));
        assert(std::find(brew->itemTriggerSpells.begin(),brew->itemTriggerSpells.end(),50243u)!=brew->itemTriggerSpells.end());
        assert(teach&&teach->unsupportedReason.empty()&&teach->itemTeachLanguage);
        assert(gnomish&&goblin&&gnomish->buffInertDummy&&goblin->buffInertDummy&&gnomish->durationMs==300000u&&goblin->durationMs==300000u);
        auto c20=rewardContent();for(const auto* d:{brew,teach,gnomish,goblin})c20->spells.push_back(*d);
        std::sort(c20->spells.begin(),c20->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition bottle;bottle.id=37496;bottle.name="Binary Brew";bottle.stack=50;c20->items.push_back(bottle);
        std::sort(c20->items.begin(),c20->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const uint8_t race:{uint8_t(7),uint8_t(2)}) {
            LocalGameplay g;g.useContent(c20);g.seedGameObjectRandom(race);
            auto u=rewardPlayer(53);u.race=race;u.classId=1;u.level=70;u.health=u.maxHealth=5000;u.inventory={{37496,50}};
            const std::vector<LocalRealmPlayer*> all{&u};
            g.tick(0,all);
            const uint32_t want=race==7?50242u:50246u,other=race==7?50246u:50242u;
            const auto holds=[&](uint32_t id){for(const auto& a:u.statAuras)if(a.spellId==id&&a.remainingMs)return true;return false;};
            std::string message;unsigned drinks=0,without=0;
            while(!holds(want)&&drinks<60) {
                u.cooldowns.clear();u.categoryCooldowns.clear();u.globalCooldownMs=0;u.drunk=0;
                if(!g.execute(u,{LocalAction::UseItem,0,37496},all,message)){std::cerr<<"binary brew: "<<message<<"\n";std::abort();}
                ++drinks;if(!holds(want))++without;
            }
            assert(holds(want)&&!holds(other)&&drinks>=1);
            for(const auto& a:u.statAuras)if(a.spellId==want)assert(a.remainingMs<=300000u&&a.remainingMs>290000u);
            (void)without;
        }
    }
    std::cout<<"PASS Binary Brew: a 34 % drink teaches the drinker its team's binary language for 5 min\n";
    // P13 the wild summons beside their siblings (Spell::EffectSummonType's default arm): the Aromatic Honey Brew 37490's 42254 ->
    // Honey Touched 49750 (3-5 Honeybees 27866 of SummonProperties 181 - ALLY, numSummons the value 2 + 1d3 - at TARGET_DEST_CASTER_
    // RANDOM within 3 yd for 8 s, MOD_FEAR at the drinker, TRIGGER_SPELL Rooted 50095: MOD_ROOT for 2 s), the Autumnal Acorn Ale
    // 37497's 42260 -> Watched 49754 (one Woodland Squirrel 27867 at TARGET_DEST_CASTER_RADIUS, 9 yd, for 40 s), and spell_linked_spell's
    // BOTM - Create Empty Brew Bottle 51655 after each drink (one Empty Brew Bottle 38626).
    {
        const auto* honey=find(42254);const auto* touched=find(49750);const auto* rooted=find(50095);
        const auto* acorn=find(42260);const auto* watched=find(49754);
        if(!honey||!honey->unsupportedReason.empty()||!touched||!touched->unsupportedReason.empty()||!acorn||!acorn->unsupportedReason.empty()||!watched||!watched->unsupportedReason.empty())
            std::cerr<<"brews: "<<(honey?honey->unsupportedReason:"-")<<" / "<<(touched?touched->unsupportedReason:"-")<<" / "<<(acorn?acorn->unsupportedReason:"-")<<" / "<<(watched?watched->unsupportedReason:"-")<<"\n";
        assert(honey&&honey->unsupportedReason.empty()&&honey->inebriate==5&&honey->itemLinkedCreateItem==38626u&&localItemOnUseShape(*honey));
        assert(std::find(honey->itemTriggerSpells.begin(),honey->itemTriggerSpells.end(),49750u)!=honey->itemTriggerSpells.end());
        assert(touched&&touched->unsupportedReason.empty()&&touched->itemWildSummonEntry==27866u&&touched->itemWildSummonMin==3&&touched->itemWildSummonMax==5&&
               touched->itemWildSummonDest==72&&touched->itemWildSummonAlly&&touched->itemWildSummonRadius==3.f&&touched->itemWildSummonMs==8000u&&
               (touched->buffSelfControl&4u)&&std::find(touched->itemTriggerSpells.begin(),touched->itemTriggerSpells.end(),50095u)!=touched->itemTriggerSpells.end());
        assert(rooted&&rooted->unsupportedReason.empty()&&(rooted->buffSelfControl&2u)&&rooted->durationMs==2000u);
        assert(acorn&&acorn->unsupportedReason.empty()&&acorn->itemLinkedCreateItem==38626u);
        assert(watched&&watched->unsupportedReason.empty()&&watched->itemWildSummonEntry==27867u&&watched->itemWildSummonMin==1&&watched->itemWildSummonMax==1&&
               watched->itemWildSummonDest==73&&watched->itemWildSummonAlly&&watched->itemWildSummonRadius==9.f&&watched->itemWildSummonMs==40000u);
        for(const uint32_t other:{42255u,42256u,42257u,42258u,42261u,42263u,42264u,43961u})
            if(const auto* d=find(other);d&&d->unsupportedReason.empty())assert(d->itemLinkedCreateItem==38626u);
        auto cb=rewardContent();for(const auto* d:{honey,touched,rooted,acorn,watched})cb->spells.push_back(*d);
        std::sort(cb->spells.begin(),cb->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto [entry,name]:{std::pair<uint32_t,const char*>{27866,"Honeybee"},{27867,"Woodland Squirrel"}})
            {auto def=cb->npcs[0];def.id=entry;def.name=name;def.hostile=false;def.loot.clear();cb->npcs.push_back(def);}
        std::sort(cb->npcs.begin(),cb->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto [id,name]:{std::pair<uint32_t,const char*>{37490,"Aromatic Honey Brew"},{37497,"Autumnal Acorn Ale"},{38626,"Empty Brew Bottle"}})
            {LocalItemDefinition it;it.id=id;it.name=name;it.stack=20;cb->items.push_back(it);}
        std::sort(cb->items.begin(),cb->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(cb);g.seedGameObjectRandom(49750);
        auto u=rewardPlayer(52);u.race=1;u.classId=1;u.level=60;u.health=u.maxHealth=5000;u.inventory={{37490,2},{37497,1}};
        const std::vector<LocalRealmPlayer*> all{&u};
        g.tick(0,all);
        const auto totalItem=[](const LocalRealmPlayer& p,uint32_t id){uint32_t n=0;for(const auto& s:p.inventory)if(s.itemId==id)n+=s.count;return n;};
        const auto summoned=[&](uint32_t entry){std::vector<const LocalRealmNpc*> v;for(const auto& n:g.npcs())
            if(n.entry==entry&&n.npcSummoner==u.guid&&!n.dead&&!n.npcUnsummoned&&!n.npcDespawned)v.push_back(&n);return v;};
        std::string message;
        if(!g.execute(u,{LocalAction::UseItem,0,37490},all,message)){std::cerr<<"honey brew: "<<message<<"\n";std::abort();}
        const auto bees=summoned(27866);
        if(bees.size()<3||bees.size()>5)std::cerr<<"honey brew: bees="<<bees.size()<<"\n";
        assert(u.drunk>=5&&bees.size()>=3&&bees.size()<=5&&totalItem(u,38626)==1&&totalItem(u,37490)==1);
        for(const auto* n:bees) {
            const float dx=n->x-u.x,dy=n->y-u.y;assert(dx*dx+dy*dy<=6.01f*6.01f); // the first within 3 yd, each next within 3 of it
            assert(n->npcSummonOwned); // SUMMON_CATEGORY_ALLY: SetOwnerGUID and the drinker's faction (the race's, none in this content)
        }
        {const float dx=bees[0]->x-u.x,dy=bees[0]->y-u.y;assert(dx*dx+dy*dy>=1.49f*1.49f&&dx*dx+dy*dy<=3.01f*3.01f);}
        assert((localPlayerControl(u,*cb)&6u)==6u); // rooted and fleeing
        for(int i=0;i<4*3;++i)g.tick(.25f,all);
        assert((localPlayerControl(u,*cb)&6u)==4u); // the 2 s root is over, the 8 s fear holds
        for(int i=0;i<4*6;++i)g.tick(.25f,all);
        assert(!(localPlayerControl(u,*cb)&4u)&&summoned(27866).empty());
        u.cooldowns.clear();u.categoryCooldowns.clear();u.globalCooldownMs=0;
        if(!g.execute(u,{LocalAction::UseItem,0,37497},all,message)){std::cerr<<"acorn ale: "<<message<<"\n";std::abort();}
        const auto squirrels=summoned(27867);
        assert(squirrels.size()==1&&totalItem(u,38626)==2&&!totalItem(u,37497));
        {const float dx=squirrels[0]->x-u.x,dy=squirrels[0]->y-u.y;assert(std::abs(std::sqrt(dx*dx+dy*dy)-9.f)<0.05f);}
        assert(std::any_of(u.statAuras.begin(),u.statAuras.end(),[](const auto& a){return a.spellId==49754&&a.remainingMs;}));
    }
    std::cout<<"PASS BOTM brews: Honey Touched's 3-5 bees, fear and root, Watched's squirrel 9 yd away, an Empty Brew Bottle after each\n";
    // P13 the Argent Dawn Banner 40601's 54329: TRIGGER_SPELL Argent Dawn Banner 54471 (SUMMON 29443, SummonProperties 64 - wild - at
    // TARGET_DEST_CASTER_FRONT 2 yd ahead for the client SpellDuration 570's 32 s) and Argent Glory 54492 (PERSISTENT_AREA_AURA at the
    // same point: PERIODIC_DAMAGE 38 every 1 s for 8 s on the enemies within 2 yd).
    {
        const auto* banner=find(54329);const auto* flag=find(54471);const auto* glory=find(54492);
        if(!banner||!banner->unsupportedReason.empty()||!flag||!flag->unsupportedReason.empty()||!glory||!glory->unsupportedReason.empty())
            std::cerr<<"argent banner: "<<(banner?banner->unsupportedReason:"-")<<" / "<<(flag?flag->unsupportedReason:"-")<<" / "<<(glory?glory->unsupportedReason:"-")<<"\n";
        assert(banner&&banner->unsupportedReason.empty()&&localItemOnUseShape(*banner));
        assert(flag&&flag->unsupportedReason.empty()&&flag->itemWildSummonEntry==29443u&&flag->itemWildSummonMin==1&&flag->itemWildSummonMax==1&&
               flag->itemWildSummonDest==47&&!flag->itemWildSummonAlly&&flag->itemWildSummonRadius==2.f&&flag->itemWildSummonMs==32000u);
        assert(glory&&glory->unsupportedReason.empty()&&glory->groundAura==1&&glory->itemGroundFront&&glory->groundRadius==2.f&&glory->groundIntervalMs==1000u&&
               glory->groundAmount==38u&&glory->durationMs==8000u);
        auto ca=rewardContent();for(const auto* d:{banner,flag,glory})ca->spells.push_back(*d);
        std::sort(ca->spells.begin(),ca->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {auto def=ca->npcs[0];def.id=29443;def.name="Argent Dawn Banner (Visual)";def.hostile=false;def.loot.clear();ca->npcs.push_back(def);}
        std::sort(ca->npcs.begin(),ca->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        ca->npcs[0].level=70;ca->npcs[0].health=100000;ca->npcs[0].damage=0;
        {LocalItemDefinition it;it.id=40601;it.name="Argent Dawn Banner";it.stack=1;it.inventoryType=12;ca->items.push_back(it);}
        std::sort(ca->items.begin(),ca->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(ca);g.seedGameObjectRandom(54329);
        auto u=rewardPlayer(53);u.race=1;u.classId=1;u.level=70;u.health=u.maxHealth=10000;u.orientation=0.f;u.inventory={{40601,1}};
        u.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket1)]=40601;
        LocalRealmNpc near=rewardNpc(54);near.level=70;near.health=near.maxHealth=100000;near.x=near.homeX=2.5f;near.targetGuid=0;
        LocalRealmNpc far=rewardNpc(55);far.level=70;far.health=far.maxHealth=100000;far.x=far.homeX=12.f;far.targetGuid=0;
        const std::vector<LocalRealmPlayer*> all{&u};
        g.tick(0,all);g.setRemoteNpcs({near,far});
        std::string message;
        if(!g.execute(u,{LocalAction::UseItem,0,40601},all,message)){std::cerr<<"argent dawn banner: "<<message<<"\n";std::abort();}
        unsigned banners=0;for(const auto& n:g.npcs())if(n.entry==29443&&n.npcSummoner==u.guid&&!n.npcDespawned){++banners;assert(std::abs(n.x-2.f)<0.05f&&std::abs(n.y)<0.05f);}
        assert(banners==1);
        const uint64_t base=g.overwrittenCombatEvents();
        for(int i=0;i<4*3+1;++i)g.tick(.25f,all);
        const auto events=g.combatEvents();
        const auto ticks=[&](uint64_t guid){unsigned k=0;for(const auto& e:events)if(e.spell==54492&&e.kind==LocalCombatEventKind::PeriodicDamage&&e.target==guid)++k;return k;};
        if(ticks(near.guid)<2||ticks(far.guid))std::cerr<<"argent glory: near="<<ticks(near.guid)<<" far="<<ticks(far.guid)<<"\n";
        assert(g.overwrittenCombatEvents()==base&&ticks(near.guid)>=2&&!ticks(far.guid));
    }
    std::cout<<"PASS Argent Dawn Banner: the banner 2 yd ahead for 32 s, Argent Glory's 38 a second on the enemy beside it alone\n";
    // P13 the Stranglethorn Brew 37494's 43959 -> Jungle Madness! 49962 (17 s): PERIODIC_TRIGGER_SPELL of Jungle Madness Music 49963
    // every 5 s (PLAY_MUSIC 7294 and a 13 s dummy aura), FORCE_CAST of Jungle Madness Summon Aura 49949 (every 3 s for 10 s Jungle
    // Madness Summon 49950: an Angry Jungle Gnome 27908 at TARGET_DEST_CASTER_RADIUS, 9 yd, for 20 s), MOD_INVISIBILITY_DETECT 11
    // (the gnomes' addon 50008 hides them from everyone else), and spell_linked_spell's Jungle Madness Vision Effect 50010.
    {
        const auto* brew=find(43959);const auto* madness=find(49962);const auto* music=find(49963);const auto* aura=find(49949);
        const auto* gnome=find(49950);const auto* vision=find(50010);
        if(!brew||!brew->unsupportedReason.empty()||!madness||!madness->unsupportedReason.empty())
            std::cerr<<"jungle brew: "<<(brew?brew->unsupportedReason:"-")<<" / "<<(madness?madness->unsupportedReason:"-")<<"\n";
        assert(brew&&brew->unsupportedReason.empty()&&brew->itemLinkedCreateItem==38626u&&localItemOnUseShape(*brew));
        assert(madness&&madness->unsupportedReason.empty()&&madness->durationMs==17000u&&madness->itemPeriodicTriggerSpell==49963u&&
               madness->itemPeriodicTriggerMs==5000u&&madness->itemChildTriggers&&madness->itemLinkedSelfAura==50010u&&
               madness->buffInvisDetect==100&&madness->buffInvisDetectType==11&&
               std::find(madness->itemTriggerSpells.begin(),madness->itemTriggerSpells.end(),49949u)!=madness->itemTriggerSpells.end());
        assert(music&&music->unsupportedReason.empty()&&music->itemPlayMusic==7294u);
        assert(aura&&aura->unsupportedReason.empty()&&aura->itemPeriodicTriggerSpell==49950u&&aura->itemPeriodicTriggerMs==3000u&&aura->durationMs==10000u);
        assert(gnome&&gnome->unsupportedReason.empty()&&gnome->itemWildSummonEntry==27908u&&gnome->itemWildSummonDest==73&&gnome->itemWildSummonRadius==9.f&&
               gnome->itemWildSummonMin==1&&gnome->itemWildSummonMax==1&&!gnome->itemWildSummonAlly&&gnome->itemWildSummonMs==20000u);
        assert(vision&&vision->unsupportedReason.empty()&&vision->durationMs==17000u);
        assert(localAddonInvisibility(0,27908)&&localAddonInvisibility(0,27908)->type==11&&localAddonInvisibility(0,27908)->amount==100);
        auto cj=rewardContent();for(const auto* d:{brew,madness,music,aura,gnome,vision})cj->spells.push_back(*d);
        std::sort(cj->spells.begin(),cj->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {auto def=cj->npcs[0];def.id=27908;def.name="Angry Jungle Gnome";def.hostile=false;def.loot.clear();cj->npcs.push_back(def);}
        std::sort(cj->npcs.begin(),cj->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto [id,name]:{std::pair<uint32_t,const char*>{37494,"Stranglethorn Brew"},{38626,"Empty Brew Bottle"}})
            {LocalItemDefinition it;it.id=id;it.name=name;it.stack=20;cj->items.push_back(it);}
        std::sort(cj->items.begin(),cj->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(cj);g.seedGameObjectRandom(43959);
        auto u=rewardPlayer(56);u.race=1;u.classId=1;u.level=60;u.health=u.maxHealth=5000;u.inventory={{37494,1}};
        const std::vector<LocalRealmPlayer*> all{&u};
        g.tick(0,all);
        std::string message;
        if(!g.execute(u,{LocalAction::UseItem,0,37494},all,message)){std::cerr<<"stranglethorn brew: "<<message<<"\n";std::abort();}
        const auto holds=[&](uint32_t spell){return std::any_of(u.statAuras.begin(),u.statAuras.end(),[&](const auto& a){return a.spellId==spell&&a.remainingMs;});};
        assert(u.drunk>=5&&holds(49962)&&holds(49949)&&holds(50010));
        std::set<uint64_t> gnomes;
        for(int i=0;i<4*11;++i) {
            g.tick(.25f,all);
            for(const auto& n:g.npcs())if(n.entry==27908&&n.npcSummoner==u.guid&&!n.npcDespawned&&gnomes.insert(n.guid).second) {
                const float dx=n.x-u.x,dy=n.y-u.y;assert(std::abs(std::sqrt(dx*dx+dy*dy)-9.f)<0.05f);
            }
            if(i==4*5+1)assert(holds(49963)); // the first music tick at 5 s
        }
        if(gnomes.size()!=3)std::cerr<<"jungle madness: gnomes="<<gnomes.size()<<"\n";
        assert(gnomes.size()==3&&!holds(49949)&&holds(49962));
        for(int i=0;i<4*7;++i)g.tick(.25f,all);
        assert(!holds(49962)&&!holds(50010));
    }
    std::cout<<"PASS Stranglethorn Brew: Jungle Madness's music, three Angry Jungle Gnomes 9 yd away, the vision and the sight for 17 s\n";
    // P13 The Horseman's Blade 38175's Summon Pumpkin Soldiers 50070: PERIODIC_TRIGGER_SPELL every 1 s for 3 s of the missile
    // 50071 (TRIGGER_MISSILE 10 yd away at a random direction, speed 6), whose landing casts Pumpkin Soldier 50062 - a guardian
    // (SUMMON_CATEGORY_ALLY / SUMMON_TYPE_GUARDIAN) of entry 27936 there for 30 s: three soldiers, each ~1.67 s after its tick.
    {
        const auto* use=find(50070);const auto* missile=find(50071);const auto* soldier=find(50062);
        assert(use&&use->unsupportedReason.empty()&&use->itemPeriodicTriggerSpell==50071u&&use->itemPeriodicTriggerMs==1000u&&use->durationMs==3000u);
        assert(missile&&missile->unsupportedReason.empty()&&missile->itemMissileSummonSpell==50062u&&missile->itemMissileRadius==10.f&&missile->sourceProjectileSpeed==6.f);
        assert(soldier&&soldier->unsupportedReason.empty()&&soldier->summonPetEntry==27936u&&soldier->summonGuardianAtDest&&soldier->summonPetDurationMs==30000u);
        auto c19=rewardContent();for(const auto* d:{use,missile,soldier})c19->spells.push_back(*d);
        std::sort(c19->spells.begin(),c19->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {auto def=c19->npcs[0];def.id=27936;def.name="Pumpkin Soldier";def.loot.clear();c19->npcs.push_back(def);}
        std::sort(c19->npcs.begin(),c19->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition blade;blade.id=38175;blade.name="The Horseman's Blade";blade.inventoryType=21;blade.stack=1;c19->items.push_back(blade);
        std::sort(c19->items.begin(),c19->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c19);
        auto o=rewardPlayer(52);o.classId=1;o.race=1;o.level=70;o.resourceType=LocalResourceType::Rage;o.maxMana=100;o.mana=0;
        o.health=o.maxHealth=10000;o.inventory={{38175,1}};
        for(size_t slot=0;slot<o.equipment.size();++slot)if(localEquipmentFits(21,0,slot)){o.equipment[slot]=38175;break;}
        g.tick(0,{&o});
        std::string message;
        if(!g.execute(o,{LocalAction::UseItem,0,38175},{&o},message)){std::cerr<<"pumpkin soldiers: "<<message<<"\n";std::abort();}
        const auto soldiers=[&]{std::vector<const LocalRealmPet*> v;for(const auto& p:g.pets())if(p.entry==27936&&p.kind==LocalPetKind::Guardian&&p.ownerGuid==o.guid)v.push_back(&p);return v;};
        for(int i=0;i<4;++i)g.tick(.25f,{&o});
        assert(soldiers().empty()); // the first missile is still in flight
        for(int i=0;i<4*5;++i)g.tick(.25f,{&o});
        assert(soldiers().size()==3);
        for(const auto* s:soldiers()){const float dx=s->x-o.x,dy=s->y-o.y;assert(std::sqrt(dx*dx+dy*dy)<=10.05f);} // landed 10 yd out, then following the owner (PetAI)
        for(int i=0;i<4*30;++i)g.tick(.25f,{&o});
        assert(soldiers().empty());
    }
    std::cout<<"PASS Pumpkin Soldiers: three missiles 10 yd out, each landing a Pumpkin Soldier guardian for 30 s\n";
    // P13 the Piccolo of the Flaming Fire 13379's 18400: an endless PERIODIC_TRIGGER_SPELL aura (EXTRA_INITIAL_PERIOD: at once,
    // then every 5 s) of 17512, whose script makes each player within 5 yd (the user too) HandleEmoteCommand(EMOTE_STATE_DANCE) -
    // SMSG_EMOTE to the players around; AURA_INTERRUPT_FLAG_MOVE ends the aura when the user moves.
    {
        const auto* piccolo=find(18400);const auto* dance=find(17512);
        assert(piccolo&&piccolo->unsupportedReason.empty()&&piccolo->itemAuraMoveBreak&&piccolo->itemPeriodicTriggerAtApply&&
               piccolo->itemPeriodicTriggerSpell==17512u&&piccolo->itemPeriodicTriggerMs==5000u&&piccolo->indefiniteDuration);
        assert(dance&&dance->unsupportedReason.empty()&&dance->itemDanceRadius==5.f);
        auto c20=rewardContent();c20->spells.push_back(*piccolo);c20->spells.push_back(*dance);
        std::sort(c20->spells.begin(),c20->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition flute;flute.id=13379;flute.name="Piccolo of the Flaming Fire";flute.inventoryType=12;flute.stack=1;c20->items.push_back(flute);
        std::sort(c20->items.begin(),c20->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c20);
        std::vector<LocalRealmPlayer> ps;
        for(const auto [guid,x]:std::initializer_list<std::pair<uint64_t,float>>{{61,0.f},{62,4.f},{63,12.f}}) {
            auto m=rewardPlayer(guid);m.classId=1;m.race=1;m.level=60;m.x=x;m.health=m.maxHealth=4000;ps.push_back(m);
        }
        ps[0].inventory={{13379,1}};ps[0].equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket1)]=13379;
        const std::vector<LocalRealmPlayer*> all{&ps[0],&ps[1],&ps[2]};
        g.tick(0,all);
        const auto dances=[&](uint64_t who){unsigned k=0;for(const auto& d:g.scriptDialogues())if(d.speakerGuid==who&&d.emoteId==10&&d.viewerGuid==61u)++k;return k;};
        std::string msg;
        if(!g.execute(ps[0],{LocalAction::UseItem,0,13379},all,msg)){std::cerr<<"piccolo: "<<msg<<"\n";std::abort();}
        g.tick(.25f,all);
        assert(dances(61)==1&&dances(62)==1&&dances(63)==0); // the first tick at the application
        for(int i=0;i<4*5;++i)g.tick(.25f,all);
        assert(dances(61)==2&&dances(62)==2&&dances(63)==0);
        const bool held=std::any_of(ps[0].statAuras.begin(),ps[0].statAuras.end(),[](const auto& a){return a.spellId==18400&&a.remainingMs;});
        assert(held);
        ps[0].x+=1.f;
        g.tick(.25f,all);g.tick(.25f,all);
        assert(std::none_of(ps[0].statAuras.begin(),ps[0].statAuras.end(),[](const auto& a){return a.spellId==18400&&a.remainingMs;}));
        for(int i=0;i<4*6;++i)g.tick(.25f,all);
        assert(dances(61)==2);
    }
    std::cout<<"PASS Piccolo of the Flaming Fire: the user and the player within 5 yd dance every 5 s until the user moves\n";
    // P13 one definition per id, shared: Deadly Poison rank 1 2823's combat spell 2818 and Icy Chill 20029's Chilled 20005 are
    // creature spells too (Bazzalan's poison, the Chilled of creatures): the item's child takes the id, the creature's copy
    // its own reading (kLocalNpcClassVariantBit | id).
    {
        const auto* poison=find(2823);const auto* deadly=find(2818);const auto* icy=find(20029);const auto* chilled=find(20005);
        assert(poison&&poison->unsupportedReason.empty()&&poison->weaponImbueChild==2818u);
        assert(deadly&&deadly->unsupportedReason.empty()&&deadly->triggeredOnly&&!deadly->npcOnly&&deadly->periodicDamage&&deadly->durationMs==12000u);
        assert(icy&&icy->unsupportedReason.empty());
        assert(chilled&&chilled->unsupportedReason.empty()&&chilled->triggeredOnly&&!chilled->npcOnly&&chilled->snarePercent);
        for(const uint32_t id:{2818u,20005u}) {
            const auto variant=std::find_if(imported.spells.begin(),imported.spells.end(),[&](const auto& d){return d.id==(kLocalNpcClassVariantBit|id)&&d.npcOnly;});
            assert(variant!=imported.spells.end()&&variant->npcVariantOf==id&&variant->unsupportedReason.empty());
            assert(std::count_if(imported.spells.begin(),imported.spells.end(),[&](const auto& d){return d.id==id;})==1);
        }
    }
    std::cout<<"PASS shared ids: Deadly Poison 2818 and Chilled 20005 the items' children, the creatures' copies their own readings\n";
    // P13 Wushoolay's Charm of Spirits 19956's Energized Shield 24499: ADD_FLAT_MODIFIER SPELLMOD_DAMAGE +305 on the shaman's
    // Lightning Shield damage (flags[0] 0x400) for 20 s, which spell_sha_lightning_shield's 26364 ... reads at each proc.
    {
        const auto* energized=find(24499);
        assert(energized&&energized->unsupportedReason.empty()&&energized->buffTimedSpellMods&&localItemBuffShape(*energized));
        const auto& mod=energized->passiveCastModifiers[0];
        assert(mod.active&&mod.operation==0&&!mod.percentage&&mod.amount==305&&mod.mask[0]==0x400u);
        const auto* shield=find(324);
        assert(shield&&shield->unsupportedReason.empty()&&localLightningShieldProc(*shield));
        auto c21=rewardContent();c21->spells.push_back(*energized);c21->spells.push_back(*shield);
        std::sort(c21->spells.begin(),c21->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        auto s=rewardPlayer(71);s.classId=7;s.race=2;s.level=60;s.health=s.maxHealth=4000;s.maxMana=s.mana=4000;s.resourceType=LocalResourceType::Mana;
        const auto base=localProcAmountAtApplication(s,*c21,*shield);
        // the shield cast before the charm's aura: its procs still read the +305 while the aura holds
        LocalStatAura cast{324,600000,s.mapId,s.instanceId,s.guid};cast.procCharges=3;cast.procAmountSnapshot=base;cast.hasProcAmountSnapshot=true;
        s.statAuras.push_back(cast);
        LocalStatAura held{24499,600000,s.mapId,s.instanceId,s.guid};s.statAuras.push_back(held);
        assert(localProcAmountAtApplication(s,*c21,*shield)==base+305);
        c21->npcs[0].id=628;c21->npcs[0].level=60;c21->npcs[0].health=1000000;c21->npcs[0].damage=1;
        LocalRealmNpc m=rewardNpc();m.entry=628;m.level=60;m.health=m.maxHealth=1000000;m.targetGuid=s.guid;m.threat[0]={s.guid,1000000};
        m.attackTimer=0.f;m.spawnId=21;m.guid=0xf130000000000000ULL|m.spawnId;
        c21->spawns.push_back({m.spawnId,m.entry,m.mapId,m.x,m.y,m.z,m.orientation});
        LocalGameplay g;g.useContent(c21);
        g.tick(0,{&s});g.setRemoteNpcs({m});
        std::vector<uint32_t> hits;
        const auto seenBefore=g.overwrittenCombatEvents()+g.combatEvents().size();
        for(int i=0;i<4*30&&hits.size()<2;++i) {
            s.health=s.maxHealth;g.tick(.25f,{&s});
            hits.clear();
            const auto total=g.overwrittenCombatEvents()+g.combatEvents().size();
            const auto fresh=std::min<size_t>(g.combatEvents().size(),total-seenBefore);
            for(size_t k=g.combatEvents().size()-fresh;k<g.combatEvents().size();++k)
                if(const auto& e=g.combatEvents()[k];e.spell==26364&&e.source==s.guid)hits.push_back(e.attempted);
        }
        assert(!hits.empty());
        for(const auto h:hits)assert(h<=base+305);
        assert(std::any_of(hits.begin(),hits.end(),[&](uint32_t h){return h==base+305;}));
    }
    std::cout<<"PASS Energized Shield: Lightning Shield's proc damage reads the +305 while the charm's aura holds\n";
    // P13 the crab figurines: Truesilver Crab 26581 (MOD_MELEE_DAMAGE_TAKEN -20) / Black Diamond Crab 26609 (-35) at the user for
    // 20 s beside the minipet (SummonProperties 407): MeleeDamageBonusTaken's flat term before armor on a creature's swing.
    {
        const auto* truesilver=find(26581);const auto* diamond=find(26609);
        assert(truesilver&&truesilver->unsupportedReason.empty()&&truesilver->buffMeleeTakenFlat==-20&&truesilver->companionEntry==15927u&&truesilver->durationMs==20000u);
        assert(diamond&&diamond->unsupportedReason.empty()&&diamond->buffMeleeTakenFlat==-35&&diamond->companionEntry==15955u);
        auto c22=rewardContent();c22->spells.push_back(*truesilver);
        std::sort(c22->spells.begin(),c22->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        c22->npcs[0].id=99981;c22->npcs[0].level=60;c22->npcs[0].health=1000000;c22->npcs[0].damage=200;
        std::sort(c22->npcs.begin(),c22->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        auto w=rewardPlayer(81);w.classId=8;w.race=1;w.level=60;w.health=w.maxHealth=100000;
        LocalRealmNpc m=rewardNpc();m.entry=99981;m.level=60;m.health=m.maxHealth=1000000;m.targetGuid=w.guid;m.threat[0]={w.guid,1000000};
        m.attackTimer=0.f;m.spawnId=22;m.guid=0xf130000000000000ULL|m.spawnId;
        c22->spawns.push_back({m.spawnId,m.entry,m.mapId,m.x,m.y,m.z,m.orientation});
        LocalGameplay g;g.useContent(c22);g.tick(0,{&w});g.setRemoteNpcs({m});
        const auto swings=[&](unsigned seconds){
            std::set<uint32_t> out;const auto before=g.overwrittenCombatEvents()+g.combatEvents().size();
            for(unsigned i=0;i<seconds*4;++i){w.health=w.maxHealth;g.tick(.25f,{&w});}
            const auto total=g.overwrittenCombatEvents()+g.combatEvents().size();
            const auto fresh=std::min<size_t>(g.combatEvents().size(),total-before);
            for(size_t k=g.combatEvents().size()-fresh;k<g.combatEvents().size();++k)
                if(const auto& e=g.combatEvents()[k];e.kind==LocalCombatEventKind::NpcMelee&&e.target==w.guid&&e.outcome==LocalMeleeOutcome::Hit)out.insert(e.attempted);
            return out;};
        const auto plain=swings(20);
        LocalStatAura crab{26581,600000,w.mapId,w.instanceId,w.guid};w.statAuras.push_back(crab);
        const auto shielded=swings(20);
        assert(plain.size()==1&&shielded.size()==1);
        assert(*shielded.begin()<*plain.begin()&&*shielded.begin()+20>=*plain.begin());
    }
    std::cout<<"PASS crab figurines: MOD_MELEE_DAMAGE_TAKEN -20 / -35 at the user, a creature's swing 20 less before armor\n";
    // P13 the companion's unscripted effects (localInertCompanionSpell): the Pet Grooming Kit 43352's Clean 55592 (an endless
    // PERIODIC_DUMMY that only shows on the companion) and the Blue War Fuel 46765's 65673 (a bare DUMMY at it); both refused
    // without a companion (the Ruby Serpent figurine's 15944 here).
    {
        const auto* clean=find(55592);const auto* blue=find(65673);const auto* red=find(65683);
        assert(clean&&clean->unsupportedReason.empty()&&clean->inertUnitAura==90&&clean->buffInertDummy&&clean->indefiniteDuration&&localItemOnUseShape(*clean));
        for(const auto* fuel:{blue,red})assert(fuel&&fuel->unsupportedReason.empty()&&fuel->inertUnitAura==90&&fuel->inertDummyEffect&&!fuel->buffInertDummy&&localItemOnUseShape(*fuel));
        auto c30=rewardContent();c30->spells.push_back(*find(26599));c30->spells.push_back(*clean);c30->spells.push_back(*blue);
        std::sort(c30->spells.begin(),c30->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {auto def=c30->npcs[0];def.id=15944;def.name="Ruby Serpent";def.loot.clear();c30->npcs.push_back(def);}
        std::sort(c30->npcs.begin(),c30->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto& [id,name]:{std::pair<uint32_t,const char*>{21769,"Figurine - Ruby Serpent"},{43352,"Pet Grooming Kit"},{46765,"Blue War Fuel"}}) {
            LocalItemDefinition it;it.id=id;it.name=name;it.stack=id==21769?1:20;if(id==21769)it.inventoryType=12;c30->items.push_back(it);
        }
        std::sort(c30->items.begin(),c30->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c30);
        auto u=rewardPlayer(49);u.classId=8;u.race=1;u.level=60;u.resourceType=LocalResourceType::Mana;u.mana=u.maxMana=5000;
        u.inventory={{21769,1},{43352,1},{46765,2}};u.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket1)]=21769;u.professions.push_back({755,300,300});
        std::string message;
        assert(!g.execute(u,{LocalAction::UseItem,0,43352},{&u},message)&&message=="You have no companion");
        assert(!g.execute(u,{LocalAction::UseItem,0,46765},{&u},message)&&message=="You have no companion");
        if(!g.execute(u,{LocalAction::UseItem,0,21769},{&u},message)){std::cerr<<"figurine: "<<message<<"\n";std::abort();}
        g.tick(.25f,{&u});
        const auto cleanHeld=[&]{for(const auto& n:g.npcs())if(n.entry==15944&&n.npcCompanion&&n.npcSummoner==u.guid&&!n.npcUnsummoned&&!n.npcDespawned)
            for(const auto& b:n.npcBuffs)if(b.spellId==55592&&b.indefinite&&b.casterGuid==u.guid)return true;return false;};
        const auto anyFuel=[&]{for(const auto& n:g.npcs())for(const auto& b:n.npcBuffs)if(b.spellId==65673)return true;return false;};
        if(!g.execute(u,{LocalAction::UseItem,0,46765},{&u},message)){std::cerr<<"war fuel: "<<message<<"\n";std::abort();}
        assert(!anyFuel());
        if(!g.execute(u,{LocalAction::UseItem,0,43352},{&u},message)){std::cerr<<"grooming kit: "<<message<<"\n";std::abort();}
        for(int i=0;i<15*4;++i)g.tick(.25f,{&u});
        assert(cleanHeld()&&!anyFuel()); // still held 15 s on (SpellDuration -1)
    }
    std::cout<<"PASS companion: Clean held endless on the Ruby Serpent, War Fuel lands nothing, both refused without a companion\n";
    // P13 Pet Prep: A Beginner's Guide 50093 -> Pet School 70884: AzerothCore has no handler for its SCRIPT_EFFECT at the pet -
    // refused without a pet (SPELL_FAILED_NO_PET), then the book is read and the pet keeps its level.
    {
        const auto* school=find(70884);
        assert(school&&school->unsupportedReason.empty()&&school->inertUnitAura==5&&school->inertDummyEffect&&localItemOnUseShape(*school));
        auto c31=rewardContent();c31->spells.push_back(*school);
        LocalSpellDefinition summon;summon.id=883;summon.name="Call Pet";summon.clientSpell=true;summon.range=0;summon.summonPetEntry=30;
        summon.summonPetKind=uint8_t(LocalPetKind::Controlled);summon.summonPetEffectSlot=0;c31->spells.push_back(summon);
        std::sort(c31->spells.begin(),c31->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {LocalNpcDefinition beast;beast.id=30;beast.name="Owned beast";beast.health=400;beast.damage=20;beast.respawnSeconds=30;c31->npcs.push_back(beast);}
        std::sort(c31->npcs.begin(),c31->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {LocalItemDefinition it;it.id=50093;it.name="Pet Prep: A Beginner's Guide";it.stack=1;c31->items.push_back(it);}
        std::sort(c31->items.begin(),c31->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c31);
        auto u=rewardPlayer(50);u.classId=3;u.race=1;u.level=60;u.knownSpells.push_back(883);u.inventory={{50093,1}};
        g.tick(0,{&u});
        std::string message;
        assert(!g.execute(u,{LocalAction::UseItem,0,50093},{&u},message)&&message=="You do not have a pet");
        if(!g.execute(u,{LocalAction::CastSpell,u.guid,883},{&u},message)){std::cerr<<"call pet: "<<message<<"\n";std::abort();}
        g.tick(.25f,{&u});
        uint32_t level=0;for(const auto& pet:g.pets())if(pet.ownerGuid==u.guid)level=pet.level;
        assert(level);
        if(!g.execute(u,{LocalAction::UseItem,0,50093},{&u},message)){std::cerr<<"pet school: "<<message<<"\n";std::abort();}
        for(const auto& pet:g.pets())if(pet.ownerGuid==u.guid)assert(pet.level==level);
        for(const auto& st:u.inventory)assert(st.itemId!=50093||!st.count);
    }
    std::cout<<"PASS Pet School: refused without a pet, then read with no effect (AzerothCore has no handler)\n";
    // P13 the unscripted auras around a ground point (itemDestAreaAura): Party Grenade 5859's Party Fever 6758 (allies within
    // 10 yd), Party G.R.E.N.A.D.E. 38577's 51510 (allies within 5 yd), Mohawk Grenade 43489's Mohawked! 58493 (characters only,
    // 5 yd); and the Empty Brew Bottle 38626's Throw Bottle 51661 (a missile of an unscripted dummy: nothing lands).
    {
        {const auto* grenade=find(124);assert(grenade&&grenade->unsupportedReason.empty()&&grenade->inertDummyEffect&&!grenade->inertDestDummy&&localItemOnUseShape(*grenade));}
        const auto* fever=find(6758);const auto* party=find(51510);const auto* mohawk=find(58493);const auto* bottle=find(51661);
        assert(fever&&fever->unsupportedReason.empty()&&fever->itemDestAreaAura==31&&fever->itemDestAreaRadius==10.f&&!fever->itemDestAreaPlayersOnly&&localItemOnUseShape(*fever));
        assert(party&&party->unsupportedReason.empty()&&party->itemDestAreaAura==31&&party->itemDestAreaRadius==5.f&&!party->itemPeriodicTriggerSpell&&localItemOnUseShape(*party));
        assert(mohawk&&mohawk->unsupportedReason.empty()&&mohawk->itemDestAreaAura==8&&mohawk->itemDestAreaPlayersOnly&&mohawk->durationMs==3600000&&localItemOnUseShape(*mohawk));
        assert(bottle&&bottle->unsupportedReason.empty()&&bottle->inertDestDummy&&bottle->inertDummyEffect&&!localItemTriggers(*bottle)&&localItemOnUseShape(*bottle));
        auto c32=rewardContent();for(const auto* d:{fever,party,mohawk,bottle})c32->spells.push_back(*d);
        std::sort(c32->spells.begin(),c32->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {auto def=c32->npcs[0];def.id=51;def.name="Friendly onlooker";def.hostile=false;def.loot.clear();c32->npcs.push_back(def);}
        std::sort(c32->npcs.begin(),c32->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto& [id,name]:{std::pair<uint32_t,const char*>{5859,"Party Grenade"},{38577,"Party G.R.E.N.A.D.E."},{43489,"Mohawk Grenade"},{38626,"Empty Brew Bottle"}}) {
            LocalItemDefinition it;it.id=id;it.name=name;it.stack=20;c32->items.push_back(it);
        }
        std::sort(c32->items.begin(),c32->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c32);
        auto u=rewardPlayer(51);auto v=rewardPlayer(52);auto w=rewardPlayer(53);
        for(auto* pl:{&u,&v,&w}){pl->race=1;pl->classId=1;pl->level=30;}
        v.x=5;v.y=3;w.x=25;
        const std::vector<LocalRealmPlayer*> all{&u,&v,&w};
        u.inventory={{5859,1},{38577,1},{43489,1},{38626,1}};
        LocalRealmNpc hostile=rewardNpc(0xf130000000000061ULL);hostile.x=4;hostile.y=1;hostile.health=hostile.maxHealth=1000;
        LocalRealmNpc friendly=rewardNpc(0xf130000000000062ULL);friendly.entry=51;friendly.hostile=false;friendly.x=6;friendly.health=friendly.maxHealth=1000;
        g.tick(0,all);g.setRemoteNpcs({hostile,friendly});
        std::string message;
        const auto use=[&](uint32_t item,bool dest){
            LocalRealmCommand cmd{LocalAction::UseItem,0,item};if(dest){cmd.hasDest=true;cmd.destX=5;cmd.destY=0;cmd.destZ=0;}
            const bool ok=g.execute(u,cmd,all,message);
            for(int i=0;i<40&&u.castingSpellId;++i)g.tick(.25f,all);
            for(int i=0;i<8;++i)g.tick(.25f,all); // past the global cooldown
            return ok;};
        const auto holds=[](const LocalRealmPlayer& pl,uint32_t spell){for(const auto& a:pl.statAuras)if(a.spellId==spell&&a.remainingMs)return true;return false;};
        const auto npcHolds=[&](uint64_t guid,uint32_t spell){for(const auto& n:g.npcs())if(n.guid==guid)for(const auto& b:n.npcBuffs)if(b.spellId==spell&&b.remainingMs)return true;return false;};
        assert(!use(5859,false)&&message=="Choose a location");
        if(!use(5859,true)){std::cerr<<"party grenade: "<<message<<"\n";std::abort();}
        assert(holds(u,6758)&&holds(v,6758)&&!holds(w,6758)&&npcHolds(friendly.guid,6758)&&!npcHolds(hostile.guid,6758));
        if(!use(38577,true)){std::cerr<<"party G.R.E.N.A.D.E.: "<<message<<"\n";std::abort();}
        assert(holds(u,51510)&&holds(v,51510)&&!holds(w,51510)&&npcHolds(friendly.guid,51510)&&!npcHolds(hostile.guid,51510)); // 5 yd + the combat reach
        if(!use(43489,true)){std::cerr<<"mohawk grenade: "<<message<<"\n";std::abort();}
        assert(holds(v,58493)&&!holds(w,58493)&&!npcHolds(friendly.guid,58493)&&!npcHolds(hostile.guid,58493));
        const auto before=u.statAuras.size();
        if(!use(38626,true)){std::cerr<<"throw bottle: "<<message<<"\n";std::abort();}
        for(const auto* pl:all)assert(!holds(*pl,51661)&&!holds(*pl,51694));
        assert(u.statAuras.size()==before);
    }
    std::cout<<"PASS dest area: Party Fever / Party G.R.E.N.A.D.E. on the allies around the point, Mohawked! on its characters, Throw Bottle lands nothing\n";
    // the quest items' ground areas - Dropping The Nether Modulator 33655 / Fat Gnome and Little Elf 33744 (a bare
    // DUMMY at the Legion Transporters 19291 / 19292 within 20 yd of the point, their SpellHit) and Plague Vial 43115 (an
    // unscripted 20 s DUMMY aura at the enemies within 10 yd); Shirt of Uber Aura 63388 (EFFECT_2 without a target at the
    // user); Primal Instinct 50708 (+200 attack power at the pet); Area Death (TEST) 265 (the enemies within 20 yd die).
    {
        const auto* modulator=find(33655);const auto* gnome=find(33744);const auto* vial=find(43115);
        assert(modulator&&modulator->unsupportedReason.empty()&&modulator->itemDestAreaAura==8&&modulator->itemDestAreaDummy&&modulator->inertDestDummy);
        assert(modulator->itemDestAreaRadius==20.f&&modulator->itemDestAreaEntries[0]==19291u&&modulator->itemDestAreaEntries[1]==19292u&&localItemOnUseShape(*modulator));
        assert(gnome&&gnome->unsupportedReason.empty()&&gnome->itemDestAreaDummy&&gnome->itemDestAreaEntries[0]==19291u&&localItemOnUseShape(*gnome));
        assert(vial&&vial->unsupportedReason.empty()&&vial->itemDestAreaAura==16&&!vial->itemDestAreaDummy&&!vial->itemDestAreaEntries[0]);
        assert(vial->itemDestAreaRadius==10.f&&vial->durationMs==20000&&vial->buffInertDummy&&localItemOnUseShape(*vial));
        const auto* shirt=find(63388);
        assert(shirt&&shirt->unsupportedReason.empty()&&shirt->buffStatPct==8&&shirt->buffAttackPowerPct==8&&shirt->buffRangedAttackPowerPct==8);
        assert(shirt->durationMs==10800000&&shirt->buffSelfOnly&&localItemOnUseShape(*shirt));
        const auto* instinct=find(50708);
        assert(instinct&&instinct->unsupportedReason.empty()&&instinct->itemPetBuff&&instinct->itemPetAttackPower==200&&instinct->durationMs==20000&&localItemOnUseShape(*instinct));
        const auto* death=find(265);
        assert(death&&death->unsupportedReason.empty()&&death->itemAreaInstakillRadius==20.f&&localItemOnUseShape(*death));
        // the uses UseItem answers by their item (Fill Stein, Throw Torch, the Halaa Fire Bomb, the Goblin Rocket Pack)
        for(const uint32_t id:{41920u,45819u,31958u,68645u,56302u}){const auto* r=find(id);assert(r&&r->unsupportedReason.empty()&&r->itemRuntimeUse&&localItemOnUseShape(*r));}
        // Poison Cloud 12766: the enemies within 8 yd take 50 nature every 5 s for 45 s; Eranikus the Chained 8506 stands by for 45 s
        const auto* cloud=find(12766);
        assert(cloud&&cloud->unsupportedReason.empty()&&cloud->areaKind==1&&cloud->areaRadius==8.f&&!cloud->areaAtTarget&&cloud->periodicDamage==50);
        assert(cloud->periodicIntervalMs==5000&&cloud->durationMs==45000&&cloud->ownerFactionSummonEntry==8506u&&cloud->ownerFactionSummonWild&&localItemOnUseShape(*cloud));
        auto c40=rewardContent();for(const auto* d:{vial,death,shirt,modulator})c40->spells.push_back(*d);
        std::sort(c40->spells.begin(),c40->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {auto def=c40->npcs[0];def.id=51;def.name="Friendly onlooker";def.hostile=false;def.loot.clear();c40->npcs.push_back(def);}
        {auto def=c40->npcs[0];def.id=19291;def.name="Legion Transporter: Alpha";def.hostile=false;def.loot.clear();c40->npcs.push_back(def);}
        std::sort(c40->npcs.begin(),c40->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto& [id,name]:{std::pair<uint32_t,const char*>{33349,"Plague Vials"},{17,"Martin Fury"},{45280,"Shirt of Uber"},{28038,"Nether Modulator"}}) {
            LocalItemDefinition it;it.id=id;it.name=name;it.stack=20;c40->items.push_back(it);
        }
        std::sort(c40->items.begin(),c40->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c40);
        auto u=rewardPlayer(61);u.race=1;u.classId=1;u.level=60;u.health=u.maxHealth=5000;
        const std::vector<LocalRealmPlayer*> all{&u};
        u.inventory={{33349,5},{17,1},{45280,1},{28038,1}};
        LocalRealmNpc near=rewardNpc(0xf130000000000071ULL);near.x=4;near.y=1;near.health=near.maxHealth=1000;near.lootOwner=0;
        LocalRealmNpc far=rewardNpc(0xf130000000000072ULL);far.x=40;near.lootOwner=0;far.health=far.maxHealth=1000;far.lootOwner=0;
        LocalRealmNpc friendly=rewardNpc(0xf130000000000073ULL);friendly.entry=51;friendly.hostile=false;friendly.x=6;friendly.health=friendly.maxHealth=1000;friendly.lootOwner=0;
        LocalRealmNpc transporter=rewardNpc(0xf130000000000074ULL);transporter.entry=19291;transporter.hostile=false;transporter.x=8;transporter.health=transporter.maxHealth=1000;transporter.lootOwner=0;
        g.tick(0,all);g.setRemoteNpcs({near,far,friendly,transporter});
        std::string message;
        const auto use=[&](uint32_t item,bool dest){
            LocalRealmCommand cmd{LocalAction::UseItem,0,item};if(dest){cmd.hasDest=true;cmd.destX=5;cmd.destY=0;cmd.destZ=0;}
            const bool ok=g.execute(u,cmd,all,message);
            for(int i=0;i<40&&u.castingSpellId;++i)g.tick(.25f,all);
            for(int i=0;i<8;++i)g.tick(.25f,all);
            return ok;};
        const auto npcHolds=[&](uint64_t guid,uint32_t spell){for(const auto& n:g.npcs())if(n.guid==guid)for(const auto& b:n.npcBuffs)if(b.spellId==spell&&b.remainingMs)return true;return false;};
        const auto npcDead=[&](uint64_t guid){for(const auto& n:g.npcs())if(n.guid==guid)return n.dead;return false;};
        assert(!use(33349,false)&&message=="Choose a location");
        if(!use(33349,true)){std::cerr<<"plague vial: "<<message<<"\n";std::abort();}
        assert(npcHolds(near.guid,43115)&&!npcHolds(far.guid,43115)&&!npcHolds(friendly.guid,43115)&&!npcHolds(transporter.guid,43115));
        if(!use(28038,true)){std::cerr<<"nether modulator: "<<message<<"\n";std::abort();}
        for(const auto guid:{near.guid,friendly.guid,transporter.guid})assert(!npcHolds(guid,33655)); // a bare dummy: no aura
        const auto shirtSlot=localEquipmentIndex(LocalEquipmentSlot::Shirt);
        assert(!use(45280,false)); // worn only
        u.equipment[shirtSlot]=45280;
        if(!use(45280,false)){std::cerr<<"shirt of uber: "<<message<<"\n";std::abort();}
        {bool held=false;for(const auto& a:u.statAuras)if(a.spellId==63388&&a.remainingMs>10700000)held=true;
         if(!held){std::cerr<<"shirt: "<<message<<" auras="<<u.statAuras.size()<<"\n";std::abort();}}
        u.equipment[shirtSlot]=17;
        if(!use(17,false)){std::cerr<<"martin fury: "<<message<<"\n";std::abort();}
        assert(npcDead(near.guid)&&!npcDead(far.guid)&&!npcDead(friendly.guid)&&!npcDead(transporter.guid)&&!u.dead);
    }
    std::cout<<"PASS Plague Vial on the enemies around the point, the modulator's bare dummy, Shirt of Uber Aura, Area Death kills the enemies near\n";
    // the area item spells at each creature, then its SpellHit - Sacred Cleansing 8913 (Morbent's Bane 7297: Morbent
    // Fel 1200 within 30 yd loses every DispelType 8 aura and takes the user's threat), Dropping Heavy Bomb 33836 (Area 52 Special
    // 28132: 54000-66000 fire within 20 yd and 60000 within 10 yd of the point, after the missile) and Skyguard Blasting Charge
    // 39844 (Skyguard Blasting Charges 32406: Fires Over Skettis incomplete and a flying mount; the Monstrous Kaliri Egg Trigger
    // 22991 within 5 yd despawns for 30 s).
    {
        const auto* cleansing=find(8913);const auto* bomb=find(33836);const auto* charge=find(39844);
        assert(cleansing&&cleansing->unsupportedReason.empty()&&cleansing->itemAreaUnitTarget==7&&cleansing->itemAreaUnitRadius==30.f);
        assert(cleansing->itemAreaUnitEntries[0]==1200u&&cleansing->itemAreaDispelType==8&&cleansing->itemAreaThreat==1&&!cleansing->itemAreaDamageMax[0]&&localItemOnUseShape(*cleansing));
        assert(bomb&&bomb->unsupportedReason.empty()&&bomb->itemAreaUnitTarget==16&&bomb->inertDestDummy&&!bomb->itemAreaUnitEntries[0]&&bomb->sourceProjectileSpeed==35.f);
        assert(bomb->itemAreaDamageMin[0]==54000u&&bomb->itemAreaDamageMax[0]==66000u&&bomb->itemAreaDamageMin[1]==60000u&&bomb->itemAreaDamageMax[1]==60000u);
        assert(bomb->itemAreaDamageRadius[0]==20.f&&bomb->itemAreaDamageRadius[1]==10.f&&!bomb->damage&&localItemOnUseShape(*bomb));
        assert(charge&&charge->unsupportedReason.empty()&&charge->itemAreaUnitTarget==7&&charge->itemAreaUnitEntries[0]==22991u&&charge->itemAreaUnitRadius==5.f);
        assert(charge->itemAreaDespawnRespawnSeconds==30&&charge->itemAreaObjectEntry==185549u&&charge->itemAreaQuestIncomplete==11008u&&charge->itemAreaFlying);
        assert(charge->castTimeMs==1500&&localItemOnUseShape(*charge));
        auto c41=rewardContent();for(const auto* d:{cleansing,bomb,charge})c41->spells.push_back(*d);
        {LocalSpellDefinition shield;shield.id=8909;shield.name="Unholy Shield";shield.dispelType=8;c41->spells.push_back(shield);}
        {LocalSpellDefinition gryphon;gryphon.id=32242;gryphon.name="Swift Blue Gryphon";gryphon.mountFlightSpeedPercent=280;c41->spells.push_back(gryphon);}
        std::sort(c41->spells.begin(),c41->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto& [id,name]:{std::pair<uint32_t,const char*>{1200,"Morbent Fel"},{22991,"Monstrous Kaliri Egg Trigger"}}) {
            auto def=c41->npcs[0];def.id=id;def.name=name;def.loot.clear();def.health=200000;def.hostile=false;c41->npcs.push_back(def);
        }
        std::sort(c41->npcs.begin(),c41->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto& [id,name]:{std::pair<uint32_t,const char*>{7297,"Morbent's Bane"},{28132,"Area 52 Special"},{32406,"Skyguard Blasting Charges"}}) {
            LocalItemDefinition it;it.id=id;it.name=name;it.stack=20;c41->items.push_back(it);
        }
        std::sort(c41->items.begin(),c41->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c41);
        auto u=rewardPlayer(71);u.race=1;u.classId=1;u.level=70;u.health=u.maxHealth=5000;
        const std::vector<LocalRealmPlayer*> all{&u};
        u.inventory={{7297,1},{28132,5},{32406,5}};
        LocalNpcBuff unholy;unholy.spellId=8909;unholy.indefinite=true;
        const auto make=[&](uint64_t guid,uint32_t entry,float x,float y){LocalRealmNpc n=rewardNpc(guid);n.entry=entry;n.x=x;n.y=y;n.lootOwner=0;
            n.health=n.maxHealth=200000;return n;};
        LocalRealmNpc morbent=make(0xf130000000000081ULL,1200,10,0);morbent.npcBuffs={unholy};
        LocalRealmNpc farMorbent=make(0xf130000000000082ULL,1200,45,0);farMorbent.npcBuffs={unholy};
        LocalRealmNpc other=make(0xf130000000000083ULL,50,3,0);other.npcBuffs={unholy};
        for(auto* n:{&morbent,&farMorbent,&other})n->hostile=false; // no aggro of their own: the threat is the spell's
        g.tick(0,all);g.setRemoteNpcs({morbent,farMorbent,other});
        std::string message;
        const auto use=[&](uint32_t item,bool dest,float dx=0){
            LocalRealmCommand cmd{LocalAction::UseItem,0,item};if(dest){cmd.hasDest=true;cmd.destX=dx;cmd.destY=30;cmd.destZ=0;}
            const bool ok=g.execute(u,cmd,all,message);
            for(int i=0;i<40&&u.castingSpellId;++i)g.tick(.25f,all);
            for(int i=0;i<12;++i)g.tick(.25f,all);
            return ok;};
        const auto npcOf=[&](uint64_t guid)->const LocalRealmNpc*{for(const auto& n:g.npcs())if(n.guid==guid)return &n;return nullptr;};
        const auto shielded=[&](uint64_t guid){const auto* n=npcOf(guid);if(n)for(const auto& b:n->npcBuffs)if(b.spellId==8909)return true;return false;};
        assert(!use(7297,false)&&message=="You must equip that item to use it"); // its row's equipped use (an off-hand item)
        u.equipment[localEquipmentIndex(LocalEquipmentSlot::OffHand)]=7297;
        // (instant: the hit lands within the command - the threat read before any tick)
        if(!g.execute(u,{LocalAction::UseItem,0,7297},all,message)){std::cerr<<"morbent's bane: "<<message<<"\n";std::abort();}
        const auto threatens=[&](uint64_t guid){const auto* n=npcOf(guid);if(n)for(const auto& e:n->threat)if(e.guid==u.guid)return true;return false;};
        assert(!shielded(morbent.guid)&&shielded(farMorbent.guid)&&shielded(other.guid));
        assert(threatens(morbent.guid)&&!threatens(farMorbent.guid)&&!threatens(other.guid));
        for(int i=0;i<12;++i)g.tick(.25f,all);
        // the bomb: at (0, 30) - the near one within 10 yd takes both, the one at 15 yd the first alone, the one at 25 yd none
        LocalRealmNpc a=make(0xf130000000000084ULL,50,0,33),b=make(0xf130000000000085ULL,50,0,45),far=make(0xf130000000000086ULL,50,0,56);
        g.setRemoteNpcs({a,b,far});
        assert(!use(28132,false)&&message=="Choose a location");
        if(!use(28132,true)){std::cerr<<"heavy bomb: "<<message<<"\n";std::abort();}
        {const auto ha=npcOf(a.guid)->health,hb=npcOf(b.guid)->health;
         if(!(ha>=200000-126000&&ha<=200000-114000&&hb>=200000-66000&&hb<=200000-54000&&npcOf(far.guid)->health==200000)){
             std::cerr<<"heavy bomb health "<<ha<<" "<<hb<<" "<<npcOf(far.guid)->health<<"\n";std::abort();}}
        // the charge: the quest, then a flying mount
        LocalRealmNpc trigger=make(0xf130000000000087ULL,22991,3,0),farTrigger=make(0xf130000000000088ULL,22991,20,0);
        trigger.hostile=farTrigger.hostile=false;
        g.setRemoteNpcs({trigger,farTrigger});
        assert(!use(32406,false)&&message=="You can't do that yet");
        u.quests.push_back({11008,LocalQuestStatus::Active,{0}});
        assert(!use(32406,false)&&message=="You can't do that right now");
        u.mountSpellId=32242;
        if(!use(32406,false)){std::cerr<<"blasting charge: "<<message<<"\n";std::abort();}
        assert(npcOf(trigger.guid)->npcDespawned&&!npcOf(farTrigger.guid)->npcDespawned);
    }
    std::cout<<"PASS Sacred Cleansing strips Morbent's shield, the Heavy Bomb's two areas after the missile, the Blasting Charge's checks and despawn\n";
    // Shoot Plague 43333 (an unscripted SCRIPT_EFFECT at the Generic Triggers around the user: inert) and Powerful
    // Smelling Salts 10850 (Spell::EffectResurrect: 15 % of the dead ally's maximum health and mana offered).
    {
        const auto* plague=find(43333);
        assert(plague&&plague->unsupportedReason.empty()&&plague->inertDummyEffect&&!plague->inertDestDummy&&localItemOnUseShape(*plague));
        const auto* salts=find(10850);
        assert(salts&&salts->unsupportedReason.empty()&&salts->resurrectHealth==15&&salts->resurrectPct&&!salts->resurrectMana&&localItemOnUseShape(*salts));
        auto c41=rewardContent();c41->spells.push_back(*salts);
        std::sort(c41->spells.begin(),c41->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition it;it.id=8546;it.name="Powerful Smelling Salts";it.stack=20;c41->items.push_back(it);
        std::sort(c41->items.begin(),c41->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c41);
        auto u=rewardPlayer(62);u.race=1;u.classId=1;u.level=60;u.health=u.maxHealth=5000;u.inventory={{8546,2}};u.professions.push_back({129,200,300,0}); // item_template: First Aid (129) 200
        auto v=rewardPlayer(63);v.race=1;v.classId=5;v.level=60;v.x=2;v.maxHealth=4000;v.health=0;v.dead=true;
        v.resourceType=LocalResourceType::Mana;v.maxMana=6000;v.mana=0;
        const std::vector<LocalRealmPlayer*> all{&u,&v};
        g.tick(0,all);
        std::string message;
        assert(!g.execute(u,{LocalAction::UseItem,u.guid,8546},all,message)); // the user is no corpse
        if(!g.execute(u,{LocalAction::UseItem,v.guid,8546},all,message)){std::cerr<<"smelling salts: "<<message<<"\n";std::abort();}
        for(int i=0;i<100&&u.castingSpellId;++i)g.tick(.1f,all);
        assert(v.resurrectGuid==u.guid&&v.resurrectHealth==600&&v.resurrectMana==900);
    }
    std::cout<<"PASS Shoot Plague inert, Powerful Smelling Salts offer 15 % health and mana\n";
    // the wild summons at the clicked point - Spotlight 25823 (15631 at once, 3 min) and Throw Ground Flower 45729
    // (25518 for 1 min once the missile has flown 6 yd at 12 yd/s: 500 ms).
    {
        const auto* spot=find(25823);const auto* flower=find(45729);
        assert(spot&&spot->unsupportedReason.empty()&&spot->itemDestSummonEntry==15631u&&spot->itemDestSummonMs==180000u&&spot->inertDestDummy&&localItemOnUseShape(*spot));
        assert(flower&&flower->unsupportedReason.empty()&&flower->itemDestSummonEntry==25518u&&flower->itemDestSummonMs==60000u&&flower->sourceProjectileSpeed==12.f&&localItemOnUseShape(*flower));
        auto c42=rewardContent();for(const auto* d:{spot,flower})c42->spells.push_back(*d);
        std::sort(c42->spells.begin(),c42->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto& [id,name]:{std::pair<uint32_t,const char*>{15631,"Spotlight"},{25518,"Ground Flower"}}){auto def=c42->npcs[0];def.id=id;def.name=name;def.hostile=false;def.loot.clear();c42->npcs.push_back(def);}
        std::sort(c42->npcs.begin(),c42->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto& [id,name]:{std::pair<uint32_t,const char*>{21745,"Elder's Moonstone"},{34850,"Midsummer Ground Flower"}}){LocalItemDefinition it;it.id=id;it.name=name;it.stack=20;c42->items.push_back(it);}
        std::sort(c42->items.begin(),c42->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c42);
        auto u=rewardPlayer(64);u.race=1;u.classId=1;u.level=60;u.health=u.maxHealth=5000;u.inventory={{21745,1},{34850,5}};
        const std::vector<LocalRealmPlayer*> all{&u};
        g.tick(0,all);
        std::string message;
        const auto count=[&](uint32_t entry){unsigned k=0;for(const auto& n:g.npcs())if(n.entry==entry&&!n.dead&&!n.npcUnsummoned&&!n.npcDespawned)++k;return k;};
        assert(!g.execute(u,{LocalAction::UseItem,0,21745},all,message)&&message=="Choose a location");
        {LocalRealmCommand cmd{LocalAction::UseItem,0,21745};cmd.hasDest=true;cmd.destX=10;cmd.destY=0;cmd.destZ=0;
         if(!g.execute(u,cmd,all,message)){std::cerr<<"spotlight: "<<message<<"\n";std::abort();}}
        assert(count(15631)==1);
        {LocalRealmCommand cmd{LocalAction::UseItem,0,34850};cmd.hasDest=true;cmd.destX=6;cmd.destY=0;cmd.destZ=0;
         if(!g.execute(u,cmd,all,message)){std::cerr<<"ground flower: "<<message<<"\n";std::abort();}}
        assert(count(25518)==0);
        g.tick(.25f,all);assert(count(25518)==0);
        g.tick(.3f,all);assert(count(25518)==1);
        for(int i=0;i<62*4;++i)g.tick(.25f,all);
        assert(count(25518)==0&&count(15631)==1); // the flower's minute is over, the spotlight's 3 min are not
    }
    std::cout<<"PASS Spotlight and the Ground Flower summoned at the clicked point\n";
    // Consecrated Weapon 37360 / Fishing Hat Lure 43699 (temporary enchantments 3093 / 265), Summon Random Vanquished
    // Tentacle 64981 (spell_item_vanquished_clutches: one of three guardians), Heal Pet 18386 (the controlled pet healed), the wild
    // objects at the clicked point - the Brightly Colored Egg 61820 (a lootable chest) and the Foam Sword Rack 62985 (a SPELLCASTER
    // whose use gives one Foam Sword, none while one is held).
    {
        const auto* consecrated=find(37360);const auto* lure=find(43699);
        assert(consecrated&&consecrated->unsupportedReason.empty()&&consecrated->itemEnchantSpell&&localItemOnUseShape(*consecrated));
        assert(lure&&lure->unsupportedReason.empty()&&lure->itemEnchantSpell&&localItemOnUseShape(*lure));
        const auto* clutches=find(64981);
        assert(clutches&&clutches->unsupportedReason.empty()&&clutches->itemRandomCast&&localItemOnUseShape(*clutches));
        for(const uint32_t id:{64982u,64983u,64984u}){const auto* t=find(id);assert(t&&t->unsupportedReason.empty()&&t->summonGuardianAtCaster&&t->summonPetDurationMs==40000);}
        const auto* healPet=find(18386);
        assert(healPet&&healPet->unsupportedReason.empty()&&healPet->itemPetHeal&&healPet->heal==450&&healPet->healMax==750&&localItemOnUseShape(*healPet));
        // Figurine - Dark Iron Scorpid 26614: its done-hit PROC_TRIGGER_SPELL of Poison 26610 and the timed minipet 15959 (no totem).
        const auto* scorpid=find(26614);
        assert(scorpid&&scorpid->unsupportedReason.empty()&&scorpid->itemProcSpell==26610&&scorpid->companionEntry==15959&&scorpid->companionDurationMs==20000&&localItemOnUseShape(*scorpid));
        const auto* egg=find(61820);const auto* rack=find(62985);
        assert(egg&&egg->unsupportedReason.empty()&&egg->itemWildObjectEntry==113768u&&egg->inertDestDummy&&egg->durationMs==3600000&&localItemOnUseShape(*egg));
        assert(rack&&rack->unsupportedReason.empty()&&rack->itemWildObjectEntry==194342u&&rack->durationMs==180000&&localItemOnUseShape(*rack));
        auto cg=rewardContent();for(const auto* d:{healPet,egg,rack})cg->spells.push_back(*d);
        LocalSpellDefinition summon;summon.id=883;summon.name="Call Pet";summon.clientSpell=true;summon.range=0;summon.summonPetEntry=30;
        summon.summonPetKind=uint8_t(LocalPetKind::Controlled);summon.summonPetEffectSlot=0;cg->spells.push_back(summon);
        std::sort(cg->spells.begin(),cg->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {LocalNpcDefinition beast;beast.id=30;beast.name="Owned beast";beast.health=400;beast.damage=20;beast.respawnSeconds=30;cg->npcs.push_back(beast);}
        std::sort(cg->npcs.begin(),cg->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto& [id,name]:{std::pair<uint32_t,const char*>{14153,"Robe of the Void"},{44818,"Noblegarden Egg"},{45063,"Foam Sword Rack"},{45072,"Brightly Colored Egg"},
                                   {45061,"Foam Sword"},{45176,"Foam Sword"},{45177,"Foam Sword"},{45178,"Foam Sword"},{45179,"Foam Sword"}}){
            LocalItemDefinition it;it.id=id;it.name=name;it.stack=id==14153?1:20;if(id==14153)it.inventoryType=20;cg->items.push_back(it);}
        std::sort(cg->items.begin(),cg->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {LocalObjectTemplate t;t.entry=113768;t.type=kLocalObjectTypeChest;t.displayId=1407;t.name="Brightly Colored Egg";t.data[0]=43;t.data[1]=26884;t.data[3]=1;cg->objectTemplates[t.entry]=t;}
        {LocalObjectTemplate t;t.entry=194342;t.type=22;t.displayId=8614;t.size=1.5f;t.name="Foam Sword Rack";t.data[0]=64142;t.data[1]=-1;cg->objectTemplates[t.entry]=t;}
        // The Noblegarden Egg asks for Noblegarden (holiday 181): its world event running.
        {LocalWorldEventSchedule ev;ev.id=9;ev.name="Noblegarden";ev.clock=LocalWorldEventClock::Holiday;ev.holidayId=181;ev.holidayStage=1;cg->worldEvents.push_back(ev);}
        LocalGameplay g;g.useContent(cg);g.setActiveWorldEvents({9});
        auto u=rewardPlayer(51);u.classId=3;u.race=1;u.level=60;u.health=u.maxHealth=3000;u.knownSpells.push_back(883);
        u.inventory={{14153,1},{44818,5},{45063,1}};u.equipment[localEquipmentIndex(LocalEquipmentSlot::Chest)]=14153; // the worn robe's use
        const std::vector<LocalRealmPlayer*> all{&u};
        g.tick(0,all);
        std::string message;
        if(g.execute(u,{LocalAction::UseItem,0,14153},all,message)||message!="You do not have a pet"){std::cerr<<"heal pet without pet: "<<message<<"\n";std::abort();}
        if(!g.execute(u,{LocalAction::CastSpell,u.guid,883},all,message)){std::cerr<<"call pet: "<<message<<"\n";std::abort();}
        g.tick(.25f,all);
        uint64_t petGuid=0;for(const auto& pet:g.pets())if(pet.ownerGuid==u.guid)petGuid=pet.guid;
        assert(petGuid);
        if(!g.execute(u,{LocalAction::UseItem,0,14153},all,message)){std::cerr<<"heal pet: "<<message<<"\n";std::abort();}
        bool healed=false;for(const auto& e:g.combatEvents())if(e.spell==18386&&e.kind==LocalCombatEventKind::DirectHeal&&e.target==petGuid&&e.source==u.guid&&e.attempted>=450)healed=true;
        assert(healed);
        const auto totalItemCount=[](const LocalRealmPlayer& p,uint32_t id){uint32_t k=0;for(const auto& st:p.inventory)if(st.itemId==id)k+=st.count;return k;};
        const auto placed=[&](uint32_t entry){uint64_t guid=0;for(const auto& o:g.transientObjects())if(o.entry==entry)guid=o.guid;return guid;};
        if(g.execute(u,{LocalAction::UseItem,0,44818},all,message)||message!="Choose a location"){std::cerr<<"egg without point: "<<message<<"\n";std::abort();}
        const auto useAt=[&](uint32_t item){LocalRealmCommand cmd{LocalAction::UseItem,0,item};cmd.hasDest=true;cmd.destX=u.x+3;cmd.destY=u.y;cmd.destZ=u.z;
            if(!g.execute(u,cmd,all,message)){std::cerr<<"use "<<item<<": "<<message<<"\n";std::abort();}
            for(int i=0;i<40&&u.castingSpellId;++i)g.tick(.1f,all);};
        useAt(44818);
        const uint64_t chest=placed(113768);assert(chest);
        if(!g.execute(u,{LocalAction::UseGameObject,chest,0},all,message)){std::cerr<<"egg loot: "<<message<<"\n";std::abort();}
        assert(totalItemCount(u,45072)==1&&!placed(113768)); // looted, the summoned chest gone
        useAt(45063);
        const uint64_t swordRack=placed(194342);assert(swordRack);
        if(!g.execute(u,{LocalAction::UseGameObject,swordRack,0},all,message)){std::cerr<<"rack: "<<message<<"\n";std::abort();}
        const auto swords=[&]{uint32_t k=0;for(const uint32_t id:{45061u,45176u,45177u,45178u,45179u})k+=totalItemCount(u,id);return k;};
        assert(swords()==1);
        assert(g.execute(u,{LocalAction::UseGameObject,swordRack,0},all,message)&&swords()==1); // one held: the script gives nothing
        for(int i=0;i<181*4;++i)g.tick(.25f,all);
        assert(!placed(194342)); // its 3 min are over
    }
    std::cout<<"PASS enchant spells, Vanquished Clutches, Heal Pet, the Brightly Colored Egg and the Foam Sword Rack\n";
    // P13 Shard of the Fallen Star 21891 -> 26789: 400-442 fire at the enemies within 5 yd of the explicit enemy (TARGET_DEST_TARGET_ENEMY
    // + TARGET_UNIT_DEST_AREA_ENEMY) - the one beside it hit too, the one 20 yd away not.
    {
        const auto* shard=find(26789);
        assert(shard&&shard->unsupportedReason.empty()&&shard->areaKind==1&&shard->areaAtTarget&&shard->areaRadius==5.f&&shard->damage==400&&shard->damageMax==442&&localItemHostileShape(*shard));
        auto c33=rewardContent();c33->spells.push_back(*shard);
        std::sort(c33->spells.begin(),c33->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {LocalItemDefinition it;it.id=21891;it.name="Shard of the Fallen Star";it.inventoryType=12;it.stack=1;c33->items.push_back(it);}
        std::sort(c33->items.begin(),c33->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        c33->npcs[0].level=1;c33->npcs[0].health=1000000;c33->npcs[0].damage=1; // level 1: no spell miss (MagicSpellHitResult)
        LocalGameplay g;g.seedGameObjectRandom(13);
        auto pl=rewardPlayer(54);pl.level=60;pl.race=1;pl.classId=1;pl.health=pl.maxHealth=1000000;
        pl.inventory={{21891,1}};
        for(size_t slot=0;slot<pl.equipment.size();++slot)if(localEquipmentFits(12,0,slot)){pl.equipment[slot]=21891;break;}
        std::vector<LocalRealmNpc> mobs;
        for(const auto [spawn,x,y]:{std::tuple<uint32_t,float,float>{40,15.f,0.f},{41,17.f,1.f},{42,35.f,0.f}}) {
            LocalRealmNpc m=rewardNpc();m.level=1;m.health=m.maxHealth=1000000;m.spawnId=spawn;m.guid=0xf130000000000000ULL|spawn;
            m.x=m.homeX=x;m.y=m.homeY=y;c33->spawns.push_back({m.spawnId,m.entry,m.mapId,m.x,m.y,m.z,m.orientation});mobs.push_back(m);
        }
        g.useContent(c33);g.tick(0,{&pl});g.setRemoteNpcs(mobs);
        std::string msg;
        if(!g.execute(pl,{LocalAction::UseItem,mobs[0].guid,21891},{&pl},msg)){std::cerr<<"shard: "<<msg<<"\n";std::abort();}
        for(int i=0;i<8;++i)g.tick(.25f,{&pl});
        const auto hit=[&](uint64_t guid){for(const auto& e:g.combatEvents())if(e.spell==26789&&e.kind==LocalCombatEventKind::SpellDamage&&e.target==guid)return true;
            for(const auto& n:g.npcs())if(n.guid==guid)return n.health<n.maxHealth;return false;};
        assert(hit(mobs[0].guid)&&hit(mobs[1].guid)&&!hit(mobs[2].guid));
    }
    std::cout<<"PASS Shard of the Fallen Star: fire at the enemies within 5 yd of the explicit enemy\n";
    // P13 the Flask of Petrification 13506's Petrification 17624: stunned (MOD_STUN 0) and a 6000 absorb of every school for 30 s.
    {
        const auto* stone=find(17624);
        assert(stone&&stone->unsupportedReason.empty()&&stone->buffSelfStun&&stone->buffAbsorb==6000&&stone->absorbSchoolMask==127&&stone->durationMs==30000&&
               localItemOnUseShape(*stone));
        auto c34=rewardContent();c34->spells.push_back(*stone);
        std::sort(c34->spells.begin(),c34->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {LocalItemDefinition it;it.id=13506;it.name="Flask of Petrification";it.stack=5;c34->items.push_back(it);}
        std::sort(c34->items.begin(),c34->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c34);
        auto pl=rewardPlayer(55);pl.level=60;pl.race=1;pl.classId=1;pl.inventory={{13506,1}};
        g.tick(0,{&pl});
        std::string msg;
        if(!g.execute(pl,{LocalAction::UseItem,0,13506},{&pl},msg)){std::cerr<<"petrification: "<<msg<<"\n";std::abort();}
        assert(localPlayerControl(pl,*c34)&1u);
        for(int i=0;i<31*4;++i)g.tick(.25f,{&pl});
        assert(!(localPlayerControl(pl,*c34)&1u));
    }
    std::cout<<"PASS Petrification: the flask stuns its drinker behind a 6000 absorb for 30 s\n";
    // P13 the spell reflectors (spell_item_spell_reflectors): REFLECT_SPELLS_SCHOOL of fire 23097 / frost 23131 / shadow 23132
    // at the user for 5 s, its chance by the caster's level at application - 100 % to 60, 50 % to 70, 4 % above.
    {
        for(const auto [id,school]:{std::pair<uint32_t,uint8_t>{23097,4},{23131,16},{23132,32}}) {
            const auto* r=find(id);
            assert(r&&r->unsupportedReason.empty()&&r->buffReflectSchoolMask==school&&r->durationMs==5000&&localItemBuffShape(*r)&&localItemOnUseShape(*r));
        }
        assert(localSpellReflectorChancePct(60)==100&&localSpellReflectorChancePct(61)==50&&localSpellReflectorChancePct(70)==50&&localSpellReflectorChancePct(71)==4);
        auto cr=rewardContent();cr->spells.push_back(*find(23097));
        LocalSpellDefinition bolt;bolt.id=133;bolt.name="Fireball";bolt.clientSpell=true;bolt.sourceDamageClass=1;bolt.schoolMask=4;bolt.damage=10;cr->spells.push_back(bolt);
        LocalSpellDefinition frost=bolt;frost.id=116;frost.schoolMask=16;cr->spells.push_back(frost);
        std::sort(cr->spells.begin(),cr->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        auto pr=rewardPlayer(34);pr.level=60;pr.health=pr.maxHealth=10000;
        LocalStatAura a;a.spellId=23097;a.remainingMs=5000;a.mapId=pr.mapId;a.instanceId=pr.instanceId;a.casterLevel=60;pr.statAuras.push_back(a);
        assert(localWardIncomingReflectChanceBasisPoints(pr,*cr,*cr->spell(133),0xF130000000000001ULL)==10000);
        assert(localWardIncomingReflectChanceBasisPoints(pr,*cr,*cr->spell(116),0xF130000000000001ULL)==0); // frost: not its school
        pr.statAuras[0].casterLevel=65;assert(localWardIncomingReflectChanceBasisPoints(pr,*cr,*cr->spell(133),0xF130000000000001ULL)==5000);
        pr.statAuras[0].casterLevel=80;assert(localWardIncomingReflectChanceBasisPoints(pr,*cr,*cr->spell(133),0xF130000000000001ULL)==400);
        // the worn trinket's use (Engineering 290) snapshots the user's level
        LocalItemDefinition trinket;trinket.id=18638;trinket.name="Hyper-Radiant Flame Reflector";trinket.inventoryType=12;trinket.stack=1;cr->items.push_back(trinket);
        std::sort(cr->items.begin(),cr->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(cr);
        auto user=rewardPlayer(35);user.classId=1;user.race=1;user.level=66;user.resourceType=LocalResourceType::Rage;user.maxMana=100;user.mana=0;
        user.professions.push_back({202,300,375,0});
        user.inventory={{18638,1}};user.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket1)]=18638;
        g.tick(.05f,{&user});
        std::string message;
        if(!g.execute(user,{LocalAction::UseItem,0,18638},{&user},message)){std::cerr<<"reflector: "<<message<<"\n";std::abort();}
        g.tick(.05f,{&user});
        LocalStatAura held{};for(const auto& h:user.statAuras)if(h.spellId==23097)held=h;
        assert(held.spellId==23097&&held.remainingMs>4900&&held.casterLevel==66);
        assert(localWardIncomingReflectChanceBasisPoints(user,*cr,*cr->spell(133),0xF130000000000001ULL)==5000);
    }
    std::cout<<"PASS spell reflectors: fire / frost / shadow REFLECT_SPELLS_SCHOOL at 100 / 50 / 4 % by the caster's level\n";
    // P13 the Sheen of Zanza 24417: REFLECT_SPELLS 3 % for 2 h and its child 30003's 100 % with one charge.
    {
        const auto* sheen=find(24417);const auto* first=find(30003);
        assert(sheen&&sheen->unsupportedReason.empty()&&sheen->buffReflectSchoolMask==127&&sheen->buffReflectSchoolPct==3&&!sheen->reflectCharges);
        assert(sheen->durationMs==7200000&&sheen->itemTriggerSpells[1]==30003&&localItemBuffShape(*sheen)&&localItemOnUseShape(*sheen));
        assert(first&&first->unsupportedReason.empty()&&first->triggeredOnly&&first->buffReflectSchoolMask==127&&first->buffReflectSchoolPct==100&&first->reflectCharges==1);
        auto cz=rewardContent();cz->spells.push_back(*sheen);cz->spells.push_back(*first);
        LocalSpellDefinition bolt;bolt.id=133;bolt.name="Fireball";bolt.clientSpell=true;bolt.sourceDamageClass=1;bolt.schoolMask=4;bolt.damage=10;cz->spells.push_back(bolt);
        std::sort(cz->spells.begin(),cz->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        auto pz=rewardPlayer(40);pz.level=60;pz.health=pz.maxHealth=10000;
        LocalStatAura a;a.spellId=24417;a.remainingMs=7200000;a.mapId=pz.mapId;a.instanceId=pz.instanceId;pz.statAuras.push_back(a);
        assert(localWardIncomingReflectChanceBasisPoints(pz,*cz,*cz->spell(133),0xF130000000000001ULL)==300);
        // the elixir's use: both auras on the user, the child with its one charge
        LocalItemDefinition elixir;elixir.id=20080;elixir.name="Sheen of Zanza";elixir.stack=20;cz->items.push_back(elixir);
        std::sort(cz->items.begin(),cz->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(cz);
        auto user=rewardPlayer(41);user.classId=1;user.race=1;user.level=60;user.resourceType=LocalResourceType::Rage;user.maxMana=100;user.mana=0;
        user.inventory={{20080,1}};
        g.tick(.05f,{&user});
        std::string message;
        if(!g.execute(user,{LocalAction::UseItem,0,20080},{&user},message)){std::cerr<<"zanza: "<<message<<"\n";std::abort();}
        g.tick(.05f,{&user});
        LocalStatAura held{};bool own=false;
        for(const auto& h:user.statAuras){if(h.spellId==30003)held=h;if(h.spellId==24417&&h.remainingMs)own=true;}
        assert(own&&held.spellId==30003&&held.procCharges==1&&localWardIncomingReflectChanceBasisPoints(user,*cz,*cz->spell(133),0xF130000000000001ULL)==10000);
        for(auto& h:user.statAuras)if(h.spellId==30003)h.procCharges=0; // its charge spent: the 3 % alone
        assert(localWardIncomingReflectChanceBasisPoints(user,*cz,*cz->spell(133),0xF130000000000001ULL)==300);
    }
    std::cout<<"PASS Sheen of Zanza: 3 % reflection for 2 h, the first spell reflected by its charged 100 %\n";
    // P13 an item buff's uncharged ADD_FLAT_MODIFIER: the Rune of Metamorphosis 23724 (SPELLMOD_COST -550 on the druid's
    // shapeshifts, 20 s) and the Venomous Totem 23726 (SPELLMOD_DAMAGE +65 on Instant Poison, SPELLMOD_DOT +22 on Deadly
    // Poison, 20 s); Wushoolay's Charm's Energized Shield 24499 is admitted below (P13: Lightning Shield read at each proc).
    {
        const auto* rune=find(23724);const auto* totem=find(23726);
        assert(rune&&rune->unsupportedReason.empty()&&rune->buffTimedSpellMods&&rune->spellFamily==7&&rune->durationMs==20000&&localItemBuffShape(*rune));
        const auto& cost=rune->passiveCastModifiers[0];
        assert(cost.active&&cost.operation==14&&!cost.percentage&&cost.amount==-550&&cost.mask[0]==0xe0000000u&&cost.mask[1]==0x1e000u);
        assert(totem&&totem->unsupportedReason.empty()&&totem->buffTimedSpellMods&&totem->spellFamily==8&&localItemBuffShape(*totem));
        const auto& dmg=totem->passiveCastModifiers[0];const auto& dot=totem->passiveCastModifiers[1];
        assert(dmg.active&&dmg.operation==0&&!dmg.percentage&&dmg.amount==65&&dmg.mask[0]==0x2000u);
        assert(dot.active&&dot.operation==22&&!dot.percentage&&dot.amount==22&&dot.mask[0]==0x10000u);
        // the affected spells by their class masks alone: Cat Form 768 (druid flags[0] 0x80000000, 35 % of base mana),
        // Instant Poison 8680 (rogue flags[0] 0x2000), Deadly Poison 2818 (rogue flags[0] 0x10000)
        LocalSpellDefinition cat;cat.id=768;cat.name="Cat Form";cat.clientSpell=true;cat.spellFamily=7;cat.spellFamilyFlags[0]=0x80000000u;cat.manaPercent=35;
        LocalSpellDefinition instant;instant.id=8680;instant.name="Instant Poison";instant.clientSpell=true;instant.spellFamily=8;instant.spellFamilyFlags[0]=0x2000u;
        LocalSpellDefinition deadly;deadly.id=2818;deadly.name="Deadly Poison";deadly.clientSpell=true;deadly.spellFamily=8;deadly.spellFamilyFlags[0]=0x10000u;
        auto cm=rewardContent();for(const LocalSpellDefinition* s:std::initializer_list<const LocalSpellDefinition*>{rune,totem,&cat,&instant,&deadly})cm->spells.push_back(*s);
        std::sort(cm->spells.begin(),cm->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        auto druid=rewardPlayer(36);druid.classId=11;druid.level=60;druid.health=druid.maxHealth=5000;
        const uint32_t before=localSpellBaseResourceCost(druid,*cm,*cm->spell(768));
        LocalStatAura a;a.spellId=23724;a.remainingMs=20000;a.mapId=druid.mapId;a.instanceId=druid.instanceId;druid.statAuras.push_back(a);
        const uint32_t after=localSpellBaseResourceCost(druid,*cm,*cm->spell(768));
        assert(before>0&&after==(before>550?before-550:0));
        auto rogue=rewardPlayer(37);rogue.classId=4;rogue.level=60;rogue.health=rogue.maxHealth=5000;
        const uint32_t direct=localSpellAmountAfterTalents(rogue,*cm,*cm->spell(8680),100,false),tick=localSpellAmountAfterTalents(rogue,*cm,*cm->spell(2818),20,true);
        a.spellId=23726;a.remainingMs=20000;rogue.statAuras.push_back(a);
        assert(localSpellAmountAfterTalents(rogue,*cm,*cm->spell(8680),100,false)==direct+65);
        assert(localSpellAmountAfterTalents(rogue,*cm,*cm->spell(2818),20,true)==tick+22);
        assert(localSpellAmountAfterTalents(rogue,*cm,*cm->spell(2818),20,false)==tick); // the DOT modifier is not a direct one
    }
    std::cout<<"PASS item spell modifiers: Rune of Metamorphosis' shapeshift cost -550, Venomous Totem's poisons +65 / +22 a tick\n";
    // P13 Sapta Sight (Earth 8202, Fire 8898, Water 8899): MOD_INVISIBILITY_DETECT 10000 of type 1 for 20 min, the
    // ACTIVATE_OBJECT custom animation beside it inert.
    for(const uint32_t id:{8202u,8898u,8899u}) {
        const auto* sight=find(id);
        assert(sight&&sight->unsupportedReason.empty()&&sight->buffInvisDetect==10000&&sight->buffInvisDetectType==1);
        assert(sight->durationMs==1200000&&localItemBuffShape(*sight)&&localItemOnUseShape(*sight));
    }
    std::cout<<"PASS Sapta Sight: invisibility detection 10000 of type 1 for 20 min\n";
    // P13 Poison Mushroom 6727 (the Poisonous Mushroom): PERIODIC_DAMAGE 10 at the user every 1 s (Amplitude 0 is
    // CalculatePeriodic's 1000) for 30 s; its PROC_FLAG_KILLED names no trigger aura.
    {
        const auto* mushroom=find(6727);
        assert(mushroom&&mushroom->unsupportedReason.empty()&&mushroom->itemSelfDotAmount==10&&mushroom->itemSelfDotIntervalMs==1000);
        assert(mushroom->durationMs==30000&&mushroom->schoolMask==8&&localItemBuffShape(*mushroom));
    }
    std::cout<<"PASS Poison Mushroom: 10 nature damage a second at its user for 30 s\n";
    // P13 Suicide 7 (Martin's Broken Staff 192): the worn staff's use kills its user (Spell::EffectInstaKill).
    {
        const auto* suicide=find(7);
        assert(suicide&&suicide->unsupportedReason.empty()&&suicide->itemSelfInstakill&&localItemOnUseShape(*suicide));
        auto ck=rewardContent();ck->spells.push_back(*suicide);
        std::sort(ck->spells.begin(),ck->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition staff;staff.id=192;staff.name="Martin's Broken Staff";staff.inventoryType=17;staff.stack=1;ck->items.push_back(staff);
        std::sort(ck->items.begin(),ck->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(ck);
        auto u=rewardPlayer(38);u.classId=1;u.race=1;u.level=10;u.health=u.maxHealth=500;
        u.inventory={{192,1}};u.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=192;
        g.tick(.05f,{&u});
        std::string message;
        if(!g.execute(u,{LocalAction::UseItem,0,192},{&u},message)){std::cerr<<"suicide: "<<message<<"\n";std::abort();}
        assert(u.dead&&!u.health);
        assert(!g.execute(u,{LocalAction::UseItem,0,192},{&u},message)); // dead: refused
    }
    std::cout<<"PASS Suicide: Martin's Broken Staff killed its user\n";
    // P13 the Black Husk Shield's Abolish Poison 14253: the class spell's friendly periodic dispel from the worn shield.
    {
        const auto* abolish=find(14253);
        assert(abolish&&abolish->unsupportedReason.empty()&&abolish->periodicDispelSpell==3137&&abolish->dispelBesideAura&&localItemAbolishShape(*abolish)&&localItemOnUseShape(*abolish));
    }
    std::cout<<"PASS Abolish Poison: the Black Husk Shield's friendly periodic poison dispel admitted\n";
    // P13 Mirren's Drinking Hat 23587 (spell_item_mirrens_drinking_hat, 29830): one of three drinks by urand(1, 6) - the
    // server-side CREATE_ITEM 29827 / 29828 / 29829 (23584 / 23585 / 23586) - in the bags.
    {
        const auto* hat=find(29830);
        assert(hat&&hat->unsupportedReason.empty()&&hat->itemRandomCast&&localItemOnUseShape(*hat));
        const auto* row=localItemRandomCast(29830);assert(row&&row->count==6&&row->scriptEffect&&localServerCreateItemSpell(29827)&&localServerCreateItemSpell(29829));
        auto ch=rewardContent();ch->spells.push_back(*hat);
        std::sort(ch->spells.begin(),ch->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition helm;helm.id=23587;helm.name="Mirren's Drinking Hat";helm.inventoryType=1;helm.stack=1;ch->items.push_back(helm);
        for(const uint32_t id:{23584u,23585u,23586u}){LocalItemDefinition drink;drink.id=id;drink.name="Drink";drink.stack=20;ch->items.push_back(drink);}
        std::sort(ch->items.begin(),ch->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(ch);
        auto u=rewardPlayer(39);u.classId=1;u.race=1;u.level=20;u.health=u.maxHealth=500;
        u.inventory={{23587,1}};u.equipment[localEquipmentIndex(LocalEquipmentSlot::Head)]=23587;
        g.tick(.05f,{&u});
        std::string message;
        if(!g.execute(u,{LocalAction::UseItem,0,23587},{&u},message)){std::cerr<<"hat: "<<message<<"\n";std::abort();}
        g.tick(.05f,{&u});
        uint32_t drinks=0;for(const auto& s:u.inventory)if(s.itemId>=23584&&s.itemId<=23586)drinks+=s.count;
        assert(drinks==1);
        assert(!g.execute(u,{LocalAction::UseItem,0,23587},{&u},message)); // its hour's cooldown
    }
    std::cout<<"PASS Mirren's Drinking Hat: one drink of the three in the bags\n";
    // P13 the Ruby Slippers' There's No Place Like Home 39937: the hearth to TARGET_DEST_HOME, its unhooked SCRIPT_EFFECT inert;
    // the Horseman's Helms' Headless Horseman Laugh 43873: a 5 s dummy whose only handler plays a client sound.
    {
        const auto* slippers=find(39937);
        assert(slippers&&slippers->unsupportedReason.empty()&&slippers->casterTeleportHome&&localItemRecallShape(*slippers)&&localItemOnUseShape(*slippers));
        const auto* laugh=find(43873);
        assert(laugh&&laugh->unsupportedReason.empty()&&laugh->buffInertDummy&&laugh->durationMs==5000&&localItemBuffShape(*laugh));
        // the Grilled Picnic Treat's Food 40543: a seated MOD_REGEN of 0 for 18 s, food's shape
        const auto* picnic=find(40543);
        assert(picnic&&picnic->unsupportedReason.empty()&&picnic->buffInertDummy&&picnic->durationMs==18000&&localItemRestShape(*picnic)&&!picnic->buffHealthRegenPer5);
        // the Cowardly Flight Potion's 6614: +200 % speed and the drinker's own fear for 30 s
        const auto* flight=find(6614);
        assert(flight&&flight->unsupportedReason.empty()&&flight->buffSelfControl==4&&flight->buffSpeedPct==200&&flight->durationMs==30000&&localItemBuffShape(*flight));
        // Signing Waiver 36923: Tally's Waiver (Unsigned) 30540 becomes 30539; the Fizzcrank Practice Parachute 47228's slow fall
        const auto* waiver=find(36923);
        assert(waiver&&waiver->unsupportedReason.empty()&&waiver->itemChangeTo==30539&&localItemOnUseShape(*waiver));
        const auto* parachute=find(47228);
        assert(parachute&&parachute->unsupportedReason.empty()&&parachute->buffFeatherFall&&parachute->buffInertDummy&&parachute->durationMs==2000&&localItemBuffShape(*parachute));
    }
    std::cout<<"PASS Ruby Slippers' hearth and the Headless Horseman Laugh admitted\n";
    // P13 the scripted self casts: spell_item_lifegiving_gem (23725 -> 23782 then 23783), spell_item_nigh_invulnerability
    // (30458: 86 % 30456, else 30457), spell_item_refocus (24531), spell_warr_warriors_wrath (the set proc 21890's 21977 -> 21887),
    // spell_item_aegis_of_preservation (23780's taken-hit 23781), Vigilance of the Colossus (33089: HitMask BLOCK -> 33090) and the
    // Harm Prevention Belt's 13234 (its procs reach no handler: the 500 absorb alone).
    {
        const auto* gem=find(23725);const auto* gift=find(23782);const auto* giftHeal=find(23783);
        assert(gem&&gem->unsupportedReason.empty()&&gem->itemTriggerSpells[0]==23782&&gem->itemTriggerSpells[1]==23783&&localItemOnUseShape(*gem));
        assert(gift&&gift->unsupportedReason.empty()&&gift->buffHealth==1500&&gift->durationMs==20000);
        assert(giftHeal&&giftHeal->unsupportedReason.empty()&&giftHeal->heal==1500);
        const auto* nigh=find(30458);const auto* complete=find(30457);
        assert(nigh&&nigh->unsupportedReason.empty()&&nigh->itemRandomCast&&localItemRandomCast(30458)->firstPct==86);
        assert(complete&&complete->unsupportedReason.empty()&&complete->buffSchoolTakenPct==100&&complete->buffSchoolTakenMask==127);
        const auto* refocus=find(24531);
        assert(refocus&&refocus->unsupportedReason.empty()&&refocus->cooldownResetScript==5&&localItemOnUseShape(*refocus));
        const auto* wrath=find(21890);const auto* wrathChild=find(21887);
        assert(wrath&&wrath->unsupportedReason.empty()&&wrath->itemProcSpell==21887&&wrathChild&&wrathChild->unsupportedReason.empty());
        const auto* aegis=find(23780);
        assert(aegis&&aegis->unsupportedReason.empty()&&aegis->itemProcSpell==23781&&aegis->itemProcFlags==0x2A8u&&aegis->itemScriptedProc);
        const auto* vigilance=find(33089);
        assert(vigilance&&vigilance->unsupportedReason.empty()&&vigilance->itemProcSpell==33090&&vigilance->itemProcOnBlock);
        const auto* belt=find(13234);
        assert(belt&&belt->unsupportedReason.empty()&&belt->buffAbsorb==500&&!belt->itemProcSpell&&localItemOnUseShape(*belt));
        // The Lifegiving Gem: +1500 maximum health for 20 s, then 1500 health.
        auto c16=rewardContent();for(const auto* s:{gem,gift,giftHeal,refocus})c16->spells.push_back(*s);
        std::sort(c16->spells.begin(),c16->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto [id,name]:{std::pair<uint32_t,const char*>{19341,"Lifegiving Gem"},{19953,"Renataki's Charm of Beasts"}}) {
            LocalItemDefinition trinket;trinket.id=id;trinket.name=name;trinket.inventoryType=12;trinket.stack=1;c16->items.push_back(trinket);
        }
        std::sort(c16->items.begin(),c16->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c16);
        auto pg=rewardPlayer(34);pg.classId=1;pg.race=1;pg.level=60;pg.health=1000;pg.maxHealth=5000;pg.inventory={{19341,1}};
        for(size_t slot=0;slot<pg.equipment.size();++slot)if(localEquipmentFits(12,0,slot)){pg.equipment[slot]=19341;break;}
        g.tick(0,{&pg});
        const auto baseMax=pg.maxHealth;
        std::string msg;
        if(!g.execute(pg,{LocalAction::UseItem,0,19341},{&pg},msg)){std::cerr<<"gem: "<<msg<<"\n";std::abort();}
        for(int i=0;i<4;++i)g.tick(.05f,{&pg});
        assert(std::any_of(pg.statAuras.begin(),pg.statAuras.end(),[](const auto& a){return a.spellId==23782&&a.remainingMs;}));
        if(!(localStatAuraBonus(pg,*c16,false)==1500&&pg.health>=2500&&pg.health<=pg.maxHealth)){
            std::cerr<<"gem: base "<<baseMax<<" max "<<pg.maxHealth<<" health "<<pg.health<<"\n";std::abort();}
        // Refocus: a hunter's Aimed Shot / Multi-Shot category recovery (85) goes; another category stays.
        auto ph=rewardPlayer(35);ph.classId=3;ph.race=1;ph.level=60;ph.health=ph.maxHealth=5000;ph.inventory={{19953,1}};
        for(size_t slot=0;slot<ph.equipment.size();++slot)if(localEquipmentFits(12,0,slot)){ph.equipment[slot]=19953;break;}
        LocalCooldown aimed;aimed.spellId=19434;aimed.remainingMs=8000;aimed.sourceCategory=85;ph.cooldowns.push_back(aimed);
        LocalCooldown other;other.spellId=3045;other.remainingMs=100000;other.sourceCategory=0;ph.cooldowns.push_back(other);
        LocalCategoryCooldown cat;cat.category=85;cat.remainingMs=8000;ph.categoryCooldowns.push_back(cat);
        g.tick(0,{&ph});
        if(!g.execute(ph,{LocalAction::UseItem,0,19953},{&ph},msg)){std::cerr<<"refocus: "<<msg<<"\n";std::abort();}
        assert(std::none_of(ph.cooldowns.begin(),ph.cooldowns.end(),[](const auto& cd){return cd.spellId==19434;}));
        assert(std::any_of(ph.cooldowns.begin(),ph.cooldowns.end(),[](const auto& cd){return cd.spellId==3045;}));
        assert(std::none_of(ph.categoryCooldowns.begin(),ph.categoryCooldowns.end(),[](const auto& cd){return cd.category==85;}));
    }
    std::cout<<"PASS scripted self casts: Lifegiving Gem's +1500 health and heal, Refocus's Aimed / Multi-Shot reset, the six decodes\n";
    // P13 the Zandalarian stack builders (kLocalItemStackBuilders): the use puts the child at its StackAmount on the user, each
    // event of the charm aura's ProcFlags takes one stack - Brittle Armor 24574 -> 24575 (10 x +200 armor), taken hits.
    {
        for(const auto [id,stack,flags]:{std::tuple<uint32_t,uint32_t,uint32_t>{24574,24575,0x2A8u},{24661,24662,0x154u},{26463,26464,0x20000u}}) {
            const auto* charm=find(id);const auto* child=find(stack);
            assert(charm&&charm->unsupportedReason.empty()&&charm->itemStackSpell==stack&&charm->itemStackDropFlags==flags&&!charm->itemProcSpell&&localItemOnUseShape(*charm));
            assert(child&&child->unsupportedReason.empty()&&child->maxAuraStacks>1);
        }
        const auto* badge=find(24574);const auto* brittle=find(24575);
        assert(brittle->buffArmor==200&&brittle->maxAuraStacks==10);
        auto c17=rewardContent();c17->spells.push_back(*badge);c17->spells.push_back(*brittle);
        std::sort(c17->spells.begin(),c17->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition trinket;trinket.id=19948;trinket.name="Zandalarian Hero Badge";trinket.inventoryType=12;trinket.stack=1;c17->items.push_back(trinket);
        std::sort(c17->items.begin(),c17->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        c17->npcs[0].level=60;c17->npcs[0].health=1000000;c17->npcs[0].damage=50;
        LocalGameplay g;g.seedGameObjectRandom(12);
        auto pz=rewardPlayer(36);pz.classId=1;pz.race=1;pz.level=60;pz.health=pz.maxHealth=1000000;pz.x=1;pz.inventory={{19948,1}};
        for(size_t slot=0;slot<pz.equipment.size();++slot)if(localEquipmentFits(12,0,slot)){pz.equipment[slot]=19948;break;}
        g.useContent(c17);g.tick(0,{&pz});
        const auto armorBefore=localStatAuraBonus(pz,*c17,true);
        std::string msg;
        if(!g.execute(pz,{LocalAction::UseItem,0,19948},{&pz},msg)){std::cerr<<"badge: "<<msg<<"\n";std::abort();}
        const auto stacks=[&]()->unsigned{for(const auto& a:pz.statAuras)if(a.spellId==24575&&a.remainingMs)return a.stacks;return 0;};
        assert(stacks()==10&&localStatAuraBonus(pz,*c17,true)==armorBefore+2000);
        LocalRealmNpc m=rewardNpc();m.level=60;m.health=m.maxHealth=1000000;m.targetGuid=pz.guid;m.threat[0]={pz.guid,1000000};
        m.attackTimer=0.f;m.spawnId=21;m.guid=0xf130000000000000ULL|m.spawnId;
        c17->spawns.push_back({m.spawnId,m.entry,m.mapId,m.x,m.y,m.z,m.orientation});
        g.setRemoteNpcs({m});
        const auto hits=[&]{unsigned k=0;for(const auto& e:g.combatEvents())if(e.kind==LocalCombatEventKind::NpcMelee&&e.target==pz.guid&&e.effective)++k;return k;};
        for(unsigned i=0;i<200&&!hits();++i){pz.health=pz.maxHealth;g.tick(.1f,{&pz});}
        assert(hits()>=1&&stacks()<10&&stacks()+hits()>=10);
    }
    std::cout<<"PASS stack builders: the Hero Badge's ten Brittle Armor stacks, one taken away by each hit taken\n";
    // P13 an on-use buff's proc charge: Consume Life 33014 (Fetish of the Fallen 27416) - the next kill that yields experience
    // casts Consume Life 33015 (HEAL 900) on the holder and spends the aura's one charge (Aura::DropCharge removes it).
    {
        for(const auto [id,child]:{std::pair<uint32_t,uint32_t>{33012,33013},{33014,33015}}) {
            const auto* aura=find(id);
            assert(aura&&aura->unsupportedReason.empty()&&aura->itemProcSpell==child&&aura->itemProcFlags==0x2u&&aura->itemProcCharges==1);
            assert(find(child)&&find(child)->unsupportedReason.empty());
        }
        auto c18=rewardContent();c18->spells.push_back(*find(33014));c18->spells.push_back(*find(33015));
        std::sort(c18->spells.begin(),c18->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition fetish;fetish.id=27416;fetish.name="Fetish of the Fallen";fetish.inventoryType=12;fetish.stack=1;c18->items.push_back(fetish);
        std::sort(c18->items.begin(),c18->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        c18->npcs[0].level=70;c18->npcs[0].id=628; // a catalog creature (localNpcExperienceTargetEligible reads its type and flags)
        LocalGameplay g;g.useContent(c18);
        auto pf=rewardPlayer(37);pf.classId=1;pf.race=1;pf.level=70;pf.health=1000;pf.maxHealth=20000;pf.inventory={{27416,1}};
        for(size_t slot=0;slot<pf.equipment.size();++slot)if(localEquipmentFits(12,0,slot)){pf.equipment[slot]=27416;break;}
        g.tick(0,{&pf});
        std::string msg;
        if(!g.execute(pf,{LocalAction::UseItem,0,27416},{&pf},msg)){std::cerr<<"fetish: "<<msg<<"\n";std::abort();}
        const auto held=[&]{for(const auto& a:pf.statAuras)if(a.spellId==33014&&a.remainingMs)return true;return false;};
        assert(held());
        auto victim=rewardNpc();victim.level=70;victim.entry=628;
        const auto before=pf.health;
        rewardKill(g,pf,{&pf},victim);
        for(int i=0;i<4;++i)g.tick(.05f,{&pf});
        if(held()||pf.health<before+900){std::cerr<<"consume: held "<<held()<<" health "<<pf.health<<" before "<<before<<"\n";std::abort();}
    }
    std::cout<<"PASS item proc charge: Consume Life healed 900 on the kill and went with its one charge\n";
    // P13 the set procs' cast-time modifiers: Netherwind Focus 22007 -> 22008 (-10 s on the mage's mask 0x61400035, one charge from
    // SpellInfoCorrections, spell_proc's ProcFlags; its OVERRIDE_CLASS_SCRIPTS 4081 inert), Greater Heal Discount 37568 -> Flexibility
    // 37565 (-100 ms on Greater Heal for 15 s, no charge: no proc entry; its override 5510 inert), the paladin T10 holy 4P 70756 ->
    // Holiness 70757 (-300 ms on Holy Light, one charge; its unscripted DUMMY inert).
    {
        for(const auto [parent,child]:{std::pair<uint32_t,uint32_t>{22007,22008},{37568,37565},{70756,70757}}) {
            const auto* p0=find(parent);assert(p0&&p0->unsupportedReason.empty()&&p0->itemProcSpell==child);
        }
        const auto modifier=[&](uint32_t id,int32_t amount,uint32_t mask0,uint8_t charges) {
            const auto* d=find(id);
            assert(d&&d->unsupportedReason.empty()&&d->buffTimedSpellMods&&d->spellModCharges==charges);
            const auto& m=d->passiveCastModifiers[0];
            assert(m.active&&m.operation==10&&!m.percentage&&m.amount==amount&&m.mask[0]==mask0);
        };
        modifier(22008,-10000,0x61400035u,1);modifier(37565,-100,0x1000u,0);modifier(70757,-300,0x80000000u,1);
        // P13 Battlegear of Might 21838: PROC_FLAG_TAKEN_DAMAGE alone, 20 % -> 29478 (ENERGIZE 10 rage at the wearer).
        const auto* might=find(21838);const auto* rage=find(29478);
        assert(might&&might->unsupportedReason.empty()&&might->itemProcSpell==29478&&might->itemProcFlags==0x100000u&&might->itemProcChance==20);
        assert(rage&&rage->unsupportedReason.empty()&&rage->energizeOther);
    }
    std::cout<<"PASS set proc cast-time modifiers: Netherwind Focus, Flexibility and Holiness decoded with their charges\n";
    // P13 spell_pal_blessing_of_faith (37877): the user's class picks Blessing of Lower City (paladin 37879: cost -22 of its mask, 15 s);
    // a warrior gets nothing. spell_item_gnomish_battle_chicken (23133): the Battle Chicken guardian 13166 at the user.
    {
        const auto* faith=find(37877);
        assert(faith&&faith->unsupportedReason.empty()&&faith->itemClassSpells==(std::array<uint32_t,4>{37878u,37879u,37880u,37881u})&&localItemOnUseShape(*faith));
        for(const uint32_t id:{37878u,37879u,37880u,37881u}) {
            const auto* b=find(id);
            assert(b&&b->unsupportedReason.empty()&&b->buffTimedSpellMods&&b->passiveCastModifiers[0].operation==14&&b->passiveCastModifiers[0].amount==-22);
        }
        const auto* chicken=find(23133);const auto* summon=find(13166);
        assert(chicken&&chicken->unsupportedReason.empty()&&chicken->itemTriggerSpells[0]==13166&&summon&&summon->summonGuardianAtCaster);
        auto c19=rewardContent();c19->spells.push_back(*faith);for(const uint32_t id:{37878u,37879u,37880u,37881u})c19->spells.push_back(*find(id));
        std::sort(c19->spells.begin(),c19->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition book;book.id=30841;book.name="Lower City Prayerbook";book.inventoryType=12;book.stack=1;c19->items.push_back(book);
        std::sort(c19->items.begin(),c19->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c19);
        for(const auto [classId,expected]:{std::pair<uint8_t,uint32_t>{2,37879},{1,0}}) {
            auto pb=rewardPlayer(38+classId);pb.classId=classId;pb.race=1;pb.level=70;pb.health=pb.maxHealth=5000;pb.mana=pb.maxMana=5000;
            pb.inventory={{30841,1}};
            for(size_t slot=0;slot<pb.equipment.size();++slot)if(localEquipmentFits(12,0,slot)){pb.equipment[slot]=30841;break;}
            g.tick(0,{&pb});
            std::string msg;
            if(!g.execute(pb,{LocalAction::UseItem,0,30841},{&pb},msg)){std::cerr<<"faith: "<<msg<<"\n";std::abort();}
            const bool blessed=std::any_of(pb.statAuras.begin(),pb.statAuras.end(),[](const auto& a){return a.spellId>=37878&&a.spellId<=37881&&a.remainingMs;});
            assert(expected?std::any_of(pb.statAuras.begin(),pb.statAuras.end(),[&](const auto& a){return a.spellId==expected&&a.remainingMs;}):!blessed);
        }
    }
    std::cout<<"PASS Blessing of Faith: the paladin's Blessing of Lower City, nothing for a warrior; the Battle Chicken's guardian decoded\n";
    // P13 Persistent Shield 26467 (spell_item_persistent_shield): a done magic heal shields the healed unit with 26470 for 15 % of
    // the heal, a stronger shield of the holder kept; Goblin Gumbo 42760: an inert timed aura (its 42755 is an unscripted DUMMY).
    {
        const auto* brooch=find(26467);const auto* shield=find(26470);
        assert(brooch&&brooch->unsupportedReason.empty()&&brooch->healEchoShieldSpell==26470&&brooch->healEchoShieldPct==15&&brooch->healEchoShieldReplace);
        assert(!brooch->itemProcSpell&&localItemOnUseShape(*brooch));
        assert(shield&&shield->unsupportedReason.empty()&&shield->customAbsorbAmount);
        const auto* gumbo=find(42760);
        assert(gumbo&&gumbo->unsupportedReason.empty()&&gumbo->buffInertDummy&&!gumbo->itemProcSpell&&localItemOnUseShape(*gumbo));
    }
    std::cout<<"PASS Persistent Shield and Goblin Gumbo decoded\n";
    // P13 E: spell_item_magic_dust (Sleep 1090), Expedition Flare 32027 (unscripted SCRIPT_EFFECT + DUMMY), the P15 item-use arms'
    // Tricky Treat 44436 / Shoot Air Rifle 67533, and Mingo's Fortune Giblets' Food 40768 (its 25 s tick: 40802's random fortune).
    {
        const auto* dust=find(1090);
        assert(dust&&dust->unsupportedReason.empty()&&dust->itemMagicDust&&dust->controlProfile&&localItemOnUseShape(*dust));
        // chance = 100 - min<uint8>(100, uint8(level - 30 * r)): below 30 never prevented; level 60, r 3: uint8(-30) 226 -> chance 0;
        // r 10: uint8(-240) 16 -> chance 84.
        assert(!localMagicDustPreventsAura(29,3,99)&&localMagicDustPreventsAura(60,3,0));
        assert(!localMagicDustPreventsAura(60,10,83)&&localMagicDustPreventsAura(60,10,84));
        const auto* flare=find(32027);
        assert(flare&&flare->unsupportedReason.empty()&&flare->inertDummyEffect&&!localItemTriggers(*flare)&&localItemOnUseShape(*flare));
        for(const uint32_t id:{44436u,67533u}){const auto* use=find(id);assert(use&&use->unsupportedReason.empty()&&use->itemRuntimeUse&&localItemOnUseShape(*use));}
        const auto* giblets=find(40768);const auto* generator=find(40802);
        assert(giblets&&giblets->unsupportedReason.empty()&&giblets->itemPeriodicTriggerSpell==40802&&giblets->itemPeriodicTriggerMs==25000);
        assert(generator&&generator->unsupportedReason.empty()&&generator->itemRandomCast&&localItemRandomCastCreatesOnly(40802));
        assert(localItemRandomCast(40802)->count==20&&localServerCreateItemSpell(40804)->item==32688&&localServerCreateItemSpell(40923)->item==32713);
        // Magic Dust at a level 1 creature: no gate, the sleep lands.
        {
            auto cd=rewardContent();cd->spells.push_back(*dust);
            std::sort(cd->spells.begin(),cd->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            {LocalItemDefinition it;it.id=2091;it.name="Magic Dust";it.stack=20;cd->items.push_back(it);}
            std::sort(cd->items.begin(),cd->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            cd->npcs[0].level=1;cd->npcs[0].health=100000;cd->npcs[0].damage=1;
            LocalGameplay g;g.seedGameObjectRandom(7);
            auto pd=rewardPlayer(58);pd.level=30;pd.race=1;pd.classId=1;pd.health=pd.maxHealth=100000;pd.inventory={{2091,5}};
            LocalRealmNpc m=rewardNpc();m.level=1;m.health=m.maxHealth=100000;m.spawnId=60;m.guid=0xf130000000000000ULL|60;m.x=m.homeX=10.f;m.y=m.homeY=0.f;
            m.targetGuid=pd.guid;m.threat[0]={pd.guid,1000}; // engaged with the user, as the control tests' creatures (no evade)
            cd->spawns.push_back({m.spawnId,m.entry,m.mapId,m.x,m.y,m.z,m.orientation});
            g.useContent(cd);g.tick(0,{&pd});g.setRemoteNpcs({m});
            std::string msg;
            if(!g.execute(pd,{LocalAction::UseItem,m.guid,2091},{&pd},msg)){std::cerr<<"magic dust: "<<msg<<"\n";std::abort();}
            for(int i=0;i<10;++i)g.tick(.25f,{&pd}); // its 1.5 s cast
            bool slept=false;for(const auto& n:g.npcs())if(n.guid==m.guid)for(const auto& ctl:n.controls)slept=slept||ctl.spellId==1090;
            if(!slept)for(const auto& n:g.npcs())std::cerr<<"magic dust: npc "<<n.guid<<" controls="<<n.controls.size()<<" target="<<n.targetGuid<<"\n";
            assert(slept);
        }
        // Mingo's Fortune Giblets: eaten 25 s, one fortune of the twenty in the bags.
        {
            auto cm=rewardContent();cm->spells.push_back(*giblets);cm->spells.push_back(*generator);
            std::sort(cm->spells.begin(),cm->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            {LocalItemDefinition it;it.id=32686;it.name="Mingo's Fortune Giblets";it.stack=20;cm->items.push_back(it);}
            for(uint32_t id=32688;id<=32713;++id){LocalItemDefinition fortune;fortune.id=id;fortune.name="Mingo's Fortune";fortune.stack=1;cm->items.push_back(fortune);}
            std::sort(cm->items.begin(),cm->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            LocalGameplay g;g.useContent(cm);
            auto pm=rewardPlayer(59);pm.classId=1;pm.race=1;pm.level=70;pm.health=pm.maxHealth=10000;pm.inventory={{32686,1}};
            g.tick(.05f,{&pm});
            std::string msg;
            if(!g.execute(pm,{LocalAction::UseItem,0,32686},{&pm},msg)){std::cerr<<"giblets: "<<msg<<"\n";std::abort();}
            const auto fortunes=[&]{uint32_t n=0;for(const auto& st:pm.inventory)if(st.itemId>=32688&&st.itemId<=32713)n+=st.count;return n;};
            for(int i=0;i<96;++i)g.tick(.25f,{&pm});
            assert(!fortunes()); // 24 s: no tick yet
            for(int i=0;i<8;++i)g.tick(.25f,{&pm});
            assert(fortunes()==1);
        }
        // Overseer Disguise 38157: FORCE_REACTION 1016 friendly and TRANSFORM 21981 for 3 min; its 2 charges on done positive spells never
        // drop (TRANSFORM's CheckEffectProc wants damage).
        {
            const auto* disguise=find(38157);
            assert(disguise&&disguise->unsupportedReason.empty()&&disguise->characterForcedReaction&&disguise->npcForcedReactionCount==1&&
                   disguise->npcForcedReactions[0].faction==1016&&disguise->npcForcedReactions[0].rank==4&&disguise->buffTransformEntry==21981&&
                   disguise->durationMs==180000&&!disguise->itemProcSpell&&localItemOnUseShape(*disguise));
            auto co=rewardContent();co->spells.push_back(*disguise);
            std::sort(co->spells.begin(),co->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            {LocalItemDefinition it;it.id=31122;it.name="Overseer Disguise";it.stack=1;co->items.push_back(it);}
            std::sort(co->items.begin(),co->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            LocalGameplay g;g.useContent(co);
            auto po=rewardPlayer(61);po.classId=1;po.race=1;po.level=70;po.health=po.maxHealth=10000;po.inventory={{31122,1}};
            g.tick(.05f,{&po});
            assert(localPlayerForcedRank(po,*co,1016)<0);
            std::string msg;
            if(!g.execute(po,{LocalAction::UseItem,0,31122},{&po},msg)){std::cerr<<"overseer disguise: "<<msg<<"\n";std::abort();}
            for(int i=0;i<8;++i)g.tick(.25f,{&po});
            assert(localPlayerForcedRank(po,*co,1016)==4);
        }
    }
    std::cout<<"PASS P13 E: Magic Dust's level gate and sleep, Expedition Flare inert, Tricky Treat / Air Rifle by their item, Mingo's fortune at 25 s, Overseer Disguise friendly to 1016\n";
    // P13 W14: Bright Flare 60983 (item 44576): MOD_FEAR 10 s and an inert MOD_INCREASE_SPEED -71 at TARGET_UNIT_TARGET_ANY, whose
    // conditions row allows only the Cavedweller Worg 30164 (localItemTargetEntry): another creature is SPELL_FAILED_BAD_TARGETS.
    {
        const auto* flare=find(60983);
        assert(flare&&flare->unsupportedReason.empty()&&flare->controlProfile&&flare->durationMs==10000&&localItemHostileShape(*flare)&&localItemOnUseShape(*flare));
        auto cf=rewardContent();cf->spells.push_back(*flare);
        std::sort(cf->spells.begin(),cf->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {LocalItemDefinition it;it.id=44576;it.name="Bright Flare";it.stack=20;cf->items.push_back(it);}
        std::sort(cf->items.begin(),cf->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        cf->npcs[0].level=70;cf->npcs[0].health=100000;cf->npcs[0].damage=1;
        {auto def=cf->npcs[0];def.id=30164;def.name="Cavedweller Worg";cf->npcs.push_back(def);}
        std::sort(cf->npcs.begin(),cf->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.seedGameObjectRandom(7);
        auto pf=rewardPlayer(62);pf.level=70;pf.race=1;pf.classId=1;pf.health=pf.maxHealth=100000;pf.inventory={{44576,5}};
        std::vector<LocalRealmNpc> spawned;
        for(const auto& [spawn,entry]:{std::pair<uint32_t,uint32_t>{63,50},{64,30164}}) {
            LocalRealmNpc m=rewardNpc();m.entry=entry;m.level=70;m.health=m.maxHealth=100000;m.spawnId=spawn;m.guid=0xf130000000000000ULL|spawn;
            m.x=m.homeX=6.f;m.y=m.homeY=spawn==63?2.f:-2.f;m.targetGuid=pf.guid;m.threat[0]={pf.guid,1000};
            cf->spawns.push_back({m.spawnId,m.entry,m.mapId,m.x,m.y,m.z,m.orientation});spawned.push_back(m);
        }
        g.useContent(cf);g.tick(0,{&pf});g.setRemoteNpcs(spawned);
        std::string msg;
        assert(!g.execute(pf,{LocalAction::UseItem,spawned[0].guid,44576},{&pf},msg)&&msg=="Invalid target");
        if(!g.execute(pf,{LocalAction::UseItem,spawned[1].guid,44576},{&pf},msg)){std::cerr<<"bright flare: "<<msg<<"\n";std::abort();}
        for(int i=0;i<10;++i)g.tick(.25f,{&pf}); // its 1.5 s cast
        bool feared=false;for(const auto& n:g.npcs())if(n.guid==spawned[1].guid)for(const auto& ctl:n.controls)feared=feared||ctl.spellId==60983;
        if(!feared)for(const auto& n:g.npcs())std::cerr<<"bright flare: npc "<<n.guid<<" controls="<<n.controls.size()<<"\n";
        assert(feared);
    }
    std::cout<<"PASS P13 W14: Bright Flare fears the Cavedweller Worg alone\n";
    // P13 W14: the Fire Ruby 20036's Chaos Fire 24389: ENERGIZE 1-500 mana and MOD_DAMAGE_DONE fire +100 for 60 s, one charge whose
    // spell_proc row (SchoolMask 4, phase CAST) the next fire spell cast spends - not a physical one.
    {
        const auto* chaos=find(24389);
        assert(chaos&&chaos->unsupportedReason.empty()&&chaos->itemBuffCharges==1&&chaos->proc.effect==LocalProcEffect::ConsumeOwnerAuraCharge&&
               chaos->proc.triggerSchoolMask==4&&chaos->proc.phaseMask==1&&chaos->energizeMana&&chaos->durationMs==60000&&localItemOnUseShape(*chaos));
        auto cc=rewardContent();cc->spells.push_back(*chaos);
        cc->spells[0].schoolMask=1;
        {auto fire=cc->spells[0];fire.id=2;fire.name="Fire hit";fire.schoolMask=4;cc->spells.push_back(fire);}
        std::sort(cc->spells.begin(),cc->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {LocalItemDefinition it;it.id=20036;it.name="Fire Ruby";it.stack=1;it.inventoryType=12;cc->items.push_back(it);}
        std::sort(cc->items.begin(),cc->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        cc->npcs[0].level=60;cc->npcs[0].health=1000000;cc->npcs[0].damage=1;
        LocalGameplay g;
        auto pc=rewardPlayer(65);pc.classId=8;pc.race=1;pc.level=60;pc.resourceType=LocalResourceType::Mana;pc.maxMana=5000;pc.mana=1000;
        pc.knownSpells={1,2};pc.inventory={{20036,1}};pc.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket1)]=20036;pc.health=pc.maxHealth=100000;
        LocalRealmNpc m=rewardNpc();m.level=60;m.health=m.maxHealth=1000000;m.x=m.homeX=5.f;
        g.useContent(cc);g.tick(0,{&pc});g.setRemoteNpcs({m});
        std::string msg;
        if(!g.execute(pc,{LocalAction::UseItem,0,20036},{&pc},msg)){std::cerr<<"fire ruby: "<<msg<<"\n";std::abort();}
        const auto held=[&]{for(const auto& a:pc.statAuras)if(a.spellId==24389&&a.remainingMs)return true;return false;};
        if(!held()||pc.mana<=1000)std::cerr<<"fire ruby: held="<<held()<<" mana="<<pc.mana<<"\n";
        assert(held()&&pc.mana>1000);
        g.tick(1.6f,{&pc});pc.globalCooldownMs=0;
        if(!g.execute(pc,{LocalAction::CastSpell,m.guid,1},{&pc},msg)){std::cerr<<"physical hit: "<<msg<<"\n";std::abort();}
        g.tick(.25f,{&pc});
        assert(held()); // a physical spell: SchoolMask 4 refuses the proc
        g.tick(1.6f,{&pc});pc.globalCooldownMs=0;
        if(!g.execute(pc,{LocalAction::CastSpell,m.guid,2},{&pc},msg)){std::cerr<<"fire hit: "<<msg<<"\n";std::abort();}
        g.tick(.25f,{&pc});
        assert(!held());
    }
    std::cout<<"PASS P13 W14: Chaos Fire's mana and fire charge, spent by a fire spell alone\n";
    // P13 W14: Experimental Mixture 49736 (item 37925): the companion turns into 27865 and the first 30 s tick of its periodic
    // INSTAKILL 49763 kills it.
    {
        const auto* mixture=find(49736);
        assert(mixture&&mixture->unsupportedReason.empty()&&mixture->inertUnitAura==90&&mixture->companionTransformEntry==27865&&
               mixture->companionKillMs==30000&&mixture->durationMs==90000&&localItemOnUseShape(*mixture));
        // An endless companion (the Bombay Cat 10673, SUMMON 7385 - a figurine's would despawn on its own timer).
        LocalSpellDefinition cat;cat.id=10673;cat.clientSpell=true;cat.allowableClasses=0x5ffu;
        {detail::ClientSpellTables ct;ct.spells=t("Spell");ct.ranges=t("SpellRange");ct.casts=t("SpellCastTimes");ct.durations=t("SpellDuration");
         ct.radii=t("SpellRadius");ct.summons=t("SummonProperties");ct.ready=true;
         ct.buildIndex(ct.spells,ct.spellIndex);ct.buildIndex(ct.ranges,ct.rangeIndex);ct.buildIndex(ct.casts,ct.castIndex);ct.buildIndex(ct.durations,ct.durationIndex);
         ct.buildIndex(ct.radii,ct.radiusIndex);ct.buildIndex(ct.summons,ct.summonIndex);
         const auto row=detail::ClientSpellTables::lookup(ct.spellIndex,10673);assert(row>=0&&detail::decodeClientSpell(ct,uint32_t(row),cat));}
        cat.castTimeMs=0;assert(cat.companionEntry==7385&&!cat.companionDurationMs);
        auto cm=rewardContent();cm->spells.push_back(cat);cm->spells.push_back(*mixture);
        std::sort(cm->spells.begin(),cm->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {auto def=cm->npcs[0];def.id=7385;def.name="Bombay Cat";def.loot.clear();cm->npcs.push_back(def);}
        std::sort(cm->npcs.begin(),cm->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {LocalItemDefinition it;it.id=37925;it.name="Experimental Mixture";it.stack=20;cm->items.push_back(it);}
        std::sort(cm->items.begin(),cm->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(cm);
        auto u=rewardPlayer(66);u.classId=8;u.race=1;u.level=60;u.resourceType=LocalResourceType::Mana;u.mana=u.maxMana=5000;
        u.inventory={{37925,2}};u.knownSpells.push_back(10673);
        std::string message;
        assert(!g.execute(u,{LocalAction::UseItem,0,37925},{&u},message)&&message=="You have no companion");
        if(!g.execute(u,{LocalAction::CastSpell,u.guid,10673},{&u},message)){std::cerr<<"cat: "<<message<<"\n";std::abort();}
        g.tick(.25f,{&u});
        const auto companion=[&]()->const LocalRealmNpc*{for(const auto& n:g.npcs())if(n.entry==7385&&n.npcCompanion&&n.npcSummoner==u.guid&&!n.npcUnsummoned)return &n;return nullptr;};
        assert(companion()&&!companion()->dead);
        const uint32_t before=companion()->displayId;
        if(!g.execute(u,{LocalAction::UseItem,0,37925},{&u},message)){std::cerr<<"experimental mixture: "<<message<<"\n";std::abort();}
        g.tick(.25f,{&u});
        assert(companion()&&!companion()->dead&&companion()->displayId!=before);
        for(int i=0;i<29*4;++i)g.tick(.25f,{&u});
        assert(companion()&&!companion()->dead); // 29.5 s
        for(int i=0;i<4;++i)g.tick(.25f,{&u});
        assert(!companion()||companion()->dead);
    }
    std::cout<<"PASS P13 W14: Experimental Mixture transforms the companion, its 30 s tick kills it\n";
    // P13 W14: the worn Sunwell Blade 22783's Sunwell Torrent 28516: a 5 s channel of 100 arcane a second and a silence at Dar'Khan
    // Drathir 16329 alone (its conditions row); the silence goes with the channel.
    {
        const auto* torrent=find(28516);
        assert(torrent&&torrent->unsupportedReason.empty()&&torrent->channelProfile==27&&torrent->periodicDamage==100&&torrent->periodicIntervalMs==1000&&
               torrent->controlProfile==2&&torrent->durationMs==5000&&localItemHostileShape(*torrent)&&localItemOnUseShape(*torrent));
        auto ct=rewardContent();ct->spells.push_back(*torrent);
        std::sort(ct->spells.begin(),ct->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {LocalItemDefinition it;it.id=22783;it.name="Sunwell Blade";it.stack=1;it.inventoryType=13;ct->items.push_back(it);}
        std::sort(ct->items.begin(),ct->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        ct->npcs[0].level=20;ct->npcs[0].health=100000;ct->npcs[0].damage=1;
        {auto def=ct->npcs[0];def.id=16329;def.name="Dar'Khan Drathir";ct->npcs.push_back(def);}
        std::sort(ct->npcs.begin(),ct->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.seedGameObjectRandom(5);
        auto pt=rewardPlayer(67);pt.level=20;pt.race=1;pt.classId=1;pt.health=pt.maxHealth=100000;pt.inventory={{22783,1}};
        for(size_t slot=0;slot<pt.equipment.size();++slot)if(localEquipmentFits(13,0,slot)){pt.equipment[slot]=22783;break;}
        std::vector<LocalRealmNpc> spawned;
        for(const auto& [spawn,entry]:{std::pair<uint32_t,uint32_t>{68,50},{69,16329}}) {
            LocalRealmNpc m=rewardNpc();m.entry=entry;m.level=20;m.health=m.maxHealth=100000;m.spawnId=spawn;m.guid=0xf130000000000000ULL|spawn;
            m.x=m.homeX=8.f;m.y=m.homeY=spawn==68?2.f:-2.f;m.targetGuid=pt.guid;m.threat[0]={pt.guid,1000};m.attackTimer=60.f; // no swing in the window: a hit would push the channel back (Spell::DelayedChannel)
            ct->spawns.push_back({m.spawnId,m.entry,m.mapId,m.x,m.y,m.z,m.orientation});spawned.push_back(m);
        }
        g.useContent(ct);g.tick(0,{&pt});g.setRemoteNpcs(spawned);
        std::string msg;
        assert(!g.execute(pt,{LocalAction::UseItem,spawned[0].guid,22783},{&pt},msg)&&msg=="Invalid target");
        if(!g.execute(pt,{LocalAction::UseItem,spawned[1].guid,22783},{&pt},msg)){std::cerr<<"sunwell torrent: "<<msg<<"\n";std::abort();}
        const auto silenced=[&]{for(const auto& n:g.npcs())if(n.guid==spawned[1].guid)for(const auto& ctl:n.controls)if(ctl.spellId==28516)return true;return false;};
        const uint64_t base=g.overwrittenCombatEvents();
        const auto ticks=[&]{unsigned k=0;for(const auto& e:g.combatEvents())if(e.spell==28516&&e.kind==LocalCombatEventKind::PeriodicDamage&&e.target==spawned[1].guid)++k;return k;};
        g.tick(.25f,{&pt});
        if(!pt.castChanneling||pt.castingSpellId!=28516||!silenced())std::cerr<<"sunwell torrent: channeling="<<pt.castChanneling<<" spell="<<pt.castingSpellId<<" silenced="<<silenced()<<"\n";
        assert(pt.castChanneling&&pt.castingSpellId==28516&&silenced());
        for(int i=0;i<9;++i)g.tick(.25f,{&pt});
        if(ticks()<2)std::cerr<<"sunwell torrent: ticks="<<ticks()<<"\n";
        assert(g.overwrittenCombatEvents()==base&&ticks()>=2&&silenced()&&pt.castChanneling);
        for(int i=0;i<14;++i)g.tick(.25f,{&pt});
        assert(!pt.castChanneling&&!silenced()&&ticks()>=4);
    }
    std::cout<<"PASS P13 W14: Sunwell Torrent channels its damage and silence at Dar'Khan alone\n";
    // P13 W14: the set procs whose PROC_TRIGGER_SPELL carries a negative amount HandleProcTriggerSpellAuraProc never reads:
    // Recuced Holy Light Cast Time 37189 (-251) -> Enlightenment 43837 (-500 ms on Holy Light, one charge) and Bleed Cost
    // Reduction 60176 (-51) -> Spirits of the Lost 61571 (the next ability's rage cost -5, one charge).
    {
        for(const auto [parent,child]:{std::pair<uint32_t,uint32_t>{37189,43837},{60176,61571}}) {
            const auto* p0=find(parent);
            if(!p0||!p0->unsupportedReason.empty())std::cerr<<parent<<": "<<(p0?p0->unsupportedReason:std::string("missing"))<<"\n";
            assert(p0&&p0->unsupportedReason.empty()&&p0->itemProcSpell==child);
            const auto* c0=find(child);
            assert(c0&&c0->unsupportedReason.empty()&&c0->buffTimedSpellMods&&c0->spellModCharges==1);
        }
        const auto& m=find(43837)->passiveCastModifiers[0];
        assert(m.active&&m.operation==10&&!m.percentage&&m.amount==-500&&m.mask[0]==0x80000000u);
    }
    std::cout<<"PASS P13 W14: Recuced Holy Light Cast Time and Bleed Cost Reduction decoded with their charged children\n";
    // P13 W14: the Arcane Infused Gem 19336's Arcane Infused 23721: one charge for 10 s whose spell_proc row (family 9, mask 0x800)
    // only an Arcane Shot spends - Arcane Detonation 23722 then hits the enemies within 8 yd of the shot's target.
    {
        const auto* infused=find(23721);const auto* detonation=find(23722);
        assert(infused&&infused->unsupportedReason.empty()&&infused->itemProcSpell==23722&&infused->itemProcCharges==1&&infused->itemProcFamily==9&&
               infused->itemProcFamilyMask[0]==0x800u&&localItemOnUseShape(*infused));
        assert(detonation&&detonation->unsupportedReason.empty()&&detonation->damage&&detonation->areaKind==1&&detonation->areaAtTarget);
        auto ca=rewardContent();ca->spells.push_back(*infused);ca->spells.push_back(*detonation);
        ca->spells[0].schoolMask=64;ca->spells[0].spellFamily=9;ca->spells[0].spellFamilyFlags={0x1u,0u,0u};
        {auto shot=ca->spells[0];shot.id=2;shot.name="Arcane Shot";shot.spellFamilyFlags={0x800u,0u,0u};ca->spells.push_back(shot);}
        std::sort(ca->spells.begin(),ca->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {LocalItemDefinition it;it.id=19336;it.name="Arcane Infused Gem";it.stack=1;it.inventoryType=12;ca->items.push_back(it);}
        std::sort(ca->items.begin(),ca->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        ca->npcs[0].level=60;ca->npcs[0].health=1000000;ca->npcs[0].damage=1;
        // The hit rolls come from the clock-seeded meleeRandom: a run whose Arcane Detonation missed the shot's target ended the
        // detonation there (executeCastSpell's explicit-target magic roll; "Spell missed") and never struck the creature beside it.
        // A fixed seed makes the block deterministic: every roll lands.
        LocalGameplay g;g.seedGameObjectRandom(23721);
        auto ph=rewardPlayer(70);ph.classId=3;ph.race=2;ph.level=60;ph.resourceType=LocalResourceType::Mana;ph.mana=ph.maxMana=5000;
        ph.knownSpells={1,2};ph.inventory={{19336,1}};ph.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket1)]=19336;ph.health=ph.maxHealth=100000;
        LocalRealmNpc m=rewardNpc(71);m.level=60;m.health=m.maxHealth=1000000;m.x=m.homeX=10.f;
        LocalRealmNpc near=rewardNpc(72);near.level=60;near.health=near.maxHealth=1000000;near.x=near.homeX=13.f;
        g.useContent(ca);g.tick(0,{&ph});g.setRemoteNpcs({m,near});
        std::string msg;
        if(!g.execute(ph,{LocalAction::UseItem,0,19336},{&ph},msg)){std::cerr<<"arcane infused gem: "<<msg<<"\n";std::abort();}
        const auto held=[&]{for(const auto& a:ph.statAuras)if(a.spellId==23721&&a.remainingMs)return true;return false;};
        const auto detonated=[&](uint64_t guid){for(const auto& e:g.combatEvents())if(e.spell==23722&&e.target==guid)return true;return false;};
        assert(held());
        g.tick(1.6f,{&ph});ph.globalCooldownMs=0;
        if(!g.execute(ph,{LocalAction::CastSpell,m.guid,1},{&ph},msg)){std::cerr<<"other shot: "<<msg<<"\n";std::abort();}
        g.tick(.25f,{&ph});
        assert(held()&&!detonated(m.guid)); // not an Arcane Shot: the family filter refuses it
        g.tick(1.6f,{&ph});ph.globalCooldownMs=0;
        if(!g.execute(ph,{LocalAction::CastSpell,m.guid,2},{&ph},msg)){std::cerr<<"arcane shot: "<<msg<<"\n";std::abort();}
        for(int i=0;i<4;++i)g.tick(.25f,{&ph});
        if(held()||!detonated(m.guid)||!detonated(near.guid))std::cerr<<"arcane infused: held="<<held()<<" target="<<detonated(m.guid)<<" near="<<detonated(near.guid)<<"\n";
        assert(!held()&&detonated(m.guid)&&detonated(near.guid));
    }
    std::cout<<"PASS P13 W14: Arcane Infused's charge goes to an Arcane Shot alone, its Arcane Detonation around the target\n";

    auto c=rewardContent();
    c->spells.push_back(*puncture);
    std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    LocalItemDefinition weapon;weapon.id=9485;weapon.name="Vibroblade";weapon.inventoryType=13;weapon.stack=1;c->items.push_back(weapon);
    std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    auto& def=c->npcs[0];def.health=100000000;def.level=40;def.armor=3000;def.damage=0;
    LocalGameplay game;game.useContent(c);
    auto p=rewardPlayer(1);p.classId=1;p.race=1;p.level=40;p.resourceType=LocalResourceType::Rage;p.maxMana=100;p.mana=0;
    p.health=p.maxHealth=1000000;p.inventory={{9485,1}};p.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=9485;
    p.meleeWeaponMain=9485;p.meleePeriodMain=localMeleeSpeed(p,*c);
    auto n=rewardNpc();n.health=n.maxHealth=100000000;n.level=40;n.x=1;n.targetGuid=0;
    game.setRemoteNpcs({n});
    bool landed=false;unsigned swings=0;
    for(;swings<3000&&!landed;++swings) {
        p.attackTarget=n.guid;p.attackTimer=0;
        game.tick(.001f,{&p});
        for(const auto& m:game.npcs())if(m.guid==n.guid)for(const auto& b:m.npcBuffs)
            if(b.spellId==11791&&b.casterGuid==p.guid){assert(b.resistance==-100&&b.resistanceSchool==1&&b.remainingMs);landed=true;}
    }
    assert(landed);
    std::cout<<"PASS on-hit proc: Puncture Armor landed on the creature after "<<swings<<" swings (flat armor -100 on UNIT_MOD_ARMOR)\n";
    // 4.1897 the attacker's SPELL_AURA_MOD_ENEMY_DODGE (Sunwell Radiance): a creature holding -100 % leaves its victim no dodge.
    {
        LocalRealmPlayer victim=rewardPlayer(2);victim.level=40;victim.x=0;victim.y=0;victim.orientation=0;
        LocalRealmNpc attacker=rewardNpc(20);attacker.level=40;attacker.x=1;attacker.y=0;
        LocalMeleeStats s;s.dodge=100;
        const auto before=localRollNpcMelee(attacker,victim,s,600);
        LocalNpcBuff radiance;radiance.spellId=45769;radiance.indefinite=true;radiance.enemyDodgePct=-100;attacker.npcBuffs.push_back(radiance);
        const auto after=localRollNpcMelee(attacker,victim,s,600);
        assert(before==LocalMeleeOutcome::Dodge&&after!=LocalMeleeOutcome::Dodge);
        std::cout<<"PASS enemy dodge: the victim's 100 % dodge x (1 - 100 %) - the blow is no longer dodged\n";
    }
    // 4.1897 SPELL_AURA_MOD_DISPEL_RESIST on a creature: Purge (370) fails every draw against 100 %, succeeds against none.
    {
        const auto* purge=find(370);
        assert(purge&&purge->unsupportedReason.empty()&&purge->dispelProfile==2);
        LocalSpellDefinition shield;shield.id=900100;shield.name="Creature magic shield";shield.npcOnly=true;shield.dispelType=1;
        shield.npcPositive=true;shield.durationMs=60000;
        const auto run=[&](uint8_t resist)->bool{
            auto c2=rewardContent();c2->spells.push_back(*purge);c2->spells.push_back(shield);
            std::sort(c2->spells.begin(),c2->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            c2->npcs[0].health=1000000;c2->npcs[0].level=40;
            LocalGameplay g;g.useContent(c2);
            auto sh=rewardPlayer(3);sh.classId=7;sh.race=2;sh.level=40;sh.resourceType=LocalResourceType::Mana;sh.mana=sh.maxMana=100000;
            sh.health=sh.maxHealth=100000;sh.knownSpells={370};
            auto m=rewardNpc(30);m.health=m.maxHealth=1000000;m.level=40;m.x=5;
            LocalNpcBuff b;b.spellId=900100;b.indefinite=true;b.casterGuid=m.guid;b.dispelResistPct=resist;m.npcBuffs.push_back(b);
            g.setRemoteNpcs({m});
            // Purge's own hit roll can miss the creature (Unit::MagicSpellHitResult); eight casts leave that out.
            const auto shielded=[&]{for(const auto& x:g.npcs())if(x.guid==m.guid)for(const auto& buff:x.npcBuffs)if(buff.spellId==900100)return true;return false;};
            for(int attempt=0;attempt<8&&shielded();++attempt) {
                std::string message;
                const bool cast=g.execute(sh,{LocalAction::CastSpell,m.guid,370},{&sh},message);
                if(!cast){std::cerr<<"purge: "<<message<<"\n";std::abort();}
                for(int k=0;k<40;++k)g.tick(.05f,{&sh});
            }
            return shielded();
        };
        assert(run(100)&&!run(0));
        std::cout<<"PASS dispel resist: the creature's 100 % SPELL_AURA_MOD_DISPEL_RESIST keeps its shield through Purge, none loses it\n";
    }
    // 4.1898 the Gladiator's Dreadplate Gauntlets' Chains of Ice Frost Rune Refund (62459, spell_proc: SPELLFAMILY_DEATHKNIGHT
    // mask 4): the death knight's Chains of Ice procs Bonus Runic Power 62458 - 5 runic power (50 tenths) at the holder,
    // its two unscripted dummies inert. The fixture's "Chains of Ice" is a hostile magic spell of the family flag.
    {
        const auto* refund=find(62459);
        const auto* bonus=find(62458);
        assert(refund&&refund->unsupportedReason.empty()&&refund->itemProcSpell==62458);
        assert(bonus&&bonus->unsupportedReason.empty()&&bonus->energizeOther==50&&bonus->energizeOtherPower==6&&bonus->inertDummyEffect);
        const auto run=[&](bool gloves)->uint32_t{
            auto c3=rewardContent();c3->spells.push_back(*refund);c3->spells.push_back(*bonus);
            LocalSpellDefinition chains;chains.id=45524;chains.name="Chains of Ice fixture";chains.clientSpell=true;chains.spellFamily=15;
            chains.spellFamilyFlags[0]=4;chains.damage=chains.damageMax=10;chains.schoolMask=16;chains.sourceDamageClass=1;chains.range=30;
            chains.allowableClasses=32;chains.directEffectSlot=0;c3->spells.push_back(chains);
            std::sort(c3->spells.begin(),c3->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            LocalItemDefinition hands;hands.id=40799;hands.name="Gladiator's Dreadplate Gauntlets";hands.inventoryType=10;hands.stack=1;
            c3->items.push_back(hands);std::sort(c3->items.begin(),c3->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            c3->npcs[0].health=1000000;c3->npcs[0].level=80;
            LocalGameplay g;g.useContent(c3);
            auto dk=rewardPlayer(4);dk.classId=6;dk.race=1;dk.level=80;dk.resourceType=LocalResourceType::RunicPower;dk.mana=0;dk.maxMana=100;
            dk.health=dk.maxHealth=100000;dk.knownSpells={45524};
            if(gloves){dk.inventory={{40799,1}};dk.equipment[localEquipmentIndex(LocalEquipmentSlot::Hands)]=40799;}
            auto m=rewardNpc(40);m.health=m.maxHealth=1000000;m.level=80;m.x=5;
            g.setRemoteNpcs({m});
            // The fixture's own hit roll can miss (Unit::MagicSpellHitResult, at least 1 %): up to eight casts, stopping at the
            // first runic power; without the gloves none of them gives any.
            for(int cast=0;cast<8&&!dk.mana;++cast) {
                std::string message;
                if(!g.execute(dk,{LocalAction::CastSpell,m.guid,45524},{&dk},message)){std::cerr<<"chains: "<<message<<"\n";std::abort();}
                for(int i=0;i<40&&!dk.mana;++i)g.tick(.05f,{&dk});
            }
            return dk.mana;
        };
        const auto without=run(false),with=run(true);
        assert(with==without+5);
        std::cout<<"PASS equip proc: Chains of Ice Frost Rune Refund gives 5 runic power from its proc child ("<<without<<" -> "<<with<<")\n";
    }
    // 4.1898 the relic 50179's equip proc 71871 (37 %, PROC_FLAG_DONE_SPELL_MELEE_DMG_CLASS, SPELLFAMILY_PALADIN mask 0x800000):
    // the paladin's family-flagged melee strike at a creature leaves Blessing of Light 71870 on her (+300 healing taken).
    {
        const auto* proc=find(71871);
        const auto* blessing=find(71870);
        assert(proc&&proc->unsupportedReason.empty()&&proc->itemProcSpell==71870&&blessing);
        auto c5=rewardContent();c5->spells.push_back(*proc);c5->spells.push_back(*blessing);
        LocalSpellDefinition strike;strike.id=900200;strike.name="Paladin strike fixture";strike.clientSpell=true;strike.spellFamily=10;
        strike.spellFamilyFlags[0]=0x800000u;strike.damage=strike.damageMax=10;strike.schoolMask=1;strike.sourceDamageClass=2;strike.range=5;
        strike.allowableClasses=2;strike.directEffectSlot=0;c5->spells.push_back(strike);
        std::sort(c5->spells.begin(),c5->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition relic;relic.id=50179;relic.name="Relic 50179";relic.inventoryType=28;relic.stack=1;c5->items.push_back(relic);
        std::sort(c5->items.begin(),c5->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        c5->npcs[0].health=100000000;c5->npcs[0].level=80;c5->npcs[0].damage=0;
        LocalGameplay g;g.useContent(c5);
        auto pal=rewardPlayer(6);pal.classId=2;pal.race=1;pal.level=80;pal.resourceType=LocalResourceType::Mana;pal.mana=pal.maxMana=100000;
        pal.health=pal.maxHealth=100000;pal.knownSpells={900200};pal.inventory={{50179,1}};
        pal.equipment[localEquipmentIndex(LocalEquipmentSlot::Ranged)]=50179;
        auto m=rewardNpc(60);m.health=m.maxHealth=100000000;m.level=80;m.x=1;m.targetGuid=0;
        g.setRemoteNpcs({m});
        const auto held=[&]{for(const auto& a:pal.statAuras)if(a.spellId==71870&&a.remainingMs)return true;return false;};
        unsigned casts=0;
        for(;casts<200&&!held();++casts){
            std::string message;
            if(!g.execute(pal,{LocalAction::CastSpell,m.guid,900200},{&pal},message)){std::cerr<<"strike: "<<message<<"\n";std::abort();}
            for(int i=0;i<40;++i)g.tick(.05f,{&pal});
        }
        assert(held());
        std::cout<<"PASS equip proc: the paladin's strike left Blessing of Light on her after "<<casts<<" casts\n";
    }
    // 4.1898 the Masterwork Stormhammer's Chain Lightning 16921 (2.0 PPM): ChainTarget 3, 10 yd jumps of x0.7 -
    // the struck creature and two more within reach take its nature damage, the fourth stays untouched.
    {
        const auto* chain=find(16921);
        assert(chain&&chain->unsupportedReason.empty()&&chain->chainTargets==3&&chain->chainMultiplierPermille==700&&chain->chainRadius==10.f);
        auto c4=rewardContent();c4->spells.push_back(*chain);
        std::sort(c4->spells.begin(),c4->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition hammer;hammer.id=12794;hammer.name="Masterwork Stormhammer";hammer.inventoryType=13;hammer.stack=1;c4->items.push_back(hammer);
        std::sort(c4->items.begin(),c4->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        auto& d4=c4->npcs[0];d4.health=100000000;d4.level=60;d4.damage=0;
        LocalGameplay g;g.useContent(c4);
        auto w=rewardPlayer(5);w.classId=1;w.race=1;w.level=60;w.resourceType=LocalResourceType::Rage;w.maxMana=100;w.mana=0;
        w.health=w.maxHealth=1000000;w.inventory={{12794,1}};w.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=12794;
        w.meleeWeaponMain=12794;w.meleePeriodMain=localMeleeSpeed(w,*c4);
        std::vector<LocalRealmNpc> pack;
        for(unsigned k=0;k<4;++k){auto m=rewardNpc(50+k);m.health=m.maxHealth=100000000;m.level=60;m.x=1.f+(k?6.f*float(k):0.f);m.targetGuid=0;pack.push_back(m);}
        g.setRemoteNpcs(pack);
        const auto hurt=[&](size_t k){for(const auto& m:g.npcs())if(m.guid==pack[k].guid)return m.health<m.maxHealth;return false;};
        unsigned swings=0;
        for(;swings<3000&&!(hurt(1)&&hurt(2));++swings){w.attackTarget=pack[0].guid;w.attackTimer=0;g.tick(.001f,{&w});}
        assert(hurt(1)&&hurt(2)&&!hurt(3));
        std::cout<<"PASS chain proc: Chain Lightning jumped from the struck creature to the next two within 10 yd after "<<swings<<" swings, not a fourth\n";
    }
    // 4.1899 Seeping Willow 17196 (item 12969, 1.0 PPM): PERIODIC_DAMAGE 20 every 3 s and every stat -20 on each enemy within
    // 8 yd of the wielder for 30 s - a creature beside the struck one holds both and takes the ticks, one at 20 yd neither.
    {
        const auto* willow=find(17196);
        assert(willow&&willow->unsupportedReason.empty()&&willow->areaKind==1&&willow->areaRadius==8.f&&willow->periodicDamage==20&&
               willow->periodicIntervalMs==3000&&willow->debuffStatFlat==-20);
        auto c6=rewardContent();c6->spells.push_back(*willow);
        std::sort(c6->spells.begin(),c6->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition blade;blade.id=12969;blade.name="Seeping Willow";blade.inventoryType=17;blade.stack=1;c6->items.push_back(blade);
        std::sort(c6->items.begin(),c6->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        auto& d6=c6->npcs[0];d6.health=100000000;d6.level=60;d6.damage=0;
        LocalGameplay g;g.useContent(c6);
        auto w=rewardPlayer(7);w.classId=1;w.race=1;w.level=60;w.resourceType=LocalResourceType::Rage;w.maxMana=100;w.mana=0;
        w.health=w.maxHealth=1000000;w.inventory={{12969,1}};w.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=12969;
        w.meleeWeaponMain=12969;w.meleePeriodMain=localMeleeSpeed(w,*c6);
        std::vector<LocalRealmNpc> pack;
        for(unsigned k=0;k<3;++k){auto m=rewardNpc(70+k);m.health=m.maxHealth=100000000;m.level=60;m.x=k==0?1.f:k==1?0.f:20.f;m.y=k==1?3.f:0.f;m.targetGuid=0;pack.push_back(m);}
        g.setRemoteNpcs(pack);
        const auto debuffed=[&](size_t k){for(const auto& m:g.npcs())if(m.guid==pack[k].guid)for(const auto& b:m.npcBuffs)if(b.spellId==17196&&b.casterGuid==w.guid)return true;return false;};
        const auto health=[&](size_t k)->uint32_t{for(const auto& m:g.npcs())if(m.guid==pack[k].guid)return m.health;return 0;};
        unsigned swings=0;
        for(;swings<5000&&!(debuffed(0)&&debuffed(1));++swings){w.attackTarget=pack[0].guid;w.attackTimer=0;g.tick(.001f,{&w});}
        assert(debuffed(0)&&debuffed(1)&&!debuffed(2));
        w.attackTarget=0;
        const auto before=health(1);
        for(int k=0;k<70;++k)g.tick(.05f,{&w});
        assert(health(1)<before&&health(2)==pack[2].maxHealth);
        std::cout<<"PASS area proc: Seeping Willow's DoT and stat debuff on both creatures within 8 yd after "<<swings<<" swings ("<<before-health(1)<<" ticked), not the far one\n";
    }
    // 4.1899 Thunderfury 21992 (item 19019, 4.0 PPM): EFFECT_0's nature resistance -25 chains to five enemies (10 yd
    // jumps), EFFECT_1's 300 nature damage and EFFECT_2's 27648 (attack speed -20 %) stay on the struck creature.
    {
        const auto* fury=find(21992);
        const auto* slow=find(27648);
        assert(fury&&fury->unsupportedReason.empty()&&fury->debuffChainTargets==5&&fury->debuffResistance==-25&&
               fury->triggerDebuffSpell==27648&&fury->chainTargets==1&&slow&&slow->unsupportedReason.empty());
        auto c7=rewardContent();c7->spells.push_back(*fury);c7->spells.push_back(*slow);
        std::sort(c7->spells.begin(),c7->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition blade;blade.id=19019;blade.name="Thunderfury";blade.inventoryType=13;blade.stack=1;c7->items.push_back(blade);
        std::sort(c7->items.begin(),c7->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        auto& d7=c7->npcs[0];d7.health=100000000;d7.level=60;d7.damage=0;
        LocalGameplay g;g.useContent(c7);
        auto w=rewardPlayer(8);w.classId=1;w.race=1;w.level=60;w.resourceType=LocalResourceType::Rage;w.maxMana=100;w.mana=0;
        w.health=w.maxHealth=1000000;w.inventory={{19019,1}};w.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=19019;
        w.meleeWeaponMain=19019;w.meleePeriodMain=localMeleeSpeed(w,*c7);
        std::vector<LocalRealmNpc> pack;
        for(unsigned k=0;k<7;++k){auto m=rewardNpc(80+k);m.health=m.maxHealth=100000000;m.level=60;m.x=1.f+5.f*float(k);m.targetGuid=0;pack.push_back(m);}
        g.setRemoteNpcs(pack);
        const auto holds=[&](size_t k,uint32_t spell){for(const auto& m:g.npcs())if(m.guid==pack[k].guid)for(const auto& b:m.npcBuffs)if(b.spellId==spell&&b.casterGuid==w.guid)return true;return false;};
        unsigned swings=0;
        const auto five=[&]{for(size_t k=0;k<5;++k)if(!holds(k,21992))return false;return holds(0,27648);};
        for(;swings<5000&&!five();++swings){w.attackTarget=pack[0].guid;w.attackTimer=0;g.tick(.001f,{&w});}
        for(size_t k=0;k<5;++k)assert(holds(k,21992));
        assert(!holds(5,21992)&&holds(0,27648)&&!holds(1,27648));
        for(const auto& m:g.npcs())if(m.guid==pack[1].guid)assert(m.health==m.maxHealth);
        std::cout<<"PASS per-effect chain: Thunderfury's resistance reached five creatures after "<<swings<<" swings, its damage and slow only the struck one\n";
    }
    // 4.1899 Black Bruise 50035's equip proc 71876 (3 %, done melee) gives Necrotic Touch 71875 for 10 s: each swing then
    // casts 71879 at the struck creature for 9 % of the damage that swing dealt (spell_item_necrotic_touch).
    {
        const auto* proc=find(71876);
        const auto* touch=find(71875);
        const auto* echo=find(71879);
        assert(proc&&proc->unsupportedReason.empty()&&proc->itemProcSpell==71875);
        assert(touch&&touch->unsupportedReason.empty()&&touch->itemDamageEchoPct==9&&touch->itemDamageEchoSpell==71879&&touch->durationMs==10000);
        assert(echo&&echo->unsupportedReason.empty());
        auto c8=rewardContent();for(const auto* s:{proc,touch,echo})c8->spells.push_back(*s);
        std::sort(c8->spells.begin(),c8->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition bruise;bruise.id=50035;bruise.name="Black Bruise";bruise.inventoryType=17;bruise.stack=1;c8->items.push_back(bruise);
        std::sort(c8->items.begin(),c8->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        auto& d8=c8->npcs[0];d8.health=100000000;d8.level=80;d8.damage=0;d8.armor=0;
        LocalGameplay g;g.useContent(c8);
        auto w=rewardPlayer(9);w.classId=1;w.race=1;w.level=80;w.resourceType=LocalResourceType::Rage;w.maxMana=100;w.mana=0;
        w.health=w.maxHealth=1000000;w.inventory={{50035,1}};w.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=50035;
        w.meleeWeaponMain=50035;w.meleePeriodMain=localMeleeSpeed(w,*c8);
        auto m=rewardNpc(90);m.health=m.maxHealth=100000000;m.level=80;m.x=1;m.targetGuid=0;
        g.setRemoteNpcs({m});
        bool echoed=false;unsigned swings=0;
        for(;swings<20000&&!echoed;++swings) {
            w.attackTarget=m.guid;w.attackTimer=0;g.tick(.001f,{&w});
            const auto events=g.combatEvents();
            for(size_t k=1;k<events.size()&&!echoed;++k)if(events[k].spell==71879&&events[k].source==w.guid) {
                // the swing it echoes: that swing's own melee event (logged once the swing's procs are done)
                const bool matched=std::any_of(events.begin(),events.end(),[&](const auto& e){
                    return e.kind==LocalCombatEventKind::PlayerMelee&&e.source==w.guid&&e.target==m.guid&&e.effective&&
                           (e.effective*9/100==events[k].attempted||e.attempted*9/100==events[k].attempted);});
                if(events[k].target!=m.guid||!matched){std::cerr<<"echo "<<events[k].attempted<<" unmatched\n";std::abort();}
                echoed=true;
            }
        }
        assert(echoed);
        std::cout<<"PASS damage proc: Necrotic Touch cast 71879 for 9 % of the swing's damage after "<<swings<<" swings\n";
    }
    // 4.1899 the trinket 50359's equip proc 71611 (30 %, 45 s, a heal's hit) casts Echoes of Light 71610 at the healed
    // character: 5550 healing to the friendly character of the lowest health percentage within 40 yd of it, alone.
    {
        const auto* proc=find(71611);
        const auto* echoes=find(71610);
        const auto* flash=find(2061);
        assert(proc&&proc->unsupportedReason.empty()&&proc->itemProcSpell==71610);
        assert(echoes&&echoes->unsupportedReason.empty()&&echoes->areaHealAnyAlly&&echoes->areaHealLowest==1&&echoes->areaRadius==40.f);
        assert(flash&&flash->unsupportedReason.empty()&&flash->heal);
        auto c9=rewardContent();for(const auto* s:{proc,echoes,flash})c9->spells.push_back(*s);
        std::sort(c9->spells.begin(),c9->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition trinket;trinket.id=50359;trinket.name="Trinket 50359";trinket.inventoryType=12;trinket.stack=1;c9->items.push_back(trinket);
        std::sort(c9->items.begin(),c9->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c9);
        auto pr=rewardPlayer(11);pr.classId=5;pr.race=1;pr.level=80;pr.resourceType=LocalResourceType::Mana;pr.mana=pr.maxMana=1000000;
        pr.health=pr.maxHealth=100000;pr.knownSpells={2061};pr.inventory={{50359,1}};
        pr.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket1)]=50359;
        auto healedOne=rewardPlayer(12);healedOne.level=80;healedOne.maxHealth=100000;healedOne.health=99000;healedOne.x=5;
        auto lowest=rewardPlayer(13);lowest.level=80;lowest.maxHealth=100000;lowest.health=40000;lowest.x=10;
        auto middle=rewardPlayer(14);middle.level=80;middle.maxHealth=100000;middle.health=60000;middle.x=12;
        auto far=rewardPlayer(15);far.level=80;far.maxHealth=100000;far.health=10000;far.x=60;
        std::vector<LocalRealmPlayer*> everyone{&pr,&healedOne,&lowest,&middle,&far};
        // the heals Echoes of Light dealt (health regenerates out of combat, so its events are read, not the health)
        const auto echoHeals=[&]{std::vector<LocalCombatEvent> out;for(const auto& e:g.combatEvents())if(e.spell==71610&&e.kind==LocalCombatEventKind::DirectHeal)out.push_back(e);return out;};
        unsigned casts=0;
        for(;casts<100&&echoHeals().empty();++casts) {
            std::string message;
            if(!g.execute(pr,{LocalAction::CastSpell,healedOne.guid,2061},everyone,message)){std::cerr<<"flash: "<<message<<"\n";std::abort();}
            for(int i=0;i<60;++i)g.tick(.05f,everyone);
            healedOne.health=99000;lowest.health=40000;middle.health=60000;far.health=10000;
        }
        const auto heals=echoHeals();
        assert(heals.size()==1&&heals[0].target==lowest.guid&&heals[0].source==pr.guid&&heals[0].attempted>=5550);
        std::cout<<"PASS smart heal: Echoes of Light healed the lowest ally near the healed character ("<<heals[0].attempted<<") after "<<casts<<" casts, no one else\n";
    }
    // 4.1900 the equip procs' absorb children: Uther's Light Effect 10368 (200 + 2.3 a level, CalcValue at the caster's
    // level) and spell_gen_absorb0_hitlimit1's The General's Heart 64765 (5200, at most 205 of any one hit).
    {
        const auto* uther=find(10368);
        const auto* heart=find(64765);
        const auto* gossamer=find(60218);
        assert(uther&&uther->unsupportedReason.empty()&&uther->buffAbsorb==200&&uther->absorbSchoolMask==127&&uther->absorbPerLevel>2.29f&&uther->absorbPerLevel<2.31f);
        assert(heart&&heart->unsupportedReason.empty()&&heart->buffAbsorb==5200&&heart->absorbHitLimit==205);
        assert(gossamer&&gossamer->unsupportedReason.empty()&&gossamer->buffAbsorb==4000&&gossamer->absorbHitLimit==140);
        for(const uint32_t item:{11302u,45507u,37220u})assert(localItemEquipProcs(item).first!=localItemEquipProcs(item).second);
        LocalWorldContent wc;wc.spells={*uther,*heart};std::sort(wc.spells.begin(),wc.spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalRealmPlayer holder=rewardPlayer(16);holder.level=60;holder.health=holder.maxHealth=100000;
        int32_t level=60;if(uther->maxLevel&&level>int32_t(uther->maxLevel))level=int32_t(uther->maxLevel);else if(level<int32_t(uther->baseLevel))level=int32_t(uther->baseLevel);
        level-=std::max(int32_t(uther->baseLevel),int32_t(uther->spellLevel));
        assert(localScriptedAbsorbBase(holder,wc,*uther)==200+int32_t(float(level)*uther->absorbPerLevel));
        LocalStatAura a;a.spellId=64765;a.remainingMs=10000;a.absorbRemaining=5200;holder.statAuras={a};
        assert(localAbsorbDamage(holder,wc,1000,1)==795&&holder.statAuras[0].absorbRemaining==4995);
        assert(localAbsorbDamage(holder,wc,100,4)==0&&holder.statAuras[0].absorbRemaining==4895);
        std::cout<<"PASS absorb children: Uther's Light at "<<localScriptedAbsorbBase(holder,wc,*uther)<<", The General's Heart takes at most 205 of a hit\n";
    }
    // 4.1900 SPELL_EFFECT_ADD_EXTRA_ATTACKS of an item spell: Thrash Blade 17705's Thrash 21919 (1.3 PPM) - the extra swing
    // lands at the struck creature on the next update, beside the regular swing timer.
    {
        const auto* thrash=find(21919);
        const auto* justice=find(15601);
        assert(thrash&&thrash->unsupportedReason.empty()&&thrash->itemExtraAttacks==1);
        assert(justice&&justice->unsupportedReason.empty()&&justice->itemExtraAttacks==1);
        auto c10=rewardContent();c10->spells.push_back(*thrash);
        std::sort(c10->spells.begin(),c10->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition blade;blade.id=17705;blade.name="Thrash Blade";blade.inventoryType=13;blade.stack=1;c10->items.push_back(blade);
        std::sort(c10->items.begin(),c10->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        c10->npcs[0].health=100000000;c10->npcs[0].level=60;c10->npcs[0].damage=0;
        LocalGameplay g;g.useContent(c10);
        auto w=rewardPlayer(17);w.classId=1;w.race=1;w.level=60;w.resourceType=LocalResourceType::Rage;w.maxMana=100;w.mana=0;
        w.health=w.maxHealth=1000000;w.inventory={{17705,1}};w.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=17705;
        w.meleeWeaponMain=17705;w.meleePeriodMain=localMeleeSpeed(w,*c10);
        auto m=rewardNpc(100);m.health=m.maxHealth=100000000;m.level=60;m.x=1;m.targetGuid=0;
        g.setRemoteNpcs({m});
        const auto swingsLogged=[&]{size_t n=0;for(const auto& e:g.combatEvents())if(e.kind==LocalCombatEventKind::PlayerMelee&&e.source==w.guid)++n;return n;};
        unsigned swings=0;
        for(;swings<5000&&!w.pendingExtraAttacks;++swings){w.attackTarget=m.guid;w.attackTimer=0;g.tick(.001f,{&w});}
        assert(w.pendingExtraAttacks==1&&w.extraAttackTarget==m.guid&&w.lastExtraAttackSpell==21919);
        // the combat history is a ring: count only the entries this one update added (a long Thrash wait fills it)
        w.attackTimer=100000;const auto total=[&]{return g.overwrittenCombatEvents()+g.combatEvents().size();};const auto before=total();
        g.tick(.001f,{&w});
        const auto added=total()-before;const auto events=g.combatEvents();
        assert(added<=events.size());size_t newSwings=0;
        for(size_t i=events.size()-added;i<events.size();++i)if(events[i].kind==LocalCombatEventKind::PlayerMelee&&events[i].source==w.guid)++newSwings;
        (void)swingsLogged;
        // the extra swing is itself a hit that may roll Thrash again (a fresh pending attack, the same spell)
        assert(newSwings==1&&(!w.pendingExtraAttacks||(w.pendingExtraAttacks==1&&w.lastExtraAttackSpell==21919)));
        std::cout<<"PASS extra attacks: Thrash gave one extra swing at the struck creature after "<<swings<<" swings\n";
    }
    // 4.1900 the equip procs' small self children: Invigorating Earthsiege Heal 55341 (HEAL_PCT 2 % of the holder's health,
    // Rune Tap's path) and Crusader's Glory 61671 (armor penetration rating 258, its unscripted dummy inert).
    {
        const auto* heal=find(55341);
        const auto* glory=find(61671);
        assert(heal&&heal->unsupportedReason.empty()&&heal->selfHealMaxPct==2&&!heal->heal);
        assert(glory&&glory->unsupportedReason.empty()&&glory->buffRating==258&&glory->buffRatingMask==(1u<<23)&&glory->buffInertDummy);
        std::cout<<"PASS small self children: Invigorating Earthsiege Heal's 2 % and Crusader's Glory's rating 258 decoded\n";
    }
    // 4.1900 an area aura around a character: the weapon 50028's equip proc 71865 (1 %, a heal's hit) puts Fountain of Light
    // 71864 on the healed ally - APPLY_AREA_AURA_RAID of 217 healing a second for 6 s on its party within 10 yd, the one Aura
    // ticking for every application; a member 50 yd away takes nothing.
    {
        const auto* proc=find(71865);
        const auto* fountain=find(71864);
        const auto* flash=find(2061);
        assert(proc&&proc->unsupportedReason.empty()&&proc->itemProcSpell==71864);
        assert(fountain&&fountain->unsupportedReason.empty()&&fountain->areaHealAuraRadius==10.f&&fountain->periodicHeal==217&&
               fountain->periodicIntervalMs==1000&&fountain->durationMs==6000);
        auto c12=rewardContent();for(const auto* s:{proc,fountain,flash})c12->spells.push_back(*s);
        std::sort(c12->spells.begin(),c12->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition mace;mace.id=50028;mace.name="Weapon 50028";mace.inventoryType=13;mace.stack=1;c12->items.push_back(mace);
        std::sort(c12->items.begin(),c12->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        // The proc's 1 % (meleeRoll) and the heals' rolls come from the realm's clock-seeded engines: seeded, the run is one fixed case.
        LocalGameplay g;g.useContent(c12);g.seedGameObjectRandom(1900);
        auto pr=rewardPlayer(21);pr.classId=5;pr.race=1;pr.level=80;pr.resourceType=LocalResourceType::Mana;pr.mana=pr.maxMana=1000000;
        pr.health=pr.maxHealth=100000;pr.knownSpells={2061};pr.inventory={{50028,1}};
        pr.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=50028;
        auto holder=rewardPlayer(22);holder.level=80;holder.maxHealth=100000;holder.health=50000;holder.x=5;
        auto near=rewardPlayer(23);near.level=80;near.maxHealth=100000;near.health=50000;near.x=12;
        auto far=rewardPlayer(24);far.level=80;far.maxHealth=100000;far.health=50000;far.x=55;
        LocalParty party;party.id=7;party.members={pr.guid,holder.guid,near.guid,far.guid};
        assert(g.setPartyMembership({party}));
        std::vector<LocalRealmPlayer*> everyone{&pr,&holder,&near,&far};
        // ring-safe: count only the entries added since the cast that procced (a long proc wait can overwrite the history)
        const auto total=[&]{return g.overwrittenCombatEvents()+g.combatEvents().size();};size_t castBase=0;
        const auto ticks=[&](uint64_t guid){const auto events=g.combatEvents();const auto added=total()-castBase;unsigned n=0;
            for(size_t i=events.size()-std::min<size_t>(added,events.size());i<events.size();++i){const auto& e=events[i];if(e.spell==71864&&e.kind==LocalCombatEventKind::PeriodicHeal&&e.target==guid)++n;}return n;};
        unsigned casts=0;
        for(;casts<3000&&!ticks(holder.guid);++casts) {
            std::string message;castBase=total();
            if(!g.execute(pr,{LocalAction::CastSpell,holder.guid,2061},everyone,message)){std::cerr<<"flash: "<<message<<"\n";std::abort();}
            for(int i=0;i<40;++i)g.tick(.05f,everyone);
        }
        assert(ticks(holder.guid));
        for(int i=0;i<160;++i)g.tick(.05f,everyone); // the rest of the 6 s
        if(!(ticks(holder.guid)>=6&&ticks(near.guid)==ticks(holder.guid)&&!ticks(far.guid)))
            std::cerr<<"fountain: casts="<<casts<<" holder="<<ticks(holder.guid)<<" near="<<ticks(near.guid)<<" far="<<ticks(far.guid)<<"\n";
        assert(ticks(holder.guid)>=6&&ticks(near.guid)==ticks(holder.guid)&&!ticks(far.guid));
        std::cout<<"PASS area aura: Fountain of Light on the healed ally healed it and its party member within 10 yd six times after "<<casts<<" casts, not one 50 yd off\n";
    }
    // 4.1900 spell_item_mana_drain's leech 27526: POWER_DRAIN of 8 mana at the event's unit, EffectMultipleValue 0 - the
    // equip procs 27522 / 46939 (Mana Drain, Black Bow of the Betrayer) are whole now.
    {
        const auto* leech=find(27526);
        assert(leech&&leech->unsupportedReason.empty()&&leech->itemManaDrain==8&&leech->itemManaDrainPermille==0);
        for(const uint32_t id:{27522u,46939u}){const auto* aura=find(id);assert(aura&&aura->unsupportedReason.empty()&&aura->itemScriptedProc);}
        std::cout<<"PASS mana drain: 27526 drains 8 mana at the unit, the scripted procs 27522 / 46939 admitted\n";
    }
    // 4.1900 a proc child that heals the holder beside its own timed buff: Fire Blood 40459 (the equip proc 40458).
    {
        const auto* blood=find(40459);
        const auto* proc=find(40458);
        assert(blood&&blood->unsupportedReason.empty()&&blood->heal==330&&blood->healingSelfOnly&&localHasTimedAura(*blood)&&blood->durationMs==12000);
        assert(proc&&proc->unsupportedReason.empty()&&proc->itemProcSpell==40459);
        std::cout<<"PASS heal and buff child: Fire Blood's 330 health and its 12 s buff, the equip proc 40458 admitted\n";
    }
    // 4.1901 item-bound auras: the trinket 34427's 45355 gives Battle Trance 45040, whose own proc stacks Combat Insight 45041
    // (SpellDuration -1, attack power +44) - held until the trinket leaves its slot (RemoveItemDependentAurasAndCasts).
    {
        for(const uint32_t id:{45041u,54697u,45062u,71600u,71643u}){const auto* s=find(id);assert(s&&s->unsupportedReason.empty()&&s->itemBoundAura&&s->indefiniteDuration);}
        for(const uint32_t id:{45355u,45040u,54695u,54696u,45059u,71602u,71601u,71645u}){const auto* s=find(id);assert(s&&s->unsupportedReason.empty());}
        assert(find(45062)->itemBoundDummyAmount==100&&find(45062)->maxAuraStacks==20);
        const auto* proc=find(45355);const auto* trance=find(45040);const auto* insight=find(45041);
        auto c13=rewardContent();for(const auto* s:{proc,trance,insight})c13->spells.push_back(*s);
        std::sort(c13->spells.begin(),c13->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition sliver;sliver.id=34427;sliver.name="Trinket 34427";sliver.inventoryType=12;sliver.stack=1;c13->items.push_back(sliver);
        LocalItemDefinition sword;sword.id=9485;sword.name="Vibroblade";sword.inventoryType=13;sword.stack=1;c13->items.push_back(sword);
        std::sort(c13->items.begin(),c13->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        c13->npcs[0].health=100000000;c13->npcs[0].level=70;c13->npcs[0].damage=0;
        LocalGameplay g;g.useContent(c13);
        auto w=rewardPlayer(25);w.classId=1;w.race=1;w.level=70;w.resourceType=LocalResourceType::Rage;w.maxMana=100;w.mana=0;
        w.health=w.maxHealth=1000000;w.inventory={{34427,1},{9485,1}};
        w.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket1)]=34427;w.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=9485;
        w.meleeWeaponMain=9485;w.meleePeriodMain=localMeleeSpeed(w,*c13);
        auto m=rewardNpc(110);m.health=m.maxHealth=100000000;m.level=70;m.x=1;m.targetGuid=0;
        g.setRemoteNpcs({m});
        const auto insightHeld=[&]{for(const auto& a:w.statAuras)if(a.spellId==45041&&a.remainingMs)return a.remainingMs==kLocalIndefiniteStatAuraMs;return false;};
        unsigned swings=0;
        for(;swings<20000&&!insightHeld();++swings){w.attackTarget=m.guid;w.attackTimer=0;g.tick(.001f,{&w});}
        assert(insightHeld());
        w.attackTarget=0;
        for(int i=0;i<700;++i)g.tick(.05f,{&w}); // past Battle Trance's 20 s: Combat Insight stays
        assert(insightHeld());
        w.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket1)]=0;
        g.tick(.05f,{&w});
        assert(!insightHeld());
        std::cout<<"PASS item-bound aura: Combat Insight held after Battle Trance ended ("<<swings<<" swings) and gone with the trinket\n";
    }
    // 4.1901 The Lion Horn of Stormwind's 18946: armor +250 at TARGET_UNIT_CASTER_AREA_PARTY - the drums' party around the wearer.
    {
        const auto* horn=find(18946);
        assert(horn&&horn->unsupportedReason.empty()&&horn->areaKind==6&&horn->buffArmor==250&&horn->areaRadius>0.f);
        const auto* proc=find(20847);assert(proc&&proc->unsupportedReason.empty()&&proc->itemProcSpell==18946);
        std::cout<<"PASS party aura: The Lion Horn's armor +250 on the party within "<<horn->areaRadius<<" yd\n";
    }
    // 4.1901 Freeze 18798 (the equip proc 18799): a 5 s stun beside 50 frost damage at the struck unit, one hit roll.
    {
        const auto* freeze=find(18798);
        assert(freeze&&freeze->unsupportedReason.empty()&&freeze->controlProfile==1&&freeze->damage==50&&freeze->durationMs==5000);
        const auto* proc=find(18799);assert(proc&&proc->unsupportedReason.empty()&&proc->itemProcSpell==18798);
        std::cout<<"PASS stun and damage child: Freeze's 5 s stun beside 50 damage, the equip proc 18799 admitted\n";
    }
    // 4.1901 The Green Tower 17154 (the equip proc 18097): SPELL_AURA_DAMAGE_SHIELD 3 nature at each creature that strikes the
    // holder in melee, beside nature resistance +50.
    {
        const auto* tower=find(17154);
        assert(tower&&tower->unsupportedReason.empty()&&tower->proc.effect==LocalProcEffect::MeleeDamageShield&&tower->proc.amount==3&&
               tower->buffResistAdd==50&&tower->buffResistAddMask==8);
        const auto* proc=find(18097);assert(proc&&proc->unsupportedReason.empty()&&proc->itemProcSpell==17154);
        auto c14=rewardContent();c14->spells.push_back(*tower);
        std::sort(c14->spells.begin(),c14->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        auto& d14=c14->npcs[0];d14.health=100000;d14.level=60;d14.damage=10;
        LocalGameplay g;g.useContent(c14);
        auto h=rewardPlayer(26);h.level=60;h.health=h.maxHealth=1000000;
        {LocalStatAura a;a.spellId=tower->id;a.remainingMs=tower->durationMs;a.mapId=h.mapId;a.instanceId=h.instanceId;a.casterGuid=h.guid;h.statAuras.push_back(a);}
        auto m=rewardNpc(120);m.health=m.maxHealth=100000;m.level=60;m.x=1;m.targetGuid=h.guid;m.aggressive=true;m.threat[0]={h.guid,1000};m.attackTimer=0;m.homeX=m.homeY=m.homeZ=0;
        g.setRemoteNpcs({m});
        const auto shieldHits=[&]{unsigned n=0;for(const auto& e:g.combatEvents())if((e.spell==17154||e.auraSpell==17154)&&e.source==h.guid&&e.target==m.guid&&e.attempted)++n;return n;};
        for(int i=0;i<64&&!shieldHits();++i){if(g.npcs().empty())g.setRemoteNpcs({m});g.tick(.5f,{&h});}
        assert(shieldHits());
        std::cout<<"PASS damage shield: The Green Tower struck back at the creature that hit its holder\n";
    }
    // P13 Hardening Armor 67728: a taken-hit PROC_TRIGGER_SPELL of Hardened 67727 at TARGET_UNIT_CASTER (+1265 armor, SpellDuration
    // -1, 5 stacks) - the creature's swings stack it on the holder, no roll at the attacker; nothing ends it but death.
    {
        const auto* parent=find(67728);const auto* hard=find(67727);
        assert(parent&&parent->unsupportedReason.empty()&&parent->attackerGraspSpell==67727);
        assert(hard&&hard->unsupportedReason.empty()&&hard->itemEndlessStack&&hard->buffArmor==1265&&hard->maxAuraStacks==5);
        auto c40=rewardContent();c40->spells.push_back(*parent);c40->spells.push_back(*hard);
        std::sort(c40->spells.begin(),c40->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        auto& d40=c40->npcs[0];d40.health=100000;d40.level=60;d40.damage=10;
        // Hardening Armor is Fervor of the Frostborn's 20 s on-use buff (SpellDuration 18): only the swings inside it can stack
        // Hardened, and a missed, dodged or parried swing procs nothing (the taken hit mask) - with the clock-seeded roll a run
        // could see fewer than five landed hits before it ran out. A fixed roll seed makes the block deterministic.
        LocalGameplay g;g.useContent(c40);g.seedGameObjectRandom(1);
        auto h=rewardPlayer(27);h.level=80;h.health=h.maxHealth=1000000;
        {LocalStatAura a;a.spellId=parent->id;a.remainingMs=parent->durationMs;a.mapId=h.mapId;a.instanceId=h.instanceId;a.casterGuid=h.guid;h.statAuras.push_back(a);}
        auto m=rewardNpc(121);m.health=m.maxHealth=100000;m.level=60;m.x=1;m.targetGuid=h.guid;m.aggressive=true;m.threat[0]={h.guid,1000};m.attackTimer=0;m.homeX=m.homeY=m.homeZ=0;
        g.setRemoteNpcs({m});
        const auto stacks=[&]()->unsigned{for(const auto& a:h.statAuras)if(a.spellId==67727&&a.remainingMs)return a.stacks?a.stacks:1u;return 0u;};
        const auto parentUp=[&]{for(const auto& a:h.statAuras)if(a.spellId==67728&&a.remainingMs)return true;return false;};
        for(int i=0;i<400&&stacks()<5&&parentUp();++i){if(g.npcs().empty())g.setRemoteNpcs({m});g.tick(.5f,{&h});}
        assert(stacks()==5&&parentUp());
        std::cout<<"PASS hardened: Hardening Armor stacked Hardened to "<<stacks()<<" on its holder from the creature's swings\n";
    }
    // 4.1901 Self Invulnerability 16621 (the equip proc 16620): SPELL_AURA_DAMAGE_IMMUNITY of the physical school - a creature's
    // swing lands as IMMUNE on the holder.
    {
        const auto* inv=find(16621);
        assert(inv&&inv->unsupportedReason.empty()&&inv->buffDamageImmunity==1&&!inv->buffSchoolImmunity&&inv->durationMs);
        const auto* proc=find(16620);assert(proc&&proc->unsupportedReason.empty()&&proc->itemProcSpell==16621);
        auto c15=rewardContent();c15->spells.push_back(*inv);
        std::sort(c15->spells.begin(),c15->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        auto& d15=c15->npcs[0];d15.health=100000;d15.level=60;d15.damage=100;
        LocalGameplay g;g.useContent(c15);
        auto h=rewardPlayer(27);h.level=60;h.health=h.maxHealth=1000000;
        {LocalStatAura a;a.spellId=inv->id;a.remainingMs=inv->durationMs;a.mapId=h.mapId;a.instanceId=h.instanceId;a.casterGuid=h.guid;h.statAuras.push_back(a);}
        auto m=rewardNpc(130);m.health=m.maxHealth=100000;m.level=60;m.x=1;m.targetGuid=h.guid;m.aggressive=true;m.threat[0]={h.guid,1000};m.attackTimer=0;m.homeX=m.homeY=m.homeZ=0;
        g.setRemoteNpcs({m});
        const auto immune=[&]{unsigned n=0;for(const auto& e:g.combatEvents())if(e.kind==LocalCombatEventKind::NpcMelee&&e.target==h.guid&&e.outcome==LocalMeleeOutcome::Immune)++n;return n;};
        for(int i=0;i<64&&!immune();++i){if(g.npcs().empty())g.setRemoteNpcs({m});g.tick(.5f,{&h});}
        assert(immune()&&h.health==h.maxHealth);
        std::cout<<"PASS damage immunity: Self Invulnerability takes the creature's swing as IMMUNE\n";
    }
    // 4.1901 spell_item_oracle_ablutions (59789, the equip proc 59787): 40 runic power, 10 rage, 30 energy or 5 % mana by power type.
    {
        const auto* ablutions=find(59789);
        assert(ablutions&&ablutions->unsupportedReason.empty()&&ablutions->ablutionRunicTenths==400&&ablutions->ablutionRageTenths==100&&
               ablutions->ablutionEnergy==30&&ablutions->ablutionManaPct==5);
        const auto* proc=find(59787);assert(proc&&proc->unsupportedReason.empty()&&proc->itemProcSpell==59789);
        std::cout<<"PASS scripted power: Oracle Ablutions' four power children decoded, the equip proc 59787 admitted\n";
    }
    // 4.1902 a trinket's on-use spell (kLocalItemUseSpells, equipped): the Vial of the Sunwell 34471 - its equip proc 45059 stacks
    // Holy Energy 45062 on each heal, and its use (Vessel of the Naaru 45064, worn) heals for Holy Energy's amount x stacks.
    {
        const auto* row=std::find_if(std::begin(kLocalItemUseSpells),std::end(kLocalItemUseSpells),[](const auto& r){return r.item==34471;});
        assert(row!=std::end(kLocalItemUseSpells)&&row->spell==45064&&row->equipped&&row->cooldownMs==120000);
        const auto* vessel=find(45064);const auto* energy=find(45062);const auto* proc=find(45059);const auto* flash=find(2061);
        assert(vessel&&vessel->unsupportedReason.empty()&&vessel->healConsumeAuraSpell==45062&&energy&&proc&&flash);
        auto c16=rewardContent();for(const auto* s:{vessel,energy,proc,flash})c16->spells.push_back(*s);
        std::sort(c16->spells.begin(),c16->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition vial;vial.id=34471;vial.name="Vial of the Sunwell";vial.inventoryType=12;vial.stack=1;c16->items.push_back(vial);
        std::sort(c16->items.begin(),c16->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c16);
        auto pr=rewardPlayer(28);pr.classId=5;pr.race=1;pr.level=80;pr.resourceType=LocalResourceType::Mana;pr.mana=pr.maxMana=1000000;
        pr.health=pr.maxHealth=100000;pr.knownSpells={2061};pr.inventory={{34471,1}};
        pr.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket1)]=34471;
        const auto stacks=[&]()->unsigned{for(const auto& a:pr.statAuras)if(a.spellId==45062&&a.remainingMs)return a.stacks;return 0;};
        for(int cast=0;cast<12&&stacks()<3;++cast) {
            std::string message;pr.health=50000;
            if(!g.execute(pr,{LocalAction::CastSpell,pr.guid,2061},{&pr},message)){std::cerr<<"flash: "<<message<<"\n";std::abort();}
            for(int i=0;i<40;++i)g.tick(.05f,{&pr});
        }
        const unsigned held=stacks();
        assert(held>=3);
        std::string message;pr.health=10000;
        if(!g.execute(pr,{LocalAction::UseItem,0,34471},{&pr},message)){std::cerr<<"vial: "<<message<<"\n";std::abort();}
        for(int i=0;i<4;++i)g.tick(.05f,{&pr});
        uint32_t healed=0;for(const auto& e:g.combatEvents())if(e.spell==45064&&e.kind==LocalCombatEventKind::DirectHeal)healed=e.attempted;
        assert(healed>=100*held&&!stacks());
        std::cout<<"PASS trinket on-use: the Vial of the Sunwell spent "<<held<<" Holy Energy for a heal of "<<healed<<"\n";
        // 4.1902 Player::ApplyEquipCooldown: putting the Vial on starts its on-use spell's 30 s (its own 2 min cooldown is
        // significant); the use waits for it.
        auto eq=rewardPlayer(35);eq.classId=5;eq.race=1;eq.level=80;eq.resourceType=LocalResourceType::Mana;eq.mana=eq.maxMana=100000;
        eq.health=eq.maxHealth=100000;eq.inventory={{34471,1}};
        if(!g.execute(eq,{LocalAction::EquipItem,0,34471},{&eq},message)){std::cerr<<"equip vial: "<<message<<"\n";std::abort();}
        assert(eq.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket1)]==34471||eq.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket2)]==34471);
        const auto equipCooldown=[&]()->uint32_t{for(const auto& cd:eq.cooldowns)if(cd.spellId==45064)return cd.remainingMs;return 0;};
        assert(equipCooldown()==30000);
        eq.health=10000;
        assert(!g.execute(eq,{LocalAction::UseItem,0,34471},{&eq},message));
        for(int i=0;i<31*4;++i)g.tick(.25f,{&eq});
        assert(!equipCooldown());
        if(!g.execute(eq,{LocalAction::UseItem,0,34471},{&eq},message)){std::cerr<<"vial after 30 s: "<<message<<"\n";std::abort();}
        std::cout<<"PASS equip cooldown: the Vial of the Sunwell put on waits its 30 s before the use\n";
    }
    // 4.1902 spell_item_living_root_of_the_wildheart (37336, the idol 30664): the druid's form picks the proc's cast - 37344 without one.
    {
        const auto* root=find(37336);
        assert(root&&root->unsupportedReason.empty()&&root->itemScriptedProc&&root->itemProcSpell==37344);
        for(const uint32_t id:{37344u,37340u,37341u,37342u,37343u}){const auto* s=find(id);assert(s&&s->unsupportedReason.empty());}
        auto c17=rewardContent();for(const uint32_t id:{37336u,37344u,37340u,37341u,37342u,37343u})c17->spells.push_back(*find(id));
        std::sort(c17->spells.begin(),c17->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition idol;idol.id=30664;idol.name="Living Root of the Wildheart";idol.inventoryType=28;idol.stack=1;c17->items.push_back(idol);
        LocalItemDefinition staff;staff.id=9485;staff.name="Vibroblade";staff.inventoryType=13;staff.stack=1;c17->items.push_back(staff);
        std::sort(c17->items.begin(),c17->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        c17->npcs[0].health=100000000;c17->npcs[0].level=70;c17->npcs[0].damage=0;
        LocalGameplay g;g.useContent(c17);
        auto dr=rewardPlayer(29);dr.classId=11;dr.race=4;dr.level=70;dr.resourceType=LocalResourceType::Mana;dr.mana=dr.maxMana=10000;
        dr.health=dr.maxHealth=1000000;dr.inventory={{30664,1},{9485,1}};
        dr.equipment[localEquipmentIndex(LocalEquipmentSlot::Ranged)]=30664;dr.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=9485;
        dr.meleeWeaponMain=9485;dr.meleePeriodMain=localMeleeSpeed(dr,*c17);
        auto m=rewardNpc(140);m.health=m.maxHealth=100000000;m.level=70;m.x=1;m.targetGuid=0;
        g.setRemoteNpcs({m});
        const auto held=[&](uint32_t id){for(const auto& a:dr.statAuras)if(a.spellId==id&&a.remainingMs)return true;return false;};
        unsigned swings=0;
        for(;swings<20000&&!held(37344);++swings){dr.attackTarget=m.guid;dr.attackTimer=0;g.tick(.001f,{&dr});}
        assert(held(37344)&&!held(37340)&&!held(37341));
        std::cout<<"PASS form proc: Living Root of the Wildheart gave the caster-form buff 37344 after "<<swings<<" swings\n";
    }
    // 4.1902 spell_item_blessing_of_ancient_kings (64411, Val'anyr's 64415): each heal while it lasts gives the healed character
    // Protection of Ancient Kings 64413 for 15 % of the heal, added to the shield it holds.
    {
        const auto* blessing=find(64411);const auto* shield=find(64413);const auto* proc=find(64415);const auto* flash=find(2061);
        assert(blessing&&blessing->unsupportedReason.empty()&&blessing->healEchoShieldPct==15&&blessing->healEchoShieldSpell==64413);
        assert(shield&&shield->unsupportedReason.empty()&&shield->customAbsorbAmount&&proc&&proc->unsupportedReason.empty()&&flash);
        auto c18=rewardContent();for(const auto* s:{blessing,shield,flash})c18->spells.push_back(*s);
        std::sort(c18->spells.begin(),c18->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c18);
        auto pr=rewardPlayer(30);pr.classId=5;pr.race=1;pr.level=80;pr.resourceType=LocalResourceType::Mana;pr.mana=pr.maxMana=1000000;
        pr.health=pr.maxHealth=100000;pr.knownSpells={2061};
        {LocalStatAura a;a.spellId=64411;a.remainingMs=blessing->durationMs;a.mapId=pr.mapId;a.instanceId=pr.instanceId;a.casterGuid=pr.guid;pr.statAuras.push_back(a);}
        auto ally=rewardPlayer(31);ally.level=80;ally.maxHealth=100000;ally.health=20000;ally.x=5;
        std::vector<LocalRealmPlayer*> both{&pr,&ally};
        const auto shieldOf=[&]()->uint32_t{for(const auto& a:ally.statAuras)if(a.spellId==64413&&a.remainingMs)return a.absorbRemaining;return 0;};
        const auto healsTo=[&]{uint64_t n=0;for(const auto& e:g.combatEvents())if(e.spell==2061&&e.kind==LocalCombatEventKind::DirectHeal&&e.target==ally.guid)n+=e.attempted;return n;};
        for(int cast=0;cast<2;++cast) {
            std::string message;ally.health=20000;
            if(!g.execute(pr,{LocalAction::CastSpell,ally.guid,2061},both,message)){std::cerr<<"flash: "<<message<<"\n";std::abort();}
            for(int i=0;i<40;++i)g.tick(.05f,both);
        }
        const auto healed=healsTo();
        assert(healed&&shieldOf()>=uint32_t(healed*15/100)-1&&shieldOf()<=uint32_t(healed*15/100)+1);
        std::cout<<"PASS heal shield: Blessing of Ancient Kings shielded the healed ally for "<<shieldOf()<<" of "<<healed<<" healing\n";
    }
    // P13 Ribbon of Sacrifice 38332 / Talisman of Troll Divinity 60517 (spell_proc: ProcFlags 0x4000, SpellTypeMask HEAL, HIT): each
    // direct magic heal casts Fecundity 38333 / Touched by a Troll 60518 (MOD_HEALING +30 / +58, 10 s, StackAmount 5) at the healed unit.
    {
        const auto* ribbon=find(38332);const auto* fecundity=find(38333);const auto* flash=find(2061);
        assert(ribbon&&ribbon->unsupportedReason.empty()&&ribbon->itemProcSpell==38333&&ribbon->itemProcTypeMask==2&&!ribbon->itemProcCastPhase);
        assert(fecundity&&fecundity->unsupportedReason.empty()&&fecundity->itemAllyStack&&fecundity->buffHealingTakenFlat==30&&fecundity->maxAuraStacks==5);
        const auto* troll=find(60517);const auto* touched=find(60518);
        assert(troll&&troll->unsupportedReason.empty()&&troll->itemProcSpell==60518&&touched&&touched->itemAllyStack&&touched->buffHealingTakenFlat==58);
        auto c19=rewardContent();for(const auto* s:{ribbon,fecundity,flash})c19->spells.push_back(*s);
        std::sort(c19->spells.begin(),c19->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c19);
        auto pr=rewardPlayer(32);pr.classId=5;pr.race=1;pr.level=80;pr.resourceType=LocalResourceType::Mana;pr.mana=pr.maxMana=1000000;
        pr.health=pr.maxHealth=100000;pr.knownSpells={2061};
        {LocalStatAura a;a.spellId=38332;a.remainingMs=ribbon->durationMs;a.mapId=pr.mapId;a.instanceId=pr.instanceId;a.casterGuid=pr.guid;pr.statAuras.push_back(a);}
        auto ally=rewardPlayer(33);ally.level=80;ally.maxHealth=100000;ally.health=20000;ally.x=5;
        std::vector<LocalRealmPlayer*> both{&pr,&ally};
        const auto stacks=[&]()->unsigned{for(const auto& a:ally.statAuras)if(a.spellId==38333&&a.remainingMs&&a.casterGuid==pr.guid)return a.stacks;return 0u;};
        for(int cast=0;cast<6;++cast) {
            std::string message;ally.health=20000;
            if(!g.execute(pr,{LocalAction::CastSpell,ally.guid,2061},both,message)){std::cerr<<"flash: "<<message<<"\n";std::abort();}
            for(int i=0;i<40;++i)g.tick(.05f,both);
            if(cast==0)assert(stacks()==1);
        }
        assert(stacks()==5&&localPlayerTakenFlat(ally,*c19,2,true)==150); // capped at the StackAmount, 30 per stack
        assert(!std::any_of(pr.statAuras.begin(),pr.statAuras.end(),[](const auto& a){return a.spellId==38333&&a.remainingMs;}));
        // P13 Talisman of Ascendance 28200 (spell_proc: SpellTypeMask DAMAGE | HEAL, CAST, Charges 6): each cast adds an Ascendance 28204
        // stack (spell damage and healing +40, SpellDuration -1, StackAmount 5); the sixth spends the last charge.
        {
            const auto* talisman=find(28200);const auto* ascendance=find(28204);
            assert(talisman&&talisman->unsupportedReason.empty()&&talisman->itemProcSpell==28204&&talisman->itemProcCastPhase&&
                   talisman->itemProcTypeMask==3&&talisman->itemProcCharges==6);
            assert(ascendance&&ascendance->unsupportedReason.empty()&&ascendance->itemEndlessStack&&ascendance->maxAuraStacks==5&&
                   ascendance->buffSpellDamage==40&&ascendance->buffSpellHealing==40);
            auto ca=rewardContent();for(const auto* s:{talisman,ascendance,flash})ca->spells.push_back(*s);
            std::sort(ca->spells.begin(),ca->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            {LocalItemDefinition it;it.id=22678;it.name="Talisman of Ascendance";it.inventoryType=12;it.stack=1;ca->items.push_back(it);}
            std::sort(ca->items.begin(),ca->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            LocalGameplay ga;ga.useContent(ca);
            auto pa=rewardPlayer(34);pa.classId=5;pa.race=1;pa.level=70;pa.resourceType=LocalResourceType::Mana;pa.mana=pa.maxMana=1000000;
            pa.health=pa.maxHealth=100000;pa.knownSpells={2061};
            pa.inventory={{22678,1}};pa.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket1)]=22678;
            ga.tick(.05f,{&pa});
            {std::string message;if(!ga.execute(pa,{LocalAction::UseItem,0,22678},{&pa},message)){std::cerr<<"talisman: "<<message<<"\n";std::abort();}}
            pa.globalCooldownMs=0;
            const auto held=[&](uint32_t id)->unsigned{for(const auto& a:pa.statAuras)if(a.spellId==id&&a.remainingMs)return a.stacks;return 0u;};
            for(int cast=0;cast<6;++cast) {
                std::string message;pa.health=20000;
                if(!ga.execute(pa,{LocalAction::CastSpell,pa.guid,2061},{&pa},message)){std::cerr<<"flash: "<<message<<"\n";std::abort();}
                for(int i=0;i<40;++i)ga.tick(.05f,{&pa});
                if(cast==0)assert(held(28204)==1&&held(28200));
            }
            assert(held(28204)==5&&!held(28200));
            std::cout<<"PASS Talisman of Ascendance: six casts, Ascendance at "<<held(28204)<<" stacks, the talisman's aura spent\n";
        }
        std::cout<<"PASS Ribbon of Sacrifice: Fecundity on the healed ally at "<<stacks()<<" stacks, +"<<localPlayerTakenFlat(ally,*c19,2,true)<<" healing taken\n";
    }
    // 4.1902 spell_item_blood_draining_enchant: Blood Reserve 64568 (three stacks) on a holder a creature strikes below 35 % -
    // 64569 heals it for CalcValue x 3, twice (the script's second cast), and the aura goes.
    {
        const auto* reserve=find(64568);const auto* heal=find(64569);const auto* proc=find(64571);
        assert(reserve&&reserve->unsupportedReason.empty()&&reserve->lowHealthHealSpell==64569&&reserve->maxAuraStacks==5);
        assert(heal&&heal->unsupportedReason.empty()&&heal->heal&&proc&&proc->unsupportedReason.empty());
        auto c19=rewardContent();c19->spells.push_back(*reserve);c19->spells.push_back(*heal);
        std::sort(c19->spells.begin(),c19->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        auto& d19=c19->npcs[0];d19.health=100000;d19.level=60;d19.damage=100;
        LocalGameplay g;g.useContent(c19);
        auto h=rewardPlayer(32);h.level=60;h.maxHealth=100000;h.health=36500;
        {LocalStatAura a;a.spellId=64568;a.remainingMs=reserve->durationMs;a.mapId=h.mapId;a.instanceId=h.instanceId;a.casterGuid=h.guid;a.stacks=3;h.statAuras.push_back(a);}
        auto m=rewardNpc(150);m.health=m.maxHealth=100000;m.level=60;m.x=1;m.targetGuid=h.guid;m.aggressive=true;m.threat[0]={h.guid,1000};m.attackTimer=0;m.homeX=m.homeY=m.homeZ=0;
        g.setRemoteNpcs({m});
        const auto heals=[&]{std::vector<uint32_t> v;for(const auto& e:g.combatEvents())if(e.spell==64569&&e.kind==LocalCombatEventKind::DirectHeal)v.push_back(e.attempted);return v;};
        // the character's own maximum (the stats recompute it): held just above 35 % until a swing takes it below
        for(int i=0;i<64&&heals().empty();++i){if(g.npcs().empty())g.setRemoteNpcs({m});g.tick(.5f,{&h});if(heals().empty())h.health=h.maxHealth*36/100;}
        const auto v=heals();
        const uint32_t each=uint32_t((heal->heal+heal->healMax)/2)*3;
        assert(v.size()==2&&v[0]>=each*9/10&&v[1]==v[0]);
        for(const auto& a:h.statAuras)assert(a.spellId!=64568||!a.remainingMs);
        std::cout<<"PASS low-health heal: Blood Reserve healed twice for "<<v[0]<<" and went\n";
    }
    // 4.1902 spell_item_shadows_fate: Shadowmourne 49888's proc 71168 marks the struck creature with Shadow's Fate; its death
    // casts Soul Feast 71203 at the wielder - the KILL_CREDIT of 38121 (the Shadowmourne questline's soul count).
    {
        const auto* proc=find(71168);
        assert(proc&&proc->unsupportedReason.empty()&&localItemDeathCreditProc(71168)&&localItemDeathCreditProc(71168)->credit==38121);
        auto c20=rewardContent();c20->spells.push_back(*proc);
        std::sort(c20->spells.begin(),c20->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalQuestDefinition souls;souls.id=2;souls.title="Souls";souls.objectives={{LocalQuestObjective::Type::Kill,38121,5}};c20->quests.push_back(souls);
        LocalItemDefinition axe;axe.id=49888;axe.name="Shadowmourne";axe.inventoryType=17;axe.stack=1;c20->items.push_back(axe);
        std::sort(c20->items.begin(),c20->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        c20->npcs[0].health=400;c20->npcs[0].level=80;c20->npcs[0].damage=0;
        LocalGameplay g;g.useContent(c20);
        auto w=rewardPlayer(33);w.classId=1;w.race=1;w.level=80;w.resourceType=LocalResourceType::Rage;w.maxMana=100;w.mana=0;
        w.health=w.maxHealth=1000000;w.inventory={{49888,1}};w.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=49888;
        w.meleeWeaponMain=49888;w.meleePeriodMain=localMeleeSpeed(w,*c20);
        w.quests.push_back({2,LocalQuestStatus::Active,{0}});
        auto m=rewardNpc(160);m.health=m.maxHealth=400;m.level=80;m.x=1;m.targetGuid=0;
        g.setRemoteNpcs({m});
        bool dead=false;
        for(int s=0;s<5000&&!dead;++s){w.attackTarget=m.guid;w.attackTimer=0;g.tick(.001f,{&w});for(const auto& x:g.npcs())if(x.guid==m.guid&&x.dead)dead=true;}
        assert(dead);
        for(int i=0;i<4;++i)g.tick(.05f,{&w});
        uint32_t progress=0;for(const auto& q:w.quests)if(q.id==2)progress=q.progress[0];
        assert(progress==1);
        std::cout<<"PASS death credit: Shadowmourne's marked creature died and gave the Soul Feast kill credit\n";
    }
    // 4.1902 Quick Shot 71834 (the equip procs 71835 / 71836): a RANGED class weapon strike at 50 % at the event's unit.
    {
        const auto* shot=find(71834);
        assert(shot&&shot->unsupportedReason.empty()&&shot->weaponDamage&&shot->weaponPercent==50&&shot->sourceDamageClass==3);
        for(const uint32_t id:{71835u,71836u}){const auto* p=find(id);assert(p&&p->unsupportedReason.empty()&&p->itemProcSpell==71834);}
        std::cout<<"PASS ranged strike child: Quick Shot's ranged weapon at 50 %, the equip procs 71835 / 71836 admitted\n";
    }
    // 4.1902 Force Reactive Disk: 22600's 25 nature damage to the enemies around the wearer (its visual trigger inert) and 22619's
    // durability loss of the shield in slot 16.
    {
        const auto* bolt=find(22600);const auto* wear=find(22619);
        assert(bolt&&bolt->unsupportedReason.empty()&&bolt->areaKind==1&&bolt->damage==25);
        assert(wear&&wear->unsupportedReason.empty()&&wear->itemDurabilityDamage>=1&&wear->itemDurabilitySlot==16);
        for(const uint32_t id:{22618u,22620u}){const auto* p=find(id);assert(p&&p->unsupportedReason.empty());}
        std::cout<<"PASS Force Reactive Disk: the area bolt and the shield's durability loss decoded, both equip procs admitted\n";
    }
    // 4.1902 the item guardians with their own AI: Nibelung's proc 71845 / 71846 summons the Val'kyr Guardian / Protector
    // (71843 / 71844, SummonProperties 2909) for 30 s - npc_pet_gen_valkyr_guardian Smites its owner's victim each attack timer
    // and heals itself for a quarter of the damage; Blade / Rod of the Unyielding's 38164 summons two Vengeful Unyielding Knights
    // (38162, TARGET_DEST_CASTER, SummonProperties 61's count) whose SmartAI despawns them after 15 s.
    {
        for(const uint32_t id:{71845u,71846u,38164u}){const auto* p=find(id);assert(p&&p->unsupportedReason.empty());}
        const auto* valkyr=find(71843);const auto* protector=find(71844);const auto* knights=find(38162);
        assert(valkyr&&valkyr->unsupportedReason.empty()&&valkyr->summonPetEntry==38391&&valkyr->summonPetDurationMs==30000&&
               valkyr->guardianSmiteSpell==71841&&valkyr->guardianSmiteSchool==2&&valkyr->guardianSmiteHealPct==25&&
               valkyr->guardianBlastMin==1591&&valkyr->guardianBlastMax==1785&&valkyr->guardianBlastRange>0.f);
        assert(protector&&protector->unsupportedReason.empty()&&protector->summonPetEntry==38392&&protector->guardianSmiteSpell==71842);
        assert(knights&&knights->unsupportedReason.empty()&&knights->summonPetEntry==20117&&knights->summonGuardianCount==2&&
               knights->summonGuardianExact&&!knights->guardianSmiteSpell);
        auto c21=rewardContent();
        for(const auto* s:{valkyr,knights}){auto copy=*s;copy.triggeredOnly=false;copy.itemSpell=false;c21->spells.push_back(copy);} // cast by hand here
        std::sort(c21->spells.begin(),c21->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        c21->npcs[0].health=1000000;c21->npcs[0].level=80;c21->npcs[0].damage=0;
        for(const uint32_t entry:{20117u,38391u}){auto def=c21->npcs[0];def.id=entry;def.name=entry==20117?"Vengeful Unyielding Knight":"Val'kyr Guardian";def.loot.clear();c21->npcs.push_back(def);}
        std::sort(c21->npcs.begin(),c21->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c21);
        auto o=rewardPlayer(34);o.classId=5;o.race=1;o.level=80;o.resourceType=LocalResourceType::Mana;o.mana=o.maxMana=100000;
        o.health=o.maxHealth=100000;o.knownSpells={71843,38162};
        auto m=rewardNpc(170);m.health=m.maxHealth=1000000;m.level=80;m.x=10;m.targetGuid=0;
        g.setRemoteNpcs({m});
        std::string message;
        if(!g.execute(o,{LocalAction::CastSpell,0,38162},{&o},message)){std::cerr<<"knights: "<<message<<"\n";std::abort();}
        unsigned knightCount=0;
        for(const auto& pet:g.pets())if(pet.entry==20117){++knightCount;assert(pet.remainingMs<=15000&&pet.remainingMs>14000);}
        assert(knightCount==2);
        bool exact=false;for(const auto& pet:g.pets())if(pet.entry==20117&&pet.x==o.x&&pet.y==o.y)exact=true;
        assert(exact); // the first takes the caster's own position, the second scatters around it
        for(int i=0;i<16*20;++i)g.tick(.05f,{&o});
        for(const auto& pet:g.pets())assert(pet.entry!=20117);
        std::cout<<"PASS knights: two Vengeful Unyielding Knights at the wielder, gone after the SmartAI's 15 s\n";
        o.attackTarget=m.guid;
        if(!g.execute(o,{LocalAction::CastSpell,0,71843},{&o},message)){std::cerr<<"valkyr: "<<message<<"\n";std::abort();}
        uint64_t guid=0;for(const auto& pet:g.pets())if(pet.entry==38391)guid=pet.guid;
        assert(guid);
        std::vector<uint32_t> smites;
        for(int i=0;i<200;++i) {
            g.tick(.05f,{&o});
            smites.clear();for(const auto& e:g.combatEvents())if(e.spell==71841&&e.kind==LocalCombatEventKind::SpellDamage&&e.source==guid)smites.push_back(e.attempted);
        }
        for(const auto& e:g.combatEvents())assert(!(e.source==guid&&e.kind==LocalCombatEventKind::NpcMelee));
        assert(smites.size()>=4&&smites.size()<=6); // one per 2 s over 10 s
        for(const auto v:smites)assert(v==0||(v>=1591&&v<=1785*2));
        std::cout<<"PASS Val'kyr: "<<smites.size()<<" Smites at the owner's victim in 10 s, no swing\n";
        // the Smite's script: a quarter of the damage back to the Val'kyr.
        uint32_t before=0,after=0;
        for(auto& pet:const_cast<std::vector<LocalRealmPet>&>(g.pets()))if(pet.guid==guid){pet.health=pet.maxHealth/2;before=pet.health;}
        const auto smiteEvents=[&]{std::vector<uint32_t> v;for(const auto& e:g.combatEvents())if(e.spell==71841&&e.kind==LocalCombatEventKind::SpellDamage&&e.source==guid)v.push_back(e.attempted-e.resisted);return v;};
        const size_t seen=smiteEvents().size();uint32_t dealt=0;
        for(int i=0;i<60&&!dealt;++i) {
            for(auto& pet:const_cast<std::vector<LocalRealmPet>&>(g.pets()))if(pet.guid==guid)pet.health=before;
            g.tick(.05f,{&o});
            const auto v=smiteEvents();if(v.size()>seen&&v.back())dealt=v.back();
        }
        for(const auto& pet:g.pets())if(pet.guid==guid)after=pet.health;
        assert(dealt&&after>=before+dealt/4&&after<=before+dealt/4+1); // the share, nothing else
        std::cout<<"PASS Val'kyr Smite heal: "<<dealt<<" damage healed the Val'kyr for "<<after-before<<"\n";
    }
    // P4 Blackblade of Shahram's chance-on-hit Shahram 16602: an endless guardian (SpellDuration -1, SummonProperties 61) whose
    // SmartAI despawns it 1 s + 20 s after the summon and, at 1 s, casts one of six spells at random - each decoded as the
    // item's triggered child and cast from the owner: Flames (fire damage around), Curse (slow and melee haste around), Might
    // (a stun around), Fist (party haste rating), Blessing (party heal and mana over time) and Will (+50 stats on the master).
    {
        const auto* shahram=find(16602);
        assert(shahram&&shahram->unsupportedReason.empty()&&shahram->triggeredOnly&&shahram->summonPetEntry==10718&&
               shahram->summonGuardianEndless&&shahram->summonPetDurationMs==21000&&shahram->summonGuardianAtCaster);
        const uint32_t six[6]={16596,16597,16598,16599,16600,16601};
        for(const auto id:six){const auto* s=find(id);assert(s&&s->unsupportedReason.empty()&&s->triggeredOnly&&s->itemSpell);}
        assert(find(16596)->damage&&find(16596)->areaKind==1&&find(16600)->controlProfile==1&&find(16597)->snarePercent);
        assert(find(16599)->periodicHeal&&find(16599)->buffPeriodicEnergize==50&&find(16599)->areaKind==6&&find(16598)->buffSelfOnly);
        auto c=rewardContent();
        {auto copy=*shahram;copy.triggeredOnly=false;copy.itemSpell=false;c->spells.push_back(copy);} // cast by hand here
        for(const auto id:six)c->spells.push_back(*find(id));
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        c->npcs[0].health=1000000;c->npcs[0].level=60;c->npcs[0].damage=0;
        {auto def=c->npcs[0];def.id=10718;def.name="Shahram";def.loot.clear();c->npcs.push_back(def);}
        std::sort(c->npcs.begin(),c->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c);
        auto o=rewardPlayer(46);o.classId=1;o.race=1;o.level=60;o.resourceType=LocalResourceType::Rage;
        o.health=o.maxHealth=100000;o.knownSpells={16602};
        auto m=rewardNpc(190);m.health=m.maxHealth=1000000;m.level=60;m.x=o.x+3;m.y=o.y;m.targetGuid=0;
        g.setRemoteNpcs({m});
        std::set<uint32_t> seen;std::string message;
        for(int round=0;round<40;++round) {
            if(!g.execute(o,{LocalAction::CastSpell,0,16602},{&o},message)){std::cerr<<"shahram: "<<message<<"\n";std::abort();}
            uint64_t guid=0;
            for(const auto& pet:g.pets())if(pet.entry==10718&&pet.remainingMs>20000){guid=pet.guid;assert(pet.remainingMs<=21000);}
            assert(guid);
            // the combat history is a ring: walk only the entries these updates added
            const auto total=[&]{return g.overwrittenCombatEvents()+g.combatEvents().size();};const auto before=total();
            for(int i=0;i<24;++i)g.tick(.05f,{&o}); // past the 1 s cast
            const auto events=g.combatEvents();const auto added=std::min<uint64_t>(total()-before,events.size());
            for(size_t i=events.size()-added;i<events.size();++i)for(const auto id:six)if(events[i].spell==id&&events[i].source==o.guid)seen.insert(id);
            for(const auto& a:o.statAuras)for(const auto id:six)if(a.spellId==id&&a.remainingMs)seen.insert(id);
            bool alive=false;for(const auto& pet:g.pets())if(pet.guid==guid)alive=true;
            assert(alive);
            if(round==0) { // the SmartAI's despawn: gone 21 s after the summon
                for(int i=0;i<20*20;++i)g.tick(.05f,{&o});
                for(const auto& pet:g.pets())assert(pet.guid!=guid);
            } else for(auto& pet:const_cast<std::vector<LocalRealmPet>&>(g.pets()))if(pet.guid==guid)pet.remainingMs=1;
            g.tick(.05f,{&o});
            o.statAuras.clear();o.health=o.maxHealth;
        }
        std::cout<<"PASS Shahram: an endless guardian gone after its SmartAI's 21 s; its 1 s cast seen as";for(const auto id:seen)std::cout<<" "<<id;std::cout<<"\n";
        assert(seen.size()==6);
    }
    // 4.1902 SPELL_AURA_MOD_INCREASE_HEALTH_2 on a worn trinket's use (the Battlemaster's trinkets' Tremendous Fortitude 44055,
    // 1750 health for 15 s): AuraEffect::HandleAuraModIncreaseHealth raises the maximum and the health by the amount.
    {
        for(const uint32_t id:{44055u,55915u,60180u,67596u,67699u,67753u,71569u}){const auto* s=find(id);assert(s&&s->unsupportedReason.empty()&&s->buffHealth);}
        const auto* fortitude=find(44055);
        assert(fortitude->buffHealth==1750&&fortitude->durationMs==15000);
        auto c22=rewardContent();c22->spells.push_back(*fortitude);
        std::sort(c22->spells.begin(),c22->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition trinket;trinket.id=33832;trinket.name="Battlemaster's Determination";trinket.inventoryType=12;trinket.stack=1;c22->items.push_back(trinket);
        std::sort(c22->items.begin(),c22->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c22);
        auto u=rewardPlayer(36);u.classId=1;u.race=1;u.level=70;u.resourceType=LocalResourceType::Rage;u.maxMana=100;u.mana=0;
        u.inventory={{33832,1}};u.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket1)]=33832;
        g.tick(.05f,{&u});
        const uint32_t healthBefore=u.health;
        std::string message;
        if(!g.execute(u,{LocalAction::UseItem,0,33832},{&u},message)){std::cerr<<"fortitude: "<<message<<"\n";std::abort();}
        g.tick(.05f,{&u});
        const uint32_t raisedMax=u.maxHealth;
        assert(raisedMax>1750&&u.health==healthBefore+1750); // the health rises with the maximum
        const auto holds=[&]{for(const auto& a:u.statAuras)if(a.spellId==44055&&a.remainingMs)return true;return false;};
        uint32_t last=u.health;
        for(int i=0;i<17*4&&holds();++i){last=u.health;g.tick(.25f,{&u});}
        // both come back down at the expiry (the health by the amount, beside a quarter second's regeneration)
        assert(!holds()&&u.maxHealth==raisedMax-1750&&u.health+1750>=last&&u.health+1750<=last+100);
        std::cout<<"PASS Tremendous Fortitude: the Battlemaster's trinket gave 1750 health for 15 s\n";
    }
    // 4.1910 Longsight 12883 (the engineering goggles' use, 31 worn on-use rows): a channelled FAR_SIGHT at the user - its 1 s
    // cast, then the aura held for the endless channel, gone with the channel at the first move.
    {
        const auto* longsight=find(12883);
        assert(longsight&&longsight->unsupportedReason.empty()&&longsight->inertChannel&&longsight->inertUnitAura==1&&longsight->channelProfile==22);
        auto c23=rewardContent();c23->spells.push_back(*longsight);
        std::sort(c23->spells.begin(),c23->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition goggles;goggles.id=23762;goggles.name="Ultra-Spectropic Detection Goggles";goggles.inventoryType=1;goggles.stack=1;c23->items.push_back(goggles);
        std::sort(c23->items.begin(),c23->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c23);
        auto e=rewardPlayer(37);e.classId=1;e.race=1;e.level=70;e.resourceType=LocalResourceType::Rage;e.maxMana=100;e.mana=0;
        e.health=e.maxHealth=10000;e.inventory={{23762,1}};e.equipment[localEquipmentIndex(LocalEquipmentSlot::Head)]=23762;
        e.professions.push_back({202,375,375});
        std::string message;
        if(!g.execute(e,{LocalAction::UseItem,0,23762},{&e},message)){std::cerr<<"longsight: "<<message<<"\n";std::abort();}
        const auto held=[&]{for(const auto& a:e.statAuras)if(a.spellId==12883&&a.remainingMs)return true;return false;};
        assert(!held()); // the 1 s cast first
        for(int i=0;i<6;++i)g.tick(.25f,{&e});
        assert(held()&&e.castChanneling&&e.castingSpellId==12883);
        for(int i=0;i<40;++i)g.tick(.25f,{&e});
        assert(held()&&e.castChanneling); // no end of its own
        e.x+=5.f;
        for(int i=0;i<4;++i)g.tick(.25f,{&e});
        assert(!held()&&!e.castChanneling);
        std::cout<<"PASS Longsight: the goggles' far sight held on the wearer through the channel, gone at the move\n";
    }
    // 4.1910 the jewelcrafted boar figurines (Truesilver 26593, Felsteel 31038, Khorium 46782, Emerald 56188): a Shaman-family
    // SUMMON in effect 1 under SummonProperties 61 (SUMMON_TYPE_GUARDIAN, value 0: one) - a guardian, not a totem, for 35 s.
    {
        for(const auto [id,entry]:{std::pair<uint32_t,uint32_t>{26593,15935},{31038,17706},{46782,26238},{56188,30568}}) {
            const auto* s=find(id);
            assert(s&&s->unsupportedReason.empty()&&s->summonPetEntry==entry&&s->summonPetDurationMs==35000&&s->summonGuardianAtCaster&&s->summonPetEffectSlot==1);
        }
        auto c24=rewardContent();c24->spells.push_back(*find(26593));
        std::sort(c24->spells.begin(),c24->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {auto def=c24->npcs[0];def.id=15935;def.name="Truesilver Boar";def.loot.clear();c24->npcs.push_back(def);}
        std::sort(c24->npcs.begin(),c24->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition boar;boar.id=21763;boar.name="Figurine - Truesilver Boar";boar.inventoryType=12;boar.stack=1;c24->items.push_back(boar);
        std::sort(c24->items.begin(),c24->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c24);
        auto o=rewardPlayer(38);o.classId=1;o.race=1;o.level=60;o.resourceType=LocalResourceType::Rage;o.maxMana=100;o.mana=0;
        o.health=o.maxHealth=10000;o.inventory={{21763,1}};o.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket1)]=21763;
        o.professions.push_back({755,300,300});
        std::string message;
        if(!g.execute(o,{LocalAction::UseItem,0,21763},{&o},message)){std::cerr<<"boar: "<<message<<"\n";std::abort();}
        const auto boars=[&]{unsigned n=0;for(const auto& p:g.pets())if(p.entry==15935&&p.kind==LocalPetKind::Guardian)++n;return n;};
        assert(boars()==1);
        for(int i=0;i<36*4;++i)g.tick(.25f,{&o});
        assert(!boars());
        std::cout<<"PASS boar figurine: the Truesilver Boar a guardian at the user for 35 s\n";
    }
    // 4.1910 the weapon procs that are creature spells too (Rend 17504 / 21949, Arcane Blast 20883, Flurry Axe 18797): the
    // creature's copy no longer keeps the weapon's own from being decoded - both stand, the item's triggered.
    {
        for(const uint32_t id:{17504u,21949u,20883u,18797u}) {
            const auto* item=find(id);assert(item&&item->unsupportedReason.empty()&&item->triggeredOnly);
        }
        // 4.1990 one definition per id (detail::dedupeLocalSpellIds): the creature copies of Rend 17504 and Arcane Blast 20883 give
        // way to the weapon's definition - it alone stands (the creatures cast it), and the audit names each dropped copy.
        for(const uint32_t id:{17504u,20883u}) {
            assert(std::count_if(imported.spells.begin(),imported.spells.end(),[&](const auto& d){return d.id==id;})==1);
            assert(std::any_of(imported.audit.begin(),imported.audit.end(),[&](const auto& r){
                return r.id==id&&r.status=="duplicate id: npcOnly copy dropped for the player definition";}));
        }
        std::cout<<"PASS weapon procs beside creature spells: Rend, Arcane Blast and Flurry Axe decoded for the weapon, the creature copies dropped for it\n";
    }
    // 4.1910 the chance-on-hit shapes at the wearer: a power alone (Fist of Stone 21951 +50 mana, Power of the Sun King
    // 36070, Destiny Fulfilled 38284), a heal over time (Julie's Blessing 8348), a guardian (Dragon's Call 13049, Embers of
    // Azzinoth 40393), a timed party aura (Ancestor's Vengeance 16939), and Thunder Clap 13532's area strike.
    {
        for(const uint32_t id:{21951u,36070u,38284u,8348u,13049u,40393u,16939u,13532u}){const auto* s=find(id);assert(s&&s->unsupportedReason.empty()&&s->triggeredOnly);}
        assert(find(21951)->energizeMana==50&&find(8348)->periodicHeal&&find(13049)->summonPetEntry==8776&&find(40393)->summonPetEntry==23192);
        assert(find(16939)->areaKind==6&&find(13532)->areaKind==1&&find(13532)->damage);
        auto c25=rewardContent();c25->spells.push_back(*find(21951));
        std::sort(c25->spells.begin(),c25->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition mace;mace.id=17733;mace.name="Fist of Stone";mace.inventoryType=13;mace.stack=1;c25->items.push_back(mace);
        std::sort(c25->items.begin(),c25->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        c25->npcs[0].health=100000000;c25->npcs[0].level=60;c25->npcs[0].damage=0;
        LocalGameplay g;g.useContent(c25);
        auto pal=rewardPlayer(39);pal.classId=2;pal.race=1;pal.level=60;pal.resourceType=LocalResourceType::Mana;pal.maxMana=5000;pal.mana=0;
        pal.health=pal.maxHealth=100000;pal.inventory={{17733,1}};pal.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=17733;
        pal.meleeWeaponMain=17733;pal.meleePeriodMain=localMeleeSpeed(pal,*c25);
        auto m=rewardNpc(180);m.health=m.maxHealth=100000000;m.level=60;m.x=1;m.targetGuid=0;
        g.setRemoteNpcs({m});
        bool gained=false;unsigned swings=0;
        for(;swings<5000&&!gained;++swings){pal.mana=0;pal.attackTarget=m.guid;pal.attackTimer=0;g.tick(.001f,{&pal});if(pal.mana>=50)gained=true;}
        assert(gained&&pal.mana<60);
        std::cout<<"PASS chance-on-hit at the wearer: Fist of Stone gave 50 mana after "<<swings<<" swings; the power, heal over time, guardian, party and area shapes admitted\n";
    }
    // 4.1910 an item's timed APPLY_AREA_AURA_PARTY (Admiral's Hat 12022 and the pendants): the wearer holds the aura and
    // Aura::UpdateTargetMap keeps each party member within the radius under it - out of range it goes, back in it returns,
    // and it ends with the wearer's.
    {
        for(const uint32_t id:{12022u,18264u,25207u,25211u,25606u,25607u,26562u,31023u,31025u,31026u,31033u,31035u,55245u,55246u,55247u,55248u}) {
            const auto* s=find(id);assert(s&&s->unsupportedReason.empty()&&s->itemPartyAuraRadius>0.f&&localHasTimedAura(*s));
        }
        const auto* hat=find(12022);
        auto c26=rewardContent();c26->spells.push_back(*hat);
        std::sort(c26->spells.begin(),c26->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition item;item.id=10030;item.name="Admiral's Hat";item.inventoryType=1;item.stack=1;c26->items.push_back(item);
        std::sort(c26->items.begin(),c26->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c26);
        auto owner=rewardPlayer(40);owner.classId=1;owner.race=1;owner.level=60;owner.resourceType=LocalResourceType::Rage;owner.maxMana=100;owner.mana=0;
        owner.inventory={{10030,1}};owner.equipment[localEquipmentIndex(LocalEquipmentSlot::Head)]=10030;
        auto mate=rewardPlayer(41);mate.classId=1;mate.race=1;mate.level=60;mate.x=owner.x+5;mate.y=owner.y;
        auto stranger=rewardPlayer(42);stranger.classId=1;stranger.race=1;stranger.level=60;stranger.x=owner.x+5;stranger.y=owner.y+1;
        LocalParty party;party.id=1;party.members={owner.guid,mate.guid};assert(g.setPartyMembership({party}));
        std::vector<LocalRealmPlayer*> all{&owner,&mate,&stranger};
        const auto holds=[&](const LocalRealmPlayer& p){for(const auto& a:p.statAuras)if(a.spellId==12022&&a.remainingMs)return true;return false;};
        std::string message;
        if(!g.execute(owner,{LocalAction::UseItem,0,10030},all,message)){std::cerr<<"admiral's hat: "<<message<<"\n";std::abort();}
        g.tick(.5f,all);
        assert(holds(owner)&&holds(mate)&&!holds(stranger));
        const float r=hat->itemPartyAuraRadius;
        mate.x=owner.x+r+5.f;g.tick(.5f,all);
        assert(holds(owner)&&!holds(mate));
        mate.x=owner.x+2.f;g.tick(.5f,all);
        assert(holds(mate));
        for(const auto& a:owner.statAuras)if(a.spellId==12022)for(const auto& b:mate.statAuras)if(b.spellId==12022)assert(b.remainingMs==a.remainingMs);
        for(auto& a:owner.statAuras)if(a.spellId==12022)a.remainingMs=1;
        g.tick(.5f,all);g.tick(.5f,all);
        assert(!holds(owner)&&!holds(mate));
        std::cout<<"PASS party area aura: Admiral's Hat held on the wearer and the party member within "<<r<<" yd, lost out of range, back in range, gone with the wearer's\n";
    }
    // 4.1910 the party heals over time on the timed area aura (Citrine Pendant of Golden Healing 25608, Living Ruby Pendant
    // 31024): each tick heals the wearer and the party member in range, not a player outside the party.
    {
        for(const uint32_t id:{25608u,31024u}){const auto* s=find(id);assert(s&&s->unsupportedReason.empty()&&s->areaHealAuraParty&&s->periodicHeal&&s->areaHealAuraRadius>0.f);}
        const auto* citrine=find(25608);
        auto c27=rewardContent();c27->spells.push_back(*citrine);
        std::sort(c27->spells.begin(),c27->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition pendant;pendant.id=20967;pendant.name="Citrine Pendant of Golden Healing";pendant.inventoryType=2;pendant.stack=1;c27->items.push_back(pendant);
        std::sort(c27->items.begin(),c27->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c27);
        auto owner=rewardPlayer(43);owner.classId=5;owner.race=1;owner.level=60;owner.resourceType=LocalResourceType::Mana;owner.mana=owner.maxMana=5000;
        owner.inventory={{20967,1}};owner.equipment[localEquipmentIndex(LocalEquipmentSlot::Neck)]=20967;owner.maxHealth=10000;owner.health=5000;
        auto mate=rewardPlayer(44);mate.classId=1;mate.race=1;mate.level=60;mate.x=owner.x+5;mate.maxHealth=10000;mate.health=5000;
        auto stranger=rewardPlayer(45);stranger.classId=1;stranger.race=1;stranger.level=60;stranger.x=owner.x+5;stranger.y=owner.y+1;stranger.maxHealth=10000;stranger.health=5000;
        LocalParty party;party.id=1;party.members={owner.guid,mate.guid};assert(g.setPartyMembership({party}));
        std::vector<LocalRealmPlayer*> all{&owner,&mate,&stranger};
        std::string message;
        if(!g.execute(owner,{LocalAction::UseItem,0,20967},all,message)){std::cerr<<"citrine: "<<message<<"\n";std::abort();}
        for(int i=0;i<48;++i)g.tick(.5f,all); // 24 s: the 5 s amplitude's ticks
        const auto ticks=[&](uint64_t guid){unsigned n=0;for(const auto& e:g.combatEvents())if(e.spell==25608&&e.kind==LocalCombatEventKind::PeriodicHeal&&e.target==guid)++n;return n;};
        assert(ticks(owner.guid)>=2&&ticks(mate.guid)==ticks(owner.guid)&&!ticks(stranger.guid));
        std::cout<<"PASS party heal over time: Citrine Pendant healed the wearer and the party member "<<ticks(mate.guid)<<" times, not the stranger\n";
    }
    // 4.1910 the new chance-on-hit shapes proc through the real swing path (Player::CastItemCombatSpell), each to its own
    // unit: the struck creature (Thunder Clap's damage around it, Earthshaker's stun, Reduce Threat, Dispel Magic), the wearer
    // (Julie's Blessing's heal over time, Dragon's Call's guardian) and its party (Ancestor's Vengeance on the party member).
    {
        struct Case { uint32_t item, spell; uint8_t inventoryType; };
        for(const Case k:{Case{9639,13532,17},Case{17073,21152,17},Case{19166,23604,13},Case{12781,16908,13},Case{6660,8348,13},Case{10847,13049,17},Case{12802,16939,17}}) {
            auto cx=rewardContent();cx->spells.push_back(*find(k.spell));
            if(k.spell==16908){const auto* ai=find(1459);assert(ai&&ai->dispelType==1);cx->spells.push_back(*ai);}
            std::sort(cx->spells.begin(),cx->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            LocalItemDefinition weapon;weapon.id=k.item;weapon.name="Weapon";weapon.inventoryType=k.inventoryType;weapon.stack=1;cx->items.push_back(weapon);
            std::sort(cx->items.begin(),cx->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            cx->npcs[0].health=100000000;cx->npcs[0].level=60;cx->npcs[0].damage=0;
            if(k.spell==13049){auto def=cx->npcs[0];def.id=8776;def.name="Emerald Dragon Whelp";def.loot.clear();cx->npcs.push_back(def);
                std::sort(cx->npcs.begin(),cx->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});}
            LocalGameplay g;g.useContent(cx);
            auto w=rewardPlayer(46);w.classId=1;w.race=1;w.level=60;w.resourceType=LocalResourceType::Rage;w.maxMana=100;w.mana=0;
            w.health=w.maxHealth=100000;w.inventory={{k.item,1}};w.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=k.item;
            w.meleeWeaponMain=k.item;w.meleePeriodMain=localMeleeSpeed(w,*cx);
            auto mate=rewardPlayer(47);mate.level=60;mate.x=2;mate.health=mate.maxHealth=10000;
            LocalParty party;party.id=1;party.members={w.guid,mate.guid};assert(g.setPartyMembership({party}));
            auto m=rewardNpc(190);m.health=m.maxHealth=100000000;m.level=60;m.x=1;m.targetGuid=0;
            // Dispel Magic needs a magic buff on the creature (SPELL_FAILED_NOTHING_TO_DISPEL otherwise): Arcane Intellect 1459.
            if(k.spell==16908){LocalNpcBuff b;b.spellId=1459;b.remainingMs=b.durationMs=600000;m.npcBuffs.push_back(b);}
            g.setRemoteNpcs({m});
            std::vector<LocalRealmPlayer*> both{&w,&mate};
            const auto landed=[&]{
                if(k.spell==13049){for(const auto& p:g.pets())if(p.entry==8776)return true;return false;}
                if(k.spell==16908){for(const auto& x:g.npcs())if(x.guid==m.guid)for(const auto& b:x.npcBuffs)if(b.spellId==1459&&b.remainingMs)return false;return true;}
                if(k.spell==16939){bool a=false,b=false;for(const auto& x:w.statAuras)a=a||(x.spellId==16939&&x.remainingMs);for(const auto& x:mate.statAuras)b=b||(x.spellId==16939&&x.remainingMs);return a&&b;}
                for(const auto& e:g.combatEvents()) {
                    if(e.spell!=k.spell)continue;
                    if(k.spell==8348&&e.kind==LocalCombatEventKind::PeriodicHeal&&e.target==w.guid)return true;
                    if(k.spell==13532&&e.kind!=LocalCombatEventKind::SpellCast)return true;
                    if((k.spell==21152||k.spell==23604||k.spell==16908)&&e.target==m.guid&&e.kind!=LocalCombatEventKind::SpellCast)return true;
                }
                return false;};
            unsigned swings=0;
            for(;swings<6000&&!landed();++swings){w.attackTarget=m.guid;w.attackTimer=0;g.tick(.001f,both);if(k.spell==8348)for(int i=0;i<3;++i)g.tick(.2f,both);}
            if(!landed()){std::cerr<<"chance-on-hit runtime: "<<k.spell<<" never landed;";for(const auto& e:g.combatEvents())if(e.spell==k.spell)std::cerr<<" ev"<<int(e.kind)<<"->"<<e.target<<"/"<<e.attempted;
                std::cerr<<"\n";std::abort();}
            std::cout<<"PASS chance-on-hit runtime: "<<k.spell<<" from item "<<k.item<<" landed after "<<swings<<" swings\n";
        }
    }
    // 4.1910 the jewelcrafted figurines' use: the user's aura and its companion (SUMMON_TYPE_MINIPET) for the spell's duration -
    // Ruby Serpent 26599's +100 spell damage and healing with the serpent 15944 for 20 s.
    {
        for(const uint32_t id:{26571u,26576u,26599u,31039u,31040u,31047u,46780u,46783u,46784u}) {
            const auto* s=find(id);assert(s&&s->unsupportedReason.empty()&&s->companionEntry&&s->companionDurationMs==s->durationMs&&localHasTimedAura(*s));
        }
        const auto* serpent=find(26599);assert(serpent->companionEntry==15944);
        auto c28=rewardContent();c28->spells.push_back(*serpent);
        std::sort(c28->spells.begin(),c28->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {auto def=c28->npcs[0];def.id=15944;def.name="Ruby Serpent";def.loot.clear();c28->npcs.push_back(def);}
        std::sort(c28->npcs.begin(),c28->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition figurine;figurine.id=21769;figurine.name="Figurine - Ruby Serpent";figurine.inventoryType=12;figurine.stack=1;c28->items.push_back(figurine);
        std::sort(c28->items.begin(),c28->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c28);
        auto u=rewardPlayer(48);u.classId=8;u.race=1;u.level=60;u.resourceType=LocalResourceType::Mana;u.mana=u.maxMana=5000;
        u.inventory={{21769,1}};u.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket1)]=21769;u.professions.push_back({755,300,300});
        std::string message;
        if(!g.execute(u,{LocalAction::UseItem,0,21769},{&u},message)){std::cerr<<"figurine: "<<message<<"\n";std::abort();}
        g.tick(.25f,{&u});
        const auto companion=[&]{for(const auto& n:g.npcs())if(n.entry==15944&&n.npcCompanion&&n.npcSummoner==u.guid&&!n.npcUnsummoned&&!n.npcDespawned)return true;return false;};
        const auto holds=[&]{for(const auto& a:u.statAuras)if(a.spellId==26599&&a.remainingMs)return true;return false;};
        assert(holds()&&companion());
        for(int i=0;i<21*4;++i)g.tick(.25f,{&u});
        assert(!holds()&&!companion());
        std::cout<<"PASS figurine: Ruby Serpent's aura and its serpent companion for the 20 s, then neither\n";
    }
    // 4.1910 the engineering dragonlings (4073 / 12749 / 19804, SummonProperties 2081 with SUMMON_PROP_FLAG_USE_SUMMONER_FACTION):
    // Map::SummonCreature at the user's spot, the user's faction, for the 60 s.
    {
        for(const auto [id,entry]:{std::pair<uint32_t,uint32_t>{4073,2678},{12749,8615},{19804,12473}}) {
            const auto* s=find(id);assert(s&&s->unsupportedReason.empty()&&s->ownerFactionSummonEntry==entry&&s->ownerFactionSummonMs==60000);
        }
        auto c29=rewardContent();c29->spells.push_back(*find(4073));
        std::sort(c29->spells.begin(),c29->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {auto def=c29->npcs[0];def.id=2678;def.name="Mechanical Dragonling";def.loot.clear();c29->npcs.push_back(def);}
        std::sort(c29->npcs.begin(),c29->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition device;device.id=4396;device.name="Mechanical Dragonling";device.inventoryType=12;device.stack=1;c29->items.push_back(device);
        std::sort(c29->items.begin(),c29->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c29);
        auto u=rewardPlayer(49);u.classId=1;u.race=1;u.level=40;u.resourceType=LocalResourceType::Rage;u.maxMana=100;u.mana=0;
        u.inventory={{4396,1}};u.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket1)]=4396;u.professions.push_back({202,250,250});
        std::string message;
        if(!g.execute(u,{LocalAction::UseItem,0,4396},{&u},message)){std::cerr<<"dragonling: "<<message<<"\n";std::abort();}
        const auto dragonling=[&]()->const LocalRealmNpc*{for(const auto& n:g.npcs())if(n.entry==2678&&n.npcSummoner==u.guid&&!n.npcUnsummoned&&!n.npcDespawned&&!n.dead)return &n;return nullptr;};
        const auto* d=dragonling();
        assert(d&&!d->npcCompanion&&std::abs(d->x-u.x)<0.01f&&std::abs(d->y-u.y)<0.01f); // (its faction is the user's once the faction templates are installed)
        for(int i=0;i<61*4;++i)g.tick(.25f,{&u});
        assert(!dragonling());
        std::cout<<"PASS dragonling: the Mechanical Dragonling at the user for the 60 s\n";
    }
    // P13 the default case for SUMMON_CATEGORY_WILD and SUMMON_TYPE_NONE: the Wind-Up Train Wrecker 62949 (SummonProperties
    // 64, TARGET_DEST_CASTER_FRONT 1 yd: the combat reach 1.5 ahead, the creature's own faction, 60 s) and the Turkey Caller
    // 62012 (2001, TARGET_DEST_CASTER_RANDOM up to 50 yd, 120 s); the Winterfin First Responder 48739 is a guardian whose
    // value of 61 is not a count (SummonGuardian reads none), the Argent Knight 54307 one at a random point.
    {
        const auto* wrecker=find(62949);
        assert(wrecker&&wrecker->unsupportedReason.empty()&&wrecker->ownerFactionSummonEntry==33404&&wrecker->ownerFactionSummonWild&&
               !wrecker->ownerFactionSummonRandom&&std::abs(wrecker->ownerFactionSummonDist-1.f)<0.01f&&wrecker->ownerFactionSummonMs==60000);
        const auto* turkey=find(62012);
        assert(turkey&&turkey->unsupportedReason.empty()&&turkey->ownerFactionSummonEntry==32956&&turkey->ownerFactionSummonWild&&
               turkey->ownerFactionSummonRandom&&std::abs(turkey->ownerFactionSummonDist-50.f)<0.01f&&turkey->ownerFactionSummonMs==120000);
        const auto* responder=find(48739);assert(responder&&responder->unsupportedReason.empty()&&responder->summonPetEntry==27434&&responder->summonGuardianAtCaster);
        const auto* knight=find(54307);assert(knight&&knight->unsupportedReason.empty()&&knight->summonPetEntry==29337&&knight->summonGuardianRandom);
        auto c31=rewardContent();c31->spells.push_back(*wrecker);c31->spells.push_back(*turkey);
        std::sort(c31->spells.begin(),c31->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto [entry,name]:{std::pair<uint32_t,const char*>{33404,"Wind-Up Train Wrecker"},{32956,"Wild Turkey"}})
            {auto def=c31->npcs[0];def.id=entry;def.name=name;def.loot.clear();c31->npcs.push_back(def);}
        std::sort(c31->npcs.begin(),c31->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto [id,name]:{std::pair<uint32_t,const char*>{45057,"Wind-Up Train Wrecker"},{44844,"Turkey Caller"}})
            {LocalItemDefinition item;item.id=id;item.name=name;item.stack=1;c31->items.push_back(item);}
        std::sort(c31->items.begin(),c31->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c31);
        auto u=rewardPlayer(50);u.classId=1;u.race=1;u.level=80;u.resourceType=LocalResourceType::Rage;u.maxMana=100;u.mana=0;
        u.inventory={{45057,1},{44844,1}};
        std::string message;
        const auto summon=[&](uint32_t entry)->const LocalRealmNpc*{for(const auto& n:g.npcs())if(n.entry==entry&&n.npcSummoner==u.guid&&!n.npcUnsummoned&&!n.npcDespawned&&!n.dead)return &n;return nullptr;};
        if(!g.execute(u,{LocalAction::UseItem,0,45057},{&u},message)){std::cerr<<"train wrecker: "<<message<<"\n";std::abort();}
        const auto* w=summon(33404);
        assert(w&&!w->npcCompanion);
        const float wd=std::hypot(w->x-u.x,w->y-u.y);
        assert(std::abs(wd-1.5f)<0.05f);
        if(!g.execute(u,{LocalAction::UseItem,0,44844},{&u},message)){std::cerr<<"turkey caller: "<<message<<"\n";std::abort();}
        const auto* t=summon(32956);
        assert(t);
        const float td=std::hypot(t->x-u.x,t->y-u.y);
        assert(td>=1.49f&&td<=50.01f);
        for(int i=0;i<61*4;++i)g.tick(.25f,{&u});
        assert(!summon(33404)&&summon(32956));
        for(int i=0;i<60*4;++i)g.tick(.25f,{&u});
        assert(!summon(32956));
        std::cout<<"PASS default summons: the Train Wrecker "<<wd<<" yd ahead for the 60 s, the turkey "<<td
                 <<" yd off for the 120 s; the Winterfin First Responder and the Argent Knight decode as guardians\n";
    }
    // P13 the vehicle case under SUMMON_CATEGORY_WILD: the Trusty Copper Racer 60838 (SummonProperties 1181, SUMMON_TYPE_VEHICLE,
    // SUMMON_PROP_FLAG_USE_SUMMONER_FACTION) at TARGET_DEST_CASTER then TARGET_DEST_DEST_FRONT 1 yd: the racer exactly 1 yd
    // ahead (MovePosition, no combat reach), the user's faction, for the spell's 180 s.
    {
        const auto* racer=find(60838);
        assert(racer&&racer->unsupportedReason.empty()&&racer->ownerFactionSummonEntry==32233&&!racer->ownerFactionSummonWild&&
               racer->ownerFactionSummonExact&&std::abs(racer->ownerFactionSummonDist-1.f)<0.01f);
        for(const uint32_t id:{61021u,61022u}){const auto* r=find(id);assert(r&&r->unsupportedReason.empty()&&r->ownerFactionSummonExact);}
        auto c32=rewardContent();c32->spells.push_back(*racer);
        std::sort(c32->spells.begin(),c32->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {auto def=c32->npcs[0];def.id=32233;def.name="Trusty Copper Racer";def.loot.clear();c32->npcs.push_back(def);}
        std::sort(c32->npcs.begin(),c32->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {LocalItemDefinition item;item.id=44482;item.name="Trusty Copper Racer";item.stack=1;c32->items.push_back(item);}
        std::sort(c32->items.begin(),c32->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c32);
        auto u=rewardPlayer(50);u.classId=1;u.race=1;u.level=80;u.resourceType=LocalResourceType::Rage;u.maxMana=100;u.mana=0;
        u.inventory={{44482,1}};
        std::string message;
        const auto summon=[&]()->const LocalRealmNpc*{for(const auto& n:g.npcs())if(n.entry==32233&&n.npcSummoner==u.guid&&!n.npcUnsummoned&&!n.npcDespawned&&!n.dead)return &n;return nullptr;};
        if(!g.execute(u,{LocalAction::UseItem,0,44482},{&u},message)){std::cerr<<"copper racer: "<<message<<"\n";std::abort();}
        const auto* r=summon();
        assert(r&&!r->npcCompanion); // (its faction is the user's once the faction templates are installed)
        const float rd=std::hypot(r->x-u.x,r->y-u.y);
        assert(std::abs(rd-1.f)<0.05f);
        const uint32_t ms=racer->ownerFactionSummonMs;
        for(uint32_t i=0;i<ms/250+4;++i)g.tick(.25f,{&u});
        assert(!summon());
        std::cout<<"PASS copper racer: the racer "<<rd<<" yd ahead for "<<ms/1000<<" s\n";
    }
    // P13 an item aura's endless stacking child: Jom Gabbar 29602 ticks 29604 (attack power 65, SpellDuration -1, 10 stacks)
    // every 2 s for 20 s. AzerothCore 4e80596 casts it without a cast item and nothing ends it with its parent: the stacks
    // stay after the 20 s and after the trinket comes off, and death takes them (Unit::RemoveAllAurasOnDeath).
    {
        const auto* jom=find(29602);const auto* stack=find(29604);
        assert(jom&&jom->unsupportedReason.empty()&&stack&&stack->unsupportedReason.empty()&&stack->itemEndlessStack&&
               stack->maxAuraStacks==10&&stack->buffAttackPower==65&&stack->indefiniteDuration&&!stack->durationMs);
        for(const uint32_t id:{67737u,67746u,67735u,67743u,35095u,65000u,67723u,67739u}){const auto* s=find(id);assert(s&&s->unsupportedReason.empty()&&s->itemEndlessStack);}
        auto c32=rewardContent();c32->spells.push_back(*jom);c32->spells.push_back(*stack);
        std::sort(c32->spells.begin(),c32->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition trinket;trinket.id=23570;trinket.name="Jom Gabbar";trinket.inventoryType=12;trinket.stack=1;c32->items.push_back(trinket);
        std::sort(c32->items.begin(),c32->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c32);
        auto u=rewardPlayer(51);u.classId=1;u.race=1;u.level=70;u.resourceType=LocalResourceType::Rage;u.maxMana=100;u.mana=0;
        u.inventory={{23570,1}};u.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket1)]=23570;
        std::string message;
        if(!g.execute(u,{LocalAction::UseItem,0,23570},{&u},message)){std::cerr<<"jom gabbar: "<<message<<"\n";std::abort();}
        const auto stacks=[&]()->unsigned{for(const auto& a:u.statAuras)if(a.spellId==29604&&a.remainingMs)return a.stacks;return 0u;};
        g.tick(.25f,{&u});
        const unsigned first=stacks();
        assert(first>=1);
        for(int i=0;i<25*4;++i)g.tick(.25f,{&u});
        const unsigned held=stacks();
        assert(held==10); // ten ticks in the 20 s, capped at the StackAmount, still held after the parent ended
        u.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket1)]=0;u.inventory.clear();
        for(int i=0;i<10*4;++i)g.tick(.25f,{&u});
        assert(stacks()==10); // no cast item: unequipping leaves it
        u.health=0;u.dead=true;
        g.tick(.25f,{&u});
        assert(stacks()==0); // RemoveAllAurasOnDeath
        std::cout<<"PASS endless stacks: Jom Gabbar's 29604 reached "<<held<<" stacks, stayed after the 20 s and the unequip, and death took it\n";
    }
    // 4.1910 weapon procs' self buffs: Felstriker 16551 (MOD_WEAPON_CRIT_PERCENT and MOD_HIT_CHANCE +100 for 3 s) and Speed
    // Infusion 36479 (run speed +50 %, MOD_MELEE_HASTE +20 % for 30 s) proc through the swing path onto the wielder.
    {
        const auto* fel=find(16551);assert(fel&&fel->unsupportedReason.empty()&&fel->buffWeaponCritPct==100&&fel->buffMeleeHitPct==100&&fel->durationMs==3000);
        const auto* infusion=find(36479);assert(infusion&&infusion->unsupportedReason.empty()&&infusion->buffMeleeHastePct==20);
        auto c30=rewardContent();c30->spells.push_back(*fel);
        std::sort(c30->spells.begin(),c30->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition dagger;dagger.id=12590;dagger.name="Felstriker";dagger.inventoryType=13;dagger.stack=1;c30->items.push_back(dagger);
        std::sort(c30->items.begin(),c30->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        c30->npcs[0].health=100000000;c30->npcs[0].level=60;c30->npcs[0].damage=0;
        LocalGameplay g;g.useContent(c30);
        auto w=rewardPlayer(50);w.classId=4;w.race=1;w.level=60;w.resourceType=LocalResourceType::Energy;w.maxMana=100;w.mana=100;
        w.health=w.maxHealth=100000;w.inventory={{12590,1}};w.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=12590;
        w.meleeWeaponMain=12590;w.meleePeriodMain=localMeleeSpeed(w,*c30);
        auto m=rewardNpc(200);m.health=m.maxHealth=100000000;m.level=60;m.x=1;m.targetGuid=0;
        g.setRemoteNpcs({m});
        const auto before=localMeleeStats(w,*c30);
        const auto held=[&]{for(const auto& a:w.statAuras)if(a.spellId==16551&&a.remainingMs)return true;return false;};
        unsigned swings=0;
        for(;swings<6000&&!held();++swings){w.attackTarget=m.guid;w.attackTimer=0;g.tick(.001f,{&w});}
        assert(held());
        const auto during=localMeleeStats(w,*c30);
        assert(during.crit>=before.crit+99.f&&during.hit>=before.hit+99.f);
        std::cout<<"PASS weapon self buffs: Felstriker +100 % crit and hit after "<<swings<<" swings; Speed Infusion's haste admitted\n";
    }
    // 4.1916 Enrage 12686 (Ragehammer): physical MOD_DAMAGE_DONE 20 + 1 a level above 50 and the haste rating 50 - 1 a level
    // above 50 (SpellEffectInfo::CalcValue's RealPointsPerLevel); Static Electricity 3742 (Gahz'rilla Fang): a 15 s damage
    // shield of 15 nature at the wielder; Darkmoon Card: Greatness 57345 and Death's Choice 67702 / 67771: the scripted procs
    // that pick their stat buff (no trigger spell in the aura).
    {
        const auto* enrage=find(12686);assert(enrage&&enrage->unsupportedReason.empty()&&enrage->buffWeaponDamage==20&&
            enrage->buffSpellPerLevel==1.f&&enrage->buffRating==50&&enrage->buffRatingPerLevel==-1.f&&enrage->buffManaRegenInterruptPct==0);
        const auto* shock=find(3742);assert(shock&&shock->unsupportedReason.empty()&&shock->proc.effect==LocalProcEffect::MeleeDamageShield&&
            shock->proc.amount==15&&shock->durationMs==15000);
        for(const uint32_t id:{57345u,67702u,67771u,67353u}){const auto* s=find(id);assert(s&&s->unsupportedReason.empty()&&s->itemScriptedProc);}
        // Heartrazor 36041: MOD_ATTACK_POWER / MOD_RANGED_ATTACK_POWER 270 for 10 s, its own ProcFlags inert; Fury of Forgewright
        // 15494: two extra attacks beside a MOD_LANGUAGE the universal local chat ignores.
        const auto* heart=find(36041);assert(heart&&heart->unsupportedReason.empty()&&heart->buffAttackPower==270&&heart->buffRangedAttackPower==270);
        const auto* fury=find(15494);assert(fury&&fury->unsupportedReason.empty()&&fury->itemExtraAttacks==2);
        // Lacerations 10370: the struck unit's physical damage done +5; Fang of the Crystal Spider 17331: its cast time -10 %,
        // melee and ranged haste -11 %; Eskhandar's Rake 22639: 15 every 3 s beside a 60 % snare.
        const auto* lac=find(10370);assert(lac&&lac->unsupportedReason.empty()&&lac->debuffDamageDoneFlat==5&&lac->debuffDamageDoneFlatMask==1);
        const auto* fang=find(17331);assert(fang&&fang->unsupportedReason.empty()&&fang->debuffCastSpeedPct==-10&&fang->debuffMeleeHastePct==-11&&fang->debuffRangedHastePct==-11);
        const auto* rake=find(22639);assert(rake&&rake->unsupportedReason.empty()&&rake->snarePercent==60&&rake->periodicDamage);
        // World Breaker 36111: crit rating +900 for 4 s, two charges its done melee damage hits spend.
        const auto* breaker=find(36111);assert(breaker&&breaker->unsupportedReason.empty()&&breaker->buffRating==900&&breaker->itemBuffCharges==2&&
            breaker->proc.effect==LocalProcEffect::ConsumeOwnerAuraCharge&&breaker->proc.flags==0x14u&&breaker->proc.spellTypeMask==1);
        auto c31=rewardContent();c31->spells.push_back(*enrage);
        std::sort(c31->spells.begin(),c31->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c31);
        auto w=rewardPlayer(51);w.classId=1;w.race=1;w.level=60;w.resourceType=LocalResourceType::Rage;
        const auto before=localWeaponAmounts(w,*c31);
        LocalStatAura a;a.spellId=12686;a.remainingMs=15000;a.mapId=w.mapId;a.instanceId=w.instanceId;a.casterGuid=w.guid;a.casterLevel=60;
        w.statAuras.push_back(a);
        const auto during=localWeaponAmounts(w,*c31);
        assert(std::abs((during.low-before.low)-30.f)<0.01f&&std::abs((during.high-before.high)-30.f)<0.01f);
        std::cout<<"PASS weapon self buffs 2: Enrage +30 weapon damage at level 60; Static Electricity's shield; Greatness / Death's Choice / Idol of Mutilation, Heartrazor, Fury of Forgewright, Lacerations, Fang of the Crystal Spider, Eskhandar's Rake, World Breaker admitted\n";
    }
    // P4 Skullforge Brand 17484 (Skullforge Reaver 13361): 2 shadow every second on the struck unit (TARGET_UNIT_TARGET_ENEMY)
    // beside 2 health every second on the wielder (TARGET_UNIT_CASTER), each for 30 s.
    {
        const auto* brand=find(17484);assert(brand&&brand->unsupportedReason.empty()&&brand->periodicDamage==2&&brand->itemCasterPeriodicHeal==2&&
            brand->periodicIntervalMs==1000&&brand->durationMs==30000&&!brand->periodicHeal&&brand->triggeredOnly);
        auto c32=rewardContent();c32->spells.push_back(*brand);
        std::sort(c32->spells.begin(),c32->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition reaver;reaver.id=13361;reaver.name="Skullforge Reaver";reaver.inventoryType=13;reaver.stack=1;c32->items.push_back(reaver);
        std::sort(c32->items.begin(),c32->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        c32->npcs[0].health=100000000;c32->npcs[0].level=60;c32->npcs[0].damage=0;
        LocalGameplay g;g.useContent(c32);
        auto w=rewardPlayer(52);w.classId=1;w.race=1;w.level=60;w.resourceType=LocalResourceType::Rage;
        w.maxHealth=100000;w.health=50000;w.inventory={{13361,1}};w.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=13361;
        w.meleeWeaponMain=13361;w.meleePeriodMain=localMeleeSpeed(w,*c32);
        auto m=rewardNpc(201);m.health=m.maxHealth=100000000;m.level=60;m.x=1;m.targetGuid=0;
        g.setRemoteNpcs({m});
        g.tick(.001f,{&w});w.health=w.maxHealth/2; // after the first stat pass
        const auto procced=[&]{for(const auto& e:g.combatEvents())if(e.spell==17484&&e.source==w.guid)return true;return false;};
        unsigned steps=0;
        for(;steps<20000&&!procced();++steps){w.attackTarget=m.guid;w.attackTimer=0;g.tick(.001f,{&w});}
        assert(procced());
        w.attackTarget=0;w.health=w.maxHealth/2;const auto start=w.health; // no further swing refreshes the aura
        for(unsigned k=0;k<25;++k)g.tick(.1f,{&w});
        assert(w.health>start);
        // Soul Breaker 17506: 12 shadow every 3 s beside a flat mana leech of 12 every 3 s, EffectMultipleValue 0 (nothing gained).
        const auto* breaker=find(17506);assert(breaker&&breaker->unsupportedReason.empty()&&breaker->periodicDamage==12&&breaker->itemManaLeechFlat==12&&
            breaker->itemManaLeechMultiplier==0.f&&breaker->periodicIntervalMs==3000);
        // Phantom Strike 9806 / Faerie Fire 13752: armor -100 beside DISPEL_IMMUNITY of stealth (5) and invisibility (6);
        // Magic Disruption 36478: a dispel of DISPEL_SPE_NPC_ONLY (8) beside magic damage taken +5 %.
        for(const uint32_t id:{9806u,13752u}){const auto* s=find(id);assert(s&&s->unsupportedReason.empty()&&s->debuffDispelImmuneMask==0x60u&&s->triggeredOnly);}
        const auto* disrupt=find(36478);assert(disrupt&&disrupt->unsupportedReason.empty()&&disrupt->dispelTypes[0]==8&&disrupt->dispelTarget==2&&
            disrupt->dispelBesideAura&&disrupt->triggeredOnly);
        std::cout<<"PASS Skullforge Brand: the wielder healed "<<(w.health-start)<<" by its own heal over time after "<<steps<<" steps; Soul Breaker's mana leech admitted\n";
    }
    // P4 Call of the Ashbringer 28414 (Corrupted Ashbringer 22691): an unscripted DUMMY at the struck unit - held, inert.
    {
        const auto* call=find(28414);assert(call&&call->unsupportedReason.empty()&&call->inertDummyEffect&&call->triggeredOnly&&!call->damage&&!call->durationMs);
        std::cout<<"PASS Call of the Ashbringer: the unscripted dummy is held inert\n";
        // Persuasive Strike 52781 (Keleseth's Persuader): the scripted DUMMY is playerPersuasiveStrike's; its 4 s stun at the
        // struck unit decodes, and its RecoveryTime 10 s is kept for the proc.
        const auto* persuade=find(52781);assert(persuade&&persuade->unsupportedReason.empty()&&persuade->controlProfile&&persuade->durationMs==4000&&
            persuade->triggeredOnly&&persuade->cooldownMs==10000);
        std::cout<<"PASS Persuasive Strike: the 4 s stun and the 10 s recovery admitted\n";
    }
    // P4 Ravager 7717's Bladestorm 9632: the wielder channels 9 s, rooted and not swinging; every 3 s 9633 strikes each enemy
    // within 8 yd with the main hand (+5).
    {
        const auto* storm=find(9632);const auto* tick=find(9633);
        assert(storm&&storm->unsupportedReason.empty()&&storm->channelProfile==5&&storm->channelSelfRoot&&storm->channelTriggerSpell==9633&&
               storm->channelIntervalMs==3000&&storm->durationMs==9000&&storm->triggeredOnly);
        assert(tick&&tick->unsupportedReason.empty()&&tick->weaponStrike&&tick->areaKind==1&&tick->areaRadius==8.f&&tick->damage==5&&tick->triggeredOnly);
        auto c33=rewardContent();c33->spells.push_back(*storm);c33->spells.push_back(*tick);
        std::sort(c33->spells.begin(),c33->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition ravager;ravager.id=7717;ravager.name="Ravager";ravager.inventoryType=17;ravager.stack=1;
        c33->items.push_back(ravager);
        std::sort(c33->items.begin(),c33->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        c33->npcs[0].health=100000000;c33->npcs[0].level=40;c33->npcs[0].damage=0;
        LocalGameplay g;g.useContent(c33);
        auto w=rewardPlayer(53);w.classId=1;w.race=1;w.level=40;w.resourceType=LocalResourceType::Rage;
        w.inventory={{7717,1}};w.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=7717;
        w.meleeWeaponMain=7717;w.meleePeriodMain=localMeleeSpeed(w,*c33);
        auto m=rewardNpc(202);m.health=m.maxHealth=100000000;m.level=40;m.x=1;m.targetGuid=0;
        g.setRemoteNpcs({m});
        g.tick(.001f,{&w});
        unsigned steps=0;
        for(;steps<20000&&!(w.castChanneling&&w.castingSpellId==9632);++steps){w.attackTarget=m.guid;w.attackTimer=0;g.tick(.001f,{&w});}
        assert(w.castChanneling&&w.castingSpellId==9632&&(localPlayerControl(w,*c33)&2u));
        // stop swinging: once the channel ends the wielder's hits could roll a fresh Bladestorm before the end check
        w.attackTarget=0;
        const auto strikes=[&]{unsigned k=0;for(const auto& e:g.combatEvents())if(e.spell==9633&&e.source==w.guid)++k;return k;};
        for(unsigned k=0;k<35;++k)g.tick(.1f,{&w});
        assert(strikes()>=1);
        // the 9633 strikes are weapon hits that may roll a fresh Bladestorm (Spell::DoAllEffectOnTarget's CastItemCombatSpell),
        // restarting the channel: wait until a channel has ended with its root (at most 60 s)
        bool ended=false;
        for(unsigned k=0;k<600&&!ended;++k){g.tick(.1f,{&w});ended=!w.castChanneling&&!(localPlayerControl(w,*c33)&2u);}
        assert(ended);
        std::cout<<"PASS Ravager: Bladestorm channelled after "<<steps<<" steps, "<<strikes()<<" strikes, the root held for the channel\n";
    }
    // P4 Flame Wrath 11809's 16559: fire 130-170 on each enemy within 10 yd of the wielder, and 16560 on the wielder (15 s).
    {
        const auto* wrath=find(16559);const auto* shield=find(16560);
        assert(wrath&&wrath->unsupportedReason.empty()&&wrath->areaKind==1&&wrath->areaRadius==10.f&&wrath->damage==130&&wrath->damageMax==170&&
               wrath->itemTriggerSpells[1]==16560&&wrath->triggeredOnly);
        assert(shield&&shield->unsupportedReason.empty()&&shield->durationMs==15000&&shield->triggeredOnly);
        auto c34=rewardContent();c34->spells.push_back(*wrath);c34->spells.push_back(*shield);
        std::sort(c34->spells.begin(),c34->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition flame;flame.id=11809;flame.name="Flame Wrath";flame.inventoryType=17;flame.stack=1;c34->items.push_back(flame);
        std::sort(c34->items.begin(),c34->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        c34->npcs[0].health=100000000;c34->npcs[0].level=55;c34->npcs[0].damage=0;
        LocalGameplay g;g.useContent(c34);
        auto w=rewardPlayer(54);w.classId=1;w.race=1;w.level=55;w.resourceType=LocalResourceType::Rage;
        w.inventory={{11809,1}};w.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=11809;
        w.meleeWeaponMain=11809;w.meleePeriodMain=localMeleeSpeed(w,*c34);
        auto m=rewardNpc(203);m.health=m.maxHealth=100000000;m.level=55;m.x=1;m.targetGuid=0;
        g.setRemoteNpcs({m});
        g.tick(.001f,{&w});
        const auto held=[&]{for(const auto& a:w.statAuras)if(a.spellId==16560&&a.remainingMs)return true;return false;};
        unsigned steps=0;
        for(;steps<20000&&!held();++steps){w.attackTarget=m.guid;w.attackTimer=0;g.tick(.001f,{&w});}
        assert(held());
        bool burned=false;for(const auto& e:g.combatEvents())if(e.spell==16559&&e.source==w.guid)burned=true;
        assert(burned);
        std::cout<<"PASS Flame Wrath: the fire around the wielder and its 16560 on the wielder after "<<steps<<" steps\n";
    }
    // P13 F: the stack builders Unstable Power 24658 (Zandalarian Hero Charm 19950: 12 x 24659's +17 spell damage and healing,
    // a stack off each spell's hit) and Deadly Precision 71563 (Nevermelting Ice Crystal 50259: 5 x 71564's +184 crit rating, a
    // stack off each magic-school direct hit or heal that crits) - a priest's Flash Heals at a friend.
    const auto heldItems=[](const LocalRealmPlayer& p,uint32_t id){uint32_t n=0;for(const auto& s:p.inventory)if(s.itemId==id)n+=s.count;return n;};
    {
        for(const auto [id,stack,flags,count]:{std::tuple<uint32_t,uint32_t,uint32_t,uint8_t>{24658,24659,0x15550u,12},{71563,71564,0x15554u,5}}) {
            const auto* charm=find(id);const auto* child=find(stack);
            assert(charm&&charm->unsupportedReason.empty()&&charm->itemStackSpell==stack&&charm->itemStackDropFlags==flags&&localItemOnUseShape(*charm));
            assert(child&&child->unsupportedReason.empty()&&child->maxAuraStacks==count);
        }
        assert(find(24659)->buffSpellDamage==17&&find(24659)->buffSpellHealing==17&&find(71564)->buffRating==184);
        const auto* flash=find(2061);assert(flash&&flash->heal);
        for(const auto [item,charmId,stack]:{std::tuple<uint32_t,uint32_t,uint32_t>{19950,24658,24659},{50259,71563,71564}}) {
            auto c=rewardContent();for(const uint32_t s:{charmId,stack,2061u})c->spells.push_back(*find(s));
            std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            LocalItemDefinition trinket;trinket.id=item;trinket.name="Charm";trinket.inventoryType=12;trinket.stack=1;c->items.push_back(trinket);
            std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            LocalGameplay g;g.useContent(c);
            auto pr=rewardPlayer(61);pr.classId=5;pr.race=1;pr.level=80;pr.resourceType=LocalResourceType::Mana;pr.mana=pr.maxMana=1000000;
            pr.health=pr.maxHealth=100000;pr.knownSpells={2061};pr.inventory={{item,1}};
            pr.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket1)]=item;
            auto mate=rewardPlayer(62);mate.level=80;mate.maxHealth=1000000;mate.health=1000;mate.x=5;
            std::vector<LocalRealmPlayer*> both{&pr,&mate};
            g.tick(0,both);
            const auto powerBefore=localPlayerSpellPower(pr,*c,true,2);
            std::string msg;
            if(!g.execute(pr,{LocalAction::UseItem,0,item},both,msg)){std::cerr<<"stack charm: "<<msg<<"\n";std::abort();}
            const auto stacks=[&]()->unsigned{for(const auto& a:pr.statAuras)if(a.spellId==stack&&a.remainingMs)return a.stacks;return 0;};
            const unsigned full=find(stack)->maxAuraStacks;
            assert(stacks()==full);
            if(stack==24659)assert(localPlayerSpellPower(pr,*c,true,2)==powerBefore+17*12);
            unsigned crits=0;
            for(unsigned cast=0;cast<3;++cast) {
                if(!g.execute(pr,{LocalAction::CastSpell,mate.guid,2061},both,msg)){std::cerr<<"flash: "<<msg<<"\n";std::abort();}
                for(int i=0;i<40;++i)g.tick(.05f,both);
                mate.health=1000;
            }
            for(const auto& e:g.combatEvents())if(e.spell==2061&&e.kind==LocalCombatEventKind::DirectHeal&&e.source==pr.guid&&e.outcome==LocalMeleeOutcome::Critical)++crits;
            if(stack==24659)assert(stacks()==full-3);
            else assert(stacks()+std::min(crits,full)==full);
        }
    }
    std::cout<<"PASS stack builders 2: Unstable Power's 12 stacks lost one a Flash Heal, Deadly Precision's 5 one a critical heal\n";
    // P13 F: the item self channels (decodeClientChannelProfile 24) - Glimmering Naaru Sliver 34430's Evocation 45052 (250 mana a
    // second for 8 s), Circle of Flame 11808's 17447 (75 mana and 75 fire on the wearer a second for 10 s), the Potion of
    // Nightmares 40081's Nightmare Slumber 53753 (900 health and 900 mana a second for 6 s); a move ends the channel.
    {
        const auto* evocation=find(45052);const auto* circle=find(17447);const auto* slumber=find(53753);
        assert(evocation&&evocation->unsupportedReason.empty()&&evocation->channelProfile==24&&evocation->channelEnergizeMana==250&&
               evocation->channelIntervalMs==1000&&evocation->durationMs==8000&&!evocation->channelSelfDamage&&localItemOnUseShape(*evocation));
        assert(circle&&circle->unsupportedReason.empty()&&circle->channelProfile==24&&circle->channelEnergizeMana==75&&circle->channelSelfDamage==75&&
               circle->durationMs==10000&&localItemOnUseShape(*circle));
        assert(slumber&&slumber->unsupportedReason.empty()&&slumber->channelProfile==24&&slumber->channelSelfHeal==900&&slumber->channelEnergizeMana==900&&
               slumber->durationMs==6000&&localItemOnUseShape(*slumber));
        for(const auto [item,spell,inventoryType]:{std::tuple<uint32_t,uint32_t,uint8_t>{34430,45052,12},{11808,17447,1},{40081,53753,0}}) {
            auto c=rewardContent();c->spells.push_back(*find(spell));
            std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            LocalItemDefinition it;it.id=item;it.name="Channel item";it.inventoryType=inventoryType;it.stack=inventoryType?1:20;c->items.push_back(it);
            std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            for(const bool moved:{false,true}) {
                LocalGameplay g;g.useContent(c);
                auto pm=rewardPlayer(63);pm.classId=8;pm.race=1;pm.level=80;pm.resourceType=LocalResourceType::Mana;pm.maxMana=100000;pm.mana=1000;
                pm.maxHealth=100000;pm.health=50000;pm.inventory={{item,1}};
                if(inventoryType)for(size_t slot=0;slot<pm.equipment.size();++slot)if(localEquipmentFits(inventoryType,0,slot)){pm.equipment[slot]=item;break;}
                g.tick(0,{&pm});
                std::string msg;
                if(!g.execute(pm,{LocalAction::UseItem,0,item},{&pm},msg)){std::cerr<<"self channel "<<spell<<": "<<msg<<"\n";std::abort();}
                assert(pm.castChanneling&&pm.castingSpellId==spell);
                if(!inventoryType)assert(!heldItems(pm,item)); // the potion went
                const auto manaStart=pm.mana;
                const auto selfEvents=[&]{unsigned k=0;for(const auto& e:g.combatEvents())if(e.spell==spell&&e.target==pm.guid&&
                    (e.kind==LocalCombatEventKind::PeriodicDamage||e.kind==LocalCombatEventKind::PeriodicHeal))++k;return k;};
                if(moved){g.tick(1.1f,{&pm});pm.x+=3;g.tick(.1f,{&pm});assert(!pm.castChanneling);
                    const auto after=pm.mana;const auto events=selfEvents();g.tick(2.f,{&pm});
                    assert(selfEvents()==events&&pm.mana<after+find(spell)->channelEnergizeMana);continue;} // no tick after the move (regen aside)
                const unsigned ticks=find(spell)->durationMs/1000;
                for(unsigned i=0;i<ticks*10+5;++i){pm.mana=std::min(pm.mana,pm.maxMana-1000);g.tick(.1f,{&pm});}
                assert(!pm.castChanneling);
                unsigned damage=0,heals=0;
                for(const auto& e:g.combatEvents()) {
                    if(e.spell!=spell||e.target!=pm.guid)continue;
                    if(e.kind==LocalCombatEventKind::PeriodicDamage)++damage;
                    if(e.kind==LocalCombatEventKind::PeriodicHeal)++heals;
                }
                assert(damage==(spell==17447?ticks:0u)&&heals==(spell==53753?ticks:0u));
                assert(pm.mana>=manaStart+find(spell)->channelEnergizeMana*(ticks-1)||pm.mana>=pm.maxMana-1000);
            }
        }
    }
    std::cout<<"PASS item self channels: Evocation's mana, Circle of Flame's mana and burn, Nightmare Slumber's heal and mana, each tick; a move ended them\n";
    // P13 F: Restore Ammo 67538 (Red Rider Air Rifle Ammo 48601): Spell::EffectRechargeManagem - the rifle's 200 shots back.
    {
        const auto* ammo=find(67538);
        assert(ammo&&ammo->unsupportedReason.empty()&&ammo->rechargeItemId==kLocalRedRiderAirRifle&&!ammo->createItemId&&localItemOnUseShape(*ammo));
        auto c=rewardContent();c->spells.push_back(*ammo);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition box;box.id=48601;box.name="Red Rider Air Rifle Ammo";box.stack=20;c->items.push_back(box);
        LocalItemDefinition rifle;rifle.id=kLocalRedRiderAirRifle;rifle.name="Red Rider Air Rifle";rifle.stack=1;c->items.push_back(rifle);
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c);
        auto pa=rewardPlayer(64);pa.level=20;pa.inventory={{48601,2},{kLocalRedRiderAirRifle,1}};
        for(auto& st:pa.inventory)if(st.itemId==kLocalRedRiderAirRifle)st.instance.spellChargesSpent=150;
        g.tick(0,{&pa});
        std::string msg;
        if(!g.execute(pa,{LocalAction::UseItem,0,48601},{&pa},msg)){std::cerr<<"restore ammo: "<<msg<<"\n";std::abort();}
        for(const auto& st:pa.inventory)if(st.itemId==kLocalRedRiderAirRifle)assert(st.instance.spellChargesSpent==0);
        assert(heldItems(pa,48601)==1);
    }
    std::cout<<"PASS Restore Ammo: the Red Rider Air Rifle's shots refilled, one box spent\n";
    // P13 F: Goblin Dragon Gun 13183 (item 10727): a 10 s self channel whose PERIODIC_TRIGGER_SPELL casts 13184 every second -
    // 61-69 fire at each enemy in the cone before the user; a creature behind the user stays untouched.
    {
        const auto* gun=find(13183);const auto* burn=find(13184);
        assert(gun&&gun->unsupportedReason.empty()&&gun->channelProfile==5&&gun->itemUseChannel&&gun->channelTriggerSpell==13184&&
               gun->channelIntervalMs==1000&&gun->durationMs==10000&&localItemOnUseShape(*gun));
        assert(burn&&burn->unsupportedReason.empty()&&burn->areaKind==1&&burn->areaConeDegrees>0&&burn->damage==61&&burn->damageMax==69);
        auto c=rewardContent();for(const uint32_t s:{13183u,13184u})c->spells.push_back(*find(s));
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition gunItem;gunItem.id=10727;gunItem.name="Goblin Dragon Gun";gunItem.inventoryType=12;gunItem.stack=1;c->items.push_back(gunItem);
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        auto& def=c->npcs[0];def.health=100000000;def.level=40;def.damage=0;
        LocalGameplay g;g.useContent(c);
        auto pg=rewardPlayer(66);pg.level=40;pg.health=pg.maxHealth=100000;pg.orientation=0.f;pg.inventory={{10727,1}};
        pg.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket1)]=10727;
        std::vector<LocalRealmNpc> pack;
        for(unsigned k=0;k<2;++k){auto m=rewardNpc(80+k);m.health=m.maxHealth=100000000;m.level=40;m.x=k?-6.f:6.f;m.y=0;m.targetGuid=0;pack.push_back(m);}
        g.setRemoteNpcs(pack);
        g.tick(0,{&pg});
        std::string msg;
        if(!g.execute(pg,{LocalAction::UseItem,0,10727},{&pg},msg)){std::cerr<<"dragon gun: "<<msg<<"\n";std::abort();}
        assert(pg.castChanneling&&pg.castingSpellId==13183);
        const auto hits=[&](size_t k){unsigned n=0;for(const auto& e:g.combatEvents())if(e.spell==13184&&e.target==pack[k].guid&&e.source==pg.guid)++n;return n;};
        for(int i=0;i<105;++i)g.tick(.1f,{&pg});
        assert(!pg.castChanneling);
        std::cout<<"PASS Goblin Dragon Gun: "<<hits(0)<<" burns at the creature in front, "<<hits(1)<<" behind\n";
        assert(hits(0)>=8&&hits(0)<=10&&hits(1)==0);
    }
    // P13 F: Dire Drunkard 51955 (Empty Mug of Direbrew 38287): +278 attack power and ranged attack power for 20 s; its
    // SPELL_AURA_NONE effect inert.
    {
        const auto* mug=find(51955);
        assert(mug&&mug->unsupportedReason.empty()&&mug->buffAttackPower==278&&mug->buffRangedAttackPower==278&&mug->durationMs==20000&&
               localItemOnUseShape(*mug));
        auto c=rewardContent();c->spells.push_back(*mug);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition it;it.id=38287;it.name="Empty Mug of Direbrew";it.inventoryType=12;it.stack=1;c->items.push_back(it);
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c);
        auto pd=rewardPlayer(67);pd.level=70;pd.inventory={{38287,1}};pd.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket1)]=38287;
        g.tick(0,{&pd});
        std::string msg;
        if(!g.execute(pd,{LocalAction::UseItem,0,38287},{&pd},msg)){std::cerr<<"dire drunkard: "<<msg<<"\n";std::abort();}
        const auto held=[&]{for(const auto& a:pd.statAuras)if(a.spellId==51955&&a.remainingMs)return true;return false;};
        assert(held());
        for(int i=0;i<210;++i)g.tick(.1f,{&pd});
        assert(!held());
    }
    std::cout<<"PASS Dire Drunkard: the mug's attack power held 20 s\n";
    // P13 F: the on-use mounts - the Borrowed Broom 44604's 61289 (+170 % mounted speed), the Little White Stallion Bridle
    // 49289's 68768 and the Little Ivory Raptor Whistle 49288's 68769 (no speed); the bridle's 1.5 s cast mounts a character
    // without riding skill and spends the bridle.
    {
        const auto* broom=find(61289);const auto* stallion=find(68768);const auto* raptor=find(68769);
        assert(broom&&broom->unsupportedReason.empty()&&broom->itemMount&&broom->mountDisplayId&&broom->mountSpeedPercent==170&&localItemOnUseShape(*broom));
        assert(stallion&&stallion->unsupportedReason.empty()&&stallion->itemMount&&stallion->mountDisplayId&&stallion->mountSpeedPercent==0&&localItemOnUseShape(*stallion));
        assert(raptor&&raptor->unsupportedReason.empty()&&raptor->itemMount&&raptor->mountDisplayId&&raptor->mountSpeedPercent==0&&localItemOnUseShape(*raptor));
        auto c=rewardContent();c->spells.push_back(*stallion);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition it;it.id=49289;it.name="Little White Stallion Bridle";it.stack=1;c->items.push_back(it);
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c);
        auto pm=rewardPlayer(68);pm.level=10;pm.race=1;pm.ridingSkill=0;pm.inventory={{49289,1}};
        g.tick(0,{&pm});
        std::string msg;
        if(!g.execute(pm,{LocalAction::UseItem,0,49289},{&pm},msg)){std::cerr<<"stallion: "<<msg<<"\n";std::abort();}
        for(int i=0;i<25&&pm.mountSpellId!=68768;++i)g.tick(.1f,{&pm});
        assert(pm.mountSpellId==68768&&!heldItems(pm,49289));
    }
    std::cout<<"PASS on-use mounts: the broom's 170 %, the ponies' none; the bridle mounted a character without riding\n";
    // P13 F: Sprung! 61815 (Spring Flowers 45073) and Lovely Rose 71087: an inert dummy at the explicit unit whose
    // ExcludeTargetAuraSpell is Sprung! - a unit already holding it refuses another's cast.
    {
        for(const uint32_t id:{61815u,71087u}){const auto* x=find(id);assert(x&&x->unsupportedReason.empty()&&x->excludeTargetAuraSpell==61815&&x->inertUnitAura==25&&localItemOnUseShape(*x));}
        auto c=rewardContent();c->spells.push_back(*find(61815));
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition fl;fl.id=45073;fl.name="Spring Flowers";fl.inventoryType=13;fl.stack=1;c->items.push_back(fl);
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        auto& def=c->npcs[0];def.health=100000;def.level=10;def.damage=0;
        LocalGameplay g;g.useContent(c);
        auto pa=rewardPlayer(69);pa.level=10;pa.inventory={{45073,1}};pa.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=45073;
        auto pb=rewardPlayer(70);pb.level=10;pb.x=1;pb.inventory={{45073,1}};pb.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=45073;
        auto m=rewardNpc(90);m.x=3;m.health=m.maxHealth=100000;m.level=10;m.targetGuid=0;g.setRemoteNpcs({m});
        std::vector<LocalRealmPlayer*> both{&pa,&pb};
        g.tick(0,both);
        std::string msg;
        if(!g.execute(pa,{LocalAction::UseItem,m.guid,45073},both,msg)){std::cerr<<"sprung: "<<msg<<"\n";std::abort();}
        bool held=false;for(const auto& n:g.npcs())if(n.guid==m.guid)for(const auto& b:n.npcBuffs)if(b.spellId==61815)held=true;
        assert(held);
        assert(!g.execute(pb,{LocalAction::UseItem,m.guid,45073},both,msg));
        if(!g.execute(pb,{LocalAction::UseItem,pa.guid,45073},both,msg)){std::cerr<<"sprung at a player: "<<msg<<"\n";std::abort();}
    }
    std::cout<<"PASS Sprung!: the flowered creature refused a second character's flowers, the other character took them\n";
    // P13 F: Power Circle 45042 (Shifting Naaru Sliver 34429): 45043's 15 s circle at the user's spot - Limitless Power 45044
    // (+320 spell damage and healing) while the user stands inside, gone outside, back inside for what the circle has left.
    {
        const auto* sliver=find(45042);const auto* power=find(45044);
        assert(sliver&&sliver->unsupportedReason.empty()&&sliver->powerCircleBuff==45044&&sliver->powerCircleMs==15000&&sliver->powerCircleRadius>0.f&&
               localItemOnUseShape(*sliver));
        assert(power&&power->unsupportedReason.empty()&&power->buffSpellDamage==320&&power->buffSpellHealing==320);
        auto c=rewardContent();for(const uint32_t s:{45042u,45044u})c->spells.push_back(*find(s));
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition it;it.id=34429;it.name="Shifting Naaru Sliver";it.inventoryType=12;it.stack=1;c->items.push_back(it);
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c);
        auto pc=rewardPlayer(71);pc.classId=8;pc.level=70;pc.inventory={{34429,1}};pc.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket1)]=34429;
        g.tick(0,{&pc});
        std::string msg;
        if(!g.execute(pc,{LocalAction::UseItem,0,34429},{&pc},msg)){std::cerr<<"power circle: "<<msg<<"\n";std::abort();}
        const auto left=[&]()->uint32_t{for(const auto& a:pc.statAuras)if(a.spellId==45044&&a.remainingMs)return a.remainingMs;return 0;};
        assert(left()>14000);
        for(int i=0;i<20;++i)g.tick(.1f,{&pc});
        const float x0=pc.x;pc.x+=sliver->powerCircleRadius+5.f;g.tick(.1f,{&pc});
        assert(!left());
        pc.x=x0;g.tick(.1f,{&pc});
        assert(left()>0&&left()<=13000);
        for(int i=0;i<140;++i)g.tick(.1f,{&pc});
        assert(!left());
    }
    std::cout<<"PASS Power Circle: Limitless Power inside the circle, lost outside, back for the circle's rest\n";
    // P13 F: Dire Brew 51010 (item 38320): the linked Dark Iron Dwarf Disguise's model (creature 1169) for the brew's aura,
    // drunk +10.
    {
        const auto* brew=find(51010);
        assert(brew&&brew->unsupportedReason.empty()&&brew->buffTransformEntry==1169&&brew->inebriate==10&&brew->durationMs&&localItemOnUseShape(*brew));
        auto c=rewardContent();c->spells.push_back(*brew);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition it;it.id=38320;it.name="Dire Brew";it.stack=20;c->items.push_back(it);
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c);
        auto pb=rewardPlayer(72);pb.level=70;pb.inventory={{38320,2}};
        g.tick(0,{&pb});
        std::string msg;
        if(!g.execute(pb,{LocalAction::UseItem,0,38320},{&pb},msg)){std::cerr<<"dire brew: "<<msg<<"\n";std::abort();}
        bool worn=false;for(const auto& a:pb.statAuras)if(a.spellId==51010&&a.remainingMs&&a.transformDisplayId)worn=true;
        assert(worn&&pb.drunk==10&&heldItems(pb,38320)==1);
    }
    std::cout<<"PASS Dire Brew: the Dark Iron dwarf's model and the drink\n";
    // P13 F: Linken's Boomerang 15712 (item 11905): 113-187 physical at the enemy; spell_item_linken_boomerang's 3 % each of
    // Disarm 15752 and Knockdown 15753 at the unit hit, their default TRIGGER_SPELLs prevented.
    {
        const auto* boom=find(15712);
        assert(boom&&boom->unsupportedReason.empty()&&boom->damage==113&&boom->itemHitChanceSpells[0]==15752&&boom->itemHitChanceSpells[1]==15753&&
               boom->itemHitChancePct==3&&!localItemTriggers(*boom)&&localItemOnUseShape(*boom));
        assert(find(15752)&&find(15752)->debuffDisarmMask&&find(15753)&&find(15753)->controlProfile==1);
        auto c=rewardContent();for(const uint32_t s:{15712u,15752u,15753u})c->spells.push_back(*find(s));
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition it;it.id=11905;it.name="Linken's Boomerang";it.inventoryType=12;it.stack=1;c->items.push_back(it);
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        auto& def=c->npcs[0];def.health=100000000;def.level=40;def.damage=0;
        LocalGameplay g;g.useContent(c);
        auto pl=rewardPlayer(73);pl.level=50;pl.inventory={{11905,1}};pl.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket1)]=11905;
        auto m=rewardNpc(91);m.x=8;m.health=m.maxHealth=100000000;m.level=40;m.targetGuid=0;g.setRemoteNpcs({m});
        g.tick(0,{&pl});
        std::string msg;
        if(!g.execute(pl,{LocalAction::UseItem,m.guid,11905},{&pl},msg)){std::cerr<<"boomerang: "<<msg<<"\n";std::abort();}
        for(int i=0;i<20;++i)g.tick(.1f,{&pl});
        bool hit=false;for(const auto& e:g.combatEvents())if(e.spell==15712&&e.target==m.guid&&e.source==pl.guid)hit=true;
        assert(hit);
    }
    std::cout<<"PASS Linken's Boomerang: the throw struck, its chance children decoded\n";
    // P13 F: Pet Mana Regen 37375 / Kill Command Pet Boost 60143: PROC_TRIGGER_SPELL of 18350 with no ProcFlags and no spell_proc
    // row - never procs, held inert.
    for(const uint32_t id:{37375u,60143u}){const auto* x=find(id);assert(x&&x->unsupportedReason.empty()&&x->inertDummyEffect&&!x->itemProcSpell&&localItemOnUseShape(*x));}
    std::cout<<"PASS inert pet set bonuses: 37375 and 60143 held, nothing to proc\n";
    // P13 F: the Argent Tournament Invitation 45705's Teleport 63826 (a cast time) - no spell_target_position row: the user stays, the
    // invitation goes.
    {
        const auto* tp=find(63826);
        assert(tp&&tp->unsupportedReason.empty()&&tp->inertDummyEffect&&!tp->casterTeleport&&localItemOnUseShape(*tp));
        auto c=rewardContent();c->spells.push_back(*tp);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition it;it.id=45705;it.name="Argent Tournament Invitation";it.stack=1;c->items.push_back(it);
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c);
        auto pt=rewardPlayer(74);pt.level=80;pt.inventory={{45705,1}};
        g.tick(0,{&pt});
        const float x0=pt.x,y0=pt.y;const auto map0=pt.mapId;
        std::string msg;
        if(!g.execute(pt,{LocalAction::UseItem,0,45705},{&pt},msg)){std::cerr<<"invitation: "<<msg<<"\n";std::abort();}
        assert(pt.castingSpellId==63826);
        for(int i=0;i<200&&pt.castingSpellId;++i)g.tick(.1f,{&pt}); // its cast time
        assert(pt.x==x0&&pt.y==y0&&pt.mapId==map0&&!heldItems(pt,45705));
    }
    std::cout<<"PASS Argent Tournament Invitation: spent, the user where it stood\n";
    // the transforms and their held auras, the ally chains and the creates - decoded as AzerothCore 4e80596 runs them.
    {
        const auto* sphere=find(50477);
        assert(sphere&&sphere->unsupportedReason.empty()&&sphere->createItemId==38308&&sphere->createItemCount==1&&sphere->createItemAtTarget&&localItemOnUseShape(*sphere));
        const auto* moon=find(6298);
        assert(moon&&moon->unsupportedReason.empty()&&moon->buffTransformEntry==2237&&moon->buffInvisibility&&moon->itemDismount&&moon->buffSelfOnly&&moon->durationMs==300000);
        const auto* ape=find(48332);const auto* apeChild=find(48333);
        assert(ape&&ape->unsupportedReason.empty()&&ape->buffTransformEntry==1108&&ape->buffInertDummy&&ape->itemTriggerSpells[2]==48333&&localItemBuffShape(*ape));
        assert(apeChild&&apeChild->unsupportedReason.empty()&&apeChild->buffInertDummy&&apeChild->triggeredOnly&&apeChild->durationMs==300000);
        const auto* bonk=find(61819);
        assert(bonk&&bonk->unsupportedReason.empty()&&bonk->buffTransformEntry==16372&&bonk->buffPacify==3&&bonk->buffMechanicImmunityMask==(1u<<21)&&
               bonk->buffImmunityPurges&&!bonk->buffSelfOnly&&bonk->durationMs==15000);
        const auto* path=find(50247);const auto* camo=find(28489);
        assert(path&&path->unsupportedReason.empty()&&path->buffInertDummy&&!path->itemPeriodicTriggerSpell&&path->durationMs==300000&&localItemBuffShape(*path));
        assert(camo&&camo->unsupportedReason.empty()&&camo->buffInertDummy&&camo->durationMs==3600000&&localItemBuffShape(*camo));
        for(const auto [id,low,high]:{std::tuple<uint32_t,uint32_t,uint32_t>{18805,150,250},{23064,375,625}}) {
            const auto* rec=find(id);
            assert(rec&&rec->unsupportedReason.empty()&&rec->itemAllyDispelMechanic==17&&rec->heal==low&&rec->healMax==high&&
                   rec->healTargetEnergizeMana==low&&rec->healTargetEnergizeManaMax==high&&localItemAllyHealShape(*rec));
        }
        const auto* charge=find(22641);const auto* knock=find(13327);
        assert(charge&&charge->unsupportedReason.empty()&&charge->chargeTarget&&charge->chargeTriggerSpells[0]==13327&&!charge->chargeStartsAttack&&localItemHostileShape(*charge));
        assert(knock&&knock->unsupportedReason.empty()&&knock->controlProfile==1&&knock->durationMs==30000&&knock->triggeredOnly);
        const auto* breaking=find(22989);
        const auto* ray=find(13278);
        assert(ray&&ray->unsupportedReason.empty()&&ray->channelProfile==26&&ray->channelTriggerSpell==13279&&ray->channelLinkedSelfAura==13493&&
               ray->durationMs==4000&&localItemOnUseShape(*ray));
        const auto* rayHit=find(13279);const auto* rayBurn=find(13493);
        assert(rayHit&&rayHit->unsupportedReason.empty()&&rayHit->damage==600&&rayBurn&&rayBurn->unsupportedReason.empty()&&rayBurn->itemSelfDotAmount==150);
        const auto* dream=find(11403);
        assert(dream&&dream->unsupportedReason.empty()&&dream->channelProfile==21&&dream->possessEyeEntry==7863&&dream->durationMs==120000&&localItemOnUseShape(*dream));
        const auto* eject=find(54621);
        assert(eject&&eject->unsupportedReason.empty()&&eject->itemSelfKnockbackZ==58.f&&eject->buffInertDummy&&eject->durationMs==5000&&localItemBuffShape(*eject));
        assert(breaking&&breaking->unsupportedReason.empty()&&breaking->createItemId==18583&&breaking->createItemSecondId==18584&&breaking->reagentItems[0]==18582&&localItemCreateShape(*breaking));
    }
    std::cout<<"PASS  decoder: Ethereal Essence Sphere, Moonstalker, Going Ape!, Manabonked!, Path of Illidan, Camouflage, the Recombobulators, Reckless Charge, The Breaking\n";
    // the runtime - the Moonstalker cloak dismounts and transforms its user (invisible); Going Ape! holds both auras;
    // Manabonked! turns, silences and dismounts the ally and keeps a new mount off; Recombobulate heals and fills the ally's mana and
    // ends her polymorph; the sphere passes to the ally; The Breaking splits the blades.
    {
        auto c=rewardContent();
        for(const uint32_t id:{6298u,48332u,48333u,61819u,18805u,50477u,22989u,54621u})c->spells.push_back(*find(id));
        LocalSpellDefinition mount;mount.id=458;mount.name="Mount";mount.mountDisplayId=2404;mount.mountSpeedPercent=60;mount.mechanic=21;c->spells.push_back(mount); // Brown Horse: MECHANIC_MOUNT
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto [id,name]:{std::pair<uint32_t,const char*>{5387,"Enchanted Moonstalker Cloak"},{37254,"Super Simian Sphere"},{44817,"The Mischief Maker"},
                                   {4381,"Minor Recombobulator"},{38308,"Ethereal Essence Sphere"},{18582,"The Twin Blades of Azzinoth"},{18583,"Right Blade"},{18584,"Left Blade"},{40754,"Ejector Seat"}}) {
            LocalItemDefinition it;it.id=id;it.name=name;it.stack=1;it.inventoryType=id==5387?16:(id==40754||id==37254||id==4381)?12:id==18582?13:0;c->items.push_back(it);
        }
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c);
        auto u=rewardPlayer(81);u.race=1;u.classId=1;u.level=80;u.health=u.maxHealth=5000;
        u.inventory={{5387,1},{37254,1},{44817,1},{4381,1},{38308,1},{18582,1},{40754,1}};u.professions.push_back({202,450,450,0}); // Engineering 140 / 425 for the Recombobulator and the Ejector Seat
        auto v=rewardPlayer(82);v.race=1;v.classId=8;v.level=60;v.x=2;v.health=1000;v.maxHealth=4000;
        v.resourceType=LocalResourceType::Mana;v.maxMana=6000;v.mana=1000;v.knownSpells.push_back(458);v.ridingSkill=75;
        const std::vector<LocalRealmPlayer*> all{&u,&v};
        g.tick(0,all);
        std::string msg;
        const auto holds=[](const LocalRealmPlayer& p,uint32_t spell){for(const auto& a:p.statAuras)if(a.spellId==spell&&a.remainingMs)return true;return false;};
        const auto finish=[&](LocalRealmPlayer& p){for(int i=0;i<100&&p.castingSpellId;++i)g.tick(.1f,all);};
        const auto use=[&](uint32_t item,uint64_t target){
            // the worn on-use items (item_template InventoryType): put on before the use, as the client requires
            const uint8_t type=item==5387?16:(item==40754||item==37254||item==4381)?12:item==18582?13:0;
            if(type)for(size_t slot=0;slot<u.equipment.size();++slot)if(localEquipmentFits(type,0,slot)){u.equipment[slot]=item;break;}
            u.globalCooldownMs=0;const bool ok=g.execute(u,{LocalAction::UseItem,target,item},all,msg);finish(u);return ok;};
        u.mountSpellId=458;
        if(!use(5387,0)){std::cerr<<"moonstalker: "<<msg<<"\n";std::abort();}
        assert(!u.mountSpellId&&holds(u,6298)&&localTransformDisplay(u)==11450);
        u.statAuras.clear();
        if(!use(37254,0)){std::cerr<<"going ape: "<<msg<<"\n";std::abort();}
        assert(holds(u,48332)&&holds(u,48333)&&localTransformDisplay(u)==843);
        u.statAuras.clear();
        v.mountSpellId=458;
        if(!use(44817,v.guid)){std::cerr<<"manabonked: "<<msg<<"\n";std::abort();}
        assert(holds(v,61819)&&!v.mountSpellId&&localPlayerViewSpellEffects(v,*c).silence);
        assert(localTransformDisplay(v)==856||localTransformDisplay(v)==857);
        v.globalCooldownMs=0;
        assert(!g.execute(v,{LocalAction::CastSpell,0,458},all,msg)&&msg=="Immune");
        v.statAuras.clear();g.tick(.1f,all);
        const auto manaBefore=v.mana,healthBefore=v.health;
        if(!use(4381,v.guid)){std::cerr<<"recombobulate: "<<msg<<"\n";std::abort();}
        assert(v.mana==manaBefore+200&&v.health==healthBefore+200); // CalcValue's midpoint of 150-250, both
        if(!use(38308,v.guid)){std::cerr<<"sphere: "<<msg<<"\n";std::abort();}
        const auto heldItems=[](const LocalRealmPlayer& p,uint32_t id){uint32_t n=0;for(const auto& st:p.inventory)if(st.itemId==id)n+=st.count;return n;};
        assert(!heldItems(u,38308)&&heldItems(v,38308)==1);
        if(!use(18582,0)){std::cerr<<"the breaking: "<<msg<<"\n";std::abort();}
        assert(!heldItems(u,18582)&&heldItems(u,18583)==1&&heldItems(u,18584)==1);
        const auto knocks=u.knockbackSequence;
        if(!use(40754,0)){std::cerr<<"ejector seat: "<<msg<<"\n";std::abort();}
        assert(u.knockbackSequence!=knocks&&u.knockbackSpeedXY==0.f&&u.knockbackSpeedZ==58.f&&holds(u,54621));
    }
    std::cout<<"PASS  runtime: Moonstalker, Going Ape!, Manabonked!, Recombobulate, the sphere, The Breaking and the Ejector Seat\n";
    // Reckless Charge (the Horned Viking Helmet) charges the creature and knocks it out (13327); the Gnomish Death Ray's
    // channel then burns its user (13493) and strikes the creature for 600 at its end (13279).
    {
        auto c=rewardContent();
        for(const uint32_t id:{22641u,13327u,13278u,13279u,13493u})c->spells.push_back(*find(id));
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto [id,type]:{std::pair<uint32_t,uint8_t>{9394,1},{10645,12}}){LocalItemDefinition it;it.id=id;it.name="Item";it.stack=1;it.inventoryType=type;c->items.push_back(it);}
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        c->npcs[0].level=60;c->npcs[0].health=100000;c->npcs[0].damage=1;
        LocalGameplay g;g.seedGameObjectRandom(5);
        auto u=rewardPlayer(83);u.race=1;u.classId=1;u.level=60;u.health=u.maxHealth=10000;u.inventory={{9394,1},{10645,1}};
        for(const auto [item,type]:{std::pair<uint32_t,uint8_t>{9394,1},{10645,12}})
            for(size_t slot=0;slot<u.equipment.size();++slot)if(!u.equipment[slot]&&localEquipmentFits(type,0,slot)){u.equipment[slot]=item;break;}
        LocalRealmNpc m=rewardNpc();m.level=60;m.health=m.maxHealth=100000;m.x=m.homeX=15;m.hostile=true;m.targetGuid=u.guid;m.threat[0]={u.guid,1};m.spawnId=21; // engaged: no evade homem.guid=0xf130000000000000ULL|m.spawnId;
        c->spawns.push_back({m.spawnId,m.entry,m.mapId,m.x,m.y,m.z,m.orientation});
        g.useContent(c);g.tick(0,{&u});g.setRemoteNpcs({m});
        const auto creature=[&]()->const LocalRealmNpc*{for(const auto& n:g.npcs())if(n.guid==m.guid)return &n;return nullptr;};
        std::string msg;
        const auto charges=u.chargeSequence;
        if(!g.execute(u,{LocalAction::UseItem,m.guid,9394},{&u},msg)){std::cerr<<"reckless charge: "<<msg<<"\n";std::abort();}
        for(int i=0;i<4;++i)g.tick(.05f,{&u});
        assert(u.chargeSequence!=charges&&creature()&&std::any_of(creature()->controls.begin(),creature()->controls.end(),[](const auto& a){return a.spellId==13327&&a.remainingMs;}));
        u.globalCooldownMs=0;
        if(!g.execute(u,{LocalAction::UseItem,m.guid,10645},{&u},msg)){std::cerr<<"death ray: "<<msg<<"\n";std::abort();}
        assert(u.castChanneling&&u.castingSpellId==13278);
        for(int i=0;i<60&&u.castingSpellId;++i)g.tick(.1f,{&u});
        for(int i=0;i<5;++i)g.tick(.1f,{&u});
        assert(creature()&&creature()->health<=100000-600&&u.health<10000);
    }
    std::cout<<"PASS Reckless Charge knocks the creature out, the Gnomish Death Ray burns its user and strikes at the channel's end\n";
    // the set and equip procs whose children needed more shapes - Exploit Weakness 70728 / Devious Minds 70840 (+15 / +10 %
    // damage done for 10 s at the holder and, by SpellInfoCorrections' TARGET_UNIT_PET, her pet), Corrupted Fear 21330 (fear and -25 %
    // speed for 2 s at the attacker), Spider's Kiss 17333 (root and -100 armor for 10 s), Elemental Vulnerability 28772 (+200 magic
    // damage taken, one charge spent by a magic hit).
    {
        for(const auto [parent,child]:{std::pair<uint32_t,uint32_t>{70727,70728},{70841,70840},{27780,21330},{17332,17333},{28771,28772}}) {
            const auto* p0=find(parent);assert(p0&&p0->unsupportedReason.empty()&&p0->itemProcSpell==child);
        }
        for(const auto [id,pct]:{std::pair<uint32_t,int>{70728,15},{70840,10}}) {
            const auto* d=find(id);
            assert(d&&d->unsupportedReason.empty()&&d->buffDamageDonePct==pct&&d->buffDamageDoneMask==127&&d->itemBuffWithPet&&d->buffSelfOnly&&d->durationMs==10000&&!d->areaKind);
        }
        const auto* fear=find(21330);assert(fear&&fear->unsupportedReason.empty()&&fear->controlProfile==5&&fear->snarePercent==25&&fear->durationMs==2000&&localItemProcVictimShape(*fear));
        const auto* kiss=find(17333);assert(kiss&&kiss->unsupportedReason.empty()&&kiss->controlProfile==4&&kiss->debuffResistance==-100&&kiss->debuffResistanceMask==1&&kiss->durationMs==10000);
        const auto* vuln=find(28772);
        assert(vuln&&vuln->unsupportedReason.empty()&&vuln->debuffDamageTakenFlat==200&&vuln->debuffDamageTakenFlatMask==126&&vuln->debuffTakenCharges==1&&vuln->debuffTakenProcFlags==0x20000u);
    }
    std::cout<<"PASS T10 hunter / warlock damage procs with the pet, Corrupted Fear, Spider's Kiss and Elemental Vulnerability decoded\n";
    // spell_item_gnomish_shrink_ray (13006): at the enemy Shrink Ray 13003 (-250 attack power, -50 % scale for 20 s: the
    // creature's shown scale 0.5) or, 15 %, Grow 13004 at the user's party (+250 attack power, +30 % scale for 30 s).
    {
        const auto* ray=find(13006);const auto* shrink=find(13003);const auto* grow=find(13004);
        assert(ray&&ray->unsupportedReason.empty()&&ray->itemShrinkRay&&localItemOnUseShape(*ray));
        assert(shrink&&shrink->unsupportedReason.empty()&&shrink->debuffScalePct==-50&&shrink->debuffAttackPower==-250&&shrink->durationMs==20000);
        assert(grow&&grow->unsupportedReason.empty()&&grow->areaKind==6&&grow->buffScalePct==30&&grow->buffAttackPower==250&&grow->durationMs==30000);
        bool shrunk=false,grown=false;
        for(uint32_t seed=1;seed<=12&&!(shrunk&&grown);++seed) {
            auto c=rewardContent();
            for(const uint32_t id:{13003u,13004u,13006u})c->spells.push_back(*find(id));
            std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            {LocalItemDefinition it;it.id=10716;it.name="Gnomish Shrink Ray";it.inventoryType=12;it.stack=1;c->items.push_back(it);}
            std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            c->npcs[0].level=1;c->npcs[0].health=100000;c->npcs[0].damage=1;
            LocalGameplay g;g.seedGameObjectRandom(seed*7919u);
            auto u=rewardPlayer(84);u.race=1;u.classId=1;u.level=60;u.health=u.maxHealth=10000;u.inventory={{10716,1}};u.professions.push_back({202,300,300,0}); // item_template: Engineering (202) 205
            for(size_t slot=0;slot<u.equipment.size();++slot)if(localEquipmentFits(12,0,slot)){u.equipment[slot]=10716;break;}
            LocalRealmNpc m=rewardNpc();m.level=1;m.health=m.maxHealth=100000;m.x=m.homeX=15;m.hostile=true;m.spawnId=22;m.guid=0xf130000000000000ULL|m.spawnId;
            c->spawns.push_back({m.spawnId,m.entry,m.mapId,m.x,m.y,m.z,m.orientation});
            g.useContent(c);g.tick(0,{&u});g.setRemoteNpcs({m});
            std::string msg;
            if(!g.execute(u,{LocalAction::UseItem,m.guid,10716},{&u},msg)){std::cerr<<"shrink ray: "<<msg<<"\n";std::abort();}
            g.tick(.1f,{&u});
            const LocalRealmNpc* n=nullptr;for(const auto& x:g.npcs())if(x.guid==m.guid)n=&x;
            assert(n);
            const auto held=std::find_if(n->npcBuffs.begin(),n->npcBuffs.end(),[](const auto& b){return b.spellId==13003&&b.remainingMs;});
            const bool selfGrow=std::any_of(u.statAuras.begin(),u.statAuras.end(),[](const auto& a){return a.spellId==13004&&a.remainingMs;});
            assert((held!=n->npcBuffs.end())!=selfGrow);
            if(held!=n->npcBuffs.end()){assert(held->attackPower==-250&&held->scalePct==-50&&std::abs(localNpcShownScale(*n)-0.5f)<1e-4f);shrunk=true;}
            else grown=true;
        }
        assert(shrunk);
    }
    std::cout<<"PASS the Gnomish Shrink Ray shrinks the creature (-250 attack power, half its scale) or grows the user\n";
    // P13 spell_item_gnomish_universal_remote (8344, the Gnomish Universal Remote 7506): at the creature one of Control Machine 8345 (the
    // user possesses it for 60 s - its seat, the level at most 50; a level 60 one is refused and nothing happens), Mobility Malfunction
    // 8346 (MOD_ROOT 20 s) or Target Lock 8347 (5000 threat).
    {
        const auto* remote=find(8344);const auto* control=find(8345);const auto* root=find(8346);const auto* lock=find(8347);
        assert(remote&&remote->unsupportedReason.empty()&&remote->itemUniversalRemote&&localItemOnUseShape(*remote));
        assert(control&&control->unsupportedReason.empty()&&control->itemPossessMaxLevel==50&&control->durationMs==60000&&control->mechanic==1);
        assert(root&&root->unsupportedReason.empty()&&root->controlProfile==4&&root->durationMs==20000);
        assert(lock&&lock->unsupportedReason.empty()&&lock->threatEffect&&lock->threatAmount==5000);
        bool possessed=false,rooted=false,threatened=false,refused=false;
        for(uint32_t seed=1;seed<=40&&!(possessed&&rooted&&threatened&&refused);++seed) {
            const bool high=seed%4==0; // a level 60 machine: Control Machine's HIGHLEVEL
            auto c=rewardContent();
            for(const uint32_t id:{8344u,8345u,8346u,8347u})c->spells.push_back(*find(id));
            std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            {LocalItemDefinition it;it.id=7506;it.name="Gnomish Universal Remote";it.inventoryType=12;it.stack=1;c->items.push_back(it);}
            std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            c->npcs[0].level=high?60:40;c->npcs[0].health=100000;c->npcs[0].damage=1;
            LocalGameplay g;g.seedGameObjectRandom(seed*104729u);
            auto u=rewardPlayer(85);u.race=1;u.classId=1;u.level=60;u.health=u.maxHealth=10000;u.inventory={{7506,1}};u.professions.push_back({202,300,300,0}); // item_template: Engineering (202) 125
            for(size_t slot=0;slot<u.equipment.size();++slot)if(localEquipmentFits(12,0,slot)){u.equipment[slot]=7506;break;}
            LocalRealmNpc m=rewardNpc();m.level=high?60:40;m.health=m.maxHealth=100000;m.x=m.homeX=10;m.hostile=true;m.spawnId=23;m.guid=0xf130000000000000ULL|m.spawnId;
            c->spawns.push_back({m.spawnId,m.entry,m.mapId,m.x,m.y,m.z,m.orientation});
            g.useContent(c);g.tick(0,{&u});g.setRemoteNpcs({m});
            std::string msg;
            if(!g.execute(u,{LocalAction::UseItem,m.guid,7506},{&u},msg)){std::cerr<<"universal remote: "<<msg<<"\n";std::abort();}
            for(int i=0;i<4;++i)g.tick(.25f,{&u});
            const LocalRealmNpc* n=nullptr;for(const auto& x:g.npcs())if(x.guid==m.guid)n=&x;
            assert(n);
            const bool seated=n->npcPossessedBy==u.guid; // Unit::SetCharmedBy (the seat itself is the host's pendingVehicleBoards)
            const auto events=g.combatEvents(); // a copy (the history is returned by value)
            const bool held=std::any_of(n->npcBuffs.begin(),n->npcBuffs.end(),[](const auto& b){return b.spellId==8346&&b.remainingMs;})||
                std::any_of(events.begin(),events.end(),[&](const auto& e){return e.spell==8346&&e.target==m.guid;});
            const bool hated=std::any_of(n->threat.begin(),n->threat.end(),[&](const auto& t){return t.guid==u.guid&&t.amount>=5000u*1000u;});
            assert(int(seated)+int(held)+int(hated)<=1);
            if(high&&!seated&&!held&&!hated)refused=true; // Control Machine above its level: nothing
            if(high)assert(!seated);
            possessed|=seated;rooted|=held;threatened|=hated;
        }
        assert(possessed&&rooted&&threatened&&refused);
    }
    std::cout<<"PASS Gnomish Universal Remote: the machine possessed (level 50 at most), rooted or locked on the user\n";
    // P13 W15: Baby Spice 60122 (MOD_SCALE_2 -50 % for 30 s) and Turkey Feathers 61781 (TRANSFORM into the Wild Turkey 32820 for an
    // hour, excluding its own aura) at TARGET_UNIT_TARGET_ANY - the hostile creature's npcBuffs row (its shown scale / model), another
    // character's held aura (localObjectScale / localTransformDisplay).
    {
        const auto* spice=find(60122);const auto* turkey=find(61781);
        assert(spice&&spice->unsupportedReason.empty()&&spice->inertUnitAura==25&&spice->buffScalePct==-50&&spice->durationMs==30000&&localItemOnUseShape(*spice));
        assert(turkey&&turkey->unsupportedReason.empty()&&turkey->inertUnitAura==25&&turkey->buffTransformEntry==32820&&turkey->excludeTargetAuraSpell==61781&&
               turkey->durationMs==3600000&&localItemOnUseShape(*turkey));
        auto c=rewardContent();c->spells.push_back(*spice);c->spells.push_back(*turkey);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto& [id,name]:{std::pair<uint32_t,const char*>{44228,"Baby Spice"},{44812,"Turkey Shooter"}}){LocalItemDefinition it;it.id=id;it.name=name;it.stack=20;c->items.push_back(it);}
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        c->npcs[0].health=100000;c->npcs[0].level=10;c->npcs[0].damage=0;
        LocalGameplay g;g.useContent(c);
        auto pa=rewardPlayer(71);pa.level=10;pa.inventory={{44228,3},{44812,3}};
        auto pb=rewardPlayer(72);pb.level=10;pb.x=2;
        auto m=rewardNpc(91);m.x=3;m.health=m.maxHealth=100000;m.level=10;m.targetGuid=0;g.setRemoteNpcs({m});
        std::vector<LocalRealmPlayer*> both{&pa,&pb};
        g.tick(0,both);
        std::string msg;
        const auto npcNow=[&]()->const LocalRealmNpc&{for(const auto& n:g.npcs())if(n.guid==m.guid)return n;std::abort();};
        const uint32_t native=npcNow().displayId;
        const auto ready=[](LocalRealmPlayer& x){x.cooldowns.clear();x.categoryCooldowns.clear();x.globalCooldownMs=0;};
        if(!g.execute(pa,{LocalAction::UseItem,m.guid,44228},both,msg)){std::cerr<<"baby spice: "<<msg<<"\n";std::abort();}
        assert(std::abs(localNpcShownScale(npcNow())-0.5f)<1e-4f);
        ready(pa);
        if(!g.execute(pa,{LocalAction::UseItem,pb.guid,44228},both,msg)){std::cerr<<"baby spice at a character: "<<msg<<"\n";std::abort();}
        assert(std::abs(localObjectScale(pb,*c)-0.5f)<1e-4f&&std::abs(localObjectScale(pa,*c)-1.f)<1e-4f);
        if(!g.execute(pa,{LocalAction::UseItem,m.guid,44812},both,msg)){std::cerr<<"turkey shooter: "<<msg<<"\n";std::abort();}
        for(int i=0;i<40&&pa.castingSpellId;++i)g.tick(.25f,both); // its cast time
        assert(localNpcShownDisplay(npcNow())&&localNpcShownDisplay(npcNow())!=native);
        ready(pa);
        assert(!g.execute(pa,{LocalAction::UseItem,m.guid,44812},both,msg)&&msg=="Target is already affected"); // ExcludeTargetAuraSpell
        ready(pa);
        if(!g.execute(pa,{LocalAction::UseItem,pb.guid,44812},both,msg)){std::cerr<<"turkey shooter at a character: "<<msg<<"\n";std::abort();}
        for(int i=0;i<40&&pa.castingSpellId;++i)g.tick(.25f,both);
        assert(localTransformDisplay(pb));
        for(int i=0;i<31*4;++i)g.tick(.25f,both); // Baby Spice's 30 s are over, the feathers hold
        assert(std::abs(localNpcShownScale(npcNow())-1.f)<1e-4f||localNpcShownScale(npcNow())==0.f);
        assert(std::abs(localObjectScale(pb,*c)-1.f)<1e-4f&&localNpcShownDisplay(npcNow())!=native&&localTransformDisplay(pb));
    }
    std::cout<<"PASS W15: Baby Spice halves the creature and the other character for 30 s, Turkey Feathers turns both into turkeys once\n";
    // P13 W15: Blessing of the Black Book 23720 (The Black Book 19337): MOD_DAMAGE_DONE +200 (magic), MOD_ATTACK_POWER +325 and armor
    // +1600 at the pet for 30 s; the cast needs a living pet (SPELL_FAILED_NO_PET).
    {
        const auto* book=find(23720);
        assert(book&&book->unsupportedReason.empty()&&book->itemPetBuff&&book->itemPetSpellDamage==200&&book->itemPetSpellDamageMask==126&&
               book->itemPetAttackPower==325&&book->itemPetArmor==1600&&book->durationMs==30000&&localItemOnUseShape(*book));
        auto c=rewardContent();c->spells.push_back(*book);c->spells.push_back(*find(688)); // Summon Imp
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {LocalItemDefinition it;it.id=19337;it.name="The Black Book";it.stack=1;it.inventoryType=12;c->items.push_back(it);}
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c);
        auto u=rewardPlayer(73);u.classId=9;u.race=1;u.level=60;u.health=u.maxHealth=3000;u.mana=u.maxMana=20000;u.knownSpells.push_back(688);u.inventory={{19337,1}}; // a warlock's book
        for(size_t slot=0;slot<u.equipment.size();++slot)if(localEquipmentFits(12,0,slot)){u.equipment[slot]=19337;break;}
        const std::vector<LocalRealmPlayer*> all{&u};
        g.tick(0,all);
        std::string msg;
        if(g.execute(u,{LocalAction::UseItem,0,19337},all,msg)||msg!="You do not have a pet"){std::cerr<<"black book without a pet: "<<msg<<"\n";std::abort();}
        if(!g.execute(u,{LocalAction::CastSpell,0,688},all,msg)){std::cerr<<"summon imp: "<<msg<<"\n";std::abort();}
        for(unsigned i=0;i<400&&g.pets().empty();++i)g.tick(.05f,all);
        assert(g.pets().size()==1);
        if(!g.execute(u,{LocalAction::UseItem,0,19337},all,msg)){std::cerr<<"black book: "<<msg<<"\n";std::abort();}
    }
    std::cout<<"PASS W15: Blessing of the Black Book decoded at the pet, refused without one, used with one\n";
    // P13 W15: the chest traps at the looter - Touch of Zanzil 9991 (-15 agility), Magenta Cap Sickness 10136 (-10 every stat and
    // 150-250 nature) and Aquatic Miasma 19727 (-50 % swim speed), each the looter's own aura with its dispel type.
    {
        const auto* zanzil=find(9991);const auto* cap=find(10136);const auto* miasma=find(19727);
        assert(zanzil&&zanzil->unsupportedReason.empty()&&zanzil->chestTrapAura&&zanzil->buffStats[1]==-15&&zanzil->dispelType==4&&zanzil->durationMs==604800000u&&localItemOnUseShape(*zanzil));
        assert(cap&&cap->unsupportedReason.empty()&&cap->chestTrapAura&&cap->buffStats==(std::array<int32_t,5>{-10,-10,-10,-10,-10})&&cap->chestTrapDamage==150&&
               cap->chestTrapDamageMax==250&&cap->dispelType==3&&cap->durationMs==1200000&&localItemOnUseShape(*cap));
        assert(miasma&&miasma->unsupportedReason.empty()&&miasma->chestTrapAura&&miasma->buffSwimSpeedPct==-50&&miasma->dispelType==2&&localItemOnUseShape(*miasma));
        auto c=rewardContent();for(const auto* d:{zanzil,cap,miasma})c->spells.push_back(*d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        uint32_t id=900001;
        for(const uint32_t trap:{10136u,19727u}) {
            LocalGameObject o;o.id=id++;o.entry=o.id;o.mapId=0;o.name="Trapped chest";o.kind=LocalGameObjectKind::Chest;o.catalogObject=true;o.x=1;
            o.lootTable={LocalGameObjectLootRow{117,100,0,1,1,false}};o.chestTrapSpell=trap;c->gameObjects.push_back(o);
        }
        LocalGameplay g;g.useContent(c);
        auto u=rewardPlayer(74);u.level=60;u.health=u.maxHealth=5000;
        const std::vector<LocalRealmPlayer*> all{&u};
        g.tick(0,all);
        std::string msg;
        if(!g.execute(u,{LocalAction::UseGameObject,localGameObjectGuid(900001),900001},all,msg)){std::cerr<<"cap chest: "<<msg<<"\n";std::abort();}
        assert(std::any_of(u.statAuras.begin(),u.statAuras.end(),[](const auto& a){return a.spellId==10136&&a.remainingMs;}));
        // One snapshot: combatEvents() returns a fresh copy per call, so begin() of one copy and end() of another walked from one
        // heap block toward an unrelated one (undefined; it passed or failed with the allocator's layout).
        const auto capEvents=g.combatEvents();
        assert(std::any_of(capEvents.begin(),capEvents.end(),[](const auto& e){
            return e.spell==10136&&e.kind==LocalCombatEventKind::SpellDamage&&e.source==74u&&e.target==74u&&e.attempted>=150&&e.attempted<=250;}));
        if(!g.execute(u,{LocalAction::UseGameObject,localGameObjectGuid(900002),900002},all,msg)){std::cerr<<"miasma chest: "<<msg<<"\n";std::abort();}
        assert(std::any_of(u.statAuras.begin(),u.statAuras.end(),[](const auto& a){return a.spellId==19727&&a.remainingMs;}));
        const auto speeds=localPlayerMoveSpeeds(u,*c,true);
        assert(speeds.swimBonus==-50&&std::abs(speeds.speeds[kLocalMoveSwim]-kLocalBaseMoveSpeeds[kLocalMoveSwim]*0.5f)<1e-4f);
    }
    std::cout<<"PASS W15: the chest traps - Magenta Cap Sickness and its nature damage, Aquatic Miasma halves the swim speed\n";
    // P16 the Sealed Tomes' area trap (Karazhan): 30765 (MOD_STAT -50 intellect, 2 min) at every character within 10 yd of the tome,
    // the looter too - not at one 20 yd away.
    {
        const auto* tome=find(30765);
        assert(tome&&tome->unsupportedReason.empty()&&tome->chestTrapAura&&tome->buffStats[3]==-50&&tome->durationMs==120000u&&localItemOnUseShape(*tome));
        assert(localChestTrapCast(30765)&&localChestTrapCast(30765)->radius==10.f&&find(30763)&&find(30763)->buffStats[1]==-50&&find(30766)&&find(30766)->buffStats[4]==-50);
        auto c=rewardContent();c->spells.push_back(*tome);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameObject o;o.id=900021;o.entry=o.id;o.mapId=0;o.name="Sealed Tome";o.kind=LocalGameObjectKind::Chest;o.catalogObject=true;o.x=1;
        o.lootTable={LocalGameObjectLootRow{117,100,0,1,1,false}};o.chestTrapSpell=30765;c->gameObjects.push_back(o);
        LocalGameplay g;g.useContent(c);
        auto u=rewardPlayer(76);u.level=60;u.health=u.maxHealth=5000;
        auto near=rewardPlayer(77);near.level=60;near.health=near.maxHealth=5000;near.x=u.x+8;near.y=u.y;near.z=u.z;
        auto far=rewardPlayer(78);far.level=60;far.health=far.maxHealth=5000;far.x=u.x+20;far.y=u.y;far.z=u.z;
        const std::vector<LocalRealmPlayer*> all{&u,&near,&far};
        g.tick(0,all);
        std::string msg;
        if(!g.execute(u,{LocalAction::UseGameObject,localGameObjectGuid(900021),900021},all,msg)){std::cerr<<"tome: "<<msg<<"\n";std::abort();}
        const auto holds=[](const LocalRealmPlayer& x){return std::any_of(x.statAuras.begin(),x.statAuras.end(),[](const auto& a){return a.spellId==30765&&a.remainingMs;});};
        assert(holds(u)&&holds(near)&&!holds(far));
    }
    std::cout<<"PASS P16: a Sealed Tome's 30765 at every character within 10 yd of it\n";
    // P16 a Stratholme Supply Crate's Plague Mist (16432): every character within 10 yd of the crate holds the looter's aura - 8 s of
    // 300 nature every 2 s plus the looter's SpellDamageBonusDone (snapshot), its stealth and invisibility removed and kept off.
    {
        const auto* mist=find(16432);
        assert(mist&&mist->unsupportedReason.empty()&&mist->chestTrapAura&&mist->chestTrapCasterBonus&&mist->stateImmuneStealthMask==3&&
               mist->itemSelfDotAmount==300&&mist->itemSelfDotIntervalMs==2000&&mist->durationMs==8000u&&mist->schoolMask==8&&localItemOnUseShape(*mist));
        assert(localChestTrapCast(16432)&&localChestTrapCast(16432)->radius==10.f);
        auto c=rewardContent();c->spells.push_back(*mist);
        const auto* prowl=find(5215);
        if(prowl)c->spells.push_back(*prowl);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameObject o;o.id=900022;o.entry=o.id;o.mapId=0;o.name="Supply Crate";o.kind=LocalGameObjectKind::Chest;o.catalogObject=true;o.x=1;
        o.lootTable={LocalGameObjectLootRow{117,100,0,1,1,false}};o.chestTrapSpell=16432;c->gameObjects.push_back(o);
        LocalGameplay g;g.useContent(c);
        auto u=rewardPlayer(81);u.level=60;u.health=u.maxHealth=50000;
        auto near=rewardPlayer(82);near.level=60;near.health=near.maxHealth=50000;near.x=u.x+8;near.y=u.y;near.z=u.z;
        auto far=rewardPlayer(83);far.level=60;far.health=far.maxHealth=50000;far.x=u.x+20;far.y=u.y;far.z=u.z;
        if(prowl){LocalStatAura held{};held.spellId=5215;held.remainingMs=60000;held.mapId=near.mapId;held.instanceId=near.instanceId;held.casterGuid=near.guid;near.statAuras.push_back(held);}
        const std::vector<LocalRealmPlayer*> all{&u,&near,&far};
        g.tick(0,all);
        std::string msg;
        if(!g.execute(u,{LocalAction::UseGameObject,localGameObjectGuid(900022),900022},all,msg)){std::cerr<<"crate: "<<msg<<"\n";std::abort();}
        const auto held=[](const LocalRealmPlayer& x)->const LocalStatAura*{for(const auto& a:x.statAuras)if(a.spellId==16432&&a.remainingMs)return &a;return nullptr;};
        assert(held(u)&&held(near)&&!held(far));
        assert(held(near)->casterGuid==u.guid&&held(near)->hasProcAmountSnapshot&&held(near)->procAmountSnapshot==localSpellAmountWithBonus(u,*c,*mist,300,true,false));
        if(prowl)assert(std::none_of(near.statAuras.begin(),near.statAuras.end(),[](const auto& a){return a.spellId==5215&&a.remainingMs;})); // DISPEL_AURAS_ON_IMMUNITY
        const auto before=near.health,farBefore=far.health;
        for(int t=0;t<9*4;++t)g.tick(.25f,all);
        // four ticks of 300 nature less the holder's partial resists (976 in this run), then gone
        assert(before-near.health>=4*150&&before-near.health<=4*300&&far.health==farBefore&&!held(near));
    }
    // P15 the Troll Patrol markers: On Patrol 51573 (20 min) and On Patrol Heartbeat Script 53707 (30 min), inert DUMMY auras the
    // character holds for Congratulations!' (12604) CONDITION_AURA rows.
    for(const auto [id,ms]:{std::pair<uint32_t,uint32_t>{51573u,1200000u},{53707u,1800000u}}) {
        const auto* marker=find(id);
        assert(marker&&marker->unsupportedReason.empty()&&marker->buffInertDummy&&marker->triggeredOnly&&marker->durationMs==ms);
        assert(localItemOnUseShape(*marker)||localItemBuffShape(*marker));
    }
    std::cout<<"PASS P15: the Troll Patrol markers On Patrol and its heartbeat, held for their CONDITION_AURA\n";
    std::cout<<"PASS P16: a Supply Crate's Plague Mist at every character within 10 yd, the looter's caster aura with its stealth immunity\n";
    // P13 W16: the set and equip procs - spell_sha_item_lightning_shield 23551 (its 18350 replaced by Lightning Shield 23552 at the healed
    // unit: 3 charges of 27635 at the attacker, 3.5 s apart), Bloodfang 23581 -> 23580 (283-317 at the struck unit, 50 a second at the
    // rogue for 6 s), the T8 feral 2P 64752 -> Clearcasting 16870, Electrified 43730 (8 s Lightning Zap ticks and its 43733 proc, 8 s
    // apart), Blade Ward 64441 -> Blade Warding 64440 (+200 parry rating a stack, five, 64442 on the parry), the Heavy Netherweave Net
    // 31368 (two charges, the netted unit's dealt damage too) and Davil's Libram's Haunted 18347 (17694 from spell_dbc every 199 s).
    {
        const auto* ls=find(23551);const auto* shield=find(23552);
        assert(ls&&ls->unsupportedReason.empty()&&ls->itemScriptedProc&&ls->itemProcSpell==23552);
        assert(shield&&shield->unsupportedReason.empty()&&shield->proc.effect==LocalProcEffect::DamageAttacker&&shield->proc.spellId==27635&&
               shield->proc.charges==3&&shield->proc.cooldownMs==3500&&shield->proc.amount==50&&!shield->proc.allowTriggered&&!shield->buffSelfOnly);
        const auto* fang=find(23581);const auto* bite=find(23580);
        assert(fang&&fang->unsupportedReason.empty()&&fang->itemProcSpell==23580);
        assert(bite&&bite->unsupportedReason.empty()&&bite->damage==283&&bite->itemCasterPeriodicHeal==50&&bite->itemCasterPeriodicHealMs==1000&&bite->durationMs==6000);
        const auto* t8=find(64752);const auto* cc=find(16870);
        assert(t8&&t8->unsupportedReason.empty()&&t8->itemProcSpell==16870); // 16870 is the talent import's (importClientTalents, not run here)
        assert(!cc||(cc->unsupportedReason.empty()&&cc->clearcastingProfile==4));
        const auto* zap=find(43730);
        assert(zap&&zap->unsupportedReason.empty()&&zap->itemProcSpell==43733&&zap->itemProcFlags==0x100014u&&zap->itemProcCooldownMs==8000&&
               zap->itemPeriodicTriggerSpell==43731&&zap->itemPeriodicTriggerMs==8000&&localItemOnUseShape(*zap));
        assert(find(43731)&&find(43731)->unsupportedReason.empty()&&find(43733)&&find(43733)->unsupportedReason.empty());
        const auto* ward=find(64441);const auto* warding=find(64440);const auto* strike=find(64442);
        assert(ward&&ward->unsupportedReason.empty()&&warding&&warding->unsupportedReason.empty()&&warding->itemBladeWardingSpell==64442&&
               warding->maxAuraStacks==5&&warding->buffRating==200&&warding->buffRatingMask==8u&&warding->durationMs==10000);
        assert(strike&&strike->unsupportedReason.empty()&&strike->damage==600&&strike->triggeredOnly);
        assert(localEnchantCasterTooLow(64441,74)&&!localEnchantCasterTooLow(64441,75));
        const auto* net=find(31368);
        assert(net&&net->unsupportedReason.empty()&&net->controlBreakOnDealt&&net->controlBreakable&&net->controlBreakCharges==2);
        const auto* haunted=find(18347);const auto* polter=find(17694);
        assert(haunted&&haunted->unsupportedReason.empty()&&haunted->chestTrapAura&&haunted->itemPeriodicTriggerSpell==17694&&
               haunted->itemPeriodicTriggerMs==199000&&localItemOnUseShape(*haunted));
        assert(polter&&polter->unsupportedReason.empty()&&polter->itemRandomSummonEntry==11296&&polter->itemSummonFront&&polter->itemRandomSummonMs==120000);
        // Haunted at the looter of a trapped chest: the first tick at 199 s puts the Darrowshire Poltergeist in front of her for 2 min.
        auto c=rewardContent();for(const auto* d:{haunted,polter})c->spells.push_back(*d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {auto def=c->npcs[0];def.id=11296;def.name="Darrowshire Poltergeist";def.hostile=false;def.loot.clear();c->npcs.push_back(def);}
        std::sort(c->npcs.begin(),c->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameObject o;o.id=900011;o.entry=o.id;o.mapId=0;o.name="Trapped chest";o.kind=LocalGameObjectKind::Chest;o.catalogObject=true;o.x=1;
        o.lootTable={LocalGameObjectLootRow{117,100,0,1,1,false}};o.chestTrapSpell=18347;c->gameObjects.push_back(o);
        LocalGameplay g;g.useContent(c);
        auto u=rewardPlayer(75);u.level=60;u.health=u.maxHealth=5000;
        const std::vector<LocalRealmPlayer*> all{&u};
        g.tick(0,all);
        std::string msg;
        if(!g.execute(u,{LocalAction::UseGameObject,localGameObjectGuid(900011),900011},all,msg)){std::cerr<<"haunted chest: "<<msg<<"\n";std::abort();}
        assert(std::any_of(u.statAuras.begin(),u.statAuras.end(),[](const auto& a){return a.spellId==18347&&a.remainingMs;}));
        const auto count=[&]{unsigned k=0;for(const auto& n:g.npcs())if(n.entry==11296&&n.npcSummoner==u.guid&&!n.dead&&!n.npcUnsummoned&&!n.npcDespawned)++k;return k;};
        for(int i=0;i<197*4;++i)g.tick(.25f,all); // LocalGameplay::tick steps at most 250 ms
        assert(count()==0);
        for(int i=0;i<4*4;++i)g.tick(.25f,all);
        assert(count()==1);
        for(int i=0;i<122*4;++i)g.tick(.25f,all);
        assert(count()==0); // its 2 min are over
    }
    std::cout<<"PASS W16: the set and equip procs decoded; Haunted's poltergeist at the looter at 199 s, gone after 2 min\n";
    // spell_item_mind_control_cap (13180): 95 % the user charms the creature with 13181 (MOD_CHARM 30 s: her charmed minion),
    // else the creature casts its own 13181 at her (a creature's MOD_CHARM on a character: control 6). A pet refuses the user's charm.
    {
        const auto* cap=find(13180);const auto* charm=find(13181);
        assert(cap&&cap->unsupportedReason.empty()&&cap->itemMindControlCap&&localItemOnUseShape(*cap));
        assert(charm&&charm->unsupportedReason.empty()&&charm->enslaveMaxLevel==100&&charm->enslaveNoPet&&charm->durationMs==30000);
        const auto variant=std::find_if(imported.spells.begin(),imported.spells.end(),[](const auto& d){return d.id==(kLocalNpcClassVariantBit|13181u)&&d.npcOnly;});
        assert(variant!=imported.spells.end()&&variant->unsupportedReason.empty());
        bool charmed=false,backfired=false;
        for(uint32_t seed=1;seed<=120&&!(charmed&&backfired);++seed) {
            auto c=rewardContent();
            c->spells.push_back(*cap);c->spells.push_back(*charm);c->spells.push_back(*variant);
            std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            {LocalItemDefinition it;it.id=10726;it.name="Gnomish Mind Control Cap";it.inventoryType=1;it.stack=1;c->items.push_back(it);}
            std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            c->npcs[0].level=1;c->npcs[0].health=100000;c->npcs[0].damage=1;
            LocalGameplay g;g.seedGameObjectRandom(seed*104729u);
            auto u=rewardPlayer(85);u.race=1;u.classId=1;u.level=60;u.health=u.maxHealth=10000;u.inventory={{10726,1}};u.professions.push_back({202,300,300,0}); // item_template: Engineering (202) 215
            for(size_t slot=0;slot<u.equipment.size();++slot)if(localEquipmentFits(1,0,slot)){u.equipment[slot]=10726;break;}
            LocalRealmNpc m=rewardNpc();m.level=1;m.health=m.maxHealth=100000;m.x=m.homeX=15;m.hostile=true;m.spawnId=23;m.guid=0xf130000000000000ULL|m.spawnId;
            c->spawns.push_back({m.spawnId,m.entry,m.mapId,m.x,m.y,m.z,m.orientation});
            g.useContent(c);g.tick(0,{&u});g.setRemoteNpcs({m});
            std::string msg;
            if(!g.execute(u,{LocalAction::UseItem,m.guid,10726},{&u},msg)){std::cerr<<"mind control cap: "<<msg<<"\n";std::abort();}
            g.tick(.1f,{&u});
            const bool minion=std::any_of(g.pets().begin(),g.pets().end(),[&](const auto& v){return v.ownerGuid==u.guid&&v.summonSpellId==13181&&!v.dead;});
            const bool controlled=std::any_of(u.harmfulAuras.begin(),u.harmfulAuras.end(),[](const auto& a){return a.controlKind==6;});
            // P4 spell_item_mind_amplify_dish: 65 % the charm, 5 % the backfire, 30 % a failure (Mental Battle / Dullard, not in this
            // fixture's content: nothing lands).
            assert(!(minion&&controlled));
            if(minion)charmed=true;if(controlled)backfired=true;
        }
        assert(charmed);
    }
    std::cout<<"PASS the Gnomish Mind Control Cap charms the creature (or, rarely, the creature charms its user; P4 or fails)\n";
    // P4 Spell::DoAllEffectOnTarget's CastItemCombatSpell(RANGED_ATTACK): Auto Shot and the ranged weapon spells roll the ranged
    // slot's chance-on-hit spells (Netherstrand Longbow 30318: Armor Disruption 36482, 5 PPM - physical damage taken +5 %), and a
    // class spell an item casts (Glaive of the Defender 23051: Shield Wall 871, ProcChance 101 -> Unit::GetWeaponProcChance) is
    // cast from its own definition, held back by and starting its 5 min recovery and category 132's 12 s.
    {
        const auto* disruption=find(36482);
        assert(disruption&&disruption->unsupportedReason.empty()&&disruption->triggeredOnly&&disruption->debuffDamageTakenPct==5&&
               disruption->debuffDamageTakenMask==1&&disruption->durationMs);
        const auto* wall=find(871);
        assert(wall&&wall->unsupportedReason.empty()&&wall->itemChanceOnHitClassSpell&&!wall->triggeredOnly&&wall->durationMs==12000&&
               wall->buffDamageTakenPct==-60&&wall->cooldownMs==300000&&wall->cooldownCategory==132&&wall->categoryCooldownMs==12000);
        // the pet-scaling markers Void Star Talisman 37386 and Leggings of Beast Mastery 38297 (spell_warl / spell_hun_generic_scaling
        // read them on the owner): held as equip auras that never proc.
        for(const uint32_t id:{37386u,38297u}){const auto* marker=find(id);assert(marker&&marker->unsupportedReason.empty()&&marker->itemPetScalingMarker);}
        const auto* arcaneShot=find(3044);assert(arcaneShot&&arcaneShot->unsupportedReason.empty()&&arcaneShot->sourceDamageClass==3);
        LocalSpellDefinition shot;shot.id=75;shot.name="Auto Shot";shot.clientSpell=true; // as local_go_for_the_throat_test's
        shot.rangedAutoProfile=1;shot.sourceDamageClass=3;shot.schoolMask=1;shot.range=35;shot.minRange=5;
        shot.requiredItemClass=2;shot.requiredItemSubclasses=262156;
        constexpr uint32_t kArrow=2512;
        const auto setup=[&](uint32_t bow,std::vector<LocalSpellDefinition> spells,LocalGameplay& g,LocalRealmPlayer& h,LocalRealmNpc& m,
                             std::shared_ptr<LocalWorldContent>& c){
            c=rewardContent();c->items.clear();
            for(const uint32_t id:{bow,kArrow}){const auto* w=localMeleeItem(id);LocalItemDefinition it;it.id=id;it.name="Source item";
                it.stack=id==kArrow?1000:1;it.inventoryType=id==bow&&w?w->inventoryType:24;c->items.push_back(it);}
            std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            for(auto& d:spells)c->spells.push_back(d);
            std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            c->npcs[0].health=100000000;c->npcs[0].armor=0;c->npcs[0].damage=0;c->npcs[0].level=70;
            h=rewardPlayer(60);h.classId=3;h.race=1;h.level=70;h.inventory={{bow,1},{kArrow,1000}};h.equipment[17]=bow;
            h.knownSpells.clear();for(const auto& d:spells)h.knownSpells.push_back(d.id);
            h.mana=h.maxMana=100000;h.resourceType=LocalResourceType::Mana;h.orientation=0;h.health=h.maxHealth=100000;
            m=rewardNpc(10);m.level=70;m.x=m.homeX=20;m.y=m.homeY=0;m.health=m.maxHealth=100000000;m.attackTimer=1000;m.targetGuid=0;
            m.spawnId=10;m.guid=0xf130000000000000ULL|m.spawnId;c->spawns.push_back({m.spawnId,m.entry,m.mapId,m.x,m.y,m.z,m.orientation});
            g.useContent(c);g.seedGameObjectRandom(4242);g.tick(0,{&h});g.setRemoteNpcs({m});
        };
        std::string autoMsg;
        // reload, and restart the Auto Shot as local_go_for_the_throat_test's fireOneShot does when it stopped
        const auto reload=[&](LocalRealmPlayer& h,LocalGameplay* g=nullptr,uint64_t target=0){for(auto& s:h.inventory)if(s.itemId==kArrow)s.count=1000;
            if(!g)return;
            // the struck creature runs at the hunter: hold it at 20 yd, outside Auto Shot's 5 yd minimum (its auras kept)
            auto all=g->npcs();for(auto& n:all)if(n.guid==target){n.x=20;n.y=0;n.z=0;}g->setRemoteNpcs(all);
            if(!h.rangedAutoSpellId&&!g->execute(h,{LocalAction::CastSpell,target,75},{&h},autoMsg)){std::cerr<<"auto shot: "<<autoMsg<<"\n";std::abort();}};
        {
            std::shared_ptr<LocalWorldContent> c;LocalGameplay g;LocalRealmPlayer h;LocalRealmNpc m;
            setup(30318,{shot,*disruption},g,h,m,c);
            std::string msg;if(!g.execute(h,{LocalAction::CastSpell,m.guid,75},{&h},msg)){std::cerr<<"auto shot: "<<msg<<"\n";std::abort();}
            const auto disrupted=[&]{for(const auto& n:g.npcs())if(n.guid==m.guid)for(const auto& b:n.npcBuffs)if(b.spellId==36482&&b.casterGuid==h.guid)return true;return false;};
            unsigned ticks=0;
            for(;ticks<1500&&!disrupted();++ticks){reload(h,&g,m.guid);g.tick(.2f,{&h});}
            assert(disrupted());
            std::cout<<"PASS Netherstrand Longbow: Auto Shot rolled Armor Disruption onto the creature after "<<ticks<<" ticks\n";
        }
        const auto walled=[](const LocalRealmPlayer& h){for(const auto& a:h.statAuras)if(a.spellId==871&&a.remainingMs)return true;return false;};
        {
            // Auto Shot: _UpdateAutoRepeatSpell resets the swing timers at the launch, so GetWeaponProcChance is 0 at its hit.
            std::shared_ptr<LocalWorldContent> c;LocalGameplay g;LocalRealmPlayer h;LocalRealmNpc m;
            setup(23051,{shot,*wall},g,h,m,c);
            std::string msg;if(!g.execute(h,{LocalAction::CastSpell,m.guid,75},{&h},msg)){std::cerr<<"auto shot: "<<msg<<"\n";std::abort();}
            unsigned shots=0;const auto overwritten=g.overwrittenCombatEvents();
            for(unsigned k=0;k<600;++k){reload(h,&g,m.guid);g.tick(.2f,{&h});assert(!walled(h));}
            for(const auto& e:g.combatEvents())if(e.kind==LocalCombatEventKind::PlayerRanged&&e.source==h.guid)++shots;
            assert(shots>=10||g.overwrittenCombatEvents()>overwritten);
            std::cout<<"PASS Glaive of the Defender: no Shield Wall off 120 s of Auto Shots (the reset swing timers)\n";
        }
        {
            // Arcane Shot (no timer reset): the unarmed main hand's ready swing gives 2.0 s x 1.8 = 3.6 % a hit.
            std::shared_ptr<LocalWorldContent> c;LocalGameplay g;LocalRealmPlayer h;LocalRealmNpc m;
            setup(23051,{*arcaneShot,*wall},g,h,m,c);
            std::string msg;
            const auto fire=[&]{
                std::erase_if(h.cooldowns,[](const auto& cd){return cd.spellId==3044;});
                std::erase_if(h.categoryCooldowns,[](const auto& cd){return cd.category!=132;});
                h.globalCooldownMs=0;h.mana=h.maxMana;h.attackTimer=0;reload(h);
                {auto all=g.npcs();for(auto& n:all)if(n.guid==m.guid){n.x=20;n.y=0;n.z=0;}g.setRemoteNpcs(all);}
                if(!g.execute(h,{LocalAction::CastSpell,m.guid,3044},{&h},msg)){std::cerr<<"arcane shot: "<<msg<<"\n";std::abort();}
                g.tick(.01f,{&h});};
            unsigned casts=0;
            for(;casts<600&&!walled(h);++casts)fire();
            assert(walled(h));
            const auto own=std::find_if(h.cooldowns.begin(),h.cooldowns.end(),[](const auto& cd){return cd.spellId==871;});
            assert(own!=h.cooldowns.end()&&own->remainingMs>290000&&own->remainingMs<=300000);
            const auto category=std::find_if(h.categoryCooldowns.begin(),h.categoryCooldowns.end(),[](const auto& cd){return cd.category==132;});
            assert(category!=h.categoryCooldowns.end()&&category->remainingMs<=12000&&category->remainingMs>2000&&category->family==4);
            // the recovery holds the next proc back (Spell::CheckCast: SPELL_FAILED_NOT_READY)
            std::erase_if(h.statAuras,[](const auto& a){return a.spellId==871;});
            for(unsigned k=0;k<400;++k){fire();assert(!walled(h));}
            std::cout<<"PASS Glaive of the Defender: Arcane Shot hits gave Shield Wall after "<<casts<<" casts, its 5 min recovery and category 132's 12 s started and held the next 400 hits back\n";
        }
    }
    // P4 Spell::DoAllEffectOnTarget's Player::CastItemCombatSpell of a spell hit: a RANGED class spell at BASE_ATTACK (Hammer of
    // Wrath 24275) rolls the main hand's chance-on-hit spells; a hit that dealt nothing (Sunder Armor 7386) takes the no-damage
    // branch with PROC_FLAG_TAKEN_DAMAGE forced; SPELL_ATTR0_CANCELS_AUTO_ATTACK_COMBAT / SPELL_ATTR4_SUPPRESS_WEAPON_PROCS (Gouge
    // 1776) casts none; a ProcChance above 100 is Unit::GetWeaponProcChance - the main hand only while its swing is ready
    // (Unit::isAttackReady), never the hand that hit. Vibroblade 9485: Puncture Armor 11791 at 3 PPM over 1.6 s (8 %);
    // item 9465: Puncture Armor at ProcChance 101, 1.8 s (3.24 % while the main hand's swing is ready, else 0).
    // (Puncture Armor is cast at melee range: Spell::prepare's CheckCast(true) checks a triggered spell's range too.)
    {
        const auto* sunder=find(7386);const auto* gouge=find(1776);const auto* wrath=find(24275);
        assert(sunder&&sunder->unsupportedReason.empty()&&sunder->sourceDamageClass==2&&!sunder->damage&&
               !sunder->sourceCancelsAutoAttack&&!sunder->sourceSuppressWeaponProcs&&!sunder->sourceSuppressCasterProcs);
        assert(gouge&&gouge->unsupportedReason.empty()&&gouge->sourceDamageClass==2&&gouge->sourceCancelsAutoAttack&&gouge->sourceSuppressWeaponProcs);
        assert(wrath&&wrath->unsupportedReason.empty()&&wrath->sourceDamageClass==3&&!localSpellRangedAttackType(*wrath));
        if(const auto* mutilate=find(1329))assert(mutilate->sourceSuppressCasterProcs);
        if(const auto* command=find(20424))assert(command->sourceSuppressWeaponProcs);
        assert(localMeleeItem(9465)&&localMeleeItem(9485));
        // `casts` casts of `spell` at a creature `distance` yd ahead: the Puncture Armor procs (the debuff taken off before each),
        // `hits` the casts whose own hit landed, `childEvents` the SpellDamage events of `childSpell` (an enchantment's child).
        uint32_t childSpell=0;unsigned childEvents=0;
        const auto procs=[&](const LocalSpellDefinition& spell,uint32_t weaponId,uint8_t classId,LocalResourceType resource,float distance,
                             bool mainReady,unsigned casts,unsigned& hits,bool disarmed=false,
                             const std::function<void(LocalWorldContent&)>& editContent={},const std::function<void(LocalRealmPlayer&)>& editPlayer={}){
            auto c=rewardContent();c->spells.push_back(spell);c->spells.push_back(*puncture);
            if(editContent)editContent(*c);
            std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            LocalItemDefinition w;w.id=weaponId;w.name="Test weapon";w.inventoryType=localMeleeItem(weaponId)->inventoryType;w.stack=1;c->items.push_back(w);
            std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            auto& def=c->npcs[0];def.health=100000000;def.level=60;def.armor=0;def.damage=0;
            LocalGameplay g;g.useContent(c);
            auto h=rewardPlayer(71);h.classId=classId;h.race=1;h.level=60;h.resourceType=resource;
            h.maxMana=resource==LocalResourceType::Mana?100000:100;h.mana=h.maxMana;h.health=h.maxHealth=1000000;h.orientation=0;
            h.inventory={{weaponId,1}};h.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=weaponId;
            h.meleeWeaponMain=weaponId;h.meleePeriodMain=localMeleeSpeed(h,*c);h.knownSpells={spell.id};
            if(editPlayer)editPlayer(h);
            auto n=rewardNpc();n.maxHealth=100000000;n.health=n.maxHealth/10;n.level=60;n.x=distance;n.targetGuid=0;
            g.setRemoteNpcs({n});
            unsigned landed=0;hits=0;std::string msg;childEvents=0;
            for(unsigned k=0;k<casts;++k) {
                h.cooldowns.clear();h.categoryCooldowns.clear();h.globalCooldownMs=0;h.mana=h.maxMana;h.attackTarget=0;
                h.attackTimer=mainReady?0.f:1.f;
                {auto all=g.npcs();for(auto& m:all)if(m.guid==n.guid){m.x=distance;m.y=0;m.z=0;m.orientation=3.14159265f;m.health=m.maxHealth/10; // facing the caster (Gouge)
                    std::erase_if(m.npcBuffs,[](const auto& b){return b.spellId==11791;});}g.setRemoteNpcs(all);}
                if(disarmed){h.harmfulAuras.clear();LocalHealingAuraView a;a.spellId=676;a.remainingMs=a.durationMs=10000;a.casterGuid=n.guid;a.disarmed=true;h.harmfulAuras.push_back(a);}
                const auto before=g.overwrittenCombatEvents()+g.combatEvents().size(); // ring-safe, as the Thrash block counts
                if(!g.execute(h,{LocalAction::CastSpell,n.guid,spell.id},{&h},msg)){std::cerr<<spell.name<<": "<<msg<<"\n";std::abort();}
                h.attackTarget=0; // no white swing in between: only the spell's own hit rolls
                g.tick(.001f,{&h});
                const auto events=g.combatEvents();const size_t added=std::min<size_t>(g.overwrittenCombatEvents()+events.size()-before,events.size());
                for(size_t e=events.size()-added;e<events.size();++e)if(const auto& ev=events[e];childSpell&&ev.source==h.guid&&ev.spell==childSpell&&
                    (ev.kind==LocalCombatEventKind::SpellDamage||ev.kind==LocalCombatEventKind::ProcDamage))++childEvents;
                for(size_t e=events.size()-added;e<events.size();++e){const auto& ev=events[e];
                        if(ev.source==h.guid&&ev.spell==spell.id&&!localMeleeAvoided(ev.outcome)&&ev.outcome!=LocalMeleeOutcome::Resist&&
                           ev.outcome!=LocalMeleeOutcome::Immune){++hits;break;}}
                for(const auto& m:g.npcs())if(m.guid==n.guid)for(const auto& b:m.npcBuffs)if(b.spellId==11791&&b.casterGuid==h.guid){++landed;break;}
            }
            return landed;};
        unsigned hits=0;
        const unsigned wrathProcs=procs(*wrath,9485,2,LocalResourceType::Mana,1.f,true,300,hits);
        assert(wrathProcs>0);
        std::cout<<"PASS item combat spells: Hammer of Wrath (RANGED class, BASE_ATTACK) rolled the main hand's Puncture Armor "<<wrathProcs<<" times in 300 casts\n";
        const unsigned disarmedProcs=procs(*wrath,9485,2,LocalResourceType::Mana,1.f,true,300,hits,true);
        assert(disarmedProcs==0&&hits>=100);
        std::cout<<"PASS item combat spells: a disarmed main hand (CanUseAttackType) - "<<hits<<" Hammer of Wrath hits rolled nothing\n";
        const unsigned sunderProcs=procs(*sunder,9485,1,LocalResourceType::Rage,1.f,true,300,hits);
        assert(sunderProcs>0);
        std::cout<<"PASS item combat spells: Sunder Armor's no-damage hit (TAKEN_DAMAGE forced) rolled Puncture Armor "<<sunderProcs<<" times in 300 casts\n";
        const unsigned gougeProcs=procs(*gouge,9485,4,LocalResourceType::Energy,1.f,true,300,hits);
        assert(gougeProcs==0&&hits>=100);
        std::cout<<"PASS item combat spells: Gouge (CANCELS_AUTO_ATTACK_COMBAT, SUPPRESS_WEAPON_PROCS) hit "<<hits<<" times and rolled nothing\n";
        const unsigned readyProcs=procs(*sunder,9465,1,LocalResourceType::Rage,1.f,true,600,hits);
        const unsigned idleProcs=procs(*sunder,9465,1,LocalResourceType::Rage,1.f,false,600,hits);
        assert(readyProcs>0&&idleProcs==0);
        std::cout<<"PASS item combat spells: GetWeaponProcChance - ProcChance 101 rolled "<<readyProcs<<" times in 600 Sunders with the main hand's swing ready, none in 600 with it waiting\n";
        // P4 Unit::GetPPMProcChance's SPELLMOD_PROC_PER_MINUTE of a chance-on-hit spell and Player::CastItemCombatSpell's
        // SPELLMOD_CHANCE_OF_SUCCESS of an enchantment's COMBAT_SPELL, from an aura the wearer holds. No client modifier names a
        // generic item spell, so the test gives Puncture Armor 11791 and Fiery Weapon's 13897 (enchantment 803, 6 PPM) a warrior
        // family mask and the wearer a timed aura of that family: PROC_PER_MINUTE -100 % leaves both (each PPM based) no chance,
        // CHANCE_OF_SUCCESS -100 flat leaves the enchantment's none and the item spell its own.
        {
            const auto* fiery=find(13897);
            assert(fiery&&fiery->unsupportedReason.empty()&&fiery->triggeredOnly&&fiery->damage&&localItemEnchantment(803)&&localItemEnchantCombatProc(803));
            constexpr uint32_t kMod=990001,kMask=0x80000000u;
            const auto withMod=[&](uint8_t operation,bool percentage,int32_t amount){
                return [=](LocalWorldContent& c){
                    c.spells.push_back(*fiery);
                    for(auto& sp:c.spells)if(sp.id==11791||sp.id==13897){sp.spellFamily=4;sp.spellFamilyFlags={kMask,0,0};}
                    if(!operation)return;
                    LocalSpellDefinition mod;mod.id=kMod;mod.name="Test proc modifier";mod.spellFamily=4;mod.durationMs=3600000;mod.buffAttackPower=1;
                    LocalPassiveCastModifier m;m.operation=operation;m.percentage=percentage;m.active=true;m.amount=amount;m.mask={kMask,0,0};
                    mod.passiveCastModifiers[0]=m;c.spells.push_back(mod);};};
            const auto enchanted=[&](bool aura){return [=](LocalRealmPlayer& h){
                h.inventory[0].instance.permanentEnchantId=803;
                if(aura){LocalStatAura a;a.spellId=kMod;a.remainingMs=3600000;a.mapId=h.mapId;a.instanceId=h.instanceId;a.casterGuid=h.guid;h.statAuras.push_back(a);}};};
            childSpell=13897;
            const unsigned baseProcs=procs(*sunder,9485,1,LocalResourceType::Rage,1.f,true,300,hits,false,withMod(0,false,0),enchanted(false));
            const unsigned baseFiery=childEvents;
            assert(baseProcs>0&&baseFiery>0);
            const unsigned ppmProcs=procs(*sunder,9485,1,LocalResourceType::Rage,1.f,true,300,hits,false,withMod(26,true,-100),enchanted(true));
            assert(ppmProcs==0&&childEvents==0&&hits>=100);
            std::cout<<"PASS item combat spells: SPELLMOD_PROC_PER_MINUTE -100 % - Puncture Armor "<<baseProcs<<" procs and Fiery Weapon "<<baseFiery
                     <<" hits in 300 Sunders without the aura, neither with it\n";
            const unsigned chanceProcs=procs(*sunder,9485,1,LocalResourceType::Rage,1.f,true,300,hits,false,withMod(18,false,-100),enchanted(true));
            assert(chanceProcs>0&&childEvents==0&&hits>=100);
            std::cout<<"PASS item combat spells: SPELLMOD_CHANCE_OF_SUCCESS -100 - Fiery Weapon "<<baseFiery<<" hits in 300 Sunders without the aura, none with it (Puncture Armor still "<<chanceProcs<<")\n";
            childSpell=0;
        }
    }
    // P4 Spell::DoAllEffectOnTarget runs per TargetInfo: the no-damage branch (PROC_FLAG_TAKEN_DAMAGE forced) reaches every unit an
    // enemy area hit, not only an explicit target. No player area spell of the MELEE / RANGED class lands without damage (the
    // client's are Volley's channel and the pets' Furious Howl), so the test casts Demoralizing Shout 1160 (an area of the
    // caster's enemies, aura only) as a MELEE class spell: both creatures around the warrior roll Vibroblade 9485's Puncture
    // Armor; the client's own Demoralizing Shout (class MAGIC) rolls nothing.
    {
        const auto* shout=find(1160);
        assert(shout&&shout->unsupportedReason.empty()&&shout->areaKind==1&&!shout->damage&&shout->sourceDamageClass==1&&shout->debuffAttackPower);
        const auto areaProcs=[&](uint8_t damageClass,unsigned casts,std::array<unsigned,2>& landed){
            auto c=rewardContent();auto own=*shout;own.sourceDamageClass=damageClass;c->spells.push_back(own);c->spells.push_back(*puncture);
            std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            LocalItemDefinition w;w.id=9485;w.name="Test weapon";w.inventoryType=localMeleeItem(9485)->inventoryType;w.stack=1;c->items.push_back(w);
            std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            auto& def=c->npcs[0];def.health=100000000;def.level=60;def.armor=0;def.damage=0;
            LocalGameplay g;g.useContent(c);
            auto h=rewardPlayer(71);h.classId=1;h.race=1;h.level=60;h.resourceType=LocalResourceType::Rage;
            h.maxMana=100;h.mana=100;h.health=h.maxHealth=1000000;h.orientation=0;
            h.inventory={{9485,1}};h.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=9485;
            h.meleeWeaponMain=9485;h.meleePeriodMain=localMeleeSpeed(h,*c);h.knownSpells={1160};
            std::vector<LocalRealmNpc> spawn;
            for(uint64_t k=0;k<2;++k){auto n=rewardNpc(10+k);n.maxHealth=100000000;n.health=n.maxHealth/10;n.level=60;n.x=k?-2.f:2.f;n.targetGuid=0;spawn.push_back(n);}
            g.setRemoteNpcs(spawn);
            landed={0,0};std::string msg;
            for(unsigned k=0;k<casts;++k) {
                h.cooldowns.clear();h.categoryCooldowns.clear();h.globalCooldownMs=0;h.mana=h.maxMana;h.attackTarget=0;h.attackTimer=0.f;
                {auto all=g.npcs();for(auto& m:all){m.y=0;m.z=0;m.health=m.maxHealth/10;std::erase_if(m.npcBuffs,[](const auto& b){return b.spellId==11791;});}g.setRemoteNpcs(all);}
                if(!g.execute(h,{LocalAction::CastSpell,0,1160},{&h},msg)){std::cerr<<"Demoralizing Shout: "<<msg<<"\n";std::abort();}
                h.attackTarget=0;g.tick(.001f,{&h});
                for(const auto& m:g.npcs())for(const auto& b:m.npcBuffs)if(b.spellId==11791&&b.casterGuid==h.guid){++landed[m.guid==10?0:1];break;}
            }};
        std::array<unsigned,2> melee{},none{};
        areaProcs(2,400,melee);areaProcs(1,400,none);
        assert(melee[0]>0&&melee[1]>0&&none[0]==0&&none[1]==0);
        std::cout<<"PASS item combat spells: an enemy area's no-damage hits - Puncture Armor on both creatures ("<<melee[0]<<", "<<melee[1]
                 <<" in 400 MELEE class shouts), none from the class MAGIC shout\n";
    }
    // P4 Player::CastItemCombatSpell at a character (Unit::AttackerStateUpdate casts it at any Unit victim): a duel's white swings
    // with Vibroblade 9485 enchanted with Crusader (1900: Holy Strength 20007 on the wearer, 1 PPM) or Fiery Weapon (803: 13897
    // fire damage at the struck character, 6 PPM - a direct magic profile the realm lands on a character).
    {
        std::vector<LocalHumanRatingRatio> ratios;
        for(unsigned clazz=1;clazz<=11;++clazz)if(clazz!=10)for(unsigned level=1;level<=80;++level)ratios.push_back({uint8_t(clazz),uint8_t(level),{.25f,.5f,.75f}});
        const auto duel=[&](uint32_t enchant,unsigned seconds,unsigned& strength,unsigned& fire,unsigned& swings){
            auto c=rewardContent();
            for(const uint32_t id:{20007u,13897u})if(const auto* sp=find(id))c->spells.push_back(*sp);
            std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            LocalItemDefinition w;w.id=9485;w.name="Test weapon";w.inventoryType=localMeleeItem(9485)->inventoryType;w.stack=1;c->items.push_back(w);
            std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            LocalGameplay g;g.useContent(c);std::string error;assert(g.setHumanRatingRatios(ratios,error));
            auto h=rewardPlayer(71);h.classId=1;h.race=1;h.level=60;h.resourceType=LocalResourceType::Rage;h.maxMana=100;h.mana=0;
            h.health=h.maxHealth=1000000;h.orientation=0;
            h.inventory={{9485,1}};h.inventory[0].instance.permanentEnchantId=enchant;h.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=9485;
            h.meleeWeaponMain=9485;h.meleePeriodMain=localMeleeSpeed(h,*c);
            auto v=rewardPlayer(72);v.classId=1;v.race=1;v.level=60;v.resourceType=LocalResourceType::Rage;v.maxMana=100;v.mana=0;
            v.health=v.maxHealth=100000000;v.x=1.f;v.orientation=3.14159265f;
            g.setDuelPairs({{h.guid,v.guid}});
            h.attackTarget=v.guid;strength=fire=swings=0;
            for(unsigned step=0;step<seconds*10;++step) {
                h.attackTarget=v.guid;v.health=v.maxHealth;h.regenerationTickMs=v.regenerationTickMs=0;
                const auto before=g.overwrittenCombatEvents()+g.combatEvents().size();
                g.tick(.1f,{&h,&v});
                const auto events=g.combatEvents();const size_t added=std::min<size_t>(g.overwrittenCombatEvents()+events.size()-before,events.size());
                for(size_t e=events.size()-added;e<events.size();++e){const auto& ev=events[e];if(ev.source!=h.guid||ev.target!=v.guid)continue;
                    if(ev.kind==LocalCombatEventKind::PlayerMelee)++swings;
                    if(ev.spell==13897&&ev.kind==LocalCombatEventKind::SpellDamage&&ev.attempted)++fire;}
                if(std::erase_if(h.statAuras,[](const auto& a){return a.spellId==20007&&a.remainingMs;}))++strength;
            }};
        unsigned strength=0,fire=0,swings=0;
        duel(1900,1200,strength,fire,swings);
        assert(swings>=300&&strength>0&&fire==0);
        std::cout<<"PASS item combat spells at a character: Crusader gave Holy Strength "<<strength<<" times in "<<swings<<" duel swings\n";
        duel(803,600,strength,fire,swings);
        assert(swings>=150&&fire>0&&strength==0);
        std::cout<<"PASS item combat spells at a character: Fiery Weapon's 13897 struck the duel opponent "<<fire<<" times in "<<swings<<" swings\n";
    }
    // P13 Fiery Blaze 6296 (Fiery Blaze Enchantment 5421): the permanent enchantment 36's COMBAT_SPELL Fiery Blaze 6297 (15 %, no
    // spell_enchant_proc_data row) - SCHOOL_DAMAGE at TARGET_UNIT_DEST_AREA_ENEMY, Player::CastItemCombatSpell casting it at the
    // struck unit: the fire lands on the creature beside it, not on the one 30 yd away.
    {
        const auto* blaze=find(6296);const auto* fire=find(6297);
        assert(blaze&&blaze->unsupportedReason.empty()&&blaze->itemEnchantSpell&&localItemEnchantSpell(6296)&&localItemEnchantSpell(6296)->permanent);
        assert(fire&&fire->unsupportedReason.empty()&&fire->triggeredOnly&&fire->damage&&fire->areaKind==1&&fire->areaAtTarget&&fire->areaRadius>0.f);
        const auto* e=localItemEnchantment(36);assert(e&&e->type[0]==1&&e->amount[0]==15&&e->arg[0]==6297);
        auto c=rewardContent();c->spells.push_back(*fire);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalItemDefinition w;w.id=9485;w.name="Test weapon";w.inventoryType=localMeleeItem(9485)->inventoryType;w.stack=1;c->items.push_back(w);
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        c->npcs[0].level=1;c->npcs[0].health=100000000;c->npcs[0].damage=0;c->npcs[0].armor=0;
        LocalGameplay g;g.useContent(c);g.seedGameObjectRandom(17);
        auto h=rewardPlayer(73);h.classId=1;h.race=1;h.level=60;h.resourceType=LocalResourceType::Rage;h.maxMana=100;h.mana=0;
        h.health=h.maxHealth=1000000;h.orientation=0;
        h.inventory={{9485,1}};h.inventory[0].instance.permanentEnchantId=36;h.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=9485;
        h.meleeWeaponMain=9485;h.meleePeriodMain=localMeleeSpeed(h,*c);
        std::vector<LocalRealmNpc> mobs;
        for(const auto [spawn,x,y]:{std::tuple<uint32_t,float,float>{60,1.f,0.f},{61,1.5f,1.f},{62,30.f,0.f}}) {
            LocalRealmNpc m=rewardNpc();m.level=1;m.health=m.maxHealth=100000000;m.spawnId=spawn;m.guid=0xf130000000000000ULL|spawn;
            m.x=m.homeX=x;m.y=m.homeY=y;m.orientation=3.14159265f;mobs.push_back(m);
        }
        g.tick(0,{&h});g.setRemoteNpcs(mobs);
        std::map<uint64_t,unsigned> burned;unsigned swings=0;
        for(unsigned step=0;step<6000;++step) { // 600 s of white swings
            h.attackTarget=mobs[0].guid;h.health=h.maxHealth;
            const auto before=g.overwrittenCombatEvents()+g.combatEvents().size();
            g.tick(.1f,{&h});
            const auto events=g.combatEvents();const size_t added=std::min<size_t>(g.overwrittenCombatEvents()+events.size()-before,events.size());
            for(size_t k=events.size()-added;k<events.size();++k){const auto& ev=events[k];if(ev.source!=h.guid)continue;
                if(ev.kind==LocalCombatEventKind::PlayerMelee&&ev.target==mobs[0].guid)++swings;
                if(ev.spell==6297&&(ev.kind==LocalCombatEventKind::SpellDamage||ev.kind==LocalCombatEventKind::ProcDamage))++burned[ev.target];}
        }
        if(swings<100||!burned[mobs[0].guid]||!burned[mobs[1].guid]||burned[mobs[2].guid])
            std::cerr<<"fiery blaze: swings="<<swings<<" struck="<<burned[mobs[0].guid]<<" near="<<burned[mobs[1].guid]<<" far="<<burned[mobs[2].guid]<<"\n";
        assert(swings>=100&&burned[mobs[0].guid]>0&&burned[mobs[1].guid]>0&&!burned[mobs[2].guid]);
        std::cout<<"PASS Fiery Blaze: enchantment 36 burned the struck creature "<<burned[mobs[0].guid]<<" and its neighbour "<<burned[mobs[1].guid]
                 <<" times in "<<swings<<" swings, the far one never\n";
    }
    // P13 the reasonable refusals: the quest samples' CREATE_ITEM of 0 + no die at a spell focus (DoCreateItem's floor: one; the
    // focus carried as itemSpellFocus), the Apothecary flasks beside their unrun SEND_EVENT, Mixing Vrykul Blood's spell_scripts
    // cast of Successful Mix 43377, the Monster Slayer's Kit's unscripted DUMMY at the enemy, the Dalaran Firework's goober at the
    // user, the Lunar Invitation and Shoot RJR (the catalog's routes; RJR's 1 s + 500 ms of SpellInfo::CalcCastTime), and
    // spell_item_goblin_bomb (95 % Summon Goblin Bomb 13258, else Malfunction Explosion 13261 on the user's party).
    {
        for(const auto [id,item,focus]:{std::tuple<uint32_t,uint32_t,uint32_t>{12802,10691,443},{12805,10692,444},{12806,10693,445},{12808,10694,446},
                                        {17161,12907,843},{4954,4703,3},{43373,33615,1472},{43972,33614,1473},{43973,34024,1472},{43375,33617,1473}}) {
            const auto* d=find(id);
            if(!d||!d->unsupportedReason.empty()){std::cerr<<"create "<<id<<": "<<(d?d->unsupportedReason:std::string("missing"))<<"\n";std::abort();}
            assert(d->createItemId==item&&d->createItemCount==1&&d->itemSpellFocus==focus&&localItemOnUseShape(*d));
        }
        const auto* kit=find(54092);
        assert(kit&&kit->unsupportedReason.empty()&&kit->inertUnitAura==6&&kit->inertDummyEffect&&!kit->buffInertDummy&&localItemOnUseShape(*kit));
        const auto* firework=find(55420);
        assert(firework&&firework->unsupportedReason.empty()&&firework->itemWildObjectEntry==191790u&&firework->itemWildObjectAtCaster&&
               !firework->inertDestDummy&&firework->durationMs&&localItemOnUseShape(*firework));
        const auto* gun=find(61868);const auto* drenched=find(61870);
        assert(gun&&gun->unsupportedReason.empty()&&gun->inertUnitAura==25&&gun->itemInertTargetAura==61870u&&gun->buffInertDummy&&localItemOnUseShape(*gun));
        assert(drenched&&drenched->unsupportedReason.empty()&&drenched->inertUnitAura==25&&drenched->buffInertDummy&&drenched->durationMs);
        const auto* invitation=find(26373);assert(invitation&&invitation->unsupportedReason.empty()&&invitation->itemRuntimeUse);
        const auto* rjr=find(51330);assert(rjr&&rjr->unsupportedReason.empty()&&rjr->itemRuntimeUse&&rjr->castTimeMs==1500&&!rjr->rangedHasteCast);
        const auto* bomb=find(23134);const auto* summon=find(13258);const auto* blast=find(13261);
        assert(bomb&&bomb->unsupportedReason.empty()&&bomb->itemRandomCast&&localItemOnUseShape(*bomb));
        assert(summon&&summon->unsupportedReason.empty()&&summon->summonGuardianAtCaster);
        if(!blast||!blast->unsupportedReason.empty()){std::cerr<<"13261: "<<(blast?blast->unsupportedReason:std::string("missing"))<<"\n";std::abort();}
        assert(blast->itemPartyBlastRadius>0.f&&blast->itemPartyBlastMin==315&&blast->itemPartyBlastMax==385&&blast->schoolMask==4);
        std::cout<<"PASS decoder: quest samples, flasks, Monster Slayer's Kit, Squirt Gun, Dalaran Firework, Lunar Invitation, Shoot RJR, Goblin Bomb\n";
        auto cb=rewardContent();for(const auto* d:{find(12802),kit,firework,bomb,summon,blast,gun,drenched})cb->spells.push_back(*d);
        std::sort(cb->spells.begin(),cb->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {auto def=cb->npcs[0];def.id=8937;def.name="Pet Bomb";def.hostile=false;def.loot.clear();cb->npcs.push_back(def);}
        std::sort(cb->npcs.begin(),cb->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto& [id,name]:{std::pair<uint32_t,const char*>{10587,"Goblin Bomb Dispenser"},{10687,"Empty Vial Labeled #1"},{10691,"Filled Vial Labeled #1"},
                                   {40354,"Monster Slayer's Kit"},{41427,"Dalaran Firework"},{44832,"Squirt Gun"}}){LocalItemDefinition it;it.id=id;it.name=name;it.stack=20;
            if(id==10587||id==40354){it.stack=1;it.inventoryType=12;}cb->items.push_back(it);} // the two worn trinkets' uses
        std::sort(cb->items.begin(),cb->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {LocalObjectTemplate t;t.entry=191790;t.type=kLocalObjectTypeGoober;t.displayId=6872;t.name="Dalaran Firework Rocket";cb->objectTemplates[t.entry]=t;}
        std::string message;
        bool bombed=false,backfired=false;
        for(uint32_t seed=1;seed<400&&!(bombed&&backfired);++seed) {
            LocalGameplay g;g.useContent(cb);g.seedGameObjectRandom(seed);
            auto u=rewardPlayer(52);u.classId=1;u.race=1;u.level=80; // the kit's RequiredLevel 70
            u.health=u.maxHealth=5000;
            u.inventory={{10587,1},{10687,1},{40354,1},{41427,2},{44832,1}};u.professions.push_back({202,300,300});
            u.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket1)]=40354;u.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket2)]=10587;
            const std::vector<LocalRealmPlayer*> all{&u};
            g.tick(0,all);
            if(seed==1) {
                // Without the sample's focus place nothing is made (SPELL_FAILED_REQUIRES_SPELL_FOCUS).
                if(g.execute(u,{LocalAction::UseItem,0,10687},all,message)||message!="Requires a nearby object"){std::cerr<<"tide pool sample: "<<message<<"\n";std::abort();}
                // The kit at the hostile creature: valid, nothing lands.
                {LocalRealmNpc m=rewardNpc(0xf130000000000077ULL);m.health=m.maxHealth=100000;m.x=m.homeX=2.f;g.setRemoteNpcs({m});}
                const uint64_t mob=0xf130000000000077ULL;
                if(!g.execute(u,{LocalAction::UseItem,mob,40354},all,message)){std::cerr<<"kit: "<<message<<"\n";std::abort();}
                for(const auto& n:g.npcs())if(n.guid==mob)assert(n.npcBuffs.empty());
                // The Squirt Gun at it: Drenched on the creature, the gun's own aura on the user.
                if(!g.execute(u,{LocalAction::UseItem,mob,44832},all,message)){std::cerr<<"squirt gun: "<<message<<"\n";std::abort();}
                for(int i=0;i<40&&u.castingSpellId;++i)g.tick(.1f,all); // its cast time
                bool wet=false;for(const auto& n:g.npcs())if(n.guid==mob)for(const auto& b:n.npcBuffs)if(b.spellId==61870u&&b.remainingMs)wet=true;
                assert(wet&&std::any_of(u.statAuras.begin(),u.statAuras.end(),[](const LocalStatAura& a){return a.spellId==61868u&&a.remainingMs;}));
                // The firework's rocket at the user's spot.
                if(!g.execute(u,{LocalAction::UseItem,0,41427},all,message)){std::cerr<<"firework: "<<message<<"\n";std::abort();}
                for(int i=0;i<40&&u.castingSpellId;++i)g.tick(.1f,all); // its cast time
                bool rocket=false;for(const auto& o:g.transientObjects())if(o.entry==191790u&&std::abs(o.x-u.x)<.01f&&std::abs(o.y-u.y)<.01f)rocket=true;
                assert(rocket);
            }
            const auto before=g.overwrittenCombatEvents()+g.combatEvents().size();const auto health=u.health;
            if(!g.execute(u,{LocalAction::UseItem,0,10587},all,message)){std::cerr<<"goblin bomb: "<<message<<"\n";std::abort();}
            g.tick(.25f,all);
            const auto events=g.combatEvents();const size_t added=std::min<size_t>(g.overwrittenCombatEvents()+events.size()-before,events.size());
            bool hit=false;for(size_t k=events.size()-added;k<events.size();++k)if(events[k].spell==13261&&events[k].kind==LocalCombatEventKind::SpellDamage&&
                events[k].target==u.guid&&events[k].attempted>=315&&events[k].attempted<=385)hit=true;
            unsigned bombs=0;for(const auto& pet:g.pets())if(pet.entry==8937&&pet.kind==LocalPetKind::Guardian)++bombs; // the item guardian (4.240)
            if(!(hit!=(bombs==1)&&bombs<=1))std::cerr<<"goblin bomb: seed="<<seed<<" blast="<<hit<<" bombs="<<bombs<<"\n";
            assert(hit!=(bombs==1)&&bombs<=1);
            if(hit){assert(u.health<health);backfired=true;}else bombed=true;
        }
        assert(bombed&&backfired);
    }
    std::cout<<"PASS P13: the sample's focus, the kit, the firework's rocket, and the Goblin Bomb's guardian or its party blast\n";
    // spell_item_rocket_boots (51582, Rocket Boots Xtreme 23824): ONLY_ABOVEWATER, then Rocket Boots Engaged 30452 (+300 %
    // run speed for 2.5 s) whose Rocket Blast 39850 tick at 2 s rolls 20 % Rocket Boots Malfunction 51581 (a 2.5 s self stun).
    {
        const auto* boots=find(51582);const auto* engaged=find(kLocalRocketBootsEngaged);const auto* blast=find(kLocalRocketBlast);const auto* malf=find(kLocalRocketBootsMalfunction);
        assert(boots&&boots->unsupportedReason.empty()&&boots->itemScript==kLocalItemScriptRocketBoots&&localItemOnUseShape(*boots));
        assert(engaged&&engaged->unsupportedReason.empty()&&engaged->buffSpeedPct==300&&engaged->durationMs==2500&&engaged->itemPeriodicTriggerSpell==kLocalRocketBlast&&
               engaged->itemPeriodicTriggerMs==2000);
        assert(blast&&blast->unsupportedReason.empty()&&blast->itemApplyChanceSpell==kLocalRocketBootsMalfunction&&blast->itemApplyChancePct==20&&blast->durationMs==1000);
        assert(malf&&malf->unsupportedReason.empty()&&malf->buffSelfStun&&malf->durationMs==2500);
        bool stunned=false,clean=false;
        for(uint32_t seed=1;seed<=120&&!(stunned&&clean);++seed) {
            auto c=rewardContent();for(const auto* d:{boots,engaged,blast,malf})c->spells.push_back(*d);
            std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            {LocalItemDefinition it;it.id=23824;it.name="Rocket Boots Xtreme";it.inventoryType=8;it.stack=1;c->items.push_back(it);}
            std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            LocalGameplay g;g.useContent(c);g.seedGameObjectRandom(seed*2654435761u);
            auto u=rewardPlayer(93);u.race=1;u.classId=1;u.level=70;u.health=u.maxHealth=5000;u.inventory={{23824,1}};u.professions.push_back({202,375,375,0});
            u.equipment[localEquipmentIndex(LocalEquipmentSlot::Feet)]=23824;
            const std::vector<LocalRealmPlayer*> all{&u};
            g.tick(0,all);
            std::string msg;
            const auto holds=[&](uint32_t id){for(const auto& a:u.statAuras)if(a.spellId==id&&a.remainingMs)return true;return false;};
            if(seed==1){u.movementState=kLocalMovementInLiquid;assert(!g.execute(u,{LocalAction::UseItem,0,23824},all,msg)&&msg=="Can only use while above water");u.movementState=0;}
            if(!g.execute(u,{LocalAction::UseItem,0,23824},all,msg)){std::cerr<<"rocket boots: "<<msg<<"\n";std::abort();}
            assert(holds(kLocalRocketBootsEngaged));
            bool sawBlast=false,sawStun=false;
            for(int i=0;i<10;++i){g.tick(.25f,all);sawBlast|=holds(kLocalRocketBlast);sawStun|=holds(kLocalRocketBootsMalfunction);}
            assert(sawBlast&&!holds(kLocalRocketBootsEngaged));
            if(sawStun)stunned=true;else clean=true;
            for(int i=0;i<12;++i)g.tick(.25f,all); // the malfunction's stun over
            assert(!g.execute(u,{LocalAction::UseItem,0,23824},all,msg)&&msg=="Item is not ready yet"); // its 5 min
        }
        assert(stunned&&clean);
    }
    std::cout<<"PASS Rocket Boots Xtreme - +300 % for 2.5 s above water, the Rocket Blast's 20 % malfunction stun\n";
    // Spell::EffectTransmitted of the Toy Train Set 61031 (the TRAP 193963, never armed, 90 s) and the Spirit Candle 65460 (the
    // SPELL_FOCUS 195090 for 5 min with its linked TRAP 195089: any living player within 5 yd activates it; every 4 s Spirit Candle 65459,
    // +4 spirit for 1 min, at the owner's friendly characters within 10 yd).
    {
        const auto* train=find(61031);const auto* candle=find(65460);const auto* spirit=find(65459);
        assert(train&&train->unsupportedReason.empty()&&train->itemWildObjectEntry==193963u&&train->itemWildObjectOwned&&train->inertDestDummy&&train->durationMs==90000&&localItemOnUseShape(*train));
        assert(candle&&candle->unsupportedReason.empty()&&candle->itemWildObjectEntry==195090u&&candle->itemWildObjectOwned&&candle->durationMs==300000&&localItemOnUseShape(*candle));
        assert(spirit&&spirit->unsupportedReason.empty()&&spirit->buffStats[4]==4&&spirit->itemTrapAllyRadius==10.f&&spirit->durationMs==60000&&spirit->buffSelfOnly);
        auto c=rewardContent();for(const auto* d:{train,candle,spirit})c->spells.push_back(*d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto& [id,name]:{std::pair<uint32_t,const char*>{44606,"Toy Train Set"},{46711,"Spirit Candle"}}){LocalItemDefinition it;it.id=id;it.name=name;it.stack=20;c->items.push_back(it);}
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {LocalObjectTemplate t;t.entry=193963;t.type=kLocalObjectTypeTrap;t.displayId=8529;t.size=.5f;t.name="Toy Train Set";t.data[3]=61551;c->objectTemplates[t.entry]=t;}
        {LocalObjectTemplate t;t.entry=195090;t.type=kLocalObjectTypeSpellFocus;t.displayId=6406;t.name="Spirit Candle";t.data[2]=195089;c->objectTemplates[t.entry]=t;}
        {LocalObjectTemplate t;t.entry=195089;t.type=kLocalObjectTypeTrap;t.name="Spirit Candle";t.data[2]=10;t.data[3]=65459;t.data[5]=0;t.data[6]=-1;c->objectTemplates[t.entry]=t;}
        {LocalWorldEventSchedule ev;ev.id=51;ev.name="Day of the Dead";ev.clock=LocalWorldEventClock::Holiday;ev.holidayId=409;ev.holidayStage=1;c->worldEvents.push_back(ev);}
        LocalGameplay g;g.useContent(c);g.setActiveWorldEvents({51});
        auto u=rewardPlayer(94);u.race=1;u.classId=1;u.level=60;u.health=u.maxHealth=5000;u.inventory={{44606,1},{46711,2}};
        auto ally=rewardPlayer(95);ally.race=3;ally.classId=1;ally.level=60;ally.health=ally.maxHealth=5000;ally.x=30;
        auto foe=rewardPlayer(96);foe.race=2;foe.classId=1;foe.level=60;foe.health=foe.maxHealth=5000;foe.x=4;foe.y=1;
        const std::vector<LocalRealmPlayer*> all{&u,&ally,&foe};
        g.tick(0,all);
        std::string msg;
        const auto objects=[&](uint32_t entry){unsigned k=0;for(const auto& o:g.transientObjects())if(o.entry==entry)++k;return k;};
        const auto holds=[&](const LocalRealmPlayer& x){for(const auto& a:x.statAuras)if(a.spellId==65459&&a.remainingMs&&a.casterGuid==u.guid)return true;return false;};
        {LocalRealmCommand cmd{LocalAction::UseItem,0,44606};cmd.hasDest=true;cmd.destX=3;cmd.destY=0;cmd.destZ=0;
         if(!g.execute(u,cmd,all,msg)){std::cerr<<"toy train: "<<msg<<"\n";std::abort();}}
        for(int i=0;i<40&&u.castingSpellId;++i)g.tick(.1f,all); // its 3 s cast
        assert(objects(193963)==1);
        for(const auto& o:g.transientObjects())if(o.entry==193963)assert(std::abs(o.x-3.f)<.01f&&std::abs(o.y)<.01f);
        {LocalRealmCommand cmd{LocalAction::UseItem,0,46711};cmd.hasDest=true;cmd.destX=2;cmd.destY=0;cmd.destZ=0;
         if(!g.execute(u,cmd,all,msg)){std::cerr<<"spirit candle: "<<msg<<"\n";std::abort();}}
        for(int i=0;i<40&&u.castingSpellId;++i)g.tick(.1f,all); // its 1 s cast
        assert(objects(195090)==1&&objects(195089)==1);
        for(int i=0;i<4;++i)g.tick(.25f,all);
        // The user stands within 5 yd: the trap fires; she holds Spirit Candle (+4 spirit), the far ally (28 yd) and the Horde character do not.
        assert(holds(u)&&!holds(ally)&&!holds(foe));
        ally.x=8;++ally.positionRevision;
        for(int i=0;i<20;++i)g.tick(.25f,all); // the 4 s cooldown, then the next cast
        assert(holds(ally)&&!holds(foe));
        for(int i=0;i<88*4;++i)g.tick(.25f,all);
        assert(objects(193963)==0&&objects(195090)==1); // the train's 90 s are over, the candle's 5 min are not
    }
    std::cout<<"PASS the Toy Train Set's object and the Spirit Candle's trap - +4 spirit at the owner's allies around it\n";
    // the Noblegarden Bunny 61734 (the Easter Egg Trap's 5 %): TRANSFORM into 33975, MOD_SILENCE and the dismount for an hour,
    // AuraInterruptFlags HITBYSPELL | TAKE_DAMAGE.
    {
        const auto* bunny=find(kLocalNoblegardenBunnySpell);
        assert(bunny&&bunny->unsupportedReason.empty()&&bunny->buffTransformEntry==33975u&&bunny->buffPacify==3&&bunny->itemDismount&&bunny->durationMs==3600000&&
               (bunny->auraInterruptFlags&3u)==3u);
        auto c=rewardContent();c->spells.push_back(*bunny);c->spells[0].preventionType=kLocalPreventionSilence;
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c);
        auto u=rewardPlayer(97);u.race=1;u.classId=1;u.level=60;u.health=u.maxHealth=5000;
        {LocalStatAura a;a.spellId=kLocalNoblegardenBunnySpell;a.remainingMs=3600000;a.mapId=u.mapId;a.instanceId=u.instanceId;u.statAuras.push_back(a);}
        const std::vector<LocalRealmPlayer*> all{&u};
        g.tick(0,all);
        assert(localPlayerViewSpellEffects(u,*c).silence);
        auto m=rewardNpc(0xf130000000000099ULL);m.health=m.maxHealth=100;m.x=1;g.setRemoteNpcs({m});
        std::string msg;u.globalCooldownMs=0;
        assert(!g.execute(u,{LocalAction::CastSpell,m.guid,1},all,msg)&&msg=="Can't do that while silenced");
    }
    std::cout<<"PASS the Noblegarden Bunny - transformed and silenced for an hour\n";
    // Master Angler 24347 (the Hook of the Master Angler 19979): FORM_MASTER_ANGLER for any class - the old stance ends (a warrior
    // keeps no rage above her retained rage), model 17170, swim +35 %, water breathing; SpellInfo::CheckShapeshift acts as shifted; it ends
    // when she moves while not swimming (AURA_INTERRUPT_FLAG_NOT_UNDERWATER).
    {
        const auto* angler=find(24347);
        assert(angler&&angler->unsupportedReason.empty()&&angler->formId==26&&angler->allowableClasses==0x5ffu&&localItemOnUseShape(*angler));
        const auto* f=localFormProfile(24347);assert(f&&!f->clazz&&f->swimPercent==135&&f->allianceModel==17170u);
        auto c=rewardContent();c->spells.push_back(*angler);
        for(const uint32_t id:{2457u,71u})if(const auto* stance=find(id))c->spells.push_back(*stance);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {LocalItemDefinition it;it.id=19979;it.name="Hook of the Master Angler";it.inventoryType=12;it.stack=1;c->items.push_back(it);}
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c);
        auto u=rewardPlayer(98);u.race=1;u.classId=1;u.level=70;u.health=u.maxHealth=5000;u.inventory={{19979,1}};
        u.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket1)]=19979;
        u.resourceType=LocalResourceType::Rage;u.maxMana=100;u.mana=60;u.formSpellId=2457; // Battle Stance, 60 rage, no Tactical Mastery
        u.movementState=kLocalMovementInLiquid|kLocalMovementUnderwater;
        const std::vector<LocalRealmPlayer*> all{&u};
        g.tick(0,all);
        std::string msg;
        if(!g.execute(u,{LocalAction::UseItem,0,19979},all,msg)){std::cerr<<"master angler: "<<msg<<"\n";std::abort();}
        assert(u.formSpellId==24347&&u.resourceType==LocalResourceType::Rage&&u.mana==0&&validLocalFormState(u));
        assert(localFormDisplay(u)==17170u&&localActiveForm(u)&&localActiveForm(u)->form==26);
        // CheckShapeshift: a stance spell (Stances = Battle Stance) is refused while shifted.
        if(const auto* overpower=find(7384))assert(!localSpellFormReady(u,*overpower)); // Overpower's Stances (Battle Stance)
        assert(localSpellFormReady(u,c->spells[0])); // the plain spell
        // Under water: no breath timer runs (its WATER_BREATHING); the form stays while she swims and moves.
        for(int i=0;i<8;++i){u.x+=1;++u.positionRevision;g.tick(.25f,all);}
        assert(u.formSpellId==24347&&u.breathMs<0);
        // Out of the water, standing still: kept (ProcessTerrainStatusUpdate runs as she moves); the first move ends it.
        u.movementState=0;g.tick(.25f,all);g.tick(.25f,all);assert(u.formSpellId==24347);
        u.x+=1;++u.positionRevision;g.tick(.25f,all);
        assert(!u.formSpellId&&validLocalFormState(u));
    }
    std::cout<<"PASS Master Angler - form 26 for a warrior out of her stance, shifted cast rules, gone as she leaves the water\n";
    // spell_item_net_o_matic (13120) at the creature: urand(0, 99) < 2 the user's own breakable root 16566, < 4 13119 (the unit's
    // root, the user's charge at it, her endless 13139), else 13099 (the unit's 20 s root).
    {
        const auto* net=find(13120);
        assert(net&&net->unsupportedReason.empty()&&net->itemScript==kLocalItemScriptNetOMatic&&localItemOnUseShape(*net));
        const auto* self=find(16566);const auto* charge=find(13119);const auto* plain=find(13099);const auto* dummy=find(13139);
        assert(self&&self->unsupportedReason.empty()&&(self->buffSelfControl&2u)&&self->itemSelfControlBreaks&&self->durationMs==20000);
        assert(charge&&charge->unsupportedReason.empty()&&charge->controlProfile==4&&charge->controlBreakable&&charge->chargeTarget&&charge->chargeSpeed==26.f&&
               charge->chargeTriggerSpells[0]==13139u);
        assert(plain&&plain->unsupportedReason.empty()&&plain->controlProfile==4&&!plain->controlBreakable&&plain->durationMs==20000);
        assert(dummy&&dummy->unsupportedReason.empty()&&dummy->buffInertDummy&&dummy->indefiniteDuration);
        bool netted=false,charged=false,caught=false;
        for(uint32_t seed=1;seed<=800&&!(netted&&charged&&caught);++seed) {
            auto c=rewardContent();for(const auto* d:{net,self,charge,plain,dummy})c->spells.push_back(*d);
            std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            {LocalItemDefinition it;it.id=10720;it.name="Gnomish Net-o-Matic Projector";it.inventoryType=12;it.stack=1;c->items.push_back(it);}
            std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            c->npcs[0].level=40;c->npcs[0].health=100000;c->npcs[0].damage=0;
            LocalGameplay g;g.useContent(c);g.seedGameObjectRandom(seed*40503u);
            auto u=rewardPlayer(99);u.race=1;u.classId=1;u.level=60;u.health=u.maxHealth=10000;u.inventory={{10720,1}};u.professions.push_back({202,300,300,0});
            u.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket1)]=10720;
            LocalRealmNpc m=rewardNpc();m.level=40;m.health=m.maxHealth=100000;m.x=m.homeX=10;m.hostile=true;m.spawnId=24;m.guid=0xf130000000000000ULL|m.spawnId;
            c->spawns.push_back({m.spawnId,m.entry,m.mapId,m.x,m.y,m.z,m.orientation});
            const std::vector<LocalRealmPlayer*> all{&u};
            g.tick(0,all);g.setRemoteNpcs({m});
            std::string msg;
            if(seed==1)assert(!g.execute(u,{LocalAction::UseItem,0,10720},all,msg)&&msg=="Invalid target");
            if(!g.execute(u,{LocalAction::UseItem,m.guid,10720},all,msg)){std::cerr<<"net-o-matic: "<<msg<<"\n";std::abort();}
            g.tick(.1f,all);
            const LocalRealmNpc* n=nullptr;for(const auto& x:g.npcs())if(x.guid==m.guid)n=&x;
            assert(n);
            const auto rooted=[&](uint32_t id){return std::any_of(n->controls.begin(),n->controls.end(),[&](const auto& a){return a.spellId==id&&a.remainingMs;});};
            const auto holds=[&](uint32_t id){for(const auto& a:u.statAuras)if(a.spellId==id&&a.remainingMs)return true;return false;};
            const bool a=holds(16566),b=rooted(13119),cc=rooted(13099);
            assert(int(a)+int(b)+int(cc)==1);
            if(b)assert(holds(13139)&&u.chargeSequence); // the charge at it and the endless dummy
            if(a)assert(localPlayerControl(u,*c)&2u);
            netted|=a;charged|=b;caught|=cc;
        }
        assert(netted&&charged&&caught);
    }
    std::cout<<"PASS Net-o-Matic - the creature netted, the user netted (2 %), or the creature netted with the user's charge (2 %)\n";
    // spell_item_six_demon_bag (14537) at the creature: Fireball, Frostbolt, Chain Lightning at it, Polymorph 14621 on the user
    // (TARGET_UNIT_CASTER), Enveloping Winds at it, or the Felhound Minion 9556 at the user.
    {
        const auto* bag=find(14537);
        assert(bag&&bag->unsupportedReason.empty()&&bag->itemScript==kLocalItemScriptSixDemonBag&&localItemOnUseShape(*bag));
        const auto* sheep=find(14621);
        assert(sheep&&sheep->unsupportedReason.empty()&&(sheep->buffSelfControl&8u)&&sheep->buffTransformEntry==1933u&&sheep->itemSelfControlBreaks&&sheep->durationMs==20000);
        std::set<uint32_t> seen;
        for(uint32_t seed=1;seed<=600&&seen.size()<6;++seed) {
            auto c=rewardContent();c->spells.push_back(*bag);
            for(const uint32_t id:localItemScriptChildren(kLocalItemScriptSixDemonBag)){const auto* d=find(id);assert(d&&d->unsupportedReason.empty());c->spells.push_back(*d);}
            std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            {auto def=c->npcs[0];def.id=9556;def.name="Felhound Minion";def.hostile=false;def.loot.clear();c->npcs.push_back(def);}
            std::sort(c->npcs.begin(),c->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            {LocalItemDefinition it;it.id=7734;it.name="Six Demon Bag";it.inventoryType=12;it.stack=1;c->items.push_back(it);}
            std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
            c->npcs[0].level=50;c->npcs[0].health=100000;c->npcs[0].damage=0;
            LocalGameplay g;g.useContent(c);g.seedGameObjectRandom(seed*7727u);
            auto u=rewardPlayer(100);u.race=1;u.classId=1;u.level=60;u.health=u.maxHealth=10000;u.inventory={{7734,1}};
            u.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket1)]=7734;
            LocalRealmNpc m=rewardNpc();m.level=50;m.health=m.maxHealth=100000;m.x=m.homeX=10;m.hostile=true;m.spawnId=25;m.guid=0xf130000000000000ULL|m.spawnId;
            c->spawns.push_back({m.spawnId,m.entry,m.mapId,m.x,m.y,m.z,m.orientation});
            const std::vector<LocalRealmPlayer*> all{&u};
            g.tick(0,all);g.setRemoteNpcs({m});
            std::string msg;
            const auto before=g.overwrittenCombatEvents()+g.combatEvents().size();
            if(!g.execute(u,{LocalAction::UseItem,m.guid,7734},all,msg)){std::cerr<<"six demon bag: "<<msg<<"\n";std::abort();}
            g.tick(.1f,all);
            const auto events=g.combatEvents();const size_t added=std::min<size_t>(g.overwrittenCombatEvents()+events.size()-before,events.size());
            for(size_t k=events.size()-added;k<events.size();++k)
                if(events[k].target==m.guid&&(events[k].spell==15662||events[k].spell==11538||events[k].spell==21179)&&events[k].kind==LocalCombatEventKind::SpellDamage)seen.insert(events[k].spell);
            for(const auto& a:u.statAuras)if(a.spellId==14621&&a.remainingMs){seen.insert(14621);assert(localPlayerControl(u,*c)&8u);}
            for(const auto& x:g.npcs())if(x.guid==m.guid&&std::any_of(x.controls.begin(),x.controls.end(),[](const auto& a){return a.spellId==25189&&a.remainingMs;}))seen.insert(25189);
            for(const auto& pet:g.pets())if(pet.entry==9556&&pet.ownerGuid==u.guid)seen.insert(14642);
            for(const auto& x:g.npcs())if(x.entry==9556&&x.npcSummoner==u.guid)seen.insert(14642);
        }
        if(seen.size()!=6){for(const auto x:seen)std::cerr<<"seen "<<x<<"\n";}
        assert(seen.size()==6);
    }
    std::cout<<"PASS the Six Demon Bag - Fireball, Frostbolt, Chain Lightning, the user's Polymorph, Enveloping Winds and the Felhound\n";
    // the Abyss Shard 20534's Summon Voidwalker 25112 (697 without its mana cost): the warlock's Voidwalker for a Soul Shard.
    {
        const auto* shard=find(25112);
        assert(shard&&shard->unsupportedReason.empty()&&shard->summonPetEntry==1860u&&shard->castTimeMs==10000&&localItemOnUseShape(*shard));
        auto c=rewardContent();c->spells.push_back(*shard);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {auto def=c->npcs[0];def.id=1860;def.name="Voidwalker";def.hostile=false;def.loot.clear();c->npcs.push_back(def);}
        std::sort(c->npcs.begin(),c->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto& [id,name]:{std::pair<uint32_t,const char*>{20534,"Abyss Shard"},{6265,"Soul Shard"}}){LocalItemDefinition it;it.id=id;it.name=name;it.stack=id==6265?32:1;
            if(id==20534)it.inventoryType=12;c->items.push_back(it);}
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c);
        auto u=rewardPlayer(101);u.race=1;u.classId=9;u.level=60;u.health=u.maxHealth=5000;u.maxMana=u.mana=100;u.inventory={{20534,1},{6265,2}};
        u.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket1)]=20534;
        const std::vector<LocalRealmPlayer*> all{&u};
        g.tick(0,all);
        std::string msg;
        if(!g.execute(u,{LocalAction::UseItem,0,20534},all,msg)){std::cerr<<"abyss shard: "<<msg<<"\n";std::abort();}
        for(int i=0;i<120&&u.castingSpellId;++i)g.tick(.1f,all); // its 10 s cast
        bool voidwalker=false;for(const auto& pet:g.pets())if(pet.entry==1860&&pet.ownerGuid==u.guid&&pet.kind==LocalPetKind::Controlled)voidwalker=true;
        uint32_t shards=0;for(const auto& s:u.inventory)if(s.itemId==6265)shards+=s.count;
        assert(voidwalker&&shards==1&&u.mana==100);
    }
    std::cout<<"PASS the Abyss Shard's Voidwalker for a Soul Shard and no mana\n";
    // In the Maws of the Old God 64184 (the Unbound Fragments of Val'anyr 45896): spell_yogg_saron_in_the_maws_of_the_old_god's
    // CheckCast - the selected unit must be Yogg-Saron casting Deafening Roar.
    {
        const auto* maws=find(kLocalInTheMawsOfTheOldGod);
        assert(maws&&maws->unsupportedReason.empty()&&maws->itemScript==kLocalItemScriptMawsOfTheOldGod&&localItemOnUseShape(*maws));
        auto c=rewardContent();c->spells.push_back(*maws);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {LocalItemDefinition it;it.id=45896;it.name="Unbound Fragments of Val'anyr";it.stack=1;c->items.push_back(it);}
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c);
        auto u=rewardPlayer(102);u.race=1;u.classId=1;u.level=80;u.health=u.maxHealth=5000;u.inventory={{45896,1}};
        auto m=rewardNpc(0xf13000000000009aULL);m.health=m.maxHealth=100;m.x=3;
        const std::vector<LocalRealmPlayer*> all{&u};
        g.tick(0,all);g.setRemoteNpcs({m});
        std::string msg;
        assert(!g.execute(u,{LocalAction::UseItem,m.guid,45896},all,msg)&&msg=="Invalid target");
        assert(!g.execute(u,{LocalAction::UseItem,0,45896},all,msg)&&msg=="Invalid target");
    }
    std::cout<<"PASS In the Maws of the Old God - refused unless Yogg-Saron is the target\n";
    // Foam Sword Attack 62973 - the cone's players holding ON GUARD! (a worn Foam Sword) take a 1 s stun and a Bonked! stack;
    // at the third, spell_gen_bonked takes the stacks and destroys that sword. Behind the user, without a sword, or the user herself: nothing.
    {
        const auto* attack=find(kLocalFoamSwordAttack);const auto* bonked=find(kLocalBonked);
        assert(attack&&attack->unsupportedReason.empty()&&attack->itemScript==kLocalItemScriptFoamSword&&attack->buffSelfStun&&attack->durationMs==1000&&localItemOnUseShape(*attack));
        assert(bonked&&bonked->unsupportedReason.empty()&&bonked->maxAuraStacks==3&&bonked->itemAllyStack&&bonked->durationMs==60000);
        auto c=rewardContent();for(const auto* d:{attack,bonked})c->spells.push_back(*d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {LocalItemDefinition it;it.id=45061;it.name="Foam Sword";it.inventoryType=17;it.stack=1;c->items.push_back(it);}
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c);
        auto u=rewardPlayer(103);u.race=1;u.classId=1;u.level=60;u.health=u.maxHealth=5000;u.inventory={{45061,1}};u.orientation=0;
        auto front=rewardPlayer(104);front.race=1;front.classId=1;front.level=60;front.health=front.maxHealth=5000;front.inventory={{45061,1}};front.x=3;
        auto bare=rewardPlayer(105);bare.race=1;bare.classId=1;bare.level=60;bare.health=bare.maxHealth=5000;bare.x=3;bare.y=1;
        auto behind=rewardPlayer(106);behind.race=1;behind.classId=1;behind.level=60;behind.health=behind.maxHealth=5000;behind.inventory={{45061,1}};behind.x=-3;
        for(auto* x:{&u,&front,&behind})x->equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]=45061;
        const std::vector<LocalRealmPlayer*> all{&u,&front,&bare,&behind};
        g.tick(0,all);
        std::string msg;
        const auto stacks=[&](const LocalRealmPlayer& x)->unsigned{for(const auto& a:x.statAuras)if(a.spellId==kLocalBonked&&a.remainingMs)return a.stacks;return 0u;};
        const auto swords=[](const LocalRealmPlayer& x){uint32_t k=0;for(const auto& st:x.inventory)if(st.itemId==45061)k+=st.count;return k;};
        const auto stunned=[&](const LocalRealmPlayer& x){for(const auto& a:x.statAuras)if(a.spellId==kLocalFoamSwordAttack&&a.remainingMs)return true;return false;};
        for(unsigned bonk=1;bonk<=3;++bonk) {
            u.cooldowns.clear();u.categoryCooldowns.clear();u.globalCooldownMs=0;
            if(!g.execute(u,{LocalAction::UseItem,0,45061},all,msg)){std::cerr<<"foam sword: "<<msg<<"\n";std::abort();}
            assert(!stunned(bare)&&!stunned(behind)&&!stunned(u)&&!stacks(bare)&&!stacks(behind)&&!stacks(u));
            if(bonk<3)assert(stunned(front)&&stacks(front)==bonk&&swords(front)==1);
            else assert(!stacks(front)&&!swords(front)&&!front.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)]);
            for(int i=0;i<12;++i)g.tick(.25f,all); // the stun's 1 s and the 2.5 s item cooldown
        }
    }
    std::cout<<"PASS Foam Sword Attack - the cone's sword holders stunned and bonked, the third bonk takes the sword\n";
    // the unit hits - Unbanish Azaloth 37834 (Azaloth 21506's SPELLHIT) and the Exorcism Feather 38606 (at a Raven's Wood
    // Leafbeard 21326; the Koi-Koi Spirit 22226 5 yd at the user's front right for 3 min). Another creature is refused (the conditions).
    {
        const auto* unban=find(37834);const auto* feather=find(38606);
        assert(unban&&unban->unsupportedReason.empty()&&unban->itemScript==kLocalItemScriptUnitHit&&localItemOnUseShape(*unban));
        assert(feather&&feather->unsupportedReason.empty()&&feather->itemScript==kLocalItemScriptUnitHit&&feather->durationMs==180000&&localItemOnUseShape(*feather));
        auto c=rewardContent();for(const auto* d:{unban,feather})c->spells.push_back(*d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto& [id,name]:{std::pair<uint32_t,const char*>{21326,"Raven's Wood Leafbeard"},{22226,"Koi-Koi Spirit"},{21506,"Azaloth"}}){
            auto def=c->npcs[0];def.id=id;def.name=name;def.loot.clear();c->npcs.push_back(def);}
        std::sort(c->npcs.begin(),c->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto& [id,name]:{std::pair<uint32_t,const char*>{30811,"Scroll of Demonic Unbanishing"},{31518,"Exorcism Feather"}}){LocalItemDefinition it;it.id=id;it.name=name;it.stack=5;c->items.push_back(it);}
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c);
        auto u=rewardPlayer(107);u.race=1;u.classId=1;u.level=70;u.health=u.maxHealth=5000;u.inventory={{30811,1},{31518,2}};u.orientation=0;
        auto other=rewardNpc(0xf1300000000000a1ULL);other.health=other.maxHealth=100;other.x=5;
        auto beard=rewardNpc(0xf1300000000000a2ULL);beard.entry=21326;beard.health=beard.maxHealth=100;beard.x=6;
        const std::vector<LocalRealmPlayer*> all{&u};
        g.tick(0,all);g.setRemoteNpcs({other,beard});
        std::string msg;
        assert(!g.execute(u,{LocalAction::UseItem,other.guid,31518},all,msg)&&msg=="Invalid target");
        assert(!g.execute(u,{LocalAction::UseItem,other.guid,30811},all,msg)&&msg=="Invalid target");
        if(!g.execute(u,{LocalAction::UseItem,beard.guid,31518},all,msg)){std::cerr<<"exorcism feather: "<<msg<<"\n";std::abort();}
        for(int i=0;i<40&&u.castingSpellId;++i)g.tick(.1f,all); // its cast
        const LocalRealmNpc* spirit=nullptr;for(const auto& n:g.npcs())if(n.entry==22226&&!n.dead)spirit=&n;
        assert(spirit&&std::abs(spirit->x-5.f*std::cos(-0.78539816f))<.05f&&std::abs(spirit->y-5.f*std::sin(-0.78539816f))<.05f);
        for(int i=0;i<181*4;++i)g.tick(.25f,all);
        bool gone=true;for(const auto& n:g.npcs())if(n.entry==22226&&!n.dead&&!n.npcDespawned&&!n.npcUnsummoned)gone=false;
        assert(gone);
    }
    std::cout<<"PASS Unbanish Azaloth and the Exorcism Feather - their creatures alone, the Koi-Koi Spirit at the front right for 3 min\n";
    // Plague Spray 43381 at a Plagued Dragonflayer Tribesman 23564: its endless +20 % scale on the creature; elsewhere refused.
    {
        const auto* spray=find(43381);
        assert(spray&&spray->unsupportedReason.empty()&&spray->itemScript==kLocalItemScriptUnitHit&&spray->indefiniteDuration&&localItemOnUseShape(*spray));
        auto c=rewardContent();c->spells.push_back(*spray);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {auto def=c->npcs[0];def.id=23564;def.name="Plagued Dragonflayer Tribesman";def.loot.clear();c->npcs.push_back(def);}
        std::sort(c->npcs.begin(),c->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {LocalItemDefinition it;it.id=33621;it.name="Plague Spray";it.stack=1;c->items.push_back(it);}
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c);
        auto u=rewardPlayer(108);u.race=1;u.classId=1;u.level=70;u.health=u.maxHealth=5000;u.inventory={{33621,1}};
        auto other=rewardNpc(0xf1300000000000a3ULL);other.health=other.maxHealth=100;other.x=5;
        auto vrykul=rewardNpc(0xf1300000000000a4ULL);vrykul.entry=23564;vrykul.health=vrykul.maxHealth=100;vrykul.x=6;
        const std::vector<LocalRealmPlayer*> all{&u};
        g.tick(0,all);g.setRemoteNpcs({other,vrykul});
        std::string msg;
        assert(!g.execute(u,{LocalAction::UseItem,other.guid,33621},all,msg)&&msg=="Invalid target");
        if(!g.execute(u,{LocalAction::UseItem,vrykul.guid,33621},all,msg)){std::cerr<<"plague spray: "<<msg<<"\n";std::abort();}
        for(int i=0;i<40&&u.castingSpellId;++i)g.tick(.1f,all); // its cast
        for(const auto& n:g.npcs())if(n.guid==vrykul.guid)assert(std::abs(localNpcShownScale(n)-1.2f)<1e-4f);
    }
    std::cout<<"PASS Plague Spray - the plagued Vrykul alone, +20 % scale\n";
    // Freya's Ward 51845 (38657): its channel holds the ward on the user for 5 s, a move ends it; Sevenfold Retribution 51856
    // (spell_q12611_deathbolt's reflection at Thalgran Blightbringer) decoded beside it.
    {
        const auto* ward=find(kLocalFreyasWard);const auto* retribution=find(kLocalSevenfoldRetribution);
        assert(ward&&ward->unsupportedReason.empty()&&ward->inertChannel&&ward->inertUnitAura==1&&ward->durationMs==5000&&(ward->channelInterruptFlags&8u)&&localItemOnUseShape(*ward));
        assert(retribution&&retribution->unsupportedReason.empty()&&retribution->damage==66500&&retribution->triggeredOnly);
        auto c=rewardContent();for(const auto* d:{ward,retribution})c->spells.push_back(*d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {LocalItemDefinition it;it.id=38657;it.name="Freya's Ward";it.stack=1;c->items.push_back(it);}
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c);
        auto u=rewardPlayer(109);u.race=1;u.classId=1;u.level=76;u.health=u.maxHealth=5000;u.inventory={{38657,1}};u.mapId=571;
        const std::vector<LocalRealmPlayer*> all{&u};
        g.tick(0,all);
        std::string msg;
        const auto warded=[&]{for(const auto& a:u.statAuras)if(a.spellId==kLocalFreyasWard&&a.remainingMs)return true;return u.castChanneling&&u.castingSpellId==kLocalFreyasWard;};
        if(!g.execute(u,{LocalAction::UseItem,0,38657},all,msg)){std::cerr<<"freya's ward: "<<msg<<"\n";std::abort();}
        g.tick(.5f,all);assert(warded());
        for(int i=0;i<22;++i)g.tick(.25f,all);
        assert(!warded()); // its 5 s are over
    }
    std::cout<<"PASS Freya's Ward - the channelled ward for 5 s\n";
    // To Infinity And Above 37896 (the X-52 Rocket Helmet 30847): the user knocked straight up (58), the fire zone at her spot
    // and 17 % of her maximum health a second for its 3 s.
    {
        const auto* helmet=find(37896);
        assert(helmet&&helmet->unsupportedReason.empty()&&helmet->itemScript==kLocalItemScriptRocketHelmet&&std::abs(helmet->itemSelfKnockbackZ-58.f)<1e-3f&&
               helmet->groundAura==1&&helmet->groundRadius==10.f&&helmet->itemSelfDotMaxHealthPct==17&&helmet->itemSelfDotIntervalMs==1000&&helmet->durationMs==3000&&
               localItemOnUseShape(*helmet));
        auto c=rewardContent();c->spells.push_back(*helmet);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {LocalItemDefinition it;it.id=30847;it.name="X-52 Rocket Helmet";it.inventoryType=1;it.stack=1;c->items.push_back(it);}
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalGameplay g;g.useContent(c);
        auto u=rewardPlayer(110);u.race=1;u.classId=1;u.level=70;u.health=u.maxHealth=10000;u.inventory={{30847,1}};
        u.equipment[localEquipmentIndex(LocalEquipmentSlot::Head)]=30847;
        const std::vector<LocalRealmPlayer*> all{&u};
        g.tick(0,all);
        std::string msg;const auto knock=u.knockbackSequence;
        if(!g.execute(u,{LocalAction::UseItem,0,30847},all,msg)){std::cerr<<"rocket helmet: "<<msg<<"\n";std::abort();}
        assert(u.knockbackSequence!=knock&&std::abs(u.knockbackSpeedZ-58.f)<1e-3f);
        for(int i=0;i<14;++i)g.tick(.25f,all);
        assert(u.health<=10000-3*1700+10&&u.health>=10000-3*1700-10); // three ticks of 17 %
    }
    std::cout<<"PASS To Infinity And Above - up 58, the fire zone, three ticks of 17 % of her health\n";
    std::cout<<"ALL ITEM CHANCE ON HIT TESTS PASSED\n";
}
