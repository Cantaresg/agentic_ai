#include "app_config.h"

#include <fstream>
#include <regex>
#include <sstream>
#include <stdexcept>

namespace {
std::string ReadTextFile(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        throw std::runtime_error("Unable to open config file: " + path);
    }

    std::ostringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

std::string ExtractString(const std::string& content, const std::string& key) {
    const std::regex pattern("\"" + key + "\"\\s*:\\s*\"([^\"]+)\"");
    std::smatch match;
    if (!std::regex_search(content, match, pattern) || match.size() < 2) {
        throw std::runtime_error("Missing string key in config: " + key);
    }
    return match[1];
}

std::string ExtractStringOrDefault(const std::string& content, const std::string& key, const std::string& default_value) {
    const std::regex pattern("\"" + key + "\"\\s*:\\s*\"([^\"]+)\"");
    std::smatch match;
    if (!std::regex_search(content, match, pattern) || match.size() < 2) {
        return default_value;
    }
    return match[1];
}

int ExtractIntOrDefault(const std::string& content, const std::string& key, int default_value) {
    const std::regex pattern("\"" + key + "\"\\s*:\\s*([0-9]+)");
    std::smatch match;
    if (!std::regex_search(content, match, pattern) || match.size() < 2) {
        return default_value;
    }
    return std::stoi(match[1]);
}

bool ExtractBoolOrDefault(const std::string& content, const std::string& key, bool default_value) {
    const std::regex pattern("\"" + key + "\"\\s*:\\s*(true|false)");
    std::smatch match;
    if (!std::regex_search(content, match, pattern) || match.size() < 2) {
        return default_value;
    }

    return match[1] == "true";
}
} // namespace

AppConfig ConfigService::LoadFromJsonFile(const std::string& path) {
    const std::string content = ReadTextFile(path);

    AppConfig config;
    config.comfy_base_url = ExtractString(content, "base_url");
    config.connect_timeout_seconds = ExtractIntOrDefault(content, "connect_timeout_seconds", config.connect_timeout_seconds);
    config.request_timeout_seconds = ExtractIntOrDefault(content, "request_timeout_seconds", config.request_timeout_seconds);
    config.workflow_templates_dir = ExtractString(content, "workflow_templates_dir");
    config.output_dir = ExtractString(content, "output_dir");
    config.defaults.t2i_workflow = ExtractStringOrDefault(content, "t2i_workflow", config.defaults.t2i_workflow);
    config.defaults.i2i_workflow = ExtractStringOrDefault(content, "i2i_workflow", config.defaults.i2i_workflow);
    config.defaults.ti2v_workflow = ExtractStringOrDefault(content, "ti2v_workflow", config.defaults.ti2v_workflow);

    config.prompt_manager.enabled = ExtractBoolOrDefault(content, "enabled", config.prompt_manager.enabled);
    config.prompt_manager.provider = ExtractStringOrDefault(content, "provider", config.prompt_manager.provider);
    config.prompt_manager.endpoint = ExtractStringOrDefault(content, "endpoint", config.prompt_manager.endpoint);
    config.prompt_manager.model = ExtractStringOrDefault(content, "model", config.prompt_manager.model);
    config.prompt_manager.timeout_seconds = ExtractIntOrDefault(content, "timeout_seconds", config.prompt_manager.timeout_seconds);
    config.prompt_manager.api_key_env = ExtractStringOrDefault(content, "api_key_env", config.prompt_manager.api_key_env);

    return config;
}