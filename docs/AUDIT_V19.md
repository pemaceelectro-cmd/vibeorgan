# v19 audit — divided windchests

| Finding | Resolution |
|---|---|
| One source for a complete division ignored the physical separation of pipes. | Six default zones: Great, Swell and Pedal C/C-sharp pairs. |
| Source assignment used a single stop zone. | Stops store `division_id`; `Layout.zone_for` resolves the physical source centrally by keyboard MIDI parity. |
| Mixtures could be misrouted if sounding frequency determined the side. | Routing uses the keyboard note, independent of footage, section and detuning. |
| A single zone could be removed and leave a broken division. | Validate complete pairs and remove/add pairs in the editor; reject referenced division removal. |
| Acoustic state might reset when notes move to opposite halves. | Retain the same ZoneBus and engine states across note and registration changes. |
| Single-pipe editor has no division assignment. | Use the midpoint of the first pair for a neutral, single-engine preview. |

Stop schema v10, organ schema v2. Voice schema v6 and VibeVerb presets v5 unchanged. All example files regenerated. See REVERB_RESEARCH.md for references. The physical oscillator and factory banks are unchanged. No live audio interface, Windows DPI, or worst-case simultaneous six/eight-zone benchmark was performed. Current preview remains monophonic, not a polyphonic MIDI instrument. The direct/early/late engine is unchanged; independent late FDNs are an approximation of one shared church.
