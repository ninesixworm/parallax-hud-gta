// Original ParallaxHUD palette, selected by the actual loaded SALF campaign.
#pragma once
#include <string_view>
#include "core/render/Color.h"
#include "games/sa/Campaign.h"

namespace parallax::sa::theme
{
    using render::Color;
    struct Palette
    {
        std::string_view title;
        Color panelTL, panelTR, panelBR, panelBL;
        Color backgroundDark, backgroundLight, shade, tab, slider, note, ink;
        bool saSilhouettes;
    };

    constexpr Color Hex(unsigned rgb) { return Color::FromHex(rgb); }
    constexpr Palette For(salf::Campaign campaign)
    {
        switch (campaign)
        {
        case salf::Campaign::LibertyCity:
            return {"III", Hex(0x344E65), Hex(0x496982).WithAlpha(236), Hex(0x263F56).WithAlpha(236),
                Hex(0x253746), Hex(0x304C64), Hex(0x6B91AB), Hex(0x101B25), Hex(0x334D67),
                Hex(0x91C8E6), Hex(0xD8ECFA), Hex(0x142333), false};
        case salf::Campaign::ViceCity:
            return {"VICE CITY", Hex(0x96305F), Hex(0xC44982).WithAlpha(236), Hex(0x742552).WithAlpha(236),
                Hex(0x451732), Hex(0x64234C), Hex(0xBE6094), Hex(0x311427), Hex(0x8A315F),
                Hex(0xFFA1CF), Hex(0xFFD2E7), Hex(0x39172D), false};
        default:
            return {"SAN ANDREAS", Hex(0x4F6C49), Hex(0x5E7E57).WithAlpha(236), Hex(0x33502F).WithAlpha(236),
                Hex(0x263D26), Hex(0x3A6138), Hex(0xA3BF8A), Hex(0x16201A), Hex(0x3F663C),
                Hex(0x9FD36E), Hex(0xD9F2B5), Hex(0x16201A), true};
        }
    }
}
