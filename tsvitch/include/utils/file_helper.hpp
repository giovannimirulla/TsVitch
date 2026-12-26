#pragma once

#include <string>

namespace tsvitch {

// Writes to a temporary file first and then replaces the target, so that a crash or a full
// disk never leaves a truncated file behind. Creates the parent folder when missing.
bool writeFileSafely(const std::string& path, const std::string& data);

// Reads a whole file. Falls back to the temporary copy if a replacement was interrupted.
bool readFile(const std::string& path, std::string& data);

}  // namespace tsvitch
