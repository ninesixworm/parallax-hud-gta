#include "games/sa/map/MapScreen.h"

// <d3d9.h> brings in <windows.h>, whose min and max macros would break std::min and std::max.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <plugin.h>
#include "games/sa/Salf.h"
#include <CMenuManager.h>
#include <RenderWare.h>
#include <extensions/Screen.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <optional>
#include <vector>

#include "core/Input.h"
#include "games/sa/Controller.h"
#include "core/Log.h"
#include "core/Module.h"
#include "core/map/Camera.h"
#include "core/map/Renderer.h"
#include "core/map/Scene.h"
#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "games/sa/ActiveTheme.h"
#include "core/render/Painter.h"
#include "games/sa/Localization.h"
#include "games/sa/ModSettings.h"
#include "games/sa/Widgets.h"
#include "games/sa/map/BugReport.h"
#include "games/sa/map/GameInfo.h"
#include "games/sa/map/MapBaking.h"
#include "games/sa/map/MapControls.h"
#include "games/sa/map/MapIcons.h"
#include "games/sa/map/MapMarks.h"
#include "games/sa/map/MapState.h"
#include "games/sa/map/MapTools.h"
#include "games/sa/map/MapView.h"
#include "games/sa/map/Projection.h"

namespace parallax::sa::map_screen
{
    namespace
    {
        using localization::Text;
        using widgets::Prompt;

        constexpr float kFadeInSeconds = 0.18f;

        // What the map fades in from: the shade of the pause menu.

        // A function-local static, constructed on first use (see Log.cpp for why).
        State& Current()
        {
            static State state;
            return state;
        }

        IDirect3DDevice9* Device()
        {
            return static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice());
        }

        float SecondsBetween(Clock::time_point from, Clock::time_point to)
        {
            return std::chrono::duration<float>(to - from).count();
        }

        // --- Loading --------------------------------------------------------------------------------

        // The speed of the map means nothing without the video card and the resolution.
        void LogVideoCard(IDirect3DDevice9* device)
        {
            map::ComPtr<IDirect3D9> direct3d;
            D3DDEVICE_CREATION_PARAMETERS created{};
            D3DADAPTER_IDENTIFIER9 card{};
            if (SUCCEEDED(device->GetDirect3D(&direct3d)) && SUCCEEDED(device->GetCreationParameters(&created)) &&
                SUCCEEDED(direct3d->GetAdapterIdentifier(created.AdapterOrdinal, 0, &card)))
            {
                log::Info("Map: {} at {}x{}", card.Description, static_cast<int>(SCREEN_WIDTH),
                          static_cast<int>(SCREEN_HEIGHT));
            }
        }

        // The scene is read when the map opens for the first time and stays in memory.
        void SyncScene(State& state, const std::optional<std::filesystem::path>& file)
        {
            if (state.sceneFile == file) return;
            if (state.open) Close();
            state.renderer.ReleaseVideoMemory();
            state.overlay = {};
            state.index = {};
            state.marks = {};
            state.names = {};
            state.districts = {};
            state.fog.Clear();
            state.scene.reset();
            state.failed = false;
            state.sceneFile = file;
        }

        bool HasScene()
        {
            State& state = Current();
            const auto file = map_baking::SceneFile();
            SyncScene(state, file);
            if (state.scene) return true;
            IDirect3DDevice9* device = Device();
            if (!file || state.failed || !device) return false;
            state.scene = map::LoadScene(device, *file);
            state.failed = !state.scene;
            if (state.scene) LogVideoCard(device);
            return state.scene.has_value();
        }

        // --- What the screen shows ------------------------------------------------------------------

