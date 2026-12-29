#include "doctest/doctest.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "GameFiles.h"
#include "SceneReader.h"
#include "core/bake/Progress.h"
#include "core/bake/Workers.h"
#include "core/files/Bytes.h"
#include "games/sa/bake/Baker.h"
#include "games/sa/bake/ExtraRoads.h"
#include "games/sa/bake/Palette.h"
#include "games/sa/bake/SurfaceNames.h"
#include "games/sa/bake/Zones.h"

using namespace parallax;
using namespace parallax::sa::baker;

namespace
{
    // A model that a test puts onto the island.
    struct Thing
    {
        std::string model;
        test::Shape shape;
        Vec3 place;                 // from the middle of the island
        std::string group = "more"; // the name of its definition file
    };

    // What a test can add to the tiny game.
    struct Extras
    {
        bool hollow = false;  // a part of the land lies lower than the sea
        bool bridge = false;  // the street crosses a pit over something that looks like a house
        bool railway = false; // with a long straight part
        bool hills = false;
        std::vector<Thing> things = {};
        std::vector<test::Picture> textures = {};
        test::Ways ways = {}; // from the middle of the island, like the things
    };

    // An island in the sea, with a street across it, a house, a mast and a tree.
    class TinyGame
    {
    public:
        explicit TinyGame(const Extras& extras = {})
        {
            test::Shape island;
            island.textures = {"grasstype4", "sandnew_law"};
            constexpr int kCells = 24;
            constexpr float kSize = 20.0f;
            constexpr int kStreetStart = 4;
            const auto placeOf = [](int cell) { return (static_cast<float>(cell) - kCells / 2.0f) * kSize; };
            const auto heightAt = [&extras](float x, float y)
            { return kHeight + (extras.hills ? 4.0f * std::sin(x / 35.0f) * std::cos(y / 50.0f) : 0.0f); };
            const auto corner = [&](int x, int y)
            {
                const float px = placeOf(x);
                const float py = placeOf(y);
                const float fromEdge = static_cast<float>(kCells) * kSize / 2.0f - std::max(std::fabs(px), std::fabs(py));
                if (extras.hollow && px >= kHollow.x - 60.0f && px <= kHollow.x + 60.0f && py >= kHollow.y - 60.0f &&
                    py <= kHollow.y + 60.0f)
                {
                    return Vec3{px, py, kHollow.z};
                }
                if (extras.bridge && std::fabs(px) <= kHalfBridge && py >= -40.0f && py <= 60.0f)
                {
                    return Vec3{px, py, kHeight - 7.0f};
                }
                return Vec3{px, py, std::min(heightAt(px, py), fromEdge * 0.25f - 6.0f)};
            };
            for (int y = 0; y < kCells; ++y)
            {
                for (int x = 0; x < kCells; ++x)
                {
                    const bool isStreet = y == kCells / 2 && x >= kStreetStart && x < kCells - kStreetStart;
                    const bool isPit = extras.bridge && std::fabs(corner(x, y).x + kSize / 2.0f) < kHalfBridge;
                    if (isStreet && !isPit)
                    {
                        continue;
                    }
                    const bool isBeach = corner(x, y).z < 3.0f || corner(x + 1, y + 1).z < 3.0f;
                    island.AddQuad(corner(x, y), corner(x + 1, y), corner(x + 1, y + 1), corner(x, y + 1), isBeach ? 1 : 0);
                }
            }
            test::Shape street;
            street.textures = {"vegasroad1_256"};
            for (int x = kStreetStart; x < kCells - kStreetStart; ++x)
            {
                const float left = placeOf(x);
                const float right = placeOf(x + 1);
                if (!extras.bridge || std::fabs(left + kSize / 2.0f) > kHalfBridge)
                {
                    street.AddQuad({left, 0, heightAt(left, 0)}, {right, 0, heightAt(right, 0)},
                                   {right, kSize, heightAt(right, kSize)}, {left, kSize, heightAt(left, kSize)}, 0);
                }
            }
            test::Shape bridge;
            bridge.textures = {"brickwall", "dirtyroof"};
            bridge.AddBox({-kHalfBridge, 0, kHeight - 2.0f}, {kHalfBridge, 20, kHeight}, 0);
            test::Shape house;
            house.textures = {"brickwall", "dirtyroof"};
            house.AddBox({-12, -9, 0}, {12, 9, 14}, 0);
            test::Shape mast;
            mast.textures = {"radiomast"};
            mast.mask = "radiomasta";
            mast.AddQuad({-2, 0, 0}, {2, 0, 0}, {2, 0, 40}, {-2, 0, 40}, 0);
            test::Shape tree;
            tree.textures = {"leaves"};
            tree.AddBox({-3, -3, 3}, {3, 3, 9}, 0);

            std::vector<Vec3> nodes;
            for (int i = 0; i <= 7; ++i)
            {
                nodes.push_back({-145.0f + 41.0f * static_cast<float>(i), 10.0f, kHeight});
            }
            test::Ways ways = extras.ways;
            ways.roads.insert(ways.roads.begin(), nodes);
            // All of them have to lie in one square of the path files, so the whole island lies a little to the side.
            for (std::vector<std::vector<Vec3>>* some : {&ways.roads, &ways.footpaths})
            {
                for (std::vector<Vec3>& way : *some)
                {
                    std::ranges::transform(way, way.begin(), [](const Vec3& node) { return node + kPlace; });
                }
            }
            const std::uint16_t square = test::SquareOf(ways.roads[0][0]);
            std::vector<test::Picture> textures{{"grasstype4", 8, 0xFF40A040, false}, {"sandnew_law", 8, 0xFFE0D090, false},
                                                {"vegasroad1_256", 8, 0xFF606060, false}, {"brickwall", 8, 0xFFA05040, false},
                                                {"radiomast", 32, 0xFFA0A0A0, true}, {"leaves", 8, 0xFF208020, true}};
            textures.insert(textures.end(), extras.textures.begin(), extras.textures.end());
            std::vector<test::ArchiveFile> files{{"island.dff", test::MakeModel(island)},
                                                 {"street.dff", test::MakeModel(street)},
                                                 {"house.dff", test::MakeModel(house)},
                                                 {"bridge.dff", test::MakeModel(bridge)},
                                                 {"mast.dff", test::MakeModel(mast)},
                                                 {"veg_tree.dff", test::MakeModel(tree)},
                                                 {"tiny.txd", test::MakeTextures(textures)},
                                                 {std::format("nodes{}.dat", square), test::MakeRoads(square, ways)}};
            std::string list = "IDE DATA\\MAPS\\tiny.IDE\nIPL DATA\\MAPS\\tiny.IPL\n";
            AddThings(extras.things, files, list);
            folder_.Write("models/gta3.img", test::MakeArchive(files));
            folder_.Write("data/gta.dat", list);
            folder_.Write("data/maps/tiny.ide", "objs\n1, island, tiny, 299, 0\n2, street, tiny, 299, 0\n3, house, tiny, 299, 0\n"
                                                "4, mast, tiny, 299, 4\n5, veg_tree, tiny, 299, 4\n6, bridge, tiny, 299, 0\nend\n");
            folder_.Write("data/maps/tiny.ipl", "inst\n"
                                                "1, island, 0, 400, 400, 0, 0, 0, 0, 1, -1\n"
                                                "2, street, 0, 400, 400, 0, 0, 0, 0, 1, -1\n"
                                                "3, house, 0, 460, 440, 10, 0, 0, 0, 1, -1\n"
                                                "4, mast, 0, 340, 440, 10, 0, 0, 0, 1, -1\n"
                                                "5, veg_tree, 0, 340, 340, 10, 0, 0, 0, 1, -1\n" +
                                                    std::string(extras.bridge ? "6, bridge, 0, 400, 400, 0, 0, 0, 0, 1, -1\n" : "") +
                                                    "end\n");
            if (extras.railway)
            {
                folder_.Write("data/paths/tracks.dat", "6\n220 340 10 0\n240 340 10 0\n260 340 10 0\n"
                                                       "500 340 10 0\n520 340 10 0\n540 340 10 0\n");
            }
            // The sea lies under the whole island, but not under the hollow.
            const Vec3 hole = kPlace + kHollow;
            const float half = extras.hollow ? 70.0f : 0.0f;
            folder_.Write("data/water.dat", "processed\n" + Sea(-3000, -3000, hole.x - half, 3000) +
                                                Sea(hole.x + half, -3000, 3000, 3000) +
                                                Sea(hole.x - half, -3000, hole.x + half, hole.y - half) +
                                                Sea(hole.x - half, hole.y + half, hole.x + half, 3000));
        }

