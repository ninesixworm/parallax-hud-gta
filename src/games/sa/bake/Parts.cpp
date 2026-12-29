#include "games/sa/bake/Parts.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <map>
#include <numbers>
#include <string_view>
#include <utility>

#include "core/bake/Pattern.h"
#include "core/bake/Sets.h"

namespace parallax::sa::baker
{
    namespace
    {
        using bake::Pattern;

        // What the name of a texture says besides its surface.
        enum TextureTrait : std::uint16_t
        {
            kSeeThrough = 1,
            kBars = 2,
            kFence = 4,
            kWindow = 8,
            kSteel = 16,
            kGlass = 32,  // glass, lights and signs, on walls that are no house
            kStrong = 64, // concrete, brick and steel, on walls that are no house either
            kAdvertisement = 128,
            kDense = 256, // see-through, but only here and there
            kFaint = 512, // almost nothing but holes
        };

        std::uint16_t TraitsOf(const WorldTexture& texture)
        {
            static const Pattern fence(
                R"(fence|fenc|railing|mesh|wire|handrail|barrier|hedge|bush|plant|flower|tree|palm|ivy|fire_?esc)");
            static const Pattern window(R"(win|glass|bonav|gls|door|shutter|hoophouse|scaffoldscreen)");
            static const Pattern steel(R"(goldengate|girder|rustc|steel|metal|shipmet)");
            static const Pattern glass(
                R"(bonav|light|glass|neon|refl|_gls|window|scaffold|shutter|billb|sign|banner)");
            static const Pattern strong(
                R"(tunnel|tunwil|concr|dock|retain|storm|block|pier|dam_|bridge|rail|brick|stone|pave|algae|wharf|)"
                R"(sub_pen|oldpaint|freeway|sea_?wall|steel|metal|rust|girder|crane)");
            static const Pattern advertisement(
                R"(^eris_|^semi\d?dirty|^base5_|prolaps|victim_bboard|^heat_0|^homies_|^bobo|didersachs|cokopops|^ads0|)"
                R"(hardon_1|gaulle_|suburbansign|wellstacked|sprunk|fossiloil|sodom_law|dogbill|streak_billbd|starballs|)"
                R"(michelle_car|sunbillb|bboard|boardgate|roadsback|hiwayout|burgershotsign|pizzasign|247sign|24hoursign|)"
                R"(sexsign|gassign|motelsign|laconca01|carparksign|cluckbell01_law|gangsign|dirtringtex1|planks01$)");
            const std::string_view name = texture.name;
            return static_cast<std::uint16_t>(
                (texture.hasHoles && texture.opacity < 0.9f ? kSeeThrough : 0) |
                (texture.opacity >= 0.6f ? kDense : 0) | (texture.opacity < 0.3f ? kFaint : 0) |
                (IsPatternOfBars(name) ? kBars : 0) |
                (fence.IsIn(name) ? kFence : 0) | (window.IsIn(name) ? kWindow : 0) | (steel.IsIn(name) ? kSteel : 0) |
                (glass.IsIn(name) ? kGlass : 0) | (strong.IsIn(name) ? kStrong : 0) |
                (advertisement.IsIn(name) ? kAdvertisement : 0));
        }

        // What the name of a model says.
        struct ObjectTraits
        {
            bool isStructure; // a bridge, a road, a dam
            bool isTree;
            bool isBoard; // for advertisements
            bool isTall;  // things that stay although they are thin
            bool isFence;
            bool isRoadSign;
            bool isPath; // the wooden ways on Mount Chiliad
            bool isNoWall; // the hull of a ship, and the letters on the hill

