"""Voice-wide pipe character and air jet controls for the voice editor (see PIPE_CHARACTER.md
and docs/jet_drive/04_VOICING.md).

The character applies to every note of a voice, unlike the per-note rows of
the parameter panel. Values equal to their bypass default are omitted from the
document, so a voice that keeps every default carries no character object.
"""
import tkinter as tk
from tkinter import ttk

from bank_io import CHARACTER_BOUNDS
from ui_common import GRAPHITE, Tooltip

# key, label, slider low, slider high (the bank_io bounds: a Tk scale clamps its
# variable), bypass default, flue only, section, slider step (0: continuous), tooltip.
CHARACTER, JET, JET_ADVANCED = 'character', 'jet', 'jet_advanced'
SECTIONS = {CHARACTER: '6. Pipe character (whole voice)',
            JET: '7. Air jet (jet drive, whole voice)',
            JET_ADVANCED: '8. Air jet, advanced'}
_JET_NOTE = ' Acts only when the jet drive model is on.'
FIELDS = (
    ('formant_hz', 'Formant at 139 Hz (Hz, 0 = off)', 0., 8000., 0., False, CHARACTER, 0., ''),
    ('formant_slope', 'Formant pitch slope', 0., 1., 0., False, CHARACTER, 0., ''),
    ('formant_gain_db', 'Formant gain (dB)', -24., 24., 0., False, CHARACTER, 0., ''),
    ('formant_q', 'Formant Q', .5, 20., 4., False, CHARACTER, 0., ''),
    ('wander_depth', 'Wind wander depth (fraction)', 0., .05, 0., False, CHARACTER, 0., ''),
    ('wander_rate_hz', 'Wind wander rate (Hz)', .05, 20., 1.5, False, CHARACTER, 0., ''),
    ('wind_sensitivity', 'Tremulant and wind response', 0., 2., 1., False, CHARACTER, 0., ''),
    ('wind_pitch_cents', 'Wind pitch (cents per 1 %)', -5., 5., 0., True, CHARACTER, 0., ''),
    ('chiff_db', 'Chiff (attack noise, dB)', -12., 12., 0., True, CHARACTER, 0., ''),
    ('chiff_periods', 'Chiff length (periods, 0 = voice)', 0., 200., 0., True, CHARACTER, 0., ''),
    ('chiff_spread_db', 'Chiff spread per pipe (dB)', 0., 6., 0., True, CHARACTER, 0., ''),
    ('chiff_bass', 'Chiff rise in the bass (dB per octave)', 0., 12., 0., True, CHARACTER, 0.,
     'Rise of the attack noise below C4, in dB per octave. The breath of the attack is '
     'broader than the whistle of the mouth tone and blends with it. The steady breath noise '
     'does not change.'),
    ('fundamental_lock', 'Fundamental lock (0 = overblow)', 0., 1., 1., True, CHARACTER, 0.,
     'Original flue loop only: 1 keeps the fundamental peak of the loop filter, 0 lets the '
     'pipe overblow. The jet drive model selects its regime from the jet instead.'),
    # Jet drive (docs/jet_drive/04_VOICING.md).
    ('jet_drive', 'Jet drive model (0 = original loop)', 0., 1., 0., True, JET, 1.,
     'Physical air-jet model: the jet crossing the mouth, deflected by the sound of the pipe, '
     'drives the resonator, so the speech, the competition of the pipe\'s resonances and the '
     'response to the wind come from the physics. 0 keeps the original flue loop; the air jet '
     'fields act only when it is 1.'),
    ('mouth_width', 'Mouth width (of circumference)', .1, .4, .25, True, JET, 0.,
     'Mouth width divided by the pipe circumference. Principals about 1/4 (0.25), flutes 2/9 '
     '(0.22), strings 1/5 (0.2), wooden stopped pipes up to 0.3. A narrower mouth couples the '
     'jet more strongly to the pipe and radiates less flow.' + _JET_NOTE),
    ('cut_up', 'Cut-up (x voiced jet length)', .2, 3., .7, True, JET, 0.,
     'Mouth height (flue to upper lip) relative to the jet length voiced note by note '
     '(Jet ratio). A higher cut-up lengthens the jet\'s travel: rounder, more fundamental, '
     'slower speech (flutes 0.85). A low cut-up gives a keener tone that overblows more '
     'easily (strings 0.5).' + _JET_NOTE),
    ('cut_up_slope', 'Treble cut-up fall (per octave)', -.5, .5, 0., True, JET, 0.,
     'Voicers cut the treble lower, so that the jet keeps up with the losses of small pipes. '
     'Above C4 the cut-up is multiplied by (f / 261.6 Hz) to the power -slope: 0.1 lowers it '
     'by 7 % per octave. Below C4 the cut-up is unchanged.' + _JET_NOTE),
    ('node_hole', 'Mid-length hole (0 to 0.5)', 0., .5, 0., True, JET, 0.,
     'A small hole bored half way up a double-length pipe (harmonic flutes). It drains the '
     'resonances with a pressure maximum there, the fundamental and the odd ones, and leaves '
     'the even ones: 0.5 suppresses the odd resonances, so the pipe speaks its octave. '
     'Use it with speaking mode 2.' + _JET_NOTE),
    ('mouth_tone_periods', 'Mouth tone length (periods, 0 = off)', 0., 100., 0., True, JET, 0.,
     'Chiff made by the jet itself: at the start of the note the flow at the upper lip pushes '
     'the jet back at the flue, and the jet whistles near the fifth partial until the pipe '
     'takes over. The length is in periods of the note, so a low pipe whistles longer than a '
     'high one: 20 periods sound for about 107 ms at C4, 27 ms at C6. 0 turns it off. The '
     'held note does not change.' + _JET_NOTE),
    ('mouth_tone_db', 'Mouth tone strength at C4 (dB)', -80., 20., -20., True, JET, 0.,
     'Drive of the mouth tone, at C4. How loud the whistle comes out depends on the pipe; too '
     'strong a drive can delay the speech or throw the pipe into another regime. The examples '
     'aim at 20 dB below the held fundamental for Classical voices and 34 dB for Romantic '
     'ones.' + _JET_NOTE),
    ('mouth_tone_slope', 'Mouth tone slope (dB per octave)', -24., 24., 0., True, JET, 0.,
     'Change of the mouth tone strength per octave above C4. Bass pipes whistle more easily, '
     'so the examples use positive slopes (weaker in the bass).' + _JET_NOTE),
    ('mouth_tone_bass', 'Mouth tone rise in the bass (dB)', 0., 60., 0., True, JET, 0.,
     'Extra strength of the mouth tone in the bass: full from C3 down, a third of it at C4, '
     'none from C5 up. Low pipes of real organs whistle and hiss clearly, about 20 dB below '
     'the held note. Raise it until the chiff is heard, then try the note at a lower wind: '
     'too much delays the speech of narrow pipes.' + _JET_NOTE),
    ('jet_height', 'Jet thickness (h / cut-up)', .05, 1., .35, True, JET, 0.,
     'Flue (windway) thickness relative to the cut-up, typically 0.15 to 0.5. A relatively '
     'thick jet follows only slow deflections, which steadies narrow pipes (strings 0.7); a '
     'thin jet amplifies more and speaks faster.' + _JET_NOTE),
    ('speaking_mode', 'Speaking mode (1 = fundamental)', 1., 3., 1., True, JET, 1.,
     'Resonance the pipe is voiced to speak on. 2 is the overblown treble of a harmonic flute: '
     'a double-length pipe sounding its octave, tuned on that regime (the note frequency is '
     'that of the long pipe). 1 for every other pipe.' + _JET_NOTE),
    ('labium_offset', 'Labium offset (y0 / h)', -1., 1., .1, True, JET_ADVANCED, 0.,
     'Offset of the upper lip from the jet axis, in jet thicknesses. 0 centres the jet (odd '
     'partials, the steadiest speech); 0.1 to 0.3 adds even partials but slows the '
     'attack.' + _JET_NOTE),
    ('jet_convection', 'Convection speed (cp / Uj)', .2, .7, .5, True, JET_ADVANCED, 0.,
     'Speed of the disturbances along the jet relative to the jet speed: 0.3 to 0.6 in '
     'measurements. It sets the delay of the jet across the mouth, and so which resonance the '
     'jet favours: lower values push the pipe towards higher regimes.' + _JET_NOTE),
    ('jet_growth', 'Jet growth (alpha_i h)', .05, 1., .3, True, JET_ADVANCED, 0.,
     'Spatial growth rate of the jet\'s sinuous instability times its thickness, about 0.3 to '
     '0.5. More growth means more gain: a faster speech, and a pipe more ready to '
     'overblow.' + _JET_NOTE),
    ('jet_growth_slope', 'Jet growth rise in the bass (per octave)', 0., 1., 0., True, JET_ADVANCED,
     0.,
     'Growth of the jet along the compass: below C4 it is multiplied by (261.6 Hz / f) to '
     'the power slope, up to a growth of 1. 0 keeps the same growth, and the bass then '
     'takes as many periods as the treble, so it is slow. 0.2 to 0.5 gives low pipes the '
     'speed of recorded ones; low principals need the least: above a growth of about 0.5 '
     'some leave their fundamental when the wind falls.' + _JET_NOTE),
    ('foot_pressure_rise', 'Foot pressure rise (ms)', .2, 200., 4., True, JET_ADVANCED, 0.,
     'Time constant of the pipe foot filling through the toe hole when the pallet opens: a few '
     'ms with an open toe, tens of ms with a closed-in toe (gentler, slower speech). The '
     'release follows the voice\'s wind envelope (Wind release).' + _JET_NOTE),
    ('mouth_loss', 'Mouth loss (1 / alpha_vc^2)', 0., 10., 2.8, True, JET_ADVANCED, 0.,
     'Nonlinear loss of the flow through the mouth (vena contracta), 1 / alpha_vc^2 with the '
     'discharge coefficient alpha_vc: about 0.6 for sharp edges (2.8), towards 1 for rounded '
     'ones. It limits the amplitude and softens the tone.' + _JET_NOTE),
    ('turbulence', 'Jet turbulence (0 to 1)', 0., 1., .1, True, JET_ADVANCED, 0.,
     'Random fluctuation of the jet, heard only through the jet and the pipe. It can seed the '
     'oscillation and colours the attack, but adds no noise to the output.' + _JET_NOTE),
)
DEFAULTS = {field[0]: field[4] for field in FIELDS}
STEPS = {field[0]: field[7] for field in FIELDS}


