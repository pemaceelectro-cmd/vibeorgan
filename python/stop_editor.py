"""Section-first stop workspace embedded in VibeOrgan Studio."""
import tkinter as tk
from tkinter import ttk, filedialog, messagebox
from pathlib import Path
import math
from json_io import read_json
from engine_utils import SAMPLE_RATE as SR, BLOCK_SIZE as BLOCK
import numpy as np
import bank_io as io
from gain_ui import db_to_gain, format_db, gain_to_db
from stop_io import MAX_GAIN, EXTENSION, stop_path, check_detune
from pitch import FOOTAGES, midi_freq
from section_stop import Stop
from organ_model import Organ
from stop_audio import StopAudio
from pitch import note_name
from ui_common import configure_style, PianoKeyboard, PreviewWetControl, PAPER, GRAPHITE, SUNKEN
try:
    import sounddevice as sd
except ImportError:
    sd = None

from audio_controller import AudioController, AudioWorkspace

class StopBuilder(AudioWorkspace):
    def __init__(self, root, *, embedded=False, keyboard_parent=None, organ_context=None, transport=None):
        self.root = root
        self.embedded = embedded
        self.keyboard_parent = keyboard_parent
        if not embedded:
            configure_style(root)
            root.title('VibeOrgan Studio — Stop Builder')
            root.geometry('1160x850')
            root.minsize(800, 760)
        self.model = Stop()
        self.start = 0
        self.midi = 69
        self.playing = False
        self.transport = transport or AudioController()
        self.closed = False
        self.dirty = False
        self.organ = Organ() if organ_context is None else organ_context
        self.audio = StopAudio(SR, self.organ.layout)
        self.zone_var = tk.StringVar(value=self.model.division_id)
        self.region_snapshot = None
        self.pipe_snapshot = None
        self.key_snapshot = None
        self.deleted_section = None
        self.name = tk.StringVar(value=self.model.name)
        self.section_var = tk.StringVar()
        self.grid_var = tk.StringVar(value='Octave (12)')
        self.break_var = tk.StringVar()
        self.region_db = tk.StringVar(value='0')
        self.pipe_db = tk.StringVar(value='0')
        self.key_db = tk.StringVar(value='0')
        self.decay_db = tk.StringVar(value='0')
        self.span = tk.StringVar(value='Octave (12)')
        self.master_db = tk.StringVar(value='0')
        self.status = tk.StringVar(value='Import voices to start')
        self.pitch = tk.StringVar()
        base = ttk.Frame(root, padding=8)
        base.pack(fill='both', expand=True)
        self._build_header(base)
        footer = ttk.Frame(base)
        footer.pack(side='bottom', fill='x')
        self._build_breaks(base)
        self._build_pipe_lists(base)
        self._build_footer(footer)
        self.refresh_all()
        self.dirty = False
        if not embedded:
            root.protocol('WM_DELETE_WINDOW', self.close)
        self.refresh_id = root.after(100, self.refresh)

    def _build_header(self, base):
        top = ttk.Frame(base)
        top.pack(fill='x')
        if not self.embedded:
            ttk.Label(top, text='Stop Builder', style='Title.TLabel').pack(side='left')
        for label, cmd in [('Save stop…', self.save), ('Open stop…', self.open), ('New', self.new)]:
            ttk.Button(top, text=label, command=cmd).pack(side='right', padx=2)
        ttk.Label(top, text='Name').pack(side='left', padx=(12, 3))
        ttk.Entry(top, textvariable=self.name, width=20).pack(side='left', fill='x', expand=True)
        self.name.trace_add('write', lambda *_:setattr(self, 'dirty', True))

    def _build_breaks(self, base):
        breaks = ttk.LabelFrame(base, text='Breaks / keyboard sections', padding=5)
        breaks.pack(fill='x', pady=3)
        a = ttk.Frame(breaks)
        a.pack(fill='x')
        ttk.Label(a, text='Current section').pack(side='left')
        self.section_combo = ttk.Combobox(a, textvariable=self.section_var, state='readonly', width=30)
        self.section_combo.pack(side='left', padx=5, fill='x', expand=True)
        self.section_combo.bind('<<ComboboxSelected>>', self.select_section)
        nav = ttk.Frame(breaks)
        nav.pack(fill='x', pady=(4, 0))
        self.prev_section_button = ttk.Button(nav, text='‹ Previous', command=lambda:self.step_section(-1))
        self.prev_section_button.pack(side='left')
        self.next_section_button = ttk.Button(nav, text='Next ›', command=lambda:self.step_section(1))
        self.next_section_button.pack(side='left', padx=3)
        self.remove_break_button = ttk.Button(nav, text='Remove break…' if self.embedded else 'Remove selected break…', command=self.remove_break)
        self.remove_break_button.pack(side='left', padx=5)
        self.undo_break_button = ttk.Button(nav, text='Undo' if self.embedded else 'Undo removal', command=self.undo_break)
        self.undo_break_button.pack(side='left')
        self.clear_section_button = ttk.Button(nav, text='Clear pipes…', command=self.clear_section)
        self.clear_section_button.pack(side='left', padx=4)
        b = ttk.Frame(breaks)
        if not self.embedded:
            b.pack(fill='x', pady=(4, 0))
        ttk.Label(b, text='New break').pack(side='left')
        grid = ttk.Combobox(b, textvariable=self.grid_var, values=('Octave (12)', 'Half octave (6)', 'Chromatic (1)'), state='readonly', width=16)
        grid.pack(side='left', padx=4)
        grid.bind('<<ComboboxSelected>>', lambda e:self.update_break_choices())
        self.break_combo = ttk.Combobox(b, textvariable=self.break_var, state='readonly', width=15)
        self.break_combo.pack(side='left', padx=4)
        self.add_break_button = ttk.Button(b, text='Add empty break', command=self.add_break)
        self.add_break_button.pack(side='left')
        ttk.Label(b, text='New sections start empty.').pack(side='left', padx=8)
        self.overview = tk.Canvas(breaks, height=24, highlightthickness=0, background=SUNKEN)
        if not self.embedded:
            self.overview.pack(fill='x', pady=(4, 0))
        self.overview.bind('<Configure>', lambda e:self.draw_overview())
        self.overview.bind('<Button-1>', self.overview_click)
        if self.embedded:
            def toggle_details():
                if b.winfo_manager():
                    b.pack_forget()
                    self.overview.pack_forget()
                    detail.configure(text='New break…')
                else:
                    b.pack(fill='x', pady=(4, 0))
                    self.overview.pack(fill='x', pady=(4, 0))
                    detail.configure(text='Hide tools')
            detail = ttk.Button(a, text='New break…', command=toggle_details)
            detail.pack(side='right')

    def _build_pipe_lists(self, base):
        body = ttk.Panedwindow(base, orient='horizontal')
        body.pack(fill='both', expand=True)
        left = ttk.LabelFrame(body, text='1. Available voices', padding=4)
        right = ttk.LabelFrame(body, text='2. Pipes in current section', padding=4)
        body.add(left, weight=1)
        body.add(right, weight=1)
        def tree(parent, columns):
            fr = ttk.Frame(parent)
            fr.pack(fill='both', expand=True)
            t = ttk.Treeview(fr, columns=tuple(c[0] for c in columns), show='headings', selectmode='browse', height=4 if self.embedded else 6)
            for k, label, w in columns:
                t.heading(k, text=label)
                t.column(k, width=w, minwidth=38, stretch=k == 'name', anchor='w' if k == 'name' else 'center')
            y = ttk.Scrollbar(fr, orient='vertical', command=t.yview)
            x = ttk.Scrollbar(fr, orient='horizontal', command=t.xview)
            t.configure(yscrollcommand=y.set, xscrollcommand=x.set)
            fr.rowconfigure(0, weight=1)
            fr.columnconfigure(0, weight=1)
            t.grid(row=0, column=0, sticky='nsew')
            y.grid(row=0, column=1, sticky='ns')
            x.grid(row=1, column=0, sticky='ew')
            return t
        left_controls = ttk.Frame(left)
        left_controls.pack(side='bottom', fill='x')
        transfer = ttk.Frame(left)
        transfer.pack(side='top' if self.embedded else 'bottom', fill='x')
        pipe_actions = ttk.Frame(right)
        pipe_actions.pack(side='top' if self.embedded else 'bottom', fill='x')
        right_controls = ttk.Frame(right)
        right_controls.pack(side='bottom', fill='x')
        self.library_tree = tree(left, [('name', 'Voice', 150), ('type', 'Model', 52), ('ratio', 'Footage', 75)])
        self.pipe_tree = tree(right, [('name', 'Pipe', 115), ('ratio', 'Footage', 70), ('detune', 'Cents', 55), ('gain', 'Pipe dB', 60), ('trim', 'Key dB', 60), ('freq', 'Hz / status', 85)])
        l = ttk.Frame(transfer if self.embedded else left_controls)
        l.pack(fill='x', pady=2)
        ttk.Button(l, text='Import voices…', command=self.import_voices).pack(side='left')
        ttk.Button(l, text='Remove voice', command=self.remove_voice).pack(side='left', padx=3)
        self.add_pipe_button = ttk.Button(transfer, text='Add selected voice  →', command=self.add_pipe, style='Accent.TButton')
        self.add_pipe_button.pack(fill='x', pady=3)
        ttk.Label(left_controls, text='Double-click or drag a voice to add it.', wraplength=250, justify='left').pack(anchor='w')
        self.library_tree.bind('<Double-1>', lambda e:self.add_pipe(self.library_tree.identify_row(e.y)) if self.library_tree.identify_row(e.y) else None)
        self.drag_id = None
        self.drag_xy = None
        self.library_tree.bind('<ButtonPress-1>', self.drag_begin, add='+')
        self.library_tree.bind('<ButtonRelease-1>', self.drag_end, add='+')
        rr = ttk.Frame(pipe_actions)
        rr.pack(fill='x', pady=2)
        ttk.Button(rr, text='Remove', width=7, command=self.remove_pipe).pack(side='left')
        ttk.Button(rr, text='Up', width=4, command=lambda:self.move(-1)).pack(side='left', padx=2)
        ttk.Button(rr, text='Down', width=5, command=lambda:self.move(1)).pack(side='left')
        self.detune_button = ttk.Button(rr, text='Fine tuning…', width=12, command=self.detune_dialog)
        self.detune_button.pack(side='left', padx=3)
        self.pipe_tree.bind('<<TreeviewSelect>>', self.select_pipe)
        self.pipe_tree.bind('<Double-1>', lambda e:self.pipe_entry.focus_set() if self.pipe_tree.identify_row(e.y) else None)
        self.pipe_tree.bind('<Delete>', lambda e:self.remove_pipe() if self.pipe_tree.selection() else None)
        gain = ttk.LabelFrame(right_controls, text='Volumes (dB)', padding=4)
        gain.pack(fill='x')
        gain.columnconfigure((0, 1, 2), weight=1)
        def field(parent, column, label, var, cmd):
            fr = ttk.Frame(parent)
            fr.grid(row=0, column=column, sticky='ew', padx=2)
            ttk.Label(fr, text=label).pack(anchor='w')
            ent = ttk.Entry(fr, textvariable=var, width=7)
            ent.pack(side='left', fill='x', expand=True)
            ent.bind('<Return>', lambda e:cmd())
            ttk.Button(fr, text='Set', width=4, command=cmd).pack(side='left', padx=(2, 0))
            return ent
        self.region_entry = field(gain, 0, 'Section gain', self.region_db, self.apply_master)
        self.pipe_entry = field(gain, 1, 'Pipe gain', self.pipe_db, self.apply_master)
        self.key_entry = field(gain, 2, 'Key trim', self.key_db, self.apply_master)
        quick = ttk.Frame(gain)
        quick.grid(row=1, column=0, columnspan=3, sticky='w', pady=(3, 0))
        ttk.Label(quick, text='Pipe:').pack(side='left')
        for label, delta in [('−3 dB', -3), ('+3 dB', 3), ('Mute', None), ('Reset', 0)]:
            ttk.Button(quick, text=label, width=6, command=lambda d=delta:self.quick_pipe_gain(d)).pack(side='left', padx=2)
        ttk.Button(quick, text='Reset key', command=self.reset_key_gain).pack(side='left', padx=2)

    def _build_footer(self, footer):
        globalrow = ttk.Frame(footer)
        globalrow.pack(fill='x', pady=3)
        ttk.Label(globalrow, text='Master (dB)').pack(side='left')
        ent = ttk.Entry(globalrow, textvariable=self.master_db, width=7)
        ent.pack(side='left', padx=3)
        ent.bind('<Return>', lambda e:self.apply_master())
        ttk.Button(globalrow, text='Set', width=4, command=self.apply_master).pack(side='left')
        ttk.Label(globalrow, text='Division').pack(side='left', padx=(4, 0))
        self.zone_combo = ttk.Combobox(globalrow, textvariable=self.zone_var, state='readonly', width=12)
        self.zone_combo.pack(side='left', padx=3)
        self.zone_combo.bind('<<ComboboxSelected>>', self.change_zone)
        self.refresh_zones()
        dec = ttk.Frame(globalrow)
        dec.pack(side='right')
        ttk.Label(dec, text='Decay (dB/oct)').pack(side='left')
        ttk.Entry(dec, textvariable=self.decay_db, width=6).pack(side='left', padx=3)
        ttk.Combobox(dec, textvariable=self.span, values=('Octave (12)', 'Half octave (6)'), state='readonly', width=11).pack(side='left')
        ttk.Button(dec, text='Set', width=4, command=self.apply_decay).pack(side='left', padx=3)
        keyboard = (ttk.Frame(self.keyboard_parent, padding=2) if self.keyboard_parent is not None else ttk.LabelFrame(footer, text='Preview keyboard', padding=6))
        keyboard.pack(fill='x', pady=(2, 0))
        keybar = ttk.Frame(keyboard)
        keybar.pack(fill='x')
        self.release_button = ttk.Button(keybar, text='Stop sound', command=self.stop)
        self.release_button.pack(side='right')
        self.audition = tk.BooleanVar(value=True)
        self.audition_button = ttk.Checkbutton(keybar, text='Audition keys', variable=self.audition, command=lambda:self.stop() if not self.audition.get() else None)
        self.audition_button.pack(side='right', padx=8)
        ttk.Label(keybar, textvariable=self.pitch).pack(side='left', fill='x', expand=True)
        self.wet_control = PreviewWetControl(keyboard, self.organ.layout.room.wet, self.audio.set_preview_wet)
        self.wet_control.pack(fill='x', pady=(2, 0))
        self.keyboard = PianoKeyboard(keyboard, self.key, compact=True)
        self.keyboard.pack(fill='x')
        mapping_frame = ttk.Frame(footer)
        mapping_frame.pack(fill='x')
        self.mapping_box = tk.Text(mapping_frame, height=1, wrap='word', font=('TkDefaultFont', 9), state='disabled')
        self.mapping_box.pack(side='left', fill='x', expand=True)
        mapping_scroll = ttk.Scrollbar(mapping_frame, orient='vertical', command=self.mapping_box.yview)
        mapping_scroll.pack(side='right', fill='y')
        self.mapping_box.configure(yscrollcommand=mapping_scroll.set)
        status_frame = ttk.Frame(footer)
        status_frame.pack(fill='x')
        ttk.Label(status_frame, textvariable=self.status).pack(side='left')
        self.meter = ttk.Label(status_frame, text='Peak: -inf dBFS')
        self.meter.pack(side='right')

    def error(self, e):
        messagebox.showerror('Stop Builder', str(e), parent=self.root)
    def section(self):
        return self.model.sections[self.start]
    def selected_pipe(self):
        sel = self.pipe_tree.selection()
        if not sel:
            raise ValueError('Select a pipe on the right first')
        return self.section().pipes[int(sel[0])]
    def ratio_text(self, ratio):
        foot = next((k for k, v in FOOTAGES.items() if v == ratio), None)
        return f'{foot} / ×{ratio:g}' if foot else f'×{ratio:g}'
    def import_voices(self):
        paths = filedialog.askopenfilenames(parent=self.root, title='Import voices', filetypes=io.VOICE_FILETYPES, initialdir=str(Path(__file__).resolve().parent.parent/"examples"/"voices"))
        errors = []
        last = None
        for path in paths:
            try:
                last = self.model.import_voice(path)
                self.dirty = True
            except Exception as e:
                errors.append(f'{Path(path).name}: {e}')
        self.refresh_library(last)
        if errors:
            self.error('\n'.join(errors))
    def refresh_library(self, select=None):
        old = self.library_tree.selection()
        self.library_tree.delete(*self.library_tree.get_children())
        for k, r in self.model.library.items():
            self.library_tree.insert('', 'end', iid=k, values=((r.source.removesuffix(io.VOICE_EXTENSION) or r.name), r.kind, self.ratio_text(r.voice_ratio)))
        k = select if select is not None else old[0] if old else None
        if k is not None and self.library_tree.exists(k):
            self.library_tree.selection_set(k)
            self.library_tree.see(k)
    def remove_voice(self):
        try:
            sel = self.library_tree.selection()
            if not sel:
                return
            k = sel[0]
            discard_undo = self.deleted_section is not None and any(p.voice_id == k for p in self.deleted_section.pipes)
            if discard_undo and not messagebox.askyesno('Discard undo history', 'Removing this voice will also discard the last removed break. Continue?', parent=self.root):
                return
            self.model.remove_voice(k)
            if discard_undo:
                self.deleted_section = None
            self.dirty = True
            self.refresh_library()
            self.refresh_sections()
        except Exception as e:
            self.error(e)
    def drag_begin(self, e):
        self.drag_id = self.library_tree.identify_row(e.y)
        self.drag_xy = (e.x_root, e.y_root)
    def drag_end(self, e):
        k = self.drag_id
        xy = self.drag_xy
        self.drag_id = None
        self.drag_xy = None
        if not k or not xy or abs(e.x_root-xy[0])+abs(e.y_root-xy[1]) < 10:
            return
        t = self.pipe_tree
        x, y = t.winfo_rootx(), t.winfo_rooty()
        if x <= e.x_root < x+t.winfo_width() and y <= e.y_root < y+t.winfo_height():
            self.add_pipe(k)
    def add_pipe(self, k=None):
        try:
            sel = self.library_tree.selection()
            k = k if k is not None else sel[0] if sel else None
            if k is None:
                raise ValueError('Select an imported voice on the left')
            if any(p.voice_id == k for p in self.section().pipes):
                if not messagebox.askyesno('Duplicate pipe', 'Add another independent pipe using this same voice?', parent=self.root):
                    return
            if not self.finish_selection():
                return
            self.model.add_pipe(self.start, k)
            self.changed(select=len(self.section().pipes)-1)
        except Exception as e:
            self.error(e)
    def remove_pipe(self):
        try:
            if not self.finish_selection():
                return
            self.selected_pipe()
            i = int(self.pipe_tree.selection()[0])
            del self.section().pipes[i]
            self.changed(select=min(i, len(self.section().pipes)-1))
        except Exception as e:
            self.error(e)
    def move(self, step):
        try:
            sel = self.pipe_tree.selection()
            if not sel:
                return
            i = int(sel[0])
            j = i+step
            ps = self.section().pipes
            if not self.finish_selection():
                return
            if 0 <= j < len(ps):
                ps[i], ps[j] = ps[j], ps[i]
                self.changed(select=j)
        except Exception as e:
            self.error(e)
    def update_break_choices(self):
        step = 1 if self.grid_var.get().startswith('Chromatic') else 6 if self.grid_var.get().startswith('Half') else 12
        opts = [f'{m} — {note_name(m)}' for m in range(step, 128, step) if m not in self.model.sections]
        old = self.break_var.get()
        self.break_combo.configure(values=opts)
        self.break_var.set(old if old in opts else next((v for v in opts if int(v.split()[0]) >= self.midi), opts[-1] if opts else ''))
        self.add_break_button.configure(state='normal' if opts else 'disabled')
    def refresh_sections(self):
        opts = [f'{k} — {note_name(k)} to {note_name(self.model.end(k))} ({len(s.pipes)} pipes)' for k, s in sorted(self.model.sections.items())]
        self.section_combo.configure(values=opts)
        self.section_var.set(next(v for v in opts if int(v.split()[0]) == self.start))
        self.remove_break_button.configure(state='disabled' if self.start == 0 else 'normal')
        keys = sorted(self.model.sections)
        i = keys.index(self.start)
        self.prev_section_button.configure(state='normal' if i else 'disabled')
        self.next_section_button.configure(state='normal' if i < len(keys)-1 else 'disabled')
        self.undo_break_button.configure(state='normal' if self.deleted_section is not None and self.deleted_section.start not in self.model.sections else 'disabled')
        self.clear_section_button.configure(state='normal' if self.section().pipes else 'disabled')
        self.update_break_choices()
        self.draw_overview()
    def draw_overview(self):
        c = self.overview
        c.delete('all')
        w = max(c.winfo_width(), 1)
        for k, s in sorted(self.model.sections.items()):
            a = k*w/128
            b = (self.model.end(k)+1)*w/128
            c.create_rectangle(a, 0, b, 24, fill=GRAPHITE if k == self.start else '#c4c4c4' if s.pipes else '#e2e2e2', outline=PAPER)
            if b-a > 35:
                c.create_text((a+b)/2, 12, text=f'{note_name(k)} · {len(s.pipes)}', fill='white' if k == self.start else '#303030', font=('TkDefaultFont', 8))
    def overview_click(self, e):
        self.switch_section(self.model.section_at(min(127, max(0, int(e.x*128/max(1, self.overview.winfo_width()))))).start)
    def select_section(self, e=None):
        self.switch_section(int(self.section_var.get().split()[0]))
    def step_section(self, step):
        keys = sorted(self.model.sections)
        i = keys.index(self.start)+step
        if 0 <= i < len(keys):
            self.switch_section(keys[i])
    def switch_section(self, k, *, commit=True):
        if k == self.start:
            return True
        if commit and not self.finish_selection():
            self.refresh_sections()
            return False
        self.stop()
        self.start = k
        if not k <= self.midi <= self.model.end(k):
            self.midi = k
            self.scroll_key()
        self.refresh_all(select=0, refresh_library=False)
        return True
    def scroll_key(self):
        self.keyboard.reveal(self.midi)
    def add_break(self):
        try:
            if not self.finish_selection():
                return
            if not self.break_var.get():
                raise ValueError('No available break on this grid')
            k = int(self.break_var.get().split()[0])
            self.model.add_break(k)
            if self.deleted_section is not None and self.deleted_section.start == k:
                self.deleted_section = None
            self.dirty = True
            self.switch_section(k, commit=False)
            self.status.set('Empty section created. Add voices from the left.')
        except Exception as e:
            self.error(e)
    def remove_break(self):
        try:
            if self.start == 0:
                return
            if not messagebox.askyesno('Remove break', 'Remove this section and its pipe assignments? The preceding section will extend over its keys.', parent=self.root):
                return
            if not self.finish_selection():
                return
            self.stop()
            self.deleted_section = self.section()
            self.model.remove_break(self.start)
            self.start = self.model.section_at(self.midi).start
            self.dirty = True
            self.refresh_all(select=0)
            self.status.set('Break removed. The preceding section now covers its keys. Undo removal is available.')
        except Exception as e:
            self.error(e)
    def undo_break(self):
        try:
            section = self.deleted_section
            if section is None:
                return
            if section.start in self.model.sections:
                raise ValueError('A break already exists at that key')
            if any(p.voice_id not in self.model.library for p in section.pipes):
                raise ValueError('A required voice was removed from the library')
            if not self.finish_selection():
                return
            self.stop()
            self.model.sections[section.start] = section
            self.deleted_section = None
            self.dirty = True
            self.switch_section(section.start, commit=False)
            self.refresh_all(select=0)
            self.status.set('Break restored with its pipes, volumes and fine tuning')
        except Exception as e:
            self.error(e)
    def clear_section(self):
        if not self.section().pipes:
            return
        if not messagebox.askyesno('Clear section', 'Remove every pipe from this section? Imported voices remain in the library.', parent=self.root):
            return
        if not self.finish_selection():
            return
        self.section().pipes.clear()
        self.changed(select=0)
        self.status.set('Section emptied; library unchanged')
    def refresh_pipes(self, select=None):
        sel = self.pipe_tree.selection()
        i = select if select is not None else int(sel[0]) if sel else 0
        s = self.section()
        for iid in self.pipe_tree.get_children():
            if int(iid) >= len(s.pipes):
                self.pipe_tree.delete(iid)
        for j, p in enumerate(s.pipes):
            r = p
            resolved = p.resolve(self.midi, s.gain)
            values = ((r.source.removesuffix(io.VOICE_EXTENSION) or r.name), self.ratio_text(r.ratio), f'{p.detune_cents:+.2f}', f'{gain_to_db(p.gain):.1f}', f'{gain_to_db(r.curve[self.midi]):.1f}', resolved.reason or f'{resolved.frequency:.2f}')
            if self.pipe_tree.exists(str(j)):
                self.pipe_tree.item(str(j), values=values)
            else:
                self.pipe_tree.insert('', 'end', iid=str(j), values=values)
        if s.pipes and i >= 0:
            iid = str(min(i, len(s.pipes)-1))
            if self.pipe_tree.selection() != (iid,):
                self.pipe_tree.selection_set(iid)
            self.pipe_tree.see(iid)
        self.select_pipe()
    def finish_selection(self):
        """Commit pending gains to their original section, pipe and MIDI key."""
        try:
            self.commit_snapshot_volumes()
            return True
        except (ValueError, TypeError) as exc:
            self.error(exc)
            return False

    def gain_fields(self):
        """The displayed values belong to the saved selection, not the next one."""
        fields = [(self.master_db, self.model.master, lambda value: setattr(self.model, 'master', value))]
        if self.region_snapshot:
            section, old = self.region_snapshot
            fields.append((self.region_db, old, lambda value: setattr(section, 'gain', value)))
        if self.pipe_snapshot:
            pipe, old = self.pipe_snapshot
            fields.append((self.pipe_db, old, lambda value, target=pipe: setattr(target, 'gain', value)))
        if self.key_snapshot:
            key_pipe, midi, old = self.key_snapshot
            fields.append((self.key_db, old, lambda value: key_pipe.curve.__setitem__(midi, value)))
        return fields

    def commit_snapshot_volumes(self):
        # Validate all gain fields before mutating any object.
        fields = self.gain_fields()
        updates = [(var, setter, db_to_gain(var.get(), MAX_GAIN))
                   for var, old, setter in fields if var.get() != format_db(old)]
        for var, setter, value in updates:
            setter(value)
            var.set(format_db(value))
        if updates:
            self.dirty = True
            if self.region_snapshot:
                section = self.region_snapshot[0]
                self.region_snapshot = (section, section.gain)
            if self.pipe_snapshot:
                pipe = self.pipe_snapshot[0]
                self.pipe_snapshot = (pipe, pipe.gain)
            if self.key_snapshot:
                pipe, midi, _ = self.key_snapshot
                self.key_snapshot = (pipe, midi, pipe.curve[midi])
            if self.playing:
                if not self.audio.relevel(self.model.section_at(self.midi), self.midi,
                                          self.model.master, self.model.division_id):
                    self.preview()
            self.audio.levels(self.model.master)
        return bool(updates)

    def select_pipe(self, e=None):
        sel = self.pipe_tree.selection()
        p = self.section().pipes[int(sel[0])] if sel and int(sel[0]) < len(self.section().pipes) else None
        if e is not None and self.pipe_snapshot and p is not self.pipe_snapshot[0]:
            previous = self.pipe_snapshot[0]
            if not self.finish_selection():
                if previous in self.section().pipes:
                    self.pipe_tree.selection_set(str(self.section().pipes.index(previous)))
                return
            self.refresh_pipes()
            self.update_key()
            return
        self.detune_button.configure(state='normal' if p else 'disabled')
        ps = (p, p.gain) if p else ()
        ks = (p, self.midi, p.curve[self.midi]) if p else ()
        if ps != self.pipe_snapshot:
            self.pipe_db.set(format_db(p.gain) if p else '')
            self.pipe_snapshot = ps
        if ks != self.key_snapshot:
            self.key_db.set(format_db(p.curve[self.midi]) if p else '')
            self.key_snapshot = ks
    def refresh_all(self, select=None, refresh_library=True):
        if refresh_library:
            self.refresh_library()
        self.refresh_sections()
        s = self.section()
        snap = (s, s.gain)
        if snap != self.region_snapshot:
            self.region_db.set(format_db(s.gain))
            self.region_snapshot = snap
        self.refresh_pipes(select)
        self.update_key()
    def changed(self, select=None, levels=False):
        self.dirty = True
        self.refresh_all(select, refresh_library=False)
        if self.playing:
            section = self.model.section_at(self.midi)
            if not levels or not self.audio.relevel(section, self.midi, self.model.master, self.model.division_id):
                self.preview()
            else:
                count = sum(r.audible for r in section.resolve(self.midi))
                self.status.set(f'Playing {count} of {len(section.pipes)} pipes' if count else 'Key held — all pipes muted')
    def set_detune(self, cents):
        cents = check_detune(float(str(cents).replace(',', '.')))
        self.commit_volumes()
        p = self.selected_pipe()
        before = p.detune_cents
        p.detune_cents = cents
        if p.detune_cents != before:
            self.changed()

    def detune_dialog(self):
        try:
            p = self.selected_pipe()
        except Exception as e:
            self.error(e)
            return
        w = tk.Toplevel(self.root)
        w.title('Fine tuning / unison')
        w.transient(self.root.winfo_toplevel())
        w.grab_set()
        fr = ttk.Frame(w, padding=12)
        fr.pack(fill='both', expand=True)
        ttk.Label(fr, text=p.source or p.name, font=('TkDefaultFont', 11, 'bold')).pack(anchor='w')
        ttk.Label(fr, text='Pitch offset (cents), -50 to +50. Footage and voice bank stay unchanged.').pack(anchor='w', pady=6)
        val = tk.StringVar(value=format(p.detune_cents, '.12g'))
        row = ttk.Frame(fr)
        row.pack(fill='x')
        ent = ttk.Spinbox(row, from_=-50, to=50, increment=.1, textvariable=val, width=12)
        ent.pack(side='left')
        ent.focus_set()
        def apply(value=None):
            try:
                self.set_detune(val.get() if value is None else value)
                w.destroy()
            except Exception as e:
                messagebox.showerror('Fine tuning', str(e), parent=w)
        ttk.Button(row, text='Apply', style='Accent.TButton', command=apply).pack(side='left', padx=4)
        ttk.Button(row, text='Reset to 0', command=lambda:apply(0)).pack(side='left')
        ent.bind('<Return>', lambda e:apply())
        target = ttk.Label(fr)
        target.pack(anchor='w', pady=(4, 0))
        def show_target(*_):
            try:
                f, reason = p.target(self.midi, SR, float(val.get().replace(',', '.')))
                target.configure(text=f'{note_name(self.midi)}: target {f:.3f} Hz'+(f' — {reason}' if reason else ''))
            except ValueError:
                target.configure(text='Enter a valid pitch offset')
        val.trace_add('write', show_target)
        show_target()
        group = self.section().unisons(p)
        if len(group) > 1:
            ttk.Separator(fr).pack(fill='x', pady=10)
            ttk.Label(fr, text=f'Spread {len(group)} pipes of the same nominal footage (overwrites their offsets).').pack(anchor='w')
            row = ttk.Frame(fr)
            row.pack(fill='x', pady=4)
            spacing = tk.StringVar(value=format(min(4., math.floor(10000./(len(group)-1))/100.), '.2f'))
            ttk.Label(row, text='Spacing (cents)').pack(side='left')
            ttk.Entry(row, textvariable=spacing, width=8).pack(side='left', padx=5)
            def spread():
                try:
                    self.commit_volumes()
                    self.model.spread_unisons(self.start, p, float(spacing.get().replace(',', '.')))
                    self.changed()
                    w.destroy()
                except Exception as e:
                    messagebox.showerror('Fine tuning', str(e), parent=w)
            ttk.Button(row, text='Spread unisons', command=spread).pack(side='left')
            ttk.Label(fr, text='Example: 4 cents spacing → -2 / +2 for two pipes.').pack(anchor='w')
        ttk.Button(fr, text='Cancel', command=w.destroy).pack(anchor='e', pady=(8, 0))
        w.bind('<Escape>', lambda e:w.destroy())

    def quick_pipe_gain(self, delta):
        if not self.finish_selection():
            return
        try:
            p = self.selected_pipe()
            if delta is None:
                p.gain = 0.
            elif delta == 0:
                p.gain = 1.
            else:
                p.gain = min(MAX_GAIN, p.gain*10**(delta/20)) if p.gain else (1. if delta > 0 else 0.)
            self.pipe_snapshot = None
            self.changed(levels=True)
        except Exception as e:
            self.error(e)
    def reset_key_gain(self):
        if not self.finish_selection():
            return
        try:
            self.selected_pipe().curve[self.midi] = 1.
            self.key_snapshot = None
            self.changed(levels=True)
        except Exception as e:
            self.error(e)
    def apply_decay(self):
        if not self.finish_selection():
            return
        try:
            db = float(self.decay_db.get().replace(',', '.'))
            span = 6 if self.span.get().startswith('Half') else 12
            if not math.isfinite(db) or not 0 <= db <= 120:
                raise ValueError('Decay must be 0–120 dB/octave')
            curve = self.selected_pipe().curve
            end = self.model.end(self.start)+1
            notes = np.arange(self.midi, end)
            curve[self.midi:end] *= 10**(-db*np.clip(notes-self.midi, 0, span)/240)
            self.changed(levels=True)
        except Exception as e:
            self.error(e)
    def apply_master(self):
        try:
            self.commit_volumes()
            return True
        except (ValueError, TypeError) as exc:
            self.error(exc)
            return False

    def refresh_zones(self):
        keys = self.organ.layout.divisions
        self.zone_combo.configure(values=keys)
        self.zone_var.set(self.model.division_id)

    def change_zone(self, event=None):
        try:
            key = self.zone_var.get()
            self.organ.layout.require_division(key)
            self.audio.ensure_zone(self.organ.layout.zone_for(key, self.midi).id)
            self.model.division_id = key
            self.dirty = True
            if self.playing:
                self.preview()
            else:
                self.update_key()
        except Exception as e:
            self.error(e)
            self.refresh_zones()

    def set_context(self, organ):
        """Use the instrument's sole shared acoustic layout for this draft."""
        if self.audio.layout != organ.layout:
            self.audio.set_layout(organ.layout)
            self.playing = False
        self.organ = organ
        self.wet_control.update_room(organ.layout.room.wet)
        self.refresh_zones()
        if self.model.division_id not in organ.layout.divisions:
            self.audio.release()
            self.playing = False
            self.status.set('Choose a division available in this organ before auditioning')
        self.update_key()

    def update_key(self):
        self.keyboard.show(self.midi, self.playing)
        division = self.model.division_id
        zone_name = (self.organ.layout.zone_for(division, self.midi).name
                     if division in self.organ.layout.divisions else 'Division unavailable')
        self.pitch.set(f'{note_name(self.midi)} · MIDI {self.midi} · {midi_freq(self.midi):.2f} Hz · {zone_name[:25]}')
        info = []
        for r in self.model.resolve(self.midi):
            info.append(f'{r.pipe.name}: {r.reason}' if r.frequency is None else
                        f'{r.pipe.name}: {r.frequency:.2f} Hz target / {gain_to_db(r.output_gain):.1f} dB')
        self.mapping_box.configure(state='normal')
        self.mapping_box.delete('1.0', 'end')
        self.mapping_box.insert('1.0', '  |  '.join(info) or 'Empty section — add voices from the left')
        self.mapping_box.configure(state='disabled')
    def key(self, m):
        if not self.finish_selection():
            return
        if m == self.midi and self.playing:
            self.stop()
            return
        self.midi = m
        k = self.model.section_at(m).start
        if k != self.start:
            self.start = k
            self.refresh_all(select=0, refresh_library=False)
        else:
            self.refresh_pipes()
        if not self.audition.get():
            self.stop()
            return
        self.playing = True
        self.preview()
    def preview(self):
        if self.model.division_id not in self.organ.layout.divisions:
            self.playing = False
            self.audio.release()
            self.status.set('Choose a division available in this organ before auditioning')
            self.update_key()
            return
        try:
            self.transport.recover(self)
            self.playing = True
            voices, info = self.audio.prepare(self.model.section_at(self.midi), self.midi)
            if not voices:
                self.playing = False
                self.status.set('No audible pipes in this section')
            elif sd is None:
                self.playing = False
                self.status.set('Install sounddevice for audio playback')
            else:
                self.transport.start(self, sd, self.audio.callback)
            self.audio.publish(voices if self.playing else (), self.model.master,
                               self.model.division_id, midi=self.midi,
                               compass=self.organ.compass(self.model.division_id))
            if self.playing:
                self.status.set(f'Playing {len(voices)} of {len(self.section().pipes)} pipes — {self.organ.layout.zone_for(self.model.division_id,self.midi).name}')
        except Exception as e:
            self.playing = False
            self.audio.release()
            self.error(e)
        self.update_key()
    def stop(self):
        self.playing = False
        self.audio.release()
        self.status.set('Released')
        self.update_key()
    def pending_volumes(self):
        return any(var.get() != format_db(old) for var, old, _ in self.gain_fields())

    def commit_volumes(self):
        if self.commit_snapshot_volumes():
            self.refresh_all(refresh_library=False)

    def confirm_discard(self):
        return not (self.dirty or self.pending_volumes() or self.name.get() != self.model.name) or messagebox.askyesno('Unsaved changes', 'Discard unsaved changes?', parent=self.root)
    def adopt(self, model):
        self.stop()
        self.model = model
        self.deleted_section = None
        self.region_snapshot = self.pipe_snapshot = self.key_snapshot = None
        self.start = model.section_at(self.midi).start
        self.name.set(model.name)
        self.master_db.set(format_db(model.master))
        self.audio.levels(model.master)
        self.refresh_all(select=0)
        self.refresh_zones()
        self.dirty = False
    def new(self):
        if self.confirm_discard():
            model = Stop()
            if model.division_id not in self.organ.layout.divisions:
                model.division_id = self.organ.layout.divisions[0]
            self.adopt(model)
            self.status.set('Import voices to start')
    def save(self):
        try:
            self.commit_volumes()
            self.model.name = self.name.get()
            path = filedialog.asksaveasfilename(parent=self.root, title='Save organ stop', defaultextension=EXTENSION, filetypes=[('Organ stop', '*.stop.json')], initialfile=self.name.get())
            if not path:
                return
            p = stop_path(path)
            if p.exists() and p != Path(path) and not messagebox.askyesno('Replace file', f'Replace {p.name}?', parent=self.root):
                return
            p = self.model.save(path)
            self.dirty = False
            self.status.set(f'Saved {p.name}')
        except Exception as e:
            self.error(e)
    def open(self):
        path = filedialog.askopenfilename(parent=self.root, title='Open organ stop', filetypes=[('Organ stop', '*.stop.json')], initialdir=str(Path(__file__).resolve().parent.parent/"examples"/"stops"))
        if not path:
            return
        try:
            data = read_json(path)
            model = Stop.decode(data)
            if self.confirm_discard():
                self.adopt(model)
                self.status.set(f'Loaded {Path(path).name}' if model.division_id in self.organ.layout.divisions else 'Loaded; choose an available division to audition')
        except Exception as e:
            self.error(e)
    def refresh(self):
        if self.closed:
            return
        self.meter.configure(text=f'Peak: {gain_to_db(self.audio.peak):.1f} dBFS'+(' — CLIPPING' if self.audio.clipping else ''))
        if self.audio.status:
            self.status.set(self.audio.status)
            self.audio.status = ''
        self.refresh_id = self.root.after(100, self.refresh)
    def shutdown(self):
        self.closed = True
        self.root.after_cancel(self.refresh_id)
        self.close_transport()

    def reset_transport(self):
        self.audio.discard()
        self.playing = False
        self.update_key()

    def close(self):
        if not self.confirm_discard():
            return
        self.shutdown()
        self.root.destroy()

