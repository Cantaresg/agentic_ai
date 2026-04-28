#include "comfy_client.h"

#include <chrono>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <regex>
#include <stdexcept>
#include <string>
#include <thread>

#include <nlohmann/json.hpp>

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#endif

namespace {
using json = nlohmann::json;

std::string BasenameFile(std::string path) {
    while (!path.empty() && (path.back() == '/' || path.back() == '\\')) {
        path.pop_back();
    }
    const auto pos_slash = path.find_last_of("/\\");
    if (pos_slash != std::string::npos) {
        path.erase(0, pos_slash + 1);
    }
    return path;
}

bool EndsWithIgnoreCase(const std::string& value, const char* suffix) {
    const auto len = std::strlen(suffix);
    if (value.size() < len) {
        return false;
    }
    for (size_t i = 0; i < len; ++i) {
        const unsigned char a = static_cast<unsigned char>(value[value.size() - len + i]);
        const unsigned char b = static_cast<unsigned char>(suffix[i]);
        if (std::tolower(a) != std::tolower(b)) {
            return false;
        }
    }
    return true;
}

std::string MediaClassForBucketAndName(const std::string& bucket_key, const std::string& filename_lower) {
    const bool is_video_ext = EndsWithIgnoreCase(filename_lower, ".mp4") ||
                              EndsWithIgnoreCase(filename_lower, ".webm") ||
                              EndsWithIgnoreCase(filename_lower, ".mkv") ||
                              EndsWithIgnoreCase(filename_lower, ".mov") ||
                              EndsWithIgnoreCase(filename_lower, ".m4v") ||
                              EndsWithIgnoreCase(filename_lower, ".avi");
    const bool is_gif_ext = EndsWithIgnoreCase(filename_lower, ".gif");

    if (bucket_key == "videos") {
        return "videos";
    }
    if (bucket_key == "gifs") {
        return "gifs";
    }
    if (bucket_key == "images") {
        if (is_video_ext) {
            return "videos";
        }
        if (is_gif_ext) {
            return "gifs";
        }
        return "images";
    }
    if (is_video_ext) {
        return "videos";
    }
    if (is_gif_ext) {
        return "gifs";
    }
    return "images";
}

std::string JsonFilenameToString(const json& item) {
    if (!item.contains("filename")) {
        return {};
    }
    const json& fn = item["filename"];
    if (fn.is_string()) {
        return fn.get<std::string>();
    }
    if (fn.is_number_integer()) {
        return std::to_string(fn.get<std::int64_t>());
    }
    if (fn.is_number_unsigned()) {
        return std::to_string(fn.get<std::uint64_t>());
    }
    return {};
}

// VideoHelper / some Wan nodes set fullpath (and sometimes omit filename) in history UI dicts.
std::string JsonFullPathToString(const json& item) {
    if (!item.contains("fullpath")) {
        return {};
    }
    const json& p = item["fullpath"];
    if (!p.is_string()) {
        return {};
    }
    return p.get<std::string>();
}

// Prefer explicit filename, then VHS/Comfy fullpath, then a bare "name" string (rare custom nodes).
std::string ResolveFileRefBasename(const json& item) {
    std::string direct = JsonFilenameToString(item);
    if (!direct.empty()) {
        return BasenameFile(direct);
    }
    const std::string from_full = JsonFullPathToString(item);
    if (!from_full.empty()) {
        return BasenameFile(from_full);
    }
    if (item.contains("name") && item["name"].is_string()) {
        return BasenameFile(item["name"].get<std::string>());
    }
    return {};
}

bool TryAppendOutputItem(const json& item,
                        const std::string& bucket_key,
                        std::vector<ComfyOutputFile>& files) {
    if (!item.is_object()) {
        return false;
    }
    std::string filename = ResolveFileRefBasename(item);
    if (filename.empty()) {
        return false;
    }
    std::string filename_lower = filename;
    for (char& c : filename_lower) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    ComfyOutputFile f;
    f.filename = std::move(filename);
    f.subfolder = item.value("subfolder", "");
    f.type = item.contains("type") && item["type"].is_string() ? item["type"].get<std::string>() : "output";
    f.media_class = MediaClassForBucketAndName(bucket_key, filename_lower);
    files.push_back(std::move(f));
    return true;
}

const json* ResolveHistoryEntry(const json& root, const std::string& prompt_id) {
    if (!root.is_object()) {
        return nullptr;
    }
    const auto it = root.find(prompt_id);
    if (it != root.end() && it->is_object()) {
        return &*it;
    }
    if (root.contains("outputs") && root["outputs"].is_object()) {
        return &root;
    }
    return nullptr;
}

bool IsHistoryCompleted(const json& history_entry) {
    if (!history_entry.is_object()) {
        return false;
    }
    if (history_entry.contains("status") && history_entry["status"].is_object()) {
        const json& st = history_entry["status"];
        if (st.contains("completed") && st["completed"].is_boolean()) {
            return st["completed"].get<bool>();
        }
        if (st.contains("status_str") && st["status_str"].is_string()) {
            const std::string v = st["status_str"].get<std::string>();
            if (v == "success" || v == "error") {
                return true;
            }
        }
    }
    // Legacy shape fallback: if outputs exist, history is finalized.
    if (history_entry.contains("outputs")) {
        return true;
    }
    return false;
}

bool IsHistoryHardError(const json& history_entry) {
    if (!history_entry.is_object() || !history_entry.contains("status") || !history_entry["status"].is_object()) {
        return false;
    }
    const json& st = history_entry["status"];
    return st.contains("status_str") && st["status_str"].is_string() && st["status_str"].get<std::string>() == "error";
}

std::string FormatHistoryDiagnostics(const json& history_entry) {
    std::string s;
    if (history_entry.contains("status") && history_entry["status"].is_object()) {
        const json& st = history_entry["status"];
        if (st.contains("status_str") && st["status_str"].is_string()) {
            s += "Comfy status: ";
            s += st["status_str"].get<std::string>();
            s += ". ";
        }
        if (st.contains("messages") && st["messages"].is_array()) {
            for (const auto& m : st["messages"]) {
                if (m.is_string()) {
                    s += m.get<std::string>();
                } else {
                    s += m.dump();
                }
                s += ' ';
            }
        }
    }
    if (s.empty()) {
        s = "No image/gif/video entries in history. ";
    }

    if (!history_entry.contains("outputs") || !history_entry["outputs"].is_object()) {
        s += "History entry has no outputs object. ";
        return s;
    }

    const json& outputs = history_entry["outputs"];
    s += "Output nodes: " + std::to_string(outputs.size()) + ". ";
    size_t arrays_seen = 0;
    size_t items_seen = 0;
    for (const auto& node_item : outputs.items()) {
        if (!node_item.value().is_object()) {
            continue;
        }
        for (const auto& bucket : node_item.value().items()) {
            if (!bucket.value().is_array()) {
                continue;
            }
            arrays_seen++;
            items_seen += bucket.value().size();
        }
    }
    s += "Arrays: " + std::to_string(arrays_seen) + ", array-items: " + std::to_string(items_seen) + ". ";
    return s;
}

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

std::wstring UrlEncode(const std::string& input) {
    static const char* hex = "0123456789ABCDEF";
    std::wstring out;
    for (unsigned char c : input) {
        const bool safe = (c >= 'A' && c <= 'Z') ||
                          (c >= 'a' && c <= 'z') ||
                          (c >= '0' && c <= '9') ||
                          c == '-' || c == '_' || c == '.' || c == '~';
        if (safe) {
            out.push_back(static_cast<wchar_t>(c));
        } else {
            out.push_back(L'%');
            out.push_back(static_cast<wchar_t>(hex[(c >> 4) & 0x0F]));
            out.push_back(static_cast<wchar_t>(hex[c & 0x0F]));
        }
    }
    return out;
}

struct ParsedUrl {
    std::wstring host;
    INTERNET_PORT port = 0;
    std::wstring path;
    bool secure = false;
};

ParsedUrl ParseBaseUrl(const std::string& url) {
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
        throw std::runtime_error("Invalid ComfyUI base_url: " + url);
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

std::wstring JoinPath(const std::wstring& base_path, const std::wstring& suffix) {
    if (base_path.empty() || base_path == L"/") {
        return L"/" + suffix;
    }
    if (base_path.back() == L'/') {
        return base_path + suffix;
    }
    return base_path + L"/" + suffix;
}

void SetTimeouts(HINTERNET request, const AppConfig& config) {
    const int timeout_ms = config.request_timeout_seconds * 1000;
    WinHttpSetTimeouts(request,
        config.connect_timeout_seconds * 1000,
        config.connect_timeout_seconds * 1000,
        timeout_ms,
        timeout_ms);
}

std::string ReadResponseBody(HINTERNET request) {
    std::string response;
    DWORD bytes_available = 0;
    while (WinHttpQueryDataAvailable(request, &bytes_available) && bytes_available > 0) {
        std::string buffer(bytes_available, '\0');
        DWORD bytes_read = 0;
        if (!WinHttpReadData(request, buffer.data(), bytes_available, &bytes_read)) {
            throw std::runtime_error("Unable to read ComfyUI response body.");
        }

        buffer.resize(bytes_read);
        response += buffer;
    }
    return response;
}

DWORD ReadStatus(HINTERNET request) {
    DWORD status_code = 0;
    DWORD size = sizeof(status_code);
    if (!WinHttpQueryHeaders(request,
                             WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX,
                             &status_code,
                             &size,
                             WINHTTP_NO_HEADER_INDEX)) {
        throw std::runtime_error("Unable to query HTTP status.");
    }
    return status_code;
}

std::string HttpJsonRequest(const AppConfig& config,
                            const ParsedUrl& parsed,
                            const std::wstring& method,
                            const std::wstring& path,
                            const std::string* body_or_null) {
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
    HINTERNET request = WinHttpOpenRequest(connection, method.c_str(), path.c_str(), nullptr,
                                           WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, request_flags);
    if (!request) {
        WinHttpCloseHandle(connection);
        WinHttpCloseHandle(session);
        throw std::runtime_error("WinHttpOpenRequest failed.");
    }

    SetTimeouts(request, config);

    std::wstring headers;
    const void* body_ptr = WINHTTP_NO_REQUEST_DATA;
    DWORD body_len = 0;
    if (body_or_null) {
        headers = L"Content-Type: application/json\r\n";
        body_ptr = body_or_null->data();
        body_len = static_cast<DWORD>(body_or_null->size());
    }

    const BOOL sent = WinHttpSendRequest(request,
                                         headers.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : headers.c_str(),
                                         headers.empty() ? 0 : static_cast<DWORD>(headers.size()),
                                         const_cast<void*>(body_ptr),
                                         body_len,
                                         body_len,
                                         0);

    if (!sent || !WinHttpReceiveResponse(request, nullptr)) {
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connection);
        WinHttpCloseHandle(session);
        throw std::runtime_error("ComfyUI HTTP request failed.");
    }

    const DWORD status = ReadStatus(request);
    const std::string response = ReadResponseBody(request);

    WinHttpCloseHandle(request);
    WinHttpCloseHandle(connection);
    WinHttpCloseHandle(session);

    if (status < 200 || status >= 300) {
        throw std::runtime_error("ComfyUI request returned HTTP " + std::to_string(status) + ": " + response);
    }

    return response;
}

void ScanHistoryForFileRefs(const json& j,
                            const std::string& bucket_hint,
                            std::vector<ComfyOutputFile>& out,
                            int depth) {
    if (depth > 8) {
        return;
    }
    if (j.is_array()) {
        for (const auto& el : j) {
            ScanHistoryForFileRefs(el, bucket_hint, out, depth + 1);
        }
        return;
    }
    if (!j.is_object()) {
        return;
    }

    const bool has_file_ref = j.contains("filename") || j.contains("fullpath") ||
                              (j.contains("name") && j["name"].is_string());
    if (has_file_ref) {
        TryAppendOutputItem(j, bucket_hint, out);
    }

    for (const auto& p : j.items()) {
        const std::string& k = p.key();
        if (k == "gifs" || k == "videos" || k == "images") {
            ScanHistoryForFileRefs(p.value(), k, out, depth + 1);
        } else if (p.value().is_object() || p.value().is_array()) {
            ScanHistoryForFileRefs(p.value(), bucket_hint, out, depth + 1);
        }
    }
}

void DedupeOutputFilesInPlace(std::vector<ComfyOutputFile>& files) {
    std::vector<ComfyOutputFile> u;
    u.reserve(files.size());
    for (ComfyOutputFile& f : files) {
        bool seen = false;
        for (const ComfyOutputFile& e : u) {
            if (e.filename == f.filename && e.subfolder == f.subfolder && e.type == f.type) {
                seen = true;
                break;
            }
        }
        if (!seen) {
            u.push_back(std::move(f));
        }
    }
    files = std::move(u);
}

std::vector<ComfyOutputFile> ParseOutputFiles(const json& history_entry) {
    std::vector<ComfyOutputFile> files;
    if (!history_entry.is_object() || !history_entry.contains("outputs")) {
        return files;
    }

    const json& outputs = history_entry["outputs"];
    if (!outputs.is_object()) {
        return files;
    }

    for (const auto& node_item : outputs.items()) {
        const json& node_out = node_item.value();
        if (!node_out.is_object()) {
            continue;
        }
        // Walk arrays/objects so we pick up fullpath-only refs (VHS) and any nested shape custom nodes use.
        ScanHistoryForFileRefs(node_out, "images", files, 0);
    }
    DedupeOutputFilesInPlace(files);
    return files;
}
#endif
} // namespace

