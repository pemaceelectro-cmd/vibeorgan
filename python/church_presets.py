"""Reproducible, research-inspired VibeVerb settings, not measured IR replicas."""
from vibeverb_dsp import Params
from organ_layout import PRESET_DIR, Layout, standard_zones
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
 ('06 Gothic Cathedral Empty', (28, 65, 28), (10.3, 10.8, 10.4, 9.8, 9.0, 7.2, 4.8, 2.5), (.05, .06, .07), 2.2),
 ('07 Bath Abbey Inspired', (22, 48, 20), (5.8, 5.6, 5.0, 4.6, 4.4, 3.7, 2.7, 1.5), (.09, .10, .11), 1.65),
 ('08 St Pauls Inspired', (35, 80, 35), (10.8, 11.4, 11.2, 11., 9.2, 6.1, 4.0, 2.0), (.045, .055, .06), 2.4),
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
        Organ(name, layout).save(PRESET_DIR / name)

if __name__ == '__main__':
    export()