        static constexpr float kHeight = 10.0f;
        static constexpr Vec3 kPlace{400.0f, 400.0f, 0.0f};
        static constexpr Vec3 kHollow{100.0f, 120.0f, -0.4f}; // from the middle of the island
        static constexpr float kHalfBridge = 40.0f;

        const test::Folder& Folder() const
        {
            return folder_;
        }

        std::string Bake(int threads) const
        {
            const bake::Workers workers(threads);
            bake::Progress progress;
            std::ostringstream file;
            BakeMap(folder_.Path(), workers, progress, file);
            return file.str();
        }

    private:
        // Each group gets a file with its definitions, and all of them together one with their places.
        void AddThings(const std::vector<Thing>& things, std::vector<test::ArchiveFile>& files, std::string& list) const
        {
            std::map<std::string, std::string> definitions;
            std::string places = "inst\n";
            int number = 100;
            for (const Thing& thing : things)
            {
                const Vec3 place = kPlace + thing.place;
                files.push_back({thing.model + ".dff", test::MakeModel(thing.shape)});
                definitions[thing.group] += std::format("{}, {}, tiny, 299, 0\n", number, thing.model);
                places += std::format("{}, {}, 0, {}, {}, {}, 0, 0, 0, 1, -1\n", number, thing.model, place.x, place.y, place.z);
                ++number;
            }
            for (const auto& [group, lines] : definitions)
            {
                folder_.Write("data/maps/" + group + ".ide", "objs\n" + lines + "end\n");
                list += "IDE DATA\\MAPS\\" + group + ".IDE\n";
            }
            folder_.Write("data/maps/things.ipl", places + "end\n");
            list += "IPL DATA\\MAPS\\things.IPL\n";
        }

