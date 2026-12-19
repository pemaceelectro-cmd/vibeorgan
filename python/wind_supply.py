"""Optional normalized wind supply settings; estimates, not historical measurements.

A reservoir may carry a 'bellows' record: the geometry of the physical wind system
(weighted bellows, wind trunk and windchest) of WindSupply.h. Without it the reservoir is
the first-order regulator.
"""
import math

BELLOWS_LIMITS = {'volume_l': (50., 20000.), 'plate_area_m2': (.1, 10.), 'damping': (.02, 1.),
                  'trunk_length_m': (.2, 30.), 'trunk_diameter_cm': (3., 100.),
                  'chest_volume_l': (10., 5000.)}


def default_bellows():
    return {'volume_l': 3000., 'plate_area_m2': 2.5, 'damping': .2, 'trunk_length_m': 1.5,
            'trunk_diameter_cm': 40., 'chest_volume_l': 1000.}


def scaled_bellows(capacity_cm2):
    """default_bellows sized for a capacity: the bellows, trunk section and chest grow with
    the capacity, so the response relative to the nominal pressure stays that of the
    defaults (40 cm2) until a field reaches its limit."""
    k = capacity_cm2/40.
    clamp = lambda key, x: min(BELLOWS_LIMITS[key][1], max(BELLOWS_LIMITS[key][0], x))
    return {'volume_l': 50.*round(clamp('volume_l', 3000.*k)/50.),
            'plate_area_m2': round(clamp('plate_area_m2', 2.5*k), 1),
            'damping': .2, 'trunk_length_m': 1.5,
            'trunk_diameter_cm': float(round(clamp('trunk_diameter_cm', 40.*math.sqrt(k)))),
            'chest_volume_l': 10.*round(clamp('chest_volume_l', 1000.*k)/10.)}


def bellows_wind(capacities):
    """One enabled reservoir with bellows per division; capacities: {division: cm2}."""
    divisions = tuple(capacities)
    return {'enabled': True,
            'division_reservoirs': {d: i for i, d in enumerate(divisions)},
            'reservoirs': [{'nominal_pa': 750., 'capacity_cm2': float(capacities[d]), 'droop': .04,
                            'recovery_seconds': .18, 'bellows': scaled_bellows(capacities[d])}
                           for d in divisions]}


def default_wind(divisions, shared=True, bellows=False):
    divisions = tuple(divisions)
    reservoirs = [{'nominal_pa': 750., 'capacity_cm2': 40., 'droop': .04, 'recovery_seconds': .18}
                  for _ in range(1 if shared else len(divisions))]
    if bellows:
        for reservoir in reservoirs:
            reservoir['bellows'] = default_bellows()
    return {'enabled': False,
            'division_reservoirs': {d: 0 if shared else i for i, d in enumerate(divisions)},
            'reservoirs': reservoirs}


def _bounded(value, key, lo, hi):
    if type(value) not in (int, float) or not math.isfinite(value) or not lo <= value <= hi:
        raise ValueError(f'Invalid wind supply {key}')
    return float(value)


def validate_wind(value, divisions):
    if value is None:
        return None
    if not isinstance(value, dict) or set(value) != {'enabled', 'division_reservoirs', 'reservoirs'} or type(value['enabled']) is not bool:
        raise ValueError('Invalid wind supply')
    reservoirs = value['reservoirs']
    mapping = value['division_reservoirs']
    if not isinstance(reservoirs, list) or not 1 <= len(reservoirs) <= len(divisions):
        raise ValueError('Invalid reservoir count')
    if not isinstance(mapping, dict) or set(mapping) != set(divisions) or any(type(i) is not int or not 0 <= i < len(reservoirs) for i in mapping.values()):
        raise ValueError('Invalid reservoir mapping')
    limits = {'nominal_pa': (100., 5000.), 'capacity_cm2': (.1, 10000.), 'droop': (0., .15), 'recovery_seconds': (.01, 5.)}
    result = []
    for reservoir in reservoirs:
        if not isinstance(reservoir, dict) or set(reservoir) - {'bellows'} != set(limits):
            raise ValueError('Invalid reservoir parameters')
        row = {k: _bounded(reservoir[k], k, lo, hi) for k, (lo, hi) in limits.items()}
        if 'bellows' in reservoir:
            bellows = reservoir['bellows']
            if not isinstance(bellows, dict) or set(bellows) != set(BELLOWS_LIMITS):
                raise ValueError('Invalid bellows parameters')
            row['bellows'] = {k: _bounded(bellows[k], k, lo, hi) for k, (lo, hi) in BELLOWS_LIMITS.items()}
        result.append(row)
    return {'enabled': value['enabled'], 'division_reservoirs': dict(mapping), 'reservoirs': result}
