#include "api_client.hpp"
#include "audio_engine.hpp"
#include "playback.hpp"
#include "wav_io.hpp"

#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {

void printMenu() {
    std::cout << "\n=== Audio Mixer ===\n"
              << "1) Import WAV track\n"
              << "2) List tracks\n"
              << "3) Move track (start time)\n"
              << "4) Set track gain\n"
              << "5) Mute/unmute track\n"
              << "6) Trim track\n"
              << "7) Fade in track\n"
              << "8) Fade out track\n"
              << "9) Remove track\n"
              << "10) Generate SFX from API and import\n"
              << "11) Export mix to WAV\n"
              << "12) Play track\n"
              << "13) Play track segment\n"
              << "14) Stop playback\n"
              << "0) Exit\n"
              << "Choice: ";
}

template <typename T>
T askValue(const std::string& prompt) {
    T value{};
    while (true) {
        std::cout << prompt;
        if (std::cin >> value) {
            std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
            return value;
        }
        std::cin.clear();
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        std::cout << "Invalid input. Try again.\n";
    }
}

std::string askLine(const std::string& prompt) {
    std::cout << prompt;
    std::string line;
    std::getline(std::cin, line);
    return line;
}

void printTracks(const AudioSession& session) {
    const auto& tracks = session.tracks();
    if (tracks.empty()) {
        std::cout << "No tracks loaded.\n";
        return;
    }

    std::cout << "\nTracks:\n";
    for (std::size_t i = 0; i < tracks.size(); ++i) {
        const Track& t = tracks[i];
        const double duration =
            static_cast<double>(t.clip.frameCount()) / static_cast<double>(t.clip.sampleRate);
        std::cout << "[" << i << "] "
                  << "start=" << std::fixed << std::setprecision(2) << t.startSeconds << "s, "
                  << "duration=" << duration << "s, "
                  << "gain=" << t.gain << ", "
                  << (t.muted ? "muted" : "active") << "\n";
    }
}

void exportMix(const AudioSession& session) {
    AudioBuffer mixed = session.mixDown();
    if (mixed.empty()) {
        throw std::runtime_error("Session is empty, nothing to export.");
    }

    const std::string path = askLine("Output WAV file path: ");
    wav::writeWavFile(path, mixed);
    std::cout << "Exported mix to: " << path << "\n";
}

void generateFromApi(AudioSession& session) {
    const std::string endpoint = askLine("API endpoint URL: ");
    const std::string prompt = askLine("Prompt (sound description): ");
    const int duration = askValue<int>("Duration seconds: ");
    const std::string outputPath = askLine("Output WAV path for generated SFX: ");

    std::string apiKey;
#ifdef _WIN32
    char* keyFromEnv = nullptr;
    std::size_t keyLen = 0;
    if (_dupenv_s(&keyFromEnv, &keyLen, "SFX_API_KEY") == 0 && keyFromEnv != nullptr) {
        apiKey.assign(keyFromEnv);
        free(keyFromEnv);
    }
#else
    const char* keyFromEnv = std::getenv("SFX_API_KEY");
    apiKey = keyFromEnv == nullptr ? "" : keyFromEnv;
#endif
    if (apiKey.empty()) {
        apiKey = askLine("API key (or set SFX_API_KEY env var): ");
    }

    ApiClient::generateSoundEffect(endpoint, apiKey, prompt, duration, outputPath);

    const double startSeconds = askValue<double>("Import start time in session (seconds): ");
    const float gain = askValue<float>("Import gain (e.g. 1.0): ");
    session.importWav(outputPath, startSeconds, gain);
    std::cout << "Generated + imported track from API output: " << outputPath << "\n";
}

void playTrack(const AudioSession& session) {
    const auto& tracks = session.tracks();
    if (tracks.empty()) {
        throw std::runtime_error("No tracks loaded.");
    }

    const std::size_t index = askValue<std::size_t>("Track index: ");
    if (index >= tracks.size()) {
        throw std::out_of_range("Track index out of range.");
    }

    const Track& track = tracks[index];
    const AudioBuffer playable = playback::copyWithGain(track.clip, track.gain);
    playback::playBuffer(playable);
    std::cout << "Playing track " << index << "\n";
}