std::vector<ComfyOutputFile> ComfyClient::FilterOutputsForDownload(const std::vector<ComfyOutputFile>& all) {
    std::vector<ComfyOutputFile> videos;
    std::vector<ComfyOutputFile> gifs;
    std::vector<ComfyOutputFile> images;
    videos.reserve(all.size());
    gifs.reserve(all.size());
    images.reserve(all.size());

    for (const auto& f : all) {
        if (f.media_class == "videos") {
            videos.push_back(f);
        } else if (f.media_class == "gifs") {
            gifs.push_back(f);
        } else {
            images.push_back(f);
        }
    }

    // If a final clip exists (VHS, etc.), download only that — skip piles of temp frame PNGs.
    if (!videos.empty()) {
        return videos;
    }
    if (!gifs.empty()) {
        return gifs;
    }
    // No video/gif in history: keep every image the graph reported (incl. ComfyUI_temp_*). Filtering
    // "non-temp" only would drop all frames when any stray non-temp image exists in the same run.
    return images;
}

ComfyClient::ComfyClient(AppConfig config) : config_(std::move(config)) {}

bool ComfyClient::PingSystemStats() const {
#ifdef _WIN32
    const ParsedUrl parsed = ParseBaseUrl(config_.comfy_base_url);
    const std::wstring path = JoinPath(parsed.path, L"system_stats");
    try {
        (void)HttpJsonRequest(config_, parsed, L"GET", path, nullptr);
        return true;
    } catch (...) {
        return false;
    }
#else
    return false;
#endif
}

