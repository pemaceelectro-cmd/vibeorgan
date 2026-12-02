"""Adapter from sequencer events to native organ rendering."""
from collections import defaultdict

from native_organ import NativeEngine


class NativeOfflineEngine:
    """MIDI renderer adapter. Note ownership remains with the MIDI event layer."""

    def __init__(self, organ, wet_db, workers, a4, temperament):
        from pitch_resampler import TEMPERAMENTS, ratios
        ratios(a4, temperament)
        self.organ = organ
        self.engine = NativeEngine(organ, workers=workers)
        self.keys = defaultdict(list)
        self.started = self.max_pipes = self.missing = 0
        self.tail_seconds = 1.4 * max(organ.layout.room.rt60_bands) + 2. + 2.5
        if not self.engine.call('tuning', a4, TEMPERAMENTS.index(temperament)):
            raise ValueError('Invalid native tuning')
        if wet_db is not None:
            self.engine.call('wet', wet_db)

    def on(self, source, division, note):
        d = self.engine.divisions[division]
        before = self.engine.call('active')
        self.engine.call('note', d, note, 1)
        self.keys[source].append((d, note))
        after = self.engine.call('active')
        self.started += max(0, after - before)
        self.max_pipes = max(self.max_pipes, after)
        if not self.organ.stops_for_key(note, division):
            self.missing += 1

    def off(self, source):
        if not self.keys.get(source):
            return
        d, note = self.keys[source].pop(0)
        self.engine.call('note', d, note, 0)
        if not self.keys[source]:
            del self.keys[source]

    def change(self, state):
        if 'trem' in state:
            for d, i in self.engine.divisions.items():
                rate, depth = state['trem'].get(d, (5., 0.))
                self.engine.call('trem', i, rate, depth)
        if 'stops' in state:
            enabled = set(state['stops'])
            for i, entry in enumerate(self.organ.registration):
                entry.enabled = i in enabled
                self.engine.call('stop', i, int(entry.enabled))
        if 'couplers' in state:
            self.organ.set_couplers(state['couplers'])
            for a, i in self.engine.divisions.items():
                for b, j in self.engine.divisions.items():
                    if i != j:
                        self.engine.call('coupler', i, j, int((a, b) in self.organ.couplers))
        self.max_pipes = max(self.max_pipes, self.engine.call('active'))

    def all_off(self):
        self.engine.call('all_off')
        self.keys.clear()

    def close(self):
        self.engine.close()

    def render(self, n):
        return self.engine.render(n)
