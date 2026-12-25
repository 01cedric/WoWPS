#define main existingArenaHostRegressionMain
#include "local_arena_result_host_test.cpp"
#undef main
int main(int argc,char** argv) {
    assert(argc==2);Fixture f(false,0,false,argv[1]);
    auto content=std::make_shared<LocalWorldContent>(f.h.gameplay.content());
    LocalSpellDefinition summon;summon.id=50000;summon.clientSpell=true;
    summon.summonPetEntry=416;summon.summonPetEffectSlot=0;
    summon.summonPetKind=uint8_t(LocalPetKind::Controlled);content->spells.push_back(summon);
    LocalSpellDefinition bolt;bolt.id=7800;bolt.clientSpell=true;bolt.npcOnly=true;
    bolt.name="Authored Firebolt";bolt.damage=10;bolt.damageMax=10;bolt.range=30;
    content->spells.push_back(bolt);
    std::sort(content->spells.begin(),content->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    f.h.gameplay.useContent(content);f.h.self.classId=9;f.h.self.level=20;
    f.h.self.knownSpells.push_back(summon.id);
    f.h.gameplay.setPetSpellMetadataResolver([](uint32_t id)->std::optional<bool>{if(id==7800)return true;return std::nullopt;});
    assert(f.h.runCommand(f.h.self,{LocalAction::CastSpell,0,summon.id},f.result));
    const auto* actor=f.h.gameplay.controlledPet(f.h.self.guid);assert(actor);
    assert(f.h.runCommand(f.h.self,{LocalAction::PetSpellAutocast,actor->guid,7800,1},f.result));
    const auto before=actor->spellBook;
    assert(f.h.saveRealm(true));
    assert(f.h.gameplay.controlledPet(f.h.self.guid)->spellBook==before);
    f.h.autosave.flush();f.h.consumePetAutosaveSuccess();
    actor=f.h.gameplay.controlledPet(f.h.self.guid);assert(actor);
    assert(actor->spellBook==localPreparePetSpellSave(before).committedBook);
    assert((f.h.findSaved(f.h.self.guid)->petStable.currentPet->savedSpells==std::vector<LocalPetSavedSpell>{{7800,pet::ActionType::Enabled}}));
    assert(f.h.runCommand(f.h.self,{LocalAction::PetSpellAutocast,actor->guid,7800,0},f.result));
    assert(f.h.saveRealm(true));
    assert(f.h.runCommand(f.h.self,{LocalAction::PetSpellAutocast,actor->guid,7800,1},f.result));
    const auto newer=f.h.gameplay.controlledPet(f.h.self.guid)->spellBook;
    f.h.autosave.flush();f.h.consumePetAutosaveSuccess();
    assert(f.h.gameplay.controlledPet(f.h.self.guid)->spellBook==newer);
    assert(newer.spells.at(7800).state==LocalPetSpellState::Changed);
    const auto directory=f.h.directory;
    assert(atomicWrite(directory+"/not-a-directory",{1},false));f.h.directory=directory+"/not-a-directory";
    assert(f.h.saveRealm(true));f.h.autosave.flush();f.h.consumePetAutosaveSuccess();
    assert(f.h.autosave.takeFailure());
    assert(f.h.gameplay.controlledPet(f.h.self.guid)->spellBook==newer);
    f.h.directory=directory;assert(f.h.saveRealm(true));f.h.autosave.flush();f.h.consumePetAutosaveSuccess();
    assert(f.h.gameplay.controlledPet(f.h.self.guid)->spellBook==localPreparePetSpellSave(newer).committedBook);
    std::cout<<"PASS actual Realm autosave receipt commits only successful matching pet book, stale/failure retain dirty state and retry normalizes\n";
}
