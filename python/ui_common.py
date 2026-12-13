"""Shared English-language Tk interface styling and 128-note piano keyboard."""
import math
import tkinter as tk
from tkinter import ttk
from pitch import NOTE_NAMES, note_name


def configure_english(root):
    """Use English for toolkit messages without changing the system locale."""
    root.tk.call('package', 'require', 'msgcat')
    root.tk.call('::msgcat::mclocale', 'en')


# Monochrome design tokens shared by every Python window. The graphite band
# matches the native Studio transport and the plugin console.
PAPER = '#f3f3f3'      # window and workspace background
SURFACE = '#ffffff'    # fields, lists and cards
SUNKEN = '#e9e9e9'     # inactive tabs, headings, troughs
LINE = '#cfcfcf'       # hairline borders
INK = '#1c1c1c'        # primary text
MUTED = '#6a6a6a'      # secondary text
GRAPHITE = '#262626'   # header band, accent buttons, selection
GRAPHITE_HI = '#3c3c3c'
ON_GRAPHITE = '#f2f2f2'
ON_GRAPHITE_MUTED = '#b4b4b4'


def _configure_fonts(root):
    """Prefer the platform UI face; Tk's defaults are dated on Windows."""
    from tkinter import font
    families = set(font.families(root))
    face = next((f for f in ('Segoe UI', 'SF Pro Text', 'Helvetica Neue', 'Cantarell', 'DejaVu Sans')
                 if f in families), None)
    for name in ('TkDefaultFont', 'TkTextFont', 'TkMenuFont', 'TkHeadingFont',
                 'TkCaptionFont', 'TkTooltipFont', 'TkIconFont', 'TkSmallCaptionFont'):
        try:
            named = font.nametofont(name, root)
        except tk.TclError:
            continue
        if face:
            named.configure(family=face)
        named.configure(size=9 if name in ('TkTooltipFont', 'TkSmallCaptionFont') else 10)


