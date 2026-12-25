"""Real bounded subprocess ownership, not gameplay/hardware acceptance."""
import importlib.util
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import unittest
from unittest.mock import Mock, patch

spec = importlib.util.spec_from_file_location('process_runner', Path(__file__).with_name('release_process_runner.py'))
runner = importlib.util.module_from_spec(spec)
spec.loader.exec_module(runner)


class ProcessTests(unittest.TestCase):
    def run_command(self, source, *, timeout=5, args=()):
        with tempfile.TemporaryFile(mode='w+') as log:
            result = runner.run_suite([sys.executable, '-c', source, *args],
                cwd=Path(__file__).parent, env=dict(os.environ), stdout=log,
                stderr=subprocess.STDOUT, timeout=timeout)
            log.seek(0)
            return result.returncode, log.read()

    def test_success_and_nonzero_are_not_reclassified(self):
        self.assertEqual(self.run_command('print("PASS fixture")'), (0, 'PASS fixture\n'))
        self.assertEqual(self.run_command('raise SystemExit(77)')[0], 77)
        self.assertEqual(self.run_command('raise SystemExit(3)')[0], 3)

    def test_timeout_is_not_success(self):
        with self.assertRaises(subprocess.TimeoutExpired):
            self.run_command('import time;time.sleep(30)', timeout=.15)

    @unittest.skipUnless(os.name == 'posix', 'POSIX owned process group')
    def test_timeout_kills_term_ignoring_child_after_parent_exits(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            child = ('import pathlib,signal,sys,time;'
                     'signal.signal(signal.SIGTERM,signal.SIG_IGN);'
                     'p=pathlib.Path(sys.argv[1]);'
                     '(p/"ready").write_text("ready");'
                     'time.sleep(2.5);(p/"escaped").write_text("BAD")')
            parent = ('import pathlib,subprocess,sys,time;'
                      'subprocess.Popen([sys.executable,"-c",sys.argv[2],sys.argv[1]]);'
                      'p=pathlib.Path(sys.argv[1]);'
                      '\nwhile not (p/"ready").exists():time.sleep(.01)'
                      '\ntime.sleep(30)')
            with self.assertRaises(subprocess.TimeoutExpired):
                self.run_command(parent, timeout=1.5, args=(directory, child))
            self.assertTrue((root/'ready').exists(), 'child really ran before timeout')
            time.sleep(1.5)
            self.assertFalse((root/'escaped').exists(), 'no surviving compile/test child')

    def test_keyboard_interrupt_reaps_owned_process(self):
        real_wait = runner.subprocess.Popen.wait
        first = True
        seen = []
        def interrupted_wait(process, *args, **kwargs):
            nonlocal first
            seen.append(process)
            if first:
                first = False
                raise KeyboardInterrupt
            return real_wait(process, *args, **kwargs)
        with patch.object(runner.subprocess.Popen, 'wait', interrupted_wait):
            with self.assertRaises(KeyboardInterrupt):
                self.run_command('import time;time.sleep(30)')
        self.assertTrue(seen)
        self.assertIsNotNone(seen[0].returncode)

    def test_nonposix_fallback_does_not_claim_a_process_tree(self):
        process = Mock()
        process.poll.return_value = None
        with patch.object(runner.os, 'name', 'nt'):
            runner._signal_owned_process(process)
            runner._signal_owned_process(process, force=True)
        process.terminate.assert_called_once_with()
        process.kill.assert_called_once_with()


if __name__ == '__main__':
    unittest.main()
