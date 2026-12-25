#include "local_group_rewards_fixture.hpp"
#include "game/local_pet.hpp"
#include "game/local_pet_spell.hpp"
#include <iostream>
using namespace wowee::game;
template<class Actor> bool actualKnownSpell(const Actor& actor,uint32_t id) {
    if constexpr(requires{actor.spellBook.hasSpell(id);})return actor.spellBook.hasSpell(id);
    return false;
}
int main() {
    auto content=rewardContent();
    LocalSpellDefinition summon;summon.id=2;summon.name="Imp factory learning regression";
    summon.clientSpell=true;summon.summonPetEntry=416;
    summon.summonPetKind=uint8_t(LocalPetKind::Controlled);summon.summonPetEffectSlot=0;
    content->spells.push_back(summon);
    LocalSpellDefinition firebolt;firebolt.id=7800;firebolt.name="Firebolt";
    firebolt.clientSpell=true;firebolt.npcOnly=true;firebolt.schoolMask=4;
    firebolt.damage=10;firebolt.damageMax=10;firebolt.range=30;
    content->spells.push_back(firebolt);
    auto owner=rewardPlayer(1);owner.classId=9;owner.level=20;owner.knownSpells={1,2};
    LocalGameplay game;game.useContent(content);
    game.setPetSpellMetadataResolver([](uint32_t id)->std::optional<bool>{
        if(id==7800)return true;return std::nullopt;
    });
    std::string result;assert(game.execute(owner,{LocalAction::CastSpell,0,2},{&owner},result));
    const auto* pet=game.controlledPet(owner.guid);assert(pet);
    assert(localPetFireboltSpell(416,20)==7800);
    if(!actualKnownSpell(*pet,7800)) {
        std::cerr<<"Actual fresh Imp factory has no learned Firebolt7800 in authority SpellBook; a derived UI button is not learned knowledge\n";
        return 1;
    }
    assert(pet->spellBook.spells.at(7800).active==pet::ActionType::Disabled);
    assert(pet->spellBook.autocast.empty());
    const auto actorGuid=pet->guid;
    auto assertBar=[](const auto& actor,pet::ActionType type) {
        unsigned matches=0;
        for(auto button:actor.loadedActionBar)if((button&0x00ffffffu)==7800) {
            ++matches;assert((button>>24)==uint32_t(type));
        }
        assert(matches==1);
    };
    assertBar(*pet,pet::ActionType::Disabled);
    assert(game.execute(owner,{LocalAction::CastSpell,0,2},{&owner},result));
    pet=game.controlledPet(owner.guid);assert(pet&&pet->guid==actorGuid);
    assert(actualKnownSpell(*pet,7800));assertBar(*pet,pet::ActionType::Disabled);
    assert(game.execute(owner,{LocalAction::PetSpellAutocast,pet->guid,7800,1},{&owner},result));
    pet=game.controlledPet(owner.guid);assert(pet);
    if(pet->spellBook.spells.at(7800).active!=pet::ActionType::Enabled||
       pet->spellBook.autocast!=std::vector<uint32_t>{7800}) {
        std::cerr<<"Actual autocast command changes legacy boolean but not learned SpellBook\n";
        return 1;
    }
    assertBar(*pet,pet::ActionType::Enabled);
    assert(game.execute(owner,{LocalAction::PetSpellAutocast,pet->guid,7800,0},{&owner},result));
    pet=game.controlledPet(owner.guid);assert(pet&&pet->spellBook.autocast.empty());
    assertBar(*pet,pet::ActionType::Disabled);
    const auto expected=pet->spellBook;
    const auto committed=localPreparePetSpellSave(expected).committedBook;
    const auto epoch=pet->summonEpoch;
    assert(!game.commitControlledPetSpellSave(owner.guid+1,pet->guid,epoch,expected,committed));
    assert(!game.commitControlledPetSpellSave(owner.guid,pet->guid+1,epoch,expected,committed));
    assert(!game.commitControlledPetSpellSave(owner.guid,pet->guid,epoch+1,expected,committed));
    auto wrongExpected=expected;wrongExpected.spells.at(7800).active=pet::ActionType::Enabled;
    assert(!game.commitControlledPetSpellSave(owner.guid,pet->guid,epoch,wrongExpected,committed));
    assert(game.controlledPet(owner.guid)->spellBook==expected);
    assert(game.commitControlledPetSpellSave(owner.guid,pet->guid,epoch,expected,committed));
    pet=game.controlledPet(owner.guid);assert(pet&&pet->spellBook==committed);
    assert(game.execute(owner,{LocalAction::PetSpellAutocast,pet->guid,7800,1},{&owner},result));
    assert(!game.commitControlledPetSpellSave(owner.guid,pet->guid,epoch,expected,committed));
    pet=game.controlledPet(owner.guid);assert(pet->spellBook.spells.at(7800).state==LocalPetSpellState::Changed);
    assert(pet->spellBook.autocast==std::vector<uint32_t>{7800});
    LocalGameplay nonAuto;nonAuto.useContent(content);
    nonAuto.setPetSpellMetadataResolver([](uint32_t id)->std::optional<bool>{
        if(id==7800)return false;return std::nullopt;
    });
    assert(nonAuto.execute(owner,{LocalAction::CastSpell,0,2},{&owner},result));
    const auto* passive=nonAuto.controlledPet(owner.guid);assert(passive);
    assert(actualKnownSpell(*passive,7800));
    assert(passive->spellBook.spells.at(7800).active==pet::ActionType::Passive);
    assertBar(*passive,pet::ActionType::Passive);
    assert(!nonAuto.execute(owner,{LocalAction::PetSpellAutocast,passive->guid,7800,1},{&owner},result));
    std::cout<<"PASS actual fresh Imp factory learns owner-level Firebolt rank\n";
}
