// Source Player::SummonPet: known SUMMON_PET first attempts LoadPetFromDB.
// Authored actor absence is NOT proof of RemovePet/temporary unsummon itself.
#define main existingArenaHostRegressionMain
#include "local_arena_result_host_test.cpp"
#undef main

int main(int argc,char** argv) {
    assert(argc==2);
    Fixture f(false,0,false,argv[1]);
    auto content=std::make_shared<LocalWorldContent>(f.h.gameplay.content());
    LocalSpellDefinition spell;spell.id=50000;spell.clientSpell=true;
    spell.summonPetEntry=416;spell.summonPetEffectSlot=0;
    spell.summonPetKind=uint8_t(LocalPetKind::Controlled);
    content->spells.push_back(spell);
    std::sort(content->spells.begin(),content->spells.end(),
        [](const auto& a,const auto& b){return a.id<b.id;});
    f.h.gameplay.useContent(content);f.h.self.classId=9;
    f.h.self.knownSpells.push_back(spell.id);
    assert(f.h.runCommand(f.h.self,{LocalAction::CastSpell,0,spell.id},f.result));
    const auto* first=f.h.gameplay.controlledPet(f.h.self.guid);assert(first);
    const auto number=first->petNumber;const auto guid=first->guid;
    assert(number);
    const auto counter=f.h.nextStablePetNumber;
    auto& stored=*f.h.findSaved(f.h.self.guid)->petStable.currentPet;
    stored.name="SavedImp";stored.displayId=123;stored.reactState=0;
    stored.health=1;stored.mana=2;
    stored.experience=42;stored.happiness=99;stored.wasRenamed=true;
    stored.actionBar="7 2 7 1 7 0 1 0 1 0 1 0 1 0 6 2 6 1 6 0 ";
    stored.actionBar="7 2 7 1 7 0 193 42 193 43 193 99 1 0 6 2 6 1 6 0 ";
    f.h.gameplay.setPetSpellMetadataResolver([](uint32_t id)->std::optional<bool> {
        if(id==42)return true;if(id==43)return false;return std::nullopt;
    });
    const auto info=stored;
    f.h.gameplay.setRemotePets({}); // Authored absence; no removal lifecycle claim.
    f.h.self.globalCooldownMs=0;f.h.self.cooldowns.clear();
    if(!f.h.runCommand(f.h.self,{LocalAction::CastSpell,0,spell.id},f.result)) {
        std::cerr<<"Known durable summon failed recall: "<<f.result<<'\n';return 1;
    }
    const auto* recalled=f.h.gameplay.controlledPet(f.h.self.guid);assert(recalled);
    assert(recalled->petNumber==number&&recalled->guid!=guid);
    assert(recalled->entry==info.creatureId&&recalled->name==info.name);
    assert(recalled->displayId==info.displayId&&uint8_t(recalled->react)==info.reactState);
    assert(recalled->petExperience==info.experience&&recalled->petHappiness==info.happiness);
    assert(recalled->petWasRenamed==info.wasRenamed&&recalled->petActionBar==info.actionBar);
    assert(recalled->loadedActionBar[3]==pet::packPetAction(pet::ActionType::Enabled,42));
    assert(recalled->loadedActionBar[4]==pet::packPetAction(pet::ActionType::Passive,43));
    assert(recalled->loadedActionBar[5]==pet::packPetAction(pet::ActionType::Passive,0));
    // Pet.cpp's SUMMON_PET && !current arm refills on ordinary recall;
    // loading current=true uses saved/clamped pools and is a separate test.
    assert(recalled->health==recalled->maxHealth&&recalled->power==recalled->maxPower);
    assert(f.h.nextStablePetNumber==counter);
    assert(f.h.findSaved(f.h.self.guid)->petStable.currentPet->petNumber==number);
    std::cout<<"PASS actual Realm known SUMMON_PET recall preserves durable number/name without allocating a replacement\n";
    // Authored durable placement, not proof of the actual RemovePet command.
    auto& stable=f.h.findSaved(f.h.self.guid)->petStable;
    assert(localRemoveCurrentStablePet(stable,number,LocalPetSaveSlot::Unslotted));
    assert(!stable.currentPet&&stable.unslottedPets.size()==1);
    f.h.gameplay.setRemotePets({});
    f.h.self.globalCooldownMs=0;f.h.self.cooldowns.clear();
    assert(f.h.runCommand(f.h.self,{LocalAction::CastSpell,0,spell.id},f.result));
    recalled=f.h.gameplay.controlledPet(f.h.self.guid);assert(recalled);
    assert(recalled->petNumber==number&&recalled->petActionBar==info.actionBar);
    assert(stable.currentPet&&stable.currentPet->petNumber==number&&stable.unslottedPets.empty());
    assert(f.h.nextStablePetNumber==counter);
    std::cout<<"PASS actual Realm unslotted recall promotes existing metadata without allocating a new identity\n";
    return 0;
}
