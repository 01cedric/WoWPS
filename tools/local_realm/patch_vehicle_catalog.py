#!/usr/bin/env python3
"""Vehicle creatures in the world catalog (2.81).

import_world_catalog.py leaves out every creature whose template names a
vehicle (creature_template.VehicleId), so the siege engines, drakes, mounts
and war machines of the open world - most of them in Northrend - were not in
the local world at all: not their SmartAI, not their loot, not the quests
that kill them.

This tool adds those spawns as ordinary creatures, under the compiler's other
spawn rules (template and model, normal difficulty, no positive event, the
first spawn of a pool, no trigger; 4.1426 any creature type), any phase mask
(patch_phase_catalog.py indexes the masks that are not 1), with the
definitions import_world_catalog.npc_record compiles. A definition's loot
follows the compiler's rule: the drops the catalog's collect objectives need,
then at most two ordinary ones, eight in all, items the catalog carries.

2.82 boarding: `vehicles.idx` describes the vehicles a character boards by
spell click (Player::HandleSpellClick -> Creature's npc_spellclick_spells ->
the click spell's SPELL_AURA_CONTROL_VEHICLE, AuraEffect::HandleAuraControlVehicle
-> Unit::_EnterVehicle). A template is boardable when

- a spell click row has cast_flags 1 (the clicker casts at the vehicle) or 0
  (4.1224: the vehicle casts at itself for the clicker, Unit::HandleSpellClick's
  origCasterGUID - the clicker rides alike) and user_type 0 or 1 (any clicker;
  a friendly one);
- its spell is one CONTROL_VEHICLE effect on TARGET_UNIT_TARGET_ANY (plus
  SPELL_AURA_DUMMY / MOD_UNATTACKABLE effects on the caster at most), without
  an end (SpellDuration -1): the ride lasts until the character leaves;
  4.1224 or with a duration of at most an hour: the CONTROL_VEHICLE aura's expiry
  (AuraEffect::HandleAuraControlVehicle's removal) ends the ride then;
- its CONDITION_SOURCE_TYPE_SPELL_CLICK_EVENT (18) conditions are on the
  clicker and of the types the authority evaluates (as for gossip, plus
  CONDITION_OBJECT_ENTRY_GUID of a player);
- Vehicle.dbc gives a seat with VEHICLE_SEAT_FLAG_CAN_CONTROL that a character
  may enter (VehicleSeatEntry::CanEnterOrExit / IsUsableByOverride).

Row: WPVEHI1\0, u32 count, u32 width 176, then by entry: u32 entry, u32
Vehicle.dbc id, u32 click spell, u8 seat count (the last seat index + 1), u8
controller seat, u8 usable seat mask, u8 condition count, 8 x 3 f32 seat
attachment offsets (the controller's is the ground-movement origin, zero),
4 x (u8 type, u8 else group, u8 negative, u8 0, u32 value1..3), 4.1224 u32 ride
duration ms (0: until the rider leaves), 4.1225 u8 flags (1: passengers only - no
seat has VEHICLE_SEAT_FLAG_CAN_CONTROL; the rider sits in the first usable seat,
the listed controller, and the hull moves by its own AI), 3 x u8 0 - WPVEHI3,
width 184.

2.83 abilities: `vehiclekits.idx` gives a boardable vehicle the vehicle
action bar its template's spells (creature_template_spell, slots 0-5) make,
for the two shapes the local vehicle runtime fires:

- a TRIGGER_MISSILE at TARGET_DEST_TRAJ (the aimed weapon: cannons,
  harpoons): a projectile at the spell's speed under Movement::gravity whose
  impact deals the triggered spell's first SCHOOL_DAMAGE around the point
  (TARGET_DEST_DEST's area radius);
- a spell whose effects are all SCHOOL_DAMAGE on the chosen enemy.

Instant spells alone; no power cost or an energy cost; the damage is the
middle of BasePoints + 1 .. + DieSides (the runtime rolls no die for
vehicle weapons), the range and the area at most 60 and 40 yards, the
cooldown the larger of RecoveryTime and CategoryRecoveryTime (at least
100 ms; every use starts the runtime's 1 s global cooldown). The driving
seat fires them. Other slots stay empty.

Row: WPVKIT1\0, u32 count, u32 width 312, then by Vehicle.dbc id: u32 id,
u32 max power 100, u32 regeneration 10/s, f32 min pitch, f32 max pitch
(Vehicle.dbc, within +-1.4), f32 muzzle height 1.5, then 6 x (u32 spell,
u32 power cost, u32 cooldown ms, u32 damage, u8 seat mask, u8 school mask,
u8 power type (0 none, 1 energy), u8 interrupted by moving, f32 range,
f32 projectile speed, f32 gravity, f32 projectile radius, u32 lifetime ms,
u32 cast ms, f32 area radius).

Accessories (vehicle_template_accessory) and creature passengers are not
part of these steps.
"""
from __future__ import annotations
import argparse, collections, functools, json, math
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows  # noqa: E402,F401
from import_world_catalog import npc_record, NEUTRAL_FACTIONS, AGGRESSIVE_FACTIONS, CELL  # noqa: E402
from patch_reputation_catalog import read_pack, write_pack, refresh_manifest  # noqa: E402
from patch_trigger_catalog import read_spawns, write_spawns  # noqa: E402
import tarfile, tempfile, hashlib, struct  # noqa: E402

VEHICLE_ARCHIVE = HERE / 'vehicle_source_sql.tar.gz'
VEHICLE_ARCHIVE_SHA256 = '88332d2e4ecb27f4a9af8e58e6dd534aeb1ccab42d37ac4c137b87ebb686cc9f'
VEHICLE_MAGIC = b'WPVEHI3\0'
VEHICLE_WIDTH = 184
AURA_CONTROL_VEHICLE, AURA_DUMMY, AURA_MOD_UNATTACKABLE, EFFECT_APPLY_AURA = 236, 4, 93, 6
# 4.943 SPELL_AURA_LINKED (284) on the rider that applies spell_gen_vehicle_scaling's Gear Scaling to the
# vehicle (65635/65636 and the 66666-66668 family): the vehicle's healing taken, damage done and health
# percent from the rider's average item level; the ride itself is still the CONTROL_VEHICLE effect.
AURA_LINKED = 284
GEAR_SCALING = {65266, 65635, 65636, 66666, 66667, 66668}
SEAT_CAN_CONTROL, SEAT_CAN_ENTER_OR_EXIT, SEAT_LOWER_ANIMS = 0x800, 0x02000000, 0x1 | 0x2
SEAT_UNCONTROLLED, SEAT_UNK18 = 0x2000, 0x20000
SEAT_B_USABLE = 0x2 | 0x40 | 0x100 | 0x02000000
# ConditionTypes the authority evaluates on the clicker (the gossip list and
# CONDITION_OBJECT_ENTRY_GUID of a player).
CLICK_CONDITIONS = {1, 2, 3, 5, 6, 7, 8, 9, 12, 14, 15, 16, 20, 25, 27, 28, 29, 31, 47}

TABLES = ['creature_template', 'creature_template_model', 'creature_model_info', 'creature_classlevelstats',
          'creature_immunities', 'creature_template_resistance', 'creature', 'game_event_creature', 'pool_creature',
          'creature_loot_template']


def load_tables(archive: Path):
    tables = {}
    with tempfile.TemporaryDirectory() as directory, tarfile.open(archive) as tar:
        for table in TABLES:
            tar.extract(table + '.sql', directory, filter='data')
            tables[table] = list(sql_rows(Path(directory) / (table + '.sql'), table))
    return tables


def vehicle_sources():
    data = VEHICLE_ARCHIVE.read_bytes()
    assert hashlib.sha256(data).hexdigest() == VEHICLE_ARCHIVE_SHA256, 'Unexpected vehicle source archive'
    out = {}
    with tempfile.TemporaryDirectory() as directory, tarfile.open(VEHICLE_ARCHIVE) as tar:
        for table in ('creature_template_spell', 'npc_spellclick_spells', 'vehicle_template_accessory', 'vehicle_accessory'):
            tar.extract(table + '.sql', directory, filter='data')
            out[table] = list(sql_rows(Path(directory) / (table + '.sql'), table))
    return out


def conditions_rows(archive: Path):
    with tempfile.TemporaryDirectory() as directory, tarfile.open(archive) as tar:
        tar.extract('conditions.sql', directory, filter='data')
        return list(sql_rows(Path(directory) / 'conditions.sql', 'conditions'))


def dbc_rows(path: Path):
    data = path.read_bytes()
    magic, count, fields, size, _ = struct.unpack_from('<4s4I', data)
    assert magic == b'WDBC'
    return {struct.unpack_from('<I', data, 20 + i * size)[0]: struct.unpack_from('<%dI' % fields, data, 20 + i * size) for i in range(count)}


def as_float(bits):
    return struct.unpack('<f', struct.pack('<I', bits))[0]


def seat_usable(seat):
    flags, flags_b = seat[1], seat[45]
    return bool(flags & SEAT_CAN_ENTER_OR_EXIT or flags & SEAT_LOWER_ANIMS or flags & (SEAT_UNCONTROLLED | SEAT_UNK18) or flags_b & SEAT_B_USABLE)


# 4.1430 the auras a ride spell carries beside CONTROL_VEHICLE that the realm does not keep: FORCE_REACTION (139, the
# Enraged Mammoth's), MOD_INCREASE_SPEED on the vehicle (31, the Mechano-hog's), TRACK_CREATURES (44) and
# FORCE_MOVE_FORWARD (241) on the rider (the Steel Gate Flying Machine's: the machine flies its own path).
# 4.1598 MOD_FACTION (243) on the vehicle (the Pilgrim's Bounty chairs' 65403 sets faction 35 on the chair): the chairs
# are friendly to every character already, the override is not kept.
RIDE_SIDE_AURAS = {139, 31, 44, 241, 243}


def ride_spell(spell, spells, durations, nearby=False):
    """True for a click spell whose only real effect is CONTROL_VEHICLE on the
    explicit target, lasting until the rider leaves.
    4.1430 or on TARGET_UNIT_NEARBY_ENTRY (38) when `nearby` (the vehicle is the entry its implicit-target conditions
    name: Spell::SelectImplicitNearbyTargets finds it beside the caster); a TRIGGER_SPELL at the caster of a spell
    that is only a DUMMY aura at the caster (the Steam Tank's 47963); the RIDE_SIDE_AURAS."""
    row = spells.get(spell)
    if row is None or not (durations.get(row[40], 0) == -1 or 0 < durations.get(row[40], 0) <= 3600000):
        return False
    control = False
    for k in range(3):
        effect, aura, target = row[71 + k], row[95 + k], (row[86 + k], row[89 + k])
        if not effect:
            continue
        if effect == EFFECT_APPLY_AURA and aura == AURA_CONTROL_VEHICLE and (target == (25, 0) or (target == (38, 0) and nearby)) and not control:
            control = True
        # 4.1548 or at (TARGET_UNIT_TARGET_ANY, TARGET_UNIT_CASTER): Ulduar's Salvaged vehicles' 62309 / 65030 / 65031
        # linking Gear Scaling (Ulduar) 65266 (the runtime does not scale those hulls: kLocalVehicleGearScaling).
        elif effect == EFFECT_APPLY_AURA and aura == AURA_LINKED and target in ((1, 25), (25, 1)) and row[116 + k] in GEAR_SCALING:
            continue
        elif effect == 64 and target == (1, 0) and row[116 + k] in spells and \
                [(spells[row[116 + k]][71 + j], spells[row[116 + k]][95 + j], spells[row[116 + k]][86 + j]) for j in range(3)
                 if spells[row[116 + k]][71 + j]] == [(EFFECT_APPLY_AURA, AURA_DUMMY, 1)]:
            continue
        elif effect == EFFECT_APPLY_AURA and aura in RIDE_SIDE_AURAS and target in ((1, 0), (25, 0)):
            continue
        elif not (effect == EFFECT_APPLY_AURA and aura in (AURA_DUMMY, AURA_MOD_UNATTACKABLE) and target in ((1, 0), (25, 0))):
            return False
    return control


class RefusalCounter(collections.Counter):
    """4.1771 the boarding refusal counts, and the reason each vehicle entry was refused for (by_entry): set current to the
    entry before deciding it, every refusal counted then names it."""
    def __init__(self, *a, **k):
        super().__init__(*a, **k)
        self.current, self.by_entry = None, {}

    def __setitem__(self, key, value):
        if self.current is not None and value > self.get(key, 0):
            self.by_entry[self.current] = key
        super().__setitem__(key, value)


def seat_layout(vehicle, seats, template, refused):
    """2.82 / 4.1225 the seats of a Vehicle.dbc row: (seat count, controller, usable mask, offsets, passengers only),
    or None with the refusal counted."""
    seat_ids = list(vehicle[6:14])
    last = max((i for i, s in enumerate(seat_ids) if s), default=-1)
    if last < 0:
        # 4.1781 a Vehicle.dbc row listing no seat (the Loaned Gryphon / Wind Rider's 296): Vehicle::Vehicle builds no seat,
        # removes UNIT_NPC_FLAG_SPELLCLICK, and Unit::_EnterVehicle finds none - nobody boards it in AC either.
        refused['no seat in Vehicle.dbc'] += 1
        return None
    if any(s and s not in seats for s in seat_ids):
        refused['missing VehicleSeat.dbc row'] += 1
        return None
    usable = 0
    controller = 255
    offsets = [(0.0, 0.0, 0.0)] * 8
    for i, s in enumerate(seat_ids[:last + 1]):
        if not s:
            continue
        seat = seats[s]
        if seat_usable(seat):
            usable |= 1 << i
            if controller == 255 and seat[1] & SEAT_CAN_CONTROL:
                controller = i
        xyz = tuple(max(-20.0, min(20.0, as_float(seat[3 + a]))) for a in range(3))
        offsets[i] = xyz
    passengers = controller == 255
    if passengers:
        # 4.1225 a ride whose seats a character only sits in (the flying mounts of the escort and bombing
        # quests): Unit::_EnterVehicle into the first free usable seat; the creature's AI flies it.
        if not usable:
            refused['no seat a character may enter'] += 1
            return None
        # A C++ script decides the boarding (CreatureAI::BeforeSpellClick, the bosses' seats) and the flight.
        # 4.1781 the core AIs AggressorAI and CombatAI (CoreAI.h / CombatAI.h) have no vehicle hook (BeforeSpellClick,
        # PassengerBoarded) and never move their creature: they decide neither the boarding nor a flight.
        if (template.get('scriptname') and template.get('scriptname') not in PORTED_VEHICLE_SCRIPTS) or \
                template.get('ainame') not in ('', 'SmartAI', None, 'AggressorAI', 'CombatAI'):
            refused['passenger seats under a C++ script'] += 1
            return None
        controller = min(i for i in range(8) if usable >> i & 1)
    elif (template.get('scriptname') in AI_DRIVEN_VEHICLE_SCRIPTS or template.get('entry') in ACCESSORY_RIDES or
          (template.get('ainame') == 'SmartAI' and not template.get('scriptname') and template.get('entry') in smart_driven_vehicles())) and usable:
        # 4.1682 or a SmartAI vehicle whose PASSENGER_BOARDED row (or its link chain) starts its own movement (WP_START,
        # MOVE_TO_POS, START_CLOSEST_WAYPOINT: King Jokkum's path to Thorim): the script walks it, the rider only sits.
        # 4.1598 or an accessory (accessory_vehicles): it rides its vehicle's seat (updateVehicleRiders places it there
        # every update), so its controlling seat aims the bar but never moves it.
        # 4.1333 the creature's escort walks it (npc_frosthound): the controlling seat is sat in, not driven.
        passengers = True
        controller = min(i for i in range(8) if usable >> i & 1)
    else:
        offsets[controller] = (0.0, 0.0, 0.0)
    return last + 1, controller, usable, offsets, passengers


def boarding(entries, templates, dbc: Path, sources, conditions):
    """entry -> vehicles.idx record fields for the boardable templates, and the refusal counts."""
    vehicles, seats, spells = dbc_rows(dbc / 'Vehicle.dbc'), dbc_rows(dbc / 'VehicleSeat.dbc'), dbc_rows(dbc / 'Spell.dbc')
    durations = {k: struct.unpack('<i', struct.pack('<I', v[1]))[0] for k, v in dbc_rows(dbc / 'SpellDuration.dbc').items()}
    clicks = collections.defaultdict(list)
    for r in sources['npc_spellclick_spells']:
        clicks[r['npc_entry']].append(r)
    by_click = collections.defaultdict(list)
    named = collections.defaultdict(set)  # 4.1430 spell -> the creature entries its implicit-target conditions name
    conditioned = set()  # 4.1781 the spells with any implicit-target condition (CONDITION_SOURCE_TYPE_SPELL_IMPLICIT_TARGET)
    for c in conditions:
        if c['sourcetypeorreferenceid'] == 13:
            conditioned.add(c['sourceentry'])
        if c['sourcetypeorreferenceid'] == 18:
            by_click[(c['sourcegroup'], c['sourceentry'])].append(c)
        elif c['sourcetypeorreferenceid'] == 13 and c['conditiontypeorreference'] == 31 and c['conditionvalue1'] == 3 and not c['negativecondition']:
            named[c['sourceentry']].add(c['conditionvalue2'])
    out, refused = {}, RefusalCounter()  # 4.1771
    for e in sorted(entries):
        refused.current = e  # 4.1771
        vehicle = vehicles.get(templates[e]['vehicleid'])
        if vehicle is None:
            refused['missing Vehicle.dbc row'] += 1
            continue
        rows = clicks.get(e, [])
        if not rows:
            refused['no spell click'] += 1
            continue
        chosen, reason = None, 'unsupported click'
        for r in sorted(rows, key=lambda r: r['spell_id']):
            cond = by_click.get((e, r['spell_id']), [])
            # 4.1430 a row whose click condition admits creatures only (CONDITION_OBJECT_ENTRY_GUID of TYPEID_UNIT on the
            # clicker: the Steam Tank's and the Deathcharger's accessory rows) is no character's: the next row decides.
            if any(c['conditiontypeorreference'] == 31 and c['conditionvalue1'] == 3 and not c['negativecondition'] and not c['conditiontarget']
                   for c in cond):
                reason = 'creature-only click'
                continue
            # 4.1430 cast_flags 3 (the clicker casts at itself): a ride spell that finds the vehicle as its nearby entry.
            if r['cast_flags'] not in (0, 1, 3) or r['user_type'] not in (0, 1):
                reason = 'unsupported click flags'
                continue
            # 4.1781 a TARGET_UNIT_NEARBY_ENTRY ride without any implicit-target condition: Spell::SelectImplicitNearbyTargets'
            # emergency case takes the explicit unit target - the vehicle the clicker casts at (cast_flags 1: Lucky Wilhelm's 50556).
            nearby = e in named.get(r['spell_id'], ()) or (r['cast_flags'] == 1 and r['spell_id'] not in conditioned)
            if not ride_spell(r['spell_id'], spells, durations, nearby) or \
                    (r['cast_flags'] == 3 and e not in named.get(r['spell_id'], ())):
                reason = 'unsupported click spell'
                continue
            if any(c['conditiontypeorreference'] not in CLICK_CONDITIONS or c['conditiontarget'] for c in cond) or len(cond) > 4 or \
                    any(c['conditiontypeorreference'] == 31 and (c['conditionvalue1'] != 4 or c['conditionvalue2'] or c['conditionvalue3']) for c in cond):
                reason = 'unsupported click condition'
                continue
            chosen = (r, cond)
            break
        if chosen is None:
            refused[reason] += 1
            continue
        layout = seat_layout(vehicle, seats, templates[e], refused)
        if layout is None:
            continue
        count, controller, usable, offsets, passengers = layout
        r, cond = chosen
        ride_ms = durations.get(spells[r['spell_id']][40], 0)
        out[e] = {'vehicleId': templates[e]['vehicleid'], 'spell': r['spell_id'], 'seats': count, 'controller': controller,
                  'durationMs': ride_ms if ride_ms > 0 else 0, 'passengers': passengers,
                  'usable': usable, 'offsets': offsets,
                  'conditions': [(c['conditiontypeorreference'], c['elsegroup'] & 0xff, 1 if c['negativecondition'] else 0,
                                  c['conditionvalue1'] & 0xffffffff, c['conditionvalue2'] & 0xffffffff, c['conditionvalue3'] & 0xffffffff) for c in cond]}
    return out, refused