            explicit ObjectTraits(std::string_view name)
            {
                static const Pattern structure(
                    R"(bridg|brig_|brig\d|_brig|brij|railbri|ggbr|flyover|viaduct|freeway|hiway|hway|junction|bigjunct|)"
                    R"(road|_rd|tunnel|trainline|railway|pylon|support|river|stormd|dam|gr?nd|ground|landbit|land_|_land)");
                static const Pattern tree(R"((?<!s)tree|palm(?!os|cst)|bush|_fern|hedge)");
                static const Pattern board(R"(billbrd|billboard|bboardsign|addboard|mallsigns|gassign|gassgn)");
                static const Pattern tall(R"(brig|brij|support|arch|tower|tun|jetty|pier)");
                static const Pattern fence(R"(fence|fnce|fenc\d|_fnc)");
                static const Pattern roadSign(R"(roadsign|rdsign|runsign)");
                static const Pattern noWall(R"(hull|carrier|_ship|shipbits|^freight_sfw|vinesign)");
                isStructure = structure.IsIn(name);
                isTree = tree.IsIn(name);
                isBoard = board.IsIn(name);
                isTall = tall.IsIn(name);
                isFence = fence.IsIn(name);
                isRoadSign = roadSign.IsIn(name);
                isPath = name.contains("mountwalk");
                isNoWall = noWall.IsIn(name);
            }
        };

        // All that the rules want to know about a part. Areas are in square meters, heights in meters over the ground.
        struct Facts
        {
            float level = 0.0f; // the area of its level faces
            float wall = 0.0f;  // and of its upright ones
            float roof = 0.0f;  // level faces high above the ground
            float natural = 0.0f; // these are shares of the whole area, 0 to 1
            float water = 0.0f;
            float building = 0.0f;
            float seeThrough = 0.0f;
            float bars = 0.0f;
            float fence = 0.0f;
            float windows = 0.0f; // and doors
            float awayFromGround = 0.0f; // the share of its corners that are not close to the ground
            float step = 0.0f; // how high its walls are above their own foot, on average: a wall on a hill is no higher
            float top = 0.0f;
            float bottom = 0.0f;
            float height = 0.0f; // from its bottom to its top
            float mostArea = 0.0f;
        };

        class ObjectSorter
        {
        public:
            ObjectSorter(const World& world, const Ground& ground, const std::vector<std::uint16_t>& textures)
                : world_(world), ground_(ground), textures_(textures)
            {
            }

            // Finds the parts of an object. `partOf` gets the number of the part for each face of the object.
            std::vector<Part> Sort(std::uint32_t object, std::vector<std::uint32_t>& partOf)
            {
                object_ = object;
                faces_.clear();
                const WorldObject& info = world_.objects[object];
                float groundArea = 0.0f;
                float deckArea = 0.0f;
                float area = 0.0f;
                partOf.assign(info.faceCount, Parts::kNone);
                for (std::uint32_t face = info.firstFace; face < info.firstFace + info.faceCount; ++face)
                {
                    const float own = Length(world_.At(face).Across()) / 2.0f;
                    area += own;
                    if (ground_.faces[face] != 0)
                    {
                        groundArea += own;
                        deckArea += (ground_.faces[face] & Ground::kDeck) != 0 ? own : 0.0f;
                    }
                    else if (world_.TextureAt(face).surface != Surface::Nothing && own > 1e-4f)
                    {
                        faces_.push_back(face);
                    }
                }
                if (faces_.empty())
                {
                    return {};
                }
                isMostlyGround_ = groundArea > 0.35f * area;
                carriesRoad_ = deckArea > 100.0f && deckArea > 0.1f * area;
                const ObjectTraits traits(info.name);
                Connect();
                Measure();
                FindRoofs(traits);
                if (SplitWalls())
                {
                    Measure();
                    FindRoofs(traits);
                }
                Decide(traits);
                for (std::size_t i = 0; i < faces_.size(); ++i)
                {
                    partOf[faces_[i] - info.firstFace] = numbers_[i];
                }
                return std::move(parts_);
            }

