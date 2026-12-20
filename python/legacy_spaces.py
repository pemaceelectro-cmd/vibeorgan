"""Documents written for versions 0.4 to 0.6, whose late engine was a scattering delay network.

Mirror of sources/windows/VibeOrganPlugins/src/reverb/LegacySpaces.h: the reverberation times of
its 24 spaces, and the removal of the retired room keys.
"""

LEGACY_SPACES = {
    'studio_clear': (0.472, 0.411, 0.477, 0.518, 0.559, 0.568, 0.539, 0.442),
    'studio_neutral': (0.701, 0.603, 0.632, 0.597, 0.606, 0.589, 0.537, 0.431),
    'studio_warm': (1.25, 1.05, 0.962, 0.761, 0.723, 0.661, 0.561, 0.438),
    'small_room_clear': (0.7, 0.613, 0.717, 0.778, 0.846, 0.856, 0.785, 0.591),
    'small_room_neutral': (1.1, 0.964, 1.05, 1.02, 1.04, 1, 0.871, 0.624),
    'small_room_warm': (1.7, 1.49, 1.52, 1.28, 1.25, 1.13, 0.906, 0.633),
    'chamber_clear': (1.19, 1.05, 1.23, 1.26, 1.13, 1.27, 1.33, 0.872),
    'chamber_neutral': (1.7, 1.48, 1.56, 1.42, 1.2, 1.31, 1.33, 0.859),
    'chamber_warm': (2.47, 2.05, 1.88, 1.48, 1.19, 1.27, 1.22, 0.809),
    'concert_hall_clear': (1.85, 1.58, 1.78, 1.73, 1.47, 1.67, 1.73, 1.03),
    'concert_hall_neutral': (2.68, 2.21, 2.15, 1.83, 1.48, 1.65, 1.67, 0.998),
    'concert_hall_warm': (4.01, 3.1, 2.55, 1.89, 1.48, 1.61, 1.58, 0.962),
    'large_hall_clear': (2.29, 1.93, 2.07, 1.92, 1.59, 1.82, 1.86, 1.07),
    'large_hall_neutral': (3.43, 2.74, 2.49, 2.01, 1.6, 1.79, 1.81, 1.05),
    'large_hall_warm': (4.91, 3.68, 2.86, 2.07, 1.6, 1.76, 1.74, 1.02),
    'chapel_clear': (2.63, 2.25, 2.43, 2.36, 2.33, 2.13, 1.69, 0.971),
    'chapel_neutral': (4.15, 3.5, 3.63, 3.15, 2.88, 2.44, 1.78, 0.986),
    'chapel_warm': (5.63, 4.78, 4.98, 3.89, 3.25, 2.51, 1.68, 0.943),
    'church_clear': (4.57, 3.93, 4.19, 4.01, 3.84, 3.33, 2.37, 1.17),
    'church_neutral': (6.66, 5.69, 5.93, 5.17, 4.61, 3.71, 2.45, 1.17),
    'church_warm': (9.23, 7.89, 8.19, 6.4, 5.22, 3.86, 2.37, 1.14),
    'cathedral_clear': (10.6, 8.61, 8.2, 7.12, 6.18, 4.96, 3.1, 1.32),
    'cathedral_neutral': (15.9, 12.5, 10.9, 8.46, 6.88, 5.25, 3.14, 1.32),
    'cathedral_warm': (18.6, 14.3, 12.1, 8.85, 6.88, 5.1, 3, 1.29),
}
LEGACY_ALIASES = {'chamber': 'chamber_neutral', 'chapel': 'chapel_neutral', 'small_church': 'church_clear',
                  'large_church': 'church_neutral', 'cathedral': 'cathedral_neutral'}
RETIRED_KEYS = ('late_engine', 'sdn_space', 'sdn_decay', 'sdn_line_allpass', 'sdn_output_allpass_stages',
                'sdn_output_allpass_gain', 'sdn_output_allpass_scale')


def upgrade_legacy_room(data):
    """Copy of a room without the retired keys; a space's own decay becomes rt60_bands."""
    engine, decay, space = (data.get(key) for key in ('late_engine', 'sdn_decay', 'sdn_space'))
    if engine not in (None, 'fdn', 'sdn'):
        raise ValueError('late_engine: expected "sdn" (obsolete key)')
    if decay not in (None, 'space', 'room'):
        raise ValueError('sdn_decay: expected "space" or "room" (obsolete key)')
    if space is not None:
        space = LEGACY_ALIASES.get(space, space)
        if space not in LEGACY_SPACES:
            raise ValueError('sdn_space: unknown space (obsolete key)')
    room = {key: value for key, value in data.items() if key not in RETIRED_KEYS}
    if space and (decay == 'space' or decay is None and engine == 'sdn'):
        room['rt60_bands'] = [min(t, 12.) for t in LEGACY_SPACES[space]]
    return room
