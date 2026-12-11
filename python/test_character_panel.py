"""Voice editor character controls (GUI, no sound device)."""
import tkinter as tk
from unittest.mock import patch

from vibeorgan_studio import StudioApp


def test_character_panel():
    root = tk.Tk()
    app = StudioApp(root)
    root.update()
    try:
        with patch('tkinter.messagebox.askyesno', return_value=True), \
                patch('tkinter.messagebox.showerror', side_effect=AssertionError('Unexpected GUI error')):
            voice = app.voice
            voice.activate(('reed', 'Vox humana'))
            root.update()
            controls = voice.character_controls
            factory = dict(voice.voice_library.factory_characters['reed', 'Vox humana'])
            assert controls.values()['formant_hz'] == factory['formant_hz']
            assert 'wind_pitch_cents' not in controls.vars  # flue only
            assert 'chiff_db' not in controls.vars
            assert not voice.has_unsaved(('reed', 'Vox humana'))
            # A slider edit changes the document, the dirty state and the preview pipe.
            controls.vars['formant_gain_db'].set(6.)
            root.update()
            data = voice.current_voice_data()
            assert data['character']['formant_gain_db'] == 6.
            assert voice.has_unsaved(('reed', 'Vox humana'))
            assert voice.native_command is None or voice.native_command[0][3] == tuple(data['character'].items())
            # A typed value is validated; an out-of-range one is refused.
            controls.texts['wander_depth'].set('0.01')
            controls._commit('wander_depth')
            assert voice.current_voice_data()['character']['wander_depth'] == .01
            with patch.object(controls.widgets[0], 'bell'):
                controls.texts['wander_depth'].set('0.5')
                controls._commit('wander_depth')
            assert voice.current_voice_data()['character']['wander_depth'] == .01
            voice.restore_factory_character()
            assert voice.current_voice_data()['character'] == factory
            # "No character" removes the object; flue voices show wind pitch.
            controls.widgets[-1].invoke()
            assert 'character' not in voice.current_voice_data()
            voice.activate(('flue', 'Principal'))
            root.update()
            assert 'wind_pitch_cents' in voice.character_controls.vars
            assert voice.current_voice_data()['character']['wind_pitch_cents'] == .6
            assert voice.character_controls.values()['chiff_db'] == 0.
    finally:
        app.close() if hasattr(app, 'close') else None
        try:
            root.destroy()
        except tk.TclError:
            pass
    print('PASS: voice character controls, validation, dirty state, factory and clear actions')


if __name__ == '__main__':
    test_character_panel()