        // A line of water.dat: a rectangle of the sea. An empty one is left out.
        static std::string Sea(float left, float bottom, float right, float top)
        {
            if (left >= right || bottom >= top)
            {
                return {};
            }
            const auto corner = [](float x, float y) { return std::format("{} {} 0 0 0 0 0 ", x, y); };
            return corner(left, bottom) + corner(right, bottom) + corner(left, top) + corner(right, top) + "1\n";
        }

        test::Folder folder_;
    };
}

TEST_CASE("the names of textures tell what a surface is")
{
    CHECK(SurfaceOf("vegasroad1_256") == Surface::Tarmac);
    CHECK(SurfaceOf("grasstype4") == Surface::Grass);
    CHECK(SurfaceOf("sandnew_law") == Surface::Sand);
    CHECK(SurfaceOf("ws_sandstone2") != Surface::Sand);
    CHECK(SurfaceOf("roadsign_vgn") == Surface::Nothing);
    CHECK(SurfaceOf("redclifftop256") == Surface::Rock);
    CHECK(SurfaceOf("whatever") == Surface::Wall);
    CHECK(SurfaceOf("chainfence") == Surface::Wall);
    CHECK(SurfaceOf("sw_flowerbed") == Surface::Dirt);
    CHECK(SurfaceOf("ws_bridgepave") == Surface::Tarmac);
    CHECK(IsPatternOfBars("goldengate5_sfw"));
    CHECK_FALSE(IsPatternOfBars("brickwall"));
    CHECK(SurfaceOf("cw2_mountroad") == Surface::Dirt);
    CHECK(IsTrack("dirttrail1"));
    CHECK(IsTrack("sw_farmroad01"));
    CHECK_FALSE(IsTrack("grasstype4"));
}

TEST_CASE("a tiny game becomes a map")
{
    const TinyGame game;
    const std::string data = game.Bake(3);
    const test::Scene scene = test::ReadScene(data);
    CHECK(scene.header.source == SourceOf(game.Folder().Path()));

    using map::Detail;
    using map::Layer;
    for (const Detail detail : {Detail::Full, Detail::Simple, Detail::Far})
    {
        CHECK(scene.CountTriangles(detail, Layer::Ground) > 10);
        CHECK(scene.CountTriangles(detail, Layer::Buildings) >= 10);
    }
    CHECK(scene.CountTriangles(Detail::Simple, Layer::Sea) > 100);
    CHECK(scene.CountTriangles(Detail::Full, Layer::Roads) >= 2);
    CHECK(scene.CountTriangles(Detail::Full, Layer::Lines) > 4);
    CHECK(scene.CountTriangles(Detail::Far, Layer::FarRoads) >= 2);
    CHECK(scene.CountTriangles(Detail::Full, Layer::Decks) == 0);
    CHECK(scene.patterns.size() == 1);
    CHECK(scene.bars.size() == 1);

    // Heights: the grids lie around the middle of the map.
    const auto at = [](const auto& grid, float cell, float x, float y)
    {
        const float middle = static_cast<float>(grid.Width()) / 2.0f;
        return grid.At(static_cast<int>(x / cell + middle), static_cast<int>(y / cell + middle));
    };
    const Vec3& place = TinyGame::kPlace;
    const float height = at(scene.surface, scene.surfaceCell, place.x, place.y + 60.0f) * map::kSurfaceStep;
    CHECK(height == doctest::Approx(TinyGame::kHeight).epsilon(0.01));
    CHECK(at(scene.surface, scene.surfaceCell, -1000.0f, 0.0f) == 0);
    CHECK(at(scene.ground, scene.header.gridCell, place.x, place.y) > 5.0f);
    CHECK(at(scene.obstacles, scene.header.gridCell, 460.0f, 440.0f) == doctest::Approx(24.0f).epsilon(0.02));
    CHECK(at(scene.obstacles, scene.header.gridCell, -1000.0f, 0.0f) == 0.0f);

    // Cars go both ways along the one street.
    REQUIRE(scene.roads.size() == 1);
    CHECK(scene.junctions.size() == 2);
    CHECK(scene.roads[0].flags == (map::kForth | map::kBack | map::kDrawn));
    CHECK(scene.roads[0].length == doctest::Approx(287.0f).epsilon(0.03));

    // The number of threads must not change anything.
    CHECK(game.Bake(1) == data);
}

