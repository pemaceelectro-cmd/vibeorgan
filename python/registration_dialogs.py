"""Tk dialogs that collect registration and preview settings for the controller."""
import tkinter as tk
from tkinter import ttk

from pitch_resampler import TEMPERAMENTS, ratios
from wind_supply import default_bellows, default_wind, validate_wind


def _dialog(parent, title, *, modal=False):
    """Attach the settings window to its workspace and optionally grab input."""
    window = tk.Toplevel(parent)
    window.title(title)
    window.transient(parent.winfo_toplevel())
    if modal:
        window.grab_set()
    frame = ttk.Frame(window, padding=12)
    frame.pack(fill='both', expand=True)
    return window, frame


def edit_couplers(parent, organ, on_apply):
    """Edit direct routes as (played division, sounding division) pairs."""
    window, frame = _dialog(parent, 'Unison couplers / pedal couplers', modal=True)
    ttk.Label(frame, text='Unison (8′): sounding division → played keyboard',
              style='Section.TLabel').grid(row=0, column=0, columnspan=2, sticky='w')
    ttk.Label(frame, text='Direct couplers only; active stops retain their acoustic location.').grid(
        row=1, column=0, columnspan=2, sticky='w', pady=(3, 10))
    variables = {}
    row = 2
    for played in organ.layout.divisions:
        ttk.Label(frame, text=f'Play {played}:').grid(row=row, column=0, sticky='nw', padx=(0, 12))
        choices = ttk.Frame(frame)
        choices.grid(row=row, column=1, sticky='w')
        for sounding in organ.layout.divisions:
            if played == sounding:
                continue
            pair = (played, sounding)
            variables[pair] = tk.BooleanVar(window, value=pair in organ.couplers)
            ttk.Checkbutton(choices, text=f'{sounding} → {played}',
                            variable=variables[pair]).pack(anchor='w')
        row += 1

    def apply():
        selected = [pair for pair, var in variables.items() if var.get()]
        on_apply(organ, selected)
        window.destroy()

    ttk.Button(frame, text='Apply', style='Accent.TButton', command=apply).grid(
        row=row, column=1, sticky='e', pady=(12, 0)
    )
    ttk.Button(frame, text='Cancel', command=window.destroy).grid(
        row=row, column=0, sticky='w', pady=(12, 0)
    )


def edit_audio_output(parent, sd, sample_rate, current_device, blocksize, on_apply, on_error):
    """Check the stereo device before handing the settings to the transport owner."""
    if sd is None:
        on_error('Install sounddevice for real-time playback')
        return
    try:
        devices = {'System default': None}
        for i, device in enumerate(sd.query_devices()):
            if device['max_output_channels'] >= 2:
                devices[f"{i}: {device['name']}"] = i
    except Exception as exc:
        on_error(exc)
        return
    window, frame = _dialog(parent, 'Organ audio output')
    device_name = next(
        (name for name, index in devices.items() if index == current_device), 'System default'
    )
    selected = tk.StringVar(value=device_name)
    block = tk.StringVar(value=str(blocksize))
    ttk.Label(frame, text='Stereo output device (48 kHz)').pack(anchor='w')
    ttk.Combobox(
        frame, textvariable=selected, values=tuple(devices), state='readonly', width=42
    ).pack(fill='x', pady=(3, 8))
    ttk.Label(frame, text='Buffer size (samples)').pack(anchor='w')
    ttk.Combobox(
        frame, textvariable=block, values=('256', '512', '1024', '2048', '4096'),
        state='readonly',
    ).pack(fill='x', pady=(3, 8))
    ttk.Label(
        frame, text='Larger buffers improve scheduling headroom.\n'
                    'They do not solve sustained CPU overload.',
        justify='left',
    ).pack(anchor='w')

    def apply():
        try:
            device = devices[selected.get()]
            sd.check_output_settings(
                device=device, channels=2, dtype='float32', samplerate=sample_rate
            )
            on_apply(device, int(block.get()))
            window.destroy()
        except Exception as exc:
            on_error(exc)

    ttk.Button(frame, text='Apply', style='Accent.TButton', command=apply).pack(side='right', pady=(8, 0))
    ttk.Button(frame, text='Cancel', command=window.destroy).pack(side='right', padx=5, pady=(8, 0))


def edit_preview_tuning(parent, a4, current_temperament, on_apply, on_error):
    """Validate session tuning with the same ratio calculation as playback."""
    window, frame = _dialog(parent, 'Preview tuning')
    pitch = tk.StringVar(value=str(a4))
    temperament = tk.StringVar(value=current_temperament)
    ttk.Label(frame, text='Reference A4 (392–470 Hz)').pack(anchor='w')
    ttk.Entry(frame, textvariable=pitch).pack(fill='x', pady=(3, 8))
    ttk.Label(frame, text='Temperament').pack(anchor='w')
    ttk.Combobox(frame, textvariable=temperament, values=TEMPERAMENTS,
                 state='readonly', width=28).pack(fill='x', pady=(3, 8))
    ttk.Label(frame, text='Session preview only; voice calibration stays at A440.').pack(anchor='w')

    def apply():
        try:
            value = float(pitch.get())
            ratios(value, temperament.get())
            on_apply(value, temperament.get())
            window.destroy()
        except Exception as exc:
            on_error(exc)

    ttk.Button(frame, text='Apply', style='Accent.TButton', command=apply).pack(side='right', pady=8)
    ttk.Button(frame, text='Cancel', command=window.destroy).pack(side='right', padx=5)


