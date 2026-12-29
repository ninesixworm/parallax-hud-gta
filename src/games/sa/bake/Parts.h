// Takes everything that is not ground apart into connected parts, and finds out what each of them is: a house, a bridge,
// a rock, a fence, or a small thing that only the view from nearby shows.

#pragma once

#include <cstdint>
#include <limits>
#include <vector>

#include "core/Vec3.h"
#include "core/bake/Workers.h"
#include "games/sa/bake/Ground.h"
#include "games/sa/bake/World.h"

namespace parallax::sa::baker
{
    enum class Kind : std::uint8_t
    {
        House,
        Concrete, // bridges, dams, walls of docks
        Steel,
        Bars, // sheets with holes: bridges, masts and fences
        Rock, // hills and cliffs that no way leads to
        Water,
        Ground,
        Nothing, // left out
    };

    struct Part
    {
        Kind kind = Kind::House;
        bool isDetail = false; // only the view from nearby shows it: a garden wall, a post, a fence
        std::uint16_t object = 0;
        std::uint16_t texture = 0; // of its largest face
        Vec3 low; // the corners of a box around it
        Vec3 high;
        float width = 0.0f; // of its footprint, whichever way it is turned
        float length = 0.0f;
        float area = 0.0f; // of all faces together

        Vec3 Middle() const
        {
            return (low + high) * 0.5f;
        }

        float Size() const
        {
            return Length(high - low);
        }
    };

    struct Parts
    {
        static constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();

        std::vector<Part> parts;
        std::vector<Kind> kinds;           // of each face of the world
        std::vector<std::uint32_t> partOf; // each face; kNone for the ground and for faces that are left out

        bool IsDetail(std::uint32_t face) const
        {
            return partOf[face] != kNone && parts[partOf[face]].isDetail;
        }
    };

    Parts FindParts(const World& world, const Ground& ground, const Workers& workers);
}
