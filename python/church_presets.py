"""Reverb presets: 40 generic European churches.

Each preset is a type of building, not a replica of a named one: plausible
dimensions, a decay per octave band, and coupled volumes where the plan has
them. The values follow published surveys (docs/REVERB_RESEARCH.md) and are
design estimates. Running this module writes examples/presets/reverb.
"""
from vibeverb_dsp import Params
import json
import math
from dataclasses import replace
from organ_layout import PRESET_DIR, ORGAN_EXTENSION, Layout, standard_zones
from organ_model import Organ
from late_calibration import calibrate
from vibeverb_dsp import surface_areas

# Target T30 per octave band (63 Hz to 8 kHz) of the late field, -5 to -35 dB
# extrapolated to -60 dB. Each target combines a surface decay, shaped by the
# construction, with air absorption (ISO 9613-1), which sets the 4 and 8 kHz decay
# of large rooms. The shapes are surface decays derived from churches measured per
# octave, relative to their 500 Hz / 1 kHz mean; docs/REVERB_RESEARCH.md lists them.
BANDS = (63, 125, 250, 500, 1000, 2000, 4000, 8000)
SHAPES = {
    # Large stone vaults, median of Notre-Dame, St Paul's, Toledo and the Aachen chapel.
    'stone': (.85, 1., 1.02, 1.02, .98, .87, .8, .8),
    # Small and medium stone churches with timber roofs or furniture: six Romanesque
    # churches of Portugal and the Aachen chapel. The bass does not rise.
    'parish': (.8, .92, .9, 1.01, .99, .95, .91, 1.),
    # Large church with a congregation or full pews; after Murcia cathedral.
    'occupied': (.85, .95, .98, 1.01, .99, .9, .87, 1.),
    # Wooden galleries, timber roofs and panelling absorb the bass and leave the treble
    # to the air: St. Jakobus, Ilmenau, measured from its organ, and the Thomaskirche.
    'timber': (.8, .86, .91, .97, 1.03, 1.03, 1., 1.3),
    # Plastered masonry, stucco and painted vaults: SS. Marcellino e Pietro, Cremona.
    'plaster': (.85, 1.06, 1.08, 1.04, .96, .91, .95, 1.2),
    # Bare ashlar without furniture (Provencal Cistercian abbeys): long bass,
    # porous stone above 1 kHz.
    'bare': (1.25, 1.3, 1.22, 1.09, .91, .72, .6, .55),
}
# Air of an unheated church.
CHURCH_AIR = dict(temperature=288.15, humidity=70.)


def air_absorption(f, temperature=293.15, humidity=50.):
    """ISO 9613-1 attenuation of sound pressure level in dB/m at 101.325 kPa."""
    t0, t01 = 293.15, 273.16
    h = humidity*10**(-6.8346*(t01/temperature)**1.261+4.6151)
    fr_o = 24+4.04e4*h*(.02+h)/(.391+h)
    fr_n = (temperature/t0)**-.5*(9+280*h*math.exp(-4.17*((temperature/t0)**(-1/3)-1)))
    return 8.686*f*f*(1.84e-11*(temperature/t0)**.5+(temperature/t0)**-2.5*(
        .01275*math.exp(-2239.1/temperature)/(fr_o+f*f/fr_o)
        +.1068*math.exp(-3352./temperature)/(fr_n+f*f/fr_n)))


# Sabine limit 0.161 / 4m of a room without surface absorption, m in 1/m.
AIR_DECAY = tuple(.161/(4*air_absorption(f, **CHURCH_AIR)/(10*math.log10(math.e))) for f in BANDS)


def decay_targets(mid, shape):
    """Eight T30 targets whose 500 Hz / 1 kHz mean equals mid."""
    ratio = SHAPES[shape]
    def bands(scale):
        return tuple(1/(1/(scale*r)+1/a) for r, a in zip(ratio, AIR_DECAY))
    lo, hi = .05, 60.
    for _ in range(80):
        scale = (lo+hi)/2
        lo, hi = (scale, hi) if sum(bands(scale)[3:5])/2 < mid else (lo, scale)
    return tuple(round(v, 2) for v in bands(scale))


