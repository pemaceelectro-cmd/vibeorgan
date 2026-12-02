"""Shared English-language Tk interface styling and 128-note piano keyboard."""
import math
import tkinter as tk
from tkinter import ttk
from pitch import NOTE_NAMES, note_name


def configure_english(root):
    """Use English for toolkit messages without changing the system locale."""
    root.tk.call('package', 'require', 'msgcat')
    root.tk.call('::msgcat::mclocale', 'en')


def configure_style(root):
    configure_english(root)
    paper = '#f7f7f7'
    ink = '#202020'
    border = '#a0a0a0'
    focus = '#555555'
    root.configure(background=paper)
    for pattern, color in (
        ('*Toplevel.background', paper),
        ('*Text.background', 'white'),
        ('*Text.foreground', ink),
        ('*Text.insertBackground', ink),
        ('*Text.selectBackground', ink),
        ('*Text.selectForeground', 'white'),
        ('*Listbox.background', 'white'),
        ('*Listbox.foreground', ink),
        ('*Listbox.selectBackground', ink),
        ('*Listbox.selectForeground', 'white'),
    ):
        root.option_add(pattern, color)

    style = ttk.Style(root)
    style.theme_use('clam')
    style.configure('.', background=paper, foreground=ink, font=('TkDefaultFont', 10),
                    bordercolor=border, lightcolor=paper, darkcolor=border,
                    focuscolor=focus, troughcolor='#e4e4e4', fieldbackground='white',
                    selectbackground=ink, selectforeground='white')
    style.map('.', foreground=[('disabled', '#707070')],
              bordercolor=[('focus', focus)],
              selectbackground=[('!focus', '#555555')],
              background=[('pressed', '#cccccc'), ('active', '#e4e4e4')])
    style.configure('Title.TLabel', font=('TkDefaultFont', 20, 'bold'))
    style.configure('Section.TLabel', font=('TkDefaultFont', 11, 'bold'), foreground='#4d4d4d')
    style.configure('TLabelframe', bordercolor='#c6c6c6', relief='solid')
    style.configure('TLabelframe.Label', font=('TkDefaultFont', 10, 'bold'))
    style.configure('TButton', padding=(8, 3), background='#ededed')
    style.map('TButton', background=[('disabled', '#ededed'), ('pressed', '#cccccc'),
                                     ('active', '#e4e4e4')],
              lightcolor=[('pressed', '#cccccc')], darkcolor=[('pressed', '#cccccc')])
    style.configure('Accent.TButton', background=ink, foreground='white', focuscolor='white')
    style.map('Accent.TButton',
              background=[('disabled', '#e4e4e4'), ('pressed', '#555555'), ('active', '#383838')],
              foreground=[('disabled', '#626262')])
    style.configure('TEntry', padding=(4, 2))
    style.map('TEntry', background=[('readonly', paper)], bordercolor=[('focus', focus)],
              lightcolor=[('focus', focus)])
    style.configure('TCombobox', padding=(4, 2), arrowcolor=ink)
    style.map('TCombobox', fieldbackground=[('disabled', '#e4e4e4'), ('readonly', 'white')],
              background=[('pressed', '#cccccc'), ('active', '#e4e4e4')],
              foreground=[('disabled', '#707070')], bordercolor=[('focus', focus)])
    style.map('TSpinbox', background=[('readonly', paper)], bordercolor=[('focus', focus)])
    for widget_style in ('TCheckbutton', 'TRadiobutton'):
        style.map(widget_style, indicatorbackground=[('disabled', '#e4e4e4'),
                                                     ('pressed', '#cccccc'),
                                                     ('alternate', '#888888')])
    style.configure('TNotebook.Tab', padding=(12, 6), background='#e8e8e8')
    style.map('TNotebook.Tab', background=[('selected', '#414141'), ('active', '#dcdcdc')],
              foreground=[('selected', 'white'), ('disabled', '#707070')],
              focuscolor=[('selected', 'white')], padding=[], lightcolor=[])
    row_height = int(root.tk.call('font', 'metrics', 'TkDefaultFont', '-linespace')) + 8
    style.configure('Treeview', background='white', fieldbackground='white', rowheight=row_height)
    style.configure('Treeview.Heading', background='#e8e8e8', font=('TkDefaultFont', 10, 'bold'))
    style.map('Treeview', background=[('selected', '#414141')],
              foreground=[('selected', 'white')], bordercolor=[('focus', focus)])
    style.configure('TProgressbar', background='#555555')


