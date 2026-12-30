#include "core/files/Paths.h"

#include <algorithm>
#include <array>
#include <limits>
#include <optional>
#include <cmath>
#include <cstddef>
#include <format>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>

#include "core/Log.h"
#include "core/files/TextTable.h"

namespace parallax::files
{
    namespace
    {
        // The structures of a file with paths, as the game stores them.
        struct Header
        {
            std::uint32_t nodeCount;
            std::uint32_t roadNodeCount; // they come first, the footpaths follow
            std::uint32_t footNodeCount;
            std::uint32_t laneCount;
            std::uint32_t linkCount;
        };

        struct StoredNode
        {
            std::uint32_t unused[2];
            std::int16_t position[3]; // eighths of a meter
            std::int16_t cost;
            std::uint16_t firstLink;
            std::uint16_t square;
            std::uint16_t index;
            std::uint8_t width;
            std::uint8_t group;
            std::uint32_t flags;
        };

        // How the lanes lie between two nodes.
        struct StoredLanes
        {
            std::int16_t position[2];
            std::uint16_t square; // the node that it belongs to
            std::uint16_t index;
            std::int8_t direction[2];
            std::uint8_t flags[4];
        };

        struct StoredLink
        {
            std::uint16_t square;
            std::uint16_t index;
        };

        static_assert(sizeof(StoredNode) == 28 && sizeof(StoredLanes) == 14 && sizeof(StoredLink) == 4);

        constexpr std::uint32_t kLinkCount = 15;
        constexpr std::uint32_t kBoats = 1u << 7;
        constexpr std::uint32_t kHighway = 1u << 13;

        struct Square
        {
            std::vector<StoredNode> nodes;
            std::uint32_t roadNodeCount = 0;
            std::vector<StoredLanes> lanes;
            std::vector<StoredLink> links;
            std::vector<std::uint16_t> laneOfLink;
        };

        Square ReadSquare(Bytes data)
        {
            constexpr std::size_t kUnusedBytes = 768;
            ByteReader reader(data);
            const auto header = reader.Read<Header>();
            Square square;
            square.nodes = reader.ReadMany<StoredNode>(header.nodeCount);
            square.roadNodeCount = std::min(header.roadNodeCount, header.nodeCount);
            square.lanes = reader.ReadMany<StoredLanes>(header.laneCount);
            square.links = reader.ReadMany<StoredLink>(header.linkCount);
            reader.Skip(kUnusedBytes);
            square.laneOfLink = reader.ReadMany<std::uint16_t>(header.linkCount);
            return square;
        }

        Vec3 Position(const StoredNode& node)
        {
            constexpr float kUnit = 1.0f / 8.0f;
            return {node.position[0] * kUnit, node.position[1] * kUnit, node.position[2] * kUnit};
        }

        std::uint32_t Key(std::uint32_t square, std::uint32_t index)
        {
            return square << 16 | index;
        }

        std::vector<RoadLink> ReadFootLinks(const std::vector<Square>& squares,
                                            const std::unordered_map<std::uint32_t, std::uint32_t>& numbers)
        {
            std::set<std::pair<std::uint32_t, std::uint32_t>> pairs;
            for (std::uint32_t s = 0; s < squares.size(); ++s)
            {
                const Square& square = squares[s];
                for (std::uint32_t i = square.roadNodeCount; i < square.nodes.size(); ++i)
                {
                    const StoredNode& node = square.nodes[i];
                    const std::uint32_t from = numbers.at(Key(s, i));
                    const std::size_t end = node.firstLink + (node.flags & kLinkCount);
                    for (std::size_t j = node.firstLink; j < std::min(end, square.links.size()); ++j)
                    {
                        const auto to = numbers.find(Key(square.links[j].square, square.links[j].index));
                        if (to != numbers.end() && to->second != from)
                        {
                            pairs.insert(std::minmax(from, to->second));
                        }
                    }
                }
            }
            std::vector<RoadLink> links;
            for (const auto& [first, second] : pairs)
            {
                links.push_back({.first = first, .second = second, .lanes = 1, .twoWay = true, .forth = 1, .back = 1});
            }
            return links;
        }