def configure_style(root):
    configure_english(root)
    _configure_fonts(root)
    paper, ink, focus = PAPER, INK, GRAPHITE
    root.configure(background=paper)
    for pattern, color in (
        ('*Toplevel.background', paper),
        ('*Text.background', SURFACE),
        ('*Text.foreground', ink),
        ('*Text.insertBackground', ink),
        ('*Text.selectBackground', GRAPHITE),
        ('*Text.selectForeground', ON_GRAPHITE),
        ('*Text.relief', 'flat'),
        ('*Text.highlightThickness', 1),
        ('*Text.highlightColor', GRAPHITE),
        ('*Text.highlightBackground', LINE),
        ('*Listbox.background', SURFACE),
        ('*Listbox.foreground', ink),
        ('*Listbox.selectBackground', GRAPHITE),
        ('*Listbox.selectForeground', ON_GRAPHITE),
        ('*Listbox.relief', 'flat'),
        ('*Listbox.highlightThickness', 1),
        ('*Listbox.highlightColor', GRAPHITE),
        ('*Listbox.highlightBackground', LINE),
        ('*Menu.background', SURFACE),
        ('*Menu.activeBackground', GRAPHITE),
        ('*Menu.activeForeground', ON_GRAPHITE),
        ('*Menu.relief', 'flat'),
        ('*TCombobox*Listbox.background', SURFACE),
        ('*TCombobox*Listbox.selectBackground', GRAPHITE),
        ('*TCombobox*Listbox.selectForeground', ON_GRAPHITE),
    ):
        root.option_add(pattern, color)

    style = ttk.Style(root)
    style.theme_use('clam')
    style.configure('.', background=paper, foreground=ink, font='TkDefaultFont',
                    bordercolor=LINE, lightcolor=SURFACE, darkcolor=LINE,
                    focuscolor=focus, troughcolor=SUNKEN, fieldbackground=SURFACE,
                    selectbackground=GRAPHITE, selectforeground=ON_GRAPHITE)
    style.map('.', foreground=[('disabled', '#8c8c8c')],
              bordercolor=[('focus', focus)],
              selectbackground=[('!focus', '#5a5a5a')],
              background=[('pressed', '#d6d6d6'), ('active', '#e6e6e6')])

    # Typography: one title size, one section size, muted helper text.
    style.configure('Title.TLabel', font=('TkDefaultFont', 15, 'bold'))
    style.configure('Section.TLabel', font=('TkDefaultFont', 10, 'bold'), foreground='#3a3a3a')
    style.configure('Muted.TLabel', foreground=MUTED)
    style.configure('Status.TFrame', background=SUNKEN)
    style.configure('Status.TLabel', background=SUNKEN, foreground=MUTED, padding=(10, 3))

    # Graphite header band shared by Studio, MIDI Offline and dialogs.
    style.configure('Header.TFrame', background=GRAPHITE)
    style.configure('Header.TLabel', background=GRAPHITE, foreground=ON_GRAPHITE,
                    font=('TkDefaultFont', 14, 'bold'))
    style.configure('HeaderInfo.TLabel', background=GRAPHITE, foreground=ON_GRAPHITE_MUTED)
    style.configure('Header.TButton', background=GRAPHITE_HI, foreground=ON_GRAPHITE,
                    bordercolor='#555555', lightcolor=GRAPHITE_HI, darkcolor=GRAPHITE_HI,
                    focuscolor=ON_GRAPHITE, padding=(10, 3))
    style.map('Header.TButton', background=[('pressed', '#5a5a5a'), ('active', '#4a4a4a')],
              lightcolor=[('active', '#4a4a4a')], darkcolor=[('active', '#4a4a4a')])

    # Toolbar strips sit directly under the tabs.
    style.configure('Toolbar.TFrame', background=SUNKEN)
    style.configure('Toolbar.TLabel', background=SUNKEN, foreground=MUTED)

    style.configure('TLabelframe', bordercolor=LINE, relief='solid', padding=6)
    style.configure('TLabelframe.Label', font=('TkDefaultFont', 10, 'bold'), foreground='#3a3a3a')
    style.configure('TButton', padding=(10, 3), background=SURFACE, bordercolor='#bdbdbd',
                    lightcolor=SURFACE, darkcolor=SURFACE)
    style.map('TButton', background=[('disabled', paper), ('pressed', '#d6d6d6'),
                                     ('active', '#ececec')],
              bordercolor=[('disabled', '#dadada'), ('focus', focus), ('active', '#9a9a9a')],
              lightcolor=[('pressed', '#d6d6d6'), ('active', '#ececec')],
              darkcolor=[('pressed', '#d6d6d6'), ('active', '#ececec')])
    style.configure('Accent.TButton', background=GRAPHITE, foreground=ON_GRAPHITE,
                    bordercolor=GRAPHITE, lightcolor=GRAPHITE, darkcolor=GRAPHITE,
                    focuscolor=ON_GRAPHITE)
    style.map('Accent.TButton',
              background=[('disabled', SUNKEN), ('pressed', '#5a5a5a'), ('active', '#454545')],
              lightcolor=[('disabled', SUNKEN), ('pressed', '#5a5a5a'), ('active', '#454545')],
              darkcolor=[('disabled', SUNKEN), ('pressed', '#5a5a5a'), ('active', '#454545')],
              bordercolor=[('disabled', '#dadada')],
              foreground=[('disabled', '#8c8c8c')])
    style.configure('TEntry', padding=(5, 3))
    style.map('TEntry', fieldbackground=[('readonly', paper), ('disabled', paper)],
              bordercolor=[('focus', focus)], lightcolor=[('focus', focus)])
    style.configure('TCombobox', padding=(5, 3), arrowcolor=ink, background=SURFACE,
                    arrowsize=12)
    style.map('TCombobox', fieldbackground=[('disabled', paper), ('readonly', SURFACE)],
              background=[('pressed', '#d6d6d6'), ('active', '#ececec')],
              foreground=[('disabled', '#8c8c8c')], bordercolor=[('focus', focus)],
              lightcolor=[('focus', focus)])
    style.configure('TSpinbox', padding=(5, 3), arrowcolor=ink, background=SURFACE)
    style.map('TSpinbox', fieldbackground=[('readonly', paper)], bordercolor=[('focus', focus)])
    for widget_style in ('TCheckbutton', 'TRadiobutton'):
        style.configure(widget_style, indicatorbackground=SURFACE, indicatorforeground=ink,
                        indicatormargin=(0, 0, 6, 0))
        style.map(widget_style, indicatorbackground=[('disabled', paper),
                                                     ('pressed', '#d6d6d6'),
                                                     ('alternate', '#8c8c8c')],
                  background=[('active', paper)])
    style.configure('TScrollbar', background='#d9d9d9', troughcolor=paper, bordercolor=paper,
                    lightcolor='#d9d9d9', darkcolor='#d9d9d9', arrowcolor='#555555',
                    gripcount=0)
    style.map('TScrollbar', background=[('pressed', '#9a9a9a'), ('active', '#bdbdbd')])
    for orient in ('Horizontal', 'Vertical'):
        style.configure(f'{orient}.TScale', troughcolor='#dcdcdc', background=GRAPHITE,
                        bordercolor=GRAPHITE, lightcolor=GRAPHITE_HI, darkcolor=GRAPHITE,
                        gripcount=0, sliderlength=14, sliderthickness=14, troughrelief='flat')
        style.map(f'{orient}.TScale', background=[('active', '#4a4a4a'), ('pressed', '#5a5a5a')],
                  lightcolor=[('active', '#4a4a4a')])

    # Tabs: quiet strip, the selected tab joins the page surface.
    style.configure('TNotebook', background=paper, bordercolor=LINE, tabmargins=(6, 4, 6, 0))
    style.configure('TNotebook.Tab', padding=(14, 5), background=SUNKEN, foreground=MUTED,
                    bordercolor=LINE, lightcolor=SUNKEN)
    style.map('TNotebook.Tab', background=[('selected', paper), ('active', '#dedede')],
              foreground=[('selected', ink), ('disabled', '#9a9a9a')],
              lightcolor=[('selected', GRAPHITE)],
              font=[('selected', ('TkDefaultFont', 10, 'bold'))],
              focuscolor=[('selected', paper)], padding=[('selected', (14, 5))])

    row_height = int(root.tk.call('font', 'metrics', 'TkDefaultFont', '-linespace')) + 8
    style.configure('Treeview', background=SURFACE, fieldbackground=SURFACE, rowheight=row_height,
                    bordercolor=LINE, lightcolor=SURFACE, darkcolor=SURFACE)
    style.configure('Treeview.Heading', background=SUNKEN, foreground='#3a3a3a', relief='flat',
                    font=('TkDefaultFont', 9, 'bold'), padding=(6, 3), bordercolor=LINE,
                    lightcolor=SUNKEN, darkcolor=LINE)
    style.map('Treeview.Heading', background=[('active', '#dedede')])
    style.map('Treeview', background=[('selected', GRAPHITE)],
              foreground=[('selected', ON_GRAPHITE)], bordercolor=[('focus', focus)])
    style.configure('TProgressbar', background=GRAPHITE, troughcolor='#dcdcdc',
                    bordercolor='#dcdcdc', lightcolor=GRAPHITE, darkcolor=GRAPHITE)
    style.configure('TPanedwindow', background=paper)
    style.configure('Sash', sashthickness=6, gripcount=0, background=paper)
    style.configure('TSeparator', background=LINE)


