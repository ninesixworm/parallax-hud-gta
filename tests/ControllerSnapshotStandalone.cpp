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

    static_assert(SchemeTarget(1, true, false, false) == 2);
    static_assert(SchemeTarget(2, true, false, false) == 1);
    static_assert(SchemeTarget(1, false, true, false) == 2);
    static_assert(SchemeTarget(2, false, true, false) == 1);
    static_assert(SchemeTarget(1, false, false, true) == 2);
    static_assert(SchemeTarget(2, false, false, true) == 1);
    static_assert(SchemeTarget(1, true, true, true) == 0);
    static_assert(SchemeTarget(0, false, true, false) == 0);

    SchemeSwitchGate gate;
    auto now = Clock::time_point{} + 1s;
    auto observe = [&](int ms, bool reliable, bool held, bool pending)
    {
        now += std::chrono::milliseconds(ms);
        gate.Observe(reliable, held, pending, now);
    };
    assert(!gate.TryBegin(1, 1, false)); // a no-op is never written
    assert(gate.TryBegin(1, 2, false)); // either direction cycles Classic to Modern
    assert(!gate.TryBegin(1, 2, true)); // repeated request while loading
    // Even a long apparent release before GInput confirms cannot rearm.
    observe(0, true, false, true);
    observe(2000, true, false, true);
    assert(!gate.TryBegin(1, 2, true));
    // The reload loses pad ownership, then shows one false CPad release.
    observe(1, false, false, false);
    observe(10, true, false, false);
    observe(16, true, true, false);
    assert(!gate.TryBegin(2, 1, false)); // A edge after reload cannot toggle back
    // Holding a direction or A indefinitely cannot write another setting.
    for (int i = 0; i < 120; ++i)
    {
        observe(16, true, true, false);
        assert(!gate.TryBegin(2, 1, false));
    }
    // Losing focus or ownership resets the whole neutral timer.
    observe(1, true, false, false);
    observe(89, true, false, false);
    assert(!gate.TryBegin(2, 1, false));
    observe(1, false, false, false);
    observe(500, false, false, false);
    observe(1, true, false, false);
    observe(89, true, false, false);
    assert(!gate.TryBegin(2, 1, false));
    observe(1, true, false, false);
    assert(!gate.TryBegin(2, 2, false)); // active scheme is never rewritten
    assert(gate.TryBegin(2, 1, false)); // deliberate new press cycles Modern to Classic
    // Failed persistence/reload is also safe, then retry after a physical release.
    observe(1, true, true, false);
    assert(!gate.TryBegin(2, 1, false));
    observe(1, true, false, false);
    observe(90, true, false, false);
    assert(gate.TryBegin(2, 1, false));
    std::cout << "PASS: scheme cycling in both directions, pending reload, false release, held input, focus loss, stable release and retry\n";

    DeferredScheme deferred;
    auto t2 = Clock::time_point{} + 1s;
    int live = 1;
    int reloads = 0;
    // Exercise dozens of cycles while paused. No side effect is ever emitted
    // and twice-cycling removes the pending choice rather than stacking jobs.
    for (int i = 0; i < 100; ++i)
    {
        deferred.Select(live, SchemeTarget(deferred.Selected(live), i % 2 == 0,
                                           i % 2 != 0, false));
        t2 += 1s;
        assert(deferred.Selected(live) == (i % 2 == 0 ? 2 : 1));
        assert(deferred.TakeWhenReady(live, false, t2) == 0);
    }
    assert(deferred.Pending() == 0);
    // Resume after cancelling the selection: zero writes or reloads.
    for (int i = 0; i < 10; ++i)
    {
        t2 += 1s;
        assert(deferred.TakeWhenReady(live, true, t2) == 0);
    }

    // Last selection wins. Fifty-one edits still produce only one request.
    for (int i = 0; i < 51; ++i)
    {
        deferred.Select(live, SchemeTarget(deferred.Selected(live), false, true, false));
        t2 += 100ms;
        assert(deferred.TakeWhenReady(live, false, t2) == 0);
    }
    assert(deferred.Selected(live) == 2 && deferred.Pending() == 2);
    // Native menu exit, then reopened before gameplay settles: reset the timer.
    assert(!deferred.TakeWhenReady(live, true, t2));
    t2 += 249ms;
    assert(!deferred.TakeWhenReady(live, true, t2));
    t2 += 1ms;
    assert(!deferred.TakeWhenReady(live, false, t2));
    t2 += 10s; // map/menu/focus interruption cannot count as gameplay
    assert(!deferred.TakeWhenReady(live, false, t2));
    assert(!deferred.TakeWhenReady(live, true, t2));
    t2 += 249ms;
    assert(!deferred.TakeWhenReady(live, true, t2));
    t2 += 1ms;
    if (const int target = deferred.TakeWhenReady(live, true, t2))
    {
        assert(target == 2);
        ++reloads;
        live = target;
    }
    assert(deferred.Pending() == 0 && reloads == 1 && live == 2);
    for (int i = 0; i < 100; ++i)
    {
        t2 += 1s;
        assert(deferred.TakeWhenReady(live, true, t2) == 0);
    }
    // An external change to the selected scheme cancels the deferred write.
    deferred.Select(live, 1);
    assert(deferred.TakeWhenReady(1, false, t2) == 0);
    assert(deferred.Pending() == 0);
    std::cout << "PASS: single final selection, 100 cancelled cycles, 51 edits yielding one apply, no writes in menus, interrupted resume, and no duplicate apply\n";
}
