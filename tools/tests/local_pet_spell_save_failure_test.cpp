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
    const auto* actor=f.h.gameplay.controlledPet(f.h.self.guid);assert(actor&&actor->spellBook.hasSpell(7800));
    assert(f.h.runCommand(f.h.self,{LocalAction::PetSpellAutocast,actor->guid,7800,1},f.result));
    const auto book=actor->spellBook;
    auto& stable=f.h.findSaved(f.h.self.guid)->petStable;
    assert(stable.currentPet);
    stable.currentPet->savedSpells.push_back({90000,pet::ActionType::Disabled});
    const auto before=stable;
    const auto directory=f.h.directory;
    assert(atomicWrite(directory+"/not-a-directory",{1,2,3},false));
    f.h.directory=directory+"/not-a-directory";
    assert(!f.h.saveRealm());
    assert(stable==before&&f.h.gameplay.controlledPet(f.h.self.guid)->spellBook==book);
    f.h.directory=directory;assert(f.h.saveRealm());
    assert((stable.currentPet->savedSpells==std::vector<LocalPetSavedSpell>{{7800,pet::ActionType::Enabled},{90000,pet::ActionType::Disabled}}));
    assert(f.h.gameplay.controlledPet(f.h.self.guid)->spellBook==localPreparePetSpellSave(book).committedBook);
    assert(f.h.gameplay.controlledPet(f.h.self.guid)->spellBook.spells.at(7800).state==LocalPetSpellState::Unchanged);
    std::cout<<"PASS actual pet spell save I/O failure preserves private rows and live book, retry saves learned state without dropping deferred rows\n";
}
