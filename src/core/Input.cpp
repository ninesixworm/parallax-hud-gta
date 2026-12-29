#include "core/Input.h"
#include "games/sa/Controller.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <array>
#include <chrono>
#include <string>

namespace parallax::input
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        // Auto-repeat timing, close to the Windows keyboard defaults.
        constexpr auto kRepeatDelay = std::chrono::milliseconds(400);
        constexpr auto kRepeatInterval = std::chrono::milliseconds(70);

        constexpr int kKeyCount = 256;

        struct State
        {
            std::array<bool, kKeyCount> down{};
            std::array<bool, kKeyCount> pressed{};
            std::array<bool, kKeyCount> repeated{};
            std::array<bool, kKeyCount> released{};
            std::array<Clock::time_point, kKeyCount> nextRepeat{};
            bool focused = false;
            HHOOK messageHook = nullptr;
            int wheelUnits = 0; // since the last Update()
            float wheel = 0.0f;
            bool collectText = false;
            std::wstring typing; // since the last Update()
            std::string typed;   // in the frame before it, in UTF-8
        };

        // A function-local static, constructed on first use (see Log.cpp for why).
        State& Keys()
        {
            static State state;
            return state;
        }

        // The game's own record of the wheel can stay at its last value for many frames, for example when the player
        // sits at another computer and works over a remote desktop. Windows sends one message for one movement, so the
        // messages of the game's window are counted instead.
        void CountWheel(const MSG& message)
        {
            Keys().wheelUnits += GET_WHEEL_DELTA_WPARAM(message.wParam);
        }

        // Finds the letters of a key. The game's window doesn't use Unicode: Windows would turn letters that are
        // missing in the system's own code page into question marks before the window gets them.
        void CollectLetters(const MSG& message)
        {
            std::array<BYTE, kKeyCount> keyboard{};
            if (!GetKeyboardState(keyboard.data()))
            {
                return;
            }
            // Without this flag the call would swallow an accent that waits for its letter.
            constexpr UINT kLeaveStateAlone = 1 << 2;
            std::array<wchar_t, 8> letters{};
            const UINT scanCode = (message.lParam >> 16) & 0xFF;
            const int count = ToUnicodeEx(static_cast<UINT>(message.wParam), scanCode, keyboard.data(), letters.data(),
                                          static_cast<int>(letters.size()), kLeaveStateAlone, GetKeyboardLayout(0));
            const int repeats = LOWORD(message.lParam); // of a key that is held down
            for (int i = 0; i < repeats * count; ++i)
            {
                const wchar_t letter = letters[static_cast<std::size_t>(i % count)];
                if (letter >= L' ' && letter != 0x7F) // the rest are Enter, Backspace, Ctrl+A and so on
                {
                    Keys().typing += letter;
                }
            }
        }

        LRESULT CALLBACK ReadMessage(int code, WPARAM removed, LPARAM pointer)
        {
            const MSG& message = *reinterpret_cast<const MSG*>(pointer);
            if (code == HC_ACTION && (removed & PM_REMOVE) != 0)
            {
                if (message.message == WM_MOUSEWHEEL)
                {
                    CountWheel(message);
                }
                else if (message.message == WM_KEYDOWN && Keys().collectText)
                {
                    CollectLetters(message);
                }
            }
            return CallNextHookEx(nullptr, code, removed, pointer);
        }

        std::string ToUtf8(const std::wstring& text)
        {
            const int length = static_cast<int>(text.size());
            std::string result(text.size() * 3, '\0'); // no letter takes more
            const int size = length == 0 ? 0
                                         : WideCharToMultiByte(CP_UTF8, 0, text.data(), length, result.data(),
                                                               static_cast<int>(result.size()), nullptr, nullptr);
            result.resize(static_cast<std::size_t>(size));
            return result;
        }

        bool IsValid(int key)
        {
            return key > 0 && key < kKeyCount;
        }

        bool IsOurWindowInFront()
        {
            const HWND window = GetForegroundWindow();
            if (!window)
            {
                return false;
            }
            DWORD processId = 0;
            GetWindowThreadProcessId(window, &processId);
            return processId == GetCurrentProcessId();
        }
    }

    void Update()
    {
        State& keys = Keys();
        const bool focused = IsOurWindowInFront();
        // On the frame the window comes back to the front, keys that are already held (Alt from
        // Alt+Tab, say) count as held, not as new presses.
        const bool regainedFocus = focused && !keys.focused;
        keys.focused = focused;

        if (!keys.messageHook)
        {
            // The game reads its messages in the thread that also calls this.
            keys.messageHook = SetWindowsHookExW(WH_GETMESSAGE, ReadMessage, nullptr, GetCurrentThreadId());
        }
        keys.wheel = focused ? static_cast<float>(keys.wheelUnits) / WHEEL_DELTA : 0.0f;
        keys.wheelUnits = 0;
        keys.typed = ToUtf8(keys.typing);
        keys.typing.clear();

        const Clock::time_point now = Clock::now();
        for (int key = 1; key < kKeyCount; ++key)
        {
            const bool isDown = focused && (GetAsyncKeyState(key) & 0x8000) != 0;
            const bool wasDown = keys.down[key];
            keys.down[key] = isDown;
            keys.pressed[key] = isDown && !wasDown && !regainedFocus;
            keys.repeated[key] = false;
            // Losing the window's focus is not letting go of the key.
            keys.released[key] = focused && wasDown && !isDown;

            if (keys.pressed[key])
            {
                keys.nextRepeat[key] = now + kRepeatDelay;
            }
            else if (isDown && wasDown && now >= keys.nextRepeat[key])
            {
                keys.repeated[key] = true;
                keys.nextRepeat[key] = now + kRepeatInterval;
            }
        }
    }

    bool IsDown(int key)
    {
        return IsValid(key) && Keys().down[key];
    }

    bool Pressed(int key)
    {
        return IsValid(key) && Keys().pressed[key];
    }

    bool PressedOrRepeated(int key)
    {
        return IsValid(key) && (Keys().pressed[key] || Keys().repeated[key]);
    }

    bool Released(int key)
    {
        return IsValid(key) && Keys().released[key];
    }

    float Wheel()
    {
        return Keys().wheel;
    }

    void CollectText(bool on)
    {
        State& keys = Keys();
        keys.collectText = on;
        keys.typing.clear();
        keys.typed.clear();
    }

    std::string_view TypedText()
    {
        return Keys().typed;
    }

    void Consume()
    {
        State& keys = Keys();
        keys.pressed.fill(false);
        keys.repeated.fill(false);
        keys.released.fill(false);
        keys.wheel = 0.0f;
        keys.typed.clear();
        sa::controller::Consume();
    }

    bool WindowFocused()
    {
        return Keys().focused;
    }
}