        // In two places of the game a node lies on the hill or the roof above its road. No road is as steep as the ones that
        // lead there, so the node gets the height of its neighbors.
        void MendHeights(RoadNetwork& network)
        {
            constexpr float kSteepest = 2.5f;
            constexpr float kHighest = 10.0f; // meters
            struct Around
            {
                float heights = 0.0f;
                int count = 0;
                bool isSteep = true; // all of its roads
            };
            std::vector<Around> around(network.nodes.size());
            for (const RoadLink& link : network.links)
            {
                const Vec3& first = network.nodes[link.first].position;
                const Vec3& second = network.nodes[link.second].position;
                const float climb = std::fabs(first.z - second.z);
                const bool isSteep = climb > kHighest && climb > kSteepest * FlatDistance(first, second);
                for (const auto& [node, other] : {std::pair(link.first, second.z), std::pair(link.second, first.z)})
                {
                    around[node].heights += other;
                    ++around[node].count;
                    around[node].isSteep = around[node].isSteep && isSteep;
                }
            }
            for (std::size_t i = 0; i < around.size(); ++i)
            {
                if (around[i].count > 0 && around[i].isSteep)
                {
                    network.nodes[i].position.z = around[i].heights / static_cast<float>(around[i].count);
                }
            }
        }
    }

    RoadNetwork ReadRoadNetwork(const std::vector<std::vector<std::byte>>& files)
    {
        std::vector<Square> squares(files.size());
        for (std::size_t i = 0; i < files.size(); ++i)
        {
            if (files[i].empty())
            {
                continue;
            }
            try
            {
                squares[i] = ReadSquare(files[i]);
            }
            catch (const FileError& error)
            {
                log::Warning("Map: the roads of square {} are left out: {}", i, error.what());
            }
        }

        RoadNetwork network;
        // The numbers of the nodes for cars, and those for people.
        std::unordered_map<std::uint32_t, std::uint32_t> numbers;
        std::unordered_map<std::uint32_t, std::uint32_t> footNumbers;
        for (std::uint32_t s = 0; s < squares.size(); ++s)
        {
            const Square& square = squares[s];
            for (std::uint32_t i = 0; i < square.nodes.size(); ++i)
            {
                const StoredNode& node = square.nodes[i];
                if (i >= square.roadNodeCount)
                {
                    footNumbers[Key(s, i)] = static_cast<std::uint32_t>(network.footNodes.size());
                    network.footNodes.push_back({Position(node)});
                }
                else if ((node.flags & kBoats) == 0)
                {
                    numbers[Key(s, i)] = static_cast<std::uint32_t>(network.nodes.size());
                    network.nodes.push_back({Position(node), (node.flags & kHighway) != 0});
                }
            }
        }

        std::map<std::pair<std::uint32_t, std::uint32_t>, RoadLink> links;
        for (std::uint32_t s = 0; s < squares.size(); ++s)
        {
            const Square& square = squares[s];
            for (std::uint32_t i = 0; i < square.roadNodeCount; ++i)
            {
                const auto from = numbers.find(Key(s, i));
                if (from == numbers.end())
                {
                    continue;
                }
                const StoredNode& node = square.nodes[i];
                const std::size_t end = std::min<std::size_t>(node.firstLink + (node.flags & kLinkCount), square.links.size());
                for (std::size_t j = node.firstLink; j < end; ++j)
                {
                    const StoredLink& other = square.links[j];
                    const auto to = numbers.find(Key(other.square, other.index));
                    if (to == numbers.end() || to->second == from->second)
                    {
                        continue;
                    }
                    // Lanes towards the node that they belong to, and away from it. One each way if the game says nothing.
                    int forth = 1;
                    int back = 1;
                    const std::uint32_t laneSquare = square.laneOfLink[j] >> 10;
                    const std::uint32_t lane = square.laneOfLink[j] & 1023;
                    if (laneSquare < squares.size() && lane < squares[laneSquare].lanes.size())
                    {
                        const StoredLanes& lanes = squares[laneSquare].lanes[lane];
                        forth = lanes.flags[1] & 7;
                        back = (lanes.flags[1] >> 3) & 7;
                        if (lanes.square != other.square || lanes.index != other.index)
                        {
                            std::swap(forth, back);
                        }
                    }
                    if (from->second > to->second)
                    {
                        std::swap(forth, back);
                    }
                    const auto key = std::minmax(from->second, to->second);
                    RoadLink& link = links[{key.first, key.second}];
                    link.first = key.first;
                    link.second = key.second;
                    link.lanes = std::max(link.lanes, forth + back);
                    link.twoWay = forth > 0 && back > 0;
                    link.forth = std::max(link.forth, forth);
                    link.back = std::max(link.back, back);
                }
            }
        }
        for (const auto& [key, link] : links)
        {
            network.links.push_back(link);
        }
        network.footLinks = ReadFootLinks(squares, footNumbers);
        MendHeights(network);
        return network;
    }

