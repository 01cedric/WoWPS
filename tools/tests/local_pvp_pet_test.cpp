// P4 pet PvP a pet or guardian against a character (PetAI / Unit::AttackerStateUpdate, AzerothCore 4e80596): Shadowfiend
// 34433 at a duel opponent swings at it and gives its owner mana back on a hit (Mana Leech 28305 -> 34650); the
// warlock's Imp attacks a duel opponent on COMMAND_ATTACK and when its owner does (PetAI::OwnerAttacked); the duel's
// lethal hit leaves the loser at 1 health with the owner the winner; nothing of this outside a duel. The Felhunter's Shadow
// Bite at the character (a family ability, Pet::HandlePetActionHelper / PetAI autocast); Mirror Image's Frostbolt and Fire
// Blast (CasterAI) at it; a charged REFLECT_SPELLS (Sheen of Zanza 30003) turning the Imp's Firebolt back at the Imp; the Imp holding while its
// victim is feared (PetAI::UpdateAI's HasBreakableByDamageCrowdControlAura).
// The Felhunter's Devour Magic and Spell Lock, the Succubus's Seduction (its cast, channel and diminishing returns), the Felguard's
// Intercept and its Cleave chained onto a creature beside the character, and Nibelung's Val'kyr Smiting the character.
// Package 4: a tamed hyena's kind-30 hits (Tendon Rip's snare from its first rank, Acid Spit's two stacks, Sting) at the character
// and Tendon Rip's at a creature; the reflection of the pets' own magic spells (Acid Spit, Spell Lock; Seduction cancelled; Shadow
// Bite an ability, never; the Fire Elemental's Fire Nova / Fire Shield NO_REFLECTION, never); Dash, Last Stand, Thunderstomp, Dust
// Cloud, Suffering and Sacrifice with a character for the victim; Cleave at a creature chaining onto the character; Intimidation,
// Wolverine Bite, Charge, Warp and Spore Cloud at the character.
// usage: local_pvp_pet_test DBCDIR
#include "local_group_rewards_fixture.hpp"
#include "game/local_hunter_pet.hpp"
#include "game/local_aura_presentation.hpp"
#include "game/local_spell_import.hpp"
#include "game/pet_action.hpp"
#include "game/local_pet_spell.hpp"
#include "game/local_pet_spell_metadata.hpp"
#include "game/local_human_ratings.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <optional>
#include <set>
using namespace wowee;using namespace wowee::game;
static int failures=0;
static void expect(bool ok,const std::string& what){std::cout<<(ok?"ok   ":"FAIL ")<<what<<'\n';if(!ok)++failures;}
static std::vector<LocalHumanRatingRatio> ratios(){std::vector<LocalHumanRatingRatio> r;
    for(unsigned c=1;c<=11;++c)if(c!=10)for(unsigned l=1;l<=80;++l)r.push_back({uint8_t(c),uint8_t(l),{.25f,.5f,.75f}});return r;}
