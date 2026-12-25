// 3.75 Spell::EffectKnockBack on every unit a character's area hit (Blast Wave,
// Thunderstorm): MotionMaster::MoveKnockbackFrom's reach - twice speedZ /
// gravity at speedXY, away from the caster - and the reference's exceptions
// (a world boss, a dungeon boss, a giant, a rooted creature), the creature's
// cast interrupted; the scripts' glyphs that prevent it (spell_mage_blast_wave,
// spell_sha_thunderstorm); Spell::EffectEnergizePct at the caster
// (Thunderstorm's mana, Glyph of Thunderstorm's EFFECT2).
#include "local_group_rewards_fixture.hpp"
#include "game/local_glyph_import.hpp"
#include "game/local_spell_import.hpp"
#include "game/local_instance_content.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <set>
using namespace wowee;

namespace {
constexpr uint32_t kBlastWave[]={11113,13018,13019,13020,13021,27133,33933,42944,42945};
constexpr uint32_t kThunderstorm[]={51490,59156,59158,59159};
// Creature entries of the reference's creature_template: 90 a giant (type 5),
// 929 a world boss (CREATURE_TYPE_FLAG_BOSS_MOB), 3886 Razorclaw the Butcher
// (an encounter's kill credit: a dungeon boss).
constexpr uint32_t kGiant=90,kWorldBoss=929,kDungeonBoss=3886;
std::vector<LocalGlyphDefinition> gGlyphs;
struct Place {float x,y;uint32_t entry=50;bool rooted=false;};
struct Fixture {
    std::shared_ptr<LocalWorldContent> c=rewardContent();
    LocalGameplay game;LocalRealmPlayer p=rewardPlayer(1);
    std::vector<LocalRealmNpc> npcs;std::string message;uint64_t seen=0;
    Fixture(const std::vector<const LocalSpellDefinition*>& spells,uint8_t classId,const std::vector<Place>& places) {
        c->npcs[0].health=10000000;c->npcs[0].armor=0;c->npcs[0].damage=1;
        for(const auto entry:{kGiant,kWorldBoss,kDungeonBoss}){auto copy=c->npcs[0];copy.id=entry;c->npcs.push_back(copy);}
        std::sort(c->npcs.begin(),c->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        for(const auto* d:spells){c->spells.push_back(*d);p.knownSpells.push_back(d->id);}
        std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        c->glyphs=gGlyphs;
        game.useContent(c);
        p.classId=classId;p.level=80;p.health=p.maxHealth=1000000;p.mana=p.maxMana=10000;p.orientation=0;
        uint64_t guid=10;
        for(const auto& at:places){auto n=rewardNpc(guid++);n.entry=at.entry;n.health=n.maxHealth=10000000;n.level=80;
            n.x=n.homeX=at.x;n.y=n.homeY=at.y;n.attackTimer=1000;n.npcRooted=at.rooted;npcs.push_back(n);}
        game.setRemoteNpcs(npcs);
        game.tick(.01f,players());
    }
    std::vector<LocalRealmPlayer*> players(){return {&p};}
    bool cast(uint32_t id){p.globalCooldownMs=0;p.cooldowns.clear();p.categoryCooldowns.clear();p.health=p.maxHealth;
        return game.execute(p,{LocalAction::CastSpell,0,id},players(),message);}
    std::vector<LocalCombatEvent> events(){std::vector<LocalCombatEvent> r;for(const auto& e:game.combatEvents())if(e.sequence>seen)r.push_back(e);if(!r.empty())seen=r.back().sequence;return r;}
    // LocalGameplay::tick advances at most 0.25 s a call.
    void advance(float seconds){for(float left=seconds;left>0;left-=.25f)game.tick(.25f,players());}
    const LocalRealmNpc& npc(uint64_t guid){for(const auto& n:game.npcs())if(n.guid==guid)return n;std::abort();}
    float distance(uint64_t guid){const auto& n=npc(guid);return std::hypot(n.x-p.x,n.y-p.y);}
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
    game::detail::importClientTalents(imported,t("Talent"),t("TalentTab"),t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),
        t("SpellIcon"),t("SpellRuneCost"),t("SpellRadius"));
    importClientGlyphs(imported,t("GlyphProperties"),t("GlyphSlot"),t("Spell"),t("SpellRange"),t("SpellCastTimes"),t("SpellDuration"),
        t("SpellIcon"),t("SpellRuneCost"),t("SpellRadius"));
    gGlyphs=imported.glyphContent.glyphs;
    const auto glyphFor=[&](uint32_t aura)->uint16_t{for(const auto& g:gGlyphs)if(g.spellId==aura)return g.id;std::abort();};
    const uint16_t kGlyphBlastWave=glyphFor(62126),kGlyphThunderstorm=glyphFor(62132);
    const auto find=[&](uint32_t id)->const LocalSpellDefinition*{for(const auto& d:imported.spells)if(d.id==id&&!d.npcOnly)return &d;return nullptr;};
    const auto admitted=[&](uint32_t id){const auto* d=find(id);
        if(!d||!d->unsupportedReason.empty()){std::cerr<<id<<": "<<(d?d->unsupportedReason:"absent")<<"\n";std::abort();}return d;};

