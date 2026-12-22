#pragma once
namespace valley::origin
{
    // Append only. The first 54 IDs belong to the initial rack.
    constexpr int performance=54, stack=60, macros=78, envelopes=86, lfos=102;
    constexpr int routes=134, effects=170, curves=186, arp=314, tuning=326, spectrum=454, harmonics=24, matter=spectrum+2*harmonics, organism=matter+12, reactor=organism+8;
    constexpr int operators=reactor+6, links=operators+8*6, body=links+64, end=body+12, destinations=32;
    constexpr int points=16, slotCount=12;
}

namespace valley::origin
{
    // First twelve modes, normalised to the fundamental. The final row is synthetic.
    constexpr int modes=12;
    inline constexpr double ratios[4][modes] {
        {1,2,3,4,5,6,7,8,9,10,11,12},
        {1,2.756,5.404,8.933,13.344,18.637,24.812,31.868,39.808,48.628,58.33,68.914},
        {1,1.593,2.136,2.295,2.653,2.917,3.156,3.5,3.6,3.65,4.06,4.23},
        {1,1.007,1.5,2.019,2.71,3.01,3.95,4.04,5.44,6.17,7.99,9.12}
    };
}
