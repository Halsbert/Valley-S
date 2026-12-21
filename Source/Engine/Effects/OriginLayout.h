#pragma once
namespace valley::origin
{
    // Append only. The first 54 IDs belong to the initial rack.
    constexpr int performance=54, stack=60, macros=78, envelopes=86, lfos=102;
    constexpr int routes=134, effects=170, curves=186, arp=314, tuning=326, spectrum=454, harmonics=24, end=spectrum+2*harmonics;
    constexpr int points=16, slotCount=12;
}