std::string ComfyClient::SubmitPrompt(const std::string& prompt_payload_json) const {
#ifdef _WIN32
    const ParsedUrl parsed = ParseBaseUrl(config_.comfy_base_url);
    const std::wstring path = JoinPath(parsed.path, L"prompt");
    const std::string body = "{\"prompt\":" + prompt_payload_json + "}";

    const std::string response = HttpJsonRequest(config_, parsed, L"POST", path, &body);

    const std::regex id_pattern("\"prompt_id\"\\s*:\\s*\"([^\"]+)\"");
    std::smatch match;
    if (!std::regex_search(response, match, id_pattern) || match.size() < 2) {
        throw std::runtime_error("ComfyUI response missing prompt_id: " + response);
    }

    return match[1];
#else
    (void)prompt_payload_json;
    throw std::runtime_error("SubmitPrompt is implemented for Windows only.");
#endif
}

bool ComfyClient::IsPromptFinished(const std::string& prompt_id) const {
#ifdef _WIN32
    const ParsedUrl parsed = ParseBaseUrl(config_.comfy_base_url);
    const std::wstring path = JoinPath(parsed.path, L"history/" + ToWide(prompt_id));
    const std::string response = HttpJsonRequest(config_, parsed, L"GET", path, nullptr);
    const json root = json::parse(response);
    const json* entry = ResolveHistoryEntry(root, prompt_id);
    return entry != nullptr && IsHistoryCompleted(*entry);
#else
    (void)prompt_id;
    return false;
#endif
}

