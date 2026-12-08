"""VibeOrgan Studio: one window, three editing workspaces, portable nested documents."""
import tkinter as tk
from tkinter import ttk, messagebox

from ui_common import configure_style, ScrollablePanel, HeaderBar
from voice_editor import OrganGUI
from stop_editor import StopBuilder
from registration_editor import OrganBuilder
from section_stop import Stop
from stop_io import Voice
from audio_controller import AudioController


class ScrollWorkspace(ttk.Frame):
    """Keep the piano pinned while the editor body scrolls on small screens."""
    def __init__(self, parent, min_width, min_height):
        super().__init__(parent)
        self.actions = ttk.Frame(self, padding=(8, 5), style='Toolbar.TFrame')
        self.actions.pack(fill='x')
        self.keyboard = ttk.Frame(self, padding=(6, 0, 6, 4))
        self.keyboard.pack(side='bottom', fill='x')
        self.panel = ScrollablePanel(self, min_width, min_height)
        self.panel.pack(fill='both', expand=True)
        self.canvas, self.content = self.panel.canvas, self.panel.content

    def resize(self):
        self.panel.resize()


# Coordinates the three editors; editing copies are transferred explicitly.
class StudioApp:
    """Coordinates editing copies explicitly; the Organ tab owns the room."""
    def __init__(self, root):
        self.root = root
        configure_style(root)
        root.title('VibeOrgan Studio 0.3.3 — Instrument workshop')
        root.geometry(f'{min(1160,root.winfo_screenwidth()-40)}x{min(850,root.winfo_screenheight()-90)}')
        root.minsize(640, 480)
        self.context = tk.StringVar(value='')
        HeaderBar(root, 'VibeOrgan Studio', self.context).pack(fill='x')
        self.tabs = ttk.Notebook(root)
        self.tabs.pack(fill='both', expand=True, pady=(2, 0))
        # Minimum content widths stay below the 800 px window minus its scrollbar.
        self.pages = [ScrollWorkspace(self.tabs, w, h) for w, h in ((740, 510), (740, 580), (720, 420))]
        for page, title in zip(self.pages, ('1  Voices', '2  Stops', '3  Organ')):
            self.tabs.add(page, text=title)
        voice, stop, organ = self.pages
        self.transport = AudioController()
        self.organ = OrganBuilder(organ.content, embedded=True, keyboard_parent=organ.keyboard, transport=self.transport)
        self.voice = OrganGUI(voice.content, embedded=True, keyboard_parent=voice.keyboard,
                              preview_layout=self.organ.organ.layout, transport=self.transport)
        self.stop = StopBuilder(stop.content, embedded=True, keyboard_parent=stop.keyboard,
                                organ_context=self.organ.organ, transport=self.transport)
        self.organ.on_document_change = self.sync_context
        self.organ.name.trace_add('write', lambda *_: self.update_context_label())
        self.stop_checkout = None
        self.voice_checkout = None
        self.active = None
        self._actions(voice.actions, [('Add to stop library', self.send_voice), ('Update edited voice', self.update_voice)])
        self._actions(stop.actions, [('Edit library voice', self.edit_voice), ('Add stop to organ', self.send_stop), ('Update edited stop', self.update_stop)])
        self._actions(organ.actions, [('Edit selected stop', self.edit_stop), ('MIDI Offline…', self.organ.open_offline)])
        self.tabs.select(2)
        self.tabs.bind('<<NotebookTabChanged>>', self.tab_changed)
        root.protocol('WM_DELETE_WINDOW', self.close)
        self.tab_changed()

    @staticmethod
    def _actions(parent, actions):
        # Transfers between workspaces: the first one is the primary step.
        ttk.Label(parent, text='Transfer', style='Toolbar.TLabel').pack(side='left', padx=(0, 8))
        for i, (title, action) in enumerate(actions):
            ttk.Button(parent, text=title, command=action,
                       style='Accent.TButton' if i == 0 else 'TButton').pack(side='left', padx=(0, 6))

    def show(self, index):
        self.tabs.select(index)
        self.tab_changed()

    def error(self, error):
        messagebox.showerror('VibeOrgan Studio', str(error), parent=self.root)

    def pause(self, index):
        if index == 0:
            if self.voice.playing:
                self.voice.toggle()
            editor = self.voice
        elif index == 1:
            self.stop.audio.release()
            self.stop.playing = False
            self.stop.update_key()
            editor = self.stop
        else:
            self.organ.release()
            editor = self.organ
        try:
            editor.close_transport()
        except Exception as exc:
            self.error(exc)

    def sync_context(self):
        """The current Organ is the sole source of acoustics, even for previews."""
        document = self.organ.organ
        self.update_context_label()
        if self.voice.preview_layout != document.layout:
            self.voice.adopt_preview_layout(document.layout, document.name)
        else:
            self.voice.preview_room_label.set(self.organ.name.get())
        self.stop.set_context(document)

    def update_context_label(self):
        name = self.organ.name.get()
        name = name if len(name) <= 52 else name[:51].rstrip() + '…'
        self.context.set(f'{name}  ·  {len(self.organ.organ.layout.zones)} zones')

    def tab_changed(self, _=None):
        index = self.tabs.index('current')
        if index == self.active:
            return
        if self.active is not None:
            self.pause(self.active)
        self.active = index
        self.sync_context()
        self.pages[index].resize()

    def send_voice(self):
        try:
            voice = Voice.from_data(self.voice.current_voice_data())
            key = self.stop.model.add_voice(voice)
            self.stop.dirty = True
            self.stop.refresh_library(key)
            self.stop.status.set('Voice copied into library; add it to a section to sound')
            self.show(1)
        except Exception as exc:
            self.error(exc)

    def edit_voice(self):
        try:
            selected = self.stop.library_tree.selection()
            if not selected:
                raise ValueError('Select a library voice first')
            key = selected[0]
            voice = self.stop.model.library[key]
            if not self.voice.adopt_voice_data(voice.encode()):
                return
            self.voice_checkout = (self.stop.model, key, voice, self.voice.current_key, self.voice.import_revision)
            self.show(0)
        except Exception as exc:
            self.error(exc)

    def update_voice(self):
        try:
            if self.voice_checkout is None:
                raise ValueError('Open a library voice for editing first')
            stop, key, original, voice_key, revision = self.voice_checkout
            if stop is not self.stop.model or stop.library.get(key) is not original or self.voice.current_key != voice_key or self.voice.import_revision != revision:
                raise ValueError('The edited voice no longer matches the original library entry')
            voice = Voice.from_data(self.voice.current_voice_data(), original.source)
            stop.replace_voice(key, voice)
            self.voice_checkout = (stop, key, voice, voice_key, revision)
            # An undo section may still point to the former bank.
            self.stop.deleted_section = None
            self.stop.dirty = True
            self.stop.refresh_library(key)
            self.stop.refresh_all()
            self.voice.mark_saved()
            self.show(1)
        except Exception as exc:
            self.error(exc)

    def current_stop(self):
        self.stop.commit_volumes()
        self.stop.model.name = self.stop.name.get()
        self.stop.model.encode()
        return self.stop.model

    def send_stop(self):
        try:
            self.organ.organ.add_stop(self.current_stop(), enabled=False)
            self.organ.dirty = True
            self.organ.refresh()
            self.organ.tree.selection_set(str(len(self.organ.organ.registration)-1))
            self.stop.dirty = False
            self.show(2)
        except Exception as exc:
            self.error(exc)

    def edit_stop(self):
        try:
            index = self.organ.index()
            if index is None:
                raise ValueError('Select a stop first')
            if not self.stop.confirm_discard():
                return
            document = self.organ.organ
            entry = document.registration[index]
            self.sync_context()
            draft = Stop.decode(entry.stop.encode())
            self.stop.adopt(draft)
            self.stop_checkout = (document, entry, entry.stop, draft, entry.stop.division_id)
            self.show(1)
        except Exception as exc:
            self.error(exc)

    def update_stop(self):
        try:
            if self.stop_checkout is None:
                raise ValueError('Open an organ stop for editing first')
            document, entry, original, draft, division = self.stop_checkout
            if document is not self.organ.organ or entry not in document.registration or entry.stop is not original or draft is not self.stop.model or original.division_id != division:
                raise ValueError('The edited stop no longer matches the organ entry')
            index = next(i for i, e in enumerate(document.registration) if e is entry)
            document.replace_stop(index, self.current_stop())
            self.stop_checkout = (document, entry, entry.stop, draft, entry.stop.division_id)
            self.organ.dirty = True
            self.stop.dirty = False
            self.organ.refresh()
            self.organ.tree.selection_set(str(index))
            self.show(2)
        except Exception as exc:
            self.error(exc)

    def close(self):
        if self.voice.calibrating and not messagebox.askyesno('Tuning', 'Cancel the running tuning operation and close?', parent=self.root):
            return
        if not self.voice.calibrating and self.voice.has_unsaved() and not messagebox.askyesno('Unsaved voices', 'Discard unexported voice edits?', parent=self.root):
            return
        if not self.stop.confirm_discard() or not self.organ.confirm():
            return
        for editor in (self.voice, self.stop, self.organ):
            editor.shutdown()
        self.root.destroy()


def main():
    root = tk.Tk()
    StudioApp(root)
    root.mainloop()


if __name__ == '__main__':
    main()