VEHICLE_SPELL_RIDE_HARDCODED = 46598
ABILITY_REFUSALS = {}  # 4.1781 bar spell -> (the first template refusing it, the reason)
SUMMON_CATEGORY_VEHICLE = 4


def summoned_vehicles(templates, dbc: Path):
    """4.1226 entry -> the ride spell of the vehicles a spell summons (SPELL_EFFECT_SUMMON of a SummonProperties
    row of SUMMON_CATEGORY_VEHICLE): Spell::EffectSummonType then has the original caster cast the effect's
    CalcValue spell when it carries CONTROL_VEHICLE, else VEHICLE_SPELL_RIDE_HARDCODED, at the summon."""
    spells, props = dbc_rows(dbc / 'Spell.dbc'), dbc_rows(dbc / 'SummonProperties.dbc')
    out = {}
    for sid in sorted(spells):
        row = spells[sid]
        for k in range(3):
            p = props.get(row[113 + k]) if row[71 + k] == 28 else None
            entry = row[110 + k]
            if p is None or p[1] != SUMMON_CATEGORY_VEHICLE or entry not in templates or not templates[entry]['vehicleid']:
                continue
            value = as_int(row[80 + k]) + 1  # SpellEffectInfo::CalcValue: BasePoints + DieSides 1
            ride = spells.get(value) if value > 0 else None
            ride_id = value if ride is not None and any(ride[71 + j] == 6 and ride[95 + j] == AURA_CONTROL_VEHICLE for j in range(3)) \
                else VEHICLE_SPELL_RIDE_HARDCODED
            out.setdefault(entry, ride_id)
    return out


def summoned_vehicle_rides(templates, dbc: Path):
    """P14 every (summon spell, vehicle entry, ride spell) of summoned_vehicles: one vehicle template several spells summon,
    each with its own ride - Prince Arthas Menethil 32326 of The Hunter and the Prince: Arthas 1 60602 -> Echoes from the
    Past 58902 (phase 2), Arthas 2 61622 -> 61623 (phase 4), Arthas 3 61625 -> 61624 (phase 8)."""
    spells, props = dbc_rows(dbc / 'Spell.dbc'), dbc_rows(dbc / 'SummonProperties.dbc')
    out = []
    for sid in sorted(spells):
        row = spells[sid]
        for k in range(3):
            p = props.get(row[113 + k]) if row[71 + k] == 28 else None
            entry = row[110 + k]
            if p is None or p[1] != SUMMON_CATEGORY_VEHICLE or entry not in templates or not templates[entry]['vehicleid']:
                continue
            value = as_int(row[80 + k]) + 1
            ride = spells.get(value) if value > 0 else None
            out.append((sid, entry, value if ride is not None and any(ride[71 + j] == 6 and ride[95 + j] == AURA_CONTROL_VEHICLE for j in range(3))
                        else VEHICLE_SPELL_RIDE_HARDCODED))
    return out


def creature_summoned_vehicles(templates, dbc: Path):
    """4.1313 the vehicle templates a script or spell places as a plain summon (SMART_ACTION_SUMMON_CREATURE, a
    SPELL_EFFECT_SUMMON of a non-vehicle SummonProperties category) that a character then boards by its spell click -
    Ducal's Horse, the Love Boats: their definitions and boarding as for a spawned vehicle."""
    out = set()
    with tempfile.TemporaryDirectory() as directory, tarfile.open(HERE / 'world_script_source_sql.tar.gz') as tar:
        tar.extract('smart_scripts.sql', directory, filter='data')
        for r in sql_rows(Path(directory) / 'smart_scripts.sql', 'smart_scripts'):
            if r['action_type'] == 12 and r['action_param1'] in templates and templates[r['action_param1']]['vehicleid']:
                out.add(r['action_param1'])
    if dbc is not None:
        spells, props = dbc_rows(dbc / 'Spell.dbc'), dbc_rows(dbc / 'SummonProperties.dbc')
        for row in spells.values():
            for k in range(3):
                p = props.get(row[113 + k]) if row[71 + k] == 28 else None
                entry = row[110 + k]
                if p is not None and p[1] != SUMMON_CATEGORY_VEHICLE and entry in templates and templates[entry]['vehicleid']:
                    out.add(entry)
    return out


SUMMON_CLICK_CONDITIONS = {8: 1, 9: 2}  # CONDITION_QUESTREWARDED, CONDITION_QUESTTAKEN -> the table's kinds
MAX_SUMMON_CLICK_CONDITIONS = 16


def summon_clicks(templates, dbc: Path, sources, conditions, board):
    """4.1251 the spell clicks of non-vehicle creatures whose spell summons a vehicle the summoning boards (the
    Argent Tournament's stabled mounts: Player::HandleSpellClick casts it, Spell::EffectSummonType's
    SUMMON_CATEGORY_VEHICLE rides it): {npc, spell, vehicle entry, duration ms, conditions [(group, kind, quest,
    negative)]}; the click conditions (CONDITION_SOURCE_TYPE_SPELL_CLICK_EVENT 18) only quest rewarded / taken."""
    spells, props = dbc_rows(dbc / 'Spell.dbc'), dbc_rows(dbc / 'SummonProperties.dbc')
    casts = dbc_rows(dbc / 'SpellCastTimes.dbc')  # 4.1436
    durations = {k: struct.unpack('<i', struct.pack('<I', v[1]))[0] for k, v in dbc_rows(dbc / 'SpellDuration.dbc').items()}
    by_click = collections.defaultdict(list)
    for c in conditions:
        if c['sourcetypeorreferenceid'] == 18:
            by_click[(c['sourcegroup'], c['sourceentry'])].append(c)
    out = []
    for r in sorted(sources['npc_spellclick_spells'], key=lambda r: (r['npc_entry'], r['spell_id'])):
        t = templates.get(r['npc_entry'])
        row = spells.get(r['spell_id'])
        # 4.1333 a vehicle template's own click may summon another vehicle to ride (Khaliisi's pet Frostbite 29857 -> 29903)
        # when the clicked creature is not itself boarded.
        # 4.1586 or a boarded vehicle whose other click row is a conditioned vehicle summon: Unit::HandleSpellClick casts every
        # row whose conditions hold, in order - the ride first (Ride Vehicle Hardcoded 46598 boards the clicked vehicle), then
        # the summon, whose SUMMON_CATEGORY_VEHICLE ride takes the clicker to the summoned vehicle (the Captive Proto-Drake
        # 29708's Summon Freed Proto-Drake 55028 while Cold Hearted is taken). The runtime tries the summon first and boards
        # the clicked vehicle itself when the summon's conditions do not hold (local_gameplay.cpp EnterVehicle).
        boarded_summon = bool(t and t['vehicleid'] and r['npc_entry'] in board and r['spell_id'] != board[r['npc_entry']].get('spell') and
                              by_click.get((r['npc_entry'], r['spell_id'])))
        # 4.1602 or cast_flags 2 (NPC_CLICK_CAST_TARGET_CLICKER without CASTER_CLICKER: the clicked creature casts the summon at
        # the clicker). Unit::HandleSpellClick passes the clicker as the original caster either way (origCasterGUID without
        # ORIG_CASTER_OWNER), and SUMMON_CATEGORY_VEHICLE has the original caster ride the summon - the Injured Icemaw
        # Matriarch's 56795 (The Last of Her Kind) and Dusk's 46978. DEVIATION: the vehicle appears at the clicker's spot,
        # not at the clicked creature's (TARGET_DEST_CASTER of the creature's cast).
        if t is None or (t['vehicleid'] and r['npc_entry'] in board and not boarded_summon) or row is None or r['cast_flags'] not in (0, 1, 2) or r['user_type'] not in (0, 1):
            continue
        effects = [k for k in range(3) if row[71 + k]]
        if len(effects) not in (1, 2) or row[71 + effects[0]] != 28:
            continue
        k = effects[0]
        p = props.get(row[113 + k])
        entry = row[110 + k]
        # a second effect only an unscripted DUMMY aura at the caster (Summon Tournament Argent Charger's)
        if len(effects) == 2 and not (row[71 + effects[1]] == 6 and row[95 + effects[1]] == 4 and row[86 + effects[1]] == 1):
            continue
        # 4.1436 or another caster-relative destination (TARGET_DEST_CASTER_FRONT_LEFT 44, _BACK 48, _RANDOM 72,
        # _SUMMON 32: the vehicle beside the clicker - summoned at the clicker's spot here) and a cast time of at most
        # 3 s (the click's summon lands at once here): Icefang's Summon Icefang, the King of the Mountain jumpbots.
        cast = casts.get(row[28])
        cast_ms = struct.unpack('<i', struct.pack('<I', cast[1]))[0] if cast else 0
        if p is None or p[1] != SUMMON_CATEGORY_VEHICLE or entry not in board or not board[entry].get('summoned') or \
                (row[86 + k], row[89 + k]) not in ((18, 0), (1, 0), (47, 0), (44, 0), (48, 0), (72, 0), (32, 0)) or \
                not 0 <= cast_ms <= 3000:  # 4.1333 or DEST_CASTER_FRONT (Ride Frostbite)
            continue
        cond = by_click.get((r['npc_entry'], r['spell_id']), [])
        if any(c['conditiontypeorreference'] not in SUMMON_CLICK_CONDITIONS or c['conditiontarget'] or c['conditionvalue2'] or
               c['conditionvalue3'] for c in cond) or len(cond) > MAX_SUMMON_CLICK_CONDITIONS:
            continue
        duration = max(0, durations.get(row[40], 0))
        out.append({'npc': r['npc_entry'], 'spell': r['spell_id'], 'vehicle': entry, 'durationMs': min(duration, 86400000),
                    'conditions': [(c['elsegroup'], SUMMON_CLICK_CONDITIONS[c['conditiontypeorreference']], c['conditionvalue1'],
                                    1 if c['negativecondition'] else 0) for c in sorted(cond, key=lambda c: (c['elsegroup'], c['conditionvalue1']))]})
    return out


def smart_spellclick_owners(path=None):
    """4.1735 the creature entries an installed SmartAI row gives UNIT_NPC_FLAG_SPELLCLICK (SMART_ACTION_SET_NPC_FLAG 81 /
    ADD_NPC_FLAG 82 with 0x01000000, the row's owner as its target: SMART_TARGET_SELF 1) - the generator's
    local_npc_spell_profiles_generated.inc, which the regeneration writes before this patch runs."""
    path = path or HERE.parent.parent / 'include/game/local_npc_spell_profiles_generated.inc'
    out = set()
    if not path.exists():
        return out
    for line in path.read_text().splitlines():
        if not line.startswith('{') or line.startswith('{-'):
            continue
        f = [v.strip().rstrip('uf') for v in line[1:].split(',')[:22]]
        if len(f) > 21 and f[14] in ('81', '82') and f[15].isdigit() and int(f[15]) & 0x01000000 and f[21] == '1':
            out.add(int(f[0]))
    return out


def item_clicks(templates, dbc: Path, sources, conditions):
    """4.1611 the spell clicks of creatures that are no vehicle whose spell creates an item at the clicker
    (Player::HandleSpellClick: SpellClickInfo::castFlags NPC_CLICK_CAST_TARGET_CLICKER 2 - the clicker casts it at
    itself (3) or the clicked creature casts it at the clicker (2) - then Spell::EffectCreateItem on the player
    target): the Ravaged Crystalline Ice Giant's Ice Shard (12075), the Primordial Hatchling (12605).
    {npc, spell, item, count, hit spells, conditions}: the hit spells are the npc's other click rows the clicker
    casts at the clicked creature (CASTER_CLICKER 1 without TARGET_CLICKER: the hatchling's Pickup Primordial
    Hatchling, whose SPELLHIT row despawns it). Click conditions as the summon clicks (quest rewarded / taken)."""
    # the client Spell.dbc rows with the serverside spells it lacks (spell_dbc: the Ice Giant's 47416), as the
    # reference's sSpellStore loads them (DBCStorage::LoadFromDB).
    from generate_npc_spell_profiles import serverside_spells
    spells = dict(serverside_spells())
    spells.update(dbc_rows(dbc / 'Spell.dbc'))
    by_click = collections.defaultdict(list)
    for c in conditions:
        if c['sourcetypeorreferenceid'] == 18:
            by_click[(c['sourcegroup'], c['sourceentry'])].append(c)
    rows_by_npc = collections.defaultdict(list)
    for r in sources['npc_spellclick_spells']:
        rows_by_npc[r['npc_entry']].append(r)

    def plain_conditions(r):
        cond = by_click.get((r['npc_entry'], r['spell_id']), [])
        if any(c['conditiontypeorreference'] not in SUMMON_CLICK_CONDITIONS or c['conditiontarget'] or c['conditionvalue2'] or
               c['conditionvalue3'] for c in cond) or len(cond) > MAX_SUMMON_CLICK_CONDITIONS:
            return None
        return [(c['elsegroup'], SUMMON_CLICK_CONDITIONS[c['conditiontypeorreference']], c['conditionvalue1'],
                 1 if c['negativecondition'] else 0) for c in sorted(cond, key=lambda c: (c['elsegroup'], c['conditionvalue1']))]
    out = []
    smart_flagged = smart_spellclick_owners()  # 4.1735
    for npc in sorted(rows_by_npc):
        t = templates.get(npc)
        # UNIT_NPC_FLAG_SPELLCLICK on the template, or (4.1735) set later by an installed SmartAI row of the npc
        # (SMART_ACTION_SET_NPC_FLAG / ADD_NPC_FLAG with the bit: Maloric's, once Incapacitate Maloric holds - the runtime's
        # click checks the npc's flags as they are then).
        if t is None or t['vehicleid'] or not (t['npcflag'] & 0x01000000 or npc in smart_flagged):
            continue
        for r in sorted(rows_by_npc[npc], key=lambda r: r['spell_id']):
            row = spells.get(r['spell_id'])
            if row is None or not r['cast_flags'] & 2 or r['cast_flags'] not in (2, 3) or r['user_type'] not in (0, 1):
                continue
            effects = [k for k in range(3) if row[71 + k]]
            # a single CREATE_ITEM with a fixed count at the spell's target (TARGET_UNIT_TARGET_ANY 25 / caster 1)
            if len(effects) != 1 or row[71 + effects[0]] != 24 or not row[107 + effects[0]] or \
                    (row[86 + effects[0]], row[89 + effects[0]]) not in ((25, 0), (1, 0)) or row[74 + effects[0]] > 1:
                continue
            k = effects[0]
            count = struct.unpack('<i', struct.pack('<I', row[80 + k]))[0] + 1
            cond = plain_conditions(r)
            if cond is None or not 1 <= count <= 20:
                continue
            hits = []
            for o in sorted(rows_by_npc[npc], key=lambda o: o['spell_id']):
                if o is r or o['cast_flags'] != 1 or o['spell_id'] not in spells or plain_conditions(o) != cond:
                    continue
                hits.append(o['spell_id'])
            out.append({'npc': npc, 'spell': r['spell_id'], 'item': row[107 + k], 'count': count, 'hits': hits[:2], 'conditions': cond})
    # 4.1830 a click spell the clicker casts at the clicked creature (CASTER_CLICKER 1 alone) whose SmartAI SPELLHIT row has the
    # creature cast a single CREATE_ITEM at the invoker (SMART_TARGET_ACTION_INVOKER 7): the Dead Mage Hunter 26477's Rifle the
    # Bodies 61832 -> 47096, Mage Hunter Personal Effects 35792 (Rifle the Bodies 11999 / 12000). The item lands at the clicker
    # as the cast's Spell::EffectCreateItem would. NOT kept: the linked row's instant despawn of the body (the npc's script is
    # not installed - the realm leaves the body standing; the click conditions still gate it).
    done = {o['npc'] for o in out}
    hit_creates = collections.defaultdict(list)
    with tempfile.TemporaryDirectory() as directory, tarfile.open(HERE / 'world_script_source_sql.tar.gz') as tar:
        tar.extract('smart_scripts.sql', directory, filter='data')
        for s in sql_rows(Path(directory) / 'smart_scripts.sql', 'smart_scripts'):
            if s['source_type'] == 0 and s['event_type'] == 8 and s['action_type'] == 11 and s['target_type'] == 7 and \
                    s['event_chance'] == 100 and not s['event_phase_mask'] and s['entryorguid'] in rows_by_npc:
                hit_creates[(s['entryorguid'], s['event_param1'])].append(s['action_param1'])
    for npc in sorted(rows_by_npc):
        t = templates.get(npc)
        if npc in done or t is None or t['vehicleid'] or not (t['npcflag'] & 0x01000000 or npc in smart_flagged):
            continue
        for r in sorted(rows_by_npc[npc], key=lambda r: r['spell_id']):
            casts = hit_creates.get((npc, r['spell_id']), [])
            if r['cast_flags'] != 1 or r['user_type'] not in (0, 1) or len(casts) != 1 or r['spell_id'] not in spells:
                continue
            row = spells.get(casts[0])
            if row is None:
                continue
            effects = [k for k in range(3) if row[71 + k]]
            if len(effects) != 1 or row[71 + effects[0]] != 24 or not row[107 + effects[0]] or \
                    (row[86 + effects[0]], row[89 + effects[0]]) not in ((25, 0), (1, 0)) or row[74 + effects[0]] > 1:
                continue
            k = effects[0]
            count = struct.unpack('<i', struct.pack('<I', row[80 + k]))[0] + 1
            cond = plain_conditions(r)
            if cond is None or not 1 <= count <= 20:
                continue
            out.append({'npc': npc, 'spell': r['spell_id'], 'item': row[107 + k], 'count': count, 'hits': [], 'conditions': cond})
            break
    return out


def write_item_clicks(rows):
    lines = ['// 4.1611 the spell clicks that create an item at the clicker {npc, spell, item, count, hit spells, count, {group, kind, quest, negative}};',
             '// generated by tools/local_realm/patch_vehicle_catalog.py.']
    for r in rows:
        conds = ','.join('{%du,%du,%du,%du}' % c for c in r['conditions']) or '{0u,0u,0u,0u}'
        hits = (r['hits'] + [0, 0])[:2]
        lines.append('{%du,%du,%du,%du,{%du,%du},%du,{%s}},' % (r['npc'], r['spell'], r['item'], r['count'], hits[0], hits[1], len(r['conditions']), conds))
    (HERE.parent.parent / 'include/game/local_vehicle_item_clicks_generated.inc').write_text('\n'.join(lines) + '\n')


