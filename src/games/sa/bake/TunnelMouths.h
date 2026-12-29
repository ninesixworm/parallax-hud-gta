// The openings of tunnels. On the map a hill with a tunnel in it is closed, and only dashes show where the road goes on.
// Without anything in the opening the road would run against the grass of the hill, so every opening gets a dark sheet, a
// little behind its edge.

#pragma once

#include <span>
#include <vector>

#include "core/bake/SceneBuilder.h"
#include "core/bake/Workers.h"
#include "games/sa/bake/Parts.h"
#include "games/sa/bake/RoadLines.h"
#include "games/sa/bake/World.h"

namespace parallax::sa::baker
{
    struct TunnelMouth
    {
        Vec3 place;  // on the road, under the edge of what covers it
        Vec3 inward; // the way into the tunnel, seen from above, with the length 1
        // How far the opening reaches to both sides, for someone who looks into it.
        float left = 0.0f;
        float right = 0.0f;
        float ceiling = 0.0f; // its height
    };

    std::vector<TunnelMouth> FindTunnelMouths(const World& world, const Parts& parts, std::span<const RoadLine> lines,
                                              const Workers& workers);

    void AddTunnelMouths(std::span<const TunnelMouth> mouths, bake::SceneBuilder& scene);
}