        private:
            // Whether a face is a sheet with holes, and no wall with windows.
            bool IsSheet(std::uint32_t face) const
            {
                return (textures_[world_.textureOf[face]] & (kSeeThrough | kWindow)) == kSeeThrough;
            }

            // Faces that share a corner belong together, but a fence is no part of the wall that it stands on.
            void Connect()
            {
                struct Corner
                {
                    std::array<int, 4> place; // and whether it belongs to a sheet
                    std::uint32_t number;
                };
                std::vector<Corner> corners;
                corners.reserve(faces_.size() * 3);
                for (const std::uint32_t face : faces_)
                {
                    const int isSheet = IsSheet(face) ? 1 : 0;
                    for (const std::uint32_t corner : world_.faces[face])
                    {
                        const Vec3& at = world_.corners[corner];
                        const auto round = [](float value) { return static_cast<int>(std::lround(value * 16.0f)); };
                        const auto number = static_cast<std::uint32_t>(corners.size() / 3);
                        corners.push_back({{round(at.x), round(at.y), round(at.z), isSheet}, number});
                    }
                }
                std::ranges::sort(corners, {}, &Corner::place);
                bake::Sets sets(faces_.size());
                for (std::size_t i = 1; i < corners.size(); ++i)
                {
                    if (corners[i].place == corners[i - 1].place)
                    {
                        sets.Join(corners[i].number, corners[i - 1].number);
                    }
                }
                parts_.assign(sets.Number(), Part{});
                facts_.assign(parts_.size(), Facts{});
                numbers_.resize(faces_.size());
                for (std::uint32_t i = 0; i < faces_.size(); ++i)
                {
                    numbers_[i] = sets.Group(i);
                }
            }

            void Measure()
            {
                constexpr float kFar = 1e9f;
                for (Part& part : parts_)
                {
                    part.object = static_cast<std::uint16_t>(object_);
                    part.low = {kFar, kFar, kFar};
                    part.high = {-kFar, -kFar, -kFar};
                }
                std::vector<std::vector<float>> groundHeights(parts_.size());
                std::vector<float> standing(parts_.size()); // the area of the faces that count for Facts::step
                for (std::size_t i = 0; i < faces_.size(); ++i)
                {
                    const std::uint32_t face = faces_[i];
                    const Triangle triangle = world_.At(face);
                    const Vec3 across = triangle.Across();
                    const float area = Length(across) / 2.0f;
                    const float up = across.z / (2.0f * area);
                    const WorldTexture& texture = world_.TextureAt(face);
                    const std::uint16_t traits = textures_[world_.textureOf[face]];
                    Part& part = parts_[numbers_[i]];
                    Facts& facts = facts_[numbers_[i]];
                    part.area += area;
                    float over = 0.0f;
                    for (const Vec3& corner : {triangle.a, triangle.b, triangle.c})
                    {
                        part.low = {std::min(part.low.x, corner.x), std::min(part.low.y, corner.y),
                                    std::min(part.low.z, corner.z)};
                        part.high = {std::max(part.high.x, corner.x), std::max(part.high.y, corner.y),
                                     std::max(part.high.z, corner.z)};
                        const float height = ground_.HeightAt(corner);
                        groundHeights[numbers_[i]].push_back(height);
                        over += (corner.z - height) / 3.0f;
                        facts.awayFromGround += corner.z - height < -1.3f || corner.z - height > 2.6f ? 1.0f : 0.0f;
                    }
                    if (std::fabs(up) < 0.7f)
                    {
                        facts.step += area * HeightOf(triangle, across);
                        standing[numbers_[i]] += area;
                    }
                    facts.level += up > 0.55f ? area : 0.0f;
                    facts.wall += std::fabs(up) < 0.4f ? area : 0.0f;
                    facts.roof += up > 0.35f && over > 2.4f ? area : 0.0f;
                    facts.natural += IsNatural(texture.surface) ? area : 0.0f;
                    facts.water += texture.surface == Surface::Water ? area : 0.0f;
                    facts.building += texture.surface == Surface::Roof || texture.surface == Surface::Wall ? area : 0.0f;
                    facts.seeThrough += (traits & kSeeThrough) != 0 && (traits & kWindow) == 0 ? area : 0.0f;
                    facts.bars += (traits & kSeeThrough) != 0 && (traits & kBars) != 0 ? area : 0.0f;
                    facts.fence += (traits & kFence) != 0 ? area : 0.0f;
                    facts.windows += (traits & kWindow) != 0 ? area : 0.0f;
                    if (area >= facts.mostArea)
                    {
                        facts.mostArea = area;
                        part.texture = world_.textureOf[face];
                    }
                }
                for (std::size_t i = 0; i < parts_.size(); ++i)
                {
                    Part& part = parts_[i];
                    Facts& facts = facts_[i];
                    if (part.area == 0.0f)
                    {
                        continue; // all of its faces went to other parts
                    }
                    for (float* share : {&facts.natural, &facts.water, &facts.building, &facts.seeThrough, &facts.bars,
                                         &facts.fence, &facts.windows})
                    {
                        *share /= std::max(part.area, 1e-6f);
                    }
                    facts.step /= std::max(standing[i], 1e-6f);
                    std::vector<float>& heights = groundHeights[i];
                    facts.awayFromGround /= static_cast<float>(heights.size());
                    const auto middle = heights.begin() + static_cast<std::ptrdiff_t>(heights.size() / 2);
                    std::ranges::nth_element(heights, middle);
                    facts.top = part.high.z - *middle;
                    facts.bottom = part.low.z - *middle;
                    facts.height = part.high.z - part.low.z;
                }
                MeasureFootprints();
            }

