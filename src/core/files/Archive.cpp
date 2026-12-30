#include "core/files/Archive.h"

#include <format>
#include <ios>
#include <utility>

#include "core/files/Bytes.h"

namespace parallax::files
{
    namespace
    {
        constexpr std::size_t kBlock = 2048;
        constexpr std::size_t kNameLength = 24;
        constexpr std::size_t kEntrySize = 8 + kNameLength;

        std::string Describe(const std::filesystem::path& path, std::string_view problem)
        {
            return std::format("{}: {}", path.filename().string(), problem);
        }
    }

    Archive::Archive(const std::filesystem::path& path) : path_(path), file_(path, std::ios::binary)
    {
        if (!file_) throw FileError(Describe(path, "the file can't be opened"));
        std::error_code error;
        const auto size = fileSize_ = std::filesystem::file_size(path, error);
        if (error) throw FileError(Describe(path, "the file size can't be read"));
        std::vector<std::byte> header(8);
        const bool gotHeader = bool(file_.read(reinterpret_cast<char*>(header.data()), 8));
        ByteReader start(header);
        const bool combined = gotHeader && start.ReadName(4) == "ver2";
        std::vector<std::byte> list;
        std::size_t count = 0;
        if (combined)
        {
            count = start.Read<std::uint32_t>();
            if (size < 8 || count > (size - 8) / kEntrySize)
                throw FileError(Describe(path, "the list of files is damaged"));
            list.resize(count * kEntrySize);
            if (!file_.read(reinterpret_cast<char*>(list.data()), static_cast<std::streamsize>(list.size())))
                throw FileError(Describe(path, "the list of files ends early"));
        }
        else
        {
            auto directory = path;
            directory.replace_extension(".dir");
            list = ReadFile(directory);
            if (list.empty() || list.size() % kEntrySize != 0)
                throw FileError(Describe(directory, "invalid legacy archive directory"));
            count = list.size() / kEntrySize;
            file_.clear();
        }
        entries_.reserve(count);
        ByteReader reader(list);
        for (std::size_t i = 0; i < count; ++i)
        {
            Entry entry;
            entry.offset = reader.Read<std::uint32_t>();
            if (combined)
            {
                const auto streaming = reader.Read<std::uint16_t>();
                const auto other = reader.Read<std::uint16_t>();
                entry.blocks = streaming != 0 ? streaming : other;
            }
            else
            {
                entry.blocks = reader.Read<std::uint32_t>();
            }
            if (!combined && (static_cast<std::uint64_t>(entry.offset) * kBlock > size ||
                static_cast<std::uint64_t>(entry.blocks) * kBlock > size - static_cast<std::uint64_t>(entry.offset) * kBlock ||
                static_cast<std::uint64_t>(entry.blocks) * kBlock > SIZE_MAX))
                throw FileError(Describe(path, "archive entry outside file"));
            entry.name = reader.ReadName(kNameLength);
            byName_.try_emplace(entry.name, entries_.size());
            entries_.push_back(std::move(entry));
        }
    }

    const Archive::Entry* Archive::Find(std::string_view name) const
    {
        const auto found = byName_.find(Lower(name));
        return found == byName_.end() ? nullptr : &entries_[found->second];
    }

    std::vector<std::byte> Archive::Read(const Entry& entry) const
    {
        const auto start = static_cast<std::uint64_t>(entry.offset) * kBlock;
        const auto length = static_cast<std::uint64_t>(entry.blocks) * kBlock;
        if (start > fileSize_ || length > fileSize_ - start || length > SIZE_MAX)
            throw FileError(Describe(path_, "archive entry outside file"));
        std::vector<std::byte> data(static_cast<std::size_t>(length));
        const std::lock_guard lock(mutex_);
        file_.clear();
        file_.seekg(static_cast<std::streamoff>(entry.offset) * static_cast<std::streamoff>(kBlock));
        if (!file_.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size())))
        {
            throw FileError(Describe(path_, std::format("{} lies outside of the archive", entry.name)));
        }
        return data;
    }

    std::vector<std::byte> ReadFile(const std::filesystem::path& path)
    {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (!file)
        {
            throw FileError(Describe(path, "the file can't be opened"));
        }
        std::vector<std::byte> data(static_cast<std::size_t>(file.tellg()));
        file.seekg(0);
        if (!data.empty() && !file.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size())))
        {
            throw FileError(Describe(path, "the file can't be read"));
        }
        return data;
    }

    std::string ReadText(const std::filesystem::path& path)
    {
        const std::vector<std::byte> data = ReadFile(path);
        return std::string(reinterpret_cast<const char*>(data.data()), data.size());
    }
}
