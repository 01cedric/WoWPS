#!/usr/bin/env python3
"""Build compact merchant tables from the pinned world database; no SQL runtime.

The item_template input is already preserved in world_source_sql.tar.gz.
npc_vendor and conditions are preserved in vendor_source_sql.tar.gz. Scripted
vendor conditions are not converted into unrestricted gold offers. Item
reputation gates are retained as explicit runtime requirements, and since 4.963
an ExtendedCost offer keeps its ItemExtendedCost.dbc id (honor, arena points,
turn-in items, personal arena rating), which the realm resolves against the
player's own client table; every remaining omission is recorded in the report.
"""
from __future__ import annotations

import argparse
import collections
import hashlib
import json
from pathlib import Path

from import_azerothcore import PINNED_COMMIT, REPOSITORY, sql_rows


def compile_vendor_catalog(source: Path, output: Path, report_path: Path):
    tables = ("npc_vendor", "item_template", "conditions")
    hashes = {name: hashlib.sha256((source / f"{name}.sql").read_bytes()).hexdigest()
              for name in tables}
    rows = list(sql_rows(source / "npc_vendor.sql", "npc_vendor"))
    items = {row["entry"]: row for row in sql_rows(source / "item_template.sql", "item_template")}
    # CONDITION_SOURCE_TYPE_NPC_VENDOR is 23 in this pinned core. References
    # and ElseGroup branches are conservatively retained as a purchase gate.
    # 4.964 ConditionMgr::GetConditionsForNpcVendorEvent(creature entry, item):
    # the rows are kept and evaluated per player like the gossip conditions.
    conditions = collections.defaultdict(list)
    for r in sql_rows(source / "conditions.sql", "conditions"):
        if r["sourcetypeorreferenceid"] == 23 and r["conditiontarget"] == 0:
            conditions[(r["sourcegroup"], r["sourceentry"])].append(r)
    by_vendor = collections.defaultdict(list)
    for row in rows:
        by_vendor[row["entry"]].append(row)

    def expand(entry, chain=()):
        if entry in chain or len(chain) >= 16:
            raise ValueError(f"Cyclic or excessive npc_vendor reference: {chain}/{entry}")
        for row in sorted(by_vendor[entry], key=lambda r: (r["slot"], r["item"], r["extendedcost"])):
            if row["item"] < 0:
                if -row["item"] not in by_vendor:
                    raise ValueError(f"Missing npc_vendor reference: {row}")
                yield from expand(-row["item"], chain + (entry,))
            else:
                yield row

    offers, prices, excluded = [], {}, []
    for entry in sorted(by_vendor):
        seen = set()
        for row in expand(entry):
            item_id = row["item"]
            item = items.get(item_id)
            reason = None
            if not item:
                reason = "missing item_template"
            elif row["maxcount"] and not row["incrtime"]:
                reason = "limited stock has invalid restock interval"
            if reason:
                excluded.append({"entry": entry, "item": item_id,
                                 "extendedCost": row["extendedcost"], "reason": reason})
                continue
            if item_id in seen:
                # The runtime keys an offer by (NPC, item); a second row of the
                # same item under another ExtendedCost keeps the first slot.
                excluded.append({"entry": entry, "item": item_id,
                                 "extendedCost": row["extendedcost"],
                                 "reason": "same item already offered under another extended cost"})
                continue
            seen.add(item_id)
            # 4.963 WorldSession::SendListInventory hides a bind-on-pickup item
            # no class of the player's may use and an item of the other team
            # (ITEM_FLAG2_FACTION_HORDE 1 / _ALLIANCE 2); VendorItem::IsGoldRequired
            # charges BuyPrice beside an ExtendedCost only with
            # ITEM_FLAG2_DONT_IGNORE_BUY_PRICE (4).
            allowable = item["allowableclass"] & 0xFFFFFFFF
            class_mask = allowable if item["bonding"] == 1 and (allowable & 0x5FF) != 0x5FF else 0
            flags = item["flagsextra"] & 7
            offers.append((entry, item_id, row["maxcount"], row["incrtime"],
                           item["requiredreputationfaction"],
                           item["requiredreputationrank"] if item["requiredreputationfaction"] else 0,
                           row["extendedcost"], class_mask, flags))
            prices[item_id] = (item_id, max(0, item["buyprice"]), max(1, item["buycount"]),
                               max(0, item["sellprice"]))

    supported = {1, 2, 3, 5, 6, 7, 8, 9, 12, 14, 15, 16, 20, 25, 27, 28, 47}
    condition_rows = []
    for key in sorted({(row[0], row[1]) for row in offers}):
        for r in conditions.get(key, ()):
            if r["conditiontypeorreference"] not in supported or not 0 <= r["elsegroup"] < 256:
                raise ValueError(f"Unsupported npc_vendor condition: {r}")
            condition_rows.append((key[0], key[1], r["conditiontypeorreference"], r["elsegroup"],
                                   1 if r["negativecondition"] else 0, r["conditionvalue1"],
                                   r["conditionvalue2"], r["conditionvalue3"]))
    output.mkdir(parents=True, exist_ok=True)
    note = (f"// Generated by tools/local_realm/import_vendor_catalog.py\n"
            f"// AzerothCore {PINNED_COMMIT}; GPL-2.0, see assets/local_realm/NOTICE.txt.\n")
    (output / "local_vendor_stock_generated.inc").write_text(
        note + "".join("{%du,%du,%du,%du,%du,%du,%du,%du,%du},\n" % row for row in offers))
    (output / "local_vendor_conditions_generated.inc").write_text(
        note + "".join("{%du,%du,%du,%du,%d,%du,%du,%du},\n" % row for row in condition_rows))
    (output / "local_vendor_prices_generated.inc").write_text(
        note + "".join("{%du,%du,%du,%du},\n" % prices[key] for key in sorted(prices)))
    report = {
        "sourceCommit": PINNED_COMMIT, "repository": REPOSITORY,
        "sourceHashes": hashes, "sourceRows": len(rows),
        "sourceVendors": len(by_vendor), "runtimeOffers": len(offers),
        "runtimeVendors": len({row[0] for row in offers}), "runtimePriceRows": len(prices),
        "maximumVendorOffers": max(collections.Counter(row[0] for row in offers).values()),
        "runtimeExtendedCostOffers": sum(1 for row in offers if row[6]),
        "runtimeConditionRows": len(condition_rows),
        "runtimeConditionalOffers": len({(row[0], row[1]) for row in condition_rows}),
        "runtimeExtendedCosts": len({row[6] for row in offers if row[6]}),
        "runtimeStaticBytes": len(offers) * 36 + len(prices) * 16 + len(condition_rows) * 24,
        "excludedReasons": dict(collections.Counter(row["reason"] for row in excluded)),
        "excludedOffers": excluded,
        "limits": [
            "Base SQL snapshot only, no subsequent update scripts.",
            "Required item reputation is retained and enforced by the local realm.",
            "npc_vendor conditions are evaluated per player with the gossip condition types (else groups OR, rows AND).",
            "Extended-cost offers keep their ItemExtendedCost id; the realm hides one the client table lacks.",
            "A second row of an item under another ExtendedCost keeps only the first slot.",
            "Refundable purchases (ITEM_FLAG_ITEM_PURCHASE_RECORD) refund within two hours of played time (4.965).",
            "Base BuyPrice and BuyCount retained; Friendly/Honored/Revered/Exalted discounts are applied at runtime.",
            "Limited stock is shared per NPC spawn during the current realm session; restart replenishes it.",
        ],
    }
    report_path.parent.mkdir(parents=True, exist_ok=True)
    report_path.write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps({k: v for k, v in report.items()
                      if k not in ("excludedOffers", "sourceHashes", "limits")}, indent=2))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sql-dir", type=Path, required=True)
    parser.add_argument("--output-dir", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    compile_vendor_catalog(args.sql_dir, args.output_dir, args.report)
