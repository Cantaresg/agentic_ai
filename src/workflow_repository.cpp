#include "workflow_repository.h"

#include <fstream>
#include <nlohmann/json.hpp>
#include <regex>
#include <sstream>
#include <stdexcept>

namespace {
using json = nlohmann::json;

std::string ReadTextFile(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        throw std::runtime_error("Unable to open workflow template: " + path);
    }

    std::ostringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

bool ReplaceFirstNumberValue(std::string& text, const std::string& key, const std::string& value) {
    const std::regex pattern("(\\\"" + key + "\\\"\\s*:\\s*)(-?[0-9]+(?:\\.[0-9]+)?)");
    std::smatch match;
    if (!std::regex_search(text, match, pattern)) {
        return false;
    }

    const std::string replacement = match[1].str() + value;
    text.replace(static_cast<size_t>(match.position()), static_cast<size_t>(match.length()), replacement);
    return true;
}

void PatchLoadImageNodePath(json& root, const std::string& image_path) {
    if (image_path.empty()) {
        return;
    }

    if (!root.is_object() || !root.contains("nodes") || !root["nodes"].is_array()) {
        return;
    }

    for (auto& node : root["nodes"]) {
        if (!node.is_object() || !node.contains("type")) {
            continue;
        }
        if (node["type"] != "LoadImage") {
            continue;
        }
        if (!node.contains("widgets_values") || !node["widgets_values"].is_array() || node["widgets_values"].empty()) {
            continue;
        }
        node["widgets_values"][0] = image_path;
        return;
    }
}

void PatchPromptTexts(json& root, const std::string& positive_prompt, const std::string& negative_prompt) {
    if (!root.is_object() || !root.contains("nodes") || !root["nodes"].is_array()) {
        return;
    }

    bool set_positive_clip = false;
    bool set_negative_clip = false;
    bool set_wan_positive = false;
    bool set_wan_negative = false;

    for (auto& node : root["nodes"]) {
        if (!node.is_object() || !node.contains("type") || !node.contains("widgets_values") || !node["widgets_values"].is_array()) {
            continue;
        }

        const std::string type = node["type"].get<std::string>();
        auto& widgets = node["widgets_values"];

        if (type == "CLIPTextEncode" && widgets.size() >= 1) {
            if (!set_positive_clip && !positive_prompt.empty()) {
                widgets[0] = positive_prompt;
                set_positive_clip = true;
                continue;
            }
            if (!set_negative_clip && !negative_prompt.empty()) {
                widgets[0] = negative_prompt;
                set_negative_clip = true;
                continue;
            }
        }

        if (type == "WanVideoTextEncodeCached" && widgets.size() >= 4) {
            if (!positive_prompt.empty() && !set_wan_positive) {
                widgets[2] = positive_prompt;
                set_wan_positive = true;
            }
            if (!negative_prompt.empty() && !set_wan_negative) {
                widgets[3] = negative_prompt;
                set_wan_negative = true;
            }
        }
    }
}

void PatchSamplerWidgetValues(json& root, const WorkflowPatchOptions& options) {
    if (!root.is_object() || !root.contains("nodes") || !root["nodes"].is_array()) {
        return;
    }

    for (auto& node : root["nodes"]) {
        if (!node.is_object() || !node.contains("type") || !node.contains("widgets_values") ||
            !node["widgets_values"].is_array()) {
            continue;
        }
        const std::string type = node["type"].get<std::string>();
        auto& widgets = node["widgets_values"];

        if (type == "KSampler" && widgets.size() >= 7) {
            if (options.seed.has_value()) {
                widgets[0] = *options.seed;
            }
            if (options.steps.has_value()) {
                widgets[2] = *options.steps;
            }
            if (options.cfg.has_value()) {
                widgets[3] = *options.cfg;
            }
            if (options.denoise.has_value()) {
                widgets[6] = *options.denoise;
            }
        }
    }
}

void PatchIntConstantByTitle(json& root, const std::string& title, int value) {
    if (!root.is_object() || !root.contains("nodes") || !root["nodes"].is_array()) {
        return;
    }

    for (auto& node : root["nodes"]) {
        if (!node.is_object() || !node.contains("type") || node["type"] != "INTConstant") {
            continue;
        }
        if (!node.contains("title") || !node["title"].is_string()) {
            continue;
        }
        if (node["title"].get<std::string>() != title) {
            continue;
        }
        if (!node.contains("widgets_values") || !node["widgets_values"].is_array() || node["widgets_values"].empty()) {
            continue;
        }
        node["widgets_values"][0] = value;
        return;
    }
}

void PatchRgthreeSeedWidgets(json& root, std::optional<int> seed) {
    if (!seed.has_value()) {
        return;
    }
    if (!root.is_object() || !root.contains("nodes") || !root["nodes"].is_array()) {
        return;
    }

    for (auto& node : root["nodes"]) {
        if (!node.is_object() || !node.contains("type")) {
            continue;
        }
        const std::string type = node["type"].get<std::string>();
        if (type != "Seed (rgthree)") {
            continue;
        }
        if (!node.contains("widgets_values") || !node["widgets_values"].is_array() || node["widgets_values"].empty()) {
            continue;
        }
        node["widgets_values"][0] = *seed;
    }
}

void PatchWanCfgScheduleStartEnd(json& root, std::optional<double> cfg) {
    if (!cfg.has_value()) {
        return;
    }
    if (!root.is_object() || !root.contains("nodes") || !root["nodes"].is_array()) {
        return;
    }

    for (auto& node : root["nodes"]) {
        if (!node.is_object() || !node.contains("type")) {
            continue;
        }
        if (node["type"] != "CreateCFGScheduleFloatList") {
            continue;
        }
        if (!node.contains("widgets_values") || !node["widgets_values"].is_array() || node["widgets_values"].size() < 3) {
            continue;
        }
        const double v = *cfg;
        node["widgets_values"][1] = v;
        node["widgets_values"][2] = v;
        return;
    }
}

void PatchWanFramesNode(json& root, std::optional<int> frames) {
    if (!frames.has_value()) {
        return;
    }
    if (!root.is_object() || !root.contains("nodes") || !root["nodes"].is_array()) {
        return;
    }

    for (auto& node : root["nodes"]) {
        if (!node.is_object() || !node.contains("type")) {
            continue;
        }
        if (node["type"] != "WanFrames") {
            continue;
        }
        if (!node.contains("widgets_values") || !node["widgets_values"].is_array() || node["widgets_values"].empty()) {
            continue;
        }
        node["widgets_values"][0] = *frames;
        return;
    }
}

void PatchPowerSplineMaxFrames(json& root, std::optional<int> frames) {
    if (!frames.has_value()) {
        return;
    }
    if (!root.is_object() || !root.contains("nodes") || !root["nodes"].is_array()) {
        return;
    }

    for (auto& node : root["nodes"]) {
        if (!node.is_object() || !node.contains("type")) {
            continue;
        }
        if (node["type"] != "PowerSplineEditor") {
            continue;
        }
        if (!node.contains("properties") || !node["properties"].is_object()) {
            continue;
        }
        node["properties"]["box_max_frames"] = *frames;
        return;
    }
}

void PatchVhsVideoCombineFilenamePrefix(json& root, const std::string& prefix) {
    if (prefix.empty()) {
        return;
    }
    if (!root.is_object() || !root.contains("nodes") || !root["nodes"].is_array()) {
        return;
    }

    for (auto& node : root["nodes"]) {
        if (!node.is_object() || !node.contains("type")) {
            continue;
        }
        if (node["type"] != "VHS_VideoCombine") {
            continue;
        }
        if (!node.contains("widgets_values") || !node["widgets_values"].is_object()) {
            continue;
        }
        node["widgets_values"]["filename_prefix"] = prefix;
    }
}
} // namespace

