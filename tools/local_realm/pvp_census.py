#!/usr/bin/env python3
"""Package 18 (PvP and bots) measured against AzerothCore 4e80596 and, for bots, the repository's own specification.

Each class lists rules. A rule counts as carried only when (1) its reference evidence matches - an AzerothCore source
file for the PvP classes, or the repository's bot specification (the contract comments in include/game/local_bots.hpp
and the bot lifecycle test) for the bots class, which has no AzerothCore counterpart - and (2) its implementation
evidence matches in this repository's authoritative game code: the local realm (include/game and src/game files named
local_* or lan_*; for bots only src/game, so the specification header cannot count as its own implementation). Client
packet handlers and UI code do not count; they belong to packages 20 and 19. The package share is the plain mean of
the class shares.

Usage: pvp_census.py --azerothcore <ac checkout> [--report tools/tests/fixtures/PVP_CENSUS_REPORT.json]
"""
import argparse, json, re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DOCS = ROOT / 'tools/tests/fixtures'
G = 'src/server/game/'
BGZ = G + 'Battlegrounds/Zones/Battleground'
WS, AB, AV, EY, SA, IC = (BGZ + z + '.cpp' for z in ('WS', 'AB', 'AV', 'EY', 'SA', 'IC'))
ABH, EYH = BGZ + 'AB.h', BGZ + 'EY.h'
BG = G + 'Battlegrounds/Battleground.cpp'
BGMGR = G + 'Battlegrounds/BattlegroundMgr.cpp'
BGQ = G + 'Battlegrounds/BattlegroundQueue.cpp'
ARENA = G + 'Battlegrounds/Arena.cpp'
ATEAM = G + 'Battlegrounds/ArenaTeam.cpp'
ATEAMH = G + 'Battlegrounds/ArenaTeam.h'
ASEASON = G + 'Battlegrounds/ArenaSeason/ArenaSeasonRewardsDistributor.cpp'
NA_, BE_, RL_, DS_, RV_ = (BGZ + z + '.cpp' for z in ('NA', 'BE', 'RL', 'DS', 'RV'))
OP = 'src/server/scripts/OutdoorPvP/OutdoorPvP'
OPMGR = G + 'OutdoorPvP/OutdoorPvP.cpp'
PLAYER = G + 'Entities/Player/Player.cpp'
PUPD = G + 'Entities/Player/PlayerUpdates.cpp'
UNIT = G + 'Entities/Unit/Unit.cpp'
SPELLMGR = G + 'Spells/SpellMgr.cpp'
DUEL = G + 'Handlers/DuelHandler.cpp'
WG = G + 'Battlefield/Zones/BattlefieldWG.cpp'
WGH = G + 'Battlefield/Zones/BattlefieldWG.h'
SPEC = 'repo:include/game/local_bots.hpp'
BOTTEST = 'repo:tools/tests/local_auction_lifecycle_test.cpp'