def write_summon_clicks(rows):
    lines = ['// 4.1251 the spell clicks that summon and board a vehicle {npc, spell, vehicle, durationMs, count, {group, kind, quest, negative}};',
             '// generated by tools/local_realm/patch_vehicle_catalog.py.']
    for r in rows:
        conds = ','.join('{%du,%du,%du,%du}' % c for c in r['conditions']) or '{0u,0u,0u,0u}'
        lines.append('{%du,%du,%du,%du,%du,{%s}},' % (r['npc'], r['spell'], r['vehicle'], r['durationMs'], len(r['conditions']), conds))
    (HERE.parent.parent / 'include/game/local_vehicle_summon_clicks_generated.inc').write_text('\n'.join(lines) + '\n')


# 4.1804 CONDITION_SOURCE_TYPE_CREATURE_TEMPLATE_VEHICLE (16): SmartAI::CheckConditions and VehicleAI::CheckConditions test
# every player passenger against the vehicle template's conditions each second (VEHICLE_CONDITION_CHECK_TIME 1000) and
# ExitVehicle the first one failing them. ConditionTarget 0 is the passenger. Carried for the AIs that run that check: SmartAI,
# a template with neither AIName nor ScriptName on a vehicle kit (FactorySelector's VehicleAI, PERMIT_BASE_SPECIAL), and the
# ScriptNames whose AI derives from VehicleAI without replacing its UpdateAI (zone_dragonblight.cpp npc_wintergarde_gryphon calls
# VehicleAI::UpdateAI; boss_grand_champions.cpp npc_toc5_player_vehicleAI keeps it).
VEHICLE_AI_SCRIPTS = {'npc_wintergarde_gryphon', 'npc_toc5_player_vehicle'}
# the player condition types the runtime's gossipConditionHolds evaluates (local_npc_gossip.inc); 4 / 23 since 4.1804.
VEHICLE_CONDITION_TYPES = {1, 2, 3, 4, 5, 6, 7, 8, 9, 12, 14, 15, 16, 20, 23, 25, 27, 28, 47}


def write_vehicle_conditions(templates, conditions):
    """4.1804 include/game/local_vehicle_conditions_generated.inc {entry, type, else group, negative, value1, value2, value3}."""
    by_entry = collections.defaultdict(list)
    for c in conditions:
        if c['sourcetypeorreferenceid'] == 16:
            by_entry[c['sourceentry']].append(c)
    carried, refused = [], {}
    for entry in sorted(by_entry):
        t = templates.get(entry)
        cs = by_entry[entry]
        if t is None or not t.get('vehicleid'):
            refused[entry] = 'no vehicle template'
        elif not (t.get('ainame') == 'SmartAI' or (not t.get('ainame') and not t.get('scriptname')) or
                  (not t.get('ainame') and t.get('scriptname') in VEHICLE_AI_SCRIPTS)):
            refused[entry] = 'AI without the vehicle condition check'
        elif any(c['conditiontarget'] or c['conditiontypeorreference'] not in VEHICLE_CONDITION_TYPES or c['elsegroup'] > 255 or
                 c['negativecondition'] > 1 for c in cs):
            refused[entry] = 'unsupported vehicle condition'
        else:
            for c in sorted(cs, key=lambda c: (c['elsegroup'], c['conditiontypeorreference'], c['conditionvalue1'])):
                carried.append((entry, c['conditiontypeorreference'], c['elsegroup'], 1 if c['negativecondition'] else 0,
                                c['conditionvalue1'] & 0xffffffff, c['conditionvalue2'] & 0xffffffff, c['conditionvalue3'] & 0xffffffff))
    lines = ['// 4.1804 the vehicle template conditions on player passengers {entry, type, else group, negative, value1, value2, value3};',
             '// generated by tools/local_realm/patch_vehicle_catalog.py.']
    lines += ['{%du,%du,%du,%du,%du,%du,%du},' % row for row in carried]
    (HERE.parent.parent / 'include/game/local_vehicle_conditions_generated.inc').write_text('\n'.join(lines) + '\n')
    return {'vehicles': len({row[0] for row in carried}), 'rows': len(carried), 'refused': {str(k): v for k, v in sorted(refused.items())}}


def write_ride_phases(board, dbc: Path, templates=None):
    """4.1720 the ride spells that carry a SPELL_AURA_PHASE (261) on their caster beside CONTROL_VEHICLE - Gymer's
    55430 (The Storm King's Vengeance 12919: phase 256, where Algar the Chosen and Prince Navarius stand): the
    aura is the rider's while it sits (AuraEffect::HandlePhase; the whole ride aura goes when the rider leaves).
    {ride spell, phase mask}; returns the row count.
    P14 and the summon spells of a boarded summoned vehicle whose ride differs from its boarding's (summoned_vehicle_rides:
    Spell::EffectSummonType casts the summoning effect's own ride) - local_vehicle_summon_rides_generated.inc {summon spell,
    entry, ride spell}; their rides join the phase rows."""
    spells = dbc_rows(dbc / 'Spell.dbc')
    alternates = []
    if templates is not None:
        alternates = [(s, e, ride) for s, e, ride in summoned_vehicle_rides(templates, dbc)
                      if e in board and board[e].get('summoned') and ride != board[e]['spell']]
    lines = ['// P14 the summon spells whose summoned vehicle is ridden with another ride spell than its boarding\'s {summon spell, entry, ride};',
             '// generated by tools/local_realm/patch_vehicle_catalog.py.']
    lines += ['{%du,%du,%du},' % r for r in alternates] or ['{0u,0u,0u},']
    (HERE.parent.parent / 'include/game/local_vehicle_summon_rides_generated.inc').write_text('\n'.join(lines) + '\n')
    rows = []
    for spell in sorted({b['spell'] for b in board.values()} | {ride for _, _, ride in alternates}):
        row = spells.get(spell)
        if row is None:
            continue
        mask = 0
        for k in range(3):
            if row[71 + k] == EFFECT_APPLY_AURA and row[95 + k] == 261 and row[86 + k] == 1 and row[89 + k] == 0:
                mask |= row[110 + k]
        if mask:
            rows.append((spell, mask))
    lines = ['// 4.1720 the ride spells holding a phase aura on their rider {ride spell, phase mask};',
             '// generated by tools/local_realm/patch_vehicle_catalog.py.']
    lines += ['{%du,%du},' % r for r in rows] or ['{0u,0u},']
    (HERE.parent.parent / 'include/game/local_vehicle_ride_phases_generated.inc').write_text('\n'.join(lines) + '\n')
    return len(rows)


def all_boarding(entries, templates, dbc: Path, sources, conditions):
    """boarding() and 4.1226 the summoned vehicles not boarded by a click (flags 2: entered by the summoning
    spell alone, the rider its original caster)."""
    board, refused = boarding(set(entries) | CLICKED_SUMMONED_VEHICLES | creature_summoned_vehicles(templates, dbc), templates, dbc,
                              sources, conditions)
    vehicles, seats = dbc_rows(dbc / 'Vehicle.dbc'), dbc_rows(dbc / 'VehicleSeat.dbc')
    for e, ride in summoned_vehicles(templates, dbc).items():
        if e in board:
            continue
        refused.current = e  # 4.1771
        vehicle = vehicles.get(templates[e]['vehicleid'])
        if vehicle is None:
            refused['summoned: missing Vehicle.dbc row'] += 1
            continue
        local = collections.Counter()
        layout = seat_layout(vehicle, seats, templates[e], local)
        if layout is None:
            refused.update({'summoned: ' + k: v for k, v in local.items()})
            continue
        count, controller, usable, offsets, passengers = layout
        board[e] = {'vehicleId': templates[e]['vehicleid'], 'spell': ride, 'seats': count, 'controller': controller,
                    'durationMs': 0, 'passengers': passengers, 'summoned': True, 'usable': usable, 'offsets': offsets, 'conditions': []}
    # 4.1662 the vehicles a ported script summons and boards itself (SCRIPT_BOARDED_VEHICLES), entered as a summoned one
    # is (flags 2): the Eye of Eternity's Wyrmrest Skytalon (npc_eoe_wyrmrest_skytalon; local_boss_ports_p16k.inc).
    for e, ride in sorted(SCRIPT_BOARDED_VEHICLES.items()):
        if e in board or e not in templates or not templates[e]['vehicleid']:
            continue
        refused.current = e  # 4.1771
        vehicle = vehicles.get(templates[e]['vehicleid'])
        if vehicle is None:
            refused['scripted: missing Vehicle.dbc row'] += 1
            continue
        local = collections.Counter()
        layout = seat_layout(vehicle, seats, templates[e], local)
        if layout is None:
            refused.update({'scripted: ' + k: v for k, v in local.items()})
            continue
        count, controller, usable, offsets, passengers = layout
        board[e] = {'vehicleId': templates[e]['vehicleid'], 'spell': ride, 'seats': count, 'controller': controller,
                    'durationMs': 0, 'passengers': passengers, 'summoned': True, 'usable': usable, 'offsets': offsets, 'conditions': []}
    # 4.1430 the vehicles an item's ride spell boards (item_ride_spells): entered by that use alone, as a summoned one
    # is by its summoning (flags 2) - the Onslaught Warhorse, the Highland Mustang, the Vrykul Harpoon Guns.
    durations = {k: struct.unpack('<i', struct.pack('<I', v[1]))[0] for k, v in dbc_rows(dbc / 'SpellDuration.dbc').items()}
    for item_spell, (ride, vehicles_of) in sorted(item_ride_spells(dbc_rows(dbc / 'Spell.dbc'), durations, conditions).items()):
        for e in vehicles_of:
            if e in board or e not in templates or not templates[e]['vehicleid']:
                continue
            refused.current = e  # 4.1771
            vehicle = vehicles.get(templates[e]['vehicleid'])
            if vehicle is None:
                refused['item ride: missing Vehicle.dbc row'] += 1
                continue
            local = collections.Counter()
            layout = seat_layout(vehicle, seats, templates[e], local)
            if layout is None:
                refused.update({'item ride: ' + k: v for k, v in local.items()})
                continue
            count, controller, usable, offsets, passengers = layout
            ride_ms = durations.get(dbc_rows(dbc / 'Spell.dbc')[ride][40], 0)
            board[e] = {'vehicleId': templates[e]['vehicleid'], 'spell': ride, 'seats': count, 'controller': controller,
                        'durationMs': ride_ms if ride_ms > 0 else 0, 'passengers': passengers, 'summoned': True, 'usable': usable,
                        'offsets': offsets, 'conditions': []}
    # 4.1788 the SmartAI vehicles one of whose rows has the invoker cast a ride spell at the creature itself (smart_invoker_rides,
    # SMART_TARGET_SELF): the generator's AC_PLAYER_RIDE boards the invoker (the runtime's scripted boarding) - Flamebringer
    # 27292 (gossip -> Flamebringer Summon Cue 48606 -> the invoker's Summon Flamebringer 48595; the summon's JUST_SUMMONED ->
    # Ride Flamebringer 48600, CONTROL_VEHICLE at TARGET_UNIT_NEARBY_ENTRY, its condition naming 27292). Entered by that
    # script alone, as a summoned one is (flags 2); a ride spell the click reading refuses (ride_spell) stays refused.
    spell_rows = dbc_rows(dbc / 'Spell.dbc')
    named = collections.defaultdict(set)
    for c in conditions:
        if c['sourcetypeorreferenceid'] == 13 and c['conditiontypeorreference'] == 31 and c['conditionvalue1'] == 3 and not c['negativecondition']:
            named[c['sourceentry']].add(c['conditionvalue2'])
    for e, (ride, target) in sorted(smart_invoker_rides(dbc).items()):
        if e in board or e not in templates or not templates[e]['vehicleid'] or target != 1:
            continue
        refused.current = e
        if not ride_spell(ride, spell_rows, durations, e in named.get(ride, ())):
            refused['smart ride: unsupported ride spell'] += 1
            continue
        vehicle = vehicles.get(templates[e]['vehicleid'])
        if vehicle is None:
            refused['smart ride: missing Vehicle.dbc row'] += 1
            continue
        local = collections.Counter()
        layout = seat_layout(vehicle, seats, templates[e], local)
        if layout is None:
            refused.update({'smart ride: ' + k: v for k, v in local.items()})
            continue
        count, controller, usable, offsets, passengers = layout
        ride_ms = durations.get(spell_rows[ride][40], 0)
        board[e] = {'vehicleId': templates[e]['vehicleid'], 'spell': ride, 'seats': count, 'controller': controller,
                    'durationMs': ride_ms if ride_ms > 0 else 0, 'passengers': passengers, 'summoned': True, 'usable': usable,
                    'offsets': offsets, 'conditions': []}
    return board, refused


# 4.1430 spell_linked_spell: an item's DUMMY at its target whose hit casts the ride (Dangle Wild Carrot 49266 ->
# Ride Highland Mustang 49282 at the Highland Mustang 26472 - the reference names no entry: any creature takes the
# dummy, only a vehicle can be ridden).
# 4.1591 the Spear of Hodir (42769: 56671, a DUMMY at the aimed Wild Wyrm 30275): npc_wild_wyrm's SpellHit flies the wyrm
# to the caster, which casts Player Mount Wyrm (56672) at it; that aura's removal makes the character cast Fight Wyrm
# (56673: CONTROL_VEHICLE at TARGET_UNIT_NEARBY_ENTRY) - here the use boards the wyrm at once (NOT kept: the flight to
# the character and the half-second mount aura).
ITEM_LINKED_RIDES = {49266: (49282, (26472,)), 56671: (56673, (30275,))}
_ITEM_SPELLS = []


def item_uses():
    """item -> its one on-use spell (item_template spelltrigger 0)."""
    if not _ITEM_SPELLS:
        import patch_quest_catalog as quests
        tables = quests.load_tables(HERE / 'world_source_sql.tar.gz', HERE / 'world_script_source_sql.tar.gz')
        out = {}
        for item in tables['item_template']:
            uses = [item[f'spellid_{k}'] for k in range(1, 6) if item[f'spellid_{k}'] > 0 and item[f'spelltrigger_{k}'] == 0]
            if len(uses) == 1:
                out[item['entry']] = uses[0]
        _ITEM_SPELLS.append(out)
    return _ITEM_SPELLS[0]


def item_spells():
    """The on-use spells of item_template (spelltrigger 0)."""
    return set(item_uses().values())


def write_item_rides(dbc: Path, conditions, board):
    """4.1430 include/game/local_vehicle_item_rides_generated.inc: {item, item spell, ride spell, range, vehicle entry x 3}
    of the items whose use boards a vehicle (item_ride_spells) that `board` carries, by item."""
    spells, ranges = dbc_rows(dbc / 'Spell.dbc'), dbc_rows(dbc / 'SpellRange.dbc')
    durations = {k: struct.unpack('<i', struct.pack('<I', v[1]))[0] for k, v in dbc_rows(dbc / 'SpellDuration.dbc').items()}
    rides = item_ride_spells(spells, durations, conditions)
    lines = ['// 4.1430 the items whose use boards a vehicle {item, item spell, ride spell, range, vehicle entry x 3};',
             '// generated by tools/local_realm/patch_vehicle_catalog.py.']
    out = []
    for item, spell in sorted(item_uses().items()):
        if spell not in rides:
            continue
        ride, entries = rides[spell]
        entries = [e for e in entries if e in board][:3]
        if not entries:
            continue
        rng = ranges.get(spells[spell][46])
        reach = max(2.0, min(60.0, as_float(rng[3]))) if rng else 5.0
        entries += [0] * (3 - len(entries))
        lines.append('{%du,%du,%du,%rf,%du,%du,%du},' % (item, spell, ride, float(reach), *entries))
        out.append(item)
    (HERE.parent.parent / 'include/game/local_vehicle_item_rides_generated.inc').write_text('\n'.join(lines) + '\n')
    return out


def item_ride_spells(spells, durations, conditions):
    """4.1430 item spell -> (ride spell, vehicle entries): an item's on-use spell that is a ride spell (ride_spell:
    CONTROL_VEHICLE at the explicit unit or at TARGET_UNIT_NEARBY_ENTRY) whose cast (17) or implicit-target (13)
    conditions name the creature entries (CONDITION_OBJECT_ENTRY_GUID, TYPEID_UNIT), and ITEM_LINKED_RIDES."""
    named = collections.defaultdict(list)
    for c in conditions or ():
        if c['sourcetypeorreferenceid'] in (13, 17) and c['conditiontypeorreference'] == 31 and c['conditionvalue1'] == 3 and \
                c['conditionvalue2'] and not c['negativecondition'] and c['conditionvalue2'] not in named[c['sourceentry']]:
            named[c['sourceentry']].append(c['conditionvalue2'])
    out = {}
    for spell in sorted(item_spells()):
        if spell in ITEM_LINKED_RIDES:
            out[spell] = ITEM_LINKED_RIDES[spell]
        elif named.get(spell) and ride_spell(spell, spells, durations, True):
            out[spell] = (spell, tuple(named[spell]))
    return out


KIT_MAGIC, KIT_WIDTH, KIT_ABILITIES = b'WPVKIT2\0', 360, 6  # 4.1227 + u32 hit entry, u32 credit entry per ability
EFFECT_SCHOOL_DAMAGE, EFFECT_TRIGGER_MISSILE = 2, 32
TARGET_DEST_TRAJ, TARGET_DEST_DEST = 89, 87
MOVEMENT_GRAVITY = 19.29110527038574
POWER_ENERGY = 3
POWER_MANA = 0  # 4.1505
# 4.1614 a kit ability's longest cooldown (the catalog loader's limit; was 60 s): Spell.dbc's recovery up to ten minutes.
MAX_VEHICLE_COOLDOWN_MS = 600000
SPELL_INTERRUPT_FLAG_MOVEMENT = 0x08  # 4.1505
MAX_VEHICLE_CAST_MS = 10000  # 4.1505 the runtime's vehicle cast limit
# 4.1505 entry -> the hull creature's mana (CreatureBaseStats::GenerateMana: ceil(BaseMana * ModMana) at MinLevel) for the
# templates whose power is mana: a mana class (paladin 2, mage 8) and no Vehicle.dbc PowerDisplay (Vehicle::Install sets
# that display's power type instead). Filled by patch().
HULL_MANA = {}
HULL_ENERGY = 100  # 4.1812 an energy hull's maximum (Unit::GetCreatePowers(POWER_ENERGY); the kits' default maxPower)
MANA_REGEN_PER_TICK = 17  # 4.1505 Creature::Regenerate(POWER_MANA) of a controlled creature: Spirit / 5 + 17, Spirit 0
SCHOOL_MASK = 0x7f


# 4.1252 the Argent Tournament mounts' ported abilities: the ability spell -> the damage spell its SpellScript has
# the rider cast at the hit unit (spell_gen_break_shield: Shield-Breaker 62575 -> 62626, 2000; spell_gen_mounted_charge:
# Charge 62960 -> the charging effect 63661 -> 62874, 8500, the mount charging to the target). The runtime keys the
# script parts (the defend layer the hit removes, the charge, its miss) by the ability spell.
PORTED_ABILITIES = {62575: 62626, 62960: 62874,
                    # 4.1533 the same scripts on the Campaign Warhorse (33531: spell_gen_break_shield's
                    # SPELL_BREAK_SHIELD_TRIGGER_CAMPAING_WARHORSE 64595 -> SPELL_BREAK_SHIELD_DAMAGE_10K 64590; its bar's
                    # charging effect 62563, SPELL_CHARGE_CHARGING_EFFECT_45K_1 -> SPELL_CHARGE_DAMAGE_45K 64591) and on the
                    # Trial of the Champion mounts (35644 / 36558: SPELL_CHARGE_TRIGGER_TRIAL_CHAMPION 68282 -> the charging
                    # effect 68284 -> SPELL_CHARGE_DAMAGE_20K 68498).
                    64595: 64590, 62563: 64591, 68282: 68498}
