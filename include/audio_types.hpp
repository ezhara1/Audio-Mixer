#pragma once

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

struct AudioBuffer {
    int sampleRate = 44100;
    int channels = 1;
    std::vector<float> samples; // Interleaved by channel.

    std::size_t frameCount() const {
        if (channels <= 0) {
            return 0;
        }
        return samples.size() / static_cast<std::size_t>(channels);
    }

    bool empty() const {
        return samples.empty();
    }
};

inline void validateAudioBuffer(const AudioBuffer& buffer) {
    if (buffer.sampleRate <= 0) {
        throw std::invalid_argument("Audio sample rate must be positive.");
    }
    if (buffer.channels <= 0) {
        throw std::invalid_argument("Audio channel count must be positive.");
    }
    if (buffer.samples.size() % static_cast<std::size_t>(buffer.channels) != 0) {
        throw std::invalid_argument("Audio sample data is not aligned with channel count.");
    }
}
