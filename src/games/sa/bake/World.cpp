#include "games/sa/bake/World.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <set>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <utility>

#include "core/Log.h"
#include "core/bake/Pattern.h"
#include "core/files/Textures.h"

namespace parallax::sa::baker
{
    namespace
    {
        // Definition files with things that the map leaves out, such as plants and road blocks.
        constexpr std::string_view kLeftOut[] = {"vegepart", "procobj", "barriers", "levelxre", "veh_mods"};
        constexpr int kHour = 12;
        constexpr std::string_view kSeabed = "seabed"; // the group with the bottom of the sea

        // Fences that break when a car drives into them.
        bool IsBreakableFence(std::string_view model)
        {
            static const bake::Pattern fence(R"(^dyn_(mesh|f_))");
            return fence.IsIn(model);
        }

        // Things that the map can do without, one by one.
        bool IsLeftOut(const files::ObjectDefinition& object)
        {
            // The game shows these far away, in place of the real ones.
            if (object.model.contains("lod"))
            {
                return true;
            }
            // Of the lamps, boxes and other small things, only a few are large enough for the map.
            static const bake::Pattern large(R"(crane_|^dyn_(garrage|outhouse|porch)|^(big)?billb(d\d|rd)$)");
            const bool isSmall = object.group == "dynamic" || object.group == "dynamic2";
            return isSmall && !large.IsIn(object.model) && !IsBreakableFence(object.model);
        }

        // The numbers of things in the order in which a disk reads them the fastest.
        template <typename T, typename Name>
        std::vector<std::size_t> InDiskOrder(const std::vector<T>& things, const files::Archives& archives, Name&& name)
        {
            std::vector<std::pair<std::uint64_t, std::size_t>> places;
            for (std::size_t i = 0; i < things.size(); ++i)
            {
                places.emplace_back(archives.Place(name(things[i])), i);
            }
            std::ranges::sort(places);
            std::vector<std::size_t> order;
            for (const auto& [place, i] : places)
            {
                order.push_back(i);
            }
            return order;
        }

        // Reads files in parallel and leaves out the damaged ones. Calls read(i) for every thing.
        template <typename T, typename Name, typename Read>
        void ReadAll(const std::vector<T>& things, const files::Archives& archives, const Workers& workers,
                     std::string_view what, Name&& name, Read&& read)
        {
            const std::vector<std::size_t> order = InDiskOrder(things, archives, name);
            std::atomic<int> missing = 0;
            workers.ForEach(order.size(), [&](std::size_t i)
            {
                const std::string file = name(things[order[i]]);
                try
                {
                    read(order[i], archives.Read(file));
                }
                catch (const files::FileError& error)
                {
                    constexpr int kMostWarnings = 10;
                    if (++missing <= kMostWarnings)
                    {
                        log::Warning("Map: {} is left out: {}", file, error.what());
                    }
                }
            });
            log::Info("Map: read {} {}, {} missing", things.size(), what, missing.load());
        }

        using Summaries = std::unordered_map<std::string, files::TextureSummary>; // by the name of the texture

        // The colors of a texture, from the dictionary of the model or from the ones that it borrows from.
        const files::TextureSummary* FindTexture(const std::unordered_map<std::string, Summaries>& dictionaries,
                                                 const files::Level& level, std::string dictionary, const std::string& name)
        {
            constexpr int kMostParents = 8;
            for (int i = 0; i < kMostParents; ++i)
            {
                if (const auto found = dictionaries.find(dictionary); found != dictionaries.end())
                {
                    if (const auto texture = found->second.find(name); texture != found->second.end())
                    {
                        return &texture->second;
                    }
                }
                const auto parent = level.textureParents.find(dictionary);
                if (parent == level.textureParents.end())
                {
                    break;
                }
                dictionary = parent->second;
            }
            return nullptr;
        }

