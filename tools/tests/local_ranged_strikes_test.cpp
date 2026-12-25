// 3.59 a hunter's RANGED class weapon strikes: Spell::EffectWeaponDmg of
// RANGED_ATTACK (Unit::CalculateDamage with the ranged weapon, its ammunition
// and the ranged attack power; Spell::CheckItems' SPELL_FAILED_NO_AMMO) for
// Aimed Shot and Kill Shot, Multi-Shot's Spell::SearchChainTargets (7.5 yd
// around the target, the caster's front arc, each jump the nearest to the last
// target, an arrow for every target), and Hunter's Mark's
// RANGED_ATTACK_POWER_ATTACKER_BONUS (Unit::MeleeDamageBonusDone's flat
// addition, SpellDamageBonusDone's attack power rows) with SPELL_ATTR5_LIMIT_N.
#include "local_group_rewards_fixture.hpp"
#include "game/local_cooldowns.hpp"
#include "game/local_glyph_import.hpp"
#include "game/local_ranged.hpp"
#include "game/local_spell_bonus.hpp"
#include "game/local_spell_import.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace wowee;

namespace {
constexpr uint32_t kAimedShot[]={19434,20900,20901,20902,20903,20904,27065,49049,49050};
constexpr uint32_t kKillShot[]={53351,61005,61006};
constexpr uint32_t kMultiShot[]={2643,14288,14289,14290,25294,27021,49047,49048};
constexpr uint32_t kHuntersMark[]={1130,14323,14324,14325,53338};
constexpr uint32_t kBow=2504,kArrow=2512;
struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;LocalRealmPlayer p=rewardPlayer(1);std::string message;uint64_t seen=0;
    Fixture(const std::vector<LocalSpellDefinition>& spells,uint32_t arrows=2000) {
        c->npcs[0].health=10000000;c->npcs[0].armor=0;c->npcs[0].damage=1;
        c->items.clear();
        for(uint32_t id:{kBow,kArrow}) {
            const auto* w=localMeleeItem(id);
            LocalItemDefinition item;item.id=id;item.name="Source item";item.stack=id==kArrow?1000:1;
            item.inventoryType=id==kBow&&w?w->inventoryType:24;c->items.push_back(item);
        }
        p.inventory.push_back({kBow,1});
        for(uint32_t left=arrows;left;){const auto stack=std::min<uint32_t>(left,1000);p.inventory.push_back({kArrow,uint16_t(stack)});left-=stack;}
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto& d:spells)c->spells.push_back(d);
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        game.useContent(c);game.seedGameObjectRandom(359);
        p.classId=3;p.level=80;p.knownSpells.clear();for(const auto& d:spells)p.knownSpells.push_back(d.id);
        p.equipment[17]=kBow;
        p.mana=p.maxMana=100000;p.resourceType=LocalResourceType::Mana;p.orientation=0;p.health=p.maxHealth=100000;
        place({{7.f,0.f}});
    }
    // Hostile creatures (guid 10, 11, ...) at the positions, in combat with
    // the hunter; the first is the explicit target of every cast.
    void place(const std::vector<std::pair<float,float>>& at) {
        std::vector<LocalRealmNpc> npcs;uint64_t guid=10;
        for(const auto& [x,y]:at) {
            auto n=rewardNpc(guid++);n.level=80;n.x=n.homeX=x;n.y=n.homeY=y;n.health=n.maxHealth=10000000;n.attackTimer=1000;
            n.threat[0]={1,1000};n.targetGuid=1;npcs.push_back(n);
        }
        game.setRemoteNpcs(npcs);
    }
    const LocalRealmNpc& npc(size_t i=0) {
        for(const auto& n:game.npcs())if(n.guid==10+i)return n;
        std::cerr<<"no creature "<<10+i<<"\n";std::abort();
    }
    void setHealth(size_t i,uint32_t health){auto all=game.npcs();for(auto& n:all)if(n.guid==10+i)n.health=health;game.setRemoteNpcs(all);}
    bool cast(uint32_t id,size_t target=0) {
        p.globalCooldownMs=0;p.cooldowns.clear();p.categoryCooldowns.clear();p.mana=p.maxMana;
        return game.execute(p,{LocalAction::CastSpell,npc(target).guid,id},{&p},message);
    }
    void mustCast(uint32_t id,size_t target=0){if(!cast(id,target)){std::cerr<<"cast "<<id<<": "<<message<<"\n";std::abort();}}
    uint32_t arrows()const{uint32_t k=0;for(const auto& s:p.inventory)if(s.itemId==kArrow)k+=s.count;return k;}
    std::vector<LocalCombatEvent> events() {
        std::vector<LocalCombatEvent> r;
        for(const auto& e:game.combatEvents())if(e.sequence>seen)r.push_back(e);
        if(!r.empty())seen=r.back().sequence;
        return r;
    }
    const LocalNpcBuff* buff(size_t i,uint32_t spell){for(const auto& b:npc(i).npcBuffs)if(b.spellId==spell)return &b;return nullptr;}
};
// The outcomes of a strike's damage events, every plain hit inside [low, high]
// and every critical inside twice of it.
struct Tally {
    unsigned hits=0,crits=0,misses=0;uint32_t seenLow=~0u,seenHigh=0;
    void add(const LocalCombatEvent& e,uint32_t low,uint32_t high,const char* what) {
        if(e.outcome==LocalMeleeOutcome::Miss){++misses;return;}
        const bool crit=e.outcome==LocalMeleeOutcome::Critical;
        if(!crit&&e.outcome!=LocalMeleeOutcome::Hit){std::cerr<<what<<": outcome "<<int(e.outcome)<<"\n";std::abort();}
        const uint32_t lo=crit?low*2:low,hi=crit?high*2:high;
        if(e.attempted<lo||e.attempted>hi){std::cerr<<what<<": "<<e.attempted<<" outside "<<lo<<"-"<<hi<<"\n";std::abort();}
        if(crit){++crits;return;}
        ++hits;seenLow=std::min(seenLow,e.attempted);seenHigh=std::max(seenHigh,e.attempted);
    }
};
}

