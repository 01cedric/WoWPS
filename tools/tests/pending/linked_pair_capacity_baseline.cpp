// Authored runtime baseline against fully verified4.69; no original DBC claim.
#define main existingPermanentLinkedMain
#include "../permanent_linked_aura_login_test.cpp"
#undef main
int main() {
    std::cout<<std::unitbuf;
    LinkedFixture f;
    for(unsigned i=0;i<15;++i) {
        LocalSpellDefinition ordinary;ordinary.id=901000+i;ordinary.clientSpell=true;
        ordinary.allowableClasses=4;ordinary.durationMs=60000;ordinary.buffArmor=1;ordinary.resourceType=0;
        f.c->spells.push_back(ordinary);f.p.knownSpells.push_back(ordinary.id);f.cast(ordinary.id);
        assert(f.p.statAuras.size()==i+1);
    }
    f.c->spells[0].mana=5;f.c->spells[0].globalCooldownMs=1500;f.c->spells[0].cooldownMs=30000;
    f.p.mana=f.p.maxMana;assert(f.p.mana>=5);
    f.p.globalCooldownMs=0;f.p.cooldowns.clear();f.p.categoryCooldowns.clear();
    const auto before=f.p.statAuras;const auto mana=f.p.mana;
    const bool accepted=f.game.execute(f.p,{LocalAction::CastSpell,f.p.guid,900100},{&f.p},f.why);
    const bool child=std::any_of(f.p.statAuras.begin(),f.p.statAuras.end(),[](const auto& a){return a.spellId==900200;});
    if(accepted||f.p.statAuras!=before||f.p.mana!=mana||f.p.globalCooldownMs||!f.p.cooldowns.empty())
        std::cerr<<"REPRO linked pair capacity: 15 actual ordinary casts, accepted="<<accepted
            <<", after="<<f.p.statAuras.size()<<", child="<<child<<", mana spent="<<mana-f.p.mana
            <<"; expected full pre-cost refusal and unchanged15 applications\n";
    assert(!accepted&&f.p.statAuras==before&&f.p.mana==mana&&!f.p.globalCooldownMs&&f.p.cooldowns.empty());
    std::cout<<"PASS pending linked pair pre-cost capacity refusal:15 independent actual applications unchanged, no partial parent, no resource/GCD/cooldown cost\n";
}
