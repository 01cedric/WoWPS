#pragma once
// P20 LAN267 Unit::UpdateSpeed of a character, shared by its own client and the authority's UnitMovement view.
#include "game/local_unit_movement.hpp"
#include "game/local_gameplay.hpp"
#include "game/local_aura_presentation.hpp"
#include "game/local_feral_talents.hpp"
#include "game/local_forms.hpp"
#include "game/local_mount.hpp"
#include "game/local_stat_auras.hpp"
#include "game/local_talents.hpp"
namespace wowee::game {
/// Unit::UpdateSpeed for a character, as the character's own client applies it (game_handler_local's speed block, which
/// calls this): MOVE_RUN from the mount's or the unmounted MOD_INCREASE_SPEED / SPEED_ALWAYS / SPEED_NOT_STACK (a form's
/// run bonus, a battleground objective's aura), the released ghost's Ghost / Wisp Spirit, the Brewfest ram; the strongest
/// MOD_DECREASE_SPEED over every type; MOVE_SWIM's MOD_INCREASE_SWIM_SPEED (Aquatic Form and its glyph, a potion, Unending
/// Breath with its glyph) where the caller knows the character's own buffs and glyphs; MOVE_FLIGHT's mounted / form / item
/// flight speed. Turn and pitch rate stay at their base.
struct LocalPlayerMoveSpeeds { float runMultiplier=1, flightMultiplier=1; uint8_t slowPercent=0; int32_t swimBonus=0;
    std::array<float,kLocalMoveTypes> speeds=kLocalBaseMoveSpeeds; };
inline LocalPlayerMoveSpeeds localPlayerMoveSpeeds(const LocalRealmPlayer& p,const LocalWorldContent& c,bool ownBuffsKnown,
                                                   float objectiveSpeedPct=0,uint8_t objectiveSlowPct=0) {
    LocalPlayerMoveSpeeds out;
    const auto* mount=localActiveMount(c,p);const auto* form=localActiveForm(p);
    const auto effects=localPlayerViewSpellEffects(p,c);
    const float runMultiplier=mount?std::max(1.f,1.f+float(effects.mountedSpeedNotStackPct)/100.f)*effects.mountedSpeedAlwaysMultiplier*(1.f+mount->mountSpeedPercent/100.f):
        std::max({localFormRunPercent(p,c)/100.f,1.f+float(effects.speedPct)/100.f,1.f+objectiveSpeedPct/100.f})*effects.speedAlwaysMultiplier;
    const bool releasedGhost=p.dead&&p.ghost;
    const float ghostSpeedPct=releasedGhost?(p.race==4?75.f:50.f):0.f;
    const float live=mount&&p.brewfestRam?localBrewfestRamRunMultiplier(p.brewfestRam,runMultiplier):runMultiplier;
    out.runMultiplier=releasedGhost?std::max(live,1.f+ghostSpeedPct/100.f):live;
    uint8_t slow=std::max(objectiveSlowPct,std::min<uint8_t>(effects.slowPct,99));
    for(const auto& view:p.harmfulAuras)slow=std::max(slow,std::min<uint8_t>(view.slowPercent,99));
    if(mount&&p.brewfestRam)slow=std::max(slow,localBrewfestRamSlowPercent(p.brewfestRam));
    out.slowPercent=slow;
    if(ownBuffsKnown) {
        if(form&&form->form==4)out.swimBonus=50+(localGlyphAuraActive(p,c,57856)?50:0);
        for(const auto& a:p.statAuras)if(a.remainingMs)if(const auto* d=c.spell(a.spellId)) {
            // P13 Unit::UpdateSpeed's MOVE_SWIM loop over the held MOD_INCREASE_SWIM_SPEED auras in their order: a larger positive or a
            // smaller negative amount replaces the one so far (Aquatic Miasma 19727's -50 slows the swim).
            const int32_t amount=d->buffSwimSpeedPct;
            if((amount>0&&amount>out.swimBonus)||(amount<0&&amount<out.swimBonus))out.swimBonus=amount;
            if(a.spellId==5697&&(!a.casterGuid||a.casterGuid==p.guid)&&localGlyphAuraActive(p,c,58079))out.swimBonus=std::max(out.swimBonus,20);
        }
        if(releasedGhost)out.swimBonus=std::max(out.swimBonus,int32_t(ghostSpeedPct));
    }
    out.flightMultiplier=mount&&mount->mountFlightSpeedPercent?1.f+float(mount->mountFlightSpeedPercent)/100.f:
        form&&localFormFlightPercent(form->form)?1.f+float(localFormFlightPercent(form->form))/100.f:
        1.f+float(localPlayerItemFlight(p,c).second)/100.f;
    const float s=float(100-slow)/100.f;
    // playerBaseMoveSpeed exactly (the swim speed 4.722222, the turn rate 3.141594 and the pitch rate 3.14 - this block's
    // earlier owner-only copy used 4.72222 and pi for both rates); an unmodified character moves at the base speeds.
    const auto& b=kLocalBaseMoveSpeeds;
    const auto scaled=[&](LocalMoveType t,float k){return b[t]*k;};
    out.speeds={scaled(kLocalMoveWalk,s),scaled(kLocalMoveRun,out.runMultiplier*s),scaled(kLocalMoveRunBack,s),
                scaled(kLocalMoveSwim,float(100+out.swimBonus)/100.f*s),scaled(kLocalMoveSwimBack,s),b[kLocalMoveTurnRate],
                scaled(kLocalMoveFlight,out.flightMultiplier*s),scaled(kLocalMoveFlightBack,out.flightMultiplier*s),b[kLocalMovePitchRate]};
    return out;
}
}
