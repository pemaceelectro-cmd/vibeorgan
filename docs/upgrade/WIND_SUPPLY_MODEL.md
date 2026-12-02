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
