#!/usr/bin/env python3
"""The on-use spells of the consumables (3.70).

Player::CastItemUseSpell casts an item's ITEM_SPELLTRIGGER_ON_USE spells with
the item as m_CastItem; Spell::TakeCastItem spends a charge (a negative
SpellCharges destroys the item at its last one); Player::AddSpellAndCategoryCooldowns
reads the item's own SpellCooldown / SpellCategory / SpellCategoryCooldown
before the spell's; Player::CanUseItem gates the use on the item's races,
classes, team (ITEM_FLAG2_FACTION_HORDE 1 / ALLIANCE 2), skill and rank and
level. This tool copies those item_template columns from the pinned
world_source_sql.tar.gz for every consumable (class 0) whose only spell is an
on-use one in slot 1, except the learning case (483 / 55884, the recipes) and
an item that also needs a spell, a holiday, an honor or city rank, a map or an
area, or recovers for more than an hour (not implemented), into include/game/local_item_use_spells_generated.inc:

    {item, spell, charges, cooldownMs, categoryCooldownMs, category, subClass,
     requiredLevel, requiredSkill, requiredSkillRank, allowableClasses,
     allowableRaces, team},

sorted by item. A cooldown of -1 is item_template's "none"; the spell's own
values apply when both are negative. A rerun writes the same file.
"""
from __future__ import annotations
import argparse, tarfile, tempfile
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows  # noqa: E402

