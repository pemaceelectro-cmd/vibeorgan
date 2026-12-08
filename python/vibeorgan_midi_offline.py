#!/usr/bin/env python3
"""VibeOrgan MIDI Offline 0.3.0 — CLI entry point and public API.

The score, renderer and interface live in their respective modules.
The imports below preserve the existing public entry points.
"""
import argparse
from engine_utils import SAMPLE_RATE as SR
from organ_model import Organ
from midi_score import MidiScore, save_project, load_project, validate_routing
from midi_render import BLOCK, OfflineEngine, next_preview_start, render, export_wav
from midi_editor_ui import PianoRoll, gui

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--organ')
    p.add_argument('--organ-stdin', action='store_true', help=argparse.SUPPRESS)
    p.add_argument('--midi')
    p.add_argument('--output')
    p.add_argument('--route', action='append', default=[], help='track:channel:division (1-based), repeatable; * matches all')
    p.add_argument('--speed', type=float, default=1)
    p.add_argument('--transpose', type=int, default=0)
    p.add_argument('--wet-db', type=float)
    p.add_argument('--tail', type=float)
    p.add_argument('--no-normalize', action='store_true')
    p.add_argument('--workers', type=int, default=1, help='Offline pipe workers (1–16)')
    a = p.parse_args()
    if a.organ_stdin:
        if any((a.organ, a.midi, a.output)):
            p.error('--organ-stdin is for GUI transfer only')
        import sys
        from offline_bridge import read_snapshot
        try:
            with sys.stdin.buffer as stream:
                initial = read_snapshot(stream)
        except Exception as exc:
            import tkinter as tk
            from tkinter import messagebox
            from ui_common import configure_english
            root = tk.Tk()
            configure_english(root)
            root.withdraw()
            messagebox.showerror('Organ transfer', str(exc), parent=root)
            root.destroy()
            return
        gui(initial)
        return
    if a.organ and not a.midi and not a.output:
        gui(Organ.load(a.organ))
        return
    if not any((a.organ, a.midi, a.output)):
        gui()
        return
    if not all((a.organ, a.midi, a.output)):
        p.error('Provide --organ, --midi and --output')
    organ = Organ.load(a.organ)
    score = MidiScore(a.midi)
    routes = {}
    for spec in a.route:
        t, c, d = spec.split(':')
        organ.layout.require_division(d)
        for k in score.routes:
            if (t == '*' or int(t) == k[0]+1) and (c == '*' or int(c) == k[1]+1):
                routes[k] = d
    if not routes:
        p.error('Provide at least one matching --route')
    print(export_wav(a.output, score, organ, routes, normalize=not a.no_normalize, speed=a.speed, transpose=a.transpose, wet_db=a.wet_db, tail=a.tail, workers=a.workers))
if __name__ == '__main__':
    main()
