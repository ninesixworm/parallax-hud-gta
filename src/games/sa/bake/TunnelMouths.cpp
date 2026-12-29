#include "games/sa/bake/TunnelMouths.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>

#include "games/sa/bake/Palette.h"
#include "games/sa/bake/SurfaceFinder.h"

namespace parallax::sa::baker
{
    namespace
    {
        // The ceiling of a tunnel lies this high above its road, in meters.
        constexpr float kLowest = 2.6f;
        constexpr float kHighest = 12.0f;

        class MouthFinder
        {
        public:
            MouthFinder(const World& world, const Parts& parts)
                : ceilings_(world, [&](std::uint32_t face)
                {
                    const Kind kind = parts.kinds[face];
                    const Vec3 across = world.At(face).Across();
                    return kind != Kind::Nothing && kind != Kind::Water && kind != Kind::Bars && !parts.IsDetail(face) &&
                           across.z < -0.3f * Length(across);
                })
            {
            }

            // Between a point of a road before a tunnel and one inside of it.
            std::optional<TunnelMouth> Find(const RoadLine& line, std::size_t outside, std::size_t inside) const
            {
                constexpr float kStep = 0.5f;
                const Vec3 way = line.points[inside] - line.points[outside];
                const float length = std::hypot(way.x, way.y);
                if (length < kStep)
                {
                    return std::nullopt;
                }
                TunnelMouth mouth;
                mouth.inward = {way.x / length, way.y / length, 0.0f};
                for (float distance = 0.0f; distance <= length; distance += kStep)
                {
                    mouth.place = line.points[outside] + way * (distance / length);
                    if (const auto ceiling = CeilingAt(mouth.place))
                    {
                        mouth.ceiling = *ceiling;
                        const bool isForth = inside > outside;
                        mouth.left = ReachOf(mouth, 1.0f, isForth ? line.left[inside] : line.right[inside]);
                        mouth.right = ReachOf(mouth, -1.0f, isForth ? line.right[inside] : line.left[inside]);
                        return mouth;
                    }
                }
                return std::nullopt;
            }

        private:
            std::optional<float> CeilingAt(const Vec3& place) const
            {
                constexpr float kMiddle = (kLowest + kHighest) / 2.0f;
                const auto hit = ceilings_.Nearest(place.x, place.y, place.z + kMiddle, kHighest - kMiddle);
                return hit ? std::optional(hit.z) : std::nullopt;
            }

            // How far the ceiling goes on to one side, but at least as far as the road.
            float ReachOf(const TunnelMouth& mouth, float side, float road) const
            {
                constexpr float kStep = 0.5f;
                constexpr float kInside = 1.0f; // behind the edge
                constexpr float kFarthest = 24.0f;
                constexpr float kSame = 3.0f;
                const Vec3 left{-mouth.inward.y, mouth.inward.x, 0.0f};
                float reach = 0.0f;
                while (reach < kFarthest)
                {
                    const auto ceiling = CeilingAt(mouth.place + mouth.inward * kInside + left * (side * (reach + kStep)));
                    if (!ceiling || std::fabs(*ceiling - mouth.ceiling) > kSame)
                    {
                        break;
                    }
                    reach += kStep;
                }
                return std::max(reach, road);
            }

            SurfaceFinder ceilings_;
        };
    }

    std::vector<TunnelMouth> FindTunnelMouths(const World& world, const Parts& parts, std::span<const RoadLine> lines,
                                              const Workers& workers)
    {
        const MouthFinder finder(world, parts);
        std::vector<std::vector<TunnelMouth>> found(lines.size());
        workers.ForEach(lines.size(), [&](std::size_t i)
        {
            const RoadLine& line = lines[i];
            ForEachRun(line.isTunnel, [&](std::size_t first, std::size_t end)
            {
                constexpr std::size_t kDeep = 2; // the first covered points can lie before the real edge
                if (line.isTunnel[first] == 0)
                {
                    return;
                }
                if (first > 0)
                {
                    if (const auto mouth = finder.Find(line, first - 1, std::min(first + kDeep, end - 1)))
                    {
                        found[i].push_back(*mouth);
                    }
                }
                if (end < line.Size())
                {
                    if (const auto mouth = finder.Find(line, end, std::max(end - 1, first + kDeep) - kDeep))
                    {
                        found[i].push_back(*mouth);
                    }
                }
            });
        });
        std::vector<TunnelMouth> mouths;
        for (const std::vector<TunnelMouth>& some : found)
        {
            std::ranges::copy(some, std::back_inserter(mouths));
        }
        return mouths;
    }

    void AddTunnelMouths(std::span<const TunnelMouth> mouths, bake::SceneBuilder& scene)
    {
        constexpr float kBehind = 1.2f; // the edge
        // The sheet reaches into the ground and into the ceiling, so there are no gaps around it.
        constexpr float kBelow = 1.5f;
        constexpr float kAbove = 0.3f;
        std::vector<bake::ColoredShape> shapes;
        const std::uint32_t dark = PackColor(palette::kTunnelTop);
        const std::uint32_t light = PackColor(palette::kTunnelFoot);
        for (const TunnelMouth& mouth : mouths)
        {
            const Vec3 middle = mouth.place + mouth.inward * kBehind;
            const Vec3 left{-mouth.inward.y, mouth.inward.x, 0.0f};
            const auto corner = [&](float side, float z)
            {
                const Vec3 place = middle + left * side;
                return Vec3{place.x, place.y, z};
            };
            const float foot = mouth.place.z - kBelow;
            const float top = mouth.ceiling + kAbove;
            const Vec3 a = corner(mouth.left, foot);
            const Vec3 b = corner(-mouth.right, foot);
            const Vec3 c = corner(-mouth.right, top);
            const Vec3 d = corner(mouth.left, top);
            shapes.push_back({{a, b, c}, {light, light, dark}});
            shapes.push_back({{a, c, d}, {light, dark, dark}});
        }
        for (const map::Detail detail : {map::Detail::Full, map::Detail::Simple})
        {
            scene.Add(detail, map::Layer::Buildings, shapes);
        }
    }
}
