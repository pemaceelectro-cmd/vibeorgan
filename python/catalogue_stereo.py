"""Illustrative within-zone rank layouts for the documented examples."""
from dataclasses import replace


def catalogue_stereo(layout, name):
    tradition = name.split(' - ', 1)[0].split(' ', 1)[1]
    zones = []
    for zone in layout.zones:
        mode, width = 'Symmetrical', 44.
        if zone.id.startswith('pedal_') or tradition in ('German Baroque', 'French Classical'):
            mode, width = 'C / C-sharp sides', 50.
        elif tradition in ('English Romantic', 'Alsatian Romantic', 'French Romantic'):
            mode = 'Reverse chromatic' if zone.id.endswith('_cs') else 'Chromatic'
            width = 32.
        if tradition.endswith('Chamber'):
            mode, width = 'C / C-sharp sides', 20.
        zones.append(replace(zone, pipe_layout=mode, stereo_width=width,
                             rank_offsets=(0., -.08, .08, -.16, .16)))
    return replace(layout, zones=tuple(zones), stereo_width=75.)

