#include "games/sa/bake/Baker.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <ios>
#include <numeric>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "core/Log.h"
#include "core/bake/SceneBuilder.h"
#include "core/bake/SceneWriter.h"
#include "core/files/Level.h"
#include "core/files/Paths.h"
#include "core/files/TextTable.h"
#include "core/map/SceneFormat.h"
#include "games/sa/bake/Bars.h"
#include "games/sa/bake/Buildings.h"
#include "games/sa/bake/Ground.h"
#include "games/sa/bake/HeightGrids.h"
#include "games/sa/bake/Land.h"
#include "games/sa/bake/Light.h"
#include "games/sa/bake/Palette.h"
#include "games/sa/bake/Parts.h"
#include "games/sa/bake/RoadGraph.h"
#include "games/sa/bake/RoadLayers.h"
#include "games/sa/bake/RoadLines.h"
#include "games/sa/bake/RoadShapes.h"
#include "games/sa/bake/Sea.h"
#include "games/sa/bake/TunnelMouths.h"
#include "games/sa/bake/Visibility.h"
#include "games/sa/bake/World.h"
#include "games/sa/bake/Zones.h"

namespace parallax::sa::baker
{
    namespace
    {
        // Goes up whenever the same game files give another map.
        constexpr std::uint64_t kBakerVersion = 3;

        // Tells the log how long every step took.
        class Steps
        {
        public:
            Steps(const Workers& workers, bake::Progress& progress) : workers_(workers), progress_(progress)
            {
            }

            // The share of the whole time doesn't have to be exact.
            void Begin(std::string_view name, float share)
            {
                End();
                workers_.ThrowIfStopped();
                progress_.Begin(share);
                name_ = name;
                start_ = Clock::now();
            }

            void End()
            {
                if (!name_.empty())
                {
                    const auto time = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start_);
                    log::Info("Map: {} took {} ms", name_, time.count());
                }
                name_ = {};
            }

        private:
            using Clock = std::chrono::steady_clock;

            const Workers& workers_;
            bake::Progress& progress_;
            std::string_view name_;
            Clock::time_point start_;
        };

        // The usual way to make one number from many: FNV-1a.
        class Hash
        {
        public:
            void Add(std::uint64_t value)
            {
                for (int i = 0; i < 8; ++i)
                {
                    hash_ = (hash_ ^ (value >> (8 * i) & 0xFF)) * 0x100000001B3ull;
                }
            }

            std::uint64_t Get() const
            {
                return hash_;
            }

        private:
            std::uint64_t hash_ = 0xCBF29CE484222325ull;
        };

        // The scene has to fit into a 32-bit game, and the video card draws all of its coarsest detail at once. San Andreas
        // stays well below these limits, but the player may have changed the files of the game.
        void CheckSize(const bake::SceneBuilder& scene, std::uint64_t bytes)
        {
            constexpr std::uint64_t kMostBytes = 160'000'000;
            constexpr std::array<std::size_t, map::kDetailCount> kMostTriangles{2'400'000, 1'200'000, 500'000};
            std::array<std::size_t, map::kDetailCount> triangles{};
            bool isTooLarge = bytes > kMostBytes;
            const auto counts = scene.CountTriangles();
            for (std::size_t i = 0; i < triangles.size(); ++i)
            {
                triangles[i] = std::accumulate(counts[i].begin(), counts[i].end(), std::size_t{0});
                isTooLarge |= triangles[i] > kMostTriangles[i];
            }
            log::Info("Map: {} MB in {} tiles, with {} triangles from nearby, {} from above and {} for the whole state",
                      bytes / 1'000'000, scene.TileCount(), triangles[0], triangles[1], triangles[2]);
            if (isTooLarge)
            {
                log::Warning("Map: that is more than the map was made for, so it may be slow");
            }
        }
    }

    std::uint64_t SourceOf(const std::filesystem::path& game)
    {
        return SourceOf(files::LevelSource{game});
    }

    std::uint64_t SourceOf(const files::LevelSource& source)
    {
        Hash hash;
        hash.Add(kBakerVersion);
        if (source.layout != files::GameLayout::SanAndreas)
        {
            hash.Add(0x53414c460002ull);
            hash.Add(static_cast<unsigned>(source.layout));
            for (const auto ch : source.root.native()) hash.Add(static_cast<std::uint64_t>(ch));
        }
        for (const std::filesystem::path& file : files::LevelFiles(source))
        {
            std::error_code error;
            const std::uintmax_t size = std::filesystem::file_size(file, error);
            const std::filesystem::file_time_type time = std::filesystem::last_write_time(file, error);
            hash.Add(error ? 0 : size);
            hash.Add(error ? 0 : static_cast<std::uint64_t>(time.time_since_epoch().count()));
        }
        return hash.Get();
    }

    void BakeMap(const std::filesystem::path& game, const bake::Workers& workers, bake::Progress& progress,
                 std::ostream& file)
    {
        BakeMap(files::LevelSource{game}, workers, progress, file);
    }

