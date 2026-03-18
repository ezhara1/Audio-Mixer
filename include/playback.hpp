#pragma once

#include "audio_types.hpp"

#include <string>

namespace playback {

void playWavFile(const std::string& path);
void playBuffer(const AudioBuffer& buffer);
void stop();

AudioBuffer copyWithGain(const AudioBuffer& buffer, float gain);
AudioBuffer sliceBuffer(const AudioBuffer& buffer, double startSeconds, double endSeconds);

} // namespace playback