# Name, room (m), mid T30 (s), shape, wall/floor/ceiling absorption proportions of
# the early reflections, coupled volumes: None for one open volume, or (decay of
# the second volume relative to the first, level of its decay in dB).
#
# One open volume: chapels, small churches, single naves and hall churches.
# Coupled volumes: aisles, transepts, choir, ambulatory or domes behind arches. The
# second decay of St Paul's, London, starts about 7 to 9 dB below the first
# (Anderson and Bratos-Anderson); smaller arches give weaker coupling.
PROFILES = (
 ('01 Intimate Chapel', (8, 14, 6), 1.45, 'parish', (.22, .23, .26), None),
 ('02 Parish Church Occupied', (14, 28, 10), 2.25, 'occupied', (.14, .28, .17), None),
 ('03 Parish Church Stone', (14, 28, 10), 3.05, 'parish', (.12, .10, .14), (1.35, -12.)),
 # Romanesque abbey churches of 7 000 to 15 000 m3 measure about 4 to 6 s.
 ('04 Romanesque Abbey', (19, 42, 16), 4.55, 'stone', (.08, .09, .11), (1.5, -10.)),
 # Large cathedrals measure 4.3 to 6 s occupied, 6.5 to 8 s empty.
 ('05 Gothic Cathedral Occupied', (28, 65, 28), 5.6, 'stone', (.07, .18, .09), (1.6, -9.)),
 ('06 Gothic Cathedral Empty', (28, 65, 28), 7.3, 'stone', (.05, .06, .07), (1.6, -8.)),
 ('07 English Abbey Church', (22, 48, 20), 4.5, 'stone', (.09, .10, .11), (1.5, -10.)),
 ('08 Domed Baroque Cathedral', (35, 80, 35), 8.6, 'stone', (.045, .055, .06), (1.7, -8.)),
 # Wooden galleries and a flat timber ceiling absorb the bass.
 ('09 Lutheran Gallery Church', (13, 30, 12), 2.35, 'timber', (.18, .20, .24), None),
 ('10 Timber-Roofed Village Church', (10, 24, 9), 1.85, 'timber', (.15, .18, .28), None),
 # Wide stone-vaulted single nave of the Midi, with few soft surfaces.
 ('11 Southern Single-Nave Church', (13, 32, 15), 3.7, 'stone', (.07, .09, .08), None),
 # Empty Latin-cross Baroque churches of about 20 000 m3 average 4.4 s; the Cremona church
 # (18 000 m3, stucco) measures 4.0 s.
 ('12 Baroque Abbey Church', (18, 48, 19), 4.2, 'plaster', (.08, .10, .09), (1.5, -10.)),
 ('13 Gothic Collegiate Church', (20, 56, 22), 5.15, 'stone', (.07, .12, .08), (1.6, -9.)),
 ('14 Small Romanesque Church', (7, 19, 7), 2.3, 'parish', (.08, .10, .20), None),
 ('15 Romanesque Church with Aisles', (14, 28, 9), 2.9, 'parish', (.08, .10, .16), (1.3, -12.)),
 ('16 Rural Stone Chapel', (6, 13, 5.5), 1.65, 'parish', (.10, .14, .24), None),
 ('17 Barrel-Vaulted Church', (9, 29, 11.5), 3.2, 'parish', (.08, .10, .08), None),
 ('18 Plastered Village Church', (8, 22, 8), 2.1, 'plaster', (.10, .14, .14), None),
 ('19 Convent Chapel', (10, 21, 8), 1.9, 'plaster', (.10, .18, .14), None),
 ('20 Monastic Church', (16, 43, 11), 3.5, 'parish', (.08, .10, .12), (1.35, -11.)),
 # Bare Cistercian abbeys of Provence measure 5 to 7 s at mid frequencies.
 ('21 Cistercian Abbey Church Bare', (20, 40, 15), 6.2, 'bare', (.05, .05, .05), (1.3, -11.)),
 ('22 Cistercian Abbey Church Furnished', (20, 40, 15), 4.3, 'stone', (.08, .14, .08), (1.35, -11.)),
 ('23 Gothic Parish Church', (18, 45, 16), 4.2, 'stone', (.08, .12, .09), (1.5, -10.)),
 # Three naves of equal height behave as one volume.
 ('24 Gothic Hall Church', (22, 48, 18), 4.9, 'stone', (.07, .11, .08), None),
 ('25 Flamboyant Town Church', (20, 60, 21), 5.3, 'stone', (.07, .11, .08), (1.6, -9.)),
 ('26 High Gothic Cathedral with Ambulatory', (34, 80, 33), 7.6, 'stone', (.05, .07, .06), (1.6, -8.)),
 # The organ stands in the choir; the larger nave answers through the crossing.
 ('27 Cathedral Choir', (14, 38, 28), 5.2, 'stone', (.09, .12, .07), (1.8, -7.)),
 ('28 Renaissance Church', (24, 60, 24), 5.8, 'stone', (.06, .09, .08), (1.5, -9.)),
 ('29 Single-Nave Brick Cathedral', (28, 80, 30), 6.2, 'plaster', (.07, .10, .08), None),
 ('30 Romanesque Imperial Cathedral', (34, 80, 30), 8.2, 'stone', (.05, .06, .06), (1.5, -9.)),
 ('31 Romanesque Trefoil Church', (24, 60, 20), 6.6, 'stone', (.05, .07, .06), (1.5, -8.)),
 ('32 Benedictine Abbey Church', (20, 60, 16), 5.2, 'stone', (.07, .09, .08), (1.5, -10.)),
 ('33 Neo-Gothic Town Church', (17, 48, 16), 3.5, 'plaster', (.09, .14, .10), (1.4, -11.)),
 ('34 Protestant Preaching Church', (18, 30, 13), 2.8, 'occupied', (.12, .18, .14), None),
 ('35 Modern Concrete Church', (18, 30, 12), 3.2, 'stone', (.07, .12, .14), None),
 ('36 Palace Chapel', (12, 22, 12), 1.95, 'timber', (.16, .16, .14), None),
 # The enclosed choir in the nave and its furniture shorten the decay.
 ('37 Iberian Cathedral with Nave Choir', (34, 75, 22), 4.7, 'occupied', (.09, .13, .08), (1.6, -8.)),
 ('38 Spanish Gothic Cathedral', (40, 80, 26), 6.1, 'stone', (.06, .09, .07), (1.6, -8.)),
 ('39 Domed Baroque Church', (22, 42, 22), 4.5, 'plaster', (.08, .10, .08), (1.7, -8.)),
 ('40 Neoclassical Basilica', (40, 80, 32), 8.0, 'stone', (.05, .06, .06), (1.6, -8.)),
)