namespace
{
    // The highest place of a layer at a point, with all details, and its color. Nothing if the layer isn't there.
    std::optional<map::Vertex> TopOf(const test::Scene& scene, map::Layer layer, float x, float y)
    {
        std::optional<map::Vertex> top;
        for (const test::Tile& tile : scene.tiles)
        {
            for (const map::Part& part : tile.parts)
            {
                if (tile.header.detail != map::Detail::Full || part.layer != layer)
                {
                    continue;
                }
                for (std::uint32_t i = part.firstIndex; i < part.firstIndex + part.indexCount; i += 3)
                {
                    const auto corner = [&](std::uint32_t j) { return tile.vertices[part.firstVertex + tile.indices[i + j]]; };
                    const map::Vertex a = corner(0);
                    const map::Vertex b = corner(1);
                    const map::Vertex c = corner(2);
                    const auto area = [](float ax, float ay, float bx, float by, float cx, float cy)
                    { return (bx - ax) * (cy - ay) - (by - ay) * (cx - ax); };
                    const float whole = area(a.x, a.y, b.x, b.y, c.x, c.y);
                    if (whole == 0.0f)
                    {
                        continue;
                    }
                    const float shareA = area(x, y, b.x, b.y, c.x, c.y) / whole;
                    const float shareB = area(a.x, a.y, x, y, c.x, c.y) / whole;
                    const float shareC = 1.0f - shareA - shareB;
                    const float z = a.z * shareA + b.z * shareB + c.z * shareC;
                    if (shareA >= 0.0f && shareB >= 0.0f && shareC >= 0.0f && (!top || z > top->z))
                    {
                        top = map::Vertex{x, y, z, a.color};
                    }
                }
            }
        }
        return top;
    }

    // Making a map takes a while, so several tests look at the same one.
    const test::Scene& HollowAndHills()
    {
        static const test::Scene scene = test::ReadScene(TinyGame(Extras{.hollow = true, .hills = true}).Bake(2));
        return scene;
    }

    const test::Scene& BridgeAndRailway()
    {
        static const test::Scene scene = test::ReadScene(TinyGame(Extras{.bridge = true, .railway = true}).Bake(2));
        return scene;
    }
}

TEST_CASE("land that lies lower than the sea stays on top")
{
    const test::Scene& scene = HollowAndHills();
    const Vec3 place = TinyGame::kPlace + TinyGame::kHollow;
    for (const float step : {-20.0f, 1.0f, 25.0f})
    {
        const std::optional<map::Vertex> top = TopOf(scene, map::Layer::Ground, place.x + step, place.y + step / 2.0f);
        REQUIRE(top);
        CHECK(top->z == doctest::Approx(TinyGame::kHollow.z).epsilon(0.05));
    }
}

TEST_CASE("a street goes on over a bridge that looks like a house")
{
    const test::Scene& scene = BridgeAndRailway();
    for (const float x : {-60.0f, -25.0f, 1.0f, 25.0f, 60.0f})
    {
        const std::optional<map::Vertex> top =
            TopOf(scene, map::Layer::Roads, TinyGame::kPlace.x + x, TinyGame::kPlace.y + 10.5f);
        REQUIRE(top);
        CHECK(top->z == doctest::Approx(TinyGame::kHeight).epsilon(0.05));
    }
}

TEST_CASE("a railway has no gap where its points are far apart")
{
    const test::Scene& scene = BridgeAndRailway();
    for (const float x : {230.0f, 300.0f, 380.0f, 450.0f, 530.0f})
    {
        CHECK(TopOf(scene, map::Layer::Tracks, x, 340.3f));
    }
}

namespace
{
    test::Shape MakeBox(const Vec3& low, const Vec3& high, const std::string& texture)
    {
        test::Shape shape;
        shape.textures = {texture};
        shape.AddBox(low, high, 0);
        return shape;
    }

    // A rectangle that lies on the ground. The nodes of the ways are exact to an eighth of a meter.
    constexpr float kAbove = 0.125f;

    test::Shape MakePlate(float width, float length, const std::string& texture)
    {
        test::Shape shape;
        shape.textures = {texture};
        shape.AddQuad({0, 0, kAbove}, {width, 0, kAbove}, {width, length, kAbove}, {0, length, kAbove}, 0);
        return shape;
    }

    test::Shape MakeRoofOnPosts()
    {
        test::Shape shape;
        shape.textures = {"dirtyroof", "brickwall"};
        shape.AddBox({0, 0, 4}, {12, 12, 4.6f}, 0);
        for (const float x : {0.5f, 11.1f})
        {
            for (const float y : {0.5f, 11.1f})
            {
                shape.AddBox({x, y, 0}, {x + 0.4f, y + 0.4f, 4}, 1);
            }
        }
        return shape;
    }

    test::Shape MakeFence()
    {
        test::Shape shape;
        shape.textures = {"chainfence"};
        shape.mask = "chainfencea";
        shape.AddQuad({0, 0, 0}, {20, 0, 0}, {20, 0, 2.5f}, {0, 0, 2.5f}, 0);
        return shape;
    }

    test::Shape MakeBillboard()
    {
        test::Shape shape;
        shape.textures = {"brickwall"};
        shape.AddBox({0, 0, 6}, {12, 0.4f, 12}, 0);
        shape.AddBox({5.7f, 0, 0}, {6.3f, 0.4f, 6}, 0);
        return shape;
    }

