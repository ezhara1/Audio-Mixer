#include "playback.hpp"

#include "wav_io.hpp"

#include <algorithm>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")
#endif

namespace {

#ifdef _WIN32
std::wstring toWide(const std::string& text) {
    if (text.empty()) {
        return L"";
    }

    const int sizeNeeded = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
    if (sizeNeeded <= 0) {
        throw std::runtime_error("Failed UTF-8 to UTF-16 conversion.");
    }

    std::wstring out(static_cast<std::size_t>(sizeNeeded), L'\0');
    const int converted = MultiByteToWideChar(
        CP_UTF8,
        0,
        text.c_str(),
        -1,
        out.data(),
        sizeNeeded);

    if (converted <= 0) {
        throw std::runtime_error("Failed UTF-8 to UTF-16 conversion.");
    }

    out.resize(static_cast<std::size_t>(converted - 1));
    return out;
}

std::string makeTempWavPath() {
    char tempDir[MAX_PATH] = {0};
    const DWORD dirLen = GetTempPathA(MAX_PATH, tempDir);
    if (dirLen == 0 || dirLen > MAX_PATH) {
        throw std::runtime_error("Unable to get temporary directory.");
    }

    char tempFile[MAX_PATH] = {0};
    if (GetTempFileNameA(tempDir, "amx", 0, tempFile) == 0) {
        throw std::runtime_error("Unable to create temporary WAV path.");
    }

    return tempFile;
}

std::string& lastTempFilePath() {
    static std::string path;
    return path;
}
#endif

std::size_t toFrames(const AudioBuffer& clip, double seconds) {
    if (seconds <= 0.0) {
        return 0;
    }

    return static_cast<std::size_t>(seconds * static_cast<double>(clip.sampleRate));
}

} // namespace

void playback::playWavFile(const std::string& path) {
#ifdef _WIN32
    const std::wstring filePath = toWide(path);
    const BOOL ok = PlaySoundW(filePath.c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
    if (!ok) {
        throw std::runtime_error("Failed to start WAV playback.");
    }
#else
    (void)path;
    throw std::runtime_error("Playback is only implemented on Windows in this build.");
#endif
}

void playback::playBuffer(const AudioBuffer& buffer) {
    if (buffer.empty()) {
        throw std::runtime_error("Cannot play empty audio buffer.");
    }

#ifdef _WIN32
    std::string& oldPath = lastTempFilePath();
    if (!oldPath.empty()) {
        DeleteFileA(oldPath.c_str());
    }

    std::string tmp = makeTempWavPath();
    wav::writeWavFile(tmp, buffer);
    oldPath = tmp;
    playWavFile(oldPath);
#else
    (void)buffer;
    throw std::runtime_error("Playback is only implemented on Windows in this build.");
#endif
}

void playback::stop() {
#ifdef _WIN32
    PlaySoundW(nullptr, nullptr, 0);
#endif
}

AudioBuffer playback::copyWithGain(const AudioBuffer& buffer, float gain) {
    AudioBuffer out = buffer;
    for (float& sample : out.samples) {
        sample *= gain;
        if (sample > 1.0F) {
            sample = 1.0F;
        } else if (sample < -1.0F) {
            sample = -1.0F;
        }
    }
    return out;
}

AudioBuffer playback::sliceBuffer(const AudioBuffer& buffer, double startSeconds, double endSeconds) {
    if (startSeconds < 0.0 || endSeconds <= startSeconds) {
        throw std::invalid_argument("Invalid segment range.");
    }

    const std::size_t channels = static_cast<std::size_t>(buffer.channels);
    if (channels == 0U || buffer.empty()) {
        throw std::runtime_error("Cannot slice empty buffer.");
    }

    const std::size_t totalFrames = buffer.frameCount();
    std::size_t startFrame = toFrames(buffer, startSeconds);
    std::size_t endFrame = toFrames(buffer, endSeconds);

    startFrame = std::min(startFrame, totalFrames);
    endFrame = std::min(endFrame, totalFrames);

    if (endFrame <= startFrame) {
        throw std::invalid_argument("Segment does not overlap audio.");
    }

    const std::size_t startSample = startFrame * channels;
    const std::size_t endSample = endFrame * channels;

    AudioBuffer out;
    out.sampleRate = buffer.sampleRate;
    out.channels = buffer.channels;
    out.samples.assign(
        buffer.samples.begin() + static_cast<std::ptrdiff_t>(startSample),
        buffer.samples.begin() + static_cast<std::ptrdiff_t>(endSample));

    return out;
}
