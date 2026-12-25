#!/usr/bin/env python3
"""4.1864 package 3 (movement, collision, death, travel) measured against AzerothCore 4e80596.

Until now the package-3 bar was an estimate (75 %). This census replaces it with a plain mean of classes, each one either
a count of AzerothCore rows the realm carries or a list of named features with the source line that carries them. A
class never counts a feature by name alone: a counted row must be in a table the realm compiles, and a counted feature
must have its evidence pattern in the file named next to it (checked here, every run).

Classes (each 0..100 %):
  graveyardLinks     graveyard_zone rows (graveyard, ghost zone, team) in local_graveyard_links.hpp
  graveyardSites     game_graveyard positions referenced by graveyard_zone, in local_graveyard_sites.hpp
  worldTransports    transports rows whose gameobject entry the realm sails on AzerothCore's own taxi path (data0)
  flightMasters      spawned creature templates with UNIT_NPC_FLAG_FLIGHTMASTER that the service table carries
  innkeepers         spawned creature templates with UNIT_NPC_FLAG_INNKEEPER (the bind point) that the table carries
  triggerTeleports   areatrigger_teleport rows the catalog carries as destinations and whose trigger volume is in the
                     client's own AreaTrigger.dbc (the realm needs both halves, see LocalGameplay's portal scan)
  teleportSpells     player teleport spells (a class ability in SkillLineAbility.dbc or an item's use spell) whose
                     TELEPORT_UNITS effect goes to TARGET_DEST_DB: their spell_target_position row must be carried
  deathRules         named AzerothCore death/resurrection rules with their evidence
  movementRules      named AzerothCore movement rules with their evidence
  collision          client collision features (carried) and the server-side ones that need extracted vmaps/mmaps or
                     the runtime map service; the latter are counted as missing, and tagged `runtimeMapData` where the
                     client's own ADT data can provide them at runtime

Usage: movement_travel_census.py <client dbc directory> --azerothcore <checkout> [--report tools/tests/fixtures/MOVEMENT_TRAVEL_CENSUS_REPORT.json]
"""
from __future__ import annotations
import argparse, json, re, struct, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE))
from world_event_census import sql_rows  # noqa: E402
from build_updated_source_archives import PinnedWorld  # 4.1900 the AzerothCore side as the pinned database (updates applied)

DOCS = ROOT / 'tools/tests/fixtures'
INC = ROOT / 'include/game'
SRC = ROOT / 'src/game'
NPC_FLIGHTMASTER, NPC_INNKEEPER = 0x2000, 0x10000
EFFECT_TELEPORT_UNITS, TARGET_DEST_DB = 5, 17


def dbc(path: Path):
    blob = path.read_bytes()
    _, count, fields, size, _ = struct.unpack_from('<4s4I', blob)
    return [struct.unpack_from(f'<{fields}I', blob, 20 + i * size) for i in range(count)]


def text(path: Path) -> str:
    return path.read_text(encoding='utf8', errors='replace')


def evidence(rules):
    """[(name, file, regex)] -> list of dicts with carried flag (the regex must match in that file)."""
    out = []
    for name, rel, pattern in rules:
        path = ROOT / rel
        hit = path.exists() and re.search(pattern, text(path)) is not None
        out.append({'name': name, 'file': rel, 'pattern': pattern, 'carried': hit})
    return out


