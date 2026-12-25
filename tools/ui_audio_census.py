#!/usr/bin/env python3
"""4.1866 Package 19 census: original interface, controller and audio.

Measures what the client carries of the original 3.3.5a interface and sound
behaviour, class by class, from evidence in the source tree. The package share
is the plain mean of the measured classes.

Reference sources, per class:
  frameXmlElements   the interface element table in src/ui/framexml_takeover.cpp
                     (an element counts when the original FrameXML draws it, or
                     when the client draws into a frame FrameXML owns)
  lodAddons          the 3.3.5a load-on-demand Blizzard addons named in
                     src/addons/toc_parser.cpp (spellings taken from FrameXML);
                     counted as verified only when a test in tools/tests drives
                     the addon or its main frame - a generic LoadAddOn alone is
                     not evidence that the addon's API calls work
  soundContentDbcs   every client DBC whose rows name sounds (SoundEntries ids
                     or sound kits); counted when the client reads the table
  soundProcessingDbcs the DBCs that shape playback (filters, provider and
                     sample preferences, advanced entries); counted when read
  ps4Panels          console acceptance, the panels the
                     console acceptance names
  ps4Sound           console audio
  ps4Controller      console input

4.1868: a DBC that the user's client tables hold with zero rows (WorldChunkSounds in
3.3.5a) has nothing to carry; it is listed as "empty" and left out of its class's total.
That needs the DBC directory (WOWPS_DBC_DIR or --dbc); without it the table counts as
missing, as before.

Not measured here, and said so in the report: the Lua API surface and the event
list the original FrameXML expects. Both need the original Interface files,
which are the user's own client data and are not in this repository.
"""
import argparse
import json
import os
import re
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC_DIRS = [ROOT / 'src', ROOT / 'include']
TEST_DIR = ROOT / 'tools' / 'tests'

_text_cache = {}


def files(dirs, exts=('.cpp', '.hpp', '.inc', '.h')):
    for d in dirs:
        for p in d.rglob('*'):
            if p.is_file() and p.suffix in exts:
                yield p


def text(p):
    if p not in _text_cache:
        try:
            _text_cache[p] = p.read_text(errors='replace')
        except OSError:
            _text_cache[p] = ''
    return _text_cache[p]


def find(pattern, dirs=SRC_DIRS, exts=('.cpp', '.hpp', '.inc', '.h'), exclude=()):
    """First file:line whose text matches pattern, or None."""
    rx = re.compile(pattern)
    for p in sorted(files(dirs, exts)):
        rel = str(p.relative_to(ROOT))
        if any(x in rel for x in exclude):
            continue
        for i, line in enumerate(text(p).splitlines(), 1):
            if rx.search(line):
                return f'{rel}:{i}'
    return None


DBC_DIR = None


def dbc_rows(name):
    """Row count of a client DBC in DBC_DIR, or None when the directory or file is absent."""
    if not DBC_DIR:
        return None
    p = Path(DBC_DIR) / (name + '.dbc')
    try:
        head = p.read_bytes()[:20]
    except OSError:
        return None
    if len(head) < 20 or head[:4] != b'WDBC':
        return None
    return struct.unpack('<I', head[4:8])[0]


def cls(name, items):
    items_counted = [it for it in items if it.get('carried') is not None]
    carried = sum(1 for it in items_counted if it['carried'])
    total = len(items_counted)
    return {'class': name, 'carried': carried, 'total': total,
            'share': round(100.0 * carried / total, 2) if total else 0.0,
            'items': items}


def frame_xml_elements():
    full = text(ROOT / 'src/ui/framexml_takeover.cpp')
    start = full.find('kElements{{')
    src = full[start:full.find('}};', start)]
    rows = re.findall(r'\{UiElement::(\w+),\s*"(\w+)"(,\s*false)?\}', src)
    # framexml_takeover.cpp: "The first four are shared surfaces, where this
    # client draws into a frame FrameXML owns rather than beside it".
    shared = {'Minimap', 'WorldMap', 'ZoneText', 'Taxi'}
    items = []
    for element, name, handed in rows:
        if handed:
            how = 'original FrameXML draws it'
        elif element in shared:
            how = 'client draws into the FrameXML-owned frame'
        else:
            how = None
        items.append({'name': element, 'carried': how is not None,
                      'evidence': how or 'client draws its own window'})
    return cls('frameXmlElements', items)


