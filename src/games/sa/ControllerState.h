// Platform-independent button edges and repeats for the ParallaxHUD menus.
#pragma once
#include <array>
#include <chrono>
#include <cstddef>

namespace parallax::sa::controller
{
    enum class Button { A, B, X, Y, LB, RB, LT, RT, LS, RS, Start, Back, Up, Down, Left, Right,
                        NavUp, NavDown, NavLeft, NavRight, RightStickX, RightStickY, LeftStick, Count, None = Count };
    constexpr std::size_t Count = static_cast<std::size_t>(Button::Count);
    constexpr std::size_t Index(Button b) { return static_cast<std::size_t>(b); }
    using Buttons = std::array<bool, Count>;
    using Clock = std::chrono::steady_clock;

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
