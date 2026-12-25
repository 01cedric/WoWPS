#pragma once
// The shapes of a consumable's on-use spell this realm admits (3.70-3.73):
// read by the item import and by the item use at run time.
#include "game/local_gameplay.hpp"
#include "game/local_proc_rules.hpp"
#include "game/local_runes.hpp"
#include <algorithm>
#include <array>

namespace wowee::game {
// nor a global cooldown: the item use starts it (Spell::TriggerGlobalCooldown
// from StartRecoveryTime) and a running one refuses it (executeCastSpell).
// a cast time is no bar: the item use casts it (Spell::prepare) and spends
// the item when it ends (Spell::TakeCastItem in Spell::_cast).
// the potion shape of a consumable's on-use spell: SPELLFAMILY_POTION
// (Unit::SpellHealingBonusDone and SpellPctHealingModsDone add nothing to it),
// instant, no cost or reagent,
// HEAL at the caster and / or ENERGIZE of mana at the caster, nothing else.
inline bool localItemTriggers(const LocalSpellDefinition& d) {
    return d.itemTriggerSpells[0]||d.itemTriggerSpells[1]||d.itemTriggerSpells[2];
}
inline bool localItemPotionShape(const LocalSpellDefinition& d) {
    // or a mana gem's Replenish Mana (SPELLFAMILY_MAGE, flags[1] 0x100).
    // or SPELLFAMILY_GENERIC's (Whipper Root Tuber, Night Dragon's Breath,
    // Crystalized Mana Residue): the same instant self heal / mana, its heal
    // through Unit::SpellHealingBonusDone like any spell's.
    // or a warlock's Healthstone (SPELLFAMILY_WARLOCK, flags[0] 0x10000), whose heal Glyph of Healthstone raises.
    return d.itemSpell&&(d.spellFamily==13||(d.spellFamily==3&&(d.spellFamilyFlags[1]&0x100u))||d.spellFamily==0||(d.spellFamily==5&&(d.spellFamilyFlags[0]&0x10000u)))&&(d.heal||d.energizeMana||d.energizeOther)&&!localItemTriggers(d)&&
           (!d.heal||d.healingSelfOnly)&&!d.mana&&!d.manaPercent&&!hasLocalRuneCost(d.runeCost)&&
           std::all_of(d.reagentItems.begin(),d.reagentItems.end(),[](uint32_t id){return !id;})&&
           !d.damage&&!d.periodicDamage&&!d.periodicHeal&&!localHasTimedAura(d)&&!d.createItemId&&!d.casterTeleport&&
           !d.formId&&!d.summonPetEntry&&!d.areaKind&&!d.channelProfile&&!d.mountDisplayId&&!d.controlProfile&&
           !d.linkedCastSpell&&d.proc.effect==LocalProcEffect::None;
}
// an item proc's child that lays a debuff, a snare or damage over time on the event's unit alone
// (Expose Weakness's 23577, Stygian Grasp's 29164, the Demon Forged Breastplate's Drain Life):
// HandleProcTriggerSpellAuraProc casts it triggered at the victim, through the character cast path.
// or a control (Sleep's 9159, Freeze's 27868, Earth Stun's 23454, Silence Trigger's 27559) or a threat change
// (the Crit Threat Reduction items' 38328 / 38329: Spell::EffectThreat) alone at TARGET_UNIT_TARGET_ENEMY - the
// same triggered cast at the proc target (AuraEffect::HandleProcTriggerSpellAuraProc's CastSpell(GetProcTarget())).
inline bool localItemProcVictimShape(const LocalSpellDefinition& d) {
    return d.unsupportedReason.empty()&&(localHasCharacterDebuff(d)||d.snarePercent||d.periodicDamage||d.controlProfile||d.threatEffect)&&
           !d.areaKind&&!d.damage&&!d.heal&&!d.periodicHeal&&!localHasTimedAura(d)&&!d.buffSelfOnly&&!d.healingSelfOnly&&
           !d.energizeMana&&!d.energizeOther&&!localItemTriggers(d)&&!d.itemPeriodicTriggerSpell&&!d.itemProcSpell&&!d.channelProfile&&
           !d.inebriate&&!d.createItemId&&!d.summonPetEntry&&!d.formId&&!d.linkedCastSpell&&d.proc.effect==LocalProcEffect::None;
}
// an item proc's child that heals the unit the holder's heal reached, at once or over time (Bonus
// Healing's 40972, Forethought Talisman's 60530, HoTs on Heals' Regeneration): TARGET_UNIT_TARGET_ALLY, cast
// triggered at the event's unit (the holder herself for a heal on her).
inline bool localItemProcAllyShape(const LocalSpellDefinition& d) {
    return d.unsupportedReason.empty()&&(d.heal||d.periodicHeal)&&!d.healingSelfOnly&&!d.buffSelfOnly&&
           !d.areaKind&&!d.damage&&!d.periodicDamage&&!d.controlProfile&&!localHasTimedAura(d)&&!localHasCharacterDebuff(d)&&
           !d.energizeMana&&!d.energizeOther&&!localItemTriggers(d)&&!d.itemPeriodicTriggerSpell&&!d.itemProcSpell&&!d.channelProfile&&
           !d.inebriate&&!d.createItemId&&!d.summonPetEntry&&!d.formId&&!d.linkedCastSpell&&!d.dualHealSpell&&d.proc.effect==LocalProcEffect::None;
}
// P13 an item proc's child that only adds combo points at the event's unit (Seal Fate 14189, Mayhem 70802):
// Spell::EffectAddComboPoints - Player::AddComboPoints(unitTarget, damage) for the finisher's target.
inline bool localItemProcComboShape(const LocalSpellDefinition& d) {
    return d.unsupportedReason.empty()&&d.comboGain&&!d.damage&&!d.weaponDamage&&!d.periodicDamage&&!d.heal&&!d.periodicHeal&&
           !localHasTimedAura(d)&&!localHasCharacterDebuff(d)&&!d.controlProfile&&!d.areaKind&&!d.snarePercent&&
           !d.energizeMana&&!d.energizeOther&&!localItemTriggers(d)&&!d.itemPeriodicTriggerSpell&&!d.itemProcSpell&&!d.channelProfile&&
           !d.comboFinisher&&!d.linkedCastSpell&&d.proc.effect==LocalProcEffect::None;
}
// an item proc's child at the holder herself (HandleProcTriggerSpellAuraProc: the child's own implicit
// targets from the holder): a direct heal of her alone (Dot Heals' Siphon Essence 38395) or of her party around
// her (TARGET_UNIT_CASTER_AREA_PARTY: Lawbringer's Healing Circle 23544, Judgement Group Heal's Divine Light 37196),
// nothing else; the runtime casts it with no explicit target (the guardian case is the import's, validLocalSummonPet).
inline bool localItemProcHolderHealShape(const LocalSpellDefinition& d) {
    return d.unsupportedReason.empty()&&d.heal&&((d.healingSelfOnly&&!d.areaKind)||d.areaKind==2)&&
           !d.damage&&!d.periodicDamage&&!d.periodicHeal&&!d.controlProfile&&!localHasTimedAura(d)&&!localHasCharacterDebuff(d)&&
           !d.energizeMana&&!d.energizeOther&&!localItemTriggers(d)&&!d.itemPeriodicTriggerSpell&&!d.itemProcSpell&&!d.channelProfile&&
           !d.inebriate&&!d.createItemId&&!d.summonPetEntry&&!d.formId&&!d.linkedCastSpell&&!d.dualHealSpell&&d.proc.effect==LocalProcEffect::None;
}
// P13 the creature entry an item's hostile spell's conditions (17, CONDITION_OBJECT_ENTRY_GUID on the target) require of its
// explicit enemy (Spell::CheckCast: SPELL_FAILED_BAD_TARGETS otherwise): Bright Flare 60983 - the Cavedweller Worg 30164. 0: any.
// P13 Sunwell Torrent 28516 (17, 0, 28516: the target is Dar'Khan Drathir 16329).
inline uint32_t localItemTargetEntry(uint32_t spell) { return spell == 60983u ? 30164u : spell == 28516u ? 16329u : 0u; }
// an item's hostile spell at its explicit enemy (a wand-like trinket's
// Fireball, Drain Life, a Sleep): its damage, damage over time, control or
// debuff through the character cast path, nothing else.
inline bool localItemHostileShape(const LocalSpellDefinition& d) {
    // or its interrupt (Counterspell), or its damage in an enemy area around the
    // destination (a grenade: TARGET_UNIT_DEST_AREA_ENEMY, the explicit unit's place).
    // or an enemy area around the user (Drums of Panic, as Psychic Scream): no target.
    // or a charge at it whose spell lands there (Reckless Charge 22641 -> 13327: chargeTriggerSpells).
    return d.itemSpell&&(d.range>0.f||(d.areaKind==1&&!d.areaAtTarget&&d.areaRadius>0.f))&&!d.inebriate&&(d.damage||d.periodicDamage||d.controlProfile||localHasCharacterDebuff(d)||d.interruptCast||d.threatEffect||(d.chargeTarget&&d.chargeTriggerSpells[0]))&& /* 4.271 Shrouding */ // a ranged spell at the enemy, never the user's own
           !d.heal&&!d.periodicHeal&&!localHasTimedAura(d)&&!d.energizeMana&&!d.energizeOther&&!localItemTriggers(d)&&
           !d.createItemId&&!d.summonPetEntry&&(!d.areaKind||d.areaKind==1)&&(!d.channelProfile||d.channelProfile==27/* P13 Sunwell Torrent */)&&!d.formId&&!d.mountDisplayId&&
           !d.casterTeleport&&!d.linkedCastSpell&&d.proc.effect==LocalProcEffect::None&&d.secondaryProc.effect==LocalProcEffect::None;
}
// an item's heal at its explicit friendly target (Rejuvenation at TARGET_UNIT_TARGET_ALLY):
// the direct heal or heal over time through the character cast path, nothing else.
inline bool localItemAllyHealShape(const LocalSpellDefinition& d) {
    return d.itemSpell&&(d.heal||d.periodicHeal)&&!d.healingSelfOnly&&!d.damage&&!d.periodicDamage&&!localHasTimedAura(d)&&
           !d.energizeMana&&!d.energizeOther&&!localItemTriggers(d)&&!d.createItemId&&!d.summonPetEntry&&!d.areaKind&&
           !d.channelProfile&&!d.formId&&!d.mountDisplayId&&!d.casterTeleport&&!d.linkedCastSpell&&!d.controlProfile&&
           d.proc.effect==LocalProcEffect::None&&d.secondaryProc.effect==LocalProcEffect::None;
}
// P13 an item's Abolish Poison (the Black Husk Shield's 14253): the friendly PERIODIC_TRIGGER_SPELL of a pure dispel beside its
// own dispel (dispelBesideAura) at TARGET_UNIT_TARGET_ALLY, the class spell's shape (3.90) cast from the item - nothing else.
inline bool localItemAbolishShape(const LocalSpellDefinition& d) {
    return d.itemSpell&&d.periodicDispelSpell&&d.dispelBesideAura&&d.dispelProfile==2&&d.dispelTarget==1&&!localHasTimedAura(d)&&
           !d.heal&&!d.damage&&!d.periodicHeal&&!d.periodicDamage&&!d.energizeMana&&!d.energizeOther&&!localItemTriggers(d)&&
           !d.createItemId&&!d.summonPetEntry&&!d.areaKind&&!d.channelProfile&&!d.formId&&!d.controlProfile&&!d.linkedCastSpell&&
           d.proc.effect==LocalProcEffect::None&&d.secondaryProc.effect==LocalProcEffect::None&&
           std::all_of(d.reagentItems.begin(),d.reagentItems.end(),[](uint32_t id){return !id;});
}
// the timed-buff shape of a consumable's on-use spell (an elixir, a
// flask, a scroll): instant, no global cooldown, no reagent, a timed stat,
// health, armor, resistance or mana regeneration aura on the user or (a
// scroll's TARGET_UNIT_TARGET_ALLY) a friendly character, no proc, nothing
// else. An aura that ends when its owner stands (AURA_INTERRUPT_FLAG_NOT_SEATED:
// food and drink) is left out - this build has no sitting.
inline bool localItemBuffShape(const LocalSpellDefinition& d) {
    // or its own heal over time alone beside its children (Fel Regeneration Potion).
    // P13 or its heal over time alone (Restore Life 18956 / 18957, the Furbolg Medicine Pouch 20631, Regeneration 38325): an
    // APPLY_AURA of PERIODIC_HEAL at the user and nothing else, Spell::EffectApplyAura's plain timed aura.
    return d.itemSpell&&(localHasTimedAura(d)||(d.periodicHeal&&d.healingSelfOnly&&!d.areaKind))&&!(d.auraInterruptFlags&0x40000u)&&
           // a MOD_REGEN not bound to sitting (Player::RegenerateHealth: out of combat, standing too).
           // an ENERGIZE of rage/energy beside it (Mighty Rage) runs in executeCastSpell; 4.199 its TRIGGER_SPELL children (a rum's alcohol), 4.214 its periodic trigger's, are checked as children
           !d.periodicHealMaxHealthPct&&!d.physicalDamageDonePct&&!d.damageTakenPct&&!d.arcaneBlastProfile&&
           (d.proc.effect==LocalProcEffect::None||(d.itemBuffCharges&&d.proc.effect==LocalProcEffect::ConsumeOwnerAuraCharge&&d.proc.spellId==d.id)||
            (d.proc.effect==LocalProcEffect::MeleeDamageShield&&d.proc.spellId==d.id))&& // 4.1896, 4.1901 a damage shield (The Green Tower)
           d.secondaryProc.effect==LocalProcEffect::None&&
           ((d.durationMs&&d.durationMs<=7200000&&!d.indefiniteDuration)||(d.itemBoundAura&&d.indefiniteDuration&&!d.durationMs)||
            (d.id==63388u&&d.durationMs==10800000&&!d.indefiniteDuration&&d.buffSelfOnly)/* P13 Shirt of Uber Aura's SpellDuration 548: 3 h */||
            (d.itemEndlessStack&&d.indefiniteDuration&&!d.durationMs&&d.buffSelfOnly)/* P13 held until death */||
            (d.itemAuraMoveBreak&&d.indefiniteDuration&&!d.durationMs&&d.buffSelfOnly&&d.itemPeriodicTriggerSpell)/* P13 the Piccolo's: until the user moves */||
            ((d.id==45760u||d.id==45762u)&&d.indefiniteDuration&&!d.durationMs&&d.buffSelfOnly)/* P13 the endless Warsong disguises spell_q11670_it_was_the_orcs_honest casts (localIndefiniteStatAura) */||
            // P13 a toy's endless self aura that only shows or tracks, held until cancelled (Feet of Flame 45416, Fire Dancing 45418,
            // Doomsday Messenger 74491: an unscripted SPELL_AURA_DUMMY of SpellDuration -1; Sense Demons 47524: TRACK_CREATURES).
            (d.indefiniteDuration&&!d.durationMs&&d.buffSelfOnly&&!d.castTimeMs&&(d.buffInertDummy||d.trackCreatureMask)&&
             !d.buffAttackPower&&!d.buffArmor&&!d.buffHealth&&d.buffStats==std::array<int32_t,5>{}&&!d.itemPeriodicTriggerSpell&&!d.itemProcSpell)||
            (d.itemBuffCharges&&d.proc.effect==LocalProcEffect::ConsumeOwnerAuraCharge&&d.indefiniteDuration&&!d.durationMs))&& /* 4.1901 item-bound; P13 a charged buff held until its charge goes (Parry 23547) */
           std::all_of(d.reagentItems.begin(),d.reagentItems.end(),[](uint32_t id){return !id;})&&
           !d.damage&&!d.heal&&!d.periodicDamage&&(!d.periodicHeal||(d.healingSelfOnly&&(!d.areaKind||d.areaKind==6)))&& /* 4.238 the party's (Drums of Restoration) */ /* 4.228 its own heal over time */
           (!d.energizeMana||(d.itemBuffCharges&&d.buffSelfOnly&&!(d.energizePartyRadius>0.f)))/* P13 Chaos Fire 24389: its ENERGIZE of mana at the user (executeCastSpell's) */&&!d.createItemId&&!d.casterTeleport&&
           !d.formId&&!d.summonPetEntry&&(!d.areaKind||d.areaKind==6)&& /* 4.225 or the party around the user */ !d.areaAuraProfile&&!d.channelProfile&&!d.mountDisplayId&&
           !d.controlProfile&&!d.linkedCastSpell;
}
// food and drink: the item's instant timed aura at the user with
// AURA_INTERRUPT_FLAG_NOT_SEATED, MOD_REGEN and / or a drink's mana
// regeneration, optionally a periodic trigger (Well Fed), nothing else.
inline bool localItemRestShape(const LocalSpellDefinition& d) {
    // or a consumable object's cast at the user (a feast's Refreshment,
    // Intravenous Health Regeneration): the same aura, not bound to sitting.
    return d.itemSpell&&((d.auraInterruptFlags&0x40000u)||localObjectScriptCastTarget(d.id))&&!d.castTimeMs&&d.buffSelfOnly&&!d.energizeOther&&
           (d.buffHealthRegenPer5>0||d.manaPer5>0||d.itemPeriodicTriggerSpell||d.foodMaxPct||d.periodicHealMaxHealthPct||d.buffPeriodicManaPct||
            (d.buffInertDummy&&(d.auraInterruptFlags&0x40000u)))/* 4.262 a seated dummy aura (43154's 43155): Aura apply still sits the user */&&d.durationMs&&d.durationMs<=60000&&!d.indefiniteDuration&&
           d.buffStats==std::array<int32_t,5>{}&&!d.buffHealth&&!d.buffArmor&&!d.buffAbsorb&&!d.buffAttackPower&&!d.buffRangedAttackPower&&
           !d.buffRangedHastePct&&!d.buffDodgePct&&!d.buffStatPct&&!d.buffMaxHealth&&!d.buffResistExclusive&&
           !d.physicalDamageDonePct&&!d.damageTakenPct&&!d.arcaneBlastProfile&&
           d.proc.effect==LocalProcEffect::None&&d.secondaryProc.effect==LocalProcEffect::None&&
           std::all_of(d.reagentItems.begin(),d.reagentItems.end(),[](uint32_t id){return !id;})&&
           !d.damage&&(!d.heal||d.healingSelfOnly)&& /* 4.237 a drink's direct heal at the user (Green Tea) */ !d.periodicDamage&&!d.periodicHeal&&!d.energizeMana&&!d.createItemId&&!d.casterTeleport&&
           !d.formId&&!d.summonPetEntry&&!d.areaKind&&!d.areaAuraProfile&&!d.channelProfile&&!d.mountDisplayId&&
           !d.controlProfile&&!d.linkedCastSpell;
}
// a rogue poison: ENCHANT_ITEM_TEMPORARY alone at a weapon the user picks
// (Spell::EffectEnchantItemTmp), cast for its cast time, nothing at a unit.
inline bool localItemPoisonShape(const LocalSpellDefinition& d) {
    return d.itemSpell&&d.weaponImbueKind==6&&d.weaponImbueEnchant&&d.weaponImbueChild&&d.requiredItemClass==2&&d.requiredItemSubclasses&&
           !localHasTimedAura(d)&&!localItemTriggers(d)&&
           !d.damage&&!d.heal&&!d.periodicDamage&&!d.periodicHeal&&!d.energizeMana&&!d.energizeOther&&!d.createItemId&&!d.casterTeleport&&
           !d.formId&&!d.summonPetEntry&&!d.areaKind&&!d.areaAuraProfile&&!d.channelProfile&&!d.mountDisplayId&&
           !d.controlProfile&&!d.linkedCastSpell&&d.proc.effect==LocalProcEffect::None&&
           std::all_of(d.reagentItems.begin(),d.reagentItems.end(),[](uint32_t id){return !id;});
}
// an item spell of TRIGGER_SPELL effects at the caster and nothing else
// (a conjured food and drink: its Food and Drink cast on the user).
// an instant CREATE_ITEM at the user alone (Create Adamantite Shells, the
// Mixtures): Spell::EffectCreateItem through the cast, its CheckItems refusing a
// full bag before the item is spent.
inline bool localItemCreateShape(const LocalSpellDefinition& d) {
    return d.itemSpell&&d.createItemId&&d.createItemCount&&!localHasTimedAura(d)&&!localItemTriggers(d)&&
           !d.damage&&!d.heal&&!d.periodicDamage&&!d.periodicHeal&&!d.energizeMana&&!d.energizeOther&&!d.casterTeleport&&
           !d.formId&&!d.summonPetEntry&&!d.areaKind&&!d.areaAuraProfile&&!d.channelProfile&&!d.mountDisplayId&&
           !d.controlProfile&&!d.linkedCastSpell&&!d.rechargeItemId&&d.proc.effect==LocalProcEffect::None; // 4.212 its reagents: Spell::CheckItems / TakeReagents
}
// an area-bound flask: its own DUMMY aura and its TRIGGER_SPELL buffs alone.
inline bool localItemAreaFlaskShape(const LocalSpellDefinition& d) {
    return d.itemSpell&&d.itemAreaMarker&&localItemTriggers(d)&&d.durationMs&&d.durationMs<=3600000&&
           !d.damage&&!d.heal&&!d.periodicDamage&&!d.periodicHeal&&!d.energizeMana&&!d.energizeOther&&!d.createItemId&&!d.casterTeleport&&
           !d.formId&&!d.summonPetEntry&&!d.areaKind&&!d.areaAuraProfile&&!d.channelProfile&&!d.mountDisplayId&&
           !d.controlProfile&&!d.linkedCastSpell&&d.proc.effect==LocalProcEffect::None&&!d.buffStats[0]&&!d.buffAttackPower&&
           std::all_of(d.reagentItems.begin(),d.reagentItems.end(),[](uint32_t id){return !id;});
}
// a TELEPORT_UNITS to TARGET_DEST_HOME alone (the Scrolls of Recall,
// spell_item_scroll_of_recall), cast for its cast time.
inline bool localItemRecallShape(const LocalSpellDefinition& d) {
    return d.itemSpell&&d.casterTeleportHome&&!localHasTimedAura(d)&&!localItemTriggers(d)&&
           !d.damage&&!d.heal&&!d.periodicDamage&&!d.periodicHeal&&!d.energizeMana&&!d.energizeOther&&!d.createItemId&&
           !d.formId&&!d.summonPetEntry&&!d.areaKind&&!d.areaAuraProfile&&!d.channelProfile&&!d.mountDisplayId&&
           !d.controlProfile&&!d.linkedCastSpell&&d.proc.effect==LocalProcEffect::None&&
           std::all_of(d.reagentItems.begin(),d.reagentItems.end(),[](uint32_t id){return !id;});
}
// a TELEPORT_UNITS to TARGET_DEST_DB alone (the casterTeleport shape: its spell_target_position row), cast through a
// non-equippable item (generate_item_use_spells.py TELEPORT_ITEMS: the Orb of Returning, the Blessed Medallion of Karabor,
// the Captured Legion Scroll, Darnarian's Scroll of Teleportation) - Spell::EffectTeleportUnits on the user, another map too.
inline bool localItemTeleportShape(const LocalSpellDefinition& d) {
    return d.itemSpell&&d.casterTeleport&&!d.casterTeleportHome&&!localHasTimedAura(d)&&!localItemTriggers(d)&&
           !d.damage&&!d.heal&&!d.periodicDamage&&!d.periodicHeal&&!d.energizeMana&&!d.energizeOther&&!d.createItemId&&
           !d.formId&&!d.summonPetEntry&&!d.areaKind&&!d.areaAuraProfile&&!d.channelProfile&&!d.mountDisplayId&&
           !d.controlProfile&&!d.linkedCastSpell&&d.proc.effect==LocalProcEffect::None&&
           std::all_of(d.reagentItems.begin(),d.reagentItems.end(),[](uint32_t id){return !id;});
}
// a pure dispel at the user (Spell::EffectDispel: Cure Poison, Moist Towelette).
inline bool localItemDispelShape(const LocalSpellDefinition& d) {
    return d.itemSpell&&d.dispelProfile==2&&d.dispelTarget==1&&!d.dispelBesideAura&&!localHasTimedAura(d)&&!localItemTriggers(d)&&
           !d.damage&&!d.heal&&!d.periodicDamage&&!d.periodicHeal&&!d.energizeMana&&!d.energizeOther&&!d.createItemId&&
           !d.casterTeleport&&!d.formId&&!d.summonPetEntry&&!d.areaKind&&!d.channelProfile&&!d.controlProfile&&!d.linkedCastSpell&&
           d.proc.effect==LocalProcEffect::None&&std::all_of(d.reagentItems.begin(),d.reagentItems.end(),[](uint32_t id){return !id;});
}
inline bool localItemTriggerShape(const LocalSpellDefinition& d) {
    return d.itemSpell&&localItemTriggers(d)&&!localHasTimedAura(d)&&
           !d.damage&&!d.heal&&!d.periodicDamage&&!d.periodicHeal&&!d.energizeMana&&!d.energizeOther&&!d.createItemId&&!d.casterTeleport&&
           !d.formId&&!d.summonPetEntry&&!d.areaKind&&!d.areaAuraProfile&&!d.channelProfile&&!d.mountDisplayId&&
           !d.controlProfile&&!d.linkedCastSpell&&d.proc.effect==LocalProcEffect::None&&
           std::all_of(d.reagentItems.begin(),d.reagentItems.end(),[](uint32_t id){return !id;});
}
}
