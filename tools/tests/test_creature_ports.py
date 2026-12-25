#!/usr/bin/env python3
"""3.03 hand-ported creature scripts: the registry (tools/local_realm/creature_ports.json),
the ports (include/game/local_creature_ports.inc) and the generated tables agree."""
import json
import re
import sys
import tarfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/local_realm"))
INCLUDE = ROOT / "include/game"
PORTS = json.loads((ROOT / "tools/local_realm/creature_ports.json").read_text())["ports"]
SOURCE = (INCLUDE / "local_creature_ports.inc").read_text()
# 4.1523 the ports live in many files since 4.1438 (local_boss_ports_*.inc, local_instance_npc_ports.inc,
# local_creature_ports_*.inc); makeCreatureAI in local_creature_ports.inc dispatches all of them.
PORT_FILES = {f.name: f.read_text() for f in sorted(INCLUDE.glob("*.inc"))}
FACTORY = SOURCE[SOURCE.index("std::unique_ptr<LocalCreatureAI> makeCreatureAI"):]
# 4.1523 the open-world scripts' sources (zones, events, spell and world scripts) the ports pin, vendored apart from
# instance_script_source.tar.gz so patch_instance_scripts.py's input stays unchanged.
ARCHIVES = ("instance_script_source.tar.gz", "creature_port_source.tar.gz")
# A port of a SmartAI owner's rows (the Argent Tournament champions, 4.1253) names its rows, not a C++ file.
SMART_SOURCE = re.compile(r"^smart_scripts \(.+\)$")
SMART_PLUS = re.compile(r"^smart_scripts \(.+?\) \+ (\S+) (.+)$")
# P15 the registry keeps the ScriptNames of the generator's world SQL (data/sql/base, which its admission compares); the
# pinned C++ registers the names data/sql/updates gives them - the source holds the new name.
RENAMED_AT_PIN = {"npc_xt002_scrapbot": "npc_scrapbot", "npc_xt002_pummeller": "npc_pummeller", "npc_xt002_boombot": "npc_boombot",
                  "npc_xt002_life_spark": "npc_life_spark", "npc_ulduar_expedition_commander": "npc_expedition_commander",
                  "npc_ulduar_expedition_engineer": "npc_expedition_engineer",
                  "npc_ulduar_harpoonfirestate": "npc_razorscale_harpoon_fire_state",
                  "npc_ulduar_dark_rune_watcher": "npc_razorscale_dark_rune_watcher",
                  "npc_ulduar_dark_rune_guardian": "npc_razorscale_dark_rune_guardian",
                  "npc_ulduar_dark_rune_sentinel": "npc_razorscale_dark_rune_sentinel",
                  # Archimonde's Doomfire: no AI of its own at the pin; boss_archimonde's JustSummoned starts it.
                  "npc_doomfire": "boss_archimonde"}


# 4.1523 registered numbers a port reaches without naming them: a numbered range (Morogrim's murloc summons
# kMurloc1..+9, Blackheart's inciteTriggerId++), a creature its registered summon spell makes, or a spell registered for
# the generator's admission of the encounter. Reviewed one by one when the many-file layout was checked.
NOT_NAMED = {
    18667: {19301, 19302, 19303, 19304}, 27840: {27897, 27898}, 32327: {27897, 27898}, 19219: {20405},
    17976: {20083, 20078}, 17980: {19919, 19920}, 24744: {24745}, 17808: {17818}, 19220: {35286, 35287},
    11502: {21158}, 17852: {17920}, 18834: {18847}, 16808: {17621, 17622, 17623}, 17611: {17621, 17622, 17623},
    15712: {15718},  # Ouro's dirt mound: the scarabs its registered summon spell makes (4.1526)
    21213: {39814, 39815, 39816, 39817, 39818, 39819, 39820, 39821, 39822, 21913, 21920},
    # P15 reviewed when the registry check ran past its first failure again: ranges and registered summon spells' creatures.
    19622: {36959, 36960, 36961, 36962, 36963,  # Kael'thas' Summon Weapons A-G (kSummonWeaponA..kSummonWeaponG)
            21269, 21270, 21271, 21272, 21273,  # the weapons kWeaponFirst..kWeaponLast (21268-21274)
            21362, 21364},  # Phoenix and its egg (his Phoenix 36723's summon)
    21966: {22119, 22120},  # Sharkkis' Fathom Lurker / Sporebat (kSummonLurker / kSummonSporebat)
    21964: {22104},  # Caribdis' Cyclone (kSummonCyclone)
    21215: {21875},  # the Shadow of Leotheras (kSummonShadow 37781)
    15299: set(range(25866, 25884)),  # Viscidus' Summon Glob spells 25865-25884 cast in turn (kGlobSpell + i)
    15727: {25383},  # Spit Out, cast for him by at_cthun_stomach_exit (local_creature_ports.inc)
    29173: {29177, 29178, 29179, 29180, 29181},  # the defenders Korfax .. Rimblat (29176-29182, a range)
    25745: {25972},  # the Shaman Bonfire Bunnies kBonfireBunny + 0..2 (25971-25973)
}