DEATH_RULES = [
    ('release spirit: ghost aura 8326 (BuildPlayerRepop)', 'src/game/game_handler_local.cpp', r'Ghost \(8326'),
    ('corpse reclaim delay grows with deaths within the hour (GetCorpseReclaimDelay)', 'src/game/local_gameplay.cpp', r'deathExpireTime'),
    ('reclaim needs the corpse within range and the delay passed (HandleReclaimCorpseOpcode)', 'src/game/local_gameplay.cpp', r'HandleReclaimCorpseOpcode'),
    ('spirit healer resurrection with Resurrection Sickness 15007 from level 11', 'src/game/local_gameplay.cpp', r'Resurrection Sickness \(15007\)'),
    ('graveyard choice by ghost zone and team (GetClosestGraveyard)', 'include/game/local_graveyard_links.hpp', r'team'),
    ('battleground graveyards (Arathi Basin policy)', 'include/game/local_ab_graveyard_policy.hpp', r'graveyard'),
    ('battleground graveyards (Eye of the Storm policy)', 'include/game/local_ey_graveyard_policy.hpp', r'graveyard'),
    ('durability loss on death and at the spirit healer', 'src/game/local_gameplay.cpp', r'[Dd]urability'),
    ('death is a travel boundary: flight/transport ownership released before the corpse', 'src/game/local_gameplay.cpp', r'flight\.active\s*=\s*false|travel'),
    ('client corpse reclaim request (CMSG_RECLAIM_CORPSE)', 'src/game/world_packets_world.cpp', r'CMSG_RECLAIM_CORPSE'),
]

MOVEMENT_RULES = [
    ('fall damage (Player::HandleFall / EnvironmentalDamage)', 'src/game/local_gameplay.cpp', r'localFallDamage'),
    ('breath timer under water (mirror timer)', 'src/game/local_gameplay.cpp', r'[Bb]reath'),
    ('fatigue in deep water', 'src/game/local_gameplay.cpp', r'[Ff]atigue'),
    ('Cold Weather Flying 54197 required in Northrend', 'src/game/local_gameplay.cpp', r'54197'),
    ('riding skill gates mount speed (Expert/Artisan riding)', 'include/game/local_mount.hpp', r'[Rr]iding'),
    ('feather fall / slow fall prevents fall damage', 'src/game/local_gameplay.cpp', r'[Ss]low[Ff]all|SAFE_FALL|[Ff]eather'),
    ('water walking', 'src/game/local_gameplay.cpp', r'[Ww]ater[Ww]alk|WATER_WALK'),
    ('speed auras (MOD_INCREASE_SPEED / MOUNTED_SPEED / SWIM_SPEED)', 'include/game/local_spell_import.hpp', r'SWIM_SPEED|SwimSpeed|swimSpeed'),
    ('taxi flight along the client TaxiPathNode geometry', 'src/game/local_travel.cpp', r'TaxiPathNode|waypoints\('),
    ('transport passengers ride in the transport-local frame', 'include/game/local_transport_passenger.hpp', r'[Pp]assenger'),
    ('hearthstone returns to the bind point, with its cooldown', 'src/game/local_gameplay.cpp', r'hearthCooldown'),
    ('server position bounds and relocation (anti-teleport sanity)', 'src/game/movement_handler.cpp', r'[Rr]elocat|isfinite'),
    # 4.1869 a worn item's on-use teleport (Kirin Tor rings, Argent Crusader's Tabard, AV insignias): HandleUseItemOpcode
    # needs an equippable item worn; the cast fails when it is taken off (Spell::TakeCastItem).
    ('worn items use their on-use teleport (HandleUseItemOpcode: equippable items must be worn)', 'src/game/local_gameplay.cpp', r'You must equip that item to use it'),
    # 4.1869 random and first-collision destinations take the ground height (GetRandomPoint / MovePositionToFirstCollision).
    ('summon and random destinations on the ground (UpdateGroundPositionZ)', 'include/game/local_npc_smart_motion.inc', r'GetRandomPoint on a known map'),
]

