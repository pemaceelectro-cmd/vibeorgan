"""Export portable voice and stop examples from the tuned factory.

Recipes specify only composition, gain, detune and section boundaries.
They never modify acoustic parameters or tuning.
"""
from dataclasses import dataclass
from pathlib import Path

import bank_io as io
from gain_ui import db_to_gain
from json_io import read_json, write_json_atomic
from pitch import playable_notes
from preset_catalog import CATALOG
from section_stop import Stop
from stop_io import Voice
from mutation_ranks import RANKS, derive_rank
from example_names import english_file_label
from flue_level_curve import follow_level_curve
from celeste_tuning import celeste_sections

ROOT = Path(__file__).resolve().parent



@dataclass(frozen=True)
class PipeRecipe:
    voice: str
    db: float = 0.
    cents: float = 0.


@dataclass(frozen=True)
class SectionRecipe:
    start: int
    pipes: tuple[PipeRecipe, ...]
    db: float = 0.


@dataclass(frozen=True)
class StopRecipe:
    name: str
    sections: tuple[SectionRecipe, ...]
    master_db: float = -6.


def section(start, *pipes, db=0.):
    return SectionRecipe(start, tuple(PipeRecipe(*p) for p in pipes), db)


# Illustrative general-purpose examples, not copies of historical specifications.
# Mixture extensions beyond normal manual compass progressively reduce high ranks.
COMPOUND_STOPS = (
    StopRecipe('Fourniture III', (
        section(36, ('Super Octave', -2.), ('Principal 1 1/3', -3.), ('Principal 1', -6.)),
        section(60, ('Twelfth', -2.), ('Super Octave', -3.), ('Principal 1 1/3', -4.)),
        section(84, ('Octave', -3.), ('Twelfth', -4.), ('Super Octave', -5.)),
        section(108, ('Principal', -5.), ('Octave', -5.), ('Twelfth', -6.)),
        section(114, ('Principal', -3.), ('Octave', -4.)),
        section(120, ('Principal', -1.)),
    )),
    StopRecipe('Cornet V (treble)', (
        section(60, ('Bourdon', 0.), ('Flute 4', -1.), ('Nazard', -2.), ('Piccolo', -3.), ('Tierce', -3.)),
        section(102),
    ), -8.),
    StopRecipe('Sesquialtera II (flute-coloured)', (
        section(36, ('Nazard', 0.), ('Tierce', -1.)),
        section(108),
    ), -5.),
    # The celeste rank beats slowly in the bass, faster in the treble (celeste_tuning.py).
    StopRecipe('Salicional Celeste II', (
        section(0, ('Salicional', 0.)),
        *(section(start, ('Salicional', 0.), ('Salicional', -1.5, cents), db=-2.5)
          for start, cents in celeste_sections(48)),
    ), -3.),
    StopRecipe('Cymbale II', (
        section(36, ('Principal 1 1/3', -1.), ('Principal 1', -3.)),
        section(54, ('Super Octave', -2.), ('Principal 1 1/3', -3.)),
        section(78, ('Twelfth', -2.), ('Super Octave', -3.)),
        section(102, ('Octave', -3.), ('Twelfth', -4.)),
        section(114, ('Principal', -4.), ('Octave', -4.)),
        section(120, ('Principal', -1.)),
    )),
    StopRecipe('Flute Celeste II', (
        section(0, ('Open Flute', 0.)),
        section(48, ('Open Flute', 0.), ('Open Flute', -2.5, 4.), db=-2.5),
    ), -3.),
)


# Pure harmonic ranks; not equal-tempered semitone transpositions.
CHORUS_RANKS = {1: 'Principal', 2: 'Octave', 3: 'Twelfth',
                4: 'Super Octave', 6: 'Principal 1 1/3', 8: 'Principal 1',
                12: 'Principal 2/3', 16: 'Principal 1/2', 24: 'Principal 1/3'}


def chorus(name, breaks, master_db=-9.):
    """Independent chorus ranks, with quieter upper fifths and small pipes."""
    regions = tuple(section(start, *((CHORUS_RANKS[r], -2. - (2. if r % 3 == 0 else 0.)
                                      - (2. if r >= 8 else 0.)) for r in ratios))
                    for start, ratios in breaks)
    return StopRecipe(name, regions + (section(102),), master_db)


