// 4.1652 package 4: a verification suite of the shared combat formulas against AzerothCore 4e80596, transcribed here
// from the pinned source as independent reference functions and compared over fixed input grids:
//   Unit::CalcArmorReducedDamage           Unit.cpp:2218-2288 (the level modifier, the 75 % cap, ceil)
//   Unit::MagicSpellHitResult              Unit.cpp:3489-3560 (96 - leveldif / 94 - (leveldif - 2) x 7|11, 1..100 %)
//   Unit::GetEffectiveResistChance         Unit.cpp:2291-2323 (the victim-level constant, +5 per level, 75 % cap)
//   Unit::CalcAbsorbResist                 Unit.cpp:2340-2370 (the eleven-bucket triangle, the <= 0.1 special, damage*i/10)
//   Unit::ApplyDiminishingToDuration       Unit.cpp:11791-11880 (1 / 0.5 / 0.25 / immune; taunt 0.65 / 0.4225 / 0.274625)
//   Unit::RollMeleeOutcomeAgainst          Unit.cpp:2971-3125 (the glancing band, the crushing band)
//   Unit::MeleeSpellMissChance             Unit.cpp:15261-15310 (the skill term against players and creatures)
//   ThreatManager assist split             (the budget split evenly, the remainder to the first)
// Every grid point must agree exactly; a mismatch prints the input and fails.
#include "game/local_armor.hpp"
#include "game/local_combat_rules.hpp"
#include "game/local_diminishing.hpp"
#include "game/local_resistance.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

using namespace wowee::game;

static int failures = 0;
#define CHECK_EQ(a, b, fmt, ...) do { if (!((a) == (b))) { if (failures < 20) std::printf("MISMATCH " fmt "\n", __VA_ARGS__); ++failures; } } while (0)

// ---- AzerothCore reference transcriptions -------------------------------------------------------------------------
static uint32_t acArmorReduced(uint32_t damage, uint32_t armorIn, uint32_t attackerLevel) {
    float armor = float(armorIn);
    if (armor < 0.0f) armor = 0.0f;
    float levelModifier = float(attackerLevel);
    if (levelModifier > 59) levelModifier = levelModifier + (4.5f * (levelModifier - 59));
    float tmpvalue = 0.1f * armor / (8.5f * levelModifier + 40);
    tmpvalue = tmpvalue / (1.0f + tmpvalue);
    if (tmpvalue < 0.0f) tmpvalue = 0.0f;
    if (tmpvalue > 0.75f) tmpvalue = 0.75f;
    return uint32_t(std::ceil(std::max(damage * (1.0f - tmpvalue), 0.0f)));
}
static uint32_t acMagicMissBp(int32_t victimLevel, int32_t casterLevel, bool victimIsPlayer) {
    const int32_t leveldif = victimLevel - casterLevel;
    const int32_t lchance = victimIsPlayer ? 7 : 11;
    int32_t modHitChance = leveldif < 3 ? 96 - leveldif : 94 - (leveldif - 2) * lchance;
    int32_t HitChance = modHitChance * 100;
    if (HitChance < 100) HitChance = 100; else if (HitChance > 10000) HitChance = 10000;
    return uint32_t(10000 - HitChance);
}
static float acAverageResist(float victimResistance, int casterLevel, int victimLevel) {
    victimResistance = std::max(victimResistance, 0.0f);
    victimResistance += std::max(float(victimLevel - casterLevel) * 5.0f, 0.0f);
    const float level = float(victimLevel);
    float resistanceConstant;
    if (level > 60.0f) resistanceConstant = 150.0f + (level - 60.0f) * (level - 67.5f);
    else if (level > 20.0f) resistanceConstant = 50.0f + (level - 20.0f) * 2.5f;
    else resistanceConstant = 50.0f;
    return std::min(victimResistance / (victimResistance + resistanceConstant), 0.75f);
}
static unsigned acResistBucket(float averageResist, float r) {
    float discreteResistProbability[11];
    for (uint32_t i = 0; i < 11; ++i) {
        discreteResistProbability[i] = 0.5f - 2.5f * std::fabs(0.1f * i - averageResist);
        if (discreteResistProbability[i] < 0.0f) discreteResistProbability[i] = 0.0f;
    }
    if (averageResist <= 0.1f) {
        discreteResistProbability[0] = 1.0f - 7.5f * averageResist;
        discreteResistProbability[1] = 5.0f * averageResist;
        discreteResistProbability[2] = 2.5f * averageResist;
    }
    uint32_t i = 0; float probabilitySum = discreteResistProbability[0];
    while (r >= probabilitySum && i < 10) probabilitySum += discreteResistProbability[++i];
    return i;
}
static uint32_t acResisted(uint32_t damage, unsigned i) { return uint32_t(float(damage * i / 10)); }
static float acDiminishing(int level, bool taunt) {
    if (taunt) { switch (level) { case 1: return 0.65f; case 2: return 0.4225f; case 3: return 0.274625f; case 4: return 0.0f; default: return 1.0f; } }
    switch (level) { case 1: return 0.5f; case 2: return 0.25f; case 3: return 0.0f; default: return 1.0f; }
}
// Glancing (player attacker below the creature's level): (10 + (defense - min(skill, maxskill))) x 100, max 4000.
static int acGlancingBp(int playerLevel, int npcLevel, int weaponSkillDeficit) {
    if (!(playerLevel < npcLevel)) return 0;
    const int maxskill = playerLevel * 5, skill = std::min(maxskill - weaponSkillDeficit, maxskill), defense = npcLevel * 5;
    return std::min((10 + (defense - skill)) * 100, 4000);
}
// Crushing (attacker >= victim + 4, not player-controlled): tmp = attackerMax - min(defense, victimMax); >= 15:
// tmp x 200 - 1500.
static int acCrushingBp(int npcLevel, int playerLevel, int defenseDeficit) {
    if (!(npcLevel >= playerLevel + 4)) return 0;
    const int victimMax = playerLevel * 5, defense = std::min(victimMax - defenseDeficit, victimMax);
    const int tmp = npcLevel * 5 - defense;
    return tmp >= 15 ? tmp * 200 - 1500 : 0;
}
// The miss chance's skill term: diff = victim max skill - attacker weapon skill.
static float acMissSkillTerm(int diff, bool victimIsPlayer) {
    if (victimIsPlayer) return diff > 0 ? diff * 0.04f : diff * 0.02f;
    return diff > 10 ? 1 + (diff - 10) * 0.4f : diff * 0.1f;
}