    RoadNetwork ReadRoadNetwork(const Archives& archives)
    {
        std::vector<std::vector<std::byte>> squares(kPathSquares);
        for (int i = 0; i < kPathSquares; ++i)
        {
            const std::string name = std::format("nodes{}.dat", i);
            try
            {
                squares[i] = archives.Read(name);
            }
            catch (const FileError& error)
            {
                log::Warning("Map: some roads are missing. {}", error.what());
            }
        }
        return ReadRoadNetwork(squares);
    }

    std::vector<Vec3> ReadTrack(std::string_view text)
    {
        std::vector<Vec3> points;
        std::vector<std::string_view> fields;
        ForEachLine(text, [&](std::string_view line)
        {
            SplitFields(line, fields);
            if (fields.size() < 3)
            {
                return; // the first line, the number of points
            }
            const Row row(fields);
            points.push_back({row.Number(0), row.Number(1), row.Number(2)});
        });
        return points;
    }

    std::vector<std::vector<Vec3>> ReadTracks(const std::filesystem::path& game)
    {
        std::vector<std::vector<Vec3>> tracks;
        for (const std::string_view name : {"tracks.dat", "tracks2.dat", "tracks3.dat", "tracks4.dat"})
        {
            try
            {
                tracks.push_back(ReadTrack(ReadText(game / "data/paths" / name)));
            }
            catch (const FileError& error)
            {
                log::Warning("Map: a railway is left out. {}", error.what());
                tracks.emplace_back();
            }
        }
        return tracks;
    }

    std::vector<WaterShape> ReadWater(std::string_view text)
    {
        constexpr std::size_t kFieldsPerCorner = 7; // where it is, then how the water flows and how high its waves are
        constexpr int kVisible = 1;
        std::vector<WaterShape> shapes;
        std::vector<std::string_view> fields;
        ForEachLine(text, [&](std::string_view line)
        {
            SplitFields(line, fields);
            const std::size_t corners = fields.size() / kFieldsPerCorner;
            if (corners < 3 || corners > 4)
            {
                return;
            }
            const Row row(fields);
            const bool hasFlags = fields.size() % kFieldsPerCorner != 0;
            if (hasFlags && (row.Integer(fields.size() - 1) & kVisible) == 0)
            {
                return;
            }
            WaterShape shape;
            for (std::size_t i = 0; i < corners; ++i)
            {
                const std::size_t first = i * kFieldsPerCorner;
                shape.corners.push_back({row.Number(first), row.Number(first + 1), row.Number(first + 2)});
            }
            shapes.push_back(std::move(shape));
        });
        return shapes;
    }
    std::vector<WaterShape> ReadLegacyWater(std::string_view text)
    {
        std::vector<WaterShape> shapes;
        std::vector<std::string_view> fields;
        ForEachLine(text, [&](std::string_view line)
        {
            line = line.substr(0, line.find(';'));
            SplitFields(line, fields);
            if (fields.size() != 5) return;
            const Row row(fields);
            const float z = row.Number(0), x1 = row.Number(1), y1 = row.Number(2);
            const float x2 = row.Number(3), y2 = row.Number(4);
            if (x1 < x2 && y1 < y2)
                shapes.push_back({{{x1,y1,z},{x2,y1,z},{x1,y2,z},{x2,y2,z}}});
        });
        return shapes;
    }

    float LegacyOceanHeight(const std::vector<WaterShape>& shapes)
    {
        float ocean = 0.0f;
        float largest = 0.0f;
        for (const auto& shape : shapes)
        {
            if (shape.corners.size() != 4) continue;
            const auto& a = shape.corners[0];
            const auto& d = shape.corners[3];
            const float area = std::fabs((d.x - a.x) * (d.y - a.y));
            if (area > largest && std::isfinite(area) && std::isfinite(a.z))
            {
                largest = area;
                ocean = a.z;
            }
        }
        return ocean;
    }
    namespace
    {
        struct LegacyPoint
        {
            int type = 0, next = -1, lanes = 0;
            Vec3 local;
        };

