#include "prompt_manager.h"

#include <cstdlib>
#include <regex>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#endif

namespace {
#ifdef _WIN32
std::wstring ToWide(const std::string& input) {
    if (input.empty()) {
        return {};
    }

    const int required = MultiByteToWideChar(CP_UTF8, 0, input.c_str(), -1, nullptr, 0);
    if (required <= 0) {
        throw std::runtime_error("Failed to convert UTF-8 string to UTF-16.");
    }

    std::wstring wide(static_cast<size_t>(required), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, input.c_str(), -1, wide.data(), required);
    wide.pop_back();
    return wide;
}

struct ParsedUrl {
    std::wstring host;
    INTERNET_PORT port = 0;
    std::wstring path;
    bool secure = false;
};

ParsedUrl ParseUrl(const std::string& url) {
    URL_COMPONENTS components{};
    components.dwStructSize = sizeof(components);

    wchar_t host_name[256] = {};
    wchar_t url_path[1024] = {};

    components.lpszHostName = host_name;
    components.dwHostNameLength = static_cast<DWORD>(std::size(host_name));
    components.lpszUrlPath = url_path;
    components.dwUrlPathLength = static_cast<DWORD>(std::size(url_path));

    const std::wstring wide_url = ToWide(url);
    if (!WinHttpCrackUrl(wide_url.c_str(), 0, 0, &components)) {
        throw std::runtime_error("Invalid URL: " + url);
    }

    ParsedUrl parsed;
    parsed.host.assign(components.lpszHostName, components.dwHostNameLength);
    parsed.port = components.nPort;
    parsed.path.assign(components.lpszUrlPath, components.dwUrlPathLength);
    parsed.secure = (components.nScheme == INTERNET_SCHEME_HTTPS);

    if (parsed.path.empty()) {
        parsed.path = L"/";
    }

    return parsed;
}

std::string EscapeJson(const std::string& text) {
    std::string out;
    out.reserve(text.size() + 16);
    for (char c : text) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '"': out += "\\\""; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: out += c; break;
        }
    }
    return out;
}

std::string BuildRequestBody(const PromptManagerConfig& config, const std::string& prompt, const std::string& mode) {
    const std::string system =
        "You rewrite prompts for generative media workflows. Return one concise enhanced prompt. "
        "Do not add markdown or explanations.";
    const std::string user = "mode=" + mode + "\\ninput=" + prompt;

    return "{"
           "\"model\":\"" + EscapeJson(config.model) + "\","
           "\"messages\":["
             "{\"role\":\"system\",\"content\":\"" + EscapeJson(system) + "\"},"
             "{\"role\":\"user\",\"content\":\"" + EscapeJson(user) + "\"}"
           "]"
           "}";
}

std::string ExtractAssistantContent(const std::string& response) {
    const std::regex content_pattern("\"content\"\\s*:\\s*\"((?:\\\\.|[^\"])*)\"");
    std::smatch match;
    if (!std::regex_search(response, match, content_pattern) || match.size() < 2) {
        throw std::runtime_error("Prompt API response missing assistant content.");
    }

    std::string content = match[1];
    content = std::regex_replace(content, std::regex("\\\\n"), "\n");
    content = std::regex_replace(content, std::regex("\\\\\""), "\"");
    content = std::regex_replace(content, std::regex("\\\\\\\\"), "\\");
    return content;
}

