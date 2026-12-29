// Streets that the game has no nodes for, because its drivers never use them: alleys behind houses, driveways, the winding
// street of San Fierro. They were found where a long strip of tarmac lies beside the roads that the nodes know.

#pragma once

#include <vector>

#include "core/Vec3.h"

namespace parallax::sa::baker
{
    struct ExtraRoad
    {
        float width;
        std::vector<Vec3> points; // the ground gives their heights
    };

    const std::vector<ExtraRoad>& ExtraRoads();
}