    // One sheet with two sides.
    test::Shape MakeScreen()
    {
        test::Shape shape;
        shape.textures = {"brickwall"};
        shape.AddQuad({0, 0, 0}, {10, 0, 0}, {10, 0, 10}, {0, 0, 10}, 0);
        shape.AddQuad({0, 0, 0}, {0, 0, 10}, {10, 0, 10}, {10, 0, 0}, 0);
        return shape;
    }

    // Over the street, which goes through it from one end to the other.
    test::Shape MakeHill(float length)
    {
        constexpr float kTop = 14.0f;
        constexpr float kCeiling = 6.0f;
        constexpr float kSlope = 30.0f;
        constexpr float kStreet = 20.0f; // its width
        test::Shape shape;
        shape.textures = {"grasstype4", "concretewall"};
        shape.AddQuad({0, 0, kTop}, {length, 0, kTop}, {length, kStreet, kTop}, {0, kStreet, kTop}, 0);
        shape.AddQuad({0, -kSlope, 0}, {length, -kSlope, 0}, {length, 0, kTop}, {0, 0, kTop}, 0);
        shape.AddQuad({0, kStreet, kTop}, {length, kStreet, kTop}, {length, kStreet + kSlope, 0}, {0, kStreet + kSlope, 0}, 0);
        shape.AddQuad({0, 0, kCeiling}, {0, kStreet, kCeiling}, {length, kStreet, kCeiling}, {length, 0, kCeiling}, 1);
        for (const float x : {0.0f, length})
        {
            shape.AddQuad({x, 0, kCeiling}, {x, kStreet, kCeiling}, {x, kStreet, kTop}, {x, 0, kTop}, 1);
            shape.AddQuad({x, -kSlope, 0}, {x, 0, 0}, {x, 0, kTop}, {x, 0, kTop}, 0);
            shape.AddQuad({x, kStreet, 0}, {x, kStreet + kSlope, 0}, {x, kStreet, kTop}, {x, kStreet, kTop}, 0);
        }
        return shape;
    }

    // Where the things of the town stand, from the middle of the island.
    constexpr Vec3 kGardenWall{90, 50, 10};
    constexpr Vec3 kQuay{90, 80, 10};
    constexpr Vec3 kRoof{110, 110, 10};
    constexpr Vec3 kFence{90, -50, 10};
    constexpr Vec3 kBillboard{120, -50, 10};
    constexpr Vec3 kLamp{140, -50, 10};
    constexpr Vec3 kScreen{90, -90, 10};
    constexpr Vec3 kSandbank{270, -20, 0};
    constexpr Vec3 kHill{-130, 0, 10};
    constexpr float kHillLength = 60.0f;
    constexpr Vec3 kPath{0, -150, 10};
    constexpr Vec3 kTrack{60, -165, 10};
    constexpr Vec3 kSquare{100, -150, 10};
    constexpr float kNowhere = 20.0f; // cars drive here, over nothing but grass

    // A town with one of everything.
    const test::Scene& Town()
    {
        static const test::Scene scene = []
        {
            Extras extras;
            extras.things = {{"wall_garden", MakeBox({0, 0, 0}, {20, 0.3f, 1.2f}, "brickwall"), kGardenWall},
                             {"wall_quay", MakeBox({0, 0, 0}, {30, 0.6f, 5}, "brickwall"), kQuay},
                             {"roof", MakeRoofOnPosts(), kRoof},
                             {"net", MakeFence(), kFence},
                             {"billbrd", MakeBillboard(), kBillboard, "dynamic"},
                             {"lamppost1", MakeBox({0, 0, 0}, {1, 1, 9}, "brickwall"), kLamp, "dynamic"},
                             {"screen", MakeScreen(), kScreen},
                             {"bank1", MakePlate(40, 40, "seabed"), kSandbank + Vec3{0, 0, 0.8f}, "seabed"},
                             {"hill", MakeHill(kHillLength), kHill},
                             {"path", MakePlate(4, 120, "sidewalk2"), kPath},
                             {"track", MakePlate(6, 165, "dirttrail1"), kTrack},
                             {"square", MakePlate(50, 40, "hoodlawn9"), kSquare}};
            extras.textures = {{"chainfence", 32, 0xFF909090, true},
                               {"sidewalk2", 8, 0xFFB0B0B0, false},
                               {"dirttrail1", 8, 0xFF806040, false},
                               {"hoodlawn9", 8, 0xFF909090, false},
                               {"concretewall", 8, 0xFF909090, false},
                               {"seabed", 8, 0xFFE0C898, false}};
            std::vector<Vec3> path;
            for (float y = 0.0f; y <= 120.0f; y += 20.0f)
            {
                path.push_back(kPath + Vec3{2, y, 0});
            }
            constexpr float kHeight = TinyGame::kHeight + kAbove;
            extras.ways.roads = {{{63, 10, 10}, {63, -40, kHeight}, {63, -90, kHeight}, {63, -140, kHeight}, {63, -160, kHeight}},
                                 {{kNowhere, 10, 10}, {kNowhere, 60, 10}, {kNowhere, 110, 10}, {kNowhere, 160, 10}}};
            extras.ways.footpaths = {path};
            return test::ReadScene(TinyGame(extras).Bake(2));
        }();
        return scene;
    }