        std::vector<Prompt> Prompts(const State& state)
        {
            static constexpr Text kCenter{"CENTER", "CENTRER", "ZENTRIEREN", "CENTRA", "CENTRAR", "ДО ГРАВЦЯ",
                                          "К ИГРОКУ"};
            static constexpr Text kFlatView{"2D VIEW", "VUE 2D", "2D-ANSICHT", "VISTA 2D", "VISTA 2D", "2D-ВИГЛЯД",
                                            "2D-ВИД"};
            static constexpr Text kSpaceView{"3D VIEW", "VUE 3D", "3D-ANSICHT", "VISTA 3D", "VISTA 3D", "3D-ВИГЛЯД",
                                             "3D-ВИД"};
            static constexpr Text kTurn{"ROTATE", "PIVOTER", "DREHEN", "RUOTA", "GIRAR", "ОБЕРТАТИ", "ПОВОРАЧИВАТЬ"};
            static constexpr Text kHideTerritories{"HIDE TERRITORIES", "MASQUER TERRITOIRES", "REVIERE AUSBLENDEN",
                                                   "NASCONDI TERRITORI", "OCULTAR TERRITORIOS", "СХОВАТИ ТЕРИТОРІЇ",
                                                   "СКРЫТЬ ТЕРРИТОРИИ"};
            static constexpr Text kShowTerritories{"SHOW TERRITORIES", "AFFICHER TERRITOIRES", "REVIERE EINBLENDEN",
                                                   "MOSTRA TERRITORI", "MOSTRAR TERRITORIOS", "ПОКАЗАТИ ТЕРИТОРІЇ",
                                                   "ПОКАЗАТЬ ТЕРРИТОРИИ"};
            static constexpr Text kSet{"SET WAYPOINT", "PLACER UN REPÈRE", "WEGPUNKT SETZEN", "IMPOSTA TAPPA", "FIJAR DESTINO",
                                       "ПОСТАВИТИ МІТКУ", "ПОСТАВИТЬ МЕТКУ"};
            static constexpr Text kRemove{"REMOVE WAYPOINT", "RETIRER LE REPÈRE", "WEGPUNKT ENTFERNEN", "RIMUOVI TAPPA",
                                          "QUITAR DESTINO", "ПРИБРАТИ МІТКУ", "УБРАТЬ МЕТКУ"};
            static constexpr Text kIndex{"INDEX", "INDEX", "INDEX", "INDICE", "ÍNDICE", "ПОКАЖЧИК", "УКАЗАТЕЛЬ"};
            static constexpr Text kSelect{"SELECT", "CHOISIR", "AUSWÄHLEN", "SELEZIONA", "SELECCIONAR", "ВИБРАТИ",
                                          "ВЫБРАТЬ"};
            static constexpr Text kBack{"BACK", "RETOUR", "ZURÜCK", "INDIETRO", "ATRÁS", "НАЗАД", "НАЗАД"};

            using controller::Button;
            static constexpr Text kPan{"PAN", "DÉPLACER", "VERSCHIEBEN", "SPOSTA", "MOVER", "ПЕРЕМІСТИТИ", "ПЕРЕМЕСТИТЬ"};
            static constexpr Text kZoom{"ZOOM", "ZOOM", "ZOOM", "ZOOM", "ZOOM", "МАСШТАБ", "МАСШТАБ"};
            static constexpr Text kNavigate{"BROWSE", "PARCOURIR", "BLÄTTERN", "SFOGLIA", "EXPLORAR", "ПЕРЕГЛЯД", "ПРОСМОТР"};
            const bool flat = state.motion.IsFlat();
            std::vector<Prompt> prompts;
            if (controller::UsingPad())
            {
                if (!state.index.IsOpen()) prompts.push_back({kPan, nullptr, Button::LeftStick});
                else prompts.push_back({kNavigate, nullptr, Button::NavDown});
                prompts.push_back({kZoom, nullptr, Button::RightStickY});
            }
            if (!state.marks.All().empty() && (!controller::UsingPad() || !state.index.IsOpen()))
            {
                prompts.push_back({kIndex, "TAB", Button::Right});
            }
            if (!game_info::MarksHidden())
            {
                prompts.push_back({kCenter, "C", Button::LS});
            }
            prompts.push_back({flat ? kSpaceView : kFlatView, "T", Button::RS});
            if (!flat)
            {
                prompts.push_back({kTurn, "Q / E", Button::RightStickX});
            }
            if (state.overlay.HasTerritories())
            {
                prompts.push_back({mod_settings::MapTerritories() ? kHideTerritories : kShowTerritories, "G", Button::LB});
            }
            if (state.index.IsOpen() && !state.index.Place())
            {
                prompts.push_back({kSelect, "ENTER"});
            }
            else if (!game_info::MarksHidden())
            {
                prompts.push_back({state.onWaypoint ? kRemove : kSet, "ENTER"});
            }
            prompts.push_back({kBack, "BACKSPACE"});
            return prompts;
        }