static std::shared_ptr<LocalWorldContent> gContent;
static LocalSpellImport gImport;
// The realm's spellbook and pet spell metadata, as the host installs them (the Imp learns its Firebolt ranks).
static void install(LocalGameplay& g) {
    g.useContent(gContent);std::string e;
    // setStarterSpells takes each id once, and only rows with a class (or creature/item rows).
    std::vector<LocalSpellDefinition> book;std::set<uint32_t> ids;
    for(const auto& d:gImport.spells)if(d.id&&d.clientSpell&&(d.allowableClasses||d.npcOnly||d.itemSpell)&&d.name.size()<=96&&d.unsupportedReason.size()<=256&&ids.insert(d.id).second)book.push_back(d);
    if(!g.setStarterSpells(book,"",e)){std::cerr<<"setStarterSpells: "<<e<<'\n';std::exit(2);}
    g.setPetSpellMetadataResolver([metadata=gImport.petSpellAutocastMetadata](uint32_t id)->std::optional<bool>{
        const auto it=std::lower_bound(metadata.begin(),metadata.end(),id,[](const auto& row,uint32_t value){return row.first<value;});
        if(it==metadata.end()||it->first!=id)return std::nullopt;return it->second;});
}
static LocalRealmPlayer caster(uint64_t guid,uint8_t cls,uint32_t spell) {
    auto p=rewardPlayer(guid);p.classId=cls;p.race=1;p.level=80;p.resourceType=LocalResourceType::Mana;p.maxMana=p.mana=20000;
    p.health=p.maxHealth=50000;p.knownSpells={spell};p.orientation=0;return p;
}
static LocalRealmPlayer opponent(uint64_t guid) {
    auto v=rewardPlayer(guid);v.classId=1;v.race=2;v.level=80;v.resourceType=LocalResourceType::Rage;v.health=v.maxHealth=100000;
    v.x=4.f;v.orientation=3.14159265f;return v;
}
static unsigned petMeleeAt(const LocalGameplay& g,uint64_t pet,uint64_t target,bool landed=false) {
    unsigned n=0;for(const auto& e:g.combatEvents())if(e.kind==LocalCombatEventKind::PetMelee&&e.source==pet&&e.target==target&&(!landed||e.effective))++n;return n;
}
static void shadowfiend() {
    for(bool duel:{true,false}) {
        LocalGameplay g;install(g);g.seedGameObjectRandom(7);std::string e;g.setHumanRatingRatios(ratios(),e);
        auto a=caster(1,5,34433),v=opponent(2);a.mana=a.maxMana/2;
        std::vector<LocalRealmPlayer*> live{&a,&v};
        if(duel)g.setDuelPairs({{a.guid,v.guid}});
        const bool cast=g.execute(a,{LocalAction::CastSpell,v.guid,34433},live,e);
        if(!duel){expect(!cast&&g.pets().empty(),"outside a duel Shadowfiend is refused at a character ("+e+")");continue;}
        expect(cast,"Shadowfiend 34433 is cast at the duel opponent ("+e+")");
        expect(g.pets().size()==1&&g.pets()[0].entry==19668&&g.pets()[0].targetGuid==v.guid,"the guardian appears with the opponent its victim");
        if(g.pets().empty())continue;
        const uint64_t pet=g.pets()[0].guid;const auto health=v.health;
        uint32_t manaLow=a.mana;
        for(unsigned k=0;k<32;++k)g.tick(.25f,live); // 8 s of its 15
        expect(petMeleeAt(g,pet,v.guid)>=3,"it swings at the character (PetMelee events: "+std::to_string(petMeleeAt(g,pet,v.guid))+")");
        expect(v.health<health,"the character loses health");
        expect(petMeleeAt(g,pet,v.guid,true)==0||a.mana>manaLow,"a landed swing gives the priest mana (Mana Leech 34650)");
        // The duel's lethal hit: 1 health left, the owner the winner.
        v.health=2;
        for(unsigned k=0;k<80&&v.health>1;++k)g.tick(.25f,live);
        const auto losses=g.takeDuelLosses();
        expect(v.health==1&&!v.dead,"the duel's lethal swing leaves the loser at 1 health");
        expect(losses.size()==1&&losses[0].first==v.guid&&losses[0].second==a.guid,"and the defeat is the owner's win");
    }
}
static void imp() {
    for(int mode=0;mode<3;++mode) { // 0 COMMAND_ATTACK in a duel, 1 the owner's attack (OwnerAttacked), 2 no duel
        LocalGameplay g;install(g);g.seedGameObjectRandom(9);std::string e;g.setHumanRatingRatios(ratios(),e);
        auto a=caster(1,9,688),v=opponent(2);v.x=20.f;
        std::vector<LocalRealmPlayer*> live{&a,&v};
        expect(g.execute(a,{LocalAction::CastSpell,0,688},live,e),"Summon Imp is cast ("+e+")");
        for(int i=0;i<400&&g.pets().empty();++i)g.tick(.05f,live);
        if(g.pets().empty()){expect(false,"the Imp is summoned");continue;}
        const uint64_t pet=g.pets()[0].guid;
        if(mode!=2)g.setDuelPairs({{a.guid,v.guid}});
        if(mode==1) {
            expect(g.execute(a,{LocalAction::Attack,v.guid},live,e),"the warlock attacks the duel opponent ("+e+")");
            a.x=0;
        } else {
            LocalRealmCommand cmd;cmd.action=LocalAction::PetAction;cmd.target=pet;cmd.serviceNpcGuid=v.guid;
            cmd.id=pet::packPetAction(pet::ActionType::Command,pet::kAttack);
            const bool ok=g.execute(a,cmd,live,e);
            if(mode==2){expect(!ok,"outside a duel the attack command at a character is refused ("+e+")");}
            else expect(ok&&g.pets()[0].targetGuid==v.guid&&g.pets()[0].commandAttack,"COMMAND_ATTACK sets the character as the Imp's victim ("+e+")");
        }
        const auto health=v.health;
        for(unsigned k=0;k<80;++k)g.tick(.25f,live);
        if(mode==2){expect(v.health==health&&!petMeleeAt(g,pet,v.guid),"and the Imp leaves the character alone");continue;}
        expect(petMeleeAt(g,pet,v.guid)>=3&&v.health<health,std::string(mode?"the defensive Imp follows its owner onto the character":"the commanded Imp chases and swings at the character"));
        if(mode==0) { // the Firebolt button at the owner's victim, a character (HandlePetActionHelper -> startPetSpellAtHuman)
            a.attackTarget=v.guid;
            const uint32_t firebolt=localPetFireboltSpell(416,g.pets()[0].level);
            LocalRealmCommand cast;cast.action=LocalAction::PetAction;cast.target=pet;
            cast.id=pet::packPetAction(pet::ActionType::Disabled,firebolt);
            const bool ok=g.execute(a,cast,live,e);
            expect(ok,"the Imp casts Firebolt at the duel opponent ("+e+")");
            unsigned spellHits=0;
            for(unsigned k=0;k<40&&!spellHits;++k){g.tick(.25f,live);
                for(const auto& ev:g.combatEvents())if(ev.kind==LocalCombatEventKind::SpellDamage&&ev.source==pet&&ev.target==v.guid&&ev.spell==firebolt)++spellHits;}
            expect(spellHits>0,"and the Firebolt lands on the character");
        }
        g.setDuelPairs({});g.tick(.25f,live);
        expect(!g.pets()[0].targetGuid,"when the duel ends the Imp drops the character");
    }
}
static uint64_t summonPet(LocalGameplay& g,LocalRealmPlayer& a,std::vector<LocalRealmPlayer*>& live,uint32_t spell) {
    std::string e;
    if(!g.execute(a,{LocalAction::CastSpell,0,spell},live,e)){expect(false,"summon "+std::to_string(spell)+" is cast ("+e+")");return 0;}
    for(int i=0;i<400&&g.pets().empty();++i)g.tick(.05f,live);
    expect(!g.pets().empty(),"summon "+std::to_string(spell)+" appears");
    return g.pets().empty()?0:g.pets()[0].guid;
}
// The highest rank of a family ability the pet knows.
static uint32_t knownAbility(const LocalGameplay& g,uint32_t firstRank) {
    uint32_t best=0,level=0;
    for(const auto& [id,known]:g.pets()[0].spellBook.spells)if(const auto* a=localHunterPetAbility(id);a&&a->firstRank==firstRank&&a->level>=level){best=id;level=a->level;}
    return best;
}
static unsigned spellEvents(const LocalGameplay& g,uint64_t source,uint64_t target,uint32_t spell,LocalCombatEventKind kind) {
    unsigned n=0;for(const auto& e:g.combatEvents())if(e.kind==kind&&e.source==source&&e.target==target&&(!spell||e.spell==spell))++n;return n;
}
static LocalRealmCommand petCommand(uint64_t pet,uint64_t target,pet::ActionType type,uint32_t action) {
    LocalRealmCommand cmd;cmd.action=LocalAction::PetAction;cmd.target=pet;cmd.serviceNpcGuid=target;cmd.id=pet::packPetAction(type,action);return cmd;
}
// The Felhunter's family abilities at a duel opponent (Pet::HandlePetActionHelper): Shadow Bite 54049 (magic SCHOOL_DAMAGE) lands
// on the character; outside a duel nothing does.
static void felhunter() {
    for(bool duel:{true,false}) {
        LocalGameplay g;install(g);g.seedGameObjectRandom(11);std::string e;g.setHumanRatingRatios(ratios(),e);
        auto a=caster(1,9,691),v=opponent(2);a.inventory.push_back({6265,1}); // the Soul Shard reagent
        std::vector<LocalRealmPlayer*> live{&a,&v};
        const uint64_t pet=summonPet(g,a,live,691);if(!pet)continue;
        if(duel) {
            g.setDuelPairs({{a.guid,v.guid}});
            expect(g.execute(a,petCommand(pet,v.guid,pet::ActionType::Command,pet::kAttack),live,e),"the Felhunter is sent at the duel opponent ("+e+")");
            for(unsigned k=0;k<12;++k)g.tick(.25f,live);
        }
        const uint32_t bite=knownAbility(g,54049);
        expect(bite!=0,"the Felhunter knows Shadow Bite");
        // Shadow Bite may already have gone off by autocast (PetAI's autocast at the character); else the button.
        const bool autocast=spellEvents(g,pet,v.guid,bite,LocalCombatEventKind::SpellDamage)>0;
        const bool ok=autocast||g.execute(a,petCommand(pet,v.guid,pet::ActionType::Disabled,bite),live,e);
        if(!duel){expect(!ok&&!spellEvents(g,pet,v.guid,bite,LocalCombatEventKind::SpellDamage),"outside a duel Shadow Bite is refused at a character ("+e+")");continue;}
        expect(ok,std::string(autocast?"the Felhunter autocasts":"the Felhunter uses")+" Shadow Bite on the duel opponent ("+e+")");
        unsigned landed=0;for(const auto& ev:g.combatEvents())if(ev.kind==LocalCombatEventKind::SpellDamage&&ev.source==pet&&ev.target==v.guid&&ev.spell==bite&&
            (ev.effective||localOutcomeNullifiesDamage(ev.outcome)))++landed;
        expect(landed==1,"its SCHOOL_DAMAGE resolves at the character");
        expect(!g.execute(a,petCommand(pet,v.guid,pet::ActionType::Disabled,bite),live,e),"and its cooldown holds the next one ("+e+")");
    }
}
// Mirror Image 55342: the images' CasterAI casts Frostbolt and Fire Blast at the character its mage attacks in a duel.
static void mirrorImage() {
    LocalGameplay g;install(g);g.seedGameObjectRandom(13);std::string e;g.setHumanRatingRatios(ratios(),e);
    auto a=caster(1,8,55342),v=opponent(2);v.x=12.f;
    std::vector<LocalRealmPlayer*> live{&a,&v};
    g.setDuelPairs({{a.guid,v.guid}});
    if(!summonPet(g,a,live,55342))return;
    expect(g.execute(a,{LocalAction::Attack,v.guid},live,e),"the mage attacks the duel opponent ("+e+")");a.x=0;
    const auto health=v.health;
    for(unsigned k=0;k<48;++k)g.tick(.25f,live);
    unsigned bolts=0;for(const auto& ev:g.combatEvents())if(ev.kind==LocalCombatEventKind::SpellDamage&&ev.target==v.guid&&
        (ev.spell==kLocalMirrorImageFrostbolt||ev.spell==kLocalMirrorImageFireBlast))++bolts;
    expect(bolts>0&&v.health<health,"the images' Frostbolt / Fire Blast land on the character ("+std::to_string(bolts)+")");
    unsigned swings=0;for(const auto& p:g.pets())swings+=petMeleeAt(g,p.guid,v.guid);
    expect(swings==0,"and they never swing");
}
// A charged REFLECT_SPELLS on the duel opponent (the Sheen of Zanza 30003, one charge - the same SpellHitResult arm as Spell
// Reflection 23920, which this fixture cannot hold without its warrior state) turns the Imp's Firebolt back at the Imp (SPELL_MISS_REFLECT), its charge spent;
// a feared character (a damage-breakable control) makes the Imp hold its attacks (PetAI::UpdateAI).
static void impReflectAndFear() {
    LocalGameplay g;install(g);g.seedGameObjectRandom(17);std::string e;g.setHumanRatingRatios(ratios(),e);
    auto a=caster(1,9,688),v=opponent(2);v.x=20.f;a.knownSpells.push_back(5782);
    std::vector<LocalRealmPlayer*> live{&a,&v};
    const uint64_t pet=summonPet(g,a,live,688);if(!pet)return;
    g.setDuelPairs({{a.guid,v.guid}});
    LocalStatAura reflect;reflect.spellId=30003;reflect.remainingMs=5000;reflect.procCharges=1;reflect.mapId=v.mapId;reflect.instanceId=v.instanceId;reflect.casterGuid=v.guid;
    v.statAuras.push_back(reflect);
    a.attackTarget=v.guid;
    const uint32_t firebolt=localPetFireboltSpell(416,g.pets()[0].level);
    const auto petHealth=g.pets()[0].health,health=v.health;
    expect(g.execute(a,petCommand(pet,0,pet::ActionType::Disabled,firebolt),live,e),"the Imp casts Firebolt at the reflecting character ("+e+")");
    bool reflected=false;
    for(unsigned k=0;k<40&&!reflected;++k){g.tick(.25f,live);
        for(const auto& ev:g.combatEvents())if(ev.outcome==LocalMeleeOutcome::Reflect&&ev.reflectionSource==v.guid&&ev.spell==firebolt)reflected=true;}
    expect(reflected,"the reflection turns the Firebolt back");
    expect(spellEvents(g,pet,pet,firebolt,LocalCombatEventKind::SpellDamage)==1&&g.pets()[0].health<petHealth,"which hits the Imp itself");
    // (The spent charge's aura leaves and stats() sets the fixture's 100000 health to the warrior's own maximum: no damage.)
    expect(v.health>=std::min(health,v.maxHealth)&&!spellEvents(g,pet,v.guid,firebolt,LocalCombatEventKind::SpellDamage),"and not the character");
    bool spent=true;for(const auto& s:v.statAuras)if(s.spellId==30003&&s.remainingMs&&s.procCharges)spent=false;
    expect(spent,"its charge goes with the reflected spell");
    // Fear 5782 at the character, then the commanded Imp holds while the control lasts.
    v.statAuras.clear();v.x=12.f;g.tick(.25f,live);
    expect(g.execute(a,petCommand(pet,v.guid,pet::ActionType::Command,pet::kAttack),live,e),"the Imp is sent at the character ("+e+")");
    bool feared=false;
    for(unsigned attempt=0;attempt<6&&!feared;++attempt) {
        if(!g.execute(a,{LocalAction::CastSpell,v.guid,5782},live,e))continue;
        for(unsigned k=0;k<10&&!feared;++k){g.tick(.25f,live);feared=(localPlayerControl(v)&4u)!=0;}
    }
    expect(feared,"Fear holds the character");
    if(!feared)return;
    const auto acts=[&]{unsigned n=0;for(const auto& ev:g.combatEvents())if(ev.source==pet&&ev.target==v.guid&&
        (ev.kind==LocalCombatEventKind::PetMelee||ev.kind==LocalCombatEventKind::SpellCast))++n;return n;};
    unsigned during=0,held=0; // only the ticks the fear outlasted (a landing missile may break it)
    for(unsigned k=0;k<12;++k){const auto before=acts();g.tick(.25f,live);if(!(localPlayerControl(v)&4u))break;during+=acts()-before;++held;}
    expect(held>0&&during==0,"the Imp neither swings nor casts at the feared character ("+std::to_string(during)+" in "+std::to_string(held)+" ticks)");
}
static bool holds(const LocalRealmPlayer& v,uint32_t spell,uint32_t* durationMs=nullptr) {
    for(const auto& h:v.harmfulAuras)if(h.spellId==spell&&h.remainingMs){if(durationMs)*durationMs=h.durationMs;return true;}
    return false;
}
// The Felhunter at a duel opponent: Devour Magic 19505 takes a helpful magic aura off the character (Spell::EffectDispel); Spell
// Lock 19244 stops its Fireball, locks the fire school (EffectInterruptCast) and silences it (24259's MOD_SILENCE).
static void felhunterLockAndDevour() {
    LocalGameplay g;install(g);g.seedGameObjectRandom(19);std::string e;g.setHumanRatingRatios(ratios(),e);
    auto a=caster(1,9,691),v=opponent(2);a.inventory.push_back({6265,1});
    v.classId=8;v.resourceType=LocalResourceType::Mana;v.maxMana=v.mana=20000;v.knownSpells={133};v.x=10.f;
    std::vector<LocalRealmPlayer*> live{&a,&v};
    const uint64_t pet=summonPet(g,a,live,691);if(!pet)return;
    g.setDuelPairs({{a.guid,v.guid}});
    LocalStatAura fort;fort.spellId=48161;fort.remainingMs=600000;fort.mapId=v.mapId;fort.instanceId=v.instanceId;fort.casterGuid=v.guid;
    v.statAuras.push_back(fort);
    const uint32_t devour=knownAbility(g,19505),lock=knownAbility(g,19244);
    expect(devour&&lock,"the Felhunter knows Devour Magic and Spell Lock");
    expect(g.execute(a,petCommand(pet,v.guid,pet::ActionType::Disabled,devour),live,e),"Devour Magic is cast at the duel opponent ("+e+")");
    bool held=false;for(const auto& s:v.statAuras)if(s.spellId==48161&&s.remainingMs)held=true;
    expect(!held,"and takes its Power Word: Fortitude");
    expect(!g.execute(a,petCommand(pet,v.guid,pet::ActionType::Disabled,devour),live,e),"with nothing left to dispel it is refused ("+e+")");
    for(unsigned k=0;k<8;++k)g.tick(.25f,live);
    expect(g.execute(v,{LocalAction::CastSpell,a.guid,133},live,e)&&v.castingSpellId==133,"the opponent casts Fireball at the warlock ("+e+")");
    expect(g.execute(a,petCommand(pet,v.guid,pet::ActionType::Disabled,lock),live,e),"Spell Lock is cast at the casting character ("+e+")");
    expect(!v.castingSpellId,"the Fireball stops");
    bool fire=false;for(const auto& l:v.schoolLockouts)if((l.schoolMask&4u)&&l.remainingMs)fire=true;
    expect(fire,"and the fire school is locked");
    uint32_t silence=0;
    expect(holds(v,24259,&silence)&&(localPlayerControl(v)&16u)&&silence<=3000,"24259 silences the character ("+std::to_string(silence)+" ms)");
    expect(!g.execute(v,{LocalAction::CastSpell,a.guid,133},live,e),"so it cannot cast ("+e+")");
}
// The Succubus's Seduction 6358 at a duel opponent: a 1.5 s cast, then the MOD_STUN the succubus channels - DIMINISHING_FEAR
// with its 10 s PvP limit; the channel ends with her step and the aura with it; the next one is diminished to half.
static void succubus() {
    LocalGameplay g;install(g);g.seedGameObjectRandom(23);std::string e;g.setHumanRatingRatios(ratios(),e);
    auto a=caster(1,9,712),v=opponent(2);a.inventory.push_back({6265,1});v.x=10.f;
    std::vector<LocalRealmPlayer*> live{&a,&v};
    const uint64_t pet=summonPet(g,a,live,712);if(!pet)return;
    for(unsigned k=0;k<20;++k)g.tick(.25f,live); // she settles beside her master
    g.setDuelPairs({{a.guid,v.guid}});
    const uint32_t seduce=knownAbility(g,6358);
    expect(seduce==6358,"the Succubus knows Seduction");
    uint32_t first=0,second=0;
    expect(g.execute(a,petCommand(pet,v.guid,pet::ActionType::Disabled,seduce),live,e),"Seduction is begun at the duel opponent ("+e+")");
    g.tick(.25f,live);
    expect(!holds(v,6358),"not before its cast time");
    for(unsigned k=0;k<6;++k)g.tick(.25f,live);
    expect(holds(v,6358,&first)&&(localPlayerControl(v)&1u),"then the character is seduced (held like a stun)");
    expect(first>0&&first<=10000,"for at most the 10 s PvP limit ("+std::to_string(first)+" ms)");
    for(unsigned k=0;k<8;++k)g.tick(.25f,live);
    expect(holds(v,6358),"the channel holds it while she stands");
    for(auto& p:const_cast<std::vector<LocalRealmPet>&>(g.pets()))if(p.guid==pet)p.y+=2.f;
    g.tick(.25f,live);
    expect(!holds(v,6358),"her step ends the channel and the aura");
    expect(g.execute(a,petCommand(pet,v.guid,pet::ActionType::Disabled,seduce),live,e),"Seduction again ("+e+")");
    for(unsigned k=0;k<7;++k)g.tick(.25f,live);
    expect(holds(v,6358,&second)&&second*2<=first+1&&second*2+1>=first,"the second is diminished to half ("+std::to_string(second)+" of "+std::to_string(first)+" ms)");
}
// The Felguard at a duel opponent: Intercept 30151 charges and stuns the character (its TRIGGER_SPELL's MOD_STUN); Cleave 30213
// chains onto a creature standing beside the character.
static void felguard() {
    LocalGameplay g;install(g);g.seedGameObjectRandom(29);std::string e;g.setHumanRatingRatios(ratios(),e);
    auto a=caster(1,9,30146),v=opponent(2);a.inventory.push_back({6265,1});v.x=15.f;
    std::vector<LocalRealmPlayer*> live{&a,&v};
    const uint64_t pet=summonPet(g,a,live,30146);if(!pet)return;
    for(unsigned k=0;k<12;++k)g.tick(.25f,live);
    g.setDuelPairs({{a.guid,v.guid}});
    const uint32_t intercept=knownAbility(g,30151),cleave=knownAbility(g,30213);
    expect(intercept&&cleave,"the Felguard knows Intercept and Cleave");
    const auto* row=localHunterPetAbility(intercept);
    expect(g.execute(a,petCommand(pet,v.guid,pet::ActionType::Disabled,intercept),live,e),"Intercept is used at the duel opponent ("+e+")");
    const auto& f=g.pets()[0];
    expect(std::abs(f.x-v.x)<3.f&&std::abs(f.y-v.y)<3.f,"the Felguard charges to the character");
    expect(row&&holds(v,row->childSpell)&&(localPlayerControl(v)&1u),"and its MOD_STUN holds it");
    LocalRealmNpc n=rewardNpc(500);n.health=n.maxHealth=100000;n.level=80;n.x=v.x;n.y=1.5f;n.homeX=n.x;n.homeY=n.y;
    g.setRemoteNpcs({n});
    for(unsigned k=0;k<8;++k)g.tick(.25f,live);
    expect(g.execute(a,petCommand(pet,v.guid,pet::ActionType::Disabled,cleave),live,e),"Cleave is used at the character ("+e+")");
    unsigned onCharacter=0,onCreature=0;
    for(const auto& ev:g.combatEvents())if(ev.source==pet&&ev.spell==cleave){if(ev.target==v.guid)++onCharacter;if(ev.target==n.guid)++onCreature;}
    expect(onCharacter>=1&&onCreature>=1,"and chains onto the creature beside it ("+std::to_string(onCreature)+")");
}
// Nibelung's Val'kyr Guardian (71843 -> 38391, npc_pet_gen_valkyr_guardian) at the priest's duel opponent: Smite 71841, never a swing.
static void valkyr() {
    LocalGameplay g;install(g);g.seedGameObjectRandom(31);std::string e;g.setHumanRatingRatios(ratios(),e);
    auto a=caster(1,5,71843),v=opponent(2);v.x=10.f;
    std::vector<LocalRealmPlayer*> live{&a,&v};
    g.setDuelPairs({{a.guid,v.guid}});
    if(!summonPet(g,a,live,71843))return;
    expect(g.execute(a,{LocalAction::Attack,v.guid},live,e),"the priest attacks the duel opponent ("+e+")");a.x=0;
    const uint64_t pet=g.pets()[0].guid;
    for(unsigned k=0;k<40;++k)g.tick(.25f,live);
    const auto smites=spellEvents(g,pet,v.guid,71841,LocalCombatEventKind::SpellDamage);
    expect(smites>=3,"the Val'kyr Smites the character ("+std::to_string(smites)+" in 10 s)");
    expect(!petMeleeAt(g,pet,v.guid),"and never swings");
}
// ---- P4 package 4: the hunter pet's family abilities, reflection, self and area abilities at a character ----
static LocalRealmPet& petOf(const LocalGameplay& g){return const_cast<LocalRealmPet&>(g.pets()[0]);}
static const LocalHealingAuraView* harmful(const LocalRealmPlayer& v,uint32_t spell) {
    for(const auto& h:v.harmfulAuras)if(h.spellId==spell&&h.remainingMs)return &h;
    return nullptr;
}
// An ability the pet does not learn by its level, written into its book (the ability rows key on the spell, not on the family).
static void teach(const LocalGameplay& g,uint32_t spell){petOf(g).spellBook.spells[spell]={pet::ActionType::Disabled,LocalPetSpellState::Unchanged,LocalPetSpellType::Talent};}
static void reflector(LocalRealmPlayer& v) { // the Sheen of Zanza's charged REFLECT_SPELLS (impReflectAndFear)
    std::erase_if(v.statAuras,[](const LocalStatAura& s){return s.spellId==30003;});
    LocalStatAura reflect;reflect.spellId=30003;reflect.remainingMs=60000;reflect.procCharges=1;reflect.mapId=v.mapId;reflect.instanceId=v.instanceId;reflect.casterGuid=v.guid;
    v.statAuras.push_back(reflect);
}
static bool reflectorCharged(const LocalRealmPlayer& v){for(const auto& s:v.statAuras)if(s.spellId==30003&&s.remainingMs&&s.procCharges)return true;return false;}
static bool reflectedBy(const LocalGameplay& g,const LocalRealmPlayer& v,uint32_t spell) {
    for(const auto& ev:g.combatEvents())if(ev.outcome==LocalMeleeOutcome::Reflect&&ev.reflectionSource==v.guid&&ev.spell==spell)return true;
    return false;
}
// A hunter with a tamed hyena (Tame Beast 1515 on a hyena 4127), its autocast emptied so the bar alone acts; the duel opponent
// stands in its reach.
static uint64_t tamedHyena(LocalGameplay& g,LocalRealmPlayer& a,LocalRealmPlayer& v,std::vector<LocalRealmPlayer*>& live) {
    LocalRealmNpc beast=rewardNpc(900);beast.entry=4127;beast.name="Hyena";beast.level=80;beast.health=beast.maxHealth=20000;beast.x=3;beast.homeX=3;beast.attackTimer=1000000;
    g.setRemoteNpcs({beast});std::string e;
    if(!g.execute(a,{LocalAction::CastSpell,beast.guid,1515},live,e)){expect(false,"Tame Beast is cast ("+e+")");return 0;}
    for(unsigned i=0;i<240&&!g.controlledPet(a.guid);++i)g.tick(.25f,live);
    const auto* pet=g.controlledPet(a.guid);
    expect(pet!=nullptr,"the hyena is tamed");
    if(!pet)return 0;
    petOf(g).spellBook.autocast.clear();
    g.setDuelPairs({{a.guid,v.guid}});
    return pet->guid;
}
// The ability from the bar at `target` once the GCD is past, the pet beside it with a full pool.
static bool useAt(LocalGameplay& g,LocalRealmPlayer& a,std::vector<LocalRealmPlayer*>& live,uint64_t pet,float x,float y,uint64_t target,uint32_t spell,std::string& e) {
    for(unsigned k=0;k<8;++k)g.tick(.25f,live);
    auto& p=petOf(g);p.power=p.maxPower;p.x=x-1.5f;p.y=y;p.z=0;
    return g.execute(a,petCommand(pet,target,pet::ActionType::Disabled,spell),live,e);
}
// 1-2 kind-30 hits at a character and a creature: Tendon Rip's first rank 50271 (the npc import's row: no snare of its own) slows
// both by its MOD_DECREASE_SPEED -50 %; Acid Spit 55753 stacks to its StackAmount 2 (-20 % armour), Sting 56630 holds -5 %.
static void kind30Hits() {
    LocalGameplay g;install(g);g.seedGameObjectRandom(37);std::string e;g.setHumanRatingRatios(ratios(),e);
    auto a=caster(1,3,1515),v=opponent(2);
    std::vector<LocalRealmPlayer*> live{&a,&v};
    const uint64_t pet=tamedHyena(g,a,v,live);if(!pet)return;
    for(const uint32_t s:{50271u,55753u,56630u})teach(g,s);
    expect(useAt(g,a,live,pet,v.x,v.y,v.guid,50271,e),"Tendon Rip 50271 at the duel opponent ("+e+")");
    g.tick(.25f,live);
    const auto* rip=harmful(v,50271);
    expect(rip&&rip->slowPercent==50,"its MOD_DECREASE_SPEED slows the character by 50 % ("+std::to_string(rip?rip->slowPercent:0)+")");
    expect(useAt(g,a,live,pet,v.x,v.y,v.guid,55753,e),"Acid Spit at the character ("+e+")");
    for(unsigned k=0;k<40;++k)g.tick(.25f,live); // its 10 s cooldown
    expect(useAt(g,a,live,pet,v.x,v.y,v.guid,55753,e),"and again ("+e+")");
    g.tick(.25f,live);
    const auto* acid=harmful(v,55753);
    expect(acid&&acid->stacks==2&&acid->armorPercent==-20,"Acid Spit holds two stacks, -20 % armour ("+std::to_string(acid?acid->stacks:0)+", "+std::to_string(acid?acid->armorPercent:0)+")");
    expect(useAt(g,a,live,pet,v.x,v.y,v.guid,56630,e),"Sting at the character ("+e+")");
    g.tick(.25f,live);
    const auto* sting=harmful(v,56630);
    expect(sting&&sting->armorPercent==-5&&harmful(v,55753),"Sting's -5 % armour beside it (another spell group)");
    // At a creature: the same rank's snare after its 20 s cooldown.
    LocalRealmNpc n=rewardNpc(500);n.health=n.maxHealth=100000;n.level=80;n.x=v.x;n.y=6.f;n.homeX=n.x;n.homeY=n.y;n.attackTimer=1000000;
    g.setRemoteNpcs({n});
    for(unsigned k=0;k<80;++k)g.tick(.25f,live);
    expect(useAt(g,a,live,pet,n.x,n.y,n.guid,50271,e),"Tendon Rip at a creature ("+e+")");
    bool slowed=false;for(const auto& m:g.npcs())if(m.guid==n.guid)for(const auto& s:m.snares)if(s.spellId==50271&&s.remainingMs&&s.percent==50)slowed=true;
    expect(slowed,"slows the creature by 50 % too");
}
// 3 a pet's own magic ability at a reflecting character (Spell::m_canReflect): Acid Spit turns back at the hyena, its charge spent;
// Wolverine Bite (melee) and the hyena's own Dash are never reflected.
static void hunterPetReflection() {
    LocalGameplay g;install(g);g.seedGameObjectRandom(41);std::string e;g.setHumanRatingRatios(ratios(),e);
    auto a=caster(1,3,1515),v=opponent(2);
    std::vector<LocalRealmPlayer*> live{&a,&v};
    const uint64_t pet=tamedHyena(g,a,v,live);if(!pet)return;
    teach(g,55753);reflector(v);
    const auto health=petOf(g).health;
    expect(useAt(g,a,live,pet,v.x,v.y,v.guid,55753,e),"Acid Spit at the reflecting character ("+e+")");
    expect(reflectedBy(g,v,55753),"is reflected");
    expect(spellEvents(g,pet,pet,55753,LocalCombatEventKind::SpellDamage)==1&&petOf(g).health<health,"its damage hits the hyena");
    g.tick(.25f,live);
    expect(!harmful(v,55753)&&!spellEvents(g,pet,v.guid,55753,LocalCombatEventKind::SpellDamage),"and nothing of it the character");
    expect(!reflectorCharged(v),"the charge goes with it");
}
// 4 the pet's own and area abilities used at a character (Pet::HandlePetActionHelper casts them whatever the victim): Dash and
// Last Stand on the hyena, Thunderstomp's damage and Dust Cloud's 54404 at the character beside it.
static void hunterPetSelfAndArea() {
    LocalGameplay g;install(g);g.seedGameObjectRandom(43);std::string e;g.setHumanRatingRatios(ratios(),e);
    auto a=caster(1,3,1515),v=opponent(2);
    std::vector<LocalRealmPlayer*> live{&a,&v};
    const uint64_t pet=tamedHyena(g,a,v,live);if(!pet)return;
    for(const uint32_t s:{61684u,53478u,63900u,50285u})teach(g,s);
    expect(useAt(g,a,live,pet,v.x,v.y,v.guid,61684,e)&&spellEvents(g,pet,pet,61684,LocalCombatEventKind::SpellCast)==1,"Dash is used with the character for the victim ("+e+")");
    petOf(g).health=petOf(g).maxHealth/5;const auto maxHealth=petOf(g).maxHealth;
    expect(useAt(g,a,live,pet,v.x,v.y,v.guid,53478,e)&&petOf(g).maxHealth>maxHealth,"Last Stand raises the hyena's health ("+e+")");
    expect(useAt(g,a,live,pet,v.x,v.y,v.guid,63900,e),"Thunderstomp at the character ("+e+")");
    unsigned stomp=0;for(const auto& ev:g.combatEvents())if(ev.source==pet&&ev.target==v.guid&&ev.spell==63900)++stomp;
    expect(stomp==1,"its area damage reaches the character");
    expect(useAt(g,a,live,pet,v.x,v.y,v.guid,50285,e),"Dust Cloud at the character ("+e+")");
    g.tick(.25f,live);
    const auto* dust=harmful(v,54404);
    expect(dust!=nullptr,"and its 54404 holds the character");
}
// The holes of the earlier pet PvP work: Intimidation's stun on the pet's next hit, Charge's root, Spore Cloud's area, Warp's step
// behind the character, Wolverine Bite after the pet's critical hit.
static void hunterPetHoles() {
    LocalGameplay g;install(g);g.seedGameObjectRandom(47);std::string e;g.setHumanRatingRatios(ratios(),e);
    auto a=caster(1,3,1515),v=opponent(2);a.knownSpells.push_back(19577);
    std::vector<LocalRealmPlayer*> live{&a,&v};
    const uint64_t pet=tamedHyena(g,a,v,live);if(!pet)return;
    for(const uint32_t s:{61685u,53597u,35346u,53508u})teach(g,s);
    // Intimidation 19577: the pet's next hit at the character casts 24394 (MOD_STUN).
    expect(g.execute(a,{LocalAction::CastSpell,0,19577},live,e),"Intimidation is cast ("+e+")");
    petOf(g).x=v.x-1.5f;petOf(g).y=v.y;
    expect(g.execute(a,petCommand(pet,v.guid,pet::ActionType::Command,pet::kAttack),live,e),"the hyena is sent at the character ("+e+")");
    bool stunned=false;unsigned swings=0;
    for(unsigned k=0;k<40&&!stunned;++k){v.health=v.maxHealth;g.tick(.25f,live);stunned=holds(v,24394)&&(localPlayerControl(v)&1u);swings=std::max(swings,petMeleeAt(g,pet,v.guid,true));}
    expect(stunned,"its hit stuns the character (24394; "+std::to_string(swings)+" landed swings)");
    // Wolverine Bite: a sitting character takes every swing as a critical, which opens REACTIVE_WOLVERINE_BITE.
    for(unsigned k=0;k<24;++k){v.health=v.maxHealth;g.tick(.25f,live);} // the stun ends
    expect(g.execute(v,{LocalAction::StandStateChange,0,1},live,e),"the character sits ("+e+")");
    bool bitten=false;unsigned crits=0;
    for(unsigned k=0;k<60&&!bitten;++k){v.health=v.maxHealth;g.tick(.25f,live);petOf(g).power=petOf(g).maxPower;
        for(const auto& ev:g.combatEvents())if(ev.kind==LocalCombatEventKind::PetMelee&&ev.source==pet&&ev.target==v.guid&&ev.outcome==LocalMeleeOutcome::Critical)++crits;
        bitten=g.execute(a,petCommand(pet,v.guid,pet::ActionType::Disabled,53508),live,e);}
    expect(crits>0&&bitten&&spellEvents(g,pet,v.guid,53508,LocalCombatEventKind::SpellDamage)==1,"Wolverine Bite after its critical hit ("+e+")");
    g.execute(v,{LocalAction::StandStateChange,0,0},live,e);
    // Charge 61685 from 15 yd: the hyena at the character and 53148's MOD_ROOT.
    v.x=15.f;
    petOf(g).spellBook.autocast.clear();
    for(unsigned k=0;k<8;++k)g.tick(.25f,live);
    petOf(g).x=0;petOf(g).y=0;petOf(g).power=petOf(g).maxPower;
    expect(g.execute(a,petCommand(pet,v.guid,pet::ActionType::Disabled,61685),live,e),"Charge from 15 yd ("+e+")");
    expect(std::abs(petOf(g).x-v.x)<3.f,"the hyena stands at the character");
    unsigned rootOrMiss=holds(v,53148)?1:0;for(const auto& ev:g.combatEvents())if(ev.source==pet&&ev.target==v.guid&&ev.spell==53148&&localOutcomeNullifiesDamage(ev.outcome))++rootOrMiss;
    expect(rootOrMiss==1,"and 53148 roots it (or its miss is told)");
    // Warp 35346: its TELEPORT_UNITS 3 yd behind the character's facing.
    v.orientation=3.14159265f;
    expect(useAt(g,a,live,pet,v.x-4.f,v.y,v.guid,35346,e),"Warp at the character ("+e+")");
    expect(petOf(g).x>v.x+2.f&&std::abs(petOf(g).y-v.y)<1.f,"the hyena stands behind it ("+std::to_string(petOf(g).x)+")");
    // Spore Cloud 53597: its persistent area at the character, the periodic damage and the armour inside.
    expect(useAt(g,a,live,pet,v.x,v.y,v.guid,53597,e),"Spore Cloud at the character ("+e+")");
    for(unsigned k=0;k<16;++k)g.tick(.25f,live);
    unsigned spores=0;for(const auto& ev:g.combatEvents())if(ev.source==pet&&ev.target==v.guid&&ev.spell==53597&&ev.kind==LocalCombatEventKind::PeriodicDamage)++spores;
    expect(spores>=1||harmful(v,53597),"the cloud reaches the character ("+std::to_string(spores)+" ticks)");
}
// 3 the demons' magic abilities at a reflecting character: Spell Lock turns back (the Fireball goes on, no silence on the
// character); Shadow Bite is SPELL_ATTR0_IS_ABILITY and lands; Seduction's reflection cancels the spell (Spell::AddUnitTarget's
// succubus arm) - no stun, no mana, the charge kept.
static void demonReflection() {
    {
        LocalGameplay g;install(g);g.seedGameObjectRandom(53);std::string e;g.setHumanRatingRatios(ratios(),e);
        auto a=caster(1,9,691),v=opponent(2);a.inventory.push_back({6265,1});
        v.classId=8;v.resourceType=LocalResourceType::Mana;v.maxMana=v.mana=20000;v.knownSpells={133};v.x=10.f;
        std::vector<LocalRealmPlayer*> live{&a,&v};
        const uint64_t pet=summonPet(g,a,live,691);if(!pet)return;
        petOf(g).spellBook.autocast.clear();
        g.setDuelPairs({{a.guid,v.guid}});
        const uint32_t lock=knownAbility(g,19244),bite=knownAbility(g,54049);
        for(unsigned k=0;k<8;++k)g.tick(.25f,live);
        reflector(v);
        expect(g.execute(v,{LocalAction::CastSpell,a.guid,133},live,e)&&v.castingSpellId==133,"the opponent casts Fireball ("+e+")");
        expect(g.execute(a,petCommand(pet,v.guid,pet::ActionType::Disabled,lock),live,e),"Spell Lock at the reflecting character ("+e+")");
        expect(reflectedBy(g,v,lock)&&!reflectorCharged(v),"is reflected, the charge spent");
        expect(v.castingSpellId==133&&!holds(v,24259),"the Fireball goes on and no silence holds the character");
        reflector(v);
        petOf(g).x=v.x-1.5f;petOf(g).y=v.y;
        for(unsigned k=0;k<16;++k)g.tick(.25f,live); // past the reflected Spell Lock's 3 s silence on the felhunter (Shadow Bite: PreventionType SILENCE)
        petOf(g).x=v.x-1.5f;petOf(g).y=v.y;
        expect(g.execute(a,petCommand(pet,v.guid,pet::ActionType::Disabled,bite),live,e),"Shadow Bite at the reflecting character ("+e+")");
        expect(!reflectedBy(g,v,bite)&&reflectorCharged(v)&&spellEvents(g,pet,v.guid,bite,LocalCombatEventKind::SpellDamage)==1,"an ability: never reflected, it resolves at the character");
    }
    {
        LocalGameplay g;install(g);g.seedGameObjectRandom(59);std::string e;g.setHumanRatingRatios(ratios(),e);
        auto a=caster(1,9,712),v=opponent(2);a.inventory.push_back({6265,1});v.x=10.f;
        std::vector<LocalRealmPlayer*> live{&a,&v};
        const uint64_t pet=summonPet(g,a,live,712);if(!pet)return;
        for(unsigned k=0;k<20;++k)g.tick(.25f,live);
        g.setDuelPairs({{a.guid,v.guid}});reflector(v);
        const auto mana=petOf(g).power;
        expect(g.execute(a,petCommand(pet,v.guid,pet::ActionType::Disabled,6358),live,e),"Seduction is begun at the reflecting character ("+e+")");
        for(unsigned k=0;k<8;++k)g.tick(.25f,live);
        expect(!holds(v,6358)&&reflectorCharged(v),"the reflection cancels it: no stun, the charge kept");
        expect(petOf(g).power>=mana,"and no mana is taken");
    }
}
// 4 the Voidwalker's Suffering and Sacrifice with a character for the victim.
static void voidwalker() {
    LocalGameplay g;install(g);g.seedGameObjectRandom(61);std::string e;g.setHumanRatingRatios(ratios(),e);
    auto a=caster(1,9,697),v=opponent(2);a.inventory.push_back({6265,1});
    std::vector<LocalRealmPlayer*> live{&a,&v};
    const uint64_t pet=summonPet(g,a,live,697);if(!pet)return;
    petOf(g).spellBook.autocast.clear();
    g.setDuelPairs({{a.guid,v.guid}});
    const uint32_t suffering=knownAbility(g,17735),sacrifice=knownAbility(g,7812);
    expect(suffering&&sacrifice,"the Voidwalker knows Suffering and Sacrifice");
    const auto* rank=gContent->spell(suffering);
    expect(useAt(g,a,live,pet,v.x,v.y,v.guid,suffering,e)&&spellEvents(g,pet,pet,suffering,LocalCombatEventKind::SpellCast)==1,"Suffering with the character for the victim ("+e+")");
    g.tick(.25f,live);
    expect(!rank||!rank->debuffHitChancePct||holds(v,suffering),"its MOD_HIT_CHANCE holds the character");
    expect(useAt(g,a,live,pet,v.x,v.y,v.guid,sacrifice,e)&&spellEvents(g,pet,a.guid,sacrifice,LocalCombatEventKind::SpellCast)==1,"Sacrifice shields the warlock ("+e+")");
}
// 5 Felguard Cleave at a creature chains onto the duel opponent beside it.
static void felguardCleaveFromCreature() {
    LocalGameplay g;install(g);g.seedGameObjectRandom(67);std::string e;g.setHumanRatingRatios(ratios(),e);
    auto a=caster(1,9,30146),v=opponent(2);a.inventory.push_back({6265,1});v.x=8.f;
    std::vector<LocalRealmPlayer*> live{&a,&v};
    const uint64_t pet=summonPet(g,a,live,30146);if(!pet)return;
    petOf(g).spellBook.autocast.clear();
    g.setDuelPairs({{a.guid,v.guid}});
    const uint32_t cleave=knownAbility(g,30213);
    LocalRealmNpc n=rewardNpc(500);n.health=n.maxHealth=100000;n.level=80;n.x=v.x;n.y=1.5f;n.homeX=n.x;n.homeY=n.y;n.attackTimer=1000000;
    g.setRemoteNpcs({n});
    expect(useAt(g,a,live,pet,n.x,n.y,n.guid,cleave,e),"Cleave at the creature ("+e+")");
    unsigned onCreature=0,onCharacter=0;
    for(const auto& ev:g.combatEvents())if(ev.source==pet&&ev.spell==cleave){if(ev.target==n.guid)++onCreature;if(ev.target==v.guid)++onCharacter;}
    expect(onCreature==1&&onCharacter==1,"and chains onto the character beside it ("+std::to_string(onCharacter)+")");
}
// The Greater Fire Elemental's Fire Nova 12470 and Fire Shield 13376 carry SPELL_ATTR1_NO_REFLECTION: never turned back at it.
static void fireElementalNoReflection() {
    LocalGameplay g;install(g);g.seedGameObjectRandom(71);std::string e;g.setHumanRatingRatios(ratios(),e);
    auto a=caster(1,7,2894),v=opponent(2);v.x=3.f;
    std::vector<LocalRealmPlayer*> live{&a,&v};
    g.setDuelPairs({{a.guid,v.guid}});
    if(!summonPet(g,a,live,2894))return;
    expect(g.execute(a,{LocalAction::Attack,v.guid},live,e),"the shaman attacks the duel opponent ("+e+")");a.x=0;
    bool area=false,turned=false;
    for(unsigned k=0;k<120;++k){reflector(v);g.tick(.25f,live);
        for(const auto& ev:g.combatEvents())if(ev.target==v.guid&&(ev.spell==12470||ev.spell==13376)&&ev.kind==LocalCombatEventKind::SpellDamage)area=true;
        turned=turned||reflectedBy(g,v,12470)||reflectedBy(g,v,13376);}
    expect(area,"Fire Shield / Fire Nova reach the reflecting character");
    expect(!turned,"and neither is reflected");
}
// ---- P4 package 4 rest: the pet's own auras from its reflected spells (local_pet_held_auras.inc) and Thunderstomp at its target ----
static std::optional<LocalGameplay::PetHeldAuraView> held(const LocalGameplay& g,uint64_t pet,uint32_t spell,uint8_t kind) {
    for(const auto& h:g.petHeldAuras(pet))if(h.spell==spell&&h.kind==kind)return h;
    return std::nullopt;
}
// SPELL_MISS_REFLECT lands every aura of the ability on the pet, the pet its caster: Acid Spit's MOD_RESISTANCE_PCT (two stacks),
// Lava Breath's and Poison Spit's MOD_CASTING_SPEED_NOT_STACK, Fire Breath's / Poison Spit's / Venom Web Spray's PERIODIC_DAMAGE
// ticking at the hyena, Soothing Kiss's MOD_MELEE_HASTE.
static void hunterPetReflectedAuras() {
    LocalGameplay g;install(g);g.seedGameObjectRandom(73);std::string e;g.setHumanRatingRatios(ratios(),e);
    auto a=caster(1,3,1515),v=opponent(2);
    std::vector<LocalRealmPlayer*> live{&a,&v};
    const uint64_t pet=tamedHyena(g,a,v,live);if(!pet)return;
    for(const uint32_t s:{55753u,58604u,55485u,55557u,55509u})teach(g,s);
    const auto reflectAt=[&](uint32_t spell,const char* what) {
        reflector(v);petOf(g).health=petOf(g).maxHealth;
        const bool used=useAt(g,a,live,pet,v.x,v.y,v.guid,spell,e);
        expect(used&&reflectedBy(g,v,spell),std::string(what)+" is reflected at the hyena ("+e+")");
    };
    reflectAt(55753,"Acid Spit");
    auto acid=held(g,pet,55753,3);
    expect(acid&&acid->amount==-10&&acid->stacks==1,"its MOD_RESISTANCE_PCT -10 % holds the hyena ("+std::to_string(acid?acid->amount:0)+")");
    for(unsigned k=0;k<40;++k)g.tick(.25f,live); // the 10 s cooldown
    reflectAt(55753,"Acid Spit again");
    acid=held(g,pet,55753,3);
    expect(acid&&acid->stacks==2,"and stacks to its StackAmount 2");
    reflectAt(58604,"Lava Breath");
    const auto lava=held(g,pet,58604,4);
    expect(lava&&lava->amount==-25&&lava->dispel==1,"its MOD_CASTING_SPEED_NOT_STACK -25 % (magic) holds the hyena");
    reflectAt(55485,"Fire Breath");
    expect(held(g,pet,55485,2).has_value(),"its PERIODIC_DAMAGE holds the hyena");
    const auto ticks=[&](uint32_t spell){return spellEvents(g,pet,pet,spell,LocalCombatEventKind::PeriodicDamage);};
    for(unsigned k=0;k<12;++k)g.tick(.25f,live);
    expect(ticks(55485)>=1,"and ticks at it, the hyena its caster ("+std::to_string(ticks(55485))+")");
    reflectAt(55557,"Poison Spit");
    expect(held(g,pet,55557,2)&&held(g,pet,55557,4),"its damage over time and its cast speed both hold the hyena");
    reflectAt(55509,"Venom Web Spray");
    expect(held(g,pet,55509,2).has_value(),"its PERIODIC_DAMAGE holds the hyena");
    for(unsigned k=0;k<160;++k)g.tick(.25f,live);
    expect(!held(g,pet,55509,2)&&!held(g,pet,55753,3),"each ends with its duration");
}
// Spell Lock reflected silences the felhunter itself (24259): Devour Magic (PreventionType SILENCE) is refused until it ends; Lava
// Breath reflected leaves a harmful magic aura on it, and Devour Magic reflected at the felhunter takes it off and heals it (19658),
// the character's own Power Word: Fortitude untouched.
static void felhunterReflectedAuras() {
    LocalGameplay g;install(g);g.seedGameObjectRandom(79);std::string e;g.setHumanRatingRatios(ratios(),e);
    auto a=caster(1,9,691),v=opponent(2);a.inventory.push_back({6265,1});
    std::vector<LocalRealmPlayer*> live{&a,&v};
    const uint64_t pet=summonPet(g,a,live,691);if(!pet)return;
    petOf(g).spellBook.autocast.clear();
    g.setDuelPairs({{a.guid,v.guid}});
    LocalStatAura fort;fort.spellId=48161;fort.remainingMs=600000;fort.mapId=v.mapId;fort.instanceId=v.instanceId;fort.casterGuid=v.guid;
    v.statAuras.push_back(fort);
    const uint32_t devour=knownAbility(g,19505),lock=knownAbility(g,19244);
    reflector(v);
    expect(useAt(g,a,live,pet,v.x,v.y,v.guid,lock,e)&&reflectedBy(g,v,lock),"Spell Lock is reflected at the felhunter ("+e+")");
    expect(held(g,pet,24259,1).has_value(),"its 24259 MOD_SILENCE holds the felhunter");
    for(unsigned k=0;k<6;++k)g.tick(.25f,live); // past the GCD, inside the 3 s
    petOf(g).x=v.x-1.5f;petOf(g).y=v.y;petOf(g).power=petOf(g).maxPower;
    expect(held(g,pet,24259,1)&&!g.execute(a,petCommand(pet,v.guid,pet::ActionType::Disabled,devour),live,e),"silenced, it cannot cast Devour Magic ("+e+")");
    for(unsigned k=0;k<10;++k)g.tick(.25f,live);
    expect(!held(g,pet,24259,1),"the silence ends after its 3 s");
    teach(g,58604);reflector(v);
    expect(useAt(g,a,live,pet,v.x,v.y,v.guid,58604,e)&&held(g,pet,58604,4),"Lava Breath reflected leaves its magic slow on the felhunter ("+e+")");
    reflector(v);
    petOf(g).health=petOf(g).maxHealth/2;const auto before=petOf(g).health;
    expect(useAt(g,a,live,pet,v.x,v.y,v.guid,devour,e)&&reflectedBy(g,v,devour),"Devour Magic is reflected at the felhunter ("+e+")");
    expect(!held(g,pet,58604,4),"and dispels the felhunter's own harmful magic aura");
    expect(petOf(g).health>before,"19658 heals it ("+std::to_string(petOf(g).health)+" > "+std::to_string(before)+")");
    bool fortitude=false;for(const auto& s:v.statAuras)if(s.spellId==48161&&s.remainingMs)fortitude=true;
    expect(fortitude,"the character keeps its Power Word: Fortitude");
    // Soothing Kiss 27275 (a succubus rank, written into the felhunter's book): its MOD_MELEE_HASTE -10 % on the felhunter.
    teach(g,27275);reflector(v);
    expect(useAt(g,a,live,pet,v.x,v.y,v.guid,27275,e)&&reflectedBy(g,v,27275),"Soothing Kiss is reflected at the felhunter ("+e+")");
    const auto kiss=held(g,pet,27275,5);
    expect(kiss&&kiss->amount==-10&&kiss->dispel==1,"its MOD_MELEE_HASTE -10 % (magic) holds the felhunter");
}
// Thunderstomp 63900 (TARGET_DEST_TARGET_ENEMY + TARGET_UNIT_DEST_AREA_ENEMY, RangeIndex 2): at a creature in the pet's melee reach,
// its 8 yd area is centred on that creature - a second creature fighting the hunter 7.5 yd beyond it (9 yd from the pet) is hit.
static void thunderstompCentre() {
    LocalGameplay g;install(g);g.seedGameObjectRandom(83);std::string e;g.setHumanRatingRatios(ratios(),e);
    auto a=caster(1,3,1515),v=opponent(2);
    std::vector<LocalRealmPlayer*> live{&a,&v};
    const uint64_t pet=tamedHyena(g,a,v,live);if(!pet)return;
    g.setDuelPairs({});teach(g,63900);
    LocalRealmNpc n=rewardNpc(500);n.health=n.maxHealth=100000;n.level=80;n.x=n.homeX=20.f;n.y=n.homeY=10.f;n.attackTimer=1000000;
    LocalRealmNpc m=n;m.guid=501;m.x=m.homeX=27.5f;
    g.setRemoteNpcs({n,m});
    for(unsigned k=0;k<8;++k)g.tick(.25f,live);
    for(auto& x:const_cast<std::vector<LocalRealmNpc>&>(g.npcs())){if(x.guid==501){x.x=27.5f;x.threat={{a.guid,100}};}if(x.guid==500)x.x=20.f;x.y=10.f;}
    auto& p=petOf(g);p.power=p.maxPower;p.x=18.5f;p.y=10.f;p.z=0;
    expect(g.execute(a,petCommand(pet,500,pet::ActionType::Disabled,63900),live,e),"Thunderstomp at the creature beside the hyena ("+e+")");
    unsigned near=0,far=0;
    for(const auto& ev:g.combatEvents())if(ev.source==pet&&ev.spell==63900){if(ev.target==500)++near;if(ev.target==501)++far;}
    expect(near==1&&far==1,"its area around the target reaches the creature beyond it ("+std::to_string(near)+", "+std::to_string(far)+")");
}
int main(int argc,char** argv) {
    std::cout.setf(std::ios::unitbuf);
    if(argc<2){std::cerr<<"usage: local_pvp_pet_test DBCDIR\n";return 2;}
    std::map<std::string,pipeline::DBCFile> tables;
    for(const auto* name:{"Spell","SpellRange","SpellCastTimes","SpellDuration","SpellIcon","SkillLineAbility","SkillLine","Talent","TalentTab","SpellRuneCost","SpellRadius","SummonProperties"}){
        std::ifstream f(std::filesystem::path(argv[1])/(std::string(name)+".dbc"),std::ios::binary);std::vector<uint8_t> b{std::istreambuf_iterator<char>(f),{}};
        if(!tables[name].load(b)){std::cerr<<"missing "<<name<<".dbc\n";return 2;}}
    auto t=[&](const char* n){return &tables.at(n);};
    auto all=importClientStarterSpells(t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),t("SpellIcon"),t("SkillLineAbility"),t("SkillLine"),t("Talent"),t("SpellRuneCost"),t("SpellRadius"),t("SummonProperties"));
    for(uint32_t row=0;row<t("Spell")->getRecordCount();++row)
        if(const auto value=localPetSpellAutocastMetadata(*t("Spell"),row,t("Spell")->getUInt32(row,0)))all.petSpellAutocastMetadata.emplace_back(t("Spell")->getUInt32(row,0),*value);
    std::sort(all.petSpellAutocastMetadata.begin(),all.petSpellAutocastMetadata.end());
    game::detail::importClientTalents(all,t("Talent"),t("TalentTab"),t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),t("SpellIcon"),t("SpellRuneCost"),t("SpellRadius"));
    gContent=rewardContent();
    {LocalItemDefinition shard;shard.id=6265;shard.name="Soul Shard";shard.stack=32;gContent->items.push_back(shard);
     LocalNpcDefinition image;image.id=kLocalMirrorImageEntry;image.name="Mirror Image";image.health=4000;image.level=80;gContent->npcs.push_back(image);
     LocalNpcDefinition guardian=image;guardian.id=38391;guardian.name="Val'kyr Guardian";gContent->npcs.push_back(guardian);
     // P4 the tamed hyena (family 25) and the Greater Fire Elemental with its totem.
     LocalNpcDefinition hyena=image;hyena.id=4127;hyena.name="Hyena";hyena.hostile=true;gContent->npcs.push_back(hyena);
     LocalNpcDefinition elemental=image;elemental.id=15438;elemental.name="Greater Fire Elemental";gContent->npcs.push_back(elemental);
     LocalNpcDefinition totem=image;totem.id=15439;totem.name="Fire Elemental Totem";gContent->npcs.push_back(totem);
     std::sort(gContent->npcs.begin(),gContent->npcs.end(),[](auto& x,auto& y){return x.id<y.id;});}
    // The Fire Elemental Totem's tool (TotemCategory) is the fixture's concern, not the guardian's: none is asked here.
    for(auto& d:all.spells)if(d.id==2894)d.totemCategories={};
    // Nibelung's 71843 cast by hand here (the item's proc in the realm).
    for(auto& d:all.spells)if(d.id==71843){d.triggeredOnly=false;d.itemSpell=false;d.allowableClasses=1u<<4;}
    std::set<uint32_t> seen;gContent->spells.clear();
    for(const auto& d:all.spells)if(seen.insert(d.id).second)gContent->spells.push_back(d);
    std::sort(gContent->spells.begin(),gContent->spells.end(),[](auto& x,auto& y){return x.id<y.id;});
    gImport=all;shadowfiend();imp();felhunter();mirrorImage();impReflectAndFear();felhunterLockAndDevour();succubus();felguard();valkyr();
    kind30Hits();hunterPetReflection();hunterPetSelfAndArea();hunterPetHoles();demonReflection();voidwalker();felguardCleaveFromCreature();fireElementalNoReflection();
    hunterPetReflectedAuras();felhunterReflectedAuras();thunderstompCentre();
    std::cout<<(failures?"FAIL ":"PASS ")<<"local PvP pet: Shadowfiend, the Imp, the Felhunter, the Succubus, the Felguard, the Voidwalker, a hyena, Mirror Image, the "
             "Val'kyr and the Fire Elemental against a duel opponent ("<<failures<<" failures)\n";
    return failures?1:0;
}
