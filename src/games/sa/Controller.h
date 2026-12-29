#pragma once
#include "games/sa/ControllerState.h"

namespace parallax::sa::controller
{
    // Called once with the keyboard snapshot, after GInput has loaded.
    void Update();
    void Consume();
    bool UsingPad();
    bool PlayStationButtons();
    int Scheme(); // live GInput value, never an optimistic UI setting
    int SelectedScheme(); // local preview, or the confirmed live value
    enum class SchemeChange { Idle, Queued, Applying, NeedsFocus, Failed };
    bool QueueScheme(int scheme); // preview only; no INI write or reload
    int RequestedScheme(); // 0 when there is no saved-but-not-yet-applied selection
    SchemeChange SchemeStatus();
    bool Southpaw();
    bool SwapAim();
    bool Down(Button button);
    bool Pressed(Button button);
    bool Repeat(Button button);
    float LeftX();
    float LeftY();
    float RightX();
    float RightY();
    // Keyboard + equivalent controller action; ONLY for menu navigation, never key capture.
    Button MenuButton(int virtualKey);
    bool MenuPressed(int virtualKey);
    bool MenuRepeat(int virtualKey);
}