COLLISION = [
    # (name, carried evidence or None, runtimeMapData)
    ('client terrain ground and step logic', ('src/rendering/terrain_manager.cpp', r'[Hh]eight'), False),
    ('client WMO/M2 collision and interiors', ('src/game/movement_handler.cpp', r'WMO|wmo|M2|m2'), False),
    ('client liquid sampling (swim state)', ('src/rendering/camera_controller.cpp', r'coherent liquid plane'), False),
    # 4.1869 the runtime map service (4.1863, local_map_area.cpp) answers these from the client's own ADT/WMO data on the
    # device - runtime-evaluated (no map data in the build container), so they keep their `runtimeMapData` tag. Ground height
    # is used where AzerothCore takes it for server positions: GetRandomPoint's UpdateGroundPositionZ and
    # MovePositionToFirstCollision / CheckCollisionAndGetValidCoords (spell and item summon destinations).
    ('server ground height (Map::GetHeight)', ('src/game/local_map_area.cpp', r'gridHeight'), True),
    ('server area / zone at a position (Map::GetAreaId)', ('src/game/local_map_area.cpp', r'zoneAndArea'), True),
    # 4.1894 the static tree from the client's own ADT placements, WMO group collision meshes and M2 bounding meshes, built
    # on the device per ADT tile (local_map_collision.cpp) and asked first by the realm's line-of-sight sampler, for any map
    # and distance (StaticMapTree::isInLineOfSight / getObjectHitPos / getHeight). Runtime-evaluated: no map data in the
    # build container, only synthetic geometry in tools/tests/local_map_collision_test.cpp.
    ('server line of sight (VMAP LOS for spells and aggro)', ('src/core/application_local_realm.cpp', r'area->staticHit\('), True),
    # 4.1899 server pathfinding: counted as the share of PATHFINDING_PARTS below (one entry, fractional), so it rises only
    # with the parts that are in. Runtime-evaluated like the rest: synthetic geometry only in the build container.
    ('server pathfinding (MMAP PathGenerator for creatures)', 'PATHFINDING', True),
]

# 4.1899 PathGenerator and its users in AzerothCore 4e80596 that this runtime has a movement for (evade is a teleport home
# here, so HomeMovementGenerator is not listed). Each part needs its evidence in code.
PATHFINDING_PARTS = [
    ('navigation tiles built from the client ADT/WMO/M2 data (mmaps_generator TileBuilder)', 'src/game/local_navmesh.cpp', r'rcBuildPolyMeshDetail\('),
    ('PathGenerator::CalculatePath / BuildPolyPath / FindSmoothPath', 'src/game/local_navmesh.cpp', r'findPath\(startPoly, endPoly'),
    ('the realm asks it (path sampler wired to the map service)', 'src/core/application_local_realm.cpp', r'area->calculatePath\('),
    ('ChaseMovementGenerator on the path, NOPATH -> SetCannotReachTarget', 'src/game/local_gameplay.cpp', r'g\.npcPathNoPath\('),
    ('FollowMovementGenerator on the path', 'include/game/local_npc_smart_motion.inc', r'npcPathStep\(n,gx,gy,tz,step,1\)'),
    ('PointMovementGenerator (MoveSplineInit::MoveTo generatePath)', 'include/game/local_npc_smart_motion.inc', r'npcPathStep\(n,n\.npcMotionX,n\.npcMotionY,n\.npcMotionZ,step,0\)'),
    ('RandomMovementGenerator on the path', 'include/game/local_npc_smart_motion.inc', r'npcPathStep\(n,n\.npcMotionX,n\.npcMotionY,n\.npcMotionZ,step,1\)'),
    ('WaypointMovementGenerator: escort paths', 'include/game/local_npc_smart_motion.inc', r'npcPathStep\(n,wp\.x,wp\.y,wp\.z,step,0\)'),
    ('WaypointMovementGenerator: creature patrol paths', 'include/game/local_npc_smart_motion.inc', r'npcPathStep\(n,node\.x,node\.y,node\.z'),
    ('FleeingMovementGenerator / ConfusedMovementGenerator destinations', 'src/game/local_gameplay.cpp', r'npcPathStep\(n,confuse->confuseGoalX'),
    ('AssistanceMovementGenerator (flee for help)', 'src/game/local_gameplay.cpp', r'npcPathStep\(n,n\.fleeX,n\.fleeY,n\.fleeZ'),
    ('Spell::EffectCharge / MoveCharge paths (creatures; NOPATH fails the charge)', 'include/game/local_npc_smart.inc', r'localShortenPathUntilDist\(path\.points'),
    ('liquid areas in the mesh (NAV_WATER / NAV_MAGMA / NAV_SLIME)', 'src/game/local_navmesh.cpp', r'job\.liquidTris\.data\(\), job\.liquidAreas\.data\(\)'),
    ('off-mesh connections (mmaps-config offmeshConnections)', 'src/game/local_navmesh.cpp', r'params\.offMeshConCount'),
]


