#!/usr/bin/env python3
"""Real flock, mocked tools: no duplicate project/cache/header writers."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import time
import unittest

ROOT = Path(__file__).resolve().parents[2]
WRAPPER = ROOT / 'tools/ps4/build_release.sh'

@unittest.skipUnless(os.name == 'posix' and shutil.which('flock'), 'requires POSIX flock')
class BuildLockTests(unittest.TestCase):
    def setUp(self):
        # The wrapper intentionally permits only dedicated project-child caches.
        self.temp = tempfile.TemporaryDirectory(prefix='build-lock-test-', dir=ROOT)
        self.addCleanup(self.temp.cleanup)
        self.dir = Path(self.temp.name)
        self.project = self.dir / 'project'
        self.wrapper = self.project / 'tools/ps4/build_release.sh'
        self.wrapper.parent.mkdir(parents=True)
        self.wrapper.write_text(WRAPPER.read_text())
        (self.project / 'BUILD_VERSION').write_text('04.60\n')
        self.bin = self.dir / 'bin'; self.bin.mkdir()
        self.cache = self.project / 'cache'
        self.trace = self.dir / 'trace'
        self.entered = self.dir / 'entered'
        self.release = self.dir / 'release'
        self.env = dict(os.environ, OO_PS4_TOOLCHAIN=str(self.dir),
                        LOCK_TRACE=str(self.trace), LOCK_ENTERED=str(self.entered), LOCK_RELEASE=str(self.release))
        self.env['PATH'] = str(self.bin) + os.pathsep + os.environ['PATH']
        self.tool('cmake', '''#!/bin/bash
printf 'cmake %s\n' "$1" >> "$LOCK_TRACE"
if [ "$1" = -S ]; then
  touch "$LOCK_ENTERED"
  until [ -e "$LOCK_RELEASE" ]; do sleep .02; done
  exit "${LOCK_FAKE_CONFIG_EXIT:-0}"
fi
exit "${LOCK_FAKE_BUILD_EXIT:-0}"
''')
        self.tool('ninja', '#!/bin/bash\nexit 0\n')
        self.tool('bash', '#!/bin/bash\nprintf "package\\n" >> "$LOCK_TRACE"\nexit "${LOCK_FAKE_PACKAGE_EXIT:-0}"\n')

    def tool(self, name, content):
        path = self.bin / name; path.write_text(content); path.chmod(0o755)

    def command(self, cache=None):
        return ['/bin/bash', str(self.wrapper), str(cache or self.cache)]

    def test_concurrent_retry_and_released_lock(self):
        first = subprocess.Popen(self.command(), env=self.env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        try:
            deadline = time.monotonic() + 5
            while not self.entered.exists() and time.monotonic() < deadline:
                time.sleep(.02)
            self.assertTrue(self.entered.exists())
            second = subprocess.run(self.command(self.cache / '..' / 'cache'), env=self.env, capture_output=True, text=True, timeout=5)
            self.assertEqual(second.returncode, 75, second.stderr)
            self.assertIn('already running', second.stderr)
            other_cache = subprocess.run(self.command(self.project / 'another-cache'), env=self.env,
                                         capture_output=True, text=True, timeout=5)
            self.assertEqual(other_cache.returncode, 75, other_cache.stderr)
            self.assertEqual(self.trace.read_text().splitlines(), ['cmake -S'])
            self.release.touch()
            _, error = first.communicate(timeout=5)
            self.assertEqual(first.returncode, 0, error)
            third = subprocess.run(self.command(), env=self.env, capture_output=True, text=True, timeout=5)
            self.assertEqual(third.returncode, 0, third.stderr)
            self.assertEqual(self.trace.read_text().splitlines(), ['cmake -S', 'cmake --build', 'package'] * 2)
        finally:
            self.release.touch()
            if first.poll() is None:
                first.terminate(); first.communicate(timeout=5)

    def test_build_failure_does_not_package(self):
        self.release.touch(); self.env['LOCK_FAKE_BUILD_EXIT'] = '9'
        result = subprocess.run(self.command(), env=self.env, capture_output=True, text=True, timeout=5)
        self.assertEqual(result.returncode, 9)
        self.assertNotIn('package', self.trace.read_text())

    def test_configure_and_package_errors_propagate(self):
        self.release.touch(); self.env['LOCK_FAKE_CONFIG_EXIT'] = '8'
        result = subprocess.run(self.command(), env=self.env, capture_output=True, text=True, timeout=5)
        self.assertEqual(result.returncode, 8)
        self.assertEqual(self.trace.read_text().splitlines(), ['cmake -S'])
        self.env['LOCK_FAKE_CONFIG_EXIT'] = '0'; self.env['LOCK_FAKE_PACKAGE_EXIT'] = '11'
        result = subprocess.run(self.command(), env=self.env, capture_output=True, text=True, timeout=5)
        self.assertEqual(result.returncode, 11)
        self.assertEqual(self.trace.read_text().splitlines(), ['cmake -S', 'cmake -S', 'cmake --build', 'package'])

    def test_root_and_external_cache_rejected(self):
        for cache in (self.project, self.project.parent):
            result = subprocess.run(self.command(cache), env=self.env, capture_output=True, text=True, timeout=5)
            self.assertEqual(result.returncode, 2)
            self.assertFalse(self.trace.exists())

if __name__ == '__main__':
    if os.name != 'posix' or not shutil.which('flock'):
        print('SKIP PS4 build lock: requires POSIX flock')
        raise SystemExit(77)
    unittest.main()
