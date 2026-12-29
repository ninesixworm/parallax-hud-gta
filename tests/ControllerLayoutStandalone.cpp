// Build: g++ -std=c++20 -Isrc tests/ControllerLayoutStandalone.cpp -o /tmp/layout && /tmp/layout
#include "games/sa/ControllerLayout.h"
#include <cassert>
#include <iostream>
#include <string_view>
using namespace parallax::sa::controller_layout;
using B = Button;
constexpr Binding Find(const Layout& layout, std::string_view label)
{
    for (const auto* column : {&layout.left, &layout.right})
        for (const auto& section : *column)
            for (std::size_t i = 0; i < section.count; ++i)
                if (section.rows[i].label == label)
                    return section.rows[i];
    return {};
}
static_assert(Find(Make(false,false,false), "Fire").first == B::B);
static_assert(Find(Make(false,true,false), "Fire").first == B::RT);
static_assert(Find(Make(true,false,false), "Accelerate").first == B::A);
static_assert(Find(Make(true,true,false), "Accelerate").first == B::RT);
static_assert(Find(Make(true,true,false), "Handbrake").first == B::A);
static_assert(Find(Make(false,false,false), "Reload Weapon").second == B::RT);
static_assert(Find(Make(false,true,false), "Gang: Follow").first == B::A);
static_assert(Find(Make(false,true,false), "Gang: Follow").second == B::Up);
static_assert(Find(Make(true,true,true), "Steer").first == B::RightStickX);
static_assert(Find(Make(false,true,true,true), "Move / Sniper Aim").first == B::RightStickX);
int main()
{
    for (bool vehicle : {false,true})
        for (bool iv : {false,true})
            for (bool southpaw : {false,true})
            {
                const auto layout = Make(vehicle,iv,southpaw);
                for (const auto* column : {&layout.left, &layout.right})
                {
                    float y = 306.0f;
                    for (const auto& section : *column)
                    {
                        if (!section.count) continue;
                        assert(section.count <= section.rows.size());
                        y += 34.0f + section.count * 41.0f + 14.0f;
                        for (std::size_t i=0; i<section.count; ++i)
                        {
                            const auto& row = section.rows[i];
                            assert(*row.label && row.first != B::None);
                            assert(row.second == B::None || row.second != row.first);
                        }
                    }
                    assert(y <= 945.0f); // stays above the bottom prompt row
                }
            }
    std::cout << "PASS: Classic and IV layouts, on-foot and vehicle, southpaw, combos, row bounds\n";
}
