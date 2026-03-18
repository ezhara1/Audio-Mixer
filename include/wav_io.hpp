#pragma once

#include "audio_types.hpp"

#include <string>

namespace wav {
AudioBuffer readWavFile(const std::string& path);
void writeWavFile(const std::string& path, const AudioBuffer& buffer);
} // namespace wav
