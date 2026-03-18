#pragma once

#include <string>

class ApiClient {
public:
    // Sends JSON payload to an endpoint and writes raw WAV response bytes to outputWavPath.
    // Expected API behavior:
    // - POST endpoint URL
    // - Authorization: Bearer <apiKey>
    // - Content-Type: application/json
    // - JSON body: {"prompt":"...","duration_seconds":N,"format":"wav"}
    // - Response body: WAV bytes
    static void generateSoundEffect(
        const std::string& endpoint,
        const std::string& apiKey,
        const std::string& prompt,
        int durationSeconds,
        const std::string& outputWavPath);
};