    // How many triangles of a layer lie in a box around a thing.
    std::size_t CountNear(map::Detail detail, map::Layer layer, const Vec3& low, const Vec3& high)
    {
        const Vec3 from = TinyGame::kPlace + low;
        const Vec3 to = TinyGame::kPlace + high;
        std::size_t count = 0;
        for (const test::Tile& tile : Town().tiles)
        {
            for (const map::Part& part : tile.parts)
            {
                if (tile.header.detail != detail || part.layer != layer)
                {
                    continue;
                }
                for (std::uint32_t i = part.firstIndex; i < part.firstIndex + part.indexCount; i += 3)
                {
                    const bool isInside = std::ranges::all_of(std::array{0u, 1u, 2u}, [&](std::uint32_t j)
                    {
                        const map::Vertex& at = tile.vertices[part.firstVertex + tile.indices[i + j]];
                        return at.x >= from.x && at.x <= to.x && at.y >= from.y && at.y <= to.y && at.z >= from.z && at.z <= to.z;
                    });
                    count += isInside ? 1 : 0;
                }
            }
        }
        return count;
    }
}

TEST_CASE("only the view from nearby shows the small things of a town")
{
    using map::Detail;
    using map::Layer;
    const Vec3 edge{1, 1, 1};
    const auto count = [&edge](Detail detail, Layer layer, const Vec3& place, const Vec3& size)
    { return CountNear(detail, layer, place - edge, place + size + edge); };

    // A garden wall, and an advertisement with its post.
    const Vec3 wall{20, 1, 2};
    const Vec3 board{12, 1, 12};
    CHECK(count(Detail::Full, Layer::Details, kGardenWall, wall) == 10);
    CHECK(count(Detail::Full, Layer::Details, kBillboard, board) > 10);
    for (const Detail detail : {Detail::Full, Detail::Simple, Detail::Far})
    {
        CHECK(count(detail, Layer::Buildings, kGardenWall, wall) == 0);
        CHECK(count(detail, Layer::Buildings, kBillboard, board) == 0);
    }
    CHECK(count(Detail::Simple, Layer::Details, kBillboard, board) == 0);

    // Of a fence one sees the pattern, like that of the mast.
    CHECK(Town().patterns.size() == 2);
    REQUIRE(Town().bars.size() == 2);
    CHECK(Town().bars[0].header.isNearby == 0);
    CHECK(Town().bars[1].header.isNearby == 1);
    CHECK(Town().bars[1].header.low[0] == doctest::Approx(TinyGame::kPlace.x + kFence.x));

    // Nobody misses a lamp.
    CHECK(count(Detail::Full, Layer::Details, kLamp, {1, 1, 9}) == 0);
    CHECK(count(Detail::Full, Layer::Buildings, kLamp, {1, 1, 9}) == 0);
}

TEST_CASE("large walls and the posts under a roof can be seen from far away")
{
    using map::Detail;
    using map::Layer;
    const Vec3 edge{1, 1, 1};
    for (const Detail detail : {Detail::Full, Detail::Simple})
    {
        CHECK(CountNear(detail, Layer::Buildings, kQuay - edge, kQuay + Vec3{31, 2, 6}) >= 4);
        // The game has the screen twice, once for each side.
        CHECK(CountNear(detail, Layer::Buildings, kScreen - edge, kScreen + Vec3{11, 1, 11}) == 2);
    }
    // Without its posts the roof would hang in the air.
    for (const Vec3& post : {Vec3{0.5f, 0.5f, 0}, Vec3{11.1f, 0.5f, 0}, Vec3{0.5f, 11.1f, 0}, Vec3{11.1f, 11.1f, 0}})
    {
        CHECK(CountNear(Detail::Full, Layer::Buildings, kRoof + post - edge, kRoof + post + Vec3{1, 1, 4.2f}) >= 8);
    }
}

TEST_CASE("ways look like what they are made of")
{
    const auto top = [](map::Layer layer, const Vec3& place)
    { return TopOf(Town(), layer, TinyGame::kPlace.x + place.x, TinyGame::kPlace.y + place.y); };
    using map::Layer;

    // The strip of stone that people walk on in the park, and a track of earth that cars use.
    const std::optional<map::Vertex> path = top(Layer::Tracks, kPath + Vec3{2, 60, 0});
    REQUIRE(path);
    CHECK(path->color == PackColor(palette::kWalk));
    const std::optional<map::Vertex> track = top(Layer::Tracks, kTrack + Vec3{3, 60, 0});
    REQUIRE(track);
    CHECK(track->color == PackColor(palette::kDirtRoad));
    CHECK_FALSE(top(Layer::Roads, kTrack + Vec3{3, 60, 0}));

    // Where cars drive over grass there is no road, but the route knows the way.
    CHECK_FALSE(top(Layer::Roads, {kNowhere, 100, 0}));
    CHECK_FALSE(top(Layer::Tracks, {kNowhere, 100, 0}));
    REQUIRE(Town().roads.size() == 3);
    const auto drawn = std::ranges::count_if(Town().roads, [](const map::Road& road) { return (road.flags & map::kDrawn) != 0; });
    CHECK(drawn == 2);
}