            // How high an upright or steep triangle is where it is the highest, whether it runs uphill or not. A wall usually
            // consists of pairs of triangles, and each of them is as high as the wall.
            static float HeightOf(const Triangle& triangle, const Vec3& across)
            {
                const float flat = std::hypot(across.x, across.y);
                if (flat < 1e-6f)
                {
                    return 0.0f;
                }
                const Vec3 along{-across.y / flat, across.x / flat, 0.0f};
                const auto [least, most] = std::minmax({Dot(along, triangle.a), Dot(along, triangle.b), Dot(along, triangle.c)});
                return flat / std::max(most - least, 0.01f);
            }

            // The smallest rectangle around each part, seen from above.
            void MeasureFootprints()
            {
                struct Range
                {
                    float low = 1e9f;
                    float high = -1e9f;

                    void Add(float value)
                    {
                        low = std::min(low, value);
                        high = std::max(high, value);
                    }
                };
                std::vector<float> smallest(parts_.size(), std::numeric_limits<float>::max());
                std::vector<std::array<Range, 2>> ranges(parts_.size());
                for (int degrees = 0; degrees < 90; degrees += 10)
                {
                    const float angle = static_cast<float>(degrees) * std::numbers::pi_v<float> / 180.0f;
                    const float cos = std::cos(angle);
                    const float sin = std::sin(angle);
                    std::ranges::fill(ranges, std::array<Range, 2>{});
                    for (std::size_t i = 0; i < faces_.size(); ++i)
                    {
                        auto& [across, along] = ranges[numbers_[i]];
                        for (const std::uint32_t corner : world_.faces[faces_[i]])
                        {
                            const Vec3& at = world_.corners[corner];
                            across.Add(at.x * cos + at.y * sin);
                            along.Add(at.y * cos - at.x * sin);
                        }
                    }
                    for (std::size_t i = 0; i < parts_.size(); ++i)
                    {
                        const float a = ranges[i][0].high - ranges[i][0].low;
                        const float b = ranges[i][1].high - ranges[i][1].low;
                        if (a * b < smallest[i])
                        {
                            smallest[i] = a * b;
                            parts_[i].width = std::min(a, b);
                            parts_[i].length = std::max(a, b);
                        }
                    }
                }
            }

