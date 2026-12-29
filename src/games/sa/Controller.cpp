#include "games/sa/Controller.h"

#include <CPad.h>
#include <CMenuManager.h>
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iterator>

#include "core/Input.h"
#include "core/Log.h"

namespace parallax::sa::controller
{
    namespace
    {
        // GInput 1.11 public binary interface. Keep virtual order and ABI identical to the
        // published API (GetGInputInterface, optionally ordinal 1). No dependency on a specific
        // GInput installation path, no LoadLibrary, and no hooked/synthesized game input.
        enum class Event : int { FetchGeneralSettings = 6, FetchPadSettings = 7 };
        struct GeneralSettings
        {
            DWORD cbSize;
            bool DisableOnFocusLost : 1;
            bool Vibration : 1;
            bool CheatsFromPad : 1;
            bool GuideLaunchesOverlay : 1;
            bool ApplyMissionSpecificFixes : 1;
            bool ApplyGXTFixes : 1;
            bool PlayStationButtons : 1;
            bool MapPadOneToPadTwo : 1;
            bool FreeAim : 1;
        };
        static_assert(sizeof(GeneralSettings) == 8);
struct PadSettings
{
	DWORD		cbSize;		// Fill with sizeof(PadSettings)

	BYTE		ControlsSet	: 4;
	bool		Southpaw : 1;
	bool		SAStyleSniperZoom : 1;
	bool		SwapSticksDuringAiming : 1;
	bool		DrivebyWithAnalog : 1;
	bool		HotkeyToDriveby : 1;
	bool		InvertLook : 1;

	bool		InvertLeftXAxis : 1;
	bool		InvertLeftYAxis : 1;
	bool		SwapLeftAxes : 1;
	float		LeftStickDeadzone;
	float		LeftStickSensitivity;

	bool		InvertRightXAxis : 1;
	bool		InvertRightYAxis : 1;
	bool		SwapRightAxes : 1;
	float		RightStickDeadzone;
	float		RightStickSensitivity;

	float		FaceButtonsSensitivity;
	float		SixaxisSensitivity;
	bool		SixaxisReloading : 1;
	bool		SixaxisCarSteering : 1;
	bool		SixaxisBikeSteering : 1;
	bool		SixaxisBoatSteering : 1;
	bool		SixaxisHeliSteering : 1;
	bool		SixaxisPlaneSteering : 1;
	bool		SixaxisHydraulics : 1;
};


        class IGInputPad
        {
        protected:
            virtual ~IGInputPad() = default;
        public:
            virtual bool IsPadConnected() const = 0;
            virtual bool HasPadInHands() const = 0;
            virtual int GetVersion() const = 0;
            virtual void* SendEvent(Event event, void* param) = 0;
            virtual void* SendConstEvent(Event event, void* param) const = 0;
        };
        using GetInterface = IGInputPad* (__cdecl*)();

