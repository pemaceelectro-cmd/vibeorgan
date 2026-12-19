"""Unified English-language editor for flue and reed organ pipes."""
from engine_utils import SAMPLE_RATE as SR, BLOCK_SIZE as BLOCK, apply_parameters
import tkinter as tk
from tkinter import ttk, messagebox, simpledialog, filedialog
from pathlib import Path
import numpy as np
try:
    import sounddevice as sd
except ImportError:
    sd = None
import math, time, threading
from json_io import read_json, write_json_atomic
from queue import Queue, Empty, Full
import flue_tuning as flue
import reed_tuning as reed
from pipe_geometry import bore_effects
from organ_layout import default_layout
from zone_audio import VoicePreview
from bank_io import (MODELS, encode_bank, decode_bank, propagated_bank, voice_character, VOICE_EXTENSION, VOICE_FILETYPES, voice_save_path)
from pitch import FOOTAGES, sounding_freq, playable_notes, extreme_notes, parse_voice_multiplier, frequency_status, MIN_SOUNDING_HZ, NYQUIST_FRACTION
from bank_io import voice_multiplier
from pitch import note_name, NOTE_NAMES
from ui_common import configure_style, PianoKeyboard, PreviewWetControl, PAPER, GRAPHITE, SUNKEN
from parameter_layout import display_rows
from gain_ui import gain_to_db, db_to_gain, format_db, slider_db, slider_gain, SLIDER_FLOOR
PIPE_TYPES = ("Open", "Stopped")

from audio_controller import AudioController, AudioWorkspace
from calibration_worker import run_calibration
from voice_scope import stable_pitch, draw_waveform
from voice_library import VoiceLibrary
from character_panel import CharacterControls

