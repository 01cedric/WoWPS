#!/usr/bin/env python3
"""Package 4 (shared combat rules) measured against AzerothCore 4e80596.

Each class lists AzerothCore combat rules. A rule counts as carried only when
(1) its AzerothCore evidence pattern matches in the named AzerothCore source file
(so the rule is real in the reference) and (2) its implementation evidence pattern
matches in this repository's runtime code (include/game, src/game). The table
class compares AzerothCore's SQL rows with the rows this repository ships. The
package share is the plain mean of the class shares.

Usage: combat_rules_census.py --azerothcore <ac checkout> [--report tools/tests/fixtures/COMBAT_RULES_CENSUS_REPORT.json]
"""
import argparse, json, re
from pathlib import Path
from build_updated_source_archives import PinnedWorld  # 4.1900 the AzerothCore side as the pinned database (updates applied)

ROOT = Path(__file__).resolve().parents[2]
DOCS = ROOT / 'tools/tests/fixtures'
UNIT = 'src/server/game/Entities/Unit/Unit.cpp'
PLAYER = 'src/server/game/Entities/Player/Player.cpp'
PSTATS = 'src/server/game/Entities/Unit/StatSystem.cpp'
SPELL = 'src/server/game/Spells/Spell.cpp'
SPELLINFO = 'src/server/game/Spells/SpellInfo.cpp'
SPELLMGR = 'src/server/game/Spells/SpellMgr.cpp'
AURAFX = 'src/server/game/Spells/Auras/SpellAuraEffects.cpp'
AURAS = 'src/server/game/Spells/Auras/SpellAuras.cpp'
SPELLFX = 'src/server/game/Spells/SpellEffects.cpp'
THREAT = 'src/server/game/Combat/ThreatManager.cpp'
CREATURE = 'src/server/game/Entities/Creature/Creature.cpp'
PUPD = 'src/server/game/Entities/Player/PlayerUpdates.cpp'
CREATUREAI = 'src/server/game/AI/CreatureAI.cpp'
OBJECT = 'src/server/game/Entities/Object/Object.cpp'

# class -> [(rule, AzerothCore file, AzerothCore regex, implementation regex)]
RULES = {
 'meleeAttackTable': [
  ('miss chance by level and skill delta', UNIT, r'float Unit::GetUnitMissChance', r'GetUnitMissChance'),
  ('dual-wield miss penalty (+19 %)', UNIT, r'haveOffhandWeapon\(\)', r'(?i)dual.?wield.{0,120}(19|miss)|(19|miss).{0,120}dual.?wield'),
  ('dodge chance with skill delta', UNIT, r'float Unit::GetUnitDodgeChance', r'GetUnitDodgeChance'),
  ('parry chance, none from behind', UNIT, r'float Unit::GetUnitParryChance', r'GetUnitParryChance'),
  ('block chance, none from behind', UNIT, r'float Unit::GetUnitBlockChance', r'GetUnitBlockChance'),
  ('melee crit chance with skill delta', UNIT, r'float Unit::GetUnitCriticalChance', r'GetUnitCriticalChance'),
  ('glancing blows (players vs higher creatures)', UNIT, r'MELEE_HIT_GLANCING', r'[Gg]lancing'),
  ('crushing blows (creatures 4+ levels above)', UNIT, r'MELEE_HIT_CRUSHING', r'[Cc]rushing'),
  ('attack-table roll order', UNIT, r'MeleeHitOutcome Unit::RollMeleeOutcomeAgainst', r'RollMeleeOutcomeAgainst'),
  ('parry haste (creature swing timer)', UNIT, r'CREATURE_FLAG_EXTRA_NO_PARRY_HASTEN|parry', r'(?i)parry.?haste|NO_PARRY_HASTEN'),
  ('block value reduces damage', UNIT, r'GetShieldBlockValue', r'(?i)block.?value|GetShieldBlockValue'),
 ],
 'spellHitAndResist': [
  ('level-based magic miss table', UNIT, r'SpellMissInfo Unit::MagicSpellHitResult', r'localMagicMissBasisPoints|MagicSpellHitResult'),
  ('special-attack (melee spell) hit result', UNIT, r'SpellMissInfo Unit::MeleeSpellHitResult', r'MeleeSpellHitResult'),
  ('binary spells resisted whole', UNIT, r'BINARY_SPELL', r'[Bb]inary'),
  ('partial resists from resistance', UNIT, r'GetEffectiveResistChance|CalcAbsorbResist', r'(?i)GetEffectiveResistChance|partial.?resist'),
  ('spell penetration lowers resistance', UNIT, r'SPELL_AURA_MOD_TARGET_RESISTANCE', r'(?i)MOD_TARGET_RESISTANCE|spell.?penetration'),
  ('hit rating and hit auras', UNIT, r'SPELL_AURA_MOD_INCREASES_SPELL_PCT_TO_HIT', r'(?i)MOD_INCREASES_SPELL_PCT_TO_HIT|MOD_SPELL_HIT_CHANCE|hit.?rating'),
 ],
 'armorMitigation': [
  ('armor formula (CalcArmorReducedDamage)', UNIT, r'uint32 Unit::CalcArmorReducedDamage', r'CalcArmorReducedDamage'),
  ('armor penetration cap 400 + 85 x level', UNIT, r'400 \+ 85 \* victim->GetLevel\(\)', r'400.{0,8}85|85.{0,6}\*.{0,24}level'),
  ('mitigation capped at 75 %', UNIT, r'0\.75f', r'(?i)0\.75f|75 ?%'),
  ('armor penetration rating and auras', UNIT, r'SPELL_AURA_MOD_TARGET_ARMOR_PCT|ArmorPen', r'(?i)armor.?penetration|TARGET_ARMOR_PCT'),
 ],
 'critAndResilience': [
  ('spell crit damage (SpellCriticalDamageBonus)', UNIT, r'uint32 Unit::SpellCriticalDamageBonus', r'SpellCriticalDamageBonus'),
  ('heal crit (SpellCriticalHealingBonus)', UNIT, r'uint32 Unit::SpellCriticalHealingBonus', r'SpellCriticalHealingBonus'),
  ('crit damage auras (meta gems, talents)', UNIT, r'SPELL_AURA_MOD_CRIT_DAMAGE_BONUS', r'(?i)MOD_CRIT_DAMAGE_BONUS|crit.?damage.?bonus'),
  ('resilience lowers crit chance', UNIT, r'GetMeleeCritChanceReduction|GetSpellCritChanceReduction|CritChanceReduction', r'(?i)resilience.{0,120}crit|CritChanceReduction'),
  ('resilience lowers crit damage', UNIT, r'GetMeleeCritDamageReduction|GetSpellCritDamageReduction', r'CritDamageReduction'),
  ('resilience lowers player damage (ApplyResilience)', UNIT, r'void Unit::ApplyResilience', r'ApplyResilience'),
 ],
 'hasteCastAndInterrupt': [
  ('cast time haste (ModSpellCastTime)', UNIT, r'void Unit::ModSpellCastTime', r'ModSpellCastTime'),
  ('melee and ranged attack haste', AURAFX, r'SPELL_AURA_MOD_MELEE_HASTE|SPELL_AURA_MOD_RANGED_HASTE', r'(?i)MOD_MELEE_HASTE|MOD_RANGED_HASTE|melee.?haste'),
  ('global cooldown, hasted, 1 s minimum', SPELL, r'void Spell::TriggerGlobalCooldown', r'(?i)TriggerGlobalCooldown|global.?cooldown'),
  ('cast pushback on damage', SPELL, r'void Spell::Delayed\(', r'(?i)pushback|Spell::Delayed'),
  ('channel shortened on damage', SPELL, r'void Spell::DelayedChannel', r'DelayedChannel|delayChannel'),
  ('school lockout on interrupt', PLAYER, r'ProhibitSpellSchool', r'(?i)ProhibitSpellSchool|lockout'),
  ('duration modifiers (ModSpellDuration)', UNIT, r'int32 Unit::ModSpellDuration', r'ModSpellDuration'),
 ],
 'diminishingReturns': [
  ('diminishing group classifier', SPELLMGR, r'GetDiminishingReturnsGroupForSpell', r'GetDiminishingReturnsGroupForSpell'),
  ('diminishing levels and multipliers', UNIT, r'ApplyDiminishingToDuration', r'ApplyDiminishingToDuration|DiminishingMultiplier'),
  ('diminishing reset timer', UNIT, r'IncrDiminishing', r'IncrDiminishing'),
  ('PvP duration limit (10 s)', SPELLMGR, r'GetDiminishingReturnsLimitDuration', r'LimitDuration|GetDiminishingReturnsLimitDuration'),
  ('taunt diminishing (creatures)', UNIT, r'DIMINISHING_TAUNT', r'(?i)TauntImmune|taunt.{0,60}diminish'),
 ],
 'threat': [
  ('victim selection (110 % / 130 %)', CREATURE, r'SelectVictim', r'SelectVictim'),
  ('threat modifiers (stances, talents, spell_threat)', THREAT, r'CalculateModifiedThreat', r'CalculateModifiedThreat'),
  ('heal threat split among enemies', UNIT, r'ForwardThreatForAssistingMe', r'ForwardThreatForAssisting|localAssistThreatShare'),
  ('taunt fixates and copies top threat', AURAFX, r'SPELL_AURA_MOD_TAUNT', r'(?i)MOD_TAUNT|taunt'),
  ('threat redirect (Misdirection, Tricks)', THREAT, r'RedirectThreat|GetRedirectThreat', r'threatRedirect|RedirectThreat'),
  ('threat reduction auras (Salvation, Fade)', AURAFX, r'SPELL_AURA_MOD_TOTAL_THREAT', r'MOD_THREAT|MOD_TOTAL_THREAT|salvationThreat|buffThreatPct'),
 ],
 'combatState': [
  ('enter combat on attack', UNIT, r'EngageWithTarget|SetInCombatWith', r'EngageWithTarget|SetInCombatWith|CombatStart'),
  ('leave combat (ClearInCombat)', UNIT, r'ClearInCombat', r'ClearInCombat|combatTimer|leaveCombat'),
  ('creature evade and return home', CREATUREAI, r'EnterEvadeMode', r'EnterEvadeMode'),
  ('leash by distance / time', CREATURE, r'CanCreatureAttack', r'localLeashCheck|CanCreatureAttack'),
  ('unreachable target evade timer', CREATURE, r'SetCannotReachTarget', r'localSetCannotReach|CannotReach'),
 ],
 'regeneration': [
  ('player health regen (OCTRegenHPPerSpirit)', PLAYER, r'OCTRegenHPPerSpirit', r'OCTRegenHP|RegenerateHealth'),
  ('player mana regen (OCTRegenMPPerSpirit)', PSTATS, r'OCTRegenMPPerSpirit', r'RegenMPPerSpt|UpdateManaRegen|OCTRegenMP'),
  ('five-second rule', PSTATS, r'UNIT_FIELD_POWER_REGEN_INTERRUPTED_FLAT_MODIFIER', r'(?i)lastManaUse|five.?second|interrupted.?flat|REGEN_INTERRUPTED'),
  ('creature regen out of combat', CREATURE, r'void Creature::Regenerate', r'(?i)Creature::Regenerate|creature.{0,40}regen'),
  ('rage decay', PLAYER, r'case POWER_RAGE', r'(?i)rage.{0,60}decay|decay.{0,60}rage'),
 ],
 'auraStackingAndDispel': [
  ('spell_group stacking rules', SPELLMGR, r'FROM spell_group_stack_rules', r'local_spell_group_stack_rules_generated'),
  ('spell ranks (higher rank replaces)', SPELLMGR, r'LoadSpellRanks', r'local_spell_ranks_generated'),
  ('same-effect exclusivity', SPELLINFO, r'IsAuraExclusiveBySpecificWith', r'local_spell_same_effect|SameEffect'),
  ('dispel by dispel type', 'src/server/game/Spells/SpellEffects.cpp', r'EffectDispel', r'[Dd]ispel'),
  ('dispel resistance (SPELL_AURA_MOD_DISPEL_RESIST)', AURAS, r'SPELL_AURA_MOD_DISPEL_RESIST', r'(?i)MOD_DISPEL_RESIST|dispel.?resist'),
  ('aura refresh on recast', AURAS, r'RefreshDuration', r'[Rr]efresh'),
 ],
 'immunity': [
  ('school immunity', UNIT, r'IsImmunedToSchool', r'IsImmunedToSchool|(?i)school.?immun'),
  ('damage immunity', UNIT, r'IsImmunedToDamage', r'IsImmunedToDamage'),
  ('mechanic immunity', UNIT, r'IMMUNITY_MECHANIC', r'(?i)mechanic.?immun|IMMUNITY_MECHANIC'),
  ('effect immunity', UNIT, r'IsImmunedToSpellEffect', r'(?i)IsImmunedToSpellEffect|effect.?immun'),
  ('dispel-type immunity', UNIT, r'IMMUNITY_DISPEL', r'(?i)IMMUNITY_DISPEL|dispel.?immun'),
 ],
 'procs': [
  ('proc event dispatch', UNIT, r'ProcDamageAndSpell|TriggerAurasProcOnEvent', r'ProcDamageAndSpell|TriggerAurasProcOnEvent'),
  ('procs per minute', UNIT, r'GetPPMProcChance', r'(?i)GetPPMProcChance|\bppm\b'),
  ('proc cooldowns', AURAS, r'ProcCooldown', r'(?i)proc.?cooldown'),
  ('proc charges consumed', AURAS, r'ConsumeProcCharges', r'ConsumeProcCharges'),
  ('spell_proc table rules (hit mask, school, phase)', SPELLMGR, r'FROM spell_proc', r'spell_proc'),
 ],
 'pvpCombat': [
  ('honor reward on kill', PLAYER, r'bool Player::RewardHonor', r'RewardHonor'),
  ('PvP flag and 5-minute timer', PUPD, r'UpdatePvPFlag', r'UpdatePvPFlag'),
  ('contested guards (attacking friendly NPCs)', UNIT, r'SetContestedPvP', r'SetContestedPvP'),
  ('duels', PLAYER, r'DuelComplete', r'(?i)DuelComplete|duel'),
 ],
}

