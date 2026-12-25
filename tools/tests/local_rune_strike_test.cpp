// 4.55 Rune Strike's reviewed runtime profile: a Death Knight's dodge/parry
// opens a separate five-second opportunity, the spell queues as
// CURRENT_MELEE_SPELL, and the next main-hand swing applies its fixed bonus
// followed by 150 % weapon damage. A block must not open the opportunity.
#include "local_group_rewards_fixture.hpp"
#include "game/local_melee.hpp"
#include "game/local_stat_auras.hpp"
#include "game/local_talents.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
using namespace wowee;

namespace {
constexpr uint32_t kRuneStrike=56815;

struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game; LocalRealmPlayer p=rewardPlayer(1); LocalRealmNpc n=rewardNpc();
    std::string message; uint64_t seen=0;
    Fixture() {
        c->npcs[0].health=10000000;c->npcs[0].armor=0;c->npcs[0].damage=1;
        LocalItemDefinition weapon;weapon.id=25;weapon.inventoryType=21;weapon.name="Worn Shortsword";weapon.stack=1;
        LocalItemDefinition legs;legs.id=39;legs.inventoryType=7;legs.name="Recruit's Pants";legs.stack=1;legs.armor=100;
        c->items.push_back(weapon);c->items.push_back(legs);
        LocalSpellDefinition d;d.id=kRuneStrike;d.name="Rune Strike";d.clientSpell=true;d.nextSwing=true;
        d.weaponDamage=true;d.weaponPercent=150;d.damage=d.damageMax=0;d.directEffectSlot=0;d.nextSwingAttackPowerPct=15;
        d.schoolMask=1;d.sourceDamageClass=2;d.sourceNoActiveDefense=true;d.resourceType=6;d.mana=20;d.range=5;
        c->spells.push_back(d);
        LocalSpellDefinition frost;frost.id=48263;frost.name="Frost Presence";frost.clientSpell=true;frost.indefiniteDuration=true;frost.spellFamily=15;
        frost.buffBaseArmorPct=60;frost.buffThreatPct=45;frost.buffThreatSchoolMask=127;frost.buffDamageTakenPct=-8;
        c->spells.push_back(frost);
        LocalSpellDefinition unholy;unholy.id=48265;unholy.name="Unholy Presence";unholy.clientSpell=true;unholy.indefiniteDuration=true;
        unholy.spellFamily=15;unholy.buffMeleeHastePct=15;unholy.buffThreatPct=-20;unholy.buffThreatSchoolMask=127;unholy.buffTimedSpellMods=true;
        unholy.passiveCastModifiers[1].active=true;unholy.passiveCastModifiers[1].operation=21;
        unholy.passiveCastModifiers[1].amount=-500;unholy.passiveCastModifiers[1].mask[0]=1;
        c->spells.push_back(unholy);
        LocalSpellDefinition shell;shell.id=48707;shell.name="Anti-Magic Shell";shell.clientSpell=true;shell.durationMs=5000;
        shell.buffAbsorb=1;shell.absorbSchoolMask=126;shell.antiMagicAbsorbPct=75;shell.antiMagicHealthPct=50;
        c->spells.push_back(shell);
        LocalSpellDefinition blood;blood.id=55078;blood.name="Blood Plague";blood.clientSpell=true;blood.periodicDamage=10;blood.periodicDamageMax=10;
        blood.periodicIntervalMs=3000;blood.durationMs=15000;blood.schoolMask=32;blood.directEffectSlot=255;blood.periodicEffectSlot=0;c->spells.push_back(blood);
        LocalSpellDefinition fever= blood;fever.id=55095;fever.name="Frost Fever";fever.schoolMask=16;fever.debuffMeleeHastePct=-14;
        fever.debuffRangedHastePct=-14;fever.debuffHasteSlot=1;fever.debuffRangedHasteSlot=1;c->spells.push_back(fever);
        LocalSpellDefinition pest;pest.id=50842;pest.name="Pestilence";pest.clientSpell=true;pest.pestilenceProfile=true;pest.schoolMask=32;
        pest.areaKind=1;pest.areaRadius=10;pest.areaAtTarget=true;pest.areaExplicitEnemy=true;pest.resourceType=5;pest.runeCost[0]=1;pest.runicPowerGain=10;
        pest.energizeOther=pest.energizeOtherMax=20;pest.energizeOtherPower=6;
        c->spells.push_back(pest);
        LocalSpellDefinition glyph;glyph.id=63334;glyph.name="Glyph of Disease";glyph.passive=true;glyph.clientSpell=true;
        glyph.glyphId=772;glyph.allowableClasses=32;glyph.glyphDiseaseRefresh=true;c->spells.push_back(glyph);
        c->glyphs.push_back({772,63334,0,0});
        LocalSpellDefinition dkCast;dkCast.id=900002;dkCast.name="DK GCD fixture";dkCast.clientSpell=true;dkCast.spellFamily=15;
        dkCast.spellFamilyFlags[0]=1;dkCast.globalCooldownMs=1500;c->spells.push_back(dkCast);
        LocalSpellDefinition energize;energize.id=900003;energize.name="Fractional runic energize";
        energize.clientSpell=true;energize.energizeOther=energize.energizeOtherMax=7;energize.energizeOtherPower=6;
        c->spells.push_back(energize);
        LocalSpellDefinition empower;empower.id=47568;empower.name="Empower Rune Weapon";empower.clientSpell=true;
        empower.allowableClasses=32;empower.activateBloodRunes=2;empower.activateUnholyRunes=2;
        c->spells.push_back(empower);
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        game.useContent(c);
        p.classId=6;p.level=80;p.resourceType=LocalResourceType::RunicPower;p.mana=p.maxMana=100;
        p.health=p.maxHealth=10000;p.inventory={{25,1},{39,1}};p.equipment[15]=25;p.equipment[6]=39;
        p.knownSpells={1,kRuneStrike,47568,48263,48265,48707,50842,55078,55095,900002,900003};
        n.health=n.maxHealth=10000000;n.level=80;n.x=n.homeX=1;n.attackTimer=1000;
        auto second=n;second.guid=11;second.x=second.homeX=5;
        auto outside=n;outside.guid=12;outside.x=outside.homeX=30;
        game.setRemoteNpcs({n,second,outside});advance(10);
    }
    bool cast(){return game.execute(p,{LocalAction::CastSpell,n.guid,kRuneStrike},{&p},message);}
    void advance(unsigned ms){while(ms){const auto step=std::min(ms,250u);game.tick(step/1000.f,{&p});ms-=step;}}
    std::vector<LocalCombatEvent> events(){std::vector<LocalCombatEvent> out;for(const auto& e:game.combatEvents())if(e.sequence>seen)out.push_back(e);if(!out.empty())seen=out.back().sequence;return out;}
};
}

