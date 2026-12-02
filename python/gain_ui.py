"""Display gains in decibels; never change linear DSP/JSON conventions."""
import math

SLIDER_FLOOR = -160.0

def gain_to_db(gain):
    gain = float(gain)
    if not math.isfinite(gain) or gain < 0:
        raise ValueError('Invalid gain')
    return 20*math.log10(gain) if gain else -math.inf

def db_to_gain(db, maximum=None):
    db = float(str(db).strip().replace(',', '.'))
    if db == -math.inf:
        return 0.0
    if not math.isfinite(db):
        raise ValueError('Invalid decibel value')
    if maximum is not None and db > gain_to_db(maximum)+1e-10:
        raise ValueError('Gain above maximum')
    try:
        result = 10.**(db/20.)
    except OverflowError:
        raise ValueError('Gain above maximum') from None
    if not math.isfinite(result):
        raise ValueError('Invalid gain')
    return min(result, maximum) if maximum is not None else result

def format_db(gain):
    db = gain_to_db(gain)
    return '-inf' if db == -math.inf else format(db, '.12g')

def slider_db(gain):
    return max(SLIDER_FLOOR, gain_to_db(gain))
def slider_gain(db, maximum):
    return 0. if db <= SLIDER_FLOOR else db_to_gain(db, maximum)
