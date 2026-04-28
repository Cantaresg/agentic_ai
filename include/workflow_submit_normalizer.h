#pragma once

#include <string>

class WorkflowSubmitNormalizer {
public:
    // Accepts either API prompt JSON or UI workflow JSON and returns API prompt JSON.
    static std::string ToPromptJson(const std::string& json_text);
};