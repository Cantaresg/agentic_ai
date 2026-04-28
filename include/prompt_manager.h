#pragma once

#include "app_config.h"

#include <string>

class IPromptProvider {
public:
    virtual ~IPromptProvider() = default;
    virtual std::string Enhance(const std::string& prompt, const std::string& mode) = 0;
};

class PromptManager {
public:
    static std::string EnhanceWithFallback(const AppConfig& config, const std::string& prompt, const std::string& mode);
};