// Read-only gameplay reference: the two control sets documented in GInputSA's
// GAME CONTROLS FULL LIST.txt. This never changes CPad, GInput or gameplay settings.
#pragma once
#include <array>
#include <initializer_list>
#include "games/sa/ControllerState.h"

namespace parallax::sa::controller_layout
{
    using controller::Button;
    enum class Category { Movement, Actions, Combat, Radio };
    struct Binding
    {
        const char* label = "";
        Button first = Button::None;
        Button second = Button::None; // pressed together with first
    };
    struct Section
    {
        const char* title = "";
        Category category = Category::Actions;
        std::array<Binding, 8> rows{};
        std::size_t count = 0;
    };
    struct Layout
    {
        std::array<Section, 3> left{};
        std::array<Section, 3> right{};
    };
    constexpr Section Block(const char* title, Category category, std::initializer_list<Binding> bindings)
    {
        Section result{title, category};
        for (const auto& binding : bindings)
            result.rows[result.count++] = binding;
        return result;
    }

    constexpr Layout Make(bool vehicle, bool iv, bool southpaw, bool swapAim = false)
    {
        using B = Button;
        using C = Category;
        const B move = southpaw ? B::RightStickX : B::LeftStick;
        const B look = southpaw ? B::LeftStick : B::RightStickX;
        if (vehicle)
        {
            return {{
                Block("MOVEMENT", C::Movement, {
                    {"Steer", move},
                    {"Accelerate", iv ? B::RT : B::A},
                    {"Brake", iv ? B::LT : B::X},
                    {"Handbrake", iv ? B::A : B::RB},
                }),
                Block("ACTIONS", C::Actions, {
                    {"Exit Vehicle", B::Y},
                    {"Horn", B::LS},
                    {"Sub-Mission / Hydraulics", B::RS},
                    {"Change Camera / Replay (Hold)", B::Back},
                    {"Pause", B::Start},
                }),
                Block("COMBAT", C::Combat, {
                    {"Fire", B::B},
                    {"Secondary Fire", iv ? B::A : B::LB},
                }),
            }, {
                Block("CAMERA", C::Actions, {
                    {"Look Around / Move Turret", look},
                    {"Look Left", iv ? B::LB : B::LT},
                    {"Look Right", iv ? B::RB : B::RT},
                    {"Look Behind", B::LT, B::RT},
                }),
                Block("RADIO", C::Radio, {
                    {"Next Station / Track (Hold)", iv ? B::Right : B::Up},
                    {"Previous Station / Track (Hold)", iv ? B::Left : B::Down},
                }),
                Block("CONVERSATION", C::Actions, {
                    {"Answer No", iv ? B::Up : B::Left},
                    {"Answer Yes", iv ? B::Down : B::Right},
                }),
            }};
        }
        return {{
            Block("MOVEMENT", C::Movement, {
                {iv ? (swapAim ? "Move / Sniper Aim" : "Move / Sniper Zoom") : "Move / Aim", move},
                {iv ? (swapAim ? "Look / Sniper Zoom" : "Look Around / Aim") : "Look Around", look},
                {"Sprint", B::A},
                {"Jump", B::X},
                {"Crouch", B::LS},
            }),
            Block("ACTIONS", C::Actions, {
                {"Enter Vehicle", B::Y},
                {"Action / Phone / Stats", B::LB},
                {"Look Behind", B::RS},
                {"Change Camera / Replay (Hold)", B::Back},
                {"Pause", B::Start},
            }),
        }, {
            iv ? Block("COMBAT", C::Combat, {
                {"Aim", B::LT},
                {"Fire", B::RT},
                {"Melee / Reload Weapon", B::B},
                {"Previous Weapon", B::Left},
                {"Next Weapon", B::Right},
                {"Previous Target", B::LB},
                {"Next Target / Center Camera", B::RB},
            }) : Block("COMBAT", C::Combat, {
                {"Aim", B::RB},
                {"Fire", B::B},
                {"Secondary Fire / Center Camera", B::LB},
                {"Previous Weapon / Target", B::LT},
                {"Next Weapon / Target", B::RT},
                {"Sniper Zoom Out", B::LT},
                {"Sniper Zoom In", B::RT},
                {"Reload Weapon", B::LT, B::RT},
            }),
            Block("GANG / CONVERSATION", C::Actions, {
                {"Gang: Follow", iv ? B::A : B::Up, iv ? B::Up : B::None},
                {"Gang: Wait", iv ? B::A : B::Down, iv ? B::Down : B::None},
                {"Answer No", iv ? B::Up : B::Left},
                {"Answer Yes", iv ? B::Down : B::Right},
            }),
        }};
    }
}
