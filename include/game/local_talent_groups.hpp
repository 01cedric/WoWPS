#pragma once
// Package 12: Dual Talent Specialization and glyph sockets.
//
// The reference is AzerothCore at the pinned commit: Player::ActivateSpec,
// Player::UpdateSpecCount, Player::InitGlyphsForLevel, Spell::EffectApplyGlyph
// and PlayerGossip.cpp's GOSSIP_OPTION_LEARNDUALSPEC. A character's active group
// lives in LocalRealmPlayer::talents / glyphs; the other group waits in the
// inactive fields. These are the pure rules; LocalGameplay applies them.
#include "game/local_proc_talents.hpp"
namespace wowee::game {

// Spell::EffectApplyGlyph's socket levels by index, which agree with
// Player::InitGlyphsForLevel's PLAYER_GLYPHS_ENABLED bits (0x01|0x02 at 15,
// 0x08 at 30, 0x04 at 50, 0x10 at 70, 0x20 at 80).
inline constexpr std::array<uint8_t,kLocalGlyphSockets> kLocalGlyphSocketLevels{15,15,50,30,70,80};
inline bool localGlyphSocketUnlocked(uint8_t level,size_t socket){
    return socket<kLocalGlyphSockets && level>=kLocalGlyphSocketLevels[socket];
}
inline uint32_t localGlyphsEnabledMask(uint8_t level){
    uint32_t mask=0;
    for(size_t socket=0;socket<kLocalGlyphSockets;++socket)if(localGlyphSocketUnlocked(level,socket))mask|=1u<<socket;
    return mask;
}
// No glyph twice in one group (SPELL_FAILED_UNIQUE_GLYPH).
inline bool validLocalGlyphSet(const std::array<uint16_t,kLocalGlyphSockets>& glyphs){
    for(size_t i=0;i<glyphs.size();++i)if(glyphs[i])
        for(size_t j=i+1;j<glyphs.size();++j)if(glyphs[i]==glyphs[j])return false;
    return true;
}
// Structural rules for the dual-specialization state; the talent allocation
// rules of validLocalTalents apply to both groups alike.
inline bool validLocalTalentGroups(const LocalRealmPlayer& p){
    if(p.talentGroupCount<1 || p.talentGroupCount>2 || p.activeTalentGroup>=p.talentGroupCount)return false;
    if(!validLocalTalentAllocation(p.inactiveTalents,p.level) || !validLocalGlyphSet(p.glyphs) || !validLocalGlyphSet(p.inactiveGlyphs))return false;
    if(p.talentGroupCount==1 && (!p.inactiveTalents.empty() || !p.inactiveTalentSpells.empty() ||
       std::any_of(p.inactiveGlyphs.begin(),p.inactiveGlyphs.end(),[](uint16_t g){return g!=0;})))return false;
    if(p.inactiveTalentSpells.size()>kLocalMaxTalentGroupSpells)return false;
    for(size_t i=0;i<p.inactiveTalentSpells.size();++i) {
        if(!p.inactiveTalentSpells[i])return false;
        for(size_t j=i+1;j<p.inactiveTalentSpells.size();++j)if(p.inactiveTalentSpells[i]==p.inactiveTalentSpells[j])return false;
    }
    return true;
}
// Player::GetLearnSpellSpecMask: a spell whose first rank is a talent (or an
// additional talent spell) belongs to the specialization that learned it; every
// other spell belongs to all of them. The two reviewed trainer families whose
// ranks hang off a talent (Earth Shield, Bloodthirst) are named the same way the
// talent reset names them.
inline bool localTalentBasedSpell(const LocalWorldContent& c,const LocalSpellDefinition& s){
    if(s.talentId || s.learnedByTalentId || localEarthShield(s) || s.meleeSpecialProfile==1)return true;
    if(s.firstRankSpell && s.firstRankSpell!=s.id)
        if(const auto* first=c.spell(s.firstRankSpell))return first->talentId!=0||first->learnedByTalentId!=0;
    return false;
}
// The glyph a socket may take: same type as the socket (SPELL_FAILED_INVALID_GLYPH
// otherwise), unlocked by level (SPELL_FAILED_GLYPH_SOCKET_LOCKED), not already
// in another socket of the group (SPELL_FAILED_UNIQUE_GLYPH).
inline const char* localGlyphSocketRefusal(const LocalRealmPlayer& p,const LocalWorldContent& c,uint16_t glyphId,size_t socket){
    if(socket>=kLocalGlyphSockets || !c.glyphSocketsReady)return "That glyph socket does not exist";
    if(!localGlyphSocketUnlocked(p.level,socket))return "That glyph socket is locked";
    const auto* glyph=c.glyph(glyphId);
    if(!glyph)return "Unknown glyph";
    if(glyph->type!=c.glyphSockets[socket].type)return "That glyph does not fit this socket";
    if(std::find(p.glyphs.begin(),p.glyphs.end(),glyphId)!=p.glyphs.end())return "You already have that glyph";
    return nullptr;
}
// A glyph item's cast reacts to damage by its spell's own interrupt flags:
// SPELL_INTERRUPT_FLAG_ABORT_ON_DMG (0x10) ends it (true), and
// SPELL_INTERRUPT_FLAG_PUSHBACK (0x02) delays it as a spell's cast is delayed,
// at most twice by 500 ms. Nothing for a cast that is not an item's.
inline bool localItemCastTakeDamage(LocalRealmPlayer& p,const LocalWorldContent& c,uint32_t damage){
    if(!p.castingSpellId||!p.castItemId)return false;
    // 3.37: a recipe's Learning by its own flags as well.
    uint32_t flags=0;
    if(const auto* item=c.glyphItem(p.castItemId))flags=item->interruptFlags;
    else if(const auto* book=c.item(p.castItemId);book&&book->teachRecipe.spellId)flags=book->teachRecipe.interruptFlags;
    else return false;
    if(flags&0x10u)return true;
    if(damage&&(flags&2u)&&p.castPushbackCount<2) {
        ++p.castPushbackCount;
        const auto room=p.castTotalMs>p.castRemainingMs?p.castTotalMs-p.castRemainingMs:0u;
        const auto delay=std::min(500u,room);p.castRemainingMs+=delay;p.castPushbackMs+=delay;
    }
    return false;
}
}
