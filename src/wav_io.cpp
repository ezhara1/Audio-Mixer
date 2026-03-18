#include "wav_io.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

uint32_t readU32(std::istream& input) {
    uint8_t bytes[4]{};
    input.read(reinterpret_cast<char*>(bytes), 4);
    if (!input) {
        throw std::runtime_error("Unexpected end of file while reading 32-bit value.");
    }
    return static_cast<uint32_t>(bytes[0]) |
           (static_cast<uint32_t>(bytes[1]) << 8U) |
           (static_cast<uint32_t>(bytes[2]) << 16U) |
           (static_cast<uint32_t>(bytes[3]) << 24U);
}

uint16_t readU16(std::istream& input) {
    uint8_t bytes[2]{};
    input.read(reinterpret_cast<char*>(bytes), 2);
    if (!input) {
        throw std::runtime_error("Unexpected end of file while reading 16-bit value.");
    }
    return static_cast<uint16_t>(bytes[0]) |
           (static_cast<uint16_t>(bytes[1]) << 8U);
}

void writeU32(std::ostream& output, uint32_t value) {
    uint8_t bytes[4]{
        static_cast<uint8_t>(value & 0xFFU),
        static_cast<uint8_t>((value >> 8U) & 0xFFU),
        static_cast<uint8_t>((value >> 16U) & 0xFFU),
        static_cast<uint8_t>((value >> 24U) & 0xFFU)
    };
    output.write(reinterpret_cast<const char*>(bytes), 4);
}

void writeU16(std::ostream& output, uint16_t value) {
    uint8_t bytes[2]{
        static_cast<uint8_t>(value & 0xFFU),
        static_cast<uint8_t>((value >> 8U) & 0xFFU)
    };
    output.write(reinterpret_cast<const char*>(bytes), 2);
}

float pcm16ToFloat(int16_t sample) {
    return static_cast<float>(sample) / 32768.0F;
}

int16_t floatToPcm16(float sample) {
    const float clamped = std::max(-1.0F, std::min(1.0F, sample));
    const float scaled = clamped * 32767.0F;
    if (scaled >= 0.0F) {
        return static_cast<int16_t>(scaled + 0.5F);
    }
    return static_cast<int16_t>(scaled - 0.5F);
}

} // namespace

namespace wav {

AudioBuffer readWavFile(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error("Unable to open WAV file: " + path);
    }

    char riffId[4]{};
    input.read(riffId, 4);
    const uint32_t riffSize = readU32(input);
    (void)riffSize;

    char waveId[4]{};
    input.read(waveId, 4);

    if (std::strncmp(riffId, "RIFF", 4) != 0 || std::strncmp(waveId, "WAVE", 4) != 0) {
        throw std::runtime_error("Invalid WAV header in file: " + path);
    }

    bool foundFmt = false;
    bool foundData = false;

    uint16_t audioFormat = 0;
    uint16_t channels = 0;
    uint32_t sampleRate = 0;
    uint16_t bitsPerSample = 0;
    std::vector<uint8_t> dataChunk;

    while (input && (!foundFmt || !foundData)) {
        char chunkId[4]{};
        input.read(chunkId, 4);
        if (!input) {
            break;
        }
        const uint32_t chunkSize = readU32(input);

        if (std::strncmp(chunkId, "fmt ", 4) == 0) {
            audioFormat = readU16(input);
            channels = readU16(input);
            sampleRate = readU32(input);
            const uint32_t byteRate = readU32(input);
            (void)byteRate;
            const uint16_t blockAlign = readU16(input);
            (void)blockAlign;
            bitsPerSample = readU16(input);

            if (chunkSize > 16U) {
                input.ignore(static_cast<std::streamsize>(chunkSize - 16U));
            }
            foundFmt = true;
        } else if (std::strncmp(chunkId, "data", 4) == 0) {
            dataChunk.resize(chunkSize);
            input.read(reinterpret_cast<char*>(dataChunk.data()), static_cast<std::streamsize>(chunkSize));
            if (!input) {
                throw std::runtime_error("Unexpected EOF in data chunk for file: " + path);
            }
            foundData = true;
        } else {
            input.ignore(static_cast<std::streamsize>(chunkSize));
        }

        if (chunkSize % 2U != 0U) {
            input.ignore(1);
        }
    }

    if (!foundFmt || !foundData) {
        throw std::runtime_error("Missing required WAV chunks in file: " + path);
    }

    if (audioFormat != 1U) {
        throw std::runtime_error("Only PCM WAV format is supported. File: " + path);
    }
    if (bitsPerSample != 16U) {
        throw std::runtime_error("Only 16-bit WAV files are supported. File: " + path);
    }
    if (channels == 0U || sampleRate == 0U) {
        throw std::runtime_error("Invalid channel count or sample rate in file: " + path);
    }
    if (dataChunk.size() % 2U != 0U) {
        throw std::runtime_error("Corrupted WAV data chunk size in file: " + path);
    }

    AudioBuffer buffer;
    buffer.channels = static_cast<int>(channels);
    buffer.sampleRate = static_cast<int>(sampleRate);

    const std::size_t sampleCount = dataChunk.size() / 2U;
    buffer.samples.resize(sampleCount);

    for (std::size_t i = 0; i < sampleCount; ++i) {
        const uint8_t low = dataChunk[2U * i];
        const uint8_t high = dataChunk[2U * i + 1U];
        const int16_t pcm = static_cast<int16_t>(static_cast<uint16_t>(low) |
                                                 (static_cast<uint16_t>(high) << 8U));
        buffer.samples[i] = pcm16ToFloat(pcm);
    }

    validateAudioBuffer(buffer);
    return buffer;
}

void writeWavFile(const std::string& path, const AudioBuffer& buffer) {
    validateAudioBuffer(buffer);

    if (buffer.samples.size() >
        (std::numeric_limits<uint32_t>::max() / sizeof(int16_t))) {
        throw std::runtime_error("Audio buffer is too large to write as WAV.");
    }

    const uint32_t dataSize = static_cast<uint32_t>(buffer.samples.size() * sizeof(int16_t));
    const uint32_t riffSize = 4U + (8U + 16U) + (8U + dataSize);

    std::ofstream output(path, std::ios::binary);
    if (!output) {
        throw std::runtime_error("Unable to open output WAV file: " + path);
    }

    output.write("RIFF", 4);
    writeU32(output, riffSize);
    output.write("WAVE", 4);

    output.write("fmt ", 4);
    writeU32(output, 16U);
    writeU16(output, 1U);
    writeU16(output, static_cast<uint16_t>(buffer.channels));
    writeU32(output, static_cast<uint32_t>(buffer.sampleRate));

    const uint32_t byteRate = static_cast<uint32_t>(buffer.sampleRate * buffer.channels * sizeof(int16_t));
    writeU32(output, byteRate);

    const uint16_t blockAlign = static_cast<uint16_t>(buffer.channels * sizeof(int16_t));
    writeU16(output, blockAlign);
    writeU16(output, 16U);

    output.write("data", 4);
    writeU32(output, dataSize);

    for (float sample : buffer.samples) {
        const int16_t pcm = floatToPcm16(sample);
        writeU16(output, static_cast<uint16_t>(pcm));
    }

    if (!output) {
        throw std::runtime_error("Failed while writing WAV file: " + path);
    }
}

} // namespace wav