int main() {
    {
        Fixture empower;
        empower.p.runeCooldownMs={0,5000,6000,7000,8000,9000};empower.p.runeGraceMs.fill(1250);
        empower.p.attackTarget=10;empower.p.mana=25;empower.p.runicPowerTenths=7;
        assert(empower.game.execute(empower.p,{LocalAction::CastSpell,empower.p.guid,47568},{&empower.p},empower.message));
        assert(empower.p.runeCooldownMs==LocalRuneCooldowns{});
        assert((empower.p.runeGraceMs==LocalRuneGrace{1250,1,1,1,1,1}));
        assert(empower.p.mana==25&&empower.p.runicPowerTenths==7);
        empower.p.runeTypes[0]=LocalRuneType::Death;empower.p.runeCooldownMs[0]=5000;
        assert(empower.game.execute(empower.p,{LocalAction::CastSpell,empower.p.guid,47568},{&empower.p},empower.message));
        assert(!empower.p.runeCooldownMs[0]&&empower.p.runeTypes[0]==LocalRuneType::Death);
        Fixture peaceful;
        peaceful.p.runeCooldownMs.fill(5000);peaceful.p.runeGraceMs.fill(1250);
        auto quiet=peaceful.n;quiet.targetGuid=0;quiet.threat={};peaceful.game.setRemoteNpcs({quiet});
        peaceful.p.attackTarget=0;
        assert(peaceful.game.execute(peaceful.p,{LocalAction::CastSpell,peaceful.p.guid,47568},{&peaceful.p},peaceful.message));
        assert(peaceful.p.runeCooldownMs==LocalRuneCooldowns{}&&peaceful.p.runeGraceMs==LocalRuneGrace{});
        peaceful.p.dead=true;peaceful.p.health=0;peaceful.p.runeCooldownMs.fill(5000);
        assert(!peaceful.game.execute(peaceful.p,{LocalAction::CastSpell,peaceful.p.guid,47568},{&peaceful.p},peaceful.message));
        for(auto ms:peaceful.p.runeCooldownMs)assert(ms==5000);
        std::cout<<"PASS Empower authority: base-type activation, combat/out-of-combat grace, ready rune untouched, no invented runic gain and dead cast refusal\n";
    }
    LocalRealmPlayer reactive;reactive.classId=6;
    {
        Fixture miss;miss.p.runeTypes[0]=LocalRuneType::Death;miss.p.runeCooldownMs[1]=5000;
        miss.c->npcs[0].immuneSchoolMask=32;
        assert(miss.game.execute(miss.p,{LocalAction::CastSpell,10,50842},{&miss.p},miss.message));
        assert(miss.p.runeCooldownMs[0]==1500&&miss.p.runeTypes[0]==LocalRuneType::Death);
        std::cout<<"PASS typed rune miss: immune primary Pestilence consumes the wildcard with miss cooldown and keeps Death type\n";
    }
    localPlayerReactiveDefense(reactive,LocalMeleeOutcome::Block,false);
    assert(reactive.defenseStateMs==5000&&!reactive.runeStrikeStateMs);
    localPlayerReactiveDefense(reactive,LocalMeleeOutcome::Dodge,false);
    assert(reactive.runeStrikeStateMs==5000);
    reactive.runeStrikeStateMs=0;
    localPlayerReactiveDefense(reactive,LocalMeleeOutcome::Parry,false);
    assert(reactive.runeStrikeStateMs==5000);
    reactive.classId=1;reactive.runeStrikeStateMs=0;
    localPlayerReactiveDefense(reactive,LocalMeleeOutcome::Dodge,false);
    assert(!reactive.runeStrikeStateMs);

    Fixture f;
    assert(!f.cast()&&f.message=="You can't do that yet");
    bool landed=false;unsigned casts=0,damage=0;
    const auto weapon=localWeaponAmounts(f.p,*f.c,false,false,true);
    const auto apBonus=int32_t(.15f*localMeleeStats(f.p,*f.c).attackPower*weapon.totalPct);
    const auto expectedLow=int32_t(std::clamp(weapon.primaryLow,0.f,1000000.f))*150/100+apBonus;
    const auto expectedHigh=int32_t(std::clamp(weapon.primaryHigh,0.f,1000000.f))*150/100+apBonus;
    for(unsigned attempt=0;attempt<32&&!landed;++attempt) {
        f.p.mana=100;f.p.runeStrikeStateMs=5000;
        assert(f.cast()&&f.p.nextSwingSpellId==kRuneStrike&&f.p.runeStrikeStateMs==5000&&f.p.mana==100);
        f.events();f.p.attackTimer=0;f.p.offHandTimer=0;f.advance(10);
        assert(!f.p.nextSwingSpellId&&!f.p.runeStrikeStateMs);
        for(const auto& e:f.events()) {
            if(e.kind==LocalCombatEventKind::SpellCast&&e.spell==kRuneStrike)++casts;
            if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==kRuneStrike) {
                ++damage;assert(e.outcome!=LocalMeleeOutcome::Dodge&&e.outcome!=LocalMeleeOutcome::Parry&&!e.blocked);
                if(!localMeleeAvoided(e.outcome)){
                    landed=true;assert(f.p.mana==80);
                    const auto raw=int32_t(e.attempted/(e.outcome==LocalMeleeOutcome::Critical?2u:1u));
                    assert(raw>=expectedLow&&raw<=expectedHigh);
                }
            }
        }
    }
    assert(landed&&casts&&damage);

    f.p.runeStrikeStateMs=2;f.advance(2);assert(!f.p.runeStrikeStateMs);
    f.p.runeStrikeStateMs=5000;f.p.dead=true;f.advance(1);assert(!f.p.runeStrikeStateMs);
    std::cout<<"PASS Rune Strike: DK dodge/parry-only five-second opportunity, queue/consume, 150% multi-effect next swing, no active defense, cost, expiry and death reset\n";

    Fixture frost;const auto before=localMeleeArmor(frost.p,*frost.c);
    assert(frost.game.execute(frost.p,{LocalAction::CastSpell,frost.p.guid,48263},{&frost.p},frost.message));
    assert(frost.p.statAuras.size()==1&&frost.p.statAuras[0].spellId==48263);
    // Only the pants' 100 base armor is multiplied; agility and all TOTAL_VALUE
    // armor remain outside MOD_BASE_RESISTANCE_PCT.
    assert(localMeleeArmor(frost.p,*frost.c)==before+60);
    std::cout<<"PASS Frost Presence: +60% base armor composes before agility/TOTAL_VALUE armor\n";
    const auto speedBefore=localMeleeSpeed(frost.p,*frost.c,false);
    assert(frost.game.execute(frost.p,{LocalAction::CastSpell,frost.p.guid,48265},{&frost.p},frost.message));
    assert(frost.p.statAuras.size()==1&&frost.p.statAuras[0].spellId==48265&&localMeleeArmor(frost.p,*frost.c)==before);
    assert(std::abs(localMeleeSpeed(frost.p,*frost.c,false)-speedBefore/1.15f)<1e-4f);
    assert(localSpellGlobalCooldown(frost.p,*frost.c,*frost.c->spell(900002))==1000);
    std::cout<<"PASS Unholy Presence: replaces Frost, +15% melee haste, -500 ms affected DK global cooldown and -20% threat payload\n";

    Fixture shell;shell.p.mana=0;
    assert(shell.game.execute(shell.p,{LocalAction::CastSpell,shell.p.guid,48707},{&shell.p},shell.message));
    assert(shell.p.statAuras.size()==1&&shell.p.statAuras[0].spellId==48707&&shell.p.statAuras[0].absorbRemaining==5000);
    shell.p.maxHealth=10000; // keep the fixture's cast-time health for direct impacts
    // Physical damage bypasses the magic mask. A magic hit loses 75%, grants
    // 20% of that absorbed amount in power tenths, and consumes the 50%-health pool.
    assert(localAbsorbDamage(shell.p,*shell.c,1000,1)==1000&&shell.p.statAuras[0].absorbRemaining==5000&&!shell.p.mana);
    const auto magicLeft=localAbsorbDamage(shell.p,*shell.c,1000,4);
    if(magicLeft!=250||shell.p.statAuras[0].absorbRemaining!=4250||shell.p.mana!=15)
        std::cerr<<"AMS first hit left="<<magicLeft<<" pool="<<shell.p.statAuras[0].absorbRemaining<<" runic="<<shell.p.mana<<" max="<<shell.p.maxMana<<"\n";
    assert(magicLeft==250&&shell.p.statAuras[0].absorbRemaining==4250&&shell.p.mana==15);
    shell.advance(10);
    assert(shell.p.statAuras.size()==1&&shell.p.statAuras[0].absorbRemaining==4250);
    LocalSpellDefinition incoming;incoming.schoolMask=32;
    assert(localAntiMagicAuraImmunity(shell.p,*shell.c,incoming));
    incoming.npcPositive=true;assert(!localAntiMagicAuraImmunity(shell.p,*shell.c,incoming));
    incoming.npcPositive=false;incoming.schoolMask=1;assert(!localAntiMagicAuraImmunity(shell.p,*shell.c,incoming));
    incoming.id=33786;assert(localAntiMagicAuraImmunity(shell.p,*shell.c,incoming));
    incoming.sourceNoImmunities=true;assert(!localAntiMagicAuraImmunity(shell.p,*shell.c,incoming));
    // Losing maximum health does not erase the snapshot, but limits each
    // subsequent hit to hpPct of the current maximum health (reference Absorb).
    shell.p.maxHealth=1000;
    const auto reducedHealthLeft=localAbsorbDamage(shell.p,*shell.c,1000,4);
    if(reducedHealthLeft!=500||shell.p.statAuras[0].absorbRemaining!=3750)
        std::cerr<<"AMS reduced health left="<<reducedHealthLeft<<" pool="<<shell.p.statAuras[0].absorbRemaining<<" maxHealth="<<shell.p.maxHealth<<"\n";
    assert(reducedHealthLeft==500&&shell.p.statAuras[0].absorbRemaining==3750);
    shell.p.mana=0;
    shell.p.maxHealth=10000;
    assert(localAbsorbDamage(shell.p,*shell.c,10000,32)==6250&&shell.p.statAuras.empty()&&shell.p.mana==75);
    std::cout<<"PASS Anti-Magic Shell: 75% per magic hit, 50% max-health finite pool and correctly scaled runic power\n";

    Fixture fractional;fractional.p.mana=0;
    for(unsigned i=0;i<10;++i)
        assert(fractional.game.execute(fractional.p,{LocalAction::CastSpell,fractional.p.guid,900003},{&fractional.p},fractional.message));
    assert(fractional.p.mana==7&&!fractional.p.runicPowerTenths);
    assert(fractional.game.execute(fractional.p,{LocalAction::CastSpell,fractional.p.guid,900003},{&fractional.p},fractional.message));
    assert(fractional.p.mana==7&&fractional.p.runicPowerTenths==7);
    fractional.game.initializePlayer(fractional.p,false);
    assert(fractional.p.mana==7&&fractional.p.runicPowerTenths==7);
    fractional.p.dead=true;fractional.p.health=0;localCaptureCorpse(fractional.p);
    assert(!fractional.p.runicPowerTenths);
    std::cout<<"PASS fractional runic gameplay: repeated caster energize, login normalization retains carry and corpse capture resets it\n";

    Fixture plague;
    assert(plague.game.execute(plague.p,{LocalAction::CastSpell,10,55078},{&plague.p},plague.message));
    assert(plague.game.execute(plague.p,{LocalAction::CastSpell,10,55095},{&plague.p},plague.message));
    plague.advance(1000);
    const auto diseaseRemaining=[&](uint64_t target,uint32_t spell){
        for(const auto& npc:plague.game.npcs())if(npc.guid==target)for(const auto& a:npc.damageAuras)if(a.spellId==spell&&a.casterGuid==plague.p.guid)return a.remainingMs;
        return 0u;};
    const auto bloodBefore=diseaseRemaining(10,55078),feverBefore=diseaseRemaining(10,55095);
    assert(bloodBefore&&feverBefore&&!diseaseRemaining(11,55078)&&!diseaseRemaining(11,55095));
    // Real imported disease children are triggered-only. They are temporarily
    // directly castable above solely to seed the explicit target fixture.
    for(auto& d:plague.c->spells)if(d.id==55078||d.id==55095)d.triggeredOnly=true;
    plague.p.mana=0;
    assert(plague.game.execute(plague.p,{LocalAction::CastSpell,10,50842},{&plague.p},plague.message));
    assert(plague.p.mana==12&&(plague.p.runeCooldownMs[0]||plague.p.runeCooldownMs[1]));
    plague.advance(10);
    assert(diseaseRemaining(11,55078)>14000&&diseaseRemaining(11,55095)>14000);
    assert(diseaseRemaining(10,55078)<=bloodBefore&&diseaseRemaining(10,55095)<=feverBefore);
    assert(!diseaseRemaining(12,55078)&&!diseaseRemaining(12,55095));
    // A second knight's disease on the primary target never grants this
    // caster permission to spread that disease.
    Fixture foreign;auto otherKnight=foreign.p;otherKnight.guid=2;
    assert(foreign.game.execute(otherKnight,{LocalAction::CastSpell,10,55078},{&foreign.p,&otherKnight},foreign.message));
    for(auto& d:foreign.c->spells)if(d.id==55078||d.id==55095)d.triggeredOnly=true;
    assert(foreign.game.execute(foreign.p,{LocalAction::CastSpell,10,50842},{&foreign.p,&otherKnight},foreign.message));
    foreign.advance(10);
    for(const auto& npc:foreign.game.npcs())if(npc.guid==11)assert(npc.damageAuras.empty());
    std::cout<<"PASS Pestilence: own diseases only, full-duration spread, explicit target duration retained, radius exclusion, rune cost and independent runic energize\n";

    const auto ownDuration=[](const Fixture& f,uint64_t target,uint32_t spell,uint64_t caster=1){
        for(const auto& npc:f.game.npcs())if(npc.guid==target)for(const auto& a:npc.damageAuras)
            if(a.spellId==spell&&a.casterGuid==caster)return a.remainingMs;
        return 0u;};
    const auto seed=[](Fixture& f){
        assert(f.game.execute(f.p,{LocalAction::CastSpell,10,55078},{&f.p},f.message));
        assert(f.game.execute(f.p,{LocalAction::CastSpell,10,55095},{&f.p},f.message));f.advance(1000);
        for(auto& s:f.c->spells)if(s.id==55078||s.id==55095)s.triggeredOnly=true;
    };
    Fixture glyphed;glyphed.p.glyphs[0]=772;seed(glyphed);
    // RefreshDuration uses the original maximum duration/damage snapshot. Even
    // changing the current definition must not turn this into a fresh cast.
    for(auto& s:glyphed.c->spells)if(s.id==55078||s.id==55095){s.durationMs=30000;s.periodicDamage=s.periodicDamageMax=100000;}
    assert(glyphed.game.execute(glyphed.p,{LocalAction::CastSpell,10,50842},{&glyphed.p},glyphed.message));glyphed.advance(10);
    assert(ownDuration(glyphed,10,55078)==14990&&ownDuration(glyphed,10,55095)==14990);
    assert(ownDuration(glyphed,11,55078)==29990&&ownDuration(glyphed,11,55095)==29990);
    for(const auto& npc:glyphed.game.npcs())if(npc.guid==10)for(const auto& b:npc.npcBuffs)
        if(b.spellId==55095&&b.casterGuid==1)assert(b.remainingMs==14990);
    glyphed.events();glyphed.advance(1990);
    bool oldTick=false;
    // The real spell_bonus_data row adds the original AP bonus to the authored
    // base 10. A recast from the modified row would exceed 100000, not 1000.
    for(const auto& e:glyphed.events())if(e.target==10&&e.spell==55078&&e.kind==LocalCombatEventKind::PeriodicDamage){assert(e.attempted>0&&e.attempted<1000);oldTick=true;}
    assert(oldTick); // the scheduled tick did not restart at the refresh

    Fixture immune;immune.p.glyphs[0]=772;seed(immune);const auto immuneBefore=ownDuration(immune,10,55078);
    immune.c->npcs[0].immuneSchoolMask=32;
    assert(immune.game.execute(immune.p,{LocalAction::CastSpell,10,50842},{&immune.p},immune.message));immune.advance(10);
    assert(ownDuration(immune,10,55078)==immuneBefore-10);
    Fixture blockedGlyph;blockedGlyph.p.glyphs[0]=772;seed(blockedGlyph);
    for(auto& s:blockedGlyph.c->spells)if(s.id==63334)s.unsupportedReason="Unreviewed glyph";
    const auto blockedBefore=ownDuration(blockedGlyph,10,55078);
    assert(blockedGlyph.game.execute(blockedGlyph.p,{LocalAction::CastSpell,10,50842},{&blockedGlyph.p},blockedGlyph.message));blockedGlyph.advance(10);
    assert(ownDuration(blockedGlyph,10,55078)==blockedBefore-10);
    Fixture otherDisease;otherDisease.p.glyphs[0]=772;auto secondKnight=otherDisease.p;secondKnight.guid=2;
    assert(otherDisease.game.execute(otherDisease.p,{LocalAction::CastSpell,10,55078},{&otherDisease.p,&secondKnight},otherDisease.message));
    assert(otherDisease.game.execute(secondKnight,{LocalAction::CastSpell,10,55095},{&otherDisease.p,&secondKnight},otherDisease.message));
    for(unsigned i=0;i<4;++i)otherDisease.game.tick(.25f,{&otherDisease.p,&secondKnight});
    const auto otherBefore=ownDuration(otherDisease,10,55095,2);
    assert(otherDisease.game.execute(otherDisease.p,{LocalAction::CastSpell,10,50842},{&otherDisease.p,&secondKnight},otherDisease.message));
    otherDisease.game.tick(.01f,{&otherDisease.p,&secondKnight});
    assert(ownDuration(otherDisease,10,55078)==14990&&ownDuration(otherDisease,10,55095,2)==otherBefore-10);
    assert(!ownDuration(otherDisease,11,55095)&&!ownDuration(otherDisease,10,55095));
    std::cout<<"PASS Glyph of Disease: own primary diseases/haste refresh, original snapshots and next tick retained, foreign disease/immune hit/refused glyph excluded\n";
}