    void BakeMap(const files::LevelSource& source, const bake::Workers& workers, bake::Progress& progress,
                 std::ostream& file)
    {
        const auto& game = source.root;
        const bool guest = source.layout != files::GameLayout::SanAndreas;
        // Everything is dropped as soon as nobody needs it: the game has little memory to spare.
        Steps steps(workers, progress);
        steps.Begin("reading the game", 0.03f);
        files::Archives archives;
        files::AddArchives(archives, source);
        files::Level level = files::ReadLevel(source, archives);
        World world = LoadWorld(level, archives, workers);
        files::RoadNetwork network = guest ? files::ReadLegacyRoadNetwork(source, level) : files::ReadRoadNetwork(archives);
        if (guest && network.links.empty())
        {
            // Some SALF installs contain converted path data in their own archive.
            // Never look at the host San Andreas archive for a guest campaign.
            for (int i = 0; i < files::kPathSquares; ++i)
            {
                if (archives.Has("nodes" + std::to_string(i) + ".dat"))
                {
                    network = files::ReadRoadNetwork(archives);
                    log::Info("SALF: trying converted guest path nodes");
                    break;
                }
            }
        }
        if (guest) log::Info("SALF: guest road network: {} nodes, {} links", network.nodes.size(), network.links.size());
        const std::vector<std::vector<Vec3>> tracks = guest ? std::vector<std::vector<Vec3>>{} : files::ReadTracks(game);
        const auto waterText = files::ReadText(game / "data" / "water.dat");
        const auto waterShapes = guest ? files::ReadLegacyWater(waterText) : files::ReadWater(waterText);
        const float ocean = guest ? files::LegacyOceanHeight(waterShapes) : 0.0f;
        const WaterMap water(waterShapes);
        if (guest) log::Info("SALF: {} legacy water rectangles, ocean height {}", waterShapes.size(), ocean);

        steps.Begin("the ground", 0.11f);
        Ground ground = FindGround(world, network, tracks, water, workers, guest, ocean);

        steps.Begin("houses and bridges", 0.02f);
        Parts parts = FindParts(world, ground, workers);

        steps.Begin("what is visible", 0.34f);
        std::vector<std::uint8_t> visible = FindVisibleFaces(world, parts, workers);

        steps.Begin("roads", 0.16f);
        bake::SceneBuilder scene;
        bake::SceneExtras extras;
        RoadLines roads;
        RoadShapes roadShapes;
        std::vector<TunnelMouth> mouths;
        {
            const SurfaceFinder surfaces = MakeGroundFinder(world, parts);
            roads = FindRoadLines(world, ground, parts, visible, surfaces, network, tracks, workers, !guest);
            roadShapes = MakeRoadShapes(roads.lines, surfaces, workers, !guest);
            mouths = FindTunnelMouths(world, parts, roads.lines, workers);
            // Guest road data already contains tightly spaced points. Keep its topology and
            // coordinates authoritative; SA's fitted lines can snap to the wrong street.
            extras.roads = MakeRoadGraph(network, guest ? std::vector<RoadLine>{} : roads.lines);
        }
        extras.bars = MakeBars(world, ground, parts, level, archives, workers, scene);
        KeepVisibleFaces(visible, world, ground, parts);
        visible = std::vector<std::uint8_t>(); // {} would keep the memory

        steps.Begin("buildings", 0.05f);
        std::vector<std::uint8_t> plates = FindPlates(world, ground, parts);
        AddTunnelMouths(mouths, scene);
        AddBuildings(world, ground, parts, plates, level.entrances, workers, scene);

        steps.Begin("zones", 0.09f);
        {
            ZoneMap zones(world, ground, parts, roadShapes.mask, FindTreeCover(level, archives, workers), workers);
            level = {};
            archives = {};
            ground.cover = {};

            steps.Begin("the sea", 0.01f);
            AddSea(ground, water, zones, workers, scene, guest, ocean);

            steps.Begin("the land", 0.10f);
            LandHeights heights = AddLand(world, ground, parts, plates, water, zones, workers, scene);

            steps.Begin("the light", 0.08f);
            zones.ForgetLabels();
            LightMaps light = MakeLight(world, ground, parts, plates, roadShapes, heights, water, zones, workers.AtMost(4));
            heights = {};
            world = {};
            parts = {};
            AddRoads(roads, roadShapes, mouths, ground, light.surface, zones, workers, scene);
            extras.light = std::move(light.light);
            extras.obstacles = MakeObstacles(light.tops);
        }

        steps.Begin("writing the file", 0.01f);
        extras.waterColor = PackColor(palette::kAbyss);
        extras.gridCell = kCameraCell;
        extras.ground = MakeCalmGround(ground);
        extras.surfaceCell = kSurfaceCell;
        extras.surface = MakeSurface(ground, water, workers);
        extras.source = SourceOf(source);
        bake::WriteScene(file, scene, extras);
        const std::streamoff end = file.tellp();
        if (!file.flush() || end < 0)
        {
            throw files::FileError("the scene file can't be written");
        }
        steps.End();
        CheckSize(scene, static_cast<std::uint64_t>(end));
    }
}
