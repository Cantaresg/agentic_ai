#pragma once

#include <optional>
#include <string>

struct PromptManagerConfig {
    bool enabled = false;
    std::string provider = "kimi_k2_6";
    std::string endpoint;
    std::string model;
    int timeout_seconds = 20;
    std::string api_key_env = "KIMI_API_KEY";
};

struct WorkflowDefaults {
    std::string t2i_workflow = "t2i_base.json";
    std::string i2i_workflow = "i2i_base.json";
    std::string ti2v_workflow = "ti2v_base.json";
};

struct AppConfig {
    std::string comfy_base_url;
    int connect_timeout_seconds = 10;
    int request_timeout_seconds = 600;
    std::string workflow_templates_dir = "workflows";
    std::string output_dir = "outputs";
    WorkflowDefaults defaults;
    PromptManagerConfig prompt_manager;
};

class ConfigService {
public:
    static AppConfig LoadFromJsonFile(const std::string& path);
};