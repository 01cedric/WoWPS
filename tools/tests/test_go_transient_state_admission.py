"""Admit only the full-GUID transient SELF paths verified by the native runner."""
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'local_realm'))
import generate_npc_spell_profiles as profiles


class TransientStateAdmission(unittest.TestCase):
    def row(self, action, value, **changes):
        row = dict(id=0, link=0, event_type=profiles.EV_GOSSIP_HELLO,
                   event_chance=100, event_flags=0, event_phase_mask=0,
                   action_type=action, target_type=profiles.TG_SELF,
                   target_x=0., target_y=0., target_z=0., target_o=0.)
        row.update({f'event_param{i}': 0 for i in range(1, 7)})
        row.update({f'action_param{i}': 0 for i in range(1, 7)})
        row.update({f'target_param{i}': 0 for i in range(1, 5)})
        row['action_param1'] = value
        row.update(changes)
        return row

    def context(self, **changes):
        context = dict(go_world=True, go_transient=True, go_entry=123,
                       go_types={123: 2}, go_conditions={}, row_conditions={})
        context.update(changes)
        return context

    def test_world_transient_flags(self):
        for action in (profiles.AC_SET_GO_FLAG, profiles.AC_ADD_GO_FLAG,
                       profiles.AC_REMOVE_GO_FLAG):
            with self.subTest(action=action):
                row = self.row(action, 0x10)
                self.assertIsNone(profiles.go_row_blocker(row, 123, self.context()))
                # 4.1272 an open-world object's flags on itself are kept even without the transient path
                # (worldObjectFlags); flags aimed at another object still need it.
                self.assertIsNone(profiles.go_row_blocker(row, 123, self.context(go_transient=False)))
                self.assertIsNotNone(profiles.go_row_blocker(self.row(action, 0x10, target_type=profiles.TG_GAMEOBJECT_GUID, target_param1=1), 123, self.context(go_transient=False)))
                self.assertIsNotNone(profiles.go_row_blocker(self.row(action, 0x10, action_param2=1), 123, self.context()))
                self.assertIsNotNone(profiles.go_row_blocker(self.row(action, 0x10, target_type=profiles.TG_GAMEOBJECT_GUID, target_param1=1), 123, self.context()))

    def test_world_transient_go_states(self):
        for state in (0, 1, 2):
            self.assertIsNone(profiles.go_row_blocker(self.row(profiles.AC_GO_SET_GO_STATE, state), 123, self.context()))
        self.assertIsNotNone(profiles.go_row_blocker(self.row(profiles.AC_GO_SET_GO_STATE, 3), 123, self.context()))
        self.assertIsNotNone(profiles.go_row_blocker(self.row(profiles.AC_GO_SET_GO_STATE, 1), 123, self.context(go_transient=False)))
        self.assertIsNotNone(profiles.go_row_blocker(self.row(profiles.AC_ACTIVATE_GOBJECT, 0), 123, self.context()))

    def test_timed_list_preserves_transient_self_scope(self):
        rows = [self.row(profiles.AC_ADD_GO_FLAG, 0x10, event_type=profiles.EV_UPDATE),
                self.row(profiles.AC_GO_SET_GO_STATE, 2, id=1, event_type=profiles.EV_UPDATE)]
        caller = self.row(profiles.AC_TIMED_LIST, 100)
        context = self.context(lists={100: rows}, go_lists=set())
        self.assertIsNone(profiles.go_row_blocker(caller, 123, context))
        self.assertEqual(context['go_lists'], {100})
        static = self.context(go_transient=False, lists={100: rows}, go_lists=set())
        self.assertIsNotNone(profiles.go_row_blocker(caller, 123, static))
        self.assertEqual(static['go_lists'], set())
        foreign = dict(rows[0], target_type=profiles.TG_GAMEOBJECT_GUID, target_param1=1)
        rejected = self.context(lists={100: [foreign]}, go_lists=set())
        self.assertIsNotNone(profiles.go_row_blocker(caller, 123, rejected))
        self.assertEqual(rejected['go_lists'], set())

    def test_summoned_world_profile_is_emitted(self):
        rows = [dict(self.row(profiles.AC_ADD_GO_FLAG, 0x10),
                     source_type=1, entryorguid=123),
                dict(self.row(profiles.AC_GO_SET_GO_STATE, 2, id=1),
                     source_type=1, entryorguid=123)]
        tables = dict(gameobject_template=[dict(entry=123, name='Questgiver')],
                      smart_scripts=rows, conditions=[])
        context = self.context(go_entry=999, go_lists=set(), lists={})
        original_blocker = profiles.go_row_blocker

        def check_owner(row, owner, admission_context, **kwargs):
            self.assertEqual(admission_context['go_entry'], 123)
            return original_blocker(row, owner, admission_context, **kwargs)

        with patch.object(profiles, 'go_row_blocker', side_effect=check_owner):
            installed, lists, refused = profiles.go_profiles(
                tables, context, {}, {}, {},
                summon_parents=[dict(action=profiles.AC_SUMMON_GO, entry=456,
                                     a=[123, 0, 0, 0, 0, 0])],
                spawned_maps={456: {0}})
        self.assertEqual(refused, {})
        self.assertEqual(lists, [])
        self.assertEqual([(r['owner'], r['action'], r['a'][0]) for r in installed],
                         [(123, profiles.AC_ADD_GO_FLAG, 0x10),
                          (123, profiles.AC_GO_SET_GO_STATE, 2)])
        self.assertFalse(context['go_transient'])
        self.assertFalse(context['go_world'])
        static_context = self.context(go_lists=set(), lists={})
        static_rows, static_lists, static_refused = profiles.go_profiles(
            tables, static_context, {}, {}, {},
            wobjects={789: dict(entry=123, mapId=0)})
        self.assertEqual(static_rows, [])
        self.assertEqual(static_lists, [])
        self.assertIn(123, static_refused)

    def test_refused_owner_rolls_back_summon_group_admission(self):
        rows = [dict(self.row(profiles.AC_ADD_GO_FLAG, 0x10, id=i),
                     source_type=1, entryorguid=123) for i in range(2)]
        tables = dict(gameobject_template=[dict(entry=123, name='Questgiver')],
                      smart_scripts=rows, conditions=[])

        def admit_then_refuse(row, owner, context, **kwargs):
            if row['id'] == 0:
                context['used_go_groups'].add((123, 1))
                return None
            return 'unsupported action'

        for dynamic in (False, True):
            with self.subTest(dynamic=dynamic):
                context = self.context(go_lists=set(), lists={},
                                       used_go_groups={(999, 2)})
                scope = (dict(summon_parents=[dict(action=profiles.AC_SUMMON_GO,
                              entry=456, a=[123, 0, 0, 0, 0, 0])],
                              spawned_maps={456: {0}}) if dynamic else
                         dict(wobjects={789: dict(entry=123, mapId=0)}))
                with patch.object(profiles, 'go_row_blocker', side_effect=admit_then_refuse):
                    installed, lists, refused = profiles.go_profiles(
                        tables, context, {}, {}, {}, **scope)
                self.assertEqual(installed, [])
                self.assertEqual(lists, [])
                self.assertIn(123, refused)
                self.assertEqual(context['used_go_groups'], {(999, 2)})

    def test_authored_group_uses_summoned_owner_and_rolls_back(self):
        group_row = dict(self.row(profiles.AC_SUMMON_CREATURE_GROUP, 1),
                         source_type=1, entryorguid=123)
        invalid_row = dict(self.row(profiles.AC_ADD_GO_FLAG, 0x10, id=1,
                                   action_param2=1), source_type=1, entryorguid=123)
        member = dict(summonertype=1, entry=456, summontype=1, summontime=1000,
                      position_x=1., position_y=2., position_z=3., orientation=0.)
        for refused_owner in (False, True):
            with self.subTest(refused_owner=refused_owner):
                context = self.context(go_entry=999, go_lists=set(), lists={},
                    used_go_groups={(999, 2)}, summon_groups={(123, 1): [member]})
                tables = dict(gameobject_template=[dict(entry=123, name='Questgiver')],
                    smart_scripts=[group_row] + ([invalid_row] if refused_owner else []),
                    conditions=[])
                with patch.object(profiles, 'SUMMONABLE', {456}):
                    installed, lists, refused = profiles.go_profiles(
                        tables, context, {}, {}, {},
                        summon_parents=[dict(action=profiles.AC_SUMMON_GO,
                            entry=789, a=[123, 0, 0, 0, 0, 0])],
                        spawned_maps={789: {0}})
                self.assertEqual(lists, [])
                if refused_owner:
                    self.assertEqual(installed, [])
                    self.assertIn(123, refused)
                    self.assertEqual(context['used_go_groups'], {(999, 2)})
                else:
                    self.assertEqual(refused, {})
                    self.assertEqual(len(installed), 1)
                    self.assertEqual(installed[0]['action'], profiles.AC_SUMMON_CREATURE_GROUP)
                    self.assertEqual(context['used_go_groups'], {(999, 2), (123, 1)})


if __name__ == '__main__':
    unittest.main()