PIN = '4e80596cdaa21fa31830522f6f2d7ed8750bfffd'
LEARNING = {483, 55884}
# 4.1629 the quest items whose on-use spell is a self timed SPELL_AURA_DUMMY a ported script reads as a marker
# (Player::HasAura): Pagle's Fish Paste, Extra Strength (33166 -> 42644, read by at_nats_landing). The use holds the
# aura as any consumable's inert dummy does (local_item_use_spells.hpp kLocalQuestMarkerItemAuras).
# 4.1654 and the Ashtongue Cowl (31946 -> Ashtongue Ruse 39527: the self dummy plus its TRIGGER_SPELL of the ruse 42090,
# read by boss_alar's kill credit for Ruse of the Ashtongue 10946).
# 4.1859 and item 44307 (spell 60311, a 10 min self SPELL_AURA_DUMMY): its aura is the
# loot condition of item 44301 (conditions CONDITION_SOURCE_TYPE_CREATURE_LOOT_TEMPLATE, CONDITION_AURA 60311).
QUEST_MARKER_ITEMS = {31946, 33166, 44307}
# 4.1808 the miscellaneous (class 15) items whose on-use spell is a script's random cast the realm carries
# (local_item_random_casts.hpp): Player::CastItemUseSpell reads any class's slots. The Bag of Heart Candies (21813,
# Create Heart Candy 26678, spell_item_create_heart_candy).
SCRIPT_RANDOM_CAST_ITEMS = {21813}
# 4.1845 the quest (class 12) items whose on-use spell is a gender costume script the realm carries
# (local_item_random_casts.hpp kLocalItemCostumeScripts): the Warsong Orc Disguise (34870, 45759,
# spell_q11670_it_was_the_orcs_honest - the Warsong disguise of the user's gender, 45760 / 45762).
GENDER_COSTUME_SCRIPT_ITEMS = {34870}
# 4.1849 the quest (class 12) items whose on-use spell is the Zul'Drak Scourge disguise: the Ensorcelled Choker (38699,
# Scourge Disguise 51966 - the TRANSFORM, the endless FORCE_REACTION toward the Scourge (faction 20) and MOD_INVISIBILITY_DETECT
# 7; spell_linked_spell 51966 -> -52192 / 51971: spell_scourge_disguise_instability). The realm carries it as the character's
# own disguise aura (local_spell_import.hpp kLocalScourgeDisguiseItemSpell).
# And the other quest disguise items whose on-use spell is a timed self FORCE_REACTION (with a TRANSFORM or detection beside
# it): Dartol's Rod of Transformation 5462, Rotten Apple 15875, Amulet of Draconic Subversion 16787, Shadowy Potion 18802,
# Ahuurn's Elixir 24428, Box o' Tricks 30638, Elixir of Shadows 32446, Overseer Disguise Kit 37071, Cultist Acolyte Robes
# 44656, Cultist Acolyte's Hood 44784 (kLocalItemDisguiseSpells). Left out: the endless ones (Worg Disguise 33618, King
# Mrgl-Mrgl's Spare Suit 34620, Force Reaction Frost Giants 42147), the Gordok Ogre Suit 18258 (its SEND_EVENT 61 the decoder
# refuses) and the Orb of the Crawler 35237 (a SpellCooldown of -1000 the table cannot hold).
DISGUISE_ITEMS = {38699, 5462, 15875, 16787, 18802, 24428, 30638, 32446, 37071, 44656, 44784}
# 4.1864 the non-equippable items whose only on-use spell is an unscripted caster teleport (TELEPORT_UNITS to TARGET_DEST_DB,
# local_spell_import.hpp's casterTeleport shape): Orb of Returning 24335 (class 15, 31613), Blessed Medallion of Karabor 32757
# (class 12, 41234), Captured Legion Scroll 34420 (class 12, 45038), Darnarian's Scroll of Teleportation 35230 (class 12,
# 46149). Left out: the equipped ones (the Kirin Tor rings 54406, the Argent Crusader's Tabard 66238, Boots of the Bay 71436 -
# Player::CastItemUseSpell of an equippable item needs it worn, which this table does not model), the scripted ones
# (spell_item_recall 22563 / 22564, the engineering transporters) and the Dimensional Ripper - Everlook (a 4 h cooldown).
TELEPORT_ITEMS = {24335, 32757, 34420, 35230}
# 4.1869 and the Runes of Recall (18149 Horde / 18150 Alliance, class 12, 20 charges, the last one spends the item): Recall
# 22563 / 22564, a TELEPORT_UNITS to TARGET_DEST_DB inside Alterac Valley (AreaGroupId 27). spell_item_recall only moves the
# destination to the other team's row for a character fighting for the other team (GetTeamId(true) != GetBgTeamId); the
# realm's battlegrounds keep each character on its own team, so the row's own destination is AzerothCore's here too.
RECALL_ITEMS = {18149, 18150}
TELEPORT_ITEMS |= RECALL_ITEMS
# 4.1869 the equippable items whose on-use slot is one of those caster teleports (local_item_use_spells.hpp `equipped`:
# WorldSession::HandleUseItemOpcode needs an item of an InventoryType other than INVTYPE_NON_EQUIP worn): the Kirin Tor
# rings (Teleport to Dalaran 54406, slot 2 beside an equip spell), the Argent Crusader's Tabard 46874 (Teleport to the
# Argent Tournament 66238) and the Alterac Valley insignias (Frostwolf 17690 / 17905, Stormpike 17691 / 17900: Recall).
# Their on-use slot is moved to slot 1 and their equip slots (spelltrigger 1, read by the equipment's own path) dropped.
# Left out: the test item 52567 ("Test Buyback Gold Cost Ring"). Boots of the Bay 50287 (Teleport: Booty Bay 71436, a 24 h
# SpellCooldown) is kept since 4.1894 (LONG_COOLDOWN_TELEPORT_ITEMS below).
EQUIPPED_TELEPORT_ITEMS = {40585, 40586, 44934, 44935, 45688, 45689, 45690, 45691, 48954, 48955, 48956, 48957,
                           51557, 51558, 51559, 51560, 46874, 17690, 17691, 17900, 17905, 50287}
