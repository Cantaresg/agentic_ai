#pragma once

#include "app_config.h"
#include "prompt_params.h"

#include <optional>
#include <string>

struct WorkflowPatchOptions {
    std::string positive_prompt;
    std::string negative_prompt;
    std::string image_path;
    std::optional<int> seed;
    std::optional<int> steps;
    std::optional<double> cfg;
    std::optional<int> width;
    std::optional<int> height;
    std::optional<int> frames;
    std::optional<double> denoise;
    std::optional<double> fps;
    /// If set, all VHS_VideoCombine filename_prefix values are updated (per-segment unique names when chunking).
    std::string output_filename_prefix;
};

class WorkflowRepository {
public:
    static std::string ResolveTemplateFilename(const AppConfig& config, const std::string& mode);
    static std::string ResolveTemplatePath(const AppConfig& config, const std::string& mode);
    static std::string LoadTemplate(const AppConfig& config, const std::string& mode);
};

class WorkflowPatcher {
public:
    static std::string Apply(std::string workflow_json, const WorkflowPatchOptions& options);
    static WorkflowPatchOptions FromPromptParams(const PromptParams& params);
};