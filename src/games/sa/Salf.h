// Optional, read-only bridge for the inspected SALF build. SALF owns every save/load operation.
#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <cstdint>
#include <filesystem>
#include <optional>
#include "core/files/Level.h"

namespace parallax::sa::salf
{
    enum class Campaign { Unknown = -1, SanAndreas = 0, LibertyCity = 1, ViceCity = 2 };

    inline HMODULE Module() { return GetModuleHandleW(L"SALF.asi"); }
    inline bool Present() { return Module() != nullptr; }

    // The export is a pointer to an API table (size, version, function pointers).
    // No guessed ABI on other builds: native save pages still work, custom map is disabled.
    struct Api
    {
        using ActiveFn = int (__cdecl*)();
        using RootFn = const char* (__cdecl*)(int);
        ActiveFn active = nullptr;
        RootFn root = nullptr;
    };

    inline Api Resolve()
    {
        const HMODULE module = Module();
        if (!module) return {};
        const auto base = reinterpret_cast<std::uintptr_t>(module);
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE) return {};
        const auto* pe = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
        if (pe->Signature != IMAGE_NT_SIGNATURE || pe->FileHeader.TimeDateStamp != 0x6b27f11d ||
            pe->OptionalHeader.SizeOfImage != 0x07620000) return {};
        const auto symbol = reinterpret_cast<std::uintptr_t>(GetProcAddress(module, "SalfApiExport"));
        if (symbol != base + 0x2332a8) return {};
        const auto* table = *reinterpret_cast<const std::uintptr_t* const*>(symbol);
        if (reinterpret_cast<std::uintptr_t>(table) != base + 0x2332b0 ||
            table[0] != 0x1a0 || table[1] != 1 ||
            table[3] != base + 0x152d0 || table[5] != base + 0x15370) return {};
        return {reinterpret_cast<Api::ActiveFn>(table[3]), reinterpret_cast<Api::RootFn>(table[5])};
    }

    inline const Api& Functions()
    {
        static const Api api = Resolve();
        return api;
    }

    // Use only on the game thread. The loaded SCM signatures are an independent guard
    // against title changes and against misidentifying a guest campaign.
    inline Campaign Active()
    {
        if (!Present()) return Campaign::SanAndreas;
        const auto* script = reinterpret_cast<const volatile std::uint32_t*>(0xA49960);
        const auto a = script[0], b = script[1];
        const auto& api = Functions();
        // Preserve SA's existing map on other SALF builds when the SA SCM is
        // independently recognizable; never guess an unknown guest API.
        if (!api.active)
            return b == 0x730000ab ? Campaign::SanAndreas : Campaign::Unknown;
        const int id = api.active();
        if (id < 0 || id > 2) return Campaign::Unknown;
        // The SCM identifies the actual campaign; the API confirms a title is loaded.
        // Root lookup below uses the active ID, not an assumed mapping of enum values.
        if (b == 0x730000ab) return Campaign::SanAndreas;
        if (a == 0x64010002 && b == 0x43) return Campaign::LibertyCity;
        if (a == 0x20010002 && b == 0x6d000086) return Campaign::ViceCity;
        return Campaign::Unknown;
    }

    inline std::optional<files::LevelSource> Source(Campaign title, const std::filesystem::path& saRoot)
    {
        if (title == Campaign::SanAndreas) return files::LevelSource{saRoot};
        if (title == Campaign::Unknown || !Functions().root) return std::nullopt;
        const char* path = Functions().root(Functions().active());
        if (!path || !*path) return std::nullopt;
        std::filesystem::path root(path);
        if (root.is_relative()) root = saRoot / root;
        const bool iii = title == Campaign::LibertyCity;
        return files::LevelSource{root.lexically_normal(),
            iii ? files::GameLayout::LibertyCity : files::GameLayout::ViceCity,
            iii ? "data/gta3.dat" : "data/gta_vc.dat", "models/gta3.img"};
    }
}
