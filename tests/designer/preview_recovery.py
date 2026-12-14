"""Check that failed preview workers do not change documents or consume undo history."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

editor, fixture, form = map(Path, sys.argv[1:])
with tempfile.TemporaryDirectory(dir=Path.cwd()) as tmp:
    for mode, reason in [('exit', 'Preview host failed'), ('timeout', 'Preview timed out')]:
        run = subprocess.run(
            [editor, '--form', form, '--preview-host', fixture, '--probe-host', tmp],
            env={**os.environ, 'TEMP': tmp, 'TMP': tmp, 'AURORA_FIXTURE': mode,
                 'AURORA_TEST_WINDOW_MODE': 'background'},
            capture_output=True, timeout=12)
        if run.returncode != 91 or reason.encode() not in run.stderr or list(Path(tmp).glob('aurora-preview-*')):
            raise RuntimeError((mode, run.returncode, run.stderr))
        print(mode, 'worker stopped, document unchanged and undo available')
