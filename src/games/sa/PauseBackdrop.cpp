#include "games/sa/PauseBackdrop.h"

#include <plugin.h>
#include <CMenuManager.h>

#include <algorithm>
#include <chrono>
#include <memory>
#include <optional>
#include <utility>

#include "core/Log.h"
#include "core/render/Color.h"
#include "core/render/Image.h"
#include "core/render/Pixels.h"
#include "games/sa/FrameCapture.h"
#include "games/sa/Panorama.h"
#include "games/sa/map/MapScreen.h"

namespace parallax::sa::pause_backdrop
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        using render::Color;
        using render::Image;

        // A quarter of 1080p. After the blur there is no finer detail left to lose.
        constexpr int kFrameHeight = 270;
        // A soft Gaussian blur, independent of screen size (24 pixels at 1080p).
        constexpr float kBlurSigma = 24.0f / 1080.0f;

        // A dark green of the same family as the panel. It darkens the frame, more so at the edges.
        constexpr Color kShade = Color::FromHex(0x16201A);

        struct State
        {
            bool requested = false;
            bool frozen = false;
            bool retryReadback = false;
            std::unique_ptr<Image> soft;    // the frame as taken: small, so it is soft when stretched
            std::unique_ptr<Image> blurred;
        };

        // A function-local static, constructed on first use (see Log.cpp for why).
        State& Current()
        {
            static State state;
            return state;
        }

        void StoreFrame(State& state, render::Pixels frame, Clock::time_point started)
        {
            const auto captured = Clock::now();
            render::Pixels blurred = frame;
            render::Blur(blurred, kBlurSigma * static_cast<float>(blurred.height));
            state.soft = Image::FromPixels("pause frame", std::move(frame));
            state.blurred = Image::FromPixels("blurred pause frame", std::move(blurred));

            const auto milliseconds = [](Clock::duration time)
            { return std::chrono::duration<float, std::milli>(time).count(); };
            log::Info("Pause frame: taken in {:.1f} ms, blurred in {:.1f} ms", milliseconds(captured - started),
                      milliseconds(Clock::now() - captured));
        }

        bool ReadWorld(State& state)
        {
            const auto started = Clock::now();
            auto frame = CaptureCachedWorldFrame();
            if (!frame)
                return false;
            StoreFrame(state, std::move(*frame), started);
            return true;
        }

        void DrawShade(render::Painter& painter, float opacity)
        {
            const float width = painter.GetCanvas().Width();
            const float height = painter.GetCanvas().Height();
            const Color clear = kShade.WithAlpha(0);
            painter.FillRect({0.0f, 0.0f, width, height}, kShade.WithAlpha(38).Faded(opacity));
            painter.FillVerticalGradient({0.0f, 0.0f, width, height * 0.35f}, kShade.WithAlpha(35).Faded(opacity), clear);
            painter.FillVerticalGradient({0.0f, height * 0.55f, width, height}, clear,
                                         kShade.WithAlpha(90).Faded(opacity));
        }
    }

    void Install()
    {
        // The finished-frame callback lives in Brightness::ShowFrame, before Present,
        // after RwCameraEndUpdate (no D3D scene is open).
        // Never keep a world frame over a restart. Release default-pool resources on device loss.
        plugin::Events::reInitGameEvent.before += [] { Release(); ResetWorldFrameCache(); };
        plugin::Events::d3dLostEvent += []
        {
            ResetWorldFrameCache();
            State& state = Current();
            if (state.soft)
                state.soft->ReleaseTexture();
            if (state.blurred)
                state.blurred->ReleaseTexture();
        };
        plugin::Events::shutdownRwEvent += [] { Release(); ResetWorldFrameCache(); };
    }

    void OnFrameFinished()
    {
        State& state = Current();
        // The map deliberately masks m_bMenuActive just while presenting to avoid
        // other mods' 30 fps menu limiters. It is still a paused frame, not gameplay.
        if (FrontEndMenuManager.m_bMenuActive || map_screen::IsOpen())
        {
            // If the native menu was opened by another hook, Draw requests the
            // snapshot. Retry readback here, outside BeginScene, without copying
            // the menu or letting the world advance.
            if (state.retryReadback)
            {
                state.retryReadback = false;
                if (!ReadWorld(state))
                    log::Warning("Pause backdrop: no usable finished world frame");
            }
            return;
        }
        if (FrontEndMenuManager.m_bGameNotLoaded || panorama::HoldsGame())
        {
            InvalidateWorldFrameCache();
            return;
        }
        if (state.frozen)
            state = {};
        // Cache exactly one completed game frame; no CPU readback in ordinary play.
        CacheWorldFrame(kFrameHeight);
        if (state.requested)
        {
            state.requested = false;
            if (!ReadWorld(state))
                log::Warning("Pause backdrop: requested world frame unavailable");
        }
    }

    void Request()
    {
        Current() = {};
        Current().requested = true;
    }

    void FreezeLatest()
    {
        State& state = Current();
        state.requested = false;
        if (state.frozen)
            return;
        state.frozen = true;
        if (!state.blurred && !ReadWorld(state))
            state.retryReadback = true; // driver may require the finished-frame stage
    }

    bool IsReady()
    {
        return !Current().requested;
    }

    void Draw(render::Painter& painter, float progress)
    {
        progress = std::clamp(progress, 0.0f, 1.0f);
        const render::Rect screen{0.0f, 0.0f, painter.GetCanvas().Width(), painter.GetCanvas().Height()};
        // The game leaves the last picture on the screen while a menu is open, so the first layer covers it all.
        painter.FillRect(screen, kShade);

        State& state = Current();
        if (!state.frozen && FrontEndMenuManager.m_bMenuActive && !FrontEndMenuManager.m_bGameNotLoaded)
        {
            state.frozen = true;
            state.requested = false;
            state.retryReadback = !state.blurred;
        }
        if (!state.soft || !state.blurred)
        {
            return;
        }
        painter.DrawImage(screen, *state.soft);
        painter.DrawImage(screen, *state.blurred, render::colors::kWhite.Faded(progress));
        DrawShade(painter, progress);
    }

    void Release()
    {
        Current() = {};
        InvalidateWorldFrameCache();
    }
}
