// P4 the charm system (AzerothCore 4e80596): Mind Control 605 between characters (AuraEffect::HandleModPossess ->
// Unit::SetCharmedBy CHARM_TYPE_POSSESS / RemoveCharmedBy - local_character_charm.inc), Mind Control at a creature (4.372),
// AOE_CHARM / CHARM_TYPE_CONVERT on a creature (Critter Bites 57388) and spell_item_mind_amplify_dish (Mind Amplification Dish
// 67799: its charm 26740 - MOD_CHARM after SpellInfoCorrections -, the backfire on the user, Mental Battle 67810 / Dullard 67809, no effect on an elite).
// usage: local_character_charm_test DBCDIR
#include "local_group_rewards_fixture.hpp"
#include "game/local_aura_presentation.hpp"
#include "game/local_spell_import.hpp"
#include "game/local_human_ratings.hpp"
#include "game/local_equipment.hpp"
#include "game/local_melee.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <set>
using namespace wowee;using namespace wowee::game;
static int failures=0;
static void expect(bool ok,const std::string& what){std::cout<<(ok?"ok   ":"FAIL ")<<what<<'\n';if(!ok)++failures;}
static std::vector<LocalHumanRatingRatio> ratios(){std::vector<LocalHumanRatingRatio> r;
    for(unsigned c=1;c<=11;++c)if(c!=10)for(unsigned l=1;l<=80;++l)r.push_back({uint8_t(c),uint8_t(l),{.25f,.5f,.75f}});return r;}
