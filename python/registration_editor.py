"""Instrument registration and one-key preview workspace."""
from pathlib import Path
import tkinter as tk
from tkinter import ttk, filedialog, messagebox, simpledialog

import registration_dialogs
from audio_controller import AudioController, AudioWorkspace
from engine_utils import SAMPLE_RATE as SR
from gain_ui import db_to_gain, format_db, gain_to_db
from json_io import read_json
from offline_bridge import launch_offline
from organ_model import Organ, ORGAN_EXTENSION, ORGAN_FILETYPES, ORGAN_EXAMPLES, check_compass
from organ_editor import edit_layout
from pitch import note_name
from section_stop import Stop
from stop_audio import StopAudio
from ui_common import configure_style, PianoKeyboard, PreviewWetControl

try:
    import sounddevice as sd
except ImportError:
    sd = None

ROOT = Path(__file__).resolve().parent
# Larger blocks reduce Python scheduling overhead for full registrations.
ORGAN_BLOCK = 1024


class OrganBuilder(AudioWorkspace):
    def __init__(self, root, *, embedded=False, keyboard_parent=None, transport=None):
        self.root = root
        self.embedded = embedded
        self.keyboard_parent = keyboard_parent
        if not embedded:
            configure_style(root)
            root.title('VibeOrgan Studio — Organ Builder')
            root.geometry('1050x700')
            root.minsize(780, 570)
        self.organ = Organ()
        self.on_document_change = lambda: None
        self.audio = StopAudio(SR, self.organ.layout)
        self.transport = transport or AudioController()
        self.midi = 69
        self.playing = False
        self.dirty = False
        self.name = tk.StringVar(value=self.organ.name)
        self.master = tk.StringVar(value=format_db(self.organ.master))
        self.zone = tk.StringVar()
        self.manual = tk.StringVar(value=self.organ.layout.divisions[0])
        self.status = tk.StringVar(value='Import stops or open an organ example')
        self.room = tk.StringVar()
        frame = ttk.Frame(root, padding=10)
        frame.pack(fill='both', expand=True)
        self._build_header(frame)
        self._build_footer(frame)
        self._build_registration(frame)
        self.name.trace_add('write', lambda *_: setattr(self, 'dirty', True))
        self.refresh()
        self.dirty = False
        self.after = root.after(150, self.poll)
        if not embedded:
            root.protocol('WM_DELETE_WINDOW', self.close)
        if not embedded:
            actions = ttk.Frame(frame)
            actions.pack(fill='x', before=frame.winfo_children()[0])
            ttk.Button(actions, text='MIDI Offline…', command=self.open_offline, style='Accent.TButton').pack(side='left')

    def _build_header(self, parent):
        top = ttk.Frame(parent)
        top.pack(fill='x')
        if not self.embedded:
            ttk.Label(top, text='Organ Builder', style='Title.TLabel').pack(side='left')
        else:
            ttk.Label(top, text='Instrument', style='Section.TLabel').pack(side='left')
        for text, command in (('Save organ…', self.save), ('Open organ…', self.open), ('New', self.new)):
            ttk.Button(top, text=text, command=command).pack(side='right', padx=3)
        row = ttk.Frame(parent)
        row.pack(fill='x', pady=8)
        ttk.Label(row, text='Organ name').pack(side='left')
        ttk.Entry(row, textvariable=self.name).pack(side='left', fill='x', expand=True, padx=4)
        ttk.Button(row, text='Couplers…', command=self.edit_couplers).pack(side='right', padx=4)
        ttk.Button(row, text='Divisions / acoustics…', command=self.edit_acoustics).pack(side='right')
        ttk.Label(parent, textvariable=self.room, style='Section.TLabel').pack(anchor='w', pady=4)

    def current_snapshot(self):
        """Validate pending header edits and take a portable document snapshot."""
        data = self.organ.encode()
        data['name'] = self.name.get()
        if self.master.get() != format_db(self.organ.master):
            data['master_gain'] = db_to_gain(self.master.get(), 16.)
        return Organ.decode(data)

    def open_offline(self):
        """Transfer the current document, not its last saved version."""
        try:
            snapshot = self.current_snapshot()
            if not snapshot.registration:
                raise ValueError('Add at least one stop before opening MIDI Offline')
            self.release()
            self.close_transport()
            launch_offline(snapshot)
            self.status.set('MIDI Offline launched with a copy of the current organ')
        except Exception as exc:
            self.error(exc)

    def _build_footer(self, parent):
        footer = ttk.Frame(parent)
        footer.pack(side='bottom', fill='x')
        row = ttk.Frame(footer)
        row.pack(fill='x', pady=6)
        ttk.Label(row, text='Organ master (dB)').pack(side='left')
        ttk.Entry(row, textvariable=self.master, width=9).pack(side='left', padx=5)
        ttk.Button(row, text='Set', command=self.set_master).pack(side='left')
        ttk.Button(row, text='Audio…', command=self.audio_settings).pack(side='left', padx=4)
        ttk.Button(row, text='Compass…', command=self.edit_compass).pack(side='left')
        ttk.Button(row, text='Wind…', command=self.edit_wind).pack(side='left', padx=4)
        if not self.embedded:
            ttk.Button(row, text='Tuning…', command=self.tuning_settings).pack(side='left')
            ttk.Button(row, text='Release', command=self.release).pack(side='right')
        self.meter = ttk.Label(row, text='')
        self.meter.pack(side='right', padx=10)
        ttk.Label(footer, textvariable=self.status).pack(anchor='w')
        keyboard_host = self.keyboard_parent or footer
        if self.embedded:
            preview_row = ttk.Frame(keyboard_host)
            preview_row.pack(fill='x')
            self.release_button = ttk.Button(preview_row, text='Release', command=self.release)
            self.release_button.pack(side='right')
            ttk.Button(preview_row, text='Tuning…', command=self.tuning_settings).pack(side='right', padx=4)
            ttk.Label(preview_row, text='Play division').pack(side='left')
            self.manual_combo = ttk.Combobox(preview_row, textvariable=self.manual, state='readonly', width=12)
            self.manual_combo.pack(side='left', padx=4)
            self.manual_combo.bind('<<ComboboxSelected>>', self.change_manual)
        self.wet_control = PreviewWetControl(keyboard_host, self.organ.layout.room.wet,
                                             self.audio.set_preview_wet)
        self.wet_control.pack(fill='x', pady=(2, 0))
        self.keyboard = PianoKeyboard(keyboard_host, self.key, compact=self.embedded)
        self.keyboard.pack(fill='x')
        if not self.embedded:
            self.manual_combo = ttk.Combobox(row, textvariable=self.manual, state='readonly', width=12)
            self.manual_combo.pack(side='left', padx=4)
            self.manual_combo.bind('<<ComboboxSelected>>', self.change_manual)
        self.show_keys()

    def show_keys(self):
        lo, hi = self.organ.compass(self.manual.get())
        self.midi = min(hi, max(lo, self.midi))
        self.keyboard.show(self.midi, self.playing, range(lo, hi+1))

    def change_manual(self, event=None):
        self.release()
        self.keyboard.reveal(self.midi)
        self.status.set(f'Playing division: {self.manual.get()}')

    def _build_registration(self, parent):
        body = ttk.LabelFrame(parent, text='Registration — shared C / C-sharp zones', padding=6)
        body.pack(fill='both', expand=True)
        row = ttk.Frame(body)
        row.pack(side='bottom', fill='x', pady=5)
        for title, command in (('Import stops…', self.import_stops),
                               ('Enable / disable', self.toggle), ('Remove', self.remove)):
            ttk.Button(row, text=title, command=command).pack(side='left', padx=(0, 4))
        ttk.Label(row, text='Assign division').pack(side='left', padx=(12, 3))
        self.combo = ttk.Combobox(row, textvariable=self.zone, state='readonly', width=16)
        self.combo.pack(side='left')
        self.combo.bind('<<ComboboxSelected>>', self.assign)
        self.tree = ttk.Treeview(body, columns=('on', 'name', 'zone', 'gain'),
                                 show='headings', selectmode='browse')
        for key, title, width in (('on', 'Enabled', 80), ('name', 'Stop', 300),
                                  ('zone', 'Division', 160), ('gain', 'Stop dB', 80)):
            self.tree.heading(key, text=title)
            self.tree.column(key, width=width, stretch=key == 'name')
        bar = ttk.Scrollbar(body, orient='vertical', command=self.tree.yview)
        self.tree.configure(yscrollcommand=bar.set)
        bar.pack(side='right', fill='y')
        self.tree.pack(fill='both', expand=True)
        self.tree.bind('<<TreeviewSelect>>', self.select)
        self.tree.bind('<Double-1>', self.double_click)

    def edit_couplers(self):
        registration_dialogs.edit_couplers(self.root, self.organ, self._apply_couplers)

    def _apply_couplers(self, organ, selected):
        self.release()
        organ.set_couplers(selected)
        self.dirty = True
        self.refresh()
        self.status.set(f'{len(selected)} active couplers')

    def edit_compass(self):
        division = self.manual.get()
        lo, hi = self.organ.compass(division)
        low = simpledialog.askinteger('Division compass', 'Lowest MIDI key (0–127)',
                                      initialvalue=lo, minvalue=0, maxvalue=127, parent=self.root)
        if low is None:
            return
        high = simpledialog.askinteger('Division compass', 'Highest MIDI key (0–127)',
                                       initialvalue=max(low, hi), minvalue=low, maxvalue=127, parent=self.root)
        if high is not None:
            self.release()
            self.organ.compasses[division] = check_compass((low, high))
            self.dirty = True
            self.show_keys()
            self.keyboard.reveal(self.midi)

    def audio_settings(self):
        registration_dialogs.edit_audio_output(
            self.root, sd, SR, self.device, self.blocksize, self._apply_audio_output, self.error
        )

    def _apply_audio_output(self, device, blocksize):
        self.release()
        self.close_transport()
        self.device, self.blocksize = device, blocksize
        self.audio.reset_output()
        self.status.set(f'Audio ready: {self.blocksize} samples at {SR} Hz')

    def tuning_settings(self):
        registration_dialogs.edit_preview_tuning(
            self.root, self.audio.a4, self.audio.temperament, self._apply_tuning, self.error
        )

    def _apply_tuning(self, value, temperament):
        self.release()
        self.close_transport()
        self.audio.set_tuning(value, temperament)
        self.status.set(f'Preview: A4 {value:.1f} Hz — {temperament}')

    def edit_wind(self):
        registration_dialogs.edit_wind_supply(
            self.root, tuple(self.organ.layout.divisions), self.organ.wind_supply,
            self._apply_wind, self.error,
        )

    def _apply_wind(self, wind_supply):
        self.organ.wind_supply = wind_supply
        self.release()
        self.dirty = True
        self.status.set('Wind supply updated')

    def edit_acoustics(self):
        edit_layout(self.root, self.organ.layout, self.set_layout)

    def double_click(self, event):
        item = self.tree.identify_row(event.y)
        if item:
            self.tree.selection_set(item)
            self.toggle()

    def error(self, e):
        messagebox.showerror('Organ Builder', str(e), parent=self.root)
    def index(self):
        return int(self.tree.selection()[0]) if self.tree.selection() else None
    def select(self, event=None):
        i = self.index()
        self.zone.set(self.organ.registration[i].stop.division_id if i is not None else '')
    def refresh(self):
        i = self.index()
        self.tree.delete(*self.tree.get_children())
        for j, entry in enumerate(self.organ.registration):
            stop = entry.stop
            self.tree.insert('', 'end', iid=str(j), values=(
                'Yes' if entry.enabled else 'No', stop.name, stop.division_id, format_db(stop.master)))
        if self.organ.registration:
            self.tree.selection_set(str(min(i or 0, len(self.organ.registration)-1)))
        divisions = self.organ.layout.divisions
        self.combo.configure(values=divisions)
        self.select()
        self.manual_combo.configure(values=divisions)
        if self.manual.get() not in divisions:
            self.manual.set(divisions[0])
        self.show_keys()
        self.room.set(f'{self.organ.layout.preset}  •  {len(self.organ.layout.zones)} configured zones  •  {len(self.organ.registration)} stops  •  {len(self.organ.couplers)} couplers')
    def set_layout(self, layout):
        self.organ.validate_layout(layout)
        if layout == self.organ.layout or not self.organ.layout.differs_only_in_width(layout):
            self.release()
        self.audio.set_layout(layout)
        self.organ.set_layout(layout)
        self.wet_control.update_room(layout.room.wet)
        self.dirty = True
        self.refresh()
        self.on_document_change()
    def import_stops(self):
        paths = filedialog.askopenfilenames(parent=self.root, title='Import organ stops', filetypes=[('Organ stop', '*.stop.json')], initialdir=str(ROOT.parent / 'examples'/'stops'))
        try:
            if paths:
                self.organ.add_stops((Stop.decode(read_json(path)) for path in paths), enabled=False)
                self.dirty = True
        except Exception as e:
            self.error(e)
        self.release()
        self.refresh()
    def toggle(self):
        i = self.index()
        if i is not None:
            self.organ.registration[i].enabled = not self.organ.registration[i].enabled
            self.dirty = True
            self.release()
            self.refresh()
    def remove(self):
        i = self.index()
        if i is not None:
            self.organ.remove_stop(i)
            self.dirty = True
            self.release()
            self.refresh()
    def assign(self, event=None):
        i = self.index()
        if i is not None:
            self.organ.assign_division(i, self.zone.get())
            self.dirty = True
            self.release()
            self.refresh()
    def set_master(self):
        try:
            value = self.organ.master if self.master.get() == format_db(self.organ.master) else db_to_gain(self.master.get(), 16.)
            self.dirty = self.dirty or value != self.organ.master
            self.organ.master = value
            self.audio.levels(value)
            self.master.set(format_db(value))
            return True
        except Exception as e:
            self.error(e)
            return False
    def key(self, m):
        if m == self.midi and self.playing:
            self.release()
            return
        lo, hi = self.organ.compass(self.manual.get())
        if not lo <= m <= hi:
            return
        try:
            if sd is None:
                raise ValueError('Install sounddevice for real-time playback')
            if not self.set_master():
                return
            self.transport.recover(self)
            n = self.audio.publish_registration(self.organ, m, division=self.manual.get())
            if not n:
                self.release()
                targets = self.organ.sounding_divisions(m, self.manual.get())
                self.status.set('No audible pipes in ' + ', '.join(targets) + ' — check active stops and couplers')
                return
            self.transport.start(self, sd, self.audio.callback)
            self.midi = m
            self.playing = True
            self.status.set(f'{self.manual.get()} • {note_name(m)} — {n} pipes • {"C-sharp" if m%2 else "C"} side')
            self.show_keys()
        except Exception as e:
            self.release()
            self.error(e)
    def release(self):
        self.audio.release()
        self.playing = False
        self.show_keys()
        self.status.set('Released')
    def confirm(self):
        pending = self.master.get() != format_db(self.organ.master)
        return not (self.dirty or pending) or messagebox.askyesno(
            'Unsaved organ', 'Discard unsaved changes?', parent=self.root)
    def adopt(self, o):
        self.release()
        self.audio.set_layout(o.layout)
        self.wet_control.update_room(o.layout.room.wet)
        self.organ = o
        self.manual.set(o.layout.divisions[0])
        self.name.set(o.name)
        self.master.set(format_db(o.master))
        self.refresh()
        self.dirty = False
        self.on_document_change()
    def new(self):
        if self.confirm():
            self.adopt(Organ())
    def open(self):
        path = filedialog.askopenfilename(parent=self.root, title='Open organ', filetypes=ORGAN_FILETYPES, initialdir=str(ORGAN_EXAMPLES))
        if path:
            try:
                o = Organ.load(path)
                # The Organ workspace always opens with every stop off.
                for entry in o.registration:
                    entry.enabled = False
                if self.confirm():
                    self.adopt(o)
            except Exception as e:
                self.error(e)
    def save(self):
        if not self.set_master():
            return
        try:
            self.organ.name = self.name.get()
            path = filedialog.asksaveasfilename(parent=self.root, title='Save organ', defaultextension=ORGAN_EXTENSION, filetypes=ORGAN_FILETYPES)
            if path:
                self.organ.save(path)
                self.dirty = False
                self.status.set('Organ saved')
        except Exception as e:
            self.error(e)
    def poll(self):
        warning = ' CLIPPING' if self.audio.clipping else ''
        if self.audio.underflows:
            warning += f' | {self.audio.underflows} underruns'
        self.meter.configure(text=f'{gain_to_db(self.audio.peak):.1f} dBFS'+warning)
        if self.audio.last_error:
            self.playing = False
            self.show_keys()
            self.status.set('Audio error: '+self.audio.last_error)
        elif self.audio.status:
            self.status.set(self.audio.status)
            self.audio.status = ''
        self.after = self.root.after(150, self.poll)
    def shutdown(self):
        self.root.after_cancel(self.after)
        self.close_transport()

    def reset_transport(self):
        self.audio.discard()
        self.playing = False
        self.show_keys()

    def close(self):
        if not self.confirm():
            return
        self.shutdown()
        self.root.destroy()