std::string WorkflowRepository::ResolveTemplateFilename(const AppConfig& config, const std::string& mode) {
    if (mode == "t2i") {
        return config.defaults.t2i_workflow;
    }
    if (mode == "i2i") {
        return config.defaults.i2i_workflow;
    }
    if (mode == "ti2v") {
        return config.defaults.ti2v_workflow;
    }

    throw std::runtime_error("Unsupported workflow mode: " + mode);
}

std::string WorkflowRepository::ResolveTemplatePath(const AppConfig& config, const std::string& mode) {
    return config.workflow_templates_dir + "/" + ResolveTemplateFilename(config, mode);
}

std::string WorkflowRepository::LoadTemplate(const AppConfig& config, const std::string& mode) {
    return ReadTextFile(ResolveTemplatePath(config, mode));
}

std::string WorkflowPatcher::Apply(std::string workflow_json, const WorkflowPatchOptions& options) {
    json root = json::parse(workflow_json, nullptr, false);
    if (!root.is_discarded()) {
        PatchLoadImageNodePath(root, options.image_path);
        PatchPromptTexts(root, options.positive_prompt, options.negative_prompt);
        PatchSamplerWidgetValues(root, options);
        if (options.steps.has_value()) {
            PatchIntConstantByTitle(root, "Steps", *options.steps);
        }
        PatchRgthreeSeedWidgets(root, options.seed);
        PatchWanCfgScheduleStartEnd(root, options.cfg);
        PatchWanFramesNode(root, options.frames);
        PatchPowerSplineMaxFrames(root, options.frames);
        PatchVhsVideoCombineFilenamePrefix(root, options.output_filename_prefix);
        workflow_json = root.dump();
    }

    if (options.seed.has_value()) {
        ReplaceFirstNumberValue(workflow_json, "seed", std::to_string(*options.seed));
        ReplaceFirstNumberValue(workflow_json, "noise_seed", std::to_string(*options.seed));
    }

    if (options.steps.has_value()) {
        ReplaceFirstNumberValue(workflow_json, "steps", std::to_string(*options.steps));
    }

    if (options.cfg.has_value()) {
        std::ostringstream ss;
        ss << *options.cfg;
        ReplaceFirstNumberValue(workflow_json, "cfg", ss.str());
    }

    if (options.width.has_value()) {
        ReplaceFirstNumberValue(workflow_json, "width", std::to_string(*options.width));
    }

    if (options.height.has_value()) {
        ReplaceFirstNumberValue(workflow_json, "height", std::to_string(*options.height));
    }

    if (options.frames.has_value()) {
        ReplaceFirstNumberValue(workflow_json, "batch_size", std::to_string(*options.frames));
        ReplaceFirstNumberValue(workflow_json, "length", std::to_string(*options.frames));
        ReplaceFirstNumberValue(workflow_json, "num_frames", std::to_string(*options.frames));
    }

    if (options.denoise.has_value()) {
        std::ostringstream ss;
        ss << *options.denoise;
        ReplaceFirstNumberValue(workflow_json, "denoise", ss.str());
        ReplaceFirstNumberValue(workflow_json, "denoise_strength", ss.str());
    }

    if (options.fps.has_value()) {
        std::ostringstream ss;
        ss << *options.fps;
        ReplaceFirstNumberValue(workflow_json, "frame_rate", ss.str());
    }

    return workflow_json;
}

WorkflowPatchOptions WorkflowPatcher::FromPromptParams(const PromptParams& params) {
    WorkflowPatchOptions options;
    options.positive_prompt = params.prompt;
    options.negative_prompt = params.negative_prompt;
    options.image_path = params.image_path;
    options.seed = params.seed;
    options.steps = params.steps;
    options.cfg = params.cfg;
    options.width = params.width;
    options.height = params.height;
    options.frames = params.frames;
    options.denoise = params.denoise;
    options.fps = params.fps;
    return options;
}