#pragma once

#include <kobdsp/CutFilter.h>

namespace redShift
{
inline constexpr float lowCutDefault = 80.0f;
inline constexpr float highCutDefault = 12000.0f;

// Red-Shift's Low Cut and High Cut: KobDSP's shared CutFilter at 12 dB/oct (two-pole Butterworth).
// The High Cut knob reaches 25 kHz, so it fades itself out between 20 and 25 kHz
// (KobDSP's default is 16-20 kHz) and is bit-exact bypass at 25 kHz.
inline kobdsp::CutFilter makeCutFilter(kobdsp::CutFilter::Type type)
{
    kobdsp::CutFilter filter(type, 2);
    filter.setHighCutTop(25000.0, 1.25);
    return filter;
}
}
