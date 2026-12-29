#include "games/sa/PausePressGate.h"
#include <cassert>
#include <iostream>

using parallax::sa::pause_menu::PausePressGate;

int main()
{
    PausePressGate gate;
    assert(!gate.Poll(false, false));
    assert(gate.Poll(true, true)); // initial START in gameplay
    assert(gate.Blocked());

    // The backdrop capture defers opening across multiple frames.
    for (int i = 0; i < 8; ++i)
        assert(!gate.Poll(false, true));
    gate.Block(); // the native menu has just opened, clearing CPad.
    assert(!gate.Poll(false, false)); // one false release from CPad clear
    assert(gate.Blocked());
    assert(!gate.Poll(true, true)); // delayed snapshot/native START edge
    for (int i = 0; i < 100; ++i)
        assert(!gate.Poll(false, true)); // holding START does not resume
    assert(gate.Blocked());

    // Native duplicate request keeps the gate blocked until it is drained.
    assert(!gate.Poll(false, false));
    assert(!gate.Poll(false, true));
    assert(!gate.Poll(false, false));
    assert(gate.Blocked());
    assert(!gate.Poll(false, false));
    assert(!gate.Blocked());

    // Deliberate second press resumes once; the close animation and native
    // transition cannot create another press on the way out.
    assert(gate.Poll(true, true));
    assert(!gate.Poll(true, true));
    gate.Block(); // resume completed
    assert(!gate.Poll(false, false)); // CPad clear
    assert(!gate.Poll(true, true));  // delayed raw or snapshot edge
    assert(!gate.Poll(false, true)); // old native START remains held
    assert(!gate.Poll(false, false));
    assert(!gate.Poll(false, false));
    assert(!gate.Blocked());
    assert(gate.Poll(true, true));   // next legitimate pause

    // Native Escape or startup request can initiate an opening even without
    // a controller edge; explicit Block still prevents a late START toggle.
    PausePressGate native;
    native.Block();
    assert(!native.Poll(false, true));
    assert(!native.Poll(true, true));
    assert(!native.Poll(false, false));
    assert(!native.Poll(false, false));
    assert(native.Poll(true, true));

    std::cout << "PASS: duplicate edges, CPad clear, delayed native requests, "
                 "held START, release/repress and repeated pause/resume\n";
}
