#pragma once

namespace parallax::sa::pause_menu
{
    // One pause action per physical press. CPad is cleared on frontend transitions;
    // require consecutive quiet samples from BOTH input paths before rearming.
    // This is not a time-based cooldown: holding START never rearms the gate.
    class PausePressGate
    {
    public:
        constexpr void Block()
        {
            blocked_ = true;
            quietSamples_ = 0;
        }

        // Called once from CheckForMenuClosing, after the game's pad update.
        // occupied includes old/new pad state, the earlier input snapshot and
        // outstanding frontend requests. A stale edge cannot rearm the gate.
        constexpr bool Poll(bool edge, bool occupied)
        {
            if (blocked_)
            {
                if (edge || occupied)
                    quietSamples_ = 0;
                else if (++quietSamples_ >= 2)
                    blocked_ = false;
                return false;
            }
            if (!edge)
                return false;
            Block();
            return true;
        }

        constexpr bool Blocked() const { return blocked_; }

    private:
        bool blocked_ = false;
        int quietSamples_ = 0;
    };
}