            bool HasTrait(const Part& part, TextureTrait trait) const
            {
                return (textures_[part.texture] & trait) != 0;
            }

            // The first guess for each part, and which of them are roofs or walls without one.
            void FindRoofs(const ObjectTraits& object)
            {
                isBare_.assign(parts_.size(), false);
                roofs_.clear();
                for (std::size_t i = 0; i < parts_.size(); ++i)
                {
                    parts_[i].kind = FirstGuess(parts_[i], facts_[i], object);
                    const Facts& facts = facts_[i];
                    if (parts_[i].kind == Kind::House && !IsSmall(parts_[i], facts))
                    {
                        // The top of a long wall is no roof either. A row of houses has more of it.
                        const float top = std::min(facts.roof, facts.level);
                        const bool isLongWall = facts.windows < 0.03f && top < 0.08f * parts_[i].width * parts_[i].length &&
                                                (top < 0.18f * facts.wall || object.isStructure);
                        isBare_[i] = facts.roof < 4.0f || isLongWall ||
                                     (Thickness(facts) < 0.8f && facts.height < 6.0f && facts.level < 0.3f * facts.wall);
                        if (facts.roof >= 8.0f && !isBare_[i])
                        {
                            roofs_.push_back(i);
                        }
                    }
                }
            }

            // The wall around a yard can run into the walls of a house. What stands under a roof becomes a part of its own.
            // True if there was something to do.
            bool SplitWalls()
            {
                std::map<std::pair<std::uint32_t, std::size_t>, std::uint32_t> pieces; // by the part and the roof
                for (std::size_t i = 0; i < faces_.size(); ++i)
                {
                    const std::uint32_t number = numbers_[i];
                    if (!isBare_[number] || IsUnder(parts_[number], roofs_))
                    {
                        continue;
                    }
                    const Triangle face = world_.At(faces_[i]);
                    const auto roof =
                        std::ranges::find_if(roofs_, [&](std::size_t other) { return IsUnder(face, parts_[other]); });
                    if (roof != roofs_.end())
                    {
                        const auto next = static_cast<std::uint32_t>(parts_.size() + pieces.size());
                        numbers_[i] = pieces.try_emplace({number, *roof}, next).first->second;
                    }
                }
                if (pieces.empty())
                {
                    return false;
                }
                parts_.assign(parts_.size() + pieces.size(), Part{});
                facts_.assign(parts_.size(), Facts{});
                return true;
            }

            static bool IsUnder(const Triangle& face, const Part& roof)
            {
                constexpr float kEdge = 0.6f;
                constexpr float kAbove = 1.5f; // the edge of a wall around the roof
                return std::ranges::all_of(std::array{face.a, face.b, face.c}, [&](const Vec3& corner)
                {
                    return corner.x > roof.low.x - kEdge && corner.x < roof.high.x + kEdge && corner.y > roof.low.y - kEdge &&
                           corner.y < roof.high.y + kEdge && corner.z < roof.high.z + kAbove;
                });
            }

            // The rules, from the general to the special. The later ones correct the earlier.
            void Decide(const ObjectTraits& object)
            {
                for (std::size_t i = 0; i < parts_.size(); ++i)
                {
                    Part& part = parts_[i];
                    const bool isCovered = isBare_[i] && IsUnder(part, roofs_);
                    if (facts_[i].seeThrough > 0.5f && part.kind != Kind::Water)
                    {
                        DecideSheet(part, facts_[i], object, isCovered);
                    }
                    else if (part.kind != Kind::Nothing)
                    {
                        DecideSolid(part, facts_[i], object, isBare_[i] && !isCovered, HoldsRoof(i, roofs_));
                    }
                    // Smaller than a line of the map from any distance: also the kerbs along the streets.
                    const bool isKerb = facts_[i].step < 0.5f && part.area < part.length;
                    if (part.isDetail && (part.Size() < 1.0f || part.area < 0.5f || isKerb))
                    {
                        part.kind = Kind::Nothing;
                    }
                }
                JoinWalls();
            }

