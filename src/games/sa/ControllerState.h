// Platform-independent button edges and repeats for the ParallaxHUD menus.
#pragma once
#include <array>
#include <chrono>
#include <cstddef>
#include <optional>

namespace parallax::sa::controller
{
    enum class Button { A, B, X, Y, LB, RB, LT, RT, LS, RS, Start, Back, Up, Down, Left, Right,
                        NavUp, NavDown, NavLeft, NavRight, RightStickX, RightStickY, LeftStick, Count, None = Count };
    constexpr std::size_t Count = static_cast<std::size_t>(Button::Count);
    constexpr std::size_t Index(Button b) { return static_cast<std::size_t>(b); }
    using Buttons = std::array<bool, Count>;
    using Clock = std::chrono::steady_clock;

    // Either direction or A cycles the two schemes once per accepted press.
    // Simultaneous opposing directions do nothing.
    constexpr int SchemeTarget(int live, bool left, bool right, bool accept)
    {
        if (live != 1 && live != 2) return 0;
        if (left && right) return 0;
        return (left || right || accept) ? (live == 1 ? 2 : 1) : 0;
    }

    // GInput reinitializes its pad state during a scheme reload. A single false
    // release (or dropped device ownership) must not rearm the scheme selector.
    // Keep this independent of screen lifetime, and do not affect menu repeats.
    class SchemeSwitchGate
    {
    public:
        bool TryBegin(int live, int target, bool pending)
        {
            if (locked_ || pending || (live != 1 && live != 2) ||
                (target != 1 && target != 2) || live == target)
                return false;
            locked_ = true;
            neutralSince_.reset();
            return true;
        }

        void Observe(bool reliable, bool held, bool pending, Clock::time_point now)
        {
            if (!locked_) return;
            if (!reliable || held || pending)
            {
                neutralSince_.reset();
                return;
            }
            if (!neutralSince_)
                neutralSince_ = now;
            else if (now - *neutralSince_ >= std::chrono::milliseconds(250))
            {
                locked_ = false;
                neutralSince_.reset();
            }
        }

    private:
        bool locked_ = false;
        std::optional<Clock::time_point> neutralSince_;
    };

    class Snapshot
    {
    public:
        void Update(const Buttons& next, bool active, Clock::time_point now)
        {
            for (std::size_t i = 0; i < Count; ++i)
            {
                const bool held = active && next[i];
                const bool old = down_[i];
                pressed_[i] = held && !old && !blocked_[i];
                repeated_[i] = false;
                if (!held)
                {
                    blocked_[i] = false;
                }
                else if (!old)
                {
                    nextRepeat_[i] = now + std::chrono::milliseconds(400);
                }
                else if (!blocked_[i] && now >= nextRepeat_[i])
                {
                    repeated_[i] = true;
                    nextRepeat_[i] = now + std::chrono::milliseconds(70);
                }
                down_[i] = held;
            }
        }
        void SuppressHeld(const Buttons& buttons)
        {
            blocked_ = buttons;
        }
        void Consume()
        {
            pressed_.fill(false);
            repeated_.fill(false);
            // A held button must be released before it can act on a new screen.
            blocked_ = down_;
        }
        bool Down(Button b) const { return Index(b) < Count && down_[Index(b)]; }
        bool Pressed(Button b) const { return Index(b) < Count && pressed_[Index(b)]; }
        bool Repeat(Button b) const { return Index(b) < Count && (Pressed(b) || repeated_[Index(b)]); }
    private:
        Buttons down_{}, pressed_{}, repeated_{}, blocked_{};
        std::array<Clock::time_point, Count> nextRepeat_{};
    };
}
