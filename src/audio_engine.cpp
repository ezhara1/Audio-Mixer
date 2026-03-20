#include "audio_engine.hpp"
#include "wav_io.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace {

std::size_t toFrames(const AudioBuffer& clip, double seconds) {
    if (seconds <= 0.0) {
        return 0;
    }
    return static_cast<std::size_t>(seconds * static_cast<double>(clip.sampleRate));
}

void applyFade(AudioBuffer& clip, std::size_t startFrame, std::size_t endFrame, bool fadeIn) {
    const std::size_t channels = static_cast<std::size_t>(clip.channels);
    if (endFrame <= startFrame || channels == 0U) {
        return;
    }

    const std::size_t length = endFrame - startFrame;
    if (length == 0U) {
        return;
    }

    for (std::size_t frame = startFrame; frame < endFrame; ++frame) {
        const float t = static_cast<float>(frame - startFrame) / static_cast<float>(length);
        const float gain = fadeIn ? t : (1.0F - t);
        for (std::size_t ch = 0; ch < channels; ++ch) {
            const std::size_t idx = frame * channels + ch;
            clip.samples[idx] *= gain;
        }
    }
}

} // namespace

std::size_t AudioSession::importWav(const std::string& path, double startSeconds, float gain) {
    if (startSeconds < 0.0) {
        throw std::invalid_argument("Track start time cannot be negative.");
    }

    Track track;
    track.clip = wav::readWavFile(path);
    track.startSeconds = startSeconds;
    track.gain = gain;

    if (!tracks_.empty()) {
        const int targetRate = tracks_.front().clip.sampleRate;
        const int targetChannels = tracks_.front().clip.channels;
        if (track.clip.sampleRate != targetRate || track.clip.channels != targetChannels) {
            throw std::runtime_error("All tracks must match sample rate and channel count.");
        }
    }

    tracks_.push_back(std::move(track));
    return tracks_.size() - 1U;
}

void AudioSession::moveTrack(std::size_t index, double startSeconds) {
    if (startSeconds < 0.0) {
        throw std::invalid_argument("Track start time cannot be negative.");
    }
    getTrack(index).startSeconds = startSeconds;
}

void AudioSession::setTrackGain(std::size_t index, float gain) {
    getTrack(index).gain = gain;
}

void AudioSession::setTrackMuted(std::size_t index, bool muted) {
    getTrack(index).muted = muted;
}

void AudioSession::trimTrack(std::size_t index, double startSeconds, double endSeconds) {
    if (startSeconds < 0.0 || endSeconds < 0.0 || endSeconds <= startSeconds) {
        throw std::invalid_argument("Invalid trim range.");
    }

    Track& track = getTrack(index);
    AudioBuffer& clip = track.clip;

    const std::size_t channels = static_cast<std::size_t>(clip.channels);
    const std::size_t totalFrames = clip.frameCount();

    std::size_t startFrame = toFrames(clip, startSeconds);
    std::size_t endFrame = toFrames(clip, endSeconds);

    startFrame = std::min(startFrame, totalFrames);
    endFrame = std::min(endFrame, totalFrames);

    if (endFrame <= startFrame) {
        throw std::invalid_argument("Trim range does not overlap clip.");
    }

    const std::size_t startSample = startFrame * channels;
    const std::size_t endSample = endFrame * channels;

    std::vector<float> trimmed(clip.samples.begin() + static_cast<std::ptrdiff_t>(startSample),
                               clip.samples.begin() + static_cast<std::ptrdiff_t>(endSample));
    clip.samples = std::move(trimmed);
}

void AudioSession::fadeInTrack(std::size_t index, double seconds) {
    if (seconds <= 0.0) {
        return;
    }

    Track& track = getTrack(index);
    AudioBuffer& clip = track.clip;
    const std::size_t totalFrames = clip.frameCount();
    std::size_t fadeFrames = toFrames(clip, seconds);
    fadeFrames = std::min(fadeFrames, totalFrames);
    applyFade(clip, 0U, fadeFrames, true);
}