        // Many pavements are named after the lawn beside them, but grass and soil always have a color.
        bool IsColorless(const files::TextureSummary& texture)
        {
            const float brightness = (texture.red + texture.green + texture.blue) / 3.0f + 1.0f;
            const float greener = (texture.green - (texture.red + texture.blue) / 2.0f) / brightness;
            const float redder = (texture.red - texture.blue) / brightness;
            return std::fabs(greener) < 0.045f && redder < 0.065f;
        }

        // The bed of the sea reaches up to the beaches, and only that part of it can be seen.
        void LeaveOutDeepFaces(files::Model& model, const Place& place)
        {
            constexpr float kDeep = -1.0f;
            std::erase_if(model.triangles, [&](const files::ModelTriangle& triangle)
            {
                return std::ranges::all_of(triangle.corners,
                                           [&](std::uint32_t corner) { return place(model.corners[corner]).z < kDeep; });
            });
        }

        // A breakable fence consists of hundreds of splinters. Together they are one flat sheet, with the texture that covers
        // most of it.
        files::Model MakeSheet(const files::Model& model)
        {
            const auto areaOf = [&](const files::ModelTriangle& triangle)
            {
                const auto& [a, b, c] = triangle.corners;
                return Length(Cross(model.corners[b] - model.corners[a], model.corners[c] - model.corners[a]));
            };
            std::vector<float> areas(model.materials.size());
            for (const files::ModelTriangle& triangle : model.triangles)
            {
                areas[triangle.material] += areaOf(triangle);
            }
            if (areas.empty())
            {
                return model;
            }
            const auto material = static_cast<std::uint32_t>(std::ranges::max_element(areas) - areas.begin());

            // The largest triangle tells how the texture lies on the whole sheet.
            constexpr float kFar = 1e9f;
            Vec3 low{kFar, kFar, kFar};
            Vec3 high{-kFar, -kFar, -kFar};
            const files::ModelTriangle* largest = nullptr;
            float most = 0.0f;
            for (const files::ModelTriangle& triangle : model.triangles)
            {
                if (triangle.material != material)
                {
                    continue;
                }
                for (const std::uint32_t corner : triangle.corners)
                {
                    const Vec3& at = model.corners[corner];
                    low = {std::min(low.x, at.x), std::min(low.y, at.y), std::min(low.z, at.z)};
                    high = {std::max(high.x, at.x), std::max(high.y, at.y), std::max(high.z, at.z)};
                }
                if (const float area = areaOf(triangle); area > most)
                {
                    most = area;
                    largest = &triangle;
                }
            }
            if (largest == nullptr)
            {
                return model;
            }
            const bool isAlongX = high.x - low.x > high.y - low.y;
            const auto along = [isAlongX](const Vec3& at) { return isAlongX ? at.x : at.y; };
            const auto& [a, b, c] = largest->corners;
            const Vec3 origin = model.corners[a];
            const Vec3 first = model.corners[b] - origin;
            const Vec3 second = model.corners[c] - origin;
            const float turn = along(first) * second.z - first.z * along(second);

            files::Model sheet;
            sheet.materials = {model.materials[material]};
            const Vec3 middle = (low + high) * 0.5f;
            constexpr std::pair<bool, bool> kCorners[] = {{false, false}, {true, false}, {true, true}, {false, true}};
            for (const auto& [isRight, isTop] : kCorners)
            {
                const Vec3 corner{isAlongX ? (isRight ? high.x : low.x) : middle.x,
                                  isAlongX ? middle.y : (isRight ? high.y : low.y), isTop ? high.z : low.z};
                sheet.corners.push_back(corner);
                files::TextureCoordinate place = model.coordinates[a];
                if (std::fabs(turn) > 1e-6f)
                {
                    const Vec3 way = corner - origin;
                    const float shareB = (along(way) * second.z - way.z * along(second)) / turn;
                    const float shareC = (along(first) * way.z - first.z * along(way)) / turn;
                    place.u += (model.coordinates[b].u - model.coordinates[a].u) * shareB +
                               (model.coordinates[c].u - model.coordinates[a].u) * shareC;
                    place.v += (model.coordinates[b].v - model.coordinates[a].v) * shareB +
                               (model.coordinates[c].v - model.coordinates[a].v) * shareC;
                }
                sheet.coordinates.push_back(place);
            }
            sheet.triangles = {{{0, 1, 2}, 0}, {{0, 2, 3}, 0}};
            return sheet;
        }
    }

