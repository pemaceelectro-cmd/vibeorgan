"""Launch an independent MIDI editor with a validated, private organ snapshot."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import threading


def launch_offline(organ):
    script = Path(__file__).resolve().with_name('vibeorgan_midi_offline.py')
    if not script.is_file():
        raise FileNotFoundError(script)
    payload = json.dumps(organ.encode(), ensure_ascii=False, allow_nan=False).encode('utf-8')
    # Inherited file handle: no pipe backpressure, no named project to clean up.
    with tempfile.TemporaryFile(mode='w+b') as stream:
        stream.write(payload)
        stream.seek(0)
        child = subprocess.Popen([sys.executable, str(script), '--organ-stdin'],
                                 stdin=stream, cwd=str(script.parent))
    threading.Thread(target=child.wait, daemon=True).start()
    return child


def read_snapshot(stream):
    from organ_model import Organ
    raw = stream.read(128 * 1024 * 1024 + 1)
    if len(raw) > 128 * 1024 * 1024:
        raise ValueError('Organ snapshot exceeds 128 MiB')
    return Organ.decode(json.loads(raw.decode('utf-8')))