namespace
{
    // Ways that lead away from the street of the tiny game, each of them at its own place on the street.
    constexpr float kAlley = -60.0f;  // of concrete, between curbs
    constexpr float kApron = 0.0f;    // over nothing but concrete
    constexpr float kBoards = 60.0f;  // over wooden boards
    constexpr float kYard = 110.0f;   // tarmac that ends at a yard
    constexpr float kFarm = -110.0f;  // of earth, and people use it too
    constexpr float kHouses = -30.0f; // two driveways, with a house between them
    constexpr float kAround = -90.0f; // the way to the second one

    const test::Scene& Outskirts()
    {
        static const test::Scene scene = []
        {
            constexpr float kSouth = -165.0f;
            Extras extras;
            const auto plate = [&](const char* name, const Vec3& corner, float width, float length, const char* texture)
            { extras.things.push_back({name, MakePlate(width, length, texture), corner}); };
            plate("alley", {kAlley - 3, kSouth, 10}, 6, -kSouth, "concrete1");
            plate("curb1", {kAlley - 5, kSouth, 10.1f}, 2, -kSouth, "sidewalk2");
            plate("curb2", {kAlley + 3, kSouth, 10.1f}, 2, -kSouth, "sidewalk2");
            plate("apron", {kApron - 20, kSouth, 10}, 40, -kSouth, "concrete1");
            plate("boards", {kBoards - 3, kSouth, 10}, 6, -kSouth, "cratetop128");
            plate("drive", {kYard - 5, -60, 10}, 10, 60, "vegasroad1_256");
            plate("yard", {kYard - 20, kSouth, 10}, 40, -60 - kSouth, "concrete1");
            plate("farmway", {kFarm - 4, kSouth, 10}, 8, -kSouth, "dirttrail1");
            plate("drives", {kHouses - 5, 20, 10}, 10, 150, "vegasroad1_256");
            plate("around1", {kAround - 5, 20, 10}, 10, 150, "vegasroad1_256");
            plate("around2", {kAround + 5, 150, 10}, kHouses - kAround - 10, 10, "vegasroad1_256");
            extras.things.push_back({"home", MakeBox({0, 0, 0}, {16, 34, 9}, "brickwall"), {kHouses - 8, 68, 10}});
            extras.textures = {{"concrete1", 8, 0xFFA0A0A0, false},
                               {"sidewalk2", 8, 0xFFB0B0B0, false},
                               {"cratetop128", 8, 0xFF806850, false},
                               {"dirttrail1", 8, 0xFF806040, false}};
            constexpr float kHeight = TinyGame::kHeight + kAbove;
            const auto road = [&](std::vector<Vec3> nodes) { extras.ways.roads.push_back(std::move(nodes)); };
            for (const float x : {kAlley, kApron, kBoards, kYard, kFarm})
            {
                road({{x, 10, 10}, {x, -40, kHeight}, {x, -90, kHeight}, {x, -130, kHeight}, {x, -160, kHeight}});
            }
            road({{kHouses, 10, 10}, {kHouses, 35, kHeight}, {kHouses, 62, kHeight}});
            road({{kHouses, 108, kHeight}, {kHouses, 130, kHeight}, {kHouses, 155, kHeight}, {kAround, 155, kHeight},
                  {kAround, 100, kHeight}, {kAround, 50, kHeight}, {kAround, 10, 10}});
            std::vector<Vec3> people;
            for (float y = -30.0f; y >= -150.0f; y -= 20.0f)
            {
                people.push_back({kFarm - 2, y, 10});
            }
            extras.ways.footpaths = {people};
            return test::ReadScene(TinyGame(extras).Bake(2));
        }();
        return scene;
    }
}

TEST_CASE("a road is only where one can see it")
{
    using map::Layer;
    const auto top = [](Layer layer, float x, float y)
    { return TopOf(Outskirts(), layer, TinyGame::kPlace.x + x, TinyGame::kPlace.y + y); };

    CHECK(top(Layer::Roads, kAlley, -100));
    CHECK_FALSE(top(Layer::Roads, kApron, -100));
    CHECK((top(Layer::Roads, kBoards, -100) || top(Layer::Tracks, kBoards, -100)));
    // The rest of the way over the yard is no road.
    CHECK(top(Layer::Roads, kYard, -45));
    CHECK_FALSE(top(Layer::Roads, kYard, -110));
    // The people of the farm walk on its road. A path of their own would be wider.
    CHECK(top(Layer::Tracks, kFarm, -100));
    CHECK_FALSE(top(Layer::Tracks, kFarm + 3.2f, -100));
    // Nobody drives through a house.
    CHECK(top(Layer::Roads, kHouses, 50));
    CHECK(top(Layer::Roads, kHouses, 125));
    CHECK_FALSE(top(Layer::Roads, kHouses, 85));
}