EQUIPPED_TELEPORT_SPELLS = {54406, 66238, 22563, 22564, 71436}
# P15 the Filled Brewfest Steins (class 2 misc weapons, INVTYPE_WEAPON): Use Filled Brewfest Stein 41921 / 41943-41946 in slot 1
# (the drink: INEBRIATE, Brewfest Drink and Revert to Mug) - worn to be used, as the teleports above; spell_brewfest_unfill_keg's
# empty stein in return (local_item_random_casts.hpp localBrewfestEmptyStein). The empty steins' Filling 41920 (an OPEN_LOCK at the
# aimed keg object) stays out.
BREWFEST_FILLED_STEINS = {32915, 32917, 32918, 32919, 32920, 33017, 33018, 33019, 33020, 33021, 37893, 37894, 37895, 37896, 37897}
EQUIPPED_TELEPORT_ITEMS |= BREWFEST_FILLED_STEINS
EQUIPPED_TELEPORT_SPELLS |= {41921, 41943, 41944, 41945, 41946}
# 4.1894 the teleport items whose recovery is past an hour (SpellCooldown 4 h / 24 h): the realm's saved spell cooldowns
# hold up to kLocalMaxItemCooldownMs (24 h, local_cooldowns.hpp) and run on while the character is offline (SpellHistory
# keeps end times). The engineering transporters (class 4, INVTYPE_NON_EQUIP, Engineering 260 / 350): Dimensional
# Ripper - Everlook 18984 (23442), Dimensional Ripper - Area 52 30542 (36890, spell_item_dimensional_ripper_area52) and
# Ultrasafe Transporter: Toshley's Station 30544 (36941, spell_item_ultrasafe_transporter) - the teleport always happens;
# the scripts' extra malfunction casts (Area 52: 50 % one of four transforms / soul splits, Toshley's: 5 %) are not
# carried. And Boots of the Bay 50287 (equipped, 71436).
LONG_COOLDOWN_TELEPORT_ITEMS = {18984, 30542, 30544, 50287}
TELEPORT_ITEMS |= {18984, 30542, 30544}
# 4.1899 Drakuru's Last Wish 43059 (class 12 quest item, 'Anywhere but here...'): its 57553 teleports the user to
# spell_target_position (571, 5875.43, -1981.37, 234.671) - TELEPORT_UNITS at TARGET_UNIT_TARGET_ANY to TARGET_DEST_DB, cast at
# the user (generate_npc_spell_profiles.py ITEM_SELF_TARGET_TELEPORTS, local_gameplay.hpp kLocalItemSelfTeleports).
TELEPORT_ITEMS |= {43059}
# P13 the keys (class 12 / 13) whose only on-use spell is Opening 3366 - an OPEN_LOCK at the aimed object whose Lock.dbc row
# names the key (local_spell_import.hpp itemOpenLockObject; LocalGameplay's UseItem runs the object's use with the key).
# Left out: the Gordok keys (18266 / 18268: an area / map the table does not hold - skipped below anyway), the Tainted
# Core 31088 (three slots), the Empty Brewfest Stein 32911 (its Filling 41920 is the P15 keg path) and the currency test
# tokens (class 10).
OPEN_LOCK_KEY_ITEMS = {3467, 3499, 5521, 6893, 7146, 11000, 11140, 11885, 12301, 12382, 13523, 13704, 13873, 18249, 24490,
                       27991, 28395, 30438, 31084, 31704, 34117, 35705, 42482, 45796}
MAX_ITEM_COOLDOWN_MS = 86400000


def item_rows(world: Path):
    with tempfile.TemporaryDirectory() as directory, tarfile.open(world) as tar:
        tar.extract(tar.getmember('item_template.sql'), directory, filter='data')
        return list(sql_rows(Path(directory) / 'item_template.sql', 'item_template'))


