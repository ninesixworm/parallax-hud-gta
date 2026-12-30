#include "games/sa/map/MapBaking.h"

#include <plugin.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <exception>
#include <fstream>
#include <new>
#include <memory>
#include "games/sa/Salf.h"
#include <stdexcept>
#include <system_error>
#include <thread>
#include <utility>

#include "core/Log.h"
#include "core/Module.h"
#include "core/bake/Progress.h"
#include "core/bake/Workers.h"
#include "core/map/SceneFormat.h"
#include "games/sa/bake/Baker.h"

namespace parallax::sa::map_baking
{
    namespace
    {
        namespace fs = std::filesystem;

        struct State
        {
            std::thread thread;
            salf::Campaign title = salf::Campaign::Unknown;
            fs::path target;
            files::LevelSource source;
            std::atomic<bool> done = false;
            std::atomic<bool> stop = false;
            std::atomic<bool> isRunning = false;
            std::atomic<bool> isReady = false;
            bake::Progress progress;
        };

        // Job ownership belongs to the game thread. A cancelled job is joined only
        // after its worker has exited; switching cities never waits for a bake.
        std::unique_ptr<State>& Current()
        {
            static auto& state = *new std::unique_ptr<State>;
            return state;
        }

        fs::path Target(salf::Campaign title)
        {
            switch (title)
            {
            case salf::Campaign::LibertyCity: return AssetDirectory() / "map-scene-iii.bin";
            case salf::Campaign::ViceCity: return AssetDirectory() / "map-scene-vc.bin";
            default: return AssetDirectory() / "map-scene.bin";
            }
        }

        // The folder of the game, wherever it was started from.
        fs::path GameDirectory()
        {
            std::array<wchar_t, 1024> path{};
            const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
            return length > 0 && length < path.size() ? fs::path(path.data()).parent_path() : fs::current_path();
        }

        bool IsUpToDate(const fs::path& path, std::uint64_t source)
        {
            std::ifstream file(path, std::ios::binary);
            map::FileHeader header{};
            return file.read(reinterpret_cast<char*>(&header), sizeof(header)) &&
                   std::memcmp(header.magic, map::kSceneMagic, sizeof(header.magic)) == 0 &&
                   header.version == map::kSceneVersion && header.source == source;
        }

        // Whether the game can spare the memory. It has 32 bits, so it can use two to four gigabytes, whatever the
        // computer has.
        bool HasRoom()
        {
            constexpr DWORDLONG kNeeded = 850; // MB: the work itself takes up to 600, and the game goes on beside it
            MEMORYSTATUSEX memory{};
            memory.dwLength = sizeof(memory);
            if (!GlobalMemoryStatusEx(&memory))
            {
                return true;
            }
            const DWORDLONG free = std::min(memory.ullAvailVirtual, memory.ullAvailPageFile) >> 20;
            log::Info("Map: the game has {} of its {} MB of memory left", free, memory.ullTotalVirtual >> 20);
            if (free < kNeeded)
            {
                log::Warning("Map: the stock map stays for now, because making the 3D map needs {} MB", kNeeded);
            }
            return free >= kNeeded;
        }

        // Counts in a small file how often the work has begun without an end. If it takes the game down with it, that must
        // not happen at every start. After an update of the mod or the game's files it may try again.
        class Attempts
        {
        public:
            Attempts(fs::path path, std::uint64_t source) : path_(std::move(path)), source_(source)
            {
                std::uint64_t counted = 0;
                int count = 0;
                if (std::ifstream(path_) >> counted >> count && counted == source)
                {
                    count_ = count;
                }
            }

            bool AreTooMany() const
            {
                constexpr int kMost = 3;
                return count_ >= kMost;
            }

            void Begin() const
            {
                std::ofstream(path_) << source_ << ' ' << count_ + 1;
            }

            void End() const
            {
                std::error_code error;
                fs::remove(path_, error);
            }

        private:
            fs::path path_;
            std::uint64_t source_;
            int count_ = 0;
        };