        std::optional<PlayerMark> MarkPlayer(const Projection& projection)
        {
            if (game_info::MarksHidden())
            {
                return std::nullopt;
            }
            const game_info::Player player = game_info::FindPlayer();
            const std::optional<render::Vec2> position = projection.Place(player.x, player.y, player.z);
            // The arrow lies on the ground, so its direction on the screen follows from a second point ahead.
            constexpr float kAhead = 20.0f;
            const std::optional<render::Vec2> ahead =
                projection.Place(player.x - std::sin(player.heading) * kAhead,
                                 player.y + std::cos(player.heading) * kAhead, player.z, 1000.0f);
            if (!position || !ahead)
            {
                return std::nullopt;
            }
            return PlayerMark{*position, std::atan2(ahead->x - position->x, position->y - ahead->y)};
        }

        // Finds the way again when the waypoint has changed.
        void FollowWaypoint(State& state)
        {
            const std::optional<game_info::Place> goal =
                game_info::MarksHidden() ? std::nullopt : game_info::Waypoint();
            if (goal == state.goal)
            {
                return;
            }
            state.goal = goal;
            state.way = {};
            if (goal)
            {
                const game_info::Player player = game_info::FindPlayer();
                state.way = FindWay(*state.scene, {player.x, player.y, player.z}, goal->x, goal->y, state.guest);
            }
            state.overlay.ShowRoute(state.way.points);
        }

        std::optional<render::Vec2> MarkWaypoint(const State& state, const Projection& projection)
        {
            if (!state.goal)
            {
                return std::nullopt;
            }
            const auto [x, y] = *state.goal;
            return projection.Place(x, y, state.scene->heights.surface.At(x, y));
        }

        // The district that the player points at; from afar, where only the names of counties are shown, the county.
        // Nobody knows what is in the fog.
        const District* DistrictAt(const State& state, const map::Vector& place)
        {
            if (state.fog.Hides(place.x, place.y))
            {
                return nullptr;
            }
            const bool counties = state.motion.Current().distance > kCountiesFrom;
            return counties ? state.districts.CountyAt(place.x, place.y) : state.districts.At(place.x, place.y);
        }

        // The place that is highlighted in the index. The ring stays on it until the player moves the map or points at
        // something else with the mouse.
        const blips::Blip* ChosenPlace(const State& state)
        {
            const blips::Blip* place = state.index.Place();
            const bool mouseOnMap = state.mousePoints && !MouseOnIndex(state);
            const map::View& target = state.motion.Target();
            return place && !mouseOnMap && std::hypot(target.x - place->x, target.y - place->y) < 1.0f ? place : nullptr;
        }

        // The name of the district around a place; empty in the fog.
        std::string DistrictName(const State& state, float x, float y)
        {
            return state.fog.Hides(x, y) ? std::string() : state.districts.NameAt(x, y);
        }

        // What the ring points at.
        std::optional<Card> DescribeTarget(const State& state)
        {
            const std::optional<MapMarks::Target> target = state.marks.Pointed();
            // To the waypoint it is the length of the route, to other places the direct way.
            static constexpr Text kNoRoute = localization::Same("NO ROAD ROUTE", "НЕМАЄ МАРШРУТУ", "НЕТ МАРШРУТА");
            static constexpr Text kWaypoint = localization::Same("WAYPOINT", "МІТКА", "МЕТКА");
            const std::string wayLength = state.guest && state.way.points.empty() ? std::string(Tr(kNoRoute)) :
                game_info::Distance(state.way.length);
            if (!target)
            {
                return state.onWaypoint ? std::optional(Card{state.guest ? std::string(Tr(kWaypoint)) : game_info::WaypointName(),
                                                             DistrictName(state, state.goal->x, state.goal->y), wayLength})
                                        : std::nullopt;
            }
            const blips::Blip& blip = *target->blip;
            if (state.onWaypoint)
            {
                return Card{blip.name, DistrictName(state, blip.x, blip.y), wayLength};
            }
            const game_info::Player player = game_info::FindPlayer();
            return Card{blip.name, DistrictName(state, blip.x, blip.y),
                        game_info::Distance(std::hypot(blip.x - player.x, blip.y - player.y))};
        }