void playTrackSegment(const AudioSession& session) {
    const auto& tracks = session.tracks();
    if (tracks.empty()) {
        throw std::runtime_error("No tracks loaded.");
    }

    const std::size_t index = askValue<std::size_t>("Track index: ");
    if (index >= tracks.size()) {
        throw std::out_of_range("Track index out of range.");
    }

    const double startSeconds = askValue<double>("Segment start seconds: ");
    const double endSeconds = askValue<double>("Segment end seconds: ");

    const Track& track = tracks[index];
    AudioBuffer segment = playback::sliceBuffer(track.clip, startSeconds, endSeconds);
    segment = playback::copyWithGain(segment, track.gain);

    playback::playBuffer(segment);
    std::cout << "Playing segment " << startSeconds << "s-" << endSeconds << "s from track "
              << index << "\n";
}

} // namespace

int main() {
    AudioSession session;

    std::cout << "Audio Mixer CLI\n"
              << "Supports 16-bit PCM WAV import/export, layering, trimming, fades, and API SFX generation.\n";

    while (true) {
        try {
            printMenu();
            int choice = -1;
            if (!(std::cin >> choice)) {
                break;
            }
            std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');

            if (choice == 0) {
                std::cout << "Goodbye.\n";
                break;
            }

            switch (choice) {
                case 1: {
                    const std::string path = askLine("Input WAV path: ");
                    const double startSeconds = askValue<double>("Start time in seconds: ");
                    const float gain = askValue<float>("Track gain (1.0 = unchanged): ");
                    const std::size_t index = session.importWav(path, startSeconds, gain);
                    std::cout << "Imported track at index " << index << "\n";
                    break;
                }
                case 2:
                    printTracks(session);
                    break;
                case 3: {
                    const std::size_t index = askValue<std::size_t>("Track index: ");
                    const double startSeconds = askValue<double>("New start time in seconds: ");
                    session.moveTrack(index, startSeconds);
                    std::cout << "Track moved.\n";
                    break;
                }
                case 4: {
                    const std::size_t index = askValue<std::size_t>("Track index: ");
                    const float gain = askValue<float>("New gain: ");
                    session.setTrackGain(index, gain);
                    std::cout << "Track gain updated.\n";
                    break;
                }
                case 5: {
                    const std::size_t index = askValue<std::size_t>("Track index: ");
                    const int mute = askValue<int>("Mute? (1 yes / 0 no): ");
                    session.setTrackMuted(index, mute != 0);
                    std::cout << "Track mute updated.\n";
                    break;
                }
                case 6: {
                    const std::size_t index = askValue<std::size_t>("Track index: ");
                    const double start = askValue<double>("Trim start seconds: ");
                    const double end = askValue<double>("Trim end seconds: ");
                    session.trimTrack(index, start, end);
                    std::cout << "Track trimmed.\n";
                    break;
                }
                case 7: {
                    const std::size_t index = askValue<std::size_t>("Track index: ");
                    const double seconds = askValue<double>("Fade-in seconds: ");
                    session.fadeInTrack(index, seconds);
                    std::cout << "Fade-in applied.\n";
                    break;
                }
                case 8: {
                    const std::size_t index = askValue<std::size_t>("Track index: ");
                    const double seconds = askValue<double>("Fade-out seconds: ");
                    session.fadeOutTrack(index, seconds);
                    std::cout << "Fade-out applied.\n";
                    break;
                }
                case 9: {
                    const std::size_t index = askValue<std::size_t>("Track index: ");
                    session.removeTrack(index);
                    std::cout << "Track removed.\n";
                    break;
                }
                case 10:
                    generateFromApi(session);
                    break;
                case 11:
                    exportMix(session);
                    break;
                case 12:
                    playTrack(session);
                    break;
                case 13:
                    playTrackSegment(session);
                    break;
                case 14:
                    playback::stop();
                    std::cout << "Playback stopped.\n";
                    break;
                default:
                    std::cout << "Unknown choice.\n";
                    break;
            }
        } catch (const std::exception& ex) {
            std::cout << "Error: " << ex.what() << "\n";
        }
    }

    return 0;
}
