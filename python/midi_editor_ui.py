"""Sequencer interface. Tkinter remains on the main thread.

Render workers receive snapshots and publish messages
through a queue; they must never manipulate widgets.
"""
import copy
import queue
import threading
from pathlib import Path

import mido
import numpy as np
from engine_utils import SAMPLE_RATE as SR
from organ_model import Organ
from midi_score import MidiScore, load_project, save_project
from midi_render import export_wav, next_preview_start, render
from pitch_resampler import TEMPERAMENTS


from piano_roll import PianoRoll


def gui(initial_organ=None):
    import tkinter as tk
    from tkinter import ttk, filedialog, messagebox
    from ui_common import configure_style, HeaderBar, StatusBar

    root = tk.Tk()
    configure_style(root)
    root.title('VibeOrgan MIDI Offline 0.1.0')
    root.geometry(f'{min(920,root.winfo_screenwidth()-40)}x{min(700,root.winfo_screenheight()-90)}')
    root.minsize(540, 420)
    organ = initial_organ
    score = None
    routes = {}
    messages = queue.Queue()
    abort = threading.Event()
    busy = False
    HeaderBar(root, 'VibeOrgan MIDI Offline').pack(fill='x')
    # Project actions on the toolbar; the two sources are listed underneath.
    top = ttk.Frame(root, padding=(8, 5), style='Toolbar.TFrame')
    top.pack(fill='x')
    sources = ttk.Frame(root, padding=(10, 8, 10, 2))
    sources.pack(fill='x')
    sources.columnconfigure(1, weight=1)
    ol = tk.StringVar(value=organ.name if organ else 'No organ')
    ml = tk.StringVar(value='No MIDI')
    status = tk.StringVar(value='Organ transferred — open a MIDI file' if organ else 'Load an organ and MIDI')
    progress = tk.DoubleVar()
    def load(kind):
        nonlocal organ, score
        if busy:
            return
        if kind == 'organ':
            p = filedialog.askopenfilename(parent=root, title='Open organ', filetypes=[('Organ', '*.organ.json')])
        else:
            p = filedialog.askopenfilename(parent=root, title='Open MIDI file', filetypes=[('MIDI', '*.mid *.midi')])
        if not p:
            return
        try:
            if kind == 'organ':
                new = Organ.load(p)
                if score and score.automation and not messagebox.askyesno('Replace organ', 'Replacing the organ removes registration, coupler and tremulant automation. Continue?'):
                    return
                if score:
                    score.automation.clear()
                    score.rebuild()
                organ = new
                routes.clear()
                ol.set(organ.name)
            else:
                score = MidiScore(p)
                routes.clear()
                ml.set(f'{Path(p).name} | {score.duration:.2f} s | {score.ppq} PPQ')
            refresh()
        except Exception as e:
            messagebox.showerror('Load', str(e))
    for r, (k, v) in enumerate([('organ', ol), ('MIDI', ml)]):
        ttk.Label(sources, text=k[0].upper()+k[1:], style='Section.TLabel', width=7).grid(row=r, column=0, sticky='w', pady=2)
        ttk.Label(sources, textvariable=v, style='Muted.TLabel').grid(row=r, column=1, sticky='w', padx=(4, 8))
        ttk.Button(sources, text='Open '+k, width=12, command=lambda k=k:load(k)).grid(row=r, column=2, sticky='e', pady=2)
    panes = ttk.Notebook(root)
    panes.pack(fill='both', expand=True, padx=8, pady=(4, 0))
    rf = ttk.LabelFrame(panes, text='MIDI routing — track × channel')
    panes.add(rf, text="Routing")
    tree = ttk.Treeview(rf, columns=('track', 'channel', 'notes', 'range', 'division'), show='headings', selectmode='extended', height=6)
    for k, w in [('track', 160), ('channel', 55), ('notes', 55), ('range', 75), ('division', 100)]:
        tree.heading(k, text=k.title())
        tree.column(k, width=w)
    ts = ttk.Scrollbar(rf, command=tree.yview)
    tree.configure(yscrollcommand=ts.set)
    ts.pack(side='right', fill='y')
    tree.pack(fill='both', expand=True)
    bar = ttk.Frame(rf)
    bar.pack(fill='x')
    div = tk.StringVar(value='Muted')
    combo = ttk.Combobox(bar, textvariable=div, state='readonly', values=['Muted'], width=12)
    combo.pack(side='left')
    def assign(mode):
        if busy or not organ:
            return
        selected = [tuple(map(int, x.split(':'))) for x in tree.selection()]
        keys = selected if mode == 'row' else [k for k in routes if any(k[0 if mode == 'track' else 1] == s[0 if mode == 'track' else 1] for s in selected)]
        for k in keys:
            routes[k] = None if div.get() == 'Muted' else div.get()
            tree.set(f'{k[0]}:{k[1]}', 'division', div.get())
    for mode in ('row', 'track', 'channel'):
        ttk.Button(bar, text='Assign '+mode, command=lambda m=mode:assign(m)).pack(side='left', padx=2)
    tf = ttk.LabelFrame(panes, text='Tempo / meter map')
    panes.add(tf, text="Tempo")
    text = tk.Text(tf, height=5)
    text.pack(fill='both', expand=True)
    rg = ttk.LabelFrame(panes, text='Registration (double-click to toggle)')
    panes.add(rg, text="Registration")
    rt = ttk.Treeview(rg, columns=('active', 'division', 'stop'), show='headings', height=5)
    for k, w in [('active', 65), ('division', 110), ('stop', 260)]:
        rt.heading(k, text=k.title())
        rt.column(k, width=w)
    rs = ttk.Scrollbar(rg, command=rt.yview)
    rt.configure(yscrollcommand=rs.set)
    rs.pack(side='right', fill='y')
    rt.pack(fill='both', expand=True)
    def toggle(event=None):
        if busy or not organ:
            return
        for i in rt.selection():
            e = organ.registration[int(i)]
            e.enabled = not e.enabled
            rt.set(i, 'active', 'Yes' if e.enabled else 'No')
    rt.bind('<Double-1>', toggle)
    def couplers():
        if busy or not organ:
            return
        w = tk.Toplevel(root)
        w.title('Unison couplers')
        opts = {}
        for p in organ.layout.divisions:
            for s in organ.layout.divisions:
                if p != s:
                    v = tk.BooleanVar(value=(p, s) in organ.couplers)
                    opts[p, s] = v
                    ttk.Checkbutton(w, text=f'{p} plays {s}', variable=v).pack(anchor='w')
        def apply():
            organ.set_couplers([k for k, v in opts.items() if v.get()])
            w.destroy()
        ttk.Button(w, text='Apply', style='Accent.TButton', command=apply).pack()
        w.transient(root)
        w.grab_set()
    ttk.Button(rg, text='Couplers…', command=couplers).pack(anchor='w')
    def refresh():
        old = routes.copy()
        routes.clear()
        tree.delete(*tree.get_children())
        rt.delete(*rt.get_children())
        ds = list(organ.layout.divisions) if organ else []
        combo['values'] = ['Muted']+ds
        div.set(ds[0] if ds else 'Muted')
        if organ:
            for i, e in enumerate(organ.registration):
                rt.insert('', 'end', iid=str(i), values=('Yes' if e.enabled else 'No', e.stop.division_id, e.stop.name))
        text.configure(state='normal')
        text.delete('1.0', 'end')
        if score:
            for (i, c), (n, lo, hi) in score.routes.items():
                active = {e.stop.division_id for e in organ.registration if e.enabled} if organ else set()
                d = next(iter(active)) if len(active) == 1 else next((x for x in ds if x != 'pedal'), ds[0] if ds else None)
                d = old.get((i, c), d)
                d = d if d in ds else None
                if organ:
                    routes[i, c] = d
                tree.insert('', 'end', iid=f'{i}:{c}', values=(f'{i+1}: {score.tracks[i]}', c+1, n, f'{lo}–{hi}', d or 'Muted'))
            for tick, t, bpm in score.tempos:
                text.insert('end', f'{t:.3f} s | tick {tick} | {bpm:.2f} BPM\n')
            for tick, t, meter in score.meters:
                text.insert('end', f'{t:.3f} s | tick {tick} | meter {meter}\n')
        text.configure(state='disabled')
    settings = ttk.Frame(panes, padding=12)
    panes.add(settings, text='Audio')
    vs = {}
    for i, (k, label, value) in enumerate([('speed', 'Tempo ×', '1'), ('transpose', 'Transpose', '0'), ('wet_db', 'Wet / dry (dB)', 'auto'), ('start', 'Preview from (s)', '0'), ('tail', 'WAV tail (s)', 'auto'), ('gain_db', 'Gain (dB)', '0'), ('workers', 'Offline workers', '1'), ('a4', 'Reference A4 (Hz)', '440'), ('temperament', 'Temperament', 'Equal')]):
        v = tk.StringVar(value=value)
        vs[k] = v
        ttk.Label(settings, text=label).grid(row=i//2*2, column=i%2, sticky='w', pady=(8, 0))
        field = (ttk.Combobox(settings, textvariable=v, values=TEMPERAMENTS, state="readonly", width=23)
                 if k == "temperament" else ttk.Entry(settings, textvariable=v, width=18))
        field.grid(row=i//2*2+1, column=i%2, padx=4, sticky="w")
    norm = tk.BooleanVar(value=True)
    ttk.Checkbutton(settings, text='Normalize to −1 dBFS', variable=norm).grid(row=10, column=0, columnspan=2, sticky='w', pady=12)
    def project(save):
        nonlocal organ, score
        if busy:
            return
        try:
            if save:
                if not organ or not score:
                    raise ValueError('Load organ and MIDI first')
                p = filedialog.asksaveasfilename(parent=root, title='Save MIDI project', defaultextension='.midi.json', filetypes=[('MIDI project', '*.midi.json')])
                if p:
                    save_project(p, score, organ, routes, {**{k: v.get() for k, v in vs.items()}, 'normalize': norm.get()})
            else:
                p = filedialog.askopenfilename(parent=root, title='Open MIDI project', filetypes=[('MIDI project', '*.midi.json')])
                if not p:
                    return
                score, organ, mapping, settings = load_project(p)
                routes.clear()
                routes.update(mapping)
                for k, v in vs.items():
                    if k in settings:
                        v.set(settings[k])
                norm.set(settings.get('normalize', True))
                ol.set(organ.name)
                ml.set(Path(p).name)
                refresh()
        except Exception as e:
            messagebox.showerror('Project', str(e))
    ttk.Label(top, text='Project', style='Toolbar.TLabel').pack(side='left', padx=(0, 8))
    ttk.Button(top, text='Open project', command=lambda:project(False)).pack(side='left', padx=(0, 6))
    ttk.Button(top, text='Save project', command=lambda:project(True)).pack(side='left', padx=(0, 6))
    def piano():
        if busy:
            return
        if not score:
            messagebox.showinfo('Piano roll', 'Open a MIDI file first.', parent=root)
            return
        PianoRoll(root, score, organ, refresh)
    ttk.Button(top, text='Piano roll…', command=piano).pack(side='right')
    # Pin the status and render bars before the notebook claims the height.
    StatusBar(root, status).pack(side='bottom', fill='x', before=panes)
    controls = ttk.Frame(root, padding=(8, 6))
    controls.pack(side='bottom', fill='x', before=panes)
    def launch(preview):
        nonlocal busy
        if busy:
            return
        if not organ or not score:
            messagebox.showinfo('Render', 'Load an organ and a MIDI file first.', parent=root)
            return
        if not any(routes.values()):
            messagebox.showerror('Routing', 'Assign at least one route')
            return
        try:
            opt = {k: (v.get() if k == "temperament" else int(v.get()) if k in ('transpose', 'workers') else None if k in ('wet_db', 'tail') and v.get().strip().lower() == 'auto' else float(v.get())) for k, v in vs.items()}
            if preview:
                import sounddevice
                opt['start'] = next_preview_start(score, routes, opt['start'], opt['speed'], opt['transpose'])
                opt['length'] = 10.
                path = None
            else:
                opt['start'] = 0.
                path = filedialog.asksaveasfilename(parent=root, title='Export WAV', defaultextension='.wav', filetypes=[('WAV', '*.wav')])
                if not path:
                    return
            snapshot = Organ.decode(organ.encode())
            mapping = routes.copy()
            normalize = norm.get()
            current = copy.deepcopy(score)
        except Exception as e:
            messagebox.showerror('Settings', str(e))
            return
        busy = True
        abort.clear()
        progress.set(0)
        status.set(f'Rendering preview from {opt["start"]:.3f} s…' if preview else 'Preparing DSP / rendering…')
        def worker():
            try:
                last = [-1]
                def report(p):
                    q = int(p*100)
                    if q != last[0]:
                        last[0] = q
                        messages.put(('progress', p))
                options = dict(opt, progress=report, cancel=abort.is_set)
                if preview:
                    chunks = []
                    stats = render(current, snapshot, mapping, sink=chunks.append, **options)
                    a = np.concatenate(chunks)
                    peak = float(np.max(np.abs(a)))
                    if not peak:
                        raise ValueError('Silent preview: check active stops, routing and note ranges')
                    if normalize and peak:
                        a *= 10**(-1/20)/peak
                    if not abort.is_set():
                        messages.put(('status', f'Playing preview from {opt["start"]:.3f} s…'))
                        sounddevice.play(np.clip(a, -1, 1).astype(np.float32), SR)
                        while sounddevice.get_stream().active and not abort.wait(.05):
                            pass
                        sounddevice.stop()
                else:
                    stats = export_wav(path, current, snapshot, mapping, normalize=normalize, **options)
                messages.put(('done', 'Cancelled' if abort.is_set() else str(stats)))
            except InterruptedError:
                messages.put(('done', 'Cancelled'))
            except Exception as e:
                messages.put(('done', f'{type(e).__name__}: {e}'))
        threading.Thread(target=worker, daemon=True).start()
    ttk.Button(controls, text='Preview 10 s', command=lambda:launch(True)).pack(side='left', padx=(0, 6))
    ttk.Button(controls, text='Cancel / stop', command=abort.set).pack(side='left')
    ttk.Button(controls, text='Export WAV', style='Accent.TButton', command=lambda:launch(False)).pack(side='right')
    ttk.Progressbar(controls, variable=progress, maximum=1).pack(side='left', fill='x', expand=True, padx=10)
    def poll():
        nonlocal busy
        try:
            while True:
                typ, val = messages.get_nowait()
                if typ == 'progress':
                    progress.set(val)
                elif typ == 'status':
                    status.set(val)
                else:
                    busy = False
                    status.set(val)
        except queue.Empty:
            pass
        root.after(100, poll)
    def close():
        if busy:
            if not messagebox.askyesno('Rendering', 'Cancel the current operation and close?', parent=root):
                return
            abort.set()
            status.set('Cancelling…')
            def finish():
                if busy:
                    root.after(100, finish)
                else:
                    root.destroy()
            root.after(100, finish)
        else:
            root.destroy()
    root.protocol('WM_DELETE_WINDOW', close)
    refresh()
    poll()
    root.mainloop()

