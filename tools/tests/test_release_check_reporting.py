#!/usr/bin/env python3
"""The report must describe only this run, without corrupting full-run evidence."""
import contextlib
import importlib.util
import io
import json
import subprocess
from pathlib import Path
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location('release_harness', Path(__file__).with_name('run_release_checks.py'))
harness = importlib.util.module_from_spec(spec)
spec.loader.exec_module(harness)

class ReportingTests(unittest.TestCase):
    def test_arena_integration_suites_are_in_default_release_gate(self):
        expected = {
            'arena_teams', 'arena_team_ui', 'arena_rating', 'arena_pool',
            'arena_result_director', 'arena_result_host', 'arena_pool_lan',
            'arathi_basin_rules', 'arathi_basin_snapshot', 'arathi_basin_host',
            'arathi_basin_graveyard_policy',
            'arathi_basin_guide_layout',
            'arathi_basin_rewards',
            'arathi_basin_lan', 'wsg_aura', 'wsg_capacity', 'wsg_installer',
            'wsg_interrupt', 'wsg_objectives', 'wsg_phase',
            'wsg_snapshot_guards', 'wsg_spell_import',
        }
        self.assertTrue(expected <= harness.SUITES.keys())
        for name in expected:
            self.assertTrue((Path(__file__).resolve().parents[2] / harness.SUITES[name]).is_file())

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        (self.root / 'BUILD_VERSION').write_text('04.60\n')
        self.out = self.root / 'results'
        self.suites = {'first': 'tools/tests/first.py', 'second': 'tools/tests/second.py'}

    def run_harness(self, *suites, codes=(0, 0), output='PASS fixture\n', interrupted=False, timed_out=False):
        returns = iter(codes)
        self.timeouts = []
        def fake_run(command, **kwargs):
            self.timeouts.append(kwargs['timeout'])
            if interrupted:
                raise KeyboardInterrupt
            if timed_out:
                raise subprocess.TimeoutExpired(command, kwargs['timeout'])
            kwargs['stdout'].write(output)
            return SimpleNamespace(returncode=next(returns))
        with patch.object(harness, '__file__', str(self.root / 'tools/tests/run_release_checks.py')), \
             patch.object(harness, 'SUITES', self.suites), \
             patch.object(harness.sys, 'argv', ['runner', str(self.out), *suites]), \
             patch.object(harness, 'run_suite', fake_run), contextlib.redirect_stdout(io.StringIO()):
            return harness.main()

    def report(self, selected=False):
        return json.loads((self.out / ('selected' if selected else '') / 'release-checks.json').read_text())

    def test_full_pass_and_selective_isolation(self):
        self.assertEqual(self.run_harness(), 0)
        before = (self.out / 'release-checks.json').read_bytes()
        first_log = (self.out / 'first.log').read_bytes()
        self.assertTrue(self.report()['passed'])
        self.assertEqual(self.run_harness('first', codes=(1,), output='FAIL fixture\n'), 1)
        self.assertEqual((self.out / 'release-checks.json').read_bytes(), before)
        self.assertEqual((self.out / 'first.log').read_bytes(), first_log)
        self.assertFalse(self.report(True)['passed'])
        self.assertEqual(self.report(True)['requested_suites'], ['first'])

    def test_skipped_is_not_success(self):
        self.assertEqual(self.run_harness(codes=(0, 77)), 77)
        self.assertTrue(self.report()['complete'])
        self.assertFalse(self.report()['passed'])

    def test_failed_toolchain_stops_without_certifying_remaining_suites(self):
        self.suites = {'sanitizer_toolchain': 'tools/tests/first.py',
                       'second': 'tools/tests/second.py'}
        self.assertEqual(self.run_harness(codes=(1,)), 1)
        report = self.report()
        self.assertFalse(report['complete'])
        self.assertFalse(report['passed'])
        self.assertEqual(len(report['results']), 1)
        self.assertEqual(len(self.timeouts), 1)

    def test_sanitizer_message_overrides_zero_exit(self):
        self.assertEqual(self.run_harness(output='runtime error: invalid memory\n'), 1)
        self.assertFalse(self.report()['passed'])

    def test_interruption_replaces_stale_success(self):
        self.assertEqual(self.run_harness(), 0)
        with self.assertRaises(KeyboardInterrupt):
            self.run_harness(interrupted=True)
        self.assertFalse(self.report()['complete'])
        self.assertFalse(self.report()['passed'])
        self.assertEqual(self.report()['results'], [])

    def test_duplicates_run_only_once(self):
        self.assertEqual(self.run_harness('first', 'first', codes=(0,)), 0)
        self.assertEqual(len(self.report(True)['results']), 1)

    def test_timeout_remains_failure_in_complete_report(self):
        self.assertEqual(self.run_harness(timed_out=True), 1)
        self.assertTrue(self.report()['complete'])
        self.assertFalse(self.report()['passed'])
        self.assertEqual(self.report()['timeout_seconds'], 900)
        self.assertTrue(all(x['status']=='failed' and x['exit']==98 for x in self.report()['results']))
        self.assertEqual(self.timeouts, [900, 900])

    def test_explicit_timeout_and_invalid_budget(self):
        self.assertEqual(self.run_harness('--timeout-seconds', '300'), 0)
        self.assertEqual(self.report()['timeout_seconds'], 300)
        self.assertEqual(self.timeouts, [300, 300])
        before = (self.out/'release-checks.json').read_bytes()
        for invalid in ('0', '-1', '3601'):
            with contextlib.redirect_stderr(io.StringIO()):
                with self.assertRaises(SystemExit) as error:
                    self.run_harness('--timeout-seconds', invalid)
            self.assertEqual(error.exception.code, 2)
            self.assertEqual((self.out/'release-checks.json').read_bytes(), before)

if __name__ == '__main__':
    unittest.main()