void AudioSession::fadeOutTrack(std::size_t index, double seconds) {
    if (seconds <= 0.0) {
        return;
    }

    Track& track = getTrack(index);
    AudioBuffer& clip = track.clip;
    const std::size_t totalFrames = clip.frameCount();
    std::size_t fadeFrames = toFrames(clip, seconds);
    fadeFrames = std::min(fadeFrames, totalFrames);

    const std::size_t startFrame = totalFrames - fadeFrames;
    applyFade(clip, startFrame, totalFrames, false);
}

void AudioSession::removeTrack(std::size_t index) {
    if (index >= tracks_.size()) {
        throw std::out_of_range("Track index out of range.");
    }
    tracks_.erase(tracks_.begin() + static_cast<std::ptrdiff_t>(index));
}

AudioBuffer AudioSession::mixDown() const {
    if (tracks_.empty()) {
        return {};
    }

    std::size_t maxFrames = 0;
    for (const Track& track : tracks_) {
        const std::size_t startFrame = toFrames(track.clip, track.startSeconds);
        maxFrames = std::max(maxFrames, startFrame + track.clip.frameCount());
    }

    const double endSeconds = static_cast<double>(maxFrames) /
                              static_cast<double>(tracks_.front().clip.sampleRate);
    return mixRange(0.0, endSeconds);
}

AudioBuffer AudioSession::mixRange(double startSeconds, double endSeconds) const {
    if (tracks_.empty()) {
        return {};
    }
    if (startSeconds < 0.0 || endSeconds <= startSeconds) {
        throw std::invalid_argument("Invalid mix range.");
    }

    const int sampleRate = tracks_.front().clip.sampleRate;
    const int channels = tracks_.front().clip.channels;
    const std::size_t channelCount = static_cast<std::size_t>(channels);

    const std::size_t mixStartFrame = toFrames(tracks_.front().clip, startSeconds);
    const std::size_t mixEndFrame = toFrames(tracks_.front().clip, endSeconds);
    if (mixEndFrame <= mixStartFrame) {
        throw std::invalid_argument("Mix range is too small to render.");
    }

    AudioBuffer mixed;
    mixed.sampleRate = sampleRate;
    mixed.channels = channels;
    mixed.samples.assign((mixEndFrame - mixStartFrame) * channelCount, 0.0F);

    for (const Track& track : tracks_) {
        if (track.muted) {
            continue;
        }

        const std::size_t trackStartFrame = toFrames(track.clip, track.startSeconds);
        const std::size_t trackEndFrame = trackStartFrame + track.clip.frameCount();
        const std::size_t overlapStart = std::max(mixStartFrame, trackStartFrame);
        const std::size_t overlapEnd = std::min(mixEndFrame, trackEndFrame);
        if (overlapEnd <= overlapStart) {
            continue;
        }

        for (std::size_t frame = overlapStart; frame < overlapEnd; ++frame) {
            const std::size_t srcFrame = frame - trackStartFrame;
            const std::size_t dstFrame = frame - mixStartFrame;
            for (std::size_t ch = 0; ch < channelCount; ++ch) {
                const std::size_t src = srcFrame * channelCount + ch;
                const std::size_t dst = dstFrame * channelCount + ch;
                mixed.samples[dst] += track.clip.samples[src] * track.gain;
            }
        }
    }

    for (float& sample : mixed.samples) {
        if (sample > 1.0F) {
            sample = 1.0F;
        } else if (sample < -1.0F) {
            sample = -1.0F;
        }
    }

    return mixed;
}

const std::vector<Track>& AudioSession::tracks() const {
    return tracks_;
}

Track& AudioSession::getTrack(std::size_t index) {
    if (index >= tracks_.size()) {
        throw std::out_of_range("Track index out of range.");
    }
    return tracks_[index];
}

const Track& AudioSession::getTrack(std::size_t index) const {
    if (index >= tracks_.size()) {
        throw std::out_of_range("Track index out of range.");
    }
    return tracks_[index];
}