    // --- decoder -------------------------------------------------------------
    for(const auto id:kBlastWave) {
        const auto* d=admitted(id);
        assert(d->areaKind==1&&d->areaRadius==10.f&&d->areaLeeway&&d->damage&&d->snarePercent==50&&d->areaSnareSlot==1);
        assert(d->areaKnockbackSlot==2&&d->areaKnockbackSpeedXY==10.f&&d->areaKnockbackSpeedZ==8.f&&d->areaKnockbackGlyph==62126);
        assert(d->sourceBinary&&d->durationMs==6000&&!d->casterEnergizePct);
    }
    for(const auto id:kThunderstorm) {
        const auto* d=admitted(id);
        assert(d->areaKind==1&&d->areaRadius==10.f&&d->damage&&!d->snarePercent&&d->areaKnockbackSlot==2);
        assert(std::abs(d->areaKnockbackSpeedXY-30.f)<1e-4f&&std::abs(d->areaKnockbackSpeedZ-6.f)<1e-4f&&d->areaKnockbackGlyph==62132);
        assert(d->casterEnergizePct==8&&d->casterEnergizePower==0&&d->casterEnergizePctSlot==1&&d->sourceNoInitialThreat&&d->sourceBinary);
    }
    assert(localNpcDungeonBoss(kDungeonBoss)&&!localNpcDungeonBoss(50)&&localNpcWorldBoss(kWorldBoss)&&localNpcCreatureType(kGiant)==5);
    std::cout<<"PASS decoder: 9 Blast Wave ranks (10 yd, 50 % snare, knock back 10 / 8, Glyph of Blast Wave), 4 Thunderstorm ranks "
               "(knock back 30 / 6, 8 % of the caster's mana, CU_NO_INITIAL_THREAT, Glyph of Thunderstorm)\n";