def use_spells(rows):
    out = []
    for item in sorted(rows, key=lambda r: r['entry']):
        # 4.133 the mage's mana gems (ItemLimitCategory 4, one a class 4 item)
        # carry their on-use spell in slot 2 with its charges; Player::
        # CastItemUseSpell reads every slot, so their slot is moved to slot 1.
        # 4.856 the warlock's healthstones (ItemLimitCategory 3) carry theirs the same way.
        if item['itemlimitcategory'] in (3, 4) and not item['spellid_1'] and item['spellid_2'] > 0 and \
                item['spelltrigger_2'] == 0 and not any(item[f'spellid_{k}'] for k in range(3, 6)):
            item = dict(item)
            for column in ('spellid', 'spelltrigger', 'spellcharges', 'spellcooldown', 'spellcategory', 'spellcategorycooldown'):
                item[f'{column}_1'] = item[f'{column}_2']
            item['spellid_2'] = 0
            item['class'] = 0
        equipped = generic_equipped = False
        if item['entry'] in EQUIPPED_TELEPORT_ITEMS:
            slots = [k for k in range(1, 6) if item[f'spellid_{k}'] in EQUIPPED_TELEPORT_SPELLS and item[f'spelltrigger_{k}'] == 0]
            others = [k for k in range(1, 6) if item[f'spellid_{k}'] and k not in slots and item[f'spelltrigger_{k}'] != 1]
            if len(slots) != 1 or others:
                raise ValueError(f'item {item["entry"]}: unexpected spell slots for an equipped teleport')
            k = slots[0]
            item = dict(item)
            for column in ('spellid', 'spelltrigger', 'spellcharges', 'spellcooldown', 'spellcategory', 'spellcategorycooldown'):
                item[f'{column}_1'] = item[f'{column}_{k}']
            for j in range(2, 6):
                item[f'spellid_{j}'] = 0
            item['class'] = 0
            equipped = True
        # 4.1902 every other equippable item (InventoryType not INVTYPE_NON_EQUIP) with one ITEM_SPELLTRIGGER_ON_USE slot beside
        # only equip / chance-on-hit slots - the trinkets' on-use (the Sunwell vial's Vessel of the Naaru 45064, Talisman of
        # Ephemeral Power, Icon of the Silver Crescent): WorldSession::HandleUseItemOpcode needs it worn, Player::CastItemUseSpell
        # reads the slot with its own SpellCooldown / SpellCategory / SpellCategoryCooldown (the trinkets' shared 1141 category).
        # The slot moves to slot 1; the equip and chance-on-hit slots stay with the equipment's own paths.
        elif item['inventorytype'] != 0 and item['entry'] not in QUEST_MARKER_ITEMS | DISGUISE_ITEMS | TELEPORT_ITEMS | \
                SCRIPT_RANDOM_CAST_ITEMS | GENDER_COSTUME_SCRIPT_ITEMS:  # those keep their own reviewed rows
            slots = [k for k in range(1, 6) if item[f'spellid_{k}'] > 0 and item[f'spelltrigger_{k}'] == 0]
            others = [k for k in range(1, 6) if item[f'spellid_{k}'] > 0 and k not in slots and item[f'spelltrigger_{k}'] not in (1, 2)]
            if len(slots) == 1 and not others:
                k = slots[0]
                item = dict(item)
                for column in ('spellid', 'spelltrigger', 'spellcharges', 'spellcooldown', 'spellcategory', 'spellcategorycooldown'):
                    item[f'{column}_1'] = item[f'{column}_{k}']
                for j in range(2, 6):
                    item[f'spellid_{j}'] = 0
                item['class'] = 0
                equipped = generic_equipped = True
        if item['entry'] in QUEST_MARKER_ITEMS or item['entry'] in SCRIPT_RANDOM_CAST_ITEMS or item['entry'] in GENDER_COSTUME_SCRIPT_ITEMS or \
                item['entry'] in DISGUISE_ITEMS or item['entry'] in TELEPORT_ITEMS or item['entry'] in OPEN_LOCK_KEY_ITEMS:
            item = dict(item)
            item['class'] = 0
        if item['class'] != 0 or item['spellid_1'] <= 0 or item['spelltrigger_1'] != 0 or item['spellid_1'] in LEARNING:
            continue
        if any(item[f'spellid_{k}'] for k in range(2, 6)):
            continue
        # 4.1806 an item of a holiday is kept with its HolidayId: Player::CanUseItem refuses its use while no game event of
        # that holiday runs (IsHolidayActive, EQUIP_ERR_CANT_DO_RIGHT_NOW) - local_item_use_spells.hpp's `holiday`.
        # 4.1894 RequiredSpell is carried for the long-recovery teleport items (local_item_use_spells.hpp `requiredSpell`).
        if (item['requiredspell'] and item['entry'] not in LONG_COOLDOWN_TELEPORT_ITEMS) or item['requiredhonorrank'] or \
                item['requiredcityrank'] or item['map'] or item['area']:
            continue
        races = 0 if item['allowablerace'] == -1 else item['allowablerace'] & 0xFFFFFFFF
        classes = 0 if item['allowableclass'] == -1 else item['allowableclass'] & 0xFFFFFFFF
        if (races and not races & 0x7FF) or (classes and not classes & 0x7FF) or item['allowablerace'] == 0 or \
                item['allowableclass'] == 0:
            continue
        team = item['flagsextra'] & 3
        if team == 3:
            continue
        # A recovery past an hour (the realm's saved cooldowns are bounded
        # there) is not implemented: the item is left out.
        limit = MAX_ITEM_COOLDOWN_MS if item['entry'] in LONG_COOLDOWN_TELEPORT_ITEMS else 3600000
        if item['spellcooldown_1'] > limit or item['spellcategorycooldown_1'] > limit:
            continue
        for column, low, high in (('spellcharges_1', -32768, 32767), ('spellcooldown_1', -1, limit),
                                  ('spellcategory_1', 0, 65535), ('spellcategorycooldown_1', -1, limit),
                                  ('requiredlevel', 0, 255), ('requiredskill', 0, 65535), ('requiredskillrank', 0, 65535)):
            if not low <= item[column] <= high:
                if generic_equipped:
                    break  # 4.1902 a worn item's value the table cannot hold (a negative category recovery): left out
                raise ValueError(f'item {item["entry"]}: {column} {item[column]} out of range')
        else:
            generic_equipped = False
        if generic_equipped:
            continue
        out.append((item['entry'], item['spellid_1'], item['spellcharges_1'], item['spellcooldown_1'],
                     item['spellcategorycooldown_1'], item['spellcategory_1'], item['subclass'], item['requiredlevel'],
                     item['requiredskill'], item['requiredskillrank'], classes, races, team, item['holidayid'], int(equipped),
                     item['requiredspell']))
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--world-archive', type=Path, default=HERE / 'world_source_sql.tar.gz')
    parser.add_argument('--output', type=Path, default=HERE.parent.parent / 'include/game/local_item_use_spells_generated.inc')
    args = parser.parse_args()
    rows = use_spells(item_rows(args.world_archive))
    lines = ['// AzerothCore ' + PIN + ' item_template on-use spells of the consumables (item, spell, charges, cooldownMs, '
             'categoryCooldownMs, category, subClass, requiredLevel, requiredSkill, requiredSkillRank, allowableClasses, '
             'allowableRaces, team[, holiday]); generated by tools/local_realm/generate_item_use_spells.py.']
    # 4.1806 the holiday column only where it is set (the struct's default is 0), so the other rows read as before.
    # 4.1869 and the equipped column only where it is set (after the holiday column, written as 0 there if needed).
    # 4.1894 and the requiredSpell column only where it is set (after holiday and equipped, written out there).
    lines += [('{%du,%du,%d,%d,%d,%du,%du,%du,%du,%du,0x%xu,0x%xu,%du,%du,%s,%du},' % (row[:14] + ('true' if row[14] else 'false', row[15])))
              if row[15] else
              ('{%du,%du,%d,%d,%d,%du,%du,%du,%du,%du,0x%xu,0x%xu,%du,%du,true},' % row[:14]) if row[14] else
              ('{%du,%du,%d,%d,%d,%du,%du,%du,%du,%du,0x%xu,0x%xu,%du,%du},' % row[:14]) if row[13] else
              ('{%du,%du,%d,%d,%d,%du,%du,%du,%du,%du,0x%xu,0x%xu,%du},' % row[:13]) for row in rows]
    args.output.write_text('\n'.join(lines) + '\n')
    print(f'{len(rows)} consumables with an on-use spell; {len({r[1] for r in rows})} spells')


if __name__ == '__main__':
    main()