LOD_MAIN_FRAME = {
    'Blizzard_AchievementUI': 'AchievementFrame', 'Blizzard_ArenaUI': 'ArenaEnemyFrame',
    'Blizzard_AuctionUI': 'AuctionFrame', 'Blizzard_BarberShopUI': 'BarberShopFrame',
    'Blizzard_BattlefieldMinimap': 'BattlefieldMinimap', 'Blizzard_BindingUI': 'KeyBindingFrame',
    'Blizzard_Calendar': 'CalendarFrame', 'Blizzard_CombatLog': 'CombatLogQuickButtonFrame',
    'Blizzard_CombatText': 'CombatText', 'Blizzard_DebugTools': 'EventTraceFrame',
    'Blizzard_GlyphUI': 'GlyphFrame', 'Blizzard_GMChatUI': 'GMChatStatusFrame',
    'Blizzard_GMSurveyUI': 'GMSurveyFrame', 'Blizzard_GuildBankUI': 'GuildBankFrame',
    'Blizzard_InspectUI': 'InspectFrame', 'Blizzard_ItemSocketingUI': 'ItemSocketingFrame',
    'Blizzard_MacroUI': 'MacroFrame', 'Blizzard_RaidUI': 'RaidPullout',
    'Blizzard_TalentUI': 'PlayerTalentFrame', 'Blizzard_TimeManager': 'TimeManagerFrame',
    'Blizzard_TokenUI': 'TokenFrame', 'Blizzard_TradeSkillUI': 'TradeSkillFrame',
    'Blizzard_TrainerUI': 'ClassTrainerFrame',
}


def lod_addons():
    src = text(ROOT / 'src/addons/toc_parser.cpp')
    block = src[src.find('kKnown[]'):src.find('};', src.find('kKnown[]'))]
    names = re.findall(r'"(Blizzard_\w+)"', block)
    items = []
    for n in names:
        frame = LOD_MAIN_FRAME.get(n, n)
        ev = find(re.escape(n) + '|' + re.escape(frame) + r'\b', [TEST_DIR],
                  exts=('.cpp', '.py', '.lua', '.sh'))
        items.append({'name': n, 'carried': ev is not None,
                      'evidence': ev or 'no test drives this addon or its main frame'})
    return cls('lodAddons', items)


SOUND_CONTENT_DBCS = [
    'SoundEntries', 'ZoneMusic', 'ZoneIntroMusicTable', 'SoundAmbience',
    'CreatureSoundData', 'NPCSounds', 'EmotesTextSound', 'VocalUISounds',
    'UISoundLookups', 'WeaponImpactSounds', 'WeaponSwingSounds2',
    'FootstepTerrainLookup', 'TerrainTypeSounds', 'SoundWaterType',
    'SheatheSoundLookups', 'ItemGroupSounds', 'SpellVisualKit', 'Weather',
    'WorldStateZoneSounds', 'SoundEmitters', 'WorldChunkSounds',
]
SOUND_PROCESSING_DBCS = [
    'SoundEntriesAdvanced', 'SoundFilter', 'SoundFilterElem',
    'SoundProviderPreferences', 'SoundSamplePreferences',
]


def dbc_class(name, dbcs):
    items = []
    for d in dbcs:
        if dbc_rows(d) == 0:
            items.append({'name': d + '.dbc', 'carried': None,
                          'evidence': 'empty in the user\'s 3.3.5a tables (0 rows): nothing to carry, not counted'})
            continue
        ev = find(r'"' + re.escape(d) + r'\.dbc"', exclude=('tools/tests',))
        items.append({'name': d + '.dbc', 'carried': ev is not None,
                      'evidence': ev or 'the client never reads this table'})
    return cls(name, items)


