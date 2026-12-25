#!/usr/bin/env python3
"""2.99 C++ boss scripts as SmartAI rows (tools/local_realm/translate_boss_scripts.py)."""
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/local_realm"))
import translate_boss_scripts as tbs  # noqa: E402
import patch_instance_scripts as pis  # noqa: E402

CONSTS = {"SPELL_A": 100, "SPELL_B": 200, "SPELL_C": 300, "EVENT_A": 1, "EVENT_B": 2, "SAY_AGGRO": 0, "SAY_SLAY": 1, "SAY_DEATH": 2}


def translate(body, name="boss_test"):
    return tbs.rows_of(99, tbs.translate(name, pis.strip_comments(body), CONSTS))


def key(rows):
    return [(r["id"], r["event_type"], [r["event_param%d" % i] for i in range(1, 5)], r["event_flags"], r["link"],
             r["action_type"], r["action_param1"], r["action_param2"], r["target_type"], r["target_param1"], r["target_param2"]) for r in rows]


class TranslationTests(unittest.TestCase):
    def test_event_map(self):
        rows = translate("""
            boss_test(Creature* creature) : BossAI(creature, 0) { }
            void JustEngagedWith(Unit* /*who*/) override
            {
                _JustEngagedWith();
                Talk(SAY_AGGRO);
                events.ScheduleEvent(EVENT_A, 20s);
                events.ScheduleEvent(EVENT_B, 6s, 11s);
            }
            void UpdateAI(uint32 diff) override
            {
                if (!UpdateVictim())
                    return;
                events.Update(diff);
                if (me->HasUnitState(UNIT_STATE_CASTING))
                    return;
                while (uint32 eventId = events.ExecuteEvent())
                {
                    switch (eventId)
                    {
                        case EVENT_A:
                            DoCastVictim(SPELL_A);
                            events.ScheduleEvent(EVENT_A, 60s);
                            break;
                        case EVENT_B:
                            if (Unit* target = SelectTarget(SelectTargetMethod::Random, 0, 30.0f, true))
                                DoCast(target, SPELL_B, true);
                            Talk(SAY_SLAY);
                            events.Repeat(15s, 20s);
                            break;
                        default:
                            break;
                    }
                }
                DoMeleeAttackIfReady();
            }""")
        self.assertEqual(key(rows), [
            (0, tbs.EV_AGGRO, [0, 0, 0, 0], 0, 0, tbs.AC_TALK, 0, 0, tbs.TG_SELF, 0, 0),
            (1, tbs.EV_UPDATE_IC, [20000, 20000, 60000, 60000], 0, 0, tbs.AC_CAST, 100, 0, tbs.TG_VICTIM, 0, 0),
            # Two actions of one event: the timer on the first, the second linked.
            (2, tbs.EV_UPDATE_IC, [6000, 11000, 15000, 20000], 0, 3, tbs.AC_CAST, 200, tbs.CAST_TRIGGERED, tbs.TG_RANDOM, 30, 1),
            (3, tbs.EV_LINK, [0, 0, 0, 0], 0, 0, tbs.AC_TALK, 1, 0, tbs.TG_SELF, 0, 0)])

    def test_manual_timers_and_kills(self):
        rows = translate("""
            boss_test(Creature* creature) : ScriptedAI(creature) { }
            void Reset() override { _painTimer = 4000; _shieldTimer = urand(8000, 9000); }
            void KilledUnit(Unit* victim) override { if (victim->IsPlayer()) Talk(SAY_SLAY); }
            void JustDied(Unit* /*killer*/) override { Talk(SAY_DEATH); }
            void UpdateAI(uint32 diff) override
            {
                if (!UpdateVictim())
                    return;
                if (_painTimer <= diff)
                {
                    DoCastRandomTarget(SPELL_A, 0, 100.0f);
                    _painTimer = 7000;
                }
                else _painTimer -= diff;
                if (_shieldTimer <= diff)
                {
                    DoCast(me, SPELL_B);
                    _shieldTimer = 25000;
                }
                else _shieldTimer -= diff;
                DoMeleeAttackIfReady();
            }
        private:
            uint32 _painTimer;
            uint32 _shieldTimer;""")
        self.assertEqual(key(rows), [
            (0, tbs.EV_DEATH, [0, 0, 0, 0], 0, 0, tbs.AC_TALK, 2, 0, tbs.TG_SELF, 0, 0),
            (1, tbs.EV_KILL, [0, 0, 1, 0], 0, 0, tbs.AC_TALK, 1, 0, tbs.TG_SELF, 0, 0),
            (2, tbs.EV_UPDATE_IC, [4000, 4000, 7000, 7000], 0, 0, tbs.AC_CAST, 100, 0, tbs.TG_RANDOM, 100, 1),
            (3, tbs.EV_UPDATE_IC, [8000, 9000, 25000, 25000], 0, 0, tbs.AC_CAST, 200, 0, tbs.TG_SELF, 0, 0)])

    def test_scheduler_and_health_checks(self):
        rows = translate("""
            explicit boss_test(Creature* creature) : BossAI(creature, 0) { }
            void Reset() override
            {
                _Reset();
                ScheduleHealthCheckEvent({90, 50}, [&] {
                    Talk(SAY_AGGRO);
                    DoCastSelf(SPELL_C);
                });
            }
            void JustEngagedWith(Unit* /*who*/) override
            {
                _JustEngagedWith();
                scheduler.Schedule(2s, [this](TaskContext context)
                {
                    DoCastAOE(SPELL_A);
                    context.Repeat(10s, 15s);
                }).Schedule(8s, [this](TaskContext)
                {
                    DoCastVictim(SPELL_B);
                });
            }""")
        # Health checks: each action its own row (deterministic), once each.
        self.assertEqual(key(rows), [
            (0, tbs.EV_HEALTH_PCT, [0, 90, 0, 0], 1, 0, tbs.AC_TALK, 0, 0, tbs.TG_SELF, 0, 0),
            (1, tbs.EV_HEALTH_PCT, [0, 90, 0, 0], 1, 0, tbs.AC_CAST, 300, 0, tbs.TG_SELF, 0, 0),
            (2, tbs.EV_HEALTH_PCT, [0, 50, 0, 0], 1, 0, tbs.AC_TALK, 0, 0, tbs.TG_SELF, 0, 0),
            (3, tbs.EV_HEALTH_PCT, [0, 50, 0, 0], 1, 0, tbs.AC_CAST, 300, 0, tbs.TG_SELF, 0, 0),
            (4, tbs.EV_UPDATE_IC, [2000, 2000, 10000, 15000], 0, 0, tbs.AC_CAST, 100, 0, tbs.TG_SELF, 0, 0),
            (5, tbs.EV_UPDATE_IC, [8000, 8000, 0, 0], 0, 0, tbs.AC_CAST, 200, 0, tbs.TG_VICTIM, 0, 0)])

    def test_instance_data(self):
        # 3.02: the instance pointer members, SetData in Reset (SMART_EVENT_RESET),
        # at engage and death, SetBossState as SET_INST_DATA type 1.
        consts = dict(CONSTS, TYPE_X=4, NOT_STARTED=0, IN_PROGRESS=1, DONE=3, DATA_BOSS=2)
        rows = tbs.rows_of(99, tbs.translate("boss_test", pis.strip_comments("""
            boss_test(Creature* creature) : ScriptedAI(creature) { pInstance = creature->GetInstanceScript(); }
            void Reset() override { _timer = 5000; if (pInstance) pInstance->SetData(TYPE_X, NOT_STARTED); }
            void JustEngagedWith(Unit* /*who*/) override { if (pInstance) pInstance->SetData(TYPE_X, IN_PROGRESS); }
            void JustDied(Unit* /*killer*/) override { pInstance->SetBossState(DATA_BOSS, DONE); Talk(SAY_DEATH); }
            void UpdateAI(uint32 diff) override
            {
                if (!UpdateVictim())
                    return;
                if (_timer <= diff) { DoCastVictim(SPELL_A); _timer = 8000; } else _timer -= diff;
                DoMeleeAttackIfReady();
            }
        private:
            InstanceScript* pInstance;
            uint32 _timer;"""), consts))
        self.assertEqual(key(rows), [
            (0, tbs.EV_RESET, [0, 0, 0, 0], 0, 0, tbs.AC_SET_INST_DATA, 4, 0, tbs.TG_SELF, 0, 0),
            (1, tbs.EV_AGGRO, [0, 0, 0, 0], 0, 0, tbs.AC_SET_INST_DATA, 4, 1, tbs.TG_SELF, 0, 0),
            (2, tbs.EV_DEATH, [0, 0, 0, 0], 0, 0, tbs.AC_SET_INST_DATA, 2, 3, tbs.TG_SELF, 0, 0),
            (3, tbs.EV_DEATH, [0, 0, 0, 0], 0, 0, tbs.AC_TALK, 2, 0, tbs.TG_SELF, 0, 0),
            (4, tbs.EV_UPDATE_IC, [5000, 5000, 8000, 8000], 0, 0, tbs.AC_CAST, 100, 0, tbs.TG_VICTIM, 0, 0)])
        self.assertEqual(rows[2]['action_param3'], 1)  # SetBossState

    def test_refusals(self):
        engage = """
            void JustEngagedWith(Unit*) override { _JustEngagedWith(); events.ScheduleEvent(EVENT_A, 5s); }
            void ExecuteEvent(uint32 eventId) override { switch (eventId) { case EVENT_A: %s break; } }"""
        cases = {
            "JustSummoned: s->GetMotionMaster()->Clear()": engage % "DoCastVictim(SPELL_A); events.Repeat(5s);" + " void JustSummoned(Creature* s) override { summons.Summon(s); s->GetMotionMaster()->Clear(); }",
            "member bool _intro": engage % "DoCastVictim(SPELL_A);" + " bool _intro;",
            "schedules another event": engage % "DoCastVictim(SPELL_A); events.ScheduleEvent(EVENT_B, 5s);",
            "target": engage % "if (Unit* t = SelectTarget(SelectTargetMethod::MinDistance, 0)) DoCast(t, SPELL_A);",
            "me->SummonCreature": engage % "me->SummonCreature(1, 0, 0, 0, 0);",
            "event EVENT_B never scheduled": engage % "DoCastVictim(SPELL_A);" + " void UpdateAI(uint32) override { while (uint32 eventId = events.ExecuteEvent()) { switch (eventId) { case EVENT_B: DoCastVictim(SPELL_B); break; } } }",
        }
        for reason, body in cases.items():
            with self.assertRaises(tbs.Refused, msg=reason) as caught:
                tbs.translate("boss_test", pis.strip_comments(body), CONSTS)
            self.assertIn(reason, str(caught.exception))

    def test_constructor_behavior_is_not_silently_dropped(self):
        body = """
            boss_test(Creature* creature) : BossAI(creature, 0) { Talk(SAY_AGGRO); }
            void JustEngagedWith(Unit* /*who*/) override
            {
                _JustEngagedWith();
                DoCastVictim(SPELL_A);
            }
        """
        with self.assertRaises(tbs.Refused, msg="constructor body") as caught:
            tbs.translate("boss_test", pis.strip_comments(body), CONSTS)
        self.assertEqual(str(caught.exception), "constructor body")

    def test_inject(self):
        tables = {"creature_template": [{"entry": 9196, "ainame": "", "scriptname": "boss_highlord_omokk"}, {"entry": 1, "ainame": "", "scriptname": "x"}],
                  "smart_scripts": [{"entryorguid": 9196, "source_type": 0, "id": 0}, {"entryorguid": 5, "source_type": 0, "id": 0}]}
        tbs.inject(tables)
        self.assertEqual((tables["creature_template"][0]["ainame"], tables["creature_template"][0]["scriptname"]), ("SmartAI", ""))
        self.assertEqual(tables["creature_template"][1]["scriptname"], "x")
        omokk = [r for r in tables["smart_scripts"] if r["entryorguid"] == 9196]
        self.assertEqual([r["comment"] for r in omokk], ["translated C++ boss script"] * 2)