# 4.1255 the vehicle scripts the runtime ports (npc_wintergarde_gryphon: its villager seat, the quest abilities below),
# the vehicles a wild summon places that their spell click boards (the Wintergarde Gryphon of the Gryphon Whistle),
# and the ported quest abilities: spell_q12237_rescue_villager (48363) and spell_q12237_drop_off_villager (48397).
PORTED_VEHICLE_SCRIPTS = {'npc_wintergarde_gryphon', 'npc_frosthound', 'npc_infra_green_bomber_generic', 'npc_preparations_for_war_vehicle',  # R6 F8 PortInfraGreenBomber / PortPreparationsForWar
                          'npc_hyldsmeet_protodrake'}  # 4.1781 PortHyldsmeetProtodrake: its drakerider again 5 min after it left
# 4.1333 the ported vehicle scripts that walk their vehicle themselves (npc_escortAI): its rider only sits.
AI_DRIVEN_VEHICLE_SCRIPTS = {'npc_frosthound', 'npc_wild_wyrm', 'npc_infra_green_bomber_generic', 'npc_preparations_for_war_vehicle',  # 4.1591 npc_wild_wyrm: its waypoint path flies the rider
                             'npc_pilgrims_bounty_chair'}  # 4.1598 PassengerBoarded: SetClientControl(me, 0) - the rider only sits
CLICKED_SUMMONED_VEHICLES = {27258}
# 4.1682 SmartAI actions that move the creature itself (SMART_ACTION_WP_START, MOVE_TO_POS, START_CLOSEST_WAYPOINT).
SMART_SELF_MOVE_ACTIONS = {53, 69, 113}
SMART_EVENT_PASSENGER_BOARDED, SMART_EVENT_LINK = 27, 61


@functools.lru_cache(maxsize=None)
def smart_driven_vehicles():
    """4.1682 the SmartAI creatures (smart_scripts source_type 0) whose PASSENGER_BOARDED row, or a row its link chain
    reaches, starts their own movement aimed at themselves (target SELF): SmartScript walks such a vehicle along its
    path while the character sits in it (King Jokkum 30331: 'On Passenger boarded - Start WP')."""
    out = set()
    with tempfile.TemporaryDirectory() as directory, tarfile.open(HERE / 'world_script_source_sql.tar.gz') as tar:
        tar.extract('smart_scripts.sql', directory, filter='data')
        rows = collections.defaultdict(dict)
        for r in sql_rows(Path(directory) / 'smart_scripts.sql', 'smart_scripts'):
            if r['source_type'] == 0 and r['entryorguid'] > 0:
                rows[r['entryorguid']][r['id']] = r
    for entry, by_id in rows.items():
        for r in by_id.values():
            if r['event_type'] != SMART_EVENT_PASSENGER_BOARDED:
                continue
            seen, row = set(), r
            while row is not None and row['id'] not in seen:
                seen.add(row['id'])
                if row['action_type'] in SMART_SELF_MOVE_ACTIONS and row['target_type'] in (0, 1):
                    out.add(entry)
                    break
                nxt = by_id.get(row['link']) if row['link'] else None
                row = nxt if nxt is not None and nxt['event_type'] == SMART_EVENT_LINK else None
    return frozenset(out)
# 4.1662 entry -> ride spell of the vehicles a ported creature script summons and boards a character into
# (eoe::summonSkytalon: Ride Red Dragon Buddy 56071, the CONTROL_VEHICLE aura spell_wyrmrest_skytalon_ride_red_dragon_buddy_trigger casts).
SCRIPT_BOARDED_VEHICLES = {30161: 56071,
                           # 4.1716 the Oculus drakes (npc_oculus_drake::IsSummonedBy's Ride ... Drake Que 49427 / 49459 / 49463:
                           # the periodic trigger's tick has the summoner cast the ride 49346 / 49460 / 49464 at the drake); the
                           # essence's use summons and boards it (patch_quest_catalog.py SCRIPTED_ITEM_RECORDS, creatureVehicle).
                           27692: 49346, 27755: 49460, 27756: 49464,
                           # 4.1900 the Mutated Abomination (spell_putricide_mutated_transformation: the summoner casts
                           # VEHICLE_SPELL_RIDE_HARDCODED 46598 at it; local_boss_ports_icc2.inc putricideDrinkMe)
                           37672: 46598, 38285: 46598}
# 4.1900 boarded templates whose hull does not regenerate its power (Abomination Vehicle Power Drain 70385: MOD_POWER_REGEN_PERCENT
# -100 of energy): the kit's regen 0.
NO_REGEN_HULLS = {37672, 38285,
                  # P16 the Icecrown gunship cannons (their creature_template_addon Heat Drain 69470: MOD_POWER_REGEN_PERCENT -100 of
                  # energy - the "heat" the runtime's Heat Drain and Overheat ticks take off, local_vehicle_scenes.inc)
                  36838, 36839}
# P16 boss_icecrown_gunship_battle's cannon spells (spell_igb_cannon_blast / spell_igb_incinerating_blast): a TRAJ missile
# whose script heats the cannon (Cannon Blast: the ENERGIZE at OnCast, Overheat at 100) or spends the heat (Incinerating Blast:
# its damage 1000 + (heat - 10)^2 * 8). Scripted abilities 30 / 31 of the runtime (local_vehicle_scenes.inc); cost and cooldown
# the spell's own (Incinerating Blast 10 energy, 1.5 s; Cannon Blast 0.5 s).
IGB_CANNON_ABILITIES = {69399: 30, 70172: 30, 69401: 31, 70174: 31}
PORTED_QUEST_ABILITIES = {48363: 5.0, 48397: 10.0, 49550: 60.0}  # 4.1430 Call Out Injured Soldier (the runtime's 49554 summon)
# 4.1754 spell -> the one creature entry whose SmartAI SPELLHIT hears an unscripted SCRIPT_EFFECT (77) at the caster's area
# (TARGET_SRC_CASTER 22 / TARGET_UNIT_SRC_AREA_ENTRY 7, no implicit-target conditions): Spell::EffectScriptEffect does
# nothing; the hit units' SmartScript SPELLHIT rows answer it. The Steel Gate Flying Machine's (24418) Grappling Hook 43770
# (radius 30 yd) at the Sacks of Relics (24439: I've Got a Flying Machine! 11390 - their SPELLHIT credits the invoker,
# SMART_ACTION_CALL_KILLEDMONSTER). Carried as a quest ability (hitEntry, no creditEntry: the creature's script credits).
# NOT kept: every sack within the radius hears it in AC; the runtime's quest ability hits the nearest one.
AREA_HEARD_ABILITIES = {43770: 24439}
TOURNAMENT_DEFEND = 62552
# 4.1533 the Trial of the Champion mounts' Defend (66482, spell_gen_defend): the same effects as 62552 (the -30 %
# MOD_DAMAGE_PERCENT_TAKEN layer on the mount, three stacks); the runtime keeps it as the 62552 layer.
TOURNAMENT_DEFEND_TOC = 66482
# 4.1356 Refresh Mount (the Argent Tournament mounts' 64077): HEAL_PCT (136) 100 at TARGET_UNIT_VEHICLE - the mount
# healed to full (Spell::EffectHealPct, no bonus); the runtime keys it by the spell like Defend.
REFRESH_MOUNT = 64077


NPC_CAST_ABILITY = 0xFFFFFFFF  # 4.1427 an ability's hitEntry: the hull casts the spell as a creature (kLocalVehicleNpcCastAbility)
# 4.1430 an ability's hitEntry: a delivery (kLocalVehicleDeliveryAbility) - its creditEntry for the driver where the
# spell's focus, area group and nearby entry allow (local_vehicle_deliveries_generated.inc carries those by spell).
DELIVERY_ABILITY = 0xFFFFFFFE
MAX_DELIVERY_PLACES = 4
# The delivery SpellScripts the runtime ports: flags 1 - the rider leaves the vehicle (spell_handover_reins:
# RemoveAura of the Onslaught Riding Crop's ride), 2 - the hull despawns (spell_shredder_delivery: DespawnOrUnsummon).
# 4.1576 54420: spell_deliver_gryphon (You'll Need a Gryphon) - ExitVehicle of the rider and RemoveAura of the parachute and of
# the Onslaught Gryphon ride 49641, i.e. flags 1; its SummonCreature of the Captured Onslaught Gryphon 29415 (a one-minute
# decoration at 7434.7, 4213.3) is NOT reproduced.
DELIVERY_SCRIPTS = {48297: 1, 48610: 2, 54420: 1}
# 4.1436 spells whose SpellScript is a delivery of its own: spell_q13280_13283_plant_battle_standard - the DUMMY's hit
# (TARGET_UNIT_SRC_AREA_ENTRY, nothing named) gives passenger 0 (the driver) KilledMonsterCredit(31766) at the spell
# focus (the summit's Battle Standard spot): spell -> credit entry.
SCRIPTED_DELIVERIES = {59643: 31766, 4338: 31766}
# 4.1436 abilities whose SpellScript the runtime ports (include/game/local_vehicle_scenes.inc): spell -> script id, the
# kit ability's creditEntry beside hitEntry SCRIPTED_ABILITY. 1: Icefang's Flaming Arrow (spell_q12851_going_bearback).
SCRIPTED_ABILITY = 0xFFFFFFFD
# 4.1543 2: Soo-holu's Flurry of Claws (spell_gen_flurry_of_claws), 3: the Water Terror's Crashing Wave (spell_crashing_wave).
# 4.1548 4: the siege vehicles' Ram - no SpellScript, Spell.dbc's own effects (KNOCK_BACK and SCHOOL_DAMAGE at
# TARGET_UNIT_CONE_ENEMY_104, WMO_DAMAGE at TARGET_DEST_CASTER_FRONT + TARGET_GAMEOBJECT_DEST_AREA or at
# TARGET_GAMEOBJECT_CONE): the Wintergrasp Demolisher's 54107, the Wintergrasp Siege Engines' 54109, the Strand of the
# Ancients Demolisher's 60206, Ulduar's Salvaged Demolisher 62308 and Salvaged Siege Engine 62345, Isle of Conquest's
# Demolishers 67441 / 67442 and Siege Engines 67796 / 67816. ability_of refuses the WMO_DAMAGE shape; the runtime keeps
# the effects by spell (include/game/local_vehicle_scenes.inc kLocalVehicleRams).
VEHICLE_RAMS = (54107, 54109, 60206, 62308, 62345, 67441, 67442, 67796, 67816)
# 4.1586 5: the Iron Rune Construct's Rocket Jump (44498: the hull's own SmartAI SPELLHIT at the focus it placed, the jump path
# casting the credit), 6: the Freed Proto-Drake's Ice Lance (55046: a DUMMY at the aimed unit, npc_brunnhildar_prisoner's
# SpellHit) - include/game/local_vehicle_scenes.inc.
# 4.1591 7: the Wild Wyrm's bar (Thrusting Hodir's Spear 13003): Grab On 60533, Dodge Claws 56704, Thrust Spear 56690,
# Mighty Spear Thrust 60586, Pry Jaws Open 56706, Fatal Strike 60587 - their SpellScripts (spell_grab_on,
# spell_loosen_grip, spell_fatal_strike) and npc_wild_wyrm's phases are the hull's port (PortWildWyrm,
# local_creature_ports_quests.inc), which hears the spell as the hull's own SpellHit.
WILD_WYRM_SPELLS = (60533, 56704, 56690, 60586, 56706, 60587)
# 4.1598 the Pilgrim's Bounty chairs' bar (npc_pilgrims_bounty_chair's creature_template_spell): Pass The Turkey /
# Stuffing / Pie / Cranberries / Sweet Potatoes (spell_pilgrims_bounty_pass_generic) and the five Feast On spells
# (spell_pilgrims_bounty_feast_on_generic) - local_vehicle_scenes.inc script 8.
PILGRIMS_BOUNTY_SPELLS = (66250, 66259, 66260, 66261, 66262, 61784, 61785, 61786, 61787, 61788)
# 4.1663 10: the area strikes (local_vehicle_scenes.inc kLocalVehicleAreaStrikes) - Furious Charge 52311 (JUMP_DEST ahead,
# then 52305 at the conditions' Sparktouched entries), Trample 52603 (the conditions' Disciple of Mam'toth, Tampered
# 52607), Mammoth Trample 46317, Trample 48783 and Steam Rush 62346 / 67797 (CHARGE_DEST ahead after its trigger's cone
# and, at the Isle of Conquest, its WMO_DAMAGE); 11: the charges at the aimed unit (kLocalVehicleCharges) - Mammoth
# Charge 46315, Charge 51756 / 54460, Rushing Charge 52601.
# 4.1720 and Gymer's Smash 55426 (29884; SCHOOL_DAMAGE at TARGET_DEST_CASTER_FRONT + TARGET_UNIT_DEST_AREA_ENEMY: 12 yd
# around the point 12 yd ahead).
VEHICLE_AREA_STRIKES = (52311, 52603, 46317, 48783, 62346, 67797, 55426)
# P14 and Nergeld's (30403) Punch 56746 (SCHOOL_DAMAGE at TARGET_DEST_CASTER + TARGET_UNIT_DEST_AREA_ENEMY, 3 yd) and Stomp 56747
# (SCHOOL_DAMAGE and a 1 s MOD_STUN at TARGET_DEST_CASTER_FRONT + TARGET_UNIT_DEST_AREA_ENTRY, 15 yd around the point 15 yd ahead):
# their damage effects' implicit-target conditions name the Vargul Assailant 30471, the Grimmr Hound 30432 and Dr. Terrible 30404.
VEHICLE_AREA_STRIKES += (56746, 56747)
# P14 and Kartak the Abominable's (28116, Kartak's Rampage 12703) Head Smash 52316 (WEAPON_PERCENT_DAMAGE 145 % in the 24 degree,
# 15 yd cone, TARGET_UNIT_CONE_ENEMY_24) and Violent Crash 52271 (SCHOOL_DAMAGE and a 4 s MOD_STUN at TARGET_DEST_CASTER +
# TARGET_UNIT_DEST_AREA_ENTRY, 10 yd, 0.5 s cast), both at the conditions' Sparktouched Warrior 28111 / Oracle 28112; the Njorndar
# Proto-Drake's (30564, Vile Like Fire! 13071) Strafe Jotunheim Building 7769 (DUMMY at TARGET_UNIT_CONE_ENTRY, 80 yd: the Kill
# Credit Bunnies 30576 in the cone hear it - their SmartAI SPELLHIT's kill credit).
VEHICLE_AREA_STRIKES += (52316, 52271, 7769)
# P15 Stormhoof's (30388, Changing the Wind's Course 13058) Storm Call 56897 (PERSISTENT_AREA_AURA PERIODIC_DAMAGE 2200 for 5 s, 10 yd at the hull).
VEHICLE_AREA_STRIKES += (56897,)
VEHICLE_CHARGES = (46315, 51756, 52601, 54460)
# 4.1716 13: the Oculus drakes' bar (npc_oculus_drake; local_creature_ports_oculus.inc PortOculusDrake::useAbility) - Emerald:
# Leeching Poison 50328, Touch the Nightmare 50341 (spell_oculus_touch_the_nightmare), Dream Funnel 50344
# (spell_oculus_dream_funnel_aura); Amber: Shock Lance 49840 (spell_oculus_shock_lance), Stop Time 49838
# (spell_oculus_stop_time_aura), Temporal Rift 49592 (spell_oculus_temporal_rift_aura); Ruby: Searing Wrath 50232, Evasive
# Maneuvers 50240 (spell_oculus_evasive_maneuvers_aura), Martyr 50253.
OCULUS_DRAKE_SPELLS = (50328, 50341, 50344, 49840, 49838, 49592, 50232, 50240, 50253)
# 4.1716 npc_oculus_drake::UpdateAI's JustSummoned: Mage-Lord Urom DONE sets m_spells[5] (the bar's sixth slot) - the kit
# carries it, the port refuses it before Urom.
SCRIPT_BAR_SLOTS = {27692: {5: 50344}, 27755: {5: 49592}, 27756: {5: 50253}}
# P14 the Salvaged Demolisher's Hurl Pyrite 62490: its TRIGGER_MISSILE 62489 (54000 fire around the landing point) beside a
# TRIGGER_SPELL of Remove Pyrite 62474 (spell_linked_spell 62490 -> 62474 too): POWER_BURN 5 energy of TARGET_UNIT_PASSENGER_1, the
# Demolisher Mechanic Seat - the runtime's kLocalVehicleSeatBurns burns it at the launch (spell -> seat, amount).
SEAT_BURN_MISSILES = {62490: (1, 5)}
SCRIPTED_VEHICLE_ABILITIES = {54897: 1, 53032: 2, 57652: 3, **{spell: 4 for spell in VEHICLE_RAMS}, 44498: 5, 55046: 6,
                              **{spell: 7 for spell in WILD_WYRM_SPELLS}, **{spell: 8 for spell in PILGRIMS_BOUNTY_SPELLS},
                              52362: 9, 58562: 9, 52588: 9,
                              **{spell: 10 for spell in VEHICLE_AREA_STRIKES}, **{spell: 11 for spell in VEHICLE_CHARGES}, 62863: 12,
                              **{spell: 13 for spell in OCULUS_DRAKE_SPELLS},
                              47939: 14, 47454: 15,
                              # P14 the Flame Leviathan siege vehicles (boss_flame_leviathan.cpp): 16 Load into Catapult 64414 (the
                              # Demolisher Mechanic Seat's rider rides the Demolisher's catapult seat 3, spell_load_into_catapult_aura's
                              # Passenger Loaded 62340), 17 Throw Passenger 62324 (spell_vehicle_throw_passenger).
                              64414: 16, 62324: 17,
                              # 4.1900 29 the Horde Siege Tank's Rescue Injured Soldier 47962 (spell_q11652_rescue_injured_soldier /
                              # spell_q11652_soldier_rescued, 2026_08_09_03: the soldier boards a free seat, the driver gets 27109).
                              47962: 29,
                              # P14 18 Grab Crate 62479 (spell_vehicle_grab_pyrite: Liquid Pyrite 62496 -> Reload Ammo 62473, 25
                              # energy to the seat and its Demolisher), 19 Increased Speed 62471 (+100 % run speed on the Demolisher
                              # for 20 s, POWER_BURN 25 of its energy).
                              62479: 18, 62471: 19,
                              # P14 20 the Salvaged Chopper's First Aid Kit 64660: OBS_MOD_HEALTH 30 % a second for 4 s on
                              # TARGET_UNIT_PASSENGER_1 (its rear seat's character).
                              64660: 20,
                              # 4.1900 21 the Mutated Abomination's bar (local_boss_ports_icc2.inc PortMutatedAbomination::useAbility):
                              # Eat Ooze 70360 / 72527, Regurgitated Ooze 70539, Mutated Slash 70542, Unholy Infusion 71516.
                              70360: 21, 72527: 21, 70539: 21, 70542: 21, 71516: 21,
                              # P14 22 the devours (local_vehicle_scenes.inc kLocalVehicleDevours): Devour Ghoul 50430
                              # (spell_dragonblight_devour_ghoul: a Wastes Scavenger rides the Wyrmrest Vanquisher, 20000 damage,
                              # Nourishment at the expiry) and Devour Humanoid 53110 (spell_q12779_an_end_to_all_things: a Scarlet
                              # crusader rides the Frostbrood Vanquisher, its health funnel, killed at the expiry).
                              50430: 22, 53110: 22,
                              # P14 23 the channeled cones (kLocalVehicleChannels): Flame Fury 50348 (the Wyrmrest Vanquisher's
                              # 1.7 s cast, then PERIODIC_DAMAGE on the Wastes Scavengers in its 40 yd cone for 8 s).
                              50348: 23,
                              # P14 24 / 25 Gymer's Grab 55516 and Gymer's Throw 55421 (spell_q12919_gymers_grab / _throw: a
                              # creature of the condition's entries rides seat 1 stunned, the throw drops it and Vargul
                              # Explosion 55571 hits the entries within 50 yd of it 1 s later).
                              55516: 24, 55421: 25,
                              # P14 26 the Tamed Jormungar's Submerge 56504 / Emerge 56508 (spell_q13007_iron_colossus: the
                              # submerged bar of SCRIPT_BARS, Ground Slam 61673 immunity while submerged).
                              56504: 26, 56508: 26,
                              # P14 27 / 28 Prince Arthas Menethil's (32326) Parry 60617 (the 2 s one-charge parry whose parried
                              # hit gives Energize 60628's 25 % mana; spell_proc HitMask PROC_HIT_PARRY) and Annihilate 60642
                              # (JUMP to the aimed enemy, WEAPON_DAMAGE 400000, MOD_STUN 6 s).
                              60617: 27, 60642: 28,
                              # P14 33 Burst of Speed 57493 (the Njorndar Proto-Drake's MOD_FLIGHT_SPEED_NOT_STACKING 100 %, 8 s),
                              # 34 Boulder Throw 52272 (Kartak: the driver's ground point), 35 Consume Gorloc 52274 (Kartak),
                              # 36 Iron Chain 58203 (the Lithe Stalker's chain on a Scourge Bomb), 37 Gather Snow 56750 (Snorri at a
                              # Snowdrift), 38 Molten Fury 52812 (the Flamebringer at Thane Torvald Eriksson) - local_vehicle_scenes.inc.
                              57493: 33, 52272: 34, 52274: 35, 58203: 36, 56750: 37, 52812: 38}  # 4.1762 14: Xink's Shredder's Gather Lumber (Coldwind Tree 188539 within 5 yd -> CREATE_ITEM Coldwind Lumber 36733 at the master)  # 4.1669 12: the tournament mounts' Duel (spell_gen_tournament_duel -> Mounted Duel 62875); 4.1614 9: the summoning bar spells (local_vehicle_scenes.inc kLocalVehicleSummons); 4.1655 52588 the Scarlet Cannon's Skeletal Gryphon Escape