int main(int argc,char** argv) {
    assert(argc==2);
    std::map<std::string,pipeline::DBCFile> tables;
    for(const auto* name:{"Spell","SpellRange","SpellCastTimes","SpellDuration","SpellIcon","SkillLineAbility","SkillLine","Talent","TalentTab","SpellRuneCost","SpellRadius",
                          "GlyphProperties","GlyphSlot"}) {
        std::ifstream file(std::filesystem::path(argv[1])/(std::string(name)+".dbc"),std::ios::binary);
        std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file),{}};assert(tables[name].load(bytes));
    }
    auto t=[&](const char* name){return &tables.at(name);};
    auto imported=importClientStarterSpells(t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),
        t("SpellIcon"),t("SkillLineAbility"),t("SkillLine"),t("Talent"),t("SpellRuneCost"),t("SpellRadius"));
    // Aimed Shot's first rank is a Marksmanship talent.
    game::detail::importClientTalents(imported,t("Talent"),t("TalentTab"),t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),
        t("SpellIcon"),t("SpellRuneCost"),t("SpellRadius"));
    game::detail::retireUnreachablePassives(imported);
    importClientGlyphs(imported,t("GlyphProperties"),t("GlyphSlot"),t("Spell"),t("SpellRange"),t("SpellCastTimes"),
        t("SpellDuration"),t("SpellIcon"),t("SpellRuneCost"),t("SpellRadius"));
    const auto find=[&](uint32_t id)->const LocalSpellDefinition*{for(const auto& d:imported.spells)if(d.id==id&&!d.npcOnly)return &d;return nullptr;};
    const auto audit=[&](uint32_t id){for(const auto& r:imported.audit)if(r.id==id)return r.status;return std::string("absent");};
    const auto admitted=[&](uint32_t id)->const LocalSpellDefinition&{
        const auto* d=find(id);
        if(!d||!d->unsupportedReason.empty()){std::cerr<<id<<": "<<(d?d->unsupportedReason:audit(id))<<"\n";std::abort();}
        return *d;
    };
    std::cout<<std::unitbuf;
    // --- the decoder ------------------------------------------------------------------------
    {
        for(const auto id:kAimedShot) {
            const auto& d=admitted(id);
            assert(d.weaponStrike&&d.normalizedWeapon&&d.weaponPercent==100&&d.sourceDamageClass==3&&localSpellRangedAttackType(d));
            assert(d.debuffHealingPct==-50&&d.debuffHealingSlot==1&&!d.rangedChain&&d.chainTargets<=1&&!d.targetAuraState);
        }
        assert(admitted(19434).damage==5&&admitted(49050).damage==408);
        for(const auto id:kKillShot) {
            const auto& d=admitted(id);
            assert(d.weaponStrike&&!d.normalizedWeapon&&d.weaponPercent==200&&!d.weaponPercentFirst&&d.targetAuraState==2&&
                   d.spellFamily==9&&(d.spellFamilyFlags[1]&0x800000u)&&localSpellRangedAttackType(d));
        }
        assert(admitted(53351).damage==205&&admitted(61006).damage==325);
        for(const auto id:kMultiShot) {
            const auto& d=admitted(id);
            if(!(d.weaponStrike&&d.normalizedWeapon&&d.rangedChain&&d.chainTargets==3&&d.chainRadius==7.5f&&d.chainMultiplierPermille==1000&&
                 !d.chainFromCaster&&localSpellRangedAttackType(d))) {
                std::cerr<<"Multi-Shot "<<id<<" strike="<<d.weaponStrike<<" chain="<<unsigned(d.chainTargets)<<" radius="<<d.chainRadius
                         <<" multiplier="<<d.chainMultiplierPermille<<"\n";std::abort();
            }
        }
        assert(admitted(49048).damage==408);
        for(const auto id:kHuntersMark) {
            const auto& d=admitted(id);
            assert(d.debuffRangedAttackerAp>0&&d.debuffRangedAttackerApSlot==1&&d.sourceLimitN&&!d.damage&&!d.weaponStrike);
            // SpellInfoCorrections: DmgClass MAGIC and SPELL_ATTR3_ALWAYS_HIT.
            assert(d.sourceDamageClass==1&&d.sourceAlwaysHit);
        }
        assert(admitted(1130).debuffRangedAttackerAp==20&&admitted(53338).debuffRangedAttackerAp==500);
        // Only Hunter's Mark carries SPELL_ATTR5_LIMIT_N among these.
        assert(!admitted(49050).sourceLimitN&&!admitted(49048).sourceLimitN&&!admitted(61006).sourceLimitN);
        std::cout<<"PASS decoder: 9 Aimed Shot ranks (normalized, -50 % healing), 3 Kill Shot ranks (200 %, below 20 % health), "
                   "8 Multi-Shot ranks (RANGED chain of 3 within 7.5 yd), 5 Hunter's Mark ranks (20-500 ranged attack power for its "
                   "attackers, SPELL_ATTR5_LIMIT_N)\n";
    }
    // --- Aimed Shot: the ranged weapon strike, one arrow per shot, no ammunition refused --------
    {
        const auto aimed=admitted(49050);
        Fixture f({aimed});
        const auto r=localRangedWeaponRange(f.p,*f.c,true);
        assert(r.active&&r.apMultiplier==2.8f&&r.ammoId==kArrow&&r.low<r.high);
        const auto rap=localRangedAttackPower(f.p,*f.c);assert(rap>0);
        const int32_t fixed=int32_t(408.f*r.totalPct);
        const uint32_t low=uint32_t(r.low)+uint32_t(fixed),high=uint32_t(r.high)+uint32_t(fixed);
        Tally tally;
        for(unsigned cast=0;cast<400;++cast) {
            const auto before=f.arrows();f.mustCast(49050);
            assert(f.arrows()+1==before);
            for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==49050)tally.add(e,low,high,"Aimed Shot");
        }
        assert(tally.hits&&tally.misses&&tally.seenLow<tally.seenHigh&&tally.hits+tally.crits+tally.misses==400);
        const auto* healing=f.buff(0,49050);assert(healing&&healing->healingPct==-50);
        Fixture dry({aimed},0);
        assert(!dry.cast(49050)&&dry.message=="No ammunition");
        std::cout<<"PASS Aimed Shot: "<<tally.hits<<" hits "<<tally.seenLow<<"-"<<tally.seenHigh<<" inside "<<low<<"-"<<high
                 <<" (the bow's damage + "<<rap<<" RAP / 14 x 2.8 + the arrows' DPS x 2.8, + 408), "<<tally.crits<<" critical, "
                 <<tally.misses<<" misses; one arrow a shot; -50 % healing; refused without ammunition\n";
    }
    // --- Kill Shot: below 20 % only, 200 % of (weapon + 325) + 40 % RAP ----------------------------
    {
        const auto kill=admitted(61006);
        Fixture f({kill});
        assert(!f.cast(61006)&&f.message=="You can't do that yet");
        f.setHealth(0,2000000); // exactly 20 % is not below
        assert(!f.cast(61006)&&f.message=="You can't do that yet");
        const auto r=localRangedWeaponRange(f.p,*f.c,false);
        assert(r.active&&r.apMultiplier!=2.8f&&r.apMultiplier>1.f);
        const auto rap=localRangedAttackPower(f.p,*f.c);
        const int32_t fixed=int32_t(325.f*r.totalPct),bonus=int32_t(float(int32_t(rap*.4f))*r.totalPct);
        const uint32_t low=(uint32_t(r.low)+uint32_t(fixed))*2+uint32_t(bonus),high=(uint32_t(r.high)+uint32_t(fixed))*2+uint32_t(bonus);
        Tally tally;
        for(unsigned cast=0;cast<300;++cast) {
            f.setHealth(0,1000000);
            const auto before=f.arrows();f.mustCast(61006);assert(f.arrows()+1==before);
            for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==61006)tally.add(e,low,high,"Kill Shot");
        }
        assert(tally.hits&&tally.seenLow<tally.seenHigh);
        std::cout<<"PASS Kill Shot: refused at and above 20 % health; "<<tally.hits<<" hits "<<tally.seenLow<<"-"<<tally.seenHigh
                 <<" inside "<<low<<"-"<<high<<" ((the bow's unnormalized roll, x "<<r.apMultiplier<<" s, + 325) x 2 + 0.4 x "<<rap
                 <<" RAP), "<<tally.crits<<" critical, "<<tally.misses<<" misses\n";
    }
    // --- Multi-Shot: Spell::SearchChainTargets for a RANGED class chain ---------------------------
    {
        const auto multi=admitted(49048);
        Fixture f({multi});
        // T (7, 0) the target; A (9, 1) is the nearest to T; B (11.5, 2.5) is
        // farther from T than C (6, 4.5) but nearer to A, the next chain source;
        // X (-0.3, 0) is within 7.5 yd of T behind the hunter; F (16, 0) is 9 yd
        // from T (5.1 from B: the area is around T, not around the chain source).
        f.place({{7.f,0.f},{9.f,1.f},{11.5f,2.5f},{6.f,4.5f},{-.3f,0.f},{16.f,0.f}});
        const auto r=localRangedWeaponRange(f.p,*f.c,true);
        const uint32_t low=uint32_t(r.low)+408,high=uint32_t(r.high)+408;
        std::map<uint64_t,unsigned> struck;Tally tally;
        for(unsigned cast=0;cast<200;++cast) {
            const auto before=f.arrows();f.mustCast(49048);
            assert(f.arrows()+3==before); // Spell::TakeAmmo for every target, hit or miss
            for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==49048) {
                ++struck[e.target];tally.add(e,low,high,"Multi-Shot");
            }
        }
        if(struck.size()!=3||struck[10]!=200||struck[11]!=200||struck[12]!=200) {
            for(const auto& [guid,n]:struck)std::cerr<<guid<<": "<<n<<"\n";
            std::abort();
        }
        assert(tally.hits&&tally.misses&&tally.seenLow<tally.seenHigh);
        // The creature's object size (its combat reach, 0.389 yd without a
        // model row) widens the 7.5 yd: 7.8 yd is inside, 7.95 yd is not.
        Fixture edge({multi});
        edge.place({{7.f,0.f},{7.f,-7.8f},{7.f,7.95f}});
        struck.clear();
        for(unsigned cast=0;cast<20;++cast) {
            const auto before=edge.arrows();edge.mustCast(49048);assert(edge.arrows()+2==before);
            for(const auto& e:edge.events())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==49048)++struck[e.target];
        }
        assert(struck.size()==2&&struck[10]==20&&struck[11]==20);
        // Alone, the target takes the one arrow.
        Fixture alone({multi});
        const auto before=alone.arrows();alone.mustCast(49048);assert(alone.arrows()+1==before);
        std::cout<<"PASS Multi-Shot: the target, the nearest to it and the nearest to that one, "<<tally.hits<<" hits inside "
                 <<low<<"-"<<high<<", "<<tally.misses<<" misses (each target its own roll); not behind the hunter, not beyond "
                   "7.5 yd + the combat reach of the target; an arrow for every target\n";
    }
    // --- Hunter's Mark: the attackers' ranged attack power, one mark per hunter -------------------
    {
        const auto mark=admitted(53338),aimed=admitted(49050),arcane=admitted(49045),kill=admitted(61006),sting=admitted(49001);
        Fixture f({mark,aimed,arcane,kill,sting});
        f.place({{7.f,0.f},{9.f,1.f}});
        f.mustCast(53338,0);
        const auto* held=f.buff(0,53338);assert(held&&held->rangedAttackerAp==500&&held->casterGuid==1);
        const int32_t flat=int32_t(500.f/14.f*2.8f);assert(flat==100);
        const auto r=localRangedWeaponRange(f.p,*f.c,true);
        const uint32_t low=uint32_t(r.low)+408+uint32_t(flat),high=uint32_t(r.high)+408+uint32_t(flat);
        Tally aimedTally;
        for(unsigned cast=0;cast<200;++cast) {
            f.mustCast(49050);
            for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==49050)aimedTally.add(e,low,high,"Aimed Shot under the mark");
        }
        assert(aimedTally.hits&&aimedTally.seenHigh>uint32_t(r.high)+408); // above the unmarked maximum
        // Kill Shot: unnormalized, the flat part is 500 / 14 x the bow's speed.
        const auto slow=localRangedWeaponRange(f.p,*f.c,false);
        const int32_t slowFlat=int32_t(500.f/14.f*slow.apMultiplier);
        const auto rap=localRangedAttackPower(f.p,*f.c);
        const uint32_t killBonus=uint32_t(int32_t(float(int32_t(rap*.4f))*slow.totalPct));
        const uint32_t killLow=(uint32_t(slow.low)+325)*2+killBonus+uint32_t(slowFlat),killHigh=(uint32_t(slow.high)+325)*2+killBonus+uint32_t(slowFlat);
        Tally killTally;
        for(unsigned cast=0;cast<100;++cast) {
            f.setHealth(0,1000000);f.mustCast(61006);
            for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==61006)killTally.add(e,killLow,killHigh,"Kill Shot under the mark");
        }
        assert(killTally.hits);
        // Arcane Shot's spell_bonus_data ap row reads RAP + the mark.
        const uint32_t arcaneBase=arcane.damage+uint32_t(int32_t(.15f*(rap+500.f)));
        unsigned arcaneHits=0;
        for(unsigned cast=0;cast<50;++cast) {
            f.mustCast(49045);
            for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==49045&&e.outcome==LocalMeleeOutcome::Hit) {
                if(e.attempted!=arcaneBase){std::cerr<<"Arcane Shot "<<e.attempted<<" != "<<arcaneBase<<"\n";std::abort();}
                ++arcaneHits;
            }
        }
        assert(arcaneHits);
        // Serpent Sting's ap_dot row reads RAP + the mark at the application.
        const uint32_t stingTick=242+uint32_t(int32_t(.04f*(rap+500.f)));
        uint32_t tick=0;
        for(unsigned cast=0;cast<50&&!tick;++cast) {
            f.mustCast(49001);
            for(unsigned step=0;step<16&&!tick;++step){f.game.tick(.25f,{&f.p});
                for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::PeriodicDamage&&e.spell==49001)tick=e.attempted;}
        }
        if(tick!=stingTick){std::cerr<<"Serpent Sting tick "<<tick<<" != "<<stingTick<<"\n";std::abort();}
        // A second creature marked: SPELL_ATTR5_LIMIT_N takes the first mark away.
        f.mustCast(53338,1);
        assert(!f.buff(0,53338)&&f.buff(1,53338)&&f.buff(1,53338)->rangedAttackerAp==500);
        // A lower rank on the same creature replaces it (the same rank chain).
        const auto first=admitted(1130);
        Fixture ranks({first,mark});ranks.mustCast(53338);ranks.mustCast(1130);
        assert(!ranks.buff(0,53338)&&ranks.buff(0,1130)&&ranks.buff(0,1130)->rangedAttackerAp==20);
        std::cout<<"PASS Hunter's Mark: 500 ranged attack power for the creature's attackers - Aimed Shot +"<<flat
                 <<" (500 / 14 x 2.8), Kill Shot +"<<slowFlat<<" (500 / 14 x "<<slow.apMultiplier<<" s), Arcane Shot "<<arcaneBase
                 <<" (0.15 x ("<<rap<<" + 500)), Serpent Sting's tick "<<stingTick<<" (242 + 0.04 x ("<<rap<<" + 500)); a new mark removes the hunter's mark on another creature\n";
    }
    // --- the glyphs: Hunter's Mark +20 % (EFFECT2), Aimed Shot -2 s, Multi-Shot -1 s, Kill Shot -6 s ---
    {
        const auto mark=admitted(53338),aimed=admitted(49050),multi=admitted(49048),kill=admitted(61006);
        Fixture f({mark,aimed,multi,kill});
        // GlyphProperties 351 / 361 / 364 / 692 and their passives.
        const std::map<uint16_t,uint32_t> glyphs{{351,56824},{361,56829},{364,56836},{692,63067}};
        for(const auto& [glyph,spell]:glyphs) {
            const auto* g=find(spell);
            if(!g||!g->unsupportedReason.empty()||!g->passive||g->glyphId!=glyph){std::cerr<<"glyph "<<spell<<": "<<(g?g->unsupportedReason:audit(spell))<<"\n";std::abort();}
            f.c->spells.push_back(*g);
            const auto row=std::find_if(imported.glyphContent.glyphs.begin(),imported.glyphContent.glyphs.end(),[&](const auto& r){return r.id==glyph;});
            assert(row!=imported.glyphContent.glyphs.end()&&row->spellId==spell&&row->type==0);f.c->glyphs.push_back(*row);
        }
        std::sort(f.c->spells.begin(),f.c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        std::sort(f.c->glyphs.begin(),f.c->glyphs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        f.game.useContent(f.c);f.place({{7.f,0.f}});
        // Aimed Shot and Multi-Shot share category 85 (10 s), Kill Shot has 1226
        // (15 s); SPELLMOD_COOLDOWN shortens the category recovery too.
        assert(aimed.cooldownCategory==85&&multi.cooldownCategory==85&&kill.cooldownCategory==1226&&!aimed.cooldownMs&&!multi.cooldownMs&&!kill.cooldownMs);
        assert(aimed.categoryCooldownMs==10000&&multi.categoryCooldownMs==10000&&kill.categoryCooldownMs==15000);
        const auto recovery=[&](const LocalSpellDefinition& d){return localSpellRecoveryDuration(f.p,*f.c,d,true);};
        assert(recovery(aimed)==10000&&recovery(multi)==10000&&recovery(kill)==15000);
        f.p.glyphs={361,0,0,351,0,364};
        assert(recovery(aimed)==8000&&recovery(multi)==9000&&recovery(kill)==15000);
        f.mustCast(53338);
        const auto* held=f.buff(0,53338);
        if(!held||held->rangedAttackerAp!=600){std::cerr<<"glyphed mark "<<(held?held->rangedAttackerAp:-1)<<"\n";std::abort();}
        f.p.glyphs={361,0,0,692,0,364};
        assert(recovery(kill)==9000&&recovery(aimed)==10000);
        std::cout<<"PASS glyphs: Hunter's Mark 600 (+20 % on its second effect); the category recovery of Aimed Shot 10 -> 8 s, "
                   "Multi-Shot 10 -> 9 s, Kill Shot 15 -> 9 s\n";
    }
    // --- Auto Shot under the mark --------------------------------------------------------------
    {
        const auto mark=admitted(53338);
        LocalSpellDefinition autoShot;autoShot.id=75;autoShot.name="Auto Shot";autoShot.clientSpell=true;autoShot.rangedAutoProfile=1;
        autoShot.sourceDamageClass=3;autoShot.schoolMask=1;autoShot.range=35;autoShot.minRange=5;autoShot.requiredItemClass=2;
        autoShot.requiredItemSubclasses=262156;
        Fixture f({mark,autoShot});
        // Kept in the region selector while it ticks: an authored spawn.
        auto n=rewardNpc(0);n.spawnId=10;n.guid=0xf130000000000000ULL|n.spawnId;n.level=80;n.x=n.homeX=20;n.y=n.homeY=0;
        n.health=n.maxHealth=10000000;n.attackTimer=1000;
        f.c->spawns.push_back({n.spawnId,n.entry,n.mapId,n.x,n.y,n.z,n.orientation});
        f.game.useContent(f.c);f.game.tick(0,{&f.p});f.game.setRemoteNpcs({n});
        const auto w=localRangedAmounts(f.p,*f.c,autoShot);assert(w.active&&w.basePeriodMs);
        const auto shoot=[&](unsigned shots,uint32_t low,uint32_t high) {
            f.p.globalCooldownMs=0;f.p.cooldowns.clear();
            if(!f.game.execute(f.p,{LocalAction::CastSpell,n.guid,75},{&f.p},f.message)){std::cerr<<f.message<<"\n";std::abort();}
            unsigned hits=0,seen=0;
            for(unsigned step=0;step<4000&&seen<shots;++step) {
                f.game.tick(.05f,{&f.p});
                for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::PlayerRanged) {
                    ++seen;if(e.outcome!=LocalMeleeOutcome::Hit||e.blocked)continue;
                    if(e.attempted<low||e.attempted>high){std::cerr<<"Auto Shot "<<e.attempted<<" outside "<<low<<"-"<<high<<"\n";std::abort();}
                    ++hits;
                }
                // The creature would close in to melee: it stays at 20 yd.
                auto all=f.game.npcs();for(auto& m:all){m.x=20;m.y=0;}f.game.setRemoteNpcs(all);
            }
            assert(seen>=shots&&hits);
            f.game.execute(f.p,{LocalAction::StopAttack},{&f.p},f.message);
            return hits;
        };
        const unsigned plain=shoot(20,uint32_t(w.low),uint32_t(w.high));
        f.p.globalCooldownMs=0;
        if(!f.game.execute(f.p,{LocalAction::CastSpell,n.guid,53338},{&f.p},f.message)){std::cerr<<f.message<<"\n";std::abort();}
        const float attackerFlat=float(int32_t(500.f/14.f*float(w.basePeriodMs)/1000.f));
        const unsigned marked=shoot(20,uint32_t(w.low+attackerFlat),uint32_t(w.high+attackerFlat));
        std::cout<<"PASS Auto Shot: "<<plain<<" hits "<<uint32_t(w.low)<<"-"<<uint32_t(w.high)<<" unmarked, "<<marked<<" hits +"
                 <<attackerFlat<<" (500 / 14 x "<<w.basePeriodMs<<" ms) under Hunter's Mark\n";
    }
    std::cout<<"ALL RANGED STRIKE TESTS PASSED\n";
}