# class -> [(rule, reference file, reference regex, implementation regex)]
RULES = {
 'battlegrounds': [
  ('Warsong Gulch: flag capture, three captures win', WS, r'EventPlayerCapturedFlag', r'kLocalWsgMaxCaptures'),
  ('Warsong Gulch: Focused and Brutal Assault on long carries', WS, r'FOCUSED_ASSAULT', r'kLocalWsgBrutalAssaultSpell'),
  ('Arathi Basin: five nodes, 1600 resources win', ABH, r'1600', r'kLocalAbMaxTeamScore\s*=\s*1600'),
  ('Arathi Basin: node capture after 60 s', ABH, r'60000|CAPTURING_TIME', r'kLocalAbNodeCaptureMs'),
  ('Alterac Valley: reinforcements drained by kills, towers and captains', AV, r'reinforcements', r'kLocalAvInitialReinforcements'),
  ('Alterac Valley: tower, captain and general events', AV, r'KILL_BOSS', r'kLocalAvKillBoss'),
  ('Eye of the Storm: tower points tick, 1600 win', EYH, r'1600|MAX_TEAM_SCORE', r'kLocalEyMaxTeamScore'),
  ('Eye of the Storm: Netherstorm flag capture', EY, r'EventPlayerCapturedFlag', r'kLocalEyFlagSpell'),
  ('Strand of the Ancients: two timed rounds', SA, r'ROUND', r'kLocalSaRoundMs'),
  ('Strand of the Ancients: demolishers, seaforium and gates', SA, r'DEMOLISHER', r'kLocalSaDemolisherEntry'),
  ('Isle of Conquest: gates, keep bosses and workshop vehicles', IC, r'GATE', r'kLocalIcWorkshopVehicles'),
  ('Isle of Conquest: refinery and quarry resources', IC, r'REFINERY', r'kLocalIcOilRefinerySpell'),
  ('random battleground and first daily win', BGMGR, r'BATTLEGROUND_RB', r'randomBgWinDay'),
  ('battleground queue and leave', BGQ, r'BattlegroundQueue::', r'leaveBattlegroundQueue'),
  ('spirit guide resurrection waves', BG, r'RESURRECTION_INTERVAL|m_ReviveQueue', r'bgResurrectionWaves'),
  ('deserter debuff for leaving', BG, r'DESERTER', r'kLocalDeserterSpell'),
  ('bonus honor (GetBonusHonorFromKill)', BG, r'GetBonusHonorFromKill', r'localWsgBonusHonor'),
  ('preparation buff before the gates open', BG, r'SPELL_PREPARATION|SPELL_ARENA_PREPARATION', r'kLocalPvpPreparationSpellIds'),
  ('inactive (AFK) players earn no honor', PLAYER, r'Inactive', r'afkInactiveMs'),
 ],
 'arenas': [
  ('Nagrand Arena', NA_, r'BattlegroundNA', r'kLocalArenaNagrand'),
  ("Blade's Edge Arena", BE_, r'BattlegroundBE', r'kLocalArenaBladesEdge'),
  ('Ruins of Lordaeron', RL_, r'BattlegroundRL', r'kLocalArenaRuinsOfLordaeron'),
  ('Dalaran Sewers', DS_, r'BattlegroundDS', r'kLocalArenaDalaranSewers'),
  ('Ring of Valor', RV_, r'BattlegroundRV', r'kLocalArenaRingOfValor'),
  ('team and personal rating change (GetRatingMod)', ATEAM, r'GetRatingMod', r'localArenaRatingChange'),
  ('matchmaker rating', ATEAM, r'MatchmakerRating', r'LocalArenaMmrPolicy'),
  ('arena teams of 2, 3 and 5', ATEAMH, r'ARENA_TEAM_5v5|ARENA_TYPE_5v5', r'kLocalArenaTeamMaxMembers'),
  ('weekly arena points from rating', ATEAM, r'GetPoints', r'localArenaPointsForRating'),
  ('points need ten team games and 30 % participation', ATEAM, r'WeekGames', r'localArenaPointsEligible'),
  ('season games and wins', ATEAM, r'SeasonGames', r'seasonGames'),
  ('Shadow Sight buff objects (184663/184664)', BGZ + 'NA.h', r'BG_NA_OBJECT_TYPE_BUFF_1\s*=\s*184663', r'kLocalArenaShadowSightSpell'),
  ('season end rewards to the top teams', ASEASON, r'DistributeRewards', r'localArenaSeasonReward|LocalArenaSeasonReward'),
 ],
 'outdoorPvP': [
  ('Hellfire Peninsula towers', OP + 'HP.cpp', r'OutdoorPvPHP', r'kLocalHpCapturePoints'),
  ('Halaa (Nagrand)', OP + 'NA.cpp', r'OutdoorPvPNA', r'kLocalNaCapturePoint'),
  ('Terokkar spirit towers', OP + 'TF.cpp', r'OutdoorPvPTF', r'kLocalTfCapturePoints'),
  ('Zangarmarsh beacons and battle standard', OP + 'ZM.cpp', r'OutdoorPvPZM', r'kLocalZmCapturePoints'),
  ('Silithus silithyst turn-ins', OP + 'SI.cpp', r'OutdoorPvPSI', r'kLocalSiCenarionFavor'),
  ('Eastern Plaguelands towers', OP + 'EP.cpp', r'OutdoorPvPEP', r'kLocalEpCapturePoints'),
  ('Grizzly Hills Venture Bay', OP + 'GH.cpp', r'OutdoorPvPGH', r'kLocalGhCapturePoints'),
  ('capture point slider', OPMGR, r'OPvPCapturePoint::Update', r'LocalOpvpCapturePoint'),
 ],
 'honorAndDiminishing': [
  ('honorable kill honor by level (hk_honor_at_level)', PLAYER, r'hk_honor_at_level_f', r'1\.55f\*float\(victim\.level-grey\)'),
  ('grey victims give no honor (GetGrayLevel)', PLAYER, r'k_grey', r'victim\.level<=grey'),
  ('honor shared by the group within range', PLAYER, r'groupsize', r'group\.size\(\)>1\)honor/='),
  ('no credit from victims under SPELL_AURA_NO_PVP_CREDIT', PLAYER, r'HasNoPVPCreditAura', r'spellId==15007\|\|a\.spellId==2479'),
  ('today and lifetime honorable kills', PLAYER, r'PLAYER_FIELD_LIFETIME_HONORABLE_KILLS', r'todayHonorableKills'),
  ('honor point cap 75000', PLAYER, r'CONFIG_MAX_HONOR_POINTS', r'kLocalHonorPointsCap\s*=\s*75000'),
  ('no honor in arenas', PLAYER, r'do not reward honor in arenas', r'none in an arena'),
  ('diminishing returns groups', SPELLMGR, r'GetDiminishingReturnsGroupForSpell', r'localDiminishingGroupForSpell'),
  ('diminishing returns levels', UNIT, r'ApplyDiminishingToDuration', r'localDiminishingMultiplier'),
  ('PvP diminished durations capped at 10 s', SPELLMGR, r'GetDiminishingReturnsLimitDuration', r'localDiminishingLimitDuration'),
 ],
 'pvpFlags': [
  ('/pvp toggle and the 300 s flag timer', PUPD, r'pvpInfo\.EndTimer', r'kWorldPvpTimerMs\s*=\s*300000'),
  ('hostile territory flags the player', PUPD, r'IsInHostileArea', r'updateWorldPvp'),
  ('sanctuary areas', PUPD, r'UNIT_BYTE2_FLAG_SANCTUARY', r'kLocalSanctuaryAreas'),
  ('free-for-all areas', PUPD, r'FFA', r'kLocalFfaPvpAreas'),
  ('contested PvP after attacking a guard', UNIT, r'SetContestedPvP', r'contestedPvpMs'),
  ('who may attack whom (IsValidAttackTarget)', UNIT, r'IsValidAttackTarget', r'LocalPvpRelation'),
  ('duels', DUEL, r'HandleDuelAcceptedOpcode', r'DuelRequest'),
 ],
 'wintergrasp': [
  ('war every 150 min for 30 min', WG, r'CONFIG_WINTERGRASP_NOBATTLETIME', r'kLocalWgNoWarMs'),
  ('workshops and siege vehicles', WG, r'Workshop', r'kLocalWgCapturableWorkshops'),
  ('towers and walls', WG, r'TOWER', r'kLocalWgBuildings'),
  ('keep and Titan relic', WG, r'RELIC', r'kLocalWgTitanRelic'),
  ('recruit, corporal and lieutenant ranks', WG, r'SPELL_LIEUTENANT', r'kLocalWgSpellLieutenant'),
  ('tenacity for the outnumbered side', WG, r'SPELL_TENACITY', r'kLocalWgSpellTenacity'),
  ('victory and defeat rewards', WG, r'SPELL_VICTORY_REWARD', r'kLocalWgSpellVictoryReward'),
  ('southern towers shorten the battle', WG, r'600000|10 \* MINUTE|TimeOffset', r'kLocalWgSouthTowersBonusMs'),
 ],
 'bots': [
  ('off by default; switching off removes every bot', SPEC, r'Off is the default and removes every bot', r'LocalBotDirector::clear'),
  ('bounded roster (MaxBots)', SPEC, r'MaxBots = 16', r'std::min\(count, MaxBots\)'),
  ('deterministic per-realm seed', SPEC, r'Deterministic seed', r'seed_ \* 2654435761u'),
  ('wander inside the home radius', SPEC, r'how far it is allowed to stray', r'bot\.roamRadius'),
  ('fight what attacks them', SPEC, r'Fighting', r'LocalBotActivity::Fighting'),
  ('walk a listing to the auction house (Selling)', SPEC, r'walking a listing to the auction house', r'LocalBotActivity::Selling'),
  ('never list during combat', SPEC, r'auctionTimer', r'never sell inventory during combat'),
  ('no dungeon spawn; wait while dead, casting, flying or instanced', BOTTEST, r'walking bots: no dungeon spawn', r'reference\.instanceId \|\| reference\.flight\.active \|\| reference\.dead'),
  ('auction service runs without bots', SPEC, r'turning playerbots off never closes the', r'if \(!enabled_\) return changed'),
  ('bots stay off the LAN slot count', SPEC, r'keep a bot out of the', r'!botDirector\.isBot\(p\.guid\)'),
 ],
}

