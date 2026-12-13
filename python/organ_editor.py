"""English-language room and source layout editor owned by the Organ workspace."""
from dataclasses import asdict, replace
import math
import tkinter as tk
from tkinter import ttk, messagebox, simpledialog
from organ_layout import Layout, preset_names, load_preset, decode_room, standard_zones, MAX_ZONES, division_pair, split_zone, STANDARD_COMPOSITIONS, composition_zones, CASE_PLACEMENTS, case_pair
from pipe_stereo import LAYOUTS
from vibeverb_dsp import BANDS, PATTERNS, SDN_SPACES, SDN_DECAY, sdn_space_diffusion
from gain_ui import db_to_gain, format_db
from ui_common import ScrollablePanel, SURFACE, LINE


def edit_layout(parent, layout, on_apply):
    LayoutEditor(parent, layout, on_apply)


class LayoutEditor:
    def __init__(self, parent, layout, on_apply):
        self.layout = layout
        self.on_apply = on_apply
        self.zones = list(layout.zones)
        self.w = tk.Toplevel(parent)
        self.w.title('VibeVerb — Church and source zones')
        self.w.geometry(f'{min(950,parent.winfo_screenwidth()-40)}x{min(730,parent.winfo_screenheight()-70)}')
        self.w.minsize(600, 440)
        self.w.transient(parent.winfo_toplevel())
        self.w.grab_set()
        base = ttk.Frame(self.w, padding=10)
        base.pack(fill='both', expand=True)
        top = ttk.Frame(base)
        top.pack(fill='x', pady=(0, 8))
        ttk.Label(top, text='Church acoustics', style='Section.TLabel').pack(side='left')
        self.preset = tk.StringVar(value=layout.preset)
        ttk.Button(top, text='Load preset', command=self.preset_changed).pack(side='right')
        ttk.Combobox(top, textvariable=self.preset, values=preset_names(), state='readonly', width=26).pack(side='right', fill='x', expand=True, padx=8)
        bottom = ttk.Frame(base)
        bottom.pack(side='bottom', fill='x', pady=(8, 0))
        tabs = ttk.Notebook(base)
        tabs.pack(fill='both', expand=True)
        panels = [ScrollablePanel(tabs, 700, 420), ScrollablePanel(tabs, 800, 410), ScrollablePanel(tabs, 700, 390),
                  ScrollablePanel(tabs, 700, 400)]
        for panel, title in zip(panels, ('Source zones & listener', 'Decay & room', 'Advanced', 'Late engine')):
            tabs.add(panel, text=title)
        self.space, self.decay, self.advanced, self.late = (panel.content for panel in panels)
        self.vars = {}
        self.rt = []
        self.band = []
        self.selected = None
        self.stereo_width = tk.StringVar(value=str(layout.stereo_width))
        self._build_space()
        self._build_decay()
        self._build_advanced()
        self._build_late()
        self.fill_room(layout.room)
        self.refresh_zones()
        ttk.Button(bottom, text='Cancel', command=self.w.destroy).pack(side='right')
        ttk.Button(bottom, text='Apply layout', style='Accent.TButton', command=self.apply).pack(side='right', padx=8)
        ttk.Label(bottom, text='Shared room • one common late network', style='Section.TLabel').pack(side='left')

    def field(self, parent, row, col, key, label, width=10):
        ttk.Label(parent, text=label).grid(row=row, column=col, sticky='w', padx=4, pady=3)
        v = tk.StringVar()
        self.vars[key] = v
        ttk.Entry(parent, textvariable=v, width=width).grid(row=row, column=col+1, sticky='ew', padx=4, pady=3)

    def scale_field(self, parent, row, key, label, low, high, digits=2):
        """Slider and numeric entry on one StringVar, kept in step both ways."""
        ttk.Label(parent, text=label).grid(row=row, column=0, sticky='w', padx=4, pady=3)
        text = tk.StringVar()
        self.vars[key] = text
        number = tk.DoubleVar(value=low)
        busy = [False]

        def from_scale(value):
            if not busy[0]:
                busy[0] = True
                text.set(f'{float(value):.{digits}f}')
                busy[0] = False

        def from_text(*_):
            if busy[0]:
                return
            try:
                value = float(text.get())
            except ValueError:
                return
            busy[0] = True
            number.set(min(high, max(low, value)))
            busy[0] = False

        text.trace_add('write', from_text)
        scale = ttk.Scale(parent, from_=low, to=high, variable=number, command=from_scale, length=260)
        scale.grid(row=row, column=1, sticky='ew', padx=4, pady=3)
        entry = ttk.Entry(parent, textvariable=text, width=8)
        entry.grid(row=row, column=2, sticky='w', padx=4, pady=3)
        self.late_widgets[key] = (scale, entry)

    def _build_late(self):
        self.late_widgets = {}
        engine = ttk.LabelFrame(self.late, text='Late reverberation: Architectural SDN', padding=6)
        engine.pack(fill='x')
        self.sdn_space = tk.StringVar()
        self.sdn_decay = tk.StringVar()
        ttk.Label(engine, text='SDN space').grid(row=1, column=0, sticky='w', padx=4, pady=3)
        space = ttk.Combobox(engine, textvariable=self.sdn_space, values=tuple(SDN_SPACES.values()),
                             state='readonly', width=22)
        space.grid(row=1, column=1, sticky='w', padx=4)
        space.bind('<<ComboboxSelected>>', lambda _event: self.update_late_state())
        ttk.Label(engine, text='SDN decay').grid(row=2, column=0, sticky='w', padx=4, pady=3)
        ttk.Combobox(engine, textvariable=self.sdn_decay, values=tuple(SDN_DECAY.values()),
                     state='readonly', width=34).grid(row=2, column=1, sticky='w', padx=4)
        ttk.Label(engine, text='Space: the calibrated decay and size of the space; the zones and microphones are '
                  'placed proportionally in its main volume. Room: the RT60 bands of the Decay tab, with the '
                  'space scaled to the room box. Chapels, churches and cathedrals couple their volumes '
                  'through their arches: the listener\'s volume decays with the target, the others with '
                  'their own. Gain bands apply at the output.', wraplength=640).grid(
            row=3, column=0, columnspan=3, sticky='w', padx=4, pady=(4, 0))
        balance = ttk.LabelFrame(self.late, text='Balance', padding=6)
        balance.pack(fill='x', pady=6)
        self.scale_field(balance, 0, 'direct_gain', 'Direct level (dB)', -24, 12, 1)
        ttk.Label(balance, text='Early and late levels, and Wet, are on the Decay tab. Wet at 100 % removes '
                  'the direct sound.', wraplength=640).grid(row=1, column=0, columnspan=3, sticky='w', padx=4)
        diffusion = ttk.LabelFrame(self.late, text='SDN all-pass diffusion', padding=6)
        diffusion.pack(fill='x')
        self.sdn_defaults = tk.BooleanVar()
        ttk.Checkbutton(diffusion, text='Use the defaults of the selected space', variable=self.sdn_defaults,
                        command=self.update_late_state).grid(row=0, column=0, columnspan=3, sticky='w')
        self.scale_field(diffusion, 1, 'sdn_line_allpass', 'Line all-pass gain (0 = off)', 0, .9)
        self.scale_field(diffusion, 2, 'sdn_output_allpass_stages', 'Output all-pass stages', 0, 6, 0)
        self.scale_field(diffusion, 3, 'sdn_output_allpass_gain', 'Output all-pass gain', 0, .9)
        self.scale_field(diffusion, 4, 'sdn_output_allpass_scale', 'Output all-pass delay scale', .25, 3)
        air = ttk.LabelFrame(self.late, text='Air absorption (ISO 9613-1, eight bands)', padding=6)
        air.pack(fill='x', pady=6)
        self.scale_field(air, 0, 'air_temperature', 'Temperature (°C)', -10, 40, 1)
        self.scale_field(air, 1, 'air_humidity', 'Relative humidity (%)', 10, 100, 0)

    DIFFUSION_KEYS = ('sdn_line_allpass', 'sdn_output_allpass_stages', 'sdn_output_allpass_gain',
                      'sdn_output_allpass_scale')

    def update_late_state(self):
        defaults = self.sdn_defaults.get()
        space = next((k for k, v in SDN_SPACES.items() if v == self.sdn_space.get()), 'church_neutral')
        # Defaults of the C++ presets (SdnPresets.cpp), shown when editing starts.
        for key, value in zip(self.DIFFUSION_KEYS, sdn_space_diffusion(space)):
            scale, entry = self.late_widgets[key]
            state = ['disabled'] if defaults else ['!disabled']
            scale.state(state)
            entry.state(state)
            if not defaults and self.vars[key].get() in ('', '-1', '-1.0', '-1.00'):
                self.vars[key].set(str(value))

    def _build_space(self):
        left = ttk.Frame(self.space)
        left.pack(side='left', fill='both', expand=True)
        self.canvas = tk.Canvas(left, width=320, height=290, background=SURFACE, highlightthickness=1, highlightbackground=LINE)
        # Pack controls before the resizable plan below.
        self.canvas.bind('<Configure>', lambda _:self.draw())
        self.canvas.bind('<Button-1>', self.move_zone)
        templates = ttk.Frame(left)
        templates.pack(side='bottom', fill='x', pady=4)
        current = set(self.layout.divisions)
        composition = next((name for name, ids in STANDARD_COMPOSITIONS.items()
                            if set(ids) == current), 'Custom')
        self.template = tk.StringVar(value=composition)
        choices = ('Custom', *STANDARD_COMPOSITIONS, 'Gallery + chancel (8 zones)')
        ttk.Combobox(templates, textvariable=self.template, values=choices,
                     state='readonly', width=35).pack(side='top', fill='x')
        ttk.Button(templates, text='Set divisions…', command=self.use_template).pack(side='left', pady=4)
        ttk.Label(left, text='C and C-sharp alternate by key. Y increases away from the main-case wall. Select a zone, then click the plan to move it.', wraplength=330).pack(side='bottom', anchor='w', pady=5)
        right = ttk.Frame(self.space)
        right.pack(side='right', fill='y', padx=(10, 0))
        treebox = ttk.Frame(right)
        treebox.pack(fill='x')
        self.tree = ttk.Treeview(treebox, columns=('name', 'xyz', 'gain'), show='headings', height=3, selectmode='browse')
        scrollbar = ttk.Scrollbar(treebox, orient='vertical', command=self.tree.yview)
        scrollbar.pack(side='right', fill='y')
        self.tree.configure(yscrollcommand=scrollbar.set)
        for k, t, w in [('name', 'Zone', 155), ('xyz', 'X / Y / Z (m)', 115), ('gain', 'dB', 50)]:
            self.tree.heading(k, text=t)
            self.tree.column(k, width=w)
        self.tree.pack(side='left', fill='x', expand=True)
        self.tree.bind('<<TreeviewSelect>>', self.select_zone)
        self.zvars = {k: tk.StringVar() for k in ('id', 'name', 'x', 'y', 'z', 'gain_db')}
        edit = ttk.LabelFrame(right, text='Selected source', padding=5)
        edit.pack(fill='x', pady=5)
        for i, (k, t) in enumerate([('id', 'Zone ID'), ('name', 'Name'), ('x', 'X (m)'), ('y', 'Y (m)'), ('z', 'Height (m)'), ('gain_db', 'Gain (dB)')]):
            ttk.Label(edit, text=t).grid(row=i, column=0, sticky='w')
            e = ttk.Entry(edit, textvariable=self.zvars[k], width=23, state='readonly' if k == 'id' else 'normal')
            e.grid(row=i, column=1, sticky='ew', pady=2)
        ttk.Label(edit, text='Zone stereo width (%)').grid(row=6, column=0, sticky='w')
        self.zone_width = tk.StringVar()
        ttk.Entry(edit, textvariable=self.zone_width, width=8).grid(row=6, column=1, sticky='w')
        ttk.Label(edit, text='Pipe layout').grid(row=7, column=0, sticky='w')
        self.pipe_layout = tk.StringVar()
        ttk.Combobox(edit, textvariable=self.pipe_layout, values=LAYOUTS, state='readonly',
                     width=21).grid(row=7, column=1, sticky='ew')
        ttk.Button(edit, text='Edit pipe positions and ranks', command=self.edit_pipe_positions).grid(
            row=8, column=0, columnspan=2, sticky='w', pady=2)

        buttons = ttk.Frame(right)
        buttons.pack(fill='x')
        ttk.Button(buttons, text='Apply source', command=self.commit_zone).pack(side='left')
        ttk.Button(buttons, text='Add pair…', command=self.add_zone).pack(side='left', padx=4)
        ttk.Button(buttons, text='Remove pair', command=self.remove_zone).pack(side='left')
        listener = ttk.LabelFrame(left, text='Common stereo listener', padding=4)
        listener.pack(side='bottom', fill='x', pady=4)
        for i, (k, t) in enumerate([('mx', 'X (0–1)'), ('my', 'Y (0–1)'), ('mz', 'Height (m)'), ('spacing', 'Mic spacing (m)')]):
            self.field(listener, i//2, 2*(i%2), k, t, width=6)
        ttk.Button(listener, text='Refresh plan', command=self.draw).grid(row=2, column=0, columnspan=2, sticky='w')
        stereo = ttk.Frame(left)
        stereo.pack(side='bottom', fill='x', pady=(0, 4))
        ttk.Label(stereo, text='Global stereo width (%)').pack(side='left', padx=(4, 8))
        ttk.Entry(stereo, textvariable=self.stereo_width, width=8).pack(side='left')
        self.canvas.pack(side='top', fill='both', expand=True)

    def _build_decay(self):
        room = ttk.LabelFrame(self.decay, text='Rectangular room (metres)', padding=6)
        room.pack(fill='x')
        for i, (k, t) in enumerate([('width', 'Width'), ('depth', 'Depth'), ('height', 'Height')]):
            self.field(room, 0, 2*i, k, t)
        fr = ttk.LabelFrame(self.decay, text='Octave-band late field targets', padding=6)
        fr.pack(fill='x', pady=8)
        for i, b in enumerate(BANDS):
            ttk.Label(fr, text=str(b)+' Hz').grid(row=0, column=i+1, padx=3)
            r = tk.StringVar()
            g = tk.StringVar()
            self.rt.append(r)
            self.band.append(g)
            ttk.Entry(fr, textvariable=r, width=7).grid(row=1, column=i+1, padx=3, pady=4)
            ttk.Entry(fr, textvariable=g, width=7).grid(row=2, column=i+1, padx=3, pady=4)
        ttk.Label(fr, text='RT60 (s)').grid(row=1, column=0, sticky='w')
        ttk.Label(fr, text='Gain (dB)').grid(row=2, column=0, sticky='w')
        mix = ttk.LabelFrame(self.decay, text='Mix & reflections', padding=6)
        mix.pack(fill='x')
        for i, (k, t) in enumerate([('wet_db', 'Wet amplitude (dB)'), ('output_db', 'Output (dB)'), ('early_gain', 'Early level (dB)'), ('late_gain', 'Late level (dB)'), ('wall_absorption', 'Wall absorption'), ('floor_absorption', 'Floor absorption'), ('ceiling_absorption', 'Ceiling absorption'), ('predelay', 'Extra predelay (ms)')]):
            self.field(mix, i//2, 2*(i%2), k, t)
        ttk.Label(self.decay, text='RT60 targets set the SDN decay in the "room" decay mode, for the '
                  'listener\'s volume; the coupled volumes of the space keep their own ratios.', wraplength=750).pack(anchor='w', pady=8)

    def _build_advanced(self):
        # The FDN-only parameters (size, diffusion, modulation, spin, wander)
        # stay in documents for the Python reference path but are not edited.
        fr = ttk.LabelFrame(self.advanced, text='Stereo and microphone controls', padding=8)
        fr.pack(fill='x')
        for i, (k, t) in enumerate([('stereo', 'Late field stereo width'), ('dry_delay_scale', 'Dry distance scale'), ('dry_delay_ms', 'Extra dry delay (ms)'), ('pair_angle', 'Pair rotation (°)'), ('angle_l', 'Left direction (°)'), ('angle_r', 'Right direction (°)')]):
            self.field(fr, i//2, 2*(i%2), k, t)
        for i, k in enumerate(('mic_l', 'mic_r')):
            self.vars[k] = tk.StringVar()
            ttk.Label(fr, text='Left pattern' if i == 0 else 'Right pattern').grid(row=3, column=i*2, sticky='w')
            ttk.Combobox(fr, textvariable=self.vars[k], values=tuple(PATTERNS), state='readonly', width=16).grid(row=3, column=i*2+1)

    def fill_room(self, p):
        self.room = p
        for k, v in self.vars.items():
            if k == 'wet_db':
                value = format_db(math.sin(p.wet*math.pi/2))
            elif k in ('early_gain', 'late_gain', 'direct_gain'):
                value = format_db(getattr(p, k))
            else:
                value = getattr(p, k)
            v.set(value)
        self.sdn_space.set(SDN_SPACES[p.sdn_space])
        self.sdn_decay.set(SDN_DECAY[p.sdn_decay])
        self.sdn_defaults.set(all(getattr(p, k) < 0 for k in self.DIFFUSION_KEYS))
        self.update_late_state()
        for v, x in zip(self.rt, p.rt60_bands):
            v.set(x)
        for v, x in zip(self.band, p.band_gain_db):
            v.set(x)

    def read_room(self):
        d = asdict(self.room)
        for k, v in self.vars.items():
            if k == 'wet_db':
                if v.get() != format_db(math.sin(self.room.wet*math.pi/2)):
                    d['wet'] = 2*math.asin(db_to_gain(v.get(), 1.))/math.pi
            elif k in ('early_gain', 'late_gain', 'direct_gain'):
                if v.get() != format_db(getattr(self.room, k)):
                    d[k] = db_to_gain(v.get(), 4.)
            elif k in ('mic_l', 'mic_r'):
                d[k] = v.get()
            elif k in self.DIFFUSION_KEYS and self.sdn_defaults.get():
                d[k] = -1 if k == 'sdn_output_allpass_stages' else -1.
            elif k == 'sdn_output_allpass_stages':
                d[k] = int(round(float(v.get())))
            else:
                d[k] = float(v.get())
        d['sdn_space'] = next(k for k, v in SDN_SPACES.items() if v == self.sdn_space.get())
        d['sdn_decay'] = next(k for k, v in SDN_DECAY.items() if v == self.sdn_decay.get())
        d['rt60_bands'] = [float(v.get()) for v in self.rt]
        d['band_gain_db'] = [float(v.get()) for v in self.band]
        # Source in room is just an unused template; actual zones replace it.
        d['sz'] = min(d['sz'], d['height']-.1)
        return decode_room(d)

    def preset_changed(self):
        try:
            old = self.room
            new = load_preset(self.preset.get())
            self.zones = [replace(z, x=z.x/old.width*new.width, y=z.y/old.depth*new.depth, z=min(z.z, new.height-.1)) for z in self.zones]
            self.fill_room(new)
            self.refresh_zones()
        except Exception as e:
            self.error(e)

    def refresh_zones(self):
        # The selector reflects the actual composition after a change.
        divisions = {split_zone(z.id)[0] for z in self.zones}
        self.template.set(next((name for name, ids in STANDARD_COMPOSITIONS.items()
                                if set(ids) == divisions), 'Custom'))
        self.tree.delete(*self.tree.get_children())
        for z in self.zones:
            self.tree.insert('', 'end', iid=z.id, values=(z.name, f'{z.x:.1f} / {z.y:.1f} / {z.z:.1f}', f'{z.gain_db:.1f}'))
        if self.zones:
            key = self.selected if self.selected in [z.id for z in self.zones] else self.zones[0].id
            self.selected = key
            self.tree.selection_set(key)
            self.tree.see(key)
            self.load_zone(key)
        self.draw()

    def edit_pipe_positions(self):
        if self.selected is None or not self.commit_zone(refresh=False):
            return
        zone = next(z for z in self.zones if z.id == self.selected)
        positions = simpledialog.askstring(
            'Pipe positions', 'Custom layout: enter 128 comma-separated positions (MIDI 0–127, −1 to +1).',
            initialvalue=', '.join(map(str, zone.pipe_positions)), parent=self.w)
        if positions is None:
            return
        offsets = simpledialog.askstring(
            'Rank offsets', 'Enter up to 32 comma-separated offsets (−1 to +1), in section order.',
            initialvalue=', '.join(map(str, zone.rank_offsets)), parent=self.w)
        if offsets is None:
            return
        try:
            custom = tuple(map(float, positions.split(','))) if positions.strip() else ()
            ranks = tuple(map(float, offsets.split(','))) if offsets.strip() else ()
            updated = replace(zone, pipe_positions=custom, rank_offsets=ranks).validate(self.read_room())
        except ValueError as exc:
            messagebox.showerror('Pipe placement', str(exc), parent=self.w)
            return
        self.zones = [updated if z.id == updated.id else z for z in self.zones]

    def load_zone(self, key):
        z = next(z for z in self.zones if z.id == key)
        self.zone_width.set(str(z.stereo_width))
        self.pipe_layout.set(z.pipe_layout)
        for k, v in self.zvars.items():
            v.set(getattr(z, k))
        self.draw()

    def select_zone(self, event=None):
        if not self.tree.selection():
            return
        key = self.tree.selection()[0]
        if key == self.selected:
            return
        previous = self.selected
        if previous is not None and any(z.id == previous for z in self.zones):
            if not self.commit_zone(False):
                self.tree.selection_set(previous)
                return
            z = next(z for z in self.zones if z.id == previous)
            self.tree.item(previous, values=(z.name, f'{z.x:.1f} / {z.y:.1f} / {z.z:.1f}', f'{z.gain_db:.1f}'))
        self.selected = key
        self.load_zone(key)

    def commit_zone(self, refresh=True):
        try:
            if self.selected is None:
                return True
            previous = next(z for z in self.zones if z.id == self.selected)
            z = replace(previous, name=self.zvars['name'].get(),
                        **{k: float(self.zvars[k].get()) for k in ('x', 'y', 'z', 'gain_db')},
                        stereo_width=float(self.zone_width.get()), pipe_layout=self.pipe_layout.get())
            z.validate(self.read_room())
            self.zones = [z if q.id == z.id else q for q in self.zones]
            if refresh:
                self.refresh_zones()
            return True
        except Exception as e:
            self.error(e)
            return False

    def add_zone(self):
        if len(self.zones)+2 > MAX_ZONES:
            self.error('Maximum four divisions (eight zones)')
            return
        if not self.commit_zone(False):
            return
        key = simpledialog.askstring('New division', 'Division ID: great, swell, positive, pedal, or a custom ID (e.g. solo)', parent=self.w)
        if not key:
            return
        try:
            if key in {split_zone(z.id)[0] for z in self.zones}:
                raise ValueError('Duplicate division ID')
            r = self.read_room()
            pair = (case_pair(r, key, *CASE_PLACEMENTS[key]) if key in CASE_PLACEMENTS
                    else division_pair(r, key, key.title(), .18, .25, 3.))
            for z in pair:
                z.validate(r)
            self.zones.extend(pair)
            self.selected = pair[0].id
            self.refresh_zones()
        except Exception as e:
            self.error(e)

    def use_template(self):
        choice = self.template.get()
        if choice == 'Custom':
            return
        if not self.commit_zone(False):
            return
        if not messagebox.askyesno('Change divisions',
                'Change the composition? Stops assigned to removed divisions must first be reassigned or removed.',
                parent=self.w):
            return
        try:
            room = self.read_room()
            if choice in STANDARD_COMPOSITIONS:
                # Preserve the source positions and gains of all retained divisions.
                zones = composition_zones(room, STANDARD_COMPOSITIONS[choice], self.zones)
            else:
                # Explicit acoustic templates retain their historical placement rules.
                kind = {'Main case (2 zones)': 'single', 'Gallery (6 zones)': 'gallery',
                        'Classical (8 zones)': 'classical',
                        'Gallery + chancel (8 zones)': 'antiphonal'}[choice]
                zones = standard_zones(room, kind)
            self.zones = list(zones)
            self.selected = None
            self.refresh_zones()
        except Exception as e:
            self.error(e)

    def remove_zone(self):
        if self.selected is None:
            return
        if len(self.zones) <= 2:
            self.error('At least one division is required')
            return
        division, _ = split_zone(self.selected)
        if not messagebox.askyesno('Remove division', f'Remove both C and C-sharp zones of {division}?', parent=self.w):
            return
        self.zones = [z for z in self.zones if split_zone(z.id)[0] != division]
        self.selected = None
        self.refresh_zones()

    def draw(self):
        if not hasattr(self, 'canvas') or not hasattr(self, 'room'):
            return
        c = self.canvas
        c.delete('all')
        w = max(c.winfo_width(), 100)
        h = max(c.winfo_height(), 100)
        try:
            rw = float(self.vars['width'].get())
            rd = float(self.vars['depth'].get())
            mx = float(self.vars['mx'].get())
            my = float(self.vars['my'].get())
        except (ValueError, KeyError):
            return
        if not (all(math.isfinite(v) for v in (rw, rd, mx, my)) and rw > 0 and rd > 0):
            return
        scale = min((w-55)/rw, (h-70)/rd)
        x0 = (w-rw*scale)/2
        y0 = (h-rd*scale)/2
        self.plan = (x0, y0, scale, rw, rd)
        c.create_rectangle(x0, y0, x0+rw*scale, y0+rd*scale, fill='#f1f1f1', outline='#aaaaaa', width=2)
        c.create_text(w/2, y0-14, text='Y = 0 / main-case wall')
        c.create_text(w/2, y0+rd*scale+14, text='Y = depth / opposite wall')
        for division in dict.fromkeys(split_zone(z.id)[0] for z in self.zones):
            pair = [z for z in self.zones if split_zone(z.id)[0] == division]
            if len(pair) == 2:
                c.create_line(*(v for z in pair for v in (x0+z.x*scale, y0+z.y*scale)), fill='#b8b8b8', dash=(3, 3))
        # Borrowed ranks may share a source centroid. Display one marker with
        # all corresponding names, rather than painting two labels on top.
        positions = {}
        for z in self.zones:
            positions.setdefault((z.x, z.y), []).append(z)
        for (zx, zy), group in positions.items():
            x = x0+zx*scale
            y = y0+zy*scale
            keys = [split_zone(z.id) for z in group]
            selected = any(z.id == self.selected for z in group)
            c.create_oval(x-6, y-6, x+6, y+6, fill='#222222' if selected else '#717171',
                          outline='black' if selected else '', width=2)
            left = zx < rw/2
            names = ' / '.join(division.title()+(' C' if side == 'c' else ' C#') for division, side in keys)
            c.create_text(x-9 if left else x+9, y, text=names, anchor='e' if left else 'w', fill='#303030')
        x = x0+mx*rw*scale
        y = y0+my*rd*scale
        c.create_rectangle(x-5, y-5, x+5, y+5, fill='#454545', outline='')
        c.create_text(x+9, y, text='Listener', anchor='w')

    def move_zone(self, e):
        if not self.selected or not hasattr(self, 'plan'):
            return
        x, y, s, w, d = self.plan
        if x <= e.x <= x+s*w and y <= e.y <= y+s*d:
            self.zvars['x'].set(round(max(.05, min(w-.05, (e.x-x)/s)), 3))
            self.zvars['y'].set(round(max(.05, min(d-.05, (e.y-y)/s)), 3))
            self.commit_zone()

    def apply(self):
        if not self.commit_zone(False):
            return
        try:
            r = self.read_room()
            name = self.preset.get()
            retained = name == self.layout.preset and r == self.layout.room
            if not retained and (name not in preset_names() or r != load_preset(name)):
                name = 'Custom'
            layout = Layout(r, tuple(self.zones), name, float(self.stereo_width.get()))
            self.on_apply(layout.validate())
            self.w.destroy()
        except Exception as e:
            self.error(e)

    def error(self, e):
        messagebox.showerror('VibeVerb layout', str(e), parent=self.w)
