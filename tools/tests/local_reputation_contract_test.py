#!/usr/bin/env python3
from __future__ import annotations
import hashlib, json, re, struct, sys
from pathlib import Path

ROOT=Path(__file__).resolve().parents[2]
CAT=ROOT/'assets/local_realm/catalog'
MAGIC=b'WPCAT01\0'

def read_pack(path: Path):
    data=path.read_bytes(); magic,count,index=struct.unpack_from('<8sII',data,0)
    assert magic==MAGIC and index==16
    out={}
    for i in range(count):
        key,offset,length=struct.unpack_from('<IQI',data,16+i*16)
        out[key]=json.loads(data[offset:offset+length])
    return out

realm=(ROOT/'src/game/local_realm.cpp').read_text()
lan=(ROOT/'include/game/lan_discovery.hpp').read_text()
save_version=int(re.search(r'constexpr uint8_t SaveVersion = (\d+)\b',realm).group(1))
gameplay_version=int(re.search(r'GameplayVersion = (\d+)\b',lan).group(1))
assert save_version >= 34, save_version
assert gameplay_version >= 89, gameplay_version
assert 'if(version>=34)' in realm and 'p.reputations.reserve(reputationCount)' in realm
assert 'validLocalReputations(record.player)' in realm
assert 'p.migrateLegacyReputation = version < 34' in realm

manifest=json.loads((CAT/'manifest.json').read_text())
for name,meta in manifest['files'].items():
    data=(CAT/name).read_bytes()
    assert len(data)==meta['bytes']
    assert hashlib.sha256(data).hexdigest()==meta['sha256']

items=read_pack(CAT/'items.pack')
quests=read_pack(CAT/'quests.pack')
npcs=read_pack(CAT/'npcs.pack')
contacts=read_pack(CAT/'contacts.pack')
item_gates=[x for x in items.values() if x.get('requiredReputationFaction',0)]
assert len(item_gates)==909, len(item_gates)
assert all(0<=x.get('requiredReputationRank',0)<=7 for x in item_gates)
assert all(x.get('requiredReputationRank',0)==0 for x in items.values() if not x.get('requiredReputationFaction',0))

quest_gates=[]; reward_quests=[]
for q in quests.values():
    reqs=q.get('reputationRequirements',[])
    if q.get('requiredMinRepFaction',0) or q.get('requiredMaxRepFaction',0) or reqs:
        quest_gates.append(q)
        assert all(r.get('factionId',0)>0 and -42000<=r.get('value',0)<=42999 for r in reqs)
        # Creature contacts; a quest-giver object or a starting item has none (2.70 / 2.71).
        for entry in {q['giverEntry'], q['turnInEntry']} - {0}:
            assert q['id'] in contacts.get(entry, []) and npcs[entry].get('questGiver')
    if q.get('reputationRewards'): reward_quests.append(q)
# Match the bundled quest catalog. Check exact membership as well as totals.
def quest_ids(rows):
    return hashlib.sha256(b''.join(struct.pack('<I', v) for v in sorted(q['id'] for q in rows))).hexdigest()

assert len(quests)==8011, len(quests)
assert len(quest_gates)==616, len(quest_gates)
assert len(reward_quests)==4845, len(reward_quests)
assert quest_ids(quest_gates)=='06e26ab2ec981d7b8bf116f7d574fc8524f2389584d86de8c192d3df35d9e30d'
assert quest_ids(reward_quests)=='342bb61b77365ca103d8c6d7b7a841aef4b6ad561f6d29787aa8df09c9384f6a'
# 3.35 QUEST_SPECIAL_FLAGS_NO_REP_SPILLOVER quests carry their flag.
assert sum(1 for q in quests.values() if q.get('noRepSpillover'))==40
assert quests[7791].get('noRepSpillover') is True
for q in reward_quests:
    assert len(q['reputationRewards'])<=5
    for r in q['reputationRewards']:
        assert r['factionId']>0 and -9<=r['valueId']<=9

rows=[]
for line in (ROOT/'include/game/local_vendor_stock_generated.inc').read_text().splitlines():
    # 4.963 added ExtendedCost, AllowableClass and Flags2 after the six original columns.
    m=re.fullmatch(r'\{(\d+)u,(\d+)u,(\d+)u,(\d+)u,(\d+)u,(\d+)u,(\d+)u,(\d+)u,(\d+)u\},',line.strip())
    if m: rows.append(tuple(map(int,m.groups())))
assert len(rows)==37810, len(rows)  # 4.1516: the current vendor import (was 24298)
gated=[r for r in rows if r[4]]
assert len(gated)==1077, len(gated)
assert all(0<=r[5]<=7 for r in gated)
report=json.loads((ROOT/'tools/local_realm/VENDOR_IMPORT_REPORT.json').read_text())
assert 'reputation purchase gate not implemented' not in report.get('excludedReasons',{})
assert report['runtimeOffers']==37810==len(rows)

application=(ROOT/'src/core/application_local_realm.cpp').read_text()
assert 'loadDBC("Faction.dbc")' in application and 'setFactionReputationBases' in application
assert 'loadDBC("QuestFactionReward.dbc")' in application

gameplay=(ROOT/'src/game/local_gameplay.cpp').read_text()
quest_eligibility=(ROOT/'include/game/local_quest_eligibility.hpp').read_text()
assert 'localFactionBaseReputation' in gameplay and 'migrateLegacyReputation' in gameplay
assert 'localVendorDiscountedBuyTotal' in gameplay
assert 'Your reputation is too low for this quest' in quest_eligibility

gh=(ROOT/'src/game/game_handler.cpp').read_text()
assert 'return localReputationStanding(*player, factionId);' in gh
assert 'if (localExploration_) return;' in gh

print(f'PASS 4.3 reputation contract: current Save{save_version}/LAN{gameplay_version}, migration floor Save34/LAN89, base migration, {len(item_gates)} item gates, {len(gated)} vendor gates, {len(quest_gates)} quest gates, {len(reward_quests)} reward quests, 40 without spillover, manifest hashes')
