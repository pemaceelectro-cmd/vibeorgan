"""Build autonomous examples from published stop dispositions.
No external voice/stop files are required at playback; sources are only build inputs.
"""
from flue_level_curve import follow_level_curve
import reed_levels
from pathlib import Path
from catalogue_30 import RECIPES as ORIGINAL_CATALOGUE, ORIGINAL
from catalogue_additions import ADDITIONS, ABSENT_KEYS, DEFAULT_TREBLE_STOPS, DERIVED, STOP_MODELS
from catalogue_extra import EXTRA, ABSENT_KEYS as EXTRA_ABSENT_KEYS, STOP_MODELS as EXTRA_STOP_MODELS
from catalogue_stereo import catalogue_stereo
from catalogue_voicing import extend_voices, SPECIAL as CATALOGUE_SPECIAL
from organ_model import Organ
from dataclasses import replace
from organ_layout import Layout, load_preset
from vibeverb_dsp import default_sdn_space
from instrument_placement import instrument_zones
from room_assignments import assign_room
from shared_fdn_calibration import calibrate
from section_stop import Stop
from json_io import read_json
from gain_ui import db_to_gain
from export_presets import chorus, build_stop, StopRecipe, section
from stop_io import load_voice
from tonal_styles import style_library, styled_stop
from harmonic_flute import overblow_stop
from celeste_tuning import celeste_sections

ROOT = Path(__file__).resolve().parent.parent / 'examples'
# Catalogue organs are written outside the repository; the examples are the generic organs.
OUTPUT = Path(__file__).resolve().parent.parent / 'bonus' / 'organs'
# Unpublished breaks are illustrative, not transcribed. English bass intervals
# are documented; 19=1 1/3', 22=1', 26=2/3', 15=2'.
SPECIAL = {
    'Cornet III': StopRecipe('Cornet III', (section(60, ('Nazard', 0.), ('Piccolo', -2.), ('Tierce', -2.)), section(102)), -8.),
    'Fourniture II': chorus('Fourniture II', ((36, (4, 6)), (60, (3, 4)), (84, (2, 3)))),
    'Cymbale IV': chorus('Cymbale IV', ((36, (8, 12, 16, 24)), (42, (6, 8, 12, 16)), (54, (4, 6, 8, 12)), (66, (3, 4, 6, 8)), (78, (2, 3, 4, 6)), (90, (1, 2, 3, 4))), -11.),
    'English 19-22-26': chorus('English 19-22-26', ((36, (6, 8, 12)), (48, (4, 6, 8)), (72, (3, 4, 6)), (84, (2, 3, 4)))),
    'English 15-19-22': chorus('English 15-19-22', ((36, (4, 6, 8)), (60, (3, 4, 6)), (84, (2, 3, 4)))),
    'Resultant 32': StopRecipe('Resultant 32', (section(0, ('Principal Bass',), ('Gross Quint 10 2/3', -6.)),), -6.),
}

SPECIAL.update(CATALOGUE_SPECIAL)
SPECIAL.update(STOP_MODELS)
SPECIAL.update(EXTRA_STOP_MODELS)
ABSENT_KEYS = {**ABSENT_KEYS, **EXTRA_ABSENT_KEYS}
RECIPES = tuple(map(assign_room, ORIGINAL_CATALOGUE + ADDITIONS + EXTRA))

def model_stop(model, files, voices):
    if model in SPECIAL:
        return build_stop(SPECIAL[model], voices)
    if ':' in model:
        # Celeste (sharp) and Unda (Unda maris, flat): one detuned rank from C3, with a
        # slowly changing beat (celeste_tuning.py). Other kinds: the rank from C4.
        kind, bank = model.split(':', 1)
        stop = Stop()
        celeste = kind in ('Celeste', 'Unda')
        stop.master = db_to_gain(-5. if celeste else -3.)
        key = stop.add_voice(voices[bank])
        if celeste:
            for start, cents in celeste_sections(48, voices[bank].voice_ratio, kind == 'Unda'):
                stop.add_break(start)
                stop.add_pipe(start, key, detune_cents=cents)
        else:
            stop.add_break(60)
            stop.add_pipe(60, key)
        return stop
    if model.replace("/", "-") not in files and model in voices:
        return build_stop(StopRecipe(model, (section(0, (model,)),), -3.), voices)
    return Stop.decode(read_json(files[model.replace('/', '-')]))


