#!/usr/bin/env python3
"""Reject ambiguous/missing Sound module selection before launching either probe."""
from pathlib import Path
import subprocess
import sys

script = Path(__file__).with_name('verify-rvc-sight-contention.py')
args = ['--workspace', '/invalid', '--rvc-probe', '/invalid',
        '--rvc-worker', '/invalid', '--rvc-library', '/invalid',
        '--rvc-model', '/invalid', '--rvc-fixture', '/invalid',
        '--sight-runtime', '/invalid']

def check(extra, expected):
    result = subprocess.run([sys.executable, str(script), *args, *extra],
                            capture_output=True, text=True, timeout=10)
    assert result.returncode == 2 and expected in result.stderr, result.stderr

check([], 'one of the arguments --sound-module --streaming-module is required')
check(['--sound-module', '/invalid', '--streaming-module', '/invalid'],
      'not allowed with argument')
print('EXPLICIT_MODULE_SELECTOR_PASS')
