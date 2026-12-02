# Classical and Romantic tonal profiles — v26

## Sources and interpretation

- Colin Pykett, *Objective differences between the sounds of baroque and romantic principal stops* (2021), https://colinpykett.org.uk/baroque-vs-romantic-principals.htm — spectral distributions and attack differences, with considerable variation even within one rank.
- Colin Pykett, *The Tonal Structure of Organ Principals*, https://www.colinpykett.org.uk/principals1.htm — describes slower speech and reduced harmonic development of Cavaillé-Coll principals in comparison with Silbermann.
- Pipe Organ Map, *French Romantic*, https://pipeorganmap.com/learn/organ-styles/french-romantic — complementary foundations, strings, harmonic flutes, reeds and wind-pressure groups.
- Sonus Paradisi, *Registration of French Romantic Music*, https://www.sonusparadisi.cz/en/blog/registration-of-french-romantic-music/ — foundation/combination families and the role of reeds.
- Organ Historical Society, *Seventeenth and Eighteenth Century France*, https://organhistoricalsociety.org/OrganHistory/history/hist026.htm — French classical stop families, mutations and chorus mixtures.
- Inventaire national des orgues: Ahrend (1974), Lyon cathedral choir organ, https://inventaire-des-orgues.fr/detail/orgue-lyon-primatiale-saint-jean-baptiste-fr-69123-lyonn-stjbap1-4/ — 28 stops, two 51-note manuals, 27-note treble Récit and 27-note pedal; modelled as classical.
- Inventaire national des orgues: Cavaillé-Coll (1877), Abbaye aux Dames, Caen, https://inventaire-des-orgues.fr/detail/orgue-caen-abbaye-aux-dames-fr-14118-caenn-aux_da1-x/ — 16 independent stops and 4 borrowed pedal controls, 56-note manuals, 30-note pedal, A440 equal temperament. Listed disposition includes subsequent changes; modelled as romantic.

## Implementation

`tonal_styles.py` supplies separate, family-specific relative harmonic trims (not absolute measured harmonic targets). Classical principals emphasize developed upper partials, open and stopped flutes retain articulation/colour through their existing physical model, and reeds retain a more upper-partial-rich colour. Romantic foundations are rounder, strings have more developed harmonics, and chorus reeds have more low-order harmonic weight and level. The exact numerical curves are editorial choices. These are not universal properties of every organ in either tradition. No transient or oscillator changes were made: slow Romantic speech, high wind pressure and harmonic double-length pipe physics are not modelled by the new profiles. Existing physical attacks are retained. The output filters are outside the self-oscillating loop; their bounded frequency-dependent fade remains active near Nyquist. Output gain is conservatively adjusted for headroom. The isolated and level-matched A4 comparisons are generated from the actual DSP by `render_tonal_comparison.py`.

Styles are embedded into the parameter banks, not stored as external references. The 31 neutral ranks are still available. Two style libraries provide 62 additional banks and 88 additional stops. No schema or DSP change was required; no compatibility or conversion layer was added.