class PreviewWetControl(ttk.Frame):
    """Session-only wet/dry amplitude ratio in decibels."""
    MIN_DB = -80
    MAX_DB = 24

    @staticmethod
    def mix_to_db(wet):
        if wet == 0:
            return -math.inf
        if wet == 1:
            return math.inf
        return 20*math.log10(math.tan(math.pi*wet/2))

    def _slider_db(self, wet):
        return max(self.MIN_DB, min(self.MAX_DB, self.mix_to_db(wet)))
    def __init__(self, parent, room_wet, on_change):
        super().__init__(parent)
        self.room_wet = room_wet
        self.override = None
        self.on_change = on_change
        self.value = tk.DoubleVar(master=self, value=self._slider_db(room_wet))
        self.readout = tk.StringVar(master=self)
        ttk.Label(self, text='Preview wet (dB)').pack(side='left')
        self.scale = ttk.Scale(self, from_=self.MIN_DB, to=self.MAX_DB, variable=self.value,
                               command=self._changed, length=120)
        self.scale.pack(side='left', fill='x', expand=True, padx=5)
        ttk.Label(self, textvariable=self.readout, width=13).pack(side='left')
        self.room_button = ttk.Button(self, text='Room default', command=self.reset)
        self.room_button.pack(side='right')
        self._display()

    def _display(self):
        wet = self.room_wet if self.override is None else self.override
        db = self.mix_to_db(wet)
        label = f'{db:+.1f}' if math.isfinite(db) else ('−∞' if db < 0 else '+∞')
        self.readout.set(label + (' (room)' if self.override is None else ''))

    def _changed(self, value):
        db = round(float(value), 1)
        wet = 0. if db <= self.MIN_DB else 2/math.pi*math.atan(10**(db/20))
        self.on_change(wet)
        self.override = wet
        self.value.set(db)
        self._display()

    def reset(self):
        self.on_change(None)
        self.override = None
        self.value.set(self._slider_db(self.room_wet))
        self._display()

    def update_room(self, room_wet):
        self.room_wet = room_wet
        if self.override is None:
            self.value.set(self._slider_db(room_wet))
        self._display()


class ScrollablePanel(ttk.Frame):
    """Two-axis overflow for dense editors; controls outside it stay pinned."""
    def __init__(self, parent, min_width=760, min_height=430):
        super().__init__(parent)
        self.min_width, self.min_height = min_width, min_height
        self.rowconfigure(0, weight=1)
        self.columnconfigure(0, weight=1)
        self.canvas = tk.Canvas(self, highlightthickness=0, background='#f1f1f1', width=1, height=1)
        y = ttk.Scrollbar(self, orient='vertical', command=self.canvas.yview)
        x = ttk.Scrollbar(self, orient='horizontal', command=self.canvas.xview)
        self.canvas.configure(yscrollcommand=y.set, xscrollcommand=x.set)
        self.canvas.grid(row=0, column=0, sticky='nsew')
        y.grid(row=0, column=1, sticky='ns')
        x.grid(row=1, column=0, sticky='ew')
        self.content = ttk.Frame(self.canvas)
        self.window = self.canvas.create_window(0, 0, window=self.content, anchor='nw')
        self.canvas.bind('<Configure>', self.resize)
        self._wheel_bindings = []
        self._toplevel = self.winfo_toplevel()
        for sequence in ('<MouseWheel>', '<Button-4>', '<Button-5>',
                         '<Shift-MouseWheel>', '<Shift-Button-4>', '<Shift-Button-5>'):
            token = self._toplevel.bind(sequence, self._wheel, add='+')
            self._wheel_bindings.append((sequence, token))
        self._resize_pending = None
        self._extent = None
        token = self._toplevel.bind('<Configure>', self._request_resize, add='+')
        self._wheel_bindings.append(('<Configure>', token))
        self.bind('<Destroy>', self._unbind_wheel, add='+')
        self._resize_pending = self.after_idle(self.resize)

    def _request_resize(self, event):
        widget = event.widget
        while widget is not None and widget is not self.content:
            widget = getattr(widget, 'master', None)
        if widget is self.content and self._resize_pending is None:
            self._resize_pending = self.after_idle(self.resize)

    def _wheel(self, event):
        # Respect the piano, nested parameter canvas, lists and text widgets.
        widget = event.widget
        while widget is not self.canvas:
            if widget is None or isinstance(widget, (tk.Canvas, tk.Text, tk.Scale, ttk.Treeview, ttk.Combobox, ttk.Scrollbar)):
                return
            widget = getattr(widget, 'master', None)
        direction = -1 if event.num == 4 or (event.num != 5 and event.delta > 0) else 1
        scroll = self.canvas.xview_scroll if event.state & 1 else self.canvas.yview_scroll
        scroll(direction * 3, 'units')
        return 'break'

    def _unbind_wheel(self, event):
        if event.widget is self:
            if self._resize_pending is not None:
                self.after_cancel(self._resize_pending)
                self._resize_pending = None
            for sequence, token in self._wheel_bindings:
                try:
                    self._toplevel.unbind(sequence, token)
                except tk.TclError:
                    pass

    def resize(self, _=None):
        # Do not clip requested widget geometry at a hard-coded content size.
        if self._resize_pending is not None:
            self.after_cancel(self._resize_pending)
            self._resize_pending = None
        width = max(self.min_width, self.canvas.winfo_width(), self.content.winfo_reqwidth())
        height = max(self.min_height, self.canvas.winfo_height(), self.content.winfo_reqheight())
        if (width, height) != self._extent:
            self._extent = (width, height)
            self.canvas.itemconfigure(self.window, width=width, height=height)
            self.canvas.configure(scrollregion=(0, 0, width, height))


