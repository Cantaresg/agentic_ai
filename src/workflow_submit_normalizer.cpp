#include "workflow_submit_normalizer.h"

#include <stdexcept>
#include <string>
#include <unordered_map>

#include <nlohmann/json.hpp>

namespace {
using json = nlohmann::json;

std::string NodeIdToKey(const json& node_id) {
    if (node_id.is_string()) {
        return node_id.get<std::string>();
    }
    if (node_id.is_number_integer()) {
        return std::to_string(node_id.get<int>());
    }
    throw std::runtime_error("Unsupported node id type in workflow JSON.");
}
} // namespace

std::string WorkflowSubmitNormalizer::ToPromptJson(const std::string& json_text) {
    const json root = json::parse(json_text);

    // Already wrapped request body.
    if (root.is_object() && root.contains("prompt") && root["prompt"].is_object()) {
        return root["prompt"].dump();
    }

    // Already API prompt-map style (node id keys with class_type/inputs).
    if (root.is_object() && !root.contains("nodes") && !root.contains("links")) {
        return root.dump();
    }

    if (!root.is_object() || !root.contains("nodes") || !root.contains("links")) {
        throw std::runtime_error("Unsupported workflow JSON format for submit.");
    }

    const json& links = root["links"];
    const json& nodes = root["nodes"];
    if (!links.is_array() || !nodes.is_array()) {
        throw std::runtime_error("Malformed workflow JSON: nodes/links must be arrays.");
    }

    std::unordered_map<int, json> link_by_id;
    for (const auto& link : links) {
        if (!link.is_array() || link.size() < 5 || !link[0].is_number_integer()) {
            continue;
        }
        link_by_id[link[0].get<int>()] = link;
    }

    json prompt = json::object();

    for (const auto& node : nodes) {
        if (!node.is_object() || !node.contains("id") || !node.contains("type")) {
            continue;
        }
        if (node["type"].is_string()) {
            const std::string node_type = node["type"].get<std::string>();
            // Preview-only nodes are OUTPUT_NODEs in Comfy and can steal execution targets
            // from real save/video nodes (notably in TI2V graphs). Exclude them at submit-time.
            if (node_type == "PreviewImage" || node_type == "MaskPreview+") {
                continue;
            }
        }

        const std::string node_key = NodeIdToKey(node["id"]);
        json api_node = json::object();
        api_node["class_type"] = node["type"];
        api_node["inputs"] = json::object();

        const json widget_values = node.contains("widgets_values") ? node["widgets_values"] : json();
        const bool widget_values_is_array = widget_values.is_array();
        const bool widget_values_is_object = widget_values.is_object();
        size_t widget_index = 0;

        if (node.contains("inputs") && node["inputs"].is_array()) {
            for (const auto& input : node["inputs"]) {
                if (!input.is_object() || !input.contains("name")) {
                    continue;
                }

                const std::string input_name = input["name"].get<std::string>();

                if (input.contains("link") && !input["link"].is_null()) {
                    if (!input["link"].is_number_integer()) {
                        continue;
                    }
                    const int link_id = input["link"].get<int>();
                    auto it = link_by_id.find(link_id);
                    if (it == link_by_id.end()) {
                        continue;
                    }

                    const json& link = it->second;
                    // [link_id, src_node_id, src_slot, dst_node_id, dst_slot, type]
                    api_node["inputs"][input_name] = json::array({NodeIdToKey(link[1]), link[2]});
                    continue;
                }

                if (input.contains("widget") && input["widget"].is_object()) {
                    if (widget_values_is_array && widget_index < widget_values.size()) {
                        api_node["inputs"][input_name] = widget_values[widget_index++];
                    } else if (widget_values_is_object && widget_values.contains(input_name)) {
                        api_node["inputs"][input_name] = widget_values[input_name];
                    }
                }
            }
        }

        // Some Comfy UI workflow exports include extra widget-only values that are
        // not represented in the "inputs" list ordering (e.g., control_after_generate).
        // Normalize known sampler layouts explicitly.
        if (node.contains("type") && node["type"].is_string() && widget_values_is_array) {
            const std::string node_type = node["type"].get<std::string>();
            if (node_type == "KSampler" && widget_values.size() >= 7) {
                api_node["inputs"]["seed"] = widget_values[0];
                api_node["inputs"]["control_after_generate"] = widget_values[1];
                api_node["inputs"]["steps"] = widget_values[2];
                api_node["inputs"]["cfg"] = widget_values[3];
                api_node["inputs"]["sampler_name"] = widget_values[4];
                api_node["inputs"]["scheduler"] = widget_values[5];
                api_node["inputs"]["denoise"] = widget_values[6];
            }
        }

        prompt[node_key] = api_node;
    }

    if (prompt.empty()) {
        throw std::runtime_error("Failed to build prompt-map from workflow JSON.");
    }

    return prompt.dump();
}