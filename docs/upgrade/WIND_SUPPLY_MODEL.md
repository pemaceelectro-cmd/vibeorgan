# Dynamic wind model

Optional `wind_supply` field in the source organ JSON; compiled native bank v4 when the field is present. `wind_supply.py` validates settings; `registration_editor.py` exposes editing. Existing documents without the field keep their behavior. Example for a two-division organ (use actual division IDs):

```json
{"enabled":true,"division_reservoirs":{"great":0,"pedal":0},"reservoirs":[{"nominal_pa":750,"capacity_cm2":40,"droop":0.04,"recovery_seconds":0.18}]}
```

Multiple reservoirs can be assigned to different divisions, or shared. The aperture proxy is derived from pipe geometry and reed gap, not the radiated signal level. It is an estimate, not a calibrated airflow measurement. For normalized pressure p, estimated aperture load A, nominal pressure P0 and capacity C:

```
flow = A * sqrt(P0 / 750) * (0.5 + 0.5*p)
target = 1 - min(0.15, droop * flow/(C + flow))
a = 1-exp(-1/(source_rate * recovery_seconds))
p += a * (target-p)
```

Pressure is a smooth bounded first-order regulator; it modulates per-division wind together with the tremulant. Event-driven load calculation and per-clock pressure state preserve coherent worker input. The system models a lumped reservoir/supply, not detailed blower, bellows, valve or duct dynamics. A change in tuning can introduce differences between group clocks. Existing examples were deliberately not assigned invented historical pressures. The new feature is disabled by default; users may enable the estimated defaults. Changing division IDs/layout can require reconfiguring reservoir mappings.

Smoke test: 32 active pipes produced pressure 0.99561284 of nominal after 4096 samples; after release and recovery, zero active pipes and pressure 0.999999996. New regression checks regulator recovery and release. CPU increment was not isolated in a long benchmark.

## Physical bellows (wind flag 2)

A reservoir can carry an optional `bellows` record. It then uses the physical wind system of `Bellows` in `dsp/WindSupply.h` (ported in `python/division_wind.py`, `bellows_block`) instead of the first-order regulator:

```json
{"nominal_pa":750,"capacity_cm2":40,"droop":0.04,"recovery_seconds":0.18,
 "bellows":{"volume_l":3000,"plate_area_m2":2.5,"damping":0.2,"trunk_length_m":1.5,"trunk_diameter_cm":40,"chest_volume_l":1000}}
```

| Field | Range | Meaning |
| --- | --- | --- |
| `volume_l` | 50 to 20000 | Air volume of the reservoir under the plate. With the plate area it sets the bellows' gas-spring resonance (about 5 Hz with the defaults). |
| `plate_area_m2` | 0.1 to 10 | Area of the weighted top plate. The weight is the one that gives `nominal_pa`. |
| `damping` | 0.02 to 1 | Damping ratio of the plate (leather, friction). Raised automatically when the regulator loop needs it to stay stable. |
| `trunk_length_m`, `trunk_diameter_cm` | 0.2 to 30, 3 to 100 | Wind trunk from the reservoir to the windchest: air inertance and turbulent loss. |
| `chest_volume_l` | 10 to 5000 | Windchest volume: compliance at the pipe feet. |

The model, in pressures relative to P0 and flows relative to Qc (the flow of `capacity_cm2` of aperture at P0, discharge coefficient 0.61):

- The blower (head 1.6 P0) feeds the reservoir through a curtain valve. The valve is closed when the plate is at its rest height and fully open 5 cm lower, where it passes 2 Qc.
- The plate is a mass on the reservoir air. Its weight sets P0, springs give the static `droop` at full valve opening. The plate has stops at +2.5 cm (the relief valve vents) and -15 cm.
- The trunk is an inertance with a quadratic loss and an AC loss (above about 4 Hz), and the windchest a compliance. Their characteristic impedance is bounded to 0.6.
- The pipes draw `load / capacity_cm2 * sqrt(p_chest)`. Pallets open and close over 15 ms.

What is heard: a dip at the attack of a large chord, a few-hertz bounce of the bellows while it settles at the static droop, and a short overshoot when the chord is released. With the defaults, a chord whose aperture is 40 % of the capacity dips by about 7 % and overshoots by about 6 % on release.

`recovery_seconds` is not used by a reservoir with bellows (its recovery comes from the plate and the valve). Without any `bellows` record the bank is written exactly as before (wind flag 1). A bank with bellows writes wind flag 2: after each reservoir's four values, `1` and the six geometry values, or `0` for a regulator reservoir. Older engines refuse such banks.

Editors: Python Studio, "Dynamic wind supply" (Bellows column); Studio Native, Wind supply, "Physical bellows on/off", then the fields under `/wind_supply`.

Tests: `upgrade_test.cpp` (dip, overshoot, recovery, flag 1 unchanged, flag 2 bank in the engine) and `test_python_synthesis.py` `test_bellows` (Python against the native engine, within 1e-9). The parameter ranges were swept at random (200 cases, loads up to 1.5 Qc): all stay finite and bounded; only two overloaded cases overshoot above 1.8 P0 at release. Very small reservoirs for a large capacity can settle slowly (several seconds).