class Tooltip:
    """Monochrome hover help: shown after a short delay, hidden on leave or click."""

    DELAY_MS = 600

    def __init__(self, widget, text, wrap=300):
        self.widget, self.text, self.wrap = widget, text, wrap
        self.window = self.job = None
        widget.bind('<Enter>', self._schedule, add='+')
        widget.bind('<Leave>', self._hide, add='+')
        widget.bind('<ButtonPress>', self._hide, add='+')

    def _schedule(self, event=None):
        self._hide()
        self.job = self.widget.after(self.DELAY_MS, self._show)

    def _show(self):
        self.job = None
        if self.window is not None or not self.widget.winfo_viewable():
            return
        x = self.widget.winfo_rootx() + 12
        y = self.widget.winfo_rooty() + self.widget.winfo_height() + 4
        self.window = window = tk.Toplevel(self.widget)
        window.wm_overrideredirect(True)
        window.wm_attributes('-topmost', True)
        label = tk.Label(window, text=self.text, justify='left', wraplength=self.wrap,
                         background=SURFACE, foreground=INK, relief='solid', borderwidth=1,
                         highlightthickness=0, padx=6, pady=4, font='TkTooltipFont')
        label.pack()
        window.update_idletasks()
        # Keep the tip on screen (800 x 600 windows near the edge).
        width, height = window.winfo_reqwidth(), window.winfo_reqheight()
        x = max(0, min(x, self.widget.winfo_screenwidth() - width - 4))
        if y + height > self.widget.winfo_screenheight():
            y = self.widget.winfo_rooty() - height - 4
        window.wm_geometry(f'+{x}+{y}')

    def _hide(self, event=None):
        if self.job is not None:
            self.widget.after_cancel(self.job)
            self.job = None
        if self.window is not None:
            self.window.destroy()
            self.window = None