std::vector<ComfyOutputFile> ComfyClient::GetPromptOutputFiles(const std::string& prompt_id,
                                                               std::string* empty_reason_out) const {
#ifdef _WIN32
    const ParsedUrl parsed = ParseBaseUrl(config_.comfy_base_url);
    const std::wstring path = JoinPath(parsed.path, L"history/" + ToWide(prompt_id));
    const int max_payload_attempts = 20;
    json last_entry = json::object();
    bool have_entry = false;
    std::vector<ComfyOutputFile> last_files;
    for (int attempt = 0; attempt < max_payload_attempts; ++attempt) {
        if (attempt > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1000));
        }
        const std::string response = HttpJsonRequest(config_, parsed, L"GET", path, nullptr);
        const json root = json::parse(response);
        const json* entry = ResolveHistoryEntry(root, prompt_id);
        if (entry == nullptr) {
            if (empty_reason_out != nullptr) {
                *empty_reason_out = "No history entry for this prompt_id (response keys may differ from Comfy default). ";
            }
            return {};
        }
        last_entry = *entry;
        have_entry = true;
        if (IsHistoryHardError(*entry)) {
            last_files = FilterOutputsForDownload(ParseOutputFiles(*entry));
            if (empty_reason_out != nullptr) {
                *empty_reason_out = FormatHistoryDiagnostics(*entry);
            }
            return last_files;
        }
        last_files = FilterOutputsForDownload(ParseOutputFiles(*entry));
        if (!last_files.empty()) {
            return last_files;
        }
    }
    if (empty_reason_out != nullptr && have_entry) {
        *empty_reason_out = FormatHistoryDiagnostics(last_entry);
    }
    return last_files;
