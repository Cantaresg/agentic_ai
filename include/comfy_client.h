#pragma once

#include "app_config.h"

#include <optional>
#include <string>
#include <vector>

struct ComfyOutputFile {
    std::string filename;
    std::string subfolder;
    std::string type;
    /// Comfy history bucket: "videos", "gifs", or "images" (used to pick final artifacts).
    std::string media_class;
};

class ComfyClient {
public:
    explicit ComfyClient(AppConfig config);

    bool PingSystemStats() const;
    std::string SubmitPrompt(const std::string& prompt_payload_json) const;
    bool IsPromptFinished(const std::string& prompt_id) const;
    /// When no files are found, optional \p empty_reason_out receives Comfy status/messages or a short hint.
    std::vector<ComfyOutputFile> GetPromptOutputFiles(const std::string& prompt_id,
                                                      std::string* empty_reason_out = nullptr) const;
    void DownloadOutputFile(const ComfyOutputFile& file, const std::string& output_path) const;

private:
    static std::vector<ComfyOutputFile> FilterOutputsForDownload(const std::vector<ComfyOutputFile>& all);

    AppConfig config_;
};