class ShippedTranslationTests(unittest.TestCase):
    def test_shipped_rows_match_pinned_cpp_sources(self):
        data = json.loads(tbs.OUTPUT.read_text())
        files = pis.read_archive()
        structs = tbs.ai_structs(files)
        for entry, translated in data.items():
            with self.subTest(entry=entry, script=translated["script"]):
                path, struct, body = structs[translated["script"]]
                self.assertEqual(path, translated["file"])
                abilities = tbs.translate(struct, body, pis.file_constants(files, path))
                self.assertEqual(tbs.rows_of(int(entry), abilities), translated["rows"])

    def test_shipped(self):
        data = json.loads(tbs.OUTPUT.read_text())
        report = json.loads((ROOT / "tools/tests/fixtures/BOSS_SCRIPT_TRANSLATION_REPORT.json").read_text())
        self.assertEqual(len(data), report["translated"])
        self.assertEqual(len(data) + len(report["refused"]), report["bosses"])
        # Highlord Omokk (Lower Blackrock Spire): Frenzy and Knock Away on the victim.
        omokk = data["9196"]["rows"]
        self.assertEqual(key(omokk), [
            (0, tbs.EV_UPDATE_IC, [20000, 20000, 60000, 60000], 0, 0, tbs.AC_CAST, 8269, 0, tbs.TG_VICTIM, 0, 0),
            (1, tbs.EV_UPDATE_IC, [18000, 18000, 12000, 12000], 0, 0, tbs.AC_CAST, 10101, 0, tbs.TG_VICTIM, 0, 0)])
        self.assertIn("12118", data)  # Lucifron
        # 3.07: a hand-ported boss is never translated (Magmus, boss_magmus).
        self.assertNotIn("9938", data)
        self.assertEqual(report["refused"]["9938"], "hand-ported (creature_ports.json)")
        for entry, v in data.items():
            self.assertTrue(v["rows"] and all(r["entryorguid"] == int(entry) for r in v["rows"]))
            self.assertEqual([r["id"] for r in v["rows"]], list(range(len(v["rows"]))))


if __name__ == "__main__":
    unittest.main()
