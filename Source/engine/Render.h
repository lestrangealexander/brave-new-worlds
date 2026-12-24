// Brave New Worlds - the engine's front door. The heavy code compiles once, in Render.cpp, with its own flags.
#pragma once
#include "Types.h"

namespace bnw
{
Buf renderCard (const Settings&, const std::vector<Chord>&);        // throws Cancelled if told to stop
ChordInfo hearChord (const Buf&, double fs);
Buf resample (const Buf&, double fsIn, double fsOut);
double loudestMoment (const Buf&, double fs);                       // LUFS, 400 ms
} // namespace bnw
