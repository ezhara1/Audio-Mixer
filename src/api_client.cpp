#include "api_client.hpp"

#include <windows.h>
#include <winhttp.h>

#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#pragma comment(lib, "winhttp.lib")

namespace {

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

std::string escapeJson(const std::string& text) {
    std::string escaped;
    escaped.reserve(text.size());
    for (char c : text) {
        switch (c) {
            case '"': escaped += "\\\""; break;
            case '\\': escaped += "\\\\"; break;
            case '\n': escaped += "\\n"; break;
            case '\r': escaped += "\\r"; break;
            case '\t': escaped += "\\t"; break;
            default: escaped += c; break;
        }
    }
    return escaped;
}

struct ParsedUrl {
    std::wstring host;
    std::wstring pathAndQuery;
    INTERNET_PORT port = 0;
    bool secure = false;
};

ParsedUrl parseUrl(const std::string& endpoint) {
    const std::wstring endpointWide = toWide(endpoint);

    URL_COMPONENTS components{};
    components.dwStructSize = sizeof(components);

    wchar_t hostBuffer[256]{};
    wchar_t pathBuffer[2048]{};
    wchar_t extraInfoBuffer[2048]{};

    components.lpszHostName = hostBuffer;
    components.dwHostNameLength = static_cast<DWORD>(sizeof(hostBuffer) / sizeof(hostBuffer[0]));
    components.lpszUrlPath = pathBuffer;
    components.dwUrlPathLength = static_cast<DWORD>(sizeof(pathBuffer) / sizeof(pathBuffer[0]));
    components.lpszExtraInfo = extraInfoBuffer;
    components.dwExtraInfoLength = static_cast<DWORD>(sizeof(extraInfoBuffer) / sizeof(extraInfoBuffer[0]));

    if (!WinHttpCrackUrl(endpointWide.c_str(), 0, 0, &components)) {
        throw std::runtime_error("Invalid API endpoint URL.");
    }

    ParsedUrl parsed;
    parsed.host.assign(components.lpszHostName, components.dwHostNameLength);
    parsed.pathAndQuery.assign(components.lpszUrlPath, components.dwUrlPathLength);
    if (components.dwExtraInfoLength > 0) {
        parsed.pathAndQuery.append(components.lpszExtraInfo, components.dwExtraInfoLength);
    }
    if (parsed.pathAndQuery.empty()) {
        parsed.pathAndQuery = L"/";
    }
    parsed.port = components.nPort;
    parsed.secure = (components.nScheme == INTERNET_SCHEME_HTTPS);

    return parsed;
}

} // namespace

void ApiClient::generateSoundEffect(
    const std::string& endpoint,
    const std::string& apiKey,
    const std::string& prompt,
    int durationSeconds,
    const std::string& outputWavPath) {

    if (endpoint.empty() || apiKey.empty()) {
        throw std::invalid_argument("Endpoint and API key are required.");
    }
    if (durationSeconds <= 0) {
        throw std::invalid_argument("durationSeconds must be greater than zero.");
    }

    const ParsedUrl parsed = parseUrl(endpoint);

    HINTERNET session = WinHttpOpen(
        L"AudioMixer/1.0",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0);
    if (session == nullptr) {
        throw std::runtime_error("WinHttpOpen failed.");
    }

    HINTERNET connect = WinHttpConnect(session, parsed.host.c_str(), parsed.port, 0);
    if (connect == nullptr) {
        WinHttpCloseHandle(session);
        throw std::runtime_error("WinHttpConnect failed.");
    }

    const DWORD requestFlags = parsed.secure ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET request = WinHttpOpenRequest(
        connect,
        L"POST",
        parsed.pathAndQuery.c_str(),
        nullptr,
        WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES,
        requestFlags);
    if (request == nullptr) {
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        throw std::runtime_error("WinHttpOpenRequest failed.");
    }

    const std::string payload =
        "{\"prompt\":\"" + escapeJson(prompt) + "\",\"duration_seconds\":" +
        std::to_string(durationSeconds) + ",\"format\":\"wav\"}";

    const std::wstring headers =
        L"Content-Type: application/json\r\n" +
        toWide("Authorization: Bearer " + apiKey + "\r\n");

    const BOOL sendOk = WinHttpSendRequest(
        request,
        headers.c_str(),
        static_cast<DWORD>(headers.size()),
        reinterpret_cast<LPVOID>(const_cast<char*>(payload.data())),
        static_cast<DWORD>(payload.size()),
        static_cast<DWORD>(payload.size()),
        0);

    if (!sendOk || !WinHttpReceiveResponse(request, nullptr)) {
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        throw std::runtime_error("API request failed during send/receive.");
    }

    DWORD statusCode = 0;
    DWORD statusCodeSize = sizeof(statusCode);
    if (!WinHttpQueryHeaders(
            request,
            WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX,
            &statusCode,
            &statusCodeSize,
            WINHTTP_NO_HEADER_INDEX)) {
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        throw std::runtime_error("Unable to read HTTP status code.");
    }

    std::vector<char> responseData;
    while (true) {
        DWORD available = 0;
        if (!WinHttpQueryDataAvailable(request, &available)) {
            WinHttpCloseHandle(request);
            WinHttpCloseHandle(connect);
            WinHttpCloseHandle(session);
            throw std::runtime_error("Failed reading response data length.");
        }

        if (available == 0) {
            break;
        }

        const std::size_t oldSize = responseData.size();
        responseData.resize(oldSize + available);

        DWORD downloaded = 0;
        if (!WinHttpReadData(request, responseData.data() + oldSize, available, &downloaded)) {
            WinHttpCloseHandle(request);
            WinHttpCloseHandle(connect);
            WinHttpCloseHandle(session);
            throw std::runtime_error("Failed while reading response body.");
        }
        responseData.resize(oldSize + downloaded);
    }

    WinHttpCloseHandle(request);
    WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);

    if (statusCode < 200 || statusCode >= 300) {
        throw std::runtime_error("API request returned HTTP status " + std::to_string(statusCode));
    }
    if (responseData.size() < 12U) {
        throw std::runtime_error("API response is too small to be a WAV file.");
    }

    std::ofstream output(outputWavPath, std::ios::binary);
    if (!output) {
        throw std::runtime_error("Unable to open output file: " + outputWavPath);
    }
    output.write(responseData.data(), static_cast<std::streamsize>(responseData.size()));
    if (!output) {
        throw std::runtime_error("Failed writing API WAV response to file.");
    }
}