def edit_wind_supply(parent, divisions, wind_supply, on_apply, on_error):
    """Build and validate wind settings, converting UI reservoir numbers to indices."""
    data = wind_supply or default_wind(divisions)
    window, frame = _dialog(parent, 'Dynamic wind supply', modal=True)
    enabled = tk.BooleanVar(window, value=data['enabled'])
    ttk.Checkbutton(frame, text='Enable dynamic reservoir pressure', variable=enabled).grid(
        row=0, column=0, columnspan=5, sticky='w'
    )
    ttk.Label(
        frame, text='Estimated settings, not measurements of a historical instrument.'
    ).grid(row=1, column=0, columnspan=5, sticky='w', pady=6)

    # The document stores zero-based indices. Display reservoir numbers starting at one.
    numbers = tuple(str(i) for i in range(1, len(divisions) + 1))
    assignments = {}
    for row, division in enumerate(divisions, 2):
        ttk.Label(frame, text=division).grid(row=row, column=0, sticky='w')
        variable = tk.StringVar(window, value=str(data['division_reservoirs'][division] + 1))
        assignments[division] = variable
        ttk.Combobox(
            frame, textvariable=variable, state='readonly', values=numbers, width=8
        ).grid(row=row, column=1, sticky='w')

    fields = (
        ('nominal_pa', 'Nominal Pa'),
        ('capacity_cm2', 'Capacity cm²'),
        ('droop', 'Max droop (0–0.15)'),
        ('recovery_seconds', 'Recovery s'),
    )
    # Physical bellows: geometry of the bellows, wind trunk and windchest.
    geometry = (
        ('volume_l', 'Bellows L'),
        ('plate_area_m2', 'Plate m²'),
        ('damping', 'Damping'),
        ('trunk_length_m', 'Trunk m'),
        ('trunk_diameter_cm', 'Trunk Ø cm'),
        ('chest_volume_l', 'Chest L'),
    )
    header = len(divisions) + 2
    labels = ('Reservoir', *(label for _, label in fields), 'Bellows', *(label for _, label in geometry))
    for column, label in enumerate(labels):
        ttk.Label(frame, text=label).grid(row=header, column=column, padx=3, pady=4)

    reservoirs = data['reservoirs']
    fallback = default_wind(divisions)['reservoirs'][0]
    settings = []
    for index, number in enumerate(numbers):
        params = reservoirs[index] if index < len(reservoirs) else fallback
        row = header + index + 1
        ttk.Label(frame, text=number).grid(row=row, column=0)
        variables = {}
        for column, (key, _) in enumerate(fields, 1):
            variable = tk.StringVar(window, value=str(params[key]))
            variables[key] = variable
            ttk.Entry(frame, textvariable=variable, width=13).grid(
                row=row, column=column, padx=3, pady=2
            )
        physical = tk.BooleanVar(window, value='bellows' in params)
        ttk.Checkbutton(frame, variable=physical).grid(row=row, column=len(fields) + 1)
        shape = params.get('bellows', default_bellows())
        sizes = {}
        for column, (key, _) in enumerate(geometry, len(fields) + 2):
            variable = tk.StringVar(window, value=str(shape[key]))
            sizes[key] = variable
            ttk.Entry(frame, textvariable=variable, width=9).grid(row=row, column=column, padx=3, pady=2)
        settings.append((variables, physical, sizes))

    def apply():
        try:
            candidate = {
                'enabled': enabled.get(),
                'division_reservoirs': {
                    division: int(variable.get()) - 1
                    for division, variable in assignments.items()
                },
                'reservoirs': [],
            }
            for variables, physical, sizes in settings:
                reservoir = {key: float(variable.get()) for key, variable in variables.items()}
                if physical.get():
                    reservoir['bellows'] = {key: float(variable.get()) for key, variable in sizes.items()}
                candidate['reservoirs'].append(reservoir)
            on_apply(validate_wind(candidate, divisions))
            window.destroy()
        except Exception as exc:
            on_error(exc)

    footer = header + len(divisions) + 1
    ttk.Button(frame, text='Apply', style='Accent.TButton', command=apply).grid(row=footer, column=len(labels) - 1, pady=8)
    ttk.Button(frame, text='Cancel', command=window.destroy).grid(row=footer, column=len(labels) - 2, pady=8)