# 4.1896 the branch depth: each rule class broken into AzerothCore's own branches (a case, a constant, a guard of the
# reference function). A branch counts only when (1) its AzerothCore pattern matches in the named reference file and
# (2) its implementation pattern matches in this repository's runtime CODE - include/game and src/game with every
# comment and string literal stripped and the generated tables left out (code_corpus), so a comment naming the
# AzerothCore function is no longer evidence. A branch the runtime does not carry stays a miss.
BRANCHES = {
 'meleeAttackTable': [
  ('miss: 5 % base, +1 % then 0.4 per point past 10 skill points', UNIT, r'MeleeSpellMissChance', r'diff>10\?1\+\(diff-10\)\*\.4f'),
  ('miss: dual-wield +19 % for a white swing', UNIT, r'missChance \+= 19', r'\?19:0'),
  ('miss: capped 0..60 %', UNIT, r'missChance > 60\.0f|60\.0f', r',0\.f,60\.f\)'),
  ("miss: the victim's MOD_ATTACKER_MELEE_HIT_CHANCE", UNIT, r'SPELL_AURA_MOD_ATTACKER_MELEE_HIT_CHANCE', r'attackerMeleeHitPct'),
  ('dodge/parry/block: none for a casting or controlled player victim', UNIT, r'IsNonMeleeSpellCast\(false, false, true\) \|\| victim->HasUnitState\(UNIT_STATE_CONTROLLED\)', r'castingSpellId&&!\(localPlayerControl'),
  ('dodge/parry/block: none for a casting or controlled creature victim', UNIT, r'IsNonMeleeSpellCast\(false, false, true\) \|\| victim->HasUnitState\(UNIT_STATE_CONTROLLED\)', r'npcAvoidanceSuppressed'),
  ('dodge: CREATURE_FLAG_EXTRA_NO_DODGE', UNIT, r'CREATURE_FLAG_EXTRA_NO_DODGE', r'flags&0x800000\?0'),
  ('dodge/parry: expertise reduction', UNIT, r'GetExpertiseDodgeOrParryReduction', r'-s\.expertise'),
  ('dodge: MOD_COMBAT_RESULT_CHANCE (VICTIMSTATE_DODGE)', UNIT, r'SPELL_AURA_MOD_COMBAT_RESULT_CHANCE, VICTIMSTATE_DODGE', r'passiveTargetDodgePct'),
  ('dodge: MOD_ENEMY_DODGE multiplier', UNIT, r'SPELL_AURA_MOD_ENEMY_DODGE', r'enemyDodgePct\)enemyDodge\*=|enemyDodge\*=1\.f\+float\(b\.enemyDodgePct\)'),
  ('parry/block: only from the front', UNIT, r'HasInArc\(M_PI, this\)', r'facing=front\('),
  ('parry: CREATURE_FLAG_EXTRA_NO_PARRY', UNIT, r'CREATURE_FLAG_EXTRA_NO_PARRY', r'\(flags&4\)'),
  ('block: CREATURE_FLAG_EXTRA_NO_BLOCK', UNIT, r'CREATURE_FLAG_EXTRA_NO_BLOCK', r'\(flags&16\)'),
  ('glancing: 10 + skill gap, at most 40 %', UNIT, r'MELEE_HIT_GLANCING', r'std::min\(40\.f,10\+diff\)'),
  ('crushing: 4+ levels above, (gap * 2 - 15) %', UNIT, r'tmp \* 200 - 1500', r'\*2-15'),
  ('crushing: CREATURE_FLAG_EXTRA_NO_CRUSHING_BLOWS', UNIT, r'CREATURE_FLAG_EXTRA_NO_CRUSHING_BLOWS', r'!\(flags&32\)|!\(attackerFlags&32\)'),
  ('crit: 0.04 % per skill point', UNIT, r'GetUnitCriticalChance', r'levelDiff\*\.04f'),
  ('crit: CREATURE_FLAG_EXTRA_NO_CRIT', UNIT, r'CREATURE_FLAG_EXTRA_NO_CRIT', r'flags&0x20000\?0'),
  ('crit: the defender\'s defense skill and resilience', UNIT, r'GetMeleeCritChanceReduction', r'incomingCritReductionPct'),
  ('evade: an evading creature takes no blow', UNIT, r'MELEE_HIT_EVADE', r'localEvadingAttacks'),
  ('parry haste of the defender', UNIT, r'CREATURE_FLAG_EXTRA_NO_PARRY_HASTEN', r'ParryHaste'),
  ('block: the blocked amount (GetShieldBlockValue)', UNIT, r'GetShieldBlockValue', r'blockValue'),
 ],
 'spellHitAndResist': [
  ('magic miss: 96 - gap below 3, then 94 - (gap - 2) x 11 (players 7)', UNIT, r'94 - \(levelDiff - 2\)', r'94-\(difference-2\)\*\(victimIsPlayer\?7:11\)'),
  ('magic miss: hit chance clamped 1..100 %', UNIT, r'HitChance > 10000', r'std::clamp\(hitPercent\*100,100,10000\)'),
  ('magic hit: MOD_INCREASES_SPELL_PCT_TO_HIT', UNIT, r'SPELL_AURA_MOD_INCREASES_SPELL_PCT_TO_HIT', r'spellHitPct|SpellHitPct'),
  ("magic hit: the victim's MOD_ATTACKER_SPELL_HIT_CHANCE", UNIT, r'SPELL_AURA_MOD_ATTACKER_SPELL_HIT_CHANCE', r'debuffSpellHitTakenPct'),
  ('magic hit: MOD_AOE_AVOIDANCE for an area spell', UNIT, r'SPELL_AURA_MOD_AOE_AVOIDANCE', r'AoeAvoidancePct'),
  ('magic hit: the mechanic resist chance', UNIT, r'GetMechanicResistChance', r'mechanicResist|MechanicResist'),
  ('melee spell: SPELL_ATTR0_NO_ACTIVE_DEFENSE skips dodge, parry, block', UNIT, r'SPELL_ATTR0_NO_ACTIVE_DEFENSE', r'noActiveDefense'),
  ('melee spell: ALWAYS_HIT', UNIT, r'SPELL_ATTR3_ALWAYS_HIT', r'alwaysHit'),
  ('binary spells: a resist is a whole miss', UNIT, r'SPELL_ATTR0_CU_BINARY_SPELL', r'localBinaryResistApplies'),
  ('partial resists from the effective resistance', UNIT, r'GetEffectiveResistChance', r'localResistanceAfterPenetration'),
  ("spell penetration: the caster's MOD_TARGET_RESISTANCE", UNIT, r'SPELL_AURA_MOD_TARGET_RESISTANCE', r'buffTargetResist'),
  ('reflect: SPELL_AURA_REFLECT_SPELLS', UNIT, r'SPELL_AURA_REFLECT_SPELLS', r'buffReflectChancePct'),
  ('deflect: SPELL_AURA_DEFLECT_SPELLS', UNIT, r'SPELL_AURA_DEFLECT_SPELLS', r'buffDeflectPct'),
 ],
 'armorMitigation': [
  ('armor: 0.1 x armor / (8.5 x level + 40)', UNIT, r'8\.5f \* levelModifier \+ 40', r'8\.5f\*levelModifier\+40'),
  ('armor: level + 4.5 x (level - 59) from level 60', UNIT, r'4\.5f \* \(levelModifier - 59\)', r'4\.5f\*\(levelModifier-59\)'),
  ('armor: mitigation capped at 75 %', UNIT, r'tmpvalue > 0\.75f', r'tmpvalue>0\.75f'),
  ('armor: a negative mitigation counts as none', UNIT, r'if \(tmpvalue < 0\.0f\)', r'tmpvalue<0\.0f'),
  ('armor penetration: at most (armor + cap) / 3', UNIT, r'\(armor \+ maxArmorPen\) / 3', r'\(float\(armor\)\s*\+\s*maxArmorPen\)\s*/\s*3'),
  ('armor penetration: the cap 400 + 85 x level (+ 4.5 x 85 x (level - 59))', UNIT, r'4\.5f \* 85 \* \(victim->GetLevel\(\) - 59\)', r'maxArmorPen = level < 60 \? 400\.f \+ 85\.f \* level'),
  ('armor penetration rating', UNIT, r'CR_ARMOR_PENETRATION', r'localArmorPenetrationRatingPct'),
  ('armor reduction auras (Sunder, Faerie Fire)', UNIT, r'SPELL_AURA_MOD_RESISTANCE_PCT|SPELL_AURA_MOD_TARGET_ARMOR_PCT|SPELL_AURA_BYPASS_ARMOR_FOR_CASTER', r'debuffArmorPct'),
  ('physical damage only, unless SPELL_ATTR0_CU_IGNORE_ARMOR', UNIT, r'IsDamageReducedByArmor', r'directIgnoresArmor'),
 ],
 'critAndResilience': [
  ('spell crit damage bonus (+50 %, melee class x2)', UNIT, r'uint32 Unit::SpellCriticalDamageBonus', r'riticalAmount'),
  ('crit damage talents and meta gems', UNIT, r'SPELL_AURA_MOD_CRIT_DAMAGE_BONUS', r'localTalentCritDamageBonusPct'),
  ('heal crit bonus', UNIT, r'uint32 Unit::SpellCriticalHealingBonus', r'riticalHealArmorTalent|criticalHeal'),
  ('resilience: crit chance reduction', UNIT, r'GetMeleeCritChanceReduction', r'incomingCritReductionPct'),
  ('resilience: crit damage reduction x 2.2', UNIT, r'GetMeleeCritDamageReduction', r'2\.2f'),
  ('resilience: damage from players reduced (ApplyResilience)', UNIT, r'void Unit::ApplyResilience', r'humanResilienceBonus'),
  ('periodic damage can crit (talent families)', UNIT, r'SPELL_AURA_ABILITY_PERIODIC_CRIT|PeriodicCrit|HasAttribute\(SPELL_ATTR', r'periodicCritFamily'),
  ('crit taken auras on the victim', UNIT, r'SPELL_AURA_MOD_ATTACKER_SPELL_AND_WEAPON_CRIT_CHANCE|SPELL_AURA_MOD_ATTACKER_SPELL_CRIT_CHANCE', r'debuffSpellCritTakenPct|attackerCritPct'),
 ],
 'hasteCastAndInterrupt': [
  ('cast time: MOD_CASTING_SPEED', UNIT, r'void Unit::ModSpellCastTime', r'buffCastSpeedPct'),
  ('cast time: slowed by MOD_CASTING_SPEED debuffs (Curse of Tongues)', UNIT, r'SPELL_AURA_MOD_CASTING_SPEED_NOT_STACK|ModSpellCastTime', r'debuffCastSpeedPct'),
  ('melee haste auras', AURAFX, r'SPELL_AURA_MOD_MELEE_HASTE', r'meleeHastePct|MeleeHastePct'),
  ('ranged haste auras', AURAFX, r'SPELL_AURA_MOD_RANGED_HASTE', r'rangedHastePct|RangedHastePct'),
  ('global cooldown', SPELL, r'void Spell::TriggerGlobalCooldown', r'globalCooldownMs'),
  ('pushback: counted, at most twice', SPELL, r'void Spell::Delayed\(', r'castPushbackCount'),
  ('pushback: resist auras', SPELL, r'SPELL_AURA_REDUCE_PUSHBACK', r'pushbackPercent'),
  ('channel: shortened on damage', SPELL, r'void Spell::DelayedChannel', r'delayChannel'),
  ('interrupt: school lockout', PLAYER, r'ProhibitSpellSchool', r'schoolLockouts'),
  ('duration: mechanic duration auras', UNIT, r'int32 Unit::ModSpellDuration', r'localMechanicDurationMod'),
 ],
 'diminishingReturns': [
  ('groups by family and mechanic', SPELLMGR, r'GetDiminishingReturnsGroupForSpell', r'DiminishingGroupForSpell'),
  ('levels: 100 / 50 / 25 / immune', UNIT, r'DIMINISHING_LEVEL_IMMUNE', r'localDiminishingApply'),
  ('reset after 15 s without a new application', UNIT, r'hitTime, GameTime::GetGameTimeMS\(\)\.count\(\)\) > 15000', r'iminish[A-Za-z]*[^;]{0,80}15000|15000[^;]{0,80}iminish'),
  ('PvP limit 10 s', SPELLMGR, r'GetDiminishingReturnsLimitDuration', r'iminish[A-Za-z]*[^;]{0,120}10000|LimitDuration'),
  ('creatures: taunt and the flagged ones only', UNIT, r'DIMINISHING_TAUNT', r'kLocalCreatureDiminishing|localCreatureDiminishing'),
 ],
 'threat': [
  ('victim: 110 % in melee, 130 % at range', THREAT, r'CompareReferencesLT\(oldVictimRef, highest, 1\.3f\)', r'\?110:130'),
  ('threat modifiers by school (MOD_THREAT)', THREAT, r'SPELL_AURA_MOD_THREAT', r'threatPct|ThreatPct'),
  ('spell_threat rows', THREAT, r'GetSpellThreatEntry', r'localSpellThreat'),
  ('healing threat split among the enemies', UNIT, r'ForwardThreatForAssistingMe', r'localAssistThreatShare'),
  ('taunt', AURAFX, r'SPELL_AURA_MOD_TAUNT', r'tauntProfile'),
  ('redirect (Misdirection, Tricks)', THREAT, r'ignoreRedirects', r'threatRedirectPct'),
  ('total threat auras (Salvation, Fade)', AURAFX, r'SPELL_AURA_MOD_TOTAL_THREAT', r'buffThreatPct|salvationThreat'),
  ('threat cleared on evade', THREAT, r'ClearAllThreat|ResetAllThreat', r'\.threat=\{\}|threat\.clear\(\)'),
 ],
 'combatState': [
  ('creature enters combat with the zone (instances)', CREATUREAI, r'DoZoneInCombat', r'setInCombatWithZone'),
  ('player combat ends a few seconds after the last hostile action', UNIT, r'ClearInCombat', r'humanCombatUntil|combatActive'),
  ('evade: return home, reset', CREATUREAI, r'EnterEvadeMode', r'enterEvadeMode'),
  ('leash', CREATURE, r'CanCreatureAttack', r'localLeashCheck'),
  ('unreachable target evade timer', CREATURE, r'SetCannotReachTarget', r'LocalUnreachableState'),
  ('call for help / assistance', CREATURE, r'CallAssistance', r'npcCallAssistance'),
 ],
 'regeneration': [
  ('health from spirit (OCTRegenHPPerSpirit), out of combat', PLAYER, r'OCTRegenHPPerSpirit', r'combat\?0:spiritTick'),
  ('health: x1.33 while not standing', PLAYER, r'IsStandState|1\.33', r'1\.33'),
  ('health: MOD_HEALTH_REGEN_IN_COMBAT', PLAYER, r'SPELL_AURA_MOD_HEALTH_REGEN_IN_COMBAT', r'healthAlwaysPerTick'),
  ('mana from spirit and intellect', PSTATS, r'OCTRegenMPPerSpirit', r'manaSpiritCoefficient'),
  ('mana: five-second rule (interrupted regen)', PSTATS, r'UNIT_FIELD_POWER_REGEN_INTERRUPTED_FLAT_MODIFIER', r'manaInterruptedPerSecond'),
  ('mana: casting regen (MOD_MANA_REGEN_INTERRUPT)', PSTATS, r'SPELL_AURA_MOD_MANA_REGEN_INTERRUPT', r'buffManaRegenInterruptPct'),
  ('rage decay out of combat', PLAYER, r'case POWER_RAGE', r'decay\?2000:0'),
  ('runic power decay out of combat', PLAYER, r'POWER_RUNIC_POWER', r'localDecayRunicPower'),
  ('energy 10 per second, MOD_POWER_REGEN_PERCENT', PLAYER, r'POWER_ENERGY', r'energyRegenPct'),
  ('creature regen out of combat', CREATURE, r'void Creature::Regenerate', r'npcRegen|creatureRegen|regenerateNpc'),
 ],
 'auraStackingAndDispel': [
  ('spell_group stack rules', SPELLMGR, r'FROM spell_group_stack_rules', r'localSpellGroupStackRule'),
  ('ranks: a higher rank replaces', SPELLMGR, r'LoadSpellRanks', r'localSpellRankFirst'),
  ('same effect exclusivity', SPELLINFO, r'IsAuraExclusiveBySpecificWith', r'localAuraSameEffectGroup'),
  ('dispel by dispel type', 'src/server/game/Spells/SpellEffects.cpp', r'EffectDispel', r'dispelType'),
  ('dispel resist (MOD_DISPEL_RESIST)', AURAS, r'SPELL_AURA_MOD_DISPEL_RESIST', r'drawDispels\([^;]*resist\)'),
  ('refresh on recast', AURAS, r'RefreshDuration', r'[Rr]efresh'),
  ('stack amount', AURAS, r'GetStackAmount', r'stacks'),
  ('charges', AURAS, r'GetCharges', r'charges'),
 ],
 'immunity': [
  ('school immunity', UNIT, r'IsImmunedToSchool', r'applySchoolImmunity|immuneSchoolMask'),
  ('damage immunity', UNIT, r'IsImmunedToDamage', r'npcDamageImmunity|DamageImmunity'),
  ('mechanic immunity', UNIT, r'IMMUNITY_MECHANIC', r'immuneMechanicsMask|buffMechanicImmunityMask'),
  ('effect immunity', UNIT, r'IsImmunedToSpellEffect', r'immuneEffects'),
  ('dispel-type immunity', UNIT, r'IMMUNITY_DISPEL', r'dispelImmun|DispelImmun|immuneDispel'),
  ('area-spell immunity', UNIT, r'IsImmunedToSpell|SPELL_AURA_MOD_IMMUNE_AURA_APPLY_SCHOOL', r'immuneAoE'),
  ('bypass: SPELL_ATTR0_NO_IMMUNITIES', UNIT, r'SPELL_ATTR0_NO_IMMUNITIES', r'sourceNoImmunities'),
 ],
 'procs': [
  ('proc flags dispatch', UNIT, r'ProcSkillsAndAuras|TriggerAurasProcOnEvent', r'procFlags|ProcFlags'),
  ('procs per minute', UNIT, r'GetPPMProcChance', r'ppm'),
  ('proc cooldowns', AURAS, r'AddProcCooldown|IsProcOnCooldown', r'procCooldownMs'),
  ('charges consumed', AURAS, r'ConsumeProcCharges', r'charges'),
  ('spell_proc table', SPELLMGR, r'FROM spell_proc', r'local_spell_proc|SpellProc'),
  ('hit mask', SPELLMGR, r'PROC_HIT_CRITICAL', r'hitMask'),
  ('spell phase (cast / hit / finish)', SPELLMGR, r'PROC_SPELL_PHASE_HIT', r'LocalProcPhase(?:Cast|Hit|Finish)'),
  ('chance modifiers (SPELLMOD_CHANCE_OF_SUCCESS)', AURAS, r'SPELLMOD_CHANCE_OF_SUCCESS', r'localAccumulateProcChanceModifier'),
  # P4 Player::CastItemCombatSpell's callers and filters (Spell::DoAllEffectOnTarget, Unit::AttackerStateUpdate)
  ('item combat spells: a RANGED class spell at BASE_ATTACK (Hammer of Wrath)', SPELL, r'IsRangedWeaponSpell\(\) \? RANGED_ATTACK : BASE_ATTACK',
   r'sourceDamageClass==3&&!localSpellRangedAttackType\(\*definition\)'),
  ('item combat spells: a hit that dealt no damage, TAKEN_DAMAGE forced (Cheap Shot)', SPELL, r'procVictim \| PROC_FLAG_TAKEN_DAMAGE, dmgInfo\.GetHitMask\(\)',
   r'spellItemCombatSpellsUnlessDone\(p,\*n,\*d,players\)'),
  ('item combat spells: none with CANCELS_AUTO_ATTACK_COMBAT or SUPPRESS_WEAPON_PROCS', SPELL,
   r'SPELL_ATTR0_CANCELS_AUTO_ATTACK_COMBAT\) == 0 &&\s*m_spellInfo->HasAttribute\(SPELL_ATTR4_SUPPRESS_WEAPON_PROCS\) == 0',
   r'!d\.sourceCancelsAutoAttack&&!d\.sourceSuppressWeaponProcs'),
  ('item combat spells: none with SUPPRESS_CASTER_PROCS (canEffectTrigger)', SPELL, r'canEffectTrigger = !m_spellInfo->HasAttribute\(SPELL_ATTR3_SUPPRESS_CASTER_PROCS\)',
   r'!d\.sourceSuppressCasterProcs'),
  ('item combat spells: a swing\'s damage before the absorbs (TAKEN_DAMAGE)', UNIT, r'damages\[i\]\.damage > 0\)\s*\{\s*damageInfo->procVictim \|= PROC_FLAG_TAKEN_DAMAGE',
   r'whiteSwing&&damage\+absorbed'),
  ('weapon proc chance: the ready main hand, else a ready off hand, else 0', UNIT, r'if \(isAttackReady\(BASE_ATTACK\)\)\s*return \(GetAttackTime\(BASE_ATTACK\) \* 1\.8f',
   r'weaponProcReady\.main:p\.attackTimer<=0\.f'),
  ('enchant combat spells: ENCHANT_PROC_ATTR_WHITE_HIT', PLAYER, r'ENCHANT_PROC_ATTR_WHITE_HIT\) && \(procVictim & SPELL_PROC_FLAG_MASK\)',
   r'attributeMask&2u\)&&!whiteHit'),
  ('item combat spells: none in Ghost Wolf or with the attack type disarmed', PLAYER, r'!CanUseAttackType\(attType\) \|\| GetShapeshiftForm\(\) == FORM_GHOSTWOLF',
   r'offHand\?localPlayerDisarmedOffHand\(p\):localPlayerDisarmed\(p\)'),
  ('item combat spells: a broken item casts none, its enchantments neither', PLAYER, r'if \(!item->IsBroken\(\)\)', r'if\(!handBroken\)'),
  ('enchant combat spells: ENCHANT_PROC_ATTR_EXCLUSIVE', PLAYER, r'ENCHANT_PROC_ATTR_EXCLUSIVE\) != 0', r'attributeMask&1u'),
  # CastItemCombatSpell's victim, its spell modifiers, and the no-damage branch per target
  ('item combat spells at any living Unit victim, a character too (a duel or PvP swing)', PLAYER,
   r'if \(!target \|\| !target->IsAlive\(\) \|\| target == this\)', r'playerMeleeItemCombatSpells\(source,target,offHand,true,players\)'),
  ('chance-on-hit spells: SPELLMOD_PROC_PER_MINUTE (GetPPMProcChance with the spell)', UNIT,
   r'modOwner->ApplySpellMod\(spellProto->Id, SPELLMOD_PROC_PER_MINUTE, PPM\)', r'ppmMods\.ppmMultiplier'),
  ('enchant combat spells: SPELLMOD_PROC_PER_MINUTE and SPELLMOD_CHANCE_OF_SUCCESS', PLAYER,
   r'ApplySpellMod\(pEnchant->spellid\[s\], SPELLMOD_CHANCE_OF_SUCCESS, chance\)', r'enchantChanceMods\.chanceMultiplier'),
  ('item combat spells: the no-damage branch at every unit of an enemy area', SPELL,
   r'ofc count only spells that HIT the target', r'spellItemCombatSpellsUnlessDone\(p,\*hit,\*d,players\)'),
 ],
 'pvpCombat': [
  ('honor on kill', PLAYER, r'bool Player::RewardHonor', r'honorPerAward|honorPoints'),
  ('honor kills counted per day', PLAYER, r'kills', r'honorKillDay'),
  ('PvP flag 5-minute timer', PUPD, r'UpdatePvPFlag', r'pvpEndMs'),
  ('contested: attacking a friendly NPC', UNIT, r'SetContestedPvP', r'contestedPvpMs'),
  ('duels', PLAYER, r'DuelComplete', r'duel'),
  ('FFA PvP areas', PUPD, r'FFA', r'localFfaPvpArea'),
  # a character's MELEE / RANGED class spells at a character (a duel, open-world PvP, a battleground)
  ('melee / ranged class spells at a character: MeleeSpellHitResult (miss, dodge, parry, deflect, full block)', UNIT,
   r'SpellMissInfo Unit::MeleeSpellHitResult', r'localRollHumanMeleeSpell\('),
  ('melee spell at a character: no dodge, parry or block from behind (PvP)', UNIT, r'Can`t dodge from behind in PvP',
   r'canDodge=!r\.noDodge&&front'),
  ('melee spell critical at a character: 100 % at a sitting victim', UNIT, r'100% critical chance against sitting target',
   r'!r\.ranged&&r\.victimSitting'),
  ('melee / ranged spell critical at a character: resilience and defense (SpellTakenCritChance)', UNIT,
   r'ApplyResilience\(this, &crit_chance, nullptr, false, CR_CRIT_TAKEN_MELEE\)', r'v\.incomingCritReductionPct-r\.critChanceReduction'),
  ('melee / ranged spell damage at a character: partial block (isSpellBlocked)', UNIT, r'bool Unit::isSpellBlocked',
   r'localHumanMeleeSpellBlocked\('),
  ('melee / ranged spell damage at a character: armor and resilience (CR_CRIT_TAKEN_MELEE / _RANGED)', UNIT,
   r'CR_CRIT_TAKEN_RANGED\);', r'humanResilienceBonus\(target,ranged\?1:0\)'),
  ('interrupt at a character: the school lockout (EffectInterruptCast)', SPELLFX, r'void Spell::EffectInterruptCast',
   r'g\.interruptHumanCast\('),
  ('combo points on a character victim (EffectAddComboPoints)', SPELLFX, r'void Spell::EffectAddComboPoints', r'g\.addHumanCombo\('),
  ('a melee control or snare at a character: PvP duration limit and diminishing returns', SPELL, r'ApplyDiminishingToDuration',
   r'g\.applyHumanControl\(p,\*human,\*d,talentedDuration,meleeOutcome'),
  ('bleeds at a character ignore armor (IsDamageReducedByArmor)', AURAFX, r'IsDamageReducedByArmor',
   r'localSpellMechanicMask\(\*d\)&\(1u<<15\)'),
  ('item combat spells from a melee / ranged spell at a character', SPELL, r'CastItemCombatSpell',
   r'spellItemCombatSpellsAtCharacter\('),
  ("a warrior's Overpower window from a character's dodge (REACTIVE_OVERPOWER)", UNIT, r'REACTIVE_OVERPOWER',
   r'humanAttackerReactive\('),
  ("an interrupt's triggered snare at a character (Shield Bash's Dazed, EffectTriggerSpell)", SPELLFX, r'void Spell::EffectTriggerSpell',
   r'd->interruptTriggerSpell&&!human->dead'),
  ("a weapon strike's percentage arms at a character (Blood Strike's diseases, Rend and Tear)", SPELLFX, r'void Spell::EffectWeaponDmg',
   r'g\.humanStrikeTotalPct\('),
  # stealth at characters, the death knight's diseases and their consumers at a character
  ('a stealthed character: CanDetectStealthOf by a character seer (30 yd cap, front arc, combat reach)', OBJECT,
   r'bool WorldObject::CanDetectStealthOf', r'humanStealthDetectedBy\('),
  ("a stealthed character: the seer's group sees it unless they duel (Player::IsAlwaysDetectableFor)", PLAYER,
   r'duel->Opponent == seer', r'!duelPair\(seer\.guid,target\.guid\)'),
  ('a stealthed character: no attack or targeted spell it cannot detect, unless in combat with it (IsValidAttackTarget)', UNIT,
   r'target->HasStealthAura\(\) && target->IsInCombat\(\) && IsInCombatWith\(target\)', r'humanAttackTargetVisible\('),
  ("Stealth / Prowl's proc charge at a character: a hostile aura that hit, damage or not (PROC_SPELL_TYPE_NO_DMG_HEAL)", SPELLMGR,
   r'spellTypeMask\[SPELL_AURA_MOD_STEALTH\]\s*=\s*PROC_SPELL_TYPE_DAMAGE \| PROC_SPELL_TYPE_NO_DMG_HEAL', r'breakStealth\(\*target\)'),
  ("a strike's triggered periodic child at a character (Blood Plague, Frost Fever's haste, Pounce Bleed)", SPELLFX,
   r'void Spell::EffectTriggerSpell', r'g\.applyHumanTriggeredPeriodic\('),
  ("Obliterate's disease consumption at a character", SPELLFX, r'GetDiseasesByCaster\(m_caster->GetGUID\(\), consumeDiseases\)',
   r'humanDiseasesByCaster\(target,p\.guid,consume\)'),
  ("Envenom's Deadly Poison doses on a character (TargetAuraState DEADLY_POISON)", SPELLFX, r'AURA_STATE_DEADLY_POISON|SPELLFAMILY_ROGUE',
   r'g\.humanDeadlyPoison\(\*human,p\.guid\)'),
  ("Death Strike's heal per disease on a character", 'src/server/scripts/Spells/spell_dk.cpp', r'class spell_dk_death_strike',
   r'g\.humanDiseasesByCaster\(\*human,p\.guid,false\)'),
  # the armor debuff, chain strikes, stalked marks, stealth's swing stop, a reflected trigger and worn-item procs at characters
  ("Devastate / Sunder Armor at a character: 58567's stacks of any caster on one slot, the stack bonus", SPELLFX,
   r'Devastate \(player ones\)', r'g\.applyHumanArmorDebuff\(p,\*human,\*sunder,players'),
  ("Heart Strike's chain from the caster jumps to characters (SearchChainTargets)", SPELL, r'SPELL_ATTR2_CHAIN_FROM_CASTER\) \? m_caster',
   r'chainHumans\[chainCount\]=bestHuman'),
  ("SPELL_AURA_MOD_STALKED of the seer's on a stealthed character (Unit::IsAlwaysDetectableFor)", UNIT,
   r'HasAuraTypeWithCaster\(SPELL_AURA_MOD_STALKED, seer->GetGUID\(\)\)', r'humanStalkedBy\(target,seer\.guid\)'),
  ("Hunter's Mark's RANGED_ATTACK_POWER_ATTACKER_BONUS at a character", UNIT, r'SPELL_AURA_RANGED_ATTACK_POWER_ATTACKER_BONUS',
   r'g\.humanRangedAttackerAp\(\*human\)'),
  ('a white swing stops when its target stealths beyond detection (UpdateVisibilityOf)', PUPD,
   r'void Player::UpdateVisibilityOf\(WorldObject\* target\)', r'\|\|!humanStealthDetectedBy\(source,target\)\)'),
  ("a reflected spell's launch effects at its caster (Icy Touch's Frost Fever, DoAllEffectOnLaunchTarget)", SPELL,
   r'targetInfo\.missCondition == SPELL_MISS_REFLECT && targetInfo\.reflectResult == SPELL_MISS_NONE',
   r'g\.applyHumanTriggeredPeriodic\(p,p,\*child,players,human->guid\)'),
  ("worn item procs of a dodge / parry HitMask on the holder's avoidance (CanSpellTriggerProcOnEvent)", SPELLMGR,
   r'eventInfo\.GetHitMask\(\) & hitMask', r'hitMaskRefuses\(\*d\)'),
  ("a worn item's taken melee proc from a character's swing (procVictim TAKEN_MELEE_AUTO_ATTACK)", UNIT,
   r'procVictim   = PROC_FLAG_TAKEN_MELEE_AUTO_ATTACK', r'PlayerMelee&&!event\.spell&&player\(event\.source,players\)'),
  # Auto Shot, the remaining chains and multi-target attacks, a jump's own procs, single-cast marks, spell_proc hit masks
  ('Auto Shot at a character: the autorepeat shot at the ranged timer (Unit::_UpdateAutoRepeatSpell)', UNIT,
   r'void Unit::_UpdateAutoRepeatSpell', r'g\.tickHumanAutoShot\('),
  ("Auto Shot at a character: the victim's RANGED_ATTACK_POWER_ATTACKER_BONUS (Hunter's Mark, MeleeDamageBonusDone)", UNIT,
   r'SPELL_AURA_RANGED_ATTACK_POWER_ATTACKER_BONUS', r'attackerAp=humanRangedAttackerAp\(target\)'),
  ('Auto Shot at a character: PROC_FLAG_TAKEN_RANGED_AUTO_ATTACK on the victim', SPELL, r'PROC_FLAG_TAKEN_RANGED_AUTO_ATTACK',
   r'd->rangedAutoProfile\?0x80u'),
  ("a next swing's chain from the caster jumps to characters (Cleave, Maul; SearchChainTargets)", SPELL,
   r'SPELL_ATTR2_CHAIN_FROM_CASTER\) \? m_caster', r'humanJumps=\(d->weaponStrike\|\|d->nextSwing\)&&g\.humanChainStrike'),
  ("a ranged chain from the target jumps to characters (Multi-Shot; SearchChainTargets, not bouncing far)", SPELL,
   r'bool isBouncingFar', r'humanJumps=g\.humanRangedChain\(\*d\)'),
  ('a ranged weapon spell at a character takes its ammunition, one per chain target (HandleLaunchPhase)', SPELL,
   r'void Spell::HandleLaunchPhase', r'\(n\|\|humanMelee\)&&d->clientSpell&&\(d->damage\|\|d->weaponStrike\)'),
  ("Glyph of Sunder Armor's jump sunders a character (spell_warr_glyph_of_sunder_armor)", 'src/server/scripts/Spells/spell_warrior.cpp',
   r'spell_warr_glyph_of_sunder_armor', r'g\.applyHumanArmorDebuff\(p,\*jumped,\*child,players\)'),
  ("a chain jump's character casts its own worn items' procs (HandleProcTriggerSpellAuraProc: the holder)", AURAFX,
   r'void AuraEffect::HandleProcTriggerSpellAuraProc', r'for\(auto\* jumped:drainJumped\)'),
  ("SPELL_ATTR5_LIMIT_N across creatures and characters (Unit::_AddAura's single-cast auras)", UNIT,
   r'IsSingleTargetWith\(aura\)', r'removeSingleTargetAuras\(p\.guid,d,&m,0\)'),
  ("spell_proc HitMask rows of worn item procs read from AzerothCore's table (CanSpellTriggerProcOnEvent)", SPELLMGR,
   r'procEntry\.HitMask', r'localSpellProcHitMask\(d\.id\)'),
  ("a blocked swing's PROC_HIT_BLOCK for a worn item's BLOCK HitMask (DamageInfo m_block)", UNIT,
   r'm_hitMask \|= PROC_HIT_BLOCK', r'playerItemBuffProc\(\*holder,0x8u,1,false,0,event\.source,0,false,localProcEventHitMask\(event\)\)'),
  ("the attacker's done procs of a DODGE / PARRY HitMask (DONE_HIT_PROC_FLAG_MASK)", SPELLMGR,
   r'DONE_HIT_PROC_FLAG_MASK', r'event\.kind==LocalCombatEventKind::SpellDamage\?0x10u:0x4u'),
  # crits told apart for hit masks, Auto Shot's done procs, the wand at a character, the chains from the target
  ("a hit's PROC_HIT_CRITICAL or PROC_HIT_NORMAL for a worn item's HitMask, not both (DamageInfo's hit mask)", UNIT,
   r'm_hitMask \|= PROC_HIT_CRITICAL', r'localItemProcHit\(outcome==LocalMeleeOutcome::Critical'),
  ("the TAKEN default hit mask NORMAL | CRITICAL, the DONE one with ABSORB (CanSpellTriggerProcOnEvent)", SPELLMGR,
   r'hitMask \|= PROC_HIT_NORMAL \| PROC_HIT_CRITICAL;', r'\(eventFlags&0x1AAAA8u\)\?0x3u:0x403u'),
  ("the attacker's done procs of a hit at a character (procAttacker with the hit mask)", UNIT, r'void Unit::ProcSkillsAndAuras',
   r'd->rangedAutoProfile\?0x40u:d->sourceDamageClass==2\?0x10u'),
  ("Auto Shot at a character: DONE_RANGED_AUTO_ATTACK at the cast phase", SPELL, r'PROC_SPELL_PHASE_CAST',
   r'playerItemBuffProc\(p,0x40u,1,true,d\.id,target\.guid\)'),
  ("Auto Shot at a character: ranged chance-on-hit spells with the melee timers reset (Unit::_UpdateAutoRepeatSpell)", UNIT,
   r'resetAttackTimer\(BASE_ATTACK\)', r'playerItemChanceOnHitProc\(p,target,false,players,true,true\)'),
  ("a wand's Shoot at a character: MagicSpellHitResult, interrupted by moving or a failed CheckCast", UNIT,
   r'cancel wand shoot', r'humanMagicHit\(p,target,shot\)'),
  ("Revenge's Improved Revenge jump reaches characters (SearchChainTargets from the target)", SPELL, r'void Spell::SearchChainTargets',
   r'g\.humanArmorTrigger\(\*d\)\|\|g\.humanRevengeChain\(\*d\)'),
  ("a bouncing chain's jumps to characters: no arc, within the jump radius of the last (Avenger's Shield, Hammer of the Righteous)", SPELL,
   r'bool isBouncingFar', r'humanChainJump\(chainCount,searchRadius,d->chainBounceFar'),
  ("a SCHOOL_DAMAGE jump at a character: its own EffectSchoolDMG (Revenge, Avenger's Shield, Hammer, Shadow Cleave)", SPELLFX,
   r'void Spell::EffectSchoolDMG', r'localSpellAmountWithBonus\(p,c,\*d,hammerAmount\('),
  ("Avenger's Shield's daze at each character it hits (DoSpellHitOnUnit per unit)", SPELL, r'SpellMissInfo Spell::DoSpellHitOnUnit',
   r'd->chainBounceFar&&d->snarePercent&&!jumped->dead'),
  ("a chain of ChainTarget above 1 at a character: CalculateAOEDamageReduction (MOD_AOE_DAMAGE_AVOIDANCE)", SPELL,
   r'CalculateAOEDamageReduction', r'd\.chainTargets>1\)if\(const float factor=playerAoeAvoidanceFactor'),
  ("Shadow Cleave: a next swing's SCHOOL_DAMAGE, not a weapon strike (EffectSchoolDMG)", SPELLFX, r'void Spell::EffectSchoolDMG',
   r'd->nextSwing&&!localSchoolNextSwing\(\*d\)'),
  ("the caster's glyph procs of a strike at a character (Glyph of Revenge, Blocking, Raptor Strike, Heroic Strike)", 'src/server/scripts/Spells/spell_warrior.cpp',
   r'spell_warr', r'ownGlyph\(58364,58363\)'),
  # areas, stat auras, missiles and magic chains at characters
  ("an area's characters: SelectImplicitAreaTargets with IsValidAttackTarget (Thunder Clap, Whirlwind, Arcane Explosion)", SPELL,
   r'void Spell::SelectImplicitAreaTargets', r'if\(g\.humanAreaProfile\(\*d\)\)for\(auto\* candidate:players\)'),
  ("an area's characters: each its own SpellHitResult (MagicSpellHitResult with reflection, MeleeSpellHitResult)", SPELL,
   r'targetInfo\.missCondition = m_originalCaster->SpellHitResult', r'areaHumanOutcomes\[i\]=d->sourceDamageClass==1\?g\.humanSpellHitOutcome'),
  ("an area's damage at a character: CalculateAOEDamageReduction (MOD_AOE_DAMAGE_AVOIDANCE)", SPELL,
   r'CalculateAOEDamageReduction', r'if\(area\)if\(const float factor=playerAoeAvoidanceFactor'),
  ("an area's 10-target cap counts its characters (m_UniqueTargetInfo)", SPELL, r'targetAmount > 10',
   r'const size_t areaUnits=chainCount\+areaHumanCount'),
  ("MaxAffectedTargets' random resize over creatures and characters (RandomResize)", SPELL, r'RandomResize',
   r'while\(chainCount\+areaHumanCount>d->maxAffectedTargets\)'),
  ("an area's weapon strike at a character: its own weapon roll (Whirlwind, Fan of Knives)", SPELLFX, r'void Spell::EffectWeaponDmg',
   r'own=areaWeapon\?areaHumanWeaponAmount\(target\):areaHumanAmount'),
  ("an area's auras at each character hit: snare, control with diminishing returns, stat auras (DoSpellHitOnUnit)", SPELL,
   r'SpellMissInfo Spell::DoSpellHitOnUnit', r'g\.applyHumanControl\(p,target,\*d,talentedDuration,outcome,players\)'),
  ("hostile stat auras at a character: attack power, haste, hit, armor, resistance, damage taken, casting speed", AURAFX,
   r'void AuraEffect::HandleModResistancePercent', r'fillHumanDebuff\(source,d,aura\)'),
  ("a character's stat aura against its exclusive-highest group-mates (IsHighestExclusiveAura)", UNIT,
   r'bool Unit::IsHighestExclusiveAura', r'if\(!humanHighestExclusive\(aura,d,\*target\)\)'),
  ("a missile at a character waits its travel time (TargetInfo::timeDelay, 5 yd at least)", SPELL, r'targetInfo\.timeDelay',
   r'humanMissiles\.push_back\(\{source\.guid,target\.guid'),
  ("a missile lands only on a living character still in the caster's world", SPELL, r'void Spell::DoAllEffectOnTarget',
   r'bool tickHumanMissiles\('),
  ("a magic hit's auras land with it at the character (Frostbolt's snare, Fireball's DoT)", SPELL, r'SpellMissInfo Spell::DoSpellHitOnUnit',
   r'landHumanMagicRiders\(\*source,\*target,\*d,hit\.duration,hit\.outcome,players,dealt\)'),
  ("a magic chain's bouncing jumps reach characters (Chain Lightning; SearchChainTargets isBouncingFar)", SPELL, r'bool isBouncingFar',
   r'if\(g\.humanMagicChain\(\*d\)\)if\(auto\* bestHuman=humanChainJump'),
  ("a magic chain from a character: each jump its own SpellHitResult and DamageMultiplier", SPELL, r'm_damageMultipliers\[i\] \*= multiplier\[i\]',
   r'damageHumanSpell\(p,\*jumped,\*d,jumpAmount,g\.humanSpellHitOutcome'),
  ("a persistent area aura's characters: DynObjAura::FillTargetMap with IsValidAttackTarget (Consecration, Death and Decay, Frost Trap)",
   AURAS, r'void DynObjAura::FillTargetMap', r'gnd\.insideHumans\.push_back\(p->guid\)'),
  ("a persistent area aura's tick at a character: CalculateAOEDamageReduction after the critical", AURAFX,
   r'SPELL_EFFECT_PERSISTENT_AREA_AURA \|\| // some persistent', r'if\(ground\)if\(const float factor=playerAoeAvoidanceFactor\(target\)'),
  ("Purge at a character: EffectDispel over its helpful auras (GetDispellableAuraList for an enemy caster)", SPELLFX,
   r'void Spell::EffectDispel', r'dispelHumanBuffs\(caster,target,d,players\)'),
  ("a dispel draw at a character's buff: the aura caster's SPELLMOD_RESIST_DISPEL_CHANCE (CalcDispelChance)", AURAS,
   r'SPELLMOD_RESIST_DISPEL_CHANCE', r'localTalentCastModifier\(\*owner,\*content,\*s,28,false\)'),
  ("Blade Flurry / Sweeping Strikes: the nearby unit may be a character (SelectNearbyNoTotemTarget)", 'src/server/scripts/Spells/spell_rogue.cpp',
   r'class spell_rog_blade_flurry', r'nearHumans\.push_back\(t\)'),
  ("a channel at a character: its trigger's child every amplitude (HandlePeriodicTriggerSpellAuraTick: Mind Flay, Arcane Missiles)", AURAFX,
   r'void AuraEffect::HandlePeriodicTriggerSpellAuraTick', r'g\.castHumanChannelChild\(\*owner,\*victim,\*child,t\.value'),
  ("a channel at a character ends when the character is gone, out of range or no longer attackable (UpdateChanneledTargetList)", SPELL,
   r'bool Spell::UpdateChanneledTargetList', r'bool holds=g\.humanCanAttack\(\*p,\*heldHuman,2\)'),
  ("Drain Life at a character: the leech heals the caster (HandlePeriodicHealthLeechAuraTick)", AURAFX,
   r'void AuraEffect::HandlePeriodicHealthLeechAuraTick', r'if\(leech&&effective\)if\(auto\* owner=player\(a\.caster,players\)'),
  ("a leech DoT outside a channel at a character heals its caster (Devouring Plague)", AURAFX,
   r'void AuraEffect::HandlePeriodicHealthLeechAuraTick', r'const bool leech=d->leechPermille&&!ground'),
  ("a DoT's stat aura at a character (Insect Swarm's MOD_HIT_CHANCE)", AURAFX, r'SPELL_AURA_MOD_HIT_CHANCE',
   r'humanDebuffFields\(d\)\)fillHumanDebuff\(source,d,aura\);'),
  # interrupts, taunts and threat alone, mixed controls, knock back areas and scripted area / DoT spells at characters
  ("an interrupt alone at a character (Counterspell, Mind Freeze, Wind Shear: EffectInterruptCast's school lockout)", SPELLFX,
   r'void Spell::EffectInterruptCast', r'if\(interrupt&&!holder->dead&&interruptHumanCast\(\*holder,d\)\)'),
  ("a taunt at a character: no threat list, the MOD_TAUNT aura held (EffectTaunt, HandleModTaunt)", SPELLFX,
   r'if \(!unitTarget->CanHaveThreatList\(\)\)', r'if\(aura&&\(reflectedAura\|\|lands\)&&humanControlRoom'),
  ("Hand of Reckoning's 67485 at a character whose victim is not the paladin (EffectTaunt)", SPELLFX,
   r'm_spellInfo->Id == 62124 && unitTarget->GetVictim\(\) != m_caster', r'holder->attackTarget!=source\.guid'),
  ("threat alone at a character: a spell hit of no effect (EffectThreat, Feint)", SPELLFX, r'void Spell::EffectThreat',
   r'e==63\|\|e==114\|\|e==125'),
  ("Mocking Blow at a character: its strike and the MOD_TAUNT aura (spell_warr_mocking_blow)", 'src/server/scripts/Spells/spell_warrior.cpp',
   r'class spell_warr_mocking_blow', r'd->tauntProfile==1\)g\.applyHumanControl\(p,\*human'),
  ("a rooting DoT at a character: MOD_ROOT and its PERIODIC_DAMAGE on one aura (Entangling Roots)", AURAFX,
   r'void AuraEffect::HandleAuraModRoot', r'if\(withPeriodic&&localHasPeriodicDamage\(d\)\)fillHumanPeriodic'),
  ("SPELL_ATTR5_LIMIT_N of a rooting DoT across characters (Unit::_AddAura's single-cast auras)", UNIT, r'IsSingleTargetWith\(aura\)',
   r'humanControlPeriodicProfile\(\*d\)\)&&d->sourceLimitN'),
  ("a health leech at a character heals the caster (Death Coil, EffectHealthLeech)", SPELLFX, r'void Spell::EffectHealthLeech',
   r'humanDirectLeech\(source,d,dealt,players\)'),
  ("a control beside a magic hit at a character (Death Coil's horror)", SPELL, r'SpellMissInfo Spell::DoSpellHitOnUnit',
   r'd\.snarePercent\|\|d\.controlProfile\|\|localHasCharacterDebuff\(d\)\)&&humanControlRoom'),
  ("Curse of Agony's ramp at a character (spell_warl_curse_of_agony)", 'src/server/scripts/Spells/spell_warlock.cpp',
   r'class spell_warl_curse_of_agony', r'localCurseOfAgonyTickAmount\(stacked,a\.humanTicks\)'),
  ("an area's knock back at a character: not a rooted one, its cast interrupted (EffectKnockBack)", SPELLFX,
   r'void Spell::EffectKnockBack', r'g\.humanKnockback\(p,\*areaHumans\[i\],\*d\)'),
  ("Holy Nova's linked party heal beside its hostile area at characters (spell_linked_spell)", SPELL, r'GetSpellLinked\(m_spellInfo->Id\)',
   r'd\.linkedCastSpell&&!humanLinkedPartyHeal\(d\)'),
  ("Shadowflame's triggered DoT at each character of the cone (spell_warl_shadowflame)", 'src/server/scripts/Spells/spell_warlock.cpp',
   r'class spell_warl_shadowflame', r'g\.applyHumanTriggeredPeriodic\(p,\*areaHumans\[i\],\*child,players\)'),
  ("Blood Boil at a character: the diseased amount, the runic power for a character alone hit (spell_dk_blood_boil)", 'src/server/scripts/Spells/spell_dk.cpp',
   r'class spell_dk_blood_boil', r'humanDiseased\(target\)\?areaHumanDiseasedAmount'),
  ("Incinerate at a character holding an Immolate (EffectSchoolDMG's warlock arm)", SPELLFX, r'Incinerate does more dmg',
   r'else if\(human&&d->incinerateProfile'),
  ("a finisher's control at a character by its combo points (Kidney Shot rank 1's longest duration)", AURAS, r'int32 Aura::CalcMaxDuration',
   r'd\.comboFinisher\?std::max\(d\.durationMs,d\.durationMaxMs\)'),
  # disarms, charges, scripted auras, channels and areas from an explicit character
  ("off-hand and ranged disarm at a character (MOD_DISARM_OFFHAND / _RANGED: Dismantle, Disarm, Psychic Horror's 64058)", AURAFX,
   r'case SPELL_AURA_MOD_DISARM_OFFHAND:', r'view\.disarmedOffHand=\(a\.disarmMask&2u\)!=0;view\.disarmedRanged=\(a\.disarmMask&4u\)!=0'),
  ("a disarmed hand holds no usable weapon for a spell's equipment (HasItemFitToSpellRequirements' GetUseableItemByPos)", PLAYER,
   r'bool Player::HasItemFitToSpellRequirements', r'if\(usable\(i\)&&fits\(i,false\)\)return true;'),
  ("a disarmed off hand swings nothing (Unit::haveOffhandWeapon)", UNIT, r'bool Unit::haveOffhandWeapon',
   r'\(!mh\|\|mh->inventoryType!=17\)&&!localPlayerDisarmedOffHand\(p\)'),
  ("a flat damage-taken debuff's charges spent by a character's hits (Hemorrhage, Aura::ConsumeProcCharges)", AURAS, r'void Aura::ConsumeProcCharges',
   r'playerDebuffChargesSpent\(target,takenFlag,schoolMask\);'),
  ("Mark of Blood on a character heals the victims of its hits (spell_dk_mark_of_blood)", 'src/server/scripts/Spells/spell_dk.cpp',
   r'class spell_dk_mark_of_blood', r'void humanMarkOfBloodProc\('),
  ("Shattering Throw's 64380 removes a character's immunity shields (spell_warr_shattering_throw)", 'src/server/scripts/Spells/spell_warrior.cpp',
   r'class spell_warr_shattering_throw', r'g\.humanRemoveMechanicAuras\(\*human,d->removeTargetMechanicMask\)'),
  ("Chains of Ice's slow decays on a character (spell_dk_chains_of_ice_aura)", 'src/server/scripts/Spells/spell_dk.cpp',
   r'class spell_dk_chains_of_ice_aura', r'a\.slowPercent=a\.slowPercent>a\.decayPct'),
  ("Haunt's damage from its caster and its heal at the removal on a character (spell_warl_haunt_aura, MOD_DAMAGE_FROM_CASTER)",
   'src/server/scripts/Spells/spell_warlock.cpp', r'class spell_warl_haunt_aura', r'if\(a\.removalHeal\)queueRemovalHeal\(a\.caster,a\.removalHeal\)'),
  ("MOD_DAMAGE_FROM_CASTER on a character's damage taken (Unit::SpellDamageBonusTaken)", UNIT, r'SPELL_AURA_MOD_DAMAGE_FROM_CASTER',
   r'uint32_t humanFromCasterTaken\('),
  ("Drain Soul at a character: x4 under 25 %, the tick's soul shard, the death item (spell_warl_drain_soul)", 'src/server/scripts/Spells/spell_warlock.cpp',
   r'class spell_warl_drain_soul', r'd->channelProfile==8\)if\(const auto\* owner=player\(a\.caster,players\)'),
  ("Chimera Shot refreshes a character's sting and answers it (spell_hun_chimera_shot)", 'src/server/scripts/Spells/spell_hunter.cpp',
   r'class spell_hun_chimera_shot', r'g\.humanChimeraShot\(p,\*human,players\)'),
  ("Psychic Horror's triggered disarm at the character the horror hit (EffectTriggerSpell)", SPELLFX, r'void Spell::EffectTriggerSpell',
   r'g\.humanControlTrigger\(p,\*human,\*d,meleeOutcome,players\)'),
  ("Hex at a character: MOD_PACIFY_SILENCE (HandleAuraModPacifyAndSilence)", AURAFX, r'void AuraEffect::HandleAuraModPacifyAndSilence',
   r'd->controlProfile==7&&!d->npcOnly&&a\.controlKind==5'),
  ("Intimidating Shout at a character: the cower at it, the fear around the warrior (spell_warr_intimidating_shout)",
   'src/server/scripts/Spells/spell_warrior.cpp', r'class spell_warr_intimidating_shout', r'void humanShout\('),
  ("Mind Sear's area around a character or creature reaches characters, never the channel target (spell_pri_mind_sear)",
   'src/server/scripts/Spells/spell_priest.cpp', r'class spell_pri_mind_sear', r'g\.castHumanAreaChild\(\*owner,\*child,victim->x,victim->y,victim->z,victim->guid,players\)'),
  ("Seed of Corruption on a character: its buffer, the 1 % rule and the detonation around it (spell_warl_seed_of_corruption_dummy)",
   'src/server/scripts/Spells/spell_warlock.cpp', r'class spell_warl_seed_of_corruption_dummy', r'aura\.seedRemaining=std::max\(1u,localSpellAmountWithBonus'),
  ("Improved Counterspell's silence at a character struck (HandleProcTriggerSpellAuraProc)", AURAFX, r'HandleProcTriggerSpellAuraProc',
   r'auto\* humanEnemy=castEnemy&&!enemy\?player'),
  # P4 the charm system: Mind Control between characters and CHARM_TYPE_CONVERT on creatures (local_character_charm.inc)
  ("Mind Control at a character: MOD_POSSESS -> Unit::SetCharmedBy(CHARM_TYPE_POSSESS) (HandleModPossess)", AURAFX,
   r'target->SetCharmedBy\(caster, CHARM_TYPE_POSSESS, aurApp\)', r'held=g\.possessCharacter\(p,\*human,\*d,talentedDuration,outcome,players\)'),
  ("Spell::CheckCast's possess arm at a character: charmed caster, a held charm, a charmed target, the level cap", SPELL,
   r'case SPELL_AURA_MOD_POSSESS:', r'std::string characterPossessFailure\('),
  ("SetCharmedBy: the target takes the charmer's faction, RemoveCharmedBy restores it (_oldFactionId)", UNIT,
   r'_oldFactionId = GetFaction\(\);', r'playerFactionOverrides\[e\.victim\]=e\.oldFaction'),
  ("SetCharmedBy: SetClientControl(target, false) - the possessed character neither moves nor acts on its own", UNIT,
   r'player->SetClientControl\(this, false\)', r'case 11:return 64;'),
  ("SetCharmedBy: the charmer's client moves the possessed character (SetClientControl(this, true))", UNIT,
   r'playerCharmer->SetClientControl\(this, true\)', r'bool movePossessedCharacter\('),
  ("CharmInfo::InitPossessCreateSpells of a character: the empty bar's COMMAND_ATTACK", 'src/server/game/Entities/Unit/CharmInfo.cpp',
   r'InitEmptyActionBar\(\);', r'bool possessedAttack\('),
  ("GetReactionTo: friendly to its charmer, GetAffectingPlayer for the rest", UNIT,
   r'if \(GetCharmerOrOwnerOrSelf\(\) == target->GetCharmerOrOwnerOrSelf\(\)\)', r'return e->charmer!=target\.guid&&humanCanAttack\(possessedView'),
  ("UpdateChanneledTargetList: the channel holds the possessed unit in range; its end ends the charm", SPELL,
   r'bool Spell::UpdateChanneledTargetList', r'const auto\* possessedHuman=!n&&!heldHuman&&d->channelProfile==20'),
  ("AOE_CHARM: SetCharmedBy(CHARM_TYPE_CONVERT) - the creature on the charmer's side, REACT_DEFENSIVE, no pet bar (HandleCharmConvert)", AURAFX,
   r'target->SetCharmedBy\(caster, CHARM_TYPE_CONVERT, aurApp\)', r'if\(d\.charmConvert\)\{summon\.kind=LocalPetKind::Guardian'),
  ("RemoveCharmedBy: the creature attacks its charmer unless the charmer is friendly to it", UNIT,
   r'charmer->IsAlive\(\) && !charmer->IsFriendlyTo\(creature\)', r'\(!canAttackFn\|\|canAttackFn\(\*owner,\*n\)\)'),
  ("spell_item_mind_amplify_dish: no effect on an elite, 5 % backfire, 30 % Mental Battle / Dullard, else the charm",
   'src/server/scripts/Spells/spell_item.cpp', r'class spell_item_mind_amplify_dish', r'const bool protectedRank=localNpcRank\(n->entry\)>0;'),
 ],
}

