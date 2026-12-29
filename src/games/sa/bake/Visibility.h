// Finds the faces that the camera of the map can ever see.
//
// Two thirds of a city are walls between houses that touch, floors under roofs and things inside of other things. The
// map leaves them out, which is why it can show the whole state at once.

#pragma once

#include <cstdint>
#include <vector>

#include "core/bake/Workers.h"
#include "games/sa/bake/Ground.h"
#include "games/sa/bake/Parts.h"
#include "games/sa/bake/World.h"

namespace parallax::sa::baker
{
    // 1 for each face that is visible from at least one side. If the game has a wall twice, once for each side, only one of
    // the two stays. Bars and faces that are left out always have 0, and they don't hide anything. Small things don't hide
    // anything either, because from far away they are not there.
    std::vector<std::uint8_t> FindVisibleFaces(const World& world, const Parts& parts, const Workers& workers);

    // Takes all other faces out of the world, and with them half of its memory. The faces that stay get new numbers.
    void KeepVisibleFaces(const std::vector<std::uint8_t>& visible, World& world, Ground& ground, Parts& parts);
}