class HeaderBar(ttk.Frame):
    """Graphite title band: application name left, context and actions right."""
    def __init__(self, parent, title, context=None):
        super().__init__(parent, style='Header.TFrame', padding=(12, 7))
        ttk.Label(self, text=title, style='Header.TLabel').pack(side='left')
        self.actions = ttk.Frame(self, style='Header.TFrame')
        self.actions.pack(side='right')
        if context is not None:
            ttk.Label(self, textvariable=context, style='HeaderInfo.TLabel').pack(side='right', padx=(0, 12))


class StatusBar(ttk.Frame):
    """Single-line status strip pinned to the bottom of a window."""
    def __init__(self, parent, variable, **label_options):
        super().__init__(parent, style='Status.TFrame')
        self.label = ttk.Label(self, textvariable=variable, style='Status.TLabel', **label_options)
        self.label.pack(side='left', fill='x', expand=True)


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
        self.canvas = tk.Canvas(self, highlightthickness=0, background=PAPER, width=1, height=1)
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

    # Flat key colours: (normal, unavailable, selected, sounding).
    WHITE_KEY = ('#ffffff', '#dcdcdc', '#c9c9c9', '#5a5a5a')
    BLACK_KEY = ('#1f1f1f', '#8a8a8a', '#6e6e6e', '#5a5a5a')
    RULER = 16

    def __init__(self, parent, on_key, *, compact=False):
        super().__init__(parent)
        white_height, black_height = (56, 35) if compact else (76, 47)
        height = self.RULER + white_height + 2
        self.canvas = tk.Canvas(self, height=height, highlightthickness=0, background=GRAPHITE)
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
                black.append((midi, white_count*self.WIDTH-10))
                continue
            x = white_count*self.WIDTH
            # Name only the C of each octave; the ruler carries the octave number.
            label = note_name(midi) if midi % 12 == 0 else ''
            self._key(midi, x, self.WIDTH, white_height, label, on_key)
            if midi % 12 == 0:
                self.canvas.create_line(x, 2, x, self.RULER - 2, fill='#6a6a6a')
                self.canvas.create_text(x+4, self.RULER // 2, text=f'Octave {midi//12-1}', anchor='w',
                                        fill=ON_GRAPHITE_MUTED, font=('TkDefaultFont', 8))
            white_count += 1
        for midi, x in black:
            self._key(midi, x, 20, black_height, '', on_key)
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
        button = tk.Button(self.canvas, text=label, fg='white' if black else MUTED,
                           activebackground='#bdbdbd' if not black else '#4a4a4a',
                           activeforeground=INK if not black else 'white',
                           relief='solid', bd=1, highlightthickness=0, anchor='s', pady=2,
                           font=('TkDefaultFont', 7), cursor='hand2',
                           command=lambda: on_key(midi))
        self.keys[midi] = button
        self.centers[midi] = x+width/2
        self.canvas.create_window(x, self.RULER, window=button, width=width, height=height, anchor='nw')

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
            normal, unavailable, chosen, sounding = self.BLACK_KEY if black else self.WHITE_KEY
            background = normal if midi in allowed else unavailable
            if midi == selected:
                background = sounding if playing else chosen
            foreground = 'white' if black or (midi == selected and playing) else MUTED
            if midi == selected and not playing:
                foreground = INK
            button.configure(bg=background, fg=foreground, disabledforeground='#9a9a9a',
                             state='normal' if enabled else 'disabled',
                             relief='sunken' if midi == selected else 'solid')

    def reveal(self, midi):
        width = max(1, self.canvas.winfo_width())
        if width <= 1:
            return
        x = self.centers[midi]
        left = self.canvas.canvasx(0)
        if x-20 < left or x+20 > left+width:
            self.canvas.xview_moveto(max(0., min(1., (x-width/2)/self.total_width)))
