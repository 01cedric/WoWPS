#define main existingArenaHostRegressionMain
#include "local_arena_result_host_test.cpp"
#undef main
int main(int argc,char** argv) {
    assert(argc==2);Fixture f(false,0,false,argv[1]);
    auto content=std::make_shared<LocalWorldContent>(f.h.gameplay.content());
    LocalSpellDefinition summon;summon.id=50000;summon.clientSpell=true;
    summon.summonPetEntry=416;summon.summonPetEffectSlot=0;
    summon.summonPetKind=uint8_t(LocalPetKind::Controlled);
    content->spells.push_back(summon);
    LocalSpellDefinition bolt;bolt.id=7800;bolt.clientSpell=true;bolt.npcOnly=true;
    bolt.name="Authored Firebolt";bolt.damage=10;bolt.damageMax=10;bolt.range=30;
    content->spells.push_back(bolt);
    std::sort(content->spells.begin(),content->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    f.h.gameplay.useContent(content);f.h.self.classId=9;f.h.self.level=20;
    f.h.self.knownSpells.push_back(summon.id);
    auto metadata=[](uint32_t id)->std::optional<bool>{if(id==7800)return true;return std::nullopt;};
    f.h.gameplay.setPetSpellMetadataResolver(metadata);
    assert(f.h.runCommand(f.h.self,{LocalAction::CastSpell,0,summon.id},f.result));
    const auto* actor=f.h.gameplay.controlledPet(f.h.self.guid);assert(actor&&actor->spellBook.hasSpell(7800));
    assert(f.h.runCommand(f.h.self,{LocalAction::PetSpellAutocast,actor->guid,7800,1},f.result));
    assert(f.h.saveRealm());
    LocalRealm loaded;loaded.impl_->gameplay.useContent(content);
    assert(loaded.setPetSpellMetadataResolver(metadata));
    assert(loaded.setClientMaps(f.h.gameplay.clientMaps()));
    assert(loaded.impl_->parseSave(f.h.directory+"/realm.wprs"));
    const auto* record=loaded.impl_->findSaved(f.h.self.guid);assert(record&&record->petStable.currentPet);
    const std::vector<LocalPetSavedSpell> expected{{7800,pet::ActionType::Enabled}};
    if(record->petStable.currentPet->savedSpells!=expected) {
        std::cerr<<"Actual learned PetSpellBook was not projected into durable Save68 spell rows\n";return 1;
    }
    const auto* restored=loaded.impl_->gameplay.controlledPet(f.h.self.guid);assert(restored);
    if(!restored->spellBook.hasSpell(7800)) {
        std::cerr<<"Actual saved spell rows did not restore learned actor knowledge\n";return 1;
    }
    assert(restored->spellBook.autocast==std::vector<uint32_t>{7800});
    std::cout<<"PASS actual PetSpellBook command -> Save68 durable rows -> restored learned autocast\n";
}
