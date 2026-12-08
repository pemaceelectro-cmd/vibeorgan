"""Reverb template chosen for each catalogue organ, by catalogue number.

The templates are generic rooms, not surveys of the named buildings. Each
choice follows the building type: size, vault or timber ceiling, galleries,
and whether the organ speaks in a choir. See docs/REVERB_RESEARCH.md.
Organs not listed keep the template given in their recipe.
"""
from dataclasses import replace

ROOM_ASSIGNMENTS = {
    # Medieval village church under a timber roof, not a chamber.
    '01': '10 Timber-Roofed Village Church',
    # Choir organ of Moulins cathedral: it speaks into the cathedral.
    '03': '05 Gothic Cathedral Occupied',
    # Stone parish church of the Mediterranean south (Corsica).
    '04': '11 Southern Single-Nave Church',
    # Large Flamboyant Gothic town church.
    '07': '13 Gothic Collegiate Church',
    # Choir organ of the Lyon primatial cathedral.
    '09': '05 Gothic Cathedral Occupied',
    # Saxon Lutheran churches with wooden galleries (Silbermann).
    '11': '09 Lutheran Gallery Church',
    '12': '09 Lutheran Gallery Church',
    '13': '09 Lutheran Gallery Church',
    '14': '09 Lutheran Gallery Church',
    '15': '09 Lutheran Gallery Church',
    '16': '09 Lutheran Gallery Church',
    '17': '09 Lutheran Gallery Church',
    '18': '09 Lutheran Gallery Church',
    # Gothic and Renaissance town church.
    '19': '13 Gothic Collegiate Church',
    # Late Gothic town church in Rouen.
    '24': '13 Gothic Collegiate Church',
    # Stone-vaulted naves of Languedoc, Provence and Roussillon.
    '26': '11 Southern Single-Nave Church',
    '27': '11 Southern Single-Nave Church',
    '28': '11 Southern Single-Nave Church',
    # Gothic collegiate church of Poligny.
    '29': '13 Gothic Collegiate Church',
    # Victorian and medieval English parish churches with timber roofs.
    '35': '10 Timber-Roofed Village Church',
    '36': '10 Timber-Roofed Village Church',
    # Classical vaulted church of the former Hotel-Dieu in Rouen.
    '39': '12 Baroque Abbey Church',
    # Saxon Lutheran churches with wooden galleries (Silbermann).
    '42': '09 Lutheran Gallery Church',
    '43': '09 Lutheran Gallery Church',
    '44': '09 Lutheran Gallery Church',
    # Romanesque and Gothic abbey church of Marmoutier.
    '45': '04 Romanesque Abbey',
    # Baroque abbey church of Ebersmunster.
    '46': '12 Baroque Abbey Church',
    # Choir organ of Bayeux cathedral.
    '49': '05 Gothic Cathedral Occupied',
    # Gothic collegiate church of Les Andelys.
    '50': '13 Gothic Collegiate Church',
}


def assign_room(recipe):
    church = ROOM_ASSIGNMENTS.get(recipe.name[:2], recipe.church)
    return recipe if church == recipe.church else replace(recipe, church=church)