# Representative break schemes adapted to the C/F-sharp editor grid.
# The stop files cover MIDI 36..101; instrument compass limits the top note.
ADDITIONAL_STOPS = (
    chorus('Mixture IV', ((36, (4, 6, 8, 12)), (60, (3, 4, 6, 8)),
                           (84, (2, 3, 4, 6)), (96, (1, 2, 3, 4)))),
    chorus('Swell Mixture IV', ((36, (6, 8, 12, 16)), (48, (4, 6, 8, 12)),
                                 (72, (3, 4, 6, 8)), (90, (2, 3, 4, 6)))),
    chorus('Fourniture IV', ((36, (4, 6, 8, 12)), (54, (3, 4, 6, 8)),
                              (66, (2, 3, 4, 6)), (84, (1, 2, 3, 4)))),
    chorus('Cymbale III', ((36, (12, 16, 24)), (42, (8, 12, 16)),
                            (54, (6, 8, 12)), (66, (4, 6, 8)),
                            (78, (3, 4, 6)), (90, (2, 3, 4))), -11.),
    chorus('Scharf IV', ((36, (8, 12, 16, 24)), (42, (6, 8, 12, 16)),
                         (48, (4, 6, 8, 12)), (60, (3, 4, 6, 8)),
                         (72, (2, 3, 4, 6)), (90, (1, 2, 3, 4))), -10.),
    chorus('Rauschquinte II', ((36, (3, 4)),), -6.),
    StopRecipe('Tertian II (flute-coloured)', (
        section(36, ('Tierce', -2.), ('Larigot', -1.)), section(102)), -6.),
)


def file_stem(index, name):
    return f'{index:02d} {english_file_label(name)}'


def native_references(ratio):
    notes = playable_notes(ratio)
    return sorted(set(io.DEFAULT_REFERENCES).intersection(notes) | {notes[0], notes[-1]})


def build_stop(recipe, voices):
    stop = Stop()
    stop.name = recipe.name
    stop.master = db_to_gain(recipe.master_db)
    for region in recipe.sections:
        if region.start:
            stop.add_break(region.start)
        stop.sections[region.start].gain = db_to_gain(region.db)
        for pipe in region.pipes:
            voice_id = stop.add_voice(voices[pipe.voice])
            stop.add_pipe(region.start, voice_id, gain=db_to_gain(pipe.db),
                          detune_cents=pipe.cents)
    return follow_level_curve(stop)


def export(root=ROOT.parent / 'examples'):
    voice_dir, stop_dir = root / 'voices', root / 'stops'
    for directory in (voice_dir, stop_dir):
        directory.mkdir(parents=True, exist_ok=True)
    banks, ratios, _ = io.load_factory_catalog()
    characters = io.factory_characters()
    voices = {}
    for index, preset in enumerate(CATALOG, 1):
        key = preset.kind, preset.name
        stem = file_stem(index, preset.name)
        path = voice_dir / (stem + io.VOICE_EXTENSION)
        data = io.encode_bank(key, banks[key], native_references(ratios[key]),
                              ratios[key], characters.get(key))
        write_json_atomic(path, data)
        voices[preset.name] = Voice.from_data(data, path.name)
        recipe = StopRecipe(preset.name, (section(0, (preset.name,)),), -3.)
        build_stop(recipe, voices).save(stop_dir / stem)
    for index, recipe in enumerate(COMPOUND_STOPS, len(CATALOG)+1):
        build_stop(recipe, voices).save(stop_dir / file_stem(index, recipe.name))
    offset = len(CATALOG) + len(COMPOUND_STOPS)
    extensions = read_json(ROOT / 'mutation_extensions.json')
    for index, recipe in enumerate(RANKS, offset+1):
        stem = file_stem(index, recipe.name)
        path = voice_dir / (stem + io.VOICE_EXTENSION)
        voice = derive_rank(recipe, voices[recipe.parent], native_references, path.name,
                            extensions.get(recipe.name, {}))
        write_json_atomic(path, voice.encode())
        voices[recipe.name] = voice
        single = StopRecipe(recipe.name, (section(0, (recipe.name,)),), -6.)
        build_stop(single, voices).save(stop_dir / stem)
    for index, recipe in enumerate(ADDITIONAL_STOPS, offset+len(RANKS)+1):
        build_stop(recipe, voices).save(stop_dir / file_stem(index, recipe.name))
    return len(voices), len(voices) + len(COMPOUND_STOPS) + len(ADDITIONAL_STOPS)


if __name__ == '__main__':
    voices, stops = export()
    from export_organs import export as export_organs
    from generic_organs import export as export_generic
    from tonal_styles import export_styles
    from stop_io import load_voice
    base = ROOT.parent / 'examples'
    library = {v.name: v for v in map(load_voice, (base/'voices').glob('*.voice.organ'))}
    export_styles(base/'tonal', library, sorted((base/'stops').glob('*.stop.json')))
    print(f'Exported {voices} base voices, {stops} base stops, two tonal libraries, '
          f'{export_generic()} example organs and {export_organs()} catalogue organs (bonus/).')
