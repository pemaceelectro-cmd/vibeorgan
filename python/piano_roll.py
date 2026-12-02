"""Piano roll editing widget, including note and automation editing."""
import copy
from bisect import bisect_right

import mido
from midi_score import MidiScore


# Sequencer view and interactions; keep DSP kernels out of this module.
class PianoRoll:
    def __init__(self, root, score, organ, refresh):
        import tkinter as tk
        from tkinter import ttk, simpledialog, messagebox
        self.s = score
        self.organ = organ
        self.refresh = refresh
        self.selected = None
        self.drag = None
        w = self.w = tk.Toplevel(root)
        w.title('Piano roll / automation')
        w.geometry(f'{min(1050,w.winfo_screenwidth()-40)}x{min(680,w.winfo_screenheight()-90)}')
        w.transient(root)
        w.grab_set()
        from ui_common import StatusBar
        # One toolbar: view settings on the left, event editing on the right.
        bar = ttk.Frame(w, style='Toolbar.TFrame', padding=(8, 5))
        bar.pack(fill='x')
        self.route = tk.StringVar(value='1:1')
        self.snap = tk.StringVar(value='4')
        self.zoom = tk.DoubleVar(value=100)
        self.cursor = tk.StringVar(value='0')
        self.info = tk.StringVar()
        choices = [f'{i+1}:{c+1}' for i, c in score.routes] or ['1:1']
        self.route.set(choices[0])
        ttk.Label(bar, text='Track:channel', style='Toolbar.TLabel').pack(side='left', padx=(0, 4))
        routebox = ttk.Combobox(bar, textvariable=self.route, values=choices, width=7)
        routebox.pack(side='left', padx=(0, 10))
        routebox.bind('<<ComboboxSelected>>', lambda _:self.draw())
        ttk.Label(bar, text='Grid', style='Toolbar.TLabel').pack(side='left', padx=(0, 4))
        ttk.Combobox(bar, textvariable=self.snap, values=['1', '2', '3', '4', '6', '8', '12', '16'], width=3, state='readonly').pack(side='left', padx=(0, 10))
        ttk.Label(bar, text='Zoom', style='Toolbar.TLabel').pack(side='left', padx=(0, 4))
        ttk.Scale(bar, from_=30, to=250, variable=self.zoom, length=90, command=lambda _:self.draw()).pack(side='left')
        # Second row: the cursor position and the events placed there.
        bar = ttk.Frame(w, style='Toolbar.TFrame', padding=(8, 0, 8, 5))
        bar.pack(fill='x')
        ttk.Label(bar, text='Cursor tick', style='Toolbar.TLabel').pack(side='left', padx=(0, 4))
        ttk.Entry(bar, textvariable=self.cursor, width=8).pack(side='left', padx=(0, 10))
        ttk.Button(bar, text='Tempo…', command=self.tempo).pack(side='left', padx=(0, 6))
        ttk.Button(bar, text='Automation…', command=self.automation).pack(side='left', padx=(0, 6))
        ttk.Button(bar, text='Delete event', command=self.delete_event).pack(side='left')
        status = StatusBar(w, self.info)
        status.pack(side='bottom', fill='x')
        ttk.Label(status, text='Double-click add · Drag move/resize · Right-click remove · Ctrl+Z undo',
                  style='Status.TLabel').pack(side='right')
        frame = ttk.Frame(w)
        frame.pack(fill='both', expand=True)
        frame.rowconfigure(0, weight=1)
        frame.columnconfigure(0, weight=1)
        self.c = tk.Canvas(frame, bg='#2b2b2b', highlightthickness=0)
        self.c.grid(row=0, column=0, sticky='nsew')
        xs = ttk.Scrollbar(frame, orient='horizontal', command=self.c.xview)
        ys = ttk.Scrollbar(frame, orient='vertical', command=self.c.yview)
        xs.grid(row=1, column=0, sticky='ew')
        ys.grid(row=0, column=1, sticky='ns')
        self.c.configure(xscrollcommand=xs.set, yscrollcommand=ys.set)
        self.c.bind('<Button-1>', self.press)
        self.c.bind('<B1-Motion>', self.move)
        self.c.bind('<ButtonRelease-1>', self.release)
        self.c.bind('<Button-3>', self.remove)
        self.c.bind('<Double-1>', self.add)
        w.bind('<Delete>', lambda _:self.delete_note())
        w.bind('<Control-z>', lambda _:self.undo())
        self.history = []
        self.draw()
        self.c.yview_moveto(.42)
    def checkpoint(self):
        self.history.append(copy.deepcopy(self.s.encode()))
        self.history = self.history[-30:]
    def undo(self):
        if self.history:
            self.s.__dict__.update(MidiScore.decode(self.history.pop()).__dict__)
            self.selected = None
            self.changed()
    def changed(self):
        self.s.rebuild()
        self.refresh()
        self.draw()
    def x(self, t):
        return 65+t*self.zoom.get()/self.s.ppq
    def y(self, n):
        return 42+(127-n)*18
    def coords(self, e):
        return self.c.canvasx(e.x), self.c.canvasy(e.y)
    def tick(self, x):
        q = self.s.ppq/int(self.snap.get())
        return max(0, round(round((x-65)/self.zoom.get()*self.s.ppq/q)*q))
    def note(self, y):
        return min(127, max(0, 127-int((y-42)//18)))
    def draw(self):
        c = self.c
        c.delete('all')
        end = max([self.s.end_tick, *[n[4] for n in self.s.notes], *self.s.automation, *self.s.tempo_map])+self.s.ppq*8
        width = self.x(end)
        c.configure(scrollregion=(0, 0, width, 42+128*18))
        # Monochrome lanes: black-key rows darker, C rows marked by a hairline.
        names = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
        for n in range(128):
            y = self.y(n)
            black = n % 12 in (1, 3, 6, 8, 10)
            c.create_rectangle(0, y, width, y+18, fill='#2b2b2b' if black else '#363636', outline='')
            if n % 12 == 0:
                c.create_line(0, y+18, width, y+18, fill='#5a5a5a')
            c.create_text(6, y+9, text=f'{names[n%12]}{n//12-1}', anchor='w',
                          fill='#f2f2f2' if n % 12 == 0 else '#8c8c8c', font=('TkDefaultFont', 8))
        c.create_rectangle(0, 0, width, 42, fill='#1c1c1c', outline='')
        step = max(self.s.ppq, int(end/3000))
        for t in range(0, end+1, step):
            x = self.x(t)
            bar = (t // self.s.ppq) % 4 == 0
            c.create_line(x, 42 if not bar else 0, x, 2346, fill='#6a6a6a' if bar else '#444444')
            if bar or self.zoom.get() >= 60:
                c.create_text(x+3, 8, text=f'{t/self.s.ppq+1:g}', anchor='w',
                              fill='#f2f2f2' if bar else '#9a9a9a', font=('TkDefaultFont', 8))
        for t, v in self.s.tempo_map.items():
            c.create_text(self.x(t)+3, 23, text=f'{mido.tempo2bpm(v):g} BPM', anchor='w', fill='#d0d0d0',
                          font=('TkDefaultFont', 8))
        for t in self.s.automation:
            c.create_line(self.x(t), 30, self.x(t), 2346, fill='#b4b4b4', dash=(4, 4))
            c.create_text(self.x(t)+3, 36, text='REG/TREM', anchor='w', fill='#b4b4b4', font=('TkDefaultFont', 8))
        for j, (i, ch, n, a, b, v) in enumerate(self.s.notes):
            current = f'{i+1}:{ch+1}' == self.route.get()
            color = '#ececec' if current else '#7a7a7a'
            outline = '#ffffff' if j == self.selected else ('#9a9a9a' if current else '#555555')
            c.create_rectangle(self.x(a), self.y(n)+2, max(self.x(a)+2, self.x(b)), self.y(n)+16, fill=color,
                               outline=outline, width=2 if j == self.selected else 1, tags=(f'n{j}',))
        try:
            x = self.x(int(self.cursor.get()))
            c.create_line(x, 0, x, 2346, fill='#ffffff', width=2)
        except ValueError:
            pass
        self.info.set(f'{len(self.s.notes)} notes · {self.s.duration:.2f} s · {len(self.s.automation)} automation points')
    def hit(self, x, y):
        for item in reversed(self.c.find_overlapping(x, y, x, y)):
            for tag in self.c.gettags(item):
                if tag.startswith('n') and tag[1:].isdigit():
                    return int(tag[1:])
        return None
    def press(self, e):
        x, y = self.coords(e)
        j = self.hit(x, y)
        self.selected = j
        self.cursor.set(str(self.tick(x)))
        self.drag = None
        if j is not None:
            n = self.s.notes[j]
            self.checkpoint()
            self.drag = (j, x, y, n.copy(), abs(x-self.x(n[4])) < 7)
        self.draw()
    def move(self, e):
        if not self.drag:
            return
        j, x, y, n, resize = self.drag
        xx, yy = self.coords(e)
        dt = self.tick(xx)-self.tick(x)
        a = self.s.notes[j]
        if resize:
            a[4] = max(a[3]+1, n[4]+dt)
        else:
            a[3] = max(0, n[3]+dt)
            a[4] = a[3]+n[4]-n[3]
            a[2] = min(127, max(0, n[2]+self.note(yy)-self.note(y)))
        self.draw()
    def release(self, e):
        if self.drag:
            self.drag = None
            self.changed()
    def add(self, e):
        x, y = self.coords(e)
        if y < 42 or x < 65 or self.hit(x, y) is not None:
            return
        from tkinter import messagebox
        try:
            i, ch = (int(k)-1 for k in self.route.get().split(':'))
            if not (0 <= i < len(self.s.tracks) and 0 <= ch < 16):
                raise ValueError('Invalid route')
        except Exception:
            messagebox.showerror('Track', 'Use a valid track:channel', parent=self.w)
            return
        self.checkpoint()
        t = self.tick(x)
        self.s.notes.append([i, ch, self.note(y), t, t+max(1, round(self.s.ppq/int(self.snap.get()))), 90])
        self.selected = len(self.s.notes)-1
        self.changed()
    def remove(self, e):
        self.selected = self.hit(*self.coords(e))
        self.delete_note()
    def delete_note(self):
        if self.selected is not None:
            self.checkpoint()
            self.s.notes.pop(self.selected)
            self.selected = None
            self.changed()
    def cursor_tick(self):
        from tkinter import messagebox
        try:
            return max(0, int(self.cursor.get()))
        except ValueError:
            messagebox.showerror('Cursor', 'Enter an integer tick', parent=self.w)
            return None
    def tempo(self):
        from tkinter import simpledialog
        t = self.cursor_tick()
        if t is None:
            return
        v = simpledialog.askfloat('Tempo', 'BPM', initialvalue=mido.tempo2bpm(self.s._tempos[max(0, bisect_right(self.s._ticks, t)-1)]), minvalue=10, maxvalue=600, parent=self.w)
        if v is not None:
            self.checkpoint()
            self.s.tempo_map[t] = mido.bpm2tempo(v)
            self.changed()
    def delete_event(self):
        t = self.cursor_tick()
        if t is None:
            return
        self.checkpoint()
        self.s.automation.pop(t, None)
        if t:
            self.s.tempo_map.pop(t, None)
        self.changed()
    def automation(self):
        import tkinter as tk
        from tkinter import ttk, messagebox
        if not self.organ:
            messagebox.showerror('Organ', 'Load an organ first', parent=self.w)
            return
        t = self.cursor_tick()
        if t is None:
            return
        o = self.organ
        state = dict(stops=[i for i, e in enumerate(o.registration) if e.enabled], couplers=list(o.couplers), trem={})
        for k, v in sorted(self.s.automation.items()):
            if k <= t:
                state.update(v)
        w = tk.Toplevel(self.w)
        w.title(f'Automation at tick {t}')
        w.geometry(f'{min(700,w.winfo_screenwidth()-40)}x{min(580,w.winfo_screenheight()-100)}')
        w.transient(self.w)
        w.grab_set()
        nb = ttk.Notebook(w)
        nb.pack(fill='both', expand=True)
        f = ttk.Frame(nb)
        nb.add(f, text='Registration')
        cv = tk.Canvas(f)
        sb = ttk.Scrollbar(f, command=cv.yview)
        cv.configure(yscrollcommand=sb.set)
        sb.pack(side='right', fill='y')
        cv.pack(side='left', fill='both', expand=True)
        inner = ttk.Frame(cv)
        cv.create_window((0, 0), window=inner, anchor='nw')
        inner.bind('<Configure>', lambda _:cv.configure(scrollregion=cv.bbox('all')))
        st = []
        for i, e in enumerate(o.registration):
            v = tk.BooleanVar(value=i in state['stops'])
            st.append(v)
            ttk.Checkbutton(inner, text=f'{e.stop.division_id} — {e.stop.name}', variable=v).pack(anchor='w')
        f = ttk.Frame(nb)
        nb.add(f, text='Couplers')
        cp = {}
        for a in o.layout.divisions:
            for b in o.layout.divisions:
                if a != b:
                    v = tk.BooleanVar(value=(a, b) in [tuple(x) for x in state['couplers']])
                    cp[a, b] = v
                    ttk.Checkbutton(f, text=f'{a} plays {b}', variable=v).pack(anchor='w')
        f = ttk.Frame(nb)
        nb.add(f, text='Tremulant')
        tr = {}
        for j, d in enumerate(o.layout.divisions):
            rate, depth = state['trem'].get(d, [5., 0.])
            a = tk.StringVar(value=str(rate))
            b = tk.StringVar(value=str(depth))
            tr[d] = (a, b)
            ttk.Label(f, text=d).grid(row=j, column=0)
            ttk.Entry(f, textvariable=a, width=10).grid(row=j, column=1)
            ttk.Entry(f, textvariable=b, width=10).grid(row=j, column=2)
        ttk.Label(f, text='Rate (Hz): 0.1–12 | Wind pressure depth: 0–0.5 (0 = off)').grid(columnspan=3)
        def apply():
            try:
                trem = {d: [float(a.get()), float(b.get())] for d, (a, b) in tr.items()}
                if any(not(.1 <= a <= 12 and 0 <= b <= .5) for a, b in trem.values()):
                    raise ValueError('Invalid tremulant')
                self.checkpoint()
                self.s.automation[t] = dict(stops=[i for i, v in enumerate(st) if v.get()], couplers=[list(k) for k, v in cp.items() if v.get()], trem=trem)
                self.changed()
                w.destroy()
                self.w.grab_set()
            except Exception as e:
                messagebox.showerror('Automation', str(e), parent=w)
        ttk.Button(w, text='Apply at cursor', command=apply).pack()
        w.protocol('WM_DELETE_WINDOW', lambda:(w.destroy(), self.w.grab_set()))