#else
    (void)prompt_id;
    (void)empty_reason_out;
    return {};
#endif
}

void ComfyClient::DownloadOutputFile(const ComfyOutputFile& file, const std::string& output_path) const {
#ifdef _WIN32
    const ParsedUrl parsed = ParseBaseUrl(config_.comfy_base_url);
    std::wstring path = JoinPath(parsed.path, L"view");
    path += L"?filename=" + UrlEncode(file.filename)
         + L"&type=" + UrlEncode(file.type)
         + L"&subfolder=" + UrlEncode(file.subfolder);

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
    HINTERNET request = WinHttpOpenRequest(connection, L"GET", path.c_str(), nullptr,
                                           WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, request_flags);
    if (!request) {
        WinHttpCloseHandle(connection);
        WinHttpCloseHandle(session);
        throw std::runtime_error("WinHttpOpenRequest failed.");
    }

    SetTimeouts(request, config_);

    const BOOL sent = WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                         WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    if (!sent || !WinHttpReceiveResponse(request, nullptr)) {
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connection);
        WinHttpCloseHandle(session);
        throw std::runtime_error("ComfyUI /view request failed.");
    }

    const DWORD status = ReadStatus(request);
    if (status < 200 || status >= 300) {
        const std::string body = ReadResponseBody(request);
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connection);
        WinHttpCloseHandle(session);
        throw std::runtime_error("ComfyUI /view returned HTTP " + std::to_string(status) + ": " + body);
    }

    HANDLE out = CreateFileW(ToWide(output_path).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                             FILE_ATTRIBUTE_NORMAL, nullptr);
    if (out == INVALID_HANDLE_VALUE) {
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connection);
        WinHttpCloseHandle(session);
        throw std::runtime_error("Unable to create output file: " + output_path);
    }

    DWORD bytes_available = 0;
    while (WinHttpQueryDataAvailable(request, &bytes_available) && bytes_available > 0) {
        std::string buffer(bytes_available, '\0');
        DWORD bytes_read = 0;
        if (!WinHttpReadData(request, buffer.data(), bytes_available, &bytes_read)) {
            CloseHandle(out);
            WinHttpCloseHandle(request);
            WinHttpCloseHandle(connection);
            WinHttpCloseHandle(session);
            throw std::runtime_error("Unable to read /view response bytes.");
        }

        DWORD bytes_written = 0;
        if (!WriteFile(out, buffer.data(), bytes_read, &bytes_written, nullptr) || bytes_written != bytes_read) {
            CloseHandle(out);
            WinHttpCloseHandle(request);
            WinHttpCloseHandle(connection);
            WinHttpCloseHandle(session);
            throw std::runtime_error("Unable to write downloaded output file.");
        }
    }

    CloseHandle(out);
    WinHttpCloseHandle(request);
    WinHttpCloseHandle(connection);
    WinHttpCloseHandle(session);
#else
    (void)file;
    (void)output_path;
    throw std::runtime_error("DownloadOutputFile is implemented for Windows only.");
#endif
}