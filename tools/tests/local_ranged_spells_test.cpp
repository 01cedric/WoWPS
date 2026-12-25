// 3.44 a character's RANGED class spells: SpellInfo::CalcCastTime's negative
// cast time (instant), Unit::MeleeSpellHitResult as RANGED_ATTACK (miss,
// deflection, never dodge / parry / block), the critical chance of
// m_attackType, Spell::TakeAmmo at the launch, and Spell::CheckCast's
// TargetAuraState HEALTHLESS_20_PERCENT - Arcane Shot and Hammer of Wrath.
#include "local_group_rewards_fixture.hpp"
#include "game/local_ranged.hpp"
#include "game/local_spell_bonus.hpp"
#include "game/local_spell_import.hpp"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <tuple>
using namespace wowee;

namespace {
constexpr uint32_t kArcaneShot[]={3044,14281,14282,14283,14284,14285,14286,14287,27019,49044,49045};
constexpr uint32_t kHammerOfWrath[]={24275,24274,24239,27180,48805,48806};
constexpr uint32_t kSerpentSting[]={1978,13549,13550,13551,13552,13553,13554,13555,25295,27016,49000,49001};
constexpr uint32_t kSword=25,kBow=2504,kGun=2508,kArrow=2512,kBullet=2516,kWand=11287;
struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;LocalRealmPlayer p=rewardPlayer(1);LocalRealmNpc n=rewardNpc();std::string message;uint64_t seen=0;
    Fixture(const LocalSpellDefinition& spell,uint8_t classId,uint32_t weapon,uint32_t ammo,uint16_t ammoCount=100) {
        c->npcs[0].health=10000000;c->npcs[0].armor=0;c->npcs[0].damage=1;
        c->items.clear();
        for(uint32_t id:{weapon,ammo})if(id) {
            const auto* w=localMeleeItem(id);
            LocalItemDefinition item;item.id=id;item.name="Source item";item.stack=id==ammo?1000:1;
            item.inventoryType=id==weapon&&w?w->inventoryType:24;c->items.push_back(item);
            p.inventory.push_back({id,uint16_t(id==ammo?ammoCount:1)});
        }
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        c->spells.push_back(spell);std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        game.useContent(c);
        p.classId=classId;p.level=80;p.knownSpells={spell.id};
        if(const auto* w=weapon?localMeleeItem(weapon):nullptr)p.equipment[w->inventoryType==15||w->inventoryType==25||w->inventoryType==26?17:15]=weapon;
        p.mana=p.maxMana=100000;p.resourceType=LocalResourceType::Mana;p.orientation=0;p.health=p.maxHealth=100000;
        n.level=80;n.x=n.homeX=20;n.y=n.homeY=0;n.health=n.maxHealth=10000000;n.attackTimer=1000;
        game.setRemoteNpcs({n});
    }
    bool cast(uint32_t id){p.globalCooldownMs=0;p.cooldowns.clear();p.categoryCooldowns.clear();p.mana=p.maxMana;
        return game.execute(p,{LocalAction::CastSpell,n.guid,id},{&p},message);}
    uint32_t count(uint32_t item)const{uint32_t k=0;for(const auto& s:p.inventory)if(s.itemId==item)k+=s.count;return k;}
    std::vector<LocalCombatEvent> events(){std::vector<LocalCombatEvent> r;for(const auto& e:game.combatEvents())if(e.sequence>seen)r.push_back(e);if(!r.empty())seen=r.back().sequence;return r;}
};
}

