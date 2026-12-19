"""Run the current numerical regression suite; add --gui for Tkinter checks."""
import argparse
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parent
SUITES = (
    ('test_geometry.py', False), ('test_character.py', False),
    ('test_project.py', True), ('test_detune.py', True),
    ('test_preview_transition.py', False), ('test_refactor.py', False),
    ('test_zones.py', True), ('test_organ_model.py', False), ('test_unified.py', True),
    ('test_organ_playback.py', True), ('test_couplers.py', True), ('test_mutations.py', False),
    ('test_tonal_styles.py', False), ('test_full_registrations.py', False),
    ('test_audit_fixes.py', True),
    ('test_vox_humana.py', False), ('test_pipe_character.py', False), ('test_harmonic_flute.py', False), ('test_jet_instability.py', False), ('test_jet_drive.py', False), ('test_jet_drive_voicing.py', False), ('test_preview_wet.py', True), ('test_instrument_placement.py', True),
    ('test_compositions.py', False), ('test_shared_fdn.py', False),
    ('test_generic_organs.py', False), ('test_python_synthesis.py', False),
)
GUI_SUITES = ('test_keyboard.py', 'test_break_controls.py', 'test_ui_audit.py', 'test_character_panel.py',
              'tests/gui_smoke.py', 'tests/test_bridge.py')


def run(gui=False):
    commands = [[script] + (['--gui'] if gui and optional_gui else [])
                for script, optional_gui in SUITES]
    if gui:
        commands.extend([script] for script in GUI_SUITES)
    env = {**os.environ, 'VIBEORGAN_NATIVE': '0'}
    env.setdefault('PYTHONIOENCODING', ':backslashreplace')
    for args in commands:
        print('\n--- ' + ' '.join(args) + ' ---', flush=True)
        subprocess.run([sys.executable, '-u', *args], cwd=ROOT, check=True, env=env)
    print(f'PASS: {len(commands)} suites')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--gui', action='store_true')
    run(parser.parse_args().gui)