static std::shared_ptr<LocalWorldContent> gContent;
static void install(LocalGameplay& g){g.useContent(gContent);std::string e;g.setHumanRatingRatios(ratios(),e);}
static LocalRealmPlayer priest(uint64_t guid){
    auto p=rewardPlayer(guid);p.classId=5;p.race=1;p.level=80;p.resourceType=LocalResourceType::Mana;p.maxMana=p.mana=50000;
    p.health=p.maxHealth=50000;p.knownSpells={605};p.orientation=0;return p;
}
static LocalRealmPlayer warrior(uint64_t guid){
    auto v=rewardPlayer(guid);v.classId=1;v.race=2;v.level=80;v.resourceType=LocalResourceType::Rage;v.health=v.maxHealth=100000;
    v.x=6.f;v.orientation=3.14159265f;v.knownSpells={1};return v;
}
static bool possessed(const LocalRealmPlayer& v){return (localPlayerControl(v)&64u)!=0;}
static void tickFor(LocalGameplay& g,float seconds,const std::vector<LocalRealmPlayer*>& live){for(float t=0;t<seconds;t+=.25f)g.tick(.25f,live);}
// Cast Mind Control and let its 3 s cast finish.
static bool castMindControl(LocalGameplay& g,LocalRealmPlayer& a,LocalRealmPlayer& v,const std::vector<LocalRealmPlayer*>& live,std::string& e){
    a.globalCooldownMs=0;
    if(!g.execute(a,{LocalAction::CastSpell,v.guid,605},live,e))return false;
    for(unsigned k=0;k<16&&a.castingSpellId==605&&!a.castChanneling;++k)g.tick(.25f,live);
    return a.castChanneling&&a.castingSpellId==605;
}
static void mindControlInDuel(){
    LocalGameplay g;install(g);g.seedGameObjectRandom(11);
    auto a=priest(1),v=warrior(2);std::vector<LocalRealmPlayer*> live{&a,&v};
    std::string e;
    expect(!g.execute(a,{LocalAction::CastSpell,v.guid,605},live,e),"outside a duel or PvP Mind Control is refused at a character ("+e+")");
    g.setDuelPairs({{a.guid,v.guid}});
    const bool held=castMindControl(g,a,v,live,e);
    expect(held,"Mind Control 605 at the duel opponent: the channel holds it ("+e+")");
    expect(possessed(v),"the opponent is possessed (control kind 11: localPlayerControl 64)");
    const auto view=std::find_if(v.harmfulAuras.begin(),v.harmfulAuras.end(),[](const auto& h){return h.controlKind==11;});
    expect(view!=v.harmfulAuras.end()&&view->casterGuid==a.guid&&view->remainingMs<=10000,"its aura is the priest's, at most the PvP limit of 10 s (DIMINISHING_MIND_CONTROL)");
    // SetClientControl(victim, false): nothing of its own.
    v.knownSpells={1};
    expect(!g.execute(v,{LocalAction::CastSpell,a.guid,1},live,e)&&e=="Can't do that while charmed","the possessed character casts nothing ("+e+")");
    expect(!g.execute(v,{LocalAction::Attack,a.guid,0},live,e),"nor attacks ("+e+")");
    // The charmer steers it (PossessMove), at most a second of its run (x1.5) a step.
    const auto revision=v.positionRevision;
    LocalRealmCommand move{LocalAction::PossessMove};move.hasDest=true;move.destX=v.x+3.f;move.destY=v.y;move.destZ=v.z;move.vehicleAimYaw=0.f;
    expect(g.execute(a,move,live,e)&&v.x>8.9f&&v.positionRevision!=revision,"the priest moves it 3 yd ("+e+")");
    move.destX=v.x+40.f;
    expect(!g.execute(a,move,live,e)&&e=="Moved too far","a 40 yd step is refused ("+e+")");
    // GetCharmerOrOwnerOrSelf: the possessed character never attacks its charmer (the possess bar's attack).
    expect(!g.execute(a,{LocalAction::Attack,a.guid,0},live,e),"the possess bar's attack at the priest itself is refused ("+e+")");
    // A hostile creature: the possess bar's COMMAND_ATTACK sets the character's victim.
    LocalRealmNpc n=rewardNpc(500);n.health=n.maxHealth=100000;n.level=80;n.x=n.homeX=9.f;n.attackTimer=1000000;
    g.setRemoteNpcs({n});
    expect(g.execute(a,{LocalAction::Attack,500,0},live,e)&&v.attackTarget==500&&a.attackTarget==0,"the possess bar's attack at a creature: the possessed character attacks it ("+e+")");
    // The aura's PvP limit ends the charm: RemoveCharmedBy, the channel with it.
    tickFor(g,10.5f,live);
    expect(!possessed(v)&&!(a.castChanneling&&a.castingSpellId==605),"after the 10 s PvP limit the possession and the channel end");
    expect(v.attackTarget==0,"RemoveCharmedBy: AttackStop");
    // DIMINISHING_MIND_CONTROL: the second within 15 s lasts half.
    a.cooldowns.clear();a.mana=a.maxMana;
    expect(castMindControl(g,a,v,live,e),"Mind Control again ("+e+")");
    const auto again=std::find_if(v.harmfulAuras.begin(),v.harmfulAuras.end(),[](const auto& h){return h.controlKind==11;});
    expect(again!=v.harmfulAuras.end()&&again->remainingMs<=5000,"the second lasts at most 5 s (diminished)");
    // The priest moving ends the channel (ChannelInterruptFlags MOVE) and the charm.
    a.x+=2.f;g.tick(.25f,live);g.tick(.25f,live);
    expect(!possessed(v)&&!a.castChanneling,"the priest's move ends the channel and the possession");
}
// P4 Unit::Kill / Unit::DealDamage reward GetCharmerOrOwnerPlayerOrPlayerItself: what the possessed character kills pays its
// charmer (experience, quest credit, the loot tap), not itself.
// GERATEN: written without running (no suites in this phase): the possessed warrior fixture has no weapon, so the swing damage may need a weapon item.
static void charmKillCredit(){
    LocalGameplay g;install(g);g.seedGameObjectRandom(11);
    auto a=priest(1),v=warrior(2);std::vector<LocalRealmPlayer*> live{&a,&v};
    std::string e;g.setDuelPairs({{a.guid,v.guid}});
    if(!castMindControl(g,a,v,live,e)){expect(false,"Mind Control holds the duel opponent for the kill ("+e+")");return;}
    LocalRealmNpc n=rewardNpc(500);n.health=n.maxHealth=1;n.x=n.homeX=7.f;n.lootOwner=0;n.attackTimer=1000000;
    g.setRemoteNpcs({n});
    const auto xpBefore=a.xp;const auto vXp=v.xp;
    expect(g.execute(a,{LocalAction::Attack,500,0},live,e)&&v.attackTarget==500,"the possessed character attacks the creature ("+e+")");
    tickFor(g,6.f,live);
    expect(!g.npcs().empty()&&g.npcs()[0].dead,"the possessed character's blow kills it");
    expect(a.xp>xpBefore&&v.xp==vXp,"the experience goes to the charmer, not to the possessed character");
    expect(!a.quests.empty()&&!a.quests[0].progress.empty()&&a.quests[0].progress[0]==1&&v.quests[0].progress[0]==0,"and so does the quest credit");
    expect(!g.npcs().empty()&&g.npcs()[0].lootOwner==a.guid,"the creature's loot tap is the charmer's (SetLootRecipient)");
}
static void mindControlLevelCap(){
    LocalGameplay g;install(g);g.seedGameObjectRandom(5);
    auto a=priest(1),v=warrior(2);a.level=40;v.level=80;std::vector<LocalRealmPlayer*> live{&a,&v};
    g.setDuelPairs({{a.guid,v.guid}});std::string e;
    expect(!g.execute(a,{LocalAction::CastSpell,v.guid,605},live,e)&&e=="Target is too high level","a level 40 priest cannot possess a level 80 character ("+e+")");
}
static void mindControlCreature(){
    LocalGameplay g;install(g);g.seedGameObjectRandom(3);
    auto a=priest(1);std::vector<LocalRealmPlayer*> live{&a};
    LocalRealmNpc n=rewardNpc(600);n.health=n.maxHealth=100000;n.level=70;n.x=n.homeX=8.f;n.attackTimer=1000000;
    g.setRemoteNpcs({n});std::string e;
    expect(g.execute(a,{LocalAction::CastSpell,600,605},live,e),"Mind Control at a creature ("+e+")");
    for(unsigned k=0;k<16&&!a.castChanneling;++k)g.tick(.25f,live);
    tickFor(g,2.f,live);
    const bool minion=std::any_of(g.pets().begin(),g.pets().end(),[&](const auto& p){return p.ownerGuid==a.guid&&p.summonSpellId==605&&!p.dead;});
    expect(minion&&a.castChanneling&&a.castingSpellId==605,"the creature serves while the channel holds it (4.372)");
}
static void critterBites(){
    for(const uint32_t entry:{721u,6u}) {
        LocalGameplay g;install(g);g.seedGameObjectRandom(9);
        auto u=rewardPlayer(1);u.race=1;u.classId=1;u.level=80;u.health=u.maxHealth=10000;u.inventory={{43004,1}};
        std::vector<LocalRealmPlayer*> live{&u};
        LocalRealmNpc m=rewardNpc(700);m.entry=entry;m.level=1;m.health=m.maxHealth=50;m.x=m.homeX=5.f;m.hostile=false;
        g.setRemoteNpcs({m});std::string e;
        const bool used=g.execute(u,{LocalAction::UseItem,700,43004},live,e);
        for(unsigned k=0;k<8;++k)g.tick(.25f,live);
        const auto it=std::find_if(g.pets().begin(),g.pets().end(),[&](const auto& p){return p.ownerGuid==u.guid&&p.summonSpellId==57388;});
        if(entry==721) {
            expect(used&&it!=g.pets().end(),"Critter Bites 57388 converts the rabbit (AOE_CHARM: CHARM_TYPE_CONVERT) ("+e+")");
            if(it!=g.pets().end())expect(it->kind==LocalPetKind::Guardian&&it->react==LocalPetReact::Passive&&it->remainingMs>170000&&it->remainingMs<=180000,
                                         "a following guardian for 3 min, pacified (MOD_PACIFY: no swing)");
        } else expect(it==g.pets().end(),"a humanoid is no critter: Critter Bites converts nothing ("+e+")");
    }
}
static void mindAmplificationDish(){
    bool charmed=false,backfired=false,failed=false;
    for(uint32_t seed=1;seed<=200&&!(charmed&&backfired&&failed);++seed) {
        LocalGameplay g;install(g);g.seedGameObjectRandom(seed*7919u);
        auto u=rewardPlayer(1);u.race=1;u.classId=1;u.level=80;u.health=u.maxHealth=10000;u.inventory={{48945,1}};u.professions.push_back({202,450,450,0});
        for(size_t slot=0;slot<u.equipment.size();++slot)if(localEquipmentFits(1,0,slot)){u.equipment[slot]=48945;break;}
        std::vector<LocalRealmPlayer*> live{&u};
        LocalRealmNpc m=rewardNpc(800);m.entry=6;m.level=5;m.health=m.maxHealth=100000;m.x=m.homeX=10.f;m.hostile=true;m.attackTimer=1000000;
        g.setRemoteNpcs({m});std::string e;
        if(!g.execute(u,{LocalAction::UseItem,800,48945},live,e)){expect(false,"the dish is used ("+e+")");return;}
        for(unsigned k=0;k<8;++k)g.tick(.25f,live);
        const bool minion=std::any_of(g.pets().begin(),g.pets().end(),[&](const auto& p){return p.ownerGuid==u.guid&&p.summonSpellId==26740&&!p.dead;});
        const bool controlled=std::any_of(u.harmfulAuras.begin(),u.harmfulAuras.end(),[](const auto& a){return a.controlKind==6&&a.spellId==26740;});
        const bool dullard=std::any_of(u.statAuras.begin(),u.statAuras.end(),[](const auto& a){return a.spellId==67809&&a.remainingMs;});
        const auto* n=g.npcs().empty()?nullptr:&g.npcs().front();
        const bool battle=n&&std::any_of(n->controls.begin(),n->controls.end(),[](const auto& c){return c.spellId==67810&&c.remainingMs;});
        if(minion+controlled+(dullard||battle)>1)expect(false,"one outcome per use (seed "+std::to_string(seed)+")");
        charmed|=minion;backfired|=controlled;failed|=dullard||battle;
    }
    expect(charmed,"the dish charms the humanoid (26740: MOD_CHARM after SpellInfoCorrections)");
    expect(backfired,"or, 5 %, the humanoid charms the user (a creature's MOD_CHARM on a character: control 6)");
    expect(failed,"or, 30 %, Mental Battle 67810 at it or Dullard 67809 on the user");
    // "little protection": nothing at an elite.
    LocalGameplay g;install(g);
    auto u=rewardPlayer(1);u.race=1;u.classId=1;u.level=80;u.health=u.maxHealth=10000;u.inventory={{48945,1}};u.professions.push_back({202,450,450,0});
    for(size_t slot=0;slot<u.equipment.size();++slot)if(localEquipmentFits(1,0,slot)){u.equipment[slot]=48945;break;}
    std::vector<LocalRealmPlayer*> live{&u};
    LocalRealmNpc m=rewardNpc(801);m.entry=234;m.level=50;m.health=m.maxHealth=100000;m.x=m.homeX=10.f;m.hostile=true;m.attackTimer=1000000;
    g.setRemoteNpcs({m});std::string e;
    expect(localNpcRank(234)>0,"Marshal Gryan Stoutmantle (234) is an elite");
    g.execute(u,{LocalAction::UseItem,801,48945},live,e);
    for(unsigned k=0;k<8;++k)g.tick(.25f,live);
    expect(g.pets().empty()&&u.harmfulAuras.empty(),"an elite: nothing happens");
}
int main(int argc,char** argv){
    std::cout.setf(std::ios::unitbuf);
    if(argc<2){std::cerr<<"usage: local_character_charm_test DBCDIR\n";return 2;}
    std::map<std::string,pipeline::DBCFile> tables;
    for(const auto* name:{"Spell","SpellRange","SpellCastTimes","SpellDuration","SpellIcon","SkillLineAbility","SkillLine","Talent","TalentTab","SpellRuneCost","SpellRadius","SummonProperties"}){
        std::ifstream f(std::filesystem::path(argv[1])/(std::string(name)+".dbc"),std::ios::binary);std::vector<uint8_t> b{std::istreambuf_iterator<char>(f),{}};
        if(!tables[name].load(b)){std::cerr<<"missing "<<name<<".dbc\n";return 2;}}
    auto t=[&](const char* n){return &tables.at(n);};
    auto all=importClientStarterSpells(t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),t("SpellIcon"),t("SkillLineAbility"),t("SkillLine"),t("Talent"),t("SpellRuneCost"),t("SpellRadius"),t("SummonProperties"));
    const auto find=[&](uint32_t id)->const LocalSpellDefinition*{for(const auto& d:all.spells)if(d.id==id&&!d.npcOnly)return &d;return nullptr;};
    for(const uint32_t id:{605u,57388u,67799u,26740u,67810u,67809u}) {
        const auto* d=find(id);std::string why;for(const auto& r:all.itemAudit)if(r.id==id)why+=" "+r.status;
        expect(d&&d->unsupportedReason.empty(),"spell "+std::to_string(id)+" admitted"+(d?" "+d->unsupportedReason:" (missing:"+why+")"));
    }
    if(const auto* d=find(57388))expect(d->charmConvert&&d->charmConvertPacify&&d->enslaveMaxLevel==30,"57388: AOE_CHARM up to level 30 and MOD_PACIFY");
    if(const auto* d=find(26740))expect(!d->charmConvert&&d->enslaveNoPet&&d->enslaveMaxLevel==100&&d->durationMs==10000,"26740: MOD_CHARM (SpellInfoCorrections) up to level 100 for 10 s");
    gContent=rewardContent();
    {LocalItemDefinition it;it.id=43004;it.name="Critter Bites";it.stack=20;gContent->items.push_back(it);
     LocalItemDefinition cap;cap.id=48945;cap.name="Gnomish Thinking Cap";cap.inventoryType=1;cap.stack=1;gContent->items.push_back(cap);
     std::sort(gContent->items.begin(),gContent->items.end(),[](auto& x,auto& y){return x.id<y.id;});
     LocalNpcDefinition rabbit;rabbit.id=721;rabbit.name="Rabbit";rabbit.health=50;rabbit.level=1;gContent->npcs.push_back(rabbit);
     LocalNpcDefinition kobold=rabbit;kobold.id=6;kobold.name="Kobold Vermin";kobold.hostile=true;gContent->npcs.push_back(kobold);
     LocalNpcDefinition jade=kobold;jade.id=234;jade.name="Gryan Stoutmantle";gContent->npcs.push_back(jade);
     std::sort(gContent->npcs.begin(),gContent->npcs.end(),[](auto& x,auto& y){return x.id<y.id;});}
    std::set<uint32_t> seen;gContent->spells.clear();
    for(const auto& d:all.spells)if(seen.insert(d.id).second)gContent->spells.push_back(d);
    std::sort(gContent->spells.begin(),gContent->spells.end(),[](auto& x,auto& y){return x.id<y.id;});
    mindControlInDuel();charmKillCredit();mindControlLevelCap();mindControlCreature();critterBites();mindAmplificationDish();
    std::cout<<(failures?"FAIL ":"PASS ")<<"local character charm: Mind Control between characters and at a creature, Critter Bites, the Mind "
             "Amplification Dish ("<<failures<<" failures)\n";
    return failures?1:0;
}
