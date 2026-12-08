"""Reproducible, research-inspired VibeVerb settings, not measured IR replicas."""
from vibeverb_dsp import Params
import json
from organ_layout import PRESET_DIR, ORGAN_EXTENSION, Layout, standard_zones
from organ_model import Organ
from shared_fdn_calibration import calibrate

# Dimensions and eight decay targets are design estimates. Occupancy changes
# surface losses and especially the mid/high frequency late decay.
PROFILES = (
 ('01 Intimate Chapel', (8, 14, 6), (1.9, 1.8, 1.7, 1.5, 1.4, 1.2, .9, .6), (.22, .23, .26), .78),
 ('02 Parish Church Occupied', (14, 28, 10), (3.2, 3.0, 2.7, 2.3, 2.2, 1.8, 1.4, .85), (.14, .28, .17), 1.15),
 ('03 Parish Church Stone', (14, 28, 10), (4.0, 3.8, 3.5, 3.1, 3.0, 2.5, 1.9, 1.1), (.12, .10, .14), 1.2),
 ('04 Romanesque Abbey', (19, 42, 16), (5.4, 5.6, 5.3, 4.7, 4.4, 3.6, 2.6, 1.5), (.08, .09, .11), 1.5),
 ('05 Gothic Cathedral Occupied', (28, 65, 28), (8.5, 8.2, 7.8, 7.1, 6.6, 5.3, 3.7, 2.0), (.07, .18, .09), 1.9),
 # Lowered in 0.3.4 towards the literature values quoted by Katz and Weber for
 # Notre-Dame de Paris (about 7.5 s at 500 Hz and 6 s at 1 kHz).
 ('06 Gothic Cathedral Empty', (28, 65, 28), (9.8, 10.2, 9.7, 8.8, 7.6, 5.9, 3.9, 2.1), (.05, .06, .07), 2.2),
 ('07 Bath Abbey Inspired', (22, 48, 20), (5.8, 5.6, 5.0, 4.6, 4.4, 3.7, 2.7, 1.5), (.09, .10, .11), 1.65),
 ('08 St Pauls Inspired', (35, 80, 35), (10.8, 11.4, 11.2, 11., 9.2, 6.1, 4.0, 2.0), (.045, .055, .06), 2.4),
 # Saxon Lutheran church: wooden galleries and a flat timber ceiling absorb
 # the bass and shorten the decay (Boren 2021 on the galleries of Leipzig).
 ('09 Lutheran Gallery Church', (13, 30, 12), (2.5, 2.6, 2.5, 2.4, 2.3, 2.0, 1.6, .95), (.18, .20, .24), 1.1),
 # Small stone church under an open timber roof: wood absorbs the low bands.
 ('10 Timber-Roofed Village Church', (10, 24, 9), (2.0, 2.1, 2.0, 1.9, 1.8, 1.55, 1.2, .75), (.15, .18, .28), .95),
 # Wide stone-vaulted single nave of the Midi, with few soft surfaces.
 ('11 Southern Single-Nave Church', (13, 32, 15), (4.0, 4.3, 4.1, 3.8, 3.6, 3.0, 2.2, 1.25), (.07, .09, .08), 1.3),
 # Plastered Latin-cross abbey church: Alberdi et al. (2024) report a mean
 # T30 of 4.4 s for empty Latin-cross Baroque churches of about 20 000 m3.
 ('12 Baroque Abbey Church', (18, 48, 19), (4.0, 4.3, 4.4, 4.3, 4.1, 3.6, 2.8, 1.6), (.08, .10, .09), 1.55),
 # Large Gothic collegiate or town church, stone vaults over a seated nave.
 ('13 Gothic Collegiate Church', (20, 56, 22), (5.6, 5.9, 5.7, 5.3, 5.0, 4.1, 2.9, 1.6), (.07, .12, .08), 1.75),
)


def export():
    PRESET_DIR.mkdir(parents=True, exist_ok=True)
    for name, dims, rt, absorption, size in PROFILES:
        w, d, h = dims
        p = Params(width=w, depth=d, height=h, sx=.5, sy=.12, sz=min(5.5, h-.1), mx=.5, my=.5, mz=1.6,
                 mic_l='Wide cardioid', mic_r='Wide cardioid', angle_l=-105, angle_r=-75, spacing=.45,
                 rt60_bands=rt, band_gain_db=(-3., 0., 0., 0., 0., -1., -3., -6.), size=size, diffusion=.8,
                 wall_absorption=absorption[0], floor_absorption=absorption[1], ceiling_absorption=absorption[2],
                 predelay=0., early_gain=.8, late_gain=.35, stereo=.95, wet=.45, output_db=6.,
                 dry_delay_scale=1., dry_delay_ms=0., modulation=.02, spin=.18, wander=.18)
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