TABLES = [
 ('spell_threat', 'local_spell_threat_generated.inc'),
 ('spell_group', 'local_spell_groups_generated.inc'),
 ('spell_group_stack_rules', 'local_spell_group_stack_rules_generated.inc'),
 ('spell_bonus_data', 'local_spell_bonus_generated.inc'),
 ('spell_ranks', 'local_spell_ranks_generated.inc'),
]


def our_corpus():
    text = []
    for d in ('include/game', 'src/game'):
        for p in sorted((ROOT / d).rglob('*')):
            if p.suffix in ('.hpp', '.cpp', '.inc', '.h') and p.is_file():
                text.append(p.read_text(errors='replace'))
    return '\n'.join(text)


def code_corpus():
    """4.1896 the runtime's code alone: include/game and src/game without comments, string literals or generated tables."""
    text = []
    for d in ('include/game', 'src/game'):
        for p in sorted((ROOT / d).rglob('*')):
            if p.suffix in ('.hpp', '.cpp', '.inc', '.h') and p.is_file() and 'generated' not in p.name:
                t = p.read_text(errors='replace')
                t = re.sub(r'/\*.*?\*/', ' ', t, flags=re.S)
                t = re.sub(r'//[^\n]*', '', t)
                t = re.sub(r'"(?:\\.|[^"\\\n])*"', '""', t)
                text.append(t)
    return '\n'.join(text)