def canonical(values, kind):
    """Document form: non-default values only, sorted keys, flue-only keys dropped."""
    flue_only = {field[0] for field in FIELDS if field[5]}
    return {key: float(value) for key, value in sorted(values.items())
            if value != DEFAULTS[key] and (kind == 'flue' or key not in flue_only)}


class CharacterControls:
    """Grid rows inside the parameter panel; call set() to show a character."""

    def __init__(self, parent, row, kind, on_change, on_factory):
        self.kind, self.on_change = kind, on_change
        self.loading = False
        self.vars, self.texts, self.widgets = {}, {}, []
        section = None
        for key, label, lo, hi, default, flue_only, group, step, tip in FIELDS:
            if flue_only and kind != 'flue':
                continue
            if group != section:
                section = group
                row += 1
                heading = ttk.Label(parent, text=SECTIONS[group], style='Section.TLabel')
                heading.grid(row=row, column=0, columnspan=3, sticky='ew', pady=(10, 4))
            row += 1
            var = tk.DoubleVar(value=default)
            text = tk.StringVar(value=f'{default:g}')
            self.vars[key], self.texts[key] = var, text
            name = ttk.Label(parent, text=label, wraplength=165)
            name.grid(row=row, column=0, sticky='w', padx=(0, 12))
            scale = tk.Scale(parent, variable=var, from_=lo, to=hi, resolution=step or -1,
                             digits=17, orient='horizontal', showvalue=False, length=110,
                             width=10, sliderlength=12, sliderrelief='flat', highlightthickness=0,
                             background=GRAPHITE, troughcolor='#dcdcdc',
                             activebackground='#5a5a5a', borderwidth=0)
            scale.grid(row=row, column=1, sticky='ew', pady=2)
            entry = ttk.Entry(parent, textvariable=text, width=15)
            entry.grid(row=row, column=2, padx=(8, 0))
            entry.bind('<Return>', lambda event, k=key: self._commit(k))
            entry.bind('<FocusOut>', lambda event, k=key: self._commit(k))
            var.trace_add('write', lambda *args, k=key: self._slid(k))
            if tip:
                for widget in (name, scale, entry):
                    Tooltip(widget, tip)
            self.widgets += [scale, entry]
        row += 1
        buttons = ttk.Frame(parent)
        buttons.grid(row=row, column=0, columnspan=3, sticky='w', pady=(4, 2))
        factory = ttk.Button(buttons, text='Factory character', command=on_factory)
        clear = ttk.Button(buttons, text='No character',
                           command=lambda: self._publish(self.set({})))
        factory.pack(side='left')
        clear.pack(side='left', padx=6)
        self.widgets += [factory, clear]
        self.next_row = row + 1

    def values(self):
        return {key: float(var.get()) for key, var in self.vars.items()}

    def set(self, character):
        """Show a character without notifying; returns the canonical form."""
        self.loading = True
        try:
            for key, var in self.vars.items():
                value = float(character.get(key, DEFAULTS[key]))
                var.set(value)
                self.texts[key].set(f'{value:.6g}')
        finally:
            self.loading = False
        return canonical(self.values(), self.kind)

    def _publish(self, character=None):
        if not self.loading:
            self.on_change(canonical(self.values(), self.kind) if character is None else character)

    def _slid(self, key):
        if self.loading:
            return
        self.loading = True
        try:
            self.texts[key].set(f'{float(self.vars[key].get()):.6g}')
        finally:
            self.loading = False
        self._publish()

    def _commit(self, key):
        if self.loading:
            return
        lo, hi = CHARACTER_BOUNDS[key]
        try:
            value = float(self.texts[key].get().replace(',', '.'))
            if not lo <= value <= hi or (key == 'formant_hz' and 0 < value < 200):
                raise ValueError
            if STEPS[key] and value != round(value / STEPS[key]) * STEPS[key]:
                raise ValueError  # whole-number fields (jet_drive, speaking_mode)
        except ValueError:
            value = float(self.vars[key].get())
            self.widgets[0].bell()
        self.loading = True
        try:
            self.vars[key].set(value)
            self.texts[key].set(f'{value:.6g}')
        finally:
            self.loading = False
        self._publish()