def targets(profile):
    return decay_targets(profile[2], profile[3])


def surface_absorption(room, proportions, mid):
    """Scale the absorption of walls, floor and ceiling until the box has the mid decay.

    Eyring's formula with air absorption at 500 Hz and 1 kHz. The box has less surface
    than the church, without its piers and aisles, so these are effective values.
    """
    areas = surface_areas(room)
    volume = room.width*room.depth*room.height
    air = sum(4*air_absorption(f, **CHURCH_AIR)/(10*math.log10(math.e)) for f in (500, 1000))/2
    mean = 1-math.exp(-(.161*volume/mid-air*volume)/areas.sum())
    scale = mean*areas.sum()/sum(a*p for a, p in zip(areas, proportions))
    return tuple(round(float(min(.9, scale*p)), 3) for p in proportions)


def preset_layout(profile):
    name, (w, d, h), mid, _, proportions, coupling = profile
    p = Params(width=w, depth=d, height=h, sx=.5, sy=.12, sz=min(5.5, h-.1), mx=.5, my=.5, mz=1.6,
               mic_l='Wide cardioid', mic_r='Wide cardioid', angle_l=-105, angle_r=-75, spacing=.45,
               rt60_bands=targets(profile), band_gain_db=(-3., 0., 0., 0., 0., -1., -3., -6.),
               size=1., diffusion=.8, predelay=0., early_gain=.8, late_gain=.35, stereo=.95, wet=.45,
               output_db=6., dry_delay_scale=1., dry_delay_ms=0., modulation=0., spin=.18, wander=0.,
               late_network='coupled' if coupling else 'single')
    if coupling:
        p = replace(p, coupled_decay_ratio=coupling[0], coupled_level_db=coupling[1])
    walls, floor, ceiling = surface_absorption(p, proportions, mid)
    p = replace(p, wall_absorption=walls, floor_absorption=floor, ceiling_absorption=ceiling)
    return Layout(p, standard_zones(p), name)


def export():
    from concurrent.futures import ProcessPoolExecutor
    PRESET_DIR.mkdir(parents=True, exist_ok=True)
    with ProcessPoolExecutor(4) as pool:
        results = list(pool.map(calibrate, map(preset_layout, PROFILES)))
    for profile, (layout, (target, _, c80, gain)) in zip(PROFILES, results):
        save_template(Organ(profile[0], layout), PRESET_DIR / (profile[0] + ORGAN_EXTENSION))
        print(f'{profile[0]}: T30 {profile[2]} s, C80 {c80:.1f} dB (target {target}), '
              f'late gain {gain}', flush=True)


ZONE_FIELDS = ('id', 'name', 'x', 'y', 'z', 'gain_db')


def save_template(organ, path):
    """Write the compact template layout used since v20: no per-zone pipe stereo."""
    data = organ.encode()
    acoustics = {key: value for key, value in data['acoustics'].items()
                 if key not in ('stereo_width', 'zones')}
    acoustics['zones'] = [{key: zone[key] for key in ZONE_FIELDS}
                          for zone in data['acoustics']['zones']]
    document = {'format': data['format'], 'version': data['version'], 'couplers': data['couplers'],
                'name': data['name'], 'master_gain': data['master_gain'], 'acoustics': acoustics,
                'compasses': data['compasses'], 'stops': data['stops']}
    Organ.decode(document)
    path.write_bytes(json.dumps(document, indent=2, allow_nan=False, ensure_ascii=False).encode('utf-8'))

if __name__ == '__main__':
    export()