class OrganGUI(AudioWorkspace):
    def __init__(self, root, *, embedded=False, keyboard_parent=None, preview_layout=None, transport=None):
        self.root = root
        self.embedded = embedded
        self.keyboard_parent = keyboard_parent
        if not embedded:
            configure_style(root)
            root.title('VibeOrgan Studio — Flue & Reed')
            root.geometry('1200x850')
            root.minsize(1000, 760)
        from native_engine import requested, library
        self.use_native = requested()
        if self.use_native:
            library()
            self.engines = {}
        else:
            self.engines = {"flue": flue.OrganJetDrive(sr=SR), "reed": reed.OrganReed(sr=SR)}
            self.prepared_flue = flue.OrganJetDrive(sr=SR, compact=True)
            for engine in self.engines.values():
                engine.warmup()
        self.preview_layout = default_layout() if preview_layout is None else preview_layout
        self.reverb = VoicePreview(SR, self.preview_layout)
        self.reverb_params = None
        self.preview_wet = None
        self.transport = transport or AudioController()
        self.playing = False
        self.closing = False
        self.calibrating = False
        self.cancel_calibration = threading.Event()
        self.calibration_queue = Queue()
        self.edit_widgets = []
        self.voice_library = VoiceLibrary()
        self.import_revision = 0
        self.current_key = ('flue', 'Principal')
        self.last_register = {'flue': 'Principal', 'reed': 'Trompette'}
        self.model = MODELS['flue']
        self.bank = self.voice_library.banks[self.current_key]
        self.current_midi = 69
        self.loading = False
        self.entries = []
        self.entry_dirty = [False] * len(self.model.PARAMS)
        self.scales = []
        self.reference_notes = self.voice_library.references[self.current_key]
        self.params = tuple(self.bank[self.current_midi])
        self.command = (False, 440.0, self.params, 0, self.current_key, {})
        self.revision = 0
        self.audio_identity = None
        self.native_command = None
        self.native_audio = None
        self.audio_status = ""
        self.audio_queue = Queue(maxsize=128)
        self.history = np.zeros(16384)
        self.stereo_history = np.zeros((16384, 2))
        self.audio_sequence = 0
        self.last_sequence = None
        self.filled = 0
        self.scope_ready_at = time.monotonic()
        self.next_analysis = 0.
        self.measured = None
        self.vars = []
        self.level = 0.0
        self.work = np.empty(BLOCK, dtype=np.float64)
        frame = ttk.Frame(root, padding=12)
        frame.pack(fill='both', expand=True)
        frame.columnconfigure(1, weight=1)
        if not embedded:
            ttk.Label(frame, text='VibeOrgan Studio', style='Title.TLabel').grid(
                row=0, column=0, sticky='w', padx=(0, 18), pady=(0, 5))
        note_group = self._build_header(frame)
        self._build_workspace(frame, note_group)
        self._build_monitor()
        self._build_controls(frame)
        self._build_keyboard(frame)
        self.load_row()
        if not embedded:
            root.protocol('WM_DELETE_WINDOW', self.close)
        self.refresh_id = root.after(50, self.refresh)

    def _build_header(self, frame):
        note_group = ttk.Frame(frame)
        note_group.grid(row=2, column=0, columnspan=3, sticky='ew', pady=(0, 8))
        pitch_row = ttk.Frame(note_group)
        pitch_row.pack(fill='x', pady=(6, 0))
        ttk.Label(pitch_row, text='Footage / multiplier').pack(side='left')
        self.multiplier_var = tk.StringVar(value="8'")
        self.multiplier_combo = ttk.Combobox(pitch_row, textvariable=self.multiplier_var, values=tuple(FOOTAGES), width=10)
        self.multiplier_combo.pack(side='left', padx=6)
        self.edit_widgets.append(self.multiplier_combo)
        self.multiplier_combo.bind('<<ComboboxSelected>>', self.apply_multiplier)
        self.multiplier_combo.bind('<Return>', self.apply_multiplier)
        apply = ttk.Button(pitch_row, text='Apply', command=self.apply_multiplier)
        apply.pack(side='left')
        self.edit_widgets.append(apply)
        self.range_label = ttk.Label(pitch_row)
        self.range_label.pack(side='left', padx=8)
        selectors = ttk.Frame(frame)
        selectors.grid(row=0, column=0 if self.embedded else 1, columnspan=3 if self.embedded else 2, sticky='w' if self.embedded else 'e', pady=(0, 5))
        ttk.Label(selectors, text='Model').pack(side='left')
        self.model_var = tk.StringVar(value='Flue')
        model_combo = ttk.Combobox(selectors, textvariable=self.model_var, values=('Flue', 'Reed'), state='readonly', width=8)
        model_combo.pack(side='left', padx=6)
        self.edit_widgets.append(model_combo)
        model_combo.bind('<<ComboboxSelected>>', self.select_model)
        ttk.Label(selectors, text='Register').pack(side='left')
        self.register = tk.StringVar(value=self.current_key[1])
        self.register_combo = ttk.Combobox(selectors, textvariable=self.register, state='readonly', width=22)
        self.register_combo.pack(side='left', padx=6)
        self.edit_widgets.append(self.register_combo)
        self.register_combo.bind('<<ComboboxSelected>>', self.select_register)
        return note_group

    def _build_workspace(self, frame, note_group):
        self.frame = frame
        frame.rowconfigure(3, weight=1)
        self.workspace = ttk.Panedwindow(frame, orient='horizontal')
        self.workspace.grid(row=3, column=0, columnspan=3, sticky='nsew')
        self.parameter_host = ttk.Frame(self.workspace)
        self.monitor = ttk.Frame(self.workspace, padding=(8, 0, 0, 0))
        self.workspace.add(self.parameter_host, weight=3)
        self.workspace.add(self.monitor, weight=2)
        self.preset_description = None
        self.geometry_label = None
        if not self.embedded:
            self.preset_description = ttk.Label(note_group, text='', wraplength=850)
            self.preset_description.pack(fill='x', pady=(4, 0))
            self.geometry_label = ttk.Label(note_group, text='', wraplength=850)
            self.geometry_label.pack(fill='x', pady=(2, 0))
        self.update_register_choices()
        self.build_parameter_panel()

    def _build_monitor(self):
        self.monitor_tabs = ttk.Notebook(self.monitor)
        reverb_frame = ttk.Frame(self.monitor_tabs, padding=4)
        self.monitor_tabs.add(reverb_frame, text='VibeVerb')
        if self.embedded:
            details = ttk.Frame(self.monitor_tabs, padding=6)
            self.monitor_tabs.add(details, text='Pipe details')
            self.preset_description = ttk.Label(details, wraplength=300, justify='left')
            self.preset_description.pack(fill='x', pady=4)
            self.geometry_label = ttk.Label(details, wraplength=300, justify='left')
            self.geometry_label.pack(fill='x', pady=4)
            self.update_register_choices()
        self.preview_dry = tk.BooleanVar(value=False)
        row = ttk.Frame(reverb_frame)
        row.pack(fill='x', pady=2)
        ttk.Checkbutton(row, text='Dry diagnostic', variable=self.preview_dry, command=self.set_preview_bypass).pack(side='left')
        self.preview_room_label = tk.StringVar(value=self.preview_layout.preset)
        ttk.Label(reverb_frame, textvariable=self.preview_room_label, wraplength=310).pack(anchor='w', pady=2)
        ttk.Label(reverb_frame, text='Preview wet is local. Save room settings in Organ (.organ.json).', wraplength=310).pack(anchor='w', pady=2)
        self.tuner = ttk.Label(self.monitor, text='Tuner: —', wraplength=390, style='Section.TLabel')
        self.tuner.pack(fill='x', pady=(2, 4))
        scope = ttk.Frame(self.monitor_tabs, padding=6)
        self.monitor_tabs.insert(0, scope, text='Waveform')
        self.monitor_tabs.select(scope)
        self.monitor_tabs.pack(fill='both', expand=True)
        self.length_label = ttk.Label(scope, text='', wraplength=390)
        self.length_label.pack(fill='x', pady=(0, 4))
        source_row = ttk.Frame(scope)
        source_row.pack(fill='x')
        ttk.Label(source_row, text='Waveform source').pack(side='left')
        self.scope_source = tk.StringVar(value='Wet / Stereo')
        source = ttk.Combobox(source_row, textvariable=self.scope_source,
                              values=('Dry', 'Wet / Left', 'Wet / Right', 'Wet / Stereo'),
                              state='readonly', width=18)
        source.pack(side='left', padx=4)
        source.bind('<<ComboboxSelected>>', lambda e: self.draw_waveform() if self.filled == len(self.history) else None)
        self.scope_normalized = tk.BooleanVar(value=True)
        ttk.Checkbutton(scope, text='Normalize amplitude', variable=self.scope_normalized,
                        command=lambda: self.draw_waveform() if self.filled == len(self.history) else None).pack(anchor='w', pady=2)
        self.scope = tk.Canvas(scope, height=100, background='#181818', highlightthickness=0)
        self.scope.pack(fill='both', expand=True)
        self.scope_info = ttk.Label(scope, text='Start playback', wraplength=390)
        self.scope_info.pack(anchor='w')
        self.monitor_tabs.bind('<<NotebookTabChanged>>', lambda e: self.draw_waveform() if self.filled == len(self.history) else None)

    def _build_controls(self, frame):
        controls = ttk.Frame(frame)
        controls.grid(row=13, column=0, columnspan=3, sticky='ew', pady=(8, 4))
        self.button = ttk.Button(controls, text='▶ Play', command=self.toggle, style='Accent.TButton')
        self.button.pack(side='left')
        self.reset_button = ttk.Button(controls, text='Reset note', command=self.reset)
        self.reset_button.pack(side='left', padx=12)
        self.calibrate_button = ttk.Button(controls, text='Tune bank', command=self.start_calibration)
        self.calibrate_button.pack(side='left')
        tune_note = ttk.Button(controls, text='Tune note', command=lambda:self.start_calibration(single=True))
        tune_note.pack(side='left', padx=4)
        self.edit_widgets.append(tune_note)
        self.full_tune = tk.BooleanVar(value=True)
        full_check = ttk.Checkbutton(controls, text='All playable notes (full tuning)', variable=self.full_tune)
        full_check.pack(side='left', padx=8)
        self.edit_widgets.append(full_check)
        extra = ttk.Frame(frame)
        extra.grid(row=17, column=0, columnspan=3, sticky='ew', pady=8)
        for text, cmd in [('Propagate to all notes', self.propagate), ('Tune extremes', lambda:self.start_calibration(extremes=True)), ('Reference notes…', self.choose_references), ('Save…', self.save_bank), ('Load…', self.load_bank)]:
            w = ttk.Button(extra, text=text, command=cmd)
            w.pack(side='left', padx=3)
            self.edit_widgets.append(w)
        self.status = ttk.Label(frame, text='Ready')
        self.status.grid(row=20, column=0, columnspan=3, sticky='w', pady=(3, 0))
        self.meter = ttk.Progressbar(frame, maximum=1.0)
        self.meter.grid(row=14, column=0, columnspan=2, sticky='ew')
        self.meter_db = ttk.Label(frame, text='-inf dBFS')
        self.meter_db.grid(row=14, column=2, sticky='e')

    def _build_keyboard(self, frame):
        keyboard_frame = (ttk.Frame(self.keyboard_parent, padding=2) if self.keyboard_parent is not None
                          else ttk.LabelFrame(frame, text='Preview keyboard', padding=5))
        if self.keyboard_parent is None:
            keyboard_frame.grid(row=18, column=0, columnspan=3, sticky='ew', pady=(4, 0))
        else:
            keyboard_frame.pack(fill='x')
        keybar = ttk.Frame(keyboard_frame)
        keybar.pack(fill='x')
        self.target_label = ttk.Label(keybar, text='440.00 Hz', style='Section.TLabel')
        if self.embedded:
            self.release_button = ttk.Button(keybar, text='Stop sound', command=lambda: self.toggle() if self.playing else None)
            self.release_button.pack(side='right')
        self.target_label.pack(side='left')
        self.audition = tk.BooleanVar(value=True)
        self.audition_check = ttk.Checkbutton(keybar, text='Audition keys', variable=self.audition, command=self.audition_changed)
        self.audition_check.pack(side='right')
        self.edit_widgets.append(self.audition_check)
        if not self.embedded:
            ttk.Label(keybar, text='Click to hold; click again to release.').pack(side='right', padx=8)
        self.wet_control = PreviewWetControl(keyboard_frame, self.preview_layout.room.wet, self.set_preview_wet)
        self.wet_control.pack(fill='x', pady=(2, 0))
        self.keyboard = PianoKeyboard(keyboard_frame, self.select_note, compact=self.embedded)
        self.keyboard.pack(fill='x')

    def build_parameter_panel(self):
        self.loading = True
        if hasattr(self, 'param_panel'):
            self.edit_widgets = [w for w in self.edit_widgets if w not in self.panel_widgets]
            self.param_panel.destroy()
        self.vars, self.entries, self.scales = [], [], []
        self.entry_dirty = [False] * len(self.model.PARAMS)
        before = len(self.edit_widgets)
        scroll = self.param_panel = ttk.LabelFrame(self.parameter_host, text='Flue pipe parameters' if self.current_key[0] == 'flue' else 'Reed pipe parameters', padding=4)
        scroll.pack(fill='both', expand=True)
        if self.current_key[0] == 'flue':
            type_row = ttk.Frame(scroll)
            type_row.pack(fill='x', pady=(4, 8))
            ttk.Label(type_row, text='Pipe termination').pack(side='left')
            self.pipe_type = tk.StringVar(value='Open')
            combo = ttk.Combobox(type_row, textvariable=self.pipe_type, values=PIPE_TYPES, state='readonly', width=12)
            combo.pack(side='left', padx=8)
            self.edit_widgets.append(combo)
            combo.bind('<<ComboboxSelected>>', self.select_pipe_type)
            btn = ttk.Button(type_row, text='Apply to all', command=self.apply_pipe_type)
            btn.pack(side='left', padx=4)
            self.edit_widgets.append(btn)
            self.pipe_freq_label = ttk.Label(scroll)
            self.pipe_freq_label.pack(anchor='w', pady=(0, 3))
        canvas = tk.Canvas(scroll, highlightthickness=0, height=250, background=PAPER)
        bar = ttk.Scrollbar(scroll, orient='vertical', command=canvas.yview)
        canvas.configure(yscrollcommand=bar.set)
        bar.pack(side='right', fill='y')
        canvas.pack(side='left', fill='both', expand=True)
        param_frame = ttk.Frame(canvas)
        param_frame.columnconfigure(1, weight=1)
        window = canvas.create_window((0, 0), window=param_frame, anchor='nw')
        param_frame.bind('<Configure>', lambda e: canvas.configure(scrollregion=canvas.bbox('all')))
        canvas.bind('<Configure>', lambda e: canvas.itemconfigure(window, width=e.width))
        def wheel(e):
            delta = -1 if getattr(e, 'num', 0) == 4 else 1 if getattr(e, 'num', 0) == 5 else -int(e.delta/120) if abs(e.delta) >= 120 else (-1 if e.delta > 0 else 1)
            canvas.yview_scroll(delta*3, 'units')
            return 'break'
        self.param_canvas = canvas
        names = [p[0] for p in self.model.PARAMS]
        headings, rows = display_rows(self.current_key[0], names)
        for row, label in headings:
            ttk.Label(param_frame, text=label, style='Section.TLabel').grid(row=row, column=0, columnspan=3, sticky='ew', pady=(10, 4))
        for i, (name, label, lo, hi, step, default) in enumerate(self.model.PARAMS, 3):
            display_row = rows.get(name, 0)
            is_gain = name == "outputLevel"
            v = tk.DoubleVar(value=slider_db(default) if is_gain else default)
            self.vars.append(v)
            if is_gain:
                label += " (dB)"
                lo, hi = SLIDER_FLOOR, gain_to_db(hi)
            if name == "closed":
                self.entries.append(tk.StringVar(value=str(default)))
                self.scales.append(None)
                continue
            ttk.Label(param_frame, text=label, wraplength=165).grid(row=display_row, column=0, sticky='w', padx=(0, 12))
            scale = tk.Scale(param_frame, variable=v, from_=lo, to=hi, resolution=-1, digits=17, orient='horizontal', showvalue=False, length=110, width=10, sliderlength=12, sliderrelief='flat', highlightthickness=0, background=GRAPHITE, troughcolor='#dcdcdc', activebackground='#5a5a5a', borderwidth=0)
            self.scales.append(scale)
            self.edit_widgets.append(scale)
            scale.grid(row=display_row, column=1, sticky='ew', pady=2)
            text = tk.StringVar(value=format_db(default) if is_gain else str(default))
            self.entries.append(text)
            entry = ttk.Entry(param_frame, textvariable=text, width=15)
            entry.grid(row=display_row, column=2, padx=(8, 0))
            entry.bind('<Return>', lambda event, j=i-3: self.commit_entry(j))
            entry.bind('<FocusOut>', lambda event, j=i-3: self.commit_entry(j))
            self.edit_widgets.append(entry)
            v.trace_add("write", lambda *args, j=i-3: self.slider_changed(j))
            text.trace_add("write", lambda *args, j=i-3: self.mark_entry_dirty(j))
        self.character_controls = CharacterControls(param_frame, max(rows.values()) + 1,
                                                    self.current_key[0], self.character_changed,
                                                    self.restore_factory_character)
        self.edit_widgets.extend(self.character_controls.widgets)
        for widget in [canvas, param_frame, *param_frame.winfo_children()]:
            for event in ('<MouseWheel>', '<Button-4>', '<Button-5>'):
                widget.bind(event, wheel)
        self.panel_widgets = self.edit_widgets[before:]
        self.loading = False

    def character_changed(self, character):
        """Voice-wide character edit; the preview pipe is rebuilt with it."""
        if self.loading or self.calibrating:
            return
        self.voice_library.set_character(self.current_key, character)
        self.publish()

    def restore_factory_character(self):
        if self.calibrating:
            return
        character = self.voice_library.factory_characters.get(self.current_key, {})
        self.voice_library.set_character(self.current_key, self.character_controls.set(character))
        self.publish()

    def commit_all(self):
        for j in range(len(self.model.PARAMS)):
            self.commit_entry(j)

    def update_register_choices(self):
        self.register_combo.configure(values=tuple(name for typ, name in self.voice_library.banks if typ == self.current_key[0]))
        self.model_var.set(self.current_key[0].capitalize())
        self.register.set(self.current_key[1])
        if self.preset_description is not None:
            family, description = self.voice_library.factory_details.get(self.current_key, ('Custom voice', ''))
            self.preset_description.configure(text=f'{family} — {description}' if description else family)

    def activate(self, key):
        if self.calibrating:
            return
        self.commit_all()
        self.voice_library.references[self.current_key] = self.reference_notes
        changed = key[0] != self.current_key[0]
        self.current_key = key
        self.last_register[key[0]] = key[1]
        self.model = MODELS[key[0]]
        self.bank = self.voice_library.banks[key]
        self.reference_notes = self.voice_library.references[key]
        self.update_register_choices()
        if changed:
            self.build_parameter_panel()
        self.load_row()

    @property
    def frequency_multiplier(self):
        return self.voice_library.multipliers[self.current_key]

    def update_pitch_controls(self):
        ratio = self.frequency_multiplier
        self.multiplier_var.set(next((k for k, v in FOOTAGES.items() if v == ratio), format(ratio, '.15g')))
        allowed = playable_notes(ratio, SR)
        first, last = allowed[0], allowed[-1]
        self.current_midi = min(max(self.current_midi, first), last)
        self.keyboard.reveal(self.current_midi)
        self.range_label.configure(text=f'MIDI {first}–{last} | {note_name(first)}–{note_name(last)} | {MIN_SOUNDING_HZ:g}–<{SR*NYQUIST_FRACTION:g} Hz')

    def apply_multiplier(self, *_):
        if self.calibrating or self.loading:
            return
        try:
            ratio = parse_voice_multiplier(self.multiplier_var.get())
        except (ValueError, ZeroDivisionError, OverflowError):
            messagebox.showerror('Frequency multiplier', 'Enter a footage, fraction or number between 1/4 and 64.', parent=self.root)
            self.update_pitch_controls()
            return
        self.commit_all()
        changed = ratio != self.frequency_multiplier
        self.voice_library.multipliers[self.current_key] = ratio
        self.load_row()
        if changed:
            self.status.configure(text='Multiplier changed — retuning recommended')

    def select_model(self, *_):
        kind = self.model_var.get().lower()
        self.activate((kind, self.last_register[kind]))

    def select_register(self, *_):
        self.activate((self.current_key[0], self.register.get()))

    def select_pipe_type(self, *_):
        if self.loading or self.calibrating or self.current_key[0] != 'flue':
            return
        self.commit_all()
        self.bank[self.current_midi, flue.CLOSED_INDEX] = PIPE_TYPES.index(self.pipe_type.get())
        self.load_row()

    def apply_pipe_type(self):
        if self.calibrating or self.current_key[0] != 'flue':
            return
        self.commit_all()
        if messagebox.askyesno('Pipe termination', 'Apply this termination to all 128 notes? Retuning is recommended.', parent=self.root):
            self.bank[:, flue.CLOSED_INDEX] = self.bank[self.current_midi, flue.CLOSED_INDEX]
            self.load_row()

    def publish(self, *_):
        if len(self.vars) != len(self.model.PARAMS):
            return
        self.params = tuple(float(v) for v in self.bank[self.current_midi])
        midi = self.current_midi
        target = sounding_freq(midi, self.frequency_multiplier)
        self.target_label.configure(text=f'{note_name(midi)} | MIDI {midi} | {target:.5f} Hz (×{self.frequency_multiplier:.5g})')
        p = dict(zip((spec[0] for spec in self.model.PARAMS), self.params))
        kind = self.current_key[0]
        engine = self.engines.get(kind)
        factor = self.model.oversampling_factor(target)
        correction, attenuation, _ = bore_effects(target, p['boreDiameter'], p['boreTaper'], bool(p.get('closed', 0)), p['lengthRatio'], kind == 'reed')
        taper = p['boreTaper']
        diameter = p['boreDiameter']
        shape = 'Cylindrical' if abs(taper-1) < .005 else 'Narrowing cone' if taper < 1 else 'Expanding cone'
        self.geometry_label.configure(text=f'{shape} | Bore: {diameter:.2f} → {diameter*taper:.2f} mm | End correction: +{correction:.5f} ms | Wall loss: {gain_to_db(attenuation):.3f} dB')
        if kind == 'flue':
            closed = bool(p['closed'])
            self.pipe_type.set(PIPE_TYPES[int(closed)])
            self.pipe_freq_label.configure(text=f'Internal delay frequency: {target*(2 if closed else 1):.2f} Hz')
            delay, jet = flue.pipe_delays(SR*factor, target, p['closed'], p['lengthRatio'], p['lengthOffset']+correction, p['jetRatio'], p['jetOffset'], engine.buffers.shape[1] if engine is not None else 1 << max(14, (math.ceil(SR/2*10 + SR*.125)+8).bit_length()))
            raw = flue.pipe_period(target, self.params)*p['lengthRatio']+(p['lengthOffset']+correction)*SR/1000
            limited = ' (clamped)' if abs(raw-delay/factor) > 1e-8 else ''
            self.length_label.configure(text=f'Pipe: {delay*1000/(SR*factor):.5f} ms{limited} | Jet: {jet*1000/(SR*factor):.5f} ms | Offset: {p["lengthOffset"]:+.7f} ms | DSP x{factor}')
            period_ms = 1000/target
            settle = max(.65, min(30., max(3., 2*period_ms))*.001*p['windAttack']+min(60., max(5., 3*period_ms))*.001*p['windDecay']+.35, min(20., max(2., 1.5*period_ms))*.001*p['chiffAttack']+p['chiffDecay']+.35)
        else:
            raw, delay = reed.resonator_delay(SR*factor, target, p['lengthRatio'], p['lengthOffset']+correction, len(engine.buffer) if engine is not None else 1 << max(14, (math.ceil(SR*6/2 + SR*.0625*8)+8).bit_length()))
            limited = ' (clamped)' if raw != delay else ''
            self.length_label.configure(text=f'Resonator: {delay*1000/(SR*factor):.5f} ms{limited} | Reed offset: {p["reedOffset"]:+.5f} cents | DSP x{factor}')
            settle = max(.65, 5*p['windAttack'])
        if self.command[:3] != (self.playing, target, self.params) or self.command[4] != self.current_key:
            self.revision += 1
            self.last_sequence = None
            self.filled = 0
            size = max(16384, math.ceil((36 if target < 32.7 else 12)*SR/target/BLOCK)*BLOCK)
            if len(self.history) != size:
                self.history = np.zeros(size)
                self.stereo_history = np.zeros((size, 2))
            self.next_analysis = 0.
            self.scope_ready_at = time.monotonic()+max(settle, 64/target if target < 32.7 else 0.)
            self.scope.delete('all')
            self.scope_info.configure(text='Settling…' if self.playing else 'Start playback')
            self.measured = None
            self.tuner.configure(text='Tuner: —')
            while True:
                try:
                    self.audio_queue.get_nowait()
                except Empty:
                    break
        from native_engine import NativePipe
        if self.use_native and not frequency_status(target, SR):
            character = self.voice_library.characters.get(self.current_key, {})
            identity = (kind, target, self.params, tuple(character.items()))
            if self.native_command is None or self.native_command[0] != identity:
                # Coefficients and delays are prepared on the editor thread.
                native = NativePipe(kind, self.params, target, character=character)
            else:
                native = self.native_command[1]
            self.native_command = (identity, native, self.playing, self.revision)
        else:
            self.native_command = None
        character = dict(self.voice_library.characters.get(self.current_key, {}))
        if not self.use_native and kind == 'flue' and not frequency_status(target, SR):
            # Jet-drive coefficients are prepared here; the audio thread finds them cached.
            pipe = self.prepared_flue
            apply_parameters(pipe, self.model.PARAMS, self.params)
            pipe.freq, pipe.character = target, character
            pipe.warmup()
        self.command = (self.playing, target, self.params, self.revision, self.current_key, character)
        self.keyboard.show(midi, self.playing, playable_notes(self.frequency_multiplier, SR), self.calibrating)

    def set_preview_bypass(self):
        self.reverb_params = bool(self.preview_dry.get())

    def set_preview_wet(self, wet):
        self.reverb.set_preview_wet(wet)
        self.preview_wet = wet

    def adopt_preview_layout(self, layout, title):
        self.reverb = VoicePreview(SR, layout, self.preview_wet)
        self.preview_layout = layout
        self.preview_room_label.set(title)
        self.wet_control.update_room(layout.room.wet)
        self.set_preview_bypass()

    def reset_transport(self):
        self.playing = False
        self.publish()
        self.audio_identity = None
        self.native_audio = None
        self.native_command = None
        self.audio_failed = False
        for engine in self.engines.values():
            engine.gate = False
            engine.reset_state()
        self.reverb = VoicePreview(SR, self.preview_layout, self.preview_wet)
        self.level = 0.
        self.filled = 0
        self.last_sequence = None
        while True:
            try:
                self.audio_queue.get_nowait()
            except Empty:
                break
        self.button.configure(text='▶ Play')

    def callback(self, outdata, frames, time_info, status):
        if getattr(self, 'audio_failed', False):
            outdata.fill(0.)
            return
        try:
            self._render_callback(outdata, frames, time_info, status)
            if not np.isfinite(outdata).all():
                raise FloatingPointError('Non-finite stereo output')
        except Exception as exc:
            outdata.fill(0.)
            self.level = 0.
            self.audio_failed = True
            self.audio_status = f'{type(exc).__name__}: {exc}'

    def _render_callback(self, outdata, frames, time_info, status):
        # Only the audio thread modifies the synthesizer state.
        native = self.native_command
        if native is not None:
            _, pipe, gate, revision = native
            old = self.native_audio
            transition = None
            if old is not pipe:
                if old is not None and frames:
                    old.gate = False
                    transition = old.process(min(frames, max(2, round(.005 * SR))))
                self.native_audio = pipe
            pipe.gate = gate
            out = self.work if frames == BLOCK else np.empty(frames, dtype=np.float64)
            pipe.process_into(out)
            measurement = out
            if transition is not None:
                measurement = out.copy()
                n = len(transition); mix = np.linspace(0., 1., n)
                out[:n] = transition * (1.-mix) + out[:n] * mix
            self.reverb.process_into(out, outdata, self.reverb_params)
            self.level = float(np.max(np.abs(outdata))) if frames else 0.
            np.clip(outdata, -1., 1., out=outdata)
            if status: self.audio_status = str(status)
            if gate:
                self.audio_sequence += 1
                try: self.audio_queue.put_nowait((revision, measurement.copy(), outdata.copy(), self.audio_sequence))
                except Full: pass
            return
        if self.use_native:
            self.native_audio = None
            self.reverb.process_into(np.zeros(frames), outdata, self.reverb_params)
            self.level = float(np.max(np.abs(outdata))) if frames else 0.
            np.clip(outdata, -1., 1., out=outdata)
            return
        self.native_audio = None
        gate, target, params, revision, key, character = self.command
        model = MODELS[key[0]]
        engine = self.engines[key[0]]
        identity = (target, key, params[flue.CLOSED_INDEX] if key[0] == 'flue' else None)
        # Preview note changes must not cut an oscillating pipe in mid-wave.
        # Render the old continuation before resetting the engine; crossfade
        # over at most 5 ms, leaving the new pipe's measurement signal intact.
        transition = None
        if identity != self.audio_identity or (gate and not engine.gate):
            if self.audio_identity is not None and frames:
                previous = self.engines[self.audio_identity[1][0]]
                n = min(frames, max(2, round(.005 * SR)))
                if not frequency_status(previous.freq, SR):
                    transition = previous.process(n)
                    if not np.isfinite(transition).all():
                        transition = None
                previous.gate = False
            engine.reset_state()
            self.audio_identity = identity
        if status:
            self.audio_status = str(status)
        if frequency_status(target, SR):
            self.reverb.process_into(np.zeros(frames), outdata, self.reverb_params)
            self.level = float(np.max(np.abs(outdata))) if frames else 0.0
            np.clip(outdata, -1., 1., out=outdata)
            return
        engine.freq = target
        apply_parameters(engine, model.PARAMS, params)
        engine.character = character
        engine.gate = gate
        out = self.work if frames == BLOCK else np.empty(frames, dtype=np.float64)
        engine.process_into(out)
        if not np.isfinite(out).all():
            engine.reset_state()
            out.fill(0)
            self.audio_status = 'Non-finite DSP output; voice reset'
        measurement = out
        if transition is not None:
            measurement = out.copy()
            n = len(transition)
            mix = np.linspace(0., 1., n)
            out[:n] = transition * (1.-mix) + out[:n] * mix
        self.reverb.process_into(out, outdata, self.reverb_params)
        self.level = float(np.max(np.abs(outdata))) if frames else 0.0
        np.clip(outdata, -1., 1., out=outdata)
        if gate:
            self.audio_sequence += 1
            try:
                self.audio_queue.put_nowait((revision, measurement.copy(), outdata.copy(), self.audio_sequence))
            except Full:
                pass

    def toggle(self):
        if self.playing:
            self.playing = False
            self.publish()
            self.button.configure(text='▶ Play')
            self.status.configure(text='Release / stopped')
            return
        try:
            self.transport.recover(self)
            if getattr(self, 'audio_failed', False):
                self.close_transport()
                if getattr(self, 'audio_failed', False):
                    self.reset_transport()
            self.playing = True
            self.publish()
            self.transport.start(self, sd, self.callback)
        except Exception as exc:
            self.close_transport()
            self.playing = False
            self.publish()
            messagebox.showerror('Audio error', str(exc))
            return
        self.button.configure(text='■ Stop')
        self.status.configure(text='Playing')

    def load_row(self):
        """Refresh widgets from the bank, without writing back into it."""
        self.loading = True
        try:
            self.update_pitch_controls()
            for j, value in enumerate(self.bank[self.current_midi]):
                gain = self.model.PARAMS[j][0] == "outputLevel"
                self.vars[j].set(slider_db(value) if gain else float(value))
                self.entries[j].set(format_db(value) if gain else f'{value:.12g}')
                self.entry_dirty[j] = False
            self.character_controls.set(self.voice_library.characters.get(self.current_key, {}))
        finally:
            self.loading = False
        self.publish()

    def select_note(self, midi):
        if self.calibrating or midi not in playable_notes(self.frequency_multiplier, SR):
            return
        self.commit_all()
        if midi == self.current_midi and self.playing:
            self.toggle()
            return
        if self.playing and not self.audition.get():
            self.toggle()
        self.current_midi = midi
        self.load_row()
        if self.audition.get() and not self.playing:
            self.toggle()

    def audition_changed(self):
        if not self.audition.get() and self.playing:
            self.toggle()

    def mark_entry_dirty(self, j):
        if not self.loading and not self.calibrating:
            self.entry_dirty[j] = True

    def slider_changed(self, j):
        # Variable traces run synchronously, unlike deferred Scale commands.
        if self.loading or self.calibrating or len(self.entries) != len(self.model.PARAMS):
            return
        gain = self.model.PARAMS[j][0] == "outputLevel"
        value = float(self.vars[j].get())
        if gain:
            value = slider_gain(value, self.model.PARAMS[j][3])
        self.bank[self.current_midi, j] = value
        self.loading = True
        try:
            self.entries[j].set(format_db(value) if gain else f'{value:.12g}')
            self.entry_dirty[j] = False
        finally:
            self.loading = False
        self.publish()

    def commit_entry(self, j):
        if self.loading or self.calibrating or not self.entry_dirty[j]:
            return
        gain = self.model.PARAMS[j][0] == 'outputLevel'
        try:
            text = self.entries[j].get().replace(',', '.')
            value = db_to_gain(text, self.model.PARAMS[j][3]) if gain else float(text)
            if self.model.PARAMS[j][0] == "closed" and value not in (0., 1.):
                raise ValueError()
            if not np.isfinite(value) or not self.model.PARAMS[j][2] <= value <= self.model.PARAMS[j][3]:
                raise ValueError()
        except ValueError:
            value = self.bank[self.current_midi, j]
            self.root.bell()
        self.loading = True
        try:
            self.bank[self.current_midi, j] = value
            self.vars[j].set(slider_db(value) if gain else float(value))
            self.entries[j].set(format_db(value) if gain else f'{value:.12g}')
            self.entry_dirty[j] = False
        finally:
            self.loading = False
        self.publish()

    def reset(self):
        if self.calibrating:
            return
        self.bank[self.current_midi] = self.voice_library.factory[self.current_key][self.current_midi].copy()
        self.load_row()
        if self.frequency_multiplier != self.voice_library.factory_multipliers[self.current_key]:
            self.status.configure(text='Factory row restored at a different footage — retune')

    def propagate(self):
        if self.calibrating:
            return
        for j in range(len(self.model.PARAMS)):
            self.commit_entry(j)
        midi = self.current_midi
        source = self.bank[midi].copy()
        prompt = (
            f'Reference note: {note_name(midi)} (MIDI {midi})\n'
            f'Reference output level (dB): {gain_to_db(source[self.model.PARAM_INDEX["outputLevel"]]):.3f}\n\n'
            'Volume decay (dB/octave, positive toward higher notes):\n'
            '0 = same level everywhere; 6 = approximately half per octave.\n'
            'Lower notes are amplified up to Output level = +6.02 dB.\n\n'
            'OK copies voicing parameters to all 128 notes,\n'
            'scaling bore diameter by 1/2 every 16 semitones,\n'
            'including offsets (individual tuning corrections are overwritten).'
        )
        initial = '0'
        while True:
            value = simpledialog.askstring('Propagate to all notes', prompt,
                                           initialvalue=initial, parent=self.root)
            if value is None:
                return
            try:
                decay = float(value.strip().replace(',', '.'))
                result = propagated_bank(self.current_key[0], source, midi, decay)
            except ValueError:
                messagebox.showerror('Propagation', 'Enter a finite, nonnegative decay.', parent=self.root)
                initial = value
                continue
            break
        self.bank[:] = result
        self.load_row()

    def choose_references(self):
        win = tk.Toplevel(self.root)
        win.title('Reference notes')
        win.transient(self.root.winfo_toplevel())
        win.grab_set()
        checks = {}
        for octave in range(-1, 10):
            row = octave+1
            ttk.Label(win, text=str(octave)).grid(row=row, column=0)
            for n in range(12):
                m = 12*(octave+1)+n
                if m not in playable_notes(self.frequency_multiplier, SR):
                    continue
                v = tk.BooleanVar(value=m in self.reference_notes)
                checks[m] = v
                ttk.Checkbutton(win, text=NOTE_NAMES[n], variable=v).grid(row=row, column=n+1)
        def apply():
            chosen = {m for m, v in checks.items() if v.get()}
            if len(chosen) < 2:
                messagebox.showerror('References', 'Select at least two notes.', parent=win)
                return
            self.reference_notes = chosen | (self.reference_notes-set(playable_notes(self.frequency_multiplier, SR)))
            self.voice_library.references[self.current_key] = self.reference_notes
            win.destroy()
        ttk.Button(win, text='Apply', style='Accent.TButton', command=apply).grid(row=11, column=0, columnspan=13, pady=8)

    def save_bank(self):
        self.commit_all()
        path = filedialog.asksaveasfilename(title='Save voice', defaultextension=VOICE_EXTENSION, filetypes=[VOICE_FILETYPES[0]], initialdir=str(Path(__file__).resolve().parent.parent/"examples"/"voices"), parent=self.root)
        if not path:
            return
        try:
            data = self.current_voice_data()
            destination = voice_save_path(path)
            if destination != Path(path) and destination.exists():
                if not messagebox.askyesno('Replace voice', f'Replace {destination.name}?', parent=self.root):
                    return
            write_json_atomic(destination, data)
            self.mark_saved()
        except Exception as exc:
            messagebox.showerror('Save', str(exc), parent=self.root)

    def current_voice_data(self):
        if self.calibrating:
            raise ValueError('Finish or cancel tuning before transferring a voice')
        self.commit_all()
        return encode_bank(self.current_key, self.bank, self.reference_notes, self.frequency_multiplier,
                           self.voice_library.characters.get(self.current_key))

    def mark_saved(self):
        self.voice_library.mark_saved(self.current_key)

    def has_unsaved(self, key=None):
        self.commit_all()
        return self.voice_library.has_unsaved(key)

    def adopt_voice_data(self, data):
        if self.calibrating:
            raise ValueError('Finish or cancel tuning before opening a voice')
        key, bank, refs = decode_bank(data)
        self.commit_all()
        if key in self.voice_library.banks and self.has_unsaved(key):
            if not messagebox.askyesno('Unsaved voice', 'Replace the edited voice with this copy?', parent=self.root):
                return False
        ratio = voice_multiplier(data)
        self.voice_library.prepare_import(key, bank, refs, ratio)
        self.activate(key)
        self.voice_library.replace(key, bank, refs, ratio, voice_character(data))
        self.bank = bank
        self.reference_notes = refs
        self.load_row()
        self.mark_saved()
        self.import_revision += 1
        return True

    def load_bank(self):
        path = filedialog.askopenfilename(parent=self.root, title='Open voice', filetypes=VOICE_FILETYPES,
                                          initialdir=str(Path(__file__).resolve().parent.parent/'examples'/'voices'))
        if path:
            try:
                self.adopt_voice_data(read_json(path))
            except Exception as exc:
                messagebox.showerror('Load', str(exc), parent=self.root)

    def start_calibration(self, single=False, extremes=False):
        if self.calibrating:
            self.cancel_calibration.set()
            return
        for j in range(len(self.model.PARAMS)):
            self.commit_entry(j)
        self.playing = False
        self.publish()
        self.button.configure(text='▶ Play', state='disabled')
        self.reset_button.configure(state='disabled')
        for w in self.edit_widgets:
            w.configure(state='disabled')
        self.calibrating = True
        self.cancel_calibration.clear()
        self.keyboard.show(self.current_midi, False, playable_notes(self.frequency_multiplier, SR), True)
        self.calibrate_button.configure(text='Cancel')
        bank = self.bank.copy()
        model = self.model
        multiplier = self.frequency_multiplier
        allowed = set(playable_notes(multiplier, SR))
        notes = [self.current_midi] if single else extreme_notes(multiplier, SR) if extremes else sorted((self.reference_notes & allowed)|{min(allowed), max(allowed)})
        full = bool(self.full_tune.get()) and not single and not extremes
        self.calibration_mode = "extremes" if extremes else "single" if single else "full" if full else "fast"
        # The worker receives only DSP data, a queue and an event.
        # It must not retain a reference to a widget or this editor.
        threading.Thread(
            target=run_calibration,
            args=(model, bank, notes, self.calibration_queue, self.cancel_calibration),
            kwargs=dict(full=full, single=single, subset=extremes,
                        frequency_multiplier=multiplier, native=self.use_native),
            name="voice-calibration",
            daemon=True,
        ).start()

    def poll_calibration(self):
        while True:
            try:
                msg = self.calibration_queue.get_nowait()
            except Empty:
                return
            if msg[0] == 'progress':
                self.status.configure(text=f'{msg[1]+1}/{msg[2]} — {msg[3]}')
                continue
            self.calibrating = False
            self.calibrate_button.configure(text='Tune bank')
            self.button.configure(state='normal')
            self.reset_button.configure(state='normal')
            for w in self.edit_widgets:
                w.configure(state='readonly' if isinstance(w, ttk.Combobox) else 'normal')
            self.multiplier_combo.configure(state='normal')
            self.status.configure(text='Ready')
            if msg[0] == 'error':
                self.load_row()
                messagebox.showinfo('Tuning', msg[1])
                continue
            bank, results = msg[1]
            successes = [abs(e) for m, e, ok in results if ok and e is not None]
            lines = [f'{len(successes)}/{len(results)} notes verified within ±{1 if self.use_native else 2} cents.']
            if successes:
                lines.append(f'Maximum verified error: {max(successes):.2f} cents.')
            if len(results) <= 20:
                lines.extend(f'{note_name(m)} : {e:+.2f} cents' + (' — failed' if not ok else '') if e is not None else f'{note_name(m)} : not measurable' for m, e, ok in results)
            else:
                errors = [f'{note_name(m)} ({e:+.1f} c)' if e is not None else f'{note_name(m)} (unmeasurable)' for m, e, ok in results if not ok]
                if errors:
                    lines.append('Failed notes: ' + ', '.join(errors))
            lines.append({'extremes': 'First 24 and last 32 playable keys tuned individually; middle notes unchanged.', 'single': 'Only the selected note was tuned.', 'full': 'Full tuning: each playable note measured.', 'fast': 'PCHIP interpolation with adaptive checks (up to 8). Failed final checks are retuned individually. Unlisted notes are not measured.'}[self.calibration_mode])
            lines.append(f'Frequency multiplier: ×{self.frequency_multiplier:g}. Notes below 20 Hz or at/above the Nyquist guard are excluded.')
            lines.append('Verification includes two independent noise seeds and three sustained windows per seed. Failed notes retain their original tuning offset.')
            if messagebox.askyesno('Tuning results', '\n'.join(lines)+'\n\nApply corrections?'):
                self.bank = self.voice_library.banks[self.current_key] = bank
            self.load_row()

    def refresh(self):
        if not self.closing:
            self.poll_calibration()
            self.meter['value'] = min(1.0, self.level)
            self.meter_db.configure(text=f'{gain_to_db(self.level):.1f} dBFS')
            if getattr(self, 'audio_failed', False) and self.playing:
                self.playing = False
                self.publish()
                self.button.configure(text='▶ Play')
                self.status.configure(text='Audio error: '+self.audio_status)
            if self.audio_status and self.playing and not self.calibrating:
                self.status.configure(text='Audio: '+self.audio_status)
                self.audio_status = ''
            while True:
                try:
                    revision, block, stereo, sequence = self.audio_queue.get_nowait()
                except Empty:
                    break
                if revision != self.command[3] or not self.playing:
                    continue
                if self.last_sequence is not None and sequence != self.last_sequence + 1:
                    self.filled = 0
                self.last_sequence = sequence
                n = min(len(block), len(self.history))
                if not n:
                    continue
                self.stereo_history[:-n] = self.stereo_history[n:]
                self.stereo_history[-n:] = stereo[-n:]
                self.history[:-n] = self.history[n:]
                self.history[-n:] = block[-n:]
                self.filled = min(len(self.history), self.filled+n)
            if self.playing and self.filled == len(self.history) and time.monotonic() >= max(self.scope_ready_at, self.next_analysis):
                self.next_analysis = time.monotonic() + (.3 if self.command[1] < 32.7 else .15 if self.command[1] >= 2093 else .05)
                level = self.command[2][self.model.PARAM_INDEX['outputLevel']]
                self.measured = stable_pitch(self.history, level, self.command[1],
                                             self.model.estimate_pitch)
                if self.measured is not None:
                    f = self.measured
                    cents = 1200*math.log2(f/self.command[1])
                    midi = round(69+12*math.log2(f/440))
                    note = note_name(midi)
                    self.tuner.configure(text=f'Tuner: {note} | {f:.5f} Hz | {cents:+.2f} cents relative to target')
                else:
                    self.tuner.configure(text='Tuner: signal unstable, non-periodic or too weak')
                self.draw_waveform()
            self.refresh_id = self.root.after(50, self.refresh)

    def draw_waveform(self):
        draw_waveform(self.scope, self.scope_info, self.history, self.stereo_history,
                      self.measured, self.command[1], self.scope_source.get(),
                      self.scope_normalized.get())

    def shutdown(self):
        self.closing = True
        self.root.after_cancel(self.refresh_id)
        self.cancel_calibration.set()
        self.close_transport()

    def close(self):
        self.shutdown()
        self.root.destroy()