TEST_CASE("a road goes through a hill")
{
    using map::Detail;
    using map::Layer;
    const Vec3 end = kHill + Vec3{kHillLength, 20, 15};
    CHECK(CountNear(Detail::Full, Layer::Tunnels, kHill, end) > 10);
    const Vec3 middle = TinyGame::kPlace + kHill + Vec3{kHillLength / 2.0f, 10, 0};
    CHECK_FALSE(TopOf(Town(), Layer::Roads, middle.x, middle.y));
    // Both openings are dark.
    std::size_t dark = 0;
    for (const test::Tile& tile : Town().tiles)
    {
        dark += tile.header.detail != Detail::Full
                    ? 0
                    : std::ranges::count(tile.vertices, PackColor(palette::kTunnelTop), &map::Vertex::color);
    }
    CHECK(dark == 4);
}

TEST_CASE("the ground has the color that one sees")
{
    const auto ground = [](const Vec3& place)
    {
        return TopOf(Town(), map::Layer::Ground, TinyGame::kPlace.x + place.x, TinyGame::kPlace.y + place.y);
    };
    const auto color = [](Zone zone) { return PackColor(palette::kZones[static_cast<std::size_t>(zone)]); };

    // A pavement that is named after a lawn, but gray.
    const std::optional<map::Vertex> square = ground(kSquare + Vec3{25, 20, 0});
    REQUIRE(square);
    CHECK((square->color == color(Zone::City) || square->color == color(Zone::Lot)));
    const std::optional<map::Vertex> lawn = ground({-100, -100, 0});
    REQUIRE(lawn);
    CHECK(lawn->color == color(Zone::Green));

    // The bed of the sea comes out of the water.
    const std::optional<map::Vertex> bank = ground(kSandbank + Vec3{20, 20, 0});
    REQUIRE(bank);
    CHECK(bank->color == color(Zone::Sand));
}

TEST_CASE("a street over hills has no cracks")
{
    std::vector<Vec3> corners; // three for each triangle
    for (const test::Tile& tile : HollowAndHills().tiles)
    {
        for (const map::Part& part : tile.parts)
        {
            if (tile.header.detail == map::Detail::Full && part.layer == map::Layer::Roads)
            {
                for (std::uint32_t i = part.firstIndex; i < part.firstIndex + part.indexCount; ++i)
                {
                    const map::Vertex& corner = tile.vertices[part.firstVertex + tile.indices[i]];
                    corners.push_back({corner.x, corner.y, corner.z});
                }
            }
        }
    }
    REQUIRE(corners.size() > 60);
    // A corner in the middle of a side has to lie on that side, or there is a gap between the triangles.
    float widest = 0.0f;
    for (std::size_t i = 0; i < corners.size(); ++i)
    {
        const Vec3& a = corners[i];
        const Vec3& b = corners[i % 3 == 2 ? i - 2 : i + 1];
        const float length = std::hypot(b.x - a.x, b.y - a.y);
        for (const Vec3& corner : corners)
        {
            const float along = ((corner.x - a.x) * (b.x - a.x) + (corner.y - a.y) * (b.y - a.y)) / length;
            const float aside = ((corner.x - a.x) * (b.y - a.y) - (corner.y - a.y) * (b.x - a.x)) / length;
            if (std::fabs(aside) < 0.002f && along > 0.01f && along < length - 0.01f)
            {
                widest = std::max(widest, std::fabs(corner.z - std::lerp(a.z, b.z, along / length)));
            }
        }
    }
    CHECK(widest < 0.01f);
}

TEST_CASE("the streets that the game does not know are complete")
{
    CHECK(ExtraRoads().size() > 50);
    for (const ExtraRoad& road : ExtraRoads())
    {
        CHECK(road.points.size() >= 2);
        CHECK(road.width >= 3.0f);
        CHECK(road.width <= 20.0f);
        for (std::size_t i = 1; i < road.points.size(); ++i)
        {
            const float step = std::hypot(road.points[i].x - road.points[i - 1].x, road.points[i].y - road.points[i - 1].y);
            CHECK(step > 0.5f);
            CHECK(step < 250.0f);
        }
    }
}

TEST_CASE("the map has to be made again when a file of the game changes")
{
    const TinyGame game;
    const std::uint64_t source = SourceOf(game.Folder().Path());
    CHECK(source == SourceOf(game.Folder().Path()));
    game.Folder().Write("data/maps/tiny.ipl", "inst\nend\n");
    CHECK(source != SourceOf(game.Folder().Path()));
}

TEST_CASE("a game without its files gives a reason and no map")
{
    const test::Folder folder;
    const bake::Workers workers(2);
    bake::Progress progress;
    std::ostringstream file;
    CHECK_THROWS_AS(BakeMap(folder.Path(), workers, progress, file), files::FileError);
}

TEST_CASE("baking stops when somebody asks for it")
{
    const TinyGame game;
    const std::atomic<bool> stop = true;
    const bake::Workers workers(2, &stop);
    bake::Progress progress;
    std::ostringstream file;
    CHECK_THROWS_AS(BakeMap(game.Folder().Path(), workers, progress, file), bake::Stopped);
}
