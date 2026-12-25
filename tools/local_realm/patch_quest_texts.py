#!/usr/bin/env python3
"""The quest dialog texts of the catalog quests (4.1327).

The reference's quest dialogs read four texts (WorldSession / PlayerMenu): QUEST_DETAILS shows
quest_template.QuestDescription and, under "Quest Objectives", LogDescription (Objectives);
QUEST_REQUEST_ITEMS shows quest_request_items.CompletionText while the quest is incomplete; and
QUEST_OFFER_REWARD shows quest_offer_reward.RewardText at the turn-in. The catalog quests carry one
description (import_world_catalog.py: LogDescription, else QuestDescription, its tokens expanded).

This tool adds to each catalog quest of quests.pack, raw (the client-side tokens $N, $B, $C, $R,
$G male:female; stay for the dialog to expand):

    details         QuestDescription
    objectivesText  LogDescription
    progressText    quest_request_items.CompletionText
    rewardText      quest_offer_reward.RewardText

each at most 4000 bytes (UTF-8 cut at a character boundary), left out when empty. Inputs: the
pinned world_source_sql.tar.gz (quest_template) and quest_text_source_sql.tar.gz (AzerothCore
4e80596cdaa21fa31830522f6f2d7ed8750bfffd quest_details, quest_offer_reward, quest_request_items).
Run it after every patcher that adds catalog quests; a rerun writes the same pack.
"""
from __future__ import annotations
import argparse, hashlib, sys, tarfile, tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows  # noqa: E402
from patch_reputation_catalog import read_pack, write_pack, refresh_manifest  # noqa: E402

TEXT_ARCHIVE = HERE / 'quest_text_source_sql.tar.gz'
TEXT_ARCHIVE_SHA256 = 'e0e1fea2676b9ae714ad0f05402a22df75811518343e198accfa347bc61095e1'
MAX_TEXT = 4000


def bounded(text):
    text = (text or '').replace('\r', '').replace('\0', '').strip()
    return text.encode('utf-8')[:MAX_TEXT].decode('utf-8', errors='ignore')


def tables(world_archive: Path):
    assert hashlib.sha256(TEXT_ARCHIVE.read_bytes()).hexdigest() == TEXT_ARCHIVE_SHA256, 'Unexpected quest text archive'
    with tempfile.TemporaryDirectory() as tmp:
        with tarfile.open(TEXT_ARCHIVE) as tar:
            tar.extractall(tmp, filter='data')
        offer = {r['id']: r for r in sql_rows(Path(tmp) / 'quest_offer_reward.sql', 'quest_offer_reward')}
        request = {r['id']: r for r in sql_rows(Path(tmp) / 'quest_request_items.sql', 'quest_request_items')}
    with tempfile.TemporaryDirectory() as tmp, tarfile.open(world_archive) as tar:
        tar.extract('quest_template.sql', tmp, filter='data')
        template = {r['id']: r for r in sql_rows(Path(tmp) / 'quest_template.sql', 'quest_template')}
    return template, request, offer


def patch(catalog: Path, template, request, offer):
    quests = read_pack(catalog / 'quests.pack')
    counts = dict.fromkeys(('details', 'objectivesText', 'progressText', 'rewardText'), 0)
    changed = False
    for qid, q in quests.items():
        t = template.get(int(qid))
        if t is None:
            continue
        texts = {'details': bounded(t.get('questdescription')), 'objectivesText': bounded(t.get('logdescription')),
                 'progressText': bounded((request.get(int(qid)) or {}).get('completiontext')),
                 'rewardText': bounded((offer.get(int(qid)) or {}).get('rewardtext'))}
        for key, value in texts.items():
            if value:
                counts[key] += 1
                if q.get(key) != value:
                    q[key] = value
                    changed = True
            elif key in q:
                del q[key]
                changed = True
    if changed:
        write_pack(catalog / 'quests.pack', quests)
        refresh_manifest(catalog)
    return counts


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--catalog', type=Path, default=HERE.parent.parent / 'assets/local_realm/catalog')
    parser.add_argument('--world-archive', type=Path, default=HERE / 'world_source_sql.tar.gz')
    args = parser.parse_args()
    print(patch(args.catalog, *tables(args.world_archive)))


if __name__ == '__main__':
    main()