def ps4_panels():
    full = text(ROOT / 'src/ui/framexml_takeover.cpp')
    start = full.find('kElements{{')
    src = full[start:full.find('}};', start)]
    handed = set(m for m, _ in re.findall(r'\{UiElement::(\w+),\s*"\w+"(,\s*false)\}', src))
    panels = [('Charakter', 'CharacterFrame'), ('Taschen', 'Bags'), ('Zauberbuch', 'Spellbook'),
              ('Talente', 'Talents'), ('Quests', 'QuestLog'), ('Karte', 'WorldMap'),
              ('Gossip', 'Gossip'), ('Händler', 'Vendor'), ('Bank', 'Bank'), ('Post', 'Mail'),
              ('Auktion', 'AuctionHouse'), ('Gruppe', 'PartyFrames'), ('Sozial', 'Social')]
    items = []
    for label, element in panels:
        ok = element in handed or element == 'WorldMap'
        items.append({'name': label, 'carried': ok,
                      'evidence': f'UiElement::{element} ' + ('handed to FrameXML' if element in handed
                                                              else 'shared FrameXML surface' if ok else 'client window')})
    return cls('ps4Panels', items)


def ps4_sound():
    checks = [
        ('Musik', r'"ZoneMusic\.dbc"'),
        ('Umgebung', r'"SoundAmbience\.dbc"'),
        ('Kampfgeräusche', r'"WeaponImpactSounds\.dbc"'),
        ('Kreaturensprache', r'"CreatureSoundData\.dbc"'),
        ('Lautstärkeregler', r'Sound_MasterVolume|masterVolume|MasterVolume'),
    ]
    items = []
    for label, rx in checks:
        ev = find(rx, exclude=('tools/tests',))
        items.append({'name': label, 'carried': ev is not None, 'evidence': ev or 'not found'})
    return cls('ps4Sound', items)


def ps4_controller():
    checks = [
        ('Belegungen der Anleitung', r'controller', ('controller_test.py',)),
        ('Zielwechsel', r'(?i)target', ('controller_test.py', 'framexml_pad_test.cpp')),
        ('Aktionsleisten', r'(?i)action', ('framexml_pad_test.cpp', 'local_services_controller_actions_test.cpp')),
        ('Menüs', r'(?i)focus|menu', ('framexml_pad_focus_walk_test.cpp', 'framexml_pad_test.cpp')),
        # P19 every 3.3.5a binding command has a pad route (the binding wheel for the last 32)
        ('Alle Tastenbelegungen', r'every command has a pad route', ('pad_binding_reach_test.cpp',)),
    ]
    items = []
    for label, rx, tests in checks:
        ev = None
        for t in tests:
            p = TEST_DIR / t
            if p.exists() and re.search(rx, text(p)):
                ev = f'tools/tests/{t}'
                break
        items.append({'name': label, 'carried': ev is not None, 'evidence': ev or 'no test'})
    return cls('ps4Controller', items)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--report', type=Path, default=ROOT / 'tools/tests/fixtures' / 'UI_AUDIO_CENSUS_REPORT.json')
    ap.add_argument('--dbc', default=os.environ.get('WOWPS_DBC_DIR', 'Data/dbc'))
    args = ap.parse_args()
    global DBC_DIR
    DBC_DIR = args.dbc if args.dbc and Path(args.dbc).is_dir() else None
    classes = [frame_xml_elements(), lod_addons(),
               dbc_class('soundContentDbcs', SOUND_CONTENT_DBCS),
               dbc_class('soundProcessingDbcs', SOUND_PROCESSING_DBCS),
               ps4_panels(), ps4_sound(), ps4_controller()]
    share = round(sum(c['share'] for c in classes) / len(classes), 2)
    report = {
        'tool': 'tools/ui_audio_census.py',
        'share': share,
        'classes': classes,
        'notMeasured': {
            'luaApi': 'the globals the original FrameXML calls; needs the original Interface files (user client data, not in the repository)',
            'events': 'the events the original FrameXML registers for; same reason',
        },
        'liveTest': 'nothing here is tested on the console; verdicts are evidence in the source tree',
    }
    args.report.write_text(json.dumps(report, indent=1, ensure_ascii=False) + '\n')
    print(json.dumps({c['class']: [c['carried'], c['total'], c['share']] for c in classes}), 'share', share)


if __name__ == '__main__':
    main()