int main(int argc,char** argv) {
    assert(argc==2);
    std::map<std::string,pipeline::DBCFile> tables;
    for(const auto* name:{"Spell","SpellRange","SpellCastTimes","SpellDuration","SpellIcon","SkillLineAbility","SkillLine","Talent","SpellRuneCost","SpellRadius"}) {
        std::ifstream file(std::filesystem::path(argv[1])/(std::string(name)+".dbc"),std::ios::binary);
        std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file),{}};assert(tables[name].load(bytes));
    }
    auto t=[&](const char* name){return &tables.at(name);};
    auto imported=importClientStarterSpells(t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),
        t("SpellIcon"),t("SkillLineAbility"),t("SkillLine"),t("Talent"),t("SpellRuneCost"),t("SpellRadius"));
    const auto find=[&](uint32_t id)->const LocalSpellDefinition*{for(const auto& d:imported.spells)if(d.id==id&&!d.npcOnly)return &d;return nullptr;};
    const auto audit=[&](uint32_t id){for(const auto& r:imported.audit)if(r.id==id)return r.status;return std::string("absent");};
    for(const auto id:kArcaneShot) {
        const auto* d=find(id);
        if(!d||!d->unsupportedReason.empty()){std::cerr<<"Arcane Shot "<<id<<": "<<(d?d->unsupportedReason:audit(id))<<"\n";std::abort();}
        assert(!d->castTimeMs&&d->sourceDamageClass==3&&d->sourceUsesRangedSlot&&d->requiredItemClass==2&&d->requiredItemSubclasses==0x4000c);
        assert(d->range==35.f&&d->minRange==0.f&&d->sourceRangeFlags==2&&d->schoolMask==64&&!d->targetAuraState);
        assert(localRangedWeaponSpell(*d)&&localSpellRangedAttackType(*d));
    }
    for(const auto id:kHammerOfWrath) {
        const auto* d=find(id);
        if(!d||!d->unsupportedReason.empty()){std::cerr<<"Hammer of Wrath "<<id<<": "<<(d?d->unsupportedReason:audit(id))<<"\n";std::abort();}
        assert(d->targetAuraState==2&&d->sourceDamageClass==3&&d->requiredItemClass<0&&d->schoolMask==2&&d->range==30.f);
        assert(!localRangedWeaponSpell(*d)&&!localSpellRangedAttackType(*d));
    }
    for(const auto id:kSerpentSting) {
        const auto* d=find(id);
        if(!d||!d->unsupportedReason.empty()){std::cerr<<"Serpent Sting "<<id<<": "<<(d?d->unsupportedReason:audit(id))<<"\n";std::abort();}
        assert(!d->castTimeMs&&d->sourceDamageClass==3&&d->periodicDamage&&!d->damage&&d->periodicIntervalMs==3000&&d->durationMs==15000&&d->schoolMask==8);
    }
    assert(find(49000)->periodicDamage==198); // rank 11's MOD_DAMAGE_FROM_CASTER has no die side: CalcValue 0
    for(const auto id:{5116u,1715u,2974u}) {
        const auto* d=find(id);
        if(!d||!d->unsupportedReason.empty()){std::cerr<<"snare "<<id<<": "<<(d?d->unsupportedReason:audit(id))<<"\n";std::abort();}
        assert(d->snarePercent==50&&!d->damage&&!d->periodicDamage);
    }
    assert(find(5116)->durationMs==4000&&find(1715)->durationMs==15000&&find(2974)->durationMs==10000);
    // Black Arrow's MOD_DAMAGE_FROM_CASTER is 6 %: still refused.
    assert(!find(63668)||!find(63668)->unsupportedReason.empty());
    std::cout<<"PASS decoder: 11 Arcane Shot ranks (SpellCastTimes 18 is instant, RANGED class, bow/gun/crossbow), "
               "6 Hammer of Wrath ranks (TargetAuraState HEALTHLESS_20_PERCENT), 12 Serpent Sting ranks, "
               "Concussive Shot, Hamstring and Wing Clip (-50 % speed)\n";

    // --- ammunition ----------------------------------------------------------------
    {
        const auto arcane=*find(3044);
        Fixture bow(arcane,3,kBow,kArrow);assert(localSpellAmmoToTake(bow.p,*bow.c)==kArrow);
        Fixture gunWithArrows(arcane,3,kGun,kArrow);assert(!localSpellAmmoToTake(gunWithArrows.p,*gunWithArrows.c));
        Fixture gun(arcane,3,kGun,kBullet);assert(localSpellAmmoToTake(gun.p,*gun.c)==kBullet);
        Fixture wand(arcane,8,kWand,0);assert(!localSpellAmmoToTake(wand.p,*wand.c));
        std::cout<<"PASS ammunition: arrows for a bow, bullets for a gun, none for a wand\n";
    }
    // --- the hit roll ----------------------------------------------------------------
    {
        const auto arcane=*find(49045);
        Fixture f(arcane,3,kBow,kArrow);
        const auto missChance=uint32_t(std::clamp(5.f-localRangedHitChance(f.p,*f.c),0.f,60.f)*100.f);
        assert(missChance==500);
        assert(localRollRangedSpell(f.p,f.n,*f.c,arcane,499,9999,0)==LocalMeleeOutcome::Miss);
        assert(localRollRangedSpell(f.p,f.n,*f.c,arcane,500,9999,0)==LocalMeleeOutcome::Hit);
        assert(localRollRangedSpell(f.p,f.n,*f.c,arcane,500,9999,3000)==LocalMeleeOutcome::Deflect);
        assert(localRollRangedSpell(f.p,f.n,*f.c,arcane,3500,9999,3000)==LocalMeleeOutcome::Hit);
        auto alwaysHit=arcane;alwaysHit.sourceAlwaysHit=true;
        assert(localRollRangedSpell(f.p,f.n,*f.c,alwaysHit,0,9999,3000)==LocalMeleeOutcome::Hit);
        auto noMiss=arcane;noMiss.sourceNoAttackMiss=true;
        assert(localRollRangedSpell(f.p,f.n,*f.c,noMiss,0,9999,3000)==LocalMeleeOutcome::Deflect);
        auto noDefense=arcane;noDefense.sourceNoActiveDefense=true;
        assert(localRollRangedSpell(f.p,f.n,*f.c,noDefense,500,9999,3000)==LocalMeleeOutcome::Hit);
        // The ranged critical chance for a ranged weapon spell; three levels
        // above, the miss grows to 5 + 1 + (15 - 10) x 0.4 = 8 % and the
        // critical chance loses 15 x 0.04 = 0.6 %.
        const float ranged=localRangedCritChance(f.p,*f.c);assert(ranged>.6f);
        const auto rangedCrit=uint32_t(ranged*100.f);
        assert(localRollRangedSpell(f.p,f.n,*f.c,arcane,9999,rangedCrit-1,0)==LocalMeleeOutcome::Critical);
        assert(localRollRangedSpell(f.p,f.n,*f.c,arcane,9999,rangedCrit+1,0)==LocalMeleeOutcome::Hit);
        auto high=f.n;high.level=83;
        assert(localRollRangedSpell(f.p,high,*f.c,arcane,799,0,0)==LocalMeleeOutcome::Miss);
        assert(localRollRangedSpell(f.p,high,*f.c,arcane,800,0,0)==LocalMeleeOutcome::Critical);
        const auto highCrit=uint32_t((ranged-.6f)*100.f);
        assert(localRollRangedSpell(f.p,high,*f.c,arcane,9999,highCrit+1,0)==LocalMeleeOutcome::Hit);
        // Hammer of Wrath is BASE_ATTACK: the melee critical chance.
        const auto hammer=*find(48806);
        Fixture h(hammer,2,0,0);
        const auto meleeCrit=uint32_t(localMeleeStats(h.p,*h.c).crit*100.f);assert(meleeCrit);
        assert(localRollRangedSpell(h.p,h.n,*h.c,hammer,9999,meleeCrit-1,0)==LocalMeleeOutcome::Critical);
        assert(localRollRangedSpell(h.p,h.n,*h.c,hammer,9999,meleeCrit+1,0)==LocalMeleeOutcome::Hit);
        std::cout<<"PASS hit roll: 5 % miss, deflection on the same roll, ALWAYS_HIT / NO_ATTACK_MISS / NO_ACTIVE_DEFENSE, "
                   "the ranged critical ("<<ranged<<" %) for Arcane Shot and the melee one ("<<meleeCrit/100.f<<" %) for Hammer of Wrath\n";
    }
    // --- Arcane Shot through a cast ---------------------------------------------------
    {
        const auto arcane=*find(49045);
        Fixture f(arcane,3,kBow,kArrow);
        const auto rap=localRangedAttackPower(f.p,*f.c);assert(rap>0);
        const uint32_t base=arcane.damage+uint32_t(.15f*rap);
        unsigned hits=0,crits=0,misses=0,other=0,casts=0;
        // 3.52 the ranged critical is 0.64 %: 400 casts saw none about one run in
        // thirteen. A fixed seed and 1500 casts make the three outcomes certain.
        f.game.seedGameObjectRandom(352);
        for(;casts<1500;++casts) {
            const auto before=f.count(kArrow);
            if(!f.cast(49045)){std::cerr<<f.message<<"\n";std::abort();}
            assert(f.count(kArrow)+1==before); // one arrow per cast, hit or miss
            for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==49045) {
                if(e.outcome==LocalMeleeOutcome::Miss)++misses;
                else if(e.outcome==LocalMeleeOutcome::Critical){++crits;assert(e.attempted==base*2);}
                else if(e.outcome==LocalMeleeOutcome::Hit){++hits;assert(e.attempted==base);}
                else ++other;
            }
            if(f.count(kArrow)<5)f.p.inventory.push_back({kArrow,100});
        }
        assert(hits&&crits&&misses&&!other);
        // Without ammunition the shot still flies (no SPELL_FAILED_NO_AMMO for
        // SCHOOL_DAMAGE) and takes nothing.
        Fixture dry(arcane,3,kBow,0);
        assert(dry.cast(49045));
        // No bow: EquippedItemClass fails; too close: the RANGED range type.
        Fixture unarmed(arcane,3,0,kArrow);
        assert(!unarmed.cast(49045)&&unarmed.message=="Required spell equipment is not equipped");
        Fixture close(arcane,3,kBow,kArrow);close.n.x=close.n.homeX=2;close.game.setRemoteNpcs({close.n});
        assert(!close.cast(49045));
        std::cout<<"PASS Arcane Shot: "<<hits<<" hits of "<<base<<" (492 + 0.15 x "<<rap<<" RAP), "<<crits<<" critical x2, "
                 <<misses<<" misses, no dodge or parry; one arrow per shot; no ammunition taken without any; bow and range required\n";
    }
    // --- Hammer of Wrath: below 20 % only ----------------------------------------------
    {
        const auto hammer=*find(48806);
        Fixture f(hammer,2,0,0);
        assert(!f.cast(48806)&&f.message=="You can't do that yet");
        f.n.health=uint32_t(float(f.n.maxHealth)*20.f/100.f);f.game.setRemoteNpcs({f.n});
        assert(!f.cast(48806)&&f.message=="You can't do that yet"); // exactly 20 % is not below
        f.n.health-=1;f.game.setRemoteNpcs({f.n});
        const auto ap=localMeleeStats(f.p,*f.c).attackPower;
        bool landed=false;
        for(unsigned attempt=0;attempt<100&&!landed;++attempt) {
            if(!f.cast(48806)){std::cerr<<f.message<<"\n";std::abort();}
            for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==48806&&e.outcome==LocalMeleeOutcome::Hit) {
                const uint32_t low=1139+uint32_t(.15f*ap),high=1257+uint32_t(.15f*ap);
                assert(e.attempted>=low&&e.attempted<=high);landed=true;
            }
            f.n.health=uint32_t(float(f.n.maxHealth)*.1f);f.game.setRemoteNpcs({f.n});
        }
        assert(landed);
        std::cout<<"PASS Hammer of Wrath: refused at and above 20 % health, 1139-1257 + 0.15 x "<<ap<<" AP below it\n";
    }
    // --- Serpent Sting: the ranged roll, 0.04 x RAP per tick, no ammunition -----------
    {
        const auto sting=*find(49001);
        Fixture f(sting,3,kBow,kArrow);
        // 3.60 a fixed seed, and the creature kept at 20 yd: a missed first
        // sting let it close in and the next cast fail on its minimum range
        // about one run in twenty.
        f.game.seedGameObjectRandom(360);
        const auto rap=localRangedAttackPower(f.p,*f.c);
        uint32_t tick=0;unsigned casts=0;
        while(!tick&&casts<50) {
            const auto arrows=f.count(kArrow);
            if(!f.cast(49001)){std::cerr<<f.message<<"\n";std::abort();}
            ++casts;assert(f.count(kArrow)==arrows); // no damage effect at launch: no TakeAmmo
            for(unsigned step=0;step<16&&!tick;++step){f.game.tick(.25f,{&f.p});
                for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::PeriodicDamage&&e.spell==49001)tick=e.attempted;
                auto all=f.game.npcs();for(auto& m:all){m.x=20;m.y=0;}f.game.setRemoteNpcs(all);}
        }
        assert(tick==242+uint32_t(.04f*rap));
        std::cout<<"PASS Serpent Sting: tick "<<tick<<" = 242 + 0.04 x "<<rap<<" RAP, no arrow spent\n";
    }
    // --- the snares: on a hit only ----------------------------------------------------
    for(const auto [id,classId,weapon,range]:{std::tuple{5116u,uint8_t(3),kBow,20.f},std::tuple{2974u,uint8_t(3),kSword,1.f},std::tuple{1715u,uint8_t(1),kSword,1.f}}) {
        const auto spell=*find(id);
        Fixture f(spell,classId,weapon,weapon==kBow?kArrow:0);
        if(classId==1){f.p.resourceType=LocalResourceType::Rage;f.p.maxMana=1000;f.p.formSpellId=2457;} // Battle Stance
        f.n.x=f.n.homeX=range;f.game.setRemoteNpcs({f.n});
        unsigned slowed=0,missed=0;
        for(unsigned attempt=0;attempt<300;++attempt) {
            if(!f.cast(id)){std::cerr<<spell.name<<": "<<f.message<<"\n";std::abort();}
            for(const auto& e:f.events())if(e.spell==id&&localOutcomeNullifiesDamage(e.outcome))++missed;
            for(const auto& n:f.game.npcs())if(n.guid==f.n.guid)for(const auto& a:n.snares)if(a.spellId==id&&a.remainingMs){++slowed;assert(a.percent==50);}
            f.n.snares.clear();f.game.setRemoteNpcs({f.n});
        }
        assert(slowed&&missed&&slowed+missed==300);
        std::cout<<"PASS "<<spell.name<<": "<<slowed<<" casts slowed the creature by 50 %, "<<missed<<" missed or were avoided\n";
    }
    std::cout<<"ALL RANGED SPELL TESTS PASSED\n";
}