class PianoKeyboard(ttk.Frame):
    """Scrollable piano with actual buttons, disabled keys and held-note feedback."""
    BLACK = frozenset((1, 3, 6, 8, 10))
    WIDTH = 34

    def __init__(self, parent, on_key, *, compact=False):
        super().__init__(parent)
        height = 76 if compact else 98
        white_height, black_height = (56, 37) if compact else (78, 49)
        self.canvas = tk.Canvas(self, height=height, highlightthickness=0, background='#e2e2e2')
        self.canvas.pack(fill='x')
        bar = ttk.Scrollbar(self, orient='horizontal', command=self.canvas.xview)
        bar.pack(fill='x')
        self.canvas.configure(xscrollcommand=bar.set)
        self.keys, self.centers = {}, {}
        self._appearance = None
        white_count = 0
        black = []
        for midi in range(128):
            if midi % 12 in self.BLACK:
                black.append((midi, white_count*self.WIDTH-11))
                continue
            x = white_count*self.WIDTH
            self._key(midi, x, self.WIDTH, white_height, note_name(midi) if midi % 12 == 0 else NOTE_NAMES[midi % 12], on_key)
            if midi % 12 == 0:
                self.canvas.create_text(x+2, 9, text=f'Oct {midi//12-1}', anchor='w', font=('TkDefaultFont', 9))
            white_count += 1
        for midi, x in black:
            self._key(midi, x, 22, black_height, '♯', on_key)
        self.total_width = white_count*self.WIDTH
        self.canvas.configure(scrollregion=(0, 0, self.total_width, height))
        self.canvas.bind('<Shift-MouseWheel>', lambda e: self.canvas.xview_scroll(-1 if e.delta > 0 else 1, 'units'))
        self._selected = 69
        self._initial_view = False
        self.canvas.bind('<Configure>', self._first_view)

    def _first_view(self, event):
        if not self._initial_view and event.width > 1:
            self._initial_view = True
            self.after_idle(lambda: self.reveal(self._selected))

    def _key(self, midi, x, width, height, label, on_key):
        black = midi % 12 in self.BLACK
        button = tk.Button(self.canvas, text=label, fg='white' if black else '#303030',
                           activebackground='#b3b3b3', activeforeground='#242424',
                           relief='raised', bd=1, highlightthickness=0,
                           command=lambda: on_key(midi))
        self.keys[midi] = button
        self.centers[midi] = x+width/2
        self.canvas.create_window(x, 18, window=button, width=width, height=height, anchor='nw')

    def show(self, selected, playing=False, allowed=None, locked=False):
        allowed = set(range(128) if allowed is None else allowed)
        self._selected = selected
        signature = (selected, playing, frozenset(allowed), locked)
        if signature == self._appearance:
            return
        self._appearance = signature
        for midi, button in self.keys.items():
            black = midi % 12 in self.BLACK
            enabled = midi in allowed and not locked
            background = ('#404040' if black else '#ffffff') if midi in allowed else ('#747474' if black else '#d9d9d9')
            if midi == selected:
                background = '#606060' if playing else '#d1d1d1'
            foreground = 'white' if black or (midi == selected and playing) else '#303030'
            if midi == selected and not playing:
                foreground = '#242424'
            button.configure(bg=background, fg=foreground, disabledforeground='#707070',
                             state='normal' if enabled else 'disabled', relief='sunken' if midi == selected else 'raised')

    def reveal(self, midi):
        width = max(1, self.canvas.winfo_width())
        if width <= 1:
            return
        x = self.centers[midi]
        left = self.canvas.canvasx(0)
        if x-20 < left or x+20 > left+width:
            self.canvas.xview_moveto(max(0., min(1., (x-width/2)/self.total_width)))
