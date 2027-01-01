#pragma once

// How lunar coordinates are solved. The Lunar Atlas and the Flashes watch each
// keep their own choice. The values are saved, so they must not change.
enum class LunarAtlasSolverMode
{
    LocalOffline,
    LocalWithSkySolverFallback,
    SkySolverOnline
};
