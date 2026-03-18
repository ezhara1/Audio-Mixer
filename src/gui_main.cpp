#include "api_client.hpp"
#include "audio_engine.hpp"
#include "wav_io.hpp"

#include <windows.h>
#include <commdlg.h>

#include <exception>
#include <cstdlib>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {

enum ControlId {
    ID_TRACK_LIST = 100,
    ID_STATUS = 101,

    ID_EDIT_FILE = 200,
    ID_EDIT_START = 201,
    ID_EDIT_GAIN = 202,
    ID_EDIT_TRIM_START = 203,
    ID_EDIT_TRIM_END = 204,
    ID_EDIT_FADE = 205,

    ID_EDIT_API_ENDPOINT = 300,
    ID_EDIT_API_PROMPT = 301,
    ID_EDIT_API_DURATION = 302,
    ID_EDIT_API_KEY = 303,
    ID_EDIT_API_OUTPUT = 304,

    ID_BTN_BROWSE_IMPORT = 400,
    ID_BTN_IMPORT = 401,
    ID_BTN_MOVE = 402,
    ID_BTN_GAIN = 403,
    ID_BTN_MUTE = 404,
    ID_BTN_TRIM = 405,
    ID_BTN_FADE_IN = 406,
    ID_BTN_FADE_OUT = 407,
    ID_BTN_REMOVE = 408,

    ID_BTN_BROWSE_API_OUTPUT = 500,
    ID_BTN_GENERATE = 501,

    ID_BTN_EXPORT = 600
};

struct GuiState {
    AudioSession session;

    HWND trackList = nullptr;
    HWND status = nullptr;

    HWND editFile = nullptr;
    HWND editStart = nullptr;
    HWND editGain = nullptr;
    HWND editTrimStart = nullptr;
    HWND editTrimEnd = nullptr;
    HWND editFade = nullptr;

    HWND editApiEndpoint = nullptr;
    HWND editApiPrompt = nullptr;
    HWND editApiDuration = nullptr;
    HWND editApiKey = nullptr;
    HWND editApiOutput = nullptr;
};

std::string getEditText(HWND handle) {
    const int length = GetWindowTextLengthA(handle);
    if (length <= 0) {
        return "";
    }

    std::string text(static_cast<std::size_t>(length + 1), '\0');
    GetWindowTextA(handle, text.data(), length + 1);
    text.resize(static_cast<std::size_t>(length));
    return text;
}

void setEditText(HWND handle, const std::string& text) {
    SetWindowTextA(handle, text.c_str());
}

void setStatus(GuiState* state, const std::string& text) {
    if (state != nullptr && state->status != nullptr) {
        SetWindowTextA(state->status, text.c_str());
    }
}

double parseDouble(const std::string& text, const char* label) {
    if (text.empty()) {
        throw std::invalid_argument(std::string(label) + " is required.");
    }

    try {
        return std::stod(text);
    } catch (...) {
        throw std::invalid_argument(std::string("Invalid number for ") + label + ".");
    }
}

float parseFloat(const std::string& text, const char* label) {
    if (text.empty()) {
        throw std::invalid_argument(std::string(label) + " is required.");
    }

    try {
        return std::stof(text);
    } catch (...) {
        throw std::invalid_argument(std::string("Invalid number for ") + label + ".");
    }
}

int parseInt(const std::string& text, const char* label) {
    if (text.empty()) {
        throw std::invalid_argument(std::string(label) + " is required.");
    }

    try {
        return std::stoi(text);
    } catch (...) {
        throw std::invalid_argument(std::string("Invalid integer for ") + label + ".");
    }
}

std::size_t requireSelectedTrack(HWND listHandle) {
    const LRESULT selected = SendMessageA(listHandle, LB_GETCURSEL, 0, 0);
    if (selected == LB_ERR) {
        throw std::runtime_error("Select a track first.");
    }
    return static_cast<std::size_t>(selected);
}

void refreshTrackList(GuiState* state) {
    SendMessageA(state->trackList, LB_RESETCONTENT, 0, 0);

    const auto& tracks = state->session.tracks();
    for (std::size_t i = 0; i < tracks.size(); ++i) {
        const Track& t = tracks[i];
        const double duration =
            static_cast<double>(t.clip.frameCount()) / static_cast<double>(t.clip.sampleRate);

        std::ostringstream line;
        line << "[" << i << "] start=" << std::fixed << std::setprecision(2)
             << t.startSeconds << "s duration=" << duration << "s gain=" << t.gain
             << " " << (t.muted ? "(muted)" : "(active)");

        SendMessageA(state->trackList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(line.str().c_str()));
    }
}