        struct State
        {
            Snapshot buttons;
            SchemeSwitchGate schemeGate;
            IGInputPad* api = nullptr;
            HMODULE module = nullptr;
            Clock::time_point nextProbe{}, nextSettings{};
            bool focused = false;
            bool connected = false;
            bool pad = false;
            bool ps = false;
            int scheme = 0;
            int requestedScheme = 0;
            SchemeChange schemeStatus = SchemeChange::Idle;
            Clock::time_point schemeDeadline{}, schemeUiUntil{};
            bool southpaw = false;
            bool swapAim = false;
            float lx = 0, ly = 0, rx = 0, ry = 0;
        };
        State& All()
        {
            static State state;
            return state;
        }
        void FindGInput(State& state, Clock::time_point now)
        {
            if (state.api || now < state.nextProbe)
                return;
            state.nextProbe = now + std::chrono::seconds(1);
            const HMODULE module = GetModuleHandleW(L"GInputSA.asi");
            if (!module)
                return;
            auto get = reinterpret_cast<GetInterface>(GetProcAddress(module, "GetGInputInterface"));
            if (!get)
                get = reinterpret_cast<GetInterface>(GetProcAddress(module, MAKEINTRESOURCEA(1)));
            if (!get)
                return;
            // Pin the provider for the lifetime of this game process; call only from the game
            // thread, not during DLL initialization. GInput owns the interface object.
            HMODULE pinned = nullptr;
            if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                                   reinterpret_cast<LPCWSTR>(get), &pinned))
                return;
            if (auto* pad = get())
            {
                state.module = pinned;
                state.api = pad;
                log::Info("GInput API attached (version 0x{:X})", pad->GetVersion());
            }
        }
        std::filesystem::path GInputIni(HMODULE module)
        {
            // GInputSA 1.11 derives its INI name from its own DLL filename,
            // including when loaded from a subfolder by an ASI loader.
            wchar_t name[32768]{};
            const DWORD length = GetModuleFileNameW(module, name, static_cast<DWORD>(std::size(name)));
            if (!length || length >= std::size(name))
                return {};
            return std::filesystem::path(name).replace_extension(L".ini");
        }

        bool FetchPadSettings(State& state)
        {
            PadSettings settings{};
            settings.cbSize = sizeof(settings);
            SetLastError(ERROR_SUCCESS);
            state.api->SendConstEvent(Event::FetchPadSettings, &settings);
            if (GetLastError() != ERROR_SUCCESS || (settings.ControlsSet != 1 && settings.ControlsSet != 2))
                return false;
            state.scheme = settings.ControlsSet;
            state.southpaw = settings.Southpaw;
            state.swapAim = settings.SwapSticksDuringAiming;
            if (state.requestedScheme && state.scheme == state.requestedScheme)
            {
                state.requestedScheme = 0;
                state.schemeStatus = SchemeChange::Idle;
                state.schemeUiUntil = Clock::now() + std::chrono::seconds(2);
                log::Info("GInput: live control scheme confirmed as {}", state.scheme);
            }
            return true;
        }

        float Axis(short raw)
        {
            // Additional small deadzone protects the menu from drift even if the game's
            // GInput deadzone is configured very low.
            const float x = std::clamp(static_cast<float>(raw) / 128.0f, -1.0f, 1.0f);
            constexpr float dead = 0.16f;
            if (std::abs(x) <= dead)
                return 0.0f;
            return std::copysign((std::abs(x) - dead) / (1.0f - dead), x);
        }
        bool KeyboardOrMouseUsed()
        {
            if (input::Wheel() != 0.0f)
                return true;
            for (int k = 1; k < 256; ++k)
                if (input::Pressed(k))
                    return true;
            const auto& mouse = CPad::NewMouseControllerState;
            return std::abs(mouse.x) > 1.0f || std::abs(mouse.y) > 1.0f;
        }
    }

    void Update()
    {
        auto& s = All();
        const auto time = Clock::now();
        FindGInput(s, time);
        if (s.api && time >= s.nextSettings)
        {
            s.nextSettings = time + (s.requestedScheme ? std::chrono::milliseconds(150)
                                                       : std::chrono::milliseconds(1000));
            GeneralSettings settings{};
            settings.cbSize = sizeof(settings);
            SetLastError(ERROR_SUCCESS);
            s.api->SendConstEvent(Event::FetchGeneralSettings, &settings);
            if (GetLastError() == ERROR_SUCCESS)
                s.ps = settings.PlayStationButtons;
            FetchPadSettings(s);
            if (s.requestedScheme && s.schemeStatus == SchemeChange::Applying && time >= s.schemeDeadline)
            {
                s.schemeStatus = SchemeChange::NeedsFocus;
                log::Warning("GInput: scheme saved, waiting for the next genuine focus reload");
            }
        }

        const bool focused = input::WindowFocused();
        const bool connected = s.api ? s.api->IsPadConnected() : true;
        // Native fallback is restricted to the front end. In the world, NewState can contain
        // keyboard-generated gameplay buttons; only GInput can reliably identify that source.
        const bool physical = s.api ? connected && s.api->HasPadInHands() : FrontEndMenuManager.m_bMenuActive;
        const auto* pad = CPad::GetPad(0);
        const CControllerState empty{};
        const auto& v = pad && physical ? pad->NewState : empty;
        s.lx = Axis(v.LeftStickX);
        s.ly = Axis(v.LeftStickY);
        s.rx = Axis(v.RightStickX);
        s.ry = Axis(v.RightStickY);
        Buttons next{};
        auto set = [&](Button b, bool held) { next[Index(b)] = held; };
        set(Button::A, v.ButtonCross != 0);
        set(Button::B, v.ButtonCircle != 0);
        set(Button::X, v.ButtonSquare != 0);
        set(Button::Y, v.ButtonTriangle != 0);
        set(Button::LB, v.LeftShoulder1 != 0);
        set(Button::RB, v.RightShoulder1 != 0);
        set(Button::LT, v.LeftShoulder2 > 30);
        set(Button::RT, v.RightShoulder2 > 30);
        set(Button::LS, v.ShockButtonL != 0);
        set(Button::RS, v.ShockButtonR != 0);
        set(Button::Start, v.Start != 0);
        set(Button::Back, v.Select != 0);
        set(Button::Up, v.DPadUp != 0);
        set(Button::Down, v.DPadDown != 0);
        set(Button::Left, v.DPadLeft != 0);
        set(Button::Right, v.DPadRight != 0);
        // Hysteresis: a stick needs more deflection to start than to maintain a repeat.
        const auto limit = [&](Button b) { return s.buttons.Down(b) ? 0.32f : 0.48f; };
        set(Button::NavUp, v.DPadUp || s.ly < -limit(Button::NavUp));
        set(Button::NavDown, v.DPadDown || s.ly > limit(Button::NavDown));
        set(Button::NavLeft, v.DPadLeft || s.lx < -limit(Button::NavLeft));
        set(Button::NavRight, v.DPadRight || s.lx > limit(Button::NavRight));

        if (focused)
        {
            if (s.api)
            {
                // The focus reload can temporarily clear GInput's last-input flag.
                // Keep the controller artwork visible while applying a pad change,
                // unless the user actually switches to mouse/keyboard.
                const bool keepPad = s.pad && connected && time < s.schemeUiUntil && !KeyboardOrMouseUsed();
                s.pad = physical || keepPad;
            }
            else if (KeyboardOrMouseUsed())
                s.pad = false;
            else if (std::ranges::any_of(next, [](bool down) { return down; }) || s.rx != 0 || s.ry != 0)
                s.pad = physical;
        }
        // Focus regain and reconnect must not turn already-held buttons into new presses.
        if (focused && (!s.focused || !s.connected))
            s.buttons.SuppressHeld(next);
        s.buttons.Update(next, focused && physical && s.pad, time);
        // Observe the raw navigation state, not only its press edges. GInput's
        // reload can clear CPad or its device-in-hands flag for a few frames.
        const bool schemeHeld = next[Index(Button::NavLeft)] || next[Index(Button::NavRight)] ||
                                next[Index(Button::A)] || input::IsDown(VK_LEFT) ||
                                input::IsDown(VK_RIGHT) || input::IsDown(VK_RETURN);
        s.schemeGate.Observe(focused && connected && physical && pad != nullptr, schemeHeld,
                             s.requestedScheme != 0, time);
        s.focused = focused;
        s.connected = connected;
        if (!focused || !physical || !s.pad)
            s.lx = s.ly = s.rx = s.ry = 0;
    }

    void Consume() { All().buttons.Consume(); }
    bool UsingPad() { return All().pad; }
    bool PlayStationButtons() { return All().ps; }
    bool Down(Button b) { return All().buttons.Down(b); }
    bool Pressed(Button b) { return All().buttons.Pressed(b); }
    bool Repeat(Button b) { return All().buttons.Repeat(b); }
    float LeftX() { return All().lx; }
    float LeftY() { return All().ly; }
    float RightX() { return All().rx; }
    float RightY() { return All().ry; }

    int Scheme() { return All().scheme; }
    int RequestedScheme() { return All().requestedScheme; }
    SchemeChange SchemeStatus() { return All().schemeStatus; }

    bool SetScheme(int scheme)
    {
        auto& s = All();
        if ((scheme != 1 && scheme != 2) || !s.api || !s.module || !s.scheme)
            return false;
        // Do not rewrite the active scheme, replace an in-flight request, or
        // accept a new write until the previous reload and stable release.
        if (!s.schemeGate.TryBegin(s.scheme, scheme, s.requestedScheme != 0))
            return false;

        // The public GInput interface has no write event. Set only the Pad1 INI key,
        // then use its documented WM_SETFOCUS reload path. Never patch GInput's
        // runtime memory or lie about the live bindings while waiting for a reload.
        const auto path = GInputIni(s.module);
        const auto fail = [&]()
        {
            s.schemeStatus = SchemeChange::Failed;
            log::Warning("GInput: could not save control scheme to its existing INI");
            return false;
        };
        if (path.empty())
            return fail();
        const DWORD attrs = GetFileAttributesW(path.c_str());
        if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY))
            return fail();
        if (GetPrivateProfileIntW(L"GInput", L"MapPadOneToPadTwo", 0, path.c_str()) != 0)
        {
            // Split-player remapping is intentionally not edited by the single-player UI.
            log::Warning("GInput: scheme switching unavailable with MapPadOneToPadTwo enabled");
            s.schemeStatus = SchemeChange::Failed;
            return false;
        }
        // Preserve a one-time original backup; don't overwrite the user's backup.
        auto backup = path;
        backup += L".parallaxhud.bak";
        if (!CopyFileW(path.c_str(), backup.c_str(), TRUE))
        {
            const DWORD error = GetLastError();
            if (error != ERROR_FILE_EXISTS && error != ERROR_ALREADY_EXISTS)
                return fail();
        }
        if (!WritePrivateProfileStringW(L"Pad1", L"ControlsSet", scheme == 1 ? L"1" : L"2", path.c_str()))
            return fail();

        s.requestedScheme = scheme;
        s.schemeStatus = SchemeChange::Applying;
        s.schemeDeadline = Clock::now() + std::chrono::seconds(2);
        s.schemeUiUntil = s.schemeDeadline;
        s.nextSettings = {};
        // Post to the game's own focused window, not the desktop or arbitrary apps.
        // Posting avoids recursively entering the game's window procedure from a menu callback.
        // GInput's 1.11 WM_SETFOCUS handler rereads the INI and reapplies settings.
        HWND window = GetForegroundWindow();
        DWORD pid = 0;
        if (window)
            GetWindowThreadProcessId(window, &pid);
        if (!window || pid != GetCurrentProcessId() || !PostMessageW(window, WM_SETFOCUS, 0, 0))
            s.schemeStatus = SchemeChange::NeedsFocus;
        log::Info("GInput: saved ControlsSet={} to {}; waiting for live confirmation", scheme, log::ToUtf8(path));
        return true;
    }
    bool Southpaw() { return All().southpaw; }
    bool SwapAim() { return All().swapAim; }
    Button MenuButton(int key)
    {
        switch (key)
        {
        case VK_RETURN: return Button::A;
        case VK_ESCAPE: case VK_BACK: return Button::B;
        case VK_DELETE: return Button::X;
        case 'R': return Button::Y;
        case 'Z': return Button::Y;
        case 'L': return Button::X;
        case 'N': return Button::Y;
        case 'Q': return Button::LB;
        case 'E': return Button::RB;
        case VK_UP: return Button::NavUp;
        case VK_DOWN: return Button::NavDown;
        case VK_LEFT: return Button::NavLeft;
        case VK_RIGHT: return Button::NavRight;
        default: return Button::None;
        }
    }
    bool MenuPressed(int key) { return input::Pressed(key) || Pressed(MenuButton(key)); }
    bool MenuRepeat(int key) { return input::PressedOrRepeated(key) || Repeat(MenuButton(key)); }
}