SEARCH_DIRS = ('include/game', 'src/game')


def load_impl(dirs):
    text = []
    for d in dirs:
        for p in sorted((ROOT / d).rglob('*')):
            if p.suffix in ('.cpp', '.hpp', '.inc', '.h') and p.name.startswith(('local_', 'lan_')):
                text.append((str(p.relative_to(ROOT)), p.read_text(errors='ignore')))
    return text


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--azerothcore', type=Path, required=True)
    ap.add_argument('--report', type=Path, default=DOCS / 'PVP_CENSUS_REPORT.json')
    a = ap.parse_args()
    impl_all, impl_src = load_impl(SEARCH_DIRS), load_impl(('src/game',))
    classes, shares = {}, []
    for cls, rules in RULES.items():
        rows, ok = [], 0
        for rule, ref, refrx, implrx in rules:
            p = ROOT / ref[5:] if ref.startswith('repo:') else a.azerothcore / ref
            ref_ok = p.exists() and re.search(refrx, p.read_text(errors='ignore')) is not None
            r = re.compile(implrx)
            where = [f for f, t in (impl_src if cls == 'bots' else impl_all) if r.search(t)]
            carried = ref_ok and bool(where)
            ok += carried
            rows.append({'rule': rule, 'reference': ref, 'referenceEvidence': ref_ok,
                         'carried': carried, 'evidence': where[:3]})
        share = round(100.0 * ok / len(rules), 2)
        shares.append(share)
        classes[cls] = {'carried': ok, 'total': len(rules), 'share': share, 'rules': rows}
    report = {'package': 18, 'reference': 'AzerothCore 4e80596; bots: the repository specification',
              'method': 'plain mean of class shares; a rule counts when its reference evidence and its '
                        'implementation evidence in the local realm (local_*/lan_* files) both match',
              'share': round(sum(shares) / len(shares), 2), 'classes': classes}
    a.report.write_text(json.dumps(report, indent=1) + '\n')
    print(json.dumps({k: [v['carried'], v['total'], v['share']] for k, v in classes.items()}), 'share', report['share'])
    for k, v in classes.items():
        for row in v['rules']:
            if not row['carried']:
                print(' MISS', k, '|', row['rule'], '| ref' if not row['referenceEvidence'] else '| impl')


if __name__ == '__main__':
    main()
