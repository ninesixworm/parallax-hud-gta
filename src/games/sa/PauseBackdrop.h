// The picture behind the pause menu: the last frame of the game, blurred and darkened.
//
// A small GPU copy is kept just before presenting the completed game frame; opening the native pause menu reads and blurs it
// once. Request() is the existing deferred keyboard/request capture path. FreezeLatest() also
// handles native controller openings without keeping the simulation or world rendering running.
//
// The picture is kept in memory, and its texture is rebuilt when needed. It survives Alt+Tab and
// resolution changes.

#pragma once

#include "core/render/Painter.h"

namespace parallax::sa::pause_backdrop
{
    // Registers the event handlers. Call once, after the game version check.
    void Install();

    // Called by the shared frame-present hook after drawing ends, before presenting.
    void OnFrameFinished();

    // Takes the next frame the game draws. Any previous picture is dropped.
    void Request();

    // Use the last world frame when native pause opens, unless Request() already captured it.
    void FreezeLatest();

    // True once the requested frame has been taken, or can't be.
    bool IsReady();

    // Fills the screen. `progress` goes from 0 to 1 while the menu opens: the frame turns from merely soft
    // into fully blurred and darkened. Without a frame it draws a plain dark background.
    void Draw(render::Painter& painter, float progress);

    // Drops the picture. Call when the menu has closed.
    void Release();
}