            // The walls of a terminal and a long quay consist of several parts with one texture. The largest of them tells
            // what they are.
            void JoinWalls()
            {
                const auto touch = [](const Part& a, const Part& b)
                {
                    constexpr float kGap = 0.5f;
                    return a.low.x < b.high.x + kGap && b.low.x < a.high.x + kGap && a.low.y < b.high.y + kGap &&
                           b.low.y < a.high.y + kGap && a.low.z < b.high.z + kGap && b.low.z < a.high.z + kGap;
                };
                std::vector<Part*> walls;
                for (Part& part : parts_)
                {
                    if ((part.kind == Kind::House || part.kind == Kind::Concrete) && !part.isDetail)
                    {
                        walls.push_back(&part);
                    }
                }
                std::ranges::stable_sort(walls, std::greater<>(), &Part::area);
                for (std::size_t i = 1; i < walls.size(); ++i)
                {
                    const auto isSame = [&](const Part* other)
                    { return other->texture == walls[i]->texture && touch(*other, *walls[i]); };
                    const auto end = walls.begin() + static_cast<std::ptrdiff_t>(i);
                    const auto larger = std::ranges::find_if(walls.begin(), end, isSame);
                    if (larger != end)
                    {
                        walls[i]->kind = (*larger)->kind;
                    }
                }
            }

            // Sheets with holes: the walls of a house with holes for its windows, bars, or a fence.
            void DecideSheet(Part& part, const Facts& facts, const ObjectTraits& object, bool isCovered) const
            {
                const bool isBars = facts.bars > 0.4f;
                const bool goesAround = isCovered && facts.wall > 0.62f * 2.0f * (part.width + part.length) * facts.height &&
                                        facts.height > 2.2f && part.width > 2.5f && !isBars;
                if (goesAround && part.kind == Kind::House)
                {
                    return;
                }
                // Where grass changes into rock, a sheet with holes lies over both. Others are skid marks and painted lines.
                const bool isMark = facts.level > 0.8f * part.area && (facts.top < 1.0f || HasTrait(part, kFaint));
                if (object.isTree || facts.natural > 0.5f || isMark)
                {
                    part.kind = Kind::Nothing;
                    return;
                }
                constexpr float kTall = 8.0f; // no fence is that high
                const bool isTall = facts.height > kTall && facts.step > kTall / 2.0f;
                if (isTall && !isBars && HasTrait(part, kDense))
                {
                    part.kind = Kind::House; // the nets around a building site
                    return;
                }
                part.kind = Kind::Bars;
                part.isDetail = !isBars && !isTall;
            }