        void Bake(State& state, const files::LevelSource& game, const fs::path& target, std::uint64_t source)
        {
            auto attemptsPath = target;
            attemptsPath.replace_extension(".attempts");
            const Attempts attempts(attemptsPath, source);
            if (attempts.AreTooMany())
            {
                log::Error("Map: the stock map stays, because making the 3D map ended the game several times. Delete "
                           "map-scene.attempts beside the mod's files to try again");
                return;
            }
            if (!HasRoom())
            {
                return;
            }

            const bake::Workers workers(bake::Workers::SensibleCount(), &state.stop);
            log::Info("Map: making the 3D map from the files in {}, with {} threads", log::ToUtf8(game.root), workers.Count());
            fs::path unfinished = target;
            unfinished += ".part";
            std::error_code error;
            attempts.Begin();
            state.isRunning = true;
            try
            {
                {
                    std::ofstream file(unfinished, std::ios::binary | std::ios::trunc);
                    if (!file)
                    {
                        throw std::runtime_error("no file can be written into " + log::ToUtf8(target.parent_path()));
                    }
                    baker::BakeMap(game, workers, state.progress, file);
                    workers.ThrowIfStopped();
                }
                // The map finds either the whole file or none.
                if (!MoveFileExW(unfinished.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
                    throw std::runtime_error("could not publish the finished map cache");
                state.isReady = true;
                log::Info("Map: the 3D map is ready");
            }
            catch (const bake::Stopped&)
            {
                log::Info("Map: the game ends before the 3D map is ready. The next start begins again");
            }
            catch (const std::bad_alloc&)
            {
                log::Error("Map: the stock map stays, because the memory of the game is full");
            }
            catch (const std::exception& reason)
            {
                log::Error("Map: the stock map stays, because the 3D map can't be made: {}", reason.what());
            }
            state.isRunning = false;
            fs::remove(unfinished, error);
            attempts.End();
        }

        void Run(State& state)
        {
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
            try
            {
                const auto& game = state.source;
                const auto& target = state.target;
                const std::uint64_t source = baker::SourceOf(game);
                if (IsUpToDate(target, source))
                {
                    state.isReady = true;
                    log::Info("Map: reusing {}", log::ToUtf8(target));
                    return;
                }
                Bake(state, game, target, source);
            }
            catch (const std::exception& reason)
            {
                log::Error("Map: the stock map stays: {}", reason.what());
            }
        }

        void Stop()
        {
            auto& job = Current();
            if (!job) return;
            job->stop = true;
            if (job->thread.joinable()) job->thread.join();
            job.reset();
        }
    }

    void Install()
    {
        plugin::Events::gameProcessEvent += []
        {
            static auto attempted = salf::Campaign::Unknown;
            auto& job = Current();
            const auto title = salf::Active();
            static auto last = static_cast<salf::Campaign>(-2);
            if (last != title)
            {
                last = title;
                if (salf::Present()) log::Info("SALF: detected campaign {} (-1 unknown, 0 SA, 1 III, 2 VC)", static_cast<int>(title));
            }
            if (job && (job->title != title || job->stop))
            {
                job->stop = true;
                if (!job->done) return;
                if (job->thread.joinable()) job->thread.join();
                job.reset();
                attempted = salf::Campaign::Unknown;
            }
            // Keep guest maps opt-in until they have been tested with full installed data.
            // This flag is checked once per title, not on every frame.
            if (job) return;
            if (title == salf::Campaign::Unknown) { attempted = title; return; }
            if (attempted == title) return;
            attempted = title;
            try
            {
                if (title != salf::Campaign::SanAndreas &&
                    !fs::exists(AssetDirectory() / "salf-guest-maps.enabled"))
                {
                    log::Info("SALF: guest map preview disabled; using native map");
                    return;
                }
                auto source = salf::Source(title, GameDirectory());
                if (!source) return;
                job = std::make_unique<State>();
                job->title = title;
                job->target = Target(title);
                job->source = std::move(*source);
                State* state = job.get();
                state->thread = std::thread([state] { Run(*state); state->done = true; });
            }
            catch (const std::exception& reason)
            {
                job.reset();
                log::Error("Map: the stock map stays: {}", reason.what());
            }
        };
        plugin::Events::shutdownRwEvent += [] { Stop(); };
    }

    std::optional<fs::path> SceneFile()
    {
        const auto& job = Current();
        const auto title = salf::Active();
        if (job && job->title == title && !job->stop && job->isReady)
            return job->target;
        return std::nullopt;
    }

    std::optional<float> Progress()
    {
        const auto& job = Current();
        if (job && job->title == salf::Active() && !job->stop && job->isRunning)
            return job->progress.Now();
        return std::nullopt;
    }
}
