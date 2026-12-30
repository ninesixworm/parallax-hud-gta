// Map source paths relative to the San Andreas executable; the installation folder can have any name.
#pragma once

#include "core/files/Level.h"
#include "games/sa/Campaign.h"

namespace parallax::sa::salf
{
    inline std::optional<files::LevelSource> Source(Campaign title, const std::filesystem::path& saRoot)
    {
        switch (title)
        {
        case Campaign::SanAndreas:
            return files::LevelSource{saRoot};
        case Campaign::LibertyCity:
            return files::LevelSource{(saRoot / "update" / "gta3").lexically_normal(),
                files::GameLayout::LibertyCity, "data/gta3.dat", "models/gta3.img"};
        case Campaign::ViceCity:
            return files::LevelSource{(saRoot / "update" / "gtavc").lexically_normal(),
                files::GameLayout::ViceCity, "data/gta_vc.dat", "models/gta3.img"};
        default:
            return std::nullopt;
        }
    }
}
