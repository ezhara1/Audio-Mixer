#pragma once

#include "audio_types.hpp"

#include <cstddef>
#include <string>
#include <vector>

struct Track {
    AudioBuffer clip;
    double startSeconds = 0.0;
    float gain = 1.0F;
    bool muted = false;
};

class AudioSession {
public:
    std::size_t importWav(const std::string& path, double startSeconds = 0.0, float gain = 1.0F);

    void moveTrack(std::size_t index, double startSeconds);
    void setTrackGain(std::size_t index, float gain);
    void setTrackMuted(std::size_t index, bool muted);
    void trimTrack(std::size_t index, double startSeconds, double endSeconds);
    void fadeInTrack(std::size_t index, double seconds);
    void fadeOutTrack(std::size_t index, double seconds);
    void removeTrack(std::size_t index);

    AudioBuffer mixDown() const;
    AudioBuffer mixRange(double startSeconds, double endSeconds) const;

    const std::vector<Track>& tracks() const;

private:
    std::vector<Track> tracks_;

    Track& getTrack(std::size_t index);
    const Track& getTrack(std::size_t index) const;
};