def example_sdn_layout(name, layout):
    """Use the assigned building's dimensions and decay with a compatible SDN graph."""
    if name == '06 French Neoclassical - Paris - Notre Dame choir':
        # The measured room changes the box. Keep the existing case positions
        # relative to its dimensions, with the original divisions and pipe spread.
        preset = '27 SDN France - Notre-Dame de Paris 1987'
        room = load_preset(preset)
        old = layout.room
        zones = tuple(replace(z, x=z.x/old.width*room.width, y=z.y/old.depth*room.depth,
                              z=z.z/old.height*room.height) for z in layout.zones)
        return replace(layout, room=room, zones=zones, preset=preset)

    room = layout.room
    template = layout.preset[:2]
    low = name.lower()
    if template == '01' and 'chamber' in low:
        family = 'chamber'
    elif template in ('01', '09', '10', '11'):
        # Compact gallery, timber-roofed or single-nave buildings.
        family = 'chapel'
    elif template in ('05', '06', '07', '08'):
        family = 'cathedral'
    else:
        family = default_sdn_space(room.width, room.depth, room.height).rsplit('_', 1)[0]
    if ('baroque' in low and 'neo-baroque' not in low) or 'classical' in low:
        character = 'clear'
    elif 'romantic' in low:
        character = 'warm'
    else:
        character = 'neutral'
    room = replace(room, sdn_space=f'{family}_{character}', sdn_decay='room')
    return replace(layout, room=room)


def build_organ(recipe, files, voices, placement=None, finish_layout=None, absent_keys=None,
                flue_trim_db=0.):
    """Catalogue organ by default. The generic examples (generic_organs.py) pass their own
    placement, layout finishing (SDN graph and pipe stereo), absent keys and flue trim, since
    the catalogue tables are keyed by the two-digit organ number."""
    room = load_preset(recipe.church)
    zones = instrument_zones(recipe, room, placement)
    layout, _ = calibrate(Layout(room, zones, recipe.church))
    if finish_layout is None:
        layout = catalogue_stereo(example_sdn_layout(recipe.name, layout), recipe.name)
    else:
        layout = finish_layout(layout)
    if absent_keys is None:
        absent_keys = ABSENT_KEYS.get(recipe.name[:2], ())
    organ = Organ(recipe.name, layout)
    organ.master = db_to_gain(recipe.master_db)
    styled = style_library(voices, recipe.style)
    for d in recipe.divisions:
        organ.compasses[d.id] = (d.low, d.low+d.keys-1)
        for i, (label, model) in enumerate(d.stops):
            stop = styled_stop(model_stop(model, files, voices), styled)
            stop.name = label
            stop.division_id = d.id
            # Distinct volume for the two generic diapason models, not measured voicing.
            if label == 'Open Diapason II 8':
                stop.master *= db_to_gain(-3.)
            # Select one useful foundation per division, never a mixture/celeste.
            enabled = (i == 0 or model in DEFAULT_TREBLE_STOPS
                       or (d.id == 'great' and i == 1 and model == 'Principal'))
            for pipe in (p for region in stop.sections.values() for p in region.pipes):
                for note in absent_keys:
                    pipe.curve[note] = 0.
            follow_level_curve(stop, *organ.compasses[d.id])
            # Reed stops: level above the principals and slope along the compass (reed_levels.py).
            reed_levels.apply(stop, recipe.name, label)
            # Generic examples: flues lowered when a reed cannot reach its target (+12 dB cap).
            if flue_trim_db and reed_levels.reed_family(stop) is None:
                stop.master *= db_to_gain(flue_trim_db)
            overblow_stop(stop, organ.compasses[d.id][1])  # harmonic flutes: overblown treble
            organ.add_stop(stop, enabled)
    # Pedalboards without their own ranks are playable through a coupler.
    if any(d.id == "pedal" and not d.stops for d in recipe.divisions):
        organ.set_couplers((("pedal", "great"),))
    return organ


def export(root=ROOT, recipes=RECIPES, output=OUTPUT):
    """Stops and voices are read from root; the organs are written to output."""
    output = Path(output)
    output.mkdir(parents=True, exist_ok=True)
    files = {read_json(p)['name'].replace('/', '-'): p for p in (root/'stops').glob('*.stop.json')}
    voices = {v.name: v for v in map(load_voice, (root/'voices').glob('*.voice.organ'))}
    extend_voices(voices)
    extend_voices(voices, DERIVED)
    for recipe in recipes:
        build_organ(recipe, files, voices).save(output/recipe.name)
    # Remove superseded generated examples only, not arbitrary user documents.
    legacy = ('01 Chapel Organ', '02 Parish Gallery Organ', '03 Cathedral Antiphonal Organ', '04 French Classical Abbey', '05 Romantic Parish Organ', '06 English Abbey Organ', '07 Large Cathedral Organ', '08 Occupied Gothic Cathedral')
    if recipes == RECIPES:
        for name in legacy + tuple(r.name for r in ORIGINAL):
            (output/(name+'.organ.json')).unlink(missing_ok=True)
    return len(recipes)

if __name__ == '__main__':
    print(f'Exported {export()} documented organs.')
