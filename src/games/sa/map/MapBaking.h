// Gets the scene file of the 3D map ready while the player is somewhere else.
//
// The mod can't bring the map along, because it consists of the shapes of the game. So the mod makes it from the player's
// own copy, once, in the background: while the start screen is open, and on during the game if there is no time to wait.
// Until then the stock map opens. The file is made again when the files of the game or the way to make it change.

#pragma once

#include <filesystem>
#include <optional>

#include "games/sa/Localization.h"

namespace parallax::sa::map_baking
{
    enum class Phase { Idle, Waiting, Checking, Baking, Ready, Unavailable, LowMemory, Disabled };
    void Install();
    Phase CurrentPhase();

    inline constexpr localization::Text kWaiting{"Switching maps…", "Changement de carte…", "Kartenwechsel…",
        "Cambio mappa…", "Cambiando mapa…", "Зміна карти…", "Смена карты…"};
    inline constexpr localization::Text kChecking{"Checking map cache…", "Vérification de la carte…", "Karte wird geprüft…",
        "Verifica della mappa…", "Comprobando mapa…", "Перевірка карти…", "Проверка карты…"};
    inline constexpr localization::Text kReady{"Map cache ready", "Carte prête", "Kartencache bereit",
        "Mappa pronta", "Mapa listo", "Карта готова", "Карта готова"};
    inline constexpr localization::Text kUnavailable{"3D map unavailable; using stock map", "Carte 3D indisponible", "3D-Karte nicht verfügbar",
        "Mappa 3D non disponibile", "Mapa 3D no disponible", "3D-карта недоступна", "3D-карта недоступна"};
    inline constexpr localization::Text kLowMemory{"Not enough memory for the 3D map", "Mémoire insuffisante pour la carte 3D", "Zu wenig Speicher für die 3D-Karte",
        "Memoria insufficiente per la mappa 3D", "Memoria insuficiente para el mapa 3D", "Недостатньо пам’яті для 3D-карти", "Недостаточно памяти для 3D-карты"};
    inline constexpr localization::Text kDisabled{"3D map disabled", "Carte 3D désactivée", "3D-Karte deaktiviert",
        "Mappa 3D disattivata", "Mapa 3D desactivado", "3D-карту вимкнено", "3D-карта отключена"};

    // The finished file. Nothing as long as there is none.
    std::optional<std::filesystem::path> SceneFile();

    // From 0 to 1 while the file is being made.
    std::optional<float> Progress();

    // What the player reads beside the progress.
    inline constexpr localization::Text kLabel{"Preparing the map", "Préparation de la carte", "Karte wird vorbereitet",
                                               "Preparazione della mappa", "Preparando el mapa", "Карта готується",
                                               "Карта готовится"};
}
