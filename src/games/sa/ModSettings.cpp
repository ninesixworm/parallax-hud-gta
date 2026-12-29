#include "games/sa/ModSettings.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <ios>
#include <string>
#include <string_view>

#include "core/Log.h"
#include "core/Module.h"

namespace parallax::sa::mod_settings
{
    namespace
    {
        using nlohmann::json;

        struct Settings
        {
            bool mapFog = true;
            bool mapPerformance = true;
            int mapResolution = 1;
            bool mapTerritories = true;
            Menus menuLanguage = Menus::LikeGame;
        };

        // How the file names the languages, in the order of Menus. The first one isn't written.
        constexpr std::array<std::string_view, 4> kLanguages{"", "en", "uk", "ru"};

        std::filesystem::path File()
        {
            return AssetDirectory() / "settings.json";
        }

        Settings Load()
        {
            Settings settings;
            std::ifstream file(File());
            if (!file)
            {
                return settings; // the player has never changed anything
            }
            const json root = json::parse(file, nullptr, false);
            if (!root.is_object())
            {
                log::Warning("settings.json is damaged: ignored");
                return settings;
            }
            const auto read = [&root](const char* name, bool& value)
            {
                if (const auto found = root.find(name); found != root.end() && found->is_boolean())
                {
                    value = found->get<bool>();
                }
            };
            read("mapFog", settings.mapFog);
            read("mapPerformance", settings.mapPerformance);
            if (const auto it = root.find("mapResolution"); it != root.end() && it->is_number_integer())
                settings.mapResolution = std::clamp(it->get<int>(), 0, 3);
            else if (!settings.mapPerformance) settings.mapResolution = 3;
            read("mapTerritories", settings.mapTerritories);
            if (const auto found = root.find("menuLanguage"); found != root.end() && found->is_string())
            {
                const auto known = std::ranges::find(kLanguages, found->get<std::string>());
                if (known != kLanguages.end())
                {
                    settings.menuLanguage = static_cast<Menus>(known - kLanguages.begin());
                }
            }
            return settings;
        }

        void Save(const Settings& settings)
        {
            json root{{"mapFog", settings.mapFog}, {"mapTerritories", settings.mapTerritories}, {"mapPerformance", settings.mapPerformance}, {"mapResolution", settings.mapResolution}};
            if (settings.menuLanguage != Menus::LikeGame)
            {
                root["menuLanguage"] = kLanguages[static_cast<std::size_t>(settings.menuLanguage)];
            }
            std::ofstream file(File(), std::ios::trunc);
            file << root.dump(4) << '\n';
            if (!file)
            {
                log::Warning("Couldn't save the mod's settings to {}", log::ToUtf8(File()));
            }
        }

        // Read from the file on first use (see Log.cpp for why this is a function).
        Settings& Current()
        {
            static Settings settings = Load();
            return settings;
        }

        template <class T>
        void Change(T Settings::*setting, T value)
        {
            if (Current().*setting != value)
            {
                Current().*setting = value;
                Save(Current());
            }
        }
    }

    Menus MenuLanguage()
    {
        return Current().menuLanguage;
    }

    void SetMenuLanguage(Menus language)
    {
        Change(&Settings::menuLanguage, language);
    }

    int MapResolution() { return Current().mapResolution; }
    void SetMapResolution(int value) { Change(&Settings::mapResolution, std::clamp(value, 0, 3)); }

    bool MapPerformance()
    {
        return Current().mapPerformance;
    }

    void SetMapPerformance(bool on)
    {
        Change(&Settings::mapPerformance, on);
    }

    bool MapFog()
    {
        return Current().mapFog;
    }

    void SetMapFog(bool on)
    {
        Change(&Settings::mapFog, on);
    }

    bool MapTerritories()
    {
        return Current().mapTerritories;
    }

    void SetMapTerritories(bool on)
    {
        Change(&Settings::mapTerritories, on);
    }
}
