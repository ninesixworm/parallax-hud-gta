#include "games/sa/ControllerState.h"
#include <cassert>
#include <iostream>
using namespace parallax::sa::controller;
using namespace std::chrono_literals;

int main()
{
    Snapshot snap;
    Buttons raw{};
    auto t = Clock::time_point{} + 1s;
    auto tick = [&](int ms=0) { t += std::chrono::milliseconds(ms); snap.Update(raw, true, t); };
    tick();
    assert(!snap.Pressed(Button::A) && !snap.Down(Button::None));
    raw[Index(Button::A)] = true;
    tick(1);
    assert(snap.Down(Button::A) && snap.Pressed(Button::A) && snap.Repeat(Button::A));
    tick(1);
    assert(!snap.Pressed(Button::A) && !snap.Repeat(Button::A));
    tick(399);
    assert(snap.Repeat(Button::A) && !snap.Pressed(Button::A));
    tick(69);
    assert(!snap.Repeat(Button::A));
    tick(1);
    assert(snap.Repeat(Button::A));
    snap.Consume();
    assert(snap.Down(Button::A) && !snap.Repeat(Button::A));
    tick(1000);
    assert(!snap.Pressed(Button::A) && !snap.Repeat(Button::A));
    raw[Index(Button::A)] = false;
    tick(1);
    raw[Index(Button::A)] = true;
    tick(1);
    assert(snap.Pressed(Button::A));
    snap.Update(raw, false, t + 1ms);
    assert(!snap.Down(Button::A) && !snap.Pressed(Button::A));
    snap.SuppressHeld(raw);
    tick(2);
    assert(snap.Down(Button::A) && !snap.Pressed(Button::A));
    tick(500);
    assert(!snap.Repeat(Button::A));
    raw[Index(Button::A)] = false;
    tick(1);
    raw[Index(Button::NavDown)] = true;
    tick(1);
    assert(snap.Pressed(Button::NavDown) && !snap.Pressed(Button::Down));
    tick(401);
    assert(snap.Repeat(Button::NavDown));
    snap.Update(raw, false, t+1ms);
    assert(!snap.Down(Button::NavDown));
    std::cout << "PASS: press edges, held repeat, consume, release, focus/reconnect, navigation and sentinel\n";
}
