// 3.69 the mage's Teleport spells: SPELL_EFFECT_TELEPORT_UNITS at the caster
// to TARGET_DEST_DB (Spell::SelectImplicitCasterDestTargets reads the effect's
// spell_target_position row and keeps its map for a TELEPORT_UNITS spell), a
// SCRIPT_EFFECT without a handler beside it, one Rune of Teleportation, a
// 10 s cast refused in combat at the start and at completion
// (SPELL_ATTR0_NOT_IN_COMBAT_ONLY_PEACEFUL). Spell::EffectTeleportUnits calls
// Player::TeleportTo to another map, else Unit::NearTeleportTo; another map or
// more than 100 yd removes the AURA_INTERRUPT_FLAG_TELEPORTED auras, another
// map the CHANGE_MAP ones.
#include "local_group_rewards_fixture.hpp"
#include "game/local_class_pools.hpp"
#include "game/local_spell_import.hpp"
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
constexpr uint32_t kRune=17031;
struct Destination { uint32_t spell, map; float x, y, z, o; uint32_t level; };
// AzerothCore spell_target_position (effect 0) and Spell.dbc SpellLevel.
constexpr Destination kTeleports[]={
    {3561,0,-9003.46f,870.031f,29.6206f,5.28f,20},      // Stormwind
    {3562,0,-4613.62f,-915.38f,501.062f,3.88f,20},      // Ironforge
    {3563,0,1773.47f,61.121f,-46.3207f,0.54f,20},       // Undercity
    {3565,1,9660.81f,2513.64f,1331.66f,3.06f,30},       // Darnassus
    {3566,1,-964.98f,283.433f,111.187f,3.02f,30},       // Thunder Bluff
    {3567,1,1469.85f,-4221.52f,58.9939f,5.98f,20},      // Orgrimmar
    {32271,530,-4029.93f,-11572.2f,-138.296f,2.43f,20}, // Exodar
    {32272,530,9998.49f,-7106.78f,47.7055f,2.44f,20},   // Silvermoon
    {33690,530,-1800.75f,5408.09f,-12.4274f,2.81f,60},  // Shattrath (Alliance)
    {35715,530,-1904.76f,5443.43f,-12.4272f,5.96f,60},  // Shattrath (Horde)
    {49358,0,-10442.f,-3291.46f,20.179f,1.30292f,35},   // Stonard
    {49359,1,-3730.72f,-4422.21f,30.4836f,0.810732f,35},// Theramore
    {53140,571,5807.75f,588.347f,661.505f,1.663f,71},   // Dalaran
};
// Two aura spells of this test (copies of Arcane Intellect): one ends at a
// teleport (AURA_INTERRUPT_FLAG_TELEPORTED), one at a map change (CHANGE_MAP).
constexpr uint32_t kTeleportedAura=900001,kChangeMapAura=900002;

struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;LocalRealmPlayer p=rewardPlayer(1);std::string message;
    Fixture(const std::vector<LocalSpellDefinition>& spells) {
        LocalItemDefinition rune;rune.id=kRune;rune.name="Rune of Teleportation";rune.stack=20;c->items.push_back(rune);
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto& d:spells)c->spells.push_back(d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        game.useContent(c);
        p.classId=8;p.race=1;p.level=80;p.resourceType=LocalResourceType::Mana;
        const auto pools=localResourcePools(p,*c);p.maxHealth=p.health=pools.health;p.maxMana=p.mana=std::max<uint32_t>(pools.mana,100000);
        p.knownSpells.clear();for(const auto& d:spells)p.knownSpells.push_back(d.id);
        p.inventory.clear();p.equipment.fill(0);
        // Goldshire (Elwynn Forest, map 0), far from every destination.
        p.mapId=0;p.x=-9464.f;p.y=62.f;p.z=56.f;p.orientation=1.f;
        game.setRemoteNpcs({});
    }
    bool cast(uint32_t id) {
        p.globalCooldownMs=0;p.cooldowns.clear();p.categoryCooldowns.clear();p.mana=p.maxMana;
        return game.execute(p,{LocalAction::CastSpell,p.guid,id},{&p},message);
    }
    void mustCast(uint32_t id){if(!cast(id)){std::cerr<<"cast "<<id<<": "<<message<<"\n";std::abort();}}
    void advance(unsigned ms){while(ms){const auto step=std::min(ms,250u);game.tick(step/1000.f,{&p});ms-=step;}}
    uint32_t runes()const{uint32_t n=0;for(const auto& s:p.inventory)if(s.itemId==kRune)n+=s.count;return n;}
    bool at(const Destination& to)const{return p.mapId==to.map&&!p.instanceId&&p.x==to.x&&p.y==to.y&&p.z==to.z&&p.orientation==to.o;}
    bool holds(uint32_t id)const{return std::any_of(p.statAuras.begin(),p.statAuras.end(),[&](const auto& a){return a.spellId==id;});}
};
}