        // --- The frame limiter ----------------------------------------------------------------------

        // With the limiter on, the game stops at 25 or 30 frames per second in its menus too, which is too few for
        // a moving map. The world stands still meanwhile, so more frames can't break anything. The player's
        // setting has to come back before the menu closes, because the game saves its settings then.
        void LiftFrameLimiter(State& state)
        {
            state.savedLimiter = FrontEndMenuManager.m_bPrefsVsync; // the name in plugin-sdk is wrong
            FrontEndMenuManager.m_bPrefsVsync = false;
        }

        void RestoreFrameLimiter(State& state)
        {
            if (state.savedLimiter)
            {
                FrontEndMenuManager.m_bPrefsVsync = *state.savedLimiter;
                state.savedLimiter.reset();
            }
        }

        // Other mods have limiters of their own for the menus. Windowed Mode 2.0 waits after every frame while the
        // menu is open, for 30 frames per second unless its settings say something else. So while the frame with the
        // map goes to the screen, the game says that no menu is open.
        auto& ShowFrameEvent()
        {
            // The call of RsCameraShowRaster in Idle. A local static for the same reason as in Current().
            static plugin::CdeclEvent<plugin::AddressList<0x53EC01, plugin::H_CALL>, plugin::PRIORITY_AFTER,
                                      plugin::ArgPickNone, RwCamera*(RwCamera*)>
                event;
            return event;
        }

        void HideMenuFromLimiters()
        {
            State& state = Current();
            if (state.open && FrontEndMenuManager.m_bMenuActive)
            {
                state.menuHidden = true;
                FrontEndMenuManager.m_bMenuActive = false;
            }
        }

        void ShowMenuAgain()
        {
            State& state = Current();
            if (state.menuHidden)
            {
                state.menuHidden = false;
                FrontEndMenuManager.m_bMenuActive = true;
            }
        }

