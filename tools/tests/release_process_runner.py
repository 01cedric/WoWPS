"""Bounded release-test process ownership; POSIX children share one session."""
from __future__ import annotations
import os
import signal
import subprocess


def _signal_owned_process(process, *, force=False):
    try:
        if os.name == 'posix':
            os.killpg(process.pid, signal.SIGKILL if force else signal.SIGTERM)
        elif process.poll() is None:
            process.kill() if force else process.terminate()
    except ProcessLookupError:
        pass


def run_suite(command, *, cwd, env, stdout, stderr, timeout):
    """Do not start the next compile with a timed-out suite's children alive.

    POSIX (the WSL release host) owns a fresh process group. Non-POSIX fallback
    owns the immediate process only, not an asserted Windows tree guarantee.
    """
    with subprocess.Popen(command, cwd=cwd, env=env, stdout=stdout, stderr=stderr,
                          start_new_session=os.name == 'posix') as process:
        try:
            code = process.wait(timeout=timeout)
        except BaseException:
            _signal_owned_process(process)
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                pass
            finally:
                # The shell may exit before a TERM-ignoring compiler/test child.
                # Sweep the owned group even if the immediate process is done.
                _signal_owned_process(process, force=True)
                process.wait()
            raise
    return subprocess.CompletedProcess(command, code)