    Place::Place(const files::Placement& placement) : offset_(placement.position), scale_(placement.scale)
    {
        const float x = -placement.rotation.x;
        const float y = -placement.rotation.y;
        const float z = -placement.rotation.z;
        const float w = placement.rotation.w;
        rows_[0] = {1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)};
        rows_[1] = {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)};
        rows_[2] = {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)};
    }

    World LoadWorld(const files::Level& level, const files::Archives& archives, const Workers& workers)
    {
        std::vector<files::Placement> placements = files::OutdoorPlacements(level, kHour, kLeftOut);
        std::erase_if(placements,
                      [&](const files::Placement& placement) { return IsLeftOut(level.objects.at(placement.object)); });

        // Every model and every dictionary is read once, however often it is used.
        std::vector<const files::ObjectDefinition*> definitions; // one for each model
        std::unordered_map<std::string_view, std::uint32_t> modelNumbers;
        std::set<std::string> dictionaryNames;
        for (const files::Placement& placement : placements)
        {
            const files::ObjectDefinition& object = level.objects.at(placement.object);
            if (modelNumbers.try_emplace(object.model, static_cast<std::uint32_t>(definitions.size())).second)
            {
                definitions.push_back(&object);
            }
            std::string dictionary = object.textures;
            while (dictionaryNames.insert(dictionary).second)
            {
                const auto parent = level.textureParents.find(dictionary);
                if (parent == level.textureParents.end())
                {
                    break;
                }
                dictionary = parent->second;
            }
        }

        std::vector<files::Model> models(definitions.size());
        World world;
        world.coordinates.resize(definitions.size());
        ReadAll(definitions, archives, workers, "models",
                [](const files::ObjectDefinition* object) { return object->model + ".dff"; },
                [&](std::size_t i, const std::vector<std::byte>& data)
        {
            files::Model model = files::ReadModel(data, definitions[i]->isAnimated ? files::ModelParts::InTheirPlaces
                                                                                   : files::ModelParts::AtTheOrigin);
            if (IsBreakableFence(definitions[i]->model))
            {
                model = MakeSheet(model);
            }
            const bool hasPattern = std::ranges::any_of(model.materials, [](const files::Material& material)
            { return material.hasHoles && SurfaceOf(material.texture) != Surface::Nothing; });
            if (hasPattern)
            {
                for (const files::ModelTriangle& triangle : model.triangles)
                {
                    for (const std::uint32_t corner : triangle.corners)
                    {
                        world.coordinates[i].push_back(model.coordinates[corner]);
                    }
                }
            }
            model.coordinates = std::vector<files::TextureCoordinate>(); // {} would keep the memory
            models[i] = std::move(model);
        });

        const std::vector<std::string> dictionaryList(dictionaryNames.begin(), dictionaryNames.end());
        std::vector<Summaries> summaries(dictionaryList.size());
        ReadAll(dictionaryList, archives, workers, "texture files", [](const std::string& name) { return name + ".txd"; },
                [&](std::size_t i, const std::vector<std::byte>& data)
        {
            for (files::TextureSummary& texture : files::SummarizeTextures(data))
            {
                std::string name = texture.name;
                summaries[i].try_emplace(std::move(name), std::move(texture));
            }
        });
        std::unordered_map<std::string, Summaries> dictionaries;
        for (std::size_t i = 0; i < dictionaryList.size(); ++i)
        {
            dictionaries[dictionaryList[i]] = std::move(summaries[i]);
        }

        // One entry for each texture of a dictionary, because different pictures can have the same name.
        std::map<std::tuple<std::string, std::string, bool>, std::uint32_t> textureNumbers;
        std::unordered_map<std::string, Surface> surfaces;
        std::vector<std::vector<std::uint32_t>> materialTextures(models.size());
        for (std::size_t i = 0; i < models.size(); ++i)
        {
            for (const files::Material& material : models[i].materials)
            {
                const auto [entry, isNew] =
                    textureNumbers.try_emplace({definitions[i]->textures, material.texture, material.hasHoles},
                                               static_cast<std::uint32_t>(world.textures.size()));
                if (isNew)
                {
                    WorldTexture texture;
                    texture.name = material.texture;
                    texture.hasHoles = material.hasHoles;
                    const auto [surface, isUnknown] = surfaces.try_emplace(material.texture);
                    if (isUnknown)
                    {
                        surface->second = SurfaceOf(material.texture);
                    }
                    texture.surface = surface->second;
                    if (const auto* colors = FindTexture(dictionaries, level, definitions[i]->textures, material.texture))
                    {
                        texture.red = colors->red;
                        texture.green = colors->green;
                        texture.blue = colors->blue;
                        texture.opacity = colors->opacity;
                        if ((texture.surface == Surface::Grass || texture.surface == Surface::Dirt) && IsColorless(*colors))
                        {
                            texture.surface = Surface::Pavement;
                        }
                    }
                    world.textures.push_back(std::move(texture));
                }
                materialTextures[i].push_back(entry->second);
            }
        }
        dictionaries.clear();

        for (const files::Placement& placement : placements)
        {
            const files::ObjectDefinition& object = level.objects.at(placement.object);
            if (object.group == kSeabed)
            {
                LeaveOutDeepFaces(models[modelNumbers.at(object.model)], Place(placement)); // each stands only once
            }
        }

        std::vector<std::uint32_t> firstCorner;
        std::vector<const files::Placement*> places;
        std::uint32_t corners = 0;
        std::uint32_t faces = 0;
        for (const files::Placement& placement : placements)
        {
            const files::ObjectDefinition& object = level.objects.at(placement.object);
            const std::uint32_t number = modelNumbers.at(object.model);
            const files::Model& model = models[number];
            if (model.triangles.empty())
            {
                continue;
            }
            const auto faceCount = static_cast<std::uint32_t>(model.triangles.size());
            world.objects.push_back({object.model, number, faces, faceCount, object.group == kSeabed});
            firstCorner.push_back(corners);
            places.push_back(&placement);
            corners += static_cast<std::uint32_t>(model.corners.size());
            faces += faceCount;
        }
        constexpr std::size_t kMost = std::numeric_limits<std::uint16_t>::max();
        if (world.objects.empty() || world.objects.size() > kMost || world.textures.size() > kMost)
        {
            throw files::FileError("the game has no world, or one that is too large");
        }

        world.corners.resize(corners);
        world.faces.resize(faces);
        world.textureOf.resize(faces);
        world.objectOf.resize(faces);
        workers.ForEach(world.objects.size(), [&](std::size_t i)
        {
            const WorldObject& object = world.objects[i];
            const files::Model& model = models[object.model];
            std::ranges::transform(model.corners, world.corners.begin() + firstCorner[i], Place(*places[i]));
            for (std::uint32_t t = 0; t < object.faceCount; ++t)
            {
                const files::ModelTriangle& triangle = model.triangles[t];
                const std::uint32_t face = object.firstFace + t;
                for (std::size_t corner = 0; corner < 3; ++corner)
                {
                    world.faces[face][corner] = firstCorner[i] + triangle.corners[corner];
                }
                world.textureOf[face] = static_cast<std::uint16_t>(materialTextures[object.model][triangle.material]);
                world.objectOf[face] = static_cast<std::uint16_t>(i);
            }
        });
        return world;
    }
}