std::string PostJson(const PromptManagerConfig& config, const std::string& api_key, const std::string& body) {
    const ParsedUrl parsed = ParseUrl(config.endpoint);

    HINTERNET session = WinHttpOpen(L"agentic_ai/0.1", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) {
        throw std::runtime_error("WinHttpOpen failed.");
    }

    HINTERNET connection = WinHttpConnect(session, parsed.host.c_str(), parsed.port, 0);
    if (!connection) {
        WinHttpCloseHandle(session);
        throw std::runtime_error("WinHttpConnect failed.");
    }

    const DWORD request_flags = parsed.secure ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET request = WinHttpOpenRequest(connection, L"POST", parsed.path.c_str(), nullptr,
                                           WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, request_flags);
    if (!request) {
        WinHttpCloseHandle(connection);
        WinHttpCloseHandle(session);
        throw std::runtime_error("WinHttpOpenRequest failed.");
    }

    const int timeout_ms = config.timeout_seconds * 1000;
    WinHttpSetTimeouts(request, timeout_ms, timeout_ms, timeout_ms, timeout_ms);

    const std::wstring headers =
        L"Content-Type: application/json\r\n"
        + std::wstring(L"Authorization: Bearer ") + ToWide(api_key) + L"\r\n";

    const BOOL sent = WinHttpSendRequest(
        request,
        headers.c_str(),
        static_cast<DWORD>(headers.size()),
        (LPVOID)body.data(),
        static_cast<DWORD>(body.size()),
        static_cast<DWORD>(body.size()),
        0);

    if (!sent || !WinHttpReceiveResponse(request, nullptr)) {
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connection);
        WinHttpCloseHandle(session);
        throw std::runtime_error("Prompt API request failed.");
    }

    DWORD status_code = 0;
    DWORD status_size = sizeof(status_code);
    if (!WinHttpQueryHeaders(request,
                             WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX,
                             &status_code,
                             &status_size,
                             WINHTTP_NO_HEADER_INDEX)) {
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connection);
        WinHttpCloseHandle(session);
        throw std::runtime_error("Unable to read Prompt API status code.");
    }

    std::string response;
    DWORD bytes_available = 0;
    while (WinHttpQueryDataAvailable(request, &bytes_available) && bytes_available > 0) {
        std::string buffer(bytes_available, '\0');
        DWORD bytes_read = 0;
        if (!WinHttpReadData(request, buffer.data(), bytes_available, &bytes_read)) {
            WinHttpCloseHandle(request);
            WinHttpCloseHandle(connection);
            WinHttpCloseHandle(session);
            throw std::runtime_error("Unable to read Prompt API response body.");
        }

        buffer.resize(bytes_read);
        response += buffer;
    }

    WinHttpCloseHandle(request);
    WinHttpCloseHandle(connection);
    WinHttpCloseHandle(session);

    if (status_code < 200 || status_code >= 300) {
        throw std::runtime_error("Prompt API returned HTTP " + std::to_string(status_code));
    }

    return response;
}
#endif

class KimiPromptProvider final : public IPromptProvider {
public:
    KimiPromptProvider(PromptManagerConfig config, std::string api_key)
        : config_(std::move(config)), api_key_(std::move(api_key)) {}

    std::string Enhance(const std::string& prompt, const std::string& mode) override {
#ifdef _WIN32
        const std::string body = BuildRequestBody(config_, prompt, mode);
        const std::string response = PostJson(config_, api_key_, body);
        return ExtractAssistantContent(response);
#else
        (void)prompt;
        (void)mode;
        throw std::runtime_error("Kimi provider is implemented for Windows only.");
#endif
    }

private:
    PromptManagerConfig config_;
    std::string api_key_;
};

std::string ReadApiKeyFromEnv(const std::string& env_var_name) {
    const char* value = std::getenv(env_var_name.c_str());
    if (!value || std::string(value).empty()) {
        throw std::runtime_error("Missing API key environment variable: " + env_var_name);
    }
    return std::string(value);
}
} // namespace

std::string PromptManager::EnhanceWithFallback(const AppConfig& config, const std::string& prompt, const std::string& mode) {
    if (!config.prompt_manager.enabled) {
        return prompt;
    }

    if (config.prompt_manager.provider != "kimi_k2_6") {
        return prompt;
    }

    try {
        const std::string api_key = ReadApiKeyFromEnv(config.prompt_manager.api_key_env);
        KimiPromptProvider provider(config.prompt_manager, api_key);
        const std::string enhanced = provider.Enhance(prompt, mode);
        return enhanced.empty() ? prompt : enhanced;
    } catch (...) {
        return prompt;
    }
}