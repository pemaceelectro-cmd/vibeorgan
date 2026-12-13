"""Voice-wide pipe character controls for the voice editor (see PIPE_CHARACTER.md).

The character applies to every note of a voice, unlike the per-note rows of
the parameter panel. Values equal to their bypass default are omitted from the
document, so a voice that keeps every default carries no character object.
"""
import tkinter as tk
from tkinter import ttk

from bank_io import CHARACTER_BOUNDS
from ui_common import GRAPHITE

# key, label, slider low, slider high (the bank_io bounds: a Tk scale clamps its
# variable), bypass default, flue only
FIELDS = (
    ('formant_hz', 'Formant at 139 Hz (Hz, 0 = off)', 0., 8000., 0., False),
    ('formant_slope', 'Formant pitch slope', 0., 1., 0., False),
    ('formant_gain_db', 'Formant gain (dB)', -24., 24., 0., False),
    ('formant_q', 'Formant Q', .5, 20., 4., False),
    ('wander_depth', 'Wind wander depth (fraction)', 0., .05, 0., False),
    ('wander_rate_hz', 'Wind wander rate (Hz)', .05, 20., 1.5, False),
    ('wind_sensitivity', 'Tremulant and wind response', 0., 2., 1., False),
    ('wind_pitch_cents', 'Wind pitch (cents per 1 %)', -5., 5., 0., True),
    ('chiff_db', 'Chiff (attack noise, dB)', -12., 12., 0., True),
    ('chiff_periods', 'Chiff length (periods, 0 = voice)', 0., 200., 0., True),
    ('chiff_spread_db', 'Chiff spread per pipe (dB)', 0., 6., 0., True),
    ('fundamental_lock', 'Fundamental lock (0 = overblow)', 0., 1., 1., True),
)
DEFAULTS = {key: default for key, _, _, _, default, _ in FIELDS}


def canonical(values, kind):
    """Document form: non-default values only, sorted keys, flue-only keys dropped."""
    flue_only = {key for key, *_, only in FIELDS if only}
    return {key: float(value) for key, value in sorted(values.items())
            if value != DEFAULTS[key] and (kind == 'flue' or key not in flue_only)}


class CharacterControls:
    """Grid rows inside the parameter panel; call set() to show a character."""

    def __init__(self, parent, row, kind, on_change, on_factory):
        self.kind, self.on_change = kind, on_change
        self.loading = False
        self.vars, self.texts, self.widgets = {}, {}, []
        ttk.Label(parent, text='6. Pipe character (whole voice)', style='Section.TLabel').grid(
            row=row, column=0, columnspan=3, sticky='ew', pady=(10, 4))
        for key, label, lo, hi, default, flue_only in FIELDS:
            if flue_only and kind != 'flue':
                continue
            row += 1
            var = tk.DoubleVar(value=default)
            text = tk.StringVar(value=f'{default:g}')
            self.vars[key], self.texts[key] = var, text
            ttk.Label(parent, text=label, wraplength=165).grid(row=row, column=0, sticky='w',
                                                               padx=(0, 12))
            scale = tk.Scale(parent, variable=var, from_=lo, to=hi, resolution=-1, digits=17,
                             orient='horizontal', showvalue=False, length=110, width=10,
                             sliderlength=12, sliderrelief='flat', highlightthickness=0,
                             background=GRAPHITE, troughcolor='#dcdcdc',
                             activebackground='#5a5a5a', borderwidth=0)
            scale.grid(row=row, column=1, sticky='ew', pady=2)
            entry = ttk.Entry(parent, textvariable=text, width=15)
            entry.grid(row=row, column=2, padx=(8, 0))
            entry.bind('<Return>', lambda event, k=key: self._commit(k))
            entry.bind('<FocusOut>', lambda event, k=key: self._commit(k))
            var.trace_add('write', lambda *args, k=key: self._slid(k))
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
