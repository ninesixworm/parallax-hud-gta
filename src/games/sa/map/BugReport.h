// A form for writing down flaws of the map while testing it, in Debug builds only.
//
// M takes a picture of the map as it is and opens a short form: the kind of the flaw, how important it is, and what is
// wrong. Enter saves the report next to the ASI, in ParallaxHUD\bugs:
//
//     bug-001.png    the form as a strip at the top, below it the whole picture with a circle around the place
//     bugs.jsonl     one line of JSON for every report, with the exact view, to draw the same picture again
//
// The files stay when the game starts again, and the numbers go on.

#pragma once

#include <string>

#include "core/map/Camera.h"
#include "core/render/Geometry.h"
#include "core/render/Painter.h"

namespace parallax::sa::bug_report
{
    // What the ring points at, and from where the camera sees it.
    struct Spot
    {
        map::Vector place{};
        render::Vec2 cursor; // on the canvas
        map::View view;
        bool flat = false;
        std::string district;
        std::string mark; // the name of the icon; may be empty
    };

    // Starts a report. The picture is taken at the end of this frame.
    void Open();
    // Closes the form without saving.
    void Cancel();

    // True from Open() until the report is saved or canceled. All keys belong to the form then, Esc and Backspace too.
    bool IsOpen();

    // True while the form is on the screen, not yet in the frame that the picture is taken of. The prompts of the map
    // would be wrong beside it.
    bool IsWriting();

    // Call once per frame while the form is open.
    void HandleInput();

    // Call once per frame, after everything else on the map has been drawn.
    void Draw(render::Painter& painter, const Spot& spot);
}