def factory():
    """{entry: port struct} from makeCreatureAI's `case <entry>:` lines (several entries may share one port, and a
    case may be guarded by the map: `case 10162:if(n.mapId==229)return ...`)."""
    out = {}
    for g in re.finditer(r"((?:case\s+\d+u?\s*:\s*)+)(?:if\s*\([^;{]*?\)\s*)?return\s+makeCreaturePort<(\w+)>", FACTORY):
        for entry in re.findall(r"case\s+(\d+)", g.group(1)):
            out.setdefault(int(entry), g.group(2))
    return out


def factory_all():
    """{entry: every port struct its case returns}: a map-guarded case returns one port per map (10162's Upper Blackrock
    Spire and Blackwing Lair Nefarius), and the registry's numbers may live in any of them."""
    out = {}
    for m in re.finditer(r"case\s+(\d+)u?\s*:([^\n]*)", FACTORY):
        for name in re.findall(r"makeCreaturePort<(\w+)>", m.group(2)):
            out.setdefault(int(m.group(1)), [])
            if name not in out[int(m.group(1))]:
                out[int(m.group(1))].append(name)
    return out


# Index once. Scanning every generated table again for every port made
# this check quadratic as the registry grew. Keep first-definition order.
PORT_HOME = {}
PORT_NUMBERS = {}
PORT_HEADERS = set()
PORT_STRUCTS = {}
for filename, text in PORT_FILES.items():
    headings = list(re.finditer(r"^(?:struct\s|// port\s)", text, re.M))
    for index, heading in enumerate(headings):
        end = headings[index+1].start() if index+1 < len(headings) else len(text)
        if text.startswith("// port ",heading.start()):
            PORT_HEADERS.add(text[heading.start():end].split("\n",1)[0])
            continue
        match = re.match(r"struct\s+(\w+)\b",text[heading.start():heading.start()+256])
        if match:
            PORT_HOME.setdefault(match[1],filename)
            PORT_STRUCTS.setdefault(match[1],text[heading.start():end])
    if headings:
        PORT_NUMBERS[filename] = {int(v) for v in re.findall(r"\b(\d+)u?\b",text)}


def struct_text(name):
    return PORT_STRUCTS.get(name)


