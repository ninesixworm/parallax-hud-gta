#pragma once
#include "games/sa/CampaignTheme.h"
#include "games/sa/Salf.h"

namespace parallax::sa::theme
{
    inline Palette Current() { return For(salf::Active()); }
}