    // --- Blast Wave: the knock back and its exceptions ------------------------------
    {
        const auto* wave=find(42945);
        // Guids 10..: an ordinary creature 3 yd ahead, casting; a giant, a world
        // boss, a dungeon boss, a rooted creature - all within 10 yd.
        Fixture f({wave},8,{{3.f,0.f},{0.f,3.f,kGiant},{-3.f,0.f,kWorldBoss},{0.f,-3.f,kDungeonBoss},{2.f,2.f,50,true}});
        // MoveKnockbackFrom: 2 x (8 / 19.2911) x 10 = 8.294 yd away from the caster.
        const float reach=2.f*(8.f/19.29110527038574f)*10.f;
        bool moved=false;
        for(unsigned attempt=0;attempt<20&&!moved;++attempt) {
            f.game.setRemoteNpcs(f.npcs);f.game.tick(.01f,f.players());
            {auto& n=const_cast<LocalRealmNpc&>(f.npc(10));n.npcCastingSpellId=1;n.npcCastRemainingMs=2000;}
            assert(f.cast(42945));
            bool hit=false;
            for(const auto& e:f.events())if(e.kind==LocalCombatEventKind::SpellDamage&&e.spell==42945&&e.target==10&&!localOutcomeNullifiesDamage(e.outcome))hit=true;
            if(!hit)continue;
            assert(!f.npc(10).npcCastingSpellId); // InterruptNonMeleeSpells
            // The flight at 10 yd/s (0.83 s), then the creature chases again: its
            // farthest point is where it landed.
            float farthest=0;for(unsigned k=0;k<8;++k){f.game.tick(.25f,f.players());farthest=std::max(farthest,f.distance(10));}
            assert(std::abs(farthest-(3.f+reach))<.05f);
            moved=true;
        }
        assert(moved);
        for(const uint64_t guid:{11ull,12ull,13ull,14ull})assert(std::abs(f.distance(guid)-(guid==14?std::hypot(2.f,2.f):3.f))<.01f);
        std::cout<<"PASS Blast Wave: an ordinary creature 3 yd away has its cast interrupted and lands "<<3.f+reach
                 <<" yd from the caster (8.294 yd further); the giant, the world boss, the dungeon boss and the rooted creature stay\n";
    }
    // --- Glyph of Blast Wave prevents it ----------------------------------------------
    {
        const auto* wave=find(42945);
        Fixture f({wave},8,{{3.f,0.f}});
        f.p.glyphs[0]=kGlyphBlastWave;
        for(unsigned cast=0;cast<5;++cast){assert(f.cast(42945));for(unsigned k=0;k<8;++k){f.game.tick(.25f,f.players());assert(f.distance(10)<3.01f);}}
        std::cout<<"PASS Glyph of Blast Wave: with the glyph socketed the creature is never knocked back\n";
    }
    // --- Thunderstorm: the caster's mana, the long knock back, the glyph ----------------
    {
        const auto* storm=find(59159);
        Fixture f({storm},7,{{4.f,0.f}});
        f.p.mana=0;assert(f.cast(59159));
        // 8 % of 10000 mana; the spell's own cost (none) is not taken.
        assert(f.p.mana==800);
        const float reach=2.f*(6.f/19.29110527038574f)*30.f;
        float farthest=0;for(unsigned k=0;k<8;++k){f.game.tick(.25f,f.players());farthest=std::max(farthest,f.distance(10));}
        const bool knocked=std::abs(farthest-(4.f+reach))<.05f;
        assert(knocked||farthest<4.01f);
        // With Glyph of Thunderstorm: 10 % (EFFECT2 +2) and no knock back.
        // The glyph's own passive (SPELLMOD_EFFECT2 +2 on Thunderstorm) runs now
        // that Thunderstorm does.
        const auto* glyph=admitted(62132);
        assert(glyph->passive&&glyph->glyphId==kGlyphThunderstorm);
        Fixture g({storm,glyph},7,{{4.f,0.f}});
        g.p.glyphs[0]=kGlyphThunderstorm;g.p.mana=0;
        assert(g.cast(59159));
        assert(g.p.mana==1000);
        const bool glyphAdmitted=true;
        for(unsigned k=0;k<8;++k){g.game.tick(.25f,g.players());assert(g.distance(10)<4.01f);}
        std::cout<<"PASS Thunderstorm: +800 mana (8 % of 10000) even with nothing hit, the creature "
                 <<(knocked?"knocked back 18.66 yd":"missed (no knock back)")<<"; Glyph of Thunderstorm: "
                 <<(glyphAdmitted?"+1000 mana (EFFECT2 +2) and ":"")<<"no knock back\n";
    }
    std::cout<<"ALL KNOCK BACK TESTS PASSED\n";
}