def sql_rows(sql):
    return len(re.findall(r'^\(|\),\(', sql.read_text(errors='replace'), re.M)) if sql.exists() else 0


def inc_rows(p):
    return sum(1 for l in p.read_text(errors='replace').splitlines() if l[:1] in '{0123456789') if p.exists() else 0


def item_combat_spells(a):
    """Player::CastItemCombatSpell's worn-item spells against what the runtime casts.

    The item_template rows of ITEM_SPELLTRIGGER_CHANCE_ON_HIT (from the pinned world archive, which carries AzerothCore's
    item_template) and of ITEM_SPELLTRIGGER_ON_EQUIP whose spell is a PROC_TRIGGER_SPELL aura (Spell.dbc). A row counts
    as carried when the runtime holds its spell as a castable, supported definition: the client spell audit's
    `chanceOnHit` and `itemAudit` (tools/local_realm/run_client_spell_audit.sh <dbc> <out.json>). Without an audit
    file the class reports the shipped rows and counts nothing as carried.
    """
    import sys
    sys.path.insert(0, str(ROOT / 'tools/local_realm'))
    from generate_item_use_spells import item_rows
    import generate_item_enchant_spells as enchant
    items = list(item_rows(ROOT / 'tools/local_realm/world_source_sql.tar.gz'))
    on_hit = sum(1 for r in items for k in range(1, 6) if r.get(f'spelltrigger_{k}') == 2 and r.get(f'spellid_{k}', 0) > 0)
    equip_proc = 0
    shipped_equip = []
    if a.dbc:
        spells = enchant.dbc(a.dbc, 'Spell')
        for r in items:
            for k in range(1, 6):
                s = r.get(f'spellid_{k}', 0)
                q = spells.get(s) if s > 0 and r.get(f'spelltrigger_{k}') == 1 else None
                if q and any(q[71 + j] == 6 and q[95 + j] == 42 and q[86 + j] == 1 for j in range(3)):
                    equip_proc += 1
        text = (ROOT / 'include/game/local_item_equip_spells_generated.inc').read_text()
        block = text.split('#ifdef LOCAL_ITEM_EQUIP_PROCS', 1)[1].split('#endif', 1)[0]
        shipped_equip = [(int(m.group(1)), int(m.group(2))) for m in re.finditer(r'^\{(\d+)u,(\d+)u,', block, re.M) if int(m.group(1)) < 0x80000000]
    held_on_hit = held_equip = 0
    audit = None
    if a.spell_audit and a.spell_audit.exists():
        audit = json.loads(a.spell_audit.read_text())
        held_on_hit = int(audit.get('chanceOnHit', {}).get('itemRowsHeld', 0))
        refused = {row['spellId'] for row in audit.get('itemAudit', [])}
        held_equip = sum(1 for _, s in shipped_equip if s not in refused)
    return {'carried': held_on_hit + held_equip, 'total': on_hit + equip_proc,
            'chanceOnHit': {'azerothcoreRows': on_hit, 'heldRows': held_on_hit,
                            'auditSpells': audit.get('chanceOnHit') if audit else None},
            'equipProcs': {'azerothcoreRows': equip_proc, 'shippedRows': len(shipped_equip), 'heldRows': held_equip},
            'measuredWithSpellAudit': bool(audit)}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--azerothcore', type=Path, required=True)
    ap.add_argument('--dbc', type=Path)
    ap.add_argument('--spell-audit', type=Path)
    ap.add_argument('--report', type=Path, default=DOCS / 'COMBAT_RULES_CENSUS_REPORT.json')
    a = ap.parse_args()
    corpus = our_corpus()
    cache = {}
    classes = {}
    for cls, rules in RULES.items():
        out = []
        for name, acf, acre, ourre in rules:
            if acf not in cache:
                f = a.azerothcore / acf
                cache[acf] = f.read_text(errors='replace') if f.exists() else ''
            inac = bool(re.search(acre, cache[acf]))
            m = re.search(ourre.replace("(?i)", ""), corpus, re.I)
            out.append({'rule': name, 'azerothcore': acf, 'inAzerothCore': inac, 'carried': bool(inac and m),
                        'evidence': ' '.join(corpus[max(0, m.start() - 40):m.end() + 40].split()) if m else None})
        real = [r for r in out if r['inAzerothCore']]
        classes[cls] = {'carried': sum(r['carried'] for r in real), 'total': len(real), 'rules': out}
    # 4.1896 the branch depth of every rule class (BRANCHES): the class's share is its carried branches over the
    # AzerothCore branches; the presence check above stays in the report as `presence`.
    code = code_corpus()
    for cls, rows in BRANCHES.items():
        out = []
        for name, acf, acre, ourre in rows:
            if acf not in cache:
                f = a.azerothcore / acf
                cache[acf] = f.read_text(errors='replace') if f.exists() else ''
            inac = bool(re.search(acre, cache[acf]))
            m = re.search(ourre, code)
            out.append({'branch': name, 'azerothcore': acf, 'inAzerothCore': inac, 'carried': bool(inac and m),
                        'evidence': ' '.join(code[max(0, m.start() - 40):m.end() + 40].split()) if m else None})
        real = [r for r in out if r['inAzerothCore']]
        presence = classes.get(cls, {'carried': 0, 'total': 0, 'rules': []})
        classes[cls] = {'carried': sum(r['carried'] for r in real), 'total': len(real), 'branches': out,
                        'presence': {'carried': presence['carried'], 'total': presence['total'], 'rules': presence['rules']}}
    tbl = []
    for t, inc in TABLES:
        tbl.append({'table': t, 'azerothcore': sql_rows(PinnedWorld(a.azerothcore) / (t + '.sql')),
                    'shipped': inc_rows(ROOT / 'include/game' / inc)})
    classes['referenceTables'] = {'carried': sum(min(x['shipped'], x['azerothcore']) for x in tbl),
                                  'total': sum(x['azerothcore'] for x in tbl), 'tables': tbl}
    classes['itemCombatSpells'] = item_combat_spells(a)
    shares = {k: round(100 * v['carried'] / v['total'], 2) if v['total'] else 0.0 for k, v in classes.items()}
    share = round(sum(shares.values()) / len(shares), 2)
    rep = {'azerothcore': '4e80596', 'method': 'plain mean of class shares; a rule class counts its AzerothCore branches whose '
           'implementation pattern matches in the comment-stripped runtime code (4.1896; the older presence check is kept as '
           '`presence`); the reference tables count rows; the item combat spells count rows the runtime casts',
           'classes': classes, 'shares': shares, 'share': share}
    a.report.write_text(json.dumps(rep, indent=1) + '\n')
    print(json.dumps({k: [classes[k]['carried'], classes[k]['total'], shares[k]] for k in classes}), 'share', share)
    for k, v in classes.items():
        for r in v.get('branches', []):
            if not r['carried']:
                print('MISS' if r['inAzerothCore'] else 'NOT-IN-AC', k, '|', r['branch'])


if __name__ == '__main__':
    main()