# 4.1543 an ability's hitEntry: a destination ability (kLocalVehicleDestinationAbility) - the driver picks a ground point
# (the client's targeting circle) and the hull jumps there and / or casts the impact there (the generator report's
# vehicleDestinations: spell -> [jump, impact]); creditEntry the impact spell, DESTINATION_JUMP set when the hull jumps.
DESTINATION_ABILITY = 0xFFFFFFFC
DESTINATION_JUMP = 0x80000000
# P14 an ability's hitEntry: a missile whose impact is a ground aura (kLocalVehicleGroundImpactAbility) - Spell::EffectTriggerMissileSpell
# casts the triggered PERSISTENT_AREA_AURA at the landing point (TARGET_DEST_DEST), whose dynamic object puts its PERIODIC_DAMAGE
# on the units inside (DynObjAura::FillTargetMap) for the aura's duration: the ability's damage is the per-tick roll's middle,
# its area the aura's radius, its creditEntry the zone's timing - GROUND_TICK_SHIFT up the amplitude in ms, below it the
# duration in units of GROUND_DURATION_UNIT ms.
GROUND_IMPACT_ABILITY = 0xFFFFFFFB
GROUND_TICK_SHIFT = 16
GROUND_DURATION_UNIT = 100
EFFECT_PERSISTENT_AREA_AURA, EFFECT_ACTIVATE_OBJECT, AURA_PERIODIC_DAMAGE = 27, 86, 3
# P14 SpellDuration.dbc (id -> base ms), set by vehicle_kits for ability_of's ground impacts.
SPELL_DURATIONS = {}
# script id -> the credit entries it gives (patch_quest_catalog.py's vehicle credits).
# 4.1762 script id -> the items it creates at the driver (patch_quest_catalog.py's vehicle items).
SCRIPTED_ABILITY_ITEMS = {14: (36733,)}
SCRIPTED_ABILITY_CREDITS = {1: (29595, 29597), 7: (30415,), 8: (34806,), 29: (27109,)}  # 4.1598 8: Spirit of Sharing 61849 (KILL_CREDIT 34806)  # 4.1591 7: Wyrm Kill Credit 56703 (KILL_CREDIT 30415 at the master)
# 4.1580 a quest ability's creditEntry bit: the ability kills the creature it hits (kLocalVehicleAbilityKills).
QUEST_ABILITY_KILLS = 0x80000000
DELIVERY_CONTEXT = {'scripted': set(), 'scriptRows': set(), 'focus': {}}


def load_delivery_context():
    """4.1430 the SpellScript owners, the spells with spell_scripts rows and the spell focus spawns (focus id -> places,
    as patch_quest_catalog.py's item uses read them: map, position, radius data1)."""
    import patch_quest_catalog as quests
    from generate_npc_spell_profiles import spell_script_names
    DELIVERY_CONTEXT['scripted'] = set(spell_script_names())
    tables = quests.load_tables(HERE / 'world_source_sql.tar.gz', HERE / 'world_script_source_sql.tar.gz')
    with tempfile.TemporaryDirectory() as directory, tarfile.open(HERE / 'spell_script_source_sql.tar.gz') as tar:
        tar.extract('spell_scripts.sql', directory, filter='data')
        DELIVERY_CONTEXT['scriptRows'] = {r['id'] & 0xffffff for r in sql_rows(Path(directory) / 'spell_scripts.sql', 'spell_scripts')}
    templates = {r['entry']: r for r in tables['gameobject_template']}
    focus = collections.defaultdict(list)
    for spawn in sorted(tables['gameobject'], key=lambda r: r['guid']):
        t = templates.get(spawn['id'])
        if t and t['type'] == 8 and t['data0'] and spawn['spawnmask'] & 1:
            focus[t['data0']].append({'mapId': spawn['map'], 'x': round(spawn['position_x'], 3), 'y': round(spawn['position_y'], 3),
                                      'z': round(spawn['position_z'], 3), 'radius': float(max(1, min(t['data1'] or 10, 50)))})
    DELIVERY_CONTEXT['focus'] = dict(focus)


def write_deliveries(kits):
    """4.1430 include/game/local_vehicle_deliveries_generated.inc: {spell, credit entry, hit entry (0: none), range,
    AreaGroupId, flags (DELIVERY_SCRIPTS), place count, {map, x, y, z, radius} x 4} of the kits' delivery abilities, by spell."""
    rows = {}
    for kit in kits.values():
        for a in kit['abilities']:
            if a is not None and a.get('hitEntry') == DELIVERY_ABILITY:
                rows[a['spell']] = a
    lines = ['// 4.1430 the vehicle delivery abilities {spell, credit, hitEntry, range, areaGroup, flags, places, {map, x, y, z, radius} x 4};',
             '// generated by tools/local_realm/patch_vehicle_catalog.py.']
    for spell in sorted(rows):
        a, d = rows[spell], rows[spell]['delivery']
        places = d['places'] + [{'mapId': 0, 'x': 0.0, 'y': 0.0, 'z': 0.0, 'radius': 0.0}] * (MAX_DELIVERY_PLACES - len(d['places']))
        lines.append('{%du,%du,%du,%rf,%du,%du,%du,{%s}},' % (
            spell, a['creditEntry'], d['hitEntry'], float(a['range']), d['areaGroup'], d['flags'], len(d['places']),
            ','.join('{%du,%rf,%rf,%rf,%rf}' % (p['mapId'], float(p['x']), float(p['y']), float(p['z']), float(p['radius'])) for p in places)))
    (HERE.parent.parent / 'include/game/local_vehicle_deliveries_generated.inc').write_text('\n'.join(lines) + '\n')
    return sorted(rows)


HEARD_SPELLHITS = set()


def heard_spellhits():
    """4.1812 (creature entry, spell) of the SmartAI SPELLHIT rows (source_type 0, event 8, a spell in event_param1)."""
    if not HEARD_SPELLHITS:
        with tempfile.TemporaryDirectory() as directory, tarfile.open(HERE / 'world_script_source_sql.tar.gz') as tar:
            tar.extract('smart_scripts.sql', directory, filter='data')
            for r in sql_rows(Path(directory) / 'smart_scripts.sql', 'smart_scripts'):
                if r['source_type'] == 0 and r['entryorguid'] > 0 and r['event_type'] == 8 and r['event_param1']:
                    HEARD_SPELLHITS.add((r['entryorguid'], r['event_param1']))
        HEARD_SPELLHITS.add((0, 0))
    return HEARD_SPELLHITS


def write_heard_spells(kits):
    """4.1812 include/game/local_vehicle_heard_spells_generated.inc: {ability spell, the spell its creature hears,
    4.1815 the aura's first tick in ms}."""
    rows = {}
    for kit in kits.values():
        for a in kit['abilities']:
            if a is not None and a.get('heard'):
                rows[a['spell']] = (a['heard'], a.get('heardDelayMs', 0))
    lines = ['// 4.1812 the vehicle quest abilities whose creature hears their periodic trigger {ability spell, heard spell,',
             '// 4.1815 first tick ms}; generated by tools/local_realm/patch_vehicle_catalog.py.']
    lines += ['{%du,%du,%du},' % (spell, rows[spell][0], rows[spell][1]) for spell in sorted(rows)]
    (HERE.parent.parent / 'include/game/local_vehicle_heard_spells_generated.inc').write_text('\n'.join(lines) + '\n')
    return sorted(rows)


INERT_MISSILE_DUMMIES = {59733}  # 4.1711 reviewed against AzerothCore 4e80596: no hearer of the DUMMY


