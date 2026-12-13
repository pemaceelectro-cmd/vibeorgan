#pragma once
// Typical, approximate random-incidence energy absorption coefficients per octave band,
// 63 Hz to 8 kHz. Values from 125 Hz to 4 kHz follow common room-acoustics
// tables; 63 Hz and 8 kHz are extrapolated. They describe the surface each
// SDN node stands for; the decay fit may scale them per band (see SdnNetwork).
#include "SdnBands.h"

namespace organ::sdn::materials {

inline constexpr SdnBandArray stone{.02, .02, .02, .03, .03, .04, .05, .05};
inline constexpr SdnBandArray plaster{.02, .02, .02, .03, .04, .05, .05, .06};
inline constexpr SdnBandArray stoneFloor{.01, .01, .01, .01, .02, .02, .02, .03};
inline constexpr SdnBandArray brick{.03, .03, .03, .04, .05, .07, .07, .08};
inline constexpr SdnBandArray glass{.30, .35, .25, .18, .12, .07, .04, .04};
inline constexpr SdnBandArray woodPanelling{.30, .28, .22, .17, .09, .10, .11, .11};
inline constexpr SdnBandArray emptyPews{.08, .12, .16, .20, .24, .26, .27, .27};
inline constexpr SdnBandArray occupiedPews{.40, .50, .62, .75, .80, .80, .77, .75};
inline constexpr SdnBandArray woodFloor{.15, .15, .11, .10, .07, .06, .07, .07};
inline constexpr SdnBandArray upholsteredSeats{.35, .49, .66, .80, .88, .82, .70, .65};
// Treatments the preset characters add to the treatable surfaces:
// a thin panel or membrane over an air space (low-frequency absorber),
inline constexpr SdnBandArray thinPanel{.38, .40, .25, .12, .08, .07, .07, .07};
// a thick porous absorber (broadband above about 250 Hz),
inline constexpr SdnBandArray porousAbsorber{.08, .20, .55, .90, .96, .96, .94, .92};
// a light fabric hung flat against a wall (treble absorber).
inline constexpr SdnBandArray lightFabric{.02, .03, .04, .11, .17, .24, .35, .40};

} // namespace organ::sdn::materials
