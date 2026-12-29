// What the player can choose about the mod itself. The game's settings file has no room for it, so it has a file of
// its own: ParallaxHUD/settings.json.

#pragma once

namespace parallax::sa::mod_settings
{
    // The language of the mod's own texts. The game's own setting doesn't know Ukrainian and Russian.
    enum class Menus
    {
        LikeGame,
        English,
        Ukrainian,
        Russian,
    };
    Menus MenuLanguage();
    void SetMenuLanguage(Menus language);

    // The map hides the places where the player has never been.
    int MapResolution();
    void SetMapResolution(int value);
    bool MapPerformance();
    void SetMapPerformance(bool on);

    bool MapFog();
    void SetMapFog(bool on);

    // The map shows the territories of the gangs.
    bool MapTerritories();
    void SetMapTerritories(bool on);
}