            // `isAlone` is true for walls without any roof.
            void DecideSolid(Part& part, const Facts& facts, const ObjectTraits& object, bool isAlone, bool holdsRoof) const
            {
                Kind& kind = part.kind;
                const auto isBuilt = [&kind] { return kind == Kind::House || kind == Kind::Concrete || kind == Kind::Steel; };
                const bool isCable = kind == Kind::House && part.area < 2.0f * part.length && part.length > 22.0f &&
                                     facts.height < 9.0f;
                const bool isBoard = kind == Kind::Rock && part.width < 1.2f && facts.bottom > 0.8f;
                if (isCable || isBoard || (object.isTree && kind == Kind::House))
                {
                    kind = Kind::Nothing;
                    return;
                }
                if (!isBuilt())
                {
                    return;
                }
                if (object.isPath && kind == Kind::House)
                {
                    kind = Kind::Concrete;
                }

                // A roof would hang in the air without what holds it.
                holdsRoof = holdsRoof && facts.height > 1.8f;
                if (holdsRoof && (IsPost(part, facts) || part.width < 0.8f))
                {
                    return;
                }

                // Walls that stand alone: dams, quays, the sides of canals. The low ones are garden walls, and those above
                // the ground are facades that the game puts onto a house of another object.
                constexpr float kLowWall = 2.5f;
                constexpr float kOnGround = 1.5f;
                const bool isWall = facts.level < 0.3f * facts.wall && !IsPost(part, facts);
                const bool isHighWall = isWall && facts.step >= kLowWall && facts.bottom < kOnGround;
                const bool hasSigns = isAlone && HasTrait(part, kGlass);
                if (isAlone && isWall && facts.bottom < kOnGround && !hasSigns && !HasTrait(part, kWindow) && !object.isNoWall)
                {
                    kind = kind == Kind::House ? Kind::Concrete : kind;
                }
                const bool isThin = (isAlone && facts.height < 6.0f && Thickness(facts) < 0.8f) ||
                                    (kind != Kind::Steel && part.width < 0.8f && facts.height < 14.0f);
                const bool isLow = facts.awayFromGround < 0.2f && isWall && part.length > 5.0f && !object.isTall &&
                                   facts.roof < std::max(4.0f, 0.06f * facts.wall);
                const bool isSign = part.width < 3.0f && facts.bottom > kOnGround &&
                                    (HasTrait(part, kAdvertisement) || object.isBoard);
                const bool isFence = (facts.fence > 0.6f && facts.height < 8.0f) ||
                                     (object.isFence && facts.height < 9.0f && facts.level < 0.5f * facts.wall + 5.0f);
                part.isDetail = IsSmall(part, facts) || hasSigns || isSign || isFence || object.isRoadSign ||
                                ((isThin || isLow) && !isHighWall);
            }

            // How thick a wall is, from the area of its top.
            static float Thickness(const Facts& facts)
            {
                return 2.0f * facts.height * facts.level / std::max(facts.wall, 0.1f);
            }

            static bool IsPost(const Part& part, const Facts& facts)
            {
                return part.width < 1.3f && part.length < 2.6f && facts.height > 1.5f && facts.height < 24.0f;
            }

            static bool IsSmall(const Part& part, const Facts& facts)
            {
                const bool isTiny = part.area < 1.5f || (part.length < 2.4f && facts.height < 2.4f);
                const bool isThin = part.width < 0.6f && facts.height < 4.2f && facts.step < 2.5f;
                const bool isKerb = facts.height < 1.0f && part.width < 1.6f;
                return isTiny || isThin || isKerb || IsPost(part, facts);
            }

            Kind FirstGuess(const Part& part, const Facts& facts, const ObjectTraits& object) const
            {
                Kind kind = Kind::House;
                const bool isBridge = carriesRoad_ && facts.roof < 0.2f * facts.wall;
                const bool hasRoof =
                    facts.roof > 25.0f && facts.wall > 0.35f * facts.roof && facts.building > 0.45f && !isBridge;
                if ((isMostlyGround_ || carriesRoad_ || object.isStructure) && !hasRoof)
                {
                    kind = object.isStructure && HasTrait(part, kSteel) ? Kind::Steel : Kind::Concrete;
                }
                if (facts.natural > 0.55f || (facts.natural > 0.3f && isMostlyGround_))
                {
                    kind = Kind::Rock;
                }
                if (facts.water > 0.5f)
                {
                    kind = Kind::Water;
                }
                const bool isLow = facts.top < 0.82f && facts.bottom > -4.0f && facts.roof < 4.0f;
                if (isLow && kind != Kind::Rock && kind != Kind::Water)
                {
                    kind = facts.level > 25.0f && !IsSmall(part, facts) ? Kind::Ground : Kind::Nothing;
                }
                // The slopes beside a sunken highway: plates of concrete on the ground.
                const bool isSlope = facts.awayFromGround < 0.1f && facts.wall < 0.1f * part.area && part.area > 25.0f;
                if (isSlope && kind == Kind::Concrete)
                {
                    kind = Kind::Ground;
                }
                const bool isSmallRock = part.length < 3.0f || part.area < 6.0f;
                return kind == Kind::Rock && isSmallRock ? Kind::Nothing : kind;
            }

