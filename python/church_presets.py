"""Reproducible, research-inspired VibeVerb settings, not measured IR replicas."""
from vibeverb_dsp import Params
import json
import math
from organ_layout import PRESET_DIR, ORGAN_EXTENSION, Layout, standard_zones
from organ_model import Organ
from shared_fdn_calibration import calibrate
from room_metrics import fit_decay

# Target T30 per octave band (63 Hz to 8 kHz), measured on the rendered late
# field from -5 to -35 dB and extrapolated to -60 dB. Each target combines a
# surface decay, shaped by the construction, with air absorption (ISO 9613-1,
# 20 degC, 50 % RH), which sets the 4 and 8 kHz decay of large rooms. The mid
# value (500 Hz and 1 kHz) and the shapes follow docs/REVERB_RESEARCH.md; they
# are design estimates, not measurements of the named buildings.
BANDS = (63, 125, 250, 500, 1000, 2000, 4000, 8000)
SHAPES = {
    # Stone walls and vaults: the bass lasts longer than the mids (Notre-Dame,
    # English cathedrals, St Paul's).
    'stone': (1.08, 1.12, 1.1, 1.02, .98, .88, .82, .8),
    # Seated congregation and pews: flatter bass, more mid and high absorption
    # (Murcia cathedral, occupied).
    'occupied': (1., 1.02, 1.03, 1.02, .98, .88, .8, .75),
    # Timber roofs, wooden galleries or plaster on lath absorb the low bands.
    'timber': (.85, .9, .97, 1.02, .98, .9, .8, .7),
}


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
AIR_DECAY = tuple(.161/(4*air_absorption(f)/(10*math.log10(math.e))) for f in BANDS)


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


# Name, room (m), mid T30 (s) or eight explicit targets, shape, wall/floor/ceiling
# absorption of the early reflections, FDN size.
PROFILES = (
 ('01 Intimate Chapel', (8, 14, 6), 1.45, 'stone', (.22, .23, .26), .78),
 ('02 Parish Church Occupied', (14, 28, 10), 2.25, 'occupied', (.14, .28, .17), 1.15),
 ('03 Parish Church Stone', (14, 28, 10), 3.05, 'stone', (.12, .10, .14), 1.2),
 # Cistercian and Romanesque abbey churches of 7 000 to 15 000 m3 measure
 # about 4 to 6 s.
 ('04 Romanesque Abbey', (19, 42, 16), 4.55, 'stone', (.08, .09, .11), 1.5),
 # Murcia cathedral (50 000 m3) measures 4.3 to 4.5 s occupied; occupancy
 # shortens Notre-Dame-like 6.5 to 7.5 s by about 15 to 25 %.
 ('05 Gothic Cathedral Occupied', (28, 65, 28), 5.6, 'occupied', (.07, .18, .09), 1.9),
 # Notre-Dame de Paris: 6.75 s mid in the values quoted by Katz and Weber,
 # about 8 % more before the 1987-2015 changes.
 ('06 Gothic Cathedral Empty', (28, 65, 28), 7.3, 'stone', (.05, .06, .07), 2.2),
 # Bath Abbey: 4.5 s mid, unoccupied (Barron).
 ('07 Bath Abbey Inspired', (22, 48, 20), 4.5, 'stone', (.09, .10, .11), 1.65),
 # St Paul's Cathedral, nave, empty: mean of the 1984 and 2022 T30 per band
 # (Foteinou et al. 2025); 63 Hz from 1984.
 ('08 St Pauls Inspired', (35, 80, 35), (11.4, 9.8, 11.0, 11.0, 9.6, 7.2, 4.1, 1.9), 'stone',
  (.045, .055, .06), 2.4),
 # Saxon Lutheran church: wooden galleries and a flat timber ceiling absorb
 # the bass and shorten the decay (Boren 2021 on the galleries of Leipzig).
 ('09 Lutheran Gallery Church', (13, 30, 12), 2.35, 'timber', (.18, .20, .24), 1.1),
 # Small stone church under an open timber roof: wood absorbs the low bands.
 ('10 Timber-Roofed Village Church', (10, 24, 9), 1.85, 'timber', (.15, .18, .28), .95),
 # Wide stone-vaulted single nave of the Midi, with few soft surfaces.
 ('11 Southern Single-Nave Church', (13, 32, 15), 3.7, 'stone', (.07, .09, .08), 1.3),
 # Plastered Latin-cross abbey church: Alberdi et al. (2024) report a mean
 # T30 of 4.4 s for empty Latin-cross Baroque churches of about 20 000 m3.
 # Plaster on lath absorbs the bass.
 ('12 Baroque Abbey Church', (18, 48, 19), 4.2, 'timber', (.08, .10, .09), 1.55),
 # Large Gothic collegiate or town church, stone vaults over a seated nave.
 ('13 Gothic Collegiate Church', (20, 56, 22), 5.15, 'stone', (.07, .12, .08), 1.75),
)


def targets(profile):
    _, _, decay, shape, _, _ = profile
    return tuple(decay) if isinstance(decay, tuple) else decay_targets(decay, shape)


# Architectural SDN space of each template (the only late engine). The
# templates keep their RT60 bands: "sdn_decay": "room".
SDN_SPACE = {
    '01 Intimate Chapel': 'chapel_neutral', '02 Parish Church Occupied': 'church_clear',
    '03 Parish Church Stone': 'church_warm', '04 Romanesque Abbey': 'church_warm',
    '05 Gothic Cathedral Occupied': 'cathedral_clear', '06 Gothic Cathedral Empty': 'cathedral_warm',
    '07 Bath Abbey Inspired': 'church_neutral', '08 St Pauls Inspired': 'cathedral_neutral',
    '09 Lutheran Gallery Church': 'church_clear', '10 Timber-Roofed Village Church': 'chapel_clear',
    '11 Southern Single-Nave Church': 'church_neutral', '12 Baroque Abbey Church': 'church_neutral',
    '13 Gothic Collegiate Church': 'church_neutral'}


def export():
    PRESET_DIR.mkdir(parents=True, exist_ok=True)
    for profile in PROFILES:
        name, dims, _, _, absorption, size = profile
        w, d, h = dims
        rt = targets(profile)
        p = Params(width=w, depth=d, height=h, sx=.5, sy=.12, sz=min(5.5, h-.1), mx=.5, my=.5, mz=1.6,
                 mic_l='Wide cardioid', mic_r='Wide cardioid', angle_l=-105, angle_r=-75, spacing=.45,
                 rt60_bands=rt, band_gain_db=(-3., 0., 0., 0., 0., -1., -3., -6.), size=size, diffusion=.8,
                 wall_absorption=absorption[0], floor_absorption=absorption[1], ceiling_absorption=absorption[2],
                 predelay=0., early_gain=.8, late_gain=.35, stereo=.95, wet=.45, output_db=6.,
                 dry_delay_scale=1., dry_delay_ms=0., modulation=.02, spin=.18, wander=.18,
                 sdn_space=SDN_SPACE[name], sdn_decay='room')
        p = fit_decay(p, rt)
        layout = Layout(p, standard_zones(p), name)
        layout, _ = calibrate(layout)
        save_template(Organ(name, layout), PRESET_DIR / (name + ORGAN_EXTENSION))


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