        struct LegacyGroup
        {
            int model = -1; // III: attached to an IPL object; VC: absolute positions
            bool car = false;
            std::array<LegacyPoint, 12> points{};
        };

        // Each group is exactly twelve rows; null entries still occupy a slot.
        // A malformed group is discarded as a unit, never partially interpreted.
        std::vector<LegacyGroup> ReadLegacyGroups(std::string_view text, GameLayout layout)
        {
            std::vector<LegacyGroup> groups;
            LegacyGroup group;
            bool active = false, valid = false;
            int count = 12;
            std::vector<std::string_view> fields;
            ForEachLine(text, [&](std::string_view line)
            {
                SplitFields(line.substr(0, line.find(';')), fields);
                if (fields.empty()) return;
                const auto name = Lower(fields[0]);
                if (fields.size() == 1)
                {
                    active = name == "path";
                    count = 12;
                    return;
                }
                if (!active) return;
                const Row row(fields);
                const bool iii = layout == GameLayout::LibertyCity;
                const bool header = iii ? (fields.size() == 3 && (name == "car" || name == "ped"))
                                        : (fields.size() == 2 && fields[1] == "-1");
                if (header)
                {
                    group = {};
                    valid = false;
                    count = 0;
                    try
                    {
                        group.car = iii ? name == "car" : row.Integer(0) == 1;
                        group.model = iii ? row.Integer(1) : -1;
                        valid = true;
                    }
                    catch (const FileError&) {}
                    return;
                }
                if (count >= 12) return;
                try
                {
                    auto& p = group.points[count];
                    p.type = row.Integer(0);
                    p.next = row.Integer(1);
                    p.local = Vec3{row.Number(3), row.Number(4), row.Number(5)} * (1.0f / 16.0f);
                    p.lanes = std::clamp(row.Integer(7), 0, 7) + std::clamp(row.Integer(8), 0, 7);
                    if (p.type < 0 || p.type > 2 || p.next < -1 || p.next >= 12 ||
                        !std::isfinite(p.local.x) || !std::isfinite(p.local.y) || !std::isfinite(p.local.z))
                        valid = false;
                }
                catch (const FileError&) { valid = false; }
                if (++count == 12 && valid && group.car) groups.push_back(group);
            });
            return groups;
        }

        // Same inverse quaternion and scale as the map geometry baker.
        Vec3 LegacyWorldPoint(const Vec3& p, const Placement& place)
        {
            const Vec3 q{-place.rotation.x, -place.rotation.y, -place.rotation.z};
            const float w = place.rotation.w;
            const float norm = Dot(q, q) + w*w;
            const Vec3 v{p.x*place.scale.x, p.y*place.scale.y, p.z*place.scale.z};
            if (!(norm > 1e-8f) || !std::isfinite(norm)) return place.position + v;
            const Vec3 t = Cross(q, v) * (2.0f / norm);
            return place.position + v + t*w + Cross(q, t);
        }

        class LegacyNetwork
        {
        public:
            void Add(const LegacyGroup& group, const Placement* place)
            {
                ++group_;
                constexpr auto missing = std::numeric_limits<std::uint32_t>::max();
                std::array<std::uint32_t, 12> ids;
                ids.fill(missing);
                std::array<bool, 12> used{};
                int lanes = 2;
                for (std::size_t i = 0; i < group.points.size(); ++i)
                {
                    const auto& p = group.points[i];
                    if (p.type == 0) continue;
                    if (p.type == 1 && p.lanes > 0) lanes = std::max(lanes, p.lanes);
                    if (p.next >= 0 && static_cast<std::size_t>(p.next) != i &&
                        group.points[p.next].type != 0)
                        used[i] = used[p.next] = true;
                }
                for (std::size_t i = 0; i < group.points.size(); ++i)
                {
                    const auto& p = group.points[i];
                    if (!used[i]) continue;
                    const Vec3 at = place ? LegacyWorldPoint(p.local, *place) : p.local;
                    if (!std::isfinite(at.x) || !std::isfinite(at.y) || !std::isfinite(at.z) ||
                        std::fabs(at.x) > 3070.0f || std::fabs(at.y) > 3070.0f ||
                        at.z < -100.0f || at.z > 600.0f) continue;
                    ids[i] = Node(at, p.type == 1);
                }
                for (std::size_t i = 0; i < group.points.size(); ++i)
                {
                    const auto n = group.points[i].next;
                    if (n < 0 || ids[i] == missing || ids[n] == missing || ids[i] == ids[n]) continue;
                    const auto ends = std::minmax(ids[i], ids[n]);
                    auto& link = links_[{ends.first, ends.second}];
                    // Direction conventions differ by piece. This preview treats
                    // legacy links as bidirectional rather than guessing lane direction.
                    link = {ends.first, ends.second, std::max(link.lanes, lanes), true, 1, 1};
                }
            }