        // One line for every time the map was open, so that a log from another PC tells how smooth it was.
        void LogClosed(const State& state)
        {
            const float seconds = SecondsBetween(state.openedAt, Clock::now());
            log::Info("Map closed after {:.0f} s, {:.0f} frames per second", seconds,
                      static_cast<float>(state.frames) / std::max(seconds, 0.001f));
            if (!state.movingMs.empty())
            {
                auto samples = state.movingMs;
                std::ranges::sort(samples);
                float sum = 0;
                int slow = 0;
                for (const float ms : samples) { sum += ms; if (ms > 33.33f) ++slow; }
                log::Info("Moving map: {} frames, mean {:.2f} ms, p95 {:.2f} ms, max {:.2f} ms, >33ms {}, GPU last {:.2f} ms",
                          samples.size(), sum / samples.size(), samples[(samples.size()-1)*95/100],
                          samples.back(), slow, state.renderer.GpuMilliseconds());
            }
        }
    }

    void Install()
    {
        map_icons::Install();
        // The baker validates/builds the persistent file on its worker. D3D resources
        // must be created on the game thread, before the player requests the map.
        plugin::Events::gameProcessEvent += []
        {
            auto& state = Current();
            const auto file = map_baking::SceneFile();
            SyncScene(state, file);
            if (!state.scene && !state.failed && file && Device())
            {
                log::Info("Map: preloading cached scene");
                HasScene();
            }
        };
        ShowFrameEvent().before += [] { HideMenuFromLimiters(); };
        ShowFrameEvent().after += [] { ShowMenuAgain(); };
        plugin::Events::d3dLostEvent += [] { Current().renderer.ReleaseVideoMemory(); };
        plugin::Events::shutdownRwEvent += []
        {
            State& state = Current();
            state.open = false;
            state.renderer.ReleaseVideoMemory();
            state.scene.reset();
        };
    }

    bool Open()
    {
        State& state = Current();
        if (!HasScene())
        {
            return false;
        }
        const Clock::time_point begin = Clock::now();
        const game_info::Player player = game_info::FindPlayer();
        if (game_info::MarksHidden())
        {
            // The stock map opens in the middle then, because the player's place would tell nothing.
            state.motion.JumpTo(0.0f, 0.0f, map::kFarthest, state.scene->heights);
        }
        else
        {
            state.motion.JumpTo(player.x, player.y, kOpeningDistance, state.scene->heights);
        }
        state.open = true;
        state.renderer.SetMapResolution(mod_settings::MapResolution());
        state.lastCamera = {};
        state.movingMs.clear();
        state.movingMs.reserve(36000);
        state.mouseX = std::clamp(FrontEndMenuManager.m_nMouseTempPosX, 0, static_cast<int>(SCREEN_WIDTH));
        state.mouseY = std::clamp(FrontEndMenuManager.m_nMouseTempPosY, 0, static_cast<int>(SCREEN_HEIGHT));
        state.mousePoints = false;
        state.press.reset();
        state.scrolled = 0.0f;
        state.onWaypoint = false;
        state.goal.reset();
        state.way = {};
        state.texts.clear();
        const map::HeightGrid& ground = state.scene->heights.surface;
        const bool guest = state.guest = salf::Active() != salf::Campaign::SanAndreas;
        if (!guest) state.districts.Read(ground);
        if (!guest && mod_settings::MapFog())
        {
            state.fog.Read(game_info::MarksHidden() ? std::nullopt : std::optional(map::GroundPoint{player.x, player.y}));
        }
        else
        {
            state.fog.Clear();
        }
        state.overlay.Read(state.districts, ground, state.fog, !guest && mod_settings::MapTerritories(), !guest);
        if (!guest)
        {
            state.names.Read(state.districts.All(), ground, state.fog);
            state.marks.Read(ground);
        }
        state.index.Fill(state.marks.All(), state.districts, player.x, player.y);
        state.openedAt = state.drawnAt = Clock::now();
        state.frameSeconds = 0.0f;
        state.frames = 0;
        LiftFrameLimiter(state);
        map_tools::Reset();
        input::Consume(); // the key that opened the map must not act on it
        log::Info("Map opened in {:.1f} ms", SecondsBetween(begin, Clock::now()) * 1000.0f);
        return true;
    }

    void Close()
    {
        State& state = Current();
        if (!state.open)
        {
            return;
        }
        state.open = false;
#if defined(DEBUG)
        bug_report::Cancel();
#endif
        RestoreFrameLimiter(state);
        LogClosed(state);
        // Keep render targets and scene resources warm until device loss or shutdown.
    }

    bool IsOpen()
    {
        return Current().open;
    }

    bool TakesAllKeys()
    {
#if defined(DEBUG)
        return Current().open && bug_report::IsOpen();
#else
        return false;
#endif
    }

    bool GoBack()
    {
        State& state = Current();
        return state.open && LeaveList(state);
    }

    void HandleInput()
    {
        State& state = Current();
        if (!state.open)
        {
            return;
        }
#if defined(DEBUG)
        if (bug_report::IsOpen())
        {
            bug_report::HandleInput();
            return;
        }
        map_tools::HandleInput();
#endif
        HandleControls(state);
    }

    void Draw()
    {
        State& state = Current();
        IDirect3DDevice9* device = Device();
        if (!state.open || !device)
        {
            return;
        }

        const Clock::time_point now = Clock::now();
        const float frameSeconds = SecondsBetween(state.drawnAt, now);
        state.frameSeconds = std::clamp(frameSeconds, 0.0001f, 0.1f);
        state.drawnAt = now;
        ++state.frames;
        state.motion.Update(state.frameSeconds, state.scene->heights);

        const map::Camera camera = map::MakeCamera(state.motion.Current(), state.motion.Ground(), Aspect(),
                                                   state.scene->heights);
        const map::Vector place = map::PickGround(camera, Cursor(state), state.scene->heights.surface);
        if (state.frames > 1 && state.lastCamera != camera.combined && input::WindowFocused() &&
            frameSeconds > 0.0f && frameSeconds < 1.0f && state.movingMs.size() < 36000)
            state.movingMs.push_back(frameSeconds * 1000.0f);
        const District* district = DistrictAt(state, place);
        state.overlay.ShowBorder(district);
        FollowWaypoint(state);
        state.overlay.Update();
        state.renderer.Draw(device, *state.scene, state.overlay.Get(), camera);
        [[maybe_unused]] const Clock::time_point sceneDrawn = Clock::now();

        const render::Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
        render::Painter painter(canvas);
        const Projection projection(camera, canvas);

        const map::ScreenPoint ring = Cursor(state);
        render::Vec2 cursor{(ring.x * 0.5f + 0.5f) * canvas.Width(), (0.5f - ring.y * 0.5f) * canvas.Height()};
        const std::optional<PlayerMark> player = MarkPlayer(projection);
        std::optional<render::Vec2> waypoint = MarkWaypoint(state, projection);
        // At a mark the waypoint is a ring around its icon instead of a pin.
        const bool atMark = state.goal && state.marks.At(state.goal->x, state.goal->y);
        state.onWaypoint = waypoint && !atMark && IsOnWaypoint(cursor, *waypoint);
        // The player and the waypoint lie on top of the marks. While the mouse drags the map, it points at nothing.
        const bool covered = state.onWaypoint || (player && IsOnPlayer(cursor, player->position));
        const bool dragged = state.press && state.press->held;
        state.marks.Filter([&](const blips::Blip& blip) { return state.index.Shows(blip); });
        state.marks.Choose(ChosenPlace(state));
        state.marks.Update(projection, covered || dragged ? std::nullopt : std::optional(cursor), state.texts,
                           state.frameSeconds);
        const std::optional<MapMarks::Target> pointed = state.marks.Pointed();
        std::optional<render::Vec2> waypointRing;
        if (const auto mark = state.goal ? state.marks.At(state.goal->x, state.goal->y) : std::nullopt)
        {
            waypoint.reset();
            waypointRing = mark->center;
            state.onWaypoint = pointed && pointed->blip == mark->blip;
        }
        const std::optional<Card> card = DescribeTarget(state);
        // The ring closes around what it points at.
        if (pointed)
        {
            cursor = pointed->center;
        }
        else if (state.onWaypoint)
        {
            cursor = WaypointCenter(*waypoint);
        }
        std::vector<Prompt> prompts = Prompts(state);
#if defined(DEBUG)
        if (bug_report::IsWriting())
        {
            prompts.clear();
        }
#endif
        const View view{
            .time = game_info::Time(),
            .money = game_info::Money(),
            .place = district ? district->name : std::string(),
            .card = card,
            .player = player,
            .waypoint = waypoint,
            .waypointRing = waypointRing,
            .cursor = cursor,
            .pointer = MouseOnIndex(state) ? std::optional(MouseOnCanvas(state)) : std::nullopt,
            .prompts = prompts,
            .indexOpened = state.index.Opened(),
            .indexWidth = MapIndex::kPanelWidth,
        };

        state.texts.clear();
        AddTexts(painter, view, state.texts);
        std::vector<render::Rect> taken{state.index.Area()};
        AddFrameAreas(painter, view, taken);
        state.marks.AddAreas(taken);
        state.names.Update(projection, painter, taken, state.frameSeconds);
        state.names.Draw(painter);
        state.marks.Draw(painter, state.lastCamera == camera.combined);
        state.lastCamera = camera.combined;
        DrawPlaces(painter, view);
        DrawFrame(painter, view);
        state.index.Draw(painter, state.frameSeconds);
        DrawPointer(painter, view);

        const float fade = 1.0f - SecondsBetween(state.openedAt, now) / kFadeInSeconds;
        painter.FillRect({0.0f, 0.0f, canvas.Width(), canvas.Height()}, theme::Current().shade.Faded(fade));

#if defined(DEBUG)
        map_tools::CountFrame(state.motion.Current(), state.renderer,
                              {.frame = state.frameSeconds,
                               .scene = SecondsBetween(now, sceneDrawn),
                               .contents = SecondsBetween(sceneDrawn, Clock::now())});
        map_tools::DrawPanel(painter, state.motion.Current(), state.renderer);
        const render::Vec2 pointer{(ring.x * 0.5f + 0.5f) * canvas.Width(), (0.5f - ring.y * 0.5f) * canvas.Height()};
        bug_report::Draw(painter, {.place = place,
                                   .cursor = pointer,
                                   .view = state.motion.Current(),
                                   .flat = state.motion.IsFlat(),
                                   .district = state.districts.NameAt(place.x, place.y),
                                   .mark = pointed ? pointed->blip->name : std::string()});
#endif
    }
}
