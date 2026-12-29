// Writes a picture to a PNG file, with the encoder that comes with Windows.

#pragma once

#include <filesystem>

#include "core/render/Pixels.h"

namespace parallax::render
{
    // Transparency is left out. Returns false, and writes the reason to the log, if the file can't be written.
    bool SavePng(const std::filesystem::path& path, const Pixels& pixels);
}