            RoadNetwork Take()
            {
                for (const auto& [ends, link] : links_) network_.links.push_back(link);
                return std::move(network_);
            }

        private:
            struct Endpoint { std::uint32_t node, group; };
            using Cell = std::pair<int, int>;

            std::uint32_t Node(Vec3 at, bool external)
            {
                const Cell cell{static_cast<int>(std::floor(at.x)), static_cast<int>(std::floor(at.y))};
                if (external)
                {
                    std::optional<std::uint32_t> best;
                    float nearest = 3.0f;
                    for (int x = cell.first - 1; x <= cell.first + 1; ++x)
                    for (int y = cell.second - 1; y <= cell.second + 1; ++y)
                    {
                        const auto found = ends_.find({x,y});
                        if (found == ends_.end()) continue;
                        for (const auto& end : found->second)
                        {
                            if (end.group == group_) continue;
                            const auto& p = network_.nodes[end.node].position;
                            // Only external endpoints can connect pieces. The Z
                            // check keeps overlapping bridges/tunnels separate.
                            if (std::fabs(at.x-p.x) > 1.0f || std::fabs(at.y-p.y) > 1.0f ||
                                std::fabs(at.z-p.z) > 2.0f) continue;
                            const float distance = Length(at-p);
                            if (distance < nearest) { nearest = distance; best = end.node; }
                        }
                    }
                    if (best) return *best;
                }
                const auto id = static_cast<std::uint32_t>(network_.nodes.size());
                network_.nodes.push_back({at,false});
                if (external) ends_[cell].push_back({id,group_});
                return id;
            }

            RoadNetwork network_;
            std::map<Cell, std::vector<Endpoint>> ends_;
            std::map<std::pair<std::uint32_t,std::uint32_t>, RoadLink> links_;
            std::uint32_t group_ = 0;
        };
    }

    RoadNetwork ReadLegacyRoadNetwork(const LevelSource& source, const Level& level)
    {
        const auto layout = source.layout;
        if (layout == GameLayout::SanAndreas) return {};
        auto paths = LevelFiles(source);
        const bool iii = layout == GameLayout::LibertyCity;
        if (!iii) paths.push_back(source.root / "data/maps/paths.ipl");
        std::set<std::filesystem::path> read;
        std::vector<LegacyGroup> groups;
        for (const auto& path : paths)
        {
            if (Lower(path.extension().string()) != (iii ? ".ide" : ".ipl") ||
                !read.insert(path.lexically_normal()).second) continue;
            try
            {
                auto fileGroups = ReadLegacyGroups(ReadText(path), layout);
                groups.insert(groups.end(), fileGroups.begin(), fileGroups.end());
            }
            catch (const FileError& error)
            {
                log::Warning("SALF: road file left out: {}", error.what());
            }
        }
        LegacyNetwork network;
        if (iii)
        {
            std::unordered_map<int, std::vector<const LegacyGroup*>> models;
            for (const auto& group : groups) models[group.model].push_back(&group);
            const auto placements = OutdoorPlacements(level, 12, {});
            for (const auto& place : placements)
            {
                if (const auto found = models.find(place.object); found != models.end())
                    for (const auto* group : found->second) network.Add(*group, &place);
            }
        }
        else for (const auto& group : groups) network.Add(group, nullptr);
        log::Info("SALF: read {} legacy car path groups", groups.size());
        return network.Take();
    }

}
