"""Optional normalized wind supply settings; estimates, not historical measurements."""
import math


def default_wind(divisions, shared=True):
    divisions = tuple(divisions)
    return {'enabled': False,
            'division_reservoirs': {d: 0 if shared else i for i, d in enumerate(divisions)},
            'reservoirs': [{'nominal_pa': 750., 'capacity_cm2': 40., 'droop': .04,
                            'recovery_seconds': .18} for _ in range(1 if shared else len(divisions))]}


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
        if not isinstance(reservoir, dict) or set(reservoir) != set(limits):
            raise ValueError('Invalid reservoir parameters')
        row = {}
        for k, (lo, hi) in limits.items():
            v = reservoir[k]
            if type(v) not in (int, float) or not math.isfinite(v) or not lo <= v <= hi:
                raise ValueError(f'Invalid wind supply {k}')
            row[k] = float(v)
        result.append(row)
    return {'enabled': value['enabled'], 'division_reservoirs': dict(mapping), 'reservoirs': result}
