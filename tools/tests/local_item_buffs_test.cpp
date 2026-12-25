// 3.71 the consumables' on-use spells, part 2: elixirs, flasks and scrolls.
// Player::CastItemUseSpell casts the item's timed aura spell: an elixir's or a
// flask's on the user, a scroll's (TARGET_UNIT_TARGET_ALLY) on the friendly
// character the packet names. Player::AddSpellAndCategoryCooldowns reads the
// item's SpellCategory 79 / SpellCategoryCooldown 3000 of the elixirs and
// flasks, a scroll's SpellCooldown 1000. spell_group 1 (Battle Elixirs) and 2
// (Guardian Elixirs) are SPELL_GROUP_STACK_RULE_EXCLUSIVE, a flask is in
// both; 1087 (the scrolls) is exclusive too. Spell::prepare scales a scroll on
// another character (SpellInfo::GetAuraRankForLevel). A flask has
// SPELL_ATTR3_ALLOW_AURA_WHILE_DEAD: Unit::RemoveAllAurasOnDeath keeps it.
// An aura that needs its owner seated (the drinks) is not admitted.
#include "local_group_rewards_fixture.hpp"
#include "game/local_class_pools.hpp"
#include "game/local_cooldowns.hpp"
#include "game/local_item_use_spells.hpp"
#include "game/local_item_enchant.hpp"
#include "game/local_melee.hpp"
#include "game/local_spell_import.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace wowee;
using namespace wowee::game;