def ability_of(spell, dbc_tables, controller, hit_targets=None, any_target=True, extended=True):
    """One vehicle ability (dict) from a creature_template_spell spell, or the refusal reason."""
    spells, ranges, radii, casts = dbc_tables
    row = spells.get(spell)
    if row is None:
        return 'missing spell'
    if spell in IGB_CANNON_ABILITIES:  # P16
        return {'spell': spell, 'cost': row[42], 'cooldown': max(row[29], row[30], 100), 'seatMask': 1 << controller,
                'powerType': 1 if row[42] else 0, 'interrupt': 0, 'castMs': 0, 'radius': 0.5, 'damage': 0, 'school': 1, 'range': 5.0,
                'speed': 0.0, 'gravity': 0.0, 'lifetime': 0, 'area': 0.0, 'hitEntry': SCRIPTED_ABILITY,
                'creditEntry': IGB_CANNON_ABILITIES[spell]}
    if spell in PORTED_QUEST_ABILITIES:
        return {'spell': spell, 'cost': 0, 'cooldown': max(row[29], row[30], 100), 'seatMask': 1 << controller, 'powerType': 0,
                'interrupt': 1, 'castMs': 0, 'radius': 0.5, 'damage': 0, 'school': 1, 'range': PORTED_QUEST_ABILITIES[spell], 'speed': 0.0,
                'gravity': 0.0, 'lifetime': 0, 'area': 0.0}
    if spell == REFRESH_MOUNT:
        effects = [(row[71 + k], row[86 + k], row[89 + k]) for k in range(3) if row[71 + k]]
        if effects != [(136, 94, 0)] or as_int(row[80]) + 1 != 100 or casts.get(row[28], (0, 0))[1] or row[42]:
            return 'shape'
        return {'spell': spell, 'cost': 0, 'cooldown': min(60000, max(row[29], row[30], 100)), 'seatMask': 1 << controller, 'powerType': 0,
                'interrupt': 1, 'castMs': 0, 'radius': 0.5, 'damage': 0, 'school': 1, 'range': 5.0, 'speed': 0.0, 'gravity': 0.0,
                'lifetime': 0, 'area': 0.0}
    if spell in (TOURNAMENT_DEFEND, TOURNAMENT_DEFEND_TOC):
        # 4.1253 spell_gen_defend: a Defend layer on the mount (the runtime keeps the layers, local_gameplay.cpp)
        return {'spell': spell, 'cost': 0, 'cooldown': max(row[29], row[30], 100), 'seatMask': 1 << controller, 'powerType': 0,
                'interrupt': 1, 'castMs': 0, 'radius': 0.5, 'damage': 0, 'school': 1, 'range': 5.0, 'speed': 0.0, 'gravity': 0.0,
                'lifetime': 0, 'area': 0.0}
    if spell in PORTED_ABILITIES:
        hit = spells.get(PORTED_ABILITIES[spell])
        rng = ranges.get(row[46])
        if hit is None or casts.get(row[28], (0, 0))[1] or rng is None:
            return 'ported ability'
        return {'spell': spell, 'cost': 0, 'cooldown': max(row[29], row[30], 100), 'seatMask': 1 << controller, 'powerType': 0,
                'interrupt': 1, 'castMs': 0, 'radius': 0.5, 'damage': as_int(hit[80]) + 1, 'school': hit[225] or 1,
                'range': min(60.0, as_float(rng[3])), 'speed': 0.0, 'gravity': 0.0, 'lifetime': 0, 'area': 0.0}
    # 4.1436 the scripted deliveries' 1 s cast lands at once.
    # 4.1505 any other cast time up to 10 s: the runtime's vehicle cast (LocalVehicleCast, the hull's cast bar) runs it and
    # lands the ability at its end; a move of the hull breaks it when the spell has SPELL_INTERRUPT_FLAG_MOVEMENT
    # (InterruptFlags 0x08, Spell::update's IsMoving check - the hull is the caster of a vehicle spell).
    cast_ms = casts.get(row[28], (0, 0))[1]
    if spell in SCRIPTED_DELIVERIES and cast_ms <= 1000:
        cast_ms = 0
    if cast_ms > MAX_VEHICLE_CAST_MS:
        return 'cast time'
    # 4.1505 the hull pays the cost from its own power (Spell::CheckPower / TakePower on the vehicle, the caster): energy
    # (POWER_ENERGY, 1) or mana (POWER_MANA, 2: the hull creature's mana, CreatureBaseStats::GenerateMana - a kit's power
    # is its hull's, below). ManaCostPercentage takes that percentage of the hull's create mana (SpellInfo::CalcPowerCost);
    # a per-level cost is not carried.
    power_type = 0
    if row[42] or row[204]:
        # 4.1812 an energy cost with a ManaCostPercentage too: flat plus that percentage of the hull's maximum energy
        # (SpellInfo::CalcPowerCost: GetMaxPower(POWER_ENERGY), the hull's 100 - HULL_ENERGY), resolved in the bar below.
        if row[41] == POWER_ENERGY:
            power_type = 1
        elif row[41] == POWER_MANA:
            power_type = 2
        else:
            return 'power cost'
    if row[43]:
        return 'power cost'
    # 4.1505 the earlier reading (no cast time, no mana) for a Vehicle.dbc id several templates share whose bars would
    # differ with them (the runtime keys the bar by the Vehicle.dbc id; vehicle_kits).
    if not extended and cast_ms:
        return 'cast time'
    if not extended and power_type == 2:
        return 'power cost'
    rng = ranges.get(row[46])
    max_range = min(60.0, as_float(rng[3])) if rng else 0.0
    cooldown = max(row[29], row[30], 100)
    # 4.1614 the kits' longest cooldown is MAX_VEHICLE_COOLDOWN_MS (the 4.1436 clamp of the scripted deliveries to 60 s,
    # the battle standard's longer one, is gone with it: AzerothCore keeps the spell's own recovery).
    if cooldown > MAX_VEHICLE_COOLDOWN_MS:
        return 'cooldown'
    effects = [(row[71 + k], row[86 + k], row[89 + k], k) for k in range(3) if row[71 + k]]
    base = {'spell': spell, 'cost': row[42], 'cooldown': cooldown, 'seatMask': 1 << controller,
            'powerType': power_type, 'interrupt': (1 if row[31] & SPELL_INTERRUPT_FLAG_MOVEMENT else 0) if cast_ms else 1,
            'castMs': cast_ms, 'radius': 0.5}
    if row[204]:
        base['costPct'] = row[204]  # 4.1505 resolved against the hull's create mana in vehicle_kits
    # 4.1227 a quest ability: a DUMMY at TARGET_UNIT_NEARBY_ENTRY (the creature its implicit-target condition names; its
    # SmartAI SPELLHIT hears it) and KILL_CREDIT / KILL_CREDIT2 for the vehicle's master (TARGET_UNIT_MASTER) or the caster.
    dummies = [k for e, a, b, k in effects if e == 3 and (a, b) == (38, 0)]
    credits = [k for e, a, b, k in effects if e in (90, 134) and (a, b) in ((27, 0), (1, 0)) and row[110 + k] > 0]
    if dummies and len(dummies) == 1 and len(credits) <= 1 and len(dummies) + len(credits) == len(effects) and not row[18] and not row[224]:
        entries = (hit_targets or {}).get(spell, [])
        if len(entries) != 1 or not max_range:
            return 'quest ability target'
        return dict(base, damage=0, school=1, range=max_range, speed=0.0, gravity=0.0, lifetime=0, area=0.0,
                    hitEntry=entries[0], creditEntry=row[110 + credits[0]] if credits else 0)
    # 4.1754 an area SCRIPT_EFFECT a creature's SmartAI hears (AREA_HEARD_ABILITIES): the nearest such creature within the
    # effect's radius hears it.
    if spell in AREA_HEARD_ABILITIES and [(e, a, b) for e, a, b, k in effects] == [(77, 22, 7)] and not row[18] and not row[224]:
        radius = radii.get(row[92])
        reach = as_float(radius[1]) if radius else 0.0
        if not 0 < reach <= 60:
            return 'quest ability target'
        return dict(base, damage=0, school=1, range=reach, speed=0.0, gravity=0.0, lifetime=0, area=0.0,
                    hitEntry=AREA_HEARD_ABILITIES[spell], creditEntry=0)
    # 4.1580 a drain at the aimed creature: INSTAKILL at TARGET_UNIT_TARGET_ENEMY whose explicit target the spell's
    # conditions name (one creature entry), KILL_CREDIT2 for the master, at most a HEAL_PCT of the caster - Haiphoon's
    # Drain Storm / Monsoon Revenant 52862 / 52864 (Song of Wind and Water). The ability takes the nearest creature of the
    # entry within range (the runtime's quest ability), kills it (creditEntry bit QUEST_ABILITY_KILLS) and credits the
    # driver. NOT kept: the hull's heal, the aimed target (the nearest stands in), the drained creature's loot and
    # experience (a plain death, npcKillSelf).
    kills = [k for e, a, b, k in effects if e == 1 and (a, b) == (6, 0)]
    if len(kills) == 1 and len(credits) == 1 and all(k in kills + credits or (e, a, b) == (136, 1, 0) for e, a, b, k in effects) and \
            not row[18] and not row[224]:
        entries = (hit_targets or {}).get(('explicit', spell), [])
        if len(entries) != 1 or not max_range:
            return 'quest ability target'
        return dict(base, damage=0, school=1, range=max_range, speed=0.0, gravity=0.0, lifetime=0, area=0.0,
                    hitEntry=entries[0], creditEntry=row[110 + credits[0]] | QUEST_ABILITY_KILLS)
    # 4.1580 or the same quest ability through a periodic trigger: one APPLY_AURA PERIODIC_TRIGGER_SPELL (23) at
    # TARGET_UNIT_NEARBY_ENTRY whose triggered spell is KILL_CREDIT / KILL_CREDIT2 for the master (beside at most one
    # DUMMY at a nearby entry). SpellInfo::NeedsToBeTriggeredByCaster: the trigger has an entry-checked target, or the
    # aura is channeled, so the hull casts the trigger and its charmer - the driver - gains the credit (the Iron Rune
    # Constructs' Collect Data 44550 -> 44551 and Collect Relic 44610 -> 44611). NOT kept: the aura's further ticks (one
    # credit per use) and the triggered DUMMY's SPELLHIT (the Iron Dwarf Relic's despawn on 44611).
    auras = [k for e, a, b, k in effects if e == 6 and (a, b) == (38, 0) and row[95 + k] == 23]
    if len(effects) == 1 and len(auras) == 1 and not row[18] and not row[224]:
        trig = spells.get(row[116 + auras[0]])
        if trig is not None:
            teffects = [(trig[71 + k], trig[86 + k], trig[89 + k], k) for k in range(3) if trig[71 + k]]
            tcredits = [k for e, a, b, k in teffects if e in (90, 134) and (a, b) in ((27, 0), (1, 0)) and trig[110 + k] > 0]
            tdummies = [k for e, a, b, k in teffects if e == 3 and (a, b) == (38, 0)]
            by_caster = bool(tdummies) or bool(row[5] & 0x44)  # an entry-checked target, or SPELL_ATTR1_CHANNELED_1 / _2
            if len(tcredits) == 1 and len(tdummies) <= 1 and len(tcredits) + len(tdummies) == len(teffects) and by_caster:
                entries = (hit_targets or {}).get(spell, [])
                if len(entries) != 1 or not max_range:
                    return 'quest ability target'
                return dict(base, damage=0, school=1, range=max_range, speed=0.0, gravity=0.0, lifetime=0, area=0.0,
                            hitEntry=entries[0], creditEntry=trig[110 + tcredits[0]])
            # 4.1812 or the triggered spell is a DUMMY the aura's creature hears (its SmartAI SPELLHIT row on the triggered
            # spell, HEARD_SPELLHITS): at TARGET_UNIT_NEARBY_ENTRY (its own implicit-target condition naming the same entry)
            # or at the channel target (TARGET_UNIT_CHANNEL_TARGET 77: the creature the channeled aura is on), beside at
            # most a DUMMY at the master nothing hears (no spell script / spell_scripts row on the triggered spell) - the
            # Wyrmrest Defender's Destabilize Azure Dragonshrine 49367 -> 49370 (Temple Kill Credit Bunny 27698) and the
            # Eidolon Watcher's 58658 -> 58662 (31131): the hull casts the trigger (NeedsToBeTriggeredByCaster) and the
            # creature's SmartAI hears it (kill credit for the invoker's charmer, the driver). The runtime fires the hit
            # with the triggered spell (local_vehicle_heard_spells_generated.inc). 4.1815 after the aura's first period
            # (AuraEffect::CalculatePeriodic: the first tick one EffectAmplitude after the application unless
            # SPELL_ATTR5_EXTRA_INITIAL_PERIOD 0x200, 3 s / 7.5 s). NOT kept: the aura's visual on the creature.
            tid = row[116 + auras[0]]
            heard_dummies = [k for e, a, b, k in teffects if e == 3 and ((a, b) == (38, 0) or ((a, b) == (77, 0) and row[5] & 0x44))]
            master_dummies = [k for e, a, b, k in teffects if e == 3 and (a, b) == (27, 0)]
            entries = (hit_targets or {}).get(spell, [])
            trig_entries = (hit_targets or {}).get(tid, [])
            if not tcredits and len(heard_dummies) == 1 and len(heard_dummies) + len(master_dummies) == len(teffects) and by_caster and \
                    len(entries) == 1 and (trig_entries == entries or (teffects[0][1:3] == (77, 0) and not trig_entries)) and \
                    (entries[0], tid) in heard_spellhits() and tid not in DELIVERY_CONTEXT['scripted'] and \
                    tid not in DELIVERY_CONTEXT['scriptRows'] and max_range:
                return dict(base, damage=0, school=1, range=max_range, speed=0.0, gravity=0.0, lifetime=0, area=0.0,
                            hitEntry=entries[0], creditEntry=0, heard=tid,
                            heardDelayMs=0 if row[9] & 0x200 else int(row[98 + auras[0]]))
    # 4.1430 a delivery: KILL_CREDIT / KILL_CREDIT2 for the vehicle's master beside at most one DUMMY at
    # TARGET_UNIT_NEARBY_ENTRY and one SCRIPT_EFFECT at the caster or the master, where the spell asks for a spell focus
    # (RequiresSpellFocus: the hand-in spot's object), an AreaGroupId or that nearby entry - Hand Over Reins, Hand Over
    # Mustang, Deliver Kodo, Shredder Delivery, Drop Off Soldier. The SCRIPT_EFFECT is unscripted (no spell_scripts row)
    # or one of DELIVERY_SCRIPTS; the hull's SmartAI SPELLHIT_TARGET rows hear the cast.
    # 4.1812 15: the Kor'kron War Rider's heal 47454 - one HEAL at TARGET_UNIT_CASTER and TARGET_UNIT_MASTER (the hull and its
    # driver), BasePoints 5687 + DieSides 1625 (local_vehicle_quests.hpp kLocalVehicleHeals carries that roll).
    if spell == 47454 and ([(e, a, b) for e, a, b, k in effects] != [(10, 1, 27)] or as_int(row[80]) != 5687 or as_int(row[74]) != 1625 or
                           row[18] or row[224] or row[86 + 0] != 1):
        return 'shape'
    if spell in SCRIPTED_VEHICLE_ABILITIES:  # 4.1436
        return dict(base, damage=0, school=1, range=max_range or 5.0, speed=0.0, gravity=0.0, lifetime=0, area=0.0,
                    hitEntry=SCRIPTED_ABILITY, creditEntry=SCRIPTED_VEHICLE_ABILITIES[spell])
    if spell in SCRIPTED_DELIVERIES and [e for e, a, b, k in effects] == [3] and row[18]:  # 4.1436
        places = DELIVERY_CONTEXT['focus'].get(row[18], [])
        if not places or len(places) > MAX_DELIVERY_PLACES:
            return 'delivery focus'
        return dict(base, damage=0, school=1, range=max_range or 5.0, speed=0.0, gravity=0.0, lifetime=0, area=0.0,
                    hitEntry=DELIVERY_ABILITY, creditEntry=SCRIPTED_DELIVERIES[spell],
                    delivery={'hitEntry': 0, 'areaGroup': row[224], 'places': places, 'flags': 0})
    scripts = [k for e, a, b, k in effects if e == 77 and (a, b) in ((1, 0), (27, 0))]
    if len(credits) == 1 and len(dummies) <= 1 and len(scripts) <= 1 and len(credits) + len(dummies) + len(scripts) == len(effects) and \
            (row[18] or row[224] or dummies):
        if (spell in DELIVERY_CONTEXT['scripted'] and spell not in DELIVERY_SCRIPTS) or (scripts and spell in DELIVERY_CONTEXT['scriptRows']):
            return 'delivery script'
        entries = (hit_targets or {}).get(spell, []) if dummies else []
        # A DUMMY at the nearby entry that no implicit-target condition names, beside a spell focus or an area group that
        # gates the cast (Shredder Delivery, Deliver Kodo): its hit on whatever creature stands nearest is not kept.
        if dummies and len(entries) > 1 or (dummies and not entries and not (row[18] or row[224])):
            return 'quest ability target'
        places = DELIVERY_CONTEXT['focus'].get(row[18], []) if row[18] else []
        if row[18] and (not places or len(places) > MAX_DELIVERY_PLACES):
            return 'delivery focus'
        return dict(base, damage=0, school=1, range=max_range or 5.0, speed=0.0, gravity=0.0, lifetime=0, area=0.0,
                    hitEntry=DELIVERY_ABILITY, creditEntry=row[110 + credits[0]],
                    delivery={'hitEntry': entries[0] if entries else 0, 'areaGroup': row[224], 'places': places,
                              'flags': DELIVERY_SCRIPTS.get(spell, 0)})
    # 4.1711 or beside a DUMMY nothing hears (INERT_MISSILE_DUMMIES: no spell script, spell_scripts, SmartAI SPELLHIT or link
    # row in AzerothCore - Spell::EffectDummy does nothing): the Refurbished Demolisher's Hurl Boulder 59733 (DUMMY at
    # TARGET_UNIT_DEST_AREA_ENEMY beside its missile 59732).
    if spell in INERT_MISSILE_DUMMIES:
        effects = [x for x in effects if x[0] != 3]
    if spell in SEAT_BURN_MISSILES:  # P14 the seat's burn rides the launch (kLocalVehicleSeatBurns)
        effects = [x for x in effects if x[0] != 64]
    if len(effects) == 1 and effects[0][0] == EFFECT_TRIGGER_MISSILE and effects[0][1:3] == (TARGET_DEST_TRAJ, 0):
        trigger = spells.get(row[116 + effects[0][3]])
        speed = as_float(row[47])
        # 4.1647 a missile faster than the runtime's projectile flies (Frost Breath 48766: 7000 yd/s, a hit in the same
        # instant) flies at its fastest, 120 yd/s. NOT kept: its exact arrival time (a few ms later here).
        if 120 < speed <= 10000:
            speed = 120.0
        if trigger is None or not 1 <= speed <= 120:
            return 'missile'
        # 4.1647 or the impact's damage at TARGET_UNIT_DEST_AREA_ENEMY (16) alone - the same area at the missile's point
        # (Big Blue 47434 -> 47438, Blightbeast Bane 63507 -> 47441, Frost Breath 48766 -> 74541).
        hits = [k for k in range(3) if trigger[71 + k] == EFFECT_SCHOOL_DAMAGE and
                ((trigger[86 + k] == TARGET_DEST_DEST and trigger[89 + k] in (8, 16)) or (trigger[86 + k] == 16 and not trigger[89 + k]))]
        if not hits:
            return ground_impact_ability(base, trigger, speed, radii) or 'missile damage'
        k = hits[0]
        low, high = as_int(trigger[80 + k]) + 1, as_int(trigger[80 + k]) + max(1, as_int(trigger[74 + k]))
        radius = radii.get(trigger[92 + k])
        school = trigger[225]
        # P14 Hurl Pyrite's 62489 is fire and arcane (68): carried as its fire (the vehicle damage reads no resistance).
        if spell in SEAT_BURN_MISSILES and school == 68:
            school = 4
        if low <= 0 or high > 1000000 or radius is None or school & ~SCHOOL_MASK or bin(school).count('1') != 1:
            return 'missile damage'
        # the farthest a shot flies: v^2 / g at 45 degrees
        reach = min(60.0, speed * speed / MOVEMENT_GRAVITY)
        return dict(base, damage=(low + high) // 2, school=school, range=reach, speed=speed, gravity=MOVEMENT_GRAVITY,
                    lifetime=min(10000, max(100, int(2000 * speed / MOVEMENT_GRAVITY))), area=min(40.0, as_float(radius[1])))
    # 4.1318 or TARGET_UNIT_TARGET_ANY (25): a harmful spell's explicit target is an enemy all the same (CheckTarget).
    # (4.1580 also for a Vehicle.dbc id several templates share: each template rides on its own bar)
    if effects and all(e == EFFECT_SCHOOL_DAMAGE and ((a, b) == (6, 0) or ((a, b) == (25, 0) and any_target)) for e, a, b, _ in effects):
        low = sum(as_int(row[80 + k]) + 1 for _, _, _, k in effects)
        high = sum(as_int(row[80 + k]) + max(1, as_int(row[74 + k])) for _, _, _, k in effects)
        school = row[225]
        if low <= 0 or high > 1000000 or not max_range or school & ~SCHOOL_MASK or bin(school).count('1') != 1:
            return 'direct damage'
        return dict(base, damage=(low + high) // 2, school=school, range=max_range, speed=0.0, gravity=0.0, lifetime=0, area=0.0)
    # P14 or a direct trajectory strike: SCHOOL_DAMAGE at TARGET_DEST_TRAJ + TARGET_UNIT_DEST_AREA_ENEMY beside SCHOOL_DAMAGE at
    # TARGET_UNIT_DEST_AREA_ENEMY alone - Spell::SelectImplicitTrajTargets puts the destination on the client's arc, the second
    # effect hits the enemies within its radius of the landing point (Flame Breath 48619: 1500 fire within 10 yd, speed 14).
    # Verified against AzerothCore 4e80596: the first effect's radius index 0 makes CalcRadius 0, so SearchAreaTargets keeps only
    # a unit whose bounding radius covers the point itself (IsWithinDist3d adds the object size) - a direct hit's extra damage,
    # NOT kept here (the landing area's damage alone).
    if len(effects) == 2 and [(e, a, b) for e, a, b, _ in effects] == [(EFFECT_SCHOOL_DAMAGE, TARGET_DEST_TRAJ, 16), (EFFECT_SCHOOL_DAMAGE, 16, 0)] and \
            not row[92 + effects[0][3]] and not row[116] and not row[117] and not row[118]:
        k = effects[1][3]
        speed = as_float(row[47])
        radius = radii.get(row[92 + k])
        low, high = as_int(row[80 + k]) + 1, as_int(row[80 + k]) + max(1, as_int(row[74 + k]))
        school = row[225]
        if not 1 <= speed <= 120 or radius is None or low <= 0 or high > 1000000 or school & ~SCHOOL_MASK or bin(school).count('1') != 1:
            return 'missile damage'
        reach = min(60.0, max_range or 60.0, speed * speed / MOVEMENT_GRAVITY)
        return dict(base, damage=(low + high) // 2, school=school, range=reach, speed=speed, gravity=MOVEMENT_GRAVITY,
                    lifetime=min(10000, max(100, int(2000 * speed / MOVEMENT_GRAVITY))), area=min(40.0, as_float(radius[1])))
    # P14 or one PERSISTENT_AREA_AURA of PERIODIC_DAMAGE around the hull (TARGET_SRC_CASTER + TARGET_UNIT_SRC_AREA_ENEMY): the
    # dynamic object at the hull's spot at the cast, ticking on the driver's enemies inside - the ground zone without a missile
    # (Stormhoof's 56897).
    if [(e, a, b) for e, a, b, _ in effects] == [(EFFECT_PERSISTENT_AREA_AURA, 22, 15)]:
        zone = ground_impact_ability(base, row, 0.0, radii, at_caster=True)
        if zone:
            return zone
    return 'shape'


def ground_impact_ability(base, trigger, speed, radii, at_caster=False):
    """P14 a TRAJ missile whose triggered spell is one PERSISTENT_AREA_AURA of PERIODIC_DAMAGE at its landing point
    (TARGET_DEST_DEST with TARGET_UNIT_DEST_AREA_ENTRY 8 - no implicit-target condition names a unit for these - or
    TARGET_DEST_DYNOBJ_ENEMY 28): the Forsaken Blight Spreader's Blight Bomb 48211 -> 48212 and Isle of Conquest's Keep Cannon
    Incendiary Rocket 66541 -> 66542. Spell::EffectPersistentAA makes the dynamic object there; its aura ticks on the driver's
    enemies inside every amplitude ms for the duration (the runtime's vehicle ground zone). Beside it at most an
    ACTIVATE_OBJECT (86) at TARGET_GAMEOBJECT_DEST_AREA (Blight Bomb's Disturb of the objects within 8 yd) - NOT kept.
    at_caster: the ability's own PERSISTENT_AREA_AURA at TARGET_SRC_CASTER + SRC_AREA_ENEMY (the zone at the hull, no missile).
    None when the shape differs."""
    auras = [k for k in range(3) if trigger[71 + k] == EFFECT_PERSISTENT_AREA_AURA]
    others = [k for k in range(3) if trigger[71 + k] and k not in auras]
    if len(auras) != 1 or any((trigger[71 + k], trigger[86 + k], trigger[89 + k]) != (EFFECT_ACTIVATE_OBJECT, TARGET_DEST_DEST, 52)
                              for k in others):
        return None
    k = auras[0]
    if trigger[95 + k] != AURA_PERIODIC_DAMAGE or ((trigger[86 + k], trigger[89 + k]) != (22, 15) if at_caster else
                                                   (trigger[86 + k] != TARGET_DEST_DEST or trigger[89 + k] not in (8, 28))) or \
            trigger[116 + k] or trigger[5] & 0x44 or trigger[212]:
        return None
    low, high = as_int(trigger[80 + k]) + 1, as_int(trigger[80 + k]) + max(1, as_int(trigger[74 + k]))
    radius = radii.get(trigger[92 + k])
    amplitude, duration = trigger[98 + k], SPELL_DURATIONS.get(trigger[40], 0)
    school = trigger[225]
    if low <= 0 or high > 1000000 or radius is None or not 0 < as_float(radius[1]) <= 40 or school & ~SCHOOL_MASK or \
            bin(school).count('1') != 1 or not 100 <= amplitude <= 60000 or not amplitude <= duration <= 600000 or \
            duration % GROUND_DURATION_UNIT:
        return None
    timing = amplitude << GROUND_TICK_SHIFT | duration // GROUND_DURATION_UNIT
    if at_caster:  # the zone at the hull at once: no projectile, the radius as the reach
        return dict(base, damage=(low + high) // 2, school=school, range=as_float(radius[1]), speed=0.0, gravity=0.0, lifetime=0,
                    area=as_float(radius[1]), hitEntry=GROUND_IMPACT_ABILITY, creditEntry=timing)
    reach = min(60.0, speed * speed / MOVEMENT_GRAVITY)
    return dict(base, damage=(low + high) // 2, school=school, range=reach, speed=speed, gravity=MOVEMENT_GRAVITY,
                lifetime=min(10000, max(100, int(2000 * speed / MOVEMENT_GRAVITY))), area=as_float(radius[1]),
                hitEntry=GROUND_IMPACT_ABILITY, creditEntry=timing)


# 4.1428 the possessed puppets' bars (include/game/local_possess.inc: a creature that is no vehicle rides on the kit id
# POSSESS_VEHICLE_BIT | entry): their creature_template_spell slots whose spells the runtime ports (possessAbility,
# hitEntry NPC_CAST_ABILITY with creditEntry 2) - the Eye of Acherus' Siphon of Acherus and Recall Eye of Acherus,
# the Marmot's Poison Keg, the Reanimated Abomination's Burst at the Seams. Their other spells (the Eye's Summon
# Ghouls On Scarlet Crusade, the stealth and the Marmot's pull, the Abomination's Cower) are not carried.
POSSESS_VEHICLE_BIT = 0x40000000
# 4.1580 boarded template -> the template whose spells a script swaps onto its hull: spell_q12726_song_of_wind_and_water
# (Haiphoon's drains 52862 / 52864 toggle the hull between the water form's 28999 and the wind form's 28985 spells;
# the runtime's kLocalVehicleBarSwaps).
BAR_SWAP_TEMPLATES = {28999: 28985}
# 4.1591 boarded template -> (bar entry, its spells) of a bar a script sets on the hull with no template behind it:
# npc_wild_wyrm::InitSpellsForPhase's PHASE_MOUTH bar (Pry Jaws Open 56706, -, Fatal Strike 60587, -) on the kit
# VEHICLE_ENTRY_KIT_BIT | bar entry (PortWildWyrm's kMouthBar, the hull's vehicleBarEntry), used from the seat given (the
# Low Health Trigger's 60863 puts the rider in SEAT_MOUTH 1).
SCRIPT_BARS = {30275: (0x01000000 | 30275, (56706, 0, 60587, 0), 1),
               # P14 spell_q13007_iron_colossus's Submerge: m_spells emptied but for Emerge 56508 (local_vehicle_scenes.inc
               # kLocalJormungarSubmergedBar), from the controlling seat 0.
               30301: (0x01000000 | 30301, (56508, 0, 0, 0), 0)}
VEHICLE_ENTRY_KIT_BIT = 0x20000000  # 4.1580 a template's own bar when another template of its Vehicle.dbc id makes another
POSSESS_PORTED_SPELLS = {28511: (51859, 52694), 22189: (38629,), 31692: (59576,), 28843: (52510,),  # 4.1629 the Bloated Abomination's Burst at the Seams
                         # 4.1760 the Robotron 3000's Fill Moonwell Water (29992) and the Rock Falcon's Scavenge (44422): CREATE_ITEM
                         # at TARGET_UNIT_MASTER (local_possess.inc possessAbility; patch_quest_catalog.py POSSESS_PORT_ITEMS).
                         17178: (29992,), 24783: (44422,),
                         # 4.1762 the Arcano-Scorp's Tag (37851 at a Greater Felfire Diemetradon not yet tagged: its TRIGGER_SPELL 37907,
                         # KILL_CREDIT2 Arcano-Scorp Credit 21924 at TARGET_UNIT_MASTER; Frankly, It Makes No Sense... 10672).
                         21909: (37851,),
                         # 4.1971 the Fel Reaver Sentinel's Destroy Deathforged Infernal (38055, spell_q10612_10613_the_fel_and_the_furious:
                         # KilledMonsterCredit 21959 per infernal object within 30 yd; The Fel and the Furious 10612 / 10613).
                         21949: (38055,),
                         # 4.1992 the Blight Geist's Harvest Blight Crystal (52245: its SmartAI walk to a Crystallized Blight within 25 yd and
                         # Kill Credit - Blighted Geist 52248, KILL_CREDIT2 28740 for the master; It Rolls Downhill 12673).
                         28750: (52245,),
                         # 4.1993 the Death's Door Fel Cannon's Artillery on the Warp-Gate (39221: npc_deaths_door_fell_cannon_target_bunny's
                         # SpellHit count - the seventh hit gives the gate's credit 22504 / 22503; Fire At Will! 10911).
                         22443: (39221,),
                         # 4.1814 the Darkmoon Faire's Steam Tonk (npc_steam_tonk 19405, possessed through the Tonk Control Consoles'
                         # 45257): Cannon 24933, Drop Mine 25024, Nitrous Boost 27746 (local_possess.inc possessAbility).
                         19405: (24933, 25024, 27746),
                         # P15 the Crashin' Thrashin' Racers (red 27664, blue 40281; the controllers' puppets): Racer Rocket Slam 49297
                         # (spell_winter_veil_racer_rocket_slam / _slam_hit, local_possess.inc possessAbility).
                         27664: (49297,), 40281: (49297,),
                         # P15 Betrayal 12713: the Blightblood Troll's Powerful Strike 54135, Concussion Blow 54132 and Blightblood Infusion 54136
                         # (the Scepter of Domination's Charm Channel 53102 -> 53103); Seal of Ascension 4743: Emberstrife's Flames of the Black
                         # Flight 16054 (the Orb of Draconic Energy's Dominion of Soul 16053); Teron Gorefiend, I am... 10639 / 10645: Teron
                         # Gorefiend's Unholy Armor 37729, Touch of Darkness 37727, Death and Decay 39658, Haste 37728 (local_possess.inc).
                         28931: (54135, 54132, 54136), 10321: (16054,), 21867: (37729, 37727, 39658, 37728)}


def possess_kits(dbc: Path, sources):
    spells, ranges = dbc_rows(dbc / 'Spell.dbc'), dbc_rows(dbc / 'SpellRange.dbc')
    by_entry = collections.defaultdict(dict)
    for r in sources['creature_template_spell']:
        by_entry[r['creatureid']][r['index']] = r['spell']
    kits = {}
    for entry, ported in sorted(POSSESS_PORTED_SPELLS.items()):
        abilities = [None] * KIT_ABILITIES
        for slot in range(KIT_ABILITIES):
            spell = by_entry[entry].get(slot)
            row = spells.get(spell) if spell in ported else None
            if row is None:
                continue
            rng = ranges.get(row[46])
            abilities[slot] = {'spell': spell, 'cost': 0, 'cooldown': min(60000, max(row[29], row[30], 100)), 'seatMask': 1, 'powerType': 0,
                               'interrupt': 1, 'castMs': 0, 'radius': 0.5, 'damage': 0, 'school': 1,
                               'range': max(5.0, min(60.0, as_float(rng[3]))) if rng else 5.0, 'speed': 0.0, 'gravity': 0.0,
                               'lifetime': 0, 'area': 0.0, 'hitEntry': NPC_CAST_ABILITY, 'creditEntry': 2}
        if any(abilities):
            kits[POSSESS_VEHICLE_BIT | entry] = {'minPitch': -1.4, 'maxPitch': 1.4, 'abilities': abilities}
    return kits


def as_int(bits):
    return struct.unpack('<i', struct.pack('<I', bits))[0]


def vehicle_kits(board, dbc: Path, sources, conditions=()):
    """vehicleId -> kit dict for the boardable vehicles with at least one ability, and refusal counts."""
    spells = dbc_rows(dbc / 'Spell.dbc')
    ranges, radii, casts = dbc_rows(dbc / 'SpellRange.dbc'), dbc_rows(dbc / 'SpellRadius.dbc'), dbc_rows(dbc / 'SpellCastTimes.dbc')
    SPELL_DURATIONS.clear()  # P14 the ground impacts' aura durations
    SPELL_DURATIONS.update({k: struct.unpack('<i', struct.pack('<I', v[1]))[0] for k, v in dbc_rows(dbc / 'SpellDuration.dbc').items()})
    vehicles = dbc_rows(dbc / 'Vehicle.dbc')
    by_entry = collections.defaultdict(dict)
    for r in sources['creature_template_spell']:
        by_entry[r['creatureid']][r['index']] = r['spell']
    for e, slots in SCRIPT_BAR_SLOTS.items():  # 4.1716 the slots a script sets on the template's bar
        for slot, spell in slots.items():
            by_entry[e].setdefault(slot, spell)
    kits, refused = {}, collections.Counter()
    report = HERE.parent.parent / 'tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json'
    npc_cast = {int(k): v for k, v in json.loads(report.read_text()).get('vehicleAbilities', {}).items()} if report.exists() else {}
    destinations = {int(k): v for k, v in json.loads(report.read_text()).get('vehicleDestinations', {}).items()} if report.exists() else {}
    # 4.1227 the implicit-target conditions (CONDITION_SOURCE_TYPE_SPELL_IMPLICIT_TARGET 13) naming one creature entry
    # (CONDITION_OBJECT_ENTRY_GUID 31, TYPEID_UNIT 3), not negated, on the effect's mask.
    hit_targets = collections.defaultdict(list)
    for c in conditions:
        if c['sourcetypeorreferenceid'] == 13 and c['conditiontypeorreference'] == 31 and c['conditionvalue1'] == 3 and \
                c['conditionvalue2'] and not c['negativecondition'] and c['conditionvalue2'] not in hit_targets[c['sourceentry']]:
            hit_targets[c['sourceentry']].append(c['conditionvalue2'])
        # 4.1580 and the explicit-target conditions (CONDITION_SOURCE_TYPE_SPELL 17) naming one creature entry, under
        # ('explicit', spell).
        if c['sourcetypeorreferenceid'] == 17 and c['conditiontypeorreference'] == 31 and c['conditionvalue1'] == 3 and \
                c['conditionvalue2'] and not c['negativecondition'] and c['conditionvalue2'] not in hit_targets[('explicit', c['sourceentry'])]:
            hit_targets[('explicit', c['sourceentry'])].append(c['conditionvalue2'])
    # 4.950 templates may share a Vehicle.dbc id (BattlegroundIC's Alliance and Horde glaive throwers): the
    # kit is the lowest entry's, and the others must make the same abilities but for their spell ids.
    shared = {}
    load_delivery_context()  # 4.1430

    def bar(e, v, creature_cast, extended=True):
        """The template's abilities and the refusal reasons of its other bar spells."""
        abilities, reasons = [None] * KIT_ABILITIES, []
        for slot in range(KIT_ABILITIES):
            spell = by_entry[e].get(slot)
            if not spell:
                continue
            a = ability_of(spell, (spells, ranges, radii, casts), v['controller'], hit_targets, True,
                           extended)
            # 4.1427 or a spell the creature spell runtime casts as the hull's own (the generator report's vehicleAbilities:
            # 1 an enemy target, 0 the hull itself): hitEntry NPC_CAST_ABILITY, creditEntry the target kind; the hull's
            # cast runs the spell's own cast time, range and effects.
            if isinstance(a, str) and a in ('shape', 'cast time', 'direct damage', 'missile', 'missile damage') and spell in npc_cast and creature_cast and \
                    npc_cast[spell] == 3:
                # 4.1543 a destination ability (the generator's vehicle_destination): no cast time, the spell's own range.
                row = spells[spell]
                rng = ranges.get(row[46])
                cooldown = max(row[29], row[30], 100)
                jump, impact = destinations.get(spell, (0, 0))
                # P14 or with a cast time (the hull's cast bar; the point kept for its end): the Vrykul Harpoon Guns' 43986 (0.5 s).
                cast_ms = casts.get(row[28], (0, 0))[1]
                if spell in destinations and cooldown <= MAX_VEHICLE_COOLDOWN_MS and 0 <= cast_ms <= MAX_VEHICLE_CAST_MS and rng is not None and \
                        not (row[42] and row[41] != POWER_ENERGY) and not row[43] and not row[204] and 0 <= impact < 0x1000000:
                    a = {'spell': spell, 'cost': row[42], 'cooldown': cooldown, 'seatMask': 1 << v['controller'],
                         'powerType': 1 if row[42] else 0,
                         'interrupt': (1 if row[31] & SPELL_INTERRUPT_FLAG_MOVEMENT else 0) if cast_ms else 1, 'castMs': cast_ms,
                         'radius': 0.5, 'damage': 0, 'school': 1,
                         'range': max(5.0, min(60.0, as_float(rng[3]))), 'speed': 0.0, 'gravity': 0.0, 'lifetime': 0, 'area': 0.0,
                         'hitEntry': DESTINATION_ABILITY, 'creditEntry': impact | (DESTINATION_JUMP if jump else 0)}
            elif isinstance(a, str) and a in ('shape', 'cast time', 'direct damage', 'missile', 'missile damage') and spell in npc_cast and creature_cast:
                row = spells[spell]
                rng = ranges.get(row[46])
                cooldown = max(row[29], row[30], 100)
                # 4.1614 the hull pays the cast's cost from its own power as the plain abilities do (4.1505, Spell::CheckPower /
                # TakePower on the vehicle): energy, or mana - the hull creature's mana (HULL_MANA) with ManaCostPercentage
                # resolved below; a hull without that power refuses the slot ('power cost', the bar's check below).
                hull_power = 0
                if row[42] or row[204]:
                    hull_power = 1 if row[41] == POWER_ENERGY else 2 if row[41] == POWER_MANA else -1  # 4.1812 energy with a percentage
                if cooldown <= MAX_VEHICLE_COOLDOWN_MS and hull_power >= 0 and not row[43]:
                    a = {'spell': spell, 'cost': row[42], 'cooldown': cooldown, 'seatMask': 1 << v['controller'],
                         'powerType': hull_power, 'interrupt': 1, 'castMs': 0, 'radius': 0.5, 'damage': 0, 'school': 1,
                         'range': max(5.0, min(60.0, as_float(rng[3]))) if rng else 5.0, 'speed': 0.0, 'gravity': 0.0, 'lifetime': 0,
                         'area': 0.0, 'hitEntry': NPC_CAST_ABILITY, 'creditEntry': npc_cast[spell]}
                    if row[204]:
                        a['costPct'] = row[204]
            if isinstance(a, str):
                reasons.append(a)
                ABILITY_REFUSALS.setdefault(spell, (e, a))  # 4.1781 the report's abilitiesRefusedSpells
            else:
                abilities[slot] = a
        # 4.1505 the hull has one power: a mana hull's energy costs and an energy hull's mana costs fail Spell::CheckPower.
        mana = HULL_MANA.get(e, 0)
        for slot, a in enumerate(abilities):
            if a is None:
                continue
            # P14 a mana cost of ManaCostPercentage alone on a hull without mana: Spell::CalcPowerCost takes the percentage of
            # the caster's GetCreateMana() - 0 for a class without mana - so the cast costs nothing and CheckPower passes (the
            # Salvaged Chopper's Tar 62286: 5 % of no mana).
            if a['powerType'] == 2 and not mana and not a['cost'] and a.get('costPct'):
                a['powerType'] = 0
                a.pop('costPct')
            if a['powerType'] == 2 and not mana or a['powerType'] == 1 and mana:
                abilities[slot] = None
                reasons.append('power cost')
            elif a['powerType'] == 1 and a.get('costPct'):
                # 4.1812 Electroshock 62522: 20 energy plus 18 % of the hull's 100.
                a['cost'] = a['cost'] + HULL_ENERGY * a.pop('costPct') // 100
                if a['cost'] > HULL_ENERGY:
                    abilities[slot] = None
                    reasons.append('power cost')
            elif a['powerType'] == 2:
                pct = a.pop('costPct', 0)
                a['cost'] = a['cost'] + mana * pct // 100
                if a['cost'] > mana:
                    abilities[slot] = None
                    reasons.append('power cost')
        return abilities, reasons

    # 4.1580 the bar is the creature's own (CharmInfo::InitPossessCreateSpells / InitCharmCreateSpells read the
    # template's spells, Vehicle.dbc only places the seats): every template makes its full bar. The kit of a
    # Vehicle.dbc id is the lowest boarded template's; a later template sharing the id whose bar differs rides on its
    # own kit, VEHICLE_ENTRY_KIT_BIT | entry (LocalWorldContent::vehicleKitFor), instead of leaving `board` (the
    # earlier 4.1224 / 4.1430 / 4.1505 readings that kept one bar per Vehicle.dbc id).
    for e, v in sorted(board.items()):
        abilities, reasons = bar(e, v, True, True)
        refused.update(reasons)
        bare = [None if a is None else {k: x for k, x in a.items() if k != 'spell'} for a in abilities]
        kit_id = v['vehicleId']
        if v['vehicleId'] in shared:
            if shared[v['vehicleId']] == bare:  # 4.950 the same bar but for its spell ids: the shared kit
                continue
            kit_id = VEHICLE_ENTRY_KIT_BIT | e
        else:
            shared[v['vehicleId']] = bare
        if not any(abilities):
            continue
        row = vehicles[v['vehicleId']]
        kits[kit_id] = {'minPitch': max(-1.4, min(1.4, as_float(row[4]))), 'maxPitch': max(-1.4, min(1.4, as_float(row[5]))),
                        'abilities': abilities}
        if any(a and a['powerType'] == 2 for a in abilities):  # 4.1505 a mana hull: its mana and the creature mana tick
            kits[kit_id].update(maxPower=HULL_MANA[e], regen=MANA_REGEN_PER_TICK)
        if e in NO_REGEN_HULLS:  # 4.1900
            kits[kit_id].update(regen=0)
        if kits[kit_id]['minPitch'] > kits[kit_id]['maxPitch']:
            kits[kit_id]['minPitch'], kits[kit_id]['maxPitch'] = -1.4, 1.4
    # 4.1580 the bars a script swaps in on a boarded hull (BAR_SWAP_TEMPLATES): the other template's spells on the hull's
    # seats, always on that template's own kit.
    for e, alt in sorted(BAR_SWAP_TEMPLATES.items()):
        if e not in board:
            continue
        abilities, reasons = bar(alt, board[e], True, True)
        refused.update(reasons)
        if any(abilities):
            row = vehicles[board[e]['vehicleId']]
            kits[VEHICLE_ENTRY_KIT_BIT | alt] = {'minPitch': max(-1.4, min(1.4, as_float(row[4]))), 'maxPitch': max(-1.4, min(1.4, as_float(row[5]))),
                                                 'abilities': abilities}
            if kits[VEHICLE_ENTRY_KIT_BIT | alt]['minPitch'] > kits[VEHICLE_ENTRY_KIT_BIT | alt]['maxPitch']:
                kits[VEHICLE_ENTRY_KIT_BIT | alt]['minPitch'], kits[VEHICLE_ENTRY_KIT_BIT | alt]['maxPitch'] = -1.4, 1.4
    # 4.1591 the script-set bars (SCRIPT_BARS): their spells on the hull's seats, on their own kit.
    for e, (alt, bar_spells, seat) in sorted(SCRIPT_BARS.items()):
        if e not in board:
            continue
        by_entry[alt] = {slot: spell for slot, spell in enumerate(bar_spells) if spell}
        abilities, reasons = bar(alt, dict(board[e], controller=seat), True, True)
        refused.update(reasons)
        if any(abilities):
            row = vehicles[board[e]['vehicleId']]
            kit = {'minPitch': max(-1.4, min(1.4, as_float(row[4]))), 'maxPitch': max(-1.4, min(1.4, as_float(row[5]))), 'abilities': abilities}
            if kit['minPitch'] > kit['maxPitch']:
                kit['minPitch'], kit['maxPitch'] = -1.4, 1.4
            kits[VEHICLE_ENTRY_KIT_BIT | alt] = kit
    write_deliveries(kits)  # 4.1430
    write_heard_spells(kits)  # 4.1812
    return kits, refused


def write_kits(catalog: Path, kits):
    with (catalog / 'vehiclekits.idx').open('wb') as f:
        f.write(struct.pack('<8sII', KIT_MAGIC, len(kits), KIT_WIDTH))
        for vid in sorted(kits):
            k = kits[vid]
            blob = struct.pack('<IIIfff', vid, k.get('maxPower', 100), k.get('regen', 10), k['minPitch'], k['maxPitch'], 1.5)
            for a in k['abilities']:
                if a is None:
                    blob += b'\0' * 56
                    continue
                blob += struct.pack('<IIIIBBBBffffIIfII', a['spell'], a['cost'], a['cooldown'], a['damage'], a['seatMask'], a['school'],
                                    a['powerType'], a['interrupt'], a['range'], a['speed'], a['gravity'], a['radius'],
                                    a['lifetime'], a['castMs'], a['area'], a.get('hitEntry', 0), a.get('creditEntry', 0))
            assert len(blob) == KIT_WIDTH
            f.write(blob)


def write_vehicles(catalog: Path, rows):
    with (catalog / 'vehicles.idx').open('wb') as f:
        f.write(struct.pack('<8sII', VEHICLE_MAGIC, len(rows), VEHICLE_WIDTH))
        for e in sorted(rows):
            v = rows[e]
            blob = struct.pack('<IIIBBBB', e, v['vehicleId'], v['spell'], v['seats'], v['controller'], v['usable'], len(v['conditions']))
            blob += b''.join(struct.pack('<fff', *xyz) for xyz in v['offsets'])
            for c in v['conditions']:
                blob += struct.pack('<BBBBIII', c[0], c[1], c[2], 0, c[3], c[4], c[5])
            blob += b'\0' * (VEHICLE_WIDTH - 8 - len(blob))
            blob += struct.pack('<IBBBB', v.get('durationMs', 0), (1 if v.get('passengers') else 0) | (2 if v.get('summoned') else 0), 0, 0, 0)
            assert len(blob) == VEHICLE_WIDTH
            f.write(blob)


def vehicle_spawns(tables, maps):
    templates = {r['entry']: r for r in tables['creature_template']}
    models = {r['creatureid'] for r in tables['creature_template_model'] if r['creaturedisplayid']}
    events = {r['guid'] for r in tables['game_event_creature'] if r['evententry'] > 0}
    pool_first, pool = {}, {}
    for r in sorted(tables['pool_creature'], key=lambda r: r['guid']):
        if r['guid'] not in events:
            pool_first.setdefault(r['pool_entry'], r['guid'])
        pool[r['guid']] = r['pool_entry']
    out = []
    for r in sorted(tables['creature'], key=lambda r: r['guid']):
        t = templates.get(r['id1'])
        if not t or not t['vehicleid'] or r['id1'] not in models or r['map'] not in maps:
            continue
        if not r['spawnmask'] & 1 or not r['phasemask'] or r['guid'] in events:
            continue
        if r['guid'] in pool and pool_first.get(pool[r['guid']]) != r['guid']:
            continue
        # 4.1426 the creature types 0, 10 (3.06: like any creature) and 8 (4.1424 the critters) too: the Scarlet Cannons, the
        # 7th Legion Chain Guns, the harpoon guns - patch_untyped_catalog.py and patch_critter_catalog.py leave vehicles out.
        if t['flags_extra'] & 128:
            continue
        out.append(r)
    return out


def loot_of(template, direct, questdrops, items):
    selected, ordinary = [], 0
    for r in sorted(direct[template['lootid']], key=lambda r: (r['item'] not in questdrops, -r['chance'], r['item'])):
        if r['questrequired'] and r['item'] not in questdrops:
            continue
        if r['item'] not in questdrops:
            if ordinary >= 2:
                continue
            ordinary += 1
        if len(selected) < 8:
            selected.append({'itemId': r['item'], 'count': max(1, min(65535, r['mincount']))})
    return [s for s in selected if s['itemId'] in items]


# 4.1548 the vehicles no `creature` row spawns that the runtime makes itself: the battlegrounds' and Wintergrasp's
# (patch_battleground_catalog.BATTLEGROUND_VEHICLES - the Strand of the Ancients and Isle of Conquest workshops, the
# Wintergrasp tower cannons) and Ulduar's Salvaged Siege Engine, Chopper and Demolisher (instance_ulduar's vehicle sets,
# include/game/local_instance_ports.inc). Since 4.1313 this tool wrote vehicles.idx / vehiclekits.idx from the spawned
# vehicles alone and dropped the battleground ones patch_battleground_catalog.py had boarded; both now board the same set.
ULDUAR_VEHICLES = (33060, 33062, 33109)


ACCESSORY_RIDES = set()


def accessory_vehicles(tables, sources, spawned):
    """4.1598 the accessories (vehicle_template_accessory, include/game/local_vehicle_accessories.inc) that are vehicles
    a character clicks into: a nested passenger seat (the Pilgrim's Bounty chairs seated on the Bountiful Table, which
    Unit::_EnterVehicle boards while the chair rides the table). The carrying vehicles: the spawned and script-made ones,
    the scheduled events' spawns (patch_event_spawn_catalog.py) and, transitively, accessories that carry accessories.
    An accessory whose only click is the hardcoded ride (46598: the table's Food and Plate Holders, whose seats are the
    dishes' and the plates') is left to its vehicle."""
    import patch_event_spawn_catalog as E
    templates = {r['entry']: r for r in tables['creature_template']}
    events = E.scheduled_events(HERE.parent.parent / 'assets/local_realm/reviewed_original_content.json')
    carriers = set(spawned) | script_spawned_vehicles() | {r['id1'] for r, _ in E.event_spawns(tables, events)
                                                          if templates.get(r['id1'], {}).get('vehicleid')}
    rows = sources['vehicle_template_accessory']
    while True:
        more = {r['accessory_entry'] for r in rows if r['entry'] in carriers} - carriers
        if not more:
            break
        carriers |= more
    clicks = collections.defaultdict(set)
    for r in sources['npc_spellclick_spells']:
        clicks[r['npc_entry']].add(r['spell_id'])
    ACCESSORY_RIDES.clear()
    ACCESSORY_RIDES.update(r['accessory_entry'] for r in rows if r['entry'] in carriers and templates.get(r['accessory_entry'], {}).get('vehicleid')
                           and clicks.get(r['accessory_entry']) and clicks[r['accessory_entry']] != {VEHICLE_SPELL_RIDE_HARDCODED})
    return set(ACCESSORY_RIDES)


def script_spawned_vehicles():
    from patch_battleground_catalog import BATTLEGROUND_VEHICLES
    return set(BATTLEGROUND_VEHICLES) | set(ULDUAR_VEHICLES)


# 4.1771 the vehicle-ridden mechanics of AC's encounter scripts that are not rank 3 nor a boss_ script: Lord Marrowgar's Bone
# Spikes (npc_bone_spike impales), the Mistress of Pain's grab, Scourgelord Tyrannus and his Rimefang (Pit of Saron
# event, NullCreatureAI: no character rides them), the Forgotten Depths Ambusher's grab.
BOSS_MECHANIC_VEHICLES = frozenset({36619, 38711, 38712, 34826, 36794, 36661, 30204})
# 4.1771 vehicles whose script needs a summoner AC never provides: npc_infra_green_bomber_generic is only spawned by
# SmartAI/creature rows that do not exist in AC 4e80596 (no spawn, no summon spell, no SmartAI summon).
# R6 F8 the four bombers ARE reached: the gossip of the bomber pilots (31648 / 31839) invoker-casts Summon Infra-Green Bomber
# 59552 / 59780 / 61151 / 61152 (SUMMON_CATEGORY_VEHICLE, misc 31406 / 31838 / 32512 / 32513) - the old "no summon spell" reading was wrong.
NEVER_REACHED_VEHICLES = frozenset()
SMART_INVOKER_CAST = 134  # 4.1771 AC's SMART_ACTION_INVOKER_CAST: the invoker casts the spell at the targets


def smart_invoker_rides(dbc: Path):
    """4.1771 the SmartAI creatures one of whose rows has the invoker cast a CONTROL_VEHICLE spell (Flamebringer 27292:
    gossip -> link -> SMART_ACTION_INVOKER_CAST Ride Flamebringer 48600 at itself): a character boards them in AC though
    they carry no spellclick row."""
    spells = dbc_rows(dbc / 'Spell.dbc')
    ride = {s for s, r in spells.items() if any(r[71 + k] == EFFECT_APPLY_AURA and r[95 + k] == AURA_CONTROL_VEHICLE for k in range(3))}
    # 4.1788 entry -> (ride spell, target type) of its first such row (the boarding below takes a ride at itself).
    out = {}
    with tempfile.TemporaryDirectory() as directory, tarfile.open(HERE / 'world_script_source_sql.tar.gz') as tar:
        tar.extract('smart_scripts.sql', directory, filter='data')
        for r in sql_rows(Path(directory) / 'smart_scripts.sql', 'smart_scripts'):
            if r['source_type'] == 0 and r['entryorguid'] > 0 and r['action_type'] == SMART_INVOKER_CAST and r['action_param1'] in ride:
                out.setdefault(r['entryorguid'], (r['action_param1'], r['target_type']))
    return out


def ac_vehicle_classes(board, refused, templates, dbc: Path, sources, summon_click_npcs=frozenset()):
    """4.1771 every vehicle candidate (spawned, script-spawned, accessory, summoned, item ride) classified against AC 4e80596:
    'ported' (boardable here), 'acPlayerBoardable' (a character boards it in AC by a summon or item ride, a spellclick row
    that is not creature-only, or a SmartAI invoker ride, but the port refuses it), 'creatureOrBoss' (no spellclick and
    no player path: creature-ridden mounts, decor, boss and encounter mechanics), 'neverReachable' (AC never spawns it) and
    'summonClick' (its click summons another vehicle the clicker rides, carried by summon_clicks: Dusk 26191 -> 28182,
    Frostbite 29857 -> 29903; the ride is counted under the summoned entry), 4.1781 'unboardable' (Vehicle.dbc gives it no
    seat: the Loaned Gryphon / Wind Rider). The vehicle measure is ported / (ported + acPlayerBoardable)."""
    smart = smart_invoker_rides(dbc)
    out = {e: ('ported', '') for e in board}
    for e, reason in refused.by_entry.items():
        if e in board:
            continue
        t = templates[e]
        if e in NEVER_REACHED_VEHICLES:
            cls = 'neverReachable'
        elif reason.split(': ')[-1] == 'no seat in Vehicle.dbc':
            cls = 'unboardable'  # 4.1781 no character boards it in AC: Vehicle.dbc gives it no seat
        elif e in summon_click_npcs:
            cls = 'summonClick'
        elif reason.startswith(('summoned:', 'item ride:')) or e in smart:
            cls = 'acPlayerBoardable'
        elif t['rank'] == 3 or t['scriptname'].startswith('boss_') or e in BOSS_MECHANIC_VEHICLES:
            cls = 'creatureOrBoss'
        elif reason in ('no spell click', 'creature-only click', 'no seat a character may enter'):
            cls = 'creatureOrBoss'
        else:
            cls = 'acPlayerBoardable'
        out[e] = (cls, reason)
    slots = collections.Counter(r['creatureid'] for r in sources['creature_template_spell'] if r['spell'])
    return out, sum(slots[e] for e, (cls, _) in out.items() if cls == 'acPlayerBoardable')


def patch(catalog: Path, tables, dbc: Path = None, conditions=None):
    manifest = json.loads((catalog / 'manifest.json').read_text())
    maps = {m['id'] for m in manifest['maps']}
    npcs = read_pack(catalog / 'npcs.pack')
    items = read_pack(catalog / 'items.pack')
    quests = read_pack(catalog / 'quests.pack')
    questdrops = {o['entry'] for q in quests.values() for o in q['objectives'] if o['type'] == 'collect'}
    templates = {r['entry']: r for r in tables['creature_template']}
    stats = {(r['level'], r['class']): r for r in tables['creature_classlevelstats']}
    HULL_MANA.clear()
    if dbc is not None:
        vehicle_rows = dbc_rows(dbc / 'Vehicle.dbc')
        for t in templates.values():
            st = stats.get((t['minlevel'], t['unit_class']))
            vrow = vehicle_rows.get(t['vehicleid'])
            if t['vehicleid'] and t['unit_class'] in (2, 8) and st and st.get('basemana') and vrow and not vrow[37]:
                HULL_MANA[t['entry']] = min(1000000, math.ceil(st['basemana'] * t['manamodifier']))
    models = {}
    for r in sorted(tables['creature_template_model'], key=lambda r: r['idx']):
        if r['creaturedisplayid']:
            models.setdefault(r['creatureid'], r)
    model_info = {r['displayid']: r for r in tables['creature_model_info']}
    immunities = {r['id']: r for r in tables['creature_immunities']}
    resistances = collections.defaultdict(lambda: [0] * 6)
    for r in tables['creature_template_resistance']:
        if 1 <= r['school'] <= 6:
            resistances[r['creatureid']][r['school'] - 1] = max(0, min(65535, r['resistance'] or 0))
    direct = collections.defaultdict(list)
    for r in tables['creature_loot_template']:
        if r['item'] > 0 and not r['reference'] and r['lootmode'] & 1:
            direct[r['entry']].append(r)
    rows = vehicle_spawns(tables, maps)
    added = []
    for r in rows:
        e = r['id1']
        if e in npcs:
            continue
        t = templates[e]
        hostile = t['faction'] in NEUTRAL_FACTIONS | AGGRESSIVE_FACTIONS and not t['npcflag']
        npcs[e] = npc_record(e, t, stats, models, model_info, immunities, resistances, min(300, max(15, r['spawntimesecs'])),
                             hostile=hostile, aggressive_faction=t['faction'] in AGGRESSIVE_FACTIONS, quest_giver=False,
                             loot=loot_of(t, direct, questdrops, items) if hostile else [])
        added.append(e)
    # 4.1226 the definitions of the vehicles a spell summons (no spawn of their own): Map::SummonCreature needs one.
    models_ok = set(models)
    for e in (sorted(set(summoned_vehicles(templates, dbc)) | creature_summoned_vehicles(templates, dbc)) if dbc is not None else ()):
        if e in npcs or e not in models_ok:
            continue
        t = templates[e]
        hostile = t['faction'] in NEUTRAL_FACTIONS | AGGRESSIVE_FACTIONS and not t['npcflag']
        npcs[e] = npc_record(e, t, stats, models, model_info, immunities, resistances, 300,
                             hostile=hostile, aggressive_faction=t['faction'] in AGGRESSIVE_FACTIONS, quest_giver=False, loot=[])
        added.append(e)
    if added:
        write_pack(catalog / 'npcs.pack', npcs)
    cells = read_spawns(catalog)
    present = {s[0] for values in cells.values() for s in values}
    located = {s[0]: (key, s) for key, values in cells.items() for s in values}
    new = replaced = 0
    for r in rows:
        if r['guid'] in present:
            # P16 a spawn the AzerothCore 4e80596 updates gave another template (2026_06_02_03: guids 101414-101416, the
            # Stormpeak Hatchlings 29755 of the base dump, are Stormpeak Wyrms 29753 elsewhere): the catalog row built from
            # the base dump is replaced by the updated one.
            key, old = located[r['guid']]
            if (old[1], old[2]) == (r['id1'], r['map']):
                continue
            cells[key].remove(old)
            if not cells[key]:
                del cells[key]
            replaced += 1
            new -= 1
        key = (r['map'], math.floor(r['position_x'] / CELL), math.floor(r['position_y'] / CELL))
        cells.setdefault(key, []).append((r['guid'], r['id1'], r['map'], r['position_x'], r['position_y'], r['position_z'], r['orientation']))
        present.add(r['guid'])
        new += 1
    if new or replaced:
        write_spawns(catalog, cells)
    manifest = json.loads((catalog / 'manifest.json').read_text())
    counts = collections.Counter(s[2] for values in cells.values() for s in values)
    for m in manifest['maps']:
        m['spawnCount'] = counts.get(m['id'], 0)
    (catalog / 'manifest.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + '\n')
    board, refused = ({}, RefusalCounter())  # 4.1771
    if dbc is not None:
        sources = vehicle_sources()
        board, refused = all_boarding({r['id1'] for r in rows} | script_spawned_vehicles() | accessory_vehicles(tables, sources, {r['id1'] for r in rows}),
                                      templates, dbc, sources, conditions or [])
        kits, kit_refused = vehicle_kits(board, dbc, sources, conditions or [])
        kits.update(possess_kits(dbc, sources))  # 4.1428
        clicks = summon_clicks(templates, dbc, sources, conditions or [], board)  # 4.1251
        write_summon_clicks(clicks)
        classes, unported_slots = ac_vehicle_classes(board, refused, templates, dbc, sources, {c['npc'] for c in clicks})  # 4.1771
        item_click_rows = item_clicks(templates, dbc, sources, conditions or [])  # 4.1611
        write_item_clicks(item_click_rows)
        vehicle_conditions = write_vehicle_conditions(templates, conditions or [])  # 4.1804
        ride_phases = write_ride_phases(board, dbc, templates)  # 4.1720, P14 the summon spells' own rides
        write_vehicles(catalog, board)
        write_kits(catalog, kits)
        item_rides = write_item_rides(dbc, conditions or [], board)  # 4.1430
    fingerprint = refresh_manifest(catalog)
    return {'boardable': len(board), 'boardingRefused': dict(sorted(refused.items())),
            'ridePhases': ride_phases if dbc is not None else 0,  # 4.1720
            'vehicleConditions': vehicle_conditions if dbc is not None else {},  # 4.1804
            'itemRides': item_rides if dbc is not None else [],  # 4.1430
            'deliveries': sorted(a['spell'] for k in kits.values() for a in k['abilities'] if a and a.get('hitEntry') == DELIVERY_ABILITY) if dbc is not None else [],
            'destinations': sorted(a['spell'] for k in kits.values() for a in k['abilities'] if a and a.get('hitEntry') == DESTINATION_ABILITY) if dbc is not None else [],  # 4.1543
            'summonClicks': len(clicks) if dbc is not None else 0,
            'itemClicks': len(item_click_rows) if dbc is not None else 0,  # 4.1611
            'kits': len(kits) if dbc is not None else 0, 'abilities': sum(1 for k in kits.values() for a in k['abilities'] if a) if dbc is not None else 0,
            'abilitiesRefused': dict(sorted(kit_refused.items())) if dbc is not None else {},
            # 4.1771 every candidate's AC class, and the measures against what a character can board / use in AC: abilities over
            # the abilities carried plus those refused on boarded vehicles plus the spell slots of AC-player-boardable vehicles
            # the port does not board.
            'abilitiesRefusedSpells': {str(k): list(v) for k, v in sorted(ABILITY_REFUSALS.items())} if dbc is not None else {},  # 4.1781
            'vehicleClasses': dict(collections.Counter(c for c, _ in classes.values())) if dbc is not None else {},
            'acPlayerBoardable': sum(1 for c, _ in classes.values() if c in ('ported', 'acPlayerBoardable')) if dbc is not None else 0,
            'acPlayerBoardableRefused': {str(e): [templates[e]['name'], r] for e, (c, r) in sorted(classes.items()) if c == 'acPlayerBoardable'} if dbc is not None else {},
            'acUsableAbilities': (sum(1 for k in kits.values() for a in k['abilities'] if a) + sum(kit_refused.values()) + unported_slots) if dbc is not None else 0,
            'boardableSpawns': sum(1 for r in rows if r['id1'] in board), 'conditionedBoarding': sum(1 for v in board.values() if v['conditions']),
            'vehicleSpawns': len(rows), 'spawnsAdded': new, 'spawnsReplaced': replaced, 'definitionsAdded': len(added),
            'spawnsInCatalog': sum(1 for r in rows if r['guid'] in present), 'definitionsInCatalog': sum(1 for e in {r['id1'] for r in rows} if e in npcs),
            'lootedEntries': sum(1 for e in {r['id1'] for r in rows} if npcs[e].get('loot')),
            'entries': len({r['id1'] for r in rows}), 'hostileEntries': sum(1 for e in {r['id1'] for r in rows} if npcs[e].get('hostile')),
            'phased': sum(1 for r in rows if r['phasemask'] != 1), 'fingerprint': fingerprint}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--world-archive', type=Path, default=HERE / 'world_source_sql.tar.gz')
    parser.add_argument('--catalog', type=Path, default=HERE.parent.parent / 'assets/local_realm/catalog')
    parser.add_argument('--output-report', type=Path, default=HERE.parent.parent / 'tools/tests/fixtures/VEHICLE_CATALOG_REPORT.json')
    parser.add_argument('--dbc', type=Path, help='the client DBC folder (Vehicle.dbc, VehicleSeat.dbc, Spell.dbc, SpellDuration.dbc): writes vehicles.idx')
    parser.add_argument('--vendor-archive', type=Path, default=HERE / 'vendor_source_sql.tar.gz')
    args = parser.parse_args()
    report = patch(args.catalog, load_tables(args.world_archive), args.dbc, conditions_rows(args.vendor_archive) if args.dbc else None)
    args.output_report.write_text(json.dumps(report, indent=2, sort_keys=True) + '\n')
    print(json.dumps(report))


if __name__ == '__main__':
    main()