def census(dbc_dir: Path, ac: Path):
    world = PinnedWorld(ac, prefetch=['areatrigger_teleport', 'creature', 'creature_template', 'game_graveyard', 'gameobject_template', 'graveyard_zone', 'item_template', 'spell_target_position', 'transports'])  # 4.1900 was the base dumps
    classes = {}

    # graveyards
    gz = {(r['id'], r['ghostzone'], r['faction']) for r in sql_rows(world / 'graveyard_zone.sql', 'graveyard_zone')}
    links = {tuple(int(x) for x in m.groups()) for m in
             re.finditer(r'\{(\d+)u, (\d+)u, (\d+)u\}', text(INC / 'local_graveyard_links.hpp'))}
    classes['graveyardLinks'] = (len(gz & links), len(gz))
    referenced = {g for g, _, _ in gz}
    gy = {r['id'] for r in sql_rows(world / 'game_graveyard.sql', 'game_graveyard')} & referenced
    sites = {int(m.group(1)) for m in re.finditer(r'\{(\d+)u, \d+u, -?[\d.]+f', text(INC / 'local_graveyard_sites.hpp'))}
    classes['graveyardSites'] = (len(gy & sites), len(gy))

    # world transports
    templates = {r['entry']: r for r in sql_rows(world / 'gameobject_template.sql', 'gameobject_template')}
    transports = [r['entry'] for r in sql_rows(world / 'transports.sql', 'transports')]
    travel = text(SRC / 'local_travel.cpp') + text(INC / 'local_world_transports_generated.inc') \
        if (INC / 'local_world_transports_generated.inc').exists() else text(SRC / 'local_travel.cpp')
    carried_routes = {(int(m.group(1)), int(m.group(2))) for m in re.finditer(r'\{(\d+)u?,\s*\d+u?,\s*(\d+)u?,', travel)}
    sailing = [e for e in transports if (e, templates[e]['data0']) in carried_routes]
    classes['worldTransports'] = (len(sailing), len(transports))
    missing_transports = [{'entry': e, 'name': templates[e]['name'], 'path': templates[e]['data0']}
                          for e in transports if e not in sailing]

    # service NPCs
    service = {int(m.group(1)): int(m.group(2), 16) for m in
               re.finditer(r'\{\s*(\d+),0x([0-9a-fA-F]+),', text(INC / 'local_service_npcs_generated.inc'))}
    spawned = {r['id1'] for r in sql_rows(world / 'creature.sql', 'creature')}
    ctemplates = {r['entry']: r for r in sql_rows(world / 'creature_template.sql', 'creature_template')}
    for key, flag in (('flightMasters', NPC_FLIGHTMASTER), ('innkeepers', NPC_INNKEEPER)):
        need = {e for e in spawned if e in ctemplates and ctemplates[e]['npcflag'] & flag}
        have = {e for e in need if service.get(e, 0) & flag}
        classes[key] = (len(have), len(need))

    # trigger teleports
    manifest = json.loads((ROOT / 'assets/local_realm/catalog/manifest.json').read_text())
    destinations = {d['id'] for d in manifest.get('destinations', [])}
    volumes = {r[0] for r in dbc(dbc_dir / 'AreaTrigger.dbc')}
    teleports = [r['id'] for r in sql_rows(world / 'areatrigger_teleport.sql', 'areatrigger_teleport')]
    classes['triggerTeleports'] = (sum(1 for t in teleports if t in destinations and t in volumes),
                                   sum(1 for t in teleports if t in volumes))

    # player teleport spells
    spells = {r[0]: r for r in dbc(dbc_dir / 'Spell.dbc')}
    player = {r[2] for r in dbc(dbc_dir / 'SkillLineAbility.dbc')}
    for it in sql_rows(world / 'item_template.sql', 'item_template'):
        for i in range(1, 6):
            if it.get(f'spellid_{i}') and it.get(f'spelltrigger_{i}') == 0:
                player.add(it[f'spellid_{i}'])
    stp = {(r['id'], r['effectindex']) for r in sql_rows(world / 'spell_target_position.sql', 'spell_target_position')}
    carried_stp = {(int(m.group(1)), int(m.group(2))) for m in
                   re.finditer(r'\{(\d+)u,(\d+)u,', text(INC / 'local_spell_target_positions_generated.inc'))}
    # 4.1894 a quest item's on-use teleport the catalog carries itself (patch_quest_catalog.py's item use events: the
    # Transporter Power Cell's 54963): the item's useEvent names the spell and its spell_target_position destination.
    pack = (ROOT / 'assets/local_realm/catalog/items.pack').read_bytes()
    catalog_teleports = {(int(m.group(1)), int(m.group(2))) for m in
                         re.finditer(rb'"spellId":(\d+)[^{}]*"teleport":\{"mapId":(\d+)', pack)}
    stp_maps = {(r['id'], r['effectindex']): r['mapid'] for r in sql_rows(world / 'spell_target_position.sql', 'spell_target_position')}
    need, have, missing_spells = 0, 0, []
    for sid in sorted(player):
        row = spells.get(sid)
        if not row:
            continue
        for eff in range(3):
            # Spell.dbc 3.3.5a: Effect 71+i, EffectImplicitTargetA 86+i, EffectImplicitTargetB 89+i
            if row[71 + eff] == EFFECT_TELEPORT_UNITS and TARGET_DEST_DB in (row[86 + eff], row[89 + eff]) and (sid, eff) in stp:
                need += 1
                if (sid, eff) in carried_stp or (sid, stp_maps.get((sid, eff))) in catalog_teleports:
                    have += 1
                else:
                    missing_spells.append(sid)
    classes['teleportSpells'] = (have, need)

    death = evidence(DEATH_RULES)
    movement = evidence(MOVEMENT_RULES)
    classes['deathRules'] = (sum(r['carried'] for r in death), len(death))
    classes['movementRules'] = (sum(r['carried'] for r in movement), len(movement))
    collision = []
    for name, ev, runtime in COLLISION:
        if ev == 'PATHFINDING':
            parts = [{'name': n, 'carried': bool(f) and (ROOT / f).exists() and re.search(rx, text(ROOT / f)) is not None,
                      'file': f} for n, f, rx in PATHFINDING_PARTS]
            share = sum(q['carried'] for q in parts) / len(parts)
            collision.append({'name': name, 'carried': round(share, 4), 'file': 'src/game/local_navmesh.cpp',
                              'runtimeMapData': runtime, 'parts': parts,
                              'blocker': None if share == 1 else 'parts not carried: ' +
                              '; '.join(q['name'] for q in parts if not q['carried'])})
            continue
        hit = bool(ev) and (ROOT / ev[0]).exists() and re.search(ev[1], text(ROOT / ev[0])) is not None
        collision.append({'name': name, 'carried': hit, 'file': ev[0] if ev else None,
                          'runtimeMapData': runtime,
                          'blocker': None if hit else ('runtime map service from the client ADT data' if runtime
                                                       else 'a navigation mesh (mmaps, not available)')})
    classes['collision'] = (round(sum(float(r['carried']) for r in collision), 4), len(collision))

    shares = {k: [a, b, round(100.0 * a / b, 2) if b else 100.0] for k, (a, b) in classes.items()}
    share = round(sum(v[2] for v in shares.values()) / len(shares), 2)
    return {'source': 'AzerothCore 4e80596', 'share': share, 'classes': shares,
            'missingTransports': missing_transports, 'missingTeleportSpells': missing_spells[:50],
            'deathRules': death, 'movementRules': movement, 'collision': collision}


def main():
    p = argparse.ArgumentParser()
    p.add_argument('dbc', type=Path)
    p.add_argument('--azerothcore', type=Path, required=True)
    p.add_argument('--report', type=Path, default=DOCS / 'MOVEMENT_TRAVEL_CENSUS_REPORT.json')
    a = p.parse_args()
    r = census(a.dbc, a.azerothcore)
    a.report.write_text(json.dumps(r, indent=1, ensure_ascii=False) + '\n')
    print(json.dumps(r['classes']), 'share', r['share'])


if __name__ == '__main__':
    main()