            // Whether roofs of the same object cover a good part of a wall.
            bool IsUnder(const Part& wall, const std::vector<std::size_t>& roofs) const
            {
                constexpr float kEdge = 0.6f;
                float covered = 0.0f;
                for (const std::size_t i : roofs)
                {
                    const Part& roof = parts_[i];
                    const float x = std::min(wall.high.x, roof.high.x + kEdge) - std::max(wall.low.x, roof.low.x - kEdge);
                    const float y = std::min(wall.high.y, roof.high.y + kEdge) - std::max(wall.low.y, roof.low.y - kEdge);
                    covered += std::max(x, 0.0f) * std::max(y, 0.0f);
                }
                const float own = std::max(wall.high.x - wall.low.x, 0.3f) * std::max(wall.high.y - wall.low.y, 0.3f);
                return covered > 0.4f * std::max(own, 0.1f);
            }

            bool HoldsRoof(std::size_t wall, const std::vector<std::size_t>& roofs) const
            {
                const Vec3& low = parts_[wall].low;
                const Vec3& high = parts_[wall].high;
                return std::ranges::any_of(roofs, [&](std::size_t i)
                {
                    const Part& roof = parts_[i];
                    return i != wall && low.x >= roof.low.x - 1.0f && low.y >= roof.low.y - 1.0f &&
                           high.x <= roof.high.x + 1.0f && high.y <= roof.high.y + 1.0f && high.z > roof.low.z - 1.2f &&
                           high.z < roof.high.z + 1.5f;
                });
            }

            const World& world_;
            const Ground& ground_;
            const std::vector<std::uint16_t>& textures_;
            std::uint32_t object_ = 0;
            bool isMostlyGround_ = false;
            bool carriesRoad_ = false; // a bridge, whatever its name is
            std::vector<std::uint32_t> faces_;
            std::vector<std::uint32_t> numbers_; // of the part of each of these faces
            std::vector<Part> parts_;
            std::vector<Facts> facts_;
            std::vector<bool> isBare_; // for each part: walls without a roof
            std::vector<std::size_t> roofs_; // the numbers of parts
        };
    }

    Parts FindParts(const World& world, const Ground& ground, const Workers& workers)
    {
        std::vector<std::uint16_t> traits(world.textures.size());
        workers.ForEach(world.textures.size(), [&](std::size_t i) { traits[i] = TraitsOf(world.textures[i]); });

        Parts result;
        result.kinds.assign(world.faces.size(), Kind::Nothing);
        result.partOf.assign(world.faces.size(), Parts::kNone);
        std::vector<std::vector<Part>> parts(world.objects.size());
        std::vector<std::vector<std::uint32_t>> partOf(world.objects.size());
        workers.ForEach(world.objects.size(), [&](std::size_t i)
        { parts[i] = ObjectSorter(world, ground, traits).Sort(static_cast<std::uint32_t>(i), partOf[i]); });

        for (std::size_t i = 0; i < world.objects.size(); ++i)
        {
            const auto first = static_cast<std::uint32_t>(result.parts.size());
            for (std::uint32_t j = 0; j < world.objects[i].faceCount; ++j)
            {
                const std::uint32_t face = world.objects[i].firstFace + j;
                if (ground.faces[face] != 0)
                {
                    result.kinds[face] = Kind::Ground;
                }
                else if (partOf[i][j] != Parts::kNone)
                {
                    result.kinds[face] = parts[i][partOf[i][j]].kind;
                    result.partOf[face] = first + partOf[i][j];
                }
            }
            result.parts.insert(result.parts.end(), parts[i].begin(), parts[i].end());
        }
        return result;
    }
}