int main(int argc,char** argv) {
    assert(argc==2);
    std::map<std::string,pipeline::DBCFile> tables;
    for(const auto* name:{"Spell","SpellRange","SpellCastTimes","SpellDuration","SpellIcon","SkillLineAbility","SkillLine","Talent","TalentTab","SpellRuneCost","SpellRadius"}) {
        std::ifstream file(std::filesystem::path(argv[1])/(std::string(name)+".dbc"),std::ios::binary);
        std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file),{}};assert(tables[name].load(bytes));
    }
    auto t=[&](const char* name){return &tables.at(name);};
    auto imported=importClientStarterSpells(t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),
        t("SpellIcon"),t("SkillLineAbility"),t("SkillLine"),t("Talent"),t("SpellRuneCost"),t("SpellRadius"));
    game::detail::importClientTalents(imported,t("Talent"),t("TalentTab"),t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),
        t("SpellIcon"),t("SpellRuneCost"),t("SpellRadius"));
    game::detail::retireUnreachablePassives(imported);
    const auto find=[&](uint32_t id)->const LocalSpellDefinition*{for(const auto& d:imported.spells)if(d.id==id&&!d.npcOnly)return &d;return nullptr;};
    const auto admitted=[&](uint32_t id)->const LocalSpellDefinition&{
        const auto* d=find(id);
        if(!d||!d->unsupportedReason.empty()){std::cerr<<id<<": "<<(d?d->unsupportedReason:"absent")<<"\n";std::abort();}
        return *d;
    };
    const auto refused=[&](uint32_t id){
        if(const auto* d=find(id))return d->unsupportedReason;
        for(const auto& r:imported.audit)if(r.id==id)return r.status;
        return std::string("absent");};
    std::cout<<std::unitbuf;
    // --- the decoder -------------------------------------------------------------------------------
    {
        for(const auto& to:kTeleports) {
            const auto& d=admitted(to.spell);
            assert(d.casterTeleport&&d.casterTeleportMap==to.map&&d.casterTeleportX==to.x&&d.casterTeleportY==to.y&&
                   d.casterTeleportZ==to.z&&d.casterTeleportO==to.o);
            assert(d.reagentItems[0]==kRune&&d.reagentCounts[0]==1&&
                   std::all_of(d.reagentItems.begin()+1,d.reagentItems.end(),[](uint32_t id){return !id;}));
            assert(d.castTimeMs==10000&&d.sourceNotInCombat&&d.spellLevel==to.level);
            assert(!d.damage&&!d.heal&&!d.periodicDamage&&!d.createItemId&&!localHasTimedAura(d));
        }
        // Astral Recall's TELEPORT_UNITS goes to TARGET_DEST_HOME (the homebind),
        // the portals open a TRANS_DOOR object: neither is this shape.
        // 4.1869: this expectation was stale since 4.45 (portals: TRANS_DOOR of a SPELLCASTER
        // template) and 4.48 (Astral Recall: TARGET_DEST_HOME) - both are admitted with their
        // own shape, never as a fixed spell_target_position teleport.
        {
            const auto& recall=admitted(556);
            assert(recall.casterTeleportHome&&!recall.casterTeleport);
            for(const uint32_t portal:{10059u,11417u}) {
                const auto& d=admitted(portal);
                assert(d.portalObjectEntry&&!d.casterTeleport&&!d.casterTeleportHome);
            }
        }
        std::cout<<"PASS decoder: the 13 Teleport spells carry their spell_target_position rows (maps 0, 1, 530, 571), "
                   "one Rune of Teleportation, a 10 s cast, not in combat; Astral Recall goes home and the portals place their object\n";
    }
    // 4.1864 / 4.1869 the items' caster teleports: their spell_target_position rows, imported as item spells of the
    // localItemTeleportShape (the Orb of Returning; the Kirin Tor rings, the Argent Crusader's Tabard and Recall are worn
    // or a Rune of Recall - local_item_use_spells.hpp `equipped`).
    {
        struct ItemTeleport{uint32_t spell,map;float x,y;};
        static const ItemTeleport kItemTeleports[]={{31613,530,-3288.9f,-12923.5f},{54406,571,5807.75f,588.347f},
            {66238,571,8480.06f,1092.54f},{22563,30,-1345.82f,-289.861f},{22564,30,665.02f,-27.7919f}};
        for(const auto& it:kItemTeleports) {
            const auto& d=admitted(it.spell);
            assert(d.itemSpell&&localItemTeleportShape(d)&&d.casterTeleportMap==it.map&&d.casterTeleportX==it.x&&d.casterTeleportY==it.y);
        }
        const auto* ring=localItemUseSpell(40585);const auto* rune=localItemUseSpell(18149);
        assert(ring&&ring->spell==54406&&ring->equipped&&!ring->charges&&rune&&rune->spell==22563&&!rune->equipped&&rune->charges==-20);
        assert(!localItemUseSpell(50287)); // Boots of the Bay: a 24 h cooldown past the realm's hour
        std::cout<<"PASS items: 5 item teleports decode with their destinations; the rings are worn uses, the rune a charged one\n";
    }
    const auto stormwind=kTeleports[0],orgrimmar=kTeleports[5],dalaran=kTeleports[12];
    // --- the cast --------------------------------------------------------------------------------
    {
        Fixture f({admitted(3561)});
        assert(!f.cast(3561)&&f.message=="Missing reagent: Rune of Teleportation");
        f.p.inventory.push_back({kRune,2});
        const auto revision=f.p.positionRevision;
        f.mustCast(3561);
        assert(f.p.castingSpellId==3561&&f.runes()==2);
        f.advance(9750);
        assert(f.p.castingSpellId==3561&&f.p.mapId==0&&f.p.x==-9464.f&&f.runes()==2);
        f.advance(250);
        assert(!f.p.castingSpellId&&f.at(stormwind)&&f.runes()==1&&f.p.positionRevision>revision);
        std::cout<<"PASS cast: no rune, no cast; after 10 s the mage stands at Stormwind (-9003.46 870.031 29.6206, facing 5.28) "
                   "and one rune is gone\n";
    }
    // --- another map: the far teleport ----------------------------------------------------------
    {
        auto teleported=admitted(1459),changeMap=admitted(1459);
        teleported.id=teleported.firstRankSpell=kTeleportedAura;teleported.auraInterruptFlags=0x00400000u;
        changeMap.id=changeMap.firstRankSpell=kChangeMapAura;changeMap.auraInterruptFlags=0x00080000u;
        Fixture f({admitted(1459),teleported,changeMap,admitted(3567),admitted(53140)});
        f.p.inventory.push_back({kRune,5});
        // Arcane Intellect as cast, the two copies as held.
        f.mustCast(1459);
        f.p.statAuras.push_back({kTeleportedAura,600000,0,0,f.p.guid});
        f.p.statAuras.push_back({kChangeMapAura,600000,0,0,f.p.guid});
        f.mustCast(3567);f.advance(10000);
        assert(f.at(orgrimmar)&&f.holds(1459)&&!f.holds(kTeleportedAura)&&!f.holds(kChangeMapAura));
        assert(std::all_of(f.p.statAuras.begin(),f.p.statAuras.end(),[](const auto& a){return a.mapId==1&&!a.instanceId;}));
        // From inside an instance: out of it, and its entrance forgotten.
        f.p.mapId=36;f.p.instanceId=7;f.p.hasInstanceReturn=true;f.p.returnMapId=0;f.p.returnX=-11208.f;f.p.returnY=1672.f;f.p.returnZ=24.f;
        for(auto& a:f.p.statAuras){a.mapId=36;a.instanceId=7;}
        f.mustCast(53140);f.advance(10000);
        assert(f.at(dalaran)&&!f.p.hasInstanceReturn&&f.holds(1459)&&f.runes()==3);
        std::cout<<"PASS far teleport: Kalimdor's Orgrimmar from Elwynn keeps Arcane Intellect (moved to map 1) and drops the "
                   "TELEPORTED and CHANGE_MAP auras; Dalaran from the Deadmines leaves its entrance behind\n";
    }
    // --- the same map: the near teleport --------------------------------------------------------
    {
        auto teleported=admitted(1459),changeMap=admitted(1459);
        teleported.id=teleported.firstRankSpell=kTeleportedAura;teleported.auraInterruptFlags=0x00400000u;
        changeMap.id=changeMap.firstRankSpell=kChangeMapAura;changeMap.auraInterruptFlags=0x00080000u;
        Fixture f({teleported,changeMap,admitted(3561)});
        f.p.inventory.push_back({kRune,5});
        const auto hold=[&]{f.p.statAuras={{kTeleportedAura,600000,0,0,f.p.guid},{kChangeMapAura,600000,0,0,f.p.guid}};};
        // 101 yd from the destination less the 1.5 yd object size is within
        // WorldObject::GetDistance2d's 100: both kept.
        hold();f.p.x=stormwind.x+101.f;f.p.y=stormwind.y;
        f.mustCast(3561);f.advance(10000);
        assert(f.at(stormwind)&&f.holds(kTeleportedAura)&&f.holds(kChangeMapAura));
        // 102 yd: past it, the TELEPORTED aura ends; the map did not change.
        hold();f.p.x=stormwind.x+102.f;f.p.y=stormwind.y;
        f.mustCast(3561);f.advance(10000);
        assert(f.at(stormwind)&&!f.holds(kTeleportedAura)&&f.holds(kChangeMapAura));
        assert(f.runes()==3);
        std::cout<<"PASS near teleport: 101 yd away keeps the TELEPORTED aura, 102 yd drops it (100 yd past the object size), "
                   "the CHANGE_MAP aura stays on the same map\n";
    }
    // --- combat ----------------------------------------------------------------------------------
    {
        Fixture f({admitted(3561)});
        f.p.inventory.push_back({kRune,2});
        auto npc=rewardNpc(10);npc.x=f.p.x+3.f;npc.y=f.p.y;npc.z=f.p.z;npc.mapId=0;npc.health=npc.maxHealth=100000;
        f.game.setRemoteNpcs({npc});
        f.p.attackTarget=npc.guid;
        assert(!f.cast(3561)&&f.message=="You can't do that while in combat");
        f.p.attackTarget=0;
        f.mustCast(3561);f.advance(5000);
        f.p.attackTarget=npc.guid;f.advance(5000);
        assert(!f.p.castingSpellId&&f.p.castStatus==LocalCastStatus::Failed&&f.p.mapId==0&&f.p.x!=stormwind.x&&f.runes()==2);
        std::cout<<"PASS combat: refused in combat at the start and at completion (Spell::cast re-runs CheckCast), the rune kept\n";
    }
    // --- 4.1869 a worn item's on-use teleport (a Kirin Tor ring: Teleport to Dalaran 54406) -----------------------
    {
        Fixture f({admitted(54406)});
        f.p.knownSpells.clear();
        const auto use=[&]{f.p.globalCooldownMs=0;return f.game.execute(f.p,{LocalAction::UseItem,0,40585},{&f.p},f.message);};
        f.p.inventory.push_back({40585,1});
        assert(!use()&&f.message=="You must equip that item to use it");
        f.p.inventory.clear();f.p.equipment[10]=40585;
        assert(use()&&f.p.castingSpellId==54406);
        f.advance(10000);
        assert(!f.p.castingSpellId&&f.p.mapId==571&&f.p.x==5807.75f&&f.p.y==588.347f);
        assert(!use()&&f.message=="Item is not ready yet");
        // Unequipped during the cast: Spell::TakeCastItem finds no item, the cast fails where it stood.
        f.p.cooldowns.clear();f.p.categoryCooldowns.clear();f.p.mapId=0;f.p.x=-9464.f;f.p.y=62.f;f.p.z=56.f;
        assert(use()&&f.p.castingSpellId==54406);
        f.p.equipment[10]=0;f.advance(10000);
        assert(!f.p.castingSpellId&&f.p.mapId==0&&f.p.x==-9464.f);
        std::cout<<"PASS worn item: the ring in the bags is refused, worn it teleports to Dalaran after 10 s, then waits out its "
                   "cooldown; taken off mid-cast the cast fails\n";
    }
    std::cout<<"ALL MAGE TELEPORT TESTS PASSED\n";
}
