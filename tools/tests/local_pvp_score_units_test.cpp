#include "game/local_gameplay.hpp"
#include "game/local_pet.hpp"
#include "game/local_totems.hpp"
#include "local_group_rewards_fixture.hpp"
#include <iostream>
using namespace wowee::game;
// Authored maps/spells, actual gameplay producers. Not Original-DBC or PS4.
namespace {
struct Fixture {
    LocalGameplay game;std::shared_ptr<LocalWorldContent> content=rewardContent();
    std::array<LocalRealmPlayer,4> owners;std::vector<LocalRealmPlayer*> players;
    uint32_t world=0;std::string result;
    Fixture() {
        content->spells.clear();
        LocalSpellDefinition hit;hit.id=1;hit.clientSpell=true;hit.damage=hit.damageMax=100;
        hit.range=100;hit.schoolMask=4;hit.sourceDamageClass=1;hit.sourceAlwaysHit=hit.sourceCantCrit=true;
        hit.resourceType=255;content->spells.push_back(hit);
        LocalNpcDefinition beast;beast.id=30;beast.name="Owned beast";beast.health=400;beast.damage=20;
        beast.armor=0;beast.respawnSeconds=30;content->npcs.push_back(beast);
        assert(localTotemCreature(3527)); // Actual pinned Healing Stream creature type.
        auto totemCreature=beast;totemCreature.id=3527;totemCreature.name="Authored healing totem";
        totemCreature.health=5;content->npcs.push_back(totemCreature);
        LocalSpellDefinition summon;summon.id=2;summon.clientSpell=true;summon.summonPetEntry=30;
        summon.summonPetKind=uint8_t(LocalPetKind::Controlled);summon.summonPetEffectSlot=0;
        summon.range=0;summon.resourceType=255;assert(validLocalSummonPet(summon));content->spells.push_back(summon);
        LocalSpellDefinition hot;hot.id=3;hot.clientSpell=true;hot.healPetTarget=true;hot.range=30;
        hot.periodicHeal=hot.periodicHealMax=10;hot.periodicIntervalMs=1000;hot.durationMs=3000;
        hot.resourceType=255;hot.sourceCantCrit=true;content->spells.push_back(hot);
        LocalSpellDefinition totem;totem.id=4;totem.clientSpell=true;totem.durationMs=10000;
        totem.totemSlot=3;totem.totemTarget=42;totem.totemEntry=3527;totem.totemHealth=totem.totemHealthMax=5;
        totem.totemPulseAura=5;totem.totemPulseSpell=6;totem.totemPulseMs=1000;
        totem.resourceType=255;content->spells.push_back(totem);
        LocalSpellDefinition carrier;carrier.id=5;carrier.triggeredOnly=true;carrier.spellFamily=11;
        content->spells.push_back(carrier);
        LocalSpellDefinition pulse;pulse.id=6;pulse.triggeredOnly=true;pulse.areaKind=2;pulse.areaRadius=30;
        pulse.heal=pulse.healMax=20;pulse.totemHealSpell=7;pulse.schoolMask=8;pulse.sourceCantCrit=true;
        content->spells.push_back(pulse);
        LocalSpellDefinition heal;heal.id=7;heal.triggeredOnly=true;heal.sourceNoThreat=true;heal.schoolMask=8;
        content->spells.push_back(heal);
        std::sort(content->npcs.begin(),content->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        game.useContent(content);
        assert(game.setClientMaps({{0,0,0,0,"World"},{559,4,10,0,"Arena"}},result));
        std::vector<LocalPvpMember> members;
        for(size_t i=0;i<owners.size();++i) {
            owners[i]=rewardPlayer(i+1);owners[i].race=1;owners[i].classId=1;owners[i].level=20;
            owners[i].health=owners[i].maxHealth=1000;owners[i].knownSpells={1,2,3,4};
            players.push_back(&owners[i]);members.push_back({i+1,uint8_t(i<2?0:1)});
        }
        assert(game.reservePvpInstance(1,559,true,members,world,result));
        for(auto* player:players)assert(game.transferToPvp(*player,1,{559,world,0,0,0,0},result));
        assert(game.setPvpMatchActive(1,true));
    }
    const LocalPvpScoreRow& score(uint64_t guid=1)const {
        const auto* rows=game.pvpScores(1);assert(rows);
        const auto i=std::find_if(rows->begin(),rows->end(),[&](const auto& row){return row.guid==guid;});
        assert(i!=rows->end());return *i;
    }
    bool cast(uint32_t spell,uint64_t target=0) {
        auto& p=owners[0];p.globalCooldownMs=0;p.cooldowns.clear();p.categoryCooldowns.clear();
        const auto ok=game.execute(p,{LocalAction::CastSpell,target,spell},players,result);
        if(!ok)std::cerr<<"cast "<<spell<<": "<<result<<'\n';return ok;
    }
    void second() {for(unsigned frame=0;frame<4;++frame) {
        for(auto* p:players)p->regenerationTickMs=0;game.tick(.25f,players);
    }}
    LocalRealmNpc enemy(uint32_t health)const {
        auto n=rewardNpc();n.mapId=559;n.instanceId=world;n.health=n.maxHealth=health;
        n.level=20;n.attackTimer=60;n.targetGuid=1;return n;
    }
};
}
int main() {
    std::cout.setf(std::ios::unitbuf);
    {
        Fixture f;f.game.setRemoteNpcs({f.enemy(1000)});assert(f.cast(1,10));
        assert(f.game.npcs().front().health==900&&f.score().damageDone==100);
        auto wounded=f.game.npcs();wounded.front().health=1;f.game.setRemoteNpcs(wounded);
        assert(f.cast(1,10));assert(f.game.npcs().front().dead&&f.score().damageDone==200);
        assert(!f.score().killingBlows&&!f.score().deaths); // NPC death is not a PvP player kill.
        assert(!f.cast(1,10)&&f.score().damageDone==200);
        for(uint64_t guid=2;guid<=4;++guid)assert(!f.score(guid).damageDone);
        std::cout<<"PASS actual player-to-NPC damage, final overkill amount, no NPC PvP killing blow and repeated corpse denial\n";
    }
    {
        Fixture f;f.game.setRemoteNpcs({f.enemy(1)});
        auto saturated=f.game.scriptActionCheckpoint();
        for(uint64_t i=0;i<LocalGameplay::MaxPendingScriptKills;++i)
            saturated.pendingKills.push_back({1000+i,uint32_t(1000+i),0,1});
        f.game.restoreScriptActionCheckpoint(std::move(saturated));
        // The cast can be admitted while its lethal reward commit is refused.
        // The actual victim must remain alive and the ledger must remain zero.
        assert(f.cast(1,10));
        assert(!f.game.npcs().front().dead&&f.game.npcs().front().health==1);
        assert(!f.score().damageDone&&!f.score().killingBlows);
        auto cleared=f.game.scriptActionCheckpoint();cleared.pendingKills.clear();
        f.game.restoreScriptActionCheckpoint(std::move(cleared));
        assert(f.cast(1,10)&&f.game.npcs().front().dead&&f.score().damageDone==100);
        std::cout<<"PASS full reward queue refuses actual NPC death and score; retry after clearing commits once\n";
    }
    {
        Fixture f;assert(f.cast(2));assert(f.game.pets().size()==1);
        auto pets=f.game.pets();pets.front().health=1;f.game.setRemotePets(pets);
        assert(f.cast(3));f.second();
        assert(f.game.pets().front().health==11&&f.score().healingDone==10);
        f.second();assert(f.score().healingDone==20);
        pets=f.game.pets();pets.front().health=pets.front().maxHealth;f.game.setRemotePets(pets);
        f.second();assert(f.score().healingDone==20); // Actual overheal emits effective zero.
        for(uint64_t guid=2;guid<=4;++guid)assert(!f.score(guid).healingDone);
        assert(!f.score().damageDone&&!f.score().killingBlows);
        std::cout<<"PASS actual Mend-Pet-shaped periodic producer, owner score, effective gain and zero overheal\n";
    }
    {
        Fixture f;f.owners[0].health=1;assert(f.cast(4));
        assert(f.game.pets().size()==1&&f.game.pets().front().kind==LocalPetKind::Totem);
        const auto totem=f.game.pets().front().guid;f.second();
        bool healed=false;uint64_t effective=0;
        for(const auto& event:f.game.combatEvents())if(event.kind==LocalCombatEventKind::DirectHeal&&event.source==totem) {
            assert(event.target==1||event.target==2);effective+=event.effective;healed|=event.effective!=0;
        }
        assert(healed&&effective&&f.score().healingDone==effective);
        const auto before=f.score().healingDone;f.owners[0].health=f.owners[0].maxHealth;
        f.second();assert(f.score().healingDone==before);
        for(uint64_t guid=2;guid<=4;++guid)assert(!f.score(guid).healingDone);
        assert(f.game.setPvpMatchActive(1,false));f.owners[0].health=1;f.second();
        assert(f.score().healingDone==before); // Finished matches freeze all producers.
        std::cout<<"PASS actual totem heal pulse attributes effective owner healing, zero overheal and inactive-match freeze\n";
    }
    {
        Fixture f;f.game.setRemoteNpcs({f.enemy(1000000)});assert(f.cast(2));
        f.owners[0].attackTarget=10;f.owners[0].attackTimer=60;
        uint64_t dealt=0;
        for(unsigned frame=0;frame<128&&!dealt;++frame) {
            f.game.tick(.25f,f.players);
            for(const auto& event:f.game.combatEvents())if(event.kind==LocalCombatEventKind::PetMelee)dealt+=event.effective;
        }
        assert(dealt&&f.score().damageDone==dealt);
        for(uint64_t guid=2;guid<=4;++guid)assert(!f.score(guid).damageDone);
        assert(!f.score().killingBlows&&!f.score().deaths);
        std::cout<<"PASS actual pet melee credits committed damage to owner, not the summon or other roster rows\n";
    }
}
