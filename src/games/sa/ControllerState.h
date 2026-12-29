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

    // Require a real release between preview changes. Browsing is entirely local,
    // so a short neutral interval is enough; a pending live reload still blocks
    // changes. Do not affect held-repeat navigation elsewhere.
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
            else if (now - *neutralSince_ >= std::chrono::milliseconds(90))
            {
                locked_ = false;
                neutralSince_.reset();
            }
        }

    private:
        bool locked_ = false;
        std::optional<Clock::time_point> neutralSince_;
    };

    // Exactly one deferred final selection, not a FIFO of button presses.
    // Choosing the live scheme again cancels the edit. The only consumer is the
    // gameplay update, after a continuously safe interval outside all menus.
    class DeferredScheme
    {
    public:
        int Selected(int live) const { return target_ != 0 ? target_ : live; }
        int Pending() const { return target_; }

        void Select(int live, int target)
        {
            if ((live != 1 && live != 2) || (target != 1 && target != 2)) return;
            target_ = live == target ? 0 : target;
            readySince_.reset();
        }

        int TakeWhenReady(int live, bool gameplayReady, Clock::time_point now)
        {
            if (!target_) return 0;
            if (target_ == live)
            {
                Select(live, live);
                return 0;
            }
            if (!gameplayReady || (live != 1 && live != 2))
            {
                readySince_.reset();
                return 0;
            }
            if (!readySince_) readySince_ = now;
            if (now - *readySince_ < std::chrono::milliseconds(250)) return 0;
            const int target = target_;
            target_ = 0;
            readySince_.reset();
            return target;
        }

    private:
        int target_ = 0;
        std::optional<Clock::time_point> readySince_;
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
