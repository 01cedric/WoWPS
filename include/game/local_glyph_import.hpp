#pragma once
// Package 12: glyphs and Dual Talent Specialization from the player's own
// client data (Spell.dbc, GlyphProperties.dbc, GlyphSlot.dbc) and the pinned
// item_template glyph rows (local_glyph_items_generated.inc).
#include "game/local_spell_import.hpp"
#include "game/local_talent_groups.hpp"

namespace wowee::game {

struct LocalGlyphItemSource { uint32_t itemId, spellId, classId, requiredLevel, allowableClasses; int consume; };
inline constexpr LocalGlyphItemSource kLocalGlyphItemSources[] = {
#include "game/local_glyph_items_generated.inc"
    // P13 item_template 42474 ("Glyph of Arcane Explosion", class 0 consumable, warlocks, level 15): its on-use spell is Glyph
    // of Voidwalker 56302 (APPLY_GLYPH of GlyphProperties 292), Player::CastItemUseSpell with the packet's glyph index -
    // Spell::EffectApplyGlyph inscribes it as the class 16 glyph 42473 does. SpellCharges 0: the item stays (TakeCastItem).
    {42474u,56302u,9u,15u,256u,0},
};

namespace detail {
inline bool decodeClientDiseaseGlyph(const ClientSpellTables& t,uint32_t row,uint32_t classes,LocalSpellDefinition& d){
    const auto raw=[&](uint32_t c){return t.spells->getUInt32(row,c);};
    if(raw(0)!=63334||classes!=32||!(raw(4)&64u)||raw(71)!=6||raw(95)!=4||raw(86)!=1||raw(89)||
       raw(72)||raw(73)||raw(74)>1||raw(77)||raw(113)||raw(116)||raw(98)|| // 4.410 its MiscValue (14) is read by nothing
       raw(spell335::ProcFlags)||raw(spell335::ProcCharges)||raw(41)||raw(42)||raw(43)||raw(44)||raw(45)||
       raw(204)||raw(226)||raw(29)||raw(30)||raw(12)||raw(14))return false;
    for(unsigned col=52;col<68;++col)if(raw(col))return false;
    LocalSpellDefinition marker;marker.id=63334;marker.name=d.name;marker.iconId=d.iconId;
    marker.allowableClasses=classes;marker.glyphId=d.glyphId;marker.clientSpell=true;marker.passive=true;marker.glyphDiseaseRefresh=true;
    d=std::move(marker);return true;
}
// Activate Primary / Secondary Spec (63645 / 63644): one SPELL_EFFECT_TALENT_SPEC_SELECT
// (162) on the caster, nothing else; base points 0 or 1 plus DieSides 1 name the
// group plus one. No power cost, reagents, focus or cooldown in 12340.
inline bool decodeClientTalentSpecSelect(const ClientSpellTables& t,uint32_t row,LocalSpellDefinition& d){
    const auto u=[&](uint32_t c){return t.spells->getUInt32(row,c);};
    const auto i=[&](uint32_t c){return t.spells->getInt32(row,c);};
    d.id=u(0);d.clientSpell=true;d.allowableClasses=0x5ff;d.resourceType=255;d.range=0;
    d.name=t.spells->getString(row,136);d.iconId=u(133);d.visualId=u(131);
    if(d.name.empty() || d.name.size()>96)return false;
    if(u(71)!=162 || u(72) || u(73) || u(86)!=1 || u(89) || u(74)!=1)return false;
    const int32_t group=i(80)+1;
    if(group<1 || group>2)return false;
    if(u(41) || u(42) || u(43) || u(44) || u(45) || u(204) || u(226) || u(29) || u(30) || u(1))return false;
    for(unsigned col=52;col<68;++col)if(u(col))return false; // reagents and their counts
    const auto cast=ClientSpellTables::lookup(t.castIndex,u(28));
    if(cast<0 || t.casts->getInt32(cast,1)<0 || t.casts->getInt32(cast,1)>10000 || t.casts->getInt32(cast,2))return false;
    d.castTimeMs=uint32_t(t.casts->getInt32(cast,1));d.sourceRawCastTimeMs=d.castTimeMs;
    d.interruptFlags=u(spell335::InterruptFlags);d.noPushback=(u(10)&0x8000u)!=0;
    d.sourceNotInCombat=(u(4)&0x10000000u)!=0;
    d.globalCooldownMs=u(206); // StartRecoveryTime
    d.talentSpecSelect=uint8_t(group);
    const auto icon=ClientSpellTables::lookup(t.iconIndex,d.iconId);
    if(icon>=0)d.iconPath=t.icons->getString(icon,1);
    if(d.iconPath.size()>256)d.iconPath.clear();
    return true;
}
}

// Imports the glyph and dual-specialization content into `out`. Glyph aura
// definitions join out.spells with `glyphId` set; the tables join out.glyphContent.glyphs,
// out.glyphContent.sockets and out.glyphContent.items; 63644/63645 join out.spells and 63680 /
// 63624 become out.glyphContent.dualSpec. Every refusal is an audit row, never a silent drop.
inline void importClientGlyphs(LocalSpellImport& out,const pipeline::DBCFile* glyphProperties,const pipeline::DBCFile* glyphSlots,
        const pipeline::DBCFile* spells,const pipeline::DBCFile* ranges,const pipeline::DBCFile* casts,
        const pipeline::DBCFile* durations,const pipeline::DBCFile* icons,const pipeline::DBCFile* runes,const pipeline::DBCFile* radii=nullptr){
    if(!spells || !spells->isLoaded() || spells->getFieldCount()!=234 || !ranges || !casts || !durations)return;
    detail::ClientSpellTables t;t.spells=spells;t.ranges=ranges;t.casts=casts;t.durations=durations;t.icons=icons;t.runeCosts=runes;
    if(radii&&radii->isLoaded()&&radii->getFieldCount()==4){t.radii=radii;detail::ClientSpellTables::buildIndex(radii,t.radiusIndex);}
    detail::ClientSpellTables::buildIndex(spells,t.spellIndex);
    detail::ClientSpellTables::buildIndex(ranges,t.rangeIndex);detail::ClientSpellTables::buildIndex(casts,t.castIndex);
    detail::ClientSpellTables::buildIndex(durations,t.durationIndex);detail::ClientSpellTables::buildIndex(icons,t.iconIndex);
    detail::ClientSpellTables::buildIndex(runes,t.runeCostIndex);
    const auto& rows=t.spellIndex;
    const auto replace=[&](LocalSpellDefinition&& d){
        auto existing=std::find_if(out.spells.begin(),out.spells.end(),[&](const auto& v){return v.id==d.id;});
        if(existing==out.spells.end()){if(out.spells.size()<kLocalMaxSpellDefinitions)out.spells.push_back(std::move(d));}
        else *existing=std::move(d);
    };
    // Dual Talent Specialization.
    for(const uint32_t id:{63645u,63644u}) {
        const auto source=detail::ClientSpellTables::lookup(rows,id);if(source<0)continue;
        LocalSpellDefinition d;
        const bool ok=detail::decodeClientTalentSpecSelect(t,uint32_t(source),d);
        if(!ok){d={};d.id=id;d.clientSpell=true;d.allowableClasses=0x5ff;d.name=spells->getString(uint32_t(source),136);
            if(d.name.size()>96)d.name.clear();d.unsupportedReason="Unreviewed talent specialization spell";}
        out.audit.push_back({id,0x5ff,false,ok?"Supported decoder; imported":d.unsupportedReason});
        replace(std::move(d));
    }
    {
        LocalDualSpecContent dual;
        const auto teach=detail::ClientSpellTables::lookup(rows,63680),count=detail::ClientSpellTables::lookup(rows,63624);
        if(teach>=0 && count>=0) {
            const auto u=[&](int32_t row,uint32_t c){return spells->getUInt32(uint32_t(row),c);};
            bool valid=true;
            for(unsigned e=0;e<3;++e)if(u(teach,71+e)) {
                if(u(teach,71+e)!=36 || !u(teach,116+e))valid=false; // SPELL_EFFECT_LEARN_SPELL
                else dual.taughtSpells.push_back(u(teach,116+e));
            }
            // SPELL_EFFECT_TALENT_SPEC_COUNT; the second effect is a SPELL_AURA_DUMMY
            // marker the reference never reads.
            const int32_t specs=spells->getInt32(uint32_t(count),80)+int32_t(u(count,74));
            if(u(count,71)!=161 || specs!=2)valid=false;
            for(auto spell:dual.taughtSpells) {
                const auto learned=std::find_if(out.spells.begin(),out.spells.end(),[&](const auto& d){return d.id==spell;});
                if(learned==out.spells.end() || !learned->talentSpecSelect || !learned->unsupportedReason.empty())valid=false;
            }
            if(valid && dual.taughtSpells.size()==2){dual.ready=true;dual.specCount=2;}
            else dual.taughtSpells.clear();
        }
        out.audit.push_back({63680,0x5ff,false,dual.ready?"Dual Talent Specialization: supported":"Dual Talent Specialization: Spell.dbc 63680/63624 missing or unreviewed"});
        out.glyphContent.dualSpec=std::move(dual);
    }
    // Glyph sockets: GlyphSlot.dbc rows with an Order 1-6 (Player::InitGlyphsForLevel).
    out.glyphContent.socketsReady=false;out.glyphContent.sockets={};
    if(glyphSlots && glyphSlots->isLoaded() && glyphSlots->getFieldCount()>=3) {
        std::array<bool,kLocalGlyphSockets> seen{};bool valid=true;
        for(uint32_t row=0;row<glyphSlots->getRecordCount();++row) {
            const auto order=glyphSlots->getUInt32(row,2);if(!order)continue;
            const auto type=glyphSlots->getUInt32(row,1),id=glyphSlots->getUInt32(row,0);
            if(order>kLocalGlyphSockets || seen[order-1] || type>1 || !id || id>65535){valid=false;continue;}
            seen[order-1]=true;out.glyphContent.sockets[order-1]={uint16_t(id),uint8_t(type)};
        }
        out.glyphContent.socketsReady=valid && std::all_of(seen.begin(),seen.end(),[](bool b){return b;});
    }
    // GlyphProperties.dbc: major (0) and minor (1) glyphs a socket can take.
    out.glyphContent.glyphs.clear();
    if(glyphProperties && glyphProperties->isLoaded() && glyphProperties->getFieldCount()>=4)
        for(uint32_t row=0;row<glyphProperties->getRecordCount();++row) {
            LocalGlyphDefinition g;const auto id=glyphProperties->getUInt32(row,0);
            g.spellId=glyphProperties->getUInt32(row,1);const auto type=glyphProperties->getUInt32(row,2);g.iconId=glyphProperties->getUInt32(row,3);
            if(!id || id>65535 || !g.spellId || type>1)continue;
            g.id=uint16_t(id);g.type=uint8_t(type);out.glyphContent.glyphs.push_back(g);
        }
    std::sort(out.glyphContent.glyphs.begin(),out.glyphContent.glyphs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    out.glyphContent.glyphs.erase(std::unique(out.glyphContent.glyphs.begin(),out.glyphContent.glyphs.end(),[](const auto& a,const auto& b){return a.id==b.id;}),out.glyphContent.glyphs.end());
    const auto glyphOf=[&](uint32_t id)->const LocalGlyphDefinition*{
        auto it=std::lower_bound(out.glyphContent.glyphs.begin(),out.glyphContent.glyphs.end(),id,[](const auto& g,uint32_t v){return g.id<v;});
        return it!=out.glyphContent.glyphs.end()&&it->id==id?&*it:nullptr;
    };
    // Glyph items: the on-use spell must be one SPELL_EFFECT_APPLY_GLYPH (74) on
    // a known glyph, without cost, reagents or focus.
    out.glyphContent.items.clear();
    std::map<uint16_t,uint32_t> glyphClasses;
    for(const auto& source:kLocalGlyphItemSources) {
        LocalGlyphItem item;item.itemId=source.itemId;item.spellId=source.spellId;item.classId=uint8_t(source.classId);
        item.requiredLevel=uint8_t(std::min<uint32_t>(source.requiredLevel,80));item.consume=source.consume!=0;
        item.allowableClasses=source.allowableClasses?source.allowableClasses:(1u<<(source.classId-1));
        const auto row=detail::ClientSpellTables::lookup(rows,source.spellId);
        const auto u=[&](uint32_t c){return spells->getUInt32(uint32_t(row),c);};
        if(row<0)item.unsupportedReason="Glyph spell is missing from Spell.dbc";
        else if(u(71)!=74 || u(72) || u(73))item.unsupportedReason="Glyph spell is not a single SPELL_EFFECT_APPLY_GLYPH";
        else if(!glyphOf(u(110)))item.unsupportedReason="Glyph spell names no usable GlyphProperties row";
        else if(u(41)||u(42)||u(43)||u(44)||u(45)||u(204)||u(226))item.unsupportedReason="Glyph spell has a power cost";
        else {
            for(unsigned col=52;col<68;++col)if(u(col))item.unsupportedReason="Glyph spell needs reagents";
            const auto cast=detail::ClientSpellTables::lookup(t.castIndex,u(28));
            if(cast<0 || t.casts->getInt32(cast,1)<0 || t.casts->getInt32(cast,1)>10000 || t.casts->getInt32(cast,2))
                item.unsupportedReason="Glyph spell cast time is not a fixed value";
            else item.castTimeMs=uint32_t(t.casts->getInt32(cast,1));
            item.glyphId=uint16_t(u(110));item.interruptFlags=u(spell335::InterruptFlags);item.notInCombat=(u(4)&0x10000000u)!=0;
            glyphClasses[item.glyphId]|=item.allowableClasses;
        }
        out.glyphContent.items.push_back(std::move(item));
    }
    std::sort(out.glyphContent.items.begin(),out.glyphContent.items.end(),[](const auto& a,const auto& b){return a.itemId<b.itemId;});
    // Glyph auras: decoded as the character's passive spell modifiers through the
    // reviewed talent profiles. Anything else - a SPELL_AURA_DUMMY a class
    // script reads without a reviewed consumer, a proc, a class-script override
    // stays refused as a whole.
    for(const auto& glyph:out.glyphContent.glyphs) {
        const auto classes=glyphClasses.find(glyph.id);if(classes==glyphClasses.end())continue; // no item inscribes it
        const auto source=detail::ClientSpellTables::lookup(rows,glyph.spellId);if(source<0)continue;
        LocalSpellDefinition d;d.id=glyph.spellId;d.allowableClasses=classes->second;d.clientSpell=true;
        detail::decodeClientSpell(t,uint32_t(source),d);
        d.allowableClasses=classes->second;d.glyphId=glyph.id;d.passive=true;
        d.unsupportedReason.clear();
        const bool accepted=detail::decodeClientCastModifierTalent(t,uint32_t(source),d)||detail::decodeClientPushbackTalent(t,uint32_t(source),d);
        d.passive=true;
        // a SPELL_AURA_DUMMY on the caster that an implemented spell script
        // reads and nothing else does: Glyph of Execution (spell_warr_execute
        // adds GetAmount() x 10 to the rage it used). The aura modifies no
        // other spell, so it carries its amount alone.
        const auto raw=[&](uint32_t c){return spells->getUInt32(uint32_t(source),c);};
        // spell_dk_pestilence reads only HasAura(63334). This narrowly
        // reviewed single self DUMMY has no amount consumer or proc behavior.
        if(!accepted&&detail::decodeClientDiseaseGlyph(t,uint32_t(source),classes->second,d)) {
            const auto supported=[&](uint32_t id){return std::any_of(out.spells.begin(),out.spells.end(),[&](const auto& s){
                return s.id==id&&s.unsupportedReason.empty()&&(id==50842?s.pestilenceProfile:localHasPeriodicDamage(s));});};
            if(!supported(50842)||!supported(55078)||!supported(55095))d.unsupportedReason="Glyph of Disease requires supported Pestilence and diseases";
            out.audit.push_back({d.id,d.allowableClasses,false,d.unsupportedReason.empty()?"Glyph: supported decoder; imported":"Glyph: "+d.unsupportedReason});
            replace(std::move(d));continue;
        }
        // Glyph of Sinister Strike (spell_proc 56821: rogue flags[0] 0x2, critical
        // hit, the DBC 50 % chance): 14189 adds a combo point. Its 500 ms
        // cooldown is not carried - one Sinister Strike is one event, and two
        // fall a global cooldown apart.
        if(!accepted&&glyph.spellId==56821&&raw(71)==6&&raw(95)==42&&raw(86)==1&&!raw(89)&&raw(116)==14189&&!raw(72)&&!raw(73)&&raw(35)==50&&!raw(36)) {
            LocalSpellDefinition proc;proc.id=d.id;proc.name=d.name;proc.iconId=d.iconId;proc.clientSpell=true;
            proc.allowableClasses=classes->second;proc.glyphId=glyph.id;proc.passive=true;proc.spellFamily=8;
            LocalProcDefinition p;p.effect=LocalProcEffect::AddComboPoints;p.spellId=14189;p.amount=1;p.schoolMask=1;
            p.flags=raw(34);p.chance=50;p.hitMask=LocalProcHitCritical;p.triggerSpellFamily=8;p.triggerSpellFamilyFlags={0x2u,0,0};p.range=5;
            proc.proc=p;
            out.audit.push_back({proc.id,proc.allowableClasses,false,"Glyph: supported decoder; imported (proc)"});
            replace(std::move(proc));continue;
        }
        if(!accepted&&(glyph.spellId==58367||glyph.spellId==kLocalStoneclawGlyphSpell||glyph.spellId==kLocalGlyphOfTheGhoulSpell||
                       glyph.spellId==kLocalGlyphOfVigilanceSpell||glyph.spellId==kLocalGlyphOfFeralSpiritSpell||glyph.spellId==kLocalGlyphOfFelguardSpell/* 4.839 */||glyph.spellId==kLocalGlyphOfFelhunterSpell/* 4.840 */||glyph.spellId==56851||glyph.spellId==63231/* 4.409, 4.439, 4.442 their scripts read GetAmount */||glyph.spellId==56849/* 4.956 Snake Trap: the snakes' area damage taken, which no creature area spell deals to a summon here */)&&raw(71)==6&&raw(95)==4&&raw(86)==1&&!raw(89)&&!raw(72)&&!raw(73)&&raw(74)<=1&&!raw(77)) {
            LocalSpellDefinition dummy;dummy.id=d.id;dummy.name=d.name;dummy.iconId=d.iconId;dummy.clientSpell=true;
            dummy.allowableClasses=classes->second;dummy.glyphId=glyph.id;dummy.passive=true;
            dummy.glyphDummyAmount=int32_t(raw(80))+(raw(74)==1?1:0);
            out.audit.push_back({dummy.id,dummy.allowableClasses,false,"Glyph: supported decoder; imported"});
            replace(std::move(dummy));continue;
        }
        // Glyph of Possessed Strength: SPELLMOD_EFFECT3 +50 on Eyes of the Beast (hunter flag 0x400000),
        // whose third effect is the pet's MOD_DAMAGE_PERCENT_DONE (petTalentDamageDone reads the glyph).
        if(glyph.spellId==57900&&raw(71)==6&&raw(95)==107&&raw(110)==23&&raw(86)==1&&!raw(72)&&!raw(73)&&raw(208)==9&&raw(122)==0x400000u&&!raw(123)&&!raw(124)&&
           int32_t(raw(80))+(raw(74)==1?1:0)==50) {
            LocalSpellDefinition dummy;dummy.id=d.id;dummy.name=d.name;dummy.iconId=d.iconId;dummy.clientSpell=true;
            dummy.allowableClasses=classes->second;dummy.glyphId=glyph.id;dummy.passive=true;dummy.glyphDummyAmount=50;
            out.audit.push_back({dummy.id,dummy.allowableClasses,false,"Glyph: supported decoder; imported (Eyes of the Beast damage)"});
            replace(std::move(dummy));continue;
        }
        // SPELL_AURA_ABILITY_PERIODIC_CRIT alone at the caster (Glyphs of
        // Explosive Trap, Living Bomb): CalcPeriodicCritChance's grant for the
        // spells its class mask affects (localPeriodicCritChanceBasisPoints).
        if(raw(71)==6&&raw(95)==286&&raw(86)==1&&!raw(89)&&!raw(72)&&!raw(73)&&!raw(116)&&(raw(122)|raw(123)|raw(124))) {
            LocalSpellDefinition crit;crit.id=d.id;crit.name=d.name;crit.iconId=d.iconId;crit.clientSpell=true;
            crit.allowableClasses=classes->second;crit.glyphId=glyph.id;crit.passive=true;crit.spellFamily=raw(208);
            crit.periodicCritFamily=raw(208);for(unsigned k=0;k<3;++k)crit.periodicCritMask[k]=raw(122+k);
            out.audit.push_back({crit.id,crit.allowableClasses,false,"Glyph: supported decoder; imported (periodic critical)"});
            replace(std::move(crit));continue;
        }
        // SPELL_AURA_PERIODIC_HASTE alone at the caster (Glyphs of Quick
        // Decay, Rapid Rejuvenation): AuraEffect::CalculatePeriodic and
        // Aura::CalcMaxDuration take UNIT_MOD_CAST_SPEED for the affected spells.
        if(raw(71)==6&&raw(95)==316&&raw(86)==1&&!raw(89)&&!raw(72)&&!raw(73)&&!raw(116)&&(raw(122)|raw(123)|raw(124))) {
            LocalSpellDefinition haste;haste.id=d.id;haste.name=d.name;haste.iconId=d.iconId;haste.clientSpell=true;
            haste.allowableClasses=classes->second;haste.glyphId=glyph.id;haste.passive=true;haste.spellFamily=raw(208);
            for(unsigned k=0;k<3;++k)haste.periodicHasteMask[k]=raw(122+k);
            out.audit.push_back({haste.id,haste.allowableClasses,false,"Glyph: supported decoder; imported (periodic haste)"});
            replace(std::move(haste));continue;
        }
        // SPELL_AURA_NO_REAGENT_USE alone at the caster (Glyphs of Slow Fall,
        // Levitate, Water Breathing, Water Walking, Unburdened Rebirth, Raise Dead):
        // Spell::CheckItems / TakeReagents skip the reagents of a spell its
        // EffectSpellClassMask affects (Unit::HasAuraTypeWithAffectMask).
        if(raw(71)==6&&raw(95)==256&&raw(86)==1&&!raw(89)&&!raw(72)&&!raw(73)&&(raw(122)|raw(123)|raw(124))) {
            LocalSpellDefinition noReagent;noReagent.id=d.id;noReagent.name=d.name;noReagent.iconId=d.iconId;noReagent.clientSpell=true;
            noReagent.allowableClasses=classes->second;noReagent.glyphId=glyph.id;noReagent.passive=true;noReagent.spellFamily=raw(208);
            for(unsigned k=0;k<3;++k)noReagent.noReagentMask[k]=raw(122+k);
            out.audit.push_back({noReagent.id,noReagent.allowableClasses,false,"Glyph: supported decoder; imported (no reagent use)"});
            replace(std::move(noReagent));continue;
        }
        // a glyph aura whose only consumer is a spell script this realm runs
        // and reads with Unit::HasAura (localGlyphAuraActive): Glyph of Healing
        // Stream Totem (spell_sha_healing_stream_totem, +20 %), Circle of Healing
        // (spell_pri_circle_of_healing, a sixth target), Lightwell
        // (spell_pri_lightwell_renew, +20 %), Drain Soul (spell_warl_drain_soul,
        // a Soul Shard), Renewed Life (Player::GetResurrectionSpellId, no Ankh)
        // and Wild Growth (spell_dru_wild_growth, a sixth target). Its effects
        // modify nothing else, so it carries no definition of its own.
        // SPELL_AURA_OVERRIDE_CLASS_SCRIPTS alone at the caster whose MiscValue
        // a reviewed consumer reads: 7801 (AuraEffect::CalculateAmount of a
        // breakable control's damage cap, AddPct) and 7917 (Unit::SpellDoneCritChance,
        // Glyph of Shadowburn at a target under 35 %).
        if(raw(71)==6&&raw(95)==112&&raw(86)==1&&!raw(72)&&!raw(73)&&!raw(116)&&(raw(110)==7801||raw(110)==7917||raw(110)==7798||raw(110)==7871)) {
            LocalSpellDefinition script;script.id=d.id;script.name=d.name;script.iconId=d.iconId;script.clientSpell=true;
            script.allowableClasses=classes->second;script.glyphId=glyph.id;script.passive=true;
            script.spellFamily=raw(208);script.overrideScript=raw(110);script.glyphDummyAmount=int32_t(raw(80))+(raw(74)==1?1:0);
            for(unsigned k=0;k<3;++k)script.overrideScriptMask[k]=raw(122+k);
            out.audit.push_back({script.id,script.allowableClasses,false,"Glyph: supported decoder; imported (class script override)"});
            replace(std::move(script));continue;
        }
        if(localScriptReadGlyph(glyph.spellId)&&[&]{
               // Glyph of Scourge Strike's row names TARGET_UNIT_TARGET_ANY (the glyph's
               // own self cast lands on the caster) and a -1 trigger column nothing reads.
               const bool scourge=glyph.spellId==58642;
               for(unsigned e=0;e<3;++e)if(raw(71+e)&&(raw(71+e)!=6||(raw(86+e)!=1&&!(scourge&&raw(86+e)==25)&&!(glyph.spellId==59327&&raw(86+e)==0)/* 4.417 Rune Tap's untargeted EFFECT1 modifier of 59754 */)||raw(89+e)||(raw(116+e)&&glyph.spellId!=55677&&glyph.spellId!=63086&&glyph.spellId!=58616&&glyph.spellId!=58372&&glyph.spellId!=58620&&glyph.spellId!=59327&&glyph.spellId!=55681&&glyph.spellId!=58364&&glyph.spellId!=63335&&glyph.spellId!=58357&&glyph.spellId!=54925&&glyph.spellId!=55689&&glyph.spellId!=62259&&glyph.spellId!=58386&&glyph.spellId!=63310&&glyph.spellId!=56364&&glyph.spellId!=58677/* 4.412, 4.413, 4.940 their proc's child is applied by its own arm */&&!scourge)))return false;
               return raw(71)!=0;}()) {
            LocalSpellDefinition dummy;dummy.id=d.id;dummy.name=d.name;dummy.iconId=d.iconId;dummy.clientSpell=true;
            dummy.allowableClasses=classes->second;dummy.glyphId=glyph.id;dummy.passive=true;
            if(glyph.spellId==63280)dummy.glyphDummyAmount=int32_t(raw(80))+1; // 4.918 the script's AuraEffect amount
            out.audit.push_back({dummy.id,dummy.allowableClasses,false,"Glyph: supported decoder; imported (script-read)"});
            replace(std::move(dummy));continue;
        }
        if(!accepted) {
            // Name what the aura is rather than the first generic decoder word.
            const auto u=[&](uint32_t c){return spells->getUInt32(uint32_t(source),c);};
            std::string why;
            for(unsigned e=0;e<3&&why.empty();++e)if(u(71+e)) {
                const auto aura=u(95+e);
                if(u(71+e)!=6)why="Effect "+std::to_string(u(71+e))+" is not implemented";
                else if(aura==4)why="SPELL_AURA_DUMMY read by a class script is not implemented";
                else if(aura==42)why="Proc trigger aura is not implemented";
                else if(aura==112)why="Class script override (aura 112) is not implemented";
                else if(aura!=107&&aura!=108)why="Aura "+std::to_string(aura)+" is not implemented";
            }
            if(why.empty()) {
                for(unsigned e=0;e<3;++e)if(u(71+e)) {
                    const int64_t amount=int64_t(spells->getInt32(uint32_t(source),80+e))+1;
                    why+=(why.empty()?"":", ")+std::string(u(95+e)==108?"pct":"flat")+" op "+std::to_string(u(110+e))+" "+std::to_string(amount);
                }
                why="Spell modifier outside the reviewed profile ("+why+")";
            }
            d.unsupportedReason=why;
        }
        // Only the modifier consumers read glyph passives (forEachLocalGlyphPassive).
        else if(d.passiveSchoolThreatMask)d.unsupportedReason="Glyph school threat modifier is not implemented";
        out.audit.push_back({d.id,d.allowableClasses,false,d.unsupportedReason.empty()?"Glyph: supported decoder; imported":"Glyph: "+d.unsupportedReason});
        replace(std::move(d));
    }
    std::sort(out.spells.begin(),out.spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    detail::retireUnreachablePassives(out);
    // A glyph whose aura did not survive refuses its items at the socket.
    for(auto& item:out.glyphContent.items)if(item.unsupportedReason.empty()) {
        const auto* glyph=glyphOf(item.glyphId);
        const auto aura=std::lower_bound(out.spells.begin(),out.spells.end(),glyph->spellId,[](const auto& d,uint32_t id){return d.id<id;});
        if(aura==out.spells.end() || aura->id!=glyph->spellId || aura->glyphId!=item.glyphId)item.unsupportedReason="Glyph aura is missing from Spell.dbc";
        else if(!aura->unsupportedReason.empty())item.unsupportedReason="Glyph effect: "+aura->unsupportedReason;
    }
    const auto usable=std::count_if(out.glyphContent.items.begin(),out.glyphContent.items.end(),[](const auto& g){return g.unsupportedReason.empty();});
    out.diagnostic+=" Glyph items usable: "+std::to_string(usable)+" of "+std::to_string(out.glyphContent.items.size())+
        "; dual specialization "+(out.glyphContent.dualSpec.ready?"available":"unavailable")+".";
}
}