class RegistryTests(unittest.TestCase):
    def test_guarded_factory(self):
        factory_body = FACTORY[:FACTORY.index("\n}")]
        self.assertNotRegex(factory_body, r"\bbreak\s*;")
        self.assertIn("default:return nullptr;",factory_body)
        guarded = next(line for line in factory_body.splitlines() if "case 10162:" in line)
        self.assertIn("n.mapId==229",guarded)
        self.assertIn("n.mapId==469",guarded)
        self.assertTrue(guarded.split("//",1)[0].strip().endswith("return nullptr;"))

    def test_registry_matches_ports(self):
        made = factory()
        variants = factory_all()
        for p in PORTS:
            entry = p["entry"]
            # Every registered port has its `// port <entry> <script> <source>` line and a makeCreatureAI case.
            self.assertIn(entry, made, entry)
            # 4.1523 the boss round 8 and quest-script files are written by other rounds; their ports may share one
            # header line for several entries (4.1522: the kodo roundup's 4700-4702).
            home = PORT_HOME.get(made[entry])
            if home not in ("local_boss_ports_r8.inc", "local_creature_ports_quests.inc"):
                self.assertIn("// port %d %s %s" % (entry, p["script"], p["source"]), PORT_HEADERS, entry)
            text = struct_text(made[entry])
            self.assertIsNotNone(text, (entry, made[entry]))
            # Every registered spell or summon is a number the port names. 3.05: a port deriving from another port
            # names its base's constants too; 4.1523 the many-file ports also name numbers inline (castSpell(12345)).
            base = re.search(r"struct\s+\w+\s*(?:final\s*)?:\s*(?:public\s+)?(Port\w+)", text)
            if base:
                text += struct_text(base.group(1)) or ""
            numbers = {int(v) for v in re.findall(r"\b(\d+)u?\b", text)}
            # 4.1523 the port file's own constant tables (file-scope namespaces and arrays shared by its ports).
            numbers |= PORT_NUMBERS[home]
            # P15 the other ports of a map-guarded case (factory_all) and their files.
            for other in variants.get(entry, [])[1:]:
                numbers |= {int(v) for v in re.findall(r"\b(\d+)u?\b", struct_text(other) or "")}
                numbers |= PORT_NUMBERS.get(PORT_HOME.get(other),set())
            numbers |= NOT_NAMED.get(entry, set())
            for spell in p["spells"]:
                self.assertIn(spell, numbers, (entry, spell))
            for summon in p.get("summons", []):
                self.assertIn(summon, numbers, (entry, summon))
            self.assertEqual(p["spells"], sorted(set(p["spells"])))

    def test_instance_ports(self):
        """3.05: every registered InstanceScript part has its `// port-instance`
        line, a pinned source naming the script, and the generated map list
        holds the admitted ones."""
        registry = json.loads((ROOT / "tools/local_realm/creature_ports.json").read_text()).get("instances", [])
        text = (INCLUDE / "local_instance_ports.inc").read_text()
        lines = {int(m.group(1)): (m.group(2), m.group(3)) for m in re.finditer(r"^// port-instance (\d+) (\w+) (\S+)$", text, re.M)}
        self.assertEqual(sorted(lines), sorted(i["map"] for i in registry))
        partial = {int(m.group(1)): (m.group(2), m.group(3)) for m in re.finditer(r"^// partial-instance (\d+) (\w+) (\S+)$", text, re.M)}
        self.assertTrue(partial, "partial InstanceScript work must be named distinctly from admitted ports")
        self.assertTrue(set(partial).isdisjoint(i["map"] for i in registry))
        entries = {p["entry"] for p in PORTS}
        with tarfile.open(ROOT / "tools/local_realm/instance_script_source.tar.gz") as tar:
            for inst in registry:
                self.assertEqual(lines[inst["map"]], (inst["script"], inst["source"]))
                self.assertRegex(tar.extractfile(inst["source"]).read().decode("utf-8", "replace"), r"\b%s\b" % inst["script"])
                self.assertLessEqual(set(inst["ports"]), entries)
            for map_id, (script, source) in partial.items():
                self.assertRegex(tar.extractfile(source).read().decode("utf-8", "replace"), r"\b%s\b" % script)
        report = json.loads((ROOT / "tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json").read_text())["creaturePorts"]
        generated = [int(v) for v in re.findall(r"(\d+)u", (INCLUDE / "local_instance_ports_generated.inc").read_text())]
        self.assertEqual(generated, report["instances"])
        self.assertTrue(set(generated).isdisjoint(partial), "partial instance hooks must not enable map admission")
        self.assertEqual(sorted(generated + [int(k) for k in report["instancesRefused"]]), sorted(i["map"] for i in registry))

    def test_sources_are_the_pinned_scripts(self):
        files = {}
        for name in ARCHIVES:
            with tarfile.open(ROOT / "tools/local_realm" / name) as tar:
                for member in tar.getmembers():
                    if member.isfile():
                        files[member.name] = tar.extractfile(member).read().decode("utf-8", "replace")
        for p in PORTS:
            if SMART_SOURCE.match(p["source"]):
                continue
            # P15 a SmartAI owner's rows with the spell / object scripts its rows reach: "smart_scripts (...) + <file> <a>, <b>".
            mixed = SMART_PLUS.match(p["source"])
            if mixed:
                self.assertIn(mixed.group(1), files, p["entry"])
                for script in mixed.group(2).split(", "):
                    self.assertRegex(files[mixed.group(1)], r"\b%s\b" % script)
                continue
            self.assertIn(p["source"], files, p["entry"])
            self.assertRegex(files[p["source"]], r"\b%s\b" % RENAMED_AT_PIN.get(p["script"], p["script"]))

    def test_generated_tables(self):
        rows = [int(line.split(",")[0].strip("{u")) for line in (INCLUDE / "local_creature_ports_generated.inc").read_text().splitlines() if line.startswith("{")]
        self.assertEqual(rows, sorted(rows))
        report = json.loads((ROOT / "tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json").read_text())["creaturePorts"]
        self.assertEqual(rows, report["admitted"])
        self.assertEqual(sorted(set(rows) | {int(k) for k in report["refused"]}), sorted(p["entry"] for p in PORTS))
        text = (INCLUDE / "local_creature_port_spells_generated.inc").read_text()
        spells = [int(v) for v in re.findall(r"(\d+)u", text)]
        by_entry = {p["entry"]: p for p in PORTS}
        # 4.1427 the vehicles' creature_template_spell abilities are decoded beside the ports' spells; 4.1543 a destination
        # ability (kind 3: the driver's ground point) is not itself cast by the hull, its impact spell is.
        full = json.loads((ROOT / "tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json").read_text())
        vehicle = {int(k) for k, kind in full.get("vehicleAbilities", {}).items() if kind != 3}
        vehicle |= {impact for _, impact in full.get("vehicleDestinations", {}).values() if impact}
        self.assertEqual(spells, sorted({s for e in rows for s in by_entry[e]["spells"]} | vehicle))


if __name__ == "__main__":
    unittest.main()