std::string showOpenWavDialog(HWND owner) {
    char filePath[MAX_PATH] = "";

    OPENFILENAMEA ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = "WAV Files\0*.wav\0All Files\0*.*\0";
    ofn.lpstrFile = filePath;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    ofn.lpstrDefExt = "wav";

    if (GetOpenFileNameA(&ofn)) {
        return filePath;
    }
    return "";
}

std::string showSaveWavDialog(HWND owner) {
    char filePath[MAX_PATH] = "";

    OPENFILENAMEA ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = "WAV Files\0*.wav\0All Files\0*.*\0";
    ofn.lpstrFile = filePath;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    ofn.lpstrDefExt = "wav";

    if (GetSaveFileNameA(&ofn)) {
        return filePath;
    }
    return "";
}

void showError(HWND owner, const std::string& message) {
    MessageBoxA(owner, message.c_str(), "Audio Mixer Error", MB_OK | MB_ICONERROR);
}

void showInfo(HWND owner, const std::string& message) {
    MessageBoxA(owner, message.c_str(), "Audio Mixer", MB_OK | MB_ICONINFORMATION);
}

LRESULT CALLBACK windowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<GuiState*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));

    switch (message) {
        case WM_CREATE: {
            auto* createStruct = reinterpret_cast<CREATESTRUCTA*>(lParam);
            auto* newState = new GuiState();
            SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(newState));

            const HFONT font = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
            auto makeLabel = [&](const char* text, int x, int y, int w, int hgt) {
                HWND control = CreateWindowExA(0, "STATIC", text, WS_CHILD | WS_VISIBLE,
                                               x, y, w, hgt, hwnd, nullptr, createStruct->hInstance, nullptr);
                SendMessageA(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
                return control;
            };
            auto makeEdit = [&](int id, const char* text, int x, int y, int w, int hgt) {
                HWND control = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", text,
                                               WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                               x, y, w, hgt, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), createStruct->hInstance,
                                               nullptr);
                SendMessageA(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
                return control;
            };
            auto makeButton = [&](int id, const char* text, int x, int y, int w, int hgt) {
                HWND control = CreateWindowExA(0, "BUTTON", text, WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                               x, y, w, hgt, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), createStruct->hInstance,
                                               nullptr);
                SendMessageA(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
                return control;
            };

            makeLabel("Tracks", 10, 10, 120, 20);
            newState->trackList = CreateWindowExA(
                WS_EX_CLIENTEDGE, "LISTBOX", "", WS_CHILD | WS_VISIBLE | LBS_NOTIFY | WS_VSCROLL,
                10, 30, 520, 250, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_TRACK_LIST)),
                createStruct->hInstance, nullptr);
            SendMessageA(newState->trackList, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);

            makeLabel("File", 10, 290, 50, 20);
            newState->editFile = makeEdit(ID_EDIT_FILE, "", 60, 288, 360, 24);
            makeButton(ID_BTN_BROWSE_IMPORT, "Browse", 430, 288, 100, 24);

            makeLabel("Start(s)", 10, 320, 60, 20);
            newState->editStart = makeEdit(ID_EDIT_START, "0", 70, 318, 80, 24);

            makeLabel("Gain", 160, 320, 40, 20);
            newState->editGain = makeEdit(ID_EDIT_GAIN, "1.0", 205, 318, 80, 24);

            makeLabel("Trim Start", 300, 320, 70, 20);
            newState->editTrimStart = makeEdit(ID_EDIT_TRIM_START, "0", 375, 318, 70, 24);

            makeLabel("Trim End", 455, 320, 60, 20);
            newState->editTrimEnd = makeEdit(ID_EDIT_TRIM_END, "1", 515, 318, 70, 24);

            makeLabel("Fade(s)", 595, 320, 55, 20);
            newState->editFade = makeEdit(ID_EDIT_FADE, "0.5", 655, 318, 80, 24);

            makeButton(ID_BTN_IMPORT, "Import WAV", 10, 355, 110, 28);
            makeButton(ID_BTN_MOVE, "Move", 130, 355, 80, 28);
            makeButton(ID_BTN_GAIN, "Set Gain", 220, 355, 90, 28);
            makeButton(ID_BTN_MUTE, "Toggle Mute", 320, 355, 100, 28);
            makeButton(ID_BTN_TRIM, "Trim", 430, 355, 80, 28);
            makeButton(ID_BTN_FADE_IN, "Fade In", 520, 355, 80, 28);
            makeButton(ID_BTN_FADE_OUT, "Fade Out", 610, 355, 80, 28);
            makeButton(ID_BTN_REMOVE, "Remove", 700, 355, 80, 28);

            makeLabel("API Endpoint", 10, 400, 100, 20);
            newState->editApiEndpoint = makeEdit(ID_EDIT_API_ENDPOINT, "https://api.example.com/sfx", 115, 398, 520, 24);
            makeLabel("Prompt", 10, 430, 80, 20);
            newState->editApiPrompt = makeEdit(ID_EDIT_API_PROMPT, "metal hit impact", 115, 428, 520, 24);
            makeLabel("Duration", 10, 460, 80, 20);
            newState->editApiDuration = makeEdit(ID_EDIT_API_DURATION, "2", 115, 458, 80, 24);
            makeLabel("API Key", 210, 460, 60, 20);
            newState->editApiKey = makeEdit(ID_EDIT_API_KEY, "", 275, 458, 360, 24);
            makeLabel("API WAV Out", 10, 490, 95, 20);
            newState->editApiOutput = makeEdit(ID_EDIT_API_OUTPUT, "generated_sfx.wav", 115, 488, 430, 24);
            makeButton(ID_BTN_BROWSE_API_OUTPUT, "Browse", 555, 488, 80, 24);
            makeButton(ID_BTN_GENERATE, "Generate SFX + Import", 645, 458, 160, 54);

            makeButton(ID_BTN_EXPORT, "Export Mixed WAV", 10, 530, 160, 32);

            newState->status = CreateWindowExA(
                WS_EX_CLIENTEDGE,
                "STATIC",
                "Ready.",
                WS_CHILD | WS_VISIBLE | SS_LEFT,
                10,
                575,
                950,
                26,
                hwnd,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_STATUS)),
                createStruct->hInstance,
                nullptr);
            SendMessageA(newState->status, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);

            return 0;
        }

        case WM_COMMAND: {
            if (state == nullptr) {
                return 0;
            }

            const int id = LOWORD(wParam);
            try {
                switch (id) {
                    case ID_BTN_BROWSE_IMPORT: {
                        const std::string path = showOpenWavDialog(hwnd);
                        if (!path.empty()) {
                            setEditText(state->editFile, path);
                        }
                        break;
                    }
                    case ID_BTN_IMPORT: {
                        const std::string path = getEditText(state->editFile);
                        const double start = parseDouble(getEditText(state->editStart), "Start(s)");
                        const float gain = parseFloat(getEditText(state->editGain), "Gain");
                        state->session.importWav(path, start, gain);
                        refreshTrackList(state);
                        setStatus(state, "Track imported.");
                        break;
                    }
                    case ID_BTN_MOVE: {
                        const std::size_t index = requireSelectedTrack(state->trackList);
                        const double start = parseDouble(getEditText(state->editStart), "Start(s)");
                        state->session.moveTrack(index, start);
                        refreshTrackList(state);
                        setStatus(state, "Track moved.");
                        break;
                    }
                    case ID_BTN_GAIN: {
                        const std::size_t index = requireSelectedTrack(state->trackList);
                        const float gain = parseFloat(getEditText(state->editGain), "Gain");
                        state->session.setTrackGain(index, gain);
                        refreshTrackList(state);
                        setStatus(state, "Track gain updated.");
                        break;
                    }
                    case ID_BTN_MUTE: {
                        const std::size_t index = requireSelectedTrack(state->trackList);
                        const bool newMuted = !state->session.tracks()[index].muted;
                        state->session.setTrackMuted(index, newMuted);
                        refreshTrackList(state);
                        setStatus(state, newMuted ? "Track muted." : "Track unmuted.");
                        break;
                    }
                    case ID_BTN_TRIM: {
                        const std::size_t index = requireSelectedTrack(state->trackList);
                        const double start = parseDouble(getEditText(state->editTrimStart), "Trim Start");
                        const double end = parseDouble(getEditText(state->editTrimEnd), "Trim End");
                        state->session.trimTrack(index, start, end);
                        refreshTrackList(state);
                        setStatus(state, "Track trimmed.");
                        break;
                    }
                    case ID_BTN_FADE_IN: {
                        const std::size_t index = requireSelectedTrack(state->trackList);
                        const double seconds = parseDouble(getEditText(state->editFade), "Fade(s)");
                        state->session.fadeInTrack(index, seconds);
                        setStatus(state, "Fade-in applied.");
                        break;
                    }
                    case ID_BTN_FADE_OUT: {
                        const std::size_t index = requireSelectedTrack(state->trackList);
                        const double seconds = parseDouble(getEditText(state->editFade), "Fade(s)");
                        state->session.fadeOutTrack(index, seconds);
                        setStatus(state, "Fade-out applied.");
                        break;
                    }
                    case ID_BTN_REMOVE: {
                        const std::size_t index = requireSelectedTrack(state->trackList);
                        state->session.removeTrack(index);
                        refreshTrackList(state);
                        setStatus(state, "Track removed.");
                        break;
                    }
                    case ID_BTN_BROWSE_API_OUTPUT: {
                        const std::string path = showSaveWavDialog(hwnd);
                        if (!path.empty()) {
                            setEditText(state->editApiOutput, path);
                        }
                        break;
                    }
                    case ID_BTN_GENERATE: {
                        const std::string endpoint = getEditText(state->editApiEndpoint);
                        const std::string prompt = getEditText(state->editApiPrompt);
                        const int duration = parseInt(getEditText(state->editApiDuration), "API Duration");
                        std::string apiKey = getEditText(state->editApiKey);
                        if (apiKey.empty()) {
                            char* keyFromEnv = nullptr;
                            std::size_t keyLen = 0;
                            if (_dupenv_s(&keyFromEnv, &keyLen, "SFX_API_KEY") == 0 && keyFromEnv != nullptr) {
                                apiKey.assign(keyFromEnv);
                                free(keyFromEnv);
                            }
                        }
                        const std::string output = getEditText(state->editApiOutput);
                        const double start = parseDouble(getEditText(state->editStart), "Start(s)");
                        const float gain = parseFloat(getEditText(state->editGain), "Gain");

                        ApiClient::generateSoundEffect(endpoint, apiKey, prompt, duration, output);
                        state->session.importWav(output, start, gain);
                        refreshTrackList(state);
                        setStatus(state, "Generated SFX and imported as track.");
                        break;
                    }
                    case ID_BTN_EXPORT: {
                        AudioBuffer mixed = state->session.mixDown();
                        if (mixed.empty()) {
                            throw std::runtime_error("No tracks to export.");
                        }
                        std::string out = showSaveWavDialog(hwnd);
                        if (out.empty()) {
                            break;
                        }
                        wav::writeWavFile(out, mixed);
                        setStatus(state, "Mix exported: " + out);
                        showInfo(hwnd, "Export complete.");
                        break;
                    }
                    default:
                        break;
                }
            } catch (const std::exception& ex) {
                setStatus(state, std::string("Error: ") + ex.what());
                showError(hwnd, ex.what());
            }
            return 0;
        }

        case WM_DESTROY: {
            delete state;
            PostQuitMessage(0);
            return 0;
        }

        default:
            break;
    }

    return DefWindowProcA(hwnd, message, wParam, lParam);
}

} // namespace

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int showCommand) {
    const char* className = "AudioMixerWindowClass";

    WNDCLASSEXA wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = windowProc;
    wc.hInstance = instance;
    wc.lpszClassName = className;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);

    if (!RegisterClassExA(&wc)) {
        MessageBoxA(nullptr, "Failed to register window class.", "Audio Mixer", MB_OK | MB_ICONERROR);
        return 1;
    }

    HWND hwnd = CreateWindowExA(
        0,
        className,
        "Audio Mixer Desktop",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        980,
        680,
        nullptr,
        nullptr,
        instance,
        nullptr);

    if (hwnd == nullptr) {
        MessageBoxA(nullptr, "Failed to create main window.", "Audio Mixer", MB_OK | MB_ICONERROR);
        return 1;
    }

    ShowWindow(hwnd, showCommand);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessageA(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }

    return static_cast<int>(msg.wParam);
}
