# Audio Mixer (C++)

A command-line audio layering app in C++ that can:

- Import WAV audio clips
- Layer/mix multiple clips on a timeline
- Edit tracks (move, gain, mute, trim, fade in/out)
- Export the mixed result as a new WAV file
- Call an API to generate a new sound effect WAV, then import it

This project now ships with both:

- `audio_mixer` (CLI)
- `audio_mixer_gui` (Qt desktop GUI)

## Requirements

- CMake 3.18+
- C++17 compiler
- Windows SDK / WinHTTP (for API requests)
- Qt 6 Widgets (or Qt 5 Widgets fallback)

## Build (Windows, from this project root)

```powershell
cmake -S . -B build
cmake --build build --config Release
```

If CMake cannot find Qt, pass your Qt install prefix (example):

```powershell
cmake -S . -B build -DCMAKE_PREFIX_PATH="C:/Qt/6.7.2/msvc2019_64"
cmake --build build --config Release
```

When Qt Widgets is not found, only the CLI target is generated.

Executable output is typically:

- `build/Release/audio_mixer.exe` (MSVC multi-config)
- `build/Release/audio_mixer_gui.exe` (MSVC multi-config)
- or `build/audio_mixer.exe` (single-config)

## Run

```powershell
./build/Release/audio_mixer.exe
```

(or adjust path to your generated executable)

## Run Desktop GUI (Windows)

```powershell
./build/Release/audio_mixer_gui.exe
```

The GUI supports:

- Importing WAV clips and track layering
- Track edits (move, gain, mute, trim, fade in/out)
- Track preview playback (full track or selected segment)
- API-based SFX generation + direct import
- Mix export to a WAV file
- Mouse-driven timeline editing (drag clips horizontally to move start time)
- Waveform timeline panel with zoom (mouse wheel)

CLI now also includes:

- Play track
- Play track segment
- Stop playback

## WAV Support

This implementation currently supports:

- RIFF/WAVE
- PCM format
- 16-bit samples

All tracks in one session must have the same sample rate and channel count.

## API Sound-Effect Generation

From the app menu, choose `Generate SFX from API and import`.

You will provide:

- API endpoint URL
- Prompt text
- Duration seconds
- Output WAV path
- API key (or set `SFX_API_KEY` environment variable)

Expected API contract:

- `POST` request
- `Authorization: Bearer <apiKey>`
- `Content-Type: application/json`
- JSON body:

```json
{"prompt":"rain hitting metal roof","duration_seconds":4,"format":"wav"}
```

- Response body is raw WAV bytes

## Notes

- Keep API keys out of source code (use env vars).
- For a GUI DAW-like experience, this can be extended with JUCE + waveform/timeline UI.