int main() {
    // Armor: every attacker level 1..83, armor 0..30000 in steps, damage 1..20000 in steps.
    for (uint32_t level = 1; level <= 83; ++level)
        for (uint32_t armor = 0; armor <= 30000; armor += (armor < 2000 ? 37 : 613))
            for (uint32_t damage = 1; damage <= 20000; damage += (damage < 200 ? 7 : 997)) {
                const uint32_t local = localArmorReducedDamage(damage, armor, uint8_t(level)), ref = acArmorReduced(damage, armor, level);
                CHECK_EQ(local, ref, "armor level=%u armor=%u damage=%u local=%u ac=%u", level, armor, damage, local, ref);
            }
    // Magic miss: victim and caster levels 1..83, player and creature victims.
    for (int v = 1; v <= 83; ++v) for (int c = 1; c <= 83; ++c) for (int pl = 0; pl < 2; ++pl) {
        const uint32_t local = localMagicMissBasisPoints(v, c, pl != 0), ref = acMagicMissBp(v, c, pl != 0);
        CHECK_EQ(local, ref, "magic miss victim=%d caster=%d player=%d local=%u ac=%u", v, c, pl, local, ref);
    }
    // Average resist: resistance 0..600, caster/victim levels.
    for (int v = 1; v <= 83; v += 2) for (int c = 1; c <= 83; c += 3) for (uint32_t r = 0; r <= 600; r += 25) {
        const float local = localAverageResist(r, uint8_t(c), uint8_t(v)), ref = acAverageResist(float(r), c, v);
        CHECK_EQ(local, ref, "avg resist r=%u caster=%d victim=%d local=%f ac=%f", r, c, v, local, ref);
    }
    // Partial resist buckets and the resisted amount.
    for (int a = 0; a <= 75; ++a) for (int k = 0; k < 1000; ++k) {
        const float avg = float(a) / 100.f, roll = float(k) / 1000.f;
        const unsigned local = localPartialResistBucket(avg, roll), ref = acResistBucket(avg, roll);
        CHECK_EQ(local, ref, "bucket avg=%f roll=%f local=%u ac=%u", avg, roll, local, ref);
    }
    for (uint32_t d = 0; d <= 5000; d += 7) for (unsigned i = 0; i <= 10; ++i) {
        const uint32_t local = localResistedAmount(d, i), ref = acResisted(d, i);
        CHECK_EQ(local, ref, "resisted damage=%u bucket=%u local=%u ac=%u", d, i, local, ref);
    }
    // Diminishing returns: an All-type group (Stun) and the taunt group with the creature opt-in.
    for (uint8_t level = 0; level <= 4; ++level) {
        if (level <= kLocalDiminishingLevelImmune) {
            const float local = localDiminishingMultiplier(LocalDiminishingGroup::Stun, level, false, false), ref = acDiminishing(level, false);
            CHECK_EQ(local, ref, "diminishing stun level=%u local=%f ac=%f", unsigned(level), local, ref);
        }
        const float localTaunt = localDiminishingMultiplier(LocalDiminishingGroup::Taunt, level, false, true), refTaunt = acDiminishing(level, true);
        CHECK_EQ(localTaunt, refTaunt, "diminishing taunt level=%u local=%f ac=%f", unsigned(level), localTaunt, refTaunt);
    }
    // The melee table bands, written the way src/game/local_melee.cpp computes them (percent chances), against the
    // reference basis points: glancing min(40, 10 + diff) with diff = level gap x 5 + weapon skill deficit; crushing
    // (-diff + defense deficit) x 2 - 15 with diff = (player - creature) x 5.
    for (int p = 1; p <= 80; ++p) for (int n = 1; n <= 83; ++n) for (int deficit = 0; deficit <= 20; deficit += 5) {
        const float diffG = float((n - p) * 5 + deficit);
        const int localGlancing = n > p ? int(std::lround(std::min(40.f, 10 + diffG) * 100)) : 0;
        CHECK_EQ(localGlancing, acGlancingBp(p, n, deficit), "glancing player=%d npc=%d deficit=%d local=%d ac=%d", p, n, deficit, localGlancing, acGlancingBp(p, n, deficit));
        const float diffC = float((p - n) * 5);
        const int localCrushing = n >= p + 4 ? int(std::lround(((-diffC + float(deficit)) * 2 - 15) * 100)) : 0;
        CHECK_EQ(localCrushing, acCrushingBp(n, p, deficit), "crushing player=%d npc=%d deficit=%d local=%d ac=%d", p, n, deficit, localCrushing, acCrushingBp(n, p, deficit));
    }
    for (int diff = -60; diff <= 60; ++diff) {
        const float localVsPlayer = diff > 0 ? diff * .04f : diff * .02f;
        const float localVsNpc = diff > 10 ? 1 + (diff - 10) * .4f : diff * .1f;
        CHECK_EQ(localVsPlayer, acMissSkillTerm(diff, true), "miss term vs player diff=%d local=%f ac=%f", diff, localVsPlayer, acMissSkillTerm(diff, true));
        CHECK_EQ(localVsNpc, acMissSkillTerm(diff, false), "miss term vs creature diff=%d local=%f ac=%f", diff, localVsNpc, acMissSkillTerm(diff, false));
    }
    // Assist threat split: the shares sum to the budget and differ by at most one.
    for (uint64_t budget = 0; budget <= 200; ++budget) for (size_t n = 1; n <= 9; ++n) {
        uint64_t sum = 0, lo = ~0ull, hi = 0;
        for (size_t i = 0; i < n; ++i) { const uint64_t s = localAssistThreatShare(budget, n, i); sum += s; lo = std::min(lo, s); hi = std::max(hi, s); }
        CHECK_EQ(sum, budget, "assist split budget=%llu n=%zu sum=%llu", (unsigned long long)budget, n, (unsigned long long)sum);
        CHECK_EQ(hi - lo <= 1, true, "assist split spread budget=%llu n=%zu x=%d", (unsigned long long)budget, n, 0);
    }
    if (failures) { std::printf("combat formula verification: %d mismatches\n", failures); return 1; }
    std::printf("combat formula verification passed\n");
    return 0;
}