namespace {
constexpr uint32_t kLionsStrength=2454,kMinorDefense=5997,kGiants=9206,kTitans=13510,kMightyRestoration=22853,
    kScrollStrength=954,kScrollStrength2=2289,kScrollAgility=3012,kHeroes=22837;
struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;LocalRealmPlayer p=rewardPlayer(1),q=rewardPlayer(2);std::string message;
    Fixture(const std::vector<LocalSpellDefinition>& spells) {
        c->items.clear();
        for(const auto id:{kLionsStrength,kMinorDefense,kGiants,kTitans,kMightyRestoration,kScrollStrength,kScrollStrength2,kScrollAgility,kHeroes}) {
            LocalItemDefinition item;item.id=id;item.name="Item "+std::to_string(id);item.stack=20;c->items.push_back(item);
        }
        for(const auto& d:spells)c->spells.push_back(d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        game.useContent(c);
        setup(p,80);setup(q,80);q.x=5;
        game.setRemoteNpcs({});
    }
    void setup(LocalRealmPlayer& x,uint8_t level) {
        x.classId=8;x.race=1;x.level=level;x.resourceType=LocalResourceType::Mana;
        const auto pools=localResourcePools(x,*c);x.maxHealth=x.health=pools.health;x.maxMana=x.mana=pools.mana;
        x.knownSpells.clear();x.inventory.clear();x.equipment.fill(0);
    }
    bool use(uint32_t item,uint64_t target=0){return game.execute(p,{LocalAction::UseItem,target,item},{&p,&q},message);}
    void mustUse(uint32_t item,uint64_t target=0){if(!use(item,target)){std::cerr<<"use "<<item<<": "<<message<<"\n";std::abort();}}
    void advance(unsigned ms){while(ms){const auto step=std::min(ms,250u);game.tick(step/1000.f,{&p,&q});ms-=step;}}
    uint32_t count(uint32_t id)const{uint32_t n=0;for(const auto& s:p.inventory)if(s.itemId==id)n+=s.count;return n;}
    std::array<int32_t,5> stats(const LocalRealmPlayer& x){return localMeleeStats(x,*c).attributes;}
    static const LocalStatAura* aura(const LocalRealmPlayer& x,uint32_t spell) {
        const auto it=std::find_if(x.statAuras.begin(),x.statAuras.end(),[&](const auto& a){return a.spellId==spell;});
        return it==x.statAuras.end()?nullptr:&*it;
    }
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
        if(!d||!d->unsupportedReason.empty()){
            std::string why=d?d->unsupportedReason:"absent";
            for(const auto& r:imported.itemAudit)if(r.id==id)why=r.status;
            std::cerr<<id<<": "<<why<<"\n";std::abort();}
        return *d;
    };
    std::cout<<std::unitbuf;
    // --- the decoder -----------------------------------------------------------------------------
    {
        size_t buffs=0,potions=0,rests=0,allies=0,persistent=0,items=0;
        // (3.72: food and drink besides, and the Well Fed auras their food
        // triggers - triggered only, not counted as on-use spells.)
        for(const auto& d:imported.spells)if(d.itemSpell&&!d.triggeredOnly) {
            if(localItemBuffShape(d)){++buffs;allies+=!d.buffSelfOnly;persistent+=d.deathPersistent;}
            else if(localItemPotionShape(d))++potions;
            else if(localItemRestShape(d))++rests;
            else if(localItemTriggerShape(d))++rests; // 3.73 a conjured food and drink's triggers
            else if(localItemPoisonShape(d))++rests; // 4.72 a rogue poison's enchantment
        }
        for(const auto& row:kLocalItemUseSpells)if(const auto* d=find(row.spell);d&&d->itemSpell&&!d->triggeredOnly)++items;
        // 4.1875 the importer admits on-use shapes beyond these five since 4.141 (a drink of INEBRIATE),
        // 4.153 (an object), 4.155 (bandages), 4.215 (dispels), 4.246/4.247 (hostile spells, ally heals),
        // enchantments, creates, recalls, 4.1864 teleports and more (localItemOnUseShape). The old
        // buffs+potions+rests sum therefore no longer covers every admitted spell: every non-triggered
        // item spell must be one admitted on-use spell under the importer's own rule, and the counts agree.
        size_t onUse=0;
        for(const auto& d:imported.spells)if(d.itemSpell&&!d.triggeredOnly){
            if(!localItemOnUseShape(d)){std::cerr<<d.id<<": admitted outside every on-use shape\n";std::abort();}
            ++onUse;
        }
        assert(onUse==imported.itemSpellsImported);
        assert(buffs+potions+rests<=imported.itemSpellsImported);
        // Elixir of Lion's Strength: MOD_STAT strength 4 for an hour; its
        // EffectTriggerSpell names the recipe (2329), which the aura never reads.
        const auto& lion=admitted(2367);
        assert(lion.itemSpell&&lion.buffStats[0]==4&&lion.durationMs==3600000&&lion.buffSelfOnly&&lion.spellFamily==13&&!lion.deathPersistent);
        const auto& defense=admitted(673);assert(defense.buffArmor==50&&defense.durationMs==3600000);
        const auto& titans=admitted(17626);assert(titans.buffHealth==400&&titans.deathPersistent);
        const auto& restoration=admitted(28519);assert(restoration.manaPer5==31&&restoration.deathPersistent);
        const auto& scroll=admitted(8118);assert(scroll.buffStats[0]==3&&!scroll.buffSelfOnly&&scroll.durationMs==1800000&&scroll.range==30);
        const auto& heroes=admitted(28506);assert(heroes.buffStats[0]==70&&heroes.buffHealth==700&&heroes.durationMs==15000);
        // Drink (29007): MOD_POWER_REGEN with AURA_INTERRUPT_FLAG_NOT_SEATED,
        // not a timed buff (3.72: food and drink, local_food_drink_test);
        // Fire Protection (7233): a timed absorb since 3.73 (local_item_triggers_test).
        assert(!localItemBuffShape(admitted(29007))&&!localItemBuffShape(admitted(433))&&localItemBuffShape(admitted(7233)));
        std::cout<<"PASS decoder: "<<buffs<<" timed item buffs ("<<allies<<" on an ally, "<<persistent<<" death-persistent) and "
                 <<potions<<" potions ("<<rests<<" food and drink besides) admitted for "<<items<<" of "<<std::size(kLocalItemUseSpells)<<" consumables; Lion's Strength "
                   "+4 strength for 1 h, Minor Defense +50 armor, Flask of the Titans +400 health, Scroll of Strength +3 on an ally; "
                   "Drink not a timed buff\n";
    }
    std::vector<LocalSpellDefinition> spells;
    for(const auto id:{2367u,673u,11405u,17626u,28519u,8118u,8119u,8115u,28506u})spells.push_back(admitted(id));
    // --- an elixir -------------------------------------------------------------------------------
    {
        Fixture f(spells);
        f.p.inventory={{kLionsStrength,2},{kMinorDefense,1}};
        const auto before=f.stats(f.p);const auto armor=localMeleeArmor(f.p,*f.c);
        f.mustUse(kLionsStrength);
        const auto* lion=Fixture::aura(f.p,2367);
        assert(lion&&lion->remainingMs==3600000&&f.stats(f.p)[0]==before[0]+4&&f.count(kLionsStrength)==1);
        // Item category 79 holds every elixir and flask for 3 s.
        assert(std::any_of(f.p.categoryCooldowns.begin(),f.p.categoryCooldowns.end(),[](const auto& a){
            return a.category==(79u|kLocalItemCategoryCooldownFlag)&&a.remainingMs==3000;}));
        assert(!f.use(kMinorDefense)&&f.message=="Item is not ready yet");
        f.advance(3000);f.mustUse(kMinorDefense);
        // A battle and a guardian elixir stack.
        assert(Fixture::aura(f.p,2367)&&Fixture::aura(f.p,673)&&localMeleeArmor(f.p,*f.c)==armor+50);
        f.advance(3000);f.mustUse(kLionsStrength);
        assert(Fixture::aura(f.p,2367)->remainingMs==3600000&&!f.count(kLionsStrength));
        f.advance(3600000);assert(!Fixture::aura(f.p,2367)&&!Fixture::aura(f.p,673)&&f.stats(f.p)[0]==before[0]);
        std::cout<<"PASS elixir: Lion's Strength +4 strength for 1 h, item category 79 for 3 s; Minor Defense +50 armor beside it; "
                   "a second one refreshes it\n";
    }
    // --- spell_group 1 / 2: battle and guardian elixirs, flasks ----------------------------------
    {
        Fixture f(spells);
        f.p.inventory={{kLionsStrength,1},{kMinorDefense,2},{kGiants,1},{kTitans,1}};
        f.mustUse(kLionsStrength);f.advance(3000);f.mustUse(kMinorDefense);f.advance(3000);
        const auto health=f.p.maxHealth;
        // Elixir of the Giants over Lion's Strength: both battle elixirs.
        f.mustUse(kGiants);assert(Fixture::aura(f.p,11405)&&!Fixture::aura(f.p,2367)&&Fixture::aura(f.p,673));
        // A flask is both: it takes the place of the two.
        f.advance(3000);f.mustUse(kTitans);
        assert(Fixture::aura(f.p,17626)&&!Fixture::aura(f.p,11405)&&!Fixture::aura(f.p,673)&&f.p.maxHealth==health+400);
        // A guardian elixir over the flask removes the flask.
        f.advance(3000);f.mustUse(kMinorDefense);
        assert(Fixture::aura(f.p,673)&&!Fixture::aura(f.p,17626)&&f.p.maxHealth==health);
        std::cout<<"PASS elixir groups: Giants replaces Lion's Strength (battle), keeps Minor Defense (guardian); Flask of the Titans "
                   "(+400 health) replaces both; a guardian elixir replaces the flask\n";
    }
    // --- a flask through death -------------------------------------------------------------------
    {
        Fixture f(spells);
        f.p.inventory={{kScrollStrength,1},{kMightyRestoration,1}};
        // (An elixir would replace the flask: a scroll is the other buff.)
        f.mustUse(kMightyRestoration);f.mustUse(kScrollStrength);
        f.p.mana=100;f.advance(5000);assert(f.p.mana>100);
        f.p.health=0;f.p.dead=true;f.p.mana=100;
        const auto left=Fixture::aura(f.p,28519)->remainingMs;
        f.advance(10000);
        // Unit::RemoveAllAurasOnDeath: the scroll goes, the flask stays and
        // runs down; the dead do not regenerate.
        const auto* flask=Fixture::aura(f.p,28519);
        assert(!Fixture::aura(f.p,8118)&&flask&&flask->remainingMs==left-10000&&f.p.mana==100);
        f.advance(left);assert(!Fixture::aura(f.p,28519));
        std::cout<<"PASS flask through death: Flask of Mighty Restoration stays and runs down while dead (no mana), "
                   "the scroll is removed\n";
    }
    // --- a scroll on an ally ---------------------------------------------------------------------
    {
        Fixture f(spells);
        f.p.inventory={{kScrollStrength,3},{kScrollAgility,1},{kScrollStrength2,1}};
        const auto before=f.stats(f.q);
        f.mustUse(kScrollStrength,f.q.guid);
        const auto* scroll=Fixture::aura(f.q,8118);
        assert(scroll&&scroll->casterGuid==f.p.guid&&scroll->remainingMs==1800000&&f.stats(f.q)[0]==before[0]+3&&!Fixture::aura(f.p,8118));
        // SpellCooldown 1000 on the scroll's spell.
        assert(!f.use(kScrollStrength,f.q.guid)&&f.message=="Item is not ready yet");
        f.advance(1000);
        // Out of the spell's 30 yd.
        f.q.x=40;assert(!f.use(kScrollStrength,f.q.guid)&&f.count(kScrollStrength)==2);f.q.x=5;
        // spell_group 1087: the scrolls are exclusive.
        f.mustUse(kScrollAgility,f.q.guid);assert(Fixture::aura(f.q,8115)&&!Fixture::aura(f.q,8118));
        // No target: the user.
        f.mustUse(kScrollStrength);assert(Fixture::aura(f.p,8118));
        // Scroll of Strength II (SpellLevel 25) on a level 10 character: rank I.
        f.q.level=10;f.mustUse(kScrollStrength2,f.q.guid);
        assert(Fixture::aura(f.q,8118)&&!Fixture::aura(f.q,8119)&&!Fixture::aura(f.q,8115));
        std::cout<<"PASS scroll: +3 strength on the ally for 30 min (its caster the user), 1 s cooldown, 30 yd, exclusive with the "
                   "other scrolls, the user without a target; Scroll of Strength II on a level 10 ally gives rank I\n";
    }
    // --- a potion's timed buff -------------------------------------------------------------------
    {
        Fixture f(spells);
        f.p.inventory={{kHeroes,1}};
        const auto before=f.stats(f.p);const auto health=f.p.maxHealth;
        f.mustUse(kHeroes);
        assert(f.stats(f.p)[0]==before[0]+70&&f.p.maxHealth==health+700&&!f.count(kHeroes));
        assert(std::any_of(f.p.categoryCooldowns.begin(),f.p.categoryCooldowns.end(),[](const auto& a){
            return a.category==(4u|kLocalItemCategoryCooldownFlag)&&a.remainingMs==60000;}));
        f.advance(15000);assert(!Fixture::aura(f.p,28506)&&f.stats(f.p)[0]==before[0]);
        std::cout<<"PASS Potion of Heroes: +70 strength and +700 health for 15 s, potion category 4 for 60 s\n";
    }
    // --- 4.1904 an unscripted SPELL_AURA_DUMMY at the explicit unit ---------------------------------
    {
        assert(admitted(71909).inertUnitAura==21&&admitted(44212).inertUnitAura==25&&admitted(74797).inertUnitAura==6&&
               admitted(60106).inertUnitAura==25);
        Fixture f({admitted(71909),admitted(44212),admitted(74797)});
        for(const uint32_t id:{34068u,50471u,54455u}){LocalItemDefinition item;item.id=id;item.name="Item "+std::to_string(id);item.stack=20;f.c->items.push_back(item);}
        std::sort(f.c->items.begin(),f.c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});f.game.useContent(f.c);
        f.p.inventory={{50471,1},{34068,1},{54455,2}};
        LocalRealmNpc n=rewardNpc();n.x=3;n.health=n.maxHealth=100000;n.attackTimer=1000000;f.game.setRemoteNpcs({n});
        const auto npcAura=[&](uint32_t spell)->const LocalNpcBuff*{
            for(const auto& m:f.game.npcs())if(m.guid==n.guid)for(const auto& b:m.npcBuffs)if(b.spellId==spell&&b.remainingMs)return &b;return nullptr;};
        // Heartbroken (TARGET_UNIT_TARGET_ALLY, 5 yd) on the friendly character: its aura for 60 s, its caster the user.
        f.mustUse(50471,f.q.guid);
        const auto* heart=Fixture::aura(f.q,71909);assert(heart&&heart->remainingMs<=60000&&heart->casterGuid==f.p.guid&&f.count(50471)==1); // the device keeps its charges (spellcharges 0)
        // Jack-o'-Lanterned! (TARGET_UNIT_TARGET_ANY) on the creature: an empty npcBuffs row for the hour.
        f.mustUse(34068,n.guid);
        const auto* lantern=npcAura(44212);assert(lantern&&lantern->durationMs==3600000&&lantern->casterGuid==f.p.guid&&!lantern->attackPower&&!lantern->damagePct);
        // Paint Bomb (TARGET_UNIT_TARGET_ENEMY, 1 s cast) takes no friendly character; at the creature it lands after the cast.
        assert(!f.use(54455,f.q.guid));
        f.mustUse(54455,n.guid);assert(!npcAura(74797));
        f.advance(1500);assert(npcAura(74797)&&npcAura(74797)->durationMs==900000&&f.count(54455)==1);
        std::cout<<"PASS inert unit auras: Heartbroken on the ally, Jack-o'-Lanterned! on the creature, Paint Bomb at an enemy only "
                   "and after its cast\n";
    }
    // --- 4.1904 the channelled inert aura: Dark Jade Focusing Lens (41367 -> 55346) -------------------------------------
    {
        const auto& lens=admitted(55346);assert(lens.inertChannel&&lens.inertUnitAura==25&&lens.durationMs==30000);
        Fixture f({lens});
        {LocalItemDefinition item;item.id=41367;item.name="Dark Jade Focusing Lens";item.stack=1;f.c->items.push_back(item);}
        std::sort(f.c->items.begin(),f.c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});f.game.useContent(f.c);
        f.p.inventory={{41367,1}};
        LocalRealmNpc n=rewardNpc();n.x=20;n.health=n.maxHealth=100000;n.attackTimer=1000000;f.game.setRemoteNpcs({n});
        const auto npcAura=[&]{for(const auto& m:f.game.npcs())if(m.guid==n.guid)for(const auto& b:m.npcBuffs)if(b.spellId==55346&&b.remainingMs)return true;return false;};
        f.mustUse(41367,n.guid);
        assert(f.p.castChanneling&&f.p.castingSpellId==55346&&f.p.castTarget==n.guid&&Fixture::aura(f.p,55346)&&npcAura());
        f.advance(10000);assert(f.p.castChanneling&&Fixture::aura(f.p,55346)&&npcAura());
        f.advance(21000);assert(!f.p.castChanneling&&!Fixture::aura(f.p,55346)&&!npcAura());
        std::cout<<"PASS inert channel: the lens's beam holds its aura on the user and the creature for the 30 s channel, then both go\n";
    }
    // --- 4.1906 TARGET_UNIT_MINIPET: Happy Pet Snack (43626 -> 59090) on the user's companion -------------------------
    {
        const auto& snack=admitted(59090);assert(snack.inertUnitAura==90&&snack.buffInertDummy);
        // The Bombay Cat's companion spell (10673) is the item's, not an imported ability: decoded here as the content loader does.
        std::map<std::string,pipeline::DBCFile> extra;
        {std::ifstream file(std::filesystem::path(argv[1])/"SummonProperties.dbc",std::ios::binary);
         std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file),{}};assert(extra["SummonProperties"].load(bytes));}
        game::detail::ClientSpellTables ct;ct.spells=t("Spell");ct.ranges=t("SpellRange");ct.casts=t("SpellCastTimes");ct.durations=t("SpellDuration");
        ct.radii=t("SpellRadius");ct.summons=&extra["SummonProperties"];ct.ready=true;
        ct.buildIndex(ct.spells,ct.spellIndex);ct.buildIndex(ct.ranges,ct.rangeIndex);ct.buildIndex(ct.casts,ct.castIndex);ct.buildIndex(ct.durations,ct.durationIndex);
        ct.buildIndex(ct.radii,ct.radiusIndex);ct.buildIndex(ct.summons,ct.summonIndex);
        LocalSpellDefinition cat;cat.id=10673;cat.clientSpell=true;cat.allowableClasses=0x5ffu;
        {const auto row=game::detail::ClientSpellTables::lookup(ct.spellIndex,10673);assert(row>=0&&game::detail::decodeClientSpell(ct,uint32_t(row),cat));}
        cat.castTimeMs=0;assert(cat.companionEntry==7385);
        Fixture f({snack,cat});
        {LocalItemDefinition item;item.id=43626;item.name="Happy Pet Snack";item.stack=20;f.c->items.push_back(item);}
        std::sort(f.c->items.begin(),f.c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {auto pet=f.c->npcs.front();pet.id=7385;pet.name="Bombay Cat";f.c->npcs.push_back(pet);}
        std::sort(f.c->npcs.begin(),f.c->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});f.game.useContent(f.c);
        f.p.inventory={{43626,2}};f.p.knownSpells.push_back(10673);
        assert(!f.use(43626)&&f.count(43626)==2); // no companion: the cast fails before the snack is eaten
        if(!f.game.execute(f.p,{LocalAction::CastSpell,f.p.guid,10673},{&f.p,&f.q},f.message)){std::cerr<<"cat: "<<f.message<<"\n";std::abort();}
        const auto companionAura=[&]{for(const auto& m:f.game.npcs())if(m.npcCompanion&&m.npcSummoner==f.p.guid)for(const auto& b:m.npcBuffs)if(b.spellId==59090&&b.remainingMs)return true;return false;};
        assert(!companionAura());
        f.mustUse(43626);assert(companionAura()&&f.count(43626)==1);
        std::cout<<"PASS minipet: Happy Pet Snack refused without a companion, then its aura on the user's Bombay Cat\n";
        // P13 Pet Biscuit 35223 (46168: MOD_SCALE +100 %) and Ethereal Mutagen 38291 (52009: TRANSFORM to 27998, model 25003)
        // on the same companion, endless.
        const auto& biscuit=admitted(46168);const auto& mutagen=admitted(52009);
        assert(biscuit.inertUnitAura==90&&biscuit.companionScalePct==100&&mutagen.inertUnitAura==90&&mutagen.companionTransformEntry==27998);
        Fixture g({biscuit,mutagen,cat});
        for(const uint32_t id:{35223u,38291u}){LocalItemDefinition item;item.id=id;item.name="Item "+std::to_string(id);item.stack=20;g.c->items.push_back(item);}
        std::sort(g.c->items.begin(),g.c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        {auto pet=g.c->npcs.front();pet.id=7385;pet.name="Bombay Cat";g.c->npcs.push_back(pet);}
        std::sort(g.c->npcs.begin(),g.c->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});g.game.useContent(g.c);
        g.p.inventory={{35223,1},{38291,1}};g.p.knownSpells.push_back(10673);
        assert(!g.use(35223)&&g.count(35223)==1);
        if(!g.game.execute(g.p,{LocalAction::CastSpell,g.p.guid,10673},{&g.p,&g.q},g.message)){std::cerr<<"cat: "<<g.message<<"\n";std::abort();}
        g.mustUse(35223);g.mustUse(38291);
        bool scaled=false,changed=false;
        for(const auto& m:g.game.npcs())if(m.npcCompanion&&m.npcSummoner==g.p.guid){scaled=m.npcScale==2.f;changed=m.displayId==25003;}
        assert(scaled&&changed&&!g.count(35223)&&!g.count(38291));
        std::cout<<"PASS minipet: Pet Biscuit doubles the companion's scale, Ethereal Mutagen gives it 27998's model\n";
    }
    // --- 4.1907 TARGET_DEST_DEST: an unscripted dummy at the ground point (Red Firework Rocket 5740 -> 47004) and a missile
    // of one (Throw Love Rocket 34258 -> 45153 -> 45152, 0.5 s cast) -----------------------------------------------------
    {
        const auto& red=admitted(47004);const auto& love=admitted(45153);
        assert(red.inertDestDummy&&red.inertDummyEffect&&love.inertDestDummy&&love.castTimeMs==500);
        Fixture f({red,love});
        for(const uint32_t id:{5740u,34258u}){LocalItemDefinition item;item.id=id;item.name="Item "+std::to_string(id);item.stack=20;f.c->items.push_back(item);}
        // The Love Rocket's item asks for Love is in the Air (holiday 423): its world event running.
        {LocalWorldEventSchedule love;love.id=8;love.name="Love is in the Air";love.clock=LocalWorldEventClock::Holiday;love.holidayId=423;love.holidayStage=1;
         f.c->worldEvents.push_back(love);}
        std::sort(f.c->items.begin(),f.c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});f.game.useContent(f.c);
        f.game.setActiveWorldEvents({8});
        f.p.inventory={{5740,2},{34258,1}};
        const auto at=[&](uint32_t item,float x){LocalRealmCommand c{LocalAction::UseItem,0,item};c.hasDest=true;c.destX=x;c.destY=0;c.destZ=0;
            return f.game.execute(f.p,c,{&f.p,&f.q},f.message);};
        const auto casts=[&](uint32_t spell){unsigned n=0;for(const auto& e:f.game.combatEvents())if(e.spell==spell&&e.kind==LocalCombatEventKind::SpellCast&&e.source==f.p.guid)++n;return n;};
        assert(!f.use(5740)&&f.count(5740)==2);      // no point: "Choose a location"
        assert(!at(5740,60.f)&&f.count(5740)==2);    // beyond the 40 yd range
        if(!at(5740,10.f)){std::cerr<<"red: "<<f.message<<"\n";std::abort();}
        assert(f.count(5740)==1&&casts(47004)==1);
        f.advance(1250); // the fireworks share item category 8 for 1 s
        if(!at(34258,10.f)){std::cerr<<"love: "<<f.message<<"\n";std::abort();}
        assert(f.count(34258)==1&&!casts(45153));f.advance(750);assert(!f.count(34258)&&casts(45153)==1);
        std::cout<<"PASS ground point: the fireworks need a point within 40 yd; the rocket lands after its 0.5 s cast\n";
    }
    // --- 4.1908 the weapon coatings: an EQUIP_SPELL AzerothCore cannot cast leaves the temporary enchantment inert ------
    {
        for(const uint32_t id:{45395u,45397u,55156u})assert(admitted(id).itemEnchantSpell);
        const auto* blessed=localItemEnchantSpell(45395);const auto* fel=localItemEnchantSpell(55156);
        assert(blessed&&blessed->enchant==3265&&!blessed->permanent&&blessed->durationMs==3600000&&fel&&fel->enchant==3613);
        const auto* inert=localItemEnchantment(3265);const auto* firestone=localItemEnchantment(3613);
        assert(inert&&!inert->type[0]&&!inert->type[1]&&!inert->type[2]&&firestone&&firestone->type[0]==189&&firestone->amount[0]==42&&firestone->arg[0]==1024u);
        Fixture f({admitted(45395),admitted(55156)});
        for(const uint32_t id:{34538u,41173u}){LocalItemDefinition item;item.id=id;item.name="Item "+std::to_string(id);item.stack=20;f.c->items.push_back(item);}
        {LocalItemDefinition dagger;dagger.id=2092;dagger.name="Worn Dagger";dagger.inventoryType=13;dagger.stack=1;f.c->items.push_back(dagger);}
        std::sort(f.c->items.begin(),f.c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});f.game.useContent(f.c);
        const auto hand=localEquipmentIndex(LocalEquipmentSlot::MainHand);
        f.p.equipment[hand]=2092;f.p.inventory={{2092,1},{34538,1},{41173,1}};
        const auto apply=[&](uint32_t item){LocalRealmCommand c{LocalAction::UseItem,0,item};c.bid=uint32_t(hand+1);
            if(!f.game.execute(f.p,c,{&f.p,&f.q},f.message)){std::cerr<<"coat "<<item<<": "<<f.message<<"\n";std::abort();}
            f.advance(5000);};
        apply(34538);
        const auto* worn=localWornStack(f.p,hand);assert(worn&&worn->instance.temporaryEnchantId==3265&&f.count(34538)==1); // five charges (spellcharges -5)
        apply(41173);
        worn=localWornStack(f.p,hand);assert(worn&&worn->instance.temporaryEnchantId==3613&&f.count(41173)==1);
        std::cout<<"PASS weapon coatings: Blessed Weapon Coating's inert enchantment, then the Fel Firestone's (+42 spell crit rating) on the main hand\n";
    }
    // --- 4.1910 the use-target route's spell focus (RequiresSpellFocus): Ironvine Seeds' shape - a nearby creature the
    // conditions name, the spell focus within its radius ------------------------------------------------------------
    {
        Fixture f({});
        LocalItemDefinition seeds;seeds.id=24355;seeds.name="Ironvine Seeds";seeds.stack=20;
        seeds.useTarget.spellId=31736;seeds.useTarget.range=30;seeds.useTarget.nearby=true;
        {LocalItemDefinition::UseTargetRule rule;rule.entry=f.c->npcs.front().id;seeds.useTarget.rules={rule};}
        LocalItemDefinition::UseCreateFocus focus;focus.mapId=f.p.mapId;focus.x=f.p.x+200.f;focus.y=f.p.y;focus.z=f.p.z;focus.radius=10;
        seeds.useTarget.focus={focus};
        f.c->items.push_back(seeds);
        std::sort(f.c->items.begin(),f.c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});f.game.useContent(f.c);
        LocalRealmNpc n=rewardNpc();n.x=f.p.x+5;n.y=f.p.y;n.z=f.p.z;n.mapId=f.p.mapId;n.health=n.maxHealth=1000;n.attackTimer=1000000;f.game.setRemoteNpcs({n});
        f.p.inventory={{24355,1}};
        assert(!f.use(24355)&&f.message=="Requires a nearby object");
        {auto* row=const_cast<LocalItemDefinition*>(f.game.content().item(24355));row->useTarget.focus.front().x=f.p.x;}
        if(!f.use(24355)){std::cerr<<"seeds: "<<f.message<<"\n";std::abort();}
        std::cout<<"PASS use-target spell focus: refused 200 yd from its focus, used beside it\n";
    }
    // --- 4.1911 the use-target aura's MOD_DAMAGE_PERCENT_DONE (Attuned Dampener 16629: -25 % of every school on Araj for
    // 60 s) and PERIODIC_DAMAGE_PERCENT (Dropping Phase Disruptor 35734: 1 % of the maximum health a second) -----------
    {
        Fixture f({});
        LocalItemDefinition dampener;dampener.id=12650;dampener.name="Attuned Dampener";dampener.stack=20;
        dampener.useTarget.spellId=16629;dampener.useTarget.range=20;dampener.useTarget.nearby=true;dampener.useTarget.schoolMask=64;
        {LocalItemDefinition::UseTargetRule rule;rule.entry=f.c->npcs.front().id;dampener.useTarget.rules={rule};}
        dampener.useTarget.targetAura=true;dampener.useTarget.targetAuraMs=60000;dampener.useTarget.targetAuraDamagePct=-25;dampener.useTarget.targetAuraDamageSchool=127;
        auto disruptor=dampener;disruptor.id=29778;disruptor.name="Phase Disruptor";disruptor.useTarget.spellId=35734;disruptor.useTarget.schoolMask=1;
        disruptor.useTarget.targetAuraMs=5000;disruptor.useTarget.targetAuraDamagePct=0;disruptor.useTarget.targetAuraDamageSchool=0;
        disruptor.useTarget.targetAuraHolderPct=1;disruptor.useTarget.targetAuraHolderMs=1000;
        f.c->items.push_back(dampener);f.c->items.push_back(disruptor);
        std::sort(f.c->items.begin(),f.c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});f.game.useContent(f.c);
        LocalRealmNpc n=rewardNpc();n.x=f.p.x+5;n.y=f.p.y;n.z=f.p.z;n.mapId=f.p.mapId;n.health=n.maxHealth=100000;n.attackTimer=1000000;f.game.setRemoteNpcs({n});
        f.p.inventory={{12650,1},{29778,1}};
        const auto buff=[&](uint32_t spell)->const LocalNpcBuff*{for(const auto& m:f.game.npcs())if(m.guid==n.guid)for(const auto& b:m.npcBuffs)if(b.spellId==spell&&b.remainingMs)return &b;return nullptr;};
        f.mustUse(12650);
        const auto* damp=buff(16629);assert(damp&&damp->damagePct==-25&&damp->damagePctSchool==127&&damp->durationMs==60000);
        f.mustUse(29778);
        const auto* dis=buff(35734);assert(dis&&dis->holderPct&&dis->holderDamage==1&&dis->holderIntervalMs==1000);
        uint32_t before=0;for(const auto& m:f.game.npcs())if(m.guid==n.guid)before=m.health;
        f.advance(3000);
        uint32_t after=0;for(const auto& m:f.game.npcs())if(m.guid==n.guid)after=m.health;
        assert(before>after&&before-after>=2000&&before-after<=3000); // 1 % of 100000 each second
        std::cout<<"PASS use-target auras: the dampener's -25 % damage done, the disruptor's 1 % of the maximum health a second\n";
    }
    // --- 4.1912 a focus-only use (Throw Booze 42391: its DUMMY at TARGET_UNIT_NEARBY_ENTRY finds no unit and does nothing;
    // the cast needs the Burning Troll Hut, spell focus 1462) -------------------------------------------------------
    {
        Fixture f({});
        LocalItemDefinition booze;booze.id=33083;booze.name="Orcish Grog";booze.stack=20;
        booze.useEvent.spellId=42391;booze.useEvent.consume=true;booze.useEvent.cooldownMs=10000;
        LocalItemDefinition::UseCreateFocus hut;hut.mapId=f.p.mapId;hut.x=f.p.x+200.f;hut.y=f.p.y;hut.z=f.p.z;hut.radius=50;
        booze.useEvent.focus={hut};
        f.c->items.push_back(booze);
        std::sort(f.c->items.begin(),f.c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});f.game.useContent(f.c);
        f.p.inventory={{33083,2}};
        assert(!f.use(33083)&&f.message=="Requires a nearby object"&&f.count(33083)==2);
        {auto* row=const_cast<LocalItemDefinition*>(f.game.content().item(33083));row->useEvent.focus.front().x=f.p.x+40.f;}
        if(!f.use(33083)){std::cerr<<"booze: "<<f.message<<"\n";std::abort();}
        assert(f.count(33083)==1);
        std::cout<<"PASS focus-only use: refused 200 yd from the hut, spent within its 50 yd\n";
    }
    // --- 4.1913 an item's MINIPET summon: the Blood Parrot (the worn hat 12185 -> 17567, endless, the second use dismisses) and the
    // Figurine - Golden Hare (21756 -> 26571: its stat auras on the user and the hare for the spell's 6 s) ----------------
    {
        std::map<std::string,pipeline::DBCFile> extra;
        {std::ifstream file(std::filesystem::path(argv[1])/"SummonProperties.dbc",std::ios::binary);
         std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file),{}};assert(extra["SummonProperties"].load(bytes));}
        game::detail::ClientSpellTables ct;ct.spells=t("Spell");ct.ranges=t("SpellRange");ct.casts=t("SpellCastTimes");ct.durations=t("SpellDuration");
        ct.radii=t("SpellRadius");ct.summons=&extra["SummonProperties"];ct.ready=true;
        ct.buildIndex(ct.spells,ct.spellIndex);ct.buildIndex(ct.ranges,ct.rangeIndex);ct.buildIndex(ct.casts,ct.castIndex);ct.buildIndex(ct.durations,ct.durationIndex);
        ct.buildIndex(ct.radii,ct.radiusIndex);ct.buildIndex(ct.summons,ct.summonIndex);
        const auto decode=[&](uint32_t id){LocalSpellDefinition d;d.id=id;d.clientSpell=true;d.itemSpell=true;d.allowableClasses=0x5ffu;
            const auto row=game::detail::ClientSpellTables::lookup(ct.spellIndex,id);
            if(!(row>=0&&game::detail::decodeClientSpell(ct,uint32_t(row),d)&&d.unsupportedReason.empty())){std::cerr<<"decode "<<id<<": "<<d.unsupportedReason<<"\n";std::abort();}
            return d;};
        const auto parrot=decode(17567);const auto hare=decode(26571);const auto owl=decode(26551);
        auto owlling=decode(61365);owlling.triggeredOnly=true;
        assert(owlling.companionEntry==15919&&owlling.companionDurationMs==14000&&std::count(owl.itemTriggerSpells.begin(),owl.itemTriggerSpells.end(),61365u)==1);
        assert(parrot.companionEntry==11236&&!parrot.companionDurationMs);
        assert(hare.companionEntry==15923&&hare.companionDurationMs==6000&&hare.durationMs==6000&&localHasTimedAura(hare));
        Fixture f({parrot,hare,owl,owlling});
        for(const uint32_t id:{12185u,21756u,21748u}){LocalItemDefinition item;item.id=id;item.name="Item "+std::to_string(id);item.stack=1;f.c->items.push_back(item);}
        std::sort(f.c->items.begin(),f.c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const uint32_t entry:{11236u,15923u,15919u}){auto pet=f.c->npcs.front();pet.id=entry;pet.name="Companion "+std::to_string(entry);f.c->npcs.push_back(pet);}
        std::sort(f.c->npcs.begin(),f.c->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});f.game.useContent(f.c);
        f.p.level=80; // each item's use asks it worn: the hat, the two figurine trinkets
        f.p.equipment[localEquipmentIndex(LocalEquipmentSlot::Head)]=12185;
        f.p.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket1)]=21756;f.p.equipment[localEquipmentIndex(LocalEquipmentSlot::Trinket2)]=21748;
        {LocalProfessionSkill jc;jc.skillId=755;jc.current=jc.max=375;f.p.professions.push_back(jc);}
        const auto companions=[&](uint32_t entry){unsigned n=0;for(const auto& m:f.game.npcs())if(m.npcCompanion&&m.npcSummoner==f.p.guid&&m.entry==entry&&!m.npcUnsummoned&&!m.dead)++n;return n;};
        f.mustUse(12185);f.advance(1000);assert(companions(11236)==1);
        f.advance(60000);assert(companions(11236)==1); // endless
        f.p.cooldowns.clear();f.p.categoryCooldowns.clear();f.mustUse(12185);f.advance(1000);assert(!companions(11236)); // dismissed
        f.mustUse(21756);f.advance(500);assert(companions(15923)==1&&Fixture::aura(f.p,26571));
        f.advance(7000);assert(!companions(15923)&&!Fixture::aura(f.p,26571));
        // The Jade Owl's TRIGGER_SPELL 61365 calls the owl for 14 s beside the figurine's own aura.
        f.mustUse(21748);f.advance(500);assert(companions(15919)==1&&Fixture::aura(f.p,26551));
        f.advance(15000);assert(!companions(15919));
        std::cout<<"PASS item minipets: the Blood Parrot stays until its second use dismisses it; the Golden Hare and its auras last "
                   "the spell's 6 s; the Jade Owl's triggered owl its 14 s\n";
    }
    std::cout<<"ALL ITEM BUFF TESTS PASSED\n";
}
